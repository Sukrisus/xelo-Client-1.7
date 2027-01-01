#include "skinlayers/core/VisibilityRules.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include <nlohmann/json.hpp>

namespace skinlayers::rules {
namespace {

using ojson = nlohmann::json;  // jsoncpp keeps object members sorted too; one instantiation keeps the library small

bool containsCi(std::string_view hay, std::string_view needle) {
    if (needle.size() > hay.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        std::size_t k = 0;
        while (k < needle.size() &&
               std::tolower(static_cast<unsigned char>(hay[i + k])) == std::tolower(static_cast<unsigned char>(needle[k])))
            ++k;
        if (k == needle.size()) return true;
    }
    return false;
}

bool globChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.'; }

bool globAt(std::string_view p, std::string_view n) {
    if (p.empty()) return n.empty();
    if (p.front() == '*') {
        for (std::size_t i = 0;; ++i) {
            if (globAt(p.substr(1), n.substr(i))) return true;
            if (i >= n.size() || !globChar(n[i])) return false;
        }
    }
    return !n.empty() && p.front() == n.front() && globAt(p.substr(1), n.substr(1));
}

void addThirdPersonRules(ojson& pv, int& added) {
    for (int t = 0; t < static_cast<int>(kDistanceBuckets.size()); ++t) {
        for (int a = 0; a <= 1; ++a) {
            for (int g = 0; g <= (a ? 2 : 0); ++g) {
                for (int u = 0; u <= 1; ++u) {
                    VisCode c{t, a != 0, static_cast<ArmorGroup>(g), u != 0, false};
                    std::string code = codeString(c);
                    code.resize(code.size() - 2);  // drop "p0": first-person flag is irrelevant here
                    const std::string v = voxelExpression(t, a != 0, static_cast<ArmorGroup>(g), u != 0);
                    pv.push_back(ojson{{"3dsl_v_*_" + code + "*", v}});
                    pv.push_back(ojson{{"3dsl_f_*_" + code + "*", v == "1.0" ? std::string("0.0") : "!(" + v + ")"}});
                    added += 2;
                }
            }
        }
    }
}

// Layer bones the generated 3dsl_* children belong to (vanilla names), per bone-name tag.
struct TagParent {
    const char* tag;
    const char* parent;
};
constexpr TagParent kTagParents[] = {{"head", "hat"},       {"body", "jacket"},    {"rarm", "rightsleeve"},
                                     {"larm", "leftsleeve"}, {"rleg", "rightpants"}, {"lleg", "leftpants"}};

bool globAtCi(std::string_view p, std::string_view n) {
    if (p.empty()) return n.empty();
    if (p.front() == '*') {
        for (std::size_t i = 0;; ++i) {
            if (globAtCi(p.substr(1), n.substr(i))) return true;
            if (i >= n.size() || !globChar(n[i])) return false;
        }
    }
    return !n.empty() &&
           std::tolower(static_cast<unsigned char>(p.front())) == std::tolower(static_cast<unsigned char>(n.front())) &&
           globAtCi(p.substr(1), n.substr(1));
}

enum class Vis : std::uint8_t { True, False, Expr, Complex };

// Effective part_visibility of a bone under the rules already in the controller (last match wins;
// no match = visible). Bedrock does not hide children with their parent, so the generated child
// bones must repeat the visibility of the layer bone they belong to.
Vis effectiveVisibility(const ojson& pv, std::string_view bone, std::string& expr) {
    const ojson* hit = nullptr;
    for (const auto& e : pv) {
        if (!e.is_object()) continue;
        for (auto it = e.begin(); it != e.end(); ++it)
            if (globAtCi(it.key(), bone)) hit = &it.value();
    }
    if (!hit) return Vis::True;
    if (hit->is_boolean()) return hit->get<bool>() ? Vis::True : Vis::False;
    if (hit->is_number()) return hit->get<double>() != 0.0 ? Vis::True : Vis::False;
    if (!hit->is_string()) return Vis::Complex;
    std::string v = hit->get<std::string>();
    std::string t;
    for (char c : v)
        if (!std::isspace(static_cast<unsigned char>(c))) t += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (t == "true" || t == "1" || t == "1.0") return Vis::True;
    if (t == "false" || t == "0" || t == "0.0") return Vis::False;
    if (v.find_first_of(";{}=") != std::string::npos || t.find("return") != std::string::npos) {
        // statements (or a comparison '=='; still an expression, so allow it)
        if (v.find_first_of(";{}") == std::string::npos && t.find("return") == std::string::npos) {
            expr = v;
            return Vis::Expr;
        }
        return Vis::Complex;
    }
    expr = v;
    return Vis::Expr;
}

// After the generic rules: make each part's 3dsl_* children follow their layer bone when the
// controller hides it (spectator, map icon, packs that hide jackets/sleeves...).
void addParentRules(const ojson& before, ojson& pv, int& added, bool flatOnly) {
    for (const TagParent& tp : kTagParents) {
        std::string expr;
        const Vis vis = effectiveVisibility(before, tp.parent, expr);
        const std::string tag = tp.tag;
        if (vis == Vis::False) {
            pv.push_back(ojson{{"3dsl_*_" + tag + "_*", false}});
            ++added;
            continue;
        }
        if (vis != Vis::Expr) continue;  // visible, or a statement block we cannot combine safely
        if (flatOnly) {
            pv.push_back(ojson{{"3dsl_f_" + tag + "_*", "(" + expr + ")"}});
            ++added;
            continue;
        }
        for (int t = 0; t < static_cast<int>(kDistanceBuckets.size()); ++t)
            for (int a = 0; a <= 1; ++a)
                for (int g = 0; g <= (a ? 2 : 0); ++g)
                    for (int u = 0; u <= 1; ++u) {
                        VisCode c{t, a != 0, static_cast<ArmorGroup>(g), u != 0, false};
                        std::string code = codeString(c);
                        code.resize(code.size() - 2);
                        const std::string v = voxelExpression(t, a != 0, static_cast<ArmorGroup>(g), u != 0);
                        const std::string vOn = v == "1.0" ? "(" + expr + ")" : "(" + expr + ") && " + v;
                        const std::string fOn = v == "1.0" ? std::string("0.0") : "(" + expr + ") && !(" + v + ")";
                        pv.push_back(ojson{{"3dsl_v_" + tag + "_" + code + "*", vOn}});
                        pv.push_back(ojson{{"3dsl_f_" + tag + "_" + code + "*", fOn}});
                        added += 2;
                    }
    }
}

// First person draws the sleeve bones, which already hold the chosen variant; the extra 3dsl_*
// child bones (the other variant, head/body/legs layers) must stay hidden there.
void addFirstPersonRules(ojson& pv, int& added) {
    pv.push_back(ojson{{"3dsl_*", false}});
    added += 1;
}

} // namespace

int bucketForDistance(int blocks) {
    if (blocks <= 0) return 0;
    int best = static_cast<int>(kDistanceBuckets.size()) - 1;
    for (int i = 1; i < static_cast<int>(kDistanceBuckets.size()); ++i) {
        if (kDistanceBuckets[static_cast<std::size_t>(i)] >= blocks) {
            best = i;
            break;
        }
    }
    return best;
}

int distanceForBucket(int index) {
    if (index <= 0 || index >= static_cast<int>(kDistanceBuckets.size())) return 0;
    return kDistanceBuckets[static_cast<std::size_t>(index)];
}

std::string codeString(const VisCode& c) {
    const int g = c.a ? static_cast<int>(c.g) : 0;
    std::string s = "t";
    s += std::to_string(std::clamp(c.t, 0, static_cast<int>(kDistanceBuckets.size()) - 1));
    s += c.a ? "a1g" : "a0g";
    s += std::to_string(g);
    s += c.u ? "u1" : "u0";
    s += c.p ? "p1" : "p0";
    return s;
}

std::string boneName(bool voxel, std::string_view part, const VisCode& c, int index) {
    std::string s = voxel ? "3dsl_v_" : "3dsl_f_";
    s += part;
    s += '_';
    s += codeString(c);
    if (index > 0) {
        s += '_';
        s += std::to_string(index);
    }
    return s;
}

std::string voxelExpression(int t, bool a, ArmorGroup g, bool u) {
    std::string e;
    auto add = [&e](const std::string& term) {
        if (!e.empty()) e += " && ";
        e += term;
    };
    if (t > 0) add("(query.distance_from_camera <= " + std::to_string(distanceForBucket(t)) + ".0 || query.is_in_ui)");
    if (a) {
        switch (g) {
        case ArmorGroup::Head: add("!query.has_armor_slot(0)"); break;
        case ArmorGroup::Torso: add("!query.has_armor_slot(1)"); break;
        case ArmorGroup::Legs: add("!query.has_armor_slot(2) && !query.has_armor_slot(3)"); break;
        }
    }
    if (!u) add("!query.is_in_ui");
    return e.empty() ? std::string("1.0") : e;
}

bool globMatch(std::string_view pattern, std::string_view name) noexcept { return globAt(pattern, name); }

bool looksLikePlayerRenderControllers(std::string_view text) noexcept {
    return text.find("render_controllers") != std::string_view::npos &&
           (text.find("player") != std::string_view::npos || text.find("Player") != std::string_view::npos) &&
           text.find("3dsl_") == std::string_view::npos;  // never patch twice
}

std::optional<std::string> injectRenderControllers(std::string_view text, InjectStats& stats) {
    if (!looksLikePlayerRenderControllers(text)) return std::nullopt;
    ojson root = ojson::parse(text.begin(), text.end(), nullptr, false, true);
    if (root.is_discarded() || !root.is_object()) return std::nullopt;
    auto rc = root.find("render_controllers");
    if (rc == root.end() || !rc->is_object()) return std::nullopt;
    bool any = false;
    for (auto it = rc->begin(); it != rc->end(); ++it) {
        if (!it->is_object() || !containsCi(it.key(), "player")) continue;
        ojson& ctl = *it;
        ojson& pv = ctl["part_visibility"];
        if (!pv.is_array()) {
            if (!pv.is_null()) continue;  // unexpected shape: leave this controller alone
            pv = ojson::array();
        }
        const bool map = containsCi(it.key(), ".map");
        const bool fp = containsCi(it.key(), "first_person");
        const ojson before = pv;
        int added = 0;
        if (fp) {
            addFirstPersonRules(pv, added);
            ++stats.firstPerson;
        } else if (map) {
            // Map / face icon: a flat picture, so the flat layer of the parts the icon shows.
            addFirstPersonRules(pv, added);
            addParentRules(before, pv, added, true);
            for (const TagParent& tp : kTagParents) {
                std::string e;
                if (effectiveVisibility(before, tp.parent, e) == Vis::True) {
                    pv.push_back(ojson{{std::string("3dsl_f_") + tp.tag + "_*", true}});
                    ++added;
                }
            }
            ++stats.firstPerson;
        } else {
            addThirdPersonRules(pv, added);
            addParentRules(before, pv, added, false);
        }
        stats.rules += added;
        ++stats.controllers;
        any = true;
    }
    if (!any) return std::nullopt;
    return root.dump();
}

} // namespace skinlayers::rules
