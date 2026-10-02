// The pause menu and the save file.
//
//   CODE_038555   pause detection: the main loop's own check, before
//                 anything else runs, for Start during gameplay.
//   CODE_05DE82   opening the menu, and CODE_05DE9D + DATA_05DEAE, the
//                 four states it runs through: the window irises open,
//                 the player picks CONTINUE / SAVE / END, a short hold,
//                 and the window irises shut again.
//   CODE_04862A   the same menu reached from the ending instead, where
//                 CONTINUE means "start over in hard mode" (CODE_05EBAB).
//   SMB1_SaveGame_Main
//                 the SRAM write itself: nine bytes (world, level, the
//                 two life counts, a hard-mode flag and the two-player
//                 flag) plus a two's-complement checksum, into whichever
//                 of the three save files the shell handed this game.
//
// The window is the same $7FF000 HDMA table and channel 3 the ending's
// circular window uses (see Cutscene.cpp); this one is a plain
// rectangle that grows from its centre, so it only ever writes one
// (left, right) column pair over a run of scanlines.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.
// The bank-$05 routines here are all in that bank's -$51 region:
// SMB1_DrawPauseMenuLetters's $05E04E is really $05DFFD, and the three
// tables below sit right in front of it.

#include "Games/SMB1/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"
#include "Games/SMAS/EnhancedSave.h"

namespace Games::SMB1 {
namespace {

// $7FF000: the window table channel 3 reads, two bytes (left, right)
// per scanline. Shared with the ending's circular window.
constexpr uint32_t kWindowTable = 0x7FF000;

// SMAS_PauseMenuGFX ($38B000, $800 bytes): the menu's own letter tiles,
// uploaded over VRAM $7C00 while the menu is up. CODE_05DE44 puts the
// sprite tiles that live there back afterwards -- the last $800 of
// SMB1_GFX_Sprite_GlobalTiles.
constexpr uint32_t kROM_PauseMenuGFX = 0x38B000;
constexpr uint32_t kROM_SpriteGlobalTilesTail = 0x078000 + 0x3800;

// DATA_05DFFA ($05DFA9): the cursor's Y per menu row.
constexpr uint8_t kPauseCursorY[3] = {0x50, 0x60, 0x70};
// DATA_05DFFD ($05DFAC): and the two tiles it blinks between.
constexpr uint8_t kPauseCursorTile[2] = {0xD0, 0xDE};
// DATA_05DFFF ($05DFAE): the menu's text as a 13-column by 6-row grid of
// tile numbers, $AA for a blank cell and $FF for the end. Every drawn
// entry has $C0 added to it.
constexpr uint8_t kPauseMenuLetters[79] = {
    0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0x14, 0x15, 0x16,
    0x17, 0x18, 0x19, 0x1A, 0x1B, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
    0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0x28, 0x29, 0x2A, 0x2B, 0x1C, 0x14, 0x15, 0x16, 0x17,
    0x18, 0x19, 0x1A, 0x1B, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
    0xAA, 0x28, 0x29, 0x2A, 0x2B, 0x1C, 0x24, 0x25, 0x26, 0x27, 0xAA, 0xAA, 0xAA, 0xAA, 0xFF,
};

} // namespace

// ---------------------------------------------------------------------------
// CODE_038555 (line 781): the main loop asks every frame whether Start
// should pause. Everything here is a reason not to.
// ---------------------------------------------------------------------------
void Game::CheckForPauseButton() {
    if (gameMode_ == 0x02) {
        return; // CODE_03857B: the cutscene has its own Start handling
    }
    if (gameMode_ != 0x01) {
        return;
    }
    if (currentState_ != 0x03) {
        return; // not gameplay yet
    }
    if (unknownRAM0E67_ != 0) {
        return; // the level preview screen
    }
    if (screenDisplayRegisterMirror_ != 0x0F) {
        return; // mid-fade
    }
    if (unknownRAM0777_ != 0) {
        --unknownRAM0777_; // CODE_038577: the unpause debounce
        return;
    }
    // CODE_03857C
    if (playerCurrentState_ == 0x02 || playerCurrentState_ == 0x03) {
        return; // dying or growing
    }
    if (unknownRAM0B7A_ != 0) {
        return; // the engine is driving the controller
    }
    if (unknownRAM0B75_ >= 0x02) {
        return; // the menu is already closing
    }
    if (unknownRAM0F8A_ != 0) {
        --unknownRAM0F8A_;
        return;
    }
    // CODE_03859C
    if (unknownRAM0B75_ != 0) {
        return;
    }
    const uint8_t pad = static_cast<uint8_t>(currentCharacter_ & 1);
    if ((controllerPress1_[pad] & kPad1_Start) == 0) {
        return;
    }
    unknownRAM0777_ = 0x11;
    musicCh1_ = kLevelMusic_LowerVolumeCommand;
    soundCh1_ = kSound0060_Pause1;
    OpenPauseMenu(); // CODE_05DE82
}

// ---------------------------------------------------------------------------
// CODE_05DE82 (line 33899) and what it sets up.
// ---------------------------------------------------------------------------
void Game::OpenPauseMenu() {
    FillCutsceneWindowTable(); // CODE_05E282
    ArmCutsceneWindowHDMA();   // CODE_05E21F
    InitializePauseWindow();   // CODE_05DEB6
    QueuePauseMenuGraphics();  // CODE_05DE25
    displayPauseMenuFlag_ = 0x01;
    unknownRAM0B77_ = 0x00;
    unknownRAM0B78_ = 0x00;
    unknownRAM0F8A_ = 0x00;
}

// CODE_05DEB6: the rectangle starts as a 6-scanline slit 64 pixels wide
// in the middle of the screen. $0B71/$0B73 are byte offsets into the
// window table, so they move two per scanline.
void Game::InitializePauseWindow() {
    unknownRAM0B6B_ = 0x0010;
    unknownRAM0B6D_ = 0x0064;
    unknownRAM0B6F_ = 0x00A4;
    unknownRAM0B71_ = 0x00C4;
    unknownRAM0B73_ = 0x00D0;
    if (unknownRAM1680_ != 0 && twoPlayerGameFlag_ != 0) {
        // The USA `else` arm: the ending's two-player menu stops the
        // iris two frames early instead of moving the text rows.
        unknownRAM0B6B_ = 0x000E;
    }
}

// CODE_05DE25
void Game::QueuePauseMenuGraphics() {
    ++unknownRAM0B76_;
    graphicsUploadPointer_ = kROM_PauseMenuGFX;
    graphicsUploadSize_ = 0x0800;
    graphicsUploadVRAMAddress_ = 0x7C00;
}

// CODE_05DE44
void Game::QueueSpriteGraphicsRestore() {
    ++unknownRAM0B76_;
    graphicsUploadPointer_ = kROM_SpriteGlobalTilesTail;
    graphicsUploadSize_ = 0x0800;
    graphicsUploadVRAMAddress_ = 0x7C00;
}

// ---------------------------------------------------------------------------
// CODE_05DE9D (line 33915) and DATA_05DEAE.
// ---------------------------------------------------------------------------
void Game::ProcessPauseMenu() {
    switch (unknownRAM0B75_) {
    case 0x00: PauseMenu_State00_OpenWindow(); break;  // CODE_05E104
    case 0x01: PauseMenu_State01_Menu(); break;        // CODE_05DEE8
    case 0x02: PauseMenu_State02_WaitToClose(); break; // CODE_05E200
    case 0x03: PauseMenu_State03_CloseWindow(); break; // CODE_05E16E
    default: break;
    }
}

// CODE_05E104: the iris opens, 2 pixels wider and 2 scanlines taller a
// frame, until $0B6B runs out.
void Game::PauseMenu_State00_OpenWindow() {
    const uint8_t counter = static_cast<uint8_t>(unknownRAM0B6B_ & 0xFF);
    if (counter == 0 || (counter & 0x80) != 0) {
        ++unknownRAM0B75_; // CODE_05E167
        DrawPauseMenuLetters();
        return;
    }
    --unknownRAM0B6B_;
    unknownRAM0B6D_ = static_cast<uint16_t>(unknownRAM0B6D_ - 2);
    unknownRAM0B6F_ = static_cast<uint16_t>(unknownRAM0B6F_ + 2);
    unknownRAM0B71_ = static_cast<uint16_t>(unknownRAM0B71_ - 4);
    unknownRAM0B73_ = static_cast<uint16_t>(unknownRAM0B73_ + 4);
    RewriteWindowSpan();
    DrawPauseMenuLetters(); // CODE_05E16A
}

// CODE_05E16E: and shut again, the same way in reverse.
void Game::PauseMenu_State03_CloseWindow() {
    const uint8_t counter = static_cast<uint8_t>(unknownRAM0B6B_ & 0xFF);
    if (counter == 0 || (counter & 0x80) != 0) {
        FinishPauseMenu(); // CODE_05E1D1
        return;
    }
    unknownRAM0B6D_ = static_cast<uint16_t>(unknownRAM0B6D_ + 2);
    unknownRAM0B6F_ = static_cast<uint16_t>(unknownRAM0B6F_ - 2);
    unknownRAM0B71_ = static_cast<uint16_t>(unknownRAM0B71_ + 4);
    unknownRAM0B73_ = static_cast<uint16_t>(unknownRAM0B73_ - 4);
    --unknownRAM0B6B_;
    RewriteWindowSpan();
    DrawPauseMenuLetters(); // CODE_05E1FC
}

// CODE_05E13A/CODE_05E158 (and the identical CODE_05E1A4/CODE_05E1C2):
// close every scanline, then open the ones inside the rectangle. A left
// edge past the right one is what "closed" means to the PPU, so $00FF
// everywhere shows nothing.
void Game::RewriteWindowSpan() {
    for (int32_t x = 0x7E; x >= 0; x -= 2) {
        const uint32_t offset = static_cast<uint32_t>(x);
        bus_.Write16(kWindowTable + offset, 0x00FF);
        bus_.Write16(kWindowTable + 0x080 + offset, 0x00FF);
        bus_.Write16(kWindowTable + 0x100 + offset, 0x00FF);
        bus_.Write16(kWindowTable + 0x180 + offset, 0x00FF);
    }
    // LDA $0B6F / XBA / ORA $0B6D: the right edge into the high byte
    // ($2127) and the left one into the low ($2126).
    uint16_t pair = static_cast<uint16_t>((unknownRAM0B6F_ << 8) | (unknownRAM0B6F_ >> 8));
    pair = static_cast<uint16_t>(pair | unknownRAM0B6D_);
    // CPX $0B73 / BNE, so the span is walked at least once and the index
    // wraps rather than stopping. That would matter once: the USA
    // two-player ending opens the iris over $0E frames but closes it
    // over $10, so on the last frame the two edges would cross and this
    // run off the end of the table -- `STA.l $7FF000,x` carries into bank
    // $80, whose low $2000 mirrors WRAM and $21xx/$43xx the PPU and DMA
    // registers, so it would not be harmless. The port computes the same
    // 24-bit addresses. The 2026-09-23 audit traced it as unreachable:
    // the ending's fade path clears $0B75 and $1680 before the close
    // state can run.
    uint16_t x = unknownRAM0B71_;
    do {
        bus_.Write16(kWindowTable + x, pair);
        x = static_cast<uint16_t>(x + 2);
    } while (x != unknownRAM0B73_);
}

// CODE_05DEE8: the menu itself. Up/Down/Select move the cursor, Start
// takes the entry under it.
void Game::PauseMenu_State01_Menu() {
    DrawPauseMenuLetters();

    uint8_t pad = static_cast<uint8_t>(currentCharacter_ & 1);
    if (unknownRAM1680_ != 0 && twoPlayerGameFlag_ != 0 &&
        (otherPlayersLifeCount_ & 0x80) == 0) {
        // CODE_05DEF9: at the ending it is the *other* player -- the one
        // who is still alive -- who works the menu.
        pad ^= 0x01;
    }
    const uint8_t press = controllerPress1_[pad]; // $F2
    WriteRam(0x00F2, press); // `STA $F2`
    if ((press & (kPad1_Up | kPad1_Down | kPad1_Select)) != 0) {
        if ((press & kPad1_Select) != 0) {
            // CODE_05DF49: Select wraps around instead of stopping.
            ++unknownRAM0B77_;
            if (unknownRAM0B77_ >= 0x03) {
                unknownRAM0B77_ = 0x00;
            }
            soundCh3_ = kSound0063_Coin;
            unknownRAM0B78_ = 0x00;
        } else if ((press & kPad1_Up) != 0) {
            // CODE_05DF32
            --unknownRAM0B77_;
            if ((unknownRAM0B77_ & 0x80) != 0) {
                ++unknownRAM0B77_;
            } else {
                soundCh3_ = kSound0063_Coin;
                unknownRAM0B78_ = 0x00;
            }
        } else {
            // CODE_05DF1B: Down
            ++unknownRAM0B77_;
            if (unknownRAM0B77_ >= 0x03) {
                --unknownRAM0B77_;
            } else {
                soundCh3_ = kSound0063_Coin;
                unknownRAM0B78_ = 0x00;
            }
        }
    }

    // CODE_05DF5E: the cursor, drawn again now that it may have moved.
    DrawPauseMenuCursor();
    ++unknownRAM0B78_;

    if ((press & kPad1_Start) == 0) {
        return; // CODE_05DFF9
    }
    musicCh1_ = kLevelMusic_RestoreVolumeCommand;
    unknownRAM0B78_ = 0x00;
    if (unknownRAM0B77_ == 0) {
        // CODE_05DFB9: CONTINUE. The iris has to be re-wound by hand --
        // state 0 counted $0B6B down to nothing.
        unknownRAM0F8A_ = 0x10;
        unknownRAM0B6B_ = 0x0010;
        unknownRAM0B75_ = 0x02;
        soundCh1_ = kSound0060_Pause1;
    } else {
        // CODE_05DFA0: SAVE or END.
        unknownRAM0F8A_ = 0x30;
        unknownRAM0B75_ = 0x02;
        soundCh1_ = kSound0060_SaveGame;
        if (unknownRAM0B77_ == 0x02) {
            musicCh1_ = kLevelMusic_CopyOfMusicFade;
        }
    }
    // CODE_05DFCD
    if (unknownRAM1680_ != 0 && unknownRAM0B77_ != 0x02) {
        // At the ending, CONTINUE and SAVE both hand straight back to
        // the cutscene's state $0E instead of un-pausing a level.
        displayPauseMenuFlag_ = 0x00;
        currentState_ = 0x0E;
        if (unknownRAM0B77_ != 0) {
            SaveGame();
        }
        return;
    }
    // CODE_05DFEB
    unknownRAM0F8A_ = 0x20;
    if (unknownRAM0B77_ != 0) {
        SaveGame();
    }
}

// CODE_05E200: hold for $0F8A frames, then close -- or, for END, drop
// straight back to the SMAS shell.
void Game::PauseMenu_State02_WaitToClose() {
    --unknownRAM0F8A_;
    if (unknownRAM0F8A_ != 0) {
        DrawPauseMenuLetters(); // CODE_05E21B
        return;
    }
    ++unknownRAM0B75_;
    unknownRAM0B6B_ = 0x0010;
    unknownRAM0F8A_ = 0x10;
    if (unknownRAM0B77_ != 0x02) {
        DrawPauseMenuLetters();
        return;
    }
    exitToShellRequested_ = true; // JML SMAS_ResetToSMASTitleScreen_Main
}

// CODE_05E1D1: the window is shut again, so put the screen back.
void Game::FinishPauseMenu() {
    unknownRAM0B75_ = 0x00;
    screenDisplayRegisterMirror_ = 0x0F;
    displayPauseMenuFlag_ = 0x00;
    objectAndColorWindowSettingsMirror_ ^= 0x03;
    mainScreenWindowMaskMirror_ ^= 0x10;
    QueueSpriteGraphicsRestore();    // CODE_05DE44
    HideAllSpritesUnconditionally(); // CODE_0385BF -> CODE_0385F8
    hdmaEnableMirror_ &= 0xF7;
}

// ---------------------------------------------------------------------------
// SMB1_DrawPauseMenuLetters ($05E04E, really $05DFFD): the text grid,
// then the panel it sits on, then the cursor -- one OAM entry at a time
// from entry 4 up.
// ---------------------------------------------------------------------------
void Game::DrawPauseMenuLetters() {
    uint16_t y = 0x0010; // the OAM byte offset, i.e. entry 4
    uint16_t x = 0x0000; // the index into kPauseMenuLetters
    uint8_t row = 0x48;  // $01
    uint8_t column = 0x54;

    // CODE_05E05A: 13 columns 8 pixels apart, a row every 8 scanlines,
    // until the table's $FF.
    for (;;) {
        const uint8_t tile = kPauseMenuLetters[x];
        ++x;
        if ((tile & 0x80) == 0) {
            // CODE_05E07B
            bus_.Write8(kOAMBuffer + y + 2, static_cast<uint8_t>(tile + 0xC0));
            bus_.Write8(kOAMBuffer + y + 0, column);
            bus_.Write8(kOAMBuffer + y + 1, row);
            bus_.Write8(kOAMBuffer + y + 3, 0x21);
            bus_.Write8(kOAMTileSizeBuffer + y, 0x00);
            y = static_cast<uint16_t>(y + 4);
        } else if (tile == 0xFF) {
            break; // CODE_05E09C
        }
        // CODE_05E067
        column = static_cast<uint8_t>(column + 8);
        if (column >= 0xB8) {
            row = static_cast<uint8_t>(row + 8);
            column = 0x54;
        }
    }

    // CODE_05E09C: the panel behind it -- 8 by 5 16x16 tiles of $CD.
    row = 0x40;
    for (;;) {
        column = 0x40;
        for (;;) {
            bus_.Write8(kOAMBuffer + y + 0, column);
            column = static_cast<uint8_t>(column + 0x10);
            bus_.Write8(kOAMBuffer + y + 1, row);
            bus_.Write8(kOAMBuffer + y + 2, 0xCD);
            bus_.Write8(kOAMBuffer + y + 3, 0x21);
            bus_.Write8(kOAMTileSizeBuffer + y, 0x02);
            y = static_cast<uint16_t>(y + 4);
            if (column >= 0xC0) {
                break;
            }
        }
        if (row >= 0x80) {
            break; // CODE_05E0D9
        }
        row = static_cast<uint8_t>(row + 0x10);
    }
    scratch00_ = column; // the ROM counts in $00/$01: $C0 and $80 on exit
    scratch01_ = row;

    DrawPauseMenuCursor();
}

// CODE_05E0D9, and the identical CODE_05DF5E inside the menu state:
// OAM entry 0 is the cursor, blinking on bit 4 of the frame counter.
// (The `% 3` is this port's: the original indexes DATA_05DFFA with
// $0B77 unchecked, and every path that writes it keeps it under 3.)
void Game::DrawPauseMenuCursor() {
    bus_.Write8(kOAMBuffer + 0, 0x4C);
    bus_.Write8(kOAMBuffer + 1, kPauseCursorY[unknownRAM0B77_ % 3]);
    bus_.Write8(kOAMBuffer + 2, kPauseCursorTile[(unknownRAM0B78_ & 0x10) >> 4]);
    bus_.Write8(kOAMBuffer + 3, 0x21);
    bus_.Write8(kOAMTileSizeBuffer + 0, 0x00);
}

// ---------------------------------------------------------------------------
// The ending's own pause menu: CODE_048600 (state $0C) shrinks the
// circular window away and leaves for state $0D, which is this.
// ---------------------------------------------------------------------------

// CODE_04862A
void Game::EndingPauseMenuInitialize() {
    OpenPauseMenu();     // CODE_05DE82
    RestartInHardMode(); // CODE_05EBAB
    bg1And2WindowMaskSettingsMirror_ = 0x22;
    bg3And4WindowMaskSettingsMirror_ = 0x02;
    ++currentState_;
}

// CODE_048640: waits for the APU to go quiet, then leaves for state
// $0C with $1680 = $80, which is what keeps the pause menu running
// after the cutscene's own state machine has stopped.
void Game::EndingPauseMenuProcess() {
    if (bus_.Read8(0x2140) != 0) {
        return;
    }
    currentState_ = 0x0C; // the `(!ROM_SMAS_U|!ROM_SMAS_J1) != 0` arm
    unknownRAM1680_ = 0x80;
}

// CODE_05EBAB: the finished game's world and hard-mode flag go into
// SRAM (SaveGame reads them back from there), and the player is put at
// the start of world 1 with hard mode on. $0F0B is set across the
// middle of this and cleared again before SwapToOtherPlayer runs (its
// readers are the level loader's, not the swap).
void Game::RestartInHardMode() {
    bus_.Write8(kSRAM_CopyOfHardModeActiveFlag, hardModeActiveFlag_);
    bus_.Write8(kSRAM_CopyOfCurrentWorld, currentWorld_);
    unknownRAM0F0B_ = 0x01;
    hardModeActiveFlag_ = 0x01;
    canFindHidden1upFlag_ = 0x01;
    unknownRAM07FB_ = 0x01;
    useHardModeEnemyBehaviorFlag_ = 0x01;
    bus_.Write8(kSaveBuffer + 5, 0x01);
    musicCh1_ = kLevelMusic_MusicFade;
    currentWorld_ = 0x00;
    currentLevel_ = 0x00;
    currentLevelNumberDisplay_ = 0x00;
    currentStartingScreen_ = 0x00;
    unknownRAM0F0B_ = 0x00;
    SwapToOtherPlayer(); // CODE_03A287 -> CODE_03A22B
}

// ---------------------------------------------------------------------------
// SMB1_SaveGame_Main ($008ECF): nine bytes into the save file the shell
// picked, the last two of which are a checksum over the other seven.
//
//   +0 world   +1 level number display   +2 level (sublevel)
//   +3 this character's lives   +4 the other's
//   +5 hard-mode flag   +6 two-player flag   +7/+8 checksum
//
// The file only ever moves forward: if what is already in SRAM is
// further along than the player who just saved, the existing three
// progress bytes are written back unchanged.
// ---------------------------------------------------------------------------

// SMB1_StoreDataToSaveFileAndUpdateTempChecksum: one byte, and the
// running 16-bit sum at $00/$01.
void Game::StoreSaveByte(uint16_t& index, uint16_t& checksum, uint8_t value) {
    bus_.Write8(kSRAM_SaveFileBase + index, value);
    index = static_cast<uint16_t>(index + 1);
    checksum = static_cast<uint16_t>(checksum + value);
}

void Game::SaveGame() {
    // Not in the cartridge: the file records each player's randomizer slot,
    // not the level being played in it; the level's coordinates come back
    // on the way out, whichever return this takes.
    RandoSlotCountersForSave();
    CampaignSaveStart(); // and a pack campaign's place (Campaign.cpp)
    struct RestoreCounters {
        Game* game;
        ~RestoreCounters() {
            game->CampaignSaveEnd();
            game->RandoRestoreAfterSave();
        }
    } restoreCounters{this};
    uint16_t checksum = 0x0000; // $00/$01
    uint16_t index = bus_.Read16(kSRAM_SaveFileIndex);
    const uint16_t base = index;
    uint8_t hardModeByte = 0; // $02
    // Options::enhancedSave: the position this save is for. Saving out of
    // the ending means the game was beaten, so every level is reached.
    uint8_t progressWorld = 0x07;
    uint8_t progressLevel = 0x03;

    if (bus_.Read8(kSRAM_CopyOfHardModeActiveFlag) != 0) {
        // CODE_008FCA: saving out of the ending, where CODE_05EBAB has
        // already reset the live world to 1 -- the progress that goes
        // in the file is the copy it parked in SRAM.
        StoreSaveByte(index, checksum, bus_.Read8(kSRAM_CopyOfCurrentWorld));
        StoreSaveByte(index, checksum, 0x00);
        StoreSaveByte(index, checksum, 0x00);
        hardModeByte = bus_.Read8(kSRAM_CopyOfHardModeActiveFlag);
    } else {
        // CODE_008ECF
        bool useOtherPlayer = false;
        if (twoPlayerGameFlag_ != 0) {
            // CODE_008EDD: in a two-player game the file records
            // whichever player is further on.
            if (hardModeActiveFlag_ == unknownRAM0781_) {
                useOtherPlayer = currentWorld_ < otherPlayersWorld_; // CODE_008EEE
            } else {
                useOtherPlayer = hardModeActiveFlag_ != 0x01; // CODE_008F35
            }
        }
        const uint8_t world = useOtherPlayer ? otherPlayersWorld_ : currentWorld_;
        const uint8_t levelDisplay =
            useOtherPlayer ? otherPlayersLevelNumberDisplay_ : currentLevelNumberDisplay_;
        const uint8_t level = useOtherPlayer ? otherPlayersLevel_ : currentLevel_;
        hardModeByte = useOtherPlayer ? unknownRAM0781_ : hardModeActiveFlag_;
        scratch02_ = hardModeByte; // `STA $02`
        progressWorld = world;
        progressLevel = levelDisplay;

        // CODE_008EF6 / CODE_008F35: keep the saved position when it is
        // already ahead of this one. A saved world with bit 7 set is an
        // empty slot, so anything beats it.
        const uint8_t savedHardMode = bus_.Read8(kSRAM_SaveFileBase + base + 5);
        const uint8_t savedWorld = bus_.Read8(kSRAM_SaveFileBase + base);
        bool keepSavedPosition;
        if (hardModeByte == savedHardMode) {
            // CODE_008F07/CODE_008F46
            keepSavedPosition = (savedWorld & 0x80) == 0 && savedWorld >= world;
        } else {
            // CODE_008F12/CODE_008F51, unless this player is the
            // hard-mode one, who always wins.
            keepSavedPosition = hardModeByte != 0x01;
        }

        if (keepSavedPosition) {
            // The three reads walk forward with the index the stores
            // advance, so each one is the byte it is about to replace.
            StoreSaveByte(index, checksum, bus_.Read8(kSRAM_SaveFileBase + index));
            StoreSaveByte(index, checksum, bus_.Read8(kSRAM_SaveFileBase + index));
            StoreSaveByte(index, checksum, bus_.Read8(kSRAM_SaveFileBase + index));
        } else if (useOtherPlayer) {
            // CODE_008F65
            StoreSaveByte(index, checksum, world);
            StoreSaveByte(index, checksum, levelDisplay);
            StoreSaveByte(index, checksum, level);
        } else {
            // CODE_008F26: the one-player path only ever saves the world.
            StoreSaveByte(index, checksum, world);
            StoreSaveByte(index, checksum, 0x00);
            StoreSaveByte(index, checksum, 0x00);
        }
    }

    // CODE_008F76 / CODE_008FE4: both life counts, this character's
    // first. A negative count means "not playing", which the file
    // records as a fresh 4.
    const uint8_t lives[2] = {playerCurrentLifeCount_, otherPlayersLifeCount_};
    scratch04_ = playerCurrentLifeCount_; // $04/$05, raw, before the "negative
    scratch05_ = otherPlayersLifeCount_;  // means 4" substitution
    const size_t self = static_cast<size_t>(currentCharacter_ & 1);
    uint8_t value = lives[self];
    StoreSaveByte(index, checksum, ((value & 0x80) != 0) ? 0x04 : value);
    value = lives[self ^ 1];
    StoreSaveByte(index, checksum, ((value & 0x80) != 0) ? 0x04 : value);

    StoreTopScoreToSRAM(); // CODE_009041

    if (bus_.Read8(kSRAM_CopyOfHardModeActiveFlag) != 0) {
        StoreSaveByte(index, checksum, hardModeByte); // CODE_009018
    } else {
        // CODE_008FA5: the file's own flag ORed with this player's, so
        // a hard-mode clear never un-marks the slot.
        StoreSaveByte(index, checksum,
                      static_cast<uint8_t>(bus_.Read8(kSRAM_SaveFileBase + index) | hardModeByte));
    }
    StoreSaveByte(index, checksum, twoPlayerGameFlag_);

    // CODE_008FBA: the checksum is what makes the nine bytes sum to 0.
    bus_.Write16(kSRAM_SaveFileBase + index, static_cast<uint16_t>(0x0000 - checksum));
    if (options_.enhancedSave) {
        RecordEnhancedSaveProgress(progressWorld, progressLevel);
    }
    scratch00_ = static_cast<uint8_t>(checksum & 0xFF); // the running sum in $00/$01
    scratch01_ = static_cast<uint8_t>(checksum >> 8);

    if (bus_.Read8(kSRAM_CopyOfHardModeActiveFlag) != 0) {
        bus_.Write8(kSRAM_CopyOfHardModeActiveFlag, 0x00); // CODE_009031
        bus_.Write8(kSRAM_CopyOfCurrentWorld, 0x00);
    }
}

// CODE_009041: the top score, but only if this run beat the stored one.
// The comparison is a chained SBC from the last digit up, so only the
// final carry matters.
void Game::StoreTopScoreToSRAM() {
    bool carry = true;
    for (int8_t x = 5; x >= 0; --x) {
        const int32_t difference =
            static_cast<int32_t>(topScoreDigits_[static_cast<size_t>(x)]) -
            bus_.Read8(kSRAM_SMB1_TopScoreDigits + static_cast<uint32_t>(x)) - (carry ? 0 : 1);
        carry = difference >= 0;
    }
    if (!carry) {
        return; // CODE_009067
    }
    for (uint8_t x = 0; x < 6; ++x) {
        bus_.Write8(kSRAM_SMB1_TopScoreDigits + x, topScoreDigits_[x]);
    }
}

// Options::enhancedSave: keep the furthest world and level ever saved in
// the file's Enhanced Save block, the way the file's own world byte only
// ever moves forward. Port-only SRAM (Games/SMAS/EnhancedSave.h); nothing
// here runs with the option off.
void Game::RecordEnhancedSaveProgress(uint8_t world, uint8_t level) {
    namespace Ex = Games::SMAS::EnhancedSave;
    const uint32_t block = Ex::Block(bus_.Read8(kSRAM_CurrentSaveFile));
    const bool have = bus_.Read8(block + Ex::kSmb1Valid) == 0x01;
    const uint8_t savedWorld = bus_.Read8(block + Ex::kSmb1World);
    const uint8_t savedLevel = bus_.Read8(block + Ex::kSmb1Level);
    if (have && (savedWorld > world || (savedWorld == world && savedLevel >= level))) {
        return;
    }
    bus_.Write8(block + Ex::kSmb1Valid, 0x01);
    bus_.Write8(block + Ex::kSmb1World, world);
    bus_.Write8(block + Ex::kSmb1Level, level);
}

} // namespace Games::SMB1
