#include "game/achievements.h"

#include "game/smw_ram.h"

namespace smw {

namespace {

uint32_t readValue(const snes::Snes& c, uint32_t off, int bytes) {
  uint32_t v = 0;
  for (int i = 0; i < bytes && i < 3; i++) v |= uint32_t(c.readWram(off + i)) << (8 * i);
  return v;
}

bool holds(const Condition& c, uint32_t now) {
  switch (c.cmp) {
    case Cmp::Eq: return now == c.value;
    case Cmp::Ne: return now != c.value;
    case Cmp::Lt: return now < c.value;
    case Cmp::Le: return now <= c.value;
    case Cmp::Gt: return now > c.value;
    case Cmp::Ge: return now >= c.value;
    case Cmp::Increased: return c.hasPrev && now > c.prev;
  }
  return false;
}

Condition cond(uint32_t off, Cmp cmp, uint32_t value, int bytes = 1) {
  Condition c;
  c.wramOffset = off;
  c.cmp = cmp;
  c.value = value;
  c.bytes = bytes;
  return c;
}

Achievement make(const char* id, const char* title, const char* desc, int points, std::vector<Condition> all) {
  Achievement a;
  a.id = id;
  a.title = title;
  a.description = desc;
  a.points = points;
  a.all = std::move(all);
  return a;
}

}  // namespace

void AchievementSet::evaluate(const snes::Snes& console) {
  for (Achievement& a : items_) {
    bool all = true;
    for (Condition& c : a.all) {
      const uint32_t now = readValue(console, c.wramOffset, c.bytes);
      if (!holds(c, now)) all = false;
      c.prev = now;
      c.hasPrev = true;
    }
    if (all && !a.unlocked && !a.all.empty()) {
      a.unlocked = true;
      if (onUnlock_) onUnlock_(a);
    }
  }
}

size_t AchievementSet::unlockedCount() const {
  size_t n = 0;
  for (const Achievement& a : items_) n += a.unlocked ? 1 : 0;
  return n;
}

int AchievementSet::totalPoints() const {
  int n = 0;
  for (const Achievement& a : items_) n += a.points;
  return n;
}

int AchievementSet::earnedPoints() const {
  int n = 0;
  for (const Achievement& a : items_) n += a.unlocked ? a.points : 0;
  return n;
}

std::vector<uint8_t> AchievementSet::exportProgress() const {
  std::vector<uint8_t> bits((items_.size() + 7) / 8, 0);
  for (size_t i = 0; i < items_.size(); i++)
    if (items_[i].unlocked) bits[i / 8] |= uint8_t(1 << (i % 8));
  return bits;
}

void AchievementSet::importProgress(const std::vector<uint8_t>& bits) {
  for (size_t i = 0; i < items_.size(); i++)
    items_[i].unlocked = (i / 8 < bits.size()) && (bits[i / 8] & (1 << (i % 8)));
}

void AchievementSet::resetProgress() {
  for (Achievement& a : items_) a.unlocked = false;
}

AchievementSet vanillaAchievements() {
  using namespace ram;
  const Condition inLevel = cond(kGameMode, Cmp::Eq, kGameModeLevel);
  AchievementSet set;
  set.add(make("first_level", "First Steps", "Start playing a level.", 5, {inLevel}));
  set.add(make("power_up", "Power Up!", "Collect a power-up.", 5, {inLevel, cond(kPowerup, Cmp::Increased, 0)}));
  set.add(make("reserve", "Spare Part", "Have an item waiting in the item box.", 5, {inLevel, cond(kItemBox, Cmp::Ne, 0)}));
  set.add(make("cape", "Take Flight", "Get the Cape Feather.", 10, {inLevel, cond(kPowerup, Cmp::Eq, 2)}));
  set.add(make("fire", "Fire in the Hole", "Get the Fire Flower.", 10, {inLevel, cond(kPowerup, Cmp::Eq, 3)}));
  set.add(make("yoshi", "Yoshi's Ride", "Hop on Yoshi.", 10, {inLevel, cond(kYoshi, Cmp::Ne, 0)}));
  set.add(make("star", "Invincible", "Grab a Starman.", 10, {inLevel, cond(kStarTimer, Cmp::Gt, 0)}));
  set.add(make("treasure", "Treasure Seeker", "Collect three Dragon Coins in a level.", 10,
               {inLevel, cond(kDragonCoins, Cmp::Ge, 3)}));
  set.add(make("dragon_coins", "Dragon Hunter", "Collect all five Dragon Coins in a level.", 25,
               {inLevel, cond(kDragonCoins, Cmp::Ge, 5)}));
  set.add(make("pocket_full", "Pocket Full", "Hold 50 coins.", 10, {inLevel, cond(kCoins, Cmp::Ge, 50)}));
  set.add(make("luigi_time", "Luigi Time", "Play a level as Luigi.", 10, {inLevel, cond(kCurrentPlayer, Cmp::Eq, 1)}));
  set.add(make("high_score", "High Scorer", "Reach a score of 100,000.", 20, {inLevel, cond(kScore, Cmp::Ge, 10000, 3)}));
  set.add(make("goal", "Goal!", "Reach the end of a level.", 15, {inLevel, cond(kEndLevelTimer, Cmp::Ne, 0)}));
  return set;
}

}  // namespace smw
