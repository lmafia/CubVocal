# M5Stack StickS3 Voice Approval Bot Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Build an MVP where M5Stack StickS3 streams microphone audio to a Mac helper over Wi-Fi, the Mac runs local ASR, and StickS3 button gestures send voice/approval actions.

**Architecture:** StickS3 firmware captures ES8311/I2S PCM audio and sends JSON control messages plus binary PCM frames over WebSocket. A Mac helper receives the stream, runs a pluggable local ASR backend, and uses a desktop automation adapter to paste transcripts or send approval yes/no commands.

**Tech Stack:** StickS3 firmware with Arduino, M5Unified/M5GFX, WebSockets, I2S/ES8311 support. Mac helper with Python 3, `websockets`, local ASR adapter, and macOS automation through AppleScript or a small native bridge.

---

### Task 1: Create Project Skeleton

**Files:**
- Create: `firmware/stick_s3_voice_bot/platformio.ini`
- Create: `firmware/stick_s3_voice_bot/src/main.cpp`
- Create: `mac_helper/pyproject.toml`
- Create: `mac_helper/src/stick_voice_helper/__init__.py`
- Create: `mac_helper/src/stick_voice_helper/server.py`
- Create: `mac_helper/tests/test_protocol.py`
- Create: `README.md`

**Step 1: Create the directory structure**

Create firmware and Mac helper directories exactly as listed above.

**Step 2: Add a minimal PlatformIO config**

Use the M5Stack StickS3 board target if available in the installed PlatformIO registry. If not, start from an ESP32-S3 devkit target and document the board override.

**Step 3: Add a minimal Python package**

Configure `pyproject.toml` with pytest and a console script named `stick-voice-helper`.

**Step 4: Add a placeholder server entrypoint**

Implement `python -m stick_voice_helper.server` so it starts and exits cleanly.

**Step 5: Run basic checks**

Run:

```bash
cd mac_helper
python -m pytest
```

Expected: tests run successfully, even if only placeholder tests exist.

**Step 6: Commit**

```bash
git add README.md firmware mac_helper
git commit -m "chore: scaffold StickS3 voice approval bot"
```

Skip the commit if the workspace is not a git repository.

### Task 2: Define the WebSocket Protocol

**Files:**
- Create: `mac_helper/src/stick_voice_helper/protocol.py`
- Test: `mac_helper/tests/test_protocol.py`
- Modify: `README.md`

**Step 1: Write failing tests for message parsing**

Test these cases:

- valid `hello` message parses,
- valid `button` message parses,
- valid `audio_start` message parses,
- unknown message type is rejected,
- missing required field is rejected.

**Step 2: Run tests and verify failure**

Run:

```bash
cd mac_helper
python -m pytest tests/test_protocol.py -v
```

Expected: FAIL because `protocol.py` does not exist or parser is unimplemented.

**Step 3: Implement protocol dataclasses and parser**

Create dataclasses for `Hello`, `ButtonEvent`, `AudioStart`, `AudioStop`, and `DeviceStatus`. Implement `parse_json_message(raw: str)`.

**Step 4: Run tests and verify pass**

Run:

```bash
cd mac_helper
python -m pytest tests/test_protocol.py -v
```

Expected: PASS.

**Step 5: Document protocol examples**

Add JSON examples to `README.md`.

**Step 6: Commit**

```bash
git add README.md mac_helper/src/stick_voice_helper/protocol.py mac_helper/tests/test_protocol.py
git commit -m "feat: define StickS3 helper protocol"
```

Skip the commit if the workspace is not a git repository.

### Task 3: Implement Mac Helper WebSocket Server

**Files:**
- Modify: `mac_helper/src/stick_voice_helper/server.py`
- Create: `mac_helper/src/stick_voice_helper/session.py`
- Create: `mac_helper/tests/test_session.py`

**Step 1: Write failing tests for session lifecycle**

Test:

- `audio_start` opens a recording session,
- binary frames are appended only while recording,
- `audio_stop` closes the session and exposes captured PCM bytes,
- button events are routed to an action handler.

**Step 2: Run tests and verify failure**

Run:

```bash
cd mac_helper
python -m pytest tests/test_session.py -v
```

Expected: FAIL because session logic is missing.

**Step 3: Implement session model**

Create a `DeviceSession` class with methods for parsed control messages and binary audio frames.

**Step 4: Implement WebSocket server**

Use `websockets` to accept one or more StickS3 clients. Route text frames through `parse_json_message` and binary frames through `DeviceSession`.

**Step 5: Run tests**

Run:

```bash
cd mac_helper
python -m pytest
```

Expected: PASS.

**Step 6: Commit**

```bash
git add mac_helper/src/stick_voice_helper/server.py mac_helper/src/stick_voice_helper/session.py mac_helper/tests/test_session.py
git commit -m "feat: add Mac helper websocket sessions"
```

Skip the commit if the workspace is not a git repository.

### Task 4: Add Local ASR Adapter

**Files:**
- Create: `mac_helper/src/stick_voice_helper/asr.py`
- Create: `mac_helper/tests/test_asr.py`
- Modify: `mac_helper/src/stick_voice_helper/session.py`
- Modify: `mac_helper/pyproject.toml`

**Step 1: Write tests around the ASR interface**

Test that a fake ASR backend receives PCM bytes and returns a transcript.

**Step 2: Implement an interface-first adapter**

Define an `AsrBackend` protocol and a `FakeAsrBackend` for tests. Add a later pluggable `WhisperCppBackend` shell without requiring model installation yet.

**Step 3: Connect ASR to `audio_stop`**

When audio stops, pass captured bytes to the configured ASR backend and emit a transcript event.

**Step 4: Run tests**

Run:

```bash
cd mac_helper
python -m pytest
```

Expected: PASS.

**Step 5: Commit**

```bash
git add mac_helper/src/stick_voice_helper/asr.py mac_helper/src/stick_voice_helper/session.py mac_helper/tests/test_asr.py mac_helper/pyproject.toml
git commit -m "feat: add local ASR adapter interface"
```

Skip the commit if the workspace is not a git repository.

### Task 5: Add Desktop Automation Adapter

**Files:**
- Create: `mac_helper/src/stick_voice_helper/actions.py`
- Create: `mac_helper/tests/test_actions.py`
- Modify: `mac_helper/src/stick_voice_helper/session.py`

**Step 1: Write tests for action mapping**

Test:

- `approval_yes` maps to `y` plus Enter,
- `approval_no` maps to `n` plus Enter,
- transcript text maps to paste action,
- unsupported button event is ignored or reported.

**Step 2: Implement action interface**

Define an `ActionRunner` protocol and a test fake. Implement a macOS runner shell that can later call AppleScript.

**Step 3: Wire actions into session**

Button events call approval actions. Transcript events call paste text.

**Step 4: Run tests**

Run:

```bash
cd mac_helper
python -m pytest
```

Expected: PASS.

**Step 5: Commit**

```bash
git add mac_helper/src/stick_voice_helper/actions.py mac_helper/src/stick_voice_helper/session.py mac_helper/tests/test_actions.py
git commit -m "feat: route approval and transcript actions"
```

Skip the commit if the workspace is not a git repository.

### Task 6: Build StickS3 Button and State MVP

**Files:**
- Modify: `firmware/stick_s3_voice_bot/src/main.cpp`
- Create: `firmware/stick_s3_voice_bot/src/ButtonGestures.h`
- Create: `firmware/stick_s3_voice_bot/src/ButtonGestures.cpp`
- Create: `firmware/stick_s3_voice_bot/src/State.h`

**Step 1: Implement button gesture classifier**

Create a small class that classifies KEY1 events into single click, double click, and long press.

**Step 2: Add serial debug output**

Print `approval_yes`, `approval_no`, and `voice_toggle` events to serial before networking is wired.

**Step 3: Build firmware**

Run:

```bash
cd firmware/stick_s3_voice_bot
pio run
```

Expected: firmware builds successfully.

**Step 4: Manual hardware check**

Flash to StickS3 and confirm serial output for each gesture.

**Step 5: Commit**

```bash
git add firmware/stick_s3_voice_bot
git commit -m "feat: add StickS3 button gesture handling"
```

Skip the commit if the workspace is not a git repository.

### Task 7: Add StickS3 Screen UI

**Files:**
- Modify: `firmware/stick_s3_voice_bot/src/main.cpp`
- Create: `firmware/stick_s3_voice_bot/src/DisplayUi.h`
- Create: `firmware/stick_s3_voice_bot/src/DisplayUi.cpp`

**Step 1: Create display states**

Support idle, connecting, ready, recording, transcribing, success, and error.

**Step 2: Render bot face animation**

Use simple M5GFX drawing primitives for eyes, mouth, connection indicator, and status label.

**Step 3: Build firmware**

Run:

```bash
cd firmware/stick_s3_voice_bot
pio run
```

Expected: firmware builds successfully.

**Step 4: Manual visual check**

Flash and confirm all states are readable on the 135 x 240 display.

**Step 5: Commit**

```bash
git add firmware/stick_s3_voice_bot/src
git commit -m "feat: add StickS3 status display"
```

Skip the commit if the workspace is not a git repository.

### Task 8: Add Wi-Fi and WebSocket Control Messages

**Files:**
- Modify: `firmware/stick_s3_voice_bot/src/main.cpp`
- Create: `firmware/stick_s3_voice_bot/src/Config.h`
- Create: `firmware/stick_s3_voice_bot/src/Transport.h`
- Create: `firmware/stick_s3_voice_bot/src/Transport.cpp`

**Step 1: Add static Wi-Fi and helper config**

Define SSID, password, helper host, and helper port in `Config.h`. Keep secrets out of git by adding a template later if needed.

**Step 2: Connect Wi-Fi**

Show connecting/ready/error states on the display.

**Step 3: Connect WebSocket**

Send a `hello` message after connection.

**Step 4: Send button messages**

Map gestures to JSON button messages.

**Step 5: Build and run helper**

Run:

```bash
cd mac_helper
python -m stick_voice_helper.server
```

Then flash firmware and confirm helper receives `hello` and button events.

**Step 6: Commit**

```bash
git add firmware/stick_s3_voice_bot/src
git commit -m "feat: send StickS3 control messages over websocket"
```

Skip the commit if the workspace is not a git repository.

### Task 9: Add StickS3 Audio Streaming

**Files:**
- Modify: `firmware/stick_s3_voice_bot/src/main.cpp`
- Create: `firmware/stick_s3_voice_bot/src/AudioCapture.h`
- Create: `firmware/stick_s3_voice_bot/src/AudioCapture.cpp`
- Modify: `firmware/stick_s3_voice_bot/src/Transport.cpp`

**Step 1: Configure ES8311/I2S capture**

Capture mono PCM and resample or configure to 16 kHz if the codec path supports it directly.

**Step 2: Send `audio_start`**

On voice toggle start, send the JSON `audio_start` message.

**Step 3: Send binary PCM frames**

Chunk audio into small binary WebSocket frames while recording.

**Step 4: Send `audio_stop`**

On voice toggle stop or timeout, send `audio_stop`.

**Step 5: Test with fake ASR**

Run helper with fake ASR and verify a transcript action is triggered after `audio_stop`.

**Step 6: Commit**

```bash
git add firmware/stick_s3_voice_bot/src mac_helper
git commit -m "feat: stream StickS3 microphone audio"
```

Skip the commit if the workspace is not a git repository.

### Task 10: End-to-End MVP Verification

**Files:**
- Modify: `README.md`
- Create: `docs/manual-test.md`

**Step 1: Document setup**

Write commands for installing Mac helper dependencies, running the helper, configuring firmware, building, and flashing.

**Step 2: Document manual test cases**

Include:

- helper starts,
- StickS3 connects,
- single click sends yes,
- long press sends no,
- double click records audio,
- ASR transcript is pasted,
- helper disconnect recovery.

**Step 3: Run all automated tests**

Run:

```bash
cd mac_helper
python -m pytest
```

Expected: PASS.

**Step 4: Build firmware**

Run:

```bash
cd firmware/stick_s3_voice_bot
pio run
```

Expected: PASS.

**Step 5: Manual hardware verification**

Run through `docs/manual-test.md` on the actual StickS3 and Mac.

**Step 6: Commit**

```bash
git add README.md docs/manual-test.md
git commit -m "docs: add StickS3 MVP verification guide"
```

Skip the commit if the workspace is not a git repository.

