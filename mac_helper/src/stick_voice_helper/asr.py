from __future__ import annotations

from typing import Protocol

from stick_voice_helper.session import CompletedAudio


class AsrBackend(Protocol):
    def transcribe(self, audio: CompletedAudio) -> str:
        """Return recognized text for captured audio."""


class FakeAsrBackend:
    def __init__(self, transcript: str = "") -> None:
        self.transcript = transcript
        self.last_audio: CompletedAudio | None = None

    def transcribe(self, audio: CompletedAudio) -> str:
        self.last_audio = audio
        return self.transcript


class SenseVoiceAsrBackend:
    """SenseVoice ASR backend using FunASR Python SDK."""

    def __init__(
        self,
        model: str = "iic/SenseVoiceSmall",
        language: str = "auto",
        device: str = "cpu",
    ) -> None:
        self.model_name = model
        self.language = language
        self.device = device
        self._model = None
        print(f"[asr] loading model {self.model_name} ...")
        self._ensure_model()
        print("[asr] model ready")

    def _ensure_model(self):
        if self._model is not None:
            return
        from funasr import AutoModel

        self._model = AutoModel(
            model=self.model_name,
            trust_remote_code=True,
            vad_model="fsmn-vad",
            vad_kwargs={"max_single_segment_time": 30000},
            device=self.device,
        )

    def transcribe(self, audio: CompletedAudio) -> str:
        if audio.audio_format != "pcm_s16le":
            raise ValueError(f"unsupported audio format: {audio.audio_format}")

        self._ensure_model()

        import numpy as np

        samples = np.frombuffer(audio.pcm, dtype=np.int16).astype(np.float32) / 32768.0

        if len(samples) == 0:
            return ""

        res = self._model.generate(
            input=samples,
            cache={},
            language=self.language,
            use_itn=True,
            batch_size_s=60,
            merge_vad=True,
            merge_length_s=15,
        )

        if not res:
            return ""

        from funasr.utils.postprocess_utils import rich_transcription_postprocess

        text = rich_transcription_postprocess(res[0]["text"])
        return text.strip()
