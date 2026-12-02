// menu_renderer.h - draws a smw::DrawList with SDL2, using the built-in 5x7 font
// uploaded as a glyph atlas texture.
#pragma once
#include <SDL.h>

#include "game/draw_list.h"
#include "platform/text_backend.h"

namespace smwplat {

class MenuRenderer {
 public:
  ~MenuRenderer() { destroy(); }
  // Optional: draw text with a platform font (Android system font) instead of the built-in bitmap font.
  // Must be set before init(); the bitmap atlas is then not even created.
  void setTextBackend(TextBackend* backend) { backend_ = backend; }

  bool init(SDL_Renderer* renderer);
  void destroy();
  void render(SDL_Renderer* renderer, const smw::DrawList& list);

 private:
  void drawText(SDL_Renderer* renderer, const smw::DrawCmd& cmd, float x, float y, const smw::ColorF& color);

  void drawBackendText(SDL_Renderer* renderer, const smw::DrawCmd& cmd, float x, float y, const smw::ColorF& color);

  SDL_Texture* atlas_ = nullptr;
  TextBackend* backend_ = nullptr;
};

}  // namespace smwplat
