// ppu.h - PPU1/PPU2: VRAM, OAM, CGRAM, registers $2100-$213F and a scanline
// renderer (BG modes 0-4 and 7, sprites, windows, color math, mosaic).
#pragma once
#include "common.h"

namespace snes {

class PPU {
 public:
  PPU();
  void reset();

  u8 read(u8 reg);            // reg = address - $2100
  void write(u8 reg, u8 v);

  void setBeam(int hdot, int vline) { beamH_ = hdot; beamV_ = vline; }
  void renderLine(int y);     // y = 1..224
  void vblankStart();
  void frameStart();

  // Framebuffer: outputWidth() x 224, XRGB8888, pitch = outputWidth().
  const u32* framebuffer() const { return fb_; }
  int outputWidth() const { return kScreenW + 2 * extra_; }

  // Widescreen: render `extraPerSide` additional pixels on each side of the
  // normal 256-pixel view. Backgrounds show real tilemap content there.
  void setWidescreen(int extraPerSide) {
    extra_ = extraPerSide < 0 ? 0 : (extraPerSide > kMaxExtra ? kMaxExtra : extraPerSide);
  }
  int widescreenExtra() const { return extra_; }

  // Re-anchors the BG3 status bar (rows 1..maxY, mode 1) to the screen edges:
  // source x [0,leftEnd) -> left edge, [leftEnd,rightStart) -> centre,
  // [rightStart,256) -> right edge.
  void setHudAnchor(bool enable, int leftEnd, int rightStart, int maxY) {
    hudEnabled_ = enable; hudLeftEnd_ = leftEnd; hudRightStart_ = rightStart; hudMaxY_ = maxY;
  }

  void serialize(Serializer& s);

 private:
  struct Bg { u8 sc = 0; u16 hofs = 0, vofs = 0; };
  struct Regs {
    u8 inidisp = 0x80, obsel = 0, bgmode = 0, mosaic = 0, bg12nba = 0, bg34nba = 0;
    u8 vmain = 0, m7sel = 0, cgadd = 0;
    u8 w12sel = 0, w34sel = 0, wobjsel = 0, wbglog = 0, wobjlog = 0;
    u8 tm = 0, ts = 0, tmw = 0, tsw = 0, cgwsel = 0, cgadsub = 0, setini = 0;
    u8 bgLatch = 0, m7Latch = 0, cgLatch = 0, oamLatch = 0, open = 0;
    u8 cgFlip = 0, hFlip = 0, vFlip = 0, oamPriRot = 0;
    u8 fr = 0, fg = 0, fb = 0;
    u8 wx[4] = {0, 0, 0, 0};  // W1 left/right, W2 left/right
    Bg bg[4];
    u16 vmadd = 0, vramLatch = 0, oamAddr = 0, oamReload = 0;
    u16 m7a = 0, m7b = 0, m7c = 0, m7d = 0, m7x = 0, m7y = 0, m7hofs = 0, m7vofs = 0;
    u16 ophct = 0, opvct = 0;
  };

  struct Layer {
    u16 col[kMaxWidth];
    u8 pri[kMaxWidth];
    u8 flag[kMaxWidth];  // 0 transparent, 1 opaque, 2 opaque sprite from palette 4-7
  };

  struct Pick { u16 col; u8 layer; bool objMath; bool found; };

  u16 vramAddr() const;
  int vramStep() const;
  void oamWrite(u8 v);
  bool windowHit(int layer, int x) const;

  void renderBG(int n, int bpp, int y, Layer& L);
  void renderMode7(int y, Layer& L);
  void renderObj(int y, Layer& L);

  Regs r_;
  u16 vram_[0x8000];
  u8 oam_[544];
  u16 cgram_[256];
  u32 fb_[kMaxWidth * 240];
  int beamH_ = 0, beamV_ = 0;
  int extra_ = 0;  // frontend configuration, not part of save states
  bool hudEnabled_ = false;
  int hudLeftEnd_ = 96, hudRightStart_ = 160, hudMaxY_ = 40;
};

}  // namespace snes
