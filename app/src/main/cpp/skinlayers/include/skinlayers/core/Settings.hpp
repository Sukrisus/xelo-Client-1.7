#pragma once
// Runtime settings consumed by the voxel pipeline (a validated snapshot of the persisted config).

#include <array>
#include <cstdint>

namespace skinlayers {

enum class Part : std::uint8_t { Head, Body, RightArm, LeftArm, RightLeg, LeftLeg };
inline constexpr int kPartCount = 6;

struct PartSettings {
    bool enabled = true;
    float voxelSize = 1.15f;     // X/Z scale (head: uniform)
    float heightScale = 1.035f;  // Y scale (ignored for the head)
    float widthScale = 1.15f;    // X scale override (body uses 1.05)
    float extrusion = 1.0f;      // voxel thickness in texels
    float offset = 0.0f;         // outward layer offset in model units (pixels at 64x64)
};

struct GeometrySettings {
    bool enabled = true;
    bool renderLocalPlayer = true;
    bool renderOtherPlayers = true;
    bool firstPersonSleeves = true;
    float globalVoxelScale = 1.0f;
    float globalExtrusion = 1.0f;

    std::array<PartSettings, kPartCount> parts{};

    // Visibility (evaluated per player per frame by injected render-controller rules).
    int distanceBucket = 0;     // index into rules::kDistanceBuckets; 0 = unlimited
    bool respectArmor = false;
    bool paperDoll3D = true;
    // Whether the player render controllers carry the injected rules. Without them the geometry is
    // laid out so it still renders correctly (flat layer kept inside the voxels, no LOD/armor/UI).
    bool visibilityRules = true;

    int alphaCutoff = 128;
    bool translucentAsSolid = true;
    bool keepFlatLayer = false;
    bool customGeometry = true;   // remodeled / Marketplace geometry, not only the vanilla humanoid
    bool hdSkins = true;          // 128x128 and 256x256 textures
    bool personaSkins = true;     // try Character Creator skins too

    bool fastRender = true;
    bool hiddenFaceCulling = true;

    // Stable 64-bit identity of everything that changes generated geometry.
    [[nodiscard]] std::uint64_t geometryHash(bool forLocalSkin) const noexcept;
    // Whether a skin with the given ownership gets voxel layers at all.
    [[nodiscard]] bool voxelsFor(bool localSkin) const noexcept {
        return enabled && (localSkin ? renderLocalPlayer : renderOtherPlayers);
    }
};

GeometrySettings defaultGeometrySettings();

} // namespace skinlayers
