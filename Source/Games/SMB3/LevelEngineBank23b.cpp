// The level engine's routines, $23D093-$23DF67 (M4; see LevelEngine.h):
// the scroll's tail end, the player's tile collision (the four probes, the
// walls, ceiling and floor, slopes, bumped blocks and their rewards), the
// special tiles (pipes, conveyors, spikes, ice, quicksand, the Toad chests),
// the pipe entry, the speed-to-position steps, the door stripe and the
// controller-type merge.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region sits at its names, except
// the table the listing calls DATA_23DD63 (at $23D663). The bank-$21 tables
// are at their names too. Every build conditional here takes its `else`
// arm (the `if` arms are the PAL and Japanese builds').
//
// CODE_23D61C dispatches through `JMP ($0000)` into twelve handlers that are
// not in LevelEngineRoutines.inc; they are written inline there.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_21AD5B = 0x21AD5B;
constexpr uint32_t kDATA_21AD80 = 0x21AD80;  // the two slope-table pointers ($52)
constexpr uint32_t kDATA_21AD82 = 0x21AD82;
constexpr uint32_t kDATA_21AF48 = 0x21AF48;
constexpr uint32_t kDATA_21AF56 = 0x21AF56;
constexpr uint32_t kDATA_21AF64 = 0x21AF64;
constexpr uint32_t kDATA_21CEED = 0x21CEED;  // a vertical level's last scroll position per screen count (high, low)
constexpr uint32_t kDATA_21CEFD = 0x21CEFD;
constexpr uint32_t kDATA_21E980 = 0x21E980;  // the pipe poses
constexpr uint32_t kDATA_21EB42 = 0x21EB42;  // CODE_23D3BB's probe offsets (Y, X)
constexpr uint32_t kDATA_21EB82 = 0x21EB82;  // CODE_23DADA's probe offsets (Y, X)
constexpr uint32_t kDATA_21EBA6 = 0x21EBA6;
constexpr uint32_t kDATA_21EBA8 = 0x21EBA8;
constexpr uint32_t kDATA_21EBAC = 0x21EBAC;
constexpr uint32_t kDATA_21EBAE = 0x21EBAE;
constexpr uint32_t kDATA_21EBC3 = 0x21EBC3;  // a bumped tile's reward (CODE_23D61C's index)
constexpr uint32_t kDATA_21EBE3 = 0x21EBE3;
constexpr uint32_t kDATA_21EC03 = 0x21EC03;
constexpr uint32_t kDATA_21EC0B = 0x21EC0B;
constexpr uint32_t kDATA_21EC13 = 0x21EC13;
constexpr uint32_t kDATA_21EC1B = 0x21EC1B;
constexpr uint32_t kDATA_21EC23 = 0x21EC23;
constexpr uint32_t kDATA_21EC28 = 0x21EC28;  // the tail swipe's probe offsets (Y, X)
constexpr uint32_t kDATA_21EC2C = 0x21EC2C;
constexpr uint32_t kDATA_21EC2E = 0x21EC2E;
constexpr uint32_t kDATA_21EC30 = 0x21EC30;
constexpr uint32_t kDATA_21EC32 = 0x21EC32;
constexpr uint32_t kDATA_21EC40 = 0x21EC40;
constexpr uint32_t kDATA_21EC43 = 0x21EC43;  // the pad bits a pipe's direction needs
constexpr uint32_t kDATA_21EC47 = 0x21EC47;
constexpr uint32_t kDATA_21EC4B = 0x21EC4B;
constexpr uint32_t kDATA_21EC4D = 0x21EC4D;
constexpr uint32_t kDATA_21EC4F = 0x21EC4F;  // the pipe entry's X/Y offsets per kind
constexpr uint32_t kDATA_23DD63 = 0x23D663;  // CODE_23D61C's handlers (the listing's name; it sits at $23D663)
constexpr uint32_t kDATA_23DF47 = 0x23DF47;  // the open door's four stripe rows
constexpr uint32_t kSMB3_SpikeMap16TilePerTileset = 0x21AF3A;  // the spike tile per tileset

} // namespace

// CODE_23D093 ($23D093; line 39479): the rest of the horizontal scroll -- the
// Layer 3 BG $0B's offset, $0212, then clamps the player's on-screen X to
// $10-$E8.
void LevelEngine::CODE_23D093() {
    Lda(Ram::Level_Layer3BGFromHeader);
    Cmp(0x0B);
    if (!Z()) goto CODE_23D0B0;
    LdyImm(0x00);
    Lda(0x0781);
    if (!N()) goto CODE_23D0A2;
    Dey();
CODE_23D0A2:
    Clc();
    AdcM(0x0353);
    Sta(0x0353);
    Tya();
    AdcM(0x0354);
    Sta(0x0354);
CODE_23D0B0:
    Rep(0x20);
    Lda(0x0210);
    Lsr();
    Sta(0x0212);
    Sep(0x20);
    Lda(Ram::Level_Player_GoalWalkAnimationTimer);
    if (!Z()) { CODE_23D0FA(); return; }
    Lda(Ram::Level_Player_OnScreenXPos);
    Ldy(Ram::Level_Player_XSpeed);
    if (N()) goto CODE_23D0CF;
    Cmp(0xE8);
    if (!C()) { CODE_23D0FA(); return; }
    LdaImm(0xE8);
    CODE_23D0D5(); return;
CODE_23D0CF:
    Cmp(0x11);
    if (C()) { CODE_23D0FA(); return; }
    LdaImm(0x10);
    CODE_23D0D5();
}

// CODE_23D0D5 ($23D0D5; line 39514): sets the player's on-screen X and moves
// his level X by the same amount.
void LevelEngine::CODE_23D0D5() {
    Sta(Ram::Level_Player_OnScreenXPos);
    LdyImm(0x00);
    Sec();
    SbcM(Ram::Level_Player_XPosLo);
    if (!N()) goto CODE_23D0E0;
    LdyImm(0xFF);
CODE_23D0E0:
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_Player_XPosLo);
    if (!C()) goto CODE_23D0E8;
    Iny();
CODE_23D0E8:
    Tya();
    Clc();
    AdcM(0x43);
    Sta(0x43);
    Lda(Ram::Level_Player_XSpeed);
    Php();
    And(0x0F);
    Plp();
    if (!N()) goto CODE_23D0F8;
    Ora(0xF0);
CODE_23D0F8:
    Sta(Ram::Level_Player_XSpeed);
    CODE_23D0FA();
}

// CODE_23D0FA ($23D0FA; line 39540): the vertical scroll, by the header's
// setting.
void LevelEngine::CODE_23D0FA() {
    Lda(Ram::Level_Layer1VerticalScrollSetting);
    if (Z()) goto CODE_23D109;
    Cmp(0x01);
    if (!Z()) goto CODE_23D106;
    CODE_23D18A(); return;
CODE_23D106:
    CODE_23D1EF(); return;
CODE_23D109:
    Lda(0x05FC);
    if (Z()) { CODE_23D177(); return; }
    CODE_23D10E();
}

// CODE_23D10E ($23D10E; line 39553): the vertical scroll following the
// autoscroll layer.
void LevelEngine::CODE_23D10E() {
    Lda(Ram::Level_AutoscrollLayerYPosLo);
    Pha();
    Sec();
    SbcM(0x0216);
    Sta(0x0780);
    Pla();
    Sta(0x0216);
    Sta(0x0543);
    Lda(0x0350);
    Cmp(0x01);
    if (Z()) goto CODE_23D136;
    Cmp(0x02);
    if (Z()) goto CODE_23D15A;
    Cmp(0x23);
    if (Z()) goto CODE_23D15A;
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x05);
    if (!Z()) goto CODE_23D15A;
CODE_23D136:
    Rep(0x20);
    Lda(0x0216);
    Lsr();
    Lsr();
    Sta(0x0218);
    Lda(0x0216);
    Sec();
    SbcM(0x0218);
    Sta(0x0218);
    Lda(0x034F);
    And(0x00FF);
    if (Z()) goto CODE_23D158;
    Lda(0x0216);
    Sta(0x0218);
CODE_23D158:
    Sep(0x20);
CODE_23D15A:
    Lda(0xA6);
    if (Z()) goto CODE_23D176;
    Lda(Ram::Level_Player_IsClimbingFlag);
    OraM(0x05FE);
    if (!Z()) goto CODE_23D176;
    Lda(0x0780);
    if (!N()) goto CODE_23D16D;
    DecM(Ram::Level_Player_YPosHi);
CODE_23D16D:
    Clc();
    AdcM(Ram::Level_Player_YPosLo);
    Sta(Ram::Level_Player_YPosLo);
    if (!C()) goto CODE_23D176;
    IncM(Ram::Level_Player_YPosHi);
CODE_23D176:
    return;
}

// CODE_23D177 ($23D177; line 39607).
void LevelEngine::CODE_23D177() {
    Lda(0x0216);
    Cmp(0xEF);
    if (!Z()) { CODE_23D18A(); return; }
    Lda(Ram::Level_Player_FlightTimer);
    OraM(Ram::Level_Player_IsClimbingFlag);
    Php();
    LdaImm(0xEF);
    Plp();
    if (Z()) { CODE_23D1F2(); return; }
    CODE_23D18A();
}

// CODE_23D18A ($23D18A; line 39617): the vertical scroll following the
// player.
void LevelEngine::CODE_23D18A() {
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(0x0543);
    Sta(0x00);
    Lda(Ram::Level_Player_YPosHi);
    SbcM(0x0542);
    if (N()) goto CODE_23D1A4;
    Lda(0x00);
    Sec();
    Sbc(0x30);
    if (C()) goto CODE_23D1B7;
    Cmp(0xFD);
    if (C()) goto CODE_23D1A6;
CODE_23D1A4:
    LdaImm(0xFD);
CODE_23D1A6:
    Sta(0x0780);
    Clc();
    AdcM(0x0216);
    if (C()) goto CODE_23D1B4;
    LdaImm(0x00);
    Sta(0x0780);
CODE_23D1B4:
    CODE_23D1D2(); return;
CODE_23D1B7:
    Lda(0x00);
    Sec();
    Sbc(0x79);
    if (!C()) { CODE_23D1EF(); return; }
    Sta(0x0780);
    Clc();
    AdcM(0x0216);
    if (C()) goto CODE_23D1CB;
    Cmp(0xEF);
    if (!C()) { CODE_23D1D2(); return; }
CODE_23D1CB:
    LdaImm(0x00);
    Sta(0x0780);
    LdaImm(0xEF);
    CODE_23D1D2();
}

// CODE_23D1D2 ($23D1D2; line 39666): stores the vertical scroll and its Layer
// 2 parallax ($0218).
void LevelEngine::CODE_23D1D2() {
    Sta(0x0216);
    Lsr();
    Lsr();
    Sta(0x0218);
    Lda(0x0216);
    Sec();
    SbcM(0x0218);
    Sta(0x0218);
    Lda(0x034F);
    if (Z()) { CODE_23D1EF(); return; }
    Lda(0x0216);
    Sta(0x0218);
    CODE_23D1EF();
}

// CODE_23D1EF ($23D1EF; line 39679).
void LevelEngine::CODE_23D1EF() {
    Lda(0x0216);
    CODE_23D1F2();
}

// CODE_23D1F2 ($23D1F2; line 39681).
void LevelEngine::CODE_23D1F2() {
    Sta(0x0543);
    Lda(0x0217);
    Sta(0x0542);
}

// CODE_23D1FC ($23D1FC; line 39687): a vertical level's scroll.
void LevelEngine::CODE_23D1FC() {
    LdaImm(0x00);
    Sta(0x43);
    Ldy(Ram::Level_ScreensInLvl);
    Lda(kDATA_21CEED + y);
    Sta(0x00);
    Lda(kDATA_21CEFD + y);
    Sta(0x01);
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(0x0543);
    Tay();
    Lda(Ram::Level_Player_YPosHi);
    SbcM(0x0542);
    if (Z()) goto CODE_23D21D;
    CODE_23D2B5(); return;
CODE_23D21D:
    Tya();
    Sec();
    Sbc(0x30);
    if (C()) goto CODE_23D24D;
    DecM(0x0542);
    Cmp(0xFD);
    if (C()) goto CODE_23D22C;
    LdaImm(0xFD);
CODE_23D22C:
    Sta(0x0780);
    Clc();
    AdcM(0x0543);
    Sta(0x0543);
    LdaImm(0x00);
    Sta(0x25);
    AdcM(0x0542);
    if (!N()) goto CODE_23D247;
    LdaImm(0x00);
    Sta(0x0543);
    Sta(0x0780);
CODE_23D247:
    Sta(0x0542);
    CODE_23D28C(); return;
CODE_23D24D:
    Tya();
    Sbc(0x58);
    if (!C()) { CODE_23D2B5(); return; }
    Cmp(0x04);
    if (!C()) goto CODE_23D258;
    LdaImm(0x04);
CODE_23D258:
    Sta(0x0780);
    Clc();
    AdcM(0x0543);
    Sta(0x0543);
    LdaImm(0x00);
    AdcM(0x0542);
    Sta(0x0542);
    CmpM(0x00);
    Php();
    LdaImm(0x01);
    Sta(0x25);
    Plp();
    if (!C()) { CODE_23D28C(); return; }
    if (!Z()) goto CODE_23D27D;
    Lda(0x0543);
    CmpM(0x01);
    if (!C()) { CODE_23D28C(); return; }
CODE_23D27D:
    Lda(0x00);
    Sta(0x0542);
    Lda(0x01);
    Sta(0x0543);
    LdaImm(0x00);
    Sta(0x0780);
    CODE_23D28C();
}

// CODE_23D28C ($23D28C; line 39777).
void LevelEngine::CODE_23D28C() {
    Rep(0x20);
    Lda(0x0542);
    Xba();
    Sta(0x0216);
    Lsr();
    Lsr();
    Sta(0x0218);
    Lda(0x0216);
    Sec();
    SbcM(0x0218);
    Sta(0x0218);
    Sep(0x20);
    Lda(0x0542);
    Sta(0x13);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) { CODE_23D2B5(); return; }
    LdaImm(0x0F);
    Sta(Ram::Global_ScreenDisplayRegisterMirror);
    CODE_23D2B5();
}

// CODE_23D2B5 ($23D2B5; line 39796).
void LevelEngine::CODE_23D2B5() {}  // RTS/RTL

// CODE_23D2B6 ($23D2B6; line 39801): reads the Map16 tile at the player's
// position + ($0A, $09) through CODE_209FA5 (a vertical level's through
// CODE_209F2E), the tile's position left in $0C-$0F.
void LevelEngine::CODE_23D2B6() {
    Stz(0x1CEF);
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) goto CODE_23D331;
    Lda(0x058B);
    if (Z()) goto CODE_23D2E4;
    Lda(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (!Z()) goto CODE_23D2E4;
    Lda(Ram::Level_Player_YPosLo);
    Clc();
    AdcM(0x09);
    Sec();
    SbcM(0x0543);
    Cmp(0xA0);
    if (!C()) goto CODE_23D2E4;
    Sbc(0x10);
    And(0xF0);
    Sta(0x0D);
    LdaImm(0x01);
    Sta(0x0C);
    Sta(0x1CEF);
    if (!Z()) goto CODE_23D2F3;
CODE_23D2E4:
    Lda(Ram::Level_Player_YPosHi);
    Sta(0x0C);
    Lda(0x09);
    Clc();
    AdcM(Ram::Level_Player_YPosLo);
    Sta(0x0D);
    if (!C()) goto CODE_23D2F3;
    IncM(0x0C);
CODE_23D2F3:
    Lda(0x0C);
    if (Z()) goto CODE_23D306;
    Cmp(0x01);
    if (!Z()) goto CODE_23D301;
    Lda(0x0D);
    Cmp(0xB0);
    if (!C()) goto CODE_23D306;
CODE_23D301:
    LdaImm(0x00);
    Sta(0xB4);
    return;
CODE_23D306:
    Lda(0x43);
    Sta(0x0E);
    Lda(0x0A);
    if (!N()) goto CODE_23D310;
    DecM(0x0E);
CODE_23D310:
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    AdcM(0x0A);
    Sta(0x0F);
    if (!C()) goto CODE_23D31B;
    IncM(0x0E);
CODE_23D31B:
    Sty(0x09);
    Stx(0x0A);
    CODE_209FA5();
    Ldx(0x0A);
    Ldy(0x0571);
    if (!Z()) goto CODE_23D32E;
    SMB3_ModifyMap16IDForPSwitchAffectedBlocks_Main();
CODE_23D32E:
    Ldy(0x09);
    return;
CODE_23D331:
    Lda(Ram::Level_Player_YPosHi);
    Sta(0x0C);
    Lda(0x09);
    Clc();
    AdcM(Ram::Level_Player_YPosLo);
    Sta(0x0D);
    if (!C()) goto CODE_23D340;
    IncM(0x0C);
CODE_23D340:
    Lda(0x0C);
    if (!N()) goto CODE_23D347;
    LdaImm(0x00);
    return;
CODE_23D347:
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    AdcM(0x0A);
    Sta(0x0F);
    Sty(0x09);
    CODE_209F2E();
    Ldy(0x0571);
    if (!Z()) goto CODE_23D35D;
    SMB3_ModifyMap16IDForPSwitchAffectedBlocks_Main();
CODE_23D35D:
    LdyImm(0x00);
    Sty(0x0E);
    Ldy(0x09);
}

// CODE_23D364 ($23D364; line 39903): the player's tile collision.
void LevelEngine::CODE_23D364() {
    LdaImm(0x00);
    Sta(Ram::Level_Player_HitCeilingFlag);
    Lda(0x0571);
    if (Z()) goto CODE_23D36F;
    return;
CODE_23D36F:
    Lda(kDATA_21AD82);
    Sta(0x52);
    Lda(kDATA_21AD82 + 1);
    Sta(0x53);
    Lda(0x0563);
    if (Z()) goto CODE_23D396;
    Lda(Ram::Global_TilesetFromHeader);
    Cmp(0x03);
    if (Z()) goto CODE_23D393;
    Cmp(0x0E);
    if (Z()) goto CODE_23D393;
    Lda(kDATA_21AD80);
    Sta(0x52);
    Lda(kDATA_21AD80 + 1);
    Sta(0x53);
CODE_23D393:
    CODE_23D896(); return;
CODE_23D396:
    LdyImm(0x26);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23D3A3;
    Lda(Ram::Level_Player_DuckingFlag);
    if (!Z()) goto CODE_23D3A3;
    LdyImm(0x06);
CODE_23D3A3:
    LdxImm(0x03);
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_23D3AE;
    Tya();
    Clc();
    Adc(0x10);
    Tay();
CODE_23D3AE:
    Lda(Ram::Level_Player_XPosLo);
    And(0x0F);
    Cmp(0x08);
    if (N()) { CODE_23D3BB(); return; }
    Tya();
    Clc();
    Adc(0x08);
    Tay();
    CODE_23D3BB();
}

// CODE_23D3BB ($23D3BB; line 39957): the collision's probe loop (four
// points), then the walls, the ceiling and the floor.
void LevelEngine::CODE_23D3BB() {
CODE_23D3BB:
    Tya();
    Pha();
    Lda(kDATA_21EB42 + y);
    Sta(0x09);
    Lda(kDATA_21EB42 + 1 + y);
    Sta(0x0A);
    CODE_23D2B6();
    Sta(0x0603 + x);
    Pha();
    And(0xC0);
    Asl();
    Rol();
    Rol();
    Sta(0x0608 + x);
    Pla();
    if (!proxyProbeOnly_) CODE_23D4C9(); // (not in the cartridge: off for a guest player's proxy, ProxyHook)
    Pla();
    Tay();
    Dey();
    Dey();
    Dex();
    if (N()) goto CODE_23D3E5;
    goto CODE_23D3BB;
CODE_23D3E5:
    LdyImm(0x02);
    CODE_23D4B4();
    if (!C()) goto CODE_23D42D;
    Lda(Ram::Level_Player_BigInSmallSpaceFlag);
    if (!Z()) goto CODE_23D42D;
    IncM(Ram::Level_Player_WalkingAnimationFrameCounter);
    LdyImm(0x01);
    LdxImm(0x00);
    Lda(Ram::Level_Player_XPosLo);
    And(0x0F);
    Cmp(0x08);
    if (!N()) goto CODE_23D403;
    LdyImm(0xFF);
    Inx();
CODE_23D403:
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_23D409;
    Inx();
    Inx();
CODE_23D409:
    Lda(kDATA_21EBA8 + x);
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    And(0x0F);
    if (Z()) goto CODE_23D42D;
    Tya();
    if (!N()) goto CODE_23D418;
    DecM(0x43);
CODE_23D418:
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_Player_XPosLo);
    if (!C()) goto CODE_23D421;
    IncM(0x43);
CODE_23D421:
    Iny();
    Lda(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_23D428;
    Dey();
    Dey();
CODE_23D428:
    Tya();
    if (!Z()) goto CODE_23D42D;
    Sta(Ram::Level_Player_XSpeed);
CODE_23D42D:
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_23D453;
    Lda(0xA6);
    if (Z()) goto CODE_23D453;
    LdyImm(0x00);
    CODE_23D4B4();
    if (!C()) goto CODE_23D452;
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
    Iny();
    Sty(Ram::Level_Player_HitCeilingFlag);
    Lda(Ram::Level_AutoscrollLayerYSpeed);
    SMB3_UnnecessaryInvertARt_Main();
    if (!N()) goto CODE_23D450;
    LdaImm(0x01);
CODE_23D450:
    Sta(Ram::Level_Player_YSpeed);
CODE_23D452:
    return;
CODE_23D453:
    Ldx(0x0609);
    Lda(0x0604);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + x);
    if (C()) goto CODE_23D476;
    Ldx(0x0608);
    Lda(0x0603);
    CmpM(Ram::Global_Map16FloorTileAttributeTable + x);
    if (C()) goto CODE_23D476;
    Lda(0xA6);
    if (!Z()) { CODE_23D4B3(); return; }
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(0x01);
    Sta(0xA6);
    CODE_23D4B3(); return;
CODE_23D476:
    Lda(0x1CEF);
    if (Z()) goto CODE_23D494;
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(0x0543);
    And(0xF0);
    Clc();
    Adc(0x01);
    Clc();
    AdcM(0x0543);
    Sta(Ram::Level_Player_YPosLo);
    LdaImm(0x00);
    Adc(0x00);
    Sta(Ram::Level_Player_YPosHi);
    if (!N()) goto CODE_23D4AA;
CODE_23D494:
    Lda(Ram::Level_Player_YPosLo);
    And(0x0F);
    Cmp(0x06);
    if (C()) { CODE_23D4B3(); return; }
    Lda(Ram::Level_Player_YPosLo);
    And(0x0F);
    if (Z()) goto CODE_23D4AA;
    Cmp(0x01);
    if (Z()) goto CODE_23D4A8;
    DecM(Ram::Level_Player_YPosLo);
CODE_23D4A8:
    DecM(Ram::Level_Player_YPosLo);
CODE_23D4AA:
    LdaImm(0x00);
    Sta(0xA6);
    Sta(Ram::Level_Player_YSpeed);
    Sta(Ram::Level_ConsecutiveEnemiesStompedCounter);
    CODE_23D4B3();
}

// CODE_23D4B3 ($23D4B3; line 40106).
void LevelEngine::CODE_23D4B3() {}  // RTS/RTL

// CODE_23D4B4 ($23D4B4; line 40109): carry set when either of the two probes
// at Y is solid as a wall.
void LevelEngine::CODE_23D4B4() {
    Ldx(0x0609 + y);
    Lda(0x0604 + y);
    CmpM(Ram::Global_Map16WallTileAttributeTable + x);
    if (C()) goto CODE_23D4C8;
    Ldx(0x0608 + y);
    Lda(0x0603 + y);
    CmpM(Ram::Global_Map16WallTileAttributeTable + x);
CODE_23D4C8:
    return;
}

// CODE_23D4C9 ($23D4C9; line 40120): what the player touched at probe X: a
// throw block picked up, a coin, the P-switch, or a bumped block.
void LevelEngine::CODE_23D4C9() {
    Tya();
    Pha();
    Ldy(Ram::Level_Player_InKuriboShoeFlag);
    if (!Z()) goto CODE_23D4FC;
    LdaImm(0x32);
    CmpM(0x0603 + x);
    if (!Z()) goto CODE_23D4FC;
    Bit(Ram::Global_ControllerPress1);
    if (!V()) goto CODE_23D4FC;
    Cpx(0x03);
    if (Z()) goto CODE_23D4FC;
    Lda(0x0564);
    if (!Z()) goto CODE_23D4FC;
    Txa();
    Pha();
    CODE_23D548();
    Txa();
    Asl();
    Pla();
    Tax();
    if (C()) goto CODE_23D4FC;
    LdaImm(0x00);
    Sta(Ram::Level_Player_TailSwipeTimer);
    LdaImm(0x02);
    CODE_23DE37();
    CODE_23D545(); return;
CODE_23D4FC:
    Lda(0x0603 + x);
    Cmp(0x40);
    if (!Z()) goto CODE_23D519;
    PickupHit(kPickupCoin, 0); // not in the cartridge: the check catalogue
    if (guestPlayerHits != nullptr) { // not in the cartridge: a guest player's coin is the host's
        guestPlayerHits->coins.emplace_back((R8(0x0E) << 8) | R8(0x0F), (R8(0x0C) << 8) | R8(0x0D));
    }
    LdaImm(0x01);
    CODE_23DE37();
    CODE_209B7C();
    LdaImm(Def::Define_SMAS_Sound0063_Coin);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x00);
    Sta(0x0604);
    CODE_23D545(); return;
CODE_23D519:
    Cmp(0xF2);
    if (!Z()) goto CODE_23D542;
    Cpx(0x02);
    if (!N()) goto CODE_23D542;
    LdaImm(0x09);
    CmpM(0x0564);
    if (Z()) goto CODE_23D542;
    CODE_23DE37();
    LdaImm(0x10);
    Sta(Ram::Level_ShakeLayer1Timer);
    LdaImm(Def::Define_SMAS_Sound0060_ONOFFSwitch);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x84);
    Sta(Ram::Level_PSwitchTimer);
    LdaImm(Def::LevelMusic_ToadHouse);
    Sta(Ram::Global_MusicCh1);
    CODE_23D545(); return;
CODE_23D542:
    CODE_23D567();
    CODE_23D545();
}

// CODE_23D545 ($23D545; line 40182): `PLA / TAY / RTS`: pulls the Y
// CODE_23D4C9 pushed.
void LevelEngine::CODE_23D545() {
    Pla();
    Tay();
}

// CODE_23D548 ($23D548; line 40187): spawns a throw block in the first free
// sprite slot (0-4).
void LevelEngine::CODE_23D548() {
    LdxImm(0x04);
CODE_23D54A:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_23D553;
    Dex();
    if (!N()) goto CODE_23D54A;
    return;
CODE_23D553:
    CODE_279C97();
    LdaImm(0x04);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(Def::SpriteID_NorSpr05C_ThrowBlock);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x80);
    Sta(Ram::NorSpr05C_ThrowBlock_DespawnTimer + x);
}

// CODE_23D567 ($23D567; line 40206): a block bumped from below or from the
// side: its reward and the bounce sprite.
void LevelEngine::CODE_23D567() {
    Tya();
    Pha();
    LdyImm(0x03);
    Cpx(0x04);
    if (Z()) goto CODE_23D573;
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_23D57E;
CODE_23D573:
    Iny();
    Iny();
    Iny();
    Lda(0x0560);
    Cmp(0x08);
    if (!Z()) goto CODE_23D57E;
    Iny();
CODE_23D57E:
    Lda(0x0603 + x);
    Sec();
    SbcM(kDATA_21EC13 + y);
    CmpM(kDATA_21EC03 + y);
    if (!C()) goto CODE_23D590;
CODE_23D58A:
    Dey();
    if (!N()) goto CODE_23D57E;
    CODE_23D619(); return;
CODE_23D590:
    Clc();
    AdcM(kDATA_21EC0B + y);
    Sta(0x05);
    Lda(kDATA_21EC23 + x);
    AndM(kDATA_21EC1B + y);
    if (Z()) goto CODE_23D58A;
    LdaImm(0x10);
    Sta(0x1A45);
    Ldy(0x05);
    Lda(kDATA_21EBC3 + y);
    CODE_23D61C();
    Tya();
    if (!Z()) goto CODE_23D5B1;
    CODE_23D619(); return;
CODE_23D5B1:
    if (N()) goto CODE_23D5D6;
    Ldy(0x05);
    OraM(kDATA_21EBE3 + y);
    Sta(0x057C);
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x02);
    Sta(0x0B);
    Cpx(0x02);
    if (N()) goto CODE_23D5D6;
    LdyImm(0x02);
    Lda(Ram::Level_Player_XPosLo);
    And(0x0F);
    Cmp(0x08);
    if (N()) goto CODE_23D5D3;
    Iny();
CODE_23D5D3:
    CODE_23D5E7(); return;
CODE_23D5D6:
    LdyImm(0x00);
    Lda(0x0563);
    if (Z()) goto CODE_23D5E2;
    Txa();
    if (Z()) { CODE_23D5E7(); return; }
    if (!Z()) goto CODE_23D5E6;
CODE_23D5E2:
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) { CODE_23D5E7(); return; }
CODE_23D5E6:
    Iny();
    CODE_23D5E7();
}

// CODE_23D5E7 ($23D5E7; line 40281): the bounce sprite at slot 6 or 7.
void LevelEngine::CODE_23D5E7() {
    Sty(0x057D);
    LdyImm(0x06);
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (Z()) goto CODE_23D5F2;
    Iny();
CODE_23D5F2:
    Lda(0x0D);
    And(0xF0);
    Sta(0x0D);
    Sta(Ram::Level_NorSpr_YPosLo + y);
    Lda(0x0C);
    Sta(Ram::Level_NorSpr_YPosHi + y);
    Lda(0x0E);
    Sta(Ram::Level_NorSpr_XPosHi + y);
    Lda(0x0F);
    Sta(Ram::Level_NorSpr_XPosLo + y);
    CODE_27A8B2();
    Lda(0x057D);
    if (Z()) { CODE_23D619(); return; }
    LdaImm(0xF3);
    CODE_27A75E();
    CODE_23D619();
}

// CODE_23D619 ($23D619; line 40303): `PLA / TAY / RTS`: pulls the Y
// CODE_23D567 pushed.
void LevelEngine::CODE_23D619() {
    Pla();
    Tay();
}

// CODE_23D61C ($23D61C; line 40308): a bumped block's reward. A is the
// block's reward type (DATA_21EBC3); returns Y = 0 when a bounce is already
// running here, else the handler's result (0 nothing, $80 a brick broken,
// otherwise the bounce sprite's kind). The handlers behind `JMP ($0000)`
// (DATA_23DD63, $23D663) are not in LevelEngineRoutines.inc -- routines.py
// does not follow an indirect jump -- so they are lambdas here, each named
// after its label; CODE_23D7D2 and CODE_23D7ED are their two JSR helpers.
void LevelEngine::CODE_23D61C() {
    if (guestPlayerHits != nullptr) { // not in the cartridge: a guest player's bump is the host's
        guestPlayerHits->bumped.emplace_back((R8(0x0E) << 8) | R8(0x0F), (R8(0x0C) << 8) | R8(0x0D));
        LdyImm(0x00); // no bounce sprite and no reward of his own
        return;
    }
    // CODE_23D7D2 ($23D7D2; line 40600): a coin out of a block.
    auto CODE_23D7D2 = [&]() {
        IncM(Ram::Global_CoinsToGive);
        Lda(0x7E3966);
        Ina();
        Sta(0x7E3966);
        Lda(0x0D);
        Sta(0x00);
        Lda(0x0F);
        Ora(0x04);
        Sta(0x01);
        CODE_278AE8();  // JSL / RTS
    };
    // CODE_23D7ED ($23D7ED; line 40607): a coin tile on top of the block
    // is collected with it.
    auto CODE_23D7ED = [&]() {
        Lda(0x0D);
        Pha();
        Sec();
        Sbc(0x10);
        Sta(0x0D);
        Stx(0x04);
        CODE_209FA5();
        Ldx(0x04);
        Cmp(0x40);
        if (!Z()) goto CODE_23D80C;
        PickupHit(kPickupCoin, 0); // not in the cartridge: $0D is already the row above
        LdaImm(0x02);
        CODE_23DE37();
        Pla();
        Sta(0x0D);
        CODE_23D7D2();
        return;
    CODE_23D80C:
        Pla();
        Sta(0x0D);
    };
    // CODE_23D6A2 ($23D6A2; line 40408): a coin block (and the ten-coin
    // block's count).
    auto CODE_23D6A2 = [&]() {
        CODE_23D7D2();
        LdyImm(0x01);
        Lda(0x0F);
        OraM(0x0E);
        CmpM(0x0582);
        if (!Z()) return;
        Lda(0x0516);
        if (Z()) return;
        Lda(Ram::Level_10CoinBlockCounter);
        if (N()) return;
        DecM(Ram::Level_10CoinBlockCounter);
        LdaImm(0x17);
        Sta(0x05);
    };
    // CODE_23D6D2 ($23D6D2; line 40440): a brick -- bumped when small,
    // broken (the brick-piece sprite, 10 points) when big or by a shell.
    auto CODE_23D6D2 = [&]() {
        CODE_23D7ED();
        Cpx(0x04);
        if (Z()) goto CODE_23D6E0;
        Lda(Ram::Level_Player_CurrentPowerUp);
        if (!Z()) goto CODE_23D6E0;
        LdyImm(0x01);
        return;
    CODE_23D6E0:
        LdaImm(Def::Define_SMAS_Sound0063_BreakBlock);
        Sta(Ram::Global_SoundCh3);
        CODE_279545();
        LdaImm(0x02);
        Sta(Ram::Level_MExtSpr_SpriteID);
        Lda(0x0543);
        Sta(0xD8);
        Lda(0x0542);
        Sta(0xD9);
        Lda(0x0C);
        Xba();
        Lda(0x0D);
        Rep(0x20);
        And(0xFFF0);
        Sec();
        SbcM(0xD8);
        Sta(0xDA);
        Clc();
        Adc(0x0008);
        Sta(0xDC);
        Sep(0x20);
        Lda(0xDA);
        Sta(Ram::Level_MExtSpr_YPosLo);
        Lda(0xDB);
        Sta(Ram::Level_MExtSpr_Table7E1FB1);
        Lda(0xDC);
        Sta(Ram::Level_MExtSpr_Table7E1FAB);
        Lda(0xDD);
        Sta(Ram::Level_MExtSpr_Table7E00DF);
        Lda(0x0E);
        Xba();
        Lda(0x0F);
        Rep(0x20);
        Sec();
        SbcM(0x0210);
        Sep(0x20);
        Sta(Ram::Level_MExtSpr_XPosLo);
        Xba();
        Sta(Ram::Level_MExtSpr_XPosHi);
        Stz(Ram::Level_MExtSpr_Table7E1FA8);
        Stz(Ram::Level_MExtSpr_Table7E1FAE);
        LdaImm(0xFA);
        Sta(Ram::Level_MExtSpr_Table7E1FA5);
        LdaImm(0x01);
        Sta(Ram::Global_PointsToGiveLo);
        LdyImm(0x02);
        Sty(0x0B);
        LdyImm(0x80);
    };

    Sta(0x00);
    Lda(0x057C);
    if (!Z()) goto CODE_23D645;
    LdyImm(0x06);
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    OraM(0x052E);
    if (Z()) goto CODE_23D635;
    Lda(0x0662 + y);
    OraM(0x052F);
    if (!Z()) goto CODE_23D645;
CODE_23D635:
    LdyImm(0x05);
    Lda(0x0518 + y);
    if (Z()) goto CODE_23D648;
    Lda(0x0F);
    And(0xF0);
    CmpM(Ram::Level_NorSpr_XPosLo + y);
    if (!Z()) goto CODE_23D648;
CODE_23D645:
    LdyImm(0x00);
    return;
CODE_23D648:
    Lda(0x0F);
    And(0xF0);
    Sta(0x0F);
    {
        // Not in the cartridge: a block that gives something (every reward
        // but nothing, a plain brick and a brick with a coin on top).
        const uint8_t reward = R8(0x7E0000);
        if (reward != 0x00 && reward != 0x06 && reward != 0x0B) PickupHit(kPickupBlock, 0);
    }
    Lda(0x00);
    Asl();
    Tay();
    Phb();
    Phk(0x23);
    Plb();
    Lda(kDATA_23DD63 + y);
    Sta(0x00);
    Lda(kDATA_23DD63 + 1 + y);
    Sta(0x01);
    Plb();
    // JMP ($0000): the handler's RTS returns to this routine's caller.
    switch (y >> 1) {
        case 0x00:  // CODE_23D67B: nothing.
            LdyImm(0x01);
            return;
        case 0x01:  // CODE_23D67E: a mushroom (a leaf when big).
            LdaImm(0x00);
            Sta(0x0586);
            LdyImm(0x05);
            Lda(Ram::Level_Player_CurrentPowerUp);
            if (Z()) return;
            LdyImm(0x02);
            return;
        case 0x02:  // CODE_23D68C: a mushroom (a fire flower when big).
            LdaImm(0x00);
            Sta(0x0586);
            LdyImm(0x05);
            Lda(Ram::Level_Player_CurrentPowerUp);
            if (Z()) return;
            LdyImm(0x03);
            return;
        case 0x03:  // CODE_23D69A: a star.
            LdaImm(0x80);
            Sta(0x0586);
            LdyImm(0x04);
            return;
        case 0x04:  // CODE_23D6A2: a coin.
            CODE_23D6A2();
            return;
        case 0x05:  // CODE_23D6C2: a star, or a coin while the star is on.
            LdaImm(0x80);
            Sta(0x0586);
            LdyImm(0x04);
            Lda(Ram::Level_Player_StarPowerTimer);
            if (!Z()) return;
            CODE_23D6A2();
            return;
        case 0x06:  // CODE_23D6D2: a brick.
            CODE_23D6D2();
            return;
        case 0x07:  // CODE_23D74D: a vine.
            LdyImm(0x00);
            LdaImm(Def::Define_SMAS_Sound0063_HitVineBlock);
            Sta(Ram::Global_SoundCh3);
            LdyImm(0x06);
            return;
        case 0x08:  // CODE_23D757: the ten-coin block's first coin.
            Lda(0x0F);
            OraM(0x0E);
            Sta(0x0582);
            LdaImm(0x09);
            Sta(Ram::Level_10CoinBlockCounter);
            LdaImm(0xC8);
            Sta(0x0516);
            CODE_23D6A2();
            return;
        case 0x09:  // CODE_23D76B: a 1-up.
            CODE_209B7C();
            LdaImm(0x00);
            Sta(0x0586);
            LdyImm(0x07);
            return;
        case 0x0A:  // CODE_23D777: the P-switch's smoke puff.
            LdyImm(0x05);
        CODE_23D779:
            Lda(Ram::Level_ExtSpr_SpriteID + y);
            if (Z()) goto CODE_23D784;
            Dey();
            if (!N()) goto CODE_23D779;
            goto CODE_23D78E;
        CODE_23D784:
            LdaImm(Def::SpriteID_ExtSpr16_SmokePuff);
            Sta(Ram::Level_ExtSpr_SpriteID + y);
            LdaImm(0x20);
            Sta(0x06C7 + y);
        CODE_23D78E:
            Lda(0x0D);
            And(0xF0);
            Sec();
            Sbc(0x10);
            Php();
            Cpy(0x00);
            if (N()) goto CODE_23D79D;
            Sta(Ram::Level_ExtSpr_YPosLo + y);
        CODE_23D79D:
            Sta(0x052B);
            Plp();
            Lda(0x0C);
            Sbc(0x00);
            Cpy(0x00);
            if (N()) goto CODE_23D7AC;
            Sta(Ram::Level_ExtSpr_YPosHi + y);
        CODE_23D7AC:
            Sta(0x052A);
            Lda(0x0F);
            Cpy(0x00);
            if (N()) goto CODE_23D7B8;
            Sta(Ram::Level_ExtSpr_XPosLo + y);
        CODE_23D7B8:
            Sta(0x0529);
            Lda(0x0E);
            Sta(0x0528);
            LdaImm(0x12);
            Sta(0x0564);
            LdyImm(0x01);
            return;
        case 0x0B:  // CODE_23D7C8: a brick with a coin on top.
            CODE_23D6D2();
            if (Z()) return;
            LdaImm(0x0C);
            Sta(0x0B);
            return;
        default:
            DispatchOverrun("DATA_23DD63", y >> 1);
    }
}

// CODE_23D810 ($23D810; line 40623): the tail swipe's block hit.
void LevelEngine::CODE_23D810() {
    Lda(Ram::Level_Player_TailSwipeTimer);
    Cmp(0x09);
    if (!Z()) goto CODE_23D83A;
    LdyImm(0x00);
    Lda(0xBD);
    if (!Z()) goto CODE_23D81F;
    LdyImm(0x02);
CODE_23D81F:
    Lda(kDATA_21EC28 + y);
    Sta(0x09);
    Lda(kDATA_21EC28 + 1 + y);
    Sta(0x0A);
    CODE_23D2B6();
    LdxImm(0x04);
    Sta(0x0603 + x);
    CODE_23D567();
    LdaImm(0x01);
    Sta(0x057D);
CODE_23D83A:
    return;
}

// CODE_23D896 ($23D896; line 40696): the tile collision when $0563 is set,
// with the slope table at $52.
void LevelEngine::CODE_23D896() {
    LdyImm(0x16);
    Lda(Ram::Level_Player_DuckingFlag);
    if (!Z()) goto CODE_23D8A3;
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23D8A3;
    LdyImm(0x06);
CODE_23D8A3:
    Lda(Ram::Level_Player_XPosLo);
    And(0x0F);
    Cmp(0x08);
    if (!N()) goto CODE_23D8B0;
    Tya();
    Clc();
    Adc(0x08);
    Tay();
CODE_23D8B0:
    LdxImm(0x03);
CODE_23D8B2:
    CODE_23DADA();
    CODE_23D4C9();
    Dey();
    Dey();
    Dex();
    if (!N()) goto CODE_23D8B2;
    LdxImm(0x00);
    LdyImm(0x00);
    Lda(0x060D + x);
    Cmp(0x04);
    if (Z()) goto CODE_23D915;
    Cmp(0x08);
    if (Z()) goto CODE_23D915;
    Ldy(0xA6);
    if (!Z()) goto CODE_23D8D9;
    Ldy(0x027F);
    if (!Z()) goto CODE_23D8D9;
    Cmp(0x00);
    if (Z()) goto CODE_23D90C;
CODE_23D8D9:
    Stz(0x027F);
    Inx();
    Lda(0x060D + x);
    Cmp(0x07);
    if (Z()) goto CODE_23D8E8;
    Cmp(0x04);
    if (!Z()) { CODE_23D934(); return; }
CODE_23D8E8:
    Ldx(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23D8F4;
    LdxImm(0x01);
    Lda(Ram::Level_Player_DuckingFlag);
    if (Z()) goto CODE_23D8F4;
    Dex();
CODE_23D8F4:
    Lda(Ram::Level_Player_YPosLo);
    Clc();
    AdcM(kDATA_21EBA6 + x);
    SMB3_UnnecessaryInvertARt_Main();
    And(0x0F);
    Clc();
    AdcM(Ram::Level_Player_YPosLo);
    if (!C()) goto CODE_23D907;
    IncM(Ram::Level_Player_YPosHi);
CODE_23D907:
    Sta(Ram::Level_Player_YPosLo);
    CODE_23D926(); return;
CODE_23D90C:
    Lda(Ram::Level_Player_YPosLo);
    And(0x0F);
    Cmp(0x0A);
    if (N()) { CODE_23D934(); return; }
    Iny();
CODE_23D915:
    Lda(Ram::Level_Player_YPosLo);
    And(0xF0);
    Clc();
    AdcM(kDATA_21EC2E + y);
    Sta(Ram::Level_Player_YPosLo);
    Lda(Ram::Level_Player_YPosHi);
    AdcM(kDATA_21EC2C + y);
    Sta(Ram::Level_Player_YPosHi);
    CODE_23D926();
}

// CODE_23D926 ($23D926; line 40778): probes the tile under the feet again
// after the floor snap.
void LevelEngine::CODE_23D926() {
    Lda(kDATA_21EC30 + x);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23D930;
    Clc();
    Adc(0x10);
CODE_23D930:
    Tay();
    CODE_23DADA();
    CODE_23D934();
}

// CODE_23D934 ($23D934; line 40787): CODE_23D896's walls, then the floor
// tile's height from the table at $52.
void LevelEngine::CODE_23D934() {
    LdyImm(0x02);
    CODE_23D4B4();
    if (!C()) goto CODE_23D979;
    Lda(Ram::Level_Player_BigInSmallSpaceFlag);
    if (!Z()) goto CODE_23D979;
    LdxImm(0x00);
    LdyImm(0x01);
    Lda(Ram::Level_Player_XPosLo);
    And(0x0F);
    Cmp(0x08);
    if (!N()) goto CODE_23D94F;
    Inx();
    LdyImm(0xFF);
CODE_23D94F:
    Lda(kDATA_21EBAC + x);
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    And(0x0F);
    if (Z()) goto CODE_23D979;
    Tya();
    if (!N()) goto CODE_23D95E;
    DecM(0x43);
CODE_23D95E:
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_Player_XPosLo);
    if (!C()) goto CODE_23D967;
    IncM(0x43);
CODE_23D967:
    Iny();
    Lda(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_23D96E;
    Dey();
    Dey();
CODE_23D96E:
    Tya();
    if (!Z()) goto CODE_23D979;
    Sta(Ram::Level_Player_XSpeed);
    Sta(Ram::Level_Player_SlidingXSpeed);
    IncM(Ram::Level_Player_WalkingAnimationFrameCounter);
CODE_23D979:
    LdxImm(0x00);
    Ldy(0x060D);
    Lda(kDATA_21EBAE + y);
    if (Z()) goto CODE_23D984;
    Inx();
CODE_23D984:
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    AdcM(kDATA_21EB82 + 1);
    And(0x0F);
    Sta(0x00);
    Lda(0x060D + x);
    Tay();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Clc();
    AdcM(0x53);
    Sta(0x53);
    Tya();
    Asl();
    Asl();
    Asl();
    Asl();
    OraM(0x00);
    Sta(0x00);
    Lda(kDATA_21AD5B + y);
    Sta(0x0F);
    Ldy(0x00);
    Txa();
    if (!Z()) goto CODE_23D9B1;
    CODE_23DA2C(); return;
CODE_23D9B1:
    Lda(0x060E);
    Cmp(0x00);
    if (!Z()) goto CODE_23D9D8;
    Lda(0xA6);
    if (!Z()) { CODE_23D9D7(); return; }
    LdxImm(0x04);
    LdyImm(0x20);
    Lda(Ram::Level_Player_XPosLo);
    And(0x0F);
    Cmp(0x08);
    if (!N()) goto CODE_23D9CA;
    Iny();
    Iny();
CODE_23D9CA:
    CODE_23DADA();
    Cmp(0x03);
    if (Z()) { CODE_23D9D7(); return; }
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
    IncM(0xA6);
    return;
CODE_23D9D8:
    Ldx(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23D9E4;
    LdxImm(0x01);
    Lda(Ram::Level_Player_DuckingFlag);
    if (Z()) goto CODE_23D9E4;
    Dex();
CODE_23D9E4:
    Lda(Ram::Level_Player_YPosLo);
    Clc();
    AdcM(kDATA_21EBA6 + x);
    And(0x0F);
    Sta(0x00);
    LdaIndY(0x52);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x01);
    Sec();
    SbcM(0x00);
    if (N()) goto CODE_23DA2B;
    IncM(Ram::Level_Player_HitCeilingFlag);
    Pha();
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_23DA15;
    Lda(Ram::Level_AutoscrollLayerYSpeed);
    SMB3_UnnecessaryInvertARt_Main();
    if (!N()) goto CODE_23DA0E;
    LdaImm(0x00);
CODE_23DA0E:
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
CODE_23DA15:
    Pla();
    Ldy(0x060E);
    Cpy(0x03);
    if (!Z()) goto CODE_23DA22;
    Ldy(Ram::Level_Player_BigInSmallSpaceFlag);
    if (!Z()) goto CODE_23DA2B;
CODE_23DA22:
    Clc();
    AdcM(Ram::Level_Player_YPosLo);
    Sta(Ram::Level_Player_YPosLo);
    if (!C()) goto CODE_23DA2B;
    IncM(Ram::Level_Player_YPosHi);
CODE_23DA2B:
    return;
}

// CODE_23D9D7 ($23D9D7; line 40884).
void LevelEngine::CODE_23D9D7() {}  // RTS/RTL

// CODE_23DA2C ($23DA2C; line 40937): landing on the floor tile: its height
// from ($52),y, and the sliding speed.
void LevelEngine::CODE_23DA2C() {
    Ldx(0x0F);
    Lda(0xA6);
    if (Z()) goto CODE_23DA41;
    Lda(Ram::Level_Player_YSpeed);
    Cmp(0xE4);
    if (N()) { CODE_23D9D7(); return; }
    Lda(Ram::Level_Player_YPosLo);
    And(0x0F);
    Sec();
    SbcM(Ind(0x52) + y);
    if (N()) { CODE_23D9D7(); return; }
CODE_23DA41:
    LdaImm(0x00);
    Sta(0xA6);
    Sta(Ram::Level_Player_YSpeed);
    Sta(Ram::Level_ConsecutiveEnemiesStompedCounter);
    LdaIndY(0x52);
    And(0x0F);
    Sta(0x00);
    Lda(Ram::Level_Player_YPosLo);
    And(0xF0);
    Clc();
    AdcM(0x00);
    Sta(Ram::Level_Player_YPosLo);
    if (!C()) goto CODE_23DA5D;
    IncM(Ram::Level_Player_YPosHi);
CODE_23DA5D:
    Txa();
    if (Z()) goto CODE_23DA64;
    EorM(Ram::Level_Player_XSpeed);
    And(0x80);
CODE_23DA64:
    Sta(0x0546);
    Lda(Ram::Level_Player_IsSwimmingFlag);
    if (Z()) goto CODE_23DA73;
    LdaImm(0x00);
    Sta(Ram::Level_Player_SlidingXSpeed);
    if (Z()) goto CODE_23DAD2;
CODE_23DA73:
    Txa();
    Ldy(Ram::Level_Player_SlidingXSpeed);
    if (Z()) goto CODE_23DA83;
    if (!N()) goto CODE_23DA7F;
    SMB3_UnnecessaryInvertARt_Main();
CODE_23DA7F:
    Cmp(0x00);
    if (N()) goto CODE_23DAC2;
CODE_23DA83:
    Lda(Ram::Level_Player_SlidingXSpeed);
    if (!Z()) goto CODE_23DAA4;
    Txa();
    if (Z()) goto CODE_23DAD2;
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Lda(kDATA_21AF64 + y);
    And(0x02);
    if (!Z()) goto CODE_23DAD2;
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (!Z()) goto CODE_23DAD2;
    Lda(Ram::Global_ControllerHold1);
    And(0x07);  // #(!Joypad_DPadL>>8)|(!Joypad_DPadR>>8)|(!Joypad_DPadD>>8)
    Cmp(0x04);  // #!Joypad_DPadD>>8
    if (!Z()) goto CODE_23DAD2;
    CODE_23CD66();
CODE_23DAA4:
    Txa();
    Clc();
    AdcM(Ram::Level_Player_SlidingXSpeed);
    Sta(Ram::Level_Player_SlidingXSpeed);
    if (!N()) goto CODE_23DAB2;
    SMB3_UnnecessaryInvertARt_Main();
CODE_23DAB2:
    Cmp(0x40);
    if (N()) goto CODE_23DAC2;
    LdyImm(0x40);
    Lda(Ram::Level_Player_SlidingXSpeed);
    if (!N()) goto CODE_23DABF;
    LdyImm(0xC0);
CODE_23DABF:
    Sty(Ram::Level_Player_SlidingXSpeed);
CODE_23DAC2:
    DecM(Ram::Level_Player_SlidingXSpeed);
    if (!N()) goto CODE_23DACD;
    IncM(Ram::Level_Player_SlidingXSpeed);
    IncM(Ram::Level_Player_SlidingXSpeed);
CODE_23DACD:
    Lda(Ram::Level_Player_SlidingXSpeed);
    Sta(Ram::Level_Player_XSpeed);
CODE_23DAD2:
    Lda(Ram::Level_Player_XSpeed);
    if (Z()) goto CODE_23DAD9;
    Stx(0x0569);
CODE_23DAD9:
    return;
}

// CODE_23DADA ($23DADA; line 41032): probe Y into slot X: the tile, its top
// two bits and $B4.
void LevelEngine::CODE_23DADA() {
    Lda(kDATA_21EB82 + y);
    Sta(0x09);
    Lda(kDATA_21EB82 + 1 + y);
    Sta(0x0A);
    CODE_23D2B6();
    Sta(0x0603 + x);
    And(0xC0);
    Asl();
    Rol();
    Rol();
    Sta(0x0608 + x);
    Lda(0xB4);
    Sta(0x060D + x);
}

// CODE_23DAF9 ($23DAF9; line 41050): entering a pipe, then the special tiles
// (CODE_23DBF3 on).
void LevelEngine::CODE_23DAF9() {
    Lda(Ram::Level_Player_IsTanookiStatueTimer);
    OraM(Ram::Level_Player_TailSwipeTimer);
    OraM(Ram::Level_Player_SomersaultJumpFlag);
    if (!Z()) goto CODE_23DB4E;
    Ldy(0x0560);
    Lda(kDATA_21EC32 + y);
    Sta(0x0F);
    Lda(0xA6);
    if (!Z()) goto CODE_23DB51;
    Lda(0x0605);
    Ldy(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_23DB20;
    LdyImm(0x02);
    Cmp(0x9E);
    if (Z()) goto CODE_23DB2E;
    LdyImm(0x00);
CODE_23DB20:
    Cmp(0xB5);
    if (Z()) goto CODE_23DB2E;
    Bit(0x0F);
    if (!V()) goto CODE_23DB51;
    LdyImm(0x03);
    Cmp(0xBF);
    if (!Z()) goto CODE_23DB51;
CODE_23DB2E:
    LdxImm(0x00);
    Lda(Ram::Level_Player_XPosLo);
    And(0x0F);
    Cmp(0x08);
    if (N()) goto CODE_23DB39;
    Inx();
CODE_23DB39:
    Lda(Ram::Global_ControllerHold1);
    AndM(kDATA_21EC43 + x);
    if (Z()) goto CODE_23DB51;
    Tya();
    if (!Z()) goto CODE_23DB4B;
    LdyImm(0x01);
    Lda(Ram::Level_DisableScrollingFlag);
    if (Z()) goto CODE_23DB4B;
    Dey();
CODE_23DB4B:
    CODE_23DDCD();
CODE_23DB4E:
    CODE_23DBF3(); return;
CODE_23DB51:
    LdxImm(0x02);
    Lda(0x0603);
    Ldy(0xA6);
    if (Z()) goto CODE_23DB6B;
    Ldy(Ram::Level_Player_HitCeilingFlag);
    if (Z()) goto CODE_23DB4E;
    Ldy(Ram::Level_Player_DuckingFlag);
    if (Z()) goto CODE_23DB67;
    CODE_23DBF3(); return;
CODE_23DB67:
    Inx();
    Lda(0x0604);
CODE_23DB6B:
    Sta(0x00);
    Stx(0x02);
    LdaImm(0xB0);
    Sec();
    SbcM(0x00);
    Cmp(0x04);
    Ldy(Ram::Level_DisableScrollingFlag);
    if (Z()) goto CODE_23DB7D;
    And(0x01);
CODE_23DB7D:
    Tay();
    if (!C()) goto CODE_23DBA1;
    Ldy(0x0F);
    if (!N()) goto CODE_23DB8F;
    LdaImm(0xBE);
    Sec();
    SbcM(0x00);
    Cmp(0x02);
    LdyImm(0x06);
    if (!C()) goto CODE_23DBA1;
CODE_23DB8F:
    LdaImm(0xB4);
    Ldy(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_23DB98;
    LdaImm(0x92);
CODE_23DB98:
    Sec();
    SbcM(0x00);
    Cmp(0x02);
    if (C()) { CODE_23DBF3(); return; }
    LdyImm(0x04);
CODE_23DBA1:
    Sty(0x00);
    And(0x01);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x01);
    Lda(Ram::Global_ControllerHold1);
    AndM(kDATA_21EC43 + x);
    if (Z()) { CODE_23DBF3(); return; }
    Lda(0x0571);
    if (!Z()) { CODE_23DBF3(); return; }
    LdyImm(0x00);
    Lda(0xA6);
    OraM(0x0563);
    if (!Z()) goto CODE_23DBC6;
    Iny();
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_23DBC6;
    Iny();
CODE_23DBC6:
    Lda(Ram::Level_Player_XPosLo);
    And(0x0F);
    Pha();
    Clc();
    AdcM(kDATA_21EC40 + y);
    And(0x10);
    if (!Z()) goto CODE_23DBD7;
    Pla();
    Ora(0xF0);
    Pha();
CODE_23DBD7:
    Pla();
    Clc();
    AdcM(0x01);
    Sec();
    Sbc(0x03);
    Cmp(0x0A);
    if (C()) { CODE_23DBF3(); return; }
    Lda(0x00);
    Lsr();
    Tay();
    CODE_23DDCD();
    CODE_23DDBB();
    CODE_23C08A();
    // PLA / PLA / RTS: throws away the return into CODE_23C33D (its JSR at
    // $23C3A4 pushed $23C3A6), so A is left $C3 as the second PLA leaves it.
    LdaImm(0xC3);
    DiscardCallerReturn();
}

// CODE_23DBF3 ($23DBF3; line 41193): the per-tileset tiles of DATA_21AF48
// under the feet set $0569.
void LevelEngine::CODE_23DBF3() {
    Ldy(0x0560);
    Lda(0xA6);
    if (!Z()) { CODE_23DC1B(); return; }
    Lda(Ram::Level_PSwitchTimer);
    if (!Z()) { CODE_23DC1B(); return; }
    LdxImm(0x01);
CODE_23DC01:
    Lda(kDATA_21AF48 + y);
    if (Z()) { CODE_23DC1B(); return; }
    Sec();
    SbcM(0x0603 + x);
    Cmp(0x02);
    if (C()) goto CODE_23DC18;
    Tax();
    Lda(kDATA_21EC47 + x);
    Sta(0x0569);
    CODE_23DC1B(); return;
CODE_23DC18:
    Dex();
    if (!N()) goto CODE_23DC01;
    CODE_23DC1B();
}

// CODE_23DC1B ($23DC1B; line 41215): the spikes and the hurting tiles.
void LevelEngine::CODE_23DC1B() {
    LdxImm(0x02);
CODE_23DC1D:
    Lda(kSMB3_SpikeMap16TilePerTileset + y);
    Cmp(0xFF);
    if (Z()) goto CODE_23DC40;
    Sec();
    SbcM(0x0602 + x);
    Cmp(0x02);
    if (!C()) goto CODE_23DC31;
    Dex();
    if (!N()) goto CODE_23DC1D;
    if (N()) goto CODE_23DC40;
CODE_23DC31:
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_23DC3B;
    Lda(Ram::Level_Player_HitCeilingFlag);
    if (Z()) goto CODE_23DC40;
CODE_23DC3B:
    CODE_27A4C7();
    return;
CODE_23DC40:
    LdxImm(0x03);
CODE_23DC42:
    Lda(0x0603 + x);
    CmpM(kDATA_21AF56 + y);
    if (Z()) goto CODE_23DC4E;
    Cmp(0x66);
    if (!Z()) goto CODE_23DC5D;
CODE_23DC4E:
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_23DC58;
    Lda(Ram::Level_Player_HitCeilingFlag);
    if (Z()) goto CODE_23DC60;
CODE_23DC58:
    CODE_27A4C7();
    return;
CODE_23DC5D:
    Dex();
    if (!N()) goto CODE_23DC42;
CODE_23DC60:
    Lda(Ram::Global_TilesetFromHeader);
    Cmp(0x05);
    if (!Z()) { CODE_23DC98(); return; }
    LdyImm(0x00);
    Lda(0x0245);
    Cmp(0x01);
    if (Z()) goto CODE_23DC75;
    Iny();
    Cmp(0x00);
    if (!Z()) { CODE_23DC98(); return; }
CODE_23DC75:
    LdxImm(0x02);
CODE_23DC77:
    Lda(0x0602 + x);
    Pha();
    Sec();
    SbcM(kDATA_21EC4B + y);
    Cmp(0x01);
    Pla();
    if (!C()) goto CODE_23DC8F;
    CmpM(kDATA_21EC4D + y);
    if (Z()) goto CODE_23DC8F;
    Dex();
    if (!N()) goto CODE_23DC77;
    CODE_23DC98(); return;
CODE_23DC8F:
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (!Z()) { CODE_23DC98(); return; }
    CODE_27A4C7();
    CODE_23DC98();
}

// CODE_23DC98 ($23DC98; line 41289): the slippery tiles.
void LevelEngine::CODE_23DC98() {
    LdaImm(0x00);
    Sta(Ram::Level_Player_OnSlipperyGroundFlag);
    Lda(0x0560);
    Cmp(0x0B);
    if (!Z()) { CODE_23DCDE(); return; }
    Lda(0xA6);
    if (!Z()) { CODE_23DCDE(); return; }
    LdxImm(0x01);
CODE_23DCAA:
    Lda(0x0603 + x);
    Tay();
    Sec();
    Sbc(0x22);
    Cmp(0x03);
    if (!C()) goto CODE_23DCBD;
    Tya();
    Sec();
    Sbc(0x4A);
    Cmp(0x03);
    if (C()) goto CODE_23DCC3;
CODE_23DCBD:
    IncM(Ram::Level_Player_OnSlipperyGroundFlag);
    CODE_23DCDE(); return;
CODE_23DCC3:
    Tya();
    Sec();
    Sbc(0x36);
    Cmp(0x05);
    if (!C()) goto CODE_23DCD3;
    Cpy(0x55);
    if (Z()) goto CODE_23DCD3;
    Cpy(0x56);
    if (!Z()) goto CODE_23DCDB;
CODE_23DCD3:
    LdaImm(0x02);
    Sta(Ram::Level_Player_OnSlipperyGroundFlag);
    CODE_23DCDE(); return;
CODE_23DCDB:
    Dex();
    if (!N()) goto CODE_23DCAA;
    CODE_23DCDE();
}

// CODE_23DCDE ($23DCDE; line 41332): ducking on a white block, the quicksand.
void LevelEngine::CODE_23DCDE() {
    Lda(0x0560);
    Cmp(0x00);
    if (!Z()) goto CODE_23DD23;
    LdyImm(0x01);
CODE_23DCE7:
    Lda(0x0603 + y);
    Sec();
    Sbc(0x25);
    Cmp(0x03);
    if (!C()) goto CODE_23DCFB;
    Dey();
    if (!N()) goto CODE_23DCE7;
CODE_23DCF4:
    LdaImm(0x00);
    Sta(Ram::Level_Player_DuckingOnWhiteScrewBlockTimer);
    if (Z()) goto CODE_23DD23;
CODE_23DCFB:
    Lda(Ram::Global_ControllerHold1);
    And(0x04);  // #!Joypad_DPadD>>8
    if (Z()) goto CODE_23DCF4;
    IncM(Ram::Level_Player_DuckingOnWhiteScrewBlockTimer);
    Lda(Ram::Level_Player_DuckingOnWhiteScrewBlockTimer);
    Cmp(0xF0);
    if (!Z()) goto CODE_23DD23;
    LdaImm(0xF0);
    Sta(Ram::Level_Player_BehindLayer1Timer);
    LdaImm(0x00);
    Sta(Ram::Level_Player_YSpeed);
    Lda(Ram::Level_Player_YPosLo);
    Clc();
    Adc(0x06);
    Sta(Ram::Level_Player_YPosLo);
    IncM(0xA6);
    Lda(Ram::Global_ControllerPress1);
    And(0x7F);  // #(!Joypad_A|(!Joypad_B>>8))^$FF
    Sta(Ram::Global_ControllerPress1);
CODE_23DD23:
    // Not in the cartridge: a guest player's band is tileset 1's, whose tile
    // group ($0560 0) has no quicksand, so another game's comes in as this
    // one's tiles (GuestPlayer.cpp's kTileQuicksand) and is tested here.
    if (guestPlayer) goto CODE_23DD2E;
    Lda(0x0560);
    Cmp(0x02);
    if (Z()) goto CODE_23DD2E;
    Cmp(0x0D);
    if (!Z()) { CODE_23DD8F(); return; }
CODE_23DD2E:
    Lda(Ram::Level_Player_YSpeed);
    if (N()) { CODE_23DD8F(); return; }
    LdxImm(0x03);
CODE_23DD34:
    Lda(0x0603 + x);
    Cmp(0x49);
    if (Z()) goto CODE_23DD4A;
    Cmp(0x4A);
    if (Z()) goto CODE_23DD4A;
    Dex();
    if (!N()) goto CODE_23DD34;
    LdaImm(0x00);
    Sta(Ram::Level_Player_InQuicksandFlag);
    CODE_23DD8F(); return;
CODE_23DD4A:
    LdaImm(0x00);
    Sta(Ram::Level_Player_DuckingFlag);
    Sta(Ram::Level_Player_SlidingXSpeed);
    Lda(Ram::Level_Player_InQuicksandFlag);
    if (!Z()) goto CODE_23DD59;
    Lda(Ram::Level_Player_YPosLo);
CODE_23DD59:
    And(0xF0);
    Sta(Ram::Level_Player_InQuicksandFlag);
    Lda(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(Ram::Level_Player_InQuicksandFlag);
    LdyImm(0xE0);
    Tax();
    And(0xF0);
    if (!Z()) goto CODE_23DD74;
    Txa();
    And(0x0F);
    Cmp(0x03);
    if (C()) goto CODE_23DD74;
    LdyImm(0xD0);
CODE_23DD74:
    Lda(Ram::Global_ControllerPress1);
    if (N()) goto CODE_23DD7F;
    IncM(Ram::Level_Player_InQuicksandFlag);
    LdyImm(0x06);
    if (!Z()) goto CODE_23DD84;
CODE_23DD7F:
    LdaImm(Def::Define_SMAS_Sound0061_Jump);
    Sta(Ram::Global_SoundCh2);
CODE_23DD84:
    Sty(Ram::Level_Player_YSpeed);
    Lda(Ram::Level_Player_XSpeed);
    Asl();
    RorM(Ram::Level_Player_XSpeed);
    if (!N()) { CODE_23DD8F(); return; }
    IncM(Ram::Level_Player_XSpeed);
    CODE_23DD8F();
}

// CODE_23DD8F ($23DD8F; line 41434): the Toad house's chests.
void LevelEngine::CODE_23DD8F() {
    Ldy(0x0560);
    Cpy(0x06);
    if (!Z()) goto CODE_23DDBA;
    Lda(Ram::Global_ControllerPress1);
    BitImm(0x40);  // #!Joypad_X|(!Joypad_Y>>8)
    if (!Z()) goto CODE_23DDAB;
    Lda(Ram::Global_ControllerPress2P1);
    Ldy(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_23DDA7;
    Lda(Ram::Global_ControllerPress2P2);
CODE_23DDA7:
    And(0x40);  // #!Joypad_X|(!Joypad_Y>>8)
    if (Z()) goto CODE_23DDBA;
CODE_23DDAB:
    if (toadHouse_ != nullptr && toadHouse_->allChests) {
        // Not in the cartridge (LevelEngine::ToadHouse): one chest at a
        // time, and each once.
        const bool itemOut = R8(0x7E0000 | Ram::Level_NorSpr_CurrentStatus) != 0 &&
                             R8(0x7E0000 | Ram::Level_NorSpr_SpriteID) == Def::SpriteID_NorSpr035_ToadHouseChestItem;
        if (itemOut || !toadHouse_->chestClosed(toadHouse_->context, ToadHouseChestUnderPlayer())) goto CODE_23DDBA;
    }
    SMB3_GetToadHouseChestItem_Main();
    Txa();
    if (Z()) goto CODE_23DDBA;
    if (boxGuests_ != nullptr && boxGuests_->chestItem && !(toadHouse_ != nullptr && toadHouse_->apItems)) {
        // Not in the cartridge (BoxGuests::chestItem): a chest holding another
        // game's item gives its placeholder (the item id + 1, as the pick's).
        if (const uint8_t id = boxGuests_->chestItem(ToadHouseChestUnderPlayer()); id != 0) LdxImm(static_cast<uint8_t>(id + 1));
    }
    if (toadHouse_ != nullptr) {
        toadHouse_->opened = static_cast<int8_t>(ToadHouseChestUnderPlayer()); // not in the cartridge: for the check
    }
    Dex();
    Lda(0x0529);
    CODE_27A8D9();
CODE_23DDBA:
    return;
}

// CODE_23DDBB ($23DDBB; line 41460): the pipe pose.
void LevelEngine::CODE_23DDBB() {
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23DDC1;
    LdyImm(0x02);
CODE_23DDC1:
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_23DDC7;
    Iny();
CODE_23DDC7:
    Lda(kDATA_21E980 + y);
    Sta(Ram::Level_Player_CurrentPose);
}

// CODE_23DDCD ($23DDCD; line 41477): starts a pipe transit: Y the direction,
// X the pipe's kind.
void LevelEngine::CODE_23DDCD() {
    Stx(0x0571);
    LdaImm(Def::Define_SMAS_Sound0060_IntoPipe);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Global_LoadOverworldMusicBank);
    if (!Z()) goto CODE_23DDDF;
    LdaImm(Def::LevelMusic_MusicFade);
    Sta(Ram::Global_MusicCh1);
CODE_23DDDF:
    LdaImm(0x04);
    Cpy(0x03);
    if (Z()) goto CODE_23DDFF;
    LdaImm(0x05);
    Cpy(0x02);
    if (Z()) goto CODE_23DDFF;
    LdaImm(0x02);
    Cpy(0x00);
    if (Z()) goto CODE_23DDFF;
    LdaImm(0x01);
    Ldy(0x0379);
    if (!Z()) goto CODE_23DDFD;
    Ldy(Ram::Level_DisableScrollingFlag);
    if (Z()) goto CODE_23DDFF;
CODE_23DDFD:
    LdaImm(0x03);
CODE_23DDFF:
    Asl();
    Asl();
    OraM(0x0571);
    Sta(0x0571);
    LdaImm(0x3C);
    Sta(0x0510);
    Txa();
    Asl();
    Tax();
    Lda(0x5E);
    Clc();
    AdcM(kDATA_21EC4F + x);
    Cpx(0x04);
    if (!N()) goto CODE_23DE1B;
    And(0xF0);
CODE_23DE1B:
    Sta(0x52);
    Lda(0x70);
    Cpx(0x06);
    if (!Z()) goto CODE_23DE27;
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_23DE2B;
CODE_23DE27:
    Clc();
    AdcM(kDATA_21EC4F + 1 + x);
CODE_23DE2B:
    And(0xF0);
    Cpx(0x04);
    if (N()) goto CODE_23DE34;
    Sec();
    Sbc(0x01);
CODE_23DE34:
    Sta(0x53);
}

// CODE_23DE37 ($23DE37; line 41546): records the touched tile ($0564 = A) and
// its position for the tile change.
void LevelEngine::CODE_23DE37() {
    Sta(0x0564);
    Lda(0x0C);
    Sta(0x052A);
    Lda(0x0D);
    And(0xF0);
    Sta(0x052B);
    Lda(0x0E);
    Sta(0x0528);
    Lda(0x0F);
    And(0xF0);
    Sta(0x0529);
}

// CODE_23DE53 ($23DE53; line 41562): caps the X speed at $40 and moves the
// player by it.
void LevelEngine::CODE_23DE53() {
    LdxImm(0x00);
    LdyImm(0x40);
    Lda(Ram::Level_Player_XSpeed);
    if (!N()) goto CODE_23DE62;
    LdyImm(0xC0);
    Eor(0xFF);
    Clc();
    Adc(0x01);
CODE_23DE62:
    Sta(0x0F);
    Cmp(0x40);
    if (N()) { CODE_23DE6A(); return; }
    Sty(Ram::Level_Player_XSpeed);
    CODE_23DE6A();
}

// CODE_23DE6A ($23DE6A; line 41580): moves the player by his speed at X (0
// horizontally, $12 vertically), the fraction in $074E,x.
void LevelEngine::CODE_23DE6A() {
    Lda(Ram::Level_Player_XSpeed + x);
    Cpx(0x00);
    if (!Z()) goto CODE_23DE74;
    Clc();
    AdcM(Ram::Level_Player_SuctionXOffset);
CODE_23DE74:
    Pha();
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x0B);
    LdyImm(0x00);
    Pla();
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    if (!C()) goto CODE_23DE89;
    Dey();
    Ora(0xF0);
CODE_23DE89:
    Sta(0x0A);
    Sty(0x0C);
    Lda(0x074E + x);
    Clc();
    AdcM(0x0B);
    Sta(0x074E + x);
    Lda(Ram::Level_Player_XPosLo + x);
    AdcM(0x0A);
    Sta(Ram::Level_Player_XPosLo + x);
    Lda(0x43 + x);
    AdcM(0x0C);
    Sta(0x43 + x);
}

// CODE_23DEA3 ($23DEA3; line 41620): caps the Y speed at $40 and moves the
// player by it.
void LevelEngine::CODE_23DEA3() {
    Lda(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_23DEAF;
    Cmp(0x40);
    if (N()) goto CODE_23DEAF;
    LdaImm(0x40);
    Sta(Ram::Level_Player_YSpeed);
CODE_23DEAF:
    LdxImm(0x12);
    CODE_23DE6A();
}

// CODE_23DEB6 ($23DEB6; line 41644): queues the stripe that redraws a door
// as open -- the Layer 1 tilemap address from A's bit 0, $55, $5E and $70,
// then DATA_23DF47's four rows. The table is read at DATA_23DF47-2+X with X
// the stripe index, so it starts at the index's offset into the table, as
// the cartridge does.
void LevelEngine::CODE_23DEB6() {
    Rep(0x20);
    Stz(0x0A);
    And(0x0001);
    if (Z()) goto CODE_23DEC4;
    LdaImm(0x0400);
    Tsb(0x0A);
CODE_23DEC4:
    Lda(0x55);
    And(0x0001);
    if (Z()) goto CODE_23DED0;
    LdaImm(0x0800);
    Tsb(0x0A);
CODE_23DED0:
    Lda(0x5E);
    And(0x00F8);
    Lsr();
    Lsr();
    Lsr();
    Tsb(0x0A);
    Lda(0x70);
    And(0x0007);
    if (Z()) goto CODE_23DEEC;
    Lda(0x70);
    And(0x00F8);
    Clc();
    Adc(0x0008);
    goto CODE_23DEF1;
CODE_23DEEC:
    Lda(0x70);
    And(0x00F8);
CODE_23DEF1:
    Asl();
    Asl();
    Clc();
    AdcM(0x0A);
    Sta(0x0A);
    Phb();
    Phk(0x23);
    Plb();
    // DB = $23 until the PLB: the stripe table's `.w` operands reach low
    // WRAM through the bank's mirror.
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x0A);
    Xba();
    Sta(StripeImageUploadTable::LowByte(0) + x);
    Inx();
    Inx();
CODE_23DF06:
    Lda(Abs(static_cast<uint16_t>(kDATA_23DF47 - 2)) + x);
    Sta(StripeImageUploadTable::LowByte(0) + x);
    Inx();
    Inx();
    Cmp(0xFFFF);
    if (!Z()) goto CODE_23DF06;
    Lda(0x0A);
    Ina();
    Xba();
    Sta(0x15E8 + x);
    Lda(0x0A);
    Pha();
    And(0x03FF);
    Cmp(0x03C0);
    if (!C()) goto CODE_23DF2C;
    Pla();
    Clc();
    Adc(0x0400);
    goto CODE_23DF2D;
CODE_23DF2C:
    Pla();
CODE_23DF2D:
    Clc();
    Adc(0x0040);
    And(0x0FFF);
    Xba();
    Sta(0x15F0 + x);
    Xba();
    Ina();
    Xba();
    Sta(0x15F8 + x);
    Dex();
    Dex();
    Stx(Ram::Global_StripeImageUploadIndexLo);
    Sep(0x20);
    Plb();
}

// CODE_23DF67 ($23DF67; line 41739): the controller-type merge. With
// controller type 0 the second pad byte's Y/X bits are ORed into the first;
// otherwise B moves to bit 6 and bit 7 comes from the second byte. Then the
// current character's pad goes to $17/$18.
void LevelEngine::CODE_23DF67() {
    Phb();
    Phk(0x23);
    Plb();
    Lda(Smas::SRAM_SMAS_Global_ControllerTypeX);
    if (!Z()) goto CODE_23DF8A;
    Lda(Ram::Global_ControllerHold2P1);
    And(0xC0);
    Tsb(Ram::Global_ControllerHold1P1);
    Lda(Ram::Global_ControllerPress2P1);
    And(0xC0);
    Tsb(Ram::Global_ControllerPress1P1);
    Lda(Ram::Global_ControllerHold2P2);
    And(0xC0);
    Tsb(Ram::Global_ControllerHold1P2);
    Lda(Ram::Global_ControllerPress2P2);
    And(0xC0);
    Tsb(Ram::Global_ControllerPress1P2);
    goto CODE_23DFDE;
CODE_23DF8A:
    Lda(Ram::Global_ControllerHold1P1);
    And(0x80);
    Lsr();
    Tsb(Ram::Global_ControllerHold1P1);
    Lda(Ram::Global_ControllerHold2P1);
    And(0xC0);
    Sta(0x00);
    Lda(Ram::Global_ControllerHold1P1);
    And(0x7F);
    OraM(0x00);
    Sta(Ram::Global_ControllerHold1P1);
    Lda(Ram::Global_ControllerPress1P1);
    And(0x80);
    Lsr();
    Tsb(Ram::Global_ControllerPress1P1);
    Lda(Ram::Global_ControllerPress2P1);
    And(0xC0);
    Sta(0x00);
    Lda(Ram::Global_ControllerPress1P1);
    And(0x7F);
    OraM(0x00);
    Sta(Ram::Global_ControllerPress1P1);
    Lda(Ram::Global_ControllerHold1P2);
    And(0x80);
    Lsr();
    Tsb(Ram::Global_ControllerHold1P2);
    Lda(Ram::Global_ControllerHold2P2);
    And(0xC0);
    Sta(0x00);
    Lda(Ram::Global_ControllerHold1P2);
    And(0x7F);
    OraM(0x00);
    Sta(Ram::Global_ControllerHold1P2);
    Lda(Ram::Global_ControllerPress1P2);
    And(0x80);
    Lsr();
    Tsb(Ram::Global_ControllerPress1P2);
    Lda(Ram::Global_ControllerPress2P2);
    And(0xC0);
    Sta(0x00);
    Lda(Ram::Global_ControllerPress1P2);
    And(0x7F);
    OraM(0x00);
    Sta(Ram::Global_ControllerPress1P2);
CODE_23DFDE:
    Phx();
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerHold1P1 + x);
    Sta(Ram::Global_ControllerHold1);
    Lda(Ram::Global_ControllerPress1P1 + x);
    Sta(Ram::Global_ControllerPress1);
    Plx();
    Plb();
}

} // namespace Games::SMB3
