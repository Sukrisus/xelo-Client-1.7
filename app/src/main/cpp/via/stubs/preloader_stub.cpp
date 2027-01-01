// Link-time placeholders for the host ("PL") loader API.
//
// VIA is loaded by the preloader, which provides the real
// pl::memory / pl::modmenu / pl::mod implementations at runtime.
// Linking against this stub library (installed as libpreloader.so,
// exactly like the runtime dependency the preloader expects) keeps
// those symbols as undefined imports in libVIA.so, to be satisfied
// by the host process when the library is dlopen'ed. The stub bodies
// below are never used when loaded through the real preloader.
#include <pl/pl.hpp>

namespace pl::memory {

std::unordered_map<std::string, std::uintptr_t> resolveSignatures(
    std::span<const std::string>, std::string_view) {
    return {};
}

int hook(void*, void*, void**, HookPriority) { return -1; }

void unhook(void*, void*) {}

std::vector<std::uint8_t> readBytes(std::uintptr_t, std::size_t) { return {}; }

} // namespace pl::memory

namespace pl::modmenu {

bool registerModule(const ModuleInfo&) { return false; }

void unregisterModule(std::string_view) {}

} // namespace pl::modmenu
