// achievements.h - memory-watch achievement engine (in the spirit of
// RetroAchievements): an achievement unlocks when all of its conditions on
// work RAM hold in the same frame.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "core/snes.h"

namespace smw {

enum class Cmp { Eq, Ne, Lt, Le, Gt, Ge, Increased };

struct Condition {
  uint32_t wramOffset = 0;
  int bytes = 1;  // 1..3, little endian
  Cmp cmp = Cmp::Eq;
  uint32_t value = 0;

  // runtime
  uint32_t prev = 0;
  bool hasPrev = false;
};

struct Achievement {
  std::string id;
  std::string title;
  std::string description;
  int points = 5;
  std::vector<Condition> all;
  bool unlocked = false;
};

class AchievementSet {
 public:
  using Callback = std::function<void(const Achievement&)>;

  void add(Achievement a) { items_.push_back(std::move(a)); }
  void setCallback(Callback cb) { onUnlock_ = std::move(cb); }

  // Call once per emulated frame.
  void evaluate(const snes::Snes& console);

  const std::vector<Achievement>& all() const { return items_; }
  size_t unlockedCount() const;
  int totalPoints() const;
  int earnedPoints() const;

  // Progress as a bitset (bit i = i-th achievement unlocked).
  std::vector<uint8_t> exportProgress() const;
  void importProgress(const std::vector<uint8_t>& bits);
  void resetProgress();

 private:
  std::vector<Achievement> items_;
  Callback onUnlock_;
};

// The built-in set for the vanilla game.
AchievementSet vanillaAchievements();

}  // namespace smw
