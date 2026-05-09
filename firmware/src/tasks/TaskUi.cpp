#include "TaskUi.h"

#include <Arduino.h>
#include <M5Unified.h>
#include <cstring>

#include "../AppContext.h"
#include "../AppDebug.h"
#include "../DisplayUi.h"

static uint8_t mapDisplayBrightness(uint8_t value) {
  if (value == 0) return 0;
  if (value < 26) return 1;
  if (value < 77) return 8;
  if (value < 128) return 24;
  if (value < 179) return 64;
  if (value < 230) return 128;
  return 255;
}

static UiState mapUiState(DeviceState state) {
  switch (state) {
    case DeviceState::Booting: return UiState::Ready;
    case DeviceState::Ready: return UiState::Ready;
    case DeviceState::Connected: return UiState::Connected;
    case DeviceState::Listening: return UiState::Listening;
    case DeviceState::Processing: return UiState::Processing;
    case DeviceState::Sending: return UiState::Sending;
    case DeviceState::Done: return UiState::Done;
    case DeviceState::Fail: return UiState::Fail;
    case DeviceState::Yes: return UiState::Yes;
    case DeviceState::No: return UiState::No;
    case DeviceState::Wait: return UiState::Wait;
    case DeviceState::LowBat: return UiState::LowBat;
    case DeviceState::Charging: return UiState::Charging;
    case DeviceState::Sleep: return UiState::Sleep;
    case DeviceState::ScreenOff: return UiState::ScreenOff;
    case DeviceState::Update: return UiState::Update;
    case DeviceState::Error: return UiState::Error;
    case DeviceState::WifiConnecting: return UiState::WifiConnecting;
    case DeviceState::WifiConnected: return UiState::WifiConnected;
    case DeviceState::WifiReady: return UiState::WifiReady;
    case DeviceState::ConfigSaved: return UiState::ConfigSaved;
  }
  return UiState::Ready;
}

static void mapLinkIndicators(NetworkState networkState, LinkIndicatorState& wifi, LinkIndicatorState& serial) {
  wifi = LinkIndicatorState::Disabled;
  serial = LinkIndicatorState::Disabled;
  switch (networkState) {
    case NetworkState::SerialReady:
      serial = LinkIndicatorState::Connected;
      break;
    case NetworkState::WiFiConnecting:
    case NetworkState::WebSocketConnecting:
      wifi = LinkIndicatorState::Connecting;
      break;
    case NetworkState::WiFiConnected:
    case NetworkState::WebSocketConnected:
      wifi = LinkIndicatorState::Connected;
      break;
    case NetworkState::WebSocketDisconnected:
    case NetworkState::Error:
      wifi = LinkIndicatorState::Error;
      break;
    case NetworkState::Off:
    default:
      break;
  }
}

void TaskUi(void* param) {
  AppContext* app = static_cast<AppContext*>(param);
  DisplayUi ui;
  ui.begin();

  DeviceState lastDeviceState = DeviceState::Booting;
  NetworkState lastNetworkState = NetworkState::Off;
  uint8_t lastBrightness = 255;

  for (;;) {
    DeviceState deviceState = DeviceState::Booting;
    NetworkState networkState = NetworkState::Off;
    uint8_t brightness = 64;
    int batteryPercent = -1;
    int otaProgress = 0;
    int16_t audioLevel = 0;
    DeviceSettingsData settings{};
    char wifiSsid[33] = {};
    char wifiIp[20] = {};

    if (app != nullptr && app->stateMutex != nullptr && xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      deviceState = app->deviceState;
      networkState = app->networkState;
      brightness = app->brightness;
      batteryPercent = app->batteryPercent;
      otaProgress = app->otaProgress;
      audioLevel = app->audioLevel;
      settings = app->settings;
      strlcpy(wifiSsid, app->wifiSsid, sizeof(wifiSsid));
      strlcpy(wifiIp, app->wifiIp, sizeof(wifiIp));
      xSemaphoreGive(app->stateMutex);
    }

    if (brightness != lastBrightness) {
      M5.Display.setBrightness(mapDisplayBrightness(brightness));
      lastBrightness = brightness;
    }

    ui.setFrameIntervals(settings.default_frame_ms, settings.listen_frame_ms, settings.sleep_frame_ms);
    ui.setBatteryLevel(batteryPercent);
    ui.setOtaProgress(otaProgress);
    ui.setWifiInfo(wifiSsid, wifiIp);

    LinkIndicatorState wifiIndicator;
    LinkIndicatorState serialIndicator;
    mapLinkIndicators(networkState, wifiIndicator, serialIndicator);
    ui.setLinkIndicators(wifiIndicator, serialIndicator);

    UiState uiState = mapUiState(deviceState);
    if (deviceState != lastDeviceState) {
      APP_LOG("ui", "%s -> ui=%d", deviceStateName(deviceState), static_cast<int>(uiState));
      ui.setState(uiState);
      lastDeviceState = deviceState;
    }
    lastNetworkState = networkState;
    (void)lastNetworkState;

    ui.update(audioLevel);
    vTaskDelay(pdMS_TO_TICKS(30));
  }
}
