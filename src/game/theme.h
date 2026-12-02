// theme.h - menu colour themes in the style of Super Mario World, all built from ColorF.
#pragma once
#include "game/colorf.h"

namespace smw {

struct Theme {
  const char* name;
  ColorF dim;            // full-screen overlay behind the menu
  ColorF panel;          // menu panel background
  ColorF panelBorder;
  ColorF headerTop;      // header bar gradient
  ColorF headerBottom;
  ColorF title;          // header text
  ColorF text;
  ColorF textDim;        // descriptions, disabled values
  ColorF highlight;      // selected row bar
  ColorF highlightText;  // text on the selected row
  ColorF accent;         // coins, points, "achievement unlocked"
  ColorF good;           // ON / unlocked
  ColorF locked;         // locked achievement icon
  ColorF toast;          // achievement pop-up background
};

int themeCount();
const Theme& themeAt(int index);  // index wraps around

}  // namespace smw
