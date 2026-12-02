// smw_ram.h - Super Mario World work-RAM addresses used by the game layer.
//
// Offsets are WRAM offsets ($7E:xxxx -> 0xxxx). They come from the community
// SMW RAM map; re-check each one against the SMW disassembly before relying on
// it for anything beyond reading state (cheats and achievements poke/read them).
#pragma once
#include <cstdint>

namespace smw::ram {

constexpr uint32_t kFrameCounter = 0x0013;   // frame counter
constexpr uint32_t kPowerup = 0x0019;        // 0 small, 1 big, 2 cape, 3 fire
constexpr uint32_t kPlayerAnim = 0x0071;     // player animation state
constexpr uint32_t kPlayerX = 0x0094;        // 16-bit
constexpr uint32_t kPlayerY = 0x0096;        // 16-bit
constexpr uint32_t kGameMode = 0x0100;       // 0x14 = gameplay inside a level
constexpr uint32_t kCurrentPlayer = 0x0DB3;  // 0 Mario, 1 Luigi
constexpr uint32_t kLives = 0x0DBE;          // lives of current player, minus 1
constexpr uint32_t kCoins = 0x0DBF;          // coins of current player
constexpr uint32_t kItemBox = 0x0DC2;        // reserve item
constexpr uint32_t kScore = 0x0F34;          // 24-bit, value * 10
constexpr uint32_t kTranslevel = 0x13BF;     // current translevel number
constexpr uint32_t kDragonCoins = 0x1420;    // dragon coins collected in level
constexpr uint32_t kStarTimer = 0x1490;      // star power timer
constexpr uint32_t kEndLevelTimer = 0x1493;  // set once the goal is reached
constexpr uint32_t kInvincibility = 0x1497;  // post-hit invincibility timer
constexpr uint32_t kYoshi = 0x187A;          // non-zero while riding Yoshi

constexpr uint8_t kGameModeOverworld = 0x0E;
constexpr uint8_t kGameModeLevel = 0x14;

}  // namespace smw::ram
