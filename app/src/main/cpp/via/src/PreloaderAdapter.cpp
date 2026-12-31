#include <pl/pl.hpp>

#include "pl/Gloss.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

struct GlossHookKey {
    void* target = nullptr;
    void* detour = nullptr;
    bool operator==(const GlossHookKey&) const = default;
};

struct GlossHookKeyHash {
    std::size_t operator()(const GlossHookKey& key) const noexcept {
        return std::hash<void*>{}(key.target) ^ (std::hash<void*>{}(key.detour) << 1);
    }
};

std::mutex g_glossHookMutex;
std::unordered_map<GlossHookKey, GHook, GlossHookKeyHash> g_glossHooks;

struct Mapping {
    std::uintptr_t begin = 0;
    std::uintptr_t end = 0;
    bool executable = false;
};

bool modulePathMatches(const std::string& path, std::string_view moduleName) {
    if (moduleName.empty()) return true;
    std::string normalized = path;
    const std::string deletedSuffix = " (deleted)";
    if (normalized.ends_with(deletedSuffix)) {
        normalized.resize(normalized.size() - deletedSuffix.size());
    }
    if (normalized.empty()) return false;
    if (moduleName.front() == '/') return normalized == moduleName;
    const auto slash = normalized.rfind('/');
    std::string_view basename(normalized);
    if (slash != std::string::npos) basename.remove_prefix(slash + 1);
    if (basename == moduleName) return true;
    // Some loaders map a SONAME to a versioned on-disk filename.
    return basename.starts_with(moduleName) &&
           basename.size() > moduleName.size() &&
           basename[moduleName.size()] == '.';
}

std::vector<Mapping> readMappings(std::string_view moduleName, bool executableOnly) {
    std::vector<Mapping> result;
    std::ifstream maps("/proc/self/maps");
    std::string line;
    while (std::getline(maps, line)) {
        std::istringstream fields(line);
        std::string range;
        std::string permissions;
        std::string offset;
        std::string device;
        std::string inode;
        if (!(fields >> range >> permissions >> offset >> device >> inode)) continue;
        std::string path;
        std::getline(fields, path);
        const auto first = path.find_first_not_of(' ');
        if (first == std::string::npos) {
            if (!moduleName.empty()) continue;  // anonymous mapping
            path.clear();
        } else {
            path.erase(0, first);
            if (!modulePathMatches(path, moduleName)) continue;
        }
        if (permissions.size() < 3 || permissions[0] != 'r') continue;
        if (executableOnly && permissions[2] != 'x') continue;

        unsigned long long begin = 0;
        unsigned long long end = 0;
        if (std::sscanf(range.c_str(), "%llx-%llx", &begin, &end) != 2 || end <= begin) {
            continue;
        }
        result.push_back({static_cast<std::uintptr_t>(begin),
                          static_cast<std::uintptr_t>(end), permissions[2] == 'x'});
    }
    return result;
}

struct Pattern {
    std::vector<std::uint8_t> bytes;
    std::vector<bool> wildcard;
    std::size_t anchor = 0;
    bool valid = false;
};

Pattern parsePattern(const std::string& text) {
    Pattern pattern;
    std::size_t i = 0;
    while (i < text.size()) {
        if (std::isspace(static_cast<unsigned char>(text[i]))) {
            ++i;
            continue;
        }
        if (text[i] == '?') {
            pattern.bytes.push_back(0);
            pattern.wildcard.push_back(true);
            i += i + 1 < text.size() && text[i + 1] == '?' ? 2 : 1;
            continue;
        }
        if (i + 1 >= text.size() ||
            !std::isxdigit(static_cast<unsigned char>(text[i])) ||
            !std::isxdigit(static_cast<unsigned char>(text[i + 1]))) {
            return {};
        }
        char hex[3] = {text[i], text[i + 1], '\0'};
        pattern.bytes.push_back(static_cast<std::uint8_t>(std::strtoul(hex, nullptr, 16)));
        pattern.wildcard.push_back(false);
        i += 2;
    }
    if (pattern.bytes.empty()) return {};

    // Use the rightmost fixed byte as an anchor. Starting the next search
    // after the previous candidate start preserves overlapping matches.
    pattern.anchor = pattern.bytes.size() - 1;
    while (pattern.anchor > 0 && pattern.wildcard[pattern.anchor]) --pattern.anchor;
    if (pattern.wildcard[pattern.anchor]) return {};
    pattern.valid = true;
    return pattern;
}

bool matches(const Pattern& pattern, const std::uint8_t* data) {
    for (std::size_t i = 0; i < pattern.bytes.size(); ++i) {
        if (!pattern.wildcard[i] && pattern.bytes[i] != data[i]) return false;
    }
    return true;
}

struct Match {
    std::uintptr_t address = 0;
    bool ambiguous = false;
};

Match findInMapping(const Pattern& pattern, const Mapping& mapping) {
    const auto* base = reinterpret_cast<const std::uint8_t*>(mapping.begin);
    const std::size_t size = static_cast<std::size_t>(mapping.end - mapping.begin);
    Match result;
    std::size_t nextStart = 0;
    const std::uint8_t anchorByte = pattern.bytes[pattern.anchor];

    while (nextStart <= size && pattern.bytes.size() <= size - nextStart) {
        const std::size_t searchFrom = nextStart + pattern.anchor;
        if (searchFrom >= size) break;
        const void* found = std::memchr(base + searchFrom, anchorByte, size - searchFrom);
        if (found == nullptr) break;
        const auto anchorOffset = static_cast<std::size_t>(
            static_cast<const std::uint8_t*>(found) - base);
        if (anchorOffset < pattern.anchor) {
            ++nextStart;
            continue;
        }
        const std::size_t start = anchorOffset - pattern.anchor;
        if (start < nextStart) {
            ++nextStart;
            continue;
        }
        if (pattern.bytes.size() > size - start) break;
        if (matches(pattern, base + start)) {
            if (result.address != 0) return {0, true};
            result.address = mapping.begin + start;
        }
        nextStart = start + 1;
    }
    return result;
}

Match findUnique(const Pattern& pattern, const std::vector<Mapping>& mappings) {
    Match result;
    for (const Mapping& mapping : mappings) {
        Match current = findInMapping(pattern, mapping);
        if (current.ambiguous || (current.address != 0 && result.address != 0)) {
            return {0, true};
        }
        if (current.address != 0) result = current;
    }
    return result;
}

bool isReadable(std::uintptr_t address, std::size_t size) {
    if (size == 0) return true;
    for (const Mapping& mapping : readMappings({}, false)) {
        if (address < mapping.begin || address >= mapping.end) continue;
        const std::size_t available = static_cast<std::size_t>(mapping.end - address);
        if (size <= available) return true;
    }
    return false;
}

}  // namespace

namespace pl::memory {

int hook(void* target, void* detour, void** originalOut, HookPriority priority) {
    if (target == nullptr || detour == nullptr || originalOut == nullptr) return -1;
    (void)priority;
    const GlossHookKey key{target, detour};
    std::lock_guard lock(g_glossHookMutex);
    if (g_glossHooks.contains(key)) return -1;

    // Direct inline hooks do not require GlossHook's linker hooks.
    GlossInit(false);
    GHook handle = GlossHook(target, detour, originalOut);
    if (handle == nullptr || *originalOut == nullptr) {
        if (handle != nullptr) GlossHookDelete(handle);
        return -1;
    }
    g_glossHooks.emplace(key, handle);
    return 0;
}

void unhook(void* target, void* detour) {
    if (target == nullptr || detour == nullptr) return;
    const GlossHookKey key{target, detour};
    std::lock_guard lock(g_glossHookMutex);
    const auto it = g_glossHooks.find(key);
    if (it == g_glossHooks.end()) return;
    GlossHookDelete(it->second);
    g_glossHooks.erase(it);
}

std::vector<std::uint8_t> readBytes(std::uintptr_t address, std::size_t size) {
    if (address == 0 || size == 0 || !isReadable(address, size)) return {};
    std::vector<std::uint8_t> result(size);
    std::memcpy(result.data(), reinterpret_cast<const void*>(address), size);
    return result;
}

std::unordered_map<std::string, std::uintptr_t> resolveSignatures(
    std::span<const std::string> signatures,
    std::string_view moduleName) {
    std::unordered_map<std::string, std::uintptr_t> result;
    if (moduleName.empty()) return result;
    const std::vector<Mapping> mappings = readMappings(moduleName, true);
    if (mappings.empty()) return result;

    for (const std::string& signature : signatures) {
        const Pattern pattern = parsePattern(signature);
        if (!pattern.valid) continue;
        const Match match = findUnique(pattern, mappings);
        if (!match.ambiguous && match.address != 0) result.emplace(signature, match.address);
    }
    return result;
}

}  // namespace pl::memory

// Xelo owns the inbuilt mod-menu toggle through ViaMod.java. The standalone
// PL registration API is still exported, but this adapter does not register a
// second menu entry or duplicate the existing Xelo overlay.
namespace pl::modmenu {

bool registerModule(const ModuleInfo&) {
    return true;
}

void unregisterModule(std::string_view) {}

}  // namespace pl::modmenu
