#pragma once

#include <Arduino.h>
#include <Preferences.h>

struct WifiCredentials {
  char ssid[33];
  char password[65];
  char server_host[128];
  uint16_t server_port;
};

class WifiConfig {
 public:
  void begin();
  bool isConfigured();
  WifiCredentials load();
  void save(const WifiCredentials& creds);
  void clear();

 private:
  Preferences prefs_;
};
