#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>

// The asset pipeline (docs/ARCHITECTURE.md, "asset pipeline"): this port
// ships NO Nintendo data. Every graphic, palette, tilemap, sound bank, and
// data table the ported code needs is pulled out of the player's own SMAS
// (USA) ROM -- by the app itself, at first boot or whenever files are
// missing (Source/Platform/main.cpp's import panel), or by the
// Tools/ExtractAssets command line -- into loose files under
// Assets/<Game>/<name>.bin, and loaded back by Assets::AssetStore.
//
// This manifest is the single source of truth for WHAT gets extracted:
// one entry per blob, keyed by the SNES (LoROM) address it lives at in the
// ROM. Names and addresses are transcribed from the disassembly checkout
// (each entry says where); sizes were derived by the label-gap technique
// the former per-topic extractors documented (the next label's own
// address-encoded position bounds the table). Entries are added as
// porting reaches the code that needs them -- the rule is: pure data
// blocks over a few dozen bytes come from here; small inline constants
// are transcribed into C++ and byte-checked against the ROM.
//
// Mods (future): Assets::AssetStore already resolves each entry through an
// ordered search-path list (overlay directories first, Assets/ last), so
// a mod that ships a replacement <name>.bin overrides that one blob
// without touching the manifest. Adding NEW content beyond the manifest
// is a later design.
namespace Assets {

enum class Game : uint8_t { SMAS, SMB1, SMBLL, SMB2U, SMB3 };

enum class Kind : uint8_t {
    // Raw bytes [snesStart, snesStart + size), exactly as they sit in ROM.
    RomRange,
    // An SPC700 upload-block stream ({u16 size, u16 dest, data} repeated,
    // ending at its first size-0 terminator) starting at snesStart; `size`
    // is the most bytes the importer may scan looking for that
    // terminator. Consumed by ISongProvider::UploadApuData at runtime.
    SpcUploadStream,
    // SMAS's power-on APU RAM image: the 64KB result of applying the boot
    // upload's two fixed ROM ranges (SMAS_UploadSMASSPCEngine_Main). Only
    // one entry has this kind; snesStart/size are unused.
    SpcBootImage,
};

struct Entry {
    Game game;
    const char* name;   // file stem, and the runtime lookup key
    uint32_t snesStart; // LoROM address
    uint32_t size;      // bytes (see Kind for the SpcUploadStream meaning)
    Kind kind;
};

std::span<const Entry> Manifest();
const Entry* FindEntry(std::string_view name);

// "SMAS", "SMB1", ... -- the per-game subdirectory under the assets root.
const char* GameDirectoryName(Game game);
// "<GameDir>/<name>.bin"
std::filesystem::path RelativePath(const Entry& entry);

// LoROM SNES address -> flat ROM-file offset. Same mapping as
// Soup::Bus::ROMIndex; duplicated so the importer (and the command-line
// tool) don't depend on libSoup.
size_t LoRomToFileOffset(uint32_t snesAddress);

} // namespace Assets
