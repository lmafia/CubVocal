# ESP32-S3 / M5Stack VibeCat 项目重构架构设计说明

> 读者：负责重构当前项目的 Coding Agent / AI 编程 Agent  
> 项目现状：项目已经有一版可运行实现，包含按键、屏幕 UI、Wi-Fi、WebSocket 语音传输、Mac 通信、OTA 等能力。  
> 重构目标：不要推翻重写，而是在保留现有功能的基础上，引入事件队列和状态机，降低模块耦合，方便后续继续扩展。

---

## 1. 项目背景

这是一个基于 ESP32-S3 / M5Stack StickS3 的智能硬件设备。

主要功能包括：

1. 按键交互：
   - 单击：YES / approve
   - 双击：开始语音输入
   - 长按：NO / reject

2. 屏幕 UI：
   - 像素猫状态动画
   - 显示 ready / listening / sending / done / error / sleep / updating 等状态

3. 音频：
   - 麦克风采集语音
   - 通过 WebSocket 向 Mac 传输语音数据
   - 播放按键或状态提示音

4. 网络：
   - Wi-Fi 连接
   - WebSocket 与 Mac 通信
   - WebSocket 既用于控制消息，也用于传输语音数据

5. OTA：
   - 支持固件更新
   - OTA 期间需要进入特殊维护状态

---

## 2. 重构总原则

本次重构不是重写项目，而是做架构整理。

核心原则：

```text
保留现有功能
保留现有可用代码
逐步把直接调用改为事件队列
把状态切换集中到 StateMachine
把 UI、音频、通信、OTA、按键解耦
```

重构后应尽量做到：

```text
Button 不直接操作 UI
Button 不直接发 WebSocket
Button 不直接播放音效

UI 不决定业务逻辑
UI 只根据状态渲染

WebSocket 不直接修改 UI
WebSocket 收到消息后转成事件

Mic 不直接关心业务状态
Mic 只在被允许时采集音频并投递音频帧

OTA 不和普通业务流程混在一起
OTA 是特殊维护模式
```

---

## 3. 推荐总体架构

目标架构如下：

```text
                  ┌──────────────────┐
                  │   Button Task     │
                  └────────┬─────────┘
                           │ AppEvent
                           ↓
                  ┌──────────────────┐
                  │  AppEventQueue   │
                  └────────┬─────────┘
                           ↓
                  ┌──────────────────┐
                  │  StateMachine    │
                  └───────┬────┬─────┘
                          │    │
       ┌──────────────────┘    └──────────────────┐
       ↓                                           ↓
┌──────────────┐                           ┌────────────────┐
│ currentState │                           │ NetworkOutbox  │
└──────┬───────┘                           └───────┬────────┘
       ↓                                           ↓
┌──────────────┐                           ┌────────────────┐
│   UI Task    │                           │ WebSocket Task │
└──────────────┘                           └───────┬────────┘
                                                   ↑
                                           ┌───────┴────────┐
                                           │ AudioFrameQueue│
                                           └───────┬────────┘
                                                   ↑
                                           ┌───────┴────────┐
                                           │    Mic Task    │
                                           └────────────────┘

                  ┌──────────────────┐
                  │  AudioFeedback   │
                  │      Task        │
                  └──────────────────┘

                  ┌──────────────────┐
                  │    OTA Service   │
                  └──────────────────┘
```

---

## 4. 核心模块边界

### 4.1 Button Task

职责：

```text
读取按键
识别单击 / 双击 / 长按
把结果投递为 AppEvent
```

不应该做：

```text
不直接改 currentState
不直接画屏幕
不直接播放声音
不直接发送 WebSocket
不直接启动 OTA
```

示例事件：

```text
ButtonSingleClick
ButtonDoubleClick
ButtonLongPress
```

---

### 4.2 StateMachine

职责：

```text
系统唯一的业务状态切换入口
接收 AppEvent
根据当前状态和事件决定下一个状态
产生副作用意图：
  - 发音效事件
  - 发网络消息
  - 开始/停止录音
  - 进入/退出 OTA 维护状态
```

StateMachine 可以修改：

```text
currentState
isRecording
isOtaRunning
```

StateMachine 可以投递：

```text
AudioFeedbackEvent
NetworkMessage
```

StateMachine 不应该：

```text
直接操作屏幕
直接调用 WebSocket 库发送数据
直接读取麦克风
直接执行 OTA 下载细节
```

---

### 4.3 UI Task

职责：

```text
定时读取 currentState
读取 networkState / battery / otaProgress 等只读状态
根据状态绘制屏幕
播放像素猫动画帧
```

不应该做：

```text
不处理业务状态流转
不发送网络消息
不启动录音
不启动 OTA
```

UI 是状态的投影，不是状态的来源。

---

### 4.4 Mic Task

职责：

```text
当 isRecording == true 时采集音频
把音频切成 frame
投递到 AudioFrameQueue
记录 dropped frame
```

不应该做：

```text
不直接发 WebSocket
不直接解析 ASR 结果
不直接切换 UI 状态
```

Mic Task 应该尽量稳定、低阻塞。

---

### 4.5 WebSocket Task

职责：

```text
维护 WebSocket 连接
发送控制消息
发送音频 binary frame
接收 Mac 回传消息
把 Mac 消息转换为 AppEvent
```

WebSocket 承载两类数据：

```text
Text Frame: JSON 控制消息
Binary Frame: 音频数据
```

WebSocket Task 不应该直接操作 UI。  
它收到 Mac 消息后，应转换为 AppEvent 投递给 StateMachine。

---

### 4.6 AudioFeedback Task

职责：

```text
播放按键音
播放状态提示音
播放错误音
播放完成音
```

注意：这里的 AudioFeedback 是“提示音”，不是麦克风录音。

不应该做：

```text
不采集麦克风
不参与 WebSocket 音频流
不修改业务状态
```

---

### 4.7 OTA Service

职责：

```text
检查 OTA
执行 OTA
上报 OTA 进度
OTA 成功后重启
OTA 失败后上报错误
```

OTA 是特殊维护模式。

OTA 期间：

```text
禁止开始录音
禁止普通 YES / NO / VOICE 操作
可以低频刷新 UI
可以上报 OTA progress
不进入 sleep
不播放长音频
```

---

## 5. 状态设计

推荐主状态：

```cpp
enum class DeviceState {
    Booting,
    Ready,
    Listening,
    StreamingAudio,
    WaitingAsr,
    Sending,
    Done,
    Yes,
    No,
    Error,
    Sleep,
    Updating
};
```

状态含义：

| 状态 | 含义 |
|---|---|
| Booting | 设备启动中 |
| Ready | 待机，可接收按键 |
| Listening | 准备开始录音 / 进入听音模式 |
| StreamingAudio | 正在通过 WebSocket 传输语音 |
| WaitingAsr | 语音结束，等待 Mac/ASR 返回 |
| Sending | Mac 正在把文本发送给目标应用 |
| Done | 操作完成 |
| Yes | 已触发 approve |
| No | 已触发 reject |
| Error | 错误状态 |
| Sleep | 睡眠 / 低亮度 |
| Updating | OTA 更新中 |

---

## 6. 网络状态应独立

不要把 Wi-Fi / WebSocket 连接状态混入 DeviceState。

推荐：

```cpp
enum class NetworkState {
    Off,
    WiFiConnecting,
    WiFiConnected,
    WebSocketConnecting,
    WebSocketConnected,
    WebSocketDisconnected,
    Error
};
```

原因：

```text
设备可以 Ready，同时 WebSocket 已连接
设备可以 StreamingAudio，同时 WebSocket 已连接
设备可以 Error，但 Wi-Fi 仍然连接
设备可以 Updating，同时网络仍然可用
```

---

## 7. AppContext 建议

集中保存全局状态和队列句柄。

```cpp
struct AppContext {
    volatile DeviceState currentState;
    volatile NetworkState networkState;

    volatile bool isRecording;
    volatile bool isOtaRunning;
    volatile bool isConnectedToMac;
    volatile bool audioBackpressure;

    uint8_t batteryPercent;
    uint8_t brightness;

    uint32_t audioSeq;
    uint32_t droppedAudioFrames;
    uint8_t otaProgress;

    QueueHandle_t appEventQueue;
    QueueHandle_t audioFeedbackQueue;
    QueueHandle_t networkOutboxQueue;
    QueueHandle_t audioFrameQueue;
};
```

注意：

```text
AppContext 是共享状态
复杂读写需要注意并发安全
第一版可用 volatile + 简单读写
后续可加 mutex
```

---

## 8. 事件系统设计

### 8.1 AppEvent

所有业务事件进入 AppEventQueue。

```cpp
enum class AppEventType {
    None,

    BootCompleted,

    ButtonSingleClick,
    ButtonDoubleClick,
    ButtonLongPress,

    RecordingStarted,
    RecordingStopped,
    AudioFrameDropped,

    WsConnected,
    WsDisconnected,

    MacAck,
    MacAsrStarted,
    MacAsrPartial,
    MacAsrFinal,
    MacTaskDone,
    MacError,

    OtaStartRequested,
    OtaStarted,
    OtaProgress,
    OtaSuccess,
    OtaFailed,

    BatteryLow,
    BatteryCritical,

    IdleTimeout,
    Wakeup
};

struct AppEvent {
    AppEventType type;
    int value;
};
```

如果需要携带文本，例如 ASR partial/final，可以后续扩展为：

```cpp
struct AppEvent {
    AppEventType type;
    int value;
    char text[128];
};
```

第一版可以避免复杂字符串传递，只把文本留在 Mac 端处理。

---

### 8.2 AudioFeedbackEvent

```cpp
enum class AudioFeedbackEvent {
    Click,
    ListenStart,
    Send,
    Success,
    Error,
    No,
    Sleep,
    Wakeup
};
```

---

### 8.3 NetworkMessage

StateMachine 不直接调用 WebSocket，而是投递 NetworkMessage。

```cpp
enum class NetworkMessageType {
    Hello,
    Heartbeat,
    ActionYes,
    ActionNo,
    AudioStart,
    AudioEnd,
    StateReport,
    OtaProgress,
    Log
};

struct NetworkMessage {
    NetworkMessageType type;
    int value;
};
```

---

### 8.4 AudioFrame

WebSocket 传输语音时，音频数据单独走 AudioFrameQueue。

推荐第一版使用 PCM16。

```cpp
constexpr size_t AUDIO_FRAME_MAX_BYTES = 1280;

struct AudioFrame {
    uint32_t seq;
    uint32_t timestampMs;
    uint16_t sampleRate;
    uint8_t channels;
    uint8_t bitsPerSample;
    uint16_t payloadSize;
    bool isLast;
    uint8_t payload[AUDIO_FRAME_MAX_BYTES];
};
```

推荐音频参数：

```text
sample_rate: 16000 Hz
channels: 1
format: PCM16 little-endian
frame_ms: 20ms 或 40ms
```

---

## 9. WebSocket 协议边界

WebSocket 需要支持：

```text
JSON Text Frame
Binary Audio Frame
```

### 9.1 JSON Text Frame

用于控制消息。

ESP32 → Mac：

```json
{
  "type": "hello",
  "device_id": "vibecat-001",
  "fw": "0.2.0"
}
```

```json
{
  "type": "audio_start",
  "session_id": "rec-123456",
  "codec": "pcm_s16le",
  "sample_rate": 16000,
  "channels": 1,
  "frame_ms": 20
}
```

```json
{
  "type": "audio_end",
  "session_id": "rec-123456",
  "last_seq": 120,
  "dropped_frames": 0
}
```

```json
{
  "type": "action",
  "action": "yes"
}
```

```json
{
  "type": "action",
  "action": "no"
}
```

Mac → ESP32：

```json
{
  "type": "asr",
  "status": "started"
}
```

```json
{
  "type": "asr",
  "status": "final",
  "text": "帮我运行测试"
}
```

```json
{
  "type": "task",
  "status": "done"
}
```

```json
{
  "type": "error",
  "code": "asr_failed",
  "message": "ASR timeout"
}
```

---

### 9.2 Binary Frame

用于传输 PCM 音频。

第一版可以直接发 PCM payload。  
更推荐带简单 header：

```text
magic: 2 bytes     "VC"
version: 1 byte    1
type: 1 byte       1 = audio
seq: 4 bytes
timestamp: 4 bytes
payload: PCM bytes
```

Mac 端收到 binary frame 后：

```text
解析 header
检查 seq 是否连续
取出 PCM payload
写入 ASR stream 或保存为 wav 测试
```

---

## 10. 主要业务流程

### 10.1 单击 YES

```text
Button Task
  → AppEvent::ButtonSingleClick
  → StateMachine
  → currentState = Yes
  → AudioFeedbackEvent::Click
  → NetworkMessage::ActionYes
  → WebSocket Task 发送 JSON
  → Mac 返回 ack / done
  → StateMachine
  → currentState = Done
  → AudioFeedbackEvent::Success
```

---

### 10.2 长按 NO

```text
Button Task
  → AppEvent::ButtonLongPress
  → StateMachine
  → currentState = No
  → AudioFeedbackEvent::No
  → NetworkMessage::ActionNo
  → WebSocket Task 发送 JSON
  → Mac 返回 ack / done
  → StateMachine
  → currentState = Done
```

---

### 10.3 双击开始语音

```text
Button Task
  → AppEvent::ButtonDoubleClick
  → StateMachine
  → currentState = Listening
  → AudioFeedbackEvent::ListenStart
  → NetworkMessage::AudioStart
  → isRecording = true
  → currentState = StreamingAudio
  → Mic Task 开始投递 AudioFrame
  → WebSocket Task 发送 Binary PCM
```

---

### 10.4 结束语音

结束方式可以是：

```text
再次点击
超时
VAD 检测静音
Mac 请求停止
```

流程：

```text
StopRecording event
  → StateMachine
  → isRecording = false
  → NetworkMessage::AudioEnd
  → currentState = WaitingAsr
  → Mac 返回 asr final
  → currentState = Sending
  → Mac 返回 task done
  → currentState = Done
```

---

### 10.5 OTA

```text
Mac / UI / 定时检查触发 OTA
  → AppEvent::OtaStartRequested
  → StateMachine 检查当前状态
  → 只有 Ready / Sleep 可进入 OTA
  → currentState = Updating
  → isOtaRunning = true
  → isRecording = false
  → 清空 audioFrameQueue
  → OtaService 执行 OTA
  → OtaProgress 事件更新 UI
  → OtaSuccess 后重启
```

OTA 期间禁止：

```text
开始录音
发送 YES / NO
普通音频流
进入 sleep
大量 UI 刷新
```

---

## 11. 队列建议

推荐最小队列：

```cpp
app.appEventQueue = xQueueCreate(32, sizeof(AppEvent));
app.audioFeedbackQueue = xQueueCreate(8, sizeof(AudioFeedbackEvent));
app.networkOutboxQueue = xQueueCreate(16, sizeof(NetworkMessage));
app.audioFrameQueue = xQueueCreate(8, sizeof(AudioFrame));
```

说明：

```text
AppEventQueue：低频业务事件
AudioFeedbackQueue：提示音事件
NetworkOutboxQueue：待发送控制消息
AudioFrameQueue：高频音频帧
```

不要把音频帧放进 AppEventQueue。

---

## 12. 任务建议

| Task | 主要职责 | 优先级建议 |
|---|---|---|
| TaskButton | 按键扫描与事件投递 | 中高 |
| TaskState | 状态机事件处理 | 高 |
| TaskUI | 屏幕刷新和动画 | 低 |
| TaskMic | 录音采集 | 高 |
| TaskWebSocket | WS loop、JSON、binary audio | 高 |
| TaskAudioFeedback | 播放提示音 | 中 |
| TaskPower | 电量和亮度管理 | 低 |

优先级只是建议，需要根据现有项目实测。

---

## 13. 重构迁移策略

请不要一次性大改。

推荐分阶段迁移。

---

### Phase 1：抽出状态和事件

目标：

```text
新增 DeviceState
新增 AppEvent
新增 AppContext
新增 appEventQueue
```

保留现有功能，但新增一个 StateMachine 框架。

验收标准：

```text
项目可编译
现有功能不坏
状态枚举集中在一个地方
```

---

### Phase 2：按键改为事件投递

把现有按键逻辑从：

```text
按键回调里直接调用 UI / WS / 音效
```

改成：

```text
按键回调里只 xQueueSend(AppEvent)
```

验收标准：

```text
单击、双击、长按仍可用
业务行为由 StateMachine 触发
```

---

### Phase 3：UI 改为只读状态

把 UI 改成：

```text
根据 currentState 渲染
```

而不是多个模块直接调用 UI 函数。

验收标准：

```text
状态变化后 UI 正确变化
其他模块不再直接调用复杂 UI 逻辑
```

---

### Phase 4：WebSocket 控制消息队列化

把现有 WebSocket 发送从：

```text
业务代码直接 ws.send()
```

改成：

```text
StateMachine → NetworkOutboxQueue → WebSocket Task → ws.send()
```

验收标准：

```text
YES / NO / audio_start / audio_end 仍能发送
WebSocket 收到 Mac 消息后转成 AppEvent
```

---

### Phase 5：音频帧队列化

把现有录音发送从：

```text
Mic read 后直接 ws.sendBinary()
```

改成：

```text
Mic Task → AudioFrameQueue → WebSocket Task → sendBinary()
```

验收标准：

```text
Mac 能收到完整音频
Mac 保存 wav 后可正常播放
droppedAudioFrames 可统计
```

---

### Phase 6：OTA 独立成维护模式

把 OTA 改成：

```text
StateMachine 控制是否允许 OTA
OtaService 执行具体 OTA
UI 显示 Updating
OTA 期间停止录音和普通业务
```

验收标准：

```text
Ready 状态可 OTA
录音中不允许 OTA
OTA 期间不会触发录音/按键业务
```

---

### Phase 7：清理旧直接调用

搜索并清理：

```text
直接修改 currentState 的地方
直接调用 UI 渲染的地方
直接 ws.send 的地方
直接播放音效的地方
直接启动录音的地方
```

这些都应该逐步变成：

```text
投递事件
投递消息
由 StateMachine 统一决策
```

---

## 14. 重构时禁止做的事

不要：

```text
不要重写整个项目
不要一次性换掉所有库
不要先做复杂音频编码
不要先做 OPUS
不要把 OTA 和录音同时跑
不要让 UI Task 做业务判断
不要让 WebSocket 回调里直接画屏幕
不要把大音频数据塞进 AppEvent
```

---

## 15. 优先保证的测试闭环

重构过程中每一步都要能跑。

### 15.1 按键闭环

```text
单击 → StateMachine → YES → Mac 收到 → Done
长按 → StateMachine → NO → Mac 收到 → Done
```

### 15.2 语音闭环

```text
双击 → audio_start → PCM binary → audio_end → Mac 保存 wav → 播放正常
```

### 15.3 ASR 闭环

```text
Mac 收到音频 → ASR → final text → done → 设备显示 Done
```

### 15.4 OTA 闭环

```text
Ready → OTA start → Updating UI → progress → reboot
```

---

## 16. 最终目标

重构后的代码应该看起来像这样：

```text
Button 产生事件
StateMachine 决定状态
Mic 产生音频帧
WebSocket 发送音频帧和 JSON
Mac 返回结果事件
UI 根据状态显示
AudioFeedback 根据事件响
OTA 是独立维护模式
```

一句话总结：

```text
用队列把“输入、状态、显示、音频、网络、OTA”分开，让每个模块只做自己的事。
```
