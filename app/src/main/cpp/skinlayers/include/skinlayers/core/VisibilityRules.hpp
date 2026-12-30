#pragma once
// Per-player, per-frame visibility of the 3D layers, evaluated by the game itself.
//
// Bedrock render controllers carry `part_visibility` rules (bone-name glob -> Molang). The game
// evaluates them for every actor every frame, so distance LOD, armor and paper-doll switching can
// be expressed as Molang. Rules are injected once into the player render controllers when the
// game parses them; the settings that vary (distance, armor, paper doll, first-person sleeves) are
// encoded into the generated bone NAMES, so changing a setting only regenerates the skin geometry.
//
// Bone names: 3dsl_<v|f>_<part>_t<T>a<A>g<G>u<U>p<P>[_<n>]
//   v = voxel layer, f = flat (vanilla-style) layer shown when the voxels are hidden
//   T distance bucket (0 = unlimited), A respect armor, G armor group, U 3D in paper doll,
//   P 3D first-person sleeves.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace skinlayers::rules {

inline constexpr std::array<int, 9> kDistanceBuckets{0, 8, 12, 16, 20, 24, 32, 48, 64};  // blocks; 0 = unlimited

enum class ArmorGroup : std::uint8_t { Head = 0, Torso = 1, Legs = 2 };

struct VisCode {
    int t = 0;   // index into kDistanceBuckets
    bool a = false;
    ArmorGroup g = ArmorGroup::Head;
    bool u = true;
    bool p = true;
};

// Nearest bucket index for a distance in blocks (0 or negative = unlimited).
int bucketForDistance(int blocks);
int distanceForBucket(int index);

std::string codeString(const VisCode& c);  // "t3a1g0u1p1"
std::string boneName(bool voxel, std::string_view part, const VisCode& c, int index);
// Molang for "voxel layer visible" in third-person / paper-doll rendering.
std::string voxelExpression(int t, bool a, ArmorGroup g, bool u);

struct InjectStats {
    int controllers = 0;       // player render controllers patched
    int firstPerson = 0;
    int rules = 0;             // part_visibility entries added
};

// Rewrites a render-controller FILE (JSON text, comments allowed). Returns the new text when at
// least one controller whose identifier contains "player" was patched, nullopt otherwise.
std::optional<std::string> injectRenderControllers(std::string_view text, InjectStats& stats);

// Cheap pre-filter for the parse hook (no allocation).
bool looksLikePlayerRenderControllers(std::string_view text) noexcept;

// Glob as used by Bedrock part_visibility ('*' = [a-zA-Z0-9_.]*), exposed for tests.
bool globMatch(std::string_view pattern, std::string_view name) noexcept;

} // namespace skinlayers::rules
