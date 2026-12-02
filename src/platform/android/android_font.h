// android_font.h - menu text drawn with the Android system font. Java's
// Paint/Typeface.DEFAULT (Roboto or the device's own font) measures and
// rasterizes each string through FontBridge.java; the pixels become SDL textures.
// No font files are bundled.
#pragma once
#include <jni.h>

#include <string>
#include <unordered_map>

#include "platform/text_backend.h"

namespace smwplat {

class AndroidFont : public TextBackend {
 public:
  AndroidFont();
  ~AndroidFont() override = default;

  // False if the Java bridge could not be set up (the caller should not use this backend).
  bool available() const { return ok_; }

  float width(const std::string& text, int scale) const override;
  float lineHeight(int scale) const override { return float(pixelSize(scale)); }
  int pixelSize(int scale) const override { return 9 * scale; }
  SDL_Texture* texture(SDL_Renderer* renderer, const std::string& text, int px, int& w, int& h) override;
  void releaseTextures() override;

 private:
  struct Entry { SDL_Texture* tex = nullptr; int w = 0, h = 0; };

  bool setup();
  static std::string key(const std::string& text, int px) { return std::to_string(px) + ":" + text; }

  bool ok_ = false;
  jclass bridge_ = nullptr;
  jmethodID measure_ = nullptr;
  jmethodID render_ = nullptr;
  mutable std::unordered_map<std::string, float> widths_;
  std::unordered_map<std::string, Entry> textures_;
};

}  // namespace smwplat
