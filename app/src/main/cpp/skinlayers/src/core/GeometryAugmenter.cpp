#include "skinlayers/core/GeometryAugmenter.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>

#include <nlohmann/json.hpp>

#include "skinlayers/core/VanillaGeometry.hpp"
#include "skinlayers/core/VisibilityRules.hpp"
#include "skinlayers/core/VoxelMesher.hpp"

namespace skinlayers {
namespace {

using json = nlohmann::json;

constexpr std::string_view kWideId = "geometry.humanoid.custom";
constexpr std::string_view kSlimId = "geometry.humanoid.customSlim";

struct PartInfo {
    Part part;
    const char* tag;               // bone-name segment
    rules::ArmorGroup armor;
    std::array<const char*, 3> names;  // accepted layer bone names (case-insensitive)
};

constexpr std::array<PartInfo, kPartCount> kParts{{
    {Part::Head, "head", rules::ArmorGroup::Head, {"hat", "headwear", nullptr}},
    {Part::Body, "body", rules::ArmorGroup::Torso, {"jacket", "bodywear", nullptr}},
    {Part::RightArm, "rarm", rules::ArmorGroup::Torso, {"rightsleeve", nullptr, nullptr}},
    {Part::LeftArm, "larm", rules::ArmorGroup::Torso, {"leftsleeve", nullptr, nullptr}},
    {Part::RightLeg, "rleg", rules::ArmorGroup::Legs, {"rightpants", "rightpantsleg", nullptr}},
    {Part::LeftLeg, "lleg", rules::ArmorGroup::Legs, {"leftpants", "leftpantsleg", nullptr}},
}};

const PartInfo* partForBone(std::string_view name) {
    std::string lower(name);
    for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const auto& p : kParts)
        for (const char* n : p.names)
            if (n && lower == n) return &p;
    return nullptr;
}

bool isArm(Part p) { return p == Part::RightArm || p == Part::LeftArm; }

double r4(double v) { return std::round(v * 10000.0) / 10000.0; }

std::optional<Vec3> vec3(const json& j) {
    if (!j.is_array() || j.size() != 3) return std::nullopt;
    for (const auto& e : j)
        if (!e.is_number()) return std::nullopt;
    return Vec3{j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}

std::optional<int> asTexels(double units, int s) {
    const double t = units * s;
    const double r = std::round(t);
    if (std::fabs(t - r) > 1e-3) return std::nullopt;
    return static_cast<int>(r);
}

json uvFace(double u, double v, double su, double sv) {
    return json{{"uv", {r4(u), r4(v)}}, {"uv_size", {r4(su), r4(sv)}}};
}

json cubeJson(const Vec3& mn, const Vec3& sz) {
    json c;
    c["origin"] = {r4(mn.x), r4(mn.y), r4(mn.z)};
    c["size"] = {r4(sz.x), r4(sz.y), r4(sz.z)};
    return c;
}

json shellJson(const PartMesh& m, const LayerBox& b) {
    json c = cubeJson(m.shellMin, m.shellSize);
    json uv = json::object();
    for (int f = 0; f < 6; ++f) {
        const UvRect& r = b.shellUv[static_cast<std::size_t>(f)];
        if (r.su == 0.0f || r.sv == 0.0f) continue;  // face absent in the source cube
        uv[kBFaceKeys[static_cast<std::size_t>(f)]] = uvFace(r.u, r.v, r.su, r.sv);
    }
    c["uv"] = std::move(uv);
    return c;
}

json voxelJson(const VoxelCube& v, int s) {
    json c = cubeJson(v.min, v.size);
    json uv = json::object();
    const double k = 1.0 / s;
    for (int f = 0; f < 6; ++f) {
        if (!(v.faceMask & (1u << f))) continue;
        uv[kBFaceKeys[static_cast<std::size_t>(f)]] =
            uvFace(v.u[static_cast<std::size_t>(f)] * k, v.v[static_cast<std::size_t>(f)] * k, k, k);
    }
    c["uv"] = std::move(uv);
    return c;
}

std::string identifierOf(const json& geo) {
    if (auto d = geo.find("description"); d != geo.end() && d->is_object()) {
        if (auto id = d->find("identifier"); id != d->end() && id->is_string()) return id->get<std::string>();
    }
    return {};
}

double texSize(const json& geo, const char* key, double fallback) {
    if (auto d = geo.find("description"); d != geo.end() && d->is_object()) {
        if (auto t = d->find(key); t != d->end() && t->is_number()) return t->get<double>();
    }
    return fallback;
}

// Bedrock face <-> Java direction (see VoxelMesher.cpp).
constexpr int kJavaOf[6] = {/*North*/ 2, /*South*/ 3, /*East*/ 4, /*West*/ 5, /*Up*/ 0, /*Down*/ 1};

// Reads one outer-layer cube into a LayerBox (texel space).
bool layerFromCube(const json& c, int s, LayerBox& out, float& inflate, std::string& why) {
    if (!c.is_object()) return why = "cube is not an object", false;
    auto origin = c.contains("origin") ? vec3(c["origin"]) : std::nullopt;
    auto size = c.contains("size") ? vec3(c["size"]) : std::nullopt;
    if (!origin || !size) return why = "cube without origin/size", false;
    if (auto r = c.find("rotation"); r != c.end()) {
        auto rv = vec3(*r);
        if (!rv || std::fabs(rv->x) + std::fabs(rv->y) + std::fabs(rv->z) > 1e-4f) return why = "rotated cube", false;
    }
    if (c.value("mirror", false)) return why = "mirrored cube", false;
    auto tw = asTexels(size->x, s), th = asTexels(size->y, s), td = asTexels(size->z, s);
    if (!tw || !th || !td || *tw < 1 || *th < 1 || *td < 1 || *tw > kMaxLayerTexels || *th > kMaxLayerTexels ||
        *td > kMaxLayerTexels)
        return why = "cube size not on the texel grid", false;
    inflate = c.contains("inflate") && c["inflate"].is_number() ? c["inflate"].get<float>() : 0.0f;

    auto uv = c.find("uv");
    if (uv == c.end()) return why = "cube without uv", false;
    if (uv->is_array()) {
        if (uv->size() != 2 || !(*uv)[0].is_number() || !(*uv)[1].is_number()) return why = "bad box uv", false;
        auto u0 = asTexels((*uv)[0].get<double>(), s), v0 = asTexels((*uv)[1].get<double>(), s);
        if (!u0 || !v0) return why = "box uv not on the texel grid", false;
        out = boxUvLayer(*origin, *tw, *th, *td, *u0, *v0, s);
        return true;
    }
    if (!uv->is_object()) return why = "bad uv", false;
    // Per-face UV: every present face must map 1:1 onto texels (no stretching).
    out = LayerBox{};
    out.origin = *origin;
    out.w = *tw;
    out.h = *th;
    out.d = *td;
    out.texelsPerUnit = s;
    const int dims[6][2] = {{*tw, *th}, {*tw, *th}, {*td, *th}, {*td, *th}, {*tw, *td}, {*tw, *td}};
    int present = 0;
    for (int bf = 0; bf < 6; ++bf) {
        FaceMap& fm = out.faces[static_cast<std::size_t>(kJavaOf[bf])];
        fm = FaceMap{-100000, -100000, 1, 1};  // absent face: samples nothing
        auto f = uv->find(kBFaceKeys[static_cast<std::size_t>(bf)]);
        if (f == uv->end() || !f->is_object()) continue;
        auto p = f->find("uv");
        if (p == f->end() || !p->is_array() || p->size() != 2 || !(*p)[0].is_number() || !(*p)[1].is_number())
            return why = "bad per-face uv", false;
        const double u = (*p)[0].get<double>(), v = (*p)[1].get<double>();
        double su = dims[bf][0] / static_cast<double>(s), sv = dims[bf][1] / static_cast<double>(s);
        if (auto z = f->find("uv_size"); z != f->end()) {
            if (!z->is_array() || z->size() != 2 || !(*z)[0].is_number() || !(*z)[1].is_number())
                return why = "bad uv_size", false;
            su = (*z)[0].get<double>();
            sv = (*z)[1].get<double>();
        }
        auto au = asTexels(std::fabs(su), s), av = asTexels(std::fabs(sv), s);
        if (!au || !av || *au != dims[bf][0] || *av != dims[bf][1]) return why = "stretched per-face uv", false;
        auto mu = asTexels(u + std::min(0.0, su), s), mv = asTexels(v + std::min(0.0, sv), s);
        if (!mu || !mv) return why = "per-face uv not on the texel grid", false;
        const int expectV = bf == static_cast<int>(BFace::Down) ? -1 : 1;  // box-UV orientation
        fm.du = su > 0 ? 1 : -1;
        fm.dv = (sv > 0 ? 1 : -1) == expectV ? 1 : -1;
        fm.ou = fm.du > 0 ? *mu : *mu + dims[bf][0] - 1;
        fm.ov = fm.dv > 0 ? *mv : *mv + dims[bf][1] - 1;
        out.shellUv[static_cast<std::size_t>(bf)] = UvRect{static_cast<float>(u), static_cast<float>(v),
                                                           static_cast<float>(su), static_cast<float>(sv)};
        ++present;
    }
    if (present == 0) return why = "cube has no faces", false;
    return true;
}

LayerTransform transformFor(Part part, const PartSettings& ps, const GeometrySettings& gs, const Vec3& bonePivot) {
    LayerTransform xf;
    const float g = std::clamp(gs.globalVoxelScale, 0.5f, 2.0f);
    switch (part) {
    case Part::Head:
        xf.scale = {ps.voxelSize * g, ps.voxelSize * g, ps.voxelSize * g};
        xf.pivotMode = PivotMode::BoxCenter;
        xf.preShiftY = 0.04f;  // Java: mesh rotationOffset 0.6 down, then translate 0.04 blocks up
        break;
    case Part::Body:
        xf.scale = {ps.widthScale * g, ps.heightScale * g, ps.voxelSize * g};
        xf.preShiftY = 0.2f;  // Shape.BODY yOffsetMagicValue
        break;
    case Part::RightArm:
    case Part::LeftArm:
        xf.scale = {ps.voxelSize * g, ps.heightScale * g, ps.voxelSize * g};
        xf.preShiftY = 0.1f;  // Shape.ARMS yOffsetMagicValue
        break;
    default:
        xf.scale = {ps.voxelSize * g, ps.heightScale * g, ps.voxelSize * g};
        xf.preShiftY = 0.2f;  // Shape.LEGS yOffsetMagicValue
        break;
    }
    xf.bonePivot = bonePivot;
    xf.extrusion = std::clamp(ps.extrusion * gs.globalExtrusion, 0.1f, 4.0f);
    xf.offset = std::clamp(ps.offset, -1.0f, 4.0f);
    return xf;
}

// Clearance between the original cube and the voxel shell (for keeping the flat layer inside).
float shellClearance(const LayerBox& b, const LayerTransform& xf) {
    const float g = (xf.extrusion - 1.0f) / static_cast<float>(b.texelsPerUnit);
    const float W = b.unitW(), H = b.unitH(), D = b.unitD();
    const Vec3 a = placePoint({b.origin.x - g, b.origin.y - g, b.origin.z - g}, b, xf);
    const Vec3 c = placePoint({b.origin.x + W + g, b.origin.y + H + g, b.origin.z + D + g}, b, xf);
    const float lo[3] = {b.origin.x - std::min(a.x, c.x), b.origin.y - std::min(a.y, c.y),
                         b.origin.z - std::min(a.z, c.z)};
    const float hi[3] = {std::max(a.x, c.x) - (b.origin.x + W), std::max(a.y, c.y) - (b.origin.y + H),
                         std::max(a.z, c.z) - (b.origin.z + D)};
    float m = lo[0];
    for (float v : lo) m = std::min(m, v);
    for (float v : hi) m = std::min(m, v);
    return m;
}

bool isVanillaLayerLayout(const json& bones) {
    // geometry.humanoid.custom/customSlim: one box-UV cube per layer bone at the vanilla UVs.
    static const std::pair<const char*, std::array<int, 2>> kUv[] = {
        {"hat", {32, 0}},  {"jacket", {16, 32}},   {"rightSleeve", {40, 32}},
        {"leftSleeve", {48, 48}}, {"rightPants", {0, 32}}, {"leftPants", {0, 48}}};
    for (const auto& [name, uv] : kUv) {
        bool found = false;
        for (const auto& b : bones) {
            if (!b.is_object() || b.value("name", std::string{}) != name) continue;
            const auto c = b.find("cubes");
            if (c == b.end() || !c->is_array() || c->size() != 1) return false;
            const auto u = (*c)[0].find("uv");
            if (u == (*c)[0].end() || !u->is_array() || u->size() != 2) return false;
            if ((*u)[0] != uv[0] || (*u)[1] != uv[1]) return false;
            found = true;
        }
        if (!found) return false;
    }
    return true;
}

struct PatchContext {
    const AugmentRequest& req;
    AugmentStats& stats;
    void skip(std::string reason) {
        if (stats.skipReason.empty()) stats.skipReason = std::move(reason);
    }
};

bool patchGeometry(json& geo, PatchContext& ctx) {
    const auto& gs = *ctx.req.settings;
    ++ctx.stats.geometriesSeen;
    const std::string id = identifierOf(geo);
    ctx.stats.identifier = id;
    const bool vanillaId = id == kWideId || id == kSlimId;
    auto bonesIt = geo.find("bones");
    if (bonesIt == geo.end() || !bonesIt->is_array()) {
        ctx.skip("geometry has no bones");
        return false;
    }
    json& bones = *bonesIt;
    const bool vanillaLayout = isVanillaLayerLayout(bones);
    ctx.stats.customLayout = !vanillaLayout;
    if (!gs.customGeometry && (!vanillaId || !vanillaLayout)) {
        ctx.skip("custom geometry " + id + " (enable Custom & remodeled geometry)");
        return false;
    }

    const SkinImage& img = *ctx.req.skin;
    const double texW = texSize(geo, "texture_width", 64), texH = texSize(geo, "texture_height", 64);
    if (texW < 1 || texH < 1 || std::fmod(img.width(), texW) != 0.0 || std::fmod(img.height(), texH) != 0.0) {
        ctx.skip("texture size does not match the geometry");
        return false;
    }
    const int s = static_cast<int>(img.width() / texW);
    if (s < 1 || s > 4 || static_cast<int>(img.height() / texH) != s) {
        ctx.skip("texture/geometry scale mismatch");
        return false;
    }
    if (s > 1 && !gs.hdSkins) {
        ctx.skip("HD skin (enable HD skins)");
        return false;
    }
    ctx.stats.texelsPerUnit = s;

    MesherOptions mo;
    mo.alphaCutoff = gs.alphaCutoff;
    mo.translucentAsSolid = gs.translucentAsSolid;
    mo.hiddenFaceCulling = gs.hiddenFaceCulling;
    mo.fastRender = gs.fastRender;

    bool patched = false;
    std::vector<json> extraBones;
    std::array<int, kPartCount> partUses{};
    for (auto& bone : bones) {
        if (!bone.is_object() || !bone.contains("name") || !bone["name"].is_string()) continue;
        const std::string boneName = bone["name"].get<std::string>();
        if (boneName.rfind("3dsl_", 0) == 0) continue;
        const PartInfo* info = partForBone(boneName);
        if (!info) continue;
        auto cubesIt = bone.find("cubes");
        if (cubesIt == bone.end() || !cubesIt->is_array() || cubesIt->empty()) continue;
        if (info->part == Part::LeftArm || info->part == Part::RightArm) {
            const auto& c0 = (*cubesIt)[0];
            if (c0.contains("size") && c0["size"].is_array() && c0["size"].size() == 3 && c0["size"][0].is_number())
                ctx.stats.slim = c0["size"][0].get<double>() < 3.5;
        }
        const PartSettings& ps = gs.parts[static_cast<std::size_t>(info->part)];
        if (!ps.enabled) continue;

        Vec3 pivot{};
        if (bone.contains("pivot")) {
            if (auto pv = vec3(bone["pivot"])) pivot = *pv;
        }
        const LayerTransform xfBase = transformFor(info->part, ps, gs, pivot);

        json keep = json::array();   // cubes that stay in the original bone
        json flat = json::array();   // supported cubes in their flat form (inflate reduced)
        json voxels = json::array();
        int partCubes = 0, partFaces = 0;
        for (const auto& c : *cubesIt) {
            ++ctx.stats.layerCubes;
            LayerBox box;
            float inflate = 0.0f;
            std::string why;
            if (!layerFromCube(c, s, box, inflate, why)) {
                ++ctx.stats.layerCubesSkipped;
                ctx.skip(boneName + ": " + why);
                keep.push_back(c);
                continue;
            }
            LayerTransform xf = xfBase;
            const PartMesh mesh = buildPartMesh(img, box, xf, mo);
            json f = c;
            if (mesh.pixelCount == 0) {  // nothing on this cube: the flat cube renders nothing either
                keep.push_back(std::move(f));
                continue;
            }
            const float clearance = shellClearance(box, xf);
            if (clearance > 0.02f) f["inflate"] = r4(std::min(inflate, clearance - 0.01f));
            flat.push_back(std::move(f));
            if (mesh.hasShell) voxels.push_back(shellJson(mesh, box));
            for (const auto& v : mesh.voxels) voxels.push_back(voxelJson(v, s));
            partCubes += static_cast<int>(mesh.voxels.size()) + (mesh.hasShell ? 1 : 0);
            partFaces += static_cast<int>(mesh.faceCount);
        }
        if (voxels.empty()) continue;

        const json parentPivot = {r4(pivot.x), r4(pivot.y), r4(pivot.z)};
        auto childBone = [&](std::string name, json cubes) {
            json b = json::object();
            b["name"] = std::move(name);
            b["parent"] = boneName;
            b["pivot"] = parentPivot;
            b["cubes"] = std::move(cubes);
            return b;
        };

        if (gs.visibilityRules) {
            rules::VisCode code;
            code.t = gs.distanceBucket;
            code.a = gs.respectArmor;
            code.g = info->armor;
            code.u = gs.paperDoll3D;
            code.p = gs.firstPersonSleeves;
            const int idx = partUses[static_cast<std::size_t>(info->part)]++;
            if (isArm(info->part)) {
                // The first-person arm draws the vanilla sleeve bone itself, not child bones: the
                // sleeve keeps whatever first person should show (voxels, or the flat sleeve when
                // 3D first-person sleeves are off); the other variant goes to a rule-driven child.
                if (gs.firstPersonSleeves) {
                    for (auto& v : voxels) keep.push_back(std::move(v));
                    if (gs.keepFlatLayer) {
                        for (auto& f : flat) keep.push_back(std::move(f));
                    } else {
                        extraBones.push_back(childBone(rules::boneName(false, info->tag, code, idx), std::move(flat)));
                    }
                } else {
                    for (auto& f : flat) keep.push_back(std::move(f));
                    extraBones.push_back(childBone(rules::boneName(true, info->tag, code, idx), std::move(voxels)));
                }
            } else {
                extraBones.push_back(childBone(rules::boneName(true, info->tag, code, idx), std::move(voxels)));
                if (gs.keepFlatLayer) {
                    for (auto& f : flat) keep.push_back(std::move(f));
                } else {
                    extraBones.push_back(childBone(rules::boneName(false, info->tag, code, idx), std::move(flat)));
                }
            }
            bone["cubes"] = std::move(keep);
        } else if (isArm(info->part) && !gs.firstPersonSleeves) {
            // First person shows only the *Sleeve bones: keep the flat sleeve there and put the voxels
            // in a separate bone that encloses it.
            for (auto& f : flat) keep.push_back(std::move(f));
            bone["cubes"] = std::move(keep);
            const std::string_view extra =
                info->part == Part::RightArm ? kThirdPersonRightSleeveBone : kThirdPersonLeftSleeveBone;
            extraBones.push_back(childBone(std::string(extra), std::move(voxels)));
        } else {
            if (gs.keepFlatLayer)
                for (auto& f : flat) voxels.push_back(std::move(f));
            for (auto& k : keep) voxels.push_back(std::move(k));
            bone["cubes"] = std::move(voxels);
        }
        patched = true;
        ++ctx.stats.partsPatched;
        ctx.stats.voxelCubes += partCubes;
        ctx.stats.faces += partFaces;
    }
    for (auto& b : extraBones) bones.push_back(std::move(b));
    if (patched) ++ctx.stats.geometriesPatched;
    else if (ctx.stats.skipReason.empty()) ctx.skip("no outer-layer bones (hat/jacket/sleeves/pants)");
    return patched;
}

// Merges inherited bones: parent bones first, child bones replace same-named ones.
json mergeBones(const json& parentBones, const json& childBones) {
    json out = json::array();
    for (const auto& pb : parentBones) {
        bool overridden = false;
        if (pb.is_object() && pb.contains("name"))
            for (const auto& cb : childBones)
                if (cb.is_object() && cb.value("name", std::string{}) == pb["name"].get<std::string>()) overridden = true;
        if (!overridden) out.push_back(pb);
    }
    for (const auto& cb : childBones) out.push_back(cb);
    return out;
}

const json* vanillaParent(std::string_view parentId) {
    static const json wide = json::parse(vanillaGeometry(false))["minecraft:geometry"][0];
    static const json slim = json::parse(vanillaGeometry(true))["minecraft:geometry"][0];
    if (parentId == kWideId) return &wide;
    if (parentId == kSlimId) return &slim;
    return nullptr;
}

// format_version "1.8.0"/"1.10.0" document -> 1.12.0 list, resolving "child:parent" inheritance
// against the same document and the vanilla humanoid.
bool convertLegacy(json& root, PatchContext& ctx) {
    struct Item {
        std::string id, parent;
        const json* src;
    };
    std::vector<Item> items;
    for (auto it = root.begin(); it != root.end(); ++it) {
        const std::string& key = it.key();
        if (key.rfind("geometry.", 0) != 0 || !it->is_object()) continue;
        const auto colon = key.find(':');
        items.push_back({key.substr(0, colon), colon == std::string::npos ? std::string{} : key.substr(colon + 1), &*it});
    }
    if (items.empty()) return false;

    auto bonesOf = [&](const Item& item, auto&& self, int depth) -> std::optional<json> {
        json bones = item.src->value("bones", json::array());
        for (auto& b : bones) {
            if (!b.is_object()) continue;
            if (b.value("mirror", false) && b.contains("cubes") && b["cubes"].is_array())
                for (auto& c : b["cubes"])
                    if (c.is_object() && !c.contains("mirror")) c["mirror"] = true;
        }
        if (item.parent.empty()) return bones;
        if (depth > 8) return std::nullopt;
        for (const auto& other : items)
            if (other.id == item.parent) {
                auto pb = self(other, self, depth + 1);
                if (!pb) return std::nullopt;
                return mergeBones(*pb, bones);
            }
        if (const json* v = vanillaParent(item.parent)) return mergeBones((*v)["bones"], bones);
        return std::nullopt;
    };

    json list = json::array();
    for (const auto& item : items) {
        auto bones = bonesOf(item, bonesOf, 0);
        if (!bones) {
            ctx.skip("unknown parent geometry " + item.parent);
            continue;
        }
        if (!item.parent.empty()) ctx.stats.inherited = true;
        const json& src = *item.src;
        json geo = json::object();
        json desc = json::object();
        desc["identifier"] = item.id;
        desc["texture_width"] = src.value("texturewidth", 64);
        desc["texture_height"] = src.value("textureheight", 64);
        for (const char* k : {"visible_bounds_width", "visible_bounds_height", "visible_bounds_offset"})
            if (src.contains(k)) desc[k] = src[k];
        geo["description"] = std::move(desc);
        geo["bones"] = std::move(*bones);
        list.push_back(std::move(geo));
    }
    if (list.empty()) return false;
    json modern = json::object();
    modern["format_version"] = "1.12.0";
    modern["minecraft:geometry"] = std::move(list);
    root = std::move(modern);
    ctx.stats.convertedLegacy = true;
    return true;
}

bool versionAtLeast(const std::string& v, int major, int minor) {
    int a = 0, b = 0;
    if (std::sscanf(v.c_str(), "%d.%d", &a, &b) < 1) return false;
    return a > major || (a == major && b >= minor);
}

std::string_view baseName(std::string_view id) {
    const auto colon = id.find(':');
    return colon == std::string_view::npos ? id : id.substr(0, colon);
}

} // namespace

std::optional<AugmentResult> augmentGeometry(const AugmentRequest& req, AugmentStats* failureStats) {
    AugmentResult result;
    PatchContext ctx{req, result.stats};
    auto fail = [&](std::string why) -> std::optional<AugmentResult> {
        ctx.skip(std::move(why));
        if (failureStats) *failureStats = result.stats;
        return std::nullopt;
    };
    if (!req.skin || !req.settings) return fail("internal: missing input");
    if (!req.settings->voxelsFor(req.localSkin)) return fail("disabled for this player");
    if (req.geometryJson.empty()) return fail("skin has no embedded geometry");

    json root = json::parse(req.geometryJson.begin(), req.geometryJson.end(), nullptr, false, true);
    if (root.is_discarded() || !root.is_object()) return fail("geometry is not valid JSON");

    if (!root.contains("minecraft:geometry")) {
        const std::string fv = root.value("format_version", std::string{});
        if (!fv.empty() && versionAtLeast(fv, 1, 12)) return fail("geometry document without minecraft:geometry");
        if (!convertLegacy(root, ctx)) return fail("no usable legacy geometry");
    }
    auto geos = root.find("minecraft:geometry");
    if (geos == root.end() || !geos->is_array()) return fail("minecraft:geometry is not a list");

    const std::string_view want = baseName(req.geometryName);
    bool any = false;
    bool matchedName = false;
    for (auto& geo : *geos) {
        if (!geo.is_object()) continue;
        if (!want.empty() && identifierOf(geo) != want) continue;
        matchedName = true;
        if (patchGeometry(geo, ctx)) any = true;
    }
    if (!matchedName) {
        // Name not found (e.g. the skin renders a pack-provided model): try every geometry.
        for (auto& geo : *geos)
            if (geo.is_object() && patchGeometry(geo, ctx)) any = true;
    }
    if (!any) return fail("nothing to voxelize");
    // Per-face UVs need format >= 1.12.0.
    if (!versionAtLeast(root.value("format_version", std::string{}), 1, 12)) root["format_version"] = "1.12.0";
    result.json = root.dump();
    return result;
}

} // namespace skinlayers
