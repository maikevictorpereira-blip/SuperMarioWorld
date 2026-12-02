#include "platform/menu_renderer.h"

#include <string>
#include <vector>

#include "game/font5x7.h"

namespace smwplat {

namespace {

SDL_Rect irect(float x, float y, float w, float h) { return SDL_Rect{int(x), int(y), int(w), int(h)}; }

void setColor(SDL_Renderer* r, const smw::ColorF& c) { SDL_SetRenderDrawColor(r, c.r8(), c.g8(), c.b8(), c.a8()); }

}  // namespace

bool MenuRenderer::init(SDL_Renderer* renderer) {
  destroy();
  if (backend_) return true;  // text comes from the platform font; no bitmap atlas needed
  const int width = smw::kGlyphCount * smw::kGlyphW, height = smw::kGlyphH;
  std::vector<uint32_t> pixels(size_t(width) * height, 0);
  for (int g = 0; g < smw::kGlyphCount; g++)
    for (int y = 0; y < smw::kGlyphH; y++)
      for (int x = 0; x < 5; x++)
        if (smw::glyphPixel(char(smw::kFirstGlyph + g), x, y)) pixels[size_t(y) * width + size_t(g) * smw::kGlyphW + x] = 0xFFFFFFFFu;

  // The atlas must be sampled with nearest filtering whatever the game's filter is.
  const char* previous = SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY);
  const std::string restore = previous ? previous : "0";
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
  atlas_ = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, width, height);
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, restore.c_str());
  if (!atlas_) return false;
  SDL_UpdateTexture(atlas_, nullptr, pixels.data(), width * int(sizeof(uint32_t)));
  SDL_SetTextureBlendMode(atlas_, SDL_BLENDMODE_BLEND);
  return true;
}

void MenuRenderer::destroy() {
  if (backend_) backend_->releaseTextures();
  if (atlas_) { SDL_DestroyTexture(atlas_); atlas_ = nullptr; }
}

void MenuRenderer::drawText(SDL_Renderer* renderer, const smw::DrawCmd& cmd, float x, float y, const smw::ColorF& color) {
  SDL_SetTextureColorMod(atlas_, color.r8(), color.g8(), color.b8());
  SDL_SetTextureAlphaMod(atlas_, color.a8());
  const int cell = smw::kGlyphW * cmd.scale;
  for (size_t i = 0; i < cmd.text.size(); i++) {
    int idx = int(static_cast<unsigned char>(cmd.text[i])) - smw::kFirstGlyph;
    if (idx < 0 || idx >= smw::kGlyphCount) idx = '?' - smw::kFirstGlyph;
    const SDL_Rect src = {idx * smw::kGlyphW, 0, smw::kGlyphW, smw::kGlyphH};
    const SDL_Rect dst = {int(x) + int(i) * cell, int(y), cell, smw::kGlyphH * cmd.scale};
    SDL_RenderCopy(renderer, atlas_, &src, &dst);
  }
}

void MenuRenderer::drawBackendText(SDL_Renderer* renderer, const smw::DrawCmd& cmd, float x, float y,
                                   const smw::ColorF& color) {
  int w = 0, h = 0;
  SDL_Texture* tex = backend_->texture(renderer, cmd.text, backend_->pixelSize(cmd.scale), w, h);
  if (!tex) return;
  SDL_SetTextureColorMod(tex, color.r8(), color.g8(), color.b8());
  SDL_SetTextureAlphaMod(tex, color.a8());
  const SDL_Rect dst = {int(x), int(y), w, h};
  SDL_RenderCopy(renderer, tex, nullptr, &dst);
}

void MenuRenderer::render(SDL_Renderer* renderer, const smw::DrawList& list) {
  if ((!atlas_ && !backend_) || list.cmds().empty()) return;
  SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
  for (const smw::DrawCmd& c : list.cmds()) {
    switch (c.type) {
      case smw::DrawCmd::Type::Rect: {
        setColor(renderer, c.c);
        const SDL_Rect r = irect(c.x, c.y, c.w, c.h);
        SDL_RenderFillRect(renderer, &r);
        break;
      }
      case smw::DrawCmd::Type::Border: {
        setColor(renderer, c.c);
        const float t = float(c.scale);
        const SDL_Rect edges[4] = {irect(c.x, c.y, c.w, t), irect(c.x, c.y + c.h - t, c.w, t),
                                   irect(c.x, c.y, t, c.h), irect(c.x + c.w - t, c.y, t, c.h)};
        for (const SDL_Rect& e : edges) SDL_RenderFillRect(renderer, &e);
        break;
      }
      case smw::DrawCmd::Type::VGradient: {
        const int rows = int(c.h);
        for (int i = 0; i < rows; i++) {
          setColor(renderer, c.c.mix(c.c2, rows > 1 ? float(i) / float(rows - 1) : 0.0f));
          const SDL_Rect line = irect(c.x, c.y + float(i), c.w, 1);
          SDL_RenderFillRect(renderer, &line);
        }
        break;
      }
      case smw::DrawCmd::Type::Text:
        if (backend_) {
          if (c.shadow) drawBackendText(renderer, c, c.x + float(c.scale), c.y + float(c.scale), smw::ColorF(0, 0, 0, c.c.a * 0.6f));
          drawBackendText(renderer, c, c.x, c.y, c.c);
        } else {
          if (c.shadow) drawText(renderer, c, c.x + float(c.scale), c.y + float(c.scale), smw::ColorF(0, 0, 0, c.c.a * 0.6f));
          drawText(renderer, c, c.x, c.y, c.c);
        }
        break;
    }
  }
}

}  // namespace smwplat
