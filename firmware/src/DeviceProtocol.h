#pragma once

#include <Arduino.h>
#include "Transport.h"

class DeviceProtocol {
 public:
  explicit DeviceProtocol(Transport& transport);

  void sendHello();
  void sendButton(const char* event);
  void sendAudioStart(uint32_t sample_rate);
  void sendAudioChunk(const int16_t* samples, size_t sample_count);
  void sendAudioStop();
  void sendStatus(const char* state);
  void sendStatusWithBattery(const char* state, int battery, int brightness);
  void sendOtaProgress(int progress);
  void sendOtaError(const char* message);

 private:
  Transport& transport_;
};
