#pragma once

#include <cstdint>

// Called by the shared client-update detour after the original game update.
bool armorHudIsActive();
std::uint64_t armorHudUpdateEpoch();
void armorHudOnClientUpdate(void* player, std::uint64_t epoch);
