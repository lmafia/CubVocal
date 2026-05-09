#include "SerialTransport.h"

void SerialTransport::sendText(const char* json) {
  stream_.println(json);
}

void SerialTransport::sendBinary(const uint8_t* data, size_t len) {
  stream_.write(data, len);
}

bool SerialTransport::receiveText(char* buf, size_t bufLen) {
  if (!stream_.available()) return false;
  int len = stream_.readBytesUntil('\n', buf, bufLen - 1);
  if (len <= 0) return false;
  buf[len] = '\0';
  return true;
}
