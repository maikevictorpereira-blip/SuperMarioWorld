// text_metrics.h - how wide and tall text is. The menu lays itself out through
// this interface so the platform can plug in a proportional system font (Android)
// instead of the built-in fixed-width bitmap font (default).
#pragma once
#include <string>

#include "game/font5x7.h"

namespace smw {

class TextMetrics {
 public:
  virtual ~TextMetrics() = default;
  virtual float width(const std::string& text, int scale) const = 0;
  virtual float lineHeight(int scale) const = 0;
};

// Metrics of the built-in 5x7 font.
class BitmapMetrics : public TextMetrics {
 public:
  float width(const std::string& text, int scale) const override { return float(textWidth(text, scale)); }
  float lineHeight(int scale) const override { return float(kGlyphH * scale); }
};

inline const TextMetrics& defaultMetrics() {
  static const BitmapMetrics m;
  return m;
}

}  // namespace smw
