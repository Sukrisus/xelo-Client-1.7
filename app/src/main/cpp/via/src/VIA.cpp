// Xelo's inbuilt CIT item-appearance module.
//
// The public library/JNI names are retained for compatibility with Xelo, but
// the implementation is deliberately limited to CIT item textures and
// custom-name predicates. CTM, Java block models, terrain rendering, and
// Java&Coffee pack conversion are not part of this module.

#include "CitPack.h"
#include "CitRuntime.h"
#include "CitSignatures.hpp"
#include "ViaBridge.hpp"

#include <pl/pl.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <link.h>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace {

using namespace std::chrono_literals;
namespace fs = std::filesystem;

std::string g_configFile;
std::string g_runtimeFile;
std::mutex g_configMutex;
std::mutex g_runtimeMutex;
std::atomic<bool> g_enabled{true};
std::atomic<bool> g_nativeActive{false};
std::atomic<bool> g_resourceActive{false};
std::atomic<bool> g_getterActive{false};
std::atomic<bool> g_namePropagationActive{false};

struct DiagnosticQueue {
    struct Slot {
        std::atomic<bool> ready{false};
        char text[256]{};
    };
    void push(const char* message) {
        if (!message) return;
        const std::uint32_t index = write_.fetch_add(1, std::memory_order_relaxed);
        Slot& slot = slots_[index % slots_.size()];
        std::strncpy(slot.text, message, sizeof(slot.text) - 1);
        slot.text[sizeof(slot.text) - 1] = '\0';
        slot.ready.store(true, std::memory_order_release);
    }
    bool pop(const char*& message) {
        const std::uint32_t read = read_.load(std::memory_order_relaxed);
        const std::uint32_t write = write_.load(std::memory_order_relaxed);
        if (read == write) return false;
        Slot& slot = slots_[read % slots_.size()];
        if (!slot.ready.load(std::memory_order_acquire)) return false;
        message = slot.text;
        slot.ready.store(false, std::memory_order_relaxed);
        read_.store(read + 1, std::memory_order_relaxed);
        return true;
    }
private:
    std::array<Slot, 96> slots_{};
    std::atomic<std::uint32_t> write_{0};
    std::atomic<std::uint32_t> read_{0};
};
DiagnosticQueue g_diagnostics;

void logDiagnostic(const char* message) {
    if (!message) return;
    std::lock_guard lock(g_runtimeMutex);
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
void queueDiagnostic(const std::string& message) { g_diagnostics.push(message.c_str()); }
void flushDiagnostics() {
    const char* message = nullptr;
    while (g_diagnostics.pop(message)) logDiagnostic(message);
}

struct HookRecord {
    void* target = nullptr;
    void* detour = nullptr;
    bool active = false;
};

bool attachHook(HookRecord& record, std::uintptr_t target, void* detour, void** originalOut) {
    if (target == 0 || detour == nullptr || originalOut == nullptr) return false;
    if (record.active) {
        pl::memory::unhook(record.target, record.detour);
        record = {};
    }
    void* original = nullptr;
    const int status = pl::memory::hook(reinterpret_cast<void*>(target), detour, &original,
                                        pl::memory::HookPriority::Normal);
    if (status != 0 || original == nullptr) return false;
    *originalOut = original;
    record = {reinterpret_cast<void*>(target), detour, true};
    return true;
}

void detachHook(HookRecord& record) {
    if (record.active) pl::memory::unhook(record.target, record.detour);
    record = {};
}

// ---------------------------------------------------------------------------
// Active-pack snapshot and reloads. The snapshot is immutable while a resource
// thread is reading it; replacement happens under a short mutex critical section.
// ---------------------------------------------------------------------------
std::mutex g_packStateMutex;
std::mutex g_packReloadMutex;
citpack::LoadResult g_packState;
std::string g_gameFilesDir;
std::string g_lastFingerprint;
bool g_packLoaded = false;

void reloadPacks(bool force) {
    std::string directory;
    {
        std::lock_guard lock(g_packReloadMutex);
        directory = g_gameFilesDir;
    }
    if (directory.empty()) return;
    const std::string currentFingerprint = citpack::fingerprint(directory);
    citpack::LoadResult loaded;
    std::vector<Ts::cit::Rule> rules;
    bool loadedOk = false;
    std::string loadedError;
    std::size_t ruleCount = 0;
    std::size_t textureCount = 0;
    std::vector<std::string> diagnostics;
    {
        std::lock_guard lock(g_packReloadMutex);
        if (!force && g_packLoaded && currentFingerprint == g_lastFingerprint) return;
        loaded = citpack::loadActivePacks(directory);
        loadedOk = loaded.ok;
        loadedError = loaded.error;
        ruleCount = loaded.rules.size();
        textureCount = loaded.textures.size();
        diagnostics = loaded.diagnostics;
        rules = loaded.rules;
        g_lastFingerprint = currentFingerprint;
        g_packLoaded = loadedOk;
    }
    {
        std::lock_guard lock(g_packStateMutex);
        g_packState = std::move(loaded);
    }
    jc::runtime::loadCitRules(std::move(rules));
    if (!loadedOk) {
        queueDiagnostic("CIT pack load failed: " + loadedError);
        return;
    }
    queueDiagnostic("CIT loaded " + std::to_string(ruleCount) +
                    " item rule(s) and " + std::to_string(textureCount) + " texture(s)");
    for (const std::string& diagnostic : diagnostics) {
        queueDiagnostic("CIT pack: " + diagnostic);
    }
}

bool citTextureReader(void*, std::string_view path, std::string& output) {
    // item_texture.json is the reload boundary used by Bedrock when a pack is
    // applied. Check its metadata before the atlas is injected below.
    if (path == "textures/item_texture.json") {
        reloadPacks(false);
        return false;
    }
    std::lock_guard lock(g_packStateMutex);
    const auto bytes = citpack::findTexture(g_packState.textures, path);
    if (!bytes) return false;
    output = std::move(*bytes);
    return true;
}

// ---------------------------------------------------------------------------
// Build-profile selection for the few signatures that changed in 1.26.71.
// Core item hooks are signature-gated even when the build ID is unknown.
// ---------------------------------------------------------------------------
enum class GameProfile { Unknown, Legacy2670, Modern2671 };

GameProfile detectGameProfile() {
    std::array<std::uint8_t, 20> buildId{};
    bool found = false;
#if defined(__linux__) || defined(__ANDROID__)
    struct Context {
        std::array<std::uint8_t, 20>* id;
        bool* found;
    } context{&buildId, &found};
    dl_iterate_phdr([](dl_phdr_info* info, std::size_t, void* raw) -> int {
        auto* ctx = static_cast<Context*>(raw);
        if (!info || !info->dlpi_name || !info->dlpi_phdr ||
            std::string_view(info->dlpi_name).find("libminecraftpe.so") == std::string_view::npos) {
            return 0;
        }
        for (int i = 0; i < info->dlpi_phnum; ++i) {
            const auto& ph = info->dlpi_phdr[i];
            if (ph.p_type != PT_NOTE || ph.p_memsz < 12) continue;
            const auto* p = reinterpret_cast<const std::uint8_t*>(
                static_cast<std::uintptr_t>(info->dlpi_addr) + ph.p_vaddr);
            std::uint64_t remaining = ph.p_memsz;
            while (remaining >= 12) {
                std::uint32_t nameSize = 0, descSize = 0, type = 0;
                std::memcpy(&nameSize, p, sizeof(nameSize));
                std::memcpy(&descSize, p + 4, sizeof(descSize));
                std::memcpy(&type, p + 8, sizeof(type));
                const std::uint64_t nameAligned = (static_cast<std::uint64_t>(nameSize) + 3u) & ~3ull;
                const std::uint64_t descAligned = (static_cast<std::uint64_t>(descSize) + 3u) & ~3ull;
                if (nameAligned > remaining - 12 || descAligned > remaining - 12 - nameAligned) break;
                const auto* name = p + 12;
                if (type == NT_GNU_BUILD_ID && nameSize == 4 && descSize == 20 &&
                    name[0] == 'G' && name[1] == 'N' && name[2] == 'U' && name[3] == 0) {
                    std::memcpy(ctx->id->data(), name + nameAligned, 20);
                    *ctx->found = true;
                    return 1;
                }
                const std::uint64_t step = 12 + nameAligned + descAligned;
                p += step;
                remaining -= step;
            }
        }
        return 0;
    }, &context);
#endif
    if (!found) return GameProfile::Unknown;
    constexpr std::array<std::uint8_t, 20> legacy{
        0xc4, 0x9c, 0xfa, 0x3e, 0x05, 0x86, 0x91, 0x04, 0xc8, 0x91,
        0x54, 0x06, 0xb8, 0x86, 0x59, 0x45, 0xb9, 0xd9, 0xc8, 0xa7};
    constexpr std::array<std::uint8_t, 20> modern{
        0xfe, 0x42, 0xaf, 0x05, 0x77, 0x97, 0x17, 0x40, 0xc9, 0x2f,
        0xf1, 0x8c, 0xd3, 0x29, 0x78, 0xef, 0x42, 0x87, 0xd8, 0x24};
    if (buildId == legacy) return GameProfile::Legacy2670;
    if (buildId == modern) return GameProfile::Modern2671;
    return GameProfile::Unknown;
}

struct Addresses {
    std::uintptr_t iconGetter = 0;
    std::uintptr_t renderFrameKey = 0;
    std::uintptr_t resourceRead = 0;
    std::uintptr_t containsTyped = 0;
    std::uintptr_t getCompound = 0;
    std::uintptr_t getString = 0;
    std::uintptr_t getShort = 0;
    std::uintptr_t getInt = 0;
    std::uintptr_t getList = 0;
    std::uintptr_t listSize = 0;
    std::uintptr_t listGetCompound = 0;
    std::uintptr_t listGetString = 0;
    std::uintptr_t citSetBindings = 0;
    std::uintptr_t citCollectionProducer = 0;
    std::uintptr_t citInventoryUpdate = 0;
    std::uintptr_t citSetCustomName = 0;
    std::uintptr_t citPropertyStringSet = 0;
    std::uintptr_t citHudBind = 0;
    std::uintptr_t citHudVisualStack = 0;
    jc::runtime::EngineFns::CitJsonMemberFn jsonMember = nullptr;
    jc::runtime::EngineFns::CitJsonIsStringFn jsonIsString = nullptr;
    jc::runtime::EngineFns::CitJsonAsCStringFn jsonAsCString = nullptr;
};

std::uintptr_t resolveOne(const char* pattern) {
    const std::array<std::string, 1> patterns{pattern};
    const auto result = pl::memory::resolveSignatures(patterns, "libminecraftpe.so");
    const auto it = result.find(patterns.front());
    return it == result.end() ? 0 : it->second;
}

std::uintptr_t resolveAlternate(const char* legacy, const char* modern,
                                GameProfile profile, const char* label) {
    const std::uintptr_t legacyAddress = resolveOne(legacy);
    const std::uintptr_t modernAddress = resolveOne(modern);
    if (legacyAddress != 0 && modernAddress != 0) {
        if (profile == GameProfile::Legacy2670) return legacyAddress;
        if (profile == GameProfile::Modern2671) return modernAddress;
        queueDiagnostic(std::string("CIT ambiguous alternate signature: ") + label);
        return 0;
    }
    return legacyAddress != 0 ? legacyAddress : modernAddress;
}

Addresses resolveAddresses(GameProfile profile) {
    namespace sig = cit::signatures;
    const std::vector<std::string> patterns{
        sig::iconGetter, sig::renderFrameKey, sig::resourceRead, sig::containsTyped,
        sig::getCompound, sig::getString, sig::getShort, sig::getInt, sig::getList,
        sig::listSize, sig::listGetCompound, sig::citCollectionProducer,
        sig::citInventoryUpdate, sig::citSetCustomName, sig::citHudBind,
        sig::citHudVisualStack};
    const auto hits = pl::memory::resolveSignatures(patterns, "libminecraftpe.so");
    auto get = [&](const char* pattern) -> std::uintptr_t {
        const auto it = hits.find(pattern);
        return it == hits.end() ? 0 : it->second;
    };
    Addresses a;
    a.iconGetter = get(sig::iconGetter);
    a.renderFrameKey = get(sig::renderFrameKey);
    a.resourceRead = get(sig::resourceRead);
    a.containsTyped = get(sig::containsTyped);
    a.getCompound = get(sig::getCompound);
    a.getString = get(sig::getString);
    a.getShort = get(sig::getShort);
    a.getInt = get(sig::getInt);
    a.getList = get(sig::getList);
    a.listSize = get(sig::listSize);
    a.listGetCompound = get(sig::listGetCompound);
    a.citCollectionProducer = get(sig::citCollectionProducer);
    a.citInventoryUpdate = get(sig::citInventoryUpdate);
    a.citSetCustomName = get(sig::citSetCustomName);
    a.citHudBind = get(sig::citHudBind);
    a.citHudVisualStack = get(sig::citHudVisualStack);
    a.listGetString = resolveAlternate(sig::listGetString, sig::listGetString2671,
                                       profile, "listGetString");
    a.citSetBindings = resolveAlternate(sig::citSetBindings, sig::citSetBindings2671,
                                        profile, "citSetBindings");
    a.citPropertyStringSet = resolveAlternate(sig::citPropertyStringSet,
                                               sig::citPropertyStringSet2671,
                                               profile, "citPropertyStringSet");

    void* jsonHandle = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_NOLOAD);
    if (jsonHandle != nullptr) {
        a.jsonMember = reinterpret_cast<jc::runtime::EngineFns::CitJsonMemberFn>(
            dlsym(jsonHandle, "_ZNK4Json5ValueixEPKc"));
        a.jsonIsString = reinterpret_cast<jc::runtime::EngineFns::CitJsonIsStringFn>(
            dlsym(jsonHandle, "_ZNK4Json5Value8isStringEv"));
        a.jsonAsCString = reinterpret_cast<jc::runtime::EngineFns::CitJsonAsCStringFn>(
            dlsym(jsonHandle, "_ZNK4Json5Value9asCStringEv"));
        dlclose(jsonHandle);
    }
    return a;
}

jc::runtime::EngineFns makeEngineFns(const Addresses& a) {
    jc::runtime::EngineFns fns;
    fns.origIconGetter = reinterpret_cast<jc::runtime::EngineFns::IconGetterFn>(a.iconGetter);
    fns.origRenderFrameKey = reinterpret_cast<jc::runtime::EngineFns::RenderFrameKeyFn>(a.renderFrameKey);
    fns.origResourceRead = reinterpret_cast<jc::runtime::EngineFns::ResourceReadFn>(a.resourceRead);
    fns.containsTyped = reinterpret_cast<jc::runtime::EngineFns::ContainsTypedFn>(a.containsTyped);
    fns.getCompound = reinterpret_cast<jc::runtime::EngineFns::GetCompoundFn>(a.getCompound);
    fns.getString = reinterpret_cast<jc::runtime::EngineFns::GetStringFn>(a.getString);
    fns.getShort = reinterpret_cast<jc::runtime::EngineFns::GetShortFn>(a.getShort);
    fns.getInt = reinterpret_cast<jc::runtime::EngineFns::GetIntFn>(a.getInt);
    fns.getList = reinterpret_cast<jc::runtime::EngineFns::GetListFn>(a.getList);
    fns.listSize = reinterpret_cast<jc::runtime::EngineFns::ListSizeFn>(a.listSize);
    fns.listGetCompound = reinterpret_cast<jc::runtime::EngineFns::ListGetCompoundFn>(a.listGetCompound);
    fns.listGetString = reinterpret_cast<jc::runtime::EngineFns::ListGetStringFn>(a.listGetString);
    fns.origCitSetBindings = reinterpret_cast<jc::runtime::EngineFns::CitSetBindingsFn>(a.citSetBindings);
    fns.origCitCollectionProducer = reinterpret_cast<jc::runtime::EngineFns::CitCollectionProducerFn>(a.citCollectionProducer);
    fns.origCitInventoryUpdate = reinterpret_cast<jc::runtime::EngineFns::CitInventoryUpdateFn>(a.citInventoryUpdate);
    fns.citSetCustomName = reinterpret_cast<jc::runtime::EngineFns::CitSetCustomNameFn>(a.citSetCustomName);
    fns.citPropertyStringSet = reinterpret_cast<jc::runtime::EngineFns::CitPropertyStringSetFn>(a.citPropertyStringSet);
    fns.origCitHudBind = reinterpret_cast<jc::runtime::EngineFns::CitHudBindFn>(a.citHudBind);
    fns.citHudVisualStack = reinterpret_cast<jc::runtime::EngineFns::CitHudVisualStackFn>(a.citHudVisualStack);
    fns.citJsonMember = a.jsonMember;
    fns.citJsonIsString = a.jsonIsString;
    fns.citJsonAsCString = a.jsonAsCString;
    return fns;
}

void persistConfigLocked() {
    const nlohmann::json config{{"version", 1}, {"enabled", g_enabled.load()}};
    const std::string temporary = g_configFile + ".tmp";
    {
        std::ofstream out(temporary, std::ios::trunc);
        if (!out) {
            logDiagnostic("CIT config save failed: " + temporary);
            return;
        }
        out << config.dump(2) << '\n';
    }
    std::error_code ec;
    fs::rename(temporary, g_configFile, ec);
    if (ec) {
        logDiagnostic("CIT config save failed: " + ec.message());
        fs::remove(temporary, ec);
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
    void detachAllHooks();
    void resetNamePropagationHooks();

    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> workerRunning_{false};
    std::thread thread_;
    void* engineHandle_ = nullptr;
    bool menuRegistered_ = false;

    enum HookSlot : std::size_t {
        kResourceHook = 0,
        kIconHook,
        kRenderFrameKeyHook,
        kSetBindingsHook,
        kCollectionProducerHook,
        kHudBindHook,
        kInventoryUpdateHook,
        kCount
    };
    std::array<HookRecord, kCount> hooks_{};
};

void ViaMod::resetNamePropagationHooks() {
    g_namePropagationActive.store(false, std::memory_order_release);
    detachHook(hooks_[kSetBindingsHook]);
    detachHook(hooks_[kCollectionProducerHook]);
    detachHook(hooks_[kHudBindHook]);
    detachHook(hooks_[kInventoryUpdateHook]);
}

void ViaMod::detachAllHooks() {
    resetNamePropagationHooks();
    detachHook(hooks_[kResourceHook]);
    detachHook(hooks_[kIconHook]);
    detachHook(hooks_[kRenderFrameKeyHook]);
    g_resourceActive.store(false, std::memory_order_release);
    g_getterActive.store(false, std::memory_order_release);
}

bool ViaMod::load(const std::string& configDir) {
    try {
        jc::runtime::setCitEnabled(false);
        if (configDir.empty()) {
            logDiagnostic("CIT config directory unavailable; native loading refused");
            jc::runtime::loadCitRules({});
            return false;
        }
        g_configFile = configDir + "/config.json";
        g_runtimeFile = configDir + "/logs/runtime.error";
        {
            std::lock_guard lock(g_packReloadMutex);
            g_gameFilesDir = fs::path(configDir).parent_path().string();
            g_packLoaded = false;
            g_lastFingerprint.clear();
        }
        std::error_code ec;
        fs::create_directories(configDir + "/logs", ec);
        if (ec) logDiagnostic("CIT could not create the runtime error directory");
        {
            std::ofstream out(g_runtimeFile, std::ios::trunc);
            if (!out) logDiagnostic("CIT could not initialize runtime.error");
        }
        logDiagnostic("CIT config directory: " + configDir);
        logDiagnostic("CIT game files directory: " + g_gameFilesDir);

        bool saveDefaults = false;
        {
            std::lock_guard lock(g_configMutex);
            std::ifstream in(g_configFile);
            if (!in) {
                saveDefaults = true;
            } else {
                const std::string text{std::istreambuf_iterator<char>(in),
                                       std::istreambuf_iterator<char>()};
                if (text.size() > 64 * 1024) {
                    logDiagnostic("CIT config exceeds 64 KiB; using defaults without overwriting it");
                } else {
                    try {
                        const auto root = nlohmann::json::parse(text);
                        if (!root.is_object()) {
                            logDiagnostic("CIT config root is not an object; using defaults");
                        } else {
                            if (root.contains("enabled") && root["enabled"].is_boolean()) {
                                g_enabled.store(root["enabled"].get<bool>());
                            }
                        }
                    } catch (const std::exception& e) {
                        logDiagnostic(std::string("CIT config parse failed; using defaults: ") + e.what());
                    }
                }
            }
            if (saveDefaults) persistConfigLocked();
        }
        jc::runtime::loadCitRules({});
    } catch (const std::exception& e) {
        logDiagnostic(std::string("CIT load exception: ") + e.what());
    } catch (...) {
        logDiagnostic("CIT unknown load exception");
    }
    return true;
}

bool ViaMod::load(pl::mod::ModContext& context) {
    return load(context.configDir());
}

bool ViaMod::enable() {
    try {
        if (thread_.joinable()) {
            if (workerRunning_.load(std::memory_order_acquire) &&
                !stopRequested_.load(std::memory_order_acquire)) {
                g_enabled.store(true, std::memory_order_release);
                return true;
            }
            thread_.join();
        }
        jc::runtime::loadCitRules({});
        g_enabled.store(true, std::memory_order_release);
        jc::runtime::setCitEnabled(true);
        stopRequested_.store(false, std::memory_order_release);
        g_nativeActive.store(false, std::memory_order_release);
        if (!menuRegistered_) {
            pl::modmenu::ModuleInfo info;
            info.id = "via.main";
            info.title = "CIT Item Appearances";
            info.description = "CIT item textures and custom-name predicates from active resource packs.";
            info.onToggle = [](std::string_view name, bool enabled) {
                if (name != "via.main") return;
                g_enabled.store(enabled, std::memory_order_release);
                {
                    std::lock_guard lock(g_configMutex);
                    persistConfigLocked();
                }
                if (!enabled) {
                    via::bridge::disable();
                } else {
                    via::bridge::enable();
                }
            };
            menuRegistered_ = pl::modmenu::registerModule(std::move(info));
        }
        workerRunning_.store(true, std::memory_order_release);
        thread_ = std::thread([this] { worker(); });
    } catch (const std::exception& e) {
        workerRunning_.store(false, std::memory_order_release);
        logDiagnostic(std::string("CIT enable exception: ") + e.what());
        return false;
    } catch (...) {
        workerRunning_.store(false, std::memory_order_release);
        logDiagnostic("CIT enable exception; native loading continues without attachment");
        return false;
    }
    return true;
}

void ViaMod::worker() {
    workerRunning_.store(true, std::memory_order_release);
    struct RunningGuard {
        std::atomic<bool>& running;
        ~RunningGuard() { running.store(false, std::memory_order_release); }
    } runningGuard{workerRunning_};
    g_nativeActive.store(false, std::memory_order_release);
    try {
        void* engine = nullptr;
        for (int waited = 0; waited < 60000 && !stopRequested_.load(); waited += 100) {
            if (engineHandle_ == nullptr) {
                engineHandle_ = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_GLOBAL);
            }
            engine = engineHandle_;
            if (engine != nullptr) break;
            std::this_thread::sleep_for(100ms);
        }
        if (engine == nullptr || stopRequested_.load()) {
            jc::runtime::setCitEnabled(false);
            logDiagnostic("CIT libminecraftpe.so unavailable; item hooks were not installed");
            flushDiagnostics();
            return;
        }

        reloadPacks(true);
        const GameProfile profile = detectGameProfile();
        const Addresses addresses = resolveAddresses(profile);
        const std::array<std::uintptr_t, 6> coreAddresses{
            addresses.iconGetter, addresses.renderFrameKey, addresses.resourceRead,
            addresses.containsTyped, addresses.getCompound, addresses.getString};
        bool distinctCoreAddresses = true;
        for (std::size_t i = 0; i < coreAddresses.size(); ++i) {
            if (coreAddresses[i] == 0) distinctCoreAddresses = false;
            for (std::size_t j = i + 1; j < coreAddresses.size(); ++j) {
                if (coreAddresses[i] == coreAddresses[j]) distinctCoreAddresses = false;
            }
        }
        const bool coreReady = profile != GameProfile::Unknown && distinctCoreAddresses;
        if (!coreReady) {
            jc::runtime::setCitEnabled(false);
            if (profile == GameProfile::Unknown) {
                logDiagnostic("CIT unsupported or unreadable game build ID; vanilla rendering remains active");
            } else {
                logDiagnostic("CIT required item signatures unresolved or ambiguous; vanilla rendering remains active");
            }
            flushDiagnostics();
            return;
        }

        jc::runtime::configureCitFunctions(makeEngineFns(addresses));
        jc::runtime::configureCitTextureReader(&citTextureReader, nullptr);
        const bool resourceOk = attachHook(
            hooks_[kResourceHook], addresses.resourceRead,
            reinterpret_cast<void*>(&jc::runtime::hkResourceRead),
            jc::runtime::origResourceReadSlot());
        const bool iconOk = resourceOk && attachHook(
            hooks_[kIconHook], addresses.iconGetter,
            reinterpret_cast<void*>(&jc::runtime::hkIconGetter),
            jc::runtime::origIconGetterSlot());
        const bool keyOk = iconOk && attachHook(
            hooks_[kRenderFrameKeyHook], addresses.renderFrameKey,
            reinterpret_cast<void*>(&jc::runtime::hkRenderFrameKey),
            jc::runtime::origRenderFrameKeySlot());
        if (!keyOk) {
            detachAllHooks();
            jc::runtime::setCitEnabled(false);
            jc::runtime::configureCitFunctions({});
            jc::runtime::configureCitTextureReader(nullptr, nullptr);
            logDiagnostic("CIT required item hooks failed; vanilla rendering remains active");
            flushDiagnostics();
            return;
        }
        g_resourceActive.store(true, std::memory_order_release);
        g_getterActive.store(true, std::memory_order_release);

        const bool nameTransportReady = addresses.citSetBindings != 0 &&
            addresses.citCollectionProducer != 0 && addresses.citInventoryUpdate != 0 &&
            addresses.citSetCustomName != 0 && addresses.citPropertyStringSet != 0 &&
            addresses.citHudBind != 0 && addresses.citHudVisualStack != 0 &&
            addresses.jsonMember != nullptr && addresses.jsonIsString != nullptr &&
            addresses.jsonAsCString != nullptr;
        if (nameTransportReady) {
            const bool namesOk =
                attachHook(hooks_[kSetBindingsHook], addresses.citSetBindings,
                           reinterpret_cast<void*>(&jc::runtime::hkCitSetBindings),
                           jc::runtime::origCitSetBindingsSlot()) &&
                attachHook(hooks_[kCollectionProducerHook], addresses.citCollectionProducer,
                           reinterpret_cast<void*>(&jc::runtime::hkCitCollectionProducer),
                           jc::runtime::origCitCollectionProducerSlot()) &&
                attachHook(hooks_[kHudBindHook], addresses.citHudBind,
                           reinterpret_cast<void*>(&jc::runtime::hkCitHudBind),
                           jc::runtime::origCitHudBindSlot()) &&
                attachHook(hooks_[kInventoryUpdateHook], addresses.citInventoryUpdate,
                           reinterpret_cast<void*>(&jc::runtime::hkCitInventoryUpdate),
                           jc::runtime::origCitInventoryUpdateSlot());
            if (namesOk) {
                g_namePropagationActive.store(true, std::memory_order_release);
            } else {
                resetNamePropagationHooks();
                logDiagnostic("CIT name-transport hooks failed; baseline item-icon path remains active");
            }
        } else {
            logDiagnostic("CIT optional name-transport signatures unavailable; baseline item-icon path remains active");
        }

        logDiagnostic("CIT item appearance hooks installed");
        g_nativeActive.store(true, std::memory_order_release);
        while (!stopRequested_.load(std::memory_order_acquire)) {
            const char* message = nullptr;
            if (g_diagnostics.pop(message)) {
                logDiagnostic(message);
            } else {
                std::this_thread::sleep_for(10ms);
            }
        }
        g_nativeActive.store(false, std::memory_order_release);
    } catch (const std::exception& e) {
        logDiagnostic(std::string("CIT attachment exception: ") + e.what());
    } catch (...) {
        logDiagnostic("CIT unknown attachment exception");
    }
    detachAllHooks();
    jc::runtime::setCitEnabled(false);
    jc::runtime::configureCitFunctions({});
    jc::runtime::configureCitTextureReader(nullptr, nullptr);
    flushDiagnostics();
}

void ViaMod::shutdown() {
    g_enabled.store(false, std::memory_order_release);
    jc::runtime::setCitEnabled(false);
    stopRequested_.store(true, std::memory_order_release);
    // Clear rules first so any already-running detour returns the original
    // icon/key immediately, before the worker is joined.
    jc::runtime::loadCitRules({});
    g_nativeActive.store(false, std::memory_order_release);
    if (thread_.joinable()) thread_.join();
    workerRunning_.store(false, std::memory_order_release);
    detachAllHooks();
    jc::runtime::configureCitFunctions({});
    jc::runtime::configureCitTextureReader(nullptr, nullptr);
    {
        std::lock_guard lock(g_packStateMutex);
        g_packState = citpack::LoadResult{};
    }
    {
        std::lock_guard lock(g_packReloadMutex);
        g_packLoaded = false;
        g_lastFingerprint.clear();
    }
    flushDiagnostics();
    if (menuRegistered_) {
        pl::modmenu::unregisterModule("via.main");
        menuRegistered_ = false;
    }
}

}  // namespace

namespace via::bridge {
bool load(const std::string& configDir) { return ViaMod::instance().load(configDir); }
bool enable() { return ViaMod::instance().enable(); }
bool disable() {
    ViaMod::instance().shutdown();
    return true;
}
}  // namespace via::bridge

namespace pl::mod {
std::string ModContext::configDir() const {
    return (fs::path(baseDir_) / "config").string();
}
}  // namespace pl::mod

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
}  // namespace pl::mod::detail

struct PLModRegistration {
    bool (*load)(void*, pl::mod::ModContext&);
    bool (*enable)(void*, pl::mod::ModContext&);
    bool (*disable)(void*, pl::mod::ModContext&);
    bool (*unload)(void*, pl::mod::ModContext&);
};

extern "C" __attribute__((visibility("default"))) PLModRegistration* PLGetModRegistration() {
    static PLModRegistration registration{
        &pl::mod::detail::loadVia,
        &pl::mod::detail::enableVia,
        &pl::mod::detail::disableVia,
        &pl::mod::detail::disableVia,
    };
    return &registration;
}
