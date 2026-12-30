cmake_minimum_required(VERSION 3.22)
project(via LANGUAGES CXX)

add_library(via SHARED
    src/VIA.cpp
    src/Cit.cpp
    src/CitPack.cpp
    src/CitRuntime.cpp
    src/PreloaderAdapter.cpp
    src/XeloJni.cpp)

target_compile_features(via PRIVATE cxx_std_20)
target_include_directories(via PRIVATE src include)
target_link_libraries(via PRIVATE preloader nlohmann_json::nlohmann_json log dl z)
target_link_options(via PRIVATE "-Wl,-z,max-page-size=16384")
set_target_properties(via PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
