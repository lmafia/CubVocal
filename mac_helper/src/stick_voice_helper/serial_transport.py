from __future__ import annotations

from dataclasses import dataclass
from glob import glob
import time

from stick_voice_helper.protocol import (
    AudioChunk,
    ControlMessage,
    DeviceStatus,
    Hello,
    ProtocolError,
    WifiConfig,
    parse_json_message,
)


class SerialFrameError(RuntimeError):
    """Raised when the serial stream cannot be decoded."""


@dataclass(frozen=True)
class SerialPortConfig:
    port: str | None = None
    baud: int = 115200
    timeout: float = 1.0


class SerialFrameReader:
    def __init__(self, serial_port):
        self.serial_port = serial_port
        self._pending_audio_bytes = 0

    def read_frame(self) -> ControlMessage | bytes:
        if self._pending_audio_bytes:
            return self._read_audio_payload()

        while True:
            line = self.serial_port.readline()
            if not line:
                raise SerialFrameError("serial timeout")

            try:
                message = parse_json_message(line.decode("utf-8").strip())
            except UnicodeDecodeError:
                continue
            except ProtocolError:
                continue
            break

        if isinstance(message, AudioChunk):
            self._pending_audio_bytes = message.byte_count
        return message

    def _read_audio_payload(self) -> bytes:
        expected = self._pending_audio_bytes
        self._pending_audio_bytes = 0
        payload = self.serial_port.read(expected)
        if len(payload) != expected:
            raise SerialFrameError(
                f"short audio chunk: expected {expected} bytes, got {len(payload)}"
            )
        return payload


def find_default_port() -> str | None:
    candidates = sorted(glob("/dev/cu.usbmodem*"))
    return candidates[0] if candidates else None


def run_serial_loop(
    config: SerialPortConfig,
    runtime,
    stop_after: int | None = None,
    on_port_ready=None,
    on_message=None,
) -> None:
    """Run the serial read loop.

    Args:
        on_port_ready: Called as ``(serial_port, send_status_fn)`` after the
            port is open and the DTR reset handshake completes.  Used by the
            unified server to wire a ``ModeAwareStatusSender``.
        on_message: Called with every decoded ``ControlMessage`` before it is
            forwarded to the runtime.  Used by the unified server to
            auto-detect the active transport mode.
    """
    try:
        import serial
    except ImportError as exc:
        raise RuntimeError("pyserial is required for serial mode") from exc

    port = config.port or find_default_port()
    if not port:
        raise RuntimeError("no /dev/cu.usbmodem* serial port found")

    count = 0
    with serial.Serial(port, config.baud, timeout=config.timeout) as serial_port:
        # Toggle DTR to reset the ESP32 so it sends the hello message.
        serial_port.dtr = False
        time.sleep(0.1)
        serial_port.dtr = True
        # Let USB CDC settle after reset — ESP32-S3 re-enumerates.
        time.sleep(2.0)
        reader = SerialFrameReader(serial_port)

        # Wire up status sender for the runtime.
        from stick_voice_helper.transport import SerialStatusSender
        status_sender = SerialStatusSender(serial_port)

        if on_port_ready is not None:
            on_port_ready(serial_port, status_sender.send_status)
        else:
            runtime._send_status_fn = status_sender.send_status
            # Expose serial port to the HTTP config server via bridge.
            try:
                from stick_voice_helper.web_config import serial_bridge
                serial_bridge.set_serial(serial_port, port)
            except ImportError:
                pass

        consecutive_errors = 0
        max_errors = 10  # ~10 seconds of no data → consider disconnected

        while stop_after is None or count < stop_after:
            try:
                frame = reader.read_frame()
            except SerialFrameError as exc:
                if str(exc) == "serial timeout":
                    consecutive_errors += 1
                    if consecutive_errors >= max_errors:
                        raise RuntimeError("serial port unresponsive, assuming disconnect")
                    continue
                raise
            except OSError:
                consecutive_errors += 1
                if consecutive_errors >= max_errors:
                    raise RuntimeError("serial port I/O error, assuming disconnect")
                time.sleep(0.5)
                continue

            consecutive_errors = 0  # reset on successful read

            # Always update the bridge so the web UI shows device info
            # regardless of which mode is active.
            if not isinstance(frame, bytes):
                if on_message is not None:
                    on_message(frame)
                try:
                    from stick_voice_helper.web_config import serial_bridge
                    if isinstance(frame, Hello):
                        serial_bridge.update_device_info(
                            device=frame.device, firmware=frame.firmware,
                            state="connected",
                        )
                    elif isinstance(frame, DeviceStatus):
                        serial_bridge.update_device_info(state=frame.state)
                        serial_bridge.update_battery_brightness(
                            frame.battery, frame.brightness,
                        )
                except ImportError:
                    pass

            if isinstance(frame, bytes):
                runtime.handle_binary(frame)
            else:
                runtime.handle_control(frame)
            count += 1

    # Clear serial bridge on exit.
    try:
        from stick_voice_helper.web_config import serial_bridge
        serial_bridge.clear_serial()
    except ImportError:
        pass
