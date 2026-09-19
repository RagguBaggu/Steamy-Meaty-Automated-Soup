#include "Assets/AssetStore.h"

#include <fstream>

#include "Assets/AssetManifest.h"
#include "Core/Bus.h"

namespace Assets {

AssetStore::AssetStore(std::filesystem::path assetsRoot) : root_(std::move(assetsRoot)) {}

void AssetStore::AddOverlayDirectory(const std::filesystem::path& dir) {
    overlays_.push_back(dir);
}

std::filesystem::path AssetStore::Resolve(const Entry& entry) const {
    std::filesystem::path relative = RelativePath(entry);
    for (const std::filesystem::path& overlay : overlays_) {
        std::filesystem::path candidate = overlay / relative;
        if (std::filesystem::is_regular_file(candidate)) {
            return candidate;
        }
    }
    std::filesystem::path candidate = root_ / relative;
    if (std::filesystem::is_regular_file(candidate)) {
        return candidate;
    }
    return {};
}

std::vector<const Entry*> AssetStore::MissingEntries() const {
    std::vector<const Entry*> missing;
    for (const Entry& entry : Manifest()) {
        if (Resolve(entry).empty()) {
            missing.push_back(&entry);
        }
    }
    return missing;
}

bool AssetStore::LoadAll(std::string& errorOut) {
    blobs_.clear();
    for (const Entry& entry : Manifest()) {
        std::filesystem::path path = Resolve(entry);
        if (path.empty()) {
            errorOut = std::string("missing asset ") + RelativePath(entry).string();
            return false;
        }
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            errorOut = "couldn't read " + path.string();
            return false;
        }
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (entry.kind == Kind::RomRange && bytes.size() != entry.size) {
            errorOut = path.string() + " is " + std::to_string(bytes.size()) + " bytes, expected " +
                std::to_string(entry.size) + " -- stale or foreign file; re-import the ROM";
            return false;
        }
        if (entry.kind == Kind::SpcBootImage && bytes.size() != 0x10000) {
            errorOut = path.string() + " is not a 64 KB APU RAM image; re-import the ROM";
            return false;
        }
        blobs_[entry.name] = std::move(bytes);
    }
    return true;
}

const std::vector<uint8_t>* AssetStore::Find(std::string_view name) const {
    auto it = blobs_.find(std::string(name));
    return it == blobs_.end() ? nullptr : &it->second;
}

bool AssetStore::CopyExact(std::string_view name, uint8_t* dest, size_t size) const {
    const std::vector<uint8_t>* blob = Find(name);
    if (!blob || blob->size() != size) {
        return false;
    }
    std::copy(blob->begin(), blob->end(), dest);
    return true;
}

void AssetStore::MapOntoBus(Soup::Bus& bus) const {
    for (const Entry& entry : Manifest()) {
        if (entry.kind == Kind::SpcBootImage) {
            continue; // assembled, not a contiguous ROM range
        }
        const std::vector<uint8_t>* blob = Find(entry.name);
        if (blob) {
            bus.MapROMRegion(entry.snesStart, blob->data(), blob->size());
        }
    }
}

} // namespace Assets
