// The pause menu and the save file. M4 Unit 2.
//
//   CODE_0FD94F   pause detection: the main loop's own check for Start
//                 during gameplay (SMB1's CODE_038555, moved into bank
//                 $0F and made a JSL).
//   CODE_0FDA18   opening the menu, and CODE_0FDA33 + DATA_0FDA44, the
//                 four states it runs through: the window irises open,
//                 the player picks CONTINUE / SAVE / END, a short hold,
//                 and the window irises shut again.
//   SMBLL_SaveGame_Main ($0090AC)
//                 the SRAM write: six bytes (world, level display, level,
//                 lives, the world-9 flag and the title menu's option
//                 index) plus a two's-complement checksum, into whichever
//                 of the save files the shell handed this game.
//
// Produced from SMB1's Pause.cpp, audited against SMB1's listing first
// (docs/SMB1_AUDIT_LOG.md). SMBLL's deltas:
//
//   - one controller: the pause check and the menu read pad 1's press
//     byte ($0FF6), where SMB1 indexes by the current character;
//   - the window starts at the same slit with no two-player ending case;
//   - the menu has a second layout, picked while $1680 is non-zero and
//     not $10: two rows (CONTINUE and END, DATA_0FDBE5) that Up/Down
//     jump between and Select toggles; and it is only $1680 == $10 (the
//     ending) that hands CONTINUE/SAVE back to the cutscene's state $0E;
//   - the letters start at X $58 and wrap at $C0 (SMB1: $54 and $B8);
//   - the hold before closing returns to the shell for END *or* whenever
//     $1680 is 1;
//   - the save is SMBLL's own, much simpler routine (below).
//
// The ending's own copy of the menu (CODE_0E819D/CODE_0E81E3) is the
// ending's, and lands with it (M4 Unit 4).
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

// $7FF000: the window table HDMA channel 3 reads, two bytes (left, right)
// per scanline. The ending's circular window uses it too.
constexpr uint32_t kWindowTable = 0x7FF000;
// DATA_0FDE7E: the indirect HDMA table that points channel 3 at it
// (manifest entry SMBLL_PauseWindowHDMATable; SMB1's own copy is at
// $05E22A with the same seven bytes).
constexpr uint32_t kROM_PauseWindowHDMATable = 0x0FDE7E;

// SMBLL_PauseMenuGFX is the SMAS shell's SMAS_PauseMenuGFX ($38B000,
// $800 bytes) by `%SetDuplicateOrNullPointer`; CODE_0FD9DA puts back the
// sprite tiles that live at VRAM $7C00 afterwards -- the last $800 of
// the global sprite tiles.
constexpr uint32_t kROM_PauseMenuGFX = 0x38B000;
constexpr uint32_t kROM_SpriteGlobalTilesTail = 0x078000 + 0x3800;

// The pause state, read and written by address (no view in Game.h).
constexpr uint16_t kRAM_UnpauseDebounce = 0x0777;   // $0777
constexpr uint16_t kRAM_PauseMenuOption = 0x0B77;   // $0B77: 0 CONTINUE, 1 SAVE, 2 END
constexpr uint16_t kRAM_PauseHoldTimer = 0x0F8A;    // $0F8A
constexpr uint16_t kRAM_WindowSteps = 0x0B6B;       // $0B6B-$0B74, five 16-bit values
constexpr uint16_t kRAM_WindowLeft = 0x0B6D;
constexpr uint16_t kRAM_WindowRight = 0x0B6F;
constexpr uint16_t kRAM_WindowTop = 0x0B71;
constexpr uint16_t kRAM_WindowBottom = 0x0B73;
// $1204-$1208, the window mirrors (by address in SMBLL's port).
constexpr uint32_t kBG1And2WindowMaskSettings = 0x001204;
constexpr uint32_t kBG3And4WindowMaskSettings = 0x001205;
constexpr uint32_t kObjectAndColorWindowSettings = 0x001206;
constexpr uint32_t kMainScreenWindowMask = 0x001207;
constexpr uint32_t kSubScreenWindowMask = 0x001208;

// DATA_0FDB91: the cursor's Y per menu row.
constexpr uint8_t kPauseCursorY[3] = {0x50, 0x60, 0x70};
// DATA_0FDB94: and the two tiles it blinks between.
constexpr uint8_t kPauseCursorTile[2] = {0xD0, 0xDE};
// DATA_0FDB96 (the USA `else` arm): the three-row menu's text as a grid
// of tile numbers, $AA blank and $FF the end; every drawn entry has $C0
// added. The same bytes as SMB1's DATA_05DFFF.
constexpr uint8_t kPauseMenuLetters[79] = {
    0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0x14, 0x15, 0x16,
    0x17, 0x18, 0x19, 0x1A, 0x1B, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
    0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0x28, 0x29, 0x2A, 0x2B, 0x1C, 0x14, 0x15, 0x16, 0x17,
    0x18, 0x19, 0x1A, 0x1B, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
    0xAA, 0x28, 0x29, 0x2A, 0x2B, 0x1C, 0x24, 0x25, 0x26, 0x27, 0xAA, 0xAA, 0xAA, 0xAA, 0xFF,
};
// DATA_0FDBE5 (the USA `else` arm): the two-row layout, CONTINUE and END.
constexpr uint8_t kPauseMenuLettersTwoRow[79] = {
    0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0x24, 0x25, 0x26,
    0x27, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
    0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
    0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
    0xAA, 0x28, 0x29, 0x2A, 0x2B, 0x1C, 0x24, 0x25, 0x26, 0x27, 0xAA, 0xAA, 0xAA, 0xAA, 0xFF,
};

// SMBLL's save file: world, level display, level, lives, the world-9
// flag and the title menu index, then the checksum.
constexpr uint32_t kSRAM_SaveFileIndex = 0x700004; // !SRAM_SMAS_Global_SaveFileIndexLo
constexpr uint32_t kSRAM_SaveFileBase = 0x700010;  // !SRAM_SMAS_Global_SaveFileBaseOffset

} // namespace

// ---------------------------------------------------------------------------
// CODE_0FD94F: the main loop asks every frame whether Start should pause.
// Everything here is a reason not to.
// ---------------------------------------------------------------------------
void Game::CheckForPauseButton() {
    if (gameMode_ == 0x02) {
        return; // CODE_0FD978: the cutscene has its own Start handling
    }
    if (gameMode_ != 0x01 || currentState_ != 0x03 || unknownRAM0E67_ != 0 ||
        screenDisplayRegisterMirror_ != 0x0F) {
        return; // CODE_0FD9B9
    }
    const uint8_t debounce = ReadRam(kRAM_UnpauseDebounce);
    if (debounce != 0) {
        WriteRam(kRAM_UnpauseDebounce, static_cast<uint8_t>(debounce - 1));
        return;
    }
    // CODE_0FD97A
    if (playerCurrentState_ == 0x02 || playerCurrentState_ == 0x03) {
        return; // dying or growing
    }
    if (unknownRAM0B7A_ != 0) {
        return; // the engine is driving the controller
    }
    if (unknownRAM0B75_ >= 0x02) {
        return; // the menu is already closing
    }
    const uint8_t hold = ReadRam(kRAM_PauseHoldTimer);
    if (hold != 0) {
        WriteRam(kRAM_PauseHoldTimer, static_cast<uint8_t>(hold - 1));
        return;
    }
    // CODE_0FD99A
    if (unknownRAM0B75_ != 0) {
        return;
    }
    if ((controllerPress1_[0] & kPad1_Start) == 0) {
        return;
    }
    WriteRam(kRAM_UnpauseDebounce, 0x11);
    musicCh1_ = kLevelMusic_LowerVolumeCommand;
    soundCh1_ = kSound0060_Pause1;
    OpenPauseMenu(); // JSL CODE_0FDA18
}

// ---------------------------------------------------------------------------
// CODE_0FDA18 and what it sets up.
// ---------------------------------------------------------------------------
void Game::OpenPauseMenu() {
    FillWindowTable();        // CODE_0FDE85
    ArmWindowHDMA();          // CODE_0FDE22
    InitializePauseWindow();  // CODE_0FDA4C
    QueuePauseMenuGraphics(); // CODE_0FD9BB
    displayPauseMenuFlag_ = 0x01;
    WriteRam(kRAM_PauseMenuOption, 0x00);
    blinkingCursorFrameCounter_ = 0x00; // $0B78
    WriteRam(kRAM_PauseHoldTimer, 0x00);
}

// CODE_0FDA4C: the rectangle starts as a 6-scanline slit 64 pixels wide
// in the middle of the screen. $0B71/$0B73 are byte offsets into the
// window table, so they move two per scanline.
void Game::InitializePauseWindow() {
    bus_.Write16(kRAM_WindowSteps, 0x0010);
    bus_.Write16(kRAM_WindowLeft, 0x0064);
    bus_.Write16(kRAM_WindowRight, 0x00A4);
    bus_.Write16(kRAM_WindowTop, 0x00C4);
    bus_.Write16(kRAM_WindowBottom, 0x00D0);
}

// CODE_0FD9BB
void Game::QueuePauseMenuGraphics() {
    ++unknownRAM0B76_;
    graphicsUploadPointer_ = kROM_PauseMenuGFX;
    graphicsUploadSize_ = 0x0800;
    graphicsUploadVRAMAddress_ = 0x7C00;
}

// CODE_0FD9DA
void Game::QueueSpriteGraphicsRestore() {
    ++unknownRAM0B76_;
    graphicsUploadPointer_ = kROM_SpriteGlobalTilesTail;
    graphicsUploadSize_ = 0x0800;
    graphicsUploadVRAMAddress_ = 0x7C00;
}

// CODE_0FDE85: every word of the $400-byte window table to $00FF, which
// the PPU reads as "closed" (a left edge past the right one).
void Game::FillWindowTable() {
    for (int32_t x = 0x01A0; x >= 0; x -= 0x20) {
        for (uint32_t i = 0; i < 0x20; i += 2) {
            bus_.Write16(kWindowTable + static_cast<uint32_t>(x) + i, 0x00FF);
            bus_.Write16(kWindowTable + 0x200 + static_cast<uint32_t>(x) + i, 0x00FF);
        }
    }
}

// CODE_0FDE22: clear the first $200 bytes, point HDMA channel 3 at the
// table through DATA_0FDE7E, and switch the window on for the objects,
// the colour window and the main screen.
void Game::ArmWindowHDMA() {
    for (int32_t x = 0x7E; x >= 0; x -= 2) {
        bus_.Write16(kWindowTable + static_cast<uint32_t>(x), 0x0000);
        bus_.Write16(kWindowTable + 0x080 + static_cast<uint32_t>(x), 0x0000);
        bus_.Write16(kWindowTable + 0x100 + static_cast<uint32_t>(x), 0x0000);
        bus_.Write16(kWindowTable + 0x180 + static_cast<uint32_t>(x), 0x0000);
    }
    bus_.Write8(0x4330, 0x41); // indirect, transfer mode 1 (two registers)
    bus_.Write8(0x4331, 0x26); // $2126 Window1Left, $2127 Window1Right
    bus_.Write8(0x4332, static_cast<uint8_t>(kROM_PauseWindowHDMATable & 0xFF));
    bus_.Write8(0x4333, static_cast<uint8_t>((kROM_PauseWindowHDMATable >> 8) & 0xFF));
    bus_.Write8(0x4334, static_cast<uint8_t>(kROM_PauseWindowHDMATable >> 16));
    bus_.Write8(0x4337, static_cast<uint8_t>(kWindowTable >> 16));
    bus_.Write8(kBG1And2WindowMaskSettings, 0x00);
    bus_.Write8(kBG3And4WindowMaskSettings, 0x00);
    bus_.Write8(kObjectAndColorWindowSettings,
                static_cast<uint8_t>(bus_.Read8(kObjectAndColorWindowSettings) | 0x03));
    bus_.Write8(kMainScreenWindowMask, static_cast<uint8_t>(bus_.Read8(kMainScreenWindowMask) | 0x10));
    bus_.Write8(kSubScreenWindowMask, 0x00);
    hdmaEnableMirror_ |= 0x08;
}

// ---------------------------------------------------------------------------
// CODE_0FDA33 and DATA_0FDA44.
// ---------------------------------------------------------------------------
void Game::ProcessPauseMenu() {
    switch (unknownRAM0B75_) {
    case 0x00: PauseMenu_State00_OpenWindow(); break;  // CODE_0FDD00
    case 0x01: PauseMenu_State01_Menu(); break;        // CODE_0FDA6F
    case 0x02: PauseMenu_State02_WaitToClose(); break; // CODE_0FDDFC
    case 0x03: PauseMenu_State03_CloseWindow(); break; // CODE_0FDD6A
    default: break;
    }
}

// CODE_0FDD00: the iris opens, 2 pixels wider and 2 scanlines taller a
// frame, until $0B6B runs out.
void Game::PauseMenu_State00_OpenWindow() {
    const uint8_t counter = static_cast<uint8_t>(bus_.Read16(kRAM_WindowSteps) & 0xFF);
    if (counter == 0 || (counter & 0x80) != 0) {
        ++unknownRAM0B75_; // CODE_0FDD63
        DrawPauseMenuLetters();
        return;
    }
    bus_.Write16(kRAM_WindowSteps, static_cast<uint16_t>(bus_.Read16(kRAM_WindowSteps) - 1));
    bus_.Write16(kRAM_WindowLeft, static_cast<uint16_t>(bus_.Read16(kRAM_WindowLeft) - 2));
    bus_.Write16(kRAM_WindowRight, static_cast<uint16_t>(bus_.Read16(kRAM_WindowRight) + 2));
    bus_.Write16(kRAM_WindowTop, static_cast<uint16_t>(bus_.Read16(kRAM_WindowTop) - 4));
    bus_.Write16(kRAM_WindowBottom, static_cast<uint16_t>(bus_.Read16(kRAM_WindowBottom) + 4));
    RewriteWindowSpan();
    DrawPauseMenuLetters(); // CODE_0FDD66
}

// CODE_0FDD6A: and shut again, the same way in reverse.
void Game::PauseMenu_State03_CloseWindow() {
    const uint8_t counter = static_cast<uint8_t>(bus_.Read16(kRAM_WindowSteps) & 0xFF);
    if (counter == 0 || (counter & 0x80) != 0) {
        FinishPauseMenu(); // CODE_0FDDCD
        return;
    }
    bus_.Write16(kRAM_WindowLeft, static_cast<uint16_t>(bus_.Read16(kRAM_WindowLeft) + 2));
    bus_.Write16(kRAM_WindowRight, static_cast<uint16_t>(bus_.Read16(kRAM_WindowRight) - 2));
    bus_.Write16(kRAM_WindowTop, static_cast<uint16_t>(bus_.Read16(kRAM_WindowTop) + 4));
    bus_.Write16(kRAM_WindowBottom, static_cast<uint16_t>(bus_.Read16(kRAM_WindowBottom) - 4));
    bus_.Write16(kRAM_WindowSteps, static_cast<uint16_t>(bus_.Read16(kRAM_WindowSteps) - 1));
    RewriteWindowSpan();
    DrawPauseMenuLetters(); // CODE_0FDDF8
}

// CODE_0FDD36/CODE_0FDD54 (and CODE_0FDDA0/CODE_0FDDBE): close every
// scanline, then open the ones inside the rectangle.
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
    const uint16_t right = bus_.Read16(kRAM_WindowRight);
    uint16_t pair = static_cast<uint16_t>((right << 8) | (right >> 8));
    pair = static_cast<uint16_t>(pair | bus_.Read16(kRAM_WindowLeft));
    // CPX $0B73 / BNE: walked at least once, the index wrapping rather
    // than stopping.
    const uint16_t bottom = bus_.Read16(kRAM_WindowBottom);
    uint16_t x = bus_.Read16(kRAM_WindowTop);
    do {
        bus_.Write16(kWindowTable + x, pair);
        x = static_cast<uint16_t>(x + 2);
    } while (x != bottom);
}

// Whether the menu is in its two-row layout: `LDA $1680 / BEQ / AND #$10
// / CMP #$10 / BEQ` -- $1680 non-zero with bit 4 clear.
bool Game::PauseMenuIsTwoRow() const {
    return unknownRAM1680_ != 0 && (unknownRAM1680_ & 0x10) != 0x10;
}

// CODE_0FDA6F: the menu itself. Start takes the entry under the cursor.
void Game::PauseMenu_State01_Menu() {
    DrawPauseMenuLetters(); // JSR CODE_0FDC34
    const uint8_t press = controllerPress1_[0]; // $0FF6 -> $F2
    WriteRam(0x00F2, press); // `STA $F2`
    uint8_t option = ReadRam(kRAM_PauseMenuOption);
    bool moved = false;
    if ((press & (kPad1_Up | kPad1_Down | kPad1_Select)) != 0) {
        if (PauseMenuIsTwoRow()) {
            if ((press & kPad1_Select) != 0) {
                option = static_cast<uint8_t>(option ^ 0x02); // CODE_0FDA91
                moved = true;
            } else {
                // CODE_0FDA96: Down picks row 2, Up row 0 -- only a change
                // counts as a move.
                const uint8_t target = static_cast<uint8_t>((press & kPad1_Down) >> 1);
                if (target != option) {
                    option = target;
                    moved = true;
                }
            }
        } else if ((press & kPad1_Select) != 0) {
            // CODE_0FDADE: Select wraps around instead of stopping.
            ++option;
            if (option >= 0x03) {
                option = 0x00;
            }
            moved = true;
        } else if ((press & kPad1_Up) != 0) {
            // CODE_0FDAC7
            --option;
            if ((option & 0x80) != 0) {
                ++option;
            } else {
                moved = true;
            }
        } else {
            // CODE_0FDAA2's Down
            ++option;
            if (option >= 0x03) {
                --option;
            } else {
                moved = true;
            }
        }
        WriteRam(kRAM_PauseMenuOption, option);
        if (moved) {
            soundCh3_ = kSound0063_Coin; // CODE_0FDABD / CODE_0FDAD4 / CODE_0FDAEB
            blinkingCursorFrameCounter_ = 0x00;
        }
    }

    // CODE_0FDAF3: the cursor, drawn again now that it may have moved.
    DrawPauseMenuCursor();
    ++blinkingCursorFrameCounter_;

    if ((press & kPad1_Start) == 0) {
        return; // CODE_0FDB90
    }
    musicCh1_ = kLevelMusic_RestoreVolumeCommand;
    blinkingCursorFrameCounter_ = 0x00;
    option = ReadRam(kRAM_PauseMenuOption);
    if (option == 0) {
        // CODE_0FDB4E: CONTINUE. The iris is re-wound by hand -- state 0
        // counted $0B6B down to nothing. (An 8-bit store: only the low
        // byte of $0B6B, which state 0 left at zero anyway.)
        WriteRam(kRAM_PauseHoldTimer, 0x10);
        WriteRam(kRAM_WindowSteps, 0x10);
        unknownRAM0B75_ = 0x02;
        soundCh1_ = kSound0060_Pause1;
    } else {
        WriteRam(kRAM_PauseHoldTimer, 0x30);
        unknownRAM0B75_ = 0x02;
        soundCh1_ = kSound0060_SaveGame;
        if (option == 0x02) {
            musicCh1_ = kLevelMusic_CopyOfMusicFade;
        }
    }
    // CODE_0FDB62: only the ending ($1680 == $10) hands CONTINUE and SAVE
    // straight back to the cutscene's state $0E.
    if (unknownRAM1680_ == 0x10 && option != 0x02) {
        displayPauseMenuFlag_ = 0x00;
        currentState_ = 0x0E;
        if (option != 0) {
            SaveGame();
        }
        return;
    }
    // CODE_0FDB82
    WriteRam(kRAM_PauseHoldTimer, 0x20);
    if (option != 0) {
        SaveGame();
    }
}

// CODE_0FDDFC: hold for $0F8A frames, then close -- or, for END (or any
// time $1680 is 1), drop straight back to the SMAS shell.
void Game::PauseMenu_State02_WaitToClose() {
    const uint8_t hold = static_cast<uint8_t>(ReadRam(kRAM_PauseHoldTimer) - 1);
    WriteRam(kRAM_PauseHoldTimer, hold);
    if (hold != 0) {
        DrawPauseMenuLetters(); // CODE_0FDE1E
        return;
    }
    ++unknownRAM0B75_;
    WriteRam(kRAM_WindowSteps, 0x10);
    WriteRam(kRAM_PauseHoldTimer, 0x10);
    if (unknownRAM1680_ != 0x01 && ReadRam(kRAM_PauseMenuOption) != 0x02) {
        DrawPauseMenuLetters();
        return;
    }
    // CODE_0FDE1A: the SMAS build's `else` arm, JML
    // SMAS_ResetToSMASTitleScreen_Main (the standalone SMBLL builds reset
    // the game instead).
    exitToShellRequested_ = true;
}

// CODE_0FDDCD: the window is shut again, so put the screen back.
void Game::FinishPauseMenu() {
    unknownRAM0B75_ = 0x00;
    screenDisplayRegisterMirror_ = 0x0F;
    displayPauseMenuFlag_ = 0x00;
    bus_.Write8(kObjectAndColorWindowSettings,
                static_cast<uint8_t>(bus_.Read8(kObjectAndColorWindowSettings) ^ 0x03));
    bus_.Write8(kMainScreenWindowMask, static_cast<uint8_t>(bus_.Read8(kMainScreenWindowMask) ^ 0x10));
    QueueSpriteGraphicsRestore();    // CODE_0FD9DA
    HideAllSpritesUnconditionally(); // JSL CODE_0D83E8 -> CODE_0D8421
    hdmaEnableMirror_ &= 0xF7;
}

// ---------------------------------------------------------------------------
// CODE_0FDC34: the text grid, then the panel it sits on, then the cursor
// -- one OAM entry at a time from entry 4 up.
// ---------------------------------------------------------------------------
void Game::DrawPauseMenuLetters() {
    const uint8_t* letters = PauseMenuIsTwoRow() ? kPauseMenuLettersTwoRow : kPauseMenuLetters;
    uint16_t y = 0x0010; // the OAM byte offset, i.e. entry 4
    uint16_t x = 0x0000; // the index into the letter grid
    uint8_t row = 0x48;  // $01
    uint8_t column = 0x58; // $00

    // CODE_0FDC40: columns 8 pixels apart from X $58 to $C0, a row every 8
    // scanlines, until the table's $FF.
    for (;;) {
        const uint8_t tile = letters[x];
        ++x;
        if ((tile & 0x80) == 0) {
            // CODE_0FDC77
            bus_.Write8(kOAMBuffer + y + 2, static_cast<uint8_t>(tile + 0xC0));
            bus_.Write8(kOAMBuffer + y + 0, column);
            bus_.Write8(kOAMBuffer + y + 1, row);
            bus_.Write8(kOAMBuffer + y + 3, 0x21);
            bus_.Write8(kOAMTileSizeBuffer + y, 0x00);
            y = static_cast<uint16_t>(y + 4);
        } else if (tile == 0xFF) {
            break; // CODE_0FDC98
        }
        // CODE_0FDC63
        column = static_cast<uint8_t>(column + 8);
        if (column >= 0xC0) {
            row = static_cast<uint8_t>(row + 8);
            column = 0x58;
        }
    }
    scratch00_ = column;

    // CODE_0FDC98: the panel behind it -- 8 by 5 16x16 tiles of $CD.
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
            break; // CODE_0FDCD5
        }
        row = static_cast<uint8_t>(row + 0x10);
    }
    scratch00_ = column;
    scratch01_ = row;

    DrawPauseMenuCursor();
}

// CODE_0FDCD5, and the identical CODE_0FDAF3 inside the menu state: OAM
// entry 0 is the cursor, blinking on bit 4 of $0B78. DATA_0FDB91 is
// indexed with $0B77 unchecked; every path that writes it keeps it
// under 3.
void Game::DrawPauseMenuCursor() {
    bus_.Write8(kOAMBuffer + 0, 0x4C);
    bus_.Write8(kOAMBuffer + 1, kPauseCursorY[ReadRam(kRAM_PauseMenuOption) % 3]);
    bus_.Write8(kOAMBuffer + 2, kPauseCursorTile[(blinkingCursorFrameCounter_ & 0x10) >> 4]);
    bus_.Write8(kOAMBuffer + 3, 0x21);
    bus_.Write8(kOAMTileSizeBuffer + 0, 0x00);
}

// ---------------------------------------------------------------------------
// SMBLL_SaveGame_Main ($0090AC): six bytes into the save file the shell
// picked, then a checksum that makes the file sum to zero.
//
//   +0 world   +1 level number display   +2 level (sublevel)
//   +3 lives   +4 NoWorld9Flag   +5 the title menu's option index
//   +6/+7 checksum
//
// The file only ever moves forward: if the saved world is further on --
// or the same world with a level display at or past this one -- the
// three progress bytes are written back unchanged. A saved world with
// bit 7 set is an empty slot, which anything beats.
// ---------------------------------------------------------------------------

void Game::StoreSaveByte(uint16_t& index, uint16_t& checksum, uint8_t value) {
    // SMBLL_StoreDataToSaveFileAndUpdateTempChecksum: one byte, and the
    // running 16-bit sum at $00/$01.
    bus_.Write8(kSRAM_SaveFileBase + index, value);
    index = static_cast<uint16_t>(index + 1);
    checksum = static_cast<uint16_t>(checksum + value);
}

void Game::SaveGame() {
    // Not in the cartridge: the file records the randomizer's slot, not the
    // level being played in it, which comes back on the way out.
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

    const uint8_t savedWorld = bus_.Read8(kSRAM_SaveFileBase + index);
    bool keepSaved = false;
    if ((savedWorld & 0x80) == 0 && savedWorld >= currentWorld_) {
        // `CMP $075F / BCC / BNE`: a later world keeps; the same world
        // compares the level display the same way.
        keepSaved = savedWorld != currentWorld_ ||
                    bus_.Read8(kSRAM_SaveFileBase + index + 1) >= currentLevelNumberDisplay_;
    }
    if (keepSaved) {
        // CODE_009090: each read walks forward with the index the store
        // advances, so it is the byte it is about to replace.
        StoreSaveByte(index, checksum, bus_.Read8(kSRAM_SaveFileBase + index));
        StoreSaveByte(index, checksum, bus_.Read8(kSRAM_SaveFileBase + index));
        StoreSaveByte(index, checksum, bus_.Read8(kSRAM_SaveFileBase + index));
    } else {
        // CODE_0090A7
        StoreSaveByte(index, checksum, currentWorld_);
        StoreSaveByte(index, checksum, currentLevelNumberDisplay_);
        StoreSaveByte(index, checksum, currentLevel_);
    }
    // CODE_0090B9: a negative life count saves as a fresh 4.
    StoreSaveByte(index, checksum, (playerCurrentLifeCount_ & 0x80) != 0 ? 0x04 : playerCurrentLifeCount_);
    StoreTopScoreToSRAM(); // CODE_0090E7
    StoreSaveByte(index, checksum, noWorld9Flag_);
    StoreSaveByte(index, checksum, bus_.Read8(kDisplayTitleScreenMenuOptionsIndex));
    // `LDA #$0000 / SEC / SBC $00`: the checksum is what makes it sum to 0.
    bus_.Write16(kSRAM_SaveFileBase + index, static_cast<uint16_t>(0x0000 - checksum));
    scratch00_ = static_cast<uint8_t>(checksum & 0xFF);
    scratch01_ = static_cast<uint8_t>(checksum >> 8);
}

// CODE_0090E7: the top score, but only if this run beat the stored one.
// The comparison is a chained SBC from the last digit up, so only the
// final carry matters. SMBLL's own six digits at $701FE8.
void Game::StoreTopScoreToSRAM() {
    bool carry = true;
    for (int8_t x = 5; x >= 0; --x) {
        const int32_t difference =
            static_cast<int32_t>(topScoreDigits_[static_cast<size_t>(x)]) -
            bus_.Read8(kSRAM_SMBLL_TopScoreDigits + static_cast<uint32_t>(x)) - (carry ? 0 : 1);
        carry = difference >= 0;
    }
    if (!carry) {
        return; // CODE_00910D
    }
    for (uint8_t x = 0; x < 6; ++x) {
        bus_.Write8(kSRAM_SMBLL_TopScoreDigits + x, topScoreDigits_[x]);
    }
}

} // namespace Games::SMBLL
