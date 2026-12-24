"""Генератор моноширинного шрифта 8x16 (ASCII + знак градуса + кириллица) для TFT_eSPI.

Использование:
    py -3 tools/gen_font.py

На выходе создаётся include/Font8x16.h.
Исходный шрифт берётся из C:/Windows/Fonts/arial.ttf (можно изменить BROWSER_FONT).
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONT_PATH = Path("C:/Windows/Fonts/arial.ttf")
OUT_PATH = ROOT / "include" / "Font8x16.h"

GLYPH_W = 8
GLYPH_H = 16
CODEPOINTS = list(range(0x20, 0x7F)) + [0x00B0] + list(range(0x400, 0x460))


def render_glyph(ch: str, font: ImageFont.FreeTypeFont) -> bytes:
    img = Image.new("L", (GLYPH_W, GLYPH_H), 0)
    draw = ImageDraw.Draw(img)
    x0, y0, x1, y1 = font.getbbox(ch)
    w, h = x1 - x0, y1 - y0
    if ch == " " or w <= 0 or h <= 0:
        return bytes(GLYPH_H)
    px = (GLYPH_W - w) // 2 - x0
    py = (GLYPH_H - h) // 2 - y0
    draw.text((px, py), ch, font=font, fill=255)

    out = bytearray()
    for row in range(GLYPH_H):
        byte = 0
        for col in range(GLYPH_W):
            if img.getpixel((col, row)) >= 110:
                byte |= 0x80 >> col
        out.append(byte)
    return bytes(out)


def main() -> None:
    font = ImageFont.truetype(str(FONT_PATH), 13)
    glyphs = [render_glyph(chr(cp), font) for cp in CODEPOINTS]

    lines = [
        "// Сгенерировано tools/gen_font.py. Не редактируйте вручную.",
        "// Моноширинный шрифт 8x16: ASCII (0x20-0x7E) + знак градуса (U+00B0) + кириллица (U+0400-U+045F).",
        "#ifndef FONT_8X16_H",
        "#define FONT_8X16_H",
        "",
        '#include <Arduino.h>',
        "",
        "#define FONT_CHAR_W 8",
        "#define FONT_CHAR_H 16",
        f"#define FONT_GLYPH_COUNT {len(CODEPOINTS)}",
        "",
        "static const uint16_t FONT_CODEPOINTS[FONT_GLYPH_COUNT] PROGMEM = {",
    ]
    for i in range(0, len(CODEPOINTS), 12):
        chunk = ", ".join(f"0x{cp:04X}" for cp in CODEPOINTS[i : i + 12])
        lines.append(f"  {chunk},")
    lines += [
        "};",
        "",
        "static const uint8_t FONT_GLYPHS[FONT_GLYPH_COUNT][FONT_CHAR_H] PROGMEM = {",
    ]
    for cp, glyph in zip(CODEPOINTS, glyphs):
        vals = ", ".join(f"0x{b:02X}" for b in glyph)
        lines.append(f"  {{ {vals} }}, // U+{cp:04X} '{chr(cp)}'")
    lines += ["};", "", "#endif", ""]

    OUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    OUT_PATH.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {OUT_PATH}: {len(CODEPOINTS)} glyphs")

    # Небольшая визуальная проверка в консоли.
    for cp in (0x41, 0xB0, 0x416, 0x422, 0x440):
        glyph = glyphs[CODEPOINTS.index(cp)]
        print(f"\nU+{cp:04X} {chr(cp)}")
        for row in glyph:
            print("".join("#" if row & (0x80 >> c) else "." for c in range(GLYPH_W)))


if __name__ == "__main__":
    main()
