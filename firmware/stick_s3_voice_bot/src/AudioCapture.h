#pragma once

#include <Arduino.h>
#include <M5Unified.h>

class AudioCapture {
 public:
  static constexpr uint32_t kSampleRate = 16000;
  static constexpr size_t kFrameSamples = 200;
  static constexpr int16_t kSilenceThreshold = 300;  // avg abs amplitude
  static constexpr uint32_t kSilenceMs = 3000;       // silence duration to stop
  static constexpr uint32_t kMinRecordMs = 500;      // minimum recording time

  bool begin();
  void end();
  bool isEnabled() const;
  bool isActive() const { return mic_active_; }
  bool recordFrame();
  const int16_t* samples() const;
  size_t sampleCount() const;
  int16_t level() const;

  // VAD: returns true if silence detected for kSilenceMs
  bool isSilent(uint32_t recording_started_ms) const;

 private:
  int16_t samples_[kFrameSamples] = {};
  int16_t level_ = 0;
  uint32_t silence_started_ms_ = 0;
  bool was_silent_ = false;
  bool mic_active_ = false;
};

