#pragma once
// Native persistent skin database.
//
// One append-only file (<mod data>/skins.db):
//   header  "3DSLDB" 0x02 0x00
//   record  u32 'REC2' | u8 type | u8 flags | u16 0 | u64 key | u32 len | u32 crc32(payload) | payload
// type 1 = skin record (compact JSON), type 2 = generated geometry (u32 rawLen + zlib data).
// A torn tail (crash while writing) is detected by length/CRC and truncated on open. Compaction
// rewrites live records (newest first) when the file outgrows its limit. Writes are queued to a
// background thread so the game thread never waits on storage.

#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace skinlayers {

struct SkinEntry {
    std::string skinId;
    std::uint64_t contentHash = 0;
    int width = 0, height = 0;
    std::string geometryName;
    std::string status;          // "3D", or why it stayed flat
    bool voxelized = false;
    bool local = false;
    bool persona = false;
    bool slim = false;
    bool customLayout = false;
    int cubes = 0;
    std::int64_t lastSeen = 0;   // unix seconds
    std::uint32_t seen = 0;
};

class SkinDb {
public:
    SkinDb() = default;
    ~SkinDb();
    SkinDb(const SkinDb&) = delete;
    SkinDb& operator=(const SkinDb&) = delete;

    bool open(const std::filesystem::path& file, std::size_t limitBytes, std::string& error);
    void close();
    [[nodiscard]] bool isOpen() const;
    void setLimitBytes(std::size_t bytes);
    void setEnabled(bool enabled);

    [[nodiscard]] std::optional<std::string> getGeometry(std::uint64_t key);
    void putGeometry(std::uint64_t key, std::string_view json);

    void putSkin(const SkinEntry& e);
    [[nodiscard]] std::optional<SkinEntry> findSkin(std::string_view skinId, std::uint64_t contentHash) const;
    [[nodiscard]] std::vector<SkinEntry> recentSkins(std::size_t max) const;

    void clear();
    void flush();  // waits for queued writes (tests, shutdown)

    struct Stats {
        bool open = false;
        bool enabled = true;
        std::size_t skins = 0;
        std::size_t skins3d = 0;
        std::size_t geometries = 0;
        std::uint64_t fileBytes = 0;
        std::size_t limitBytes = 0;
        std::uint64_t hits = 0, misses = 0, writes = 0, compactions = 0;
        std::uint32_t recoveredBytes = 0;  // torn tail dropped on open
    };
    [[nodiscard]] Stats stats() const;

    static std::uint64_t skinKey(std::string_view skinId, std::uint64_t contentHash);

private:
    struct GeoSlot {
        std::uint64_t offset = 0;  // payload offset in file
        std::uint32_t len = 0;
        std::uint64_t lastUse = 0;
    };
    struct Pending {
        std::uint8_t type;
        std::uint64_t key;
        std::string payload;
    };

    bool loadLocked(std::string& error);
    bool appendLocked(std::uint8_t type, std::uint64_t key, std::string_view payload, std::uint64_t* payloadOffset);
    void compactLocked();
    void writerLoop();

    mutable std::mutex mMutex;
    std::FILE* mFile = nullptr;
    std::filesystem::path mPath;
    std::uint64_t mSize = 0;
    std::uint64_t mLiveBytes = 0;
    std::size_t mLimit = 32u << 20;
    bool mEnabled = true;
    std::uint64_t mClock = 0;
    std::unordered_map<std::uint64_t, GeoSlot> mGeo;
    std::unordered_map<std::uint64_t, SkinEntry> mSkins;
    Stats mStats;

    std::mutex mQueueMutex;
    std::condition_variable mQueueCv;
    std::condition_variable mIdleCv;
    std::deque<Pending> mQueue;
    bool mBusy = false;
    bool mStop = false;
    std::thread mWriter;
};

// zlib helpers (exposed for tests).
std::optional<std::string> deflateText(std::string_view raw);
std::optional<std::string> inflateText(std::string_view packed, std::size_t rawSize);

} // namespace skinlayers
