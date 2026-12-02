// menu.h - in-game menu for the SMW port: main page, achievements, cheats and
// settings, coloured by a ColorF theme. SDL-free: input comes in as MenuKey
// events or pointer positions, output goes out as a DrawList.
#pragma once
#include <string>
#include <vector>

#include "game/draw_list.h"
#include "game/smw.h"
#include "game/text_metrics.h"
#include "game/theme.h"

namespace smw {

enum class MenuKey { Up, Down, Left, Right, Accept, Back };

// What the frontend must do after a menu input.
enum class MenuAction { None, Resume, SaveState, LoadState, Reset, Quit, SettingsChanged, CheatsChanged, WarpLevel, MusicPlay, MusicStop };

struct MenuSettings {
  int aspect = 1;  // 0 = 4:3, 1 = 16:9, 2 = 16:10, 3 = 21:9
  bool hudEdges = true;
  bool squarePixels = false;
  bool vsync = true;
  bool bfi = false;
  bool integerScale = false;
  bool linearFilter = false;
  int theme = 0;

  AspectPreset preset() const;
  void setPreset(AspectPreset p);
  void applyTo(WidescreenConfig& cfg) const;

  std::string toText() const;                       // "key=value" lines
  static MenuSettings fromText(const std::string&);  // unknown / missing keys keep defaults
};

class Menu {
 public:
  explicit Menu(Game& game) : game_(game) {}

  bool isOpen() const { return open_; }
  void open();
  void close() { open_ = false; }
  void toggle() { open_ ? close() : open(); }

  // Level select / music player state.
  int levelPick() const { return levelPick_; }
  int musicTrack() const { return musicTrack_; }
  bool musicPageActive() const { return open_ && page_ == Page::Music; }  // frontend runs the sound chip only

  MenuAction handle(MenuKey key);
  // Click / tap in output pixels (uses the layout of the last draw()).
  MenuAction pointer(float x, float y);

  // Advances toast timers.
  void update(float seconds);
  void notifyAchievement(const Achievement& a);

  // Builds the menu (if open) and any achievement pop-ups for a w x h output.
  void draw(DrawList& out, int w, int h);

  // Text measuring for layout; the pointer must outlive the menu. nullptr restores the built-in font.
  void setTextMetrics(const TextMetrics* m) { metrics_ = m ? m : &defaultMetrics(); }

  MenuSettings& settings() { return settings_; }
  const MenuSettings& settings() const { return settings_; }
  const Theme& theme() const { return themeAt(settings_.theme); }

 private:
public:
  enum class Page { Main = 0, Achievements, LevelSelect, Music, Cheats, Settings };
 private:
  struct Toast { std::string title, text; float remaining; };
  struct Rect { float x = 0, y = 0, w = 0, h = 0; bool contains(float px, float py) const {
    return px >= x && px < x + w && py >= y && py < y + h; } };

  int rowCount() const;
  std::string rowLabel(int i) const;
  std::string rowValue(int i, bool& isToggleOn, bool& hasValue) const;
  MenuAction activate(int i);
  MenuAction change(int i, int dir);
  MenuAction back();

  void drawPanel(DrawList& d, int w, int h);
  void drawToasts(DrawList& d, int w, int h);

  Game& game_;
  const TextMetrics* metrics_ = &defaultMetrics();
  MenuSettings settings_;
  bool open_ = false;
  Page page_ = Page::Main;
  int sel_[6] = {0, 0, 0, 0, 0, 0};
  int levelPick_ = 1;
  int musicTrack_ = 1;
  int scroll_ = 0;
  std::vector<Toast> toasts_;
  std::vector<Rect> rowRects_;  // screen rects of the visible rows (index -> row)
  std::vector<int> rowIndex_;   // row index for each rect
  Rect panel_;
};

}  // namespace smw
