#include "cpu.h"

namespace snes {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

u16 CPU::rd16(u32 a) {
  u16 lo = rd(a);
  u16 hi = rd(a + 1);
  return u16(lo | (hi << 8));
}

void CPU::wr16(u32 a, u16 v) {
  wr(a, u8(v));
  wr(a + 1, u8(v >> 8));
}

u16 CPU::rdBank0_16(u16 a) {
  u16 lo = rd(a);
  u16 hi = rd(u16(a + 1));
  return u16(lo | (hi << 8));
}

u16 CPU::fetch16() {
  u16 lo = fetch8();
  u16 hi = fetch8();
  return u16(lo | (hi << 8));
}

u32 CPU::fetch24() {
  u32 lo = fetch8();
  u32 mid = fetch8();
  u32 hi = fetch8();
  return lo | (mid << 8) | (hi << 16);
}

void CPU::setNZ(u16 v, bool is8) {
  p_ &= ~(F_N | F_Z);
  if (is8) {
    if (!(v & 0xFF)) p_ |= F_Z;
    if (v & 0x80) p_ |= F_N;
  } else {
    if (!v) p_ |= F_Z;
    if (v & 0x8000) p_ |= F_N;
  }
}

void CPU::push8(u8 v) {
  wr(s_, v);
  s_--;
  if (e_) s_ = u16(0x100 | (s_ & 0xFF));
}

u8 CPU::pull8() {
  s_++;
  if (e_) s_ = u16(0x100 | (s_ & 0xFF));
  return rd(s_);
}

void CPU::push16(u16 v) {
  push8(u8(v >> 8));
  push8(u8(v));
}

u16 CPU::pull16() {
  u16 lo = pull8();
  u16 hi = pull8();
  return u16(lo | (hi << 8));
}

// ---------------------------------------------------------------------------
// Addressing
// ---------------------------------------------------------------------------

u16 CPU::dpIndexed(u8 off, u16 idx) const {
  if (e_ && !(d_ & 0xFF)) return u16((d_ & 0xFF00) | ((off + idx) & 0xFF));
  return u16(d_ + off + idx);
}

u16 CPU::rdDp16(u16 addr) {
  u16 lo = rd(addr);
  u16 next = (e_ && !(d_ & 0xFF)) ? u16((addr & 0xFF00) | ((addr + 1) & 0xFF)) : u16(addr + 1);
  u16 hi = rd(next);
  return u16(lo | (hi << 8));
}

u32 CPU::ea(Mode m) {
  switch (m) {
    case DP: { u8 o = fetch8(); if (d_ & 0xFF) idle(); return u16(d_ + o); }
    case DPX: { u8 o = fetch8(); if (d_ & 0xFF) idle(); idle(); return dpIndexed(o, x_); }
    case DPY: { u8 o = fetch8(); if (d_ & 0xFF) idle(); idle(); return dpIndexed(o, y_); }
    case DPIND: {
      u8 o = fetch8(); if (d_ & 0xFF) idle();
      u16 p = rdDp16(u16(d_ + o));
      return (u32(dbr_) << 16) | p;
    }
    case DPINDX: {
      u8 o = fetch8(); if (d_ & 0xFF) idle(); idle();
      u16 p = rdDp16(dpIndexed(o, x_));
      return (u32(dbr_) << 16) | p;
    }
    case DPINDY: {
      u8 o = fetch8(); if (d_ & 0xFF) idle();
      u16 p = rdDp16(u16(d_ + o));
      idle();
      return ((u32(dbr_) << 16) + p + y_) & 0xFFFFFF;
    }
    case DPLONG: case DPLONGY: {
      u8 o = fetch8(); if (d_ & 0xFF) idle();
      u16 a = u16(d_ + o);
      u32 lo = rd(a), mid = rd(u16(a + 1)), hi = rd(u16(a + 2));
      u32 t = lo | (mid << 8) | (hi << 16);
      return (m == DPLONGY) ? ((t + y_) & 0xFFFFFF) : t;
    }
    case ABS: return (u32(dbr_) << 16) | fetch16();
    case ABSX: { u16 a = fetch16(); idle(); return ((u32(dbr_) << 16) + a + x_) & 0xFFFFFF; }
    case ABSY: { u16 a = fetch16(); idle(); return ((u32(dbr_) << 16) + a + y_) & 0xFFFFFF; }
    case LONG: return fetch24();
    case LONGX: return (fetch24() + x_) & 0xFFFFFF;
    case SR: { u8 o = fetch8(); idle(); return u16(s_ + o); }
    case SRIY: {
      u8 o = fetch8(); idle();
      u16 p = rdBank0_16(u16(s_ + o));
      idle();
      return ((u32(dbr_) << 16) + p + y_) & 0xFFFFFF;
    }
    default: return 0;
  }
}

u16 CPU::readOperand(Mode m, bool is8) {
  if (m == IMM) return is8 ? u16(fetch8()) : fetch16();
  u32 a = ea(m);
  return is8 ? u16(rd(a)) : rd16(a);
}

// ---------------------------------------------------------------------------
// ALU
// ---------------------------------------------------------------------------

void CPU::adc(u16 v) {
  const bool is8 = m8();
  const u32 mask = is8 ? 0xFF : 0xFFFF, sign = is8 ? 0x80 : 0x8000;
  const u32 a = a_ & mask;
  const u32 c = p_ & F_C;
  u32 r;
  if (!(p_ & F_D)) {
    r = a + v + c;
  } else {
    u32 carry = c;
    r = 0;
    for (int sh = 0; sh < (is8 ? 8 : 16); sh += 4) {
      u32 t = ((a >> sh) & 0xF) + ((v >> sh) & 0xF) + carry;
      if (t > 9) t += 6;
      carry = t > 0xF;
      r |= (t & 0xF) << sh;
    }
    r |= carry << (is8 ? 8 : 16);
  }
  setFlag(F_V, (~(a ^ v) & (a ^ r) & sign) != 0);
  setFlag(F_C, r > mask);
  setA(u16(r & mask));
  setNZ(u16(r & mask), is8);
}

void CPU::sbc(u16 v) {
  const bool is8 = m8();
  const u32 mask = is8 ? 0xFF : 0xFFFF, sign = is8 ? 0x80 : 0x8000;
  const u32 a = a_ & mask;
  const u32 c = p_ & F_C;
  const u32 bin = a + (~u32(v) & mask) + c;
  u32 r;
  bool carry;
  if (!(p_ & F_D)) {
    r = bin & mask;
    carry = bin > mask;
  } else {
    int borrow = c ? 0 : 1;
    r = 0;
    for (int sh = 0; sh < (is8 ? 8 : 16); sh += 4) {
      int t = int((a >> sh) & 0xF) - int((v >> sh) & 0xF) - borrow;
      if (t < 0) { t -= 6; borrow = 1; } else borrow = 0;
      r |= u32(t & 0xF) << sh;
    }
    carry = !borrow;
  }
  setFlag(F_V, ((a ^ v) & (a ^ bin) & sign) != 0);
  setFlag(F_C, carry);
  setA(u16(r));
  setNZ(u16(r), is8);
}

void CPU::compare(u16 reg, u16 v, bool is8) {
  const u32 mask = is8 ? 0xFF : 0xFFFF;
  const u32 a = reg & mask;
  setFlag(F_C, a >= v);
  setNZ(u16((a - v) & mask), is8);
}

void CPU::bit(u16 v, bool imm) {
  const bool is8 = m8();
  setFlag(F_Z, (A() & v) == 0);
  if (!imm) {
    setFlag(F_N, v & (is8 ? 0x80 : 0x8000));
    setFlag(F_V, v & (is8 ? 0x40 : 0x4000));
  }
}

u16 CPU::shiftOp(int kind, u16 v) {
  const bool is8 = m8();
  const u32 mask = is8 ? 0xFF : 0xFFFF, msb = is8 ? 0x80 : 0x8000;
  u32 r = v & mask;
  switch (kind) {
    case 0: setFlag(F_C, r & msb); r = (r << 1) & mask; break;
    case 1: { u32 c = p_ & F_C; setFlag(F_C, r & msb); r = ((r << 1) | c) & mask; break; }
    case 2: setFlag(F_C, r & 1); r >>= 1; break;
    case 3: { u32 c = p_ & F_C; setFlag(F_C, r & 1); r = (r >> 1) | (c ? msb : 0); break; }
    case 4: r = (r + 1) & mask; break;
    case 5: r = (r - 1) & mask; break;
    case 6: setFlag(F_Z, (A() & r) == 0); return u16(r | A());
    default: setFlag(F_Z, (A() & r) == 0); return u16(r & ~A());
  }
  setNZ(u16(r), is8);
  return u16(r);
}

void CPU::rmw(Mode m, int kind) {
  const bool is8 = m8();
  u32 a = ea(m);
  u16 v = is8 ? u16(rd(a)) : rd16(a);
  idle();
  v = shiftOp(kind, v);
  if (is8) wr(a, u8(v)); else wr16(a, v);
}

void CPU::branch(bool cond) {
  s8 o = s8(fetch8());
  if (cond) {
    idle();
    if (e_ && (((pc_ + o) & 0xFF00) != (pc_ & 0xFF00))) idle();
    pc_ = u16(pc_ + o);
  }
}

void CPU::doAlu(int kind, Mode m) {
  const bool is8 = m8();
  if (kind == 4) {  // STA
    u32 a = ea(m);
    if (is8) wr(a, u8(a_)); else wr16(a, a_);
    return;
  }
  const u16 v = readOperand(m, is8);
  switch (kind) {
    case 0: setA(A() | v); setNZ(A(), is8); break;
    case 1: setA(A() & v); setNZ(A(), is8); break;
    case 2: setA(A() ^ v); setNZ(A(), is8); break;
    case 3: adc(v); break;
    case 5: setA(v); setNZ(v, is8); break;
    case 6: compare(a_, v, is8); break;
    default: sbc(v); break;
  }
}

void CPU::loadIndex(u16& reg, Mode m) {
  const bool is8 = x8();
  u16 v = readOperand(m, is8);
  reg = v;
  setNZ(v, is8);
}

void CPU::storeReg(u16 val, bool is8, Mode m) {
  u32 a = ea(m);
  if (is8) wr(a, u8(val)); else wr16(a, val);
}

// ---------------------------------------------------------------------------
// Interrupts
// ---------------------------------------------------------------------------

void CPU::interrupt(u16 vecNative, u16 vecEmu, bool brk) {
  if (!e_) push8(pbr_);
  push16(pc_);
  u8 pv = p_;
  if (e_) pv = brk ? u8(p_ | 0x30) : u8((p_ | 0x20) & ~0x10);
  push8(pv);
  setFlag(F_I, true);
  setFlag(F_D, false);
  pbr_ = 0;
  pc_ = rd16(e_ ? vecEmu : vecNative);
}

void CPU::reset() {
  a_ = x_ = y_ = 0;
  s_ = 0x01FF;
  d_ = 0;
  dbr_ = pbr_ = 0;
  p_ = 0x34;
  e_ = true;
  stopped_ = waiting_ = false;
  pc_ = rd16(0xFFFC);
}

void CPU::step() {
  if (stopped_) { idle(); return; }
  if (bus_.pollNmi()) {
    waiting_ = false;
    idle(2);
    interrupt(0xFFEA, 0xFFFA, false);
    return;
  }
  if (bus_.irqLine()) {
    if (!(p_ & F_I)) {
      waiting_ = false;
      idle(2);
      interrupt(0xFFEE, 0xFFFE, false);
      return;
    }
    waiting_ = false;  // WAI wakes on IRQ even when masked
  }
  if (waiting_) { idle(); return; }
  exec(fetch8());
}

// ---------------------------------------------------------------------------
// Opcode dispatch
// ---------------------------------------------------------------------------

void CPU::exec(u8 op) {
  // The eight "ALU" families (ORA AND EOR ADC STA LDA CMP SBC) share one
  // addressing-mode layout in the low 5 bits.
  if (op != 0x89) {
    Mode m = DP;
    bool isAlu = true;
    switch (op & 0x1F) {
      case 0x01: m = DPINDX; break;
      case 0x03: m = SR; break;
      case 0x05: m = DP; break;
      case 0x07: m = DPLONG; break;
      case 0x09: m = IMM; break;
      case 0x0D: m = ABS; break;
      case 0x0F: m = LONG; break;
      case 0x11: m = DPINDY; break;
      case 0x12: m = DPIND; break;
      case 0x13: m = SRIY; break;
      case 0x15: m = DPX; break;
      case 0x17: m = DPLONGY; break;
      case 0x19: m = ABSY; break;
      case 0x1D: m = ABSX; break;
      case 0x1F: m = LONGX; break;
      default: isAlu = false; break;
    }
    if (isAlu) { doAlu(op >> 5, m); return; }
  }

  switch (op) {
    // ---- BRK / COP / WDM ----
    case 0x00: fetch8(); interrupt(0xFFE6, 0xFFFE, true); break;
    case 0x02: fetch8(); interrupt(0xFFE4, 0xFFF4, false); break;
    case 0x42: fetch8(); break;

    // ---- BIT ----
    case 0x89: bit(m8() ? u16(fetch8()) : fetch16(), true); break;
    case 0x24: bit(readOperand(DP, m8()), false); break;
    case 0x2C: bit(readOperand(ABS, m8()), false); break;
    case 0x34: bit(readOperand(DPX, m8()), false); break;
    case 0x3C: bit(readOperand(ABSX, m8()), false); break;

    // ---- TSB / TRB ----
    case 0x04: rmw(DP, 6); break;
    case 0x0C: rmw(ABS, 6); break;
    case 0x14: rmw(DP, 7); break;
    case 0x1C: rmw(ABS, 7); break;

    // ---- shifts / rotates / inc / dec on memory ----
    case 0x06: rmw(DP, 0); break;   case 0x0E: rmw(ABS, 0); break;
    case 0x16: rmw(DPX, 0); break;  case 0x1E: rmw(ABSX, 0); break;
    case 0x26: rmw(DP, 1); break;   case 0x2E: rmw(ABS, 1); break;
    case 0x36: rmw(DPX, 1); break;  case 0x3E: rmw(ABSX, 1); break;
    case 0x46: rmw(DP, 2); break;   case 0x4E: rmw(ABS, 2); break;
    case 0x56: rmw(DPX, 2); break;  case 0x5E: rmw(ABSX, 2); break;
    case 0x66: rmw(DP, 3); break;   case 0x6E: rmw(ABS, 3); break;
    case 0x76: rmw(DPX, 3); break;  case 0x7E: rmw(ABSX, 3); break;
    case 0xE6: rmw(DP, 4); break;   case 0xEE: rmw(ABS, 4); break;
    case 0xF6: rmw(DPX, 4); break;  case 0xFE: rmw(ABSX, 4); break;
    case 0xC6: rmw(DP, 5); break;   case 0xCE: rmw(ABS, 5); break;
    case 0xD6: rmw(DPX, 5); break;  case 0xDE: rmw(ABSX, 5); break;

    // ---- accumulator shifts / inc / dec ----
    case 0x0A: idle(); setA(shiftOp(0, A())); break;
    case 0x2A: idle(); setA(shiftOp(1, A())); break;
    case 0x4A: idle(); setA(shiftOp(2, A())); break;
    case 0x6A: idle(); setA(shiftOp(3, A())); break;
    case 0x1A: idle(); setA(shiftOp(4, A())); break;
    case 0x3A: idle(); setA(shiftOp(5, A())); break;

    // ---- stack ----
    case 0x08: idle(); push8(p_); break;
    case 0x28: idle(2); p_ = pull8(); if (e_) p_ |= 0x30; fixIndex(); break;
    case 0x48: idle(); if (m8()) push8(u8(a_)); else push16(a_); break;
    case 0x68: {
      idle(2);
      if (m8()) { u8 v = pull8(); setA(v); setNZ(v, true); }
      else { u16 v = pull16(); a_ = v; setNZ(v, false); }
      break;
    }
    case 0xDA: idle(); if (x8()) push8(u8(x_)); else push16(x_); break;
    case 0xFA: {
      idle(2);
      if (x8()) { u8 v = pull8(); x_ = v; setNZ(v, true); }
      else { u16 v = pull16(); x_ = v; setNZ(v, false); }
      break;
    }
    case 0x5A: idle(); if (x8()) push8(u8(y_)); else push16(y_); break;
    case 0x7A: {
      idle(2);
      if (x8()) { u8 v = pull8(); y_ = v; setNZ(v, true); }
      else { u16 v = pull16(); y_ = v; setNZ(v, false); }
      break;
    }
    case 0x0B: idle(); push16(d_); break;
    case 0x2B: idle(2); d_ = pull16(); setNZ(d_, false); break;
    case 0x4B: idle(); push8(pbr_); break;
    case 0x8B: idle(); push8(dbr_); break;
    case 0xAB: idle(2); dbr_ = pull8(); setNZ(dbr_, true); break;
    case 0xF4: push16(fetch16()); break;                       // PEA
    case 0xD4: { u8 o = fetch8(); if (d_ & 0xFF) idle(); push16(rdDp16(u16(d_ + o))); break; }  // PEI
    case 0x62: { u16 o = fetch16(); idle(); push16(u16(pc_ + o)); break; }  // PER

    // ---- flags ----
    case 0x18: idle(); setFlag(F_C, false); break;
    case 0x38: idle(); setFlag(F_C, true); break;
    case 0x58: idle(); setFlag(F_I, false); break;
    case 0x78: idle(); setFlag(F_I, true); break;
    case 0xB8: idle(); setFlag(F_V, false); break;
    case 0xD8: idle(); setFlag(F_D, false); break;
    case 0xF8: idle(); setFlag(F_D, true); break;
    case 0xC2: { u8 v = fetch8(); idle(); p_ &= ~v; if (e_) p_ |= 0x30; fixIndex(); break; }
    case 0xE2: { u8 v = fetch8(); idle(); p_ |= v; fixIndex(); break; }
    case 0xFB: {
      idle();
      bool c = p_ & F_C;
      setFlag(F_C, e_);
      e_ = c;
      if (e_) { p_ |= 0x30; x_ &= 0xFF; y_ &= 0xFF; s_ = u16(0x100 | (s_ & 0xFF)); }
      break;
    }

    // ---- branches ----
    case 0x10: branch(!(p_ & F_N)); break;
    case 0x30: branch(p_ & F_N); break;
    case 0x50: branch(!(p_ & F_V)); break;
    case 0x70: branch(p_ & F_V); break;
    case 0x90: branch(!(p_ & F_C)); break;
    case 0xB0: branch(p_ & F_C); break;
    case 0xD0: branch(!(p_ & F_Z)); break;
    case 0xF0: branch(p_ & F_Z); break;
    case 0x80: branch(true); break;
    case 0x82: { s16 o = s16(fetch16()); idle(); pc_ = u16(pc_ + o); break; }

    // ---- jumps / calls / returns ----
    case 0x4C: pc_ = fetch16(); break;
    case 0x5C: { u32 t = fetch24(); pc_ = u16(t); pbr_ = u8(t >> 16); break; }
    case 0x6C: { u16 p = fetch16(); pc_ = rdBank0_16(p); break; }
    case 0x7C: { u16 p = u16(fetch16() + x_); idle(); pc_ = rd16((u32(pbr_) << 16) | p); break; }
    case 0xDC: {
      u16 p = fetch16();
      u32 lo = rd(p), mid = rd(u16(p + 1)), hi = rd(u16(p + 2));
      pc_ = u16(lo | (mid << 8));
      pbr_ = u8(hi);
      break;
    }
    case 0x20: { u16 t = fetch16(); idle(); push16(u16(pc_ - 1)); pc_ = t; break; }
    case 0x22: {
      u16 t = fetch16();
      push8(pbr_);
      idle();
      u8 bank = fetch8();
      push16(u16(pc_ - 1));
      pbr_ = bank;
      pc_ = t;
      break;
    }
    case 0xFC: {
      u16 lo = fetch8();
      push16(pc_);
      u16 hi = fetch8();
      u16 p = u16((lo | (hi << 8)) + x_);
      idle();
      pc_ = rd16((u32(pbr_) << 16) | p);
      break;
    }
    case 0x60: idle(3); pc_ = u16(pull16() + 1); break;
    case 0x6B: idle(3); pc_ = u16(pull16() + 1); pbr_ = pull8(); break;
    case 0x40: {
      idle(2);
      p_ = pull8();
      if (e_) p_ |= 0x30;
      pc_ = pull16();
      if (!e_) pbr_ = pull8();
      fixIndex();
      break;
    }

    // ---- transfers ----
    case 0xAA: idle(); if (x8()) { x_ = a_ & 0xFF; setNZ(x_, true); } else { x_ = a_; setNZ(x_, false); } break;
    case 0xA8: idle(); if (x8()) { y_ = a_ & 0xFF; setNZ(y_, true); } else { y_ = a_; setNZ(y_, false); } break;
    case 0x8A: idle(); if (m8()) { setA(u16(x_ & 0xFF)); setNZ(A(), true); } else { a_ = x_; setNZ(a_, false); } break;
    case 0x98: idle(); if (m8()) { setA(u16(y_ & 0xFF)); setNZ(A(), true); } else { a_ = y_; setNZ(a_, false); } break;
    case 0x9B: idle(); y_ = x_; setNZ(y_, x8()); break;
    case 0xBB: idle(); x_ = y_; setNZ(x_, x8()); break;
    case 0xBA: idle(); x_ = x8() ? u16(s_ & 0xFF) : s_; setNZ(x_, x8()); break;
    case 0x9A: idle(); s_ = e_ ? u16(0x100 | (x_ & 0xFF)) : x_; break;
    case 0x1B: idle(); s_ = e_ ? u16(0x100 | (a_ & 0xFF)) : a_; break;
    case 0x3B: idle(); a_ = s_; setNZ(a_, false); break;
    case 0x5B: idle(); d_ = a_; setNZ(d_, false); break;
    case 0x7B: idle(); a_ = d_; setNZ(a_, false); break;
    case 0xEB: {
      idle(2);
      a_ = u16((a_ >> 8) | (a_ << 8));
      setNZ(a_ & 0xFF, true);
      break;
    }

    // ---- inc / dec index ----
    case 0xE8: idle(); x_ = u16(x_ + 1); if (x8()) x_ &= 0xFF; setNZ(x_, x8()); break;
    case 0xC8: idle(); y_ = u16(y_ + 1); if (x8()) y_ &= 0xFF; setNZ(y_, x8()); break;
    case 0xCA: idle(); x_ = u16(x_ - 1); if (x8()) x_ &= 0xFF; setNZ(x_, x8()); break;
    case 0x88: idle(); y_ = u16(y_ - 1); if (x8()) y_ &= 0xFF; setNZ(y_, x8()); break;

    // ---- index loads / stores / compares ----
    case 0xA0: loadIndex(y_, IMM); break;
    case 0xA4: loadIndex(y_, DP); break;
    case 0xAC: loadIndex(y_, ABS); break;
    case 0xB4: loadIndex(y_, DPX); break;
    case 0xBC: loadIndex(y_, ABSX); break;
    case 0xA2: loadIndex(x_, IMM); break;
    case 0xA6: loadIndex(x_, DP); break;
    case 0xAE: loadIndex(x_, ABS); break;
    case 0xB6: loadIndex(x_, DPY); break;
    case 0xBE: loadIndex(x_, ABSY); break;
    case 0x84: storeReg(y_, x8(), DP); break;
    case 0x8C: storeReg(y_, x8(), ABS); break;
    case 0x94: storeReg(y_, x8(), DPX); break;
    case 0x86: storeReg(x_, x8(), DP); break;
    case 0x8E: storeReg(x_, x8(), ABS); break;
    case 0x96: storeReg(x_, x8(), DPY); break;
    case 0x64: storeReg(0, m8(), DP); break;
    case 0x74: storeReg(0, m8(), DPX); break;
    case 0x9C: storeReg(0, m8(), ABS); break;
    case 0x9E: storeReg(0, m8(), ABSX); break;
    case 0xC0: compare(y_, readOperand(IMM, x8()), x8()); break;
    case 0xC4: compare(y_, readOperand(DP, x8()), x8()); break;
    case 0xCC: compare(y_, readOperand(ABS, x8()), x8()); break;
    case 0xE0: compare(x_, readOperand(IMM, x8()), x8()); break;
    case 0xE4: compare(x_, readOperand(DP, x8()), x8()); break;
    case 0xEC: compare(x_, readOperand(ABS, x8()), x8()); break;

    // ---- block moves ----
    case 0x44: case 0x54: {
      u8 dst = fetch8(), src = fetch8();
      dbr_ = dst;
      wr((u32(dst) << 16) | y_, rd((u32(src) << 16) | x_));
      idle(2);
      const int d = (op == 0x54) ? 1 : -1;
      x_ = u16(x_ + d); y_ = u16(y_ + d);
      if (x8()) { x_ &= 0xFF; y_ &= 0xFF; }
      a_ = u16(a_ - 1);
      if (a_ != 0xFFFF) pc_ = u16(pc_ - 3);
      break;
    }

    // ---- misc ----
    case 0xEA: idle(); break;
    case 0xCB: idle(); waiting_ = true; break;
    case 0xDB: idle(); stopped_ = true; break;

    default: break;
  }
}

void CPU::serialize(Serializer& s) {
  s.io(a_); s.io(x_); s.io(y_); s.io(s_); s.io(d_); s.io(pc_);
  s.io(dbr_); s.io(pbr_); s.io(p_);
  s.io(e_); s.io(stopped_); s.io(waiting_);
}

}  // namespace snes
