from stick_voice_helper.actions import ActionRecorder
from stick_voice_helper.asr import FakeAsrBackend
from stick_voice_helper.protocol import AudioStart, AudioStop, ButtonEvent
from stick_voice_helper.runtime import BotRuntime


def test_button_events_call_actions():
    actions = ActionRecorder()
    runtime = BotRuntime(action_runner=actions, asr_backend=FakeAsrBackend("ignored"))

    runtime.handle_control(ButtonEvent(event="approval_yes"))
    runtime.handle_control(ButtonEvent(event="approval_no"))

    assert actions.events == [("approval_yes", None), ("approval_no", None)]


def test_audio_stop_transcribes_and_pastes_text():
    actions = ActionRecorder()
    asr = FakeAsrBackend("recognized text")
    runtime = BotRuntime(action_runner=actions, asr_backend=asr)

    runtime.handle_control(AudioStart(sample_rate=16000, channels=1, audio_format="pcm_s16le"))
    runtime.handle_binary(b"\x00\x00\x01\x00")
    runtime.handle_control(AudioStop())

    assert asr.last_audio is not None
    assert asr.last_audio.pcm == b"\x00\x00\x01\x00"
    assert actions.events == [("paste_text", "recognized text")]


