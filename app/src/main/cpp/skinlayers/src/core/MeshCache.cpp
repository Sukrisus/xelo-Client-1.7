#include "skinlayers/core/MeshCache.hpp"

namespace skinlayers {

void MeshCache::setLimitBytes(std::size_t bytes) {
    std::lock_guard lock(mMutex);
    mLimit = bytes;
    evictLocked();
}

void MeshCache::setEnabled(bool enabled) {
    std::lock_guard lock(mMutex);
    mEnabled = enabled;
    if (!enabled) {
        mLru.clear();
        mIndex.clear();
        mBytes = 0;
    }
}

MeshCache::Text MeshCache::find(std::uint64_t key) {
    std::lock_guard lock(mMutex);
    auto it = mIndex.find(key);
    if (it == mIndex.end()) {
        ++mMisses;
        return nullptr;
    }
    ++mHits;
    mLru.splice(mLru.begin(), mLru, it->second);
    return it->second->text;
}

void MeshCache::put(std::uint64_t key, Text text) {
    if (!text) return;
    std::lock_guard lock(mMutex);
    if (!mEnabled || text->size() > mLimit) return;
    if (auto it = mIndex.find(key); it != mIndex.end()) {
        mBytes -= it->second->text->size();
        mLru.erase(it->second);
        mIndex.erase(it);
    }
    mBytes += text->size();
    mLru.push_front(Entry{key, std::move(text)});
    mIndex[key] = mLru.begin();
    evictLocked();
}

void MeshCache::clear() {
    std::lock_guard lock(mMutex);
    mLru.clear();
    mIndex.clear();
    mBytes = 0;
}

void MeshCache::evictLocked() {
    while (mBytes > mLimit && !mLru.empty()) {
        mBytes -= mLru.back().text->size();
        mIndex.erase(mLru.back().key);
        mLru.pop_back();
    }
}

MeshCache::Stats MeshCache::stats() const {
    std::lock_guard lock(mMutex);
    return {mLru.size(), mBytes, mLimit, mHits, mMisses, mEnabled};
}

} // namespace skinlayers
