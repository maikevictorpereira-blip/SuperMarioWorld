// cpu.h - WDC 65C816 (Ricoh 5A22 core): all 256 opcodes, emulation/native
// modes, 8/16-bit accumulator and index registers, NMI/IRQ, WAI/STP.
#pragma once
#include "bus.h"
#include "common.h"

namespace snes {

class CPU {
 public:
  explicit CPU(Bus& bus) : bus_(bus) {}

  void reset();
  void step();  // one instruction, or one interrupt entry / idle cycle

  u16 pc() const { return pc_; }
  u8 pbr() const { return pbr_; }
  u16 regA() const { return a_; }
  u16 regX() const { return x_; }
  u16 regY() const { return y_; }
  u8 flags() const { return p_; }
  bool emulationMode() const { return e_; }

  void serialize(Serializer& s);

 private:
  enum Flag : u8 { F_C = 0x01, F_Z = 0x02, F_I = 0x04, F_D = 0x08, F_X = 0x10, F_M = 0x20, F_V = 0x40, F_N = 0x80 };
  enum Mode { DP, DPX, DPY, DPIND, DPINDX, DPINDY, DPLONG, DPLONGY, ABS, ABSX, ABSY, LONG, LONGX, SR, SRIY, IMM };

  // bus helpers
  u8 rd(u32 a) { return bus_.read(a & 0xFFFFFF); }
  void wr(u32 a, u8 v) { bus_.write(a & 0xFFFFFF, v); }
  u16 rd16(u32 a);
  void wr16(u32 a, u16 v);
  u16 rdBank0_16(u16 a);
  void idle(int n = 1) { bus_.idle(n); }
  u8 fetch8() { return rd((u32(pbr_) << 16) | pc_++); }
  u16 fetch16();
  u32 fetch24();

  bool m8() const { return e_ || (p_ & F_M); }
  bool x8() const { return e_ || (p_ & F_X); }
  u16 A() const { return m8() ? u16(a_ & 0xFF) : a_; }
  void setA(u16 v) { a_ = m8() ? u16((a_ & 0xFF00) | (v & 0xFF)) : v; }
  void setFlag(u8 f, bool on) { p_ = on ? u8(p_ | f) : u8(p_ & ~f); }
  void setNZ(u16 v, bool is8);
  void fixIndex() { if (x8()) { x_ &= 0xFF; y_ &= 0xFF; } }

  // addressing
  u16 dpIndexed(u8 off, u16 idx) const;
  u16 rdDp16(u16 addr);
  u32 ea(Mode m);
  u16 readOperand(Mode m, bool is8);

  // stack
  void push8(u8 v);
  u8 pull8();
  void push16(u16 v);
  u16 pull16();

  // operations
  void doAlu(int kind, Mode m);
  void adc(u16 v);
  void sbc(u16 v);
  void compare(u16 reg, u16 v, bool is8);
  void bit(u16 v, bool imm);
  u16 shiftOp(int kind, u16 v);
  void rmw(Mode m, int kind);
  void branch(bool cond);
  void loadIndex(u16& reg, Mode m);
  void storeReg(u16 val, bool is8, Mode m);
  void interrupt(u16 vecNative, u16 vecEmu, bool brk);
  void exec(u8 op);

  Bus& bus_;
  u16 a_ = 0, x_ = 0, y_ = 0, s_ = 0x01FF, d_ = 0, pc_ = 0;
  u8 dbr_ = 0, pbr_ = 0, p_ = 0x34;
  bool e_ = true, stopped_ = false, waiting_ = false;
};

}  // namespace snes
