#pragma once

#include <Arduino.h>
#include <Preferences.h>

struct DeviceSettingsData {
  uint8_t brightness;
  uint8_t low_battery_percent;
  uint32_t light_sleep_timeout_ms;
  uint32_t screen_off_timeout_ms;
  uint16_t default_frame_ms;
  uint16_t listen_frame_ms;
  uint16_t sleep_frame_ms;
};

class DeviceSettings {
 public:
  void begin();
  DeviceSettingsData load();
  void save(const DeviceSettingsData& settings);
  DeviceSettingsData defaults() const;

 private:
  Preferences prefs_;
};
