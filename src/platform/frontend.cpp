#include "platform/frontend.h"

#ifdef _WIN32
#include <direct.h>
#define SMW_MKDIR(path) _mkdir(path)
#else
#include <sys/stat.h>
#define SMW_MKDIR(path) mkdir(path, 0755)
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace smwplat {

namespace {

// One NTSC frame: 1364 * 262 master cycles at 21.477272 MHz.
constexpr double kFramePeriod = 1.0 / 60.0988;
constexpr int kMaxCatchUpFrames = 4;

std::vector<uint8_t> readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool writeFile(const std::string& path, const uint8_t* data, size_t size) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(reinterpret_cast<const char*>(data), std::streamsize(size));
  return bool(f);
}

void makeDirs(const std::string& path) {
  for (size_t i = 1; i <= path.size(); i++)
    if (i == path.size() || path[i] == '/' || path[i] == '\\') SMW_MKDIR(path.substr(0, i).c_str());
}

}  // namespace

// ---------------------------------------------------------------------------
// Setup / teardown
// ---------------------------------------------------------------------------

std::string Frontend::basePath(const char* ext) const {
  std::string stem = cfg_.romPath;
  const size_t slash = stem.find_last_of("/\\");
  const std::string dir = (slash == std::string::npos) ? "" : stem.substr(0, slash + 1);
  std::string name = (slash == std::string::npos) ? stem : stem.substr(slash + 1);
  const size_t dot = name.find_last_of('.');
  if (dot != std::string::npos) name = name.substr(0, dot);
  return (cfg_.dataDir.empty() ? dir : cfg_.dataDir + "/") + name + ext;
}

bool Frontend::init(const FrontendConfig& cfg) {
  cfg_ = cfg;

  const std::vector<uint8_t> rom = readFile(cfg_.romPath);
  if (rom.empty()) { error_ = "Cannot read ROM: " + cfg_.romPath; return false; }
  game_.setWidescreen(cfg_.widescreen);
  if (!game_.loadRom(rom)) { error_ = game_.message(); return false; }
  if (!cfg_.allStarsPath.empty()) {
    const std::vector<uint8_t> as = readFile(cfg_.allStarsPath);
    if (!as.empty()) game_.loadAllStars(as);
  }

  if (!cfg_.dataDir.empty()) makeDirs(cfg_.dataDir);
  snes::Snes& console = game_.console();
  if (console.sramSize()) {
    const std::vector<uint8_t> sram = readFile(basePath(".srm"));
    if (sram.size() == console.sramSize()) std::memcpy(console.sram(), sram.data(), sram.size());
    lastSram_.assign(console.sram(), console.sram() + console.sramSize());
  }

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
    error_ = std::string("SDL_Init failed: ") + SDL_GetError();
    return false;
  }
  sdlStarted_ = true;

  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, cfg_.linearFilter ? "1" : "0");
  Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
  if (cfg_.fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
  fullscreen_ = cfg_.fullscreen;
  window_ = SDL_CreateWindow(cfg_.windowTitle.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, flags);
  if (!window_) { error_ = std::string("SDL_CreateWindow failed: ") + SDL_GetError(); return false; }

  renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | (cfg_.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
  if (!renderer_) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
  if (!renderer_) { error_ = std::string("SDL_CreateRenderer failed: ") + SDL_GetError(); return false; }
  updateRefreshRate();

  SDL_AudioSpec want;
  SDL_zero(want);
  want.freq = snes::kAudioRate;
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 512;
  SDL_AudioSpec have;
  audio_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (audio_) SDL_PauseAudioDevice(audio_, 0);  // no audio device is not fatal

  for (int i = 0; i < SDL_NumJoysticks(); i++) openController(i);

  // Settings: command-line values are the defaults; a saved settings file overrides them.
  smw::MenuSettings& st = menu_.settings();
  st.setPreset(cfg_.widescreen.preset);
  st.hudEdges = cfg_.widescreen.hudToEdges;
  st.squarePixels = cfg_.widescreen.squarePixels;
  st.vsync = cfg_.vsync;
  st.bfi = cfg_.bfi;
  st.integerScale = cfg_.integerScale;
  st.linearFilter = cfg_.linearFilter;
  const std::vector<uint8_t> saved = readFile(settingsPath());
  if (!saved.empty()) st = smw::MenuSettings::fromText(std::string(saved.begin(), saved.end()));
  applySettings(false);

  {
    const std::string cfgPath = (cfg_.dataDir.empty() ? settingsPath().substr(0, settingsPath().size() - 12)
                                                      : cfg_.dataDir + "/") + "smw_config.txt";
    const std::vector<uint8_t> text = readFile(cfgPath);
    if (!text.empty()) game_.setConfig(smw::SmwConfig::fromText(std::string(text.begin(), text.end())));
  }

  loadAchievements();
  game_.achievements().setCallback([this](const smw::Achievement& a) {
    menu_.notifyAchievement(a);
    achDirty_ = true;
  });
  if (textBackend_) {
    menu_.setTextMetrics(textBackend_);
    menuRenderer_.setTextBackend(textBackend_);
  }
  menuRenderer_.init(renderer_);
  return true;
}

void Frontend::shutdown() {
  if (!sdlStarted_) return;
  if (game_.ready()) { saveSram(); saveAchievements(); }
  for (SDL_GameController* p : pads_) SDL_GameControllerClose(p);
  pads_.clear();
  if (audio_) { SDL_CloseAudioDevice(audio_); audio_ = 0; }
  menuRenderer_.destroy();
  if (texture_) { SDL_DestroyTexture(texture_); texture_ = nullptr; }
  if (renderer_) { SDL_DestroyRenderer(renderer_); renderer_ = nullptr; }
  if (window_) { SDL_DestroyWindow(window_); window_ = nullptr; }
  SDL_Quit();
  sdlStarted_ = false;
}

void Frontend::updateRefreshRate() {
  SDL_DisplayMode mode;
  const int display = window_ ? SDL_GetWindowDisplayIndex(window_) : 0;
  refreshRate_ = (display >= 0 && SDL_GetCurrentDisplayMode(display, &mode) == 0 && mode.refresh_rate > 0)
                     ? mode.refresh_rate
                     : 60;
}

void Frontend::openController(int index) {
  if (!SDL_IsGameController(index) || pads_.size() >= 4) return;
  if (SDL_GameController* pad = SDL_GameControllerOpen(index)) pads_.push_back(pad);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

uint16_t Frontend::keyboardButtons() const {
  const Uint8* k = SDL_GetKeyboardState(nullptr);
  uint16_t v = 0;
  if (k[SDL_SCANCODE_Z]) v |= snes::BTN_B;
  if (k[SDL_SCANCODE_X]) v |= snes::BTN_A;
  if (k[SDL_SCANCODE_A]) v |= snes::BTN_Y;
  if (k[SDL_SCANCODE_S]) v |= snes::BTN_X;
  if (k[SDL_SCANCODE_Q]) v |= snes::BTN_L;
  if (k[SDL_SCANCODE_W]) v |= snes::BTN_R;
  if (k[SDL_SCANCODE_RETURN]) v |= snes::BTN_START;
  if (k[SDL_SCANCODE_RSHIFT]) v |= snes::BTN_SELECT;
  if (k[SDL_SCANCODE_UP]) v |= snes::BTN_UP;
  if (k[SDL_SCANCODE_DOWN]) v |= snes::BTN_DOWN;
  if (k[SDL_SCANCODE_LEFT]) v |= snes::BTN_LEFT;
  if (k[SDL_SCANCODE_RIGHT]) v |= snes::BTN_RIGHT;
  return v;
}

uint16_t Frontend::controllerButtons(SDL_GameController* pad) const {
  auto down = [&](SDL_GameControllerButton b) { return SDL_GameControllerGetButton(pad, b) != 0; };
  uint16_t v = 0;
  // SDL names buttons by position; the SNES pad is rotated: south = B, east = A.
  if (down(SDL_CONTROLLER_BUTTON_A)) v |= snes::BTN_B;
  if (down(SDL_CONTROLLER_BUTTON_B)) v |= snes::BTN_A;
  if (down(SDL_CONTROLLER_BUTTON_X)) v |= snes::BTN_Y;
  if (down(SDL_CONTROLLER_BUTTON_Y)) v |= snes::BTN_X;
  if (down(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) v |= snes::BTN_L;
  if (down(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) v |= snes::BTN_R;
  if (down(SDL_CONTROLLER_BUTTON_BACK)) v |= snes::BTN_SELECT;
  if (down(SDL_CONTROLLER_BUTTON_START)) v |= snes::BTN_START;
  if (down(SDL_CONTROLLER_BUTTON_DPAD_UP)) v |= snes::BTN_UP;
  if (down(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) v |= snes::BTN_DOWN;
  if (down(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) v |= snes::BTN_LEFT;
  if (down(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) v |= snes::BTN_RIGHT;
  const int ax = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
  const int ay = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
  if (ax < -16000) v |= snes::BTN_LEFT;
  if (ax > 16000) v |= snes::BTN_RIGHT;
  if (ay < -16000) v |= snes::BTN_UP;
  if (ay > 16000) v |= snes::BTN_DOWN;
  return v;
}

void Frontend::menuKey(smw::MenuKey key) { applyMenuAction(menu_.handle(key)); }

void Frontend::openMenu() {
  menu_.open();
  if (audio_) SDL_ClearQueuedAudio(audio_);
}

void Frontend::handleKey(SDL_Keycode key) {
  if (menu_.isOpen()) {
    switch (key) {
      case SDLK_UP: menuKey(smw::MenuKey::Up); break;
      case SDLK_DOWN: menuKey(smw::MenuKey::Down); break;
      case SDLK_LEFT: menuKey(smw::MenuKey::Left); break;
      case SDLK_RIGHT: menuKey(smw::MenuKey::Right); break;
      case SDLK_RETURN:
      case SDLK_KP_ENTER:
      case SDLK_SPACE: menuKey(smw::MenuKey::Accept); break;
      case SDLK_ESCAPE:
      case SDLK_BACKSPACE:
      case SDLK_AC_BACK:
      case SDLK_F1: menuKey(smw::MenuKey::Back); break;
      default: break;
    }
    return;
  }

  smw::MenuSettings& st = menu_.settings();
  static const char* const aspectNames[] = {"4:3", "16:9", "16:10", "21:9"};
  switch (key) {
    case SDLK_ESCAPE:
    case SDLK_AC_BACK:
    case SDLK_F1: openMenu(); break;
    case SDLK_F5: saveStateFile(); break;
    case SDLK_F7: loadStateFile(); break;
    case SDLK_F2:
      st.aspect = (st.aspect + 1) % 4;
      applySettings(true);
      toast(std::string("Aspect ratio ") + aspectNames[st.aspect]);
      break;
    case SDLK_F3:
      st.hudEdges = !st.hudEdges;
      applySettings(true);
      toast(st.hudEdges ? "Status bar: screen edges" : "Status bar: centred");
      break;
    case SDLK_F4:
      st.integerScale = !st.integerScale;
      applySettings(true);
      toast(st.integerScale ? "Integer scaling on" : "Integer scaling off");
      break;
    case SDLK_F6:
      st.bfi = !st.bfi;
      applySettings(true);
      toast(!st.bfi ? "Black frame insertion off"
                    : (refreshRate_ >= 110 ? "Black frame insertion on" : "BFI needs a 110 Hz+ display"));
      break;
    case SDLK_F11:
      fullscreen_ = !fullscreen_;
      SDL_SetWindowFullscreen(window_, fullscreen_ ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
      updateRefreshRate();
      break;
    default: break;
  }
}

void Frontend::handleEvents() {
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
    int ow = 0, oh = 0;
    SDL_GetRendererOutputSize(renderer_, &ow, &oh);
    for (InputOverlay* o : overlays_) o->handleEvent(e, ow, oh);

    switch (e.type) {
      case SDL_QUIT: running_ = false; break;
      case SDL_KEYDOWN:
        if (!e.key.repeat) handleKey(e.key.keysym.sym);
        break;
      case SDL_MOUSEBUTTONDOWN:
        if (menu_.isOpen() && e.button.button == SDL_BUTTON_LEFT) {
          int ww = 0, wh = 0;
          SDL_GetWindowSize(window_, &ww, &wh);
          const float sx = ww > 0 ? float(ow) / float(ww) : 1.0f, sy = wh > 0 ? float(oh) / float(wh) : 1.0f;
          applyMenuAction(menu_.pointer(float(e.button.x) * sx, float(e.button.y) * sy));
        }
        break;
      case SDL_CONTROLLERBUTTONDOWN: {
        const Uint8 b = e.cbutton.button;
        if (menu_.isOpen()) {
          if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) menuKey(smw::MenuKey::Up);
          else if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) menuKey(smw::MenuKey::Down);
          else if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT) menuKey(smw::MenuKey::Left);
          else if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) menuKey(smw::MenuKey::Right);
          else if (b == SDL_CONTROLLER_BUTTON_A) menuKey(smw::MenuKey::Accept);
          else if (b == SDL_CONTROLLER_BUTTON_B || b == SDL_CONTROLLER_BUTTON_START) menuKey(smw::MenuKey::Back);
        } else if (b == SDL_CONTROLLER_BUTTON_GUIDE) {
          openMenu();
        } else if (b == SDL_CONTROLLER_BUTTON_START || b == SDL_CONTROLLER_BUTTON_BACK) {
          // Select + Start together opens the menu (Start alone is the game's pause button).
          SDL_GameController* pad = SDL_GameControllerFromInstanceID(e.cbutton.which);
          if (pad && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START) &&
              SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK))
            openMenu();
        }
        break;
      }
      case SDL_CONTROLLERDEVICEADDED: openController(e.cdevice.which); break;
      case SDL_CONTROLLERDEVICEREMOVED:
        for (size_t i = 0; i < pads_.size(); i++) {
          if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads_[i])) == e.cdevice.which) {
            SDL_GameControllerClose(pads_[i]);
            pads_.erase(pads_.begin() + long(i));
            break;
          }
        }
        break;
      case SDL_APP_WILLENTERBACKGROUND:
        saveSram();
        if (audio_) SDL_PauseAudioDevice(audio_, 1);
        break;
      case SDL_APP_DIDENTERFOREGROUND:
        if (audio_) SDL_PauseAudioDevice(audio_, 0);
        break;
      default: break;
    }
  }
  for (InputOverlay* o : overlays_)
    if (o->takeMenuRequest() && !menu_.isOpen()) openMenu();
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

void Frontend::saveSram() {
  snes::Snes& console = game_.console();
  if (!console.sramSize()) return;
  const uint8_t* now = console.sram();
  if (lastSram_.size() == console.sramSize() && std::memcmp(lastSram_.data(), now, lastSram_.size()) == 0) return;
  if (writeFile(basePath(".srm"), now, console.sramSize())) lastSram_.assign(now, now + console.sramSize());
}

void Frontend::saveStateFile() {
  std::vector<uint8_t> state;
  toast(game_.saveStateTo(state) && writeFile(basePath(".state"), state.data(), state.size()) ? "State saved"
                                                                                              : "Saving state failed");
}

void Frontend::loadStateFile() {
  const std::vector<uint8_t> state = readFile(basePath(".state"));
  toast(!state.empty() && game_.loadStateFrom(state) ? "State loaded" : "No valid state to load");
}

std::string Frontend::settingsPath() const {
  if (!cfg_.dataDir.empty()) return cfg_.dataDir + "/settings.cfg";
  const size_t slash = cfg_.romPath.find_last_of("/\\");
  return (slash == std::string::npos ? std::string() : cfg_.romPath.substr(0, slash + 1)) + "settings.cfg";
}

void Frontend::saveSettingsFile() {
  const std::string text = menu_.settings().toText();
  writeFile(settingsPath(), reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

void Frontend::saveAchievements() {
  const std::vector<uint8_t> bits = game_.achievements().exportProgress();
  if (!bits.empty()) writeFile(basePath(".ach"), bits.data(), bits.size());
}

void Frontend::loadAchievements() {
  const std::vector<uint8_t> bits = readFile(basePath(".ach"));
  if (!bits.empty()) game_.achievements().importProgress(bits);
}

// Pushes the menu settings into the game, renderer and window.
void Frontend::applySettings(bool save) {
  const smw::MenuSettings& st = menu_.settings();
  smw::WidescreenConfig w = game_.widescreen();
  st.applyTo(w);
  game_.setWidescreen(w);

  cfg_.vsync = st.vsync;
#if SDL_VERSION_ATLEAST(2, 0, 18)
  if (renderer_) SDL_RenderSetVSync(renderer_, st.vsync ? 1 : 0);
#endif
  cfg_.bfi = st.bfi;
  cfg_.integerScale = st.integerScale;
  if (cfg_.linearFilter != st.linearFilter) {
    cfg_.linearFilter = st.linearFilter;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, st.linearFilter ? "1" : "0");
    if (texture_) { SDL_DestroyTexture(texture_); texture_ = nullptr; }  // rebuilt with the new filter
    textureWidth_ = 0;
  }
  updateRefreshRate();
  if (save) saveSettingsFile();
}

void Frontend::applyMenuAction(smw::MenuAction action) {
  switch (action) {
    case smw::MenuAction::SaveState: saveStateFile(); menu_.close(); break;
    case smw::MenuAction::LoadState: loadStateFile(); menu_.close(); break;
    case smw::MenuAction::Reset: game_.reset(); menu_.close(); break;
    case smw::MenuAction::Quit: running_ = false; break;
    case smw::MenuAction::WarpLevel:
      if (game_.warpToLevel(menu_.levelPick())) menu_.close();
      toast(game_.message());
      break;
    case smw::MenuAction::MusicPlay: game_.playMusic(menu_.musicTrack()); break;
    case smw::MenuAction::MusicStop: game_.stopMusic(); break;
    case smw::MenuAction::SettingsChanged: applySettings(true); break;
    default: break;  // Resume / CheatsChanged / None need nothing further
  }
}

void Frontend::toast(const std::string& text) {
  if (!window_) return;
  SDL_SetWindowTitle(window_, (cfg_.windowTitle + " - " + text).c_str());
  toastUntil_ = SDL_GetTicks() + 2000;
}

// ---------------------------------------------------------------------------
// Video / audio
// ---------------------------------------------------------------------------

void Frontend::rebuildTexture(int width) {
  if (texture_ && textureWidth_ == width) return;
  if (texture_) SDL_DestroyTexture(texture_);
  texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, snes::kScreenH);
  textureWidth_ = width;
}

void Frontend::drawBlack() {
  SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
  SDL_RenderClear(renderer_);
  SDL_RenderPresent(renderer_);
}

void Frontend::presentFrame() {
  ++presents_;
  // Black frame insertion: every second refresh of a high-refresh display is black.
  if (cfg_.bfi && refreshRate_ >= 110 && (presents_ & 1)) { drawBlack(); return; }

  const snes::Snes& console = game_.console();
  const int width = console.width();
  rebuildTexture(width);
  if (!texture_) return;
  SDL_UpdateTexture(texture_, nullptr, console.framebuffer(), width * int(sizeof(uint32_t)));

  SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
  SDL_RenderClear(renderer_);
  int ow = 0, oh = 0;
  SDL_GetRendererOutputSize(renderer_, &ow, &oh);

  const double dar = (game_.widescreen().preset == smw::AspectPreset::Native4x3) ? 4.0 / 3.0
                                                                                  : game_.layout().displayAspect;
  int dw = ow, dh = int(ow / dar + 0.5);
  if (dh > oh) { dh = oh; dw = int(oh * dar + 0.5); }
  if (cfg_.integerScale) {
    const int scale = std::max(1, oh / snes::kScreenH);
    const int iw = int(snes::kScreenH * scale * dar + 0.5), ih = snes::kScreenH * scale;
    if (iw <= ow && ih <= oh) { dw = iw; dh = ih; }
  }
  const SDL_Rect dst = {(ow - dw) / 2, (oh - dh) / 2, dw, dh};
  SDL_RenderCopy(renderer_, texture_, nullptr, &dst);

  for (InputOverlay* o : overlays_) o->draw(renderer_, ow, oh);

  smw::DrawList menuDraw;
  menu_.draw(menuDraw, ow, oh);
  menuRenderer_.render(renderer_, menuDraw);
  SDL_RenderPresent(renderer_);
}

void Frontend::pushAudio() {
  std::vector<int16_t>& buf = game_.console().audio();
  if (audio_ && !buf.empty()) {
    // Keep latency bounded: drop samples if the queue already holds ~5 frames.
    const Uint32 maxQueued = Uint32(snes::kAudioRate / 60 * 4 * 5);
    if (SDL_GetQueuedAudioSize(audio_) < maxQueued)
      SDL_QueueAudio(audio_, buf.data(), Uint32(buf.size() * sizeof(int16_t)));
  }
  buf.clear();
}

// ---------------------------------------------------------------------------
// Main loop
// ---------------------------------------------------------------------------

void Frontend::runOneFrame(uint16_t p1, uint16_t p2, bool rewind, bool fastForward) {
  game_.setJoypad(0, p1);
  game_.setJoypad(1, p2);
  game_.setRewind(rewind);
  game_.setFastForward(fastForward ? 4 : 1);
  game_.runFrame();
  pushAudio();
}

int Frontend::run() {
  running_ = true;
  const Uint64 freq = SDL_GetPerformanceFrequency();
  Uint64 last = SDL_GetPerformanceCounter();
  double accumulator = 0;
  int sinceSramCheck = 0;

  while (running_) {
    handleEvents();
    if (!running_) break;

    const Uint64 now = SDL_GetPerformanceCounter();
    const double dt = double(now - last) / double(freq);
    accumulator += dt;
    last = now;
    menu_.update(float(dt));
    // The game is paused behind the menu, except on the music page where only the sound chip runs.
    if (menu_.isOpen() && !menu_.musicPageActive()) accumulator = 0;
    if (accumulator > kFramePeriod * 8) accumulator = kFramePeriod;  // after a stall, do not fast-forward

    // Sample input once per iteration.
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    uint16_t p1 = keyboardButtons(), p2 = 0;
    bool rewind = keys[SDL_SCANCODE_BACKSPACE] != 0, fast = keys[SDL_SCANCODE_TAB] != 0;
    for (size_t i = 0; i < pads_.size(); i++) {
      (i == 0 ? p1 : p2) |= controllerButtons(pads_[i]);
      rewind = rewind || SDL_GameControllerGetAxis(pads_[i], SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000;
      fast = fast || SDL_GameControllerGetAxis(pads_[i], SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;
    }
    for (InputOverlay* o : overlays_) {
      p1 |= o->buttons();
      rewind = rewind || o->rewind();
      fast = fast || o->fastForward();
    }

    int ran = 0;
    while (accumulator >= kFramePeriod && ran < kMaxCatchUpFrames) {
      if (menu_.isOpen()) {
        game_.runMusicFrame();
        pushAudio();
      } else {
        runOneFrame(p1, p2, rewind, fast);
      }
      accumulator -= kFramePeriod;
      ran++;
    }

    if (achDirty_) { saveAchievements(); achDirty_ = false; }
    presentFrame();
    if (!cfg_.vsync) SDL_Delay(1);

    if (toastUntil_ && SDL_GetTicks() > toastUntil_) {
      SDL_SetWindowTitle(window_, cfg_.windowTitle.c_str());
      toastUntil_ = 0;
    }
    if (++sinceSramCheck >= 600) { saveSram(); sinceSramCheck = 0; }
  }

  saveSram();
  return 0;
}

}  // namespace smwplat
