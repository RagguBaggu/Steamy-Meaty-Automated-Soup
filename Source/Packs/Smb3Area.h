#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Packs/Pack.h"

namespace Soup {
class Bus;
}

// An SMB3 area's level data and sprite list (docs/EDITOR_PLAN.md, E7), read
// into its parts as SMB3's loader reads them (SMB3_LoadLevelDataAndHeader,
// CODE_209AA5's loop) and written back. Every entry keeps its own bytes, so
// an area nobody edits encodes back as it was.
//
// The level data:
//  - a 13-byte header: the second area's level and sprite pointers (0-5),
//    then the start, the screens, the scroll, the graphics, the time, the
//    music and the backgrounds (6-12);
//  - at most one alternate-area group first, three bytes, $C0 | a screen:
//    entered on that screen, it changes the background colour and the
//    tileset for the rest of the stream;
//  - objects, each three bytes (row and bank, screen and column, its ID) --
//    some four or five, the extra bytes read by the object's own handler,
//    by tileset and object (Smb3ObjectSize) -- or a screen exit (bank 7);
//  - $FF at an entry's start.
// The sprite list: one byte, three-byte entries (ID, X, Y), $FF. A Toad
// house (tileset 7) has none: its "sprite pointer" is the chest's contents
// (CODE_208710 keeps its low byte in $0420 and its high byte as the chest's
// index), so its area's sprite bytes are empty.
namespace Packs {

struct Smb3Object {
    std::vector<uint8_t> b; // 3, 4 or 5 bytes
    uint16_t offset = 0;    // in the level data (Smb3AreaData::Place)

    bool IsExit() const { return (b[0] & 0xE0) == 0xE0; } // a screen's exit: b[0] & $0F the screen
    uint8_t Bank() const { return static_cast<uint8_t>(b[0] >> 5); }
    uint8_t Row() const { return static_cast<uint8_t>(b[0] & 0x1F); }
    uint8_t Screen() const { return static_cast<uint8_t>(b[1] >> 4); }
    uint8_t Column() const { return static_cast<uint8_t>(b[1] & 0x0F); }
    uint8_t Id() const { return b[2]; }
    // A resizable object: ID $x0-$xF with x its type (1-15), the low nibble
    // its size; a static one has a zero high nibble.
    bool Resizable() const { return (b[2] & 0xF0) != 0; }
    // Its slot in the tileset's resizable or static table: 15 * bank +
    // type - 1, or 16 * bank + ID (SMB3_LoadResizableObjects /
    // SMB3_LoadStaticObjects).
    int Index() const { return Resizable() ? 15 * Bank() + (b[2] >> 4) - 1 : 16 * Bank() + b[2]; }

    // Its place as a cell of the area's grid (Editor::Smb3Layout), as
    // CODE_209B2A finds it:
    //  - horizontal: column = screen * 16 + column, row = byte 0's bits 0-4;
    //  - vertical: column = column, row = screen * 15 + byte 0's bits 0-3
    //    (bit 4 is not read there; row 15 is the next screen's row 0).
    int CellColumn(bool vertical) const { return vertical ? Column() : Screen() * 16 + Column(); }
    int CellRow(bool vertical) const { return vertical ? Screen() * 15 + (b[0] & 0x0F) : Row(); }
    void PlaceAt(bool vertical, int column, int row) {
        if (vertical) {
            b[0] = static_cast<uint8_t>((b[0] & 0xE0) | (row % 15));
            b[1] = static_cast<uint8_t>(((row / 15) & 0x0F) << 4 | (column & 0x0F));
        } else {
            b[0] = static_cast<uint8_t>((b[0] & 0xE0) | (row & 0x1F));
            b[1] = static_cast<uint8_t>(((column / 16) & 0x0F) << 4 | (column % 16));
        }
    }
};

struct Smb3Sprite {
    uint8_t id = 0, x = 0, y = 0; // horizontal: X = screen | column, Y = row; vertical: X = column, Y = screen | row
    bool operator==(const Smb3Sprite&) const = default;

    // Its cell (CODE_299BCC; CODE_299DCD for a vertical level): its row is
    // Y's page * 16 + row either way -- a vertical level's game Y counts
    // 256-pixel pages straight down its rows -- and its column X's screen *
    // 16 + column, or X's column alone in a vertical level.
    int CellColumn(bool vertical) const { return vertical ? (x & 0x0F) : (x >> 4) * 16 + (x & 0x0F); }
    int CellRow() const { return (y >> 4) * 16 + (y & 0x0F); }
    void PlaceAt(bool vertical, int column, int row) {
        x = static_cast<uint8_t>(vertical ? (column & 0x0F) : ((column / 16) & 0x0F) << 4 | (column % 16));
        y = static_cast<uint8_t>(row);
    }
};

struct Smb3AreaData {
    std::array<uint8_t, 13> header{};
    std::optional<std::array<uint8_t, 3>> group; // the alternate-area group
    std::vector<Smb3Object> objects;              // in stream order: later objects draw over earlier ones
    bool hasSprites = true;                        // false: a Toad house's (no list)
    uint8_t spriteLead = 0;                        // the list's first byte
    std::vector<Smb3Sprite> sprites;

    // Header byte 8's bit 4: a vertical area.
    bool Vertical() const { return (header[8] & 0x10) != 0; }
    // Every object's offset in the level data, as written.
    void Place();
    std::vector<uint8_t> LevelBytes() const;
    std::vector<uint8_t> SpriteBytes() const;
};

// How many bytes an entry takes in `tileset`'s stream, from its first and
// third bytes (b0: the bank in bits 5-7; b2: the ID): three, or four or
// five where the tileset's handler for it reads on.
size_t Smb3ObjectSize(uint8_t tileset, uint8_t b0, uint8_t b2);

// `area` read in `tileset` (the one the level is entered in: Level::
// smb3Tileset for its first area, the header's byte 8 for a second). Nothing
// (with `why`) when a stream does not end exactly at its $FF.
std::optional<Smb3AreaData> DecodeSmb3Area(const Smb3Area& area, uint8_t tileset, std::string& why);

// `area` cut back to its streams' ends, in `tileset`: the level data to its
// $FF, the sprite list to its (packs made before E7 step 1 copied 8 KB past
// each area's start). False when a stream has no end to cut at.
bool TrimSmb3Area(Smb3Area& area, uint8_t tileset);

// The level data at `address` on the cartridge, read as the loader reads it
// in `tileset`: its length to its $FF, 0 when there is none in its bank.
size_t Smb3LevelLength(const Soup::Bus& bus, uint32_t address, uint8_t tileset);

// The cartridge's areas (Smb3Probe's set, "the 211"): every world's map
// panels with a level tileset (1-14), and the second areas their headers
// name, each (level, tileset) once. World 3's panel #41 is left out: a dead
// table entry pairing 3-1's data with tileset 3, which the game never loads.
struct Smb3VanillaAreaRef {
    uint32_t level = 0, sprites = 0;
    uint8_t tileset = 0, world = 0;
};
std::vector<Smb3VanillaAreaRef> Smb3VanillaAreas(const Soup::Bus& bus);

// A level of the cartridge's as a pack level (E7 step 4: "Copy this level
// into the pack"): its area at `level` (its sprite list at `sprites` -- a
// Toad house's chest -- entered in `tileset`) and the second area its header
// names, each at its real length and answering as its original address
// (Smb3Area::identity), linked to each other (Smb3Area::alternate) when the
// second's header points back. Nothing when an area does not read.
std::optional<Level> Smb3VanillaLevel(const Soup::Bus& bus, uint32_t level, uint32_t sprites, uint8_t tileset,
                                      const std::string& name);

// What a head hitting metatile `tile` gets: CODE_23D567's bumpable ranges
// into DATA_21EBC3 -- 0 nothing, 1 a leaf (a mushroom when small), 2 a fire
// flower (the same), 3 a star, 4 a coin, 5 a star (a coin while the star is
// on), 6 a brick, 7 a vine, 8 ten coins, 9 a 1-up, $A a P-switch, $B a brick
// with a coin on top -- or -1 for a tile no head bumps.
int Smb3TileReward(const Soup::Bus& bus, uint8_t tile);

} // namespace Packs
