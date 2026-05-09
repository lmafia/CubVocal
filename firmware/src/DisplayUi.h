#pragma once

#include <Arduino.h>
#include <M5Unified.h>

enum class UiState {
  Ready,
  Connected,
  Listening,
  Sending,
  Done,
  Fail,
  Yes,
  No,
  Wait,
  Processing,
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

enum class LinkIndicatorState {
  Disabled,
  Connecting,
  Connected,
  Error,
};

class DisplayUi {
 public:
  void begin();
  void setState(UiState state);
  void update(int16_t level = 0);
  UiState state() const;
  void setFrameIntervals(uint16_t default_ms, uint16_t listen_ms, uint16_t sleep_ms);
  void setWifiInfo(const char* ssid, const char* ip);
  void setLinkIndicators(LinkIndicatorState wifi, LinkIndicatorState serial);
  void setBatteryLevel(int percent);
  void setOtaProgress(int percent);
  void setStateChangedCallback(void (*callback)(UiState state));

 private:
  UiState state_ = UiState::Ready;
  UiState last_drawn_state_ = UiState::Ready;
  uint32_t state_started_ms_ = 0;
  uint32_t last_draw_ms_ = 0;
  uint32_t draw_tick_ = 0;
  uint16_t default_frame_ms_ = 250;
  uint16_t listen_frame_ms_ = 100;
  uint16_t sleep_frame_ms_ = 500;
  void (*state_changed_callback_)(UiState state) = nullptr;
  LinkIndicatorState wifi_indicator_ = LinkIndicatorState::Disabled;
  LinkIndicatorState serial_indicator_ = LinkIndicatorState::Disabled;
  int battery_percent_ = -1;
  int ota_progress_ = 0;
  char wifiSsid_[33] = {};
  char wifiIp_[20] = {};

  void drawFull();
  void drawCat(uint32_t frame, int16_t level);
  void clearCatArea();
  void drawLinkIndicators();
  void drawBatteryIndicator();
  void drawWifiInfo();
};
