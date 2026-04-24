#pragma once

#include <Arduino.h>
#include <M5Unified.h>

enum class UiState {
  Ready,
  Connected,
  Listening,
  Sending,
  Done,
  Fail,
  Yes,
  No,
  Wait,
  Processing,
  LowBat,
  Charging,
  Sleep,
  Update,
  Error,
};

class DisplayUi {
 public:
  void begin();
  void setState(UiState state);
  void update(int16_t level = 0);
  UiState state() const;

 private:
  UiState state_ = UiState::Ready;
  UiState last_drawn_state_ = UiState::Ready;
  uint32_t state_started_ms_ = 0;
  uint32_t last_draw_ms_ = 0;

  void drawFull();
  void drawCat(uint32_t frame, int16_t level);
  void clearCatArea();
};
