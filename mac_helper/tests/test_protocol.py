import json

import pytest

from stick_voice_helper.protocol import (
    AudioChunk,
    AudioStart,
    ButtonEvent,
    Hello,
    ProtocolError,
    parse_json_message,
)


def test_valid_hello_message_parses():
    message = parse_json_message(
        json.dumps({"type": "hello", "device": "stick-s3", "fw": "0.1.0"})
    )

    assert message == Hello(device="stick-s3", firmware="0.1.0")


def test_valid_button_message_parses():
    message = parse_json_message(
        json.dumps({"type": "button", "event": "approval_yes"})
    )

    assert message == ButtonEvent(event="approval_yes")


def test_valid_audio_start_message_parses():
    message = parse_json_message(
        json.dumps(
            {
                "type": "audio_start",
                "sample_rate": 16000,
                "channels": 1,
                "format": "pcm_s16le",
            }
        )
    )

    assert message == AudioStart(
        sample_rate=16000,
        channels=1,
        audio_format="pcm_s16le",
    )


def test_valid_audio_chunk_message_parses():
    message = parse_json_message(json.dumps({"type": "audio_chunk", "bytes": 400}))

    assert message == AudioChunk(byte_count=400)


def test_unknown_message_type_is_rejected():
    with pytest.raises(ProtocolError, match="unknown message type"):
        parse_json_message(json.dumps({"type": "reboot"}))


def test_missing_required_field_is_rejected():
    with pytest.raises(ProtocolError, match="missing required field"):
        parse_json_message(json.dumps({"type": "button"}))


def test_negative_audio_chunk_size_is_rejected():
    with pytest.raises(ProtocolError, match="field must be a positive integer"):
        parse_json_message(json.dumps({"type": "audio_chunk", "bytes": -1}))
