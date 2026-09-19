#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Turns the player's own SMAS (USA) ROM into the loose asset files the
// manifest describes (Assets/AssetManifest.h). Used by the app's first-
// boot import panel and by Tools/ExtractAssets. Depends on nothing but
// the standard library, so the tool stays a one-file build.
namespace Assets {

struct ImportReport {
    bool ok = false;
    int written = 0;
    std::vector<std::string> messages; // human-readable, one per notable event
};

// Reads a ROM file, strips a 512-byte copier header if present, and
// checks it really is SMAS (USA): 2 MB, internal title "SUPER MARIO
// ALL_STARS", region byte USA. Region matters -- every address in the
// manifest is transcribed from the USA ROM map.
bool LoadRomFile(const std::filesystem::path& romPath, std::vector<uint8_t>& romOut, std::string& errorOut);

// Writes every manifest entry under `assetsRoot` (creating the per-game
// subdirectories). Existing files are overwritten -- re-importing is the
// intended way to repair a damaged Assets/ tree.
ImportReport ImportRom(const std::vector<uint8_t>& rom, const std::filesystem::path& assetsRoot);
ImportReport ImportRomFile(const std::filesystem::path& romPath, const std::filesystem::path& assetsRoot);

} // namespace Assets
