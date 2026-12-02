// Host-side unit test for the touch controls logic (no SDL needed).
#include <cstdio>

#include "core/common.h"
#include "platform/android/touch_controls.h"

using namespace smwplat;

static int failures = 0;
static void check(bool ok, const char* what) {
  std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}

static const TouchButton* find(const TouchControls& t, uint16_t mask, Special sp = Special::None) {
  for (const TouchButton& b : t.buttonList())
    if (b.mask == mask && b.special == sp) return &b;
  return nullptr;
}
static void centre(const TouchButton* b, float& x, float& y) { x = b->rect.x + b->rect.w / 2; y = b->rect.y + b->rect.h / 2; }

int main() {
  std::printf("Touch controls test\n");
  TouchControls t;
  t.layout(2400, 1080);

  check(t.buttons() == 0, "no fingers -> no buttons");

  const Rect d = t.dpadRect();
  t.fingerDown(1, d.x + d.w * 0.05f, d.y + d.h * 0.5f);
  check(t.buttons() == snes::BTN_LEFT, "finger on the left of the d-pad -> LEFT");
  t.fingerMove(1, d.x + d.w * 0.95f, d.y + d.h * 0.05f);
  check(t.buttons() == (snes::BTN_RIGHT | snes::BTN_UP), "sliding to the top-right corner -> RIGHT+UP");
  t.fingerMove(1, d.x + d.w * 0.5f, d.y + d.h * 0.5f);
  check(t.buttons() == 0, "d-pad centre is a dead zone");

  float x, y;
  centre(find(t, snes::BTN_A), x, y);
  t.fingerDown(2, x, y);
  centre(find(t, snes::BTN_Y), x, y);
  t.fingerDown(3, x, y);
  check(t.buttons() == (snes::BTN_A | snes::BTN_Y), "two fingers hold A and Y together");
  t.fingerUp(2);
  check(t.buttons() == snes::BTN_Y, "releasing a finger releases its button");
  t.releaseAll();

  centre(find(t, 0, Special::Rewind), x, y);
  t.fingerDown(4, x, y);
  check(t.rewindHeld() && !t.fastForwardHeld() && t.buttons() == 0, "rewind button is a special, not a SNES button");
  t.releaseAll();
  centre(find(t, 0, Special::FastForward), x, y);
  t.fingerDown(5, x, y);
  check(t.fastForwardHeld() && !t.rewindHeld(), "fast-forward button");
  t.releaseAll();

  centre(find(t, 0, Special::Menu), x, y);
  t.fingerDown(6, x, y);
  check(t.takeMenuRequest() && !t.takeMenuRequest() && t.buttons() == 0, "menu button requests the menu once per tap");
  t.releaseAll();

  t.layout(1080, 2400);  // rotated
  check(find(t, snes::BTN_START) != nullptr && t.buttonList().size() == 11, "layout rebuilds for any screen size");

  std::printf(failures ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", failures);
  return failures ? 1 : 0;
}
