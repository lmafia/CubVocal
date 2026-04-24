#include "SerialProtocol.h"

SerialProtocol::SerialProtocol(Print& serial) : serial_(serial) {}

void SerialProtocol::sendHello() {
  serial_.println("{\"type\":\"hello\",\"device\":\"stick-s3\",\"fw\":\"0.1.0\"}");
}

void SerialProtocol::sendButton(const char* event) {
  serial_.printf("{\"type\":\"button\",\"event\":\"%s\"}\n", event);
}

void SerialProtocol::sendAudioStart(uint32_t sample_rate) {
  serial_.printf(
      "{\"type\":\"audio_start\",\"sample_rate\":%lu,\"channels\":1,\"format\":\"pcm_s16le\"}\n",
      static_cast<unsigned long>(sample_rate));
}

void SerialProtocol::sendAudioChunk(const int16_t* samples, size_t sample_count) {
  const size_t byte_count = sample_count * sizeof(int16_t);
  serial_.printf("{\"type\":\"audio_chunk\",\"bytes\":%u}\n", static_cast<unsigned>(byte_count));
  serial_.write(reinterpret_cast<const uint8_t*>(samples), byte_count);
}

void SerialProtocol::sendAudioStop() {
  serial_.println("{\"type\":\"audio_stop\"}");
}

void SerialProtocol::sendStatus(const char* state) {
  serial_.printf("{\"type\":\"status\",\"state\":\"%s\"}\n", state);
}
