#pragma once
// Built-in looks and the three user slots.

#include <span>
#include <string_view>

#include "skinlayers/core/ConfigModel.hpp"

namespace skinlayers {

struct PresetInfo {
    std::string_view id;
    std::string_view title;
    std::string_view description;
    LookConfig look;
};

// Index 0 is reserved for "Custom"; presets() returns entries for indices 1..N.
std::span<const PresetInfo> presets();
inline constexpr int kCustomPreset = 0;

// Applies built-in preset `index` (1..N). Returns false for an unknown index.
bool applyPreset(SkinLayersConfig& c, int index);
// The built-in preset the current look equals, or kCustomPreset.
int detectPreset(const SkinLayersConfig& c);

LookConfig* slot(SkinLayersConfig& c, int n);  // n = 1..3
bool saveSlot(SkinLayersConfig& c, int n);
bool loadSlot(SkinLayersConfig& c, int n);

} // namespace skinlayers
