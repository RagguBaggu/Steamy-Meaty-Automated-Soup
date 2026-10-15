#include "Games/SMB3/Game.h"

#include <algorithm>
#include <vector>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Games/SMAS/EnhancedSave.h"
#include "Games/SMB3/EnhancedSaveMap.h"
#include "Games/SMB3/Generated/Defs.h"

// The map (M2): from CODE_2080B9, the new-game path out of the title
// screen, and CODE_2080E5, every return to the map, through the map load
// -- the overworld music bank, the $7FFB00 unpack, the layout, the columns,
// the status bar, the borders, the graphics and the palettes -- into the
// map's frame loop at CODE_20843B. The map engine itself (CODE_2380AB: the
// player, the map sprites, the processes) is M6's, so the loop runs with
// it stubbed and the map sits still with its tiles animating.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (Game.h, point 3). The region of bank
// $20 from $2098D0 sits $3B bytes above its names, so CODE_2095D5 is
// $209610; everything here in banks $21-$2A is at its name.

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_228B5C = 0x228B5C;  // the stripe images, 3 bytes per index
constexpr uint32_t kDATA_209607 = 0x209642;  // the Map16 floor attributes per tileset, `dl`
constexpr uint32_t kDATA_218000 = 0x218000;  // the cleared-levels masks, $40 per world
constexpr uint32_t kDATA_218200 = 0x218200;  // the layout rows' WRAM addresses, per screen
constexpr uint32_t kDATA_21823C = 0x21823C;  // a vertical level's rows, low bytes
constexpr uint32_t kDATA_21824C = 0x21824C;  // and high bytes
constexpr uint32_t kOverworldLayoutPtrs = 0x2AE256;  // SMB3_OverworldLayoutDataAndPointers_Ptrs
constexpr uint8_t kOverworldLayoutBank = 0x2A;       // SMB3_OverworldLayoutDataAndPointers_Main>>16
constexpr uint32_t kDATA_21D776 = 0x21D776;  // $073B per world
constexpr uint32_t kDATA_21D77F = 0x21D77F;  // the background colour setting per world
constexpr uint32_t kDATA_21D788 = 0x21D788;  // the cleared-level bits, by row
constexpr uint32_t kDATA_21D790 = 0x21D790;  // tiles that change when cleared...
constexpr uint32_t kDATA_21D798 = 0x21D798;  // ...and what they change to
constexpr uint32_t kDATA_21D7A0 = 0x21D7A0;  // tiles that become a cleared panel
constexpr uint32_t kDATA_21D7A5 = 0x21D7A5;  // the cleared panels (Mario's, Luigi's) per tile page
constexpr uint32_t kDATA_21D7AD = 0x21D7AD;  // the layout's bottom rows' fill tile per world
constexpr uint32_t kDATA_29BE00 = 0x29BE00;  // the first solid tile per tile page
constexpr uint32_t kDATA_21CE5A = 0x21CE5A;  // the Map16 tiles per tileset (listing CODE_21CE5A)
constexpr uint32_t kDATA_21CE80 = 0x21CE80;  // and their banks (listing CODE_21CE80)
constexpr uint32_t kDATA_21CE93 = 0x21CE93;  // the column loader's step, per direction
constexpr uint32_t kDATA_21CE95 = 0x21CE95;
constexpr uint32_t kDATA_21CE97 = 0x21CE97;
constexpr uint32_t kDATA_21E3A5 = 0x21E3A5;  // $1EEC per world
constexpr uint32_t kOWSprInitialYPosLoPtrs = 0x21E3AD;
constexpr uint32_t kOWSprInitialXPosHiPtrs = 0x21E3BD;
constexpr uint32_t kOWSprInitialXPosLoPtrs = 0x21E3CD;
constexpr uint32_t kOWSprIDPtrs = 0x21E3DD;
constexpr uint32_t kOWHammerBroPrizePtrs = 0x21E3ED;
constexpr uint32_t kStartingOverworldPlayerYPos = 0x21C96D;
constexpr uint32_t kDATA_21E575 = 0x21E575;  // the fleeing airship's first position per world
constexpr uint32_t kDATA_21E57D = 0x21E57D;  // plus a random 0-15 offset
constexpr uint32_t kInitialWorldMapMusic = 0x21CA0B;
constexpr uint32_t kDATA_3C8B80 = 0x3C8B80;  // palette row $0D on the map
constexpr uint32_t kDATA_21E8E9 = 0x21E8E9;  // the map tile animation's frame lengths
constexpr uint32_t kDATA_21E90D = 0x21E90D;  // its source per frame: bank...
constexpr uint32_t kDATA_21E915 = 0x21E915;  // ...high byte...
constexpr uint32_t kDATA_21E91D = 0x21E91D;  // ...low byte
constexpr uint32_t kDATA_21E925 = 0x21E925;  // the source step per upload
constexpr uint32_t kDATA_21E935 = 0x21E935;  // the VRAM step per upload

// SMB3_UploadMusicBank_Overworld's DMA: $2800 bytes from $07C000 (the
// ROM's immediates; the stream itself is SMB3_MusicBank_Overworld's
// $1CFE, and the tail is wiped along with the rest of $7F0000-$7FBFFF).
constexpr uint32_t kOverworldMusicBank = 0x07C000;
constexpr uint16_t kOverworldMusicBankCopySize = 0x2800;

// The map's graphics (CODE_208251's DMA block, immediates from the ROM).
constexpr uint32_t kAnimatedOverworldTiles5 = 0x39C000;  // SMB3_Bank39Graphics_FG_AnimatedOverworldTiles5
constexpr uint32_t kStaticOverworldTiles = 0x31B000;     // SMB3_Bank41Graphics_FG_StaticOverworldTiles
constexpr uint32_t kAnimatedOverworldTiles1 = 0x31A000;  // SMB3_Bank41Graphics_FG_AnimatedOverworldTiles1
constexpr uint32_t kLayer3Letters = 0x388000;            // SMB3_Bank38Graphics_Layer3_Letters, $1000
constexpr uint32_t kSpriteOverworld = 0x38C000;          // SMB3_Bank38Graphics_Sprite_Overworld, $4000
constexpr uint32_t kDATA_218000_ClearMasks = 0x218000;   // the game over's cleared-level masks, 64 per world
constexpr uint32_t kDATA_21CDDB_MapBros = 0x21CDDB;      // the three map enemies a game over removes

// SMB3_IndividualPlayerData's field offsets from ReserveSlots, and the
// stride between the two players.
constexpr uint8_t kPlayerDataStride = IndividualPlayerData::ReserveSlots(1) - IndividualPlayerData::ReserveSlots(0);
constexpr uint8_t kScoreOffset = IndividualPlayerData::Score(0) - IndividualPlayerData::ReserveSlots(0);

} // namespace

// --- a content pack's maps (not in the cartridge) ---------------------------------
//
// docs/EDITOR_PLAN.md §3: a pack's map is laid into a world slot's tables as
// the game enters a world, so the map engine reads it as it reads its own.
// The slot is the world its levels count as; the ROM image itself never
// changes (Soup::Bus::SetRomPatches), and the patches go with this module.

void Game::EnterPackMap() {
    if (!options_.maps || options_.maps->empty()) return;
    const int count = static_cast<int>(options_.maps->size());
    // A saved game's maps: this file's, if its Enhanced Save block says it
    // saved on a pack map (an erased or new file's block says not).
    // ($01: on a pack map; $02: in the cartridge's worlds in between -- Add
    // mode, or past the campaign's end.)
    namespace Ex = Games::SMAS::EnhancedSave;
    const uint32_t block = Ex::Block(R8(Smas::SRAM_SMAS_Global_CurrentSaveFile));
    const uint8_t valid = foreign_ ? 0x00 : R8(block + Ex::kSmb3PackMapValid);
    const bool saved = valid == 0x01 || valid == 0x02;
    if (packClears_.size() != static_cast<size_t>(count)) {
        packClears_.clear();
        for (const Smb3MapOverlay& m : *options_.maps) packClears_.emplace_back(PackClearsSize(m), 0);
        packSprites_.assign(static_cast<size_t>(count), {});
        if (saved && options_.mapProgress) {
            for (size_t i = 0; i < packClears_.size() && i < options_.mapProgress->clears.size(); ++i) {
                if (options_.mapProgress->clears[i].size() == packClears_[i].size()) packClears_[i] = options_.mapProgress->clears[i];
            }
            for (size_t i = 0; i < packSprites_.size() && i < options_.mapProgress->sprites.size(); ++i) {
                if (options_.mapProgress->sprites[i].size() == 0x38) packSprites_[i] = options_.mapProgress->sprites[i];
            }
        }
    }
    // Which map: a link's or the throne room's, else the one being played,
    // else -- the game's first way in -- a saved game's, else the campaign's
    // start. -1: the cartridge's world in $0727.
    int next = packMap_;
    if (pendingPackMap_ != kNoPackMap) {
        next = pendingPackMap_;
    } else if (!packEntered_) {
        next = valid == 0x01 ? R16(block + Ex::kSmb3PackMap) : valid == 0x02 ? kLeavePack : options_.mapStart;
    }
    packEntered_ = true;
    pendingPackMap_ = kNoPackMap;
    next = std::min(next, count - 1);
    uint8_t world = R8(Ram::Global_CurrentWorld);
    if (next >= 0 && options_.mapsAdd && (*options_.maps)[static_cast<size_t>(next)].node) {
        // Add mode: the cartridge's own world is the cartridge's game.
        world = (*options_.maps)[static_cast<size_t>(next)].world;
        next = -1;
    }
    next = std::max(next, -1);
    // The map left keeps its clears; so does the cartridge's world left for
    // one (Enhanced Save), which NewGame_CODE_2080B9 would keep but for this.
    if (packMap_ >= 0) {
        packClears_[static_cast<size_t>(packMap_)] = PackClearsOut();
        packSprites_[static_cast<size_t>(packMap_)] = PackSpritesOut();
    } else if (next >= 0 && options_.enhancedSave && !foreign_ && clearsWorld_ >= 0) {
        WorldClearsLoad();
        WorldClearsKeep();
        clearsWorld_ = -1;
    }
    packMap_ = next;
    const Smb3MapOverlay* map = packMap_ >= 0 ? &(*options_.maps)[static_cast<size_t>(packMap_)] : nullptr;
    W8(Ram::Global_CurrentWorld, map ? map->world : world);
    if (map && !map->node) {
        bus_.SetRomPatches(map->rom);
        romPatched_ = true;
    } else if (romPatched_) {
        bus_.ClearRomPatches(); // the cartridge's own world
        romPatched_ = false;
    }
}

const Smb3MapOverlay* Game::PackMapLaid() const {
    if (packMap_ < 0) return nullptr;
    const Smb3MapOverlay& map = (*options_.maps)[static_cast<size_t>(packMap_)];
    return map.node ? nullptr : &map;
}

void Game::PackMapWhistle() {
    // Not in the cartridge: CODE_208251 reloads the map as world 9 without
    // passing CODE_2080B9 (EnterPackMap), so the swap is made here. The map
    // left keeps its clears -- or the cartridge's world its own, as
    // EnterPackMap keeps them -- and the hub gets its own back.
    if (!options_.maps || options_.maps->empty()) return;
    int hub = -1;
    for (size_t i = 0; i < options_.maps->size() && hub < 0; ++i) {
        if ((*options_.maps)[i].world == 0x08 && !(*options_.maps)[i].node) hub = static_cast<int>(i);
    }
    if (hub == packMap_) return;
    if (packMap_ >= 0) {
        packClears_[static_cast<size_t>(packMap_)] = PackClearsOut();
        // (Its sprites as they were before the wind cleared every one.)
        packSprites_[static_cast<size_t>(packMap_)] = whistleSprites_.size() == 0x38 ? whistleSprites_ : PackSpritesOut();
    } else if (hub >= 0 && options_.enhancedSave && !foreign_ && clearsWorld_ >= 0) {
        WorldClearsLoad();
        WorldClearsKeep();
        clearsWorld_ = -1;
    }
    packMap_ = hub;
    if (hub >= 0) {
        bus_.SetRomPatches((*options_.maps)[static_cast<size_t>(hub)].rom);
        romPatched_ = true;
        PackClearsIn(packClears_[static_cast<size_t>(hub)]);
        PackSpritesIn(); // (a hub's sprites as it was left; the wind cleared the rest)
    } else if (romPatched_) {
        bus_.ClearRomPatches();
        romPatched_ = false;
    }
}

void Game::PackAreaMusic(uint8_t song) {
    if (!options_.areaMusic) return;
    const uint32_t address = R8(0x1EBB) | (R8(0x1EBC) << 8) | (R8(0x1EBD) << 16); // the area entered
    const std::optional<Soup::Audio::ISongProvider::SongReplacement> r = options_.areaMusic(address);
    std::map<uint8_t, Soup::Audio::ISongProvider::SongReplacement> replacements;
    if (r) replacements[song] = *r;
    apu_.SongProvider().SetReplacements(std::move(replacements));
}

void Game::PackMapMusic() {
    if (!options_.areaMusic && !options_.maps) return;
    std::map<uint8_t, Soup::Audio::ISongProvider::SongReplacement> replacements;
    if (const Smb3MapOverlay* map = options_.maps ? PackMapLaid() : nullptr; map && map->music) {
        for (uint8_t song : map->musicSongs) replacements[song] = *map->music;
    }
    apu_.SongProvider().SetReplacements(std::move(replacements));
}

int Game::NextPackMap() const {
    return packMap_ + 1 < static_cast<int>(options_.maps->size()) ? packMap_ + 1 : kLeavePack;
}

std::optional<Smb3MapProgress> Game::PackMapProgress() const {
    // On a pack map, or in the cartridge's worlds in between (map -1).
    if (!packEntered_ || packClears_.empty()) return std::nullopt;
    Smb3MapProgress progress;
    progress.map = packMap_;
    progress.clears = packClears_;
    progress.sprites = packSprites_;
    // The map being played: its clears and sprites as they are now.
    if (packMap_ >= 0) {
        progress.clears[static_cast<size_t>(packMap_)] = PackClearsOut();
        progress.sprites[static_cast<size_t>(packMap_)] = PackSpritesOut();
    }
    return progress;
}

std::vector<uint8_t> Game::PackSpritesOut() const {
    std::vector<uint8_t> out;
    for (uint32_t x = 0; x < 0x38; ++x) out.push_back(R8(Ram::Overworld_OWSpr_InitialYPosLo + x));
    return out;
}

void Game::PackSpritesIn() {
    if (packMap_ < 0 || packSprites_[static_cast<size_t>(packMap_)].size() != 0x38) return;
    const std::vector<uint8_t>& kept = packSprites_[static_cast<size_t>(packMap_)];
    for (uint32_t x = 0; x < 0x38; ++x) W8(Ram::Overworld_OWSpr_InitialYPosLo + x, kept[x]);
}

bool Game::WideClears() const {
    return packMap_ >= 0 && (*options_.maps)[static_cast<size_t>(packMap_)].Wide();
}

std::vector<uint8_t> Game::PackClearsOut() const {
    std::vector<uint8_t> out;
    if (WideClears()) {
        for (uint32_t x = 0; x < 0x200; ++x) out.push_back(R8(Smb3MapOverlay::kWideClears + x));
    } else {
        for (uint32_t x = 0; x < 0x80; ++x) out.push_back(R8(Ram::Overworld_LevelsClearedBits + x));
    }
    return out;
}

void Game::PackClearsIn(const std::vector<uint8_t>& clears) {
    const uint32_t base = WideClears() ? Smb3MapOverlay::kWideClears : Ram::Overworld_LevelsClearedBits;
    for (uint32_t x = 0; x < clears.size(); ++x) W8(base + x, clears[x]);
}

uint16_t Game::PackMapPanelKey() const {
    // The panel under the player, keyed as Smb3MapOverlay's: row << 8 |
    // screen << 4 | column.
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    return static_cast<uint16_t>(((R8(Ram::Overworld_Mario_YPosLo + player) >> 4) << 8) |
                                 (R8(Ram::Overworld_Mario_XPosHi + player) << 4) |
                                 (R8(Ram::Overworld_Mario_XPosLo + player) >> 4));
}

std::optional<Smb3MapOverlay::Link> Game::PackMapLink() const {
    // A plain panel (no map sprite entered) on a pack map.
    if (packMap_ < 0 || R8(Ram::Overworld_OWSprIDBeingEntered) != 0) return std::nullopt;
    const uint16_t key = PackMapPanelKey();
    for (const Smb3MapOverlay::Link& link : (*options_.maps)[static_cast<size_t>(packMap_)].links) {
        if (link.panel == key) return link;
    }
    return std::nullopt;
}

std::optional<Smb3MapOverlay::PipeExit> Game::PackMapPipe() const {
    if (packMap_ < 0 || R8(Ram::Overworld_OWSprIDBeingEntered) != 0) return std::nullopt;
    const uint16_t key = PackMapPanelKey();
    for (const auto& [panel, exit] : (*options_.maps)[static_cast<size_t>(packMap_)].pipes) {
        if (panel == key) return exit;
    }
    return std::nullopt;
}

std::optional<ForeignRequest> Game::PackMapForeign() const {
    if (packMap_ < 0 || foreign_ || R8(Ram::Overworld_OWSprIDBeingEntered) != 0) return std::nullopt;
    const uint16_t key = PackMapPanelKey();
    for (const auto& [panel, request] : (*options_.maps)[static_cast<size_t>(packMap_)].foreign) {
        if (panel != key) continue;
        ForeignRequest r = request;
        r.start.lives = R8(Ram::Level_Player_MariosLives + R8(Ram::Level_Player_CurrentCharacter));
        return r;
    }
    return std::nullopt;
}

bool Game::MapStyle(uint32_t feature, bool cartridge) const {
    const Smb3MapOverlay* map = PackMapLaid();
    return map ? (map->features & feature) != 0 : cartridge;
}

void Game::KeepPackMapCharsStill(uint16_t vram, uint16_t bytes) {
    // The map tile animation writes characters 0-127 at VRAM words
    // $2000-$27FF (CODE_29BD7F); a pack map may have tiles there the
    // cartridge only shows still (World 8's last screen, the sky's clouds
    // under the normal look), whose frame 0 is copied back over the upload.
    constexpr uint16_t kFirstChar = 0x2000, kCharWords = 16, kChars = 128;
    const Smb3MapOverlay* map = PackMapLaid();
    if (!map || R8(Ram::Level_GraphicsAndPaletteSettingFromHeader) != 0) return;
    if (vram < kFirstChar || vram >= kFirstChar + kChars * kCharWords) return;
    const uint32_t x = (map->features & kFeatureSkyLook) != 0 ? 4u : 0u; // frame 0 of the map's look
    const uint32_t still = (static_cast<uint32_t>(R8(kDATA_21E90D + x)) << 16) | (static_cast<uint32_t>(R8(kDATA_21E915 + x)) << 8) |
                           R8(kDATA_21E91D + x);
    const int first = (vram - kFirstChar) / kCharWords;
    const int last = std::min<int>(kChars, first + bytes / (kCharWords * 2));
    for (int c = first; c < last; ++c) {
        if (((map->stillChars[static_cast<size_t>(c) >> 3] >> (c & 7)) & 1) == 0) continue;
        uint8_t tile[kCharWords * 2];
        for (uint32_t i = 0; i < sizeof tile; ++i) tile[i] = R8(still + static_cast<uint32_t>(c) * sizeof tile + i);
        ppu_.WriteVramBytes((kFirstChar + static_cast<uint32_t>(c) * kCharWords) * 2u, tile, sizeof tile);
    }
}

bool Game::MapDark(uint8_t screen, bool cartridge) const {
    const Smb3MapOverlay* map = PackMapLaid();
    return map ? screen < 8 && ((map->darkScreens >> screen) & 1) != 0 : cartridge;
}

uint8_t Game::ShownWorld() const {
    if (packMap_ >= 0) {
        const int8_t digit = (*options_.maps)[static_cast<size_t>(packMap_)].shownDigit;
        if (digit >= 0) return static_cast<uint8_t>(digit - 1); // (shown as the number + 1)
    }
    return RandoShownWorld();
}

void Game::PlacePackMapStart() {
    // Where CODE_29A700 puts both players at X $20: the square a link
    // arrives at (on any map, the cartridge's worlds too), else the map's own
    // start, with the camera on its screen.
    Smb3MapOverlay::PipeExit at;
    if (const std::optional<Smb3MapOverlay::PipeExit> arrival = std::exchange(arrival_, std::nullopt)) {
        at = *arrival;
    } else {
        const Smb3MapOverlay* map = options_.maps ? PackMapLaid() : nullptr;
        if (!map || !map->hasStart) return;
        at = {map->startScreen, map->startColumn, map->startRow, static_cast<uint16_t>(map->startScreen * 256)};
        // The camera where the map engine's edge scroll (CODE_238D15) would
        // leave it, so the map does not open with a scroll: half a screen back
        // for a start in its screen's first $21 pixels, half a screen on for
        // one at $D0 or more, as far as the map goes (and not on a map with no
        // edge scroll).
        const uint8_t xLo = static_cast<uint8_t>(map->startColumn << 4);
        if (!(map->features & kFeatureNoEdgeScroll)) {
            if (xLo < 0x21 && at.camera > 0) at.camera = static_cast<uint16_t>(at.camera - 0x80);
            else if (xLo >= 0xD0 && at.camera + 0x80 <= (map->screens - 1) * 256) at.camera = static_cast<uint16_t>(at.camera + 0x80);
        }
    }
    const uint8_t xLo = static_cast<uint8_t>(at.column << 4), xHi = at.screen;
    const int camera = at.camera;
    // The players CODE_29A700 placed: player 2 only in a two-player game.
    for (uint32_t x = 0; x < R8(Ram::Global_TwoPlayerGameFlag); ++x) {
        W8(0x7E3977 + x, xHi);
        W8(0x7E3979 + x, xLo);
        W8(0x0722 + x, static_cast<uint8_t>(camera));
        W8(0x0724 + x, static_cast<uint8_t>(camera >> 8));
    }
    W8(0x0045, xHi);
    W8(0x0046, xHi);
    W8(0x7E397F, xHi);
    W8(0x7E3980, xHi);
    W8(0x0047, xLo);
    W8(0x0048, xLo);
    W8(0x7E3981, xLo);
    W8(0x7E3982, xLo);
    // And its row, where CODE_29A700 writes the start table's: that table
    // has no entry for the warp zone's slot (the overlay patches the others').
    const uint8_t y = static_cast<uint8_t>(at.row << 4);
    for (uint32_t x = 0; x < R8(Ram::Global_TwoPlayerGameFlag); ++x) W8(0x7E3975 + x, y);
    W8(Ram::Level_Player_XPosHi, y); // ($43/$44: the map's copies of the players' rows)
    W8(Ram::Level_NorSpr_XPosHi, y);
    W8(0x7E397D, y);
    W8(0x7E397E, y);
}

// --- CODE_2080B9 ($2080B9; line 106) ---------------------------------------------

void Game::NewGame_CODE_2080B9() {
    // Not in the cartridge (Options::enhancedSave): every way into a world
    // comes here -- the game's start, the throne room's next world, the warp
    // zone -- and the wipe below forgets the world being left. It is kept
    // first, and the world being entered gets its own clears back after.
    const bool everyWorld = options_.enhancedSave && !foreign_ && packMap_ < 0;
    if (everyWorld) {
        WorldClearsLoad();
        WorldClearsKeep();
    }
    InitOverworld_CODE_29A700();
    W8(Ram::Overworld_CurrentProcess, 0x00);
    W8(Ram::NorSprXXX_GiantQuestionMarkBlock_BlockHitFlags, 0x00);
    W8(0x1F2F, 0x00);
    W8(0x7E396E, 0x00);
    W8(Ram::Overworld_UsedReserveAnchorFlag, 0x00);
    W8(0x95, 0xF8);
    W8(0x7E3955, static_cast<uint8_t>(R8(0x7E3955) + 1));
    for (int x = 0x7F; x >= 0; --x) {
        W8(Ram::Overworld_LevelsClearedBits + static_cast<uint32_t>(x), 0x00);
    }
    if (packMap_ >= 0) {
        // Not in the cartridge: a pack map's own clears (EnterPackMap kept them).
        PackClearsIn(packClears_[static_cast<size_t>(packMap_)]);
    }
    if (everyWorld) {
        const uint8_t world = R8(Ram::Global_CurrentWorld);
        clearsWorld_ = world < 8 ? static_cast<int8_t>(world) : -1; // not the warp zone
        if (clearsWorld_ >= 0) {
            for (uint32_t x = 0; x < 0x80; ++x) W8(Ram::Overworld_LevelsClearedBits + x, worldClears_[world][x]);
        }
    }
    // Falls into CODE_2080E5 (MainFlow's Map_2080E5).
}

// --- every world's clears (Enhanced Save) -------------------------------------------
//
// Not in the cartridge: SMB3 remembers one world's clears, $1D00-$1D7F (both
// players' halves), and wipes them on entering the next -- so a world played
// again (picked on game select, or reached again after one) starts fresh.
// With Enhanced Save each world keeps its own. The game over's reset of the
// current world and the ending's are kept: they change $1D00 before the save
// that follows, which records it.

const std::vector<EnhancedSaveMap::Cell>& Game::ClearableCells(uint8_t world) {
    std::vector<EnhancedSaveMap::Cell>& cells = clearableCells_[world];
    if (cells.empty()) {
        EnhancedSaveMap::ClearableCells([this](uint32_t a) { return R8(a); }, world, cells);
    }
    return cells;
}

void Game::WorldClearsLoad() {
    if (worldClearsLoaded_) return;
    worldClearsLoaded_ = true;
    for (auto& world : worldClears_) world.fill(0x00);
    namespace Ex = Games::SMAS::EnhancedSave;
    const uint32_t block = Ex::Block(R8(Smas::SRAM_SMAS_Global_CurrentSaveFile));
    if (R8(block + Ex::kSmb3WorldsValid) != 0x01) return;
    for (uint32_t player = 0; player < 2; ++player) {
        const uint32_t base = block + Ex::kSmb3WorldClears + player * Ex::kSmb3WorldClearsPlayerSize;
        uint32_t k = 0;
        for (uint8_t world = 0; world < 8; ++world) {
            for (const EnhancedSaveMap::Cell& c : ClearableCells(world)) {
                if (k >= Ex::kSmb3WorldClearsPlayerSize * 8) break;
                if ((R8(base + k / 8) & (0x80 >> (k % 8))) != 0) {
                    worldClears_[world][player * 0x40 + c.byte] |= c.bit;
                }
                ++k;
            }
        }
    }
}

void Game::WorldClearsKeep() {
    if (clearsWorld_ < 0) return;
    std::array<uint8_t, 0x80>& kept = worldClears_[static_cast<size_t>(clearsWorld_)];
    kept.fill(0x00);
    for (const EnhancedSaveMap::Cell& c : ClearableCells(static_cast<uint8_t>(clearsWorld_))) {
        for (uint32_t half = 0; half < 0x80; half += 0x40) {
            kept[half + c.byte] |= R8(Ram::Overworld_LevelsClearedBits + half + c.byte) & c.bit;
        }
    }
}

void Game::WorldClearsWrite() {
    namespace Ex = Games::SMAS::EnhancedSave;
    const uint32_t block = Ex::Block(R8(Smas::SRAM_SMAS_Global_CurrentSaveFile));
    for (uint32_t player = 0; player < 2; ++player) {
        const uint32_t base = block + Ex::kSmb3WorldClears + player * Ex::kSmb3WorldClearsPlayerSize;
        for (uint32_t i = 0; i < Ex::kSmb3WorldClearsPlayerSize; ++i) W8(base + i, 0x00);
        uint32_t k = 0;
        for (uint8_t world = 0; world < 8; ++world) {
            for (const EnhancedSaveMap::Cell& c : ClearableCells(world)) {
                if (k >= Ex::kSmb3WorldClearsPlayerSize * 8) break;
                if ((worldClears_[world][player * 0x40 + c.byte] & c.bit) != 0) {
                    W8(base + k / 8, static_cast<uint8_t>(R8(base + k / 8) | (0x80 >> (k % 8))));
                }
                ++k;
            }
        }
    }
    W8(block + Ex::kSmb3WorldsValid, 0x01);
}

void Game::InitOverworld_CODE_29A700() {
    // CODE_29A700 ($29A700; line 80444), with CODE_29A7C3 first: the
    // fleeing airship's start, then the world's map sprites and the
    // players' starting positions.
    uint8_t world = R8(Ram::Global_CurrentWorld);
    W8(Ram::Overworld_FleeingAirshipPosPtrIndex,
       static_cast<uint8_t>(R8(kDATA_21E57D + (R8(Ram::Global_RandomByte02) & 0x0F)) + R8(kDATA_21E575 + world)));
    W8(0x1EEC, R8(kDATA_21E3A5 + world));
    const uint8_t x2 = static_cast<uint8_t>(world << 1);
    W16(0x0A, R16(kOWSprInitialYPosLoPtrs + x2));
    W16(0x0C, R16(kOWSprInitialXPosHiPtrs + x2));
    W16(0x0E, R16(kOWSprInitialXPosLoPtrs + x2));
    W16(0x08, R16(kOWSprIDPtrs + x2));
    W16(0x06, R16(kOWHammerBroPrizePtrs + x2));
    // `LDA ($xx),y` with DB = $21.
    auto indirect = [this](uint32_t dp, uint8_t y) { return R8((0x210000u | R16(dp)) + y); };
    for (int y = 8; y >= 0; --y) {
        const uint8_t yy = static_cast<uint8_t>(y);
        W8(Ram::Overworld_OWSpr_InitialYPosLo + yy, indirect(0x0A, yy));
        W8(Ram::Overworld_OWSpr_InitialXPosHi + yy, indirect(0x0C, yy));
        W8(Ram::Overworld_OWSpr_InitialXPosLo + yy, indirect(0x0E, yy));
        W8(Ram::Overworld_OWSpr_SpriteID + yy, indirect(0x08, yy));
        W8(Ram::Overworld_OWSpr_HammerBroPrizeTable + yy, indirect(0x06, yy));
    }
    world = R8(Ram::Global_CurrentWorld);
    uint8_t x = static_cast<uint8_t>(R8(Ram::Global_TwoPlayerGameFlag) - 1);
    do {
        uint8_t a = R8(kStartingOverworldPlayerYPos + world);
        W8(0x7E3975 + x, a);
        W8(Ram::Level_Player_XPosHi, a);
        W8(Ram::Level_NorSpr_XPosHi, a);
        W8(0x7E397D, a);
        W8(0x7E397E, a);
        a = 0x20; // the initial X position on the map
        W8(0x7E3979 + x, a);
        W8(0x0047, a);
        W8(0x0048, a);
        W8(0x7E3981, a);
        W8(0x7E3982, a);
        W8(0x7E3992 + x, 0x01);
        for (uint32_t address : {0x7E397Bu + x, 0x7E3977u + x, 0x0045u, 0x0046u, 0x7E397Fu, 0x7E3980u,
                                 0x7E3983u + x, 0x7E3985u + x, 0x7E3987u + x, 0x7E3989u + x, 0x0722u + x,
                                 0x0724u + x}) {
            W8(address, 0x00);
        }
        --x;
    } while (!(x & 0x80));
    W8(Ram::BattleMode_CurrentStage, x); // $FF
    W8(0x7E3994, 0x00);
    W8(0x7E3970, 0x00);
    W8(0x7E3971, 0x00);
    PlacePackMapStart(); // not in the cartridge: a pack map's own start
    PackSpritesIn();     // and its sprites as it was left
}

// --- CODE_2080E5 ($2080E5; line 124) ---------------------------------------------

bool Game::MapLoad_CODE_2080E5() {
    // Not in the cartridge: no area's reskin on the map (E6).
    reskin_ = nullptr;
    Games::ApplyAreaReskin(bus_, ppu_, reskin_, reskinBanks_);
    PackMapMusic(); // not in the cartridge: a pack map's music, or a level's ended
    pipeExit_.reset(); // not in the cartridge: a pack pipe's trip is over (its controller placed the player)
    linkAfterLevel_.reset(); // or a link's through a pipe level, lost to a game over
    WriteNmiTimen(0x00);
    if (R8(Ram::Global_LoadOverworldMusicBank) != 0) {
        UploadMusicBankOverworld();
    }
    W8(Ram::Global_LoadOverworldMusicBank, 0x00);
    ResetSpriteOAM();
    ResetLayerPositions_CODE_20F9EC();
    W8(Ram::Global_ScratchRAM00, 0xFF);
    W8(Ram::Global_ScratchRAM01, 0x00);
    ClearStripesAndVram_CODE_20FA0B();
    W8(0x070B, 0x0B);
    W8(0x070C, 0x35);
    W8(Ram::Global_TilesetFromHeader, 0x00);
    for (uint32_t address : {0x072Cu, 0x053Cu, Ram::Global_CurrentRasterEffect, 0x0351u, 0x02CCu, 0x02CDu, 0x02CEu,
                             0x02CFu, Ram::Global_AnimatedFGTileAnimationFrameIndex, 0x02D9u, 0x02E0u, 0x02E1u}) {
        W8(address, 0x00);
    }
    W8(0x7E3955, 0x00);
    W8(0x7FC522, 0x00);
    W8(0x7FC523, 0x00);
    W8(Ram::Level_ShakeLayer1YOffset, 0x00);
    W8(0x07BF, 0xFF);
    W8(0x070E, 0x04);
    W8(0x069A, 0x04);
    W8(Ram::Level_WaitBeforeDecrementingTimer, 0x28);
    W8(0x0699, 0x03);
    W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
    // The current player's score, from their SMB3_IndividualPlayerData.
    uint8_t y = kScoreOffset;
    if (R8(Ram::Level_Player_CurrentCharacter) != 0) {
        y = static_cast<uint8_t>(y + kPlayerDataStride);
    }
    for (uint8_t x = 0; x != 3; ++x, ++y) {
        W8(Ram::Level_Player_CurrentScoreHi + x, R8(IndividualPlayerData::ReserveSlots(0) + y));
    }
    // Each player's map position, from where CODE_29A700 (or the last
    // level) left it.
    uint8_t x = static_cast<uint8_t>(R8(Ram::Global_TwoPlayerGameFlag) - 1);
    do {
        W8(Ram::Overworld_Mario_YPosLo + x, R8(0x7E3975 + x));
        W8(Ram::Overworld_Mario_XPosHi + x, R8(0x7E3977 + x));
        W8(Ram::Overworld_Mario_XPosLo + x, R8(0x7E3979 + x));
        W8(Ram::Overworld_Mario_UnusedRAM2 + x, R8(0x7E397B + x));
        W8(Ram::Overworld_Mario_UnusedRAM1 + x, 0x20);
        --x;
    } while (!(x & 0x80));
    W8(Ram::Global_TilesetFromHeader, 0x00);
    W8(0x0728, 0x00);
    W8(0x20, 0x00);
    W8(0x9A, 0x00);
    W8(Ram::Overworld_CurrentWarpWhistleState, 0x00);
    W8(0x0711, 0x00);
    if (R8(0x0103) == 0) {
        UnpackSaveBuffer_CODE_2081B5(); // ends at CODE_20824E's INC $0103
    }
    RandoRaiseWhiteHouse(); // not in the cartridge: an earned white Toad house (Randomizer.cpp)
    return MapLoad_CODE_208251();
}

void Game::UnpackSaveBuffer_CODE_2081B5() {
    // CODE_2081B5 ($2081B5; line 210): the save buffer the shell's GameMode08
    // copied to $7FFB00 -- the lives, both players' reserve items and cards
    // and, when the file starts on its furthest world, the map sprites and
    // the cleared levels. Once per game ($0103).
    W16(Ram::Level_Player_MariosLives, R16(0x7FFB02));
    // `LDX.b` with 8-bit X, so BPL ends the first loop at $FE.
    for (int x = IndividualPlayerData::CardSlots(0) - IndividualPlayerData::ReserveSlots(0) - 2; x >= 0; x -= 2) {
        W16(IndividualPlayerData::ReserveSlots(0) + static_cast<uint32_t>(x), R16(0x7FFBBC + static_cast<uint32_t>(x)));
    }
    constexpr uint32_t kSecondStart =
        IndividualPlayerData::CardSlots(1) - IndividualPlayerData::ReserveSlots(0) - 2; // $3D
    constexpr uint32_t kSecondEnd =
        IndividualPlayerData::ReserveSlots(1) - IndividualPlayerData::ReserveSlots(0) - 2; // $21
    for (uint32_t x = kSecondStart; x != kSecondEnd; x -= 2) {
        W16(IndividualPlayerData::ReserveSlots(0) + x, R16(0x7FFBBC + x));
    }
    if (R8(Ram::Global_InitialWorld) == R8(Ram::Global_FurthestReachedWorld)) {
        // CODE_2081E9.
        W8(0x7E3971, R8(0x7FFC02));
        for (int x = 0x36; x >= 0; x -= 2) {
            W16(Ram::Overworld_OWSpr_InitialYPosLo + static_cast<uint32_t>(x), R16(0x7FFB04 + static_cast<uint32_t>(x)));
        }
        for (int x = 0x7E; x >= 0; x -= 2) {
            W16(Ram::Overworld_LevelsClearedBits + static_cast<uint32_t>(x), R16(0x7FFB3C + static_cast<uint32_t>(x)));
        }
        if (options_.enhancedSave) {
            // Not in the cartridge (Options::enhancedSave): every saved clear
            // stays, in each player's own half, except the toad houses and
            // spade panels, which come back as they always have.
            namespace Map = EnhancedSaveMap;
            auto read8 = [this](uint32_t address) { return R8(address); };
            const uint8_t world = R8(Ram::Global_CurrentWorld);
            for (uint32_t x = 0; x < 0x80; ++x) {
                uint8_t bits = R8(Ram::Overworld_LevelsClearedBits + x);
                for (uint8_t row = 0; row < 8; ++row) {
                    const uint8_t bit = static_cast<uint8_t>(0x80 >> row);
                    if ((bits & bit) != 0 &&
                        Map::IsBonusPanel(Map::OriginalTile(read8, world, static_cast<uint8_t>((x & 0x3F) >> 4), row,
                                                            static_cast<uint8_t>(x & 0x0F)))) {
                        bits = static_cast<uint8_t>(bits & ~bit);
                    }
                }
                W8(Ram::Overworld_LevelsClearedBits + x, bits);
            }
        } else {
            // Only this world's bits survive, in both players' halves.
            uint16_t y = static_cast<uint16_t>((((R8(Ram::Global_CurrentWorld) + 1) << 6) - 2) & 0xFFFF);
            for (int x = 0x3E; x >= 0; x -= 2, y = static_cast<uint16_t>(y - 2)) {
                const uint32_t xx = static_cast<uint32_t>(x);
                const uint16_t bits = static_cast<uint16_t>(R16(Ram::Overworld_LevelsClearedBits + xx) & R16(kDATA_218000 + y));
                W16(Ram::Overworld_LevelsClearedBits + xx, bits);
                W16(Ram::Overworld_LevelsClearedBits + 0x40 + xx, bits);
            }
        }
        // "Some code that resets the position of the canoe sprite", which
        // the game assumes is in slot 4.
        if (MapStyle(kFeatureCanoe, R8(Ram::Global_CurrentWorld) == 0x02)) {
            W8(Ram::Overworld_OWSpr_InitialYPosLo + 4, 0x80);
            W8(Ram::Overworld_OWSpr_InitialXPosLo + 4, 0x50);
            W8(Ram::Overworld_OWSpr_InitialXPosHi + 4, 0x01);
        }
    }
    // Not in the cartridge (Options::enhancedSave): each player's power-up
    // as the file last saved it (SaveGame_CODE_00922D), which the title
    // screen has just zeroed. The map pose, the palette and the next level
    // all start from $0747/$0748. The cloud and P-wing poses (7, 8) never
    // get here: their $0747 value is the suit they give.
    if (options_.enhancedSave) {
        namespace Ex = Games::SMAS::EnhancedSave;
        const uint32_t block = Ex::Block(R8(Smas::SRAM_SMAS_Global_CurrentSaveFile));
        if (R8(block + Ex::kSmb3Valid) == 0x01) {
            for (uint32_t who = 0; who < 2; ++who) {
                const uint8_t powerUp = R8(block + Ex::kSmb3PowerUp + who);
                W8(0x0747 + who, powerUp <= 0x06 ? powerUp : 0x00);
            }
        }
    }
    if (packMap_ >= 0) {
        // Not in the cartridge: a pack map's clears are the pack's own save's
        // (Options::mapProgress), not the cartridge file's one world.
        PackClearsIn(packClears_[static_cast<size_t>(packMap_)]);
    }
    // CODE_20824E.
    W8(0x0103, static_cast<uint8_t>(R8(0x0103) + 1));
}

void Game::UploadMusicBankOverworld() {
    // SMB3_UploadMusicBank_Overworld ($008B63; listing line 101726), one of
    // the shell's routines in bank $00: the bank is DMAed to $7F0000, sent
    // through the SPC700's upload handshake from there
    // (SMB3_HandleSPCUploads, delegated to ISongProvider::UploadApuData as
    // Boot::HandleSPCUploads does), and $7F0000-$7FBFFF is then zeroed.
    WriteNmiTimen(0x00); // SEI / STZ $4200
    W8(Reg::HDMAEnable, 0x00);
    W8(Reg::APUPort1, 0xFF);
    W16(Ram::Global_ScratchRAM00, kOverworldMusicBankCopySize);
    W16(Ram::Global_ScratchRAM02, static_cast<uint16_t>(kOverworldMusicBank));
    W8(Ram::Global_ScratchRAM04, static_cast<uint8_t>(kOverworldMusicBank >> 16));
    // SMB3_DMADataBlockToRAM_Main: channel 0 through $2180.
    W16(Reg::WRAMAddressLo, 0x0000);
    W8(Reg::WRAMAddressBank, 0x7F);
    W16(Dma::Parameters(0), 0x8000);
    W16(Dma::SourceLo(0), R16(Ram::Global_ScratchRAM02));
    W8(Dma::SourceBank(0), R8(Ram::Global_ScratchRAM04));
    W16(Dma::SizeLo(0), R16(Ram::Global_ScratchRAM00));
    W8(Reg::DMAEnable, 0x01);
    W8(Ram::Global_ScratchRAM00, 0x00);
    W8(Ram::Global_ScratchRAM01, 0x00);
    W8(Ram::Global_ScratchRAM02, 0x7F);
    std::vector<uint8_t> stream(kOverworldMusicBankCopySize);
    for (uint32_t i = 0; i < stream.size(); ++i) {
        stream[i] = R8(0x7F0000 + i);
    }
    apu_.SongProvider().UploadApuData(stream.data(), stream.size());
    IdleThroughApuUpload();
    W8(Reg::APUPort0, 0x00);
    W8(Reg::APUPort1, 0x00);
    W8(Reg::APUPort2, 0x00);
    W8(Reg::APUPort3, 0x00);
    // SMB3_InitializeSelectedRAM_Main: a B-to-A DMA of $2134, the product
    // of M7A = 1 and M7B = $02 (0), over $C000 bytes. `STZ.b $02` runs with
    // a 16-bit accumulator.
    W16(Ram::Global_ScratchRAM00, 0xC000);
    W16(Ram::Global_ScratchRAM02, 0x0000);
    W16(Dma::SourceLo(0), 0x0000);
    W8(Dma::SourceBank(0), 0x7F);
    W16(Dma::Parameters(0), 0x3480);
    W16(Dma::SizeLo(0), R16(Ram::Global_ScratchRAM00));
    W8(Reg::Mode7MatrixParameterA, 0x01);
    W8(Reg::Mode7MatrixParameterA, 0x00);
    W8(Reg::Mode7MatrixParameterB, R8(Ram::Global_ScratchRAM02));
    W8(Reg::DMAEnable, 0x01);
}

// --- CODE_208251 ($208251; line 291): the map load, up to its frame loop ----------

bool Game::MapLoad_CODE_208251() {
    PackMapMusic(); // not in the cartridge: a pack map's music (the hub's, by the whistle)
    ResetSpriteOAM();
    ResetLayerPositions_CODE_20F9EC();
    W8(Ram::Global_ScratchRAM00, 0xFF);
    W8(Ram::Global_ScratchRAM01, 0x00);
    ClearStripesAndVram_CODE_20FA0B();
    uint8_t x = R8(Ram::Level_Player_CurrentCharacter);
    W8(Ram::Overworld_PlayerPowerUpPose, R8(0x0747 + x));
    // World 8's dark part (map screen 2).
    uint8_t darkness = 0;
    const uint8_t screen = R8(Ram::Overworld_Mario_XPosHi + x);
    if (MapDark(screen, R8(Ram::Global_CurrentWorld) == 0x07 && screen == 0x02)) {
        darkness = 1;
    }
    W8(Ram::Overworld_EnableDarknessFlag, darkness);
    W8(0x070F, 0x00);
    W8(0x0349, 0x10);
    LoadOverworldLayout_CODE_29BE21();
    SetMap16TileAttributeDataTable();
    if (R8(Ram::Global_OpenReserveBoxFlag) == 0) {
        x = R8(Ram::Level_Player_CurrentCharacter);
        W8(Ram::Overworld_Mario_MovementDirection + x, R8(0x7E3992 + x));
    }
    uint8_t y = R8(Ram::Level_Player_CurrentCharacter);
    W8(0xB7, R8(0x0722 + y));
    ColumnFromPosition_CODE_2097BA(R8(0x0724 + y));
    W8(0x25, 0x00);
    W8(0x23, R8(0x24));
    W8(Ram::Level_GraphicsAndPaletteSettingFromHeader, 0x00);
    W8(0x0612, 0x20);
    UploadStripeImageIndex_CODE_2095D5(0x02);
    StatusBarCards_CODE_20F58D();
    StatusBar_CODE_29EAA5();
    DrawPlayerLetterOnStatusBar();
    DrawWorldNumberOnStatusBar();
    UploadStripeImageIndex_CODE_2095D5(0x00);
    LoadColumns_CODE_209C85();
    World8Stripe_CODE_20957E();
    DrawMapBorders_CODE_2A8B4B();
    for (int i = 0x0D; i >= 0; --i) {
        W8(Ram::Overworld_OWSpr_YPosLo + static_cast<uint32_t>(i), 0x00);
    }
    if (MapStyle(kFeatureWarpZone, R8(Ram::Global_CurrentWorld) == 0x08)) {
        UploadStripeImageIndex_CODE_2095D5(0x2D);
    }
    y = R8(Ram::Level_Player_CurrentCharacter);
    W8(0x0210, R8(0x0722 + y));
    W8(0xB7, R8(0x0722 + y));
    W8(0x0211, R8(0x0724 + y));
    W8(0x12, R8(0x0724 + y));
    if (R8(Ram::Overworld_CurrentProcess) == 0 && R8(Ram::Global_OpenReserveBoxFlag) == 0) {
        // CODE_238000 is a lone RTL. Then the "WORLD n" box.
        UploadStripeImageIndex_CODE_2095D5(R8(Ram::Level_Player_CurrentCharacter) != 0 ? 0x0F : 0x0E);
        WorldIntroBox_CODE_238036();
        UploadStripeImageIndex_CODE_2095D5(0x00);
        x = R8(Ram::Global_CurrentWorld);
        y = R8(kInitialWorldMapMusic + x);
        if (MapStyle(kFeatureCloudMusic, x == 0x04) &&
            R8(Ram::Overworld_Mario_XPosHi + R8(Ram::Level_Player_CurrentCharacter)) != 0) {
            y = static_cast<uint8_t>(Def::OverworldMusic_CloudBonusRoom);
        } else if (R8(Ram::Overworld_ActiveMusicBoxFlag) != 0) {
            y = static_cast<uint8_t>(Def::OverworldMusic_MusicBox);
        }
        W8(Ram::Global_MusicCh1, y);
    }
    // CODE_208346.
    W8(Ram::Global_OpenReserveBoxFlag, 0x00);
    W8(0x0216, 0xEF);
    W8(0x021A, 0x00);
    W8(0x021B, 0x00);
    W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
    OverworldTileAnimations();
    W8(0x7E3955, 0x00);
    LoadPalettes_CODE_29C82B(); // JSL CODE_29C794
    BlockMove(kDATA_3C8B80, PaletteMirror::LowByte(0xD0), 0x20);
    WriteNmiTimen(0x00);

    // The map's graphics, D = $4300: the foreground tiles on channel 3
    // (world 5's sky has its own animated set and a separate static one),
    // then Layer 3's letters and the map sprites on channels 4 and 5.
    W16(Reg::VRAMAddressLo, 0x2000);
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Dma::Parameters(3), 0x1801);
    W16(Dma::Parameters(4), 0x1801);
    W16(Dma::Parameters(5), 0x1801);
    if (MapStyle(kFeatureSkyLook, R8(Ram::Global_CurrentWorld) == 0x04)) {
        W16(Dma::SourceLo(3), static_cast<uint16_t>(kAnimatedOverworldTiles5));
        W8(Dma::SourceBank(3), static_cast<uint8_t>(kAnimatedOverworldTiles5 >> 16));
        W16(Dma::SizeLo(3), 0x1000);
        W8(Reg::DMAEnable, 0x08);
        W16(Reg::VRAMAddressLo, 0x2800);
        W16(Dma::SourceLo(3), static_cast<uint16_t>(kStaticOverworldTiles));
        W8(Dma::SourceBank(3), static_cast<uint8_t>(kStaticOverworldTiles >> 16));
        W16(Dma::SizeLo(3), 0x3000);
        W8(Reg::DMAEnable, 0x08);
    } else {
        W16(Dma::SourceLo(3), static_cast<uint16_t>(kAnimatedOverworldTiles1));
        W8(Dma::SourceBank(3), static_cast<uint8_t>(kAnimatedOverworldTiles1 >> 16));
        W16(Dma::SizeLo(3), 0x4000);
        W8(Reg::DMAEnable, 0x08);
    }
    W16(Reg::VRAMAddressLo, 0x5800);
    W16(Dma::SourceLo(4), static_cast<uint16_t>(kLayer3Letters));
    W8(Dma::SourceBank(4), static_cast<uint8_t>(kSpriteOverworld >> 16));
    W8(Dma::SourceBank(5), static_cast<uint8_t>(kSpriteOverworld >> 16));
    W16(Dma::SizeLo(4), 0x1000);
    W16(Dma::SourceLo(5), static_cast<uint16_t>(kSpriteOverworld));
    W16(Dma::SizeLo(5), 0x4000);
    W8(Reg::DMAEnable, 0x30);
    // PLD.
    W8(Ram::Global_SpecialLayerBGModeAndTileSizeSettingMirror, 0x01);
    W8(0x020F, 0x11);
    W8(Ram::Global_BGModeAndTileSizeSettingMirror, 0x09);
    W8(Reg::BGModeAndTileSizeSetting, 0x09);
    W8(Ram::Global_MainScreenLayersMirror, 0x17);
    W8(Ram::Global_OAMSizeAndDataAreaDesignationMirror, 0x03);
    WriteNmiTimen(0x80);
    // Only world 8's darkness, away from the start of the map (process
    // nonzero), falls into CODE_20843B; everything else branches past it to
    // CODE_208452, so the first pass skips the brightness write.
    if (R8(Ram::Overworld_EnableDarknessFlag) != 0) {
        W8(0x0291, 0x03);
        if (R8(Ram::Overworld_CurrentProcess) != 0) {
            // The darkness window's setup (CODE_2AF9A9 sets its own X and Y)
            // and its first position, then into CODE_20843B.
            RunLevelSetup(0x2AF9A9, R8(Ram::Overworld_CurrentProcess), 0x30, 0x00);
            RunLevelEngine(0x2AFCAA, 0x00, 0x00, 0x00);  // SMB3_UpdateDarknessCircleWindowPos_Main
            return true;
        }
    }
    return false;
}

Game::Next Game::MapLoop_CODE_20843B(bool fromHead) {
    // CODE_20843B ($20843B; line 496): the map's frame loop.
    for (bool head = fromHead;; head = true) {
        if (head) {
            // CODE_20843B.
            W8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
            if (R8(Ram::Overworld_EnableDarknessFlag) != 0 && R8(Ram::Overworld_CurrentProcess) != 0 &&
                R8(Ram::Level_PauseMenuStatus) == 0) {
                RunLevelEngine(0x2AFCAA, 0x00, 0x00, 0x00);  // SMB3_UpdateDarknessCircleWindowPos_Main
            }
        }
        // CODE_208452.
        onMap_ = true; // not in the cartridge: a clean point for Archipelago's items
        levelIntro_ = true; // and the levels' intro (AP2 2c: the character picker)
        RestockBoxItems(); // and its reusable box items back, the box closed
        SyncCountedBox();  // or the counted box's view of the file's inventory
        DrawCountedBoxNumbers();
        WaitForVBlank_CODE_20801F();
        ResetSpriteOAM();
        OverworldTileAnimations();
        if (R8(Ram::Global_ReserveBoxState) != 0 || R8(Ram::Global_OpenReserveBoxFlag) != 0) {
            // Not in the cartridge: Archipelago's box offer answered
            // (BoxOffer.h) -- used up for the tier held, through the box's
            // own use routine, or kept.
            if (const uint8_t answer = std::exchange(boxOfferAnswer_, 0); answer != 0 && boxOffer_.pending) {
                boxOffer_.pending = false;
                if (answer == 1) {
                    W8(IndividualPlayerData::ReserveSlots(0) + boxOffer_.slot, boxOffer_.tier); // 1 mushroom, 2 flower, 3 leaf
                    RunLevelEngine(0x29DC65, 0x00, 0x00, boxOffer_.slot); // ProcessUsedReservePowerup_Main
                }
            }
            // CODE_208467: the item inventory, then back to CODE_20843B.
            RunLevelEngine(0x29D8E0, 0x00, 0x00, 0x00);
            RunLevelEngine(0x2382A3, 0x00, 0x00, 0x00);  // SMB3_DrawWorld5CloudSprite_Main
            RunLevelEngine(0x238C1B, 0x00, 0x00, 0x00);
            continue;
        }
        // The map engine, with the X and Y SMB3_OverworldTileAnimations left
        // (its SMB3_ExecutePtr_Long keeps Y in $05; M9's duel e2e found the
        // scratch byte) and A = 0 from the reserve-box check.
        if (packMap_ >= 0 && R8(Ram::Overworld_CurrentWarpWhistleState) != 0 && R8(Ram::Global_CurrentWorld) != 0x08) {
            whistleSprites_ = PackSpritesOut(); // not in the cartridge: before the wind clears them (PackMapWhistle)
        }
        RunLevelEngine(0x2380AB, 0x00, tileAnimExitX_, tileAnimExitY_);
        const uint8_t process = R8(Ram::Overworld_CurrentProcess);
        if (process >= 0x02) {
            StatusBar_CODE_29EAA5();
        }
        if (process == 0x0D && R8(Ram::Overworld_CurrentWarpWhistleState) == 0x03) {
            onMap_ = false;
            return Next::Map_2084A1;
        }
        if (process == 0x04) {
            onMap_ = false;
            return Next::Map_2084A1;
        }
        if (process < 0x0F) {
            continue;
        }
        onMap_ = false;
        // Process $0F and up: a level, unless this player's $073F is set.
        if (R8(0x073F + R8(Ram::Level_Player_CurrentCharacter)) == 0) {
            return Next::Level_208516;
        }
        return Next::Map_2084A1;
    }
}

// --- the map load's leaves ---------------------------------------------------------

void Game::UploadStripeImageIndex_CODE_2095D5(uint8_t index) {
    // CODE_2095D5 ($209610): stripe image `index` from DATA_228B5C, sent
    // now (the screen is off). Index 0 is the WRAM stripe table, which is
    // then emptied.
    W8(Ram::Global_StripeImageDataLo, index);
    const uint8_t y = static_cast<uint8_t>((index << 1) + index);
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_228B5C + y));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_228B5C + y + 1));
    W8(Ram::Global_StripeImageDataBank, R8(kDATA_228B5C + y + 2));
    UploadStripeImage();
    if (index == 0) {
        W8(Ram::Global_StripeImageUploadIndexLo, 0x00);
        W8(Ram::Global_StripeImageUploadIndexHi, 0x00);
        W8(StripeImageUploadTable::LowByte(0), 0xFF);
        W8(StripeImageUploadTable::HighByte(0), 0xFF);
    }
}

void Game::World8Stripe_CODE_20957E() {
    // CODE_20957E ($2095B9): world 8's map screen 1 gets stripe image $31.
    if (MapStyle(kFeatureDarkLandLook, R8(Ram::Global_CurrentWorld) == 0x07) &&
        R8(Ram::Overworld_Mario_XPosHi + R8(Ram::Level_Player_CurrentCharacter)) == 0x01) {
        UploadStripeImageIndex_CODE_2095D5(0x31);
    }
}

void Game::SetMap16TileAttributeDataTable() {
    // SMB3_SetMap16TileAttributeDataTable_Main ($209683): the tileset's
    // eight floor-attribute bytes, through DATA_209607's long pointers.
    const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
    W8(Ram::Global_ScratchRAM00, tileset);
    const uint8_t x = static_cast<uint8_t>((tileset << 1) + tileset);
    W8(Ram::Global_ScratchRAM00, R8(kDATA_209607 + x));
    W8(Ram::Global_ScratchRAM01, R8(kDATA_209607 + x + 1));
    W8(Ram::Global_ScratchRAM02, R8(kDATA_209607 + x + 2));
    const uint32_t source = R24(Ram::Global_ScratchRAM00);
    for (int y = 7; y >= 0; --y) {
        W8(Ram::Global_Map16FloorTileAttributeTable + static_cast<uint32_t>(y), R8(source + static_cast<uint32_t>(y)));
    }
}

void Game::ColumnFromPosition_CODE_2097BA(uint8_t a) {
    // CODE_2097BA ($2097F5): the screen column the loaders start at, from
    // the X position's high byte (A) and $B7.
    if (R8(Ram::Level_IsVerticalLevelFlag) == 0) {
        uint8_t b7 = R8(0xB7);
        for (int i = 0; i < 4; ++i) { // LSR / ROR $B7
            const bool carry = (a & 0x01) != 0;
            a = static_cast<uint8_t>(a >> 1);
            b7 = static_cast<uint8_t>((carry ? 0x80 : 0x00) | (b7 >> 1));
        }
        W8(0xB7, b7);
        W8(0x24, b7);
        W8(0x23, static_cast<uint8_t>(b7 + 0x10));
        return;
    }
    // CODE_2097D1: a vertical level.
    a = R8(0xB7);
    if (a != 0) {
        a = static_cast<uint8_t>(a - 0x10);
        W8(0xB7, a);
        if (a >= 0xF0) {
            a = static_cast<uint8_t>(a - 0x11);
            W8(0xB7, a);
            a = static_cast<uint8_t>(a + 0x10);
        }
    }
    W8(0x23, a);
    const unsigned sum = a + 0xE0u; // `CLC / ADC #$E0 / BCC / ADC #$00`: a set carry adds one
    W8(0x24, static_cast<uint8_t>(sum + (sum > 0xFF ? 1 : 0)));
}

void Game::FillLayoutRow_CODE_209809(uint8_t& x, uint8_t a) {
    // CODE_209809 ($209844): A into column X of each of the 15 rows of the
    // layout at $7E2000 ($1B0 apart), 0 into the same place in the plane at
    // $7E4000, then INX.
    for (uint32_t row = 0; row < 15; ++row) {
        W8(0x7E2000 + row * 0x1B0 + x, a);
    }
    for (uint32_t row = 0; row < 15; ++row) {
        W8(0x7E4000 + row * 0x1B0 + x, 0x00);
    }
    ++x;
}

void Game::FillLayoutRow_CODE_20986D(uint8_t x, uint8_t a) {
    // CODE_20986D ($2098A8): CODE_209809's store, $C0 further on, no INX.
    for (uint32_t row = 0; row < 15; ++row) {
        W8(0x7E20C0 + row * 0x1B0 + x, a);
    }
    for (uint32_t row = 0; row < 15; ++row) {
        W8(0x7E40C0 + row * 0x1B0 + x, 0x00);
    }
}

void Game::LoadOverworldLayout_CODE_29BE21() {
    // CODE_29BE21 ($29BE21; line 83590): "the routine that loads the
    // overworld layout data".
    //
    // CODE_29BE10: tile 2 everywhere, with the attribute plane cleared.
    for (uint8_t x = 0; x != 0xF0;) {
        FillLayoutRow_CODE_20986D(x, 0x02);
        FillLayoutRow_CODE_209809(x, 0x02);
    }
    W8(Reg::HDMAEnable, 0x00);
    W8(0xDC, R8(Ram::Global_TwoPlayerGameFlag) == 0x02 ? 0x80 : 0x40);
    W8(0x30, 0x7E);
    W8(0xDA, 0x7E);
    const uint8_t y2 = static_cast<uint8_t>(R8(Ram::Global_CurrentWorld) << 1);
    W16(0x2E, static_cast<uint16_t>(R16(kDATA_218200) + 0x0110));
    W16(0xD8, static_cast<uint16_t>(R16(0x2E) + 0x2000));
    W16(Ram::Global_ScratchRAM00, R16(kOverworldLayoutPtrs + y2));
    W8(Ram::Global_ScratchRAM02, kOverworldLayoutBank);
    // The layout: $90 tiles per screen until an $FF. Tiles 0-2 on world 8
    // also mark the attribute plane -- but only on the first screen, since
    // $D8 is set to $2E itself for the rest (so the mark lands on the tile
    // and is overwritten at once).
    for (;;) {
        uint8_t y = 0;
        bool done = false;
        do {
            const uint8_t a = R8((R24(Ram::Global_ScratchRAM00) + y) & 0xFFFFFF);
            if (a == 0xFF) {
                done = true;
                break;
            }
            if (a < 0x03 && MapStyle(kFeatureDarkLandLook, R8(Ram::Global_CurrentWorld) == 0x07)) {
                W8((R24(0xD8) + y) & 0xFFFFFF, 0x01);
            }
            W8((R24(0x2E) + y) & 0xFFFFFF, a);
            ++y;
        } while (y != 0x90);
        if (done) {
            break;
        }
        W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(R16(Ram::Global_ScratchRAM00) + y));
        const uint16_t next = static_cast<uint16_t>(R16(0x2E) + 0x01B0);
        W16(0x2E, next);
        W16(0xD8, next);
    }

    // CODE_29BE99: the bottom rows.
    const uint8_t world = R8(Ram::Global_CurrentWorld);
    const uint8_t fill = R8(kDATA_21D7AD + world);
    for (uint8_t x = 0xE0; x != 0xF0; ++x) {
        FillLayoutRow_CODE_20986D(x, fill);
    }
    W8(0x073B, R8(kDATA_21D776 + world));
    W8(Ram::Level_BackgroundColorSettingFromHeader, R8(kDATA_21D77F + world));

    // Cleared levels: each set bit of $1D00-$1D7F turns its tile into the
    // player's panel, or into its own cleared form (a fortress into rubble).
    if (WideClears()) {
        // Not in the cartridge: a wide pack map's bitmap, every screen's
        // columns ($00 the cell's column) in each player's half.
        const int halves = R8(0xDC) == 0x80 ? 2 : 1;
        for (int half = 0; half < halves; ++half) {
            for (uint32_t offset = 0; offset < Smb3MapOverlay::kWideClearsBytes; ++offset) {
                W8(Ram::Global_ScratchRAM00, static_cast<uint8_t>(offset));
                for (uint8_t bit = 0x80; bit != 0; bit = static_cast<uint8_t>(bit >> 1)) {
                    W8(Ram::Global_ScratchRAM01, bit);
                    if (R8(Smb3MapOverlay::kWideClears + half * 0x100u + offset) & bit) {
                        ClearedPassCell(static_cast<uint8_t>(offset >> 4), half != 0);
                    }
                }
            }
        }
        return;
    }
    W8(Ram::Global_ScratchRAM00, 0x00);
    do {
        W8(Ram::Global_ScratchRAM01, 0x80);
        do {
            const uint8_t y = R8(Ram::Global_ScratchRAM00);
            if (!(R8(Ram::Overworld_LevelsClearedBits + y) & R8(Ram::Global_ScratchRAM01))) {
                continue; // JMP CODE_29BF71
            }
            ClearedPassCell(static_cast<uint8_t>((y & 0x30) >> 4), (y & 0x40) != 0);
        } while ((W8(Ram::Global_ScratchRAM01, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM01) >> 1)),
                  R8(Ram::Global_ScratchRAM01) != 0));
        W8(Ram::Global_ScratchRAM00, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM00) + 1));
    } while (R8(Ram::Global_ScratchRAM00) != R8(0xDC));
}

void Game::ClearedPassCell(uint8_t screen, bool secondHalf) {
    {
        {
            uint8_t y = 0;
            // CODE_29BEC8.
            uint8_t x = static_cast<uint8_t>(screen << 1);
            W8(0x30, 0x7E);
            W8(0x2E, R8(kDATA_218200 + x));
            W8(0x2F, static_cast<uint8_t>(R8(kDATA_218200 + x + 1) + 1));
            x = 7;
            do {
                if (R8(Ram::Global_ScratchRAM01) == R8(kDATA_21D788 + x)) {
                    break;
                }
                --x;
            } while (x != 0);
            W8(Ram::Global_ScratchRAM02, static_cast<uint8_t>((x << 4) + 0x10));
            y = static_cast<uint8_t>((R8(Ram::Global_ScratchRAM00) & 0x0F) | R8(Ram::Global_ScratchRAM02));
            // CODE_29BEFC.
            for (;;) {
                uint8_t a = R8((R24(0x2E) + y) & 0xFFFFFF);
                W8(0x04, y);
                W8(Ram::Global_CurrentlyProcessedMap16TileLo, a);
                x = static_cast<uint8_t>(a >> 6);
                bool panel = false;
                for (y = 4; !(y & 0x80); --y) {
                    if (a == R8(kDATA_21D7A0 + y)) {
                        panel = true;
                        break;
                    }
                }
                // Y is $FF here unless a DATA_21D7A0 tile matched, and the
                // tile check at CODE_29BF59 reads [$D8] with that Y, not the
                // tile's own offset (the cartridge's own quirk, kept).
                if (!panel && a != 0x67 && a != 0xEB && a >= R8(kDATA_29BE00 + x)) {
                    panel = true;
                }
                if (panel) {
                    // CODE_29BF48.
                    uint8_t i = static_cast<uint8_t>(x << 1);
                    W8(0x03, i);
                    if (secondHalf) { // ($00's $40: player 2's half)
                        W8(0x03, ++i);
                    }
                    a = R8(kDATA_21D7A5 + R8(0x03));
                } else {
                    // CODE_29BF23.
                    int k = 7;
                    for (; k >= 0; --k) {
                        if (a == R8(kDATA_21D790 + static_cast<uint32_t>(k))) {
                            break;
                        }
                    }
                    if (k < 0) {
                        // CODE_29BF34: the lowest bit walks down the column
                        // to the next tile.
                        if (R8(Ram::Global_ScratchRAM01) != 0x01) {
                            break;
                        }
                        y = R8(0x04);
                        if (y >= 0x90) {
                            break;
                        }
                        y = static_cast<uint8_t>(y + 0x10);
                        continue;
                    }
                    a = R8(kDATA_21D798 + static_cast<uint32_t>(k));
                }
                // CODE_29BF59: only where the attribute plane is clear.
                W8(0xD8, R8(0x2E));
                W8(0xD9, static_cast<uint8_t>(R8(0x2F) + 0x20));
                if (R8((R24(0xD8) + y) & 0xFFFFFF) == 0) {
                    y = R8(0x04);
                    W8((R24(0x2E) + y) & 0xFFFFFF, a);
                }
                break;
            }
        }
    }
}

// --- the column loader ---------------------------------------------------------------

void Game::LoadColumns_CODE_209C85() {
    // CODE_209C85 ($209CC0; line 3204): a whole screen of columns (or, in a
    // vertical level, rows), each built and sent to VRAM at once.
    if (R8(Ram::Level_IsVerticalLevelFlag) == 0) {
        uint8_t x = R8(0x25);
        W8(0x26 + x, R8(0x0210));
        do {
            BuildColumn_CODE_209D7A();
            UploadTileRow_CODE_29E953();
            x = R8(0x25);
            W8(0x26 + x, static_cast<uint8_t>(R8(0x26 + x) + R8(kDATA_21CE95 + x)));
            x = R8(0x25);
            if ((R8(0x26 + x) & 0x08) == R8(kDATA_21CE97 + x)) {
                W8(0x23 + x, static_cast<uint8_t>(R8(0x23 + x) + R8(kDATA_21CE93 + x)));
            }
            W8(0x0612, static_cast<uint8_t>(R8(0x0612) - 1));
        } while (R8(0x0612) != 0);
        W8(0x26, 0xFF);
        W8(0x27, 0xFF);
        return;
    }
    // CODE_209CC1: a vertical level, row by row.
    W8(0x25, 0x00);
    W8(0x0216, 0xE0);
    W8(0x26, 0xE8);
    W8(0x23, static_cast<uint8_t>((R8(0x0376) - 1) | 0xE0));
    if (R8(0x0376) != 0) {
        W8(0x06, static_cast<uint8_t>(R8(0x0376) << 4));
        W8(0x23, static_cast<uint8_t>(R8(0x23) - R8(0x06)));
    }
    do {
        RowAddress_CODE_209E43();
        BuildRow_CODE_209E73();
        UploadTileRow_CODE_29EA32();
        W8(0x0216, static_cast<uint8_t>(R8(0x0216) + 0x08));
        if (!(R8(0x0216) & 0x08)) {
            W8(0x23, static_cast<uint8_t>(R8(0x23) + 0x10));
            if (!(R8(0x23) & 0xF0)) {
                W8(0x23, static_cast<uint8_t>(R8(0x23) + 1));
                W8(0x23, static_cast<uint8_t>(R8(0x23) & 0x0F));
            }
        }
    } while (R8(0x0216) != 0xD0);
    W8(0x0216, 0x00);
    W8(0x26, 0x00);
}

void Game::BuildColumn_CODE_209D7A() {
    // CODE_209D7A ($209DB5): one 8-pixel column of the layout at $7E2000 --
    // 27 Map16 tiles, two 8x8 tiles each -- into $0382, with its VRAM
    // address in $0380/$0381 for CODE_29E953.
    W8(0x7F2000, 0xFF);
    uint8_t x = R8(0x25);
    W8(0xC2, static_cast<uint8_t>((R8(0x26 + x) & 0x08) >> 3));
    const uint8_t a = static_cast<uint8_t>(R8(0x0210) & 0x0F);
    if (x == 0 ? a >= 0x04 : a < 0x0C) {
        W8(0x0707, 0x01);
    }
    // CODE_209DA3.
    const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
    W8(0x08, R8(kDATA_21CE80 + tileset));
    const uint8_t t2 = static_cast<uint8_t>(tileset << 1);
    W8(0x06, R8(kDATA_21CE5A + t2));
    W8(0x07, R8(kDATA_21CE5A + t2 + 1));
    x = R8(0x25);
    const uint8_t y = static_cast<uint8_t>((R8(0x23 + x) & 0xF0) >> 3);
    W8(0x0F, 0x7E);
    W16(0x0D, R16(kDATA_218200 + y));
    W16(Ram::Global_ScratchRAM00, 0x001A);
    W16(0x09, static_cast<uint16_t>(R16(0x23 + x) & 0x000F));
    uint16_t xx = 0;
    do {
        uint16_t yy = R16(0x09);
        uint16_t tile = static_cast<uint16_t>((R16((R24(0x0D) + yy) & 0xFFFFFF) & 0x00FF) << 3);
        if (R16(0xC2) & 0x00FF) {
            tile = static_cast<uint16_t>(tile + 4);
        }
        yy = static_cast<uint16_t>(R16(0x09) + 0x2000);
        if (R16((R24(0x0D) + yy) & 0xFFFFFF) & 0x00FF) {
            tile = static_cast<uint16_t>(tile + 0x0800);
        }
        W16(0x0382 + xx, R16((R24(0x06) + tile) & 0xFFFFFF));
        tile = static_cast<uint16_t>(tile + 2);
        W16(0x0384 + xx, R16((R24(0x06) + tile) & 0xFFFFFF));
        W16(0x09, static_cast<uint16_t>(R16(0x09) + 0x0010));
        xx = static_cast<uint16_t>(xx + 4);
        W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(R16(Ram::Global_ScratchRAM00) - 1));
    } while (!(R16(Ram::Global_ScratchRAM00) & 0x8000));
    x = R8(0x25);
    W8(0x0381, static_cast<uint8_t>(((R8(0x23 + x) & 0x0F) << 1) | R8(0xC2)));
    W8(0x0380, (R8(0x23 + x) & 0x10) ? 0x04 : 0x00);
}

void Game::RowAddress_CODE_209E43() {
    // CODE_209E43 ($209E7E): a vertical level's row's VRAM address.
    const uint8_t x = R8(0x25);
    const uint16_t a = static_cast<uint16_t>((R16(0x23 + x) & 0x00F0) << 2);
    W16(0x0380, static_cast<uint16_t>((a >> 8) | (a << 8))); // XBA
    if (R8(0x23 + x) & 0x01) {
        W8(0x0380, static_cast<uint8_t>(R8(0x0380) ^ 0x08));
    }
    if (R8(0x0216) & 0x08) {
        W8(0x0381, static_cast<uint8_t>(R8(0x0381) + 0x20));
    }
}

void Game::BuildRow_CODE_209E73() {
    // CODE_209E73 ($209EAE): a vertical level's row -- 16 Map16 tiles --
    // into $0382.
    const uint8_t x = R8(0x25);
    const uint8_t y = static_cast<uint8_t>(R8(0x23 + x) & 0x0F);
    W8(0x2E, R8(kDATA_21823C + y));
    W8(0x2F, R8(kDATA_21824C + y));
    W16(0x2E, static_cast<uint16_t>(R16(0x2E) + ((R16(0x23 + x) & 0x000F) << 4)));
    W8(0x06, static_cast<uint8_t>(R8(0x23 + x) & 0xF0));
    W8(0x07, 0x00);
    W8(0x08, 0x00);
    W8(0x09, 0x00);
    uint16_t xx = 0;
    do {
        uint16_t yy = R16(0x06);
        W16(0x0A, R16((R24(0x2E) + yy) & 0xFFFFFF));
        W16(0x06, static_cast<uint16_t>(R16(0x06) + 1));
        Map16Pointer_CODE_209EFC();
        uint16_t tile = static_cast<uint16_t>((R8(0x0A) & 0xFF) << 3);
        xx = R16(0x08);
        if (R16(0x0216) & 0x0008) {
            tile = static_cast<uint16_t>(tile + 2);
        }
        yy = static_cast<uint16_t>(R16(0x06) - 1 + 0x2000);
        if (R16((R24(0x2E) + yy) & 0xFFFFFF) & 0x00FF) {
            tile = static_cast<uint16_t>(tile + 0x0800);
        }
        W16(0x0382 + xx, R16((R24(0x0C) + tile) & 0xFFFFFF));
        tile = static_cast<uint16_t>(tile + 4);
        W16(0x0384 + xx, R16((R24(0x0C) + tile) & 0xFFFFFF));
        xx = static_cast<uint16_t>(xx + 4);
        W16(0x08, xx);
    } while (xx < 0x0040);
}

void Game::Map16Pointer_CODE_209EFC() {
    // CODE_209EFC ($209F37): the tileset's Map16 tiles into $0C-$0E (and
    // LDY $0A, which BuildRow_CODE_209E73 reads back itself).
    const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
    W8(0x0E, R8(kDATA_21CE80 + tileset));
    const uint8_t x = static_cast<uint8_t>(tileset << 1);
    W8(0x0C, R8(kDATA_21CE5A + x));
    W8(0x0D, R8(kDATA_21CE5A + x + 1));
}

// --- the map's borders and the "WORLD n" box ------------------------------------------

void Game::DrawMapBorders_CODE_2A8B4B() {
    // CODE_2A8B4B ($2A8B4B; line 92553): the frame around the map, eight
    // stripes built in the WRAM table and sent one at a time.
    auto header = [this](uint16_t vram, uint16_t format) {
        W16(StripeImageUploadTable::LowByte(0), static_cast<uint16_t>((vram >> 8) | (vram << 8)));
        W16(StripeImageUploadTable::LowByte(1), static_cast<uint16_t>((format >> 8) | (format << 8)));
    };
    auto fill = [this](uint16_t tile) {
        for (int x = 0x40; x >= 0; x -= 2) {
            W16(StripeImageUploadTable::LowByte(2) + static_cast<uint32_t>(x), tile);
        }
    };
    header(0x1000, 0x40BE);
    W16(StripeImageUploadTable::LowByte(2), 0x30FB);
    W16(StripeImageUploadTable::LowByte(3), 0xFFFF);
    UploadStripeTable_CODE_2A8C9A();
    header(0x1300, 0x403E);
    UploadStripeTable_CODE_2A8C9A();
    header(0x1060, 0x003F);
    fill(0x04D9);
    W16(StripeImageUploadTable::LowByte(0x11), 0x04E7);
    W16(StripeImageUploadTable::LowByte(0x12), 0x04E8);
    W16(StripeImageUploadTable::LowByte(0x22), 0xFFFF);
    UploadStripeTable_CODE_2A8C9A();
    W16(StripeImageUploadTable::LowByte(0), 0xE012); // $12E0, byte-swapped
    fill(0x04E5);
    W16(StripeImageUploadTable::LowByte(0x11), 0x04E9);
    W16(StripeImageUploadTable::LowByte(0x12), 0x04EA);
    W16(StripeImageUploadTable::LowByte(0x22), 0xFFFF);
    UploadStripeTable_CODE_2A8C9A();
    header(0x1000, 0xC02E);
    W16(StripeImageUploadTable::LowByte(2), 0x30FB);
    W16(StripeImageUploadTable::LowByte(3), 0xFFFF);
    UploadStripeTable_CODE_2A8C9A();
    W8(StripeImageUploadTable::LowByte(0), 0x10);
    W8(StripeImageUploadTable::HighByte(0), 0x1F);
    UploadStripeTable_CODE_2A8C9A();
    header(0x1061, 0x8029);
    W16(StripeImageUploadTable::LowByte(2), 0x24D8);
    for (int x = 0x24; x >= 0; x -= 2) {
        W16(StripeImageUploadTable::LowByte(3) + static_cast<uint32_t>(x), 0x24DB);
    }
    W16(StripeImageUploadTable::LowByte(0x0B), 0x24EB);
    W16(StripeImageUploadTable::LowByte(0x0C), 0x24EC);
    W16(StripeImageUploadTable::LowByte(0x0D), 0x24ED);
    W16(StripeImageUploadTable::LowByte(0x16), 0x24E4);
    W16(StripeImageUploadTable::LowByte(0x17), 0xFFFF);
    UploadStripeTable_CODE_2A8C9A();
    W16(StripeImageUploadTable::LowByte(0), 0x7E10); // $107E, byte-swapped
    W16(StripeImageUploadTable::LowByte(2), 0x24DA);
    for (int x = 0x24; x >= 0; x -= 2) {
        W16(StripeImageUploadTable::LowByte(3) + static_cast<uint32_t>(x), 0x24E3);
    }
    W16(StripeImageUploadTable::LowByte(0x0B), 0x24EE);
    W16(StripeImageUploadTable::LowByte(0x0C), 0x24F0);
    W16(StripeImageUploadTable::LowByte(0x0D), 0x24F1);
    W16(StripeImageUploadTable::LowByte(0x16), 0x24E6);
    UploadStripeTable_CODE_2A8C9A();
    W8(Ram::Global_StripeImageUploadIndexLo, 0x00);
    W8(Ram::Global_StripeImageUploadIndexHi, 0x00);
    W8(StripeImageUploadTable::LowByte(0), 0xFF);
    W8(StripeImageUploadTable::HighByte(0), 0xFF);
}

void Game::UploadStripeTable_CODE_2A8C9A() {
    // CODE_2A8C9A ($2A8C9A): SMB3_UploadStripeImage on the WRAM table.
    W16(Ram::Global_StripeImageDataLo, 0x1602);
    W8(Ram::Global_StripeImageDataBank, 0x00);
    UploadStripeImage();
}

void Game::WorldIntroBox_CODE_238036() {
    // CODE_238036 ($238036; line 27501): the world number and the lives
    // into the "WORLD n" box's Layer 3 stripe.
    W8(StripeImageUploadTable::LowByte(0), 0x51);
    W8(StripeImageUploadTable::HighByte(0), 0x52);
    W8(StripeImageUploadTable::LowByte(1), 0x00);
    W8(StripeImageUploadTable::HighByte(1), 0x01);
    W8(StripeImageUploadTable::LowByte(2), static_cast<uint8_t>((ShownWorld() + 1) | 0xF0)); // (a pack map's own digit)
    W8(StripeImageUploadTable::LowByte(3), 0x51);
    W8(StripeImageUploadTable::HighByte(3), 0xB4);
    W8(StripeImageUploadTable::LowByte(4), 0x00);
    W8(StripeImageUploadTable::HighByte(4), 0x03);
    uint8_t a = R8(0x1F4A);
    if (a == 0xAD) {
        a = 0x0E;
    }
    W8(StripeImageUploadTable::LowByte(5), static_cast<uint8_t>((a & 0x0F) | 0xF0));
    W8(StripeImageUploadTable::LowByte(6), static_cast<uint8_t>((R8(0x1F4B) & 0x0F) | 0xF0));
    W8(StripeImageUploadTable::HighByte(2), 0x01);
    W8(StripeImageUploadTable::HighByte(5), 0x01);
    W8(StripeImageUploadTable::HighByte(6), 0x01);
    W8(StripeImageUploadTable::LowByte(7), 0xFF);
}

// --- SMB3_OverworldTileAnimations ($29BD35; line 106257) ---------------------------

void Game::OverworldTileAnimations() {
    // Queues the next of eight $200-byte uploads of the map's animated
    // tiles for the VBlank (CODE_20F9C5 reads $023E/$0240/$02CA), cycling
    // through four frames per world. World 8's dark screen (3) has none.
    // tileAnimExitX_/Y_ record the X and Y each exit leaves, for the map
    // loop's next JSL.
    uint8_t x = R8(Ram::Global_CurrentWorld);
    tileAnimExitX_ = x;
    if (MapStyle(kFeatureDarkLandLook, x == 0x07) &&
        R8(Ram::Overworld_Mario_XPosHi + R8(Ram::Level_Player_CurrentCharacter)) == 0x03) {
        tileAnimExitY_ = R8(Ram::Level_Player_CurrentCharacter);
        W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0xFF);
    } else {
        // CODE_29BD4D.
        uint8_t y = R8(0x0599);
        tileAnimExitY_ = y;
        W8(Ram::Overworld_TileAnimationTimer, static_cast<uint8_t>(R8(Ram::Overworld_TileAnimationTimer) - 1));
        if (R8(Ram::Overworld_TileAnimationTimer) & 0x80) {
            W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0x00);
            y = static_cast<uint8_t>((y + 1) & 0x03);
            W8(0x0599, y);
            x = static_cast<uint8_t>((x << 2) | R8(0x0599));
            W8(Ram::Overworld_TileAnimationTimer, R8(kDATA_21E8E9 + x));
            W8(0x0244, y);
            tileAnimExitX_ = x;
            tileAnimExitY_ = y;
        }
    }
    // CODE_29BD70.
    const uint8_t frame = R8(Ram::Global_AnimatedFGTileAnimationFrameIndex);
    if (frame & 0x80) {
        return;
    }
    if (frame >= 0x08) {
        W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0xFF);
        return;
    }
    // CODE_29BD7F.
    W8(Ram::Global_ScratchRAM00, 0x00);
    if (MapStyle(kFeatureSkyLook, R8(Ram::Global_CurrentWorld) == 0x04)) {
        W8(Ram::Global_ScratchRAM00, 0x04);
    }
    x = static_cast<uint8_t>(R8(0x0244) + R8(Ram::Global_ScratchRAM00));
    tileAnimExitX_ = x;
    W8(0x0242, R8(kDATA_21E90D + x));
    W8(0x0241, R8(kDATA_21E915 + x));
    W8(0x0240, R8(kDATA_21E91D + x));
    const uint8_t y = static_cast<uint8_t>(frame << 1);
    tileAnimExitY_ = y;
    W16(0x02CA, 0x0200);
    W16(0x0240, static_cast<uint16_t>(R16(0x0240) + R16(kDATA_21E925 + y)));
    W16(0x023E, static_cast<uint16_t>(0x2000 + R16(kDATA_21E935 + y)));
    W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, static_cast<uint8_t>(frame + 1));
}


// --- the game over (M6) --------------------------------------------------------------

Game::Next Game::GameOver_CODE_20916F() {
    // CODE_20916F ($2091AA; line 2096): the player (X, from CODE_20914A's
    // life count) is out of lives -- the map rebuilt with the GAME OVER box.
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    W8(0x005A + player, 0x01);
    W8(Ram::Global_TilesetFromHeader, 0x00);
    W8(0x20, 0x00);
    W8(Ram::Overworld_CurrentWarpWhistleState, 0x00);
    W8(0x0711, 0x00);
    W8(0x1DCB, 0x58);
    W8(0x034D, 0x00);
    return GameOverScreen_CODE_209186();
}

Game::Next Game::GameOverScreen_CODE_209186() {
    for (;;) {
        // CODE_209186 ($2091C1; line 2106).
        WriteNmiTimen(0x00);
        ResetSpriteOAM();
        ResetLayerPositions_CODE_20F9EC();
        W8(Ram::Global_ScratchRAM00, 0xFF);
        W8(Ram::Global_ScratchRAM01, 0x00);
        ClearStripesAndVram_CODE_20FA0B();
        W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
        W8(Reg::ScreenDisplayRegister, 0x80);
        if (R8(0x0728) == 0) {
            W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_GameOver));
            W8(0x02D8, 0xA0);
        }
        // CODE_2091AF: the map's graphics, with smaller uploads than the
        // map load's ($1000 and $2000).
        W16(Reg::VRAMAddressLo, 0x2000);
        W8(Reg::VRAMAddressIncrementValue, 0x80);
        W16(Dma::Parameters(0), 0x1801);
        W16(Dma::Parameters(1), 0x1801);
        W16(Dma::Parameters(2), 0x1801);
        if (MapStyle(kFeatureSkyLook, R8(Ram::Global_CurrentWorld) == 0x04)) {
            W16(Dma::SourceLo(0), static_cast<uint16_t>(kAnimatedOverworldTiles5));
            W8(Dma::SourceBank(0), static_cast<uint8_t>(kAnimatedOverworldTiles5 >> 16));
            W16(Dma::SizeLo(0), 0x1000);
            W8(Reg::DMAEnable, 0x01);
            W16(Reg::VRAMAddressLo, 0x2800);
            W16(Dma::SourceLo(0), static_cast<uint16_t>(kStaticOverworldTiles));
            W8(Dma::SourceBank(0), static_cast<uint8_t>(kStaticOverworldTiles >> 16));
            W16(Dma::SizeLo(0), 0x1000);
            W8(Reg::DMAEnable, 0x01);
        } else {
            // CODE_209201.
            W16(Dma::SourceLo(0), static_cast<uint16_t>(kAnimatedOverworldTiles1));
            W8(Dma::SourceBank(0), static_cast<uint8_t>(kAnimatedOverworldTiles1 >> 16));
            W16(Dma::SizeLo(0), 0x2000);
            W8(Reg::DMAEnable, 0x01);
        }
        // CODE_209215.
        W16(Dma::SourceLo(1), static_cast<uint16_t>(kSpriteOverworld));
        W16(Dma::SourceLo(2), static_cast<uint16_t>(kLayer3Letters));
        W8(Dma::SourceBank(1), static_cast<uint8_t>(kLayer3Letters >> 16));
        W8(Dma::SourceBank(2), static_cast<uint8_t>(kLayer3Letters >> 16));
        W16(Dma::SizeLo(1), 0x4000);
        W16(Dma::SizeLo(2), 0x1000);
        W16(Reg::VRAMAddressLo, 0x6000);
        W8(Reg::DMAEnable, 0x02);
        W16(Reg::VRAMAddressLo, 0x5800);
        W8(Reg::DMAEnable, 0x04);
        // MVN from $1CBE00 (the listing's glitch: bank $3C was meant) into
        // the palette mirror; the palette load below overwrites it before
        // anything shows.
        for (uint32_t i = 0; i < 0x200; ++i) {
            W8(PaletteMirror::Base + i, R8(0x1CBE00 + i));
        }
        uint8_t x = static_cast<uint8_t>(R8(Ram::Global_TwoPlayerGameFlag) - 1);
        do {
            // CODE_209261.
            W8(Ram::Overworld_Mario_YPosLo + x, R8(0x7E3975 + x));
            W8(Ram::Overworld_Mario_XPosHi + x, R8(0x7E3977 + x));
            W8(Ram::Overworld_Mario_XPosLo + x, R8(0x7E3979 + x));
            W8(Ram::Overworld_Mario_UnusedRAM2 + x, R8(0x7E397B + x));
            W8(Ram::Overworld_Mario_MovementDirection + x, R8(0x7E3992 + x));
            --x;
        } while (!(x & 0x80));
        LoadOverworldLayout_CODE_29BE21();
        x = R8(Ram::Level_Player_CurrentCharacter);
        W8(Ram::Overworld_Mario_MovementDirection + x, R8(0x7E3992 + x));
        uint8_t darkness = 0;
        const uint8_t screen = R8(Ram::Overworld_Mario_XPosHi + x);
        if (MapDark(screen, R8(Ram::Global_CurrentWorld) == 0x07 && screen == 0x02)) {
            darkness = 1;
        }
        // CODE_2092A2.
        W8(Ram::Overworld_EnableDarknessFlag, darkness);
        uint8_t y = R8(Ram::Level_Player_CurrentCharacter);
        W8(0xB7, R8(0x0722 + y));
        ColumnFromPosition_CODE_2097BA(R8(0x0724 + y));
        W8(0x23, R8(0x24));
        W8(Ram::Level_GraphicsAndPaletteSettingFromHeader, 0x00);
        W8(0x0612, 0x20);
        UploadStripeImageIndex_CODE_2095D5(0x02);
        StatusBarCards_CODE_20F58D();
        StatusBar_CODE_29EAA5();
        DrawPlayerLetterOnStatusBar();
        DrawWorldNumberOnStatusBar();
        UploadStripeImageIndex_CODE_2095D5(0x00);
        if (darkness == 0) {
            LoadColumns_CODE_209C85();
        }
        // CODE_2092E2.
        World8Stripe_CODE_20957E();
        DrawMapBorders_CODE_2A8B4B();
        y = R8(Ram::Level_Player_CurrentCharacter);
        W8(0x0210, R8(0x0722 + y));
        W8(0xB7, R8(0x0722 + y));
        W8(0x12, R8(0x0724 + y));
        W8(0x0211, R8(0x0724 + y));
        ColumnFromPosition_CODE_2097BA(R8(0x0724 + y));
        if (R8(0x0728) == 0) {
            // CODE_238000 is a lone RTL. The box: CONTINUE / END, or with
            // the other player still alive, the two-player version.
            RunLevelEngine(0x2AF800, 0x00, 0x00, 0x00);
            W8(0x0287, 0x44);
            uint8_t stripe = 0x14;
            W8(0x0281, 0x2C);
            W8(0x034D, 0x01);
            if (R8(Ram::Global_TwoPlayerGameFlag) == 0x02 &&
                !(R8(Ram::Level_Player_MariosLives + (R8(Ram::Level_Player_CurrentCharacter) ^ 0x01)) & 0x80)) {
                stripe = 0x15;
                W8(0x034D, 0x00);
                W8(0x0281, 0x24);
                W8(0x1DCB, 0x60);
            }
            // CODE_20933F.
            UploadStripeImageIndex_CODE_2095D5(stripe);
            RunLevelEngine(0x2AF867, 0x00, 0x00, 0x00);
        }
        // CODE_209347.
        W8(0x0216, 0xEF);
        W8(0x021B, 0x00);
        W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
        LoadPalettes_CODE_29C82B();  // CODE_29C794
        W8(Ram::Global_SpecialLayerBGModeAndTileSizeSettingMirror, 0x01);
        W8(0x020F, 0x11);
        W8(Ram::Global_BGModeAndTileSizeSettingMirror, 0x09);
        W8(Reg::BGModeAndTileSizeSetting, 0x09);
        W8(Ram::Global_MainScreenLayersMirror, 0x17);
        W8(Ram::Global_OAMSizeAndDataAreaDesignationMirror, 0x03);
        WriteNmiTimen(0x80);
        ResetSpriteOAM();
        RunLevelEngine(0x23840D, 0x00, 0x00, 0x00);
        // The player's seven card slots cleared ($23 on for Luigi)...
        const uint8_t cur = R8(Ram::Level_Player_CurrentCharacter);
        y = cur == 0 ? 0x06 : static_cast<uint8_t>(0x23 + 0x06);
        for (int i = 6; i >= 0; --i) {
            W8(IndividualPlayerData::CardSlots(0) + y, 0x00);
            --y;
        }
        // ...and this world's progress: CODE_2093BE ANDs the player's 64
        // cleared-level bytes with the world's DATA_218000 masks.
        if (WideClears()) {
            // Not in the cartridge: a wide pack map's, by its own keep mask.
            const std::vector<uint8_t>& kept = (*options_.maps)[static_cast<size_t>(packMap_)].keptWide;
            for (uint32_t i = 0; i < Smb3MapOverlay::kWideClearsBytes; ++i) {
                const uint32_t at = Smb3MapOverlay::kWideClears + (cur == 0 ? 0u : 0x100u) + i;
                W8(at, static_cast<uint8_t>(R8(at) & (i < kept.size() ? kept[i] : 0)));
            }
        } else {
            uint16_t yy = cur == 0 ? 0x3F : 0x7F;
            uint16_t xx = static_cast<uint16_t>(((R8(Ram::Global_CurrentWorld) + 1) << 6) - 1);
            for (int i = 0x3F; i >= 0; --i) {
                W8(Ram::Overworld_LevelsClearedBits + yy, static_cast<uint8_t>(R8(Ram::Overworld_LevelsClearedBits + yy) &
                                                                               R8(kDATA_218000_ClearMasks + xx)));
                --xx;
                --yy;
            }
        }
        W8(Ram::Global_ScratchRAM00, 0xFF);  // $00 ends at -1
        ClearMapBros_CODE_209594();
        RunLevelEngine(0x29E29D, 0x00, 0x00, 0x00);  // the fade in (it waits)
        W8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
        W8(Reg::ScreenDisplayRegister, 0x0F);
        uint8_t box;
        for (;;) {
            // CODE_2093DD: the box, a frame at a time, until state 6 (END)
            // or 9 (CONTINUE, or in two players the other one's turn).
            WaitForVBlank_CODE_20801F();
            ResetSpriteOAM();
            RunLevelEngine(0x23840D, 0x00, 0x00, 0x00);
            box = R8(0x0728);
            if (box != 0x00 && box != 0x01) {
                RunLevelEngine(0x2382A3, 0x00, 0x00, 0x00);  // SMB3_DrawWorld5CloudSprite_Main
            }
            // CODE_2093F4.
            box = R8(0x0728);
            if (box == 0x06) break;
            if (box == 0x09) {
                if (R8(Ram::Global_TwoPlayerGameFlag) == 0x01) goto CODE_209419;
                break;
            }
        }
        // CODE_209406.
        W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
        FadeOutOfLevel_CODE_29E2B6();
        if (R8(0x0728) == 0x09) goto CODE_209419;
        continue;  // JMP CODE_209186: the screen rebuilt
    CODE_209419:
        W8(0x0728, 0x00);
        if (R8(0x1DCB) < 0x70) {
            // CODE_209426: a continue -- the map position kept, four lives.
            W8(0x0728, 0x00);
            W8(0x1DCB, 0x00);
            W8(Ram::NorSprXXX_GiantQuestionMarkBlock_BlockHitFlags, 0x00);
            x = R8(Ram::Level_Player_CurrentCharacter);
            W8(0x0722 + x, R8(0x0210));
            W8(0x0724 + x, R8(0x12));
            W8(0x7E3975 + x, R8(Ram::Overworld_Mario_YPosLo + x));
            W8(0x7E3977 + x, R8(Ram::Overworld_Mario_XPosHi + x));
            W8(0x7E3979 + x, R8(Ram::Overworld_Mario_XPosLo + x));
            W8(0x7E397B + x, R8(Ram::Overworld_Mario_UnusedRAM2 + x));
            W8(0x073F + x, 0x00);
            W8(Ram::Level_Player_MariosLives + x, 0x04);  // the non-Japan arm, after the saves
        }
        // CODE_209460.
        ClearMapBros_CODE_209594();
        W8(Reg::ScreenDisplayRegister, 0x80);
        W8(Ram::Overworld_CurrentProcess, 0x00);
        return NextPlayersTurn_CODE_2084F8(R8(Ram::Level_Player_CurrentCharacter));
    }
}

void Game::ClearMapBros_CODE_209594() {
    // CODE_209594 ($2095CF; line 2560): in a two-player game with either
    // player still alive, nothing; otherwise the three kinds of map enemy
    // in DATA_21CDDB are taken off the map, and the anchor and the map
    // timers reset.
    uint8_t y = R8(Ram::Global_TwoPlayerGameFlag);
    if (y != 0x01) {
        --y;
        do {
            // CODE_20959C.
            if (!(R8(Ram::Level_Player_MariosLives + y) & 0x80)) return;  // CODE_2095D3
            --y;
        } while (!(y & 0x80));
    }
    // CODE_2095A4.
    for (int x = 2; x >= 0; --x) {
        for (int yy = 0x0D; yy >= 0; --yy) {
            const uint8_t id = R8(Ram::Overworld_OWSpr_SpriteID + static_cast<uint32_t>(yy));
            if (id != 0 && id == R8(kDATA_21CDDB_MapBros + static_cast<uint32_t>(x))) {
                W8(Ram::Overworld_OWSpr_SpriteID + static_cast<uint32_t>(yy),
                   static_cast<uint8_t>(Def::SpriteID_OWSpr00_NoSprite));
            }
        }
    }
    W8(0x7E3967, 0x00);
    W8(Ram::Overworld_UsedReserveAnchorFlag, 0x00);
    W8(0x7E3968, 0x1F);
    W8(0x7E3969, 0x40);
}

} // namespace Games::SMB3
