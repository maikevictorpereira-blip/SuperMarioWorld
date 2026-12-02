#include "game/smw.h"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace smw {

namespace {
constexpr uint32_t kVanillaCrc32 = 0xB19ED489;  // "Super Mario World (USA).sfc"
constexpr size_t kVanillaSize = 0x80000;        // 512 KB
constexpr size_t kAllStarsSize = 0x200000;      // 2 MB
const char* const kHeaderTitle = "SUPER MARIOWORLD";
}  // namespace

namespace {
std::string trim(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
std::string hex2(int v) {
  char buf[8];
  std::snprintf(buf, sizeof buf, "%02X", v & 0xFF);
  return buf;
}
}  // namespace

std::string SmwConfig::musicName(int id) const {
  const auto it = musicNames.find(id);
  return it == musicNames.end() ? std::string() : it->second;
}

std::string SmwConfig::levelName(int id) const {
  const auto it = levelNames.find(id);
  return it == levelNames.end() ? std::string() : it->second;
}

SmwConfig SmwConfig::fromText(const std::string& text) {
  SmwConfig c;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
    try {
      if (key == "warp_mode") c.warpMode = uint8_t(std::stoi(value, nullptr, 0));
      else if (key == "music_port") c.musicPort = std::clamp(std::stoi(value, nullptr, 0), 0, 3);
      else if (key == "music_fade") c.musicFade = uint8_t(std::stoi(value, nullptr, 0));
      else if (key.rfind("music.", 0) == 0) c.musicNames[std::stoi(key.substr(6), nullptr, 16)] = value;
      else if (key.rfind("level.", 0) == 0) c.levelNames[std::stoi(key.substr(6), nullptr, 16)] = value;
    } catch (...) {
      continue;  // ignore malformed lines
    }
  }
  return c;
}

Game::Game() : achievements_(vanillaAchievements()) {}

RomKind Game::identify(const std::vector<uint8_t>& rom) {
  snes::Cartridge probe;
  if (!probe.load(rom.data(), rom.size())) return RomKind::Unknown;
  const size_t size = probe.romSize();
  if (size == kAllStarsSize) return RomKind::AllStars;
  if (size >= kVanillaSize && probe.title() == kHeaderTitle) {
    return (size == kVanillaSize && probe.crc32() == kVanillaCrc32) ? RomKind::Vanilla : RomKind::Hack;
  }
  return RomKind::Unknown;
}

bool Game::loadRom(const std::vector<uint8_t>& rom) {
  ready_ = false;
  kind_ = identify(rom);
  if (kind_ != RomKind::Vanilla && kind_ != RomKind::Hack) {
    message_ = "Not a Super Mario World ROM (expected \"Super Mario World (USA).sfc\" or a ROM hack of it).";
    kind_ = RomKind::Unknown;
    return false;
  }
  if (!console_.loadRom(rom.data(), rom.size())) {
    message_ = "The SNES core could not load this ROM.";
    return false;
  }

  message_ = (kind_ == RomKind::Vanilla) ? "Loaded Super Mario World (USA)." : "Loaded a Super Mario World ROM hack.";
  if (kind_ == RomKind::Vanilla) {
    // Patches verify the original bytes, so they can never touch another revision.
    const auto results = widescreenPatches().apply(console_.cartridge());
    for (const PatchResult& r : results)
      if (!r.applied) message_ += " Skipped patch '" + r.name + "': " + r.reason + ".";
    console_.reset();
  }

  applyWidescreen(console_, wide_);
  rewind_.clear();
  achievements_.resetProgress();
  refreshState();
  ready_ = true;
  return true;
}

bool Game::loadAllStars(const std::vector<uint8_t>& rom) {
  if (identify(rom) != RomKind::AllStars) {
    message_ = "Not the All-Stars + Super Mario World ROM.";
    return false;
  }
  allStars_ = rom;
  message_ = "Loaded All-Stars + World ROM (Luigi graphics source).";
  return true;
}

void Game::reset() {
  if (!ready_) return;
  console_.reset();
  rewind_.clear();
  refreshState();
}

void Game::setWidescreen(const WidescreenConfig& cfg) {
  wide_ = cfg;
  applyWidescreen(console_, wide_);
}

void Game::refreshState() {
  auto b = [&](uint32_t a) { return console_.readWram(a); };
  auto w = [&](uint32_t a) { return uint16_t(b(a) | (b(a + 1) << 8)); };
  state_.frame = console_.frameCount();
  state_.gameMode = b(ram::kGameMode);
  state_.inLevel = state_.gameMode == ram::kGameModeLevel;
  state_.player = b(ram::kCurrentPlayer) & 1;
  state_.powerup = b(ram::kPowerup);
  state_.lives = int(b(ram::kLives)) + 1;
  state_.coins = b(ram::kCoins);
  state_.x = w(ram::kPlayerX);
  state_.y = w(ram::kPlayerY);
  state_.score = (uint32_t(b(ram::kScore)) | (uint32_t(b(ram::kScore + 1)) << 8) |
                  (uint32_t(b(ram::kScore + 2)) << 16)) * 10;
  state_.itemBox = b(ram::kItemBox);
  state_.translevel = b(ram::kTranslevel);
  state_.dragonCoins = b(ram::kDragonCoins);
  state_.yoshi = b(ram::kYoshi) != 0;
  state_.starTimer = b(ram::kStarTimer);
}

void Game::applyCheats() {
  if (cheats_.infiniteLives) console_.writeWram(ram::kLives, 98);
  if (!state_.inLevel) return;
  if (cheats_.invincible) console_.writeWram(ram::kInvincibility, 0x7F);
  if (cheats_.forcePowerup >= 0 && cheats_.forcePowerup <= 3)
    console_.writeWram(ram::kPowerup, uint8_t(cheats_.forcePowerup));
}

void Game::runFrame() {
  if (!ready_) return;

  if (rewinding_) {
    std::vector<uint8_t> prev;
    if (rewind_.pop(prev) && console_.loadState(prev.data(), prev.size())) {
      console_.audio().clear();
      refreshState();
    }
    return;
  }

  const int frames = std::max(1, fastForward_);
  for (int i = 0; i < frames; i++) {
    console_.runFrame();
    refreshState();
    applyCheats();
    achievements_.evaluate(console_);
    rewind_.push(console_.saveState());
    if (i + 1 < frames) console_.audio().clear();  // only the last frame's audio is played
  }
}

bool Game::warpToLevel(int translevel) {
  if (!ready_) return false;
  const uint8_t mode = console_.readWram(ram::kGameMode);
  if (mode != ram::kGameModeOverworld && mode != ram::kGameModeLevel) {
    message_ = "Level select works on the map or inside a level (pick a save file first).";
    return false;
  }
  if (translevel < 1 || translevel > 0x5F) {
    message_ = "Level number out of range.";
    return false;
  }
  console_.writeWram(ram::kTranslevel, uint8_t(translevel));
  console_.writeWram(ram::kGameMode, config_.warpMode);
  message_ = "Warping to level " + hex2(translevel) + ".";
  return true;
}

void Game::playMusic(int track) {
  if (!ready_) return;
  const int port = std::clamp(config_.musicPort, 0, 3);
  // Clear the port for a moment so the driver also restarts a track that is already playing.
  console_.apuWritePort(port, 0);
  console_.runApuFrame();
  console_.apuWritePort(port, uint8_t(track));
}

void Game::stopMusic() {
  if (ready_) console_.apuWritePort(std::clamp(config_.musicPort, 0, 3), config_.musicFade);
}

void Game::runMusicFrame() {
  if (ready_) console_.runApuFrame();
}

bool Game::saveStateTo(std::vector<uint8_t>& out) {
  if (!ready_) return false;
  out = console_.saveState();
  return true;
}

bool Game::loadStateFrom(const std::vector<uint8_t>& in) {
  if (!ready_ || !console_.loadState(in.data(), in.size())) return false;
  rewind_.clear();
  refreshState();
  return true;
}

}  // namespace smw
