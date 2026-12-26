#include "font_render.h"

#include <type_traits>

uint16_t fontNextCodepoint(const String& str, int& index) {
  if (index < 0 || index >= str.length()) return 0;
  const uint8_t c = static_cast<uint8_t>(str[index++]);
  if (c < 0x80) return c;

  if ((c & 0xE0) == 0xC0 && index < str.length()) {
    const uint8_t c1 = static_cast<uint8_t>(str[index++]);
    return static_cast<uint16_t>(((c & 0x1F) << 6) | (c1 & 0x3F));
  }
  if ((c & 0xF0) == 0xE0 && index + 1 < str.length()) {
    const uint8_t c1 = static_cast<uint8_t>(str[index++]);
    const uint8_t c2 = static_cast<uint8_t>(str[index++]);
    return static_cast<uint16_t>(((c & 0x0F) << 12) | ((c1 & 0x3F) << 6) | (c2 & 0x3F));
  }
  return '?';
}

static int glyphIndexFor(uint16_t cp) {
  // Коды идут по возрастанию: ASCII, знак градуса, кириллица.
  int lo = 0;
  int hi = FONT_GLYPH_COUNT - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    const uint16_t code = pgm_read_word(&FONT_CODEPOINTS[mid]);
    if (code == cp) return mid;
    if (code < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return -1;
}

int fontLength(const String& str) {
  int index = 0;
  int count = 0;
  while (fontNextCodepoint(str, index)) count++;
  return count;
}

int fontTextWidth(const String& str, uint8_t scale) {
  return fontLength(str) * FONT_CHAR_W * static_cast<int>(scale);
}

String fontSubstring(const String& str, int glyphStart, int glyphCount) {
  String out;
  int byteStart = 0;
  for (int g = 0; g < glyphStart; g++) {
    if (byteStart >= str.length()) return out;
    fontNextCodepoint(str, byteStart);
  }
  int byteEnd = byteStart;
  for (int g = 0; g < glyphCount && byteEnd < str.length(); g++) {
    fontNextCodepoint(str, byteEnd);
  }
  return str.substring(byteStart, byteEnd);
}

String fontEllipsize(const String& str, int maxGlyphs) {
  if (fontLength(str) <= maxGlyphs) return str;
  if (maxGlyphs <= 2) return fontSubstring(str, 0, maxGlyphs);
  return fontSubstring(str, 0, maxGlyphs - 2) + "..";
}

std::vector<String> fontWrap(const String& str, int maxGlyphs) {
  std::vector<String> result;
  if (maxGlyphs < 1) maxGlyphs = 1;

  int lineStart = 0;
  while (lineStart <= str.length()) {
    const int nl = str.indexOf('\n', lineStart);
    const int lineEnd = (nl < 0) ? str.length() : nl;
    const String line = str.substring(lineStart, lineEnd);

    String current;
    int currentLen = 0;
    int wordStart = 0;
    while (wordStart <= line.length()) {
      while (wordStart < line.length() && line[wordStart] == ' ') wordStart++;
      if (wordStart >= line.length()) break;
      int wordEnd = wordStart;
      while (wordEnd < line.length() && line[wordEnd] != ' ') wordEnd++;
      const String word = line.substring(wordStart, wordEnd);
      const int wordLen = fontLength(word);

      if (currentLen == 0) {
        current = word;
        currentLen = wordLen;
      } else if (currentLen + 1 + wordLen <= maxGlyphs) {
        current += " ";
        current += word;
        currentLen += 1 + wordLen;
      } else {
        result.push_back(current);
        current = word;
        currentLen = wordLen;
      }

      while (currentLen > maxGlyphs) {
        result.push_back(fontSubstring(current, 0, maxGlyphs));
        current = fontSubstring(current, maxGlyphs, fontLength(current) - maxGlyphs);
        currentLen = fontLength(current);
      }
      wordStart = wordEnd;
    }
    result.push_back(current);

    if (nl < 0) break;
    lineStart = nl + 1;
  }
  return result;
}

template <typename Surface>
static void drawText(Surface& tft, int x, int y, const String& str,
                     uint16_t color, uint8_t scale) {
  int index = 0;
  int glyph = 0;
  const int step = FONT_CHAR_W * static_cast<int>(scale);
  while (index < str.length()) {
    const uint16_t cp = fontNextCodepoint(str, index);
    if (!cp) break;
    int gi = glyphIndexFor(cp);
    if (gi < 0) gi = glyphIndexFor('?');
    if (gi < 0) { glyph++; continue; }
    const uint8_t* bitmap = &FONT_GLYPHS[gi][0];
    const int gx = x + glyph * step;
    if (std::is_same<Surface, TFT_eSPI>::value && scale == 1) {
      tft.drawBitmap(gx, y, bitmap, FONT_CHAR_W, FONT_CHAR_H, color);
      glyph++;
      continue;
    }
    {
      for (int row = 0; row < FONT_CHAR_H; row++) {
        const uint8_t bits = pgm_read_byte(bitmap + row);
        for (int col = 0; col < FONT_CHAR_W; col++) {
          if (bits & (0x80 >> col)) {
            tft.fillRect(gx + col * scale, y + row * scale, scale, scale, color);
          }
        }
      }
    }
    glyph++;
  }
}

void fontDrawText(TFT_eSPI& tft, int x, int y, const String& str,
                  uint16_t color, uint8_t scale) {
  drawText(tft, x, y, str, color, scale);
}

void fontDrawText(TFT_eSprite& sprite, int x, int y, const String& str,
                  uint16_t color, uint8_t scale) {
  drawText(sprite, x, y, str, color, scale);
}

void fontDrawTextBg(TFT_eSPI& tft, int x, int y, const String& str,
                    uint16_t color, uint16_t bg, uint8_t scale) {
  const int w = fontTextWidth(str, scale);
  const int h = FONT_CHAR_H * static_cast<int>(scale);
  if (w > 0 && h > 0) tft.fillRect(x, y, w, h, bg);
  fontDrawText(tft, x, y, str, color, scale);
}
