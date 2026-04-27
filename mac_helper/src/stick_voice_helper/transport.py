from __future__ import annotations

import json
from typing import Protocol


class StatusSender(Protocol):
    """Protocol for sending status messages back to the device."""

    def send_status(self, state: str) -> None: ...

    def send_json(self, payload: dict) -> None: ...


class SerialStatusSender:
    """Sends status over USB serial."""

    def __init__(self, serial_port):
        self._serial_port = serial_port

    def send_status(self, state: str) -> None:
        msg = f'{{"type":"status","state":"{state}"}}\n'
        self._serial_port.write(msg.encode("utf-8"))

    def send_json(self, payload: dict) -> None:
        msg = json.dumps(payload, separators=(",", ":")) + "\n"
        self._serial_port.write(msg.encode("utf-8"))


class WebSocketStatusSender:
    """Sends status over WebSocket connection (thread-safe)."""

    def __init__(self, websocket):
        import asyncio
        self._ws = websocket
        self._loop = asyncio.get_running_loop()

    def send_status(self, state: str) -> None:
        import asyncio
        asyncio.run_coroutine_threadsafe(
            self._ws.send(json.dumps({"type": "status", "state": state}, separators=(",", ":"))),
            self._loop,
        )

    def send_json(self, payload: dict) -> None:
        import asyncio
        asyncio.run_coroutine_threadsafe(
            self._ws.send(json.dumps(payload, separators=(",", ":"))),
            self._loop,
        )
