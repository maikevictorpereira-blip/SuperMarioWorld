#include "snes.h"

namespace snes {

namespace {
constexpr u32 kStateMagic = 0x43534E53;  // "SNSC"
constexpr u32 kStateVersion = 1;
}  // namespace

Snes::Snes() : bus_(cart_, ppu_, apu_), cpu_(bus_) {}

bool Snes::loadRom(const u8* data, size_t size) {
  loaded_ = cart_.load(data, size);
  if (loaded_) reset();
  return loaded_;
}

void Snes::reset() {
  ppu_.reset();
  apu_.reset();
  bus_.reset();
  cpu_.reset();
  frames_ = 0;
}

void Snes::runFrame() {
  if (!loaded_) return;
  // Safety bound: a frame is ~357k master cycles; every CPU step costs >= 6.
  for (int guard = 0; guard < 400000; guard++) {
    cpu_.step();
    if (bus_.takeFrameReady()) { frames_++; return; }
  }
}

void Snes::serialize(Serializer& s) {
  u32 magic = kStateMagic, version = kStateVersion;
  s.io(magic);
  s.io(version);
  cpu_.serialize(s);
  bus_.serialize(s);
  ppu_.serialize(s);
  apu_.serialize(s);
  cart_.serialize(s);
  s.io(frames_);
}

std::vector<u8> Snes::saveState() {
  Serializer s;
  serialize(s);
  return s.data();
}

bool Snes::loadState(const u8* data, size_t size) {
  if (!loaded_ || size < 8) return false;
  u32 magic, version;
  std::memcpy(&magic, data, 4);
  std::memcpy(&version, data + 4, 4);
  if (magic != kStateMagic || version != kStateVersion) return false;
  Serializer s(data, size);
  serialize(s);
  return !s.failed();
}

}  // namespace snes
