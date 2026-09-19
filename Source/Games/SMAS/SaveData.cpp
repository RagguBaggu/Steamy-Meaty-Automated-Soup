#include "Games/SMAS/SaveData.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <vector>

#include "Core/Bus.h"

namespace Games::SMAS {

namespace {

constexpr size_t kSRAMSize = 0x2000; // 8KB, per SMAS's ROM header (!SRAMSize_8KB)

struct ByteRange {
    size_t offset;
    size_t length;
};

// Cartridge-wide fields, not tied to any one save file (SRAM_Map_SMAS.asm):
// the header (copy-detection checksum, valid-save-data flags, current
// file, controller type, debug-mode flag, initial world/level, last-
// played game), the game-select hard-mode-eligibility table, and the
// shared SMB1/Lost Levels top score plus a few misc flags.
//
// Byte 0 of this header (SRAM_SMAS_Global_CopyDetectionCheck1) is one half
// of SMAS's SRAM-mirroring anti-piracy check: ROUTINE_SMAS_InitAndMainLoop
// writes a test byte to $702000 -- one byte past the real 8KB SRAM chip --
// and expects incomplete address decoding to mirror it back onto byte 0,
// which is how it tells genuine hardware from a bootleg cart with a
// different SRAM chip. There's no second stored byte for this on our side
// (nothing to persist -- see [[smas_anti_piracy_sram_check]]): when that
// boot routine gets ported, skip the check outright rather than relying on
// Bus's SRAM index wrapping (`index % sram_.size()`) to reproduce the
// mirroring by accident.
constexpr std::array<ByteRange, 3> kGlobalRanges = {{
    {0x0000, 0x0010},
    {0x0490, 0x0012},
    {0x1FE0, 0x0020},
}};

// Each of the 4 save files gets a 0x120-byte stripe of SMB1/Lost
// Levels/SMB2U/SMB3 progress -- SMAS_SaveFileLocations_Main in
// Routine_Macros_SMAS.asm is a 4-row table (one row per file) of offsets
// into this region, one column per subgame. (SMW's own $1000+ save slots
// exist in the real SMASW cart, but this port targets SMAS alone and
// never writes them -- that space stays free.)
constexpr size_t kFileStripeStart = 0x0010;
constexpr size_t kFileStripeSize = 0x0120;
constexpr int kFileCount = 4;

constexpr size_t TotalLength(const ByteRange* ranges, size_t count) {
    size_t total = 0;
    for (size_t i = 0; i < count; ++i) {
        total += ranges[i].length;
    }
    return total;
}

constexpr size_t kGlobalBytesSize = TotalLength(kGlobalRanges.data(), kGlobalRanges.size());

ByteRange FileRange(int fileIndex) {
    return {kFileStripeStart + static_cast<size_t>(fileIndex) * kFileStripeSize, kFileStripeSize};
}

void ExtractRanges(const uint8_t* image, const ByteRange* ranges, size_t count, std::vector<uint8_t>& out) {
    out.clear();
    for (size_t i = 0; i < count; ++i) {
        out.insert(out.end(), image + ranges[i].offset, image + ranges[i].offset + ranges[i].length);
    }
}

void ScatterRanges(uint8_t* image, const ByteRange* ranges, size_t count, const std::vector<uint8_t>& in) {
    size_t pos = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t available = pos < in.size() ? in.size() - pos : 0;
        size_t n = std::min(ranges[i].length, available);
        std::copy_n(in.begin() + pos, n, image + ranges[i].offset);
        pos += ranges[i].length;
    }
}

void WriteFile(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// A missing or short file leaves the rest of `bytes` at its already-zeroed
// default -- a deleted or hand-edited save shouldn't crash the loader.
void ReadFile(const std::filesystem::path& path, std::vector<uint8_t>& bytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return;
    }
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::filesystem::path FileSavePath(const std::filesystem::path& dir, int fileIndex) {
    return dir / ("file" + std::to_string(fileIndex + 1) + ".sav");
}

} // namespace

SaveData::SaveData(std::filesystem::path saveDirectory) : saveDirectory_(std::move(saveDirectory)) {}

void SaveData::LoadInto(Soup::Bus& bus) const {
    bus.AllocateSRAM(kSRAMSize); // zeroes the whole image first
    uint8_t* image = bus.SRAMData();

    std::vector<uint8_t> bytes(kGlobalBytesSize, 0);
    ReadFile(saveDirectory_ / "global.sav", bytes);
    ScatterRanges(image, kGlobalRanges.data(), kGlobalRanges.size(), bytes);

    for (int i = 0; i < kFileCount; ++i) {
        ByteRange range = FileRange(i);
        bytes.assign(range.length, 0);
        ReadFile(FileSavePath(saveDirectory_, i), bytes);
        ScatterRanges(image, &range, 1, bytes);
    }
}

void SaveData::SaveFrom(const Soup::Bus& bus) const {
    std::filesystem::create_directories(saveDirectory_);
    const uint8_t* image = bus.SRAMData();

    std::vector<uint8_t> bytes;
    ExtractRanges(image, kGlobalRanges.data(), kGlobalRanges.size(), bytes);
    WriteFile(saveDirectory_ / "global.sav", bytes);

    for (int i = 0; i < kFileCount; ++i) {
        ByteRange range = FileRange(i);
        ExtractRanges(image, &range, 1, bytes);
        WriteFile(FileSavePath(saveDirectory_, i), bytes);
    }
}

} // namespace Games::SMAS
