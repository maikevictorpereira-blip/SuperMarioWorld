// snes.h - top-level SNES system: owns every component, runs frames, exposes
// video/audio/input, WRAM/SRAM access and save states.
#pragma once
#include "apu.h"
#include "bus.h"
#include "cartridge.h"
#include "common.h"
#include "cpu.h"
#include "ppu.h"

namespace snes {

constexpr int kApuCyclesPerFrame = 17039;  // 1.024 MHz / 60.0988 Hz

class Snes {
 public:
  Snes();

  bool loadRom(const u8* data, size_t size);
  bool romLoaded() const { return loaded_; }
  void reset();

  // Runs until the next frame is complete (one NTSC frame, ~60.0988 Hz).
  void runFrame();
  u64 frameCount() const { return frames_; }

  // ---- video ----
  const u32* framebuffer() const { return ppu_.framebuffer(); }  // XRGB8888
  int width() const { return ppu_.outputWidth(); }
  int height() const { return kScreenH; }
  void setWidescreen(int extraPerSide) { ppu_.setWidescreen(extraPerSide); }
  void setHudAnchor(bool on, int leftEnd, int rightStart, int maxY) { ppu_.setHudAnchor(on, leftEnd, rightStart, maxY); }

  // ---- audio ----
  std::vector<s16>& audio() { return apu_.audio(); }  // interleaved stereo, 32 kHz

  // ---- sound chip only (music player): the CPU is not run, so the game stays frozen ----
  void apuWritePort(int port, u8 value) { apu_.writePort(port, value); }
  u8 apuInputPort(int port) const { return apu_.inputPort(port); }
  void runApuFrame() { apu_.run(kApuCyclesPerFrame); }  // ~1 NTSC frame of SPC700 time

  // ---- input ----
  void setJoypad(int port, u16 buttons) { bus_.setJoypad(port, buttons); }

  // ---- memory ----
  u8* wram() { return bus_.wram(); }
  u8 readWram(u32 off) const { return const_cast<Bus&>(bus_).wram()[off & 0x1FFFF]; }
  void writeWram(u32 off, u8 v) { bus_.wram()[off & 0x1FFFF] = v; }
  u8* sram() { return cart_.sram(); }
  size_t sramSize() const { return cart_.sramSize(); }
  Cartridge& cartridge() { return cart_; }

  // ---- save states ----
  std::vector<u8> saveState();
  bool loadState(const u8* data, size_t size);

 private:
  void serialize(Serializer& s);

  Cartridge cart_;
  PPU ppu_;
  APU apu_;
  Bus bus_;
  CPU cpu_;
  bool loaded_ = false;
  u64 frames_ = 0;
};

}  // namespace snes
