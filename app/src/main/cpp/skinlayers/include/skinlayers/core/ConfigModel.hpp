#pragma once
// Persisted configuration (serialized by pl::config::ConfigFile via Boost.PFR reflection).
// Field names are the stable JSON keys in config/config.json.

#include <cstdint>

#include "skinlayers/core/Settings.hpp"

namespace skinlayers {

struct PartConfig {
    bool enabled = true;
    float voxelSize = 1.15f;
    float heightScale = 1.035f;
    float widthScale = 1.15f;
    float extrusion = 1.0f;
    float offset = 0.0f;
};

// Everything a preset changes (the "look"); also the layout of the three user preset slots.
struct LookConfig {
    bool saved = false;  // slots only: whether the slot holds a saved look
    float globalVoxelScale = 1.0f;
    float globalExtrusion = 1.0f;
    PartConfig head{true, 1.18f, 1.18f, 1.18f, 1.0f, 0.0f};
    PartConfig body{true, 1.15f, 1.035f, 1.05f, 1.0f, 0.0f};
    PartConfig rightArm{};
    PartConfig leftArm{};
    PartConfig rightLeg{};
    PartConfig leftLeg{};
    bool linkArms = true;
    bool linkLegs = true;
    int renderDistance = 0;
    bool respectArmor = false;
    bool keepFlatLayer = false;
    bool fastRender = true;
};

struct SkinLayersConfig {
    int version = 2;

    // Presets: 0 = Custom (manual edits), 1.. = built-in presets (see Presets.hpp)
    int preset = 1;
    LookConfig slot1{};
    LookConfig slot2{};
    LookConfig slot3{};

    // General
    bool enabled = true;
    bool renderLocalPlayer = true;
    bool renderOtherPlayers = true;
    bool othersUseDefaults = false;  // other players use the Java-default look, you use yours
    bool firstPersonSleeves = true;
    bool paperDoll3D = true;
    int renderDistance = 0;          // blocks; 0 = unlimited (snapped to 8/12/16/20/24/32/48/64)
    bool respectArmor = false;
    float globalVoxelScale = 1.0f;
    float globalExtrusion = 1.0f;

    // Parts (defaults mirror the Java mod)
    PartConfig head{true, 1.18f, 1.18f, 1.18f, 1.0f, 0.0f};
    PartConfig body{true, 1.15f, 1.035f, 1.05f, 1.0f, 0.0f};
    PartConfig rightArm{};
    PartConfig leftArm{};
    PartConfig rightLeg{};
    PartConfig leftLeg{};
    bool linkArms = true;
    bool linkLegs = true;

    // Compatibility
    int alphaCutoff = 128;
    bool translucentAsSolid = true;
    bool keepFlatLayer = false;
    bool customGeometry = true;
    bool hdSkins = true;
    bool personaSkins = true;

    // Performance
    bool fastRender = true;
    bool hiddenFaceCulling = true;
    bool meshCache = true;
    int cacheLimitMb = 16;
    bool skinDatabase = true;
    int databaseLimitMb = 32;
    bool backgroundGeneration = true;
    bool diagnostics = false;
};

// Clamps every field into its valid range (also used after loading user-edited files).
void normalize(SkinLayersConfig& c);
// `localSkin` selects the look: other players may use the Java defaults (othersUseDefaults).
GeometrySettings toGeometrySettings(const SkinLayersConfig& c, bool localSkin = true);

LookConfig lookOf(const SkinLayersConfig& c);
void applyLook(SkinLayersConfig& c, const LookConfig& look);
bool sameLook(const LookConfig& a, const LookConfig& b);

} // namespace skinlayers
