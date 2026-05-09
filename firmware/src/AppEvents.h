#pragma once

#include <Arduino.h>

enum class AppEventType {
  BootCompleted,

  ButtonASingleClick,
  ButtonADoubleClick,
  ButtonALongPress,
  ButtonBSingleClick,
  ButtonBDoubleClick,

  StartRecordingRequested,
  StopRecordingRequested,
  RecordingStarted,
  RecordingStopped,
  RecordingTimeout,
  SilenceDetected,
  AudioFrameDropped,
  MicError,

  SerialReady,
  WifiConnecting,
  WifiConnected,
  WifiDisconnected,
  WsConnected,
  WsDisconnected,

  MacStatusConnected,
  MacStatusDone,
  MacStatusFail,
  MacStatusProcessing,
  MacStatusSending,
  MacStatusError,

  ConfigReceived,
  DeviceConfigReceived,
  BrightnessReceived,

  BatteryTick,
  BatteryLow,
  ChargingChanged,

  IdleTimeout,
  ScreenOffTimeout,
  Wakeup,

  OtaStart,
  OtaProgress,
  OtaComplete,
  OtaError,

  PlaybackPromptRequested,
  PlaybackStarted,
  PlaybackFinished,
  PlaybackError,
  PlaybackCancelled,
};

struct AppEvent {
  AppEventType type;
  int value;
};

const char* appEventTypeName(AppEventType type);
