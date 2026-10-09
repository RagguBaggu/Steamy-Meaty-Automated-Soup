#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Games/Common/MapStyle.h"

// A content pack (docs/EDITOR_PLAN.md §5): levels in each game's own format,
// and where they are played. On disk it is a folder:
//   pack.json    what a person reads -- the name, author, credits, format
//                version, and which slot plays which level;
//   content.bin  the levels' bytes, as chunks (Packs/ChunkIO.h).
// A pack never holds Nintendo's bytes except where a level started from a
// vanilla one is the user's edit of it (plan §5).
namespace Packs {

inline constexpr uint32_t kFormatVersion = 12; // 2: SMB3 maps; 3: map pipes; 4: nodes, arrivals, Add mode; 5: music;
                                               // 6: SMB1 / The Lost Levels campaigns; 7: an SMB3 Toad house's chest;
                                               // 8: reskins; 9: SMB2 levels; 10: SMB2 campaigns; 11: reskin pages;
                                               // 12: SMB2 reskins

// The Randomizer's game numbering.
enum class Game : uint8_t { Smb1 = 0, Smbll = 1, Smb2u = 2, Smb3 = 3 };
const char* GameName(Game game);

// Music (docs/EDITOR_PLAN.md §8, E4): what plays in place of an area's or a
// map's own song -- the original, one of the games' tracks (Packs/Music.h),
// or one of the pack's own .spc files. The engine's other songs (a star,
// a death, the course clear) are left as they are.
struct MusicChoice {
    enum class Kind : uint8_t { Original, Track, File };
    Kind kind = Kind::Original;
    std::string bank;      // Track: its bank (Packs::Track::bank; empty the shell's)
    uint8_t song = 0;      // Track: its number there
    std::string file;      // File: one of Pack::musicFiles, by name
    std::string hurryFile; // File, SMB1/SMBLL: the version for when time runs low (optional)
    uint32_t trimSamples = 0; // 32 kHz sample frames skipped at its start
    uint16_t volume = 100;    // percent
    bool operator==(const MusicChoice&) const = default;
};

// One of the pack's own music files: an .spc as imported.
struct MusicFile {
    std::string name; // unique in the pack
    std::vector<uint8_t> spc;
    bool operator==(const MusicFile&) const = default;
};

// A reskin (docs/EDITOR_PLAN.md, E6): changes to a game's background
// graphics, palettes and Map16 tables, laid over the ROM (a patch layer,
// Soup::RomLayer::Graphics) while an area that names it is loaded -- so a
// file the game shares between levels changes in those levels alone. Only
// what changes is kept, each run inside one of the game's patchable regions
// (Packs/Graphics.h): the pack holds the user's art, not the cartridge's.
struct GfxRun {
    uint32_t address = 0; // LoROM
    std::vector<uint8_t> bytes;
    bool operator==(const GfxRun&) const = default;
};
// E9: tiles past the level's VRAM. A page is up to 1,024 4bpp tiles (32
// bytes each, tile n at n * 32), read at the tile numbers the words name
// (the game's BG character base), and up to 128 colours of its own (BG
// palette rows 0-7) or none (the level's). A banked metatile names, for each
// of its four tilemap words, the page it draws from (index + 1; 0: VRAM).
// Its key is the game's own metatile: SMB1 / The Lost Levels the Map16 byte
// ($00-$FF); SMB3 its tileset << 16 | the metatile with the page plane as
// $100 ($000-$1FF); SMB2 its flag << 8 | the tile ($000-$1FF).
struct GfxPage {
    std::vector<uint8_t> tiles;    // a multiple of 32 bytes, at most 1,024 tiles
    std::vector<uint16_t> colours; // BGR555, at most 128
    bool operator==(const GfxPage&) const = default;
};
struct BankedMetatile {
    uint32_t metatile = 0;
    std::array<uint8_t, 4> page{}; // top-left, top-right, bottom-left, bottom-right
    bool operator==(const BankedMetatile&) const = default;
};
inline constexpr size_t kGfxPageTiles = 1024;
inline constexpr size_t kGfxPagesMax = 64; // BG and OBJ pages together (Soup::PPU guest banks 64-127)
// E9 step 4: a sprite drawn from an OBJ page. An OBJ page is a GfxPage of up
// to 512 tiles at the OAM's tile numbers (the name bit as 256), and up to
// 128 colours of its own (OBJ palettes 0-7). Every OAM entry a sprite of
// `id` draws in a frame takes the page: its own game's sprite ID, the one
// the slot holds (SMB1 / The Lost Levels $1C, SMB3 $0671).
struct SpriteSkin {
    uint16_t id = 0;
    uint8_t page = 1; // index + 1 in objPages
    bool operator==(const SpriteSkin&) const = default;
};
inline constexpr size_t kObjPageTiles = 512;

struct Reskin {
    std::string name; // unique in the pack
    Game game = Game::Smb1;
    std::vector<GfxRun> runs;
    std::vector<GfxPage> pages;          // E9 (pack format 11)
    std::vector<BankedMetatile> banked;  // E9
    std::vector<GfxPage> objPages;       // E9 step 4
    std::vector<SpriteSkin> sprites;     // E9 step 4
    bool operator==(const Reskin&) const = default;
};

// SMB1 / The Lost Levels: one area, as the cartridge's tables hold one.
struct SmbArea {
    // The area byte that names it inside its level ($0750: type in bits 5-6,
    // index in 0-4). A pack level's areas are its own namespace: pipes,
    // vines and $xE sprite entries reach them by these bytes, and a byte the
    // level does not define is the cartridge's area. Bits 0-6 name it: bit 7
    // is the sprite list's page flag, which an area change carries in ($A5
    // reaches $25), and LoadLevelHeader ignores it.
    uint8_t areaByte = 0;
    std::vector<uint8_t> objects; // the two header bytes, 2-byte objects, $FD
    std::vector<uint8_t> sprites; // 2-byte entries ($xE: 3), $FF
    MusicChoice music;            // in place of its own song
    std::string reskin;           // one of Pack::reskins, by name (empty: none)
    bool operator==(const SmbArea&) const = default;
};

// SMB3: one area.
struct Smb3Area {
    std::vector<uint8_t> level;   // the 13-byte header, the objects, $FF
    std::vector<uint8_t> sprites; // one byte, 3-byte entries, $FF
    // The area the header's first six bytes (the second area's level and
    // sprite pointers) name, by index in the level; -1 leaves them as
    // written (a vanilla address, or none).
    int16_t alternate = -1;
    // The address SMB3's address-keyed checks take this area for
    // (Games/Common/LevelSource.h, Smb3LevelIdentity); 0: its own.
    uint32_t identity = 0;
    // A Toad house has no sprite list (Packs/Smb3Area.h): its "sprite
    // pointer" is its chest's settings -- CODE_208710 keeps the low byte in
    // $0420 and the middle byte as the chest's contents index -- carried as
    // the pointer itself when `sprites` is empty.
    uint32_t chest = 0;
    MusicChoice music; // in place of its own song
    std::string reskin; // one of Pack::reskins, by name (empty: none)
    bool operator==(const Smb3Area&) const = default;
};

// SMB2: one sublevel (docs/EDITOR_PLAN.md, E8; Packs/Smb2Area.h).
struct Smb2Sublevel {
    std::vector<uint8_t> level;     // the 4-byte header, entries, $FF (at most 256 bytes)
    std::vector<uint8_t> enemies;   // its page records
    // What follows the records in the 256 bytes the game copies to $1B00: a
    // cartridge copy keeps the cartridge's (a short list reads on into
    // them); empty, and the rest is empty page records.
    std::vector<uint8_t> enemyTail;
    MusicChoice music;              // in place of its own song
    std::string reskin;             // E9: its reskin (Pack::reskins; empty: none)
    bool operator==(const Smb2Sublevel&) const = default;
};
// And a level's row of each area table, one per sublevel 0-9 (the subspace
// takes row 6's graphics): its song (DATA_11B839), three graphics sets
// (DATA_13812A..., each a high byte and a bank), sky gradient (DATA_11CF52,
// $FF none), terrain kind (DATA_15A400), Layer 2 and Layer 3 Map16 sets
// (DATA_13A61D, DATA_15916B) and Layer 2 background (one of the cartridge's
// headers, DATA_139E16 / DATA_139EE8).
struct Smb2Row {
    uint8_t song = 0;
    std::array<uint8_t, 3> graphicsHi{}, graphicsBank{};
    uint8_t gradient = 0xFF, terrain = 0, layer2Map16 = 0, layer3Map16 = 0;
    uint8_t layer2Lo = 0, layer2Hi = 0;
    bool operator==(const Smb2Row&) const = default;
};

struct Level {
    std::string name; // unique in the pack; slots name levels by it
    Game game = Game::Smb1;
    std::vector<SmbArea> smbAreas;   // SMB1/SMBLL: [0] is where it starts
    std::vector<Smb3Area> smb3Areas; // SMB3: [0] is the one the panel enters
    uint8_t smb3Tileset = 0;         // SMB3: $070A for areas[0]
    // SMB2: its sublevels ([0] is where it starts; a generic vase plays [4]),
    // their rows of the area tables, the world it counts as (0-6: its look,
    // its objects, a door's size), and the cartridge level it is a copy of
    // (its level ID: it plays as that level, Smb2PackLevel::host; -1: a new
    // level, played as 4-1 or 6-2, Smb2NewLevelHost).
    std::vector<Smb2Sublevel> smb2Areas;
    std::array<Smb2Row, 10> smb2Rows{};
    uint8_t smb2World = 0;
    int16_t smb2Identity = -1;
    bool operator==(const Level&) const = default;
};

// A level played in a slot of a game's own.
//  SMB1/SMBLL: world << 4 | the level-ID index ($075F/$0760, 0-based; the
//              index counts an intro area -- 1-2's pipe -- as its own).
//  SMB3:       the map panel, world << 12 | row << 8 | column, as
//              Randomizer::LevelEntry::id.
struct Slot {
    Game game = Game::Smb1;
    uint16_t slot = 0;
    std::string level;
    bool operator==(const Slot&) const = default;
};

// SMB3 maps (docs/EDITOR_PLAN.md §3, E2) ----------------------------------
//
// A map is not a world: a pack has any number of them, each loaded into a
// world slot when it is entered (the slot is the world its levels count as).
// Everything is stored as what it means -- cells, tiles, references -- and
// the port derives the cartridge's tables from it when it lays the map out.

// A square of the map: its screen (0-3), column (0-15) and row (map Y / 16;
// panels sit on rows 2-10).
struct MapCell {
    uint8_t screen = 0, column = 0, row = 0;
    bool operator==(const MapCell&) const = default;
    auto operator<=>(const MapCell&) const = default;
};

// What a panel opens. A reference, never the level's bytes.
struct PanelContent {
    enum class Kind : uint8_t {
        Vanilla,        // the cartridge's panel at `vanilla`: a level, a Toad house, a spade, a pipe, a battle...
        PackLevel,      // the pack's SMB3 level named `level`
        OtherGame,      // another game's level: the catalogue's (game, world, level), or the pack's `level`
        RandomizerSlot, // reserved for the randomizer's own maps (§9a): a slot the run fills
        MapLink,        // the pack's map named `level`, entered at its start or `to` (a warp pipe, a path off the edge)
        Pipe,           // a pipe to the square `to` on the same map, through one of the cartridge's pipe levels
    };
    Kind kind = Kind::Vanilla;
    // Vanilla: the original panel, world << 12 | row << 8 | column (the
    // column counted across screens), as Randomizer::LevelEntry::id -- world
    // 8 is the warp zone, whose panels name the world a pipe leads to (in a
    // pack: its first map that loads into that world).
    uint16_t vanilla = 0;
    std::string level;
    Game game = Game::Smb1;
    uint8_t world = 0, levelIndex = 0;
    MapCell to; // a Pipe's other end (one way: a pipe back is a panel there); a MapLink's arrival
    bool arrive = false;  // MapLink: the player arrives at `to` on that map, not at its start
    bool viaPipe = false; // MapLink: through one of the cartridge's pipe levels first, as a map pipe
    bool operator==(const PanelContent&) const = default;
};

struct MapPanel {
    MapCell cell;
    PanelContent content;
    bool operator==(const MapPanel&) const = default;
};

// A map sprite in one of the nine slots (slot 0 is the king's castle's Help,
// slot 1 the airship once it flies; ID 0 is an empty slot).
struct MapSprite {
    uint8_t id = 0;     // Misc_Defines_SMB3.asm's SpriteID_OWSprXX
    uint16_t x = 0;     // map pixels from the left edge
    uint8_t y = 0;      // map pixels from row 0
    uint8_t prize = 0;  // a Hammer Bro's item
    bool operator==(const MapSprite&) const = default;
};

// A lock, bridge or path a fortress's Boom Boom opens: his lock number (his
// spawn row in the fortress's sprite list, 1-4), the cell and the tile it
// becomes. Its screen address and cleared flag follow from the cell. The
// picture the reveal draws (top-left, top-right, bottom-left, bottom-right
// tilemap words) is its own: the cartridge's are drawn by hand and do not
// always match the tile's (a bridge is revealed as a path).
struct MapLock {
    uint8_t number = 1;
    MapCell cell;
    uint8_t tile = 0;
    std::array<uint16_t, 4> picture{};
    bool operator==(const MapLock&) const = default;
};

// A style's features (Games/Common/MapStyle.h): a preset brings its own, and
// each can be turned on or off.
using Games::Smb3MapFeature;
using Games::kFeatureDrawbridges;
using Games::kFeatureCanoe;
using Games::kFeatureSkyLook;
using Games::kFeatureCloudMusic;
using Games::kFeatureNoEdgeScroll;
using Games::kFeatureDarkLandLook;
using Games::kFeatureNoNSpade;
using Games::kFeatureWarpZone;

struct MapStyle {
    uint8_t preset = 0;       // the world (0-8) whose look it starts from: the map palette and tile animation
    uint8_t levelsWorld = 0;  // the world (0-7) its levels count as: the slot it loads into
    uint32_t features = 0;    // Smb3MapFeature
    uint8_t darkScreens = 0;  // a bit per screen in darkness (world 8: screen 2)
    bool operator==(const MapStyle&) const = default;
};
// The features and dark screens world `preset` has in the cartridge.
uint32_t PresetFeatures(uint8_t preset);
uint8_t PresetDarkScreens(uint8_t preset);

struct Map {
    static constexpr int kRows = 9;         // rows 2-10
    // A node: the cartridge's own world (0-7) as it is, a campaign entry and
    // a link's target like any map. Its layout and panels are a copy of the
    // cartridge's for the editor to show; nothing of them is laid out.
    int8_t cartridgeWorld = -1;
    bool Node() const { return cartridgeWorld >= 0; }
    static constexpr int kScreenBytes = 0x90;
    static constexpr int kMaxScreens = 15;  // the layout buffers' (a map past 4 keeps its clears in spare WRAM)
    static constexpr int kSpriteSlots = 9;
    std::string name;   // unique in the pack
    std::string label;  // what the status bar shows for its world: a digit; empty: the slot's number
    MapStyle style;
    uint8_t screens = 1;
    std::vector<uint8_t> layout;  // screens x 9 rows x 16 Map16 tiles, a screen at a time
    uint8_t bottomTile = 0;       // the fill under the map
    std::vector<MapPanel> panels; // in the order the game looks them up: screen, row, column
    std::array<MapSprite, kSpriteSlots> sprites{};
    bool hasStart = true;         // the warp zone has none
    MapCell start;
    std::vector<MapLock> locks;
    // Where the airship can land when it flees: three sets of six (the game
    // picks a set at random).
    std::array<std::array<MapCell, 6>, 3> airshipSpots{};
    uint8_t music = 0, returnMusic = 0; // on entering the map, and on coming back to it
    MusicChoice musicChoice;            // in place of that song
    uint8_t cameraCap = 0;              // MaxOverworldScreenXPos
    // Cells whose cleared state survives a reload or a game over (fortress
    // rubble, opened locks; DATA_218000).
    std::vector<MapCell> keptClears;
    uint8_t Tile(const MapCell& cell) const {
        return layout[static_cast<size_t>(cell.screen) * kScreenBytes + static_cast<size_t>(cell.row - 2) * 16 + cell.column];
    }
    bool operator==(const Map&) const = default;
};

// How a pack's SMB3 maps meet the cartridge's worlds.
enum class MapMode : uint8_t {
    Replace, // the maps are the game: a new game starts on the first
    Add,     // the cartridge's game, with the pack's maps reached from it (the warp zone)
};

// SMB1 / The Lost Levels campaigns (docs/EDITOR_PLAN.md, E5 step 3) --------
//
// A game's worlds as the pack plays them: each an ordered list of levels,
// the pack's or the cartridge's. A campaign is Replace (its worlds are the
// game: a new game starts in its first) or Add (the cartridge's game, its
// worlds played after the cartridge's last: SMB1's 8-4, in place of the
// second quest; The Lost Levels' D-4).

// One level of a world: the cartridge's, as people name it (world and
// level as the game shows them, 0-based: "1-2" is world 0, level 1, its
// pipe intro included), or the pack's by name. A cartridge level plays as
// the cartridge has it, whatever the pack slots there.
struct CampaignLevel {
    enum class Kind : uint8_t { Cartridge, Pack };
    Kind kind = Kind::Cartridge;
    uint8_t world = 0, level = 0; // Cartridge
    std::string name;             // Pack
    bool operator==(const CampaignLevel&) const = default;
};

struct CampaignWorld {
    // What the status bar and the preview show for it: one character, 1-9
    // or A-Z (the font's tiles); empty: its place in the campaign (counted
    // on from the cartridge's last world in Add mode), 10 on as A on.
    std::string label;
    // The cartridge world it counts as for everything the games key on the
    // world (Bowser's fire and hammers, the fake Bowsers, the loops, the
    // hidden 1-up, Toad or Peach at its end): SMB1 0-7, The Lost Levels
    // 0-12 (8 is world 9, 9-12 A-D).
    uint8_t countsAs = 0;
    // SMB1's second quest / The Lost Levels' hard mode while it is played
    // (the faster enemies, the entries marked for it). The Lost Levels'
    // A-D are worlds 1-4 in hard mode.
    bool hard = false;
    std::vector<CampaignLevel> levels;
    bool operator==(const CampaignWorld&) const = default;
};

enum class CampaignMode : uint8_t { Replace, Add };

struct Campaign {
    Game game = Game::Smb1; // Smb1, Smbll or Smb2u (E8 step 5)
    CampaignMode mode = CampaignMode::Replace;
    std::vector<CampaignWorld> worlds;
    bool operator==(const Campaign&) const = default;
};
// What `label` draws as, a status-bar tile (1-9, A-Z: 10-35); nothing if
// it is not one character of those.
std::optional<uint8_t> CampaignLabelTile(const std::string& label);
// "1-2", "A-1": a cartridge level as people say it.
std::string CartridgeLevelName(Game game, uint8_t world, uint8_t level);
// A campaign's game's own worlds (SMB1 8, The Lost Levels 13, SMB2 7) and
// the levels of each (SMB1 / The Lost Levels 4 entries, intros included;
// SMB2 3, its world 7 2).
int CampaignWorlds(Game game);
int CampaignWorldLevels(Game game, int world);
// What world `index` of `campaign` shows: its label, else its place (after
// the cartridge's worlds in Add mode) as 1-9 then A-Z; empty past Z.
std::string CampaignShownLabel(const Campaign& campaign, size_t index);
// The cartridge's own worlds as a campaign, each counting as itself with
// its four levels (The Lost Levels' A-D in hard mode): where one starts.
Campaign CartridgeCampaign(Game game);

struct Pack {
    std::string id; // stable across edits: saves are kept under it
    std::string name;
    std::string author;
    std::string credits;
    std::vector<Level> levels;
    std::vector<Slot> slots;
    std::vector<Map> maps; // SMB3's, in campaign order
    MapMode mapMode = MapMode::Replace;
    std::vector<MusicFile> musicFiles;
    // The cartridge's own areas' music: the game, and the area as it names
    // it -- SMB1/SMBLL its area byte ($0750; bits 0-6 match), SMB3 its level data's address,
    // SMB2 its level and sublevel (level << 8 | sublevel).
    // (A pack level's areas carry their own.)
    struct AreaMusic {
        Game game = Game::Smb1;
        uint32_t area = 0;
        MusicChoice music;
        bool operator==(const AreaMusic&) const = default;
    };
    std::vector<AreaMusic> areaMusic;
    // The reskins (E6), and the cartridge's areas that take one, keyed as
    // AreaMusic's are (a pack's own areas name theirs: SmbArea::reskin,
    // Smb3Area::reskin).
    std::vector<Reskin> reskins;
    struct AreaReskin {
        Game game = Game::Smb1;
        uint32_t area = 0;
        std::string reskin;
        bool operator==(const AreaReskin&) const = default;
    };
    std::vector<AreaReskin> areaReskins;
    const Reskin* FindReskin(const std::string& name) const;
    std::vector<Campaign> campaigns; // SMB1's and The Lost Levels', one each at most
    const Campaign* FindCampaign(Game game) const;
    const MusicFile* FindMusic(const std::string& name) const;
    const Level* Find(const std::string& name) const;
    const Map* FindMap(const std::string& name) const;
    bool operator==(const Pack&) const = default;
};

bool Save(const Pack& pack, const std::filesystem::path& dir, std::string& error);
std::optional<Pack> Load(const std::filesystem::path& dir, std::string& error);

} // namespace Packs
