#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <string>
#include <vector>

#include "Games/Common/Foreign.h"
#include "Packs/Pack.h"

namespace Games::SMAS {
class Cartridge;
}
namespace Platform {
struct Machine;
}
namespace Soup {
class Bus;
}

// The level canvas (docs/EDITOR_PLAN.md, E1 step 3): a level drawn whole,
// left to right, as its own game decodes it -- read-only for now. Layers 2
// and 3 (hills, clouds, the water surface) and the sprites are not drawn;
// the foreground's transparent pixels show the backdrop colour.
namespace Editor {

struct LevelCanvas {
    static constexpr int kScreenWidth = 256;
    static constexpr int kVerticalScreenHeight = 240; // an SMB3 vertical level's screen: 15 metatile rows
    int screens = 0;
    int height = 0;             // SMB1/SMBLL 240 (30 tile rows), SMB3 432 (27 metatile rows)
    bool vertical = false;      // an SMB3 vertical level: one screen wide, its screens kVerticalScreenHeight tall
    std::vector<uint32_t> rgba; // Width() x height, row-major, as Soup::PPU's framebuffer
    int Width() const { return screens * kScreenWidth; }
    // The screen a canvas pixel is on: across, or down a vertical level.
    int ScreenAt(int x, int y) const { return vertical ? y / kVerticalScreenHeight : x / kScreenWidth; }
};

// The canvas of the level `start` names in `gameX2`'s game (2 SMB1, 4 The
// Lost Levels, 8 SMB3), entered on `machine`'s cartridge by its own test
// start (Cartridge::StartTestLevel). Leaves the cartridge mid-level: the
// caller powers it on again.
//  - SMB1/SMBLL: the game's own column pipeline builds the level ahead a
//    metatile at a time (Game::DebugScrollOneMetatile, the steps the camera
//    triggers); after each step's VBlank the new columns are read out of
//    BG1's tilemap in VRAM -- the game's own Map16 conversion. It stops a
//    screen past the column where the object stream reaches its $FD (the
//    parser's own test), so the last objects are whole.
//  - SMB3: its loader decodes the whole level into RAM, so once it has run,
//    every metatile is read from the layout at $7E2000 (a screen's rows from
//    DATA_218200, a page flag $2000 on) and turned into its four tiles by
//    the tileset's Map16 table (DATA_21CE5A/DATA_21CE80), as CODE_209D7A
//    builds a column (a vertical level's screens from DATA_21823C).
// Both draw BG1's tiles with VRAM's 4bpp characters and CGRAM's palettes. A
// vertical SMB3 level is drawn one screen wide and its screens tall
// (LevelCanvas::vertical).
// `eachFrame`, when given, runs before each of the start's frames: what sets
// a game's options (a pack's level sources) as the editor's play does, since
// a launch builds a fresh module.
std::optional<LevelCanvas> BuildCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                                       const Games::ForeignStart& start, std::string& error,
                                       const std::function<void()>& eachFrame = {});

// One SMB1 / The Lost Levels area as the game builds it from `area`'s own
// bytes, not the ROM's (E5 step 2: an area being edited): the game started
// in its 1-1, the area's streams put in the last free bank and handed to the
// loader through Options::levelSource for the area's byte, entered as a pipe
// enters it (DebugEnterArea) in `world` (0-based; The Lost Levels' 9-12, A-D,
// in hard mode), and its columns read as BuildCanvas reads them. Its pixel
// (x, y) is metatile column x / 16; a level object's row r is at y = 32 +
// 16r, a sprite's row r at y = 16r. Leaves the cartridge mid-level and the
// scratch bytes in the bank: the caller powers on again and clears them
// (Packs::ClearExpansion).
std::optional<LevelCanvas> BuildSmbAreaCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, Packs::Game game,
                                              const Packs::SmbArea& area, uint8_t world, std::string& error);

// The map canvas (E2 step 1): an SMB3 world's map drawn whole, read-only.
// Its picture is the map's nine rows (2-10, as the catalogue counts them:
// pixel Y $20-$AF) across all its screens; layout rows 0-1 and the bottom
// fill row are not drawn. Positions are map pixels (X from the map's left
// edge, Y from row 0), so a picture pixel is (x, y - kTopY).
struct MapSprite {
    int slot = 0;      // 0-8
    uint8_t id = 0;    // Overworld_OWSpr_SpriteID: $02 the airship, $03 a Hammer Bro...
    int x = 0, y = 0;
};
struct MapCanvas {
    static constexpr int kTopRow = 2, kRows = 9, kTopY = kTopRow * 16;
    int world = 0;     // 0-8 (8: the warp zone)
    LevelCanvas picture;
    bool hasStart = true;        // the warp zone has none (its Y byte is $FF)
    int startX = 0, startY = 0;  // where the player starts the world
    std::vector<MapSprite> sprites;
};

// World `world`'s map, entered as a new game from game select would enter it
// (Cartridge::DebugLaunchFromGameSelect), once its map engine is running.
// Read from the layout at $7E2000 (and its page plane at $7E4000) through
// tileset 0's Map16 table, as CODE_209D7A builds the map's columns; the map
// sprites from where InitOverworld put them. Leaves the cartridge on the map:
// the caller powers it on again.
std::optional<MapCanvas> BuildMapCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t world,
                                        std::string& error);

// What a map looks like (E2 step 5): a world's map loaded once, its BG1
// characters and palettes kept, and tileset 0's Map16 table -- enough to draw
// any map from its own data at once, as an edit happens, rather than through
// the cartridge. The graphics are the same for every world but world 5's sky;
// the map palette (CGRAM rows 4-7) is each world's.
struct MapGraphics {
    std::vector<uint8_t> vram, cgram;
    uint32_t chrBase = 0;          // words
    std::vector<uint8_t> map16;    // 512 metatiles x 8 bytes: top-left, bottom-left, top-right, bottom-right
};
std::optional<MapGraphics> CaptureMapGraphics(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t world,
                                              std::string& error);

// SMB3 areas drawn from their own bytes by the game's own loader (E7 step 2:
// the object catalogue's pictures and footprints; steps 3-4 build on it).
//
// A tileset staged once: a real level of it entered as the editor's play
// enters one (Cartridge::StartTestLevel, the level forced in through
// Game::DebugForceLevel), and kept -- WRAM as the level stands (the loader's
// starting state), BG1's characters and palettes, the level's own header
// and sprite list. Leaves the cartridge mid-level: the caller powers it on.
struct Smb3Stage {
    uint8_t tileset = 0, world = 0;
    uint32_t sprites = 0;              // the level's own sprite list, staged with any bytes
    std::array<uint8_t, 13> header{};  // the level's own
    std::vector<uint8_t> wram, vram, cgram;
    uint32_t chrBase = 0;              // words
};
std::optional<Smb3Stage> StageSmb3(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint32_t level, uint32_t sprites,
                                   uint8_t tileset, uint8_t world, std::string& error);
// A layout as the loader leaves it, as a grid of metatiles (the page flag,
// $7E4000, as +$100):
//  - horizontal: `screens` screens side by side, each 16 columns of 27 rows
//    (DATA_218200: a screen at $7E2000 + screen * $1B0, its rows 16 apart);
//  - vertical: `screens` screens stacked, each 15 rows of 16 columns, one
//    unbroken run of rows (DATA_21823C: a screen at $7E2000 + screen * $F0).
//    A game Y in such a level is its canvas pixel: DATA_21CEB2 adds 16 a
//    screen to its 256-pixel pages.
struct Smb3Layout {
    static constexpr int kRows = 27;               // a horizontal level's
    static constexpr int kVerticalScreenRows = 15; // a vertical level's screen
    bool vertical = false;
    int screens = 0;
    int columns = 0, rows = 0;
    std::vector<uint16_t> cells; // row * columns + column
    int Columns() const { return columns; }
    int Rows() const { return rows; }
    uint16_t At(int column, int row) const {
        return cells[static_cast<size_t>(row) * static_cast<size_t>(columns) + static_cast<size_t>(column)];
    }
};
// The cell a layout byte at `offset` from $7E2000 belongs to (its page plane,
// $2000 on, folds onto the same cell); false past the layout.
bool Smb3CellOfOffset(const Smb3Layout& layout, uint32_t offset, int& column, int& row);
// `level` (a header, a stream and its $FF) loaded by the loader alone
// (Game::DebugRunLoader) on `stage`'s WRAM, from the last free bank. Leaves
// the bytes there: the caller clears them (Packs::ClearExpansion) and powers
// on. Nothing, with `error`, when the loader stops short (some objects fed
// data their handler loops on, which a write budget catches). `raw`, when
// given, gets WRAM $2000-$5FFF (the layout and its page plane) as the loader
// left it.
std::optional<Smb3Layout> LoadSmb3Layout(Games::SMAS::Cartridge& cart, Platform::Machine& machine, const Smb3Stage& stage,
                                         const std::vector<uint8_t>& level, std::string& error,
                                         std::vector<uint8_t>* raw = nullptr);
// Cells [column, column + columns) x [row, row + rows) of `layout` drawn with
// `stage`'s graphics through its tileset's Map16 table, over its backdrop
// colour: a canvas from its top-left, whole screens (256 pixels) wide.
LevelCanvas RenderSmb3Cells(const Smb3Layout& layout, const Smb3Stage& stage, const Soup::Bus& bus, int column, int row,
                            int columns, int rows);

// One SMB3 area as the game builds it from the area's own bytes (E7 step 3):
// the bytes put in the last free bank, the tileset staged from them
// (StageSmb3: the area's own graphics and palette), and the loader run on
// them alone with its object stream and its layout writes logged
// (Game::DebugLogObjectStream / DebugLogLayoutWrites). Every object's
// footprint is the cells its handler wrote -- a later object may draw over
// some of them -- so the outlines are the game's own. A vertical area's
// picture is one screen wide and its screens tall. Leaves the cartridge
// mid-level and the bytes in the bank: the caller powers on and clears them
// (Packs::ClearExpansion).
struct Smb3Footprint {
    std::vector<std::pair<int, int>> cells; // (column, row), each once
    int x0 = 0, y0 = 0, x1 = -1, y1 = -1;   // their box, in metatiles (x1 < x0: none)
    bool Empty() const { return x1 < x0; }
};
struct Smb3AreaCanvas {
    LevelCanvas picture;                // the whole layout
    Smb3Stage stage;
    Smb3Layout layout;
    std::vector<Smb3Footprint> objects; // by Packs::Smb3AreaData::objects index
};
std::optional<Smb3AreaCanvas> BuildSmb3AreaCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, const Packs::Smb3Area& area,
                                                  uint8_t tileset, std::string& error);

// `map`'s nine rows drawn with `look` (as BuildMapCanvas's picture), from its
// layout: CODE_209D7A's columns, and Dark Land's tiles 0-2 on screen 0 from
// the second page as CODE_29BE21 marks them.
LevelCanvas RenderMap(const Packs::Map& map, const MapGraphics& look);
// The 256 map tiles, 16 to a row (a 256 x 256 picture).
LevelCanvas RenderMapTiles(const MapGraphics& look);

// Where a level's background bytes come from (docs/EDITOR_PLAN.md, E6 step
// 4: the remap view patches the ROM bytes behind what is on screen).
//  - Tiles: every ROM byte the game's own DMAs put in VRAM while the level
//    loads and plays on for a while (Soup::DMA's debug byte hook), each VRAM
//    byte with every address that reached it -- an animated tile's frames
//    all -- and the last; only addresses a reskin may patch
//    (Packs::GfxRegions).
//  - Palettes: each CGRAM byte's ROM source, as the game's palette load
//    copied it (the games' DebugPaletteSources).
//  - Map16: Map16EntryAddress.
struct GfxSources {
    uint8_t gameX2 = 0;   // 2 SMB1, 4 The Lost Levels, 8 SMB3
    uint32_t charBase = 0; // BG1's character base, a VRAM word address
    uint8_t tileset = 0;  // SMB3: $070A
    std::vector<std::vector<uint32_t>> vram; // per VRAM byte (0x10000)
    std::vector<uint32_t> lastVram;          // per VRAM byte: the last address (0: none)
    std::array<uint32_t, 0x200> palette{};   // per CGRAM byte (0: not from the ROM)
    std::vector<uint8_t> vramBytes, cgramBytes; // VRAM and CGRAM as the capture ended
    // BG1 tile `n`'s 32 bytes' sources (`frame`: which address of each
    // byte's list; past a list's end, its last).
    uint32_t TileByte(int n, int k, size_t frame = 0) const;
    int Frames(int n) const; // how many addresses tile n's bytes had at most
};
// `start` entered in game `gameX2` (Cartridge::StartTestLevel), played to
// normal play and `frames` frames more with nothing held, and its sources
// recorded. `eachFrame`, when given, runs before each frame (a pack's
// options). Leaves the cartridge mid-level.
std::optional<GfxSources> CaptureGfxSources(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                                            const Games::ForeignStart& start, int frames, std::string& error,
                                            const std::function<void()>& eachFrame = {});
// The ROM address of metatile `m`'s 8 bytes (its top-left, bottom-left,
// top-right and bottom-right tilemap words) in game `gameX2`'s Map16 (SMB3:
// tileset `tileset`'s, `m` counting the page plane as $100), as each game's
// column builder finds it.
uint32_t Map16EntryAddress(const Soup::Bus& bus, uint8_t gameX2, uint8_t tileset, uint16_t m);

} // namespace Editor
