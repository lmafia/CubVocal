from __future__ import annotations

from stick_voice_helper.actions import ActionRunner, handle_button_event
from stick_voice_helper.asr import AsrBackend
from stick_voice_helper.protocol import AudioStart, AudioStop, ControlMessage, ButtonEvent
from stick_voice_helper.session import CompletedAudio, DeviceSession


class BotRuntime:
    def __init__(self, action_runner: ActionRunner, asr_backend: AsrBackend, serial_port=None):
        self.action_runner = action_runner
        self.asr_backend = asr_backend
        self.session = DeviceSession()
        self._serial_port = serial_port

    def _send_status(self, state: str) -> None:
        if self._serial_port is not None:
            msg = f'{{"type":"status","state":"{state}"}}\n'
            self._serial_port.write(msg.encode("utf-8"))

    def handle_control(self, message: ControlMessage) -> CompletedAudio | None:
        if isinstance(message, ButtonEvent):
            handle_button_event(self.action_runner, message.event)
            return None

        if isinstance(message, AudioStart):
            print(f"[audio] recording started ({message.sample_rate}Hz)")

        if isinstance(message, AudioStop):
            print("[audio] recording stopped, processing...")
            self._send_status("processing")

        result = self.session.handle_control(message)
        if isinstance(result, CompletedAudio):
            print(f"[audio] captured {len(result.pcm)} bytes ({len(result.pcm) / 32000:.1f}s)")
            if result.pcm:
                print("[audio] transcribing...")
                try:
                    transcript = self.asr_backend.transcribe(result)
                    print(f"[audio] transcript: {transcript!r}")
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
