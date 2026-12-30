#include "skinlayers/core/ConfigModel.hpp"

#include <algorithm>
#include <cmath>

#include "skinlayers/core/VisibilityRules.hpp"

namespace skinlayers {
namespace {

float clampf(float v, float lo, float hi, float fallback) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

void normalizePart(PartConfig& p, const PartConfig& def) {
    p.voxelSize = clampf(p.voxelSize, 0.8f, 1.6f, def.voxelSize);
    p.heightScale = clampf(p.heightScale, 0.9f, 1.3f, def.heightScale);
    p.widthScale = clampf(p.widthScale, 0.8f, 1.6f, def.widthScale);
    p.extrusion = clampf(p.extrusion, 0.25f, 3.0f, def.extrusion);
    p.offset = clampf(p.offset, -0.5f, 2.0f, def.offset);
}

int snapDistance(int blocks) { return rules::distanceForBucket(rules::bucketForDistance(blocks)); }

void normalizeLook(LookConfig& l) {
    const LookConfig def;
    l.globalVoxelScale = clampf(l.globalVoxelScale, 0.8f, 1.3f, def.globalVoxelScale);
    l.globalExtrusion = clampf(l.globalExtrusion, 0.5f, 2.0f, def.globalExtrusion);
    normalizePart(l.head, def.head);
    normalizePart(l.body, def.body);
    normalizePart(l.rightArm, def.rightArm);
    normalizePart(l.leftArm, def.leftArm);
    normalizePart(l.rightLeg, def.rightLeg);
    normalizePart(l.leftLeg, def.leftLeg);
    l.renderDistance = snapDistance(std::clamp(l.renderDistance, 0, 64));
}

PartSettings toPart(const PartConfig& p) {
    return {p.enabled, p.voxelSize, p.heightScale, p.widthScale, p.extrusion, p.offset};
}

bool samePart(const PartConfig& a, const PartConfig& b) {
    auto eq = [](float x, float y) { return std::fabs(x - y) < 1e-4f; };
    return a.enabled == b.enabled && eq(a.voxelSize, b.voxelSize) && eq(a.heightScale, b.heightScale) &&
           eq(a.widthScale, b.widthScale) && eq(a.extrusion, b.extrusion) && eq(a.offset, b.offset);
}

} // namespace

LookConfig lookOf(const SkinLayersConfig& c) {
    LookConfig l;
    l.saved = true;
    l.globalVoxelScale = c.globalVoxelScale;
    l.globalExtrusion = c.globalExtrusion;
    l.head = c.head;
    l.body = c.body;
    l.rightArm = c.rightArm;
    l.leftArm = c.leftArm;
    l.rightLeg = c.rightLeg;
    l.leftLeg = c.leftLeg;
    l.linkArms = c.linkArms;
    l.linkLegs = c.linkLegs;
    l.renderDistance = c.renderDistance;
    l.respectArmor = c.respectArmor;
    l.keepFlatLayer = c.keepFlatLayer;
    l.fastRender = c.fastRender;
    return l;
}

void applyLook(SkinLayersConfig& c, const LookConfig& look) {
    c.globalVoxelScale = look.globalVoxelScale;
    c.globalExtrusion = look.globalExtrusion;
    c.head = look.head;
    c.body = look.body;
    c.rightArm = look.rightArm;
    c.leftArm = look.leftArm;
    c.rightLeg = look.rightLeg;
    c.leftLeg = look.leftLeg;
    c.linkArms = look.linkArms;
    c.linkLegs = look.linkLegs;
    c.renderDistance = look.renderDistance;
    c.respectArmor = look.respectArmor;
    c.keepFlatLayer = look.keepFlatLayer;
    c.fastRender = look.fastRender;
}

bool sameLook(const LookConfig& a, const LookConfig& b) {
    auto eq = [](float x, float y) { return std::fabs(x - y) < 1e-4f; };
    return eq(a.globalVoxelScale, b.globalVoxelScale) && eq(a.globalExtrusion, b.globalExtrusion) &&
           samePart(a.head, b.head) && samePart(a.body, b.body) && samePart(a.rightArm, b.rightArm) &&
           samePart(a.leftArm, b.leftArm) && samePart(a.rightLeg, b.rightLeg) && samePart(a.leftLeg, b.leftLeg) &&
           a.linkArms == b.linkArms && a.linkLegs == b.linkLegs && a.renderDistance == b.renderDistance &&
           a.respectArmor == b.respectArmor && a.keepFlatLayer == b.keepFlatLayer && a.fastRender == b.fastRender;
}

void normalize(SkinLayersConfig& c) {
    const SkinLayersConfig def;
    c.version = def.version;
    c.preset = std::clamp(c.preset, 0, 32);
    c.globalVoxelScale = clampf(c.globalVoxelScale, 0.8f, 1.3f, def.globalVoxelScale);
    c.globalExtrusion = clampf(c.globalExtrusion, 0.5f, 2.0f, def.globalExtrusion);
    c.renderDistance = snapDistance(std::clamp(c.renderDistance, 0, 64));
    normalizePart(c.head, def.head);
    normalizePart(c.body, def.body);
    normalizePart(c.rightArm, def.rightArm);
    normalizePart(c.leftArm, def.leftArm);
    normalizePart(c.rightLeg, def.rightLeg);
    normalizePart(c.leftLeg, def.leftLeg);
    normalizeLook(c.slot1);
    normalizeLook(c.slot2);
    normalizeLook(c.slot3);
    c.alphaCutoff = std::clamp(c.alphaCutoff, 1, 255);
    c.cacheLimitMb = std::clamp(c.cacheLimitMb, 2, 128);
    c.databaseLimitMb = std::clamp(c.databaseLimitMb, 4, 256);
}

GeometrySettings toGeometrySettings(const SkinLayersConfig& in, bool localSkin) {
    SkinLayersConfig c = in;
    if (!localSkin && c.othersUseDefaults) applyLook(c, LookConfig{});
    GeometrySettings s;
    s.enabled = c.enabled;
    s.renderLocalPlayer = c.renderLocalPlayer;
    s.renderOtherPlayers = c.renderOtherPlayers;
    s.firstPersonSleeves = c.firstPersonSleeves;
    s.globalVoxelScale = c.globalVoxelScale;
    s.globalExtrusion = c.globalExtrusion;
    s.parts[static_cast<int>(Part::Head)] = toPart(c.head);
    s.parts[static_cast<int>(Part::Body)] = toPart(c.body);
    const PartConfig& la = c.linkArms ? c.rightArm : c.leftArm;
    const PartConfig& ll = c.linkLegs ? c.rightLeg : c.leftLeg;
    s.parts[static_cast<int>(Part::RightArm)] = toPart(c.rightArm);
    s.parts[static_cast<int>(Part::LeftArm)] = toPart(la);
    s.parts[static_cast<int>(Part::RightLeg)] = toPart(c.rightLeg);
    s.parts[static_cast<int>(Part::LeftLeg)] = toPart(ll);
    // Enable toggles stay independent even when sizes are linked.
    s.parts[static_cast<int>(Part::LeftArm)].enabled = c.leftArm.enabled;
    s.parts[static_cast<int>(Part::LeftLeg)].enabled = c.leftLeg.enabled;
    s.distanceBucket = rules::bucketForDistance(c.renderDistance);
    s.respectArmor = c.respectArmor;
    s.paperDoll3D = c.paperDoll3D;
    s.alphaCutoff = c.alphaCutoff;
    s.translucentAsSolid = c.translucentAsSolid;
    s.keepFlatLayer = c.keepFlatLayer;
    s.customGeometry = c.customGeometry;
    s.hdSkins = c.hdSkins;
    s.personaSkins = c.personaSkins;
    s.fastRender = c.fastRender;
    s.hiddenFaceCulling = c.hiddenFaceCulling;
    return s;
}

} // namespace skinlayers
