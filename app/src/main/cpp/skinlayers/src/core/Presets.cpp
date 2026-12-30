#include "skinlayers/core/Presets.hpp"

#include <array>

namespace skinlayers {
namespace {

LookConfig scaled(float voxel, float extrusion, int distance, bool armor, bool fast) {
    LookConfig l;
    l.globalVoxelScale = voxel;
    l.globalExtrusion = extrusion;
    l.renderDistance = distance;
    l.respectArmor = armor;
    l.fastRender = fast;
    return l;
}

const std::array<PresetInfo, 6>& table() {
    static const std::array<PresetInfo, 6> t{{
        {"java", "Java default", "The original 3d-skin-layers look: 1.18 head, 1.15 body/limbs, 1-pixel voxels.",
         LookConfig{}},
        {"subtle", "Subtle", "Thinner voxels hugging the body; the layer reads like fabric.",
         scaled(0.95f, 0.6f, 0, false, true)},
        {"bold", "Bold", "Chunky, deep voxels that stand out from a distance.",
         scaled(1.08f, 1.6f, 0, false, true)},
        {"armor", "Armor friendly", "Java look, but layers turn flat under armor pieces.",
         scaled(1.0f, 1.0f, 0, true, true)},
        {"performance", "Performance", "Flat beyond 16 blocks and under armor; fewest cubes.",
         scaled(1.0f, 1.0f, 16, true, true)},
        {"detail", "Max detail", "Every pixel its own cube, no shell, 3D at any distance.",
         scaled(1.0f, 1.0f, 0, false, false)},
    }};
    return t;
}

} // namespace

std::span<const PresetInfo> presets() { return table(); }

bool applyPreset(SkinLayersConfig& c, int index) {
    if (index < 1 || index > static_cast<int>(table().size())) return false;
    applyLook(c, table()[static_cast<std::size_t>(index - 1)].look);
    c.preset = index;
    return true;
}

int detectPreset(const SkinLayersConfig& c) {
    const LookConfig now = lookOf(c);
    for (std::size_t i = 0; i < table().size(); ++i)
        if (sameLook(now, table()[i].look)) return static_cast<int>(i) + 1;
    return kCustomPreset;
}

LookConfig* slot(SkinLayersConfig& c, int n) {
    switch (n) {
    case 1: return &c.slot1;
    case 2: return &c.slot2;
    case 3: return &c.slot3;
    default: return nullptr;
    }
}

bool saveSlot(SkinLayersConfig& c, int n) {
    LookConfig* s = slot(c, n);
    if (!s) return false;
    *s = lookOf(c);
    s->saved = true;
    return true;
}

bool loadSlot(SkinLayersConfig& c, int n) {
    LookConfig* s = slot(c, n);
    if (!s || !s->saved) return false;
    applyLook(c, *s);
    c.preset = detectPreset(c);
    return true;
}

} // namespace skinlayers
