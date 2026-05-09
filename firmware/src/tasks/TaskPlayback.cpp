#include "TaskPlayback.h"

#include <Arduino.h>
#include <M5Unified.h>

#include "../AppContext.h"
#include "../AppDebug.h"
#include "../AppQueues.h"

static bool canPlayPrompt(AppContext& app, const char* name) {
  if (app.isRecording) {
    APP_LOG("playback", "skip %s while mic recording", name);
    return false;
  }
  return true;
}

static void playTranscriptionReadyBeep(AppContext& app) {
  if (!canPlayPrompt(app, "transcription beep")) return;
  M5.Speaker.setVolume(255);
  M5.Speaker.tone(1200, 70);
  vTaskDelay(pdMS_TO_TICKS(90));
  M5.Speaker.tone(1600, 90);
  vTaskDelay(pdMS_TO_TICKS(120));
  M5.Speaker.stop();
  APP_LOG("playback", "transcription ready beep");
}

static void playPermissionPromptBeep(AppContext& app) {
  if (!canPlayPrompt(app, "permission prompt beep")) return;
  M5.Speaker.setVolume(255);
  vTaskDelay(pdMS_TO_TICKS(50));
  M5.Speaker.tone(1800, 80);
  vTaskDelay(pdMS_TO_TICKS(110));
  M5.Speaker.tone(1200, 80);
  vTaskDelay(pdMS_TO_TICKS(110));
  M5.Speaker.tone(1800, 100);
  vTaskDelay(pdMS_TO_TICKS(130));
  M5.Speaker.stop();
  APP_LOG("playback", "permission prompt beep");
}

void TaskPlayback(void* param) {
  AppContext* app = static_cast<AppContext*>(param);
  if (app == nullptr) vTaskDelete(nullptr);

  PlaybackCommand command{};
  for (;;) {
    if (app->playbackCommandQueue != nullptr &&
        xQueueReceive(app->playbackCommandQueue, &command, pdMS_TO_TICKS(100)) == pdTRUE) {
      switch (command.type) {
        case PlaybackCommandType::TranscriptionReadyBeep:
          playTranscriptionReadyBeep(*app);
          break;
        case PlaybackCommandType::PermissionPromptBeep:
          playPermissionPromptBeep(*app);
          break;
        case PlaybackCommandType::Start:
        case PlaybackCommandType::Stop:
        case PlaybackCommandType::Cancel:
        default:
          break;
      }
    }
  }
}
