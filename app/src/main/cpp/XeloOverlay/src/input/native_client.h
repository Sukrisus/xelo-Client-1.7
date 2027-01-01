#pragma once

#include <cstdint>

// Shared by Keystrokes and Armor HUD. The client-update vtable entry is installed
// once, so enabling both modules never installs competing detours.
bool installNativeClientReader();
std::uintptr_t nativeClientGameBase();
void* nativeClientActiveClient();
