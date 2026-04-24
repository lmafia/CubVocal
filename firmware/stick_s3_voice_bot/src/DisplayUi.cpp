#include "DisplayUi.h"
#include "bg_base.h"
#include "bottom_sheet.h"

// Display: 135x240 portrait
// Layout: [0-178] background + character area, [178-240] bottom status strip (62px)

static const int CX = 67;   // center x
static const int CY = 98;   // center y (character area center)

void DisplayUi::begin() {
  M5.Display.setRotation(0);
  M5.Display.setTextDatum(middle_center);
  M5.Display.fillScreen(TFT_BLACK);
  setState(UiState::Ready);
}

void DisplayUi::setState(UiState state) {
  state_ = state;
  state_started_ms_ = millis();
  last_draw_ms_ = 0;
}

UiState DisplayUi::state() const { return state_; }

void DisplayUi::update(int16_t level) {
  const uint32_t now_ms = millis();
  if (state_ == UiState::Yes || state_ == UiState::No ||
      state_ == UiState::Done || state_ == UiState::Fail ||
      state_ == UiState::Error || state_ == UiState::Sending) {
    if (now_ms - state_started_ms_ > 2000) {
      setState(UiState::Ready);
    }
  }
  if (last_draw_ms_ == 0 || now_ms - last_draw_ms_ > 100) {
    last_draw_ms_ = now_ms;
    bool state_changed = (state_ != last_drawn_state_);
    if (state_changed) {
      drawFull();
      last_drawn_state_ = state_;
    } else {
      clearCatArea();
    }
    uint32_t frame = (now_ms - state_started_ms_) / 100;
    drawCat(frame, level);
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
    case UiState::Error:      return 10;
    case UiState::Fail:       return 10;  // reuse ERROR
    case UiState::LowBat:     return 10;  // reuse ERROR
    case UiState::Charging:   return 0;   // reuse READY
  }
  return 0;
}

// Cat bounding box (generous margin around all states)
static const int CAT_X = 30;
static const int CAT_Y = 72;
static const int CAT_W = 74;
static const int CAT_H = 54;

void DisplayUi::drawFull() {
  M5.Display.pushImage(0, 0, 135, 240, bg_base);
  int idx = bottomSheetIndex(state_);
  M5.Display.pushImage(kBottomX, kBottomY, kBottomW, kBottomH, bottom_sheets[idx]);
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
      bodyCol = TFT_DARKGREY; eyesOpen = false; break;
    case UiState::LowBat:
      bodyCol = (blink ? TFT_RED : TFT_ORANGE); break;
    case UiState::Charging:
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
    if (wave > 0) M5.Display.drawArc(CX - 28, CY + 4, 8, 6, 270, 90, TFT_GREEN);
    if (wave > 1) M5.Display.drawArc(CX - 32, CY + 4, 12, 10, 270, 90, TFT_GREEN);
    if (wave > 2) M5.Display.drawArc(CX + 28, CY + 4, 8, 6, 90, 270, TFT_GREEN);
    int bar = min(30, abs(level) / 200);
    M5.Display.fillRect(CX - 15, CY + 28, 30, 3, TFT_DARKGREY);
    M5.Display.fillRect(CX - 15, CY + 28, bar, 3, TFT_GREEN);
  }
}
