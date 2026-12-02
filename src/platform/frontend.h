// frontend.h - SDL2 frontend shared by the Linux and Android builds: window,
// renderer, audio, keyboard / gamepad input, hotkeys, SRAM and save-state files,
// frame pacing, vsync and black frame insertion.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include <SDL.h>

#include "game/menu.h"
#include "game/smw.h"
#include "platform/menu_renderer.h"
#include "platform/input_overlay.h"

namespace smwplat {

struct FrontendConfig {
  std::string romPath;
  std::string allStarsPath;  // optional: All-Stars + World ROM (Luigi graphics)
  std::string dataDir;       // .srm / .state files; created if missing
  std::string windowTitle = "Super Mario World";
  bool fullscreen = false;
  bool vsync = true;
  bool bfi = false;          // black frame insertion (needs a >=110 Hz display)
  bool integerScale = false;
  bool linearFilter = false;
  smw::WidescreenConfig widescreen;
};

class Frontend {
 public:
  Frontend() = default;
  ~Frontend() { shutdown(); }

  bool init(const FrontendConfig& cfg);
  void addOverlay(InputOverlay* overlay) { overlays_.push_back(overlay); }
  // Platform font for the menu (Android system font). Call before init(); ignored if not available.
  void setTextBackend(TextBackend* backend) { textBackend_ = backend; }
  int run();
  void shutdown();

  const std::string& error() const { return error_; }
  smw::Game& game() { return game_; }

 private:
  void handleEvents();
  void handleKey(SDL_Keycode key);
  void openController(int index);
  uint16_t keyboardButtons() const;
  uint16_t controllerButtons(SDL_GameController* pad) const;
  void presentFrame();
  void updateRefreshRate();
  void runOneFrame(uint16_t p1, uint16_t p2, bool rewind, bool fastForward);
  void drawBlack();
  void rebuildTexture(int width);
  void pushAudio();
  void saveSram();
  void saveStateFile();
  void loadStateFile();
  void menuKey(smw::MenuKey key);
  void openMenu();
  void applySettings(bool save);
  void applyMenuAction(smw::MenuAction action);
  void saveSettingsFile();
  void saveAchievements();
  void loadAchievements();
  std::string settingsPath() const;
  void toast(const std::string& text);
  std::string basePath(const char* ext) const;

  FrontendConfig cfg_;
  smw::Game game_;
  smw::Menu menu_{game_};
  MenuRenderer menuRenderer_;
  TextBackend* textBackend_ = nullptr;
  bool achDirty_ = false;
  std::string error_;

  SDL_Window* window_ = nullptr;
  SDL_Renderer* renderer_ = nullptr;
  SDL_Texture* texture_ = nullptr;
  int textureWidth_ = 0;
  SDL_AudioDeviceID audio_ = 0;
  std::vector<SDL_GameController*> pads_;
  std::vector<InputOverlay*> overlays_;

  bool running_ = false;
  bool fullscreen_ = false;
  int refreshRate_ = 60;
  uint64_t presents_ = 0;
  std::vector<uint8_t> lastSram_;
  uint32_t toastUntil_ = 0;
  bool sdlStarted_ = false;
};

}  // namespace smwplat
