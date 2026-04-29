#include "DeviceProtocol.h"

DeviceProtocol::DeviceProtocol(Transport& transport) : transport_(transport) {}

void DeviceProtocol::sendHello() {
  transport_.sendText("{\"type\":\"hello\",\"device\":\"stick-s3\",\"fw\":\"0.1.0\"}");
}

void DeviceProtocol::sendButton(const char* event) {
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"type\":\"button\",\"event\":\"%s\"}", event);
  transport_.sendText(buf);
}

void DeviceProtocol::sendAudioStart(uint32_t sample_rate) {
  char buf[128];
  snprintf(buf, sizeof(buf),
           "{\"type\":\"audio_start\",\"sample_rate\":%lu,\"channels\":1,\"format\":\"pcm_s16le\"}",
           static_cast<unsigned long>(sample_rate));
  transport_.sendText(buf);
}

void DeviceProtocol::sendAudioChunk(const int16_t* samples, size_t sample_count) {
  const size_t byte_count = sample_count * sizeof(int16_t);
  char buf[64];
  snprintf(buf, sizeof(buf), "{\"type\":\"audio_chunk\",\"bytes\":%u}", static_cast<unsigned>(byte_count));
  transport_.sendText(buf);
  transport_.sendBinary(reinterpret_cast<const uint8_t*>(samples), byte_count);
}

void DeviceProtocol::sendAudioStop() {
  transport_.sendText("{\"type\":\"audio_stop\"}");
}

void DeviceProtocol::sendStatus(const char* state) {
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"type\":\"status\",\"state\":\"%s\"}", state);
  transport_.sendText(buf);
}

void DeviceProtocol::sendStatusWithBattery(const char* state, int battery, int brightness) {
  char buf[160];
  snprintf(buf, sizeof(buf), "{\"type\":\"status\",\"state\":\"%s\",\"battery\":%d,\"brightness\":%d}", state, battery, brightness);
  transport_.sendText(buf);
}

void DeviceProtocol::sendOtaProgress(int progress) {
  char buf[128];
  snprintf(buf, sizeof(buf), "{\"type\":\"status\",\"state\":\"update\",\"ota_progress\":%d}", progress);
  transport_.sendText(buf);
}

void DeviceProtocol::sendOtaError(const char* message) {
  char buf[160];
  snprintf(buf, sizeof(buf), "{\"type\":\"status\",\"state\":\"error\",\"message\":\"%s\"}", message);
  transport_.sendText(buf);
}
