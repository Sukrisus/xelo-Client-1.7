#pragma once
// Single version source for code; Xelo's CMake reads manifest.json (same values).

#include <string_view>

namespace skinlayers {
inline constexpr std::string_view kModName = "3DSkinLayers";
inline constexpr std::string_view kVersion = SKINLAYERS_VERSION;  // injected by CMake from manifest.json
inline constexpr std::string_view kGameVersions = "1.26.66.1, 1.26.70.3, 1.26.71.1";  // verified builds
} // namespace skinlayers
