#include <Arduino.h>
#include <M5Unified.h>

#include "AppContext.h"
#include "AppDebug.h"
#include "AppQueues.h"
#include "DeviceSettings.h"
#include "WifiConfig.h"
#include "tasks/TaskDefs.h"

AppContext app;

void setup() {
  auto config = M5.config();
  M5.begin(config);
  Serial.begin(115200);

  APP_LOG("boot", "board=%d display_board=%d speaker_enabled=%d",
          static_cast<int>(M5.getBoard()),
          static_cast<int>(M5.Display.getBoard()),
          M5.Speaker.isEnabled());
  delay(300);

  appContextInit(app);
  appQueuesInit(app);

  WifiConfig wifiConfig;
  wifiConfig.begin();

  DeviceSettings deviceSettings;
  deviceSettings.begin();
  DeviceSettingsData settings = deviceSettings.load();

  M5.update();
  if (M5.BtnA.isPressed()) {
    wifiConfig.clear();
    app.forceSerialMode = true;
    APP_LOG("boot", "WiFi config cleared, using serial mode");
    while (M5.BtnA.isPressed()) {
      M5.update();
      delay(10);
    }
  }

  if (app.stateMutex != nullptr && xSemaphoreTake(app.stateMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    app.settings = settings;
    app.brightness = settings.brightness;
    app.wakeBrightness = settings.brightness;
    app.batteryPercent = M5.Power.getBatteryLevel();
    app.lastActivityMs = millis();
    app.stateEnteredMs = app.lastActivityMs;
    xSemaphoreGive(app.stateMutex);
  }

  createAppTasks(app);
  enqueueAppEvent(app, AppEventType::BootCompleted);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
