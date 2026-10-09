#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "Packs/Smb3Area.h"

// SMB3's level objects and sprites by name (docs/EDITOR_PLAN.md, E7 step 2).
//
// A tileset's objects come from its object set's two tables (resizable and
// static); tilesets that share the tables share the set. What every slot
// does was measured by the game's own loader (SMASEditor --smb3-sheets, into
// Generated/Smb3Catalog.inc by Tools/Smb3Catalog/make_tables.py): whether it
// draws, its bytes, and what its size nibble and a fourth byte stretch.
// Names are the disassembly's where it has them (tileset 1's resizable
// objects), the game's own for the item blocks (what a head gets from the
// tile, Smb3TileReward), and otherwise what the slot draws. A slot nobody
// named is called by its shape and the metatile it places, so every object
// has a name; the editor shows each beside its picture.
namespace Packs {

enum class Smb3ObjectSet : uint8_t { None, Plains, Fortress, Hills, Sky, Pipes, Water, Desert, Airship };
// The set `tileset`'s objects come from (None: the map, the minigames,
// Battle Mode).
Smb3ObjectSet Smb3ObjectSetFor(uint8_t tileset);
// "Constructed plain", "Fortress and castle"... (DATA_209BCC's names).
const char* Smb3TilesetName(uint8_t tileset);

// What a slot's size nibble, or a fourth byte, makes bigger.
enum class Smb3Extent : uint8_t { None, Width, Height, Both };

struct Smb3ObjectInfo {
    std::string name;
    bool drawn = false;          // measured: the loader drew something for it alone
    bool named = false;          // a name of its own (else its shape and tile)
    uint8_t bytes = 3;
    Smb3Extent size = Smb3Extent::None;  // a resizable object's size nibble
    Smb3Extent extra = Smb3Extent::None; // a 4-byte object's fourth byte
};
// `object` in `tileset`'s set. A screen exit is "Screen exit".
Smb3ObjectInfo DescribeSmb3Object(uint8_t tileset, const Smb3Object& object);

// The palette: every slot of `tileset`'s set that draws, as an object to
// place (row 0, screen 0, column 0; size 2; a fourth or fifth byte 3).
struct Smb3ObjectKind {
    std::string name;
    Smb3Object object;
};
std::vector<Smb3ObjectKind> Smb3ObjectPalette(uint8_t tileset);

// Every slot with a name of its own, in each set (the shared ones in every
// level set): for a check that each is a slot the game has.
struct Smb3NamedSlot {
    Smb3ObjectSet set;
    bool isStatic;
    uint8_t slot;
    std::string name;
};
std::vector<Smb3NamedSlot> Smb3NamedSlots();
// Whether the loader drew something for the slot alone (the measurements).
bool Smb3SlotMeasured(Smb3ObjectSet set, bool isStatic, uint8_t slot);

// The header's fields past its two pointers (bytes 6-12), as
// SMB3_LoadLevelDataAndHeader reads them: `bits` bits at `shift` in byte
// `byte`. A field the game reads only on a level's own start (not a pipe's
// arrival) says so in its note.
struct Smb3HeaderField {
    const char* name;
    uint8_t byte, shift, bits;
    const char* note;
    uint8_t Get(const std::array<uint8_t, 13>& header) const {
        return static_cast<uint8_t>((header[byte] >> shift) & ((1u << bits) - 1));
    }
    void Set(std::array<uint8_t, 13>& header, uint8_t value) const {
        const uint8_t mask = static_cast<uint8_t>(((1u << bits) - 1) << shift);
        header[byte] = static_cast<uint8_t>((header[byte] & ~mask) | ((value << shift) & mask));
    }
};
const std::vector<Smb3HeaderField>& Smb3HeaderFields();

// A normal sprite's name ("Goomba"), or "Sprite $XX" past the list.
std::string Smb3SpriteName(uint8_t id);

} // namespace Packs
