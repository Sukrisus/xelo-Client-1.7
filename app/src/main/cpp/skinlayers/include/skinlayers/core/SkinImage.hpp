#pragma once
// Normalized CPU-side skin image: RGBA8, row-major, top-left origin.
// Classic skins are 64x64; HD skins are 128x128 / 256x256; legacy 64x32 is accepted too.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace skinlayers {

class SkinImage {
public:
    static constexpr int kMaxSize = 256;

    // Accepts RGBA8 (4 bytes/px) or RGB8 (3 bytes/px, treated as opaque) data with an explicit
    // row stride. Width must be 64/128/256 and height either equal or half of it.
    static std::optional<SkinImage> fromRaw(std::span<const std::uint8_t> data, int width, int height,
                                            int bytesPerPixel, std::size_t rowStride);
    // Test helper: tightly packed RGBA.
    static std::optional<SkinImage> fromRgba(std::span<const std::uint8_t> rgba, int width, int height);

    [[nodiscard]] int width() const noexcept { return mW; }
    [[nodiscard]] int height() const noexcept { return mH; }
    [[nodiscard]] std::uint8_t alpha(int u, int v) const noexcept {
        return inBounds(u, v) ? mPixels[index(u, v) + 3] : 0;
    }
    [[nodiscard]] bool inBounds(int u, int v) const noexcept { return u >= 0 && v >= 0 && u < mW && v < mH; }
    [[nodiscard]] const std::vector<std::uint8_t>& pixels() const noexcept { return mPixels; }
    [[nodiscard]] std::uint64_t contentHash() const noexcept { return mHash; }

private:
    [[nodiscard]] std::size_t index(int u, int v) const noexcept {
        return (static_cast<std::size_t>(v) * static_cast<std::size_t>(mW) + static_cast<std::size_t>(u)) * 4;
    }
    void rehash() noexcept;

    int mW = 0, mH = 0;
    std::vector<std::uint8_t> mPixels;
    std::uint64_t mHash = 0;
};

bool validSkinSize(int width, int height) noexcept;

// FNV-1a 64-bit, used for cache identities (skin content, geometry text, settings).
std::uint64_t fnv1a64(std::span<const std::uint8_t> bytes, std::uint64_t seed = 0xcbf29ce484222325ull) noexcept;
std::uint64_t fnv1a64(const void* data, std::size_t size, std::uint64_t seed = 0xcbf29ce484222325ull) noexcept;

} // namespace skinlayers
