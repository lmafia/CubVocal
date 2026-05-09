#include "TaskTransport.h"

#include <Arduino.h>
#include <cstring>

#include "../AppContext.h"
#include "../AppDebug.h"
#include "../AppQueues.h"
#include "../DeviceProtocol.h"
#include "../DeviceSettings.h"
#include "../OtaHandler.h"
#include "../SerialTransport.h"
#include "../WebSocketTransport.h"
#include "../WifiConfig.h"

static constexpr uint32_t kWifiDisconnectTimeoutMs = 60000;

static int extractInt(const String& line, const char* key, int fallback) {
  String needle = String("\"") + key + "\":";
  int start = line.indexOf(needle);
  if (start < 0) return fallback;
  start += needle.length();
  int end = line.indexOf(",", start);
  if (end < 0) end = line.indexOf("}", start);
  if (end <= start) return fallback;
  return atoi(line.substring(start, end).c_str());
}

static const char* stateStatusName(DeviceState state) {
  switch (state) {
    case DeviceState::Ready: return "ready";
    case DeviceState::Connected: return "connected";
    case DeviceState::Listening: return "recording";
    case DeviceState::Sending: return "sending";
    case DeviceState::Done: return "done";
    case DeviceState::Fail: return "fail";
    case DeviceState::Yes: return "yes";
    case DeviceState::No: return "no";
    case DeviceState::Wait: return "wait";
    case DeviceState::Processing: return "processing";
    case DeviceState::LowBat: return "lowbat";
    case DeviceState::Charging: return "charging";
    case DeviceState::Sleep: return "sleep";
    case DeviceState::ScreenOff: return "screen_off";
    case DeviceState::Update: return "update";
    case DeviceState::Error: return "error";
    case DeviceState::WifiConnecting: return "wifi_connecting";
    case DeviceState::WifiConnected: return "wifi_connected";
    case DeviceState::WifiReady: return "wifi_ready";
    case DeviceState::ConfigSaved: return "config_saved";
    case DeviceState::Booting: return "ready";
  }
  return "unknown";
}

static AppEventType statusEventFor(const String& state) {
  if (state == "connected") return AppEventType::MacStatusConnected;
  if (state == "done") return AppEventType::MacStatusDone;
  if (state == "fail") return AppEventType::MacStatusFail;
  if (state == "processing") return AppEventType::MacStatusProcessing;
  if (state == "sending") return AppEventType::MacStatusSending;
  if (state == "error") return AppEventType::MacStatusError;
  return AppEventType::BootCompleted;
}

static void handleDeviceConfig(AppContext& app, const String& line) {
  DeviceSettings settingsStore;
  settingsStore.begin();

  DeviceSettingsData settings;
  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    settings = app.settings;
    xSemaphoreGive(app.stateMutex);
  } else {
    settings = settingsStore.load();
  }

  settings.brightness = constrain(extractInt(line, "brightness", settings.brightness), 0, 255);
  settings.low_battery_percent = constrain(extractInt(line, "low_battery_percent", settings.low_battery_percent), 1, 100);
  settings.light_sleep_timeout_ms = constrain(extractInt(line, "light_sleep_timeout_ms", settings.light_sleep_timeout_ms), 1000, 3600000);
  settings.screen_off_timeout_ms = constrain(extractInt(line, "screen_off_timeout_ms", settings.screen_off_timeout_ms), 1000, 3600000);
  settings.default_frame_ms = constrain(extractInt(line, "default_frame_ms", settings.default_frame_ms), 50, 2000);
  settings.listen_frame_ms = constrain(extractInt(line, "listen_frame_ms", settings.listen_frame_ms), 50, 2000);
  settings.sleep_frame_ms = constrain(extractInt(line, "sleep_frame_ms", settings.sleep_frame_ms), 50, 5000);
  settingsStore.save(settings);

  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    app.settings = settings;
    app.brightness = settings.brightness;
    app.wakeBrightness = settings.brightness;
    xSemaphoreGive(app.stateMutex);
  }
}

static void requestPlayback(AppContext& app, PlaybackCommandType type) {
  if (app.playbackCommandQueue == nullptr) return;
  PlaybackCommand command{type};
  if (xQueueSend(app.playbackCommandQueue, &command, pdMS_TO_TICKS(10)) != pdTRUE) {
    APP_LOG("transport", "drop playback command type=%d", static_cast<int>(type));
  }
}

static void handleBrightness(AppContext& app, const String& line) {
  int valIdx = line.indexOf("\"value\":");
  if (valIdx < 0) return;
  valIdx += 8;
  int end = line.indexOf("}", valIdx);
  if (end < 0) end = line.length();
  int val = constrain(atoi(line.substring(valIdx, end).c_str()), 0, 255);

  DeviceSettings settingsStore;
  settingsStore.begin();

  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    app.settings.brightness = static_cast<uint8_t>(val);
    if (app.deviceState == DeviceState::Sleep || app.deviceState == DeviceState::ScreenOff) {
      app.wakeBrightness = static_cast<uint8_t>(val);
    } else {
      app.brightness = static_cast<uint8_t>(val);
      app.wakeBrightness = static_cast<uint8_t>(val);
    }
    settingsStore.save(app.settings);
    xSemaphoreGive(app.stateMutex);
  }
}

static void handleConfig(AppContext& app, const String& line) {
  WifiConfig wifiConfig;
  wifiConfig.begin();
  WifiCredentials creds = wifiConfig.load();

  auto extractStr = [&](const char* key, char* dest, size_t destLen) {
    String needle = String("\"") + key + "\":\"";
    int start = line.indexOf(needle);
    if (start < 0) return;
    start += needle.length();
    int end = line.indexOf("\"", start);
    if (end < 0) return;
    String val = line.substring(start, end);
    strncpy(dest, val.c_str(), destLen - 1);
    dest[destLen - 1] = '\0';
  };

  extractStr("wifi_ssid", creds.ssid, sizeof(creds.ssid));
  extractStr("wifi_password", creds.password, sizeof(creds.password));
  extractStr("server_host", creds.server_host, sizeof(creds.server_host));
  creds.server_port = extractInt(line, "server_port", creds.server_port);
  wifiConfig.save(creds);

  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    strlcpy(app.wifiSsid, creds.ssid, sizeof(app.wifiSsid));
    app.wifiIp[0] = '\0';
    xSemaphoreGive(app.stateMutex);
  }
  enqueueAppEvent(app, AppEventType::ConfigReceived);

  APP_LOG("transport", "config saved, rebooting");
  delay(1500);
  ESP.restart();
}

static void handleIncomingText(AppContext& app, OtaHandler* otaHandler, const char* raw) {
  String line(raw);
  line.trim();
  if (line.length() == 0) return;

  if (otaHandler != nullptr && otaHandler->handleMessage(line)) {
    enqueueAppEvent(app, AppEventType::OtaStart);
    enqueueAppEvent(app, AppEventType::OtaProgress, otaHandler->progress());
    return;
  }

  if (line.indexOf("\"type\":\"config\"") >= 0) {
    handleConfig(app, line);
    return;
  }

  if (line.indexOf("\"type\":\"device_config\"") >= 0) {
    handleDeviceConfig(app, line);
    NetworkMessage msg{};
    msg.type = NetworkMessageType::Status;
    strlcpy(msg.text, "settings_saved", sizeof(msg.text));
    xQueueSend(app.networkOutboxQueue, &msg, pdMS_TO_TICKS(10));
    return;
  }

  if (line.indexOf("\"type\":\"brightness\"") >= 0) {
    handleBrightness(app, line);
    return;
  }

  if (line.indexOf("\"type\":\"playback\"") >= 0 &&
      line.indexOf("\"name\":\"permission_prompt\"") >= 0) {
    APP_LOG("transport", "playback permission_prompt");
    requestPlayback(app, PlaybackCommandType::PermissionPromptBeep);
    return;
  }

  if (line.indexOf("\"type\":\"status\"") < 0) return;
  int idx = line.indexOf("\"state\":\"");
  if (idx < 0) return;
  idx += 9;
  int end = line.indexOf("\"", idx);
  if (end < 0) return;
  String state = line.substring(idx, end);
  AppEventType event = statusEventFor(state);
  if (event != AppEventType::BootCompleted) {
    APP_LOG("transport", "text status=%s", state.c_str());
    enqueueAppEvent(app, event);
  }
}

static void sendStatusSnapshot(AppContext& app, DeviceProtocol& protocol) {
  DeviceState state = DeviceState::Ready;
  int battery = -1;
  int brightness = 64;
  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    state = app.deviceState;
    battery = app.batteryPercent;
    brightness = app.brightness;
    xSemaphoreGive(app.stateMutex);
  }
  protocol.sendStatusWithBattery(stateStatusName(state), battery, brightness);
}

static void handleNetworkOutbox(AppContext& app, DeviceProtocol& protocol) {
  NetworkMessage msg{};
  while (xQueueReceive(app.networkOutboxQueue, &msg, 0) == pdTRUE) {
    switch (msg.type) {
      case NetworkMessageType::Hello:
        protocol.sendHello();
        break;
      case NetworkMessageType::Button:
        protocol.sendButton(msg.text);
        break;
      case NetworkMessageType::AudioStart:
        protocol.sendAudioStart(msg.value);
        break;
      case NetworkMessageType::AudioStop:
        protocol.sendAudioStop();
        break;
      case NetworkMessageType::Status:
        protocol.sendStatus(msg.text);
        break;
      case NetworkMessageType::StatusWithBattery:
        sendStatusSnapshot(app, protocol);
        break;
      case NetworkMessageType::OtaProgress:
        protocol.sendOtaProgress(msg.value);
        break;
      case NetworkMessageType::OtaError:
        protocol.sendOtaError(msg.text);
        break;
    }
  }
}

static void handleAudioFrames(AppContext& app, DeviceProtocol& protocol) {
  AudioFrame frame{};
  while (xQueueReceive(app.audioFrameQueue, &frame, 0) == pdTRUE) {
    protocol.sendAudioChunk(reinterpret_cast<const int16_t*>(frame.payload), frame.payloadSize / sizeof(int16_t));
  }
}

void TaskTransport(void* param) {
  AppContext* app = static_cast<AppContext*>(param);
  if (app == nullptr) vTaskDelete(nullptr);

  WifiConfig wifiConfig;
  wifiConfig.begin();

  Transport* transport = nullptr;
  WebSocketTransport* wsTransport = nullptr;

  if (!app->forceSerialMode && wifiConfig.isConfigured()) {
    enqueueAppEvent(*app, AppEventType::WifiConnecting);
    WifiCredentials creds = wifiConfig.load();
    if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      strlcpy(app->wifiSsid, creds.ssid, sizeof(app->wifiSsid));
      xSemaphoreGive(app->stateMutex);
    }

    wsTransport = new WebSocketTransport();
    if (wsTransport->begin(creds)) {
      transport = wsTransport;
      String ip = wsTransport->localIP().toString();
      if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        strlcpy(app->wifiIp, ip.c_str(), sizeof(app->wifiIp));
        xSemaphoreGive(app->stateMutex);
      }
      enqueueAppEvent(*app, AppEventType::WifiConnected);
      APP_LOG("transport", "wifi connected ip=%s", ip.c_str());
    } else {
      APP_LOG("transport", "wifi failed, clearing config and falling back to serial");
      wifiConfig.clear();
      delete wsTransport;
      wsTransport = nullptr;
    }
  }

  if (transport == nullptr) {
    transport = new SerialTransport(Serial);
    enqueueAppEvent(*app, AppEventType::SerialReady);
    APP_LOG("transport", "serial ready");
  }

  DeviceProtocol protocol(*transport);
  OtaHandler otaHandler(protocol);

  bool lastWsConnected = transport->isConnected();
  uint32_t wifiDisconnectStartedMs = 0;

  for (;;) {
    transport->loop();

    if (wsTransport != nullptr) {
      bool wsConnected = wsTransport->isConnected();
      if (wsConnected != lastWsConnected) {
        enqueueAppEvent(*app, wsConnected ? AppEventType::WsConnected : AppEventType::WsDisconnected);
        lastWsConnected = wsConnected;
      }

      if (!wsTransport->isWifiConnected()) {
        if (wifiDisconnectStartedMs == 0) {
          wifiDisconnectStartedMs = millis();
          enqueueAppEvent(*app, AppEventType::WifiDisconnected);
        } else if (millis() - wifiDisconnectStartedMs > kWifiDisconnectTimeoutMs) {
          APP_LOG("wifi", "disconnected too long, clearing config and rebooting to serial");
          wifiConfig.clear();
          delay(500);
          ESP.restart();
        }
      } else {
        wifiDisconnectStartedMs = 0;
      }
    }

    handleNetworkOutbox(*app, protocol);
    handleAudioFrames(*app, protocol);

    char buf[512];
    while (transport->receiveText(buf, sizeof(buf))) {
      handleIncomingText(*app, &otaHandler, buf);
    }

    if (otaHandler.isActive() && wsTransport != nullptr) {
      const uint8_t* binary = nullptr;
      size_t binaryLen = 0;
      if (wsTransport->receiveBinary(&binary, &binaryLen)) {
        otaHandler.handleBinary(binary, binaryLen);
        wsTransport->releaseBinary();
        enqueueAppEvent(*app, AppEventType::OtaProgress, otaHandler.progress());
      }
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
