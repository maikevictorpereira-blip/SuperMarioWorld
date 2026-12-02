// text_backend.h - platform text rendering for the menu. A backend both measures
// text (so the menu can lay itself out) and turns a string into an SDL texture.
// The Android build implements this with the system font.
#pragma once
#include <string>

#include <SDL.h>

#include "game/text_metrics.h"

namespace smwplat {

class TextBackend : public smw::TextMetrics {
 public:
  // Font pixel size for a menu text scale.
  virtual int pixelSize(int scale) const = 0;
  // White text on a transparent background (tinted by the renderer). The texture
  // is owned by the backend; returns nullptr on failure.
  virtual SDL_Texture* texture(SDL_Renderer* renderer, const std::string& text, int px, int& w, int& h) = 0;
  // Frees cached textures; called before the SDL renderer is destroyed.
  virtual void releaseTextures() = 0;
};

}  // namespace smwplat
