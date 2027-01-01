# 3D Skin Layers (tr7zw Protective License: non-commercial only, see LICENSE)
# Xelo keeps its own JNI entry point; the upstream version metadata is still the single source
# for the native version string.
file(READ "${CMAKE_CURRENT_LIST_DIR}/manifest.json" SKINLAYERS_MANIFEST)
string(JSON SKINLAYERS_VERSION GET "${SKINLAYERS_MANIFEST}" version)
file(GLOB SKINLAYERS_CORE CONFIGURE_DEPENDS src/core/*.cpp)
add_library(skinlayers3d SHARED
    ${SKINLAYERS_CORE}
    src/game/GameModule.cpp
    src/game/JsonBridge.cpp
    src/game/Runtime.cpp
    xelo_jni.cpp)
target_compile_features(skinlayers3d PRIVATE cxx_std_20)
target_compile_definitions(skinlayers3d PRIVATE SKINLAYERS_VERSION="${SKINLAYERS_VERSION}")
target_include_directories(skinlayers3d PRIVATE include compat)
target_link_libraries(skinlayers3d PRIVATE preloader nlohmann_json::nlohmann_json z log dl)
target_link_options(skinlayers3d PRIVATE "-Wl,-z,max-page-size=16384")
