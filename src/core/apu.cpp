#include "apu.h"

namespace snes {

namespace {

// SPC700 boot ROM (mapped at $FFC0-$FFFF while CONTROL bit 7 is set).
const u8 kIpl[64] = {
    0xCD, 0xEF, 0xBD, 0xE8, 0x00, 0xC6, 0x1D, 0xD0, 0xFC, 0x8F, 0xAA, 0xF4, 0x8F, 0xBB, 0xF5, 0x78,
    0xCC, 0xF4, 0xD0, 0xFB, 0x2F, 0x19, 0xEB, 0xF4, 0xD0, 0xFC, 0x7E, 0xF4, 0xD0, 0x0B, 0xE4, 0xF5,
    0xCB, 0xF4, 0xD7, 0x00, 0xFC, 0xD0, 0xF3, 0xAB, 0x01, 0x10, 0xEF, 0x7E, 0xF4, 0x10, 0xEB, 0xBA,
    0xF6, 0xDA, 0x00, 0xBA, 0xF4, 0xC4, 0xF4, 0xDD, 0x5D, 0xD0, 0xDB, 0x1F, 0x00, 0x00, 0xC0, 0xFF};

// Approximate SPC700 cycle counts per opcode (branch penalty added separately).
const u8 kCycles[256] = {
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 4, 6, 8,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 6, 5, 2, 2, 4, 6,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 4, 7, 4,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 6, 5, 2, 2, 3, 8,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 4, 6, 6,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 4, 5, 2, 2, 4, 3,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 4, 5, 5,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 3, 6,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 2, 4, 5,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 12, 5,
    3, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 2, 4, 4,  2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 3, 4,
    3, 8, 4, 5, 4, 5, 4, 7, 2, 5, 6, 4, 5, 2, 4, 9,  2, 8, 4, 5, 5, 6, 6, 7, 4, 5, 5, 5, 2, 2, 6, 3,
    2, 8, 4, 5, 3, 4, 3, 6, 2, 4, 5, 3, 4, 3, 4, 3,  2, 8, 4, 5, 4, 5, 5, 6, 3, 4, 5, 4, 2, 2, 4, 3};

const int kRates[32] = {0,   2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80,
                        64,  48,   40,   32,   24,   20,  16,  12,  10,  8,   6,   5,   4,   3,   2,  1};

enum { F_C = 0x01, F_Z = 0x02, F_I = 0x04, F_H = 0x08, F_B = 0x10, F_P = 0x20, F_V = 0x40, F_N = 0x80 };
enum { ATTACK = 0, DECAY = 1, SUSTAIN = 2, RELEASE = 3 };

inline s16 clamp16(int v) { return v < -32768 ? s16(-32768) : (v > 32767 ? s16(32767) : s16(v)); }

}  // namespace

APU::APU() { reset(); }

void APU::reset() {
  std::memset(ram_, 0, sizeof(ram_));
  std::memset(dsp_, 0, sizeof(dsp_));
  std::memset(voices_, 0, sizeof(voices_));
  std::memset(firL_, 0, sizeof(firL_));
  std::memset(firR_, 0, sizeof(firR_));
  for (int i = 0; i < 4; i++) inPorts_[i] = outPorts_[i] = 0;
  for (int i = 0; i < 3; i++) { timerTarget_[i] = timerStage_[i] = timerCounter_[i] = 0; timerCycles_[i] = 0; }
  a_ = x_ = y_ = 0;
  sp_ = 0xEF;
  setPsw(0);
  iplEnabled_ = true;
  control_ = 0x80;
  dspAddr_ = 0;
  ioF8_ = ioF9_ = 0;
  budget_ = dspCycles_ = 0;
  kon_ = 0;
  counter_ = 0;
  noise_ = 0x4000;
  firPos_ = echoPos_ = 0;
  dsp_[0x6C] = 0xE0;  // muted + echo write disabled at power-on
  pc_ = 0xFFC0;
  audio_.clear();
}

// ---------------------------------------------------------------------------
// SPC700 bus
// ---------------------------------------------------------------------------

u8 APU::rd(u16 a) {
  if (a >= 0xF0 && a <= 0xFF) {
    switch (a) {
      case 0xF2: return dspAddr_;
      case 0xF3: return dsp_[dspAddr_ & 0x7F];
      case 0xF4: case 0xF5: case 0xF6: case 0xF7: return inPorts_[a - 0xF4];
      case 0xF8: return ioF8_;
      case 0xF9: return ioF9_;
      case 0xFD: case 0xFE: case 0xFF: {
        u8 v = timerCounter_[a - 0xFD];
        timerCounter_[a - 0xFD] = 0;
        return v;
      }
      default: return 0;
    }
  }
  if (a >= 0xFFC0 && iplEnabled_) return kIpl[a - 0xFFC0];
  return ram_[a];
}

void APU::wr(u16 a, u8 v) {
  if (a >= 0xF0 && a <= 0xFF) {
    switch (a) {
      case 0xF1: {
        const u8 old = control_;
        control_ = v;
        iplEnabled_ = v & 0x80;
        for (int t = 0; t < 3; t++)
          if ((v & (1 << t)) && !(old & (1 << t))) { timerStage_[t] = 0; timerCounter_[t] = 0; }
        if (v & 0x10) inPorts_[0] = inPorts_[1] = 0;
        if (v & 0x20) inPorts_[2] = inPorts_[3] = 0;
        break;
      }
      case 0xF2: dspAddr_ = v; break;
      case 0xF3: if (dspAddr_ < 128) dspWrite(dspAddr_, v); break;
      case 0xF4: case 0xF5: case 0xF6: case 0xF7: outPorts_[a - 0xF4] = v; break;
      case 0xF8: ioF8_ = v; break;
      case 0xF9: ioF9_ = v; break;
      case 0xFA: case 0xFB: case 0xFC: timerTarget_[a - 0xFA] = v; break;
      default: break;
    }
    return;
  }
  ram_[a] = v;
}

u16 APU::fetch16() {
  u16 lo = fetch();
  u16 hi = fetch();
  return u16(lo | (hi << 8));
}

u16 APU::rdDp16(u8 o) {
  u16 lo = rd(dpa(o));
  u16 hi = rd(dpa(u8(o + 1)));
  return u16(lo | (hi << 8));
}

void APU::setNZ(u8 v) { psw_ = u8((psw_ & ~(F_N | F_Z)) | (v & 0x80) | (v == 0 ? F_Z : 0)); }

u8 APU::alu(int kind, u8 a, u8 b) {
  int r;
  switch (kind) {
    case 0: r = a | b; setNZ(u8(r)); return u8(r);
    case 1: r = a & b; setNZ(u8(r)); return u8(r);
    case 2: r = a ^ b; setNZ(u8(r)); return u8(r);
    case 3: r = a - b; setF(F_C, a >= b); setNZ(u8(r)); return a;
    case 4: {
      const int c = psw_ & F_C;
      r = a + b + c;
      setF(F_H, ((a & 15) + (b & 15) + c) > 15);
      setF(F_V, (~(a ^ b) & (a ^ r) & 0x80) != 0);
      setF(F_C, r > 0xFF);
      setNZ(u8(r));
      return u8(r);
    }
    default: {
      const int borrow = (psw_ & F_C) ? 0 : 1;
      r = a - b - borrow;
      setF(F_H, ((a & 15) - (b & 15) - borrow) >= 0);
      setF(F_V, ((a ^ b) & (a ^ r) & 0x80) != 0);
      setF(F_C, r >= 0);
      setNZ(u8(r));
      return u8(r);
    }
  }
}

void APU::aluOp(u8 op) {
  const int kind = op >> 5, lo = op & 15;
  const bool odd = (op >> 4) & 1;
  u8 src = 0, dst = a_;
  u16 da = 0;
  bool toMem = false;
  switch (lo) {
    case 4: da = odd ? dpa(u8(fetch() + x_)) : dpa(fetch()); src = rd(da); break;
    case 5: { u16 ab = fetch16(); if (odd) ab = u16(ab + x_); src = rd(ab); break; }
    case 6:
      if (!odd) src = rd(dpa(x_));
      else { u16 ab = u16(fetch16() + y_); src = rd(ab); }
      break;
    case 7:
      if (!odd) { u8 o = u8(fetch() + x_); src = rd(rdDp16(o)); }
      else { u8 o = fetch(); src = rd(u16(rdDp16(o) + y_)); }
      break;
    case 8:
      if (!odd) { src = fetch(); }
      else { src = fetch(); da = dpa(fetch()); dst = rd(da); toMem = true; }
      break;
    default:  // 9
      if (!odd) { u8 s = fetch(); u8 d = fetch(); src = rd(dpa(s)); da = dpa(d); dst = rd(da); toMem = true; }
      else { src = rd(dpa(y_)); da = dpa(x_); dst = rd(da); toMem = true; }
      break;
  }
  const u8 r = alu(kind, dst, src);
  if (kind != 3) {
    if (toMem) wr(da, r);
    else a_ = r;
  }
}

u8 APU::shiftOp(int kind, u8 v) {
  const u8 c = psw_ & F_C;
  switch (kind) {
    case 0: setF(F_C, v & 0x80); v = u8(v << 1); break;
    case 1: setF(F_C, v & 1); v >>= 1; break;
    case 2: setF(F_C, v & 0x80); v = u8((v << 1) | c); break;
    default: setF(F_C, v & 1); v = u8((v >> 1) | (c << 7)); break;
  }
  setNZ(v);
  return v;
}

void APU::branch(bool cond, int& cyc) {
  s8 o = s8(fetch());
  if (cond) { pc_ = u16(pc_ + o); cyc += 2; }
}

// ---------------------------------------------------------------------------
// SPC700 instruction execution
// ---------------------------------------------------------------------------

int APU::step() {
  const u8 op = fetch();
  int cyc = kCycles[op];

  if (op < 0xC0 && (op & 15) >= 4 && (op & 15) <= 9) { aluOp(op); return cyc; }

  auto mem16 = [&](u16 a) { u16 lo = rd(a); u16 hi = rd(u16(a + 1)); return u16(lo | (hi << 8)); };
  auto bitOperand = [&](u16& addr, int& bit) { u16 v = fetch16(); addr = v & 0x1FFF; bit = v >> 13; };

  switch (op) {
    case 0x00: break;
    case 0xEF: case 0xFF: pc_--; break;  // SLEEP/STOP: spin

    // ---- loads ----
    case 0xE8: a_ = fetch(); setNZ(a_); break;
    case 0xE4: a_ = rd(dpa(fetch())); setNZ(a_); break;
    case 0xF4: a_ = rd(dpa(u8(fetch() + x_))); setNZ(a_); break;
    case 0xE5: a_ = rd(fetch16()); setNZ(a_); break;
    case 0xF5: a_ = rd(u16(fetch16() + x_)); setNZ(a_); break;
    case 0xF6: a_ = rd(u16(fetch16() + y_)); setNZ(a_); break;
    case 0xE6: a_ = rd(dpa(x_)); setNZ(a_); break;
    case 0xE7: a_ = rd(rdDp16(u8(fetch() + x_))); setNZ(a_); break;
    case 0xF7: a_ = rd(u16(rdDp16(fetch()) + y_)); setNZ(a_); break;
    case 0xBF: a_ = rd(dpa(x_)); x_++; setNZ(a_); break;
    case 0xCD: x_ = fetch(); setNZ(x_); break;
    case 0xF8: x_ = rd(dpa(fetch())); setNZ(x_); break;
    case 0xF9: x_ = rd(dpa(u8(fetch() + y_))); setNZ(x_); break;
    case 0xE9: x_ = rd(fetch16()); setNZ(x_); break;
    case 0x8D: y_ = fetch(); setNZ(y_); break;
    case 0xEB: y_ = rd(dpa(fetch())); setNZ(y_); break;
    case 0xFB: y_ = rd(dpa(u8(fetch() + x_))); setNZ(y_); break;
    case 0xEC: y_ = rd(fetch16()); setNZ(y_); break;

    // ---- stores ----
    case 0xC4: wr(dpa(fetch()), a_); break;
    case 0xD4: wr(dpa(u8(fetch() + x_)), a_); break;
    case 0xC5: wr(fetch16(), a_); break;
    case 0xD5: wr(u16(fetch16() + x_), a_); break;
    case 0xD6: wr(u16(fetch16() + y_), a_); break;
    case 0xC6: wr(dpa(x_), a_); break;
    case 0xC7: wr(rdDp16(u8(fetch() + x_)), a_); break;
    case 0xD7: wr(u16(rdDp16(fetch()) + y_), a_); break;
    case 0xAF: wr(dpa(x_), a_); x_++; break;
    case 0xD8: wr(dpa(fetch()), x_); break;
    case 0xD9: wr(dpa(u8(fetch() + y_)), x_); break;
    case 0xC9: wr(fetch16(), x_); break;
    case 0xCB: wr(dpa(fetch()), y_); break;
    case 0xDB: wr(dpa(u8(fetch() + x_)), y_); break;
    case 0xCC: wr(fetch16(), y_); break;
    case 0x8F: { u8 imm = fetch(); wr(dpa(fetch()), imm); break; }
    case 0xFA: { u8 s = fetch(); u8 d = fetch(); wr(dpa(d), rd(dpa(s))); break; }

    // ---- register transfers ----
    case 0x7D: a_ = x_; setNZ(a_); break;
    case 0xDD: a_ = y_; setNZ(a_); break;
    case 0x5D: x_ = a_; setNZ(x_); break;
    case 0xFD: y_ = a_; setNZ(y_); break;
    case 0x9D: x_ = sp_; setNZ(x_); break;
    case 0xBD: sp_ = x_; break;

    // ---- stack ----
    case 0x2D: push(a_); break;
    case 0x4D: push(x_); break;
    case 0x6D: push(y_); break;
    case 0x0D: push(psw_); break;
    case 0xAE: a_ = pop(); break;
    case 0xCE: x_ = pop(); break;
    case 0xEE: y_ = pop(); break;
    case 0x8E: setPsw(pop()); break;

    // ---- inc / dec ----
    case 0xBC: a_++; setNZ(a_); break;
    case 0x3D: x_++; setNZ(x_); break;
    case 0xFC: y_++; setNZ(y_); break;
    case 0x9C: a_--; setNZ(a_); break;
    case 0x1D: x_--; setNZ(x_); break;
    case 0xDC: y_--; setNZ(y_); break;
    case 0xAB: { u16 a = dpa(fetch()); u8 v = u8(rd(a) + 1); wr(a, v); setNZ(v); break; }
    case 0xBB: { u16 a = dpa(u8(fetch() + x_)); u8 v = u8(rd(a) + 1); wr(a, v); setNZ(v); break; }
    case 0xAC: { u16 a = fetch16(); u8 v = u8(rd(a) + 1); wr(a, v); setNZ(v); break; }
    case 0x8B: { u16 a = dpa(fetch()); u8 v = u8(rd(a) - 1); wr(a, v); setNZ(v); break; }
    case 0x9B: { u16 a = dpa(u8(fetch() + x_)); u8 v = u8(rd(a) - 1); wr(a, v); setNZ(v); break; }
    case 0x8C: { u16 a = fetch16(); u8 v = u8(rd(a) - 1); wr(a, v); setNZ(v); break; }

    // ---- shifts / rotates ----
    case 0x1C: a_ = shiftOp(0, a_); break;
    case 0x5C: a_ = shiftOp(1, a_); break;
    case 0x3C: a_ = shiftOp(2, a_); break;
    case 0x7C: a_ = shiftOp(3, a_); break;
    case 0x0B: case 0x4B: case 0x2B: case 0x6B: { u16 a = dpa(fetch()); wr(a, shiftOp(((op >> 5) == 0) ? 0 : ((op >> 5) == 2 ? 1 : ((op >> 5) == 1 ? 2 : 3)), rd(a))); break; }
    case 0x1B: case 0x5B: case 0x3B: case 0x7B: { u16 a = dpa(u8(fetch() + x_)); wr(a, shiftOp(((op >> 5) == 0) ? 0 : ((op >> 5) == 2 ? 1 : ((op >> 5) == 1 ? 2 : 3)), rd(a))); break; }
    case 0x0C: case 0x4C: case 0x2C: case 0x6C: { u16 a = fetch16(); wr(a, shiftOp(((op >> 5) == 0) ? 0 : ((op >> 5) == 2 ? 1 : ((op >> 5) == 1 ? 2 : 3)), rd(a))); break; }

    // ---- compare X / Y ----
    case 0xC8: { u8 v = fetch(); setF(F_C, x_ >= v); setNZ(u8(x_ - v)); break; }
    case 0x3E: { u8 v = rd(dpa(fetch())); setF(F_C, x_ >= v); setNZ(u8(x_ - v)); break; }
    case 0x1E: { u8 v = rd(fetch16()); setF(F_C, x_ >= v); setNZ(u8(x_ - v)); break; }
    case 0xAD: { u8 v = fetch(); setF(F_C, y_ >= v); setNZ(u8(y_ - v)); break; }
    case 0x7E: { u8 v = rd(dpa(fetch())); setF(F_C, y_ >= v); setNZ(u8(y_ - v)); break; }
    case 0x5E: { u8 v = rd(fetch16()); setF(F_C, y_ >= v); setNZ(u8(y_ - v)); break; }

    // ---- 16-bit ----
    case 0xBA: { u16 v = rdDp16(fetch()); a_ = u8(v); y_ = u8(v >> 8); setF(F_N, v & 0x8000); setF(F_Z, v == 0); break; }
    case 0xDA: { u8 o = fetch(); wr(dpa(o), a_); wr(dpa(u8(o + 1)), y_); break; }
    case 0x3A: case 0x1A: {
      u8 o = fetch();
      u16 v = u16(rdDp16(o) + (op == 0x3A ? 1 : -1));
      wr(dpa(o), u8(v)); wr(dpa(u8(o + 1)), u8(v >> 8));
      setF(F_N, v & 0x8000); setF(F_Z, v == 0);
      break;
    }
    case 0x7A: case 0x9A: {
      u16 m = rdDp16(fetch());
      u8 lo, hi;
      if (op == 0x7A) { setF(F_C, false); lo = alu(4, a_, u8(m)); hi = alu(4, y_, u8(m >> 8)); }
      else { setF(F_C, true); lo = alu(5, a_, u8(m)); hi = alu(5, y_, u8(m >> 8)); }
      a_ = lo; y_ = hi;
      u16 v = u16(lo | (hi << 8));
      setF(F_N, v & 0x8000); setF(F_Z, v == 0);
      break;
    }
    case 0x5A: {
      u16 m = rdDp16(fetch());
      u16 ya = u16(a_ | (y_ << 8));
      s32 r = s32(ya) - s32(m);
      setF(F_C, ya >= m); setF(F_N, r & 0x8000); setF(F_Z, (r & 0xFFFF) == 0);
      break;
    }
    case 0xCF: { u16 v = u16(y_ * a_); a_ = u8(v); y_ = u8(v >> 8); setNZ(y_); break; }
    case 0x9E: {
      u16 ya = u16(a_ | (y_ << 8));
      setF(F_V, y_ >= x_);
      setF(F_H, (y_ & 15) >= (x_ & 15));
      if (y_ < (x_ << 1)) { a_ = u8(ya / x_); y_ = u8(ya % x_); }
      else {
        int t = ya - (x_ << 9);
        a_ = u8(255 - t / (256 - x_));
        y_ = u8(x_ + t % (256 - x_));
      }
      setNZ(a_);
      break;
    }
    case 0xDF: {
      if ((psw_ & F_C) || a_ > 0x99) { a_ = u8(a_ + 0x60); setF(F_C, true); }
      if ((psw_ & F_H) || (a_ & 15) > 9) a_ = u8(a_ + 6);
      setNZ(a_);
      break;
    }
    case 0xBE: {
      if (!(psw_ & F_C) || a_ > 0x99) { a_ = u8(a_ - 0x60); setF(F_C, false); }
      if (!(psw_ & F_H) || (a_ & 15) > 9) a_ = u8(a_ - 6);
      setNZ(a_);
      break;
    }
    case 0x9F: a_ = u8((a_ << 4) | (a_ >> 4)); setNZ(a_); break;

    // ---- flags ----
    case 0x60: setF(F_C, false); break;
    case 0x80: setF(F_C, true); break;
    case 0xED: setF(F_C, !(psw_ & F_C)); break;
    case 0xE0: setF(F_V, false); setF(F_H, false); break;
    case 0x20: setPsw(u8(psw_ & ~F_P)); break;
    case 0x40: setPsw(u8(psw_ | F_P)); break;
    case 0xA0: setF(F_I, true); break;
    case 0xC0: setF(F_I, false); break;

    // ---- branches ----
    case 0x10: branch(!(psw_ & F_N), cyc); break;
    case 0x30: branch(psw_ & F_N, cyc); break;
    case 0x50: branch(!(psw_ & F_V), cyc); break;
    case 0x70: branch(psw_ & F_V, cyc); break;
    case 0x90: branch(!(psw_ & F_C), cyc); break;
    case 0xB0: branch(psw_ & F_C, cyc); break;
    case 0xD0: branch(!(psw_ & F_Z), cyc); break;
    case 0xF0: branch(psw_ & F_Z, cyc); break;
    case 0x2F: branch(true, cyc); break;
    case 0x2E: { u8 v = rd(dpa(fetch())); branch(a_ != v, cyc); break; }
    case 0xDE: { u8 v = rd(dpa(u8(fetch() + x_))); branch(a_ != v, cyc); break; }
    case 0x6E: { u16 a = dpa(fetch()); u8 v = u8(rd(a) - 1); wr(a, v); branch(v != 0, cyc); break; }
    case 0xFE: { y_--; branch(y_ != 0, cyc); break; }

    // ---- jumps / calls ----
    case 0x5F: pc_ = fetch16(); break;
    case 0x1F: pc_ = mem16(u16(fetch16() + x_)); break;
    case 0x3F: { u16 t = fetch16(); push(u8(pc_ >> 8)); push(u8(pc_)); pc_ = t; break; }
    case 0x4F: { u8 t = fetch(); push(u8(pc_ >> 8)); push(u8(pc_)); pc_ = u16(0xFF00 | t); break; }
    case 0x6F: { u16 lo = pop(); u16 hi = pop(); pc_ = u16(lo | (hi << 8)); break; }
    case 0x7F: { setPsw(pop()); u16 lo = pop(); u16 hi = pop(); pc_ = u16(lo | (hi << 8)); break; }
    case 0x0F: {
      push(u8(pc_ >> 8)); push(u8(pc_)); push(psw_);
      setF(F_B, true); setF(F_I, false);
      pc_ = mem16(0xFFDE);
      break;
    }

    // ---- bit operations ----
    case 0x0A: { u16 a; int b; bitOperand(a, b); if ((rd(a) >> b) & 1) setF(F_C, true); break; }
    case 0x2A: { u16 a; int b; bitOperand(a, b); if (!((rd(a) >> b) & 1)) setF(F_C, true); break; }
    case 0x4A: { u16 a; int b; bitOperand(a, b); if (!((rd(a) >> b) & 1)) setF(F_C, false); break; }
    case 0x6A: { u16 a; int b; bitOperand(a, b); if ((rd(a) >> b) & 1) setF(F_C, false); break; }
    case 0x8A: { u16 a; int b; bitOperand(a, b); if ((rd(a) >> b) & 1) setF(F_C, !(psw_ & F_C)); break; }
    case 0xAA: { u16 a; int b; bitOperand(a, b); setF(F_C, (rd(a) >> b) & 1); break; }
    case 0xCA: { u16 a; int b; bitOperand(a, b); u8 v = rd(a); v = (psw_ & F_C) ? u8(v | (1 << b)) : u8(v & ~(1 << b)); wr(a, v); break; }
    case 0xEA: { u16 a; int b; bitOperand(a, b); wr(a, u8(rd(a) ^ (1 << b))); break; }
    case 0x0E: { u16 a = fetch16(); u8 v = rd(a); setNZ(u8(a_ - v)); wr(a, u8(v | a_)); break; }
    case 0x4E: { u16 a = fetch16(); u8 v = rd(a); setNZ(u8(a_ - v)); wr(a, u8(v & ~a_)); break; }

    default:
      if ((op & 0x0F) == 0x01) {  // TCALLn
        push(u8(pc_ >> 8)); push(u8(pc_));
        pc_ = mem16(u16(0xFFDE - (op >> 4) * 2));
      } else if ((op & 0x0F) == 0x02) {  // SET1 / CLR1 dp.bit
        u16 a = dpa(fetch());
        u8 m = u8(1 << (op >> 5));
        wr(a, (op & 0x10) ? u8(rd(a) & ~m) : u8(rd(a) | m));
      } else if ((op & 0x0F) == 0x03) {  // BBS / BBC dp.bit,rel
        u8 v = rd(dpa(fetch()));
        bool set = v & (1 << (op >> 5));
        branch((op & 0x10) ? !set : set, cyc);
      }
      break;
  }
  return cyc;
}

void APU::advance(int c) {
  for (int t = 0; t < 3; t++) {
    timerCycles_[t] += c;
    const int period = (t < 2) ? 128 : 16;
    while (timerCycles_[t] >= period) {
      timerCycles_[t] -= period;
      if (control_ & (1 << t)) {
        if (++timerStage_[t] == timerTarget_[t]) {
          timerStage_[t] = 0;
          timerCounter_[t] = u8((timerCounter_[t] + 1) & 15);
        }
      }
    }
  }
  dspCycles_ += c;
  while (dspCycles_ >= 32) { dspCycles_ -= 32; dspSample(); }
}

void APU::run(int cycles) {
  budget_ += cycles;
  while (budget_ > 0) {
    const int c = step();
    advance(c);
    budget_ -= c;
  }
}

// ---------------------------------------------------------------------------
// S-DSP
// ---------------------------------------------------------------------------

void APU::dspWrite(u8 reg, u8 v) {
  if (reg == 0x4C) kon_ |= v;
  if (reg == 0x7C) { dsp_[0x7C] = 0; return; }
  dsp_[reg] = v;
}

bool APU::rateTick(int rate) const {
  if (rate <= 0 || rate > 31) return false;
  return (counter_ % kRates[rate]) == 0;
}

void APU::decodeBlock(Voice& v) {
  const u8 hdr = ram_[v.addr];
  const int range = hdr >> 4, filter = (hdr >> 2) & 3;
  for (int i = 0; i < 16; i++) {
    const u8 byte = ram_[u16(v.addr + 1 + (i >> 1))];
    int nib = (i & 1) ? (byte & 15) : (byte >> 4);
    nib = (nib ^ 8) - 8;  // sign-extend 4 bits
    int s = (range <= 12) ? ((nib << range) >> 1) : (nib < 0 ? -2048 : 0);
    switch (filter) {
      case 1: s += v.p1 - (v.p1 >> 4); break;
      case 2: s += (v.p1 << 1) - ((v.p1 * 3) >> 5) - v.p2 + (v.p2 >> 4); break;
      case 3: s += (v.p1 << 1) - ((v.p1 * 13) >> 6) - v.p2 + ((v.p2 * 3) >> 4); break;
      default: break;
    }
    s = clamp16(s);
    v.p2 = v.p1;
    v.p1 = s;
    v.buf[i] = s16(s * 2);
  }
  v.pos = 0;
}

s16 APU::nextSample(Voice& v) {
  const int i = int(&v - voices_);
  const s16 s = v.buf[v.pos++];
  if (v.pos >= 16) {
    const u8 hdr = ram_[v.addr];
    if (hdr & 1) {
      dsp_[0x7C] |= u8(1 << i);
      if (hdr & 2) {
        const u16 ent = u16((dsp_[0x5D] << 8) + dsp_[i * 16 + 4] * 4 + 2);
        v.addr = u16(ram_[ent] | (ram_[u16(ent + 1)] << 8));
        decodeBlock(v);
      } else {
        v.mode = RELEASE;
        v.env = 0;
        v.on = 0;
      }
    } else {
      v.addr = u16(v.addr + 9);
      decodeBlock(v);
    }
  }
  return s;
}

void APU::startVoice(int i) {
  Voice& v = voices_[i];
  const u16 ent = u16((dsp_[0x5D] << 8) + dsp_[i * 16 + 4] * 4);
  v.addr = u16(ram_[ent] | (ram_[u16(ent + 1)] << 8));
  v.p1 = v.p2 = 0;
  decodeBlock(v);
  v.s0 = v.s1 = 0;
  v.counter = 0;
  v.env = 0;
  v.mode = ATTACK;
  v.on = 1;
  dsp_[0x7C] &= u8(~(1 << i));
}

void APU::runEnvelope(Voice& v, int i) {
  const u8 adsr1 = dsp_[i * 16 + 5], adsr2 = dsp_[i * 16 + 6], gain = dsp_[i * 16 + 7];
  if (v.mode == RELEASE) {
    v.env -= 8;
    if (v.env <= 0) { v.env = 0; v.on = 0; }
    return;
  }
  if (adsr1 & 0x80) {
    int rate;
    if (v.mode == ATTACK) rate = (adsr1 & 15) * 2 + 1;
    else if (v.mode == DECAY) rate = ((adsr1 >> 4) & 7) * 2 + 16;
    else rate = adsr2 & 0x1F;
    if (!rateTick(rate)) return;
    if (v.mode == ATTACK) {
      v.env += (rate == 31) ? 1024 : 32;
      if (v.env >= 0x7E0) { v.env = 0x7FF; v.mode = DECAY; }
    } else {
      v.env -= ((v.env - 1) >> 8) + 1;
      if (v.mode == DECAY && (v.env >> 8) == (adsr2 >> 5)) v.mode = SUSTAIN;
    }
  } else if (!(gain & 0x80)) {
    v.env = (gain & 0x7F) << 4;
  } else {
    const int rate = gain & 0x1F;
    if (!rateTick(rate)) return;
    switch ((gain >> 5) & 3) {
      case 0: v.env -= 32; break;
      case 1: v.env -= ((v.env - 1) >> 8) + 1; break;
      case 2: v.env += 32; break;
      default: v.env += (v.env < 0x600) ? 32 : 8; break;
    }
  }
  if (v.env < 0) v.env = 0;
  if (v.env > 0x7FF) v.env = 0x7FF;
}

void APU::dspSample() {
  counter_ = u16((counter_ + 1) % 0x7800);
  const u8 flg = dsp_[0x6C];

  if (flg & 0x80) {
    for (auto& v : voices_) { v.on = 0; v.env = 0; }
    kon_ = 0;
  }

  if (rateTick(flg & 0x1F)) {
    const int fb = (noise_ ^ (noise_ >> 1)) & 1;
    noise_ = u16((noise_ >> 1) | (fb << 14));
  }

  const u8 koff = dsp_[0x5C], non = dsp_[0x3D], eon = dsp_[0x4D];
  int mixL = 0, mixR = 0, echoInL = 0, echoInR = 0;

  for (int i = 0; i < 8; i++) {
    Voice& v = voices_[i];
    if (kon_ & (1 << i)) startVoice(i);
    else if ((koff & (1 << i)) && v.on) v.mode = RELEASE;

    if (!v.on) { dsp_[i * 16 + 8] = 0; dsp_[i * 16 + 9] = 0; continue; }
    runEnvelope(v, i);
    if (!v.on) { dsp_[i * 16 + 8] = 0; dsp_[i * 16 + 9] = 0; continue; }

    const int pitch = dsp_[i * 16 + 2] | ((dsp_[i * 16 + 3] & 0x3F) << 8);
    v.counter += pitch;
    while (v.counter >= 0x1000 && v.on) {
      v.counter -= 0x1000;
      v.s0 = v.s1;
      v.s1 = nextSample(v);
    }

    int smp;
    if (non & (1 << i)) smp = s16(noise_ << 1);
    else smp = v.s0 + (((v.s1 - v.s0) * (v.counter & 0xFFF)) >> 12);

    const int out = (smp * v.env) >> 11;
    dsp_[i * 16 + 8] = u8(v.env >> 4);
    dsp_[i * 16 + 9] = u8(out >> 8);
    const int l = (out * s8(dsp_[i * 16 + 0])) >> 7;
    const int r = (out * s8(dsp_[i * 16 + 1])) >> 7;
    mixL += l; mixR += r;
    if (eon & (1 << i)) { echoInL += l; echoInR += r; }
  }
  kon_ = 0;

  // Echo buffer + FIR filter.
  const int edl = dsp_[0x7D] & 15;
  const int echoLen = edl ? edl * 2048 : 4;
  const u16 ea = u16((dsp_[0x6D] << 8) + echoPos_);
  const s16 el = s16(ram_[ea] | (ram_[u16(ea + 1)] << 8));
  const s16 er = s16(ram_[u16(ea + 2)] | (ram_[u16(ea + 3)] << 8));
  for (int i = 0; i < 7; i++) { firL_[i] = firL_[i + 1]; firR_[i] = firR_[i + 1]; }
  firL_[7] = s16(el >> 1);
  firR_[7] = s16(er >> 1);
  int sumL = 0, sumR = 0;
  for (int i = 0; i < 8; i++) {
    const int c = s8(dsp_[(i << 4) | 0x0F]);
    sumL += firL_[i] * c;
    sumR += firR_[i] * c;
  }
  sumL = clamp16(sumL >> 6);
  sumR = clamp16(sumR >> 6);

  const int mvl = s8(dsp_[0x0C]), mvr = s8(dsp_[0x1C]);
  const int evl = s8(dsp_[0x2C]), evr = s8(dsp_[0x3C]);
  int outL = (clamp16(mixL) * mvl >> 7) + (sumL * evl >> 7);
  int outR = (clamp16(mixR) * mvr >> 7) + (sumR * evr >> 7);

  if (!(flg & 0x20)) {
    const int efb = s8(dsp_[0x0D]);
    const int wl = clamp16(echoInL + ((sumL * efb) >> 7));
    const int wr_ = clamp16(echoInR + ((sumR * efb) >> 7));
    ram_[ea] = u8(wl & 0xFE); ram_[u16(ea + 1)] = u8(wl >> 8);
    ram_[u16(ea + 2)] = u8(wr_ & 0xFE); ram_[u16(ea + 3)] = u8(wr_ >> 8);
  }
  echoPos_ += 4;
  if (echoPos_ >= echoLen) echoPos_ = 0;

  if (flg & 0x40) outL = outR = 0;
  audio_.push_back(clamp16(outL));
  audio_.push_back(clamp16(outR));
}

void APU::serialize(Serializer& s) {
  s.io(ram_);
  s.io(pc_); s.io(a_); s.io(x_); s.io(y_); s.io(sp_); s.io(psw_); s.io(dpBase_);
  s.io(iplEnabled_); s.io(control_); s.io(dspAddr_);
  s.io(inPorts_); s.io(outPorts_); s.io(ioF8_); s.io(ioF9_);
  s.io(timerTarget_); s.io(timerStage_); s.io(timerCounter_); s.io(timerCycles_);
  s.io(budget_); s.io(dspCycles_); s.io(sleeping_);
  s.io(dsp_); s.io(voices_); s.io(kon_); s.io(counter_); s.io(noise_);
  s.io(firL_); s.io(firR_); s.io(firPos_); s.io(echoPos_);
}

}  // namespace snes
