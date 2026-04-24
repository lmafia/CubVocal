# M5Stack StickS3 Voice Approval Bot Design

## Goal

Build a handheld M5Stack StickS3 controller that sends voice input to a Mac-local ASR helper, triggers approval commands for Codex/Claude Code, and shows a small animated bot/status UI on the StickS3 screen.

## Hardware Target

The target board is M5Stack StickS3.

- SoC: ESP32-S3-PICO-1-N8R8, dual-core Xtensa LX7 up to 240 MHz
- Memory: 8 MB Flash, 8 MB PSRAM
- Wireless: 2.4 GHz Wi-Fi and Bluetooth LE
- Display: 1.14 inch ST7789P3 LCD, 135 x 240
- Audio: ES8311 mono codec over I2S, MEMS microphone, onboard speaker
- Buttons: KEY1 on GPIO11, KEY2 on GPIO12
- Battery: 250 mAh

ESP32-S3 supports Bluetooth LE but not Bluetooth Classic. That means StickS3 should not try to behave as a traditional macOS Bluetooth microphone using HFP/HSP. The first version should use Wi-Fi for audio transport and optionally BLE later for pairing/control.

## Recommended Architecture

Use Wi-Fi for voice audio and a Mac helper application for ASR and desktop automation.

```text
StickS3
  button events
  mic PCM frames
  screen status
       |
       | Wi-Fi WebSocket
       v
Mac helper
  receives control events
  receives audio stream
  runs local ASR
  pastes text or sends approval keys
```

The first version should stream 16 kHz, 16-bit, mono PCM. Opus can be added after the end-to-end loop is reliable.

## User Interactions

- Single click: send approval yes.
- Long press: send approval no.
- Double click: start or stop voice input.
- Optional second button: cancel recording, retry, or switch mode after the MVP.

The Mac helper maps approval events to configurable actions. The default should be terminal-friendly:

- `approval_yes`: type `y` and press Enter.
- `approval_no`: type `n` and press Enter.
- `voice_text`: paste recognized text into the focused application.

## StickS3 Firmware Components

- Wi-Fi manager: connects to the configured network and reconnects on failure.
- Mac helper discovery: start with static host/port in firmware config; add mDNS later.
- Audio capture: configure ES8311/I2S and capture PCM frames.
- Transport client: WebSocket connection to the Mac helper.
- Button interpreter: debounce, single click, double click, long press.
- UI renderer: bot face/IP animation and status states.
- State machine: idle, connecting, ready, recording, sending, transcribing, success, error.

## Mac Helper Components

- WebSocket server for StickS3 connections.
- Audio session receiver that writes PCM chunks into ASR input buffers.
- Local ASR adapter, initially one backend:
  - `whisper.cpp` for simple deployment, or
  - `mlx-whisper` if targeting Apple Silicon performance.
- Desktop automation adapter:
  - paste recognized text into the focused app,
  - send approval yes/no key sequences.
- Configuration file for ASR model, language, host/port, and approval mappings.
- Minimal status output, later upgraded to a menu bar app.

## Protocol Draft

Use a WebSocket connection with JSON control messages and binary audio frames.

Control messages:

```json
{ "type": "hello", "device": "stick-s3", "fw": "0.1.0" }
{ "type": "button", "event": "approval_yes" }
{ "type": "button", "event": "approval_no" }
{ "type": "audio_start", "sample_rate": 16000, "channels": 1, "format": "pcm_s16le" }
{ "type": "audio_stop" }
{ "type": "status", "state": "ready" }
```

Binary frames between `audio_start` and `audio_stop` contain raw little-endian signed 16-bit PCM.

Mac helper responses:

```json
{ "type": "state", "state": "transcribing" }
{ "type": "state", "state": "success" }
{ "type": "state", "state": "error", "message": "asr timeout" }
{ "type": "transcript", "text": "..." }
```

## Screen Design

Use the 135 x 240 portrait display as a compact status surface.

- Idle: bot face breathing animation, Mac connection indicator, battery.
- Ready: bot eyes open, small "READY" label.
- Recording: red mic indicator, animated mouth/waveform.
- Transcribing: spinner or scanning eye animation.
- Success: brief check animation and recognized text preview if short.
- Yes/No approval: green check or red cross motion.
- Error: compact error icon and reconnect hint.

The bot should be expressive but readable. Avoid dense text; most states should be recognizable at a glance.

## Error Handling

- If Wi-Fi drops, show reconnecting and retry with backoff.
- If the Mac helper is unavailable, keep buttons local and show disconnected.
- If ASR fails, show error and do not paste stale text.
- If recording is too short, discard it.
- If recording exceeds a timeout, auto-stop and send what was captured.

## Testing Strategy

- Firmware unit tests for button gesture classification and state transitions where practical.
- Mac helper tests for protocol parsing, audio session lifecycle, config loading, and approval action mapping.
- A local fake StickS3 client to stream sample PCM files to the helper before flashing hardware.
- End-to-end manual test with StickS3:
  - connect to Mac helper,
  - single click sends yes,
  - long press sends no,
  - double click records and pastes recognized text,
  - disconnect/reconnect recovers cleanly.

## Deferred Features

- Opus compression.
- BLE pairing/control channel.
- macOS menu bar UI.
- mDNS discovery.
- Wake word or always-listening mode.
- IMU gestures.
- On-device VAD.

