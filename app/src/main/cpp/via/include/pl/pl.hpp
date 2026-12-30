#pragma once

// Xelo's Preloader adapter for the small memory API used by VIA.
// This is deliberately not the upstream LeviLauncher mod-registration API:
// Xelo owns loading, enabling, and disabling through JNI.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "pl/Hook.h"

namespace pl::memory {

// Values match pl::hook::Priority. VIA currently uses Normal for every hook.
enum class HookPriority : int {
    Highest = 0,
    Normal = 200,
    Lowest = 400,
};

std::unordered_map<std::string, std::uintptr_t> resolveSignatures(
    std::span<const std::string> signatures,
    std::string_view moduleName);

int hook(void* target, void* detour, void** originalOut, HookPriority priority);
void unhook(void* target, void* detour);
std::vector<std::uint8_t> readBytes(std::uintptr_t address, std::size_t size);

}  // namespace pl::memory
