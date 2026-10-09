#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "Core/Bus.h"
#include "Core/ISongProvider.h"
#include "Games/Common/Foreign.h"
#include "Games/Common/MapStyle.h"

// Not in the cartridge: where a level's data comes from (docs/EDITOR_PLAN.md
// §2). Each game turns a level number into an address in one place and reads
// through the result from then on; a LevelSource sees the address the
// cartridge's own tables give and may replace it -- with a content pack's
// level, laid out in the ROM image's free banks ($40-$7D). Unset, the
// default, and every game reads the cartridge's own tables, as the faithful
// path must.
namespace Games {

// SMB1 and The Lost Levels: one area, as CODE_04C041 / CODE_0EC3BD resolve
// it. `area` is the area byte ($0750: type in bits 5-6, index in 0-4),
// `world`/`level` the counters at the time ($075F, and $0760: the level-ID
// index, which counts an intro area as its own), `hardMode` the
// game's hard-mode flag (SMB1's second quest $07FC, SMBLL's $07FB).
// `packLevel`: a pack level the game was started in (ForeignStart::packLevel),
// which the source plays whatever the slot; -1 for none.
struct SmbAreaQuery {
    uint8_t area = 0;
    uint8_t world = 0;
    uint8_t level = 0;
    bool hardMode = false;
    int16_t packLevel = -1;
};

// The two streams' 24-bit addresses: the object stream from its two header
// bytes on ($FA-$FC before the loader steps past the header), the sprite
// list ($FD-$FF). A source leaves both alone to keep the cartridge's.
struct SmbAreaStreams {
    uint32_t objects = 0;
    uint32_t sprites = 0;
};

using SmbLevelSource = std::function<void(const SmbAreaQuery&, SmbAreaStreams&)>;

// And the area a level slot starts in: CODE_04C01F / CODE_0EC374's pick from
// the level-ID table, which every entry to a level goes through (the
// preview, a warp zone, the next level, a restart). `area` comes in as the
// cartridge's byte for (world, level) and may be replaced -- a pack's level
// in that slot starts in its own area, whose type (bits 5-6: water, ground,
// underground, castle) the game takes from this byte.
using SmbLevelEntry = std::function<void(const SmbAreaQuery& slot, uint8_t& area)>;

// And the music a pack gives an area in place of its own song
// (docs/EDITOR_PLAN.md §8, E4): asked as the game picks the area's song, with
// the query the level source gets; the game hands the answer to the sound
// provider (ISongProvider::SetReplacements). Nothing: its own song.
using SmbAreaMusic = std::function<std::optional<Soup::Audio::ISongProvider::SongReplacement>(const SmbAreaQuery&)>;

// SMB1 and The Lost Levels: a content pack's campaign (docs/EDITOR_PLAN.md,
// E5 step 4) -- the game's worlds as the pack plays them, each an ordered
// list of levels, the cartridge's or the pack's. The game keeps where each
// player is in it (a world and a level of the campaign) and, while a level
// plays, holds the content's coordinates in its counters, as the
// randomizer's level shuffle does: a cartridge level its own, so it plays
// as it does at home; a pack level the world it counts as. Unset, the
// default, and the game's worlds are its own.
struct SmbCampaignLevel {
    int16_t packLevel = -1;         // the pack's level (its content ID), or -1: the cartridge's
    uint8_t world = 0, display = 0; // the cartridge's, as the game shows it ("1-2": 0, 1)
};
struct SmbCampaignWorld {
    uint8_t shown = 0;     // what "WORLD x" shows, as the world counter would hold it (its tile - 1)
    uint8_t countsAs = 0;  // the world counter's value in its pack levels, and at its castle's end
    bool hard = false;     // SMB1's second quest / The Lost Levels' hard mode
    std::vector<SmbCampaignLevel> levels; // never empty
};
struct SmbCampaign {
    // Add: the cartridge's game first, and these worlds after its last
    // (SMB1's 8-4, The Lost Levels' D-4). Replace: these are the game.
    bool add = false;
    std::vector<SmbCampaignWorld> worlds; // never empty
};
using SmbCampaignPtr = std::shared_ptr<const SmbCampaign>;
// A level source's `packLevel` for a campaign's cartridge level: the
// cartridge's own areas, whatever the pack slots there.
inline constexpr int16_t kCartridgeLevelOnly = -2;

// SMB3: a level entered from the map, once CODE_29BF84 (and the randomizer)
// have picked it. `panel` is the map position the player stands on, keyed
// as Randomizer::LevelEntry::id is (world << 12 | row << 8 | column);
// `mapSprite` the map sprite being entered ($1E: 0 for a plain panel; the
// airship, the N-Spade, the Toad houses and the coin ship pick their own
// levels, the others -- a Hammer Bro, world 7's Munchers -- play the panel
// under them). `packLevel` as SmbAreaQuery's.
struct Smb3LevelQuery {
    uint8_t world = 0;
    uint16_t panel = 0;
    uint8_t mapSprite = 0;
    int16_t packLevel = -1;
};

// The level's object data ($2B-$2D) and sprite list ($31-$33), 24-bit, and
// its tileset ($070A). Each stream must stay inside one bank: the loader
// steps only the low 16 bits. The header's own alternate-area pointer takes
// care of the level's second area.
struct Smb3LevelPointers {
    uint32_t level = 0;
    uint32_t sprites = 0;
    uint8_t tileset = 0;
};

using Smb3LevelSource = std::function<void(const Smb3LevelQuery&, Smb3LevelPointers&)>;

// SMB3 recognises a few levels by their data address rather than by anything
// in them: CODE_22E134 picks the Layer 3 water's height for 3-1, 3-5, 4-2,
// 4-4 and a handful of sub-areas and fortresses that way, and CODE_20E742
// singles out one level. A level identity maps the address a level's data
// is really at to the address those checks should see: a pack's copy of a
// vanilla level answers as the original, a pack's own level as itself -- or
// as a vanilla level whose behaviour it borrows (the editor's "water like
// 3-1"). Unset: every address is itself.
using Smb3LevelIdentity = std::function<uint32_t(uint32_t address)>;

// And the music a pack gives an SMB3 area in place of its own song
// (docs/EDITOR_PLAN.md §8, E4), by the address of the area's level data as
// the game holds it ($1EBB-$1EBD). Nothing: its own song.
using Smb3AreaMusic = std::function<std::optional<Soup::Audio::ISongProvider::SongReplacement>(uint32_t levelAddress)>;

// And an SMB2 area's, by its level and sublevel ($0533 << 8 | $0534).
using Smb2AreaMusic = std::function<std::optional<Soup::Audio::ISongProvider::SongReplacement>(uint16_t area)>;

// And the reskin a pack gives an area (docs/EDITOR_PLAN.md, E6): the patches
// laid over the ROM (Soup::RomLayer::Graphics) for as long as the area is
// loaded, asked as the game picks the area -- SMB1/SMBLL with the level
// source's query, SMB3 by the area's level address as the game holds it.
// Null: none. The game keeps the answer while the area is loaded (a pack
// reinstalled in place outlives it), and its address is the layer's tag
// (Bus::RomLayerTag). Applied by ApplyAreaReskin.
using ReskinPatches = std::shared_ptr<const std::vector<Soup::RomPatch>>;
using SmbAreaReskin = std::function<ReskinPatches(const SmbAreaQuery&)>;
using Smb3AreaReskin = std::function<ReskinPatches(uint32_t levelAddress)>;

// The graphics layer as `reskin` wants it: set to it (tagged with it), or
// cleared for null -- only when it is not already so.
inline void ApplyAreaReskin(Soup::Bus& bus, const ReskinPatches& reskin) {
    if (bus.RomLayerTag(Soup::RomLayer::Graphics) == reskin.get() && bus.RomLayerSet(Soup::RomLayer::Graphics) == (reskin != nullptr)) return;
    if (reskin) {
        bus.SetRomPatchLayer(Soup::RomLayer::Graphics, *reskin, reskin.get());
    } else {
        bus.ClearRomPatchLayer(Soup::RomLayer::Graphics);
    }
}
// SMB2: a content pack's level (docs/EDITOR_PLAN.md, E8) as a slot plays
// it -- SMB2's levels are tables indexed by level * 10 + sublevel, read in
// some 90 places by level ID, so a pack level plays *as* a level ID:
//  - `host`: the ID it plays as ($0533): a copy of a cartridge level its
//    own (so it plays as that level), a new one 4-1's or 6-2's ($09 / $10,
//    which no code tests: Packs::Smb2NewLevelHost);
//  - `world`: the world it counts as ($0635: its graphics, palettes, ground
//    and object variants, and whether a door carries its destination);
//  - `bank`: where its level data and enemy lists are (the cartridge's: $11);
//  - `tables`: patches laying its rows of the area tables over the host's
//    (Soup::RomLayer::Level) for as long as it plays;
//  - `music`: a sublevel's own music (the pack's choice), in place of its
//    song; null or nothing: its song.
struct Smb2PackLevel {
    uint8_t host = 0x10;
    uint8_t world = 0;
    uint8_t bank = 0x11;
    ReskinPatches tables;
    std::function<std::optional<Soup::Audio::ISongProvider::SongReplacement>(uint8_t sublevel)> music;
};
// Asked at the level preview for the slot about to play ($0533), and with
// the start's pack level (ForeignStart::packLevel; -1: none). Nothing: the
// cartridge's level.
using Smb2LevelSource = std::function<std::optional<Smb2PackLevel>(uint8_t slot, int16_t packLevel)>;
// A layer as its owner wants it: set to `patches` (tagged with them), or
// cleared for null -- only when it is not already so.
inline void ApplyRomLayer(Soup::Bus& bus, Soup::RomLayer layer, const ReskinPatches& patches) {
    if (bus.RomLayerTag(layer) == patches.get() && bus.RomLayerSet(layer) == (patches != nullptr)) return;
    if (patches) {
        bus.SetRomPatchLayer(layer, *patches, patches.get());
    } else {
        bus.ClearRomPatchLayer(layer);
    }
}

// What a module does as it goes: its reskin off the ROM, if it is still there.
inline void DropAreaReskin(Soup::Bus& bus, const ReskinPatches& reskin) {
    if (reskin != nullptr && bus.RomLayerTag(Soup::RomLayer::Graphics) == reskin.get()) bus.ClearRomPatchLayer(Soup::RomLayer::Graphics);
}

// SMB3: a content pack's map (docs/EDITOR_PLAN.md §3, E2), ready to be laid
// into a world slot's tables. The map engine reads a world's map through its
// per-world tables; `rom` is what those tables read for the slot while the
// map is active (Soup::Bus::SetRomPatches), so the engine plays it as it
// plays its own. A pack has any number of maps, so a map is not a world:
// `world` is only the slot it loads into ($0727), which also decides what
// its levels count as. The start is the map's own, where the cartridge's is
// always screen 0, column 2.
struct Smb3MapOverlay {
    uint8_t world = 0;
    // A node: the cartridge's own world `world`, nothing laid over it (no
    // patches, its own style); in Add mode, entering it is leaving the pack.
    bool node = false;
    std::vector<Soup::RomPatch> rom;
    bool hasStart = true;
    uint8_t startScreen = 0, startColumn = 2, startRow = 0;
    uint8_t screens = 1;
    // A map wider than 4 screens keeps its clears in spare WRAM
    // (Smb3MapOverlay::kWideClears), the cartridge's bitmap being 4 screens a
    // player; its cells kept by a game over (DATA_218000's, for it): a byte a
    // screen's column (screen << 4 | column), DATA_21D788's bit a row.
    static constexpr uint32_t kWideClears = 0x7E5A00; // $F0 bytes a player, player 2's $100 on
    static constexpr uint32_t kWideClearsBytes = 0xF0;
    bool Wide() const { return screens > 4; }
    std::vector<uint8_t> keptWide;
    // A square of a map to put the player on, with the camera where the map
    // engine's edge rule would leave it.
    struct PipeExit {
        uint8_t screen = 0, column = 0, row = 0;
        uint16_t camera = 0;
    };
    // The panels that lead to another of the pack's maps (by its index):
    // keyed as a panel is, row << 8 | screen << 4 | column. Entering one
    // loads that map at its start, or at `arrival`, instead of a level --
    // at once, or after one of the cartridge's pipe levels (`viaPipe`).
    struct Link {
        uint16_t panel = 0;
        int target = 0;
        std::optional<PipeExit> arrival;
        bool viaPipe = false;
    };
    std::vector<Link> links;
    // The panels (keyed the same way) that open one of the pack's own levels,
    // whose sprite list may sit in another bank than the cartridge's.
    std::vector<uint16_t> packLevels;
    // And the panels that play another game's level -- the catalogue's, or
    // the pack's (ForeignStart::packLevel) -- as a trip into that game (the
    // randomizer's detour, R4); the lives go in when it is entered.
    std::vector<std::pair<uint16_t, ForeignRequest>> foreign;
    // And the map's own pipes: a panel that plays one of the cartridge's pipe
    // levels and leaves the player at another square of the map (one way).
    std::vector<std::pair<uint16_t, PipeExit>> pipes;
    // The digit (0-9) the status bar and the "WORLD n" box show; -1: the slot's number.
    int8_t shownDigit = -1;
    // Its music (E4): what plays in place of its own songs -- the one it
    // enters with and the one it comes back to after a level.
    std::optional<Soup::Audio::ISongProvider::SongReplacement> music;
    std::vector<uint8_t> musicSongs;
    // Its style: the behaviours the cartridge gives a world by its number
    // (Smb3MapFeature), and the screens in darkness (a bit each).
    uint32_t features = 0;
    uint8_t darkScreens = 0;
};

// What a game keeps of a pack's maps between sessions (the pack's own save,
// never the cartridge's): the map being played and every map's cleared
// panels ($1D00-$1D7F: both players' halves), by index; and every map's map
// sprites as they were left ($1EED-$1F24: their places, screens and IDs;
// empty for a map not yet left).
struct Smb3MapProgress {
    int map = 0;
    std::vector<std::vector<uint8_t>> clears;
    std::vector<std::vector<uint8_t>> sprites;
    bool operator==(const Smb3MapProgress&) const = default;
};

// A pack's maps, in campaign order. Unset: the cartridge's worlds.
using Smb3Maps = std::shared_ptr<const std::vector<Smb3MapOverlay>>;

} // namespace Games
