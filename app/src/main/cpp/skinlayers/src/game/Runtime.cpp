#include "skinlayers/game/Runtime.hpp"
#include "skinlayers/Version.hpp"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <iterator>
#include <optional>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <pl/memory/Hook.hpp>
#include <pl/memory/Signature.hpp>

#include "skinlayers/core/GeometryAugmenter.hpp"
#include "skinlayers/core/SkinImage.hpp"
#include "skinlayers/core/VisibilityRules.hpp"
#include "skinlayers/game/Signatures.hpp"

namespace skinlayers::game {
namespace {

using UpdateClientSkinFn = void (*)(void*, void*, void*, const void*, const void*, const void*, bool, void*);
using LoadSkinGeometryFn = void (*)(void*, void*, const void*, const void*, void*, bool);
using PrepareSkinFn = void (*)(void*, void*, void*, void*, void*, void*, void*, void*);
using RequestSkinFn = void (*)(void*, void*, const void*, const void*, const void*, bool, void*);
using JsonParseFn = bool (*)(void*, const char*, const char*, void*, bool);

UpdateClientSkinFn gOrigUpdate = nullptr;
LoadSkinGeometryFn gOrigLoad = nullptr;
PrepareSkinFn gOrigPrepare = nullptr;
RequestSkinFn gOrigRequest = nullptr;
JsonParseFn gOrigParse = nullptr;

// Bedrock::NonOwnerPointer<T>: std::shared_ptr<ControlBlock> followed by T* (0x18 bytes, see
// _updateClientSkin @0x9c3b868 which copies it field by field before calling the loader).
struct NonOwnerAbi {
    std::shared_ptr<void> ctl;
    void* raw = nullptr;
};
static_assert(sizeof(std::shared_ptr<void>) == 16 && sizeof(NonOwnerAbi) == 24);

const std::shared_ptr<void>& asShared(const void* p) { return *static_cast<const std::shared_ptr<void>*>(p); }

std::uint64_t mix(std::uint64_t h, std::uint64_t v) { return fnv1a64(&v, sizeof v, h); }

std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// Compares a "AA ?? 9? ..." pattern against live memory.
bool matchesAt(std::uintptr_t addr, std::string_view sig) {
    const auto* mem = reinterpret_cast<const unsigned char*>(addr);
    std::size_t i = 0, pos = 0;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    while (pos < sig.size()) {
        while (pos < sig.size() && sig[pos] == ' ') ++pos;
        if (pos >= sig.size()) break;
        std::size_t end = sig.find(' ', pos);
        if (end == std::string_view::npos) end = sig.size();
        const std::string_view tok = sig.substr(pos, end - pos);
        pos = end;
        if (tok == "?" || tok == "??") {
            ++i;
            continue;
        }
        if (tok.size() != 2) return false;
        const unsigned char b = mem[i++];
        if (tok[0] != '?' && hex(tok[0]) != (b >> 4)) return false;
        if (tok[1] != '?' && hex(tok[1]) != (b & 0xF)) return false;
    }
    return i > 0;
}

std::optional<SkinImage> readImage(const void* imagePtr, const GameLayout& L, std::string& why) {
    if (!imagePtr) {
        why = "no skin image";
        return std::nullopt;
    }
    const auto* b = static_cast<const unsigned char*>(imagePtr);
    std::uint32_t w = 0, h = 0;
    const unsigned char* data = nullptr;
    std::size_t size = 0;
    std::memcpy(&w, b + L.imageWidth, 4);
    std::memcpy(&h, b + L.imageHeight, 4);
    std::memcpy(&data, b + L.imageData, sizeof data);
    std::memcpy(&size, b + L.imageSize, sizeof size);
    if (!data || !validSkinSize(static_cast<int>(w), static_cast<int>(h))) {
        why = "unsupported skin size " + std::to_string(w) + "x" + std::to_string(h);
        return std::nullopt;
    }
    const std::size_t px = static_cast<std::size_t>(w) * h;
    int bpp = 0;
    if (size == px * 4u) bpp = 4;
    else if (size == px * 3u) bpp = 3;
    if (!bpp) {
        why = "unsupported skin pixel format";
        return std::nullopt;
    }
    return SkinImage::fromRaw({data, size}, static_cast<int>(w), static_cast<int>(h), bpp,
                              static_cast<std::size_t>(w) * static_cast<std::size_t>(bpp));
}

} // namespace

struct Runtime::SkinContext {
    void* clientSkin;
    const void* skinRef;
    const void* skinImage;
};

namespace {
thread_local Runtime::SkinContext* tContext = nullptr;
thread_local bool tInParseHook = false;

struct ContextScope {
    Runtime::SkinContext*& slot;
    Runtime::SkinContext* prev;
    ContextScope(Runtime::SkinContext*& s, Runtime::SkinContext* now) : slot(s), prev(s) { slot = now; }
    ~ContextScope() { slot = prev; }
};

void hkUpdateClientSkin(void* client, void* loadMgr, void* clientSkin, const void* skinRef, const void* skinImg,
                        const void* capeImg, bool flag, void* fn) {
    Runtime::SkinContext ctx{clientSkin, skinRef, skinImg};
    ContextScope scope(Runtime::get().tls(), &ctx);
    gOrigUpdate(client, loadMgr, clientSkin, skinRef, skinImg, capeImg, flag, fn);
}

void hkLoadSkinGeometry(void* gg, void* mgr, const void* json, const void* sv, void* fn, bool async) {
    Runtime::get().onLoadSkinGeometry(gg, mgr, json, sv, fn, async);
}

void hkPrepareSkin(void* client, void* clientSkin, void* a2, void* a3, void* a4, void* a5, void* a6, void* a7) {
    Runtime::get().onPrepareSkin(clientSkin);
    gOrigPrepare(client, clientSkin, a2, a3, a4, a5, a6, a7);
}

void hkRequestSkin(void* client, void* a1, const void* skinRef, const void* img, const void* cape, bool flag,
                   void* fn) {
    Runtime::get().onRequestSkin(skinRef, __builtin_return_address(0));
    gOrigRequest(client, a1, skinRef, img, cape, flag, fn);
}

bool hkJsonParse(void* reader, const char* begin, const char* end, void* root, bool collectComments) {
    if (!tInParseHook && begin && end > begin) {
        tInParseHook = true;
        Runtime::get().onJsonParse(begin, end);
        tInParseHook = false;
    }
    return gOrigParse(reader, begin, end, root, collectComments);
}

} // namespace

struct SkinRecord {
    std::weak_ptr<void> geometryGroup;
    std::weak_ptr<void> skin;           // SerializedSkinImpl that requested the skin
    std::weak_ptr<void> geometryOwner;  // SerializedSkinImpl holding the loaded geometry (+ its SemVersion)
    bool refreshable = true;
    NonOwnerAbi loadMgr;
    std::string skinId;
    std::string geometryName;
    std::shared_ptr<const std::string> originalGeometry;
    std::shared_ptr<const SkinImage> image;
    ModelHint hint = ModelHint::Unknown;
    bool persona = false;
    bool local = false;
    std::uint64_t applied = 0;  // key of the geometry currently loaded (0 = original)
    std::unique_ptr<JsonBridge::Value> keepAlive;
};

struct Runtime::Impl {
    LogFn log;
    GameModule mod;
    JsonBridge json;
    std::vector<pl::memory::HookHandle> hooks;

    mutable std::mutex mutex;  // guards everything below except atomics
    GeometrySettings localSettings = defaultGeometrySettings();
    GeometrySettings otherSettings = defaultGeometrySettings();
    bool moduleActive = true;
    bool diagnostics = false;
    bool backgroundHd = true;
    std::unordered_map<void*, std::unique_ptr<SkinRecord>> records;  // by GeometryGroup*
    std::unordered_set<std::string> localSkinIds;
    RuntimeStats st;
    std::uintptr_t paperDollLo = 0, paperDollHi = 0;
    bool inRefresh = false;  // game thread only
    MeshCache cache;
    SkinDb db;
    std::atomic<bool> refreshPending{false};
    std::atomic<bool> rulesActive{false};
    // Regeneration waits until settings stop changing (slider drags emit many values).
    std::atomic<std::int64_t> settingsChangedAtMs{0};
    std::int64_t budgetWindowMs = 0;
    int budgetUsed = 0;

    // Keeps patched render-controller texts alive while (and after) the game parses them.
    std::mutex textMutex;
    std::deque<std::string> patchedTexts;

    struct Job {
        std::uint64_t key;
        GeometrySettings settings;
        std::shared_ptr<const std::string> geometry;
        std::string geometryName;
        std::shared_ptr<const SkinImage> image;
        ModelHint hint;
        bool local;
    };
    // Plain-text skin report next to skins.db (the settings page is hidden in this build).
    std::filesystem::path reportPath;
    bool reportDirty = false;
    std::unordered_map<std::string, std::string> loggedStatus;

    std::thread worker;
    std::condition_variable cv;
    std::deque<Job> jobs;
    std::unordered_set<std::uint64_t> queued;
    std::unordered_map<std::uint64_t, std::shared_ptr<const std::string>> ready;
    bool stopping = false;

    void say(int level, const std::string& m) const {
        if (log) log(level, m);
    }

    GeometrySettings settingsFor(bool local) const {
        GeometrySettings s = local ? localSettings : otherSettings;
        if (!moduleActive) s.enabled = false;
        s.visibilityRules = rulesActive.load();
        return s;
    }

    static std::uint64_t keyFor(const SkinRecord& r, const GeometrySettings& s) {
        if (!s.voxelsFor(r.local) || !r.image || !r.originalGeometry) return 0;
        if (r.persona && !s.personaSkins) return 0;
        std::uint64_t h = fnv1a64(r.originalGeometry->data(), r.originalGeometry->size());
        h = fnv1a64(r.geometryName.data(), r.geometryName.size(), h);
        h = mix(h, r.image->contentHash());
        h = mix(h, s.geometryHash(r.local));
        h = mix(h, static_cast<std::uint64_t>(r.hint));
        return h | 1u;
    }

    struct BuildOut {
        std::shared_ptr<const std::string> text;  // empty string = nothing qualified, keep original
        AugmentStats stats;
    };

    static BuildOut build(const GeometrySettings& s, const std::string& geometry, const std::string& name,
                          const SkinImage& img, ModelHint hint, bool local) {
        AugmentRequest rq;
        rq.geometryJson = geometry;
        rq.geometryName = name;
        rq.skin = &img;
        rq.hint = hint;
        rq.localSkin = local;
        rq.settings = &s;
        BuildOut out;
        auto r = augmentGeometry(rq, &out.stats);
        if (!r) {
            out.text = std::make_shared<const std::string>();
            return out;
        }
        out.stats = r->stats;
        out.text = std::make_shared<const std::string>(std::move(r->json));
        return out;
    }

    // Memory cache, then database.
    std::shared_ptr<const std::string> lookup(std::uint64_t key) {
        if (auto t = cache.find(key)) return t;
        if (auto t = db.getGeometry(key)) {
            auto text = std::make_shared<const std::string>(std::move(*t));
            cache.put(key, text);
            ++st.dbHits;
            return text;
        }
        return nullptr;
    }

    void store(std::uint64_t key, const std::shared_ptr<const std::string>& text) {
        cache.put(key, text);
        if (text && !text->empty()) db.putGeometry(key, *text);
    }

    void recordSkin(const SkinRecord& r, const std::string& status, bool voxelized, const AugmentStats* stats) {
        SkinEntry e;
        e.skinId = r.skinId;
        e.contentHash = r.image ? r.image->contentHash() : 0;
        e.width = r.image ? r.image->width() : 0;
        e.height = r.image ? r.image->height() : 0;
        e.geometryName = r.geometryName;
        e.status = status;
        e.voxelized = voxelized;
        e.local = r.local;
        e.persona = r.persona;
        e.slim = r.hint == ModelHint::Slim;
        if (stats) {
            e.customLayout = stats->customLayout;
            e.cubes = stats->voxelCubes;
        }
        db.putSkin(e);
        reportDirty = true;
        // One log line per skin and status change, so reports from users show why a skin is flat.
        std::string& last = loggedStatus[r.skinId + "#" + std::to_string(e.contentHash)];
        if (last != status) {
            last = status;
            say(0, "skin " + r.skinId + " " + std::to_string(e.width) + "x" + std::to_string(e.height) +
                       (e.slim ? " slim" : "") + (e.persona ? " persona" : "") + " geometry '" + r.geometryName +
                       "': " + status + (e.cubes ? " (" + std::to_string(e.cubes) + " cubes)" : ""));
        }
    }

    void writeReport() {
        std::filesystem::path path;
        {
            std::lock_guard lock(mutex);
            if (!reportDirty || reportPath.empty()) return;
            reportDirty = false;
            path = reportPath;
        }
        const auto list = db.recentSkins(64);
        const auto ds = db.stats();
        std::string out = "3D Skin Layers - detected skins (newest first, your skin on top)\n";
        out += std::to_string(ds.skins) + " skins known, " + std::to_string(ds.skins3d) + " in 3D\n\n";
        for (const auto& e : list) {
            out += (e.local ? "[you] " : "") + e.skinId + "  " + std::to_string(e.width) + "x" + std::to_string(e.height) +
                   (e.slim ? " slim" : " wide") + (e.persona ? " persona" : "") + (e.customLayout ? " custom-model" : "") +
                   "  geometry=" + (e.geometryName.empty() ? std::string("?") : e.geometryName) + "\n    " + e.status +
                   (e.cubes ? " (" + std::to_string(e.cubes) + " cubes)" : "") + "\n";
        }
        const auto tmp = path.string() + ".tmp";
        if (std::FILE* f = std::fopen(tmp.c_str(), "wb")) {
            std::fwrite(out.data(), 1, out.size(), f);
            std::fclose(f);
            std::error_code ec;
            std::filesystem::rename(tmp, path, ec);
        }
    }

    void workerLoop() {
        for (;;) {
            Job job;
            {
                std::unique_lock lock(mutex);
                cv.wait_for(lock, std::chrono::seconds(4), [&] { return stopping || !jobs.empty(); });
                if (stopping) return;
                if (jobs.empty()) {
                    lock.unlock();
                    writeReport();
                    continue;
                }
                job = std::move(jobs.front());
                jobs.pop_front();
            }
            BuildOut out;
            const auto t0 = std::chrono::steady_clock::now();
            try {
                out = build(job.settings, *job.geometry, job.geometryName, *job.image, job.hint, job.local);
            } catch (...) {
                out.text = std::make_shared<const std::string>();
            }
            const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
            store(job.key, out.text);
            std::lock_guard lock(mutex);
            st.lastGenMicros = static_cast<std::uint64_t>(us);
            st.lastCubes = out.stats.voxelCubes;
            st.lastFaces = out.stats.faces;
            queued.erase(job.key);
            ready[job.key] = std::move(out.text);
            refreshPending = true;
        }
    }
};

Runtime::Runtime() : mImpl(std::make_unique<Impl>()) {}

Runtime& Runtime::get() {
    // Intentionally leaked: must outlive game teardown at process exit.
    static Runtime* rt = new Runtime();
    return *rt;
}

Runtime::SkinContext*& Runtime::tls() { return tContext; }

bool Runtime::install(LogFn log) {
    Impl& I = *mImpl;
    I.log = std::move(log);
    I.mod = GameModule::detect();
    {
        std::lock_guard lock(I.mutex);
        I.st.buildId = I.mod.buildId;
        I.st.hooksExpected = static_cast<int>(sigs::kMaxTargets) + 1;
        if (I.mod.layout) I.st.gameVersion = std::string(I.mod.layout->gameVersion);
    }
    if (!I.mod.base) {
        I.say(2, "libminecraftpe.so not found in process; 3D skin layers inactive");
        return false;
    }
    if (!I.mod.layout) {
        I.say(2, "Unsupported Minecraft build-id " + I.mod.buildId + " (verified: " + std::string(skinlayers::kGameVersions) + "); hooks not installed, vanilla rendering kept");
        return false;
    }
    std::string err;
    if (!I.json.init(I.mod, err)) {
        I.say(2, "jsoncpp bridge failed: " + err);
        return false;
    }

    const GameLayout& L = *I.mod.layout;
    const sigs::BuildSigs* build = sigs::findBuild(L.buildId);
    if (!build) {
        I.say(2, "no signature table for build " + std::string(L.buildId) + "; hooks not installed");
        return false;
    }
    auto resolve = [&](const sigs::Target& t) -> std::uintptr_t {
        const std::uintptr_t expected = I.mod.addr(t.rva);
        if (matchesAt(expected, t.signature)) return expected;
        const char* modulePath = I.mod.path.empty() ? "libminecraftpe.so" : I.mod.path.c_str();
        const std::uintptr_t found = pl::memory::resolveSignature(t.signature, modulePath);
        if (found != expected) {
            I.say(2, "signature " + std::string(t.id) + " did not resolve to its verified address; refusing hook");
            return 0;
        }
        return found;
    };

    struct Plan {
        std::string_view id;
        void* detour;
        void** original;
        pl::memory::HookPriority prio;
        bool required;
    };
    const Plan plans[] = {
        {"ClientSkinSystem_updateClientSkin", reinterpret_cast<void*>(&hkUpdateClientSkin),
         reinterpret_cast<void**>(&gOrigUpdate), pl::memory::HookPriority::Normal, true},
        {"GeometryGroup_loadSkinGeometry", reinterpret_cast<void*>(&hkLoadSkinGeometry),
         reinterpret_cast<void**>(&gOrigLoad), pl::memory::HookPriority::Normal, true},
        {"ClientSkinSystem_prepareSkinDefinition", reinterpret_cast<void*>(&hkPrepareSkin),
         reinterpret_cast<void**>(&gOrigPrepare), pl::memory::HookPriority::Normal, false},
        {"ClientSkinSystem_requestSkin", reinterpret_cast<void*>(&hkRequestSkin),
         reinterpret_cast<void**>(&gOrigRequest), pl::memory::HookPriority::Highest, false},
    };
    int installed = 0;
    for (const Plan& p : plans) {
        const sigs::Target* target = nullptr;
        for (std::size_t k = 0; k < build->count; ++k)
            if (build->targets[k].id == p.id) target = &build->targets[k];
        const std::uintptr_t addr = target ? resolve(*target) : 0;
        if (!addr) {
            if (p.required) {
                I.hooks.clear();
                return false;
            }
            continue;
        }
        pl::memory::HookHandle h(reinterpret_cast<void*>(addr), p.detour, p.original, p.prio);
        if (!h.installed()) {
            I.say(2, "hook install failed: " + std::string(p.id));
            if (p.required) {
                I.hooks.clear();
                return false;
            }
            continue;
        }
        I.hooks.push_back(std::move(h));
        ++installed;
    }

    // Render-controller rules: the exported Json::Reader::parse(char const*, char const*, Value&, bool)
    // (every JSON text the game parses ends here; the other overloads tail-call it).
    bool rulesHook = false;
    if (const std::uintptr_t parse = I.json.parseAddress()) {
        pl::memory::HookHandle h(reinterpret_cast<void*>(parse), reinterpret_cast<void*>(&hkJsonParse),
                                 reinterpret_cast<void**>(&gOrigParse), pl::memory::HookPriority::Normal);
        if (h.installed()) {
            I.hooks.push_back(std::move(h));
            rulesHook = true;
            ++installed;
        }
    }

    // Local-skin detection: the paper doll context (vtable slot 7) requests the local player's skin.
    bool localDetection = false;
    if (gOrigRequest) {
        std::uintptr_t fn = 0;
        if (L.paperDollVtableEntryRva) {
            // Newer builds no longer export the context RTTI. Read the relocated vtable entry
            // and require it to agree with the independently verified slot RVA.
            fn = *reinterpret_cast<const std::uintptr_t*>(I.mod.addr(L.paperDollVtableEntryRva));
        } else {
            // Xelo's 1.26.66.1 layout already carries the verified slot RVA.
            fn = I.mod.addr(L.paperDollSlotRva);
        }
        if (fn && fn == I.mod.addr(L.paperDollSlotRva)) {
            I.paperDollLo = fn;
            I.paperDollHi = fn + L.paperDollSlotSize;
            localDetection = true;
        }
    }
    {
        std::lock_guard lock(I.mutex);
        I.st.supportedBuild = true;
        I.st.hooksInstalled = installed;
        I.st.localDetection = localDetection;
        I.st.rulesHook = rulesHook;
        I.stopping = false;
    }
    I.worker = std::thread([&I] { I.workerLoop(); });
    mInstalled = true;
    I.say(0, "hooks installed: " + std::to_string(installed) + "/" + std::to_string(std::size(plans) + 1) +
                 " on build " + I.mod.buildId + (localDetection ? ", local-skin detection on" : "") +
                 (gOrigPrepare ? ", live refresh on" : ", live refresh OFF") +
                 (rulesHook ? ", visibility rules on" : ", visibility rules OFF"));
    return true;
}

void Runtime::uninstall() {
    Impl& I = *mImpl;
    mInstalled = false;
    {
        std::lock_guard lock(I.mutex);
        I.stopping = true;
    }
    I.cv.notify_all();
    if (I.worker.joinable()) I.worker.join();
    I.hooks.clear();
    I.db.close();
    std::lock_guard lock(I.mutex);
    I.records.clear();
    I.jobs.clear();
    I.queued.clear();
    I.ready.clear();
}

void Runtime::setSettings(const GeometrySettings& local, const GeometrySettings& others, bool moduleActive,
                          bool diagnostics, bool backgroundHd) {
    Impl& I = *mImpl;
    std::lock_guard lock(I.mutex);
    I.localSettings = local;
    I.otherSettings = others;
    I.moduleActive = moduleActive;
    I.diagnostics = diagnostics;
    I.backgroundHd = backgroundHd;
    I.settingsChangedAtMs = nowMs();
    I.refreshPending = true;
}

void Runtime::setCache(bool enabled, std::size_t limitBytes) {
    mImpl->cache.setEnabled(enabled);
    mImpl->cache.setLimitBytes(limitBytes);
}

void Runtime::clearCache() { mImpl->cache.clear(); }

void Runtime::requestRefresh() {
    Impl& I = *mImpl;
    std::lock_guard lock(I.mutex);
    for (auto& [k, r] : I.records) r->applied = ~0ull;  // force reload of every tracked skin
    I.refreshPending = true;
}

void Runtime::noteChange(const std::string& description) {
    Impl& I = *mImpl;
    std::lock_guard lock(I.mutex);
    I.st.lastChange = description;
    I.st.lastChangeMs = nowMs();
    I.st.appliedSinceChange = 0;
    I.st.appliedAtMs = 0;
}

bool Runtime::openDatabase(const std::filesystem::path& file, std::size_t limitBytes, std::string& error) {
    {
        std::lock_guard lock(mImpl->mutex);
        mImpl->reportPath = file.parent_path() / "skins_report.txt";
        mImpl->reportDirty = true;
    }
    return mImpl->db.open(file, limitBytes, error);
}

void Runtime::configureDatabase(bool enabled, std::size_t limitBytes) {
    mImpl->db.setEnabled(enabled);
    mImpl->db.setLimitBytes(limitBytes);
}

void Runtime::clearDatabase() {
    mImpl->db.clear();
    mImpl->cache.clear();
}

std::vector<SkinEntry> Runtime::recentSkins(std::size_t max) const { return mImpl->db.recentSkins(max); }

RuntimeStats Runtime::stats() const {
    const Impl& I = *mImpl;
    RuntimeStats s;
    {
        std::lock_guard lock(I.mutex);
        s = I.st;
        s.trackedSkins = I.records.size();
        s.pendingSkins = I.queued.size() + I.ready.size();
    }
    s.cache = I.cache.stats();
    s.db = I.db.stats();
    return s;
}

void Runtime::onRequestSkin(const void* skinRef, const void* returnAddress) {
    Impl& I = *mImpl;
    if (!mInstalled || !I.paperDollLo || !skinRef) return;
    const auto ra = reinterpret_cast<std::uintptr_t>(returnAddress);
    if (ra < I.paperDollLo || ra >= I.paperDollHi) return;
    const auto* impl = *static_cast<const unsigned char* const*>(skinRef);
    if (!impl) return;
    std::string id = readGameString(impl + I.mod.layout->skinId);
    if (id.empty()) return;
    std::lock_guard lock(I.mutex);
    if (I.localSkinIds.insert(std::move(id)).second) I.refreshPending = true;
}

bool Runtime::onJsonParse(const char*& begin, const char*& end) {
    Impl& I = *mImpl;
    if (!mInstalled) return false;
    const std::string_view text(begin, static_cast<std::size_t>(end - begin));
    if (!rules::looksLikePlayerRenderControllers(text)) return false;
    rules::InjectStats is;
    std::optional<std::string> out;
    try {
        out = rules::injectRenderControllers(text, is);
    } catch (...) {
        out.reset();
    }
    if (!out) return false;
    {
        std::lock_guard lock(I.textMutex);
        I.patchedTexts.push_back(std::move(*out));
        while (I.patchedTexts.size() > 8) I.patchedTexts.pop_front();  // the parse that used it finished long ago
        begin = I.patchedTexts.back().data();
        end = begin + I.patchedTexts.back().size();
    }
    const bool wasActive = I.rulesActive.exchange(true);
    std::lock_guard lock(I.mutex);
    I.st.ruleControllers += is.controllers;
    I.st.ruleFirstPerson += is.firstPerson;
    if (!wasActive) I.refreshPending = true;  // skins loaded before the rules: switch their layout
    if (I.diagnostics)
        I.say(0, "visibility rules injected into " + std::to_string(is.controllers) + " player render controllers (" +
                     std::to_string(is.rules) + " rules)");
    return true;
}

void Runtime::onLoadSkinGeometry(void* gg, void* mgr, const void* json, const void* sv, void* fn, bool async) {
    Impl& I = *mImpl;
    SkinContext* ctx = tContext;
    std::unique_ptr<JsonBridge::Value> patched;
    SkinRecord* rec = nullptr;
    std::uint64_t key = 0;

    if (mInstalled && ctx && !I.inRefresh) {
        try {
            const GameLayout& L = *I.mod.layout;
            const auto* impl = *static_cast<const unsigned char* const*>(ctx->skinRef);
            const auto* cs = static_cast<const unsigned char*>(ctx->clientSkin);
            std::string why;
            // The loader's JSON and SemVersion live inside one SerializedSkinImpl. Usually that is the
            // requesting skin; skins from installed skin packs / the Marketplace carry no geometry of
            // their own, and _updateClientSkin copies the pack skin's geometry from the skin repository
            // (0x9c3b710..0x9c3b7d0) into the ClientSkin's own skin before loading it.
            const auto* geoImpl = static_cast<const unsigned char*>(json) - L.skinGeometryDataMutable;
            const std::shared_ptr<void>* owner = nullptr;
            if (!impl) {
                why = "null skin";
            } else if (sv != geoImpl + L.skinGeometryEngineVersion) {
                why = "unexpected loader arguments";  // not the call shape we verified: stay vanilla
            } else if (geoImpl == impl) {
                owner = &asShared(ctx->skinRef);
            } else if (geoImpl == asShared(cs + L.clientSkinSkinRef).get()) {
                owner = &asShared(cs + L.clientSkinSkinRef);
            }
            std::optional<SkinImage> img;
            std::optional<std::string> text;
            if (why.empty()) img = readImage(ctx->skinImage, L, why);
            if (why.empty()) {
                text = I.json.toText(json);
                if (!text) why = "geometry not readable";
            }
            const auto& groupRef = asShared(static_cast<const unsigned char*>(ctx->clientSkin) + L.clientSkinGeometryGroup);
            if (why.empty() && groupRef.get() != gg) why = "geometry group mismatch";

            std::lock_guard lock(I.mutex);
            ++I.st.skinsSeen;
            if (!why.empty()) {
                ++I.st.skinsVanilla;
                I.st.lastSkipReason = why;
                if (impl) {
                    SkinRecord tmp;
                    tmp.skinId = readGameString(impl + L.skinId);
                    tmp.geometryName = readGameString(impl + L.skinGeometryName);
                    tmp.persona = impl[L.skinIsPersona] != 0;
                    tmp.local = I.localSkinIds.count(tmp.skinId) != 0;
                    I.recordSkin(tmp, why, false, nullptr);
                }
                if (I.diagnostics) I.say(0, "skin left vanilla: " + why);
            } else {
                auto& slot = I.records[gg];
                if (!slot) slot = std::make_unique<SkinRecord>();
                rec = slot.get();
                rec->geometryGroup = groupRef;
                rec->skin = asShared(ctx->skinRef);
                rec->geometryOwner = owner ? std::weak_ptr<void>(*owner) : std::weak_ptr<void>();
                rec->refreshable = owner != nullptr;  // otherwise changes apply when the skin reloads
                rec->loadMgr = *static_cast<const NonOwnerAbi*>(mgr);
                rec->skinId = readGameString(impl + L.skinId);
                rec->geometryName = readGameString(impl + L.skinGeometryName);
                rec->originalGeometry = std::make_shared<const std::string>(std::move(*text));
                rec->image = std::make_shared<const SkinImage>(std::move(*img));
                rec->hint = impl[L.skinArmSize] == 0 ? ModelHint::Slim : ModelHint::Wide;
                rec->persona = impl[L.skinIsPersona] != 0;
                rec->local = I.localSkinIds.count(rec->skinId) != 0;
                rec->keepAlive.reset();
                rec->applied = 0;
                const GeometrySettings s = I.settingsFor(rec->local);
                key = Impl::keyFor(*rec, s);
                std::shared_ptr<const std::string> doc;
                AugmentStats stats;
                bool generated = false;
                if (key) {
                    doc = I.lookup(key);
                    const bool hd = rec->image->width() > 128;  // 64/128 generate in a few ms: no flat first frame
                    if (!doc && hd && I.backgroundHd && rec->refreshable) {
                        // HD: show the original now, switch to 3D the moment the worker stores it.
                        if (I.queued.insert(key).second)
                            I.jobs.push_back({key, s, rec->originalGeometry, rec->geometryName, rec->image, rec->hint, rec->local});
                        I.cv.notify_one();
                        key = 0;
                    } else if (!doc) {
                        const auto t0 = std::chrono::steady_clock::now();
                        auto out = Impl::build(s, *rec->originalGeometry, rec->geometryName, *rec->image, rec->hint, rec->local);
                        I.st.lastGenMicros = static_cast<std::uint64_t>(
                            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
                        I.st.lastCubes = out.stats.voxelCubes;
                        I.st.lastFaces = out.stats.faces;
                        stats = out.stats;
                        generated = true;
                        doc = out.text;
                        I.store(key, doc);
                    }
                }
                if (doc && !doc->empty()) patched = I.json.parse(*doc);
                if (!patched) {
                    if (key) {
                        ++I.st.skinsVanilla;
                        const std::string reason = generated ? (stats.skipReason.empty() ? "nothing to voxelize" : stats.skipReason)
                                                             : (doc && doc->empty() ? "stored as flat" : "game rejected geometry");
                        I.st.lastSkipReason = reason;
                        I.recordSkin(*rec, reason, false, generated ? &stats : nullptr);
                    } else if (!I.queued.count(Impl::keyFor(*rec, s))) {
                        I.recordSkin(*rec, s.voxelsFor(rec->local) ? "persona skins disabled" : "disabled for this player", false, nullptr);
                    }
                    key = 0;
                } else {
                    ++I.st.skinsVoxelized;
                    I.recordSkin(*rec, generated ? "3D" : "3D (from database)", true, generated ? &stats : nullptr);
                    if (I.diagnostics)
                        I.say(0, "voxelized skin " + rec->skinId + " (" + std::to_string(I.st.lastCubes) + " cubes, " +
                                     std::to_string(I.st.lastFaces) + " faces, " + std::to_string(I.st.lastGenMicros) + " us)");
                }
            }
        } catch (...) {
            patched.reset();
            rec = nullptr;
            key = 0;
        }
    }

    gOrigLoad(gg, mgr, patched ? patched->get() : json, sv, fn, async);

    if (rec) {
        std::lock_guard lock(I.mutex);
        rec->applied = key;
        // The async loader serialises the value before returning (toStyledString at 0xa35c520);
        // the synchronous path may still read it, so keep it alive with the record.
        if (patched && !async) rec->keepAlive = std::move(patched);
    }
}

// Called for every ClientSkin every frame (per-skin definition builder). Reloads changed geometry
// and flags the skin dirty so the game rebuilds the player's render definition right after.
void Runtime::onPrepareSkin(void* clientSkin) {
    Impl& I = *mImpl;
    if (!mInstalled || !clientSkin || !I.refreshPending.load(std::memory_order_relaxed)) return;
    const std::int64_t now = nowMs();
    if (now - I.settingsChangedAtMs.load(std::memory_order_relaxed) < 120) return;  // still dragging
    const GameLayout& L = *I.mod.layout;
    auto* cs = static_cast<unsigned char*>(clientSkin);
    if (cs[L.clientSkinLoading] & 1u) return;  // the game is loading this skin itself
    void* gg = asShared(cs + L.clientSkinGeometryGroup).get();
    if (!gg) return;

    std::shared_ptr<void> group, skin;
    std::shared_ptr<const std::string> text;
    SkinRecord* rec = nullptr;
    std::uint64_t want = 0;
    {
        std::lock_guard lock(I.mutex);
        auto it = I.records.find(gg);
        if (it == I.records.end()) {
            if (I.records.empty() && I.jobs.empty() && I.queued.empty() && I.ready.empty()) I.refreshPending = false;
            return;
        }
        rec = it->second.get();
        group = rec->geometryGroup.lock();
        skin = rec->geometryOwner.lock();  // SemVersion source for the reload
        if (!group || group.get() != gg || (rec->refreshable && !skin)) {
            I.records.erase(it);
            return;
        }
        rec->local = I.localSkinIds.count(rec->skinId) != 0;
        const GeometrySettings s = I.settingsFor(rec->local);
        want = Impl::keyFor(*rec, s);
        if (want == rec->applied) {
            // Nothing for this skin; clear the global flag once every record is settled.
            bool settled = I.jobs.empty() && I.queued.empty() && I.ready.empty();
            if (settled) {
                for (const auto& [k, r] : I.records) {
                    const GeometrySettings rs = I.settingsFor(r->local);
                    if (Impl::keyFor(*r, rs) != r->applied) {
                        settled = false;
                        break;
                    }
                }
            }
            if (settled) {
                I.refreshPending = false;
                if (I.st.lastChangeMs && !I.st.appliedAtMs) I.st.appliedAtMs = now;
            }
            return;
        }
        if (now - I.budgetWindowMs >= 12) {
            I.budgetWindowMs = now;
            I.budgetUsed = 0;
        }
        if (I.budgetUsed >= 2) return;  // spread reloads over frames
        if (want) {
            if (auto rd = I.ready.find(want); rd != I.ready.end()) {
                text = rd->second;
                I.ready.erase(rd);
            } else {
                text = I.lookup(want);
            }
            if (!text) {
                if (I.queued.insert(want).second) {
                    I.jobs.push_back({want, s, rec->originalGeometry, rec->geometryName, rec->image, rec->hint, rec->local});
                    I.cv.notify_one();
                }
                return;  // the worker will set refreshPending again when done
            }
        }
        if (!text || text->empty()) text = rec->originalGeometry;  // original geometry
        if (!rec->refreshable || !skin) {
            rec->applied = want;  // no safe SemVersion: the new geometry applies when the skin reloads
            return;
        }
        ++I.budgetUsed;
    }

    // Bedrock::NonOwnerPointer control block: first byte is the "target alive" flag.
    const auto* ctl = static_cast<const unsigned char*>(rec->loadMgr.ctl.get());
    auto value = (ctl && (ctl[0] & 1u)) ? I.json.parse(*text) : nullptr;
    if (!value) {
        std::lock_guard lock(I.mutex);
        rec->applied = want;  // loader gone or unparsable document: do not retry endlessly
        return;
    }
    std::function<void()> done = [] {};
    I.inRefresh = true;
    gOrigLoad(gg, &rec->loadMgr, value->get(), static_cast<const unsigned char*>(skin.get()) + L.skinGeometryEngineVersion,
              &done, false);
    I.inRefresh = false;
    // Built skins only rebuild their player definition when dirty (ClientSkin+0x28 +0x31).
    cs[L.clientSkinDirty] = 1;

    std::lock_guard lock(I.mutex);
    rec->applied = want;
    rec->keepAlive = std::move(value);
    ++I.st.refreshes;
    ++I.st.appliedSinceChange;
    if (want && text != rec->originalGeometry) {
        I.recordSkin(*rec, "3D", true, nullptr);
    }
}

} // namespace skinlayers::game
