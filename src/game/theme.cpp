#include "game/theme.h"

namespace smw {

namespace {

const Theme kThemes[] = {
    // Mario: sky-blue panel, red header, coin-gold highlight.
    {"MARIO",
     ColorF(0.0f, 0.0f, 0.0f, 0.55f), ColorF::rgb8(24, 40, 96, 242), ColorF::rgb8(248, 248, 248),
     ColorF::rgb8(224, 48, 40), ColorF::rgb8(152, 16, 16), ColorF::rgb8(255, 232, 96),
     ColorF::rgb8(248, 248, 248), ColorF::rgb8(160, 176, 216), ColorF::rgb8(248, 200, 40),
     ColorF::rgb8(40, 24, 0), ColorF::rgb8(248, 192, 0), ColorF::rgb8(88, 216, 96),
     ColorF::rgb8(112, 120, 152), ColorF::rgb8(16, 24, 64, 235)},
    // Luigi: forest-green.
    {"LUIGI",
     ColorF(0.0f, 0.0f, 0.0f, 0.55f), ColorF::rgb8(16, 64, 40, 242), ColorF::rgb8(240, 248, 240),
     ColorF::rgb8(56, 176, 72), ColorF::rgb8(24, 112, 40), ColorF::rgb8(248, 248, 168),
     ColorF::rgb8(240, 248, 240), ColorF::rgb8(152, 200, 168), ColorF::rgb8(120, 224, 120),
     ColorF::rgb8(8, 40, 16), ColorF::rgb8(248, 208, 40), ColorF::rgb8(120, 232, 120),
     ColorF::rgb8(104, 136, 112), ColorF::rgb8(10, 40, 24, 235)},
    // Star Road: purple with a gold header.
    {"STAR ROAD",
     ColorF(0.0f, 0.0f, 0.0f, 0.55f), ColorF::rgb8(48, 24, 88, 242), ColorF::rgb8(255, 240, 200),
     ColorF::rgb8(248, 200, 40), ColorF::rgb8(216, 120, 24), ColorF::rgb8(72, 24, 0),
     ColorF::rgb8(248, 240, 255), ColorF::rgb8(184, 160, 216), ColorF::rgb8(104, 216, 248),
     ColorF::rgb8(16, 16, 56), ColorF::rgb8(255, 216, 64), ColorF::rgb8(120, 232, 168),
     ColorF::rgb8(128, 112, 160), ColorF::rgb8(32, 16, 64, 235)},
    // Castle: dark stone with lava-orange.
    {"CASTLE",
     ColorF(0.0f, 0.0f, 0.0f, 0.65f), ColorF::rgb8(32, 32, 40, 244), ColorF::rgb8(200, 200, 216),
     ColorF::rgb8(104, 104, 124), ColorF::rgb8(56, 56, 72), ColorF::rgb8(248, 168, 64),
     ColorF::rgb8(232, 232, 240), ColorF::rgb8(144, 144, 160), ColorF::rgb8(248, 120, 32),
     ColorF::rgb8(32, 8, 0), ColorF::rgb8(248, 176, 40), ColorF::rgb8(112, 208, 112),
     ColorF::rgb8(96, 96, 112), ColorF::rgb8(24, 24, 32, 238)},
};

constexpr int kCount = int(sizeof(kThemes) / sizeof(kThemes[0]));

}  // namespace

int themeCount() { return kCount; }

const Theme& themeAt(int index) {
  index %= kCount;
  if (index < 0) index += kCount;
  return kThemes[index];
}

}  // namespace smw
