#pragma once
// Alpha-aware skin-layer voxelizer.
//
// The per-pixel face/neighbour logic is a C++ port of SolidPixelWrapper from
// tr7zw/3d-skin-layers (tr7zw Protective License, see third_party/licenses).
// Output is expressed directly as Bedrock geometry cubes with per-face UVs.
//
// Generalised for Bedrock: any cube size, HD textures (several texels per model unit) and
// per-face UV mappings (resource-pack remodels / Marketplace geometry).

#include <array>
#include <cstdint>
#include <vector>

#include "skinlayers/core/SkinImage.hpp"

namespace skinlayers {

// Bedrock per-face keys. Face <-> axis mapping verified in libminecraftpe.so
// 1.26.66.1 (cube mesh builder at RVA 0xa367170): "east" is the -X side,
// "west" is the +X side, "north" is -Z, "up" is +Y.
enum class BFace : std::uint8_t { North, South, East, West, Up, Down };
inline constexpr std::array<const char*, 6> kBFaceKeys{"north", "south", "east", "west", "up", "down"};

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// Texel addressing of one cube face in "Java orientation": texel = (ou + du*a, ov + dv*b) for the
// face-local pixel (a, b) with 0 <= a < faceWidth, 0 <= b < faceHeight.
struct FaceMap {
    int ou = 0, ov = 0;
    int du = 1, dv = 1;
};

// A Bedrock per-face UV rectangle in texture units (size may be negative = mirrored).
struct UvRect {
    float u = 0, v = 0, su = 0, sv = 0;
};

// One outer-layer cube in Bedrock model space.
struct LayerBox {
    Vec3 origin;            // min corner (model units)
    int w = 0, h = 0, d = 0;  // size in TEXELS along X/Y/Z
    int texelsPerUnit = 1;  // 1 for 64-wide textures, 2 for 128, 4 for 256
    // Indexed by Java direction: DOWN(visual top), UP(visual bottom), NORTH, SOUTH, WEST(-X), EAST(+X).
    std::array<FaceMap, 6> faces{};
    // Shell rectangles indexed by BFace, in texture units (what the original cube samples).
    std::array<UvRect, 6> shellUv{};

    [[nodiscard]] float unitW() const { return static_cast<float>(w) / static_cast<float>(texelsPerUnit); }
    [[nodiscard]] float unitH() const { return static_cast<float>(h) / static_cast<float>(texelsPerUnit); }
    [[nodiscard]] float unitD() const { return static_cast<float>(d) / static_cast<float>(texelsPerUnit); }
};

// Box-UV cube (Java/Bedrock "uv": [u, v]); sizes and UV origin in TEXELS.
LayerBox boxUvLayer(const Vec3& origin, int w, int h, int d, int u0, int v0, int texelsPerUnit);

enum class PivotMode : std::uint8_t { BoxCenter, BonePivot };

// Equivalent of the Java mod's OffsetProvider placement.
struct LayerTransform {
    Vec3 scale{1.0f, 1.0f, 1.0f};
    PivotMode pivotMode = PivotMode::BonePivot;
    Vec3 bonePivot;
    float preShiftY = 0.0f;  // model units (+Y up), applied inside the scale like Java's mesh position
    float extrusion = 1.0f;  // voxel thickness along the outward normal (1 = one texel)
    float offset = 0.0f;     // model units, uniform outward growth of the layer before scaling
};

struct MesherOptions {
    int alphaCutoff = 128;          // pixels with alpha >= cutoff become voxels
    bool translucentAsSolid = true; // Bedrock entity alpha-test renders kept pixels opaque
    bool hiddenFaceCulling = true;  // false: emit all six faces of every voxel
    bool fastRender = true;         // outer faces as one shell cube (Java fastRender)
};

struct VoxelCube {
    Vec3 min;
    Vec3 size;
    std::uint8_t faceMask = 0;              // bit (1 << BFace)
    std::array<std::uint16_t, 6> u{};       // texel per BFace
    std::array<std::uint16_t, 6> v{};
};

struct PartMesh {
    std::vector<VoxelCube> voxels;
    bool hasShell = false;
    Vec3 shellMin;
    Vec3 shellSize;
    std::uint32_t pixelCount = 0;   // present outer-layer pixels
    std::uint32_t faceCount = 0;    // emitted quads including the shell
};

inline constexpr int kMaxLayerTexels = 64;  // per axis

PartMesh buildPartMesh(const SkinImage& skin, const LayerBox& box, const LayerTransform& xf,
                       const MesherOptions& opt);

// Applies offset + scale placement to a Bedrock-space point (exposed for tests).
Vec3 placePoint(const Vec3& p, const LayerBox& box, const LayerTransform& xf);

} // namespace skinlayers
