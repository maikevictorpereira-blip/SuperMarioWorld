// input_overlay.h - extension point for extra input sources drawn on top of the
// game (the Android touch controls implement this).
#pragma once
#include <cstdint>

#include <SDL.h>

namespace smwplat {

class InputOverlay {
 public:
  virtual ~InputOverlay() = default;

  // Called for every SDL event. `outW`/`outH` is the renderer output size in pixels.
  virtual void handleEvent(const SDL_Event& e, int outW, int outH) = 0;

  virtual uint16_t buttons() const = 0;  // player 1 buttons (snes::Button bits)
  virtual bool rewind() const { return false; }
  virtual bool fastForward() const { return false; }
  virtual bool takeMenuRequest() { return false; }  // true once per tap on a "menu" control

  virtual void draw(SDL_Renderer* renderer, int outW, int outH) = 0;
};

}  // namespace smwplat
