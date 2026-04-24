#pragma once

#include <Arduino.h>

enum class ButtonGesture {
  None,
  SingleClick,
  DoubleClick,
  LongPress,
};

class ButtonGestures {
 public:
  ButtonGestures(uint32_t double_click_ms = 300, uint32_t long_press_ms = 700);

  ButtonGesture update(bool pressed, uint32_t now_ms);

 private:
  uint32_t double_click_ms_;
  uint32_t long_press_ms_;
  bool was_pressed_ = false;
  bool long_sent_ = false;
  uint32_t press_started_ms_ = 0;
  uint32_t last_release_ms_ = 0;
  uint8_t pending_clicks_ = 0;
};

