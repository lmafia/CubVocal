#include "AudioCapture.h"

#include "AppDebug.h"

bool AudioCapture::begin() {
  if (M5.Mic.isEnabled()) return true;
  // Release speaker I2S bus for mic input
  if (M5.Speaker.isEnabled()) {
    M5.Speaker.end();
    vTaskDelay(pdMS_TO_TICKS(30));
  }

  auto cfg = M5.Mic.config();
  cfg.sample_rate = kSampleRate;
  M5.Mic.config(cfg);
  bool ok = M5.Mic.begin();
  if (ok) {
    was_silent_ = false;
    silence_started_ms_ = 0;
    level_ = 0;
    mic_active_ = true;
    APP_LOG("audio", "mic started");
  }
  return ok;

}

void AudioCapture::end() {
  if (M5.Mic.isEnabled()) {
    M5.Mic.end();
  }
  mic_active_ = false;
  level_ = 0;
}

bool AudioCapture::isEnabled() const {
  return M5.Mic.isEnabled();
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

  // Track silence state for VAD
  if (level_ < kSilenceThreshold) {
    if (!was_silent_) {
      was_silent_ = true;
      silence_started_ms_ = millis();
    }
  } else {
    was_silent_ = false;
  }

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

bool AudioCapture::isSilent(uint32_t recording_started_ms) const {
  uint32_t now = millis();
  // Don't trigger silence detection during minimum recording time
  if (now - recording_started_ms < kMinRecordMs) return false;
  return was_silent_ && (now - silence_started_ms_ >= kSilenceMs);
}
