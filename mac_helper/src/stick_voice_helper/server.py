from __future__ import annotations

import argparse
import asyncio
import json
import shutil
import sys
from collections.abc import Awaitable, Callable

from stick_voice_helper.actions import MacOsActionRunner
from stick_voice_helper.asr import AsrBackend, SenseVoiceAsrBackend
from stick_voice_helper.protocol import ProtocolError, parse_json_message
from stick_voice_helper.runtime import BotRuntime, make_ws_status_fn
from stick_voice_helper.serial_transport import SerialPortConfig, find_default_port, run_serial_loop
from stick_voice_helper.session import CompletedAudio, DeviceSession


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="StickS3 voice helper")
    parser.add_argument("--once", action="store_true", help="Validate startup and exit")
    subcommands = parser.add_subparsers(dest="command")

    serial = subcommands.add_parser("serial", help="Run USB serial helper")
    serial.add_argument("--port", default=None)
    serial.add_argument("--baud", type=int, default=115200)
    serial.add_argument("--language", default="zh")
    serial.add_argument("--config-port", type=int, default=8080,
                        help="HTTP config page port (0 to disable)")

    websocket = subcommands.add_parser("websocket", help="Run WebSocket helper")
    websocket.add_argument("--host", default="0.0.0.0")
    websocket.add_argument("--port", type=int, default=8765)
    websocket.add_argument("--language", default="zh")
    websocket.add_argument("--config-port", type=int, default=8080)

    config = subcommands.add_parser("config", help="Push WiFi config to device over serial")
    config.add_argument("--port", default=None, help="Serial port")
    config.add_argument("--ssid", required=True, help="WiFi SSID")
    config.add_argument("--password", required=True, help="WiFi password")
    config.add_argument("--host", required=True, help="Server host (this Mac's IP)")
    config.add_argument("--server-port", type=int, default=8765, help="WebSocket server port")

    doctor = subcommands.add_parser("doctor", help="Check local helper dependencies")
    return parser


async def handle_client(
    websocket,
    language: str = "zh",
) -> None:
    """Handle a WebSocket connection from a StickS3 device."""
    send_status_fn = make_ws_status_fn(websocket)
    runtime = BotRuntime(
        action_runner=MacOsActionRunner(),
        asr_backend=SenseVoiceAsrBackend(language=language),
        send_status_fn=send_status_fn,
    )

    # Extract device IP from WebSocket connection
    device_ip = ""
    try:
        ra = websocket.remote_address
        if ra:
            device_ip = ra[0] if isinstance(ra, (list, tuple)) else str(ra)
    except Exception:
        pass
    print(f"[ws] device connected from {device_ip or 'unknown'}")

    try:
        from stick_voice_helper.web_config import ws_device_connected, ws_device_disconnected
        ws_device_connected(device_name="", firmware="", ws=websocket)
    except ImportError:
        ws_device_disconnected = None

    try:
        async for frame in websocket:
            if isinstance(frame, str):
                try:
                    message = parse_json_message(frame)
                except ProtocolError as exc:
                    await websocket.send(json.dumps({
                        "type": "status", "state": "error",
                        "message": str(exc)
                    }, separators=(",", ":")))
                    continue

                # Track device info from hello messages
                try:
                    from stick_voice_helper.protocol import Hello, DeviceStatus
                    from stick_voice_helper.web_config import ws_device_connected as _wsc
                    from stick_voice_helper.web_config import ws_update_device_state
                    if isinstance(message, Hello):
                        _wsc(device_name=message.device, firmware=message.firmware, ws=websocket)
                    elif isinstance(message, DeviceStatus):
                        ws_update_device_state(
                            state=message.state,
                            battery=message.battery,
                            brightness=message.brightness,
                            ota_progress=message.ota_progress,
                        )
                except (ImportError, Exception):
                    pass

                # Run blocking ASR in executor to avoid blocking the event loop
                loop = asyncio.get_event_loop()
                await loop.run_in_executor(None, runtime.handle_control, message)

            elif isinstance(frame, bytes):
                runtime.handle_binary(frame)

    except Exception as exc:
        print(f"[ws] connection error: {exc}")
    finally:
        print("[ws] device disconnected")
        if ws_device_disconnected:
            try:
                from stick_voice_helper.web_config import ws_device_disconnected as _wsd
                _wsd()
            except ImportError:
                pass


async def serve_forever(host: str, port: int, language: str = "zh") -> None:
    try:
        from websockets.asyncio.server import serve
    except ImportError:
        from websockets.server import serve

    async with serve(
        lambda ws: handle_client(ws, language=language),
        host, port
    ):
        print(f"stick-voice-helper listening on ws://{host}:{port}")
        await asyncio.Future()


async def _handle_text_frame(
    send: Callable[[str], Awaitable[None]],
    session: DeviceSession,
    frame: str,
) -> None:
    try:
        message = parse_json_message(frame)
    except ProtocolError as exc:
        await _send_json(send, {"type": "state", "state": "error", "message": str(exc)})
        return

    result = session.handle_control(message)
    if isinstance(result, CompletedAudio):
        await _send_json(
            send,
            {
                "type": "state",
                "state": "audio_received",
                "bytes": len(result.pcm),
                "sample_rate": result.sample_rate,
            },
        )


async def _send_json(send: Callable[[str], Awaitable[None]], payload: dict) -> None:
    await send(json.dumps(payload, separators=(",", ":")))


def _start_config_server_thread(port: int):
    """Start the HTTP config server in a background thread."""
    import threading

    def _run():
        import asyncio
        try:
            from stick_voice_helper.web_config import start_config_server
            loop = asyncio.new_event_loop()
            asyncio.set_event_loop(loop)
            loop.run_until_complete(start_config_server(port=port))
            loop.run_forever()
        except Exception as exc:
            print(f"[config] HTTP server error: {exc}")

    t = threading.Thread(target=_run, daemon=True)
    t.start()
    return t


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    if args.once:
        return 0

    command = args.command or "websocket"
    if command == "websocket":
        async def run_all():
            # Start config HTTP server if available
            try:
                from stick_voice_helper.web_config import start_config_server
                await asyncio.gather(
                    serve_forever(args.host, args.port, language=args.language),
                    start_config_server(port=args.config_port),
                )
            except ImportError:
                # web_config not available, just run WS server
                await serve_forever(args.host, args.port, language=args.language)

        asyncio.run(run_all())
        return 0

    if command == "serial":
        runtime = BotRuntime(
            action_runner=MacOsActionRunner(),
            asr_backend=SenseVoiceAsrBackend(language=args.language),
        )

        # Start HTTP config server in background thread if enabled
        config_thread = None
        if args.config_port > 0:
            config_thread = _start_config_server_thread(args.config_port)

        try:
            run_serial_loop(
                SerialPortConfig(port=args.port, baud=args.baud),
                runtime,
            )
        finally:
            pass
        return 0

    if command == "config":
        return _run_config(args)

    if command == "doctor":
        return run_doctor()

    raise SystemExit(f"unknown command: {command}")


def _run_config(args) -> int:
    """Push WiFi config to device over USB serial."""
    try:
        import serial as pyserial
    except ImportError:
        print("pyserial is required for config mode. pip install pyserial")
        return 1

    port = args.port or find_default_port()
    if not port:
        print("No serial port found. Connect device via USB.")
        return 1

    config_msg = json.dumps({
        "type": "config",
        "wifi_ssid": args.ssid,
        "wifi_password": args.password,
        "server_host": args.host,
        "server_port": args.server_port,
    }, separators=(",", ":"))

    print(f"Sending config to {port}...")
    with pyserial.Serial(port, 115200, timeout=5) as s:
        s.write((config_msg + "\n").encode("utf-8"))
        # Wait for ack
        line = s.readline().decode("utf-8").strip()
        if "config_saved" in line or "config_ack" in line:
            print(f"Config saved! Device will reboot and connect to WiFi '{args.ssid}'")
            print(f"Server: {args.host}:{args.server_port}")
            return 0
        else:
            print(f"No ack received. Response: {line}")
            return 1


def run_doctor() -> int:
    status = 0
    serial_port = find_default_port()
    checks = [
        ("serial port", serial_port or "not found"),
        ("osascript", shutil.which("osascript") or "not found"),
        ("pbcopy", shutil.which("pbcopy") or "not found"),
    ]

    try:
        import funasr  # noqa: F401
        checks.append(("funasr", f"installed ({funasr.__version__})"))
    except ImportError:
        checks.append(("funasr", "not found (pip install funasr torch)"))
        status = 1

    for name, value in checks:
        ok = value != "not found" and not value.startswith("not found")
        print(f"{'OK' if ok else 'MISSING'} {name}: {value}")
        if not ok and name in {"osascript", "pbcopy"}:
            status = 1

    print(
        "If key sending or paste is blocked, grant Accessibility permission to "
        "your terminal/Codex app in macOS System Settings."
    )
    return status


def cli() -> None:
    raise SystemExit(main(sys.argv[1:]))


if __name__ == "__main__":
    raise SystemExit(main())
