from stick_voice_helper.protocol import AudioStart, AudioStop, ButtonEvent, Hello
from stick_voice_helper.session import CompletedAudio, DeviceSession


class RecordingActionHandler:
    def __init__(self):
        self.button_events: list[str] = []

    def handle_button(self, event: str) -> None:
        self.button_events.append(event)


def test_audio_start_opens_recording_session():
    session = DeviceSession()

    result = session.handle_control(
        AudioStart(sample_rate=16000, channels=1, audio_format="pcm_s16le")
    )

    assert result is None
    assert session.is_recording


def test_binary_frames_are_appended_only_while_recording():
    session = DeviceSession()

    session.handle_binary(b"ignored")
    session.handle_control(AudioStart(sample_rate=16000, channels=1, audio_format="pcm_s16le"))
    session.handle_binary(b"abc")
    session.handle_binary(b"def")
    completed = session.handle_control(AudioStop())
    session.handle_binary(b"ignored-after-stop")

    assert completed == CompletedAudio(
        pcm=b"abcdef",
        sample_rate=16000,
        channels=1,
        audio_format="pcm_s16le",
    )


def test_audio_stop_closes_session_and_exposes_captured_pcm():
    session = DeviceSession()

    session.handle_control(AudioStart(sample_rate=16000, channels=1, audio_format="pcm_s16le"))
    session.handle_binary(b"\x01\x02\x03\x04")
    completed = session.handle_control(AudioStop())

    assert not session.is_recording
    assert completed is not None
    assert completed.pcm == b"\x01\x02\x03\x04"


def test_button_events_are_routed_to_action_handler():
    actions = RecordingActionHandler()
    session = DeviceSession(action_handler=actions)

    session.handle_control(ButtonEvent(event="approval_yes"))
    session.handle_control(ButtonEvent(event="approval_no"))

    assert actions.button_events == ["approval_yes", "approval_no"]


def test_hello_updates_device_metadata():
    session = DeviceSession()

    session.handle_control(Hello(device="stick-s3", firmware="0.1.0"))

    assert session.device == "stick-s3"
    assert session.firmware == "0.1.0"


def test_get_recorded_pcm_returns_accumulated_bytes():
    session = DeviceSession()

    assert session.get_recorded_pcm() == b""

    session.handle_control(AudioStart(sample_rate=16000, channels=1, audio_format="pcm_s16le"))
    session.handle_binary(b"abc")
    assert session.get_recorded_pcm() == b"abc"

    session.handle_binary(b"def")
    assert session.get_recorded_pcm() == b"abcdef"

    session.handle_control(AudioStop())
    assert session.get_recorded_pcm() == b""


def test_get_recording_meta_returns_metadata_while_recording():
    session = DeviceSession()

    assert session.get_recording_meta() is None

    session.handle_control(AudioStart(sample_rate=16000, channels=1, audio_format="pcm_s16le"))
    meta = session.get_recording_meta()
    assert meta == {"sample_rate": 16000, "channels": 1, "audio_format": "pcm_s16le"}

    session.handle_control(AudioStop())
    assert session.get_recording_meta() is None

