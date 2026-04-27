#pragma once

#include <Arduino.h>
#include "Transport.h"

class SerialTransport : public Transport {
 public:
  explicit SerialTransport(Stream& stream) : stream_(stream) {}

  bool isConnected() override { return true; }
  void sendText(const char* json) override;
  void sendBinary(const uint8_t* data, size_t len) override;
  bool receiveText(char* buf, size_t bufLen) override;

 private:
  Stream& stream_;
};
