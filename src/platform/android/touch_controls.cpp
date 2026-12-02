#include "platform/android/touch_controls.h"

#include <algorithm>

#include "core/common.h"

namespace smwplat {

void TouchControls::layout(int screenW, int screenH) {
  const float w = float(screenW), h = float(screenH);
  const float u = std::min(w, h) * 0.16f;  // base size of one button
  buttons_.clear();

  // D-pad, bottom left.
  dpad_ = {w * 0.03f, h - u * 3.4f, u * 3.0f, u * 3.0f};

  // Face buttons in the SNES diamond, bottom right: Y left, X top, A right, B bottom.
  const float cx = w - u * 2.7f, cy = h - u * 2.1f, d = u * 1.05f;
  auto face = [&](uint16_t mask, float fx, float fy, const char* label) {
    TouchButton b;
    b.mask = mask;
    b.rect = {fx - u * 0.5f, fy - u * 0.5f, u, u};
    b.label = label;
    buttons_.push_back(b);
  };
  face(snes::BTN_A, cx + d, cy, "A");
  face(snes::BTN_B, cx, cy + d, "B");
  face(snes::BTN_X, cx, cy - d, "X");
  face(snes::BTN_Y, cx - d, cy, "Y");

  // Shoulders, top corners.
  auto rect = [&](uint16_t mask, Special sp, float rx, float ry, float rw, float rh, const char* label) {
    TouchButton b;
    b.mask = mask;
    b.special = sp;
    b.rect = {rx, ry, rw, rh};
    b.label = label;
    buttons_.push_back(b);
  };
  rect(snes::BTN_L, Special::None, w * 0.02f, h * 0.03f, u * 2.0f, u * 0.9f, "L");
  rect(snes::BTN_R, Special::None, w - w * 0.02f - u * 2.0f, h * 0.03f, u * 2.0f, u * 0.9f, "R");

  // Select / Start, bottom centre.
  rect(snes::BTN_SELECT, Special::None, w * 0.5f - u * 1.35f, h - u * 0.95f, u * 1.2f, u * 0.6f, "SEL");
  rect(snes::BTN_START, Special::None, w * 0.5f + u * 0.15f, h - u * 0.95f, u * 1.2f, u * 0.6f, "START");

  // Emulator controls, top centre.
  rect(0, Special::Rewind, w * 0.5f - u * 1.5f, h * 0.03f, u * 1.4f, u * 0.7f, "<<");
  rect(0, Special::FastForward, w * 0.5f + u * 0.1f, h * 0.03f, u * 1.4f, u * 0.7f, ">>");
  rect(0, Special::Menu, w * 0.5f + u * 1.6f, h * 0.03f, u * 1.4f, u * 0.7f, "MENU");
}

void TouchControls::fingerDown(int64_t id, float x, float y) {
  fingers_[id] = {x, y};
  for (const TouchButton& b : buttons_)
    if (b.special == Special::Menu && b.rect.contains(x, y)) menuRequest_ = true;
}
void TouchControls::fingerMove(int64_t id, float x, float y) {
  auto it = fingers_.find(id);
  if (it != fingers_.end()) it->second = {x, y};
}
void TouchControls::fingerUp(int64_t id) { fingers_.erase(id); }

uint16_t TouchControls::dpadBits(float x, float y) const {
  const float cx = dpad_.x + dpad_.w * 0.5f, cy = dpad_.y + dpad_.h * 0.5f;
  const float dz = dpad_.w * 0.16f;
  uint16_t bits = 0;
  if (x - cx < -dz) bits |= snes::BTN_LEFT;
  if (x - cx > dz) bits |= snes::BTN_RIGHT;
  if (y - cy < -dz) bits |= snes::BTN_UP;
  if (y - cy > dz) bits |= snes::BTN_DOWN;
  return bits;
}

uint16_t TouchControls::buttons() const {
  uint16_t bits = 0;
  // A thumb that slides off the d-pad should keep steering, so the hit area is generous.
  Rect pad = dpad_;
  const float m = dpad_.w * 0.35f;
  pad.x -= m; pad.y -= m; pad.w += 2 * m; pad.h += 2 * m;
  for (const auto& f : fingers_) {
    const float x = f.second.first, y = f.second.second;
    if (pad.contains(x, y)) bits |= dpadBits(x, y);
    for (const TouchButton& b : buttons_)
      if (b.special == Special::None && b.rect.contains(x, y)) bits |= b.mask;
  }
  return bits;
}

static bool specialHeld(const std::vector<TouchButton>& list, const std::map<int64_t, std::pair<float, float>>& fingers,
                        Special which) {
  for (const auto& f : fingers)
    for (const TouchButton& b : list)
      if (b.special == which && b.rect.contains(f.second.first, f.second.second)) return true;
  return false;
}

bool TouchControls::rewindHeld() const { return specialHeld(buttons_, fingers_, Special::Rewind); }
bool TouchControls::fastForwardHeld() const { return specialHeld(buttons_, fingers_, Special::FastForward); }

}  // namespace smwplat
