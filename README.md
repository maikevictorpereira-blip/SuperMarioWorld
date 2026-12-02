# SMW Port – SNES core + Super Mario World layer

```
CMakeLists.txt
src/core/      SNES core: cpu (65816), bus (+DMA/HDMA), ppu (PPU1/PPU2, widescreen), apu (SPC700 + DSP), cartridge, snes
src/game/      Super Mario World layer: smw.h/.cpp, smw_ram.h, widescreen.h/.cpp, patches.h/.cpp,
               rewind.h/.cpp, achievements.h/.cpp
src/app/       smw_cli – headless runner and self-test
src/platform/  frontend.* (shared SDL2 loop), input_overlay.h
  linux/       smw_linux: desktop SDL2 build
  android/     libmain.so (SDL2) + touch controls + gradle/ (Android Studio project, Java launcher)
```

## Build
```
cmake -S . -B build
cmake --build build -j
ctest --test-dir build            # runs: smw_cli --selftest
build/smw_cli --rom "Super Mario World (USA).sfc" --frames 600 --aspect 21:9 --out frame.ppm

```
No game data is bundled. ROMs are read from files you supply.

## Linux (SDL2)
```
sudo apt install libsdl2-dev
cmake -S . -B build -DSMW_BUILD_LINUX=ON && cmake --build build -j
build/src/platform/linux/smw_linux "Super Mario World (USA).sfc" --aspect 21:9
```
Keys: arrows, Z=B X=A A=Y S=X Q=L W=R, Enter=Start, RShift=Select. Esc/F1 opens the menu. Tab fast-forward, Backspace rewind,
F2 aspect, F3 status bar, F4 integer scale, F5/F7 save/load state, F6 black frame insertion, F11 fullscreen.
Gamepads work out of the box (pad 1 = player 1, pad 2 = player 2; left/right trigger = rewind/fast-forward).

## Android
1. `git clone --branch release-2.30.x https://github.com/libsdl-org/SDL third_party/SDL2`
2. Open `src/platform/android/gradle` in Android Studio (NDK + CMake installed; minSdk 23, targetSdk 34) and run the `app` module.
3. In the launcher, pick your own ROM file(s); they are copied to app storage. Touch controls and Bluetooth/USB
   gamepads both work.

## Menu, themes and achievements
`src/game/menu.*` is an SDL-free menu (main, achievements, cheats, settings) coloured by `ColorF` themes
(`theme.*`: MARIO, LUIGI, STAR ROAD, CASTLE; pick one under SETTINGS > MENU COLORS). It draws through a `DrawList`
that `platform/menu_renderer.*` renders with a built-in 5x7 font, so no font files are needed.
Achievements (13, with points) live in `achievements.*`; progress is saved next to your saves as `<rom>.ach`,
settings as `settings.cfg`. Unlocks show an on-screen pop-up. Gamepad: Select+Start (or Guide) opens the menu.
Touch: the MENU button at the top of the screen.

## Android text
On Android the menu uses only the system font: `FontBridge.java` measures and rasterizes text with
`Typeface.DEFAULT` (Roboto or the device's own font) and `android_font.cpp` uploads it as SDL textures. No font files
are bundled. The built-in 5x7 bitmap font is used by the Linux build (and only as a fallback if the Java bridge fails).

## Windows 10 (x64)
Needs CMake 3.16+ and a C++17 compiler (Visual Studio 2022 Build Tools, or MSYS2/MinGW).

Core, tests and CLI only (no SDL needed):
```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
build\Release\smw_cli.exe --selftest
ctest --test-dir build -C Release
```
Desktop player: unzip the SDL2 "VC" development package (SDL2-devel-2.x-VC.zip from libsdl.org) and run
```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DSMW_BUILD_DESKTOP=ON -DSDL2_DIR=C:/SDL2-2.30.9/cmake
cmake --build build --config Release
build\Release\smw.exe "C:\roms\Super Mario World (USA).sfc" --aspect 21:9
```
SDL2.dll is copied next to smw.exe automatically. Saves and settings go to `%APPDATA%\SmwPort\smw_port`.
MSYS2 alternative: `pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,SDL2}`, then
`cmake -S . -B build -G Ninja -DSMW_BUILD_DESKTOP=ON && cmake --build build`.
Android from Windows: install Android Studio (SDK 34, NDK, CMake), clone SDL2 into `third_party\SDL2`, open
`src\platform\android\gradle` and run the app.

## Level Select and Music Player (menu)
- **LEVEL SELECT**: pick a level number (01-5F) and WARP. It works from the overworld map or inside a level: it writes the
  translevel to RAM and starts the game's level load. Optional names appear next to the number.
- **MUSIC PLAYER**: pick a track, PLAY or STOP (fade out). Only the sound chip runs while this page is open (the game stays
  frozen), so you can listen without playing. The sound driver must already be loaded, i.e. open it after the game booted.

The game-side values are the part to verify against a real ROM (they come from the SMW RAM map, not from running it).
They are tunable without recompiling in `smw_config.txt` (same folder as `settings.cfg`):
```
warp_mode=0x0F        # game mode written to start a level load
music_port=2          # APU port that carries music commands
music_fade=0x80       # fade-out command
music.05=Overworld    # names for the lists (hex ids)
level.1C=Yoshi's House
```
