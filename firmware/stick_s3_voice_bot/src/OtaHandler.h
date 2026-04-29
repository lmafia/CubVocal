#pragma once

#include <Arduino.h>
#include <Update.h>
#include <mbedtls/sha256.h>

#include "DeviceProtocol.h"

enum class OtaState {
  Idle,
  Receiving,
  Complete,
  Error,
};

class OtaHandler {
 public:
  explicit OtaHandler(DeviceProtocol& protocol);

  bool handleMessage(const String& line);
  void handleBinary(const uint8_t* data, size_t len);

  OtaState state() const;
  bool isActive() const;
  int progress() const;

 private:
  DeviceProtocol& protocol_;
  OtaState state_ = OtaState::Idle;
  size_t total_size_ = 0;
  size_t received_ = 0;
  size_t expected_offset_ = 0;
  size_t expected_bytes_ = 0;
  int progress_ = 0;
  int last_reported_progress_ = -1;
  String sha256_;
  mbedtls_sha256_context sha_ctx_;

  void beginOta(size_t size, const String& sha256);
  void endOta();
  void abortOta(const char* reason);
  void reportProgress();
};
