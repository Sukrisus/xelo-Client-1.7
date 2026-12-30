#pragma once

// VIA -- Variable Item Appearances. See ANALYSIS.md for details.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace via {

// Non-owning view over a string owned by the game (item identifier /
// custom name). Layout: { const char* data;
// std::size_t size; bool valid; } (+ padding to 24 bytes).
struct DataView {
    const char* data = nullptr;
    std::size_t size = 0;
    bool valid = false;

    constexpr DataView() = default;
    constexpr DataView(const char* d, std::size_t n, bool v = true)
        : data(d), size(n), valid(v) {}

    explicit DataView(std::string_view sv)
        : data(sv.data()), size(sv.size()), valid(sv.data() != nullptr) {}

    [[nodiscard]] std::string_view view() const { return {data, size}; }
    [[nodiscard]] explicit operator bool() const { return valid && data != nullptr; }
};

// Exact hash used for rule lookup (hashIdentifierAndName). See Rules.cpp.
std::uint64_t hashIdentifierAndName(std::string_view first, std::string_view second);

struct Rule {
    std::string identifier;   // exact item identifier, e.g. "minecraft:diamond_sword"
    std::string displayName;  // exact custom name (anvil name)
    std::string atlasKey;     // atlas key, "via_" + 1..18 safe chars
    std::string texturePath;  // normalized "textures/..." path, no ".png"
    std::uint64_t hash = 0; // hashIdentifierAndName(item, name), stored at Rule+0x60
};

class RuleSet {
public:
    virtual ~RuleSet() = default;

    // Returns nullptr when either view is invalid or no rule matches.
    [[nodiscard]] const Rule* find(DataView item, DataView name) const;

    [[nodiscard]] const std::vector<Rule>& rules() const { return rules_; }
    [[nodiscard]] bool empty() const { return rules_.empty(); }

    // (Re)builds the hash index (hash -> rule positions).
    void rebuildIndex();

private:
    std::vector<Rule> rules_;
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> index_;

    friend bool parseRuleSetJson(const std::string& text,
                           std::shared_ptr<const RuleSet>& out,
                           std::string& error);
};

[[nodiscard]] std::shared_ptr<const RuleSet> makeEmptyRuleSet();

// Parses textures/item_textures_via.json content. On failure returns
// false and sets `error` to the failure message.
bool parseRuleSetJson(const std::string& text,
                std::shared_ptr<const RuleSet>& out,
                std::string& error);

// Injects every rule into an atlas JSON document
// (root["texture_data"][key] = {"textures": texture}). On failure
// returns false and sets `error`.
bool injectRulesIntoAtlas(const std::string& atlasJson,
                 const RuleSet& rules,
                 std::string& outJson,
                 std::string& error);

} // namespace via
