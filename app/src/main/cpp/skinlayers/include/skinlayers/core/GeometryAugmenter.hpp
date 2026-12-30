#pragma once
// Rewrites a player's skin geometry JSON so the outer skin layers become voxels.
// Works purely on text so it is host-testable; the game side converts to/from Json::Value.
//
// Handles the vanilla humanoid (Steve/Alex), remodeled humanoids (moved/resized/split layer
// cubes, per-face UVs - resource-pack and Marketplace geometry), legacy 1.8 documents with
// inheritance, and HD textures (128x128, 256x256).

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "skinlayers/core/Settings.hpp"
#include "skinlayers/core/SkinImage.hpp"

namespace skinlayers {

enum class ModelHint : std::uint8_t { Unknown, Wide, Slim };

struct AugmentStats {
    int geometriesSeen = 0;
    int geometriesPatched = 0;
    int partsPatched = 0;
    int layerCubes = 0;         // outer-layer cubes found
    int layerCubesSkipped = 0;  // left flat (rotated, mirrored, stretched UV, ...)
    int voxelCubes = 0;
    int faces = 0;
    int texelsPerUnit = 1;
    bool slim = false;
    bool convertedLegacy = false;
    bool inherited = false;
    bool customLayout = false;  // not the vanilla humanoid layer layout
    std::string identifier;
    std::string skipReason;  // first reason a geometry/part was left vanilla
};

struct AugmentResult {
    std::string json;  // patched geometry document (compact)
    AugmentStats stats;
};

struct AugmentRequest {
    std::string_view geometryJson;
    std::string_view geometryName;  // the identifier the skin renders with (may be empty)
    const SkinImage* skin = nullptr;
    ModelHint hint = ModelHint::Unknown;
    bool localSkin = false;
    const GeometrySettings* settings = nullptr;
};

// Returns nullopt when nothing qualifies (caller must keep the original geometry untouched);
// `why` (optional) receives the reason.
std::optional<AugmentResult> augmentGeometry(const AugmentRequest& req, AugmentStats* failureStats = nullptr);

// Compatibility layout (render controllers without injected rules): extra third-person sleeve bones.
inline constexpr std::string_view kThirdPersonRightSleeveBone = "3dsl_right_sleeve";
inline constexpr std::string_view kThirdPersonLeftSleeveBone = "3dsl_left_sleeve";

} // namespace skinlayers
