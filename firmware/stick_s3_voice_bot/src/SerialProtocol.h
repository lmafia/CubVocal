#pragma once

#include <Arduino.h>

class SerialProtocol {
 public:
  explicit SerialProtocol(Print& serial);

  void sendHello();
  void sendButton(const char* event);
  void sendAudioStart(uint32_t sample_rate);
  void sendAudioChunk(const int16_t* samples, size_t sample_count);
  void sendAudioStop();
  void sendStatus(const char* state);

 private:
  Print& serial_;
};
