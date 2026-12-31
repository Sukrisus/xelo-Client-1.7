// FreeLook camera logic, adapted from QYCottage/BedrockTools (see LICENSE.BedrockTools).
// Built into libxelo_worldedit.so; GlossHook is shared through libpreloader.so.
#include <jni.h>
#include <android/log.h>
#include <string_view>
#include <atomic>
#include <mutex>
#include <array>
#include <cstring>
#include <link.h>
#include "pl/Gloss.h"
#include <bedrocktools/sdk/input/MoveInput.hpp>
namespace bedrocktools::sdk {
struct Player {
    void* rotationComponent(){return field<void*>(this, offsets::Actor::mActorRotationComponent);}
    void* level(){return field<void*>(this, offsets::Actor::mLevel);}
    void* dimension(){return field<void*>(this, offsets::Actor::mDimension);}
    void* entityContext(){return reinterpret_cast<char*>(this)+offsets::Actor::mEntityContext;}
};
}
namespace {
using namespace bedrocktools;
std::atomic_bool ready{}, enabled{};
std::atomic<void*> client{};
sdk::Player* (*getLocal)(void*);
sdk::Player* localPlayer(){
    auto c=client.load();
    return c && ready ? getLocal(c) : nullptr;
}
bool requested(){return ready && enabled;}
using UpdatePlayerFn = void (*)(void*, void*, sdk::Player*);
using TurnDeltaFn = void (*)(sdk::Player*, sdk::Vec2*);
using PerspectiveFn = int (*)(void*);
using HeadRotationGetFn = sdk::Vec2 (*)(sdk::Player*);
using HeadRotationSetFn = void (*)(sdk::Player*, float, float);

UpdatePlayerFn updatePlayerOriginal = nullptr;
TurnDeltaFn turnDeltaOriginal = nullptr;
PerspectiveFn perspectiveOriginal = nullptr;
HeadRotationGetFn getHeadRotation = nullptr;
HeadRotationSetFn setHeadRotation = nullptr;
std::recursive_mutex stateMutex;

constexpr std::uint16_t movementFlags = (1u << static_cast<unsigned>(MoveInputComponent::Flag::IsCameraRelativeMovementEnabled))
    | (1u << static_cast<unsigned>(MoveInputComponent::Flag::IsRotControlledByMoveDirection));

MoveInputComponent* moveInput(sdk::Player* player) {
    return player ? sdk::nativeMoveInputComponent(player->entityContext()) : nullptr;
}

struct Session {
    sdk::Player* player = nullptr;
    void* level = nullptr;
    void* dimension = nullptr;
    void* camera = nullptr;
    std::array<float, 4> rotation{};
    sdk::Vec2 headRotation{};
    std::array<float, 4> orientation{};
    sdk::Vec3 inputOrientation{};
    bool hasInput = false;
    std::uint16_t inputFlags = 0;
};

Session session;
Session lastCamera;

bool samePlayer(sdk::Player* player) {
    return player && session.player == player && session.level == player->level() &&
        session.dimension == player->dimension();
}

void restorePlayer(sdk::Player* player) {
    if (!samePlayer(player)) return;
    if (auto* rotation = player->rotationComponent()) {
        std::memcpy(rotation, session.rotation.data(), sizeof(session.rotation));
    }
    setHeadRotation(player, session.headRotation.x, session.headRotation.y);
}

void restoreInput(sdk::Player* player, bool finishing) {
    if (!samePlayer(player) || !session.hasInput) return;
    if (auto* input = moveInput(player)) {
        input->mCameraOrientation = session.inputOrientation;
        input->mFlagValues.value = static_cast<std::uint16_t>((input->mFlagValues.value & ~movementFlags) |
            (finishing ? session.inputFlags : 0));
    }
}

void discardSession(sdk::Player* player) {
    if (samePlayer(player) && session.hasInput) {
        if (auto* input = moveInput(player)) {
            input->mFlagValues.value = static_cast<std::uint16_t>((input->mFlagValues.value & ~movementFlags) | session.inputFlags);
        }
    }
    session = {};
    if (!player || lastCamera.player != player || lastCamera.level != player->level() ||
        lastCamera.dimension != player->dimension()) lastCamera = {};
}

bool beginSession(sdk::Player* player) {
    if (!player || player != localPlayer() || !ready) return false;
    if (samePlayer(player)) return true;
    discardSession(player);
    auto* rotation = player->rotationComponent();
    if (!rotation) return false;
    session.player = player;
    session.level = player->level();
    session.dimension = player->dimension();
    std::memcpy(session.rotation.data(), rotation, sizeof(session.rotation));
    session.headRotation = getHeadRotation(player);
    if (lastCamera.player == player && lastCamera.level == session.level &&
        lastCamera.dimension == session.dimension) {
        session.camera = lastCamera.camera;
        session.orientation = lastCamera.orientation;
    }
    if (auto* input = moveInput(player)) {
        session.hasInput = true;
        session.inputOrientation = input->mCameraOrientation;
        session.inputFlags = input->mFlagValues.value & movementFlags;
    }
    return true;
}

void updatePlayerDetour(void* camera, void* component, sdk::Player* player) {
    std::lock_guard lock(stateMutex);
    if (!updatePlayerOriginal) return;
    if (player != localPlayer()) {
        updatePlayerOriginal(camera, component, player);
        return;
    }
    if (requested() && camera && beginSession(player)) {
        if (session.camera != camera) {
            session.camera = camera;
            std::memcpy(session.orientation.data(),
                static_cast<char*>(camera) + sdk::offsets::CameraComponent::mOrientation,
                sizeof(session.orientation));
        }
        auto* orientation = static_cast<char*>(camera) + sdk::offsets::CameraComponent::mOrientation;
        std::array<float, 4> visibleOrientation;
        std::memcpy(visibleOrientation.data(), orientation, sizeof(visibleOrientation));
        std::memcpy(orientation, session.orientation.data(), sizeof(session.orientation));
        updatePlayerOriginal(camera, component, player);
        std::memcpy(orientation, visibleOrientation.data(), sizeof(visibleOrientation));
        restorePlayer(player);
        restoreInput(player, false);
        return;
    }
    if (samePlayer(player)) {
        restorePlayer(player);
        restoreInput(player, true);
        if (camera && session.camera == camera) {
            std::memcpy(static_cast<char*>(camera) + sdk::offsets::CameraComponent::mOrientation,
                session.orientation.data(), sizeof(session.orientation));
        }
        session = {};
    }
    updatePlayerOriginal(camera, component, player);
    if (camera && player) {
        lastCamera.player = player;
        lastCamera.level = player->level();
        lastCamera.dimension = player->dimension();
        lastCamera.camera = camera;
        std::memcpy(lastCamera.orientation.data(),
            static_cast<char*>(camera) + sdk::offsets::CameraComponent::mOrientation,
            sizeof(lastCamera.orientation));
    }
}

void turnDeltaDetour(sdk::Player* player, sdk::Vec2* delta) {
    std::lock_guard lock(stateMutex);
    if (!turnDeltaOriginal) return;
    const bool active = requested() && delta && beginSession(player);
    if (!active && samePlayer(player)) {
        restorePlayer(player);
        restoreInput(player, true);
    }
    turnDeltaOriginal(player, delta);
    if (active) {
        restorePlayer(player);
        restoreInput(player, false);
    }
}

int perspectiveDetour(void* self) {
    std::lock_guard lock(stateMutex);
    const int perspective = perspectiveOriginal ? perspectiveOriginal(self) : 0;
    auto* player = localPlayer();
    if (requested() && beginSession(player)) return 1; // third person, back view
    return perspective;
}

void synchronizePlayer(sdk::Player* player) {
    std::lock_guard lock(stateMutex);
    if (!player || (session.player && !samePlayer(player))) {
        discardSession(player);
        return;
    }
    if (requested() && beginSession(player)) {
        restorePlayer(player);
        restoreInput(player, false);
    } else if (samePlayer(player)) {
        restorePlayer(player);
        restoreInput(player, true);
        if (!session.camera) session = {};
    }
}

bool (*updateClient)(void*, bool, bool);
void (*tick)(sdk::Player*);

bool onClient(void* c, bool a, bool b) {
    client = c;
    if (!updateClient) return false;
    return updateClient(c, a, b);
}

void onTick(sdk::Player* p) {
    if (!tick) return;
    if (ready && p && p == localPlayer()) {
        synchronizePlayer(p);
        tick(p);
        if (p == localPlayer()) synchronizePlayer(p);
    } else {
        tick(p);
    }
}

// Every address below is only valid for this exact build (Minecraft 1.26.71 ARM64).
uintptr_t base;
int findGame(dl_phdr_info* info, size_t, void*) {
    if (!info->dlpi_name || !std::string_view(info->dlpi_name).ends_with("libminecraftpe.so")) return 0;
    constexpr unsigned char id[] = {0xfe,0x42,0xaf,0x05,0x77,0x97,0x17,0x40,0xc9,0x2f,0xf1,0x8c,0xd3,0x29,0x78,0xef,0x42,0x87,0xd8,0x24};
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const auto& h = info->dlpi_phdr[i];
        if (h.p_type != PT_NOTE) continue;
        auto p = reinterpret_cast<const unsigned char*>(info->dlpi_addr + h.p_vaddr);
        for (size_t j = 0; j + 36 <= h.p_filesz; j += 4) {
            if (!std::memcmp(p + j, "\x04\0\0\0\x14\0\0\0\x03\0\0\0GNU", 16) &&
                !std::memcmp(p + j + 16, id, sizeof(id))) base = info->dlpi_addr;
        }
    }
    return 1;
}

struct Binding { uintptr_t offset; void* detour; void** original; };
#define BIND(rva, fn, orig) {rva, reinterpret_cast<void*>(fn), reinterpret_cast<void**>(&orig)}

bool install() {
    if (ready) return true;
    dl_iterate_phdr(findGame, nullptr);
    if (!base) return false;

    getLocal = reinterpret_cast<decltype(getLocal)>(base + 0x90d801c);
    getHeadRotation = reinterpret_cast<HeadRotationGetFn>(base + 0xf5b2670);
    setHeadRotation = reinterpret_cast<HeadRotationSetFn>(base + 0xf5b25b0);

    GlossInit(false);
    const Binding bindings[] = {
        BIND(0x90d3aec, onClient, updateClient),
        BIND(0xa4f8d0c, onTick, tick),
        BIND(0x7d6858c, updatePlayerDetour, updatePlayerOriginal),
        BIND(0xa4fa630, turnDeltaDetour, turnDeltaOriginal),
        BIND(0x7d6570c, perspectiveDetour, perspectiveOriginal),
    };
    GHook handles[std::size(bindings)]{};
    size_t count = 0;
    for (const auto& h : bindings) {
        GHook handle = GlossHook(reinterpret_cast<void*>(base + h.offset), h.detour, h.original);
        handles[count] = handle;
        if (!handle || !*h.original) {
            if (handle) GlossHookDelete(handle);
            *h.original = nullptr;
            while (count) {
                const Binding& previous = bindings[--count];
                if (handles[count]) GlossHookDelete(handles[count]);
                *previous.original = nullptr;
            }
            __android_log_print(ANDROID_LOG_ERROR, "FreeLook", "Failed to install camera hooks");
            return false;
        }
        ++count;
    }
    ready = true;
    return true;
}
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_FreeLookMod_nativeSetEnabled(JNIEnv*, jclass, jboolean value) {
    // Disabling only clears the flag: the game thread restores the camera on its next frame.
    if (value && !install()) return JNI_FALSE;
    enabled = value;
    return JNI_TRUE;
}
