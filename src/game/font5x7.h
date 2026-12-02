// font5x7.h - built-in 5x7 bitmap font (printable ASCII 32..126), so the menu
// needs no font files. Glyph cell is 6x8: 5 columns plus 1 spacing, 8 rows (7 plus descenders).
#pragma once
#include <string>

namespace smw {

constexpr int kGlyphW = 6;
constexpr int kGlyphH = 8;
constexpr int kFirstGlyph = 32;
constexpr int kGlyphCount = 95;

// True if pixel (x 0..4, y 0..7; row 7 holds descenders) of the glyph for `c` is set. Unknown characters draw as '?'.
bool glyphPixel(char c, int x, int y);

// Width in pixels of `text` at an integer scale.
inline int textWidth(const std::string& text, int scale) { return int(text.size()) * kGlyphW * scale; }

}  // namespace smw
