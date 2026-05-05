from __future__ import annotations

from dataclasses import dataclass
from typing import Protocol

from stick_voice_helper.protocol import (
    AudioStart,
    AudioStop,
    ButtonEvent,
    ControlMessage,
    DeviceStatus,
    Hello,
)


class ActionHandler(Protocol):
    def handle_button(self, event: str) -> None:
        """Handle a StickS3 button event."""


@dataclass(frozen=True)
class CompletedAudio:
    pcm: bytes
    sample_rate: int
    channels: int
    audio_format: str


@dataclass
class _Recording:
    sample_rate: int
    channels: int
    audio_format: str
    pcm: bytearray


class NullActionHandler:
    def handle_button(self, event: str) -> None:
        return None


class DeviceSession:
    def __init__(self, action_handler: ActionHandler | None = None):
        self.action_handler = action_handler or NullActionHandler()
        self.device: str | None = None
        self.firmware: str | None = None
        self.last_status: str | None = None
        self._recording: _Recording | None = None

    @property
    def is_recording(self) -> bool:
        return self._recording is not None

    def handle_control(self, message: ControlMessage) -> CompletedAudio | None:
        if isinstance(message, Hello):
            self.device = message.device
            self.firmware = message.firmware
            return None

        if isinstance(message, ButtonEvent):
            self.action_handler.handle_button(message.event)
            return None

        if isinstance(message, AudioStart):
            self._recording = _Recording(
                sample_rate=message.sample_rate,
                channels=message.channels,
                audio_format=message.audio_format,
                pcm=bytearray(),
            )
            return None

        if isinstance(message, AudioStop):
            return self._finish_recording()

        if isinstance(message, DeviceStatus):
            self.last_status = message.state
            return None

        return None

    def handle_binary(self, frame: bytes) -> None:
        if self._recording is None:
            return
        self._recording.pcm.extend(frame)

    def get_recorded_pcm(self) -> bytes:
        if self._recording is None:
            return b""
        return bytes(self._recording.pcm)

    def get_recording_meta(self) -> dict | None:
        if self._recording is None:
            return None
        return {
            "sample_rate": self._recording.sample_rate,
            "channels": self._recording.channels,
            "audio_format": self._recording.audio_format,
        }

    def _finish_recording(self) -> CompletedAudio | None:
        if self._recording is None:
            return None

        recording = self._recording
        self._recording = None
        return CompletedAudio(
            pcm=bytes(recording.pcm),
            sample_rate=recording.sample_rate,
            channels=recording.channels,
            audio_format=recording.audio_format,
        )

