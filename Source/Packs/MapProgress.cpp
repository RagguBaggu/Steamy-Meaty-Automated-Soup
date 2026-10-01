#include "Packs/MapProgress.h"

#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

#include "Packs/ChunkIO.h"

namespace Packs {

namespace {

constexpr const char* kFileName = "smb3maps.bin";
constexpr uint32_t kMagic = Tag('S', 'M', '3', 'P');
constexpr uint32_t kVersion = 2; // 2: every map's sprites

} // namespace

MapProgressFiles LoadMapProgress(const std::filesystem::path& saveSetDir) {
    MapProgressFiles files;
    std::ifstream in(saveSetDir / kFileName, std::ios::binary);
    if (!in) return files;
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Reader r(bytes);
    if (r.U32() != kMagic) return files;
    const uint32_t version = r.U32();
    if (version > kVersion) return files;
    for (auto& file : files) {
        if (r.U8() == 0) continue;
        Games::Smb3MapProgress progress;
        progress.map = static_cast<int>(r.U32());
        const uint32_t maps = r.U32();
        for (uint32_t i = 0; i < maps && r.Ok(); ++i) progress.clears.push_back(r.Bytes());
        if (version >= 2) {
            const uint32_t sprites = r.U32();
            for (uint32_t i = 0; i < sprites && r.Ok(); ++i) progress.sprites.push_back(r.Bytes());
        }
        if (!r.Ok()) return {}; // damaged: nothing rather than half
        file = std::move(progress);
    }
    return files;
}

bool SaveMapProgress(const std::filesystem::path& saveSetDir, const MapProgressFiles& files) {
    Writer w;
    w.U32(kMagic);
    w.U32(kVersion);
    for (const auto& file : files) {
        w.U8(file ? 1 : 0);
        if (!file) continue;
        w.U32(static_cast<uint32_t>(file->map));
        w.U32(static_cast<uint32_t>(file->clears.size()));
        for (const std::vector<uint8_t>& clears : file->clears) w.Bytes(clears);
        w.U32(static_cast<uint32_t>(file->sprites.size()));
        for (const std::vector<uint8_t>& sprites : file->sprites) w.Bytes(sprites);
    }
    std::error_code ec;
    std::filesystem::create_directories(saveSetDir, ec);
    std::ofstream out(saveSetDir / kFileName, std::ios::binary);
    out.write(reinterpret_cast<const char*>(w.Data().data()), static_cast<std::streamsize>(w.Data().size()));
    return static_cast<bool>(out);
}

} // namespace Packs
