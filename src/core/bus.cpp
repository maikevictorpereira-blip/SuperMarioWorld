#include "bus.h"

#include "apu.h"
#include "ppu.h"

namespace snes {

namespace {
// B-bus offsets per DMA transfer mode (DMAPx bits 0-2).
const u8 kDmaPattern[8][4] = {{0, 0, 0, 0}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1},
                              {0, 1, 2, 3}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1}};
const u8 kDmaLen[8] = {1, 2, 2, 4, 4, 4, 2, 4};
}  // namespace

Bus::Bus(Cartridge& cart, PPU& ppu, APU& apu) : cart_(cart), ppu_(ppu), apu_(apu) { reset(); }

void Bus::reset() {
  std::memset(wram_, 0x55, sizeof(wram_));
  wmadd_ = 0;
  hcycle_ = 0;
  line_ = 0;
  apuAcc_ = 0;
  frameReady_ = false;
  nmitimen_ = 0; wrio_ = 0xFF; wrmpya_ = 0xFF; mdr_ = 0; memsel_ = 0;
  wrdiv_ = 0xFFFF; htime_ = 0x1FF; vtime_ = 0x1FF; rddiv_ = 0; rdmpy_ = 0;
  mdmaen_ = 0; hdmaen_ = 0; fastRom_ = false;
  nmiFlag_ = nmiPending_ = timeup_ = vblank_ = false;
  joyShift_[0] = joyShift_[1] = 0;
  for (auto& j : joyAuto_) j = 0;
  strobe_ = 0;
  autoJoyLines_ = 0;
  for (auto& d : dma_) d = Dma();
}

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------

int Bus::accessCost(u32 addr) const {
  const u8 bank = addr >> 16;
  const u16 a = addr & 0xFFFF;
  if ((bank & 0x7F) < 0x40) {
    if (a < 0x2000) return 8;
    if (a < 0x4000) return 6;
    if (a < 0x4200) return 12;
    if (a < 0x6000) return 6;
    if (a < 0x8000) return 8;
    return (bank >= 0x80 && fastRom_) ? 6 : 8;
  }
  if (bank < 0x80) return 8;
  return fastRom_ ? 6 : 8;
}

void Bus::tick(int mc) {
  // APU runs at ~1.024 MHz, derived from the master clock.
  apuAcc_ += u64(mc) * 1024000;
  u64 n = apuAcc_ / kMasterClock;
  apuAcc_ %= kMasterClock;
  if (n) apu_.run(int(n));

  // H/V IRQ timing. Fires when the beam passes the programmed dot.
  const int mode = (nmitimen_ >> 4) & 3;
  auto irqCheck = [&](int lo, int hi) {
    if (!mode) return;
    const bool lineOk = (mode == 1) || (line_ == int(vtime_));
    const int hpos = (mode == 2) ? 14 : int(htime_) * 4 + 14;
    if (lineOk && lo < hpos && hi >= hpos) timeup_ = true;
  };

  const int total = hcycle_ + mc;
  if (total >= kCyclesPerLine) {
    irqCheck(hcycle_, kCyclesPerLine);
    hcycle_ = total - kCyclesPerLine;
    endLine();
    irqCheck(-1, hcycle_);
  } else {
    irqCheck(hcycle_, total);
    hcycle_ = total;
  }
}

void Bus::endLine() {
  if (line_ >= 1 && line_ <= kScreenH) ppu_.renderLine(line_);

  if (line_ == 0) hdmaInit();
  if (line_ <= kScreenH) hdmaRun();

  line_++;
  if (autoJoyLines_ > 0) autoJoyLines_--;

  if (line_ == kScreenH + 1) {  // vblank begins
    vblank_ = true;
    nmiFlag_ = true;
    if (nmitimen_ & 0x80) nmiPending_ = true;
    ppu_.vblankStart();
    if (nmitimen_ & 0x01) {
      joyAuto_[0] = joyState_[0];
      joyAuto_[1] = joyState_[1];
      joyAuto_[2] = joyAuto_[3] = 0;
      autoJoyLines_ = 3;
    }
  }
  if (line_ >= kLinesPerFrame) {
    line_ = 0;
    vblank_ = false;
    nmiFlag_ = false;
    frameReady_ = true;
    ppu_.frameStart();
  }
}

// ---------------------------------------------------------------------------
// Memory map
// ---------------------------------------------------------------------------

u8 Bus::read(u32 addr) {
  addr &= 0xFFFFFF;
  u8 v = readRaw(addr);
  mdr_ = v;
  tick(accessCost(addr));
  return v;
}

void Bus::write(u32 addr, u8 value) {
  addr &= 0xFFFFFF;
  mdr_ = value;
  writeRaw(addr, value);
  tick(accessCost(addr));
}

u8 Bus::readRaw(u32 addr) {
  const u8 bank = addr >> 16;
  const u16 a = addr & 0xFFFF;

  if (bank == 0x7E || bank == 0x7F) return wram_[((bank & 1) << 16) | a];

  if ((bank & 0x7F) < 0x40) {
    if (a < 0x2000) return wram_[a];
    if (a < 0x2100) return mdr_;
    if (a < 0x2140) {
      ppu_.setBeam(hcycle_ / 4, line_);
      return ppu_.read(u8(a - 0x2100));
    }
    if (a < 0x2180) return apu_.readPort(a & 3);
    if (a == 0x2180) { u8 v = wram_[wmadd_ & 0x1FFFF]; wmadd_ = (wmadd_ + 1) & 0x1FFFF; return v; }
    if (a < 0x4016) return mdr_;
    if (a < 0x4200) return readMmio(a);
    if (a < 0x4220 || (a >= 0x4300 && a < 0x4380)) return readMmio(a);
    if (a < 0x6000) return mdr_;
  }
  u8 v;
  if (cart_.read(bank, a, v)) return v;
  return mdr_;
}

void Bus::writeRaw(u32 addr, u8 v) {
  const u8 bank = addr >> 16;
  const u16 a = addr & 0xFFFF;

  if (bank == 0x7E || bank == 0x7F) { wram_[((bank & 1) << 16) | a] = v; return; }

  if ((bank & 0x7F) < 0x40) {
    if (a < 0x2000) { wram_[a] = v; return; }
    if (a < 0x2100) return;
    if (a < 0x2140) { ppu_.write(u8(a - 0x2100), v); return; }
    if (a < 0x2180) { apu_.writePort(a & 3, v); return; }
    if (a == 0x2180) { wram_[wmadd_ & 0x1FFFF] = v; wmadd_ = (wmadd_ + 1) & 0x1FFFF; return; }
    if (a == 0x2181) { wmadd_ = (wmadd_ & 0x1FF00) | v; return; }
    if (a == 0x2182) { wmadd_ = (wmadd_ & 0x100FF) | (u32(v) << 8); return; }
    if (a == 0x2183) { wmadd_ = (wmadd_ & 0x0FFFF) | (u32(v & 1) << 16); return; }
    if (a == 0x4016) {
      strobe_ = v & 1;
      if (strobe_) { joyShift_[0] = joyState_[0]; joyShift_[1] = joyState_[1]; }
      return;
    }
    if ((a >= 0x4200 && a < 0x4220) || (a >= 0x4300 && a < 0x4380)) { writeMmio(a, v); return; }
    if (a < 0x6000) return;
  }
  cart_.write(bank, a, v);
}

u8 Bus::readMmio(u16 a) {
  switch (a) {
    case 0x4016: {
      if (strobe_) joyShift_[0] = joyState_[0];
      u8 v = (joyShift_[0] >> 15) & 1;
      joyShift_[0] = u16((joyShift_[0] << 1) | 1);
      return v | (mdr_ & 0xFC);
    }
    case 0x4017: {
      if (strobe_) joyShift_[1] = joyState_[1];
      u8 v = (joyShift_[1] >> 15) & 1;
      joyShift_[1] = u16((joyShift_[1] << 1) | 1);
      return v | 0x1C | (mdr_ & 0xE0);
    }
    case 0x4210: { u8 v = (nmiFlag_ ? 0x80 : 0) | 0x02; nmiFlag_ = false; return v | (mdr_ & 0x70); }
    case 0x4211: { u8 v = timeup_ ? 0x80 : 0; timeup_ = false; return v | (mdr_ & 0x7F); }
    case 0x4212: {
      u8 v = 0;
      if (vblank_) v |= 0x80;
      if (hcycle_ >= 1096 || hcycle_ < 4) v |= 0x40;
      if (autoJoyLines_ > 0) v |= 0x01;
      return v | (mdr_ & 0x3E);
    }
    case 0x4213: return wrio_;
    case 0x4214: return rddiv_ & 0xFF;
    case 0x4215: return rddiv_ >> 8;
    case 0x4216: return rdmpy_ & 0xFF;
    case 0x4217: return rdmpy_ >> 8;
    default: break;
  }
  if (a >= 0x4218 && a <= 0x421F) {
    u16 j = joyAuto_[(a - 0x4218) >> 1];
    return (a & 1) ? (j >> 8) : (j & 0xFF);
  }
  if (a >= 0x4300 && a < 0x4380) {
    Dma& c = dma_[(a >> 4) & 7];
    switch (a & 0x0F) {
      case 0x0: return c.dmap;
      case 0x1: return c.bbad;
      case 0x2: return c.a1t & 0xFF;
      case 0x3: return c.a1t >> 8;
      case 0x4: return c.a1b;
      case 0x5: return c.das & 0xFF;
      case 0x6: return c.das >> 8;
      case 0x7: return c.dasb;
      case 0x8: return c.a2a & 0xFF;
      case 0x9: return c.a2a >> 8;
      case 0xA: return c.nltr;
      default: return c.unused;
    }
  }
  return mdr_;
}

void Bus::writeMmio(u16 a, u8 v) {
  if (a >= 0x4300 && a < 0x4380) {
    Dma& c = dma_[(a >> 4) & 7];
    switch (a & 0x0F) {
      case 0x0: c.dmap = v; break;
      case 0x1: c.bbad = v; break;
      case 0x2: c.a1t = (c.a1t & 0xFF00) | v; break;
      case 0x3: c.a1t = (c.a1t & 0x00FF) | (u16(v) << 8); break;
      case 0x4: c.a1b = v; break;
      case 0x5: c.das = (c.das & 0xFF00) | v; break;
      case 0x6: c.das = (c.das & 0x00FF) | (u16(v) << 8); break;
      case 0x7: c.dasb = v; break;
      case 0x8: c.a2a = (c.a2a & 0xFF00) | v; break;
      case 0x9: c.a2a = (c.a2a & 0x00FF) | (u16(v) << 8); break;
      case 0xA: c.nltr = v; break;
      default: c.unused = v; break;
    }
    return;
  }
  switch (a) {
    case 0x4200: {
      u8 old = nmitimen_;
      nmitimen_ = v;
      if (!(old & 0x80) && (v & 0x80) && nmiFlag_) nmiPending_ = true;
      if (((v >> 4) & 3) == 0) timeup_ = false;
      break;
    }
    case 0x4201: wrio_ = v; break;
    case 0x4202: wrmpya_ = v; break;
    case 0x4203: rdmpy_ = u16(wrmpya_ * v); break;
    case 0x4204: wrdiv_ = (wrdiv_ & 0xFF00) | v; break;
    case 0x4205: wrdiv_ = (wrdiv_ & 0x00FF) | (u16(v) << 8); break;
    case 0x4206:
      if (v == 0) { rddiv_ = 0xFFFF; rdmpy_ = wrdiv_; }
      else { rddiv_ = wrdiv_ / v; rdmpy_ = wrdiv_ % v; }
      break;
    case 0x4207: htime_ = (htime_ & 0x100) | v; break;
    case 0x4208: htime_ = (htime_ & 0x0FF) | (u16(v & 1) << 8); break;
    case 0x4209: vtime_ = (vtime_ & 0x100) | v; break;
    case 0x420A: vtime_ = (vtime_ & 0x0FF) | (u16(v & 1) << 8); break;
    case 0x420B: {
      mdmaen_ = v;
      int cycles = 0;
      for (int ch = 0; ch < 8; ch++)
        if (v & (1 << ch)) runGdma(ch, cycles);
      if (v) tick(cycles + 8);
      mdmaen_ = 0;
      break;
    }
    case 0x420C: hdmaen_ = v; break;
    case 0x420D: memsel_ = v; fastRom_ = v & 1; break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
// DMA / HDMA
// ---------------------------------------------------------------------------

void Bus::runGdma(int ch, int& cycles) {
  Dma& c = dma_[ch];
  const int mode = c.dmap & 7;
  const bool toA = c.dmap & 0x80;
  const int step = (c.dmap & 0x08) ? 0 : ((c.dmap & 0x10) ? -1 : 1);
  u32 count = c.das ? c.das : 0x10000;
  cycles += 8 + int(count) * 8;
  int i = 0;
  while (count--) {
    const u32 b = 0x2100 + u8(c.bbad + kDmaPattern[mode][i % kDmaLen[mode]]);
    const u32 a = (u32(c.a1b) << 16) | c.a1t;
    i++;
    if (toA) writeRaw(a, readRaw(b));
    else writeRaw(b, readRaw(a));
    c.a1t = u16(c.a1t + step);
  }
  c.das = 0;
}

void Bus::hdmaTransfer(Dma& c) {
  const int mode = c.dmap & 7;
  const bool indirect = c.dmap & 0x40;
  for (int i = 0; i < kDmaLen[mode]; i++) {
    u32 src;
    if (indirect) { src = (u32(c.dasb) << 16) | c.das; c.das++; }
    else { src = (u32(c.a1b) << 16) | c.a2a; c.a2a++; }
    writeRaw(0x2100 + u8(c.bbad + kDmaPattern[mode][i]), readRaw(src));
  }
}

void Bus::hdmaInit() {
  for (int ch = 0; ch < 8; ch++) {
    Dma& c = dma_[ch];
    c.hdmaDone = 0;
    c.hdmaDo = 0;
    if (!(hdmaen_ & (1 << ch))) continue;
    c.a2a = c.a1t;
    c.nltr = readRaw((u32(c.a1b) << 16) | c.a2a++);
    if (c.nltr == 0) { c.hdmaDone = 1; continue; }
    if (c.dmap & 0x40) {
      u8 lo = readRaw((u32(c.a1b) << 16) | c.a2a++);
      u8 hi = readRaw((u32(c.a1b) << 16) | c.a2a++);
      c.das = u16(lo | (hi << 8));
    }
    c.hdmaDo = 1;
  }
}

void Bus::hdmaRun() {
  for (int ch = 0; ch < 8; ch++) {
    Dma& c = dma_[ch];
    if (!(hdmaen_ & (1 << ch)) || c.hdmaDone) continue;
    if (c.hdmaDo) hdmaTransfer(c);
    c.nltr = u8((c.nltr & 0x80) | ((c.nltr - 1) & 0x7F));
    c.hdmaDo = (c.nltr & 0x80) ? 1 : 0;
    if ((c.nltr & 0x7F) == 0) {
      c.nltr = readRaw((u32(c.a1b) << 16) | c.a2a++);
      if (c.nltr == 0) { c.hdmaDone = 1; continue; }
      if (c.dmap & 0x40) {
        u8 lo = readRaw((u32(c.a1b) << 16) | c.a2a++);
        u8 hi = readRaw((u32(c.a1b) << 16) | c.a2a++);
        c.das = u16(lo | (hi << 8));
      }
      c.hdmaDo = 1;
    }
  }
}

void Bus::serialize(Serializer& s) {
  s.bytes(wram_, sizeof(wram_));
  s.io(wmadd_); s.io(hcycle_); s.io(line_); s.io(apuAcc_); s.io(frameReady_);
  s.io(nmitimen_); s.io(wrio_); s.io(wrmpya_); s.io(mdr_); s.io(memsel_);
  s.io(wrdiv_); s.io(htime_); s.io(vtime_); s.io(rddiv_); s.io(rdmpy_);
  s.io(mdmaen_); s.io(hdmaen_); s.io(fastRom_);
  s.io(nmiFlag_); s.io(nmiPending_); s.io(timeup_); s.io(vblank_);
  s.io(joyState_); s.io(joyShift_); s.io(joyAuto_); s.io(strobe_); s.io(autoJoyLines_);
  for (auto& d : dma_) s.io(d);
}

}  // namespace snes
