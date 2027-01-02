cmake_minimum_required(VERSION 3.22)
project(xelo LANGUAGES C CXX)

add_library(runtimebootstrap SHARED RuntimeBootstrap.c)
target_link_libraries(runtimebootstrap PRIVATE dl log)

set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
set(BUILD_SHARED_LIBS ON CACHE BOOL "Build shared libraries" FORCE)

if(ANDROID)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

add_subdirectory(unpaircore)
add_subdirectory(Preloader)

# Keep the process-wide EGL swap hook and signature resolver in one shared
# library. XeloOverlay and MotionBlur both need them; compiling separate EGL
# hooks for the same symbol can replace one another instead of invoking both
# effects, and separate resolver instances repeat the full game-binary scan.
add_library(XeloCommon SHARED
    XeloOverlay/src/common/egl_swap.cpp
    XeloOverlay/src/common/game_signatures.cpp
)
target_compile_features(XeloCommon PRIVATE cxx_std_20)
target_include_directories(XeloCommon PRIVATE
    XeloOverlay/src
    Preloader/src
)
target_link_libraries(XeloCommon PRIVATE preloader EGL log dl)

add_subdirectory(XeloOverlay)
add_subdirectory(libHttpClient/Build/libHttpClient.Android)
add_subdirectory(xelo_motion_blur)
add_subdirectory(skinlayers)
add_subdirectory(via)
add_subdirectory(discord)
add_library(xelo_worldedit SHARED worldedit/WorldEdit.cpp freelook/freelook.cpp)
target_compile_features(xelo_worldedit PRIVATE cxx_std_20)
target_include_directories(xelo_worldedit PRIVATE Preloader/src freelook)
# Use the same GlossHook instance as MotionBlur and XeloOverlay. A second
# statically linked archive would give same-target hooks independent chains.
target_link_libraries(xelo_worldedit PRIVATE preloader dl log)
target_link_options(xelo_worldedit PRIVATE "-Wl,-z,max-page-size=16384")
