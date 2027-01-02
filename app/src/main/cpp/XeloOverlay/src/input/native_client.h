#pragma once

#include <cstdint>

// Shared by Keystrokes, Armor HUD, and the Debug Menu. The client-update vtable
// entry is installed once, so enabling these modules never installs competing
// detours.
using NativePlayerListener = void (*)(void* player);

bool installNativeClientReader();
std::uintptr_t nativeClientGameBase();
void* nativeClientActiveClient();

// The listeners are invoked on the game thread after ClientInstance::update.
void nativeClientSetPlayerListener(NativePlayerListener listener);
bool nativeClientHasPlayerListener();
void nativeClientPlayerUpdated(void* player);

using NativeClientUpdateListener = void (*)(void* client);
void nativeClientSetUpdateListener(NativeClientUpdateListener listener);
void nativeClientClientUpdated(void* client);
