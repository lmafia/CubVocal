#include "AppQueues.h"

#include "AppDebug.h"

void appQueuesInit(AppContext& app) {
  app.appEventQueue = xQueueCreate(32, sizeof(AppEvent));
  app.networkOutboxQueue = xQueueCreate(16, sizeof(NetworkMessage));
  app.audioCommandQueue = xQueueCreate(4, sizeof(AudioCommand));
  app.audioFrameQueue = xQueueCreate(8, sizeof(AudioFrame));
  app.playbackCommandQueue = xQueueCreate(4, sizeof(PlaybackCommand));
  app.playbackFrameQueue = xQueueCreate(8, sizeof(PlaybackFrame));

  if (!app.appEventQueue || !app.networkOutboxQueue || !app.audioCommandQueue ||
      !app.audioFrameQueue || !app.playbackCommandQueue || !app.playbackFrameQueue) {
    APP_LOG("queue", "failed to create queues");
  }
}

bool enqueueAppEvent(AppContext& app, AppEventType type, int value) {
  if (app.appEventQueue == nullptr) return false;
  AppEvent event{type, value};
  return xQueueSend(app.appEventQueue, &event, pdMS_TO_TICKS(10)) == pdTRUE;
}
