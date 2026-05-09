#include "TaskAudioCapture.h"

#include <Arduino.h>
#include <cstring>

#include "../AppContext.h"
#include "../AppDebug.h"
#include "../AppQueues.h"
#include "../AudioCapture.h"

static constexpr uint32_t kMaxRecordingMs = 15000;

static void emit(AppContext& app, AppEventType type, int value = 0) {
  if (!enqueueAppEvent(app, type, value)) {
    APP_LOG("audio", "drop event %s", appEventTypeName(type));
  }
}

static void sendNetwork(AppContext& app, const NetworkMessage& msg) {
  if (app.networkOutboxQueue == nullptr) return;
  if (xQueueSend(app.networkOutboxQueue, &msg, pdMS_TO_TICKS(10)) != pdTRUE) {
    APP_LOG("audio", "drop network type=%d", static_cast<int>(msg.type));
  }
}

static void startRecording(AppContext& app, AudioCapture& audio, bool& recording, uint32_t& startedMs) {
  if (recording) return;
  if (!audio.begin()) {
    NetworkMessage error{};
    error.type = NetworkMessageType::Status;
    strlcpy(error.text, "mic_error", sizeof(error.text));
    sendNetwork(app, error);
    emit(app, AppEventType::MicError);
    return;
  }

  recording = true;
  startedMs = millis();

  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    app.isRecording = true;
    app.audioSeq = 0;
    app.audioLevel = 0;
    xSemaphoreGive(app.stateMutex);
  }

  NetworkMessage msg{};
  msg.type = NetworkMessageType::AudioStart;
  msg.value = AudioCapture::kSampleRate;
  sendNetwork(app, msg);
  APP_LOG("audio", "start sample_rate=%lu", static_cast<unsigned long>(AudioCapture::kSampleRate));
  emit(app, AppEventType::RecordingStarted);
}

static void stopRecording(AppContext& app, AudioCapture& audio, bool& recording, const char* reason) {
  if (!recording) return;
  recording = false;
  while (audio.isActive()) {
    M5.delay(1);
  }
  audio.end();

  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    app.isRecording = false;
    app.audioLevel = 0;
    xSemaphoreGive(app.stateMutex);
  }

  NetworkMessage msg{};
  msg.type = NetworkMessageType::AudioStop;
  sendNetwork(app, msg);
  APP_LOG("audio", "stop reason=%s", reason);
  emit(app, AppEventType::RecordingStopped);
}

static void recordAudioFrame(AppContext& app, AudioCapture& audio) {
  if (!audio.recordFrame()) return;

  AudioFrame frame{};
  frame.sampleRate = AudioCapture::kSampleRate;
  frame.payloadSize = audio.sampleCount() * sizeof(int16_t);
  if (frame.payloadSize > sizeof(frame.payload)) {
    frame.payloadSize = sizeof(frame.payload);
  }
  memcpy(frame.payload, audio.samples(), frame.payloadSize);

  if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    frame.seq = app.audioSeq++;
    app.audioLevel = audio.level();
    xSemaphoreGive(app.stateMutex);
  }

  if (xQueueSend(app.audioFrameQueue, &frame, 0) != pdTRUE) {
    uint32_t dropped = 0;
    if (xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      dropped = ++app.droppedAudioFrames;
      xSemaphoreGive(app.stateMutex);
    }
    APP_LOG("audio", "drop count=%lu", static_cast<unsigned long>(dropped));
    emit(app, AppEventType::AudioFrameDropped, dropped);
  }
}

void TaskAudioCapture(void* param) {
  AppContext* app = static_cast<AppContext*>(param);
  if (app == nullptr) vTaskDelete(nullptr);

  AudioCapture audio;
  bool recording = false;
  uint32_t recordingStartedMs = 0;
  AudioCommand command{};

  for (;;) {
    while (xQueueReceive(app->audioCommandQueue, &command, 0) == pdTRUE) {
      switch (command.type) {
        case AudioCommandType::Start:
          startRecording(*app, audio, recording, recordingStartedMs);
          break;
        case AudioCommandType::Stop:
          stopRecording(*app, audio, recording, "command");
          break;
      }
    }

    if (recording) {
      const uint32_t now = millis();
      if (now - recordingStartedMs > kMaxRecordingMs) {
        emit(*app, AppEventType::RecordingTimeout);
        stopRecording(*app, audio, recording, "timeout");
      } else {
        recordAudioFrame(*app, audio);
        if (audio.isSilent(recordingStartedMs)) {
          emit(*app, AppEventType::SilenceDetected);
          stopRecording(*app, audio, recording, "silence");
        }
      }
    }

    vTaskDelay(pdMS_TO_TICKS(4));
  }
}
