cmake_minimum_required(VERSION 3.16)
project(smw_port LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(SMW_BUILD_CLI      "Build the headless runner / self-test" ON)
option(SMW_BUILD_LINUX    "Build the desktop SDL2 frontend (needs SDL2)" OFF)
option(SMW_BUILD_DESKTOP  "Alias of SMW_BUILD_LINUX (use this on Windows)" OFF)
option(SMW_WARNINGS       "Enable compiler warnings" ON)

# ---------------------------------------------------------------------------
# Source lists
# ---------------------------------------------------------------------------
set(CORE_SOURCES
  src/core/apu.cpp
  src/core/bus.cpp
  src/core/cartridge.cpp
  src/core/cpu.cpp
  src/core/ppu.cpp
  src/core/snes.cpp
)

set(GAME_SOURCES
  src/game/achievements.cpp
  src/game/font5x7.cpp
  src/game/menu.cpp
  src/game/patches.cpp
  src/game/rewind.cpp
  src/game/smw.cpp
  src/game/theme.cpp
  src/game/widescreen.cpp
)

# ---------------------------------------------------------------------------
# snes_core: the SNES emulation core (src/core)
# ---------------------------------------------------------------------------
add_library(snes_core STATIC ${CORE_SOURCES})
target_include_directories(snes_core PUBLIC src)
set_target_properties(snes_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# smw_game: Super Mario World layer, menu and achievements (src/game)
# ---------------------------------------------------------------------------
add_library(smw_game STATIC ${GAME_SOURCES})
target_link_libraries(smw_game PUBLIC snes_core)
set_target_properties(smw_game PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(SMW_WARNINGS)
  if(MSVC)
    target_compile_options(snes_core PRIVATE /W4)
    target_compile_options(smw_game PRIVATE /W4)
  else()
    target_compile_options(snes_core PRIVATE -Wall -Wextra)
    target_compile_options(smw_game PRIVATE -Wall -Wextra)
  endif()
endif()

# ---------------------------------------------------------------------------
# smw_cli: headless runner and self-test (src/app)
# ---------------------------------------------------------------------------
if(SMW_BUILD_CLI)
  add_executable(smw_cli src/app/main.cpp)
  target_link_libraries(smw_cli PRIVATE smw_game)

  # Menu / ColorF / theme / font tests (SDL-free).
  add_executable(smw_menu_test src/app/menu_test.cpp)
  target_link_libraries(smw_menu_test PRIVATE smw_game)

  # Touch-control logic is SDL-free, so it is tested on the host.
  add_executable(smw_touch_test
    src/platform/android/touch_controls_test.cpp
    src/platform/android/touch_controls.cpp)
  target_include_directories(smw_touch_test PRIVATE src)

  enable_testing()
  add_test(NAME selftest COMMAND smw_cli --selftest)
  add_test(NAME menu_selftest COMMAND smw_menu_test)
  add_test(NAME touch_selftest COMMAND smw_touch_test)
endif()

# ---------------------------------------------------------------------------
# Platform frontends (src/platform)
# ---------------------------------------------------------------------------
if(ANDROID)
  add_subdirectory(src/platform/android)        # libmain.so, built by Gradle
elseif(SMW_BUILD_LINUX OR SMW_BUILD_DESKTOP)
  add_subdirectory(src/platform/linux)          # smw_linux / smw.exe
endif()
