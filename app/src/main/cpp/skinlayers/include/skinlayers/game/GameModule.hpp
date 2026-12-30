#pragma once
// Locates the loaded libminecraftpe.so, identifies its build and exposes the verified layout.

#include <cstdint>
#include <string>

#include "skinlayers/game/GameLayout.hpp"

namespace skinlayers::game {

struct GameModule {
    std::uintptr_t base = 0;   // load bias
    std::string path;
    std::string buildId;       // lowercase hex GNU build-id
    const GameLayout* layout = nullptr;

    [[nodiscard]] bool supported() const noexcept { return base != 0 && layout != nullptr; }
    [[nodiscard]] std::uintptr_t addr(std::uintptr_t rva) const noexcept { return base + rva; }

    static GameModule detect();
};

} // namespace skinlayers::game
