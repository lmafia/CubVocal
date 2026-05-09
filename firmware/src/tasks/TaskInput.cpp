#include "TaskInput.h"

#include <Arduino.h>
#include <M5Unified.h>

#include "../AppContext.h"
#include "../AppDebug.h"
#include "../AppQueues.h"
#include "../ButtonGestures.h"

static void sendButtonEvent(AppContext& app, AppEventType type) {
  if (!enqueueAppEvent(app, type)) {
    APP_LOG("input", "drop %s", appEventTypeName(type));
  }
}

void TaskInput(void* param) {
  AppContext* app = static_cast<AppContext*>(param);
  ButtonGestures btnA;
  ButtonGestures btnB;

  for (;;) {
    M5.update();
    const uint32_t now = millis();

    switch (btnA.update(M5.BtnA.isPressed(), now)) {
      case ButtonGesture::SingleClick:
        APP_LOG("input", "BtnA SingleClick");
        sendButtonEvent(*app, AppEventType::ButtonASingleClick);
        break;
      case ButtonGesture::DoubleClick:
        APP_LOG("input", "BtnA DoubleClick");
        sendButtonEvent(*app, AppEventType::ButtonADoubleClick);
        break;
      case ButtonGesture::LongPress:
        APP_LOG("input", "BtnA LongPress");
        sendButtonEvent(*app, AppEventType::ButtonALongPress);
        break;
      case ButtonGesture::None:
      default:
        break;
    }

    switch (btnB.update(M5.BtnB.isPressed(), now)) {
      case ButtonGesture::SingleClick:
        sendButtonEvent(*app, AppEventType::ButtonBSingleClick);
        break;
      case ButtonGesture::DoubleClick:
        sendButtonEvent(*app, AppEventType::ButtonBDoubleClick);
        break;
      case ButtonGesture::LongPress:
      case ButtonGesture::None:
      default:
        break;
    }

    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
