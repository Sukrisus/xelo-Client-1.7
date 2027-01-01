// Ported from BedrockTools' ForceGlobalRP module (MIT, Copyright (c) 2026 RadiantByte).
#include <jni.h>
#include <android/log.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>

#include "common/game_signatures.h"
#include "pl/Gloss.h"

namespace {

constexpr char kLogTag[] = "XeloForceGlobalRP";

struct Packet;
using PacketHandleFn = void (*)(void*, void*, void*, std::shared_ptr<Packet>&);

std::mutex hookMutex;
std::atomic_bool forceGlobalRPEnabled{false};

GHook resourcePacksInfoHook = nullptr;
GHook resourcePackStackHook = nullptr;
PacketHandleFn originalResourcePacksInfo = nullptr;
PacketHandleFn originalResourcePackStack = nullptr;

// BedrockTools packet layout for the resource-pack dispatch thunks.
constexpr std::size_t kInfoResourcePackRequired = 0x30;
constexpr std::size_t kInfoForceDisableVibrantVisuals = 0x33;
constexpr std::size_t kStackResourcePackRequired = 0x68;

void resourcePacksInfoDetour(void* self, void* a1, void* a2,
        std::shared_ptr<Packet>& packet) {
    if (forceGlobalRPEnabled.load(std::memory_order_acquire) && packet.get() != nullptr) {
        auto* bytes = reinterpret_cast<std::uint8_t*>(packet.get());
        bytes[kInfoResourcePackRequired] = 0;
        bytes[kInfoForceDisableVibrantVisuals] = 0;
    }
    if (originalResourcePacksInfo != nullptr) {
        originalResourcePacksInfo(self, a1, a2, packet);
    }
}

void resourcePackStackDetour(void* self, void* a1, void* a2,
        std::shared_ptr<Packet>& packet) {
    if (forceGlobalRPEnabled.load(std::memory_order_acquire) && packet.get() != nullptr) {
        auto* bytes = reinterpret_cast<std::uint8_t*>(packet.get());
        bytes[kStackResourcePackRequired] = 0;
    }
    if (originalResourcePackStack != nullptr) {
        originalResourcePackStack(self, a1, a2, packet);
    }
}

bool installHook(xelo::GameSignature signature, void* detour, GHook& hook,
        PacketHandleFn& original) {
    const std::uintptr_t address = xelo::resolveGameSignature(signature);
    if (address == 0) return false;

    // Direct inline hooks do not require GlossHook's linker hooks.
    GlossInit(false);
    GHook installed = GlossHook(reinterpret_cast<void*>(address), detour,
            reinterpret_cast<void**>(&original));
    if (installed == nullptr || original == nullptr) {
        if (installed != nullptr) GlossHookDelete(installed);
        original = nullptr;
        return false;
    }
    hook = installed;
    return true;
}

void removeHook(GHook& hook, PacketHandleFn& original) {
    if (hook != nullptr) GlossHookDelete(hook);
    hook = nullptr;
    original = nullptr;
}

bool installHooks() {
    if (resourcePacksInfoHook != nullptr && resourcePackStackHook != nullptr) return true;

    if (!installHook(xelo::GameSignature::ResourcePacksInfoPacketHandle,
            reinterpret_cast<void*>(&resourcePacksInfoDetour), resourcePacksInfoHook,
            originalResourcePacksInfo)) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "ResourcePacksInfoPacket hook is unavailable for this game build");
        return false;
    }
    if (!installHook(xelo::GameSignature::ResourcePackStackPacketHandle,
            reinterpret_cast<void*>(&resourcePackStackDetour), resourcePackStackHook,
            originalResourcePackStack)) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "ResourcePackStackPacket hook is unavailable for this game build");
        removeHook(resourcePacksInfoHook, originalResourcePacksInfo);
        return false;
    }
    return true;
}

bool setEnabled(bool enabled) {
    if (!enabled) {
        // Keep the hooks installed. Their detours pass through when disabled,
        // avoiding unhook races with packet dispatch on the game thread.
        forceGlobalRPEnabled.store(false, std::memory_order_release);
        return true;
    }

    std::lock_guard<std::mutex> guard(hookMutex);
    if (forceGlobalRPEnabled.load(std::memory_order_acquire)) return true;
    if (!installHooks()) return false;
    forceGlobalRPEnabled.store(true, std::memory_order_release);
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ForceGlobalRPMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean enabled) {
    return setEnabled(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
