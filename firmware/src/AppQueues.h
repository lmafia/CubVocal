#pragma once

#include <Arduino.h>

#include "AppContext.h"
#include "AppEvents.h"

enum class NetworkMessageType {
  Hello,
  Button,
  AudioStart,
  AudioStop,
  Status,
  StatusWithBattery,
  OtaProgress,
  OtaError,
};

struct NetworkMessage {
  NetworkMessageType type;
  int value;
  int value2;
  char text[32];
};

enum class AudioCommandType {
  Start,
  Stop,
};

struct AudioCommand {
  AudioCommandType type;
};

static constexpr size_t AUDIO_FRAME_MAX_BYTES = 512;

struct AudioFrame {
  uint32_t seq;
  uint16_t sampleRate;
  uint16_t payloadSize;
  uint8_t payload[AUDIO_FRAME_MAX_BYTES];
};

enum class PlaybackCommandType {
  Start,
  Stop,
  Cancel,
  TranscriptionReadyBeep,
  PermissionPromptBeep,
};

struct PlaybackCommand {
  PlaybackCommandType type;
};

struct PlaybackFrame {
  uint32_t seq;
  uint16_t sampleRate;
  uint16_t payloadSize;
  uint8_t payload[AUDIO_FRAME_MAX_BYTES];
};

void appQueuesInit(AppContext& app);
bool enqueueAppEvent(AppContext& app, AppEventType type, int value = 0);
