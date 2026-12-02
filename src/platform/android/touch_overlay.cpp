#include "platform/android/touch_overlay.h"

#include "core/common.h"

namespace smwplat {

namespace {

SDL_Rect toRect(const Rect& r) { return SDL_Rect{int(r.x), int(r.y), int(r.w), int(r.h)}; }

void fill(SDL_Renderer* r, const SDL_Rect& rc, Uint8 red, Uint8 green, Uint8 blue, Uint8 alpha) {
  SDL_SetRenderDrawColor(r, red, green, blue, alpha);
  SDL_RenderFillRect(r, &rc);
}

struct Tint { Uint8 r, g, b; };

// SNES face-button colours; neutral grey for the rest.
Tint tintFor(const TouchButton& b) {
  if (b.special != Special::None) return {120, 170, 230};
  switch (b.mask) {
    case snes::BTN_A: return {200, 60, 60};
    case snes::BTN_B: return {220, 190, 50};
    case snes::BTN_X: return {70, 100, 210};
    case snes::BTN_Y: return {70, 175, 90};
    default: return {170, 170, 170};
  }
}

}  // namespace

void TouchOverlay::ensureLayout(int w, int h) {
  if (w == layoutW_ && h == layoutH_) return;
  layoutW_ = w;
  layoutH_ = h;
  controls_.layout(w, h);
  controls_.releaseAll();  // positions are meaningless after a resize / rotation
}

void TouchOverlay::handleEvent(const SDL_Event& e, int outW, int outH) {
  ensureLayout(outW, outH);
  switch (e.type) {
    case SDL_FINGERDOWN:
      controls_.fingerDown(e.tfinger.fingerId, e.tfinger.x * outW, e.tfinger.y * outH);
      break;
    case SDL_FINGERMOTION:
      controls_.fingerMove(e.tfinger.fingerId, e.tfinger.x * outW, e.tfinger.y * outH);
      break;
    case SDL_FINGERUP:
      controls_.fingerUp(e.tfinger.fingerId);
      break;
    case SDL_APP_WILLENTERBACKGROUND:
      controls_.releaseAll();
      break;
    default: break;
  }
}

void TouchOverlay::draw(SDL_Renderer* r, int outW, int outH) {
  ensureLayout(outW, outH);
  SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
  const uint16_t held = controls_.buttons();

  // D-pad: a plus shape, with the pressed directions lit.
  const Rect d = controls_.dpadRect();
  fill(r, toRect({d.x, d.y + d.h * 0.34f, d.w, d.h * 0.32f}), 170, 170, 170, 70);
  fill(r, toRect({d.x + d.w * 0.34f, d.y, d.w * 0.32f, d.h}), 170, 170, 170, 70);
  const float t = d.w * 0.34f;
  if (held & snes::BTN_LEFT) fill(r, toRect({d.x, d.y + t, t, t}), 255, 255, 255, 140);
  if (held & snes::BTN_RIGHT) fill(r, toRect({d.x + d.w - t, d.y + t, t, t}), 255, 255, 255, 140);
  if (held & snes::BTN_UP) fill(r, toRect({d.x + t, d.y, t, t}), 255, 255, 255, 140);
  if (held & snes::BTN_DOWN) fill(r, toRect({d.x + t, d.y + d.h - t, t, t}), 255, 255, 255, 140);

  for (const TouchButton& b : controls_.buttonList()) {
    const Tint c = tintFor(b);
    const bool pressed = b.special == Special::Rewind    ? controls_.rewindHeld()
                         : b.special == Special::FastForward ? controls_.fastForwardHeld()
                         : b.special == Special::Menu        ? false
                                                              : (held & b.mask) != 0;
    fill(r, toRect(b.rect), c.r, c.g, c.b, pressed ? 190 : 80);
  }
}

}  // namespace smwplat
