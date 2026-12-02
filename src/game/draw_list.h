// draw_list.h - renderer-independent 2D draw commands produced by the menu.
// Coordinates are output pixels; colours are ColorF. The platform layer turns a
// DrawList into SDL calls (see platform/menu_renderer.*).
#pragma once
#include <string>
#include <vector>

#include "game/colorf.h"

namespace smw {

struct DrawCmd {
  enum class Type { Rect, Border, VGradient, Text };
  Type type = Type::Rect;
  float x = 0, y = 0, w = 0, h = 0;
  ColorF c;           // fill / text colour / gradient top
  ColorF c2;          // gradient bottom
  std::string text;
  int scale = 1;      // text scale, or border thickness
  bool shadow = false;
};

class DrawList {
 public:
  void clear() { cmds_.clear(); }
  const std::vector<DrawCmd>& cmds() const { return cmds_; }

  void rect(float x, float y, float w, float h, const ColorF& c) {
    DrawCmd d; d.type = DrawCmd::Type::Rect; d.x = x; d.y = y; d.w = w; d.h = h; d.c = c; cmds_.push_back(d);
  }
  void border(float x, float y, float w, float h, int thickness, const ColorF& c) {
    DrawCmd d; d.type = DrawCmd::Type::Border; d.x = x; d.y = y; d.w = w; d.h = h; d.c = c; d.scale = thickness;
    cmds_.push_back(d);
  }
  void vgradient(float x, float y, float w, float h, const ColorF& top, const ColorF& bottom) {
    DrawCmd d; d.type = DrawCmd::Type::VGradient; d.x = x; d.y = y; d.w = w; d.h = h; d.c = top; d.c2 = bottom;
    cmds_.push_back(d);
  }
  void text(float x, float y, int scale, const ColorF& c, const std::string& s, bool shadow = true) {
    DrawCmd d; d.type = DrawCmd::Type::Text; d.x = x; d.y = y; d.scale = scale; d.c = c; d.text = s; d.shadow = shadow;
    cmds_.push_back(d);
  }

 private:
  std::vector<DrawCmd> cmds_;
};

}  // namespace smw
