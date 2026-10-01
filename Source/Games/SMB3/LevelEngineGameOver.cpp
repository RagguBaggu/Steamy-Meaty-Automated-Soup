// The level engine's routines, $238000-$29AC61 (M6, the game over; see LevelEngine.h):
// CODE_23840D, the game-over box's per-frame routine ($0728 its state: the
// box sliding in, the CONTINUE/END (and SAVE) menu, the fade, Mario spinning
// back to the world's start), and CODE_238000, which is a bare RTL.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region sits at its labels' names.
//
// Two targets are Game routines in bank $00, reached through HostCall():
// CODE_238441's JSL SMB3_SaveGame_Main ($00922D) and, once a save-and-quit
// has run $02DD down, its JML SMAS_ResetToSMASTitleScreen_Main ($0080DE).

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_218B26 = 0x218B26;  // the game-over box's player head (one OAM entry)
constexpr uint32_t kStartingOverworldPlayerYPos = 0x21C96D;  // SMB3_StartingOverworldPlayerYPos, per world
// Bank $23.
constexpr uint32_t kDATA_238414 = 0x238414;  // CODE_23840D's states (dl)

} // namespace

// CODE_238000 ($238000; line 27466): a bare RTL.
void LevelEngine::CODE_238000() {}

// CODE_2382F3 ($2382F3; line 27830): starts the $0711 timer at $80 (the USA
// arm; PAL's is $68) and falls into CODE_2382FD.
void LevelEngine::CODE_2382F3() {
    Lda(0x0711);
    if (!Z()) { CODE_2382FD(); return; }
    LdaImm(0x80);
    Sta(0x0711);
    CODE_2382FD();
}

// CODE_2382FD ($2382FD; line 27839): counts $0711 down; at 0, the next
// $0728 state.
void LevelEngine::CODE_2382FD() {
    DecM(0x0711);
    if (!Z()) return;
    IncM(0x0728);
}

// CODE_2383F2 ($2383F2; line 27984): game-over state 8, a $10-frame wait
// ending in state 9, with $0500 cleared on its last frame.
void LevelEngine::CODE_2383F2() {
    Lda(0x0711);
    if (!Z()) goto CODE_2383FC;
    LdaImm(0x10);
    Sta(0x0711);
CODE_2383FC:
    CODE_2382FD();
    Lda(0x0711);
    if (!Z()) goto CODE_238408;
    Stz(0x0500);
CODE_238408:
    CODE_238C1B();
}

// CODE_23840D ($23840D; line 28002): the game over, per $0728 state.
void LevelEngine::CODE_23840D() {
    Lda(0x0728);
    switch (const uint8_t i = ExecutePtrLong(kDATA_238414); i) {
        case 0x00: CODE_23842F(); return;
        case 0x01: CODE_238441(); return;
        case 0x02: CODE_238606(); return;
        case 0x03: CODE_23860B(); return;
        case 0x04: CODE_29AAFE(); return;
        case 0x05: CODE_29ABE7(); return;
        case 0x06: CODE_29AC4C(); return;
        case 0x07: CODE_29AC61(); return;
        case 0x08: CODE_2383F2(); return;
        default: DispatchOverrun("DATA_238414", i);
    }
}

// CODE_23842F ($23842F; line 28019): state 0, the box opening ($02D8 frames).
void LevelEngine::CODE_23842F() {
    DecM(0x02D8);
    if (!Z()) goto CODE_23843A;
    IncM(0x0728);
    Stz(0x02DD);
CODE_23843A:
    CODE_2AF867();
    CODE_2385B0();
}

// CODE_238441 ($238441; line 28030): state 1, the menu. With $034D set
// (one player, or the other player out of lives) the cursor $1DCB walks
// $58 (continue) / $68 (save, continue) / $78 (save, quit: $02DD runs down
// $20 frames into the reset); else it toggles $60 (continue) / $70 (end:
// state 9). Continue is state 2.
void LevelEngine::CODE_238441() {
    Lda(0x02DD);
    if (Z()) goto CODE_238452;
    DecM(0x02DD);
    if (!Z()) { CODE_238577(); return; }
    HostCall(0x0080DE);  // JML SMAS_ResetToSMASTitleScreen_Main (the SMAS arm); never returns
    return;
CODE_238452:
    CODE_2AF867();
    Lda(0x034D);
    if (Z()) goto CODE_2384AD;
    Lda(Ram::Global_ControllerPress1);
    And(Joy::Select >> 8);
    if (Z()) goto CODE_238478;
    LdaImm(Def::Define_SMAS_Sound0063_StepOnLevelTile);
    Sta(Ram::Global_SoundCh3);
    Lda(0x1DCB);
    Clc();
    Adc(0x10);
    Cmp(0x88);
    if (!Z()) goto CODE_238472;
    LdaImm(0x58);
CODE_238472:
    Sta(0x1DCB);
    CODE_238577();
    return;
CODE_238478:
    Lda(Ram::Global_ControllerPress1);
    And((Joy::DPadU >> 8) | (Joy::DPadD >> 8));
    if (Z()) goto CODE_2384E5;
    LdxImm(Def::Define_SMAS_Sound0063_StepOnLevelTile);
    Stx(Ram::Global_SoundCh3);
    And(Joy::DPadU >> 8);
    if (Z()) goto CODE_238498;
    Lda(0x1DCB);
    Sec();
    Sbc(0x10);
    Cmp(0x48);
    if (!Z()) goto CODE_2384A7;
    Stz(Ram::Global_SoundCh3);
    LdaImm(0x58);
    goto CODE_2384A7;
CODE_238498:
    Lda(0x1DCB);
    Clc();
    Adc(0x10);
    Cmp(0x88);
    if (!Z()) goto CODE_2384A7;
    Stz(Ram::Global_SoundCh3);
    LdaImm(0x78);
CODE_2384A7:
    Sta(0x1DCB);
    CODE_238577();
    return;
CODE_2384AD:
    Lda(Ram::Global_ControllerPress1);
    And(Joy::Select >> 8);
    if (Z()) goto CODE_2384C3;
    LdaImm(Def::Define_SMAS_Sound0063_StepOnLevelTile);
    Sta(Ram::Global_SoundCh3);
    Lda(0x1DCB);
    Eor(0x10);
    Sta(0x1DCB);
    CODE_238577();
    return;
CODE_2384C3:
    Lda(Ram::Global_ControllerPress1);
    And((Joy::DPadU >> 8) | (Joy::DPadD >> 8));
    if (Z()) goto CODE_2384E5;
    LdxImm(Def::Define_SMAS_Sound0063_StepOnLevelTile);
    Stx(Ram::Global_SoundCh3);
    LdxImm(0x60);
    And(Joy::DPadU >> 8);
    if (!Z()) goto CODE_2384D6;
    LdxImm(0x70);
CODE_2384D6:
    Txa();
    EorM(0x1DCB);
    if (!Z()) goto CODE_2384DF;
    Stz(Ram::Global_SoundCh3);
CODE_2384DF:
    Stx(0x1DCB);
    CODE_238577();
    return;
CODE_2384E5:
    Lda(Ram::Global_ControllerPress1);
    And(Joy::Start >> 8);
    if (!Z()) goto CODE_2384EE;
    CODE_238577();
    return;
CODE_2384EE:
    LdaImm(Def::Define_SMAS_Sound0063_Coin);
    Sta(Ram::Global_SoundCh3);
    LdxImm(0x02);
    Lda(0x1DCB);
    Cmp(0x70);
    if (!C()) goto CODE_2384FE;
    LdxImm(0x09);
CODE_2384FE:
    Stx(0x0728);
    Stx(0x0285);
    Lda(0x1DCB);
    Cmp(0x68);
    if (!C()) goto CODE_23853E;
    CODE_238593();
    Lda(0x034D);
    if (Z()) goto CODE_23853E;
    LdaImm(Def::Define_SMAS_Sound0060_SaveGame);
    Sta(Ram::Global_SoundCh1);
    Lda(0x1DCB);
    Cmp(0x78);
    if (!Z()) goto CODE_238525;
    LdaImm(Def::LevelMusic_CopyOfMusicFade);
    Sta(Ram::Global_MusicCh1);
CODE_238525:
    HostCall(0x00922D);  // JSL SMB3_SaveGame_Main (Game's; it keeps X)
    Lda(0x1DCB);
    Cmp(0x78);
    if (!Z()) goto CODE_23853E;
    LdaImm(0x20);
    Sta(0x02DD);
    LdaImm(0x01);
    Sta(0x0728);
    Stz(0x0285);
    return;
CODE_23853E:
    Cpx(0x09);
    if (!Z()) { CODE_238573(); return; }
    Stz(0x0285);
    Stz(Ram::Global_ObjectAndColorWindowSettingsMirror);
    Stz(Ram::Global_BG3And4WindowMaskSettingsMirror);
    Stz(Ram::Global_BG1And2WindowMaskSettingsMirror);
    Stz(Ram::Global_HDMAEnableMirror);
    Stz(0x0291);
    Stz(Ram::Global_MainScreenWindowMaskMirror);
    LdaImm(0x03);
    Sta(Ram::Global_MainScreenLayersMirror);
    Lda(0x072B);
    Cmp(0x02);
    if (!Z()) goto CODE_238568;
    Lda(0x034D);
    if (Z()) { CODE_2385D8(); return; }
CODE_238568:
    Stz(0x0103);
    Ldy(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x00);
    Sta(0x073F + y);
    CODE_238573();
}

// CODE_238573 ($238573; line 28186): hides the status sprite ($95) and
// falls into CODE_238577.
void LevelEngine::CODE_238573() {
    LdaImm(0xF0);
    Sta(0x95);
    CODE_238577();
}

// CODE_238577 ($238577; line 28189): hides the 14 map sprites, then blinks
// the menu cursor ($028F bit 4; a d-pad or Select press restarts it on).
void LevelEngine::CODE_238577() {
    LdyImm(0x0D);
    LdaImm(0xF0);
CODE_23857B:
    Sta(Ram::Overworld_OWSpr_YPosLo + y);
    Dey();
    if (!N()) goto CODE_23857B;
    Lda(Ram::Global_ControllerPress1);
    And((Joy::DPadU >> 8) | (Joy::DPadD >> 8) | (Joy::Select >> 8));
    if (!Z()) goto CODE_238590;
    Lda(0x028F);
    And(0x10);
    if (Z()) { CODE_238593(); return; }
    CODE_2385AD();
    return;
CODE_238590:
    Stz(0x028F);
    CODE_238593();
}

// CODE_238593 ($238593; line 28206): the menu cursor (OAM entry $25) at
// Y = $1DCB, falling into the blink count and the player's head.
void LevelEngine::CODE_238593() {
    Lda(0x1DCB);
    Sta(OAMBuffer::YDisp(0x25));
    LdaImm(0x73);
    Sta(OAMBuffer::Tile(0x25));
    LdaImm(0x33);
    Sta(OAMBuffer::Prop(0x25));
    LdaImm(0x4F);
    Sta(OAMBuffer::XDisp(0x25));
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0x25));
    CODE_2385AD();
}

// CODE_2385AD ($2385AD; line 28217): the blink count, then CODE_2385B0.
void LevelEngine::CODE_2385AD() {
    IncM(0x028F);
    CODE_2385B0();
}

// CODE_2385B0 ($2385B0; line 28219): the player's head in the box (OAM
// entry $21, Luigi's tile and palette when $0726 is set).
void LevelEngine::CODE_2385B0() {
    LdyImm(0x03);
CODE_2385B2:
    Lda(kDATA_218B26 + y);
    Sta(OAMBuffer::XDisp(0x21) + y);
    Dey();
    if (!N()) goto CODE_2385B2;
    Lda(0x034D);
    if (!Z()) goto CODE_2385C5;
    LdaImm(0x42);
    Sta(OAMBuffer::YDisp(0x21));
CODE_2385C5:
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_2385D2;
    LdaImm(0x7E);
    Sta(OAMBuffer::Tile(0x21));
    IncM(OAMBuffer::Prop(0x21));
CODE_2385D2:
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x21));
}

// CODE_2385D8 ($2385D8; line 28241): END with two players and no save:
// the player's map position and $0722/$0724 back from the $7E397D copies.
void LevelEngine::CODE_2385D8() {
    Phx();
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x7E397D + x);
    Sta(0x7E3975 + x);
    Lda(0x7E397F + x);
    Sta(0x7E3977 + x);
    Lda(0x7E3981 + x);
    Sta(0x7E3979 + x);
    Lda(0x7E3985 + x);
    Sta(0x0722 + x);
    Lda(0x7E3987 + x);
    Sta(0x0724 + x);
    Plx();
    CODE_238573();
}

// CODE_238606 ($238606; line 28259): state 2.
void LevelEngine::CODE_238606() {
    CODE_2AF867();
}

// CODE_23860B ($23860B; line 28265): state 3, a timed wait; leaving it for
// state 4 needs $12 or $0210 set too.
void LevelEngine::CODE_23860B() {
    Lda(0x0711);
    if (!Z()) goto CODE_238615;
    LdaImm(0x10);
    Sta(0x0711);
CODE_238615:
    CODE_2382F3();
    Lda(0x0728);
    Cmp(0x04);
    if (!Z()) goto CODE_23862C;
    if (packMapStart) {
        // Not in the cartridge: a pack map's start -- the camera walks back
        // unless it already shows the start's screen.
        if (R8(0x12) != StartScreen() || R8(0x0210) != 0) goto CODE_238629;
        goto CODE_23862C;
    }
    Lda(0x12);
    if (!Z()) goto CODE_238629;
    Lda(0x0210);
    if (Z()) goto CODE_23862C;
CODE_238629:
    IncM(0x0728);
CODE_23862C:
    CODE_238C1B();
}

// CODE_29AAFE ($29AAFE; line 80968): state 4, the player spinning back to
// the world's start (X $20, Y SMB3_StartingOverworldPlayerYPos) in $20
// steps of 1/32 of the distance, 8.8 fixed point.
void LevelEngine::CODE_29AAFE() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x93);
    if (!Z()) goto CODE_29AB5E;
    Ldy(Ram::Global_CurrentWorld);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Sec();
    SbcM(kStartingOverworldPlayerYPos + y);
    Sta(0x5C);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Sec();
    Sbc(StartXLo()); // (a pack map's start, or $20)
    Sta(0x60);
    LdaImm(0x00);
    Sta(0x66);
    Sta(0x61);
    Sta(0x5D);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Cmp(StartXLo());
    if (C()) goto CODE_29AB31;
    LdaImm(0x01);
    Sta(0x66);
    LdaImm(0xFF);
    EorM(0x60);
    Tay();
    Iny();
    Sty(0x60);
CODE_29AB31:
    Ldy(Ram::Global_CurrentWorld);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    CmpM(kStartingOverworldPlayerYPos + y);
    if (C()) goto CODE_29AB49;
    LdaImm(0xFF);
    EorM(0x5C);
    Tay();
    Iny();
    Sty(0x5C);
    Lda(0x66);
    Ora(0x02);
    Sta(0x66);
CODE_29AB49:
    LdyImm(0x04);
CODE_29AB4B:
    Clc();
    LsrM(0x5C);
    RorM(0x5D);
    Clc();
    LsrM(0x60);
    RorM(0x61);
    Dey();
    if (!N()) goto CODE_29AB4B;
    LdaImm(0x20);
    Sta(0x65);
    IncM(0x93);
CODE_29AB5E:
    LdaImm(Def::Define_SMAS_Sound0063_SpinJump);
    Sta(Ram::Global_SoundCh3);
    Lda(0x66);
    And(0x01);
    if (Z()) goto CODE_29AB7F;
    Lda(0x62);
    Clc();
    AdcM(0x61);
    Sta(0x62);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    AdcM(0x60);
    Sta(Ram::Overworld_Mario_XPosLo + x);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Overworld_Mario_XPosHi + x);
    CODE_29AB92();
    return;
CODE_29AB7F:
    Lda(0x62);
    Sec();
    SbcM(0x61);
    Sta(0x62);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    SbcM(0x60);
    Sta(Ram::Overworld_Mario_XPosLo + x);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    Sbc(0x00);
    Sta(Ram::Overworld_Mario_XPosHi + x);
    CODE_29AB92();
}

// CODE_29AB92 ($29AB92; line 81051): the Y half of the step.
void LevelEngine::CODE_29AB92() {
    Lda(0x66);
    And(0x02);
    if (Z()) goto CODE_29ABA8;
    Lda(0x5E);
    Clc();
    AdcM(0x5D);
    Sta(0x5E);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    AdcM(0x5C);
    Sta(Ram::Overworld_Mario_YPosLo + x);
    CODE_29ABB5();
    return;
CODE_29ABA8:
    Lda(0x5E);
    Sec();
    SbcM(0x5D);
    Sta(0x5E);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    SbcM(0x5C);
    Sta(Ram::Overworld_Mario_YPosLo + x);
    CODE_29ABB5();
}

// CODE_29ABB5 ($29ABB5; line 81072): counts the $20 steps down.
void LevelEngine::CODE_29ABB5() {
    DecM(0x65);
    if (!Z()) { CODE_29ABE2(); return; }
    CODE_29ABB9();
}

// CODE_29ABB9 ($29ABB9; line 81075): there: state 8, and the player's map
// position saved to the $7E397D copies ($7E3985/$7E3987 cleared).
void LevelEngine::CODE_29ABB9() {
    LdaImm(0x08);
    Sta(0x0728);
    Ldx(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x00);
    Sta(0x93);
    Sta(0x005A + x);
    Sta(0x7E3985 + x);
    Sta(0x7E3987 + x);
    Lda(0x43 + x);
    Sta(0x7E397D + x);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    Sta(0x7E397F + x);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Sta(0x7E3981 + x);
    CODE_29ABE2();
}

// CODE_29ABE2 ($29ABE2; line 81090): the inventory's tail.
void LevelEngine::CODE_29ABE2() {
    CODE_238C1B();
}

// CODE_29ABE7 ($29ABE7; line 81096): state 5, the player's X walking back
// two pixels a frame to $0210 (the camera), then state 6.
void LevelEngine::CODE_29ABE7() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x47 + x);
    Sec();
    Sbc(0x02);
    Sta(0x47 + x);
    Lda(0x45 + x);
    Sbc(0x00);
    Sta(0x45 + x);
    Lda(0x47 + x);
    Sec();
    SbcM(0x0210);
    if (!Z()) { CODE_29AC0E(); return; }
    LdaImm(0x00);
    Sta(0x0722 + x);
    Sta(0x0724 + x);
    Sta(0x7E3977 + x);
    if (packMapStart) {
        // Not in the cartridge: the camera and the player's screen are the
        // pack map's start's.
        LdaImm(StartScreen());
        Sta(0x0724 + x);
        Sta(0x7E3977 + x);
    }
    IncM(0x0728);
    CODE_29AC0E();
}

// CODE_29AC0E ($29AC0E; line 81114): the spin sound, the player's OAM and
// the inventory.
void LevelEngine::CODE_29AC0E() {
    LdaImm(Def::Define_SMAS_Sound0063_SpinJump);
    Sta(Ram::Global_SoundCh3);
    CODE_29AC1B();
    CODE_238C1B();
}

// CODE_29AC4C ($29AC4C; line 81149): state 6, the player put at X $F0 on
// the world's starting row.
void LevelEngine::CODE_29AC4C() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    LdaImm(0xF0);
    Sta(Ram::Overworld_Mario_XPosLo + x);
    if (packMapStart) {
        LdaImm(StartScreen()); // not in the cartridge: on the pack map's start's screen
        Sta(Ram::Overworld_Mario_XPosHi + x);
    }
    Ldy(Ram::Global_CurrentWorld);
    Lda(kStartingOverworldPlayerYPos + y);
    Sta(Ram::Overworld_Mario_YPosLo + x);
    IncM(0x0728);
    CODE_29AC0E();
}

// CODE_29AC61 ($29AC61; line 81161): state 7, the player walking left two
// pixels a frame to X $20, then CODE_29ABB9.
void LevelEngine::CODE_29AC61() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Sec();
    Sbc(0x02);
    Sta(Ram::Overworld_Mario_XPosLo + x);
    Cmp(StartXLo());
    if (!Z()) goto CODE_29AC72;
    CODE_29ABB9();
    return;
CODE_29AC72:
    LdaImm(Def::Define_SMAS_Sound0063_SpinJump);
    Sta(Ram::Global_SoundCh3);
    CODE_29AC0E();
}

} // namespace Games::SMB3
