// VIA -- Variable Item Appearances (rule parsing and atlas injection).
// See ANALYSIS.md for the validation rules and error-string catalogue.

#include "Rules.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace via {

namespace {

using Json = nlohmann::json;

// ---------------------------------------------------------------------------
// parseStrict: strict JSON parse that rejects duplicate object keys at any
// depth. Implemented with an nlohmann parser callback
// (parseStrict::$_0 @0x302dc) keeping one unordered_set<std::string> per
// object depth; a repeated key throws
// std::runtime_error("duplicate JSON object key").
// ---------------------------------------------------------------------------
Json parseStrict(const std::string& text) {
    std::map<int, std::unordered_set<std::string>> seenByDepth;
    auto callback = [&](int depth, Json::parse_event_t event, Json& parsed) -> bool {
        // Object keys are reported one depth deeper than object_start/end.
        // Keep each object's key set at that key depth so sibling objects do
        // not share (and falsely reject) their keys.
        if (event == Json::parse_event_t::object_start) {
            seenByDepth[depth + 1].clear();
        } else if (event == Json::parse_event_t::key) {
            std::string key = parsed.get<std::string>();
            if (!seenByDepth[depth].insert(std::move(key)).second) {
                throw std::runtime_error("duplicate JSON object key");
            }
        } else if (event == Json::parse_event_t::object_end) {
            seenByDepth.erase(depth + 1);
        }
        return true;
    };
    return Json::parse(text.begin(), text.end(), callback,
                       /*allow_exceptions=*/true, /*ignore_comments=*/true);
}

void requireKnownKeys(const Json& object, std::initializer_list<const char*> allowed) {
    for (auto it = object.begin(); it != object.end(); ++it) {
        const std::string& key = it.key();
        bool ok = false;
        for (const char* name : allowed) {
            if (key == name) {
                ok = true;
                break;
            }
        }
        if (!ok) {
            throw std::runtime_error("unknown JSON field: " + key);
        }
    }
}

// Reads a required string field. The canonical VIA field name is tried
// first, then the legacy alias, so packs written with either naming
// convention keep working.
std::string stringField(const Json& object, const char* field, const char* legacyAlias) {
    for (const char* candidate : {field, legacyAlias}) {
        auto it = object.find(candidate);
        if (it != object.end()) {
            if (!it->is_string()) {
                throw std::runtime_error(std::string("rule field must be a string: ") + field);
            }
            return it->get<std::string>();
        }
    }
    throw std::runtime_error(std::string("rule field must be a string: ") + field);
}

// Item identifier: length 1..128, no byte < 0x21, no '/', '\\' or 0x7f.
bool isValidItemIdentifier(std::string_view s) {
    if (s.empty() || s.size() > 128) return false;
    for (unsigned char c : s) {
        if (c < 0x21 || c == '/' || c == '\\' || c == 0x7f) return false;
    }
    return true;
}

// Exact custom name: length 1..512, no NUL, no '/'.
bool isValidExactName(std::string_view s) {
    if (s.empty() || s.size() > 512) return false;
    for (char c : s) {
        if (c == '\0' || c == '/') return false;
    }
    return true;
}

// Atlas key: "via_" followed by 1..18 chars from [A-Za-z0-9._-]
// (total length 5..22).
bool isValidKey(std::string_view s) {
    if (s.size() < 5 || s.size() > 22) return false;
    if (!s.starts_with("via_")) return false;
    for (unsigned char c : s.substr(4)) {
        unsigned char lower = static_cast<unsigned char>(std::tolower(c));
        bool alpha = lower >= 'a' && lower <= 'z';
        bool digit = c >= '0' && c <= '9';
        bool punct = c == '-' || c == '.' || c == '_';
        if (!alpha && !digit && !punct) return false;
    }
    return true;
}

// Texture: length 10..240, "textures/" prefix, no ".png" suffix, and a
// normalized relative path: no empty, "." or ".." segments, no byte
// < 0x20, no '\\' or 0x7f.
bool isNormalizedTexturePath(std::string_view s) {
    if (s.size() < 10 || s.size() > 240) return false;
    if (!s.starts_with("textures/")) return false;
    if (s.ends_with(".png")) return false;
    std::size_t begin = 0;
    while (begin <= s.size()) {
        std::size_t end = s.find('/', begin);
        std::string_view segment =
            s.substr(begin, end == std::string_view::npos ? std::string_view::npos
                                                          : end - begin);
        if (segment.empty() || segment == "." || segment == "..") return false;
        begin = end == std::string_view::npos ? s.size() + 1 : end + 1;
    }
    for (unsigned char c : s) {
        if (c < 0x20 || c == '\\' || c == 0x7f) return false;
    }
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// hashIdentifierAndName:
//   h = 0x14650fb0739d0383
//   for c in a: h = (h ^ c) * 0x100000001b3        (FNV-1a prime)
//   h = (last_xor_result) * 0x000306600002e329     (separator multiply;
//         note it applies to the pre-final-multiply value of the last
//         byte of `a`, exactly as compiled)
//   for c in b: h = (h ^ c) * 0x100000001b3
// With empty `a`, the state entering the second loop is
// 0x14650fb0739d0383 * 0x100000001b3 == 0x44bd2bd473ccf799.
// ---------------------------------------------------------------------------
std::uint64_t hashIdentifierAndName(std::string_view first, std::string_view second) {
    constexpr std::uint64_t kPrime = 0x100000001b3ULL;
    constexpr std::uint64_t kInit = 0x14650fb0739d0383ULL;
    constexpr std::uint64_t kSeparator = 0x000306600002e329ULL;
    constexpr std::uint64_t kEmptyFirst = 0x44bd2bd473ccf799ULL; // kInit * kPrime

    std::uint64_t h = kInit;
    std::uint64_t xored = h;
    for (unsigned char c : first) {
        xored = h ^ c;
        h = xored * kPrime;
    }
    h = first.empty() ? kEmptyFirst : xored * kSeparator;
    for (unsigned char c : second) {
        h = (h ^ c) * kPrime;
    }
    return h;
}

const Rule* RuleSet::find(DataView item, DataView name) const {
    if (!item.valid || !name.valid) return nullptr;
    const std::uint64_t hash = hashIdentifierAndName(item.view(), name.view());
    auto it = index_.find(hash);
    if (it == index_.end()) return nullptr;
    for (std::size_t idx : it->second) {
        const Rule& rule = rules_[idx];
        if (rule.hash == hash && rule.identifier == item.view() && rule.displayName == name.view()) {
            return &rule;
        }
    }
    return nullptr;
}

void RuleSet::rebuildIndex() {
    index_.clear();
    for (std::size_t i = 0; i < rules_.size(); ++i) {
        index_[rules_[i].hash].push_back(i);
    }
}

std::shared_ptr<const RuleSet> makeEmptyRuleSet() {
    return std::make_shared<RuleSet>();
}

bool parseRuleSetJson(const std::string& text,
                std::shared_ptr<const RuleSet>& out,
                std::string& error) {
    try {
        if (text.size() > 1024 * 1024) {
            throw std::runtime_error("rule file exceeds 1 MiB");
        }
        Json root = parseStrict(text);
        if (!root.is_object()) {
            throw std::runtime_error("rule file root must be an object");
        }
        requireKnownKeys(root, {"format_version", "rules"});

        const Json& version = root.value("format_version", Json(nullptr));
        const bool versionOk =
            (version.is_number_integer() && version.get<std::int64_t>() == 1) ||
            (version.is_number_unsigned() && version.get<std::uint64_t>() == 1);
        if (!versionOk) {
            throw std::runtime_error("format_version must be 1");
        }

        const Json& rulesJson = root.value("rules", Json(nullptr));
        if (!rulesJson.is_array()) {
            throw std::runtime_error("rules must be an array");
        }
        if (rulesJson.size() > 256) {
            throw std::runtime_error("too many rules");
        }

        auto result = std::make_shared<RuleSet>();
        std::unordered_set<std::string> seenItemName;
        std::unordered_set<std::string> seenKeys;
        seenItemName.reserve(rulesJson.size() * 2);
        seenKeys.reserve(rulesJson.size() * 2);

        for (const Json& entry : rulesJson) {
            if (!entry.is_object()) {
                throw std::runtime_error("each rule must be an object");
            }
            requireKnownKeys(entry, {"item_id", "custom_name", "atlas_key", "image_path",
                                  "item", "name", "key", "texture"});
            Rule rule;
            rule.identifier = stringField(entry, "item_id", "item");
            rule.displayName = stringField(entry, "custom_name", "name");
            rule.atlasKey = stringField(entry, "atlas_key", "key");
            rule.texturePath = stringField(entry, "image_path", "texture");

            if (!isValidItemIdentifier(rule.identifier)) {
                throw std::runtime_error("invalid item identifier");
            }
            if (!isValidExactName(rule.displayName)) {
                throw std::runtime_error("invalid exact custom name");
            }
            if (!isValidKey(rule.atlasKey)) {
                throw std::runtime_error(
                    "key must be via_ followed by 1 to 18 safe characters");
            }
            if (!isNormalizedTexturePath(rule.texturePath)) {
                throw std::runtime_error(
                    "texture must be a normalized textures/ path without .png");
            }

            std::string pair = rule.identifier;
            pair.push_back('\n');
            pair += rule.displayName;
            if (!seenItemName.insert(std::move(pair)).second) {
                throw std::runtime_error("duplicate item and name rule");
            }
            if (!seenKeys.insert(rule.atlasKey).second) {
                throw std::runtime_error("duplicate atlas key");
            }

            rule.hash = hashIdentifierAndName(rule.identifier, rule.displayName);
            result->rules_.push_back(std::move(rule));
        }

        result->rebuildIndex();
        out = result;
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    } catch (...) {
        error = "unknown rule parser error";
        return false;
    }
}

bool injectRulesIntoAtlas(const std::string& atlasJson,
                 const RuleSet& rules,
                 std::string& outJson,
                 std::string& error) {
    try {
        if (atlasJson.size() > 32u * 1024u * 1024u) {
            throw std::runtime_error("atlas JSON exceeds 32 MiB");
        }
        Json root = parseStrict(atlasJson);
        if (!root.is_object()) {
            throw std::runtime_error("atlas root must be an object");
        }
        auto textureData = root.find("texture_data");
        if (textureData == root.end() || !textureData->is_object()) {
            throw std::runtime_error("atlas texture_data must be an object");
        }
        for (const Rule& rule : rules.rules()) {
            (*textureData)[rule.atlasKey] = Json{{"textures", rule.texturePath}};
        }
        outJson = root.dump();
        if (outJson.size() > 32u * 1024u * 1024u) {
            throw std::runtime_error("atlas JSON exceeds 32 MiB");
        }
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    } catch (...) {
        error = "unknown atlas parser error";
        return false;
    }
}

} // namespace via
