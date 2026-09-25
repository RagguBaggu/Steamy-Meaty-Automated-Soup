// The level engine's routines, $22E0A9 and $29C280-$29D2CE (M6; see
// LevelEngine.h): the throne room after a world's boss. CODE_208FC2 JSLs
// CODE_29C6FA once (Peach's letter -- or Bowser's, in world 7 -- written
// straight to VRAM through $2115-$2119), then CODE_29C280 every frame until
// $14 is set. That frame routine dispatches on $0728 through DATA_29C2B3:
// set up the scene (0), open the king's text box row by row (1), type his
// text a letter at a time (2), fade out to the letter (3), and show the
// letter until A or B (4) -- and around the dispatch, the room's sprites
// with the wand's drop and bounce (CODE_29C53C), and the player dropping
// in (CODE_29C6D3).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region sits at its labels' names.
// USA takes the else arm of every `(!ROM_SMAS_J1|!ROM_SMAS_J2|!ROM_SMB3_J)`
// block and of every `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB3_E)` block (the if
// arm is PAL's).
//
// SMB3_ResetSpriteOAMRt_Main ($22E0A9) is the shared OAM reset; LevelSetup
// has its own register-level copy (LevelSetup.cpp), and Game a member one.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21F0A9 = 0x21F0A9;  // the reserve item the king gives, per world (0: none)
constexpr uint32_t kDATA_21F0AF = 0x21F0AF;  // the item's sprite tile, per item
constexpr uint32_t kDATA_21F0BC = 0x21F0BC;  // and its OAM properties
constexpr uint32_t kDATA_21F0CA = 0x21F0CA;  // OAM $2C's tile in the letter, per phase
constexpr uint32_t kDATA_21F0CC = 0x21F0CC;  // the letter's six OAM entries ($2C-$31), read from +1
constexpr uint32_t kDATA_21F0E5 = 0x21F0E5;  // the letter's backdrop colour, blinking (dw)
constexpr uint32_t kKingTextBoxStripeImage = 0x21F0ED;           // SMB3_KingTextBoxStripeImage (dw rows)
constexpr uint32_t kKingTextBoxWindowRowIndex = 0x21F17D;        // SMB3_KingTextBoxWindowRowIndex
constexpr uint32_t kKingTextBoxWindowRowIndexEnd = 0x21F185;     // ..._End
constexpr uint32_t kKingSavedTextTopHalf = 0x21F185;             // SMB3_KingSavedText_TopHalf
constexpr uint32_t kKingsTextPerPowerupIndexes = 0x21F395;       // SMB3_KingsTextPerPowerupIndexes (dw)
constexpr uint32_t kDATA_21F3B8 = 0x21F3B8;  // the king's first tile index, per world
constexpr uint32_t kDATA_21F3BF = 0x21F3BF;  // the king's four tiles (two frames, interleaved)
constexpr uint32_t kDATA_21F3F7 = 0x21F3F7;  // and their OAM properties
constexpr uint32_t kDATA_21F42F = 0x21F42F;  // the falling wand's tile per spin step
constexpr uint32_t kDATA_21F437 = 0x21F437;  // and its OAM properties
constexpr uint32_t kDATA_21F43F = 0x21F43F;  // the spin's frame mask, falling / flying up
constexpr uint32_t kDATA_21F441 = 0x21F441;  // the spin step: $FF, and DATA_21F442's first byte ($01) for Y = 1
constexpr uint32_t kDATA_21F442 = 0x21F442;  // the throne room's seven OAM entries ($20-$26), read from +1
constexpr uint32_t kDATA_21F45F = 0x21F45F;  // the OAM $25/$26 pair's tiles, per frame
constexpr uint32_t kDATA_21F467 = 0x21F467;  // the pair's frame, per step
constexpr uint32_t kDATA_21F46F = 0x21F46F;  // and the step's length
constexpr uint32_t kDATA_21F477 = 0x21F477;  // the player's pose while dropping in, per power-up
constexpr uint32_t kDATA_21F47E = 0x21F47E;  // and once standing
constexpr uint32_t kBodyOfLetterPtrs = 0x21F485;                 // SMB3_BodyOfLetterPtrs (dw, bank $21)
constexpr uint32_t kDATA_21F6DB = 0x21F6DB;  // the letter body's rows, VRAM address low
constexpr uint32_t kDATA_21F6E1 = 0x21F6E1;  // and high
constexpr uint32_t kBowserInLetterTilemap = 0x21F6E7;            // SMB3_BowserInLetterTilemap (dw)
constexpr uint32_t kLetterHeaderAndFooterText = 0x21F785;        // SMB3_LetterHeaderAndFooterText
constexpr uint32_t kLetterHeaderAndFooterStartingIndex = 0x21F835;
constexpr uint32_t kDATA_21F83C = 0x21F83C;  // the header/footer rows, VRAM address high
constexpr uint32_t kDATA_21F843 = 0x21F843;  // and low
// Bank $29.
constexpr uint32_t kDATA_29C2B3 = 0x29C2B3;  // CODE_29C2AC's throne-room states (dw)
// Bank $3C.
constexpr uint16_t kGlobalSpritePaletteRow08To0C = 0x8800;  // SMB3_GlobalSpritePalette_Row08To0C ($3C8800)
constexpr uint16_t kDATA_3C8BE0 = 0x8BE0;

// Tile and palette literals.
constexpr uint8_t kLetterTileAttributes = 0x14;     // the letter font's tilemap high byte
constexpr uint8_t kKingTextTileAttributes = 0x21;   // the king's text's tilemap high byte
constexpr uint8_t kKingTextBlankTile = 0xFE;        // the blank in SMB3_KingSavedText
constexpr uint8_t kThroneOAM20TileAfterWand = 0xE0; // OAM $20's tile once the wand has landed

constexpr uint32_t kReserveSlots = IndividualPlayerData::ReserveSlots(0);
constexpr uint8_t kPlayer2 = 0x23;  // IndividualPlayerData[$01] - [$00]
// CardSlots - ReserveSlots - 1: the last reserve slot CODE_29C418 will fill.
constexpr uint8_t kReserveSlotCount = IndividualPlayerData::CardSlots(0) - IndividualPlayerData::ReserveSlots(0) - 1;

} // namespace

// SMB3_ResetSpriteOAMRt_Main ($22E0A9; line 102696): every OAM entry's X/Y
// to $00/$F0 (JSL'd). D = $0800 (SMB3_OAMBuffer) between the TCD and the
// PLD, so `STA.b SMB3_OAMBuffer[n].XDisp,x` is $0800 + 4n + X.
void LevelEngine::SMB3_ResetSpriteOAMRt_Main() {
    Push16(0x0000);  // PHD (D = 0)
    Rep(0x30);
    LdaImm(static_cast<uint16_t>(OAMBuffer::XDisp(0)));
    SetNZ16(A16());  // TCD: D = $0800
    LdyImm(0xF000);
    LdxImm(0x0180);
loop:
    Tya();
    for (uint32_t n = 0; n < 0x20; ++n) {
        Sta(OAMBuffer::XDisp(n) + x);  // STA.b SMB3_OAMBuffer[n].XDisp,x
    }
    Txa();
    Sec();
    Sbc(0x0080);
    Tax();
    if (!N()) goto loop;
    Sep(0x30);
    SetNZ16(Pull16());  // PLD: D = 0
}

// CODE_29C280 ($29C280; line 84187): the throne room's frame (JSL'd from
// CODE_208FC2's loop): the three timers, then the state, the king and wand,
// and the player.
void LevelEngine::CODE_29C280() {
    Lda(0x0711);
    if (Z()) goto CODE_29C288;
    DecM(0x0711);
CODE_29C288:
    Lda(0x1A08);
    if (Z()) goto CODE_29C290;
    DecM(0x1A08);
CODE_29C290:
    Lda(0x1A09);
    if (Z()) goto CODE_29C29E;
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_29C29E;
    DecM(0x1A09);
CODE_29C29E:
    SMB3_ResetSpriteOAMRt_Main();
    CODE_29C2AC();
    CODE_29C53C();
    CODE_29C6D3();
}

// CODE_29C2AC ($29C2AC; line 84209): dispatch on the throne room's state.
void LevelEngine::CODE_29C2AC() {
    Lda(0x0728);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_29C2B3); i) {
        case 0: CODE_29C2BD(); return;
        case 1: CODE_29C43A(); return;
        case 2: CODE_29C4BA(); return;
        case 3: CODE_29C312(); return;
        case 4: CODE_29C350(); return;
        default: DispatchOverrun("DATA_29C2B3", i);
    }
}

// CODE_29C2BD ($29C2BD; line 84222): state 0, set the scene up -- the text
// box's first stripe address, the player above the screen with his saved
// power-up, the wand's start, the OAM $25/$26 pair's first hop.
void LevelEngine::CODE_29C2BD() {
    LdaImm(0x50);
    Sta(0x070B);
    LdaImm(0x64);  // USA arm (J: $43)
    Sta(0x070C);
    LdaImm(0x80);
    Sta(0x0711);
    LdaImm(0x00);
    Sta(0x02D4);
    Sta(Ram::Level_Player_YPosLo);
    LdyImm(0x14);
CODE_29C2D5:
    Sta(0x1A00 - 0x01 + y);
    Dey();
    if (!Z()) goto CODE_29C2D5;
    LdaImm(0xFF);
    Sta(Ram::Level_Player_YPosHi);
    LdaImm(0x70);
    Sta(Ram::Level_Player_XPosLo);
    LdaImm(0x40);
    Sta(0xBD);
    Sta(Ram::Level_AutoscrollLayerYSpeed);
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(0x0747 + y);
    Sta(Ram::Level_Player_CurrentPowerUp);
    LdaImm(0x72);
    Sta(Ram::Level_AutoscrollLayerXPosLo);
    LdaImm(0x1E);
    Sta(0x0711);
    LdxImm(0x00);
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Stz(0x4F + x);
    Stz(Ram::Level_NorSpr_XPosLo + x);
    Stz(0x0669);
    LdaImm(0x17);
    Sta(0x0518 + x);
    IncM(0x0728);  // the USA arm's INC is here, at the end
}

// CODE_29C312 ($29C312; line 84273): state 3, fade out to the letter: the
// sprite palettes, the colour math, the item into the reserve box.
void LevelEngine::CODE_29C312() {
    Lda(0x0711);
    if (Z()) goto CODE_29C31D;
    Lsr();
    if (!Z()) return;
    CODE_29D2CE();
    return;
CODE_29C31D:
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) return;
    DecM(Ram::Global_ScreenDisplayRegisterMirror);
    if (!Z()) return;
    CODE_29CCF8();
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
    LdaImm(0x18);
    Sta(0x0216);
    Stz(0x0218);
    Lda(Ram::Global_MainScreenLayersMirror);
    And(0xFB);
    Sta(Ram::Global_MainScreenLayersMirror);
    LdaImm(0x61);
    Sta(Ram::Global_ColorMathSelectAndEnableMirror);
    LdaImm(0x01);
    Sta(0x0542);
    CODE_29C418();
    IncM(0x0728);
}

// CODE_29C350 ($29C350; line 84306): state 4, the letter: its sprites
// (not in world 7's), the fade in and its music, the blinking backdrop,
// A or B to leave, OAM $2C's phase and the enclosed item's blink.
void LevelEngine::CODE_29C350() {
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x06);
    if (Z()) goto CODE_29C36B;
    LdyImm(0x18);
CODE_29C359:
    Lda(kDATA_21F0CC + y);
    Sta(OAMBuffer::XDisp(0x2C) - 0x01 + y);
    Tya();
    Lsr();
    Lsr();
    Tax();
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x2C) + x);
    Dey();
    if (!Z()) goto CODE_29C359;
CODE_29C36B:
    Lda(Ram::Global_ScreenDisplayRegisterMirror);
    Cmp(0x0F);
    if (Z()) goto CODE_29C395;
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (Z()) goto CODE_29C37A;  // USA arm: BEQ (J: BNE)
    CODE_29C3FA();
    return;
CODE_29C37A:
    IncM(Ram::Global_ScreenDisplayRegisterMirror);
    Lda(Ram::Global_ScreenDisplayRegisterMirror);
    Cmp(0x0F);
    if (!Z()) {
        CODE_29C3FA();
        return;
    }
    LdyImm(static_cast<uint16_t>(Def::LevelMusic_PeachLetter));
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x06);
    if (!Z()) goto CODE_29C392;
    LdaImm(0x78);
    Sta(0x0711);
    LdyImm(static_cast<uint16_t>(Def::LevelMusic_BowserLetter));
CODE_29C392:
    Sty(Ram::Global_MusicCh1);
CODE_29C395:
    Lda(0x0711);
    if (Z()) goto CODE_29C3A5;
    Lsr();
    if (!Z()) goto CODE_29C3A2;
    LdaImm(static_cast<uint16_t>(Def::LevelMusic_MusicFade));
    Sta(Ram::Global_MusicCh1);
CODE_29C3A2:
    CODE_29C400();
CODE_29C3A5:
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerPress2P1 + y);
    OraM(Ram::Global_ControllerPress1);
    And(static_cast<uint16_t>(Joy::A | (Joy::B >> 8)));
    if (Z()) goto CODE_29C3BA;
    IncM(0x14);
    LdaImm(0x00);
    Sta(0x0728);
    Sta(0xA2);
CODE_29C3BA:
    LdyImm(0x02);
    Lda(Ram::Global_ScreenDisplayRegisterMirror);
    Cmp(0x0F);
    if (!Z()) goto CODE_29C3DE;
    Lda(0xA2);
    if (N()) goto CODE_29C3DE;
    Dey();
    Lda(Ram::Global_FrameCounter);
    And(0x38);
    if (!Z()) goto CODE_29C3D1;
    Sty(0xA2);
    goto CODE_29C3DE;
CODE_29C3D1:
    Lsr();
    Lsr();
    And(0x02);
    Tay();
    Lda(0xA2);
    if (Z()) goto CODE_29C3DE;
    DecM(0xA2);
    DecM(0xA2);
CODE_29C3DE:
    Lda(kDATA_21F0CA + y);
    Sta(OAMBuffer::Tile(0x2C));
    Lda(Ram::Global_FrameCounter);
    And(0x18);
    if (Z()) {
        CODE_29C3FA();
        return;
    }
    Ldy(0x68);
    Lda(kDATA_21F0AF + y);
    Sta(OAMBuffer::Tile(0x31));
    Lda(kDATA_21F0BC + y);
    Sta(OAMBuffer::Prop(0x31));
    CODE_29C3FF();
}

// CODE_29C3FA ($29C3FA; line 84404): hide the enclosed item (OAM $31).
void LevelEngine::CODE_29C3FA() {
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(0x31));
    CODE_29C3FF();
}

// CODE_29C3FF ($29C3FF; line 84407): CODE_29C350's shared RTS.
void LevelEngine::CODE_29C3FF() {}

// CODE_29C400 ($29C400; line 84410): the backdrop colour, blinking on
// $0711's bit 1.
void LevelEngine::CODE_29C400() {
    Lda(0x0711);
    And(0x02);
    Tay();
    Lda(kDATA_21F0E5 + y);
    Sta(PaletteMirror::LowByte(0x00));
    Lda(kDATA_21F0E5 + 0x01 + y);
    Sta(PaletteMirror::HighByte(0x00));
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
}

// CODE_29C418 ($29C418; line 84424): the world's enclosed item into the
// first empty reserve slot (the last slot if all are full).
void LevelEngine::CODE_29C418() {
    Ldy(Ram::Global_CurrentWorld);
    Lda(kDATA_21F0A9 + y);
    Sta(0x68);
    if (Z()) return;
    Ldy(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_29C429;
    LdyImm(kPlayer2);
CODE_29C429:
    LdxImm(kReserveSlotCount);
CODE_29C42B:
    Lda(kReserveSlots + y);
    if (Z()) goto CODE_29C434;
    Iny();
    Dex();
    if (!Z()) goto CODE_29C42B;
CODE_29C434:
    Lda(0x68);
    Sta(kReserveSlots + y);
}

// CODE_29C43A ($29C43A; line 84450): state 1, the king's text box, one
// stripe row each time $0711 runs out; then the text's start per power-up.
void LevelEngine::CODE_29C43A() {
    Lda(0x0711);
    if (!Z()) return;
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x070B);
    Sta(StripeImageUploadTable::LowByte(0x00) + x);
    Lda(0x070C);
    Sta(StripeImageUploadTable::HighByte(0x00) + x);
    Clc();
    Adc(0x20);
    Sta(0x070C);
    if (!C()) goto CODE_29C459;
    IncM(0x070B);
CODE_29C459:
    LdaImm(0x00);
    Sta(StripeImageUploadTable::LowByte(0x01) + x);
    LdaImm(0x2F);  // USA arm (J: $31)
    Sta(StripeImageUploadTable::HighByte(0x01) + x);
    Ina();
    Lsr();
    Sta(0x00);
    Ldy(0x02D4);
    Lda(kKingTextBoxWindowRowIndex + y);
    Tay();
CODE_29C46E:
    Rep(0x20);
    Lda(kKingTextBoxStripeImage + y);
    Sta(StripeImageUploadTable::LowByte(0x02) + x);
    Sep(0x20);
    Iny();
    Iny();
    Inx();
    Inx();
    DecM(0x00);
    if (!Z()) goto CODE_29C46E;
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(0x02) + x);
    Inx();
    Inx();
    Inx();
    Inx();
    Stx(Ram::Global_StripeImageUploadIndexLo);
    IncM(0x02D4);
    Lda(0x02D4);
    Cmp(static_cast<uint16_t>(kKingTextBoxWindowRowIndexEnd - kKingTextBoxWindowRowIndex));
    if (!C()) return;
    Rep(0x20);
    Lda(Ram::Level_Player_CurrentPowerUp);
    And(0x00FF);
    Asl();
    Tay();
    Lda(kKingsTextPerPowerupIndexes + y);
    Sta(0x02D4);
    Sep(0x20);
    LdaImm(0x50);
    Sta(0x070B);
    LdaImm(0x85);  // USA arm (J: $65)
    Sta(0x070C);
    LdaImm(0x10);
    Sta(0x0711);
    IncM(0x0728);
}

// CODE_29C4BA ($29C4BA; line 84524): state 2, the king's text, one letter
// per stripe each time $0711 runs out (a blank sooner), wrapping at the
// row's end; after the last row, on to the fade.
void LevelEngine::CODE_29C4BA() {
    Lda(0x0711);
    if (Z()) goto CODE_29C4C0;
    return;
CODE_29C4C0:
    Rep(0x10);
    Ldx(0x02D4);
    Lda(kKingSavedTextTopHalf + x);
    Sta(0x00);
    Sep(0x10);
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    Sta(StripeImageUploadTable::LowByte(0x02) + y);  // USA arm: one letter, no lower half
    LdaImm(kKingTextTileAttributes);
    Sta(StripeImageUploadTable::HighByte(0x02) + y);
    Lda(0x070B);
    Sta(StripeImageUploadTable::LowByte(0x00) + y);
    LdaImm(0x01);  // USA arm (J: $03)
    Sta(StripeImageUploadTable::HighByte(0x01) + y);
    LdaImm(0x00);  // USA arm (J: $80)
    Sta(StripeImageUploadTable::LowByte(0x01) + y);
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(0x03) + y);
    Tya();
    Clc();
    Adc(0x06);  // USA arm (J: $08)
    Sta(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x070C);
    Sta(StripeImageUploadTable::HighByte(0x00) + y);
    Rep(0x20);
    IncM(0x02D4);
    Sep(0x20);
    IncM(0x070C);
    Lda(0x070C);
    And(0x1F);
    Cmp(0x1B);
    if (!Z()) goto CODE_29C52E;
    Lda(0x070C);
    // No CLC: the CMP's equal leaves the carry set, so this adds $0A --
    // the next row's first column (retail's own arithmetic; kept).
    Adc(0x09);  // USA arm (J: $29)
    Sta(0x070C);
    if (!C()) goto CODE_29C519;
    IncM(0x070B);
CODE_29C519:
    Cmp(0x45);  // USA arm (J: $65)
    if (!Z()) goto CODE_29C52E;
    Stz(0x02D4);
    Stz(0x02D5);
    Sta(0x68);
    LdaImm(0xFF);
    Sta(0x0711);
    IncM(0x0728);
    return;
CODE_29C52E:
    LdyImm(0x04);  // USA arm (PAL: $03)
    Lda(0x00);
    Cmp(kKingTextBlankTile);
    if (!Z()) goto CODE_29C538;
    LdyImm(0x01);
CODE_29C538:
    Sty(0x0711);
}

// CODE_29C53C ($29C53C; line 84636): the throne room's sprites while $0216
// is negative: the seven fixed entries, the king per world (his second
// frame alternating in state 2), the wand spinning down, bouncing and
// landing, and the OAM $25/$26 pair's hops.
void LevelEngine::CODE_29C53C() {
    Lda(0x0216);
    if (N()) goto CODE_29C542;
    return;
CODE_29C542:
    LdxImm(0x1C);
CODE_29C544:
    Lda(kDATA_21F442 + x);
    Sta(OAMBuffer::XDisp(0x20) - 0x01 + x);
    Txa();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x20) + y);
    Dex();
    if (!Z()) goto CODE_29C544;
    Ldx(Ram::Global_CurrentWorld);
    Ldy(kDATA_21F3B8 + x);
    Lda(0x0728);
    Cmp(0x02);
    if (!Z()) goto CODE_29C56A;
    Lda(Ram::Global_FrameCounter);
    And(0x10);
    if (Z()) goto CODE_29C56A;
    Iny();
CODE_29C56A:
    LdxImm(0x0C);
CODE_29C56C:
    Lda(kDATA_21F3BF + y);
    Sta(OAMBuffer::Tile(0x21) + x);
    Lda(kDATA_21F3F7 + y);
    Sta(OAMBuffer::Prop(0x21) + x);
    Iny();
    Iny();
    Dex();
    Dex();
    Dex();
    Dex();
    if (!N()) goto CODE_29C56C;
    Ldy(Ram::Level_ScrollSpr_SpriteID);
    Cpy(0x02);
    if (!C()) goto CODE_29C58E;
    LdaImm(kThroneOAM20TileAfterWand);
    Sta(OAMBuffer::Tile(0x20));
    goto CODE_29C5F2;
CODE_29C58E:
    Lda(Ram::Global_FrameCounter);
    AndM(kDATA_21F43F + y);
    if (!Z()) goto CODE_29C5A1;
    Lda(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Clc();
    // Y = 1 (flying up) reads DATA_21F442's first byte, $01: the spin
    // turns the other way.
    AdcM(kDATA_21F441 + y);
    And(0x07);
    Sta(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
CODE_29C5A1:
    CODE_29C69A();
    Lda(Ram::Level_AutoscrollLayerYPosLo);
    Ldy(Ram::Level_ScrollSpr_SpriteID);
    if (!Z()) goto CODE_29C5C1;
    Cmp(0x90);
    if (!C()) goto CODE_29C5D2;
    LdaImm(static_cast<uint16_t>(Def::Define_SMAS_Sound0060_WandDrop));
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x10);
    Sta(Ram::Level_AutoscrollLayerXSpeed);
    LdaImm(0xB0);
    Sta(Ram::Level_AutoscrollLayerYSpeed);
    goto CODE_29C5CF;
CODE_29C5C1:
    Cmp(0x68);
    if (!C()) goto CODE_29C5D2;
    Lda(Ram::Level_AutoscrollLayerYSpeed);
    if (N()) goto CODE_29C5D2;
    LdaImm(static_cast<uint16_t>(Def::LevelMusic_WorldClear));
    Sta(Ram::Global_MusicCh1);
CODE_29C5CF:
    IncM(Ram::Level_ScrollSpr_SpriteID);
CODE_29C5D2:
    Lda(Ram::Level_AutoscrollLayerYPosLo);
    Sta(OAMBuffer::YDisp(0x10));
    Ldy(Ram::Level_ScrollSpr_HorizontalAutoScrollType);
    Lda(kDATA_21F42F + y);
    Sta(OAMBuffer::Tile(0x10));
    Lda(kDATA_21F437 + y);
    Sta(OAMBuffer::Prop(0x10));
    Lda(Ram::Level_AutoscrollLayerXPosLo);
    Sta(OAMBuffer::XDisp(0x10));
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0x10));
CODE_29C5F2:
    Lda(0x0669);
    Cmp(0x04);
    if (Z()) goto CODE_29C648;
    LdxImm(0x00);
    And(0x01);
    if (!Z()) goto CODE_29C614;
    Lda(0x0518);
    if (Z()) goto CODE_29C60B;
    DecM(0x0518);
    LdxImm(0x00);
    goto CODE_29C677;
CODE_29C60B:
    IncM(0x0669);
    LdaImm(0xF0);  // USA arm (PAL: $E6)
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Stz(Ram::Level_NorSpr_XPosLo + x);
CODE_29C614:
    Stx(0x9B);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    Adc(0x01);  // USA arm (PAL: $02)
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_27A7F0();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    if (Z()) goto CODE_29C629;
    LdxImm(0x06);
    goto CODE_29C677;
CODE_29C629:
    Lda(0x0669);
    Cmp(0x03);
    if (Z()) goto CODE_29C63C;
    IncM(0x0669);
    LdxImm(0x00);
    LdaImm(0x07);  // USA arm (PAL: $06)
    Sta(0x0518);
    goto CODE_29C677;
CODE_29C63C:
    Ldx(0x9B);
    Stz(Ram::Level_NorSpr_XSpeed + x);
    Stz(0x4F + x);
    Stz(Ram::Level_ScrollSpr_ScrollDirection);
    Stz(0x1A08);
CODE_29C648:
    Ldy(Ram::Level_ScrollSpr_ScrollDirection);
    Lda(0x1A08);
    if (!Z()) goto CODE_29C674;
    Dey();
    if (!N()) goto CODE_29C66B;
    Lda(0x0669);
    Cmp(0x04);
    if (!Z()) goto CODE_29C666;
    Stz(0x0669);
    LdxImm(0x00);
    LdaImm(0x17);  // USA arm (PAL: $12)
    Sta(0x0518);
    goto CODE_29C677;
CODE_29C666:
    IncM(0x0669);
    LdyImm(0x07);
CODE_29C66B:
    Sty(Ram::Level_ScrollSpr_ScrollDirection);
    Lda(kDATA_21F46F + y);
    Sta(0x1A08);
CODE_29C674:
    Ldx(kDATA_21F467 + y);
CODE_29C677:
    LdyImm(0x04);
CODE_29C679:
    Lda(kDATA_21F45F + x);
    Sta(OAMBuffer::Tile(0x25) + y);
    Inx();
    Dey();
    Dey();
    Dey();
    Dey();
    if (!N()) goto CODE_29C679;
    LdxImm(0x00);
    LdyImm(0x04);
CODE_29C68A:
    Lda(OAMBuffer::YDisp(0x25) + y);
    Clc();
    AdcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(OAMBuffer::YDisp(0x25) + y);
    Dey();
    Dey();
    Dey();
    Dey();
    if (!N()) goto CODE_29C68A;
}

// CODE_29C69A ($29C69A; line 84840): the wand's move -- Y with gravity
// (+2 a frame up to $40), then X, falling into CODE_29C6AF.
void LevelEngine::CODE_29C69A() {
    LdxImm(0x01);
    CODE_29C6AF();
    Lda(Ram::Level_AutoscrollLayerYSpeed);
    if (N()) goto CODE_29C6A8;
    Cmp(0x40);
    if (C()) goto CODE_29C6AE;
CODE_29C6A8:
    IncM(Ram::Level_AutoscrollLayerYSpeed);
    IncM(Ram::Level_AutoscrollLayerYSpeed);
CODE_29C6AE:
    Dex();
    CODE_29C6AF();
}

// CODE_29C6AF ($29C6AF; line 84852): one axis of the wand's position (X =
// 0 for X, 1 for Y): 4.4 fixed-point speed into the sub-pixel and pixel.
void LevelEngine::CODE_29C6AF() {
    Lda(Ram::Level_AutoscrollLayerXSpeed + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(Ram::Level_AutoscrollLayerSubXPos + x);
    Sta(Ram::Level_AutoscrollLayerSubXPos + x);
    Php();
    Lda(Ram::Level_AutoscrollLayerXSpeed + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    if (!C()) goto CODE_29C6CB;
    Ora(0xF0);
CODE_29C6CB:
    Plp();
    AdcM(Ram::Level_AutoscrollLayerXPosLo + x);
    Sta(Ram::Level_AutoscrollLayerXPosLo + x);
}

// CODE_29C6D3 ($29C6D3; line 84880): the player dropping in from above the
// screen, 4 pixels a frame to Y $80 (holding $0711 off meanwhile), then
// standing; drawn by CODE_20E237.
void LevelEngine::CODE_29C6D3() {
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Lda(Ram::Level_Player_YPosLo);
    Cmp(0x80);
    if (!C()) goto CODE_29C6DF;
    Ldx(Ram::Level_Player_YPosHi);
    if (Z()) goto CODE_29C6F0;
CODE_29C6DF:
    Clc();
    Adc(0x04);
    Sta(Ram::Level_Player_YPosLo);
    if (!C()) goto CODE_29C6E8;
    IncM(Ram::Level_Player_YPosHi);
CODE_29C6E8:
    IncM(0x0711);
    Lda(kDATA_21F477 + y);
    goto CODE_29C6F3;
CODE_29C6F0:
    Lda(kDATA_21F47E + y);
CODE_29C6F3:
    Sta(Ram::Level_Player_CurrentPose);
    CODE_20E237();
}

// CODE_29C6FA ($29C6FA; line 84909): the letter, straight to VRAM (JSL'd
// once by CODE_208FC2): the header and footer rows (Peach's, or Bowser's
// in world 7) and the body; in world 7 also Bowser's picture, eight rows of
// words ending $FFFF. World index 7 reads past both seven-entry tables, as
// the cartridge does.
void LevelEngine::CODE_29C6FA() {
    Ldx(Ram::Global_CurrentWorld);
    Ldy(kLetterHeaderAndFooterStartingIndex + x);
    LdxImm(0x06);  // USA arm (J: $07)
    LdaImm(0x80);
    Sta(Reg::VRAMAddressIncrementValue);
CODE_29C707:
    Lda(kDATA_21F843 + x);
    Sta(Reg::VRAMAddressLo);
    Lda(kDATA_21F83C + x);
    Sta(Reg::VRAMAddressHi);
CODE_29C713:
    Iny();
    Lda(kLetterHeaderAndFooterText - 0x01 + y);
    if (Z()) goto CODE_29C727;
    Cmp(0xFF);
    if (Z()) goto CODE_29C72A;
    Sta(Reg::WriteToVRAMPortLo);
    LdaImm(kLetterTileAttributes);
    Sta(Reg::WriteToVRAMPortHi);
    goto CODE_29C713;
CODE_29C727:
    Dex();
    if (!N()) goto CODE_29C707;
CODE_29C72A:
    Lda(Ram::Global_CurrentWorld);
    Asl();
    Tax();
    Lda(kBodyOfLetterPtrs + x);
    Sta(0x00);
    Lda(kBodyOfLetterPtrs + 0x01 + x);
    Sta(0x01);
    LdyImm(0x00);
    LdxImm(0x05);  // USA arm (J: $07)
CODE_29C73D:
    Lda(kDATA_21F6DB + x);
    Sta(Reg::VRAMAddressLo);
    Lda(kDATA_21F6E1 + x);
    Sta(Reg::VRAMAddressHi);
CODE_29C749:
    LdaIndY(0x00);
    Iny();
    Cmp(0x00);
    if (Z()) goto CODE_29C75E;
    Cmp(0xFF);
    if (Z()) goto CODE_29C761;
    Sta(Reg::WriteToVRAMPortLo);
    LdaImm(kLetterTileAttributes);
    Sta(Reg::WriteToVRAMPortHi);
    goto CODE_29C749;
CODE_29C75E:
    Dex();
    if (!N()) goto CODE_29C73D;
CODE_29C761:
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x06);
    if (!Z()) return;
    Rep(0x20);
    LdxImm(0x08);
    LdyImm(0x00);
    LdaImm(0x11C6);
    Sta(0x00);
CODE_29C773:
    Lda(0x00);
    Sta(Reg::VRAMAddressLo);  // 16-bit: $2116 and $2117
CODE_29C778:
    Lda(kBowserInLetterTilemap + y);
    if (N()) goto CODE_29C784;
    Sta(Reg::WriteToVRAMPortLo);  // 16-bit: $2118 and $2119
    Iny();
    Iny();
    goto CODE_29C778;
CODE_29C784:
    Iny();
    Iny();
    Lda(0x00);
    Clc();
    Adc(0x0020);
    Sta(0x00);
    Dex();
    if (!Z()) goto CODE_29C773;
    Sep(0x20);
}

// CODE_29CCF8 ($29CCF8; line 85579): the global sprite palettes' rows
// $08-$0C and $0D into the palette mirror, from bank $3C.
void LevelEngine::CODE_29CCF8() {
    Rep(0x30);
    Phb();
    LdxImm(kGlobalSpritePaletteRow08To0C);
    LdyImm(static_cast<uint16_t>(PaletteMirror::LowByte(0x80)));
    LdaImm(0x009F);
    Mvn(0x00, 0x3C);
    LdxImm(kDATA_3C8BE0);
    LdyImm(static_cast<uint16_t>(PaletteMirror::LowByte(0xD0)));
    LdaImm(0x001F);
    Mvn(0x00, 0x3C);
    Plb();
    Sep(0x30);
}

// CODE_29D295 ($29D295; line 86170): arm the $101C/$101D countdown.
void LevelEngine::CODE_29D295() {
    LdaImm(0x0B);
    Sta(0x101D);
    LdaImm(0x04);
    Sta(0x101C);
}

// CODE_29D2CE ($29D2CE; line 86206): arm it unless $101E is set.
void LevelEngine::CODE_29D2CE() {
    Lda(0x101E);
    if (!Z()) return;
    Sec();
    CODE_29D295();
}

} // namespace Games::SMB3
