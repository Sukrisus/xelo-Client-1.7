#include "skinlayers/core/VoxelMesher.hpp"

#include <algorithm>
#include <cmath>

namespace skinlayers {
namespace {

// Java Direction (Minecraft model space: +Y points DOWN, front is -Z).
enum JDir : int { DOWN = 0, UP = 1, NORTH = 2, SOUTH = 3, WEST = 4, EAST = 5 };
constexpr int kStep[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};
constexpr int kAxis[6] = {1, 1, 2, 2, 0, 0};
constexpr int kOpposite[6] = {UP, DOWN, SOUTH, NORTH, EAST, WEST};
// Java DOWN is the visual top (+Y in Bedrock); Java WEST (-X) is Bedrock "east" (-X).
constexpr BFace kToBedrock[6] = {BFace::Up, BFace::Down, BFace::North, BFace::South, BFace::East, BFace::West};

struct UV {
    int u, v;
};
struct Dim {
    int w, h, d;
};
struct VPos {
    int x, y, z;
};

UV sizeUV(const Dim& dm, int face) {
    if (face == DOWN || face == UP) return {dm.w, dm.d};
    if (face == NORTH || face == SOUTH) return {dm.w, dm.h};
    return {dm.d, dm.h};
}

// Java box-UV origin of each face (texel units).
UV boxFaceOrigin(UV tex, const Dim& dm, int face) {
    switch (face) {
    case DOWN: return {tex.u + dm.d, tex.v};
    case UP: return {tex.u + dm.w + dm.d, tex.v};
    case NORTH: return {tex.u + dm.d, tex.v + dm.d};
    case SOUTH: return {tex.u + dm.d + dm.w + dm.d, tex.v + dm.d};
    case WEST: return {tex.u, tex.v + dm.d};
    default: return {tex.u + dm.d + dm.w, tex.v + dm.d};
    }
}

VPos uvToXyz(UV on, const Dim& dm, int face) {
    switch (face) {
    case DOWN: return {on.u, 0, dm.d - 1 - on.v};
    case UP: return {on.u, dm.h - 1, dm.d - 1 - on.v};
    case NORTH: return {on.u, on.v, 0};
    case SOUTH: return {dm.w - 1 - on.u, on.v, dm.d - 1};
    case WEST: return {0, on.v, dm.d - 1 - on.u};
    default: return {dm.w - 1, on.v, on.u};
    }
}

UV xyzToUv(VPos p, const Dim& dm, int face) {
    switch (face) {
    case DOWN:
    case UP: return {p.x, dm.d - 1 - p.z};
    case NORTH: return {p.x, p.y};
    case SOUTH: return {dm.w - 1 - p.x, p.y};
    case WEST: return {dm.d - 1 - p.z, p.y};
    default: return {p.z, p.y};
    }
}

bool onFace(UV on, UV size) { return on.u >= 0 && on.u < size.u && on.v >= 0 && on.v < size.v; }

struct Contribution {
    std::uint8_t face = 0;    // JDir of the skin face that produced the pixel
    std::uint8_t hide = 0;    // bit per JDir
    std::uint16_t u = 0, v = 0;
};

struct Cell {
    std::uint8_t count = 0;
    std::array<Contribution, 3> c{};  // a voxel cell is shared by at most three faces (corner)
};

class Sampler {
public:
    Sampler(const SkinImage& s, const MesherOptions& o) : mSkin(s), mOpt(o) {}
    bool present(UV t) const { return mSkin.alpha(t.u, t.v) >= mCut; }
    bool solid(UV t) const {
        const auto a = mSkin.alpha(t.u, t.v);
        return mOpt.translucentAsSolid ? a >= mCut : a == 255;
    }

private:
    const SkinImage& mSkin;
    const MesherOptions& mOpt;
    int mCut = std::clamp(mOpt.alphaCutoff, 1, 255);
};

int priorityFor(const Contribution& c, int dir) {
    if (c.face == dir) return 3;                       // the pixel's own outer face
    return kAxis[c.face] != 1 ? 2 : 1;                 // side faces before top/bottom on caps
}

} // namespace

LayerBox boxUvLayer(const Vec3& origin, int w, int h, int d, int u0, int v0, int s) {
    LayerBox b;
    b.origin = origin;
    b.texelsPerUnit = std::max(1, s);
    b.w = w;
    b.h = h;
    b.d = d;
    const Dim dm{b.w, b.h, b.d};
    const UV tex{u0, v0};
    for (int f = 0; f < 6; ++f) {
        const UV o = boxFaceOrigin(tex, dm, f);
        b.faces[static_cast<std::size_t>(f)] = FaceMap{o.u, o.v, 1, 1};
    }
    // Per-face rects reproducing box-UV placement. Orientation recovered from the game's polygon
    // builder (RVA 0xa36cc40): "down" needs a flipped V to match the pixel layout.
    const float k = 1.0f / static_cast<float>(b.texelsPerUnit);
    const float U = static_cast<float>(u0) * k, V = static_cast<float>(v0) * k;
    const float W = static_cast<float>(w) * k, H = static_cast<float>(h) * k, D = static_cast<float>(d) * k;
    b.shellUv[static_cast<std::size_t>(BFace::North)] = {U + D, V + D, W, H};
    b.shellUv[static_cast<std::size_t>(BFace::South)] = {U + 2 * D + W, V + D, W, H};
    b.shellUv[static_cast<std::size_t>(BFace::East)] = {U, V + D, D, H};
    b.shellUv[static_cast<std::size_t>(BFace::West)] = {U + D + W, V + D, D, H};
    b.shellUv[static_cast<std::size_t>(BFace::Up)] = {U + D, V, W, D};
    b.shellUv[static_cast<std::size_t>(BFace::Down)] = {U + D + W, V + D, W, -D};
    return b;
}

Vec3 placePoint(const Vec3& p, const LayerBox& box, const LayerTransform& xf) {
    const Vec3 half{box.unitW() * 0.5f, box.unitH() * 0.5f, box.unitD() * 0.5f};
    const Vec3 c{box.origin.x + half.x, box.origin.y + half.y, box.origin.z + half.z};
    Vec3 q = p;
    if (xf.offset != 0.0f) {
        q.x = c.x + (q.x - c.x) * ((half.x + xf.offset) / half.x);
        q.y = c.y + (q.y - c.y) * ((half.y + xf.offset) / half.y);
        q.z = c.z + (q.z - c.z) * ((half.z + xf.offset) / half.z);
    }
    const Vec3 pv = xf.pivotMode == PivotMode::BoxCenter ? c : xf.bonePivot;
    return {pv.x + xf.scale.x * (q.x - pv.x), pv.y + xf.scale.y * (q.y - pv.y + xf.preShiftY),
            pv.z + xf.scale.z * (q.z - pv.z)};
}

PartMesh buildPartMesh(const SkinImage& skin, const LayerBox& box, const LayerTransform& xf,
                       const MesherOptions& opt) {
    PartMesh out;
    const Dim dm{box.w, box.h, box.d};
    if (dm.w <= 0 || dm.h <= 0 || dm.d <= 0 || dm.w > kMaxLayerTexels || dm.h > kMaxLayerTexels ||
        dm.d > kMaxLayerTexels)
        return out;

    const Sampler px(skin, opt);
    auto texel = [&](UV on, int face) -> UV {
        const FaceMap& m = box.faces[static_cast<std::size_t>(face)];
        return {m.ou + m.du * on.u, m.ov + m.dv * on.v};
    };
    std::vector<Cell> cells(static_cast<std::size_t>(dm.w) * static_cast<std::size_t>(dm.h) *
                            static_cast<std::size_t>(dm.d));
    auto cellAt = [&](VPos p) -> Cell& {
        return cells[static_cast<std::size_t>(p.x) +
                     static_cast<std::size_t>(dm.w) * (static_cast<std::size_t>(p.y) +
                                                       static_cast<std::size_t>(dm.h) * static_cast<std::size_t>(p.z))];
    };

    // --- per pixel, exactly as SolidPixelWrapper.addPixel ---
    for (int face = 0; face < 6; ++face) {
        const UV sz = sizeUV(dm, face);
        for (int u = 0; u < sz.u; ++u) {
            for (int v = 0; v < sz.v; ++v) {
                const UV on{u, v};
                const UV t = texel(on, face);
                if (!px.present(t)) continue;
                ++out.pixelCount;
                const VPos vp = uvToXyz(on, dm, face);
                const bool solid = px.solid(t);
                std::uint8_t hide = 0;
                bool onBorder = false;
                bool backsideOverlaps = false;
                for (int nf = 0; nf < 6; ++nf) {
                    if (kAxis[nf] == kAxis[face]) continue;
                    const VPos np{vp.x + kStep[nf][0], vp.y + kStep[nf][1], vp.z + kStep[nf][2]};
                    const UV nuv = xyzToUv(np, dm, face);
                    if (onFace(nuv, sz)) {
                        const UV nt = texel(nuv, face);
                        if (px.present(nt)) {
                            if (!(solid && !px.solid(nt))) hide |= 1u << nf;
                        } else {
                            const VPos far{np.x + kStep[nf][0], np.y + kStep[nf][1], np.z + kStep[nf][2]};
                            UV fuv = xyzToUv(far, dm, face);
                            if (!onFace(fuv, sz)) {
                                fuv = xyzToUv(far, dm, nf);
                                if (onFace(fuv, sizeUV(dm, nf))) {
                                    const UV ft = texel(fuv, nf);
                                    if (px.present(ft) && !(solid && !px.solid(ft))) hide |= 1u << nf;
                                }
                            }
                        }
                    } else {
                        onBorder = true;
                        const UV buv = xyzToUv(vp, dm, nf);
                        if (onFace(buv, sizeUV(dm, nf)) && px.present(texel(buv, nf))) {
                            backsideOverlaps = true;
                            hide |= 1u << nf;
                        } else {
                            const VPos down{vp.x - kStep[face][0], vp.y - kStep[face][1], vp.z - kStep[face][2]};
                            const UV duv = xyzToUv(down, dm, nf);
                            if (onFace(duv, sizeUV(dm, nf)) && px.present(texel(duv, nf))) backsideOverlaps = true;
                        }
                    }
                }
                if (!onBorder || backsideOverlaps) hide |= 1u << kOpposite[face];
                if (opt.fastRender) hide |= 1u << face;
                if (!opt.hiddenFaceCulling) hide = opt.fastRender ? static_cast<std::uint8_t>(1u << face) : 0;

                Cell& cell = cellAt(vp);
                if (cell.count < cell.c.size()) {
                    cell.c[cell.count++] = Contribution{static_cast<std::uint8_t>(face), hide,
                                                        static_cast<std::uint16_t>(t.u), static_cast<std::uint16_t>(t.v)};
                }
            }
        }
    }

    const float inv = 1.0f / static_cast<float>(box.texelsPerUnit);
    const float ext = std::clamp(xf.extrusion, 0.05f, 8.0f);

    // --- merge coincident voxels and emit cubes ---
    for (int z = 0; z < dm.d; ++z) {
        for (int y = 0; y < dm.h; ++y) {
            for (int x = 0; x < dm.w; ++x) {
                const Cell& cell = cellAt({x, y, z});
                if (cell.count == 0) continue;
                VoxelCube cube;
                for (int dir = 0; dir < 6; ++dir) {
                    int best = -1;
                    int bestPrio = -1;
                    for (int i = 0; i < cell.count; ++i) {
                        const auto& c = cell.c[static_cast<std::size_t>(i)];
                        if (c.hide & (1u << dir)) continue;
                        const int p = priorityFor(c, dir);
                        if (p > bestPrio) {
                            bestPrio = p;
                            best = i;
                        }
                    }
                    if (best < 0) continue;
                    // A face that is some contributor's own (hidden) outer face stays hidden even if
                    // another contributor would show it as a cap: the shell or that voxel owns it.
                    bool ownedElsewhere = false;
                    for (int i = 0; i < cell.count; ++i) {
                        const auto& c = cell.c[static_cast<std::size_t>(i)];
                        if (c.face == dir && (c.hide & (1u << dir))) ownedElsewhere = true;
                    }
                    if (ownedElsewhere && opt.hiddenFaceCulling) continue;
                    const auto bf = static_cast<std::size_t>(kToBedrock[dir]);
                    cube.faceMask |= static_cast<std::uint8_t>(1u << bf);
                    cube.u[bf] = cell.c[static_cast<std::size_t>(best)].u;
                    cube.v[bf] = cell.c[static_cast<std::size_t>(best)].v;
                }
                if (cube.faceMask == 0) continue;

                // Cell bounds in Bedrock space (+Y up): Java row y counts down from the top.
                float lo[3] = {box.origin.x + static_cast<float>(x) * inv,
                               box.origin.y + static_cast<float>(dm.h - 1 - y) * inv,
                               box.origin.z + static_cast<float>(z) * inv};
                float hi[3] = {lo[0] + inv, lo[1] + inv, lo[2] + inv};
                for (int i = 0; i < cell.count; ++i) {
                    const int f = cell.c[static_cast<std::size_t>(i)].face;
                    const int axis = kAxis[f];
                    // Bedrock outward sign for the face that produced this pixel.
                    const int sign = (axis == 1) ? -kStep[f][1] : kStep[f][axis];
                    if (sign > 0) hi[axis] = lo[axis] + ext * inv;
                    else lo[axis] = hi[axis] - ext * inv;
                }
                const Vec3 a = placePoint({lo[0], lo[1], lo[2]}, box, xf);
                const Vec3 b = placePoint({hi[0], hi[1], hi[2]}, box, xf);
                cube.min = {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
                cube.size = {std::fabs(b.x - a.x), std::fabs(b.y - a.y), std::fabs(b.z - a.z)};
                for (int f = 0; f < 6; ++f) out.faceCount += (cube.faceMask >> f) & 1u;
                out.voxels.push_back(cube);
            }
        }
    }

    if (opt.fastRender && out.pixelCount > 0) {
        const float g = (ext - 1.0f) * inv;  // outer surfaces moved by the extrusion
        const Vec3 a = placePoint({box.origin.x - g, box.origin.y - g, box.origin.z - g}, box, xf);
        const Vec3 b = placePoint({box.origin.x + box.unitW() + g, box.origin.y + box.unitH() + g,
                                   box.origin.z + box.unitD() + g},
                                  box, xf);
        out.hasShell = true;
        out.shellMin = {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
        out.shellSize = {std::fabs(b.x - a.x), std::fabs(b.y - a.y), std::fabs(b.z - a.z)};
        out.faceCount += 6;
    }
    return out;
}

} // namespace skinlayers
