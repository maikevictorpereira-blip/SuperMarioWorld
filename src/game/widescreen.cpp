#include "game/widescreen.h"

#include <algorithm>
#include <cmath>

namespace smw {

double aspectValue(const WidescreenConfig& cfg) {
  switch (cfg.preset) {
    case AspectPreset::Native4x3: return 4.0 / 3.0;
    case AspectPreset::Wide16x9: return 16.0 / 9.0;
    case AspectPreset::Wide16x10: return 16.0 / 10.0;
    case AspectPreset::Ultrawide21x9: return 21.0 / 9.0;
    case AspectPreset::Custom: return cfg.customAspect > 1.0 ? cfg.customAspect : 4.0 / 3.0;
  }
  return 4.0 / 3.0;
}

WidescreenLayout computeLayout(const WidescreenConfig& cfg) {
  WidescreenLayout out;
  const double par = cfg.squarePixels ? 1.0 : 8.0 / 7.0;
  if (cfg.preset != AspectPreset::Native4x3) {
    const double wanted = aspectValue(cfg) * snes::kScreenH / par;  // pixels across
    int extra = int(std::lround((wanted - snes::kScreenW) / 2.0));
    out.extraPerSide = std::clamp(extra, 0, snes::kMaxExtra);
  }
  out.width = snes::kScreenW + 2 * out.extraPerSide;
  out.height = snes::kScreenH;
  out.displayAspect = out.width * par / out.height;
  return out;
}

void applyWidescreen(snes::Snes& console, const WidescreenConfig& cfg) {
  const WidescreenLayout l = computeLayout(cfg);
  console.setWidescreen(l.extraPerSide);
  console.setHudAnchor(cfg.hudToEdges && l.extraPerSide > 0, cfg.hudLeftEnd, cfg.hudRightStart, cfg.hudMaxY);
}

}  // namespace smw
