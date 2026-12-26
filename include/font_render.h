#ifndef FONT_RENDER_H
#define FONT_RENDER_H

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <vector>
#include "Font8x16.h"

// Возвращает следующий Unicode-символ из UTF-8 строки и сдвигает индекс.
uint16_t fontNextCodepoint(const String& str, int& index);

// Количество символов (глифов) в строке, считая UTF-8 как один символ.
int fontLength(const String& str);

// Ширина строки в пикселях для заданного масштаба.
int fontTextWidth(const String& str, uint8_t scale = 1);

// Обрезает строку до maxGlyphs символов (с многоточием в конце).
String fontEllipsize(const String& str, int maxGlyphs);

// Возвращает подстроку, начиная с glyphStart, длиной glyphCount символов.
String fontSubstring(const String& str, int glyphStart, int glyphCount);

// Переносит текст по словам; каждая строка не длиннее maxGlyphs символов.
std::vector<String> fontWrap(const String& str, int maxGlyphs);

// Рисует одну строку. Фон не закрашивается.
void fontDrawText(TFT_eSPI& tft, int x, int y, const String& str,
                  uint16_t color, uint8_t scale = 1);
void fontDrawText(TFT_eSprite& sprite, int x, int y, const String& str,
                  uint16_t color, uint8_t scale = 1);

// Рисует строку с закрашиванием прямоугольника фона.
void fontDrawTextBg(TFT_eSPI& tft, int x, int y, const String& str,
                    uint16_t color, uint16_t bg, uint8_t scale = 1);

#endif
