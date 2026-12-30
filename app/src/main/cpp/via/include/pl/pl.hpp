#pragma once

// Minimal declarations for the host ("PL") loader API surface that
// VIA imports:
//
//   pl::memory::resolveSignatures
//   pl::memory::hook / unhook / readBytes, pl::memory::HookHandle
//   pl::modmenu::registerModule / unregisterModule, ModuleInfo
//   pl::mod::ModContext, pl::mod::detail::load/enable/disable/unload<T>
//   PLGetModRegistration (the PL-facing exported symbol, @0x13400)
//
// In a real build, replace this header with the PL SDK headers and
// delete the stub implementations; VIA.cpp only uses the surface below.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pl {

namespace memory {

enum class HookPriority : int {
    // Values match pl::hook::Priority in Xelo's preloader.
    Highest = 0,
    High = 100,
    Normal = 200,
    Low = 300,
    Lowest = 400,
};

struct HookHandle {
    void* target = nullptr;
    void* detour = nullptr;
    bool installed = false;
};

// Resolves AArch64 signature strings ("AA ?? ?? F9 ...") against the
// named module's mappings. Returns signature -> address (absent if not
// found). VIA calls it with a length-7 span (core), length-2
// span (ResourcePackManager) and length-7 span (UI name propagation),
// always with module "libminecraftpe.so" (the 0x11 seen at the call
// sites is that string_view's length, 17).
std::unordered_map<std::string, std::uintptr_t> resolveSignatures(
    std::span<const std::string> signatures,
    std::string_view moduleName);

// Returns 0 on success. `*originalOut` receives the trampoline/original.
int hook(void* target, void* detour, void** originalOut, HookPriority priority);
void unhook(void* target, void* detour);
// Reads `size` bytes at `address`; returns an empty vector on failure.
std::vector<std::uint8_t> readBytes(std::uintptr_t address, std::size_t size);

} // namespace memory

namespace modmenu {

struct ModuleInfo {
    std::string id;          // "via.main" (unregisterModule/toggle key)
    std::string title;       // "Variable Item Appearances"
    std::string description; // "Exact item identifier and custom-name ..."
    std::function<void(std::string_view name, bool enabled)> onToggle;
};

bool registerModule(const ModuleInfo& info);
void unregisterModule(std::string_view name);

} // namespace modmenu

namespace mod {

class ModContext {
public:
    // Defined in VIA.cpp (as in the SDK): returns
    // <baseDir>/config, reading the base-directory string the loader
    // stores at offset 0xe0 of the context object.
    [[nodiscard]] std::string configDir() const;

private:
    char padding_[0xe0]{};
    std::string baseDir_; // loader-provided, at +0xe0
};

} // namespace mod

} // namespace pl
