// The level engine's routines, $209BB7-$29CD83 (M4; see LevelEngine.h):
// the bank-$20 tile helpers the player's collision shares with the
// sprites (CODE_209B7C-CODE_209FA5, in the region of bank $20 that sits $3B
// bytes above its names), the player's drawing CODE_20E237 and its tails
// down to CODE_20E761, the graphics pointers CODE_22E000 and the star
// palette cycle CODE_29CD83.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_21CE52 = 0x21CE52;  // the eight bit masks, $80 down to $01
constexpr uint32_t kDATA_21823C = 0x21823C;  // a vertical level's layout rows, low bytes
constexpr uint32_t kDATA_21824C = 0x21824C;  // and high bytes
constexpr uint32_t kDATA_21CEB2 = 0x21CEB2;  // the vertical-level row wrap per screen
constexpr uint32_t kDATA_21AB57 = 0x21AB57;  // the per-tileset Map16 remap tables' addresses
constexpr uint32_t kDATA_218200 = 0x218200;  // the layout rows' addresses per screen
constexpr uint32_t kDATA_21821E = 0x21821E;  // the $7E4000 flag rows' addresses per screen
constexpr uint32_t kDATA_21AAD0 = 0x21AAD0;  // the slope-height tables per tile page
constexpr uint32_t kDATA_20E230 = 0x20E230;  // the tanooki/frog tail tile per power-up
constexpr uint32_t kDATA_21896F = 0x21896F;  // the graphics page per pose pair
constexpr uint32_t kDATA_2189C3 = 0x2189C3;  // the graphics page offset per power-up/character
constexpr uint32_t kDATA_2189D5 = 0x2189D5;  // the graphics bank ($0238) per power-up/character
constexpr uint32_t kDATA_2186CF = 0x2186CF;  // each pose's offset into DATA_218777
constexpr uint32_t kDATA_2189E7 = 0x2189E7;  // the six tile rows' VRAM source offsets
constexpr uint32_t kDATA_29CD77 = 0x29CD77;  // the four star-palette sources (dl)

// SMB3_OAMBuffer[n].field and SMB3_OAMTileSizeBuffer[n].Slot.
constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }

} // namespace

// CODE_209B7C ($209BB7; line 3091): sets the item-memory bit for the tile
// at column $0F / screen $0E ($0C = the row group, +$40 in the second
// half with $0415).
void LevelEngine::CODE_209B7C() {
    Phy();
    Phx();
    Lda(0x0F);
    Pha();
    Lda(0x0C);
    Pha();
    Lda(0x0F);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x0F);
    Lda(0x0E);
    Asl();
    // CODE_209B8F
    Asl();
    Asl();
    Asl();
    OraM(0x0F);
    Sta(0x0F);
    Lda(0x0F);
    And(0xF8);
    Lsr();
    Lsr();
    OraM(0x0C);
    Sta(0x0C);
    Lda(0x0415);
    if (Z()) goto CODE_209BAC;
    Lda(0x0C);
    Clc();
    Adc(0x40);
    Sta(0x0C);
CODE_209BAC:
    Lda(0x0F);
    And(0x07);
    Tax();
    Ldy(0x0C);
    Lda(Ram::Level_ItemMemoryBits + y);
    OraM(kDATA_21CE52 + x);
    Sta(Ram::Level_ItemMemoryBits + y);
    Pla();
    Sta(0x0C);
    Pla();
    Sta(0x0F);
    Plx();
    Ply();
}

// CODE_209F2E ($209F69; line 3610): a vertical level's tile at $0C/$0D
// (Y)/$0F (X), through the tileset's remap when its $7E2000 flag is set,
// into $B3. [$2E] keeps whatever bank $30 holds.
void LevelEngine::CODE_209F2E() {
    Lda(0x0C);
    Pha();
    Tay();
    Lda(0x0D);
    Pha();
    CODE_209F86();
    Sta(0x0D);
    Lda(kDATA_21823C + y);
    Sta(0x2E);
    Sta(0xD8);
    Lda(kDATA_21824C + y);
    Sta(0x2F);
    Clc();
    Adc(0x20);
    Sta(0xD9);
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0xDA);
    Lda(0x0D);
    And(0xF0);
    Sta(0x0E);
    Lda(0x0F);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x0E);
    Tay();
    Pla();
    Sta(0x0D);
    Pla();
    Sta(0x0C);
    LdaLongY(0xD8);
    if (Z()) goto CODE_209F81;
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
    goto CODE_209F83;
CODE_209F81:
    LdaLongY(0x2E);
CODE_209F83:
    Sta(Ram::Global_CurrentlyProcessedMap16TileLo);
}

// CODE_209F86 ($209FC1; line 3664): adds A to a vertical level's Y and
// steps the screen (Y) when it crosses the screen's last row.
void LevelEngine::CODE_209F86() {
    Cpy(0x00);
    if (N()) return;
    Clc();
    AdcM(kDATA_21CEB2 + y);
    if (C()) goto CODE_209F94;
    Cmp(0xF0);
    if (!C()) return;
CODE_209F94:
    Clc();
    Adc(0x10);
    Iny();
}

// CODE_209F99 ($209FD4; line 3681): the reverse of CODE_209F86.
void LevelEngine::CODE_209F99() {
    Cpy(0x00);
    if (N()) return;
    Sec();
    SbcM(kDATA_21CEB2 + y);
    if (C()) return;
    Dey();
}

// CODE_209FA5 ($209FE0; line 3693): a horizontal level's tile at $0C/$0D
// (Y)/$0E-$0F (X) into $B3 (remapped when its $7E4000 flag is set), and
// on tilesets 3 and $0E the slope height of a floor tile into $B4.
void LevelEngine::CODE_209FA5() {
    Stz(0xB4);
    Stz(0xB5);
    Stz(0xB6);
    Lda(0x0F);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0xB2);
    Lda(0x0E);
    And(0x0F);
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Sta(0x2E);
    Lda(kDATA_218200 + 1 + x);
    Sta(0x2F);
    Lda(kDATA_21821E + x);
    Sta(0xD8);
    Lda(kDATA_21821E + 1 + x);
    Sta(0xD9);
    LdaImm(0x7E);  // #$7E4000>>16
    Sta(0xDA);
    Lda(0x0C);
    if (Z()) goto CODE_209FD9;
    IncM(0x2F);
    IncM(0xD9);
CODE_209FD9:
    Lda(0x0D);
    And(0xF0);
    OraM(0xB2);
    Sta(0x0B);
    Tay();
    LdaLongY(0xD8);
    if (Z()) goto CODE_209FFC;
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
    goto CODE_209FFE;
CODE_209FFC:
    LdaLongY(0x2E);
CODE_209FFE:
    Sta(Ram::Global_CurrentlyProcessedMap16TileLo);
    Ldy(Ram::Global_TilesetFromHeader);
    Cpy(0x03);
    if (Z()) goto CODE_20A00B;
    Cpy(0x0E);
    if (!Z()) goto CODE_20A039;
CODE_20A00B:
    Stz(0x00);
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    Sta(0x01);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tay();
    Lda(0x01);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (!C()) goto CODE_20A039;
    Tya();
    Asl();
    Tax();
    Lda(kDATA_21AAD0 + x);
    Sta(0x02);
    Lda(kDATA_21AAD0 + 1 + x);
    Sta(0x03);
    Ldx(0x00);
    Lda(0x01);
    Sec();
    SbcM(Ram::Global_Map16FloorTileAttributeTable + y);
    Tay();
    LdaIndY(0x02);
    Sta(0xB4 + x);
CODE_20A039:
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
}

// CODE_20E237 ($20E237; line 8519): the player's drawing -- the graphics
// pointers (CODE_22E000), the on-screen position, the hurt flicker, the
// star/fire-flower palette, then twelve OAM entries from $C4 (X is 16-bit
// from CODE_20E2ED to CODE_20E671).
void LevelEngine::CODE_20E237() {
    Phx();
    CODE_22E000();
    Plx();
    Ldx(Ram::Level_Player_CurrentPose);
    Lda(Ram::Level_Player_XPosLo);
    Sta(0x00);
    Lda(Ram::Level_Player_XPosHi);
    Sta(0x01);
    Rep(0x20);
    Lda(0x00);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Clc();
    Adc(0x0008);
    Sta(0xDA);
    Clc();
    Adc(0x0008);
    Sta(0xDC);
    Sep(0x20);
    Lda(0xD8);
    Sta(Ram::Level_Player_OnScreenXPos);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_20E26E;
    Stz(0xD9);
    Stz(0xDB);
    Stz(0xDD);
CODE_20E26E:
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(0x0543);
    Sta(Ram::Level_Player_OnScreenYPos);
    Lda(Ram::Level_Player_YPosHi);
    SbcM(0x0542);
    Sta(Ram::Level_Player_IsAboveTopOfLevelFlag);
    Lda(Ram::Level_Player_HurtTimer);
    if (Z()) goto CODE_20E28D;
    DecM(Ram::Level_Player_HurtTimer);
    And(0x02);
    if (Z()) goto CODE_20E28D;
    // Retail: X still holds the pose, and CODE_20E5EA indexes OAM with it.
    CODE_20E5EA();
    return;

CODE_20E28D:
    Lda(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer);
    if (!Z()) goto CODE_20E2A0;
    Lda(Ram::Level_Player_StarPowerTimer);
    if (Z()) goto CODE_20E2C1;
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (Z()) goto CODE_20E2A0;
    // Not in the cartridge: Archipelago's longest Starman (PowerUpRules).
    if (powerUpRules_ != nullptr && powerUpRules_->starSlow && (R8(Ram::Global_FrameCounter) >> 1) % 3 == 0) goto CODE_20E2A0;
    DecM(Ram::Level_Player_StarPowerTimer);
CODE_20E2A0:
    Lda(Ram::Global_FrameCounter);
    And(0x0F);
    Ldy(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer);
    if (!Z()) goto CODE_20E2BD;
    Ldy(Ram::Level_Player_StarPowerTimer);
    Cpy(0x20);
    if (!Z()) goto CODE_20E2BB;
    Ldy(Ram::Level_PSwitchTimer);
    if (!Z()) goto CODE_20E2BB;
    Ldy(0x1062);
    Sty(Ram::Global_MusicCh1);
CODE_20E2BB:
    if (C()) goto CODE_20E2BF;  // the carry from CPY #$20
CODE_20E2BD:
    Lsr();
    Lsr();
CODE_20E2BF:
    And(0x03);
CODE_20E2C1:
    Asl();
    Ora(0x20);
    Cmp(0x20);
    if (!Z()) goto CODE_20E2CA;
    Ora(0x0E);
CODE_20E2CA:
    Sta(0x00);
    Lda(Ram::Level_Player_StarPowerTimer);
    if (Z()) goto CODE_20E2DD;
    CODE_29CD83();
    Lda(0x00);
    And(0xF1);
    Ora(0x0E);
    Sta(0x00);
CODE_20E2DD:
    Lda(Ram::Level_Player_BehindLayer1Timer);
    OraM(Ram::Level_Player_InQuicksandFlag);
    if (Z()) goto CODE_20E2ED;
    Lda(0x00);
    And(0xCF);
    Ora(0x10);
    Sta(0x00);
CODE_20E2ED:
    Rep(0x10);
    Ldx(0xC4);
    LdaImm(0x00);
    Sta(Tl(0x06) + x);
    Ina();
    Sta(Tl(0x07) + x);
    Ina();
    Sta(Tl(0x08) + x);
    Ina();
    Sta(Tl(0x09) + x);
    Ina();
    Sta(Tl(0x0A) + x);
    Ina();
    Sta(Tl(0x0B) + x);
    Ina();
    Sta(Tl(0x00) + x);
    Ina();
    Sta(Tl(0x01) + x);
    Ina();
    Sta(Tl(0x02) + x);
    Ina();
    Sta(Tl(0x03) + x);
    Ina();
    Sta(Tl(0x04) + x);
    Ina();
    Sta(Tl(0x05) + x);
    Lda(0xBD);
    And(0xC0);
    OraM(0x00);
    for (uint32_t i = 0; i < 12; ++i) Sta(Pr(i) + x);
    Rep(0x20);
    Lda(0x0226);
    CmpM(0x0228);
    if (!Z()) goto CODE_20E377;
    Sep(0x20);
    Lda(Pr(0x06) + x);
    And(0xBF);
    Sta(Pr(0x06) + x);
    Sta(Pr(0x07) + x);
    Sta(Pr(0x00) + x);
    Sta(Pr(0x01) + x);
    Ora(0x40);
    Sta(Pr(0x02) + x);
    Sta(Pr(0x03) + x);
    Sta(Pr(0x08) + x);
    Sta(Pr(0x09) + x);
CODE_20E377:
    Sep(0x20);
    Lda(Ram::Level_Player_OnScreenYPos);
    Sta(Yd(0x06) + x);
    Sta(Yd(0x08) + x);
    Sta(Yd(0x0A) + x);
    Clc();
    Adc(0x08);
    Sta(Yd(0x07) + x);
    Sta(Yd(0x09) + x);
    Sta(Yd(0x0B) + x);
    Clc();
    Adc(0x08);
    Sta(Yd(0x00) + x);
    Sta(Yd(0x02) + x);
    Sta(Yd(0x04) + x);
    Clc();
    Adc(0x08);
    Sta(Yd(0x01) + x);
    Sta(Yd(0x03) + x);
    Sta(Yd(0x05) + x);
    Lda(Ram::Level_Player_OnScreenXPos);
    Sta(Xd(0x00) + x);
    Sta(Xd(0x01) + x);
    Sta(Xd(0x06) + x);
    Sta(Xd(0x07) + x);
    Clc();
    Adc(0x08);
    Sta(Xd(0x02) + x);
    Sta(Xd(0x03) + x);
    Sta(Xd(0x08) + x);
    Sta(Xd(0x09) + x);
    Clc();
    Adc(0x08);
    Sta(Xd(0x04) + x);
    Sta(Xd(0x05) + x);
    Sta(Xd(0x0A) + x);
    Sta(Xd(0x0B) + x);
    Phx();
    Rep(0x20);
    Txa();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(Sz(0x00) + x);
    Sta(Sz(0x01) + x);
    Sta(Sz(0x06) + x);
    Sta(Sz(0x07) + x);
    Lda(0xDB);
    And(0x01);
    Sta(Sz(0x02) + x);
    Sta(Sz(0x03) + x);
    Sta(Sz(0x08) + x);
    Sta(Sz(0x09) + x);
    Lda(0xDD);
    And(0x01);
    Sta(Sz(0x04) + x);
    Sta(Sz(0x05) + x);
    Sta(Sz(0x0A) + x);
    Sta(Sz(0x0B) + x);
    Plx();
    Lda(0xBD);
    And(0x40);
    if (!Z()) goto CODE_20E417;
    CODE_20E4C3();  // BRL
    return;

CODE_20E417:
    // Facing left: swap the columns' tiles, and pull the third column in.
    Lda(Tl(0x00) + x);
    Pha();
    Lda(Tl(0x02) + x);
    Sta(Tl(0x00) + x);
    Pla();
    Sta(Tl(0x02) + x);
    Lda(Tl(0x01) + x);
    Pha();
    Lda(Tl(0x03) + x);
    Sta(Tl(0x01) + x);
    Pla();
    Sta(Tl(0x03) + x);
    Lda(Xd(0x04) + x);
    Clc();
    Adc(0xE8);
    Sta(Xd(0x04) + x);
    Sta(Xd(0x05) + x);
    Sta(Xd(0x0A) + x);
    Sta(Xd(0x0B) + x);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) goto CODE_20E46C;
    Phx();
    Rep(0x20);
    Lda(0xDC);
    Sec();
    Sbc(0x0018);
    Sta(0xDC);
    Txa();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Lda(0xDD);
    And(0x01);
    Sta(Sz(0x04) + x);
    Sta(Sz(0x05) + x);
    Sta(Sz(0x0A) + x);
    Sta(Sz(0x0B) + x);
    Plx();
CODE_20E46C:
    Lda(Tl(0x06) + x);
    Pha();
    Lda(Tl(0x08) + x);
    Sta(Tl(0x06) + x);
    Pla();
    Sta(Tl(0x08) + x);
    Lda(Tl(0x07) + x);
    Pha();
    Lda(Tl(0x09) + x);
    Sta(Tl(0x07) + x);
    Pla();
    Sta(Tl(0x09) + x);
    Lda(Ram::Level_Player_SomersaultJumpFlag);
    if (Z()) {
        CODE_20E4C3();
        return;
    }
    Lda(Xd(0x00) + x);
    Clc();
    Adc(0x08);
    Sta(Xd(0x00) + x);
    Sta(Xd(0x01) + x);
    Sta(Xd(0x06) + x);
    Sta(Xd(0x07) + x);
    Lda(Xd(0x02) + x);
    Clc();
    Adc(0x08);
    Sta(Xd(0x02) + x);
    Sta(Xd(0x03) + x);
    Sta(Xd(0x08) + x);
    Sta(Xd(0x09) + x);
    Lda(Xd(0x04) + x);
    Clc();
    Adc(0x08);
    Sta(Xd(0x04) + x);
    Sta(Xd(0x05) + x);
    Sta(Xd(0x0A) + x);
    Sta(Xd(0x0B) + x);
    CODE_20E4C3();
}

// CODE_20E4C3 ($20E4C3; line 8816): in the Kuribo's shoe, the shoe's four
// tiles below the player (bobbing with the Y speed while $A6 is set).
void LevelEngine::CODE_20E4C3() {
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (!Z()) goto CODE_20E4CB;
    CODE_20E559();  // BRL
    return;

CODE_20E4CB:
    LdyImm(0x0000);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_20E4D5;
    LdyImm(0x0006);
CODE_20E4D5:
    Sty(0x00);
    Lda(0xA6);
    if (Z()) goto CODE_20E4EE;
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_20E4E1;
    Eor(0xFF);
CODE_20E4E1:
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sec();
    Sbc(0x03);
    Eor(0xFF);
    if (!N()) goto CODE_20E4EE;
    LdaImm(0x00);
CODE_20E4EE:
    Clc();
    AdcM(0x00);
    Clc();
    AdcM(Ram::Level_Player_OnScreenYPos);
    Sta(Yd(0x06) + x);
    Sta(Yd(0x08) + x);
    Sta(Yd(0x0A) + x);
    Clc();
    Adc(0x08);
    Sta(Yd(0x07) + x);
    Sta(Yd(0x09) + x);
    Sta(Yd(0x0B) + x);
    LdaImm(0x28);
    Sta(Tl(0x00) + x);
    LdaImm(0x29);
    Sta(Tl(0x01) + x);
    LdyImm(0x002A);
    Lda(Ram::Global_FrameCounter);
    And(0x08);
    if (Z()) goto CODE_20E51E;
    Iny();
    Iny();
CODE_20E51E:
    Tya();
    Sta(Tl(0x02) + x);
    Ina();
    Sta(Tl(0x03) + x);
    Lda(Pr(0x00) + x);
    And(0xF0);
    Ora(0x05);
    Sta(Pr(0x00) + x);
    Sta(Pr(0x01) + x);
    Sta(Pr(0x02) + x);
    Sta(Pr(0x03) + x);
    And(0x40);
    if (Z()) {
        CODE_20E559();
        return;
    }
    Lda(Tl(0x02) + x);
    Pha();
    Lda(Tl(0x00) + x);
    Sta(Tl(0x02) + x);
    Pla();
    Sta(Tl(0x00) + x);
    Lda(Tl(0x03) + x);
    Pha();
    Lda(Tl(0x01) + x);
    Sta(Tl(0x03) + x);
    Pla();
    Sta(Tl(0x01) + x);
    CODE_20E559();
}

// CODE_20E559 ($20E559; line 8892): pose $5A (the tail swipe) adds the tail
// tiles from DATA_20E230; $BD bit 7 (upside down) flips the rows.
void LevelEngine::CODE_20E559() {
    Lda(Ram::Level_Player_CurrentPose);
    Cmp(0x5A);
    if (!Z()) goto CODE_20E5B4;
    Lda(Ram::Level_Player_SomersaultJumpFlag);
    if (!Z()) goto CODE_20E5B4;
    Lda(Yd(0x00) + x);
    Sta(Yd(0x0A) + x);
    Lda(Yd(0x01) + x);
    Sta(Yd(0x0B) + x);
    Rep(0x20);
    Lda(0xBD);
    And(0x00FF);
    Tay();
    Sep(0x20);
    LdaImm(0xF8);
    Cpy(0x0000);
    if (Z()) goto CODE_20E583;
    LdaImm(0x10);
CODE_20E583:
    Clc();
    AdcM(Xd(0x06) + x);
    Sta(Xd(0x0A) + x);
    Sta(Xd(0x0B) + x);
    Phx();
    Rep(0x20);
    Lda(Ram::Level_Player_CurrentPowerUp);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(kDATA_20E230 + x);
    Plx();
    Sta(Tl(0x0A) + x);
    Ina();
    Sta(Tl(0x0B) + x);
    Lda(Pr(0x06) + x);
    Ora(0x01);
    Sta(Pr(0x0A) + x);
    Lda(Pr(0x07) + x);
    Ora(0x01);
    Sta(Pr(0x0B) + x);
CODE_20E5B4:
    Lda(0xBD);
    And(0x80);
    if (Z()) {
        CODE_20E5EA();
        return;
    }
    Lda(Yd(0x00) + x);
    Sta(Yd(0x07) + x);
    Sta(Yd(0x09) + x);
    Sta(Yd(0x0B) + x);
    Clc();
    Adc(0xF8);
    Sta(Yd(0x00) + x);
    Sta(Yd(0x02) + x);
    Sta(Yd(0x04) + x);
    Lda(Yd(0x01) + x);
    Sta(Yd(0x06) + x);
    Sta(Yd(0x08) + x);
    Sta(Yd(0x0A) + x);
    Clc();
    Adc(0xE8);
    Sta(Yd(0x01) + x);
    Sta(Yd(0x03) + x);
    Sta(Yd(0x05) + x);
    CODE_20E5EA();
}

// CODE_20E5EA ($20E5EA; line 8955): hides the rows above the top of the
// level or below the screen ($0583 = hidden), then the pipe/door overlay
// at $52/$53 in OAM slots 0-7 when $0571 is set.
void LevelEngine::CODE_20E5EA() {
    Rep(0x10);
    Stz(0x0583);
    LdyImm(0x00F0);
    Lda(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (!N()) goto CODE_20E63A;
    Lda(Ram::Level_Player_OnScreenYPos);
    Clc();
    Adc(0x10);
    LdaImm(0x00);
    AdcM(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (Z()) goto CODE_20E638;
    IncM(0x0583);
    Tya();
    Sta(Yd(0x06) + x);
    Sta(Yd(0x08) + x);
    Sta(Yd(0x0A) + x);
    Sta(Yd(0x07) + x);
    Sta(Yd(0x09) + x);
    Sta(Yd(0x0B) + x);
    Lda(Ram::Level_Player_OnScreenYPos);
    Clc();
    Adc(0x20);
    LdaImm(0x00);
    AdcM(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (Z()) goto CODE_20E638;
    Tya();
    Sta(Yd(0x00) + x);
    Sta(Yd(0x02) + x);
    Sta(Yd(0x04) + x);
    Sta(Yd(0x01) + x);
    Sta(Yd(0x03) + x);
    Sta(Yd(0x05) + x);
CODE_20E638:
    goto CODE_20E671;

CODE_20E63A:
    if (!Z()) goto CODE_20E648;
    Lda(Ram::Level_Player_OnScreenYPos);
    Cmp(0xC0);
    if (C()) goto CODE_20E648;
    Cmp(0xB0);
    if (C()) goto CODE_20E65E;
    goto CODE_20E671;  // BCC, always taken
CODE_20E648:
    IncM(0x0583);
    Tya();
    Sta(Yd(0x06) + x);
    Sta(Yd(0x08) + x);
    Sta(Yd(0x0A) + x);
    Sta(Yd(0x07) + x);
    Sta(Yd(0x09) + x);
    Sta(Yd(0x0B) + x);
CODE_20E65E:
    Tya();
    Sta(Yd(0x00) + x);
    Sta(Yd(0x02) + x);
    Sta(Yd(0x04) + x);
    Sta(Yd(0x01) + x);
    Sta(Yd(0x03) + x);
    Sta(Yd(0x05) + x);
CODE_20E671:
    Sep(0x10);
    Lda(0x52);
    CmpM(0x53);
    if (!Z()) goto CODE_20E67C;
    Ina();
    if (Z()) goto CODE_20E681;
CODE_20E67C:
    Lda(0x0571);
    if (!Z()) goto CODE_20E684;
CODE_20E681:
    CODE_20E761();  // BRL
    return;

CODE_20E684:
    Lda(Ram::Level_Layer2BGFromHeader);
    Cmp(0x03);
    if (Z()) goto CODE_20E681;
    LdaImm(0x00);
    Sta(0x7FC522);
    Sta(0x7FC523);
    Lda(0x52);
    Sec();
    SbcM(0x0210);
    Sta(Xd(0x00));
    Sta(Xd(0x01));
    Sta(Xd(0x02));
    Sta(Xd(0x03));
    Clc();
    Adc(0x08);
    Sta(Xd(0x04));
    Sta(Xd(0x05));
    Sta(Xd(0x06));
    Sta(Xd(0x07));
    Lda(0x53);
    Sec();
    SbcM(0x0543);
    Pha();
    Cmp(0xF0);
    if (!C()) goto CODE_20E6C3;
    LdaImm(0x00);
CODE_20E6C3:
    Sta(Yd(0x00));
    Sta(Yd(0x04));
    Clc();
    Adc(0x08);
    Sta(Yd(0x01));
    Sta(Yd(0x05));
    Pla();
    Clc();
    Adc(0x10);
    Sta(Yd(0x02));
    Sta(Yd(0x06));
    Clc();
    Adc(0x07);
    Sta(Yd(0x03));
    Sta(Yd(0x07));
    LdaImm(0xFE);
    for (uint32_t i = 0; i < 8; ++i) Sta(Tl(i));
    LdaImm(0x11);
    for (uint32_t i = 0; i < 8; ++i) Sta(Pr(i));
    LdaImm(0x00);
    Sta(Sz(0x00));
    Sta(Sz(0x01));
    Sta(Sz(0x02));
    Sta(Sz(0x03));
    Lda(0x0571);
    Cmp(0x10);
    if (!Z()) goto CODE_20E742;
CODE_20E72E:
    Lda(Yd(0x06));
    Dea();
    Dea();
    Sta(Yd(0x06));
    Sta(Yd(0x07));
    LdaImm(0xEE);
    Sta(Tl(0x07));
    LdaImm(0x02);
    goto CODE_20E752;
CODE_20E742:
    // LDA $1EBB / LDA $1EBC, through the level identity (not in the
    // cartridge: RegisterMachine::levelIdentity; unset, these are the bytes).
    LdaImm(static_cast<uint8_t>(PreviousLevelIdentity()));
    Cmp(0xA4);
    if (!Z()) goto CODE_20E750;
    LdaImm(static_cast<uint8_t>(PreviousLevelIdentity() >> 8));
    Cmp(0xB7);
    if (Z()) goto CODE_20E72E;
CODE_20E750:
    LdaImm(0x00);
CODE_20E752:
    Sta(Sz(0x04));
    Sta(Sz(0x05));
    Sta(Sz(0x06));
    Sta(Sz(0x07));
    CODE_20E802();  // BRL
}

// CODE_20E761 ($20E761; line 9126): in a vertical level, copies the first
// column that wrapped past X $F8 into OAM slots 0-3 as its left-edge
// double, with the wrapped copy's size bits set.
void LevelEngine::CODE_20E761() {
    Ldx(0xC4);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_20E783;
    LdyImm(0x00);
    Lda(Xd(0x00) + x);
    Cmp(0xF8);
    if (C()) goto CODE_20E785;
    LdyImm(0x08);
    Lda(Xd(0x02) + x);
    Cmp(0xF8);
    if (C()) goto CODE_20E785;
    LdyImm(0x10);
    Lda(Xd(0x04) + x);
    Cmp(0xF8);
    if (C()) goto CODE_20E785;
CODE_20E783:
    CODE_20E802();
    return;

CODE_20E785:
    Sty(0xD8);
    Txa();
    Clc();
    AdcM(0xD8);
    Tay();
    Lda(Xd(0x00) + y);
    Sta(Xd(0x00));
    Sta(Xd(0x01));
    Sta(Xd(0x02));
    Sta(Xd(0x03));
    Lda(Yd(0x00) + y);
    Sta(Yd(0x00));
    Lda(Yd(0x01) + y);
    Sta(Yd(0x01));
    Lda(Yd(0x06) + y);
    Sta(Yd(0x02));
    Lda(Yd(0x07) + y);
    Sta(Yd(0x03));
    Lda(Tl(0x00) + y);
    Sta(Tl(0x00));
    Lda(Tl(0x01) + y);
    Sta(Tl(0x01));
    Lda(Tl(0x06) + y);
    Sta(Tl(0x02));
    Lda(Tl(0x07) + y);
    Sta(Tl(0x03));
    Lda(Pr(0x00) + y);
    Sta(Pr(0x00));
    Lda(Pr(0x01) + y);
    Sta(Pr(0x01));
    Lda(Pr(0x06) + y);
    Sta(Pr(0x02));
    Lda(Pr(0x07) + y);
    Sta(Pr(0x03));
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x01);
    Sta(Sz(0x00) + y);
    Sta(Sz(0x01) + y);
    Sta(Sz(0x06) + y);
    Sta(Sz(0x07) + y);
    Dea();
    Sta(Sz(0x00));
    Sta(Sz(0x01));
    Sta(Sz(0x02));
    Sta(Sz(0x03));
    CODE_20E802();
}

// CODE_22E000 ($22E000; line 25803): the player's graphics -- the page
// ($00-$01) and bank ($0238) for the pose, power-up and character, and the
// six tile rows' VRAM sources $0220-$022A from the pose's DATA_218777 entry.
void LevelEngine::CODE_22E000() {
    LdaLook(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_22E007;
    LdaImm(0x09);
CODE_22E007:
    Sta(0x04);
    Lda(Ram::Level_Player_CurrentPose);
    Lsr();
    Tax();
    Lda(kDATA_21896F + x);
    Ldx(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x20);
    if (!C()) goto CODE_22E01D;
    LdxImm(0x07);
    Cmp(0x48);
    if (Z()) goto CODE_22E01D;
    Inx();
CODE_22E01D:
    Tay();
    Txa();
    Clc();
    AdcM(0x04);
    Tax();
    Tya();
    Clc();
    AdcM(kDATA_2189C3 + x);
    Sta(0x01);
    Stz(0x00);
    Lda(kDATA_2189D5 + x);
    Sta(0x0238);
    LdaImm(0x21);  // #DATA_218777>>16
    Sta(0x06);
    Rep(0x30);
    LdaImm(0x8777);  // #DATA_218777
    Sta(0x04);
    Lda(Ram::Level_Player_CurrentPose);
    And(0x00FF);
    Tax();
    Lda(kDATA_2186CF + x);
    Tay();
    for (uint32_t dest = 0x0220; dest <= 0x022A; dest += 2) {
        if (dest != 0x0220) Iny();
        LdaLongY(0x04);
        And(0x00FF);
        Tax();
        Lda(kDATA_2189E7 + x);
        Clc();
        AdcM(0x00);
        Sta(dest);
    }
    Sep(0x30);
}

// CODE_29CD83 ($29CD83; line 85613): the star's palette cycle -- steps
// $02C7 every $02C6 frames (slower as the timer runs down) and copies one
// of DATA_29CD77's four 16-colour palettes into the player's CGRAM row $F0.
void LevelEngine::CODE_29CD83() {
    Ldy(Ram::Level_Player_StarPowerTimer);
    Cpy(0x01);
    if (!Z()) goto CODE_29CD8F;
    Stz(0x02C7);
    goto CODE_29CDB2;
CODE_29CD8F:
    DecM(0x02C6);
    if (!N()) goto CODE_29CDB2;
    LdaImm(0x03);
    Cpy(0x40);
    if (C()) goto CODE_29CDA2;
    LdaImm(0x06);
    Cpy(0x1E);
    if (!C()) goto CODE_29CDA2;
    LdaImm(0x05);
CODE_29CDA2:
    Sta(0x02C6);
    IncM(0x02C7);
    Lda(Ram::Level_Player_StarPowerTimer);
    Cmp(0x05);
    if (C()) goto CODE_29CDB2;
    Stz(0x02C7);
CODE_29CDB2:
    Lda(0x02C7);
    And(0x03);
    Sta(0xD8);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Lda(kDATA_29CD77 + x);
    Sta(0x0D);
    Lda(kDATA_29CD77 + 1 + x);
    Sta(0x0E);
    Lda(kDATA_29CD77 + 2 + x);
    Sta(0x0F);
    Rep(0x20);
    LdyImm(0x1E);
CODE_29CDD4:
    LdaLongY(0x0D);
    Sta(PaletteMirror::LowByte(0xF0) + y);
    Dey();
    Dey();
    if (!N()) goto CODE_29CDD4;
    Sep(0x20);
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
}

} // namespace Games::SMB3
