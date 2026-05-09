#pragma once

#include <Arduino.h>
#include <functional>
#include <WiFi.h>
#include <WebSocketsClient.h>
#include "Transport.h"
#include "WifiConfig.h"

class WebSocketTransport : public Transport {
 public:
  WebSocketTransport();
  bool begin(const WifiCredentials& creds);

  bool isConnected() override;
  void sendText(const char* json) override;
  void sendBinary(const uint8_t* data, size_t len) override;
  bool receiveText(char* buf, size_t bufLen) override;
  void loop() override;
  bool receiveBinary(const uint8_t** data, size_t* len);
  void releaseBinary();

  // WiFi status
  bool isWifiConnected();
  IPAddress localIP();

 private:
  WebSocketsClient wsClient_;
  bool wsConnected_ = false;
  bool wifiReady_ = false;
  uint8_t* binaryFrame_ = nullptr;
  size_t binaryFrameLen_ = 0;

  // Ring buffer for incoming text messages
  static const int kRxBufferSize = 8;
  String rxBuffer_[kRxBufferSize];
  volatile int rxHead_ = 0;
  volatile int rxTail_ = 0;

  void pushMessage(const String& msg);

  static WebSocketTransport* instance_;
  static void wsEventCallback(WStype_t type, uint8_t* payload, size_t length);
  void handleEvent(WStype_t type, uint8_t* payload, size_t length);
};
