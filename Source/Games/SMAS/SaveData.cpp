#include "Games/SMAS/SaveData.h"

#include <algorithm>
#include <cstdio>
#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <vector>

#include "Core/Bus.h"
#include "Games/SMAS/EnhancedSave.h"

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

// The parts of the global ranges each save mode keeps for itself
// (docs/RANDOMIZER_PLAN.md §2.2), all inside kGlobalRanges:
//  - $000E/$000F SRAM_SMAS_Global_CurrentSaveFile / _LastPlayedGame, so a
//    mode reopens on its own file ($000F doubles as SMB1's heart-eyes flag);
//  - $0490-$049F SRAM_SMAS_GameSelect_CanSelectHardModeWorldTable, one
//    byte per file and game;
//  - $1FE0-$1FEF the SMB1 ($1FE0) and SMBLL ($1FE8) top scores;
//  - $1FF8/$1FF9 SMB1's hard-mode and world carry-over (CODE_05EBAB).
constexpr std::array<ByteRange, 4> kModeOwnedRanges = {{
    {0x000E, 0x0002},
    {0x0490, 0x0010},
    {0x1FE0, 0x0010},
    {0x1FF8, 0x0002},
}};
constexpr size_t kModeOwnedSize = TotalLength(kModeOwnedRanges.data(), kModeOwnedRanges.size());

const char* ModeSuffix(SaveMode mode) {
    switch (mode) {
        case SaveMode::Randomizer: return "rand";
        case SaveMode::Archipelago: return "ap";
        case SaveMode::Custom: return "custom";
        default: return "";
    }
}

// Each mode's folder under the save directory (an Archipelago slot's and a
// pack's set are one more level down).
const char* ModeFolder(SaveMode mode) {
    switch (mode) {
        case SaveMode::Randomizer: return "randomizer";
        case SaveMode::Archipelago: return "ap";
        case SaveMode::Custom: return "packs";
        default: return "normal";
    }
}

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

// The whole file, whatever its length; false if it does not exist.
bool ReadWholeFile(const std::filesystem::path& path, std::vector<uint8_t>& bytes) {
    bytes.clear();
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool FileExists(const std::filesystem::path& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

std::filesystem::path FileSavePath(const std::filesystem::path& dir, int fileIndex, SaveMode mode) {
    return dir / ("file" + std::to_string(fileIndex + 1) + ModeSuffix(mode) + ".sav");
}

std::filesystem::path GlobalModePath(const std::filesystem::path& dir, SaveMode mode) {
    return dir / (std::string("global") + ModeSuffix(mode) + ".sav");
}

// Enhanced Save's per-file block (Games/SMAS/EnhancedSave.h), as an SRAM
// offset, and the file it goes to beside the vanilla one.
ByteRange ExRange(int fileIndex) {
    return {(EnhancedSave::Block(static_cast<uint8_t>(fileIndex)) - 0x700000), EnhancedSave::kBlockSize};
}

std::filesystem::path ExSavePath(const std::filesystem::path& dir, int fileIndex, SaveMode mode) {
    return dir / ("file" + std::to_string(fileIndex + 1) + "ex" + ModeSuffix(mode) + ".sav");
}

} // namespace

const char* SaveModeName(SaveMode mode) {
    switch (mode) {
        case SaveMode::Randomizer: return "RANDOMIZER";
        case SaveMode::Archipelago: return "ARCHIPELAGO";
        case SaveMode::Custom: return "CUSTOM";
        default: return "NORMAL";
    }
}

SaveMode StepSaveMode(SaveMode mode, int step, bool withCustom) {
    const int count = withCustom ? kSaveModeCount : kSaveModeCount - 1; // Custom is last
    const int from = std::min(static_cast<int>(mode), count - 1);
    const int n = (from + step % count + count) % count;
    return static_cast<SaveMode>(n);
}

SaveData::SaveData(std::filesystem::path saveDirectory) : saveDirectory_(std::move(saveDirectory)) {}

void SaveData::MigrateFlatLayout() const {
    // Normal's, Randomizer's and slotless Archipelago's files, as the flat
    // layout named them (Custom always had a folder per pack).
    std::error_code ec;
    if (!std::filesystem::is_directory(saveDirectory_, ec)) {
        return;
    }
    for (const SaveMode mode : {SaveMode::Normal, SaveMode::Randomizer, SaveMode::Archipelago}) {
        std::vector<std::filesystem::path> names;
        for (int i = 0; i < kFileCount; ++i) {
            names.push_back(FileSavePath({}, i, mode));
            names.push_back(ExSavePath({}, i, mode));
        }
        if (mode != SaveMode::Normal) {
            names.push_back(GlobalModePath({}, mode)); // Normal's is global.sav, which stays
        }
        const std::filesystem::path folder = saveDirectory_ / ModeFolder(mode);
        for (const std::filesystem::path& name : names) {
            const std::filesystem::path from = saveDirectory_ / name;
            const std::filesystem::path to = folder / name;
            if (!FileExists(from) || FileExists(to)) {
                continue;
            }
            std::filesystem::create_directories(folder, ec);
            std::filesystem::rename(from, to, ec);
            if (ec) {
                std::fprintf(stderr, "SaveData: could not move %s into %s: %s\n", from.string().c_str(),
                             folder.string().c_str(), ec.message().c_str());
            }
        }
    }
}

void SaveData::LoadInto(Soup::Bus& bus) {
    MigrateFlatLayout();
    bus.AllocateSRAM(kSRAMSize); // zeroes the whole image first
    uint8_t* image = bus.SRAMData();

    std::vector<uint8_t> bytes(kGlobalBytesSize, 0);
    ReadFile(saveDirectory_ / "global.sav", bytes);
    ScatterRanges(image, kGlobalRanges.data(), kGlobalRanges.size(), bytes);
    ExtractRanges(image, kModeOwnedRanges.data(), kModeOwnedRanges.size(), normalOwned_);

    LoadModeFiles(image);
}

void SaveData::LoadModeFiles(uint8_t* image) {
    records_.Clear();
    std::vector<uint8_t> bytes;

    // The mode-owned header bytes: Normal's live in global.sav (already
    // loaded, or kept aside while another mode ran); the others' in their
    // own global file, zero while there is none.
    if (mode_ == SaveMode::Normal) {
        ScatterRanges(image, kModeOwnedRanges.data(), kModeOwnedRanges.size(), normalOwned_);
    } else {
        bytes.assign(kModeOwnedSize, 0);
        ReadFile(GlobalModePath(ModeDirectory(), mode_), bytes);
        ScatterRanges(image, kModeOwnedRanges.data(), kModeOwnedRanges.size(), bytes);
    }

    for (int i = 0; i < kFileCount; ++i) {
        ByteRange range = FileRange(i);
        const std::filesystem::path path = FileSavePath(ModeDirectory(), i, mode_);
        if (!FileExists(path) && blankStripe_) {
            bytes.assign(blankStripe_->begin(), blankStripe_->end());
        } else {
            bytes.assign(range.length, 0);
            ReadFile(path, bytes);
        }
        ScatterRanges(image, &range, 1, bytes);

        // The EX file: its first 256 bytes are the SRAM block; anything
        // after them is the store's chunks -- the mode's randomizer records,
        // and in any mode the counted item box's inventory.
        range = ExRange(i);
        std::vector<uint8_t> whole;
        ReadWholeFile(ExSavePath(ModeDirectory(), i, mode_), whole);
        bytes.assign(range.length, 0);
        std::copy_n(whole.begin(), std::min(whole.size(), range.length), bytes.begin());
        ScatterRanges(image, &range, 1, bytes);
        if (whole.size() > range.length) {
            records_.LoadFileTail(i, std::vector<uint8_t>(whole.begin() + static_cast<ptrdiff_t>(range.length), whole.end()));
        }
    }
    records_.ClearDirty();
}

void SaveData::SaveFrom(const Soup::Bus& bus) {
    SaveFrom(bus.SRAMData());
}

void SaveData::SaveFrom(const uint8_t* image) {
    std::filesystem::create_directories(saveDirectory_);
    std::filesystem::create_directories(ModeDirectory());
    const bool normal = mode_ == SaveMode::Normal;

    // global.sav always carries Normal's copy of the mode-owned ranges.
    std::vector<uint8_t> bytes;
    if (normal) {
        ExtractRanges(image, kGlobalRanges.data(), kGlobalRanges.size(), bytes);
    } else {
        std::vector<uint8_t> scratch(image, image + kSRAMSize);
        ScatterRanges(scratch.data(), kModeOwnedRanges.data(), kModeOwnedRanges.size(), normalOwned_);
        ExtractRanges(scratch.data(), kGlobalRanges.data(), kGlobalRanges.size(), bytes);
    }
    WriteFile(saveDirectory_ / "global.sav", bytes);

    auto anyNonZero = [](const std::vector<uint8_t>& v) {
        return std::any_of(v.begin(), v.end(), [](uint8_t b) { return b != 0; });
    };

    if (!normal) {
        ExtractRanges(image, kModeOwnedRanges.data(), kModeOwnedRanges.size(), bytes);
        const std::filesystem::path path = GlobalModePath(ModeDirectory(), mode_);
        if (anyNonZero(bytes) || FileExists(path)) {
            WriteFile(path, bytes);
        }
    }

    for (int i = 0; i < kFileCount; ++i) {
        ByteRange range = FileRange(i);
        ExtractRanges(image, &range, 1, bytes);
        const std::filesystem::path path = FileSavePath(ModeDirectory(), i, mode_);
        // Normal writes its files every time, as it always has. The other
        // modes skip a file that is still NEW and was never written.
        const bool blank = blankStripe_ && std::equal(bytes.begin(), bytes.end(), blankStripe_->begin());
        if (normal || !blank || FileExists(path)) {
            WriteFile(path, bytes);
        }

        // The EX file only once Enhanced Save has put something in the
        // block (or it exists already, so an erase still reaches it):
        // nobody who never turns the option on gets extra files. Outside
        // Normal the mode's records follow the block; in any mode the
        // inventory does (an empty store writes nothing, so a Normal file
        // that never used the counted box is as it always was).
        range = ExRange(i);
        ExtractRanges(image, &range, 1, bytes);
        const std::vector<uint8_t> tail = records_.SaveFileTail(i);
        const std::filesystem::path exPath = ExSavePath(ModeDirectory(), i, mode_);
        if (anyNonZero(bytes) || !tail.empty() || FileExists(exPath)) {
            bytes.insert(bytes.end(), tail.begin(), tail.end());
            WriteFile(exPath, bytes);
        }
    }
    records_.ClearDirty();
}

namespace {

// `under`/<name tidied>-<hash>: anything but letters, digits, '-' and '_'
// made '_', then a hash of the name as given, so names that tidy to the
// same text stay apart.
std::filesystem::path TidyFolder(const char* under, const std::string& name) {
    std::string tidy;
    uint32_t hash = 2166136261u; // FNV-1a over the name as given
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        hash = (hash ^ u) * 16777619u;
        const bool keep = (u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || c == '-' || c == '_';
        tidy += keep ? c : '_';
    }
    if (tidy.size() > 32) tidy.resize(32);
    char suffix[16];
    std::snprintf(suffix, sizeof suffix, "-%08x", hash);
    return std::filesystem::path(under) / (tidy + suffix);
}

} // namespace

std::filesystem::path SaveData::ArchipelagoSlotDirectory(const std::string& slot) {
    return TidyFolder("ap", slot);
}

std::filesystem::path SaveData::CustomSetDirectory(const std::string& id) {
    return TidyFolder("packs", id);
}

std::filesystem::path SaveData::ModeDirectory() const {
    if (mode_ == SaveMode::Archipelago && !apSlot_.empty()) {
        return saveDirectory_ / ArchipelagoSlotDirectory(apSlot_);
    }
    if (mode_ == SaveMode::Custom && !customSet_.empty()) {
        return saveDirectory_ / CustomSetDirectory(customSet_);
    }
    return saveDirectory_ / ModeFolder(mode_);
}

void SaveData::SwitchCustomSet(Soup::Bus& bus, const std::string& id) {
    if (id == customSet_) {
        return;
    }
    if (mode_ != SaveMode::Custom) {
        customSet_ = id;
        return;
    }
    SaveFrom(bus); // as SwitchArchipelagoSlot
    customSet_ = id;
    LoadModeFiles(bus.SRAMData());
}

void SaveData::SwitchArchipelagoSlot(Soup::Bus& bus, const std::string& slot) {
    if (slot == apSlot_) {
        return;
    }
    if (mode_ != SaveMode::Archipelago) {
        apSlot_ = slot;
        return;
    }
    // As SwitchMode between two sets of the same mode: the old slot's files
    // written out, the new slot's loaded (the shared header untouched).
    SaveFrom(bus);
    apSlot_ = slot;
    LoadModeFiles(bus.SRAMData());
}

void SaveData::SwitchMode(Soup::Bus& bus, SaveMode mode) {
    if (mode == mode_) {
        return;
    }
    SaveFrom(bus);
    uint8_t* image = bus.SRAMData();
    if (mode_ == SaveMode::Normal) {
        ExtractRanges(image, kModeOwnedRanges.data(), kModeOwnedRanges.size(), normalOwned_);
    }
    mode_ = mode;
    LoadModeFiles(image);
}

} // namespace Games::SMAS
