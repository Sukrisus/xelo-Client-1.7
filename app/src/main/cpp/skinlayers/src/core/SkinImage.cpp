#include "skinlayers/core/SkinImage.hpp"

#include <cstring>

namespace skinlayers {

std::uint64_t fnv1a64(const void* data, std::size_t size, std::uint64_t seed) noexcept {
    const auto* p = static_cast<const std::uint8_t*>(data);
    std::uint64_t h = seed;
    for (std::size_t i = 0; i < size; ++i) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

std::uint64_t fnv1a64(std::span<const std::uint8_t> bytes, std::uint64_t seed) noexcept {
    return fnv1a64(bytes.data(), bytes.size(), seed);
}

bool validSkinSize(int w, int h) noexcept {
    if (w != 64 && w != 128 && w != 256) return false;
    return h == w || h == w / 2;
}

std::optional<SkinImage> SkinImage::fromRaw(std::span<const std::uint8_t> data, int width, int height,
                                            int bytesPerPixel, std::size_t rowStride) {
    if (!validSkinSize(width, height)) return std::nullopt;
    if (bytesPerPixel != 4 && bytesPerPixel != 3) return std::nullopt;
    const std::size_t rowBytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(bytesPerPixel);
    if (rowStride < rowBytes) return std::nullopt;
    if (data.size() < rowStride * static_cast<std::size_t>(height - 1) + rowBytes) return std::nullopt;

    SkinImage img;
    img.mW = width;
    img.mH = height;
    img.mPixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    for (int v = 0; v < height; ++v) {
        const std::uint8_t* row = data.data() + rowStride * static_cast<std::size_t>(v);
        std::uint8_t* dst = img.mPixels.data() + img.index(0, v);
        if (bytesPerPixel == 4) {
            std::memcpy(dst, row, rowBytes);
            continue;
        }
        for (int u = 0; u < width; ++u, dst += 4, row += 3) {
            dst[0] = row[0];
            dst[1] = row[1];
            dst[2] = row[2];
            dst[3] = 0xFF;
        }
    }
    img.rehash();
    return img;
}

std::optional<SkinImage> SkinImage::fromRgba(std::span<const std::uint8_t> rgba, int width, int height) {
    return fromRaw(rgba, width, height, 4, static_cast<std::size_t>(width) * 4);
}

void SkinImage::rehash() noexcept {
    mHash = fnv1a64(mPixels.data(), mPixels.size());
    const std::uint32_t dims[2] = {static_cast<std::uint32_t>(mW), static_cast<std::uint32_t>(mH)};
    mHash = fnv1a64(dims, sizeof dims, mHash);
}

} // namespace skinlayers
