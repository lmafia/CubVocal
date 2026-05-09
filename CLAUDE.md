# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

CubVocal — M5Stack StickS3 handheld voice controller. Streams audio from the device to a Mac helper for local ASR (SenseVoiceSmall) and sends desktop automation keystrokes to Codex/Claude Code approval prompts.

Data flow: `StickS3 mic/buttons -> USB Serial or WiFi -> Mac helper -> local ASR / osascript keystrokes`

## Repository Layout

- `firmware/` — ESP32-S3 Arduino firmware (C++, PlatformIO)
- `mac_helper/` — Python Mac helper (packaged with hatchling, src layout)
- `mac_helper/src/stick_voice_helper/` — all Python modules
- `mac_helper/tests/` — pytest tests (mirror source modules)
- `models/` — whisper.cpp GGML model files (gitignored)
- `docs/plans/` — design and implementation notes
- `app/` — cross-platform desktop app (planned)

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

# Run USB serial helper (includes HTTP config page on :8080)
./.venv/bin/python -m stick_voice_helper.server serial

# Run WebSocket server (Wi-Fi mode, includes HTTP config page on :8080)
./.venv/bin/python -m stick_voice_helper.server websocket

# Push WiFi config to device over USB serial
./.venv/bin/python -m stick_voice_helper.server config --ssid "MyWiFi" --password "pass" --host "192.168.1.100"
```

### Firmware

```bash
cd firmware
pio run          # build
pio run -t upload  # flash to device
pio device monitor # serial monitor
```

## Architecture

### Firmware (C++, PlatformIO + Arduino)

`main.cpp` orchestrates five modules:
- **ButtonGestures** — single-click (toggle recording), double-click (approval_yes), long-press (approval_no)
- **AudioCapture** — 16 kHz, 16-bit mono PCM from M5Unified mic
- **DeviceProtocol** — sends JSON control messages and binary PCM chunks over a `Transport`
- **Transport** — abstract interface with `SerialTransport` (USB) and `WebSocketTransport` (WiFi) implementations
- **WifiConfig** — NVS storage for WiFi credentials (Preferences library)
- **DisplayUi** — shows state on the StickS3 screen (including WiFi connection states)

Max recording duration: 15 seconds. Device auto-stops at the limit.

**Boot mode selection**: Device checks NVS at boot. If WiFi config exists → `WebSocketTransport`, otherwise → `SerialTransport`. Hold front button during boot to clear WiFi config and force serial mode.

### Mac Helper (Python 3.11+)

Core modules:
- **protocol.py** — JSON message parsing into typed dataclasses (`Hello`, `ButtonEvent`, `AudioStart`, `AudioStop`, `AudioChunk`, `DeviceStatus`, `WifiConfig`, `ConfigAck`). Union type `ControlMessage`.
- **session.py** — `DeviceSession` state machine: accumulates binary PCM between `audio_start`/`audio_stop`, produces `CompletedAudio`. `ActionHandler` protocol for button callbacks.
- **serial_transport.py** — `SerialFrameReader` reads JSON lines and binary payloads from pyserial. `find_default_port()` scans `/dev/cu.usbmodem*`. Wires `serial_bridge` for HTTP config page.
- **runtime.py** — `BotRuntime` wires `DeviceSession` + `ActionRunner` + `AsrBackend`. Takes `send_status_fn` callable (works with both serial and WebSocket). On completed audio, transcribes and pastes. On button events, dispatches immediately.
- **transport.py** — `StatusSender` protocol with `SerialStatusSender` and `WebSocketStatusSender` implementations.
- **actions.py** — `ActionRunner` protocol with `MacOsActionRunner` (uses osascript/pbcopy) and `ActionRecorder` (test double).
- **asr.py** — `AsrBackend` protocol with `WhisperCppBackend` (writes temp WAV, invokes `whisper-cli`) and `FakeAsrBackend` (test double).
- **web_config.py** — aiohttp HTTP config page. Shows device connection mode (USB/WiFi), allows editing WiFi credentials, pushes config to device via serial or WebSocket. `SerialBridge` for thread-safe serial access.
- **server.py** — CLI entry point. Subcommands: `serial`, `websocket`, `config`, `doctor`.

### Key Design Points

- `ActionRunner` and `AsrBackend` are structural subtypes (Protocol classes), not ABCs. Test doubles (`ActionRecorder`, `FakeAsrBackend`) duck-type without explicit inheritance.
- `MacOsActionRunner` and `WhisperCppBackend` accept an injectable `command_runner` parameter (default `subprocess.run`) for testability.
- Both serial and WebSocket modes have full functionality (ASR + actions + status feedback).
- `BotRuntime` uses `send_status_fn` callable instead of raw serial port — both serial and WebSocket inject their own sender.
- Firmware `Transport` abstract class allows serial/WebSocket to be swapped at boot based on NVS config.
- pytest `pythonpath = ["src"]` so tests import directly from module names without installation.

## Button Mappings

| Gesture     | Action                                |
|-------------|---------------------------------------|
| Single click | Toggle voice capture → ASR → paste   |
| Double click | Send `approval_yes`                   |
| Long press   | Send `approval_no`                    |
| Side button (BtnB) | Send `enter`                   |
| Hold front button at boot | Clear WiFi config, force serial mode |

## macOS Requirements

Accessibility permission for the terminal/app running the helper (needed for osascript keystroke sending). Check with `doctor` subcommand.

<!-- code-review-graph MCP tools -->
## MCP Tools: code-review-graph

**IMPORTANT: This project has a knowledge graph. ALWAYS use the
code-review-graph MCP tools BEFORE using Grep/Glob/Read to explore
the codebase.** The graph is faster, cheaper (fewer tokens), and gives
you structural context (callers, dependents, test coverage) that file
scanning cannot.

### When to use graph tools FIRST

- **Exploring code**: `semantic_search_nodes` or `query_graph` instead of Grep
- **Understanding impact**: `get_impact_radius` instead of manually tracing imports
- **Code review**: `detect_changes` + `get_review_context` instead of reading entire files
- **Finding relationships**: `query_graph` with callers_of/callees_of/imports_of/tests_for
- **Architecture questions**: `get_architecture_overview` + `list_communities`

Fall back to Grep/Glob/Read **only** when the graph doesn't cover what you need.

### Key Tools

| Tool | Use when |
|------|----------|
| `detect_changes` | Reviewing code changes — gives risk-scored analysis |
| `get_review_context` | Need source snippets for review — token-efficient |
| `get_impact_radius` | Understanding blast radius of a change |
| `get_affected_flows` | Finding which execution paths are impacted |
| `query_graph` | Tracing callers, callees, imports, tests, dependencies |
| `semantic_search_nodes` | Finding functions/classes by name or keyword |
| `get_architecture_overview` | Understanding high-level codebase structure |
| `refactor_tool` | Planning renames, finding dead code |

### Workflow

1. The graph auto-updates on file changes (via hooks).
2. Use `detect_changes` for code review.
3. Use `get_affected_flows` to understand impact.
4. Use `query_graph` pattern="tests_for" to check coverage.
