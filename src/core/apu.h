// apu.h - SPC700 CPU, 64 KB audio RAM, timers and the S-DSP (BRR voices,
// ADSR/GAIN envelopes, noise, echo + FIR). Output is 32 kHz interleaved stereo.
#pragma once
#include "common.h"

namespace snes {

class APU {
 public:
  APU();
  void reset();

  // Run the SPC700 for `cycles` APU cycles (~1.024 MHz).
  void run(int cycles);

  // Main-CPU side of the four communication ports ($2140-$2143).
  u8 readPort(int i) const { return outPorts_[i & 3]; }
  u8 inputPort(int i) const { return inPorts_[i & 3]; }  // last value the main CPU side wrote
  void writePort(int i, u8 v) { inPorts_[i & 3] = v; }

  // Interleaved L/R samples produced since the last call; the vector is cleared.
  std::vector<s16>& audio() { return audio_; }

  void serialize(Serializer& s);

 private:
  struct Voice {
    s16 buf[16];
    s16 s0, s1;
    int pos, counter, env, mode;
    int p1, p2;
    u16 addr;
    u8 on;
  };

  // SPC700
  int step();
  u8 rd(u16 a);
  void wr(u16 a, u8 v);
  u8 fetch() { return rd(pc_++); }
  u16 fetch16();
  void push(u8 v) { ram_[0x100 | sp_--] = v; }
  u8 pop() { return ram_[0x100 | ++sp_]; }
  u16 dpa(u8 o) const { return u16(dpBase_ | o); }
  u16 rdDp16(u8 o);
  void setNZ(u8 v);
  void setF(u8 m, bool v) { psw_ = v ? u8(psw_ | m) : u8(psw_ & ~m); }
  void setPsw(u8 v) { psw_ = v; dpBase_ = (v & 0x20) ? 0x100 : 0; }
  u8 alu(int kind, u8 a, u8 b);
  void aluOp(u8 op);
  u8 shiftOp(int kind, u8 v);
  void branch(bool cond, int& cyc);
  void advance(int cycles);

  // DSP
  void dspSample();
  void dspWrite(u8 reg, u8 v);
  void startVoice(int i);
  void decodeBlock(Voice& v);
  s16 nextSample(Voice& v);
  void runEnvelope(Voice& v, int i);
  bool rateTick(int rate) const;

  // SPC state
  u8 ram_[0x10000];
  u16 pc_ = 0;
  u8 a_ = 0, x_ = 0, y_ = 0, sp_ = 0xEF, psw_ = 0;
  u16 dpBase_ = 0;
  bool iplEnabled_ = true;
  u8 control_ = 0x80, dspAddr_ = 0;
  u8 inPorts_[4] = {0, 0, 0, 0}, outPorts_[4] = {0, 0, 0, 0};
  u8 ioF8_ = 0, ioF9_ = 0;
  u8 timerTarget_[3] = {0, 0, 0};
  u8 timerStage_[3] = {0, 0, 0};
  u8 timerCounter_[3] = {0, 0, 0};
  int timerCycles_[3] = {0, 0, 0};
  int budget_ = 0;
  int dspCycles_ = 0;
  u8 sleeping_ = 0;

  // DSP state
  u8 dsp_[128];
  Voice voices_[8];
  u8 kon_ = 0;
  u16 counter_ = 0;
  u16 noise_ = 0x4000;
  s16 firL_[8], firR_[8];
  int firPos_ = 0;
  int echoPos_ = 0;

  std::vector<s16> audio_;
};

}  // namespace snes
