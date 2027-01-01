// InGamePackSwitcher v1.0.5, ported to Xelo's inbuilt native module runtime.
// The supplied LeviLauncher source targets Minecraft Bedrock 1.26.7* arm64.
#include <jni.h>
#include <android/log.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "common/game_signatures.h"
#include "pl/Gloss.h"

namespace {

using xelo::GameSignature;
constexpr char kLogTag[] = "XeloInGamePackSwitcher";
constexpr std::uint32_t kNopArm64 = 0xD503201F;

#define XELO_PACK_LOG(level, ...) \
    __android_log_print(level, kLogTag, __VA_ARGS__)

// ABI-compatible resource-location and RB-tree layouts used by the supplied
// TextureGroup lookup. Android's 64-bit libc++ string is 24 bytes.
struct ResourceLocation {
    std::int32_t fileSystem{0};
    std::int32_t padding{0};
    std::string path;
    std::uint64_t pathHash{0};
    std::uint64_t fullHash{0};
};

std::uint64_t fnv1a64(std::string_view value) noexcept {
    if (value.empty()) return 0;
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (unsigned char c : value) {
        hash = (hash * 0x100000001B3ULL) ^ static_cast<std::uint64_t>(c);
    }
    return hash;
}

struct RbTreeNode {
    RbTreeNode* left;
    RbTreeNode* right;
    RbTreeNode* parent;
    std::uintptr_t isBlack;
    ResourceLocation key;
    std::shared_ptr<void> value;
};

bool resourceLocationLess(const ResourceLocation& a, const ResourceLocation& b) noexcept {
    if (a.fullHash != b.fullHash) return a.fullHash < b.fullHash;
    const int comparison = a.path.compare(b.path);
    if (comparison != 0) return comparison < 0;
    return a.fileSystem < b.fileSystem;
}

const RbTreeNode* findTextureNode(std::uintptr_t mapBase,
                                  const ResourceLocation& key) noexcept {
    const auto* endNode = reinterpret_cast<const RbTreeNode*>(mapBase + 0x08);
    const RbTreeNode* current = endNode->left;
    const RbTreeNode* candidate = endNode;
    while (current != nullptr) {
        if (!resourceLocationLess(current->key, key)) {
            candidate = current;
            current = current->left;
        } else {
            current = current->right;
        }
    }
    if (candidate != endNode && !resourceLocationLess(key, candidate->key)) return candidate;
    return nullptr;
}

using FnAppPlatformCtor = void (*)(void*, void*, std::uint32_t);
using FnAppPlatformVoid = void (*)(void*);
using FnGeneralSettingsCtor = void (*)(void*, void*, bool, bool, std::uint64_t,
                                       std::uint64_t, std::uint64_t, std::uint64_t);
using FnSettingsHandleExit = void (*)(void*);
using FnClientInstanceIsPreGame = bool (*)(void*);
using FnClientInstanceGetLocalPlayer = void* (*)(void*);
using FnClientInstanceGetTopScreenName = std::string (*)(void*);
using FnComposeFullStack = void (*)(void*);
using FnFinalizeReload = void* (*)(void*, std::uint64_t, std::uint64_t, std::uint64_t,
                                   std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t);
using FnIsInEduMultiplayer = bool (*)(void*);
using FnBlockGraphicsInitBlocks = void (*)(void*, void*);
using FnBlockGraphicsGetForBlock = void* (*)(void*);
using FnLevelBuilderRecreate = void (*)(void*, void*);
using FnLevelRendererFrameUpdate = void (*)(void*, void*);
using FnLevelRendererPreDimChanged = void (*)(void*, void*);

FnAppPlatformCtor originalAppPlatformCtor = nullptr;
FnGeneralSettingsCtor originalGeneralSettingsCtor = nullptr;
FnSettingsHandleExit originalHandleMenuExit = nullptr;
FnClientInstanceIsPreGame originalIsPreGame = nullptr;
FnComposeFullStack originalComposeFullStack = nullptr;
FnFinalizeReload originalFinalizeReload = nullptr;
FnIsInEduMultiplayer originalIsInEduMultiplayer = nullptr;
FnBlockGraphicsInitBlocks originalInitBlocks = nullptr;
FnBlockGraphicsGetForBlock originalGetForBlock = nullptr;
FnLevelBuilderRecreate originalRecreateBuilders = nullptr;
FnLevelRendererFrameUpdate originalFrameUpdate = nullptr;

FnClientInstanceGetLocalPlayer functionGetLocalPlayer = nullptr;
FnClientInstanceGetTopScreenName functionGetTopScreenName = nullptr;
FnAppPlatformVoid functionFireAppSuspended = nullptr;
FnAppPlatformVoid functionFireAppResumed = nullptr;
FnLevelRendererPreDimChanged functionPreDimensionChanged = nullptr;

std::mutex stateMutex;
void* clientInstance = nullptr;
void* appPlatform = nullptr;
void* initBlocksArg1 = nullptr;
void* initBlocksArg2 = nullptr;
void* textureGroup = nullptr;
std::string lastSettingsScreen;
std::string lastLoggedTopScreen;

std::atomic_bool moduleEnabled{false};
std::atomic_bool installAttempted{false};
std::atomic_bool patchesInitialized{false};
std::atomic_bool pendingCompose{false};
std::atomic_bool exitingSettings{false};
std::atomic_bool needsPostReloadRefresh{false};
std::atomic_bool needsCloudsAndDimRefresh{false};

std::mutex hookMutex;
std::vector<GHook> installedHooks;
std::mutex patchMutex;

void* getLocalPlayer() noexcept {
    void* instance = nullptr;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        instance = clientInstance;
    }
    if (instance == nullptr || functionGetLocalPlayer == nullptr) return nullptr;
    return functionGetLocalPlayer(instance);
}

bool isInGame() noexcept {
    return getLocalPlayer() != nullptr;
}

struct PatchState {
    std::uintptr_t address{0};
    std::uint32_t expectedInstruction{0};
    std::uint32_t originalInstruction{0};
    bool applied{false};
};

PatchState composePatch{0, 0x36000436U, 0, false};
PatchState menuExitPatch{0, 0x34000068U, 0, false};

void syncOnePatch(PatchState& patch, bool enabled, const char* name) {
    std::lock_guard<std::mutex> lock(patchMutex);
    if (patch.address == 0) return;
    if (!enabled) {
        if (!patch.applied) return;
        if (xelo::writeGameBytes(patch.address, &patch.originalInstruction,
                                 sizeof(patch.originalInstruction))) {
            patch.applied = false;
            XELO_PACK_LOG(ANDROID_LOG_INFO, "Reverted %s", name);
        } else {
            XELO_PACK_LOG(ANDROID_LOG_WARN, "Could not revert %s", name);
        }
        return;
    }
    if (patch.applied) return;
    std::uint32_t current = 0;
    if (!xelo::readGameBytes(patch.address, &current, sizeof(current))) return;
    if (current != patch.expectedInstruction) {
        XELO_PACK_LOG(ANDROID_LOG_WARN,
                      "Skipping unverified patch %s: expected 0x%08x, found 0x%08x",
                      name, patch.expectedInstruction, current);
        return;
    }
    patch.originalInstruction = current;
    if (xelo::writeGameBytes(patch.address, &kNopArm64, sizeof(kNopArm64))) {
        patch.applied = true;
        XELO_PACK_LOG(ANDROID_LOG_INFO, "Applied verified patch %s", name);
    } else {
        XELO_PACK_LOG(ANDROID_LOG_WARN, "Could not apply patch %s", name);
    }
}

void syncPatches() {
    const bool enabled = moduleEnabled.load(std::memory_order_acquire);
    syncOnePatch(composePatch, enabled, "InGamePackSwitcher_composeFullStack");
    syncOnePatch(menuExitPatch, enabled, "InGamePackSwitcher_handleMenuExit");
}

void detourAppPlatformCtor(void* self, void* arg1, std::uint32_t arg2) {
    bool captured = false;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (appPlatform != self) {
            appPlatform = self;
            captured = true;
        }
    }
    if (captured) XELO_PACK_LOG(ANDROID_LOG_INFO, "Captured AppPlatform* = %p", self);
    if (originalAppPlatformCtor != nullptr) originalAppPlatformCtor(self, arg1, arg2);
}

void detourBlockGraphicsInitBlocks(void* arg1, void* arg2) {
    if (originalInitBlocks != nullptr) originalInitBlocks(arg1, arg2);
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        initBlocksArg1 = arg1;
        initBlocksArg2 = arg2;
    }
    XELO_PACK_LOG(ANDROID_LOG_INFO, "Captured BlockGraphics::initBlocks(%p, %p)", arg1, arg2);
}

void detourGeneralSettingsCtor(void* self, void* model, bool showGlobalResources,
                               bool isPreGame, std::uint64_t arg4, std::uint64_t arg5,
                               std::uint64_t arg6, std::uint64_t arg7) {
    if (!moduleEnabled.load(std::memory_order_acquire) || originalGeneralSettingsCtor == nullptr) {
        if (originalGeneralSettingsCtor != nullptr) {
            originalGeneralSettingsCtor(self, model, showGlobalResources, isPreGame,
                                        arg4, arg5, arg6, arg7);
        }
        return;
    }
    // Preserve the supplied mod's x4..x7 forwarding while opening Global Resources.
    originalGeneralSettingsCtor(self, model, true, true, arg4, arg5, arg6, arg7);
}

void detourHandleMenuExit(void* self) {
    const bool enabled = moduleEnabled.load(std::memory_order_acquire);
    void* localPlayer = getLocalPlayer();
    if (enabled && localPlayer != nullptr && originalHandleMenuExit != nullptr) {
        pendingCompose.store(true, std::memory_order_release);
        exitingSettings.store(true, std::memory_order_release);
        originalHandleMenuExit(self);
        exitingSettings.store(false, std::memory_order_release);
        return;
    }
    if (originalHandleMenuExit != nullptr) originalHandleMenuExit(self);
}

bool detourIsPreGame(void* self) {
    bool capturedFirst = false;
    bool updatedPointer = false;
    void* previous = nullptr;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (self != nullptr && clientInstance != self) {
            previous = clientInstance;
            clientInstance = self;
            if (previous == nullptr) capturedFirst = true;
            else updatedPointer = true;
        }
    }
    if (capturedFirst) XELO_PACK_LOG(ANDROID_LOG_INFO, "Captured ClientInstance* = %p", self);
    else if (updatedPointer) {
        XELO_PACK_LOG(ANDROID_LOG_INFO, "Updated ClientInstance*: %p -> %p", previous, self);
    }
    if (!patchesInitialized.exchange(true, std::memory_order_acq_rel)) syncPatches();

    if (originalIsPreGame == nullptr) return false;
    const bool original = originalIsPreGame(self);
    if (!moduleEnabled.load(std::memory_order_acquire)) return original;

    std::string topScreen;
    if (self != nullptr && functionGetTopScreenName != nullptr) {
        topScreen = functionGetTopScreenName(self);
    }

    bool lastWasGlobalTab = false;
    bool screenChanged = false;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (topScreen.find("screen_world_controls_and_settings") != std::string::npos
                || topScreen.find("screen_world_controls_and_settings_fullscreen")
                        != std::string::npos) {
            lastSettingsScreen = topScreen;
        }
        lastWasGlobalTab = lastSettingsScreen.find("global_texture_pack_tab") != std::string::npos;
        if (!topScreen.empty() && topScreen != lastLoggedTopScreen) {
            lastLoggedTopScreen = topScreen;
            screenChanged = true;
        }
    }

    bool result = false;
    if (original || exitingSettings.load(std::memory_order_acquire)) result = true;
    else if (topScreen.find("global_texture_pack_tab") != std::string::npos) result = true;
    else if (lastWasGlobalTab && topScreen == "screen") result = true;

    if (screenChanged) {
        XELO_PACK_LOG(ANDROID_LOG_INFO,
                      "TopScreen '%s' (original=%d, result=%d, globalTab=%d)",
                      topScreen.c_str(), original ? 1 : 0, result ? 1 : 0,
                      lastWasGlobalTab ? 1 : 0);
    }
    return result;
}

void detourComposeFullStack(void* self) {
    const bool enabled = moduleEnabled.load(std::memory_order_acquire);
    const bool inGame = isInGame();
    const bool pending = pendingCompose.load(std::memory_order_acquire);
    bool triggered = false;
    if (enabled && inGame && pending) {
        pendingCompose.store(false, std::memory_order_release);
        exitingSettings.store(false, std::memory_order_release);
        needsPostReloadRefresh.store(true, std::memory_order_release);
        triggered = true;
        XELO_PACK_LOG(ANDROID_LOG_INFO, "Triggered in-game resource-pack reload");
    }
    if (originalComposeFullStack != nullptr) originalComposeFullStack(self);
    if (triggered) XELO_PACK_LOG(ANDROID_LOG_INFO, "Resource-pack stack reload returned");
}

void* detourFinalizeReload(void* self, std::uint64_t a1, std::uint64_t a2,
                           std::uint64_t a3, std::uint64_t a4, std::uint64_t a5,
                           std::uint64_t a6, std::uint64_t a7) {
    if (originalFinalizeReload == nullptr) return nullptr;
    void* result = originalFinalizeReload(self, a1, a2, a3, a4, a5, a6, a7);
    if (!moduleEnabled.load(std::memory_order_acquire)
            || !needsPostReloadRefresh.exchange(false, std::memory_order_acq_rel)) {
        return result;
    }

    void* platform = nullptr;
    void* arg1 = nullptr;
    void* arg2 = nullptr;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        platform = appPlatform;
        arg1 = initBlocksArg1;
        arg2 = initBlocksArg2;
    }
    if (platform != nullptr && arg1 != nullptr && functionFireAppSuspended != nullptr
            && functionFireAppResumed != nullptr && originalInitBlocks != nullptr) {
        functionFireAppSuspended(platform);
        functionFireAppResumed(platform);
        originalInitBlocks(arg1, arg2);
        needsCloudsAndDimRefresh.store(true, std::memory_order_release);
        XELO_PACK_LOG(ANDROID_LOG_INFO, "Completed post-reload resource refresh steps");
    } else {
        XELO_PACK_LOG(ANDROID_LOG_WARN, "Post-reload refresh skipped: missing captured pointers");
    }
    return result;
}

bool detourIsInEduMultiplayer(void* self) {
    if (moduleEnabled.load(std::memory_order_acquire)) return true;
    return originalIsInEduMultiplayer != nullptr && originalIsInEduMultiplayer(self);
}

void* detourBlockGraphicsGetForBlock(void* block) {
    if (moduleEnabled.load(std::memory_order_acquire) && block != nullptr) {
        auto* clientData = *reinterpret_cast<void**>(
                reinterpret_cast<std::uintptr_t>(block) + 0x128);
        if (clientData != nullptr) {
            *reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(clientData) + 0x30) = nullptr;
        }
    }
    return originalGetForBlock != nullptr ? originalGetForBlock(block) : nullptr;
}

void detourLevelBuilderRecreate(void* self, void* group) {
    bool updated = false;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (textureGroup != group) {
            textureGroup = group;
            updated = true;
        }
    }
    if (updated) XELO_PACK_LOG(ANDROID_LOG_INFO, "Captured TextureGroup* = %p", group);
    if (originalRecreateBuilders != nullptr) originalRecreateBuilders(self, group);
}

void detourLevelRendererFrameUpdate(void* self, void* frameUpdateContext) {
    if (moduleEnabled.load(std::memory_order_acquire)
            && needsCloudsAndDimRefresh.load(std::memory_order_acquire) && isInGame()
            && needsCloudsAndDimRefresh.exchange(false, std::memory_order_acq_rel)) {
        void* group = nullptr;
        void* instance = nullptr;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            group = textureGroup;
            instance = clientInstance;
        }
        if (group != nullptr && instance != nullptr && functionGetLocalPlayer != nullptr
                && functionPreDimensionChanged != nullptr) {
            ResourceLocation clouds;
            clouds.fileSystem = 0;
            clouds.path = "textures/environment/clouds";
            clouds.pathHash = fnv1a64(clouds.path);
            clouds.fullHash = clouds.pathHash;

            auto* cloudsWeakPtr = reinterpret_cast<std::weak_ptr<void>*>(
                    reinterpret_cast<std::uintptr_t>(self) + 0xCA8);
            const RbTreeNode* node = findTextureNode(
                    reinterpret_cast<std::uintptr_t>(group) + 0x30, clouds);
            if (node != nullptr) *cloudsWeakPtr = node->value;
            else cloudsWeakPtr->reset();

            void* localPlayer = functionGetLocalPlayer(instance);
            if (localPlayer != nullptr) functionPreDimensionChanged(self, localPlayer);
            XELO_PACK_LOG(ANDROID_LOG_INFO, "Refreshed clouds and dimension rendering");
        } else {
            XELO_PACK_LOG(ANDROID_LOG_WARN, "Frame refresh skipped: missing renderer state");
        }
    }
    if (originalFrameUpdate != nullptr) originalFrameUpdate(self, frameUpdateContext);
}

std::uintptr_t resolve(GameSignature signature, const char* name) {
    const std::uintptr_t address = xelo::resolveGameSignature(signature);
    if (address == 0) {
        XELO_PACK_LOG(ANDROID_LOG_WARN, "Signature unavailable: %s", name);
    }
    return address;
}

void installHook(GameSignature signature, void* detour, void** original, const char* name) {
    const std::uintptr_t address = resolve(signature, name);
    if (address == 0) return;
    GlossInit(false);
    GHook hook = GlossHookAddr(reinterpret_cast<void*>(address), detour, original, false, I_ARM64);
    if (hook == nullptr || original == nullptr || *original == nullptr) {
        if (hook != nullptr) GlossHookDelete(hook);
        if (original != nullptr) *original = nullptr;
        XELO_PACK_LOG(ANDROID_LOG_WARN, "Could not install hook: %s", name);
        return;
    }
    std::lock_guard<std::mutex> lock(hookMutex);
    installedHooks.push_back(hook);
    XELO_PACK_LOG(ANDROID_LOG_INFO, "Installed hook: %s", name);
}

void install() {
    if (installAttempted.exchange(true, std::memory_order_acq_rel)) return;
    XELO_PACK_LOG(ANDROID_LOG_INFO, "Installing InGamePackSwitcher v1.0.5 hooks");

    functionGetLocalPlayer = reinterpret_cast<FnClientInstanceGetLocalPlayer>(
            resolve(GameSignature::ClientInstanceGetLocalPlayerPackSwitcher,
                    "ClientInstance::getLocalPlayer"));
    functionGetTopScreenName = reinterpret_cast<FnClientInstanceGetTopScreenName>(
            resolve(GameSignature::ClientInstanceGetTopScreenName, "ClientInstance::getTopScreenName"));
    functionFireAppSuspended = reinterpret_cast<FnAppPlatformVoid>(
            resolve(GameSignature::AppPlatformFireAppSuspended, "AppPlatform::_fireAppSuspended"));
    functionFireAppResumed = reinterpret_cast<FnAppPlatformVoid>(
            resolve(GameSignature::AppPlatformFireAppResumed, "AppPlatform::_fireAppResumed"));
    functionPreDimensionChanged = reinterpret_cast<FnLevelRendererPreDimChanged>(
            resolve(GameSignature::LevelRendererCameraPreDimensionChanged,
                    "LevelRendererCamera::preDimensionChanged"));

    composePatch.address = resolve(GameSignature::ComposeFullStackPatch,
                                   "ResourcePackManager::_composeFullStack patch");
    menuExitPatch.address = resolve(GameSignature::HandleMenuExitPatch,
                                    "SettingsScreenController::_handleMenuExitButton patch");

    installHook(GameSignature::AppPlatformCtor, reinterpret_cast<void*>(&detourAppPlatformCtor),
                reinterpret_cast<void**>(&originalAppPlatformCtor), "AppPlatform::AppPlatform");
    installHook(GameSignature::GeneralSettingsScreenControllerCtor,
                reinterpret_cast<void*>(&detourGeneralSettingsCtor),
                reinterpret_cast<void**>(&originalGeneralSettingsCtor),
                "GeneralSettingsScreenController::ctor");
    installHook(GameSignature::SettingsScreenControllerHandleMenuExit,
                reinterpret_cast<void*>(&detourHandleMenuExit),
                reinterpret_cast<void**>(&originalHandleMenuExit),
                "SettingsScreenController::_handleMenuExitButton");
    installHook(GameSignature::ClientInstanceIsPreGame,
                reinterpret_cast<void*>(&detourIsPreGame),
                reinterpret_cast<void**>(&originalIsPreGame), "ClientInstance::isPreGame");
    installHook(GameSignature::ResourcePackManagerComposeFullStack,
                reinterpret_cast<void*>(&detourComposeFullStack),
                reinterpret_cast<void**>(&originalComposeFullStack),
                "ResourcePackManager::_composeFullStack");
    installHook(GameSignature::MinecraftGameFinalizeReload,
                reinterpret_cast<void*>(&detourFinalizeReload),
                reinterpret_cast<void**>(&originalFinalizeReload), "MinecraftGame::_FinalizeLoad");
    installHook(GameSignature::MinecraftGameIsInEduMultiplayer,
                reinterpret_cast<void*>(&detourIsInEduMultiplayer),
                reinterpret_cast<void**>(&originalIsInEduMultiplayer),
                "MinecraftGame::isInEDUMultiplayerSession");
    installHook(GameSignature::BlockGraphicsInitBlocks,
                reinterpret_cast<void*>(&detourBlockGraphicsInitBlocks),
                reinterpret_cast<void**>(&originalInitBlocks), "BlockGraphics::initBlocks");
    installHook(GameSignature::BlockGraphicsGetForBlock,
                reinterpret_cast<void*>(&detourBlockGraphicsGetForBlock),
                reinterpret_cast<void**>(&originalGetForBlock), "BlockGraphics::getForBlock");
    installHook(GameSignature::LevelBuilderRecreateBuilders,
                reinterpret_cast<void*>(&detourLevelBuilderRecreate),
                reinterpret_cast<void**>(&originalRecreateBuilders),
                "LevelBuilder::recreateBuilders");
    installHook(GameSignature::LevelRendererPlayerFrameUpdate,
                reinterpret_cast<void*>(&detourLevelRendererFrameUpdate),
                reinterpret_cast<void**>(&originalFrameUpdate),
                "LevelRendererPlayer::frameUpdate");
}

bool setEnabled(bool enabled) {
    if (!enabled) {
        moduleEnabled.store(false, std::memory_order_release);
        pendingCompose.store(false, std::memory_order_release);
        exitingSettings.store(false, std::memory_order_release);
        needsPostReloadRefresh.store(false, std::memory_order_release);
        needsCloudsAndDimRefresh.store(false, std::memory_order_release);
        syncPatches();
        return true;
    }
    // Like the supplied module, installation is non-blocking: a missing
    // signature is logged and leaves that hook as a pass-through.
    install();
    moduleEnabled.store(true, std::memory_order_release);
    syncPatches();
    return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_InGamePackSwitcherMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean enabled) {
    return setEnabled(enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
