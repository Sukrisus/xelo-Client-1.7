// VIA -- Variable Item Appearances (mod entry point).
//
// Structure:
//   * PLGetModRegistration @0x13400 exports PL load/enable/disable/unload;
//     Xelo's JNI bridge uses the same implementation for its inbuilt toggle.
//   * (anonymous namespace)::ViaMod singleton @0x41388 (instance @0x134ec).
//   * load @0x136dc: config.json (64 KiB cap) + logs/runtime.error setup.
//   * enable @0x143ec: publish empty rules, register the mod-menu module
//     ("via.main" / "Variable Item Appearances"), start the worker thread.
//   * worker @0x15924: wait for libminecraftpe.so, resolve + verify 16
//     signatures in three stages, install core hooks, then attach the
//     optional UI name-propagation hooks, then drain the error ring.
//   * Detours: resourceReadAddress @0x16d8c, iconGetterAddress @0x17928,
//     renderFrameKeyAddress @0x17bac, blockItemIconAddress @0x17e00, setBindingsAddress
//     @0x18788, collectionProducerAddress @0x189d4, hudBindAddress @0x18d40,
//     inventoryUpdateAddress @0x19168.
//   * shutdown @0x19834 (called by PL disable/unload and Xelo's JNI disable path).
//
// Game objects are opaque (void*) throughout: the mod only ever calls
// resolved game functions and pokes well-known string members at fixed
// offsets. See ANALYSIS.md for the offset map.

#include "Rules.hpp"
#include "ViaBridge.hpp"
#include "signatures.inc.hpp"

#include <pl/pl.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <nlohmann/json.hpp>
#include <thread>
#include <utility>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace {

using namespace std::chrono_literals;

// ---------------------------------------------------------------------------
// Game function types (signatures from the detour call sites).
// ---------------------------------------------------------------------------
using ResourceReadFn = bool (*)(void* self, const std::string* path, std::string* out);
using IconGetterFn = void* (*)(void* self, int textureId, int variant);
using RenderFrameKeyFn = void (*)(void* self, void* keyObject, int mode);
using BlockItemIconFn = void* (*)(void* self, void* block, int mode, int variant);
using SetBindingsFn = void (*)(void* self, const void* bindings);
using CollectionProducerFn = void* (*)(void* self, void* a, void* b, void* c, void* d);
using HudBindFn = void (*)(void* self, const void* bindings, unsigned int index, int mode,
                           const void* definition, unsigned int count, const void* extra,
                           void* out);
using InventoryUpdateFn = void (*)(void* self, const void* stack);

// NBT helpers (nbtHasTypedTagAddress @0x185ec call sites pin down the arguments:
// w2 = key length, w3 = NBT tag type: 10 = compound, 8 = string).
using NbtHasTypedTagFn = bool (*)(void* compound, const char* key, std::size_t len,
                                 std::uint8_t tagType);
using NbtGetCompoundFn = void* (*)(void* compound, const char* key, std::size_t len);
using NbtGetStringFn = const void* (*)(void* compound, const char* key, std::size_t len);

// UI name-propagation routines (resolved by signature / dlsym).
using ApplyCustomNameFn = void (*)(void* object, const char* name);
using SetJsonStringPropertyFn = bool (*)(void* jsonValue, const char* key, const char* value);
using HudStackProbeFn = void* (*)(void* hud);
using JsonObjectMemberFn = const void* (*)(const void* json, const char* key); // Json::Value::operator[]
using JsonValueIsStringFn = bool (*)(const void* json);
using JsonValueAsCStringFn = const char* (*)(const void* json);

// ---------------------------------------------------------------------------
// Globals (reference addresses noted alongside).
// ---------------------------------------------------------------------------
// Xelo's Android libc++ build does not provide the atomic shared_ptr
// free-function operations used by the standalone PL build. Keep the
// same synchronized access pattern in the inbuilt module.
std::shared_ptr<const via::RuleSet> g_rules; // @0x411290
std::mutex g_rulesMutex;
std::atomic<std::uint32_t> g_ruleCacheGeneration{0};       // @0x47538

std::string g_configFile;  // @0x412a0
std::string g_runtimeFile; // @0x412b8
std::mutex g_configMutex;  // @0x412d0
std::mutex g_resourceMutex; // @0x412f8
std::mutex g_runtimeMutex; // @0x41320

std::atomic<bool> g_enabled{true};
std::atomic<bool> g_rulesNeedReload{false};            // @0x474f0 (g_rulesDirtyE.0)
std::atomic<bool> g_atlasReady{false};            // @0x474f8 (g_atlasReadyE.0)
std::atomic<bool> g_overrideFault{false};         // @0x474f0+? (g_overrideFaultE.0)
std::atomic<bool> g_namePropagationActive{false}; // @0x474f4
std::atomic<bool> g_nativeActive{false};          // @0x474e0 (g_nativeActiveE.0)
std::atomic<bool> g_resourceActive{false};        // @0x4753c (g_resourceActiveE.0)
std::atomic<bool> g_getterActive{false};          // @0x47544 (g_getterActiveE.0)
std::atomic<bool> g_blockItemActive{false};       // @0x47540 (g_blockItemActiveE.0)

// Diagnostics produced on hook threads are queued here and written to
// the log file by the worker thread (96 slots, 256-char messages).
struct DiagnosticQueue {
    struct Slot {
        std::atomic<bool> ready{false};
        char text[256]{};
    };

    void push(const char* message) {
        const std::uint32_t index = write_.fetch_add(1, std::memory_order_relaxed);
        Slot& slot = slots_[index % slots_.size()];
        std::strncpy(slot.text, message, sizeof(slot.text) - 1);
        slot.text[sizeof(slot.text) - 1] = '\0';
        slot.ready.store(true, std::memory_order_release);
    }

    // Returns the next queued message, or false when the queue is empty.
    // The returned pointer stays valid until that slot is reused.
    bool pop(const char*& message) {
        const std::uint32_t read = read_.load(std::memory_order_relaxed);
        const std::uint32_t write = write_.load(std::memory_order_relaxed);
        if (read >= write || read >= slots_.size()) return false;
        Slot& slot = slots_[read % slots_.size()];
        if (!slot.ready.load(std::memory_order_acquire)) return false;
        message = slot.text;
        slot.ready.store(false, std::memory_order_relaxed);
        read_.store(read + 1, std::memory_order_relaxed);
        return true;
    }

private:
    std::array<Slot, 96> slots_;
    std::atomic<std::uint32_t> write_{0}; // @0x474e4
    std::atomic<std::uint32_t> read_{0};  // @0x474e8
};
DiagnosticQueue g_diagnostics;

// Resolved game functions kept for the detours.
NbtHasTypedTagFn g_nbtHasTypedTag = nullptr; // @0x47500
NbtGetCompoundFn g_nbtGetCompound = nullptr;     // @0x47508
NbtGetStringFn g_nbtGetString = nullptr;         // @0x47510
ResourceReadFn g_prevResourceRead = nullptr;       // @0x47518
IconGetterFn g_prevIconGetter = nullptr;           // @0x47520
RenderFrameKeyFn g_prevRenderFrameKey = nullptr;   // @0x47528
BlockItemIconFn g_prevBlockItemIcon = nullptr;     // @0x47530
ApplyCustomNameFn g_applyCustomName = nullptr;             // @0x47548
SetJsonStringPropertyFn g_setJsonStringProperty = nullptr;     // @0x47550
JsonObjectMemberFn g_jsonObjectMember = nullptr;                   // @0x47558
JsonValueIsStringFn g_jsonValueIsString = nullptr;               // @0x47560
JsonValueAsCStringFn g_jsonValueAsCString = nullptr;             // @0x47568
HudStackProbeFn g_hudStackProbe = nullptr;           // @0x47570
SetBindingsFn g_prevSetBindings = nullptr;         // @0x47578
CollectionProducerFn g_prevCollectionProducer = nullptr; // @0x47580
HudBindFn g_prevHudBind = nullptr;                 // @0x47588
InventoryUpdateFn g_prevInventoryUpdate = nullptr; // @0x47590

// Thread-local capture of the custom name that matched a rule while
// renderer bindings were being populated (t_capturedName, __emutls @0x411c8).
struct NameCapture {
    bool valid = false;
    char buffer[513]{};
};
thread_local NameCapture t_capturedName;

struct Addresses {
    std::uintptr_t iconGetterAddress = 0;
    std::uintptr_t blockItemIconAddress = 0;
    std::uintptr_t renderFrameKeyAddress = 0;
    std::uintptr_t resourceReadAddress = 0;
    std::uintptr_t nbtHasTypedTagAddress = 0;
    std::uintptr_t nbtGetCompoundAddress = 0;
    std::uintptr_t nbtGetStringAddress = 0;
    std::uintptr_t resourcePackManagerCtorAddress = 0;
    std::uintptr_t resourcePackManagerSlot2Address = 0;
    std::uintptr_t setBindingsAddress = 0;
    std::uintptr_t collectionProducerAddress = 0;
    std::uintptr_t hudBindAddress = 0;
    std::uintptr_t hudStackProbeAddress = 0;
    std::uintptr_t inventoryUpdateAddress = 0;
    std::uintptr_t applyCustomNameAddress = 0;
    std::uintptr_t setJsonStringPropertyAddress = 0;
    JsonObjectMemberFn jsonObjectMember = nullptr;
    JsonValueIsStringFn jsonValueIsString = nullptr;
    JsonValueAsCStringFn jsonValueAsCString = nullptr;
    bool resourcePackManagerReady = false;
    bool namePropagationReady = false;
};

struct HookRecord {
    void* target = nullptr;
    void* detour = nullptr;
    bool active = false;
};

// ---------------------------------------------------------------------------
// Logging: logDiagnostic @0x1498c appends to <configDir>/logs/runtime.error
// under g_runtimeMutex; if the file is unavailable it falls back to the
// platform log.
// ---------------------------------------------------------------------------
void logDiagnostic(const char* message) {
    std::lock_guard<std::mutex> lock(g_runtimeMutex);
    if (!g_runtimeFile.empty()) {
        std::ofstream out(g_runtimeFile, std::ios::app);
        if (out) {
            out << message << '\n';
            return;
        }
    }
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_ERROR, "via.main", "%s", message);
#else
    std::fprintf(stderr, "[via] %s\n", message);
#endif
}

void logDiagnostic(const std::string& message) { logDiagnostic(message.c_str()); }

// Detours never log synchronously in the hot path; they queue the
// message and the worker thread drains the queue (see flushDiagnostics).
void queueDiagnostic(const char* message) { g_diagnostics.push(message); }

void flushDiagnostics() {
    const char* message = nullptr;
    while (g_diagnostics.pop(message)) logDiagnostic(message);
}

// ---------------------------------------------------------------------------
// libc++ std::string introspection. viewOfGameString @0x18740 interprets a
// game-owned std::string (SSO flag in the low bit of byte 0; long-string
// size must be <= 0x1000) and returns a non-owning DataView.
// ---------------------------------------------------------------------------
via::DataView viewOfGameString(const void* stringObject) {
    if (stringObject == nullptr) return {};
    const auto* bytes = static_cast<const unsigned char*>(stringObject);
    if ((bytes[0] & 1) == 0) { // SSO
        return {reinterpret_cast<const char*>(stringObject) + 1,
                static_cast<std::size_t>(bytes[0] >> 1), true};
    }
    const auto* words = static_cast<const std::uintptr_t*>(stringObject);
    const std::size_t size = static_cast<std::size_t>(words[1]);
    if (size > 0x1000) return {};
    const char* data = reinterpret_cast<const char*>(words[2]);
    if (size != 0 && data == nullptr) return {};
    return {data, size, true};
}

// Item identifier lives at ***((uint8_t*)item + 8) + 0xf0 as a std::string
// (itemIdOf @0x18580).
via::DataView itemIdOf(const void* itemStack) {
    if (itemStack == nullptr) return {};
    const void* level1 = *static_cast<void* const*>(static_cast<void const*>(
        static_cast<const unsigned char*>(itemStack) + 8));
    if (level1 == nullptr) return {};
    const void* level2 = *static_cast<void* const*>(level1);
    if (level2 == nullptr) return {};
    return viewOfGameString(static_cast<const unsigned char*>(level2) + 0xf0);
}

// Custom name = item NBT compound at +0x10 -> "display" (tag 10) compound
// -> "Name" if present (tag 8), else "FilteredName" (tag 8)
// (customNameOf @0x185ec).
via::DataView customNameOf(const void* itemStack) {
    if (itemStack == nullptr || g_nbtHasTypedTag == nullptr ||
        g_nbtGetCompound == nullptr || g_nbtGetString == nullptr) {
        return {};
    }
    void* compound = *static_cast<void**>(static_cast<void*>(const_cast<unsigned char*>(
        static_cast<const unsigned char*>(itemStack) + 0x10)));
    if (compound == nullptr) return {};
    if (!g_nbtHasTypedTag(compound, "display", 7, 10)) return {};
    void* display = g_nbtGetCompound(compound, "display", 7);
    if (display == nullptr) return {};
    if (g_nbtHasTypedTag(display, "Name", 4, 8)) {
        return viewOfGameString(g_nbtGetString(display, "Name", 4));
    }
    if (g_nbtHasTypedTag(display, "FilteredName", 12, 8)) {
        return viewOfGameString(g_nbtGetString(display, "FilteredName", 12));
    }
    return {};
}

std::shared_ptr<const via::RuleSet> currentRules() {
    std::lock_guard<std::mutex> lock(g_rulesMutex);
    return g_rules;
}

void publishRules(std::shared_ptr<const via::RuleSet> rules) {
    std::lock_guard<std::mutex> lock(g_rulesMutex);
    g_rules = std::move(rules);
}

void installEmptyRules() { // @0x1574c
    publishRules(via::makeEmptyRuleSet());
}

// Overwrites the std::string member at the start of a game object with
// `value` (the icon/block detours assign the rule's texture path into
// the returned sprite/texture object this way).
void writeTextureString(void* object, const std::string& value) {
    *reinterpret_cast<std::string*>(object) = value;
}

// Fetches a resource through the original resource-read function, the
// same two-step fallback fetchResourceText uses:
// the requested path first, then the extension-less variant.
bool fetchResourceText(void* context, ResourceReadFn readFn,
                          const char* path, std::string& out) {
    auto tryRead = [&](const char* candidate) {
        const std::string candidateString(candidate);
        return readFn(context, &candidateString, &out);
    };
    if (tryRead(path)) return true;
    std::string withoutExtension(path);
    if (withoutExtension.ends_with(".json")) {
        withoutExtension.resize(withoutExtension.size() - 5);
    }
    return tryRead(withoutExtension.c_str());
}

// ---------------------------------------------------------------------------
// checkSignaturePrefix @0x182c4: reads the first 16 bytes at a resolved address
// and compares them with the expected array; logs on mismatch.
// ---------------------------------------------------------------------------
bool checkSignaturePrefix(std::uintptr_t address,
                    const std::array<std::uint8_t, 16>& expected,
                    const char* label) {
    if (address == 0) return false;
    const std::vector<std::uint8_t> bytes = pl::memory::readBytes(address, 16);
    const bool mismatch =
        bytes.size() != expected.size() ||
        !std::equal(bytes.begin(), bytes.end(), expected.begin());
    if (mismatch) {
        logDiagnostic(std::string("VIA runtime readback mismatch: ") + label);
        return false;
    }
    return true;
}

std::uintptr_t findResolvedAddress(const std::unordered_map<std::string, std::uintptr_t>& map,
                             const char* signature) {
    const auto it = map.find(signature);
    return it == map.end() ? 0 : it->second;
}

bool attachHook(HookRecord& record, std::uintptr_t target, void* detour, void** originalOut) {
    if (record.active) {
        pl::memory::unhook(record.target, record.detour);
        record = {};
    }
    const int status = pl::memory::hook(reinterpret_cast<void*>(target), detour,
                                        originalOut, pl::memory::HookPriority::Normal);
    record = {reinterpret_cast<void*>(target), detour, status == 0};
    return status == 0 && originalOut != nullptr && *originalOut != nullptr;
}

void detachHook(HookRecord& record) {
    if (record.active) {
        pl::memory::unhook(record.target, record.detour);
    }
    record = {};
}

// ---------------------------------------------------------------------------
// Configuration (persistConfigLocked @0x14cb4; caller holds g_configMutex).
// ---------------------------------------------------------------------------
void persistConfigLocked() {
    const nlohmann::json config{{"version", 1}, {"enabled", g_enabled.load()}};
    const std::string tempPath = g_configFile + ".tmp";
    {
        std::ofstream out(tempPath, std::ios::trunc);
        if (!out) {
            logDiagnostic(std::string("VIA config save failed: ") + tempPath);
            return;
        }
        out << config.dump(2) << '\n';
    }
    std::error_code ec;
    std::filesystem::rename(tempPath, g_configFile, ec);
    if (ec) {
        logDiagnostic(std::string("VIA config save failed: ") + ec.message());
        std::filesystem::remove(tempPath, ec);
    }
}

void handleMenuToggle(std::string_view name, bool enabled) { // @0x15844
    try {
        if (name != "via.main") return;
        std::lock_guard<std::mutex> lock(g_configMutex);
        g_enabled.store(enabled);
        persistConfigLocked();
    } catch (...) {
        logDiagnostic("VIA Mod Menu toggle failed safely");
    }
}

// ---------------------------------------------------------------------------
// Detours.
// ---------------------------------------------------------------------------
bool overridesArmed() {
    return g_enabled.load(std::memory_order_acquire) &&
           !g_overrideFault.load(std::memory_order_acquire) &&
           g_atlasReady.load(std::memory_order_acquire);
}

bool isAtlasDocument(const std::string& text) {
    try {
        const auto root = nlohmann::json::parse(text);
        return root.is_object() && root.contains("texture_data") &&
               root.at("texture_data").is_object();
    } catch (...) {
        return false;
    }
}

bool resourceReadHook(void* self, const std::string* path, std::string* out) { // @0x16d8c
    if (g_prevResourceRead == nullptr) return false;
    bool result = false;
    try {
        result = g_prevResourceRead(self, path, out);
        if (path == nullptr || out == nullptr) return result;

        const bool isRulesFile = *path == "textures/item_textures_via.json";
        const bool isTerrainAtlas = *path == "textures/terrain_texture.json";
        if (!isRulesFile && !isTerrainAtlas) return result;

        std::lock_guard<std::mutex> lock(g_resourceMutex);
        if (isRulesFile) {
            // The original response usually contains the rules document. Use
            // it directly instead of requiring a second, identical read.
            if (!result || out->empty()) {
                if (!fetchResourceText(self, g_prevResourceRead,
                                       "textures/item_textures_via.json", *out)) {
                    g_atlasReady.store(false);
                    logDiagnostic("VIA rules file unavailable; overrides remain inactive");
                    return result;
                }
                // A successful extension-less retry is a successful read too.
                result = true;
            }
            const std::string& text = *out;

            std::shared_ptr<const via::RuleSet> parsed;
            std::string error;
            if (!via::parseRuleSetJson(text, parsed, error)) {
                installEmptyRules();
                g_atlasReady.store(false);
                logDiagnostic(std::string("VIA rules rejected: ") + error);
                return result;
            }
            publishRules(parsed);
            g_ruleCacheGeneration.fetch_add(1, std::memory_order_acq_rel);
            g_rulesNeedReload.store(false);
            g_atlasReady.store(true);
            logDiagnostic("VIA loaded " + std::to_string(parsed->rules().size()) +
                          " item appearance rule(s)");

            // A rules document and an atlas have different schemas. Leave a
            // normal rules response untouched; only inject when the response
            // is already an atlas or when the old empty-response fallback is
            // needed. The terrain atlas is injected below.
            if (out->empty() || isAtlasDocument(*out)) {
                const auto rules = currentRules();
                std::string atlas = out->empty()
                    ? R"({"resource_pack_name":"vanilla","texture_name":"atlas.items","texture_data":{}})"
                    : *out;
                std::string injected;
                if (rules != nullptr &&
                    via::injectRulesIntoAtlas(atlas, *rules, injected, error)) {
                    *out = std::move(injected);
                } else {
                    logDiagnostic(std::string("VIA atlas injection skipped: ") + error);
                }
            }
            return result;
        }

        const auto rules = currentRules();
        if (result && rules != nullptr && g_atlasReady.load()) {
            std::string injected;
            std::string error;
            if (via::injectRulesIntoAtlas(*out, *rules, injected, error)) {
                *out = std::move(injected);
            } else {
                logDiagnostic(std::string("VIA atlas injection skipped: ") + error);
            }
        }
    } catch (const std::exception& e) {
        logDiagnostic(std::string("VIA resource hook exception: ") + e.what());
        logDiagnostic("VIA resource hook exception; original resource result preserved");
    } catch (...) {
        logDiagnostic("VIA resource hook exception; original resource result preserved");
    }
    return result;
}

void* iconGetterHook(void* self, int textureId, int variant) { // @0x17928
    void* result = g_prevIconGetter != nullptr
                       ? g_prevIconGetter(self, textureId, variant)
                       : nullptr;
    try {
        if (!g_getterActive.load(std::memory_order_acquire) || result == nullptr ||
            !overridesArmed()) {
            return result;
        }
        const auto rules = currentRules();
        if (rules == nullptr || rules->empty()) return result;
        const via::DataView item = itemIdOf(self);
        const via::DataView name = customNameOf(self);
        if (const via::Rule* rule = rules->find(item, name)) {
            const via::DataView texture = viewOfGameString(&rule->texturePath);
            if (texture.valid) {
                writeTextureString(result, std::string(texture.view()));
            }
        }
    } catch (...) {
        g_overrideFault.store(true);
        queueDiagnostic("VIA render override disabled after an exception; vanilla rendering remains active");
    }
    return result;
}

void renderFrameKeyHook(void* self, void* keyObject, int mode) { // @0x17bac
    if (g_prevRenderFrameKey != nullptr) {
        g_prevRenderFrameKey(self, keyObject, mode);
    }
    try {
        if (!g_getterActive.load(std::memory_order_acquire) || keyObject == nullptr ||
            !overridesArmed()) {
            return;
        }
        const auto rules = currentRules();
        if (rules == nullptr || rules->empty()) return;
        const via::DataView item = itemIdOf(self);
        const via::DataView name = customNameOf(self);
        if (const via::Rule* rule = rules->find(item, name)) {
            const via::DataView texture = viewOfGameString(&rule->texturePath);
            if (texture.valid) {
                // Key object: length (u32) at +4, data pointer at +0x10.
                auto* bytes = static_cast<unsigned char*>(keyObject);
                *reinterpret_cast<std::uint32_t*>(bytes + 4) =
                    static_cast<std::uint32_t>(texture.size);
                *reinterpret_cast<const char**>(bytes + 0x10) = texture.data;
            }
        }
    } catch (...) {
        g_overrideFault.store(true);
        queueDiagnostic("VIA render override disabled after a render-cache key exception");
    }
}

void* blockItemIconHook(void* self, void* block, int mode, int variant) { // @0x17e00
    void* result = g_prevBlockItemIcon != nullptr
                       ? g_prevBlockItemIcon(self, block, mode, variant)
                       : nullptr;
    try {
        if (!g_blockItemActive.load(std::memory_order_acquire) || result == nullptr ||
            !overridesArmed()) {
            return result;
        }
        const auto rules = currentRules();
        if (rules == nullptr || rules->empty()) return result;
        via::DataView item = itemIdOf(self);
        if (!item.valid) item = viewOfGameString(block);
        const via::DataView name = customNameOf(self);
        if (const via::Rule* rule = rules->find(item, name)) {
            const via::DataView texture = viewOfGameString(&rule->texturePath);
            if (texture.valid) {
                writeTextureString(result, std::string(texture.view()));
            }
        }
    } catch (...) {
        g_overrideFault.store(true);
        queueDiagnostic("VIA block-item render override disabled after an exception; vanilla rendering remains active");
    }
    return result;
}

// --- UI name propagation ----------------------------------------------------

bool nameTransportArmed() {
    return g_namePropagationActive.load(std::memory_order_acquire) &&
           g_enabled.load(std::memory_order_acquire) &&
           !g_overrideFault.load(std::memory_order_acquire) &&
           g_setJsonStringProperty != nullptr && g_applyCustomName != nullptr &&
           g_hudStackProbe != nullptr && g_jsonObjectMember != nullptr &&
           g_jsonValueIsString != nullptr && g_jsonValueAsCString != nullptr;
}

void tripNameTransportFault(const char* message) { // @0x1964c
    g_namePropagationActive.store(false);
    g_overrideFault.store(true);
    queueDiagnostic(message);
}

bool stampCustomNameProperty(void* jsonObject, const char* value) {
    const void* member = g_jsonObjectMember(jsonObject, "#via_custom_name");
    if (member == nullptr || !g_jsonValueIsString(member) ||
        g_jsonValueAsCString(member) == nullptr) {
        return false;
    }
    return g_setJsonStringProperty(jsonObject, "#via_custom_name", value);
}

void rememberCustomName(const void* itemStack) {
    const auto rules = currentRules();
    if (rules == nullptr) return;
    const via::DataView item = itemIdOf(itemStack);
    const via::DataView name = customNameOf(itemStack);
    if (!item.valid || !name.valid) return;
    if (rules->find(item, name) == nullptr) return;
    if (name.size > 0x200) return;
    std::memcpy(t_capturedName.buffer, name.data, name.size);
    t_capturedName.buffer[name.size] = '\0';
    t_capturedName.valid = true;
}

void setBindingsHook(void* self, const void* bindings) { // @0x18788
    if (g_prevSetBindings == nullptr) return;
    try {
        if (nameTransportArmed()) {
            rememberCustomName(self != nullptr ? self : bindings);
        }
    } catch (...) {
        tripNameTransportFault(
            "VIA overrides disabled after a stationary name-propagation exception");
    }
    g_prevSetBindings(self, bindings);
}

void* collectionProducerHook(void* self, void* a, void* b, void* c, void* d) { // @0x189d4
    void* result = g_prevCollectionProducer != nullptr
                       ? g_prevCollectionProducer(self, a, b, c, d)
                       : nullptr;
    try {
        if (nameTransportArmed() && t_capturedName.valid) {
            if (result != nullptr) {
                stampCustomNameProperty(result, t_capturedName.buffer);
            }
            if (g_hudStackProbe(self) != nullptr) {
                g_applyCustomName(self, t_capturedName.buffer);
            }
            t_capturedName.valid = false;
        }
    } catch (...) {
        tripNameTransportFault(
            "VIA overrides disabled after a stationary name-propagation exception");
    }
    return result;
}

void hudBindHook(void* self, const void* bindings, unsigned int index, int mode,
                   const void* definition, unsigned int count, const void* extra,
                   void* out) { // @0x18d40
    if (g_prevHudBind != nullptr) {
        g_prevHudBind(self, bindings, index, mode, definition, count, extra, out);
    }
    try {
        if (!nameTransportArmed()) return;
        const auto rules = currentRules();
        if (rules == nullptr || rules->empty()) return;
        const void* source = definition != nullptr ? definition : bindings;
        const via::DataView item = itemIdOf(source);
        const via::DataView name = customNameOf(source);
        if (!name.valid || rules->find(item, name) == nullptr) return;
        const std::string value(name.view());
        if (out != nullptr) stampCustomNameProperty(out, value.c_str());
        g_applyCustomName(self, value.c_str());
    } catch (...) {
        tripNameTransportFault(
            "VIA overrides disabled after a HUD name-propagation exception");
    }
}

void inventoryUpdateHook(void* self, const void* stack) { // @0x19168
    if (g_prevInventoryUpdate != nullptr) {
        g_prevInventoryUpdate(self, stack);
    }
    try {
        if (!nameTransportArmed()) return;
        const auto rules = currentRules();
        if (rules == nullptr || rules->empty()) return;
        const via::DataView item = itemIdOf(stack);
        const via::DataView name = customNameOf(stack);
        if (!name.valid || rules->find(item, name) == nullptr) return;
        const std::string value(name.view());
        g_applyCustomName(self, value.c_str());
        const via::DataView readback = customNameOf(self);
        if (!readback.valid || readback.view() != value) {
            tripNameTransportFault(
                "VIA overrides disabled after stationary renderer name readback mismatched");
            return;
        }
        stampCustomNameProperty(const_cast<void*>(stack), value.c_str());
    } catch (...) {
        tripNameTransportFault(
            "VIA overrides disabled after a stationary name-propagation exception");
    }
}

class ViaMod {
public:
    static ViaMod& instance() {
        static ViaMod mod;
        return mod;
    }

    ~ViaMod() { shutdown(); }

    bool load(pl::mod::ModContext& context);
    bool load(const std::string& configDir);
    bool enable();
    void shutdown();

private:
    void worker();
    void attachNamePropagation(const Addresses& addresses);
    void resetNamePropagationHooks();

    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> workerRunning_{false};
    std::thread thread_;
    // Keep the engine mapping alive while any detour may reference it.
    void* engineHandle_ = nullptr;
    bool menuRegistered_ = false;

    enum HookSlot : std::size_t {
        kIconHook = 0,
        kBlockItemHook,
        kRenderFrameKeyHook,
        kResourceReadHook,
        kSetBindingsHook,
        kCollectionProducerHook,
        kHudBindHook,
        kInventoryUpdateHook,
        kCount
    };
    std::array<HookRecord, kCount> hooks_{};
};

bool ViaMod::load(const std::string& configDir) { // @0x136dc
    try {
        const std::string& dir = configDir;
        if (dir.empty()) {
            logDiagnostic("VIA config directory unavailable; native loading refused");
            installEmptyRules();
            return false;
        }
        g_configFile = dir + "/config.json";
        g_runtimeFile = dir + "/logs/runtime.error";
        std::error_code ec;
        std::filesystem::create_directories(dir + "/logs", ec);
        if (ec) {
            logDiagnostic("VIA could not create the runtime error directory");
        }
        {
            std::ofstream out(g_runtimeFile, std::ios::trunc);
            if (!out) {
                logDiagnostic("VIA could not initialize runtime.error");
            }
        }
        logDiagnostic("VIA config directory: " + dir);

        bool shouldSave = false;
        {
            std::lock_guard<std::mutex> lock(g_configMutex);
            std::ifstream in(g_configFile);
            if (!in) {
                shouldSave = true; // first run: materialize defaults
            } else {
                const std::string text{std::istreambuf_iterator<char>(in),
                                       std::istreambuf_iterator<char>()};
                if (text.size() > 64 * 1024) {
                    logDiagnostic("VIA config exceeds 64 KiB; using defaults without overwriting it");
                } else {
                    try {
                        const nlohmann::json root = nlohmann::json::parse(text);
                        if (!root.is_object()) {
                            logDiagnostic("VIA config root is not an object; using defaults without overwriting it");
                        } else {
                            bool useDefaults = false;
                            if (root.contains("version")) {
                                const auto& v = root.at("version");
                                const bool ok = (v.is_number_integer() && v.get<std::int64_t>() == 1) ||
                                                  (v.is_number_unsigned() && v.get<std::uint64_t>() == 1);
                                if (!ok) {
                                    logDiagnostic("VIA config version is unsupported; using defaults without overwriting it");
                                    useDefaults = true;
                                }
                            }
                            if (!useDefaults && root.contains("enabled")) {
                                const auto& e = root.at("enabled");
                                if (!e.is_boolean()) {
                                    logDiagnostic("VIA config enabled has the wrong type; using its default");
                                } else {
                                    g_enabled.store(e.get<bool>());
                                }
                            }
                        }
                    } catch (const std::exception& e) {
                        logDiagnostic(std::string("VIA config parse failed; using defaults without overwriting it: ") + e.what());
                    }
                }
            }
            if (shouldSave) persistConfigLocked();
        }
        installEmptyRules();
    } catch (const std::exception& e) {
        logDiagnostic(std::string("load exception: ") + e.what());
    } catch (...) {
        logDiagnostic("unknown load exception");
    }
    return true;
}

bool ViaMod::load(pl::mod::ModContext& context) {
    return load(context.configDir());
}

bool ViaMod::enable() { // @0x143ec
    try {
        // Xelo can apply all patches more than once. Never assign a new
        // std::thread while the previous worker is still joinable.
        if (thread_.joinable()) {
            if (workerRunning_.load(std::memory_order_acquire) &&
                !stopRequested_.load(std::memory_order_acquire)) {
                g_enabled.store(true, std::memory_order_release);
                return true;
            }
            thread_.join();
        }
        installEmptyRules();
        g_enabled.store(true, std::memory_order_release);
        stopRequested_.store(false, std::memory_order_release);
        g_nativeActive.store(false, std::memory_order_release);

        if (!menuRegistered_) {
            pl::modmenu::ModuleInfo info;
            info.id = "via.main";
            info.title = "Variable Item Appearances";
            info.description =
                "Exact item identifier and custom-name texture rules from "
                "textures/item_textures_via.json.";
            info.onToggle = &handleMenuToggle;
            menuRegistered_ = pl::modmenu::registerModule(std::move(info));
            if (!menuRegistered_) {
                logDiagnostic("VIA Mod Menu registration failed; native loading continues");
            }
        }

        workerRunning_.store(true, std::memory_order_release);
        thread_ = std::thread([this] { worker(); });
    } catch (const std::exception& e) {
        workerRunning_.store(false, std::memory_order_release);
        g_nativeActive.store(false, std::memory_order_release);
        logDiagnostic(std::string("VIA enable exception: ") + e.what());
        logDiagnostic("VIA enable exception; native loading continues without attachment");
        return false;
    } catch (...) {
        workerRunning_.store(false, std::memory_order_release);
        g_nativeActive.store(false, std::memory_order_release);
        logDiagnostic("VIA enable exception; native loading continues without attachment");
        return false;
    }
    return true;
}

void ViaMod::resetNamePropagationHooks() { // @0x19564
    g_namePropagationActive.store(false);
    detachHook(hooks_[kSetBindingsHook]);
    detachHook(hooks_[kCollectionProducerHook]);
    detachHook(hooks_[kHudBindHook]);
    detachHook(hooks_[kInventoryUpdateHook]);
    g_prevSetBindings = nullptr;
    g_prevCollectionProducer = nullptr;
    g_prevHudBind = nullptr;
    g_prevInventoryUpdate = nullptr;
}

void ViaMod::attachNamePropagation(const Addresses& addresses) { // @0x18004
    if (!addresses.namePropagationReady) return;

    g_applyCustomName = addresses.applyCustomNameAddress != 0
                          ? reinterpret_cast<ApplyCustomNameFn>(addresses.applyCustomNameAddress)
                          : nullptr;
    g_setJsonStringProperty = addresses.setJsonStringPropertyAddress != 0
                              ? reinterpret_cast<SetJsonStringPropertyFn>(addresses.setJsonStringPropertyAddress)
                              : nullptr;
    g_hudStackProbe = addresses.hudStackProbeAddress != 0
                           ? reinterpret_cast<HudStackProbeFn>(addresses.hudStackProbeAddress)
                           : nullptr;
    g_jsonObjectMember = addresses.jsonObjectMember;
    g_jsonValueIsString = addresses.jsonValueIsString;
    g_jsonValueAsCString = addresses.jsonValueAsCString;

    const bool ok =
        attachHook(hooks_[kSetBindingsHook], addresses.setBindingsAddress,
                    reinterpret_cast<void*>(&setBindingsHook),
                    reinterpret_cast<void**>(&g_prevSetBindings)) &&
        attachHook(hooks_[kCollectionProducerHook], addresses.collectionProducerAddress,
                    reinterpret_cast<void*>(&collectionProducerHook),
                    reinterpret_cast<void**>(&g_prevCollectionProducer)) &&
        attachHook(hooks_[kHudBindHook], addresses.hudBindAddress,
                    reinterpret_cast<void*>(&hudBindHook),
                    reinterpret_cast<void**>(&g_prevHudBind)) &&
        attachHook(hooks_[kInventoryUpdateHook], addresses.inventoryUpdateAddress,
                    reinterpret_cast<void*>(&inventoryUpdateHook),
                    reinterpret_cast<void**>(&g_prevInventoryUpdate));

    if (ok) {
        g_namePropagationActive.store(true);
    } else {
        resetNamePropagationHooks();
        logDiagnostic("VIA UI name-propagation hooks failed; baseline icon path remains active");
    }
}

void ViaMod::worker() { // @0x15924
    workerRunning_.store(true, std::memory_order_release);
    struct RunningGuard {
        std::atomic<bool>& running;
        ~RunningGuard() { running.store(false, std::memory_order_release); }
    } runningGuard{workerRunning_};
    g_nativeActive.store(false, std::memory_order_release);
    namespace sig = via::signatures;
    Addresses addresses;

    auto drainDiagnosticsWhileRunning = [&] {
        while (!stopRequested_.load(std::memory_order_acquire)) {
            const char* message = nullptr;
            if (g_diagnostics.pop(message)) {
                logDiagnostic(message);
            } else {
                std::this_thread::sleep_for(10ms);
            }
        }
    };

    try {
        // 1. Wait up to ~60 s for the engine mapping (100 ms polls).
        void* engine = nullptr;
        for (int waitedMs = 0; waitedMs < 60000 && !stopRequested_.load();
             waitedMs += 100) {
            if (engineHandle_ == nullptr) {
                engineHandle_ = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_GLOBAL);
            }
            engine = engineHandle_;
            if (engine != nullptr) break;
            std::this_thread::sleep_for(100ms);
        }
        if (engine == nullptr) {
            if (!stopRequested_.load()) {
                logDiagnostic("VIA engine mapping timeout; hooks were not installed");
            }
            flushDiagnostics();
            return;
        }
        // Do not dlclose engineHandle_: resolved detours can still reference
        // the game image during shutdown and subsequent launcher lifecycle.
        if (stopRequested_.load()) {
            flushDiagnostics();
            return;
        }
        logDiagnostic("VIA engine module loaded; resolving signatures");

        // 2. Core signatures (7). Resolution failure is fatal for this
        //    attach attempt; the block-item icon is the only optional one.
        const std::array<std::string, 7> coreSignatures = {
            sig::kBlob0, sig::kBlob1, sig::kBlob2, sig::kBlob3,
            sig::kBlob4, sig::kBlob5, sig::kBlob6};
        const auto coreResults = pl::memory::resolveSignatures(
            coreSignatures, "libminecraftpe.so");
        addresses.iconGetterAddress = findResolvedAddress(coreResults, sig::kBlob0);
        addresses.renderFrameKeyAddress = findResolvedAddress(coreResults, sig::kBlob1);
        addresses.resourceReadAddress = findResolvedAddress(coreResults, sig::kBlob2);
        addresses.nbtHasTypedTagAddress = findResolvedAddress(coreResults, sig::kBlob3);
        addresses.nbtGetCompoundAddress = findResolvedAddress(coreResults, sig::kBlob4);
        addresses.nbtGetStringAddress = findResolvedAddress(coreResults, sig::kBlob5);
        addresses.blockItemIconAddress = findResolvedAddress(coreResults, sig::kBlob6);

        const bool coreResolved =
            addresses.iconGetterAddress != 0 && addresses.renderFrameKeyAddress != 0 &&
            addresses.resourceReadAddress != 0 && addresses.nbtHasTypedTagAddress != 0 &&
            addresses.nbtGetCompoundAddress != 0 && addresses.nbtGetStringAddress != 0;
        if (!coreResolved ||
            !checkSignaturePrefix(addresses.iconGetterAddress, sig::kMask0, "icon getter") ||
            !checkSignaturePrefix(addresses.renderFrameKeyAddress, sig::kMask1, "render-cache key builder") ||
            !checkSignaturePrefix(addresses.resourceReadAddress, sig::kMask2, "resource read") ||
            !checkSignaturePrefix(addresses.nbtHasTypedTagAddress, sig::kMask3, "typed NBT containment") ||
            !checkSignaturePrefix(addresses.nbtGetCompoundAddress, sig::kMask4, "compound NBT lookup") ||
            !checkSignaturePrefix(addresses.nbtGetStringAddress, sig::kMask5, "string NBT lookup")) {
            logDiagnostic("VIA required signature resolution failed; hooks were not installed");
            flushDiagnostics();
            return;
        }
        logDiagnostic("VIA core signatures resolved");
        if (addresses.blockItemIconAddress != 0 &&
            !checkSignaturePrefix(addresses.blockItemIconAddress, sig::kMask6, "block-item icon getter")) {
            addresses.blockItemIconAddress = 0; // optional: block items stay unchanged
        }

        // 3. ResourcePackManager signatures (2). These are resolved and
        //    read-back-verified; failure only costs the RPM context path.
        {
            const std::array<std::string, 2> rpmSignatures = {sig::kBlob7, sig::kBlob8};
            const auto rpmResults = pl::memory::resolveSignatures(
                rpmSignatures, "libminecraftpe.so");
            addresses.resourcePackManagerCtorAddress = findResolvedAddress(rpmResults, sig::kBlob7);
            addresses.resourcePackManagerSlot2Address = findResolvedAddress(rpmResults, sig::kBlob8);
            bool rpmReady = false;
            if (addresses.resourcePackManagerCtorAddress == 0) {
                logDiagnostic("VIA ResourcePackManager constructor signature unresolved");
            } else if (addresses.resourcePackManagerSlot2Address == 0) {
                logDiagnostic("VIA ResourcePackManager slot 2 signature unresolved");
            } else {
                rpmReady =
                    checkSignaturePrefix(addresses.resourcePackManagerCtorAddress, sig::kMask7,
                                   "ResourcePackManager constructor") &&
                    checkSignaturePrefix(addresses.resourcePackManagerSlot2Address, sig::kMask8,
                                   "ResourcePackManager slot 2 load");
            }
            addresses.resourcePackManagerReady = rpmReady;
            if (!rpmReady) {
                logDiagnostic("VIA ResourcePackManager path unavailable; using resource contexts");
            }
        }

        // 4. UI name-propagation signatures (7) + exported Json helpers.
        {
            const std::array<std::string, 7> uiSignatures = {
                sig::kBlob9, sig::kBlob10, sig::kBlob11, sig::kBlob12,
                sig::kBlob13, sig::kBlob14, sig::kBlob15};
            const auto uiResults = pl::memory::resolveSignatures(
                uiSignatures, "libminecraftpe.so");
            addresses.setBindingsAddress = findResolvedAddress(uiResults, sig::kBlob9);
            addresses.collectionProducerAddress = findResolvedAddress(uiResults, sig::kBlob10);
            addresses.hudBindAddress = findResolvedAddress(uiResults, sig::kBlob11);
            addresses.hudStackProbeAddress = findResolvedAddress(uiResults, sig::kBlob12);
            addresses.inventoryUpdateAddress = findResolvedAddress(uiResults, sig::kBlob13);
            addresses.applyCustomNameAddress = findResolvedAddress(uiResults, sig::kBlob14);
            addresses.setJsonStringPropertyAddress = findResolvedAddress(uiResults, sig::kBlob15);

            void* handle = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_GLOBAL);
            if (handle != nullptr) {
                addresses.jsonObjectMember = reinterpret_cast<JsonObjectMemberFn>(
                    dlsym(handle, "_ZNK4Json5ValueixEPKc"));
                addresses.jsonValueIsString = reinterpret_cast<JsonValueIsStringFn>(
                    dlsym(handle, "_ZNK4Json5Value8isStringEv"));
                addresses.jsonValueAsCString = reinterpret_cast<JsonValueAsCStringFn>(
                    dlsym(handle, "_ZNK4Json5Value9asCStringEv"));
                dlclose(handle);
            }

            const bool signaturesReady =
                addresses.setBindingsAddress != 0 && addresses.collectionProducerAddress != 0 &&
                addresses.hudBindAddress != 0 && addresses.hudStackProbeAddress != 0 &&
                addresses.inventoryUpdateAddress != 0 && addresses.applyCustomNameAddress != 0 &&
                addresses.setJsonStringPropertyAddress != 0;
            bool jsonReady = addresses.jsonObjectMember != nullptr &&
                             addresses.jsonValueIsString != nullptr &&
                             addresses.jsonValueAsCString != nullptr;
            if (jsonReady) {
                // All three helpers must live in the same module image.
                Dl_info memberInfo{}, stringInfo{}, cstringInfo{};
                jsonReady =
                    dladdr(reinterpret_cast<void*>(addresses.jsonObjectMember), &memberInfo) != 0 &&
                    dladdr(reinterpret_cast<void*>(addresses.jsonValueIsString), &stringInfo) != 0 &&
                    dladdr(reinterpret_cast<void*>(addresses.jsonValueAsCString), &cstringInfo) != 0 &&
                    memberInfo.dli_fbase == stringInfo.dli_fbase &&
                    memberInfo.dli_fbase == cstringInfo.dli_fbase;
            }
            bool verified = false;
            if (signaturesReady && jsonReady) {
                verified =
                    checkSignaturePrefix(addresses.setBindingsAddress, sig::kMask9, "renderer-data population") &&
                    checkSignaturePrefix(addresses.collectionProducerAddress, sig::kMask10, "any-collection item producer") &&
                    checkSignaturePrefix(addresses.hudBindAddress, sig::kMask11, "HUD collection bind") &&
                    checkSignaturePrefix(addresses.hudStackProbeAddress, sig::kMask12, "HUD visual-stack lookup") &&
                    checkSignaturePrefix(addresses.inventoryUpdateAddress, sig::kMask13, "stationary item update") &&
                    checkSignaturePrefix(addresses.applyCustomNameAddress, sig::kMask14, "renderer-only custom-name setter") &&
                    checkSignaturePrefix(addresses.setJsonStringPropertyAddress, sig::kMask15, "UI string-property writer");
            }
            addresses.namePropagationReady = signaturesReady && jsonReady && verified;
            if (!signaturesReady) {
                logDiagnostic("VIA UI name-propagation signatures unresolved");
            }
            if (!jsonReady) {
                logDiagnostic("VIA exported JSON name-property routines unresolved");
            }
            if (!addresses.namePropagationReady) {
                logDiagnostic("VIA UI name propagation unavailable; baseline icon path remains active");
            }
        }

        // 5. Publish the NBT helpers, then install the resource hook.
        g_nbtHasTypedTag = reinterpret_cast<NbtHasTypedTagFn>(addresses.nbtHasTypedTagAddress);
        g_nbtGetCompound = reinterpret_cast<NbtGetCompoundFn>(addresses.nbtGetCompoundAddress);
        g_nbtGetString = reinterpret_cast<NbtGetStringFn>(addresses.nbtGetStringAddress);

        if (!attachHook(hooks_[kResourceReadHook], addresses.resourceReadAddress,
                         reinterpret_cast<void*>(&resourceReadHook),
                         reinterpret_cast<void**>(&g_prevResourceRead))) {
            detachHook(hooks_[kResourceReadHook]);
            g_prevResourceRead = nullptr;
            logDiagnostic("VIA resource hook installation failed; no render hook was attempted");
            flushDiagnostics();
            return;
        }
        g_resourceActive.store(true);

        // Brief settle delay (poll the stop flag for ~5 s
        // before touching the render hooks).
        for (int i = 0; i < 50 && !stopRequested_.load(); ++i) {
            std::this_thread::sleep_for(100ms);
        }
        if (stopRequested_.load()) {
            flushDiagnostics();
            return;
        }

        // 6. Icon getter + render-cache key hooks (both required).
        const bool iconOk = attachHook(
            hooks_[kIconHook], addresses.iconGetterAddress,
            reinterpret_cast<void*>(&iconGetterHook),
            reinterpret_cast<void**>(&g_prevIconGetter));
        const bool keyOk = iconOk && attachHook(
            hooks_[kRenderFrameKeyHook], addresses.renderFrameKeyAddress,
            reinterpret_cast<void*>(&renderFrameKeyHook),
            reinterpret_cast<void**>(&g_prevRenderFrameKey));
        if (!keyOk) {
            detachHook(hooks_[kIconHook]);
            detachHook(hooks_[kRenderFrameKeyHook]);
            detachHook(hooks_[kResourceReadHook]);
            g_prevIconGetter = nullptr;
            g_prevRenderFrameKey = nullptr;
            g_prevBlockItemIcon = nullptr;
            g_prevResourceRead = nullptr;
            g_resourceActive.store(false);
            g_blockItemActive.store(false);
            logDiagnostic("VIA required icon/render-cache hooks failed; overrides were not activated");
            flushDiagnostics();
            return;
        }

        // 7. Block-item icon hook (optional).
        if (addresses.blockItemIconAddress == 0) {
            logDiagnostic("VIA block-item icon signature unresolved; block items remain unchanged");
        } else if (attachHook(hooks_[kBlockItemHook], addresses.blockItemIconAddress,
                               reinterpret_cast<void*>(&blockItemIconHook),
                               reinterpret_cast<void**>(&g_prevBlockItemIcon))) {
            g_blockItemActive.store(true);
        } else {
            detachHook(hooks_[kBlockItemHook]);
            g_prevBlockItemIcon = nullptr;
            logDiagnostic("VIA block-item icon hook failed; block items remain unchanged");
        }
        g_getterActive.store(true);

        // 8. Optional UI name-propagation hooks.
        attachNamePropagation(addresses);
        logDiagnostic("VIA item appearance hooks installed");

        // 9. Drain the error ring until shutdown.
        g_nativeActive.store(true, std::memory_order_release);
        drainDiagnosticsWhileRunning();
        g_nativeActive.store(false, std::memory_order_release);
    } catch (const std::exception& e) {
        logDiagnostic(std::string("VIA attachment exception: ") + e.what());
    } catch (...) {
        logDiagnostic("VIA unknown attachment exception");
    }

    // Flush whatever diagnostics are still queued.
    flushDiagnostics();
}

void ViaMod::shutdown() { // @0x19834
    // Clear the override flag before stopping the worker and removing hooks.
    g_enabled.store(false, std::memory_order_release);
    stopRequested_.store(true, std::memory_order_release);
    g_nativeActive.store(false, std::memory_order_release);
    g_getterActive.store(false, std::memory_order_release);
    g_blockItemActive.store(false, std::memory_order_release);
    g_namePropagationActive.store(false, std::memory_order_release);
    g_resourceActive.store(false, std::memory_order_release);
    g_atlasReady.store(false, std::memory_order_release);

    if (thread_.joinable()) thread_.join();
    workerRunning_.store(false, std::memory_order_release);

    detachHook(hooks_[kResourceReadHook]);
    detachHook(hooks_[kIconHook]);
    detachHook(hooks_[kBlockItemHook]);
    detachHook(hooks_[kRenderFrameKeyHook]);
    resetNamePropagationHooks();

    installEmptyRules();
    flushDiagnostics();

    if (menuRegistered_) {
        pl::modmenu::unregisterModule("via.main");
        menuRegistered_ = false;
    }
}

} // namespace

// Xelo's inbuilt-module toggle uses this small bridge. The PL registration
// below remains available to a PL loader as well.
namespace via::bridge {

bool load(const std::string& configDir) {
    return ViaMod::instance().load(configDir);
}

bool enable() {
    return ViaMod::instance().enable();
}

bool disable() {
    ViaMod::instance().shutdown();
    return true;
}

} // namespace via::bridge

// ---------------------------------------------------------------------------
// Loader registration. PLGetModRegistration @0x13400 is the PL-facing
// export; the real PL SDK provides the Registration struct and the
// detail::load<T>/enable<T>/disable<T>/unload<T> adaptors used here.
// disable and unload both simply run shutdown() and report success.
// ---------------------------------------------------------------------------
namespace pl::mod {

std::string ModContext::configDir() const {
    return (std::filesystem::path(baseDir_) / "config").string();
}

} // namespace pl::mod

namespace pl::mod::detail {
bool loadVia(void* self, pl::mod::ModContext& context) {
    (void)self;
    return ViaMod::instance().load(context);
}
bool enableVia(void* self, pl::mod::ModContext& context) {
    (void)self;
    (void)context;
    return ViaMod::instance().enable();
}
bool disableVia(void* self, pl::mod::ModContext& context) {
    (void)self;
    (void)context;
    ViaMod::instance().shutdown();
    return true;
}
} // namespace pl::mod::detail

struct PLModRegistration {
    bool (*load)(void*, pl::mod::ModContext&);
    bool (*enable)(void*, pl::mod::ModContext&);
    bool (*disable)(void*, pl::mod::ModContext&);
    bool (*unload)(void*, pl::mod::ModContext&);
};

extern "C" __attribute__((visibility("default"))) PLModRegistration*
PLGetModRegistration() {
    static PLModRegistration registration{
        &pl::mod::detail::loadVia,
        &pl::mod::detail::enableVia,
        &pl::mod::detail::disableVia,
        &pl::mod::detail::disableVia,
    };
    return &registration;
}
