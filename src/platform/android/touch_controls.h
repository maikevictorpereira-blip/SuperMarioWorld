// touch_controls.h - on-screen gamepad logic for the Android build.
// SDL-free on purpose: it turns finger positions into SNES button bits, so it
// can be unit-tested on any host. Drawing and event plumbing live in
// touch_overlay.*.
#pragma once
#include <cstdint>
#include <map>
#include <vector>

namespace smwplat {

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

enum class Special { None, Rewind, FastForward, Menu };

struct TouchButton {
  uint16_t mask = 0;           // snes::Button bits (0 for special buttons)
  Special special = Special::None;
  Rect rect;
  const char* label = "";
};

class TouchControls {
 public:
  // Recomputes the layout for a screen of the given pixel size.
  void layout(int screenW, int screenH);

  // Finger positions in pixels.
  void fingerDown(int64_t id, float x, float y);
  void fingerMove(int64_t id, float x, float y);
  void fingerUp(int64_t id);
  void releaseAll() { fingers_.clear(); }

  uint16_t buttons() const;       // SNES button bits currently held
  bool rewindHeld() const;
  bool fastForwardHeld() const;
  bool takeMenuRequest() { bool r = menuRequest_; menuRequest_ = false; return r; }
  bool anyFinger() const { return !fingers_.empty(); }

  const std::vector<TouchButton>& buttonList() const { return buttons_; }
  Rect dpadRect() const { return dpad_; }
  uint16_t dpadBits(float x, float y) const;  // direction bits for a point inside the d-pad area

 private:
  std::vector<TouchButton> buttons_;
  Rect dpad_;
  std::map<int64_t, std::pair<float, float>> fingers_;
  bool menuRequest_ = false;
};

}  // namespace smwplat
