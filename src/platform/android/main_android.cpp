// main_android.cpp - native entry point of the Android build (runs as SDL_main
// inside SDLActivity). The Java launcher copies the user's ROM to the app's
// internal storage as rom.sfc (and optionally allstars.sfc) and passes the
// settings as command-line arguments.
#include <SDL.h>

#include <cstdio>
#include <string>

#include "platform/android/android_font.h"
#include "platform/android/touch_overlay.h"
#include "platform/frontend.h"

namespace {

bool fileExists(const std::string& path) {
  if (FILE* f = std::fopen(path.c_str(), "rb")) { std::fclose(f); return true; }
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  smwplat::FrontendConfig cfg;
  const char* internal = SDL_AndroidGetInternalStoragePath();
  const std::string dir = internal ? internal : ".";
  cfg.dataDir = dir;
  cfg.romPath = dir + "/rom.sfc";
  if (fileExists(dir + "/allstars.sfc")) cfg.allStarsPath = dir + "/allstars.sfc";
  cfg.fullscreen = true;

  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    if (a == "--aspect" && i + 1 < argc) {
      const std::string v = argv[++i];
      if (v == "4:3") cfg.widescreen.preset = smw::AspectPreset::Native4x3;
      else if (v == "16:10") cfg.widescreen.preset = smw::AspectPreset::Wide16x10;
      else if (v == "21:9") cfg.widescreen.preset = smw::AspectPreset::Ultrawide21x9;
      else cfg.widescreen.preset = smw::AspectPreset::Wide16x9;
    }
    else if (a == "--no-vsync") cfg.vsync = false;
    else if (a == "--bfi") cfg.bfi = true;
    else if (a == "--integer") cfg.integerScale = true;
    else if (a == "--linear") cfg.linearFilter = true;
    else if (a == "--no-hud-edges") cfg.widescreen.hudToEdges = false;
  }

  smwplat::Frontend frontend;
  smwplat::TouchOverlay touch;
  frontend.addOverlay(&touch);

  // Menu text uses the Android system font (via FontBridge.java).
  smwplat::AndroidFont systemFont;
  if (systemFont.available()) frontend.setTextBackend(&systemFont);
  else SDL_Log("smw: Android system font bridge unavailable; menu falls back to the built-in font");

  if (!frontend.init(cfg)) {
    SDL_Log("smw: %s", frontend.error().c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Super Mario World", frontend.error().c_str(), nullptr);
    return 1;
  }
  return frontend.run();
}
