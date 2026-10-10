#include "Games/SMBLL/Game.h"

#include "Randomizer/Inventory.h"
#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

// The game-mode state machines: CODE_0D83D8's four modes, the title
// screen and its 1P/2P menu, and CODE_0FF784's RAM wipe. Line numbers
// are SMBLL/Routine_Macros_SMBLL.asm's.
//
// Seeded from Source/Games/SMB1/GameModes.cpp per docs/SMBLL_PORT_PLAN.md
// 6.1 and edited against `align.py --file GameModes.cpp`. The dispatcher
// and CODE_0D84B6 score *identical* to SMB1's; the title screen's three
// live states do not, and each delta is marked below.

namespace Games::SMBLL {

namespace {

constexpr uint8_t kScreenDisplay_ForceBlank = 0x80;

// DATA_0D9CF0: the initial RAM_Level_SpriteOAMIndexTable (29 of its 33
// bytes are copied). Byte-checked against rom/ at file offset 0x69CF0,
// which also re-confirms the shift map's "bank $0D is unshifted". The
// bytes are identical to SMB1's DATA_039D70.
constexpr uint8_t kInitialSpriteOAMIndexTable[33] = {
    0xD0, 0x00, 0x18, 0x30, 0x48, 0x60, 0x78, 0x90, 0xA8, 0xC0, 0xD8, 0xD8, 0xB0, 0xC0, 0x40, 0x44,
    0x48, 0x50, 0x54, 0x60, 0x68, 0x70, 0x78, 0x80, 0x88, 0x00, 0x08, 0x10, 0x18, 0x18, 0xFF, 0x23,
    0x58,
};


// The six small tables CODE_0D8DBF indexes, all in unshifted bank $0D and
// all byte-checked against rom/ on 2026-09-21. DATA_0D8D8E is the block
// shiftmap.py could not place: it is LUIGI (tiles $15 $1E $12 $10 $12,
// property $20 interleaved), which is why a ten-byte signature matched
// ten places across the cart.
constexpr uint8_t kTextStringOffsetLo[10] = {0x00, 0x37, 0x6E, 0x6E, 0xA5, 0xC1, 0xE6, 0xE6, 0x65, 0x65};
constexpr uint8_t kTextStringOffsetHi[10] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1};
constexpr uint8_t kNameTilesUpper[10] = {0xE5, 0x19, 0xE6, 0x19, 0xE7, 0x19, 0xE8, 0x19, 0xE9, 0x19}; // DATA_0D8D7A
constexpr uint8_t kNameTilesLower[10] = {0xF5, 0x19, 0xF6, 0x19, 0xF7, 0x19, 0xF8, 0x19, 0xF9, 0x19}; // DATA_0D8D84
constexpr uint8_t kNameTilesLuigi[10] = {0x15, 0x20, 0x1E, 0x20, 0x12, 0x20, 0x10, 0x20, 0x12, 0x20}; // DATA_0D8D8E
constexpr uint8_t kGameOverStripeTail[11] = {0x02, 0x03, 0x04, 0x01, 0x06, 0x07, 0x08, 0x05, 0x0B, 0x0C, 0x0D}; // DATA_0D8D98


// DATA_0D981F (USA arm) -- four bytes per entry, six entries: the stripe's
// VRAM low byte, its flags, its digit count, and a pad. Byte-checked
// against rom/ at $0D981F.
constexpr uint8_t kScoreStripeHeaders[6][4] = {
    {0xEF, 0x00, 0x06, 0x00}, {0x62, 0x00, 0x06, 0x00}, {0x62, 0x00, 0x06, 0x00},
    {0x6D, 0x00, 0x02, 0x00}, {0x6D, 0x00, 0x02, 0x00}, {0x7A, 0x00, 0x03, 0x00},
};
// DATA_0D9837 (USA arm), byte-checked at $0D9837. **This differs from
// SMB1's {$06,$0C,$12,$18,$1E,$24} at indices 2 and 4**: SMB1's entries
// there address the second player's digit runs, and SMBLL's share the
// first player's -- the same absence of two-player mirrors that shapes
// CODE_0D96A8 and CODE_0D8A56.
constexpr uint8_t kScoreDigitEnds[6] = {0x06, 0x0C, 0x0C, 0x18, 0x18, 0x24};
// DATA_0DBAFD. SMB1 indexes its equivalent by $0EC3; SMBLL's CODE_0DBB2D
// reads it unindexed, so only the first byte is ever used here.
constexpr uint8_t kScoreStripeForCharacter[2] = {0x02, 0x13};
constexpr uint16_t kRAM_DigitRun = 0x07C8;

// DATA_0E9264: the bonus room's palette row for a Luigi game.
// Byte-checked against rom/ at $0E9264.
// The three title-screen routines with **no SMB1 counterpart at all**,
// and their tables. All three are in bank $0F's -$51 region.
//
// DATA_0FFB7A / DATA_0FFB82 / DATA_0FFB8A / DATA_0FFB92 (USA $0FFB29):
// four colours each, cycled into palette mirror $CC/$CE/$D0/$DA on the
// title screen's menu options. Inside SMBLL_StripeImages, so they are
// read at their addresses rather than transcribed.
constexpr uint32_t kROM_MenuOptionColors[4] = {0x0FFB29, 0x0FFB31, 0x0FFB39, 0x0FFB41};
constexpr uint16_t kRAM_MenuOptionPalette[4] = {0x00CC, 0x00CE, 0x00D0, 0x00DA};

// DATA_0FF73D / DATA_0FF74D (USA $0FF6EC / $0FF6FC): the attract demo's
// canned controller script -- a button value per entry and the number of
// frames to hold it. Also inside SMBLL_StripeImages, and read from ROM
// on purpose: entry $11's hold is $FF, and the value fetch for it runs
// one byte past DATA_0FF73D's sixteen into DATA_0FF74D's first, which a
// C++ array would not reproduce.
constexpr uint32_t kROM_DemoScriptButtons = 0x0FF6EC; // indexed X-1
constexpr uint32_t kROM_DemoScriptLengths = 0x0FF6FC;

// SMBLL_TitleScreenMenuCursorStripeImage (USA $0FF30A, byte-checked
// against rom/). Thirteen bytes: the $000C stripe index, one vertical
// three-word entry at VRAM $024C, and the $FF terminator. **This is the
// `else` arm** -- the `!ROM_SMBLL_U|!ROM_SMBLL_E|!ROM_SMBLL_J` arm above
// it is a different, longer image. Not inside any manifest entry (it
// sits below SMBLL_StripeImagePointers), hence transcribed.
constexpr uint8_t kMenuCursorStripeImage[13] = {
    0x0C, 0x00, 0x02, 0x4C, 0x80, 0x05, 0x2E, 0x12, 0x24, 0x10, 0x24, 0x10, 0xFF,
};

constexpr uint16_t kLuigiBonusRoomPalette[16] = {
    0x772F, 0x7FFF, 0x14A5, 0x57F0, 0x0340, 0x0200, 0x46BF, 0x365D,
    0x25BB, 0x04EF, 0x0D73, 0x4F7F, 0x7F0F, 0x4E06, 0x001E, 0x0012,
};

} // namespace

// ---------------------------------------------------------------------------
// CODE_0D83D8 -- identical to SMB1_ProcessGameMode.
// ---------------------------------------------------------------------------

void Game::ProcessGameMode() {
    switch (gameMode_) {
        case 0: GameMode00_TitleScreen(); break;
        case 1: GameMode01_Level(); break;
        case 2: GameMode02_Cutscene(); break;
        case 3: GameMode03_GameOverScreen(); break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
// Title screen: CODE_0D84B6 -> DATA_0D84D5. The dispatcher is identical
// to SMB1's; only the four state routines it points at differ.
// ---------------------------------------------------------------------------

void Game::GameMode00_TitleScreen() {
    // Not in the cartridge: a detour's start (Foreign.cpp), once the title's
    // own load is done.
    if (foreignPending_ && currentState_ >= 2) {
        FinishForeignStart();
        return;
    }
    switch (currentState_) {
        case 0: TitleScreen_State00_Initialize(); break;
        case 1: LevelLoader(); break;                    // CODE_0D89BD, identical
        case 2: TitleScreen_State02_StartTitleMusic(); break;
        case 3: TitleScreen_State03_Menu(); break;
        default: break;
    }
    // SMAS arm: while the shell's attract demo runs every sound request
    // is dropped; otherwise only the music request is, because state 2
    // writes the title music to the port directly.
    if (bus_.Read8(kSRAM_RunningDemoFlag) != 0) {
        soundCh1_ = 0;
        soundCh2_ = 0;
        musicCh1_ = 0;
        soundCh3_ = 0;
        return;
    }
    musicCh1_ = 0;
}

void Game::GameMode01_Level() {
    // CODE_0DAB70 -> DATA_0DAB78. Four states, and unlike the title
    // screen's dispatcher there is no tail: the level mode does not zero
    // the music request every frame, which is what lets CODE_0FD8F6's
    // choice survive the frame it is made in.
    switch (currentState_) {
        case 0: Level_State00_InitializeLevelPreview(); break; // CODE_0D9D90
        case 1: LevelLoader(); break;                          // CODE_0D89BD
        case 2: Level_State02_EnterLevel(); break;             // CODE_0D9E5A
        case 3: Level_State03_Gameplay(); break;               // CODE_0DAB99 -- M2
        default: break;
    }
}

void Game::TitleScreen_State00_Initialize() {
    // CODE_0D9D11. Against SMB1's CODE_039D91 the only differences the
    // aligner reports are addressing modes -- `STA.l $001102/$001103`
    // for the same PaletteMirror[$81] word, `STA.w $1702/$1703` for the
    // same stripe table, and JSR->JSL on the two wipes. The behaviour is
    // SMB1's.
    screenDisplayRegisterMirror_ = kScreenDisplay_ForceBlank;
    bus_.Write16(kPaletteMirror + 0x81 * 2, 0x7FFF);
    ++updateEntirePaletteFlag_;
    bus_.Write16(kStripeImageUploadTable, 0xFFFF);
    bgModeAndTileSizeSettingMirror_ = 0x09;
    mainScreenLayersMirror_ = 0x10;
    // $120A lives in bus WRAM in this module, not in a member: that is
    // where CODE_0E8000 writes it and where the VBlank's register flush
    // reads it from. (The $1204-$120A window/colour-math mirrors are all
    // bus-side here; only $1200/$1201/$1203/$120B-$120D are members.)
    bus_.Write8(0x120A, 0x20);
    fixedColorDataMirror_ = {0x20, 0x40, 0x80};
    // Wipe nearly everything ($FE) unless the top score is a valid set of
    // digits and the RAM-initialised marker is in place, in which case
    // only up to $C7 per page (keeping the score/timer digit buffers).
    uint8_t upTo = 0xFE;
    bool scoreValid = true;
    for (int x = 5; x >= 0; --x) {
        if (topScoreDigits_[static_cast<size_t>(x)] >= 0x0A) {
            scoreValid = false;
            break;
        }
    }
    if (scoreValid && unknownRAM07FF_ == 0xA5) {
        upTo = 0xC7;
    }
    ClearRAMPages(upTo);
    unknownRAM07FF_ = 0xA5;
    randomBytes_[0] = 0xA5;
    unknownRAM0EF6_ = 0;
    layer1QueuePendingFlag_ = 0;
    unknownRAM0EF7_ = 0;
    unknownRAM0EF8_ = 0;
    ClearRAMPages(0x6F); // zeroes CurrentWorld/Level: the title always shows 1-1
    timers0788_[0x2A] = 0x18; // $07B2, the wait before the demo starts
    LoadLevelID();
    Level_State00_InitializeLevelPreview();
    fadeDirection_ = 0;
}

void Game::TitleScreen_State02_StartTitleMusic() {
    // CODE_0D9E3F. Two deltas from SMB1's CODE_039EBA: the title music
    // is **$15**, not $14, and SMBLL does not write $077F.
    if (bus_.Read8(0x2142) != kLevelMusic_SMBLLTitleScreen) {
        CheckWhichControllersArePluggedIn();
        bus_.Write8(0x2142, kLevelMusic_SMBLLTitleScreen);
    }
    unknownRAM0757_ = 0x01;
    playerCurrentSize_ = 0x01;
    freeMovementDebugFlag_ = 0;
    Level_State02_EnterLevel();
}

void Game::TitleScreen_ResetTopScore() {
    // CODE_0D8524: A+L+R held with B resets the high score. SMBLL's own
    // digits live at $701FE8, not SMB1's $701FE0.
    for (uint32_t x = 0; x < 6; ++x) {
        bus_.Write8(kSRAM_SMBLL_TopScoreDigits + x, 0x00);
        topScoreDigits_[x] = 0;
    }
    soundCh1_ = kSound0060_EchoSpinJumpKill;
    TitleScreen_RestartTitle();
}

void Game::TitleScreen_RestartTitle() {
    // CODE_0D85EC: back to state 0 behind a fade-out.
    gameMode_ = 0;
    currentState_ = 0;
    copyOfDisableSpriteOAMResetFlag_ = 0;
    fadeDirection_ = 0x01;
    ++unknownRAM0774_;
}

void Game::TitleScreen_StartGame() {
    // CODE_0D85FE, reached by `JMP` from the Start branch below with
    // A = $00. `LDY $07B2 / BEQ` restarts the title if the demo timer has
    // already run out; the `ASL / BCC` world-9 arm after it is therefore
    // unreachable in the SMAS build (A is always zero here), but it is
    // translated because nothing in the routine forbids another caller.
    if (timers0788_[0x2A] == 0) {
        TitleScreen_RestartTitle();
        return;
    }
    if (startGameCarry_) {
        SetCurrentWorld(0x09); // CODE_0D8663
    }
    soundCh3_ = kSound0063_Correct;
    // (The standalone build's file-select/erase-menu branches are the
    // `!= $00` arm and do not exist here.)
    CampaignStart(); // not in the cartridge: a pack's campaign, from the file's place (Campaign.cpp)
    unknownRAM0E67_ = 0x01;
    unknownRAM0BA5_ = 0x01; // SMB1 has no counterpart for this one
    UploadPlayerPose();     // JSR CODE_0DF700
    LoadLevelID();          // JSL CODE_0EC34C
    ++canFindHidden1upFlag_;
    ++unknownRAM0764_;
    ++unknownRAM0757_;
    ++gameMode_;
    useHardModeEnemyBehaviorFlag_ = hardModeActiveFlag_; // $07FB -> $076A (LoadLevelID's campaign level set both)
    currentState_ = 0;
    timers0788_[0x2A] = 0;
    unknownRAM07DA_.fill(0);
    scratch00E4_ = 0;
    // SMBLL splits **only** the coin count here. SMB1 also splits $06BB
    // into $07E4/$07E5; CODE_0D8639's tail has no second pair.
    unknownRAM07DA_[5] = SplitByTens(playerCurrentCoinCount_); // $07DF
    unknownRAM07DA_[4] = scratch00E4_;                         // $07DE
    unknownRAM0E1A_ = 0x01;
}

void Game::TitleScreen_State03_Menu() {
    // CODE_0D84DD (similarity 0.56 against SMB1's CODE_0386B4 -- the
    // most rewritten routine in this file). The SMAS arms throughout.
    //
    // SMB1 reads a *pair* of controllers here and ORs them; SMBLL reads
    // the one controller's two halves, so every `ORA $0FF7`-style
    // instruction in SMB1's version is simply absent. See Game.h's note
    // on the mirrors.
    if (controllerHold1_[0] & 0x10) { // Start
        // The Start branch: SMBLL does a great deal SMB1 does not.
        const uint8_t menuIndex = menuSelectionIndex077A_;
        unknownRAM0EC2_ = menuIndex;
        currentCharacter_ = menuIndex;
        menuSelectionIndex077A_ = 0;
        unknownRAM0F08_ = 0;
        unknownRAM0F09_ = 0;
        hardModeActiveFlag_ = 0;
        currentWorld_ = bus_.Read8(kSRAM_InitialSelectedWorld);
        currentLevel_ = bus_.Read8(kSRAM_InitialSelectedLevel);
        currentLevelNumberDisplay_ = unknownRAM0E24_; // $0E24 -> $075C
        LoadSaveBufferIntoPlayerRAM(); // JSL CODE_0FD051
        // Worlds 9 and A-D start in hard mode. SMB1 has no equivalent --
        // it has eight worlds.
        if (currentWorld_ >= 0x09) {
            ++hardModeActiveFlag_;
        }
        bus_.Write8(kDisplayTitleScreenMenuOptionsIndex, 0x00);
        startGameCarry_ = false; // A = $00 at the JMP, so the ASL clears carry
        TitleScreen_StartGame();
        return;
    }

    // CODE_0D8558
    UpdateTitleScreenMenuOptions(); // JSL CODE_0FFB9A

    bool skipToEngine = false;
    if (bus_.Read8(kSRAM_RunningDemoFlag) != 0) {
        skipToEngine = true; // BNE CODE_0D8582
    }

    if (!skipToEngine) {
        // A + L + R on the $4218 half with B on the $4219 half.
        if (controllerHold2_[0] == 0xB0 && controllerHold1_[0] == 0x80) {
            TitleScreen_ResetTopScore(); // CODE_0D8524
            return;
        }
        // CODE_0D8570: a negative menu-options index keeps the timer.
        if (!(bus_.Read8(kDisplayTitleScreenMenuOptionsIndex) & 0x80)) {
            timers0788_[0x2A] = 0x40; // else arm; the PAL build uses $38
        }
        // CODE_0D857B
        if (controllerPress1_[0] & 0x2C) { // Up | Down | Select
            MenuCursorStep();
            return;
        }
    }

    // CODE_0D8582
    if (timers0788_[0x2A] != 0) {
        controllerHold1_[0] = 0; // CODE_0D85CF
        RunTitleScreenEngine();
        return;
    }
    if (AdvanceAttractDemo()) { // JSL CODE_0FF760, BCS -> restart
        TitleScreen_RestartTitle();
        return;
    }
    RunTitleScreenEngine(); // BCC CODE_0D85D2
}

void Game::MenuCursorStep() {
    // CODE_0D858F, the else (SMAS) arm. Reached only with the demo timer
    // still running and a direction or Select newly pressed.
    if (timers0788_[0x2A] == 0) {
        TitleScreen_RestartTitle();
        return;
    }
    timers0788_[0x2A] = 0x18;
    // `LDA $0009 / AND #$FE / STA $0009`: the frame counter's low bit is
    // cleared so the cursor's blink phase restarts. SMB1 has no such
    // instruction here.
    frameCounter_ = static_cast<uint8_t>(frameCounter_ & 0xFE);
    if (bus_.Read8(kSRAM_RunningDemoFlag) != 0) {
        controllerHold1_[0] = 0; // BNE CODE_0D85CF
        RunTitleScreenEngine();
        return;
    }
    const uint8_t press = controllerPress1_[0];
    bool changed = false;
    uint8_t wanted = menuSelectionIndex077A_;
    if (press & 0x20) { // Select toggles
        wanted = static_cast<uint8_t>(menuSelectionIndex077A_ ^ 0x01);
        changed = true;
    } else {
        // `BIT #$20` left A untouched, so this still tests $0FF6.
        uint8_t updown = static_cast<uint8_t>(press & 0x0C);
        if (updown != 0) {
            // Up ($08) -> 0, Down ($04) -> 1.
            wanted = static_cast<uint8_t>((updown ^ 0x08) >> 3);
            changed = wanted != menuSelectionIndex077A_;
        }
    }
    if (changed) {
        menuSelectionIndex077A_ = wanted;
        soundCh3_ = kSound0063_Coin;
    }
    // CODE_0D85CB: the SMAS arm always redraws the cursor.
    BufferTitleScreenMenuCursor(); // JSL CODE_0FF368
    controllerHold1_[0] = 0;       // CODE_0D85CF
    RunTitleScreenEngine();
}

void Game::RunTitleScreenEngine() {
    // CODE_0D85D2's tail: run the level engine behind the menu, keeping
    // whatever sound the menu just requested and dropping the engine's.
    const uint8_t pendingSound3 = soundCh3_;
    TitleScreenLevelEngineEntry(); // JSR CODE_0DAB80
    soundCh1_ = 0;
    soundCh2_ = 0;
    soundCh3_ = pendingSound3;
    // `LDA $0F / CMP #$06`: once the level engine reaches state 6 the
    // title screen clears $0EC8.
    // Then it falls straight into CODE_0D85EC and restarts the title (the
    // port stopped at the STZ until 2026-09-24).
    if (playerCurrentState_ == 0x06) {
        unknownRAM0EC8_ = 0;
        TitleScreen_RestartTitle(); // CODE_0D85EC
    }
}

// ---------------------------------------------------------------------------
// Level mode: the preview, the fade in, and the shared loader.
// ---------------------------------------------------------------------------

uint8_t Game::ComputeRightEdgeScreen() {
    // CODE_0DAD3E, identical to SMB1's CODE_03AF0F: $071D = $071C - 1
    // (with borrow), $071B = $071A + carry; returns $071B.
    uint16_t sum = static_cast<uint16_t>(unknownRAM071C_ + 0xFF);
    unknownRAM071D_ = static_cast<uint8_t>(sum & 0xFF);
    unknownRAM071B_ = static_cast<uint8_t>(layer1XPosHi_ + (sum >> 8));
    return unknownRAM071B_;
}

void Game::Level_State00_InitializeLevelPreview() {
    if (gameMode_ == 0x01) levelIntro_ = true; // not in the cartridge: the level's intro (AP2 2c), even another game's
    if (gameMode_ == 0x01 && HostForeignLevel()) return; // not in the cartridge: another game's level (Foreign.cpp)
    if (gameMode_ == 0x01) RandoCharacterAtLevelStart(); // and the slot's character (Randomizer.cpp)
    // CODE_0D9D90. Four real deltas from SMB1's counterpart, all of them
    // about SMBLL having thirteen worlds instead of eight:
    //  - the out-of-range world bound is $0D, not $08;
    //  - the "late stage" test reads $07FB (hard mode active) where SMB1
    //    reads $076A (the per-level copy);
    //  - late stage starts at world 3 level 3 (4-4) where SMB1's starts
    //    at world 4 level 2 (5-3);
    //  - the two $00DB area numbers that suppress the music fade are $07
    //    and $41, not $21 and $02.
    if (currentWorld_ >= 0x0D) {
        LoadLevelID();
    }
    ClearRAMPages(0x4B);
    for (size_t x = 0; x <= 0x29; ++x) {
        timers0788_[x] = 0;
    }
    uint8_t screen = currentStartingScreen_;
    if (triggeredScreenExitFlag_ != 0) {
        screen = sublevelStartingScreen_;
    }
    layer1XPosHi_ = screen;
    unknownRAM0725_ = screen;
    unknownRAM0728_ = screen;
    // XBA / AND #$FF00: the screen number becomes the high byte of the
    // 16-bit Layer 1 position; Layers 2 and 3 scroll at 1/2 and 1/4.
    uint16_t position = static_cast<uint16_t>(screen << 8);
    scratch0042_ = position;
    layer2XPosLo_ = static_cast<uint8_t>((position >> 1) & 0xFF);
    layer2XPosHi_ = static_cast<uint8_t>((position >> 1) >> 8);
    layer3XPosLo_ = static_cast<uint8_t>((position >> 2) & 0xFF);
    layer3XPosHi_ = static_cast<uint8_t>((position >> 2) >> 8);
    uint8_t a = ComputeRightEdgeScreen();
    unknownRAM0720_ = (a & 0x01) ? 0x04 : 0x00;
    unknownRAM0721_ = 0;
    // `AND #$01 / ... / ASL x4 / STA $06A0`: only the low bit is shifted
    // in, so $06A0 is $00 or $10 (until 2026-09-24 the whole screen
    // number, which put an even start screen >= 2 in the wrong half).
    unknownRAM06A0_ = static_cast<uint8_t>((a & 0x01) << 4);
    unknownRAM1300_.fill(0xFF);
    unknownRAM071E_ = 0x0B;
    LoadLevelHeader();
    bool lateStage = false;
    if (hardModeActiveFlag_ != 0) {
        lateStage = true;
    } else if (currentWorld_ >= 3) {
        lateStage = (currentWorld_ != 3) || (currentLevelNumberDisplay_ >= 3);
    }
    if (lateStage) {
        ++useLateStageSpriteBehaviorFlag_;
    }
    if (currentStartingScreen_ != 0) {
        levelEntrancePositionIndex_ = 0x02;
    }
    if (unknownRAM00DB_ != 0x07 && unknownRAM00DB_ != 0x41) {
        musicCh1_ = kLevelMusic_MusicFade;
    }
    fadeDirection_ = 0x01;
    ++currentState_;
}

void Game::Level_State02_EnterLevel() {
    GuestForget(); // not in the cartridge: a new level's guests are its own
    // CODE_0D9E5A. Against SMB1's CODE_039ED8: SMBLL **turns the wind
    // off** on entering a level (`TSB $1601` with
    // Define_SMAS_Sound0061_TurnOffWind), zeroes $0F04/$0F02, stores
    // $071A's low bit straight into $0F05 instead of rotating it through
    // bit 0 of $0778, and calls only CODE_0DA04E where SMB1 calls two
    // routines.
    fadeDirection_ = 0x02;
    soundCh2_ = static_cast<uint8_t>(soundCh2_ | kSound0061_TurnOffWind);
    screenDisplayRegisterMirror_ = 0;
    unknownRAM0774_ = 0;
    unknownRAM0F04_ = 0;
    unknownRAM0F02_ = 0;
    WipeWRAM(0x0300, 0x03FF);
    unknownRAM0759_ = 0;
    unknownRAM0769_ = 0;
    unknownRAM0728_ = 0;
    unknownRAM03A0_ = 0xFF;
    bus_.Write8(kStripeImageUploadTable, 0xFF);
    unknownRAM0F05_ = static_cast<uint8_t>(layer1XPosHi_ & 0x01);
    bus_.Write8(0x000B43, 0x38);
    bus_.Write8(0x000B42, 0x48);
    bus_.Write8(0x000B41, 0x58);
    for (uint32_t x = 0; x <= 0x1C; ++x) {
        bus_.Write8(kSpriteOAMIndexTable + x, kInitialSpriteOAMIndexTable[x]);
    }
    unknownRAM06C9_ = 0xFF; // JSR CODE_0DA04E
    ++copyOfDisableSpriteOAMResetFlag_;
    // Not in the cartridge (Options::pendingStar): the counted box's Starman,
    // taken as the level is entered and given as play begins, as a detour's
    // ForeignStart::star is.
    if (options_.pendingStar) {
        options_.pendingStar = false;
        foreignStar_ = true;
        startEffectsUsed_.push_back(Randomizer::InventoryPendingKind(1, Randomizer::kInventoryStarman));
    }
    ++currentState_;
}

void Game::Level_State03_Gameplay() {
    if (foreignStar_ && playerCurrentState_ == 0x08) ForeignStarAtStart(); // not in the cartridge (Foreign.cpp)
    ApplyControllerTypeRemap(); // JSL CODE_0FD000
    Gameplay();                 // CODE_0DAB99
}

void Game::LoadSaveBufferIntoPlayerRAM() {
    // Not in the cartridge: a game has started, so the randomizer may act
    // from here on, both players in their slots.
    randoArmed_ = true;
    rando_ = {};
    // CODE_0FD051: the shell's $7FFB00 save chunk into player RAM, then
    // the top score. **$0F03 picks a different routine entirely**, not an
    // early exit: CODE_0FD096 starts a fresh game from the game-select
    // screen's own world and level instead of from a save.
    //
    // Two deltas from SMB1's CODE_05C95B: SMBLL stops at +4, and that
    // byte is the world-9 unlock flag where SMB1's is the other player's
    // life count -- SMBLL has no +5 hard-mode byte here.
    if (unknownRAM0F03_ != 0) {
        // CODE_0FD096
        currentLevel_ = bus_.Read8(kSRAM_InitialSelectedLevel);
        currentLevelNumberDisplay_ = unknownRAM0E24_;
        playerCurrentLifeCount_ = 0x02;
        playerCurrentCoinCount_ = 0;
        noWorld9Flag_ = 0;
        for (uint32_t i = 0; i < 6; ++i) { // CODE_0FD0B1
            WriteRam(static_cast<uint16_t>(0x07CE + i), 0x00);
        }
        return;
    }
    const uint8_t world = bus_.Read8(kSaveBuffer + 0);
    currentWorld_ = world;
    otherPlayersWorld_ = world;
    const uint8_t levelDisplay = bus_.Read8(kSaveBuffer + 1);
    currentLevelNumberDisplay_ = levelDisplay;
    otherPlayersLevelNumberDisplay_ = levelDisplay;
    uint8_t sublevel = bus_.Read8(kSaveBuffer + 2);
    if (sublevel & 0x80) {
        ++sublevel; // CODE_0FD071
    }
    currentLevel_ = sublevel;
    otherPlayersLevel_ = sublevel;
    playerCurrentLifeCount_ = bus_.Read8(kSaveBuffer + 3);
    noWorld9Flag_ = bus_.Read8(kSaveBuffer + 4);
    CopyTopScoreFromSRAM(); // falls through into CODE_0FD085
}

void Game::CopyTopScoreFromSRAM() {
    // CODE_0FD085. SMBLL's own six digits at $701FE8, not SMB1's $701FE0.
    for (uint32_t i = 0; i < 6; ++i) {
        topScoreDigits_[i] = bus_.Read8(kSRAM_SMBLL_TopScoreDigits + i);
    }
}

void Game::CheckWhichControllersArePluggedIn() {
    // SMAS_CheckWhichControllersArePluggedIn ("Note: Call to SMAS
    // function"), duplicated the way SMB1's port duplicates it: the flags
    // double as the $4218-relative port offset each player polls (0 or
    // 2). Soup::Input doesn't model $4016/$4017 reads, so the bus's open
    // value gives "port 1 plugged in, port 2 not".
    const uint8_t port1 = static_cast<uint8_t>(((bus_.Read8(0x4016) & 0x01) ^ 0x01) << 1);
    bus_.Write8(kSRAM_Controller1PluggedInFlag, port1);
    const uint8_t port2 = static_cast<uint8_t>((bus_.Read8(0x4017) & 0x01) << 1);
    bus_.Write8(kSRAM_Controller2PluggedInFlag, port2);
}

void Game::UpdateTitleScreenMenuOptions() {
    // CODE_0FFB9A. **No SMB1 counterpart**: SMB1's title screen has no
    // menu to animate. Four colours out of four parallel tables, picked
    // by bits 3-4 of the frame counter, so the options cycle through four
    // shades every 32 frames.
    const uint32_t x = static_cast<uint32_t>(frameCounter_ & 0x18) >> 2;
    for (int i = 0; i < 4; ++i) {
        bus_.Write16(kPaletteMirror + kRAM_MenuOptionPalette[i],
                     bus_.Read16(kROM_MenuOptionColors[i] + x));
    }
    ++updateEntirePaletteFlag_;
}

void Game::BufferTitleScreenMenuCursor() {
    // CODE_0FF368. **No SMB1 counterpart.** Copies the cursor's whole
    // stripe image over $1700 -- index word included, so the index is set
    // to $000C by the copy rather than by an add -- then, when the menu
    // is on LUIGI GAME, swaps the cursor tile from the entry's first word
    // to its third.
    //
    // The `LDY #End-Start` / `DEY / BPL` loop runs Y from $0C down to 0,
    // so it copies thirteen bytes: the image *and* its terminator.
    for (int y = 12; y >= 0; --y) {
        bus_.Write8(kStripeImageUploadIndex + y, kMenuCursorStripeImage[y]);
    }
    if (menuSelectionIndex077A_ == 0) {
        return; // BEQ CODE_0FF38F
    }
    // $1706/$1707 are the entry's first data word and $170A/$170B its
    // third. **This is the `else` arm**; the other one indexes by $077A
    // and decrements the index word twice instead.
    bus_.Write8(kStripeImageUploadTable + 0x04, 0x24); // blank
    bus_.Write8(kStripeImageUploadTable + 0x05, 0x10);
    bus_.Write8(kStripeImageUploadTable + 0x08, 0x2E); // the cursor, two rows down
    bus_.Write8(kStripeImageUploadTable + 0x09, 0x12);
}

bool Game::AdvanceAttractDemo() {
    // CODE_0FF760. **No SMB1 counterpart** -- SMB1's own canned demo
    // script is CODE_038883, and this is SMBLL's, driving the one
    // controller's $0FF4 half. Returns the carry: set means the script
    // ran out and the title restarts.
    uint8_t x = attractDemoScriptIndex_;
    if (attractDemoHoldCounter_ == 0) {
        ++x;
        attractDemoScriptIndex_ = x;
        attractDemoHoldCounter_ = bus_.Read8(kROM_DemoScriptLengths + x);
        if (attractDemoHoldCounter_ == 0) {
            return true; // SEC survives to the RTL
        }
    }
    // CODE_0FF778
    controllerHold1_[0] = bus_.Read8(kROM_DemoScriptButtons + x - 1);
    --attractDemoHoldCounter_;
    return false; // CLC
}

void Game::UpdateTopScore() {
    // CODE_0D98F2: once a frame, if the score has passed the top score,
    // the top score becomes the score. The compare is a six-digit SBC
    // chain from the ones digit up; only its final carry matters.
    //
    // **SMBLL has no per-character base**, where SMB1's CODE_05EE8B
    // offsets the score digits by 6 for Luigi: the direct page is set to
    // $0700 and both loops read `$07CE,x` flat. ReadRam/WriteRam rather
    // than bus_, because $07C8-$07CD are topScoreDigits_ and $07CE on is
    // bus-resident -- the split the RAM map exists to hide.
    constexpr uint16_t kRAM_ScoreDigits = 0x07CE;
    bool carry = true;
    for (int digit = 5; digit >= 0; --digit) {
        uint8_t score = ReadRam(static_cast<uint16_t>(kRAM_ScoreDigits + digit));
        SubWithBorrow(score, topScoreDigits_[digit], carry);
    }
    if (!carry) {
        return; // BCC: still behind
    }
    for (uint32_t digit = 0; digit < 6; ++digit) { // CODE_0D990B
        topScoreDigits_[digit] = ReadRam(static_cast<uint16_t>(kRAM_ScoreDigits + digit));
    }
}

void Game::ClearOAMBuffer() {
    // CODE_0DC124: every OAM slot's Y to $F0 and both tile-size halves to
    // zero, walked four bytes at a time over the whole 128 entries.
    for (uint32_t x = 0; x < 0x100; x += 4) {
        bus_.Write8(kOAMBuffer + 0x01 + x, 0xF0);
        bus_.Write8(kOAMBuffer + 0x101 + x, 0xF0);
        bus_.Write8(kOAMTileSizeBuffer + x, 0x00);
        bus_.Write8(kOAMTileSizeBuffer + 0x100 + x, 0x00);
    }
}

void Game::HideMosaicFadeSprites() {
    // CODE_0DC13D: OAM slots $34-$3B (Y = $D0..$EC step 4) to Y $F0.
    for (uint32_t y = 0xD0; y < 0xF0; y += 4) {
        bus_.Write8(kOAMBuffer + y + 1, 0xF0);
    }
}

void Game::UploadSpriteGFX() {
    // CODE_00D52E (bank $00): the shared sprite tiles back to VRAM $6000,
    // over whatever the player's own pose left in the first eight tiles.
    bus_.Write8(0x2115, 0x80);
    SetVRAMAddress(0x6000);
    RunDMA(0, 0x01, 0x18, kROM_GFX_Sprite_GlobalTiles, 0x4000);
}

void Game::ResetAfterFadeOut() {
    // CODE_0DC14F: re-upload the sprite tiles and clear the per-level
    // display state; remember the player's position for the death or pipe
    // re-entry unless $0E66 asked not to.
    UploadSpriteGFX();  // JSL CODE_00D52E
    unknownRAM0BA5_ = 0;
    gameOverBlinkingCursorPos_ = 0;
    unknownRAM0EC4_ = 0;
    // CODE_0DC167, with no SMB1 counterpart: worlds 8 and D (the two
    // final castles, $075F counting from zero) set $0EC4.
    if (currentWorld_ == 0x07 || currentWorld_ == 0x0C) {
        unknownRAM0EC4_ = 0x01;
    }
    // CODE_0DC16C
    unknownRAM0ED1_ = 0;
    unknownRAM0E40_ = 0;
    unknownRAM0E41_ = 0;
    skidDustFrame_[0] = 0; // STZ $0E42: only the first puff counter
    enableLayer3BGFlag_ = 0;
    // `STZ $0ECF / LDA #$01 / STA $0ECE` on the 16-bit member. SMB1 does
    // neither of these, nor the $0EC4 pair above.
    unknownRAM0ECE_ = 0x0001;
    if (unknownRAM0E66_ == 0) {
        unknownRAM03B8_ = playerYPosLo_;
        unknownRAM03AD_ = playerXPosLo_;
    } else {
        unknownRAM0E66_ = 0; // CODE_0DC196
    }
    unknownRAM000E_ = 0; // CODE_0DC199
}

void Game::ClearTilemapsAfterFadeOut() {
    // CODE_048000, duplicated from SMB1's bank $04: SMBLL's fade-out
    // reaches it with `JSL.l CODE_048000 ; Note: Call to SMB1 function`,
    // so this is SMB1's routine byte for byte, not a variant of it.
    // Fills BG2's first tilemap ($0800, 1024 words) and BG1's whole
    // tilemap ($0000, 2048 words) with tile $0024, and BG3's tilemap from
    // $5878 ($788 words) with $0028 -- each as a fixed-source DMA pair
    // from the byte at $0000 (low bytes with the VRAM increment on the
    // low write, then high bytes with it on the high write).
    auto fill = [&](uint16_t vram, uint16_t words, uint8_t tile) {
        bus_.Write8(0x000000, tile);
        bus_.Write8(0x2115, 0x00);
        SetVRAMAddress(vram);
        RunDMA(0, 0x08, 0x18, 0x000000, words);
        SetVRAMAddress(vram);
        bus_.Write8(0x000000, 0x00);
        bus_.Write8(0x2115, 0x80);
        RunDMA(0, 0x08, 0x19, 0x000000, words);
    };
    fill(0x0800, 0x0400, 0x24);
    fill(0x0000, 0x0800, 0x24);
    fill(0x5878, 0x0788, 0x28);
}

void Game::FadeStep() {
    // CODE_0DC089, run instead of the game logic while $0E7F is nonzero:
    // 1 = fade out, 2 = fade in. SMBLL drops SMB1's `$1680 != 0 &&
    // brightness == 0` shortcut in the fade-out arm and simply
    // decrements; everything else is SMB1's.
    if (fadeDirection_ & 0x01) {
        if (!(screenDisplayRegisterMirror_ & 0x80)) {
            --screenDisplayRegisterMirror_;
            if (screenDisplayRegisterMirror_ != 0) {
                goto mosaic;
            }
            bus_.Write8(0x2100, kScreenDisplay_ForceBlank);
            screenDisplayRegisterMirror_ = kScreenDisplay_ForceBlank;
            bus_.Write8(0x420C, 0x00);
            hdmaEnableMirror_ = 0;
            unknownRAM0B75_ = 0;
            unknownRAM1680_ = 0;
            if (bus_.Read8(kSRAM_RunningDemoFlag) != 0) {
                exitToShellRequested_ = true;
                return;
            }
            ClearTilemapsAfterFadeOut();
            ClearOAMBuffer();
            ResetAfterFadeOut();
        }
        fadeDirection_ = 0;
        unknownRAM0774_ = 0x01;
    } else {
        if (unknownRAM0E66_ == 0 && unknownRAM000E_ == 0) {
            unknownRAM000E_ = 0x01;
            Level_State03_Gameplay();
        }
        unknownRAM0E67_ = 0;
        if (screenDisplayRegisterMirror_ != 0x0F) {
            ++screenDisplayRegisterMirror_;
            if (screenDisplayRegisterMirror_ != 0x0F) {
                goto mosaic;
            }
        }
        fadeDirection_ = 0;
        unknownRAM0774_ = 0;
        unknownRAM000E_ = 0;
    }
mosaic:
    if (enableMosaicFadesFlag_ != 0) {
        ClearOAMBuffer();
        mosaicSizeAndBGEnableMirror_ =
            static_cast<uint8_t>(((screenDisplayRegisterMirror_ ^ 0x0F) << 4) | 0x0F);
        HideMosaicFadeSprites();
        if (screenDisplayRegisterMirror_ == 0x0F) {
            enableMosaicFadesFlag_ = 0;
        }
    }
}

// CODE_0D89BD -> DATA_0D89C5, stepping on $073C.
//
// **SMBLL's table has SIXTEEN entries where SMB1's DATA_038C2D has
// fifteen**, and the extra one -- CODE_0D9A4C, which has no SMB1
// counterpart at all -- is inserted at index $07, where SMB1 has its
// second wait. Everything from SMB1's $08 onward is therefore shifted
// down by one here. Copying SMB1's switch would have mis-dispatched
// every sub-state from $07 on; see docs/SMBLL_PORT_PLAN.md 6.3 item 11,
// which is exactly this trap.
//
// Five of the sixteen are classed `new` by the aligner, so the handlers
// below are named for SMBLL's own labels rather than SMB1's numbering.
void Game::LevelLoader() {
    switch (unknownRAM073C_) {
        case 0x00: Loader00_Begin(); break;            // CODE_0D89E5
        case 0x01: Loader01_Palette(); break;          // CODE_0D89EE
        case 0x02: Loader02_StatusBarText(); break;    // CODE_0D8A32  (new)
        case 0x03: Loader03_WorldNumber(); break;      // CODE_0D8A56  (new)
        case 0x04: Loader04_PreviewText(); break;      // CODE_0D8ABF  (new)
        case 0x05: Loader_Wait(); break;               // CODE_0D8ED6
        case 0x06: Loader06_LevelPreview(); break;     // CODE_0D8AE0
        case 0x07:
            LevelPreviewIntro(); // not in the cartridge (AP2 2c)
            Loader07_PreviewStripe(); // CODE_0D9A4C  (new)
            break;
        case 0x08:
            LevelPreviewIntro(); // not in the cartridge (AP2 2c)
            Loader_Wait(); // CODE_0D8ED6
            break;
        case 0x09: Loader09_BufferColumns(); break;    // CODE_0D8B6F
        case 0x0A: Loader0A_ScreenSetup(); break;      // CODE_0D8A0D
        case 0x0B: Loader0B_BackAreaColor(); break;    // CODE_0D8A23
        case 0x0C: ++unknownRAM073C_; break;           // CODE_0D8A28
        case 0x0D: Loader0D_TitleLogo(); break;        // CODE_0D8B9D  (new)
        case 0x0E: Loader0E_TitleMenu(); break;        // CODE_0D8BB3
        case 0x0F: Loader0F_Finish(); break;           // CODE_0D8BCB
        default: break;
    }
}

// Not in the cartridge (AP2 2c): the preview on screen is the level's intro,
// where the character picker is open. Its pick is played -- the slot's
// character again (RandoCharacterAtLevelStart returns at once when he has not
// changed), a guest player through the options -- and the preview redrawn
// when the player it shows changed.
void Game::LevelPreviewIntro() {
    if (gameMode_ != 0x01) return;
    levelIntro_ = true;
    const int before = currentCharacter_ | ((GuestPlayerWho() + 1) << 1);
    RandoCharacterAtLevelStart();
    if ((currentCharacter_ | ((GuestPlayerWho() + 1) << 1)) != before) DrawLevelPreviewSprites();
}

void Game::Loader00_Begin() {
    // CODE_0D89E5 -> CODE_0D8A18/CODE_0D8A20. The same shape as SMB1's
    // CODE_038C4B; the aligner's 0.55 is routine-boundary noise, because
    // SMBLL splits the body out to CODE_0D8A18.
    if (gameMode_ != 0) {
        stripeImageToUpload_ = 0; // the LDX #$03 above it is unused
        updateEntirePaletteFlag_ = 0x01;
    }
    ++unknownRAM073C_; // CODE_0D8BC7
}

void Game::Loader01_Palette() {
    // CODE_0D89EE: build the palette as if small, with $0744 = 2.
    uint8_t saved0744 = unknownRAM0744_;
    uint8_t savedPowerUp = playerCurrentPowerUp_;
    playerCurrentPowerUp_ = 0;
    unknownRAM0744_ = 0x02;
    SetLevelPalette(); // JSL CODE_0E98C3
    playerCurrentPowerUp_ = savedPowerUp;
    unknownRAM0744_ = saved0744;
    ++unknownRAM073C_;
}

void Game::BuildLevelPalette() {
    // CODE_0E91C1: fifteen palette rows from the colour pool via the
    // area's sixteen slot indices, Luigi's bonus-room row, the Layer 3
    // position bookkeeping, the tile-behaviour map and the cloud rows.
    //
    // Two real deltas from SMB1's CODE_0495E2. The areas that borrow
    // another's palette are **$17 and $26**, not SMB1's single $0C; and
    // the world test that picks which to borrow is worlds 0, 4 and 9 ->
    // area $37 (which also sets $0F26 = 3), everything else -> area $3E,
    // where SMB1's is worlds 0 and 3 -> $19, else $01.
    //
    // A third is smaller but real: SMB1 masks `$02F8` to its low byte
    // before testing it and SMBLL does not, so with A sixteen bits wide
    // SMBLL's test sees $02F9 as well.
    if (unknownRAM0E65_ != 0) {
        unknownRAM00DB_ = unknownRAM0E65_;
        unknownRAM0E65_ = 0;
    } else if (unknownRAM00DB_ == 0x17 || unknownRAM00DB_ == 0x26) {
        unknownRAM0E65_ = unknownRAM00DB_;
        if (currentWorld_ == 0 || currentWorld_ == 0x04 || currentWorld_ == 0x09) {
            unknownRAM00DB_ = 0x37;
            unknownRAM0F26_ = 0x03;
        } else {
            unknownRAM00DB_ = 0x3E;
        }
    }
    // CODE_0E9208: sixteen slots, each giving eight colours for the row's
    // first half and eight for its second.
    uint32_t slotIndex = static_cast<uint32_t>(unknownRAM00DB_) << 4;
    uint32_t x = 0;
    do {
        uint8_t slot = bus_.Read8(kROM_LevelPaletteIndexes + slotIndex);
        ++slotIndex;
        uint32_t poolOffset = bus_.Read16(kROM_PaletteOffsetTable + slot * 2);
        for (uint32_t i = 0; i < 8; ++i) { // CODE_0E9220, DEC $04 from 7
            bus_.Write16(kPaletteMirror + x + i * 2,
                         bus_.Read16(kROM_PaletteColorPool + poolOffset + i * 2));
            bus_.Write16(kPaletteMirror + 0x10 + x + i * 2,
                         bus_.Read16(kROM_PaletteColorPool + poolOffset + 0x10 + i * 2));
        }
        for (uint32_t k = 0; k < 0x20; ++k) paletteSource_[x + k] = kROM_PaletteColorPool + poolOffset + k; // not in the cartridge
        x += 0x20;
    } while (x != 0x01E0);
    if ((unknownRAM02F8_ != 0 || ReadRam(0x02F9) != 0) && currentCharacter_ != 0) {
        for (uint32_t i = 0; i < 16; ++i) { // CODE_0E9253
            bus_.Write16(kPaletteMirror + 0xE0 + i * 2, kLuigiBonusRoomPalette[i]);
        }
        for (uint32_t k = 0; k < 0x20; ++k) paletteSource_[0xE0 + k] = 0; // (the port's table, not the ROM's)
    }
    // CODE_0E9284: Layer 3 starts at a quarter of the Layer 1 position.
    // The 16-bit `STA $0EEE` writes both halves.
    uint16_t layer3 = static_cast<uint16_t>(scratch0042_ >> 2);
    layer3XPosLo_ = static_cast<uint8_t>(layer3 & 0xFF);
    layer3XPosHi_ = static_cast<uint8_t>(layer3 >> 8);
    uint16_t screens = static_cast<uint16_t>(layer3 >> 8);
    uint16_t worldTerm = static_cast<uint16_t>(currentWorld_ << 1);
    // The bound stays $0C even though SMBLL has thirteen worlds -- checked
    // against the listing rather than assumed from the world count.
    if (worldTerm >= 0x000C) {
        worldTerm = 0;
    }
    screens = static_cast<uint16_t>(screens + worldTerm);
    unknownRAM0ED9_ = 0;
    while (screens != 0) { // CODE_0E92A8
        unknownRAM0ED9_ = static_cast<uint16_t>(unknownRAM0ED9_ + 0x00E0);
        --screens;
    }
    unknownRAM0ED9_ = static_cast<uint16_t>(unknownRAM0ED9_ + ((layer3XPosLo_ & 0xF0) >> 4));
    if (unknownRAM0ED9_ >= 0x0A80) {
        unknownRAM0ED9_ = 0;
    }
    ExpandTileBehaviorMap();
    if (enableLayer3BGFlag_ != 0) {
        BufferLayer3CloudRows();
    }
    updateEntirePaletteFlag_ = 0x01;
    ++unknownRAM073C_;
}

void Game::PrimeLayer2() {
    // CODE_0E90CB. One delta from SMB1's CODE_0494EA: SMBLL has no
    // `LDA $005C / BNE` guard before the `$0EFE & 1`, so it always runs.
    if (unknownRAM009B_ != 0) {
        unknownRAM009B_ = 0;
        unknownRAM071C_ = unknownRAM009C_;
        layer1XPosLo_ = unknownRAM009C_;
        layer1XPosHi_ = unknownRAM009D_;
        uint16_t position = static_cast<uint16_t>((unknownRAM009C_ | (unknownRAM009D_ << 8)) >> 1);
        layer2XPosLo_ = static_cast<uint8_t>(position & 0xFF);
        layer2XPosHi_ = static_cast<uint8_t>(position >> 8);
        position = static_cast<uint16_t>(position >> 1);
        layer3XPosLo_ = static_cast<uint8_t>(position & 0xFF);
        layer3XPosHi_ = static_cast<uint8_t>(position >> 8);
        unknownRAM0ED7_ = static_cast<uint8_t>(position & 0xFF);
    }
    unknownRAM0EF6_ = static_cast<uint8_t>(layer2XPosHi_ & 0x01);
    unknownRAM0EFC_ = 0;
    unknownRAM0EF8_ = 0;
    GenerateLayer2Map();      // JSL CODE_0F8000
    ResetLayer2ColumnQueue(); // JSR CODE_0E99E0
    for (int i = 0; i < 6; ++i) {
        EmitLayer2Columns();  // JSR CODE_0E9A06
    }
    if (unknownRAM00BA_ == 0x03) {
        return; // castles: two screens of columns are enough
    }
    for (int i = 0; i < 4; ++i) {
        EmitLayer2Columns();
    }
    // (The PAL build emits eight more here; USA does not.)
    if (unknownRAM0ED1_ != 0) {
        for (int i = 0; i < 6; ++i) {
            EmitLayer2Columns();
        }
    }
}

void Game::InitializeLevelScreen() {
    // CODE_0E9147. Three real deltas from SMB1's CODE_04956B:
    //  - the `$0ED2 = $F8` for level type 1 has no `$00DB != $0A`
    //    exception here;
    //  - a bonus room ($0743) switches the Layer 3 cloud split **off**
    //    rather than arming its IRQ, which SMB1 has no branch for;
    //  - the IRQ enable value is $01, not SMB1's $02.
    PrimeLayer2();
    layer2YPosLo_ = 0;
    layer2YPosHi_ = 0;
    uint8_t mainLayers;
    uint8_t subLayers;
    if (currentLevelType_ != 0) {
        if (currentLevelType_ == 0x01) {
            layer2YPosLo_ = 0xF8;
        }
        // CODE_0E9160: the $06 stays in A and becomes the sub-screen
        // layers two instructions later.
        bus_.Write8(0x1209, 0x06);
        subLayers = 0x06;
        mainLayers = 0x11;
    } else {
        // CODE_0E9169: HDMA channel 2 on BG2HOFS, parameters $42 =
        // indirect + mode 2, through DATA_0E9140 into $7F2000.
        bus_.Write8(0x4320, 0x42);
        bus_.Write8(0x4321, 0x0F);
        bus_.Write8(0x4322, static_cast<uint8_t>(kROM_UnderwaterLayer2HDMATable & 0xFF));
        bus_.Write8(0x4323, static_cast<uint8_t>((kROM_UnderwaterLayer2HDMATable >> 8) & 0xFF));
        bus_.Write8(0x4324, static_cast<uint8_t>(kROM_UnderwaterLayer2HDMATable >> 16));
        bus_.Write8(0x4327, 0x7F);
        // 8-bit STZ, so only $0EEC's low byte is cleared.
        unknownRAM0EEC_ = static_cast<uint16_t>(unknownRAM0EEC_ & 0xFF00);
        unknownRAM0EF3_ = 0;
        hdmaEnableMirror_ = static_cast<uint8_t>(hdmaEnableMirror_ | 0x04);
        subLayers = 0x00;
        mainLayers = 0x17;
    }
    // CODE_0E9195
    mainScreenLayersMirror_ = mainLayers;
    subScreenLayersMirror_ = subLayers;
    unknownRAM0ED9_ = static_cast<uint16_t>(unknownRAM0ED9_ & 0xFF00); // 8-bit STZ
    scanlineToTriggerIRQ_ = 0x1F;
    if (unknownRAM0ED1_ != 0) {
        if (unknownRAM0743_ != 0) {
            unknownRAM0ED1_ = 0; // a bonus room has no cloud layer
        } else {
            scanlineToTriggerIRQ_ = 0xAF;
            irqEnableFlag_ = 0x01;
        }
    }
    BuildLevelPalette(); // JSR CODE_0E91C1
}

bool Game::SetLevelPaletteIfNotPending() {
    // CODE_0E98B8, identical to SMB1's CODE_049A7D: nothing while a
    // palette change is pending ($0E22).
    if (unknownRAM0E22_ != 0) {
        return false;
    }
    SetLevelPalette();
    return true;
}

void Game::SetLevelPalette() {
    // CODE_0E98C3. The aligner scores this 0.93 against SMB1's
    // CODE_049A88, but **every line it flags is the same address written
    // a different way** -- `STA.w $1000` for the palette mirror's word 0,
    // `$11E0`/`$11F0` for words $F0/$F8. Behaviourally it is SMB1's, so
    // this is SMB1's translation with SMBLL's two tables.
    uint8_t which = unknownRAM0744_ != 0 ? unknownRAM0744_ : unknownRAM00BA_;
    uint16_t color;
    if (unknownRAM0743_ != 0 && !(unknownRAM0744_ & 0x04) && !(playerCurrentLifeCount_ & 0x80)) {
        color = 0x522A; // the bonus room's own colour 0
    } else {
        color = static_cast<uint16_t>(bus_.Read16(kROM_BackAreaColors + static_cast<uint32_t>(which) * 2));
    }
    bus_.Write16(kPaletteMirror, color);
    fixedColorDataMirror_[0] = static_cast<uint8_t>((color & 0x001F) + 0x20);
    fixedColorDataMirror_[1] = static_cast<uint8_t>(((color >> 5) & 0x1F) + 0x40);
    fixedColorDataMirror_[2] = static_cast<uint8_t>(((color >> 10) & 0x1F) + 0x80);
    bus_.Write16(kPaletteMirror, 0x0000); // colour 0 itself stays black
    if (disableAutoPaletteUpdate_ != 0) {
        return;
    }
    uint32_t y = currentCharacter_ != 0 ? 0x20 : 0x00;
    if (playerCurrentPowerUp_ == 0x02) {
        y += 0x40;
    }
    for (uint32_t i = 0; i < 8; ++i) {
        bus_.Write16(kPaletteMirror + 0x1E0 + i * 2, bus_.Read16(kROM_PlayerPalettes + y + i * 2));
        bus_.Write16(kPaletteMirror + 0x1F0 + i * 2, bus_.Read16(kROM_PlayerPalettes + y + 0x10 + i * 2));
    }
    ++updateEntirePaletteFlag_;
}

void Game::BufferScoreDigitsEntry(uint8_t a) {
    // CODE_0D9848. `INC / AND #$0F` first, so a nibble of $0F selects
    // entry 0 rather than falling out of range.
    a = static_cast<uint8_t>((a + 1) & 0x0F);
    if (a >= 0x06) {
        return;
    }
    const uint8_t entry = a;
    uint8_t vramHi = 0x58;
    uint8_t attribute = 0x20;
    if (entry == 0) {
        vramHi = 0x02; // the title screen's top score, on BG1
        attribute = 0x08;
    }
    scratchF9_ = attribute;
    const uint16_t x = static_cast<uint16_t>(bus_.Read16(kStripeImageUploadIndex));
    const uint32_t t = kStripeImageUploadTable + x;
    const uint8_t count = kScoreStripeHeaders[entry][2];
    bus_.Write8(t + 0, vramHi);
    bus_.Write8(t + 1, kScoreStripeHeaders[entry][0]);
    bus_.Write8(t + 2, kScoreStripeHeaders[entry][1]);
    bus_.Write8(t + 3, static_cast<uint8_t>((count << 1) - 1));
    uint8_t digit = static_cast<uint8_t>(kScoreDigitEnds[entry] - count);
    for (uint8_t i = 0; i < count; ++i) { // CODE_0D988B
        // ReadRam, not bus_: the digit run starts in topScoreDigits_ and
        // continues past it into the score/coin/timer digits, which is
        // exactly what the RAM map exists for.
        bus_.Write8(t + 4 + i * 2, ReadRam(static_cast<uint16_t>(kRAM_DigitRun + digit + i)));
        bus_.Write8(t + 5 + i * 2, scratchF9_);
    }
    const uint16_t next = static_cast<uint16_t>(x + 4 + count * 2);
    bus_.Write8(kStripeImageUploadTable + next, 0xFF);
    bus_.Write16(kStripeImageUploadIndex, next);
}

void Game::BufferScoreDigits(uint8_t which) {
    // CODE_0D983D's USA arm: the low nibble's entry via JSR, then the
    // high nibble's by falling through. There is no `CMP #$FA` guard
    // here -- that is the PAL arm -- so CODE_0D8BCB's $FA argument goes
    // through normally: its low nibble lands out of range and its high
    // nibble wraps to entry 0, the top score.
    BufferScoreDigitsEntry(which);
    BufferScoreDigitsEntry(static_cast<uint8_t>(which >> 4));
}

void Game::BufferScoreStripe(uint8_t which) {
    // CODE_0DBB30: after the digits, blank a leading zero of the stripe
    // just written (tile $28, or $24 when it went to BG1).
    BufferScoreDigits(which);
    const uint16_t y = static_cast<uint16_t>(bus_.Read16(kStripeImageUploadIndex));
    if (bus_.Read8(0x0016F6 + y) == 0) {
        uint8_t blank = 0x28;
        if (bus_.Read8(0x0016F2 + y) == 0x02) {
            blank = 0x24;
        }
        bus_.Write8(0x0016F6 + y, blank);
    }
}

void Game::BufferScoreStripeForCharacter() {
    // CODE_0DBB2D: `LDA.w DATA_0DBAFD` with no index, so always the
    // first entry. SMB1's CODE_03BD66 indexes the same two-byte table by
    // $0EC3 to pick the current player's.
    BufferScoreStripe(kScoreStripeForCharacter[0]);
}

void Game::Loader03_WorldNumber() {
    // CODE_0D8A56 -- **no SMB1 counterpart**, and the differences from
    // SMB1's BufferWorldNumberStripe are real: the stripe targets VRAM
    // $5873 where SMB1's targets $5872, carries **six** data bytes where
    // SMB1's carries eight, and advances the index by $0A rather than
    // $0C. SMB1's extra pair is the leading blank a hard-mode game
    // replaces with tile $2A; SMBLL has no such patch here.
    BufferScoreStripeForCharacter(); // JSR CODE_0DBB2D
    const uint16_t x = static_cast<uint16_t>(bus_.Read16(kStripeImageUploadIndex));
    const uint32_t t = kStripeImageUploadTable + x;
    bus_.Write16(t + 0x00, 0x7358); // -> bytes $58 $73: VRAM $5873
    bus_.Write16(t + 0x02, 0x0500); // -> flags $00, size $05: six data bytes
    bus_.Write8(t + 0x04, static_cast<uint8_t>(RandoShownWorld(0) + 1)); // the randomizer's slot
    bus_.Write8(t + 0x05, 0x20);
    bus_.Write8(t + 0x07, 0x20);
    bus_.Write8(t + 0x09, 0x20);
    bus_.Write8(t + 0x06, 0x24); // the '-'
    bus_.Write8(t + 0x08, static_cast<uint8_t>(RandoShownLevel(0) + 1));
    bus_.Write8(t + 0x0A, 0xFF);
    // On the title screen proper -- not in a level, not in the shell's
    // attract demo, and only while the menu-options index is
    // non-negative -- the numbers come from the save buffer instead of
    // from the live world/level.
    if (gameMode_ == 0 && bus_.Read8(kSRAM_RunningDemoFlag) == 0 &&
        !(bus_.Read8(kDisplayTitleScreenMenuOptionsIndex) & 0x80)) {
        bus_.Write8(t + 0x04, static_cast<uint8_t>(bus_.Read8(kSaveBuffer + 0) + 1));
        bus_.Write8(t + 0x08, static_cast<uint8_t>(bus_.Read8(kSaveBuffer + 1) + 1));
    }
    bus_.Write16(kStripeImageUploadIndex, static_cast<uint16_t>(x + 0x000A));
    ++unknownRAM073C_; // JMP CODE_0D8BC7
}

void Game::Loader02_StatusBarText() {
    // CODE_0D8A32 -- **no SMB1 counterpart**. After the status-bar text
    // is buffered, a Luigi game patches five tiles of the stripe in place
    // so the name reads LUIGI instead of MARIO.
    BufferStatusBarText(0x00); // JSR CODE_0D8DBF
    if (currentCharacter_ != 0) {
        bus_.Write8(0x1706, 0x15);
        bus_.Write8(0x1708, 0x1E);
        bus_.Write8(0x170A, 0x12);
        // `STA $170E` with the $12 still in A -- the two I's share one
        // load, so this write is not a separate LDA in the ROM.
        bus_.Write8(0x170E, 0x12);
        bus_.Write8(0x170C, 0x10);
    }
    ++unknownRAM073C_; // CODE_0D8BC7
}

void Game::Loader04_PreviewText() {
    // CODE_0D8ABF -- **no SMB1 counterpart**, though it is the same idea
    // as SMB1's sub-state $04. SMBLL drops SMB1's two-player branch (the
    // other player's WORLD stripe) entirely.
    if (unknownRAM0759_ == 0) {
        // CODE_0D8ADA: INC once here and once at CODE_0D8BC7, so this
        // skips the following wait as well.
        ++unknownRAM073C_;
        ++unknownRAM073C_;
        return;
    }
    unknownRAM0759_ = 0;
    HideAllSprites();   // JSR CODE_0D841C (with LDY #$00 first; Y is unused)
    BufferGameOverText(); // JSL CODE_0E8D2E
    unknownRAM0ED6_ = 0x01;
    InitializePreviewText(0x02); // LDA #$02 / JMP CODE_0D8B02
}

void Game::LoaderAdvanceAfterWait() {
    // CODE_0D8EE7.
    timers0788_[0x28] = 0x07; // $07B0
    ++unknownRAM073C_;
}

void Game::Loader_Wait() {
    // CODE_0D8ED6 (sub-states $05 and $08), identical to SMB1's
    // CODE_039220: wait for $07B0, fade out unless this is the game-over
    // screen, then move on.
    if (timers0788_[0x28] != 0) {
        return;
    }
    if (gameMode_ != 0x03) {
        fadeDirection_ = 0x01;
    }
    LoaderAdvanceAfterWait();
}

void Game::InitializePreviewText(uint8_t which) {
    // CODE_0D8B02: the preview-screen text plus a black screen behind it.
    // The $1204-$120A mirrors are bus WRAM in this module, as everywhere
    // else here.
    BufferStatusBarText(which);
    LoaderAdvanceAfterWait();
    bus_.Write8(0x1204, 0x00);
    bus_.Write8(0x1205, 0x00);
    bus_.Write8(0x1206, 0x00);
    bus_.Write8(0x1209, 0x00);
    bus_.Write8(0x120A, 0x20);
    hdmaEnableMirror_ = 0;
    fadeDirection_ = 0x02;
    enableMosaicFadesFlag_ = 0;
    screenDisplayRegisterMirror_ = 0;
    mosaicSizeAndBGEnableMirror_ = 0;
    unknownRAM0774_ = 0;
}

void Game::BufferStatusBarText(uint8_t which) {
    // CODE_0D8DBF: copy one of ten text strings out of CODE_0D8BD4 into
    // the $1702 buffer, then patch in whatever numbers or name that
    // string needs. 119 instructions, and the aligner's 0.66 against
    // SMB1's CODE_039109 is real divergence rather than boundary noise.
    //
    // The entry index starts as `which * 2`, and the two places that
    // adjust it for the menu selection test **opposite senses** -- at
    // CODE_0D8DB7 the ++ happens when $077A is non-zero, at CODE_0D8DCE
    // when it is zero. That asymmetry is the ROM's.
    uint8_t y;
    if (which == 0) {
        y = (menuSelectionIndex077A_ != 0) ? 1 : 0; // CODE_0D8DB7
    } else {
        y = static_cast<uint8_t>(which * 2);
        if (y >= 0x04) {
            if (y >= 0x08) {
                y = 0x08;
            }
            if (menuSelectionIndex077A_ == 0) { // CODE_0D8DCE
                ++y;
            }
        }
    }
    // $F3 is the same byte the alternate-object loader uses as the low
    // byte of its level-data pointer; one 24-bit member covers both, the
    // way SMB1's port does it.
    scratchF3_ = (scratchF3_ & 0xFFFF00u) | y;
    if (currentWorld_ == 0x08 && y == 0x07) {
        --y;
        scratchF3_ = (scratchF3_ & 0xFFFF00u) | y;
    }
    // CODE_0D8DEA: the offset is a 16-bit (hi, lo) pair split across two
    // parallel byte tables.
    uint16_t source = static_cast<uint16_t>((kTextStringOffsetHi[y] << 8) | kTextStringOffsetLo[y]);
    uint16_t out = 0;
    for (;;) {
        uint8_t byte = bus_.Read8(kROM_StatusBarTextStrings + source);
        if (byte == 0xFF) {
            bus_.Write8(kStripeImageUploadTable + out, 0xFF);
            break;
        }
        bus_.Write8(kStripeImageUploadTable + out, byte);
        ++source;
        ++out;
    }
    if (which >= 0x04) {
        BufferGameOverStripe(which); // JMP CODE_0D8EB3
        return;
    }
    if (which == 0x01) {
        // CODE_0D8E1F: the lives count, split into hundreds/tens/units.
        uint8_t lives = static_cast<uint8_t>(playerCurrentLifeCount_ + 1);
        if (lives >= 0x0A) {
            scratch00E4_ = 0;
            scratch00E5_ = 0;
            while (lives >= 0x64) {
                lives = static_cast<uint8_t>(lives - 0x64);
                ++scratch00E4_;
            }
            while (lives >= 0x0A) {
                lives = static_cast<uint8_t>(lives - 0x0A);
                ++scratch00E5_;
            }
            scratch00E6_ = lives;
            if (scratch00E4_ != 0) {
                bus_.Write8(0x170E, scratch00E4_);
            }
            bus_.Write8(0x1710, scratch00E5_);
            lives = scratch00E6_;
        }
        // CODE_0D8E56
        bus_.Write8(0x1712, lives);
        bus_.Write8(0x172C, static_cast<uint8_t>(RandoShownWorld(0) + 1)); // the randomizer's slot
        bus_.Write8(0x1730, static_cast<uint8_t>(RandoShownLevel(0) + 1));
        return;
    }
    // CODE_0D8E68: the name, for `which` of 2 or 3.
    if (menuSelectionIndex077A_ == 0) {
        return;
    }
    uint8_t a = currentCharacter_; // LDA $0753, before the DEX below
    if (which == 0x02 && gameMode_ != 0x03) {
        // CODE_0D8E86 keeps $0753 as-is when $0761 is negative; otherwise
        // the other player's name is shown.
        a = (otherPlayersLifeCount_ & 0x80) ? currentCharacter_
                                     : static_cast<uint8_t>(currentCharacter_ ^ 0x01);
    }
    if (!(a & 0x01)) { // LSR / BCC
        return;
    }
    const uint8_t textIndex = static_cast<uint8_t>(scratchF3_ & 0xFF);
    if (textIndex == 0x04 || textIndex == 0x06) {
        for (int i = 9; i >= 0; --i) {
            bus_.Write8(0x1706 + i, kNameTilesUpper[static_cast<size_t>(i)]);
            bus_.Write8(0x1714 + i, kNameTilesLower[static_cast<size_t>(i)]);
        }
        return;
    }
    for (int i = 9; i >= 0; --i) { // CODE_0D8EA9
        bus_.Write8(0x1706 + i, kNameTilesLuigi[static_cast<size_t>(i)]);
    }
}

void Game::BufferGameOverStripe(uint8_t which) {
    // CODE_0D8EB3: append DATA_0D8D39 -- which is this same string blob
    // at +$165 -- to whatever is already queued, then stamp one byte from
    // DATA_0D8D98 chosen by `which - $80`. Callers reaching here pass
    // $80 and up; nothing in M1 does yet.
    uint16_t y = static_cast<uint16_t>(bus_.Read16(kStripeImageUploadIndex));
    uint16_t x = kStatusBarTextGameOverOffset;
    for (;;) {
        uint8_t byte = bus_.Read8(kROM_StatusBarTextStrings + x);
        bus_.Write8(kStripeImageUploadTable + y, byte);
        ++x;
        ++y;
        if (byte == 0xFF) {
            break;
        }
    }
    bus_.Write16(kStripeImageUploadIndex, y);
    uint8_t index = static_cast<uint8_t>(which - 0x80);
    if (index < sizeof(kGameOverStripeTail)) {
        bus_.Write8(0x0016F9 + y, kGameOverStripeTail[index]);
    }
}

void Game::BufferTitleScreenLogo() {
    // CODE_0FE893 -- **no SMB1 counterpart**. Copies DATA_0FE653, the
    // logo's whole stripe image, into the $1702 upload buffer a word at a
    // time until the $FFFF terminator, which it *stores* before stopping
    // (the ROM's `STA $1702,x / INC / BEQ` tests after the write and does
    // not advance X on that pass), then parks the index on it.
    //
    // This is where $0EC8 is set, which is why SMBLL's title-logo
    // sub-state does not set it the way SMB1's does.
    unknownRAM0EC8_ = 0x01;
    uint16_t x = static_cast<uint16_t>(bus_.Read16(kStripeImageUploadIndex));
    uint32_t y = 0;
    for (;;) {
        uint16_t word = static_cast<uint16_t>(bus_.Read16(kROM_TitleScreenLogoStripe + y));
        bus_.Write16(kStripeImageUploadTable + x, word);
        if (word == 0xFFFF) {
            break;
        }
        x = static_cast<uint16_t>(x + 2);
        y += 2;
    }
    bus_.Write16(kStripeImageUploadIndex, x);
    noWorld9Flag_ = 0; // STZ $0F2B
}

void Game::Loader0D_TitleLogo() {
    // CODE_0D8B9D -- **no SMB1 counterpart**, and much shorter than
    // SMB1's title-logo sub-state: no $0EC8, no $0E20, no music fade and
    // no player-select marker. It clears $0EC2 and arms $0ED6 with $80,
    // which is the bit the main loop's quit-to-shell check tests.
    if (gameMode_ != 0) {
        ++currentState_; // CODE_0D8BD0
        return;
    }
    BufferTitleScreenLogo(); // JSL CODE_0FE893
    unknownRAM0EC2_ = 0;
    unknownRAM0ED6_ = 0x80;
    stripeImageToUpload_ = 0x05; // LDA #$05 / JMP CODE_0D8A2C
    ++unknownRAM073C_;
}

void Game::Loader0E_TitleMenu() {
    // CODE_0D8BB3. SMB1 reads the save buffer's two-player flag here;
    // SMBLL does not.
    if (gameMode_ != 0) {
        ++currentState_; // CODE_0D8BD0
        return;
    }
    // `LDX #$00` then `DEX / BNE` walks X = 0, $FF, $FE ... $01, so both
    // pages are cleared in full. A still holds $0770, which is 0 on this
    // path -- that is what gets stored.
    WipeWRAM(0x0300, 0x03FF);
    WipeWRAM(0x0400, 0x04FF);
    BufferTitleScreenMenuCursor(); // JSL CODE_0FF368
    ++unknownRAM073C_;
}

void Game::Loader07_PreviewStripe() {
    // CODE_0D9A4C -- **no SMB1 counterpart**. The stripe indexes it
    // queues ($1D and $1E) are in the three-entry tail SMBLL adds to the
    // stripe-pointer table, which is why that table has $22 entries where
    // SMB1's has 19.
    if (gameMode_ == 0x03) {
        // CODE_0D9A69: the game-over screen takes its own exit.
        timers0788_[0x28] = 0x20; // $07B0
        stripeImageToUpload_ = 0x1E;
        ++currentState_;
        return;
    }
    if (unknownRAM0F07_ == 0) {
        stripeImageToUpload_ = 0x1D;
        ++unknownRAM0F07_;
    }
    // CODE_0D9A60
    unknownRAM0774_ = 0;
    ++unknownRAM073C_;
}

void Game::Loader06_LevelPreview() {
    // CODE_0D8AE0. Three exits: the title screen and a re-entered
    // sublevel skip straight to sub-state $09 (**not** $08 -- the jump is
    // to CODE_0D8B2E, which stores $09 outright), the game-over mode has
    // its own arm, and a fresh level sets the preview screen up.
    if (gameMode_ == 0x00) {
        // CODE_0D8B2E
        unknownRAM073C_ = 0x09;
        return;
    }
    if (gameMode_ == 0x03) {
        // CODE_0D8B34: the game-over screen. It does **not** advance the
        // loader's sub-state like the other exits -- it ends on
        // CODE_0D8BD0, which increments the level state.
        bus_.Write8(0x1204, 0x00);
        bus_.Write8(0x1205, 0x00);
        bus_.Write8(0x1206, 0x00);
        bus_.Write8(0x1209, 0x00);
        bus_.Write8(0x120A, 0x20);
        hdmaEnableMirror_ = 0;
        if (unknownRAM0774_ != 0) {
            enableMosaicFadesFlag_ = 0;
            unknownRAM0774_ = 0;
            screenDisplayRegisterMirror_ = 0;
            fadeDirection_ = 0x02;
            BufferGameOverText(); // JSL CODE_0E8D2E
        }
        // CODE_0D8B5F
        BufferGameOverCursor();   // JSR CODE_0D99CA
        timers0788_[0x28] = 0x09; // $07B0
        BufferStatusBarText(0x03);
        ++currentState_; // CODE_0D8BD0
        return;
    }
    if (triggeredScreenExitFlag_ != 0) {
        unknownRAM073C_ = 0x09;
        return;
    }
    if (currentLevelType_ != 0x03 && unknownRAM0769_ != 0) {
        unknownRAM073C_ = 0x09;
        return;
    }
    // CODE_0D8AF9: the level-preview screen.
    DrawLevelPreviewSprites();   // JSR CODE_0DF85F
    LoadLevelPreviewGraphics();  // JSL CODE_0E8F43
    BufferStatusBarText(0x01);   // JSR CODE_0D8DBF
    LoaderAdvanceAfterWait();  // JSR CODE_0D8EE7
    bus_.Write8(0x1204, 0x00);
    bus_.Write8(0x1205, 0x00);
    bus_.Write8(0x1206, 0x00);
    bus_.Write8(0x1209, 0x00);
    bus_.Write8(0x120A, 0x20);
    hdmaEnableMirror_ = 0;
    fadeDirection_ = 0x02;
    enableMosaicFadesFlag_ = 0;
    screenDisplayRegisterMirror_ = 0;
    mosaicSizeAndBGEnableMirror_ = 0;
    unknownRAM0774_ = 0;
}

void Game::Loader09_BufferColumns() {
    // CODE_0D8B6F: run the column pipeline until a whole group of eight
    // steps is done, once per call, $071E times. $0774 gates it: 0 means
    // "fade in instead", 1 means "run without counting up".
    if (unknownRAM0774_ == 0) {
        // CODE_0D8B7A
        fadeDirection_ = 0x01;
        enableMosaicFadesFlag_ = 0;
        return;
    }
    if (unknownRAM0774_ != 0x01) {
        ++unknownRAM0774_; // CODE_0D8B84
    }
    do { // CODE_0D8B87
        BufferLevelColumn();
    } while (unknownRAM071F_ != 0);
    if (static_cast<uint8_t>(--unknownRAM071E_) & 0x80) {
        ++unknownRAM073C_;
    }
    stripeImageToUpload_ = 0x06;
}

void Game::Loader0A_ScreenSetup() {
    // CODE_0D8A0D: music, then palettes/layers/HDMA/IRQ. CODE_0E9147's
    // tail advances $073C. SMB1's counterpart is its sub-state $09.
    SetLevelMusic(); // LDA $5C / JSL CODE_0FD8F6 -- the LDA is dead, $5C is unread
    InitializeLevelScreen();          // JSL CODE_0E9147
}

void Game::Loader0B_BackAreaColor() {
    // CODE_0D8A23 -> CODE_0E98B8: waits while a palette update is pending.
    if (SetLevelPaletteIfNotPending()) {
        ++unknownRAM073C_;
    }
}

void Game::Loader0F_Finish() {
    // CODE_0D8BCB, identical to SMB1's CODE_038F1E.
    BufferScoreStripe(0xFA);
    ++currentState_;
}

void Game::SetCurrentWorld(uint8_t world) {
    // CODE_0D8663 -- `STA $075F / RTS`. SMB1's CODE_038846 also writes
    // OtherPlayersWorld and reloads the save buffer; SMBLL's does not.
    currentWorld_ = world;
}

uint8_t Game::SplitByTens(uint8_t value) {
    // CODE_0D8657, identical to SMB1's CODE_03883A: while A >= 10 { INC
    // $E4; A -= 10 }.
    while (value >= 0x0A) {
        ++scratch00E4_;
        value = static_cast<uint8_t>(value - 0x0A);
    }
    return value;
}

// ---------------------------------------------------------------------------
// CODE_0EC34C / CODE_0EC3BD (line 26826): picking the sublevel for the
// world and level the shell handed over, and parsing its two header
// bytes. SMB1's counterparts are CODE_04C00B and CODE_04C041.
//
// **The one structural difference is $BA.** SMB1 derives it from
// thresholds on the object-stream index ($DB >= $1C -> 3, >= $19 -> 2,
// >= $03 -> 1); SMBLL sets it to the level type outright and then
// special-cases world 7's fourth area to 3. Copying SMB1's version would
// have put every castle in the wrong graphics class.
// ---------------------------------------------------------------------------

uint8_t Game::ReadLevelIDByte() {
    // CODE_0EC374. Thirteen worlds (1-8, then 9 and A-D), not SMB1's
    // eight, so the bound is $0D.
    if (currentWorld_ >= 0x0D) {
        currentLevel_ = 0;
        currentLevelNumberDisplay_ = 0;
        currentWorld_ = 0;
    }
    uint8_t y = static_cast<uint8_t>(bus_.Read8(kROM_LevelData_LevelIDRelativePtrs + currentWorld_) + currentLevel_);
    uint8_t area = bus_.Read8(kROM_LevelData_LevelIDsAndTileset + y);
    if (options_.levelEntry) { // not in the cartridge: a content pack's level in this slot (Games/Common/LevelSource.h)
        options_.levelEntry({area, currentWorld_, currentLevel_, hardModeActiveFlag_ != 0, QueryPackLevel()}, area);
    }
    return area;
}

void Game::LoadLevelID() {
    // CODE_0EC34C.
    // Not in the cartridge: Archipelago's access -- a slot the file may not
    // play yet goes back to game select (Options::slotAccess), saved first:
    // the file is on the slot reached, so game select shows it rather than
    // where the file last saved (a tester's report, 2026-10-03).
    if (RandoSlotLocked()) {
        SaveGame();
        exitToShellRequested_ = exitToGameSelect_ = true;
    }
    RandoEnterSlot(); // not in the cartridge: the randomizer's slot -> its level (Randomizer.cpp)
    CampaignEnter();  // not in the cartridge: a pack's campaign place -> its level (Campaign.cpp)
    sublevelIDAndTileset_ = ReadLevelIDByte();
    currentLevelType_ = static_cast<uint8_t>((sublevelIDAndTileset_ & 0x60) >> 5);
    unknownRAM00BA_ = currentLevelType_;
    if (currentWorld_ == 0x07 && currentLevel_ == 0x03) {
        unknownRAM00BA_ = 0x03;
    }
}

uint8_t Game::LoadWorldAToDOverworldLevelHack(uint8_t a) {
    // SMBLL_LoadWorldAToDOverworldLevelHack ($0EC396), which SMB1 has no
    // counterpart for: worlds A-D reuse world 1-8's overworld sublevels
    // shifted by $1D, with two of them redirected outright. Only
    // overworld areas (tileset bits == $20) are remapped.
    if (currentWorld_ < 0x09) {
        return a;
    }
    if ((sublevelIDAndTileset_ & 0x60) != 0x20) {
        return a;
    }
    if (a == 0x1F) {
        return 0x09;
    }
    if (a == 0x1E) {
        return 0x1B;
    }
    return static_cast<uint8_t>(a + 0x1D);
}

void Game::SetGrowVineAtLevelEntranceFlag() {
    // CODE_0EC47E: bonus rooms ($0743) and areas $22/$23 start with a
    // vine -- $23 only when $42 is zero. SMB1's CODE_04C10B has one area
    // ($12) and no such guard.
    if (unknownRAM0743_ != 0) {
        growVineAtLevelEntranceFlag_ = 0x01;
        return;
    }
    if (unknownRAM00DB_ == 0x23) {
        if (static_cast<uint8_t>(scratch0042_ & 0xFF) == 0) {
            growVineAtLevelEntranceFlag_ = 0x01;
        }
        return;
    }
    if (unknownRAM00DB_ == 0x22) {
        growVineAtLevelEntranceFlag_ = 0x01;
    }
}

void Game::LoadLevelHeader() {
    // CODE_0EC3BD: resolve the sprite and object streams for the
    // sublevel and parse the two header bytes.
    pickupArea_ = sublevelIDAndTileset_; // not in the cartridge: the check catalogue's area (SmbPickups.inc)
    pickupVariant_ = hardModeActiveFlag_ != 0;
    currentLevelType_ = static_cast<uint8_t>((sublevelIDAndTileset_ & 0x60) >> 5);
    unknownRAM00BA_ = currentLevelType_;
    const uint8_t tilesetIndex = currentLevelType_;
    if (currentWorld_ == 0x07 && currentLevel_ == 0x03) {
        unknownRAM00BA_ = 0x03;
    }
    levelLoadScratch074F_ = LoadWorldAToDOverworldLevelHack(static_cast<uint8_t>(sublevelIDAndTileset_ & 0x1F));
    uint8_t y = static_cast<uint8_t>(bus_.Read8(kROM_LevelData_SpriteDataRelativePtrs + tilesetIndex) +
                                     levelLoadScratch074F_);
    spriteListDataPointer_ = static_cast<uint32_t>(bus_.Read8(kROM_LevelData_SpriteDataPtrs_Lo + y)) |
                             (static_cast<uint32_t>(bus_.Read8(kROM_LevelData_SpriteDataPtrs_Hi + y)) << 8) |
                             (kROM_LevelData_SpriteDataPtrs_Hi & 0xFF0000);
    y = static_cast<uint8_t>(bus_.Read8(kROM_LevelData_ObjectDataRelativePtrs + currentLevelType_) +
                             levelLoadScratch074F_);
    unknownRAM00DB_ = y;
    levelDataPointer_ = static_cast<uint32_t>(bus_.Read8(kROM_LevelData_ObjectDataPtrs_Lo + y)) |
                        (static_cast<uint32_t>(bus_.Read8(kROM_LevelData_ObjectDataPtrs_Hi + y)) << 8) |
                        (kROM_LevelData_ObjectDataPtrs_Hi & 0xFF0000);
    ApplyLevelSource(); // not in the cartridge: a content pack's area (Games/Common/LevelSource.h)
    // Header byte 0: bits 0-2 decoration type (>= 4 -> $0744 takes it and
    // the type becomes 0), bits 3-5 entrance position, bits 6-7 timer.
    uint8_t header0 = bus_.Read8(levelDataPointer_);
    uint8_t decoration = static_cast<uint8_t>(header0 & 0x07);
    if (decoration >= 0x04) {
        unknownRAM0744_ = decoration;
        decoration = 0;
    }
    unknownRAM0741_ = decoration;
    levelEntrancePositionIndex_ = static_cast<uint8_t>((header0 & 0x38) >> 3);
    unknownRAM0715_ = static_cast<uint8_t>((header0 & 0xC0) >> 6);
    // Header byte 1: bits 0-3 ground shape, bits 4-5 scenery, bits 6-7
    // platform variant (3 -> bonus-room flag, variant 0). SMBLL does not
    // fold scenery 1 to 0 the way SMB1's CODE_04C041 does.
    uint8_t header1 = bus_.Read8(levelDataPointer_ + 1);
    unknownRAM0727_ = static_cast<uint8_t>(header1 & 0x0F);
    unknownRAM0742_ = static_cast<uint8_t>((header1 & 0x30) >> 4);
    uint8_t variant = static_cast<uint8_t>((header1 & 0xC0) >> 6);
    if (variant == 0x03) {
        unknownRAM0743_ = variant;
        variant = 0;
    }
    unknownRAM0733_ = variant;
    SetGrowVineAtLevelEntranceFlag();
    levelDataPointer_ = (levelDataPointer_ & 0xFF0000) | ((levelDataPointer_ + 2) & 0xFFFF);
    unknownRAM0EE8_ = 0;
}

void Game::ApplyLevelSource() {
    // Not in the cartridge (docs/EDITOR_PLAN.md §2): a content pack may put
    // this area's streams elsewhere. Only the two pointers move; $DB, $BA and
    // the A-D remap stay the cartridge's, from the area byte, as the
    // hard-coded checks on them (bonus rooms, vine areas, 8-4) expect.
    // And the area's reskin (docs/EDITOR_PLAN.md, E6), before anything of
    // it is uploaded: on the ROM until the next area.
    reskin_ = options_.areaReskin
                  ? options_.areaReskin({sublevelIDAndTileset_, currentWorld_, currentLevel_, hardModeActiveFlag_ != 0, QueryPackLevel()})
                  : nullptr;
    Games::ApplyAreaReskin(bus_, ppu_, reskin_, reskinBanks_);
    if (reskin_.get() != reskinBoot_) ReskinBootGraphics();
    if (!options_.levelSource) {
        return;
    }
    SmbAreaStreams streams{levelDataPointer_, spriteListDataPointer_};
    options_.levelSource({sublevelIDAndTileset_, currentWorld_, currentLevel_, hardModeActiveFlag_ != 0, QueryPackLevel()},
                         streams);
    levelDataPointer_ = streams.objects;
    spriteListDataPointer_ = streams.sprites;
}

// ---------------------------------------------------------------------------
// CODE_0FF784: the level-load RAM wipe. SMBLL's lives in bank $0F, not
// with the rest of the engine -- see docs/SMBLL_PORT_PLAN.md 6.2.
// ---------------------------------------------------------------------------

void Game::ClearRAMPages(uint8_t upTo) {
    // **`upTo` bounds page 7 only.** The outer loop's body starts at
    // CODE_0FF78A: STX $07 and falls into the inner loop at CODE_0FF78C
    // without reloading Y, and the inner loop ends on `DEY / CPY #$FF`,
    // so Y is $FF on entry to every page after the first and pages 6..0
    // are wiped in full. That is why `LDY #$6F` is safe on a level load:
    // the lives, world and level it must keep live at $075A-$0760, in
    // page 7 above the bound. SMB1's CODE_039F3E has the identical shape
    // and §R7.5 of docs/SMB1_RENDERING_PLAN.md is what it cost to learn.
    for (int page = 7; page >= 0; --page) {
        const uint16_t base = static_cast<uint16_t>(page << 8);
        uint16_t end = static_cast<uint16_t>(base + 0xFF);
        if (page == 7) {
            end = static_cast<uint16_t>(base + upTo);
        } else if (page == 1) {
            end = static_cast<uint16_t>(base + 0x4F); // the stack is above it
        }
        WipeWRAM(base, end);
    }
    bus_.Write8(kStripeImageUploadTable, 0xFF);
    for (uint32_t i = 0; i < 5; ++i) {
        bus_.Write8(kContactSpriteAnimationFrame + i, 0x00);
    }
    WipeWRAM(0x0F40, 0x0FFF);
    // SMBLL drops SMB1's `$00DB == $21 -> INC $0E7F` prologue, its
    // mid-routine `$07FC -> $076A` copy, and the hard-mode reload from
    // $7FFB05 at the end. Only the top-score copy survives.
    if (unknownRAM0F0B_ != 0) {
        --unknownRAM0F0B_;
        if (unknownRAM0F0B_ == 0) {
            CopyTopScoreFromSRAM(); // JSL CODE_0FD085
        }
    }
}

} // namespace Games::SMBLL
