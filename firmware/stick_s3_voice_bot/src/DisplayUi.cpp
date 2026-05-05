#include "DisplayUi.h"
#include "bg_base.h"
#include "bottom_sheet.h"
#include "cat_done_sprite.h"
#include "cat_listen_sprite.h"
#include "cat_ready_sprite.h"
#include "cat_sleep_sprite.h"
#include "cat_wait_sprite.h"

// Display: 135x240 portrait
// Layout: [0-178] background + character area, [178-240] bottom status strip (62px)

static const int CX = 67;   // center x
static const int CY = 98;   // center of Cat Animation Area (18..178)

static bool usesReadySprite(UiState s) {
  return s == UiState::Ready || s == UiState::Connected ||
         s == UiState::WifiConnected || s == UiState::WifiReady ||
         s == UiState::Charging;
}

static bool usesWaitSprite(UiState s) {
  return s == UiState::Wait || s == UiState::Processing || s == UiState::Sending ||
         s == UiState::WifiConnecting || s == UiState::ConfigSaved;
}

static bool usesDoneSprite(UiState s) {
  return s == UiState::Done;
}

static bool usesFullSprite(UiState s) {
  return usesReadySprite(s) || usesWaitSprite(s) || usesDoneSprite(s) || s == UiState::Listening || s == UiState::Sleep;
}


void DisplayUi::begin() {
  M5.Display.setRotation(0);
  M5.Display.setTextDatum(middle_center);
  M5.Display.fillScreen(TFT_BLACK);
  setState(UiState::Ready);
  last_drawn_state_ = UiState::Error;
}

void DisplayUi::setState(UiState state) {
  const bool changed = state_ != state;
  state_ = state;
  state_started_ms_ = millis();
  last_draw_ms_ = 0;
  draw_tick_ = 0;
  if (changed && state_changed_callback_ != nullptr) state_changed_callback_(state_);
}

UiState DisplayUi::state() const { return state_; }

void DisplayUi::setFrameIntervals(uint16_t default_ms, uint16_t listen_ms, uint16_t sleep_ms) {
  default_frame_ms_ = default_ms;
  listen_frame_ms_ = listen_ms;
  sleep_frame_ms_ = sleep_ms;
}

void DisplayUi::setStateChangedCallback(void (*callback)(UiState state)) {
  state_changed_callback_ = callback;
}

void DisplayUi::setWifiInfo(const char* ssid, const char* ip) {
  strncpy(wifiSsid_, ssid, sizeof(wifiSsid_) - 1);
  wifiSsid_[sizeof(wifiSsid_) - 1] = '\0';
  strncpy(wifiIp_, ip, sizeof(wifiIp_) - 1);
  wifiIp_[sizeof(wifiIp_) - 1] = '\0';
}

void DisplayUi::setLinkIndicators(LinkIndicatorState wifi, LinkIndicatorState serial) {
  if (wifi_indicator_ == wifi && serial_indicator_ == serial) return;
  wifi_indicator_ = wifi;
  serial_indicator_ = serial;
  drawLinkIndicators();
}

void DisplayUi::setBatteryLevel(int percent) {
  percent = constrain(percent, 0, 100);
  if (battery_percent_ == percent) return;
  battery_percent_ = percent;
  drawBatteryIndicator();
}

void DisplayUi::setOtaProgress(int percent) {
  percent = constrain(percent, 0, 100);
  if (ota_progress_ == percent) return;
  ota_progress_ = percent;
  last_draw_ms_ = 0;
}

void DisplayUi::update(int16_t level) {
  const uint32_t now_ms = millis();
  if (state_ == UiState::Yes || state_ == UiState::No ||
      state_ == UiState::Done || state_ == UiState::Fail ||
      state_ == UiState::Error || state_ == UiState::Sending ||
      state_ == UiState::ConfigSaved || state_ == UiState::WifiReady) {
    if (now_ms - state_started_ms_ > 2000) {
      setState(UiState::Ready);
    }
  }
  uint32_t redraw_interval_ms = default_frame_ms_;
  if (state_ == UiState::Listening) redraw_interval_ms = listen_frame_ms_;
  else if (state_ == UiState::Sleep) redraw_interval_ms = sleep_frame_ms_;
  else if (state_ == UiState::ScreenOff) redraw_interval_ms = 0;
  if (redraw_interval_ms == 0) return;
  if (last_draw_ms_ == 0 || now_ms - last_draw_ms_ > redraw_interval_ms) {
    last_draw_ms_ = now_ms;
    bool state_changed = (state_ != last_drawn_state_);
    if (state_changed) {
      drawFull();
      last_drawn_state_ = state_;
    } else if (!usesFullSprite(state_)) {
      clearCatArea();
    }
    uint32_t frame = (usesReadySprite(state_) || state_ == UiState::Sleep || usesWaitSprite(state_) || usesDoneSprite(state_)) ? draw_tick_ : (now_ms - state_started_ms_) / 100;
    drawCat(frame, level);
    draw_tick_++;
  }
}

// Map UiState to bottom_sheet index (0-10)
// States without a dedicated strip fall back to a close match.
static int bottomSheetIndex(UiState s) {
  switch (s) {
    case UiState::Ready:      return 0;
    case UiState::Connected:  return 1;
    case UiState::Listening:  return 2;
    case UiState::Sending:    return 3;
    case UiState::Yes:        return 4;
    case UiState::No:         return 5;
    case UiState::Done:       return 6;
    case UiState::Wait:       return 7;
    case UiState::Processing: return 7;   // reuse WAIT
    case UiState::Update:     return 8;
    case UiState::Sleep:      return 9;
    case UiState::ScreenOff:  return 9;
    case UiState::Error:      return 10;
    case UiState::Fail:       return 10;  // reuse ERROR
    case UiState::LowBat:     return 10;  // reuse ERROR
    case UiState::Charging:   return 0;   // reuse READY
    case UiState::WifiConnecting: return 7;  // reuse WAIT
    case UiState::WifiConnected:  return 1;  // reuse CONNECTED
    case UiState::WifiReady:      return 1;  // reuse CONNECTED
    case UiState::ConfigSaved:    return 7;  // reuse WAIT
  }
  return 0;
}

// Character bounding box (sprite-sized so both sprite and fallback cat redraw cleanly)
static const int CAT_X = 13;
static const int CAT_Y = 34;
static const int CAT_W = 108;
static const int CAT_H = 108;

void DisplayUi::drawFull() {
  M5.Display.pushImage(0, 0, 135, 240, bg_base);
  drawLinkIndicators();
  drawBatteryIndicator();
  int idx = bottomSheetIndex(state_);
  M5.Display.pushImage(kBottomX, kBottomY, kBottomW, kBottomH, bottom_sheets[idx]);
}

static uint16_t indicatorColor(LinkIndicatorState state) {
  switch (state) {
    case LinkIndicatorState::Connected: return 0x9E2D;
    case LinkIndicatorState::Connecting: return 0xE5CB;
    case LinkIndicatorState::Error: return 0xDA8A;
    case LinkIndicatorState::Disabled: return 0x7C4E;
  }
  return 0x7C4E;
}

void DisplayUi::drawLinkIndicators() {
  M5.Display.fillRect(23, 9, 4, 4, indicatorColor(wifi_indicator_));
  M5.Display.fillRect(30, 9, 4, 4, indicatorColor(serial_indicator_));
}

void DisplayUi::drawBatteryIndicator() {
  for (int row = 0; row < 4; row++) {
    int src_idx = (9 + row) * 135 + 110;
    M5.Display.pushImage(110, 9 + row, 8, 1, &bg_base[src_idx]);
  }
  if (battery_percent_ < 0) return;
  int cells = 1;
  if (battery_percent_ > 66) cells = 3;
  else if (battery_percent_ > 33) cells = 2;
  uint16_t color = (cells == 1) ? 0xDA8A : 0x9E2D;
  for (int cell = 0; cell < cells; cell++) {
    M5.Display.fillRect(110 + cell * 3, 9, 2, 4, color);
  }
}

void DisplayUi::clearCatArea() {
  // Restore background pixels under the cat region
  for (int row = 0; row < CAT_H; row++) {
    int src_y = CAT_Y + row;
    int src_idx = src_y * 135 + CAT_X;
    M5.Display.pushImage(CAT_X, CAT_Y + row, CAT_W, 1, &bg_base[src_idx]);
  }
}

// ─── Cat Primitives ───
// Temporary geometric cat — will be replaced by sprite frames

void DisplayUi::drawCat(uint32_t frame, int16_t level) {
  if (usesReadySprite(state_)) {
    const int sprite_x = CX - (kReadySpriteFrameW / 2);
    const int sprite_y = CY - (kReadySpriteFrameH / 2);
    int sprite_frame = frame % kReadySpriteFrames;
    const uint16_t* src = cat_ready_sprite + sprite_frame * kReadySpriteFrameW * kReadySpriteFrameH;
    M5.Display.pushImage(sprite_x, sprite_y, kReadySpriteFrameW, kReadySpriteFrameH, src);
    drawWifiInfo();
    return;
  }

  if (state_ == UiState::Listening) {
    const int sprite_x = CX - (kListenSpriteFrameW / 2);
    const int sprite_y = CY - (kListenSpriteFrameH / 2);
    int amp = abs(level);
    int sprite_frame = 0;
    if (amp > 3200) sprite_frame = 3;
    else if (amp > 1800) sprite_frame = 2;
    else if (amp > 800) sprite_frame = 1;
    const uint16_t* src = cat_listen_sprite + sprite_frame * kListenSpriteFrameW * kListenSpriteFrameH;
    M5.Display.pushImage(sprite_x, sprite_y, kListenSpriteFrameW, kListenSpriteFrameH, src);
    return;
  }

  if (state_ == UiState::Sleep) {
    const int sprite_x = CX - (kSleepSpriteFrameW / 2);
    const int sprite_y = CY - (kSleepSpriteFrameH / 2);
    int sprite_frame = frame % kSleepSpriteFrames;
    const uint16_t* src = cat_sleep_sprite + sprite_frame * kSleepSpriteFrameW * kSleepSpriteFrameH;
    M5.Display.pushImage(sprite_x, sprite_y, kSleepSpriteFrameW, kSleepSpriteFrameH, src);
    return;
  }

  if (usesWaitSprite(state_)) {
    const int sprite_x = CX - (kWaitSpriteFrameW / 2);
    const int sprite_y = CY - (kWaitSpriteFrameH / 2);
    int sprite_frame = frame % kWaitSpriteFrames;
    const uint16_t* src = cat_wait_sprite + sprite_frame * kWaitSpriteFrameW * kWaitSpriteFrameH;
    M5.Display.pushImage(sprite_x, sprite_y, kWaitSpriteFrameW, kWaitSpriteFrameH, src);
    drawWifiInfo();
    return;
  }

  if (usesDoneSprite(state_)) {
    const int sprite_x = CX - (kDoneSpriteFrameW / 2);
    const int sprite_y = CY - (kDoneSpriteFrameH / 2);
    int sprite_frame = frame % kDoneSpriteFrames;
    const uint16_t* src = cat_done_sprite + sprite_frame * kDoneSpriteFrameW * kDoneSpriteFrameH;
    M5.Display.pushImage(sprite_x, sprite_y, kDoneSpriteFrameW, kDoneSpriteFrameH, src);
    return;
  }

  if (state_ == UiState::Update) {
    const int bar_x = CX - 40;
    const int bar_y = CY - 4;
    const int bar_w = 80;
    const int bar_h = 12;
    M5.Display.fillRoundRect(bar_x, bar_y, bar_w, bar_h, 4, TFT_DARKGREY);
    int fill_w = (bar_w - 4) * ota_progress_ / 100;
    if (fill_w > 0) {
      M5.Display.fillRoundRect(bar_x + 2, bar_y + 2, fill_w, bar_h - 4, 2, 0x9E2D);
    }
    M5.Display.setTextDatum(middle_center);
    M5.Display.setFont(&fonts::Font0);
    M5.Display.setTextSize(2);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", ota_progress_);
    M5.Display.drawString(pct, CX, CY + 22);
    M5.Display.setTextSize(1);
    M5.Display.drawString("Updating", CX, CY + 40);
    return;
  }

  bool blink = (frame % 20 < 2);

  // Color per state category
  uint16_t bodyCol = TFT_CYAN;
  bool eyesOpen = true;
  bool mouthOpen = false;

  switch (state_) {
    case UiState::Listening:
      bodyCol = TFT_GREEN; mouthOpen = true; break;
    case UiState::Sending:
      bodyCol = TFT_YELLOW; break;
    case UiState::Yes:
      bodyCol = TFT_GREEN; break;
    case UiState::No:
      bodyCol = TFT_RED; break;
    case UiState::Done:
      bodyCol = TFT_GREEN; break;
    case UiState::Fail:
    case UiState::Error:
      bodyCol = TFT_ORANGE; eyesOpen = false; break;
    case UiState::Wait:
    case UiState::Processing:
      bodyCol = TFT_DARKGREY; break;
    case UiState::Sleep:
    case UiState::ScreenOff:
      bodyCol = TFT_DARKGREY; eyesOpen = false; break;
    case UiState::LowBat:
      bodyCol = (blink ? TFT_RED : TFT_ORANGE); break;
    case UiState::Charging:
      bodyCol = TFT_GREEN; break;
    case UiState::WifiConnecting:
      bodyCol = TFT_YELLOW; mouthOpen = true; break;
    case UiState::WifiConnected:
    case UiState::WifiReady:
      bodyCol = TFT_GREENYELLOW; break;
    case UiState::ConfigSaved:
      bodyCol = TFT_GREEN; break;
    default:
      bodyCol = TFT_CYAN; break;
  }

  // Body
  M5.Display.fillRoundRect(CX - 22, CY - 8, 44, 36, 10, bodyCol);
  // Ears
  M5.Display.fillTriangle(CX - 20, CY - 8, CX - 14, CY - 22, CX - 6, CY - 8, bodyCol);
  M5.Display.fillTriangle(CX + 6, CY - 8, CX + 14, CY - 22, CX + 20, CY - 8, bodyCol);
  M5.Display.fillTriangle(CX - 17, CY - 10, CX - 13, CY - 19, CX - 8, CY - 10, TFT_PINK);
  M5.Display.fillTriangle(CX + 8, CY - 10, CX + 13, CY - 19, CX + 17, CY - 10, TFT_PINK);
  // Eyes
  if (!eyesOpen || blink) {
    M5.Display.drawLine(CX - 12, CY + 4, CX - 6, CY + 4, TFT_WHITE);
    M5.Display.drawLine(CX + 6, CY + 4, CX + 12, CY + 4, TFT_WHITE);
  } else {
    M5.Display.fillCircle(CX - 9, CY + 4, 4, TFT_WHITE);
    M5.Display.fillCircle(CX + 9, CY + 4, 4, TFT_WHITE);
    M5.Display.fillCircle(CX - 9, CY + 4, 2, TFT_BLACK);
    M5.Display.fillCircle(CX + 9, CY + 4, 2, TFT_BLACK);
  }
  // Whiskers
  M5.Display.drawLine(CX - 22, CY + 6, CX - 34, CY + 2, bodyCol);
  M5.Display.drawLine(CX - 22, CY + 8, CX - 34, CY + 8, bodyCol);
  M5.Display.drawLine(CX - 22, CY + 10, CX - 34, CY + 14, bodyCol);
  M5.Display.drawLine(CX + 22, CY + 6, CX + 34, CY + 2, bodyCol);
  M5.Display.drawLine(CX + 22, CY + 8, CX + 34, CY + 8, bodyCol);
  M5.Display.drawLine(CX + 22, CY + 10, CX + 34, CY + 14, bodyCol);
  // Mouth
  if (mouthOpen) {
    M5.Display.fillEllipse(CX, CY + 16, 6, 4, TFT_WHITE);
  } else {
    M5.Display.drawArc(CX, CY + 14, 5, 3, 0, 180, bodyCol);
  }

  // Listening: sound waves + level bar
  if (state_ == UiState::Listening) {
    int wave = (frame % 4);
    if (wave > 0) M5.Display.drawArc(CX - 28, CY, 8, 6, 270, 90, TFT_GREEN);
    if (wave > 1) M5.Display.drawArc(CX - 32, CY, 12, 10, 270, 90, TFT_GREEN);
    if (wave > 2) M5.Display.drawArc(CX + 28, CY, 8, 6, 90, 270, TFT_GREEN);
    int bar = min(30, abs(level) / 200);
    M5.Display.fillRect(CX - 15, CY + 22, 30, 3, TFT_DARKGREY);
    M5.Display.fillRect(CX - 15, CY + 22, bar, 3, TFT_GREEN);
  }

  // WiFi states: draw info text below cat
  drawWifiInfo();
}

void DisplayUi::drawWifiInfo() {
  M5.Display.setTextDatum(middle_center);
  M5.Display.setFont(&fonts::Font0);

  if (state_ == UiState::WifiConnecting) {
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
    String label = String("WiFi: ") + wifiSsid_;
    M5.Display.drawString(label, CX, CY + 28);
    const uint32_t now_ms = millis();
    int dots = ((now_ms - state_started_ms_) / 500) % 4;
    String dotsStr = "";
    for (int i = 0; i < dots; i++) dotsStr += ".";
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.drawString("Connecting" + dotsStr, CX, CY + 40);
  }
  else if (state_ == UiState::WifiConnected || state_ == UiState::WifiReady) {
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(TFT_GREENYELLOW, TFT_BLACK);
    M5.Display.drawString("WiFi OK", CX, CY + 28);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.drawString(wifiIp_, CX, CY + 40);
  }
  else if (state_ == UiState::ConfigSaved) {
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(TFT_GREEN, TFT_BLACK);
    M5.Display.drawString("WiFi Saved", CX, CY + 28);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.drawString("Restarting...", CX, CY + 40);
  }
  else if (state_ == UiState::Error) {
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(TFT_ORANGE, TFT_BLACK);
    M5.Display.drawString("WiFi Failed", CX, CY + 28);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.drawString("Using Serial", CX, CY + 40);
  }
}
