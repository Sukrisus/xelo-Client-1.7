#pragma once
// Build-gated facts about libminecraftpe.so. Every value below was recovered from the supplied
// arm64-v8a binary of each listed build; the corresponding hook signatures are in Signatures.hpp.
// Offsets are only used after the running binary's GNU build-id matches.

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace skinlayers::game {

struct GameLayout {
    std::string_view buildId;
    std::string_view gameVersion;

    // Hook targets (RVA == ELF vaddr; first PT_LOAD has vaddr 0).
    std::uintptr_t updateClientSkin;      // ClientSkinSystem::_updateClientSkin
    std::uintptr_t loadSkinGeometry;      // GeometryGroup skin geometry loader
    std::uintptr_t prepareSkinDefinition; // per-skin player definition builder (every ClientSkin, every frame)
    std::uintptr_t requestSkin;           // get-or-create ClientSkin (paper doll path)

    // PaperDollClientInstanceUpdateContext vtable slot 7 (calls requestSkin for the local skin).
    // Empty type name: the build ships no RTTI for the class; the slot is then verified by reading the
    // relocated vtable entry at paperDollVtableEntryRva instead.
    std::string_view paperDollTypeName;
    std::size_t paperDollSlot;
    std::uintptr_t paperDollVtableEntryRva;
    std::uintptr_t paperDollSlotRva;
    std::uint32_t paperDollSlotSize;

    // .got.plt slot the game's own code uses for operator delete(void*).
    std::uintptr_t gotOperatorDelete;

    // Exported jsoncpp entry points (cross-checked against dlsym when available).
    std::uintptr_t jsonValueCtorType;     // Json::Value::Value(Json::ValueType)
    std::uintptr_t jsonValueDtor;         // Json::Value::~Value()
    std::uintptr_t jsonToStyledString;    // Json::Value::toStyledString() const
    std::uintptr_t jsonReaderCtor;        // Json::Reader::Reader()
    std::uintptr_t jsonReaderDtor;        // Json::Reader::~Reader()
    std::uintptr_t jsonReaderParseRange;  // Json::Reader::parse(char const*, char const*, Json::Value&, bool)

    // SerializedSkinImpl (pointee of SerializedSkinRef == std::shared_ptr<SerializedSkinImpl>).
    std::size_t skinId;                   // std::string   (accessor RVA 0x101c9de4)
    std::size_t skinGeometryData;         // Json::Value   (0x101c9e80)
    std::size_t skinGeometryEngineVersion;// SemVersion    (0x101c9e8c)
    std::size_t skinGeometryDataMutable;  // Json::Value   (0x101c9f58) - the value handed to the loader
    std::size_t skinArmSize;              // u8, 0 slim / 1 wide (0x101ca420)
    std::size_t skinIsPersona;            // bool          (0x101ca274)
    std::size_t skinGeometryName;         // std::string   (0x101ca33c) - geometry the skin renders with

    // ClientSkin component.
    std::size_t clientSkinGeometryGroup;  // std::shared_ptr<GeometryGroup> (ptr, ctrl)
    std::size_t clientSkinSkinRef;        // SerializedSkinRef the skin system keeps for this ClientSkin
    std::size_t clientSkinLoading;        // u8, set while the geometry loads (cleared by _updateClientSkin::$_0)
    std::size_t clientSkinDirty;          // u8 at +0x28+0x31: rebuild the player definition (0x101cb594)

    // mce::Image.
    std::size_t imageFormat, imageWidth, imageHeight, imageData, imageSize;
};

inline constexpr GameLayout kLayout_1_26_66_1{
    .buildId = "e96ddd68541814923c35460f8b99f27a66c51232",
    .gameVersion = "1.26.66.1",
    .updateClientSkin = 0x9C3B480,
    .loadSkinGeometry = 0xA35C484,
    .prepareSkinDefinition = 0x9C363DC,
    .requestSkin = 0x9C3D368,
    .paperDollTypeName = "36PaperDollClientInstanceUpdateContext",
    .paperDollSlot = 7,
    .paperDollVtableEntryRva = 0,
    .paperDollSlotRva = 0x9A29E6C,
    .paperDollSlotSize = 216,
    .gotOperatorDelete = 0x13FAD2A0,
    .jsonValueCtorType = 0x8873A24,
    .jsonValueDtor = 0x8874054,
    .jsonToStyledString = 0x8876AAC,
    .jsonReaderCtor = 0x886E464,
    .jsonReaderDtor = 0x886E700,
    .jsonReaderParseRange = 0x886E7FC,
    .skinId = 0x18,
    .skinGeometryData = 0xD8,
    .skinGeometryEngineVersion = 0xE8,
    .skinGeometryDataMutable = 0x108,
    .skinArmSize = 0x160,
    .skinIsPersona = 0x1A2,
    .skinGeometryName = 0x48,
    .clientSkinGeometryGroup = 0x158,
    .clientSkinSkinRef = 0x48,
    .clientSkinLoading = 0x1,
    .clientSkinDirty = 0x59,
    .imageFormat = 0x0,
    .imageWidth = 0x4,
    .imageHeight = 0x8,
    .imageData = 0x18,
    .imageSize = 0x28,
};

// 1.26.70.3: same struct offsets (accessors 0xfae1800/0xfae189c/0xfae18a8/0xfae1974/0xfae19a0/0xfae1ca8/0xfae1d70,
// dirty 0xfae3438); PaperDollClientInstanceUpdateContext lost its RTTI, vtable entry checked directly.
inline constexpr GameLayout kLayout_1_26_70_3{
    .buildId = "c49cfa3e05869104c8915406b8865945b9d9c8a7",
    .gameVersion = "1.26.70.3",
    .updateClientSkin = 0xA521D4C,
    .loadSkinGeometry = 0x9869F00,
    .prepareSkinDefinition = 0xA51BA4C,
    .requestSkin = 0xA5211C4,
    .paperDollTypeName = "",
    .paperDollSlot = 7,
    .paperDollVtableEntryRva = 0x13A5EB98,
    .paperDollSlotRva = 0x8D53230,
    .paperDollSlotSize = 216,
    .gotOperatorDelete = 0x1406F210,
    .jsonValueCtorType = 0x7AB2C00,
    .jsonValueDtor = 0x7AB3230,
    .jsonToStyledString = 0x7AB5C88,
    .jsonReaderCtor = 0x7AAD640,
    .jsonReaderDtor = 0x7AAD8DC,
    .jsonReaderParseRange = 0x7AAD9D8,
    .skinId = 0x18,
    .skinGeometryData = 0xD8,
    .skinGeometryEngineVersion = 0xE8,
    .skinGeometryDataMutable = 0x108,
    .skinArmSize = 0x160,
    .skinIsPersona = 0x1A2,
    .skinGeometryName = 0x48,
    .clientSkinGeometryGroup = 0x158,
    .clientSkinSkinRef = 0x48,
    .clientSkinLoading = 0x1,
    .clientSkinDirty = 0x59,
    .imageFormat = 0x0,
    .imageWidth = 0x4,
    .imageHeight = 0x8,
    .imageData = 0x18,
    .imageSize = 0x28,
};

// 1.26.71.1 (26.71 hotfix): hooked functions identical to 1.26.70.3 apart from GOT/global page loads.
inline constexpr GameLayout kLayout_1_26_71_1{
    .buildId = "fe42af0577971740c92ff18cd32978ef4287d824",
    .gameVersion = "1.26.71.1",
    .updateClientSkin = 0xA5477DC,
    .loadSkinGeometry = 0x988F5BC,
    .prepareSkinDefinition = 0xA5414DC,
    .requestSkin = 0xA546C54,
    .paperDollTypeName = "",
    .paperDollSlot = 7,
    .paperDollVtableEntryRva = 0x13A85CD0,
    .paperDollSlotRva = 0x8D788F0,
    .paperDollSlotSize = 216,
    .gotOperatorDelete = 0x140963A0,
    .jsonValueCtorType = 0x7AB8760,
    .jsonValueDtor = 0x7AB8D90,
    .jsonToStyledString = 0x7ABB7E8,
    .jsonReaderCtor = 0x7AB31A0,
    .jsonReaderDtor = 0x7AB343C,
    .jsonReaderParseRange = 0x7AB3538,
    .skinId = 0x18,
    .skinGeometryData = 0xD8,
    .skinGeometryEngineVersion = 0xE8,
    .skinGeometryDataMutable = 0x108,
    .skinArmSize = 0x160,
    .skinIsPersona = 0x1A2,
    .skinGeometryName = 0x48,
    .clientSkinGeometryGroup = 0x158,
    .clientSkinSkinRef = 0x48,
    .clientSkinLoading = 0x1,
    .clientSkinDirty = 0x59,
    .imageFormat = 0x0,
    .imageWidth = 0x4,
    .imageHeight = 0x8,
    .imageData = 0x18,
    .imageSize = 0x28,
};

inline constexpr const GameLayout* kKnownLayouts[] = {&kLayout_1_26_66_1, &kLayout_1_26_70_3, &kLayout_1_26_71_1};

} // namespace skinlayers::game
