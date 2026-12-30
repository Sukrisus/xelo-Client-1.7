#pragma once
// Thread-safe LRU cache of generated geometry documents, bounded by bytes.

#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace skinlayers {

class MeshCache {
public:
    using Text = std::shared_ptr<const std::string>;

    void setLimitBytes(std::size_t bytes);
    void setEnabled(bool enabled);
    [[nodiscard]] Text find(std::uint64_t key);
    void put(std::uint64_t key, Text text);
    void clear();

    struct Stats {
        std::size_t entries = 0;
        std::size_t bytes = 0;
        std::size_t limit = 0;
        std::uint64_t hits = 0;
        std::uint64_t misses = 0;
        bool enabled = true;
    };
    [[nodiscard]] Stats stats() const;

private:
    void evictLocked();
    struct Entry {
        std::uint64_t key;
        Text text;
    };
    mutable std::mutex mMutex;
    std::list<Entry> mLru;  // front = most recent
    std::unordered_map<std::uint64_t, std::list<Entry>::iterator> mIndex;
    std::size_t mBytes = 0;
    std::size_t mLimit = 16u << 20;
    bool mEnabled = true;
    std::uint64_t mHits = 0, mMisses = 0;
};

} // namespace skinlayers
