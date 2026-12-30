#pragma once
// geometry.humanoid.custom / customSlim as the game ships them (format 1.12.0). Used as the
// parent for skins that inherit from the vanilla humanoid and for skins without geometry data.

#include <string>

namespace skinlayers {

inline std::string vanillaGeometry(bool slim) {
    const std::string aw = slim ? "3" : "4";
    const std::string rArmX = slim ? "-7" : "-8";
    const std::string armY = slim ? "11.5" : "12";
    const std::string armPivotY = slim ? "21.5" : "22";
    std::string g = R"({"format_version":"1.12.0","minecraft:geometry":[{"description":{"identifier":")";
    g += slim ? "geometry.humanoid.customSlim" : "geometry.humanoid.custom";
    g += R"(","texture_width":64,"texture_height":64,"visible_bounds_width":1,"visible_bounds_height":2,"visible_bounds_offset":[0,1,0]},"bones":[)";
    g += R"({"name":"root","pivot":[0,0,0]},)";
    g += R"({"name":"waist","parent":"root","pivot":[0,12,0]},)";
    g += R"({"name":"body","parent":"waist","pivot":[0,24,0],"cubes":[{"origin":[-4,12,-2],"size":[8,12,4],"uv":[16,16]}]},)";
    g += R"({"name":"head","parent":"body","pivot":[0,24,0],"cubes":[{"origin":[-4,24,-4],"size":[8,8,8],"uv":[0,0]}]},)";
    g += R"({"name":"hat","parent":"head","pivot":[0,24,0],"cubes":[{"origin":[-4,24,-4],"size":[8,8,8],"uv":[32,0],"inflate":0.5}]},)";
    g += R"({"name":"cape","parent":"body","pivot":[0,24,3]},)";
    g += R"({"name":"leftArm","parent":"body","pivot":[5,)" + armPivotY + R"(,0],"cubes":[{"origin":[4,)" + armY + R"(,-2],"size":[)" + aw + R"(,12,4],"uv":[32,48]}]},)";
    g += R"({"name":"leftSleeve","parent":"leftArm","pivot":[5,)" + armPivotY + R"(,0],"cubes":[{"origin":[4,)" + armY + R"(,-2],"size":[)" + aw + R"(,12,4],"uv":[48,48],"inflate":0.25}]},)";
    g += R"({"name":"leftItem","parent":"leftArm","pivot":[6,15,1]},)";
    g += R"({"name":"rightArm","parent":"body","pivot":[-5,)" + armPivotY + R"(,0],"cubes":[{"origin":[)" + rArmX + "," + armY + R"(,-2],"size":[)" + aw + R"(,12,4],"uv":[40,16]}]},)";
    g += R"({"name":"rightSleeve","parent":"rightArm","pivot":[-5,)" + armPivotY + R"(,0],"cubes":[{"origin":[)" + rArmX + "," + armY + R"(,-2],"size":[)" + aw + R"(,12,4],"uv":[40,32],"inflate":0.25}]},)";
    g += R"({"name":"rightItem","parent":"rightArm","pivot":[-6,15,1],"locators":{"lead_hold":[-6,15,1]}},)";
    g += R"({"name":"leftLeg","parent":"root","pivot":[1.9,12,0],"cubes":[{"origin":[-0.1,0,-2],"size":[4,12,4],"uv":[16,48]}]},)";
    g += R"({"name":"leftPants","parent":"leftLeg","pivot":[1.9,12,0],"cubes":[{"origin":[-0.1,0,-2],"size":[4,12,4],"uv":[0,48],"inflate":0.25}]},)";
    g += R"({"name":"rightLeg","parent":"root","pivot":[-1.9,12,0],"cubes":[{"origin":[-3.9,0,-2],"size":[4,12,4],"uv":[0,16]}]},)";
    g += R"({"name":"rightPants","parent":"rightLeg","pivot":[-1.9,12,0],"cubes":[{"origin":[-3.9,0,-2],"size":[4,12,4],"uv":[0,32],"inflate":0.25}]},)";
    g += R"({"name":"jacket","parent":"body","pivot":[0,24,0],"cubes":[{"origin":[-4,12,-2],"size":[8,12,4],"uv":[16,32],"inflate":0.25}]})";
    g += "]}]}";
    return g;
}

} // namespace skinlayers
