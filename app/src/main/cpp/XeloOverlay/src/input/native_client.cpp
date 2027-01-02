#include "native_client.h"

#include <atomic>

// Implemented by keystrokes.cpp, which owns the single ClientInstance detour.
bool keystrokesInstallReader();
std::uintptr_t keystrokesReaderGameBase();
void* keystrokesReaderActiveClient();

namespace {
std::atomic<NativePlayerListener> playerListener{nullptr};
std::atomic<NativeClientUpdateListener> updateListener{nullptr};
}

bool installNativeClientReader() {
    return keystrokesInstallReader();
}

std::uintptr_t nativeClientGameBase() {
    return keystrokesReaderGameBase();
}

void* nativeClientActiveClient() {
    return keystrokesReaderActiveClient();
}

void nativeClientSetPlayerListener(NativePlayerListener listener) {
    playerListener.store(listener, std::memory_order_release);
}

bool nativeClientHasPlayerListener() {
    return playerListener.load(std::memory_order_acquire) != nullptr;
}

void nativeClientPlayerUpdated(void* player) {
    NativePlayerListener listener = playerListener.load(std::memory_order_acquire);
    if (listener != nullptr) listener(player);
}

void nativeClientSetUpdateListener(NativeClientUpdateListener listener) {
    updateListener.store(listener, std::memory_order_release);
}

void nativeClientClientUpdated(void* client) {
    NativeClientUpdateListener listener = updateListener.load(std::memory_order_acquire);
    if (listener != nullptr) listener(client);
}
