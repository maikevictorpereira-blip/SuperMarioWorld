#include "ppu.h"

namespace snes {

namespace {

struct Ord { u8 layer, pri; };  // layer: 0-3 = BG1-4, 4 = OBJ

const Ord kOrd0[] = {{4, 3}, {0, 1}, {1, 1}, {4, 2}, {0, 0}, {1, 0}, {4, 1}, {2, 1}, {3, 1}, {4, 0}, {2, 0}, {3, 0}};
const Ord kOrd1[] = {{4, 3}, {0, 1}, {1, 1}, {4, 2}, {0, 0}, {1, 0}, {4, 1}, {2, 1}, {4, 0}, {2, 0}};
const Ord kOrd1P[] = {{2, 1}, {4, 3}, {0, 1}, {1, 1}, {4, 2}, {0, 0}, {1, 0}, {4, 1}, {4, 0}, {2, 0}};
const Ord kOrd2[] = {{4, 3}, {0, 1}, {4, 2}, {1, 1}, {4, 1}, {0, 0}, {4, 0}, {1, 0}};
const Ord kOrd6[] = {{4, 3}, {0, 1}, {4, 2}, {4, 1}, {0, 0}, {4, 0}};
const Ord kOrd7[] = {{4, 3}, {4, 2}, {4, 1}, {0, 0}, {4, 0}};

// Bits per pixel for BG1..BG4 in each mode (0 = layer unused).
const int kBpp[8][4] = {{2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0},
                        {8, 2, 0, 0}, {4, 2, 0, 0}, {4, 0, 0, 0}, {0, 0, 0, 0}};

// Sprite sizes {small w,h, large w,h} for OBSEL bits 5-7.
const int kObjSize[8][4] = {{8, 8, 16, 16}, {8, 8, 32, 32}, {8, 8, 64, 64}, {16, 16, 32, 32},
                            {16, 16, 64, 64}, {32, 32, 64, 64}, {16, 32, 32, 64}, {16, 32, 32, 32}};

inline int sext13(int v) { return (v << 19) >> 19; }
inline int clip13(int n) { return (n & 0x2000) ? (n | ~1023) : (n & 1023); }

}  // namespace

PPU::PPU() { reset(); }

void PPU::reset() {
  r_ = Regs();
  std::memset(vram_, 0, sizeof(vram_));
  std::memset(oam_, 0, sizeof(oam_));
  std::memset(cgram_, 0, sizeof(cgram_));
  std::memset(fb_, 0, sizeof(fb_));
  beamH_ = beamV_ = 0;
}

// ---------------------------------------------------------------------------
// Register access
// ---------------------------------------------------------------------------

u16 PPU::vramAddr() const {
  u16 a = r_.vmadd;
  switch ((r_.vmain >> 2) & 3) {
    case 1: a = (a & 0xFF00) | ((a & 0x00E0) >> 5) | ((a & 0x001F) << 3); break;
    case 2: a = (a & 0xFE00) | ((a & 0x01C0) >> 6) | ((a & 0x003F) << 3); break;
    case 3: a = (a & 0xFC00) | ((a & 0x0380) >> 7) | ((a & 0x007F) << 3); break;
    default: break;
  }
  return a & 0x7FFF;
}

int PPU::vramStep() const {
  switch (r_.vmain & 3) { case 0: return 1; case 1: return 32; default: return 128; }
}

void PPU::oamWrite(u8 v) {
  u16 a = r_.oamAddr & 0x3FF;
  if (a >= 512) {
    oam_[512 + (a & 31)] = v;
  } else if (a & 1) {
    oam_[a - 1] = r_.oamLatch;
    oam_[a] = v;
  } else {
    r_.oamLatch = v;
  }
  r_.oamAddr = (r_.oamAddr + 1) & 0x3FF;
}

void PPU::write(u8 reg, u8 v) {
  switch (reg) {
    case 0x00: r_.inidisp = v; break;
    case 0x01: r_.obsel = v; break;
    case 0x02: r_.oamReload = (r_.oamReload & 0x100) | v; r_.oamAddr = r_.oamReload << 1; break;
    case 0x03:
      r_.oamReload = (r_.oamReload & 0x0FF) | (u16(v & 1) << 8);
      r_.oamPriRot = v & 0x80;
      r_.oamAddr = r_.oamReload << 1;
      break;
    case 0x04: oamWrite(v); break;
    case 0x05: r_.bgmode = v; break;
    case 0x06: r_.mosaic = v; break;
    case 0x07: case 0x08: case 0x09: case 0x0A: r_.bg[reg - 0x07].sc = v; break;
    case 0x0B: r_.bg12nba = v; break;
    case 0x0C: r_.bg34nba = v; break;
    case 0x0D: case 0x0F: case 0x11: case 0x13: {
      Bg& b = r_.bg[(reg - 0x0D) >> 1];
      if (reg == 0x0D) { r_.m7hofs = u16(((v << 8) | r_.m7Latch) & 0x1FFF); r_.m7Latch = v; }
      b.hofs = u16((v << 8) | (r_.bgLatch & 0xF8) | ((b.hofs >> 8) & 7));
      r_.bgLatch = v;
      break;
    }
    case 0x0E: case 0x10: case 0x12: case 0x14: {
      Bg& b = r_.bg[(reg - 0x0D) >> 1];
      if (reg == 0x0E) { r_.m7vofs = u16(((v << 8) | r_.m7Latch) & 0x1FFF); r_.m7Latch = v; }
      b.vofs = u16((v << 8) | r_.bgLatch);
      r_.bgLatch = v;
      break;
    }
    case 0x15: r_.vmain = v; break;
    case 0x16: r_.vmadd = (r_.vmadd & 0xFF00) | v; r_.vramLatch = vram_[vramAddr()]; break;
    case 0x17: r_.vmadd = (r_.vmadd & 0x00FF) | (u16(v) << 8); r_.vramLatch = vram_[vramAddr()]; break;
    case 0x18: {
      u16& w = vram_[vramAddr()];
      w = (w & 0xFF00) | v;
      if (!(r_.vmain & 0x80)) r_.vmadd += vramStep();
      break;
    }
    case 0x19: {
      u16& w = vram_[vramAddr()];
      w = (w & 0x00FF) | (u16(v) << 8);
      if (r_.vmain & 0x80) r_.vmadd += vramStep();
      break;
    }
    case 0x1A: r_.m7sel = v; break;
    case 0x1B: r_.m7a = u16((v << 8) | r_.m7Latch); r_.m7Latch = v; break;
    case 0x1C: r_.m7b = u16((v << 8) | r_.m7Latch); r_.m7Latch = v; break;
    case 0x1D: r_.m7c = u16((v << 8) | r_.m7Latch); r_.m7Latch = v; break;
    case 0x1E: r_.m7d = u16((v << 8) | r_.m7Latch); r_.m7Latch = v; break;
    case 0x1F: r_.m7x = u16(((v << 8) | r_.m7Latch) & 0x1FFF); r_.m7Latch = v; break;
    case 0x20: r_.m7y = u16(((v << 8) | r_.m7Latch) & 0x1FFF); r_.m7Latch = v; break;
    case 0x21: r_.cgadd = v; r_.cgFlip = 0; break;
    case 0x22:
      if (!r_.cgFlip) r_.cgLatch = v;
      else cgram_[r_.cgadd++] = u16(((v & 0x7F) << 8) | r_.cgLatch);
      r_.cgFlip ^= 1;
      break;
    case 0x23: r_.w12sel = v; break;
    case 0x24: r_.w34sel = v; break;
    case 0x25: r_.wobjsel = v; break;
    case 0x26: case 0x27: case 0x28: case 0x29: r_.wx[reg - 0x26] = v; break;
    case 0x2A: r_.wbglog = v; break;
    case 0x2B: r_.wobjlog = v; break;
    case 0x2C: r_.tm = v; break;
    case 0x2D: r_.ts = v; break;
    case 0x2E: r_.tmw = v; break;
    case 0x2F: r_.tsw = v; break;
    case 0x30: r_.cgwsel = v; break;
    case 0x31: r_.cgadsub = v; break;
    case 0x32:
      if (v & 0x20) r_.fr = v & 31;
      if (v & 0x40) r_.fg = v & 31;
      if (v & 0x80) r_.fb = v & 31;
      break;
    case 0x33: r_.setini = v; break;
    default: break;
  }
}

u8 PPU::read(u8 reg) {
  switch (reg) {
    case 0x34: case 0x35: case 0x36: {
      s32 p = s32(s16(r_.m7a)) * s32(s8(r_.m7b >> 8));
      return r_.open = u8((p >> ((reg - 0x34) * 8)) & 0xFF);
    }
    case 0x37: r_.ophct = u16(beamH_); r_.opvct = u16(beamV_); return r_.open;
    case 0x38: {
      u16 a = r_.oamAddr & 0x3FF;
      u8 v = (a >= 512) ? oam_[512 + (a & 31)] : oam_[a];
      r_.oamAddr = (r_.oamAddr + 1) & 0x3FF;
      return r_.open = v;
    }
    case 0x39: {
      u8 v = r_.vramLatch & 0xFF;
      if (!(r_.vmain & 0x80)) { r_.vramLatch = vram_[vramAddr()]; r_.vmadd += vramStep(); }
      return r_.open = v;
    }
    case 0x3A: {
      u8 v = r_.vramLatch >> 8;
      if (r_.vmain & 0x80) { r_.vramLatch = vram_[vramAddr()]; r_.vmadd += vramStep(); }
      return r_.open = v;
    }
    case 0x3B: {
      u8 v;
      if (!r_.cgFlip) v = cgram_[r_.cgadd] & 0xFF;
      else v = u8((cgram_[r_.cgadd++] >> 8) & 0x7F);
      r_.cgFlip ^= 1;
      return r_.open = v;
    }
    case 0x3C: { u8 v = r_.hFlip ? ((r_.ophct >> 8) & 1) : (r_.ophct & 0xFF); r_.hFlip ^= 1; return r_.open = v; }
    case 0x3D: { u8 v = r_.vFlip ? ((r_.opvct >> 8) & 1) : (r_.opvct & 0xFF); r_.vFlip ^= 1; return r_.open = v; }
    case 0x3E: return r_.open = 0x01;
    case 0x3F: r_.hFlip = r_.vFlip = 0; return r_.open = 0x03;
    default: return r_.open;
  }
}

void PPU::vblankStart() {
  if (!(r_.inidisp & 0x80)) r_.oamAddr = r_.oamReload << 1;
}

void PPU::frameStart() {}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

void PPU::renderBG(int n, int bpp, int y, Layer& L) {
  const Bg& b = r_.bg[n];
  const bool big = (r_.bgmode >> (4 + n)) & 1;
  const int ts = big ? 16 : 8;
  const int wTiles = (b.sc & 1) ? 64 : 32;
  const int hTiles = (b.sc & 2) ? 64 : 32;
  const int wMask = wTiles * ts - 1, hMask = hTiles * ts - 1;
  const u16 mapBase = u16((b.sc & 0xFC) << 8);
  const u16 chrBase = u16(((n < 2 ? (r_.bg12nba >> (n * 4)) : (r_.bg34nba >> ((n - 2) * 4))) & 0xF) << 12);
  const int wpt = bpp * 4;  // words per 8x8 tile
  const int mosaicSize = (r_.mosaic >> 4) + 1;
  const bool mosaic = (r_.mosaic & (1 << n)) && mosaicSize > 1;
  const int mode = r_.bgmode & 7;
  const int palBase = (mode == 0) ? n * 32 : 0;

  const int yy = mosaic ? y - ((y - 1) % mosaicSize) : y;
  const int my = (yy + b.vofs) & hMask;

  const int E = extra_, W = kScreenW + 2 * E;
  const bool hud = (n == 2) && mode == 1 && hudEnabled_ && y <= hudMaxY_;
  for (int ox = 0; ox < W; ox++) {
    int x = ox - E;
    if (hud) {
      if (ox < hudLeftEnd_) x = ox;
      else if (ox >= E + hudLeftEnd_ && ox < E + hudRightStart_) x = ox - E;
      else if (ox >= W - (256 - hudRightStart_)) x = ox - 2 * E;
      else { L.flag[ox] = 0; continue; }
    }
    const int xx = mosaic ? x - (((x % mosaicSize) + mosaicSize) % mosaicSize) : x;
    const int mx = (xx + b.hofs) & wMask;
    const int tx = mx / ts, ty = my / ts;
    const int scr = ((tx >> 5) & 1) + ((ty >> 5) & 1) * ((b.sc & 1) ? 2 : 1);
    const u16 entry = vram_[(mapBase + scr * 0x400 + ((ty & 31) << 5) + (tx & 31)) & 0x7FFF];
    int ch = entry & 0x3FF;
    const int pal = (entry >> 10) & 7;
    int ix = mx % ts, iy = my % ts;
    if (entry & 0x4000) ix = ts - 1 - ix;
    if (entry & 0x8000) iy = ts - 1 - iy;
    if (big) ch += (ix >> 3) + ((iy >> 3) << 4);
    ix &= 7; iy &= 7;

    const u16 addr = u16((chrBase + (ch & 0x3FF) * wpt + iy) & 0x7FFF);
    const int bit = 7 - ix;
    const u16 p01 = vram_[addr];
    int c = ((p01 >> bit) & 1) | (((p01 >> (8 + bit)) & 1) << 1);
    if (bpp >= 4) {
      const u16 p23 = vram_[(addr + 8) & 0x7FFF];
      c |= (((p23 >> bit) & 1) << 2) | (((p23 >> (8 + bit)) & 1) << 3);
    }
    if (bpp == 8) {
      const u16 p45 = vram_[(addr + 16) & 0x7FFF], p67 = vram_[(addr + 24) & 0x7FFF];
      c |= (((p45 >> bit) & 1) << 4) | (((p45 >> (8 + bit)) & 1) << 5) |
           (((p67 >> bit) & 1) << 6) | (((p67 >> (8 + bit)) & 1) << 7);
    }
    if (!c) { L.flag[ox] = 0; continue; }
    int idx;
    if (bpp == 2) idx = palBase + pal * 4 + c;
    else if (bpp == 4) idx = pal * 16 + c;
    else idx = c;
    L.col[ox] = cgram_[idx & 0xFF];
    L.pri[ox] = (entry >> 13) & 1;
    L.flag[ox] = 1;
  }
}

void PPU::renderMode7(int y, Layer& L) {
  const int a = s16(r_.m7a), b = s16(r_.m7b), c = s16(r_.m7c), d = s16(r_.m7d);
  const int cx = sext13(r_.m7x), cy = sext13(r_.m7y);
  const int ho = sext13(r_.m7hofs), vo = sext13(r_.m7vofs);
  const bool flipX = r_.m7sel & 1, flipY = r_.m7sel & 2;
  const int yy = flipY ? 255 - y : y;

  const int orgX = ((a * clip13(ho - cx)) & ~63) + ((b * clip13(vo - cy)) & ~63) + ((b * yy) & ~63) + (cx << 8);
  const int orgY = ((c * clip13(ho - cx)) & ~63) + ((d * clip13(vo - cy)) & ~63) + ((d * yy) & ~63) + (cy << 8);

  const int E = extra_, W = kScreenW + 2 * E;
  for (int ox = 0; ox < W; ox++) {
    const int x = ox - E;
    const int xx = flipX ? 255 - x : x;
    int px = (orgX + a * xx) >> 8;
    int py = (orgY + c * xx) >> 8;
    const bool outside = ((px | py) & ~1023) != 0;
    int tile;
    if (!(r_.m7sel & 0x80)) {
      px &= 1023; py &= 1023;
      tile = vram_[((py >> 3) * 128 + (px >> 3)) & 0x7FFF] & 0xFF;
    } else if (outside) {
      if (!(r_.m7sel & 0x40)) { L.flag[ox] = 0; continue; }
      tile = 0;
    } else {
      tile = vram_[((py >> 3) * 128 + (px >> 3)) & 0x7FFF] & 0xFF;
    }
    const int c8 = vram_[(tile * 64 + (py & 7) * 8 + (px & 7)) & 0x7FFF] >> 8;
    if (!c8) { L.flag[ox] = 0; continue; }
    L.col[ox] = cgram_[c8];
    L.pri[ox] = 0;
    L.flag[ox] = 1;
  }
}

void PPU::renderObj(int y, Layer& L) {
  const int* sz = kObjSize[(r_.obsel >> 5) & 7];
  const u16 nameBase = u16((r_.obsel & 7) << 13);
  const u16 nameGap = u16((((r_.obsel >> 3) & 3) + 1) << 12);

  int list[32];
  int count = 0;
  for (int i = 0; i < 128 && count < 32; i++) {
    const int hi = (oam_[512 + (i >> 2)] >> ((i & 3) * 2)) & 3;
    const int large = hi >> 1;
    const int h = sz[large * 2 + 1];
    const int row = (y - (oam_[i * 4 + 1] + 1)) & 0xFF;
    if (row < h) list[count++] = i;
  }

  for (int k = count - 1; k >= 0; k--) {
    const int i = list[k];
    const u8* o = &oam_[i * 4];
    const int hi = (oam_[512 + (i >> 2)] >> ((i & 3) * 2)) & 3;
    int x0 = o[0] | ((hi & 1) << 8);
    if (x0 >= 256) x0 -= 512;
    const int w = sz[(hi >> 1) * 2], h = sz[(hi >> 1) * 2 + 1];
    const int row = (y - (o[1] + 1)) & 0xFF;
    const u8 tile = o[2], attr = o[3];
    const bool hf = attr & 0x40, vf = attr & 0x80;
    const int pal = (attr >> 1) & 7, pri = (attr >> 4) & 3;
    const int fy = vf ? h - 1 - row : row;

    for (int px = 0; px < w; px++) {
      const int sx = x0 + px;
      if (sx < -extra_ || sx > 255 + extra_) continue;
      const int fx = hf ? w - 1 - px : px;
      const int t = ((((tile >> 4) + (fy >> 3)) & 0xF) << 4) | ((tile + (fx >> 3)) & 0xF);
      const u16 addr = u16((nameBase + ((attr & 1) ? nameGap : 0) + t * 16 + (fy & 7)) & 0x7FFF);
      const int bit = 7 - (fx & 7);
      const u16 p01 = vram_[addr], p23 = vram_[(addr + 8) & 0x7FFF];
      const int c = ((p01 >> bit) & 1) | (((p01 >> (8 + bit)) & 1) << 1) |
                    (((p23 >> bit) & 1) << 2) | (((p23 >> (8 + bit)) & 1) << 3);
      if (!c) continue;
      L.col[sx + extra_] = cgram_[128 + pal * 16 + c];
      L.pri[sx + extra_] = u8(pri);
      L.flag[sx + extra_] = (pal >= 4) ? 2 : 1;
    }
  }
}

bool PPU::windowHit(int layer, int x) const {
  int sel, logic;
  switch (layer) {
    case 0: sel = r_.w12sel & 0xF; logic = r_.wbglog & 3; break;
    case 1: sel = r_.w12sel >> 4; logic = (r_.wbglog >> 2) & 3; break;
    case 2: sel = r_.w34sel & 0xF; logic = (r_.wbglog >> 4) & 3; break;
    case 3: sel = r_.w34sel >> 4; logic = (r_.wbglog >> 6) & 3; break;
    case 4: sel = r_.wobjsel & 0xF; logic = r_.wobjlog & 3; break;
    default: sel = r_.wobjsel >> 4; logic = (r_.wobjlog >> 2) & 3; break;
  }
  const bool e1 = sel & 2, e2 = sel & 8;
  if (!e1 && !e2) return false;
  const bool r1 = ((x >= r_.wx[0] && x <= r_.wx[1]) != bool(sel & 1));
  const bool r2 = ((x >= r_.wx[2] && x <= r_.wx[3]) != bool(sel & 4));
  if (e1 && !e2) return r1;
  if (e2 && !e1) return r2;
  switch (logic) {
    case 0: return r1 || r2;
    case 1: return r1 && r2;
    case 2: return r1 != r2;
    default: return r1 == r2;
  }
}

void PPU::renderLine(int y) {
  if (y < 1 || y > kScreenH) return;
  const int W = kScreenW + 2 * extra_;
  u32* out = fb_ + (y - 1) * W;
  if (r_.inidisp & 0x80) {
    for (int x = 0; x < W; x++) out[x] = 0xFF000000;
    return;
  }

  const int mode = r_.bgmode & 7;
  const int enabled = (r_.tm | r_.ts) & 0x1F;
  Layer bg[4], obj;
  for (auto& l : bg) std::memset(l.flag, 0, sizeof(l.flag));
  std::memset(obj.flag, 0, sizeof(obj.flag));

  if (mode == 7) {
    if (enabled & 1) renderMode7(y, bg[0]);
  } else {
    for (int n = 0; n < 4; n++)
      if (kBpp[mode][n] && (enabled & (1 << n))) renderBG(n, kBpp[mode][n], y, bg[n]);
  }
  if (enabled & 0x10) renderObj(y, obj);

  const Ord* ord;
  int ordN;
  switch (mode) {
    case 0: ord = kOrd0; ordN = int(sizeof(kOrd0) / sizeof(Ord)); break;
    case 1:
      if (r_.bgmode & 8) { ord = kOrd1P; ordN = int(sizeof(kOrd1P) / sizeof(Ord)); }
      else { ord = kOrd1; ordN = int(sizeof(kOrd1) / sizeof(Ord)); }
      break;
    case 6: ord = kOrd6; ordN = int(sizeof(kOrd6) / sizeof(Ord)); break;
    case 7: ord = kOrd7; ordN = int(sizeof(kOrd7) / sizeof(Ord)); break;
    default: ord = kOrd2; ordN = int(sizeof(kOrd2) / sizeof(Ord)); break;
  }
  Layer* layers[5] = {&bg[0], &bg[1], &bg[2], &bg[3], &obj};

  auto pick = [&](int enable, int winMask, int ox, int x) -> Pick {
    for (int i = 0; i < ordN; i++) {
      const Ord e = ord[i];
      if (!(enable & (1 << e.layer))) continue;
      const Layer& l = *layers[e.layer];
      if (!l.flag[ox] || l.pri[ox] != e.pri) continue;
      if ((winMask & (1 << e.layer)) && windowHit(e.layer, x)) continue;
      return {l.col[ox], e.layer, l.flag[ox] == 2, true};
    }
    return {cgram_[0], 5, false, false};
  };

  const int bright = r_.inidisp & 0x0F;
  const u16 fixed = u16(r_.fr | (r_.fg << 5) | (r_.fb << 10));

  for (int ox = 0; ox < W; ox++) {
    const int x = ox - extra_;
    Pick m = pick(r_.tm & 0x1F, r_.tmw, ox, x);
    u16 color = m.col;

    const bool inside = windowHit(5, x);
    auto cond = [&](int code) {
      switch (code) { case 0: return false; case 1: return !inside; case 2: return inside; default: return true; }
    };
    if (cond((r_.cgwsel >> 6) & 3)) color = 0;
    const bool prevent = cond((r_.cgwsel >> 4) & 3);
    const int mathBit = (m.layer == 5) ? 0x20 : (1 << m.layer);

    if (!prevent && (r_.cgadsub & mathBit) && (m.layer != 4 || m.objMath)) {
      u16 sc = fixed;
      bool subIsBackdrop = true;
      if (r_.cgwsel & 2) {
        Pick s = pick(r_.ts & 0x1F, r_.tsw, ox, x);
        if (s.found) { sc = s.col; subIsBackdrop = false; }
      }
      const bool half = (r_.cgadsub & 0x40) && !((r_.cgwsel & 2) && subIsBackdrop);
      int res[3];
      for (int k = 0; k < 3; k++) {
        const int mc = (color >> (k * 5)) & 31, sv = (sc >> (k * 5)) & 31;
        int v = (r_.cgadsub & 0x80) ? mc - sv : mc + sv;
        if (half) v >>= 1;
        res[k] = v < 0 ? 0 : (v > 31 ? 31 : v);
      }
      color = u16(res[0] | (res[1] << 5) | (res[2] << 10));
    }

    int r = color & 31, g = (color >> 5) & 31, b = (color >> 10) & 31;
    r = ((r << 3) | (r >> 2)) * bright / 15;
    g = ((g << 3) | (g >> 2)) * bright / 15;
    b = ((b << 3) | (b >> 2)) * bright / 15;
    out[ox] = 0xFF000000u | (u32(r) << 16) | (u32(g) << 8) | u32(b);
  }
}

void PPU::serialize(Serializer& s) {
  s.io(r_);
  s.io(vram_);
  s.io(oam_);
  s.io(cgram_);
}

}  // namespace snes
