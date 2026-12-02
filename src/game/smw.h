// smw.h - Super Mario World game layer on top of the SNES core.
//
// Responsibilities: identify and load the user's ROM, expose game state read
// from work RAM, run frames with rewind / fast-forward, apply cheats, evaluate
// achievements and configure widescreen rendering. No game data is bundled:
// everything is read from the ROM files the user supplies.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "core/snes.h"
#include "game/achievements.h"
#include "game/patches.h"
#include "game/rewind.h"
#include "game/smw_ram.h"
#include "game/widescreen.h"

namespace smw {

enum class RomKind {
  Unknown,
  Vanilla,   // "Super Mario World (USA).sfc"
  Hack,      // SMW-derived ROM hack (same header title, different contents)
  AllStars,  // "Super Mario All-Stars + Super Mario World (USA).sfc"
};

struct State {
  uint64_t frame = 0;
  uint8_t gameMode = 0;
  bool inLevel = false;
  int player = 0;  // 0 Mario, 1 Luigi
  int powerup = 0;
  int lives = 0;
  int coins = 0;
  uint16_t x = 0, y = 0;
  uint32_t score = 0;
  uint8_t itemBox = 0;
  uint8_t translevel = 0;
  int dragonCoins = 0;
  bool yoshi = false;
  uint8_t starTimer = 0;
};

struct Cheats {
  bool infiniteLives = false;
  bool invincible = false;
  int forcePowerup = -1;  // -1 off, 0 small, 1 big, 2 cape, 3 fire
};

// Tunable game constants and optional names, read from smw_config.txt ("key=value" lines):
//   warp_mode=0x0F      game mode written to start a level load (see Game::warpToLevel)
//   music_port=2        APU port the sound driver reads music commands from (0..3)
//   music_fade=0x80     command that fades the music out
//   music.05=Name       display name of music track 0x05
//   level.1C=Name       display name of translevel 0x1C
struct SmwConfig {
  uint8_t warpMode = 0x0F;
  int musicPort = 2;
  uint8_t musicFade = 0x80;
  std::map<int, std::string> musicNames, levelNames;

  std::string musicName(int id) const;
  std::string levelName(int id) const;
  static SmwConfig fromText(const std::string& text);
};

class Game {
 public:
  Game();

  static RomKind identify(const std::vector<uint8_t>& rom);

  // Loads "Super Mario World (USA).sfc" or a ROM hack. Returns false (and sets
  // message()) if the file is not a Super Mario World ROM.
  bool loadRom(const std::vector<uint8_t>& rom);
  // Optional: the All-Stars + World ROM, the source of the Luigi graphics.
  bool loadAllStars(const std::vector<uint8_t>& rom);

  bool ready() const { return ready_; }
  RomKind romKind() const { return kind_; }
  bool hasLuigiSource() const { return !allStars_.empty(); }
  const std::string& message() const { return message_; }

  void reset();
  // Advances one displayed frame: normally one emulated frame, N while
  // fast-forwarding, or one step back while rewinding.
  void runFrame();

  void setJoypad(int port, uint16_t buttons) { console_.setJoypad(port, buttons); }
  void setFastForward(int multiplier) { fastForward_ = multiplier < 1 ? 1 : (multiplier > 16 ? 16 : multiplier); }
  void setRewind(bool on) { rewinding_ = on; }

  void setWidescreen(const WidescreenConfig& cfg);
  const WidescreenConfig& widescreen() const { return wide_; }
  WidescreenLayout layout() const { return computeLayout(wide_); }

  void setConfig(const SmwConfig& c) { config_ = c; }
  const SmwConfig& config() const { return config_; }

  // Level select: jumps to a translevel from the overworld map or from inside a level.
  bool warpToLevel(int translevel);

  // Music player: runs only the sound chip (the game is frozen) and sends music commands.
  void playMusic(int track);
  void stopMusic();  // sends the fade-out command
  void runMusicFrame();

  Cheats& cheats() { return cheats_; }
  AchievementSet& achievements() { return achievements_; }
  const State& state() const { return state_; }
  size_t rewindSteps() const { return rewind_.steps(); }

  snes::Snes& console() { return console_; }
  const snes::Snes& console() const { return console_; }

  bool saveStateTo(std::vector<uint8_t>& out);
  bool loadStateFrom(const std::vector<uint8_t>& in);

 private:
  void refreshState();
  void applyCheats();

  snes::Snes console_;
  RomKind kind_ = RomKind::Unknown;
  bool ready_ = false;
  std::string message_;
  std::vector<uint8_t> allStars_;

  WidescreenConfig wide_;
  Cheats cheats_;
  SmwConfig config_;
  AchievementSet achievements_;
  RewindBuffer rewind_;
  State state_;
  int fastForward_ = 1;
  bool rewinding_ = false;
};

}  // namespace smw
