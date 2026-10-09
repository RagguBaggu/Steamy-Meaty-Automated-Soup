#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Packs/Pack.h"

// SMB1 and The Lost Levels: one area's data as the editor sees it
// (docs/EDITOR_PLAN.md §14, "E5: what the research found"). An area is two
// header bytes, an object stream ended by $FD and a sprite list ended by $FF
// (Packs::SmbArea holds them as bytes). Here each object and sprite entry
// keeps its own bytes -- several encodings mean the same thing to the game,
// and vanilla uses them, so bytes are only rewritten when an entry is
// edited -- with what they mean worked out: the page and column the game
// places it at, and its name in that game.
namespace Packs {

// The two header bytes (CODE_04C041 / CODE_0EC3BD).
struct SmbHeader {
    std::array<uint8_t, 2> bytes{};
    uint8_t ForegroundScenery() const { return bytes[0] & 0x07; } // 4-7: a background colour instead
    uint8_t Entrance() const { return (bytes[0] >> 3) & 0x07; }   // $0710
    uint8_t Timer() const { return bytes[0] >> 6; }               // 0: kept, 1-3: 400/300/200
    uint8_t Terrain() const { return bytes[1] & 0x0F; }           // $0727, the ground pattern
    uint8_t BackgroundScenery() const { return (bytes[1] >> 4) & 0x03; } // $0742
    uint8_t Style() const { return bytes[1] >> 6; }               // $0733; 3: the cloud override
    void SetForegroundScenery(uint8_t v) { bytes[0] = static_cast<uint8_t>((bytes[0] & ~0x07) | (v & 0x07)); }
    void SetEntrance(uint8_t v) { bytes[0] = static_cast<uint8_t>((bytes[0] & ~0x38) | ((v & 0x07) << 3)); }
    void SetTimer(uint8_t v) { bytes[0] = static_cast<uint8_t>((bytes[0] & ~0xC0) | ((v & 0x03) << 6)); }
    void SetTerrain(uint8_t v) { bytes[1] = static_cast<uint8_t>((bytes[1] & ~0x0F) | (v & 0x0F)); }
    void SetBackgroundScenery(uint8_t v) { bytes[1] = static_cast<uint8_t>((bytes[1] & ~0x30) | ((v & 0x03) << 4)); }
    void SetStyle(uint8_t v) { bytes[1] = static_cast<uint8_t>((bytes[1] & ~0xC0) | ((v & 0x03) << 6)); }
};

// One object of the stream: two bytes, three when its row is $F.
struct SmbObject {
    std::array<uint8_t, 3> b{};
    uint8_t Size() const { return (b[0] & 0x0F) == 0x0F ? 3 : 2; }
    uint8_t Column() const { return b[0] >> 4; }
    uint8_t Row() const { return b[0] & 0x0F; }
    // Bit 7 of its last byte: the page advances by one before it.
    bool PageFlag() const { return (b[Size() - 1] & 0x80) != 0; }
    // A row-$D object with byte 1's bit 6 clear sets the page instead.
    bool IsPageSkip() const { return Row() == 0x0D && (b[1] & 0x40) == 0; }
    uint8_t SkipTo() const { return b[1] & 0x1F; }
    // Rows 0-$C: byte 1's type (bits 4-6) and size (bits 0-3).
    uint8_t Type() const { return (b[1] >> 4) & 0x07; }
    uint8_t Length() const { return b[1] & 0x0F; }
    // Row $F, the SMAS alternate objects: byte 1 is the row it draws at
    // (high nibble) and its size (low), byte 2's bits 0-6 an index into a
    // word table (even: anything odd reads half of two pointers).
    uint8_t AlternateIndex() const { return b[2] & 0x7F; }
    void SetPageFlag(bool on);

    // Worked out by SmbAreaData::Place: the page the game places it on
    // (the page a skip sets, for a skip) and its offset in the stream, from
    // the first object (the game's $072C once the header is passed).
    uint16_t page = 0;
    uint16_t offset = 0;
    uint16_t X() const { return static_cast<uint16_t>(page * 16 + Column()); } // in metatile columns
};

// One sprite-list entry: two bytes, three for a row-$E area change.
struct SmbSprite {
    std::array<uint8_t, 3> b{};
    uint8_t Size() const { return (b[0] & 0x0F) == 0x0E ? 3 : 2; }
    uint8_t Column() const { return b[0] >> 4; }
    uint8_t Row() const { return b[0] & 0x0F; }
    bool PageFlag() const { return (b[1] & 0x80) != 0; }
    // Row $F: the page the following entries are on (byte 1, bits 0-5).
    bool IsPageJump() const { return Row() == 0x0F; }
    uint8_t JumpTo() const { return b[1] & 0x3F; }
    // Row $E: where a pipe or vine here leads -- the area byte (bit 7 is the
    // page flag too, and goes into $0750 with it), the world it applies in
    // (byte 2, bits 5-7) and the page it starts on (bits 0-4).
    bool IsAreaChange() const { return Row() == 0x0E; }
    uint8_t AreaByte() const { return b[1]; }
    uint8_t AreaWorld() const { return b[2] >> 5; }
    uint8_t AreaPage() const { return b[2] & 0x1F; }
    // Otherwise an enemy or thing: its ID, and whether it only appears in
    // SMB1's second quest / The Lost Levels' hard mode.
    uint8_t Id() const { return b[1] & 0x3F; }
    bool HardOnly() const { return (b[1] & 0x40) != 0; }
    void SetPageFlag(bool on) { b[1] = static_cast<uint8_t>(on ? (b[1] | 0x80) : (b[1] & 0x7F)); }

    uint16_t page = 0;  // by SmbAreaData::Place
    uint16_t offset = 0;
    uint16_t X() const { return static_cast<uint16_t>(page * 16 + Column()); }
};

struct SmbAreaData {
    SmbHeader header;
    std::vector<SmbObject> objects; // the $FD left out
    std::vector<SmbSprite> sprites; // the $FF left out

    // Every entry's page and offset, as the game's parsers work them out
    // (CODE_03A5CC's $072A/$072B, CODE_03C4DA's $073B): a page flag
    // advances the page once, and a skip or jump sets it unless that entry's
    // flag already moved it. The sprite list's guard outlives a page jump,
    // so the entry after one has its page flag swallowed (and is never a
    // jump itself). Checked against the games' own parsers over every
    // vanilla area (Tools/SmbAreaCheck).
    void Place();
    // The streams written again from each entry's `page` and column (as an
    // edit leaves them), the order and the page bits worked out afresh: every
    // entry in column order (the decoder and the parser take them as the
    // camera reaches them, never out of order; entries at one column keep
    // their order), its page flag set when it is one page on, and a page
    // skip (objects, row $D) or page jump (sprites, row $F) before it when it
    // is further on. An area change's page flag is its area byte's bit 7,
    // which names the same area. Pages run 0-31. Then Place. An area with an
    // area-loop command restarts its stream at fixed offsets
    // (kLoopRestartLevelDataIndex), which this moves: see HasAreaLoop.
    void Repage();
    bool HasAreaLoop() const;
    // Back to Pack::SmbArea's bytes.
    std::vector<uint8_t> ObjectBytes() const;
    std::vector<uint8_t> SpriteBytes() const;
};

// `area`'s bytes read into entries and placed. Nothing (with `why`) when a
// stream does not end where it should -- a byte past its terminator, or
// none.
std::optional<SmbAreaData> DecodeSmbArea(const SmbArea& area, std::string& why);

// The screens the area can be started on mid-way (Games::ForeignStart::
// startHere, the game's own restart past a checkpoint): screen 0 and every
// page an object -- not a page skip -- is placed on, in order. A start sets
// the decoder's backloading flag ($0728), and only an object on exactly the
// start's page ends it (CODE_03A769): the cartridge's checkpoints are all on
// such pages, and from any other screen the decoder loops for good.
std::vector<int> SmbStartScreens(const SmbAreaData& data);
// The last of `screens` at or before `screen` (0 when none is).
int SmbStartScreenAtOrBefore(const std::vector<int>& screens, int screen);

// What an object is, in `game` (Smb1 or Smbll): its name, and what its size
// field is (the width or height it draws, size + 1), if anything.
struct SmbObjectInfo {
    std::string name;
    enum class Extent : uint8_t { None, Width, Height } extent = Extent::None;
    uint8_t length = 0; // the width or height, in metatiles
};
SmbObjectInfo DescribeSmbObject(Game game, const SmbObject& object);

// The decoder works on five objects at once (CODE_03A5CC's slots, $1300),
// each holding its slot for every column it spans (a command, a block, a
// column of bricks: one; a row or a hole: its width; a pipe: two). It reads
// the stream in order: an object whose column comes while all five are busy
// stays at the stream's head and holds back everything after it, and once
// its page passes it is skipped -- with every object after it on that page.
// The forecast runs that, column by column: how many slots are busy at each
// absolute metatile column, and which objects (indices in `objects`) the
// game will never draw. The editor's meter shows both.
constexpr int kSmbObjectSlots = 5;
struct SmbDecodeForecast {
    std::vector<int> busy;    // by absolute metatile column
    std::vector<int> dropped; // object indices
};
SmbDecodeForecast SmbForecastDecode(Game game, const SmbAreaData& area);
// The sprite list's index is eight bits ($0739): 256 bytes, its $FF too.
constexpr int kSmbSpriteListBytes = 256;

// What the editor can add (E5 step 2): each kind of object and sprite-list
// entry as a template -- its bytes with column 0 and a usual row, which a
// placement replaces (SmbPlace) -- under a group for the palette.
struct SmbObjectKind {
    std::string group, name;
    SmbObject object;
};
std::vector<SmbObjectKind> SmbObjectPalette(Game game);
struct SmbSpriteKind {
    std::string group, name;
    SmbSprite sprite;
};
std::vector<SmbSpriteKind> SmbSpritePalette(Game game);
// `object` put at absolute metatile column `x` and, where its kind has one,
// metatile row `row` (rows 0-11; an alternate object keeps its own row in
// byte 1); `sprite` the same (rows 0-13; an area change or a page jump
// keeps its row). The page goes in `page`, for SmbAreaData::Repage.
void SmbPlace(SmbObject& object, int x, int row);
void SmbPlace(SmbSprite& sprite, int x, int row);
// An object's size field set to draw `length` metatiles (1-16; a pipe 1-8,
// keeping whether it is enterable); does nothing to a kind with no size.
void SmbSetLength(SmbObject& object, int length);

// An enemy's or thing's name by sprite ID (the listing's SpriteID_NorSprXXX;
// The Lost Levels' $04 is its red Piranha Plant).
std::string SmbSpriteName(Game game, uint8_t id);
std::string DescribeSmbSprite(Game game, const SmbSprite& sprite);

} // namespace Packs
