// The pipe exit's sublevel swaps (M4; see LevelEngine.h): CODE_29E01B, which
// the level loop's $0414 exit (Game::PipeExit_CODE_29DFAD) runs between the
// fade out and the reload, picks where the next load starts by $0414 --
// the sublevel and back (1), the world's generic bonus room and back (2),
// the level's secondary entrance (3), the world's end-of-level pipe room
// (4), or the tileset-7 room (5) -- and places the player and the camera.
// Plus CODE_2097BA, the loaders' start column, which it ends on.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_29DFAE = 0x29E022;                  // CODE_29E01B's dispatch (named DATA_29DFAE)
constexpr uint32_t kGenericBonusRoomLevelDataPtrs = 0x21EF56;  // per world, 3 bytes
constexpr uint32_t kGenericBonusRoomSpriteDataPtrs = 0x21EF6E; // per world, 3 bytes (2 read)
constexpr uint32_t kGenericBonusRoomTileset = 0x21EF86;        // per world
constexpr uint32_t kDATA_21EF8E = 0x21EF8E;  // the entrance's Y (hi nibble: Y, lo: Y page) by exit bits 4-6
constexpr uint32_t kDATA_21EF96 = 0x21EF96;  // and the camera's Y ($0216)
constexpr uint32_t kGenericEndLevelLevelDataPtrs = 0x21EF9E;   // per world, 3 bytes
constexpr uint32_t kGenericEndLevelSpriteDataPtrs = 0x21EFB6;  // per world, 3 bytes (2 read)
constexpr uint32_t kGenericEndLevelTileset = 0x21EFCE;         // per world

constexpr uint32_t kPlayerXPosHi = Ram::Level_Player_XPosHi;
constexpr uint32_t kPlayerXPosLo = Ram::Level_Player_XPosLo;
constexpr uint32_t kPlayerYPosHi = Ram::Level_Player_YPosHi;
constexpr uint32_t kPlayerYPosLo = Ram::Level_Player_YPosLo;

} // namespace

// CODE_2097BA ($2097F5; line 2888): the column the loaders start at, from
// A (the position's high byte) and $B7 -- $24/$23 hold it and the next.
void LevelEngine::CODE_2097BA() {
    Ldy(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) goto CODE_2097D1;
    LdxImm(0x03);
    do {  // CODE_2097C1
        Lsr();
        RorM(0xB7);
        Dex();
    } while (!N());
    Lda(0xB7);
    Sta(0x24);
    Clc();
    Adc(0x10);
    Sta(0x23);
    return;

CODE_2097D1:
    Lda(0xB7);
    if (Z()) goto CODE_2097E6;
    Sec();
    Sbc(0x10);
    Sta(0xB7);
    Cmp(0xF0);
    if (!C()) goto CODE_2097E6;
    Sec();
    Sbc(0x11);
    Sta(0xB7);
    Clc();
    Adc(0x10);
CODE_2097E6:
    Sta(0x23);
    Clc();
    Adc(0xE0);
    if (C()) Adc(0x00);  // BCC / ADC #$00: the carry adds one
    Sta(0x24);
}

// CODE_29E01B ($29E01B; line 87721): the swap $0414 names. Entry 0 is a
// $0000 pointer (the loop only comes here with $0414 set).
void LevelEngine::CODE_29E01B() {
    Lda(0x0414);
    switch (ExecutePtrAbsolute(kDATA_29DFAE)) {
        case 1: CODE_29E02E(); return;
        case 2: CODE_29E065(); return;
        case 3: CODE_29E117(); return;
        case 4: CODE_29E1D9(); return;
        case 5: CODE_29E228(); return;
        case 0: Untranslated("DATA_29DFAE entry 0 ($0000)");
        default: DispatchOverrun("DATA_29DFAE", a);
    }
}

// CODE_29E02E ($29E02E; line 87737): the level and sprite pointers to the
// sublevel's (and remembered as the previous level), and $0415 toggles.
void LevelEngine::CODE_29E02E() {
    Lda(Ram::Level_SublevelLevelDataLo);
    Sta(Ram::Level_LevelDataPtrLo);
    Sta(Ram::Level_PreviousLevelDataLo);
    Lda(Ram::Level_SublevelLevelDataHi);
    Sta(Ram::Level_LevelDataPtrHi);
    Sta(Ram::Level_PreviousLevelDataHi);
    Lda(Ram::Level_SublevelLevelDataBank);
    Sta(Ram::Level_LevelDataPtrBank);
    Sta(Ram::Level_PreviousLevelDataBank);
    Lda(Ram::Level_SublevelSpriteDataLo);
    Sta(Ram::Level_SpriteDataPtrLo);
    Sta(Ram::Level_PreviousSpriteDataLo);
    Lda(Ram::Level_SublevelSpriteDataHi);
    Sta(Ram::Level_SpriteDataPtrHi);
    Sta(Ram::Level_PreviousSpriteDataHi);
    Lda(Ram::Level_SublevelTilesetFromHeader);
    Sta(Ram::Global_TilesetFromHeader);
    Lda(0x0415);
    Eor(0x01);
    Sta(0x0415);
}

// CODE_29E065 ($29E065; line 87764): into the world's generic bonus room,
// or (the flag toggling back) out of it to the level it was entered from.
void LevelEngine::CODE_29E065() {
    Lda(Ram::Level_DisableScrollingFlag);
    Eor(0x01);
    Sta(Ram::Level_DisableScrollingFlag);
    if (Z()) {
        CODE_29E0F5();  // BRL
        return;
    }
    // CODE_29E072.
    Lda(Ram::Global_TilesetFromHeader);
    Sta(Ram::Level_PreviousTilesetFromHeader);
    Ldy(Ram::Global_CurrentWorld);
    Lda(kGenericBonusRoomTileset + y);
    Sta(Ram::Global_TilesetFromHeader);
    Tya();
    Sta(0x00);
    Asl();
    Clc();
    AdcM(0x00);
    Tay();
    Lda(kGenericBonusRoomLevelDataPtrs + y);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(kGenericBonusRoomLevelDataPtrs + 1 + y);
    Sta(Ram::Level_LevelDataPtrHi);
    Lda(kGenericBonusRoomLevelDataPtrs + 2 + y);
    Sta(Ram::Level_LevelDataPtrBank);
    Lda(kGenericBonusRoomSpriteDataPtrs + y);
    Sta(Ram::Level_SpriteDataPtrLo);
    Lda(kGenericBonusRoomSpriteDataPtrs + 1 + y);
    Sta(Ram::Level_SpriteDataPtrHi);
    Ldx(kPlayerXPosHi);
    Lda(Ram::Level_SubscreenExitEntranceXPosition + x);
    Pha();
    And(0x0F);
    Sta(kPlayerXPosHi);
    Sta(0x12);
    Pla();
    And(0xF0);
    Ora(0x08);
    Sta(kPlayerXPosLo);
    Lda(Ram::Level_SubscreenExitProperties + x);
    Pha();
    Pha();
    And(0x0F);
    Sta(0x0377);
    Cmp(0x03);
    if (C()) {
        Lda(kPlayerXPosLo);
        And(0xF0);
        Sta(kPlayerXPosLo);
    }
    // CODE_29E0C9.
    Pla();
    And(0x80);
    Sta(0x0378);
    Sta(Ram::Level_IsVerticalLevelFlag);
    Pla();
    And(0x70);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21EF8E + y);
    Pha();
    And(0x0F);
    Sta(kPlayerYPosHi);
    Pla();
    And(0xF0);
    Sta(kPlayerYPosLo);
    Lda(kDATA_21EF96 + y);
    Sta(0x0216);
    LdaImm(0x00);
    Sta(0x0210);
    CODE_29E1CD();  // JMP
}

// CODE_29E0F5 ($29E0F5; line 87838): back out of the bonus room to the
// level (and tileset) remembered on the way in, at its entrance.
void LevelEngine::CODE_29E0F5() {
    Lda(Ram::Level_PreviousTilesetFromHeader);
    Sta(Ram::Global_TilesetFromHeader);
    Lda(Ram::Level_PreviousLevelDataLo);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(Ram::Level_PreviousLevelDataHi);
    Sta(Ram::Level_LevelDataPtrHi);
    Lda(Ram::Level_PreviousLevelDataBank);
    Sta(Ram::Level_LevelDataPtrBank);
    Lda(Ram::Level_PreviousSpriteDataLo);
    Sta(Ram::Level_SpriteDataPtrLo);
    Lda(Ram::Level_PreviousSpriteDataHi);
    Sta(Ram::Level_SpriteDataPtrHi);
    CODE_29E11A();  // JMP
}

// CODE_29E117 ($29E117; line 87857): the sublevel swap, then the entrance.
void LevelEngine::CODE_29E117() {
    CODE_29E02E();
    CODE_29E11A();  // falls through
}

// CODE_29E11A ($29E11A; line 87859): the player at the exit's entrance --
// X from the entrance table by the screen he left from (in a vertical
// level, the screen CODE_209F86 makes of his Y), Y and the camera's Y by
// the exit's bits 4-6 -- and the camera centred on him.
void LevelEngine::CODE_29E11A() {
    Ldx(kPlayerXPosHi);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) {
        Ldy(kPlayerYPosHi);
        Lda(kPlayerYPosLo);
        CODE_209F86();
        Tya();
        Tax();
    }
    // CODE_29E12B.
    Lda(Ram::Level_SubscreenExitEntranceXPosition + x);
    Pha();
    And(0x0F);
    Sta(kPlayerXPosHi);
    Pla();
    And(0xF0);
    Ora(0x08);
    Sta(kPlayerXPosLo);
    Lda(Ram::Level_SubscreenExitProperties + x);
    Pha();
    Pha();
    And(0x0F);
    Sta(0x0377);
    Cmp(0x03);
    if (C()) {
        Lda(kPlayerXPosLo);
        And(0xF0);
        Sta(kPlayerXPosLo);
    }
    // CODE_29E14E.
    Pla();
    And(0x80);
    Sta(0x0378);
    Sta(Ram::Level_IsVerticalLevelFlag);
    Pla();
    And(0x70);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21EF8E + y);
    Pha();
    And(0x0F);
    Sta(kPlayerYPosHi);
    Pla();
    And(0xF0);
    Sta(kPlayerYPosLo);
    Lda(kDATA_21EF96 + y);
    Sta(0x0216);
    // Layer 2's Y: three quarters of Layer 1's.
    Rep(0x20);
    Lda(0x0216);
    Lsr();
    Lsr();
    Sta(0x0218);
    Lda(0x0216);
    Sec();
    SbcM(0x0218);
    Sta(0x0218);
    Sep(0x20);
    Stz(0x0210);
    Stz(0x0211);
    Stz(0x12);
    Stz(0x13);
    Stz(0x0212);
    Stz(0x0213);
    Lda(0x0378);
    if (!Z()) {
        CODE_29E1CD();
        return;
    }
    Lda(kPlayerXPosHi);
    Sta(0x12);
    if (Z()) {
        Lda(kPlayerXPosLo);
        Cmp(0x80);
        if (!C()) goto CODE_29E1C4;
    }
    // CODE_29E1A9: the camera $80 left of the player; Layer 2 at half.
    Lda(kPlayerXPosLo);
    Sec();
    Sbc(0x80);
    Sta(0x0210);
    Sta(0x0212);
    Lda(0x12);
    Sbc(0x00);
    Sta(0x12);
    Sta(0x0211);
    Lsr();
    Sta(0x0213);
    RorM(0x0212);
CODE_29E1C4:
    Lda(kPlayerYPosHi);
    if (!Z()) {
        LdaImm(0xEF);
        Sta(0x0216);
    }
    CODE_29E1CD();  // falls through
}

// CODE_29E1CD ($29E1CD; line 87950): the loaders' start column from the
// camera's X.
void LevelEngine::CODE_29E1CD() {
    Lda(0x0210);
    Sta(0xB7);
    Lda(0x12);
    CODE_2097BA();
}

// CODE_29E1D9 ($29E1D9; line 87961): the end-of-level pipe (1-5's): the
// world's generic room, the player at X $28 on the first screen.
void LevelEngine::CODE_29E1D9() {
    Ldy(Ram::Global_CurrentWorld);
    Lda(kGenericEndLevelTileset + y);
    Sta(Ram::Global_TilesetFromHeader);
    Tya();
    Sta(0x00);
    Asl();
    Clc();
    AdcM(0x00);
    Tay();
    Lda(kGenericEndLevelLevelDataPtrs + y);
    Sta(Ram::Level_LevelDataPtrLo);
    Lda(kGenericEndLevelLevelDataPtrs + 1 + y);
    Sta(Ram::Level_LevelDataPtrHi);
    Lda(kGenericEndLevelLevelDataPtrs + 2 + y);
    Sta(Ram::Level_LevelDataPtrBank);
    Lda(kGenericEndLevelSpriteDataPtrs + y);
    Sta(Ram::Level_SpriteDataPtrLo);
    Lda(kGenericEndLevelSpriteDataPtrs + 1 + y);
    Sta(Ram::Level_SpriteDataPtrHi);
    LdaImm(0x00);
    Sta(kPlayerXPosHi);
    Sta(0x0210);
    Sta(0x13);
    Sta(0x12);
    Sta(Ram::Level_IsVerticalLevelFlag);
    LdaImm(0xEF);
    Sta(0x0216);
    LdaImm(0x28);
    Sta(kPlayerXPosLo);
    LdaImm(0x01);
    Sta(kPlayerYPosHi);
    Sta(0x0377);
    LdaImm(0x80);
    Sta(kPlayerYPosLo);
    CODE_29E1CD();  // JMP
}

// CODE_29E228 ($29E228; line 88002): tileset 7's room (1-3's Toad house
// warp, per the listing's note), the player at ($20, $140).
void LevelEngine::CODE_29E228() {
    LdaImm(0x00);
    Sta(0x0210);
    Sta(0x12);
    Sta(0x13);
    Sta(kPlayerXPosHi);
    Sta(Ram::Level_IsVerticalLevelFlag);
    LdaImm(0x20);
    Sta(kPlayerXPosLo);
    LdaImm(0x01);
    Sta(kPlayerYPosHi);
    LdaImm(0x40);
    Sta(kPlayerYPosLo);
    LdaImm(0x07);
    Sta(Ram::Global_TilesetFromHeader);
    CODE_29E1CD();  // JMP
}

} // namespace Games::SMB3
