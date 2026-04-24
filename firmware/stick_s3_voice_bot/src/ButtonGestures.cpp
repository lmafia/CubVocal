#include "ButtonGestures.h"

ButtonGestures::ButtonGestures(uint32_t double_click_ms, uint32_t long_press_ms)
    : double_click_ms_(double_click_ms), long_press_ms_(long_press_ms) {}

ButtonGesture ButtonGestures::update(bool pressed, uint32_t now_ms) {
  if (pressed && !was_pressed_) {
    press_started_ms_ = now_ms;
    long_sent_ = false;
  }

  if (pressed && !long_sent_ && now_ms - press_started_ms_ >= long_press_ms_) {
    long_sent_ = true;
    pending_clicks_ = 0;
    was_pressed_ = pressed;
    return ButtonGesture::LongPress;
  }

  if (!pressed && was_pressed_) {
    if (!long_sent_) {
      ++pending_clicks_;
      last_release_ms_ = now_ms;
      if (pending_clicks_ >= 2) {
        pending_clicks_ = 0;
        was_pressed_ = pressed;
        return ButtonGesture::DoubleClick;
      }
    }
  }

  if (!pressed && pending_clicks_ == 1 && now_ms - last_release_ms_ > double_click_ms_) {
    pending_clicks_ = 0;
    was_pressed_ = pressed;
    return ButtonGesture::SingleClick;
  }

  was_pressed_ = pressed;
  return ButtonGesture::None;
}

