#include "game/menu.h"

#include <algorithm>
#include <sstream>

#include "game/font5x7.h"

namespace smw {

namespace {

const char* const kAspectNames[] = {"4:3", "16:9", "16:10", "21:9"};
const char* const kPowerupNames[] = {"OFF", "SMALL", "BIG", "CAPE", "FIRE"};

constexpr int kMainRows = 10;
constexpr int kLevelRows = 3;
constexpr int kMusicRows = 4;
constexpr int kMaxLevel = 0x5F;
constexpr int kMaxTrack = 0x7F;
constexpr int kCheatRows = 4;
constexpr int kSettingRows = 9;
constexpr float kToastSeconds = 4.5f;

// Shortens `s` (adding "..") until it fits in maxWidth pixels.
std::string clipText(const TextMetrics& m, const std::string& s, float maxWidth, int scale) {
  if (m.width(s, scale) <= maxWidth) return s;
  std::string t = s;
  while (!t.empty()) {
    t.pop_back();
    if (m.width(t + "..", scale) <= maxWidth) return t + "..";
  }
  return "";
}

std::string hex2(int v) {
  static const char* digits = "0123456789ABCDEF";
  return std::string() + digits[(v >> 4) & 15] + digits[v & 15];
}

ColorF withAlphaScaled(const ColorF& c, float k) { return c.withAlpha(c.a * k); }

}  // namespace

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

AspectPreset MenuSettings::preset() const {
  switch (aspect) {
    case 0: return AspectPreset::Native4x3;
    case 2: return AspectPreset::Wide16x10;
    case 3: return AspectPreset::Ultrawide21x9;
    default: return AspectPreset::Wide16x9;
  }
}

void MenuSettings::setPreset(AspectPreset p) {
  switch (p) {
    case AspectPreset::Native4x3: aspect = 0; break;
    case AspectPreset::Wide16x10: aspect = 2; break;
    case AspectPreset::Ultrawide21x9: aspect = 3; break;
    default: aspect = 1; break;
  }
}

void MenuSettings::applyTo(WidescreenConfig& cfg) const {
  cfg.preset = preset();
  cfg.hudToEdges = hudEdges;
  cfg.squarePixels = squarePixels;
}

std::string MenuSettings::toText() const {
  std::ostringstream o;
  o << "aspect=" << aspect << "\nhud_edges=" << hudEdges << "\nsquare_pixels=" << squarePixels
    << "\nvsync=" << vsync << "\nbfi=" << bfi << "\ninteger_scale=" << integerScale
    << "\nlinear_filter=" << linearFilter << "\ntheme=" << theme << "\n";
  return o.str();
}

MenuSettings MenuSettings::fromText(const std::string& text) {
  MenuSettings s;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = line.substr(0, eq);
    int v = 0;
    try { v = std::stoi(line.substr(eq + 1)); } catch (...) { continue; }
    if (key == "aspect") s.aspect = std::clamp(v, 0, 3);
    else if (key == "hud_edges") s.hudEdges = v != 0;
    else if (key == "square_pixels") s.squarePixels = v != 0;
    else if (key == "vsync") s.vsync = v != 0;
    else if (key == "bfi") s.bfi = v != 0;
    else if (key == "integer_scale") s.integerScale = v != 0;
    else if (key == "linear_filter") s.linearFilter = v != 0;
    else if (key == "theme") s.theme = ((v % themeCount()) + themeCount()) % themeCount();
  }
  return s;
}

// ---------------------------------------------------------------------------
// Rows
// ---------------------------------------------------------------------------

void Menu::open() {
  open_ = true;
  page_ = Page::Main;
  sel_[0] = 0;
  scroll_ = 0;
}

int Menu::rowCount() const {
  switch (page_) {
    case Page::Main: return kMainRows;
    case Page::Achievements: return int(game_.achievements().all().size()) + 1;  // + Back
    case Page::LevelSelect: return kLevelRows;
    case Page::Music: return kMusicRows;
    case Page::Cheats: return kCheatRows;
    case Page::Settings: return kSettingRows;
  }
  return 0;
}

std::string Menu::rowLabel(int i) const {
  static const char* const main[] = {"RESUME", "ACHIEVEMENTS", "LEVEL SELECT", "MUSIC PLAYER", "CHEATS",
                                     "SETTINGS", "SAVE STATE", "LOAD STATE", "RESET", "QUIT"};
  static const char* const level[] = {"LEVEL NUMBER", "WARP TO LEVEL", "BACK"};
  static const char* const music[] = {"TRACK", "PLAY", "STOP (FADE OUT)", "BACK"};
  static const char* const cheats[] = {"INFINITE LIVES", "INVINCIBLE", "LOCK POWER-UP", "BACK"};
  static const char* const settings[] = {"ASPECT RATIO", "STATUS BAR AT EDGES", "PIXEL ASPECT", "VSYNC",
                                         "BLACK FRAME INSERT", "INTEGER SCALING", "SMOOTH SCALING",
                                         "MENU COLORS", "BACK"};
  switch (page_) {
    case Page::Main: return main[i];
    case Page::LevelSelect: return level[i];
    case Page::Music: return music[i];
    case Page::Cheats: return cheats[i];
    case Page::Settings: return settings[i];
    case Page::Achievements: return "BACK";
  }
  return "";
}

std::string Menu::rowValue(int i, bool& toggleOn, bool& hasValue) const {
  hasValue = true;
  toggleOn = false;
  auto flag = [&](bool on) { toggleOn = on; return std::string(on ? "ON" : "OFF"); };
  if (page_ == Page::LevelSelect && i == 0) {
    const std::string name = game_.config().levelName(levelPick_);
    return hex2(levelPick_) + (name.empty() ? "" : " " + name);
  }
  if (page_ == Page::Music && i == 0) {
    const std::string name = game_.config().musicName(musicTrack_);
    return hex2(musicTrack_) + (name.empty() ? "" : " " + name);
  }
  if (page_ == Page::Cheats) {
    const Cheats& c = const_cast<Game&>(game_).cheats();
    if (i == 0) return flag(c.infiniteLives);
    if (i == 1) return flag(c.invincible);
    if (i == 2) { toggleOn = c.forcePowerup >= 0; return kPowerupNames[c.forcePowerup + 1]; }
  } else if (page_ == Page::Settings) {
    switch (i) {
      case 0: return kAspectNames[settings_.aspect];
      case 1: return flag(settings_.hudEdges);
      case 2: return settings_.squarePixels ? "1:1" : "8:7";
      case 3: return flag(settings_.vsync);
      case 4: return flag(settings_.bfi);
      case 5: return flag(settings_.integerScale);
      case 6: return flag(settings_.linearFilter);
      case 7: return theme().name;
      default: break;
    }
  }
  hasValue = false;
  return "";
}

MenuAction Menu::change(int i, int dir) {
  if (page_ == Page::LevelSelect && i == 0) {
    levelPick_ = (levelPick_ - 1 + dir + kMaxLevel) % kMaxLevel + 1;  // wraps within 1..kMaxLevel
    return MenuAction::None;
  }
  if (page_ == Page::Music && i == 0) {
    musicTrack_ = (musicTrack_ - 1 + dir + kMaxTrack) % kMaxTrack + 1;  // wraps within 1..kMaxTrack
    return MenuAction::None;
  }
  if (page_ == Page::Cheats) {
    Cheats& c = game_.cheats();
    if (i == 0) c.infiniteLives = !c.infiniteLives;
    else if (i == 1) c.invincible = !c.invincible;
    else if (i == 2) c.forcePowerup = ((c.forcePowerup + 1 + dir + 5) % 5) - 1;
    else return MenuAction::None;
    return MenuAction::CheatsChanged;
  }
  if (page_ == Page::Settings) {
    switch (i) {
      case 0: settings_.aspect = (settings_.aspect + dir + 4) % 4; break;
      case 1: settings_.hudEdges = !settings_.hudEdges; break;
      case 2: settings_.squarePixels = !settings_.squarePixels; break;
      case 3: settings_.vsync = !settings_.vsync; break;
      case 4: settings_.bfi = !settings_.bfi; break;
      case 5: settings_.integerScale = !settings_.integerScale; break;
      case 6: settings_.linearFilter = !settings_.linearFilter; break;
      case 7: settings_.theme = (settings_.theme + dir + themeCount()) % themeCount(); break;
      default: return MenuAction::None;
    }
    return MenuAction::SettingsChanged;
  }
  return MenuAction::None;
}

MenuAction Menu::back() {
  if (page_ != Page::Main) {
    page_ = Page::Main;
    return MenuAction::None;
  }
  close();
  return MenuAction::Resume;
}

MenuAction Menu::activate(int i) {
  switch (page_) {
    case Page::Main:
      switch (i) {
        case 0: close(); return MenuAction::Resume;
        case 1: page_ = Page::Achievements; sel_[int(page_)] = 0; scroll_ = 0; return MenuAction::None;
        case 2: page_ = Page::LevelSelect; return MenuAction::None;
        case 3: page_ = Page::Music; return MenuAction::None;
        case 4: page_ = Page::Cheats; return MenuAction::None;
        case 5: page_ = Page::Settings; return MenuAction::None;
        case 6: return MenuAction::SaveState;
        case 7: return MenuAction::LoadState;
        case 8: return MenuAction::Reset;
        default: return MenuAction::Quit;
      }
    case Page::Achievements:
      return (i == rowCount() - 1) ? back() : MenuAction::None;
    case Page::LevelSelect:
      if (i == 0) return change(0, +1);
      return (i == 1) ? MenuAction::WarpLevel : back();
    case Page::Music:
      if (i == 0) return change(0, +1);
      if (i == 1) return MenuAction::MusicPlay;
      return (i == 2) ? MenuAction::MusicStop : back();
    case Page::Cheats:
      return (i == kCheatRows - 1) ? back() : change(i, +1);
    case Page::Settings:
      return (i == kSettingRows - 1) ? back() : change(i, +1);
  }
  return MenuAction::None;
}

MenuAction Menu::handle(MenuKey key) {
  if (!open_) return MenuAction::None;
  int& s = sel_[int(page_)];
  const int n = rowCount();
  switch (key) {
    case MenuKey::Up: s = (s + n - 1) % n; return MenuAction::None;
    case MenuKey::Down: s = (s + 1) % n; return MenuAction::None;
    case MenuKey::Left: return change(s, -1);
    case MenuKey::Right: return change(s, +1);
    case MenuKey::Accept: return activate(s);
    case MenuKey::Back: return back();
  }
  return MenuAction::None;
}

MenuAction Menu::pointer(float x, float y) {
  if (!open_) return MenuAction::None;
  if (!panel_.contains(x, y)) return back();
  for (size_t k = 0; k < rowRects_.size(); k++) {
    if (rowRects_[k].contains(x, y)) {
      sel_[int(page_)] = rowIndex_[k];
      return activate(rowIndex_[k]);
    }
  }
  return MenuAction::None;
}

void Menu::update(float seconds) {
  for (Toast& t : toasts_) t.remaining -= seconds;
  toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [](const Toast& t) { return t.remaining <= 0; }),
                toasts_.end());
}

void Menu::notifyAchievement(const Achievement& a) {
  toasts_.push_back({a.title, a.description, kToastSeconds});
  if (toasts_.size() > 4) toasts_.erase(toasts_.begin());
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

void Menu::draw(DrawList& out, int w, int h) {
  rowRects_.clear();
  rowIndex_.clear();
  if (open_) drawPanel(out, w, h);
  drawToasts(out, w, h);
}

void Menu::drawPanel(DrawList& d, int w, int h) {
  const Theme& t = theme();
  const AchievementSet& ach = game_.achievements();
  const bool achPage = page_ == Page::Achievements;

  const int scale = std::max(1, h / 180);
  const TextMetrics& m = *metrics_;
  const float cw = float(kGlyphW * scale), ch = m.lineHeight(scale);  // cw: layout unit for panel width
  const float pad = float(4 * scale);
  const float rowH = achPage ? 2 * ch + 5 * scale : ch + 4 * scale;
  const float headerH = ch + 8 * scale;
  const int cols = achPage ? 40 : 32;
  const float pw = std::min(float(w) - 2 * pad, cols * cw + 2 * pad);

  const int n = rowCount();
  const int maxRows = std::max(1, int((float(h) * 0.9f - headerH - 2 * pad) / rowH));
  const int visible = std::min(n, maxRows);
  const float ph = headerH + 2 * pad + visible * rowH;
  const float px = (float(w) - pw) / 2, py = (float(h) - ph) / 2;
  panel_ = {px, py, pw, ph};

  int& sel = sel_[int(page_)];
  if (sel < scroll_) scroll_ = sel;
  if (sel >= scroll_ + visible) scroll_ = sel - visible + 1;
  scroll_ = std::clamp(scroll_, 0, std::max(0, n - visible));

  d.rect(0, 0, float(w), float(h), t.dim);
  d.rect(px + 3.0f * scale, py + 3.0f * scale, pw, ph, ColorF(0, 0, 0, 0.35f));
  d.rect(px, py, pw, ph, t.panel);
  d.vgradient(px, py, pw, headerH, t.headerTop, t.headerBottom);
  d.border(px, py, pw, ph, std::max(1, scale), t.panelBorder);

  std::string title;
  switch (page_) {
    case Page::Main: title = "SUPER MARIO WORLD"; break;
    case Page::Achievements:
      title = "ACHIEVEMENTS " + std::to_string(ach.unlockedCount()) + "/" + std::to_string(ach.all().size()) + "  " +
              std::to_string(ach.earnedPoints()) + "/" + std::to_string(ach.totalPoints()) + "PTS";
      break;
    case Page::LevelSelect: title = "LEVEL SELECT"; break;
    case Page::Music: title = "MUSIC PLAYER"; break;
    case Page::Cheats: title = "CHEATS"; break;
    case Page::Settings: title = "SETTINGS"; break;
  }
  title = clipText(m, title, pw - 2 * pad, scale);
  d.text(px + (pw - m.width(title, scale)) / 2, py + (headerH - ch) / 2, scale, t.title, title);

  for (int r = 0; r < visible; r++) {
    const int idx = scroll_ + r;
    const float y = py + headerH + pad + r * rowH;
    const Rect rect{px + pad, y, pw - 2 * pad, rowH};
    rowRects_.push_back(rect);
    rowIndex_.push_back(idx);

    const bool selected = idx == sel;
    if (selected) d.rect(rect.x, rect.y, rect.w, rect.h, t.highlight);
    const ColorF fg = selected ? t.highlightText : t.text;
    const float tx = rect.x + 3.0f * scale;

    const bool isAchievement = achPage && idx < n - 1;
    if (isAchievement) {
      const Achievement& a = ach.all()[size_t(idx)];
      const float icon = rowH - 4.0f * scale;
      const float ix = rect.x + 2.0f * scale, iy = rect.y + 2.0f * scale;
      const ColorF base = a.unlocked ? t.accent : t.locked;
      d.rect(ix, iy, icon, icon, base);
      d.rect(ix + 2.0f * scale, iy + 2.0f * scale, icon - 4.0f * scale, icon - 4.0f * scale, base.scaled(0.7f));
      const std::string mark = a.unlocked ? "*" : "?";
      d.text(ix + (icon - cw) / 2, iy + (icon - ch) / 2, scale, selected ? t.highlightText : t.title, mark, false);

      const std::string pts = std::to_string(a.points) + "PTS";
      const float textX = ix + icon + 3.0f * scale;
      const float availW = rect.x + rect.w - textX - 3.0f * scale;
      const ColorF titleColor = a.unlocked ? (selected ? t.highlightText : t.good) : fg;
      d.text(textX, rect.y + 2.0f * scale, scale, titleColor, clipText(m, a.title, availW - m.width(pts, scale) - cw, scale), false);
      d.text(rect.x + rect.w - m.width(pts, scale) - 3.0f * scale, rect.y + 2.0f * scale, scale,
             selected ? t.highlightText : t.accent, pts, false);
      d.text(textX, rect.y + 3.0f * scale + ch, scale, selected ? withAlphaScaled(t.highlightText, 0.8f) : t.textDim,
             clipText(m, a.description, availW, scale), false);
      continue;
    }

    const float ty = rect.y + (rowH - ch) / 2;
    d.text(tx, ty, scale, fg, rowLabel(idx), false);
    bool on = false, has = false;
    std::string value = rowValue(idx, on, has);
    if (has) {
      if (selected) value = "< " + value + " >";
      const ColorF vc = selected ? t.highlightText : (on ? t.good : t.textDim);
      d.text(rect.x + rect.w - m.width(value, scale) - 3.0f * scale, ty, scale, vc, value, false);
    }
  }

  if (scroll_ > 0) d.text(px + pw - cw - pad, py + (headerH - ch) / 2, scale, t.title, "^", false);
  if (scroll_ + visible < n) d.text(px + pw - cw - pad, py + ph - ch - 2.0f * scale, scale, t.accent, "v", false);

  const std::string hint = "ENTER SELECT   ESC BACK";
  if (m.width(hint, scale) < float(w) - 2 * pad)
    d.text((float(w) - m.width(hint, scale)) / 2, float(h) - ch - pad, scale, t.textDim, hint);
}

void Menu::drawToasts(DrawList& d, int w, int h) {
  if (toasts_.empty()) return;
  const Theme& t = theme();
  const int scale = std::max(1, h / 180);
  const TextMetrics& m = *metrics_;
  const float cw = float(kGlyphW * scale), ch = m.lineHeight(scale);
  const float pad = float(4 * scale);
  const float tw = std::min(float(w) - 2 * pad, 34 * cw + 2 * pad);
  const float th = 3 * ch + 4 * pad;
  const float maxW = tw - 2 * pad;

  float y = pad;
  for (const Toast& toast : toasts_) {
    const float fade = std::min(1.0f, toast.remaining / 0.5f);
    const float x = float(w) - tw - pad;
    d.rect(x, y, tw, th, withAlphaScaled(t.toast, fade));
    d.border(x, y, tw, th, std::max(1, scale), withAlphaScaled(t.accent, fade));
    d.text(x + pad, y + pad, scale, withAlphaScaled(t.accent, fade), "ACHIEVEMENT UNLOCKED!", false);
    d.text(x + pad, y + pad + ch + pad / 2, scale, withAlphaScaled(t.text, fade), clipText(m, toast.title, maxW, scale), false);
    d.text(x + pad, y + pad + 2 * ch + pad, scale, withAlphaScaled(t.textDim, fade), clipText(m, toast.text, maxW, scale), false);
    y += th + pad;
  }
}

}  // namespace smw
