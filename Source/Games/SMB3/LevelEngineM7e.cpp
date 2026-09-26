// The remaining sprites (M7 unit e), $29F800-$28866F: register-level
// LevelEngine members, one per listing routine (see LevelEngine.h).
//
// Bowser ($18: world 8's last fight -- the jumps, the fire, the ground pound
// that breaks the floor, the fall through it and the door to the Princess),
// the boss projectile's drawing (CODE_29FE8F, Bowser's fire), the Spiny
// Cheep-Cheep ($17), the invisible P-switch door ($08) and five unused IDs
// ($01, $02, $04, $05, $0A).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Bowser's region sits at its labels'
// names; the unused sprites' macros are placed by %InsertMacroAtXPosition.
// Every routine runs with DB = $21 except CODE_29FE8F (DB = $29). Two state
// tables dispatch here (DATA_29F86A, Bowser's state; DATA_29F8D0, his
// attack). None of these routines ends `PLA / PLA / RTS`, and none calls one
// that does.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21B88C = 0x21B88C;  // the Spiny Cheep-Cheep's X speed per side of the player
constexpr uint32_t kDATA_21B88E = 0x21B88E;  // its Y acceleration per direction
constexpr uint32_t kDATA_21B890 = 0x21B890;  // and the Y speed that turns it round
constexpr uint32_t kDATA_21B898 = 0x21B898;  // sprite $02's frame per $0518
constexpr uint32_t kDATA_21B8BD = 0x21B8BD;  // sprite $02's player Y speed per $0518
constexpr uint32_t kDATA_21C8A7 = 0x21C8A7;  // the player's X speed off Bowser's head, per side
constexpr uint32_t kDATA_21C8A9 = 0x21C8A9;  // Bowser's jump X speed per distance/16
constexpr uint32_t kDATA_21C8B9 = 0x21C8B9;  // his turn-round frames
constexpr uint32_t kDATA_21C8BE = 0x21C8BE;  // and their X-flip bits
constexpr uint32_t kDATA_21C8C3 = 0x21C8C3;  // the X-speed sign toward the player, per side
constexpr uint32_t kDATA_21C8C5 = 0x21C8C5;  // the fire-breathing frames
constexpr uint32_t kDATA_21C8CD = 0x21C8CD;  // and their X-flip bits
constexpr uint32_t kDATA_21C8D5 = 0x21C8D5;  // the X flip that faces the player, per side
constexpr uint32_t kDATA_21C8D7 = 0x21C8D7;  // the frame per $1A63/16 (the breath)
constexpr uint32_t kDATA_21C8DF = 0x21C8DF;  // the fire's X speed per facing
constexpr uint32_t kDATA_21C8E1 = 0x21C8E1;  // the fire's X offset per facing
constexpr uint32_t kDATA_21C8E3 = 0x21C8E3;  // the fire's target height ($077B), random
constexpr uint32_t kDATA_21C8EB = 0x21C8EB;  // the broken floor tile's X offset per foot
constexpr uint32_t kDATA_21C8ED = 0x21C8ED;  // Bowser's six tiles per frame (Bowser tile atlas)
constexpr uint32_t kDATA_21C923 = 0x21C923;  // the tiles' X offsets (+6 when flipped)
constexpr uint32_t kDATA_21C92F = 0x21C92F;  // the tiles' Y offsets (+6 when flipped)
constexpr uint32_t kDATA_21C93F = 0x21C93F;  // the vertical-offscreen bit per tile row
constexpr uint32_t kDATA_21C945 = 0x21C945;  // the OAM slots (dw), per frame parity
constexpr uint32_t kDATA_21C95D = 0x21C95D;  // the door's sparkle Y, per half
constexpr uint32_t kDATA_21C95F = 0x21C95F;  // and X
constexpr uint32_t kDATA_21C963 = 0x21C963;  // the door's flashing colours (dw)
// Bank $29.
constexpr uint32_t kDATA_29F86A = 0x29F86A;  // Bowser's states
constexpr uint32_t kDATA_29F8D0 = 0x29F8D0;  // his attack states
constexpr uint32_t kDATA_29FF6C = 0x29FF6C;  // the boss projectile's three tiles per frame

// Bowser's OAM property bits: priority 2, palette 4, second name table.
constexpr uint8_t kBowserPropBits = 0x29;
// The Princess's door, once it opens: two 16x16 halves of this tile.
constexpr uint8_t kPeachDoorTile = 0x6A;
constexpr uint8_t kPeachDoorProp = 0x23;       // priority 2, palette 1, second name table
constexpr uint8_t kPeachDoorPaletteEntry = 0x91;  // the colour DATA_21C963 cycles
// The boss projectile's OAM property bits (X flip ORed in).
constexpr uint8_t kBossProjectileProp = 0x23;

constexpr uint32_t kState = Ram::NorSpr018_Bowser_CurrentState;           // $68,x
constexpr uint32_t kAttack = Ram::NorSpr018_Bowser_CurrentAttackState;    // $4D,x
constexpr uint32_t kFrame = Ram::NorSpr018_Bowser_AnimationFrame;         // $0669,x
constexpr uint32_t kPhaseTimer = Ram::NorSpr018_Bowser_AttackPhaseTimer;  // $06A6,x

// `.b dp,x` with a 16-bit X wraps in bank 0.
constexpr uint32_t Dp(uint32_t address) { return address & 0xFFFF; }

} // namespace

// SMB3_NorSpr018_Bowser_Status01_Main ($29F800; line 89868): Bowser's init --
// $22 fireballs to kill him.
void LevelEngine::SMB3_NorSpr018_Bowser_Status01_Main() {
    LdaImm(0x22);
    Sta(Ram::Level_NorSpr_FireballHPCounter + x);
    IncM(0x1FF9 + x);
}

// SMB3_NorSpr018_Bowser_Status02_Main ($29F809; line 89878): Bowser's main --
// the timers, his state, the breath, the contact (a stomp bounces the player
// off his head), and his drawing once he is awake.
void LevelEngine::SMB3_NorSpr018_Bowser_Status02_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_29F851;
    Lda(0x0520 + x);
    if (Z()) goto CODE_29F816;
    CODE_27DF2F();
CODE_29F816:
    Lda(0x1A63);
    if (Z()) goto CODE_29F81E;
    DecM(0x1A63);
CODE_29F81E:
    Lda(0x1A64);
    And(0x1F);
    if (Z()) goto CODE_29F828;
    DecM(0x1A64);
CODE_29F828:
    CODE_29F864();
    CODE_29FA82();
    CODE_279B70();
    Lda(0x0797 + x);
    if (Z()) goto CODE_29F851;
    LdaImm(0x08);
    Sta(0x0520 + x);
    Lda(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_29F851;
    LdaImm(0xD0);
    Sta(Ram::Level_Player_YSpeed);
    CODE_29FD18();
    Lda(kDATA_21C8A7 + y);
    Sta(0x8B);
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
CODE_29F851:
    Lda(kState + x);
    if (Z()) goto CODE_29F85E;
    CODE_29FC2A();
    Lda(kState + x);
    Cmp(0x01);
    if (Z()) return;
CODE_29F85E:
    LdaImm(0xFF);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
}

// CODE_29F864 ($29F864; line 89924): Bowser's state.
void LevelEngine::CODE_29F864() {
    Lda(kState + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_29F86A); i) {
        case 0: CODE_29F876(); return;
        case 1: CODE_29F8AB(); return;
        case 2: CODE_29FD5E(); return;
        case 3: CODE_29FDC3(); return;
        case 4: CODE_29FDDA(); return;
        case 5: CODE_29FDE9(); return;
        default: DispatchOverrun("DATA_29F86A", i);
    }
}

// CODE_29F876 ($29F876; line 89936): state 0, waiting -- once he is on
// screen with the camera at the room's left edge, lock the scroll, start
// the battle music and wake him.
void LevelEngine::CODE_29F876() {
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    if (!Z()) return;
    Lda(0x0210);
    Cmp(0x07);
    if (C()) return;
    LdaImm(0x00);
    Sta(0x0210);
    Sta(Ram::Level_Player_XSpeed);
    Lda(0xA6);
    if (!Z()) return;
    LdaImm(0xEF);
    Sta(0x0216);
    LdaImm(Def::LevelMusic_BowserBattle);
    Sta(Ram::Global_MusicCh1);
    IncM(Ram::Level_DisableScrollingFlag);
    LdaImm(0x02);
    Sta(0x0424);
    LdaImm(0x03);
    Sta(kAttack + x);
    LdaImm(0x30);
    Sta(kPhaseTimer + x);
    IncM(kState + x);
}

// CODE_29F8AB ($29F8AB; line 89962): state 1, fighting -- the fall check,
// a turn toward the player every 32 frames, then the attack state.
void LevelEngine::CODE_29F8AB() {
    CODE_29FD28();
    Lda(0x0565);
    And(0x1F);
    OraM(0x1A63);
    if (!Z()) goto CODE_29F8CA;
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Pha();
    CODE_29FA78();
    Pla();
    CmpM(Ram::Level_NorSpr_YXPPCCCT + x);
    if (Z()) goto CODE_29F8CA;
    Ora(0x13);
    Sta(0x1A64);
CODE_29F8CA:
    Lda(kAttack + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_29F8D0); i) {
        case 0: CODE_29F8D8(); return;
        case 1: CODE_29F964(); return;
        case 2: CODE_29F9E8(); return;
        case 3: CODE_29FA1A(); return;
        default: DispatchOverrun("DATA_29F8D0", i);
    }
}

// CODE_29F8D8 ($29F8D8; line 89986): attack 0, walking -- the turn-round
// frames, hopping on the floor, and at $0518 = $80 the jump toward the
// player.
void LevelEngine::CODE_29F8D8() {
    CODE_29FB22();
    Lda(0x1A64);
    And(0x1F);
    if (Z()) goto CODE_29F8F5;
    Lsr();
    Lsr();
    And(0x07);
    Tay();
    Lda(0x1A64);
    And(0x40);
    EorM(kDATA_21C8BE + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(kDATA_21C8B9 + y);
CODE_29F8F5:
    Sta(kFrame + x);
    Lda(0x0518 + x);
    if (!Z()) goto CODE_29F91F;
    CODE_29FB3B();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x40);
    if (!N()) goto CODE_29F908;
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_29F908:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    CODE_278B67();
    LdaImm(0x10);
    Ldy(kPhaseTimer + x);
    if (!Z()) goto CODE_29F91B;
    LdaImm(0xB0);
CODE_29F91B:
    Sta(0x0518 + x);
    return;
CODE_29F91F:  // while $0518 runs: the walk cycle, the jump at $80, the hop at 1
    Lda(0x1A64);
    And(0x1F);
    if (!Z()) goto CODE_29F929;
    IncM(kFrame + x);
CODE_29F929:
    Lda(0x0518 + x);
    Cmp(0x01);
    if (Z()) goto CODE_29F95F;
    Cmp(0x80);
    if (!Z()) return;
    LdaImm(0x01);
    Sta(kAttack + x);
    LdaImm(0xA0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_29FD18();
    Sty(0x00);
    Lda(0x0F);
    if (!N()) goto CODE_29F949;
    SMB3_UnnecessaryInvertARt_Main();
CODE_29F949:
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    And(0x0F);
    Tay();
    Lda(kDATA_21C8A9 + y);
    Ldy(0x00);
    Dey();
    if (!Z()) goto CODE_29F95C;
    SMB3_UnnecessaryInvertARt_Main();
CODE_29F95C:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    return;
CODE_29F95F:
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
}

// CODE_29F964 ($29F964; line 90065): attack 1, the jump -- falling under
// gravity, and over the player (moving toward him) the ground pound.
void LevelEngine::CODE_29F964() {
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_29F96B;
    CODE_29FB22();
CODE_29F96B:
    LdaImm(0x00);
    Sta(kFrame + x);
    CODE_29FB3B();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_29F97B;
    Cmp(0x50);
    if (C()) goto CODE_29F981;
CODE_29F97B:
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_29F981:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_29F989;
    Cmp(0xE0);
    if (!C()) { CODE_29F9B6(); return; }
CODE_29F989:
    CODE_29FD18();
    Lda(kDATA_21C8C3 + y);
    EorM(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) { CODE_29F9B6(); return; }
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Dey();
    if (Z()) { CODE_29F9B6(); return; }
    LdaImm(0x02);
    Sta(kAttack + x);
    LdaImm(0x0A);
    Sta(0x0518 + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    And(0xF0);
    Sta(0x0776 + x);
    LdaImm(0xE0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// CODE_29F9B6 ($29F9B6; line 90109): the landing -- the shake, the thud,
// and a random wait before attack 3 (the fire).
void LevelEngine::CODE_29F9B6() {
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    CODE_278B67();
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x2C);
    Sta(Ram::Level_ShakeLayer1Timer);
    LdaImm(Def::Define_SMAS_Sound0063_BulletShoot);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x0C);
    Sta(0x0520 + x);
    LdaImm(0x35);
    Sta(0x0518 + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x1F);
    Adc(0x67);  // no CLC: the carry CODE_278B67 left
    Sta(kPhaseTimer + x);
    Sta(0x1021 + x);
    LdaImm(0x03);
    Sta(kAttack + x);
}

// CODE_29F9E8 ($29F9E8; line 90133): attack 2, the ground pound -- line up
// on the tile column, then drop fast.
void LevelEngine::CODE_29F9E8() {
    LdaImm(0x00);
    Sta(0x1A63);
    LdaImm(0x06);
    Sta(kFrame + x);
    Lda(0x0518 + x);
    if (Z()) goto CODE_29FA07;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    CmpM(0x0776 + x);
    if (Z()) return;
    IncM(Ram::Level_NorSpr_XPosLo + x);
    if (!C()) return;  // the CMP's carry: left of the column
    DecM(Ram::Level_NorSpr_XPosLo + x);
    DecM(Ram::Level_NorSpr_XPosLo + x);
    return;
CODE_29FA07:
    CODE_29FB3B();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_29FA12;
    Cmp(0x70);
    if (C()) goto CODE_29FA17;
CODE_29FA12:
    Clc();
    Adc(0x06);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_29FA17:
    CODE_29F9B6();
}

// CODE_29FA1A ($29FA1A; line 90163): attack 3, standing -- the floor he
// pounded breaks, then the fire-breathing frames, and back to walking.
void LevelEngine::CODE_29FA1A() {
    CODE_29FB3B();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x40);
    if (!N()) goto CODE_29FA27;
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_29FA27:
    CODE_29FB8D();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_29FA34;
    CODE_278B67();
CODE_29FA34:
    Lda(0x0518 + x);
    if (Z()) goto CODE_29FA3F;
    LdaImm(0x07);
    Sta(kFrame + x);
    return;
CODE_29FA3F:
    Lda(kPhaseTimer + x);
    if (!Z()) goto CODE_29FA53;
    LdaImm(0x00);
    Sta(kAttack + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x7F);
    Ora(0x80);
    Sta(kPhaseTimer + x);
    return;
CODE_29FA53:
    Cmp(0x20);
    if (!C()) goto CODE_29FA6D;
    Lsr();
    Lsr();
    Clc();
    AdcM(0x1021 + x);
    And(0x07);
    Tay();
    Lda(kDATA_21C8C5 + y);
    Sta(kFrame + x);
    Lda(kDATA_21C8CD + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    return;
CODE_29FA6D:
    Cmp(0x0C);
    LdaImm(0x05);
    if (C()) goto CODE_29FA75;
    LdaImm(0x08);
CODE_29FA75:
    Sta(kFrame + x);
    CODE_29FA78();
}

// CODE_29FA78 ($29FA78; line 90216): face the player.
void LevelEngine::CODE_29FA78() {
    CODE_29FD18();
    Lda(kDATA_21C8D5 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
}

// CODE_29FA82 ($29FA82; line 90222): while $1A63 runs, the breath frames,
// and the fire at $1A63 = $10.
void LevelEngine::CODE_29FA82() {
    Lda(0x1A63);
    if (Z()) return;
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    And(0x07);
    Tay();
    Lda(kDATA_21C8D7 + y);
    Sta(kFrame + x);
    Lda(0x1A63);
    Cmp(0x10);
    if (!Z()) return;
    CODE_29FA9F();
}

// CODE_29FA9F ($29FA9F; line 90240): spawn his fire (a boss projectile,
// kind 2) in a free slot 0-4, at his mouth, aimed at a random height.
void LevelEngine::CODE_29FA9F() {
    LdyImm(0x04);
CODE_29FAA1:
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (Z()) goto CODE_29FAAA;
    Dey();
    if (!N()) goto CODE_29FAA1;
    return;
CODE_29FAAA:
    Tya();
    Tax();
    CODE_279C97();
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(Def::SpriteID_NorSpr075_BossProjectile);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x02);
    Sta(0x68 + x);
    LdaImm(0x10);
    Sta(Ram::Level_NorSpr_YSpeed + y);
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + y);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    Asl();
    Rol();
    And(0x01);
    Tax();
    Stx(0x00);
    Lda(kDATA_21C8DF + x);
    Sta(Ram::Level_NorSpr_XSpeed + y);
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_NorSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Ldx(0x00);
    Clc();
    AdcM(kDATA_21C8E1 + x);
    Sta(Ram::Level_NorSpr_XPosLo + y);
    Cmp(0xF0);
    if (!C()) goto CODE_29FB05;
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!Z()) goto CODE_29FB05;
    Sta(Ram::Level_NorSpr_XPosLo + y);  // facing left past $F0: X = 0 (no carry into the high byte)
CODE_29FB05:
    Lda(Ram::Global_RandomByte02 + y);
    And(0x07);
    Tax();
    Lda(kDATA_21C8E3 + x);
    Sta(0x077B + y);
    LdaImm(0x01);
    Sta(0x1FE9 + y);
    Asl();
    Sta(0x0518 + y);
    LdaImm(Def::Define_SMAS_Sound0060_BowserBreathFire);
    Sta(Ram::Global_SoundCh1);
    Ldx(0x9B);
}

// CODE_29FB22 ($29FB22; line 90307): the breath timer -- when $1A65 runs
// out, a random $60-$9F wait and a new breath ($1A63 = $3F).
void LevelEngine::CODE_29FB22() {
    Lda(0x1A65);
    if (!Z()) goto CODE_29FB37;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x3F);
    Adc(0x60);  // no CLC: the BNE's carry, whatever the caller left
    Sta(0x1A65);
    LdaImm(0x3F);
    Sta(0x1A63);
    return;
CODE_29FB37:
    DecM(0x1A65);
}

// CODE_29FB3B ($29FB3B; line 90322): move him, stop him at the room's
// edges, and collide both halves of his body with the level (during the
// ground pound, remembering the tile under each foot).
void LevelEngine::CODE_29FB3B() {
    CODE_27A7F0();
    CODE_27A7E5();
    Ldy(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_29FB59;
    if (N()) goto CODE_29FB51;
    Cpy(0xE0);
    if (C()) goto CODE_29FB55;
    goto CODE_29FB59;  // BCC: always
CODE_29FB51:
    Cpy(0x08);
    if (C()) goto CODE_29FB59;
CODE_29FB55:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_29FB59:
    CODE_278B93();
    Lda(kAttack + x);
    Cmp(0x02);
    if (!Z()) goto CODE_29FB69;
    Lda(0x1F76);
    Sta(0x1A61);
CODE_29FB69:
    Lda(0xA7 + x);
    Pha();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Clc();
    Adc(0x10);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    CODE_278B93();
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Pla();
    OraM(0xA7 + x);
    Sta(0xA7 + x);
    Lda(kAttack + x);
    Cmp(0x02);
    if (!Z()) return;
    Lda(0x1F76);
    Sta(0x1A62);
}

// CODE_29FB8D ($29FB8D; line 90368): a foot that landed on a breakable
// floor tile ($9C) breaks it -- one per frame.
void LevelEngine::CODE_29FB8D() {
    LdyImm(0x01);
CODE_29FB8F:
    Lda(0x1A61 + y);
    Cmp(0x9C);
    if (!Z()) goto CODE_29FBC6;
    LdaImm(0x00);
    Sta(0x1A61 + y);
    LdaImm(0x02);
    Sta(0x0564);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x30);
    And(0xF0);
    Sta(0x052B);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(0x052A);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    AdcM(kDATA_21C8EB + y);
    And(0xF0);
    Sta(0x0529);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(0x0528);
    CODE_29FBCA();
    return;
CODE_29FBC6:
    Dey();
    if (!N()) goto CODE_29FB8F;
}

// CODE_29FBCA ($29FBCA; line 90401): the break -- the sound, the tile
// change, and a debris sprite (misc. extended sprite 0, kind 2) at the
// tile's on-screen position.
void LevelEngine::CODE_29FBCA() {
    LdaImm(Def::Define_SMAS_Sound0063_Thunder);
    Sta(Ram::Global_SoundCh3);
    CODE_279545();
    LdaImm(0x02);
    Sta(Ram::Level_MExtSpr_SpriteID);
    Lda(0x0543);
    Sta(0xD8);
    Lda(0x0542);
    Sta(0xD9);
    Lda(0x052A);
    Xba();
    Lda(0x052B);
    Rep(0x20);
    Sec();
    SbcM(0xD8);
    Sta(0xD8);
    Clc();
    Adc(0x0008);
    Sep(0x20);
    Sta(Ram::Level_MExtSpr_Table7E1FAB);
    Xba();
    Sta(Ram::Level_MExtSpr_Table7E00DF);
    Lda(0xD8);
    Sta(Ram::Level_MExtSpr_YPosLo);
    Lda(0xD9);
    Sta(Ram::Level_MExtSpr_Table7E1FB1);
    Lda(0x0528);
    Xba();
    Lda(0x0529);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sep(0x20);
    Sta(Ram::Level_MExtSpr_XPosLo);
    Xba();
    Sta(Ram::Level_MExtSpr_XPosHi);
    LdaImm(0x00);
    Sta(Ram::Level_MExtSpr_Table7E1FA8);
    Sta(Ram::Level_MExtSpr_Table7E1FAE);
    LdaImm(0xFA);
    Sta(Ram::Level_MExtSpr_Table7E1FA5);
}

// CODE_29FC2A ($29FC2A; line 90445): draw Bowser -- the frame's offsets and
// flips into $00-$05, then six 16x16 tiles.
void LevelEngine::CODE_29FC2A() {
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x01);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Sta(0x02);
    Sta(0x03);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x04);
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(0x05);
    Ldy(kFrame + x);
    Cpy(0x01);
    if (Z()) goto CODE_29FC52;
    Cpy(0x07);
    if (!Z()) goto CODE_29FC59;
CODE_29FC52:
    Lda(0x00);
    Clc();
    Adc(0x04);
    Sta(0x00);
CODE_29FC59:
    Cpy(0x08);
    if (Z()) goto CODE_29FC70;
    Cpy(0x04);
    if (Z()) goto CODE_29FC65;
    Cpy(0x06);
    if (!C()) goto CODE_29FC70;
CODE_29FC65:
    // The symmetric frames: the right column mirrors the left.
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    And(0x80);
    Sta(0x02);
    Ora(0x40);
    Sta(0x03);
CODE_29FC70:
    Lda(kFrame + x);
    Asl();
    Sta(0x0E);
    Asl();
    AdcM(0x0E);  // no CLC: the ASL's carry (clear for frames below $40)
    Sta(0x0E);
    Stz(0x0F);
    CODE_29FC7D();
}

// CODE_29FC7D ($29FC7D; line 90489): one of Bowser's six tiles ($0F),
// skipped when its row is off the screen vertically.
void LevelEngine::CODE_29FC7D() {
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    Asl();
    Sta(0x07);
    Asl();
    AdcM(0x07);
    Clc();
    AdcM(0x0F);
    Asl();
    Tay();
    Rep(0x20);
    Lda(kDATA_21C945 + y);
    Sta(0xC6);
    Sep(0x20);
    Ldx(0x0F);
    Lda(0x05);
    AndM(kDATA_21C93F + x);
    if (Z()) goto CODE_29FCA1;
    CODE_29FD0A();
    return;
CODE_29FCA1:
    Lda(0x0E);
    Clc();
    AdcM(0x0F);
    Tax();
    Lda(kDATA_21C8ED + x);
    Rep(0x10);
    Ldy(0xC6);
    Sta(OAMBuffer::Tile(0) + y);
    Sep(0x10);
    Ldx(0x0F);
    Lda(0x02);
    if (!N()) goto CODE_29FCBE;
    Txa();
    Clc();
    Adc(0x06);
    Tax();
CODE_29FCBE:
    Lda(0x00);
    Clc();
    AdcM(kDATA_21C92F + x);
    Rep(0x10);
    Ldy(0xC6);
    Sta(OAMBuffer::YDisp(0) + y);
    Sep(0x10);
    Ldx(0x0F);
    Txa();
    And(0x01);
    Ror();
    Lda(0x02);
    if (!C()) goto CODE_29FCD9;
    Lda(0x03);
CODE_29FCD9:
    Ora(kBowserPropBits);
    Rep(0x10);
    Ldy(0xC6);
    Sta(OAMBuffer::Prop(0) + y);
    Sep(0x10);
    Lda(0x02);
    And(0x40);
    if (Z()) goto CODE_29FCEF;
    Txa();
    Clc();
    Adc(0x06);
    Tax();
CODE_29FCEF:
    Lda(0x01);
    Clc();
    AdcM(kDATA_21C923 + x);
    Rep(0x10);
    Ldy(0xC6);
    Sta(OAMBuffer::XDisp(0) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x0002);
    Sta(OAMTileSizeBuffer::Slot(0) + y);  // 16-bit: the next slot's size byte gets 0
    Sep(0x30);
    CODE_29FD0A();
}

// CODE_29FD0A ($29FD0A; line 90570): the next tile, until all six.
void LevelEngine::CODE_29FD0A() {
    IncM(0x0F);
    Lda(0x0F);
    Cmp(0x06);
    if (!Z()) { CODE_29FC7D(); return; }
    Ldx(0x9B);
}

// CODE_29FD18 ($29FD18; line 90581): which side of Bowser's middle the
// player is on (Y), measured from X + 8.
void LevelEngine::CODE_29FD18() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
}

// CODE_29FD28 ($29FD28; line 90592): fallen through the floor (or killed
// by fireballs): state 2, falling.
void LevelEngine::CODE_29FD28() {
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Cmp(0x01);
    if (N()) goto CODE_29FD34;
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Cmp(0x88);
    if (C()) goto CODE_29FD44;
CODE_29FD34:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) return;
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_29FD44:
    LdaImm(0x02);
    Sta(kState + x);
    Lsr();
    Sta(0x05F3);
    LdaImm(0x06);
    Sta(kFrame + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Sta(0x1A63);
    LdaImm(0x30);
    Sta(kPhaseTimer + x);
}

// CODE_29FD5E ($29FD5E; line 90622): state 2, falling -- the music, upside
// down if the fireballs killed him, and at Y page 4 the landing far below.
void LevelEngine::CODE_29FD5E() {
    Ldy(kPhaseTimer + x);
    Dey();
    if (!Z()) goto CODE_29FD6E;
    LdaImm(0x01);
    Sta(0x02D9);
    LdaImm(Def::LevelMusic_BowserFell);
    Sta(Ram::Global_MusicCh1);
CODE_29FD6E:
    Lda(Ram::Level_NorSpr_FireballHPCounter + x);
    Cmp(0x01);
    if (!N()) goto CODE_29FD7C;
    AslM(Ram::Level_NorSpr_YXPPCCCT + x);
    Sec();
    RorM(Ram::Level_NorSpr_YXPPCCCT + x);
CODE_29FD7C:
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x25);
    if (!N()) goto CODE_29FD88;
    IncM(Ram::Level_NorSpr_YSpeed + x);
CODE_29FD88:
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Cmp(0x04);
    if (N()) goto CODE_29FDA9;
    IncM(kState + x);
    LdaImm(0xD0);  // USA: the else arm ($B0 is PAL's)
    Sta(0x0518 + x);
    LdaImm(0x80);
    Sta(Ram::Level_ShakeLayer1Timer);
    LdaImm(Def::Define_SMAS_Sound0063_BulletShoot);
    Sta(Ram::Global_SoundCh3);
    Lda(0xA6);
    if (!Z()) goto CODE_29FDA9;
    LdaImm(0xC0);
    Sta(Ram::Level_Player_YSpeed);
    IncM(0xA6);
CODE_29FDA9:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Clc();
    Adc(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Pha();
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Main();
    Pla();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
}

// CODE_29FDC3 ($29FDC3; line 90680): state 3, the pause -- then the world
// clear music.
void LevelEngine::CODE_29FDC3() {
    Lda(0x0518 + x);
    if (!Z()) return;
    LdaImm(Def::LevelMusic_WorldClear);
    Sta(Ram::Global_MusicCh1);
    LdaImm(0x00);  // USA: the else arm ($A8 is PAL's)
    Sta(0x02E3);
    LdaImm(0x02);  // USA: the else arm ($01 is PAL's)
    Sta(0x02E4);
    IncM(kState + x);
}

// CODE_29FDDA ($29FDDA; line 90701): state 4, until the music ends -- then
// the door's timer.
void LevelEngine::CODE_29FDDA() {
    CODE_278A17();
    if (!Z()) return;
    LdaImm(0x30);
    Sta(Ram::Level_PeachDoorOpenTimer);
    IncM(kState + x);
}

// CODE_29FDE9 ($29FDE9; line 90710): state 5, the Princess's door -- it
// opens with two sparkles, then it flashes and Up in front of it ends the
// game.
void LevelEngine::CODE_29FDE9() {
    Lda(Ram::Level_PeachDoorOpenTimer);
    if (Z()) goto CODE_29FE1E;
    Dea();
    Sta(Ram::Level_PeachDoorOpenTimer);
    Cmp(0x10);
    if (!Z()) return;
    LdaImm(Def::Define_SMAS_Sound0060_PeachDoorOpen);
    Sta(Ram::Global_SoundCh1);
    LdaImm(Def::LevelMusic_StopMusicCommand);
    Sta(Ram::Global_MusicCh1);
    LdyImm(0x01);
CODE_29FE04:
    LdaImm(0x01);
    Sta(Ram::Level_MExtSpr_SpriteID + y);
    Lda(kDATA_21C95D + y);
    Sta(Ram::Level_MExtSpr_YPosLo + y);
    Lda(kDATA_21C95F + y);
    Sta(Ram::Level_MExtSpr_XPosLo + y);
    LdaImm(0x1F);
    Sta(Ram::Level_MExtSpr_Table7E1FAE + y);
    Dey();
    if (!N()) goto CODE_29FE04;
    return;
CODE_29FE1E:
    Rep(0x10);
    LdyImm(0x0001);
    LdxImm(0x0080);
CODE_29FE26:
    Lda(kDATA_21C95F + y);
    Sta(OAMBuffer::XDisp(0) + x);
    Lda(kDATA_21C95D + y);
    Sta(OAMBuffer::YDisp(0) + x);
    LdaImm(kPeachDoorTile);
    Sta(OAMBuffer::Tile(0) + x);
    LdaImm(kPeachDoorProp);
    Sta(OAMBuffer::Prop(0) + x);
    Phx();
    Rep(0x20);
    Txa();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    LdaImm(0x02);
    Sta(OAMTileSizeBuffer::Slot(0) + x);
    Plx();
    Inx();
    Inx();
    Inx();
    Inx();
    Dey();
    if (!N()) goto CODE_29FE26;
    Sep(0x10);
    Lda(0x55);
    if (Z()) goto CODE_29FE78;
    Lda(0x5E);
    Sec();
    Sbc(0xE4);
    Cmp(0x08);
    if (C()) goto CODE_29FE78;
    Lda(0x70);
    Cmp(0x48);
    if (!C()) goto CODE_29FE78;
    Lda(Ram::Global_ControllerHold1);
    And(Joy::DPadU >> 8);
    if (Z()) goto CODE_29FE78;
    Sta(Ram::Level_TriggerEndingFlag);
    LdaImm(0x00);
    Sta(0x0713);
    IncM(0x0014);
CODE_29FE78:
    Lda(Ram::Global_FrameCounter);
    And(0x0C);
    Lsr();
    Tay();
    Rep(0x20);
    Lda(kDATA_21C963 + y);
    Sta(PaletteMirror::LowByte(kPeachDoorPaletteEntry));
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
    Ldx(0x9B);
}

// CODE_29FE8F ($29FE8F; line 90798): draw a boss projectile (Bowser's fire,
// kind 2): three tiles, the flame's frame cycling on $0691.
void LevelEngine::CODE_29FE8F() {
    Phb();
    Phk(0x29);
    Plb();  // DB = $29
    Lda(0x0691 + x);
    if (Z()) goto CODE_29FE9A;
    DecM(0x0691 + x);
CODE_29FE9A:
    Rep(0x10);
    Stz(0xDD);
    Ldy(Dp(0xC6 + x));
    Stz(0xD8);
    Lda(0x0669 + x);
    if (!Z()) goto CODE_29FEB9;
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Sta(OAMBuffer::YDisp(2) + y);
    Sta(OAMBuffer::YDisp(3) + y);
    Sep(0x10);
    Plb();
    return;
CODE_29FEB9:
    Cmp(0x07);
    if (Z()) goto CODE_29FEC1;
    LdaImm(0x0C);
    Sta(0xDD);
CODE_29FEC1:
    Lda(0x0691 + x);
    if (!Z()) goto CODE_29FECB;
    LdaImm(0x17);
    Sta(0x0691 + x);
CODE_29FECB:
    And(0xF8);
    Lsr();
    Clc();
    AdcM(0xDD);
    Phx();
    Xba();
    LdaImm(0x00);
    Xba();
    Tax();
    Lda(kDATA_29FF6C + x);
    Sta(OAMBuffer::Tile(0) + y);
    Lda(kDATA_29FF6C + 0x01 + x);
    Sta(OAMBuffer::Tile(1) + y);
    Lda(kDATA_29FF6C + 0x02 + x);
    Sta(OAMBuffer::Tile(2) + y);
    Plx();
    Lda(Dp(Ram::Level_NorSpr_XPosLo + x));
    Sta(0xD8);
    Lda(Dp(Ram::Level_NorSpr_XPosHi + x));
    Sta(0xD9);
    Rep(0x20);
    Lda(0x0679 + x);
    And(0x0040);
    if (!Z()) goto CODE_29FF01;
    LdaImm(0x0010);
    goto CODE_29FF04;
CODE_29FF01:
    LdaImm(0xFFF8);
CODE_29FF04:
    Sta(0xDA);
    Lda(0xD8);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Clc();
    AdcM(0xDA);
    Sta(0xDA);
    Sep(0x20);
    Sta(OAMBuffer::XDisp(1) + y);
    Sta(OAMBuffer::XDisp(2) + y);
    Lda(0xD8);
    Sta(OAMBuffer::XDisp(0) + y);
    Lda(Dp(Ram::Level_NorSpr_YPosLo + x));
    Sec();
    SbcM(0x0216);
    Sta(OAMBuffer::YDisp(0) + y);
    Sta(OAMBuffer::YDisp(1) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(2) + y);
    LdaImm(0xF0);
    Sta(OAMBuffer::YDisp(3) + y);
    Lda(0x0679 + x);
    And(0x40);
    Ora(kBossProjectileProp);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Sta(OAMBuffer::Prop(2) + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    if (Z()) goto CODE_29FF57;
    LdaImm(0x03);
    goto CODE_29FF59;
CODE_29FF57:
    LdaImm(0x02);
CODE_29FF59:
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Lda(0xDB);
    if (Z()) goto CODE_29FF62;
    LdaImm(0x01);
CODE_29FF62:
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Sta(OAMTileSizeBuffer::Slot(2) + y);
    Sep(0x10);
    Plb();
}

// SMB3_NorSpr001_UnusedSprite_Status01_Main ($2886D5; line 110377): unused
// sprite $01's init.
void LevelEngine::SMB3_NorSpr001_UnusedSprite_Status01_Main() {
    LdaImm(0x00);
    Sta(0x0679 + x);
    Sta(0x0689 + x);
}

// SMB3_NorSpr001_UnusedSprite_Status02_Main ($2886DE; line 110391): unused
// sprite $01's main -- a block the player pushes.
void LevelEngine::SMB3_NorSpr001_UnusedSprite_Status02_Main() {
    Lda(0x0689 + x);
    if (!Z()) goto CODE_2886EA;
    CODE_27A317();
    SMB3_NorSpr001_UnusedSprite_Status02_CODE_2886EE();
    return;
CODE_2886EA:
    CODE_288715();
    SMB3_NorSpr001_UnusedSprite_Status02_CODE_2886EE();
}

// SMB3_NorSpr001_UnusedSprite_Status02_CODE_2886EE ($2886EE; line 110399):
// the gravity, then pushed along at the player's speed off the tile grid.
void LevelEngine::SMB3_NorSpr001_UnusedSprite_Status02_CODE_2886EE() {
    CODE_288FAF();
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Sta(0x0669 + x);
    Lda(0xC1);
    if (Z()) goto CODE_28870C;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    And(0x0F);
    if (Z()) goto CODE_28870C;
    LdyImm(0x0F);
    Lda(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_28870A;
    LdyImm(0xF1);
CODE_28870A:
    Sty(Ram::Level_NorSpr_XSpeed + x);
CODE_28870C:
    CODE_279EBC();
    CODE_279BC4();
}

// SMB3_NorSpr002_UnusedSprite_Status01_Main ($28877C; line 110429): unused
// sprite $02's init -- gone unless $0603 = $0604, else placed under the
// player, who is held ($A6).
void LevelEngine::SMB3_NorSpr002_UnusedSprite_Status01_Main() {
    LdaImm(0x00);
    Sta(0x057C);
    Lda(0x0603);
    EorM(0x0604);
    if (Z()) goto CODE_28878F;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    return;
CODE_28878F:
    Lda(Ram::Level_Player_YPosHi);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Level_Player_YPosLo);
    Clc();
    Adc(0x20);
    And(0xF0);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    if (!C()) goto CODE_2887A0;
    IncM(Ram::Level_NorSpr_YPosHi + x);
CODE_2887A0:
    Lda(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_Player_XPosHi);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    LdaImm(0x0B);
    Sta(0x0518 + x);
    Sta(0xA6);
    LdaImm(0x00);
    Sta(0x0679 + x);
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(0xB0);
    Sta(0x0689 + x);
}

// SMB3_NorSpr002_UnusedSprite_Status02_Main ($2887BC; line 110472): unused
// sprite $02's main -- a springboard: the player rides it down and is
// launched when $0518 runs out (higher with A/B pressed late).
//
// Retail bug kept: the routine ends RTS where it needs RTL. The RTS takes
// two bytes of SMB3_NorSprStatus02_Normal's JSL return and lands in bank $28
// at $289D43 with the bank byte left on the stack: the cartridge crashes.
// The port cannot follow it there and stops the frame (reported like an
// untranslated routine). Only the launch frame ($0518 = 0) returns cleanly.
void LevelEngine::SMB3_NorSpr002_UnusedSprite_Status02_Main() {
    LdaImm(0x01);
    Sta(0xA6);
    Ldy(0x0518 + x);
    if (!Z()) goto CODE_2887D3;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(0x0689 + x);
    Sta(Ram::Level_Player_YSpeed);
    Sta(0x0579);
    return;
CODE_2887D3:
    Ldy(0x0518 + x);
    Lda(kDATA_21B898 + y);
    Sta(0x0669 + x);
    Lda(kDATA_21B8BD + y);
    Sta(Ram::Level_Player_YSpeed);
    Lda(0x0518 + x);
    Cmp(0x07);
    if (!N()) goto CODE_2887F3;
    Lda(Ram::Global_ControllerPress1);
    And(Joy::A | (Joy::B >> 8));
    if (Z()) goto CODE_2887F3;
    LdaImm(0x88);
    Sta(0x0689 + x);
CODE_2887F3:
    CODE_279EBC();
    Untranslated("SMB3_NorSpr002_UnusedSprite_Status02_Main's RTS ($2887F7): the cartridge crashes into $289D43");
}

// SMB3_NorSpr004_UnusedStickySprite_Status01_Main ($2887F8; line 110511):
// unused sprite $04's init -- walk toward the player's side of the screen.
void LevelEngine::SMB3_NorSpr004_UnusedStickySprite_Status01_Main() {
    LdaImm(0x40);
    Sta(0x0679 + x);
    LdyImm(0x08);
    Lda(0x25);
    if (!Z()) goto CODE_288808;
    Sta(0x0679 + x);
    LdyImm(0xF8);
CODE_288808:
    Sty(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr004_UnusedStickySprite_Status02_Main ($28880B; line 110531):
// unused sprite $04's main.
void LevelEngine::SMB3_NorSpr004_UnusedStickySprite_Status02_Main() {
    CODE_27A317();
    CODE_288FAF();
    CODE_279F70();
    IncM(0x0518 + x);
    CODE_279F52();
    CODE_279BC4();
}

// SMB3_NorSpr005_UnusedBouncyEnemy_Status01_Main ($288835; line 110549):
// unused sprite $05's init (the same as $04's).
void LevelEngine::SMB3_NorSpr005_UnusedBouncyEnemy_Status01_Main() {
    LdaImm(0x40);
    Sta(0x0679 + x);
    LdyImm(0x08);
    Lda(0x25);
    if (!Z()) goto CODE_288845;
    Sta(0x0679 + x);
    LdyImm(0xF8);
CODE_288845:
    Sty(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr005_UnusedBouncyEnemy_Status02_Main ($288848; line 110569):
// unused sprite $05's main -- now and then it crouches ($0518 = $90) and
// either turns toward the player or hops if below him.
void LevelEngine::SMB3_NorSpr005_UnusedBouncyEnemy_Status02_Main() {
    Lda(0x0518 + x);
    if (!Z()) goto CODE_288869;
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_2888AB;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x3F);
    if (!Z()) goto CODE_2888AB;
    Lda(Ram::Global_RandomByte02 + x);
    And(0x80);
    Asl();
    Rol();
    Sta(0x0689 + x);
    LdaImm(0x90);
    Sta(0x0518 + x);
CODE_288869:
    Lda(0x0518 + x);
    Cmp(0x01);
    if (!Z()) goto CODE_28889D;
    Lda(0x0689 + x);
    if (Z()) goto CODE_288886;
    CODE_27A7AE();
    EorM(0x0679 + x);
    And(0x40);
    if (Z()) goto CODE_2888AB;
    CODE_279906();
    goto CODE_2888AB;
CODE_288886:
    Lda(Ram::Level_NorSpr_YPosHi + x);
    CmpM(Ram::Level_Player_YPosHi);
    if (N()) goto CODE_2888AB;
    if (!Z()) goto CODE_288894;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    CmpM(Ram::Level_Player_YPosLo);
    if (!C()) goto CODE_288897;
CODE_288894:
    IncM(0x0518 + x);
CODE_288897:
    LdaImm(0xE0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    goto CODE_2888AB;
CODE_28889D:
    LdaImm(0x01);
    Ldy(0x0689 + x);
    if (!Z()) goto CODE_2888A6;
    LdaImm(0x02);
CODE_2888A6:
    Sta(0x0669 + x);
    goto CODE_2888AE;
CODE_2888AB:
    CODE_288FAF();
CODE_2888AE:
    CODE_279F70();
    CODE_27A317();
    CODE_279EBC();
    CODE_279BC4();
}

// SMB3_NorSpr008_InvisiblePSwitchDoor_Status01_Main ($2893C9; line 110891):
// the invisible P-switch door's init -- one pixel up.
void LevelEngine::SMB3_NorSpr008_InvisiblePSwitchDoor_Status01_Main() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    if (!Z()) goto CODE_2893CF;
    DecM(Ram::Level_NorSpr_YPosHi + x);
CODE_2893CF:
    DecM(Ram::Level_NorSpr_YPosLo + x);
}

// SMB3_NorSpr008_InvisiblePSwitchDoor_Status02_Main ($28942D; line 110908):
// the invisible P-switch door's main -- while the P-switch runs, Up in the
// doorway takes the player through ($0414 = 1, or 3 with $0379 set).
void LevelEngine::SMB3_NorSpr008_InvisiblePSwitchDoor_Status02_Main() {
    CODE_279BC4();
    Lda(Ram::Level_PSwitchTimer);
    if (Z()) return;  // BEQ SMB3_NorSpr007_SecretToadHouseWarp_Status02_CODE_28942C, an RTL
    Lda(0x9C);
    if (!Z()) goto CODE_28946C;
    Lda(0xA6);
    if (!Z()) goto CODE_28946C;
    Lda(Ram::Global_ControllerHold1);
    And(Joy::DPadU >> 8);
    if (Z()) goto CODE_28946C;
    CODE_27A7AE();
    Lda(0x0E);
    Clc();
    Adc(0x02);
    Cmp(0x04);
    if (C()) goto CODE_28946C;
    CODE_27A7C5();
    IncM(0x0E);
    if (!Z()) goto CODE_28946C;
    LdyImm(0x01);
    Lda(0x0379);
    if (Z()) goto CODE_289462;
    LdyImm(0x03);
CODE_289462:
    Sty(0x0414);
    LdaImm(0x00);
    Sta(0x0713);
    Sta(Ram::Level_Player_XSpeed);
CODE_28946C:
    CODE_279F52();
}

// SMB3_NorSpr00A_UnusedPushableBlock_Status01_Main ($288C23; line 111125):
// unused sprite $0A's init.
void LevelEngine::SMB3_NorSpr00A_UnusedPushableBlock_Status01_Main() {
    LdaImm(0x00);
    Sta(0x0679 + x);
}

// SMB3_NorSpr00A_UnusedPushableBlock_Status02_Main ($288C29; line 111138):
// unused sprite $0A's main -- falls, stands still, blinks every 8 frames.
void LevelEngine::SMB3_NorSpr00A_UnusedPushableBlock_Status02_Main() {
    CODE_27A317();
    CODE_288FAF();
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(Ram::Global_FrameCounter);
    And(0x08);
    Lsr();
    Lsr();
    Lsr();
    Sta(0x0669 + x);
    CODE_279EBC();
    CODE_279BC4();
}

// SMB3_NorSpr017_SpinyCheepCheep_Status01_Main ($288654; line 111645): the
// Spiny Cheep-Cheep's init -- swim toward the player, within $30 pixels of
// the spawn point either way.
void LevelEngine::SMB3_NorSpr017_SpinyCheepCheep_Status01_Main() {
    IncM(0x06B7 + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21B88C + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sec();
    Sbc(0x30);
    Sta(0x1CC8 + x);
    Clc();
    Adc(0x60);
    Sta(0x1CCD + x);
}

// SMB3_NorSpr017_SpinyCheepCheep_Status02_Main ($28866F; line 111667): the
// Spiny Cheep-Cheep's main -- bob up and down, turn at either end of its
// range or at a wall, and flap.
void LevelEngine::SMB3_NorSpr017_SpinyCheepCheep_Status02_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_2886CF;
    IncM(0x68 + x);
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_28868F;
    Lda(0x4D + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21B88E + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CmpM(kDATA_21B890 + y);
    if (!Z()) goto CODE_28868F;
    IncM(0x4D + x);
CODE_28868F:
    CODE_27A7F0();
    CODE_27A7E5();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    CmpM(0x1CC8 + x);
    if (Z()) goto CODE_2886AD;
    CmpM(0x1CCD + x);
    if (Z()) goto CODE_2886AD;
    CODE_278B9B();
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_2886B9;
CODE_2886AD:
    CODE_279906();
    CODE_27A7F0();
    CODE_27A7F0();
CODE_2886B9:
    CODE_279B70();
    CODE_279BCC();
    Txa();
    Asl();
    Asl();
    AdcM(0x0565);  // no CLC: the ASL's carry (clear for slots 0-7)
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
CODE_2886CF:
    CODE_279EBC();
    SMB3_NorSpr017_SpinyCheepCheep_Status02_CODE_2886D3();
}

} // namespace Games::SMB3
