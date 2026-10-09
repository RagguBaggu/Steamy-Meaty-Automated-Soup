// The level engine's routines, $23BF00-$23CFCA (M4; see LevelEngine.h):
// CODE_23BFA7, the player's frame, and the first half of it -- the first
// frame's placement and entrance, the power-up changes, the pit and
// time-out deaths, the debug keys, ducking, water, doors, vines, the
// physics modes' pose pickers, the jump, the P-meter, the palette and the
// horizontal scroll.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region sits at its labels' names.
//
// Two dispatches here are `JMP ($0000)` through a `dw` table, which
// Tools/Smb3Index/routines.py does not follow, so their targets -- and the
// routines only those targets reach -- are not in LevelEngineRoutines.inc:
// CODE_23C14C's entrance table (DATA_23C13C) and CODE_23C79F's physics-mode
// table (DATA_23C816). They are lambdas inside the routine that dispatches
// to them. CODE_23CE61, one of them, ends `PLA / PLA / RTS`.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21E945 = 0x21E945;  // $0560 per tileset
constexpr uint32_t kDATA_21E9FB = 0x21E9FB;  // the breath bubbles' Y offsets
constexpr uint32_t kDATA_21E9FE = 0x21E9FE;  // and X offsets
constexpr uint32_t kDATA_21EA01 = 0x21EA01;  // the player's starting X per $0426
constexpr uint32_t kDATA_21EA05 = 0x21EA05;  // the pipe timer per $0377
constexpr uint32_t kDATA_21EA0A = 0x21EA0A;  // the Layer 1 shake's offsets
constexpr uint32_t kDATA_21CEED = 0x21CEED;  // a vertical level's Y scroll per screen, high
constexpr uint32_t kDATA_21CEFD = 0x21CEFD;  // and low
constexpr uint32_t kDATA_21AF64 = 0x21AF64;  // the power-ups' property bits
constexpr uint32_t kDATA_21EB1E = 0x21EB1E;  // CODE_23C4BA's $0584 bit per probe
constexpr uint32_t kDATA_21AD84 = 0x21AD84;  // CODE_23C4BA's water-tile thresholds
constexpr uint32_t kDATA_21E9AE = 0x21E9AE;  // the Frog suit's hop poses
constexpr uint32_t kDATA_21EB2D = 0x21EB2D;  // the Frog suit's swim speeds
constexpr uint32_t kDATA_21EB20 = 0x21EB20;  // its swim sound's frame masks
constexpr uint32_t kDATA_21EB22 = 0x21EB22;  // its swim poses, by direction
constexpr uint32_t kDATA_21EB25 = 0x21EB25;  // and by frame
constexpr uint32_t kDATA_21EAFD = 0x21EAFD;  // the jump's Y speed
constexpr uint32_t kDATA_21EAFE = 0x21EAFE;  // less this, per X speed / $10
constexpr uint32_t kDATA_21E9A4 = 0x21E9A4;  // the Kuribo's shoe's poses
constexpr uint32_t kDATA_21EB2F = 0x21EB2F;  // the top speeds per slow-down index
constexpr uint32_t kDATA_21EAA2 = 0x21EAA2;  // the acceleration, low
constexpr uint32_t kDATA_21EA52 = 0x21EA52;  // and high
constexpr uint32_t kDATA_21EB3A = 0x21EB3A;  // the micro-Goombas' jump cap
constexpr uint32_t kDATA_21E992 = 0x21E992;  // the swimming poses (still)
constexpr uint32_t kDATA_21E986 = 0x21E986;  // and stroking
constexpr uint32_t kDATA_21EAF4 = 0x21EAF4;  // the walk animation's frame lengths per speed
constexpr uint32_t kDATA_21E958 = 0x21E958;  // the walking poses per power-up
constexpr uint32_t kDATA_21E984 = 0x21E984;  // the skid poses
constexpr uint32_t kDATA_21E9A6 = 0x21E9A6;  // the ducking poses
constexpr uint32_t kDATA_21E9B2 = 0x21E9B2;  // the running poses
constexpr uint32_t kDATA_21EB14 = 0x21EB14;  // the somersault's flips
constexpr uint32_t kDATA_21E9C6 = 0x21E9C6;  // the carrying poses
constexpr uint32_t kDATA_21EB40 = 0x21EB40;  // the spin's flips
constexpr uint32_t kDATA_21E9CE = 0x21E9CE;  // the spin's poses
constexpr uint32_t kDATA_21E9EC = 0x21E9EC;  // the frozen-controls poses
constexpr uint32_t kDATA_21E9DE = 0x21E9DE;  // the climbing poses
constexpr uint32_t kDATA_21E9BA = 0x21E9BA;  // the tail's flutter poses
constexpr uint32_t kDATA_21E99A = 0x21E99A;  // the tail swipe's poses
constexpr uint32_t kDATA_21E9A8 = 0x21E9A8;  // the hammer throw's poses
// Bank $23.
constexpr uint32_t kDATA_23C13C = 0x23C13C;  // CODE_23C14C's entrance handlers (dw)
constexpr uint32_t kDATA_23C451 = 0x23C451;  // the player palettes' addresses in bank $3C (dw)
constexpr uint32_t kDATA_23C816 = 0x23C816;  // CODE_23C79F's physics-mode handlers (dw)
constexpr uint16_t kPaletteMirrorF0 = 0x14E0;  // SMB3_PaletteMirror[$F0]

} // namespace

// CODE_23BF00 ($23BF00; line 36827): the player enters or leaves water --
// the splash, the speed cut and the breath bubbles.
void LevelEngine::CODE_23BF00() {
    Lda(Ram::Level_Player_OnScreenYPos);
    Cmp(0xB8);
    if (C()) { CODE_23BF7D(); return; }
    Lda(0x1A45);
    if (!Z()) goto CODE_23BF65;
    Sta(0x00);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23BF16;
    Lda(Ram::Level_Player_DuckingFlag);
    if (Z()) goto CODE_23BF1A;
CODE_23BF16:
    LdaImm(0x0A);
    Sta(0x00);
CODE_23BF1A:
    LdaImm(0x01);
    Sta(Ram::Level_SplashSpr_DespawnTimer);
    Lsr();
    Sta(Ram::Level_SplashSpr_Table7E1F99);
    Lda(0x05FC);
    if (Z()) goto CODE_23BF38;
    Lda(Ram::Level_Player_OnScreenYPos);
    Cmp(0x80);
    if (!C()) goto CODE_23BF38;
    LdaImm(0x00);
    Xba();
    LdaImm(0x93);
    Sta(Ram::Level_SplashSpr_Table7E1F99);
    if (!Z()) goto CODE_23BF53;
CODE_23BF38:
    Stz(0xD9);
    Lda(0x00);
    Sta(0xD8);
    if (!N()) goto CODE_23BF42;
    DecM(0xD9);
CODE_23BF42:
    Lda(Ram::Level_Player_YPosHi);
    Xba();
    Lda(Ram::Level_Player_YPosLo);
    Rep(0x20);
    Clc();
    AdcM(0xD8);
    And(0xFFF0);
    Clc();
    Adc(0x0002);
CODE_23BF53:
    Sep(0x20);
    Sta(Ram::Level_SplashSpr_YPosLo);
    Xba();
    Sta(Ram::Level_SplashSpr_YPosHi);
    Lda(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_SplashSpr_XPosLo);
    Lda(0x43);
    Sta(Ram::Level_SplashSpr_XPosHi);
CODE_23BF65:
    Lda(Ram::Level_Player_YSpeed);
    if (N()) { CODE_23BF7D(); return; }
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
    Ldy(0xA6);
    if (Z()) goto CODE_23BF73;
    Sta(Ram::Level_Player_XSpeed);
CODE_23BF73:
    LdyImm(0x02);
    CODE_23BF75();
}

// CODE_23BF75 ($23BF75; line 36891): find a free breath bubble, Y = 2..0.
void LevelEngine::CODE_23BF75() {
    Lda(Ram::Level_BreathSpr_MovementTimer + y);
    if (Z()) { CODE_23BF7E(); return; }
    CODE_23BF7A();
}

// CODE_23BF7A ($23BF7A; line 36894).
void LevelEngine::CODE_23BF7A() {
    Dey();
    if (!N()) { CODE_23BF75(); return; }
    CODE_23BF7D();
}

// CODE_23BF7D ($23BF7D; line 36897): RTL.
void LevelEngine::CODE_23BF7D() {}

// CODE_23BF7E ($23BF7E; line 36900): start breath bubble Y at the player.
// No CLC before the first ADC: the carry is whatever came in (retail).
void LevelEngine::CODE_23BF7E() {
    Lda(Ram::Global_RandomByte02 + y);
    Ora(0x10);
    Sta(Ram::Level_BreathSpr_MovementTimer + y);
    Lda(Ram::Level_Player_YPosLo);
    AdcM(kDATA_21E9FB + y);
    Sta(Ram::Level_BreathSpr_YPosLo + y);
    Lda(Ram::Level_Player_YPosHi);
    Adc(0x00);
    Sta(Ram::Level_BreathSpr_YPosHi + y);
    Lda(Ram::Level_Player_XPosLo);
    AdcM(kDATA_21E9FE + y);
    Sta(Ram::Level_BreathSpr_XPosLo + y);
    Lda(Ram::Level_Player_XPosHi);
    Adc(0x00);
    Sta(Ram::Level_BreathSpr_XPosHi + y);
    CODE_23BF7A();
}

// CODE_23BFA7 ($23BFA7; line 36920): the player's frame (the level loop
// JSLs it once a frame).
void LevelEngine::CODE_23BFA7() {
    Ldy(Ram::Global_TilesetFromHeader);
    Lda(kDATA_21E945 + y);
    Sta(0x0560);
    CODE_23DF67();
    CODE_23C0CD();
    CODE_23C1E7();
    if (Unwound()) return;
    Lda(Ram::Global_TilesetFromHeader);
    Cmp(0x07);
    if (Z()) goto CODE_23BFCD;
    Lda(Ram::Level_FreezeTimeLimitFlag);
    if (Z()) goto CODE_23BFD2;
    Lda(0x0350);
    Cmp(0x0B);
    if (!Z()) goto CODE_23BFD2;
CODE_23BFCD:
    Stz(Ram::Overworld_UsedReserveStarFlag);
    goto CODE_23BFF7;
CODE_23BFD2:
    Lda(Ram::Overworld_UsedReserveStarFlag);
    if (Z()) goto CODE_23BFF7;
    Lda(0x1B41);
    Cmp(0xD5);
    if (Z()) goto CODE_23BFF7;
    Cmp(0x09);
    if (Z()) goto CODE_23BFF7;
    DecM(Ram::Overworld_UsedReserveStarFlag);
    LdaImm(powerUpRules_ != nullptr ? powerUpRules_->StarTime() : 0xE0); // not in the cartridge's: Archipelago's Starman
    Sta(Ram::Level_Player_StarPowerTimer);
    Stz(0x02C7);
    LdaImm(0x03);
    Sta(0x02C6);
    LdaImm(Def::LevelMusic_HaveStar);
    Sta(Ram::Global_MusicCh1);
CODE_23BFF7:
    Lda(0x055C);
    And(0xF0);
    Sec();
    Sbc(0x90);
    Sta(0x055C);
    CODE_23C261();
    Lda(Ram::Level_Player_HurtTimer);
    if (Z()) goto CODE_23C022;
    Lda(0x7FC586);
    if (Z()) goto CODE_23C022;
    Lda(0x7FC586);
    Dea();
    Sta(0x7FC586);
    LdaImm(0x02);
    OraM(Ram::Level_Player_DeathState);
    Sta(Ram::Level_Player_FreezePlayerTimer);
    goto CODE_23C024;
CODE_23C022:
    Lda(Ram::Level_Player_DeathState);
CODE_23C024:
    OraM(0x0571);
    OraM(Ram::Level_Player_SmokePuffAnimationTimer);
    OraM(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer);
    OraM(Ram::Level_Player_SizeChangeAnimationTimer);
    Sta(0x009C);
    if (!Z()) goto CODE_23C038;
    IncM(0x0565);
CODE_23C038:
    Lda(0x0564);
    Cmp(0x01);
    if (!Z()) goto CODE_23C054;
    Lda(Ram::Global_PointsToGiveLo);
    Clc();
    Adc(0x05);
    Sta(Ram::Global_PointsToGiveLo);
    IncM(Ram::Global_CoinsToGive);
    Lda(0x7E3966);
    Ina();
    Sta(0x7E3966);
CODE_23C054:
    LdaImm(0x00);
    Sta(Ram::Level_Player_BigInSmallSpaceFlag);
    LdxImm(0x07);
CODE_23C05B:
    Lda(0x0510 + x);
    if (Z()) goto CODE_23C063;
    DecM(0x0510 + x);
CODE_23C063:
    Dex();
    if (!N()) goto CODE_23C05B;
    Lda(Ram::Level_PSwitchTimer);
    if (Z()) return;
    Cmp(0x01);
    if (!Z()) goto CODE_23C080;
    LdyImm(Def::LevelMusic_HaveStar);
    Lda(Ram::Level_Player_StarPowerTimer);
    Cmp(0x20);
    if (C()) goto CODE_23C07B;
    Ldy(0x1062);
CODE_23C07B:
    Sty(Ram::Global_MusicCh1);
    if (!Z()) goto CODE_23C086;  // Z from the CMP or the LDY
CODE_23C080:
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) return;
CODE_23C086:
    DecM(Ram::Level_PSwitchTimer);
}

// CODE_23C08A ($23C08A; line 37030): draw the player.
void LevelEngine::CODE_23C08A() {
    CODE_20E237();
}

// CODE_23C08F ($23C08F; line 37038): stop the level timer while the player
// is in an animation, and then skip the rest of the caller (PLA / PLA /
// RTS): its call site in CODE_23C33D returns at once.
void LevelEngine::CODE_23C08F() {
    Stz(Ram::Level_TemporarilyDisableTimeLimitFlag);
    CODE_20E856();
    Lda(0x0280);
    if (Z()) goto CODE_23C09F;
    Stz(Ram::Global_ControllerHold1);
    Stz(Ram::Global_ControllerPress1);
CODE_23C09F:
    Lda(0x0414);
    Cmp(0x03);
    if (Z()) goto CODE_23C0C6;
    Lda(0x07BE);
    Cmp(0x03);
    if (C()) goto CODE_23C0C6;
    Lda(Ram::Level_Player_FreezePlayerTimer);
    OraM(Ram::Level_Player_DeathState);
    OraM(Ram::Level_Player_SmokePuffAnimationTimer);
    OraM(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer);
    OraM(Ram::Level_Player_SizeChangeAnimationTimer);
    OraM(Ram::Level_Player_GoalWalkAnimationTimer);
    OraM(0x0571);
    OraM(Ram::Level_Player_BoardAirshipAnimationState);
    if (Z()) return;
CODE_23C0C6:
    IncM(Ram::Level_TemporarilyDisableTimeLimitFlag);
    DiscardCallerReturn();
}

// CODE_23C0CD ($23C0CD; line 37075): the level's first frame -- the
// power-up, palette, facing, starting X and the entrance.
void LevelEngine::CODE_23C0CD() {
    Lda(0xB9);
    if (Z()) goto CODE_23C0D2;
    return;
CODE_23C0D2:
    Sta(0x0561);
    LdaImm(0x50);
    Sta(0xC4);
    Stz(0xC5);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x0747 + x);
    Sta(Ram::Level_Player_CurrentPowerUp);
    CODE_23C467();
    LdaImm(0x40);
    Sta(0xBD);
    Ldy(0x0426);
    Lda(kDATA_21EA01 + y);
    if (keepStartX && *keepStartX) { // not in the cartridge: "Play from here" placed him (Game::StartHere)
        *keepStartX = false;
        placedStart_ = true;
        Lda(Ram::Level_Player_XPosLo);
    }
    Sta(Ram::Level_Player_XPosLo);
    Sta(0xB9);
    CODE_23C14C();
    Lda(Ram::Overworld_PlayerPowerUpPose);
    Cmp(0x08);
    if (!Z()) goto CODE_23C108;
    LdaImm(0x7F);
    Sta(Ram::Global_FilledInPMeterSegments);
    LdaImm(0xFF);
    Sta(Ram::Level_Player_FlightTimer);
CODE_23C108:
    CODE_23C1C9();
    CODE_23C10B();
}

// CODE_23C10B ($23C10B; line 37105): the vertical scroll the player starts
// at.
void LevelEngine::CODE_23C10B() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_23C130;
    Ldy(Ram::Level_Player_YPosHi);
    Lda(kDATA_21CEED + y);
    Sta(0x0542);
    Lda(kDATA_21CEFD + y);
    Sta(0x0543);
    Lda(Ram::Level_Player_YPosLo);
    Ldy(Ram::Level_Player_YPosHi);
    CODE_209F99();
    Sty(Ram::Level_Player_YPosHi);
    Sta(Ram::Level_Player_YPosLo);
    LdaImm(0x01);
    Sta(0x0562);
    // Not in the cartridge: "Play from here" on a vertical level's middle
    // screen (Game::StartHere). The cartridge enters one only on its top
    // screen, where the camera is already 0, or its bottom, where the
    // scroll's clamp copies this one into Layer 1's (CODE_23D27D); here
    // nothing would, and the sprites would be drawn against this camera
    // over a background left at the loader's.
    if (placedStart_) {
        placedStart_ = false;
        CODE_23D28C();
    }
    return;
CODE_23C130:
    Lda(0x0216);
    Sta(0x0543);
    Lda(0x13);
    Sta(0x0542);
}

// CODE_23C14C ($23C14C; line 37141): the entrance, by
// Level_EntranceSettings, through DATA_23C13C and `JMP ($0000)`.
void LevelEngine::CODE_23C14C() {
    // CODE_23C1BF (line 37229): a pipe entrance, A = $0571's direction and
    // Y = $0377's; falls into CODE_23C1C9.
    auto CODE_23C1BF = [&]() {
        Sta(0x0571);
        Sty(0x0377);
        CODE_23C227();
        CODE_23C1C9();
    };

    Phb();
    Phk(0x23);
    Plb();
    Lda(Abs(0x0545));  // Level_EntranceSettings (DB = $23: low RAM)
    Asl();
    Tay();
    Lda(kDATA_23C13C + y);
    Sta(0x00);
    Lda(kDATA_23C13C + 1 + y);
    Sta(0x01);
    LdaImm(0x00);
    Sta(Abs(0x0545));
    Plb();
    switch (R16(0x0000)) {
        case 0xC173: return;  // CODE_23C173 (line 37158): RTS
        case 0xC167:          // CODE_23C167 (line 37159): small -> the next entrance
            Ldy(Ram::Level_Player_CurrentPowerUp);
            Lda(kDATA_21AF64 + y);
            And(0x02);
            if (!Z()) return;
            IncM(Ram::Level_EntranceSettings);
            return;
        case 0xC174: LdaImm(0x83); LdyImm(0x01); CODE_23C1BF(); return;  // CODE_23C174 (line 37168)
        case 0xC17B: LdaImm(0x82); LdyImm(0x02); CODE_23C1BF(); return;  // CODE_23C17B (line 37175)
        case 0xC182: LdaImm(0x80); LdyImm(0x03); CODE_23C1BF(); return;  // CODE_23C182 (line 37182)
        case 0xC189: LdaImm(0x81); LdyImm(0x04); CODE_23C1BF(); return;  // CODE_23C189 (line 37189)
        case 0xC190: CODE_23C190(); return;
        case 0xC19F: CODE_23C19F(); return;
        default: DispatchOverrun("DATA_23C13C", y >> 1);
    }
}

// CODE_23C190 ($23C190; line 37198): the airship entrance's first state.
void LevelEngine::CODE_23C190() {
    LdaImm(0x01);
    Sta(Ram::Level_Player_BoardAirshipAnimationState);
    LdaImm(0x06);
    Sta(0x0427);
    Lsr();
    Sta(0x0216);
}

// CODE_23C19F ($23C19F; line 37209): the airship entrance's jump.
void LevelEngine::CODE_23C19F() {
    LdaImm(0x04);
    Sta(Ram::Level_Player_BoardAirshipAnimationState);
    LdaImm(0x40);
    Sta(0xBD);
    Sta(0xA6);
    LdaImm(0x90);
    Sta(Ram::Level_Player_YSpeed);
    Sta(Ram::Level_Player_XPosLo);
    Lda(0x0216);
    Clc();
    Adc(0x80);
    Sta(Ram::Level_Player_YPosLo);
    LdaImm(0x00);
    Adc(0x00);
    Sta(Ram::Level_Player_YPosHi);
}

// CODE_23C1C9 ($23C1C9; line 37233): $0563, set on the underground and
// bonus tilesets.
void LevelEngine::CODE_23C1C9() {
    LdyImm(0x01);
    Lda(Ram::Global_TilesetFromHeader);
    Cmp(0x03);
    if (Z()) goto CODE_23C1E3;
    Cmp(0x0E);
    if (Z()) goto CODE_23C1E3;
    Cmp(0x05);
    if (!Z()) goto CODE_23C1E1;
    Lda(0x1E9E);
    Cmp(0x02);
    if (Z()) goto CODE_23C1E3;
CODE_23C1E1:
    LdyImm(0x00);
CODE_23C1E3:
    Sty(0x0563);
}

// CODE_23C1E7 ($23C1E7; line 37253): a sublevel change (`$055F`) -- redo
// the first frame's setup and end the whole frame (PLA / PLA / RTL: the
// RTL returns from CODE_23BFA7).
void LevelEngine::CODE_23C1E7() {
    Lda(0x055F);
    if (Z()) return;
    LdaImm(0x00);
    Sta(0x055F);
    Sta(Ram::Level_RunScrollSpritesFlag);
    Sta(0x05FC);
    Sta(0x0569);
    Sta(0x0561);
    CODE_23C467();
    CODE_23C10B();
    CODE_23C1C9();
    Lda(Ram::Level_Player_BoardAirshipAnimationState);
    if (Z()) goto CODE_23C215;
    LdaImm(0x00);
    Sta(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_Player_SlidingXSpeed);
    CODE_23C19F();
CODE_23C215:
    Lda(Ram::Level_Player_SlidingXSpeed);
    Cmp(0x06);
    if (!Z()) goto CODE_23C21F;
    CODE_23C190();
CODE_23C21F:
    CODE_23C227();
    DiscardCallerReturn();
}

// CODE_23C227 ($23C227; line 37287): entering by a pipe -- the sound, the
// scroll and the pipe timer.
void LevelEngine::CODE_23C227() {
    Lda(0x0571);
    if (Z()) return;
    LdaImm(Def::Define_SMAS_Sound0060_IntoPipe);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Level_Player_XPosLo);
    Sta(0x52);
    Lda(Ram::Level_Player_YPosLo);
    And(0xF0);
    Sta(0x53);
    DecM(0x53);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) goto CODE_23C24D;
    Lda(0x0216);
    Sta(0x0543);
    Lda(0x13);
    Sta(0x0542);
CODE_23C24D:
    Lda(0x0377);
    if (!Z()) goto CODE_23C257;
    LdaImm(0x02);
    Sta(0x0377);
CODE_23C257:
    And(0x0F);
    Tay();
    Lda(kDATA_21EA05 + y);
    Sta(0x0510);
}

// CODE_23C261 ($23C261; line 37319): a pending power-up change ($0578),
// then the pit and time-out deaths; falls into CODE_23C33D.
void LevelEngine::CODE_23C261() {
    Lda(0x0578);
    if (Z()) goto CODE_23C2C2;
    Cmp(0x0F);
    if (N()) goto CODE_23C286;
    Cmp(0x80);
    if (!Z()) goto CODE_23C276;
    IncM(Ram::Level_Player_InKuriboShoeFlag);
    Stz(Ram::Level_Player_IsTanookiStatueTimer);
    goto CODE_23C2BA;
CODE_23C276:
    Cmp(0x40);
    if (Z()) goto CODE_23C281;
    LdaImm(0xC0);
    Sta(Ram::Level_Player_IsTanookiStatueTimer);
    if (!Z()) goto CODE_23C2BA;
CODE_23C281:
    IncM(Ram::Level_Player_IsSwimmingFlag);
    if (!Z()) goto CODE_23C2BA;
CODE_23C286:
    And(0x0F);
    Tay();
    if (powerUpRules_ != nullptr) {
        // Not in the cartridge: Archipelago's caps (PowerUpRules).
        const int next = powerUpRules_->Adjust(static_cast<int>(y) - 1, R8(Ram::Level_Player_CurrentPowerUp));
        if (next < 0) goto CODE_23C2BA;
        LdyImm(static_cast<uint8_t>(next + 1));
    }
    Lda(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x02);
    if (Z()) goto CODE_23C293;
    Cmp(0x03);
    if (!Z()) goto CODE_23C2A2;
CODE_23C293:
    Lda(Ram::Level_TimerHundreds);
    OraM(Ram::Level_TimerTens);
    OraM(Ram::Level_TimerOnes);
    // BEQ CODE_23C29E: to the next line either way (retail).
    LdaImm(0x20);
    goto CODE_23C2A4;
CODE_23C2A2:
    LdaImm(0x00);
CODE_23C2A4:
    Sta(0x7FC586);
    Dey();
    Sty(Ram::Level_Player_CurrentPowerUp);
    Phy();
    Phx();
    CODE_23CC62();
    Lda(Ram::Level_Player_CurrentPowerUp);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Sta(0x0747 + x);
    Plx();
    Ply();
CODE_23C2BA:
    LdaImm(0x00);
    Sta(0x0578);
    CODE_23C467();
CODE_23C2C2:
    Lda(Ram::Level_Player_DeathState);
    OraM(Ram::Level_Player_FreezePlayerTimer);
    if (!Z()) { CODE_23C33D(); return; }
    Lda(0x07BE);
    Cmp(0x03);
    if (!N()) { CODE_23C33D(); return; }
    Lda(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (!Z()) goto CODE_23C2F0;
    Lda(Ram::Level_Player_OnScreenYPos);
    And(0xF0);
    Cmp(0xC0);
    if (!Z()) goto CODE_23C2F0;
    LdaImm(0x00);
    Sta(Ram::Level_Player_CurrentPowerUp);
    CODE_27A547();
    LdaImm(0xC0);
    Sta(0x0510);
    LdaImm(0x02);
    Sta(Ram::Level_Player_DeathState);
    CODE_23C33D();  // BNE, always
    return;
CODE_23C2F0:
    Lda(Ram::Global_EnableDebugModeFlag);
    Cmp(0x80);
    if (Z()) { CODE_23C324(); return; }
    Lda(Ram::Level_FreezeTimeLimitFlag);
    And(0x7F);
    if (!Z()) { CODE_23C33D(); return; }
    Lda(Ram::Level_TimerHundreds);
    OraM(Ram::Level_TimerTens);
    OraM(Ram::Level_TimerOnes);
    if (!Z()) { CODE_23C324(); return; }
    CODE_27A547();
    LdaImm(0x03);
    Sta(Ram::Level_Player_DeathState);
    LdaImm(0xFF);
    Sta(0x52);
    Sta(0x53);
    CODE_23C317();
}

// CODE_23C317 ($23C317; line 37413): a death's $0578 and timer.
void LevelEngine::CODE_23C317() {
    LdaImm(0x01);
    Sta(0x0578);
    LdaImm(0x50);
    Sta(0x0510);
    CODE_23C33D();
}

// CODE_23C324 ($23C324; line 37420): off the right edge of a level.
void LevelEngine::CODE_23C324() {
    // Not in the cartridge: a guest player's screen edges are the host's
    // (CODE_23CFCA's clamp is off, guestPlayer). Stepping past the host's
    // left edge put his on-screen X at $F8+, and this killed him.
    if (guestPlayer) { CODE_23C33D(); return; }
    Lda(Ram::Level_Player_OnScreenXPos);
    Cmp(0xF8);
    if (!C()) { CODE_23C33D(); return; }
    Lda(Ram::Level_IsVerticalLevelFlag);
    OraM(Ram::Level_Player_GoalWalkAnimationTimer);
    if (!Z()) { CODE_23C33D(); return; }
    CODE_27A547();
    LdaImm(0x01);
    Sta(Ram::Level_Player_DeathState);
    CODE_23C317();
}

// CODE_23C33D ($23C33D; line 37432): the timer, the SMAS debug keys, then
// the player's physics, collision, scroll and drawing.
void LevelEngine::CODE_23C33D() {
    CODE_23C08F();
    if (Unwound()) return;
    Lda(Smas::SRAM_SMAS_Global_EnableSMASDebugModeFlag);
    if (Z()) goto CODE_23C37D;
    Lda(Ram::Global_ControllerPress1P1);
    OraM(Ram::Global_ControllerPress1P2);
    And(0x20);  // Select
    if (Z()) goto CODE_23C35B;
    LdaImm(0xE0);
    Sta(Ram::Level_Player_StarPowerTimer);
    LdaImm(0x03);
    Sta(0x02C6);
    Stz(0x02C7);
CODE_23C35B:
    Lda(Ram::Global_ControllerPress2P1);
    OraM(Ram::Global_ControllerPress2P2);
    And(0x80);
    if (Z()) goto CODE_23C36B;
    Lda(0x023D);
    Eor(0x01);
    Sta(0x023D);
CODE_23C36B:
    Lda(Ram::Global_ControllerPress2P1);
    OraM(Ram::Global_ControllerPress2P2);
    And(0x40);
    if (Z()) goto CODE_23C37D;
    IncM(Ram::Level_Player_CurrentPowerUp);
    Lda(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x07);
    if (!Z()) goto CODE_23C37D;
    Stz(Ram::Level_Player_CurrentPowerUp);
CODE_23C37D:
    Lda(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    Cmp(0x16);
    if (!Z()) goto CODE_23C390;
    Stz(Ram::Global_ControllerHold1P1);
    Stz(Ram::Global_ControllerPress1P1);
    Stz(Ram::Global_ControllerHold1P2);
    Stz(Ram::Global_ControllerPress1P2);
    Stz(Ram::Global_ControllerHold1);
    Stz(Ram::Global_ControllerPress1);
CODE_23C390:
    // Not in the cartridge: a guest player steps instead (ProxyHook).
    proxyStepped_ = ProxyCall(ProxyPoint::Step);
    if (!proxyStepped_) {
        CODE_23C4FA();
        CODE_23C3DE();
    }
    CODE_23CFCA();
    CODE_27A93D();
    if (proxyStepped_) {
        ProxyCall(ProxyPoint::AfterScroll);
        ProxyCall(ProxyPoint::BeforeProbe);
        proxyProbeOnly_ = true;
        CODE_23D364();
        proxyProbeOnly_ = false;
        ProxyCall(ProxyPoint::AfterProbe);
    } else {
        CODE_23D364();
        CODE_23D810();
    }
    CODE_23DAF9();
    if (Unwound()) return;  // CODE_23DBD7 ends PLA / PLA / RTS
    CODE_23C3BC();
    Lda(Ram::Level_Player_CurrentPose);
    Cmp(0x2E);
    if (Z()) goto CODE_23C3B3;
    CODE_23CD71();
CODE_23C3B3:
    if (proxyStepped_) ProxyCall(ProxyPoint::BeforeDraw);
    CODE_23C08A();
    if (proxyStepped_) ProxyCall(ProxyPoint::AfterDraw);
    LdaImm(0x00);
    Sta(Ram::Level_Player_SuctionXOffset);
}

// CODE_23C3BC ($23C3BC; line 37496): the Layer 1 shake.
void LevelEngine::CODE_23C3BC() {
    Lda(Ram::Level_ShakeLayer1Timer);
    if (Z()) goto CODE_23C3DA;
    DecM(Ram::Level_ShakeLayer1Timer);
    And(0x03);
    Ldy(0x0216);
    if (!N()) goto CODE_23C3CD;
    Ora(0x04);
CODE_23C3CD:
    Tay();
    Lda(kDATA_21EA0A + y);
    Pha();
    Clc();
    AdcM(0x0543);
    Sta(0x0543);
    Pla();
CODE_23C3DA:
    Sta(Ram::Level_ShakeLayer1YOffset);
}

// CODE_23C3DE ($23C3DE; line 37518): the flight timer and the P-meter.
void LevelEngine::CODE_23C3DE() {
    Ldy(Ram::Level_Player_FlightTimer);
    if (Z()) { CODE_23C40C(); return; }
    Cpy(0xFF);
    if (Z()) { CODE_23C3F7(); return; }
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (Z()) goto CODE_23C3F1;
    Dey();
    Sty(Ram::Level_Player_FlightTimer);
CODE_23C3F1:
    Tya();
    if (!Z()) { CODE_23C3F7(); return; }
    Sty(Ram::Global_FilledInPMeterSegments);
    CODE_23C3F7();
}

// CODE_23C3F7 ($23C3F7; line 37532): the full P-meter's sound.
void LevelEngine::CODE_23C3F7() {
    Lda(0x02D8);
    if (!Z()) return;
    DecM(0x02E0);
    if (!N()) return;
    LdaImm(0x06);
    Sta(0x02E0);
    LdaImm(Def::Define_SMAS_Sound0060_SelectCard);
    Sta(Ram::Global_SoundCh1);
}

// CODE_23C40C ($23C40C; line 37544): fill or drain the P-meter.
void LevelEngine::CODE_23C40C() {
    Lda(Ram::Global_FilledInPMeterSegments);
    Cmp(0x7F);
    if (!Z()) goto CODE_23C420;
    CODE_23C3F7();
    Lda(Ram::Level_Player_CantBuildUpPSpeedFlag);
    if (Z()) goto CODE_23C420;
    LdyImm(0x10);
    CODE_23C442();
    return;
CODE_23C420:
    Lda(0x0515);
    if (!Z()) { CODE_23C44B(); return; }
    Sec();
    RolM(Ram::Global_FilledInPMeterSegments);
    Lda(Ram::Level_Player_CantBuildUpPSpeedFlag);
    if (!Z()) goto CODE_23C434;
    RorM(Ram::Global_FilledInPMeterSegments);
    LsrM(Ram::Global_FilledInPMeterSegments);
CODE_23C434:
    LdyImm(0x18);
    Lda(Ram::Global_FilledInPMeterSegments);
    if (Z()) { CODE_23C448(); return; }
    Lda(Ram::Level_Player_CantBuildUpPSpeedFlag);
    if (Z()) { CODE_23C442(); return; }
    LdyImm(0x08);
    CODE_23C442();
}

// CODE_23C442 ($23C442; line 37570).
void LevelEngine::CODE_23C442() {
    Sty(0x0515);
    CODE_23C44B();
}

// CODE_23C448 ($23C448; line 37574).
void LevelEngine::CODE_23C448() {
    Sta(Ram::Level_Player_FlightTimer);
    CODE_23C44B();
}

// CODE_23C44B ($23C44B; line 37576).
void LevelEngine::CODE_23C44B() {
    LdaImm(0x00);
    Sta(Ram::Level_Player_CantBuildUpPSpeedFlag);
}

// CODE_23C463 ($23C463; line 37596): CODE_23C467 for a JSL.
void LevelEngine::CODE_23C463() {
    CODE_23C467();
}

// CODE_23C467 ($23C467; line 37601): load the player's palette for the
// character and power-up into the mirror and $7FC500.
void LevelEngine::CODE_23C467() {
    LdyImm(0x07);
    LdaLook(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_23C477;
    Lda(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x02);
    if (!Z()) goto CODE_23C477;
    Iny();
    goto CODE_23C48A;
CODE_23C477:
    Lda(Ram::Level_Player_IsTanookiStatueTimer);
    if (!Z()) goto CODE_23C48A;
    Lda(Ram::Level_Player_CurrentPowerUp);
    Tay();
    Cmp(0x03);
    if (Z()) goto CODE_23C487;
    Cmp(0x02);
    if (!N()) goto CODE_23C48A;
CODE_23C487:
    LdyLook(Ram::Level_Player_CurrentCharacter);
CODE_23C48A:
    Phx();
    Rep(0x30);
    Tya();
    And(0x00FF);
    Asl();
    Tax();
    Lda(kDATA_23C451 + x);
    Phb();
    Tax();
    LdyImm(kPaletteMirrorF0);
    LdaImm(0x001F);
    Mvn(0x00, 0x3C);  // ROM 54 00 3C: to bank $00, from bank $3C
    Plb();
    LdxImm(0x001E);
CODE_23C4A6:
    Lda(Abs(kPaletteMirrorF0) + x);
    Sta(Ram::Level_Player_CurrentPaletteDataTable + x);
    Dex();
    Dex();
    if (!N()) goto CODE_23C4A6;
    Sep(0x30);
    Plx();
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
}

// CODE_23C4BA ($23C4BA; line 37654): is the tile at $00,x water? Returns
// carry set on a solid tile, else Y = $0E = 0 (air), 1 (water) or 2 (a
// water current, tiles $E0/$E1).
void LevelEngine::CODE_23C4BA() {
    LdyImm(0x01);
    Sty(0x0E);
    Lda(0x0584);
    AndM(kDATA_21EB1E + x);
    if (!Z()) goto CODE_23C4F8;
    Lda(0x00 + x);
    Asl();
    Rol();
    Rol();
    And(0x03);
    Tay();
    Lda(0x00 + x);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (C()) return;
    Cmp(0xD7);
    if (!Z()) goto CODE_23C4DD;
    LdyImm(0x00);
    goto CODE_23C4F6;  // BEQ, always
CODE_23C4DD:
    Tya();
    OraM(0x02);
    Tay();
    Lda(kDATA_21AD84 + y);
    LdyImm(0x00);
    CmpM(0x00 + x);
    if (C()) goto CODE_23C4F6;
    Iny();
    Lda(0x00 + x);
    Cmp(0xE0);
    if (Z()) goto CODE_23C4F5;
    Cmp(0xE1);
    if (!Z()) goto CODE_23C4F6;
CODE_23C4F5:
    Iny();
CODE_23C4F6:
    Sty(0x0E);
CODE_23C4F8:
    Clc();
}

// CODE_23C4FA ($23C4FA; line 37700): the controls -- the SMAS debug
// free-move, ducking, the tile the player stands in (walls, water, doors,
// vines) and the climbing mode; the other modes go on in CODE_23C79F.
void LevelEngine::CODE_23C4FA() {
    Lda(Smas::SRAM_SMAS_Global_EnableSMASDebugModeFlag);
    if (Z()) goto CODE_23C538;
    Lda(0x023D);
    if (Z()) goto CODE_23C538;
    Stz(Ram::Level_Player_XSpeed);
    Stz(Ram::Level_Player_YSpeed);
    LdxImm(0xC0);
    Lda(Ram::Global_ControllerHold1P1);
    OraM(Ram::Global_ControllerHold1P2);
    And(0x03);  // left or right
    if (Z()) goto CODE_23C51B;
    And(0x02);  // left
    if (!Z()) goto CODE_23C519;
    LdxImm(0x30);
CODE_23C519:
    Stx(Ram::Level_Player_XSpeed);
CODE_23C51B:
    LdxImm(0xC0);
    Lda(Ram::Global_ControllerHold1P1);
    OraM(Ram::Global_ControllerHold1P2);
    And(0x0C);  // up or down
    if (Z()) goto CODE_23C52D;
    And(0x08);  // up
    if (!Z()) goto CODE_23C52B;
    LdxImm(0x30);
CODE_23C52B:
    Stx(Ram::Level_Player_YSpeed);
CODE_23C52D:
    CODE_23DE53();
    CODE_23DEA3();
    CODE_23C08A();
    return;
CODE_23C538:
    Lda(0xBD);
    Sta(0x056C);
    Lda(Ram::Level_Player_GoalWalkAnimationTimer);
    if (!Z()) goto CODE_23C54A;
    Lda(Ram::Level_Player_DisableControlsTimer);
    if (Z()) goto CODE_23C552;
    DecM(Ram::Level_Player_DisableControlsTimer);
CODE_23C54A:
    LdaImm(0x00);
    Sta(Ram::Level_Player_XSpeed);
    Sta(Ram::Global_ControllerHold1);
    Sta(Ram::Global_ControllerPress1);
CODE_23C552:
    Lda(Ram::Level_Player_SlidingXSpeed);
    if (Z()) goto CODE_23C55D;
    Lda(Ram::Global_ControllerPress1);
    And(0xBF);  // not X/Y
    Sta(Ram::Global_ControllerPress1);
CODE_23C55D:
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23C579;
    Cpy(0x04);
    if (Z()) goto CODE_23C579;
    Lda(Ram::Level_Player_ShowCarryingAnimationFlag);
    OraM(Ram::Level_Player_SlidingXSpeed);
    OraM(Ram::Level_Player_InKuriboShoeFlag);
    if (!Z()) goto CODE_23C579;
    Lda(0xA6);
    if (Z()) goto CODE_23C587;
    Lda(Ram::Level_Player_IsSwimmingFlag);
    if (Z()) goto CODE_23C580;
CODE_23C579:
    LdaImm(0x00);
    Sta(Ram::Level_Player_DuckingFlag);
    goto CODE_23C5A1;  // BEQ, always
CODE_23C580:
    Lda(Ram::Level_Player_DuckingFlag);
    if (!Z()) goto CODE_23C59E;
    goto CODE_23C5A1;
CODE_23C587:
    LdaImm(0x00);
    Sta(Ram::Level_Player_DuckingFlag);
    Lda(0x0563);
    if (Z()) goto CODE_23C596;
    Lda(0x0569);
    if (!Z()) goto CODE_23C5A1;
CODE_23C596:
    Lda(Ram::Global_ControllerHold1);
    And(0x0F);
    Cmp(0x04);  // down alone
    if (!Z()) goto CODE_23C5A1;
CODE_23C59E:
    Sty(Ram::Level_Player_DuckingFlag);
CODE_23C5A1:
    LdyImm(0x14);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23C5AE;
    Lda(Ram::Level_Player_DuckingFlag);
    if (!Z()) goto CODE_23C5AE;
    LdyImm(0x0A);
CODE_23C5AE:
    Sty(0x09);
    LdaImm(0x08);
    Sta(0x0A);
    CODE_23D2B6();
    Sta(0x0602);
    Sta(0x00);
    Lda(0x0603);
    Sta(0x01);
    Lda(Ram::Level_Player_BehindLayer1Timer);
    Sta(Ram::Level_Player_BehindLayer1Flag);
    if (Z()) goto CODE_23C5EA;
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) goto CODE_23C5D2;
    DecM(Ram::Level_Player_BehindLayer1Timer);
CODE_23C5D2:
    LdyImm(0x00);
    Lda(0x00);
    Cmp(0x41);
    if (Z()) goto CODE_23C5E7;
    Cmp(0x80);
    if (Z()) goto CODE_23C5E7;
    Iny();
    Lda(Ram::Level_Player_BehindLayer1Timer);
    if (!Z()) goto CODE_23C5E7;
    Sty(Ram::Level_Player_BehindLayer1Timer);
CODE_23C5E7:
    Sty(Ram::Level_Player_BehindLayer1Flag);
CODE_23C5EA:
    Lda(0x00);
    And(0xC0);
    Asl();
    Rol();
    Rol();
    Tay();
    Lda(0x00);
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    if (!C()) goto CODE_23C619;
    Lda(0xA6);
    OraM(Ram::Level_Player_IsSwimmingFlag);
    OraM(0x0571);
    if (!Z()) goto CODE_23C619;
    Sta(Ram::Level_Player_XSpeed);
    Sta(Ram::Global_ControllerPress1);
    And(0x7F);  // not A/B
    Sta(Ram::Global_ControllerPress1);
    LdaImm(0x01);
    Sta(Ram::Level_Player_BigInSmallSpaceFlag);
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_Player_XPosLo);
    if (!C()) goto CODE_23C619;
    IncM(0x43);
CODE_23C619:
    Lda(0x0560);
    Asl();
    Asl();
    Sta(0x02);
    LdxImm(0x00);
    CODE_23C4BA();
    if (C()) goto CODE_23C62A;
    Tya();
    if (!Z()) goto CODE_23C67E;
CODE_23C62A:
    Lda(Ram::Level_Player_IsSwimmingFlag);
    if (Z()) goto CODE_23C694;
    Lda(0xA6);
    if (!Z()) goto CODE_23C637;
    if (C()) goto CODE_23C694;
    goto CODE_23C677;  // BCC, always
CODE_23C637:
    if (C()) goto CODE_23C63D;
    Lda(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_23C64E;
CODE_23C63D:
    Ror();
    Sta(0x0F);
    LdxImm(0x01);
    CODE_23C4BA();
    if (C()) goto CODE_23C64A;
    Tya();
    if (Z()) goto CODE_23C677;
CODE_23C64A:
    Lda(0x0F);
    if (N()) goto CODE_23C67E;
CODE_23C64E:
    Ldy(Ram::Level_Player_YSpeed);
    Cpy(0xF4);
    if (!N()) goto CODE_23C656;
    LdyImm(0xF4);
CODE_23C656:
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_23C65D;
    Iny();
CODE_23C65D:
    Sty(Ram::Level_Player_YSpeed);
    Lda(Ram::Global_ControllerPress1);
    And(0x7F);  // not A/B
    Sta(Ram::Global_ControllerPress1);
    Lda(Ram::Global_ControllerHold1);
    Tay();
    And(0xF7);  // not up
    Sta(Ram::Global_ControllerHold1);
    Tya();
    And(0x88);
    Cmp(0x88);
    if (!Z()) goto CODE_23C694;
    LdaImm(0xCC);  // USA ($BC on PAL)
    Sta(Ram::Level_Player_YSpeed);
CODE_23C677:
    LdyImm(0x00);
    Sty(0x0576);
    goto CODE_23C685;  // BEQ, always
CODE_23C67E:
    Ldy(0x0E);
    CpyM(Ram::Level_Player_IsSwimmingFlag);
    if (Z()) goto CODE_23C694;
CODE_23C685:
    Tya();
    OraM(Ram::Level_Player_IsSwimmingFlag);
    Sty(Ram::Level_Player_IsSwimmingFlag);
    Cmp(0x02);
    if (Z()) goto CODE_23C694;
    CODE_23BF00();
CODE_23C694:
    Lda(0xBD);
    And(0x7F);
    Sta(0xBD);
    LdxImm(0x00);
    Ldy(0x0560);
    LdaImm(0x43);
    Sec();
    SbcM(0x00);
    if (Z()) goto CODE_23C6AF;
    Cpy(0x01);
    if (!Z()) goto CODE_23C704;
    Cmp(0x01);
    if (!Z()) goto CODE_23C704;
    Inx();
CODE_23C6AF:
    Lda(Ram::Global_ControllerPress1);
    And(0x08);  // up
    if (Z()) goto CODE_23C704;
    Lda(0xA6);
    if (!Z()) goto CODE_23C704;
    LdyImm(0x01);
    Lda(0x0379);
    if (Z()) goto CODE_23C6C2;
    LdyImm(0x03);
CODE_23C6C2:
    Sty(0x0414);
    Stz(0x0713);
    Stz(Ram::Level_Player_XSpeed);
    Stz(0x034E);
    Cpx(0x01);
    if (Z()) goto CODE_23C704;
    Lda(0x43);
    Sta(0xD9);
    Xba();
    Lda(Ram::Level_Player_XPosLo);
    Sta(0xD8);
    Rep(0x30);
    LdyImm(0x0000);
    And(0x0008);
    if (Z()) goto CODE_23C6E7;
    LdyImm(0x0010);
CODE_23C6E7:
    Tya();
    Clc();
    AdcM(0xD8);
    And(0xFFF0);
    Sep(0x30);
    Sta(Ram::Level_Player_XPosLo);
    Xba();
    Sta(0x43);
    LdyImm(0x01);
    Sty(0x034E);
    LdyImm(Def::Define_SMAS_Sound0063_Door1);
    Sty(Ram::Global_SoundCh3);
    Phx();
    CODE_23DEB6();
    Plx();
CODE_23C704:
    Lda(Ram::Level_Player_IsSwimmingFlag);
    OraM(Ram::Level_Player_ShowCarryingAnimationFlag);
    OraM(Ram::Level_Player_InKuriboShoeFlag);
    if (!Z()) goto CODE_23C728;
    Lda(0x00);
    Cmp(0x85);
    if (!Z()) goto CODE_23C728;
    Lda(Ram::Level_Player_IsClimbingFlag);
    if (!Z()) goto CODE_23C730;
    Lda(Ram::Global_ControllerHold1);
    And(0x0C);  // up or down
    if (Z()) goto CODE_23C728;
    Ldy(0xA6);
    if (!Z()) goto CODE_23C730;
    And(0x08);
    if (!Z()) goto CODE_23C730;
CODE_23C728:
    LdaImm(0x00);
    Sta(Ram::Level_Player_IsClimbingFlag);
    CODE_23C79F();
    return;
CODE_23C730:
    LdaImm(0x01);
    Sta(Ram::Level_Player_IsClimbingFlag);
    LdaImm(0x00);
    Sta(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_Player_YSpeed);
    LdyImm(0x10);
    Lda(Ram::Global_ControllerHold1);
    And(0x0C);  // up or down
    if (Z()) goto CODE_23C76E;
    And(0x08);  // up
    if (Z()) goto CODE_23C76C;
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_23C752;
    LdaImm(Def::Define_SMAS_Sound0060_ClimbVine);
    Sta(Ram::Global_SoundCh1);
CODE_23C752:
    LdyImm(0x10);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23C75A;
    LdyImm(0x00);
CODE_23C75A:
    Sty(0x09);
    LdaImm(0x08);
    Sta(0x0A);
    CODE_23D2B6();
    Cmp(0x85);
    if (!Z()) goto CODE_23C76E;
    LdyImm(0xF0);
    Sty(0xA6);
CODE_23C76C:
    Sty(Ram::Level_Player_YSpeed);
CODE_23C76E:
    LdyImm(0x10);
    Lda(Ram::Global_ControllerHold1);
    And(0x03);  // left or right
    if (Z()) goto CODE_23C77E;
    And(0x02);  // left
    if (Z()) goto CODE_23C77C;
    LdyImm(0xF0);
CODE_23C77C:
    Sty(Ram::Level_Player_XSpeed);
CODE_23C77E:
    Lda(Ram::Level_Player_IsClimbingFlag);
    if (Z()) goto CODE_23C790;
    Lda(0xA6);
    if (!Z()) goto CODE_23C790;
    Lda(Ram::Global_ControllerHold1);
    And(0x0C);
    if (!Z()) goto CODE_23C790;
    Sta(Ram::Level_Player_IsClimbingFlag);
CODE_23C790:
    CODE_23DE53();
    CODE_23DEA3();
    CODE_23CECA();
    CODE_23C08A();
}

// CODE_23C79F ($23C79F; line 38065): the ground/air physics -- the conveyor
// ($0569), the X movement, the walking animation, then the power-up's (or
// water's, or the shoe's) handler through DATA_23C816 and `JMP ($0000)`.
void LevelEngine::CODE_23C79F() {
    // --- the routines only DATA_23C816's handlers reach (lines 38436-39363) --

    // CODE_23CA3A (line 38498): accelerate toward the held direction, or
    // slow down; Y indexes DATA_21EAA2/DATA_21EA52. Also JSR'd from
    // CODE_23CA96, so it is its own lambda; CODE_23C9D8 falls into it.
    auto CODE_23CA3A = [&]() {
        Lda(Ram::Global_ControllerHold1);
        And(0x03);  // left or right
        if (!Z()) goto CODE_23CA4C;
        Lda(0xA6);
        if (!Z()) return;
        Lda(Ram::Level_Player_XSpeed);
        if (Z()) return;
        if (N()) goto CODE_23CA67;
        goto CODE_23CA7F;  // BPL, always
    CODE_23CA4C:
        Iny();
        Iny();
        AndM(0x0573);
        if (!Z()) goto CODE_23CA61;
        Dey();
        Lda(0x02);
        CmpM(0x0D);
        if (Z()) return;
        if (N()) goto CODE_23CA61;
        Lda(0xA6);
        if (!Z()) return;
        Dey();
    CODE_23CA61:
        Lda(Ram::Global_ControllerHold1);
        And(0x01);  // right
        if (!Z()) goto CODE_23CA7F;
    CODE_23CA67:
        LdaImm(0x00);
        Sec();
        SbcM(kDATA_21EAA2 + y);
        Sta(0x00);
        Lda(kDATA_21EA52 + y);
        Eor(0xFF);
        Sta(0x01);
        Lda(0x00);
        if (!Z()) goto CODE_23CA89;
        IncM(0x01);
        goto CODE_23CA89;
    CODE_23CA7F:
        Lda(kDATA_21EAA2 + y);
        Sta(0x00);
        Lda(kDATA_21EA52 + y);
        Sta(0x01);
    CODE_23CA89:
        Lda(0x00);
        Clc();
        AdcM(0x055C);  // only the carry is kept
        Lda(Ram::Level_Player_XSpeed);
        AdcM(0x01);
        Sta(Ram::Level_Player_XSpeed);
    };

    // CODE_23C9D8 (line 38436): the top speed ($0D) and the acceleration
    // index on land.
    auto CODE_23C9D8 = [&]() {
        Lda(0x0546);
        if (Z()) goto CODE_23C9EA;
        IncM(Ram::Level_Player_WalkingAnimationFrameCounter);
        LdyImm(0x0A);
        Bit(Ram::Global_ControllerHold1);
        if (!V()) goto CODE_23C9EF;  // X/Y
        LdyImm(0x01);
        goto CODE_23C9EF;  // BNE, always
    CODE_23C9EA:
        Ldy(Ram::Level_Player_NumberOfClingingMicroGoombas);
        if (Z()) goto CODE_23C9F6;
    CODE_23C9EF:
        Lda(kDATA_21EB2F + y);
        Tay();
        goto CODE_23CA17;
    CODE_23C9F6:
        LdyImm(0x18);
        Bit(Ram::Global_ControllerHold1);
        if (!V()) goto CODE_23CA17;  // X/Y
        Lda(0xA6);
        OraM(Ram::Level_Player_SlidingXSpeed);
        if (!Z()) goto CODE_23CA0C;
        Lda(0x02);
        Cmp(0x28);
        if (N()) goto CODE_23CA0C;
        IncM(Ram::Level_Player_CantBuildUpPSpeedFlag);
    CODE_23CA0C:
        LdyImm(0x28);
        Lda(Ram::Global_FilledInPMeterSegments);
        Cmp(0x7F);
        if (!Z()) goto CODE_23CA17;
        LdyImm(0x38);
    CODE_23CA17:
        Sty(0x0D);
        Ldy(Ram::Level_Player_OnSlipperyGroundFlag);
        if (Z()) goto CODE_23CA2C;
        IncM(Ram::Level_Player_WalkingAnimationFrameCounter);
        Dey();
        Tya();
        Asl();
        Asl();
        Asl();
        Clc();
        Adc(0x40);
        Tay();
        if (!Z()) goto CODE_23CA32;
    CODE_23CA2C:
        Lda(Ram::Level_Player_CurrentPowerUp);
        Asl();
        Asl();
        Asl();
        Tay();
    CODE_23CA32:
        Bit(Ram::Global_ControllerHold1);
        if (!V()) { CODE_23CA3A(); return; }  // X/Y
        Iny();
        Iny();
        Iny();
        Iny();
        CODE_23CA3A();
    };

    // CODE_23CA96 (line 38537): the acceleration in water.
    auto CODE_23CA96 = [&]() {
        LdyImm(0x38);
        LdaImm(0x08);
        Sta(0x0D);
        Lda(0xA6);
        if (Z()) goto CODE_23CAA8;
        LdaImm(0x18);
        Sta(0x0D);
        Iny();
        Iny();
        Iny();
        Iny();
    CODE_23CAA8:
        Lda(0xA6);
        Pha();
        LdaImm(0x00);
        Sta(0xA6);
        CODE_23CA3A();
        Pla();
        Sta(0xA6);
    };

    // CODE_23CAB6 (line 38560): the jump and gravity on land.
    auto CODE_23CAB6 = [&]() {
        Lda(0x101F);
        if (Z()) goto CODE_23CABE;
        DecM(0x101F);
    CODE_23CABE:
        Lda(Ram::Global_ControllerPress1);
        And(0x80);  // A/B
        Sta(0x00);
        if (Z()) goto CODE_23CB2A;
        Lda(0x101F);
        if (!Z()) goto CODE_23CACF;
        Lda(0xA6);
        if (!Z()) goto CODE_23CB2A;
    CODE_23CACF:
        LdaImm(Def::Define_SMAS_Sound0061_Jump);
        Sta(Ram::Global_SoundCh2);
        Lda(Ram::Level_Player_StarPowerTimer);
        if (Z()) goto CODE_23CAF7;
        Lda(Ram::Global_FilledInPMeterSegments);
        Cmp(0x7F);
        if (Z()) goto CODE_23CAF7;
        Lda(Ram::Level_Player_ShowCarryingAnimationFlag);
        if (!Z()) goto CODE_23CAF7;
        Lda(Ram::Level_Player_CurrentPowerUp);
        if (Z()) goto CODE_23CAF7;
        Cmp(0x04);
        if (Z()) goto CODE_23CAF7;
        Sta(Ram::Level_Player_SomersaultJumpFlag);
        Sta(0xA6);
        LdaImm(0x00);
        Sta(0x101F);
    CODE_23CAF7:
        Lda(Ram::Level_Player_XSpeed);
        if (!N()) goto CODE_23CAFF;
        SMB3_UnnecessaryInvertARt_Main();
    CODE_23CAFF:
        Lsr();
        Lsr();
        Lsr();
        Lsr();
        Tax();
        Lda(kDATA_21EAFD);
        Sec();
        SbcM(kDATA_21EAFE + x);
        Sta(Ram::Level_Player_YSpeed);
        LdaImm(0x01);
        Sta(0xA6);
        LdaImm(0x00);
        Sta(0x00BE);
        Sta(0x101F);
        Lda(Ram::Global_FilledInPMeterSegments);
        Cmp(0x7F);
        if (!Z()) goto CODE_23CB2A;
        Lda(Ram::Level_Player_FlightTimer);
        if (!Z()) goto CODE_23CB2A;
        LdaImm(0x80);
        Sta(Ram::Level_Player_FlightTimer);
    CODE_23CB2A:
        Lda(0xA6);
        if (!Z()) goto CODE_23CB3F;
        Ldy(Ram::Level_Player_CurrentPowerUp);
        Lda(kDATA_21AF64 + y);
        And(0x01);
        if (!Z()) goto CODE_23CBA6;
        LdaImm(0x00);
        Sta(Ram::Level_Player_FlightTimer);
        goto CODE_23CBA6;
    CODE_23CB3F:
        LdyImm(0x05);  // USA ($07 on PAL)
        Lda(Ram::Level_Player_YSpeed);
        Cmp(0xE0);
        if (!N()) goto CODE_23CB54;
        Lda(0x0579);
        if (!Z()) goto CODE_23CB59;
        Lda(Ram::Global_ControllerHold1);
        if (!N()) goto CODE_23CB54;  // A/B
        LdyImm(0x01);  // USA ($02 on PAL)
        goto CODE_23CB59;  // BNE, always
    CODE_23CB54:
        LdaImm(0x00);
        Sta(0x0579);
    CODE_23CB59:
        Tya();
        Clc();
        AdcM(Ram::Level_Player_YSpeed);
        Sta(Ram::Level_Player_YSpeed);
        Lda(0xBE);
        if (Z()) goto CODE_23CB65;
        DecM(0xBE);
    CODE_23CB65:
        Lda(Ram::Level_Player_InKuriboShoeFlag);
        if (!Z()) goto CODE_23CB7B;
        Ldx(Ram::Level_Player_CurrentPowerUp);
        Lda(kDATA_21AF64 + x);
        And(0x01);
        if (Z()) goto CODE_23CB7B;
        Ldy(0x00);
        if (Z()) goto CODE_23CB7B;
        LdaImm(0x10);
        Sta(0xBE);
    CODE_23CB7B:
        Lda(0xBE);
        if (Z()) goto CODE_23CBA6;
        Lda(Ram::Level_Player_YSpeed);
        Cmp(0xE8);
        if (N()) goto CODE_23CBA6;
        LdyImm(0xE8);
        Lda(Ram::Level_Player_FlightTimer);
        if (Z()) goto CODE_23CB9A;
        Cmp(0x0F);
        if (C()) goto CODE_23CBA4;
        LdyImm(0xF0);
        And(0x08);
        if (!Z()) goto CODE_23CBA4;
        LdyImm(0x00);
        goto CODE_23CBA4;  // BEQ, always
    CODE_23CB9A:
        Lda(Ram::Level_Player_YSpeed);
        if (N()) goto CODE_23CBA6;
        Cmp(0x10);
        if (!C()) goto CODE_23CBA6;
        LdyImm(0x10);
    CODE_23CBA4:
        Sty(Ram::Level_Player_YSpeed);
    CODE_23CBA6:
        Lda(Ram::Level_Player_NumberOfClingingMicroGoombas);
        if (Z()) return;
        Lsr();
        Tay();
        Lda(Ram::Level_Player_YSpeed);
        if (!N()) return;
        CmpM(kDATA_21EB3A + y);
        if (N()) return;
        LdaImm(0x20);
        Sta(Ram::Level_Player_YSpeed);
    };

    // CODE_23CBBB (line 38724): the swim stroke and the water's gravity.
    // USA values throughout (PAL's are $D0, $30, a second INC, $30, $D0, $30, $60).
    auto CODE_23CBBB = [&]() {
        Lda(Ram::Global_ControllerPress1);
        if (!N()) goto CODE_23CBD5;  // A/B
        LdaImm(Def::Define_SMAS_Sound0060_Swim);
        Sta(Ram::Global_SoundCh1);
        Ldy(0xA6);
        if (!Z()) goto CODE_23CBCE;
        LdaImm(0xE0);
        Sta(0xA6);
        goto CODE_23CBD3;  // BNE, always
    CODE_23CBCE:
        Lda(Ram::Level_Player_YSpeed);
        Sec();
        Sbc(0x20);
    CODE_23CBD3:
        Sta(Ram::Level_Player_YSpeed);
    CODE_23CBD5:
        Lda(0xA6);
        if (Z()) return;
        Lda(Ram::Level_Player_YSpeed);
        if (N()) goto CODE_23CBE3;
        Lda(Ram::Global_FrameCounter);
        And(0x02);
        if (!Z()) goto CODE_23CBE5;
    CODE_23CBE3:
        IncM(Ram::Level_Player_YSpeed);
    CODE_23CBE5:
        LdyImm(0x20);
        Lda(Ram::Level_Player_YSpeed);
        if (!N()) goto CODE_23CBFE;
        Ldy(Ram::Level_Player_IsAboveTopOfLevelFlag);
        if (!N()) goto CODE_23CBFC;
        Ldy(0x0082);
        Cpy(0xF8);
        if (C()) goto CODE_23CBFC;
        Clc();
        Adc(0x10);
        Sta(Ram::Level_Player_YSpeed);
    CODE_23CBFC:
        LdyImm(0xE0);
    CODE_23CBFE:
        Clc();
        Adc(0x20);
        Cmp(0x40);
        if (!C()) return;
        Sty(Ram::Level_Player_YSpeed);
    };

    // CODE_23CC08 (line 38796): the swimming poses.
    auto CODE_23CC08 = [&]() {
        Lda(0xA6);
        if (Z()) return;
        Lda(Ram::Global_ControllerPress1);
        if (!N()) goto CODE_23CC23;  // A/B
        Lda(0x0576);
        if (!Z()) goto CODE_23CC20;
    CODE_23CC15:
        LdaImm(0x00);
        Sta(0x0576);
        Sta(0x057F);
        Sta(Ram::Level_Player_WalkingAnimationFrameCounter);
    CODE_23CC20:
        IncM(0x0576);
    CODE_23CC23:
        Lda(0x0576);
        if (!Z()) goto CODE_23CC46;
        Lda(Ram::Level_Player_XSpeed);
        if (!Z()) goto CODE_23CC36;
        Lda(Ram::Global_FrameCounter);
        And(0x30);
        Lsr();
        Lsr();
        Lsr();
        Lsr();
        Sta(0xBA);
    CODE_23CC36:
        Ldy(0xBA);
        Lda(Ram::Level_Player_CurrentPowerUp);
        if (!Z()) goto CODE_23CC40;
        Iny();
        Iny();
        Iny();
        Iny();
    CODE_23CC40:
        Lda(kDATA_21E992 + y);
        Sta(Ram::Level_Player_CurrentPose);
        return;
    CODE_23CC46:
        Lda(0x057F);
        Cmp(0x06);
        if (!C()) goto CODE_23CC54;
        DecM(0x0576);
        if (!Z()) goto CODE_23CC15;
        LdaImm(0x05);
    CODE_23CC54:
        Ldy(Ram::Level_Player_CurrentPowerUp);
        if (!Z()) goto CODE_23CC5B;
        Clc();
        Adc(0x06);
    CODE_23CC5B:
        Tay();
        Lda(kDATA_21E986 + y);
        Sta(Ram::Level_Player_CurrentPose);
    };

    // CODE_23CEC4 (line 39204): the Tanooki statue's sound.
    auto CODE_23CEC4 = [&]() {
        LdaImm(Def::Define_SMAS_Sound0060_CarryItemToGoal);
        Sta(Ram::Global_SoundCh1);
    };

    // CODE_23CE61 (line 39146): the Tanooki statue (down + X/Y). While one
    // lasts it ends its caller too (CODE_23CE93: PLA / PLA / RTS), so the
    // handler's own call sites check Unwound().
    auto CODE_23CE61 = [&]() {
        Lda(Ram::Global_ControllerHold1);
        And(0x04);  // down
        Tay();
        if (Z()) goto CODE_23CE96;
        Bit(Ram::Global_ControllerPress1);
        if (!V()) goto CODE_23CE96;  // X/Y
        Lda(Ram::Level_Player_IsTanookiStatueTimer);
        if (!Z()) goto CODE_23CE96;
        CODE_23CEC4();
        LdaImm(0x20);
        Sta(0x0578);
        LdaImm(0x17);
        Sta(Ram::Level_Player_SmokePuffAnimationTimer);
        return;  // BNE CODE_23CEC3, always
    CODE_23CE80:
        LdaImm(0x3C);
        Sta(Ram::Level_Player_CurrentPose);
        LdaImm(0x00);
        Sta(Ram::Level_Player_XSpeed);
        Lda(0xA6);
        if (Z()) goto CODE_23CE93;
        Lda(Ram::Level_Player_YSpeed);
        Clc();
        Adc(0x07);
        Sta(Ram::Level_Player_YSpeed);
    CODE_23CE93:
        DiscardCallerReturn();
        return;
    CODE_23CE96:
        Lda(Ram::Level_Player_IsTanookiStatueTimer);
        if (Z()) return;
        Cmp(0x01);
        if (Z()) goto CODE_23CEAE;
        Cmp(0x60);
        if (!Z()) goto CODE_23CEA8;
        LdaImm(0x60);
        Sta(Ram::Level_Player_HurtTimer);
    CODE_23CEA8:
        DecM(Ram::Level_Player_IsTanookiStatueTimer);
        Tya();
        if (!Z()) goto CODE_23CE80;
    CODE_23CEAE:
        LdaImm(0x00);
        Sta(Ram::Level_Player_IsTanookiStatueTimer);
        Sta(Ram::Level_Player_HurtTimer);
        CODE_23C467();
        CODE_23CEC4();
        LdaImm(0x17);
        Sta(Ram::Level_Player_SmokePuffAnimationTimer);
        goto CODE_23CE80;  // BNE, always
    };

    // CODE_23CEE6 (line 39232): the tail's flutter and its slow fall.
    auto CODE_23CEE6 = [&]() {
        Lda(Ram::Level_Player_InQuicksandFlag);
        Lsr();
        if (C()) return;
        Lda(0x101F);
        if (!Z()) return;
        Lda(0xA6);
        if (Z()) return;
        Lda(Ram::Level_Player_DuckingFlag);
        if (!Z()) goto CODE_23CF2F;
        Lda(Ram::Global_ControllerPress1);
        if (!N()) goto CODE_23CF0F;  // A/B
        Lda(Ram::Global_SoundCh2);
        Cmp(Def::Define_SMAS_Sound0061_Jump);
        if (Z()) goto CODE_23CF0A;
        LdaImm(Def::Define_SMAS_Sound0063_SpinJump);
        Sta(Ram::Global_SoundCh3);
    CODE_23CF0A:
        LdaImm(0x0A);
        Sta(0x0511);
    CODE_23CF0F:
        Lda(0x0511);
        Lsr();
        Lsr();
        Sta(0x00);
        LdaImm(0x00);
        Ldy(Ram::Level_Player_FlightTimer);
        if (!Z()) goto CODE_23CF1F;
        LdaImm(0x06);
    CODE_23CF1F:
        Ldy(Ram::Level_Player_YSpeed);
        if (N()) goto CODE_23CF26;
        Clc();
        Adc(0x03);
    CODE_23CF26:
        Clc();
        AdcM(0x00);
        Tay();
        Lda(kDATA_21E9BA + y);
        Sta(Ram::Level_Player_CurrentPose);
    CODE_23CF2F:
        Lda(Ram::Level_Player_FlightTimer);
        OraM(0x00BE);
        if (Z()) return;
        LdyImm(0xFF);
        Lda(Ram::Level_Player_XSpeed);
        if (!N()) goto CODE_23CF43;
        LdyImm(0x01);
        SMB3_UnnecessaryInvertARt_Main();
    CODE_23CF43:
        Cmp(0x18);
        if (N()) return;
        Tya();
        Clc();
        AdcM(Ram::Level_Player_XSpeed);
        Sta(Ram::Level_Player_XSpeed);
    };

    // CODE_23CF4E (line 39297): the air pose.
    auto CODE_23CF4E = [&]() {
        Lda(Ram::Level_Player_InQuicksandFlag);
        Lsr();
        if (C()) return;
        Lda(0x101F);
        if (!Z()) return;
        Lda(0xA6);
        if (Z()) return;
        Lda(Ram::Level_Player_DuckingFlag);
        if (!Z()) return;
        LdaImm(0x70);
        Ldy(Ram::Level_Player_FlightTimer);
        if (!Z()) goto CODE_23CF71;
        LdaImm(0x9E);
        Ldy(Ram::Level_Player_YSpeed);
        if (N()) goto CODE_23CF71;
        LdaImm(0x0C);
    CODE_23CF71:
        Sta(Ram::Level_Player_CurrentPose);
    };

    // CODE_23CF74 (line 39316): the tail swipe.
    auto CODE_23CF74 = [&]() {
        Lda(Ram::Global_ControllerHold1);
        And(0x04);  // down
        if (!Z()) return;
        Bit(Ram::Global_ControllerPress1);
        if (!V()) goto CODE_23CF8D;  // X/Y
        Lda(Ram::Level_Player_TailSwipeTimer);
        if (!Z()) goto CODE_23CF8D;
        LdaImm(0x12);
        Sta(Ram::Level_Player_TailSwipeTimer);
        LdaImm(Def::Define_SMAS_Sound0063_SpinJump);
        Sta(Ram::Global_SoundCh3);
    CODE_23CF8D:
        Lda(Ram::Level_Player_TailSwipeTimer);
        if (Z()) return;
        Lsr();
        Lsr();
        Tay();
        Lda(0xA6);
        if (Z()) goto CODE_23CF9E;
        Iny();
        Iny();
        Iny();
        Iny();
        Iny();
    CODE_23CF9E:
        Lda(kDATA_21E99A + y);
        Sta(Ram::Level_Player_CurrentPose);
        Lda(Ram::Level_Player_TailSwipeTimer);
        Cmp(0x0B);
        if (Z()) goto CODE_23CFAE;
        Cmp(0x03);
        if (!Z()) return;
    CODE_23CFAE:
        Lda(0xBD);
        Eor(0x40);
        Sta(0xBD);
    };

    // CODE_23CFB5 (line 39358): the hammer/fireball throw's pose.
    auto CODE_23CFB5 = [&]() {
        Lda(0x0513);
        if (Z()) return;
        Lsr();
        Lsr();
        Ldy(0xA6);
        if (Z()) goto CODE_23CFC3;
        Clc();
        Adc(0x03);
    CODE_23CFC3:
        Tay();
        Lda(kDATA_21E9A8 + y);
        Sta(Ram::Level_Player_CurrentPose);
    };

    // --- DATA_23C816's handlers (lines 38150-38434) ---

    // CODE_23C834 (line 38150): small.
    auto CODE_23C834 = [&]() {
        CODE_23C9D8();
        CODE_23CAB6();
        Lda(Ram::Level_Player_InQuicksandFlag);
        Lsr();
        if (C()) return;
        Lda(0x101F);
        if (!Z()) return;
        Lda(0xA6);
        if (Z()) return;
        LdaImm(0x80);
        Ldy(Ram::Level_Player_FlightTimer);
        if (Z()) goto CODE_23C852;
        LdaImm(0x9C);
    CODE_23C852:
        Sta(Ram::Level_Player_CurrentPose);
    };
    // CODE_23C855 (line 38169): swimming.
    auto CODE_23C855 = [&]() {
        CODE_23CA96();
        CODE_23CBBB();
        CODE_23CC08();
    };
    // CODE_23C85F (line 38177): big.
    auto CODE_23C85F = [&]() {
        CODE_23C9D8();
        CODE_23CAB6();
        CODE_23CF4E();
    };
    // CODE_23C86A (line 38190): fire and hammer.
    auto CODE_23C86A = [&]() {
        CODE_23C9D8();
        CODE_23CAB6();
        CODE_23CF4E();
        CODE_23CFB5();
    };
    // CODE_23C877 (line 38199): swimming with fire or hammers.
    auto CODE_23C877 = [&]() {
        CODE_23CA96();
        CODE_23CBBB();
        CODE_23CC08();
        CODE_23CFB5();
    };
    // CODE_23C884 (line 38208): the raccoon.
    auto CODE_23C884 = [&]() {
        CODE_23C9D8();
        CODE_23CAB6();
        CODE_23CEE6();
        CODE_23CF74();
    };
    // CODE_23C892 (line 38221): the frog on land.
    auto CODE_23C892 = [&]() {
        CODE_23C9D8();
        CODE_23CAB6();
        Lda(Ram::Level_Player_ShowCarryingAnimationFlag);
        if (!Z()) return;
        Lda(0xA6);
        if (Z()) goto CODE_23C8B1;
        Lda(Ram::Level_Player_InQuicksandFlag);
        Lsr();
        if (C()) goto CODE_23C8B1;
        LdaImm(0x00);
        Sta(0x0513);
        LdyImm(0x01);
        goto CODE_23C8CC;
    CODE_23C8B1:
        Lda(0x0513);
        if (!Z()) goto CODE_23C8C8;
        Sta(Ram::Level_Player_XSpeed);
        Lda(Ram::Global_ControllerHold1);
        And(0x03);  // left or right
        if (Z()) goto CODE_23C8C8;
        LdaImm(Def::Define_SMAS_Sound0060_FrogHop);
        Sta(Ram::Global_SoundCh1);
        LdaImm(0x1F);
        Sta(0x0513);
    CODE_23C8C8:
        Lsr();
        Lsr();
        Lsr();
        Tay();
    CODE_23C8CC:
        Lda(kDATA_21E9AE + y);
        Sta(Ram::Level_Player_CurrentPose);
    };
    // CODE_23C8D2 (line 38262): the frog swimming.
    auto CODE_23C8D2 = [&]() {
        LdxImm(0xFF);
        Lda(Ram::Global_ControllerHold1);
        And(0x0C);  // up or down
        if (Z()) goto CODE_23C900;
        Sta(0xA6);
        Lsr();
        Lsr();
        Lsr();
        Tax();
        Lda(kDATA_21EB2D + x);
        if (!N()) goto CODE_23C8EC;
        Ldy(Ram::Level_Player_IsAboveTopOfLevelFlag);
        if (!N()) goto CODE_23C8EC;
        LdaImm(0x00);
    CODE_23C8EC:
        Ldy(Ram::Global_ControllerHold1);
        if (!N()) goto CODE_23C8F1;  // A/B
        Asl();
    CODE_23C8F1:
        Cmp(0xE1);
        if (!C()) goto CODE_23C8FB;
        Ldy(0xA6);
        if (!Z()) goto CODE_23C8FB;
        LdaImm(0xE0);
    CODE_23C8FB:
        Sta(Ram::Level_Player_YSpeed);
        goto CODE_23C90D;
    CODE_23C900:
        Ldy(Ram::Level_Player_YSpeed);
        if (Z()) goto CODE_23C90D;
        Iny();
        Lda(Ram::Level_Player_YSpeed);
        if (N()) goto CODE_23C90B;
        Dey();
        Dey();
    CODE_23C90B:
        Sty(Ram::Level_Player_YSpeed);
    CODE_23C90D:
        Lda(Ram::Global_ControllerHold1);
        And(0x03);  // left or right
        if (Z()) goto CODE_23C923;
        Lsr();
        Tay();
        Lda(kDATA_21EB2D + y);
        Ldy(Ram::Global_ControllerHold1);
        if (!N()) goto CODE_23C91D;  // A/B
        Asl();
    CODE_23C91D:
        Sta(Ram::Level_Player_XSpeed);
        LdxImm(0x02);
        goto CODE_23C93B;  // BNE, always
    CODE_23C923:
        Ldy(Ram::Level_Player_XSpeed);
        if (Z()) goto CODE_23C933;
        Iny();
        Lda(Ram::Level_Player_XSpeed);
        if (N()) goto CODE_23C92E;
        Dey();
        Dey();
    CODE_23C92E:
        Sty(Ram::Level_Player_XSpeed);
        goto CODE_23C93B;
    CODE_23C933:
        Lda(0xA6);
        if (!Z()) goto CODE_23C93B;
        LdaImm(0x2A);
        goto CODE_23C96F;  // BNE, always
    CODE_23C93B:
        Txa();
        if (N()) goto CODE_23C964;
        Lda(Ram::Global_FrameCounter);
        Lsr();
        Lsr();
        LdyImm(0x00);
        Bit(Ram::Global_ControllerHold1);
        if (N()) goto CODE_23C94A;  // A/B
        Lsr();
        Iny();
    CODE_23C94A:
        And(0x07);
        Tay();
        if (!Z()) goto CODE_23C95B;
        Lda(Ram::Global_FrameCounter);
        AndM(kDATA_21EB20 + y);
        if (!Z()) goto CODE_23C95B;
        LdaImm(Def::Define_SMAS_Sound0060_Swim);
        Sta(Ram::Global_SoundCh1);
    CODE_23C95B:
        Lda(kDATA_21EB22 + x);
        Clc();
        AdcM(kDATA_21EB25 + y);
        if (!Z()) goto CODE_23C96F;
    CODE_23C964:
        LdyImm(0x3E);
        Lda(Ram::Global_FrameCounter);
        And(0x08);
        if (Z()) goto CODE_23C96E;
        Iny();
        Iny();
    CODE_23C96E:
        Tya();
    CODE_23C96F:
        Sta(Ram::Level_Player_CurrentPose);
    };
    // CODE_23C972 (line 38372): the Tanooki suit on land (the USA arm
    // inlines CODE_23C884's four calls).
    auto CODE_23C972 = [&]() {
        CODE_23CE61();
        if (Unwound()) return;
        CODE_23C9D8();
        CODE_23CAB6();
        CODE_23CEE6();
        CODE_23CF74();
    };
    // CODE_23C982 (line 38387): the Tanooki suit swimming.
    auto CODE_23C982 = [&]() {
        CODE_23CE61();
        if (Unwound()) return;
        CODE_23CA96();
        CODE_23CBBB();
        CODE_23CC08();
    };
    // CODE_23C98F (line 38396): the Kuribo's shoe.
    auto CODE_23C98F = [&]() {
        CODE_23C9D8();
        CODE_23CAB6();
        Lda(0xA6);
        if (!Z()) goto CODE_23C99C;
        Sta(0x0550);
    CODE_23C99C:
        Lda(0x0550);
        if (!Z()) goto CODE_23C9B4;
        Lda(0xA6);
        if (!Z()) goto CODE_23C9C2;
        Lda(Ram::Global_ControllerHold1);
        And(0x03);  // left or right
        Sta(0x0550);
        if (Z()) goto CODE_23C9C2;
        IncM(0xA6);
        LdyImm(0xE0);
        Sty(Ram::Level_Player_YSpeed);
    CODE_23C9B4:
        Lda(Ram::Global_ControllerPress1);
        if (!N()) goto CODE_23C9C2;  // A/B
        LdaImm(0x00);
        Sta(0x0550);
        Ldy(kDATA_21EAFD);
        Sty(Ram::Level_Player_YSpeed);
    CODE_23C9C2:
        Ldy(Ram::Level_Player_CurrentPowerUp);
        if (Z()) goto CODE_23C9C8;
        LdyImm(0x01);
    CODE_23C9C8:
        Lda(kDATA_21E9A4 + y);
        Sta(Ram::Level_Player_CurrentPose);
        Lda(Ram::Global_FrameCounter);
        And(0x08);
        if (Z()) return;
        IncM(Ram::Level_Player_CurrentPose);
        IncM(Ram::Level_Player_CurrentPose);
    };

    // --- CODE_23C79F itself ---
    Lda(0x0569);
    if (Z()) goto CODE_23C7AC;
    Lda(Ram::Level_Player_XSpeed);
    Clc();
    AdcM(0x0569);
    Sta(Ram::Level_Player_XSpeed);
CODE_23C7AC:
    CODE_23DE53();
    Lda(0x0569);
    if (Z()) goto CODE_23C7BD;
    Lda(Ram::Level_Player_XSpeed);
    Sec();
    SbcM(0x0569);
    Sta(Ram::Level_Player_XSpeed);
CODE_23C7BD:
    LdaImm(0x00);
    Sta(0x0569);
    LdyImm(0x02);
    Lda(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_23C7CD;
    SMB3_UnnecessaryInvertARt_Main();
    Dey();
CODE_23C7CD:
    if (!Z()) goto CODE_23C7D0;
    Tay();
CODE_23C7D0:
    Sta(0x02);
    Sty(0x0573);
    Lda(0xA6);
    if (Z()) goto CODE_23C7E9;
    Lda(Ram::Level_Player_YPosHi);
    if (!N()) goto CODE_23C7E5;
    Lda(Ram::Level_Player_YPosLo);
    if (N()) goto CODE_23C7E5;
    Lda(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_23C7E9;
CODE_23C7E5:
    CODE_23DEA3();
CODE_23C7E9:
    CODE_23CC62();
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_23C7F5;
    LdaImm(0x0E);
    goto CODE_23C7FF;  // BNE, always
CODE_23C7F5:
    Lda(Ram::Level_Player_CurrentPowerUp);
    Ldy(Ram::Level_Player_IsSwimmingFlag);
    if (Z()) goto CODE_23C7FF;
    Clc();
    Adc(0x07);
CODE_23C7FF:
    Phx();
    Asl();
    Tax();
    Phb();
    Phk(0x23);
    Plb();
    Lda(kDATA_23C816 + x);
    Sta(Ram::Global_ScratchRAM00);
    Lda(kDATA_23C816 + 1 + x);
    Sta(Ram::Global_ScratchRAM01);
    const unsigned mode = x >> 1;
    Plb();
    Plx();
    switch (R16(Ram::Global_ScratchRAM00)) {  // JMP ($0000)
        case 0xC834: CODE_23C834(); return;
        case 0xC85F: CODE_23C85F(); return;
        case 0xC86A: CODE_23C86A(); return;
        case 0xC884: CODE_23C884(); return;
        case 0xC892: CODE_23C892(); return;
        case 0xC972: CODE_23C972(); return;
        case 0xC855: CODE_23C855(); return;
        case 0xC877: CODE_23C877(); return;
        case 0xC8D2: CODE_23C8D2(); return;
        case 0xC982: CODE_23C982(); return;
        case 0xC98F: CODE_23C98F(); return;
        default: DispatchOverrun("DATA_23C816", mode);
    }
}

// CODE_23CC62 ($23CC62; line 38856): the walking animation, the facing and
// the debug power-up cycling; falls into CODE_23CCE2.
void LevelEngine::CODE_23CC62() {
    Lda(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_23CC6A;
    SMB3_UnnecessaryInvertARt_Main();
CODE_23CC6A:
    Lsr();
    Lsr();
    Lsr();
    Tay();
    IncM(Ram::Level_Player_WalkingAnimationFrameCounter);
    Lda(Ram::Level_Player_WalkingAnimationFrameCounter);
    CmpM(kDATA_21EAF4 + y);
    if (N()) goto CODE_23CC8D;
    LdaImm(0x00);
    Sta(Ram::Level_Player_WalkingAnimationFrameCounter);
    IncM(0xBA);
    IncM(0x057F);
    Lda(0xBA);
    Cmp(0x04);
    if (N()) goto CODE_23CC8D;
    LdaImm(0x00);
    Sta(0xBA);
CODE_23CC8D:
    Lda(Ram::Global_ControllerHold1);
    And(0x03);  // left or right
    if (!Z()) goto CODE_23CC9B;
    Lda(Ram::Level_Player_XSpeed);
    if (!Z()) goto CODE_23CC9B;
    LdaImm(0x02);
    Sta(0xBA);
CODE_23CC9B:
    Lda(Ram::Level_Player_TailSwipeTimer);
    if (!Z()) goto CODE_23CCB0;
    Lda(Ram::Global_ControllerHold1);
    And(0x03);
    if (Z()) goto CODE_23CCB0;
    LdyImm(0x00);
    And(0x02);  // left
    if (!Z()) goto CODE_23CCAE;
    LdyImm(0x40);
CODE_23CCAE:
    Sty(0xBD);
CODE_23CCB0:
    Lda(Ram::Global_EnableDebugModeFlag);
    Cmp(0x80);
    if (!Z()) { CODE_23CCE2(); return; }
    Lda(Ram::Global_ControllerPress1);
    And(0x20);  // Select
    if (Z()) { CODE_23CCE2(); return; }
    Lda(Ram::Global_ControllerHold1);
    And(0xC0);  // A/B/X/Y
    if (!Z()) goto CODE_23CCDA;
    Lda(Ram::Level_Player_CurrentPowerUp);
    Clc();  // USA (the Japanese builds INC)
    Adc(0x01);
    Sta(0x0578);
    Cmp(0x07);
    if (N()) goto CODE_23CCD1;
    LdaImm(0x00);
CODE_23CCD1:
    Sta(0x0578);
    IncM(0x0578);
    CODE_23CCE2();
    return;
CODE_23CCDA:
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    Eor(0x01);
    Sta(Ram::Level_Player_InKuriboShoeFlag);
    CODE_23CCE2();
}

// CODE_23CCE2 ($23CCE2; line 38928): the walking, skidding (with its dust),
// ducking and sliding poses.
void LevelEngine::CODE_23CCE2() {
    Lda(Ram::Level_Player_CurrentPowerUp);
    Asl();
    Asl();
    OraM(0xBA);
    Tay();
    Lda(kDATA_21E958 + y);
    Sta(Ram::Level_Player_CurrentPose);
    Lda(Ram::Level_Player_IsSwimmingFlag);
    if (!Z()) goto CODE_23CD40;
    Lda(Ram::Level_Player_XSpeed);
    Clc();  // USA (the Japanese builds INC)
    Adc(0x01);
    Cmp(0x03);
    if (!C()) goto CODE_23CD40;
    Lda(0x0573);
    AndM(Ram::Global_ControllerHold1);
    if (Z()) goto CODE_23CD40;
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23CD09;
    LdyImm(0x01);
CODE_23CD09:
    Lda(0xA6);
    if (!Z()) goto CODE_23CD40;
    Lda(kDATA_21E984 + y);
    Sta(Ram::Level_Player_CurrentPose);
    Lda(0x7FC522);
    OraM(0x7FC523);
    if (!Z()) goto CODE_23CD40;
    LdaImm(0x10);
    Sta(0x7FC522);
    Lda(Ram::Level_Player_XPosLo);
    Sta(0x7FC524);
    Lda(0x43);
    Sta(0x7FC526);
    Lda(Ram::Level_Player_YPosLo);
    Sta(0x7FC528);
    Lda(Ram::Level_Player_YPosHi);
    Sta(0x7FC52A);
    Lda(0xBD);
    Sta(0x7FC52C);
CODE_23CD40:
    Lda(Ram::Level_Player_DuckingFlag);
    if (Z()) goto CODE_23CD52;
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Lda(kDATA_21AF64 + y);
    And(0x01);
    Tay();
    Lda(kDATA_21E9A6 + y);
    Sta(Ram::Level_Player_CurrentPose);
CODE_23CD52:
    Lda(Ram::Level_Player_SlidingXSpeed);
    if (Z()) { CODE_23CD70(); return; }
    Lda(0xA6);
    if (!Z()) goto CODE_23CD61;
    Lda(Ram::Global_ControllerHold1);
    And(0x0B);  // left, right or up
    if (Z()) { CODE_23CD66(); return; }
CODE_23CD61:
    LdaImm(0x00);
    Sta(Ram::Level_Player_SlidingXSpeed);
    CODE_23CD66();
}

// CODE_23CD66 ($23CD66; line 38993): the sliding pose.
void LevelEngine::CODE_23CD66() {
    LdaImm(0x62);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_23CD6E;
    LdaImm(0x66);
CODE_23CD6E:
    Sta(Ram::Level_Player_CurrentPose);
    CODE_23CD70();
}

// CODE_23CD70 ($23CD70; line 39000): RTS.
void LevelEngine::CODE_23CD70() {}

// CODE_23CD71 ($23CD71; line 39005): the pose overrides -- running,
// somersault, carrying, turning with a shell, kicking, spinning and frozen
// controls.
void LevelEngine::CODE_23CD71() {
    Lda(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_23CD79;
    SMB3_UnnecessaryInvertARt_Main();
CODE_23CD79:
    Cmp(0x37);
    if (!C()) goto CODE_23CD9F;
    Lda(Ram::Level_Player_FlightTimer);
    if (!Z()) goto CODE_23CD9F;
    Lda(Ram::Level_Player_DuckingFlag);
    OraM(Ram::Level_Player_InKuriboShoeFlag);
    OraM(Ram::Level_Player_IsClimbingFlag);
    OraM(Ram::Level_Player_SlidingXSpeed);
    if (!Z()) goto CODE_23CD9F;
    Ldy(0xBA);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_23CD9A;
    Iny();
    Iny();
    Iny();
    Iny();
CODE_23CD9A:
    Lda(kDATA_21E9B2 + y);
    Sta(Ram::Level_Player_CurrentPose);
CODE_23CD9F:
    Lda(Ram::Level_Player_SomersaultJumpFlag);
    if (Z()) goto CODE_23CDBF;
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Pha();
    And(0x07);
    Tay();
    Lda(kDATA_21EB14 + y);
    Ldy(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_23CDB4;
    Eor(0x40);
CODE_23CDB4:
    Sta(0xBD);
    Pla();
    And(0x03);
    Asl();
    Clc();
    Adc(0x34);
    Sta(Ram::Level_Player_CurrentPose);
CODE_23CDBF:
    Lda(Ram::Level_Player_ShowCarryingAnimationFlag);
    if (Z()) goto CODE_23CDDE;
    Ldy(0xBA);
    Lda(0xA6);
    if (Z()) goto CODE_23CDD1;
    LdyImm(0x00);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_23CDD1;
    Iny();
CODE_23CDD1:
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_23CDD9;
    Iny();
    Iny();
    Iny();
    Iny();
CODE_23CDD9:
    Lda(kDATA_21E9C6 + y);
    Sta(Ram::Level_Player_CurrentPose);
CODE_23CDDE:
    Lda(Ram::Level_Player_EnterVerticalPipeAnimationTimer);
    if (!Z()) goto CODE_23CDF4;
    Lda(Ram::Level_Player_ShowCarryingAnimationFlag);
    if (Z()) goto CODE_23CE01;
    Lda(0xBD);
    CmpM(0x056C);
    if (Z()) goto CODE_23CE01;
    LdaImm(0x07);
    Sta(Ram::Level_Player_EnterVerticalPipeAnimationTimer);
CODE_23CDF4:
    DecM(Ram::Level_Player_EnterVerticalPipeAnimationTimer);
    LdaImm(0x0A);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_23CDFF;
    LdaImm(0x64);
CODE_23CDFF:
    Sta(Ram::Level_Player_CurrentPose);
CODE_23CE01:
    Lda(Ram::Level_Player_KickAnimationTimer);
    if (Z()) goto CODE_23CE18;
    LdaImm(0x00);
    Sta(Ram::Level_Player_TailSwipeTimer);
    LdyImm(0x84);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23CE13;
    LdyImm(0x5A);
CODE_23CE13:
    Sty(Ram::Level_Player_CurrentPose);
    DecM(Ram::Level_Player_KickAnimationTimer);
CODE_23CE18:
    Lda(Ram::Level_Player_SpinningTimer);
    if (Z()) goto CODE_23CE54;
    DecM(Ram::Level_Player_SpinningTimer);
    LdyImm(0x00);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23CE3A;
    Cmp(0x04);
    if (!Z()) goto CODE_23CE2E;
    LdyImm(0x0C);
    goto CODE_23CE3A;
CODE_23CE2E:
    LdyImm(0x04);
    Tax();
    Lda(kDATA_21AF64 + x);
    And(0x01);
    if (Z()) goto CODE_23CE3A;
    LdyImm(0x08);
CODE_23CE3A:
    Sty(0x00);
    Lda(Ram::Global_FrameCounter);
    And(0x0C);
    Lsr();
    Lsr();
    Pha();
    Lsr();
    Tay();
    Lda(kDATA_21EB40 + y);
    Sta(0xBD);
    Pla();
    Clc();
    AdcM(0x00);
    Tay();
    Lda(kDATA_21E9CE + y);
    Sta(Ram::Level_Player_CurrentPose);
CODE_23CE54:
    Lda(Ram::Level_Player_DisableControlsTimer);
    if (Z()) return;
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Lda(kDATA_21E9EC + y);
    Sta(Ram::Level_Player_CurrentPose);
}

// CODE_23CECA ($23CECA; line 39211): the climbing pose.
void LevelEngine::CODE_23CECA() {
    Lda(Ram::Level_Player_IsClimbingFlag);
    if (Z()) return;
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Lda(kDATA_21E9DE + y);
    Sta(Ram::Level_Player_CurrentPose);
    Lda(Ram::Global_ControllerHold1);
    And(0x0C);  // up or down
    if (Z()) return;
    Lda(Ram::Global_FrameCounter);
    And(0x08);
    Asl();
    Asl();
    Asl();
    Sta(0xBD);
}

// CODE_23CFCA ($23CFCA; line 39376): the horizontal scroll (a vertical
// level's is CODE_23D1FC); falls into CODE_23D093.
void LevelEngine::CODE_23CFCA() {
    if (guestPlayer) return; // not in the cartridge: the host's camera (GuestPlayer.cpp)
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_23CFD2;
    CODE_23D1FC();
    return;
CODE_23CFD2:
    Lda(Ram::Level_DisableScrollingFlag);
    if (Z()) goto CODE_23CFDA;
    CODE_23D093();
    return;
CODE_23CFDA:
    Ldy(0x05FC);
    if (Z()) goto CODE_23D00A;
    if (N()) goto CODE_23D00A;
    Lda(Ram::Level_AutoscrollLayerXPosLo);
    Pha();
    Sec();
    SbcM(0x0210);
    Sta(0x0781);
    Pla();
    Sta(0x0210);
    Sta(0x0212);
    Lda(Ram::Level_AutoscrollLayerXPosHi);
    Sta(0x12);
    Sta(0x0211);
    Lsr();
    Sta(0x0213);
    RorM(0x0212);
    Lda(0x1A07);
    Sta(0x25);
    CODE_23D0FA();
    return;
CODE_23D00A:
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(0x0210);
    if (!N()) goto CODE_23D052;
    Lda(0x12);
    Sta(0x00);
    LdaImm(0x80);
    Clc();
    AdcM(0x0210);
    Sta(0x01);
    if (!C()) goto CODE_23D022;
    IncM(0x00);
CODE_23D022:
    Lda(0x43);
    CmpM(0x00);
    if (N()) { CODE_23D093(); return; }
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(0x01);
    if (Z()) { CODE_23D093(); return; }
    if (N()) { CODE_23D093(); return; }
    Sta(0x0781);
    Clc();
    AdcM(0x0210);
    Sta(0x0210);
    if (!C()) goto CODE_23D042;
    IncM(0x12);
    IncM(0x0211);
CODE_23D042:
    Stz(0x25);
    Lda(0x12);
    CmpM(Ram::Level_ScreensInLvl);
    if (N()) { CODE_23D093(); return; }
    Stz(0x0210);
    Stz(0x0781);
    CODE_23D093();
    return;
CODE_23D052:
    Lda(0x12);
    Sta(0x00);
    LdaImm(0x70);
    Clc();
    AdcM(0x0210);
    Sta(0x01);
    if (!C()) goto CODE_23D062;
    IncM(0x00);
CODE_23D062:
    Lda(0x00);
    CmpM(0x43);
    if (N()) { CODE_23D093(); return; }
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(0x01);
    if (!N()) { CODE_23D093(); return; }
    Sta(0x0781);
    Clc();
    AdcM(0x0210);
    Sta(0x0210);
    if (C()) goto CODE_23D080;
    DecM(0x12);
    DecM(0x0211);
CODE_23D080:
    LdaImm(0x01);
    Sta(0x25);
    Lda(0x12);
    if (!N()) { CODE_23D093(); return; }
    Stz(0x12);
    Stz(0x0210);
    Stz(0x0211);
    Stz(0x0781);
    CODE_23D093();
}

} // namespace Games::SMB3
