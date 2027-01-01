#include <jni.h>
#include <android/log.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <time.h>
#include <cmath>

#include "common/game_signatures.h"
#include "misc/fog_color.h"
#include "pl/Gloss.h"

namespace {

using xelo::GameSignature;

constexpr char kLogTag[] = "XeloEffects";
std::mutex patchMutex;

struct SavedPatch {
    std::uintptr_t address = 0;
    std::array<std::uint8_t, 12> original{};
    bool applied = false;
};

bool restorePatch(SavedPatch& patch, std::size_t size) {
    if (!patch.applied) return true;
    if (!xelo::writeGameBytes(patch.address, patch.original.data(), size)) return false;
    patch.applied = false;
    return true;
}

bool applyPatch(SavedPatch& patch, GameSignature signature,
                const std::uint8_t* replacement, std::size_t size) {
    if (patch.applied) return true;
    if (patch.address == 0) patch.address = xelo::resolveGameSignature(signature);
    if (patch.address == 0) return false;
    if (!xelo::readGameBytes(patch.address, patch.original.data(), size)) return false;
    if (!xelo::writeGameBytes(patch.address, replacement, size)) return false;
    patch.applied = true;
    return true;
}

SavedPatch fullbrightPatch;
SavedPatch nameTagPatch;

bool setFullbright(bool enabled) {
    std::lock_guard<std::mutex> guard(patchMutex);
    if (!enabled) return restorePatch(fullbrightPatch, fullbrightPatch.original.size());

    // Return the maximum light value from the small brightness helper. These are
    // ARM64 instructions, not host-side addresses or a game-version-independent patch.
    constexpr std::array<std::uint32_t, 3> instructions = {
        0x52A88F40, 0x1E270000, 0xD65F03C0
    };
    std::array<std::uint8_t, 12> replacement{};
    std::memcpy(replacement.data(), instructions.data(), replacement.size());
    return applyPatch(fullbrightPatch, GameSignature::Fullbright,
            replacement.data(), replacement.size());
}

bool setNameTag(bool enabled) {
    std::lock_guard<std::mutex> guard(patchMutex);
    if (!enabled) return restorePatch(nameTagPatch, sizeof(std::uint32_t));

    // Skip the branch that suppresses the local player's third-person name tag.
    constexpr std::uint32_t nop = 0xD503201F;
    return applyPatch(nameTagPatch, GameSignature::NameTagThirdPerson,
            reinterpret_cast<const std::uint8_t*>(&nop), sizeof(nop));
}

using SetupFogFn = void (*)(void*, void*, float);
SetupFogFn setupFogOriginal = nullptr;
GHook setupFogHook = nullptr;
std::atomic_bool noFogEnabled{false};
std::atomic_bool fogColorEnabled{false};
std::atomic_bool fogMenuSuspended{false};
std::mutex fogConfigMutex;
bool fogRgbEnabled = false;
std::uint32_t fogColor = 0xFFFFFFFF; // #AARRGGBB; alpha is deliberately preserved.

// Offsets for the ARM64 LevelRendererPlayer layout used by this client.
constexpr std::size_t kFogColorRedOffset = 0x424;
constexpr std::size_t kFogColorGreenOffset = 0x428;
constexpr std::size_t kFogColorBlueOffset = 0x42C;
constexpr std::size_t kFogStartOffset = 0x434;
constexpr std::size_t kFogEndOffset = 0x438;
constexpr std::size_t kFogDensityOffset = 0x45C;

float fogChannel(std::uint32_t color, int shift) {
    return static_cast<float>((color >> shift) & 0xFF) / 255.f;
}

void fogRgbColor(float& r, float& g, float& b) {
    // Match the animated RGB cycle used by the other color-override mods.
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    float t = fmodf(((float)ts.tv_sec + (float)ts.tv_nsec * 1e-9f) * 0.5f * 6.0f, 6.0f);
    int i = static_cast<int>(t);
    float f = t - static_cast<float>(i);
    r = 1.f; g = 0.f; b = 0.f;
    switch (i % 6) {
        case 0: r = 1.f; g = f; b = 0.f; break;
        case 1: r = 1.f - f; g = 1.f; b = 0.f; break;
        case 2: r = 0.f; g = 1.f; b = f; break;
        case 3: r = 0.f; g = 1.f - f; b = 1.f; break;
        case 4: r = f; g = 0.f; b = 1.f; break;
        default: r = 1.f; g = 0.f; b = 1.f - f; break;
    }
}

void setupFogDetour(void* renderer, void* screenContext, float value) {
    if (setupFogOriginal == nullptr) return;
    setupFogOriginal(renderer, screenContext, value);
    if (renderer == nullptr) return;

    const bool removeFog = noFogEnabled.load(std::memory_order_acquire);
    const bool recolorFog = fogColorEnabled.load(std::memory_order_acquire)
            && !fogMenuSuspended.load(std::memory_order_acquire);
    if (!removeFog && !recolorFog) return;

    auto* base = reinterpret_cast<std::uint8_t*>(renderer);
    if (removeFog) {
        *reinterpret_cast<float*>(base + kFogStartOffset) = 999999.0f;
        *reinterpret_cast<float*>(base + kFogEndOffset) = 1000000.0f;
        *reinterpret_cast<float*>(base + kFogDensityOffset) = 0.0f;
    }
    if (recolorFog) {
        bool rgb = false;
        std::uint32_t color = 0xFFFFFFFF;
        {
            std::lock_guard<std::mutex> lock(fogConfigMutex);
            rgb = fogRgbEnabled;
            color = fogColor;
        }
        float r = 0.f, g = 0.f, b = 0.f;
        if (rgb) fogRgbColor(r, g, b);
        else {
            r = fogChannel(color, 16);
            g = fogChannel(color, 8);
            b = fogChannel(color, 0);
        }
        *reinterpret_cast<float*>(base + kFogColorRedOffset) = r;
        *reinterpret_cast<float*>(base + kFogColorGreenOffset) = g;
        *reinterpret_cast<float*>(base + kFogColorBlueOffset) = b;
        // Keep the renderer's alpha at 0x430 unchanged.
    }
}

bool ensureFogHook() {
    if (setupFogHook != nullptr) return true;
    std::lock_guard<std::mutex> guard(patchMutex);
    if (setupFogHook != nullptr) return true;
    const std::uintptr_t address = xelo::resolveGameSignature(GameSignature::SetupFogPlayer);
    if (address == 0) return false;
    // Direct inline hooks do not require GlossHook's linker hooks.
    GlossInit(false);
    GHook hook = GlossHook(reinterpret_cast<void*>(address),
            reinterpret_cast<void*>(&setupFogDetour),
            reinterpret_cast<void**>(&setupFogOriginal));
    if (hook == nullptr || setupFogOriginal == nullptr) {
        if (hook != nullptr) GlossHookDelete(hook);
        setupFogOriginal = nullptr;
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Could not install fog hook");
        return false;
    }
    setupFogHook = hook;
    return true;
}

bool setNoFog(bool enabled) {
    if (!enabled) {
        // The original function runs on every call, so the next fog update restores
        // the game's values. Keeping the hook installed also avoids unhook races.
        noFogEnabled.store(false, std::memory_order_release);
        return true;
    }
    if (!ensureFogHook()) return false;
    noFogEnabled.store(true, std::memory_order_release);
    return true;
}

} // namespace

namespace xelo::fog {

bool setEnabled(bool enabled) {
    if (!enabled) {
        fogColorEnabled.store(false, std::memory_order_release);
        return true;
    }
    if (!ensureFogHook()) return false;
    fogColorEnabled.store(true, std::memory_order_release);
    return true;
}

void setConfig(bool rgbEnabled, std::uint32_t color) {
    std::lock_guard<std::mutex> lock(fogConfigMutex);
    fogRgbEnabled = rgbEnabled;
    fogColor = color;
}

void setMenuSuspended(bool suspended) {
    fogMenuSuspended.store(suspended, std::memory_order_release);
}

} // namespace xelo::fog

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_FullbrightMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean enabled) {
    return setFullbright(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_NoFogMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean enabled) {
    return setNoFog(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_NameTagMod_patchNametag(
        JNIEnv*, jclass) {
    return setNameTag(true) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_NameTagMod_unpatchNametag(
        JNIEnv*, jclass) {
    return setNameTag(false) ? JNI_TRUE : JNI_FALSE;
}
