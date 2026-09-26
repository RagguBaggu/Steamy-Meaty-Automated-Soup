// The remaining sprites (M7 unit d), $28D6BD-$29A5E4: register-level
// LevelEngine members, one per listing routine (see LevelEngine.h) -- the
// Fire Chomp and the Fire Snake's trail (spawn, follow, draw, the touch),
// the double Roto-Discs (the mirrored second disc), the four fire jets, the
// red Piranha Plants' and Venus Fire Traps' inits, sprite $AB, the rotating
// pea platform's geometry and draw, and CODE_29A300's 3x4 OAM block.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Every label here sits at its name.
// Every routine runs with DB = $21 except CODE_29A300 (DB = $29).
//
// CODE_28ED67 ends `PLA / PLA / JMP CODE_28E862`, and CODE_28E862 ends RTL:
// it discards the return of the JSR CODE_28ED19 that led to it (through
// CODE_28ED19's ExecutePtr to CODE_28ED5A or CODE_28ED6D), so the caller of
// CODE_28ED19 returns at once. Every call site of CODE_28ED19 checks
// Unwound().

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21C30D = 0x21C30D;  // the Fire Chomp's X speed limits (+2: no fireballs left)
constexpr uint32_t kDATA_21C311 = 0x21C311;  // and its X acceleration
constexpr uint32_t kDATA_21C315 = 0x21C315;  // its facing toward the player
constexpr uint32_t kDATA_21C317 = 0x21C317;  // its Y speed limits
constexpr uint32_t kDATA_21C319 = 0x21C319;  // and Y acceleration
constexpr uint32_t kDATA_21C31B = 0x21C31B;  // its trailing fireballs' tiles (4 frames)
constexpr uint32_t kDATA_21C31F = 0x21C31F;  // and their properties
constexpr uint32_t kDATA_21C323 = 0x21C323;  // the trail's touch: Y offset (small/big player)
constexpr uint32_t kDATA_21C325 = 0x21C325;  // and height
constexpr uint32_t kDATA_21C597 = 0x21C597;  // a fire jet's phase lengths (6)
constexpr uint32_t kDATA_21C59D = 0x21C59D;  // its frame per phase
constexpr uint32_t kDATA_21C5A3 = 0x21C5A3;  // its flame's tiles per frame (8 per frame)
constexpr uint32_t kDATA_21C5BB = 0x21C5BB;  // the Piranha Plants' $0691 per ID - $A0
constexpr uint32_t kDATA_21C5C3 = 0x21C5C3;  // the plants' X flip toward the player
constexpr uint32_t kDATA_21C5C5 = 0x21C5C5;  // the Venus Fire Traps' Y flip toward the player
constexpr uint32_t kDATA_21C62A = 0x21C62A;  // the pea platform's arm length per angle (17)
constexpr uint32_t kDATA_21C64D = 0x21C64D;  // CODE_2997F6's per-ball offset pointer (dp)
constexpr uint32_t kDATA_21C653 = 0x21C653;  // and its off-screen bit per ball
constexpr uint32_t kDATA_21C65A = 0x21C65A;  // the size bit per ball
// Bank $28.
constexpr uint32_t kDATA_28ED29 = 0x28ED29;  // CODE_28ED19's states (dw)
// Bank $29.
constexpr uint32_t kDATA_29A2A0 = 0x29A2A0;  // CODE_29A300's tiles (4 sets of 12)
constexpr uint32_t kDATA_29A2D0 = 0x29A2D0;  // and properties

// CODE_28E9D7's trail pieces (one 8x16 pair per piece).
constexpr uint8_t kTrailTileBelow4F = 0x8A;      // IDs below $4F
constexpr uint8_t kFireSnakeTrailTile = 0x88;    // IDs $50-$59 (the Fire Snake's tail)
constexpr uint8_t kChainLinkTile = 0x9A;         // the Chain Chomp's chain ($4F)
constexpr uint8_t kChainLinkProp = 0x26;
constexpr uint8_t kFireChompTrailPropBits = 0x20;  // ORed into DATA_21C31F
constexpr uint16_t kBabyBlooperTileA = 0x00B4;   // IDs $5A+ (the Blooper Nannies' babies)
// The fire jets' flame (CODE_298413).
constexpr uint8_t kFireJetProp = 0x22;
constexpr uint8_t kFireJetPropRightward = 0x62;  // X-flipped
constexpr uint8_t kFireJetFlickerBits = 0xA2;    // ORed on alternate phases
// The rotating pea platform's balls (CODE_2996A7).
constexpr uint8_t kPeaTile = 0xEC;
constexpr uint8_t kPeaProp = 0x22;
constexpr uint8_t kPeaPropCentre = 0x24;  // the X = 6 entry
constexpr uint8_t kHiddenY = 0xF0;

constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }

} // namespace

// CODE_28D6BD ($28D6BD; line 76701): a $40x$40 box centred on the sprite
// ($02/$06 its corner, $03/$07 its size).
void LevelEngine::CODE_28D6BD() {
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sec();
    Sbc(0x18);
    Sta(0x02);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sec();
    Sbc(0x18);
    Sta(0x06);
    LdaImm(0x40);
    Sta(0x03);
    Sta(0x07);
}

// CODE_28E6F7 ($28E6F7; line 76738): face the way the X speed points (no
// change at speed 0).
void LevelEngine::CODE_28E6F7() {
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(0xBF);
    Ldy(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) return;
    if (N()) goto CODE_28E704;
    Ora(0x40);
CODE_28E704:
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
}

// CODE_28E708 ($28E708; line 76754): carry set if the sprite is off the
// screen vertically (or below Y $D0), else CODE_28E713.
void LevelEngine::CODE_28E708() {
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) { CODE_28E73A(); return; }
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Cmp(0xD0);
    if (C()) { CODE_28E73A(); return; }
    CODE_28E713();
}

// CODE_28E713 ($28E713; line 76760): carry clear if on-screen X $01 is a
// real on-screen position -- the sprite's X plus ($01 - its on-screen X),
// less the camera, within 0-$FF; the result in $DC/$DD.
void LevelEngine::CODE_28E713() {
    Stz(0xDB);
    Lda(0x01);
    Sec();
    SbcM(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0xDA);
    if (!N()) goto CODE_28E720;
    DecM(0xDB);
CODE_28E720:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0xDC);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0xDD);
    Rep(0x20);
    Lda(0xDC);
    Clc();
    AdcM(0xDA);
    Sec();
    SbcM(0x0210);
    Sta(0xDC);
    Cmp(0x0100);
    if (!C()) {
        // CODE_28E73E:
        Sep(0x20);
        Clc();
        return;
    }
    CODE_28E73A();
}

// CODE_28E73A ($28E73A; line 76782): off screen -- carry set.
void LevelEngine::CODE_28E73A() {
    Sep(0x20);
    Sec();
}

// SMB3_NorSpr059_FireSnake_Status01_Main ($28E7B7; line 76799): the Fire
// Snake's init -- its trail, X speed 0, four pieces. The BEQ always branches.
void LevelEngine::SMB3_NorSpr059_FireSnake_Status01_Main() {
    CODE_28E7CE();
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_28E7C8();
}

// SMB3_NorSpr058_FireChomp_Status01_Main ($28E7C0; line 76807): the Fire
// Chomp's init -- its trail, a random $68, four fireballs.
void LevelEngine::SMB3_NorSpr058_FireChomp_Status01_Main() {
    CODE_28E7CE();
    Lda(Ram::Global_RandomByte02 + x);
    Sta(0x68 + x);
    CODE_28E7C8();
}

// CODE_28E7C8 ($28E7C8; line 76811): four trailing pieces.
void LevelEngine::CODE_28E7C8() {
    LdaImm(0x04);
    Sta(Ram::NorSpr058_FireChomp_NumberOfTrailingFireballs + x);
}

// CODE_28E7CE ($28E7CE; line 76816): claim one of the two trail buffers
// ($06B4,y; none free: CODE_279BD4) and fill its 32 positions with the
// sprite's on-screen position ($1C60 Y, $1C20 X, $7F8000 the Y high byte).
// The buffer (0/1) goes in $0771, its offset ($00/$20) comes from LSR/ROR.
void LevelEngine::CODE_28E7CE() {
    LdyImm(0x01);
CODE_28E7D0:
    Lda(0x06B4 + y);
    if (Z()) goto CODE_28E7DD;
    Dey();
    if (!N()) goto CODE_28E7D0;
    CODE_279BD4();
    return;
CODE_28E7DD:
    LdaImm(0x01);
    Sta(0x06B4 + y);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Sep(0x20);
    Xba();
    Sta(0xD8);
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
CODE_28E809:
    Lda(0x00);
    Sta(0x1C60 + x);
    Lda(0xD8);
    Sta(0x7F8000 + x);
    Lda(0x01);
    Sta(0x1C20 + x);
    Inx();
    Dey();
    if (!N()) goto CODE_28E809;
    Ldx(0x9B);
}

// SMB3_NorSpr058_FireChomp_Status02_Main ($28E820; line 76867): the Fire
// Chomp -- CODE_28ED19 (the stomp and the fall), then (not frozen) either
// the spit (the $0518 timer: a fireball at $10, the last one arms the
// explosion) with the trail scrolling along, or the chase and the trail
// following it.
void LevelEngine::SMB3_NorSpr058_FireChomp_Status02_Main() {
    CODE_28ED19();
    if (Unwound()) return;
    Lda(0x9C);
    if (Z()) goto CODE_28E82A;
    SMB3_NorSpr059_FireSnake_Status02_CODE_28ECBA();
    return;
CODE_28E82A:
    LdaImm(0x00);
    Sta(Ram::NorSpr058_FireChomp_AnimationFrame + x);
    Lda(Ram::NorSpr058_FireChomp_PrepareToSpitFireballTimer + x);
    if (Z()) goto CODE_28E85F;
    Cmp(0x10);
    if (!Z()) goto CODE_28E848;
    DecM(Ram::NorSpr058_FireChomp_NumberOfTrailingFireballs + x);
    if (!Z()) goto CODE_28E845;
    LsrM(Ram::Level_NorSpr_XSpeed + x);
    AslM(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xFF);
    Sta(Ram::NorSpr058_FireChomp_WaitBeforeExplosionTimer + x);
CODE_28E845:
    CODE_28EB97();
CODE_28E848:
    IncM(Ram::NorSpr058_FireChomp_AnimationFrame + x);
    Lda(Ram::NorSpr058_FireChomp_PrepareToSpitFireballTimer + x);
    Sec();
    Sbc(0x08);
    Cmp(0x10);
    if (C()) goto CODE_28E858;
    IncM(Ram::NorSpr058_FireChomp_AnimationFrame + x);
CODE_28E858:
    CODE_28E8F3();
    CODE_28E999();
    return;
CODE_28E85F:
    CODE_28E86A();
    CODE_28E862();
}

// CODE_28E862 ($28E862; line 76904): interact with the player, then move the
// trail along.
void LevelEngine::CODE_28E862() {
    CODE_279BC4();
    CODE_28E91B();
}

// CODE_28E86A ($28E86A; line 76909): the Fire Chomp's chase. Once the
// fireballs are gone the $4D timer runs down (its flash in $0769 below $40),
// and at 1 it becomes a lit Windup Bob-omb (CODE_28D53B); until then every
// $80 frames it starts a spit. It accelerates toward the player on X and on
// Y every other frame.
void LevelEngine::CODE_28E86A() {
    Lda(Ram::NorSpr058_FireChomp_WaitBeforeExplosionTimer + x);
    if (Z()) goto CODE_28E883;
    DecM(Ram::NorSpr058_FireChomp_WaitBeforeExplosionTimer + x);
    Cmp(0x40);
    if (C()) goto CODE_28E897;
    Sta(0x0769 + x);
    Cmp(0x01);
    if (!Z()) goto CODE_28E897;
    LdaImm(Def::SpriteID_NorSpr055_WindupBobOmb);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    CODE_28D53B();
    return;
CODE_28E883:
    IncM(Ram::NorSpr058_FireChomp_MoveAroundTimer + x);
    Lda(Ram::NorSpr058_FireChomp_MoveAroundTimer + x);
    And(0x7F);
    if (!Z()) goto CODE_28E897;
    Lda(Ram::NorSpr058_FireChomp_NumberOfTrailingFireballs + x);
    if (Z()) goto CODE_28E897;
    LdaImm(0x20);
    Sta(Ram::NorSpr058_FireChomp_PrepareToSpitFireballTimer + x);
CODE_28E897:
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C315 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(Ram::NorSpr058_FireChomp_NumberOfTrailingFireballs + x);
    if (!Z()) goto CODE_28E8A8;
    Iny();
    Iny();
CODE_28E8A8:
    IncM(Ram::NorSpr058_FireChomp_MovementFrameCounter + x);
    Lda(Ram::NorSpr058_FireChomp_MovementFrameCounter + x);
    Lsr();
    if (!C()) goto CODE_28E8BE;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21C30D + y);
    if (Z()) goto CODE_28E8BE;
    Clc();
    AdcM(kDATA_21C311 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28E8BE:
    CODE_27A7F0();
    // The player's Y, "plus 0" (CLC / ADC #$00 twice), around the Y check.
    Lda(Ram::Level_Player_YPosLo);
    Pha();
    Clc();
    Adc(0x00);
    Sta(Ram::Level_Player_YPosLo);
    Lda(Ram::Level_Player_YPosHi);
    Pha();
    Adc(0x00);
    Sta(Ram::Level_Player_YPosHi);
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Pla();
    Sta(Ram::Level_Player_YPosHi);
    Pla();
    Sta(Ram::Level_Player_YPosLo);
    Lda(Ram::NorSpr058_FireChomp_MovementFrameCounter + x);
    Lsr();
    if (!C()) goto CODE_28E8EE;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    CmpM(kDATA_21C317 + y);
    if (Z()) goto CODE_28E8EE;
    Clc();
    AdcM(kDATA_21C319 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28E8EE:
    CODE_27A7E5();
}

// CODE_28E8F3 ($28E8F3; line 76979): scroll the whole trail by the screen's
// movement this frame ($0781 X, $0780 Y).
void LevelEngine::CODE_28E8F3() {
    Lda(0x0771 + x);
    Lsr();
    Ror();
    Lsr();
    Lsr();
    Clc();
    Adc(0x1F);
    Tay();
    LdxImm(0x1F);
CODE_28E900:
    Lda(0x1C20 + y);
    Sec();
    SbcM(0x0781);
    Sta(0x1C20 + y);
    Lda(0x1C60 + y);
    Sec();
    SbcM(0x0780);
    Sta(0x1C60 + y);
    Dey();
    Dex();
    if (!N()) goto CODE_28E900;
    Ldx(0x9B);
}

// CODE_28E91B ($28E91B; line 77006): push the sprite's position into the
// head of its trail and shift the other 31 down one (each corrected for the
// screen's movement), then CODE_28E999.
void LevelEngine::CODE_28E91B() {
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    Lda(0x0771 + x);
    Lsr();
    Ror();
    Lsr();
    Lsr();
    Pha();
    Tay();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Clc();
    AdcM(0x0781);
    Sta(0x1C20 + y);
    Stz(0xDB);
    Lda(0x0780);
    Sta(0xDA);
    Cmp(0x80);
    if (!C()) goto CODE_28E942;
    DecM(0xDB);
CODE_28E942:
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Clc();
    AdcM(0xDA);
    Sep(0x20);
    Sta(0x1C60 + y);
    Phx();
    Xba();
    Tyx();
    Sta(0x7F8000 + x);
    Plx();
    Pla();
    Clc();
    Adc(0x1E);
    Tay();
    LdxImm(0x1E);
CODE_28E964:
    Lda(0x1C20 + y);
    Sec();
    SbcM(0x0781);
    Sta(0x1C21 + y);
    Stz(0xDB);
    Lda(0x0780);
    Sta(0xDA);
    Cmp(0x80);
    if (!C()) goto CODE_28E97B;
    DecM(0xDB);
CODE_28E97B:
    Phx();
    Tyx();
    Lda(0x7F8000 + x);
    Xba();
    Lda(0x1C60 + y);
    Rep(0x20);
    Sec();
    SbcM(0xDA);
    Sep(0x20);
    Sta(0x1C61 + y);
    Xba();
    Sta(0x7F8001 + x);
    Plx();
    Dey();
    Dex();
    if (!N()) goto CODE_28E964;
    CODE_28E999();
}

// CODE_28E999 ($28E999; line 77076): draw the sprite itself (the Blooper
// Nannies with CODE_279EDE, the rest with CODE_279EBC), then its trail. The
// CMP #$58 / BNE is a no-op (both arms are CODE_28E9B1).
void LevelEngine::CODE_28E999() {
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr06A_LaunchingBlooperNanny);
    if (Z()) goto CODE_28E9A6;
    Cmp(Def::SpriteID_NorSpr061_FollowingBlooperNanny);
    if (!Z()) goto CODE_28E9AD;
CODE_28E9A6:
    CODE_279EDE();
    CODE_28E9B5();
    return;
CODE_28E9AD:
    Cmp(Def::SpriteID_NorSpr058_FireChomp);
    CODE_279EBC();
    CODE_28E9B5();
}

// CODE_28E9B5 ($28E9B5; line 77092): the trail's draw -- OAM from the
// sprite's own + $10, every eighth trail position from the 8th, $1021
// pieces.
void LevelEngine::CODE_28E9B5() {
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xD8);
    Sep(0x20);
    Lda(0x0771 + x);
    Lsr();
    Ror();
    Lsr();
    Lsr();
    Clc();
    Adc(0x07);
    Sta(0x03);
    Lda(Ram::NorSpr058_FireChomp_NumberOfTrailingFireballs + x);
    if (!Z()) goto CODE_28E9D5;
    CODE_28EB1A();
    return;
CODE_28E9D5:
    Sta(0x0F);
    CODE_28E9D7();
}

// CODE_28E9D7 ($28E9D7; line 77113): one trail piece (trail position $03,
// OAM at $D8): hidden if its X is off screen or its Y is $F0 or more;
// the Fire Chomp's fireballs animate, the Chain Chomp's chain links, the
// Fire Snake's tail and the Blooper babies take their own tiles, and the
// others copy the sprite's properties.
void LevelEngine::CODE_28E9D7() {
    Rep(0x30);
    Lda(0x03);
    And(0x00FF);
    Tay();
    Sep(0x20);
    Lda(0x1C60 + y);
    Sta(0x00);
    Lda(0x1C20 + y);
    Clc();
    Adc(0x04);
    Sta(0x01);
    Sep(0x10);
    CODE_28E713();
    Lda(0x1C60 + y);
    Sta(0xDA);
    Phx();
    Tyx();
    Lda(0x7F8000 + x);
    Sta(0xDB);
    Plx();
    Rep(0x30);
    Lda(0xDA);
    Cmp(0x00F0);
    if (!C()) goto CODE_28EA0F;
    Sep(0x20);
    CODE_28EB00();  // BRL
    return;
CODE_28EA0F:
    Sep(0x20);
    Ldy(0xD8);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xDD);
    And(0x01);
    Sta(Sz(0) + y);
    Sta(Sz(1) + y);
    Ply();
    Lda(0x00);
    Sta(Yd(0) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(1) + y);
    Lda(0x01);
    Sta(Xd(0) + y);
    Sta(Xd(1) + y);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr05A_SingleClockwiseRotoDisc);
    if (C()) goto CODE_28EAB3;
    Cmp(Def::SpriteID_NorSpr058_FireChomp);
    if (!Z()) goto CODE_28EA8C;
    Rep(0x20);
    Lda(0x0F);
    And(0x00FF);
    Asl();
    AdcM(0x0565);
    Lsr();
    Lsr();
    And(0x0003);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C31B + x);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    Lda(kDATA_21C31F + x);
    Ora(kFireChompTrailPropBits);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    And(0x80);
    if (Z()) goto CODE_28EA7F;
    Lda(Tl(0) + y);
    Pha();
    Lda(Tl(1) + y);
    Sta(Tl(0) + y);
    Pla();
    Sta(Tl(1) + y);
CODE_28EA7F:
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    CODE_28EAF3();  // BRL
    return;
CODE_28EA8C:
    Cmp(Def::SpriteID_NorSpr04F_FreeChainChomp);
    if (Z()) goto CODE_28EAA0;
    LdaImm(kTrailTileBelow4F);
    if (!C()) goto CODE_28EA96;
    LdaImm(kFireSnakeTrailTile);
CODE_28EA96:
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    CODE_28EAD4();  // BRL
    return;
CODE_28EAA0:
    LdaImm(kChainLinkTile);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    LdaImm(kChainLinkProp);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    CODE_28EB00();  // BNE, always taken
    return;
CODE_28EAB3:
    Lda(0x0F);
    Asl();
    AdcM(0x0565);
    LdxImm(kBabyBlooperTileA);
    And(0x08);
    if (!Z()) goto CODE_28EAC2;
    Inx();
    Inx();
CODE_28EAC2:
    Txa();
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    CODE_28EAD4();
}

// CODE_28EAD4 ($28EAD4; line 77243): the piece takes the sprite's own
// properties (and swaps its tiles when they flip it vertically).
void LevelEngine::CODE_28EAD4() {
    Ldy(0xC6 + x);
    Lda(Pr(0) + y);
    Ldy(0xD8);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    And(0x80);
    if (Z()) { CODE_28EAF3(); return; }
    Lda(Tl(0) + y);
    Pha();
    Lda(Tl(1) + y);
    Sta(Tl(0) + y);
    Pla();
    Sta(Tl(1) + y);
    CODE_28EAF3();
}

// CODE_28EAF3 ($28EAF3; line 77257): an on-screen piece can touch the
// player (CODE_28EC4B).
void LevelEngine::CODE_28EAF3() {
    Lda(0xDD);
    And(0x01);
    if (!Z()) { CODE_28EB00(); return; }
    Sep(0x10);
    CODE_28EC4B();
    Rep(0x10);
    CODE_28EB00();
}

// CODE_28EB00 ($28EB00; line 77264): the next piece -- 8 trail positions
// and one OAM pair on; after $0F pieces, CODE_28EB1A.
void LevelEngine::CODE_28EB00() {
    Lda(0x03);
    Clc();
    Adc(0x08);
    Sta(0x03);
    Rep(0x20);
    Lda(0xD8);
    Clc();
    Adc(0x0008);
    Sta(0xD8);
    Sep(0x20);
    DecM(0x0F);
    if (Z()) { CODE_28EB1A(); return; }
    CODE_28E9D7();  // JMP
}

// CODE_28EB1A ($28EB1A; line 77279): back to 8-bit X/Y and the slot.
void LevelEngine::CODE_28EB1A() {
    Sep(0x10);
    Ldx(0x9B);
}

// CODE_28EB96 ($28EB96; line 77355): RTS.
void LevelEngine::CODE_28EB96() {}

// CODE_28EB97 ($28EB97; line 77360): spit a fireball at the player (speed
// $14 split by CODE_28EBD0), from 4 pixels right of the sprite.
void LevelEngine::CODE_28EB97() {
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    if (C()) return;  // CODE_28EB96
    LdaImm(Def::SpriteID_ExtSpr12_FireChompFire);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    LdaImm(Def::Define_SMAS_Sound0063_Podoboo);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x14);
    CODE_28EBD0();
    Lda(0x00);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Lda(0x01);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
}

// CODE_28EC4B ($28EC4B; line 77462): on alternate frames per piece, and
// unless $0689 says the sprite is harmless, CODE_28EC58.
void LevelEngine::CODE_28EC4B() {
    Lda(0x0F);
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) return;  // CODE_28EC9B
    Lda(0x0689 + x);
    if (!Z()) return;
    CODE_28EC58();
}

// CODE_28EC58 ($28EC58; line 77470): a trail piece at on-screen ($01, $00)
// against the player's box (taller when big and not crouching); a touch
// without star power hurts (CODE_28EC8C).
void LevelEngine::CODE_28EC58() {
    LdyImm(0x00);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_28EC64;
    Lda(0x056F);
    if (!Z()) goto CODE_28EC64;
    Iny();
CODE_28EC64:
    Lda(0x00);
    Cmp(0xC3);
    if (C()) return;  // CODE_28EC9B
    Clc();
    Adc(0x08);
    Sec();
    SbcM(Ram::Level_Player_OnScreenYPos);
    Sec();
    SbcM(kDATA_21C323 + y);
    CmpM(kDATA_21C325 + y);
    if (C()) return;
    Lda(0x01);
    Clc();
    Adc(0x04);
    Sec();
    SbcM(Ram::Level_Player_OnScreenXPos);
    Sbc(0x00);
    Cmp(0x10);
    if (C()) return;
    Lda(Ram::Level_Player_StarPowerTimer);
    if (!Z()) return;
    CODE_28EC8C();
}

// CODE_28EC9B ($28EC9B; line 77505): RTS.
void LevelEngine::CODE_28EC9B() {}

// CODE_28ED19 ($28ED19; line 77516): the Fire Chomp/Fire Snake's defeat
// state ($0689): 0 is CODE_28ED2F; otherwise frozen, just draw; else
// DATA_28ED29's state -- whose CODE_28ED67 discards our caller's return.
void LevelEngine::CODE_28ED19() {
    Lda(0x0689 + x);
    if (Z()) { CODE_28ED2F(); return; }
    Ldy(0x9C);
    if (Z()) goto CODE_28ED25;
    CODE_28E999();  // JMP
    return;
CODE_28ED25:
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_28ED29); i) {
        case 0: CODE_28ED2F(); return;
        case 1: CODE_28ED5A(); return;
        case 2: CODE_28ED6D(); return;
        default: DispatchOverrun("DATA_28ED29", i);
    }
}

// CODE_28ED2F ($28ED2F; line 77531): in status 2 (hit), start the defeat
// (state 1: stopped, $10 flash, $08 frames); otherwise the player contact
// (the Fire Snake's CODE_279B6C, the rest's CODE_279B70).
void LevelEngine::CODE_28ED2F() {
    CODE_28D145();
    if (Z()) goto CODE_28ED49;
    LdaImm(0x01);
    Sta(0x0689 + x);
    Lsr();
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Sta(0x95 + x);
    LdaImm(0x10);
    Sta(0x0769 + x);
    LdaImm(0x08);
    Sta(0x0520 + x);
    return;
CODE_28ED49:
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr059_FireSnake);
    if (!Z()) goto CODE_28ED55;
    CODE_279B6C();
    return;
CODE_28ED55:
    CODE_279B70();
}

// CODE_28ED5A ($28ED5A; line 77556): defeat state 1 -- wait out $0520, then
// state 2 for $FF frames.
void LevelEngine::CODE_28ED5A() {
    Lda(0x0520 + x);
    if (!Z()) { CODE_28ED67(); return; }
    IncM(0x0689 + x);
    LdaImm(0xFF);
    Sta(0x0520 + x);
    CODE_28ED67();
}

// CODE_28ED67 ($28ED67; line 77562): `PLA / PLA / JMP CODE_28E862` -- the
// contact and the trail, then return past CODE_28ED19's caller.
void LevelEngine::CODE_28ED67() {
    CODE_28E862();
    DiscardCallerReturn();
}

// CODE_28ED6D ($28ED6D; line 77570): defeat state 2 -- upside down, falling
// (to $18) and wobbling left and right every 8 frames; when $0520 runs out,
// back to state 0 the right way up with Y speed $F0.
void LevelEngine::CODE_28ED6D() {
    Lda(0x0520 + x);
    if (!Z()) goto CODE_28ED82;
    Sta(0x0689 + x);
    AslM(Ram::Level_NorSpr_YXPPCCCT + x);
    LsrM(Ram::Level_NorSpr_YXPPCCCT + x);
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_28ED67();  // JMP
    return;
CODE_28ED82:
    AslM(Ram::Level_NorSpr_YXPPCCCT + x);
    Sec();
    RorM(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_28ED99;
    Cmp(0x18);
    if (C()) goto CODE_28ED9D;
CODE_28ED99:
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_28ED9D:
    LdyImm(0x08);
    Lda(0x0565);
    And(0x08);
    if (Z()) goto CODE_28EDA8;
    LdyImm(0xF8);
CODE_28EDA8:
    Sty(Ram::Level_NorSpr_XSpeed + x);
    CODE_28ED67();  // JMP
}

// The double Roto-Discs' inits ($28EDAD, $28EDB4; lines 77608-77621): the
// single discs' (LevelEngineSprites28c.cpp).
void LevelEngine::SMB3_NorSpr05E_DoubleHorizontalCrossingRotoDisc_Status01_Main() {
    SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status01_Main();
}
void LevelEngine::SMB3_NorSpr05F_DoubleVerticalCrossingRotoDisc_Status01_Main() {
    SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status01_Main();
}
void LevelEngine::SMB3_NorSpr060_DoubleClockwiseRotoDisc_Status01() {
    SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status01_Main();
}
void LevelEngine::SMB3_NorSpr060_DoubleClockwiseRotoDisc_Status01_Main() {
    SMB3_NorSpr05A_SingleClockwiseRotoDisc_Status01_Main();
}
void LevelEngine::SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status01() {
    SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status01_Main();
}
void LevelEngine::SMB3_NorSpr051_DoubleCounterclockwiseRotoDisc_Status01_Main() {
    SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_Status01_Main();
}

// The double Roto-Discs' Status02 ($28EDF2; lines 77658-77665): all
// CODE_28EDF2.
void LevelEngine::SMB3_NorSpr051_DoubleCounterclockwiseRotoDisc_Status02_Main() { CODE_28EDF2(); }
void LevelEngine::SMB3_NorSpr05E_DoubleHorizontalCrossingRotoDisc_Status02_Main() { CODE_28EDF2(); }
void LevelEngine::SMB3_NorSpr05F_DoubleVerticalCrossingRotoDisc_Status02() { CODE_28EDF2(); }
void LevelEngine::SMB3_NorSpr05F_DoubleVerticalCrossingRotoDisc_Status02_Main() { CODE_28EDF2(); }
void LevelEngine::SMB3_NorSpr060_DoubleClockwiseRotoDisc_Status02() { CODE_28EDF2(); }
void LevelEngine::SMB3_NorSpr060_DoubleClockwiseRotoDisc_Status02_Main() { CODE_28EDF2(); }

// CODE_28EDF2 ($28EDF2; line 77665): a double Roto-Disc -- the first disc
// as a single one, then the second: its position and its trail history
// ($7FC532-$7FC56A) mirrored about the pivot (X for $5F, Y for $5E, both
// for $51/$60), drawn, and everything put back.
void LevelEngine::CODE_28EDF2() {
    CODE_28EE84();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Pha();
    Lda(0x7FC532 + x);
    Pha();
    Lda(0x7FC542 + x);
    Pha();
    Lda(0x7FC552 + x);
    Pha();
    Lda(0x7FC562 + x);
    Pha();
    Lda(0x7FC53A + x);
    Pha();
    Lda(0x7FC54A + x);
    Pha();
    Lda(0x7FC55A + x);
    Pha();
    Lda(0x7FC56A + x);
    Pha();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr05E_DoubleHorizontalCrossingRotoDisc);
    if (Z()) goto CODE_28EE3F;
    Cmp(Def::SpriteID_NorSpr05F_DoubleVerticalCrossingRotoDisc);
    if (!Z()) goto CODE_28EE3B;
    CODE_29A57E();
    goto CODE_28EE43;
CODE_28EE3B:
    CODE_29A57E();
CODE_28EE3F:
    CODE_29A5E4();
CODE_28EE43:
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Main();
    CODE_28EE93();
    Pla();
    Sta(0x7FC56A + x);
    Pla();
    Sta(0x7FC55A + x);
    Pla();
    Sta(0x7FC54A + x);
    Pla();
    Sta(0x7FC53A + x);
    Pla();
    Sta(0x7FC562 + x);
    Pla();
    Sta(0x7FC552 + x);
    Pla();
    Sta(0x7FC542 + x);
    Pla();
    Sta(0x7FC532 + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
}

// CODE_28EE93 ($28EE93; line 77744): the (second) disc's on-screen position
// and player contact, then CODE_28EE9B.
void LevelEngine::CODE_28EE93() {
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    CODE_279B70();
    CODE_28EE9B();
}

// CODE_28EE9B ($28EE9B; line 77747): the disc's frame (alternate frames) and
// spin, then its draw with the trail (CODE_29A3C2).
void LevelEngine::CODE_28EE9B() {
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    Sta(0x0669 + x);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Sta(0x0769 + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_29A3C2();
}

// SMB3_NorSpr09D_UpwardFacingFireJet_Status01_Main ($2982BF; line 77777):
// $0F pixels lower.
void LevelEngine::SMB3_NorSpr09D_UpwardFacingFireJet_Status01_Main() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x0F);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
}

// SMB3_NorSpr0B2_DownwardFacingFireJet_Status01_Main ($2982CD; line 77791):
// a pixel higher.
void LevelEngine::SMB3_NorSpr0B2_DownwardFacingFireJet_Status01_Main() {
    DecM(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0xFF);
    if (!Z()) return;
    DecM(Ram::Level_NorSpr_YPosHi + x);
}

// The fire jets' Status02 ($2982D8; lines 77804-77810): interact, step the
// six-phase cycle ($4D; DATA_21C597's lengths, the spit sound entering
// phase 3), then draw (CODE_298301).
void LevelEngine::SMB3_NorSpr09D_UpwardFacingFireJet_Status02_Main() {
    CODE_279BC4();
    Lda(0x9C);
    if (!Z()) { CODE_298301(); return; }
    Lda(0x0518 + x);
    if (!Z()) { CODE_298301(); return; }
    IncM(0x4D + x);
    Lda(0x4D + x);
    Cmp(0x06);
    if (!C()) { CODE_2982EF(); return; }
    LdaImm(0x00);
    CODE_2982EF();
}
void LevelEngine::SMB3_NorSpr0AC_LeftwardFacingFireJet_Status02_Main() {
    SMB3_NorSpr09D_UpwardFacingFireJet_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0B1_RightwardFacingFireJet_Status02() {
    SMB3_NorSpr09D_UpwardFacingFireJet_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0B1_RightwardFacingFireJet_Status02_Main() {
    SMB3_NorSpr09D_UpwardFacingFireJet_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0B2_DownwardFacingFireJet_Status02() {
    SMB3_NorSpr09D_UpwardFacingFireJet_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0B2_DownwardFacingFireJet_Status02_Main() {
    SMB3_NorSpr09D_UpwardFacingFireJet_Status02_Main();
}

// CODE_2982EF ($2982EF; line 77822): enter phase A.
void LevelEngine::CODE_2982EF() {
    Sta(0x4D + x);
    Tay();
    Lda(kDATA_21C597 + y);
    Sta(0x0518 + x);
    Cpy(0x03);
    if (!Z()) { CODE_298301(); return; }
    LdaImm(Def::Define_SMAS_Sound0063_FireSpit);
    Sta(Ram::Global_SoundCh3);
    CODE_298301();
}

// CODE_298301 ($298301; line 77831): the jet's draw. The sideways jets draw
// their flame themselves (CODE_2983F7); the upward and downward ones draw
// the flame as a 16x32 sprite ($10 above / $20 below the nozzle), its frame
// flipping every frame in the full phase (3) and every 16 frames otherwise
// -- and, outside the full phase, jiggling 4 pixels sideways.
void LevelEngine::CODE_298301() {
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr09D_UpwardFacingFireJet);
    if (Z()) goto CODE_298310;
    Cmp(Def::SpriteID_NorSpr0B2_DownwardFacingFireJet);
    if (Z()) goto CODE_29837E;
    CODE_2983F7();
    return;
CODE_298310:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Ldy(0x4D + x);
    if (Z()) goto CODE_29837A;
    Lda(0x0565);
    Lsr();
    Cpy(0x03);
    if (Z()) goto CODE_298322;
    Lsr();
    Lsr();
    Lsr();
CODE_298322:
    Lsr();
    LdaImm(0x00);
    if (!C()) goto CODE_298329;
    LdaImm(0x40);
CODE_298329:
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Cpy(0x03);
    if (Z()) goto CODE_29833E;
    LdaImm(0x04);
    Ldy(Ram::Level_NorSpr_YXPPCCCT + x);
    if (Z()) goto CODE_298339;
    LdaImm(0xFC);
CODE_298339:
    Clc();
    AdcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + x);
CODE_29833E:
    Ldy(0x4D + x);
    Lda(kDATA_21C59D + y);
    Pha();
    Sta(0x0669 + x);
    CODE_279F52();
    Pla();
    Clc();
    Adc(0x06);
    Sta(0x0669 + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Sec();
    Sbc(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Pha();
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    CODE_279EBC();
    Pla();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    CODE_2984EA();
CODE_29837A:
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    return;
CODE_29837E:
    LdaImm(0x80);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Ldy(0x4D + x);
    if (Z()) goto CODE_2983F3;
    Lda(0x0565);
    Lsr();
    Cpy(0x03);
    if (Z()) goto CODE_298395;
    Lsr();
    Lsr();
    Lsr();
CODE_298395:
    Lsr();
    LdaImm(0x80);
    if (!C()) goto CODE_29839C;
    LdaImm(0xC0);
CODE_29839C:
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Cpy(0x03);
    if (Z()) goto CODE_2983B3;
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    Asl();
    LdaImm(0x04);
    if (!C()) goto CODE_2983AE;
    LdaImm(0xFC);
CODE_2983AE:
    Clc();
    AdcM(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + x);
CODE_2983B3:
    Ldy(0x4D + x);
    Lda(kDATA_21C59D + y);
    Pha();
    Sta(0x0669 + x);
    CODE_279F52();
    Pla();
    Clc();
    Adc(0x06);
    Sta(0x0669 + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Clc();
    Adc(0x20);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Pha();
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    CODE_279EBC();
    Pla();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    CODE_2984EA();
CODE_2983F3:
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
}

// CODE_2983F7 ($2983F7; line 77975): a sideways jet's flame, six 8x16
// columns right of the nozzle (none in phase 0).
void LevelEngine::CODE_2983F7() {
    Stz(0x0F);
    Ldy(0x4D + x);
    if (!Z()) goto CODE_2983FE;
    return;
CODE_2983FE:
    Lda(kDATA_21C59D + y);
    Sta(0x0669 + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sec();
    Sbc(0x01);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x01);
    CODE_298413();
}

// CODE_298413 ($298413; line 77991): flame column $0F at on-screen X $01
// (skipped off screen): its OAM pair, the flicker, the tiles for the
// frame ($0669; the rightward jet's columns counted from the far end).
void LevelEngine::CODE_298413() {
    Lda(0x01);
    CODE_2989AB();
    if (!C()) goto CODE_29841E;
    CODE_2984D8();  // BRL
    return;
CODE_29841E:
    Rep(0x30);
    Lda(0x0F);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    AdcM(0xC6 + x);
    Tay();
    Sep(0x20);
    Lda(0x00);
    Sta(Yd(0) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(1) + y);
    Lda(0x01);
    Sta(Xd(0) + y);
    Sta(Xd(1) + y);
    Lda(0x0565);
    Sta(0x02);
    Lda(0x4D + x);
    LsrM(0x02);
    Cmp(0x03);
    if (Z()) goto CODE_298453;
    LsrM(0x02);
    LsrM(0x02);
    LsrM(0x02);
CODE_298453:
    LsrM(0x02);
    Php();
    Rep(0x20);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    And(0x00FF);
    Tax();
    Sep(0x20);
    LdaImm(kFireJetProp);
    Cpx(Def::SpriteID_NorSpr0B1_RightwardFacingFireJet);
    if (!Z()) goto CODE_29846A;
    LdaImm(kFireJetPropRightward);
CODE_29846A:
    Plp();
    if (!C()) goto CODE_29846F;
    Ora(kFireJetFlickerBits);
CODE_29846F:
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(0x0F);
    Sta(0xD8);
    Stz(0xD9);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr0B1_RightwardFacingFireJet);
    if (!Z()) goto CODE_298493;
    LdaImm(0x05);
    Sec();
    SbcM(0x0F);
    Sta(0xD8);
CODE_298493:
    Rep(0x20);
    Lda(0x0669 + x);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    AdcM(0xD8);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C5A3 + x);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    Lda(Pr(0) + y);
    And(0x80);
    if (Z()) goto CODE_2984C2;
    Lda(Tl(0) + y);
    Pha();
    Lda(Tl(1) + y);
    Sta(Tl(0) + y);
    Pla();
    Sta(Tl(1) + y);
CODE_2984C2:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xDB);
    And(0x01);
    Sta(Sz(0) + y);
    Sta(Sz(1) + y);
    Sep(0x10);
    Ldx(0x9B);
    CODE_2984D8();
}

// CODE_2984D8 ($2984D8; line 78094): the next column, 8 pixels on; after
// six, CODE_2984EA.
void LevelEngine::CODE_2984D8() {
    Lda(0x01);
    Clc();
    Adc(0x08);
    Sta(0x01);
    IncM(0x0F);
    Lda(0x0F);
    Cmp(0x06);
    if (Z()) { CODE_2984EA(); return; }
    CODE_298413();  // BRL
}

// CODE_2984EA ($2984EA; line 78105): in the full phase (3) the flame burns
// (CODE_279B70).
void LevelEngine::CODE_2984EA() {
    Lda(0x4D + x);
    Cmp(0x03);
    if (!Z()) return;
    CODE_279B70();
}

// SMB3_NorSpr0A7_UpsideDownRedVenusFireTrap_Status01_Main ($2984F5; line
// 78118): $0A3's init.
void LevelEngine::SMB3_NorSpr0A7_UpsideDownRedVenusFireTrap_Status01_Main() {
    SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_Status01_Main();
}

// SMB3_NorSpr0A1_UpsideDownRedClassicPiranhaPlant_Status01_Main ($2984FB;
// line 78125), $0A5's too: an upside-down short plant's init -- 8 lower,
// Y-flipped, $19 tall.
void LevelEngine::SMB3_NorSpr0A1_UpsideDownRedClassicPiranhaPlant_Status01_Main() {
    LdyImm(0x19);
    LdaImm(0x08);
    CODE_2984FF();
}
void LevelEngine::SMB3_NorSpr0A5_UpsideDownRedVenusFireTrap_Status01() {
    SMB3_NorSpr0A1_UpsideDownRedClassicPiranhaPlant_Status01_Main();
}
void LevelEngine::SMB3_NorSpr0A5_UpsideDownRedVenusFireTrap_Status01_Main() {
    SMB3_NorSpr0A1_UpsideDownRedClassicPiranhaPlant_Status01_Main();
}

// CODE_2984FF ($2984FF; line 78131): A pixels lower, Y-flipped, then the
// shared init (the BNE always branches).
void LevelEngine::CODE_2984FF() {
    Clc();
    AdcM(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    LdaImm(0x80);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_298511();
}

// SMB3_NorSpr0A2_RedClassicPiranhaPlant_Status01_Main ($29850B; line 78140)
// and its alias: $0A6's init.
void LevelEngine::SMB3_NorSpr0A2_RedClassicPiranhaPlant_Status01_Main() {
    SMB3_NorSpr0A6_RedVenusFireTrap_Status01_Main();
}
void LevelEngine::SMB3_NorSpr0A6_RedVenusFireTrap_Status01() {
    SMB3_NorSpr0A6_RedVenusFireTrap_Status01_Main();
}

// The plants' Status02 ($29852C; lines 78172-78184): all the green plant's
// (LevelEngineSprites29.cpp).
void LevelEngine::SMB3_NorSpr0A1_UpsideDownRedClassicPiranhaPlant_Status02_Main() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A2_RedClassicPiranhaPlant_Status02_Main() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_Status02() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A5_UpsideDownRedVenusFireTrap_Status02_Main() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A6_RedVenusFireTrap_Status02() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}
void LevelEngine::SMB3_NorSpr0A7_UpsideDownRedVenusFireTrap_Status02_Main() {
    SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main();
}

// CODE_29853A ($29853A; line 78192): the plants' Status02 from its AND #$03
// (A = $4D, plus 2 when upside down) -- a label inside that routine, only
// its own BPL enters it; the same code as the rest of
// SMB3_NorSpr0A0_GreenClassicPiranhaPlant_Status02_Main.
void LevelEngine::CODE_29853A() {
    And(0x03);
    if (!Z()) goto CODE_29854A;
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    CODE_298747();
    return;
CODE_29854A:
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(0xBF);
    OraM(kDATA_21C5C3 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    Lda(0x1FD2 + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Sec();
    Sbc(Def::SpriteID_NorSpr0A0_GreenClassicPiranhaPlant);
    Tay();
    Lda(kDATA_21C5BB + y);
    Sta(0x0691 + x);
    And(0x01);
    Sta(0x01);
    Lda(0x68 + x);
    Sec();
    SbcM(Ram::Level_NorSpr_YPosLo + x);
    Ldy(0x01);
    if (Z()) goto CODE_298591;
    CmpM(0x0689 + x);
    if (!C()) goto CODE_29859B;
    goto CODE_298595;  // BCS, always taken
CODE_298591:
    Cmp(0x11);
    if (C()) goto CODE_29859B;
CODE_298595:
    IncM(0x0669 + x);
    IncM(0x0669 + x);
CODE_29859B:
    CODE_279F52();
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Sty(0x00);
    Stz(0x01);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x0691 + x);
    if (N()) goto CODE_2985E0;
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (N()) goto CODE_2985CA;
    Lda(0x07F3 + y);
    And(0xBF);
    Sta(0x07F3 + y);
    Sta(0x07FB + y);
    Ora(0x40);
    Sta(0x07F7 + y);
    Sta(0x07FF + y);
    goto CODE_29861F;  // BNE, always taken
CODE_2985CA:
    Lda(Pr(0) + y);
    And(0xBF);
    Sta(Pr(0) + y);
    Sta(Pr(2) + y);
    Ora(0x40);
    Sta(Pr(1) + y);
    Sta(Pr(3) + y);
    CODE_29866B();
    return;
CODE_2985E0:
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (N()) goto CODE_298631;
    Ldx(0x00);
    Lda(0x07F3 + y);
    And(0x7F);
    OraM(kDATA_21C5C5 + x);
    And(0xCF);
    Ora(0x20);
    Sta(0x07F3 + y);
    Sta(0x07F7 + y);
    Sta(0x07FB + y);
    Sta(0x07FF + y);
    And(0x80);
    if (Z()) goto CODE_29861F;
    Lda(0x07F2 + y);
    Pha();
    Lda(0x07FA + y);
    Sta(0x07F2 + y);
    Pla();
    Sta(0x07FA + y);
    Lda(0x07F6 + y);
    Pha();
    Lda(0x07FE + y);
    Sta(0x07F6 + y);
    Pla();
    Sta(0x07FE + y);
CODE_29861F:
    LdaImm(0x24);
    Sta(Pr(0) + y);
    Sta(Pr(2) + y);
    LdaImm(0x64);
    Sta(Pr(1) + y);
    Sta(Pr(3) + y);
    CODE_29867B();
    return;
CODE_298631:
    Ldx(0x00);
    Lda(Pr(0) + y);
    And(0x7F);
    OraM(kDATA_21C5C5 + x);
    And(0xCF);
    Ora(0x10);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    Sta(Pr(2) + y);
    Sta(Pr(3) + y);
    And(0x80);
    if (!Z()) { CODE_29866B(); return; }
    Lda(Tl(0) + y);
    Pha();
    Lda(Tl(2) + y);
    Sta(Tl(0) + y);
    Pla();
    Sta(Tl(2) + y);
    Lda(Tl(1) + y);
    Pha();
    Lda(Tl(3) + y);
    Sta(Tl(1) + y);
    Pla();
    Sta(Tl(3) + y);
    CODE_29866B();
}

// SMB3_NorSpr0AB_UnusedSprite_Status02_Main ($2989AB; line 78657): the
// unused sprite $AB's Status02 is CODE_2989AB itself (not sprite code).
void LevelEngine::SMB3_NorSpr0AB_UnusedSprite_Status02_Main() {
    CODE_2989AB();
}

// CODE_2989AB ($2989AB; line 78658): carry clear if on-screen X A is within
// -$20..$FF of the screen (sprite X + (A - its on-screen X) - camera, with
// the difference never sign-extended); carry set if off, or when the sprite
// is off screen vertically. A, X and Y are kept.
void LevelEngine::CODE_2989AB() {
    Stx(0x03);
    Sty(0x02);
    Sta(0x01);
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) goto CODE_2989E0;
    Lda(0x01);
    Sec();
    SbcM(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0xDA);
    Stz(0xDB);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0xDC);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0xDD);
    Rep(0x20);
    Lda(0xDC);
    Clc();
    AdcM(0xDA);
    Sec();
    SbcM(0x0210);
    Sta(0xDA);
    Cmp(0x0100);
    if (!C()) goto CODE_2989E5;
    Cmp(0xFFE0);
    if (C()) goto CODE_2989E5;
CODE_2989E0:
    Sep(0x20);
    Sec();
    goto CODE_2989E8;
CODE_2989E5:
    Sep(0x20);
    Clc();
CODE_2989E8:
    Ldy(0x02);
    Lda(0x01);
    Ldx(0x03);
}

// SMB3_NorSpr0AC_LeftwardFacingFireJet_Status01_Main ($2989EF; line 78702):
// a pixel higher.
void LevelEngine::SMB3_NorSpr0AC_LeftwardFacingFireJet_Status01_Main() {
    DecM(Ram::Level_NorSpr_YPosLo + x);
    Ldy(Ram::Level_NorSpr_YPosLo + x);
    Iny();
    if (!Z()) return;  // CODE_2989F8
    DecM(Ram::Level_NorSpr_YPosHi + x);
}

// SMB3_NorSpr0AB_UnusedSprite_Status01_Main, the rightward jet's init and
// CODE_2989F8 ($2989F8; lines 78710-78713): RTL.
void LevelEngine::SMB3_NorSpr0AB_UnusedSprite_Status01_Main() {}
void LevelEngine::SMB3_NorSpr0B1_RightwardFacingFireJet_Status01() {}
void LevelEngine::SMB3_NorSpr0B1_RightwardFacingFireJet_Status01_Main() {}
void LevelEngine::CODE_2989F8() {}

// CODE_2992C8 ($2992C8; line 78727): face the way the X speed points
// (right at speed 0).
void LevelEngine::CODE_2992C8() {
    LdaImm(0x00);
    Ldy(Ram::Level_NorSpr_XSpeed + x);
    if (N()) goto CODE_2992D0;
    LdaImm(0x40);
CODE_2992D0:
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
}

// CODE_2995B8 ($2995B8; line 78745): the rotating pea platform's turn --
// CODE_2997CF, then its stops: turning one way ($68 positive) it halts at
// angle 8 (angles $10-$17 after +7), the other way at $38 (bit 5 set); the
// spin speed $68 decays toward 0 every 8 frames; then CODE_2995F3.
void LevelEngine::CODE_2995B8() {
    CODE_2997CF();
    Lda(0x94 + x);
    Clc();
    Adc(0x07);
    And(0x3F);
    Ldy(0x68 + x);
    if (N()) goto CODE_2995D5;
    Cmp(0x10);
    if (!C()) { CODE_2995E1(); return; }
    Cmp(0x18);
    if (C()) goto CODE_2995D5;
    LdaImm(0x08);
    Sta(0x94 + x);
    CODE_2995DD();  // JMP
    return;
CODE_2995D5:
    And(0x20);
    if (Z()) { CODE_2995E1(); return; }
    LdaImm(0x38);
    Sta(0x94 + x);
    CODE_2995DD();
}

// CODE_2995DD ($2995DD; line 78766): stop the spin.
void LevelEngine::CODE_2995DD() {
    LdaImm(0x00);
    Sta(0x68 + x);
    CODE_2995E1();
}

// CODE_2995E1 ($2995E1; line 78769): every 8 frames $68 one step toward 0.
void LevelEngine::CODE_2995E1() {
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) { CODE_2995F3(); return; }
    Lda(0x68 + x);
    if (Z()) { CODE_2995F3(); return; }
    if (N()) goto CODE_2995F1;
    DecM(0x68 + x);
    if (!N()) { CODE_2995F3(); return; }
CODE_2995F1:
    IncM(0x68 + x);
    CODE_2995F3();
}

// CODE_2995F3 ($2995F3; line 78780): the platform's geometry for angle $94
// ($00-$3F): DATA_21C62A's X and Y extents ($09/$08, swapped in the odd
// quarters), each split into three steps ($01/$03/$05 on X, $00/$02/$04 on
// Y) summing to it, and negated per quarter (CODE_299675). The X split's
// `STA $03` is overwritten by the `STY $03` after it (retail).
void LevelEngine::CODE_2995F3() {
    Lda(0x94 + x);
    And(0x0F);
    Tay();
    Lda(kDATA_21C62A + y);
    Sta(0x09);
    Tya();
    Eor(0xFF);
    And(0x0F);
    Clc();
    Adc(0x01);
    Tay();
    Lda(kDATA_21C62A + y);
    Sta(0x08);
    Lda(0x94 + x);
    And(0x10);
    if (Z()) goto CODE_29961B;
    Lda(0x08);
    Pha();
    Lda(0x09);
    Sta(0x08);
    Pla();
    Sta(0x09);
CODE_29961B:
    Lda(0x09);
    Cmp(0x03);
    if (C()) goto CODE_29962D;
    Lsr();
    Sta(0x01);
    Sta(0x05);
    LdaImm(0x00);
    Sta(0x03);
    CODE_299649();  // JMP
    return;
CODE_29962D:
    LdyImm(0xFF);
    Sec();
CODE_299630:
    Sbc(0x03);
    Iny();
    if (C()) goto CODE_299630;
    Adc(0x03);
    Sta(0x03);
    Sty(0x01);
    Sty(0x03);
    Sty(0x05);
    Tay();
    if (Z()) { CODE_299649(); return; }
    IncM(0x01);
    Dey();
    if (Z()) { CODE_299649(); return; }
    IncM(0x05);
    CODE_299649();
}

// CODE_299649 ($299649; line 78832): the Y extent's three steps.
void LevelEngine::CODE_299649() {
    Lda(0x08);
    Cmp(0x03);
    if (C()) goto CODE_29965B;
    Lsr();
    Sta(0x00);
    Sta(0x04);
    LdaImm(0x00);
    Sta(0x02);
    CODE_299675();  // JMP
    return;
CODE_29965B:
    LdyImm(0xFF);
    Sec();
CODE_29965E:
    Sbc(0x03);
    Iny();
    if (C()) goto CODE_29965E;
    Adc(0x03);
    Sty(0x00);
    Sty(0x02);
    Sty(0x04);
    Tay();
    if (Z()) { CODE_299675(); return; }
    IncM(0x00);
    Dey();
    if (Z()) { CODE_299675(); return; }
    IncM(0x04);
    CODE_299675();
}

// CODE_299675 ($299675; line 78860): the quarter's signs -- quarter 0 as is,
// 1 negates X ($01...), 3 negates Y ($00...), 2 both.
void LevelEngine::CODE_299675() {
    Lda(0x94 + x);
    And(0x30);
    if (Z()) goto CODE_2996A0;
    Cmp(0x10);
    if (Z()) goto CODE_299686;
    Cmp(0x30);
    if (Z()) { CODE_2996A3(); return; }
    CODE_2996A3();
CODE_299686:
    LdxImm(0x01);
    CODE_299688();
    return;
CODE_2996A0:
    Ldx(0x9B);
}

// CODE_299688 ($299688; line 78871): negate the three steps at $00+X,
// $02+X, $04+X.
void LevelEngine::CODE_299688() {
    Lda(0x00 + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x00 + x);
    Lda(0x02 + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x02 + x);
    Lda(0x04 + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x04 + x);
    // CODE_2996A0:
    Ldx(0x9B);
}

// CODE_2996A3 ($2996A3; line 78885): the Y steps (the BEQ always branches).
void LevelEngine::CODE_2996A3() {
    LdxImm(0x00);
    CODE_299688();
}

// CODE_2996A7 ($2996A7; line 78889): draw the platform's seven pea pairs
// (8x16 each: OAM at the sprite's $C6 for the far end, twelve more from
// CODE_27A228's slot $DA) along the arm through its centre, hiding those
// below the screen or all of them when CODE_2997F6 says so.
void LevelEngine::CODE_2996A7() {
    Lda(0xC6 + x);
    Sta(0xDA);
    Lda(0xC7 + x);
    Sta(0xDB);
    CODE_27A228();
    CODE_2997F6();
    Rep(0x10);
    Ldy(0xDA);
    Lda(0x0D);
    Sta(Yd(0) + y);
    Clc();
    AdcM(0x00);
    Sta(Yd(1) + y);
    Clc();
    AdcM(0x02);
    Sta(Yd(2) + y);
    Clc();
    AdcM(0x04);
    Sta(Yd(3) + y);
    Lda(0x0D);
    Sec();
    SbcM(0x00);
    Sta(Yd(4) + y);
    Sec();
    SbcM(0x02);
    Sta(Yd(5) + y);
    Sec();
    SbcM(0x04);
    Ldy(0xC6 + x);
    Sta(Yd(0) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(6) + y);
    Ldy(0xDA);
    Lda(Yd(0) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(6) + y);
    Lda(Yd(1) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(7) + y);
    Lda(Yd(2) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(8) + y);
    Lda(Yd(3) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(9) + y);
    Lda(Yd(4) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(10) + y);
    Lda(Yd(5) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(11) + y);
    Lda(0x0E);
    Sta(Xd(0) + y);
    Sta(Xd(6) + y);
    Clc();
    AdcM(0x01);
    Sta(Xd(1) + y);
    Sta(Xd(7) + y);
    Clc();
    AdcM(0x03);
    Sta(Xd(2) + y);
    Sta(Xd(8) + y);
    Clc();
    AdcM(0x05);
    Sta(Xd(3) + y);
    Sta(Xd(9) + y);
    Lda(0x0E);
    Sec();
    SbcM(0x01);
    Sta(Xd(4) + y);
    Sta(Xd(10) + y);
    Sec();
    SbcM(0x03);
    Sta(Xd(5) + y);
    Sta(Xd(11) + y);
    Sec();
    SbcM(0x05);
    Ldy(0xC6 + x);
    Sta(Xd(0) + y);
    Sta(Xd(6) + y);
    Lda(0xC6 + x);
    Sta(0xD8);
    Lda(0xC7 + x);
    Sta(0xD9);
    Ldy(0xDA);
    LdxImm(0x0006);
CODE_299774:
    Cpx(0x0000);
    if (!Z()) goto CODE_29977B;
    Ldy(0xD8);
CODE_29977B:
    Lda(0x0C);
    Cmp(0xFF);
    if (Z()) goto CODE_299788;
    Lda(Yd(0) + y);
    Cmp(0xC2);
    if (!C()) goto CODE_299792;
CODE_299788:
    LdaImm(kHiddenY);
    Sta(Yd(0) + y);
    Sta(Yd(6) + y);
    goto CODE_2997AA;  // BNE, always taken
CODE_299792:
    LdaImm(kPeaProp);
    Cpx(0x0006);
    if (!Z()) goto CODE_29979B;
    LdaImm(kPeaPropCentre);
CODE_29979B:
    Sta(Pr(0) + y);
    Sta(Pr(6) + y);
    LdaImm(kPeaTile);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(6) + y);
CODE_2997AA:
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x0C);
    AndM(kDATA_21C65A + x);
    if (Z()) goto CODE_2997BC;
    LdaImm(0x01);
CODE_2997BC:
    Sta(Sz(0) + y);
    Sta(Sz(6) + y);
    Ply();
    Iny();
    Iny();
    Iny();
    Iny();
    Dex();
    if (!N()) goto CODE_299774;
    Sep(0x10);
    Ldx(0x9B);
}

// CODE_2997CF ($2997CF; line 79039): unless frozen, turn by $68 (a 4.4
// fixed-point step; $0689 the fraction) and wrap the angle $94 to $3F.
void LevelEngine::CODE_2997CF() {
    Lda(0x9C);
    if (!Z()) return;
    Lda(0x0068 + x);
    Pha();
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(0x0689 + x);
    Sta(0x0689 + x);
    Pla();
    Php();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    if (!C()) goto CODE_2997EE;
    Ora(0xF0);
CODE_2997EE:
    Plp();
    AdcM(0x94 + x);
    And(0x3F);
    Sta(0x94 + x);
}

// CODE_2997F6 ($2997F6; line 79070): the platform's on-screen centre
// ($0E, $0D) and $0C: a bit per ball whose X (walking from the far end in
// the steps DATA_21C64D points at) is on another screen, or $FF when the
// centre is not on screen vertically.
void LevelEngine::CODE_2997F6() {
    LdaImm(0x00);
    Sta(0x0C);
    Sta(0x0A);
    Lda(0x01);
    Clc();
    AdcM(0x03);
    Clc();
    AdcM(0x05);
    Sta(0x0B);
    Pha();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(0x0B);
    Sta(0x0B);
    Pla();
    if (!N()) goto CODE_299813;
    DecM(0x0A);
CODE_299813:
    Lda(Ram::Level_NorSpr_XPosHi + x);
    SbcM(0x0A);
    Sta(0x0A);
    LdyImm(0x00);
CODE_29981B:
    Lda(0x0B);
    CmpM(0x0210);
    Lda(0x0A);
    SbcM(0x12);
    if (Z()) goto CODE_29982D;
    Lda(kDATA_21C653 + y);
    OraM(0x0C);
    Sta(0x0C);
CODE_29982D:
    Stx(0x0E);
    Ldx(kDATA_21C64D + y);
    Lda(0x00 + x);
    Pha();
    Clc();
    AdcM(0x0B);
    Sta(0x0B);
    Ldx(0x0E);
    Sty(0x0F);
    LdyImm(0x00);
    Pla();
    if (!N()) goto CODE_299844;
    Dey();
CODE_299844:
    Tya();
    AdcM(0x0A);
    Sta(0x0A);
    Ldy(0x0F);
    Iny();
    Cpy(0x07);
    if (!Z()) goto CODE_29981B;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(0x0543);
    Sta(0x0D);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Cmp(0x01);
    if (!Z()) goto CODE_29986E;
    Lda(0x0D);
    Cmp(0xE0);
    if (!C()) return;
CODE_29986E:
    LdaImm(0xFF);
    Sta(0x0C);
}

// CODE_29A300 ($29A300; line 80006): a 3x4 block of 8x8 tiles (DB = $29):
// DATA_29A2A0/DATA_29A2D0's twelve, one of four sets by facing ($0679 = $40)
// and header setting $1B, in three columns 8 apart. With 16-bit X, `TXA /
// ADC #$18 / TAX` also takes B, the high byte of the 16-bit X sum computed
// before it (retail).
void LevelEngine::CODE_29A300() {
    Phb();
    Phk(0x29);
    Plb();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0A);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0B);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x07);
    Rep(0x30);
    Lda(0x0A);
    Sec();
    SbcM(0x0210);
    Sta(0x0A);
    Clc();
    Adc(0x0008);
    Sta(0x0C);
    Clc();
    Adc(0x0008);
    Sta(0x0E);
    Sep(0x20);
    Ldy(0x00C6 + x);
    Phy();
    Lda(0x0679 + x);
    LdxImm(0x000C);
    Stx(0x08);
    Cmp(0x40);
    if (!Z()) goto CODE_29A33A;
    LdxImm(0x0000);
CODE_29A33A:
    Lda(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Cmp(0x1B);
    if (!Z()) goto CODE_29A346;
    Txa();
    Clc();
    Adc(0x18);
    Tax();
CODE_29A346:
    Lda(kDATA_29A2A0 + x);
    Sta(Tl(0) + y);
    Lda(kDATA_29A2D0 + x);
    Sta(Pr(0) + y);
    Iny();
    Iny();
    Iny();
    Iny();
    Inx();
    DecM(0x08);
    if (!Z()) goto CODE_29A346;
    LdxImm(0x0000);
    Ply();
    Phy();
CODE_29A360:
    Lda(0x0A + x);
    Sta(Xd(0) + y);
    Sta(Xd(1) + y);
    Sta(Xd(2) + y);
    Sta(Xd(3) + y);
    Lda(0x07);
    Sta(Yd(0) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(1) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(2) + y);
    Clc();
    Adc(0x08);
    Sta(Yd(3) + y);
    Rep(0x20);
    Tya();
    Clc();
    Adc(0x0010);
    Tay();
    Sep(0x20);
    Inx();
    Inx();
    Cpx(0x0006);
    if (!C()) goto CODE_29A360;
    Sep(0x10);
    Rep(0x20);
    Pla();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdxImm(0x00);
CODE_29A3A2:
    Lda(0x0B + x);
    if (Z()) goto CODE_29A3A8;
    LdaImm(0x01);
CODE_29A3A8:
    Sta(Sz(0) + y);
    Sta(Sz(1) + y);
    Sta(Sz(2) + y);
    Sta(Sz(3) + y);
    Iny();
    Iny();
    Iny();
    Iny();
    Inx();
    Inx();
    Cpx(0x06);
    if (!C()) goto CODE_29A3A2;
    Ldx(0x9B);
    Plb();
}

// CODE_29A57E ($29A57E; line 80338): mirror the sprite's X and its two
// saved X positions ($7FC532/$7FC542, $7FC53A/$7FC54A) about the pivot
// ($1CD7/$1CC8), and the next 4 OAM entries (an 8-bit add to $C6: no carry
// into its high byte, retail).
void LevelEngine::CODE_29A57E() {
    Lda(0x1CD7 + x);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Lda(0x1CC8 + x);
    SbcM(Ram::Level_NorSpr_XPosHi + x);
    Tay();
    Pla();
    Clc();
    AdcM(0x1CD7 + x);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Tya();
    AdcM(0x1CC8 + x);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(0x1CD7 + x);
    Sec();
    SbcM(0x7FC532 + x);
    Pha();
    Lda(0x1CC8 + x);
    SbcM(0x7FC542 + x);
    Tay();
    Pla();
    Clc();
    AdcM(0x1CD7 + x);
    Sta(0x7FC532 + x);
    Tya();
    AdcM(0x1CC8 + x);
    Sta(0x7FC542 + x);
    Lda(0x1CD7 + x);
    Sec();
    SbcM(0x7FC53A + x);
    Pha();
    Lda(0x1CC8 + x);
    SbcM(0x7FC54A + x);
    Tay();
    Pla();
    Clc();
    AdcM(0x1CD7 + x);
    Sta(0x7FC53A + x);
    Tya();
    AdcM(0x1CC8 + x);
    Sta(0x7FC54A + x);
    Lda(0xC6 + x);
    Clc();
    Adc(0x10);
    Sta(0xC6 + x);
}

// CODE_29A5E4 ($29A5E4; line 80389): the same about the pivot's Y
// ($1CDC/$0689).
void LevelEngine::CODE_29A5E4() {
    Lda(0x1CDC + x);
    Sec();
    SbcM(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Lda(0x0689 + x);
    SbcM(Ram::Level_NorSpr_YPosHi + x);
    Tay();
    Pla();
    Clc();
    AdcM(0x1CDC + x);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Tya();
    AdcM(0x0689 + x);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(0x1CDC + x);
    Sec();
    SbcM(0x7FC552 + x);
    Pha();
    Lda(0x0689 + x);
    SbcM(0x7FC562 + x);
    Tay();
    Pla();
    Clc();
    AdcM(0x1CDC + x);
    Sta(0x7FC552 + x);
    Tya();
    AdcM(0x0689 + x);
    Sta(0x7FC562 + x);
    Lda(0x1CDC + x);
    Sec();
    SbcM(0x7FC55A + x);
    Pha();
    Lda(0x0689 + x);
    SbcM(0x7FC56A + x);
    Tay();
    Pla();
    Clc();
    AdcM(0x1CDC + x);
    Sta(0x7FC55A + x);
    Tya();
    AdcM(0x0689 + x);
    Sta(0x7FC56A + x);
    Lda(0xC6 + x);
    Clc();
    Adc(0x10);
    Sta(0xC6 + x);
}

} // namespace Games::SMB3
