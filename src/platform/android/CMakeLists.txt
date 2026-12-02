# Android native library (libmain.so), loaded by SDLActivity.
# Included from the root CMakeLists.txt when building with the Android NDK
# (driven by Gradle: see gradle/app/build.gradle).
#
# Needs the SDL2 source tree (https://github.com/libsdl-org/SDL, release-2.x):
#   third_party/SDL2   (or -DSMW_SDL2_SOURCE_DIR=<path>)
set(SMW_SDL2_SOURCE_DIR "${CMAKE_SOURCE_DIR}/third_party/SDL2" CACHE PATH "SDL2 source tree")
if(NOT EXISTS "${SMW_SDL2_SOURCE_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "SDL2 source not found at ${SMW_SDL2_SOURCE_DIR}. "
                      "Clone SDL (release-2.x) there or set SMW_SDL2_SOURCE_DIR.")
endif()

set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
add_subdirectory("${SMW_SDL2_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/sdl2")

add_library(main SHARED
  ${CMAKE_SOURCE_DIR}/src/platform/frontend.cpp
  ${CMAKE_SOURCE_DIR}/src/platform/menu_renderer.cpp
  android_font.cpp
  main_android.cpp
  touch_controls.cpp
  touch_overlay.cpp
)
target_include_directories(main PRIVATE ${CMAKE_SOURCE_DIR}/src ${SMW_SDL2_SOURCE_DIR}/include)
target_link_libraries(main PRIVATE smw_game SDL2::SDL2 log android)
