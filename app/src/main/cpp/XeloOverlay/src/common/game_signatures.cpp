#include "game_signatures.h"

#include <android/log.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

#include <array>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace xelo {
namespace {

constexpr char kLogTag[] = "XeloSignatures";
constexpr std::size_t kInstructionSize = 4;

struct SignatureSpec {
    GameSignature id;
    const char* pattern;
    int adjustment;
};

// Wildcards cover instruction operands, which can change with ASLR and build flags.
// The signatures are deliberately limited to executable ARM64 segments.
constexpr SignatureSpec kSpecs[] = {
    {GameSignature::Fullbright,
     "? ? ? A9 FD 03 00 91 ? ? ? F9 ? ? ? 52 ? ? ? F9 00 01 3F D6 "
     "? ? ? A8 ? ? ? ? ? ? ? A9 ? ? ? F9 FD 03 00 91 ? ? ? F9 "
     "F3 03 01 2A ? ? ? 52 ? ? ? F9 00 01 3F D6 E1 03 13 2A "
     "? ? ? F9 ? ? ? A8 ? ? ? ? ? ? ? A9 ? ? ? A9", 0},
    {GameSignature::SetupFogPlayer,
     "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 "
     "? ? ? 91 57 D0 3B D5 F3 03 00 AA E0 03 01 AA ? ? ? F9", 0},
    {GameSignature::NameTagThirdPerson,
     "? ? ? B2 ? ? ? A9 ? ? ? F9 7F 03 1A EB ? ? ? 54 "
     "? ? ? F9 ? ? ? F9 E0 03 1B AA", 16},
    {GameSignature::GetFov,
     "? ? ? FC ? ? ? 6D ? ? ? A9 ? ? ? F9 ? ? ? A9 "
     "? ? ? 91 08 40 20 1E F4 03 01 2A", 0},
    {GameSignature::RenderLevel,
     "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 "
     "? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 "
     "57 D0 3B D5 F3 03 00 AA", 0},
    {GameSignature::UpdatePlayerFromCamera,
     "? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 "
     "? ? ? 91 54 D0 3B D5 ? ? ? 52 F3 03 02 AA", 0},
    {GameSignature::ClientInstanceGetLocalPlayer,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 E8 03 00 AA ? ? ? 91 ? ? ? F9 ? ? ? 91 ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? 36 ? ? ? 91 ? ? ? 52 ? ? ? ? ? ? ? ? E0 03 1F AA ? ? ? F9 ? ? ? F8 1F 01 09 EB ? ? ? 54 ? ? ? A9 ? ? ? F9 ? ? ? 91 C0 03 5F D6 ? ? ? ? C0 03 5F D6 C0 03 5F D6 ? ? ? A9 ? ? ? F9", 0},
    {GameSignature::MinecraftUIRenderContextDrawText,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? F8 ? ? ? A9 ? ? ? BC", 0},
    {GameSignature::MinecraftUIRenderContextDrawDebugText,
     "? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 5A D0 3B D5 F3 03 00 AA ? ? ? 91 ? ? ? F9 F6 03 06 AA F5 03 05 AA", 0},
    {GameSignature::MinecraftUIRenderContextFillRectangle,
     "? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 08 40 20 1E F3 03 02 AA ? ? ? F9 F4 03 01 AA F5 03 00 AA", 0},
    {GameSignature::MinecraftUIRenderContextFinish,
     "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? F9 ? ? ? 1E", 0},
    {GameSignature::MinecraftUIRenderContextGetFullClippingRectangle,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 ? ? ? F9 ? ? ? F8 ? ? ? F9 ? ? ? F9 ? ? ? B4 ? ? ? 39 ? ? ? 36", 0},
    {GameSignature::MinecraftUIRenderContextFlushImages,
     "? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 58 D0 3B D5 ? ? ? F9 ? ? ? F8 ? ? ? A9 1F 01 09 EB ? ? ? 54 28 01 08 CB", 0},
    {GameSignature::MinecraftUIRenderContextFlushText,
     "? ? ? D1 ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 08 40 20 1E", 0},
    {GameSignature::ClientInstanceGetGuiScale,
     "? ? ? F9 ? ? ? F9 ? ? ? F9 20 00 1F D6 ? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 ? ? ? F9 ? ? ? F9", 0},
    {GameSignature::ClientInstanceGetMinecraftGame,
     "? ? ? F9 C0 03 5F D6 ? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 02 AA F4 03 01 AA", 0},
    {GameSignature::PlayerGetCarriedItem,
     "? ? ? F9 ? ? ? ? ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 56 D0 3B D5 F3 03 01 AA F4 03 00 AA", 0},
    {GameSignature::ActorGetOffhandSlot,
     "? ? ? A9 FD 03 00 91 ? ? ? 91 ? ? ? ? ? ? ? F9 ? ? ? F9 ? ? ? 52 ? ? ? A8 40 00 1F D6 ? ? ? 72", 0},
    {GameSignature::ItemStackBaseGetDamageValue,
     "? ? ? 79 C0 03 5F D6 08 24 21 8B ? ? ? 79 C0 03 5F D6 ? ? ? F9 ? ? ? B4 ? ? ? A9", 0},
    {GameSignature::ItemGetMaxDamage,
     "08 04 40 F9 ? ? ? B4 ? ? ? F9 ? ? ? B4 ? ? ? F9 ? ? ? F9 20 00 1F D6 E0 03 1F 2A C0 03 5F D6 ? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 00 AA", 0},
    {GameSignature::BaseActorRenderContextCtor,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 F3 03 00 AA F4 03 02 AA ? ? ? F9 F5 03 01 AA ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? A9 ? ? ? A9 ? ? ? F9", 0},
    {GameSignature::BaseActorRenderContextDtor,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? F9 ? ? ? ? ? ? ? 91 ? ? ? F9 ? ? ? F9 ? ? ? F9 ? ? ? B4 ? ? ? B9 ? ? ? 31 ? ? ? 54 ? ? ? ? ? ? ? 91 ? ? ? F8 ? ? ? 91 E1 03 14 AA 00 01 3F D6 E0 03 14 AA ? ? ? ? ? ? ? F9 ? ? ? B4 ? ? ? ? ? ? ? F9 ? ? ? B4 ? ? ? 91 ? ? ? 92 ? ? ? ? ? ? ? B5 ? ? ? F9 E0 03 13 AA ? ? ? F9", 0},
    {GameSignature::ItemRendererRenderGuiItemNew,
     "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 5B D0 3B D5 F4 03 00 AA E0 03 02 AA", 0},
};

struct Pattern {
    std::vector<std::uint8_t> value;
    std::vector<std::uint8_t> mask;
    int adjustment = 0;
};

Pattern compile(const SignatureSpec& spec) {
    Pattern result;
    result.adjustment = spec.adjustment;
    const char* cursor = spec.pattern;
    while (*cursor != '\0') {
        while (std::isspace(static_cast<unsigned char>(*cursor))) ++cursor;
        if (*cursor == '\0') break;
        if (*cursor == '?') {
            result.value.push_back(0);
            result.mask.push_back(0);
            ++cursor;
            if (*cursor == '?') ++cursor;
            continue;
        }
        if (!std::isxdigit(static_cast<unsigned char>(cursor[0])) ||
            !std::isxdigit(static_cast<unsigned char>(cursor[1]))) {
            result.value.clear();
            result.mask.clear();
            return result;
        }
        char hex[3] = {cursor[0], cursor[1], '\0'};
        result.value.push_back(static_cast<std::uint8_t>(std::strtoul(hex, nullptr, 16)));
        result.mask.push_back(0xff);
        cursor += 2;
    }
    if (result.value.empty() || result.value.size() % kInstructionSize != 0) {
        result.value.clear();
        result.mask.clear();
    }
    return result;
}

std::size_t indexOf(GameSignature id) {
    for (std::size_t i = 0; i < std::size(kSpecs); ++i) {
        if (kSpecs[i].id == id) return i;
    }
    return std::size(kSpecs);
}

bool isGameLibrary(const char* path) {
    if (path == nullptr) return false;
    std::string_view name(path);
    const std::size_t slash = name.find_last_of('/');
    if (slash != std::string_view::npos) name.remove_prefix(slash + 1);
    return name == "libminecraftpe.so";
}

bool matches(const std::uint8_t* bytes, const Pattern& pattern) {
    for (std::size_t i = 0; i < pattern.value.size(); ++i) {
        if ((bytes[i] & pattern.mask[i]) != pattern.value[i]) return false;
    }
    return true;
}

struct ScanResult {
    const Pattern* pattern = nullptr;
    std::uintptr_t address = 0;
    bool duplicate = false;
};

void scanSegment(std::uintptr_t start, std::size_t size, ScanResult& result) {
    const Pattern& pattern = *result.pattern;
    if (size < pattern.value.size()) return;
    const std::size_t alignment = (kInstructionSize - start % kInstructionSize) % kInstructionSize;
    for (std::size_t offset = alignment;
         offset + pattern.value.size() <= size;
         offset += kInstructionSize) {
        if (!matches(reinterpret_cast<const std::uint8_t*>(start + offset), pattern)) continue;
        const std::intptr_t adjusted = static_cast<std::intptr_t>(offset) + pattern.adjustment;
        if (adjusted < 0 || static_cast<std::size_t>(adjusted) + kInstructionSize > size) continue;
        const std::uintptr_t address = start + static_cast<std::size_t>(adjusted);
        if (result.address != 0 && result.address != address) {
            result.duplicate = true;
            return;
        }
        result.address = address;
    }
}

int visitModule(dl_phdr_info* info, std::size_t, void* data) {
    if (!isGameLibrary(info->dlpi_name)) return 0;
    auto& result = *static_cast<ScanResult*>(data);
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const auto& header = info->dlpi_phdr[i];
        if (header.p_type != PT_LOAD ||
            (header.p_flags & (PF_X | PF_R)) != (PF_X | PF_R) || header.p_filesz == 0) continue;
        scanSegment(info->dlpi_addr + header.p_vaddr, header.p_filesz, result);
        if (result.duplicate) return 1;
    }
    // A game library can be loaded more than once through different linker
    // namespaces. Use the first instance, just like the reference resolver;
    // scanning every instance would turn one match into a false duplicate.
    return 1;
}

std::uintptr_t findSignature(const Pattern& pattern) {
    ScanResult result;
    result.pattern = &pattern;
    dl_iterate_phdr(visitModule, &result);
    return result.duplicate ? 0 : result.address;
}

int protectionsAt(std::uintptr_t address) {
    std::ifstream maps("/proc/self/maps");
    std::string line;
    while (std::getline(maps, line)) {
        unsigned long long start = 0;
        unsigned long long end = 0;
        char permissions[5] = {};
        if (std::sscanf(line.c_str(), "%llx-%llx %4s", &start, &end, permissions) != 3) continue;
        if (address < start || address >= end) continue;
        int protection = 0;
        if (permissions[0] == 'r') protection |= PROT_READ;
        if (permissions[1] == 'w') protection |= PROT_WRITE;
        if (permissions[2] == 'x') protection |= PROT_EXEC;
        return protection;
    }
    return PROT_READ | PROT_EXEC;
}

} // namespace

std::uintptr_t resolveGameSignature(GameSignature signature) {
    static std::mutex lock;
    std::lock_guard<std::mutex> guard(lock);
    static std::array<std::uintptr_t, std::size(kSpecs)> resolved{};
    const std::size_t index = indexOf(signature);
    if (index >= resolved.size()) return 0;
    if (resolved[index] != 0) return resolved[index];

    const Pattern pattern = compile(kSpecs[index]);
    if (pattern.value.empty()) return 0;
    const std::uintptr_t address = findSignature(pattern);
    if (address == 0) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "No unique ARM64 match for signature %zu; game library or build may differ", index);
        return 0;
    }
    resolved[index] = address;
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
            "Resolved signature %zu at %p", index, reinterpret_cast<void*>(address));
    return address;
}

bool readGameBytes(std::uintptr_t address, void* destination, std::size_t size) {
    if (address == 0 || destination == nullptr || size == 0) return false;
    std::memcpy(destination, reinterpret_cast<const void*>(address), size);
    return true;
}

bool writeGameBytes(std::uintptr_t address, const void* source, std::size_t size) {
    if (address == 0 || source == nullptr || size == 0 || size - 1 > UINTPTR_MAX - address) return false;
    const long pageSizeValue = sysconf(_SC_PAGESIZE);
    const std::size_t pageSize = pageSizeValue > 0 ? static_cast<std::size_t>(pageSizeValue) : 4096;
    const std::uintptr_t firstPage = address & ~(static_cast<std::uintptr_t>(pageSize) - 1);
    const std::uintptr_t lastPage = (address + size - 1) & ~(static_cast<std::uintptr_t>(pageSize) - 1);
    const std::size_t length = static_cast<std::size_t>(lastPage - firstPage) + pageSize;
    const int originalProtection = protectionsAt(address);

    // Keep a byte-level backup as well as the caller's patch state. If the
    // final mprotect fails, the replacement may already be executing; putting
    // the old bytes back while the page is writable keeps both states in sync.
    std::vector<std::uint8_t> original(size);
    std::memcpy(original.data(), reinterpret_cast<const void*>(address), size);
    if (mprotect(reinterpret_cast<void*>(firstPage), length, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(address), source, size);
    __builtin___clear_cache(reinterpret_cast<char*>(address), reinterpret_cast<char*>(address) + size);
    if (mprotect(reinterpret_cast<void*>(firstPage), length, originalProtection) == 0) return true;

    std::memcpy(reinterpret_cast<void*>(address), original.data(), size);
    __builtin___clear_cache(reinterpret_cast<char*>(address), reinterpret_cast<char*>(address) + size);
    if (mprotect(reinterpret_cast<void*>(firstPage), length, originalProtection) != 0) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Could not restore memory protection after a failed game-byte write");
    }
    return false;
}

} // namespace xelo
