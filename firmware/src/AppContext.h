#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "DeviceSettings.h"

enum class DeviceState {
  Booting,
  Ready,
  Connected,
  Listening,
  Processing,
  Sending,
  Done,
  Fail,
  Yes,
  No,
  Wait,
  LowBat,
  Charging,
  Sleep,
  ScreenOff,
  Update,
  Error,
  WifiConnecting,
  WifiConnected,
  WifiReady,
  ConfigSaved,
};

enum class NetworkState {
  Off,
  SerialReady,
  WiFiConnecting,
  WiFiConnected,
  WebSocketConnecting,
  WebSocketConnected,
  WebSocketDisconnected,
  Error,
};

struct AppContext {
  DeviceState deviceState;
  NetworkState networkState;

  bool isRecording;
  bool isOtaActive;
  bool playbackReserved;
  bool forceSerialMode;
  bool isCharging;

  uint8_t brightness;
  uint8_t wakeBrightness;
  int batteryPercent;
  int otaProgress;
  int16_t audioLevel;

  char wifiSsid[33];
  char wifiIp[20];

  uint32_t audioSeq;
  uint32_t droppedAudioFrames;
  uint32_t lastActivityMs;
  uint32_t stateEnteredMs;

  DeviceSettingsData settings;

  SemaphoreHandle_t stateMutex;

  QueueHandle_t appEventQueue;
  QueueHandle_t networkOutboxQueue;
  QueueHandle_t audioCommandQueue;
  QueueHandle_t audioFrameQueue;

  QueueHandle_t playbackCommandQueue;
  QueueHandle_t playbackFrameQueue;
};

void appContextInit(AppContext& app);
const char* deviceStateName(DeviceState state);
const char* networkStateName(NetworkState state);
