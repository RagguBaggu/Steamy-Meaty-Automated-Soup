// The level engine's routines, $27A5BB-$27C995 (M5, the sprites; see LevelEngine.h):
// the player's tail and a kicked shell's hit, the sprite helpers (moving,
// the player's relative position, the offscreen test, the platform carry),
// the loop's two sprite passes CODE_27BE7E (the score popups) and
// CODE_27B299 (the screen flash, the donut blocks and outline platforms, the
// minor extended sprites, the breath, splash and spinning-coin sprites, the
// extended sprites, the shooters and the player's fireballs).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Most of this region sits one byte below
// its labels' names up to $27AA8D, and at its names from $27B000.
//
// Code here that no routine in LevelEngineRoutines.inc reaches is left out:
// CODE_27A6EC and CODE_27A75A (JSL'd by sprites outside the unit),
// CODE_27A867/CODE_27A872 after the offscreen check, and CODE_27B227/
// CODE_27B26C after the screen flash (never referenced).

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_218200 = 0x218200;  // each screen's row base in the $7E2000 Map16 buffer (dw)
constexpr uint32_t kDATA_21AAD0 = 0x21AAD0;  // the slope shapes' addresses per tile page (dw)
constexpr uint32_t kDATA_21AB57 = 0x21AB57;  // per tileset, a Map16 remap table's address (dw)
constexpr uint32_t kDATA_21AC0B = 0x21AC0B;  // the slope heights, per shape and column
constexpr uint32_t kDATA_21AD70 = 0x21AD70;  // the slope shape per tile
constexpr uint32_t kDATA_21AD84 = 0x21AD84;  // the water tiles' thresholds per tileset
constexpr uint32_t kDATA_21AE78 = 0x21AE78;  // sprite property bits per ID
constexpr uint32_t kDATA_21B02B = 0x21B02B;  // a hit sprite's X speed, by side
constexpr uint32_t kDATA_21B02D = 0x21B02D;  // the tail's reach, by facing
constexpr uint32_t kDATA_21B031 = 0x21B031;  // the hit star's X offset, by facing
constexpr uint32_t kDATA_21B033 = 0x21B033;  // nonzero: a sprite status nothing hits
constexpr uint32_t kDATA_21B0FB = 0x21B0FB;  // per sprite ID (read by slot here, retail)
constexpr uint32_t kDATA_21B1AF = 0x21B1AF;  // sprite property bits per ID (tail and kick)
constexpr uint32_t kDATA_21C6C9 = 0x21C6C9;  // the outline platform's sprite ID per tile
constexpr uint32_t kDATA_21C6D2 = 0x21C6D2;  // and its direction
constexpr uint32_t kDATA_21C6DB = 0x21C6DB;  // and its X offset
constexpr uint32_t kDATA_21C6E4 = 0x21C6E4;  // the screen flash's colours
constexpr uint32_t kDATA_21C6EC = 0x21C6EC;  // the fireball's tiles
constexpr uint32_t kDATA_21C6F0 = 0x21C6F0;  // and flips
constexpr uint32_t kDATA_21C6F4 = 0x21C6F4;  // the hammer's flips
constexpr uint32_t kDATA_21C6F8 = 0x21C6F8;  // the hammer's Y offsets (+1: X offsets)
constexpr uint32_t kDATA_21C6FD = 0x21C6FD;  // the fireball-vs-sprite reach, Y, per hitbox class
constexpr uint32_t kDATA_21C70D = 0x21C70D;  // and X
constexpr uint32_t kDATA_21C71D = 0x21C71D;  // the fireball burst's tiles
constexpr uint32_t kDATA_21C721 = 0x21C721;  // the breath bubble's Y offsets by pose
constexpr uint32_t kDATA_21C729 = 0x21C729;  // and X offsets
constexpr uint32_t kDATA_21C731 = 0x21C731;  // the breath bubble's wobble
constexpr uint32_t kDATA_21C735 = 0x21C735;  // the breath bubble's OAM slot per frame
constexpr uint32_t kDATA_21C73C = 0x21C73C;  // the splash's tiles
constexpr uint32_t kDATA_21C741 = 0x21C741;  // the score popups' first tile
constexpr uint32_t kDATA_21C74E = 0x21C74E;  // and second tile
constexpr uint32_t kDATA_21C75B = 0x21C75B;  // the score popups' points, low
constexpr uint32_t kDATA_21C768 = 0x21C768;  // and middle
constexpr uint32_t kDATA_21C776 = 0x21C776;  // the score popups' rise masks
constexpr uint32_t kDATA_21C77C = 0x21C77C;  // the minor extended sprites' OAM slots
constexpr uint32_t kDATA_21C77E = 0x21C77E;  // the block coin's tiles
constexpr uint32_t kDATA_21C782 = 0x21C782;  // and properties
constexpr uint32_t kDATA_21C786 = 0x21C786;  // the spinning coin's tiles
constexpr uint32_t kDATA_21C78A = 0x21C78A;  // and properties
constexpr uint32_t kDATA_21C78E = 0x21C78E;  // the mini Blooper's acceleration
constexpr uint32_t kDATA_21C790 = 0x21C790;  // and its turn-around speeds
constexpr uint32_t kDATA_21C792 = 0x21C792;  // the mini Blooper's bob
constexpr uint32_t kDATA_21C7A2 = 0x21C7A2;  // the small star's frame masks
constexpr uint32_t kDATA_21C836 = 0x21C836;  // the minor extended sprite's tiles
constexpr uint32_t kDATA_27AA86 = 0x27AA85;  // CODE_27AA75's frame sequence
constexpr uint32_t kDATA_27B223 = 0x27B223;  // the screen flash's backdrop colours
constexpr uint32_t kDATA_27C38B = 0x27C38B;  // the coin sparkle's tiles
constexpr uint32_t kDATA_27C5DD = 0x27C5DD;  // the extended sprites' routines (dw)
constexpr uint32_t kDATA_288438 = 0x288438;  // per sprite ID, a routine (dl): CODE_27A67A reads its low word

} // namespace

// CODE_27A5BC ($27A5BB; line 66800): the tail swipe and a kicked shell against sprite X.
void LevelEngine::CODE_27A5BC() {
    Lda(0x0797 + x);
    And(0xF7);
    Sta(0x0797 + x);
    CODE_27A5E1();
    Lda(0x07B3);
    Cmp(0xFF);
    if (Z()) { CODE_27A5E0(); return; }
    Sta(0x06);
    LdaImm(0x0F);
    Sta(0x07);
    Lda(0x07B4);
    Sta(0x02);
    LdaImm(0x0F);
    Sta(0x03);
    CODE_27A615();
    CODE_27A5E0();
}

// CODE_27A5E0 ($27A5DF; line 66816): RTS.
void LevelEngine::CODE_27A5E0() {

}

// CODE_27A5E1 ($27A5E0; line 66819): the tail's hitbox on the swipe's frames $0C and $09.
void LevelEngine::CODE_27A5E1() {
    Lda(Ram::Level_Player_TailSwipeTimer);
    if (Z()) { CODE_27A5E0(); return; }
    Cmp(0x0C);
    if (Z()) goto CODE_27A5EE;
    Cmp(0x09);
    if (!Z()) { CODE_27A5E0(); return; }
CODE_27A5EE:
    Lda(0xBD);
    And(0x40);
    Tay();
    if (Z()) goto CODE_27A5F7;
    LdyImm(0x01);
CODE_27A5F7:
    Lda(kDATA_21B02D + y);
    Clc();
    AdcM(Ram::Level_Player_OnScreenXPos);
    Sta(0x02);
    LdaImm(0x0A);
    Sta(0x03);
    Lda(Ram::Level_Player_OnScreenYPos);
    Clc();
    Adc(0x10);
    Sta(0x06);
    LdaImm(0x0F);
    Sta(0x07);
    Lda(Ram::Level_Player_IsAboveTopOfLevelFlag);
    Cmp(0xFE);
    if (Z()) { CODE_27A5E0(); return; }
    CODE_27A615();
}

// CODE_27A615 ($27A614; line 66848): hit sprite X with the box at $02/$06 -- knock it over,
// with the star and the kick sound.
void LevelEngine::CODE_27A615() {
    Ldy(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(kDATA_21B033 + y);
    if (!Z()) { CODE_27A5E0(); return; }
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) { CODE_27A5E0(); return; }
    CODE_27A414();
    CODE_27A460();
    if (!C()) { CODE_27A5E0(); return; }
    Lda(0x0797 + x);
    Ora(0x08);
    Sta(0x0797 + x);
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B1AF + y);
    And(0x80);
    if (!Z()) { CODE_27A5E0(); return; }
    Lda(0x03);
    Cmp(0x0F);
    if (Z()) { CODE_27A67A(); return; }
    LdyImm(0x00);
    Lda(0xBD);
    if (Z()) goto CODE_27A64C;
    Iny();
CODE_27A64C:
    Lda(Ram::Level_Player_XPosLo);
    Sta(0xD8);
    Lda(0x43);
    Sta(0xD9);
    Sep(0x20);
    Lda(kDATA_21B031 + y);
    And(0xFF);
    Cmp(0x80);
    if (!C()) goto CODE_27A661;
    Ora(0x00);
CODE_27A661:
    Clc();
    AdcM(0xD8);
    Sep(0x20);
    Sta(0x1A48);
    Xba();
    Sta(0x027E);
    Lda(Ram::Level_Player_YPosLo);
    Clc();
    Adc(0x10);
    Sta(0x1A47);
    LdaImm(0x0A);
    Sta(0x1A46);
    CODE_27A67A();
}

// CODE_27A67A ($27A679; line 66895): sprite X was hit: flip it, send it up and away.
void LevelEngine::CODE_27A67A() {
    LdaImm(0x0C);
    Sta(0x0520 + x);
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21B1AF + y);
    And(0x40);
    if (!Z()) goto CODE_27A69E;
    Lda(Ram::Level_Player_SlidingXSpeed);
    if (!Z()) goto CODE_27A69A;
    Lda(Ram::Level_ConsecutiveEnemiesStompedCounter);
    CODE_278A8A();
CODE_27A69A:
    LdaImm(0x06);
    if (!Z()) goto CODE_27A6CB;
CODE_27A69E:
    Phx();
    Rep(0x30);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    And(0x00FF);
    Sta(0xD8);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Lda(kDATA_288438 + x);
    Sta(0xD8);
    Sep(0x30);
    Plx();
    Lda(0xD9);
    And(0xF8);
    Cmp(0x08);
    if (!Z()) goto CODE_27A6C4;
    Lda(0xD8);
    Sta(Ram::Level_NorSpr_SpriteID + x);
CODE_27A6C4:
    LdaImm(0xFF);
    Sta(0x06A6 + x);
    LdaImm(0x03);
CODE_27A6CB:
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xD0);
    Ldy(0x03);
    Cpy(0x0F);
    if (Z()) goto CODE_27A6D8;
    LdaImm(0xB0);
CODE_27A6D8:
    Sta(Ram::Level_NorSpr_YSpeed + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21B02B + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(0x0679 + x);
    Ora(0x80);
    Sta(0x0679 + x);
}

// CODE_27A6F0 ($27A6EF; line 66958): is sprite X ($9B) touching another sprite? C set and A = its
// ID (Y = its slot) if so.
void LevelEngine::CODE_27A6F0() {
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) goto CODE_27A74F;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) goto CODE_27A74F;
    CODE_27A43A();
    // CODE_27A702 (CODE_27A75A enters here; not in the unit)
    LdxImm(0x04);
CODE_27A704:
    CpxM(0x9B);
    if (Z()) goto CODE_27A74C;
    Ldy(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(kDATA_21B033 + y);
    if (!Z()) goto CODE_27A74C;
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) goto CODE_27A74C;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) goto CODE_27A74C;
    CODE_27A414();
    CODE_27A460();
    if (!C()) goto CODE_27A74C;
    Ldy(0x9B);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + y);
    Pha();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    SbcM(Ram::Level_NorSpr_XPosHi + y);
    Sta(0x00);
    Pla();
    Adc(0x80);
    Lda(0x00);
    Adc(0x00);
    if (!Z()) goto CODE_27A74C;
    Sec();
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21AE78 + y);
    And(0x80);
    if (Z()) goto CODE_27A752;
CODE_27A74C:
    Dex();
    if (!N()) goto CODE_27A704;
CODE_27A74F:
    Clc();
    if (!C()) goto CODE_27A757;
CODE_27A752:
    Txa();
    Tay();
    Lda(Ram::Level_NorSpr_SpriteID + y);
CODE_27A757:
    Ldx(0x9B);
}

// CODE_27A7AE ($27A7AD; line 67073): $0E/$0F = sprite X's horizontal distance to the player / 4.
void LevelEngine::CODE_27A7AE() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(Ram::Level_Player_XPosLo);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    SbcM(Ram::Level_Player_XPosHi);
    Lsr();
    RorM(0x0E);
    Lsr();
    RorM(0x0E);
    Asl();
    And(0x40);
    Sta(0x0F);
}

// CODE_27A7C5 ($27A7C4; line 67089): and the vertical one.
void LevelEngine::CODE_27A7C5() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(Ram::Level_Player_YPosLo);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    SbcM(Ram::Level_Player_YPosHi);
    Sta(0x0F);
    Lsr();
    RorM(0x0E);
    Lsr();
    RorM(0x0E);
}

// CODE_27A7D9 ($27A7D8; line 67105): cap sprite X's fall at $40, then move it vertically.
void LevelEngine::CODE_27A7D9() {
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) { CODE_27A7E5(); return; }
    Cmp(0x40);
    if (N()) { CODE_27A7E5(); return; }
    LdaImm(0x40);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7E5();
}

// CODE_27A7E5 ($27A7E4; line 67112): move sprite X vertically (the Y fields sit $12 above the X ones).
void LevelEngine::CODE_27A7E5() {
    Txa();
    Clc();
    Adc(0x12);
    Tax();
    SMB3_UpdateNormalSpritePosition_Y();
    Ldx(0x9B);
}

// CODE_27A7F0 ($27A7EF; line 67125): move sprite X horizontally; a vertical level keeps X high = 0.
void LevelEngine::CODE_27A7F0() {
    SMB3_UpdateNormalSpritePosition_X();
    Ldy(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_27A806;
    Pha();
    // Retail: loads slot 0's ID into Y, then indexes the table by the slot.
    Ldy(Ram::Level_NorSpr_SpriteID);
    Lda(kDATA_21B0FB + x);
    And(0x08);
    if (!Z()) goto CODE_27A805;
    Sta(Ram::Level_NorSpr_XPosHi + x);
CODE_27A805:
    Pla();
CODE_27A806:;
}

// SMB3_UpdateNormalSpritePosition_X ($27A806; line 102755): the same code
// as _Y (the macro's `X:` and `Y:` share it).
void LevelEngine::SMB3_UpdateNormalSpritePosition_X() {
    SMB3_UpdateNormalSpritePosition_Y();
}

// SMB3_UpdateNormalSpritePosition_Y ($27A806; line 102756): add the speed
// (4.4 fixed point) to the position of sprite X; a caller passes X + $12 for
// the Y axis. $074D gets the pixel step plus the sub-pixel carry.
void LevelEngine::SMB3_UpdateNormalSpritePosition_Y() {
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(Ram::Level_NorSpr_SubXPos + x);
    Sta(Ram::Level_NorSpr_SubXPos + x);
    Php();
    Php();
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    if (!C()) goto plus;
    Ora(0xF0);
    Dey();
plus:
    Plp();
    Pha();
    AdcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Tya();
    AdcM(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Plp();
    Adc(0x00);
    Sta(0x074D);
}

// SMB3_CheckPlayerPositionRelativeToSprite_X ($27A837; line 102868): $0F =
// the player's X minus sprite X's (low); Y = 1 if the player is to the left.
void LevelEngine::SMB3_CheckPlayerPositionRelativeToSprite_X() {
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0F);
    LdyImm(0x00);
    Lda(Ram::Level_Player_XPosHi);
    SbcM(Ram::Level_NorSpr_XPosHi + x);
    if (!N()) return;
    Iny();
}

// SMB3_CheckPlayerPositionRelativeToSprite_Y ($27A848; line 102881): the same
// for Y; Y = 1 if the player is above.
void LevelEngine::SMB3_CheckPlayerPositionRelativeToSprite_Y() {
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x0F);
    LdyImm(0x00);
    Lda(Ram::Level_Player_YPosHi);
    SbcM(Ram::Level_NorSpr_YPosHi + x);
    if (!N()) return;
    Iny();
}

// SMB3_CheckIfNormalSpriteOffScreen_Main ($27A85F; line 67149): A (and Z) =
// sprite X's offscreen flags.
void LevelEngine::SMB3_CheckIfNormalSpriteOffScreen_Main() {
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    OraM(Ram::Level_NorSpr_YOffscreenFlag + x);
}

// CODE_27A995 ($27A994; line 67342): carry sprite X along with the platform
// offsets CODE_27A93D saved ($7E3952/$7E3953) -- unless CODE_27A9B3 ends this
// routine too (`PLA / PLA / RTL`).
void LevelEngine::CODE_27A995() {
    CODE_27A9B3();
    if (Unwound()) return;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    AdcM(0x7E3952);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    if (!C()) goto CODE_27A9A5;
    IncM(Ram::Level_NorSpr_XPosHi + x);
CODE_27A9A5:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    AdcM(0x7E3953);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    if (!C()) goto CODE_27A9B2;
    IncM(Ram::Level_NorSpr_YPosHi + x);
CODE_27A9B2:;
}

// CODE_27A9C0 ($27A9BF; line 67379): a vertical level: redraw a sprite's wrapped left half.
void LevelEngine::CODE_27A9C0() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_27A9FE;
    Lda(0xC6 + x);
    Sta(0xDA);
    Lda(0xC7 + x);
    Sta(0xDB);
    CODE_27A19E();
    Rep(0x30);
    Lda(0xDA);
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Ldy(0xDA);
    LdxImm(0x0000);
    Lda(OAMBuffer::XDisp(0) + y);
    Cmp(0xF8);
    if (C()) goto CODE_27AA01;
    LdxImm(0x0004);
    Lda(OAMBuffer::XDisp(1) + y);
    Cmp(0xF8);
    if (C()) goto CODE_27AA01;
CODE_27A9FE:
    CODE_27AA5A(); return;
CODE_27AA01:
    Stx(0xDC);
    Rep(0x20);
    Tya();
    Clc();
    AdcM(0xDC);
    Tay();
    Lda(0xD8);
    Clc();
    AdcM(0xDC);
    Tax();
    Sep(0x20);
    Lda(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(0) + x);
    Sta(OAMBuffer::XDisp(2) + x);
    Lda(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(0) + x);
    Lda(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(2) + x);
    Lda(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(0) + x);
    Lda(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(2) + x);
    Lda(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(0) + x);
    Lda(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(2) + x);
    Rep(0x20);
    Txa();
    Lsr();
    Lsr();
    Tax();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + x);
    Sta(OAMTileSizeBuffer::Slot(2) + x);
    Ina();
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    CODE_27AA5A();
}

// CODE_27AA5A ($27AA59; line 67453): SEP #$10 / LDX $9B / RTS.
void LevelEngine::CODE_27AA5A() {
    Sep(0x10);
    Ldx(0x9B);
}

// CODE_27AA75 ($27AA74; line 67486): a frame from the frame counter / 4.
void LevelEngine::CODE_27AA75() {
    Phb();
    Phk(0x27);
    Plb();
    Phx();
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    And(0x07);
    Tax();
    Lda(kDATA_27AA86 + x);  // DB = $27
    Plx();
    Plb();
}

// CODE_27B000 ($27B000; line 67533): the tile under the player: $F3 sends him up, $94 (tilesets
// $0B/$02) is CODE_27B1BE, $5B a donut block, $54-$5C an outline platform.
void LevelEngine::CODE_27B000() {
    Lda(Ram::Level_Player_DeathState);
    if (!Z()) { CODE_27B07F(); return; }
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_27B00C;
    CODE_27B0EE(); return;
CODE_27B00C:
    Lda(Ram::Level_Player_YPosLo);
    Clc();
    Adc(0x20);
    And(0xF0);
    Sta(0x04);
    Lda(Ram::Level_Player_YPosHi);
    Adc(0x00);
    And(0x01);
    Sta(0x02);
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    Adc(0x08);
    And(0xF0);
    Sta(0x03);
    Lda(Ram::Level_Player_XPosHi);
    Adc(0x00);
    Sta(0x05);
    Cmp(0x10);
    if (C()) { CODE_27B07F(); return; }
    Phx();
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Sta(0x2E);
    Sta(0xD8);
    Lda(kDATA_218200 + 1 + x);
    Clc();
    AdcM(0x02);
    Sta(0x2F);
    Clc();
    Adc(0x20);
    Sta(0xD9);
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0x30);
    Sta(0xDA);
    Plx();
    Lda(0x03);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x04);
    Tay();
    LdaLongY(0xD8);
    if (Z()) goto CODE_27B075;
    Phx();
    Lda(Ram::Global_TilesetFromHeader);
    Asl();
    Tax();
    Lda(kDATA_21AB57 + x);
    Sta(0xDB);
    Lda(kDATA_21AB57 + 1 + x);
    Sta(0xDC);
    LdaLongY(0x2E);
    Tay();
    LdaIndY(0xDB);
    Plx();
    goto CODE_27B077;
CODE_27B075:
    LdaLongY(0x2E);
CODE_27B077:
    Cmp(0xF3);
    if (!Z()) goto CODE_27B080;
    LdaImm(0xD0);
    Sta(Ram::Level_Player_YSpeed);
    CODE_27B07F();
    return;
// The code after CODE_27B07F's RTS, reached only from here.
CODE_27B080:
    Cmp(0x94);
    if (!Z()) goto CODE_27B092;
    Ldy(Ram::Global_TilesetFromHeader);
    Cpy(0x0B);
    if (Z()) goto CODE_27B08F;
    Cpy(0x02);
    if (!Z()) goto CODE_27B092;
CODE_27B08F:
    CODE_27B1BE(); return;
CODE_27B092:
    Cmp(0x5B);
    if (!Z()) { CODE_27B0ED(); return; }
    CODE_27B096();
}

// CODE_27B07F ($27B07F; line 67607): RTS.
void LevelEngine::CODE_27B07F() {}

// CODE_27B096 ($27B096; line 67624): turn the donut block tile under the player into a sprite.
void LevelEngine::CODE_27B096() {
    Ldy(Ram::Global_TilesetFromHeader);
    Cpy(0x04);
    if (Z()) goto CODE_27B0A9;
    Cpy(0x08);
    if (Z()) goto CODE_27B0A9;
    Cpy(0x0C);
    if (Z()) goto CODE_27B0A9;
    Cpy(0x02);
    if (!Z()) { CODE_27B07F(); return; }
CODE_27B0A9:
    Lda(0x0564);
    if (!Z()) { CODE_27B07F(); return; }
    CODE_27DC88();  // a free slot in X, or `PLA / PLA` ends this routine too
    if (Unwound()) return;
    LdaImm(Def::SpriteID_NorSpr054_DonutBlock);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Lda(0x04);
    Sec();
    Sbc(0x01);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x02);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(0x03);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x05);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    LdaImm(0x20);
    Sta(Ram::NorSpr054_DonutBlock_ShakingTimer + x);
    LdaImm(0x03);
    Sta(0x1FE9 + x);
    LdaImm(0x02);
    Sta(0x0564);
    Lda(0x02);
    Sta(0x052A);
    Lda(0x04);
    Sta(0x052B);
    Lda(0x03);
    Sta(0x0529);
    Lda(0x05);
    Sta(0x0528);
    CODE_27B0ED();
}

// CODE_27B0ED ($27B0ED; line 67665): RTS.
void LevelEngine::CODE_27B0ED() {

}

// CODE_27B0EE ($27B0EE; line 67668): the same, on a vertical level.
void LevelEngine::CODE_27B0EE() {
    Lda(Ram::Level_Player_YPosLo);
    Clc();
    Adc(0x21);
    And(0xF0);
    Sta(0x00);
    Sta(0x04);
    Lda(Ram::Level_Player_YPosHi);
    Adc(0x00);
    Sta(0x02);
    Ora(0x20);
    Sta(0x01);
    Sta(0xD9);
    Clc();
    Adc(0x20);
    Sta(0xDC);
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    Adc(0x08);
    And(0xF0);
    Sta(0x03);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x00);
    Sta(0x00);
    Sta(0xD8);
    Sta(0xDB);
    LdyImm(0x00);
    Sty(0x05);
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0xDA);
    Sta(0xDD);
    LdaLongY(0xDB);
    if (Z()) goto CODE_27B145;
    Phx();
    Lda(Ram::Global_TilesetFromHeader);
    Asl();
    Tax();
    Lda(kDATA_21AB57 + x);
    Sta(0xDB);
    Lda(kDATA_21AB57 + 1 + x);
    Sta(0xDC);
    LdaLongY(0xD8);
    Tay();
    LdaIndY(0xDB);
    Plx();
    goto CODE_27B147;
CODE_27B145:
    LdaLongY(0xD8);
CODE_27B147:
    Cmp(0x5B);
    if (!Z()) goto CODE_27B14E;
    CODE_27B096(); return;
CODE_27B14E:
    Ldy(0xA6);
    if (!Z()) { CODE_27B0ED(); return; }
    Ldy(0x07BD);
    if (!Z()) { CODE_27B0ED(); return; }
    Cmp(0x54);
    if (!C()) { CODE_27B0ED(); return; }
    Cmp(0x5D);
    if (C()) { CODE_27B0ED(); return; }
    Sec();
    Sbc(0x54);
    Tay();
    LdaImm(0xFF);
    Sta(0x02);
    LdxImm(0x04);
    CODE_27B169();
}

// CODE_27B169 ($27B169; line 67740): find a slot for an outline platform (Y = its tile index).
void LevelEngine::CODE_27B169() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) { CODE_27B17F(); return; }
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr0A8_StaticOutlinePlatform);
    if (!C()) { CODE_27B181(); return; }
    Cmp(Def::SpriteID_NorSpr0A9_SwitchableOutlinePlatform + 1);
    if (C()) { CODE_27B181(); return; }
    CODE_279C60();
    CODE_27B17F(); return;
}

// CODE_27B17F ($27B17F; line 67751): remember free slot X.
void LevelEngine::CODE_27B17F() {
    Stx(0x02);
    CODE_27B181();
}

// CODE_27B181 ($27B181; line 67753): the next slot; then spawn the outline
// platform in the last free one.
void LevelEngine::CODE_27B181() {
    Dex();
    if (!N()) { CODE_27B169(); return; }
    Ldx(0x02);
    if (N()) goto CODE_27B1BD;
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(kDATA_21C6C9 + y);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21C6D2 + y);
    Sta(Ram::NorSprXXX_OutlinePlatform_MovementDirection + x);
    Lda(0x00);
    And(0xF0);
    Sec();
    Sbc(0x01);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x01);
    Sbc(0x00);
    And(0x0F);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(0x00);
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(kDATA_21C6DB + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    LdaImm(0xFF);
    Sta(Ram::NorSprXXX_OutlinePlatform_DespawnTimer + x);
CODE_27B1BD:;
}

// CODE_27B1BE ($27B1BE; line 67792): $0578 = 1, then CODE_27A547.
void LevelEngine::CODE_27B1BE() {
    LdaImm(0x01);
    Sta(0x0578);
    CODE_27A547();
}

// CODE_27B1C8 ($27B1C8; line 67800): the screen flash.
void LevelEngine::CODE_27B1C8() {
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Lda(Ram::Level_ScreenFlashTimer);
    if (Z()) goto CODE_27B1FC;
    Pha();
    And(0x03);
    Tay();
    DecM(Ram::Level_ScreenFlashTimer);
    Pla();
    if (!N()) goto CODE_27B1FD;
    And(0x7F);
    if (!Z()) goto CODE_27B1E1;
    Sta(Ram::Level_ScreenFlashTimer);
CODE_27B1E1:
    Tya();
    Asl();
    Tay();
    Rep(0x20);
    Lda(kDATA_21C6E4 + y);
    Sta(PaletteMirror::LowByte(81));
    Sta(PaletteMirror::LowByte(82));
    Sta(PaletteMirror::LowByte(83));
    Sta(PaletteMirror::LowByte(97));
    Sep(0x20);
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
CODE_27B1FC:
    return;
CODE_27B1FD:
    Rep(0x20);
    Lda(Ram::Level_ScreenFlashTimer);
    And(0x00FF);
    if (Z()) goto CODE_27B218;
    Lda(Ram::Global_FrameCounter);
    And(0x0003);
    Phx();
    Tax();
    Lda(kDATA_27B223 + x);
    Sta(PaletteMirror::LowByte(0));
    Plx();
    goto CODE_27B21B;
CODE_27B218:
    Stz(PaletteMirror::LowByte(0));
CODE_27B21B:
    Sep(0x20);
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
}

// CODE_27B299 ($27B299; line 67935): the loop's second sprite pass (JSL'd once a frame): the
// flash, the tile under the player, the minor extended, breath, splash,
// coin and extended sprites, the shooters, the fireballs, the hit star.
void LevelEngine::CODE_27B299() {
    CODE_27B1C8();
    CODE_27B000();
    SMB3_ProcessMinorExtendedSprites_Main();
    CODE_27BA22();
    SMB3_ProcessBreathSprites_Main();
    SMB3_ProcessSplashSprites_Main();
    SMB3_ProcessSpinningCoinSprites_Main();
    SMB3_ProcessExtendedSprites_Main();
    SMB3_ProcessShooterSprites_Main();
    SMB3_ProcessPlayerFireballs_Main();
    CODE_29D713();
    Lda(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x06);
    if (Z()) goto CODE_27B2C5;
    Cmp(0x02);
    if (!Z()) goto CODE_27B2DC;
CODE_27B2C5:
    Lda(Ram::Level_Player_FreezePlayerTimer);
    OraM(Ram::Level_Player_DuckingFlag);
    OraM(Ram::Level_Player_KickAnimationTimer);
    OraM(Ram::Level_TemporarilyDisableTimeLimitFlag);
    OraM(0x9C);
    if (!Z()) goto CODE_27B2DC;
    Bit(Ram::Global_ControllerPress1);
    if (!V()) goto CODE_27B2DC;
    // Not in the cartridge: a guest player's proxy throws nothing -- he
    // throws his own, and it holds his fire as power-up 2. (The hook is set
    // only while he plays, Game::RunLevelEngine.)
    if (proxyHook_ != nullptr) goto CODE_27B2DC;
    CODE_27B3A3();
CODE_27B2DC:
    Lda(0x1A46);
    if (!Z()) goto CODE_27B2E4;
    CODE_27B39A(); return;
CODE_27B2E4:
    DecM(0x1A46);
    LdyImm(0x00);
    Lda(0x1A47);
    Sec();
    SbcM(0x0543);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(3) + y);
    Lda(0x027E);
    Xba();
    Lda(0x1A48);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Clc();
    Adc(0x0008);
    Sta(0xDA);
    Sep(0x20);
    Lda(0xD8);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(2) + y);
    Lda(0xDA);
    Sta(OAMBuffer::XDisp(1) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    LdaImm(0x56);
    Sta(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(1) + y);
    Ina();
    Sta(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(3) + y);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    Ror();
    And(0x80);
    Sta(0x00);
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    Asl();
    Ora(0x20);
    OraM(0x00);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(2) + y);
    Eor(0xC0);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Lda(OAMBuffer::Prop(0) + y);
    And(0x80);
    if (Z()) goto CODE_27B36B;
    Lda(OAMBuffer::Tile(0) + y);
    Pha();
    Lda(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(0) + y);
    Pla();
    Sta(OAMBuffer::Tile(2) + y);
CODE_27B36B:
    Lda(OAMBuffer::Prop(1) + y);
    And(0x80);
    if (Z()) goto CODE_27B380;
    Lda(OAMBuffer::Tile(1) + y);
    Pha();
    Lda(OAMBuffer::Tile(3) + y);
    Sta(OAMBuffer::Tile(1) + y);
    Pla();
    Sta(OAMBuffer::Tile(3) + y);
CODE_27B380:
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Lda(0xDB);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Ply();
    CODE_27B39A();
}

// CODE_27B39A ($27B39A; line 68053): CODE_27DDD1 unless the player is frozen.
void LevelEngine::CODE_27B39A() {
    Lda(Ram::Level_Player_FreezePlayerTimer);
    if (!Z()) goto CODE_27B3A2;
    CODE_27DDD1();
CODE_27B3A2:;
}

// CODE_27B3A3 ($27B3A3; line 68064): throw a fireball or hammer from the first free slot of two.
void LevelEngine::CODE_27B3A3() {
    LdxImm(0x01);
CODE_27B3A5:
    Lda(Ram::Level_FireSpr_CurrentState + x);
    if (Z()) goto CODE_27B3AE;
    Dex();
    if (!N()) goto CODE_27B3A5;
    return;
CODE_27B3AE:
    LdaImm(Def::Define_SMAS_Sound0063_ShootFireball);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x0B);
    Sta(0x0513);
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_FireSpr_XPosLo + x);
    Lda(Ram::Level_Player_XPosHi);
    Adc(0x00);
    Sta(Ram::Level_FireSpr_XPosHi + x);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_27B3E1;
    Lda(0xBD);
    And(0x40);
    if (Z()) goto CODE_27B3E1;
    Lda(Ram::Level_FireSpr_XPosLo + x);
    Cmp(0xF8);
    if (!C()) goto CODE_27B3E1;
    LdaImm(0x00);
    Sta(Ram::Level_FireSpr_XPosLo + x);
    Sta(Ram::Level_FireSpr_XPosHi + x);
CODE_27B3E1:
    Lda(Ram::Level_Player_YPosLo);
    Sta(Ram::Level_FireSpr_YPosLo + x);
    Lda(Ram::Level_Player_YPosHi);
    Sta(Ram::Level_FireSpr_YPosHi + x);
    LdaImm(0x01);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Cpy(0x06);
    Sec();
    if (!Z()) goto CODE_27B3F5;
    Asl();
CODE_27B3F5:
    Sta(Ram::Level_FireSpr_CurrentState + x);
    LdaImm(0x03);
    if (C()) goto CODE_27B3FE;
    LdaImm(0xFD);
CODE_27B3FE:
    Sta(Ram::Level_FireSpr_YSpeed + x);
    LdaImm(0x00);
    Sta(0x00);
    LdaImm(0x03);
    if (C()) goto CODE_27B416;
    Lda(0xBD);
    Asl();
    EorM(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_27B414;
    Lda(Ram::Level_Player_XSpeed);
    Sta(0x00);
CODE_27B414:
    LdaImm(0x10);
CODE_27B416:
    Ldy(0xBD);
    if (!Z()) goto CODE_27B41E;
    SMB3_UnnecessaryInvertARt_Main();
CODE_27B41E:
    Clc();
    AdcM(0x00);
    Sta(Ram::Level_FireSpr_XSpeed + x);
    Stz(0x1CED + x);
    Stz(0x1CEB + x);
}

// CODE_27B42B ($27B42B; line 68142): RTS.
void LevelEngine::CODE_27B42B() {

}

// SMB3_ProcessPlayerFireballs_Main ($27B42C; line 68146): the player's two fireballs/hammers.
void LevelEngine::SMB3_ProcessPlayerFireballs_Main() {
    LdxImm(0x01);
    Stx(0x9B);
    CODE_27B436();
    DecM(0x9B);
    Dex();
    CODE_27B436();
}

// CODE_27B436 ($27B436; line 68153): fireball X: move it.
void LevelEngine::CODE_27B436() {
    Lda(Ram::Level_FireSpr_CurrentState + x);
    if (Z()) { CODE_27B42B(); return; }
    Cmp(0x03);
    if (!C()) goto CODE_27B442;
    CODE_27B95E(); return;
CODE_27B442:
    Lda(0x05FE);
    if (Z()) goto CODE_27B466;
    Lda(0x9C);
    if (!Z()) goto CODE_27B466;
    Lda(Ram::Level_FireSpr_XPosLo + x);
    Clc();
    AdcM(0x7E3952);
    Sta(Ram::Level_FireSpr_XPosLo + x);
    Lda(Ram::Level_FireSpr_YPosLo + x);
    Clc();
    AdcM(0x7E3953);
    Sta(Ram::Level_FireSpr_YPosLo + x);
    if (!C()) goto CODE_27B466;
    IncM(Ram::Level_FireSpr_YPosHi + x);
CODE_27B466:
    Ldy(0x9C);
    if (!Z()) goto CODE_27B4CC;
    Lda(Ram::Level_FireSpr_YSpeed + x);
    Ldy(0x05FC);
    if (Z()) goto CODE_27B476;
    Clc();
    AdcM(0x0780);
CODE_27B476:
    Pha();
    LdyImm(0x00);
    Pla();
    if (!N()) goto CODE_27B47D;
    Dey();
CODE_27B47D:
    Clc();
    AdcM(Ram::Level_FireSpr_YPosLo + x);
    Sta(Ram::Level_FireSpr_YPosLo + x);
    Tya();
    AdcM(Ram::Level_FireSpr_YPosHi + x);
    Sta(Ram::Level_FireSpr_YPosHi + x);
    IncM(0x1CED + x);
    Lda(Ram::Level_FireSpr_CurrentState + x);
    Cmp(0x02);
    if (!Z()) goto CODE_27B4CF;
    Lda(Ram::Level_FireSpr_XSpeed + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(Ram::Level_FireSpr_SubXPos + x);
    Sta(Ram::Level_FireSpr_SubXPos + x);
    Php();
    Lda(Ram::Level_FireSpr_XSpeed + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    LdyImm(0x00);
    if (!C()) goto CODE_27B4B4;
    Ora(0xF0);
    Dey();
CODE_27B4B4:
    Plp();
    AdcM(Ram::Level_FireSpr_XPosLo + x);
    Sta(Ram::Level_FireSpr_XPosLo + x);
    Tya();
    AdcM(Ram::Level_FireSpr_XPosHi + x);
    Sta(Ram::Level_FireSpr_XPosHi + x);
    Lda(0x1CED + x);
    And(0x07);
    if (!Z()) goto CODE_27B4CC;
    IncM(Ram::Level_FireSpr_YSpeed + x);
CODE_27B4CC:
    CODE_27B505(); return;
CODE_27B4CF:
    Lda(Ram::Level_FireSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_FireSpr_XPosLo + x);
    Rep(0x20);
    Sta(0xD8);
    Lda(Ram::Level_FireSpr_XSpeed + x);
    And(0x00FF);
    Cmp(0x0080);
    if (!C()) goto CODE_27B4E8;
    Ora(0xFF00);
CODE_27B4E8:
    Clc();
    AdcM(0xD8);
    Sep(0x20);
    Sta(Ram::Level_FireSpr_XPosLo + x);
    Xba();
    Sta(Ram::Level_FireSpr_XPosHi + x);
    Lda(Ram::Level_FireSpr_YSpeed + x);
    Cmp(0x04);
    if (Z()) { CODE_27B505(); return; }
    Lda(0x1CED + x);
    And(0x03);
    if (!Z()) { CODE_27B505(); return; }
    IncM(Ram::Level_FireSpr_YSpeed + x);
    CODE_27B505();
}

// CODE_27B505 ($27B505; line 68258): fireball X: off screen horizontally ends it.
void LevelEngine::CODE_27B505() {
    Lda(Ram::Level_FireSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_FireSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sta(0xDC);
    Cmp(0x0100);
    if (!C()) goto CODE_27B51E;
    Cmp(0xFFF8);
    if (!C()) { CODE_27B526(); return; }
CODE_27B51E:
    Sta(0x0D);
    Sep(0x20);
    Sta(0x01);
    CODE_27B52E(); return;
}

// CODE_27B526 ($27B526; line 68276): end fireball X.
void LevelEngine::CODE_27B526() {
    Sep(0x30);
    LdaImm(0x00);
    Sta(Ram::Level_FireSpr_CurrentState + x);
}

// CODE_27B52E ($27B52E; line 68282): fireball X: on screen -- draw it.
void LevelEngine::CODE_27B52E() {
    Adc(0x08);  // no CLC: the carry of CODE_27B505's compares (retail)
    Sta(0x0D);
    Lda(Ram::Level_FireSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_FireSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    if (guestCullCameraY >= 0) {
        Sbc(static_cast<uint16_t>(guestCullCameraY)); // not in the cartridge: a guest player's cull (LevelEngine.h)
    } else {
        SbcM(0x0216);
    }
    Sta(0xD8);
    Cmp(0x00C0);
    if (!C()) goto CODE_27B55E;
    Cmp(0xFFE0);
    if (C()) goto CODE_27B55E;
    Sep(0x20);
    Lda(Ram::Level_FireSpr_CurrentState + x);
    Cmp(0x02);
    if (!Z()) goto CODE_27B55B;
    Lda(0xD9);
    if (!N()) goto CODE_27B55B;
    CODE_27B693(); return;
CODE_27B55B:
    CODE_27B526(); return;
CODE_27B55E:
    Sep(0x20);
    CODE_27D72B();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x01);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Lda(Ram::Level_FireSpr_YPosLo + x);
    Sec();
    SbcM(0x0543);
    Sta(OAMBuffer::YDisp(0) + y);
    Pha();
    Adc(0x0E);
    Sta(0x0C);
    Pla();
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xDD);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sep(0x10);
    Lda(Ram::Level_FireSpr_XSpeed + x);
    Lsr();
    And(0x40);
    Sta(0x02);
    Lda(Ram::Level_FireSpr_CurrentState + x);
    Cmp(0x02);
    if (Z()) goto CODE_27B5AB;
    CODE_27B64B(); return;
CODE_27B5AB:
    Lda(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x06);
    if (Z()) goto CODE_27B5B4;
    CODE_27B6A8(); return;
CODE_27B5B4:
    Rep(0x30);
    Ldy(0xC6 + x);
    Lda(0x1CED + x);
    Lsr();
    Lsr();
    And(0x0003);
    Tax();
    Lda(Ram::Level_Player_BehindLayer1Timer);
    And(0x00FF);
    Sta(0xD8);
    Sep(0x20);
    Lda(kDATA_21C6F8 + 1 + x);
    Bit(0x02);
    if (!V()) goto CODE_27B5D4;
    Eor(0x06);
CODE_27B5D4:
    Sta(0xDA);
    Stz(0xDB);
    Clc();
    AdcM(0x01);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Lda(kDATA_21C6F8 + x);
    Clc();
    AdcM(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    LdaImm(0xEE);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Lda(0x02);
    EorM(kDATA_21C6F4 + x);
    Sec();
    Ora(0x21);
    Ldx(0xD8);
    if (Z()) goto CODE_27B60A;
    And(0xCF);
    Ora(0x10);
CODE_27B60A:
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    And(0x80);
    if (Z()) goto CODE_27B622;
    Lda(OAMBuffer::Tile(0) + y);
    Pha();
    Lda(OAMBuffer::Tile(1) + y);
    Sta(OAMBuffer::Tile(0) + y);
    Pla();
    Sta(OAMBuffer::Tile(1) + y);
CODE_27B622:
    Phy();
    Ldx(0x9B);
    Lda(Ram::Level_FireSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_FireSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Clc();
    AdcM(0xDA);
    Sta(0xDC);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xDD);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Ply();
    CODE_27B693(); return;
}

// CODE_27B64B ($27B64B; line 68429): the fireball's tiles.
void LevelEngine::CODE_27B64B() {
    Lda(Ram::Level_Player_BehindLayer1Timer);
    Sta(0xD8);
    Stz(0xD9);
    Rep(0x30);
    Ldy(0xC6 + x);
    Lda(0x0565);
    Lsr();
    Lsr();
    And(0x0003);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C6EC + x);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Lda(0x02);
    EorM(kDATA_21C6F0 + x);
    Clc();
    Ora(0x20);
    Ldx(0xD8);
    if (Z()) goto CODE_27B67B;
    And(0xCF);
    Ora(0x10);
CODE_27B67B:
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    And(0x80);
    if (Z()) { CODE_27B693(); return; }
    Lda(OAMBuffer::Tile(0) + y);
    Pha();
    Lda(OAMBuffer::Tile(1) + y);
    Sta(OAMBuffer::Tile(0) + y);
    Pla();
    Sta(OAMBuffer::Tile(1) + y);
    CODE_27B693();
}

// CODE_27B693 ($27B693; line 68464): fireball X: the tiles, then the sprites.
void LevelEngine::CODE_27B693() {
    Sep(0x10);
    Ldx(0x9B);
    Lda(0x9C);
    if (!Z()) { CODE_27B6AD(); return; }
    Lda(Ram::Level_FireSpr_CurrentState + x);
    Cmp(0x02);
    if (Z()) goto CODE_27B6A5;
    CODE_27B6AE();
CODE_27B6A5:
    CODE_27B890(); return;
}

// CODE_27B6A8 ($27B6A8; line 68476): fireball X bursts.
void LevelEngine::CODE_27B6A8() {
    LdaImm(0x03);
    Sta(Ram::Level_FireSpr_CurrentState + x);
    CODE_27B6AD();
}

// CODE_27B6AD ($27B6AD; line 68479): RTS.
void LevelEngine::CODE_27B6AD() {

}

// CODE_27B6AE ($27B6AE; line 68482): fireball X against the level.
void LevelEngine::CODE_27B6AE() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_27B6EB;
    Lda(0x0C);
    Clc();
    AdcM(0x0543);
    Sta(0x05);
    And(0xF0);
    Sta(0x02);
    Lda(0x0542);
    Adc(0x20);
    Sta(0x01);
    Sta(0xD9);
    Clc();
    Adc(0x20);
    Sta(0xDC);
    Lda(Ram::Level_FireSpr_XPosLo + x);
    Adc(0x04);
    Sta(0x0D);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Sta(0x00);
    Sta(0xD8);
    Sta(0xDB);
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0xDA);
    Sta(0xDD);
    LdyImm(0x00);
    CODE_27B759(); return;
CODE_27B6EB:
    Lda(0x058B);
    if (Z()) goto CODE_27B702;
    Lda(0x0C);
    Cmp(0xA0);
    if (!C()) goto CODE_27B704;
    Sbc(0x10);
    Sta(0x05);
    And(0xF0);
    Sta(0x02);
    LdaImm(0x01);
    goto CODE_27B713;
CODE_27B702:
    Lda(0x0C);
CODE_27B704:
    Clc();
    AdcM(0x0543);
    Sta(0x05);
    And(0xF0);
    Sta(0x02);
    Lda(0x0542);
    Adc(0x00);
CODE_27B713:
    Sta(0x03);
    if (Z()) goto CODE_27B724;
    Cmp(0x02);
    if (C()) goto CODE_27B721;
    Lda(0x02);
    Cmp(0xB0);
    if (!C()) goto CODE_27B724;
CODE_27B721:
    CODE_27B7A0(); return;
CODE_27B724:
    Lda(Ram::Level_FireSpr_XPosLo + x);
    Sta(0x04);
    Phx();
    Lda(Ram::Level_FireSpr_XPosHi + x);
    Sta(0x06);
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Sta(0xD8);
    Sta(0xDB);
    Lda(0x03);
    And(0x01);
    Clc();
    AdcM(kDATA_218200 + 1 + x);
    Sta(0xD9);
    Clc();
    Adc(0x20);
    Sta(0xDC);
    Plx();
    Lda(0x04);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Tay();
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0xDA);
    Sta(0xDD);
    CODE_27B759();
}

// CODE_27B759 ($27B759; line 68579): the Map16 tile at [$D8],y.
void LevelEngine::CODE_27B759() {
    LdaLongY(0xDB);
    if (Z()) goto CODE_27B775;
    LdaLongY(0xD8);
    Tay();
    Phx();
    Lda(Ram::Global_TilesetFromHeader);
    Asl();
    Tax();
    Lda(kDATA_21AB57 + x);
    Sta(0xDB);
    Lda(kDATA_21AB57 + 1 + x);
    Sta(0xDC);
    LdaIndY(0xDB);
    Plx();
    goto CODE_27B777;
CODE_27B775:
    LdaLongY(0xD8);
CODE_27B777:
    SMB3_ModifyMap16IDForPSwitchAffectedBlocks_Main();
    Pha();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Tay();
    Sty(0x01);
    Pla();
    Sta(0x00);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (!C()) { CODE_27B7A0(); return; }
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    if (!C()) { CODE_27B7E8(); return; }
    Ldy(0x0560);
    Cpy(0x0B);
    if (!Z()) { CODE_27B7AF(); return; }
    Cmp(0x56);
    if (!Z()) { CODE_27B7A6(); return; }
    LdaImm(0x10);
    if (!Z()) { CODE_27B7AC(); return; }
    CODE_27B7A0();
}

// CODE_27B7A0 ($27B7A0; line 68621): no ground: clear the bounce count.
void LevelEngine::CODE_27B7A0() {
    LdaImm(0x00);
    Sta(0x1CEB + x);
}

// CODE_27B7A6 ($27B7A6; line 68626): tile $55 (tileset $0B).
void LevelEngine::CODE_27B7A6() {
    Cmp(0x55);
    if (!Z()) { CODE_27B7AF(); return; }
    LdaImm(0x11);
    CODE_27B7AC();
}

// CODE_27B7AC ($27B7AC; line 68630): CODE_27B7F6 with A.
void LevelEngine::CODE_27B7AC() {
    CODE_27B7F6();
    CODE_27B7AF();
}

// CODE_27B7AF ($27B7AF; line 68632): the ground: bounce, twice at most.
void LevelEngine::CODE_27B7AF() {
    Lda(0x00);
    Ldy(0x0563);
    if (Z()) goto CODE_27B7C2;
    Cmp(0x37);
    if (Z()) { CODE_27B7DD(); return; }
    Cmp(0xAB);
    if (Z()) { CODE_27B7DD(); return; }
    Cmp(0xF9);
    if (Z()) { CODE_27B7DD(); return; }
CODE_27B7C2:
    IncM(0x1CEB + x);
    Lda(0x1CEB + x);
    Cmp(0x02);
    if (!Z()) goto CODE_27B7CF;
    CODE_27B884(); return;
CODE_27B7CF:
    Lda(Ram::Level_FireSpr_YPosLo + x);
    Sec();
    Sbc(0x02);
    Sta(Ram::Level_FireSpr_YPosLo + x);
    if (C()) { CODE_27B7DD(); return; }
    DecM(Ram::Level_FireSpr_YPosHi + x);
    CODE_27B7DD();
}

// CODE_27B7DD ($27B7DD; line 68656): bounce.
void LevelEngine::CODE_27B7DD() {
    LdaImm(0xFD);
    CODE_27B7DF();
}

// CODE_27B7DF ($27B7DF; line 68658): Y speed A.
void LevelEngine::CODE_27B7DF() {
    Sta(Ram::Level_FireSpr_YSpeed + x);
    LdaImm(0x03);
    Sta(0x1CED + x);
}

// CODE_27B7E8 ($27B7E8; line 68664): a wall tile.
void LevelEngine::CODE_27B7E8() {
    Lda(0x0563);
    if (!Z()) { CODE_27B827(); return; }
    Lda(0x05);
    And(0x0F);
    Cmp(0x05);
    if (!C()) { CODE_27B7DD(); return; }
}

// CODE_27B7F6 ($27B7F6; line 68673): the fireball changes the block: CODE_279545 and a minor
// extended sprite.
void LevelEngine::CODE_27B7F6() {
    Sta(0x0564);
    CODE_279545();
    LdaImm(0x01);
    Sta(Ram::Level_MExtSpr_SpriteID);
    Lda(0x02);
    Sta(0x052B);
    SbcM(0x0543);
    Sta(Ram::Level_MExtSpr_YPosLo);
    Lda(0x03);
    Sta(0x052A);
    Lda(0x04);
    And(0xF0);
    Sta(0x0529);
    SbcM(0x0210);
    Sta(Ram::Level_MExtSpr_XPosLo);
    Lda(0x06);
    Sta(0x0528);
    CODE_27B6A8(); return;
}

// CODE_27B827 ($27B827; line 68693): a slope.
void LevelEngine::CODE_27B827() {
    Lda(0x05);
    And(0x0F);
    Sta(0x05);
    Lda(0x04);
    And(0x0F);
    Sta(0x04);
    Ldy(0x01);
    Tya();
    Asl();
    Tax();
    Lda(kDATA_21AAD0 + x);
    Sta(0x02);
    Lda(kDATA_21AAD0 + 1 + x);
    Sta(0x03);
    Ldy(0x01);
    Ldx(0x9B);
    Lda(0x00);
    Sec();
    SbcM(Ram::Global_Map16FloorTileAttributeTable + y);
    Tay();
    LdaIndY(0x02);
    Tay();
    Lda(kDATA_21AD70 + y);
    Cmp(0x80);
    if (Z()) { CODE_27B884(); return; }
    Sta(0x06);
    Tya();
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(0x04);
    Tay();
    Lda(kDATA_21AC0B + y);
    And(0x0F);
    Sta(0x01);
    Lda(0x05);
    Cmp(0x0C);
    if (C()) goto CODE_27B873;
    CmpM(0x01);
    if (!C()) { CODE_27B88F(); return; }
CODE_27B873:
    Lda(0x06);
    if (Z()) { CODE_27B88C(); return; }
    LdyImm(0xFB);
    EorM(Ram::Level_FireSpr_XSpeed + x);
    if (N()) goto CODE_27B880;
    LdyImm(0xFE);
CODE_27B880:
    Tya();
    CODE_27B7DF(); return;
}

// CODE_27B884 ($27B884; line 68747): the burst, with its sound.
void LevelEngine::CODE_27B884() {
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
    CODE_27B6A8(); return;
}

// CODE_27B88C ($27B88C; line 68752): bounce.
void LevelEngine::CODE_27B88C() {
    CODE_27B7DD(); return;
}

// CODE_27B88F ($27B88F; line 68755): RTS.
void LevelEngine::CODE_27B88F() {

}

// CODE_27B890 ($27B890; line 68758): fireball X against the five sprites.
void LevelEngine::CODE_27B890() {
    LdyImm(0x04);
CODE_27B892:
    Lda(Ram::Level_NorSpr_XOffscreenFlag + y);
    OraM(Ram::Level_NorSpr_YOffscreenFlag + y);
    if (!Z()) goto CODE_27B8B1;
    Ldx(Ram::Level_NorSpr_CurrentStatus + y);
    Lda(kDATA_21B033 + x);
    if (!Z()) goto CODE_27B8B1;
    Ldx(Ram::Level_NorSpr_SpriteID + y);
    Lda(kDATA_21AE78 + x);
    Sta(0x00);
    And(0x20);
    if (!Z()) goto CODE_27B8B1;
    CODE_27B8B9();
CODE_27B8B1:
    Dey();
    if (!N()) goto CODE_27B892;
    Ldx(0x9B);
    CODE_27B8B6();
}

// CODE_27B8B6 ($27B8B6; line 68777): SEP #$20 / RTS.
void LevelEngine::CODE_27B8B6() {
    Sep(0x20);
}

// CODE_27B8B9 ($27B8B9; line 68781): fireball X against sprite Y.
void LevelEngine::CODE_27B8B9() {
    Lda(0x00);
    And(0x0F);
    Tax();
    Stx(0x01);
    Lda(kDATA_21C6FD + x);
    Sta(0xDA);
    Stz(0xDB);
    Lda(kDATA_21C70D + x);
    Sta(0xDC);
    Stz(0xDD);
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_YPosLo + y);
    Sta(0xD8);
    Lda(Ram::Level_NorSpr_YPosHi + y);
    Sta(0xD9);
    Lda(Ram::Level_FireSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_FireSpr_YPosLo + x);
    Rep(0x20);
    Clc();
    Adc(0x000E);
    Sec();
    SbcM(0xD8);
    CmpM(0xDA);
    if (C()) { CODE_27B8B6(); return; }
    Sep(0x20);
    Lda(Ram::Level_NorSpr_XPosLo + y);
    Sta(0xD8);
    Lda(Ram::Level_NorSpr_XPosHi + y);
    Sta(0xD9);
    Lda(Ram::Level_FireSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_FireSpr_XPosLo + x);
    Rep(0x20);
    Clc();
    Adc(0x0008);
    Sec();
    SbcM(0xD8);
    CmpM(0xDC);
    if (C()) { CODE_27B8B6(); return; }
    Sep(0x20);
    Lda(Ram::Level_FireSpr_CurrentState + x);
    Cmp(0x02);
    if (Z()) goto CODE_27B91C;
    CODE_27B6A8();
    goto CODE_27B922;
CODE_27B91C:
    Lda(0x00);
    if (N()) goto CODE_27B95A;
    if (!N()) goto CODE_27B928;
CODE_27B922:
    Lda(0x00);
    And(0x40);
    if (!Z()) goto CODE_27B95B;
CODE_27B928:
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Level_NorSpr_FireballHPCounter + y);
    if (Z()) goto CODE_27B939;
    Sec();
    Sbc(0x01);
    Sta(Ram::Level_NorSpr_FireballHPCounter + y);
    return;
CODE_27B939:
    LdaImm(0xCC);
    Sta(Ram::Level_NorSpr_YSpeed + y);
    Lda(Ram::Level_FireSpr_XSpeed + x);
    Asl();
    LdaImm(0x0C);
    if (!C()) goto CODE_27B948;
    LdaImm(0xF4);
CODE_27B948:
    Sta(Ram::Level_NorSpr_XSpeed + y);
    Tya();
    Tax();
    LdaImm(0x05);
    CODE_278A94();
    Ldx(0x9B);
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
CODE_27B95A:
    return;
CODE_27B95B:
    CODE_27B884(); return;
}

// CODE_27B95E ($27B95E; line 68873): fireball X's burst.
void LevelEngine::CODE_27B95E() {
    Ldy(0x9C);
    if (!Z()) goto CODE_27B974;
    IncM(Ram::Level_FireSpr_CurrentState + x);
    Lda(Ram::Level_FireSpr_CurrentState + x);
    Cmp(0x10);
    if (!Z()) goto CODE_27B974;
CODE_27B96C:
    Sep(0x30);
    LdaImm(0x00);
    Sta(Ram::Level_FireSpr_CurrentState + x);
    return;
CODE_27B974:
    CODE_27A19E();
    Lda(Ram::Level_FireSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_FireSpr_XPosLo + x);
    Rep(0x30);
    Sbc(0x0004);  // no SEC first: the carry CODE_27A19E left (retail)
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Clc();
    Adc(0x0008);
    Sta(0xDA);
    Sep(0x20);
    Ldy(0xC6 + x);
    Lda(0xD8);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(2) + y);
    Lda(0xDA);
    Sta(OAMBuffer::XDisp(1) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    Lda(Ram::Level_FireSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_FireSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Cmp(0x00D0);
    if (C()) goto CODE_27B96C;
    Sep(0x20);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(3) + y);
    Rep(0x20);
    Lda(Ram::Level_FireSpr_CurrentState + x);
    And(0x00FF);
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Lda(kDATA_21C71D + x);
    Sta(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(3) + y);
    Ina();
    Sta(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(1) + y);
    LdaImm(0x22);
    Sta(0xDC);
    Lda(Ram::Level_Player_BehindLayer1Timer);
    if (Z()) goto CODE_27B9F1;
    LdaImm(0x12);
    Sta(0xDC);
CODE_27B9F1:
    Lda(0xDC);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(2) + y);
    Ora(0xC0);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Lda(0xDB);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Sep(0x10);
    Ldx(0x9B);
    CODE_27BA21();
}

// CODE_27BA21 ($27BA21; line 68964): RTS.
void LevelEngine::CODE_27BA21() {

}

// CODE_27BA22 ($27BA22; line 68969): the swimming player's bubbles and the flight's stomp count.
void LevelEngine::CODE_27BA22() {
    Ldy(Ram::Level_Player_FlightTimer);
    Iny();
    if (!Z()) goto CODE_27BA2B;
    Sty(Ram::Level_ConsecutiveEnemiesStompedCounter);
CODE_27BA2B:
    Ldy(0x9C);
    if (!Z()) { CODE_27BA21(); return; }
    Lda(Ram::Level_Player_IsSwimmingFlag);
    if (Z()) { CODE_27BA21(); return; }
    Sty(Ram::Level_ConsecutiveEnemiesStompedCounter);
    Cmp(0x01);
    if (!Z()) goto CODE_27BA3E;
    CODE_27BAE7(); return;
CODE_27BA3E:
    Lda(Ram::Level_Player_YSpeed);
    Cmp(0x3C);
    if (!N()) goto CODE_27BA4D;
    IncM(Ram::Level_Player_YSpeed);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) goto CODE_27BA4D;
    IncM(Ram::Level_Player_YSpeed);
CODE_27BA4D:
    LdxImm(0x00);
    CODE_27A19E();
    if (Z()) { CODE_27BA21(); return; }
    Lda(0x0583);
    if (!Z()) { CODE_27BA21(); return; }
    Rep(0x10);
    Ldy(0xC6 + x);
    LdaImm(0x46);
    Sta(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(1) + y);
    Ina();
    Sta(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(3) + y);
    Sep(0x10);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    And(0x03);
    Clc();
    Adc(0x05);
    Ldx(Ram::Level_Player_DuckingFlag);
    if (!Z()) goto CODE_27BA81;
    Ldx(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_27BA84;
CODE_27BA81:
    Clc();
    Adc(0x0A);
CODE_27BA84:
    Sta(0x00);
    Ldx(0x9B);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Ram::Level_Player_OnScreenYPos);
    Clc();
    AdcM(0x00);
    Sec();
    Sbc(0x0A);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(3) + y);
    Lda(Ram::Level_Player_OnScreenXPos);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(2) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Sep(0x10);
    LdaImm(0x80);
    Sta(0xDC);
    Lda(Ram::Level_Player_OnScreenXPos);
    Sta(0xD8);
    Stz(0xD9);
    Lda(Ram::Level_Player_OnScreenXPos);
    Sta(0xDA);
    Stz(0xDB);
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    Sec();
    Sbc(0x02);
    CODE_27BE00();
}

// CODE_27BAE7 ($27BAE7; line 69070): blow a breath bubble now and then.
void LevelEngine::CODE_27BAE7() {
    LdyImm(0x7F);
    Lda(Ram::Global_ControllerHold1);
    And(0x83);  // (!Joypad_DPadL>>8)|(!Joypad_DPadR>>8)|!Joypad_A|...
    if (Z()) goto CODE_27BAF1;
    LdyImm(0x3F);
CODE_27BAF1:
    Tya();
    AndM(Ram::Global_FrameCounter);
    if (!Z()) goto CODE_27BB02;
    LdxImm(0x02);
CODE_27BAF8:
    Stx(0x9B);
    Lda(Ram::Level_BreathSpr_MovementTimer + x);
    if (Z()) goto CODE_27BB03;
    Dex();
    if (!N()) goto CODE_27BAF8;
CODE_27BB02:
    return;
CODE_27BB03:
    Lda(Ram::Global_RandomByte02);
    Ora(0x10);
    Sta(Ram::Level_BreathSpr_MovementTimer + x);
    LdyImm(0x00);
    Lda(Ram::Level_Player_CurrentPose);
    Cmp(0x12);
    if (!C()) goto CODE_27BB2B;
    LdyImm(0x03);
    Cmp(0x15);
    if (!C()) goto CODE_27BB2B;
    LdyImm(0x00);
    Cmp(0x1F);
    if (!C()) goto CODE_27BB2B;
    Iny();
    Cmp(0x23);
    if (!C()) goto CODE_27BB2B;
    Iny();
    Cmp(0x27);
    if (!C()) goto CODE_27BB2B;
    LdyImm(0x00);
CODE_27BB2B:
    Tya();
    Asl();
    Tay();
    Bit(0xBD);
    if (!V()) goto CODE_27BB33;
    Iny();
CODE_27BB33:
    LdaImm(0x00);
    Ldx(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_27BB3B;
    LdaImm(0x08);
CODE_27BB3B:
    Ldx(0x9B);
    Clc();
    AdcM(Ram::Level_Player_YPosLo);
    AdcM(kDATA_21C721 + y);
    Sta(Ram::Level_BreathSpr_YPosLo + x);
    Lda(Ram::Level_Player_YPosHi);
    Adc(0x00);
    Sta(Ram::Level_BreathSpr_YPosHi + x);
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    AdcM(kDATA_21C729 + y);
    Sta(Ram::Level_BreathSpr_XPosLo + x);
    Lda(Ram::Level_Player_XPosHi);
    Adc(0x00);
    Sta(Ram::Level_BreathSpr_XPosHi + x);
}

// SMB3_ProcessBreathSprites_Main ($27BB5E; line 69146): the breath bubbles.
void LevelEngine::SMB3_ProcessBreathSprites_Main() {
    LdxImm(0x03);
CODE_27BB60:
    Stx(0x9B);
    Lda(Ram::Level_BreathSpr_MovementTimer + x);
    if (Z()) goto CODE_27BB6A;
    CODE_27BB6E();
CODE_27BB6A:
    Dex();
    if (!N()) goto CODE_27BB60;
}

// CODE_27BB6E ($27BB6E; line 69159): breath bubble X: rise.
void LevelEngine::CODE_27BB6E() {
    Lda(0x9C);
    if (Z()) goto CODE_27BB75;
    CODE_27BB90(); return;
CODE_27BB75:
    IncM(Ram::Level_BreathSpr_MovementTimer + x);
    Lda(Ram::Level_BreathSpr_MovementTimer + x);
    Ora(0x80);
    Sta(Ram::Level_BreathSpr_MovementTimer + x);
    And(0x30);
    if (Z()) { CODE_27BB90(); return; }
    DecM(Ram::Level_BreathSpr_YPosLo + x);
    Ldy(Ram::Level_BreathSpr_YPosLo + x);
    Iny();
    if (!Z()) { CODE_27BB90(); return; }
    DecM(Ram::Level_BreathSpr_YPosHi + x);
    CODE_27BB90();
}

// CODE_27BB90 ($27BB90; line 69176): breath bubble X: out of the water ends it; draw it.
void LevelEngine::CODE_27BB90() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_27BBB5;
    Lda(Ram::Level_BreathSpr_YPosLo + x);
    Clc();
    Adc(0x0A);
    And(0xF0);
    Sta(0x02);
    Lda(Ram::Level_BreathSpr_YPosHi + x);
    Adc(0x60);
    Sta(0x01);
    Lda(Ram::Level_BreathSpr_XPosLo + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Sta(0x00);
    LdyImm(0x00);
    if (Z()) goto CODE_27BBF5;
CODE_27BBB5:
    Lda(Ram::Level_BreathSpr_YPosLo + x);
    Clc();
    Adc(0x02);
    And(0xF0);
    Sta(0x02);
    Lda(Ram::Level_BreathSpr_YPosHi + x);
    Adc(0x00);
    Pha();
    Lda(Ram::Level_BreathSpr_XPosLo + x);
    Sta(0x04);
    Pla();
    Sta(0x01);
    Phx();
    Lda(Ram::Level_BreathSpr_XPosHi + x);
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Sta(0x00);
    Sta(0xD8);
    Lda(0x01);
    And(0x01);
    Clc();
    AdcM(kDATA_218200 + 1 + x);
    Sta(0x01);
    Clc();
    Adc(0x20);
    Sta(0xD9);
    Plx();
    Lda(0x04);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Tay();
CODE_27BBF5:
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0x02);
    Sta(0xDA);
    LdaLongY(0xD8);
    if (Z()) goto CODE_27BC17;
    Phx();
    Lda(Ram::Global_TilesetFromHeader);
    Asl();
    Tax();
    Lda(kDATA_21AB57 + x);
    Sta(0xD8);
    Lda(kDATA_21AB57 + 1 + x);
    Sta(0xD9);
    LdaLongY(0x00);
    Tay();
    LdaIndY(0xD8);
    Plx();
    goto CODE_27BC19;
CODE_27BC17:
    LdaLongY(0x00);
CODE_27BC19:
    Pha();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Sta(0x00);
    Pla();
    Sta(0x01);
    Ldy(0x00);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (C()) goto CODE_27BC45;
    Lda(0x0560);
    Asl();
    Asl();
    Clc();
    AdcM(0x00);
    Tay();
    Lda(0x01);
    Cmp(0xE0);
    if (Z()) goto CODE_27BC45;
    Cmp(0xE1);
    if (Z()) goto CODE_27BC45;
    Lda(kDATA_21AD84 + y);
    CmpM(0x01);
    if (!C()) goto CODE_27BC4D;
CODE_27BC45:
    Sep(0x20);
    LdaImm(0x00);
    Sta(Ram::Level_BreathSpr_MovementTimer + x);
    return;
CODE_27BC4D:
    Stz(0x01);
    Lda(0x0565);
    And(0x0C);
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21C731 + y);
    Sta(0x00);
    Cmp(0x80);
    if (!C()) goto CODE_27BC62;
    DecM(0x01);
CODE_27BC62:
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    AdcM(0x9B);
    Tay();
    Lda(kDATA_21C735 + y);
    if (N()) goto CODE_27BCD6;
    Tay();
    Lda(OAMBuffer::YDisp(0) + y);
    Cmp(0xF0);
    if (!Z()) goto CODE_27BCD6;
    Lda(0x0543);
    Sta(0xD8);
    Lda(0x0542);
    Sta(0xD9);
    Lda(Ram::Level_BreathSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_BreathSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0xD8);
    Cmp(0x00C8);
    if (C()) goto CODE_27BC45;
    Sep(0x20);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Lda(Ram::Level_BreathSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_BreathSpr_XPosLo + x);
    Rep(0x20);
    Clc();
    AdcM(0x00);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Sep(0x20);
    Cmp(0xF8);
    if (C()) goto CODE_27BC45;
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    LdaImm(0xC6);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    LdaImm(0x23);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
CODE_27BCD6:;
}

// SMB3_ProcessSplashSprites_Main ($27BCD7; line 69359): the splashes.
void LevelEngine::SMB3_ProcessSplashSprites_Main() {
    LdxImm(0x02);
CODE_27BCD9:
    Stx(0x9B);
    Lda(Ram::Level_SplashSpr_DespawnTimer + x);
    if (Z()) goto CODE_27BCFE;
    Lda(0x9C);
    if (!Z()) goto CODE_27BCFB;
    IncM(Ram::Level_SplashSpr_DespawnTimer + x);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) goto CODE_27BCEF;
    IncM(Ram::Level_SplashSpr_DespawnTimer + x);
CODE_27BCEF:
    Lda(Ram::Level_SplashSpr_DespawnTimer + x);
    Cmp(0x30);
    if (!C()) goto CODE_27BCFB;
    CODE_27BD02();
    if (Z()) goto CODE_27BCFE;
CODE_27BCFB:
    CODE_27BD0A();
CODE_27BCFE:
    Dex();
    if (!N()) goto CODE_27BCD9;
}

// CODE_27BD02 ($27BD02; line 69386): end splash X.
void LevelEngine::CODE_27BD02() {
    Sep(0x30);
    LdaImm(0x00);
    Sta(Ram::Level_SplashSpr_DespawnTimer + x);
    CODE_27BD09();
}

// CODE_27BD09 ($27BD09; line 69390): RTS.
void LevelEngine::CODE_27BD09() {

}

// CODE_27BD0A ($27BD0A; line 69393): draw splash X.
void LevelEngine::CODE_27BD0A() {
    Lda(0x0216);
    Sta(0x02A7);
    Lda(0x0217);
    Sta(0x02A8);
    LdyImm(0x01);
    CODE_27DEFA();
    if (C()) goto CODE_27BD26;
    LdaImm(0xEF);
    Sta(0x02A7);
    Stz(0x02A8);
CODE_27BD26:
    CODE_27A19E();
    if (Z()) { CODE_27BD09(); return; }
    Lda(0xEF + x);
    Xba();
    Lda(Ram::Level_SplashSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Cmp(0xFFF0);
    if (C()) goto CODE_27BD42;
    Cmp(0x0100);
    if (C()) { CODE_27BD02(); return; }
CODE_27BD42:
    Sta(0xD8);
    Pha();
    Php();
    Adc(0x0008);
    Sta(0xDA);
    Plp();
    Pla();
    Sep(0x20);
    Ldy(0xC6 + x);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Adc(0x08);
    Sta(OAMBuffer::XDisp(2) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    Lda(Ram::Level_SplashSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_SplashSpr_YPosLo + x);
    Rep(0x20);
    Sta(0xDC);
    Lda(Ram::Level_SplashSpr_Table7E1F99 + x);
    And(0x00FF);
    Php();
    Lda(0xDC);
    Plp();
    if (!Z()) goto CODE_27BD7A;
    Sec();
    SbcM(0x02A7);
CODE_27BD7A:
    Cmp(0x00AE);
    if (C()) { CODE_27BD02(); return; }
    Sep(0x20);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(2) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    Sta(OAMBuffer::YDisp(3) + y);
    Rep(0x20);
    Lda(Ram::Level_SplashSpr_DespawnTimer + x);
    And(0x00FF);
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Sta(0x00);
    Lda(kDATA_21C73C + x);
    Sta(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(2) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Sta(OAMBuffer::Tile(3) + y);
    LdxImm(0x0000);
    And(0xC0);
    Cmp(0xC0);
    if (!Z()) goto CODE_27BDBC;
    LdxImm(0x0001);
CODE_27BDBC:
    Txa();
    Sta(0xDC);
    Ora(0x22);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Ora(0x62);
    Sta(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Sep(0x10);
    Ldx(0x9B);
    Lda(0x00);
    Cmp(0x03);
    if (C()) goto CODE_27BDDC;
    CODE_27BE5E(); return;
CODE_27BDDC:
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    OraM(0x9C);
    if (!Z()) goto CODE_27BDF5;
    Lda(Ram::Level_SplashSpr_YPosLo + x);
    Clc();
    Adc(0x01);
    Sta(Ram::Level_SplashSpr_YPosLo + x);
    Lda(Ram::Level_SplashSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_SplashSpr_YPosHi + x);
CODE_27BDF5:
    Lda(Ram::Level_SplashSpr_DespawnTimer + x);
    Sec();
    Sbc(0x18);
    Lsr();
    Lsr();
    Lsr();
    And(0x03);
    CODE_27BE00();
}

// CODE_27BE00 ($27BE00; line 69511): spread the splash's halves by A.
void LevelEngine::CODE_27BE00() {
    Sta(0x00);
    Stz(0x01);
    Rep(0x30);
    Lda(0xD8);
    Sec();
    SbcM(0x00);
    Sta(0xD8);
    Lda(0xDA);
    Clc();
    AdcM(0x00);
    Sta(0xDA);
    Sep(0x20);
    Ldy(0xC6 + x);
    Lda(OAMBuffer::XDisp(0) + y);
    Sec();
    SbcM(0x00);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Lda(OAMBuffer::XDisp(2) + y);
    Clc();
    AdcM(0x00);
    Sta(OAMBuffer::XDisp(2) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    Lda(0xDC);
    Ora(0x22);
    Sta(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Ora(0x40);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Lda(0x0565);
    And(0x02);
    if (!Z()) { CODE_27BE5E(); return; }
    Lda(0x00);
    Asl();
    OraM(0xDC);
    Ora(0xA0);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Ora(0x40);
    Sta(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(3) + y);
    CODE_27BE5E();
}

// CODE_27BE5E ($27BE5E; line 69554): the splash's tile sizes.
void LevelEngine::CODE_27BE5E() {
    Rep(0x30);
    Lda(0xC6 + x);
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Lda(0xDB);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Sep(0x10);
}

// CODE_27BE7E ($27BE7E; line 69576): the loop's first sprite pass after CODE_278FC1 (JSL'd once a
// frame): the five score popups.
void LevelEngine::CODE_27BE7E() {
    Lda(Ram::Level_ConsecutiveEnemiesStompedCounter);
    Cmp(0x08);
    if (!C()) goto CODE_27BE8A;
    LdaImm(0x08);
    Sta(Ram::Level_ConsecutiveEnemiesStompedCounter);
CODE_27BE8A:
    LdxImm(0x04);
CODE_27BE8C:
    Stx(0x9B);
    Lda(0x079F + x);
    And(0x7F);
    if (Z()) goto CODE_27BEAA;
    Cmp(0x0D);
    if (!C()) goto CODE_27BEA5;
    Lda(0x079F + x);
    And(0x80);
    Ora(0x0D);
    Sta(0x079F + x);
    And(0x7F);
CODE_27BEA5:
    Sta(0x00);
    CODE_27BEAE();
CODE_27BEAA:
    Dex();
    if (!N()) goto CODE_27BE8C;
}

// CODE_27BEAE ($27BEAE; line 69604): score popup X.
void LevelEngine::CODE_27BEAE() {
    Lda(Ram::Level_Player_SizeChangeAnimationTimer);
    OraM(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer);
    OraM(Ram::Level_Player_SmokePuffAnimationTimer);
    if (!Z()) goto CODE_27BEBD;
    Lda(0x9C);
    if (!Z()) { CODE_27BF13(); return; }
CODE_27BEBD:
    Lda(0x07A4 + x);
    if (!Z()) { CODE_27BEC8(); return; }
    CODE_27BEC2();
}

// CODE_27BEC2 ($27BEC2; line 69614): end score popup X.
void LevelEngine::CODE_27BEC2() {
    LdaImm(0x00);
    Sta(0x079F + x);
}

// CODE_27BEC8 ($27BEC8; line 69619): score popup X: give its points once, rise.
void LevelEngine::CODE_27BEC8() {
    DecM(0x07A4 + x);
    Cmp(0x2A);
    if (!Z()) goto CODE_27BEFA;
    Ldy(0x00);
    Lda(Ram::Global_PointsToGiveLo);
    Clc();
    AdcM(kDATA_21C75B + y);
    Sta(Ram::Global_PointsToGiveLo);
    Lda(Ram::Global_PointsToGiveMid);
    AdcM(kDATA_21C768 + y);
    Sta(Ram::Global_PointsToGiveMid);
    Cpy(0x0D);
    if (!Z()) goto CODE_27BEF8;
    LdaImm(Def::Define_SMAS_Sound0063_1up);
    Sta(Ram::Global_SoundCh3);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Level_Player_MariosLives + x);
    if (N()) goto CODE_27BEF8;
    IncM(Ram::Level_Player_MariosLives + x);
CODE_27BEF8:
    Ldx(0x9B);
CODE_27BEFA:
    Lda(0x07A4 + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::Global_FrameCounter);
    AndM(kDATA_21C776 + y);
    if (!Z()) { CODE_27BF13(); return; }
    Lda(0x07A9 + x);
    Cmp(0x04);
    if (!C()) { CODE_27BF13(); return; }
    DecM(0x07A9 + x);
    CODE_27BF13();
}

// CODE_27BF13 ($27BF13; line 69655): score popup X: scroll with the screen and draw.
void LevelEngine::CODE_27BF13() {
    Stz(0xD9);
    Lda(0x0781);
    Sta(0xD8);
    Cmp(0x80);
    if (!C()) goto CODE_27BF20;
    DecM(0xD9);
CODE_27BF20:
    Lda(0x0251 + x);
    Xba();
    Lda(0x07AE + x);
    Rep(0x20);
    Sec();
    SbcM(0xD8);
    Sep(0x20);
    Sta(0x07AE + x);
    Xba();
    Sta(0x0251 + x);
    Lda(0x07AE + x);
    Cmp(0xF8);
    if (C()) { CODE_27BEC2(); return; }
    Lda(0x07A9 + x);
    Sec();
    SbcM(0x0780);
    Sta(0x07A9 + x);
    Cmp(0xF8);
    if (!C()) goto CODE_27BF4D;
    CODE_27BEC2(); return;
CODE_27BF4D:
    CODE_27A19E();
    Stz(0x01);
    Ldx(0x00);
    Lda(kDATA_21C741 + x);
    Ldx(0x9B);
    Cmp(0xFF);
    if (Z()) goto CODE_27BF99;
    Rep(0x10);
    Ldy(0xC6 + x);
    Sta(OAMBuffer::Tile(0) + y);
    CmpM(kDATA_21C74E);
    if (!Z()) goto CODE_27BF6E;
    LdaImm(0x22);
    goto CODE_27BF70;
CODE_27BF6E:
    LdaImm(0x20);
CODE_27BF70:
    Sta(OAMBuffer::Prop(0) + y);
    Lda(0x07A9 + x);
    Sta(OAMBuffer::YDisp(0) + y);
    Lda(0x07AE + x);
    Sta(OAMBuffer::XDisp(0) + y);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0004);
    Sta(0xC6 + x);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x0251 + x);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sep(0x10);
CODE_27BF99:
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x07A9 + x);
    Sta(OAMBuffer::YDisp(0) + y);
    Lda(0x07AE + x);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0) + y);
    Lda(0x0251 + x);
    Adc(0x00);
    Sta(0xD8);
    Ldx(0x00);
    Lda(kDATA_21C74E + x);
    Sta(OAMBuffer::Tile(0) + y);
    LdaImm(0x20);
    Cpx(0x000D);
    if (!Z()) goto CODE_27BFC4;
    Ora(0x02);
CODE_27BFC4:
    Sta(OAMBuffer::Prop(0) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD8);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sep(0x10);
    Ldx(0x9B);
}

// SMB3_ProcessMinorExtendedSprites_Main ($27BFDB; line 69761): the two minor extended sprites.
void LevelEngine::SMB3_ProcessMinorExtendedSprites_Main() {
    LdxImm(0x01);
CODE_27BFDD:
    Stx(0x9B);
    CODE_27BFE6();
    Dex();
    if (!N()) goto CODE_27BFDD;
    CODE_27BFE5();
}

// CODE_27BFE5 ($27BFE5; line 69769): RTS.
void LevelEngine::CODE_27BFE5() {

}

// CODE_27BFE6 ($27BFE6; line 69772): minor extended sprite X: a brick's four pieces (ID 2) or
// a block coin.
void LevelEngine::CODE_27BFE6() {
    Lda(Ram::Level_MExtSpr_SpriteID + x);
    if (Z()) { CODE_27BFE5(); return; }
    Cmp(0x02);
    if (Z()) goto CODE_27BFF2;
    CODE_27C1CC(); return;
CODE_27BFF2:
    Lda(0x9C);
    if (!Z()) goto CODE_27BFFF;
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_27BFFF;
    IncM(Ram::Level_MExtSpr_Table7E1FA5 + x);
CODE_27BFFF:
    Lda(Ram::Level_MExtSpr_Table7E1FB1 + x);
    Sta(0x01);
    Lda(Ram::Level_MExtSpr_YPosLo + x);
    Sta(0x00);
    Rep(0x20);
    Lda(0x0780);
    And(0x00FF);
    Cmp(0x0080);
    if (!C()) goto CODE_27C019;
    Ora(0xFF00);
CODE_27C019:
    Sta(0x02);
    Lda(Ram::Level_MExtSpr_Table7E1FA5 + x);
    And(0x00FF);
    Cmp(0x0080);
    if (!C()) goto CODE_27C029;
    Ora(0xFF00);
CODE_27C029:
    Sta(0xD8);
    Lda(0x9C);
    And(0x00FF);
    if (Z()) goto CODE_27C037;
    LdaImm(0x0000);
    goto CODE_27C039;
CODE_27C037:
    Lda(0xD8);
CODE_27C039:
    Clc();
    AdcM(0x00);
    Sec();
    SbcM(0x02);
    Sta(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x04);
    Sep(0x20);
    Lda(0x00);
    Sta(Ram::Level_MExtSpr_YPosLo + x);
    Lda(0x01);
    Sta(Ram::Level_MExtSpr_Table7E1FB1 + x);
    Lda(0x05);
    if (Z()) goto CODE_27C060;
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    And(0x08);
    if (!Z()) goto CODE_27C06F;
    goto CODE_27C067;
CODE_27C060:
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    And(0x08);
    if (Z()) goto CODE_27C06F;
CODE_27C067:
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    Eor(0x08);
    Sta(Ram::Level_MExtSpr_Table7E1FAE + x);
CODE_27C06F:
    Lda(0x9C);
    if (!Z()) goto CODE_27C076;
    IncM(Ram::Level_MExtSpr_Table7E1FA8 + x);
CODE_27C076:
    Lda(Ram::Level_MExtSpr_Table7E1FAB + x);
    Sta(0x00);
    Lda(Ram::Level_MExtSpr_Table7E00DF + x);
    Sta(0x01);
    Rep(0x20);
    Lda(0x9C);
    And(0x00FF);
    if (Z()) goto CODE_27C08D;
    LdaImm(0x0000);
    goto CODE_27C093;
CODE_27C08D:
    Lda(0xD8);
    Clc();
    Adc(0x0002);
CODE_27C093:
    Clc();
    AdcM(0x00);
    Sec();
    SbcM(0x02);
    Sta(0x00);
    Clc();
    Adc(0x0010);
    Sta(0x04);
    Sep(0x20);
    Lda(0x00);
    Sta(Ram::Level_MExtSpr_Table7E1FAB + x);
    Lda(0x01);
    Sta(Ram::Level_MExtSpr_Table7E00DF + x);
    Lda(0x05);
    if (Z()) goto CODE_27C0B9;
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    And(0x04);
    if (!Z()) goto CODE_27C0C8;
    goto CODE_27C0C0;
CODE_27C0B9:
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    And(0x04);
    if (Z()) goto CODE_27C0C8;
CODE_27C0C0:
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    Eor(0x04);
    Sta(Ram::Level_MExtSpr_Table7E1FAE + x);
CODE_27C0C8:
    Stz(0xDD);
    Lda(0x0781);
    Sta(0xDC);
    if (!N()) goto CODE_27C0D3;
    DecM(0xDD);
CODE_27C0D3:
    Lda(Ram::Level_MExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_MExtSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0xDC);
    Sep(0x20);
    Sta(Ram::Level_MExtSpr_XPosLo + x);
    Xba();
    Sta(Ram::Level_MExtSpr_XPosHi + x);
    CODE_27D78B();
    if (!C()) goto CODE_27C0EE;
    return;
CODE_27C0EE:
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    Sta(0x03);
    Cmp(0x0C);
    if (!C()) goto CODE_27C101;
    Lda(Ram::Level_MExtSpr_Table7E1FB1 + x);
    Cmp(0x01);
    if (!Z()) goto CODE_27C101;
    CODE_27C1C6(); return;
CODE_27C101:
    Lda(0x03);
    And(0x08);
    if (!Z()) goto CODE_27C110;
    Lda(Ram::Level_MExtSpr_YPosLo + x);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
CODE_27C110:
    Lda(0x03);
    And(0x04);
    if (!Z()) goto CODE_27C11F;
    Lda(Ram::Level_MExtSpr_Table7E1FAB + x);
    Sta(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(3) + y);
CODE_27C11F:
    LsrM(0x03);
    if (!C()) goto CODE_27C12B;
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(2) + y);
CODE_27C12B:
    LsrM(0x03);
    if (!C()) goto CODE_27C137;
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(1) + y);
    Sta(OAMBuffer::YDisp(3) + y);
CODE_27C137:
    Stz(0xDD);
    Lda(Ram::Level_MExtSpr_Table7E1FA8 + x);
    Sta(0xDC);
    Lda(Ram::Level_MExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_MExtSpr_XPosLo + x);
    Rep(0x20);
    Clc();
    AdcM(0xDC);
    Clc();
    Adc(0x0008);
    Sta(0xDA);
    Sep(0x20);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(2) + y);
    Lda(0xDB);
    if (Z()) goto CODE_27C164;
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    Ora(0x01);
    Sta(Ram::Level_MExtSpr_Table7E1FAE + x);
CODE_27C164:
    Lda(Ram::Level_MExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_MExtSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0xDC);
    Sta(0xDC);
    Sep(0x20);
    Sta(OAMBuffer::XDisp(1) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    Lda(0xDD);
    if (Z()) goto CODE_27C186;
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    Ora(0x02);
    Sta(Ram::Level_MExtSpr_Table7E1FAE + x);
CODE_27C186:
    Lda(0x0565);
    And(0x06);
    Lsr();
    Lsr();
    Ror();
    Ror();
    Ora(0x20);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(3) + y);
    LdaImm(0x4A);
    Sta(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(1) + y);
    Sta(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(3) + y);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Lda(0xDB);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Lda(0xDD);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Ply();
    CODE_27C1C5();
}

// CODE_27C1C5 ($27C1C5; line 70017): RTS.
void LevelEngine::CODE_27C1C5() {

}

// CODE_27C1C6 ($27C1C6; line 70020): end minor extended sprite X.
void LevelEngine::CODE_27C1C6() {
    LdaImm(0x00);
    Sta(Ram::Level_MExtSpr_SpriteID + x);
}

// CODE_27C1CC ($27C1CC; line 70025): the block coin.
void LevelEngine::CODE_27C1CC() {
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    if (Z()) { CODE_27C1C6(); return; }
    Lda(0x9C);
    if (!Z()) goto CODE_27C1D8;
    DecM(Ram::Level_MExtSpr_Table7E1FAE + x);
CODE_27C1D8:
    Lda(Ram::Level_MExtSpr_YPosLo + x);
    Ldy(0x05FC);
    if (!Z()) goto CODE_27C1E7;
    Sec();
    SbcM(0x0780);
    Sta(Ram::Level_MExtSpr_YPosLo + x);
CODE_27C1E7:
    Cmp(0xD0);
    if (C()) { CODE_27C1C6(); return; }
    Cpy(0x00);
    if (!Z()) goto CODE_27C1F9;
    Lda(Ram::Level_MExtSpr_XPosLo + x);
    Sec();
    SbcM(0x0781);
    Sta(Ram::Level_MExtSpr_XPosLo + x);
CODE_27C1F9:
    Cmp(0xF0);
    if (C()) { CODE_27C1C6(); return; }
    Txa();
    EorM(Ram::Global_FrameCounter);
    And(0x01);
    Tay();
    Lda(kDATA_21C77C + y);
    Tay();
    Lda(OAMBuffer::YDisp(0) + y);
    Cmp(0xF0);
    if (!Z()) { CODE_27C1C5(); return; }
    Lda(Ram::Level_MExtSpr_XPosLo + x);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(2) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(1) + y);
    Sta(OAMBuffer::XDisp(3) + y);
    Lda(Ram::Level_MExtSpr_YPosLo + x);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(3) + y);
    Lda(0x0565);
    Lsr();
    Lsr();
    Lsr();
    Ror();
    And(0x80);
    Sta(0x00);
    LdaImm(0x22);
    OraM(0x00);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(2) + y);
    Eor(0xC0);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Lda(Ram::Level_MExtSpr_Table7E1FAE + x);
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Lda(kDATA_21C836 + x);
    Sta(0xD8);
    Ina();
    Sta(0xD9);
    Lda(OAMBuffer::Prop(0) + y);
    And(0x80);
    if (Z()) goto CODE_27C26F;
    Lda(0xD8);
    Pha();
    Lda(0xD9);
    Sta(0xD8);
    Pla();
    Sta(0xD9);
CODE_27C26F:
    Lda(0xD8);
    Sta(OAMBuffer::Tile(0) + y);
    Sta(OAMBuffer::Tile(3) + y);
    Lda(0xD9);
    Sta(OAMBuffer::Tile(2) + y);
    Sta(OAMBuffer::Tile(1) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Ldx(0x9B);
}

// SMB3_ProcessSpinningCoinSprites_Main ($27C294; line 70127): the four coins out of blocks.
void LevelEngine::SMB3_ProcessSpinningCoinSprites_Main() {
    LdxImm(0x03);
CODE_27C296:
    Stx(0x9B);
    Lda(Ram::CoinSpr_SpriteExitsFlag + x);
    if (Z()) goto CODE_27C2A0;
    CODE_27C2A4();
CODE_27C2A0:
    Dex();
    if (!N()) goto CODE_27C296;
}

// CODE_27C2A4 ($27C2A4; line 70140): coin X: rise and fall, then sparkle.
void LevelEngine::CODE_27C2A4() {
    Lda(0x9C);
    if (!Z()) goto CODE_27C30B;
    Lda(Ram::CoinSpr_YSpeed + x);
    Cmp(0x05);
    if (Z()) goto CODE_27C2E2;
    IncM(Ram::CoinSpr_AnimationFrameCounter + x);
    Lda(Ram::CoinSpr_YPosLo + x);
    Clc();
    AdcM(Ram::CoinSpr_YSpeed + x);
    Sta(Ram::CoinSpr_YPosLo + x);
    Lda(Ram::CoinSpr_AnimationFrameCounter + x);
    And(0x03);
    if (!Z()) goto CODE_27C2E2;
    IncM(Ram::CoinSpr_YSpeed + x);
    Lda(Ram::CoinSpr_YSpeed + x);
    Cmp(0x05);
    if (!Z()) goto CODE_27C2E2;
    Lda(Ram::CoinSpr_YPosLo + x);
    Sta(0x7FC52E + x);
    Stz(Ram::CoinSpr_AnimationFrameCounter + x);
    Lda(Ram::CoinSpr_SpriteExitsFlag + x);
    Pha();
    CODE_27C412();
    Pla();
    Sta(Ram::CoinSpr_SpriteExitsFlag + x);
CODE_27C2E2:
    Lda(0x0781);
    Sta(0xD8);
    Stz(0xD9);
    Cmp(0x80);
    if (!C()) goto CODE_27C2EF;
    DecM(0xD9);
CODE_27C2EF:
    Lda(Ram::CoinSpr_XPosHi + x);
    Xba();
    Lda(Ram::CoinSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0xD8);
    Sep(0x20);
    Sta(Ram::CoinSpr_XPosLo + x);
    Xba();
    Sta(Ram::CoinSpr_XPosHi + x);
    Lda(Ram::CoinSpr_XPosLo + x);
    Cmp(0xF8);
    if (C()) goto CODE_27C327;
CODE_27C30B:
    Lda(Ram::CoinSpr_YSpeed + x);
    Cmp(0x05);
    if (!Z()) goto CODE_27C315;
    CODE_27C39B(); return;
CODE_27C315:
    Lda(0x9C);
    if (Z()) goto CODE_27C32A;
    Lda(Ram::CoinSpr_YPosLo + x);
    Sec();
    SbcM(0x0780);
    Sta(Ram::CoinSpr_YPosLo + x);
    Cmp(0xC5);
    if (!C()) goto CODE_27C32A;
CODE_27C327:
    CODE_27C43C(); return;
CODE_27C32A:
    CODE_27A19E();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(Ram::CoinSpr_YPosLo + x);
    Cmp(0xA8);
    if (!C()) goto CODE_27C33B;
    LdaImm(0xF0);
CODE_27C33B:
    Sta(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    Lda(Ram::CoinSpr_XPosLo + x);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Lda(Ram::CoinSpr_XPosHi + x);
    Sta(0xD8);
    Rep(0x20);
    Lda(Ram::CoinSpr_AnimationFrameCounter + x);
    Lsr();
    Lsr();
    And(0x0003);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C77E + x);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Lda(kDATA_21C782 + x);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD8);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Ply();
    Sep(0x10);
    Ldx(0x9B);
}

// CODE_27C39B ($27C39B; line 70257): coin X's sparkle.
void LevelEngine::CODE_27C39B() {
    Lda(0x9C);
    if (Z()) goto CODE_27C3B2;
    Lda(0x7FC52E + x);
    Sec();
    SbcM(0x0780);
    Sta(0x7FC52E + x);
    Cmp(0xC5);
    if (!C()) goto CODE_27C3B2;
    CODE_27C43C(); return;
CODE_27C3B2:
    CODE_27A19E();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x7FC52E + x);
    Sta(OAMBuffer::YDisp(0) + y);
    Lda(Ram::CoinSpr_XPosHi + x);
    Xba();
    Lda(Ram::CoinSpr_XPosLo + x);
    Rep(0x20);
    Clc();
    Adc(0xFFFC);
    Sep(0x20);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Xba();
    Sta(0xD8);
    Rep(0x20);
    Lda(Ram::CoinSpr_AnimationFrameCounter + x);
    And(0x000F);
    Tax();
    Sep(0x20);
    Lda(kDATA_27C38B + x);
    Sta(OAMBuffer::Tile(0) + y);
    LdaImm(0x21);
    Sta(OAMBuffer::Prop(0) + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD8);
    And(0x01);
    Ora(0x02);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Ply();
    Sep(0x10);
    Ldx(0x9B);
    IncM(Ram::CoinSpr_AnimationFrameCounter + x);
    Lda(Ram::CoinSpr_AnimationFrameCounter + x);
    And(0x0F);
    if (Z()) { CODE_27C43C(); return; }
}

// CODE_27C412 ($27C412; line 70314): coin X gives its score popup.
void LevelEngine::CODE_27C412() {
    CODE_278ADB();
    LdaImm(0x85);
    Sta(0x079F + y);
    LdaImm(0x30);
    Sta(0x07A4 + y);
    Lda(Ram::CoinSpr_YPosLo + x);
    Cmp(0xC0);
    if (!C()) goto CODE_27C428;
    LdaImm(0x05);
CODE_27C428:
    Sta(0x07A9 + y);
    Lda(Ram::CoinSpr_XPosLo + x);
    Sec();
    Sbc(0x04);
    Sta(0x07AE + y);
    Lda(Ram::CoinSpr_XPosHi + x);
    Sbc(0x00);
    Sta(0x0251 + y);
    CODE_27C43C();
}

// CODE_27C43C ($27C43C; line 70333): end coin X.
void LevelEngine::CODE_27C43C() {
    LdaImm(0x00);
    Sta(Ram::CoinSpr_SpriteExitsFlag + x);
}

// CODE_27C442 ($27C442; line 70340): extended sprite X against the level: C set on the ground.
void LevelEngine::CODE_27C442() {
    LdaImm(0x01);
    Sta(0x1A68 + x);
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Clc();
    Adc(0x0C);
    Sta(0x05);
    And(0xF0);
    Sta(0x02);
    Lda(Ram::Level_ExtSpr_YPosHi + x);
    Adc(0x00);
    Pha();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Clc();
    Adc(0x04);
    Sec();
    SbcM(0x0210);
    Clc();
    AdcM(0x0210);
    Sta(0x04);
    Pla();
    Sta(0x01);
    Phx();
    Lda(0x12);
    Adc(0x00);
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Sta(0x00);
    Sta(0xDB);
    Lda(0x01);
    And(0x01);
    Clc();
    AdcM(kDATA_218200 + 1 + x);
    Sta(0x01);
    Clc();
    Adc(0x20);
    Sta(0xDC);
    Plx();
    Lda(0x04);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Tay();
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0x02);
    Sta(0xDD);
    LdaLongY(0xDB);
    if (Z()) goto CODE_27C4B7;
    Phx();
    Lda(Ram::Global_TilesetFromHeader);
    Asl();
    Tax();
    Lda(kDATA_21AB57 + x);
    Sta(0xDB);
    Lda(kDATA_21AB57 + 1 + x);
    Sta(0xDC);
    LdaLongY(0x00);
    Tay();
    LdaIndY(0xDB);
    Plx();
    goto CODE_27C4B9;
CODE_27C4B7:
    LdaLongY(0x00);
CODE_27C4B9:
    Pha();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Tay();
    Sty(0x01);
    Pla();
    Sta(0x00);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (!C()) goto CODE_27C505;
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    if (!C()) goto CODE_27C4F4;
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr0C_FireBroFire);
    if (Z()) goto CODE_27C4D8;
    Sec();
    return;
CODE_27C4D8:
    IncM(0x06C7 + x);
    Lda(0x06C7 + x);
    Cmp(0x02);
    if (!Z()) goto CODE_27C4E5;
    CODE_27C527(); return;
CODE_27C4E5:
    DecM(Ram::Level_ExtSpr_YPosLo + x);
    DecM(Ram::Level_ExtSpr_YPosLo + x);
    DecM(Ram::Level_ExtSpr_YPosLo + x);
CODE_27C4EE:
    LdaImm(0xD4);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
CODE_27C4F3:
    return;
CODE_27C4F4:
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr0C_FireBroFire);
    Clc();
    if (!Z()) goto CODE_27C4F3;
    Lda(0x05);
    And(0x0F);
    Cmp(0x05);
    if (!C()) goto CODE_27C4EE;
    return;
CODE_27C505:
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr14_MiniBlooper);
    Clc();
    if (!Z()) goto CODE_27C521;
    Lda(0x0560);
    Asl();
    Asl();
    Clc();
    AdcM(0x01);
    Tay();
    Lda(kDATA_21AD84 + y);
    CmpM(0x00);
    if (!C()) goto CODE_27C520;
    DecM(0x1A68 + x);
CODE_27C520:
    return;
CODE_27C521:
    LdaImm(0x00);
    Sta(0x06C7 + x);
}

// CODE_27C527 ($27C527; line 70478): the fire bro's fire after two bounces: CODE_27D38D.
void LevelEngine::CODE_27C527() {
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
    // NOP #7
    CODE_27D38D(); return;
}

// SMB3_ProcessExtendedSprites_Main ($27C536; line 70487): the ten extended sprites.
void LevelEngine::SMB3_ProcessExtendedSprites_Main() {
    LdaImm(0x00);
    Sta(Ram::Level_Player_NumberOfClingingMicroGoombas);
    LdxImm(0x09);
CODE_27C53D:
    Stx(0x9B);
    SlotHookCall(1, false);
    CODE_27C546();
    SlotHookCall(1, true);
    Dex();
    if (!N()) goto CODE_27C53D;
    CODE_27C545();
}

// CODE_27C545 ($27C545; line 70499): RTS.
void LevelEngine::CODE_27C545() {

}

// SMB3_ExtSpr00_NoSprite_Main ($27C545; line 70498): RTS (CODE_27C545).
void LevelEngine::SMB3_ExtSpr00_NoSprite_Main() {

}

// CODE_27C546 ($27C546; line 70502): extended sprite X: ride the platform, cull, dispatch.
void LevelEngine::CODE_27C546() {
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    if (Z()) { CODE_27C545(); return; }
    Lda(0x05FE);
    if (Z()) goto CODE_27C56F;
    Lda(0x9C);
    if (!Z()) goto CODE_27C56F;
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Clc();
    AdcM(0x7E3952);
    Sta(Ram::Level_ExtSpr_XPosLo + x);
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Clc();
    AdcM(0x7E3953);
    Sta(Ram::Level_ExtSpr_YPosLo + x);
    if (!C()) goto CODE_27C56F;
    IncM(Ram::Level_ExtSpr_YPosHi + x);
CODE_27C56F:
    Ldy(0x9C);
    if (!Z()) goto CODE_27C57B;
    Ldy(0x06D1 + x);
    if (Z()) goto CODE_27C57B;
    DecM(0x06D1 + x);
CODE_27C57B:
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Cmp(0x00F8);
    if (!C()) goto CODE_27C595;
    Cmp(0xFFF8);
    if (C()) goto CODE_27C595;
    Sep(0x20);
    goto CODE_27C5D1;
CODE_27C595:
    Sep(0x20);
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Clc();
    Adc(0x14);
    Pha();
    Lda(Ram::Level_ExtSpr_YPosHi + x);
    Adc(0x00);
    Sta(0x00);
    Pla();
    CmpM(0x0543);
    Lda(0x00);
    SbcM(0x0542);
    Sta(0x0D);
    if (Z()) goto CODE_27C5D6;
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr0E_Bubble);
    if (Z()) goto CODE_27C5CD;
    Cmp(Def::SpriteID_ExtSpr06_MicroGoomba);
    if (Z()) goto CODE_27C5CD;
    Cmp(Def::SpriteID_ExtSpr10_MagicWand);
    if (Z()) goto CODE_27C5CD;
    Cmp(Def::SpriteID_ExtSpr13_BrickPiece);
    if (Z()) goto CODE_27C5CD;
    Cmp(Def::SpriteID_ExtSpr07_SpikeBall);
    if (Z()) goto CODE_27C5CD;
    Cmp(Def::SpriteID_ExtSpr01_Hammer);
    if (!Z()) goto CODE_27C5D1;
CODE_27C5CD:
    Lda(0x0D);
    if (N()) goto CODE_27C5D6;
CODE_27C5D1:
    Sep(0x20);
    CODE_27D382(); return;
CODE_27C5D6:
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    // JSL SMB3_ExecutePtr_Absolute, DATA_27C5DD: the extended sprite's own
    // routine, by ID (dw, bank $27).
    const uint8_t index = ExecutePtrAbsolute(kDATA_27C5DD);
    switch (index) {
        case 0x00: SMB3_ExtSpr00_NoSprite_Main(); return;
        case 0x01: SMB3_ExtSpr01_Hammer_Main(); return;
        case 0x02: SMB3_ExtSpr02_Boomerang_Main(); return;
        case 0x03: SMB3_ExtSpr03_UnusedProjectile_Main(); return;
        case 0x04: SMB3_ExtSprXX_EnemyFireball_Main(); return; // $04/$05/$0C/$12 share it
        case 0x05: SMB3_ExtSprXX_EnemyFireball_Main(); return;
        case 0x06: SMB3_ExtSpr06_MicroGoomba_Main(); return;
        case 0x07: SMB3_ExtSpr07_SpikeBall_Main(); return;
        case 0x08: SMB3_ExtSpr08_WandBlast_Main(); return;
        case 0x09: SMB3_ExtSpr09_PowerDownSuit_Main(); return;
        case 0x0A: SMB3_ExtSpr0A_ThrownWrench_Main(); return;
        case 0x0B: SMB3_ExtSpr0B_Cannonball_Main(); return;
        case 0x0C: SMB3_ExtSprXX_EnemyFireball_Main(); return;
        case 0x0D: SMB3_ExtSpr0D_SmallStar_Main(); return;
        case 0x0E: SMB3_ExtSpr0E_Bubble_Main(); return;
        case 0x0F: SMB3_ExtSpr0F_LavaLotusFire_Main(); return;
        case 0x10: SMB3_ExtSpr10_MagicWand_Main(); return;
        case 0x11: SMB3_ExtSpr11_SpinningCoin_Main(); return;
        case 0x12: SMB3_ExtSprXX_EnemyFireball_Main(); return;
        case 0x13: SMB3_ExtSpr13_BrickPiece_Main(); return;
        case 0x14: SMB3_ExtSpr14_MiniBlooper_Main(); return;
        case 0x15: SMB3_ExtSpr15_Laser_Main(); return;
        case 0x16: SMB3_ExtSpr16_SmokePuff_Main(); return;
        case 0x17: SMB3_ExtSpr17_PodobooFire_Main(); return;
        case 0x18: SMB3_ExtSpr18_LavaSplash_Main(); return;
        default: DispatchOverrun("DATA_27C5DD", index);
    }
}

// SMB3_ExtSpr15_Laser_Main ($27C60F; line 124165): the laser.
void LevelEngine::SMB3_ExtSpr15_Laser_Main() {
    SMB3_ExtSpr15_Laser_CODE_27C67F();
    Lda(0x9C);
    if (!Z()) goto CODE_27C65A;
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_ExtSpr_YPosLo + x);
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    Sbc(0x0008);
    Sep(0x20);
    Sta(Ram::Level_ExtSpr_XPosLo + x);
    Xba();
    Sta(Ram::Level_ExtSpr_XPosHi + x);
    CODE_27C442();
    if (!C()) goto CODE_27C65A;
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    And(0xF0);
    Clc();
    Adc(0x05);
    Sta(Ram::Level_ExtSpr_YPosLo + x);
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    And(0xF0);
    Adc(0x0B);
    Sta(Ram::Level_ExtSpr_XPosLo + x);
    CODE_27D382();
    LdyImm(0x01);
CODE_27C652:
    Lda(Ram::Level_MExtSpr_SpriteID + y);
    if (Z()) goto CODE_27C65B;
    Dey();
    if (!N()) goto CODE_27C652;
CODE_27C65A:
    return;
CODE_27C65B:
    LdaImm(0x01);
    Sta(Ram::Level_MExtSpr_SpriteID + y);
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Sec();
    Sbc(0x08);
    Sec();
    SbcM(0x0210);
    Sta(Ram::Level_MExtSpr_XPosLo + y);
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Clc();
    Adc(0x04);
    SbcM(0x0543);
    Sta(Ram::Level_MExtSpr_YPosLo + y);
    LdaImm(0x17);
    Sta(Ram::Level_MExtSpr_Table7E1FAE + y);
}

// SMB3_ExtSpr15_Laser_CODE_27C67F ($27C67F; line 124222): draw the laser.
void LevelEngine::SMB3_ExtSpr15_Laser_CODE_27C67F() {
    CODE_27D72B();
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Sep(0x20);
    Ldy(0xC6 + x);
    CODE_27CE16();
    Lda(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Lda(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    LdaImm(0x4A);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    And(0x03);
    Asl();
    Ora(0x21);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sep(0x10);
    CODE_27D305();
    // ADDR_27C6D5, an unused RTS, follows.
}

// SMB3_ExtSpr14_MiniBlooper_Main ($27C6D6; line 124050): the mini Blooper.
void LevelEngine::SMB3_ExtSpr14_MiniBlooper_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_27C723;
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_27C710;
    Lda(Ram::ExtSpr14_MiniBlooper_VerticalMovementDirection + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21C78E + y);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    CmpM(kDATA_21C790 + y);
    if (!Z()) goto CODE_27C6F8;
    IncM(Ram::ExtSpr14_MiniBlooper_VerticalMovementDirection + x);
CODE_27C6F8:
    Lda(Ram::ExtSpr14_MiniBlooper_HorizontalMovementDirection + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21C78E + y);
    Sta(Ram::Level_ExtSpr_XSpeed + x);
    CmpM(kDATA_21C790 + y);
    if (!Z()) goto CODE_27C710;
    IncM(Ram::ExtSpr14_MiniBlooper_HorizontalMovementDirection + x);
CODE_27C710:
    SMB3_UpdateExtendedSpritePosition_X();
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    if (!N()) goto CODE_27C720;
    CODE_27C442();
    Lda(0x1A68 + x);
    if (Z()) goto CODE_27C723;
CODE_27C720:
    SMB3_UpdateExtendedSpritePosition_Y();
CODE_27C723:
    Lda(Ram::ExtSpr14_MiniBlooper_DespawnTimer + x);
    if (Z()) { CODE_27D382(); return; }  // CODE_27C7A4: JMP CODE_27D382
    Cmp(0x30);
    if (C()) goto CODE_27C730;
    And(0x02);
    if (!Z()) { SMB3_ExtSpr14_MiniBlooper_CODE_27C7A1(); return; }
CODE_27C730:
    CODE_27D72B();
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Sep(0x20);
    Rep(0x10);
    Ldy(0xC6 + x);
    CODE_27CE16();
    Lda(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Rep(0x20);
    Lda(0x0565);
    Lsr();
    And(0x000F);
    Tax();
    Sep(0x20);
    Lda(OAMBuffer::YDisp(0) + y);
    Clc();
    AdcM(kDATA_21C792 + x);
    Sta(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    Txa();
    Cmp(0x08);
    LdaImm(0xB4);
    if (!C()) goto CODE_27C775;
    LdaImm(0xB6);
CODE_27C775:
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    LdaImm(0x2A);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sep(0x10);
    Ldx(0x9B);
    And(0x01);
    if (!Z()) { SMB3_ExtSpr14_MiniBlooper_CODE_27C7A1(); return; }
    CODE_27D305();
}

// SMB3_ExtSpr14_MiniBlooper_CODE_27C7A1 ($27C7A1; line 124149): SEP #$20 / RTS.
void LevelEngine::SMB3_ExtSpr14_MiniBlooper_CODE_27C7A1() {
    Sep(0x20);
}

// SMB3_ExtSpr11_SpinningCoin_Main ($27C7A7; line 70613): the spinning coin
// and the brick piece (ExtSpr13) share this -- move, fall, draw.
void LevelEngine::SMB3_ExtSpr11_SpinningCoin_Main() {
    Lda(0x9C);
    if (!Z()) { CODE_27C7CC(); return; }
    IncM(0x06BD + x);
    CODE_27CC1B();
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr13_BrickPiece);
    if (!Z()) { CODE_27C7CC(); return; }
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    if (N()) { CODE_27C7C1(); return; }
    Cmp(0x70);
    if (C()) { CODE_27C7CC(); return; }
    CODE_27C7C1();
}

// SMB3_ExtSpr13_BrickPiece ($27C7A7; line 70614): the same address.
void LevelEngine::SMB3_ExtSpr13_BrickPiece() {
    SMB3_ExtSpr11_SpinningCoin_Main();
}

// SMB3_ExtSpr13_BrickPiece_Main ($27C7A7; line 70615): the same address.
void LevelEngine::SMB3_ExtSpr13_BrickPiece_Main() {
    SMB3_ExtSpr11_SpinningCoin_Main();
}

// CODE_27C7C1 ($27C7C1; line 70628): fall.
void LevelEngine::CODE_27C7C1() {
    Lda(0x06C7 + x);
    if (!Z()) goto CODE_27C7C9;
    IncM(Ram::Level_ExtSpr_YSpeed + x);
CODE_27C7C9:
    IncM(Ram::Level_ExtSpr_YSpeed + x);
    CODE_27C7CC();
}

// CODE_27C7CC ($27C7CC; line 70641): draw the coin or the brick piece.
void LevelEngine::CODE_27C7CC() {
    CODE_27D72B();
    Lda(Ram::Level_ExtSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Cmp(0x0100);
    if (!C()) goto CODE_27C7E6;
    Cmp(0xFFF0);
    if (!C()) { SMB3_ExtSpr14_MiniBlooper_CODE_27C7A1(); return; }
CODE_27C7E6:
    Sep(0x20);
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr13_BrickPiece);
    if (Z()) goto CODE_27C7F2;
    CODE_27C8A1(); return;
CODE_27C7F2:
    Lda(0x06C7 + x);
    if (Z()) goto CODE_27C848;
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Sep(0x20);
    Ldy(0xC6 + x);
    CODE_27CE16();
    LdaImm(0x4A);
    Sta(OAMBuffer::Tile(0) + y);
    LdaImm(0x06);
    Sta(0x00);
    Lda(0x06D1 + x);
    if (Z()) goto CODE_27C826;
    CODE_27AA75();
    Asl();
    Sta(0x00);
    LdaImm(0x4B);
    Sta(OAMBuffer::Tile(0) + y);
CODE_27C826:
    Lda(0x0565);
    Asl();
    Asl();
    Asl();
    Asl();
    And(0xC0);
    Ora(0x20);
    OraM(0x00);
    Sta(OAMBuffer::Prop(0) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sep(0x10);
    return;
CODE_27C848:
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Clc();
    Adc(0x0008);
    Sta(0xDA);
    Sep(0x20);
    Ldy(0xC6 + x);
    CODE_27CF49();
    LdaImm(0x0C);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Ina();
    Sta(OAMBuffer::Tile(2) + y);
    Ina();
    Sta(OAMBuffer::Tile(3) + y);
    LdaImm(0x20);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(2) + y);
    Sta(OAMBuffer::Prop(3) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Lda(0xDB);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sta(OAMTileSizeBuffer::Slot(3) + y);
    Sep(0x10);
}

// CODE_27C8A1 ($27C8A1; line 70750): the spinning coin: collect it at the top, else draw it.
void LevelEngine::CODE_27C8A1() {
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    Cmp(0x20);
    if (N()) goto CODE_27C8B6;
    CODE_27D382();
    IncM(Ram::Global_CoinsToGive);
    CODE_278ADB();
    LdaImm(0x89);
    SMB3_ExtSpr0B_Cannonball_CODE_27CD2B(); return;
CODE_27C8B6:
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Clc();
    Adc(0x0004);
    Sta(0xD8);
    Sep(0x20);
    Ldy(0xC6 + x);
    CODE_27CE16();
    Lda(OAMBuffer::XDisp(0) + y);
    Clc();
    Adc(0x04);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Lda(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    Rep(0x20);
    Lda(0x06BD + x);
    Lsr();
    Lsr();
    And(0x0003);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C786 + x);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Lda(kDATA_21C78A + x);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sep(0x10);
    Ldx(0x9B);
}

// SMB3_ExtSpr0D_SmallStar_Main ($27C91B; line 123624): the small star.
void LevelEngine::SMB3_ExtSpr0D_SmallStar_Main() {
    Lda(0x06C7 + x);
    if (!Z()) goto CODE_27C991;
    Lda(0x06D1 + x);
    if (Z()) goto CODE_27C992;
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    And(0x03);
    Tay();
    Lda(Ram::Global_FrameCounter);
    AndM(kDATA_21C7A2 + y);
    if (!Z()) goto CODE_27C939;
    SMB3_UpdateExtendedSpritePosition_X();
    SMB3_UpdateExtendedSpritePosition_Y();
CODE_27C939:
    CODE_27D72B();
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Sep(0x20);
    Ldy(0xC6 + x);
    CODE_27CE16();
    Lda(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    Lda(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    LdaImm(0x3A);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Lda(0x0565);
    Lsr();
    Lsr();
    Clc();
    AdcM(0x9B);
    And(0x03);
    Asl();
    Ora(0x21);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sep(0x10);
    return;
CODE_27C991:
    return;
CODE_27C992:
    CODE_27D382(); return;
}

// SMB3_ExtSpr10_MagicWand_Main ($27C995; line 123908): the magic wand falling.
void LevelEngine::SMB3_ExtSpr10_MagicWand_Main() {
    Lda(0x9C);
    if (!Z()) { SMB3_ExtSpr10_MagicWand_CODE_27C9F6(); return; }
    CODE_27CC1B();
    DecM(Ram::Level_ExtSpr_YSpeed + x);
    Lda(0x1CFC);
    Clc();
    AdcM(0x06BD + x);
    Sta(0x1CFC);
    if (!C()) goto CODE_27C9AE;
    IncM(0x1CFD);
CODE_27C9AE:
    CODE_27C442();
    if (!C()) { SMB3_ExtSpr10_MagicWand_CODE_27C9F6(); return; }
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    if (N()) { SMB3_ExtSpr10_MagicWand_CODE_27C9F6(); return; }
    Cmp(0x20);
    if (!C()) goto CODE_27C9E3;
    Lsr();
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    DecM(Ram::Level_ExtSpr_YPosLo + x);
    DecM(Ram::Level_ExtSpr_YPosLo + x);
    Lda(0x1CFE);
    if (!Z()) goto CODE_27C9D4;
    LdaImm(Def::Define_SMAS_Sound0060_WandDrop);
    Sta(Ram::Global_SoundCh1);
CODE_27C9D4:
    IncM(0x1CFE);
    Lda(0x06BD + x);
    Clc();
    Adc(0x80);
    Sta(0x06BD + x);
    SMB3_ExtSpr10_MagicWand_CODE_27C9F6();
    return;
CODE_27C9E3:
    LdaImm(0x00);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    Sta(0x1CFD);
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    And(0xF0);
    Clc();
    Adc(0x05);
    Sta(Ram::Level_ExtSpr_YPosLo + x);
    SMB3_ExtSpr10_MagicWand_CODE_27C9F6();
}

} // namespace Games::SMB3
