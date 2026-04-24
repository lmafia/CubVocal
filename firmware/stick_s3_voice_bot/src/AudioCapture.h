#pragma once

#include <Arduino.h>
#include <M5Unified.h>

class AudioCapture {
 public:
  static constexpr uint32_t kSampleRate = 16000;
  static constexpr size_t kFrameSamples = 200;

  bool begin();
  bool recordFrame();
  const int16_t* samples() const;
  size_t sampleCount() const;
  int16_t level() const;

 private:
  int16_t samples_[kFrameSamples] = {};
  int16_t level_ = 0;
};

