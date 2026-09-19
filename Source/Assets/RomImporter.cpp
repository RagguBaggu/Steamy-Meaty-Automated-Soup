#include "Assets/RomImporter.h"

#include <cstdio>
#include <cstring>
#include <fstream>

#include "Assets/AssetManifest.h"

namespace Assets {

namespace {

constexpr size_t kSmasRomSize = 0x200000;              // 16 Mbit
constexpr uint32_t kHeaderTitleAddress = 0x00FFC0;     // LoROM internal header
constexpr const char* kExpectedTitle = "SUPER MARIO ALL_STARS";
constexpr uint32_t kHeaderRegionAddress = 0x00FFD9;
constexpr uint8_t kRegionUSA = 0x01;

constexpr size_t kAramSize = 0x10000;
constexpr uint16_t kExpectedEngineEntry = 0x0500; // !ARAM_SMAS_EngineLoc

std::string Hex(uint32_t value) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "$%06X", value);
    return buf;
}

bool WriteFile(const std::filesystem::path& path, const uint8_t* data, size_t size, ImportReport& report) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        report.messages.push_back("couldn't open " + path.string() + " for writing");
        return false;
    }
    out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    ++report.written;
    return true;
}

// One parsed SPC700 upload block (see Global/HardwareRegisters/SPC700.asm's
// SPCDataBlockStart/End and EndSPCUploadAndJumpToEngine macros in the
// disassembly): {u16 size, u16 dest, size bytes}; size 0 = terminator,
// dest = jump address.
struct Block {
    size_t headerOffset;
    uint16_t size;
    uint16_t dest;
};

// Parses blocks starting at `start` until the stream can't hold another
// valid block (which also stops cleanly at trailing $FF ROM padding).
// With stopAtFirstTerminator=false, terminators are recorded and scanning
// continues -- the boot upload's engine stream concatenates files with
// only the last one terminated. Returns the offset just past the last
// block consumed.
size_t ParseBlocks(const uint8_t* stream, size_t size, size_t start, bool stopAtFirstTerminator,
        std::vector<Block>& blocksOut) {
    size_t pos = start;
    while (pos + 4 <= size) {
        Block block;
        block.headerOffset = pos;
        block.size = static_cast<uint16_t>(stream[pos] | (stream[pos + 1] << 8));
        block.dest = static_cast<uint16_t>(stream[pos + 2] | (stream[pos + 3] << 8));
        if (block.size != 0 &&
            (pos + 4 + block.size > size || static_cast<size_t>(block.dest) + block.size > kAramSize)) {
            return pos;
        }
        pos += 4 + block.size;
        blocksOut.push_back(block);
        if (block.size == 0 && stopAtFirstTerminator) {
            return pos;
        }
    }
    return pos;
}

bool RomRangeInBounds(const std::vector<uint8_t>& rom, uint32_t snesStart, size_t size) {
    size_t start = LoRomToFileOffset(snesStart);
    return start + size <= rom.size();
}

// SMAS_UploadSMASSPCEngine_Main: Engine.bin's first 0x400 bytes sit at
// $07FC00, the rest of the engine + SMAS_MusicBank.bin +
// RandomChatterSamples.bin fill bank $3B contiguously. Concatenated and
// applied in order they give the exact power-on APU RAM state.
bool BuildSpcBootImage(const std::vector<uint8_t>& rom, std::vector<uint8_t>& imageOut, ImportReport& report) {
    if (!RomRangeInBounds(rom, 0x07FC00, 0x400) || !RomRangeInBounds(rom, 0x3B8000, 0x8000)) {
        report.messages.push_back("ROM too small for the SPC engine ranges");
        return false;
    }
    std::vector<uint8_t> stream;
    stream.insert(stream.end(), rom.begin() + LoRomToFileOffset(0x07FC00), rom.begin() + LoRomToFileOffset(0x07FC00) + 0x400);
    stream.insert(stream.end(), rom.begin() + LoRomToFileOffset(0x3B8000), rom.begin() + LoRomToFileOffset(0x3B8000) + 0x8000);

    std::vector<Block> blocks;
    ParseBlocks(stream.data(), stream.size(), 0, /*stopAtFirstTerminator=*/false, blocks);
    bool anyTerminator = false;
    for (const Block& block : blocks) {
        if (block.size == 0) {
            anyTerminator = true;
            if (block.dest != kExpectedEngineEntry) {
                report.messages.push_back("SPC engine terminator jumps to " + Hex(block.dest) +
                    ", expected $0500 -- ROM contents don't match the USA map");
            }
        }
    }
    if (!anyTerminator) {
        report.messages.push_back("no SPC upload terminator found in the engine stream -- output is likely wrong");
    }
    imageOut.assign(kAramSize, 0);
    for (const Block& block : blocks) {
        if (block.size != 0) {
            std::memcpy(imageOut.data() + block.dest, stream.data() + block.headerOffset + 4, block.size);
        }
    }
    return true;
}

} // namespace

bool LoadRomFile(const std::filesystem::path& romPath, std::vector<uint8_t>& romOut, std::string& errorOut) {
    std::ifstream file(romPath, std::ios::binary);
    if (!file) {
        errorOut = "couldn't open " + romPath.string();
        return false;
    }
    romOut.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    if (romOut.size() % 0x8000 == 512) {
        romOut.erase(romOut.begin(), romOut.begin() + 512); // copier header
    }
    if (romOut.size() != kSmasRomSize) {
        errorOut = "not a Super Mario All-Stars ROM: expected a 2 MB (16 Mbit) image, got " +
            std::to_string(romOut.size()) + " bytes";
        return false;
    }
    size_t titleOffset = LoRomToFileOffset(kHeaderTitleAddress);
    if (std::memcmp(romOut.data() + titleOffset, kExpectedTitle, std::strlen(kExpectedTitle)) != 0) {
        std::string title(reinterpret_cast<const char*>(romOut.data() + titleOffset), 21);
        errorOut = "not Super Mario All-Stars: internal title reads \"" + title + "\"";
        return false;
    }
    uint8_t region = romOut[LoRomToFileOffset(kHeaderRegionAddress)];
    if (region != kRegionUSA) {
        errorOut = "this is not the USA release (region byte " + Hex(region) +
            "); every extraction address here is for the USA ROM";
        return false;
    }
    return true;
}

ImportReport ImportRom(const std::vector<uint8_t>& rom, const std::filesystem::path& assetsRoot) {
    ImportReport report;
    report.ok = true;
    for (const Entry& entry : Manifest()) {
        std::filesystem::path outPath = assetsRoot / RelativePath(entry);
        std::error_code ec;
        std::filesystem::create_directories(outPath.parent_path(), ec);

        switch (entry.kind) {
            case Kind::RomRange: {
                if (!RomRangeInBounds(rom, entry.snesStart, entry.size)) {
                    report.messages.push_back(std::string(entry.name) + ": ROM range out of bounds");
                    report.ok = false;
                    continue;
                }
                if (!WriteFile(outPath, rom.data() + LoRomToFileOffset(entry.snesStart), entry.size, report)) {
                    report.ok = false;
                }
                break;
            }
            case Kind::SpcUploadStream: {
                size_t start = LoRomToFileOffset(entry.snesStart);
                size_t maxSize = std::min<size_t>(entry.size, rom.size() > start ? rom.size() - start : 0);
                std::vector<Block> blocks;
                size_t end = ParseBlocks(rom.data() + start, maxSize, 0, /*stopAtFirstTerminator=*/true, blocks);
                if (blocks.empty() || blocks.back().size != 0) {
                    report.messages.push_back(std::string(entry.name) + ": no upload terminator within " +
                        std::to_string(maxSize) + " bytes of " + Hex(entry.snesStart) + " -- ROM doesn't match");
                    report.ok = false;
                    continue;
                }
                if (!WriteFile(outPath, rom.data() + start, end, report)) {
                    report.ok = false;
                }
                break;
            }
            case Kind::SpcBootImage: {
                std::vector<uint8_t> image;
                if (!BuildSpcBootImage(rom, image, report) || !WriteFile(outPath, image.data(), image.size(), report)) {
                    report.ok = false;
                }
                break;
            }
        }
    }
    report.messages.push_back("wrote " + std::to_string(report.written) + " of " +
        std::to_string(Manifest().size()) + " asset files under " + assetsRoot.string());
    return report;
}

ImportReport ImportRomFile(const std::filesystem::path& romPath, const std::filesystem::path& assetsRoot) {
    std::vector<uint8_t> rom;
    std::string error;
    if (!LoadRomFile(romPath, rom, error)) {
        ImportReport report;
        report.messages.push_back(error);
        return report;
    }
    return ImportRom(rom, assetsRoot);
}

} // namespace Assets
