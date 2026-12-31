#include <jni.h>
#include <android/log.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>

#include "common/game_signatures.h"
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

// Offsets for the ARM64 LevelRendererPlayer layout used by this client.
constexpr std::size_t kFogStartOffset = 0x434;
constexpr std::size_t kFogEndOffset = 0x438;
constexpr std::size_t kFogDensityOffset = 0x45C;

void setupFogDetour(void* renderer, void* screenContext, float value) {
    if (setupFogOriginal == nullptr) return;
    setupFogOriginal(renderer, screenContext, value);
    if (!noFogEnabled.load(std::memory_order_acquire) || renderer == nullptr) return;

    auto* base = reinterpret_cast<std::uint8_t*>(renderer);
    *reinterpret_cast<float*>(base + kFogStartOffset) = 999999.0f;
    *reinterpret_cast<float*>(base + kFogEndOffset) = 1000000.0f;
    *reinterpret_cast<float*>(base + kFogDensityOffset) = 0.0f;
}

bool setNoFog(bool enabled) {
    if (!enabled) {
        // The original function runs on every call, so the next fog update restores
        // the game's values. Keeping the hook installed also avoids unhook races.
        noFogEnabled.store(false, std::memory_order_release);
        return true;
    }
    if (setupFogHook != nullptr) {
        noFogEnabled.store(true, std::memory_order_release);
        return true;
    }

    std::lock_guard<std::mutex> guard(patchMutex);
    if (setupFogHook != nullptr) {
        noFogEnabled.store(true, std::memory_order_release);
        return true;
    }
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
    noFogEnabled.store(true, std::memory_order_release);
    return true;
}

} // namespace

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
