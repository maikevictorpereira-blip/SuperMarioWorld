// common.h - shared types, constants and the save-state serializer.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace snes {

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using s8 = int8_t;
using s16 = int16_t;
using s32 = int32_t;
using s64 = int64_t;

constexpr int kMasterClock = 21477272;   // NTSC master clock (Hz)
constexpr int kCyclesPerLine = 1364;     // master cycles per scanline
constexpr int kLinesPerFrame = 262;      // NTSC
constexpr int kScreenW = 256;
constexpr int kScreenH = 224;
constexpr int kAudioRate = 32000;        // DSP output rate (Hz)
constexpr int kMaxExtra = 160;           // max extra pixels per side in widescreen
constexpr int kMaxWidth = kScreenW + 2 * kMaxExtra;

// SNES joypad bit layout used by Snes::setJoypad (matches the $4218 shift order).
enum Button : u16 {
  BTN_R = 1 << 4, BTN_L = 1 << 5, BTN_X = 1 << 6, BTN_A = 1 << 7,
  BTN_RIGHT = 1 << 8, BTN_LEFT = 1 << 9, BTN_DOWN = 1 << 10, BTN_UP = 1 << 11,
  BTN_START = 1 << 12, BTN_SELECT = 1 << 13, BTN_Y = 1 << 14, BTN_B = 1 << 15,
};

// Writes or reads a flat binary stream. Every component calls the same
// serialize() in both directions, so save and load can never drift apart.
class Serializer {
 public:
  Serializer() : writing_(true) {}
  Serializer(const u8* data, size_t size) : writing_(false), data_(data, data + size) {}

  bool writing() const { return writing_; }
  bool failed() const { return failed_; }
  const std::vector<u8>& data() const { return data_; }

  void bytes(void* p, size_t n) {
    if (writing_) {
      const u8* b = static_cast<const u8*>(p);
      data_.insert(data_.end(), b, b + n);
    } else {
      if (pos_ + n > data_.size()) { failed_ = true; return; }
      std::memcpy(p, data_.data() + pos_, n);
      pos_ += n;
    }
  }
  template <class T> void io(T& v) { bytes(&v, sizeof(T)); }
  template <class T, size_t N> void io(T (&a)[N]) { bytes(a, sizeof(a)); }

 private:
  bool writing_;
  bool failed_ = false;
  size_t pos_ = 0;
  std::vector<u8> data_;
};

}  // namespace snes
