from __future__ import annotations

from typing import Protocol
import subprocess


class ActionRunner(Protocol):
    def approval_yes(self) -> None:
        """Approve the active prompt."""

    def approval_no(self) -> None:
        """Reject the active prompt."""

    def paste_text(self, text: str) -> None:
        """Paste text into the focused application."""

    def send_enter(self) -> None:
        """Send Enter key."""


class ActionRecorder:
    def __init__(self) -> None:
        self.events: list[tuple[str, str | None]] = []

    def approval_yes(self) -> None:
        self.events.append(("approval_yes", None))

    def approval_no(self) -> None:
        self.events.append(("approval_no", None))

    def paste_text(self, text: str) -> None:
        self.events.append(("paste_text", text))

    def send_enter(self) -> None:
        self.events.append(("send_enter", None))


class MacOsActionRunner:
    def __init__(self, command_runner=subprocess.run):
        self._run = command_runner

    def approval_yes(self) -> None:
        self._send_key_and_enter("y")

    def approval_no(self) -> None:
        self._send_key_and_enter("n")

    def paste_text(self, text: str) -> None:
        self._run(["pbcopy"], input=text, text=True, check=True)
        self._run(
            [
                "osascript",
                "-e",
                'tell application "System Events" to keystroke "v" using command down',
            ],
            check=True,
        )

    def _send_key_and_enter(self, key: str) -> None:
        self._run(
            [
                "osascript",
                "-e",
                f'tell application "System Events" to keystroke "{key}"',
                "-e",
                'tell application "System Events" to key code 36',
            ],
            check=True,
        )

    def send_enter(self) -> None:
        self._run(
            [
                "osascript",
                "-e",
                'tell application "System Events" to key code 36',
            ],
            check=True,
        )


def handle_button_event(actions: ActionRunner, event: str) -> bool:
    if event == "approval_yes":
        actions.approval_yes()
        return True
    if event == "approval_no":
        actions.approval_no()
        return True
    if event == "enter":
        actions.send_enter()
        return True
    return False
