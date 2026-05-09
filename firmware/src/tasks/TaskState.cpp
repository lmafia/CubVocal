#include "TaskState.h"

#include <Arduino.h>
#include <cstring>

#include "../AppContext.h"
#include "../AppDebug.h"
#include "../AppEvents.h"
#include "../AppQueues.h"

static bool isPowerSaveState(DeviceState state) {
  return state == DeviceState::Sleep || state == DeviceState::ScreenOff;
}

static bool isActionBlocked(const AppContext& app) {
  return app.isOtaActive || app.deviceState == DeviceState::Update;
}

static bool isFreshTransportHandshake(uint32_t transportReadyMs) {
  return transportReadyMs != 0 && millis() - transportReadyMs < 3000;
}

static bool allowsConnectedStatus(DeviceState state) {
  return state == DeviceState::Booting || state == DeviceState::WifiConnecting ||
         state == DeviceState::WifiConnected;
}

static void sendNetworkMessage(AppContext& app, const NetworkMessage& msg) {
  if (app.networkOutboxQueue == nullptr) return;
  if (xQueueSend(app.networkOutboxQueue, &msg, pdMS_TO_TICKS(10)) != pdTRUE) {
    APP_LOG("state", "drop network message type=%d", static_cast<int>(msg.type));
  }
}

static void sendHello(AppContext& app) {
  NetworkMessage msg{};
  msg.type = NetworkMessageType::Hello;
  sendNetworkMessage(app, msg);
}

static void sendButton(AppContext& app, const char* button) {
  NetworkMessage msg{};
  msg.type = NetworkMessageType::Button;
  strlcpy(msg.text, button, sizeof(msg.text));
  sendNetworkMessage(app, msg);
}

static void sendAudioCommand(AppContext& app, AudioCommandType type) {
  if (app.audioCommandQueue == nullptr) return;
  AudioCommand cmd{type};
  if (xQueueSend(app.audioCommandQueue, &cmd, pdMS_TO_TICKS(10)) != pdTRUE) {
    APP_LOG("state", "drop audio command type=%d", static_cast<int>(type));
  }
}

static void sendPlaybackCommand(AppContext& app, PlaybackCommandType type) {
  if (app.playbackCommandQueue == nullptr) return;
  PlaybackCommand cmd{type};
  if (xQueueSend(app.playbackCommandQueue, &cmd, pdMS_TO_TICKS(10)) != pdTRUE) {
    APP_LOG("state", "drop playback command type=%d", static_cast<int>(type));
  }
}

static void transitionTo(AppContext& app, DeviceState next, AppEventType by) {
  if (app.stateMutex == nullptr) return;
  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) != pdTRUE) return;

  DeviceState prev = app.deviceState;
  bool changed = false;
  if (prev != next) {
    if (!isPowerSaveState(prev) && isPowerSaveState(next)) {
      app.wakeBrightness = app.brightness;
      app.brightness = (next == DeviceState::Sleep) ? 3 : 0;
    } else if (isPowerSaveState(prev) && isPowerSaveState(next)) {
      app.brightness = (next == DeviceState::ScreenOff) ? 0 : 3;
    } else if (isPowerSaveState(prev) && !isPowerSaveState(next)) {
      app.brightness = app.wakeBrightness;
    }
    app.deviceState = next;
    app.stateEnteredMs = millis();
    changed = true;
  }

  if (!isPowerSaveState(next) || by == AppEventType::Wakeup) {
    app.lastActivityMs = millis();
  }

  xSemaphoreGive(app.stateMutex);

  if (changed) {
    APP_LOG("state", "%s -> %s by %s", deviceStateName(prev), deviceStateName(next), appEventTypeName(by));
    NetworkMessage msg{};
    msg.type = NetworkMessageType::StatusWithBattery;
    sendNetworkMessage(app, msg);
  }
}

static void setNetworkState(AppContext& app, NetworkState next, AppEventType by) {
  if (app.stateMutex == nullptr) return;
  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) != pdTRUE) return;

  NetworkState prev = app.networkState;
  if (prev != next) {
    app.networkState = next;
    APP_LOG("state", "net %s -> %s by %s", networkStateName(prev), networkStateName(next), appEventTypeName(by));
  }

  xSemaphoreGive(app.stateMutex);
}

static bool cancelPending = false;

static void handleButtonEvent(AppContext& app, AppEventType type) {
  if (isPowerSaveState(app.deviceState)) {
    transitionTo(app, DeviceState::Ready, AppEventType::Wakeup);
    return;
  }

  if (isActionBlocked(app)) {
    APP_LOG("state", "ignore %s while %s", appEventTypeName(type), deviceStateName(app.deviceState));
    return;
  }

  // During Listening: double-click cancels recording
  if (app.deviceState == DeviceState::Listening &&
      (type == AppEventType::ButtonADoubleClick || type == AppEventType::ButtonBDoubleClick)) {
    sendButton(app, "cancel");
    sendAudioCommand(app, AudioCommandType::Stop);
    cancelPending = true;
    transitionTo(app, DeviceState::Ready, type);
    APP_LOG("state", "cancel recording by %s", appEventTypeName(type));
    return;
  }

  switch (type) {
    case AppEventType::ButtonASingleClick:
      if (app.isRecording) {
        sendAudioCommand(app, AudioCommandType::Stop);
      } else {
        sendAudioCommand(app, AudioCommandType::Start);
      }
      break;
    case AppEventType::ButtonADoubleClick:
      sendButton(app, "enter");
      transitionTo(app, DeviceState::Done, type);
      break;
    case AppEventType::ButtonALongPress:
      sendButton(app, "approval_no");
      transitionTo(app, DeviceState::No, type);
      break;
    case AppEventType::ButtonBSingleClick:
      sendButton(app, "approval_yes");
      transitionTo(app, DeviceState::Yes, type);
      break;
    case AppEventType::ButtonBDoubleClick:
      sendButton(app, "approval_no");
      transitionTo(app, DeviceState::No, type);
      break;
    default:
      break;
  }
}

static bool isTransientState(DeviceState state) {
  return state == DeviceState::Yes || state == DeviceState::No || state == DeviceState::Done ||
         state == DeviceState::Fail || state == DeviceState::Error || state == DeviceState::Sending ||
         state == DeviceState::ConfigSaved || state == DeviceState::WifiReady;
}

static void maybeReturnToReady(AppContext& app) {
  if (app.stateMutex == nullptr) return;
  DeviceState state = DeviceState::Booting;
  uint32_t stateEnteredMs = 0;
  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    state = app.deviceState;
    stateEnteredMs = app.stateEnteredMs;
    xSemaphoreGive(app.stateMutex);
  }
  if (isTransientState(state) && millis() - stateEnteredMs > 2000) {
    transitionTo(app, DeviceState::Ready, AppEventType::BootCompleted);
  }
}

void TaskState(void* param) {
  AppContext* app = static_cast<AppContext*>(param);
  AppEvent event{};
  uint32_t transportReadyMs = 0;

  for (;;) {
    if (app == nullptr || app->appEventQueue == nullptr ||
        xQueueReceive(app->appEventQueue, &event, pdMS_TO_TICKS(50)) != pdTRUE) {
      if (app != nullptr) maybeReturnToReady(*app);
      continue;
    }

    switch (event.type) {
      case AppEventType::ButtonASingleClick:
      case AppEventType::ButtonADoubleClick:
      case AppEventType::ButtonALongPress:
      case AppEventType::ButtonBSingleClick:
      case AppEventType::ButtonBDoubleClick:
        handleButtonEvent(*app, event.type);
        break;

      case AppEventType::RecordingStarted:
        if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          app->isRecording = true;
          xSemaphoreGive(app->stateMutex);
        }
        cancelPending = false;
        transitionTo(*app, DeviceState::Listening, event.type);
        break;
      case AppEventType::RecordingStopped:
        if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          app->isRecording = false;
          xSemaphoreGive(app->stateMutex);
        }
        if (cancelPending) {
          cancelPending = false;
          APP_LOG("state", "recording stopped after cancel, staying Ready");
        } else {
          transitionTo(*app, DeviceState::Processing, event.type);
        }
        break;
      case AppEventType::RecordingTimeout:
      case AppEventType::SilenceDetected:
        sendAudioCommand(*app, AudioCommandType::Stop);
        break;
      case AppEventType::MicError:
        if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          app->isRecording = false;
          xSemaphoreGive(app->stateMutex);
        }
        transitionTo(*app, DeviceState::Error, event.type);
        break;

      case AppEventType::SerialReady:
        setNetworkState(*app, NetworkState::SerialReady, event.type);
        sendHello(*app);
        transitionTo(*app, DeviceState::Ready, event.type);
        break;
      case AppEventType::WifiConnecting:
        setNetworkState(*app, NetworkState::WiFiConnecting, event.type);
        transitionTo(*app, DeviceState::WifiConnecting, event.type);
        break;
      case AppEventType::WifiConnected:
        setNetworkState(*app, NetworkState::WiFiConnected, event.type);
        transitionTo(*app, DeviceState::WifiConnected, event.type);
        break;
      case AppEventType::WsConnected:
        if (allowsConnectedStatus(app->deviceState)) transportReadyMs = millis();
        setNetworkState(*app, NetworkState::WebSocketConnected, event.type);
        sendHello(*app);
        transitionTo(*app, DeviceState::Ready, event.type);
        break;
      case AppEventType::WifiDisconnected:
      case AppEventType::WsDisconnected:
        setNetworkState(*app, NetworkState::WebSocketDisconnected, event.type);
        break;

      case AppEventType::MacStatusConnected:
        if (isFreshTransportHandshake(transportReadyMs)) {
          transitionTo(*app, DeviceState::Connected, event.type);
          transportReadyMs = 0;
        }
        break;
      case AppEventType::MacStatusDone:
        transitionTo(*app, DeviceState::Done, event.type);
        break;
      case AppEventType::MacStatusFail:
        transitionTo(*app, DeviceState::Fail, event.type);
        break;
      case AppEventType::MacStatusProcessing:
        transitionTo(*app, DeviceState::Processing, event.type);
        break;
      case AppEventType::MacStatusSending:
        sendPlaybackCommand(*app, PlaybackCommandType::TranscriptionReadyBeep);
        transitionTo(*app, DeviceState::Sending, event.type);
        break;
      case AppEventType::MacStatusError:
        transitionTo(*app, DeviceState::Error, event.type);
        break;

      case AppEventType::ConfigReceived:
        transitionTo(*app, DeviceState::ConfigSaved, event.type);
        break;
      case AppEventType::BatteryTick:
        if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          app->batteryPercent = event.value;
          xSemaphoreGive(app->stateMutex);
        }
        break;
      case AppEventType::BatteryLow:
        transitionTo(*app, DeviceState::LowBat, event.type);
        break;
      case AppEventType::ChargingChanged:
        if (event.value) transitionTo(*app, DeviceState::Charging, event.type);
        break;
      case AppEventType::IdleTimeout:
        transitionTo(*app, DeviceState::Sleep, event.type);
        break;
      case AppEventType::ScreenOffTimeout:
        transitionTo(*app, DeviceState::ScreenOff, event.type);
        break;
      case AppEventType::Wakeup:
        transitionTo(*app, DeviceState::Ready, event.type);
        break;

      case AppEventType::OtaStart:
        if (app->isRecording) sendAudioCommand(*app, AudioCommandType::Stop);
        if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          app->isOtaActive = true;
          xSemaphoreGive(app->stateMutex);
        }
        transitionTo(*app, DeviceState::Update, event.type);
        break;
      case AppEventType::OtaProgress:
        if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          app->otaProgress = event.value;
          xSemaphoreGive(app->stateMutex);
        }
        break;
      case AppEventType::OtaComplete:
        if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          app->isOtaActive = false;
          xSemaphoreGive(app->stateMutex);
        }
        break;
      case AppEventType::OtaError:
        if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
          app->isOtaActive = false;
          xSemaphoreGive(app->stateMutex);
        }
        transitionTo(*app, DeviceState::Error, event.type);
        break;

      default:
        break;
    }
  }
}
