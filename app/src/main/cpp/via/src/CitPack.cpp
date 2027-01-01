#include "CitPack.h"

#include <nlohmann/json.hpp>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <set>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace citpack {
namespace {

namespace fs = std::filesystem;
using Json = nlohmann::json;

constexpr std::size_t kMaxManifestBytes = 1024 * 1024;
constexpr std::size_t kMaxPropertiesBytes = 1024 * 1024;
constexpr std::size_t kMaxTextureBytes = 16 * 1024 * 1024;
constexpr std::size_t kMaxTextureBytesTotal = 64 * 1024 * 1024;
constexpr std::size_t kMaxPackEntries = 8192;
constexpr std::size_t kMaxDiagnostics = 128;

bool safeRelativePath(std::string_view path) {
    if (path.empty() || path.size() > 4096 || path.front() == '/' ||
        path.find('\\') != std::string_view::npos) {
        return false;
    }
    std::size_t begin = 0;
    while (begin <= path.size()) {
        const std::size_t end = path.find('/', begin);
        const std::string_view part = path.substr(
            begin, end == std::string_view::npos ? std::string_view::npos : end - begin);
        if (part.empty() || part == "." || part == "..") return false;
        for (unsigned char c : part) {
            if (c < 0x20 || c == 0x7f) return false;
        }
        if (end == std::string_view::npos) break;
        begin = end + 1;
    }
    return true;
}

std::string lower(std::string value) {
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

std::uint16_t u16(const unsigned char* p) {
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

std::uint32_t u32(const unsigned char* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

bool readFile(const fs::path& path, std::size_t limit, std::string& out) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec) || ec) return false;
    const auto size = fs::file_size(path, ec);
    if (ec || size > limit) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.resize(static_cast<std::size_t>(size));
    if (size != 0) in.read(out.data(), static_cast<std::streamsize>(size));
    return static_cast<bool>(in) || in.eof();
}

class FolderAssets final : public AssetSource {
public:
    explicit FolderAssets(fs::path root) : mRoot(std::move(root)), mName(mRoot.filename().string()) {}

    bool ok() const override {
        std::error_code ec;
        return fs::is_directory(mRoot, ec) && !ec;
    }
    std::string name() const override { return mName; }

    std::optional<std::string> read(std::string_view path) const override {
        if (!safeRelativePath(path)) return std::nullopt;
        std::string out;
        if (!readFile(mRoot / fs::path(std::string(path)), kMaxTextureBytes, out)) {
            // manifests and properties have a smaller limit; retry with the
            // appropriate cap without ever reading an unbounded file.
            if (!readFile(mRoot / fs::path(std::string(path)), kMaxManifestBytes, out)) {
                return std::nullopt;
            }
        }
        return out;
    }

    std::vector<std::string> list(std::string_view prefix) const override {
        std::vector<std::string> out;
        std::string prefixPath(prefix);
        if (prefixPath.ends_with('/')) prefixPath.pop_back();
        if (!ok() || !safeRelativePath(prefixPath)) return out;
        std::error_code ec;
        fs::recursive_directory_iterator it(mRoot, fs::directory_options::skip_permission_denied, ec), end;
        for (; it != end && out.size() < kMaxPackEntries; it.increment(ec)) {
            if (ec) {
                ec.clear();
                continue;
            }
            if (!it->is_regular_file(ec) || ec) {
                ec.clear();
                continue;
            }
            const fs::path relative = fs::relative(it->path(), mRoot, ec);
            if (ec) {
                ec.clear();
                continue;
            }
            const std::string name = relative.generic_string();
            if (name.starts_with(prefix)) out.push_back(name);
        }
        std::sort(out.begin(), out.end());
        return out;
    }

private:
    fs::path mRoot;
    std::string mName;
};

class ZipAssets final : public AssetSource {
public:
    explicit ZipAssets(fs::path file) : mFile(std::move(file)), mName(mFile.filename().string()) {
        mIn.open(mFile, std::ios::binary);
        if (!mIn) return;
        mIn.seekg(0, std::ios::end);
        const std::streamoff end = mIn.tellg();
        if (end < 22) return;
        const std::uint64_t total = static_cast<std::uint64_t>(end);
        const std::size_t tailSize = static_cast<std::size_t>(std::min<std::uint64_t>(total, 65557));
        std::vector<unsigned char> tail(tailSize);
        mIn.seekg(static_cast<std::streamoff>(total - tailSize));
        mIn.read(reinterpret_cast<char*>(tail.data()), static_cast<std::streamsize>(tailSize));
        if (!mIn) return;

        std::int64_t eocd = -1;
        for (std::int64_t i = static_cast<std::int64_t>(tailSize) - 22; i >= 0; --i) {
            if (u32(tail.data() + i) == 0x06054b50u) {
                eocd = i;
                break;
            }
        }
        if (eocd < 0 || static_cast<std::size_t>(eocd) + 22 > tail.size()) return;
        const unsigned char* e = tail.data() + eocd;
        const std::uint32_t cdSize = u32(e + 12);
        const std::uint32_t cdOffset = u32(e + 16);
        if (static_cast<std::uint64_t>(cdOffset) + cdSize > total || cdSize > 64 * 1024 * 1024) return;
        std::vector<unsigned char> central(cdSize);
        mIn.seekg(static_cast<std::streamoff>(cdOffset));
        if (cdSize != 0) mIn.read(reinterpret_cast<char*>(central.data()), cdSize);
        if (!mIn) return;

        for (std::size_t at = 0; at + 46 <= central.size();) {
            if (u32(central.data() + at) != 0x02014b50u) {
                ++at;
                continue;
            }
            const std::uint16_t method = u16(central.data() + at + 10);
            const std::uint32_t compressed = u32(central.data() + at + 20);
            const std::uint32_t uncompressed = u32(central.data() + at + 24);
            const std::uint16_t nameLength = u16(central.data() + at + 28);
            const std::uint16_t extraLength = u16(central.data() + at + 30);
            const std::uint16_t commentLength = u16(central.data() + at + 32);
            const std::uint32_t local = u32(central.data() + at + 42);
            const std::uint32_t crc = u32(central.data() + at + 16);
            const std::size_t next = at + 46 + static_cast<std::size_t>(nameLength) +
                                     extraLength + commentLength;
            if (next > central.size()) break;
            std::string name(reinterpret_cast<const char*>(central.data() + at + 46), nameLength);
            at = next;
            for (char& c : name) if (c == '\\') c = '/';
            if (name.empty() || name.front() == '/' || name.ends_with('/') ||
                !safeRelativePath(name) || (method != 0 && method != 8) ||
                compressed == 0xffffffffu || uncompressed == 0xffffffffu ||
                uncompressed > kMaxTextureBytes || compressed > kMaxTextureBytes) {
                continue;
            }
            if (mEntries.size() >= kMaxPackEntries) break;
            mEntries[name] = Entry{local, compressed, uncompressed, method, crc};
            mNames.push_back(name);
        }
        std::sort(mNames.begin(), mNames.end());
        mOk = true;
    }

    bool ok() const override { return mOk; }
    std::string name() const override { return mName; }

    std::optional<std::string> read(std::string_view path) const override {
        if (!mOk || !safeRelativePath(path)) return std::nullopt;
        const auto it = mEntries.find(std::string(path));
        if (it == mEntries.end()) return std::nullopt;
        const Entry& entry = it->second;
        std::string packed(entry.compressed, '\0');
        {
            std::lock_guard lock(mMutex);
            mIn.clear();
            mIn.seekg(static_cast<std::streamoff>(entry.localHeader));
            unsigned char head[30]{};
            mIn.read(reinterpret_cast<char*>(head), sizeof(head));
            if (!mIn || u32(head) != 0x04034b50u) return std::nullopt;
            const std::uint64_t dataOffset = entry.localHeader + 30ull +
                u16(head + 26) + u16(head + 28);
            mIn.seekg(static_cast<std::streamoff>(dataOffset));
            if (entry.compressed != 0)
                mIn.read(packed.data(), static_cast<std::streamsize>(entry.compressed));
            if (!mIn) return std::nullopt;
        }

        if (entry.method == 0) {
            if (entry.compressed != entry.uncompressed) return std::nullopt;
            if (!validCrc(entry, packed)) return std::nullopt;
            return packed;
        }

        std::string out;
        out.reserve(entry.uncompressed);
        z_stream stream{};
        if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) return std::nullopt;
        stream.next_in = reinterpret_cast<Bytef*>(packed.data());
        stream.avail_in = static_cast<uInt>(packed.size());
        std::array<unsigned char, 16384> buffer{};
        int status = Z_OK;
        while (status == Z_OK || status == Z_BUF_ERROR) {
            stream.next_out = buffer.data();
            stream.avail_out = static_cast<uInt>(buffer.size());
            status = inflate(&stream, Z_NO_FLUSH);
            const std::size_t produced = buffer.size() - stream.avail_out;
            if (produced > entry.uncompressed || out.size() + produced > entry.uncompressed) {
                inflateEnd(&stream);
                return std::nullopt;
            }
            out.append(reinterpret_cast<const char*>(buffer.data()), produced);
            if (status == Z_STREAM_END) break;
            if (status != Z_OK && status != Z_BUF_ERROR) {
                inflateEnd(&stream);
                return std::nullopt;
            }
            if (stream.avail_in == 0 && stream.avail_out != 0) break;
        }
        inflateEnd(&stream);
        if (status != Z_STREAM_END || out.size() != entry.uncompressed || !validCrc(entry, out)) {
            return std::nullopt;
        }
        return out;
    }

    std::vector<std::string> list(std::string_view prefix) const override {
        std::vector<std::string> out;
        if (!mOk) return out;
        const auto it = std::lower_bound(mNames.begin(), mNames.end(), std::string(prefix));
        for (auto current = it; current != mNames.end() && current->starts_with(prefix); ++current) {
            out.push_back(*current);
        }
        return out;
    }

private:
    struct Entry {
        std::uint64_t localHeader = 0;
        std::uint32_t compressed = 0;
        std::uint32_t uncompressed = 0;
        std::uint16_t method = 0;
        std::uint32_t crc = 0;
    };

    static bool validCrc(const Entry& entry, const std::string& bytes) {
        if (entry.crc == 0) return true;
        if (bytes.size() > std::numeric_limits<uInt>::max()) return false;
        return crc32(0L, reinterpret_cast<const Bytef*>(bytes.data()),
                     static_cast<uInt>(bytes.size())) == entry.crc;
    }

    fs::path mFile;
    std::string mName;
    mutable std::ifstream mIn;
    mutable std::mutex mMutex;
    std::unordered_map<std::string, Entry> mEntries;
    std::vector<std::string> mNames;
    bool mOk = false;
};

std::string normalizedUuid(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    value = value.substr(first, last - first + 1);
    if (value.size() >= 2 && value.front() == '{' && value.back() == '}') {
        value = value.substr(1, value.size() - 2);
    }
    return lower(value);
}

std::optional<std::string> manifestUuid(const AssetSource& source) {
    const auto text = source.read("manifest.json");
    if (!text || text->size() > kMaxManifestBytes) return std::nullopt;
    try {
        const Json root = Json::parse(*text);
        if (!root.is_object()) return std::nullopt;
        const Json* identity = &root;
        const auto header = root.find("header");
        if (header != root.end() && header->is_object()) identity = &*header;
        const auto it = identity->find("uuid");
        if (it == identity->end() || !it->is_string()) return std::nullopt;
        const std::string uuid = normalizedUuid(it->get<std::string>());
        if (uuid.empty()) return std::nullopt;
        return uuid;
    } catch (...) {
        return std::nullopt;
    }
}

std::vector<std::string> activeUuids(const std::string& gameFilesDir, std::string& error) {
    const fs::path game(gameFilesDir);
    const std::array<fs::path, 2> candidates{
        game / "minecraftpe" / "global_resource_packs.json",
        game / "global_resource_packs.json"};
    std::string text;
    bool found = false;
    for (const fs::path& path : candidates) {
        if (readFile(path, 4 * 1024 * 1024, text)) {
            found = true;
            break;
        }
    }
    if (!found) {
        error = "active resource-pack list is unavailable: global_resource_packs.json was not found";
        return {};
    }
    try {
        const Json root = Json::parse(text);
        if (!root.is_array()) {
            error = "global_resource_packs.json root must be an array";
            return {};
        }
        std::vector<std::string> result;
        std::unordered_set<std::string> seen;
        for (const Json& entry : root) {
            std::string uuid;
            if (entry.is_string()) {
                uuid = normalizedUuid(entry.get<std::string>());
            } else if (entry.is_object()) {
                for (const char* key : {"uuid", "pack_uuid", "pack_id"}) {
                    const auto it = entry.find(key);
                    if (it != entry.end() && it->is_string()) {
                        uuid = normalizedUuid(it->get<std::string>());
                        if (!uuid.empty()) break;
                    }
                }
            }
            if (!uuid.empty() && seen.insert(uuid).second) result.push_back(uuid);
        }
        return result;
    } catch (const std::exception& e) {
        error = std::string("global_resource_packs.json could not be parsed: ") + e.what();
        return {};
    } catch (...) {
        error = "global_resource_packs.json could not be parsed";
        return {};
    }
}

std::uint64_t fnv1a(std::string_view value, std::uint64_t hash = 1469598103934665603ull) {
    for (unsigned char c : value) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

std::string safeLayerName(std::string value) {
    std::string out;
    for (unsigned char c : value) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok) continue;
        out.push_back(static_cast<char>(c));
    }
    if (out.empty() || out.size() > 48) out = "layer";
    return out;
}

std::string atlasKeyFor(const std::string& uuid, const std::string& file,
                        const std::string& texture, std::unordered_set<std::string>& used) {
    const std::uint64_t hash = fnv1a(uuid + "|" + file + "|" + texture);
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "cit_%016llx",
                  static_cast<unsigned long long>(hash));
    std::string key = buffer;
    for (unsigned salt = 1; used.contains(key); ++salt) {
        key = std::string(buffer) + "_" + std::to_string(salt);
    }
    used.insert(key);
    return key;
}

void addDiagnostic(LoadResult& result, std::string message) {
    if (result.diagnostics.size() < kMaxDiagnostics) {
        result.diagnostics.push_back(std::move(message));
    }
}

void loadPack(const std::shared_ptr<AssetSource>& source, const std::string& uuid,
              LoadResult& result, std::unordered_set<std::string>& usedKeys,
              std::size_t& textureBytes) {
    const std::vector<std::string> files = source->list("assets/");
    for (const std::string& file : files) {
        if (!file.ends_with(".properties") ||
            file.find("/optifine/ctm/") != std::string::npos ||
            file.find("/mcpatcher/ctm/") != std::string::npos ||
            (file.find("/optifine/cit/") == std::string::npos &&
             file.find("/mcpatcher/cit/") == std::string::npos)) {
            continue;
        }
        const auto text = source->read(file);
        if (!text || text->size() > kMaxPropertiesBytes) {
            addDiagnostic(result, source->name() + ": CIT properties unreadable: " + file);
            continue;
        }
        std::string error;
        auto parsed = Ts::cit::parse(file, *text, error);
        if (!parsed) {
            addDiagnostic(result, source->name() + ": " + file + ": " + error);
            continue;
        }
        Ts::cit::Rule& rule = *parsed;
        if (rule.items.empty()) {
            addDiagnostic(result, source->name() + ": no items in " + file);
            continue;
        }
        std::string mainTexture = rule.texture;
        if (mainTexture.empty() && !rule.layeredTextures.empty()) {
            mainTexture = rule.layeredTextures.begin()->second;
        }
        if (mainTexture.empty() || !mainTexture.ends_with(".png") ||
            !mainTexture.starts_with("assets/")) {
            addDiagnostic(result, source->name() + ": model-only or unsupported CIT texture in " + file);
            continue;
        }
        const auto mainBytes = source->read(mainTexture);
        if (!mainBytes || mainBytes->empty() || mainBytes->size() > kMaxTextureBytes) {
            addDiagnostic(result, source->name() + ": missing CIT texture " + mainTexture);
            continue;
        }
        if (rule.texture.empty()) rule.texture = mainTexture;

        const std::string atlasKey = atlasKeyFor(uuid, file, mainTexture, usedKeys);
        std::unordered_map<std::string, std::string> pending;
        std::size_t pendingBytes = mainBytes->size();
        pending.emplace("textures/items/" + atlasKey, *mainBytes);
        for (auto it = rule.layeredTextures.begin(); it != rule.layeredTextures.end();) {
            const std::string layerName = it->first;
            const std::string layerPath = it->second;
            if (!layerPath.ends_with(".png") || !layerPath.starts_with("assets/")) {
                it = rule.layeredTextures.erase(it);
                continue;
            }
            const auto layerBytes = source->read(layerPath);
            if (!layerBytes || layerBytes->empty() || layerBytes->size() > kMaxTextureBytes) {
                addDiagnostic(result, source->name() + ": missing CIT layer " + layerPath);
                it = rule.layeredTextures.erase(it);
                continue;
            }
            const std::string layerKey = atlasKey + "_layer_" + safeLayerName(layerName);
            pendingBytes += layerBytes->size();
            pending.emplace("textures/items/" + layerKey, *layerBytes);
            ++it;
        }
        if (pendingBytes > kMaxTextureBytes ||
            textureBytes + pendingBytes > kMaxTextureBytesTotal) {
            addDiagnostic(result, source->name() + ": CIT texture budget exceeded for " + file);
            continue;
        }
        textureBytes += pendingBytes;
        for (auto& [path, bytes] : pending) result.textures.emplace(path, std::move(bytes));
        for (const std::string& warning : rule.warnings) {
            addDiagnostic(result, source->name() + ": " + file + ": " + warning);
        }
        rule.atlasKey = atlasKey;
        result.rules.push_back(std::move(rule));
    }
}

}  // namespace

std::shared_ptr<AssetSource> openAssetSource(const std::string& path) {
    std::error_code ec;
    const fs::path file(path);
    if (fs::is_directory(file, ec) && !ec) {
        auto source = std::make_shared<FolderAssets>(file);
        return source->ok() ? source : nullptr;
    }
    if (fs::is_regular_file(file, ec) && !ec) {
        auto source = std::make_shared<ZipAssets>(file);
        return source->ok() ? source : nullptr;
    }
    return nullptr;
}

LoadResult loadActivePacks(const std::string& gameFilesDir) {
    LoadResult result;
    if (gameFilesDir.empty()) {
        result.error = "game files directory is empty";
        return result;
    }
    const std::vector<std::string> active = activeUuids(gameFilesDir, result.error);
    if (!result.error.empty()) return result;

    const fs::path packsDir = fs::path(gameFilesDir) / "resource_packs";
    std::error_code ec;
    if (!fs::is_directory(packsDir, ec) || ec) {
        result.ok = true;
        addDiagnostic(result, "resource_packs directory is unavailable; no CIT rules loaded");
        return result;
    }
    std::vector<fs::path> paths;
    for (fs::directory_iterator it(packsDir, ec), end; it != end; it.increment(ec)) {
        if (ec) {
            ec.clear();
            continue;
        }
        if (it->is_directory(ec) || it->is_regular_file(ec)) paths.push_back(it->path());
    }
    std::sort(paths.begin(), paths.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });

    const std::unordered_set<std::string> activeSet(active.begin(), active.end());
    std::unordered_set<std::string> usedKeys;
    std::size_t textureBytes = 0;
    std::unordered_set<std::string> foundActive;
    for (const fs::path& path : paths) {
        const auto source = openAssetSource(path.string());
        if (!source) continue;
        const auto uuid = manifestUuid(*source);
        if (!uuid || !activeSet.contains(*uuid)) continue;
        foundActive.insert(*uuid);
        loadPack(source, *uuid, result, usedKeys, textureBytes);
    }
    for (const std::string& uuid : active) {
        if (!foundActive.contains(uuid)) {
            addDiagnostic(result, "active pack UUID was not found: " + uuid);
        }
    }
    result.ok = true;
    return result;
}

std::string fingerprint(const std::string& gameFilesDir) {
    std::uint64_t hash = 1469598103934665603ull;
    auto mix = [&hash](std::string_view value) { hash = fnv1a(value, hash); };
    const fs::path game(gameFilesDir);
    for (const fs::path& path : {game / "minecraftpe" / "global_resource_packs.json",
                                 game / "global_resource_packs.json"}) {
        std::string text;
        if (readFile(path, 4 * 1024 * 1024, text)) {
            mix("global:"); mix(path.generic_string()); mix(text);
        } else {
            mix("missing:"); mix(path.generic_string());
        }
    }
    const fs::path packsDir = game / "resource_packs";
    std::error_code ec;
    std::vector<fs::path> roots;
    for (fs::directory_iterator it(packsDir, ec), end; it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        roots.push_back(it->path());
    }
    std::sort(roots.begin(), roots.end());
    const std::size_t rootCount = std::min(roots.size(), kMaxPackEntries);
    bool unstable = roots.size() > rootCount;
    if (unstable) mix("too-many-packs");
    for (std::size_t rootIndex = 0; rootIndex < rootCount; ++rootIndex) {
        const fs::path& root = roots[rootIndex];
        mix("pack:"); mix(root.generic_string());
        if (fs::is_regular_file(root, ec) && !ec) {
            const auto size = fs::file_size(root, ec);
            const auto time = fs::last_write_time(root, ec);
            mix(std::to_string(static_cast<unsigned long long>(size)));
            mix(std::to_string(static_cast<long long>(time.time_since_epoch().count())));
            continue;
        }
        std::vector<fs::path> files;
        bool filesTruncated = false;
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec)) {
            if (ec) { ec.clear(); continue; }
            if (it->is_regular_file(ec) && !ec) {
                if (files.size() >= kMaxPackEntries) {
                    filesTruncated = true;
                    break;
                }
                files.push_back(it->path());
            }
        }
        std::sort(files.begin(), files.end());
        if (filesTruncated) {
            unstable = true;
            mix("too-many-files");
        }
        for (const fs::path& file : files) {
            mix("file:"); mix(file.generic_string());
            const auto size = fs::file_size(file, ec);
            if (!ec) mix(std::to_string(static_cast<unsigned long long>(size)));
            const auto time = fs::last_write_time(file, ec);
            if (!ec) {
                mix(std::to_string(static_cast<long long>(time.time_since_epoch().count())));
            }
        }
    }
    if (unstable) {
        mix(std::to_string(static_cast<long long>(
            std::chrono::steady_clock::now().time_since_epoch().count())));
    }
    char buffer[17]{};
    std::snprintf(buffer, sizeof(buffer), "%016llx", static_cast<unsigned long long>(hash));
    return buffer;
}

std::optional<std::string> findTexture(
    const std::unordered_map<std::string, std::string>& textures,
    std::string_view virtualPath) {
    if (virtualPath.ends_with(".png")) virtualPath.remove_suffix(4);
    if (!virtualPath.starts_with("textures/items/") || !safeRelativePath(virtualPath)) {
        return std::nullopt;
    }
    const auto it = textures.find(std::string(virtualPath));
    if (it == textures.end()) return std::nullopt;
    return it->second;
}

}  // namespace citpack
