#include "WifiConfig.h"

static const char* kNamespace = "wifi";

void WifiConfig::begin() {
  prefs_.begin(kNamespace, false);
}

bool WifiConfig::isConfigured() {
  return prefs_.getBool("configured", false);
}

WifiCredentials WifiConfig::load() {
  WifiCredentials creds = {};
  prefs_.getString("ssid", creds.ssid, sizeof(creds.ssid));
  prefs_.getString("password", creds.password, sizeof(creds.password));
  prefs_.getString("host", creds.server_host, sizeof(creds.server_host));
  creds.server_port = prefs_.getUShort("port", 8765);
  return creds;
}

void WifiConfig::save(const WifiCredentials& creds) {
  prefs_.putString("ssid", creds.ssid);
  prefs_.putString("password", creds.password);
  prefs_.putString("host", creds.server_host);
  prefs_.putUShort("port", creds.server_port);
  prefs_.putBool("configured", true);
}

void WifiConfig::clear() {
  prefs_.clear();
}
