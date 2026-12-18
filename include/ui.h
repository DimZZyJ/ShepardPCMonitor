#ifndef UI_H
#define UI_H

#include <Arduino.h>
#include <TFT_eSPI.h>
#include "config.h"

// Только отрисовка: сенсор и калибровка больше не используются.
class UI {
 public:
  explicit UI(TFT_eSPI& display) : tft(display) {}

  void clear(uint16_t color = COL_BG);
  void fillRect(int x, int y, int w, int h, uint16_t color);

  void text(int x, int y, const String& str, uint16_t color = COL_TEXT,
            uint8_t scale = 1);
  void textBg(int x, int y, const String& str, uint16_t color,
              uint16_t bg, uint8_t scale = 1);
  void centeredText(int cx, int y, const String& str, uint16_t color = COL_TEXT,
                    uint8_t scale = 1);

  void header(const String& title, const String& right = "");
  void button(int x, int y, int w, int h, const String& label,
              uint16_t bg = COL_BTN, uint16_t fg = COL_TEXT, bool border = false);

 private:
  TFT_eSPI& tft;
};

#endif
