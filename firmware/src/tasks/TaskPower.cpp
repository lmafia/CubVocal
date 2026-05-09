#include "TaskPower.h"

#include <Arduino.h>
#include <M5Unified.h>
#include <math.h>

#include "../AppContext.h"
#include "../AppDebug.h"
#include "../AppQueues.h"

static constexpr uint32_t kActiveBatteryIntervalMs = 5000;
static constexpr uint32_t kIdleBatteryIntervalMs = 30000;
static constexpr uint32_t kLightSleepBatteryIntervalMs = 60000;
static constexpr uint32_t kScreenOffBatteryIntervalMs = 60000;
static constexpr uint32_t kScreenOffImuIntervalMs = 300;

static bool isPowerSaveState(DeviceState state) {
  return state == DeviceState::Sleep || state == DeviceState::ScreenOff;
}

static bool isIdleStatusState(DeviceState state) {
  return state == DeviceState::Ready || state == DeviceState::Connected ||
         state == DeviceState::WifiConnected || state == DeviceState::WifiReady ||
         state == DeviceState::Charging || state == DeviceState::LowBat;
}

static bool isBusyState(const AppContext& app) {
  return app.isRecording || app.isOtaActive || app.deviceState == DeviceState::Processing ||
         app.deviceState == DeviceState::Sending || app.deviceState == DeviceState::Update;
}

static bool detectShake(float& mag) {
  if (!M5.Imu.isEnabled()) return false;
  float x, y, z;
  if (!M5.Imu.getAccel(&x, &y, &z)) return false;
  mag = sqrtf(x * x + y * y + z * z);
  return mag > 2.0f;
}

static void enqueueStatus(AppContext& app) {
  NetworkMessage msg{};
  msg.type = NetworkMessageType::StatusWithBattery;
  xQueueSend(app.networkOutboxQueue, &msg, pdMS_TO_TICKS(10));
}

void TaskPower(void* param) {
  AppContext* app = static_cast<AppContext*>(param);
  if (app == nullptr) vTaskDelete(nullptr);

  uint32_t lastBatteryCheckMs = 0;
  uint32_t lastScreenOffImuCheckMs = 0;
  bool lastCharging = M5.Power.isCharging();

  for (;;) {
    DeviceState state = DeviceState::Booting;
    DeviceSettingsData settings{};
    uint32_t lastActivityMs = 0;
    bool busy = false;

    if (xSemaphoreTake(app->stateMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      state = app->deviceState;
      settings = app->settings;
      lastActivityMs = app->lastActivityMs;
      busy = isBusyState(*app);
      xSemaphoreGive(app->stateMutex);
    }

    const uint32_t now = millis();

    if (isPowerSaveState(state)) {
      bool wake = false;
      bool checkImu = state == DeviceState::Sleep;
      if (state == DeviceState::ScreenOff && now - lastScreenOffImuCheckMs >= kScreenOffImuIntervalMs) {
        lastScreenOffImuCheckMs = now;
        checkImu = true;
      }
      float mag = 0.0f;
      if (checkImu && detectShake(mag)) {
        APP_LOG("power", "imu wakeup mag=%.2f", mag);
        wake = true;
      }
      if (wake) {
        enqueueAppEvent(*app, AppEventType::Wakeup);
      } else if (state == DeviceState::Sleep && now - lastActivityMs > settings.screen_off_timeout_ms) {
        APP_LOG("power", "screen-off timeout");
        enqueueAppEvent(*app, AppEventType::ScreenOffTimeout);
      }
    }

    uint32_t interval = kActiveBatteryIntervalMs;
    if (isIdleStatusState(state)) interval = kIdleBatteryIntervalMs;
    else if (state == DeviceState::Sleep) interval = kLightSleepBatteryIntervalMs;
    else if (state == DeviceState::ScreenOff) interval = kScreenOffBatteryIntervalMs;

    if (!busy && now - lastBatteryCheckMs >= interval) {
      lastBatteryCheckMs = now;
      int battery = M5.Power.getBatteryLevel();
      enqueueAppEvent(*app, AppEventType::BatteryTick, battery);
      enqueueStatus(*app);

      bool charging = M5.Power.isCharging();
      if (charging != lastCharging) {
        lastCharging = charging;
        enqueueAppEvent(*app, AppEventType::ChargingChanged, charging ? 1 : 0);
      }
      if (!charging && battery < settings.low_battery_percent && !isPowerSaveState(state)) {
        enqueueAppEvent(*app, AppEventType::BatteryLow, battery);
      }
    }

    if (!busy && state == DeviceState::Ready && now - lastActivityMs > settings.light_sleep_timeout_ms) {
      APP_LOG("power", "idle timeout");
      enqueueAppEvent(*app, AppEventType::IdleTimeout);
    }

    vTaskDelay(pdMS_TO_TICKS(state == DeviceState::ScreenOff ? 80 : 100));
  }
}
