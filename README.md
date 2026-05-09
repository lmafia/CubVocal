# CubVocal

## 桌上的小黄鸭，开口说话了

程序员桌上都有一只小黄鸭。遇到 bug 说不清的时候，对着鸭子解释一遍。讲着讲着，思路通了。这是几十年来最朴素的调试方法——你需要的不是答案，是一个愿意听你说话的对象。

但小黄鸭不会回应你。它只是沉默地蹲在那里。

2026 年，程序员桌上的对象变了。不再是静态的橡皮玩具，而是一个个 AI Agent。你给它上下文，给它指令，它帮你写代码、做决策、跑流程。

这些 Agent 是幼崽。什么都不懂的 cub。你喂它语料，它学会你的风格。你给它 feedback，它纠正自己的判断。你和它对话越多，它越像你。每个程序员的 Agent 都是从零开始，一点点被养大的。

问题是：你用什么方式喂养它？

键盘打字是冷的。切窗口、复制粘贴、敲 `y` + Enter，每次操作都是一次微小的心流中断。一天几百次 approval，注意力被切碎。

CubVocal 换了一种方式。一个手掌大的设备，屏幕上有只像素猫。按住按钮，对着它说话。你的声音变成文字，直接贴到终端里。不需要键盘，不需要切窗口，不需要离开当前的思考。

```text
你的声音 → CubVocal → 你的 Agent
```

你不是在"使用工具"。你在和你的 Agent 说话。就像当年对着小黄鸭解释 bug 一样——你需要的是一个听得懂你的对象。只不过这次，它真的能回应。

CubVocal 是物理接口，连接你和你的 cub。每一次语音交互都是喂养，每一次 feedback 都在塑造它。用声音养大你的 Agent。

它现在是 cub，但终有一天，它会成为你最默契的搭档。

---

Handheld M5Stack StickS3 controller for Mac-local voice input and Codex/Claude Code approval shortcuts. Supports both USB serial and WiFi (WebSocket) connections — the Mac helper auto-detects which transport the device is using.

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
