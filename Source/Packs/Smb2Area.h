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

// An SMB2 sublevel's level data and enemy list (docs/EDITOR_PLAN.md, E8),
// read into their parts as SMB2's decoder reads them and written back. Every
// entry keeps its own bytes, so a sublevel nobody edits encodes back as it
// was.
//
// The level data (CODE_12F55F, CODE_12F610):
//  - a 4-byte header: byte 0 bit 7 horizontal, bits 3-5 the background
//    palette, bits 0-1 the sprite palette; byte 1 bits 0-4 the starting
//    ground set ($1F: none); byte 2 the screens - 1 (high nibble) and two
//    tile variants; byte 3 bits 3-5 the ground type. Bits nobody reads are
//    kept as they are;
//  - entries: a position byte RC (R rows on, a 15th wrapping to the next
//    page; C the column) and an object byte -- four bytes for a door in
//    worlds 1-5, whose destination follows inline -- or a command $Fx:
//    $F0/$F1 a new ground set (2), $F2/$F3 a page or two on (1), $F4 back to
//    page 0 (1), $F5 the page's exit (3), $F6 a new ground type (2);
//  - $FF at an entry's start. At most 256 bytes in all (an 8-bit index).
// The enemy list (SMB2U_BufferSpriteListData, CODE_14AC56): a record per
// page, its count byte N (itself included), then (N - 1) / 2 pairs of an ID
// and a position; no terminator, so a list's length is its records'.
namespace Packs {

// A page of the stream is 15 rows (CODE_12F67C): a screen across in a
// horizontal level, a screen down in a vertical one.
inline constexpr int kSmb2PageRows = 15;

struct Smb2Entry {
    std::vector<uint8_t> b; // 1-4 bytes
    uint8_t offset = 0;     // in the level data (Smb2AreaData::Place)
    // Where it is (Smb2AreaData::Locate): an object's row counted down the
    // pages (page * 15 + row), a command's the cursor it is read at.
    int at = 0;
    int Page() const { return at / kSmb2PageRows; }
    int PageRow() const { return at % kSmb2PageRows; }
    bool IsPageSkip() const { return IsCommand() && (Command() == 2 || Command() == 3); }

    bool IsCommand() const { return (b[0] & 0xF0) == 0xF0; }
    uint8_t Command() const { return static_cast<uint8_t>(b[0] & 0x0F); }
    // An object's: the rows it moves the cursor on, its column, its byte.
    uint8_t RowAdvance() const { return static_cast<uint8_t>(b[0] >> 4); }
    uint8_t Column() const { return static_cast<uint8_t>(b[0] & 0x0F); }
    uint8_t Object() const { return b[1]; }
    // A door's destination, when it carries one inline (worlds 1-5):
    // [level, sublevel << 4 | page], as an $F5 command's.
    bool HasDestination() const { return (IsCommand() && Command() == 5) || (!IsCommand() && b.size() == 4); }
};

struct Smb2Enemy {
    uint8_t id = 0, xy = 0; // xy: column (high nibble) and row (low)
    bool operator==(const Smb2Enemy&) const = default;
};
struct Smb2EnemyPage {
    std::vector<Smb2Enemy> enemies;
    bool operator==(const Smb2EnemyPage&) const = default;
};

struct Smb2AreaData {
    std::array<uint8_t, 4> header{};
    std::vector<Smb2Entry> entries;
    std::vector<Smb2EnemyPage> pages;

    bool Horizontal() const { return (header[0] & 0x80) != 0; }
    int Screens() const { return (header[2] >> 4) + 1; }
    // Every entry's offset in the level data, as written.
    void Place();
    // Every entry's `at` from its bytes. An object's row advance R moves the
    // cursor R rows on, wrapping to the next page past row 14 (CODE_12F67C);
    // $F2 / $F3 move it to the start of the next page or the one after;
    // $F4 back to page 0. The terrain pass counts pages the same way.
    void Locate();
    // The reverse: every object's position byte, and the page skips between
    // entries, written again from the entries' `at` in their order: an
    // object at its row, a command on its page. $F2 / $F3 are dropped and
    // put back where a gap needs them. Every entry stays where the game puts
    // it (Smb2AreaCheck's re-encoding check). False, with `why`, when an
    // entry is before the cursor (an object before its predecessor).
    bool Reposition(std::string& why);
    // Where an object at `at` goes in the stream: before the first entry the
    // cursor passes it at. (The object pass draws in stream order, so later
    // objects draw over earlier ones.)
    size_t InsertionIndex(int at) const;
    std::vector<uint8_t> LevelBytes() const;
    std::vector<uint8_t> EnemyBytes() const;
};

// The catalogue (E8 step 4): an object byte's name (LevelLoad.cpp's
// handlers; the one-tile items from DATA_11B69F's notes), a sprite ID's
// (Notes.txt) and a command's. An object of types $3-$F has its size in
// the low nibble (its length less one).
std::string Smb2ObjectName(uint8_t object);
std::string Smb2SpriteName(uint8_t id);
const char* Smb2CommandName(uint8_t command);
inline bool Smb2ObjectSized(uint8_t object) { return object >= 0x30; }
// The level ID a new level plays as (Smb2PackLevel::host): one no code
// tests, 4-1 ($09) in worlds 1-5 and 6-2 ($10) after. Not $10 in worlds 1-5:
// a door there carries its destination inline, and the terrain pass reads
// those two bytes as an entry of their own, so a level byte of $10 or more
// would move the ground after the door a row on.
inline uint8_t Smb2NewLevelHost(uint8_t world) { return world <= 4 ? 0x09 : 0x10; }
inline constexpr int kSmb2SpriteIds = 0x4B; // $4B on crash (Notes.txt)

// Whether object byte `object` is a door that carries its destination
// inline in world `world` (0-based: worlds 1-5, CODE_12F92C's callers).
bool Smb2DoorCarriesDestination(uint8_t world, uint8_t object);
// The size of the entry starting with `lead` (and `object`, its next byte),
// in world `world`; 0 for $FF and for the invalid $F7-$FE.
size_t Smb2EntrySize(uint8_t world, uint8_t lead, uint8_t object);

// A sublevel's bytes read in world `world` (the level's: it decides a door's
// size). Nothing (with `why`) when the level data does not end exactly at
// its $FF, or the enemy bytes are not whole page records.
std::optional<Smb2AreaData> DecodeSmb2Area(const std::vector<uint8_t>& level, const std::vector<uint8_t>& enemies, uint8_t world,
                                           std::string& why);

// A pack level's world changed (`smb2World`, 0-based), every sublevel's
// doors re-encoded when the change crosses from worlds 1-5 to 6-7 or back:
// a door carries its destination inline in worlds 1-5
// (Smb2DoorCarriesDestination) and takes its page's $F5 exit in 6-7.
//  - Out of 1-5: a door's destination becomes its page's $F5 (one added
//    when the page has none).
//  - Into 1-5: a door takes its page's $F5, else the level's own sublevel 0.
//  - A new level's own host ID (Smb2NewLevelHost: $09 in 1-5, $10 after)
//    moves with it, in every destination naming it.
// False, with `why`, and the level unchanged: a page whose doors lead to
// different places (worlds 6-7 give a page one exit), or a sublevel that
// does not read.
bool Smb2SetWorld(Level& level, uint8_t world, std::string& why);

// The cartridge's: its 20 levels (the world a level counts as: level / 3,
// levels $12-$13 world 7), each level's highest sublevel (DATA_11CF30), and
// a sublevel's two streams' addresses (DATA_11D0AD / DATA_11D17F; the
// enemy-list tables at $11F4BB), in bank $11.
inline constexpr int kSmb2Levels = 20;
uint8_t Smb2WorldOf(uint8_t level);
uint8_t Smb2HighestSublevel(const Soup::Bus& bus, uint8_t level);
uint32_t Smb2LevelDataAddress(const Soup::Bus& bus, uint8_t level, uint8_t sublevel);
uint32_t Smb2EnemyListAddress(const Soup::Bus& bus, uint8_t level, uint8_t sublevel);
// A sublevel's two streams off the cartridge at their real lengths: the
// level data to its $FF; the enemy list to the next list's start (every
// level's ten sublevel pointers, used or not, mark where lists begin).
// Nothing when the level data has no end.
struct Smb2VanillaArea {
    std::vector<uint8_t> level, enemies;
    uint32_t levelAddress = 0, enemyAddress = 0;
};
std::optional<Smb2VanillaArea> ReadSmb2VanillaArea(const Soup::Bus& bus, uint8_t level, uint8_t sublevel);

// The tables a level's rows are in (Smb2Row; Pack::Level::smb2Rows), by
// area index (DATA_11D098[level] + row) unless said.
namespace Smb2Tables {
inline constexpr uint32_t kAreaIndex = 0x11D098;     // a level's first area index
inline constexpr uint32_t kLevelPtrLo = 0x11D0AD, kLevelPtrHi = 0x11D17F;
inline constexpr uint32_t kHighestSublevel = 0x11CF30; // by level
inline constexpr uint32_t kSong = 0x11B839;
inline constexpr std::array<uint32_t, 3> kGraphicsHi{0x13812A, 0x1381F2, 0x1382BA};
inline constexpr std::array<uint32_t, 3> kGraphicsBank{0x138382, 0x13844A, 0x138512};
inline constexpr uint32_t kGradient = 0x11CF52, kTerrain = 0x15A400, kLayer2Map16 = 0x13A61D, kLayer3Map16 = 0x15916B;
inline constexpr uint32_t kLayer2Base = 0x139E00; // by level: its first Layer 2 index
inline constexpr uint32_t kLayer2Lo = 0x139E16, kLayer2Hi = 0x139EE8;
inline constexpr uint32_t kEnemyHi1 = 0x11F4BB, kEnemyLo1 = 0x11F4D0, kEnemyHi2 = 0x11F4E5, kEnemyLo2 = 0x11F4FA; // by level
inline constexpr uint32_t kFixLists = 0x15B3F8; // by level, a word: CODE_15993E's tile list
inline constexpr uint16_t kEmptyFixList = 0xB4DC; // level 2's: just $FFFF
} // namespace Smb2Tables

// A cartridge level as a pack level (E8 step 4's "Copy into the pack"): its
// sublevels at their real lengths (each enemy list with what follows it to
// the 256 bytes the game copies, or to the bank's end: past it the game reads
// low WRAM), its rows of the area tables, its world,
// and itself as its identity. Nothing when a sublevel does not read.
std::optional<Level> Smb2VanillaLevel(const Soup::Bus& bus, uint8_t level, const std::string& name);
// A level's row `row` of the area tables, read off the cartridge.
Smb2Row ReadSmb2Row(const Soup::Bus& bus, uint8_t level, uint8_t row);

} // namespace Packs
