#pragma once
// Game integration: hooks, per-skin records, live regeneration, skin database and diagnostics.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "skinlayers/core/MeshCache.hpp"
#include "skinlayers/core/Settings.hpp"
#include "skinlayers/core/SkinDb.hpp"
#include "skinlayers/game/GameModule.hpp"
#include "skinlayers/game/JsonBridge.hpp"

namespace skinlayers::game {

using LogFn = std::function<void(int level, const std::string& message)>;  // level: 0 info, 1 warn, 2 error

struct RuntimeStats {
    std::string buildId;
    std::string gameVersion;
    bool supportedBuild = false;
    int hooksInstalled = 0;
    int hooksExpected = 0;
    bool localDetection = false;
    bool rulesHook = false;          // render-controller parse hook installed
    int ruleControllers = 0;         // player render controllers carrying the visibility rules
    int ruleFirstPerson = 0;
    std::uint64_t skinsSeen = 0;
    std::uint64_t skinsVoxelized = 0;
    std::uint64_t skinsVanilla = 0;
    std::uint64_t refreshes = 0;
    std::uint64_t dbHits = 0;
    std::uint64_t lastGenMicros = 0;
    int lastCubes = 0;
    int lastFaces = 0;
    std::size_t trackedSkins = 0;
    std::size_t pendingSkins = 0;    // waiting for (re)generation or reload
    std::string lastSkipReason;
    MeshCache::Stats cache;
    SkinDb::Stats db;
    // Live feedback for the menu.
    std::string lastChange;
    std::int64_t lastChangeMs = 0;
    std::uint64_t appliedSinceChange = 0;
    std::int64_t appliedAtMs = 0;
};

class Runtime {
public:
    static Runtime& get();

    bool install(LogFn log);
    void uninstall();

    // Thread-safe; any change schedules regeneration on the game thread.
    void setSettings(const GeometrySettings& local, const GeometrySettings& others, bool moduleActive,
                     bool diagnostics, bool backgroundHd);
    void setCache(bool enabled, std::size_t limitBytes);
    void clearCache();
    void requestRefresh();
    void noteChange(const std::string& description);

    bool openDatabase(const std::filesystem::path& file, std::size_t limitBytes, std::string& error);
    void configureDatabase(bool enabled, std::size_t limitBytes);
    void clearDatabase();
    [[nodiscard]] std::vector<SkinEntry> recentSkins(std::size_t max) const;

    [[nodiscard]] RuntimeStats stats() const;
    [[nodiscard]] bool installed() const noexcept { return mInstalled.load(); }

    // ---- called from detours (game thread unless noted) ----
    struct SkinContext;
    void onLoadSkinGeometry(void* geometryGroup, void* loadMgr, const void* json, const void* semver, void* fn,
                            bool async);
    void onPrepareSkin(void* clientSkin);
    void onRequestSkin(const void* skinRef, const void* returnAddress);
    // Any thread (resource loading workers): may replace the text being parsed.
    bool onJsonParse(const char*& begin, const char*& end);
    SkinContext*& tls();

    struct Impl;

private:
    Runtime();
    std::unique_ptr<Impl> mImpl;
    std::atomic<bool> mInstalled{false};
};

} // namespace skinlayers::game
