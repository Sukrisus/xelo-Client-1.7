cmake_minimum_required(VERSION 3.22)
project(XeloOverlay LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(XeloOverlay SHARED
    src/common/transition.cpp
    src/common/game_signatures.cpp
    src/common/pause_screen.cpp
    src/common/egl_swap.cpp
    src/extras/extras.cpp
    src/zoom/zoom.cpp
    src/counter/fps.cpp
    src/input/keystrokes.cpp
    src/input/native_client.cpp
    src/hud/debug_menu.cpp
    src/hud/armor_hud.cpp
    src/misc/force_global_rp.cpp
    src/misc/disable_vsync.cpp
    src/misc/ingame_pack_switcher.cpp
    src/misc/force_close_ore_ui.cpp
    src/misc/unviable_tweaks.cpp
)

target_include_directories(XeloOverlay PRIVATE 
    src
    ${CMAKE_CURRENT_SOURCE_DIR}/../Preloader/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../freelook
)

find_library(log-lib log)
find_library(egl-lib EGL)

target_link_libraries(XeloOverlay
    PRIVATE
    preloader
    ${log-lib}
    ${egl-lib}
    dl
)