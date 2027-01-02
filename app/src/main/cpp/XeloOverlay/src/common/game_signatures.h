#pragma once

#include <cstddef>
#include <cstdint>

namespace xelo {

enum class GameSignature {
    Fullbright,
    SetupFogPlayer,
    NameTagThirdPerson,
    GetFov,
    RenderLevel,
    UpdatePlayerFromCamera,
    ClientInstanceGetLocalPlayer,
    MinecraftUIRenderContextDrawText,
    MinecraftUIRenderContextDrawDebugText,
    MinecraftUIRenderContextFillRectangle,
    MinecraftUIRenderContextFinish,
    MinecraftUIRenderContextGetFullClippingRectangle,
    MinecraftUIRenderContextFlushImages,
    MinecraftUIRenderContextFlushText,
    MinecraftUIRenderContextGetTexture,
    MinecraftUIRenderContextDrawImage,
    ItemStackBaseGetRawNameId,
    ClientInstanceGetGuiScale,
    ClientInstanceGetMinecraftGame,
    PlayerGetCarriedItem,
    ActorGetOffhandSlot,
    ItemStackBaseGetDamageValue,
    NbtTreeFind,
    ItemGetMaxDamage,
    BaseActorRenderContextCtor,
    BaseActorRenderContextDtor,
    ItemRendererRenderGuiItemNew,
    ClientInstanceUpdate,
    ResourcePacksInfoPacketHandle,
    ResourcePackStackPacketHandle,
    AppPlatformCtor,
    GeneralSettingsScreenControllerCtor,
    SettingsScreenControllerHandleMenuExit,
    ClientInstanceIsPreGame,
    ResourcePackManagerComposeFullStack,
    MinecraftGameFinalizeReload,
    MinecraftGameIsInEduMultiplayer,
    BlockGraphicsInitBlocks,
    BlockGraphicsGetForBlock,
    LevelBuilderRecreateBuilders,
    LevelRendererPlayerFrameUpdate,
    ClientInstanceGetTopScreenName,
    AppPlatformFireAppSuspended,
    AppPlatformFireAppResumed,
    LevelRendererCameraPreDimensionChanged,
    ComposeFullStackPatch,
    HandleMenuExitPatch,
    // PackSwitcher v1.0.5 has its own shorter local-player signature. Keep it
    // separate from the existing Armor HUD signature for this function.
    ClientInstanceGetLocalPlayerPackSwitcher,
    OreUiRegisterConfigs,
    // LeviLauncher Android pause/HUD screen lifecycle signatures. These are
    // ARM64 patterns from preloader_signature_rules_source.json (1.26.70+).
    PauseScreenControllerDtor,
    PauseScreenControllerOnOpen,
    HudScreenControllerDtor,
    HudScreenControllerOnOpen,
    ClientInstanceIsShowingMenu,
};

// Resolves an ARM64 code signature only when libminecraftpe contains one match.
std::uintptr_t resolveGameSignature(GameSignature signature);

bool readGameBytes(std::uintptr_t address, void* destination, std::size_t size);
bool writeGameBytes(std::uintptr_t address, const void* source, std::size_t size);

} // namespace xelo
