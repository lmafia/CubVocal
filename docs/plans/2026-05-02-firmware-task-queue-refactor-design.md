# Firmware Task/Queue Refactor Design

## Context

The firmware currently works, but `main.cpp` coordinates buttons, UI, audio capture, transport, power management, and OTA directly. This makes new features harder to add and makes resource conflicts, especially mic/speaker/display/transport interactions, harder to reason about.

This refactor applies the task/queue/state-machine architecture from `docs/plans/vibecat_queue_refactor_architecture.md` as architecture guidance only. Current product behavior remains authoritative. Existing firmware features must be preserved.

## Goals

- Keep all existing firmware functionality working.
- Move business decisions into one state-machine task.
- Decouple input, UI, audio capture, transport, power, and OTA through FreeRTOS queues.
- Make state transitions observable with serial debug logs.
- Preserve current protocol compatibility with the Mac helper.
- Reserve architecture space for future TTS playback from Mac to firmware, without implementing playback now.

## Non-goals

- Do not rewrite the Mac helper.
- Do not change the existing serial/WebSocket protocol unless required by the firmware refactor.
- Do not implement TTS playback in this refactor.
- Do not reintroduce sound feedback logic.
- Do not change OTA behavior beyond moving it into the task/queue architecture.

## Preserved behavior

The refactor must preserve:

- USB serial and WiFi/WebSocket boot modes.
- Hold front button during boot to clear WiFi config and force serial mode.
- WiFi config, device config, brightness config, and persistence.
- Audio capture, VAD silence stop, max recording timeout, and binary PCM streaming.
- Current Mac helper status messages and device status reports.
- Battery and brightness status reporting.
- Screen UI states, pixel cat animation, WiFi indicators, battery indicator, and OTA progress.
- Light sleep and screen-off power behavior.
- Button and IMU wake from both `Sleep` and `ScreenOff`.
- OTA over WebSocket, including progress UI and reboot on success.

## Updated button mapping

- BtnA single click: toggle recording.
- BtnA double click: send `enter`.
- BtnA long press: send `approval_no`.
- BtnB single click: send `approval_yes`.
- BtnB double click: send `approval_no`.

BtnB currently uses only `wasPressed()`. After refactor, `TaskInput` should maintain separate `ButtonGestures` instances for BtnA and BtnB.

## Architecture overview

`main.cpp` becomes initialization-only:

```cpp
void setup() {
  M5.begin(config);
  Serial.begin(115200);

  appContextInit(app);
  appQueuesInit(app);
  initSettingsAndTransport(app);
  createAppTasks(app);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
```

Runtime work moves into FreeRTOS tasks:

- `TaskInput`
- `TaskState`
- `TaskUi`
- `TaskTransport`
- `TaskAudioCapture`
- `TaskPower`
- `TaskOta`

Future reserved task:

- `TaskPlayback`

## AppContext

`AppContext` stores shared state and queue handles.

```cpp
struct AppContext {
  DeviceState deviceState;
  NetworkState networkState;

  bool isRecording;
  bool isOtaActive;
  bool playbackReserved;

  uint8_t brightness;
  int batteryPercent;
  int otaProgress;

  char wifiSsid[33];
  char wifiIp[20];

  uint32_t audioSeq;
  uint32_t droppedAudioFrames;

  SemaphoreHandle_t stateMutex;

  QueueHandle_t appEventQueue;
  QueueHandle_t networkOutboxQueue;
  QueueHandle_t audioCommandQueue;
  QueueHandle_t audioFrameQueue;

  QueueHandle_t playbackCommandQueue;
  QueueHandle_t playbackFrameQueue;
};
```

All shared state writes go through `TaskState`. Other tasks may read snapshots under `stateMutex`, then release the mutex before doing IO, display work, network work, OTA, or audio capture.

## State ownership

`TaskState` is the only task that mutates `AppContext` state, including both `deviceState` and `networkState`.

Other tasks do not write shared state directly:

- `TaskInput` emits button events.
- `TaskTransport` emits network and protocol events.
- `TaskPower` emits battery, timeout, and wake events.
- `TaskAudioCapture` emits recording lifecycle events.
- `TaskOta` emits OTA progress, success, and error events.

This keeps state transitions traceable from `TaskState` logs.

## DeviceState

Preserve the existing UI semantics with a business state enum that maps cleanly to `UiState`:

```cpp
enum class DeviceState {
  Booting,
  Ready,
  Connected,
  Listening,
  Processing,
  Sending,
  Done,
  Fail,
  Yes,
  No,
  Wait,
  LowBat,
  Charging,
  Sleep,
  ScreenOff,
  Update,
  Error,
  WifiConnecting,
  WifiConnected,
  WifiReady,
  ConfigSaved,
};
```

`TaskUi` maps `DeviceState` to the existing `UiState` and reuses `DisplayUi`.

## NetworkState

Network state is independent from device state.

```cpp
enum class NetworkState {
  Off,
  SerialReady,
  WiFiConnecting,
  WiFiConnected,
  WebSocketConnecting,
  WebSocketConnected,
  WebSocketDisconnected,
  Error,
};
```

`TaskTransport` reports network changes as events. `TaskState` updates `networkState`.

## AppEvent

All business-relevant events enter `appEventQueue`.

```cpp
enum class AppEventType {
  BootCompleted,

  ButtonASingleClick,
  ButtonADoubleClick,
  ButtonALongPress,
  ButtonBSingleClick,
  ButtonBDoubleClick,

  StartRecordingRequested,
  StopRecordingRequested,
  RecordingStarted,
  RecordingStopped,
  RecordingTimeout,
  SilenceDetected,
  AudioFrameDropped,

  SerialReady,
  WifiConnected,
  WifiDisconnected,
  WsConnected,
  WsDisconnected,

  MacStatusConnected,
  MacStatusDone,
  MacStatusFail,
  MacStatusProcessing,
  MacStatusSending,
  MacStatusError,

  ConfigReceived,
  DeviceConfigReceived,
  BrightnessReceived,

  BatteryTick,
  BatteryLow,
  ChargingChanged,

  IdleTimeout,
  ScreenOffTimeout,
  Wakeup,

  OtaStart,
  OtaProgress,
  OtaComplete,
  OtaError,

  PlaybackStarted,
  PlaybackFinished,
  PlaybackError,
  PlaybackCancelled,
};

struct AppEvent {
  AppEventType type;
  int value;
};
```

Strings and larger payloads should not be passed through `AppEvent` in the first version. Keep text handling in transport/protocol-specific code unless a concrete need appears.

## Queue design

Minimum queues:

```cpp
appEventQueue       = xQueueCreate(32, sizeof(AppEvent));
networkOutboxQueue  = xQueueCreate(16, sizeof(NetworkMessage));
audioCommandQueue   = xQueueCreate(4, sizeof(AudioCommand));
audioFrameQueue     = xQueueCreate(8, sizeof(AudioFrame));

playbackCommandQueue = xQueueCreate(4, sizeof(PlaybackCommand));
playbackFrameQueue   = xQueueCreate(8, sizeof(PlaybackFrame));
```

Overflow policy:

- `appEventQueue`: do not block forever; drop low-priority tick-like events if needed.
- `networkOutboxQueue`: record/log backpressure and emit a state event if needed.
- `audioCommandQueue`: should almost never overflow; log if it does.
- `audioFrameQueue`: drop frame and increment `droppedAudioFrames`.
- `playbackFrameQueue`: reserved; future behavior can drop frames or cancel playback.

## TaskInput

Responsibilities:

- The only task that calls `M5.update()`.
- Read BtnA and BtnB.
- Maintain one `ButtonGestures` detector per button.
- Emit button events into `appEventQueue`.

It must not:

- Change state directly.
- Call `DisplayUi`.
- Send protocol messages.
- Start or stop audio capture directly.
- Call OTA.

Button mapping:

```text
BtnA single -> ButtonASingleClick
BtnA double -> ButtonADoubleClick
BtnA long   -> ButtonALongPress
BtnB single -> ButtonBSingleClick
BtnB double -> ButtonBDoubleClick
```

## TaskState

Responsibilities:

- Consume `appEventQueue`.
- Own all updates to `AppContext` shared state.
- Decide valid state transitions.
- Emit `NetworkMessage` and `AudioCommand`.
- Enforce recording, OTA, sleep, and future playback mutual exclusion.

Examples:

```text
ButtonASingleClick while Ready
  -> deviceState = Listening
  -> isRecording = true
  -> AudioCommand::Start
  -> NetworkMessage::AudioStart
```

```text
ButtonBDoubleClick while not Updating
  -> deviceState = No
  -> NetworkMessage::Button("approval_no")
```

OTA rules:

- OTA can enter from allowed idle states.
- OTA stops recording if necessary.
- OTA blocks new recording and normal approval/enter actions.
- OTA blocks sleep/screen-off transition.

## TaskUi

Responsibilities:

- Read an `AppContext` snapshot under `stateMutex`.
- Map `DeviceState` to existing `UiState`.
- Call existing `DisplayUi` methods.
- Update battery, WiFi indicators, WiFi info, brightness, and OTA progress.
- Render animation at the configured frame interval.

It must not:

- Perform business state transitions.
- Read buttons.
- Send protocol messages.
- Start/stop audio capture.
- Perform OTA.

`DisplayUi` should remain the rendering component, not the business-state owner.

## TaskTransport

Responsibilities:

- Own `SerialTransport` or `WebSocketTransport` and `DeviceProtocol`.
- Pump transport loop.
- Send `NetworkMessage` from `networkOutboxQueue`.
- Send PCM frames from `audioFrameQueue`.
- Receive text messages and convert them to `AppEvent`.
- Receive binary frames and route OTA chunks while OTA is active.
- Emit network events such as `WifiConnected`, `WifiDisconnected`, `WsConnected`, and `WsDisconnected`.

It must not directly modify `AppContext.deviceState` or `AppContext.networkState`.

The existing serial and WebSocket protocol should stay compatible with the Mac helper.

## TaskAudioCapture

Responsibilities:

- Own `AudioCapture`.
- Consume `AudioCommand::Start` and `AudioCommand::Stop`.
- Enable mic only while recording.
- Produce PCM `AudioFrame` items into `audioFrameQueue`.
- Detect max recording timeout.
- Detect VAD silence.
- Emit `RecordingStarted`, `RecordingStopped`, `RecordingTimeout`, or `SilenceDetected` events.
- Track dropped audio frames.

It must not:

- Send WebSocket binary directly.
- Change UI state directly.
- Decide final business state directly.

## TaskPower

Responsibilities:

- Battery checks using the current active/idle/sleep/screen-off intervals.
- Charging and low battery detection.
- Idle timeout detection.
- Screen-off timeout detection.
- IMU/button wake detection in both `Sleep` and `ScreenOff`.
- Emit `BatteryTick`, `BatteryLow`, `ChargingChanged`, `IdleTimeout`, `ScreenOffTimeout`, and `Wakeup`.

Preserve current IMU wake behavior:

- Sleep can wake from BtnA, BtnB, or shake.
- ScreenOff can wake from BtnA, BtnB, or shake.
- ScreenOff checks IMU at about `kScreenOffImuIntervalMs = 300`.
- Shake threshold remains equivalent to current `mag > 2.0f`.

It must not directly call `ui.setState()` or `applyDisplayBrightness()` for state changes. Those changes are decided by `TaskState` and rendered/applied by UI or dedicated state effects.

## TaskOta

Responsibilities:

- Own OTA-specific flow once OTA is active.
- Reuse existing `OtaHandler` where practical.
- Process OTA control messages and binary chunks.
- Emit progress, success, and error events.
- Trigger reboot after successful OTA.

OTA mode rules:

- No new recording.
- No approval/enter actions.
- No sleep/screen-off transition.
- Low-frequency UI update is allowed.
- Progress is visible on the device.

## Future TaskPlayback reservation

This refactor reserves playback architecture for future TTS returned from Mac to firmware. It does not implement playback.

Reserved queues:

- `playbackCommandQueue`
- `playbackFrameQueue`

Reserved protocol direction:

```json
{"type":"playback_start","codec":"pcm_s16le","sample_rate":16000,"channels":1}
```

Binary frames may later carry TTS PCM chunks.

Reserved messages:

```cpp
enum class PlaybackCommandType {
  Start,
  Stop,
  Cancel,
};

struct PlaybackFrame {
  uint32_t seq;
  uint16_t sampleRate;
  uint16_t payloadSize;
  uint8_t payload[AUDIO_FRAME_MAX_BYTES];
};
```

Future mutual exclusion:

```text
AudioCapture active => Playback forbidden
Playback active     => AudioCapture forbidden
OTA active          => both forbidden
```

## Debug logging

Add a small compile-time debug logger:

```cpp
#ifndef APP_DEBUG
#define APP_DEBUG 1
#endif

#if APP_DEBUG
#define APP_LOG(tag, fmt, ...) Serial.printf("[%s] " fmt "\n", tag, ##__VA_ARGS__)
#else
#define APP_LOG(tag, fmt, ...)
#endif
```

Recommended logs:

- State transitions:
  ```text
  [state] Ready -> Listening by ButtonASingleClick
  ```
- Ignored events:
  ```text
  [state] ignore ButtonBSingleClick while Update
  ```
- Transport:
  ```text
  [transport] ws connected
  [transport] text status=done
  ```
- Audio:
  ```text
  [audio] start sample_rate=16000
  [audio] drop count=3
  [audio] stop reason=silence
  ```
- Power:
  ```text
  [power] idle timeout
  [power] imu wakeup mag=2.34
  ```
- OTA:
  ```text
  [ota] progress=42
  [ota] success rebooting
  ```

Optional low-frequency heartbeat:

```text
[hb] state=Ready net=WebSocketConnected rec=0 ota=0 q_app=0 q_audio=0 heap=...
```

## File layout

New files:

```text
src/AppContext.h/.cpp
src/AppEvents.h
src/AppStateMachine.h/.cpp
src/AppQueues.h/.cpp
src/AppDebug.h

src/tasks/TaskInput.h/.cpp
src/tasks/TaskState.h/.cpp
src/tasks/TaskUi.h/.cpp
src/tasks/TaskTransport.h/.cpp
src/tasks/TaskAudioCapture.h/.cpp
src/tasks/TaskPower.h/.cpp
src/tasks/TaskOta.h/.cpp

src/messages/NetworkMessage.h
src/messages/AudioCommand.h
src/messages/AudioFrame.h
src/messages/PlaybackMessage.h
```

Reuse existing files:

```text
ButtonGestures
DisplayUi
AudioCapture
DeviceProtocol
SerialTransport
WebSocketTransport
WifiConfig
DeviceSettings
OtaHandler
```

## Implementation sequence

Even though the target architecture is FreeRTOS tasks/queues, implementation should keep the tree buildable after each step:

1. Add base types: `AppContext`, events, messages, queues, debug logger.
2. Add task skeletons that start and idle safely.
3. Move button handling into `TaskInput`.
4. Move business state decisions into `TaskState`.
5. Move display updates into `TaskUi`.
6. Move transport send/receive into `TaskTransport`.
7. Move audio capture into `TaskAudioCapture`.
8. Move battery, idle, screen-off, and IMU wake into `TaskPower`.
9. Move OTA active flow into `TaskOta`.
10. Remove old loop orchestration from `main.cpp`.

## Validation checklist

- Firmware build passes.
- USB serial mode boots.
- WiFi/WebSocket mode boots.
- Hold BtnA during boot clears WiFi config and forces serial mode.
- BtnA single toggles recording.
- BtnA double sends `enter`.
- BtnA long sends `approval_no`.
- BtnB single sends `approval_yes`.
- BtnB double sends `approval_no`.
- Audio recording streams PCM to Mac.
- VAD and max recording timeout still stop recording.
- ASR result still pastes and device reaches done/fail/error states correctly.
- Battery, brightness, state, WiFi info, and OTA progress report correctly.
- UI animations and indicators render correctly.
- Sleep and ScreenOff both wake via buttons.
- Sleep and ScreenOff both wake via IMU shake.
- OTA Web upload still works.
- OTA blocks recording and approval/enter actions.
- OTA success reboots.

## Risk controls

- No queue send should block forever in normal operation.
- Mutex critical sections must only copy/read/write state, never perform IO.
- Audio frame queue overflow is allowed but must be counted.
- State transitions must be logged in `TaskState`.
- Transport events must become `AppEvent`s instead of direct state writes.
- TTS playback stays as reserved structure only in this refactor.
