# M5Stack StickS3 Voice Approval Bot

Handheld M5Stack StickS3 controller for Mac-local voice input and Codex/Claude Code approval shortcuts.

The MVP architecture uses Wi-Fi for audio/control transport:

```text
StickS3 mic/buttons -> WebSocket -> Mac helper -> local ASR / desktop automation
```

ESP32-S3 does not support Bluetooth Classic audio profiles, so this project does not try to expose StickS3 as a native macOS Bluetooth microphone. The first implementation streams 16 kHz, 16-bit, mono PCM over WebSocket. Opus compression and BLE pairing/control are deferred until the basic loop is reliable.

## Layout

- `firmware/stick_s3_voice_bot`: StickS3 firmware.
- `mac_helper`: Python Mac helper.
- `docs/plans`: design and implementation notes.

## Development

Run Mac helper tests:

```bash
cd mac_helper
python -m pytest
```

Run the helper placeholder:

```bash
cd mac_helper
./.venv/bin/python -m stick_voice_helper.server --once
```

Build firmware after installing PlatformIO:

```bash
cd firmware/stick_s3_voice_bot
pio run
```

## Run v0.1 over USB serial

Install/update the local helper environment:

```bash
cd mac_helper
./.venv/bin/python -m pip install -e '.[dev]'
```

Check local dependencies and the StickS3 serial port:

```bash
cd mac_helper
./.venv/bin/python -m stick_voice_helper.server doctor
```

Download the default multilingual ASR model:

```bash
cd mac_helper
./.venv/bin/python -m stick_voice_helper.server download-model --model small
```

Run the USB helper:

```bash
cd mac_helper
./.venv/bin/python -m stick_voice_helper.server serial
```

Controls:

- Single click: send approval yes (`y` + Enter).
- Long press: send approval no (`n` + Enter).
- Double click: start/stop voice capture, transcribe locally, paste text.

If macOS blocks key sending or paste, grant Accessibility permission to the terminal/Codex app in System Settings.

## WebSocket Protocol

The helper accepts JSON control messages and binary PCM frames over one WebSocket connection.

StickS3 sends:

```json
{ "type": "hello", "device": "stick-s3", "fw": "0.1.0" }
```

```json
{ "type": "button", "event": "approval_yes" }
```

```json
{ "type": "audio_start", "sample_rate": 16000, "channels": 1, "format": "pcm_s16le" }
```

```json
{ "type": "audio_stop" }
```

Binary frames between `audio_start` and `audio_stop` contain raw little-endian signed 16-bit PCM.
