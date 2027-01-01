#include "native_client.h"

// Implemented by keystrokes.cpp, which owns the single ClientInstance detour.
bool keystrokesInstallReader();
std::uintptr_t keystrokesReaderGameBase();
void* keystrokesReaderActiveClient();

bool installNativeClientReader() {
    return keystrokesInstallReader();
}

std::uintptr_t nativeClientGameBase() {
    return keystrokesReaderGameBase();
}

void* nativeClientActiveClient() {
    return keystrokesReaderActiveClient();
}
