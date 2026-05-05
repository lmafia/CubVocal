# M5Stack StickS3 Voice Approval Bot

Handheld M5Stack StickS3 controller for Mac-local voice input and Codex/Claude Code approval shortcuts.

Supports both USB serial and WiFi (WebSocket) connections — the Mac helper auto-detects which transport the device is using.

```text
StickS3 mic/buttons -> USB Serial or WiFi -> Mac helper -> local ASR / desktop automation
```

## Layout

- `firmware/stick_s3_voice_bot/` — ESP32-S3 Arduino firmware (C++, FreeRTOS tasks)
- `mac_helper/` — Python Mac helper (ASR, actions, web config)
- `docs/plans/` — design and implementation notes

## Quick Start

### Mac Helper

```bash
cd mac_helper

# Install dev dependencies
./.venv/bin/python -m pip install -e '.[dev]'

# Run tests
python -m pytest

# Check dependencies and device connectivity
./.venv/bin/python -m stick_voice_helper.server doctor

# Download ASR model (SenseVoiceSmall)
./.venv/bin/python -m stick_voice_helper.server download-model --model small

# Start server (auto-detects USB or WiFi device)
./.venv/bin/python -m stick_voice_helper.server serial
```

Open `http://localhost:8080/config` for the web dashboard — shows device status, battery, brightness, and WiFi configuration.

### Firmware

```bash
cd firmware/stick_s3_voice_bot
pio run            # build
pio run -t upload  # flash to device
pio device monitor # serial monitor
```

## Button Mappings

| Gesture | Action |
|---------|--------|
| Single click | Toggle voice capture → ASR → paste text |
| Double click | Cancel recording (during Listening state) |
| Long press | Send approval_no (`n` + Enter) |
| Side button (BtnB) single click | Send approval_yes (`y` + Enter) |
| Side button (BtnB) double click | Send enter |
| Hold front button at boot | Clear WiFi config, force serial mode |

## Architecture

### Firmware

Five FreeRTOS tasks communicate via queues and events:

- **TaskInput** — button gesture detection (single/double/long-press)
- **TaskAudioCapture** — mic I2S recording, silence detection
- **TaskPlayback** — speaker beeps (permission prompt, status feedback)
- **TaskTransport** — serial or WebSocket frame I/O
- **TaskState** — device state machine, event routing
- **TaskUi** — display animation

`AudioCapture` encapsulates M5.Mic operations and manages the shared I2S bus handoff between mic and speaker.

### Mac Helper

- **runtime.py** — `BotRuntime` wires session + ASR + actions, handles cancel protocol
- **session.py** — accumulates PCM between `audio_start`/`audio_stop`
- **asr.py** — `SenseVoiceAsrBackend` (FunASR) or `WhisperCppBackend`
- **actions.py** — `MacOsActionRunner` (osascript keystrokes)
- **server.py** — unified startup: serial loop + WebSocket server + web config
- **serial_transport.py** — USB serial frame reader with disconnect detection
- **web_config.py** — aiohttp dashboard, device info, WiFi config push, OTA updates

Both transports always run. The server auto-detects which one the device connects on (via Hello message) and routes status feedback accordingly.

## WiFi Configuration

Push WiFi credentials to the device over USB serial:

```bash
cd mac_helper
./.venv/bin/python -m stick_voice_helper.server config \
  --ssid "MyWiFi" --password "pass" --host "192.168.1.100"
```

Or use the web dashboard — connect device via USB, fill in WiFi settings, click "Save & Push to Device".

## WebSocket Protocol

The helper accepts JSON control messages and binary PCM frames over one WebSocket connection.

StickS3 sends:

```json
{ "type": "hello", "device": "stick-s3", "firmware": "0.1.0" }
```

```json
{ "type": "button", "event": "approval_yes" }
```

```json
{ "type": "audio_start", "sample_rate": 16000, "channels": 1, "audio_format": "pcm_s16le" }
```

```json
{ "type": "audio_stop" }
```

Binary frames between `audio_start` and `audio_stop` contain raw little-endian signed 16-bit PCM.

Mac helper sends status updates:

```json
{ "type": "status", "state": "processing" }
```
