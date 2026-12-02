// widescreen.h - aspect-ratio presets and the layout maths that turn them into
// "extra pixels per side" for the PPU, plus the status-bar edge anchoring.
#pragma once
#include "core/snes.h"

namespace smw {

enum class AspectPreset { Native4x3, Wide16x9, Wide16x10, Ultrawide21x9, Custom };

struct WidescreenConfig {
  AspectPreset preset = AspectPreset::Wide16x9;
  double customAspect = 16.0 / 9.0;  // used when preset == Custom
  bool squarePixels = false;         // false: 8:7 pixel aspect, like a real SNES on a 4:3 TV
  bool hudToEdges = true;            // move the status bar to the screen edges
  int hudLeftEnd = 96;               // source x ranges: left | centre | right
  int hudRightStart = 160;
  int hudMaxY = 40;                  // rows containing the status bar
};

struct WidescreenLayout {
  int extraPerSide = 0;
  int width = snes::kScreenW;
  int height = snes::kScreenH;
  double displayAspect = 4.0 / 3.0;
};

double aspectValue(const WidescreenConfig& cfg);
WidescreenLayout computeLayout(const WidescreenConfig& cfg);
void applyWidescreen(snes::Snes& console, const WidescreenConfig& cfg);

}  // namespace smw
