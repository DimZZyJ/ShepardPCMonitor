#include "ui.h"
#include "font_render.h"

void UI::clear(uint16_t color) {
  tft.fillScreen(color);
}

void UI::fillRect(int x, int y, int w, int h, uint16_t color) {
  tft.fillRect(x, y, w, h, color);
}

void UI::text(int x, int y, const String& str, uint16_t color, uint8_t scale) {
  fontDrawText(tft, x, y, str, color, scale);
}

void UI::textBg(int x, int y, const String& str, uint16_t color,
                uint16_t bg, uint8_t scale) {
  fontDrawTextBg(tft, x, y, str, color, bg, scale);
}

void UI::centeredText(int cx, int y, const String& str, uint16_t color,
                      uint8_t scale) {
  const int w = fontTextWidth(str, scale);
  fontDrawText(tft, cx - w / 2, y, str, color, scale);
}

void UI::header(const String& title, const String& right) {
  tft.fillRect(0, 0, SCREEN_W, HEADER_H, COL_PANEL);
  text(4, 4, fontEllipsize(title, 18), COL_ACCENT);
  if (right.length()) {
    const String r = fontEllipsize(right, 10);
    text(SCREEN_W - 4 - fontTextWidth(r), 4, r, COL_DIM);
  }
  tft.drawFastHLine(0, HEADER_H - 1, SCREEN_W, COL_PANEL2);
}

void UI::button(int x, int y, int w, int h, const String& label,
                uint16_t bg, uint16_t fg, bool border) {
  tft.fillRoundRect(x, y, w, h, 4, bg);
  if (border) tft.drawRoundRect(x, y, w, h, 4, fg);
  centeredText(x + w / 2, y + (h - FONT_CHAR_H) / 2,
               fontEllipsize(label, w / FONT_CHAR_W), fg);
}
