#include "Games/SMB3/Game.h"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Games/SMB3/LevelLoader.h"
#include "Games/SMB3/LevelEngine.h"
#include "Games/SMB3/LevelSetup.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"

// The level entry (M3 Unit 3): from the map's exits (CODE_2084A1, and
// CODE_208516 into a level) through CODE_29BF84's level pick, the level
// music bank, the loader (LevelLoader), the graphics, the Layer 3 setup,
// the status bar, the first screen and the iris into the level's frame
// loop (CODE_208CE5), and out again after the level. The player (M4), the
// sprites (M5), the reserve box and minigames (M6) and the pause menu are
// LevelEngine's; the ending (M8) is Ending.cpp's. The map's 2-player duel
// (M9: CODE_2086C5's stage pick, CODE_209473's stage) is here; Battle Mode
// from the title menu is BattleMode.cpp.
//
// The register-heavy leaves (the iris, CODE_29BF84, the Layer 3 setups, the
// background's first screen, the loading letters) are LevelSetup's, run
// through RunLevelSetup with the registers the call site leaves.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Bank $20's code from CODE_208CE5 on
// sits $3B above its names (the USA-only $034D block before it).

namespace Games::SMB3 {

namespace {

// The spade panels' LevelEngine entries (M6).
constexpr uint32_t kLoadSpadeGameGfx = 0x20AF85;                     // SMB3_LoadSpadeGameGFX_Main
constexpr uint32_t kDrawSpadeGameSideBorders = 0x239871;             // SMB3_DrawSpadeGameSideBorders_Main
constexpr uint32_t kProcessInitializationOfCardFlipGame = 0x239DE8;  // SMB3_ProcessInitializationOfCardFlipGame_Main
constexpr uint32_t kProcessCardFlipSpadeGame = 0x239E62;             // SMB3_ProcessCardFlipSpadeGame_Main
constexpr uint32_t kProcessSpadeGameIntro = 0x239486;                // SMB3_ProcessSpadeGameIntro_Main

constexpr uint32_t kDATA_218200 = 0x218200;  // the layout rows' addresses per screen
constexpr uint32_t kDATA_21823C = 0x21823C;  // a vertical level's, low bytes
constexpr uint32_t kDATA_21824C = 0x21824C;  // and high bytes
constexpr uint32_t kDATA_21C975 = 0x21C975;  // $0739 per tileset
constexpr uint32_t kDATA_21C976 = 0x21C976;  // $0739 after a fresh entry (tileset 1's byte)
constexpr uint32_t kDATA_21C98E = 0x21C98E;  // the pipe tileset's animation frame count
constexpr uint32_t kDATA_21C98F = 0x21C98F;  // and its frames
constexpr uint32_t kDATA_21C9DF = 0x21C9DF;  // the level tile animation's frame per 8 frames
constexpr uint32_t kDATA_21CA14 = 0x21CA14;  // the animated tiles' source: bank...
constexpr uint32_t kDATA_21CA19 = 0x21CA19;  // ...high byte...
constexpr uint32_t kDATA_21CA1E = 0x21CA1E;  // ...low byte, per $0245
constexpr uint32_t kDATA_21CA23 = 0x21CA23;  // the tank's, per $0246
constexpr uint32_t kDATA_21CA26 = 0x21CA26;
constexpr uint32_t kDATA_21CA29 = 0x21CA29;
constexpr uint32_t kDATA_21CDDE = 0x21CDDE;  // the iris-in's vertical scroll cases
constexpr uint32_t kDATA_21CDE3 = 0x21CDE3;
constexpr uint32_t kDATA_21CDE8 = 0x21CDE8;
constexpr uint32_t kDATA_21CDED = 0x21CDED;
constexpr uint32_t kDATA_21CDF2 = 0x21CDF2;
constexpr uint32_t kDATA_21CDF7 = 0x21CDF7;
constexpr uint32_t kDATA_21E925 = 0x21E925;  // the source step per animated-tile upload
constexpr uint32_t kDATA_21E935 = 0x21E935;  // the VRAM step per upload
constexpr uint32_t kDATA_2AF860 = 0x2AF860;  // the BG2 scroll HDMA's indirect table
constexpr uint32_t kToadHouseSprites = 0x27E5E3;  // SMB3_LevelData_ToadHouse_Sprite_Main

// The throne room after a boss (CODE_208FC2): its graphics, and its two
// LevelEngine routines.
constexpr uint32_t kPeachLetterFont = 0x33B000;     // SMB3_Bank43Graphics_FG_PeachLetterFont
constexpr uint32_t kThroneRoomSprites = 0x398000;   // SMB3_Bank39Graphics_Sprite_ThroneRoom
constexpr uint32_t kThroneRoomSpritesEnd = 0x39C000;
constexpr uint32_t kBowserTiles = 0x328800;         // SMB3_Bank42Graphics_FG_Bowser
constexpr uint32_t kDrawPeachLetter = 0x29C6FA;     // CODE_29C6FA
constexpr uint32_t kProcessThroneRoom = 0x29C280;   // CODE_29C280

// SMB3_UploadMusicBank_Level ($008B47) sends LevelMusicBank ($0C8000)
// straight from ROM; SMB3_MusicBank_Level is its stream.
constexpr uint32_t kLevelMusicBank = 0x0C8000;
constexpr uint32_t kLevelMusicBankSize = 0x3475;

// Layer 3's tiles (SMB3_Bank38Graphics_Layer3_*, bank $38; the ROM's
// immediates), $400 bytes each.
constexpr uint16_t kLayer3Clouds = 0xA000;
constexpr uint16_t kLayer3CloudsSize = 0x0400;
constexpr uint16_t kLayer3Pillars = 0xA400;
constexpr uint16_t kLayer3PillarsSize = 0x0400;
constexpr uint16_t kLayer3Cave = 0xA800;
constexpr uint16_t kLayer3CaveSize = 0x0400;
constexpr uint16_t kLayer3AirshipClouds = 0xAC00;
constexpr uint16_t kLayer3AirshipCloudsSize = 0x0400;

// The map's 2-player duel (M9).
constexpr uint32_t kBattleModeLevelDataPtrs = 0x21A381;  // the stages' level data (dw, bank $21)
constexpr uint8_t kTilesetBattle = 0x12;
constexpr uint8_t kBattleStages = 0x0C;
constexpr uint8_t kMapTileSkyTower = 0xBC;  // world 5's tower: its panel is a level, never a duel
constexpr uint32_t kProcessDuel_CODE_23E190 = 0x23E190;   // the duel's frame (bank $23)
constexpr uint32_t kBattleLoadSpriteGfx = 0x20AFC3;       // SMB3_BattleMode_LoadSpriteGFX_Main
constexpr uint32_t kFadeIn_CODE_29E29D = 0x29E29D;        // the fade in (it waits)

constexpr uint8_t kOWSpr03_HammerBro = 0x03;
constexpr uint8_t kOWSpr09_NSpade = 0x09;
constexpr uint8_t kOWSpr0A_BlueToadHouse = 0x0A;

} // namespace

// --- the register-level leaves ------------------------------------------------------

void Game::RunLevelLoader(uint8_t a, uint8_t x, uint8_t y) {
    LevelLoader loader(bus_);
    loader.SetIoHook(&Game::TraceIo, this);
    loader.SetSkipBgBuffer(debugSkipBg_);
    loader.SetDebugStreamLog(debugStreamLog_);
    debugLoaderLeft_ = debugLoaderBudget_;
    if (debugLoaderBudget_ != 0) loader.SetDebugWriteBudget(&debugLoaderLeft_);
    if (debugLayoutWrites_ != nullptr) loader.SetDebugWriteWatch(&Game::DebugWatchLayoutWrite, this);
    try {
        loader.Run(a, x, y);
    } catch (const LevelLoader::NotTranslated& e) {
        std::string what = std::string("the level loader: ") + e.routine;
        BlockingStub(what.c_str(), "M3");
    }
}

void Game::RunLevelSetup(uint32_t address, uint8_t a, uint8_t x, uint8_t y) {
    LevelSetup setup(bus_);
    setup.SetIoHook(&Game::TraceIo, this);
    setup.lookCharacter = lookCharacter_;
    setup.levelIdentity = &options_.levelIdentity; // not in the cartridge: a content pack's level identity
    try {
        setup.Run(address, a, x, y);
    } catch (const LevelSetup::NotTranslated& e) {
        std::string what = std::string("the level entry's leaves: ") + e.routine;
        BlockingStub(what.c_str(), "M3");
    }
}

void Game::RunLevelEngine(uint32_t address, uint8_t a, uint8_t x, uint8_t y) {
    LevelEngine engine(bus_);
    engine.SetIoHook(&Game::TraceIo, this);
    engine.lookCharacter = lookCharacter_;
    engine.levelIdentity = &options_.levelIdentity; // not in the cartridge: a content pack's level identity
    engine.SetWaitHook(&Game::EngineWait, this);
    engine.SetHostHook(&Game::EngineHostCall, this);
    engine.enhancedSaveReentry = options_.enhancedSave || options_.levelReentry;
    if (startHereFirstFrame_) engine.keepStartX = &startHereFirstFrame_; // not in the cartridge: "Play from here"
    if (!options_.enemyMap.empty() || options_.itemClasses || // (the giant ?-blocks' check colours)
        (reskin_ && !reskin_->objPages.empty())) {           // (a pack's skinned sprites, E9)
        engine.SetSlotHook(&Game::EngineSlotHook, this);
    }
    if (guestEntries_) {
        engine.SetSpawnHook(&Game::EngineSpawnHook, this);
    }
    if (guestPlayer_ != nullptr) { // not in the cartridge: a guest player (GuestPlayerHost.cpp)
        engine.SetProxyHook([](void* context, LevelEngine::ProxyPoint point) {
            return Game::EngineProxyHook(context, static_cast<int>(point));
        }, this);
    }
    engine.SetDrawbridges(options_.drawbridges); // not in the cartridge: Archipelago's drawbridge option
    engine.SetCoinShipAgain(&options_.coinShipAgain); // and its coin ship, again while its checks remain
    LevelEngine::BoxGuests boxGuests; // not in the cartridge: the counted box's other games' items
    if (options_.countedBox) {
        boxGuests.first = 0x0E;
        boxGuests.use = [this](uint8_t id) { return UseGuestBoxItem(id); };
        if (!options_.chestMap.empty()) boxGuests.chestItem = [this](uint8_t chest) { return ChestGuestItem(chest); };
        engine.SetBoxGuests(&boxGuests);
    }
    if (const Smb3MapOverlay* laid = PackMapLaid()) {
        // A pack map's style and start.
        const Smb3MapOverlay& map = *laid;
        engine.packMapFeatures = map.features;
        if (map.hasStart) engine.packMapStart = LevelEngine::PackStart{map.startScreen, static_cast<uint8_t>(map.startColumn << 4)};
        engine.wideClears = map.Wide();
        engine.packPipeExit = pipeExit_;
    }
    LevelEngine::PowerUpRules powerUpRules; // not in the cartridge: Archipelago's power-up items
    if (options_.powerUpCap >= 0) {
        powerUpRules.cap = options_.powerUpCap;
        powerUpRules.suits = options_.suits;
        powerUpRules.starTime = options_.starTime;
        powerUpRules.starSlow = options_.starSlow;
        engine.SetPowerUpRules(&powerUpRules);
        engine.SetBoxOffer(&boxOffer_);
    }
    LevelEngine::ToadHouse house; // not in the cartridge: the check catalogue (Randomizer.cpp)
    if (options_.reportChecks || options_.toadHouseAllChests || options_.toadHouseApItems) {
        house.allChests = options_.toadHouseAllChests;
        house.apItems = options_.toadHouseApItems;
        house.chestClosed = &Game::ToadHouseChestClosed;
        house.context = this;
        engine.SetToadHouse(&house);
    }
    struct ReportChest {
        Game* game;
        LevelEngine::ToadHouse& house;
        ~ReportChest() {
            if (house.iconDrawn) game->apIconDrawn_ = true;
            if (house.opened < 0) return;
            uint32_t id = 0;
            if (game->checkWhiteHouse_ != 0) {
                id = Randomizer::Smb3WhiteHouseLocation(game->checkWhiteHouse_);
            } else if (game->checkPanel_ != 0) {
                id = Randomizer::Smb3ChestLocation(game->checkPanel_, static_cast<uint8_t>(house.opened));
            }
            // The icon's colour: the class as the chest opens, before the check marks it.
            game->apIconClass_ = id != 0 && game->options_.itemClasses ? game->options_.itemClasses(id)
                                                                       : Randomizer::ItemClass::None;
            // A white house's check was earned with its coins (CheckLeaveLevel).
            if (id != 0 && game->options_.reportChecks && game->checkWhiteHouse_ == 0) game->checks_.push_back(id);
        }
    } reportChest{this, house};
    std::vector<uint32_t> pickupHits; // not in the cartridge: the check catalogue (Randomizer.cpp)
    if (options_.reportChecks) engine.SetPickupHits(&pickupHits);
    struct ReportPickups {
        Game* game;
        std::vector<uint32_t>& hits;
        ~ReportPickups() {
            if (!hits.empty()) game->ReportPickupHits(hits);
        }
    } reportPickups{this, pickupHits};
    try {
        const bool known = engine.Run(address, a, x, y);
        lastEngineX_ = engine.RegX();
        if (!known) {
            // An address LevelEngine has no routine at -- a caller using a
            // label's *name* where the routine sits elsewhere (CODE_27DCA1
            // is at $27DC9E). Never silently skipped.
            char what[64];
            std::snprintf(what, sizeof what, "LevelEngine has no routine at $%06X", address);
            BlockingStub(what, "a caller's bug");
        }
    } catch (const LevelEngine::NotTranslated& e) {
        // Not blocking while M4 is being translated: the frame is cut short
        // where the engine stopped and the loop carries on.
        std::string what = std::string("the level engine: ") + e.routine;
        Stub(what.c_str(), "M4-M6");
    }
}

// --- the map's exits ---------------------------------------------------------------

Game::Next Game::LeaveMap_CODE_2084A1() {
    // CODE_2084A1 ($2084A1; line 541): the map's exits other than into a
    // level -- a warp whistle, a map pipe (process 4), or this player's
    // turn ending (process $0F with $073F set).
    FadeOutOfLevel_CODE_29E2B6();
    WaitForVBlank_CODE_20801F();
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    W8(Ram::Global_HDMAEnableMirror, 0x00);
    W8(Ram::Global_MainScreenWindowMaskMirror, 0x00);
    W8(Reg::HDMAEnable, 0x00);
    WriteNmiTimen(0x00);
    W8(0x7E3955, static_cast<uint8_t>(R8(0x7E3955) + 1));
    if (R8(Ram::Overworld_CurrentWarpWhistleState) != 0 || R8(Ram::Overworld_CurrentProcess) == 0x04) {
        if (R8(Ram::Overworld_CurrentWarpWhistleState) != 0 && R8(Ram::Global_CurrentWorld) == 0x08) {
            PackMapWhistle(); // not in the cartridge: a pack's warp-zone hub
        }
        return Next::Map_208251; // CODE_2084CC
    }
    // CODE_2084CF: the next player's turn.
    uint8_t x = R8(Ram::Level_Player_CurrentCharacter);
    W8(0x0722 + x, R8(0x0210));
    W8(0x0724 + x, R8(0x12));
    W8(0x7E3975 + x, R8(Ram::Overworld_Mario_YPosLo + x));
    W8(0x7E3977 + x, R8(Ram::Overworld_Mario_XPosHi + x));
    W8(0x7E3979 + x, R8(Ram::Overworld_Mario_XPosLo + x));
    W8(0x7E397B + x, R8(Ram::Overworld_Mario_UnusedRAM2 + x));
    W8(0x073F + x, 0x00);
    return NextPlayersTurn_CODE_2084F8(x);
}

Game::Next Game::NextPlayersTurn_CODE_2084F8(uint8_t x) {
    // CODE_2084F8 (line 568): on to the next player with lives left (the
    // game over's CODE_209460 comes in here too), then the map.
    do {
        ++x;
        W8(Ram::Level_Player_CurrentCharacter, x);
        if (x == R8(Ram::Global_TwoPlayerGameFlag)) {
            W8(Ram::Level_Player_CurrentCharacter, 0x00);
        }
        x = R8(Ram::Level_Player_CurrentCharacter);
    } while (R8(Ram::Level_Player_MariosLives + x) & 0x80);
    W8(Ram::Overworld_CurrentProcess, 0x00);
    W8(0x078C, 0x00);
    return Next::Map_2080E5;
}

Game::Next Game::EnterLevel_CODE_208516() {
    // CODE_208516 ($208516; line 591): the player's map position saved,
    // the iris closing on the player, the screen faded out, and the level
    // music bank for a Hammer Bro or a boss's room.
    WaitForVBlank_CODE_20801F();
    const uint8_t x = R8(Ram::Level_Player_CurrentCharacter);
    W8(0x0722 + x, R8(0x0210));
    W8(0x0724 + x, R8(0x12));
    W8(0x7E3975 + x, R8(Ram::Overworld_Mario_YPosLo + x));
    W8(0x7E3977 + x, R8(Ram::Overworld_Mario_XPosHi + x));
    W8(0x7E3979 + x, R8(Ram::Overworld_Mario_XPosLo + x));
    W8(0x7E397B + x, R8(Ram::Overworld_Mario_UnusedRAM2 + x));
    W8(0x20, 0x00);
    W8(0x104F, 0x00);
    W8(Ram::Global_CurrentVBlankRoutinePath, 0x00);
    W8(0x0728, 0x00);
    ClearIrisTable_CODE_20966F();
    W8(0x1047, 0x03);
    W8(0x1049, 0x03);
    W8(0x104A, 0x03);
    W8(0x1048, 0x0A);
    W8(0x104B, 0xC0);
    W8(0x104E, 0xE0);
    W8(0x104D, 0xFF);
    W8(0x1045, 0x1F);
    W8(0x104C, 0xE0);
    W8(0x1046, 0x17);
    for (int i = 3; i >= 0; --i) {
        // CODE_20857D.
        const uint32_t ii = static_cast<uint32_t>(i);
        W8(0x104B + ii, static_cast<uint8_t>(((R8(0x24) & 0x0F) << 1) + R8(0x104B + ii)));
        W8(0x1047 + ii, static_cast<uint8_t>(((R8(0x24) & 0x10) >> 2) | R8(0x1047 + ii)));
    }
    uint8_t xx = 0x03;
    const uint8_t y24 = R8(0x24);
    W8(Ram::Global_ScratchRAM00, static_cast<uint8_t>(y24 + 0x08));
    if (R8(Ram::Global_ScratchRAM00) & 0x10) {
        xx = 0x07;
    }
    W8(0x1049, xx);
    if (y24 & 0x08) {
        W8(0x104D, static_cast<uint8_t>((R8(0x104D) & 0x1F) | 0xE0));
    }
    W8(0x1050, 0x30);
    W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_EnterLevel));
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    const uint8_t darkness = R8(Ram::Overworld_EnableDarknessFlag);
    const uint8_t mode = darkness != 0 ? 0x04 : 0x01;
    W8(0x0291, mode);
    RunLevelSetup(0x2AF9A9, darkness, xx, mode);
    do {
        // CODE_2085D9: the iris closes.
        W8(0x20, 0x01);
        RunLevelSetup(0x2AFA63, 0x01, 0x00, 0x00);
        WaitForVBlank_CODE_20801F();
    } while (!(R8(0x1050) & 0x80));
    do {
        // CODE_2085E9: then the screen fades.
        WaitForVBlank_CODE_20801F();
        W8(Ram::Global_ScreenDisplayRegisterMirror, static_cast<uint8_t>(R8(Ram::Global_ScreenDisplayRegisterMirror) - 2));
    } while (!(R8(Ram::Global_ScreenDisplayRegisterMirror) & 0x80));
    W8(0x0285, 0x00);
    W8(0x0291, 0x00);
    W8(Ram::Global_HDMAEnableMirror, 0x00);
    W8(Ram::Global_BG1And2WindowMaskSettingsMirror, 0x00);
    W8(Ram::Global_BG3And4WindowMaskSettingsMirror, 0x00);
    W8(Ram::Global_ObjectAndColorWindowSettingsMirror, 0x00);
    W8(Ram::Global_MainScreenLayersMirror, 0x10);
    W8(0x020F, 0x10);
    W8(Ram::Global_MainScreenWindowMaskMirror, 0x00);
    W8(Ram::Global_FixedColorData1Mirror, 0x20);
    W8(Ram::Global_FixedColorData2Mirror, 0x40);
    W8(Ram::Global_FixedColorData3Mirror, 0x80);
    W8(Reg::ScreenDisplayRegister, 0x80);
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    WaitForVBlank_CODE_20801F();
    // Which entries get the level music bank. The USA build has only the
    // Hammer Bro's `CMP`; the airship, Boomerang/Sledge/Fire Bro and coin
    // ship ones are the `(!ROM_SMASW_E|!ROM_SMB3_E)` arms.
    bool music = false;
    const uint8_t entered = R8(Ram::Overworld_OWSprIDBeingEntered);
    if (entered == kOWSpr03_HammerBro) {
        music = true;
    } else if (entered == kOWSpr09_NSpade || entered == kOWSpr0A_BlueToadHouse) {
        music = false;
    } else {
        const uint8_t tile = R8(Ram::Global_CurrentlyProcessedMap16TileLo);
        bool boss;
        if (tile == 0xBC) {
            // World 5's sky tower: its upper screen only.
            boss = R8(Ram::Global_CurrentWorld) == 0x04 &&
                   R8(Ram::Overworld_Mario_XPosHi + R8(Ram::Level_Player_CurrentCharacter)) != 0;
        } else {
            // CODE_208651: everything but $50, $E0 and $E8.
            boss = tile != 0x50 && tile != 0xE0 && tile != 0xE8;
        }
        if (boss) {
            // CODE_208660: in world 8's darkness, a 44-frame pause first.
            if (R8(Ram::Overworld_EnableDarknessFlag) != 0) {
                for (int i = 0x2C; i != 0; --i) {
                    WaitForVBlank_CODE_20801F();
                }
            }
            music = true;
        }
    }
    if (music) {
        // CODE_20866D.
        RunLevelSetup(0x2A82EA, entered, 0x00, 0x00);
        WaitForVBlank_CODE_20801F();
        WriteNmiTimen(0x00);
        UploadMusicBankLevel();
        W8(Ram::Global_LoadOverworldMusicBank, static_cast<uint8_t>(R8(Ram::Global_LoadOverworldMusicBank) + 1));
    } else {
        // CODE_208680.
        WriteNmiTimen(0x00);
    }
    // CODE_208683.
    W8(0x020F, 0x11);
    W8(0x7E3955, static_cast<uint8_t>(R8(0x7E3955) + 1));
    return Next::Level_208691;
}

void Game::ApplyLevelSource() {
    // Not in the cartridge (docs/EDITOR_PLAN.md §2): a content pack may put
    // the level just picked elsewhere. Both the current pointers and the
    // "previous" ones CODE_29BF84 set with them move together, as
    // DebugForceLevel's do; the tileset goes with the level. CODE_29C030
    // leaves the previous sprite list's bank ($023C) alone -- every vanilla
    // list shares the bank the map entry set -- but a pack's list may sit in
    // another, and returning from the level's second area reloads it from
    // there, so it is written too.
    if (packMap_ >= 0 && !foreign_) {
        // A pack map's own tables named the level (Packs/MapOverlay.h), so
        // the pack's slots -- which name the cartridge's panels -- do not
        // apply. A pack level's sprite list's bank goes in, for the same
        // reason as above; the cartridge's levels are left as they are.
        const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
        const uint16_t key = static_cast<uint16_t>(((R8(Ram::Overworld_Mario_YPosLo + player) >> 4) << 8) |
                                                   (R8(Ram::Overworld_Mario_XPosHi + player) << 4) |
                                                   (R8(Ram::Overworld_Mario_XPosLo + player) >> 4));
        const std::vector<uint16_t>& own = (*options_.maps)[static_cast<size_t>(packMap_)].packLevels;
        if (R8(Ram::Overworld_OWSprIDBeingEntered) == 0 && std::find(own.begin(), own.end(), key) != own.end()) {
            W8(Ram::Level_PreviousSpriteDataBank, R8(Ram::Level_SpriteDataPtrBank));
        }
        return;
    }
    if (!options_.levelSource) {
        return;
    }
    const uint8_t world = R8(Ram::Global_CurrentWorld);
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    const uint8_t row = static_cast<uint8_t>(R8(Ram::Overworld_Mario_YPosLo + player) >> 4);
    const uint8_t column = static_cast<uint8_t>((R8(Ram::Overworld_Mario_XPosHi + player) << 4) |
                                                (R8(Ram::Overworld_Mario_XPosLo + player) >> 4));
    const Smb3LevelQuery query{world, static_cast<uint16_t>((world << 12) | (row << 8) | column),
                               R8(Ram::Overworld_OWSprIDBeingEntered), foreign_ ? foreignStart_.packLevel : int16_t{-1},
                               static_cast<uint8_t>(foreign_ && foreignStart_.startHere ? foreignStart_.startArea : 0)};
    auto read24 = [this](uint32_t lo) {
        return static_cast<uint32_t>(R8(lo)) | (static_cast<uint32_t>(R8(lo + 1)) << 8) |
               (static_cast<uint32_t>(R8(lo + 2)) << 16);
    };
    Smb3LevelPointers pointers{read24(Ram::Level_LevelDataPtrLo), read24(Ram::Level_SpriteDataPtrLo),
                               R8(Ram::Global_TilesetFromHeader)};
    const Smb3LevelPointers before = pointers;
    options_.levelSource(query, pointers);
    if (pointers.level == before.level && pointers.sprites == before.sprites && pointers.tileset == before.tileset) {
        return;
    }
    W8(Ram::Global_TilesetFromHeader, pointers.tileset);
    for (uint32_t i = 0; i < 3; ++i) {
        const uint8_t l = static_cast<uint8_t>(pointers.level >> (8 * i)), s = static_cast<uint8_t>(pointers.sprites >> (8 * i));
        W8(Ram::Level_LevelDataPtrLo + i, l);
        W8(Ram::Level_PreviousLevelDataLo + i, l);
        W8(Ram::Level_SpriteDataPtrLo + i, s);
        W8(Ram::Level_PreviousSpriteDataLo + i, s);
    }
}

Game::Next Game::LevelFromMap_CODE_208691() {
    // CODE_208691 ($208691; line 777): scroll and RAM cleared, the level
    // picked (CODE_29BF84) and the RAM it starts from.
    for (uint32_t a : {0x12u, 0x0210u, 0x0211u, 0x13u, 0x0216u, 0x0217u, 0x23u, 0x24u, 0x25u}) {
        W8(a, 0x00);
    }
    W8(0x7E3966, 0x00);
    W8(0x7E3965, 0x00);
    W8(0x7E3964, 0x00);
    // `STA ($00),y` with $00 = $0500, Y = $9D down to 0.
    W8(Ram::Global_ScratchRAM00, 0x00);
    W8(Ram::Global_ScratchRAM01, 0x05);
    for (int y = 0x9D; y >= 0; --y) {
        W8(0x0500 + static_cast<uint32_t>(y), 0x00);
    }
    const uint8_t battle = R8(Ram::Overworld_Load2PlayerBattleFlag);
    if (battle != 0 && R8(Ram::Global_CurrentlyProcessedMap16TileLo) != kMapTileSkyTower) {
        // CODE_2086C5 (line 806): the two players met on the map -- the
        // duel's next stage (tileset $12; `JSR CODE_2095D4` is a lone RTS),
        // twelve of them in turn, from BattleModeLevelDataPtrs. The sprite
        // list is left as it was.
        W8(Ram::Global_TilesetFromHeader, kTilesetBattle);
        uint8_t stage = static_cast<uint8_t>(R8(Ram::BattleMode_CurrentStage) + 1);
        W8(Ram::BattleMode_CurrentStage, stage);
        if (stage == kBattleStages) {
            stage = 0x00;
            W8(Ram::BattleMode_CurrentStage, stage);
        }
        // CODE_2086E5.
        const uint8_t x = static_cast<uint8_t>(stage << 1);
        W8(Ram::Level_LevelDataPtrLo, R8(kBattleModeLevelDataPtrs + x));
        W8(Ram::Level_LevelDataPtrHi, R8(kBattleModeLevelDataPtrs + x + 1));
        W8(Ram::Level_LevelDataPtrBank, static_cast<uint8_t>(kBattleModeLevelDataPtrs >> 16));
    } else {
        // CODE_2086F7.
        RunLevelSetup(0x29BF84, battle != 0 ? kMapTileSkyTower : 0x00, 0x05, 0x00);
    }
    // CODE_2086FB.
    if (const std::optional<Smb3MapOverlay::Link> link = battle != 0 ? std::nullopt : PackMapLink()) {
        // Not in the cartridge: a pack map's panel leading to another map --
        // entered at its start or the link's square, as the warp zone's pipes
        // enter a world; or, through a pipe level, once that is cleared
        // (ReturnToMap_CODE_2090BF).
        if (!link->viaPipe) {
            W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
            pendingPackMap_ = link->target;
            arrival_ = link->arrival;
            return Next::Map_2080B9;
        }
        linkAfterLevel_ = *link;
    }
    pipeExit_ = battle != 0 ? std::nullopt : PackMapPipe(); // not in the cartridge: a pack map's pipe
    if (RandoPanelLocked(battle != 0)) {
        // Not in the cartridge: Archipelago's access -- a panel (or a warp
        // pipe's world) the file may not play yet: a buzz, and the map again.
        W8(Ram::Global_SoundCh3, 0x2A); // Sound0063_Wrong
        // Process 1 (CODE_238631): straight back to the map's control ($0D).
        // Not 6, CODE_2090EC's "cleared": its wait leads to process 7's panel
        // flip and 8's cleared bit, so a refused level counted as beaten.
        W8(Ram::Overworld_CurrentProcess, 0x01);
        return Next::Map_2080E5;
    }
    CheckEnterLevel(battle != 0); // not in the cartridge: the check catalogue (Randomizer.cpp)
    const int characterSlot = RandoPanelSlot(battle != 0); // (before the pick marks it played)
    RandoPickLevel(battle != 0); // not in the cartridge: the randomizer's slot -> its level (Randomizer.cpp)
    if (const std::optional<Next> next = HostForeignLevel(battle != 0)) {
        return *next; // not in the cartridge: another game's level, played there (Foreign.cpp)
    }
    RandoCharacterAtLevelStart(characterSlot); // not in the cartridge: the slot's character (Randomizer.cpp)
    ApplyLevelSource(); // not in the cartridge: a content pack's level (Games/Common/LevelSource.h)
    if (debugForceLevel_ != 0) {
        // Game::DebugForceLevel: CODE_29BF84's pick replaced.
        const uint32_t level = debugForceLevel_, sprites = debugForceSprites_;
        W8(Ram::Global_TilesetFromHeader, debugForceTileset_);
        for (int i = 0; i < 3; ++i) {
            const uint8_t l = static_cast<uint8_t>(level >> (8 * i)), s = static_cast<uint8_t>(sprites >> (8 * i));
            W8(Ram::Level_LevelDataPtrLo + static_cast<uint32_t>(i), l);
            W8(Ram::Level_PreviousLevelDataLo + static_cast<uint32_t>(i), l);
            W8(Ram::Level_SpriteDataPtrLo + static_cast<uint32_t>(i), s);
            W8(Ram::Level_PreviousSpriteDataLo + static_cast<uint32_t>(i), s);
        }
        debugForceLevel_ = 0;
    }
    if (R8(Ram::Global_CurrentWorld) == 0x08) {
        // World 9 (the warp zone): the chosen world, then a new map.
        W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
        W8(Ram::Global_CurrentWorld, R8(0x042A));
        // Not in the cartridge: with a pack's maps (on its hub, or on the
        // cartridge's warp zone), in Replace mode the pack's first map in that
        // world's slot, else -- and always in Add mode -- the cartridge's own
        // world. (A hub's own pipes to the pack's maps are links.)
        if (options_.maps && !options_.maps->empty()) {
            pendingPackMap_ = kLeavePack;
            for (size_t i = 0; !options_.mapsAdd && i < options_.maps->size(); ++i) {
                if ((*options_.maps)[i].world == R8(Ram::Global_CurrentWorld)) {
                    pendingPackMap_ = static_cast<int>(i);
                    break;
                }
            }
        }
        return Next::Map_2080B9;
    }
    // CODE_208710.
    const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
    W8(0x0739, R8(kDATA_21C975 + tileset));
    if (tileset == 0x07) {
        // A Toad house: its chest in $0420/$0421, its own sprite list.
        W8(0x0420, R8(Ram::Level_SpriteDataPtrLo));
        W8(Ram::Level_ToadHouseChestContentsIndex, R8(Ram::Level_SpriteDataPtrHi));
        W8(Ram::Level_SpriteDataPtrLo, static_cast<uint8_t>(kToadHouseSprites));
        W8(Ram::Level_PreviousSpriteDataLo, static_cast<uint8_t>(kToadHouseSprites));
        W8(Ram::Level_SpriteDataPtrHi, static_cast<uint8_t>(kToadHouseSprites >> 8));
        W8(Ram::Level_PreviousSpriteDataHi, static_cast<uint8_t>(kToadHouseSprites >> 8));
        W8(Ram::Level_SpriteDataPtrBank, static_cast<uint8_t>(kToadHouseSprites >> 16));
        W8(Ram::Level_PreviousSpriteDataBank, static_cast<uint8_t>(kToadHouseSprites >> 16));
    }
    // CODE_20873C.
    for (int y = 0x7F; y >= 0; --y) {
        W8(Ram::Level_ItemMemoryBits + static_cast<uint32_t>(y), 0x00);
    }
    W8(Ram::Level_DisableScrollingFlag, 0x00);
    for (uint32_t y = 0x80; y != 0; --y) {
        W8(Ram::Level_Player_XPosHi + y, 0x00);
    }
    return Next::Level_208753;
}

Game::Next Game::LoadLevel_CODE_208753() {
    switch (LoadLevelScreen_CODE_208753()) {
        case LevelScreen::SlidingPicture: return SlidingPictureGame_CODE_20878C();
        case LevelScreen::CardGame: return CardGame_CODE_2087F7();
        case LevelScreen::ThroneRoom: return ThroneRoom_CODE_208FC2();
        case LevelScreen::BattleStage: return BattleStage_CODE_209473();
        case LevelScreen::Iris: return EnterLevelScreen(true);
        case LevelScreen::NoIris: break;
    }
    return EnterLevelScreen(false);
}

Game::LevelScreen Game::LoadLevelScreen_CODE_208753() {
    // CODE_208753 ($208753; line 870): the loader, the graphics, and for a
    // level (not a minigame or Battle Mode) CODE_20887D's setup, up to the
    // iris (CODE_208A75) or, with $0713 set, CODE_208BD5. It never waits,
    // so the oracle runs it whole (DebugCallRoutine $208753). Returns
    // whether the iris opens (CODE_208A75).
    W8(Ram::Level_ShakeLayer1YOffset, 0x00);
    // Not in the cartridge: the area's reskin (docs/EDITOR_PLAN.md, E6), on
    // the ROM before anything of it is decoded or uploaded.
    reskin_ = options_.areaReskin ? options_.areaReskin(R24(Ram::Level_LevelDataPtrLo)) : nullptr;
    Games::ApplyAreaReskin(bus_, ppu_, reskin_, reskinBanks_);
    const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
    if (tileset != 0x10 && tileset != 0x11) {
        // Y is 0 from CODE_20873C's loop; X is not read before the
        // initialisers set it.
        pickupAreaData_ = R24(Ram::Level_LevelDataPtrLo); // not in the cartridge: the check catalogue's area
        if (startHerePending_) StartHere(true); // not in the cartridge: "Play from here" (Foreign.cpp)
        RunLevelLoader(tileset, 0x00, 0x00);
        ResetSpriteOAM();
        SetMap16TileAttributeDataTable();
        W8(0x0612, 0x26);
        W8(Ram::Global_ScratchRAM01, 0x00);
        W8(Ram::Global_ScratchRAM00, 0xFF);
    }
    // CODE_208777.
    ClearVram_CODE_20FA18();
    ResetSpriteOAM();
    UploadGraphicsFiles();
    switch (R8(Ram::Global_TilesetFromHeader)) {
        case 0x10: return LevelScreen::SlidingPicture;
        case 0x11: return LevelScreen::CardGame;
        case 0x12: return LevelScreen::BattleStage;
        default: break;
    }

    // CODE_20887D: the screen's layers and the Layer 3 setup the header
    // asks for.
    W8(0x0427, 0x00);
    W8(Ram::Global_CurrentVBlankRoutinePath, R8(Ram::Level_IsVerticalLevelFlag) != 0 ? 0x80 : 0xC0);
    W8(Ram::Global_MainScreenLayersMirror, 0x15);
    W8(Ram::Global_SubScreenLayersMirror, 0x02);
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x02);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
    const uint8_t layer3 = R8(Ram::Level_Layer3BGFromHeader);
    const uint8_t vertical = R8(Ram::Level_IsVerticalLevelFlag);
    // X = $17 and Y = the vertical flag at every one of these JSLs.
    auto setup = [this, layer3, vertical](uint32_t address) { RunLevelSetup(address, layer3, 0x17, vertical); };
    switch (layer3) {
        case 0x01: case 0x07: case 0x06: case 0x05:
            W8(Ram::Global_MainScreenLayersMirror, 0x17);
            if (layer3 == 0x01 || layer3 == 0x07) {
                setup(0x22E134); // the transparent water
                W8(0x021A, 0x00);
                W8(0x021B, 0x01);
                W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
            } else if (layer3 == 0x06) {
                setup(0x22E499);
            } else {
                setup(0x22E483);
            }
            // CODE_2088DD.
            W8(Ram::Global_ColorMathSelectAndEnableMirror, layer3 == 0x07 ? 0x24 : 0x64);
            W8(Ram::Global_SubScreenLayersMirror, 0x13);
            break;
        case 0x02: setup(0x22E2E4); break;
        case 0x0E: setup(0x22E5AC); break;
        case 0x09: case 0x0F: case 0x0A: case 0x0C: case 0x0B:
            if (layer3 == 0x09) setup(0x22E4D1);
            else if (layer3 == 0x0F) setup(0x22E64D);
            else if (layer3 == 0x0A) setup(0x22E3E5);
            else if (layer3 == 0x0B) setup(0x22E4F5);
            // CODE_208935.
            W8(Ram::Global_MainScreenLayersMirror, 0x11);
            W8(Ram::Global_SubScreenLayersMirror, 0x06);
            break;
        case 0x0D:
            setup(0x22E518);
            W8(0x021A, 0x00);
            W8(0x021B, 0x01);
            break;
        case 0x03: case 0x04:
            // CODE_20896F.
            setup(0x22E338);
            W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x22);
            W8(Ram::Global_MainScreenLayersMirror, 0x13);
            W8(Ram::Global_SubScreenLayersMirror, 0x15);
            break;
        case 0x08:
            setup(0x22E4B1);
            W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x24);
            W8(Ram::Global_SubScreenLayersMirror, 0x13);
            break;
        default: break;
    }

    // CODE_208982: the status bar, the first screen, the background's.
    UploadStripeImageIndex_CODE_2095D5(0x02);
    StatusBarCards_CODE_20F58D();
    StatusBar_CODE_29EAA5();
    DrawPlayerLetterOnStatusBar();
    DrawWorldNumberOnStatusBar();
    UploadStripeImageIndex_CODE_2095D5(0x00);
    if (startHerePending_) StartHere(false); // not in the cartridge: "Play from here" (Foreign.cpp)
    W8(0x24, static_cast<uint8_t>(R8(0x24) + 2));
    W8(0x23, static_cast<uint8_t>(R8(0x23) - 2));
    LoadColumns_CODE_209C85();
    W8(0x0612, 0x40);
    RunLevelSetup(0x2AB48E, 0x40, 0x00, 0x00);
    if (R8(Ram::Global_TilesetFromHeader) != 0x0F) {
        // CODE_2089BA.
        BufferSpriteListData();
        const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
        if (R8(0x073D + player) == 0) {
            if (R8(Ram::Global_OpenReserveBoxFlag) == 0 && R8(0x0414) == 0) {
                W8(0x0739, R8(kDATA_21C976));
            } else {
                // CODE_2089D9: back from the item box or a pipe, where the
                // level was left.
                uint8_t a = R8(0x7E398C);
                W8(0x0210, a);
                W8(0x0212, a);
                a = R8(0x7E398B);
                W8(0x12, a);
                W8(0x0211, a);
                const bool carry = (a & 0x01) != 0;
                W8(0x0213, static_cast<uint8_t>(a >> 1));
                W8(0x0212, static_cast<uint8_t>((carry ? 0x80 : 0x00) | (R8(0x0212) >> 1))); // ROR
                W8(0x0216, R8(0x7E398E));
                a = R8(0x7E398D);
                W8(0x13, a);
                W8(0x0217, a);
                const uint16_t v = R16(0x0216);
                W16(0x0218, static_cast<uint16_t>(v - (v >> 2)));
                W8(Ram::Global_OpenReserveBoxFlag, 0x00);
                W8(0x0414, 0x00);
                a = R8(Ram::Level_Layer2BGFromHeader);
                if (a == 0x02 || a == 0x23) {
                    a = 0x40;
                    W8(0x0218, a);
                }
                // CODE_208A2F, with A as it is (so a $40 never matches).
                if (a == 0x03 || a == 0x24) {
                    W8(0x0218, 0x00);
                    W8(0x0219, 0x00);
                }
                if (R8(0x034F) != 0) {
                    W8(0x0218, R8(0x0216));
                }
            }
        }
    }
    // CODE_208A48.
    if (R8(0x073D + R8(Ram::Level_Player_CurrentCharacter)) != 0) {
        return LevelScreen::ThroneRoom; // JMP CODE_208FC2
    }
    // CODE_208A53.
    W8(Ram::Global_CurrentRasterEffect, 0x00);
    W8(0x7E3955, 0x00);
    LoadPalettes_CODE_29C82B(); // JSL CODE_29C794
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    if (R8(0x0713) != 0) {
        if (R8(Ram::Level_IsVerticalLevelFlag) == 0) {
            W8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
        }
        return LevelScreen::NoIris;
    }
    return LevelScreen::Iris;
}

Game::Next Game::EnterLevelScreen(bool iris) {
    if (iris) {
        // CODE_208A75: the iris opening on the player.
        W8(0x20, 0x00);
        ClearIrisTable_CODE_20966F();
        W8(0x105F, 0xFE);
        if (R8(Ram::Level_IsVerticalLevelFlag) != 0) {
            const uint8_t y = R8(0x0376);
            W8(0x2E, R8(kDATA_21823C + y));
            W8(0x2F, R8(kDATA_21824C + y));
        } else {
            W8(0x2E, R8(kDATA_218200));
            W8(0x2F, R8(kDATA_218200 + 1));
        }
        // CODE_208A9E.
        W8(0x1044, 0x00);
        if (R8(0x0216) != 0) {
            W8(0x2E, static_cast<uint8_t>(R8(0x2E) + 0xF0));
            W8(0x1044, static_cast<uint8_t>(R8(0x1044) + 1));
        }
        int y = 4;
        for (; y >= 0; --y) {
            if (R8(0x0216) == R8(kDATA_21CDDE + static_cast<uint32_t>(y))) break;
        }
        // CODE_208ABD, with Y = $FF when no case matched (the cartridge
        // then reads the byte before each table).
        const uint8_t yy = static_cast<uint8_t>(y);
        const uint32_t i = y < 0 ? 0xFFFFFFFFu : static_cast<uint32_t>(y);
        W8(0x1060, yy);
        const uint8_t a = R8(kDATA_21CDE3 + i);
        W8(0x1047, a);
        W8(0x1048, a);
        W8(0x1049, a);
        W8(0x104A, a);
        W8(0x104B, R8(kDATA_21CDE8 + i));
        W8(0x104D, R8(kDATA_21CDF2 + i));
        W8(0x104C, R8(kDATA_21CDED + i));
        W8(0x104E, R8(kDATA_21CDF7 + i));
        W8(0x104F, 0x00);
        W8(0x1045, 0x03);
        W8(0x1046, 0x01);
        W8(0x0291, 0x02);
        RunLevelSetup(0x2AF9A9, 0x02, 0x00, 0x01);
        W8(Ram::Global_CurrentVBlankRoutinePath, 0x00);
        WriteNmiTimen(0x80);
        W8(Ram::Global_MainScreenLayersMirror, 0x15);
        W8(Ram::Global_SubScreenLayersMirror, 0x02);
        W8(Ram::Global_ColorMathInitialSettingsMirror, 0x02);
        W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
        uint8_t l3 = R8(Ram::Level_Layer3BGFromHeader);
        if (l3 == 0x01 || l3 == 0x06 || l3 == 0x07 || l3 == 0x05) {
            if (l3 == 0x05) {
                W8(Ram::Global_MainScreenLayersMirror, 0x17);
            }
            // CODE_208B31.
            W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
            W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x64);
            W8(Ram::Global_SubScreenLayersMirror, 0x13);
            l3 = R8(Ram::Level_Layer3BGFromHeader);
            if (l3 == 0x07) {
                l3 = 0x24; // A carries the $24 into CODE_208B4C's compares
                W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x24);
            }
        }
        // CODE_208B4C, on A.
        if (l3 == 0x03 || l3 == 0x04) {
            W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x22);
            W8(Ram::Global_MainScreenLayersMirror, 0x13);
            W8(Ram::Global_SubScreenLayersMirror, 0x15);
        } else if (l3 == 0x08) {
            W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x64);
            W8(Ram::Global_SubScreenLayersMirror, 0x13);
        } else if (l3 == 0x09 || l3 == 0x0A || l3 == 0x0B || l3 == 0x0F || l3 == 0x0C) {
            W8(Ram::Global_MainScreenLayersMirror, 0x11);
            W8(Ram::Global_SubScreenLayersMirror, 0x06);
        }
        // CODE_208B93.
        W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
        RunLevelSetup(0x2AFA63, 0x80, 0x00, 0x00);
        // (The Layer 2 checks here branch to CODE_208BAB either way.)
        do {
            // CODE_208BAB: the screen fades in...
            WaitForVBlank_CODE_20801F();
            W8(Ram::Global_ScreenDisplayRegisterMirror,
               static_cast<uint8_t>((R8(Ram::Global_ScreenDisplayRegisterMirror) + 2) & 0x0F));
        } while (R8(Ram::Global_ScreenDisplayRegisterMirror) != 0);
        W8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
        do {
            // CODE_208BC3: ...then the iris opens.
            WaitForVBlank_CODE_20801F();
            RunLevelSetup(0x2AFA63, 0x0F, 0x00, 0x00);
            RunLevelSetup(0x239344, 0x00, 0x00, 0x00);
        } while (R8(0x1050) != 0x38);
    }
    // CODE_208BD5.
    W8(0x20, 0x00);
    W8(Ram::Global_CurrentVBlankRoutinePath, R8(Ram::Level_IsVerticalLevelFlag) != 0 ? 0x80 : 0xC0);
    if (R8(Ram::Global_TilesetFromHeader) == 0x0F) {
        return SpadeIntro_CODE_208BED();
    }
    // CODE_208CC0.
    W8(0x0349, 0x10);
    W8(0x020F, R8(Ram::Global_TilesetFromHeader) == 0x07 ? 0x11 : 0x01);
    // `(!ROM_SMAS_U|!ROM_SMAS_J1)`: USA has the BG2 scroll HDMA ($034D) for
    // the Layer 2 backgrounds 1, $21 and $25, outside world 7.
    W8(0x034D, 0x00);
    if (R8(Ram::Global_CurrentWorld) != 0x06) {
        const uint8_t bg = R8(Ram::Level_Layer2BGFromHeader);
        if (bg == 0x01 || bg == 0x21 || bg == 0x25) {
            W16(Hdma::Parameters(7), 0x0F42);
            W16(Hdma::SourceLo(7), static_cast<uint16_t>(kDATA_2AF860));
            W8(Hdma::SourceBank(7), static_cast<uint8_t>(kDATA_2AF860 >> 16));
            W8(Hdma::IndirectSourceBank(7), static_cast<uint8_t>(Ram::Global_WindowHDMATable2 >> 16));
            W8(0x034D, 0x01);
            W8(0x0249, 0x00);
        }
    }
    WriteNmiTimen(0xA1);
    if (R8(Ram::Global_TilesetFromHeader) == 0x05) {
        W8(0x1E9F, R8(kDATA_21C98E));
    }
    return LevelLoop_CODE_208CE5();
}

Game::Next Game::LevelLoop_CODE_208CE5() {
    // CODE_208CE5 ($208D20; line 1550): the level's frame loop.
    deathLinkPending_ = false; // not in the cartridge: a DeathLink asked of another level is not this one's
    for (;;) {
        // The USA build's `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB3_E) == $00` arm.
        if (R8(0x034D) != 0) {
            RunLevelSetup(0x2A841C, R8(0x034D), 0x00, 0x00);
        }
        // CODE_208CEE.
        WaitForVBlank_CODE_20801F();
        // A level's own music, once the entry's fade has played out.
        if (R8(0x1206) != Def::LevelMusic_ToadHouse) {
            const uint8_t backup = R8(Ram::Global_MusicRegisterBackup);
            if (backup != 0) {
                PackAreaMusic(backup); // not in the cartridge: a pack's music for the area
                if (backup != R8(0x1206)) {
                    W8(Ram::Global_MusicCh1, backup);
                }
                W8(Ram::Global_MusicRegisterBackup, 0x00);
            }
        } else {
            W8(Ram::Global_MusicRegisterBackup, 0x00);
        }
        // CODE_208D08: the level's animated tiles.
        if (!(R8(Ram::Level_FreezeTimeLimitFlag) & 0x80)) {
            const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
            if (tileset == 0x05) {
                if ((R8(Ram::Global_FrameCounter) & 0x07) == 0) {
                    uint8_t frame = static_cast<uint8_t>(R8(0x1B) + 1);
                    W8(0x1B, frame);
                    if (frame == R8(0x1E9F)) {
                        frame = 0;
                        W8(0x1B, frame);
                    }
                    W8(0x0245, R8(kDATA_21C98F + frame));
                    W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0x00);
                }
                LevelTileAnimations();
            } else if (tileset != 0x07) {
                const uint8_t pswitch = R8(Ram::Level_PSwitchTimer);
                if (pswitch != 0) {
                    if (pswitch & 0x80) {
                        W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0x00);
                        W8(Ram::Level_PSwitchTimer, 0x7F);
                    }
                    // CODE_208D49.
                    W8(0x0245, 0x00);
                    LevelTileAnimations();
                } else if (tileset == 0x0A) {
                    // CODE_208D51: the tank's treads.
                    if (R8(Ram::Level_GraphicsAndPaletteSettingFromHeader) == 0x15) {
                        uint8_t y = R8(0x0246);
                        if ((R8(Ram::Global_FrameCounter) & 0x03) == 0) {
                            W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0x00);
                            ++y;
                            if (y == 0x03) {
                                y = 0x00;
                            }
                            W8(0x0246, y);
                        }
                        TankLevelTileAnimations();
                    }
                } else {
                    // CODE_208D77.
                    const uint8_t a = R8(kDATA_21C9DF + ((R8(Ram::Global_FrameCounter) & 0x18) >> 3));
                    if (a != R8(0x0245)) {
                        W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0x00);
                    }
                    W8(0x0245, a);
                    LevelTileAnimations();
                }
            }
        }
        // CODE_208D90: SMAS's debug mode, L to freeze the level, R to step.
        if (R8(Smas::SRAM_SMAS_Global_EnableSMASDebugModeFlag) != 0) {
            const uint8_t press = static_cast<uint8_t>(R8(Ram::Global_ControllerPress2P1) | R8(Ram::Global_ControllerPress2P2));
            if (press & Joy::L) {
                W8(0x00EC, static_cast<uint8_t>(R8(0x00EC) + 1));
            }
            if (!(press & Joy::R) && (R8(0x00EC) & 0x01)) {
                continue;
            }
        }
        // CODE_208DB3: Start pauses.
        if (R8(0x0349) != 0) {
            W8(0x0349, static_cast<uint8_t>(R8(0x0349) - 1));
        } else if (R8(0x0571) == 0 && R8(Ram::Level_PauseMenuStatus) != 0x01 && R8(Ram::Level_PauseMenuStatus) != 0x03 &&
                   R8(0x1206) != Def::LevelMusic_MusicFade && R8(0x1206) != Def::LevelMusic_StopMusicCommand &&
                   (R8(Ram::Global_ControllerPress1) & (Joy::Start >> 8)) &&
                   R8(Ram::Level_GraphicsAndPaletteSettingFromHeader) != 0x16 &&
                   R8(Ram::Level_GraphicsAndPaletteSettingFromHeader) != 0x2D && R8(0x02D9) == 0 &&
                   R8(Ram::Global_MusicRegisterBackup) == 0) {
            const uint8_t pose = R8(Ram::Level_Player_CurrentPose);
            if (pose != 0xA4) {
                W8(0x7FC520, pose);
            }
            // CODE_208DFE: the paused pose ($A4) and back.
            uint8_t y = 0xA4;
            W8(0x037A, static_cast<uint8_t>(R8(0x037A) ^ 0x01));
            if (R8(0x037A) == 0) {
                y = R8(0x7FC520);
            }
            W8(Ram::Level_Player_CurrentPose, y);
            RunLevelEngine(0x22E000, 0x00, 0x00, 0x00);  // the paused pose's graphics
            RunLevelEngine(0x29EBB7, 0x00, 0x00, 0x00);  // the pause menu opens or closes
        }
        // CODE_208E19.
        if (R8(Ram::Level_PauseMenuStatus) == 0x03) {
            W8(0x037A, 0x01);
        }
        if (R8(0x037A) != 0) {
            ResetSpriteOAM();
            RunLevelEngine(0x29EBF7, 0x00, 0x00, 0x00);  // the pause menu's frame
            continue;
        }
        // CODE_208E35: the scroll position into the column loader's.
        if (R8(Ram::Level_Player_DeathState) == 0) {
            uint8_t a;
            if (R8(Ram::Level_IsVerticalLevelFlag) != 0) {
                a = static_cast<uint8_t>((R8(0x0216) & 0xF0) | R8(0x13));
                W8(0xB7, a);
            } else {
                W8(0xB7, R8(0x0210));
                a = R8(0x12);
            }
            ColumnFromPosition_CODE_2097BA(a);
            if (R8(Ram::Level_IsVerticalLevelFlag) == 0) {
                W8(0x24, static_cast<uint8_t>(R8(0x24) - 1));
                W8(0x23, static_cast<uint8_t>(R8(0x23) + 1));
            }
        }
        // CODE_208E5F: $B7 briefly holds Layer 2's position, then is put back.
        const uint8_t b7 = R8(0xB7);
        if (R8(Ram::Level_IsVerticalLevelFlag) != 0) {
            W8(0xB7, static_cast<uint8_t>((R8(0x0218) & 0xF0) | R8(0x0219)));
        } else {
            W8(0xB7, R8(0x0212));
        }
        W8(0xB7, b7);
        if (R8(0x0414) != 0) {
            return PipeExit_CODE_208E81();
        }
        // CODE_208EE6.
        ResetSpriteOAM();
        ScrollColumns_CODE_209D1F();
        W8(0x0781, 0x00);
        W8(0x0780, 0x00);
        if (debugFrameHook_) debugFrameHook_(false);
        tintInLevel_ = true; // not in the cartridge: Archipelago's check colours
        DrawCountedBoxNumbers(); // and the counted box: a Toad house's box and chest item (Inventory.cpp)
        // Not in the cartridge: DeathLink's kill (KillForDeathLink), as a pit
        // does it -- power-up gone (CODE_23C261 then makes him small), then
        // CODE_27A547.
        levelFrame_ = true;
        if (std::exchange(deathLinkPending_, false) && DeathLinkCanKill()) {
            W8(Ram::Level_Player_CurrentPowerUp, 0x00);
            RunLevelEngine(0x27A546, 0x00, 0x00, 0x00);
            deathLinkApplied_ = true;
            ++deathLinkKills_;
        }
        if (pauseItemPending_ != 0) DoPauseItem(); // not in the cartridge: the pause item carousel's use (Randomizer.cpp)
        GuestPlayerFrame(); // not in the cartridge: a guest player (GuestPlayerHost.cpp)
        RunLevelEngine(0x23BFA7, 0x00, 0x00, 0x00);
        GuestPlayerAfterFrame();
        if (R8(Ram::Level_Player_DeathState) != 0x03) {
            RunLevelEngine(0x278FC1, 0x00, 0x00, 0x00);
            RunLevelEngine(0x27BE7E, 0x00, 0x00, 0x00);
            RunLevelEngine(0x27B299, 0x00, 0x00, 0x00);
            RunLevelEngine(0x27DC9E, 0x00, 0x00, 0x00);  // CODE_27DCA1
            if (R8(Ram::Level_RunScrollSpritesFlag) != 0) {
                RunLevelEngine(0x278500, 0x00, 0x00, 0x00);
            }
            GuestFrame(); // not in the cartridge: guest enemies (GuestHost.cpp)
            GuestPlayerAfterSprites(); // and a guest player (GuestPlayerHost.cpp)
        }
        if (debugFrameHook_) debugFrameHook_(true);
        // CODE_208F17.
        if (R8(0x14) != 0) {
            W8(0x0747 + R8(Ram::Level_Player_CurrentCharacter), R8(Ram::Level_Player_CurrentPowerUp));
            W8(0x07BE, 0x00);
        }
        // CODE_208F26.
        RunLevelEngine(0x278000, 0x00, 0x00, 0x00);
        if (R8(0x0380) == 0xFF && R8(0x03EE) == 0 && R8(0x037B) == 0 && R8(0x28) == 0) {
            bool inventory = R8(Ram::Global_ReserveBoxState) != 0;
            if (!inventory) {
                StatusBar_CODE_29EAA5();
                inventory = R8(Ram::Global_OpenReserveBoxFlag) != 0;
            }
            if (inventory) {
                RunLevelEngine(0x29D8E0, 0x00, 0x00, 0x00);  // CODE_208F4D: the item inventory
                W8(0x7E3954, 0x00);
            }
        } else {
            W8(0x7E3954, 0x00); // CODE_208F51
        }
        // CODE_208F57.
        W8(0x037B, 0x00);
        if (R8(0x14) == 0) {
            continue;
        }
        // The level is over.
        W8(0x074A + R8(Ram::Level_Player_CurrentCharacter), 0x01);
        FadeOutOfLevel_CODE_29E2B6();
        // CODE_208F6A.
        W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
        W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
        WaitForVBlank_CODE_20801F();
        return Next::Level_208F76;
    }
}

Game::Next Game::LevelDone_CODE_208F76() {
    // CODE_208F76 (line 1873): after a level.
    W8(0x0728, 0x00);
    WriteNmiTimen(0x00);
    return LevelDone_CODE_208F7C();
}

Game::Next Game::LevelDone_CODE_208F7C() {
    // CODE_208F7C ($208FB7; line 1876), where the map duel's exit comes in.
    CheckLeaveLevel(); // not in the cartridge: the check catalogue (Randomizer.cpp)
    tintInLevel_ = false;
    GuestPlayerHide(); // not in the cartridge: a guest player (GuestPlayerHost.cpp)
    if (foreign_) {
        // Not in the cartridge: a guest's level is over (Foreign.cpp), before
        // the throne room, the ending or the map -- a death ($0713) is the
        // host's to take; a world's airship (or Bowser) clears as its boss.
        bool boss = false;
        for (const Randomizer::LevelEntry& e : Randomizer::Levels(3)) {
            if (e.id == foreignStart_.id) boss = e.Boss();
        }
        EndForeignLevel(R8(0x0713) != 0 ? ForeignResult::Died : boss ? ForeignResult::ClearedBoss : ForeignResult::Cleared);
    }
    RandoLeaveLevel(); // not in the cartridge: the randomizer's slot's world back (Randomizer.cpp)
    RandoCharacterAtLevelEnd(); // and player 1's own looks and power-up
    if (R8(0x073D + R8(Ram::Level_Player_CurrentCharacter)) != 0 && R8(0x0713) == 0) {
        W8(0x7E3955, static_cast<uint8_t>(R8(0x7E3955) + 1));
        return Next::Level_208691;
    }
    // CODE_208F95.
    ClearPages_CODE_2097F2(0x06);
    W8(Ram::Level_ShakeLayer1YOffset, 0x00);
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    if (R8(0x0713) == 0 && R8(Ram::Level_TriggerEndingFlag) != 0 && packMap_ >= 0 && NextPackMap() >= 0) {
        // Not in the cartridge: a pack's campaign goes on after Bowser, to its
        // next map, as the throne room's CODE_208FC2 goes on to the next world.
        W8(Ram::Level_TriggerEndingFlag, 0x00);
        const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
        uint8_t y = static_cast<uint8_t>(player == 0 ? 0x1F : 0x1F + 0x23);
        for (uint8_t i = 0; i < 3; ++i, ++y) W8(IndividualPlayerData::ReserveSlots(0) + y, R8(Ram::Level_Player_CurrentScoreHi + i));
        W8(0xFF, 0x28);
        pendingPackMap_ = NextPackMap();
        return Next::Map_2080B9;
    }
    if (R8(0x0713) == 0 && R8(Ram::Level_TriggerEndingFlag) != 0) {
        W8(0xFF, 0xA8);
        W8(Ram::Global_CurrentVBlankRoutinePath, 0x20);
        ProcessPart1OfEnding();  // JMP SMB3_ProcessPart1OfEnding_Main (Ending.cpp): never returns
    }
    // CODE_208FB8.
    W8(0xFF, 0x28);
    return ReturnToMap_CODE_2090BF();
}

Game::Next Game::PipeExit_CODE_208E81() {
    // CODE_208E81 (line 1761): $0414 set -- the player took an exit (a
    // pipe, a door) and the level reloads as the sublevel, the bonus room
    // or back. With $034E set, the player first stands in a pipe pose ($08
    // big, $94 small) with the game frozen ($9C) while the sprites run
    // until $034E reaches $20 (bank $27's transition sprite counts it: M5).
    if (R8(0x034E) != 0) {
        W8(Ram::Level_Player_CurrentPose, R8(Ram::Level_Player_CurrentPowerUp) != 0 ? 0x08 : 0x94);
        W8(0x9C, 0x01);
        W8(0x0781, 0x00);
        W8(0x0780, 0x00);
        do {
            // CODE_208E9C. (CODE_208EA2, the debug freeze's copy, is never
            // reached: the JMP skips it.)
            WaitForVBlank_CODE_20801F();
            // CODE_208EBA.
            ResetSpriteOAM();
            RunLevelEngine(0x20E237, 0x00, 0x00, 0x00);
            RunLevelEngine(0x278FC1, 0x00, 0x00, 0x00);
            RunLevelEngine(0x27BE7E, 0x00, 0x00, 0x00);
            RunLevelEngine(0x27B299, 0x00, 0x00, 0x00);
            RunLevelEngine(0x27DC9E, 0x00, 0x00, 0x00);  // CODE_27DCA1
        } while (R8(0x034E) < 0x20);
        W8(0x9C, 0x00);
    }
    // CODE_208EDB.
    W8(0x034E, 0x00);
    LoadPalettes_CODE_29C82B();  // CODE_29C794 is `JSL CODE_29C82B / RTL`
    // CODE_29DFAD: fade out, a step every other frame.
    do {
        do {
            WaitForVBlank_CODE_20801F();  // CODE_20804D
        } while (R8(Ram::Global_FrameCounter) & 0x01);
        W8(Ram::Global_ScreenDisplayRegisterMirror, static_cast<uint8_t>(R8(Ram::Global_ScreenDisplayRegisterMirror) - 1));
    } while (R8(Ram::Global_ScreenDisplayRegisterMirror) != 0);
    W8(Reg::ScreenDisplayRegister, 0x80);
    W8(0x05FC, 0x00);
    W8(0x7E3955, static_cast<uint8_t>(R8(0x7E3955) + 1));
    RunLevelEngine(0x29E01B, R8(0x0414), 0x00, 0x00);  // the swap $0414 names
    W8(0x7E398C, R8(0x0210));
    W8(0x7E398B, R8(0x12));
    W8(0x7E398E, R8(0x0216));
    W8(0x7E398D, R8(0x13));
    W8(0x0713, 0x01);
    W8(0x0612, 0x20);
    if (R8(0x25) == 0) {
        W8(0x23, static_cast<uint8_t>(R8(0x23) - 0x10));
    } else {
        // CODE_29E002.
        W8(0x24, static_cast<uint8_t>(R8(0x24) + 0x10));
    }
    // CODE_29E009: the camera's X back as it was, except into a bonus room.
    if (R8(0x0414) != 0x02) {
        W8(0x0210, R8(0x7E398C));
    }
    return Next::Level_208753;
}

Game::Next Game::ThroneRoom_CODE_208FC2() {
    // CODE_208FC2 ($208FFD; line 1911): the level just loaded is the
    // throne room a boss's wand leads to ($073D,x). Its graphics, Peach's
    // letter, then CODE_29C280 every frame until it sets $14; the fade
    // out, and the next world's map.
    W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
    W8(Ram::Global_CurrentRasterEffect, 0x00);
    W8(0x0728, 0x00);
    W8(0x14, 0x00);
    RunLevelEngine(kDrawPeachLetter, 0x00, 0x00, 0x00);
    W8(0x7E3955, 0x00);
    LoadPalettes_CODE_29C82B(); // JSL CODE_29C794
    W8(Reg::ScreenDisplayRegister, 0x80);
    WriteNmiTimen(0x00);
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Reg::VRAMAddressLo, 0x2800);
    W16(Dma::Parameters(0), 0x1801);
    W16(Dma::Parameters(1), 0x1801);
    W16(Dma::Parameters(2), 0x1801);
    W16(Dma::SourceLo(0), static_cast<uint16_t>(kPeachLetterFont));
    W16(Dma::SourceLo(1), static_cast<uint16_t>(kThroneRoomSprites));
    W16(Dma::SourceLo(2), static_cast<uint16_t>(kBowserTiles));
    W8(Dma::SourceBank(0), static_cast<uint8_t>(kPeachLetterFont >> 16));
    W8(Dma::SourceBank(1), static_cast<uint8_t>(kThroneRoomSprites >> 16));
    W8(Dma::SourceBank(2), static_cast<uint8_t>(kBowserTiles >> 16));
    W16(Dma::SizeLo(0), 0x1000);
    W16(Dma::SizeLo(1), static_cast<uint16_t>(kThroneRoomSpritesEnd - kThroneRoomSprites));
    W16(Dma::SizeLo(2), 0x0800);
    W8(Reg::DMAEnable, 0x01);
    W16(Reg::VRAMAddressLo, 0x6000);
    W8(Reg::DMAEnable, 0x02);
    W16(Reg::VRAMAddressLo, 0x3400);
    W8(Reg::DMAEnable, 0x04);
    RunLevelEngine(0x29E29D, 0x00, 0x00, 0x00);  // the fade in (it waits)
    do {
        // CODE_209053.
        WaitForVBlank_CODE_20801F();
        RunLevelEngine(kProcessThroneRoom, 0x00, 0x00, 0x00);
    } while (R8(0x14) == 0);
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    W8(Ram::Global_MosaicSizeAndBGEnableMirror, 0x03);
    do {
        // CODE_209068: the fade out, with a growing mosaic in world 7.
        WaitForVBlank_CODE_20801F();
        if (R8(Ram::Global_CurrentWorld) == 0x06) {
            W8(Ram::Global_MosaicSizeAndBGEnableMirror,
               static_cast<uint8_t>(R8(Ram::Global_MosaicSizeAndBGEnableMirror) + 0x10));
        }
        W8(Ram::Global_ScreenDisplayRegisterMirror, static_cast<uint8_t>(R8(Ram::Global_ScreenDisplayRegisterMirror) - 1));
    } while (!(R8(Ram::Global_ScreenDisplayRegisterMirror) & 0x80));
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    W8(Ram::Global_MosaicSizeAndBGEnableMirror, 0x00);
    ClearPages_CODE_2097F2(0x06);
    uint8_t x = static_cast<uint8_t>(R8(Ram::Global_TwoPlayerGameFlag) - 1);
    do {
        // CODE_20908F.
        W8(0x073D + x, 0x00);
        W8(0x0713, 0x00);
        W8(0x0722 + x, 0x00);
        W8(0x0724 + x, 0x00);
        --x;
    } while (!(x & 0x80));
    // IndividualPlayerData[p].Score - [0].ReserveSlots: $1F, + $23 for Luigi.
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    uint8_t y = static_cast<uint8_t>(player == 0 ? 0x1F : 0x1F + 0x23);
    for (uint8_t i = 0; i < 3; ++i) {
        // CODE_2090AD.
        W8(IndividualPlayerData::ReserveSlots(0) + y, R8(Ram::Level_Player_CurrentScoreHi + i));
        ++y;
    }
    W8(Ram::Global_CurrentWorld, static_cast<uint8_t>(R8(Ram::Global_CurrentWorld) + 1));
    // Not in the cartridge: Archipelago's access -- on to the next world the
    // file may play. With none open, the next world itself, saved and left
    // for game select (MainFlow, once its map is set up): game select shows
    // it, and plays it once its unlock arrives, instead of the world just
    // beaten, whose last level would have to be played again (a tester's
    // report, 2026-10-03).
    if (!options_.worldAccess.empty()) {
        uint8_t next = R8(Ram::Global_CurrentWorld);
        while (next < 8 && next < options_.worldAccess.size() && !options_.worldAccess[next]) ++next;
        if (next >= 8 || next >= options_.worldAccess.size()) {
            next = R8(Ram::Global_CurrentWorld);
            saveForGameSelect_ = true;
        }
        W8(Ram::Global_CurrentWorld, next);
    }
    // Not in the cartridge: a pack's next map (EnterPackMap), or past the
    // campaign's end the cartridge's next world.
    if (packMap_ >= 0) pendingPackMap_ = NextPackMap();
    return Next::Map_2080B9;
}

// --- the map's 2-player duel (M9) -------------------------------------------------

Game::Next Game::BattleStage_CODE_209473() {
    // CODE_209473 ($2094AE; line 2431): the duel's stage, loaded by
    // CODE_208753 like a level (tileset $12). Its sprite graphics, the first
    // screen, the Hammer Bro encounter's music (held in the backup until the
    // loop's first frame), the palettes and the fade in; then CODE_23E190
    // (the duel, bank $23) a frame at a time until it sets $0014; the fade
    // out; and the players' map places and score swapped unless the winner
    // ($078C - 1) is already the current player. Back at CODE_208F7C with
    // $0713 set, as after a death.
    W8(Ram::Global_MainScreenLayersMirror, 0x15);
    W8(Ram::Global_SubScreenLayersMirror, 0x02);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
    RunLevelEngine(kBattleLoadSpriteGfx, 0x20, 0x00, 0x00);
    LoadColumns_CODE_209C85();
    RunLevelSetup(0x2AB48E, 0x00, 0x00, 0x00);
    W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
    W8(Ram::Global_CurrentRasterEffect, 0x80);
    W8(Ram::Global_MusicRegisterBackup, static_cast<uint8_t>(Def::LevelMusic_HammerBroEncounter));
    LoadPalettes_CODE_29C82B();  // JSL CODE_29C794
    W8(0x7E3955, 0x00);
    RunLevelEngine(kFadeIn_CODE_29E29D, 0x00, 0x00, 0x00);
    WriteNmiTimen(0x80);
    do {
        // CODE_2094AF ($2094EA).
        WaitForVBlank_CODE_20801F();
        const uint8_t backup = R8(Ram::Global_MusicRegisterBackup);
        if (backup != 0) {
            W8(Ram::Global_MusicCh1, backup);
            W8(Ram::Global_MusicRegisterBackup, 0x00);
        }
        // CODE_2094BD.
        ResetSpriteOAM();
        RunLevelEngine(kProcessDuel_CODE_23E190, 0x00, 0x00, 0x00);
    } while (R8(0x0014) == 0);
    FadeOutOfLevel_CODE_29E2B6();
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    WaitForVBlank_CODE_20801F();
    const uint8_t x = static_cast<uint8_t>(R8(0x078C) - 1);
    if (x != R8(Ram::Level_Player_CurrentCharacter)) {
        BattleStageSwap_CODE_2094E6(x);
    }
    // CODE_209571 ($2095AC).
    const uint8_t winner = R8(0x078C);
    W8(0x0713, winner);
    W8(Ram::Level_Player_CurrentCharacter, static_cast<uint8_t>(winner - 1));
    return Next::Level_208F7C;
}

void Game::BattleStageSwap_CODE_2094E6(uint8_t x) {
    // CODE_2094E6 ($209521; line 2477): X is $078C - 1, Y the other player.
    // Y's map position (the five $7E397D-$7E3987 bytes, through DB = $7E)
    // and $0722/$0724 are exchanged with X's -- the Y bytes staged in
    // $00-$06 -- then the current score is reloaded from X's save slot.
    const uint8_t y = static_cast<uint8_t>(x ^ 0x01);
    static constexpr uint32_t kPlaces[5] = {0x7E397D, 0x7E397F, 0x7E3981, 0x7E3985, 0x7E3987};
    W8(0x05, R8(0x0722 + y));
    W8(0x06, R8(0x0724 + y));
    for (uint32_t i = 0; i < 5; ++i) W8(i, R8(kPlaces[i] + y));
    for (uint32_t i = 0; i < 5; ++i) W8(kPlaces[i] + y, R8(kPlaces[i] + x));
    for (uint32_t i = 0; i < 5; ++i) W8(kPlaces[i] + x, R8(i));
    W8(0x0722 + x, R8(0x05));
    W8(0x0724 + x, R8(0x06));
    // IndividualPlayerData[x].Score - [0].ReserveSlots: $1F, + $23 for 1.
    uint8_t s = static_cast<uint8_t>(x == 0x01 ? 0x1F + 0x23 : 0x1F);
    for (uint32_t i = 0; i < 3; ++i) {
        // CODE_209565.
        W8(Ram::Level_Player_CurrentScoreHi + i, R8(IndividualPlayerData::ReserveSlots(0) + s));
        ++s;
    }
}

Game::Next Game::ReturnToMap_CODE_2090BF() {
    // CODE_2090BF ($2090FA; line 2022): back to the map with the level's
    // result -- the score into the player's save slot, a music box's turn
    // used, then either a level cleared (map process 6; the map position
    // becomes the panel's, except after the tileset-7 rooms and tilesets
    // $0F+, which only flag $7FFF03) or the player died ($0713: process 2,
    // a life lost, and at no lives left the game over).
    W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
    W8(Ram::Global_CurrentRasterEffect, 0x00);
    const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
    // IndividualPlayerData[p].Score - [0].ReserveSlots: $1F, + $23 for Luigi.
    uint8_t y = static_cast<uint8_t>(player == 0 ? 0x1F : 0x1F + 0x23);
    for (uint8_t i = 0; i < 3; ++i) {
        W8(IndividualPlayerData::ReserveSlots(0) + y, R8(Ram::Level_Player_CurrentScoreHi + i));
        ++y;
    }
    if (R8(Ram::Overworld_ActiveMusicBoxFlag) != 0) {
        W8(Ram::Overworld_ActiveMusicBoxFlag, static_cast<uint8_t>(R8(Ram::Overworld_ActiveMusicBoxFlag) - 1));
    }
    // CODE_2090EC.
    uint8_t process = 0x06;
    if (R8(0x0713) == 0) {
        const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
        if (tileset >= 0x0F || tileset == 0x07) {
            W8(0x7FFF03, 0x01);  // CODE_209142
        } else {
            const uint8_t x = player;
            W8(0x7E396A, R8(0x7E397D + x));
            W8(0x7E396B, R8(0x7E397F + x));
            W8(0x7E396C, R8(0x7E3981 + x));
            W8(0x7E397D + x, R8(0x7E3975 + x));
            W8(0x7E397F + x, R8(0x7E3977 + x));
            W8(0x7E3981 + x, R8(0x7E3979 + x));
            W8(0x7E3985 + x, R8(0x0722 + x));
            W8(0x7E3987 + x, R8(0x0724 + x));
        }
    } else {
        // CODE_20914A: the player died.
        process = 0x02;
        W8(0x0713, 0x00);
        W8(Ram::NorSprXXX_GiantQuestionMarkBlock_BlockHitFlags, 0x00);
        W8(0x073F + player, 0x01);
        if (R8(0x078C) == 0) {
            const uint8_t lives = static_cast<uint8_t>(R8(Ram::Level_Player_MariosLives + player) - 1);
            W8(Ram::Level_Player_MariosLives + player, lives);
            ++deaths_; // not in the cartridge: DeathLink's count of lives taken
            if (lives & 0x80) {
                return GameOver_CODE_20916F();
            }
        }
    }
    // CODE_209164.
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    W8(Ram::Overworld_CurrentProcess, process);
    if (const std::optional<Smb3MapOverlay::Link> link = std::exchange(linkAfterLevel_, std::nullopt); link && process == 0x06) {
        // Not in the cartridge: a pack map's link through a pipe level, cleared
        // -- on to its map (LevelFromMap_CODE_208691).
        pendingPackMap_ = link->target;
        arrival_ = link->arrival;
        return Next::Map_2080B9;
    }
    return Next::Map_2080E5;
}


// --- the spade panels' rooms (tilesets $0F-$11) ------------------------------------

Game::Next Game::LevelScreenOff_CODE_208F6A() {
    // CODE_208F6A (line 1864): the screen off, the music fading, one frame,
    // then CODE_208F76.
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    WaitForVBlank_CODE_20801F();
    return Next::Level_208F76;
}

Game::Next Game::SlidingPictureGame_CODE_20878C() {
    // CODE_20878C (line 894): the sliding picture spade game. Its setup, the
    // fade in, then $0427 = 2 turns the NMI into the game (VBlank path $40,
    // SMB3_ProcessSlidingPictureSpadeGame_Main), which never releases the
    // wait below: the main code sits in it until the game's exit clears
    // $0427 and the default path lets it go.
    W8(Ram::Global_ScratchRAM00, 0xAE);
    W8(Ram::Global_ScratchRAM01, 0x02);
    FillVram_CODE_20FA1B();
    RunLevelEngine(kLoadSpadeGameGfx, 0x00, 0x00, 0x00);
    RunLevelEngine(0x239D00, 0x00, 0x00, 0x00);
    RunLevelEngine(kDrawSpadeGameSideBorders, 0x00, 0x00, 0x00);
    UploadStripeImageIndex_CODE_2095D5(0x07);
    UploadStripeImageIndex_CODE_2095D5(0x02);
    StatusBarCards_CODE_20F58D();
    StatusBar_CODE_29EAA5();
    DrawPlayerLetterOnStatusBar();
    DrawWorldNumberOnStatusBar();
    UploadStripeImageIndex_CODE_2095D5(0x00);
    W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
    ResetLayerPositions_CODE_20F9EC();
    W8(0x021B, 0x01);
    W8(0x7E3955, 0x00);
    W8(Ram::SlidingPictureGame_CurrentState, 0x00);
    LoadPalettes_CODE_29C82B();  // CODE_29C794
    RunLevelEngine(0x29E29D, 0x00, 0x00, 0x00);  // the fade in (it waits)
    W8(0x0427, 0x02);
    WaitForVBlank_CODE_20801F();
    W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
    return LevelScreenOff_CODE_208F6A();
}

Game::Next Game::CardGame_CODE_2087F7() {
    // CODE_2087F7 (line 935): the N-spade card game -- its graphics, the
    // deal (one init step and one stripe upload at a time until state 3),
    // the status bar, the fade in, then a frame at a time until $14.
    RunLevelEngine(0x20AF6F, 0x00, 0x00, 0x00);
    W8(Ram::CardFlipGame_CursorPosIndex, 0x0E);
    W8(Ram::CardFlipGame_CurrentInitializationState, 0x00);
    W8(Ram::Global_ScratchRAM00, 0xFF);
    W8(Ram::Global_ScratchRAM01, 0x00);
    FillVram_CODE_20FA1B();
    UploadStripeImageIndex_CODE_2095D5(0x0D);
    do {
        // CODE_208811.
        RunLevelEngine(kProcessInitializationOfCardFlipGame, 0x00, 0x00, 0x00);
        UploadStripeImageIndex_CODE_2095D5(R8(0x28));
    } while (R8(Ram::CardFlipGame_CurrentInitializationState) != 0x03);
    UploadStripeImageIndex_CODE_2095D5(0x02);
    StatusBarCards_CODE_20F58D();
    StatusBar_CODE_29EAA5();
    DrawPlayerLetterOnStatusBar();
    DrawWorldNumberOnStatusBar();
    UploadStripeImageIndex_CODE_2095D5(0x00);
    W8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
    ResetLayerPositions_CODE_20F9EC();
    W8(0x021B, 0x01);
    W8(0x7E3955, 0x00);
    LoadPalettes_CODE_29C82B();  // CODE_29C794
    WriteNmiTimen(0x80);
    RunLevelEngine(0x29E29D, 0x00, 0x00, 0x00);  // the fade in (it waits)
    do {
        // CODE_20885B.
        WaitForVBlank_CODE_20801F();
        RunLevelEngine(kProcessCardFlipSpadeGame, 0x00, 0x00, 0x00);
        StatusBar_CODE_29EAA5();
    } while (R8(0x14) == 0);
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_MusicFade));
    FadeOutOfLevel_CODE_29E2B6();
    return LevelScreenOff_CODE_208F6A();
}

Game::Next Game::SpadeIntro_CODE_208BED() {
    // CODE_208BED (line 1398): the spade panel's intro room -- Toad picks
    // the game (SMB3_ProcessSpadeGameIntro_Main and CODE_29E7AA a frame at
    // a time until $14), then either a reload into that game's room
    // (tileset $10 or $11) or back to the map.
    W8(0x0211, 0x00);
    W8(Ram::Global_MainScreenLayersMirror, 0x15);
    W8(0x070E, 0x04);
    W8(0x070F, 0x04);
    W8(0x05E7, 0x50);
    W8(0x05E8, 0xC4);  // the USA arm ($A9 is Japan's)
    W8(0x070B, 0x0B);
    W8(0x070C, 0x35);
    W8(0x97, 0xA0);
    W8(0x95, 0x78);
    W8(0x96, 0x78);
    W8(Ram::SpadeGame_CurrentState, 0x00);
    W8(Ram::CardFlipGame_CursorPosIndex, 0x00);
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::OverworldMusic_Minigame));
    WriteNmiTimen(0x80);  // `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB3_E) == $00`: USA has it
    do {
        // CODE_208C2B.
        WaitForVBlank_CODE_20801F();
        RunLevelEngine(kProcessSpadeGameIntro, 0x00, 0x00, 0x00);
        RunLevelEngine(0x29E7AA, 0x00, 0x00, 0x00);
    } while (R8(0x14) == 0);
    const uint8_t type = R8(Ram::SpadeGame_GameType);
    if (type == 0x04) {
        W8(0x072D, 0x01);
    } else if (type == 0x07) {
        // CODE_208C49: `JSR CODE_2395C1` -- a JSL in intent (the listing's
        // own note), so from bank $20 it runs $2095C1, the middle of
        // CODE_20957E: ROL $07 (the carry is CMP #$07's, set), LDA $45,x
        // with the X CODE_29E7AA left, and at 1 the world-8 stripe ($31).
        const uint8_t v = R8(0x07);
        W8(0x07, static_cast<uint8_t>((v << 1) | 0x01));
        if (R8(static_cast<uint8_t>(0x45 + static_cast<uint8_t>(lastEngineX_))) == 0x01) {
            UploadStripeImageIndex_CODE_2095D5(0x31);
        }
    }
    // CODE_208C50.
    W8(0x02D4, 0x00);
    W8(0x070F, 0x00);
    FadeOutOfLevel_CODE_29E2B6();
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    WaitForVBlank_CODE_20801F();
    WriteNmiTimen(0x00);
    if (R8(0x069A) != 0) {
        uint8_t y = 0x00;
        if (type == 0x01) {
            W8(0x073B, 0x01);
            y = 0x10;
        } else if (type == 0x02) {
            W8(0x073B, 0x02);
            y = 0x11;
        }
        // CODE_208C86.
        W8(Ram::Global_TilesetFromHeader, y);
        W8(Ram::Level_GraphicsAndPaletteSettingFromHeader, y);
        if (y != 0x00) {
            W8(0x7E3955, static_cast<uint8_t>(R8(0x7E3955) + 1));
            // CODE_208C9D: $00-$68 and $75-$FD cleared (the loop skips
            // $69-$74), then $0400-$04CF, and the room loads.
            for (int a = 0xFD; a >= 0; --a) {
                if (a >= 0x69 && a <= 0x74) continue;
                W8(static_cast<uint32_t>(a), 0x00);
            }
            for (int a = 0xCF; a >= 0; --a) W8(0x0400 + static_cast<uint32_t>(a), 0x00);
            return Next::Level_208753;
        }
    }
    // CODE_208CBA.
    W8(0x069A, 0x00);
    return Next::Level_208F76;
}

// --- the plain leaves ----------------------------------------------------------------

void Game::ClearIrisTable_CODE_20966F() {
    // CODE_20966F ($2096AA): $1044-$1060 cleared.
    for (int y = 0x1C; y >= 0; --y) {
        W8(0x1044 + static_cast<uint32_t>(y), 0x00);
    }
}

void Game::UploadMusicBankLevel() {
    // SMB3_UploadMusicBank_Level ($008B47; listing line 101705): LevelMusicBank
    // ($0C8000) through the SPC700's upload handshake, straight from ROM
    // (SMB3_HandleSPCUploads, delegated as in UploadMusicBankOverworld).
    WriteNmiTimen(0x00); // SEI / STZ $4200
    W8(Reg::HDMAEnable, 0x00);
    W8(Reg::APUPort1, 0xFF);
    W8(Ram::Global_ScratchRAM00, static_cast<uint8_t>(kLevelMusicBank));
    W8(Ram::Global_ScratchRAM01, static_cast<uint8_t>(kLevelMusicBank >> 8));
    W8(Ram::Global_ScratchRAM02, static_cast<uint8_t>(kLevelMusicBank >> 16));
    std::vector<uint8_t> stream(kLevelMusicBankSize);
    for (uint32_t i = 0; i < stream.size(); ++i) {
        stream[i] = R8(kLevelMusicBank + i);
    }
    apu_.SongProvider().UploadApuData(stream.data(), stream.size());
    IdleThroughApuUpload();
    W8(Reg::APUPort0, 0x00);
    W8(Reg::APUPort1, 0x00);
    W8(Reg::APUPort2, 0x00);
    W8(Reg::APUPort3, 0x00);
}

void Game::LevelTileAnimations() {
    // SMB3_LevelTileAnimations_Main ($20A07B; listing line 106341): the
    // next of eight $200-byte uploads of the animated tiles set by $0245.
    const uint8_t frame = R8(Ram::Global_AnimatedFGTileAnimationFrameIndex);
    if (frame & 0x80) {
        return;
    }
    if (frame >= 0x08) {
        W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0xFF);
        return;
    }
    const uint8_t x = R8(0x0245);
    W8(0x0242, R8(kDATA_21CA14 + x));
    W8(0x0241, R8(kDATA_21CA19 + x));
    W8(0x0240, R8(kDATA_21CA1E + x));
    const uint8_t y = static_cast<uint8_t>(frame << 1);
    W16(0x02CA, 0x0200);
    W16(0x0240, static_cast<uint16_t>(R16(0x0240) + R16(kDATA_21E925 + y)));
    W16(0x023E, static_cast<uint16_t>(0x2800 + R16(kDATA_21E935 + y)));
    W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, static_cast<uint8_t>(frame + 1));
}

void Game::TankLevelTileAnimations() {
    // SMB3_TankLevelTileAnimations_Main ($20A0C6; listing line 106385): the
    // tank treads, four $400-byte uploads per step.
    const uint8_t frame = R8(Ram::Global_AnimatedFGTileAnimationFrameIndex);
    if (frame & 0x80) {
        return;
    }
    if (frame >= 0x04) {
        W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, 0xFF);
        return;
    }
    const uint8_t x = R8(0x0246);
    W8(0x0242, R8(kDATA_21CA23 + x));
    W8(0x0241, R8(kDATA_21CA26 + x));
    W8(0x0240, R8(kDATA_21CA29 + x));
    const uint8_t y = static_cast<uint8_t>(frame << 2);
    W16(0x02CA, 0x0400);
    W16(0x0240, static_cast<uint16_t>(R16(0x0240) + R16(kDATA_21E925 + y)));
    W16(0x023E, static_cast<uint16_t>(0x2800 + R16(kDATA_21E935 + y)));
    W8(Ram::Global_AnimatedFGTileAnimationFrameIndex, static_cast<uint8_t>(frame + 1));
}

void Game::ScrollColumns_CODE_209D1F() {
    // CODE_209D1F ($209D5A; line 3290): a new column (or, in a vertical
    // level, row) queued for the VBlank when the scroll crosses 8 pixels.
    if (R8(Ram::Level_IsVerticalLevelFlag) != 0) {
        // CODE_209D63.
        const uint8_t row = static_cast<uint8_t>(R8(0x0216) & 0xF8);
        if (row != R8(0x26)) {
            W8(0x26, row);
            RowAddress_CODE_209E43();
            BuildRow_CODE_209E73();
        }
        return;
    }
    // CODE_209D28.
    uint8_t x = R8(0x25);
    const uint8_t column = static_cast<uint8_t>(R8(0x0210) & 0xF8);
    if (column != R8(0x26 + x)) {
        bool build = R8(0x0612) != 0;
        if (!build) {
            const uint8_t fine = static_cast<uint8_t>(R8(0x0210) & 0x07);
            build = x == 0 ? fine >= 0x02 : fine < 0x05;
        }
        if (build) {
            // CODE_209D4C.
            W8(0x26 + x, column);
            x = static_cast<uint8_t>(R8(0x25) ^ 0x01);
            W8(0x26 + x, 0xFF);
            BuildColumn_CODE_209D7A();
        }
    }
    // CODE_209D5A: CODE_209E42 is a lone RTS.
}

void Game::FadeOutOfLevel_CODE_29E2B6() {
    // CODE_29E2B6 ($29E2B6; line 88094): the screen fading out with a
    // growing mosaic, a step every other frame.
    if (R8(0x101E) == 0) {
        // CODE_29E26B -> CODE_29E24A.
        W8(0x101D, 0x04);
        W8(0x101C, 0x04);
        W8(0x101B, static_cast<uint8_t>(R8(0x101B) + 1));
    }
    WriteNmiTimen(0xA0);
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
    W8(Ram::Global_MosaicSizeAndBGEnableMirror, 0x07);
    do {
        do {
            WaitForVBlank_CODE_20801F(); // JSL CODE_20804D
        } while (R8(Ram::Global_FrameCounter) & 0x01);
        if (R8(Ram::Level_Layer2BGFromHeader) == 0x1B && R8(0x078E) != 0) {
            W8(Ram::Global_MosaicSizeAndBGEnableMirror,
               static_cast<uint8_t>(R8(Ram::Global_MosaicSizeAndBGEnableMirror) + 0x10));
        }
        W8(Ram::Global_ScreenDisplayRegisterMirror, static_cast<uint8_t>(R8(Ram::Global_ScreenDisplayRegisterMirror) - 1));
    } while (R8(Ram::Global_ScreenDisplayRegisterMirror) != 0);
    WaitForVBlank_CODE_20801F();
}

void Game::ClearPages_CODE_2097F2(uint8_t pages) {
    // CODE_2097F2 ($20982D; line 2929): pages `pages` down to 0 zeroed
    // through ($00),y -- except page 1, the stack. $00/$01 are the pointer
    // itself, and end as $00/$FF.
    W8(Ram::Global_ScratchRAM01, pages);
    W8(Ram::Global_ScratchRAM00, 0x00);
    do {
        uint8_t y = 0;
        do {
            if (R8(Ram::Global_ScratchRAM01) != 0x01) {
                W8((static_cast<uint32_t>(R8(Ram::Global_ScratchRAM01)) << 8) + R8(Ram::Global_ScratchRAM00) + y, 0x00);
            }
            --y;
        } while (y != 0);
        W8(Ram::Global_ScratchRAM01, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM01) - 1));
    } while (!(R8(Ram::Global_ScratchRAM01) & 0x80));
}

void Game::BufferSpriteListData() {
    // SMB3_BufferSpriteListData_Main ($29EB42; listing line 105406): the
    // level's sprite list into $1ECB..., its first byte, then three-byte
    // entries until an $FF.
    const uint32_t list = R24(Ram::Level_SpriteDataPtrLo);
    uint8_t y = 0;
    W8(Ram::Level_SpriteListData + y, R8(list + y));
    for (;;) {
        ++y;
        const uint8_t a = R8(list + y);
        W8(Ram::Level_SpriteListData + y, a);
        if (a == 0xFF) {
            RandoShuffleSpriteList();
            return;
        }
        ++y;
        W8(Ram::Level_SpriteListData + y, R8(list + y));
        ++y;
        W8(Ram::Level_SpriteListData + y, R8(list + y));
    }
}

void Game::UploadGraphicsFiles() {
    // SMB3_UploadGraphicsFiles_Main ($20AC81; listing line 105900): the
    // level's foreground, background and sprite graphics into VRAM, one
    // $800- or $1000-byte DMA each, picked by the header's graphics setting
    // from the bank-$20 tables (DB = $20 here), then Layer 3's tiles.
    auto dma = [this](uint32_t source, uint16_t size, uint16_t vram) {
        W16(Ram::Global_ScratchRAM0D, static_cast<uint16_t>(source));
        W8(Ram::Global_ScratchRAM0F, static_cast<uint8_t>(source >> 16));
        W16(Ram::Global_ScratchRAM0B, size);
        DmaDataToVram(vram);
    };
    // A graphics setting's entry: a word at `words` + 2 * setting, its bank
    // a byte at `banks` + setting.
    auto entry = [this](uint32_t words, uint32_t banks, uint8_t setting) {
        return (static_cast<uint32_t>(R8(banks + setting)) << 16) | R16(words + 2u * setting);
    };
    const uint8_t g = R8(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    W8(Ram::Global_ScratchRAM00, g);
    dma(entry(0x20A5A1, 0x20A601, g), 0x1000, 0x2000);
    if (g == 0x0F && R8(Ram::Level_Player_CurrentCharacter) != 0) {
        // The spade intro's Luigi: $0D = 0, $0E = the ROM's $32 ($328000).
        W8(Ram::Global_ScratchRAM0D, 0x00);
        W16(0x0E, 0x3280);
        W16(Ram::Global_ScratchRAM0B, 0x0800);
        DmaDataToVram(0x2400);
    }
    // CODE_20ACC7: the animated tiles, or the P-switch's.
    if (R8(Ram::Level_PSwitchTimer) != 0) {
        W8(Ram::Global_ScratchRAM0F, 0x33);
        W16(Ram::Global_ScratchRAM0D, 0xF000);
    } else {
        // CODE_20ACDA: Y is still 2 * the setting here, and the bank
        // table is indexed by the setting.
        W16(Ram::Global_ScratchRAM0D, R16(0x20A631 + 2u * g));
        W8(Ram::Global_ScratchRAM0F, R8(0x20A691 + R8(Ram::Global_ScratchRAM00)));
    }
    W16(Ram::Global_ScratchRAM0B, 0x1000);
    DmaDataToVram(0x2800);
    dma(entry(0x20A6C1, 0x20A721, g), 0x0800, 0x3000);
    // The background's two $800 halves, by the Layer 2 background (the
    // underwater ones by Layer 3 type 6); $0D = 0, $0E-$0F from the table.
    const uint8_t bg = R8(Ram::Level_Layer2BGFromHeader);
    const bool underwater = R8(Ram::Level_Layer3BGFromHeader) == 0x06;
    W8(Ram::Global_ScratchRAM0D, 0x00);
    W16(0x0E, underwater ? 0x3AC0 : R16(0x20A751 + 2u * bg));
    W16(Ram::Global_ScratchRAM0B, 0x0800);
    DmaDataToVram(0x3400);
    W8(Ram::Global_ScratchRAM0D, 0x00);
    W16(0x0E, underwater ? 0x3AC8 : R16(0x20A79D + 2u * bg));
    W16(Ram::Global_ScratchRAM0B, 0x0800);
    DmaDataToVram(0x3800);
    dma(entry(0x20A7E9, 0x20A849, g), 0x0800, 0x3C00);
    dma(entry(0x20A879, 0x20A8D9, g), 0x0800, 0x4000);
    dma(0x32B800, 0x0800, 0x4400); // SMB3_Bank42Graphics_FG_StandardTiles
    if (g == 0x16) {
        // CODE_20A58D: a throne room's sprites, $4000 bytes from
        // SMB3_Bank39Graphics_Sprite_ThroneRoom ($398000) at VRAM $6000
        // (Entry2), then straight on to Layer 3 (BRL CODE_20AEDC).
        dma(0x398000, 0x4000, 0x6000);
        goto CODE_20AEDC;
    }
    // CODE_20ADCA: the sprites.
    dma(0x3FB000, 0x0800, 0x6000); // SMB3_Bank3FGraphics_Sprite_Global1 (Entry2: VRAM $6000)
    dma(entry(0x20A909, 0x20A969, g), 0x0800, 0x6400);
    dma(entry(0x20A999, 0x20A9F9, g), 0x0800, 0x6800);
    dma(entry(0x20AA29, 0x20AA89, g), 0x0800, 0x6C00);
    dma(entry(0x20AAB9, 0x20AB19, g), 0x0800, 0x7000);
    if (g == 0x0A) {
        const uint8_t world = R8(Ram::Global_CurrentWorld);
        dma(entry(0x20AC71, 0x20AC69, world), 0x0800, 0x7400);
    } else {
        dma(entry(0x20AB49, 0x20ABA9, g), 0x0800, 0x7400);
    }
    dma(entry(0x20ABD9, 0x20AC39, g), 0x0800, 0x7800);
    dma(0x3FB800, 0x0800, 0x7C00); // SMB3_Bank3FGraphics_Sprite_Global3
CODE_20AEDC:
    // Layer 3's tiles at VRAM $5800.
    uint16_t source = 0, size = 0;
    switch (R8(Ram::Level_Layer3BGFromHeader)) {
        case 0x02: case 0x05: case 0x07: case 0x08: case 0x0C: case 0x0E:
            source = kLayer3Clouds; size = kLayer3CloudsSize; break;
        case 0x09: case 0x0B: case 0x0F:
            source = kLayer3Pillars; size = kLayer3PillarsSize; break;
        case 0x0A:
            source = kLayer3Cave; size = kLayer3CaveSize; break;
        case 0x03: case 0x04:
            source = kLayer3AirshipClouds; size = kLayer3AirshipCloudsSize; break;
        default: return;
    }
    W16(Reg::VRAMAddressLo, 0x5800);
    W16(Dma::SizeLo(0), size);
    W16(Dma::SourceLo(0), source);
    W8(Dma::SourceBank(0), 0x38);
    W8(Reg::DMAEnable, 0x01);
}

} // namespace Games::SMB3
