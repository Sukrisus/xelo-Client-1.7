#include "skinlayers/core/Settings.hpp"

#include "skinlayers/core/SkinImage.hpp"

namespace skinlayers {

GeometrySettings defaultGeometrySettings() {
    GeometrySettings s;
    // Defaults reproduce the Java mod's Config + OffsetProvider values.
    s.parts[static_cast<int>(Part::Head)] = {true, 1.18f, 1.18f, 1.18f, 1.0f, 0.0f};
    s.parts[static_cast<int>(Part::Body)] = {true, 1.15f, 1.035f, 1.05f, 1.0f, 0.0f};
    for (Part p : {Part::RightArm, Part::LeftArm, Part::RightLeg, Part::LeftLeg})
        s.parts[static_cast<int>(p)] = {true, 1.15f, 1.035f, 1.15f, 1.0f, 0.0f};
    return s;
}

std::uint64_t GeometrySettings::geometryHash(bool forLocalSkin) const noexcept {
    std::uint64_t h = 0xcbf29ce484222325ull;
    auto mix = [&h](const void* p, std::size_t n) { h = fnv1a64(p, n, h); };
    const bool on = voxelsFor(forLocalSkin);
    mix(&on, sizeof on);
    if (!on) return h;
    mix(&firstPersonSleeves, sizeof firstPersonSleeves);
    mix(&globalVoxelScale, sizeof globalVoxelScale);
    mix(&globalExtrusion, sizeof globalExtrusion);
    for (const auto& p : parts) {
        mix(&p.enabled, sizeof p.enabled);
        mix(&p.voxelSize, sizeof p.voxelSize);
        mix(&p.heightScale, sizeof p.heightScale);
        mix(&p.widthScale, sizeof p.widthScale);
        mix(&p.extrusion, sizeof p.extrusion);
        mix(&p.offset, sizeof p.offset);
    }
    mix(&distanceBucket, sizeof distanceBucket);
    mix(&respectArmor, sizeof respectArmor);
    mix(&paperDoll3D, sizeof paperDoll3D);
    mix(&visibilityRules, sizeof visibilityRules);
    mix(&alphaCutoff, sizeof alphaCutoff);
    mix(&translucentAsSolid, sizeof translucentAsSolid);
    mix(&keepFlatLayer, sizeof keepFlatLayer);
    mix(&customGeometry, sizeof customGeometry);
    mix(&hdSkins, sizeof hdSkins);
    mix(&personaSkins, sizeof personaSkins);
    mix(&fastRender, sizeof fastRender);
    mix(&hiddenFaceCulling, sizeof hiddenFaceCulling);
    const std::uint32_t generatorVersion = 2;  // bump when the generated geometry format changes
    mix(&generatorVersion, sizeof generatorVersion);
    return h;
}

} // namespace skinlayers
