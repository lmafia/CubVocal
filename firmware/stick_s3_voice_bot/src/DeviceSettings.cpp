#include "DeviceSettings.h"

static const char* kNamespace = "device";

void DeviceSettings::begin() {
  prefs_.begin(kNamespace, false);
}

DeviceSettingsData DeviceSettings::defaults() const {
  return {
    64,
    15,
    10000,
    30000,
    250,
    100,
    500,
  };
}

DeviceSettingsData DeviceSettings::load() {
  DeviceSettingsData settings = defaults();
  settings.brightness = prefs_.getUChar("brightness", settings.brightness);
  settings.low_battery_percent = prefs_.getUChar("low_bat", settings.low_battery_percent);
  settings.light_sleep_timeout_ms = prefs_.getUInt("sleep_ms", settings.light_sleep_timeout_ms);
  settings.screen_off_timeout_ms = prefs_.getUInt("off_ms", settings.screen_off_timeout_ms);
  settings.default_frame_ms = prefs_.getUShort("frame_ms", settings.default_frame_ms);
  settings.listen_frame_ms = prefs_.getUShort("listen_ms", settings.listen_frame_ms);
  settings.sleep_frame_ms = prefs_.getUShort("sleep_fr", settings.sleep_frame_ms);
  return settings;
}

void DeviceSettings::save(const DeviceSettingsData& settings) {
  prefs_.putUChar("brightness", settings.brightness);
  prefs_.putUChar("low_bat", settings.low_battery_percent);
  prefs_.putUInt("sleep_ms", settings.light_sleep_timeout_ms);
  prefs_.putUInt("off_ms", settings.screen_off_timeout_ms);
  prefs_.putUShort("frame_ms", settings.default_frame_ms);
  prefs_.putUShort("listen_ms", settings.listen_frame_ms);
  prefs_.putUShort("sleep_fr", settings.sleep_frame_ms);
}
