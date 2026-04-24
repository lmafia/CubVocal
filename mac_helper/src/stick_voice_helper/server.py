from __future__ import annotations

import argparse
import asyncio
import json
import shutil
import sys
from collections.abc import Awaitable, Callable

from stick_voice_helper.actions import MacOsActionRunner
from stick_voice_helper.asr import SenseVoiceAsrBackend
from stick_voice_helper.protocol import ProtocolError, parse_json_message
from stick_voice_helper.runtime import BotRuntime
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

    websocket = subcommands.add_parser("websocket", help="Run WebSocket helper")
    websocket.add_argument("--host", default="127.0.0.1")
    websocket.add_argument("--port", type=int, default=8765)

    doctor = subcommands.add_parser("doctor", help="Check local helper dependencies")
    return parser


async def handle_client(
    websocket,
    session_factory: Callable[[], DeviceSession] = DeviceSession,
) -> None:
    session = session_factory()

    async for frame in websocket:
        if isinstance(frame, str):
            await _handle_text_frame(websocket.send, session, frame)
            continue

        if isinstance(frame, bytes):
            session.handle_binary(frame)


async def serve_forever(host: str, port: int) -> None:
    try:
        from websockets.asyncio.server import serve
    except ImportError:
        from websockets.server import serve

    async with serve(handle_client, host, port):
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


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    if args.once:
        return 0

    command = args.command or "websocket"
    if command == "websocket":
        asyncio.run(serve_forever(args.host, args.port))
        return 0

    if command == "serial":
        runtime = BotRuntime(
            action_runner=MacOsActionRunner(),
            asr_backend=SenseVoiceAsrBackend(language=args.language),
        )
        run_serial_loop(SerialPortConfig(port=args.port, baud=args.baud), runtime)
        return 0

    if command == "doctor":
        return run_doctor()

    raise SystemExit(f"unknown command: {command}")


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
