#include "AppContext.h"

#include <cstring>

void appContextInit(AppContext& app) {
  memset(&app, 0, sizeof(app));
  app.deviceState = DeviceState::Booting;
  app.networkState = NetworkState::Off;
  app.brightness = 64;
  app.wakeBrightness = 64;
  app.batteryPercent = -1;
  app.settings.brightness = 64;
  app.settings.low_battery_percent = 15;
  app.settings.light_sleep_timeout_ms = 10000;
  app.settings.screen_off_timeout_ms = 30000;
  app.settings.default_frame_ms = 250;
  app.settings.listen_frame_ms = 100;
  app.settings.sleep_frame_ms = 500;
  app.stateMutex = xSemaphoreCreateMutex();
}

const char* deviceStateName(DeviceState state) {
  switch (state) {
    case DeviceState::Booting: return "Booting";
    case DeviceState::Ready: return "Ready";
    case DeviceState::Connected: return "Connected";
    case DeviceState::Listening: return "Listening";
    case DeviceState::Processing: return "Processing";
    case DeviceState::Sending: return "Sending";
    case DeviceState::Done: return "Done";
    case DeviceState::Fail: return "Fail";
    case DeviceState::Yes: return "Yes";
    case DeviceState::No: return "No";
    case DeviceState::Wait: return "Wait";
    case DeviceState::LowBat: return "LowBat";
    case DeviceState::Charging: return "Charging";
    case DeviceState::Sleep: return "Sleep";
    case DeviceState::ScreenOff: return "ScreenOff";
    case DeviceState::Update: return "Update";
    case DeviceState::Error: return "Error";
    case DeviceState::WifiConnecting: return "WifiConnecting";
    case DeviceState::WifiConnected: return "WifiConnected";
    case DeviceState::WifiReady: return "WifiReady";
    case DeviceState::ConfigSaved: return "ConfigSaved";
  }
  return "Unknown";
}

const char* networkStateName(NetworkState state) {
  switch (state) {
    case NetworkState::Off: return "Off";
    case NetworkState::SerialReady: return "SerialReady";
    case NetworkState::WiFiConnecting: return "WiFiConnecting";
    case NetworkState::WiFiConnected: return "WiFiConnected";
    case NetworkState::WebSocketConnecting: return "WebSocketConnecting";
    case NetworkState::WebSocketConnected: return "WebSocketConnected";
    case NetworkState::WebSocketDisconnected: return "WebSocketDisconnected";
    case NetworkState::Error: return "Error";
  }
  return "Unknown";
}
