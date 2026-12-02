// colorf.h - ColorF: floating-point RGBA colour (components 0..1) used by the
// menu theme and draw list. Converts to and from 8-bit RGBA and SNES BGR555.
#pragma once
#include <cstdint>

namespace smw {

struct ColorF {
  float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;

  constexpr ColorF() = default;
  constexpr ColorF(float r_, float g_, float b_, float a_ = 1.0f) : r(r_), g(g_), b(b_), a(a_) {}

  static constexpr ColorF rgb8(int r8, int g8, int b8, int a8 = 255) {
    return ColorF(r8 / 255.0f, g8 / 255.0f, b8 / 255.0f, a8 / 255.0f);
  }
  // 0xRRGGBB plus a separate alpha.
  static constexpr ColorF hex(uint32_t rgb, float alpha = 1.0f) {
    return ColorF(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, alpha);
  }
  // SNES CGRAM colour (0bbbbbgggggrrrrr), handy for sampling the game's own palette.
  static constexpr ColorF fromBgr555(uint16_t c) {
    return ColorF((c & 31) / 31.0f, ((c >> 5) & 31) / 31.0f, ((c >> 10) & 31) / 31.0f, 1.0f);
  }

  constexpr ColorF withAlpha(float na) const { return ColorF(r, g, b, na); }
  constexpr ColorF scaled(float k) const { return ColorF(clamp01(r * k), clamp01(g * k), clamp01(b * k), a); }
  constexpr ColorF mix(const ColorF& o, float t) const {
    return ColorF(r + (o.r - r) * t, g + (o.g - g) * t, b + (o.b - b) * t, a + (o.a - a) * t);
  }

  constexpr uint8_t r8() const { return to8(r); }
  constexpr uint8_t g8() const { return to8(g); }
  constexpr uint8_t b8() const { return to8(b); }
  constexpr uint8_t a8() const { return to8(a); }
  constexpr uint32_t toRgba8() const {
    return (uint32_t(r8()) << 24) | (uint32_t(g8()) << 16) | (uint32_t(b8()) << 8) | a8();
  }
  constexpr uint16_t toBgr555() const {
    return uint16_t(((r8() >> 3) & 31) | (((g8() >> 3) & 31) << 5) | (((b8() >> 3) & 31) << 10));
  }

  constexpr bool operator==(const ColorF& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }

 private:
  static constexpr float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
  static constexpr uint8_t to8(float v) { return uint8_t(clamp01(v) * 255.0f + 0.5f); }
};

}  // namespace smw
