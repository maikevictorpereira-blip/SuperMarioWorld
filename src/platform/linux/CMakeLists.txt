# Desktop SDL2 build: smw_linux (Linux) / smw.exe (Windows)
#   Linux:    sudo apt install libsdl2-dev   |   sudo dnf install SDL2-devel
#   Windows:  download the SDL2 "VC" development zip and pass -DSDL2_DIR=<SDL2>/cmake,
#             or use MSYS2: pacman -S mingw-w64-ucrt-x86_64-SDL2
find_package(SDL2 REQUIRED)

add_executable(smw_linux
  ${CMAKE_SOURCE_DIR}/src/platform/frontend.cpp
  ${CMAKE_SOURCE_DIR}/src/platform/menu_renderer.cpp
  main_linux.cpp
)
target_include_directories(smw_linux PRIVATE ${CMAKE_SOURCE_DIR}/src ${SDL2_INCLUDE_DIRS})

if(TARGET SDL2::SDL2)
  set(SMW_SDL_LIBS SDL2::SDL2)
else()
  set(SMW_SDL_LIBS ${SDL2_LIBRARIES})
endif()
if(WIN32 AND TARGET SDL2::SDL2main)
  list(PREPEND SMW_SDL_LIBS SDL2::SDL2main)  # SDL turns main() into SDL_main() on Windows
endif()
target_link_libraries(smw_linux PRIVATE smw_game ${SMW_SDL_LIBS})

if(WIN32)
  set_target_properties(smw_linux PROPERTIES OUTPUT_NAME smw)
  if(TARGET SDL2::SDL2)
    # Put SDL2.dll next to the exe so it starts without touching PATH.
    add_custom_command(TARGET smw_linux POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:smw_linux>)
  endif()
endif()

install(TARGETS smw_linux RUNTIME DESTINATION bin)
