#include <jni.h>
#include <android/log.h>
#include <elf.h>
#include <link.h>
#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <bedrocktools/sdk/render/HashedString.hpp>
#include <bedrocktools/sdk/input/EntityStorage.hpp>
#include <bedrocktools/sdk/offsets/Entity.hpp>
#include <bedrocktools/sdk/offsets/Inventory.hpp>
#include <bedrocktools/sdk/offsets/Render.hpp>
#include <bedrocktools/sdk/offsets/UI.hpp>
#include <bedrocktools/sdk/offsets/World.hpp>

#include "common/game_signatures.h"
#include "../input/native_client.h"
#include "pl/Gloss.h"

namespace {

using xelo::GameSignature;
using bedrocktools::sdk::HashedString;

constexpr char kLogTag[] = "XeloArmorHud";
constexpr std::size_t SlotCount = 6;
constexpr int kAllSlots = (1 << SlotCount) - 1;
constexpr std::size_t MaxContainerSlots = 64;
constexpr int MinSizeDp = 4;
constexpr int MaxSizeDp = 100;
constexpr float ItemSizeScale = 0.55f;
constexpr float VanillaItemSize = 16.0f;
constexpr float HotbarCellWidth = 20.0f;
constexpr float HotbarCellHeight = 22.0f;
constexpr float HotbarItemInsetX = 2.0f;
constexpr float HotbarItemInsetY = 3.0f;
constexpr const char* HotbarTexturePath = "textures/ui/hotbar_1";

// This is the exact ARM64 game profile used by the Drive reference. A
// different engine build is rejected before any hook is installed.
constexpr unsigned char kGameBuildId[] = {
    0xfe, 0x42, 0xaf, 0x05, 0x77, 0x97, 0x17, 0x40, 0xc9, 0x2f,
    0xf1, 0x8c, 0xd3, 0x29, 0x78, 0xef, 0x42, 0x87, 0xd8, 0x24
};
std::uintptr_t gameBase = 0;

int findCompatibleGame(dl_phdr_info* info, std::size_t, void*) {
    if (info->dlpi_name == nullptr) return 0;
    std::string_view name(info->dlpi_name);
    const std::size_t slash = name.find_last_of('/');
    if (slash != std::string_view::npos) name.remove_prefix(slash + 1);
    if (name != "libminecraftpe.so") return 0;

    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const auto& header = info->dlpi_phdr[i];
        if (header.p_type != PT_NOTE) continue;
        auto* cursor = reinterpret_cast<const unsigned char*>(
                info->dlpi_addr + header.p_vaddr);
        const auto* end = cursor + header.p_filesz;
        while (end - cursor >= static_cast<std::ptrdiff_t>(sizeof(Elf64_Nhdr))) {
            const auto* note = reinterpret_cast<const Elf64_Nhdr*>(cursor);
            cursor += sizeof(Elf64_Nhdr);
            const std::size_t namesSize = (note->n_namesz + 3u) & ~std::size_t(3u);
            const std::size_t descSize = (note->n_descsz + 3u) & ~std::size_t(3u);
            if (namesSize + descSize > static_cast<std::size_t>(end - cursor)) break;
            if (note->n_type == NT_GNU_BUILD_ID && note->n_namesz == 4
                    && std::memcmp(cursor, "GNU", 4) == 0
                    && note->n_descsz == sizeof(kGameBuildId)
                    && std::memcmp(cursor + namesSize, kGameBuildId, sizeof(kGameBuildId)) == 0) {
                gameBase = info->dlpi_addr;
                return 1;
            }
            cursor += namesSize + descSize;
        }
    }
    return 0;
}

bool compatibleGame() {
    gameBase = 0;
    dl_iterate_phdr(findCompatibleGame, nullptr);
    return gameBase != 0;
}

bool isGameAddress(std::uintptr_t address) {
    if (address == 0 || gameBase == 0) return false;
    Dl_info info{};
    if (dladdr(reinterpret_cast<void*>(address), &info) == 0 || info.dli_fname == nullptr
            || reinterpret_cast<std::uintptr_t>(info.dli_fbase) != gameBase) return false;
    std::string_view name(info.dli_fname);
    const std::size_t slash = name.find_last_of('/');
    if (slash != std::string_view::npos) name.remove_prefix(slash + 1);
    return name == "libminecraftpe.so";
}

std::uintptr_t resolveArmorHudSignature(GameSignature signature) {
    const std::uintptr_t address = xelo::resolveGameSignature(signature);
    return isGameAddress(address) ? address : 0;
}

// These layouts are copied from HUDium's ArmorHUD/UiRenderPass interface.
struct RectangleArea {
    float x0;
    float x1;
    float y0;
    float y1;
};

struct UiVec2 {
    float x;
    float y;
};

struct Color {
    float r;
    float g;
    float b;
    float a;
};

struct ClientTexture {
    std::byte storage[24]{};
};

struct BedrockTextureData {
    ClientTexture clientTexture;
};

enum class ResourceFileSystem : int {
    UserPackage = 0
};

class ResourceLocation {
public:
    ResourceFileSystem fileSystem;
    std::string path;
    std::uint64_t pathHash;
    std::uint64_t fullHash;

    explicit ResourceLocation(std::string_view value)
        : fileSystem(ResourceFileSystem::UserPackage),
          path(value),
          pathHash(computeHash(path)),
          fullHash(pathHash ^ static_cast<std::uint64_t>(fileSystem)) {}

private:
    static std::uint64_t computeHash(std::string_view value) {
        constexpr std::uint64_t offset = 1469598103934665603ULL;
        constexpr std::uint64_t prime = 1099511628211ULL;
        std::uint64_t hash = offset;
        for (unsigned char ch : value) hash = static_cast<std::uint64_t>(ch) ^ (prime * hash);
        return hash;
    }
};

class TexturePtr {
public:
    std::shared_ptr<const BedrockTextureData> clientTexture;
    std::shared_ptr<ResourceLocation> resourceLocation;

    const ClientTexture& getClientTexture() const {
        static const ClientTexture empty{};
        return clientTexture ? clientTexture->clientTexture : empty;
    }
};

struct ActorEquipmentComponent {
    void* hand;
    void* armorContainer;
};
static_assert(sizeof(ActorEquipmentComponent) == 0x10);

// These layouts match MinecraftUIRenderContext::drawText. In particular,
// TextMeasureData has no alignment member; alignment is passed separately in w5.
struct TextMeasureData {
    float fontSize;
    float linePadding;
    bool renderShadow;
    bool showColorSymbol;
    bool hideHyphen;
};
static_assert(sizeof(TextMeasureData) == 12);
static_assert(offsetof(TextMeasureData, hideHyphen) == 10);

struct CaretMeasureData {
    int position;
    bool shouldRender;
};
static_assert(sizeof(CaretMeasureData) == 8);

enum class TextAlignment : std::int32_t { Left = 0, Right = 1, Center = 2 };

// Keep the exact opaque ABI used by HUDium's UiRenderPass.cpp. The game
// build resolves this function directly; do not substitute a C++ declaration
// with a different parameter type here.
using DrawTextFn = void (*)(void*, void*, const void*, std::string&&, const void*,
        float, std::uint8_t, const void*, const void*);
using FinishFn = void (*)(void*);
using FillRectangleFn = void (*)(void*, const RectangleArea&, const Color&, float);
using ClippingRectangleFn = RectangleArea (*)(void*);
using GuiScaleFn = float (*)(void*);
using PointerFunctionFn = void* (*)(void*);
using RenderContextCtorFn = void (*)(void*, void*, void*, void*);
using RenderContextDtorFn = void (*)(void*);
using RenderItemFn = void (*)(void*, void*, void*, unsigned int, bool, unsigned int,
        float, float, float, float, float);
using DamageFn = short (*)(void*);
struct NbtTreeKey {
    const char* data;
    std::size_t len;
};
using NbtTreeFindFn = void* (*)(void*, const NbtTreeKey*);
using FlushImagesFn = void (*)(void*, const Color&, float, const HashedString&);
using FlushTextFn = void (*)(void*, float, std::optional<float>);
using GetTextureFn = TexturePtr (*)(void*, const ResourceLocation&, bool);
using DrawImageFn = void (*)(void*, const ClientTexture&, const UiVec2&, const UiVec2&,
        const UiVec2&, const UiVec2&, bool);
using RawNameFn = std::string (*)(void*);

struct GameApi {
    PointerFunctionFn localPlayer = nullptr;
    PointerFunctionFn minecraftGame = nullptr;
    PointerFunctionFn carriedItem = nullptr;
    PointerFunctionFn offhandItem = nullptr;
    ClippingRectangleFn clippingRectangle = nullptr;
    GuiScaleFn guiScale = nullptr;
    FillRectangleFn fillRectangle = nullptr;
    RenderContextCtorFn renderContextCtor = nullptr;
    RenderContextDtorFn renderContextDtor = nullptr;
    RenderItemFn renderItem = nullptr;
    NbtTreeFindFn nbtTreeFind = nullptr;
    DamageFn maxDamage = nullptr;
    FlushImagesFn flushImages = nullptr;
    FlushTextFn flushText = nullptr;
    GetTextureFn getTexture = nullptr;
    DrawImageFn drawImage = nullptr;
    RawNameFn rawName = nullptr;
};

GameApi api;
DrawTextFn originalDrawText = nullptr;
FinishFn originalFinish = nullptr;
GHook drawTextHook = nullptr;
GHook finishHook = nullptr;
std::atomic_bool ready{false};
std::atomic_bool enabled{false};
std::atomic_bool menuSuspended{false};
std::mutex initializationMutex;

struct HudConfig {
    int visibleSlots = kAllSlots;
    bool durability = true;
    bool numbers = true;
    bool horizontal = true;
    int sizeDp = 40;
    float layoutScale = 1.0f;
    int opacity = 100;
    int textColor = static_cast<int>(0xFFFFFFFFu);
    float x = 24.0f;
    float y = 80.0f;
};
HudConfig config;
std::mutex configMutex;

thread_local void* capturedFont = nullptr;
thread_local void* capturedFontContext = nullptr;
thread_local bool renderingArmorHud = false;

template <class T>
T readValue(const void* object, std::size_t offset) {
    return *reinterpret_cast<const T*>(static_cast<const std::uint8_t*>(object) + offset);
}

bool installHook(std::uintptr_t address, void* detour, GHook& handle, void** original) {
    if (address == 0 || detour == nullptr || original == nullptr || handle != nullptr) return false;
    GlossInit(false);
    GHook hook = GlossHook(reinterpret_cast<void*>(address), detour, original);
    if (hook == nullptr || *original == nullptr) {
        if (hook != nullptr) GlossHookDelete(hook);
        *original = nullptr;
        return false;
    }
    handle = hook;
    return true;
}

void removeHook(GHook& handle) {
    if (handle != nullptr) GlossHookDelete(handle);
    handle = nullptr;
}

// HUDium's UiRenderPass.cpp captures the font before Finish and invokes its
// callbacks with drawing set, preventing recursive UI render passes.
void drawTextDetour(void* context, void* font, const void* rectangle,
                    std::string&& text, const void* color, float alpha,
                    std::uint8_t alignment, const void* measure, const void* caret) {
    if (!renderingArmorHud && context != nullptr) {
        capturedFontContext = context;
        capturedFont = font;
    }
    if (originalDrawText != nullptr) {
        originalDrawText(context, font, rectangle, std::move(text), color, alpha,
                alignment, measure, caret);
    }
}

bool validRectangle(const RectangleArea& area) {
    return std::isfinite(area.x0) && std::isfinite(area.x1)
            && std::isfinite(area.y0) && std::isfinite(area.y1)
            && area.x1 > area.x0 && area.y1 > area.y0;
}

RectangleArea getFullClippingRectangle(void* context) {
    if (context == nullptr || api.clippingRectangle == nullptr) return {};
    return api.clippingRectangle(context);
}

TexturePtr getTexture(void* context, const ResourceLocation& location) {
    if (context == nullptr || api.getTexture == nullptr) return {};
    return api.getTexture(context, location, false);
}

void drawImage(void* context, const ClientTexture& texture, const UiVec2& position,
               const UiVec2& size) {
    if (context == nullptr || api.drawImage == nullptr) return;
    static constexpr UiVec2 uv{0.0f, 0.0f};
    static constexpr UiVec2 uvSize{1.0f, 1.0f};
    api.drawImage(context, texture, position, size, uv, uvSize, false);
}

void flushImages(void* context) {
    if (context == nullptr || api.flushImages == nullptr) return;
    static const HashedString material("ui_flush");
    static constexpr Color color{1.0f, 1.0f, 1.0f, 1.0f};
    api.flushImages(context, color, 1.0f, material);
}

void fillRectangle(void* context, const RectangleArea& rectangle, const Color& color, float alpha) {
    if (context == nullptr || api.fillRectangle == nullptr || !validRectangle(rectangle)
            || !std::isfinite(alpha) || alpha <= 0.0f) return;
    api.fillRectangle(context, rectangle, color, std::clamp(alpha, 0.0f, 1.0f));
}

void setHudOpacity(void* context, float opacity) {
    if (context == nullptr || !std::isfinite(opacity)) return;
    void* screenContext = readValue<void*>(context,
            bedrocktools::sdk::offsets::ShulkerPreview::MinecraftUIRenderContextScreenContext);
    if (screenContext == nullptr) return;
    auto* constantBuffers = readValue<std::byte*>(screenContext,
            bedrocktools::sdk::offsets::ScreenContext::mActorShaderConstants);
    if (constantBuffers == nullptr) return;
    auto* shaderConstantBuffer = readValue<std::byte*>(constantBuffers,
            bedrocktools::sdk::offsets::ActorShaderConstants::mHudOpacity);
    if (shaderConstantBuffer == nullptr) return;
    auto* opacityPtr = readValue<float*>(shaderConstantBuffer,
            bedrocktools::sdk::offsets::ShaderConstant::mData);
    if (opacityPtr == nullptr) return;
    if (*opacityPtr != opacity) {
        *opacityPtr = opacity;
        *reinterpret_cast<std::uint8_t*>(shaderConstantBuffer
                + bedrocktools::sdk::offsets::ShaderConstant::mDirty) = 1;
    }
}

void* getStackItem(void* stack) {
    if (stack == nullptr) return nullptr;
    void* counter = readValue<void*>(stack,
            bedrocktools::sdk::offsets::ShulkerPreview::ItemStackBaseItem);
    if (counter == nullptr) return nullptr;
    return readValue<void*>(counter,
            bedrocktools::sdk::offsets::ShulkerPreview::SharedCounterPointer);
}

bool needsTextureOpacityPass(void* stack) {
    if (stack == nullptr || api.rawName == nullptr) return false;
    const std::string name = api.rawName(stack);
    return name == "leather_helmet" || name == "leather_chestplate"
            || name == "leather_leggings" || name == "leather_boots"
            || name == "firework_star" || name == "leather_horse_armor";
}

void destroyBaseActorRenderContext(void* context) {
    if (context != nullptr && api.renderContextDtor != nullptr) api.renderContextDtor(context);
}

void* containerStack(void* container, std::size_t slot) {
    if (container == nullptr) return nullptr;
    const auto begin = readValue<std::uintptr_t>(container,
            bedrocktools::sdk::offsets::Inventory::FillingContainerItems);
    const auto end = readValue<std::uintptr_t>(container,
            bedrocktools::sdk::offsets::Inventory::FillingContainerItems + sizeof(void*));
    if (begin == 0 || end < begin || begin % alignof(void*) != 0) return nullptr;
    const auto span = end - begin;
    constexpr auto itemStackSize = bedrocktools::sdk::offsets::Inventory::ItemStackSize;
    if (span % itemStackSize != 0) return nullptr;
    const auto count = span / itemStackSize;
    if (slot >= count || count > MaxContainerSlots) return nullptr;
    return reinterpret_cast<void*>(begin + slot * itemStackSize);
}

int getStackDamage(void* stack) {
    if (stack == nullptr || api.nbtTreeFind == nullptr) return 0;
    void* compound = readValue<void*>(stack,
            bedrocktools::sdk::offsets::ShulkerPreview::ItemStackBaseUserData);
    if (compound == nullptr) return 0;

    const NbtTreeKey key{"Damage", 6};
    auto* compoundBytes = static_cast<std::byte*>(compound);
    void* treeRoot = compoundBytes + bedrocktools::sdk::offsets::ShulkerPreview::CompoundTagTreeRoot;
    void* treeEnd = compoundBytes + bedrocktools::sdk::offsets::ShulkerPreview::CompoundTagTreeEnd;
    void* node = api.nbtTreeFind(treeRoot, &key);
    if (node == nullptr || node == treeEnd) return 0;

    const auto type = readValue<std::uint32_t>(node,
            bedrocktools::sdk::offsets::ShulkerPreview::NbtNodeType);
    if (type != 3) return 0; // TAG_Int
    const auto damage = readValue<std::int32_t>(node,
            bedrocktools::sdk::offsets::ShulkerPreview::NbtNodeNumericValue);
    return std::max(0, static_cast<int>(damage));
}

std::array<void*, SlotCount> getHudStacks(void* player) {
    std::array<void*, SlotCount> stacks{};
    if (player == nullptr) return stacks;
    if (api.carriedItem != nullptr) stacks[5] = api.carriedItem(player);
    auto* context = static_cast<std::byte*>(player)
            + bedrocktools::sdk::offsets::Actor::mEntityContext;
    const auto* equipment = bedrocktools::sdk::EntityStorageView(context)
            .component<ActorEquipmentComponent>(
                    bedrocktools::sdk::offsets::ActorEquipment::ComponentId);
    if (equipment == nullptr) return stacks;
    for (std::size_t slot = 0; slot < 4; ++slot) {
        stacks[slot] = containerStack(equipment->armorContainer, slot);
    }
    if (api.offhandItem != nullptr && equipment->hand != nullptr) {
        stacks[4] = api.offhandItem(player);
    }
    return stacks;
}

Color colorFromArgb(int argb, float opacity) {
    const auto value = static_cast<std::uint32_t>(argb);
    return {
        static_cast<float>((value >> 16) & 0xFF) / 255.0f,
        static_cast<float>((value >> 8) & 0xFF) / 255.0f,
        static_cast<float>(value & 0xFF) / 255.0f,
        std::clamp(opacity, 0.0f, 1.0f),
    };
}

struct SlotConfig {
    bool enabled = false;
    bool durability = true;
    float x = 0.0f;
    float y = 0.0f;
    float size = 0.0f;
};

// Keep Xelo's existing horizontal/vertical editor layout, but feed the Drive
// renderer's per-slot configuration. The clipping rectangle is the surface
// size because Xelo does not use HUDium's pl::modmenu surface provider.
std::array<SlotConfig, SlotCount> makeSlotConfigs(const HudConfig& current,
        const std::array<void*, SlotCount>& stacks, const RectangleArea& full, float scale) {
    std::array<SlotConfig, SlotCount> result{};
    std::vector<std::size_t> visible;
    for (std::size_t i = 0; i < SlotCount; ++i) {
        if ((current.visibleSlots & (1 << i)) != 0 && getStackItem(stacks[i]) != nullptr) {
            visible.push_back(i);
        }
    }
    if (visible.empty()) return result;

    const float gap = 3.0f * scale;
    const float textHeight = 14.0f * scale;
    // Use the same item-size conversion as ArmorHudPreview. The old direct
    // sizeDp * scale transform made even the minimum setting oversized.
    float cell = std::max(1.0f, std::clamp(current.sizeDp, MinSizeDp, MaxSizeDp)
            * ItemSizeScale * scale);
    const float surfaceWidth = full.x1 - full.x0;
    const float surfaceHeight = full.y1 - full.y0;
    if (current.horizontal) {
        const float available = surfaceWidth;
        cell = std::max(1.0f, std::min(cell,
                (available - gap * (visible.size() - 1)) / visible.size()));
    } else {
        const float available = surfaceHeight;
        cell = std::max(1.0f, std::min(cell,
                (available - textHeight - gap * (visible.size() - 1)) / visible.size()));
    }
    const float width = current.horizontal
            ? visible.size() * cell + (visible.size() - 1) * gap : cell;
    const float height = current.horizontal ? cell + textHeight
            : visible.size() * (cell + textHeight) + (visible.size() - 1) * gap;
    float x = current.x * scale;
    float y = current.y * scale;
    x = std::clamp(x, 0.0f, std::max(0.0f, surfaceWidth - width));
    y = std::clamp(y, 0.0f, std::max(0.0f, surfaceHeight - height));

    for (std::size_t i = 0; i < visible.size(); ++i) {
        auto& slot = result[visible[i]];
        slot.enabled = true;
        slot.durability = current.durability;
        slot.x = x + (current.horizontal ? i * (cell + gap) : 0.0f);
        slot.y = y + (current.horizontal ? 0.0f : i * (cell + textHeight + gap));
        slot.size = cell;
    }
    return result;
}

void renderHud(void* context, void* font) {
    if (context == nullptr || !ready.load(std::memory_order_acquire)
            || !enabled.load(std::memory_order_acquire)
            || menuSuspended.load(std::memory_order_acquire)) return;
    void* client = readValue<void*>(context,
            bedrocktools::sdk::offsets::MinecraftUIRenderContext::mClient);
    if (client == nullptr || api.localPlayer == nullptr) return;
    void* currentClient = nativeClientActiveClient();
    if (currentClient == nullptr || client != currentClient) return;
    void* localPlayer = api.localPlayer(client);
    if (localPlayer == nullptr) return;

    HudConfig current;
    {
        std::lock_guard<std::mutex> lock(configMutex);
        current = config;
    }
    if (current.visibleSlots == 0 || current.opacity <= 0) return;

    const auto stacks = getHudStacks(localPlayer);
    const RectangleArea full = getFullClippingRectangle(context);
    if (!validRectangle(full)) return;
    // The customize preview uses Android density. Feed that same value from
    // Java instead of mixing it with the game's separate GUI-scale setting.
    float scale = current.layoutScale;
    if (!std::isfinite(scale) || scale < 0.25f || scale > 8.0f) {
        scale = api.guiScale != nullptr ? api.guiScale(client) : 1.0f;
    }
    if (!std::isfinite(scale) || scale < 0.25f || scale > 8.0f) scale = 1.0f;
    const auto slots = makeSlotConfigs(current, stacks, full, scale);

    const UiVec2 surface{full.x1 - full.x0, full.y1 - full.y0};
    const float uiWidth = full.x1 - full.x0;
    const float uiHeight = full.y1 - full.y0;
    if (surface.x <= 0.0f || surface.y <= 0.0f) return;

    alignas(16) std::byte baseActorRenderContext[
            bedrocktools::sdk::offsets::ShulkerPreview::BaseActorRenderContextStorageSize]{};
    void* itemRenderer = nullptr;
    bool contextConstructed = false;
    void* screenContext = readValue<void*>(context,
            bedrocktools::sdk::offsets::ShulkerPreview::MinecraftUIRenderContextScreenContext);
    void* game = api.minecraftGame != nullptr ? api.minecraftGame(client) : nullptr;
    if (screenContext != nullptr && game != nullptr && api.renderContextCtor != nullptr) {
        api.renderContextCtor(baseActorRenderContext, screenContext, client, game);
        contextConstructed = true;
        itemRenderer = readValue<void*>(baseActorRenderContext,
                bedrocktools::sdk::offsets::ShulkerPreview::BaseActorRenderContextItemRenderer);
    }

    const float opacity = std::clamp(current.opacity / 100.0f, 0.0f, 1.0f);
    bool renderedAny = false;

    // HUDium's hotbar texture pass.
    TexturePtr hotbarTexture = getTexture(context, ResourceLocation(HotbarTexturePath));
    if (hotbarTexture.clientTexture) {
        bool renderedBackground = false;
        for (std::size_t i = 0; i < SlotCount; ++i) {
            const auto& slot = slots[i];
            if (!slot.enabled || slot.size <= 0.0f || getStackItem(stacks[i]) == nullptr) continue;
            const float x = full.x0 + slot.x * uiWidth / surface.x;
            const float y = full.y0 + slot.y * uiHeight / surface.y;
            const float width = slot.size * uiWidth / surface.x;
            const float height = slot.size * uiHeight / surface.y;
            const float iconSize = std::max(1.0f, std::min(width, height));
            const float backgroundWidth = iconSize * HotbarCellWidth / VanillaItemSize;
            const float backgroundHeight = iconSize * HotbarCellHeight / VanillaItemSize;
            const float backgroundX = x - iconSize * HotbarItemInsetX / VanillaItemSize;
            const float backgroundY = y - iconSize * HotbarItemInsetY / VanillaItemSize;
            if (!std::isfinite(backgroundX) || !std::isfinite(backgroundY)
                    || !std::isfinite(backgroundWidth) || !std::isfinite(backgroundHeight)) continue;
            drawImage(context, hotbarTexture.getClientTexture(),
                    {backgroundX, backgroundY}, {backgroundWidth, backgroundHeight});
            renderedBackground = true;
        }
        if (renderedBackground) flushImages(context);
    }

    setHudOpacity(context, opacity);
    if (itemRenderer != nullptr && api.rawName != nullptr) {
        bool renderedTexturePass = false;
        // This is the reference's special texture-opacity pass for leather and
        // firework items. Restore Xelo's configured opacity afterwards.
        setHudOpacity(context, 90.0f);
        for (std::size_t i = 0; i < SlotCount; ++i) {
            const auto& slot = slots[i];
            void* stack = stacks[i];
            void* item = getStackItem(stack);
            if (!slot.enabled || item == nullptr || slot.size <= 0.0f
                    || !needsTextureOpacityPass(stack)) continue;
            const float x = full.x0 + slot.x * uiWidth / surface.x;
            const float y = full.y0 + slot.y * uiHeight / surface.y;
            const float width = slot.size * uiWidth / surface.x;
            const float height = slot.size * uiHeight / surface.y;
            const float iconSize = std::max(1.0f, std::min(width, height));
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(iconSize)) continue;
            api.renderItem(itemRenderer, baseActorRenderContext, stack, 0, false, 0,
                    x, y, 1.0f, 20.0f, iconSize / VanillaItemSize);
            renderedTexturePass = true;
        }
        if (renderedTexturePass) flushImages(context);
        setHudOpacity(context, opacity);
    }

    std::array<int, SlotCount> damages{};
    std::array<int, SlotCount> maximums{};
    for (std::size_t i = 0; i < SlotCount; ++i) {
        void* stack = stacks[i];
        void* item = getStackItem(stack);
        if (item != nullptr) {
            damages[i] = std::max(0, getStackDamage(stack));
            // ItemGetMaxDamage is a stack wrapper: its prologue resolves the
            // weak item pointer and then invokes the item's virtual method.
            maximums[i] = api.maxDamage != nullptr
                    ? std::max(0, static_cast<int>(api.maxDamage(stack))) : 0;
        }
        const auto& slot = slots[i];
        if (!slot.enabled || item == nullptr || itemRenderer == nullptr || slot.size <= 0.0f) continue;
        const float x = full.x0 + slot.x * uiWidth / surface.x;
        const float y = full.y0 + slot.y * uiHeight / surface.y;
        const float width = slot.size * uiWidth / surface.x;
        const float height = slot.size * uiHeight / surface.y;
        const float iconSize = std::max(1.0f, std::min(width, height));
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(iconSize)) continue;

        // Animation-specific signatures are optional in HUDium. Frame zero is
        // the safe reference fallback when no animation profile is available.
        api.renderItem(itemRenderer, baseActorRenderContext, stack, 0, false, 0,
                x, y, 1.0f, 1.0f, iconSize / VanillaItemSize);
        renderedAny = true;
    }
    if (renderedAny) flushImages(context);

    // Xelo's existing durability bars and numeric labels remain available while
    // using the corrected UI text ABI and the font captured by the Drive hook.
    bool drewText = false;
    for (std::size_t i = 0; i < SlotCount; ++i) {
        const auto& slot = slots[i];
        if (!slot.enabled || getStackItem(stacks[i]) == nullptr || maximums[i] <= 0) continue;
        const float x = full.x0 + slot.x * uiWidth / surface.x;
        const float y = full.y0 + slot.y * uiHeight / surface.y;
        const float width = slot.size * uiWidth / surface.x;
        const float height = slot.size * uiHeight / surface.y;
        const float inset = std::min(2.0f * scale, width * 0.1f);
        const int safeDamage = std::clamp(damages[i], 0, maximums[i]);
        if (current.durability) {
            const float ratio = std::clamp(
                    static_cast<float>(maximums[i] - safeDamage) / maximums[i], 0.0f, 1.0f);
            const float barY = y + height - 4.0f * scale;
            fillRectangle(context, {x + inset, x + width - inset, barY, barY + 2.0f * scale},
                    {0.0f, 0.0f, 0.0f, 1.0f}, opacity);
            const int barColor = ratio > 0.5f ? 0xFF35D07F : ratio > 0.25f ? 0xFFFFC107 : 0xFFFF5252;
            fillRectangle(context, {x + inset, x + inset + (width - 2 * inset) * ratio,
                    barY, barY + 2.0f * scale}, colorFromArgb(barColor, 100.0f), opacity);
        }
        if (current.numbers && font != nullptr && originalDrawText != nullptr) {
            const int remaining = std::max(0, maximums[i] - safeDamage);
            const int percentage = static_cast<int>(std::lround(remaining * 100.0 / maximums[i]));
            const RectangleArea textRectangle{x, x + width,
                    y + height + 2.0f * scale, y + height + 14.0f * scale};
            const Color textColor = colorFromArgb(current.textColor, opacity);
            // A stable stack address for Rectangle, Color, TextMeasureData,
            // and CaretMeasureData avoids temporary ABI/lifetime ambiguity.
            const RectangleArea rectangle = textRectangle;
            const Color color = textColor;
            const TextMeasureData measure{1.0f, 0.0f, false, false, false};
            const CaretMeasureData caret{0, false};
            std::string value = std::to_string(percentage) + "%";
            if (validRectangle(rectangle)) {
                originalDrawText(context, font, &rectangle, std::move(value), &color,
                        opacity, static_cast<std::uint8_t>(TextAlignment::Left), &measure, &caret);
                drewText = true;
            }
        }
    }
    // Flush once after submitting the complete batch. Flushing inside the slot
    // loop can discard earlier labels or leave the text queue in a bad state.
    if (drewText && api.flushText != nullptr) api.flushText(context, 0.0f, std::nullopt);

    if (contextConstructed) destroyBaseActorRenderContext(baseActorRenderContext);
}

void finishDetour(void* context) {
    if (!renderingArmorHud && context != nullptr) {
        renderingArmorHud = true;
        renderHud(context, capturedFont);
        renderingArmorHud = false;
    }
    if (originalFinish != nullptr) originalFinish(context);
}

bool initialize() {
    if (ready.load(std::memory_order_acquire)) return true;
    std::lock_guard<std::mutex> lock(initializationMutex);
    if (ready.load(std::memory_order_acquire)) return true;
    if (!compatibleGame()) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Armor HUD requires the verified ARM64 game profile; vanilla rendering kept");
        return false;
    }

    GameApi candidate;
    candidate.localPlayer = reinterpret_cast<PointerFunctionFn>(resolveArmorHudSignature(
            GameSignature::ClientInstanceGetLocalPlayer));
    candidate.minecraftGame = reinterpret_cast<PointerFunctionFn>(resolveArmorHudSignature(
            GameSignature::ClientInstanceGetMinecraftGame));
    candidate.carriedItem = reinterpret_cast<PointerFunctionFn>(resolveArmorHudSignature(
            GameSignature::PlayerGetCarriedItem));
    candidate.offhandItem = reinterpret_cast<PointerFunctionFn>(resolveArmorHudSignature(
            GameSignature::ActorGetOffhandSlot));
    candidate.clippingRectangle = reinterpret_cast<ClippingRectangleFn>(resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextGetFullClippingRectangle));
    candidate.guiScale = reinterpret_cast<GuiScaleFn>(resolveArmorHudSignature(
            GameSignature::ClientInstanceGetGuiScale));
    candidate.fillRectangle = reinterpret_cast<FillRectangleFn>(resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextFillRectangle));
    candidate.renderContextCtor = reinterpret_cast<RenderContextCtorFn>(resolveArmorHudSignature(
            GameSignature::BaseActorRenderContextCtor));
    candidate.renderContextDtor = reinterpret_cast<RenderContextDtorFn>(resolveArmorHudSignature(
            GameSignature::BaseActorRenderContextDtor));
    candidate.renderItem = reinterpret_cast<RenderItemFn>(resolveArmorHudSignature(
            GameSignature::ItemRendererRenderGuiItemNew));
    candidate.nbtTreeFind = reinterpret_cast<NbtTreeFindFn>(resolveArmorHudSignature(
            GameSignature::NbtTreeFind));
    candidate.maxDamage = reinterpret_cast<DamageFn>(resolveArmorHudSignature(
            GameSignature::ItemGetMaxDamage));
    candidate.flushImages = reinterpret_cast<FlushImagesFn>(resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextFlushImages));
    candidate.flushText = reinterpret_cast<FlushTextFn>(resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextFlushText));
    candidate.getTexture = reinterpret_cast<GetTextureFn>(resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextGetTexture));
    candidate.drawImage = reinterpret_cast<DrawImageFn>(resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextDrawImage));
    candidate.rawName = reinterpret_cast<RawNameFn>(resolveArmorHudSignature(
            GameSignature::ItemStackBaseGetRawNameId));
    const std::uintptr_t finishAddress = resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextFinish);
    const std::uintptr_t textAddress = resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextDrawText);

    const bool complete = candidate.localPlayer && candidate.minecraftGame
            && candidate.carriedItem && candidate.offhandItem && candidate.clippingRectangle
            && candidate.guiScale && candidate.fillRectangle && candidate.renderContextCtor
            && candidate.renderContextDtor && candidate.renderItem && candidate.nbtTreeFind
            && candidate.maxDamage && candidate.flushImages && candidate.flushText
            && candidate.getTexture && candidate.drawImage && candidate.rawName
            && textAddress != 0 && finishAddress != 0;
    if (!complete) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                "Armor HUD is unavailable for this game build; no hooks installed");
        return false;
    }
    if (!installNativeClientReader() || nativeClientGameBase() != gameBase) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Armor HUD could not install the shared client reader; Armor HUD remains disabled");
        return false;
    }

    // Match UiRenderPass.cpp: install Finish first, then capture DrawText. If
    // either hook fails, roll back both and leave vanilla rendering untouched.
    if (!installHook(finishAddress, reinterpret_cast<void*>(&finishDetour),
            finishHook, reinterpret_cast<void**>(&originalFinish))) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Armor HUD finish hook unavailable; Armor HUD remains disabled");
        return false;
    }
    if (!installHook(textAddress, reinterpret_cast<void*>(&drawTextDetour),
            drawTextHook, reinterpret_cast<void**>(&originalDrawText))) {
        removeHook(finishHook);
        originalFinish = nullptr;
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Armor HUD text hook unavailable; Armor HUD remains disabled");
        return false;
    }
    api = candidate;
    ready.store(true, std::memory_order_release);
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "Armor HUD Drive renderer initialized");
    return true;
}

} // namespace

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ArmorHudMod_nativeSetEnabled(
        JNIEnv*, jclass, jboolean value) {
    if (value == JNI_FALSE) {
        enabled.store(false, std::memory_order_release);
        return JNI_TRUE;
    }
    if (!initialize()) return JNI_FALSE;
    enabled.store(true, std::memory_order_release);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ArmorHudMod_nativeSetMenuSuspended(
        JNIEnv*, jclass, jboolean value) {
    menuSuspended.store(value == JNI_TRUE, std::memory_order_release);
}

JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ArmorHudMod_nativeSetConfig(
        JNIEnv*, jclass, jint visibleSlots, jboolean durability, jboolean numbers,
        jboolean horizontal, jint sizeDp, jfloat layoutScale,
        jint opacity, jint textColorValue, jfloat x, jfloat y) {
    std::lock_guard<std::mutex> lock(configMutex);
    config.visibleSlots = visibleSlots & kAllSlots;
    config.durability = durability == JNI_TRUE;
    config.numbers = numbers == JNI_TRUE;
    config.horizontal = horizontal == JNI_TRUE;
    config.sizeDp = std::clamp(static_cast<int>(sizeDp), MinSizeDp, MaxSizeDp);
    config.layoutScale = std::isfinite(layoutScale) && layoutScale >= 0.25f
            && layoutScale <= 8.0f ? layoutScale : 1.0f;
    config.opacity = std::clamp(static_cast<int>(opacity), 20, 100);
    config.textColor = textColorValue;
    config.x = std::isfinite(x) && x >= 0.0f ? std::min(x, 10000.0f) : 24.0f;
    config.y = std::isfinite(y) && y >= 0.0f ? std::min(y, 10000.0f) : 80.0f;
}

} // extern "C"
