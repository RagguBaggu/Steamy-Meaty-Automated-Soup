#pragma once

#include <cstdint>
#include <functional>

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
// `world`/`level` the counters at the time ($075F/$075C), `hardMode` the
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

} // namespace Games
