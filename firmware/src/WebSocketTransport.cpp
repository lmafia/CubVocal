#include "WebSocketTransport.h"

WebSocketTransport* WebSocketTransport::instance_ = nullptr;

WebSocketTransport::WebSocketTransport() {
  instance_ = this;
}

bool WebSocketTransport::begin(const WifiCredentials& creds) {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);
  WiFi.setAutoReconnect(true);
  WiFi.begin(creds.ssid, creds.password);

  // Wait up to 10 seconds for WiFi
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) {
    delay(100);
  }

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[wifi] connection failed");
    return false;
  }

  wifiReady_ = true;
  Serial.printf("[wifi] connected, IP: %s\n", WiFi.localIP().toString().c_str());

  wsClient_.begin(creds.server_host, creds.server_port, "/");
  wsClient_.onEvent(wsEventCallback);
  wsClient_.setReconnectInterval(5000);

  return true;
}

bool WebSocketTransport::isConnected() {
  return wsConnected_;
}

bool WebSocketTransport::isWifiConnected() {
  return wifiReady_ && WiFi.status() == WL_CONNECTED;
}

IPAddress WebSocketTransport::localIP() {
  return WiFi.localIP();
}

void WebSocketTransport::sendText(const char* json) {
  if (wsConnected_) {
    wsClient_.sendTXT(json);
  }
}

void WebSocketTransport::sendBinary(const uint8_t* data, size_t len) {
  if (wsConnected_) {
    wsClient_.sendBIN(data, len);
  }
}

bool WebSocketTransport::receiveText(char* buf, size_t bufLen) {
  if (rxHead_ == rxTail_) return false;
  String& msg = rxBuffer_[rxTail_ % kRxBufferSize];
  strncpy(buf, msg.c_str(), bufLen - 1);
  buf[bufLen - 1] = '\0';
  rxTail_++;
  return true;
}

void WebSocketTransport::loop() {
  wsClient_.loop();
}

bool WebSocketTransport::receiveBinary(const uint8_t** data, size_t* len) {
  if (binaryFrame_ == nullptr) return false;
  *data = binaryFrame_;
  *len = binaryFrameLen_;
  return true;
}

void WebSocketTransport::releaseBinary() {
  if (binaryFrame_ != nullptr) {
    delete[] binaryFrame_;
    binaryFrame_ = nullptr;
    binaryFrameLen_ = 0;
  }
}

void WebSocketTransport::pushMessage(const String& msg) {
  rxBuffer_[rxHead_ % kRxBufferSize] = msg;
  rxHead_++;
  // Drop oldest if buffer full
  if (rxHead_ - rxTail_ > kRxBufferSize) {
    rxTail_ = rxHead_ - kRxBufferSize;
  }
}

void WebSocketTransport::wsEventCallback(WStype_t type, uint8_t* payload, size_t length) {
  if (instance_) {
    instance_->handleEvent(type, payload, length);
  }
}

void WebSocketTransport::handleEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED:
      wsConnected_ = true;
      Serial.println("[ws] connected");
      break;

    case WStype_DISCONNECTED:
      wsConnected_ = false;
      Serial.println("[ws] disconnected");
      break;

    case WStype_TEXT:
      pushMessage(String((const char*)payload, length));
      break;

    case WStype_BIN:
      releaseBinary();
      binaryFrame_ = new uint8_t[length];
      if (binaryFrame_ != nullptr) {
        memcpy(binaryFrame_, payload, length);
        binaryFrameLen_ = length;
      }
      break;

    default:
      break;
  }
}
