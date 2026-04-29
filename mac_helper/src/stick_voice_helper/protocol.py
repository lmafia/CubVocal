from __future__ import annotations

from dataclasses import dataclass
import json
from typing import Any


class ProtocolError(ValueError):
    """Raised when a StickS3 protocol message is malformed."""


@dataclass(frozen=True)
class Hello:
    device: str
    firmware: str


@dataclass(frozen=True)
class ButtonEvent:
    event: str


@dataclass(frozen=True)
class AudioStart:
    sample_rate: int
    channels: int
    audio_format: str


@dataclass(frozen=True)
class AudioStop:
    pass


@dataclass(frozen=True)
class AudioChunk:
    byte_count: int


@dataclass(frozen=True)
class DeviceStatus:
    state: str
    battery: int = -1
    brightness: int = -1
    ota_progress: int = -1


@dataclass(frozen=True)
class WifiConfig:
    wifi_ssid: str
    wifi_password: str
    server_host: str
    server_port: int


@dataclass(frozen=True)
class ConfigAck:
    status: str


@dataclass(frozen=True)
class OtaBegin:
    size: int
    sha256: str
    version: str


@dataclass(frozen=True)
class OtaChunk:
    offset: int
    byte_count: int


@dataclass(frozen=True)
class OtaEnd:
    pass


@dataclass(frozen=True)
class OtaAbort:
    pass


ControlMessage = Hello | ButtonEvent | AudioStart | AudioStop | AudioChunk | DeviceStatus | WifiConfig | ConfigAck | OtaBegin | OtaChunk | OtaEnd | OtaAbort


def parse_json_message(raw: str) -> ControlMessage:
    try:
        payload = json.loads(raw)
    except json.JSONDecodeError as exc:
        raise ProtocolError("invalid json") from exc

    if not isinstance(payload, dict):
        raise ProtocolError("message must be a json object")

    message_type = _required_str(payload, "type")

    if message_type == "hello":
        return Hello(
            device=_required_str(payload, "device"),
            firmware=_required_str(payload, "fw"),
        )
    if message_type == "button":
        return ButtonEvent(event=_required_str(payload, "event"))
    if message_type == "audio_start":
        return AudioStart(
            sample_rate=_required_int(payload, "sample_rate"),
            channels=_required_int(payload, "channels"),
            audio_format=_required_str(payload, "format"),
        )
    if message_type == "audio_stop":
        return AudioStop()
    if message_type == "audio_chunk":
        return AudioChunk(byte_count=_required_positive_int(payload, "bytes"))
    if message_type == "status":
        return DeviceStatus(
            state=_required_str(payload, "state"),
            battery=payload.get("battery", -1),
            brightness=payload.get("brightness", -1),
            ota_progress=payload.get("ota_progress", -1),
        )
    if message_type == "config":
        return WifiConfig(
            wifi_ssid=_required_str(payload, "wifi_ssid"),
            wifi_password=_required_str(payload, "wifi_password"),
            server_host=_required_str(payload, "server_host"),
            server_port=_required_int(payload, "server_port"),
        )
    if message_type == "config_ack":
        return ConfigAck(status=_required_str(payload, "status"))
    if message_type == "ota_begin":
        return OtaBegin(
            size=_required_positive_int(payload, "size"),
            sha256=_required_str(payload, "sha256"),
            version=_required_str(payload, "version"),
        )
    if message_type == "ota_chunk":
        return OtaChunk(
            offset=_required_int(payload, "offset"),
            byte_count=_required_positive_int(payload, "bytes"),
        )
    if message_type == "ota_end":
        return OtaEnd()
    if message_type == "ota_abort":
        return OtaAbort()

    raise ProtocolError(f"unknown message type: {message_type}")


def _required_str(payload: dict[str, Any], field: str) -> str:
    value = _required(payload, field)
    if not isinstance(value, str) or not value:
        raise ProtocolError(f"field must be a non-empty string: {field}")
    return value


def _required_int(payload: dict[str, Any], field: str) -> int:
    value = _required(payload, field)
    if isinstance(value, bool) or not isinstance(value, int):
        raise ProtocolError(f"field must be an integer: {field}")
    return value


def _required_positive_int(payload: dict[str, Any], field: str) -> int:
    value = _required_int(payload, field)
    if value <= 0:
        raise ProtocolError(f"field must be a positive integer: {field}")
    return value


def _required(payload: dict[str, Any], field: str) -> Any:
    if field not in payload:
        raise ProtocolError(f"missing required field: {field}")
    return payload[field]
