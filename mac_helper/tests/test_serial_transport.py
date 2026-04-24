import json

import pytest

from stick_voice_helper.protocol import AudioChunk, AudioStop, ButtonEvent
from stick_voice_helper.serial_transport import (
    SerialFrameError,
    SerialFrameReader,
    SerialPortConfig,
    run_serial_loop,
)


class FakeSerial:
    def __init__(self, payload: bytes):
        self.payload = bytearray(payload)

    def readline(self) -> bytes:
        newline = self.payload.find(b"\n")
        if newline < 0:
            chunk = bytes(self.payload)
            self.payload.clear()
            return chunk
        chunk = bytes(self.payload[: newline + 1])
        del self.payload[: newline + 1]
        return chunk

    def read(self, count: int) -> bytes:
        chunk = bytes(self.payload[:count])
        del self.payload[:count]
        return chunk

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        return False


def line(payload: dict) -> bytes:
    return json.dumps(payload).encode() + b"\n"


def test_reader_returns_control_messages():
    reader = SerialFrameReader(FakeSerial(line({"type": "button", "event": "approval_yes"})))

    assert reader.read_frame() == ButtonEvent(event="approval_yes")


def test_reader_skips_boot_noise_before_json():
    payload = (
        b"ESP-ROM:esp32s3-20210327\r\n"
        b"[   144][I][M5GFX.cpp:2109] autodetect\r\n"
        + line({"type": "button", "event": "approval_yes"})
    )
    reader = SerialFrameReader(FakeSerial(payload))

    assert reader.read_frame() == ButtonEvent(event="approval_yes")


def test_reader_returns_audio_chunk_payload():
    payload = line({"type": "audio_chunk", "bytes": 4}) + b"abcd"
    reader = SerialFrameReader(FakeSerial(payload))

    assert reader.read_frame() == AudioChunk(byte_count=4)
    assert reader.read_frame() == b"abcd"


def test_reader_rejects_short_audio_chunk():
    payload = line({"type": "audio_chunk", "bytes": 5}) + b"abc"
    reader = SerialFrameReader(FakeSerial(payload))

    assert reader.read_frame() == AudioChunk(byte_count=5)
    with pytest.raises(SerialFrameError, match="short audio chunk"):
        reader.read_frame()


def test_reader_continues_after_audio_chunk():
    payload = (
        line({"type": "audio_chunk", "bytes": 2})
        + b"xy"
        + line({"type": "audio_stop"})
    )
    reader = SerialFrameReader(FakeSerial(payload))

    assert reader.read_frame() == AudioChunk(byte_count=2)
    assert reader.read_frame() == b"xy"
    assert reader.read_frame() == AudioStop()


def test_serial_loop_ignores_idle_timeouts(monkeypatch):
    class TimeoutThenFrame:
        def __init__(self, *args, **kwargs):
            self.calls = 0

        def __enter__(self):
            return self

        def __exit__(self, exc_type, exc, tb):
            return False

        def readline(self):
            self.calls += 1
            if self.calls == 1:
                return b""
            return line({"type": "button", "event": "approval_yes"})

        def read(self, count):
            return b""

    class Runtime:
        def __init__(self):
            self.events = []

        def handle_control(self, frame):
            self.events.append(frame)

        def handle_binary(self, frame):
            self.events.append(frame)

    runtime = Runtime()

    import serial

    monkeypatch.setattr(serial, "Serial", TimeoutThenFrame)

    run_serial_loop(SerialPortConfig(port="/dev/fake"), runtime, stop_after=1)

    assert runtime.events == [ButtonEvent(event="approval_yes")]
