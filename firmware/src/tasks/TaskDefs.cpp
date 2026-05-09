#include "TaskDefs.h"

#include <Arduino.h>

#include "TaskAudioCapture.h"
#include "TaskInput.h"
#include "TaskPlayback.h"
#include "TaskPower.h"
#include "TaskState.h"
#include "TaskTransport.h"
#include "TaskUi.h"

void createAppTasks(AppContext& app) {
  xTaskCreatePinnedToCore(TaskInput, "TaskInput", 2048, &app, 5, nullptr, 1);
  xTaskCreatePinnedToCore(TaskState, "TaskState", 4096, &app, 6, nullptr, 1);
  xTaskCreatePinnedToCore(TaskUi, "TaskUi", 4096, &app, 3, nullptr, 1);
  xTaskCreatePinnedToCore(TaskTransport, "TaskTransport", 4096, &app, 5, nullptr, 1);
  xTaskCreatePinnedToCore(TaskAudioCapture, "TaskAudioCapture", 4096, &app, 5, nullptr, 1);
  xTaskCreatePinnedToCore(TaskPower, "TaskPower", 2048, &app, 2, nullptr, 1);
  xTaskCreatePinnedToCore(TaskPlayback, "TaskPlayback", 2048, &app, 4, nullptr, 1);
}
