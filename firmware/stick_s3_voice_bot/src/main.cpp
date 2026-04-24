#include <Arduino.h>
#include <M5Unified.h>

#include "AudioCapture.h"
#include "ButtonGestures.h"
#include "DisplayUi.h"
#include "SerialProtocol.h"

ButtonGestures button;
DisplayUi ui;
AudioCapture audio;
SerialProtocol protocol(Serial);

bool recording = false;
uint32_t recording_started_ms = 0;
static constexpr uint32_t kMaxRecordingMs = 15000;

uint32_t last_activity_ms = 0;
static constexpr uint32_t kSleepTimeoutMs = 30000;

uint32_t last_battery_check_ms = 0;
static constexpr uint32_t kBatteryIntervalMs = 5000;

void startRecording() {
  recording = true;
  recording_started_ms = millis();
  protocol.sendAudioStart(AudioCapture::kSampleRate);
  protocol.sendStatus("recording");
  ui.setState(UiState::Listening);
}

void stopRecording() {
  recording = false;
  while (M5.Mic.isRecording()) {
    M5.delay(1);
  }
  protocol.sendAudioStop();
  protocol.sendStatus("transcribing");
  ui.setState(UiState::Processing);
}

void checkSerialReceive() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;
  // Parse simple JSON: {"type":"status","state":"..."}
  if (line.indexOf("\"type\":\"status\"") < 0) return;
  int idx = line.indexOf("\"state\":\"");
  if (idx < 0) return;
  idx += 9;
  int end = line.indexOf("\"", idx);
  if (end < 0) return;
  String state = line.substring(idx, end);
  if (state == "connected") ui.setState(UiState::Connected);
  else if (state == "done") ui.setState(UiState::Done);
  else if (state == "fail") ui.setState(UiState::Fail);
  else if (state == "processing") ui.setState(UiState::Processing);
  else if (state == "sending") ui.setState(UiState::Sending);
  else if (state == "error") ui.setState(UiState::Error);
  last_activity_ms = millis();
}

void checkBattery() {
  uint32_t now = millis();
  if (now - last_battery_check_ms < kBatteryIntervalMs) return;
  last_battery_check_ms = now;
  if (M5.Power.isCharging()) {
    if (ui.state() != UiState::Charging) ui.setState(UiState::Charging);
  } else if (M5.Power.getBatteryLevel() < 15) {
    if (ui.state() != UiState::LowBat) ui.setState(UiState::LowBat);
  }
}

void setup() {
  auto config = M5.config();
  M5.begin(config);
  Serial.begin(115200);
  delay(300);

  ui.begin();
  protocol.sendHello();
  last_activity_ms = millis();

  if (!audio.begin()) {
    protocol.sendStatus("mic_error");
    ui.setState(UiState::Error);
  } else {
    protocol.sendStatus("ready");
  }
}

void loop() {
  M5.update();
  const uint32_t now = millis();

  // Wake from sleep on any button press
  if (ui.state() == UiState::Sleep) {
    if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed()) {
      ui.setState(UiState::Ready);
      last_activity_ms = now;
    }
    ui.update(audio.level());
    delay(4);
    return;
  }

  // Front button: single click = toggle recording, double click = yes
  const ButtonGesture gesture = button.update(M5.BtnA.isPressed(), now);
  switch (gesture) {
    case ButtonGesture::SingleClick:
      last_activity_ms = now;
      if (recording) {
        stopRecording();
      } else {
        startRecording();
      }
      break;
    case ButtonGesture::DoubleClick:
      last_activity_ms = now;
      protocol.sendButton("approval_yes");
      ui.setState(UiState::Yes);
      break;
    case ButtonGesture::LongPress:
      last_activity_ms = now;
      protocol.sendButton("approval_no");
      ui.setState(UiState::No);
      break;
    case ButtonGesture::None:
    default:
      break;
  }

  // Side button: send Enter key
  if (M5.BtnB.wasPressed()) {
    last_activity_ms = now;
    protocol.sendButton("enter");
    ui.setState(UiState::Done);
  }

  // Recording: capture and send audio frames
  if (recording) {
    if (now - recording_started_ms > kMaxRecordingMs) {
      stopRecording();
    } else if (audio.recordFrame()) {
      protocol.sendAudioChunk(audio.samples(), audio.sampleCount());
    }
  }

  // Check for status messages from Mac
  checkSerialReceive();

  // Battery check every 5s
  checkBattery();

  // Idle timeout -> sleep (only from Ready state)
  if (!recording && ui.state() == UiState::Ready && now - last_activity_ms > kSleepTimeoutMs) {
    ui.setState(UiState::Sleep);
  }

  ui.update(audio.level());
  delay(4);
}
