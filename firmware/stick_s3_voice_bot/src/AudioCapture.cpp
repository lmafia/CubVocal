#include "AudioCapture.h"

bool AudioCapture::begin() {
  if (M5.Speaker.isEnabled()) {
    M5.Speaker.end();
  }
  auto cfg = M5.Mic.config();
  cfg.sample_rate = kSampleRate;
  M5.Mic.config(cfg);
  return M5.Mic.begin();
}

bool AudioCapture::recordFrame() {
  if (!M5.Mic.isEnabled()) {
    return false;
  }

  if (!M5.Mic.record(samples_, kFrameSamples, kSampleRate)) {
    return false;
  }

  int32_t sum = 0;
  for (size_t i = 0; i < kFrameSamples; ++i) {
    sum += abs(samples_[i]);
  }
  level_ = static_cast<int16_t>(sum / kFrameSamples);
  return true;
}

const int16_t* AudioCapture::samples() const {
  return samples_;
}

size_t AudioCapture::sampleCount() const {
  return kFrameSamples;
}

int16_t AudioCapture::level() const {
  return level_;
}

