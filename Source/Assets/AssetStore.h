#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Soup {
class Bus;
}

namespace Assets {

struct Entry;

// Runtime side of the asset pipeline: resolves every manifest entry to a
// file through an ordered search-path list and holds the bytes in memory.
//
// Search order is overlays first, the base Assets/ root last, so a mod
// directory added with AddOverlayDirectory() can replace any single blob
// by shipping a file at the same <Game>/<name>.bin relative path. That's
// the whole mod hook for now (deliberately stubbed -- no pack format, no
// discovery, nothing calls AddOverlayDirectory yet).
class AssetStore {
public:
    explicit AssetStore(std::filesystem::path assetsRoot);

    void AddOverlayDirectory(const std::filesystem::path& dir); // searched before the root
    const std::filesystem::path& Root() const { return root_; }

    // Manifest entries with no file in any search path -- non-empty means
    // the ROM import has to run (again) before the game can start.
    std::vector<const Entry*> MissingEntries() const;

    // Reads every entry's file. Fails (with a reason) on the first missing
    // or unreadable file; RomRange entries must match their manifest size
    // exactly, so a stale/foreign file can't silently "succeed".
    bool LoadAll(std::string& errorOut);

    const std::vector<uint8_t>* Find(std::string_view name) const;
    // Copies exactly `size` bytes of `name`; false if absent or a different size.
    bool CopyExact(std::string_view name, uint8_t* dest, size_t size) const;

    // Installs every ROM-resident blob (RomRange and SpcUploadStream
    // entries) into the bus's sparse ROM at its original address, so
    // ported code and DMA can address them the way the original did.
    void MapOntoBus(Soup::Bus& bus) const;

private:
    std::filesystem::path Resolve(const Entry& entry) const; // first search path that has it, else empty

    std::filesystem::path root_;
    std::vector<std::filesystem::path> overlays_;
    std::unordered_map<std::string, std::vector<uint8_t>> blobs_;
};

} // namespace Assets
