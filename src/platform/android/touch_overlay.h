// touch_overlay.h - SDL glue that feeds finger events to TouchControls and draws
// the on-screen gamepad over the game.
#pragma once
#include "platform/android/touch_controls.h"
#include "platform/input_overlay.h"

namespace smwplat {

class TouchOverlay : public InputOverlay {
 public:
  void handleEvent(const SDL_Event& e, int outW, int outH) override;
  uint16_t buttons() const override { return controls_.buttons(); }
  bool rewind() const override { return controls_.rewindHeld(); }
  bool fastForward() const override { return controls_.fastForwardHeld(); }
  bool takeMenuRequest() override { return controls_.takeMenuRequest(); }
  void draw(SDL_Renderer* renderer, int outW, int outH) override;

 private:
  void ensureLayout(int w, int h);

  TouchControls controls_;
  int layoutW_ = 0, layoutH_ = 0;
};

}  // namespace smwplat
