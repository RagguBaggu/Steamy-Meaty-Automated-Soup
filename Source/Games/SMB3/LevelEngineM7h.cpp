// The remaining sprites (M7 unit h), $22BD73-$2981B9: register-level
// LevelEngine members, one per listing routine (see LevelEngine.h) -- the
// Lakitu's Spiny egg, the Chain Chomp, the normal Thwomp's states, the
// rotating/weighted pea platforms, the giant ?-blocks, the Parabuzzy, the
// outline platforms, the Metal Lugnut, the Angry Sun and the unused sprite
// $B3.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Every region here sits at its labels'
// names, and every routine runs with DB = $21.
//
// No routine here discards its caller's return. One call cannot be
// translated at all: sprite $B3's `JSR CODE_2981B9` enters a routine that
// ends in RTL, so on the cartridge the RTL pulls a byte of its caller's
// return address as the bank (a crash; the sprite is unused).

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21C480 = 0x21C480;  // the Chain Chomp's lunge Y speed per kind
constexpr uint32_t kDATA_21C484 = 0x21C484;  // and X speed (toward the player)
constexpr uint32_t kDATA_21C488 = 0x21C488;  // the chain links' Y slack per kind
constexpr uint32_t kDATA_21C48C = 0x21C48C;  // and X slack
constexpr uint32_t kDATA_21C490 = 0x21C490;  // the free Chomp's hop mask (near/far)
constexpr uint32_t kDATA_21C492 = 0x21C492;  // and its X speed
constexpr uint32_t kDATA_21C55E = 0x21C55E;  // sprite $B3's X speed toward the player
constexpr uint32_t kDATA_21C560 = 0x21C560;  // and its palette per frame
constexpr uint32_t kDATA_21C5E7 = 0x21C5E7;  // the Angry Sun's speed step (per direction)
constexpr uint32_t kDATA_21C5EB = 0x21C5EB;  // and the speed that turns it
constexpr uint32_t kDATA_21C5EF = 0x21C5EF;  // its spin time (random of 4)
constexpr uint32_t kDATA_21C5F3 = 0x21C5F3;  // its face's tile per frame
constexpr uint32_t kDATA_21C5F5 = 0x21C5F5;  // and Y offset per frame
constexpr uint32_t kDATA_21C5F7 = 0x21C5F7;  // the outline platforms' X speed per direction (USA: the else arm)
constexpr uint32_t kDATA_21C5FB = 0x21C5FB;  // and Y speed
constexpr uint32_t kDATA_21C5FF = 0x21C5FF;  // their tiles per direction and column
constexpr uint32_t kDATA_21C613 = 0x21C613;  // their OAM property per direction
constexpr uint32_t kDATA_21C618 = 0x21C618;  // their despawn blink mask
constexpr uint32_t kDATA_21C61C = 0x21C61C;  // the Parabuzzy's X speed toward the player
constexpr uint32_t kDATA_21C61E = 0x21C61E;  // the pea platforms' phase time
constexpr uint32_t kDATA_21C622 = 0x21C622;  // their angular acceleration
constexpr uint32_t kDATA_21C626 = 0x21C626;  // and top angular speed
constexpr uint32_t kDATA_21C63B = 0x21C63B;  // the weighted platform's push per pea
constexpr uint32_t kDATA_21C649 = 0x21C649;  // its sway step
constexpr uint32_t kDATA_21C64B = 0x21C64B;  // and sway limit
constexpr uint32_t kDATA_21C661 = 0x21C661;  // the giant ?-block's hit bit per screen
constexpr uint32_t kDATA_21C669 = 0x21C669;  // its bump Y speed per $0518
constexpr uint32_t kDATA_21C673 = 0x21C673;  // its item's sprite ID per block ID - $94
constexpr uint32_t kDATA_21C67A = 0x21C67A;  // and $0586 per block ID - $94
constexpr uint32_t kDATA_21C681 = 0x21C681;  // its top tiles per column (hit/unhit)
constexpr uint32_t kDATA_21C689 = 0x21C689;  // and bottom tiles
constexpr uint32_t kSpikeMap16TilePerTileset = 0x21AF3A;  // SMB3_SpikeMap16TilePerTileset
// `LDA.w DATA_299929-$01,y` under DB = $21 reads bank $21, not the table.
constexpr uint32_t kDATA_299929_InBank21 = 0x219928;
// Bank $22.
constexpr uint32_t kDATA_22B421 = 0x22B421;  // the normal Thwomp's states (dw)
constexpr uint32_t kDATA_22CD88 = 0x22CD88;  // the Chain Chomp's states (dw)
// Bank $29.
constexpr uint32_t kDATA_298E23 = 0x298E23;  // the Angry Sun's states (dw)

// The Lakitu's Spiny egg palettes ($1FE9).
constexpr uint8_t kRedSpinyEggPalette = 0x03;
constexpr uint8_t kGreenSpinyEggPalette = 0x02;
// The Chain Chomp's chain links.
constexpr uint8_t kChainLinkTile = 0x9A;          // and $9B below it
constexpr uint8_t kChainLinkPalette = 0x05;       // until $0689 reaches $2F; then it flashes
constexpr uint8_t kChainLinkPropBase = 0x20;      // priority 2
// The giant ?-block.
constexpr uint8_t kGiantBlockProp = 0x21;         // priority 2, palette 0, second name table
// The outline platforms.
constexpr uint8_t kOutlinePlatformPropBase = 0x20;
constexpr uint8_t kOutlinePlatformSwitchProp = 0x44;  // the switching frame's third column
// The Angry Sun's rays.
constexpr uint8_t kAngrySunRayTile = 0xB0;        // USA/J1: the if arm (INC for the second)
constexpr uint8_t kAngrySunRayYFlip = 0x80;
// Sprite $B3's tile fix-up.
constexpr uint8_t kUnusedB3TileMask = 0x3F;
constexpr uint8_t kUnusedB3SecondTileBits = 0xC0;

// SMB3_OAMBuffer[n].field and SMB3_OAMTileSizeBuffer[n].Slot.
constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }

} // namespace

// ---------------------------------------------------------------------------
// $83, the Lakitu (the rest of it is unit g's)
// ---------------------------------------------------------------------------

// SMB3_NorSpr083_Lakitu_Status02_CODE_22BD73 ($22BD73; line 118804): RTL.
void LevelEngine::SMB3_NorSpr083_Lakitu_Status02_CODE_22BD73() {}

// SMB3_NorSpr083_Lakitu_Status02_CODE_22BD74 ($22BD74; line 118807): throw
// a Spiny egg (red, or green when $0563 is set) from a free slot 0-4.
void LevelEngine::SMB3_NorSpr083_Lakitu_Status02_CODE_22BD74() {
    LdyImm(0x04);
CODE_22BD76:
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (Z()) goto CODE_22BD7F;
    Dey();
    if (!N()) goto CODE_22BD76;
    return;
CODE_22BD7F:
    Sty(0x00);
    Ldx(0x00);
    CODE_279C97();
    Ldx(0x9B);
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    LdaImm(kRedSpinyEggPalette);
    Sta(0x1FE9 + y);
    LdaImm(0x00);
    CmpM(0x0563);
    LdaImm(Def::SpriteID_NorSpr084_RedSpinyEgg);
    if (C()) goto CODE_22BDA3;
    LdaImm(kGreenSpinyEggPalette);
    Sta(0x1FE9 + y);
    LdaImm(Def::SpriteID_NorSpr085_GreenSpinyEgg);
CODE_22BDA3:
    Sta(Ram::Level_NorSpr_SpriteID + y);
    // No SEC: the green egg (carry clear from the CMP) starts a pixel higher.
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sbc(0x0C);
    Sta(Ram::Level_NorSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_NorSpr_XPosHi + y);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + y);
    Lda(0x0781);
    Asl();
    Asl();
    Asl();
    Sta(0x00);
    Lda(0x68 + x);
    Lsr();
    LdaImm(0x10);
    if (!C()) goto CODE_22BDD4;
    LdaImm(0xF0);
CODE_22BDD4:
    Clc();
    AdcM(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + y);
}

// ---------------------------------------------------------------------------
// $89, the Chain Chomp
// ---------------------------------------------------------------------------

// SMB3_NorSpr089_ChainChomp_Status01_Main ($22CCBE; line 118871): the
// Chain Chomp's init -- the stake at its position, all four links on it,
// and its reach ($1CC8/$1CCD left and right, $1CD2/$1021 above).
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status01_Main() {
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0256 + x);
    Sta(0x025B + x);
    Sta(0x0260 + x);
    Sta(0x0265 + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x1CD7 + x);
    Sta(0x1CA0 + x);
    Sta(0x1CA5 + x);
    Sta(0x1CAA + x);
    Sta(0x1CAF + x);
    Sec();
    Sbc(0x2C);
    Sta(0x1CC8 + x);
    Clc();
    Adc(0x58);
    Sta(0x1CCD + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x026A + x);
    Sta(0x026F + x);
    Sta(0x0274 + x);
    Sta(0x0279 + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x1CDC + x);
    Sta(0x1CB4 + x);
    Sta(0x1CB9 + x);
    Sta(0x1CBE + x);
    Sta(0x1CC3 + x);
    Sec();
    Sbc(0x38);
    Sta(0x1CD2 + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(0x1021 + x);
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22CD16 ($22CD16; line 118916):
// the Chomp breaks free (sprite $4F) if one of the two free-Chomp slots is
// open -- the slot's 32-entry position trail starts at its screen position.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22CD16() {
    LdyImm(0x01);
CODE_22CD18:
    Lda(0x06B4 + y);
    if (Z()) goto CODE_22CD21;
    Dey();
    if (!N()) goto CODE_22CD18;
    return;
CODE_22CD21:
    LdaImm(Def::SpriteID_NorSpr04F_FreeChainChomp);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x04);
    Sta(0x1021 + x);
    LdaImm(0x01);
    Sta(0x06B4 + y);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x01);
    Tya();
    Sta(0x0771 + x);
    Lsr();
    Ror();
    Lsr();
    Lsr();
    Tax();
    LdyImm(0x1F);
CODE_22CD47:
    Lda(0x00);
    Sta(0x1C60 + x);
    Lda(0x01);
    Sta(0x1C20 + x);
    Inx();
    Dey();
    if (!N()) goto CODE_22CD47;
    Ldx(0x9B);
    LdaImm(0x00);
    Sta(0x0518 + x);
}

// SMB3_NorSpr089_ChainChomp_Status02_Main ($22CD5D; line 118958): the
// chain, then (unless frozen) the Chomp's interaction, its bite animation
// and its state.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_Main() {
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22D00D();
    Lda(0x9C);
    if (!Z()) return;
    CODE_279B70();
    CODE_279BCC();
    CODE_22D34B();
    IncM(0x1FD2 + x);
    IncM(0x4D + x);
    Lda(0x4D + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22CD82();
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22CD82 ($22CD82; line 118977):
// the state, through DATA_22CD88.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22CD82() {
    Lda(0x68 + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22CD88); i) {
        case 0: SMB3_NorSpr089_ChainChomp_Status02_CODE_22CD8E(); return;
        case 1: SMB3_NorSpr089_ChainChomp_Status02_CODE_22CDE0(); return;
        case 2: SMB3_NorSpr089_ChainChomp_Status02_CODE_22CF3A(); return;
        default: DispatchOverrun("DATA_22CD88", i);
    }
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22CD8E ($22CD8E; line 118986):
// state 0 -- lunge (toward the player when near, a random kind when far);
// the $32nd lunge breaks the chain.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22CD8E() {
    Lda(0x0518 + x);
    if (!Z()) return;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x03);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Php();
    if (!N()) goto CODE_22CDA3;
    Eor(0xFF);
CODE_22CDA3:
    Cmp(0x40);
    if (!C()) goto CODE_22CDAE;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x03);
    goto CODE_22CDB5;
CODE_22CDAE:
    Lsr();
    Lsr();
    Lsr();
    Lsr();
CODE_22CDB5:
    Sta(0x0776 + x);
    Tay();
    Lda(kDATA_21C480 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(kDATA_21C484 + y);
    Plp();
    if (!N()) goto CODE_22CDC9;
    Eor(0xFF);
    Clc();
    Adc(0x01);
CODE_22CDC9:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x28);
    Sta(0x0518 + x);
    IncM(0x68 + x);
    IncM(0x0689 + x);
    Lda(0x0689 + x);
    Cmp(0x32);
    if (!Z()) return;
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22CD16();
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22CDE0 ($22CDE0; line 119033):
// state 1 -- the lunge in flight: the links spread evenly between the stake
// and the Chomp, which is pulled back once it leaves its reach; when
// $0518 runs out, a random wait and the pull back toward the stake.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22CDE0() {
    Lda(0x0518 + x);
    if (!Z()) goto CODE_22CE03;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x3F);
    Ora(0x20);
    Sta(0x0518 + x);
    IncM(0x68 + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdyImm(0x08);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    CmpM(0x1CD7 + x);
    if (!C()) goto CODE_22CE00;
    LdyImm(0xF8);
CODE_22CE00:
    Sty(Ram::Level_NorSpr_XSpeed + x);
    return;
CODE_22CE03:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    CmpM(0x1CC8 + x);
    if (!C()) goto CODE_22CE1E;
    CmpM(0x1CCD + x);
    if (C()) goto CODE_22CE1E;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    CmpM(0x1CD2 + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    SbcM(0x1021 + x);
    if (!C()) goto CODE_22CE1E;
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22D10B();
    return;
CODE_22CE1E:
    IncM(0x004D + x);
    IncM(0x004D + x);
    // X: the stake-to-Chomp distance in fifths, the links at 1/5..4/5.
    LdaImm(0x04);
    Sta(0x03);
    Lda(0x1CD7 + x);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + x);
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22CF1F();
    Stz(0x01);
    Lda(0x00);
    Cmp(0x80);
    if (!C()) goto CODE_22CE3B;
    DecM(0x01);
CODE_22CE3B:
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x20);
    Clc();
    AdcM(0x00);
    Sta(0xD8);
    AdcM(0x00);
    Sta(0xDA);
    AdcM(0x00);
    Sta(0xDC);
    AdcM(0x00);
    Sta(0x00);
    Sep(0x20);
    Lda(0xD8);
    Sta(0x1CA0 + x);
    Lda(0xD9);
    Sta(0x0256 + x);
    Lda(0xDA);
    Sta(0x1CA5 + x);
    Lda(0xDB);
    Sta(0x025B + x);
    Lda(0xDC);
    Sta(0x1CAA + x);
    Lda(0xDD);
    Sta(0x0260 + x);
    Lda(0x00);
    Sta(0x1CAF + x);
    Lda(0x01);
    Sta(0x0265 + x);
    // And Y.
    LdaImm(0x05);
    Sta(0x03);
    Lda(0x1CDC + x);
    Sec();
    SbcM(Ram::Level_NorSpr_YPosLo + x);
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22CF1F();
    Stz(0x01);
    Lda(0x00);
    Cmp(0x80);
    if (!C()) goto CODE_22CE94;
    DecM(0x01);
CODE_22CE94:
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Rep(0x20);
    Clc();
    AdcM(0x00);
    Sta(0xD8);
    AdcM(0x00);
    Sta(0xDA);
    AdcM(0x00);
    Sta(0xDC);
    AdcM(0x00);
    Sta(0x00);
    Sep(0x20);
    Lda(0xD8);
    Sta(0x1CB4 + x);
    Lda(0xD9);
    Sta(0x026A + x);
    Lda(0xDA);
    Sta(0x1CB9 + x);
    Lda(0xDB);
    Sta(0x026F + x);
    Lda(0xDC);
    Sta(0x1CBE + x);
    Lda(0xDD);
    Sta(0x0274 + x);
    Lda(0x00);
    Sta(0x1CC3 + x);
    Lda(0x01);
    Sta(0x0279 + x);
    // The Chomp's four OAM entries shake a pixel right on alternate
    // frames. With a Y speed of $D0+ the offset is one byte on, so the
    // shake lands on the YDisp bytes instead (retail).
    Rep(0x30);
    Lda(0xC6 + x);
    Sta(0xC6 + x);
    Pha();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    And(0x00FF);
    Tay();
    Pla();
    Tax();
    Sep(0x20);
    Cpy(0x00D0);
    if (!C()) goto CODE_22CEED;
    Inx();
CODE_22CEED:
    LdyImm(0x0003);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
CODE_22CEF4:
    if (!C()) goto CODE_22CF13;
    Lda(Xd(0) + x);
    Clc();
    Adc(0x01);
    Sta(Xd(0) + x);
    Phx();
    Php();
    Rep(0x20);
    Txa();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Plp();
    Lda(Sz(0) + x);
    Adc(0x00);
    Sta(Sz(0) + x);
    Plx();
CODE_22CF13:
    Inx();
    Inx();
    Inx();
    Inx();
    Dey();
    if (!N()) goto CODE_22CEF4;
    Sep(0x10);
    Ldx(0x9B);
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22CF1F ($22CF1F; line 119200):
// A / ($03 + 1), rounded up, keeping A's sign (from the flags on entry).
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22CF1F() {
    Php();
    if (!N()) goto CODE_22CF27;
    Eor(0xFF);
    Clc();
    Adc(0x01);
CODE_22CF27:
    LdyImm(0xFF);
CODE_22CF29:
    SbcM(0x03);
    Iny();
    if (C()) goto CODE_22CF29;
    Tya();
    Plp();
    if (!N()) goto CODE_22CF37;
    Eor(0xFF);
    Clc();
    Adc(0x01);
CODE_22CF37:
    Sta(0x00);
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22CF3A ($22CF3A; line 119222):
// state 2 -- falling back to the ground and hopping about the stake (away
// from it when the player is near); back to state 0 when $0518 runs out
// with the player far.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22CF3A() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Adc(0x60);
    Cmp(0xC0);
    LdyImm(0x00);
    if (C()) goto CODE_22CF5B;
    IncM(0x4D + x);
    Lda(0x0518 + x);
    if (!Z()) goto CODE_22CF5A;
    LdaImm(0x00);
    Sta(0x0518 + x);
    Sta(0x68 + x);
    Sta(0x077B + x);
    return;
CODE_22CF5A:
    Iny();
CODE_22CF5B:
    Sty(0x0F);
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22D10B();
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
    Lda(0x077B + x);
    if (Z()) goto CODE_22CF95;
    // Once landed, the links sink two pixels a frame to the stake's Y.
    Lda(0x1CDC + x);
    Sta(0x00);
    LdyImm(0x03);
CODE_22CF72:
    Lda(0x026A + x);
    Xba();
    Lda(0x1CB4 + x);
    CmpM(0x00);
    if (C()) goto CODE_22CF8B;
    Rep(0x20);
    Adc(0x0002);
    Sep(0x20);
    Sta(0x1CB4 + x);
    Xba();
    Sta(0x026A + x);
CODE_22CF8B:
    Inx();
    Inx();
    Inx();
    Inx();
    Inx();
    Dey();
    if (!N()) goto CODE_22CF72;
    Ldx(0x9B);
CODE_22CF95:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    CmpM(0x1CDC + x);
    if (!C()) return;
    LdaImm(0x01);
    Sta(0x077B + x);
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Pha();
    CODE_278B67();
    Pla();
    Cmp(0x28);
    if (!C()) goto CODE_22CFB6;
    LdaImm(0xE8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x00);
    Sta(0x1FD2 + x);
CODE_22CFB6:
    LdaImm(0x03);
    Ldy(0x0F);
    if (Z()) goto CODE_22CFBE;
    LdaImm(0x00);
CODE_22CFBE:
    Sta(0x0776 + x);
    Lda(0x1FD2 + x);
    AndM(kDATA_21C490 + y);
    if (!Z()) goto CODE_22CFDD;
    Lda(kDATA_21C492 + y);
    Pha();
    Lda(0x1CD7 + x);
    CmpM(Ram::Level_NorSpr_XPosLo + x);
    if (C()) goto CODE_22CFDA;
    Pla();
    Eor(0xFF);
    Adc(0x01);
    Pha();
CODE_22CFDA:
    Pla();
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_22CFDD:
    Lda(Ram::Global_RandomByte02 + x);
    And(0xD5);
    if (!Z()) goto CODE_22CFE8;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_22CFE8:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Ldy(0x0679 + x);
    if (!Z()) goto CODE_22CFF6;
    CmpM(0x1CC8 + x);
    if (!C()) goto CODE_22CFFB;
    return;  // BCS CODE_22D00C: always taken
CODE_22CFF6:
    CmpM(0x1CCD + x);
    if (!C()) return;
CODE_22CFFB:
    Ldy(0x0F);
    Lda(kDATA_21C492 + y);
    if (!C()) goto CODE_22D007;
    Eor(0xFF);
    Clc();
    Adc(0x01);
CODE_22D007:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22D10B();
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22D00D ($22D00D; line 119340):
// the Chomp's own draw (CODE_22CBA6), then its four chain links below the
// Chomp's OAM, unless the Chomp is more than $C0 lines off the screen.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22D00D() {
    CODE_22CBA6();
    Lda(0x0543);
    Sta(0xD8);
    Lda(0x0542);
    Sta(0xD9);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0xD8);
    Pha();
    Lda(0xC6 + x);
    Clc();
    Adc(0x0030);
    Sta(0xC6 + x);
    Pla();
    Cmp(0x00C0);
    if (!C()) goto CODE_22D03B;
    Cmp(0xFFC0);
    if (C()) goto CODE_22D03B;
    Sep(0x20);
    return;
CODE_22D03B:
    Sep(0x20);
    LdaImm(0x03);
    Sta(0x0F);
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22D041();
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22D041 ($22D041; line 119369):
// link $0F (3 down to 0): two 8x8 tiles, each hidden when off the screen,
// eight bytes lower in OAM than the last.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22D041() {
CODE_22D041:
    Lda(0x0F);
    Asl();
    Asl();
    AdcM(0x0F);
    AdcM(0x9B);
    Tay();
    Lda(0x0542);
    Sta(0xDB);
    Lda(0x0543);
    Sta(0xDA);
    Lda(0x026A + y);
    Xba();
    Lda(0x1CB4 + y);
    Rep(0x20);
    Sec();
    SbcM(0xDA);
    Clc();
    Adc(0x0004);
    Sta(0xDA);
    Clc();
    Adc(0x0008);
    Sta(0xDC);
    Sep(0x20);
    Sta(0x00);
    Lda(0x0256 + y);
    Xba();
    Lda(0x1CA0 + y);
    Rep(0x20);
    Clc();
    Adc(0x0004);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Sep(0x20);
    Sta(0x01);
    Rep(0x30);
    Lda(0xC6 + x);
    Sec();
    Sbc(0x0008);
    Sta(0xC6 + x);
    Tay();
    Sep(0x20);
    Rep(0x20);
    Lda(0xDA);
    Cmp(0x00C0);
    if (!C()) goto CODE_22D0A4;
    Cmp(0xFFE0);
    if (C()) goto CODE_22D0A4;
    goto CODE_22D0AB;
CODE_22D0A4:
    Sep(0x20);
    Lda(0xDA);
    Sta(Yd(0) + y);
CODE_22D0AB:
    Rep(0x20);
    Lda(0xDC);
    Cmp(0x00C0);
    if (!C()) goto CODE_22D0BB;
    Cmp(0xFFE0);
    if (C()) goto CODE_22D0BB;
    goto CODE_22D0C2;
CODE_22D0BB:
    Sep(0x20);
    Lda(0xDC);
    Sta(Yd(1) + y);
CODE_22D0C2:
    Sep(0x20);
    Lda(0x01);
    Sta(Xd(0) + y);
    Sta(Xd(1) + y);
    LdaImm(kChainLinkTile);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    Lda(0x0689 + x);
    Cmp(0x2F);
    LdaImm(kChainLinkPalette);
    if (!C()) goto CODE_22D0E4;
    Lda(0x0565);
    Lsr();
    And(0x03);
CODE_22D0E4:
    Asl();
    Ora(kChainLinkPropBase);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(Sz(0) + y);
    Sta(Sz(1) + y);
    Sep(0x10);
    DecM(0x0F);
    if (N()) goto CODE_22D108;
    goto CODE_22D041;  // BRL
CODE_22D108:
    Ldx(0x9B);
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22D10B ($22D10B; line 119477):
// move the Chomp; the links follow in X (CODE_22D129/CODE_22D1AF), each
// only once it is further than its slack from the one before.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22D10B() {
    CODE_27A7E5();
    Sta(0x00);
    CODE_27A7F0();
    Sta(0x01);
    Stz(0x02);
    Cmp(0x80);
    if (!C()) goto CODE_22D11F;
    DecM(0x02);
CODE_22D11F:
    Ldy(0x0776 + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) goto CODE_22D129;
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22D1AF();
    return;
CODE_22D129:
    // Four unrolled steps in the listing: link k's X ($1CA0 + 5k, high byte
    // $0256 + 5k) against the Chomp's (k = 0) or link k - 1's.
    for (uint32_t k = 0; k < 4; ++k) {
        Lda(0x1CA0 + 5 * k + x);
        Clc();
        AdcM(kDATA_21C48C + y);
        CmpM(k == 0 ? Ram::Level_NorSpr_XPosLo + x : 0x1CA0 + 5 * (k - 1) + x);
        if (C()) break;  // BCS CODE_22D1AC
        Lda(0x0256 + 5 * k + x);
        Xba();
        Lda(0x1CA0 + 5 * k + x);
        Rep(0x20);
        Clc();
        AdcM(0x01);
        Sep(0x20);
        Sta(0x1CA0 + 5 * k + x);
        Xba();
        Sta(0x0256 + 5 * k + x);
    }
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22D232();  // CODE_22D1AC: JMP
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22D1AF ($22D1AF; line 119556):
// the links in X, moving left.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22D1AF() {
    for (uint32_t k = 0; k < 4; ++k) {
        Lda(0x1CA0 + 5 * k + x);
        Sec();
        SbcM(kDATA_21C48C + y);
        CmpM(k == 0 ? Ram::Level_NorSpr_XPosLo + x : 0x1CA0 + 5 * (k - 1) + x);
        if (!C()) break;  // BCC CODE_22D232
        Lda(0x0256 + 5 * k + x);
        Xba();
        Lda(0x1CA0 + 5 * k + x);
        Rep(0x20);
        Clc();
        AdcM(0x01);
        Sep(0x20);
        Sta(0x1CA0 + 5 * k + x);
        Xba();
        Sta(0x0256 + 5 * k + x);
    }
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22D232();
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22D232 ($22D232; line 119617):
// the links in Y, moving down (up: CODE_22D2C7).
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22D232() {
    Stz(0x01);
    Lda(0x00);
    Cmp(0x80);
    if (!C()) goto CODE_22D23C;
    DecM(0x01);
CODE_22D23C:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_22D243;
    SMB3_NorSpr089_ChainChomp_Status02_CODE_22D2C7();
    return;
CODE_22D243:
    // Unrolled four times: link k's Y ($1CB4 + 5k, high byte $026A + 5k).
    for (uint32_t k = 0; k < 4; ++k) {
        Lda(0x1CB4 + 5 * k + x);
        Clc();
        AdcM(kDATA_21C488 + y);
        CmpM(k == 0 ? Ram::Level_NorSpr_YPosLo + x : 0x1CB4 + 5 * (k - 1) + x);
        if (C()) return;  // BCS CODE_22D2C6
        Lda(0x026A + 5 * k + x);
        Xba();
        Lda(0x1CB4 + 5 * k + x);
        Rep(0x20);
        Clc();
        AdcM(0x00);
        Sep(0x20);
        Sta(0x1CB4 + 5 * k + x);
        Xba();
        Sta(0x026A + 5 * k + x);
    }
}

// SMB3_NorSpr089_ChainChomp_Status02_CODE_22D2C7 ($22D2C7; line 119692):
// the links in Y, moving up.
void LevelEngine::SMB3_NorSpr089_ChainChomp_Status02_CODE_22D2C7() {
    for (uint32_t k = 0; k < 4; ++k) {
        Lda(0x1CB4 + 5 * k + x);
        Sec();
        SbcM(kDATA_21C488 + y);
        CmpM(k == 0 ? Ram::Level_NorSpr_YPosLo + x : 0x1CB4 + 5 * (k - 1) + x);
        if (!C()) return;  // BCC CODE_22D34A
        Lda(0x026A + 5 * k + x);
        Xba();
        Lda(0x1CB4 + 5 * k + x);
        Rep(0x20);
        Clc();
        AdcM(0x00);
        Sep(0x20);
        Sta(0x1CB4 + 5 * k + x);
        Xba();
        Sta(0x026A + 5 * k + x);
    }
}

// ---------------------------------------------------------------------------
// $8A, the normal Thwomp (its init and drawing are unit a's)
// ---------------------------------------------------------------------------

// SMB3_NorSpr08A_NormalThwomp_Status02_Main ($22B401; line 119765): draw,
// then (alive and not frozen) interact and run the state.
void LevelEngine::SMB3_NorSpr08A_NormalThwomp_Status02_Main() {
    CODE_22B489();
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!Z()) return;  // CODE_22B400: RTL
    Lda(0x9C);
    if (!Z()) return;
    CODE_279BC4();
    CODE_279B70();
    SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B41B();
}

// SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B41B ($22B41B; line
// 119778): the state, through DATA_22B421.
void LevelEngine::SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B41B() {
    Lda(Ram::NorSpr08A_NormalThwomp_CurrentState + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_22B421); i) {
        case 0: SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B427(); return;
        case 1: SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B43F(); return;
        case 2: SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B472(); return;
        default: DispatchOverrun("DATA_22B421", i);
    }
}

// SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B427 ($22B427; line
// 119787): state 0 -- wait for the player within $24 pixels.
void LevelEngine::SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B427() {
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) return;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Clc();
    Adc(0x24);
    Cmp(0x50);
    if (C()) return;
    IncM(Ram::NorSpr08A_NormalThwomp_CurrentState + x);
    Stz(Ram::Level_NorSpr_YSpeed + x);
}

// SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B43F ($22B43F; line
// 119801): state 1 -- fall (up to $70); on landing, shake the screen and
// wait $40 frames.
void LevelEngine::SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B43F() {
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x70);
    if (C()) goto CODE_22B44D;
    Adc(0x04);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_22B44D:
    CODE_278B93();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    CODE_278B67();
    LdaImm(0x18);
    Sta(Ram::Level_ShakeLayer1Timer);
    LdaImm(Def::Define_SMAS_Sound0063_BulletShoot);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x0C);
    Sta(Ram::NorSpr08A_NormalThwomp_DisplaySmokeTimer + x);
    LdaImm(0x40);
    Sta(Ram::NorSpr08A_NormalThwomp_WaitBeforeRising + x);
    IncM(Ram::NorSpr08A_NormalThwomp_CurrentState + x);
}

// SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B472 ($22B472; line
// 119826): state 2 -- rise back to its starting Y.
void LevelEngine::SMB3_NorSpr08A_NormalThwomp_Status02_CODE_22B472() {
    Lda(Ram::NorSpr08A_NormalThwomp_WaitBeforeRising + x);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    CmpM(Ram::NorSpr08A_NormalThwomp_InitialYPosLo + x);
    if (!Z()) goto CODE_22B480;
    Stz(Ram::NorSpr08A_NormalThwomp_CurrentState + x);
    return;
CODE_22B480:
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7E5();
}

// ---------------------------------------------------------------------------
// $90-$93, the pea platforms
// ---------------------------------------------------------------------------

// SMB3_NorSprXXX_RotatingPeaPlatform_Status01_Entry2 ($2993A4; line
// 119851): the counterclockwise one ($93) -- $0679 = 2, then the init.
void LevelEngine::SMB3_NorSprXXX_RotatingPeaPlatform_Status01_Entry2() {
    LdaImm(0x02);
    Sta(0x0679 + x);
    SMB3_NorSprXXX_RotatingPeaPlatform_Status01_Main();
}

// SMB3_NorSprXXX_RotatingPeaPlatform_Status01_Main ($2993A9; line 119854):
// the pea platforms' init -- no angle, no spin, $0C pixels up.
void LevelEngine::SMB3_NorSprXXX_RotatingPeaPlatform_Status01_Main() {
    LdaImm(0x00);
    Sta(0x94 + x);
    Sta(Ram::NorSprXXX_RotatingPeaPlatform_AngularSpeed + x);
    Sta(0x1021 + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x0C);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
}

// SMB3_NorSprXXX_RotatingPeaPlatform_Status02_AutoRotatingPeaPlatformEntry
// ($2993C0; line 119880): the auto-rotating one ($91) spins at $30.
void LevelEngine::SMB3_NorSprXXX_RotatingPeaPlatform_Status02_AutoRotatingPeaPlatformEntry() {
    LdaImm(0x30);
    Sta(Ram::NorSprXXX_RotatingPeaPlatform_AngularSpeed + x);
    SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_2993C4();
}

// SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_2993C4 ($2993C4; line
// 119883): rotate, place and draw the peas, then the player on them.
void LevelEngine::SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_2993C4() {
    CODE_2997CF();
    CODE_2995F3();
    CODE_2996A7();
    SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_299431();  // JMP
}

// SMB3_NorSprXXX_RotatingPeaPlatform_Status02_Main ($2993D0; line 119889):
// the clockwise/counterclockwise ones ($92/$93) -- alternate spinning up
// to DATA_21C626 and back down, a phase at a time.
void LevelEngine::SMB3_NorSprXXX_RotatingPeaPlatform_Status02_Main() {
    SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_2993C4();
    Lda(0x9C);
    if (!Z()) return;
    Lda(Ram::NorSprXXX_RotatingPeaPlatform_CurrentRotationState + x);
    And(0x01);
    OraM(0x0679 + x);
    Tay();
    Lda(Ram::NorSprXXX_RotatingPeaPlatform_PhaseTimer + x);
    if (!Z()) goto CODE_2993ED;
    Lda(kDATA_21C61E + y);
    Sta(Ram::NorSprXXX_RotatingPeaPlatform_PhaseTimer + x);
    IncM(Ram::NorSprXXX_RotatingPeaPlatform_CurrentRotationState + x);
CODE_2993ED:
    And(0x00);
    if (!Z()) return;  // never (AND #$00)
    Lda(Ram::NorSprXXX_RotatingPeaPlatform_AngularSpeed + x);
    CmpM(kDATA_21C626 + y);
    if (Z()) return;
    Clc();
    AdcM(kDATA_21C622 + y);
    Sta(Ram::NorSprXXX_RotatingPeaPlatform_AngularSpeed + x);
}

// SMB3_NorSprXXX_RotatingPeaPlatform_Status02_WeightedPeaPlatformEntry
// ($2993FF; line 119914): the weighted one ($90). Its sway speed is worked
// out and then zeroed before anything reads it (retail).
void LevelEngine::SMB3_NorSprXXX_RotatingPeaPlatform_Status02_WeightedPeaPlatformEntry() {
    Lda(Ram::NorSprXXX_RotatingPeaPlatform_PhaseTimer + x);
    if (!Z()) goto CODE_299427;
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) goto CODE_299427;
    Ldy(0x1021 + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21C649 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C64B + y);
    if (!Z()) goto CODE_299427;
    Lda(0x1021 + x);
    Eor(0x01);
    Sta(0x1021 + x);
    LdaImm(0xA0);
    Sta(Ram::NorSprXXX_RotatingPeaPlatform_PhaseTimer + x);
CODE_299427:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_2995B8();
    CODE_2996A7();
    SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_299431();
}

// SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_299431 ($299431; line
// 119937): the player against the seven peas (6 is the centre, at $D8; the
// others' OAM at $DA + 4n) -- standing on one, riding or tipping it.
void LevelEngine::SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_299431() {
    CODE_279BC8();
    Lda(0x0583);
    if (!Z()) goto CODE_2994A0;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Sec();
    Sbc(Def::SpriteID_NorSpr090_WeightedPeaPlatform);
    Sta(0x0E);
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_2994A0;
    LdyImm(0x06);
CODE_29944A:
    Sty(0x00);
    Cpy(0x06);
    if (!Z()) goto CODE_299456;
    Rep(0x20);
    Lda(0xD8);
    goto CODE_299461;
CODE_299456:
    Rep(0x20);
    Tya();
    And(0x00FF);
    Asl();
    Asl();
    Clc();
    AdcM(0xDA);
CODE_299461:
    Sta(0x0F);
    Sep(0x20);
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(0x0543);
    Clc();
    Adc(0x18);
    Ldy(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_299475;
    Sec();
    Sbc(0x10);
CODE_299475:
    Rep(0x10);
    Ldy(0x0F);
    Sec();
    SbcM(Yd(0) + y);
    Cmp(0x09);
    if (C()) goto CODE_299499;
    Lda(Ram::Level_Player_XPosHi);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosHi + x);
    if (!Z()) goto CODE_299499;
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(0x0210);
    Clc();
    Adc(0x08);
    Sec();
    SbcM(Xd(0) + y);
    Cmp(0x09);
    if (!C()) goto CODE_2994A3;
CODE_299499:
    Sep(0x30);
    Ldy(0x00);
    Dey();
    if (!N()) goto CODE_29944A;
CODE_2994A0:
    Sep(0x30);
    return;
CODE_2994A3:
    Lda(Ram::Level_Player_DeathState);
    if (!Z()) goto CODE_2994A0;
    Lda(Yd(0) + y);
    Cmp(0xF0);
    if (Z()) goto CODE_299499;
    Sep(0x10);
    Lda(0x0E);
    if (Z()) goto CODE_29951F;
    Lda(Ram::NorSprXXX_RotatingPeaPlatform_AngularSpeed + x);
    if (!Z()) goto CODE_2994E3;
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_2994C1;
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
    return;
CODE_2994C1:
    Lda(Ram::Global_ControllerHold1);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8));
    if (!Z()) goto CODE_2994D3;
    Lda(Ram::Level_Player_XSpeed);
    if (Z()) goto CODE_2994D3;
    if (!N()) goto CODE_2994D1;
    IncM(Ram::Level_Player_XSpeed);
    IncM(Ram::Level_Player_XSpeed);
CODE_2994D1:
    DecM(Ram::Level_Player_XSpeed);
CODE_2994D3:
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
    Sta(0xA6);
    SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_299596();
    LdaImm(0x10);
    Sta(0x101F);
    return;
CODE_2994E3:
    // A spinning platform flings the player along the pea's motion ($04/$05).
    Lda(Ram::NorSprXXX_RotatingPeaPlatform_AngularSpeed + x);
    Ldy(0x00);
    Cpy(0x04);
    if (!C()) goto CODE_2994ED;
    Eor(0x80);
CODE_2994ED:
    Asl();
    if (C()) goto CODE_299511;
    Lda(0x05);
    Asl();
    Asl();
    Asl();
    Sta(Ram::Level_Player_YSpeed);
    Lda(0x04);
    Eor(0xFF);
    SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_2994FB();
    return;
CODE_299511:
    Lda(0x04);
    SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_2994FB();
    Lda(0x05);
    Asl();
    Asl();
    Asl();
    Sta(Ram::Level_Player_YSpeed);
    return;
CODE_29951F:
    // The weighted platform: the player's weight tips it.
    Ldy(0x00);
    Lda(0x94 + x);
    Cmp(0x10);
    if (!C()) goto CODE_299530;
    Cmp(0x30);
    if (C()) goto CODE_299530;
    Tya();
    Clc();
    Adc(0x07);
    Tay();
CODE_299530:
    Lda(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_29953A;
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_29954B;
CODE_29953A:
    Lda(kDATA_21C63B + y);
    Ldy(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_299546;
    SMB3_UnnecessaryInvertARt_Main();
    Asl();
CODE_299546:
    Clc();
    AdcM(Ram::NorSprXXX_RotatingPeaPlatform_AngularSpeed + x);
    Sta(Ram::NorSprXXX_RotatingPeaPlatform_AngularSpeed + x);
CODE_29954B:
    Lda(0x04);
    EorM(0x05);
    if (!N()) goto CODE_299557;
    Lda(0x04);
    if (!N()) goto CODE_29955B;
    goto CODE_29955F;  // BMI: always taken
CODE_299557:
    Lda(0x04);
    if (!N()) goto CODE_29955F;
CODE_29955B:
    SMB3_UnnecessaryInvertARt_Main();
CODE_29955F:
    Ldy(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_29956F;
    SMB3_UnnecessaryInvertARt_Main();
    Asl();
    Sta(Ram::Level_Player_XSpeed);
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
    return;
CODE_29956F:
    LdyImm(0x20);
    Sta(0x00);
    AslM(0x00);
    Ror();
    Clc();
    AdcM(Ram::Level_Player_XSpeed);
    Clc();
    AdcM(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_29958C;
    SMB3_UnnecessaryInvertARt_Main();
    LdyImm(0xE0);
CODE_29958C:
    Cmp(0x20);
    if (!C()) goto CODE_299592;
    Sty(Ram::Level_Player_XSpeed);
CODE_299592:
    LdaImm(0x10);
    Sta(Ram::Level_Player_YSpeed);
    SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_299596();
}

// SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_2994FB ($2994FB; line
// 120058): the player's X speed = A * 8, clamped to +/-$40.
void LevelEngine::SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_2994FB() {
    Asl();
    Asl();
    Asl();
    if (!N()) goto CODE_299508;
    Cmp(0xC0);
    if (C()) goto CODE_29950E;
    LdaImm(0xC0);
    goto CODE_29950E;  // BNE: always taken
CODE_299508:
    Cmp(0x40);
    if (!C()) goto CODE_29950E;
    LdaImm(0x40);
CODE_29950E:
    Sta(Ram::Level_Player_XSpeed);
}

// SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_299596 ($299596; line
// 120156): stand the player on pea $0F.
void LevelEngine::SMB3_NorSprXXX_RotatingPeaPlatform_Status02_CODE_299596() {
    Lda(Ram::Level_Player_YPosLo);
    Pha();
    Rep(0x10);
    Ldy(0x0F);
    Lda(Yd(0) + y);
    Sep(0x10);
    Clc();
    AdcM(0x0543);
    Sec();
    Sbc(0x18);
    Sta(Ram::Level_Player_YPosLo);
    Pla();
    CmpM(Ram::Level_Player_YPosLo);
    if (C()) goto CODE_2995B2;
    DecM(Ram::Level_Player_YPosHi);
CODE_2995B2:
    LdaImm(0x08);
    Sta(0x101F);
}

// ---------------------------------------------------------------------------
// $94-$9A, the giant ?-blocks
// ---------------------------------------------------------------------------

// SMB3_NorSprXXX_GiantQuestionMarkBlock_Status01_Main ($299873; line
// 120190): a pixel up; already hit (this screen's $07E3 bit) = the empty
// frame.
void LevelEngine::SMB3_NorSprXXX_GiantQuestionMarkBlock_Status01_Main() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    if (!Z()) goto CODE_299879;
    DecM(Ram::Level_NorSpr_YPosHi + x);
CODE_299879:
    DecM(Ram::Level_NorSpr_YPosLo + x);
    Ldy(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::NorSprXXX_GiantQuestionMarkBlock_BlockHitFlags);
    AndM(kDATA_21C661 + y);
    if (Z()) return;
    IncM(Ram::NorSprXXX_GiantQuestionMarkBlock_AnimationFrame + x);
}

// SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_Main ($299889; line
// 120219): draw; the three 1-ups' remaining two; the bump; the player on
// top, underneath (hitting it) or at its sides.
void LevelEngine::SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_Main() {
    CODE_279BC4();
    SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299994();
    Lda(0x9C);
    if (!Z()) return;  // SMB3_NorSprXXX_GiantQuestionMarkBlock_Status01_CODE_299888: RTL
    Lda(Ram::NorSprXXX_GiantQuestionMarkBlock_NumberOfItemsToSpawn + x);
    if (Z()) goto CODE_2998AC;
    Lda(0x0520 + x);
    if (!Z()) goto CODE_2998AC;
    LdyImm(0x04);
CODE_29989F:
    // BNE, not BPL: with slots 1-4 all busy, slot 0 is taken regardless.
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (Z()) goto CODE_2998A7;
    Dey();
    if (!Z()) goto CODE_29989F;
CODE_2998A7:
    SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299959();
    DecM(Ram::NorSprXXX_GiantQuestionMarkBlock_NumberOfItemsToSpawn + x);
CODE_2998AC:
    Ldy(0x0518 + x);
    Lda(kDATA_21C669 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7D9();
    CODE_27A313();
    if (!C()) return;  // CODE_299928: RTL
    Lda(Ram::Level_Player_OnScreenYPos);
    Clc();
    Adc(0x18);
    CmpM(Ram::Level_NorSpr_OnScreenYPos + x);
    if (C()) goto CODE_2998ED;
    Lda(Ram::Level_Player_YSpeed);
    if (N()) return;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x1F);
    Sta(Ram::Level_Player_YPosLo);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_Player_YPosHi);
    LdyImm(0x00);
    Sty(0xA6);
    Lda(0x074D);
    if (!N()) goto CODE_2998E2;
    Dey();
CODE_2998E2:
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_Player_XPosLo);
    Tya();
    AdcM(Ram::Level_Player_XPosHi);
    Sta(Ram::Level_Player_XPosHi);
    return;
CODE_2998ED:
    LdaImm(0xE8);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_2998F8;
    Ldy(0x056F);
    if (Z()) goto CODE_2998FA;
CODE_2998F8:
    LdaImm(0xF8);
CODE_2998FA:
    Clc();
    AdcM(Ram::Level_Player_OnScreenYPos);
    CmpM(Ram::Level_NorSpr_OnScreenYPos + x);
    if (!C()) { SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299912(); return; }
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) return;
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x10);
    Sta(Ram::Level_Player_YSpeed);
    SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_29992B();
}

// SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299912 ($299912;
// line 120296): the player at a side -- pushed out unless walking away.
void LevelEngine::SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299912() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Iny();
    Lda(Ram::Global_ControllerHold1);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8));
    Sta(0x00);
    LdaImm(0x00);
    CpyM(0x00);
    if (!Z()) goto CODE_299926;
    // Glitch (retail): `LDA.w DATA_299929-$01,y` under DB = $21 reads
    // $21:9928+Y ($B1 or $FD), not the table's $04/$FC, so the player can
    // be pulled into the block from the right.
    Lda(kDATA_299929_InBank21 + y);
CODE_299926:
    Sta(Ram::Level_Player_XSpeed);
}

// SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_29992B ($29992B;
// line 120314): hit from below -- the item (three 1-ups for $94), the
// screen shakes, and this screen's hit bit is set.
void LevelEngine::SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_29992B() {
    Lda(Ram::NorSprXXX_GiantQuestionMarkBlock_AnimationFrame + x);
    if (!Z()) return;
    PickupHitSprite(kPickupGiantBlock, x); // not in the cartridge: the check catalogue
    LdyImm(0x05);
    SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299959();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr094_GiantQuestionMarkBlockWithThree1ups);
    if (!Z()) goto CODE_299940;
    LdaImm(0x02);
    Sta(Ram::NorSprXXX_GiantQuestionMarkBlock_NumberOfItemsToSpawn + x);
CODE_299940:
    LdaImm(0x40);
    Sta(Ram::Level_ShakeLayer1Timer);
    LdaImm(0x0A);
    Sta(0x0518 + x);
    IncM(Ram::NorSprXXX_GiantQuestionMarkBlock_AnimationFrame + x);
    Ldy(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::NorSprXXX_GiantQuestionMarkBlock_BlockHitFlags);
    OraM(kDATA_21C661 + y);
    Sta(Ram::NorSprXXX_GiantQuestionMarkBlock_BlockHitFlags);
}

// SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299959 ($299959;
// line 120337): the block's item into slot Y, rising out of its middle.
void LevelEngine::SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299959() {
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_NorSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_NorSpr_YPosHi + y);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Tax();
    Lda(kDATA_21C673 - Def::SpriteID_NorSpr094_GiantQuestionMarkBlockWithThree1ups + x);
    Sta(Ram::Level_NorSpr_SpriteID + y);
    Lda(kDATA_21C67A - Def::SpriteID_NorSpr094_GiantQuestionMarkBlockWithThree1ups + x);
    Sta(0x0586);
    LdaImm(0x01);
    Sta(0x057D);
    Ldx(0x9B);
    LdaImm(0x50);
    Sta(0x0520 + x);
}

// SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299994 ($299994;
// line 120364): draw the block -- four 8x16 columns (DATA_21C681/689,
// hit or not) over two OAM allocations, and while an item rises out of it
// ($0520), its right half moved to OAM $0C-$0F with the rows under the
// item hidden.
void LevelEngine::SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299994() {
    CODE_279DF9();
    Ldx(0x9B);
    Rep(0x10);
    Ldy(0xC6 + x);
    Sty(0x0A);
    Lda(0x07);
    Sta(0x0E);
    Lda(Ram::NorSprXXX_GiantQuestionMarkBlock_AnimationFrame + x);
    LdxImm(0x0006);
    Cmp(0x00);
    if (Z()) goto CODE_2999AF;
    Inx();
CODE_2999AF:
    SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_2999AF();  // (falls through)
}

// SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_2999AF ($2999AF;
// line 120377): the column loop (the listing's JMPs back here).
void LevelEngine::SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_2999AF() {
CODE_2999AF:
    AslM(0x0E);
    if (C()) goto CODE_2999D7;
    Lda(0x04);
    Sta(0x0F);
    Lda(0x00);
    LsrM(0x0F);
    if (C()) goto CODE_2999C6;
    Sta(Yd(0) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(1) + y);
CODE_2999C6:
    Lda(0x00);
    LsrM(0x0F);
    if (C()) goto CODE_2999D7;
    Adc(0x10);
    Sta(Yd(2) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(3) + y);
CODE_2999D7:
    Lda(kDATA_21C681 + x);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    Lda(kDATA_21C689 + x);
    Sta(Tl(2) + y);
    Ina();
    Sta(Tl(3) + y);
    LdaImm(kGiantBlockProp);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    Sta(Pr(2) + y);
    Sta(Pr(3) + y);
    Lda(0x01);
    Sta(Xd(0) + y);
    Sta(Xd(1) + y);
    Sta(Xd(2) + y);
    Sta(Xd(3) + y);
    Clc();
    Adc(0x08);
    Sta(0x01);
    Rep(0x20);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x0000);
    Sta(Sz(0) + y);
    Sta(Sz(2) + y);
    Ply();
    Tya();
    Clc();
    Adc(0x0010);
    Tay();
    Sep(0x20);
    Dex();
    Dex();
    if (N()) goto CODE_299A48;
    Cpx(0x0002);
    if (!C()) goto CODE_299A31;
    goto CODE_2999AF;
CODE_299A31:
    // The second half: a new OAM allocation.
    Sep(0x10);
    Phx();
    Ldx(0x9B);
    CODE_27A19E();
    Plx();
    Ldy(0x9B);
    Rep(0x30);
    Lda(0x00C6 + y);
    Tay();
    Sep(0x20);
    goto CODE_2999AF;
CODE_299A48:
    Sep(0x10);
    Ldx(0x9B);
    Lda(0x0520 + x);
    if (Z()) goto CODE_299A95;
    Rep(0x10);
    Ldy(0x0A);
    LdxImm(0x0000);
CODE_299A58:
    Rep(0x20);
    Lda(Xd(4) + y);
    Sta(Xd(0x0C) + x);
    Iny();
    Iny();
    Inx();
    Inx();
    Cpx(0x0010);
    if (C()) goto CODE_299A76;
    Cpx(0x0008);
    if (!Z()) goto CODE_299A58;
    Tya();
    Clc();
    Adc(0x0008);
    Tay();
    if (!Z()) goto CODE_299A58;
CODE_299A76:
    LdaImm(0x0000);
    Sta(Sz(0x0C));
    Sta(Sz(0x0D));
    Sta(Sz(0x0E));
    Sta(Sz(0x0F));
    Sep(0x20);
    LdaImm(0xF0);
    Sta(0x07FD + y);
    Sta(0x07F9 + y);
    Sta(Yd(3) + y);
    Sta(Yd(2) + y);
CODE_299A95:
    Sep(0x10);
    Ldx(0x9B);
}

// ---------------------------------------------------------------------------
// $9F, the Parabuzzy
// ---------------------------------------------------------------------------

// SMB3_NorSpr09F_Parabuzzy_Status01_Main ($2992D4; line 120698): fly
// toward the player.
void LevelEngine::SMB3_NorSpr09F_Parabuzzy_Status01_Main() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C61C + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr09F_Parabuzzy_Status02_Main ($2992DE; line 120713): the
// Parabuzzy -- a rideable flyer that sinks under the player and rises
// back ($0797 = the player standing on it).
void LevelEngine::SMB3_NorSpr09F_Parabuzzy_Status02_Main() {
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) goto CODE_2992E6;
    SMB3_UnnecessaryInvertARt_Main();
CODE_2992E6:
    Cmp(0x10);
    LdaImm(0x01);
    if (!C()) goto CODE_2992EE;
    Adc(0x00);
CODE_2992EE:
    Sta(0x1FE9 + x);
    CODE_279BC4();
    CODE_2992C8();
    Lda(Ram::NorSpr09F_Parabuzzy_AnimationFrameCounter + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(Ram::NorSpr09F_Parabuzzy_AnimationFrame + x);
    CODE_279EBC();
    Lda(0x9C);
    if (!Z()) return;  // SMB3_NorSpr09F_Parabuzzy_Status01_CODE_2992DD: RTL
    IncM(Ram::NorSpr09F_Parabuzzy_AnimationFrameCounter + x);
    CODE_27A7E5();
    CODE_27A7F0();
    Lda(0x0797 + x);
    Sta(0x1CEF);
    IncM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    CODE_279B70();
    DecM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    Lda(0x0797 + x);
    if (Z()) goto CODE_299397;
    CmpM(0x1CEF);
    if (Z()) goto CODE_29933A;
    LdaImm(0x0C);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_299338;
    LdaImm(0x14);
CODE_299338:
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_29933A:
    IncM(Ram::NorSpr09F_Parabuzzy_AnimationFrameCounter + x);
    IncM(Ram::NorSpr09F_Parabuzzy_AnimationFrameCounter + x);
    LdaImm(0xF4);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_299348;
    LdaImm(0xF0);
CODE_299348:
    CmpM(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_299350;
    DecM(Ram::Level_NorSpr_YSpeed + x);
    DecM(Ram::Level_NorSpr_YSpeed + x);
CODE_299350:
    IncM(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x05);
    Sta(0x101F);
    Lda(Ram::Level_Player_YSpeed);
    if (N()) return;
    LdyImm(0x00);
    Lda(0x074D);
    if (!N()) goto CODE_299363;
    Dey();
CODE_299363:
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_Player_XPosLo);
    Tya();
    AdcM(Ram::Level_Player_XPosHi);
    Sta(Ram::Level_Player_XPosHi);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x1B);
    Sta(Ram::Level_Player_YPosLo);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_Player_YPosHi);
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
    Sta(0xA6);
    Lda(Ram::Global_ControllerHold1);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8));
    if (!Z()) return;
    CODE_279DDA();
    Lda(Ram::Level_Player_XSpeed);
    if (Z()) return;
    if (!N()) goto CODE_299394;
    IncM(Ram::Level_Player_XSpeed);
    IncM(Ram::Level_Player_XSpeed);
CODE_299394:
    DecM(Ram::Level_Player_XSpeed);
    return;
CODE_299397:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (Z()) return;
    if (!N()) goto CODE_2993A1;
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_2993A1:
    DecM(Ram::Level_NorSpr_YSpeed + x);
}

// ---------------------------------------------------------------------------
// $A8/$A9, the outline platforms (spawned by CODE_27xxxx in unit 27b)
// ---------------------------------------------------------------------------

// SMB3_NorSprXXX_OutlinePlatform_Status02_Main ($299077; line 120826):
// draw; gone below the screen or when its timer runs out; move; the
// player standing on it (the switchable one, $A9, turns on a landing),
// bumping it from below, or at its side.
void LevelEngine::SMB3_NorSprXXX_OutlinePlatform_Status02_Main() {
    SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_29915E();
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Cmp(0xC8);
    if (!C()) goto CODE_299086;
CODE_299080:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    return;
CODE_299086:
    Lda(0x9C);
    if (!Z()) return;
    Lda(0x0565);
    And(0x03);
    if (!Z()) goto CODE_299095;
    DecM(Ram::NorSprXXX_OutlinePlatform_DespawnTimer + x);
    if (Z()) goto CODE_299080;
CODE_299095:
    CODE_279BC4();
    Ldy(Ram::NorSprXXX_OutlinePlatform_MovementDirection + x);
    Lda(kDATA_21C5F7 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(kDATA_21C5FB + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7E5();
    CODE_27A7F0();
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    CODE_27A313();
    if (!C()) return;
    Lda(Ram::Level_Player_OnScreenYPos);
    Clc();
    Adc(0x18);
    CmpM(Ram::Level_NorSpr_OnScreenYPos + x);
    if (C()) goto CODE_29912C;
    Lda(Ram::Level_Player_YSpeed);
    if (N()) return;
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Cpy(Def::SpriteID_NorSpr0A9_SwitchableOutlinePlatform);
    if (!Z()) goto CODE_2990E2;
    Cmp(0x10);
    if (!C()) goto CODE_2990E2;
    LdaImm(Def::Define_SMAS_Sound0063_StepOnLevelTile);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x08);
    Sta(Ram::NorSprXXX_OutlinePlatform_SwitchDirectionTimer + x);
    Lda(Ram::NorSprXXX_OutlinePlatform_MovementDirection + x);
    Clc();
    Adc(0x01);
    And(0x03);
    Sta(Ram::NorSprXXX_OutlinePlatform_MovementDirection + x);
CODE_2990E2:
    Stz(Ram::Level_Player_YSpeed);
    Stz(0xA6);
    LdaImm(0x01);
    Sta(0x07BD);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x1F);
    Sta(Ram::Level_Player_YPosLo);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_Player_YPosHi);
    LdyImm(0x00);
    Lda(0x074D);
    if (!N()) goto CODE_299100;
    Dey();
CODE_299100:
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_Player_XPosLo);
    Tya();
    AdcM(Ram::Level_Player_XPosHi);
    Sta(Ram::Level_Player_XPosHi);
    // Carried into a solid tile: the platform goes, and a spike tile under
    // the player hurts.
    SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_299282();
    if (!C()) return;
    Sta(0x00);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Ldy(0x0560);
    Lda(kSpikeMap16TilePerTileset + y);
    Cmp(0xFF);
    if (Z()) return;
    Sec();
    SbcM(0x00);
    Cmp(0x02);
    if (C()) return;
    CODE_27A4C7();
    return;
CODE_29912C:
    LdaImm(0xF8);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_299134;
    LdaImm(0x08);
CODE_299134:
    Clc();
    AdcM(Ram::Level_Player_OnScreenYPos);
    CmpM(Ram::Level_NorSpr_OnScreenYPos + x);
    if (!C()) goto CODE_299144;
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) return;
    LdaImm(0x10);
    Sta(Ram::Level_Player_YSpeed);
    return;
CODE_299144:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_299159;
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + x);
    EorM(Ram::Level_NorSpr_XSpeed + x);
    if (N()) goto CODE_299156;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_Player_XSpeed);
    return;
CODE_299156:
    Stz(Ram::Level_Player_XSpeed);
    return;
CODE_299159:
    SMB3_NorSprXXX_GiantQuestionMarkBlock_Status02_CODE_299912();
}

// SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_29915E ($29915E; line
// 120956): draw the platform's four 8x16 columns (blinking out in its last
// $20 frames), wrapping each off the right edge of a vertical level.
void LevelEngine::SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_29915E() {
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    Lda(Ram::NorSprXXX_OutlinePlatform_DespawnTimer + x);
    Cmp(0x20);
    if (C()) goto CODE_29917C;
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(0x0565);
    AndM(kDATA_21C618 + y);
    if (!Z()) goto CODE_29917C;
    SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_29922A();  // BRL
    return;
CODE_29917C:
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x01);
    Ldy(Ram::NorSprXXX_OutlinePlatform_MovementDirection + x);
    Lda(Ram::NorSprXXX_OutlinePlatform_SwitchDirectionTimer + x);
    if (Z()) goto CODE_299189;
    LdyImm(0x04);
CODE_299189:
    Sty(0x02);
    Stz(0x03);
    Lda(0xC6 + x);
    Sta(0xDA);
    Lda(0xC7 + x);
    Sta(0xDB);
    CODE_27A19E();
    Lda(0xC6 + x);
    Sta(0xDC);
    Lda(0xC7 + x);
    Sta(0xDD);
    Rep(0x10);
    Ldy(0xDA);
    Stz(0xD8);
    Stz(0xD9);
CODE_2991A9:
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(Yd(0) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(1) + y);
    Lda(0x01);
    Sta(Xd(0) + y);
    Sta(Xd(1) + y);
    Clc();
    Adc(0x08);
    Sta(0x01);
    Rep(0x20);
    Lda(0x02);
    Asl();
    Asl();
    AdcM(0xD8);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C5FF + x);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    Ldx(0x02);
    Lda(kDATA_21C613 + x);
    Cpx(0x0004);
    if (!Z()) goto CODE_2991E9;
    Ldx(0xD8);
    Cpx(0x0002);
    if (!Z()) goto CODE_2991E9;
    LdaImm(kOutlinePlatformSwitchProp);
CODE_2991E9:
    Ora(kOutlinePlatformPropBase);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(Sz(0) + y);
    Sta(Sz(1) + y);
    Ply();
    Phy();
    SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_29922B();
    Ply();
    Rep(0x20);
    Tya();
    Clc();
    Adc(0x0008);
    Tay();
    Lda(0xDC);
    Clc();
    Adc(0x0008);
    Sta(0xDC);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    IncM(0xD8);
    Lda(0xD8);
    Cmp(0x04);
    if (!Z()) goto CODE_2991A9;
    Sep(0x10);
}

// SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_29922A ($29922A; line
// 121062): RTS.
void LevelEngine::SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_29922A() {}

// SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_29922B ($29922B; line
// 121065): in a vertical level, a column at X $F8+ is copied into the
// second allocation ($DC) with its size bit set, the copy at X 8-bit.
void LevelEngine::SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_29922B() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) return;
    Lda(Xd(0) + y);
    Cmp(0xF8);
    if (!C()) return;
    Ldx(0xDC);
    Lda(Xd(0) + y);
    Sta(Xd(0) + x);
    Sta(Xd(1) + x);
    Lda(Yd(0) + y);
    Sta(Yd(0) + x);
    Lda(Yd(1) + y);
    Sta(Yd(1) + x);
    Lda(Tl(0) + y);
    Sta(Tl(0) + x);
    Lda(Tl(1) + y);
    Sta(Tl(1) + x);
    Lda(Pr(0) + y);
    Sta(Pr(0) + x);
    Lda(Pr(1) + y);
    Sta(Pr(1) + x);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Txa();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    LdaImm(0x00);
    Sta(Sz(0) + x);
    Sta(Sz(1) + x);
    Ina();
    Sta(Sz(0) + y);
    Sta(Sz(1) + y);
}

// SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_299282 ($299282; line
// 121105): the Map16 tile at the player's head ($06/$12 below his Y, by
// size); carry = solid (at or past $1E9A's wall threshold for its page),
// A = the tile. The ADC takes the caller's carry (retail).
void LevelEngine::SMB3_NorSprXXX_OutlinePlatform_Status02_CODE_299282() {
    LdaImm(0x06);
    Ldy(0x056F);
    if (!Z()) goto CODE_29928D;
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_29928F;
CODE_29928D:
    LdaImm(0x12);
CODE_29928F:
    AdcM(Ram::Level_Player_YPosLo);
    And(0xF0);
    Sta(0x02);
    Lda(Ram::Level_Player_YPosHi);
    Adc(0x00);
    Cmp(0x10);
    if (C()) goto CODE_2992C6;
    Adc(0x20);
    Sta(0x01);
    Sta(0xD9);
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    Adc(0x08);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Sta(0x00);
    Sta(0xD8);
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0xDA);
    LdyImm(0x00);
    LdaLongY(0xD8);
    Pha();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Tay();
    Pla();
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    return;
CODE_2992C6:
    Clc();
}

// ---------------------------------------------------------------------------
// $AE, the Metal Lugnut
// ---------------------------------------------------------------------------

// SMB3_NorSpr0AE_MetalLugnut_Status01_Main ($298C0A; line 121616): a pixel
// up.
void LevelEngine::SMB3_NorSpr0AE_MetalLugnut_Status01_Main() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x01);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
}

// SMB3_NorSpr0AE_MetalLugnut_Status02_Main ($298C18; line 121635): the
// Metal Lugnut -- drawn as two 16x16 halves, spinning along its bolt while
// the player walks it; off the bolt it falls; two lugnuts that meet push
// apart (CODE_298D58).
void LevelEngine::SMB3_NorSpr0AE_MetalLugnut_Status02_Main() {
    CODE_279BC4();
    CODE_279EBC();
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Pha();
    Asl();
    Asl();
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Clc();
    Adc(0x10);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    CODE_279EBC();
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Pla();
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(0x9C);
    if (!Z()) return;  // SMB3_NorSpr0AE_MetalLugnut_Status01_CODE_298C17: RTL
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_298C84;
    if (!N()) goto CODE_298C64;
    SMB3_UnnecessaryInvertARt_Main();
CODE_298C64:
    Asl();
    Asl();
    Asl();
    Asl();
    Adc(0x60);
    AdcM(Ram::NorSpr0AE_MetalLugnut_SpinningAnimationSpeed + x);
    Sta(Ram::NorSpr0AE_MetalLugnut_SpinningAnimationSpeed + x);
    if (!C()) goto CODE_298C84;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    LdaImm(0x01);
    if (!C()) goto CODE_298C7B;
    LdaImm(0xFF);
CODE_298C7B:
    Clc();
    AdcM(Ram::NorSpr0AE_MetalLugnut_AnimationFrame + x);
    And(0x03);
    Sta(Ram::NorSpr0AE_MetalLugnut_AnimationFrame + x);
CODE_298C84:
    Lda(Ram::NorSpr0AE_MetalLugnut_DetachedFromBoltFlag + x);
    if (Z()) goto CODE_298C8C;
    SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298D18();
    return;
CODE_298C8C:
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_298C9E;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_298C9E;
    if (!N()) goto CODE_298C9C;
    IncM(Ram::Level_NorSpr_XSpeed + x);
    IncM(Ram::Level_NorSpr_XSpeed + x);
CODE_298C9C:
    DecM(Ram::Level_NorSpr_XSpeed + x);
CODE_298C9E:
    SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298D1D();
    CODE_278B93();
    Lda(0x1F77);
    Cmp(0x9D);
    if (!Z()) goto CODE_298CB2;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    IncM(0xA7 + x);
CODE_298CB2:
    SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298D58();
    CODE_27A7F0();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_298CC3;
    Lda(Ram::NorSpr0AE_MetalLugnut_PlayerIsOnSpriteTimer + x);
    if (!Z()) return;
CODE_298CC3:
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    CODE_27A313();
    if (!C()) return;
    Lda(Ram::Level_Player_OnScreenYPos);
    Adc(0x17);  // carry set: +$18
    CmpM(Ram::Level_NorSpr_OnScreenYPos + x);
    if (C()) goto CODE_298CF7;
    Lda(Ram::Level_Player_YSpeed);
    if (N()) return;
    Lda(0xA7 + x);
    if (!Z()) goto CODE_298CE1;
    LdaImm(0x05);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_298CE1:
    LdaImm(0x10);
    Sta(Ram::NorSpr0AE_MetalLugnut_PlayerIsOnSpriteTimer + x);
    Sta(0x101F);
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
    Sta(0xA6);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x1E);
    Sta(Ram::Level_Player_YPosLo);
    return;
CODE_298CF7:
    LdaImm(0xFC);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_298CFF;
    LdaImm(0x0C);
CODE_298CFF:
    Clc();
    AdcM(Ram::Level_Player_OnScreenYPos);
    CmpM(Ram::Level_NorSpr_OnScreenYPos + x);
    if (!C()) goto CODE_298D13;
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) return;
    LdaImm(0xFB);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x10);
    Sta(Ram::Level_Player_YSpeed);
    return;
CODE_298D13:
    LdaImm(0x00);
    Sta(Ram::Level_Player_XSpeed);
}

// SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298D18 ($298D18; line 121777):
// off the bolt -- gravity.
void LevelEngine::SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298D18() {
    SMB3_HandleNormalSpriteGravity_Main();
}

// SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298D1D ($298D1D; line 121781):
// while it rolls, the tile $1E pixels ahead; neither bolt tile ($9D/$81)
// there = off the end of the bolt.
void LevelEngine::SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298D1D() {
    LdaImm(0xE2);
    Ldy(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) return;
    if (!N()) goto CODE_298D27;
    LdaImm(0x1E);
CODE_298D27:
    LdyImm(0x00);
    Cmp(0x00);
    if (!N()) goto CODE_298D2E;
    Dey();
CODE_298D2E:
    Sta(0x00);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Clc();
    AdcM(0x00);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Tya();
    AdcM(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    CODE_278B93();
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(0x1F77);
    Cmp(0x9D);
    if (Z()) return;
    Cmp(0x81);
    if (Z()) return;
    IncM(Ram::NorSpr0AE_MetalLugnut_DetachedFromBoltFlag + x);
}

// SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298D58 ($298D58; line 121818):
// against every lower-slot lugnut on screen: overlapping (within $80
// pixels by the X test) sends the two apart at speed 1.
void LevelEngine::SMB3_NorSpr0AE_MetalLugnut_Status02_CODE_298D58() {
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) return;
    CODE_27A43A();
    Txa();
    if (Z()) return;
    Dex();
CODE_298D6E:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!Z()) goto CODE_298DC9;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr0AE_MetalLugnut);
    if (!Z()) goto CODE_298DC9;
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) goto CODE_298DC9;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) goto CODE_298DC9;
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    CODE_27A414();
    CODE_27A460();
    if (!C()) goto CODE_298DC9;
    Ldy(0x9B);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + y);
    Pha();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    SbcM(Ram::Level_NorSpr_XPosHi + y);
    Sta(0x00);
    RolM(0x01);
    Pla();
    Adc(0x80);
    Lda(0x00);
    Adc(0x00);
    if (!Z()) goto CODE_298DC9;
    LsrM(0x01);
    LdaImm(0xFF);
    if (C()) goto CODE_298DBB;
    LdaImm(0x01);
CODE_298DBB:
    Stx(0x0F);
    Ldx(0x9B);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Pha();
    Ldx(0x0F);
    Pla();
    Eor(0xFF);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_298DC9:
    Dex();
    if (!N()) goto CODE_298D6E;
    Ldx(0x9B);
}

// CODE_298DCE ($298DCE; line 121886): RTL -- also the Angry Sun's init
// (SMB3_NorSpr0AF_AngrySun_Status01_Main is an alias for it).
void LevelEngine::CODE_298DCE() {}

// ---------------------------------------------------------------------------
// $AF, the Angry Sun
// ---------------------------------------------------------------------------

// SMB3_NorSpr0AF_AngrySun_Status02_Main ($298DCF; line 121890): the Angry
// Sun -- it keeps its place on the screen (moving with the autoscroll,
// $0781) until the player passes screen 5, then swoops.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_Main() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_298DDF;
    LdaImm(0x01);
    Sta(0x0669 + x);
    SMB3_NorSpr0AF_AngrySun_Status02_GFXRt();
    return;
CODE_298DDF:
    CODE_279BC4();
    Lda(Ram::NorSpr0AF_AngrySun_CurrentState + x);
    if (Z()) goto CODE_298DEC;
    CODE_279B70();
CODE_298DEC:
    Lda(0x9C);
    if (!Z()) goto CODE_298E04;
    LdyImm(0x00);
    if (!Z()) goto CODE_298E0B;  // never (Y = 0)
    Lda(0x0781);
    if (!N()) goto CODE_298DFA;
    Dey();
CODE_298DFA:
    Clc();
    AdcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Tya();
    AdcM(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_NorSpr_XPosHi + x);
CODE_298E04:
    SMB3_NorSpr0AF_AngrySun_Status02_GFXRt();
    Lda(0x9C);
    if (!Z()) return;
CODE_298E0B:
    LdyImm(0x00);
    Lda(Ram::Global_FrameCounter);
    And(0x0C);
    if (Z()) goto CODE_298E14;
    Iny();
CODE_298E14:
    Tya();
    Sta(0x0669 + x);
    SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E1C();
}

// SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E1C ($298E1C; line 121937):
// the state, through DATA_298E23.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E1C() {
    Lda(Ram::NorSpr0AF_AngrySun_CurrentState + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_298E23); i) {
        case 0: SMB3_NorSpr0AF_AngrySun_Status02_State00_AngrilyWatching(); return;
        case 1: SMB3_NorSpr0AF_AngrySun_Status02_State01_SpinningOnLeftSideOfScreen(); return;
        case 2: SMB3_NorSpr0AF_AngrySun_Status02_State02_WaitBeforeSwoop(); return;
        case 3: SMB3_NorSpr0AF_AngrySun_Status02_State03_SwoopRight(); return;
        case 4: SMB3_NorSpr0AF_AngrySun_Status02_State04_SpinningOnRightSideOfScreen(); return;
        case 5: SMB3_NorSpr0AF_AngrySun_Status02_State05_WaitBeforeSwoop(); return;
        case 6: SMB3_NorSpr0AF_AngrySun_Status02_State06_SwoopLeft(); return;
        default: DispatchOverrun("DATA_298E23", i);
    }
}

// SMB3_NorSpr0AF_AngrySun_Status02_State00_AngrilyWatching ($298E31; line
// 121950): until X $5B0, the angry face.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_State00_AngrilyWatching() {
    LdaImm(0x00);
    Sta(0x0669 + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Cmp(0x05);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Cmp(0xB0);
    if (!C()) return;
    SMB3_NorSpr0AF_AngrySun_Status02_CODE_298EBE();
}

// SMB3_NorSpr0AF_AngrySun_Status02_State01_SpinningOnLeftSideOfScreen
// ($298E46; line 121963): circle on the left; then swoop right.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_State01_SpinningOnLeftSideOfScreen() {
    SMB3_NorSpr0AF_AngrySun_Status02_CODE_298EEA();
    Lda(Ram::NorSpr0AF_AngrySun_SpinningTimer + x);
    if (!Z()) return;
    IncM(Ram::NorSpr0AF_AngrySun_CurrentState + x);
    LdaImm(0x40);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x14);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E59();
}

// SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E59 ($298E59; line 121972).
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E59() {
    LdaImm(0x10);
    Sta(Ram::NorSpr0AF_AngrySun_SpinningTimer + x);
}

// SMB3_NorSpr0AF_AngrySun_Status02_State04_SpinningOnRightSideOfScreen
// ($298E5F; line 121978): circle on the right; then swoop left.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_State04_SpinningOnRightSideOfScreen() {
    SMB3_NorSpr0AF_AngrySun_Status02_CODE_298EEA();
    Lda(Ram::NorSpr0AF_AngrySun_SpinningTimer + x);
    if (!Z()) return;
    IncM(Ram::NorSpr0AF_AngrySun_CurrentState + x);
    LdaImm(0x40);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0xEC);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E59();  // JMP
}

// SMB3_NorSpr0AF_AngrySun_Status02_State03_SwoopRight ($298E76; line
// 121992): the swoop, until back up at Y $10; then spin on the right.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_State03_SwoopRight() {
    CODE_27A7F0();
    CODE_27A7E5();
    DecM(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0x10);
    if (C()) return;
    LdaImm(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    IncM(Ram::NorSpr0AF_AngrySun_CurrentState + x);
    LdaImm(0x01);
    Sta(0x077B + x);
    Sta(0x0776 + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xC0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E9D();
}

// SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E9D ($298E9D; line 122009): a
// random spin time.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E9D() {
    Lda(Ram::Global_RandomByte02 + x);
    And(0x03);
    Tay();
    Lda(kDATA_21C5EF + y);
    Sta(Ram::NorSpr0AF_AngrySun_SpinningTimer + x);
}

// SMB3_NorSpr0AF_AngrySun_Status02_State06_SwoopLeft ($298EAA; line
// 122018): the swoop back; then spin on the left.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_State06_SwoopLeft() {
    CODE_27A7F0();
    CODE_27A7E5();
    DecM(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0x10);
    if (C()) return;
    LdaImm(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    SMB3_NorSpr0AF_AngrySun_Status02_CODE_298EBE();
}

// SMB3_NorSpr0AF_AngrySun_Status02_CODE_298EBE ($298EBE; line 122027):
// start spinning on the left (state 1).
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_CODE_298EBE() {
    LdaImm(0x01);
    Sta(Ram::NorSpr0AF_AngrySun_CurrentState + x);
    LdaImm(0x01);
    Sta(0x077B + x);
    LdaImm(0x00);
    Sta(0x0776 + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xC0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    SMB3_NorSpr0AF_AngrySun_Status02_CODE_298E9D();  // JMP
}

// SMB3_NorSpr0AF_AngrySun_Status02_State02_WaitBeforeSwoop ($298ED9; line
// 122043): states 2 and 5 -- wait out the timer, then the next state.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_State02_WaitBeforeSwoop() {
    Lda(Ram::NorSpr0AF_AngrySun_SpinningTimer + x);
    if (!Z()) return;
    IncM(Ram::NorSpr0AF_AngrySun_CurrentState + x);
    Ldy(Ram::NorSpr0AF_AngrySun_CurrentState + x);
    LdaImm(0x20);
    Sta(Ram::NorSpr0AF_AngrySun_SpinningTimer + x);
}

// SMB3_NorSpr0AF_AngrySun_Status02_State05_WaitBeforeSwoop ($298ED9; line
// 122044): the same address as State02.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_State05_WaitBeforeSwoop() {
    SMB3_NorSpr0AF_AngrySun_Status02_State02_WaitBeforeSwoop();
}

// SMB3_NorSpr0AF_AngrySun_Status02_CODE_298EEA ($298EEA; line 122054): the
// circling -- X and Y speed each swing between the DATA_21C5EB limits,
// out of phase.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_CODE_298EEA() {
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(0x0776 + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C5EB + y);
    if (!Z()) goto CODE_298F03;
    IncM(0x0776 + x);
    Iny();
CODE_298F03:
    Clc();
    AdcM(kDATA_21C5E7 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(0x077B + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    CmpM(kDATA_21C5EB + y);
    if (!Z()) goto CODE_298F1A;
    IncM(0x077B + x);
    Iny();
CODE_298F1A:
    Clc();
    AdcM(kDATA_21C5E7 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
}

// SMB3_NorSpr0AF_AngrySun_Status02_GFXRt ($298F21; line 122084): the Sun --
// its face (CODE_279EE2, 8 pixels right, priority by state), the four
// 8x16 halves' Y/tiles per frame ($0669), and on frame 1 the four rays
// below it in a second OAM allocation.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_Status02_GFXRt() {
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(0xCF);
    Ora(0x20);
    Ldy(Ram::NorSpr0AF_AngrySun_CurrentState + x);
    if (!Z()) goto CODE_298F31;
    And(0xCF);
    Ora(0x10);
CODE_298F31:
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x1CEF);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    AslM(Ram::Level_NorSpr_XOffscreenFlag + x);
    CODE_279EE2();
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(0xC6 + x);
    Sta(0xD8);
    Lda(0xC7 + x);
    Sta(0xD9);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) return;  // CODE_298F20: RTS
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x00);
    Lda(0x0669 + x);
    Tax();
    Rep(0x10);
    Ldy(0xD8);
    Lda(0x1CEF);
    if (N()) goto CODE_298F87;
    Lda(0x00);
    Clc();
    AdcM(kDATA_21C5F5 + x);
    Sta(Yd(4) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(6) + y);
CODE_298F87:
    Lda(0x1CEF);
    And(0x10);
    if (!Z()) goto CODE_298F9D;
    Lda(0x00);
    Clc();
    AdcM(kDATA_21C5F5 + x);
    Sta(Yd(5) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(7) + y);
CODE_298F9D:
    Lda(kDATA_21C5F3 + x);
    Sta(Tl(4) + y);
    Sta(Tl(5) + y);
    Ina();
    Sta(Tl(6) + y);
    Sta(Tl(7) + y);
    Lda(Pr(0) + y);
    And(0x7F);
    Sta(0x0E);
    Sta(Pr(4) + y);
    Sta(Pr(6) + y);
    Lda(Pr(1) + y);
    And(0x7F);
    Sta(0x0F);
    Sta(Pr(5) + y);
    Sta(Pr(7) + y);
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x01);
    Sta(Xd(4) + y);
    Sta(Xd(6) + y);
    Clc();
    Adc(0x18);
    Sta(Xd(5) + y);
    Sta(Xd(7) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(Sz(4) + y);
    Sta(Sz(5) + y);
    Sta(Sz(6) + y);
    Sta(Sz(7) + y);
    Sep(0x10);
    Lda(0x0669 + x);
    if (Z()) return;  // CODE_299076: RTS
    CODE_27A19E();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(Yd(0) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(1) + y);
    Lda(0x01);
    Sta(Xd(0) + y);
    Sta(Xd(1) + y);
    Lda(0x0E);
    Ora(kAngrySunRayYFlip);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    LdaImm(kAngrySunRayTile);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(Yd(2) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(3) + y);
    Lda(0x01);
    Clc();
    Adc(0x18);
    Sta(Xd(2) + y);
    Sta(Xd(3) + y);
    Lda(0x0F);
    Ora(kAngrySunRayYFlip);
    Sta(Pr(2) + y);
    Sta(Pr(3) + y);
    LdaImm(kAngrySunRayTile);
    Sta(Tl(2) + y);
    Ina();
    Sta(Tl(3) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(Sz(0) + y);
    Sta(Sz(1) + y);
    Sta(Sz(2) + y);
    Sta(Sz(3) + y);
    Sep(0x10);
}

// ---------------------------------------------------------------------------
// $B3, the unused sprite
// ---------------------------------------------------------------------------

// SMB3_NorSpr0B3_UnusedSprite_Status01_Main ($298148; line 122395): walk
// toward the player.
void LevelEngine::SMB3_NorSpr0B3_UnusedSprite_Status01_Main() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C55E + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr0B3_UnusedSprite_Status02_Main ($298152; line 122409): the
// unused sprite $B3 -- a walker that turns at walls and at a change of
// the ground it stands on ($07B5).
void LevelEngine::SMB3_NorSpr0B3_UnusedSprite_Status02_Main() {
    Lda(0x0565);
    Lsr();
    Lsr();
    And(0x03);
    Sta(0x0669 + x);
    Tay();
    Lda(kDATA_21C560 + y);
    Sta(0x1FE9 + x);
    CODE_279EBC();
    Lda(Tl(0) + y);
    And(kUnusedB3TileMask);
    Sta(Tl(0) + y);
    Ora(kUnusedB3SecondTileBits);
    Sta(Tl(1) + y);
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!Z()) goto CODE_2981AE;
    Lda(0x9C);
    if (!Z()) goto CODE_2981AE;
    Lda(Ram::Global_FrameCounter);
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    CODE_279BC4();
    CODE_279B70();
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_2981B3;
    CODE_278B67();
    Lda(0x0518 + x);
    if (!Z()) goto CODE_2981AE;
    Lda(0x07B5);
    CmpM(0x4D + x);
    if (Z()) goto CODE_2981AE;
    // `JSR CODE_2981B9` into a routine that ends in RTL (ROM: 20 B9 81): the
    // RTL takes a byte of this routine's own return address as the bank,
    // so the cartridge jumps into garbage. Run the body, then stop.
    SMB3_NorSpr0B3_UnusedSprite_Status02_CODE_2981B9();
    Untranslated("SMB3_NorSpr0B3_UnusedSprite_Status02_Main ($2981AB): JSR into an RTL (retail crash)");
CODE_2981AE:
    Lda(0x07B5);
    Sta(0x4D + x);
CODE_2981B3:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) return;  // CODE_2981CA: RTL
    SMB3_NorSpr0B3_UnusedSprite_Status02_CODE_2981B9();
}

// SMB3_NorSpr0B3_UnusedSprite_Status02_CODE_2981B9 ($2981B9; line 122454):
// turn around (CODE_279906), stepping two pixels back out of the wall.
void LevelEngine::SMB3_NorSpr0B3_UnusedSprite_Status02_CODE_2981B9() {
    LdaImm(0x20);
    Sta(0x0518 + x);
    CODE_279906();
    CODE_27A7F0();
    CODE_27A7F0();
}

} // namespace Games::SMB3
