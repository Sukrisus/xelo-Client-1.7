#pragma once
// Single version source for code; CMake and tools/package.py read manifest.json (same values).

#include <string_view>

namespace skinlayers {
inline constexpr std::string_view kModName = "3DSkinLayers";
inline constexpr std::string_view kVersion = SKINLAYERS_VERSION;  // injected by CMake from manifest.json
inline constexpr std::string_view kGameVersion = "1.26.66.1";
} // namespace skinlayers
