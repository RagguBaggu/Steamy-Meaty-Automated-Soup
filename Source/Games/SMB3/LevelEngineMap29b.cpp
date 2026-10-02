// The level engine's routines, $29D8E0-$29F153 (M6, the map; see LevelEngine.h):
// CODE_29D8E0, the item inventory (the reserve box: opening and closing
// it, paging and moving the cursor, using an item -- the power-ups, the
// star, the anchor, the hammer, the whistle and the music box), the
// status-bar digits it redraws, and the pause menu (CODE_29EBB7 opens it,
// CODE_29EBF7 runs it).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region sits at its labels' names.
//
// Entries Tools/Smb3Index/routines.py does not follow (it follows only
// CODE_/SMB3_ names) are lambdas inside the routine that reaches them:
// ProcessUsedReservePowerup_Main's DATA_29DC6C handlers (UseStandard-
// ReservePowerup_Main, UseReserveStar/Anchor/Hammer/Whistle/MusicBox_Main,
// with CODE_29DCF4 and CODE_29DF76 under them), and CODE_29EBF7's
// `JMP ($0000)` table DATA_29EC0E (CODE_29EFB3, CODE_29EC39, CODE_29F01F,
// with CODE_29EDB9, CODE_29EB7F and CODE_29EB9B under them).
// SMB3_SaveGame_Main ($00922D) and SMAS_ResetToSMASTitleScreen_Main ($0080DE)
// are Game's: HostCall().

#include "Games/SMB3/LevelEngine.h"

#include <cstdio>

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21EDED = 0x21EDED;  // the reserve box's stripe rows, high byte (USA arm)
constexpr uint32_t kDATA_21EDF1 = 0x21EDF1;  // the box's frame stripe sources per open flag (dw, bank $22)
constexpr uint32_t kDATA_21EDF5 = 0x21EDF5;  // the frame stripe's start offset per row
constexpr uint32_t kDATA_21EE15 = 0x21EE15;  // and its end offset
constexpr uint32_t kDATA_21EE35 = 0x21EE35;  // the item tiles' sources per open flag (dw, bank $21)
constexpr uint32_t kDATA_21EEC9 = 0x21EEC9;  // the page step per direction
constexpr uint32_t kDATA_21EECB = 0x21EECB;  // the page wrap test
constexpr uint32_t kDATA_21EECD = 0x21EECD;  // and the page it wraps to
constexpr uint32_t kDATA_21EECF = 0x21EECF;  // the cursor's X step per direction
constexpr uint32_t kDATA_21EED1 = 0x21EED1;  // the cursor's X wrap test
constexpr uint32_t kDATA_21EED3 = 0x21EED3;  // and the X it wraps to
constexpr uint32_t kDATA_21EED5 = 0x21EED5;  // the slot step per direction
constexpr uint32_t kDATA_21EED7 = 0x21EED7;  // and the slot it wraps to
constexpr uint32_t kDATA_31EED9 = 0x21EED9;  // the last page's first slot per character (label DATA_31EED9)
constexpr uint32_t kDATA_21EEF7 = 0x21EEF7;  // a power-up's sound
constexpr uint32_t kDATA_21EF00 = 0x21EF00;  // a power-up's map pose
constexpr uint32_t kDATA_21EF09 = 0x21EF09;  // a power-up's palette in bank $3C, per character (dw)
constexpr uint32_t kDATA_21EF2D = 0x21EF2D;  // the tile the hammer leaves
constexpr uint32_t kDATA_21EF2F = 0x21EF2F;  // and its four stripe words
constexpr uint32_t kDATA_21EF33 = 0x21EF33;
constexpr uint32_t kDATA_21EF37 = 0x21EF37;
constexpr uint32_t kDATA_21EF3B = 0x21EF3B;
constexpr uint32_t kDATA_21EF3F = 0x21EF3F;  // the whistle's wind X per side
constexpr uint32_t kDATA_21EF41 = 0x21EF41;  // the item-use puff's tiles
constexpr uint32_t kDATA_21EF47 = 0x21EF47;  // CODE_29DF76's Y rows
constexpr uint32_t kDATA_21EF4E = 0x21EF4E;  // and the cleared bit per row
constexpr uint32_t kStatusBarPlayerLetterTiles = 0x21EFEB;  // SMB3_StatusBarPlayerLetterTiles
constexpr uint32_t kDATA_21F000 = 0x21F000;  // the score's powers of ten, high
constexpr uint32_t kDATA_21F006 = 0x21F006;  // mid
constexpr uint32_t kDATA_21F00C = 0x21F00C;  // and low
constexpr uint32_t kDATA_21F012 = 0x21F012;  // the score cap (9999990)
constexpr uint32_t kWorld8SpriteYPosLo = 0x21E43C;  // World8OverworldSpriteInitialYPosLoData
constexpr uint32_t kWorld8SpriteXPosHi = 0x21E484;  // World8OverworldSpriteInitialXPosHiData
constexpr uint32_t kWorld8SpriteXPosLo = 0x21E4CC;  // World8OverworldSpriteInitialXPosLoData
constexpr uint32_t kWorld8SpriteID = 0x21E514;      // World8OverworldSpriteIDData
// Bank $29.
constexpr uint32_t kDATA_29D8FD = 0x29D8FD;  // CODE_29D8F6's reserve-box states (dw)
constexpr uint32_t kDATA_29DA8A = 0x29DA8A;  // CODE_29DA81's per-row extras (dw)
constexpr uint32_t kDATA_29DC6C = 0x29DC6C;  // ProcessUsedReservePowerup_Main's per-item handlers (dw)
constexpr uint32_t kDATA_29DF0F = 0x29DF0F;  // the cursor item's palette per item
constexpr uint16_t kDATA_29EC0E = 0xEC0E;    // CODE_29EBF7's pause states (dw, DB = $29)
constexpr uint16_t kPauseMenuCursorYDisp = 0xEF0E;  // three-row cursor Y
constexpr uint16_t kDATA_29EF11 = 0xEF11;           // two-row cursor Y
constexpr uint16_t kPauseMenuCursorTile = 0xEF13;
constexpr uint16_t kDATA_29EF15 = 0xEF15;  // the pause menu's letters (USA arm)
constexpr uint16_t kDATA_29EF64 = 0xEF64;  // and the world-select pause menu's

constexpr uint32_t kReserveSlots = IndividualPlayerData::ReserveSlots(0);
constexpr uint32_t kScore = IndividualPlayerData::Score(0);
constexpr uint8_t kPlayer2 = 0x23;  // IndividualPlayerData[$01] - [$00]
constexpr uint16_t kWindowTable = 0x9000;  // Global_WindowHDMATable1 ($7F9000), under DB = $7F

} // namespace

// CODE_29D8E0 ($29D8E0; line 86685): the reserve box's frame (JSL'd).
void LevelEngine::CODE_29D8E0() {
    Lda(0x0423);
    if (Z()) goto CODE_29D8E8;
    CODE_29DE9E();
CODE_29D8E8:
    Lda(Ram::Global_OpenReserveBoxFlag);
    if (Z()) goto CODE_29D8F2;
    LdaImm(0x02);
    Sta(Ram::Level_Player_FreezePlayerTimer);
CODE_29D8F2:
    CODE_29D8F6();
}

// CODE_29D8F6 ($29D8F6; line 86698): dispatch on the box's state.
void LevelEngine::CODE_29D8F6() {
    Lda(Ram::Global_ReserveBoxState);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_29D8FD); i) {
        case 0: CODE_29D907(); return;
        case 1: CODE_29D93D(); return;
        case 2: CODE_29D988(); return;
        case 3: CODE_29D98C(); return;
        case 4: CODE_29DAF5(); return;
        default: DispatchOverrun("DATA_29D8FD", i);
    }
}

// CODE_29D907 ($29D907; line 86711): state 0, start opening or closing.
void LevelEngine::CODE_29D907() {
    LdaImm(0x0F);
    Sta(0x0419);
    LdaImm(0x00);
    Sta(Ram::Overworld_ReserveBoxSlotIndex);
    Ldx(Ram::Global_TilesetFromHeader);
    Cpx(0x07);
    if (Z()) goto CODE_29D91B;
    Sta(Ram::Overworld_ReserveBoxPageIndex);
CODE_29D91B:
    LdaImm(0x48);
    Sta(0x041E);
    LdxImm(0x00);
    Stx(0x041B);
    IncM(Ram::Global_ReserveBoxState);
    Lda(Ram::Global_OpenReserveBoxFlag);
    if (Z()) return;
    Lda(Ram::Overworld_ReserveBoxPageIndex);
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29D938;
    Clc();
    Adc(kPlayer2);
CODE_29D938:
    Tax();
    Lda(kReserveSlots + x);
}

// CODE_29D93D ($29D93D; line 86741): state 1, blank the box's rows, one a
// frame.
void LevelEngine::CODE_29D93D() {
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x0419);
    Sta(StripeImageUploadTable::LowByte(0) + x);
    Ldy(0x041B);
    Lda(kDATA_21EDED + y);
    Sta(StripeImageUploadTable::HighByte(0) + x);
    LdaImm(0x40);
    Sta(StripeImageUploadTable::LowByte(1) + x);
    LdaImm(0x3E);
    Sta(StripeImageUploadTable::HighByte(1) + x);
    LdaImm(0xAE);
    Sta(StripeImageUploadTable::LowByte(2) + x);
    LdaImm(0x02);
    Sta(StripeImageUploadTable::HighByte(2) + x);
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(3) + x);
    Lda(Ram::Global_StripeImageUploadIndexLo);
    Clc();
    Adc(0x06);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    Iny();
    Tya();
    And(0x03);
    Sta(0x041B);
    if (!Z()) return;
    Ldx(Ram::Global_OpenReserveBoxFlag);
    if (Z()) goto CODE_29D981;
    LdaImm(0x08);
CODE_29D981:
    Sta(0x041B);
    IncM(Ram::Global_ReserveBoxState);
}

// CODE_29D988 ($29D988; line 86782): state 2.
void LevelEngine::CODE_29D988() {
    IncM(Ram::Global_ReserveBoxState);
}

// CODE_29D98C ($29D98C; line 86790): state 3, draw (or erase) one row of
// the box a frame.
void LevelEngine::CODE_29D98C() {
    Lda(Ram::Global_OpenReserveBoxFlag);
    Asl();
    Tax();
    Lda(kDATA_21EDF1 + x);
    Sta(0x0D);
    Lda(kDATA_21EDF1 + 1 + x);
    Sta(0x0E);
    LdaImm(0x22);  // #DATA_2290F1>>16
    Sta(0x0F);
    Rep(0x30);
    Lda(0x041B);
    And(0x00FF);
    Asl();
    Tay();
    Lda(kDATA_21EE15 + y);
    Sta(0x0B);
    Lda(kDATA_21EDF5 + y);
    Tay();
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Stx(0x08);
CODE_29D9B7:
    // 16-bit A, one byte a step: each store overlaps the last (retail).
    LdaLongY(0x0D);
    Sta(StripeImageUploadTable::LowByte(0) + x);
    Inx();
    Iny();
    CpyM(0x0B);
    if (!Z()) goto CODE_29D9B7;
    Sep(0x30);
    Lda(Ram::Global_StripeImageUploadIndexLo);
    Clc();
    Adc(0x16);
    Sta(0x0C);
    Dex();
    Stx(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x041B);
    And(0x07);
    Tax();
    Dex();
    Sec();
    Sbc(0x04);
    Cmp(0x02);
    if (C()) goto CODE_29D9E1;
    CODE_29D9FD();
CODE_29D9E1:
    CODE_29DA81();
    IncM(0x041B);
    Lda(0x041B);
    And(0x07);
    if (!Z()) return;
    Lda(Ram::Global_OpenReserveBoxFlag);
    if (!Z()) goto CODE_29D9F9;
    LdaImm(0x00);
    Sta(Ram::Global_ReserveBoxState);
    return;
CODE_29D9F9:
    IncM(Ram::Global_ReserveBoxState);
}

// CODE_29D9FD ($29D9FD; line 86851): the row's item tiles (or the blank
// ones when closing).
void LevelEngine::CODE_29D9FD() {
    Lda(Ram::Global_OpenReserveBoxFlag);
    if (!Z()) goto CODE_29DA19;
    LdaImm(0x1C);
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DA0B;
    LdaImm(0x3F);
CODE_29DA0B:
    Sta(0x0B);
    Lda(0x0C);
    Clc();
    Adc(0x1A);
    Sta(0x0C);
    LdaImm(0x02);
    CODE_29DA2A();
    return;
CODE_29DA19:
    LdaImm(0x00);
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DA22;
    LdaImm(kPlayer2);
CODE_29DA22:
    Clc();
    AdcM(Ram::Overworld_ReserveBoxPageIndex);
    Sta(0x0B);
    LdaImm(0x06);
    CODE_29DA2A();
}

// CODE_29DA2A ($29DA2A; line 86877): write $0A+1 items' tiles from slot $0B
// into the stripe at $0C.
void LevelEngine::CODE_29DA2A() {
    Sta(0x0A);
    Lda(Ram::Global_OpenReserveBoxFlag);
    Asl();
    Tax();
    Lda(kDATA_21EE35 + x);
    Sta(0x0D);
    Lda(kDATA_21EE35 + 1 + x);
    Sta(0x0E);
    LdaImm(0x21);  // #DATA_21EEA9>>16
    Sta(0x0F);
CODE_29DA3F:
    Ldy(0x0B);
    Lda(kReserveSlots + y);
    if (Z()) goto CODE_29DA73;
    if (BoxGuestId(R8(kReserveSlots + y))) goto CODE_29DA73; // not in the cartridge: Game draws it (BoxGuests)
    Asl();
    Asl();
    Tay();
    Lda(0x041B);
    And(0x07);
    Cmp(0x04);
    if (Z()) goto CODE_29DA56;
    Tya();
    Ora(0x02);
    Tay();
CODE_29DA56:
    Ldx(0x0C);
    Rep(0x30);
    Txa();
    And(0x00FF);
    Tax();
    Tya();
    Asl();
    Tay();
CODE_29DA62:
    LdaLongY(0x0D);
    Sta(StripeImageUploadTable::LowByte(0) + x);
    Inx();
    Inx();
    Iny();
    Iny();
    Tya();
    And(0x0002);
    if (!Z()) goto CODE_29DA62;
    Sep(0x30);
CODE_29DA73:
    Lda(0x0C);
    Clc();
    Adc(0x06);
    Sta(0x0C);
    IncM(0x0B);
    DecM(0x0A);
    if (!N()) goto CODE_29DA3F;
    CODE_29DA80();
}

// CODE_29DA80 ($29DA80; line 86930): RTS.
void LevelEngine::CODE_29DA80() {}

// CODE_29DA81 ($29DA81; line 86933): the extras on rows 4 and 5.
void LevelEngine::CODE_29DA81() {
    Lda(0x041B);
    And(0x07);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_29DA8A); i) {
        case 0: case 1: case 2: case 3: case 6: case 7: CODE_29DA80(); return;
        case 4: CODE_29DA9A(); return;
        case 5: CODE_29DABD(); return;
        default: DispatchOverrun("DATA_29DA8A", i);
    }
}

// CODE_29DA9A ($29DA9A; line 86948): row 4, the world number and the coins.
void LevelEngine::CODE_29DA9A() {
    SMB3_DrawWorldNumberOnStatusBar_Main();
    Lda(0x041B);
    And(0x08);
    if (!Z()) return;
    CODE_29E6E0();
    Ldx(0x08);
    Lda(0x1F48);
    Cmp(0xF0);
    if (!Z()) goto CODE_29DAB3;
    LdaImm(0xFE);
CODE_29DAB3:
    Sta(StripeImageUploadTable::LowByte(0x14) + x);
    Lda(0x1F49);
    Sta(StripeImageUploadTable::LowByte(0x15) + x);
}

// CODE_29DABD ($29DABD; line 86968): row 5, the player letter, the lives
// and the score.
void LevelEngine::CODE_29DABD() {
    SMB3_DrawPlayerLetterOnStatusBar_Main();
    CODE_29E6AA();
    Ldx(0x08);
    Lda(0x1F4A);
    Cmp(0xF0);
    if (!Z()) goto CODE_29DACF;
    LdaImm(0xFE);
CODE_29DACF:
    Sta(StripeImageUploadTable::LowByte(0x07) + x);
    Lda(0x1F4B);
    Sta(StripeImageUploadTable::LowByte(0x08) + x);
    Lda(0x041B);
    And(0x08);
    if (!Z()) return;
    CODE_29E7AA();
    Ldx(0x08);
    LdyImm(0x00);
CODE_29DAE7:
    Lda(0x1F4C + y);
    Sta(StripeImageUploadTable::LowByte(0x0A) + x);
    Inx();
    Inx();
    Iny();
    Cpy(0x06);
    if (!Z()) goto CODE_29DAE7;
}

// CODE_29DAF5 ($29DAF5; line 86999): state 4, the box is up -- X/Y closes
// it, up/down pages, left/right moves, A/B uses.
void LevelEngine::CODE_29DAF5() {
    Lda(0x0423);
    if (!Z()) { CODE_29DA80(); return; }
    Lda(0xA8);
    if (Z()) goto CODE_29DB01;
    CODE_29DC21();
    return;
CODE_29DB01:
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerPress2P1 + x);
    OraM(Ram::Global_ControllerPress1);
    And(0x40);  // X | Y
    if (Z()) { CODE_29DB21(); return; }
    LdaImm(0x1C);  // Sound0063_OverworldSwitchBlockEjection
    Sta(Ram::Global_SoundCh3);
    CODE_29DB11();
}

// CODE_29DB11 ($29DB11; line 87014): toggle the box open/closed.
void LevelEngine::CODE_29DB11() {
    Lda(Ram::Global_OpenReserveBoxFlag);
    Eor(0x01);
    Sta(Ram::Global_OpenReserveBoxFlag);
    LdaImm(0x00);
    Sta(Ram::Global_ReserveBoxState);
    CODE_29D907();
}

// CODE_29DB21 ($29DB21; line 87022): up/down turns the page.
void LevelEngine::CODE_29DB21() {
CODE_29DB21:
    LdxImm(0x07);
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DB2A;
    LdxImm(kPlayer2 + 0x07);
CODE_29DB2A:
    Lda(kReserveSlots + x);
    if (Z()) goto CODE_29DBA5;
    Lda(Ram::Global_ControllerPress1);
    And(0x0C);  // up | down
    if (Z()) goto CODE_29DBA5;
    Lsr();
    Lsr();
    Lsr();
    Tay();
    if (!Z()) goto CODE_29DB56;
    Lda(Ram::Overworld_ReserveBoxPageIndex);
    Cmp(0x15);
    if (Z()) goto CODE_29DB54;
    Clc();
    Adc(0x07);
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DB4E;
    Clc();
    Adc(kPlayer2);
CODE_29DB4E:
    Tax();
    Lda(kReserveSlots + x);
    if (!Z()) goto CODE_29DB5B;
CODE_29DB54:
    goto CODE_29DBA5;
CODE_29DB56:
    Lda(Ram::Overworld_ReserveBoxPageIndex);
    if (Z()) goto CODE_29DB54;
CODE_29DB5B:
    LdaImm(0x23);  // Sound0063_StepOnLevelTile
    Sta(Ram::Global_SoundCh3);
    Lda(Ram::Overworld_ReserveBoxPageIndex);
    Clc();
    AdcM(kDATA_21EEC9 + y);
    Sta(Ram::Overworld_ReserveBoxPageIndex);
    CmpM(kDATA_21EECB + y);
    if (!Z()) goto CODE_29DB75;
    Lda(kDATA_21EECD + y);
    Sta(Ram::Overworld_ReserveBoxPageIndex);
CODE_29DB75:
    Ldx(Ram::Overworld_ReserveBoxPageIndex);
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DB82;
    Txa();
    Clc();
    Adc(kPlayer2);
    Tax();
CODE_29DB82:
    Ldy(Ram::Level_Player_CurrentCharacter);
    Txa();
    CmpM(kDATA_31EED9 + y);
    if (Z()) goto CODE_29DB90;
    Lda(kReserveSlots + x);
    if (Z()) goto CODE_29DB21;
CODE_29DB90:
    LdaImm(0x0C);
    Sta(0x041B);
    LdaImm(0x03);
    Sta(Ram::Global_ReserveBoxState);
    LdaImm(0x00);
    Sta(Ram::Overworld_ReserveBoxSlotIndex);
    LdaImm(0x48);
    Sta(0x041E);
    return;
CODE_29DBA5:
    Lda(Ram::Global_TilesetFromHeader);
    Cmp(0x07);
    if (Z()) { CODE_29DBBA(); return; }
    LdyImm(0x00);
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DBB5;
    LdyImm(kPlayer2);
CODE_29DBB5:
    Lda(kReserveSlots + y);
    if (!Z()) { CODE_29DBBB(); return; }
    CODE_29DBBA();
}

// CODE_29DBBA ($29DBBA; line 87105): RTS.
void LevelEngine::CODE_29DBBA() {}

// CODE_29DBBB ($29DBBB; line 87108): left/right moves the cursor to the
// next filled slot; else A/B uses the item.
void LevelEngine::CODE_29DBBB() {
    LdxImm(0x01);
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DBC4;
    LdxImm(kPlayer2 + 0x01);
CODE_29DBC4:
    Lda(kReserveSlots + x);
    if (Z()) goto CODE_29DC15;
    Lda(Ram::Global_ControllerPress1);
    And(0x03);  // left | right
    if (Z()) goto CODE_29DC15;
    Lsr();
    Tax();
    LdaImm(0x23);  // Sound0063_StepOnLevelTile
    Sta(Ram::Global_SoundCh3);
CODE_29DBD6:
    Lda(Ram::Overworld_ReserveBoxSlotIndex);
    Clc();
    AdcM(kDATA_21EED5 + x);
    Sta(Ram::Overworld_ReserveBoxSlotIndex);
    Lda(0x041E);
    Clc();
    AdcM(kDATA_21EECF + x);
    Sta(0x041E);
    CmpM(kDATA_21EED1 + x);
    if (!Z()) goto CODE_29DBFB;
    Lda(kDATA_21EED7 + x);
    Sta(Ram::Overworld_ReserveBoxSlotIndex);
    Lda(kDATA_21EED3 + x);
    Sta(0x041E);
CODE_29DBFB:
    Lda(Ram::Overworld_ReserveBoxSlotIndex);
    Clc();
    AdcM(Ram::Overworld_ReserveBoxPageIndex);
    Tay();
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DC0D;
    Tya();
    Clc();
    Adc(kPlayer2);
    Tay();
CODE_29DC0D:
    Lda(kReserveSlots + y);
    if (Z()) goto CODE_29DBD6;
    CODE_29DC49();
    return;
CODE_29DC15:
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerPress2P1 + y);
    OraM(Ram::Global_ControllerPress1);
    And(0x80);  // A | B
    if (Z()) { CODE_29DC49(); return; }
    CODE_29DC21();
}

// CODE_29DC21 ($29DC21; line 87160): use the item under the cursor (not the
// whistle from the canoe).
void LevelEngine::CODE_29DC21() {
    Lda(Ram::Overworld_ReserveBoxSlotIndex);
    Clc();
    AdcM(Ram::Overworld_ReserveBoxPageIndex);
    Tay();
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DC33;
    Tya();
    Clc();
    Adc(kPlayer2);
    Tay();
CODE_29DC33:
    Lda(kReserveSlots + y);
    Cmp(0x0C);  // ReservePowerupID_WarpWhistle
    if (!Z()) goto CODE_29DC46;
    Lda(Ram::Overworld_Player_InCanoeFlag);
    if (Z()) goto CODE_29DC46;
    LdaImm(0x2A);  // Sound0063_Wrong
    Sta(Ram::Global_SoundCh3);
    CODE_29DC49();
    return;
CODE_29DC46:
    ProcessUsedReservePowerup_Main();
}

// CODE_29DC49 ($29DC49; line 87184).
void LevelEngine::CODE_29DC49() {
    CODE_29DF1D();
}

// ProcessUsedReservePowerup_Main ($29DC65; line 87207): the item in slot Y
// is used. Its handlers (DATA_29DC6C) are lambdas: not in the unit's list.
void LevelEngine::ProcessUsedReservePowerup_Main() {
    // CODE_29DB90's tail, which CODE_29DD44 JSRs into (it is inside
    // CODE_29DB21 here): redraw the box from the first slot.
    auto codeDB90 = [this]() {
        LdaImm(0x0C);
        Sta(0x041B);
        LdaImm(0x03);
        Sta(Ram::Global_ReserveBoxState);
        LdaImm(0x00);
        Sta(Ram::Overworld_ReserveBoxSlotIndex);
        LdaImm(0x48);
        Sta(0x041E);
    };
    // CODE_29DCF4 ($29DCF4; line 87290): take the used item out of the
    // box, close the gap, back up a page if this one is now empty, redraw.
    auto codeDCF4 = [this, &codeDB90]() {
        LdaImm(0x1B);  // CardSlots - ReserveSlots - 1
        Sta(0x0E);
        Lda(Ram::Overworld_ReserveBoxSlotIndex);
        Clc();
        AdcM(Ram::Overworld_ReserveBoxPageIndex);
        Tay();
        Lda(Ram::Level_Player_CurrentCharacter);
        if (Z()) goto CODE_29DD11;
        LdaImm(0x1B);
        Clc();
        Adc(kPlayer2);
        Sta(0x0E);
        Tya();
        Clc();
        Adc(kPlayer2);
        Tay();
    CODE_29DD11:
        CpyM(0x0E);
        if (Z()) goto CODE_29DD1F;
        Lda(kReserveSlots + 1 + y);
        Sta(kReserveSlots + y);
        Iny();
        goto CODE_29DD11;
    CODE_29DD1F:
        LdaImm(0x00);
        Sta(kReserveSlots + y);
    CODE_29DD24:
        Ldy(Ram::Overworld_ReserveBoxPageIndex);
        if (Z()) goto CODE_29DD44;
        Lda(Ram::Level_Player_CurrentCharacter);
        if (Z()) goto CODE_29DD33;
        Tya();
        Clc();
        Adc(kPlayer2);
        Tay();
    CODE_29DD33:
        Lda(kReserveSlots + y);
        if (!Z()) goto CODE_29DD44;
        Lda(Ram::Overworld_ReserveBoxPageIndex);
        Sec();
        Sbc(0x07);
        Sta(Ram::Overworld_ReserveBoxPageIndex);
        goto CODE_29DD24;
    CODE_29DD44:
        codeDB90();
        CODE_29DF1D();
    };
    // CODE_29DD66 ($29DD66; line 87362): the "wrong" buzz.
    auto codeDD66 = [this]() {
        LdaImm(0x2A);  // Sound0063_Wrong
        Sta(Ram::Global_SoundCh3);
    };
    // CODE_29DF76 ($29DF76; line 87632): mark the hammered rock's cell
    // ($00 = Y, $01 = X page, $02 = X) as cleared.
    auto codeDF76 = [this]() {
        LdyImm(0x06);
        Lda(0x00);
    CODE_29DF7A:
        CmpM(kDATA_21EF47 + y);
        if (Z()) goto CODE_29DF84;
        Dey();
        if (!N()) goto CODE_29DF7A;
        LdyImm(0x07);
    CODE_29DF84:
        Sty(0x04);
        Lda(0x01);
        Asl();
        Asl();
        Asl();
        Asl();
        Sta(0x03);
        Lda(0x02);
        Lsr();
        Lsr();
        Lsr();
        Lsr();
        OraM(0x03);
        Tay();
        wideHalf_ = 0;
        Ldx(Ram::Level_Player_CurrentCharacter);
        if (Z()) goto CODE_29DFA1;
        if (wideClears) {
            wideHalf_ = 1; // not in the cartridge: a wide pack map's player 2 has his own half
            goto CODE_29DFA1;
        }
        Tya();
        Clc();
        Adc(0x40);
        Tay();
    CODE_29DFA1:
        Ldx(0x04);
        Lda(ClearsAt(y));
        OraM(kDATA_21EF4E + x);
        Sta(ClearsAt(y));
    };

    // UseStandardReservePowerup_Main ($29DC88; line 87230): a power-up --
    // its palette, its sound, its map pose, the puff.
    auto useStandard = [this, &codeDCF4]() {
        Lda(Ram::Overworld_ReserveBoxSlotIndex);
        Clc();
        AdcM(Ram::Overworld_ReserveBoxPageIndex);
        Tay();
        Lda(Ram::Level_Player_CurrentCharacter);
        if (Z()) goto CODE_29DC9A;
        Tya();
        Clc();
        Adc(kPlayer2);
        Tay();
    CODE_29DC9A:
        Ldx(kReserveSlots + y);
        Txa();
        Asl();
        Tay();
        Lda(Ram::Level_Player_CurrentCharacter);
        if (Z()) goto CODE_29DCAA;
        Tya();
        Clc();
        Adc(0x12);
        Tay();
    CODE_29DCAA:
        Phx();
        Rep(0x30);
        Tya();
        And(0x00FF);
        Tay();
        Phb();
        Ldx(kDATA_21EF09 + y);
        LdyImm(0x14E0);  // SMB3_PaletteMirror[$F0]
        LdaImm(0x001F);
        Mvn(0x00, 0x3C);  // RegularMarioPalette>>16
        Plb();
        Sep(0x30);
        Plx();
        LdaImm(0x01);
        Sta(Ram::Global_UpdateEntirePaletteFlag);
        Lda(kDATA_21EEF7 + x);
        Sta(Ram::Global_SoundCh1);
        Lda(kDATA_21EF00 + x);
        Ldx(Ram::Level_Player_CurrentCharacter);
        Sta(Ram::Overworld_PlayerPowerUpPose);
        Cmp(0x07);
        if (Z()) goto CODE_29DCE4;
        Cmp(0x08);
        if (!Z()) goto CODE_29DCE1;
        LdaImm(0x03);
    CODE_29DCE1:
        Sta(0x0747 + x);
    CODE_29DCE4:
        LdaImm(0x14);
        Sta(0x0423);
        Ldx(Ram::Level_Player_CurrentCharacter);
        Lda(Ram::Overworld_Mario_YPosLo + x);
        Sta(0xA6);
        Lda(Ram::Overworld_Mario_XPosLo + x);
        Sta(0xA7);
        codeDCF4();
    };
    // UseReserveStar_Main ($29DD4A; line 87342).
    auto useStar = [this, &codeDCF4]() {
        IncM(Ram::Overworld_UsedReserveStarFlag);
        LdaImm(0x03);
        Sta(0x02C6);
        Stz(0x02C7);
        LdaImm(0x0A);  // Sound0060_GetPowerup
        Sta(Ram::Global_SoundCh1);
        codeDCF4();
        CODE_29DB11();
    };
    // UseReserveAnchor_Main ($29DD60; line 87356).
    auto useAnchor = [this, &codeDCF4, &codeDD66]() {
        Lda(Ram::Overworld_UsedReserveAnchorFlag);
        if (Z()) goto CODE_29DD6C;
        codeDD66();
        return;
    CODE_29DD6C:
        Lda(Ram::Overworld_UsedReserveAnchorFlag);
        Ina();
        Sta(Ram::Overworld_UsedReserveAnchorFlag);
        LdaImm(0x0C);  // Sound0060_CarryItemToGoal
        Sta(Ram::Global_SoundCh1);
        codeDCF4();
        CODE_29DB11();
    };
    // UseReserveMusicBox_Main ($29DD80; line 87377).
    auto useMusicBox = [this, &codeDCF4]() {
        LdaImm(0x02);
        Sta(Ram::Overworld_ActiveMusicBoxFlag);
        LdaImm(0x0E);  // OverworldMusic_MusicBox
        Sta(Ram::Global_MusicCh1);
        codeDCF4();
        CODE_29DB11();
    };
    // UseReserveHammer_Main ($29DD90; line 87389): break a rock next to the
    // player (tiles $51/$52), mark it cleared and redraw it.
    auto useHammer = [this, &codeDCF4, &codeDD66, &codeDF76]() {
        LdaImm(0x03);
        Sta(0x00);
    CODE_29DD94:
        Ldy(0x00);
        CODE_238EFC();
        Sec();
        Sbc(0x51);
        Cmp(0x02);
        if (!C()) goto CODE_29DDA8;
        DecM(0x00);
        if (!N()) goto CODE_29DD94;
        codeDD66();
        return;
    CODE_29DDA8:
        Stx(0x01);
        LsrM(0x01);
        Pha();
        Tax();
        Lda(kDATA_21EF2D + x);
        StaLongY(0x2E);
        Tya();
        Asl();
        Asl();
        Asl();
        Asl();
        Sta(0xA7);
        Sta(0x02);
        Tya();
        And(0xF0);
        Clc();
        Adc(0x10);
        Sta(0xA6);
        Sta(0x00);
        codeDF76();
        if (wideClears) {
            wideHalf_ ^= 1; // the other player's half
        } else {
            Tya();
            Eor(0x40);
            Tay();
        }
        Lda(ClearsAt(y));
        OraM(kDATA_21EF4E + x);
        Sta(ClearsAt(y));
        Ldx(0xA7);
        Lda(0xA6);
        Sec();
        Sbc(0x10);
        CODE_209701();
        Ldx(Ram::Level_Player_CurrentCharacter);
        Lda(Ram::Overworld_Mario_XPosHi + x);
        And(0x01);
        if (Z()) goto CODE_29DDF0;
        Lda(0x0E);
        Ora(0x04);
        Sta(0x0E);
    CODE_29DDF0:
        Pla();
        Pha();
        Asl();
        Tax();
        Rep(0x20);
        Ldy(Ram::Global_StripeImageUploadIndexLo);
        Lda(0x0E);
        Sta(StripeImageUploadTable::LowByte(0) + y);
        Clc();
        Adc(0x0100);
        Sta(StripeImageUploadTable::LowByte(4) + y);
        LdaImm(0x8003);
        Xba();
        Sta(StripeImageUploadTable::LowByte(1) + y);
        Sta(StripeImageUploadTable::LowByte(5) + y);
        Lda(kDATA_21EF2F + x);
        Sta(StripeImageUploadTable::LowByte(2) + y);
        Lda(kDATA_21EF33 + x);
        Sta(StripeImageUploadTable::LowByte(3) + y);
        Lda(kDATA_21EF37 + x);
        Sta(StripeImageUploadTable::LowByte(6) + y);
        Lda(kDATA_21EF3B + x);
        Sta(StripeImageUploadTable::LowByte(7) + y);
        LdaImm(0xFFFF);
        Sta(StripeImageUploadTable::LowByte(8) + y);
        Lda(Ram::Global_StripeImageUploadIndexLo);
        Clc();
        Adc(0x0010);
        Sta(Ram::Global_StripeImageUploadIndexLo);
        Sep(0x20);
        Pla();
        Tax();
        LdaImm(0x07);  // Sound0063_BreakBlock
        Sta(Ram::Global_SoundCh3);
        LdaImm(0x14);
        Sta(0x0423);
        CODE_29DE9E();
        codeDCF4();
    };
    // UseReserveWhistle_Main ($29DE4B; line 87486): start the warp whistle.
    auto useWhistle = [this, &codeDCF4]() {
        Ldy(Ram::Level_Player_CurrentCharacter);
        LdxImm(0x00);
        Lda(Ram::Overworld_Mario_XPosLo + y);
        Sec();
        SbcM(0x0210);
        Cmp(0x80);
        if (C()) goto CODE_29DE5D;
        LdxImm(0x01);
    CODE_29DE5D:
        Stx(0x58);
        Lda(kDATA_21EF3F + x);
        Sta(0x56);
        Lda(Ram::Overworld_Mario_YPosLo + y);
        Sta(0x54);
        Sta(0x7E3974);
        Lda(Ram::Overworld_Mario_YPosLo + y);
        Sta(0x0730);
        Lda(Ram::Overworld_Mario_XPosLo + y);
        Sta(0x0732);
        Lda(Ram::Overworld_Mario_XPosHi + y);
        Sta(0x0731);
        Lda(Ram::Overworld_Mario_UnusedRAM2 + y);
        Sta(0x0733);
        LdxImm(0x01);
        LdaImm(0x00);
        Sta(0x0722 + y);
        Sta(0x0724 + y);
        Sta(0x25);
        Stx(Ram::Overworld_CurrentWarpWhistleState);
        codeDCF4();
        LdaImm(0x0B);  // OverworldMusic_WarpWhistle
        Sta(Ram::Global_MusicCh1);
        CODE_29DB11();
    };

    if (BoxGuestId(R8(kReserveSlots + y))) {
        // Not in the cartridge: another game's item (BoxGuests), used as a
        // Starman is -- the power-up sound, out of the box, the box closed.
        if (boxGuests_->use && boxGuests_->use(R8(kReserveSlots + y))) {
            LdaImm(static_cast<uint8_t>(Def::Define_SMAS_Sound0060_GetPowerup));
            Sta(Ram::Global_SoundCh1);
            codeDCF4();
            CODE_29DB11();
        } else {
            codeDD66();
        }
        return;
    }
    Lda(kReserveSlots + y);
    if (powerUpRules_ != nullptr) {
        // Not in the cartridge: Archipelago's caps. A power-up the file may
        // not use yet (its pose, DATA_21EF00: the power-up it makes; the
        // cloud and the P-wing are their own) is offered for the highest
        // tier held when that would raise the player (BoxOffer.h); else it,
        // or a Starman not held, buzzes and stays in the box, as a second
        // anchor does.
        const uint8_t item = R8(kReserveSlots + y);
        const uint8_t pose = item >= 1 && item <= 8 ? R8(kDATA_21EF00 + item) : 0;
        if (item >= 1 && item <= 8 && pose < 7 && !powerUpRules_->Allows(pose)) {
            const uint8_t now = R8(0x0747 + (R8(Ram::Level_Player_CurrentCharacter) & 0x01));
            const int rank = now >= 4 && now <= 6 ? 4 : now;
            if (boxOffer_ != nullptr && powerUpRules_->cap >= 1 && powerUpRules_->cap > rank) {
                *boxOffer_ = BoxOffer{true, static_cast<uint8_t>(y), item, static_cast<uint8_t>(powerUpRules_->cap)};
                LdaImm(0x22);  // Sound0063_MessageBox
                Sta(Ram::Global_SoundCh3);
                return;
            }
            codeDD66();
            return;
        }
        if (item == 0x09 && powerUpRules_->StarTime() == 0) {
            codeDD66();
            return;
        }
        Lda(kReserveSlots + y);
    }
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_29DC6C); i) {
        case 0x00: CODE_29DBBA(); return;
        case 0x01: case 0x02: case 0x03: case 0x04:
        case 0x05: case 0x06: case 0x07: case 0x08: useStandard(); return;
        case 0x09: useStar(); return;
        case 0x0A: useAnchor(); return;
        case 0x0B: useHammer(); return;
        case 0x0C: useWhistle(); return;
        case 0x0D: useMusicBox(); return;
        default: DispatchOverrun("DATA_29DC6C", i);
    }
}

// CODE_29DE9E ($29DE9E; line 87525): the puff at ($A7, $A6) while $0423
// counts down; the box closes when it runs out.
void LevelEngine::CODE_29DE9E() {
    Lda(0xA6);
    Sec();
    Sbc(0x08);
    Sta(OAMBuffer::YDisp(0x18));
    Sta(OAMBuffer::YDisp(0x19));
    Clc();
    Adc(0x10);
    Sta(OAMBuffer::YDisp(0x1A));
    Sta(OAMBuffer::YDisp(0x1B));
    Lda(0xA7);
    Sec();
    SbcM(0x0210);
    Sec();
    Sbc(0x08);
    Sta(OAMBuffer::XDisp(0x18));
    Sta(OAMBuffer::XDisp(0x1A));
    Clc();
    Adc(0x10);
    Sta(OAMBuffer::XDisp(0x19));
    Sta(OAMBuffer::XDisp(0x1B));
    LdaImm(0x27);
    Sta(OAMBuffer::Prop(0x18));
    LdaImm(0x67);
    Sta(OAMBuffer::Prop(0x19));
    LdaImm(0xA7);
    Sta(OAMBuffer::Prop(0x1A));
    LdaImm(0xE7);
    Sta(OAMBuffer::Prop(0x1B));
    Lda(0x0423);
    And(0x1C);
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21EF41 + y);
    Sta(OAMBuffer::Tile(0x18));
    Sta(OAMBuffer::Tile(0x19));
    Sta(OAMBuffer::Tile(0x1A));
    Sta(OAMBuffer::Tile(0x1B));
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x18));
    Sta(OAMTileSizeBuffer::Slot(0x19));
    Sta(OAMTileSizeBuffer::Slot(0x1A));
    Sta(OAMTileSizeBuffer::Slot(0x1B));
    DecM(0x0423);
    Lda(0x0423);
    if (!Z()) return;
    CODE_29DB11();
}

// CODE_29DF1D ($29DF1D; line 87583): the item under the cursor, as a
// sprite (blinking while $A8 is set).
void LevelEngine::CODE_29DF1D() {
    LdyImm(0xC7);
    Lda(0xA8);
    if (Z()) goto CODE_29DF2B;
    Lda(Ram::Global_FrameCounter);
    And(0x18);
    if (!Z()) goto CODE_29DF2B;
    LdyImm(0xF0);
CODE_29DF2B:
    Sty(OAMBuffer::YDisp(0));
    Lda(Ram::Overworld_ReserveBoxPageIndex);
    Clc();
    AdcM(Ram::Overworld_ReserveBoxSlotIndex);
    Tay();
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29DF40;
    Tya();
    Clc();
    Adc(kPlayer2);
    Tay();
CODE_29DF40:
    Lda(0x041E);
    Sta(OAMBuffer::XDisp(0));
    Rep(0x20);
    Lda(kReserveSlots + y);
    And(0x00FF);
    Tax();
    And(0x0007);
    Asl();
    Sta(0x00);
    Txa();
    And(0x0008);
    Asl();
    Asl();
    OraM(0x00);
    Clc();
    Adc(0x00C0);
    Sta(OAMBuffer::Tile(0));
    Sep(0x20);
    Lda(kDATA_29DF0F + x);
    Asl();
    Ora(0x21);
    Sta(OAMBuffer::Prop(0));
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0));
    if (boxGuests_ != nullptr) {
        // Not in the cartridge: over another game's item (BoxGuests) the
        // cursor's copy hides -- Game draws that item itself.
        uint32_t slot = static_cast<uint32_t>(R8(Ram::Overworld_ReserveBoxPageIndex) + R8(Ram::Overworld_ReserveBoxSlotIndex));
        if (R8(Ram::Level_Player_CurrentCharacter) != 0) slot += kPlayer2;
        if (BoxGuestId(R8(kReserveSlots + slot))) W8(OAMBuffer::YDisp(0), 0xF0);
    }
}

// CODE_29E6AA ($29E6AA; line 88566): the lives' two digits into $1F4A/B.
void LevelEngine::CODE_29E6AA() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    LdyImm(0x00);
    Lda(Ram::Level_Player_MariosLives + x);
    Cmp(0xFF);
    if (!Z()) goto CODE_29E6BA;
    LdaImm(0x90);
    goto CODE_29E6D0;
CODE_29E6BA:
    Cmp(0x63);
    if (N()) goto CODE_29E6C3;
    LdaImm(0x62);
    Sta(Ram::Level_Player_MariosLives + x);
CODE_29E6C3:
    Ina();
CODE_29E6C4:
    Cmp(0x0A);
    if (N()) goto CODE_29E6CE;
    Sec();
    Sbc(0x0A);
    Iny();
    goto CODE_29E6C4;
CODE_29E6CE:
    Ora(0x90);
CODE_29E6D0:
    Sta(0x1F4B);
    Tya();
    if (!Z()) goto CODE_29E6DA;
    LdaImm(0xAD);
    goto CODE_29E6DC;
CODE_29E6DA:
    Ora(0x90);
CODE_29E6DC:
    Sta(0x1F4A);
}

// CODE_29E6E0 ($29E6E0; line 88607): pay out $0422 coins (100 = a 1-up)
// and put the coins' two digits in $1F48/9. After a 1-up A holds the
// sound ID ($05), not the count, when the digits are taken (retail).
void LevelEngine::CODE_29E6E0() {
    LdaImm(0x22);  // CoinCount - ReserveSlots
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29E6EA;
    Clc();
    Adc(kPlayer2);
CODE_29E6EA:
    LdyImm(0x00);
    Tax();
    Lda(kReserveSlots + x);
    Clc();
    AdcM(Ram::Global_CoinsToGive);
    Sta(kReserveSlots + x);
    Cmp(0x64);
    if (!C()) goto CODE_29E70C;
    Sec();
    Sbc(0x64);
    Sta(kReserveSlots + x);
    Ldx(Ram::Level_Player_CurrentCharacter);
    IncM(Ram::Level_Player_MariosLives + x);
    LdaImm(0x05);  // Sound0063_1up
    Sta(Ram::Global_SoundCh3);
CODE_29E70C:
    Cmp(0x0A);
    if (N()) goto CODE_29E716;
    Sec();
    Sbc(0x0A);
    Iny();
    goto CODE_29E70C;
CODE_29E716:
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Ora(0x90);
    Sta(0x1F49);
    Tya();
    if (!Z()) goto CODE_29E725;
    LdaImm(0xAD);
    goto CODE_29E727;
CODE_29E725:
    Ora(0x90);
CODE_29E727:
    Sta(0x1F48);
    LdaImm(0x00);
    Sta(Ram::Global_CoinsToGive);
}

// SMB3_DrawWorldNumberOnStatusBar_Main ($29E730; line 105575): a stripe
// with the world digit.
void LevelEngine::SMB3_DrawWorldNumberOnStatusBar_Main() {
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    Ldx(Ram::Global_CurrentWorld);
    Inx();
    Txa();
    Ora(0x90);
    Sta(StripeImageUploadTable::LowByte(2) + y);
    LdaImm(0x22);
    Sta(StripeImageUploadTable::HighByte(2) + y);
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(3) + y);
    LdxImm(0x0F);
    Txa();
    Sta(StripeImageUploadTable::LowByte(0) + y);
    LdaImm(0x26);
    Sta(StripeImageUploadTable::HighByte(0) + y);
    LdaImm(0x00);
    Sta(StripeImageUploadTable::LowByte(1) + y);
    LdaImm(0x01);
    Sta(StripeImageUploadTable::HighByte(1) + y);
    Lda(Ram::Global_StripeImageUploadIndexLo);
    Clc();
    Adc(0x06);
    Sta(Ram::Global_StripeImageUploadIndexLo);
}

// SMB3_DrawPlayerLetterOnStatusBar_Main ($29E766; line 105532): a stripe
// with the player's two letter tiles.
void LevelEngine::SMB3_DrawPlayerLetterOnStatusBar_Main() {
    Lda(Ram::Level_Player_CurrentCharacter);
    Asl();
    Tax();
    LdaImm(0x01);
    Sta(Ram::Global_ScratchRAM0E);
    Ldy(Ram::Global_StripeImageUploadIndexLo);
CODE_29E772:
    Lda(kStatusBarPlayerLetterTiles + x);
    Sta(StripeImageUploadTable::LowByte(2) + y);
    LdaImm(0x22);
    Sta(StripeImageUploadTable::HighByte(2) + y);
    Inx();
    Iny();
    Iny();
    DecM(Ram::Global_ScratchRAM0E);
    if (!N()) goto CODE_29E772;
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(2) + y);
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    LdaImm(0x0F);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    LdaImm(0x42);
    Sta(StripeImageUploadTable::HighByte(0) + y);
    LdaImm(0x00);
    Sta(StripeImageUploadTable::LowByte(1) + y);
    LdaImm(0x03);
    Sta(StripeImageUploadTable::HighByte(1) + y);
    Lda(Ram::Global_StripeImageUploadIndexLo);
    Clc();
    Adc(0x08);
    Sta(Ram::Global_StripeImageUploadIndexLo);
}

// CODE_29E7AA ($29E7AA; line 88661): add the points to give to the score
// and put its six digits in $1F4C (capped at 9999990).
void LevelEngine::CODE_29E7AA() {
    Lda(Ram::Level_Player_CurrentScoreLo);
    Clc();
    AdcM(Ram::Global_PointsToGiveLo);
    Sta(Ram::Level_Player_CurrentScoreLo);
    Sta(0x00);
    Lda(Ram::Level_Player_CurrentScoreMid);
    AdcM(Ram::Global_PointsToGiveMid);
    Sta(Ram::Level_Player_CurrentScoreMid);
    Sta(0x01);
    Lda(Ram::Level_Player_CurrentScoreHi);
    Adc(0x00);
    Sta(Ram::Level_Player_CurrentScoreHi);
    Sta(0x02);
    LdyImm(0x00);
    LdxImm(0x05);
CODE_29E7CF:
    Lda(0x00);
    Sec();
    SbcM(kDATA_21F00C + x);
    Sta(0x00);
    Lda(0x01);
    SbcM(kDATA_21F006 + x);
    Sta(0x01);
    Lda(0x02);
    SbcM(kDATA_21F000 + x);
    Sta(0x02);
    if (!C()) goto CODE_29E7EF;
    IncM(0x069E);
    goto CODE_29E7CF;
CODE_29E7EF:
    Lda(0x00);
    Clc();
    AdcM(kDATA_21F00C + x);
    Sta(0x00);
    Lda(0x01);
    AdcM(kDATA_21F006 + x);
    Sta(0x01);
    Lda(0x02);
    AdcM(kDATA_21F000 + x);
    Sta(0x02);
    Lda(0x069E);
    Ora(0x90);
    Sta(0x1F4C + y);
    LdaImm(0x00);
    Sta(0x069E);
    Iny();
    Dex();
    if (!N()) goto CODE_29E7CF;
    Lda(0x1F4C);
    Cmp(0x9A);
    if (!C()) goto CODE_29E835;
    LdxImm(0x02);
CODE_29E822:
    Lda(kDATA_21F012 + x);
    Sta(Ram::Level_Player_CurrentScoreHi + x);
    Dex();
    if (!N()) goto CODE_29E822;
    LdxImm(0x05);
    LdaImm(0x99);
CODE_29E82F:
    Sta(0x1F4C + x);
    Dex();
    if (!N()) goto CODE_29E82F;
CODE_29E835:
    Stz(Ram::Global_PointsToGiveLo);
    Stz(Ram::Global_PointsToGiveMid);
}

// CODE_29EB63 ($29EB63; line 89048): queue the pause menu's graphics
// ($38B000, $800 bytes) for VRAM $7C00.
void LevelEngine::CODE_29EB63() {
    Rep(0x20);
    LdaImm(0x7C00);
    Sta(0x023E);
    LdaImm(0xB000);  // SMB3_PauseMenuGFX_Main
    Sta(0x0240);
    LdxImm(0x38);
    Stx(0x0242);
    LdaImm(0x0800);  // SMB3_PauseMenuGFX_End - SMB3_PauseMenuGFX_Main
    Sta(0x02CA);
    Sep(0x20);
}

// CODE_29EBB7 ($29EBB7; line 89095): Start on the map -- open the pause
// menu, or start closing it.
void LevelEngine::CODE_29EBB7() {
    Phx();
    Phy();
    Lda(Ram::Level_PauseMenuStatus);
    if (!Z()) goto CODE_29EBEA;
    CODE_29EB63();
    CODE_29F153();
    CODE_29F0E1();
    CODE_29EC16();
    LdaImm(0x01);
    Sta(Abs(0x396D));  // `STA.w $396D`: open bus under DB = $21 (retail)
    Sta(Ram::Level_PauseMenuStatus);
    Stz(Ram::Level_PauseMenuCursorPos);
    Stz(0x028F);
    Stz(0x0290);
    Stz(0x02DD);
    LdaImm(0xF1);  // LevelMusic_LowerVolumeCommand
    Sta(Ram::Global_MusicCh1);
    LdaImm(0x43);  // Sound0060_Pause1
    Sta(Ram::Global_SoundCh1);
    goto CODE_29EBF4;
CODE_29EBEA:
    LdaImm(0x11);
    Sta(0x028B);
    LdaImm(0x03);
    Sta(Ram::Level_PauseMenuStatus);
CODE_29EBF4:
    Ply();
    Plx();
}

// CODE_29EBF7 ($29EBF7; line 89129): the pause menu's frame, a `JMP ($0000)`
// through DATA_29EC0E by Level_PauseMenuStatus: 1 CODE_29EFB3 (the window
// opens), 2 CODE_29EC39 (the menu), 3 CODE_29F01F (the window closes);
// entry 0 is $0000, a jump into low RAM. None of the three is in the unit's
// list, so they are lambdas here with the routines only they reach. Each
// ends `PLY / PLX / PLB / RTL`, the pushes made here.
void LevelEngine::CODE_29EBF7() {
    // CODE_29EB7F ($29EB7F; line 89063): queue $3FB800 ($800 bytes) for VRAM
    // $7C00 (SMB3_Bank3FGraphics_Sprite_Global3).
    auto codeEB7F = [this]() {
        Rep(0x20);
        LdaImm(0x7C00);
        Sta(0x023E);
        LdaImm(0xB800);
        Sta(0x0240);
        LdxImm(0x3F);
        Stx(0x0242);
        LdaImm(0x0800);
        Sta(0x02CA);
        Sep(0x20);
    };
    // CODE_29EB9B ($29EB9B; line 89078): the same from $38F800
    // (SMB3_Bank38Graphics_Sprite_Overworld + $3800).
    auto codeEB9B = [this]() {
        Rep(0x20);
        LdaImm(0x7C00);
        Sta(0x023E);
        LdaImm(0xF800);
        Sta(0x0240);
        LdxImm(0x38);
        Stx(0x0242);
        LdaImm(0x0800);
        Sta(0x02CA);
        Sep(0x20);
    };
    // Game's routines: `JSL SMB3_SaveGame_Main` and the SMAS arm's
    // `JML SMAS_ResetToSMASTitleScreen_Main` (never returns).
    auto saveGame = [this]() { HostCall(0x00922D); };
    auto resetToTitle = [this]() { HostCall(0x0080DE); };
    // CODE_29EDB9 ($29EDB9; line 89400): the world-select pause menu's
    // save -- the score, world 8's map sprites, no levels cleared.
    auto codeEDB9 = [this, &saveGame]() {
        LdxImm(0x00);
        Lda(Ram::Level_Player_CurrentCharacter);
        if (Z()) goto CODE_29EDC2;
        LdxImm(kPlayer2);
    CODE_29EDC2:
        Lda(Ram::Level_Player_CurrentScoreHi);
        Sta(kScore + x);
        Lda(Ram::Level_Player_CurrentScoreMid);
        Sta(kScore + 1 + x);
        Lda(Ram::Level_Player_CurrentScoreLo);
        Sta(kScore + 2 + x);
        Rep(0x20);
        LdxImm(0x08);
    CODE_29EDD8:
        Lda(kWorld8SpriteYPosLo + x);
        Sta(Ram::Overworld_OWSpr_InitialYPosLo + x);
        Lda(kWorld8SpriteXPosHi + x);
        Sta(Ram::Overworld_OWSpr_InitialXPosHi + x);
        Lda(kWorld8SpriteXPosLo + x);
        Sta(Ram::Overworld_OWSpr_InitialXPosLo + x);
        Lda(kWorld8SpriteID + x);
        Sta(Ram::Overworld_OWSpr_SpriteID + x);
        Dex();
        Dex();
        if (!N()) goto CODE_29EDD8;
        Sep(0x20);
        LdxImm(0x7F);
    CODE_29EDFC:
        Stz(Ram::Overworld_LevelsClearedBits + x);
        Dex();
        if (!N()) goto CODE_29EDFC;
        if (wideClears) { // not in the cartridge: a wide pack map's bitmap too
            for (uint32_t i = 0; i < 0x200; ++i) bus_.Write8(Smb3MapOverlay::kWideClears + i, 0x00);
        }
        saveGame();
    };
    // The pause menu's close: PLY / PLX / PLB / RTL.
    auto leave = [this]() {
        Ply();
        Plx();
        Plb();
    };

    // CODE_29EC39 ($29EC39; line 89169): draw the menu's letters and its
    // frame, then run its cursor.
    auto codeEC39 = [this, &codeEDB9, &saveGame, &resetToTitle, &leave]() {
        Rep(0x10);
        LdyImm(0x0010);
        LdxImm(0x0000);
        LdaImm(0x48);
        Sta(0x01);
    CODE_29EC45:
        LdaImm(0x58);
        Sta(0x00);
    CODE_29EC49:
        Lda(Ram::WorldRollcall_OpenPauseMenuFlag);
        if (Z()) goto CODE_29EC53;
        Lda(Abs(kDATA_29EF64) + x);
        goto CODE_29EC56;
    CODE_29EC53:
        Lda(Abs(kDATA_29EF15) + x);
    CODE_29EC56:
        if (!N()) goto CODE_29EC70;
        Inx();
        Ina();
        if (Z()) goto CODE_29ECA5;
    CODE_29EC5C:
        Lda(0x00);
        Clc();
        Adc(0x08);
        Sta(0x00);
        Cmp(0xC0);
        if (!C()) goto CODE_29EC49;
        Lda(0x01);
        Clc();
        Adc(0x08);
        Sta(0x01);
        goto CODE_29EC45;
    CODE_29EC70:
        Clc();
        Adc(0xC0);
        Sta(OAMBuffer::Tile(0) + y);
        Lda(0x00);
        Sta(OAMBuffer::XDisp(0) + y);
        Lda(0x01);
        Sta(OAMBuffer::YDisp(0) + y);
        Lda(Ram::Overworld_EnableDarknessFlag);
        if (Z()) goto CODE_29EC89;
        LdaImm(0x2B);
        goto CODE_29EC8B;
    CODE_29EC89:
        LdaImm(0x21);
    CODE_29EC8B:
        Sta(OAMBuffer::Prop(0) + y);
        Rep(0x20);
        Phy();
        Tya();
        Lsr();
        Lsr();
        Tay();
        LdaImm(0x0000);
        Sta(OAMTileSizeBuffer::Slot(0) + y);
        Ply();
        Sep(0x20);
        Inx();
        Iny();
        Iny();
        Iny();
        Iny();
        goto CODE_29EC5C;
    CODE_29ECA5:
        LdaImm(0x40);
        Sta(0x01);
    CODE_29ECA9:
        LdaImm(0x40);
        Sta(0x00);
    CODE_29ECAD:
        Lda(0x00);
        Sta(OAMBuffer::XDisp(0) + y);
        Clc();
        Adc(0x10);
        Sta(0x00);
        Lda(0x01);
        Sta(OAMBuffer::YDisp(0) + y);
        LdaImm(0xCD);
        Sta(OAMBuffer::Tile(0) + y);
        Lda(Ram::Overworld_EnableDarknessFlag);
        if (Z()) goto CODE_29ECCA;
        LdaImm(0x2B);
        goto CODE_29ECCC;
    CODE_29ECCA:
        LdaImm(0x21);
    CODE_29ECCC:
        Sta(OAMBuffer::Prop(0) + y);
        Rep(0x20);
        Phy();
        Tya();
        Lsr();
        Lsr();
        Tay();
        LdaImm(0x0002);
        Sta(OAMTileSizeBuffer::Slot(0) + y);
        Ply();
        Sep(0x20);
        Iny();
        Iny();
        Iny();
        Iny();
        Lda(0x00);
        Cmp(0xD0);
        if (!C()) goto CODE_29ECAD;
        Lda(0x01);
        Cmp(0x80);
        if (C()) goto CODE_29ECF6;
        Clc();
        Adc(0x10);
        Sta(0x01);
        goto CODE_29ECA9;
    CODE_29ECF6:
        Sep(0x10);
        LdyImm(0x00);
        Lda(Ram::WorldRollcall_OpenPauseMenuFlag);
        if (!Z()) goto CODE_29ED02;
        goto CODE_29EE07;

        // The world-select pause menu: CONTINUE / SAVE AND QUIT.
    CODE_29ED02:
        Ldx(Ram::Level_Player_CurrentCharacter);
        Lda(Ram::Global_ControllerPress1P1 + x);
        And(0x2C);  // up | down | select
        Sta(0x0F);
        Lda(Ram::Level_PauseMenuStatus);
        Cmp(0x01);
        if (Z()) goto CODE_29ED4A;
        Lda(0x0F);
        And(0x20);  // select
        if (Z()) goto CODE_29ED22;
        LdaImm(0x01);
        EorM(Ram::Level_PauseMenuCursorPos);
        Sta(Ram::Level_PauseMenuCursorPos);
        goto CODE_29ED42;
    CODE_29ED22:
        Lda(0x0F);
        And(0x08);  // up
        if (Z()) goto CODE_29ED32;
        Lda(Ram::Level_PauseMenuCursorPos);
        if (Z()) goto CODE_29ED4A;
        Stz(Ram::Level_PauseMenuCursorPos);
        goto CODE_29ED42;
    CODE_29ED32:
        Lda(0x0F);
        And(0x04);  // down
        if (Z()) goto CODE_29ED4A;
        Lda(Ram::Level_PauseMenuCursorPos);
        if (!Z()) goto CODE_29ED4A;
        LdaImm(0x01);
        Sta(Ram::Level_PauseMenuCursorPos);
    CODE_29ED42:
        LdaImm(0x01);  // Sound0063_Coin
        Sta(Ram::Global_SoundCh3);
        Stz(0x028F);
    CODE_29ED4A:
        IncM(0x028F);
        LdaImm(0x5C);
        Sta(OAMBuffer::XDisp(0) + y);
        Ldx(Ram::Level_PauseMenuCursorPos);
        Lda(Abs(kDATA_29EF11) + x);
        Sta(OAMBuffer::YDisp(0) + y);
        Lda(0x028F);
        And(0x10);
        Lsr();
        Lsr();
        Lsr();
        Lsr();
        Tax();
        Lda(Abs(kPauseMenuCursorTile) + x);
        Sta(OAMBuffer::Tile(0) + y);
        LdaImm(0x23);
        Sta(OAMBuffer::Prop(0) + y);
        LdaImm(0x00);
        Sta(OAMTileSizeBuffer::Slot(0) + y);
        Lda(Ram::Level_PauseMenuStatus);
        Cmp(0x01);
        if (Z()) goto CODE_29EDB5;
        Ldx(Ram::Level_Player_CurrentCharacter);
        Lda(Ram::Global_ControllerPress1P1 + x);
        And(0x10);  // start
        if (Z()) goto CODE_29EDB5;
        LdaImm(0x22);
        Sta(0x02DD);
        Lda(Ram::Level_PauseMenuCursorPos);
        if (!Z()) goto CODE_29ED96;
        LdaImm(0x43);  // Sound0060_Pause1
        Sta(Ram::Global_SoundCh1);
        goto CODE_29ED9B;
    CODE_29ED96:
        LdaImm(0x3B);  // Sound0060_SaveGame
        Sta(Ram::Global_SoundCh1);
    CODE_29ED9B:
        CODE_20804D();
        DecM(0x02DD);
        if (!Z()) goto CODE_29ED9B;
        Lda(Ram::Level_PauseMenuCursorPos);
        if (Z()) goto CODE_29EDAC;
        codeEDB9();
    CODE_29EDAC:
        LdaImm(0xF3);  // LevelMusic_CopyOfMusicFade
        Sta(Ram::Global_MusicCh1);
        resetToTitle();
        return;
    CODE_29EDB5:
        leave();
        return;

        // The map's pause menu: CONTINUE / SAVE / SAVE AND QUIT.
    CODE_29EE07:
        Ldx(Ram::Level_Player_CurrentCharacter);
        Lda(Ram::Global_ControllerPress1P1 + x);
        And(0x2C);  // up | down | select
        Sta(0x0F);
        Lda(Ram::Level_PauseMenuStatus);
        Cmp(0x01);
        if (Z()) goto CODE_29EE6F;
        Cmp(0x03);
        if (Z()) goto CODE_29EE6F;
        Lda(0x0F);
        if (Z()) goto CODE_29EE6F;
        And(0x20);  // select
        if (!Z()) goto CODE_29EE5A;
        Lda(0x0F);
        And(0x08);  // up
        if (!Z()) goto CODE_29EE43;
        IncM(Ram::Level_PauseMenuCursorPos);
        Lda(Ram::Level_PauseMenuCursorPos);
        Cmp(0x03);
        if (!C()) goto CODE_29EE39;
        DecM(Ram::Level_PauseMenuCursorPos);
        goto CODE_29EE6F;
    CODE_29EE39:
        LdaImm(0x01);  // Sound0063_Coin
        Sta(Ram::Global_SoundCh3);
        Stz(0x028F);
        goto CODE_29EE6F;
    CODE_29EE43:
        DecM(Ram::Level_PauseMenuCursorPos);
        Lda(Ram::Level_PauseMenuCursorPos);
        if (!N()) goto CODE_29EE50;
        IncM(Ram::Level_PauseMenuCursorPos);
        goto CODE_29EE6F;
    CODE_29EE50:
        LdaImm(0x01);
        Sta(Ram::Global_SoundCh3);
        Stz(0x028F);
        goto CODE_29EE6F;
    CODE_29EE5A:
        IncM(Ram::Level_PauseMenuCursorPos);
        Lda(Ram::Level_PauseMenuCursorPos);
        Cmp(0x03);
        if (!C()) goto CODE_29EE67;
        Stz(Ram::Level_PauseMenuCursorPos);
    CODE_29EE67:
        LdaImm(0x01);
        Sta(Ram::Global_SoundCh3);
        Stz(0x028F);
    CODE_29EE6F:
        LdaImm(0x4C);
        Sta(OAMBuffer::XDisp(0) + y);
        Ldx(Ram::Level_PauseMenuCursorPos);
        Lda(Abs(kPauseMenuCursorYDisp) + x);
        Sta(OAMBuffer::YDisp(0) + y);
        Lda(0x028F);
        And(0x10);
        Lsr();
        Lsr();
        Lsr();
        Lsr();
        Tax();
        Lda(Abs(kPauseMenuCursorTile) + x);
        Sta(OAMBuffer::Tile(0) + y);
        Lda(Ram::Overworld_EnableDarknessFlag);
        if (Z()) goto CODE_29EE96;
        LdaImm(0x2B);
        goto CODE_29EE98;
    CODE_29EE96:
        LdaImm(0x23);
    CODE_29EE98:
        Sta(OAMBuffer::Prop(0) + y);
        LdaImm(0x00);
        Sta(OAMTileSizeBuffer::Slot(0) + y);
        IncM(0x028F);
        Lda(0x0290);
        if (Z()) goto CODE_29EF07;
        Lda(Ram::Global_ControllerPress1);
        And(0x10);  // start
        if (Z()) goto CODE_29EF07;
        Lda(Ram::Level_PauseMenuCursorPos);
        if (Z()) goto CODE_29EF07;
        LdxImm(0x00);
        Ldy(Ram::Level_Player_CurrentCharacter);
        if (Z()) goto CODE_29EEBC;
        LdxImm(kPlayer2);
    CODE_29EEBC:
        Lda(Ram::Level_Player_CurrentScoreHi);
        Sta(kScore + x);
        Lda(Ram::Level_Player_CurrentScoreMid);
        Sta(kScore + 1 + x);
        Lda(Ram::Level_Player_CurrentScoreLo);
        Sta(kScore + 2 + x);
        LdaImm(0x3B);  // Sound0060_SaveGame
        Sta(Ram::Global_SoundCh1);
        Lda(Ram::Level_PauseMenuCursorPos);
        Cmp(0x01);
        if (Z()) goto CODE_29EEDF;
        LdaImm(0xF3);  // LevelMusic_CopyOfMusicFade
        Sta(Ram::Global_MusicCh1);
    CODE_29EEDF:
        saveGame();
        LdaImm(0x22);
        Sta(0x02DD);
    CODE_29EEE8:
        CODE_20804D();
        DecM(0x02DD);
        if (!Z()) goto CODE_29EEE8;
        Stz(0x0290);
        Lda(Ram::Level_PauseMenuCursorPos);
        Cmp(0x01);
        if (Z()) goto CODE_29EF07;
        Stz(Ram::Global_SoundCh1);
        LdaImm(0x80);  // LevelMusic_MusicFade
        Sta(Ram::Global_MusicCh1);
        resetToTitle();
        return;
    CODE_29EF07:
        Stz(0x02DD);
        leave();
    };

    // Rebuild the window's HDMA table: $FF everywhere, then ($0281, $0283)
    // on rows $0285-$0289 (A and X 16-bit).
    auto fillWindow = [this]() {
        LdxImm(0x007E);
        LdaImm(0x00FF);
    CODE_29EFE9:
        Sta(Ram::Global_WindowHDMATable1 + x);
        Sta(Ram::Global_WindowHDMATable1 + 0x80 + x);
        Sta(Ram::Global_WindowHDMATable1 + 0x0100 + x);
        Sta(Ram::Global_WindowHDMATable1 + 0x0180 + x);
        Dex();
        Dex();
        if (!N()) goto CODE_29EFE9;
        Lda(0x0283);
        Xba();
        OraM(0x0281);
        Ldx(0x0285);
    CODE_29F007:
        Sta(Ram::Global_WindowHDMATable1 + x);
        Inx();
        Inx();
        CpxM(0x0289);
        if (!Z()) goto CODE_29F007;
    };

    // CODE_29EFB3 ($29EFB3; line 89631): the window grows for $028B frames,
    // then the menu takes input.
    auto codeEFB3 = [this, &codeEC39, &fillWindow]() {
        Lda(0x028B);
        if (Z()) goto CODE_29F016;
        if (N()) goto CODE_29F016;
        Rep(0x30);
        DecM(0x028B);
        DecM(0x0281);
        DecM(0x0281);
        IncM(0x0283);
        IncM(0x0283);
        DecM(0x0285);
        DecM(0x0285);
        DecM(0x0285);
        DecM(0x0285);
        IncM(0x0289);
        IncM(0x0289);
        IncM(0x0289);
        IncM(0x0289);
        fillWindow();
        Sep(0x30);
        goto CODE_29F01C;
    CODE_29F016:
        IncM(Ram::Level_PauseMenuStatus);
        IncM(0x0290);
    CODE_29F01C:
        codeEC39();
    };

    // CODE_29F01F ($29F01F; line 89680): the window shrinks, then the menu
    // closes and the screen settings come back.
    auto codeF01F = [this, &codeEC39, &fillWindow, &codeEB7F, &codeEB9B, &leave]() {
        Lda(0x028B);
        Cmp(0x11);
        if (!Z()) goto CODE_29F02C;
        DecM(0x028B);
        codeEC39();
        return;
    CODE_29F02C:
        Cmp(0x10);
        if (!Z()) goto CODE_29F03F;
        LdaImm(0xF2);  // LevelMusic_RestoreVolumeCommand
        Sta(Ram::Global_MusicCh1);
        Lda(Ram::Level_PauseMenuCursorPos);
        if (!Z()) goto CODE_29F03F;
        LdaImm(0x43);  // Sound0060_Pause1
        Sta(Ram::Global_SoundCh1);
    CODE_29F03F:
        Lda(0x028B);
        if (Z()) goto CODE_29F0A2;
        if (N()) goto CODE_29F0A2;
        Rep(0x30);
        IncM(0x0281);
        IncM(0x0281);
        DecM(0x0283);
        DecM(0x0283);
        IncM(0x0285);
        IncM(0x0285);
        IncM(0x0285);
        IncM(0x0285);
        DecM(0x0289);
        DecM(0x0289);
        DecM(0x0289);
        DecM(0x0289);
        DecM(0x028B);
        fillWindow();
        Sep(0x30);
        codeEC39();
        return;
    CODE_29F0A2:
        Stz(Ram::Level_PauseMenuStatus);
        Stz(Abs(0x396D));  // Glitch: open bus (DB = $29)
        Stz(Ram::Global_BG1And2WindowMaskSettingsMirror);
        Stz(Ram::Global_BG3And4WindowMaskSettingsMirror);
        Lda(Ram::Global_ObjectAndColorWindowSettingsMirror);
        Eor(0x33);
        Sta(Ram::Global_ObjectAndColorWindowSettingsMirror);
        Lda(0x0287);
        Sta(Ram::Global_MainScreenWindowMaskMirror);
        Lda(0x0288);
        Sta(Ram::Global_SubScreenWindowMaskMirror);
        Lda(0x037A);
        if (!Z()) goto CODE_29F0CC;
        codeEB9B();
        goto CODE_29F0CF;
    CODE_29F0CC:
        codeEB7F();
    CODE_29F0CF:
        Stz(0x037A);
        Lda(Ram::Global_HDMAEnableMirror);
        And(0xF7);
        Sta(Ram::Global_HDMAEnableMirror);
        leave();
    };

    Phb();
    Phk(0x29);
    Plb();
    Phx();
    Phy();
    Lda(Ram::Level_PauseMenuStatus);
    Asl();
    Tax();
    Lda(Abs(kDATA_29EC0E) + x);
    Sta(0x00);
    Lda(Abs(kDATA_29EC0E + 1) + x);
    Sta(0x01);
    const unsigned index = x >> 1;
    switch (x) {
        case 0x02: codeEFB3(); return;
        case 0x04: codeEC39(); return;
        case 0x06: codeF01F(); return;
        case 0x00: Untranslated("DATA_29EC0E index $00 (a JMP to $290000, low RAM)");
        default: DispatchOverrun("DATA_29EC0E", index);
    }
}

// CODE_29EC16 ($29EC16; line 89152): the window's starting edges and its
// $10-frame count.
void LevelEngine::CODE_29EC16() {
    Rep(0x20);
    LdaImm(0x0010);
    Sta(0x028B);
    LdaImm(0x0064);
    Sta(0x0281);
    LdaImm(0x00A4);
    Sta(0x0283);
    LdaImm(0x00C0);
    Sta(0x0285);
    LdaImm(0x00D0);
    Sta(0x0289);
    Sep(0x20);
}

// CODE_29F0E1 ($29F0E1; line 89771): clear the window's HDMA table, point
// HDMA channel 3 at it (window 1's edges) and set the window masks.
void LevelEngine::CODE_29F0E1() {
    Phb();
    LdaImm(0x7F);  // #!RAM_SMB3_Global_WindowHDMATable1>>16
    Pha();
    Plb();
    Rep(0x30);
    LdxImm(0x007E);
    LdaImm(0x0000);
CODE_29F0EE:
    Sta(Abs(kWindowTable) + x);
    Sta(Abs(kWindowTable + 0x80) + x);
    Sta(Abs(kWindowTable + 0x0100) + x);
    Sta(Abs(kWindowTable + 0x0180) + x);
    Dex();
    Dex();
    if (!N()) goto CODE_29F0EE;
    Plb();
    Sep(0x20);
    LdxImm(0x2641);  // $2126 (WH0), mode $41
    Stx(Abs(0x4330));
    LdxImm(0xF14C);  // DATA_29F14C
    Stx(Abs(0x4332));
    LdaImm(0x29);
    Sta(Abs(0x4334));
    LdaImm(0x7F);
    Sta(Abs(0x4337));
    LdaImm(0x22);
    Sta(Ram::Global_BG1And2WindowMaskSettingsMirror);
    LdaImm(0x02);
    Sta(Ram::Global_BG3And4WindowMaskSettingsMirror);
    Lda(Ram::Global_ObjectAndColorWindowSettingsMirror);
    Ora(0x33);
    Sta(Ram::Global_ObjectAndColorWindowSettingsMirror);
    Lda(Ram::Global_MainScreenWindowMaskMirror);
    Sta(0x0287);
    Lda(Ram::Global_SubScreenWindowMaskMirror);
    Sta(0x0288);
    Lda(Ram::Global_MainScreenLayersMirror);
    Sta(Ram::Global_MainScreenWindowMaskMirror);
    Lda(Ram::Global_SubScreenLayersMirror);
    Sta(Ram::Global_SubScreenWindowMaskMirror);
    Sep(0x10);
    Lda(Ram::Global_HDMAEnableMirror);
    Ora(0x08);
    Sta(Ram::Global_HDMAEnableMirror);
}

// CODE_29F153 ($29F153; line 89825): fill $7F9000-$7F91BF with $00FF.
void LevelEngine::CODE_29F153() {
    Phb();
    LdaImm(0x7F);
    Pha();
    Plb();
    Rep(0x30);
    LdxImm(0x01A0);
CODE_29F15D:
    LdaImm(0x00FF);
    for (uint16_t k = 0; k < 0x20; k += 2) Sta(Abs(static_cast<uint16_t>(kWindowTable + k)) + x);
    Txa();
    Sec();
    Sbc(0x0020);
    Tax();
    if (!N()) goto CODE_29F15D;
    Sep(0x30);
    Plb();
}

} // namespace Games::SMB3
