// CIT-only item runtime adapted from Java&Coffee 2.1.0.
// This file intentionally contains no CTM, terrain, Java-model, or pack-sync code.
#include "CitRuntime.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The supplied runtime uses these logging calls for optional probes. Keep the
// hot path quiet; VIA writes lifecycle and pack diagnostics to runtime.error.
namespace citlog {
template <typename... Args> void info(Args&&...) noexcept {}
template <typename... Args> void warn(Args&&...) noexcept {}
template <typename... Args> void error(Args&&...) noexcept {}
}  // namespace citlog

namespace mcpe {
inline bool isPlausibleHeapOrDataPtr(void const* p, std::size_t align = alignof(void*)) noexcept {
    const auto address = reinterpret_cast<std::uintptr_t>(p);
    if (address < 0x10000u || address > 0x0000ffffffffffffull) return false;
    return (address & (align - 1)) == 0;
}
}  // namespace mcpe

namespace jc::runtime {

EngineFns gFns{};
TextureReaderFn gTextureReader = nullptr;
void* gTextureReaderContext = nullptr;

namespace {

std::vector<Ts::cit::Rule> gCitRules;
std::shared_mutex gCitMutex;
std::atomic<bool> gCitActive{false};
std::atomic<bool> gCitAtlasReady{false};
std::atomic<uint64_t> gCitCacheGeneration{0};
std::atomic<bool> gCitDebug{false};
std::atomic<bool> gCitModuleEnabled{true};


std::atomic<bool> gCitNeedsEnch{false};
std::atomic<bool> gCitNeedsLore{false};
std::atomic<bool> gCitNeedsCmd{false};
std::atomic<bool> gCitNeedsPotion{false};

std::string readNbtString(void const* storage) noexcept {
    if (!storage || !mcpe::isPlausibleHeapOrDataPtr(storage, 1)) return {};
    auto const* bytes = static_cast<uint8_t const*>(storage);
    uint8_t marker = bytes[0];
    char const* data = nullptr;
    size_t  size   = 0;
    if ((marker & 1U) != 0) {
        size = *reinterpret_cast<size_t const*>(bytes + 8);
        data = *reinterpret_cast<char const* const*>(bytes + 16);
        if (data && mcpe::isPlausibleHeapOrDataPtr(data, 1)) {
            if (size > 4096) return {};
            return std::string(data, size);
        }
    } else {
        size  = marker >> 1U;
        data  = reinterpret_cast<char const*>(bytes + 1);
        if (size > 4096) return {};
        return std::string(data, size);
    }
    return {};
}

std::string normalizeCitDisplayName(std::string value) {
    auto parsed = nlohmann::json::parse(value, nullptr, false);
    std::string plain;
    if (!parsed.is_discarded()) {
        auto append = [&](auto&& self, nlohmann::json const& node) -> void {
            if (node.is_string()) {
                plain += node.get<std::string>();
            } else if (node.is_array()) {
                for (auto const& child : node) self(self, child);
            } else if (node.is_object()) {
                auto it = node.find("text");
                if (it != node.end() && it->is_string()) plain += it->get<std::string>();
                auto rawtext = node.find("rawtext");
                if (rawtext != node.end()) self(self, *rawtext);
                auto extra = node.find("extra");
                if (extra != node.end()) self(self, *extra);
            }
        };
        append(append, parsed);
    }
    std::string out = plain.empty() ? std::move(value) : std::move(plain);
    
    
    std::string clean;
    clean.reserve(out.size());
    for (size_t i = 0; i < out.size(); ++i) {
        unsigned char const c = static_cast<unsigned char>(out[i]);
        if (c == 0xC2 && i + 1 < out.size() && static_cast<unsigned char>(out[i + 1]) == 0xA7) {
            ++i;
            if (i + 1 < out.size()) ++i;
            continue;
        }
        if (c == 0xA7) {
            if (i + 1 < out.size()) ++i;
            continue;
        }
        clean += out[i];
    }
    while (!clean.empty() && std::isspace(static_cast<unsigned char>(clean.front()))) clean.erase(clean.begin());
    while (!clean.empty() && std::isspace(static_cast<unsigned char>(clean.back()))) clean.pop_back();
    return clean;
}

std::string sanitizeCitIdToken(std::string_view raw) noexcept {
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        unsigned char const u = static_cast<unsigned char>(c);
        bool const ok = (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9')
                        || u == '_' || u == '.' || u == '-' || u == ':';
        if (!ok) break;
        out += c;
    }
    return out;
}

std::string readItemId(void* stack) noexcept {
    if (!mcpe::isPlausibleHeapOrDataPtr(stack)) return {};
    auto const* bytes = static_cast<uint8_t const*>(stack);

    std::string best;
    auto consider = [&](std::string raw) {
        if (auto colon = raw.find(':'); colon != std::string::npos) raw = raw.substr(colon + 1);
        if (raw.size() > best.size() && raw.size() >= 2) best = std::move(raw);
    };

    if (gFns.containsTyped && gFns.getString) {
        void* root = nullptr;
        std::memcpy(&root, bytes + 0x10, sizeof(void*));
        if (root && mcpe::isPlausibleHeapOrDataPtr(root)) {
            for (char const* key : {"Name", "id", "ItemId"}) {
                if (gFns.containsTyped(root, key, std::strlen(key), 8)) {
                    if (void const* sp = gFns.getString(root, key, std::strlen(key)))
                        consider(sanitizeCitIdToken(readNbtString(sp)));
                }
            }
        }
    }

    void* link = nullptr;
    std::memcpy(&link, bytes + 0x8, sizeof(void*));
    if (!mcpe::isPlausibleHeapOrDataPtr(link)) return best;
    void* item = nullptr;
    std::memcpy(&item, link, sizeof(void*));
    if (!mcpe::isPlausibleHeapOrDataPtr(item)) return best;

    auto decodeAt = [&](std::size_t off) -> std::string {
        // Item IDs are libc++ strings at the item offsets. readNbtString
        // handles both SSO and long-string layouts; do not probe an unrelated
        // byte at field[23] or read a pointer from the wrong offset.
        auto const* field = static_cast<uint8_t const*>(item) + off;
        return sanitizeCitIdToken(readNbtString(field));
    };

    for (std::size_t off : {std::size_t(0xf0), std::size_t(0xe8), std::size_t(0xf8),
                            std::size_t(0x100), std::size_t(0x108), std::size_t(0xe0)}) {
        consider(decodeAt(off));
    }
    return best;
}

std::string readItemName(void* stack) noexcept {
    if (!mcpe::isPlausibleHeapOrDataPtr(stack)) return {};
    if (!gFns.containsTyped || !gFns.getCompound || !gFns.getString) return {};
    auto const* bytes = static_cast<uint8_t const*>(stack);
    void* root = nullptr;
    std::memcpy(&root, bytes + 0x10, sizeof(void*));
    if (!root || !mcpe::isPlausibleHeapOrDataPtr(root)) return {};

    auto readNameValue = [](void const* parent, char const* key, std::size_t length) -> std::string {
        if (!parent) return {};
        if (gFns.containsTyped(parent, key, length, 8)) {
            void const* value = gFns.getString(parent, key, length);
            if (value) {
                std::string name = normalizeCitDisplayName(readNbtString(value));
                if (!name.empty()) return name;
            }
        }
        if (gFns.containsTyped(parent, key, length, 10)) {
            void const* component = gFns.getCompound(parent, key, length);
            if (component && mcpe::isPlausibleHeapOrDataPtr(component)
                && gFns.containsTyped(component, "text", 4, 8)) {
                void const* value = gFns.getString(component, "text", 4);
                if (value) return normalizeCitDisplayName(readNbtString(value));
            }
        }
        return {};
    };

    std::array<void const*, 4> scopes{root, nullptr, nullptr, nullptr};
    std::size_t scopeCount = 1;
    for (auto const& key : {std::pair{"tag", 3u}, std::pair{"nbt", 3u}, std::pair{"components", 10u}}) {
        if (!gFns.containsTyped(root, key.first, key.second, 10)) continue;
        void const* nested = gFns.getCompound(root, key.first, key.second);
        if (nested && mcpe::isPlausibleHeapOrDataPtr(nested)) scopes[scopeCount++] = nested;
    }

    for (std::size_t i = 0; i < scopeCount; ++i) {
        void const* scope = scopes[i];
        if (gFns.containsTyped(scope, "display", 7, 10)) {
            void const* display = gFns.getCompound(scope, "display", 7);
            if (display && mcpe::isPlausibleHeapOrDataPtr(display)) {
                if (auto name = readNameValue(display, "Name", 4); !name.empty()) return name;
                if (auto name = readNameValue(display, "FilteredName", 12); !name.empty()) return name;
            }
        }
        for (auto const& key : {std::pair{"CustomName", 10u}, std::pair{"custom_name", 11u},
                                 std::pair{"minecraft:custom_name", 21u}}) {
            if (auto name = readNameValue(scope, key.first, key.second); !name.empty()) return name;
        }
    }
    return {};
}

long readItemDamage(void* stack) noexcept {
    if (!mcpe::isPlausibleHeapOrDataPtr(stack)) return 0;
    if (!gFns.containsTyped) return 0;
    auto const* bytes = static_cast<uint8_t const*>(stack);
    void* root = nullptr;
    std::memcpy(&root, bytes + 0x10, sizeof(void*));
    if (!root || !mcpe::isPlausibleHeapOrDataPtr(root)) return 0;

    
    
    auto readScalar = [](void const* parent, char const* key, std::size_t len) -> long {
        if (gFns.containsTyped(parent, key, len, 2) && gFns.getShort)
            return static_cast<long>(gFns.getShort(parent, key, len));
        if (gFns.containsTyped(parent, key, len, 3) && gFns.getInt)
            return static_cast<long>(gFns.getInt(parent, key, len));
        return -1;
    };
    if (gFns.containsTyped(root, "Damage", 6, 2) || gFns.containsTyped(root, "Damage", 6, 3)) {
        long const v = readScalar(root, "Damage", 6);
        if (v >= 0) return v;
    }
    
    if (gFns.containsTyped(root, "components", 10, 10) && gFns.getCompound) {
        void const* components = gFns.getCompound(root, "components", 10);
        if (components && mcpe::isPlausibleHeapOrDataPtr(components)) {
            if (gFns.containsTyped(components, "damage", 6, 2) || gFns.containsTyped(components, "damage", 6, 3)) {
                long const v = readScalar(components, "damage", 6);
                if (v >= 0) return v;
            }
        }
    }
    return 0;
}

long estimateMaxDamage(std::string const& itemId) noexcept {
    if (itemId.find("bow") != std::string::npos || itemId.find("crossbow") != std::string::npos) return 128;
    if (itemId.find("trident") != std::string::npos) return 250;
    if (itemId.find("wooden") != std::string::npos || itemId.find("wood_") != std::string::npos) return 59;
    if (itemId.find("stone_") != std::string::npos) return 131;
    if (itemId.find("iron_") != std::string::npos) return 250;
    if (itemId.find("gold_") != std::string::npos) return 32;
    if (itemId.find("diamond_") != std::string::npos) return 1561;
    if (itemId.find("netherite_") != std::string::npos) return 2031;
    if (itemId.find("sword") != std::string::npos) return 250;
    if (itemId.find("pickaxe") != std::string::npos || itemId.find("axe") != std::string::npos
        || itemId.find("shovel") != std::string::npos || itemId.find("hoe") != std::string::npos) return 250;
    return 1;
}

long readStackCount(void* stack) noexcept {
    if (!mcpe::isPlausibleHeapOrDataPtr(stack)) return 1;
    auto const* bytes = static_cast<uint8_t const*>(stack);
    int32_t count = 1;
    std::memcpy(&count, bytes + 0x04, sizeof(count));
    return count > 0 ? count : 1;
}

std::optional<std::string> readItemPotion(void* stack) noexcept {
    if (!mcpe::isPlausibleHeapOrDataPtr(stack)) return std::nullopt;
    if (!gFns.containsTyped || !gFns.getCompound || !gFns.getString) return std::nullopt;
    auto const* bytes = static_cast<uint8_t const*>(stack);
    void* root = nullptr;
    std::memcpy(&root, bytes + 0x10, sizeof(void*));
    if (!root || !mcpe::isPlausibleHeapOrDataPtr(root)) return std::nullopt;

    if (gFns.containsTyped(root, "components", 10, 10)) {
        void const* components = gFns.getCompound(root, "components", 10);
        if (components && mcpe::isPlausibleHeapOrDataPtr(components)) {
            if (gFns.containsTyped(components, "potion_contents", 15, 10)) {
                void const* potionContents = gFns.getCompound(components, "potion_contents", 15);
                if (potionContents && mcpe::isPlausibleHeapOrDataPtr(potionContents)) {
                    if (gFns.containsTyped(potionContents, "potion", 6, 8)) {
                        void const* strPayload = gFns.getString(potionContents, "potion", 6);
                        if (strPayload) {
                            std::string potion = readNbtString(strPayload);
                            if (!potion.empty()) {
                                if (auto colon = potion.find(':'); colon != std::string::npos)
                                    potion = potion.substr(colon + 1);
                                return potion;
                            }
                        }
                    }
                }
            }
        }
    }

    if (gFns.containsTyped(root, "nbt", 3, 10)) {
        void const* nbt = gFns.getCompound(root, "nbt", 3);
        if (nbt && mcpe::isPlausibleHeapOrDataPtr(nbt)) {
            if (gFns.containsTyped(nbt, "Potion", 6, 8)) {
                void const* strPayload = gFns.getString(nbt, "Potion", 6);
                if (strPayload) {
                    std::string potion = readNbtString(strPayload);
                    if (!potion.empty()) {
                        if (auto colon = potion.find(':'); colon != std::string::npos)
                            potion = potion.substr(colon + 1);
                        return potion;
                    }
                }
            }
        }
    }

    return std::nullopt;
}

int readEnchantLevel(void* stack, std::string const& enchId) noexcept;

namespace {
struct EnchantName { int id; char const* name; };
constexpr EnchantName kEnchantNames[] = {
    {0, "protection"}, {1, "fire_protection"}, {2, "feather_falling"},
    {3, "blast_protection"}, {4, "projectile_protection"}, {5, "thorns"},
    {6, "respiration"}, {7, "depth_strider"}, {8, "aqua_affinity"},
    {9, "sharpness"}, {10, "smite"}, {11, "bane_of_arthropods"},
    {12, "knockback"}, {13, "fire_aspect"}, {14, "looting"},
    {15, "efficiency"}, {16, "silk_touch"}, {17, "unbreaking"},
    {18, "fortune"}, {19, "power"}, {20, "punch"}, {21, "flame"},
    {22, "infinity"}, {23, "luck_of_the_sea"}, {24, "lure"},
    {25, "frost_walker"}, {26, "mending"}, {27, "binding_curse"},
    {28, "vanishing_curse"}, {29, "impaling"}, {30, "riptide"},
    {31, "loyalty"}, {32, "channeling"}, {33, "multishot"},
    {34, "piercing"}, {35, "quick_charge"},
};

std::string canonicalEnchantName(std::string name) {
    if (auto colon = name.find(':'); colon != std::string::npos) name = name.substr(colon + 1);
    if (name.rfind("enchantment.", 0) == 0) name = name.substr(12);
    if (name == "durability") return "unbreaking";
    if (name == "binding" || name == "curse_of_binding") return "binding_curse";
    if (name == "vanishing" || name == "curse_of_vanishing") return "vanishing_curse";
    if (name == "bane") return "bane_of_arthropods";
    return name;
}

std::string enchantNameFromNumeric(int id) {
    for (auto const& e : kEnchantNames)
        if (e.id == id) return e.name;
    return {};
}


void readEnchantList(void const* list, std::vector<std::pair<std::string, int>>& out) noexcept {
    if (!list || !gFns.listSize || !gFns.listGetCompound) return;
    int32_t const n = gFns.listSize(list);
    if (n <= 0 || n > 256) return;
    for (int32_t i = 0; i < n; ++i) {
        void const* entry = gFns.listGetCompound(list, i);
        if (!entry || !mcpe::isPlausibleHeapOrDataPtr(entry) || !gFns.containsTyped) continue;
        std::string id;
        if (gFns.containsTyped(entry, "id", 2, 8) && gFns.getString) {
            if (void const* sp = gFns.getString(entry, "id", 2)) id = readNbtString(sp);
        }
        if (id.empty() && gFns.containsTyped(entry, "id", 2, 2) && gFns.getShort) {
            id = enchantNameFromNumeric(int(gFns.getShort(entry, "id", 2)));
        }
        if (id.empty() && gFns.containsTyped(entry, "id", 2, 3) && gFns.getInt) {
            id = enchantNameFromNumeric(int(gFns.getInt(entry, "id", 2)));
        }
        if (id.empty()) continue;
        int lvl = 0;
        if (gFns.containsTyped(entry, "lvl", 3, 2) && gFns.getShort) lvl = int(gFns.getShort(entry, "lvl", 3));
        else if (gFns.containsTyped(entry, "lvl", 3, 3) && gFns.getInt) lvl = int(gFns.getInt(entry, "lvl", 3));
        else if (gFns.containsTyped(entry, "level", 5, 2) && gFns.getShort) lvl = int(gFns.getShort(entry, "level", 5));
        if (lvl <= 0) continue;
        id = canonicalEnchantName(std::move(id));
        bool merged = false;
        for (auto& [eid, elvl] : out) {
            if (eid == id) { elvl = std::max(elvl, lvl); merged = true; break; }
        }
        if (!merged) out.emplace_back(std::move(id), lvl);
    }
}


std::vector<std::pair<std::string, int>> readEnchantMap(void* stack) noexcept {
    std::vector<std::pair<std::string, int>> out;
    if (!mcpe::isPlausibleHeapOrDataPtr(stack)) return out;
    if (!gFns.containsTyped || !gFns.getCompound || !gFns.getList) return out;
    auto const* bytes = static_cast<uint8_t const*>(stack);
    void* root = nullptr;
    std::memcpy(&root, bytes + 0x10, sizeof(void*));
    if (!root || !mcpe::isPlausibleHeapOrDataPtr(root)) return out;

    auto scanCompound = [&](void const* scope, char const* listKey, std::size_t keyLen) {
        if (gFns.containsTyped(scope, listKey, keyLen, 9)) {
            if (void const* list = gFns.getList(scope, listKey, keyLen)) readEnchantList(list, out);
        }
    };
    scanCompound(root, "enchantments", 12);
    scanCompound(root, "Enchantments", 12);
    scanCompound(root, "stored_enchantments", 19);
    if (gFns.containsTyped(root, "tag", 3, 10)) {
        if (void const* tag = gFns.getCompound(root, "tag", 3)) {
            scanCompound(tag, "enchantments", 12);
            scanCompound(tag, "Enchantments", 12);
            scanCompound(tag, "stored_enchantments", 19);
        }
    }
    if (gFns.containsTyped(root, "nbt", 3, 10)) {
        if (void const* nbt = gFns.getCompound(root, "nbt", 3)) {
            scanCompound(nbt, "enchantments", 12);
            scanCompound(nbt, "Enchantments", 12);
            scanCompound(nbt, "stored_enchantments", 19);
        }
    }
    return out;
}

} 

int readEnchantLevel(void* stack, std::string const& enchId) noexcept {
    if (!mcpe::isPlausibleHeapOrDataPtr(stack)) return 0;
    if (!gFns.containsTyped || !gFns.getCompound) return 0;
    auto const* bytes = static_cast<uint8_t const*>(stack);
    void* root = nullptr;
    std::memcpy(&root, bytes + 0x10, sizeof(void*));
    if (!root || !mcpe::isPlausibleHeapOrDataPtr(root)) return 0;

    std::string const want = canonicalEnchantName(enchId);

    
    auto probeLevelsCompound = [&](void const* parent) -> int {
        if (!gFns.containsTyped(parent, "levels", 5, 10)) return 0;
        void const* levels = gFns.getCompound(parent, "levels", 5);
        if (!levels || !mcpe::isPlausibleHeapOrDataPtr(levels)) return 0;
        if (gFns.containsTyped(levels, want.c_str(), want.size(), 3) && gFns.getInt)
            return int(gFns.getInt(levels, want.c_str(), want.size()));
        if (gFns.containsTyped(levels, want.c_str(), want.size(), 2) && gFns.getShort)
            return int(gFns.getShort(levels, want.c_str(), want.size()));
        return 0;
    };
    if (gFns.containsTyped(root, "components", 10, 10)) {
        void const* components = gFns.getCompound(root, "components", 10);
        if (components && mcpe::isPlausibleHeapOrDataPtr(components)) {
            for (char const* key : {"enchantments", "stored_enchantments"}) {
                std::size_t const len = std::strlen(key);
                if (!gFns.containsTyped(components, key, len, 10)) continue;
                void const* ench = gFns.getCompound(components, key, len);
                if (!ench || !mcpe::isPlausibleHeapOrDataPtr(ench)) continue;
                if (int const v = probeLevelsCompound(ench)) return v;
            }
        }
    }

    
    for (auto const& [id, lvl] : readEnchantMap(stack))
        if (id == want) return lvl;
    return 0;
}

std::optional<std::vector<std::string>> readItemLore(void* stack) noexcept {
    if (!mcpe::isPlausibleHeapOrDataPtr(stack)) return std::nullopt;
    if (!gFns.containsTyped || !gFns.getCompound || !gFns.getString) return std::nullopt;
    auto const* bytes = static_cast<uint8_t const*>(stack);
    void* root = nullptr;
    std::memcpy(&root, bytes + 0x10, sizeof(void*));
    if (!root || !mcpe::isPlausibleHeapOrDataPtr(root)) return std::nullopt;

    
    
    auto readLoreFrom = [&](void const* scope) -> std::optional<std::vector<std::string>> {
        if (!scope) return std::nullopt;
        if (gFns.containsTyped(scope, "Lore", 4, 9) && gFns.getList && gFns.listSize && gFns.listGetString) {
            void const* list = gFns.getList(scope, "Lore", 4);
            if (list && mcpe::isPlausibleHeapOrDataPtr(list)) {
                int32_t const n = gFns.listSize(list);
                if (n > 0 && n <= 64) {
                    std::vector<std::string> lines;
                    for (int32_t i = 0; i < n; ++i) {
                        if (void const* sp = gFns.listGetString(list, i)) {
                            std::string line = normalizeCitDisplayName(readNbtString(sp));
                            if (!line.empty()) lines.push_back(std::move(line));
                        }
                    }
                    if (!lines.empty()) return lines;
                }
            }
        }
        if (gFns.containsTyped(scope, "Lore", 4, 8)) {
            if (void const* sp = gFns.getString(scope, "Lore", 4)) {
                std::string firstLine = normalizeCitDisplayName(readNbtString(sp));
                if (!firstLine.empty()) return std::vector<std::string>{std::move(firstLine)};
            }
        }
        return std::nullopt;
    };

    if (gFns.containsTyped(root, "display", 7, 10)) {
        void const* display = gFns.getCompound(root, "display", 7);
        if (display && mcpe::isPlausibleHeapOrDataPtr(display))
            if (auto lines = readLoreFrom(display)) return lines;
    }
    if (gFns.containsTyped(root, "components", 10, 10)) {
        void const* components = gFns.getCompound(root, "components", 10);
        if (components && mcpe::isPlausibleHeapOrDataPtr(components)) {
            if (auto lines = readLoreFrom(components)) return lines;
            if (gFns.containsTyped(components, "lore", 4, 9) && gFns.getList && gFns.listSize && gFns.listGetString) {
                void const* list = gFns.getList(components, "lore", 4);
                if (list && mcpe::isPlausibleHeapOrDataPtr(list)) {
                    int32_t const n = gFns.listSize(list);
                    if (n > 0 && n <= 64) {
                        std::vector<std::string> lines;
                        for (int32_t i = 0; i < n; ++i) {
                            if (void const* sp = gFns.listGetString(list, i)) {
                                std::string line = normalizeCitDisplayName(readNbtString(sp));
                                if (!line.empty()) lines.push_back(std::move(line));
                            }
                        }
                        if (!lines.empty()) return lines;
                    }
                }
            }
            if (gFns.containsTyped(components, "lore", 4, 8)) {
                if (void const* sp = gFns.getString(components, "lore", 4)) {
                    std::string firstLine = normalizeCitDisplayName(readNbtString(sp));
                    if (!firstLine.empty()) return std::vector<std::string>{std::move(firstLine)};
                }
            }
        }
    }
    return std::nullopt;
}

std::optional<long> readItemCustomModelData(void* stack) noexcept {
    if (!mcpe::isPlausibleHeapOrDataPtr(stack)) return std::nullopt;
    if (!gFns.containsTyped) return std::nullopt;
    auto const* bytes = static_cast<uint8_t const*>(stack);
    void* root = nullptr;
    std::memcpy(&root, bytes + 0x10, sizeof(void*));
    if (!root || !mcpe::isPlausibleHeapOrDataPtr(root)) return std::nullopt;

    auto readScalar = [](void const* parent, char const* key, std::size_t len) -> long {
        if (gFns.containsTyped(parent, key, len, 3) && gFns.getInt)
            return static_cast<long>(gFns.getInt(parent, key, len));
        if (gFns.containsTyped(parent, key, len, 2) && gFns.getShort)
            return static_cast<long>(gFns.getShort(parent, key, len));
        return LONG_MIN;
    };
    if (gFns.containsTyped(root, "CustomModelData", 14, 3) || gFns.containsTyped(root, "CustomModelData", 14, 2)) {
        long const v = readScalar(root, "CustomModelData", 14);
        if (v != LONG_MIN) return v;
    }

    if (gFns.containsTyped(root, "components", 10, 10) && gFns.getCompound) {
        void const* components = gFns.getCompound(root, "components", 10);
        if (components && mcpe::isPlausibleHeapOrDataPtr(components)) {
            if (gFns.containsTyped(components, "custom_model_data", 16, 3)
                || gFns.containsTyped(components, "custom_model_data", 16, 2)) {
                long const v = readScalar(components, "custom_model_data", 16);
                if (v != LONG_MIN) return v;
            }
        }
    }
    return std::nullopt;
}

Ts::cit::Facts buildCitFacts(void* stack, std::string_view keyHint = {}) noexcept {
    Ts::cit::Facts f;
    f.id = readItemId(stack);
    
    
    if (!keyHint.empty() && keyHint.find('#') == std::string_view::npos
        && keyHint.find('&') == std::string_view::npos) {
        std::string hint = sanitizeCitIdToken(keyHint);
        if (auto colon = hint.find(':'); colon != std::string::npos) hint = hint.substr(colon + 1);
        if (hint.size() >= 2) {
            f.idAlt = hint;
            if (f.id.empty()) f.id = hint;
        }
    }
    f.damage = readItemDamage(stack);
    f.maxDamage = estimateMaxDamage(f.id);
    f.count = readStackCount(stack);
    auto name = readItemName(stack);
    if (!name.empty()) f.name = name;
    if (gCitNeedsLore.load(std::memory_order_acquire)) {
        if (auto lore = readItemLore(stack)) {
            f.lore = std::move(lore);
        }
    }
    if (gCitNeedsCmd.load(std::memory_order_acquire)) {
        if (auto cmd = readItemCustomModelData(stack)) {
            f.customModelData = *cmd;
        }
    }
    if (gCitNeedsPotion.load(std::memory_order_acquire)) {
        if (auto potion = readItemPotion(stack)) {
            f.potion = [potion = std::move(potion)]() -> std::optional<std::string> {
                return potion;
            };
        }
    }
    if (gCitNeedsEnch.load(std::memory_order_acquire)) {
        f.enchantments = readEnchantMap(stack);
    }
    
    f.enchantLevel = [stack](std::string const& id) -> int {
        return readEnchantLevel(stack, id);
    };
    return f;
}

int findMatchingCitRuleIndex(void* stack, std::string_view keyHint = {}, uint64_t* matchedGeneration = nullptr) noexcept;

void logCitSwordProbe(Ts::cit::Facts const& facts, int ruleIndex) noexcept {
    static std::atomic<int> probeLogs{0};
    int const n = probeLogs.fetch_add(1, std::memory_order_relaxed);
    if (n >= 48) return;
    if (ruleIndex < 0 && !facts.name.has_value() && n >= 8) return;
    citlog::info("CIT probe: item='{}' name='{}' result={}", facts.id,
              facts.name.value_or("<missing>"), ruleIndex >= 0 ? "matched" : "no matching rule");
}

std::string findMatchingCitRule(void* stack, std::string_view keyHint = {}) noexcept {
    if (!gCitActive.load(std::memory_order_acquire)) return {};
    Ts::cit::Facts facts = buildCitFacts(stack, keyHint);
    std::shared_lock rlock(gCitMutex);
    for (size_t i = 0; i < gCitRules.size(); ++i) {
        auto const& rule = gCitRules[i];
        if (Ts::cit::matches(rule, facts) && !rule.atlasKey.empty()) {
            logCitSwordProbe(facts, int(i));
            return rule.atlasKey;
        }
    }
    logCitSwordProbe(facts, -1);
    return {};
}

int findMatchingCitRuleIndex(void* stack, std::string_view keyHint, uint64_t* matchedGeneration) noexcept {
    if (!gCitActive.load(std::memory_order_acquire)) return -1;
    Ts::cit::Facts facts = buildCitFacts(stack, keyHint);
    std::shared_lock rlock(gCitMutex);
    if (matchedGeneration) *matchedGeneration = gCitCacheGeneration.load(std::memory_order_acquire);
    for (size_t i = 0; i < gCitRules.size(); ++i) {
        if (Ts::cit::matches(gCitRules[i], facts) && !gCitRules[i].atlasKey.empty()) {
            logCitSwordProbe(facts, int(i));
            return int(i);
        }
    }
    logCitSwordProbe(facts, -1);
    return -1;
}

bool citMatchesName(void* stack, std::string const& name) noexcept {
    if (!gCitActive.load(std::memory_order_acquire) || name.empty()) return false;
    Ts::cit::Facts facts = buildCitFacts(stack);
    facts.name = normalizeCitDisplayName(name);
    std::shared_lock lock(gCitMutex);
    return std::any_of(gCitRules.begin(), gCitRules.end(), [&](auto const& rule) {
        return !rule.atlasKey.empty() && Ts::cit::matches(rule, facts);
    });
}

struct CitNameCapture { bool called{false}; std::string name; };
thread_local CitNameCapture* tCitNameCapture = nullptr;
inline constexpr char kCitNameProperty[] = "#javacoffee_cit_name";

std::string readJsonStringProperty(void const* bag, std::size_t valueOffset = 0) noexcept {
    if (!bag || !gFns.citJsonMember || !gFns.citJsonIsString || !gFns.citJsonAsCString) return {};
    auto const* valueObject = static_cast<uint8_t const*>(bag) + valueOffset;
    void const* value = gFns.citJsonMember(valueObject, kCitNameProperty);
    if (!value || !gFns.citJsonIsString(value)) return {};
    char const* text = gFns.citJsonAsCString(value);
    return text ? std::string(text, strnlen(text, 512)) : std::string{};
}

bool writeJsonStringProperty(void* bag, std::string const& value) noexcept {
    if (!bag || !gFns.citPropertyStringSet) return false;
    try {
        gFns.citPropertyStringSet(bag, kCitNameProperty, sizeof(kCitNameProperty) - 1, &value);
        return true;
    } catch (...) { return false; }
}

} 

bool injectAtlas(std::string const& input, std::vector<Ts::cit::Rule> const& rules,
                  std::string& output, std::string& error) {
    output = input;
    error.clear();
    if (rules.empty()) return true;
    try {
        if (input.size() > 32 * 1024 * 1024) {
            error = "atlas JSON exceeds 32 MiB";
            return false;
        }
        auto root = nlohmann::json::parse(input, nullptr, true, true);
        if (!root.is_object()) {
            error = "atlas root must be an object";
            return false;
        }
        if (!root.contains("texture_data") || !root["texture_data"].is_object()) {
            error = "atlas texture_data must be an object";
            return false;
        }
        auto& textureData = root["texture_data"];
        auto const safeLayerName = [](std::string value) {
            std::string out;
            for (unsigned char c : value) {
                const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
                if (ok) out.push_back(static_cast<char>(c));
            }
            if (out.empty() || out.size() > 48) out = "layer";
            return out;
        };
        std::shared_lock rlock(gCitMutex);
        for (auto const& rule : rules) {
            if (rule.atlasKey.empty()) continue;
            
            textureData[rule.atlasKey] = {{"textures", "textures/items/" + rule.atlasKey}};
            
            for (auto const& [layerName, _] : rule.layeredTextures) {
                std::string const layerKey = rule.atlasKey + "_layer_" + safeLayerName(layerName);
                textureData[layerKey] = {{"textures", "textures/items/" + layerKey}};
            }
        }
        output = root.dump();
        return true;
    } catch (std::exception const& e) {
        error = e.what();
        output = input;
        return false;
    } catch (...) {
        error = "unknown atlas parser error";
        output = input;
        return false;
    }
}

bool hkResourceRead(void* context, const std::string_view* path, std::string* output) noexcept {
    auto original = gFns.origResourceRead;
    if (!original || !path || !output) return false;
    bool result = false;
    try {
        result = original(context, path, output);
    } catch (...) {
        return false;
    }
    if (!gCitModuleEnabled.load(std::memory_order_acquire) ||
        !gCitActive.load(std::memory_order_acquire)) {
        return result;
    }

    try {
        // A CIT atlas entry names a virtual Bedrock path. Serve its original
        // PNG bytes from the active pack without converting or rewriting it.
        // Use a temporary so a reader failure cannot damage the original read.
        if (gTextureReader) {
            std::string served;
            void* const readerContext = gTextureReaderContext != nullptr
                                            ? gTextureReaderContext : context;
            if (gTextureReader(readerContext, *path, served)) {
                *output = std::move(served);
                return true;
            }
        }

        if (*path != "textures/item_texture.json") return result;
        // Never manufacture an atlas when the game could not read the real one.
        if (!result || output->empty()) return result;
        std::string injected;
        std::string error;
        std::vector<Ts::cit::Rule> rules;
        {
            std::shared_lock rlock(gCitMutex);
            rules = gCitRules;
        }
        if (rules.empty()) return result;
        gCitAtlasReady.store(false, std::memory_order_release);
        if (!injectAtlas(*output, rules, injected, error)) {
            citlog::warn("CIT: atlas injection skipped: {}", error);
            return result;
        }
        output->swap(injected);
        gCitAtlasReady.store(true, std::memory_order_release);
        citlog::info("CIT: atlas injection ready ({} entries in item_texture.json)",
                  rules.size(), output->size());
    } catch (...) {
        citlog::error("CIT: resourceReadDetour exception; original result preserved");
    }
    return result;
}

void** origCitSetBindingsSlot() noexcept { return reinterpret_cast<void**>(&gFns.origCitSetBindings); }
void** origCitCollectionProducerSlot() noexcept { return reinterpret_cast<void**>(&gFns.origCitCollectionProducer); }
void** origCitHudBindSlot() noexcept { return reinterpret_cast<void**>(&gFns.origCitHudBind); }
void** origCitInventoryUpdateSlot() noexcept { return reinterpret_cast<void**>(&gFns.origCitInventoryUpdate); }

void hkCitSetBindings(void* record, void const* stack) noexcept {
    auto const original = gFns.origCitSetBindings;
    if (!original) return;
    original(record, stack);
    CitNameCapture* capture = tCitNameCapture;
    if (!capture || !gCitActive.load(std::memory_order_acquire)) return;
    try {
        capture->called = true;
        capture->name = readItemName(const_cast<void*>(stack));
        if (capture->name.size() > 512) capture->name.resize(512);
    } catch (...) {
        capture->called = false;
        capture->name.clear();
    }
}

void hkCitCollectionProducer(void* self, void* collection, void* index, void* fourth, void* propertyBag) noexcept {
    auto const original = gFns.origCitCollectionProducer;
    if (!original) return;
    if (!gCitActive.load(std::memory_order_acquire)) { original(self, collection, index, fourth, propertyBag); return; }
    CitNameCapture capture;
    CitNameCapture* const previous = tCitNameCapture;
    tCitNameCapture = &capture;
    original(self, collection, index, fourth, propertyBag);
    tCitNameCapture = previous;
    if (capture.called && propertyBag && readJsonStringProperty(propertyBag, 8) != capture.name)
        writeJsonStringProperty(propertyBag, capture.name);
}

bool hkCitHudBind(void* self, void const* collectionName, uint32_t collectionHash, int collectionIndex,
                  void const* bindingName, uint32_t bindingHash, void const* bindingOverride, void* propertyBag) noexcept {
    auto const original = gFns.origCitHudBind;
    if (!original) return false;
    bool const result = original(self, collectionName, collectionHash, collectionIndex, bindingName,
                                 bindingHash, bindingOverride, propertyBag);
    if (!gCitModuleEnabled.load(std::memory_order_acquire) ||
        !gCitActive.load(std::memory_order_acquire) || !result ||
        bindingHash != 0x626e143aU || !self || !collectionName || !propertyBag
        || !gFns.citHudVisualStack) return result;
    try {
        if (readNbtString(bindingName) != "#item_renderer_data") return result;
        auto const manager = *reinterpret_cast<void* const*>(static_cast<uint8_t const*>(self) + 0xa98);
        if (!manager) return result;
        void const* stack = gFns.citHudVisualStack(manager, collectionName, collectionIndex);
        if (!stack) return result;
        std::string const name = readItemName(const_cast<void*>(stack));
        std::string const transported = citMatchesName(const_cast<void*>(stack), name) ? name : std::string{};
        if (readJsonStringProperty(propertyBag, 8) != transported)
            writeJsonStringProperty(propertyBag, transported);
    } catch (...) { citlog::warn("CIT name transport: HUD binding failed safely"); }
    return result;
}

bool hkCitInventoryUpdate(void* renderer, void const* data) noexcept {
    auto const original = gFns.origCitInventoryUpdate;
    if (!original) return false;
    bool const result = original(renderer, data);
    if (!gCitModuleEnabled.load(std::memory_order_acquire) ||
        !gCitActive.load(std::memory_order_acquire) ||
        !renderer || !data || !gFns.citSetCustomName) return result;
    try {
        void const* bag = *reinterpret_cast<void* const*>(static_cast<uint8_t const*>(data) + 8);
        std::string const name = readJsonStringProperty(bag);
        if (name.empty()) return result;
        auto* stack = static_cast<uint8_t*>(renderer) + 0xf8;
        if (!citMatchesName(stack, name)) return result;
        struct RedactableString { std::string unredacted; std::optional<std::string> redacted; } custom{name, std::nullopt};
#if defined(__ANDROID__) && defined(__aarch64__)
        static_assert(sizeof(RedactableString) == 0x38);
#endif
        gFns.citSetCustomName(stack, &custom);
        if (readItemName(stack) != normalizeCitDisplayName(name))
            citlog::warn("CIT name transport: custom-name readback differed after renderer update");
    } catch (...) { citlog::warn("CIT name transport: inventory update failed safely"); }
    return result;
}

void configureCitFunctions(EngineFns const& fns) noexcept {
    gFns = fns;
}

void configureCitTextureReader(TextureReaderFn reader, void* context) noexcept {
    gTextureReader = reader;
    gTextureReaderContext = context;
}

void** origIconGetterSlot() noexcept {
    return reinterpret_cast<void**>(&gFns.origIconGetter);
}

void** origRenderFrameKeySlot() noexcept {
    return reinterpret_cast<void**>(&gFns.origRenderFrameKey);
}

void** origResourceReadSlot() noexcept {
    return reinterpret_cast<void**>(&gFns.origResourceRead);
}

void setCitEnabled(bool enabled) noexcept {
    gCitModuleEnabled.store(enabled, std::memory_order_release);
    if (!enabled) {
        gCitActive.store(false, std::memory_order_release);
        gCitAtlasReady.store(false, std::memory_order_release);
    }
}

void loadCitRules(std::vector<Ts::cit::Rule> rules) noexcept {
    try {
        
        std::stable_sort(rules.begin(), rules.end(),
                         [](Ts::cit::Rule const& a, Ts::cit::Rule const& b) {
                             return a.weight > b.weight;
                         });
        bool needsEnch = false, needsLore = false, needsCmd = false, needsPotion = false;
        for (auto& r : rules) {
            if (r.name) r.name->compile();
            if (r.lore) r.lore->compile();
            needsEnch   = needsEnch   || !r.enchantmentIds.empty() || !r.enchantmentLevels.empty();
            needsLore   = needsLore   || r.lore.has_value();
            needsCmd    = needsCmd    || !r.customModelData.empty();
            needsPotion = needsPotion || !r.potions.empty();
        }
        gCitNeedsEnch.store(needsEnch, std::memory_order_release);
        gCitNeedsLore.store(needsLore, std::memory_order_release);
        gCitNeedsCmd.store(needsCmd, std::memory_order_release);
        gCitNeedsPotion.store(needsPotion, std::memory_order_release);
        std::unique_lock lock(gCitMutex);
        gCitRules = std::move(rules);
        gCitAtlasReady.store(false, std::memory_order_release);
        gCitActive.store(gCitModuleEnabled.load(std::memory_order_acquire) &&
                         !gCitRules.empty(), std::memory_order_release);
        gCitCacheGeneration.fetch_add(1, std::memory_order_release);
    } catch (...) {}
}

void setCitDebug(bool enabled) noexcept {
    gCitDebug.store(enabled, std::memory_order_release);
}

int citRuleCount() noexcept {
    std::shared_lock rlock(gCitMutex);
    return int(gCitRules.size());
}

bool citAtlasReady() noexcept {
    return gCitAtlasReady.load(std::memory_order_acquire);
}

IconRecord hkIconGetter(void* stack, int first, int second) noexcept {
    if (!gFns.origIconGetter) return {};
    IconRecord record = gFns.origIconGetter(stack, first, second);
    if (!gCitActive.load(std::memory_order_acquire) || !gCitAtlasReady.load(std::memory_order_acquire)) return record;
    try {
        
        uint32_t origType = 0;
        std::memcpy(&origType, record.bytes.data() + 0x1c, sizeof(uint32_t));
        
        if (origType > 1) {
            if (origType != 3) return record;
            
            auto* keyStr = reinterpret_cast<std::string*>(record.bytes.data());
            if (!keyStr || keyStr->empty()) return record;
        }
        
        auto* keyStr = reinterpret_cast<std::string*>(record.bytes.data());
        if (!keyStr || keyStr->empty()) return record;

        static std::atomic<int> iconProbeCount{0};
        int const probe = iconProbeCount.fetch_add(1, std::memory_order_relaxed);
        if (probe < 64) {
            Ts::cit::Facts const facts = buildCitFacts(stack, *keyStr);
            bool const interesting = facts.name.has_value() || probe < 8;
            if (interesting)
                citlog::info("CIT icon probe: originalKey='{}' item='{}' name='{}'", *keyStr,
                          facts.id.empty() ? "<unreadable>" : facts.id,
                          facts.name.value_or("<missing>"));
        }

        if (gCitDebug.load(std::memory_order_acquire)) {
            auto* debugKeyStr = reinterpret_cast<std::string*>(record.bytes.data());
            std::string debugOrigKey = (debugKeyStr && !debugKeyStr->empty()) ? *debugKeyStr : "<empty>";
            Ts::cit::Facts debugFacts = buildCitFacts(stack, *keyStr);
            citlog::info("CIT DEBUG iconGetter: origKey='{}', itemId='{}', name='{}'",
                      debugOrigKey, debugFacts.id, debugFacts.name.value_or(""));
        }

        std::string citKey = findMatchingCitRule(stack, *keyStr);
        if (gCitDebug.load(std::memory_order_acquire)) {
            citlog::info("CIT DEBUG iconGetter: citKey='{}'", citKey.empty() ? "<none>" : citKey);
        }
        if (citKey.empty()) return record;

        keyStr->assign(citKey);
        
        if (origType == 3) {
            std::memset(record.bytes.data() + 0x20, 0, 0x18);
            uint32_t zero = 0;
            std::memcpy(record.bytes.data() + 0x1c, &zero, sizeof(uint32_t));
        }
        
        uint32_t zero = 0;
        std::memcpy(record.bytes.data() + 0x18, &zero, sizeof(uint32_t));
    } catch (...) {}
    return record;
}

RenderFrameKey hkRenderFrameKey(void* stack, void* mob, int frame) noexcept {
    if (!gFns.origRenderFrameKey) return {};
    RenderFrameKey key = gFns.origRenderFrameKey(stack, mob, frame);
    if (!gCitActive.load(std::memory_order_acquire) || !gCitAtlasReady.load(std::memory_order_acquire)) return key;
    try {
        
        uint64_t existingSpecial = 0;
        std::memcpy(&existingSpecial, key.bytes.data() + 0x10, sizeof(uint64_t));
        uint32_t secondWord = 0;
        std::memcpy(&secondWord, key.bytes.data() + 4, sizeof(uint32_t));

        uint64_t matchedGeneration = 0;
        int ruleIndex = findMatchingCitRuleIndex(stack, {}, &matchedGeneration);
        if (gCitDebug.load(std::memory_order_acquire)) {
            Ts::cit::Facts debugFacts = buildCitFacts(stack);
            citlog::info("CIT DEBUG renderFrameKey: existingSpecial={}, ruleIndex={}, itemId='{}', name='{}'",
                      existingSpecial, ruleIndex, debugFacts.id, debugFacts.name.value_or(""));
        }
        if (existingSpecial != 0) return key;
        if (ruleIndex < 0) return key;
        uint64_t const transport = (matchedGeneration << 32) | secondWord;
        std::memcpy(key.bytes.data() + 0x10, &transport, sizeof(uint64_t));

        uint32_t const taggedSecond = 0x4e440000U
                | static_cast<uint32_t>(ruleIndex + 1);
        std::memcpy(key.bytes.data() + 4, &taggedSecond, sizeof(uint32_t));
        if (gCitDebug.load(std::memory_order_acquire)) {
            citlog::info("CIT DEBUG renderFrameKey: tagged ruleIndex={}, transport=0x{:x}", ruleIndex, transport);
        }
    } catch (...) {}
    return key;
}

}  // namespace jc::runtime
