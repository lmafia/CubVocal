#pragma once

#include <Arduino.h>
#include <cstddef>
#include <cstdint>

/// Abstract transport interface for sending protocol messages to the Mac helper.
/// Implemented by SerialTransport (USB) and WifiTransport (WebSocket).
class Transport {
 public:
  virtual ~Transport() = default;

  /// Send a JSON text message. Implementation decides framing
  /// (newline for serial, WebSocket text frame for WS).
  virtual void sendText(const char* json) = 0;

  /// Send raw binary data (audio PCM chunks).
  virtual void sendBinary(const uint8_t* data, size_t len) = 0;

  /// True if the transport is connected and ready to send.
  virtual bool isConnected() = 0;

  /// Called once per loop() iteration. Pumps events, handles reconnect, etc.
  virtual void loop() {}

  /// Non-blocking read of an incoming text message.
  /// Returns true if a complete message was read into `buf` (null-terminated).
  virtual bool receiveText(char* buf, size_t bufLen) { return false; }
};
