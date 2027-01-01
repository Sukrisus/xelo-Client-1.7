#pragma once

#include "Cit.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace citpack {

// A small read-only view of one Bedrock resource pack.  CIT only needs file
// reads and a listing of assets; no Java pack conversion is performed.
class AssetSource {
public:
    virtual ~AssetSource() = default;
    virtual bool ok() const = 0;
    virtual std::string name() const = 0;
    virtual std::optional<std::string> read(std::string_view path) const = 0;
    virtual std::vector<std::string> list(std::string_view prefix) const = 0;
};

struct LoadResult {
    bool ok = false;
    std::string error;
    std::vector<Ts::cit::Rule> rules;
    // Keys are virtual Bedrock texture paths without a .png suffix. Values
    // are the original PNG bytes from the active CIT resource pack.
    std::unordered_map<std::string, std::string> textures;
    std::vector<std::string> diagnostics;
};

// Loads CIT item rules and their referenced textures from active packs below
// <gameFilesDir>/resource_packs. The active UUID list is read from
// <gameFilesDir>/minecraftpe/global_resource_packs.json (with the legacy
// <gameFilesDir>/global_resource_packs.json location accepted as a fallback).
LoadResult loadActivePacks(const std::string& gameFilesDir);

// Stable metadata fingerprint used to avoid rescanning packs on every atlas
// read while still noticing pack activation or file replacement.
std::string fingerprint(const std::string& gameFilesDir);

// Opens a folder or ZIP/MCPACK resource pack. Exposed for host tests and for
// diagnostics; normal callers should use loadActivePacks.
std::shared_ptr<AssetSource> openAssetSource(const std::string& path);

// Returns the bytes for a virtual item texture. Both the extension-less atlas
// spelling and the .png resource spelling are accepted.
std::optional<std::string> findTexture(
    const std::unordered_map<std::string, std::string>& textures,
    std::string_view virtualPath);

}  // namespace citpack
