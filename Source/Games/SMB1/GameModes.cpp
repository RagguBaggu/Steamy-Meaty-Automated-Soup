#include <cstdio>
#include <cstdlib>

#include "Games/SMB1/Game.h"

#include "Randomizer/Inventory.h"
#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

// The game-mode state machines: SMB1_ProcessGameMode's four modes, the
// title screen, the shared level loader (CODE_038C25) that both the title
// screen and every level run through, the brightness fade, and the RAM
// wipes. Line numbers are SMB1/Routine_Macros_SMB1.asm's.

namespace Games::SMB1 {

namespace {

// TitleScreenMenuCursorStripeImage ($038853, SMAS arm), INCLUDING its
// leading length word and trailing $FFFF: CODE_038861 copies the whole
// thing over $1700.. so the length word becomes the stripe index.
// xxd-verified against rom/ at file offset 0x18853.
constexpr uint8_t kTitleScreenMenuCursorStripe[14] = {
    0x0C, 0x00,             // dw End-Start = 12 -> RAM_SMB1_Global_StripeImageUploadIndex
    0x02, 0x49, 0x80, 0x05, // VRAM $0249, vertical, 3 tiles
    0x2E, 0x12, 0x24, 0x10, 0x24, 0x10,
    0xFF, 0xFF,
};

// DATA_038EFA (USA bytes at $038EEC): VRAM offset of the 1P/2P marker
// row per menu index.
constexpr uint16_t kPlayerSelectMarkerOffset[2] = {0x0040, 0x0000};

// DATA_039D70 ($039D70, xxd-verified at 0x19D70): the initial
// RAM_SMB1_Level_SpriteOAMIndexTable (29 of its 33 bytes are copied).
constexpr uint8_t kInitialSpriteOAMIndexTable[33] = {
    0xD0, 0x00, 0x18, 0x30, 0x48, 0x60, 0x78, 0x90, 0xA8, 0xC0, 0xD8, 0xD8, 0xB0, 0xC0, 0x40, 0x44,
    0x48, 0x50, 0x54, 0x60, 0x68, 0x70, 0x78, 0x80, 0x88, 0x00, 0x08, 0x10, 0x18, 0x18, 0xFF, 0x23,
    0x58,
};

constexpr uint8_t kScreenDisplay_ForceBlank = 0x80;

} // namespace

// ---------------------------------------------------------------------------
// Shared helpers
// ---------------------------------------------------------------------------

uint16_t Game::StripeIndex() const {
    return bus_.Read16(kStripeImageUploadIndex);
}

void Game::SetStripeIndex(uint16_t index) {
    bus_.Write16(kStripeImageUploadIndex, index);
}

uint8_t Game::SplitByTens(uint8_t value) {
    // CODE_03883A: while A >= 10 { INC $E4; A -= 10 }.
    while (value >= 0x0A) {
        ++scratch00E4_;
        value = static_cast<uint8_t>(value - 0x0A);
    }
    return value;
}

void Game::CopyTopScoreFromSRAM() {
    // CODE_05C994: SRAM_SMB1_Global_TopScore* -> RAM_SMB1_TitleScreen_TopScore*.
    for (uint32_t x = 0; x < 6; ++x) {
        topScoreDigits_[x] = bus_.Read8(kSRAM_SMB1_TopScoreDigits + x);
    }
}

// CODE_05EE8B (line 35601): once a frame, if the current player has
// passed the top score, the top score becomes their score. The compare
// is a six-digit SBC chain from the ones digit up; only its final carry
// matters.
void Game::UpdateTopScore() {
    const uint32_t base = (currentCharacter_ != 0) ? 6u : 0u;
    bool carry = true;
    for (int digit = 5; digit >= 0; --digit) {
        SubWithBorrow(scoreDigits_[base + digit], topScoreDigits_[digit], carry);
    }
    if (!carry) {
        return; // BCC: still behind
    }
    for (uint32_t digit = 0; digit < 6; ++digit) {
        topScoreDigits_[digit] = scoreDigits_[base + digit];
    }
}

void Game::LoadSaveBufferIntoPlayerRAM() {
    // CODE_05C95B: the shell's $7FFB00 save chunk -> player RAM, then the
    // top score from SRAM.
    uint8_t world = bus_.Read8(kSaveBuffer + 0);
    currentWorld_ = world;
    otherPlayersWorld_ = world;
    uint8_t level = bus_.Read8(kSaveBuffer + 1);
    currentLevelNumberDisplay_ = level;
    otherPlayersLevelNumberDisplay_ = level;
    uint8_t sublevel = bus_.Read8(kSaveBuffer + 2);
    if (sublevel & 0x80) {
        ++sublevel;
    }
    currentLevel_ = sublevel;
    otherPlayersLevel_ = sublevel;
    playerCurrentLifeCount_ = bus_.Read8(kSaveBuffer + 3);
    otherPlayersLifeCount_ = bus_.Read8(kSaveBuffer + 4);
    uint8_t hardMode = bus_.Read8(kSaveBuffer + 5);
    hardModeActiveFlag_ = hardMode;
    // Not in the cartridge: a game has started, so the randomizer's level
    // shuffle may act from here on, both players starting in their slot.
    randoArmed_ = true;
    rando_ = {};
    unknownRAM0781_ = hardMode;
    CopyTopScoreFromSRAM();
}

void Game::CheckWhichControllersArePluggedIn() {
    // SMAS_CheckWhichControllersArePluggedIn ($0086F9, "Note: Call to
    // SMAS function"): the flags double as the $4218-relative port offset
    // each player polls (0 or 2). Reads the serial ports the way the
    // original does; Soup::Input doesn't model $4016/$4017 reads, so the
    // bus's open value gives "port 1 plugged in, port 2 not".
    uint8_t port1 = static_cast<uint8_t>(((bus_.Read8(0x4016) & 0x01) ^ 0x01) << 1);
    bus_.Write8(kSRAM_Controller1PluggedInFlag, port1);
    uint8_t port2 = static_cast<uint8_t>((bus_.Read8(0x4017) & 0x01) << 1);
    bus_.Write8(kSRAM_Controller2PluggedInFlag, port2);
}

void Game::ClearRAMPages(uint8_t upTo) {
    // CODE_039F3E (line 3954): clears WRAM pages 7..0, resets the stripe
    // table and a few flags, and once the $0F0B countdown expires
    // reloads the hard-mode flag from the save buffer.
    //
    // `upTo` bounds **page 7 only**. The outer loop's body starts at
    // `CODE_039F4E: STX $07` and falls into the inner loop at
    // CODE_039F50 without reloading Y, and the inner loop ends on `DEY /
    // CPY #$FF`, so Y is $FF on entry to every page after the first and
    // pages 6..0 are wiped in full. That is exactly why `LDY #$4B` is
    // safe to call on every level load: the lives, world and level the
    // load must preserve live at $075A-$0760, in page 7 above the bound.
    // (The NES original's InitializeMemory has the same shape, with a
    // `cpy #$60` stack guard where this uses #$50.)
    //
    // Treating `upTo` as the bound for every page left $xx4C-$xxFF of
    // pages 0-6 stale across level loads, which is a lot of state: the
    // bullet-shooter ring buffer at $026B-$0282 (phantom cannons in the
    // next level), $06CC (a "late stage" flag that is INC'd further down
    // this very routine's caller and so has to start at zero), and the
    // player and pipe bookkeeping between $0250 and $02FF.
    if (unknownRAM00DB_ == 0x21) {
        ++fadeDirection_;
    }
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
    useHardModeEnemyBehaviorFlag_ = hardModeActiveFlag_;
    WipeWRAM(0x0F40, 0x0FFF);
    if (unknownRAM0F0B_ != 0) {
        --unknownRAM0F0B_;
        if (unknownRAM0F0B_ == 0) {
            uint8_t hardMode = bus_.Read8(kSaveBuffer + 5);
            unknownRAM07FB_ = hardMode;
            useHardModeEnemyBehaviorFlag_ = hardMode;
            hardModeActiveFlag_ = hardMode;
            CopyTopScoreFromSRAM();
        }
    }
}

void Game::HideAllSpritesUnconditionally() {
    // CODE_0385F8: every OAM slot's Y to $F0 and its tile-size byte to 0.
    for (uint32_t slot = 0; slot < 128; ++slot) {
        bus_.Write8(kOAMBuffer + slot * 4 + 1, 0xF0);
        bus_.Write8(kOAMTileSizeBuffer + slot * 4, 0x00);
    }
}

void Game::HideAllSprites() {
    // CODE_0385F3: with $0E67 set only the fixed player/status slots
    // ($14, $15, $2C-$33) are hidden (CODE_03866C).
    if (unknownRAM0E67_ != 0) {
        static constexpr uint8_t kSlots[10] = {0x14, 0x15, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33};
        for (uint8_t slot : kSlots) {
            bus_.Write8(kOAMBuffer + slot * 4 + 1, 0xF0);
        }
        return;
    }
    HideAllSpritesUnconditionally();
}

void Game::ClearOAMBuffer() {
    // CODE_03C343: same effect as CODE_0385F8, walked as two halves.
    HideAllSpritesUnconditionally();
}

void Game::HideMosaicFadeSprites() {
    // CODE_03C35C: OAM slots $34-$3B (Y = $D0..$EC step 4) to Y $F0.
    for (uint32_t y = 0xD0; y < 0xF0; y += 4) {
        bus_.Write8(kOAMBuffer + y + 1, 0xF0);
    }
}

void Game::UploadSpriteGFX() {
    // SMB1_UploadSpriteGFX ($04ED2E): the sprite global tiles to $6000.
    bus_.Write8(0x2115, 0x80);
    SetVRAMAddress(0x6000);
    RunDMA(0, 0x01, 0x18, kROM_GFX_Sprite_GlobalTiles, 0x4000);
}

void Game::ClearTilemapsAfterFadeOut() {
    // CODE_048000 (line 18905): fills BG2's first tilemap ($0800, 1024
    // words) and BG1's whole tilemap ($0000, 2048 words) with tile $0024,
    // and BG3's tilemap from $5878 (the rows under the status bar, $788
    // words) with $0028 -- each as a fixed-source DMA pair from the byte
    // at $0000 (low bytes with the VRAM increment on the low write, then
    // high bytes with it on the high write).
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

void Game::ResetAfterFadeOut() {
    // CODE_03C36E: re-upload the sprite tiles and clear the per-level
    // display state; remember the player's position for the death/pipe
    // re-entry unless $0E66 asked not to.
    UploadSpriteGFX();
    unknownRAM0BA5_ = 0;
    gameOverBlinkingCursorPos_ = 0;
    unknownRAM0ED1_ = 0;
    unknownRAM0E40_ = 0;
    unknownRAM0E41_ = 0;
    skidDustFrame_[0] = 0; // STZ $0E42: only the first puff counter
    enableLayer3BGFlag_ = 0;
    if (unknownRAM0E66_ == 0) {
        bus_.Write8(0x0003B8, playerYPosLo_);
        bus_.Write8(0x0003AD, playerXPosLo_);
    } else {
        unknownRAM0E66_ = 0;
    }
    unknownRAM000E_ = 0;
}

void Game::FadeStep() {
    // CODE_03C29E (line 9535), run instead of the game logic while
    // RAM_SMB1_Global_FadeDirection is nonzero: 1 = fade out (brightness
    // mirror to 0, then forced blank + tilemap/OAM clears, or back to the
    // SMAS title when a demo was running), 2 = fade in (to $0F, running
    // the level engine once first).
    if (fadeDirection_ & 0x01) {
        if (!(screenDisplayRegisterMirror_ & 0x80)) {
            bool finished = false;
            if (unknownRAM1680_ != 0 && screenDisplayRegisterMirror_ == 0) {
                finished = true;
            } else {
                --screenDisplayRegisterMirror_;
                finished = (screenDisplayRegisterMirror_ == 0);
            }
            if (!finished) {
                goto mosaic;
            }
            // CODE_03C2B8
            bus_.Write8(0x2100, kScreenDisplay_ForceBlank);
            screenDisplayRegisterMirror_ = kScreenDisplay_ForceBlank;
            bus_.Write8(0x420C, 0x00);
            hdmaEnableMirror_ = 0;
            unknownRAM0B75_ = 0;
            unknownRAM1680_ = 0;
            if (bus_.Read8(kSRAM_RunningDemoFlag) != 0) {
                // JML SMAS_CopyOfResetToSMASTitleScreen_Main ($0EC8 clear)
                // or SMAS_ResetToSMASTitleScreen_Main: both hand control
                // back to the shell.
                exitToShellRequested_ = true;
                return;
            }
            ClearTilemapsAfterFadeOut();
            ClearOAMBuffer();
            ResetAfterFadeOut();
        }
        // CODE_03C2E9
        fadeDirection_ = 0;
        unknownRAM0774_ = 0x01;
    } else {
        // CODE_03C2F3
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
    // CODE_03C31F
    if (enableMosaicFadesFlag_ != 0) {
        ClearOAMBuffer();
        mosaicSizeAndBGEnableMirror_ = static_cast<uint8_t>(((screenDisplayRegisterMirror_ ^ 0x0F) << 4) | 0x0F);
        HideMosaicFadeSprites();
        if (screenDisplayRegisterMirror_ == 0x0F) {
            enableMosaicFadesFlag_ = 0;
        }
    }
}

// ---------------------------------------------------------------------------
// SMB1_ProcessGameMode (line 765) -> DATA_03854D.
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

// GameMode02_Cutscene and GameMode03_GameOverScreen live in
// Cutscene.cpp, which owns both of their state tables.

// ---------------------------------------------------------------------------
// Title screen: SMB1_GameMode00_TitleScreen (line 947) -> DATA_0386AC.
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
        case 1: LevelLoader(); break;
        case 2: TitleScreen_State02_StartTitleMusic(); break;
        case 3: TitleScreen_State03_Menu(); break;
        default: break;
    }
    // SMAS arm: while the shell's attract demo runs, every sound request
    // is dropped; otherwise only the music request is (the title music
    // is written to the port directly by state 2).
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
    // CODE_039D91 (line 3738).
    screenDisplayRegisterMirror_ = kScreenDisplay_ForceBlank;
    bus_.Write16(kPaletteMirror + 0x81 * 2, 0x7FFF); // SMB1_PaletteMirror[$81]
    ++updateEntirePaletteFlag_;
    bus_.Write16(kStripeImageUploadTable, 0xFFFF);
    bgModeAndTileSizeSettingMirror_ = 0x09;
    mainScreenLayersMirror_ = 0x10;
    colorMathSelectAndEnableMirror_ = 0x20;
    fixedColorDataMirror_ = {0x20, 0x40, 0x80};
    // Wipe nearly everything ($FE) unless the top score is a valid set
    // of digits and the RAM-initialised marker is in place, in which case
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
    ClearRAMPages(0x6F); // this one zeroes CurrentWorld/Level: the title always shows 1-1
    timers0788_[0x2A] = 0x18; // RAM_SMB1_TitleScreen_WaitBeforePlayingDemo
    LoadLevelID();
    Level_State00_InitializeLevelPreview();
    fadeDirection_ = 0;
}

void Game::TitleScreen_State02_StartTitleMusic() {
    // CODE_039EBA (line 3882): the title music goes straight to APU port
    // 2 (the mode-00 tail clears the MusicCh1 request every frame).
    if (bus_.Read8(0x2142) != kLevelMusic_SMB1TitleScreen) {
        CheckWhichControllersArePluggedIn();
        bus_.Write8(0x2142, kLevelMusic_SMB1TitleScreen);
    }
    // CODE_039ECA
    unknownRAM0757_ = 0x01;
    playerCurrentSize_ = 0x01;
    unknownRAM077F_ = 0x01;
    freeMovementDebugFlag_ = 0;
    Level_State02_EnterLevel();
}

void Game::TitleScreen_ResetTopScore() {
    // CODE_0386E6 ("Note: Some code that resets the high score"): A+L+R
    // held with B on either pad.
    for (uint32_t x = 0; x < 6; ++x) {
        bus_.Write8(kSRAM_SMB1_TopScoreDigits + x, 0x00);
        topScoreDigits_[x] = 0;
    }
    soundCh1_ = kSound0060_EchoSpinJumpKill;
    TitleScreen_RestartTitle();
}

void Game::TitleScreen_RestartTitle() {
    // CODE_0387C1: back to state 0 behind a fade-out.
    gameMode_ = 0;
    currentState_ = 0;
    copyOfDisableSpriteOAMResetFlag_ = 0;
    fadeDirection_ = 0x01;
    ++unknownRAM0774_;
}

// CODE_038883 (line 1360): the attract demo's canned controller script.
// Two parallel tables -- one hold time per entry, one button set -- and
// $07FB picks which of the two scripts runs. $0717 is the index, $0718
// the frames left on the current entry; a hold time of 0 ends the demo.
//
// Bank $05's -$51 region: the four tables are at $05EDDF/$05EDF4/
// $05EE0A/$05EE21, not at their labels (content-searched in rom/, which
// also confirms the USA build takes the `else` arm of
// (!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB1_E) here).
bool Game::TitleScreen_ReadDemoInput() {
    // DATA_05EE30 / DATA_05EE45 / DATA_05EE5B / DATA_05EE72, transcribed
    // as one run because neither hold-time table has a terminator of its
    // own: each one's index walks off the end into the first byte of the
    // next table, which is the $00 that stops the demo. (Same shape as
    // DATA_03EE8E's 97-byte run in the sprite draw engine.)
    static constexpr uint8_t kDemoScript[91] = {
        0x58, 0x01, 0x80, 0x02, 0x81, 0x41, 0x80, 0x01, 0x42, 0xC2, 0x02,
        0x80, 0x41, 0xC1, 0x41, 0xC1, 0x01, 0xC1, 0x01, 0x02, 0x80, 0x00,
        0x9B, 0x10, 0x18, 0x05, 0x2C, 0x20, 0x1C, 0x0E, 0x60, 0x10, 0x20,
        0x28, 0x30, 0x20, 0x10, 0x80, 0x20, 0x30, 0x2C, 0x01, 0xFF, 0x00,
        0x01, 0x80, 0x01, 0x02, 0x01, 0x80, 0x01, 0x80, 0x01, 0x02, 0x80,
        0x02, 0x80, 0x01, 0x80, 0x01, 0x80, 0x01, 0x80, 0x01, 0x02, 0x01,
        0x00, 0xA0, 0x08, 0x08, 0x40, 0x30, 0x10, 0x08, 0x10, 0x18, 0x1C,
        0x20, 0x58, 0x10, 0x40, 0x38, 0x40, 0x20, 0x50, 0x30, 0x30, 0x48,
        0x80, 0xFF, 0x00,
    };
    constexpr uint8_t kButtons0 = 0;   // DATA_05EE30
    constexpr uint8_t kFrames0 = 21;   // DATA_05EE45
    constexpr uint8_t kButtons1 = 43;  // DATA_05EE5B
    constexpr uint8_t kFrames1 = 66;   // DATA_05EE72

    uint8_t index = ReadRam(0x0717);
    const uint8_t buttons = unknownRAM07FB_ != 0 ? kButtons1 : kButtons0;
    const uint8_t frames = unknownRAM07FB_ != 0 ? kFrames1 : kFrames0;
    if (ReadRam(0x0718) == 0) {
        // A new entry. The INX happens before the index is used, so
        // entry 0 of either hold-time table is a dummy that is never
        // read -- both are $00, which would end the demo immediately.
        ++index;
        WriteRam(0x0717, index);
        const uint8_t hold = kDemoScript[frames + index];
        WriteRam(0x0718, hold);
        if (hold == 0) {
            return true; // SEC: the demo is over
        }
    }
    // CODE_0388A4: hold this entry's buttons for one more frame.
    controllerHold1_[0] = kDemoScript[buttons + index];
    WriteRam(0x0718, static_cast<uint8_t>(ReadRam(0x0718) - 1));
    return false; // CLC
}

void Game::SetCurrentWorld(uint8_t world) {
    // CODE_038846: CurrentWorld/OtherPlayersWorld, then the save buffer
    // overrides everything (CODE_05C95B).
    currentWorld_ = world;
    otherPlayersWorld_ = world;
    LoadSaveBufferIntoPlayerRAM();
}

void Game::TitleScreen_StartGame() {
    // CODE_0387D3 (line 1187): Start on the menu.
    if (timers0788_[0x2A] == 0) {
        TitleScreen_RestartTitle();
        return;
    }
    soundCh3_ = kSound0063_Correct;
    // (Standalone-build file-select/erase branches don't exist here.)
    SetCurrentWorld(bus_.Read8(kSRAM_InitialSelectedWorld));
    CampaignStart(); // not in the cartridge: a pack's campaign, from the file's place (Campaign.cpp)
    unknownRAM0E67_ = 0x01;
    UploadPlayerPose();
    LoadLevelID();
    ++canFindHidden1upFlag_;
    ++unknownRAM0764_;
    ++unknownRAM0757_;
    ++gameMode_;
    useHardModeEnemyBehaviorFlag_ = hardModeActiveFlag_;
    currentState_ = 0;
    timers0788_[0x2A] = 0;
    unknownRAM07DA_.fill(0);
    scratch00E4_ = 0;
    unknownRAM07DA_[5] = SplitByTens(playerCurrentCoinCount_); // $07DF
    unknownRAM07DA_[4] = scratch00E4_;                          // $07DE
    scratch00E4_ = 0;
    unknownRAM07DA_[11] = SplitByTens(unknownRAM06BB_);         // $07E5
    unknownRAM07DA_[10] = scratch00E4_;                         // $07E4
    unknownRAM0E1A_ = 0x01;
}

void Game::TitleScreen_State03_Menu() {
    // CODE_0386B4 (line 976): the 1P/2P menu (SMAS arms throughout).
    const uint8_t press1Either = static_cast<uint8_t>(controllerPress1_[0] | controllerPress1_[1]);
    bool runningDemo = bus_.Read8(kSRAM_RunningDemoFlag) != 0;

    // Start on a pad-2-only setup with the cursor on "1 PLAYER" is refused.
    if (bus_.Read8(kSRAM_Controller1PluggedInFlag) == 0 && bus_.Read8(kSRAM_Controller2PluggedInFlag) != 0 &&
        (controllerPress1_[1] & kPad1_Start)) {
        if (twoPlayerGameFlag_ == 0 && timers0788_[0x2A] != 0) {
            soundCh3_ = kSound0063_Wrong;
            BufferTitleScreenMenuCursor(); // CODE_0387A1
            goto afterCursor;
        }
        TitleScreen_StartGame(); // CODE_0386E3 -> CODE_0387D3
        return;
    }
    // CODE_0386D9
    if (press1Either & kPad1_Start) {
        TitleScreen_StartGame();
        return;
    }
    // CODE_03871A
    if (!runningDemo) {
        for (int pad = 0; pad < 2; ++pad) {
            if (controllerHold2_[static_cast<size_t>(pad)] == (kPad2_A | kPad2_L | kPad2_R) &&
                controllerHold1_[static_cast<size_t>(pad)] == kPad1_B) {
                TitleScreen_ResetTopScore();
                return;
            }
        }
        // CODE_03873C
        if (!(bus_.Read8(kSaveBuffer + 6) & 0x80)) {
            timers0788_[0x2A] = 0x40;
            goto afterCursor; // CODE_0387A4
        }
        // CODE_038749
        if (press1Either & (kPad1_Up | kPad1_Down | kPad1_Select)) {
            // CODE_03875F ("Note: Code that moves the title screen menu cursor.")
            if (timers0788_[0x2A] == 0) {
                TitleScreen_RestartTitle();
                return;
            }
            timers0788_[0x2A] = 0x18;
            uint8_t twoPlayerFlag = bus_.Read8(kSaveBuffer + 6);
            if (!(twoPlayerFlag & 0x80)) {
                twoPlayerGameFlag_ = twoPlayerFlag;
                BufferTitleScreenMenuCursor(); // CODE_0387A1
                goto afterCursor;
            }
            // CODE_038774
            uint8_t selection;
            if (press1Either & kPad1_Select) {
                selection = static_cast<uint8_t>(twoPlayerGameFlag_ ^ 0x01);
            } else {
                uint8_t updown = static_cast<uint8_t>(press1Either & (kPad1_Up | kPad1_Down));
                if (updown == 0) {
                    BufferTitleScreenMenuCursor();
                    goto afterCursor;
                }
                selection = static_cast<uint8_t>((updown ^ kPad1_Up) >> 3); // Up -> 0, Down -> 1
                if (selection == twoPlayerGameFlag_) {
                    BufferTitleScreenMenuCursor();
                    goto afterCursor;
                }
            }
            // CODE_038799
            twoPlayerGameFlag_ = selection;
            soundCh3_ = kSound0063_Coin;
            BufferTitleScreenMenuCursor();
            goto afterCursor;
        }
    }
    // CODE_038753
    if (timers0788_[0x2A] != 0) {
        goto afterCursor;
    }
    if (TitleScreen_ReadDemoInput()) {
        TitleScreen_RestartTitle();
        return;
    }
    goto runLevel;

afterCursor:
    // CODE_0387A4
    controllerHold1_[0] = 0;
runLevel:
    // CODE_0387A7: the level engine runs behind the menu (demo playback);
    // only its sound-effect channel 3 request survives the frame.
    {
        uint8_t savedCh3 = soundCh3_;
        Gameplay();
        soundCh1_ = 0;
        soundCh2_ = 0;
        soundCh3_ = savedCh3;
    }
    if (playerCurrentState_ != 0x06) {
        return; // CODE_038839
    }
    unknownRAM0EC8_ = 0;
    TitleScreen_RestartTitle();
}

void Game::BufferTitleScreenMenuCursor() {
    // CODE_038861 (line 1326, SMAS arm): the cursor stripe is copied over
    // $1700.. wholesale (its length word lands in the stripe index), then
    // the cursor tile is moved to the "2 PLAYER" row when selected.
    for (uint32_t i = 0; i < sizeof(kTitleScreenMenuCursorStripe); ++i) {
        bus_.Write8(kStripeImageUploadIndex + i, kTitleScreenMenuCursorStripe[i]);
    }
    if (twoPlayerGameFlag_ != 0) {
        bus_.Write16(kStripeImageUploadTable + 0x02 * 2, 0x1024); // [$02]: blank
        bus_.Write16(kStripeImageUploadTable + 0x04 * 2, 0x122E); // [$04]: cursor
    }
}

void Game::BufferPlayerSelectMarker() {
    // CODE_038EBD (line 2340, SMAS arm): an RLE stripe of blank tiles at
    // VRAM $024A (+$40 for the second row) over the unselected menu line.
    uint16_t y = static_cast<uint16_t>(bus_.Read8(kSaveBuffer + 6) & 0x01);
    uint16_t x = StripeIndex();
    uint16_t vram = static_cast<uint16_t>(0x024A + kPlayerSelectMarkerOffset[y]);
    bus_.Write8(kStripeImageUploadTable + x + 0, static_cast<uint8_t>(vram >> 8)); // XBA: big-endian header
    bus_.Write8(kStripeImageUploadTable + x + 1, static_cast<uint8_t>(vram & 0xFF));
    bus_.Write8(kStripeImageUploadTable + x + 2, 0x40);
    bus_.Write8(kStripeImageUploadTable + x + 3, 0x18);
    bus_.Write16(kStripeImageUploadTable + x + 4, 0x0024);
    bus_.Write16(kStripeImageUploadTable + x + 6, 0xFFFF);
    SetStripeIndex(static_cast<uint16_t>(x + 6));
}

// ---------------------------------------------------------------------------
// Level: SMB1_GameMode01_Level (line 6188) -> DATA_03AD68.
// ---------------------------------------------------------------------------

void Game::GameMode01_Level() {
    switch (currentState_) {
        case 0: Level_State00_InitializeLevelPreview(); break;
        case 1: LevelLoader(); break;
        case 2: Level_State02_EnterLevel(); break;
        case 3: Level_State03_Gameplay(); break;
        default: break;
    }
}

uint8_t Game::ReadLevelIDByte() {
    // CODE_04C01F (line 23327): SMB1_LevelData_LevelIDsAndTileset[world][level];
    // worlds past 8 wrap to 1-1.
    if (currentWorld_ >= 8) {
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
    // CODE_04C00B (line 23312).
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
}

void Game::SetGrowVineAtLevelEntranceFlag() {
    // CODE_04C10B: bonus rooms ($0743) and area $12 start with a vine.
    if (unknownRAM0743_ != 0 || unknownRAM00DB_ == 0x12) {
        growVineAtLevelEntranceFlag_ = 0x01;
    }
}

void Game::LoadLevelHeader() {
    // CODE_04C041 (line 23349): resolve the sprite and object streams for
    // the sublevel, classify the area, and parse the two header bytes.
    pickupArea_ = sublevelIDAndTileset_; // not in the cartridge: the check catalogue's area (SmbPickups.inc)
    unknownRAM00BA_ = 0;
    currentLevelType_ = static_cast<uint8_t>((sublevelIDAndTileset_ & 0x60) >> 5);
    levelLoadScratch074F_ = static_cast<uint8_t>(sublevelIDAndTileset_ & 0x1F);
    uint8_t y = static_cast<uint8_t>(bus_.Read8(kROM_LevelData_SpriteDataRelativePtrs + currentLevelType_) + levelLoadScratch074F_);
    spriteListDataPointer_ = static_cast<uint32_t>(bus_.Read8(kROM_LevelData_SpriteDataPtrs_Lo + y)) |
                             (static_cast<uint32_t>(bus_.Read8(kROM_LevelData_SpriteDataPtrs_Hi + y)) << 8) |
                             (kROM_LevelData_SpriteDataPtrs_Lo & 0xFF0000);
    y = static_cast<uint8_t>(bus_.Read8(kROM_LevelData_ObjectDataRelativePtrs + currentLevelType_) + levelLoadScratch074F_);
    unknownRAM00DB_ = y;
    if (y >= 0x1C) {
        unknownRAM00BA_ = 3;
    } else if (y >= 0x19) {
        unknownRAM00BA_ = 2;
    } else if (y >= 0x03) {
        unknownRAM00BA_ = 1;
    } else if (y >= 0x02) {
        unknownRAM00BA_ = 3; // $DB == 2 falls through all three INCs
    }
    levelDataPointer_ = static_cast<uint32_t>(bus_.Read8(kROM_LevelData_ObjectDataPtrs_Lo + y)) |
                        (static_cast<uint32_t>(bus_.Read8(kROM_LevelData_ObjectDataPtrs_Hi + y)) << 8) |
                        (kROM_LevelData_ObjectDataPtrs_Lo & 0xFF0000);
    ApplyLevelSource(); // not in the cartridge: a content pack's area (Games/Common/LevelSource.h)
    // Header byte 0: bits 0-2 scenery type (>= 4 -> $0744 = bit 2, type
    // 0), bits 3-5 entrance position, bits 6-7 timer setting.
    uint8_t header0 = bus_.Read8(levelDataPointer_);
    uint8_t scenery = static_cast<uint8_t>(header0 & 0x07);
    if (scenery >= 0x04) {
        unknownRAM0744_ = static_cast<uint8_t>(scenery & 0x04);
        scenery = 0;
    }
    unknownRAM0741_ = scenery;
    levelEntrancePositionIndex_ = static_cast<uint8_t>((header0 & 0x38) >> 3);
    unknownRAM0715_ = static_cast<uint8_t>((header0 & 0xC0) >> 6);
    // Header byte 1: bits 0-3 ground shape, bits 4-5 decoration (1 -> 0),
    // bits 6-7 platform variant (3 -> bonus-room flag, variant 0).
    uint8_t header1 = bus_.Read8(levelDataPointer_ + 1);
    unknownRAM0727_ = static_cast<uint8_t>(header1 & 0x0F);
    uint8_t decoration = static_cast<uint8_t>((header1 & 0x30) >> 4);
    if (decoration == 0x01) {
        decoration = 0;
    }
    unknownRAM0742_ = decoration;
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
    // this area's streams elsewhere. Only the two pointers move; $DB and $BA
    // stay the cartridge's, from the area byte, as the hard-coded checks on
    // them (bonus rooms, vine areas) expect.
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

uint8_t Game::ComputeRightEdgeScreen() {
    // CODE_03AF0F (line 6421): $071D = $071C - 1 (with borrow), $071B =
    // $071A + carry; returns $071B.
    uint16_t sum = static_cast<uint16_t>(unknownRAM071C_ + 0xFF);
    unknownRAM071D_ = static_cast<uint8_t>(sum & 0xFF);
    unknownRAM071B_ = static_cast<uint8_t>(layer1XPosHi_ + (sum >> 8));
    return unknownRAM071B_;
}

void Game::Level_State00_InitializeLevelPreview() {
    // SMB1_Level_State00_InitializeLevelPreview (line 3793).
    if (gameMode_ == 0x01) levelIntro_ = true; // not in the cartridge: the level's intro (AP2 2c), even another game's
    if (gameMode_ == 0x01 && HostForeignLevel()) return; // not in the cartridge: another game's level (Foreign.cpp)
    if (gameMode_ == 0x01) RandoCharacterAtLevelStart(); // and the slot's character (Randomizer.cpp)
    if (currentWorld_ >= 8) {
        LoadLevelID();
    }
    ClearRAMPages(0x4B);
    // `$0254` (DisableAutoPaletteUpdate) is set by CODE_05CC46 when the
    // player walks into the castle, so CODE_05CC6C can fade the player's
    // palette row to black without CODE_049A88 putting it straight back,
    // and nothing in the disassembly ever clears it explicitly. This wipe
    // is the clear: $0254 is in page 2, and the `$4B` above bounds page 7
    // alone. A deliberate deviation used to zero it here because the wipe
    // was under-clearing, which is what left Mario pitch black for the
    // rest of the run after his first castle; with ClearRAMPages correct
    // the ROM's own behaviour handles it and the deviation is gone.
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
    if (useHardModeEnemyBehaviorFlag_ != 0) {
        lateStage = true;
    } else if (currentWorld_ >= 4) {
        lateStage = (currentWorld_ != 4) || (currentLevelNumberDisplay_ >= 2); // "set when entering level 5-3"
    }
    if (lateStage) {
        ++useLateStageSpriteBehaviorFlag_;
    }
    if (currentStartingScreen_ != 0) {
        levelEntrancePositionIndex_ = 0x02;
    }
    if (unknownRAM00DB_ != 0x21 && unknownRAM00DB_ != 0x02) {
        musicCh1_ = kLevelMusic_MusicFade;
    }
    fadeDirection_ = 0x01;
    ++currentState_;
}

void Game::Level_State02_EnterLevel() {
    GuestForget(); // not in the cartridge: a new level's guests are its own
    // CODE_039ED8 (line 3899): fade in, clear the sprite tables, seed the
    // OAM slot table, and hand over to gameplay.
    fadeDirection_ = 0x02;
    screenDisplayRegisterMirror_ = 0;
    unknownRAM0774_ = 0;
    WipeWRAM(0x0300, 0x03FF); // RAM_SMB1_Level_BridgeSpr_SpriteSlotExistsFlag,y for all y
    unknownRAM0759_ = 0;
    unknownRAM0769_ = 0;
    unknownRAM0728_ = 0;
    unknownRAM03A0_ = 0xFF;
    bus_.Write8(kStripeImageUploadTable, 0xFF);
    // LSR $0778 / ROL $0778 around bit 0 of $071A: bit 0 <- $071A & 1.
    unknownRAM0778_ = static_cast<uint8_t>((unknownRAM0778_ & 0xFE) | (layer1XPosHi_ & 0x01));
    bus_.Write8(0x000B43, 0x38);
    bus_.Write8(0x000B42, 0x48);
    bus_.Write8(0x000B41, 0x58);
    for (uint32_t x = 0; x <= 0x1C; ++x) {
        bus_.Write8(kSpriteOAMIndexTable + x, kInitialSpriteOAMIndexTable[x]);
    }
    // CODE_03A294 (RTS) and CODE_03A28F:
    unknownRAM06C9_ = 0xFF;
    ++copyOfDisableSpriteOAMResetFlag_;
    // Not in the cartridge (Options::pendingStar): the counted box's Starman,
    // taken as the level is entered and given as play begins, as a detour's
    // ForeignStart::star is.
    if (options_.pendingStar) {
        options_.pendingStar = false;
        foreignStar_ = true;
        startEffectsUsed_.push_back(Randomizer::InventoryPendingKind(0, Randomizer::kInventoryStarman));
    }
    ++currentState_;
}

void Game::Level_State03_Gameplay() {
    if (foreignStar_ && playerCurrentState_ == 0x08) ForeignStarAtStart(); // not in the cartridge (Foreign.cpp)
    // CODE_03AD70: the controller-type remap, then the level engine.
    ApplyControllerTypeRemap();
    Gameplay();
}

// ---------------------------------------------------------------------------
// The shared level loader: CODE_038C25 (line 1975) -> DATA_038C2D, stepping
// on $073C. The title screen enters it with GameMode 0 (it draws level
// 1-1 behind the logo), levels with GameMode 1, the game-over screen
// with 3. CODE_038F1A = "next sub-state", CODE_038F23 = "loader done,
// next game-mode state".
// ---------------------------------------------------------------------------

void Game::LevelLoader() {
    switch (unknownRAM073C_) {
        case 0x00: LevelLoader_Sub00(); break;
        case 0x01: LevelLoader_Sub01_Palette(); break;
        case 0x02: LevelLoader_Sub02_StatusBarText(); break;
        case 0x03: LevelLoader_Sub03_WorldNumber(); break;
        case 0x04: LevelLoader_Sub04_PreviewText(); break;
        case 0x05: LevelLoader_Sub05_Wait(); break;
        case 0x06: LevelLoader_Sub06_LevelPreview(); break;
        case 0x07:
            LevelPreviewIntro(); // not in the cartridge (AP2 2c)
            LevelLoader_Sub05_Wait();
            break;
        case 0x08: LevelLoader_Sub08_BufferColumns(); break;
        case 0x09: LevelLoader_Sub09_ScreenSetup(); break;
        case 0x0A: LevelLoader_Sub0A_BackAreaColor(); break;
        case 0x0B: ++unknownRAM073C_; break; // CODE_038C8C
        case 0x0C: LevelLoader_Sub0C_TitleLogo(); break;
        case 0x0D: LevelLoader_Sub0D_TitleMenu(); break;
        case 0x0E: LevelLoader_Sub0E_Finish(); break;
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

void Game::LevelLoader_Sub00() {
    // CODE_038C4B.
    if (gameMode_ != 0) {
        stripeImageToUpload_ = 0; // ("Note: This LDX.b #$03 is not used")
        updateEntirePaletteFlag_ = 0x01;
    }
    ++unknownRAM073C_; // CODE_038F1A
}

void Game::LevelLoader_Sub01_Palette() {
    // CODE_038C5D: build the palette as if small Mario with $0744 = 2.
    uint8_t saved0744 = unknownRAM0744_;
    uint8_t savedPowerUp = playerCurrentPowerUp_;
    playerCurrentPowerUp_ = 0;
    unknownRAM0744_ = 0x02;
    SetLevelPalette();
    playerCurrentPowerUp_ = savedPowerUp;
    unknownRAM0744_ = saved0744;
    ++unknownRAM073C_;
}

void Game::LevelLoader_Sub02_StatusBarText() {
    // CODE_038C90.
    BufferStatusBarText(0);
    ++unknownRAM073C_;
}

void Game::BufferWorldNumberStripe(uint16_t index, uint8_t world, uint8_t level, uint8_t hardMode) {
    // The 4-tile "w-l" stripe at VRAM $5872 (BG3, the status bar's WORLD
    // field): blank, world+1, '-', level+1, all property $20; a hard-mode
    // game replaces the blank with tile $2A. Shared by CODE_038C98,
    // CODE_038D0C (other player) and CODE_0492E7.
    // SOUP_SMB1_TEXT=1: report every "WORLD w-l" stripe as it is built.
    // The digits themselves are a faithful copy of CODE_038C98, and a
    // sweep of all 32 levels entered directly writes the right tiles into
    // VRAM $5872 every time -- so a missing level digit has to come from
    // the values arriving here, and the one path a direct level jump does
    // not exercise is the shell's file-select (which is what fills
    // SRAM $700009 -> $7FFB01 -> CurrentLevelNumberDisplay).
    {
        static const bool watch = std::getenv("SOUP_SMB1_TEXT") != nullptr;
        if (watch) {
            std::fprintf(stderr,
                         "SMB1TEXT world=%02X level=%02X -> tiles %02X '-' %02X   "
                         "$0E24=%02X CurrentLevel=%02X  SRAM $700008=%02X $700009=%02X  "
                         "$7FFB00=%02X $7FFB01=%02X $7FFB02=%02X  BRI=%02X palFlag=%02X\n",
                         world, level, static_cast<uint8_t>(world + 1),
                         static_cast<uint8_t>(level + 1), unknownRAM0E24_, currentLevel_,
                         bus_.Read8(0x700008), bus_.Read8(0x700009), bus_.Read8(0x7FFB00),
                         bus_.Read8(0x7FFB01), bus_.Read8(0x7FFB02),
                         screenDisplayRegisterMirror_, updateEntirePaletteFlag_);
            std::fflush(stderr);
        }
    }
    uint32_t t = kStripeImageUploadTable + index;
    bus_.Write16(t + 0x00, 0x7258);
    bus_.Write16(t + 0x02, 0x0700);
    bus_.Write16(t + 0x04, 0x2028);
    bus_.Write8(t + 0x06, static_cast<uint8_t>(world + 1));
    bus_.Write8(t + 0x07, 0x20);
    bus_.Write8(t + 0x09, 0x20);
    bus_.Write8(t + 0x0B, 0x20);
    bus_.Write8(t + 0x08, 0x24);
    bus_.Write8(t + 0x0A, static_cast<uint8_t>(level + 1));
    bus_.Write8(t + 0x0C, 0xFF);
    uint16_t next = static_cast<uint16_t>(index + 0x0C);
    SetStripeIndex(next);
    if (hardMode != 0) {
        bus_.Write8(0x0016FA + next, 0x2A); // $16FA,x = the blank tile of this stripe
    }
}

void Game::LevelLoader_Sub03_WorldNumber() {
    // CODE_038C98 (line 2054).
    BufferScoreStripeForCharacter(); // CODE_03BD66
    uint16_t x = StripeIndex();
    uint8_t world = RandoShownWorld(0); // the randomizer's slot, not its level (the counters otherwise)
    // On the title screen (outside the shell's demo) the save file's world
    // shows unless it is a fresh ($FF) file.
    if (gameMode_ == 0 && bus_.Read8(kSRAM_RunningDemoFlag) == 0 && !(bus_.Read8(kSaveBuffer + 6) & 0x80)) {
        world = bus_.Read8(kSaveBuffer + 0);
    }
    BufferWorldNumberStripe(x, world, RandoShownLevel(0), hardModeActiveFlag_);
    ++unknownRAM073C_; // CODE_038F1A
}

void Game::LevelLoader_Sub04_PreviewText() {
    // CODE_038D0C (line 2107): the "WORLD x-y / x N" text box between
    // levels ($0759), otherwise skip this and the following wait.
    if (unknownRAM0759_ == 0) {
        unknownRAM073C_ = static_cast<uint8_t>(unknownRAM073C_ + 2); // CODE_038D82: INC $073C; JMP CODE_038F1A
        return;
    }
    unknownRAM0759_ = 0;
    HideAllSprites();
    BufferGameOverText(); // CODE_0491DD
    unknownRAM0ED6_ = 0x01;
    LevelLoader_InitializePreviewText(2);
    if (twoPlayerGameFlag_ != 0 && !(otherPlayersLifeCount_ & 0x80)) {
        BufferWorldNumberStripe(StripeIndex(), RandoShownWorld(1), RandoShownLevel(1), unknownRAM0781_);
    }
}

void Game::LevelLoader_AdvanceAfterWait() {
    // CODE_039231.
    timers0788_[0x28] = 0x07; // $07B0
    ++unknownRAM073C_;
}

void Game::LevelLoader_Sub05_Wait() {
    // CODE_039220 (sub-states 05 and 07): wait for $07B0, then fade out
    // (except on the game-over screen) and move on.
    if (timers0788_[0x28] != 0) {
        return;
    }
    if (gameMode_ != 0x03) {
        fadeDirection_ = 0x01;
    }
    LevelLoader_AdvanceAfterWait();
}

void Game::LevelLoader_InitializePreviewText(uint8_t which) {
    // CODE_038DAA: the preview-screen text plus a black screen behind it.
    BufferStatusBarText(which);
    LevelLoader_AdvanceAfterWait();
    bg1And2WindowMaskSettingsMirror_ = 0;
    bg3And4WindowMaskSettingsMirror_ = 0;
    objectAndColorWindowSettingsMirror_ = 0;
    colorMathInitialSettingsMirror_ = 0;
    colorMathSelectAndEnableMirror_ = 0x20;
    hdmaEnableMirror_ = 0;
    fadeDirection_ = 0x02;
    enableMosaicFadesFlag_ = 0;
    screenDisplayRegisterMirror_ = 0;
    mosaicSizeAndBGEnableMirror_ = 0;
    unknownRAM0774_ = 0;
}

void Game::LevelLoader_GameOverText() {
    // CODE_038DDC: the game-over screen's variant of the preview text.
    bg1And2WindowMaskSettingsMirror_ = 0;
    bg3And4WindowMaskSettingsMirror_ = 0;
    objectAndColorWindowSettingsMirror_ = 0;
    colorMathInitialSettingsMirror_ = 0;
    colorMathSelectAndEnableMirror_ = 0x20;
    hdmaEnableMirror_ = 0;
    if (unknownRAM0774_ != 0) {
        enableMosaicFadesFlag_ = 0;
        unknownRAM0774_ = 0;
        screenDisplayRegisterMirror_ = 0;
        fadeDirection_ = 0x02;
        BufferGameOverText();
    }
    // CODE_038E07
    timers0788_[0x28] = 0x09;
    BufferStatusBarText(3);
    if (twoPlayerGameFlag_ != 0 && !(otherPlayersLifeCount_ & 0x80)) {
        BufferTwoPlayerGameOverText(); // CODE_0486DF
    } else {
        BufferGameOverPlayerText();    // CODE_038E1B (DATA_03903D)
    }
    unknownRAM0EC3_ = 0;
    ++currentState_; // CODE_038F23
}

void Game::LevelLoader_Sub06_LevelPreview() {
    // CODE_038D88 (line 2169).
    if (gameMode_ == 0) {
        unknownRAM073C_ = 0x08; // CODE_038DD6: the title screen has no preview
        return;
    }
    if (gameMode_ == 0x03) {
        LevelLoader_GameOverText();
        return;
    }
    if (triggeredScreenExitFlag_ != 0) {
        unknownRAM073C_ = 0x08;
        return;
    }
    if (currentLevelType_ != 0x03 && unknownRAM0769_ != 0) {
        unknownRAM073C_ = 0x08;
        return;
    }
    // CODE_038DA1
    DrawLevelPreviewSprites();
    LoadLevelPreviewGraphics();
    LevelLoader_InitializePreviewText(1);
}

void Game::LevelLoader_Sub08_BufferColumns() {
    // CODE_038E44 (line 2257): once the screen is dark ($0774), run the
    // column pipeline through all eight steps each frame until $071E
    // (initialised to $0B) runs out: 12 frames x 2 metatile columns.
    if (unknownRAM0774_ == 0) {
        fadeDirection_ = 0x01;
        enableMosaicFadesFlag_ = 0;
        return;
    }
    if (unknownRAM0774_ != 0x01) {
        ++unknownRAM0774_;
    }
    // CODE_038E5C
    do {
        BufferLevelColumn();
    } while (unknownRAM071F_ != 0);
    --unknownRAM071E_;
    if (unknownRAM071E_ & 0x80) {
        ++unknownRAM073C_;
    }
    stripeImageToUpload_ = 0x06;
}

void Game::LevelLoader_Sub09_ScreenSetup() {
    // CODE_038C7C: music, then palettes/layers/HDMA/IRQ (CODE_04956B's
    // tail advances $073C).
    SetLevelMusic();
    InitializeLevelScreen();
}

void Game::LevelLoader_Sub0A_BackAreaColor() {
    // CODE_038C87 -> CODE_049A7D: waits while a palette update is pending.
    if (SetLevelPaletteIfNotPending()) {
        ++unknownRAM073C_;
    }
}

void Game::LevelLoader_Sub0C_TitleLogo() {
    // CODE_038E72 ("Note: Routine that buffers the title screen logo and
    // menu text"). In a level this is where the loader ends.
    if (gameMode_ != 0) {
        ++currentState_; // CODE_038F23
        return;
    }
    unknownRAM0EC8_ = 0x01;
    BufferTitleScreenLogo();
    unknownRAM0E20_ = 0;
    musicCh1_ = kLevelMusic_MusicFade;
    unknownRAM0ED6_ = kLevelMusic_MusicFade; // STA $0ED6 with the same $80: enables the X+Y exit
    stripeImageToUpload_ = 0x05;
    if (!(bus_.Read8(kSaveBuffer + 6) & 0x80)) {
        BufferPlayerSelectMarker();
    }
    ++unknownRAM073C_; // CODE_038F1A
}

void Game::LevelLoader_Sub0D_TitleMenu() {
    // CODE_038EFE (line 2378).
    if (gameMode_ != 0) {
        ++currentState_;
        return;
    }
    WipeWRAM(0x0300, 0x03FF);
    WipeWRAM(0x0400, 0x04FF);
    uint8_t twoPlayerFlag = bus_.Read8(kSaveBuffer + 6);
    if (!(twoPlayerFlag & 0x80)) {
        twoPlayerGameFlag_ = twoPlayerFlag;
    }
    BufferTitleScreenMenuCursor();
    ++unknownRAM073C_;
}

void Game::LevelLoader_Sub0E_Finish() {
    // CODE_038F1E.
    BufferScoreStripe(0xFA); // CODE_03BD6C
    ++currentState_; // CODE_038F23
}

// ---------------------------------------------------------------------------
// Leaves owned by later M1 steps.
// ---------------------------------------------------------------------------

} // namespace Games::SMB1
