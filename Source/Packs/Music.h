#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Core/ISongProvider.h"

namespace Assets {
class AssetStore;
}
namespace Soup::Audio {
class SpcSongProvider;
}

// Music for packs (docs/EDITOR_PLAN.md §8, E4 step 3): every game's tracks by
// name, and any of them as an .spc a replacement can play. All four games
// and the shell run one sound engine; a game's songs are its music bank's
// (uploaded at $C000 as it launches), numbered by the bank's pointer table
// ($01 up), so a track is a bank and a song number.
namespace Packs {

struct Track {
    std::string_view group; // what the dropdown files it under: "SMB1", "SMB3 map"...
    std::string_view bank;  // the music bank's asset (Assets/AssetManifest.h); empty: the shell's own, in the engine image
    uint8_t song = 0;       // its number in that bank ($01 up)
    std::string_view name;  // from the bank's labels (the disassembly's SPC700/*_MusicBank.asm)
    std::string Label() const { return std::string(group) + " - " + std::string(name); }
};

// Every distinct track (a bank's duplicate pointers left out).
std::span<const Track> Tracks();
const Track* FindTrack(std::string_view bank, uint8_t song);

// The engine as a game has it: the engine image ($0500), the main samples,
// and `bank` (empty: none, the shell's own songs), each upload behind the
// shell's port pattern (0 on ports 0, 2 and 3, $FF on port 1: the engine's
// receiver). False when an asset is missing.
bool LoadSoundEngine(Soup::Audio::SpcSongProvider& spc, const Assets::AssetStore& store, std::string_view bank);

// `track` as an .spc: the engine loaded with its bank, sent its song, and
// ripped (SpcSongProvider::ExportSpc) as soon as the engine has started it,
// so it plays on by itself from its first note.
std::optional<std::vector<uint8_t>> TrackSpc(const Assets::AssetStore& store, const Track& track);

struct Pack;
struct MusicChoice;
// A pack's music choice as the provider plays it (ISongProvider::
// SongReplacement): a file of the pack's, or a track ripped with `store`
// (null: tracks cannot be made, and resolve to nothing). Nothing for the
// original, a file the pack does not have, or a track not in the catalogue.
// Each .spc is made once per `cache`.
using MusicCache = std::map<std::string, std::shared_ptr<const std::vector<uint8_t>>>;
std::optional<Soup::Audio::ISongProvider::SongReplacement> ResolveMusic(const Pack& pack, const MusicChoice& choice,
                                                                        const Assets::AssetStore* store, MusicCache& cache);

} // namespace Packs
