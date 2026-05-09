#include "AppEvents.h"

const char* appEventTypeName(AppEventType type) {
  switch (type) {
    case AppEventType::BootCompleted: return "BootCompleted";
    case AppEventType::ButtonASingleClick: return "ButtonASingleClick";
    case AppEventType::ButtonADoubleClick: return "ButtonADoubleClick";
    case AppEventType::ButtonALongPress: return "ButtonALongPress";
    case AppEventType::ButtonBSingleClick: return "ButtonBSingleClick";
    case AppEventType::ButtonBDoubleClick: return "ButtonBDoubleClick";
    case AppEventType::StartRecordingRequested: return "StartRecordingRequested";
    case AppEventType::StopRecordingRequested: return "StopRecordingRequested";
    case AppEventType::RecordingStarted: return "RecordingStarted";
    case AppEventType::RecordingStopped: return "RecordingStopped";
    case AppEventType::RecordingTimeout: return "RecordingTimeout";
    case AppEventType::SilenceDetected: return "SilenceDetected";
    case AppEventType::AudioFrameDropped: return "AudioFrameDropped";
    case AppEventType::MicError: return "MicError";
    case AppEventType::SerialReady: return "SerialReady";
    case AppEventType::WifiConnecting: return "WifiConnecting";
    case AppEventType::WifiConnected: return "WifiConnected";
    case AppEventType::WifiDisconnected: return "WifiDisconnected";
    case AppEventType::WsConnected: return "WsConnected";
    case AppEventType::WsDisconnected: return "WsDisconnected";
    case AppEventType::MacStatusConnected: return "MacStatusConnected";
    case AppEventType::MacStatusDone: return "MacStatusDone";
    case AppEventType::MacStatusFail: return "MacStatusFail";
    case AppEventType::MacStatusProcessing: return "MacStatusProcessing";
    case AppEventType::MacStatusSending: return "MacStatusSending";
    case AppEventType::MacStatusError: return "MacStatusError";
    case AppEventType::ConfigReceived: return "ConfigReceived";
    case AppEventType::DeviceConfigReceived: return "DeviceConfigReceived";
    case AppEventType::BrightnessReceived: return "BrightnessReceived";
    case AppEventType::BatteryTick: return "BatteryTick";
    case AppEventType::BatteryLow: return "BatteryLow";
    case AppEventType::ChargingChanged: return "ChargingChanged";
    case AppEventType::IdleTimeout: return "IdleTimeout";
    case AppEventType::ScreenOffTimeout: return "ScreenOffTimeout";
    case AppEventType::Wakeup: return "Wakeup";
    case AppEventType::OtaStart: return "OtaStart";
    case AppEventType::OtaProgress: return "OtaProgress";
    case AppEventType::OtaComplete: return "OtaComplete";
    case AppEventType::OtaError: return "OtaError";
    case AppEventType::PlaybackPromptRequested: return "PlaybackPromptRequested";
    case AppEventType::PlaybackStarted: return "PlaybackStarted";
    case AppEventType::PlaybackFinished: return "PlaybackFinished";
    case AppEventType::PlaybackError: return "PlaybackError";
    case AppEventType::PlaybackCancelled: return "PlaybackCancelled";
  }
  return "Unknown";
}
