#include "game_signatures.h"

#include <android/log.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace xelo {
namespace {

constexpr char kLogTag[] = "XeloSignatures";
constexpr std::size_t kInstructionSize = 4;

struct SignatureSpec {
    GameSignature id;
    const char* pattern;
    int adjustment;
};

// Wildcards cover instruction operands, which can change with ASLR and build flags.
// The signatures are deliberately limited to executable ARM64 segments.
constexpr SignatureSpec kSpecs[] = {
    {GameSignature::Fullbright,
     "? ? ? A9 FD 03 00 91 ? ? ? F9 ? ? ? 52 ? ? ? F9 00 01 3F D6 "
     "? ? ? A8 ? ? ? ? ? ? ? A9 ? ? ? F9 FD 03 00 91 ? ? ? F9 "
     "F3 03 01 2A ? ? ? 52 ? ? ? F9 00 01 3F D6 E1 03 13 2A "
     "? ? ? F9 ? ? ? A8 ? ? ? ? ? ? ? A9 ? ? ? A9", 0},
    {GameSignature::SetupFogPlayer,
     "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 "
     "? ? ? 91 57 D0 3B D5 F3 03 00 AA E0 03 01 AA ? ? ? F9", 0},
    {GameSignature::NameTagThirdPerson,
     "? ? ? B2 ? ? ? A9 ? ? ? F9 7F 03 1A EB ? ? ? 54 "
     "? ? ? F9 ? ? ? F9 E0 03 1B AA", 16},
    {GameSignature::GetFov,
     "? ? ? FC ? ? ? 6D ? ? ? A9 ? ? ? F9 ? ? ? A9 "
     "? ? ? 91 08 40 20 1E F4 03 01 2A", 0},
    {GameSignature::RenderLevel,
     "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 "
     "? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 "
     "57 D0 3B D5 F3 03 00 AA", 0},
    {GameSignature::UpdatePlayerFromCamera,
     "? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 "
     "? ? ? 91 54 D0 3B D5 ? ? ? 52 F3 03 02 AA", 0},
    {GameSignature::ClientInstanceGetLocalPlayer,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 E8 03 00 AA ? ? ? 91 ? ? ? F9 ? ? ? 91 ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? 36 ? ? ? 91 ? ? ? 52 ? ? ? ? ? ? ? ? E0 03 1F AA ? ? ? F9 ? ? ? F8 1F 01 09 EB ? ? ? 54 ? ? ? A9 ? ? ? F9 ? ? ? 91 C0 03 5F D6 ? ? ? ? C0 03 5F D6 C0 03 5F D6 ? ? ? A9 ? ? ? F9", 0},
    {GameSignature::MinecraftUIRenderContextDrawText,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? F8 ? ? ? A9 ? ? ? BC", 0},
    {GameSignature::MinecraftUIRenderContextDrawDebugText,
     "? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 5A D0 3B D5 F3 03 00 AA ? ? ? 91 ? ? ? F9 F6 03 06 AA F5 03 05 AA", 0},
    {GameSignature::MinecraftUIRenderContextFillRectangle,
     "? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 08 40 20 1E F3 03 02 AA ? ? ? F9 F4 03 01 AA F5 03 00 AA", 0},
    {GameSignature::MinecraftUIRenderContextFinish,
     "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? F9 ? ? ? 1E", 0},
    {GameSignature::MinecraftUIRenderContextGetFullClippingRectangle,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 ? ? ? F9 ? ? ? F8 ? ? ? F9 ? ? ? F9 ? ? ? B4 ? ? ? 39 ? ? ? 36", 0},
    {GameSignature::MinecraftUIRenderContextFlushImages,
     "? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 58 D0 3B D5 ? ? ? F9 ? ? ? F8 ? ? ? A9 1F 01 09 EB ? ? ? 54 28 01 08 CB", 0},
    {GameSignature::MinecraftUIRenderContextFlushText,
     "? ? ? D1 ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 08 40 20 1E", 0},
    {GameSignature::MinecraftUIRenderContextGetTexture,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 58 D0 3B D5 F3 03 08 AA F6 03 00 AA ? ? ? F9 E0 03 01 AA", 0},
    {GameSignature::MinecraftUIRenderContextDrawImage,
     "? ? ? D1 ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 48 D0 3B D5 F9 03 06 2A", 0},
    {GameSignature::ItemStackBaseGetRawNameId,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 08 AA ? ? ? F9 ? ? ? F8 ? ? ? F9 ? ? ? A9 ? ? ? F9 ? ? ? B4 ? ? ? F9", 0},
    {GameSignature::ClientInstanceGetGuiScale,
     "? ? ? F9 ? ? ? F9 ? ? ? F9 20 00 1F D6 ? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 ? ? ? F9 ? ? ? F9", 0},
    {GameSignature::ClientInstanceGetMinecraftGame,
     "? ? ? F9 C0 03 5F D6 ? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 02 AA F4 03 01 AA", 0},
    {GameSignature::PlayerGetCarriedItem,
     "? ? ? F9 ? ? ? ? ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 56 D0 3B D5 F3 03 01 AA F4 03 00 AA", 0},
    {GameSignature::ActorGetOffhandSlot,
     "? ? ? A9 FD 03 00 91 ? ? ? 91 ? ? ? ? ? ? ? F9 ? ? ? F9 ? ? ? 52 ? ? ? A8 40 00 1F D6 ? ? ? 72", 0},
    {GameSignature::ItemStackBaseGetDamageValue,
     "? ? ? 79 C0 03 5F D6 08 24 21 8B ? ? ? 79 C0 03 5F D6 ? ? ? F9 ? ? ? B4 ? ? ? A9", 0},
    {GameSignature::NbtTreeFind,
     "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 F3 03 00 AA ? ? ? F8 ? ? ? B4 ? ? ? A9 F5 03 13 AA ? ? ? ? F5 03 17 AA ? ? ? F8 ? ? ? B4 ? ? ? 39 ? ? ? 36 ? ? ? F9 ? ? ? 36 ? ? ? F9 1F 03 16 EB E0 03 14 AA 02 33 96 9A ? ? ? ? ? ? ? 34 ? ? ? 37 ? ? ? 52 1F 01 00 71 ? ? ? 54 ? ? ? 52 1F 01 00 71 ? ? ? 54 ? ? ? ? ? ? ? 91 ? ? ? 37 ? ? ? D3 1F 03 16 EB E0 03 14 AA 02 33 96 9A ? ? ? ? ? ? ? 35 DF 02 18 EB ? ? ? 54 E8 03 1F 2A 1F 01 00 71 ? ? ? 54 ? ? ? ? ? ? ? 54 ? ? ? 52 1F 01 00 71 ? ? ? 54 E9 03 1F AA 1F 01 00 71 ? ? ? 54 ? ? ? ? BF 02 13 EB ? ? ? 54 ? ? ? 39 ? ? ? A9 E0 03 14 AA ? ? ? D3 ? ? ? 72 ? ? ? 91 01 01 8B 9A 57 01 89 9A FF 02 16 EB E2 32 96 9A ? ? ? ? DF 02 17 EB E8 27 9F 1A 1F 00 00 71 E9 A7 9F 1A 08 01 89 1A 1F 01 00 71 73 12 95 9A E0 03 13 AA ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A8 C0 03 5F D6 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? ? ? ? ? 91 ? ? ? 08 ? ? ? 36 ? ? ? A9", 0},
    {GameSignature::ItemGetMaxDamage,
     "08 04 40 F9 ? ? ? B4 ? ? ? F9 ? ? ? B4 ? ? ? F9 ? ? ? F9 20 00 1F D6 E0 03 1F 2A C0 03 5F D6 ? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 00 AA", 0},
    {GameSignature::BaseActorRenderContextCtor,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 F3 03 00 AA F4 03 02 AA ? ? ? F9 F5 03 01 AA ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? A9 ? ? ? A9 ? ? ? F9", 0},
    {GameSignature::BaseActorRenderContextDtor,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? F9 ? ? ? ? ? ? ? 91 ? ? ? F9 ? ? ? F9 ? ? ? F9 ? ? ? B4 ? ? ? B9 ? ? ? 31 ? ? ? 54 ? ? ? ? ? ? ? 91 ? ? ? F8 ? ? ? 91 E1 03 14 AA 00 01 3F D6 E0 03 14 AA ? ? ? ? ? ? ? F9 ? ? ? B4 ? ? ? ? ? ? ? F9 ? ? ? B4 ? ? ? 91 ? ? ? 92 ? ? ? ? ? ? ? B5 ? ? ? F9 E0 03 13 AA ? ? ? F9", 0},
    {GameSignature::ItemRendererRenderGuiItemNew,
     "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 5B D0 3B D5 F4 03 00 AA E0 03 02 AA", 0},
    // BedrockTools View Model signatures. These seven entries were verified
    // as unique matches in the supplied 1.26.71.01_RC0 ARM64 game ELF.
    {GameSignature::RenderItem,
     "? ? ? FC ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D1 ? ? ? B9 59 D0 3B D5", 0},
    {GameSignature::ItemInHandRenderObject,
     "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 5A D0 3B D5 F7 03 00 AA E0 03 01 AA ? ? ? F9", 0},
    {GameSignature::ItemInHandRendererRenderFirstPerson,
     "? ? ? D1 ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 F7 03 03 2A", 0},
    {GameSignature::ItemInHandRendererRenderHand,
     "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 "
     "? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 "
     "59 D0 3B D5 F5 03 00 AA", 0},
    {GameSignature::ItemInHandRendererTransformWorldMatrixFromJson,
     "? ? ? D1 ? ? ? FD ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 59 D0 3B D5 F3 03 00 AA E0 03 01 AA ? ? ? F9 08 40 20 1E F4 03 03 2A", 0},
    {GameSignature::ItemInHandRendererApplyDefaultItemTransforms,
     "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 F5 03 04 AA", 0},
    {GameSignature::ActorRenderDispatcherRender,
     "E6 03 05 2A E5 03 04 AA E4 03 03 AA ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? D1 ? ? ? FD", 0},
    {GameSignature::ClientInstanceUpdate,
     "59 D0 3B D5 ? ? ? 52 F5 03 02 2A 28 17 40 F9 F4 03 01 2A F3 03 00 AA", -36},
    {GameSignature::ResourcePacksInfoPacketHandle,
     "48 00 40 F9 E0 03 02 AA ? ? ? F9 03 75 40 F9 60 00 1F D6 ? ? ? ? ? ? ? 91 08 00 00 F9", 0},
    {GameSignature::ResourcePackStackPacketHandle,
     "48 00 40 F9 E0 03 02 AA ? ? ? F9 03 79 40 F9 60 00 1F D6 ? ? ? ? ? ? ? 91 08 00 00 F9", 0},
    {GameSignature::AppPlatformCtor,
     "? ? ? A9 FC 6F 01 A9 FA 67 02 A9 F8 5F 03 A9 F6 57 04 A9 F4 4F 05 A9 "
    "FD 03 00 91 FF C3 06 D1 48 D0 3B D5 F3 03 00 AA F4 03 02 2A E8 07 00 F9", 0},
    {GameSignature::GeneralSettingsScreenControllerCtor,
     "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 "
    "? ? ? D1 48 D0 3B D5 F9 03 05 2A F7 03 04 AA ? ? ? F9 F5 03 03 2A "
    "F8 03 01 AA ? ? ? F9 F6 03 02 2A", 0},
    {GameSignature::SettingsScreenControllerHandleMenuExit,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 ? ? ? F9 ? ? ? F8 "
    "? ? ? F9 ? ? ? F9 ? ? ? 97 ? ? ? 39 ? ? ? 34 ? ? ? F9 E0 03 13 AA "
    "? ? ? F9 00 01 3F D6", 0},
    {GameSignature::ClientInstanceIsPreGame,
     "? ? ? A9 FD 03 00 91 ? ? ? F9 ? ? ? F9 00 01 3F D6 1F 00 00 F1 "
    "E0 17 9F 1A ? ? ? A8 C0 03 5F D6 ? ? ? A9 ? ? ? F9 FD 03 00 91 "
    "? ? ? F9 F3 03 00 AA ? ? ? F9 00 01 3F D6", 0},
    {GameSignature::ResourcePackManagerComposeFullStack,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 00 AA "
    "? ? ? F9 ? ? ? F8 ? ? ? F9 ? ? ? B4 ? ? ? 52 ? ? ? F9 ? ? ? F9 "
    "? ? ? F9 00 01 3F D6", 0},
    {GameSignature::MinecraftGameFinalizeReload,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 "
    "? ? ? 91 59 D0 3B D5 F4 03 00 AA ? ? ? F9 ? ? ? F8 ? ? ? F9 ? ? ? F9 "
    "? ? ? F9 ? ? ? D1", 0},
    {GameSignature::MinecraftGameIsInEduMultiplayer,
     "? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? "
    "? ? ? F8 08 00 40 F9 09 7D 43 F9 E8 83 00 91 20 01 3F D6 E8 13 40 F9 "
    "? ? ? B4 08 01 40 39 ? ? ? 34 68 02 40 F9 09 7D 43 F9", 0},
    {GameSignature::BlockGraphicsInitBlocks,
     "? ? ? D1 EA 5B 00 FD E9 23 0C 6D FD 7B 0D A9 FC 6F 0E A9 FA 67 0F A9 "
    "F8 5F 10 A9 F6 57 11 A9 F4 4F 12 A9 FD 43 03 91 57 D0 3B D5 F4 03 01 AA", 0},
    {GameSignature::BlockGraphicsGetForBlock,
     "? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? "
    "? ? ? D6 E0 03 13 AA ? ? ? ? ? ? ? 36 E0 03 13 AA ? ? ? ? ? ? ? ? "
    "09 ? ? F9 ? ? ? B4 20 01 67 9E 08 00 40 B9", 0},
    {GameSignature::LevelBuilderRecreateBuilders,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 "
    "? ? ? 91 57 D0 3B D5 F3 03 00 AA F4 03 01 AA ? ? ? F9 ? ? ? F8 "
    "? ? ? F9 E0 03 15 AA ? ? ? 97", 0},
    {GameSignature::LevelRendererPlayerFrameUpdate,
     "? ? ? 6D E9 23 01 6D FD 7B 02 A9 FC 6F 03 A9 FA 67 04 A9 F8 5F 05 A9 "
    "F6 57 06 A9 F4 4F 07 A9 FD 83 00 91 FF 83 10 D1 5C D0 3B D5 ? ? ? ?", 0},
    {GameSignature::ClientInstanceGetTopScreenName,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 08 AA "
    "? ? ? 91 ? ? ? F9 F4 03 00 AA ? ? ? F8 ? ? ? F9 ? ? ? F9 20 01 3F D6 "
    "? ? ? F9 ? ? ? F9", 0},
    {GameSignature::AppPlatformFireAppSuspended,
     "? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? "
    "? ? ? 91 88 16 40 F9 41 03 80 52 42 05 80 52 A8 83 1F F8 ? ? ? ? "
    "E0 33 00 91 ? ? ? ? 68 12 40 F9 09 01 46 39 ? ? ? 34", 0},
    {GameSignature::AppPlatformFireAppResumed,
     "? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? "
    "? ? ? 91 88 16 40 F9 41 03 80 52 A2 05 80 52 A8 83 1F F8 ? ? ? ? "
    "E0 33 00 91 ? ? ? ? 68 12 40 F9 09 01 46 39 ? ? ? 37", 0},
    {GameSignature::LevelRendererCameraPreDimensionChanged,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 57 D0 3B D5 "
    "F3 03 00 AA F4 03 01 AA ? ? ? F9 ? ? ? F8 ? ? ? F9 ? ? ? F9 ? ? ? F9 "
    "? ? ? F9 00 01 3F D6", 0},
    {GameSignature::ComposeFullStackPatch,
     "? ? ? 36 ? ? ? 91 ? ? ? 52 E0 03 14 AA ? ? ? F9 ? ? ? 39 ? ? ? 95 "
    "? ? ? F9 ? ? ? A9 E0 03 13 AA ? ? ? 94 E0 03 13 AA ? ? ? 94 "
    "E0 03 14 AA ? ? ? 95 ? ? ? F9", 0},
    {GameSignature::HandleMenuExitPatch,
     "? ? ? 34 ? ? ? F9 ? ? ? 94 ? ? ? F9 ? ? ? F8 1F 01 09 EB ? ? ? 54 "
    "E0 03 1F 2A ? ? ? A9 ? ? ? A9 ? ? ? 91 C0 03 5F D6 ? ? ? 39 "
    "F3 03 00 AA ? ? ? 36 ? ? ? F9", 0},
    {GameSignature::ClientInstanceGetLocalPlayerPackSwitcher,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 E8 03 00 AA ? ? ? 91 "
    "? ? ? F9 ? ? ? 91 ? ? ? F8 ? ? ? 95 ? ? ? 91 ? ? ? 95 ? ? ? 36 "
    "? ? ? 91 ? ? ? 52 ? ? ? 94", 0},
    {GameSignature::OreUiRegisterConfigs,
     "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D1 "
     "? ? ? B9 ? ? ? D5 F7 03 04 AA ? ? ? F9 F6 03 02 2A", 0},
    {GameSignature::PauseScreenControllerDtor,
     "? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? ? ? ? ? 91 F3 03 00 AA ? ? ? 91 ? ? ? F9 ? ? ? F9 ? ? ? 91 ? ? ? ? ? ? ? "
     "F9 ? ? ? ? ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? F9 ? ? ? ? ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? F9 ? ? ? ? ? ? ? ? ? ? ? "
     "39", 0},
    {GameSignature::PauseScreenControllerOnOpen,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 57 D0 3B D5 F3 03 00 AA ? ? ? 52 ? ? ? F9 ? ? ? F8 ? ? ? "
     "F9", 0},
    {GameSignature::HudScreenControllerDtor,
     "? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? ? ? ? ? 91 F3 03 00 AA ? ? ? F9 ? ? ? 91 ? ? ? F9", 0},
    {GameSignature::HudScreenControllerOnOpen,
     "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 59 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? "
     "F8 ? ? ? ? ? ? ? F9 ? ? ? ? ? ? ? ? ? ? ? F9 ? ? ? ? ? ? ? ? ? ? ? F9", 0},
    {GameSignature::ClientInstanceIsShowingMenu,
     "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 ? ? ? 52 F3 03 00 AA ? ? ? F9 ? ? ? 72 ? ? ? F8 ? ? ? "
     "F9 ? ? ? 38 ? ? ? F9 E8 03 00 91", 0},
};

struct Pattern {
    std::vector<std::uint8_t> value;
    std::vector<std::uint8_t> mask;
    int adjustment = 0;
};

Pattern compile(const SignatureSpec& spec) {
    Pattern result;
    result.adjustment = spec.adjustment;
    const char* cursor = spec.pattern;
    while (*cursor != '\0') {
        while (std::isspace(static_cast<unsigned char>(*cursor))) ++cursor;
        if (*cursor == '\0') break;
        if (*cursor == '?') {
            result.value.push_back(0);
            result.mask.push_back(0);
            ++cursor;
            if (*cursor == '?') ++cursor;
            continue;
        }
        if (!std::isxdigit(static_cast<unsigned char>(cursor[0])) ||
            !std::isxdigit(static_cast<unsigned char>(cursor[1]))) {
            result.value.clear();
            result.mask.clear();
            return result;
        }
        char hex[3] = {cursor[0], cursor[1], '\0'};
        result.value.push_back(static_cast<std::uint8_t>(std::strtoul(hex, nullptr, 16)));
        result.mask.push_back(0xff);
        cursor += 2;
    }
    if (result.value.empty() || result.value.size() % kInstructionSize != 0) {
        result.value.clear();
        result.mask.clear();
    }
    return result;
}

std::size_t indexOf(GameSignature id) {
    for (std::size_t i = 0; i < std::size(kSpecs); ++i) {
        if (kSpecs[i].id == id) return i;
    }
    return std::size(kSpecs);
}

bool isGameLibrary(const char* path) {
    if (path == nullptr) return false;
    std::string_view name(path);
    const std::size_t slash = name.find_last_of('/');
    if (slash != std::string_view::npos) name.remove_prefix(slash + 1);
    return name == "libminecraftpe.so";
}

bool matches(const std::uint8_t* bytes, const Pattern& pattern) {
    for (std::size_t i = 0; i < pattern.value.size(); ++i) {
        if ((bytes[i] & pattern.mask[i]) != pattern.value[i]) return false;
    }
    return true;
}

constexpr std::size_t kBucketCount = 1u << 16;

struct CompiledSignature {
    Pattern pattern;
    std::size_t anchorOffset = 0;
    std::uint32_t anchor = 0;
    bool hasAnchor = false;
};

std::uint16_t bucketFor(std::uint32_t word) {
    return static_cast<std::uint16_t>(word ^ (word >> 16));
}

CompiledSignature compileSignature(const SignatureSpec& spec) {
    CompiledSignature result;
    result.pattern = compile(spec);
    if (result.pattern.value.empty()) return result;

    for (std::size_t offset = 0; offset + kInstructionSize <= result.pattern.value.size();
         offset += kInstructionSize) {
        bool fixed = true;
        for (std::size_t i = 0; i < kInstructionSize; ++i) {
            if (result.pattern.mask[offset + i] != 0xFF) {
                fixed = false;
                break;
            }
        }
        if (!fixed) continue;
        std::memcpy(&result.anchor, result.pattern.value.data() + offset,
                sizeof(result.anchor));
        result.anchorOffset = offset;
        result.hasAnchor = true;
        break;
    }
    return result;
}

struct ScanState {
    std::array<CompiledSignature, std::size(kSpecs)> signatures{};
    std::array<std::uintptr_t, std::size(kSpecs)> addresses{};
    std::array<bool, std::size(kSpecs)> duplicates{};
    std::vector<std::vector<std::size_t>> buckets;
    std::vector<std::size_t> unanchored;
    bool moduleFound = false;

    ScanState() : buckets(kBucketCount) {
        for (std::size_t i = 0; i < std::size(kSpecs); ++i) {
            signatures[i] = compileSignature(kSpecs[i]);
            if (signatures[i].pattern.value.empty()) continue;
            if (signatures[i].hasAnchor) {
                buckets[bucketFor(signatures[i].anchor)].push_back(i);
            } else {
                unanchored.push_back(i);
            }
        }
    }
};

void recordMatch(ScanState& scan, std::size_t index, std::uintptr_t address) {
    if (scan.duplicates[index]) return;
    if (scan.addresses[index] != 0 && scan.addresses[index] != address) {
        scan.duplicates[index] = true;
        scan.addresses[index] = 0;
        return;
    }
    scan.addresses[index] = address;
}

void testPattern(ScanState& scan, const std::uint8_t* bytes, std::size_t size,
        std::uintptr_t start, std::size_t offset, std::size_t index, bool anchored,
        std::uint32_t word) {
    auto& entry = scan.signatures[index];
    if (entry.pattern.value.empty() || scan.duplicates[index]) return;

    std::size_t first = offset;
    if (anchored) {
        if (!entry.hasAnchor || word != entry.anchor || offset < entry.anchorOffset) return;
        first = offset - entry.anchorOffset;
    } else if (entry.hasAnchor) {
        return;
    }
    if (first > size || entry.pattern.value.size() > size - first) return;
    if (!matches(bytes + first, entry.pattern)) return;

    const std::intptr_t adjusted = static_cast<std::intptr_t>(first) + entry.pattern.adjustment;
    if (adjusted < 0 || static_cast<std::size_t>(adjusted) + kInstructionSize > size) return;
    const std::uintptr_t address = start + static_cast<std::size_t>(adjusted);
    if (address % kInstructionSize != 0) return;
    recordMatch(scan, index, address);
}

void scanSegment(std::uintptr_t start, std::size_t size, ScanState& scan) {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(start);
    const std::size_t alignment = (kInstructionSize - start % kInstructionSize) % kInstructionSize;
    for (std::size_t offset = alignment; offset + kInstructionSize <= size;
         offset += kInstructionSize) {
        std::uint32_t word = 0;
        std::memcpy(&word, bytes + offset, sizeof(word));
        const auto bucket = bucketFor(word);
        for (const std::size_t index : scan.buckets[bucket]) {
            testPattern(scan, bytes, size, start, offset, index, true, word);
        }
        // Current profiles all have a fixed instruction anchor. Keep a fallback
        // for a future profile without one rather than silently losing it.
        for (const std::size_t index : scan.unanchored) {
            testPattern(scan, bytes, size, start, offset, index, false, word);
        }
    }
}

int visitModule(dl_phdr_info* info, std::size_t, void* data) {
    if (!isGameLibrary(info->dlpi_name)) return 0;
    auto& scan = *static_cast<ScanState*>(data);
    scan.moduleFound = true;
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const auto& header = info->dlpi_phdr[i];
        if (header.p_type != PT_LOAD ||
            (header.p_flags & (PF_X | PF_R)) != (PF_X | PF_R) || header.p_filesz == 0) continue;
        scanSegment(info->dlpi_addr + header.p_vaddr, header.p_filesz, scan);
    }
    return 1;
}

bool scanAllSignatures(std::array<std::uintptr_t, std::size(kSpecs)>& resolved) {
    const auto started = std::chrono::steady_clock::now();
    ScanState scan;
    dl_iterate_phdr(visitModule, &scan);
    if (!scan.moduleFound) return false;
    resolved = scan.addresses;
    std::size_t count = 0;
    for (const auto address : resolved) if (address != 0) ++count;
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started).count();
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
            "Resolved ARM64 signature table: %zu/%zu signatures in %lld ms",
            count, std::size(kSpecs), static_cast<long long>(elapsed));
    return true;
}

int protectionsAt(std::uintptr_t address) {
    std::ifstream maps("/proc/self/maps");
    std::string line;
    while (std::getline(maps, line)) {
        unsigned long long start = 0;
        unsigned long long end = 0;
        char permissions[5] = {};
        if (std::sscanf(line.c_str(), "%llx-%llx %4s", &start, &end, permissions) != 3) continue;
        if (address < start || address >= end) continue;
        int protection = 0;
        if (permissions[0] == 'r') protection |= PROT_READ;
        if (permissions[1] == 'w') protection |= PROT_WRITE;
        if (permissions[2] == 'x') protection |= PROT_EXEC;
        return protection;
    }
    return PROT_READ | PROT_EXEC;
}

} // namespace

std::uintptr_t resolveGameSignature(GameSignature signature) {
    static std::mutex lock;
    std::lock_guard<std::mutex> guard(lock);
    static std::array<std::uintptr_t, std::size(kSpecs)> resolved{};
    static bool scanComplete = false;
    const std::size_t index = indexOf(signature);
    if (index >= resolved.size()) return 0;

    // Resolve the table in one pass over the first game library. The old
    // per-signature path rescanned every executable segment for each request,
    // which made Armor HUD initialization take several seconds on a large
    // libminecraftpe.so. A failed scan is retried only when no library was
    // visible yet; an unknown build is not rescanned on every call.
    if (!scanComplete) scanComplete = scanAllSignatures(resolved);
    const std::uintptr_t address = resolved[index];
    if (address == 0) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "No unique ARM64 match for signature %zu; game library or build may differ", index);
        return 0;
    }
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
            "Resolved signature %zu at %p", index, reinterpret_cast<void*>(address));
    return address;
}

bool readGameBytes(std::uintptr_t address, void* destination, std::size_t size) {
    if (address == 0 || destination == nullptr || size == 0) return false;
    std::memcpy(destination, reinterpret_cast<const void*>(address), size);
    return true;
}

bool writeGameBytes(std::uintptr_t address, const void* source, std::size_t size) {
    if (address == 0 || source == nullptr || size == 0 || size - 1 > UINTPTR_MAX - address) return false;
    const long pageSizeValue = sysconf(_SC_PAGESIZE);
    const std::size_t pageSize = pageSizeValue > 0 ? static_cast<std::size_t>(pageSizeValue) : 4096;
    const std::uintptr_t firstPage = address & ~(static_cast<std::uintptr_t>(pageSize) - 1);
    const std::uintptr_t lastPage = (address + size - 1) & ~(static_cast<std::uintptr_t>(pageSize) - 1);
    const std::size_t length = static_cast<std::size_t>(lastPage - firstPage) + pageSize;
    const int originalProtection = protectionsAt(address);

    // Keep a byte-level backup as well as the caller's patch state. If the
    // final mprotect fails, the replacement may already be executing; putting
    // the old bytes back while the page is writable keeps both states in sync.
    std::vector<std::uint8_t> original(size);
    std::memcpy(original.data(), reinterpret_cast<const void*>(address), size);
    if (mprotect(reinterpret_cast<void*>(firstPage), length, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(address), source, size);
    __builtin___clear_cache(reinterpret_cast<char*>(address), reinterpret_cast<char*>(address) + size);
    if (mprotect(reinterpret_cast<void*>(firstPage), length, originalProtection) == 0) return true;

    std::memcpy(reinterpret_cast<void*>(address), original.data(), size);
    __builtin___clear_cache(reinterpret_cast<char*>(address), reinterpret_cast<char*>(address) + size);
    if (mprotect(reinterpret_cast<void*>(firstPage), length, originalProtection) != 0) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Could not restore memory protection after a failed game-byte write");
    }
    return false;
}

} // namespace xelo
