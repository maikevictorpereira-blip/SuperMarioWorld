// smw_cli - headless runner and self-test for the SNES core and the SMW layer.
//
//   smw_cli --selftest
//   smw_cli --rom "Super Mario World (USA).sfc" [--frames 600] [--aspect 16:9|16:10|21:9|4:3]
//           [--out frame.ppm]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/snes.h"
#include "game/rewind.h"
#include "game/smw.h"

namespace {

std::vector<uint8_t> readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool writePpm(const std::string& path, const uint32_t* fb, int w, int h) {
  std::ofstream f(path, std::ios::binary);
  if (!f) return false;
  f << "P6\n" << w << " " << h << "\n255\n";
  for (int i = 0; i < w * h; i++) {
    char px[3] = {char((fb[i] >> 16) & 0xFF), char((fb[i] >> 8) & 0xFF), char(fb[i] & 0xFF)};
    f.write(px, 3);
  }
  return true;
}

// A tiny hand-assembled LoROM: runs an arithmetic loop, uses the hardware
// multiplier, turns the screen on with a red backdrop and counts NMIs.
std::vector<uint8_t> buildTestRom(const char* title21 = "TEST ROM             ", size_t size = 0x8000) {
  std::vector<uint8_t> rom(size, 0);
  const uint8_t code[] = {
      0x78, 0x18, 0xFB,              // SEI CLC XCE
      0xE2, 0x20, 0xC2, 0x10,        // SEP #$20  REP #$10
      0xA2, 0x00, 0x00, 0xA9, 0x00,  // LDX #0  LDA #0
      0x9C, 0x02, 0x00,              // STZ $0002        (clear the NMI counter)
      0x18, 0x69, 0x03, 0xE8,        // loop: CLC ADC #3 INX
      0xE0, 0x64, 0x00, 0xD0, 0xF7,  // CPX #100 BNE loop
      0x8F, 0x00, 0x00, 0x7E,        // STA $7E0000      (expect 0x2C)
      0xA9, 0x07, 0x8D, 0x02, 0x42,  // LDA #7 STA $4202
      0xA9, 0x09, 0x8D, 0x03, 0x42,  // LDA #9 STA $4203
      0xAD, 0x16, 0x42,              // LDA $4216        (expect 63)
      0x8F, 0x01, 0x00, 0x7E,        // STA $7E0001
      0x9C, 0x21, 0x21,              // STZ $2121
      0xA9, 0x1F, 0x8D, 0x22, 0x21,  // LDA #$1F STA $2122
      0x9C, 0x22, 0x21,              // STZ $2122        (colour 0 = red)
      0xA9, 0x0F, 0x8D, 0x00, 0x21,  // LDA #$0F STA $2100 (screen on)
      0xA9, 0x80, 0x8D, 0x00, 0x42,  // LDA #$80 STA $4200 (enable NMI)
      0x80, 0xFE,                    // BRA *
  };
  std::memcpy(rom.data(), code, sizeof(code));
  const uint8_t nmi[] = {0xEE, 0x02, 0x00, 0x40};  // INC $0002 ; RTI
  std::memcpy(rom.data() + 0x100, nmi, sizeof(nmi));

  std::memcpy(rom.data() + 0x7FC0, title21, 21);
  rom[0x7FD5] = 0x20;
  rom[0x7FD7] = 0x05;
  rom[0x7FD9] = 0x01;
  rom[0x7FDC] = 0xFF; rom[0x7FDD] = 0xFF;  // checksum complement
  rom[0x7FEA] = 0x00; rom[0x7FEB] = 0x81;  // native NMI vector -> $8100
  rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;  // reset vector     -> $8000
  return rom;
}

int failures = 0;
void check(bool ok, const char* what) {
  std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}

int selfTest() {
  std::printf("SNES core self-test\n");
  const std::vector<uint8_t> rom = buildTestRom();

  snes::Snes console;
  check(console.loadRom(rom.data(), rom.size()), "ROM loads");
  for (int i = 0; i < 3; i++) console.runFrame();

  check(console.readWram(0) == 0x2C, "65816 loop + 8-bit ADC (WRAM[0] == 0x2C)");
  check(console.readWram(1) == 63, "hardware multiplier 7*9 (WRAM[1] == 63)");
  check(console.readWram(2) == 3, "NMI fires once per frame (3 frames -> 3)");
  check(console.width() == 256 && console.framebuffer()[0] == 0xFFFF0000u &&
            console.framebuffer()[256 * 224 - 1] == 0xFFFF0000u,
        "PPU renders the red backdrop across the whole frame");
  const size_t samples = console.audio().size();
  check(samples > 2800 && samples < 3600, "APU produces ~32 kHz stereo audio (3 frames)");
  console.audio().clear();

  // Save states are deterministic.
  console.runFrame(); console.runFrame();
  const std::vector<uint8_t> state = console.saveState();
  for (int i = 0; i < 3; i++) console.runFrame();
  const uint8_t nmiCount = console.readWram(2);
  const std::vector<uint32_t> fbA(console.framebuffer(), console.framebuffer() + 256 * 224);
  check(console.loadState(state.data(), state.size()), "state loads");
  for (int i = 0; i < 3; i++) console.runFrame();
  check(console.readWram(2) == nmiCount &&
            std::memcmp(fbA.data(), console.framebuffer(), fbA.size() * 4) == 0,
        "state round-trip replays identically");

  // Rewind buffer reproduces earlier states exactly.
  smw::RewindBuffer rewind(64);
  std::vector<std::vector<uint8_t>> history;
  for (int i = 0; i < 5; i++) {
    console.runFrame();
    history.push_back(console.saveState());
    rewind.push(history.back());
  }
  std::printf("      rewind history: %zu steps in %zu bytes\n", rewind.steps(), rewind.bytesUsed());
  bool rewindOk = true;
  std::vector<uint8_t> out;
  for (int i = 3; i >= 0; i--) rewindOk = rewindOk && rewind.pop(out) && out == history[i];
  check(rewindOk, "rewind steps back through exact earlier states");

  // Widescreen rendering widens the output and keeps the backdrop.
  smw::WidescreenConfig cfg;
  cfg.preset = smw::AspectPreset::Wide16x9;
  smw::applyWidescreen(console, cfg);
  console.runFrame(); console.runFrame();
  const smw::WidescreenLayout layout = smw::computeLayout(cfg);
  check(console.width() == layout.width && layout.width > 256,
        "16:9 widens the output (8:7 pixel aspect)");
  check(console.framebuffer()[0] == 0xFFFF0000u && console.framebuffer()[console.width() * 224 - 1] == 0xFFFF0000u,
        "extra columns are rendered, not stretched");
  std::printf("      16:9 -> %d px wide (%d extra per side)\n", layout.width, layout.extraPerSide);

  smw::WidescreenConfig ultra;
  ultra.preset = smw::AspectPreset::Ultrawide21x9;
  smw::WidescreenConfig tenSixteen;
  tenSixteen.preset = smw::AspectPreset::Wide16x10;
  std::printf("      16:10 -> %d px, 21:9 -> %d px\n", smw::computeLayout(tenSixteen).width,
              smw::computeLayout(ultra).width);

  // Music player: only the sound chip runs, the game stays frozen.
  {
    snes::Snes music;
    music.loadRom(rom.data(), rom.size());
    for (int i = 0; i < 2; i++) music.runFrame();
    const uint64_t frames = music.frameCount();
    const uint8_t counter = music.readWram(2);
    music.audio().clear();
    music.apuWritePort(2, 5);
    music.runApuFrame();
    check(music.apuInputPort(2) == 5, "music command reaches the sound chip's port");
    check(music.audio().size() > 900 && music.audio().size() < 1200, "sound-chip-only frame produces ~533 stereo samples");
    check(music.frameCount() == frames && music.readWram(2) == counter, "the game stays frozen while the sound chip runs");
  }

  // Level select and config parsing, using a stand-in ROM with the SMW header title.
  {
    const std::vector<uint8_t> fake = buildTestRom("SUPER MARIOWORLD     ", 0x80000);
    smw::Game game;
    check(smw::Game::identify(fake) == smw::RomKind::Hack && game.loadRom(fake), "SMW-titled ROM loads as a hack");
    game.runFrame();
    check(!game.warpToLevel(0x1C), "level select refuses to warp outside the map or a level");
    game.console().writeWram(smw::ram::kGameMode, smw::ram::kGameModeOverworld);
    check(game.warpToLevel(0x1C) && game.console().readWram(smw::ram::kTranslevel) == 0x1C &&
              game.console().readWram(smw::ram::kGameMode) == game.config().warpMode,
          "level select writes the translevel and starts the level load");
    check(!game.warpToLevel(0), "level number 0 is rejected");
    game.playMusic(7);
    check(game.console().apuInputPort(game.config().musicPort) == 7, "playMusic sends the track to the configured port");
    game.stopMusic();
    check(game.console().apuInputPort(game.config().musicPort) == game.config().musicFade, "stopMusic sends the fade command");

    const smw::SmwConfig cfg = smw::SmwConfig::fromText(
        "warp_mode=0x10\nmusic_port=3\nmusic_fade = 0x81\nmusic.05=Overworld\nlevel.1c=Yoshi's House\nbad line\nmusic_port=x\n");
    check(cfg.warpMode == 0x10 && cfg.musicPort == 3 && cfg.musicFade == 0x81 && cfg.musicName(5) == "Overworld" &&
              cfg.levelName(0x1C) == "Yoshi's House" && cfg.levelName(1).empty(),
          "smw_config.txt parser (hex values, names, junk lines ignored)");
  }

  // ROM identification.
  check(smw::Game::identify(rom) == smw::RomKind::Unknown, "non-SMW ROMs are rejected");

  std::printf(failures ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", failures);
  return failures ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  std::string romPath, outPath = "frame.ppm", aspect = "16:9";
  int frames = 600;
  bool test = false;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--selftest") test = true;
    else if (a == "--rom" && i + 1 < argc) romPath = argv[++i];
    else if (a == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
    else if (a == "--aspect" && i + 1 < argc) aspect = argv[++i];
    else if (a == "--out" && i + 1 < argc) outPath = argv[++i];
  }
  if (test) return selfTest();
  if (romPath.empty()) {
    std::printf("usage: smw_cli --selftest | --rom <file.sfc> [--frames N] [--aspect 16:9|16:10|21:9|4:3] [--out f.ppm]\n");
    return 2;
  }

  smw::Game game;
  smw::WidescreenConfig cfg;
  if (aspect == "4:3") cfg.preset = smw::AspectPreset::Native4x3;
  else if (aspect == "16:10") cfg.preset = smw::AspectPreset::Wide16x10;
  else if (aspect == "21:9") cfg.preset = smw::AspectPreset::Ultrawide21x9;
  else cfg.preset = smw::AspectPreset::Wide16x9;
  game.setWidescreen(cfg);

  if (!game.loadRom(readFile(romPath))) {
    std::fprintf(stderr, "%s\n", game.message().c_str());
    return 1;
  }
  std::printf("%s\n", game.message().c_str());
  for (int i = 0; i < frames; i++) game.runFrame();

  const smw::State& s = game.state();
  std::printf("frame %llu  mode 0x%02X  lives %d  coins %d  score %u\n", (unsigned long long)s.frame, s.gameMode,
              s.lives, s.coins, s.score);
  const auto& c = game.console();
  writePpm(outPath, c.framebuffer(), c.width(), c.height());
  std::printf("wrote %s (%dx%d)\n", outPath.c_str(), c.width(), c.height());
  return 0;
}
