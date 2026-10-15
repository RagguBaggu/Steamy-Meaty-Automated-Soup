#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <string>
#include <vector>

#include "Games/Common/Foreign.h"
#include "Games/Common/LevelSource.h"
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
// Lost Levels, 6 SMB2, 8 SMB3), entered on `machine`'s cartridge by its own test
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
//  - SMB2: its decoder, too, leaves every sublevel in RAM; the sublevel the
//    level starts in is read (ReadSmb2Layout) once the player is in normal
//    play.
// All draw BG1's tiles with VRAM's 4bpp characters and CGRAM's palettes. A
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
                                              const Packs::SmbArea& area, uint8_t world, std::string& error, const Games::ReskinPatches& reskin = nullptr);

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
    // The tile animation (Packs/MapTiles.h): characters 0-127 in each of the
    // look's four frames ($1000 bytes each), and the world's frame lengths
    // (DATA_21E8E9: each shows for its value + 1 game frames).
    std::array<std::vector<uint8_t>, 4> frames;
    std::array<uint8_t, 4> times{};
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
    Games::ReskinPatches reskin;       // the area's, as the game applied it (its banked cells drawn from its pages)
};
// `reskin`: the area's, applied as the game applies one (Options::areaReskin).
std::optional<Smb3Stage> StageSmb3(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint32_t level, uint32_t sprites,
                                   uint8_t tileset, uint8_t world, std::string& error, const Games::ReskinPatches& reskin = nullptr);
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
// A palette entry's picture: an object as the game draws it, cut out of a
// canvas (the level editors' palettes show it on hover).
struct PalettePicture {
    std::vector<uint32_t> rgba;
    int w = 0, h = 0;
};
// The part (x, y, w, h) of `canvas`, kept inside it.
PalettePicture CutPicture(const LevelCanvas& canvas, int x, int y, int w, int h);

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
                                                  uint8_t tileset, std::string& error, const Games::ReskinPatches& reskin = nullptr);

// SMB2 sublevels (E8 step 3). The decoder leaves each sublevel in its own
// buffer: screen s at DATA_11AAF0/11AAFB/11AB06[s] plus the sublevel's offset
// DATA_11AB11 in the high byte, 15 rows of 16 metatiles (row << 4 | column),
// a flag plane $7000 on. A horizontal sublevel's screens lie side by side,
// a vertical one's stacked.
struct Smb2Layout {
    static constexpr int kScreenRows = 15;
    bool vertical = false;
    int screens = 0;
    uint8_t world = 0;      // $0635: world 4 recolours its flagged cells
    bool pyramid = false;   // $0773: the pyramid's flagged cells use their own tiles
    std::vector<uint8_t> tiles, flags;  // row * Columns() + column
    std::vector<uint32_t> addresses;    // each cell's in WRAM
    int Columns() const { return vertical ? 16 : screens * 16; }
    int Rows() const { return vertical ? screens * kScreenRows : kScreenRows; }
    size_t Index(int column, int row) const {
        return static_cast<size_t>(row) * static_cast<size_t>(Columns()) + static_cast<size_t>(column);
    }
};
// The current sublevel's ($0534) as the decoder left it.
Smb2Layout ReadSmb2Layout(const Soup::Bus& bus);
// A cell's four BG1 words (top-left, top-right, bottom-left, bottom-right)
// as CODE_14F24C / CODE_14EC4C pick them: an unflagged tile from
// DATA_11AD64's table for its top two bits, a flagged one from DATA_15A4C8's,
// with world 4's and the pyramid's changes.
std::array<uint16_t, 4> Smb2CellWords(const Soup::Bus& bus, const Smb2Layout& layout, int column, int row);
// The cell an address of the layout (or its flag plane) is; false if none.
bool Smb2CellOfAddress(const Smb2Layout& layout, uint32_t address, int& column, int& row);
// `layout` drawn with BG1's characters at `chrBase` (words) in `vram` and
// `cgram`'s palettes, over the backdrop colour.
LevelCanvas RenderSmb2Layout(const Smb2Layout& layout, const Soup::Bus& bus, const uint8_t* vram, const uint8_t* cgram,
                             uint32_t chrBase, const Games::GfxPatchSet* reskin = nullptr);
// One SMB2 sublevel as the game builds it from a pack level's own bytes: the
// game started in 1-1, the level installed alone (Packs::Installed, its
// rows of the area tables over its host's), and its sublevel `sublevel`
// streamed in as the loader does (Game::DebugStreamLevel), the object pass's
// writes logged by entry (DebugLogObjectStream / DebugLogLayoutWrites).
// Every entry's footprint is the cells it wrote in its sublevel's last pass.
// Leaves the cartridge mid-level and the level in the free banks: the caller
// powers on and clears them (Packs::ClearExpansion).
struct Smb2AreaCanvas {
    LevelCanvas picture;
    Smb2Layout layout;
    std::vector<uint8_t> vram, cgram;
    uint32_t chrBase = 0;
    std::vector<Smb3Footprint> entries; // by Packs::Smb2AreaData::entries index
    Games::ReskinPatches reskin;        // the sublevel's (its banked cells drawn from its pages)
};
// `reskin`: the sublevel's, on the ROM's graphics layer while it loads (its
// palette and Map16; the canvas's tiles are 1-1's load's) and its banked
// cells drawn from its pages.
std::optional<Smb2AreaCanvas> BuildSmb2AreaCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, const Packs::Level& level,
                                                  int sublevel, std::string& error, const Games::ReskinPatches& reskin = nullptr);

// `map`'s nine rows drawn with `look` (as BuildMapCanvas's picture), from its
// layout: CODE_209D7A's columns, and Dark Land's tiles 0-2 on screen 0 from
// the second page as CODE_29BE21 marks them.
// `frame` (0-3) draws characters 0-127 from that animation frame, those in
// `still` (Packs::MapTileReport::stillChars) and every one on a screen the
// animation stops on (Dark Land's last) from frame 0, as the game shows
// them; -1 draws VRAM as it was captured.
LevelCanvas RenderMap(const Packs::Map& map, const MapGraphics& look, int frame = -1,
                      const std::array<uint8_t, 16>* still = nullptr);
// The 256 map tiles, 16 to a row (a 256 x 256 picture).
LevelCanvas RenderMapTiles(const MapGraphics& look, int frame = -1);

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
// Which of a level's tiles: BG1/BG2's (4bpp), Layer 3's (2bpp) or the
// sprites' (4bpp, 512 by OAM tile number).
enum class GfxLayer : uint8_t { Bg, Layer3, Sprites };
struct GfxSources {
    uint8_t gameX2 = 0;   // 2 SMB1, 4 The Lost Levels, 6 SMB2, 8 SMB3
    uint32_t charBase = 0; // BG1's character base, a VRAM word address
    uint32_t layer3Base = 0;             // BG3's (words)
    uint32_t objBase = 0, objSecond = 0; // the OBJ name base and its second table, OBSEL's (words)
    uint8_t tileset = 0;  // SMB3: $070A
    std::vector<std::vector<uint32_t>> vram; // per VRAM byte (0x10000)
    std::vector<uint32_t> lastVram;          // per VRAM byte: the last address (0: none)
    std::array<uint32_t, 0x200> palette{};   // per CGRAM byte (0: not from the ROM)
    std::vector<uint8_t> vramBytes, cgramBytes; // VRAM and CGRAM as the capture ended
    // BG1 tile `n`'s 32 bytes' sources (`frame`: which address of each
    // byte's list; past a list's end, its last).
    uint32_t TileByte(int n, int k, size_t frame = 0) const;
    int Frames(int n) const; // how many addresses tile n's bytes had at most
    // The same for any layer's tile `n`, byte `k` (of TileSize).
    static int TileSize(GfxLayer layer) { return layer == GfxLayer::Layer3 ? 16 : 32; }
    size_t ByteAt(GfxLayer layer, int n, int k) const; // its VRAM byte address
    uint32_t TileByte(GfxLayer layer, int n, int k, size_t frame = 0) const;
    int Frames(GfxLayer layer, int n) const;
};
// `start` entered in game `gameX2` (Cartridge::StartTestLevel), played to
// normal play and `frames` frames more with nothing held, and its sources
// recorded. `eachFrame`, when given, runs before each frame (a pack's
// options). `enterArea`, when given, runs once the start is in normal play
// and takes the game into another area (a pipe's way in, a teleport); the
// capture then waits for normal play there. Leaves the cartridge mid-level.
std::optional<GfxSources> CaptureGfxSources(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                                            const Games::ForeignStart& start, int frames, std::string& error,
                                            const std::function<void()>& eachFrame = {},
                                            const std::function<void()>& enterArea = {});
// An SMB3 area's level data and sprite list mapped at the editor's scratch
// place in ROM (as BuildSmb3AreaCanvas draws one), for DebugForceLevel:
// `level` and `sprites` are where. False when it is too long.
bool MapSmb3Scratch(Soup::Bus& bus, const Packs::Smb3Area& area, uint32_t& level, uint32_t& sprites);
// The ROM address of metatile `m`'s 8 bytes (its top-left, bottom-left,
// top-right and bottom-right tilemap words) in game `gameX2`'s Map16 (SMB3:
// tileset `tileset`'s, `m` counting the page plane as $100), as each game's
// column builder finds it.
uint32_t Map16EntryAddress(const Soup::Bus& bus, uint8_t gameX2, uint8_t tileset, uint16_t m);

} // namespace Editor
