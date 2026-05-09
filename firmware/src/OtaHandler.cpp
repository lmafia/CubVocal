#include "OtaHandler.h"

#include <ESP.h>

static int extractIntValue(const String& line, const char* key, int fallback) {
  String needle = String("\"") + key + "\":";
  int start = line.indexOf(needle);
  if (start < 0) return fallback;
  start += needle.length();
  int end = line.indexOf(",", start);
  if (end < 0) end = line.indexOf("}", start);
  if (end <= start) return fallback;
  return atoi(line.substring(start, end).c_str());
}

static String extractStringValue(const String& line, const char* key) {
  String needle = String("\"") + key + "\":\"";
  int start = line.indexOf(needle);
  if (start < 0) return "";
  start += needle.length();
  int end = line.indexOf("\"", start);
  if (end < 0) return "";
  return line.substring(start, end);
}

static String hexSha256(const unsigned char digest[32]) {
  char hex[65];
  for (int i = 0; i < 32; i++) {
    snprintf(hex + i * 2, 3, "%02x", digest[i]);
  }
  hex[64] = '\0';
  return String(hex);
}

OtaHandler::OtaHandler(DeviceProtocol& protocol) : protocol_(protocol) {
  mbedtls_sha256_init(&sha_ctx_);
}

bool OtaHandler::handleMessage(const String& line) {
  if (line.indexOf("\"type\":\"ota_begin\"") >= 0) {
    int size = extractIntValue(line, "size", 0);
    String sha256 = extractStringValue(line, "sha256");
    if (size <= 0 || sha256.length() != 64) {
      abortOta("bad_ota_begin");
      return true;
    }
    beginOta(static_cast<size_t>(size), sha256);
    return true;
  }

  if (line.indexOf("\"type\":\"ota_chunk\"") >= 0) {
    int offset = extractIntValue(line, "offset", -1);
    int byte_count = extractIntValue(line, "bytes", 0);
    if (state_ != OtaState::Receiving || offset < 0 || byte_count <= 0 ||
        static_cast<size_t>(offset) != expected_offset_) {
      abortOta("bad_ota_chunk");
      return true;
    }
    expected_bytes_ = static_cast<size_t>(byte_count);
    return true;
  }

  if (line.indexOf("\"type\":\"ota_end\"") >= 0) {
    endOta();
    return true;
  }

  if (line.indexOf("\"type\":\"ota_abort\"") >= 0) {
    abortOta("host_aborted");
    return true;
  }

  return false;
}

void OtaHandler::handleBinary(const uint8_t* data, size_t len) {
  if (state_ != OtaState::Receiving) return;
  if (expected_bytes_ == 0 || len != expected_bytes_) {
    abortOta("chunk_size_mismatch");
    return;
  }

  mbedtls_sha256_update_ret(&sha_ctx_, data, len);
  size_t written = Update.write(const_cast<uint8_t*>(data), len);
  if (written != len) {
    abortOta("write_failed");
    return;
  }

  received_ += len;
  expected_offset_ += len;
  expected_bytes_ = 0;
  reportProgress();
}

OtaState OtaHandler::state() const { return state_; }

bool OtaHandler::isActive() const { return state_ == OtaState::Receiving; }

int OtaHandler::progress() const { return progress_; }

void OtaHandler::beginOta(size_t size, const String& sha256) {
  if (state_ == OtaState::Receiving) {
    abortOta("ota_busy");
    return;
  }

  total_size_ = size;
  received_ = 0;
  expected_offset_ = 0;
  expected_bytes_ = 0;
  progress_ = 0;
  last_reported_progress_ = -1;
  sha256_ = sha256;

  if (!Update.begin(total_size_, U_FLASH)) {
    state_ = OtaState::Error;
    protocol_.sendOtaError("firmware_too_large");
    return;
  }

  mbedtls_sha256_free(&sha_ctx_);
  mbedtls_sha256_init(&sha_ctx_);
  mbedtls_sha256_starts_ret(&sha_ctx_, 0);
  state_ = OtaState::Receiving;
  reportProgress();
}

void OtaHandler::endOta() {
  if (state_ != OtaState::Receiving) return;
  if (received_ != total_size_) {
    abortOta("incomplete_firmware");
    return;
  }

  unsigned char digest[32];
  mbedtls_sha256_finish_ret(&sha_ctx_, digest);
  if (!hexSha256(digest).equalsIgnoreCase(sha256_)) {
    abortOta("sha256_mismatch");
    return;
  }

  if (!Update.end(true)) {
    abortOta("validation_failed");
    return;
  }

  progress_ = 100;
  protocol_.sendOtaProgress(progress_);
  state_ = OtaState::Complete;
  protocol_.sendStatus("done");
  delay(500);
  ESP.restart();
}

void OtaHandler::abortOta(const char* reason) {
  if (state_ == OtaState::Receiving) {
    Update.abort();
  }
  state_ = OtaState::Error;
  expected_bytes_ = 0;
  protocol_.sendOtaError(reason);
}

void OtaHandler::reportProgress() {
  if (total_size_ == 0) {
    progress_ = 0;
  } else {
    progress_ = static_cast<int>((received_ * 100) / total_size_);
  }
  if (progress_ != last_reported_progress_) {
    last_reported_progress_ = progress_;
    protocol_.sendOtaProgress(progress_);
  }
}
