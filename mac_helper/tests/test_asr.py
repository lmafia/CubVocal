import pytest

from stick_voice_helper.asr import FakeAsrBackend, default_sensevoice_model
from stick_voice_helper.session import CompletedAudio


def test_fake_asr_backend_returns_configured_text():
    audio = CompletedAudio(
        pcm=b"\x00\x00\x01\x00",
        sample_rate=16000,
        channels=1,
        audio_format="pcm_s16le",
    )

    backend = FakeAsrBackend("你好 codex")

    assert backend.transcribe(audio) == "你好 codex"
    assert backend.last_audio == audio


def test_default_sensevoice_model_falls_back_to_modelscope_id():
    assert default_sensevoice_model() == "iic/SenseVoiceSmall"


