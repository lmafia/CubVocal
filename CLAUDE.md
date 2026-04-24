# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

M5Stack StickS3 handheld voice approval bot. Streams audio from the device to a Mac helper for local ASR (whisper.cpp) and sends desktop automation keystrokes to Codex/Claude Code approval prompts.

Data flow: `StickS3 mic/buttons -> USB serial -> Mac helper -> whisper.cpp ASR / osascript keystrokes`

## Repository Layout

- `firmware/stick_s3_voice_bot/` — ESP32-S3 Arduino firmware (C++)
- `mac_helper/` — Python Mac helper (packaged with hatchling, src layout)
- `mac_helper/src/stick_voice_helper/` — all Python modules
- `mac_helper/tests/` — pytest tests (mirror source modules)
- `models/` — whisper.cpp GGML model files (gitignored)
- `docs/plans/` — design and implementation notes

## Commands

### Mac Helper

```bash
cd mac_helper

# Install dev dependencies
./.venv/bin/python -m pip install -e '.[dev]'

# Run all tests
python -m pytest

# Run a single test file
python -m pytest tests/test_actions.py

# Run a single test
python -m pytest tests/test_actions.py::test_handle_approval_yes

# Check dependencies and device connectivity
./.venv/bin/python -m stick_voice_helper.server doctor

# Download whisper.cpp ASR model
./.venv/bin/python -m stick_voice_helper.server download-model --model small

# Run USB serial helper (main workflow)
./.venv/bin/python -m stick_voice_helper.server serial

# Run WebSocket server (Wi-Fi mode)
./.venv/bin/python -m stick_voice_helper.server websocket
```

### Firmware

```bash
cd firmware/stick_s3_voice_bot
pio run          # build
pio run -t upload  # flash to device
pio device monitor # serial monitor
```

## Architecture

### Firmware (C++, PlatformIO + Arduino)

`main.cpp` orchestrates four modules:
- **ButtonGestures** — single-click (approval_yes), long-press (approval_no), double-click (toggle recording)
- **AudioCapture** — 16 kHz, 16-bit mono PCM from M5Unified mic
- **SerialProtocol** — sends JSON control messages and binary PCM chunks over USB serial
- **DisplayUi** — shows state on the StickS3 screen

Max recording duration: 15 seconds. Device auto-stops at the limit.

### Mac Helper (Python 3.11+)

Core modules:
- **protocol.py** — JSON message parsing into typed dataclasses (`Hello`, `ButtonEvent`, `AudioStart`, `AudioStop`, `AudioChunk`, `DeviceStatus`). Union type `ControlMessage`.
- **session.py** — `DeviceSession` state machine: accumulates binary PCM between `audio_start`/`audio_stop`, produces `CompletedAudio`. `ActionHandler` protocol for button callbacks.
- **serial_transport.py** — `SerialFrameReader` reads JSON lines and binary payloads from pyserial. `find_default_port()` scans `/dev/cu.usbmodem*`.
- **runtime.py** — `BotRuntime` wires `DeviceSession` + `ActionRunner` + `AsrBackend`. On completed audio, transcribes and pastes. On button events, dispatches immediately.
- **actions.py** — `ActionRunner` protocol with `MacOsActionRunner` (uses osascript/pbcopy) and `ActionRecorder` (test double).
- **asr.py** — `AsrBackend` protocol with `WhisperCppBackend` (writes temp WAV, invokes `whisper-cli`) and `FakeAsrBackend` (test double).
- **server.py** — CLI entry point. Subcommands: `serial`, `websocket`, `doctor`, `download-model`.

### Key Design Points

- `ActionRunner` and `AsrBackend` are structural subtypes (Protocol classes), not ABCs. Test doubles (`ActionRecorder`, `FakeAsrBackend`) duck-type without explicit inheritance.
- `MacOsActionRunner` and `WhisperCppBackend` accept an injectable `command_runner` parameter (default `subprocess.run`) for testability.
- WebSocket mode is simpler (no ASR, no actions) — just echoes state back. Full functionality is in serial mode.
- pytest `pythonpath = ["src"]` so tests import directly from module names without installation.

## Button Mappings (Serial Mode)

| Gesture     | Action                                |
|-------------|---------------------------------------|
| Single click | Send `y` + Enter (approval yes)      |
| Long press   | Send `n` + Enter (approval no)       |
| Double click | Toggle voice capture → ASR → paste   |

## macOS Requirements

Accessibility permission for the terminal/app running the helper (needed for osascript keystroke sending). Check with `doctor` subcommand.
