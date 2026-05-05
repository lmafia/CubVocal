from __future__ import annotations

from typing import Callable

from stick_voice_helper.actions import ActionRunner, handle_button_event
from stick_voice_helper.asr import AsrBackend
from stick_voice_helper.protocol import AudioStart, AudioStop, ControlMessage, ButtonEvent
from stick_voice_helper.session import CompletedAudio, DeviceSession


def make_serial_status_fn(serial_port) -> Callable[[str], None]:
    """Create a status sender callable for USB serial."""
    def send_status(state: str) -> None:
        msg = f'{{"type":"status","state":"{state}"}}\n'
        serial_port.write(msg.encode("utf-8"))
    return send_status


def make_ws_status_fn(websocket) -> Callable[[str], None]:
    """Create a status sender callable for WebSocket.

    Uses run_coroutine_threadsafe so it works from any thread
    (e.g. when called inside run_in_executor for blocking ASR).
    """
    import asyncio
    import json

    loop = asyncio.get_running_loop()
    msg_template = '{{"type":"status","state":"{}"}}'

    def send_status(state: str) -> None:
        asyncio.run_coroutine_threadsafe(
            websocket.send(msg_template.format(state)),
            loop,
        )
    return send_status


class BotRuntime:

    def __init__(
        self,
        action_runner: ActionRunner,
        asr_backend: AsrBackend,
        send_status_fn: Callable[[str], None] | None = None,
    ):
        self.action_runner = action_runner
        self.asr_backend = asr_backend
        self.session = DeviceSession()
        self._send_status_fn = send_status_fn
        self._cancelled = False

    def _send_status(self, state: str) -> None:
        if self._send_status_fn is not None:
            self._send_status_fn(state)

    def handle_control(self, message: ControlMessage) -> CompletedAudio | None:
        if isinstance(message, ButtonEvent):
            if message.event == "cancel":
                self._cancelled = True
                print("[audio] cancelled by device")
                return None
            handle_button_event(self.action_runner, message.event)
            return None

        if isinstance(message, AudioStart):
            self._cancelled = False
            print(f"[audio] recording started ({message.sample_rate}Hz)")

        if isinstance(message, AudioStop):
            if self._cancelled:
                print("[audio] recording stopped, cancelled")
            else:
                print("[audio] recording stopped, processing...")
                self._send_status("processing")

        result = self.session.handle_control(message)
        if isinstance(result, CompletedAudio):
            print(f"[audio] captured {len(result.pcm)} bytes ({len(result.pcm) / 32000:.1f}s)")
            if self._cancelled:
                print("[audio] cancelled, skipping transcription")
                self._send_status("cancelled")
                return result
            if result.pcm:
                print("[audio] transcribing...")
                try:
                    transcript = self.asr_backend.transcribe(result)
                    print(f"[audio] transcript: {transcript!r}")
                    if self._cancelled:
                        print("[audio] cancelled during transcription, skipping paste")
                        self._send_status("cancelled")
                        return result
                    if transcript:
                        self._send_status("sending")
                        self.action_runner.paste_text(transcript)
                        print("[audio] pasted")
                        self._send_status("done")
                    else:
                        print("[audio] empty transcript, nothing to paste")
                        self._send_status("fail")
                except Exception as exc:
                    print(f"[audio] transcription error: {exc}")
                    self._send_status("error")
            else:
                print("[audio] empty audio, skipping")
                self._send_status("fail")
        return result

    def handle_binary(self, frame: bytes) -> None:
        self.session.handle_binary(frame)
