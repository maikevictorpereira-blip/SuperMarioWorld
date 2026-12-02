// Host-side tests for ColorF, the built-in font, themes, settings and the menu.
#include <cstdio>
#include <string>

#include "game/colorf.h"
#include "game/font5x7.h"
#include "game/menu.h"
#include "game/theme.h"

using namespace smw;

static int failures = 0;
static void check(bool ok, const char* what) {
  std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}

static bool hasText(const DrawList& d, const std::string& needle) {
  for (const DrawCmd& c : d.cmds())
    if (c.type == DrawCmd::Type::Text && c.text.find(needle) != std::string::npos) return true;
  return false;
}

int main() {
  std::printf("Menu / ColorF / theme test\n");

  // ColorF
  const ColorF red = ColorF::rgb8(255, 0, 0);
  check(red.r8() == 255 && red.g8() == 0 && red.toRgba8() == 0xFF0000FFu, "ColorF rgb8 -> RGBA8");
  check(ColorF::hex(0x58A0F8).b8() == 0xF8, "ColorF hex");
  check(ColorF::fromBgr555(0x001F).r8() == 255 && ColorF::fromBgr555(0x7C00).b8() == 255, "ColorF from SNES BGR555");
  check(ColorF::rgb8(248, 0, 0).toBgr555() == 0x001F, "ColorF -> BGR555 round trip");
  check(ColorF(0, 0, 0).mix(ColorF(1, 1, 1), 0.5f).r8() == 128, "ColorF mix");
  check(ColorF(0.5f, 0.5f, 0.5f).scaled(3.0f).r8() == 255, "ColorF scaled clamps");

  // Themes
  check(themeCount() >= 4 && std::string(themeAt(0).name) == "MARIO" && &themeAt(themeCount()) == &themeAt(0),
        "themes exist and index wraps");

  // Font
  check(textWidth("ABC", 2) == 3 * kGlyphW * 2, "text width");
  check(glyphPixel('A', 2, 0) && !glyphPixel('A', 0, 0) && glyphPixel('g', 1, 7), "glyph pixels (incl. descender row)");

  // Settings round trip
  MenuSettings s;
  s.aspect = 3; s.hudEdges = false; s.bfi = true; s.theme = 2;
  const MenuSettings r = MenuSettings::fromText(s.toText());
  check(r.aspect == 3 && !r.hudEdges && r.bfi && r.theme == 2 && r.vsync, "settings text round trip");
  check(MenuSettings::fromText("aspect=99\nfoo\ntheme=x\n").aspect == 3, "settings parser clamps and ignores junk");

  // Menu navigation (the game need not be loaded). Main rows: 0 RESUME 1 ACHIEVEMENTS 2 LEVEL SELECT
  // 3 MUSIC PLAYER 4 CHEATS 5 SETTINGS 6 SAVE 7 LOAD 8 RESET 9 QUIT.
  Game game;
  Menu menu(game);
  auto openRow = [&](int row) {  // reopen at the main page and enter a row
    menu.close();
    menu.open();
    for (int i = 0; i < row; i++) menu.handle(MenuKey::Down);
    return menu.handle(MenuKey::Accept);
  };
  DrawList d;
  check(!menu.isOpen(), "menu starts closed");
  menu.open();
  menu.draw(d, 1280, 720);
  check(menu.isOpen() && hasText(d, "SUPER MARIO WORLD") && hasText(d, "LEVEL SELECT") && hasText(d, "MUSIC PLAYER") &&
            hasText(d, "QUIT"),
        "main page draws title and items");

  openRow(1);
  d.clear(); menu.draw(d, 1280, 720);
  check(hasText(d, "0/13") && hasText(d, "First Steps"), "achievements page lists the set with progress");
  menu.handle(MenuKey::Back);
  d.clear(); menu.draw(d, 1280, 720);
  check(hasText(d, "SUPER MARIO WORLD"), "Back returns to the main page");

  // Level select
  openRow(2);
  d.clear(); menu.draw(d, 1280, 720);
  check(hasText(d, "LEVEL SELECT") && hasText(d, "WARP TO LEVEL") && menu.levelPick() == 1, "level select page");
  menu.handle(MenuKey::Right); menu.handle(MenuKey::Right);
  check(menu.levelPick() == 3, "Right steps the level number");
  menu.handle(MenuKey::Left); menu.handle(MenuKey::Left); menu.handle(MenuKey::Left);
  check(menu.levelPick() == 0x5F, "level number wraps below 1");
  menu.handle(MenuKey::Down);
  check(menu.handle(MenuKey::Accept) == MenuAction::WarpLevel, "WARP TO LEVEL asks the frontend to warp");

  // Music player
  openRow(3);
  check(menu.musicPageActive(), "music page asks the frontend to keep the sound chip running");
  menu.handle(MenuKey::Right);
  check(menu.musicTrack() == 2, "Right steps the track");
  menu.handle(MenuKey::Down);
  check(menu.handle(MenuKey::Accept) == MenuAction::MusicPlay, "PLAY sends MusicPlay");
  menu.handle(MenuKey::Down);
  check(menu.handle(MenuKey::Accept) == MenuAction::MusicStop, "STOP sends MusicStop");
  menu.handle(MenuKey::Back);
  check(!menu.musicPageActive(), "leaving the music page stops sound-chip-only mode");

  // Settings page
  openRow(5);
  check(menu.handle(MenuKey::Right) == MenuAction::SettingsChanged && menu.settings().aspect == 2,
        "Right on ASPECT RATIO -> 16:10, reports SettingsChanged");
  for (int i = 0; i < 7; i++) menu.handle(MenuKey::Down);  // MENU COLORS
  check(menu.handle(MenuKey::Accept) == MenuAction::SettingsChanged && menu.settings().theme == 1,
        "Accept on MENU COLORS cycles the theme");
  d.clear(); menu.draw(d, 1280, 720);
  check(menu.theme().panel == themeAt(1).panel && d.cmds()[2].c == themeAt(1).panel, "draw list uses the selected theme's ColorF");

  // Cheats page
  openRow(4);
  check(menu.handle(MenuKey::Accept) == MenuAction::CheatsChanged && game.cheats().infiniteLives,
        "toggling a cheat updates the game");

  // Pointer hit-testing
  menu.handle(MenuKey::Back);
  d.clear(); menu.draw(d, 1280, 720);
  check(menu.pointer(1.0f, 1.0f) == MenuAction::Resume && !menu.isOpen(), "tapping outside the panel closes the menu");

  // Custom text metrics (e.g. a proportional system font) drive the layout.
  struct Narrow : TextMetrics {
    float width(const std::string& t, int) const override { return float(t.size()); }  // 1 px per character
    float lineHeight(int) const override { return 8.0f; }
  } narrow;
  Menu fresh(game);
  fresh.setTextMetrics(&narrow);
  fresh.open();
  fresh.handle(MenuKey::Down); fresh.handle(MenuKey::Accept);  // achievements page
  d.clear(); fresh.draw(d, 1280, 720);
  check(hasText(d, "Start playing a level.") && !hasText(d, ".."), "narrow metrics: long text is not clipped");

  // Toasts
  Achievement a; a.title = "Goal!"; a.description = "Reach the end."; a.points = 15;
  menu.notifyAchievement(a);
  d.clear(); menu.draw(d, 1280, 720);
  check(hasText(d, "ACHIEVEMENT UNLOCKED!") && hasText(d, "Goal!"), "unlock pop-up is drawn even with the menu closed");
  menu.update(10.0f);
  d.clear(); menu.draw(d, 1280, 720);
  check(d.cmds().empty(), "pop-up expires");

  std::printf(failures ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", failures);
  return failures ? 1 : 0;
}
