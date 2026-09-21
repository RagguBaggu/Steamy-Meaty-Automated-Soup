#include "Games/SMBLL/Game.h"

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
    unknownRAM0722_ = 0;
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
    unknownRAM0E67_ = 0x01;
    unknownRAM0BA5_ = 0x01; // SMB1 has no counterpart for this one
    UploadPlayerPose();     // JSR CODE_0DF700
    LoadLevelID();          // JSL CODE_0EC34C
    ++canFindHidden1upFlag_;
    ++unknownRAM0764_;
    ++unknownRAM0757_;
    ++gameMode_;
    useHardModeEnemyBehaviorFlag_ = hardModeActiveFlag_; // $07FB -> $076A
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
        unknownRAM075C_ = unknownRAM0E24_;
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
    if (levelEngineState000F_ == 0x06) {
        unknownRAM0EC8_ = 0;
    }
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

void Game::WipeWRAM(uint16_t from, uint16_t to) {
    for (uint32_t address = from; address <= to; ++address) {
        bus_.Write8(address, 0x00);
    }
}

} // namespace Games::SMBLL
