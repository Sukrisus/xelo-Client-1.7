#include <jni.h>
#include <android/log.h>

#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

#include "common/game_signatures.h"
#include "pl/Gloss.h"

namespace {

constexpr char kLogTag[] = "XeloForceCloseOreUI";

// libc++ predicate layout used by the supported ARM64 game build. The game
// keeps two opaque fields before the two boolean predicates in each entry.
struct OreUIConfig {
    void* unknown1;
    void* unknown2;
    std::function<bool()> predicate1;
    std::function<bool()> predicate2;
};

struct OreUi {
    std::unordered_map<std::string, OreUIConfig> configs;
};

static_assert(sizeof(std::function<bool()>) == 0x30,
        "Unexpected libc++ predicate layout");
static_assert(offsetof(OreUIConfig, predicate1) == 0x10,
        "Unexpected OreUI predicate offset");
static_assert(offsetof(OreUIConfig, predicate2) == 0x40,
        "Unexpected OreUI predicate offset");
static_assert(sizeof(OreUIConfig) == 0x70,
        "Unexpected OreUI config size");

using RegisterConfigs = void (*)(OreUi&, void*, bool, bool, void*);

std::atomic_bool enabled{false};
std::mutex hookMutex;
GHook registerHook = nullptr;
RegisterConfigs originalRegisterConfigs = nullptr;

void registerConfigsDetour(OreUi& oreUi, void* a2, bool a3, bool a4, void* a5) {
    if (originalRegisterConfigs != nullptr) {
        originalRegisterConfigs(oreUi, a2, a3, a4, a5);
    }
    if (!enabled.load(std::memory_order_acquire)) return;

    // The game caches these predicates during registration. Replacing them
    // after the original registration makes every screen use classic JSON UI.
    try {
        for (auto& item : oreUi.configs) {
            item.second.predicate1 = [] { return false; };
            item.second.predicate2 = [] { return false; };
        }
    } catch (...) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Could not replace OreUI predicates");
    }
}

bool installHook() {
    std::lock_guard<std::mutex> guard(hookMutex);
    if (registerHook != nullptr) return originalRegisterConfigs != nullptr;

    const std::uintptr_t address =
            xelo::resolveGameSignature(xelo::GameSignature::OreUiRegisterConfigs);
    if (address == 0) return false;

    GlossInit(false);
    GHook installed = GlossHookAddr(reinterpret_cast<void*>(address),
            reinterpret_cast<void*>(&registerConfigsDetour),
            reinterpret_cast<void**>(&originalRegisterConfigs), false, I_ARM64);
    if (installed == nullptr || originalRegisterConfigs == nullptr) {
        if (installed != nullptr) GlossHookDelete(installed);
        originalRegisterConfigs = nullptr;
        return false;
    }
    registerHook = installed;
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
            "OreUI registration hook installed");
    return true;
}

bool setEnabled(bool value) {
    if (!value) {
        // Keep the hook as a pass-through so disabling cannot race with game
        // registration or leave a partially installed inline hook behind.
        enabled.store(false, std::memory_order_release);
        return true;
    }
    if (enabled.load(std::memory_order_acquire)) return true;
    if (!installHook()) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "OreUI registration signature is unavailable");
        return false;
    }
    enabled.store(true, std::memory_order_release);
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ForceCloseOreUiMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean value) {
    return setEnabled(value == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
