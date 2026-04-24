from stick_voice_helper.actions import ActionRecorder, MacOsActionRunner


def test_recorder_maps_approval_yes_and_no():
    actions = ActionRecorder()

    actions.approval_yes()
    actions.approval_no()

    assert actions.events == [("approval_yes", None), ("approval_no", None)]


def test_recorder_records_pasted_text():
    actions = ActionRecorder()

    actions.paste_text("hello")

    assert actions.events == [("paste_text", "hello")]


def test_macos_runner_builds_yes_no_scripts():
    sent: list[list[str]] = []
    runner = MacOsActionRunner(command_runner=lambda command, **kwargs: sent.append(command))

    runner.approval_yes()
    runner.approval_no()

    assert sent[0] == ["osascript", "-e", 'tell application "System Events" to keystroke "y"', "-e", 'tell application "System Events" to key code 36']
    assert sent[1] == ["osascript", "-e", 'tell application "System Events" to keystroke "n"', "-e", 'tell application "System Events" to key code 36']


def test_macos_runner_pastes_with_pbcopy_and_command_v():
    sent: list[tuple[list[str], str | None]] = []

    def runner(command, **kwargs):
        sent.append((command, kwargs.get("input")))

    actions = MacOsActionRunner(command_runner=runner)

    actions.paste_text("recognized text")

    assert sent == [
        (["pbcopy"], "recognized text"),
        (["osascript", "-e", 'tell application "System Events" to keystroke "v" using command down'], None),
    ]
