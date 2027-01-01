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
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
constexpr char kLogTag[] = "XeloArmorHud";
constexpr int kSlotCount = 6;
constexpr int kAllSlots = (1 << kSlotCount) - 1;
constexpr std::size_t kMaxContainerSlots = 64;
constexpr float kVanillaItemSize = 16.0f;

// The reference signature profile used by Xelo's ARM64 modules. A different
// engine build is rejected before any hook is installed.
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

#pragma pack(push, 4)
struct Rectangle {
    float x0;
    float x1;
    float y0;
    float y1;
};

class Font;
struct TextMeasureData {
    float fontSize;
    float linePadding;
    bool renderShadow;
    bool showColorSymbol;
    bool hideHyphen;
};
struct CaretMeasureData {
    int position;
    bool shouldRender;
};
#pragma pack(pop)

enum class TextAlignment : std::uint8_t { Left, Right, Center };
struct Color {
    float r;
    float g;
    float b;
    float a;
};

// Keep the small UI hashed-string ABI local; the HUD does not need the
// BedrockTools module/runtime classes.
struct HashedString {
    std::uint64_t hash;
    const char* data;
    std::size_t size;
    std::uint64_t padding;
    std::uint32_t kind;
    std::uint32_t reserved;
    const HashedString* lastMatch;

    explicit HashedString(const char* value)
        : hash(0xCBF29CE484222325ULL), data(value),
          size(value ? std::char_traits<char>::length(value) : 0), padding(0),
          kind(1), reserved(0), lastMatch(nullptr) {
        for (std::size_t i = 0; i < size; ++i) {
            hash = static_cast<unsigned char>(data[i]) ^ (0x100000001B3ULL * hash);
        }
    }
};
static_assert(sizeof(HashedString) == 0x30, "Unexpected UI hashed-string layout");

struct ActorEquipmentComponent {
    void* hand;
    void* armorContainer;
};
static_assert(sizeof(ActorEquipmentComponent) == 0x10);

using DrawTextFn = void (*)(void*, Font&, const Rectangle&, std::string&&,
        const Color&, float, TextAlignment, const TextMeasureData&, const CaretMeasureData&);
using FinishFn = void (*)(void*);
using FillRectangleFn = void (*)(void*, const Rectangle&, const Color&, float);
using ClippingRectangleFn = Rectangle (*)(void*);
using GuiScaleFn = float (*)(void*);
using PointerFunctionFn = void* (*)(void*);
using RenderContextCtorFn = void (*)(void*, void*, void*, void*);
using RenderContextDtorFn = void (*)(void*);
using RenderItemFn = void (*)(void*, void*, void*, unsigned int, bool, unsigned int,
        float, float, float, float, float);
using DamageFn = short (*)(void*);
struct NbtTreeKey {
    const char* data;
    std::size_t length;
};
using NbtTreeFindFn = void* (*)(void*, const NbtTreeKey*);
using FlushImagesFn = void (*)(void*, const Color&, float, const HashedString&);
using FlushTextFn = void (*)(void*, float, std::optional<float>);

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
};

GameApi api;
DrawTextFn originalDrawText = nullptr;
FinishFn originalFinish = nullptr;
GHook drawTextHook = nullptr;
GHook finishHook = nullptr;
std::atomic_bool ready{false};
std::atomic_bool enabled{false};
std::mutex initializationMutex;

struct HudConfig {
    int visibleSlots = kAllSlots;
    bool durability = true;
    bool numbers = true;
    bool horizontal = true;
    int sizeDp = 40;
    int opacity = 100;
    int textColor = static_cast<int>(0xFFFFFFFFu);
    float x = 24.0f;
    float y = 80.0f;
};
HudConfig config;
std::mutex configMutex;

thread_local Font* capturedFont = nullptr;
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

void drawTextDetour(void* context, Font& font, const Rectangle& rectangle,
                    std::string&& text, const Color& color, float alpha,
                    TextAlignment alignment, const TextMeasureData& measure,
                    const CaretMeasureData& caret) {
    if (!renderingArmorHud && context != nullptr) {
        capturedFontContext = context;
        capturedFont = &font;
    }
    if (originalDrawText != nullptr) {
        originalDrawText(context, font, rectangle, std::move(text), color, alpha,
                alignment, measure, caret);
    }
}

bool validRectangle(const Rectangle& rectangle) {
    return std::isfinite(rectangle.x0) && std::isfinite(rectangle.x1)
            && std::isfinite(rectangle.y0) && std::isfinite(rectangle.y1)
            && rectangle.x1 > rectangle.x0 && rectangle.y1 > rectangle.y0;
}

void fillRectangle(void* context, const Rectangle& rectangle, const Color& color, float alpha) {
    if (context == nullptr || api.fillRectangle == nullptr || !validRectangle(rectangle)
            || !std::isfinite(alpha) || alpha <= 0.0f) return;
    api.fillRectangle(context, rectangle, color, std::clamp(alpha, 0.0f, 1.0f));
}

void flushImages(void* context) {
    if (context == nullptr || api.flushImages == nullptr) return;
    static const HashedString material("ui_flush");
    api.flushImages(context, {1.0f, 1.0f, 1.0f, 1.0f}, 1.0f, material);
}

// BedrockTools forces the item HUD shader to full opacity before submitting
// item draws. Gameplay can otherwise have a zero HUD opacity even though the
// editor preview renders normally.
void setHudOpacity(void* context, float opacity) {
    if (context == nullptr) return;
    void* screenContext = readValue<void*>(context,
            bedrocktools::sdk::offsets::ShulkerPreview::MinecraftUIRenderContextScreenContext);
    if (screenContext == nullptr) return;
    void* constantBuffers = readValue<void*>(screenContext,
            bedrocktools::sdk::offsets::ScreenContext::mActorShaderConstants);
    if (constantBuffers == nullptr) return;
    void* shaderConstantBuffer = readValue<void*>(constantBuffers,
            bedrocktools::sdk::offsets::ActorShaderConstants::mHudOpacity);
    if (shaderConstantBuffer == nullptr) return;
    float* opacityPtr = readValue<float*>(shaderConstantBuffer,
            bedrocktools::sdk::offsets::ShaderConstant::mData);
    if (opacityPtr == nullptr || *opacityPtr == opacity) return;
    *opacityPtr = opacity;
    *reinterpret_cast<std::uint8_t*>(static_cast<std::uint8_t*>(shaderConstantBuffer)
            + bedrocktools::sdk::offsets::ShaderConstant::mDirty) = 1;
}

void* containerStack(void* container, std::size_t slot) {
    if (container == nullptr) return nullptr;
    const auto begin = readValue<std::uintptr_t>(container,
            bedrocktools::sdk::offsets::Inventory::FillingContainerItems);
    const auto end = readValue<std::uintptr_t>(container,
            bedrocktools::sdk::offsets::Inventory::FillingContainerItems + sizeof(void*));
    if (begin == 0 || end < begin || begin % alignof(void*) != 0) return nullptr;
    const auto span = end - begin;
    if (span % bedrocktools::sdk::offsets::Inventory::ItemStackSize != 0) return nullptr;
    const auto count = span / bedrocktools::sdk::offsets::Inventory::ItemStackSize;
    if (count == 0 || count > kMaxContainerSlots || slot >= count) return nullptr;
    return reinterpret_cast<void*>(begin + slot * bedrocktools::sdk::offsets::Inventory::ItemStackSize);
}

void* stackItem(void* stack) {
    if (stack == nullptr) return nullptr;
    void* counter = readValue<void*>(stack,
            bedrocktools::sdk::offsets::ShulkerPreview::ItemStackBaseItem);
    return counter != nullptr
            ? readValue<void*>(counter, bedrocktools::sdk::offsets::ShulkerPreview::SharedCounterPointer)
            : nullptr;
}

// Match HUDium's ArmorHUD durability path: read the NBT tag instead of
// treating ItemStackBase::mAuxValue as damage.
int stackDamage(void* stack) {
    if (stack == nullptr || api.nbtTreeFind == nullptr) return 0;
    void* compound = readValue<void*>(stack,
            bedrocktools::sdk::offsets::ShulkerPreview::ItemStackBaseUserData);
    if (compound == nullptr) return 0;

    const NbtTreeKey key{"Damage", 6};
    void* treeRoot = static_cast<std::uint8_t*>(compound)
            + bedrocktools::sdk::offsets::ShulkerPreview::CompoundTagTreeRoot;
    void* treeEnd = static_cast<std::uint8_t*>(compound)
            + bedrocktools::sdk::offsets::ShulkerPreview::CompoundTagTreeEnd;
    void* node = api.nbtTreeFind(treeRoot, &key);
    if (node == nullptr || node == treeEnd) return 0;

    const auto type = readValue<std::uint32_t>(node,
            bedrocktools::sdk::offsets::ShulkerPreview::NbtNodeType);
    if (type != 3) return 0; // TAG_Int
    const auto damage = readValue<std::int32_t>(node,
            bedrocktools::sdk::offsets::ShulkerPreview::NbtNodeNumericValue);
    return std::max(0, static_cast<int>(damage));
}

bool equipmentStacks(void* player, std::array<void*, kSlotCount>& stacks) {
    stacks.fill(nullptr);
    if (player == nullptr) return false;

    // The main hand is useful even when the equipment component is unavailable.
    // Keep armor/offhand lookup independent so one missing component cannot hide
    // every other equipped item.
    if (api.carriedItem != nullptr) stacks[5] = api.carriedItem(player);

    // Actor::mEntityContext leads to the entity context used by the existing
    // Xelo input module. Do not guess at armor slots if this component is absent.
    void* entityContext = static_cast<std::uint8_t*>(player)
            + bedrocktools::sdk::offsets::Actor::mEntityContext;
    auto* equipment = bedrocktools::sdk::EntityStorageView(entityContext)
            .component<ActorEquipmentComponent>(bedrocktools::sdk::offsets::ActorEquipment::ComponentId);
    if (equipment == nullptr) return true;

    for (std::size_t slot = 0; slot < 4; ++slot) {
        stacks[slot] = containerStack(equipment->armorContainer, slot);
    }
    if (equipment->hand != nullptr && api.offhandItem != nullptr) {
        stacks[4] = api.offhandItem(player);
    }
    return true;
}

struct DrawSlot {
    void* stack = nullptr;
    float x = 0.0f;
    float y = 0.0f;
    float cell = 0.0f;
    int damage = 0;
    int maximum = 0;
};

Color colorFromArgb(int argb, float opacity) {
    const auto value = static_cast<std::uint32_t>(argb);
    return {
        static_cast<float>((value >> 16) & 0xFF) / 255.0f,
        static_cast<float>((value >> 8) & 0xFF) / 255.0f,
        static_cast<float>(value & 0xFF) / 255.0f,
        std::clamp(opacity / 100.0f, 0.0f, 1.0f),
    };
}

void renderHud(void* context) {
    if (context == nullptr || !ready.load(std::memory_order_acquire)
            || !enabled.load(std::memory_order_acquire) || renderingArmorHud) return;
    void* client = readValue<void*>(context,
            bedrocktools::sdk::offsets::MinecraftUIRenderContext::mClient);
    if (client == nullptr || api.localPlayer == nullptr) return;
    // Keystrokes owns the shared ClientInstance detour. Render only the client
    // that actually updated; never fall back to rendering every UI pass.
    void* currentClient = nativeClientActiveClient();
    if (currentClient == nullptr || client != currentClient) return;
    void* player = api.localPlayer(client);
    if (player == nullptr) return;

    HudConfig current;
    {
        std::lock_guard<std::mutex> lock(configMutex);
        current = config;
    }
    if (current.visibleSlots == 0 || current.opacity <= 0) return;

    std::array<void*, kSlotCount> stacks{};
    if (!equipmentStacks(player, stacks)) return;

    const Rectangle clip = api.clippingRectangle != nullptr
            ? api.clippingRectangle(context) : Rectangle{0.0f, 1920.0f, 0.0f, 1080.0f};
    if (!validRectangle(clip)) return;
    float scale = api.guiScale != nullptr ? api.guiScale(client) : 1.0f;
    if (!std::isfinite(scale) || scale < 0.25f || scale > 8.0f) scale = 1.0f;

    std::vector<DrawSlot> slots;
    slots.reserve(kSlotCount);
    for (int i = 0; i < kSlotCount; ++i) {
        if ((current.visibleSlots & (1 << i)) == 0 || stackItem(stacks[i]) == nullptr) continue;
        DrawSlot slot;
        slot.stack = stacks[i];
        slot.damage = stackDamage(stacks[i]);
        if (api.maxDamage != nullptr) slot.maximum = std::max(0, static_cast<int>(api.maxDamage(stacks[i])));
        slot.damage = slot.maximum > 0 ? std::min(slot.damage, slot.maximum) : 0;
        slots.push_back(slot);
    }
    if (slots.empty()) return;

    const float gap = 3.0f * scale;
    const float textHeight = 14.0f * scale;
    float cell = std::clamp(current.sizeDp, 32, 96) * scale;
    const std::size_t count = slots.size();
    if (current.horizontal) {
        const float available = clip.x1 - clip.x0;
        cell = std::max(8.0f, std::min(cell, (available - gap * (count - 1)) / count));
    } else {
        const float available = clip.y1 - clip.y0;
        cell = std::max(8.0f, std::min(cell, (available - textHeight - gap * (count - 1)) / count));
    }
    const float width = current.horizontal ? count * cell + (count - 1) * gap : cell;
    const float height = current.horizontal ? cell + textHeight
            : count * (cell + textHeight) + (count - 1) * gap;
    float x = current.x * scale;
    float y = current.y * scale;
    x = std::clamp(x, clip.x0, std::max(clip.x0, clip.x1 - width));
    y = std::clamp(y, clip.y0, std::max(clip.y0, clip.y1 - height));
    for (std::size_t i = 0; i < count; ++i) {
        slots[i].cell = cell;
        slots[i].x = x + (current.horizontal ? i * (cell + gap) : 0.0f);
        slots[i].y = y + (current.horizontal ? 0.0f : i * (cell + textHeight + gap));
    }

    void* screenContext = readValue<void*>(context,
            bedrocktools::sdk::offsets::ShulkerPreview::MinecraftUIRenderContextScreenContext);
    void* game = api.minecraftGame != nullptr ? api.minecraftGame(client) : nullptr;
    if (screenContext == nullptr || game == nullptr || api.renderContextCtor == nullptr
            || api.renderContextDtor == nullptr || api.renderItem == nullptr) return;

    alignas(16) std::uint8_t renderContext[
            bedrocktools::sdk::offsets::ShulkerPreview::BaseActorRenderContextStorageSize]{};
    api.renderContextCtor(renderContext, screenContext, client, game);
    void* itemRenderer = readValue<void*>(renderContext,
            bedrocktools::sdk::offsets::ShulkerPreview::BaseActorRenderContextItemRenderer);
    if (itemRenderer == nullptr) {
        api.renderContextDtor(renderContext);
        return;
    }

    const float opacity = std::clamp(current.opacity / 100.0f, 0.0f, 1.0f);
    for (const auto& slot : slots) {
        fillRectangle(context, {slot.x, slot.x + slot.cell, slot.y, slot.y + slot.cell},
                {0.035f, 0.035f, 0.055f, 1.0f}, opacity * 0.72f);
    }
    flushImages(context);
    setHudOpacity(context, 1.0f);
    for (const auto& slot : slots) {
        api.renderItem(itemRenderer, renderContext, slot.stack, 0, false, 0,
                slot.x, slot.y, 1.0f, 1.0f, slot.cell / kVanillaItemSize);
    }
    flushImages(context);

    bool drewText = false;
    Font* font = capturedFontContext == context ? capturedFont : nullptr;
    for (const auto& slot : slots) {
        if (current.durability && slot.maximum > 0) {
            const float ratio = std::clamp(
                    static_cast<float>(slot.maximum - slot.damage) / slot.maximum, 0.0f, 1.0f);
            const float inset = 2.0f * scale;
            const float barY = slot.y + slot.cell - 4.0f * scale;
            fillRectangle(context, {slot.x + inset, slot.x + slot.cell - inset,
                    barY, barY + 2.0f * scale}, {0.0f, 0.0f, 0.0f, 1.0f}, opacity);
            const int barColor = ratio > 0.5f ? 0xFF35D07F : ratio > 0.25f ? 0xFFFFC107 : 0xFFFF5252;
            fillRectangle(context, {slot.x + inset, slot.x + inset
                    + (slot.cell - 2 * inset) * ratio, barY, barY + 2.0f * scale},
                    colorFromArgb(barColor, 100.0f), opacity);
        }
        if (current.numbers && slot.maximum > 0 && font != nullptr && originalDrawText != nullptr) {
            const int remaining = std::max(0, slot.maximum - slot.damage);
            const int percentage = static_cast<int>(std::lround(remaining * 100.0 / slot.maximum));
            Rectangle textRectangle{slot.x + 2.0f * scale, slot.x + slot.cell - 2.0f * scale,
                    slot.y + slot.cell + 2.0f * scale, slot.y + slot.cell + textHeight};
            TextMeasureData measure{1.0f, 0.0f, false, false, false};
            CaretMeasureData caret{0, false};
            std::string value = std::to_string(percentage) + "%";
            originalDrawText(context, *font, textRectangle, std::move(value),
                    colorFromArgb(current.textColor, 100.0f), opacity,
                    TextAlignment::Center, measure, caret);
            drewText = true;
        }
    }
    if (drewText && api.flushText != nullptr) api.flushText(context, 0.0f, std::nullopt);
    api.renderContextDtor(renderContext);
}

void finishDetour(void* context) {
    if (ready.load(std::memory_order_acquire) && enabled.load(std::memory_order_acquire)
            && !renderingArmorHud) {
        renderingArmorHud = true;
        renderHud(context);
        renderingArmorHud = false;
        if (capturedFontContext == context) {
            capturedFont = nullptr;
            capturedFontContext = nullptr;
        }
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
    const std::uintptr_t finishAddress = resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextFinish);
    const std::uintptr_t textAddress = resolveArmorHudSignature(
            GameSignature::MinecraftUIRenderContextDrawText);

    // The ENTT equipment path and NBT durability reader are required. Do not
    // enable a partially working HUD when any of these game functions is absent.
    const bool complete = candidate.localPlayer && candidate.minecraftGame
            && candidate.carriedItem && candidate.offhandItem
            && candidate.clippingRectangle && candidate.guiScale && candidate.fillRectangle
            && candidate.renderContextCtor && candidate.renderContextDtor
            && candidate.renderItem && candidate.nbtTreeFind && candidate.maxDamage
            && candidate.flushImages && candidate.flushText && textAddress != 0
            && finishAddress != 0;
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

    // Both rendering hooks are required: finish drives item rendering and draw
    // text supplies the font used by durability labels. Roll back if either
    // hook cannot be installed rather than enabling a partial HUD.
    if (!installHook(textAddress, reinterpret_cast<void*>(&drawTextDetour),
            drawTextHook, reinterpret_cast<void**>(&originalDrawText))) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Armor HUD text hook unavailable; Armor HUD remains disabled");
        return false;
    }
    if (!installHook(finishAddress, reinterpret_cast<void*>(&finishDetour),
            finishHook, reinterpret_cast<void**>(&originalFinish))) {
        removeHook(drawTextHook);
        originalDrawText = nullptr;
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                "Armor HUD finish hook unavailable; Armor HUD remains disabled");
        return false;
    }
    api = candidate;
    ready.store(true, std::memory_order_release);
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "Armor HUD native renderer initialized");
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
Java_com_origin_launcher_Launcher_inbuilt_XeloOverlay_nativemod_ArmorHudMod_nativeSetConfig(
        JNIEnv*, jclass, jint visibleSlots, jboolean durability, jboolean numbers,
        jboolean horizontal, jint sizeDp, jint opacity, jint textColorValue,
        jfloat x, jfloat y) {
    std::lock_guard<std::mutex> lock(configMutex);
    config.visibleSlots = visibleSlots & kAllSlots;
    config.durability = durability == JNI_TRUE;
    config.numbers = numbers == JNI_TRUE;
    config.horizontal = horizontal == JNI_TRUE;
    config.sizeDp = std::clamp(static_cast<int>(sizeDp), 32, 96);
    config.opacity = std::clamp(static_cast<int>(opacity), 20, 100);
    config.textColor = textColorValue;
    config.x = std::isfinite(x) && x >= 0.0f ? std::min(x, 10000.0f) : 24.0f;
    config.y = std::isfinite(y) && y >= 0.0f ? std::min(y, 10000.0f) : 80.0f;
}

} // extern "C"
