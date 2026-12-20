// Font3x5.h -- tiny pixel font for digits on a 64x64 panel.
#pragma once
#include "Framebuffer.h"

namespace cc {

// Each glyph: width, then 5 rows (bit 2 = leftmost column).
struct Glyph { char ch; uint8_t w; uint8_t rows[5]; };

static const Glyph kGlyphs[] = {
  {'0', 3, {0b111, 0b101, 0b101, 0b101, 0b111}},
  {'1', 3, {0b010, 0b110, 0b010, 0b010, 0b111}},
  {'2', 3, {0b111, 0b001, 0b111, 0b100, 0b111}},
  {'3', 3, {0b111, 0b001, 0b011, 0b001, 0b111}},
  {'4', 3, {0b101, 0b101, 0b111, 0b001, 0b001}},
  {'5', 3, {0b111, 0b100, 0b111, 0b001, 0b111}},
  {'6', 3, {0b111, 0b100, 0b111, 0b101, 0b111}},
  {'7', 3, {0b111, 0b001, 0b001, 0b010, 0b010}},
  {'8', 3, {0b111, 0b101, 0b111, 0b101, 0b111}},
  {'9', 3, {0b111, 0b101, 0b111, 0b001, 0b111}},
  {':', 1, {0b0, 0b1, 0b0, 0b1, 0b0}},
  {'-', 3, {0b000, 0b000, 0b111, 0b000, 0b000}},
  {'*', 3, {0b010, 0b101, 0b010, 0b000, 0b000}},  // degree sign
  {' ', 2, {0, 0, 0, 0, 0}},
  {'/', 3, {0b001, 0b001, 0b010, 0b100, 0b100}},
  {'|', 1, {0b1, 0b1, 0b1, 0b1, 0b1}},  // narrow "1" for tight spots (e.g. 104 -> "|04")
  // letters for day names: SUN MON TUE WED THU FRI SAT
  {'A', 3, {0b010, 0b101, 0b111, 0b101, 0b101}},
  {'D', 3, {0b110, 0b101, 0b101, 0b101, 0b110}},
  {'E', 3, {0b111, 0b100, 0b110, 0b100, 0b111}},
  {'F', 3, {0b111, 0b100, 0b110, 0b100, 0b100}},
  {'H', 3, {0b101, 0b101, 0b111, 0b101, 0b101}},
  {'I', 3, {0b111, 0b010, 0b010, 0b010, 0b111}},
  {'M', 3, {0b101, 0b111, 0b111, 0b101, 0b101}},
  {'N', 3, {0b110, 0b101, 0b101, 0b101, 0b101}},
  {'O', 3, {0b010, 0b101, 0b101, 0b101, 0b010}},
  {'R', 3, {0b110, 0b101, 0b110, 0b101, 0b101}},
  {'S', 3, {0b011, 0b100, 0b010, 0b001, 0b110}},
  {'T', 3, {0b111, 0b010, 0b010, 0b010, 0b010}},
  {'U', 3, {0b101, 0b101, 0b101, 0b101, 0b111}},
  {'W', 3, {0b101, 0b101, 0b111, 0b111, 0b101}},
};

inline const Glyph *findGlyph(char c) {
  for (const Glyph &g : kGlyphs)
    if (g.ch == c) return &g;
  return nullptr;
}

// Width in pixels of a string at the given scale (1 px spacing between glyphs).
inline int textWidth(const char *s, int scale = 1) {
  int w = 0;
  for (const char *p = s; *p; p++) {
    const Glyph *g = findGlyph(*p);
    if (!g) continue;
    w += (g->w + 1) * scale;
  }
  return w > 0 ? w - scale : 0;
}

inline int drawText(Framebuffer &fb, int x, int y, const char *s, RGB c, int scale = 1) {
  for (const char *p = s; *p; p++) {
    const Glyph *g = findGlyph(*p);
    if (!g) continue;
    for (int row = 0; row < 5; row++)
      for (int col = 0; col < g->w; col++)
        if (g->rows[row] & (1 << (g->w - 1 - col)))
          fb.fillRect(x + col * scale, y + row * scale, scale, scale, c);
    x += (g->w + 1) * scale;
  }
  return x;
}

// Draw text centred on (cx, cy).
inline void drawTextCentered(Framebuffer &fb, float cx, float cy, const char *s, RGB c, int scale = 1) {
  int w = textWidth(s, scale);
  int x = (int)floorf(cx - w / 2.0f + 0.5f);
  int y = (int)floorf(cy - 5 * scale / 2.0f + 0.5f);
  drawText(fb, x, y, s, c, scale);
}

}  // namespace cc
