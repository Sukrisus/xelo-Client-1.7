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
    RenderItem,
    ItemInHandRenderObject,
    ItemInHandRendererRenderFirstPerson,
    ItemInHandRendererRenderHand,
    ItemInHandRendererTransformWorldMatrixFromJson,
    ItemInHandRendererApplyDefaultItemTransforms,
    ActorRenderDispatcherRender,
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
    ClientInstanceGetLocalPlayerPackSwitcher,
    OreUiRegisterConfigs,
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
