#include "skinlayers/core/SkinDb.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>

#include <nlohmann/json.hpp>
#include <zlib.h>

#include "skinlayers/core/SkinImage.hpp"

namespace skinlayers {
namespace {

constexpr char kHeader[8] = {'3', 'D', 'S', 'L', 'D', 'B', 0x02, 0x00};
constexpr std::uint32_t kMagic = 0x32434552u;  // "REC2"
constexpr std::uint8_t kTypeSkin = 1;
constexpr std::uint8_t kTypeGeo = 2;
constexpr std::size_t kRecHeader = 24;
constexpr std::uint32_t kMaxPayload = 16u << 20;

struct RecHeader {
    std::uint32_t magic;
    std::uint8_t type;
    std::uint8_t flags;
    std::uint16_t pad;
    std::uint64_t key;
    std::uint32_t len;
    std::uint32_t crc;
};
static_assert(sizeof(RecHeader) == kRecHeader);

std::uint32_t crcOf(std::string_view s) {
    return static_cast<std::uint32_t>(
        ::crc32(0L, reinterpret_cast<const Bytef*>(s.data()), static_cast<uInt>(s.size())));
}

std::string encodeSkin(const SkinEntry& e) {
    nlohmann::json j{{"id", e.skinId}, {"h", e.contentHash}, {"w", e.width},   {"hh", e.height},
                     {"g", e.geometryName}, {"st", e.status}, {"v", e.voxelized}, {"l", e.local},
                     {"p", e.persona}, {"sl", e.slim}, {"c", e.customLayout}, {"n", e.cubes},
                     {"t", e.lastSeen}, {"k", e.seen}};
    return j.dump();
}

std::optional<SkinEntry> decodeSkin(std::string_view s) {
    const auto j = nlohmann::json::parse(s.begin(), s.end(), nullptr, false);
    if (!j.is_object()) return std::nullopt;
    SkinEntry e;
    e.skinId = j.value("id", std::string{});
    e.contentHash = j.value("h", std::uint64_t{0});
    e.width = j.value("w", 0);
    e.height = j.value("hh", 0);
    e.geometryName = j.value("g", std::string{});
    e.status = j.value("st", std::string{});
    e.voxelized = j.value("v", false);
    e.local = j.value("l", false);
    e.persona = j.value("p", false);
    e.slim = j.value("sl", false);
    e.customLayout = j.value("c", false);
    e.cubes = j.value("n", 0);
    e.lastSeen = j.value("t", std::int64_t{0});
    e.seen = j.value("k", std::uint32_t{0});
    return e;
}

std::int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

} // namespace

std::optional<std::string> deflateText(std::string_view raw) {
    uLongf cap = compressBound(static_cast<uLong>(raw.size()));
    std::string out(4 + cap, '\0');
    const std::uint32_t n = static_cast<std::uint32_t>(raw.size());
    std::memcpy(out.data(), &n, 4);
    if (compress2(reinterpret_cast<Bytef*>(out.data() + 4), &cap, reinterpret_cast<const Bytef*>(raw.data()),
                  static_cast<uLong>(raw.size()), 6) != Z_OK)
        return std::nullopt;
    out.resize(4 + cap);
    return out;
}

std::optional<std::string> inflateText(std::string_view packed, std::size_t rawSize) {
    std::string out(rawSize, '\0');
    uLongf n = static_cast<uLongf>(rawSize);
    if (uncompress(reinterpret_cast<Bytef*>(out.data()), &n, reinterpret_cast<const Bytef*>(packed.data()),
                   static_cast<uLong>(packed.size())) != Z_OK ||
        n != rawSize)
        return std::nullopt;
    return out;
}

std::uint64_t SkinDb::skinKey(std::string_view skinId, std::uint64_t contentHash) {
    return fnv1a64(skinId.data(), skinId.size(), contentHash ^ 0x9e3779b97f4a7c15ull) | 1u;
}

SkinDb::~SkinDb() { close(); }

bool SkinDb::open(const std::filesystem::path& file, std::size_t limitBytes, std::string& error) {
    close();
    std::lock_guard lock(mMutex);
    mPath = file;
    mLimit = std::max<std::size_t>(limitBytes, 1u << 20);
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    mFile = std::fopen(file.string().c_str(), "r+b");
    if (!mFile) mFile = std::fopen(file.string().c_str(), "w+b");
    if (!mFile) {
        error = "cannot open " + file.string();
        return false;
    }
    if (!loadLocked(error)) {
        // Unreadable/foreign file: start over rather than fail.
        std::fclose(mFile);
        mFile = std::fopen(file.string().c_str(), "w+b");
        if (!mFile) return false;
        mGeo.clear();
        mSkins.clear();
        std::fwrite(kHeader, 1, sizeof kHeader, mFile);
        std::fflush(mFile);
        mSize = sizeof kHeader;
        mLiveBytes = 0;
    }
    mStats.open = true;
    {
        std::lock_guard q(mQueueMutex);
        mStop = false;
    }
    mWriter = std::thread([this] { writerLoop(); });
    return true;
}

bool SkinDb::loadLocked(std::string& error) {
    std::fseek(mFile, 0, SEEK_END);
    const long end = std::ftell(mFile);
    std::fseek(mFile, 0, SEEK_SET);
    if (end <= 0) {
        std::fwrite(kHeader, 1, sizeof kHeader, mFile);
        std::fflush(mFile);
        mSize = sizeof kHeader;
        return true;
    }
    char hdr[8] = {};
    if (std::fread(hdr, 1, 8, mFile) != 8 || std::memcmp(hdr, kHeader, 8) != 0) {
        error = "unknown database format";
        return false;
    }
    std::uint64_t pos = 8;
    std::string payload;
    while (pos + kRecHeader <= static_cast<std::uint64_t>(end)) {
        RecHeader rh{};
        std::fseek(mFile, static_cast<long>(pos), SEEK_SET);
        if (std::fread(&rh, 1, kRecHeader, mFile) != kRecHeader || rh.magic != kMagic || rh.len > kMaxPayload ||
            pos + kRecHeader + rh.len > static_cast<std::uint64_t>(end))
            break;
        payload.resize(rh.len);
        if (rh.len && std::fread(payload.data(), 1, rh.len, mFile) != rh.len) break;
        if (crcOf(payload) != rh.crc) break;
        const std::uint64_t payloadOff = pos + kRecHeader;
        if (rh.type == kTypeSkin) {
            if (auto e = decodeSkin(payload)) mSkins[rh.key] = std::move(*e);
        } else if (rh.type == kTypeGeo) {
            if (auto it = mGeo.find(rh.key); it != mGeo.end()) mLiveBytes -= it->second.len + kRecHeader;
            mGeo[rh.key] = GeoSlot{payloadOff, rh.len, ++mClock};
            mLiveBytes += rh.len + kRecHeader;
        }
        pos = payloadOff + rh.len;
    }
    if (pos < static_cast<std::uint64_t>(end)) {
        mStats.recoveredBytes = static_cast<std::uint32_t>(static_cast<std::uint64_t>(end) - pos);
        std::fflush(mFile);
        std::error_code ec;
        std::filesystem::resize_file(mPath, pos, ec);
    }
    mSize = pos;
    return true;
}

void SkinDb::close() {
    {
        std::lock_guard q(mQueueMutex);
        mStop = true;
    }
    mQueueCv.notify_all();
    if (mWriter.joinable()) mWriter.join();
    std::lock_guard lock(mMutex);
    if (mFile) {
        std::fflush(mFile);
        std::fclose(mFile);
        mFile = nullptr;
    }
    mStats.open = false;
    mGeo.clear();
    mSkins.clear();
}

bool SkinDb::isOpen() const {
    std::lock_guard lock(mMutex);
    return mFile != nullptr;
}

void SkinDb::setLimitBytes(std::size_t bytes) {
    std::lock_guard lock(mMutex);
    mLimit = std::max<std::size_t>(bytes, 1u << 20);
}

void SkinDb::setEnabled(bool enabled) {
    std::lock_guard lock(mMutex);
    mEnabled = enabled;
}

bool SkinDb::appendLocked(std::uint8_t type, std::uint64_t key, std::string_view payload, std::uint64_t* payloadOffset) {
    if (!mFile) return false;
    RecHeader rh{kMagic, type, 0, 0, key, static_cast<std::uint32_t>(payload.size()), crcOf(payload)};
    std::fseek(mFile, static_cast<long>(mSize), SEEK_SET);
    if (std::fwrite(&rh, 1, kRecHeader, mFile) != kRecHeader) return false;
    if (!payload.empty() && std::fwrite(payload.data(), 1, payload.size(), mFile) != payload.size()) return false;
    std::fflush(mFile);
    if (payloadOffset) *payloadOffset = mSize + kRecHeader;
    mSize += kRecHeader + payload.size();
    ++mStats.writes;
    return true;
}

std::optional<std::string> SkinDb::getGeometry(std::uint64_t key) {
    std::lock_guard lock(mMutex);
    if (!mFile || !mEnabled) return std::nullopt;
    auto it = mGeo.find(key);
    if (it == mGeo.end()) {
        ++mStats.misses;
        return std::nullopt;
    }
    std::string payload(it->second.len, '\0');
    std::fseek(mFile, static_cast<long>(it->second.offset), SEEK_SET);
    if (std::fread(payload.data(), 1, payload.size(), mFile) != payload.size() || payload.size() < 4) {
        mGeo.erase(it);
        ++mStats.misses;
        return std::nullopt;
    }
    std::uint32_t raw = 0;
    std::memcpy(&raw, payload.data(), 4);
    auto text = inflateText(std::string_view(payload).substr(4), raw);
    if (!text) {
        mGeo.erase(it);
        ++mStats.misses;
        return std::nullopt;
    }
    it->second.lastUse = ++mClock;
    ++mStats.hits;
    return text;
}

void SkinDb::putGeometry(std::uint64_t key, std::string_view json) {
    {
        std::lock_guard lock(mMutex);
        if (!mFile || !mEnabled || mGeo.count(key)) return;
    }
    auto packed = deflateText(json);
    if (!packed) return;
    {
        std::lock_guard q(mQueueMutex);
        mQueue.push_back({kTypeGeo, key, std::move(*packed)});
    }
    mQueueCv.notify_one();
}

void SkinDb::putSkin(const SkinEntry& in) {
    SkinEntry e = in;
    const std::uint64_t key = skinKey(e.skinId, e.contentHash);
    {
        std::lock_guard lock(mMutex);
        if (!mFile || !mEnabled) return;
        auto it = mSkins.find(key);
        e.seen = (it != mSkins.end() ? it->second.seen : 0) + 1;
        if (e.lastSeen == 0) e.lastSeen = nowSeconds();
        const bool same = it != mSkins.end() && it->second.status == e.status && it->second.cubes == e.cubes &&
                          it->second.local == e.local && e.lastSeen - it->second.lastSeen < 3600;
        mSkins[key] = e;
        if (same) return;  // only persist meaningful changes (or hourly "last seen")
    }
    {
        std::lock_guard q(mQueueMutex);
        mQueue.push_back({kTypeSkin, key, encodeSkin(e)});
    }
    mQueueCv.notify_one();
}

std::optional<SkinEntry> SkinDb::findSkin(std::string_view skinId, std::uint64_t contentHash) const {
    std::lock_guard lock(mMutex);
    auto it = mSkins.find(skinKey(skinId, contentHash));
    if (it == mSkins.end()) return std::nullopt;
    return it->second;
}

std::vector<SkinEntry> SkinDb::recentSkins(std::size_t max) const {
    std::vector<SkinEntry> v;
    {
        std::lock_guard lock(mMutex);
        v.reserve(mSkins.size());
        for (const auto& [k, e] : mSkins) v.push_back(e);
    }
    std::sort(v.begin(), v.end(), [](const SkinEntry& a, const SkinEntry& b) {
        if (a.local != b.local) return a.local;
        return a.lastSeen > b.lastSeen;
    });
    if (v.size() > max) v.resize(max);
    return v;
}

void SkinDb::compactLocked() {
    if (!mFile) return;
    const std::filesystem::path tmp = mPath.string() + ".tmp";
    std::FILE* out = std::fopen(tmp.string().c_str(), "w+b");
    if (!out) return;
    std::fwrite(kHeader, 1, sizeof kHeader, out);
    std::uint64_t size = sizeof kHeader;
    auto write = [&](std::uint8_t type, std::uint64_t key, std::string_view payload) -> std::uint64_t {
        RecHeader rh{kMagic, type, 0, 0, key, static_cast<std::uint32_t>(payload.size()), crcOf(payload)};
        std::fwrite(&rh, 1, kRecHeader, out);
        std::fwrite(payload.data(), 1, payload.size(), out);
        const std::uint64_t off = size + kRecHeader;
        size += kRecHeader + payload.size();
        return off;
    };
    for (const auto& [key, e] : mSkins) write(kTypeSkin, key, encodeSkin(e));
    std::vector<std::pair<std::uint64_t, GeoSlot>> geos(mGeo.begin(), mGeo.end());
    std::sort(geos.begin(), geos.end(), [](const auto& a, const auto& b) { return a.second.lastUse > b.second.lastUse; });
    std::unordered_map<std::uint64_t, GeoSlot> kept;
    const std::uint64_t budget = mLimit * 3 / 4;  // leave room so compaction is not immediate again
    std::string payload;
    std::uint64_t live = 0;
    for (const auto& [key, slot] : geos) {
        if (size + slot.len + kRecHeader > budget) continue;
        payload.resize(slot.len);
        std::fseek(mFile, static_cast<long>(slot.offset), SEEK_SET);
        if (std::fread(payload.data(), 1, slot.len, mFile) != slot.len) continue;
        kept[key] = GeoSlot{write(kTypeGeo, key, payload), slot.len, slot.lastUse};
        live += slot.len + kRecHeader;
    }
    std::fflush(out);
    std::fclose(out);
    std::fclose(mFile);
    mFile = nullptr;
    std::error_code ec;
    std::filesystem::rename(tmp, mPath, ec);
    mFile = std::fopen(mPath.string().c_str(), "r+b");
    if (!mFile || ec) {
        // Rename failed: fall back to an empty database.
        if (mFile) std::fclose(mFile);
        mFile = std::fopen(mPath.string().c_str(), "w+b");
        if (mFile) std::fwrite(kHeader, 1, sizeof kHeader, mFile);
        mGeo.clear();
        mSize = sizeof kHeader;
        mLiveBytes = 0;
        return;
    }
    mGeo = std::move(kept);
    mSize = size;
    mLiveBytes = live;
    ++mStats.compactions;
}

void SkinDb::writerLoop() {
    for (;;) {
        Pending p;
        {
            std::unique_lock q(mQueueMutex);
            mQueueCv.wait(q, [&] { return mStop || !mQueue.empty(); });
            if (mQueue.empty()) {
                mBusy = false;
                mIdleCv.notify_all();
                if (mStop) return;
                continue;
            }
            p = std::move(mQueue.front());
            mQueue.pop_front();
            mBusy = true;
        }
        {
            std::lock_guard lock(mMutex);
            std::uint64_t off = 0;
            if (p.type == kTypeGeo && mGeo.count(p.key)) {
                // already stored by an earlier queued write
            } else if (appendLocked(p.type, p.key, p.payload, &off) && p.type == kTypeGeo) {
                mGeo[p.key] = GeoSlot{off, static_cast<std::uint32_t>(p.payload.size()), ++mClock};
                mLiveBytes += p.payload.size() + kRecHeader;
            }
            if (mSize > mLimit || (mSize > (4u << 20) && mLiveBytes * 2 < mSize)) compactLocked();
        }
        {
            std::lock_guard q(mQueueMutex);
            if (mQueue.empty()) {
                mBusy = false;
                mIdleCv.notify_all();
            }
        }
    }
}

void SkinDb::flush() {
    std::unique_lock q(mQueueMutex);
    mIdleCv.wait_for(q, std::chrono::seconds(5), [&] { return mQueue.empty() && !mBusy; });
}

void SkinDb::clear() {
    flush();
    std::lock_guard lock(mMutex);
    if (!mFile) return;
    std::fclose(mFile);
    mFile = std::fopen(mPath.string().c_str(), "w+b");
    if (mFile) {
        std::fwrite(kHeader, 1, sizeof kHeader, mFile);
        std::fflush(mFile);
    }
    mGeo.clear();
    mSkins.clear();
    mSize = sizeof kHeader;
    mLiveBytes = 0;
}

SkinDb::Stats SkinDb::stats() const {
    std::lock_guard lock(mMutex);
    Stats s = mStats;
    s.open = mFile != nullptr;
    s.enabled = mEnabled;
    s.skins = mSkins.size();
    s.skins3d = static_cast<std::size_t>(
        std::count_if(mSkins.begin(), mSkins.end(), [](const auto& kv) { return kv.second.voxelized; }));
    s.geometries = mGeo.size();
    s.fileBytes = mSize;
    s.limitBytes = mLimit;
    return s;
}

} // namespace skinlayers
