#include <Arduino.h>
#include <M5Unified.h>

#include "AudioCapture.h"
#include "ButtonGestures.h"
#include "DeviceProtocol.h"
#include "DeviceSettings.h"
#include "DisplayUi.h"
#include "OtaHandler.h"
#include "SerialTransport.h"
#include "WebSocketTransport.h"
#include "WifiConfig.h"

ButtonGestures button;
DisplayUi ui;
AudioCapture audio;
WifiConfig wifiConfig;
DeviceSettings deviceSettings;
DeviceSettingsData settings;

Transport* transport = nullptr;
DeviceProtocol* protocol = nullptr;
OtaHandler* otaHandler = nullptr;

bool recording = false;
uint32_t recording_started_ms = 0;
static constexpr uint32_t kMaxRecordingMs = 15000;

uint32_t last_activity_ms = 0;
static constexpr uint32_t kIdleBatteryIntervalMs = 30000;
static constexpr uint32_t kLightSleepBatteryIntervalMs = 60000;
static constexpr uint32_t kScreenOffBatteryIntervalMs = 60000;
static constexpr uint32_t kScreenOffImuIntervalMs = 300;
static constexpr uint32_t kScreenOffLoopDelayMs = 80;
static constexpr uint8_t kLightSleepBrightness = 3;

uint32_t last_battery_check_ms = 0;
uint32_t last_screen_off_imu_check_ms = 0;
static constexpr uint32_t kActiveBatteryIntervalMs = 5000;

// WiFi disconnect watchdog — if WiFi stays disconnected for this long, reboot to serial.
uint32_t wifi_disconnect_started_ms = 0;
static constexpr uint32_t kWifiDisconnectTimeoutMs = 60000;

uint8_t current_brightness = 64;
uint8_t wake_brightness = 64;

uint8_t mapDisplayBrightness(uint8_t value) {
  if (value == 0) return 0;
  if (value < 26) return 1;
  if (value < 77) return 8;
  if (value < 128) return 24;
  if (value < 179) return 64;
  if (value < 230) return 128;
  return 255;
}

void applyDisplayBrightness(uint8_t value) {
  current_brightness = value;
  M5.Display.setBrightness(mapDisplayBrightness(value));
}

bool isPowerSaveState(UiState state) {
  return state == UiState::Sleep || state == UiState::ScreenOff;
}

bool isIdleStatusState(UiState state) {
  return state == UiState::Ready || state == UiState::Connected ||
         state == UiState::WifiConnected || state == UiState::WifiReady ||
         state == UiState::Charging || state == UiState::LowBat;
}

void enterLightSleep(uint32_t now) {
  if (!isPowerSaveState(ui.state())) wake_brightness = current_brightness;
  applyDisplayBrightness(kLightSleepBrightness);
  ui.setState(UiState::Sleep);
  last_battery_check_ms = now;
}

void enterScreenOff(uint32_t now) {
  applyDisplayBrightness(0);
  ui.setState(UiState::ScreenOff);
  last_battery_check_ms = now;
  last_screen_off_imu_check_ms = 0;
}

void wakeFromPowerSave(uint32_t now) {
  applyDisplayBrightness(wake_brightness);
  ui.setState(UiState::Ready);
  last_activity_ms = now;
  last_battery_check_ms = now;
}

// Pointer to WS transport for WiFi status display (null if serial mode)
WebSocketTransport* wsTransport = nullptr;

void startRecording() {
  if (!audio.begin()) {
    protocol->sendStatus("mic_error");
    ui.setState(UiState::Error);
    return;
  }
  recording = true;
  recording_started_ms = millis();
  protocol->sendAudioStart(AudioCapture::kSampleRate);
  ui.setState(UiState::Listening);
}

void stopRecording() {
  recording = false;
  while (M5.Mic.isRecording()) {
    M5.delay(1);
  }
  audio.end();
  protocol->sendAudioStop();
  ui.setState(UiState::Processing);
}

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

void applyDeviceSettings() {
  ui.setFrameIntervals(settings.default_frame_ms, settings.listen_frame_ms, settings.sleep_frame_ms);
  if (isPowerSaveState(ui.state())) {
    wake_brightness = settings.brightness;
  } else {
    applyDisplayBrightness(settings.brightness);
  }
}

void handleIncomingMessage(const char* raw) {
  String line(raw);
  line.trim();
  if (line.length() == 0) return;

  if (otaHandler != nullptr && otaHandler->handleMessage(line)) {
    if (otaHandler->isActive()) {
      if (recording) {
        recording = false;
        while (M5.Mic.isRecording()) {
          M5.delay(1);
        }
        audio.end();
      }
      ui.setOtaProgress(otaHandler->progress());
      ui.setState(UiState::Update);
    }
    return;
  }

  // Handle config message from Mac
  if (line.indexOf("\"type\":\"config\"") >= 0) {
    // Parse minimal config JSON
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

    int portIdx = line.indexOf("\"server_port\":");
    if (portIdx >= 0) {
      portIdx += 14;
      int end = line.indexOf(",", portIdx);
      if (end < 0) end = line.indexOf("}", portIdx);
      if (end > portIdx) {
        creds.server_port = atoi(line.substring(portIdx, end).c_str());
      }
    }

    wifiConfig.save(creds);
    ui.setWifiInfo(creds.ssid, "");
    ui.setState(UiState::ConfigSaved);
    delay(1500);
    ESP.restart();
    return;
  }

  // Handle device settings message from Mac
  if (line.indexOf("\"type\":\"device_config\"") >= 0) {
    settings.brightness = constrain(extractInt(line, "brightness", settings.brightness), 0, 255);
    settings.low_battery_percent = constrain(extractInt(line, "low_battery_percent", settings.low_battery_percent), 1, 100);
    settings.light_sleep_timeout_ms = constrain(extractInt(line, "light_sleep_timeout_ms", settings.light_sleep_timeout_ms), 1000, 3600000);
    settings.screen_off_timeout_ms = constrain(extractInt(line, "screen_off_timeout_ms", settings.screen_off_timeout_ms), 1000, 3600000);
    settings.default_frame_ms = constrain(extractInt(line, "default_frame_ms", settings.default_frame_ms), 50, 2000);
    settings.listen_frame_ms = constrain(extractInt(line, "listen_frame_ms", settings.listen_frame_ms), 50, 2000);
    settings.sleep_frame_ms = constrain(extractInt(line, "sleep_frame_ms", settings.sleep_frame_ms), 50, 5000);
    deviceSettings.save(settings);
    applyDeviceSettings();
    protocol->sendStatus("settings_saved");
    return;
  }

  // Handle brightness message from Mac
  if (line.indexOf("\"type\":\"brightness\"") >= 0) {
    int valIdx = line.indexOf("\"value\":");
    if (valIdx >= 0) {
      valIdx += 8;
      int end = line.indexOf("}", valIdx);
      if (end < 0) end = line.length();
      int val = atoi(line.substring(valIdx, end).c_str());
      val = constrain(val, 0, 255);
      if (isPowerSaveState(ui.state())) {
        wake_brightness = static_cast<uint8_t>(val);
      } else {
        applyDisplayBrightness(static_cast<uint8_t>(val));
      }
      settings.brightness = static_cast<uint8_t>(val);
      deviceSettings.save(settings);
    }
    return;
  }

  // Handle status messages
  if (line.indexOf("\"type\":\"status\"") < 0) return;
  int idx = line.indexOf("\"state\":\"");
  if (idx < 0) return;
  idx += 9;
  int end = line.indexOf("\"", idx);
  if (end < 0) return;
  String state = line.substring(idx, end);
  if (state == "connected") ui.setState(UiState::Connected);
  else if (state == "done") ui.setState(UiState::Done);
  else if (state == "fail") ui.setState(UiState::Fail);
  else if (state == "processing") ui.setState(UiState::Processing);
  else if (state == "sending") ui.setState(UiState::Sending);
  else if (state == "error") ui.setState(UiState::Error);
  last_activity_ms = millis();
}

void checkIncomingMessages() {
  char buf[512];
  if (transport->receiveText(buf, sizeof(buf))) {
    handleIncomingMessage(buf);
  }
}

static const char* uiStateStr(UiState s) {
  switch (s) {
    case UiState::Ready: return "ready";
    case UiState::Connected: return "connected";
    case UiState::Listening: return "recording";
    case UiState::Sending: return "sending";
    case UiState::Done: return "done";
    case UiState::Fail: return "fail";
    case UiState::Yes: return "yes";
    case UiState::No: return "no";
    case UiState::Wait: return "wait";
    case UiState::Processing: return "processing";
    case UiState::LowBat: return "lowbat";
    case UiState::Charging: return "charging";
    case UiState::Sleep: return "sleep";
    case UiState::ScreenOff: return "screen_off";
    case UiState::Update: return "update";
    case UiState::Error: return "error";
    case UiState::WifiConnecting: return "wifi_connecting";
    case UiState::WifiConnected: return "wifi_connected";
    case UiState::WifiReady: return "wifi_ready";
    case UiState::ConfigSaved: return "config_saved";
  }
  return "unknown";
}

void sendUiStateStatus(UiState state) {
  if (protocol == nullptr) return;
  int battery = M5.Power.getBatteryLevel();
  protocol->sendStatusWithBattery(uiStateStr(state), battery, current_brightness);
}

void checkBattery() {
  // Don't interrupt recording or processing states
  if (recording || ui.state() == UiState::Processing ||
      ui.state() == UiState::Sending) return;

  uint32_t now = millis();
  uint32_t interval = kActiveBatteryIntervalMs;
  if (isIdleStatusState(ui.state())) interval = kIdleBatteryIntervalMs;
  else if (ui.state() == UiState::Sleep) interval = kLightSleepBatteryIntervalMs;
  else if (ui.state() == UiState::ScreenOff) interval = kScreenOffBatteryIntervalMs;
  if (now - last_battery_check_ms < interval) return;
  last_battery_check_ms = now;

  int battery = M5.Power.getBatteryLevel();
  ui.setBatteryLevel(battery);
  int brightness = current_brightness;

  // Report battery + brightness + state to Mac
  protocol->sendStatusWithBattery(uiStateStr(ui.state()), battery, brightness);

  if (isPowerSaveState(ui.state())) return;

  if (M5.Power.isCharging()) {
    if (ui.state() != UiState::Charging) ui.setState(UiState::Charging);
  } else if (battery < settings.low_battery_percent) {
    if (ui.state() != UiState::LowBat) ui.setState(UiState::LowBat);
  }
}

void setup() {
  auto config = M5.config();
  M5.begin(config);
  Serial.begin(115200);
  delay(300);

  wifiConfig.begin();
  deviceSettings.begin();
  settings = deviceSettings.load();
  ui.begin();
  ui.setFrameIntervals(settings.default_frame_ms, settings.listen_frame_ms, settings.sleep_frame_ms);
  applyDisplayBrightness(settings.brightness);

  // Check for triple-click to clear WiFi config (fallback to serial)
  // Simple approach: check if BtnA is held during boot
  M5.update();
  if (M5.BtnA.isPressed()) {
    // Hold button during boot = clear WiFi config
    wifiConfig.clear();
    Serial.println("[boot] WiFi config cleared, using serial mode");
    // Wait for release
    while (M5.BtnA.isPressed()) { M5.update(); delay(10); }
  }

  if (wifiConfig.isConfigured()) {
    // WiFi mode
    WifiCredentials creds = wifiConfig.load();
    ui.setWifiInfo(creds.ssid, "");
    ui.setLinkIndicators(LinkIndicatorState::Connecting, LinkIndicatorState::Disabled);
    ui.setState(UiState::WifiConnecting);
    Serial.println("[boot] WiFi configured, connecting...");

    wsTransport = new WebSocketTransport();

    if (wsTransport->begin(creds)) {
      transport = wsTransport;
      String ip = wsTransport->localIP().toString();
      ui.setWifiInfo(creds.ssid, ip.c_str());
      ui.setLinkIndicators(LinkIndicatorState::Connected, LinkIndicatorState::Disabled);
      ui.setState(UiState::WifiConnected);
      Serial.printf("[boot] WiFi connected, IP: %s\n", ip.c_str());
      Serial.println("[boot] WebSocket transport ready");
      // Show WifiConnected state for 5 seconds while keeping display updated
      uint32_t connStart = millis();
      while (millis() - connStart < 5000) {
        M5.update();
        ui.update();
        delay(50);
      }
      ui.setState(UiState::Ready);
    } else {
      // WiFi failed — clear config and fall back to serial
      Serial.println("[boot] WiFi failed, clearing config and falling back to serial");
      wifiConfig.clear();
      delete wsTransport;
      wsTransport = nullptr;
      transport = new SerialTransport(Serial);
      ui.setWifiInfo("", "");
      ui.setLinkIndicators(LinkIndicatorState::Error, LinkIndicatorState::Connected);
      ui.setState(UiState::Error);
    }
  } else {
    // Serial mode
    transport = new SerialTransport(Serial);
    ui.setLinkIndicators(LinkIndicatorState::Disabled, LinkIndicatorState::Connected);
    Serial.println("[boot] no WiFi config, using serial mode");
  }

  protocol = new DeviceProtocol(*transport);
  otaHandler = new OtaHandler(*protocol);
  ui.setStateChangedCallback(sendUiStateStatus);
  ui.setBatteryLevel(M5.Power.getBatteryLevel());
  protocol->sendHello();
  sendUiStateStatus(ui.state());
  last_activity_ms = millis();
}

void loop() {
  M5.update();
  const uint32_t now = millis();

  // Pump transport events (WS loop, serial read)
  transport->loop();

  if (otaHandler != nullptr && otaHandler->isActive()) {
    checkIncomingMessages();
    if (wsTransport != nullptr) {
      const uint8_t* binary = nullptr;
      size_t binary_len = 0;
      if (wsTransport->receiveBinary(&binary, &binary_len)) {
        otaHandler->handleBinary(binary, binary_len);
        wsTransport->releaseBinary();
      }
    }
    ui.setOtaProgress(otaHandler->progress());
    ui.update(0);
    delay(10);
    return;
  }

  // WiFi disconnect watchdog: if in WiFi mode and disconnected too long, reboot to serial.
  if (wsTransport != nullptr) {
    if (!wsTransport->isWifiConnected()) {
      ui.setLinkIndicators(LinkIndicatorState::Error, LinkIndicatorState::Disabled);
      if (wifi_disconnect_started_ms == 0) {
        wifi_disconnect_started_ms = now;
      } else if (now - wifi_disconnect_started_ms > kWifiDisconnectTimeoutMs) {
        Serial.println("[wifi] disconnected too long, clearing config and rebooting to serial");
        wifiConfig.clear();
        delay(500);
        ESP.restart();
      }
    } else {
      wifi_disconnect_started_ms = 0;
      ui.setLinkIndicators(LinkIndicatorState::Connected, LinkIndicatorState::Disabled);
    }
  }

  // Wake from power save on any button press or shake.
  if (isPowerSaveState(ui.state())) {
    bool wake = M5.BtnA.wasPressed() || M5.BtnB.wasPressed();
    bool check_imu = ui.state() == UiState::Sleep;
    if (ui.state() == UiState::ScreenOff && now - last_screen_off_imu_check_ms >= kScreenOffImuIntervalMs) {
      last_screen_off_imu_check_ms = now;
      check_imu = true;
    }
    if (!wake && check_imu && M5.Imu.isEnabled()) {
      float x, y, z;
      if (M5.Imu.getAccel(&x, &y, &z)) {
        float mag = sqrtf(x * x + y * y + z * z);
        wake = (mag > 2.0f);
      }
    }
    if (wake) {
      wakeFromPowerSave(now);
    } else if (ui.state() == UiState::Sleep && now - last_activity_ms > settings.screen_off_timeout_ms) {
      enterScreenOff(now);
    }
    checkIncomingMessages();
    checkBattery();
    if (ui.state() == UiState::Sleep) ui.update(audio.level());
    delay(ui.state() == UiState::ScreenOff ? kScreenOffLoopDelayMs : 20);
    return;
  }

  // Front button: single click = toggle recording, double click = yes
  const ButtonGesture gesture = button.update(M5.BtnA.isPressed(), now);
  switch (gesture) {
    case ButtonGesture::SingleClick:
      last_activity_ms = now;
      if (recording) {
        stopRecording();
      } else {
        startRecording();
      }
      break;
    case ButtonGesture::DoubleClick:
      last_activity_ms = now;
      protocol->sendButton("approval_yes");
      ui.setState(UiState::Yes);
      break;
    case ButtonGesture::LongPress:
      last_activity_ms = now;
      protocol->sendButton("approval_no");
      ui.setState(UiState::No);
      break;
    case ButtonGesture::None:
    default:
      break;
  }

  // Side button: send Enter key
  if (M5.BtnB.wasPressed()) {
    last_activity_ms = now;
    protocol->sendButton("enter");
    ui.setState(UiState::Done);
  }

  // Recording: capture and send audio frames
  if (recording) {
    if (now - recording_started_ms > kMaxRecordingMs) {
      stopRecording();
    } else if (audio.recordFrame()) {
      protocol->sendAudioChunk(audio.samples(), audio.sampleCount());
      // Auto-stop on silence (VAD)
      if (audio.isSilent(recording_started_ms)) {
        stopRecording();
      }
    }
  }

  // Check for incoming messages (status, config)
  checkIncomingMessages();

  // Battery check every 5s
  checkBattery();

  // Idle timeout -> light sleep (only from Ready state)
  if (!recording && ui.state() == UiState::Ready && now - last_activity_ms > settings.light_sleep_timeout_ms) {
    enterLightSleep(now);
  }

  ui.update(audio.level());
  delay(4);
}
