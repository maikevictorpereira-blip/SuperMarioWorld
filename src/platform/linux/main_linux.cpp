// main_linux.cpp - desktop SDL2 entry point (Linux and Windows).
//
//   smw_linux "Super Mario World (USA).sfc" [options]
//
// Options:
//   --allstars <file>      All-Stars + World ROM (Luigi graphics source)
//   --aspect <4:3|16:9|16:10|21:9>
//   --square-pixels        1:1 pixels instead of the SNES 8:7 pixel aspect
//   --no-hud-edges         keep the status bar centred in widescreen
//   --fullscreen  --no-vsync  --bfi  --integer  --linear
//   --data-dir <dir>       saves and states (default: $XDG_DATA_HOME/smw_port)
//
// Keys: arrows, Z=B X=A A=Y S=X Q=L W=R, Enter=Start, RShift=Select.
//       Esc or F1 opens the menu (achievements, cheats, settings, states).
//       Tab fast-forward, Backspace rewind, F2 aspect, F3 status bar, F4 integer
//       scale, F5/F7 save/load state, F6 BFI, F11 fullscreen.
//       Gamepad: Select+Start (or Guide) opens the menu.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "platform/frontend.h"

namespace {

std::string defaultDataDir() {
  // Per-user data folder: ~/.local/share/smw_port (Linux), %APPDATA%\\SmwPort\\smw_port (Windows).
  if (char* pref = SDL_GetPrefPath("SmwPort", "smw_port")) {
    std::string dir = pref;
    SDL_free(pref);
    while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
    if (!dir.empty()) return dir;
  }
  if (const char* xdg = std::getenv("XDG_DATA_HOME")) {
    if (*xdg) return std::string(xdg) + "/smw_port";
  }
  if (const char* home = std::getenv("HOME")) return std::string(home) + "/.local/share/smw_port";
  return ".";
}

void usage() {
  std::printf(
      "usage: smw_linux <rom.sfc> [--allstars file] [--aspect 4:3|16:9|16:10|21:9] [--square-pixels]\n"
      "                 [--no-hud-edges] [--fullscreen] [--no-vsync] [--bfi] [--integer] [--linear]\n"
      "                 [--data-dir dir]\n");
}

}  // namespace

int main(int argc, char** argv) {
  smwplat::FrontendConfig cfg;
  cfg.dataDir = defaultDataDir();

  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return (i + 1 < argc) ? argv[++i] : std::string(); };
    if (a == "--allstars") cfg.allStarsPath = next();
    else if (a == "--data-dir") cfg.dataDir = next();
    else if (a == "--aspect") {
      const std::string v = next();
      if (v == "4:3") cfg.widescreen.preset = smw::AspectPreset::Native4x3;
      else if (v == "16:10") cfg.widescreen.preset = smw::AspectPreset::Wide16x10;
      else if (v == "21:9") cfg.widescreen.preset = smw::AspectPreset::Ultrawide21x9;
      else cfg.widescreen.preset = smw::AspectPreset::Wide16x9;
    }
    else if (a == "--square-pixels") cfg.widescreen.squarePixels = true;
    else if (a == "--no-hud-edges") cfg.widescreen.hudToEdges = false;
    else if (a == "--fullscreen") cfg.fullscreen = true;
    else if (a == "--no-vsync") cfg.vsync = false;
    else if (a == "--bfi") cfg.bfi = true;
    else if (a == "--integer") cfg.integerScale = true;
    else if (a == "--linear") cfg.linearFilter = true;
    else if (a == "--help" || a == "-h") { usage(); return 0; }
    else if (!a.empty() && a[0] != '-') cfg.romPath = a;
  }

  if (cfg.romPath.empty()) { usage(); return 2; }

  smwplat::Frontend frontend;
  if (!frontend.init(cfg)) {
    std::fprintf(stderr, "smw_linux: %s\n", frontend.error().c_str());
    return 1;
  }
  return frontend.run();
}
