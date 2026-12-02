// bus.h - 24-bit address bus, memory map, DMA/HDMA, timers, joypads and the
// master-clock scheduler that drives the PPU and APU.
#pragma once
#include "cartridge.h"
#include "common.h"

namespace snes {

class PPU;
class APU;

class Bus {
 public:
  Bus(Cartridge& cart, PPU& ppu, APU& apu);

  void reset();

  // CPU-visible accesses. Each one advances the master clock by the region's
  // access cost (6 fast / 8 slow / 12 xslow master cycles).
  u8 read(u32 addr);
  void write(u32 addr, u8 value);
  void idle(int cpuCycles = 1) { tick(cpuCycles * 6); }

  // Interrupt lines, polled by the CPU between instructions.
  bool pollNmi() { bool r = nmiPending_; nmiPending_ = false; return r; }
  bool irqLine() const { return timeup_; }

  bool takeFrameReady() { bool r = frameReady_; frameReady_ = false; return r; }
  void setJoypad(int port, u16 state) { if (port >= 0 && port < 2) joyState_[port] = state; }

  u8* wram() { return wram_; }
  static constexpr size_t kWramSize = 0x20000;

  void serialize(Serializer& s);

 private:
  struct Dma {
    u8 dmap = 0xFF, bbad = 0xFF, a1b = 0xFF, dasb = 0xFF, nltr = 0xFF, unused = 0xFF;
    u16 a1t = 0xFFFF, das = 0xFFFF, a2a = 0xFFFF;
    u8 hdmaDo = 0, hdmaDone = 0;
  };

  void tick(int masterCycles);
  void endLine();
  int accessCost(u32 addr) const;
  u8 readRaw(u32 addr);
  void writeRaw(u32 addr, u8 value);
  u8 readMmio(u16 a);
  void writeMmio(u16 a, u8 v);

  void runGdma(int ch, int& cycles);
  void hdmaInit();
  void hdmaRun();
  void hdmaTransfer(Dma& c);

  Cartridge& cart_;
  PPU& ppu_;
  APU& apu_;

  u8 wram_[kWramSize];
  u32 wmadd_ = 0;

  // scheduler
  int hcycle_ = 0;
  int line_ = 0;
  u64 apuAcc_ = 0;
  bool frameReady_ = false;

  // $42xx
  u8 nmitimen_ = 0, wrio_ = 0xFF, wrmpya_ = 0xFF, mdr_ = 0, memsel_ = 0;
  u16 wrdiv_ = 0xFFFF, htime_ = 0x1FF, vtime_ = 0x1FF, rddiv_ = 0, rdmpy_ = 0;
  u8 mdmaen_ = 0, hdmaen_ = 0;
  bool fastRom_ = false;
  bool nmiFlag_ = false, nmiPending_ = false, timeup_ = false, vblank_ = false;

  // joypads
  u16 joyState_[2] = {0, 0};
  u16 joyShift_[2] = {0, 0};
  u16 joyAuto_[4] = {0, 0, 0, 0};
  u8 strobe_ = 0;
  int autoJoyLines_ = 0;

  Dma dma_[8];
};

}  // namespace snes
