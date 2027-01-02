#pragma once

#include "Cit.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace jc::runtime {

struct IconRecord {
    alignas(8) std::array<std::byte, 0x38> bytes{};
};
static_assert(sizeof(IconRecord) == 0x38);

struct RenderFrameKey {
    alignas(8) std::array<std::byte, 0x20> bytes{};
};
static_assert(sizeof(RenderFrameKey) == 0x20);

struct EngineFns {
    using IconGetterFn = IconRecord (*)(void*, int, int);
    using RenderFrameKeyFn = RenderFrameKey (*)(void*, void*, int);
    using ResourceReadFn = bool (*)(void*, const std::string_view*, std::string*);
    using CitSetBindingsFn = void (*)(void*, void const*);
    using CitCollectionProducerFn = void (*)(void*, void*, void*, void*, void*);
    using CitHudBindFn = bool (*)(void*, void const*, std::uint32_t, int, void const*,
                                  std::uint32_t, void const*, void*);
    using CitHudVisualStackFn = void const* (*)(void*, void const*, int);
    using CitInventoryUpdateFn = bool (*)(void*, void const*);
    using CitSetCustomNameFn = void (*)(void*, void const*);
    using CitPropertyStringSetFn = void (*)(void*, char const*, std::size_t, std::string const*);
    using CitJsonMemberFn = void const* (*)(void const*, char const*);
    using CitJsonIsStringFn = bool (*)(const void*);
    using CitJsonAsCStringFn = char const* (*)(const void*);
    using ContainsTypedFn = bool (*)(const void*, const char*, std::size_t, std::uint32_t);
    using GetCompoundFn = const void* (*)(const void*, const char*, std::size_t);
    using GetStringFn = const void* (*)(const void*, const char*, std::size_t);
    using GetShortFn = std::uint32_t (*)(const void*, const char*, std::size_t);
    using GetIntFn = std::int32_t (*)(const void*, const char*, std::size_t);
    using GetListFn = const void* (*)(const void*, const char*, std::size_t);
    using ListSizeFn = std::int32_t (*)(const void*);
    using ListGetCompoundFn = const void* (*)(const void*, std::int32_t);
    using ListGetStringFn = const void* (*)(const void*, std::int32_t);

    IconGetterFn origIconGetter{nullptr};
    RenderFrameKeyFn origRenderFrameKey{nullptr};
    ResourceReadFn origResourceRead{nullptr};
    CitSetBindingsFn origCitSetBindings{nullptr};
    CitCollectionProducerFn origCitCollectionProducer{nullptr};
    CitHudBindFn origCitHudBind{nullptr};
    CitHudVisualStackFn citHudVisualStack{nullptr};
    CitInventoryUpdateFn origCitInventoryUpdate{nullptr};
    CitSetCustomNameFn citSetCustomName{nullptr};
    CitPropertyStringSetFn citPropertyStringSet{nullptr};
    CitJsonMemberFn citJsonMember{nullptr};
    CitJsonIsStringFn citJsonIsString{nullptr};
    CitJsonAsCStringFn citJsonAsCString{nullptr};
    ContainsTypedFn containsTyped{nullptr};
    GetCompoundFn getCompound{nullptr};
    GetStringFn getString{nullptr};
    GetShortFn getShort{nullptr};
    GetIntFn getInt{nullptr};
    GetListFn getList{nullptr};
    ListSizeFn listSize{nullptr};
    ListGetCompoundFn listGetCompound{nullptr};
    ListGetStringFn listGetString{nullptr};
};

// The callback is used only for the virtual textures emitted by CitPack. It
// returns false for ordinary resource paths, leaving the original read intact.
using TextureReaderFn = bool (*)(void* context, std::string_view path, std::string& output);

void configureCitFunctions(EngineFns const& fns) noexcept;
void configureCitTextureReader(TextureReaderFn reader, void* context) noexcept;
void** origIconGetterSlot() noexcept;
void** origRenderFrameKeySlot() noexcept;
void** origResourceReadSlot() noexcept;
void** origCitSetBindingsSlot() noexcept;
void** origCitCollectionProducerSlot() noexcept;
void** origCitHudBindSlot() noexcept;
void** origCitInventoryUpdateSlot() noexcept;

void setCitEnabled(bool enabled) noexcept;
void loadCitRules(std::vector<Ts::cit::Rule> rules) noexcept;
void setCitDebug(bool enabled) noexcept;
int citRuleCount() noexcept;
bool citAtlasReady() noexcept;

bool injectAtlas(std::string const& input, std::vector<Ts::cit::Rule> const& rules,
                 std::string& output, std::string& error);
bool hkResourceRead(void* context, const std::string_view* path, std::string* output) noexcept;
IconRecord hkIconGetter(void* stack, int first, int second) noexcept;
RenderFrameKey hkRenderFrameKey(void* stack, void* mob, int frame) noexcept;

void hkCitSetBindings(void* record, void const* stack) noexcept;
void hkCitCollectionProducer(void* self, void* collection, void* index, void* fourth,
                             void* propertyBag) noexcept;
bool hkCitHudBind(void* self, void const* collectionName, std::uint32_t collectionHash,
                  int collectionIndex, void const* bindingName, std::uint32_t bindingHash,
                  void const* bindingOverride, void* propertyBag) noexcept;
bool hkCitInventoryUpdate(void* renderer, void const* data) noexcept;

}  // namespace jc::runtime
