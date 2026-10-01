// The remaining sprites (M7 unit f), $289082-$28D75F: register-level
// LevelEngine members, one per listing routine (see LevelEngine.h).
//
// $1A (unknown), $1C (the unused strange reward block), $25 (the overworld
// pipe level controller), $29 (Spike), $2B (Kuribo's shoe), $2D (Boss Bass),
// $2E (the elevator platform), $2F (Boo), $30/$45 (the Hot Foots), $31/$32
// (Stretch), $3B (the following Cheep-Cheep), $3D (the fire-breathing
// Nipper), $3E (the buoyant platform), $40 (the Buster Beetle), $47 (the
// giant block handler), $48 (the mini Boss Bass) and $49 (the background
// cloud). The parts of these sprites M5 needed (the Hot Foot's and Spike's
// drawing, the Buster Beetle's block) are in LevelEngineSprites28a.cpp.
//
// Two routines leave the cartridge on the wrong return address (retail; the
// listing marks both "Crash"): $1C's main JMPs to CODE_288FAF, which ends
// RTS inside a JSL frame, and the wandering Hot Foot ($45) JSRs to
// CODE_28B5F8, which ends RTL. Both run the callee and then stop with
// Untranslated() where the cartridge would return into garbage.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Every label in this range sits at its
// name.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21BB30 = 0x21BB30;  // per-tileset flags ($0418); the high nibble picks Stretch's tile probe
constexpr uint32_t kDATA_21BBC0 = 0x21BBC0;  // the giant block's $0530 per contents
constexpr uint32_t kDATA_21BBC4 = 0x21BBC4;  // the three giant-block tiles the player can hit
constexpr uint32_t kDATA_21BBC7 = 0x21BBC7;  // and their graphics index ($0669)
constexpr uint32_t kDATA_21BBCB = 0x21BBCB;  // the giant block's bump Y speed per $0518
constexpr uint32_t kDATA_21BBD6 = 0x21BBD6;  // the four brick pieces' X offsets
constexpr uint32_t kDATA_21BBDA = 0x21BBDA;  // Y offsets
constexpr uint32_t kDATA_21BBDE = 0x21BBDE;  // X speeds
constexpr uint32_t kDATA_21BBE2 = 0x21BBE2;  // Y speeds
constexpr uint32_t kDATA_21BBE6 = 0x21BBE6;  // the giant block's tiles
constexpr uint32_t kDATA_21BBF6 = 0x21BBF6;  // and their flip bits
constexpr uint32_t kDATA_21BC06 = 0x21BC06;  // the Buster Beetle's starting X speed toward the player
constexpr uint32_t kDATA_21BC38 = 0x21BC38;  // the pipe controller's map X (a nibble per pipe end)
constexpr uint32_t kDATA_21BC50 = 0x21BC50;  // map Y
constexpr uint32_t kDATA_21BC68 = 0x21BC68;  // map X screen
constexpr uint32_t kDATA_21BC80 = 0x21BC80;  // and the map scroll
constexpr uint32_t kDATA_21BCAA = 0x21BCAA;  // Spike's per-slot phase added to the frame counter
constexpr uint32_t kDATA_21BCAF = 0x21BCAF;  // Boo's acceleration
constexpr uint32_t kDATA_21BCB1 = 0x21BCB1;  // and top speed
constexpr uint32_t kDATA_21BCB3 = 0x21BCB3;  // Stretch's starting X speed toward the player
constexpr uint32_t kDATA_21BCB5 = 0x21BCB5;  // the X flip toward the player ($40/$00)
constexpr uint32_t kDATA_21BCB8 = 0x21BCB8;  // Stretch's phase lengths
constexpr uint32_t kDATA_21BCC2 = 0x21BCC2;  // the buoyant platform's rest depth per weight
constexpr uint32_t kDATA_21BCC5 = 0x21BCC5;  // and its Y acceleration
constexpr uint32_t kDATA_21BD2B = 0x21BD2B;  // Spike's animation frame per throw step
constexpr uint32_t kDATA_21BF3D = 0x21BF3D;  // Boss Bass's jump distance per direction
constexpr uint32_t kDATA_21BF3F = 0x21BF3F;  // its X-speed limit test
constexpr uint32_t kDATA_21BF41 = 0x21BF41;  // its X acceleration
constexpr uint32_t kDATA_21BF43 = 0x21BF43;  // its turn-around distance
constexpr uint32_t kDATA_21BF45 = 0x21BF45;  // its bite reach
constexpr uint32_t kDATA_21BF4F = 0x21BF4F;  // the following Cheep-Cheep's jump distance
constexpr uint32_t kDATA_21BF51 = 0x21BF51;  // its X-speed limit test
constexpr uint32_t kDATA_21BF53 = 0x21BF53;  // its X acceleration
constexpr uint32_t kDATA_21BF55 = 0x21BF55;  // its turn-around distance
constexpr uint32_t kDATA_21C1F5 = 0x21C1F5;  // the mini Boss Bass's top speed
constexpr uint32_t kDATA_21C1F7 = 0x21C1F7;  // and acceleration
// Bank $28.
constexpr uint32_t kDATA_28B0EE = 0x28B0EE;  // CODE_28B094's four contents (dw)

// OAM literals.
constexpr uint8_t kSpikeBallPalette = 0x2A;      // the held spike ball's priority/palette bits
constexpr uint8_t kBossBassFinTile = 0xA2;       // Boss Bass's fin, first of two tiles
constexpr uint8_t kGiantBlockPalette = 0x21;     // the giant block's priority/palette bits

// SMB3_OAMBuffer[n].field and SMB3_OAMTileSizeBuffer[n].Slot.
constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }

} // namespace

// ---------------------------------------------------------------------------
// $1A, $1C.

// SMB3_NorSpr01A_UnknownSprite_Status02_Main ($289082; line 111777): the
// unknown sprite -- ground contact, the player, gravity and the draw.
void LevelEngine::SMB3_NorSpr01A_UnknownSprite_Status02_Main() {
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_28908C;
    CODE_278B67();
CODE_28908C:
    CODE_27A317();
    CODE_279EBC();
    CODE_279BC4();
}

// SMB3_NorSpr01C_UnusedStrangeRewardBlock_Status01_Main ($2891A1; line
// 111797): the unused reward block's init -- it jumps toward the player and
// spawns a mushroom in slot 5.
void LevelEngine::SMB3_NorSpr01C_UnusedStrangeRewardBlock_Status01_Main() {
    LdaImm(0x40);
    Ldy(Ram::Level_NorSpr_XPosLo + x);
    CpyM(Ram::Level_Player_XPosLo);
    if (!N()) goto CODE_2891AD;
    SMB3_UnnecessaryInvertARt_Main();
CODE_2891AD:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x80);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x05);
    Sta(0x0518 + x);
    LdyImm(0x05);
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    LdaImm(Def::SpriteID_NorSpr00D_Mushroom);
    Sta(Ram::Level_NorSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_NorSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_NorSpr_YPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x08);
    Sta(Ram::Level_NorSpr_YPosLo + y);
    if (C()) return;
    DecM(Ram::Level_NorSpr_YPosHi + x);  // the block's own high byte, not the mushroom's (retail)
}

// SMB3_NorSpr01C_UnusedStrangeRewardBlock_Status02_Main ($2891E0; line
// 111837): the reward block -- it moves while $0518 runs, then hands over to
// CODE_288FAF with a JMP where a JSR was meant.
void LevelEngine::SMB3_NorSpr01C_UnusedStrangeRewardBlock_Status02_Main() {
    CODE_279EBC();
    CODE_279BC4();
    Lda(0x0518 + x);
    if (!Z()) goto CODE_2891F0;
    // JMP.w CODE_288FAF: its RTS pulls two bytes of this routine's JSL frame
    // and returns into garbage (retail; the listing's "Crash").
    CODE_288FAF();
    Untranslated("SMB3_NorSpr01C_UnusedStrangeRewardBlock_Status02_Main: CODE_288FAF's RTS returns into a JSL frame (the cartridge crashes)");
CODE_2891F0:
    CODE_27A7D9();
    CODE_27A7F0();
}

// ---------------------------------------------------------------------------
// $25: the overworld pipe level controller.

// SMB3_NorSpr025_OverworldPipeLevelController_Status02_Main ($28B471; line
// 112017): which end of the pipe the player leaves by, from the controller's
// Y (the pipe) and the player's position -- the map position, screen and
// scroll the map resumes at, per character.
void LevelEngine::SMB3_NorSpr025_OverworldPipeLevelController_Status02_Main() {
    SMB3_NorSpr025_OverworldPipeLevelController_Status02_CODE_28B4BB();
    LdaImm(0x00);
    Ror();
    Sta(0x00);
    Ldy(Ram::Level_NorSpr_YPosLo + x);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(kDATA_21BC38 + y);
    Bit(0x00);
    if (N()) goto CODE_28B489;
    Lsr();
    Lsr();
    Lsr();
    Lsr();
CODE_28B489:
    And(0x0F);
    Sta(0x7E3977 + x);
    Lda(kDATA_21BC50 + y);
    SMB3_NorSpr025_OverworldPipeLevelController_Status02_CODE_28B4C7();
    Sta(0x7E3979 + x);
    Lda(kDATA_21BC68 + y);
    SMB3_NorSpr025_OverworldPipeLevelController_Status02_CODE_28B4C7();
    Sta(0x7E3975 + x);
    Lda(kDATA_21BC80 + y);
    SMB3_NorSpr025_OverworldPipeLevelController_Status02_CODE_28B4C7();
    Tay();
    And(0x80);
    Sta(0x0722 + x);
    Tya();
    Asl();
    Asl();
    Rol();
    Rol();
    Rol();
    Sta(0x0724 + x);
    if (packPipeExit) {
        // Not in the cartridge: a pack map's pipe -- its other end, whichever
        // end of the pipe level the player leaves by (X: the player).
        const Smb3MapOverlay::PipeExit& to = *packPipeExit;
        W8(0x7E3977 + x, to.screen);
        W8(0x7E3979 + x, static_cast<uint8_t>(to.column << 4));
        W8(0x7E3975 + x, static_cast<uint8_t>(to.row << 4));
        W8(0x0722 + x, static_cast<uint8_t>(to.camera));
        W8(0x0724 + x, static_cast<uint8_t>(to.camera >> 8));
    }
    Ldx(0x9B);
}

// SMB3_NorSpr025_OverworldPipeLevelController_Status02_CODE_28B4BB ($28B4BB;
// line 112055): the end in the carry -- the player's screen half on a
// horizontal pipe (Y high 0), the player's Y high bit 0 otherwise.
void LevelEngine::SMB3_NorSpr025_OverworldPipeLevelController_Status02_CODE_28B4BB() {
    Ldy(Ram::Level_NorSpr_YPosHi + x);
    if (!Z()) goto CODE_28B4C3;
    Lda(Ram::Level_Player_OnScreenXPos);
    Asl();
    return;
CODE_28B4C3:
    Lda(Ram::Level_Player_YPosHi);
    Lsr();
}

// SMB3_NorSpr025_OverworldPipeLevelController_Status02_CODE_28B4C7 ($28B4C7;
// line 112067): the table byte's nibble for that end, in the high nibble.
void LevelEngine::SMB3_NorSpr025_OverworldPipeLevelController_Status02_CODE_28B4C7() {
    Bit(0x00);
    if (!N()) goto CODE_28B4CF;
    Asl();
    Asl();
    Asl();
    Asl();
CODE_28B4CF:
    And(0xF0);
}

// ---------------------------------------------------------------------------
// $29: Spike.

// SMB3_NorSpr029_Spike_Status02_Main ($28BAD5; line 112087): Spike -- the
// walk, the throw decision near the player, the spike ball held up and
// thrown, then the draw (CODE_28BB64).
void LevelEngine::SMB3_NorSpr029_Spike_Status02_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_28BADC;
    SMB3_NorSpr029_Spike_Status02_CODE_28BB64();  // BRL
    return;
CODE_28BADC:
    Lda(Ram::NorSpr029_Spike_ThrowAnimationTimer + x);
    Lsr();
    Sta(Ram::NorSpr029_Spike_HeldSpikeBallPositionIndex + x);
    Rol();
    if (Z()) goto CODE_28BB00;
    Lsr();
    if (!Z()) goto CODE_28BAF2;
    SMB3_NorSpr029_Spike_Status02_CODE_28BC0C();
    Lda(Ram::NorSpr029_Spike_ThrowDecisionCounter + x);
    if (Z()) goto CODE_28BAF2;
    IncM(Ram::NorSpr029_Spike_ThrowAnimationTimer + x);
CODE_28BAF2:
    Lda(Ram::NorSpr029_Spike_ThrowAnimationTimer + x);
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21BD2B + y);
    Sta(Ram::NorSpr029_Spike_AnimationFrame + x);
    if (!N()) goto CODE_28BB59;
CODE_28BB00:
    SMB3_NorSpr029_Spike_Status02_CODE_28BC43();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_28BB44;
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(Ram::NorSpr029_Spike_AnimationFrame + x);
    Lda(Ram::Global_FrameCounter);
    AdcM(kDATA_21BCAA + x);  // no CLC: the carry is the LSRs' (retail)
    if (N()) goto CODE_28BB59;
    CODE_27A7AE();
    EorM(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    if (!N()) goto CODE_28BB31;
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_28BB44;
    CODE_27990E();
    goto CODE_28BB44;  // JMP
CODE_28BB31:
    Lda(0x0E);
    Clc();
    Adc(0x20);
    Cmp(0x40);
    if (C()) goto CODE_28BB44;
    CODE_27A7C5();
    Lda(0x0E);
    Cmp(0x08);
    if (!C()) goto CODE_28BB48;
CODE_28BB44:
    LdaImm(0x00);
    goto CODE_28BB4C;  // BEQ, always taken
CODE_28BB48:
    Lda(Ram::NorSpr029_Spike_ThrowDecisionCounter + x);
    Adc(0x10);  // the carry is clear here (the BCC)
CODE_28BB4C:
    Sta(Ram::NorSpr029_Spike_ThrowDecisionCounter + x);
    if (!N()) goto CODE_28BB59;
    LdaImm(0x3A);
    Sta(Ram::NorSpr029_Spike_ThrowAnimationTimer + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28BB59:
    CODE_28B905();
    CODE_279B6C();
    CODE_279BC4();
    SMB3_NorSpr029_Spike_Status02_CODE_28BB64();
}

// SMB3_NorSpr029_Spike_Status02_CODE_28BB44 ($28BB44; line 112146): no
// throw -- the decision counter cleared, then the move and the draw.
void LevelEngine::SMB3_NorSpr029_Spike_Status02_CODE_28BB44() {
    LdaImm(0x00);
    // BEQ CODE_28BB4C, always taken.
    Sta(Ram::NorSpr029_Spike_ThrowDecisionCounter + x);
    // BPL CODE_28BB59, always taken.
    CODE_28B905();
    CODE_279B6C();
    CODE_279BC4();
    SMB3_NorSpr029_Spike_Status02_CODE_28BB64();
}

// SMB3_NorSpr029_Spike_Status02_CODE_28BC0C ($28BC0C; line 112248): throw
// the spike ball -- an extended sprite $0E above Spike, moving his way.
void LevelEngine::SMB3_NorSpr029_Spike_Status02_CODE_28BC0C() {
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    if (!Z()) return;
    Sta(Ram::NorSpr029_Spike_ThrowDecisionCounter + x);
    LdaImm(Def::SpriteID_ExtSpr07_SpikeBall);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x0E);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    SMB3_NorSpr029_Spike_Status02_CODE_28BC43();
    Asl();
    Asl();
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(0x00);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Sta(0x06C7 + y);
}

// SMB3_NorSpr029_Spike_Status02_CODE_28BC43 ($28BC43; line 112275): Spike's
// walking speed from his facing.
void LevelEngine::SMB3_NorSpr029_Spike_Status02_CODE_28BC43() {
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    Asl();
    LdaImm(0x08);
    if (C()) goto CODE_28BC4E;
    LdaImm(0xF8);
CODE_28BC4E:
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// ---------------------------------------------------------------------------
// $2B: Kuribo's shoe.

// SMB3_NorSpr02B_KuribosShoe_Status02_Main ($28BED4; line 112295): the
// Goomba in the shoe -- its hops toward the player, and the Goomba that pops
// out when the shoe is bumped from below.
void LevelEngine::SMB3_NorSpr02B_KuribosShoe_Status02_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_28BEDD;
    CODE_28BFD9();
    return;
CODE_28BEDD:
    CODE_28B905();
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(Ram::NorSpr02B_KuribosShoe_AnimationFrame + x);
    CODE_279BC4();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_28BFD9();
    // Star power is hidden from the player-contact check.
    Lda(Ram::Level_Player_StarPowerTimer);
    Sta(0x0689 + x);
    Stz(Ram::Level_Player_StarPowerTimer);
    CODE_27A317();
    Lda(0x0689 + x);
    Sta(Ram::Level_Player_StarPowerTimer);
    Lda(0x1F76);
    Cmp(0xF3);
    if (!Z()) goto CODE_28BF1C;
    Lda(0x4D + x);
    if (!Z()) goto CODE_28BF18;
    LdaImm(0x0E);
    Sta(Ram::NorSpr02B_KuribosShoe_WaitBeforeNextJump + x);
CODE_28BF18:
    LdaImm(0xC8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28BF1C:
    Lda(0x4D + x);
    if (Z()) goto CODE_28BF28;
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    goto CODE_28BF63;
CODE_28BF28:
    Ldy(Ram::NorSpr02B_KuribosShoe_WaitBeforeNextJump + x);
    if (Z()) goto CODE_28BF59;
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) return;
    Dey();
    if (!Z()) goto CODE_28BF4B;
    CODE_27A7AE();
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    LdyImm(0x10);
    Asl();
    if (N()) goto CODE_28BF43;
    LdyImm(0xF0);
CODE_28BF43:
    Sty(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xB0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    goto CODE_28BF54;  // BNE, always taken
CODE_28BF4B:
    Cpy(0x0B);
    if (!Z()) goto CODE_28BF56;
    SMB3_NorSpr02B_KuribosShoe_Status02_CODE_28BF68();
    IncM(0x4D + x);
CODE_28BF54:
    LdyImm(0x00);
CODE_28BF56:
    Sty(Ram::NorSpr02B_KuribosShoe_WaitBeforeNextJump + x);
    return;
CODE_28BF59:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    LdaImm(0x0B);
    Sta(Ram::NorSpr02B_KuribosShoe_WaitBeforeNextJump + x);
CODE_28BF63:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr02B_KuribosShoe_Status02_CODE_28BF68 ($28BF68; line 112378):
// a Goomba out of the shoe -- status 6 in a free slot 0-4, $10 above the
// shoe, hopping.
void LevelEngine::SMB3_NorSpr02B_KuribosShoe_Status02_CODE_28BF68() {
    LdxImm(0x04);
CODE_28BF6A:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_28BF74;
    Dex();
    if (!N()) goto CODE_28BF6A;
    goto CODE_28BFAF;  // BMI, always taken
CODE_28BF74:
    CODE_279C97();
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(Def::SpriteID_NorSpr072_Goomba);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x01);
    Sta(0x1FE9 + x);
    Ldy(0x9B);
    Lda(Ram::Level_NorSpr_XPosLo + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + y);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::Level_NorSpr_YPosLo + y);
    Sec();
    Sbc(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + y);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Level_NorSpr_XSpeed + y);
    Lsr();
    And(0x40);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28BFAF:
    Ldx(0x9B);
}

// ---------------------------------------------------------------------------
// $2D: Boss Bass.

// SMB3_NorSpr02D_BossBass_Status02_Main ($28C5F1; line 112426): Boss Bass --
// the draw first, then (status 6) CODE_28C603, or its swim along the water
// line, the leap at the player, the bite and the splash.
void LevelEngine::SMB3_NorSpr02D_BossBass_Status02_Main() {
    CODE_279DDA();
    SMB3_NorSpr02D_BossBass_Status02_CODE_28C762();
    Lda(0x9C);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (!Z()) goto CODE_28C635;
    SMB3_NorSpr02D_BossBass_Status02_CODE_28C603();
    return;
CODE_28C635:
    Ldy(Ram::NorSpr02D_BossBass_PlayerHasBeenEatenFlag + x);
    if (Z()) goto CODE_28C63E;
    Iny();
    Sty(Ram::Level_Player_FreezePlayerTimer);
CODE_28C63E:
    CODE_27A7F0();
    CODE_27A7D9();
    CODE_27A317();
    Lda(Ram::NorSpr02D_BossBass_AnimationFrame + x);
    if (!N()) goto CODE_28C6A3;
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Cmp(0x9A);
    if (C()) goto CODE_28C659;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28C659:
    Ldy(Ram::NorSpr02D_BossBass_HorizontalMovementDirection + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21BF3F + y);
    if (N()) goto CODE_28C66B;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21BF41 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28C66B:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Lsr();
    And(0x40);
    Eor(0x40);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_27A7AE();
    Lda(0x0E);
    Clc();
    AdcM(kDATA_21BF43 + y);
    if (!N()) goto CODE_28C686;
    Tya();
    Eor(0x01);
    Sta(Ram::NorSpr02D_BossBass_HorizontalMovementDirection + x);
CODE_28C686:
    Lda(0x0E);
    CmpM(kDATA_21BF3D + y);
    if (!Z()) return;
    CODE_27A7C5();
    Lda(0x0E);
    Cmp(0x10);
    if (C()) return;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    RorM(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xD8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::NorSpr02D_BossBass_AnimationFrame + x);
CODE_28C6A3:
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Ldy(Ram::NorSpr02D_BossBass_AnimationFrame + x);
    Cpy(0x05);
    if (C()) goto CODE_28C71E;
    Cpy(0x04);
    if (!C()) goto CODE_28C6BD;
    Cmp(0x94);
    if (C()) goto CODE_28C6B9;
    return;
CODE_28C6B9:
    LdaImm(0x05);
    goto CODE_28C739;
CODE_28C6BD:
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_28C6C9;
    Tya();
    Eor(0x01);
    Sta(Ram::NorSpr02D_BossBass_AnimationFrame + x);
CODE_28C6C9:
    Cpy(0x02);
    if (C()) goto CODE_28C702;
    CODE_27A7AE();
    Ldy(Ram::NorSpr02D_BossBass_HorizontalMovementDirection + x);
    Lda(0x0E);
    Clc();
    AdcM(kDATA_21BF45 + y);
    Cmp(0x02);
    if (C()) goto CODE_28C702;
    CODE_27A7C5();
    Lda(0x0E);
    Clc();
    Adc(0x08);
    Cmp(0x0A);
    if (C()) goto CODE_28C702;
    Lda(Ram::Level_Player_StarPowerTimer);
    OraM(Ram::Level_Player_DeathState);
    OraM(Ram::Level_Player_BehindLayer1Flag);
    if (!Z()) goto CODE_28C702;
    // The bite: the player is swallowed (parked below the level).
    IncM(Ram::NorSpr02D_BossBass_PlayerHasBeenEatenFlag + x);
    LdaImm(0x08);
    Sta(Ram::Level_Player_YPosHi);
    Sta(0x0583);
    LdaImm(0x02);
    goto CODE_28C739;  // BNE, always taken
CODE_28C702:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) return;
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Cmp(0xA0);
    if (!C()) return;
    SMB3_NorSpr02D_BossBass_Status02_CODE_28C73D();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x18);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    if (C()) goto CODE_28C71A;
    DecM(Ram::Level_NorSpr_YPosHi + x);
CODE_28C71A:
    LdaImm(0x04);
    goto CODE_28C739;  // BNE, always taken
CODE_28C71E:
    Cmp(0xA0);
    if (!C()) return;
    Lda(Ram::NorSpr02D_BossBass_PlayerHasBeenEatenFlag + x);
    if (Z()) goto CODE_28C733;
    SMB3_NorSpr02D_BossBass_Status02_CODE_28C727();
    return;
CODE_28C733:
    LdaImm(0xF8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0xFF);
CODE_28C739:
    Sta(Ram::NorSpr02D_BossBass_AnimationFrame + x);
}

// SMB3_NorSpr02D_BossBass_Status02_CODE_28C603 ($28C603; line 112434), also
// the following Cheep-Cheep's: status 6 (stunned) -- fall off the screen,
// then after $FF frames respawn at status 2 by the player (CODE_28C5C4).
void LevelEngine::SMB3_NorSpr02D_BossBass_Status02_CODE_28C603() {
    Lda(Ram::NorSpr02D_BossBass_WaitBeforeRespawningEnemy + x);
    if (Z()) goto CODE_28C617;
    Lsr();
    if (!Z()) return;
    CODE_279C97();
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    CODE_28C5C4();  // JMP
    return;
CODE_28C617:
    AslM(Ram::Level_NorSpr_YXPPCCCT + x);
    Sec();
    RorM(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(Ram::NorSpr02D_BossBass_PlayerHasBeenEatenFlag + x);
    if (Z()) goto CODE_28C626;
    SMB3_NorSpr02D_BossBass_Status02_CODE_28C727();  // JMP
    return;
CODE_28C626:
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (Z()) return;
    LdaImm(0xFF);
    Sta(Ram::NorSpr02D_BossBass_WaitBeforeRespawningEnemy + x);
}

// SMB3_NorSpr02D_BossBass_Status02_CODE_28C727 ($28C727; line 112588): spit
// the player out -- controls back, the player's Y $C4, and the fish dives.
void LevelEngine::SMB3_NorSpr02D_BossBass_Status02_CODE_28C727() {
    LdaImm(0x00);
    Sta(Ram::Level_Player_FreezePlayerTimer);
    Sta(Ram::Level_Player_IsAboveTopOfLevelFlag);
    LdaImm(0xC4);
    Sta(0x82);
    LdaImm(0xF8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0xFF);
    Sta(Ram::NorSpr02D_BossBass_AnimationFrame + x);
}

// SMB3_NorSpr02D_BossBass_Status02_CODE_28C73D ($28C73D; line 112603): a
// water splash at the fish's X (splash slot 2, or 1 if 2 is busy).
void LevelEngine::SMB3_NorSpr02D_BossBass_Status02_CODE_28C73D() {
    LdyImm(0x02);
    Lda(Ram::Level_SplashSpr_DespawnTimer + y);
    if (Z()) goto CODE_28C745;
    Dey();
CODE_28C745:
    LdaImm(0x01);
    Sta(Ram::Level_SplashSpr_DespawnTimer + y);
    Sta(Ram::Level_SplashSpr_Table7E1F99 + y);
    LdaImm(0x93);
    Sta(Ram::Level_SplashSpr_YPosLo + y);
    LdaImm(0x00);
    Sta(Ram::Level_SplashSpr_YPosHi + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_SplashSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_SplashSpr_XPosHi + y);
}

// SMB3_NorSpr02D_BossBass_Status02_CODE_28C762 ($28C762; line 112622): Boss
// Bass's draw -- two 16x16 columns per frame (frame 5+: CODE_29A300's), and
// the fin flapping while it swims.
void LevelEngine::SMB3_NorSpr02D_BossBass_Status02_CODE_28C762() {
    Lda(Ram::NorSpr02D_BossBass_PlayerHasBeenEatenFlag + x);
    if (!Z()) goto CODE_28C773;
    Ldy(Ram::Level_NorSpr_CurrentStatus + x);
    Cpy(0x06);
    if (!Z()) goto CODE_28C773;
    LdaImm(0x01);
    Sta(Ram::NorSpr02D_BossBass_AnimationFrame + x);
CODE_28C773:
    IncM(Ram::NorSpr02D_BossBass_AnimationFrame + x);
    CODE_279DF9();
    Ldx(0x9B);
    Lda(Ram::NorSpr02D_BossBass_AnimationFrame + x);
    Cmp(0x05);
    if (!C()) goto CODE_28C788;
    CODE_29A300();
    return;
CODE_28C788:
    DecM(Ram::NorSpr02D_BossBass_AnimationFrame + x);
    Asl();
    Asl();
    Clc();
    AdcM(0x05);
    Sta(0x05);
    Tax();
    Lda(0x02);
    if (!N()) goto CODE_28C79A;
    Inx();
    Inx();
    Inx();
CODE_28C79A:
    CODE_27A07A();
    Ldx(0x9B);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0018);
    Sta(0xC6 + x);
    Sep(0x20);
    LsrM(0x04);
    Ldx(0x05);
    Lda(0x02);
    if (N()) goto CODE_28C7B7;
    Inx();
    Inx();
    Inx();
CODE_28C7B7:
    LdaImm(0x10);
    Clc();
    AdcM(0x00);
    Sta(0x00);
    CODE_27A07A();
    Ldx(0x9B);
    Lda(Ram::NorSpr02D_BossBass_AnimationFrame + x);
    if (!N()) return;
    Phy();
    Rep(0x10);
    Lda(Ram::NorSpr02D_BossBass_FinAnimationCounter + x);
    if (!Z()) goto CODE_28C7D6;
    LdaImm(0x10);
    Sta(Ram::NorSpr02D_BossBass_FinAnimationCounter + x);
CODE_28C7D6:
    And(0x08);
    if (!Z()) goto CODE_28C7F6;
    Ldy(0x00C6 + x);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    if (Z()) goto CODE_28C7ED;
    LdaImm(kBossBassFinTile);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(3) + y);
    goto CODE_28C7F6;
CODE_28C7ED:
    LdaImm(kBossBassFinTile);
    Sta(Tl(2) + y);
    Ina();
    Sta(Tl(5) + y);
CODE_28C7F6:
    Sep(0x10);
    Ply();
}

// ---------------------------------------------------------------------------
// $2E: the elevator platform.

// SMB3_NorSpr02E_ElevatorPlatform_Status01_Main ($28B7DF; line 112716): its
// init -- $0B lower.
void LevelEngine::SMB3_NorSpr02E_ElevatorPlatform_Status01_Main() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x0B);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    if (!C()) return;
    IncM(Ram::Level_NorSpr_YPosHi + x);
}

// SMB3_NorSpr02E_ElevatorPlatform_Status02_Main ($28B7EB; line 112734): the
// elevator -- it waits for the player to stand on it, then rises, faster up
// to $E0, and stops at Y $40.
void LevelEngine::SMB3_NorSpr02E_ElevatorPlatform_Status02_Main() {
    CODE_279BC4();
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(Ram::NorSpr02E_ElevatorPlatform_IsRisingFlag + x);
    if (!Z()) goto CODE_28B7FD;
    Lda(0x9C);
    if (!Z()) return;  // SMB3_NorSpr02E_ElevatorPlatform_Status01_CODE_28B7EA, an RTL
    goto CODE_28B821;  // BEQ, always taken
CODE_28B7FD:
    SMB3_NorSpr02E_ElevatorPlatform_Status02_CODE_28B830();
    Lda(0x9C);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Sec();
    Sbc(0x04);
    Cmp(0xE0);
    if (C()) goto CODE_28B80F;
    LdaImm(0xE0);
CODE_28B80F:
    Ldy(Ram::Level_NorSpr_YPosHi + x);
    if (!Z()) goto CODE_28B81B;
    Ldy(Ram::Level_NorSpr_YPosLo + x);
    Cpy(0x40);
    if (C()) goto CODE_28B81B;
    LdaImm(0x00);
CODE_28B81B:
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7D9();
CODE_28B821:
    LdaImm(0x00);
    Sta(0x074D);
    CODE_28C8C5();
    if (!C()) return;
    LdaImm(0x01);
    Sta(Ram::NorSpr02E_ElevatorPlatform_IsRisingFlag + x);
}

// SMB3_NorSpr02E_ElevatorPlatform_Status02_CODE_28B830 ($28B830; line
// 112773): the rising elevator's draw -- two 16x16 halves whose OAM order
// swaps every other frame.
void LevelEngine::SMB3_NorSpr02E_ElevatorPlatform_Status02_CODE_28B830() {
    CODE_279DF9();
    Lda(0x02);
    And(0x3F);
    Sta(0x02);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Php();
    if (!C()) goto CODE_28B850;
    Phx();
    Ldx(0x9B);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    Plx();
CODE_28B850:
    CODE_279F91();
    Plp();
    if (C()) goto CODE_28B869;
    Phx();
    Ldx(0x9B);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    Plx();
    goto CODE_28B879;
CODE_28B869:
    Phx();
    Ldx(0x9B);
    Rep(0x20);
    Lda(0xC6 + x);
    Sec();
    Sbc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    Plx();
CODE_28B879:
    Inx();
    Inx();
    LdaImm(0x10);
    Clc();
    AdcM(0x01);
    Sta(0x01);
    AslM(0x07);
    AslM(0x07);
    CODE_279F91();
    Ldx(0x9B);
}

// ---------------------------------------------------------------------------
// $2F: Boo.

// SMB3_NorSpr02F_Boo_Status02_Main ($28B6D1; line 112838): Boo -- still
// while the player faces it (CODE_28B6BC), otherwise chasing on both axes.
void LevelEngine::SMB3_NorSpr02F_Boo_Status02_Main() {
    CODE_28B6BC();
    if (C()) goto CODE_28B6DE;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    goto CODE_28B71E;  // BEQ, always taken
CODE_28B6DE:
    Lda(0x9C);
    if (!Z()) goto CODE_28B729;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21BCB1 + y);
    if (Z()) goto CODE_28B6F3;
    Clc();
    AdcM(kDATA_21BCAF + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28B6F3:
    Lda(kDATA_21BCB5 + 0x01 + y);
    Sta(0x0679 + x);
    CODE_27A7C5();
    LdyImm(0x00);
    Lda(0x0E);
    Sec();
    Sbc(0x04);
    if (N()) goto CODE_28B707;
    Iny();
CODE_28B707:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    CmpM(kDATA_21BCB1 + y);
    if (Z()) goto CODE_28B714;
    Clc();
    AdcM(kDATA_21BCAF + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28B714:
    CODE_27A7F0();
    CODE_27A7D9();
    LdaImm(0x01);
CODE_28B71E:
    Sta(0x0669 + x);
    CODE_27A317();
    CODE_279DDA();
CODE_28B729:
    CODE_279BC4();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279EBC();
    CODE_29A3C2();
}

// ---------------------------------------------------------------------------
// $30/$45: the Hot Foots.

// SMB3_NorSpr0XX_HotFoot_Status02_FollowingHotFootEntry ($28B5C5; line
// 112896), $30's main: the following Hot Foot -- it walks toward the player
// while the player looks away (CODE_28B6BC), and stands still otherwise.
void LevelEngine::SMB3_NorSpr0XX_HotFoot_Status02_FollowingHotFootEntry() {
    Lda(0x9C);
    if (!Z()) {  // BNE CODE_28B621 (in CODE_28B60C's body)
        SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
        SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B625();
        return;
    }
    CODE_27A7D9();
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
    CODE_278B93();
    Lda(0xA7 + x);
    And(0x03);
    if (!Z()) goto CODE_28B5E1;
    CODE_27A7F0();
CODE_28B5E1:
    CODE_28B91F();
    CODE_28B6BC();
    LdyImm(0x04);
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) { SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60C(); return; }
    LdaImm(0x00);
    if (!C()) { SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60A(); return; }
    Lda(0xBD);
    Sta(0x0679 + x);
    SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B5F8();
}

// SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B5F8 ($28B5F8; line 112919): walk
// the way it faces, with the two-frame walk animation.
void LevelEngine::SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B5F8() {
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    And(0x02);
    Tay();
    Lda(0x0679 + x);
    Asl();
    Asl();
    LdaImm(0x08);
    if (C()) { SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60A(); return; }
    LdaImm(0xF8);
    SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60A();
}

// SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60A ($28B60A; line 112931): the
// X speed in A.
void LevelEngine::SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60A() {
    Sta(Ram::Level_NorSpr_XSpeed + x);
    SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60C();
}

// SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60C ($28B60C; line 112933): the
// frame in Y, the move and the player, the flame's flicker bit, the draw.
void LevelEngine::SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60C() {
    Tya();
    Sta(0x0669 + x);
    CODE_279BC4();
    CODE_27A317();
    // CODE_28B618:
    LsrM(0x0669 + x);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    RolM(0x0669 + x);
    // CODE_28B621:
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B625();
}

// SMB3_NorSpr0XX_HotFoot_Status02_WanderingHotFootEntry ($28B683; line
// 112992), $45's main: the wandering Hot Foot -- on the ground it counts $68
// up and turns now and then, which ends in a JSR to CODE_28B5F8, an RTL
// routine: the cartridge crashes ~32 frames after it lands (retail; why
// sprite $45 is never used).
void LevelEngine::SMB3_NorSpr0XX_HotFoot_Status02_WanderingHotFootEntry() {
    CODE_28B257();
    if (C()) {  // BCS CODE_28B618 (in CODE_28B60C's body)
        LsrM(0x0669 + x);
        Lda(Ram::Global_FrameCounter);
        Lsr();
        RolM(0x0669 + x);
        SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
        SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B625();
        return;
    }
    CODE_28B905();
    LdyImm(0x04);
    Lda(0xA7 + x);
    And(0x04);
    if (!Z()) goto CODE_28B696;
    SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60C();  // BRL
    return;
CODE_28B696:
    IncM(0x68 + x);
    Lda(0x68 + x);
    And(0xA0);
    if (!Z()) goto CODE_28B6A1;
    SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B60A();  // BRL
    return;
CODE_28B6A1:
    Asl();
    Lda(0x68 + x);
    Tay();
    And(0x5F);
    if (!Z()) goto CODE_28B6B8;
    if (!C()) goto CODE_28B6B4;
    CODE_27A7AE();
    Eor(0x40);
    Sta(0x0679 + x);
CODE_28B6B4:
    CODE_27990E();
CODE_28B6B8:
    // JSR.w CODE_28B5F8: its RTL pulls a third byte off the stack and returns
    // into garbage (retail; the listing's "Crash").
    SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B5F8();
    Untranslated("SMB3_NorSpr0XX_HotFoot_Status02_WanderingHotFootEntry: JSR to CODE_28B5F8, which ends RTL (the cartridge crashes)");
}

// ---------------------------------------------------------------------------
// $31/$32: Stretch.

// SMB3_NorSpr0XX_Stretch_Status01_RightsideUpBooEntry ($28B747; line
// 113037), $31's init: 4 lower, then CODE_28B752.
void LevelEngine::SMB3_NorSpr0XX_Stretch_Status01_RightsideUpBooEntry() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    if (!C()) goto CODE_28B752;
    IncM(Ram::Level_NorSpr_YPosHi + x);
CODE_28B752:
    SMB3_NorSpr0XX_Stretch_Status01_CODE_28B752();
}

// SMB3_NorSpr0XX_Stretch_Status01_CODE_28B752 ($28B752; line 113045): face
// and move toward the player.
void LevelEngine::SMB3_NorSpr0XX_Stretch_Status01_CODE_28B752() {
    Ldy(0x25);
    Lda(kDATA_21BCB5 + y);
    Sta(0x0679 + x);
    Lda(kDATA_21BCB3 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr0XX_Stretch_Status01_UpsideDownBooEntry ($28B760; line 113053),
// $32's init: toward the player, Y-flipped with Y speed $80 (it clings to the
// ceiling), 6 higher.
void LevelEngine::SMB3_NorSpr0XX_Stretch_Status01_UpsideDownBooEntry() {
    SMB3_NorSpr0XX_Stretch_Status01_CODE_28B752();
    LdaImm(0x80);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    OraM(0x0679 + x);
    Sta(0x0679 + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x06);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    if (C()) return;
    DecM(Ram::Level_NorSpr_YPosHi + x);
}

// SMB3_NorSpr0XX_Stretch_Status02_Main ($28B77A; line 113080), $31's and
// $32's: Stretch -- four phases ($68, timed by $0518): the Boo hides in the
// block, rises, walks along it (turning at the block's edge, probed by
// CODE_278E13), and sinks back.
void LevelEngine::SMB3_NorSpr0XX_Stretch_Status02_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_28B783;
    CODE_28B73A();
    return;
CODE_28B783:
    Ldy(0x68 + x);
    Lda(0x0518 + x);
    if (!Z()) goto CODE_28B797;
    Dey();
    if (!N()) goto CODE_28B78F;
    LdyImm(0x03);
CODE_28B78F:
    Sty(0x68 + x);
    Lda(kDATA_21BCB8 + y);
    Sta(0x0518 + x);
CODE_28B797:
    Tya();
    Lsr();
    Php();
    if (C()) goto CODE_28B7C6;
    CODE_27A7F0();
    Ldy(0x0418);
    Lda(kDATA_21BB30 + y);
    And(0xF0);
    Lsr();
    Tay();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!N()) goto CODE_28B7B0;
    Iny();
    Iny();
CODE_28B7B0:
    CODE_278E13();
    Cmp(0x12);
    if (Z()) goto CODE_28B7BC;
    CODE_279906();
CODE_28B7BC:
    LdaImm(0x02);
    Plp();
    if (Z()) goto CODE_28B7D3;
    Asl();
    Sta(0x0669 + x);
    return;
CODE_28B7C6:
    Lda(0x0518 + x);
    Lsr();
    Lsr();
    Lsr();
    And(0x03);
    Plp();
    if (!Z()) goto CODE_28B7D3;
    Eor(0x03);
CODE_28B7D3:
    Sta(0x0669 + x);
    CODE_28B73A();
    CODE_27A317();
}

// ---------------------------------------------------------------------------
// $3B: the following Cheep-Cheep.

// SMB3_NorSpr03B_FollowingCheepCheep_Status02_Main ($28C7FB; line 113498):
// it swims along the water line after the player, leaping out when under
// him (status 6 is Boss Bass's CODE_28C603; too far off, it respawns by the
// player through CODE_28C5C4).
void LevelEngine::SMB3_NorSpr03B_FollowingCheepCheep_Status02_Main() {
    CODE_279DDA();
    CODE_279EBC();
    Lda(0x9C);
    if (!Z()) return;
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (!Z()) goto CODE_28C813;
    SMB3_NorSpr02D_BossBass_Status02_CODE_28C603();
    return;
CODE_28C813:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    CODE_27A7F0();
    CODE_27A7D9();
    CODE_279B6C();
    Lda(0x4D + x);
    if (Z()) goto CODE_28C82F;
    SMB3_NorSpr03B_FollowingCheepCheep_Status02_CODE_28C89A();  // JMP
    return;
CODE_28C82F:
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Cmp(0x9C);
    if (C()) goto CODE_28C839;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28C839:
    Ldy(0x68 + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21BF51 + y);
    if (N()) goto CODE_28C84B;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21BF53 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28C84B:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Lsr();
    And(0x40);
    Eor(0x40);
    Sta(0x0679 + x);
    CODE_27A7AE();
    Lda(0x0E);
    Clc();
    Adc(0x40);
    Cmp(0x80);
    if (!C()) goto CODE_28C865;
    CODE_28C5C4();  // JMP
    return;
CODE_28C865:
    Lda(0x0E);
    Clc();
    AdcM(kDATA_21BF55 + y);
    if (!N()) goto CODE_28C872;
    Tya();
    Eor(0x01);
    Sta(0x68 + x);
CODE_28C872:
    Lda(0x0E);
    CmpM(kDATA_21BF4F + y);
    if (!Z()) return;
    CODE_27A7C5();
    Lda(0x0E);
    Sec();
    Sbc(0x05);
    Cmp(0x18);
    if (C()) return;
    CODE_278F34();
    LdaImm(0x82);
    Sta(Ram::Level_SplashSpr_YPosLo + y);
    LdaImm(0xD8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    RorM(Ram::Level_NorSpr_XSpeed + x);
    IncM(0x4D + x);
    SMB3_NorSpr03B_FollowingCheepCheep_Status02_CODE_28C89A();
}

// SMB3_NorSpr03B_FollowingCheepCheep_Status02_CODE_28C89A ($28C89A; line
// 113580): the leap -- gravity, a splash going back in, and the swim again
// once it is deep enough.
void LevelEngine::SMB3_NorSpr03B_FollowingCheepCheep_Status02_CODE_28C89A() {
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Cmp(0x9C);
    if (!C()) return;
    Lda(0x0691 + x);
    if (!Z()) goto CODE_28C8B5;
    IncM(0x0691 + x);
    CODE_278F34();
    LdaImm(0x82);
    Sta(Ram::Level_SplashSpr_YPosLo + y);
CODE_28C8B5:
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Cmp(0xA8);
    if (!C()) return;
    LdaImm(0xF8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    DecM(0x4D + x);
    Stz(0x0691 + x);
}

// ---------------------------------------------------------------------------
// $3D: the fire-breathing Nipper.

// SMB3_NorSpr03D_FireBreathingNipper_Status02_Main ($28C368; line 113612):
// it faces the player and, on screen, every eighth frame of each $20-frame
// window in $A0, spits fire at him when he is within $20 rows.
void LevelEngine::SMB3_NorSpr03D_FireBreathingNipper_Status02_Main() {
    CODE_28B905();
    CODE_28B73A();
    CODE_27A317();
    CODE_27A7AE();
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(Ram::NorSpr03D_FireBreathingNipper_AnimationFrame + x);
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) return;
    Lda(Ram::Global_FrameCounter);
    And(0xA0);
    if (!Z()) return;
    LdaImm(0x02);
    Sta(Ram::NorSpr03D_FireBreathingNipper_AnimationFrame + x);
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) return;
    Lda(0x0E);
    Tay();
    Clc();
    Adc(0x10);
    Cmp(0x20);
    if (!C()) goto CODE_28C3AD;
    LdyImm(0x10);
    Lda(0x0E);
    if (!N()) goto CODE_28C3AD;
    LdyImm(0xF0);
CODE_28C3AD:
    Sty(0x00);
    CODE_27A7C5();
    Lda(0x0E);
    Clc();
    Adc(0x20);
    Cmp(0x40);
    if (C()) return;
    // The carry (no free slot) is not tested (retail).
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    LdaImm(Def::SpriteID_ExtSpr04_NipperFire);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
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
    Lda(0x00);
    Asl();
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(0xC0);
    Sec();
    SbcM(0x0E);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Ldx(0x9B);
}

// ---------------------------------------------------------------------------
// $3E: the buoyant platform.

// SMB3_NorSpr03E_BuoyantPlatform_Status01_Main ($28B985; line 113687): its
// init -- on a water level ($05FC), at the water line ($0542/3) + $94.
void LevelEngine::SMB3_NorSpr03E_BuoyantPlatform_Status01_Main() {
    Lda(0x05FC);
    if (Z()) return;
    Lda(0x0543);
    Clc();
    Adc(0x94);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x0542);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
}

// SMB3_NorSpr03E_BuoyantPlatform_Status02_Main ($28B99A; line 113708): the
// platform bobs toward a rest depth that sinks with the player's weight
// (small, big) while he stands on it.
void LevelEngine::SMB3_NorSpr03E_BuoyantPlatform_Status02_Main() {
    CODE_279DDA();
    CODE_28B960();
    Lda(0x9C);
    if (!Z()) return;  // SMB3_NorSpr03E_BuoyantPlatform_Status01_CODE_28B999, an RTL
    Ldy(Ram::NorSpr03E_BuoyantPlatform_PlayerWeightIndex + x);
    Sta(Ram::NorSpr03E_BuoyantPlatform_PlayerWeightIndex + x);
    Lda(kDATA_21BCC2 + y);
    LdyImm(0x00);
    Sec();
    SbcM(Ram::NorSpr03E_BuoyantPlatform_YDispFromInitialYPos + x);
    if (!N()) goto CODE_28B9BE;
    Iny();
    Cmp(0xFE);
    if (C()) goto CODE_28B9BE;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_28B9BE;
    Iny();
CODE_28B9BE:
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21BCC5 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7D9();
    Lda(Ram::NorSpr03E_BuoyantPlatform_YDispFromInitialYPos + x);
    Clc();
    AdcM(0x074D);
    Sta(Ram::NorSpr03E_BuoyantPlatform_YDispFromInitialYPos + x);
    LdaImm(0x00);
    Sta(0x074D);
    CODE_28C8C5();
    if (!C()) return;
    RolM(0x027F);
    Lda(Ram::Level_Player_YSpeed);
    if (Z()) goto CODE_28B9E7;
    Lsr();
    Lsr();
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28B9E7:
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_28B9ED;
    LdyImm(0x01);
CODE_28B9ED:
    Iny();
    Sty(Ram::NorSpr03E_BuoyantPlatform_PlayerWeightIndex + x);
}

// ---------------------------------------------------------------------------
// $40: the Buster Beetle.

// SMB3_NorSpr040_BusterBeetle_Status01_Main ($28B265; line 113908): its init
// -- face and walk toward the player.
void LevelEngine::SMB3_NorSpr040_BusterBeetle_Status01_Main() {
    Ldy(0x25);
    Lda(kDATA_21BCB5 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(kDATA_21BC06 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr040_BusterBeetle_Status02_Main ($28B273; line 113925): the
// Buster Beetle -- walking into an ice or brick block ($1F77 $32/$F4) it
// picks the block up (erasing the tile through $0564), and near the player
// it throws it (CODE_28B34C).
void LevelEngine::SMB3_NorSpr040_BusterBeetle_Status02_Main() {
    Lda(0x9C);
    if (!Z()) return;  // SMB3_NorSpr040_BusterBeetle_Status01_CODE_28B272, an RTL
    SMB3_HandleNormalSpriteGravity_Main();
    CODE_279B6C();
    CODE_28B91F();
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_28B2DA;
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_28B2D6;
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Cmp(0x04);
    if (!C()) goto CODE_28B2D6;
    Cmp(0xE8);
    if (C()) goto CODE_28B2D6;
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_28B2D6;
    LdyImm(0x01);
    Lda(0x1F77);
    Cmp(0x32);
    if (Z()) goto CODE_28B2AC;
    Cmp(0xF4);
    if (!Z()) goto CODE_28B2D6;
    Iny();
CODE_28B2AC:
    Sty(Ram::NorSpr040_BusterBeetle_HoldingBlockFlag + x);
    LdaImm(0x02);
    Sta(0x0564);
    Lda(0x1F78);
    Sta(0x052A);
    Lda(0x1F79);
    And(0xF0);
    Sta(0x052B);
    Lda(0x1F7A);
    Sta(0x0528);
    Lda(0x1F7B);
    And(0xF0);
    Sta(0x0529);
    LdaImm(0x0F);
    Sta(Ram::NorSpr040_BusterBeetle_PickupBlockAnimationTimer + x);
    goto CODE_28B2DA;  // BNE, always taken
CODE_28B2D6:
    CODE_279906();
CODE_28B2DA:
    Lda(Ram::NorSpr040_BusterBeetle_ThrowAnimationTimer + x);
    if (!Z()) goto CODE_28B2E7;
    Lda(Ram::NorSpr040_BusterBeetle_PickupBlockAnimationTimer + x);
    if (Z()) goto CODE_28B2E7;
    Clc();
    Adc(0x1D);
CODE_28B2E7:
    Lsr();
    Sta(Ram::NorSpr040_BusterBeetle_HeldBlockPositionIndex + x);
    CODE_279BC4();
    SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B3A6();
    Lda(Ram::NorSpr040_BusterBeetle_HoldingBlockFlag + x);
    OraM(Ram::NorSpr040_BusterBeetle_ThrowAnimationTimer + x);
    if (!Z()) goto CODE_28B30F;
    LdyImm(0x10);
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    if (N()) goto CODE_28B303;
    LdyImm(0xF0);
CODE_28B303:
    Sty(Ram::Level_NorSpr_XSpeed + x);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    And(0x01);
    Sta(Ram::NorSpr040_BusterBeetle_AnimationFrame + x);
    return;
CODE_28B30F:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(Ram::NorSpr040_BusterBeetle_PickupBlockAnimationTimer + x);
    if (Z()) goto CODE_28B322;
    And(0x18);
    if (!Z()) return;
    LdaImm(0x02);
    Sta(Ram::NorSpr040_BusterBeetle_AnimationFrame + x);
    return;
CODE_28B322:
    Lda(Ram::NorSpr040_BusterBeetle_ThrowAnimationTimer + x);
    if (Z()) goto CODE_28B32F;
    Cmp(0x11);
    if (!Z()) return;
    SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B34C();
    return;
CODE_28B32F:
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) return;
    CODE_27A7AE();
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_27A7C5();
    Lda(0x0E);
    Cmp(0x0C);
    if (C()) return;
    LdaImm(0x1B);
    Sta(Ram::NorSpr040_BusterBeetle_ThrowAnimationTimer + x);
}

// SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B34C ($28B34C; line 114033):
// the throw -- a thrown throw block (status 5, sprite $5C) in a free slot
// 0-4, $10 above the beetle, $30 its way.
void LevelEngine::SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B34C() {
    LdxImm(0x04);
CODE_28B34E:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_28B358;
    Dex();
    if (!N()) goto CODE_28B34E;
    goto CODE_28B3A3;  // BMI, always taken
CODE_28B358:
    CODE_279C97();
    Ldy(0x9B);
    LdaImm(0x00);
    Sta(Ram::NorSpr040_BusterBeetle_HoldingBlockFlag + y);
    Sta(Ram::NorSpr040_BusterBeetle_AnimationFrame + y);
    LdaImm(0x05);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(Def::SpriteID_NorSpr05C_ThrowBlock);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x02);
    Sta(0x0669 + x);
    LdaImm(0xFF);
    Sta(Ram::NorSpr05C_ThrowBlock_DespawnTimer + x);
    Lda(Ram::Level_NorSpr_XPosLo + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + y);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::Level_NorSpr_YPosLo + y);
    Sec();
    Sbc(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + y);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Level_NorSpr_YXPPCCCT + y);
    LdyImm(0x30);
    Asl();
    if (N()) goto CODE_28B39D;
    LdyImm(0xD0);
CODE_28B39D:
    Sty(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28B3A3:
    Ldx(0x9B);
}

// ---------------------------------------------------------------------------
// $47: the giant block handler (world 4's big ? blocks and bricks).

// SMB3_NorSpr047_GiantBlockHandler_Status02_Main ($28B000; line 114692): a
// hit -- from below ($0604 on the head-bump) or by a shell ($0691) -- on one
// of the three giant-block tiles starts the bump (CODE_28B094); $0518 then
// counts it down: the bounce, the draw, and the tile put back at 1.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_Main() {
    Lda(0x0518 + x);
    if (!Z()) goto CODE_28B048;
    Lda(0x0691 + x);
    Pha();
    LdaImm(0x00);
    Sta(0x0691 + x);
    Pla();
    Sta(0x0A);
    if (!Z()) goto CODE_28B01B;
    Lda(Ram::Level_Player_HitCeilingFlag);
    if (Z()) return;
    Lda(0x0604);
CODE_28B01B:
    Sta(0x00);
    LdyImm(0x02);
CODE_28B01F:
    Lda(0x00);
    Sec();
    SbcM(kDATA_21BBC4 + y);
    Cmp(0x04);
    if (C()) goto CODE_28B044;
    Lda(kDATA_21BBC7 + y);
    Sta(0x0669 + x);
    Tya();
    if (!Z()) goto CODE_28B03C;
    Lda(0x0A);
    if (!Z()) goto CODE_28B03A;
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_28B03C;
CODE_28B03A:
    LdyImm(0x03);
CODE_28B03C:
    Tya();
    Sta(0x0689 + x);
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B094();
    return;
CODE_28B044:
    Dey();
    if (!N()) goto CODE_28B01F;
    return;
CODE_28B048:
    Cmp(0x01);
    if (!Z()) goto CODE_28B056;
    Ldy(0x0689 + x);
    Lda(kDATA_21BBC0 + y);
    Sta(0x0530);
    return;
CODE_28B056:
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1A7();
    Lda(0x9C);
    if (Z()) goto CODE_28B05E;
    return;
CODE_28B05E:
    Lda(0x0518 + x);
    Cmp(0x0A);
    if (!Z()) goto CODE_28B089;
    Pha();
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x0C);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x0D);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Sta(0x0F);
    LdaImm(0xF3);
    CODE_27A75E();
    Pla();
    Ora(0x10);
    Sta(0x0F);
    LdaImm(0xF3);
    CODE_27A75E();
    Pla();
CODE_28B089:
    Tay();
    Lda(kDATA_21BBCB + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7D9();
}

// SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B094 ($28B094; line
// 114779): start the bump -- snap the handler to the block over the player's
// head (a head hit), note the tile for the level ($0530 $16), and give what
// is in it: nothing, a coin, a power-up, or the brick breaking.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B094() {
    LdaImm(0x01);
    Sta(0x057D);
    Lda(0x0A);
    if (!Z()) goto CODE_28B0CA;
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Level_Player_YPosHi);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Level_Player_YPosLo);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_28B0B3;
    Sec();
    Sbc(0x10);
    if (C()) goto CODE_28B0B3;
    DecM(Ram::Level_NorSpr_YPosHi + x);
CODE_28B0B3:
    And(0xF0);
    Ora(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_Player_XPosHi);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    Adc(0x08);
    if (!C()) goto CODE_28B0C6;
    IncM(Ram::Level_NorSpr_XPosHi + x);
CODE_28B0C6:
    And(0xE0);
    Sta(Ram::Level_NorSpr_XPosLo + x);
CODE_28B0CA:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0536);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0xEE);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0533);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x0539);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x053C);
    LdaImm(0x16);
    Sta(0x0530);
    Lda(0x0689 + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_28B0EE); i) {
        case 0x00: SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B0F6(); return;
        case 0x01: SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B0F9(); return;
        case 0x02: SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B111(); return;
        case 0x03: SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B144(); return;
        default: DispatchOverrun("DATA_28B0EE", i);
    }
}

// SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B0F6 ($28B0F6; line
// 114831): an empty block.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B0F6() {
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B19A();  // JMP
}

// SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B0F9 ($28B0F9; line
// 114834): a coin, with the coin popping out of the block.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B0F9() {
    IncM(Ram::Global_CoinsToGive);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Ora(0x0E);
    Sta(0x01);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0E);
    CODE_278AE8();
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B19A();  // JMP
}

// SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B111 ($28B111; line
// 114846): a power-up in slot 5 -- a leaf, or a mushroom for small Mario.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B111() {
    Lda(Ram::Level_Player_XPosLo);
    And(0x10);
    Sta(0x058D);
    LdaImm(Def::SpriteID_NorSpr01E_RaccoonLeaf);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_28B120;
    LdaImm(Def::SpriteID_NorSpr00D_Mushroom);
CODE_28B120:
    LdyImm(0x05);
    Sta(Ram::Level_NorSpr_SpriteID + y);
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_NorSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_NorSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_NorSpr_YPosHi + y);
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B19A();  // JMP
}

// SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B144 ($28B144; line
// 114871): the brick breaks -- four brick pieces into the free extended
// slots from 5 down (a full slot is skipped, and its piece with it).
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B144() {
    LdaImm(Def::Define_SMAS_Sound0063_BreakBlock);
    Sta(Ram::Global_SoundCh3);
    LdxImm(0x03);
    LdyImm(0x05);
CODE_28B14D:
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (Z()) goto CODE_28B158;
    Dey();
    if (!N()) goto CODE_28B14D;
    goto CODE_28B191;  // JMP
CODE_28B158:
    LdaImm(Def::SpriteID_ExtSpr13_BrickPiece);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(kDATA_21BBD6 + x);
    Clc();
    AdcM(0x0536);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(0xEE);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(kDATA_21BBDA + x);
    Clc();
    AdcM(0x053C);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    LdaImm(0x00);
    AdcM(0x0539);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Lda(kDATA_21BBDE + x);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    Lda(kDATA_21BBE2 + x);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    LdaImm(0x00);
    Sta(0x06C7 + y);
CODE_28B191:
    Dey();
    Dex();
    if (!N()) goto CODE_28B14D;
    Ldx(0x9B);
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B19A();  // JMP
}

// SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B191 ($28B191; line
// 114906): the brick-piece loop's next piece (CODE_28B144's own loop, entered
// at its step; only CODE_28B144 JMPs here).
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B191() {
    goto CODE_28B191;
CODE_28B14D:
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (Z()) goto CODE_28B158;
    Dey();
    if (!N()) goto CODE_28B14D;
    goto CODE_28B191;
CODE_28B158:
    LdaImm(Def::SpriteID_ExtSpr13_BrickPiece);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(kDATA_21BBD6 + x);
    Clc();
    AdcM(0x0536);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(0xEE);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(kDATA_21BBDA + x);
    Clc();
    AdcM(0x053C);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    LdaImm(0x00);
    AdcM(0x0539);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Lda(kDATA_21BBDE + x);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    Lda(kDATA_21BBE2 + x);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    LdaImm(0x00);
    Sta(0x06C7 + y);
CODE_28B191:
    Dey();
    Dex();
    if (!N()) goto CODE_28B14D;
    Ldx(0x9B);
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B19A();  // JMP
}

// SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B19A ($28B19A; line
// 114913): a head hit stops the player's rise; the bump runs $0B frames.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B19A() {
    Lda(0x0A);
    if (!Z()) goto CODE_28B1A2;
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
CODE_28B1A2:
    LdaImm(0x0B);
    Sta(0x0518 + x);
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1A7();
}

// SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1A7 ($28B1A7; line
// 114921): the bumped block's draw (not a broken brick's) -- a 32x32 block
// of 8x16 pairs, the last pair after CODE_27A19E picks a new OAM slot.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1A7() {
    Lda(0x0689 + x);
    Cmp(0x03);
    if (Z()) return;
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x01);
    Pha();
    DecM(Ram::Level_NorSpr_OnScreenYPos + x);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x02);
    Pha();
    Rep(0x30);
    Ldy(0xC6 + x);
    Lda(0x0669 + x);
    And(0x00FF);
    Tax();
    Sep(0x20);
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1EF();
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1EF();
    Pla();
    Clc();
    Adc(0x10);
    Sta(0x02);
    Pla();
    Sta(0x01);
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1EF();
    Sep(0x10);
    CODE_27A19E();
    Rep(0x10);
    Ldy(0xC6 + x);
    SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1EF();
    Sep(0x10);
    Ldx(0x9B);
}

// SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1EF ($28B1EF; line
// 114958): two 8x16 columns at ($01, $02), tiles from X on (16-bit X/Y);
// nothing while the player is above the level.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status02_CODE_28B1EF() {
    Lda(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (!Z()) return;
    LdaImm(0x02);
    Sta(0x04);
CODE_28B1F8:
    Lda(0x02);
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
    Lda(kDATA_21BBE6 + x);
    Sta(Tl(0) + y);
    Ina();
    Sta(Tl(1) + y);
    LdaImm(kGiantBlockPalette);
    OraM(kDATA_21BBF6 + x);
    Sta(Pr(0) + y);
    Sta(Pr(1) + y);
    And(0x80);
    if (Z()) goto CODE_28B237;
    // Y-flipped: the two tiles swap.
    Lda(Tl(0) + y);
    Pha();
    Lda(Tl(1) + y);
    Sta(Tl(0) + y);
    Pla();
    Sta(Tl(1) + y);
CODE_28B237:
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
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Inx();
    DecM(0x04);
    if (!Z()) goto CODE_28B1F8;
}

// ---------------------------------------------------------------------------
// $48, $49.

// SMB3_NorSpr048_MiniBossBass_Status02_Main ($28E288; line 115026): Big
// Bertha's baby -- it bobs, swims back and forth, and when its parent (slot
// $0678,x) swims close enough it is swallowed back in.
void LevelEngine::SMB3_NorSpr048_MiniBossBass_Status02_Main() {
    CODE_279BC4();
    Lda(0x0565);
    Lsr();
    Lsr();
    And(0x01);
    Sta(Ram::NorSpr048_MiniBossBass_AnimationFrame + x);
    Lda(0x9C);
    if (!Z()) goto CODE_28E313;
    LdyImm(0x02);
    Lda(Ram::Global_FrameCounter);
    And(0x10);
    if (Z()) goto CODE_28E2A4;
    LdyImm(0xFE);
CODE_28E2A4:
    Sty(Ram::Level_NorSpr_YSpeed + x);
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) goto CODE_28E2AD;
    Iny();
CODE_28E2AD:
    CmpM(kDATA_21C1F5 + y);
    if (Z()) goto CODE_28E2B8;
    Clc();
    AdcM(kDATA_21C1F7 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28E2B8:
    CODE_27A7F0();
    CODE_27A7E5();
    CODE_279B70();
    Lda(Ram::NorSpr048_MiniBossBass_SwimTimer + x);
    if (!Z()) goto CODE_28E313;
    Ldy(Ram::NorSpr048_MiniBossBass_SpriteSlotOfParent + x);
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    Cmp(0x02);
    if (!Z()) goto CODE_28E308;
    Lda(Ram::Level_NorSpr_SpriteID + y);
    Cmp(Def::SpriteID_NorSpr063_BigBertha);
    if (!Z()) goto CODE_28E308;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    SbcM(Ram::Level_NorSpr_XPosLo + y);  // no SEC: the CMP's carry is set (equal)
    Sta(0x00);
    Adc(0x20);  // no CLC: the SBC's carry (retail)
    Cmp(0x48);
    if (C()) goto CODE_28E313;
    Lda(0x00);
    Adc(0x08);  // the carry is clear here (the BCS)
    Cmp(0x18);
    if (C()) goto CODE_28E2F9;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Sta(Ram::NorSpr048_MiniBossBass_AnimationFrame + y);  // the parent's (its mouth closes)
    goto CODE_28E313;
CODE_28E2F9:
    LdaImm(0x08);
    Ldy(0x00);
    if (N()) goto CODE_28E301;
    LdaImm(0xF8);
CODE_28E301:
    Clc();
    AdcM(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    goto CODE_28E313;
CODE_28E308:
    LdaImm(0x08);
    Ldy(Ram::Level_NorSpr_YXPPCCCT + x);
    if (!Z()) goto CODE_28E311;
    LdaImm(0xF8);
CODE_28E311:
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28E313:
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279EBC();
}

// SMB3_NorSpr049_BGCloud_Status02_Main ($28D75F; line 115126): the airship
// background cloud, an NES leftover -- its main is a bare RTL (the body the
// listing keeps commented out, ADDR_28D760, is unreachable).
void LevelEngine::SMB3_NorSpr049_BGCloud_Status02_Main() {}

} // namespace Games::SMB3
