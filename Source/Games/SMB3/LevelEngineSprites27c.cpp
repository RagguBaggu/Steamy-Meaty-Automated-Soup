// The level engine's routines, $27C9F6-$27E05B (M5, the sprites; see LevelEngine.h):
// the extended sprites (the enemies' projectiles, the micro-Goombas, the
// smoke puffs, the lava splash) with their shared movement, drawing and
// player-contact helpers, the shooter sprites (cannons, Bullet Bill
// launchers, the Rocky Wrench spawner, the pipes that spawn Goombas),
// CODE_27DCA1 (the level loop's JSL after the three sprite passes: the
// dynamic door-and-letters graphics drawn round the player while $034E
// counts) and the player's skid dust (CODE_27DDD1).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Operands were taken from the
// cartridge's bytes (Tools/Smb3Index/explain.py), not from label names.
//
// CODE_27DC88 (find a free sprite slot) ends `PLA / PLA / RTS` when there
// is none: every call site checks Unwound().

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_21AF6E = 0x21AF6E;  // the OAM offsets CODE_27D72B hands out (read `.w`: DB-relative)
constexpr uint32_t kDATA_21C731 = 0x21C731;
constexpr uint32_t kDATA_21C77A = 0x21C77A;  // CODE_27D78B's two starting OAM offsets (`.w`: DB-relative)
constexpr uint32_t kDATA_21C7A6 = 0x21C7A6;
constexpr uint32_t kDATA_21C7AE = 0x21C7AE;
constexpr uint32_t kDATA_21C7B6 = 0x21C7B6;
constexpr uint32_t kDATA_21C7BE = 0x21C7BE;
constexpr uint32_t kDATA_21C7C0 = 0x21C7C0;
constexpr uint32_t kDATA_21C7C2 = 0x21C7C2;
constexpr uint32_t kDATA_21C7C6 = 0x21C7C6;
constexpr uint32_t kDATA_21C7CA = 0x21C7CA;
constexpr uint32_t kDATA_21C7CB = 0x21C7CB;
constexpr uint32_t kDATA_21C7D2 = 0x21C7D2;
constexpr uint32_t kDATA_21C7D6 = 0x21C7D6;
constexpr uint32_t kDATA_21C7D8 = 0x21C7D8;
constexpr uint32_t kDATA_21C7DA = 0x21C7DA;
constexpr uint32_t kDATA_21C7EE = 0x21C7EE;
constexpr uint32_t kDATA_21C7F4 = 0x21C7F4;
constexpr uint32_t kDATA_21C7FA = 0x21C7FA;
constexpr uint32_t kDATA_21C7FC = 0x21C7FC;
constexpr uint32_t kDATA_21C800 = 0x21C800;
constexpr uint32_t kDATA_21C808 = 0x21C808;
constexpr uint32_t kDATA_21C80C = 0x21C80C;
constexpr uint32_t kDATA_21C814 = 0x21C814;
constexpr uint32_t kDATA_21C816 = 0x21C816;
constexpr uint32_t kDATA_21C818 = 0x21C818;
constexpr uint32_t kDATA_21C81A = 0x21C81A;
constexpr uint32_t kDATA_21C81C = 0x21C81C;
constexpr uint32_t kDATA_21C820 = 0x21C820;
constexpr uint32_t kDATA_21C822 = 0x21C822;
constexpr uint32_t kDATA_21C826 = 0x21C826;
constexpr uint32_t kDATA_21C828 = 0x21C828;
constexpr uint32_t kDATA_21C82A = 0x21C82A;
constexpr uint32_t kDATA_21C82C = 0x21C82C;
constexpr uint32_t kDATA_21C82E = 0x21C82E;
constexpr uint32_t kDATA_21C832 = 0x21C832;
constexpr uint32_t kDATA_21C836 = 0x21C836;
constexpr uint32_t kDATA_21C843 = 0x21C843;
constexpr uint32_t kDATA_21C84D = 0x21C84D;
constexpr uint32_t kDATA_21C861 = 0x21C861;
constexpr uint32_t kDATA_21C875 = 0x21C875;
constexpr uint32_t kDATA_21C88B = 0x21C88B;
constexpr uint32_t kDATA_21C8A1 = 0x21C8A1;
constexpr uint32_t kDATA_21C8A3 = 0x21C8A3;
constexpr uint32_t kDATA_21C8A5 = 0x21C8A5;
constexpr uint32_t kDATA_21E984 = 0x21E984;
constexpr uint32_t kDATA_21E985 = 0x21E985;
constexpr uint32_t kDATA_27DB85_UnderDB21 = 0x21DB82;  // DATA_27DB85 ($27DB82) read `.w` under DB $21 (retail glitch)
constexpr uint32_t kDATA_27D86E = 0x27D86B;  // the shooter sprites' handlers (dw)
constexpr uint32_t kDATA_27DDBD = 0x27DDB4;
constexpr uint32_t kDATA_27DDCD = 0x27DDC4;
constexpr uint32_t kDATA_27DFF5 = 0x27DFEC;
constexpr uint32_t kDATA_27DFF8 = 0x27DFEF;
constexpr uint32_t kDATA_27E14C = 0x27E143;
constexpr uint32_t kDATA_27E158 = 0x27E14F;
constexpr uint32_t kDATA_27E164 = 0x27E15B;
constexpr uint32_t kDATA_27E16A = 0x27E161;
constexpr uint32_t kDATA_27E170 = 0x27E167;
constexpr uint32_t kDATA_27E176 = 0x27E16D;

} // namespace

// SMB3_ExtSpr10_MagicWand_CODE_27C9F6 ($27C9F6; line 123952).
void LevelEngine::SMB3_ExtSpr10_MagicWand_CODE_27C9F6() {
    CODE_27D72B();
    if (Z()) goto CODE_27C9FC;
    return;
CODE_27C9FC:
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + y);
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
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Sbc(0x04);
    Sta(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Sta(0x0809 + y); // SMB3_OAMBuffer[$02].YDisp
    Clc();
    Adc(0x08);
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    Sta(0x080D + y); // SMB3_OAMBuffer[$03].YDisp
    Rep(0x20);
    Lda(0x1CFE);
    And(0x00FF);
    Lsr();
    Lda(0x1CFD);
    And(0x0007);
    if (!C()) goto CODE_27CA3F;
    Eor(0x0007);
CODE_27CA3F:
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C7A6 + x);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Lda(kDATA_21C7AE + x);
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Ina();
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Lda(kDATA_21C7B6 + x);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Ora(0x40);
    Sta(0x080B + y); // SMB3_OAMBuffer[$02].Prop
    Sta(0x080F + y); // SMB3_OAMBuffer[$03].Prop
    And(0x80);
    if (Z()) goto CODE_27CA8A;
    Lda(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Lda(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Dea();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Lda(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Ina();
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Lda(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Dea();
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
CODE_27CA8A:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Lda(0xDB);
    And(0x01);
    Sta(0x0A22 + y); // SMB3_OAMTileSizeBuffer[$02].Slot
    Sta(0x0A23 + y); // SMB3_OAMTileSizeBuffer[$03].Slot
    Sep(0x10);
    Ldx(0x9B);
    CODE_27D305(); return;
}

// SMB3_ExtSpr0F_LavaLotusFire_Main ($27CAAE; line 123796).
void LevelEngine::SMB3_ExtSpr0F_LavaLotusFire_Main() {
    Lda(0x9C);
    if (!Z()) { SMB3_ExtSpr0F_LavaLotusFire_CODE_27CB05(); return; }
    Lda(0x0597 + x);
    if (Z()) goto CODE_27CABF;
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) goto CODE_27CABF;
    DecM(0x0597 + x);
CODE_27CABF:
    Lda(0x06C7 + x);
    if (Z()) goto CODE_27CAF9;
    Ldy(0x06BD + x);
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    Cmp(0x02);
    if (!Z()) goto CODE_27CAEF;
    Lda(Ram::Level_NorSpr_SpriteID + y);
    Cmp(Def::SpriteID_NorSpr067_LavaLotus);
    if (!Z()) goto CODE_27CAEF;
    Lda(Ram::NorSpr067_LavaLotus_FireballSpawnTimer + y);
    Cmp(0x4F);
    if (!C()) goto CODE_27CAEF;
    Lda(0x0565);
    IncM(Ram::Level_ExtSpr_XPosLo + x);
    And(0x02);
    if (!Z()) goto CODE_27CAEC;
    DecM(Ram::Level_ExtSpr_XPosLo + x);
    DecM(Ram::Level_ExtSpr_XPosLo + x);
CODE_27CAEC:
    SMB3_ExtSpr0F_LavaLotusFire_CODE_27CB05(); return;
CODE_27CAEF:
    LdaImm(0x00);
    Sta(0x06C7 + x);
    LdaImm(0xC0);
    Sta(0x0597 + x);
CODE_27CAF9:
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) { SMB3_ExtSpr0F_LavaLotusFire_CODE_27CB05(); return; }
    SMB3_UpdateExtendedSpritePosition_X();
    SMB3_UpdateExtendedSpritePosition_Y();
    SMB3_ExtSpr0F_LavaLotusFire_CODE_27CB05();
}

// SMB3_ExtSpr0F_LavaLotusFire_CODE_27CB05 ($27CB05; line 123838).
void LevelEngine::SMB3_ExtSpr0F_LavaLotusFire_CODE_27CB05() {
    Lda(0x0597 + x);
    if (!Z()) goto CODE_27CB0D;
    CODE_27D382(); return;
CODE_27CB0D:
    Cmp(0x30);
    if (C()) goto CODE_27CB1A;
    Txa();
    Asl();
    AdcM(0x0597 + x);
    And(0x02);
    if (!Z()) goto CODE_27CB73;
CODE_27CB1A:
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
    Lda(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Sta(0x0804 + y); // SMB3_OAMBuffer[$01].XDisp
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Clc();
    Adc(0x08);
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    Lda(0x0565);
    Lsr();
    Lsr();
    Lsr();
    LdaImm(0x18);
    if (!C()) goto CODE_27CB4D;
    LdaImm(0x1A);
CODE_27CB4D:
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    LdaImm(0x23);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Sep(0x10);
    CODE_27D305(); return;
CODE_27CB73:
    return;
}

// SMB3_ExtSpr0E_Bubble_Main ($27CB74; line 123700).
void LevelEngine::SMB3_ExtSpr0E_Bubble_Main() {
    Lda(0x9C);
    if (!Z()) { SMB3_ExtSpr0E_Bubble_CODE_27CBB7(); return; }
    Lda(0x06D1 + x);
    if (!Z()) goto CODE_27CB80;
    CODE_27D382(); return;
CODE_27CB80:
    Lda(0x06C7 + x);
    if (!Z()) goto CODE_27CBA5;
    SMB3_UpdateExtendedSpritePosition_Y();
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    if (N()) goto CODE_27CB97;
    Sec();
    Sbc(0x07);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    if (!N()) goto CODE_27CBA2;
    if (N()) goto CODE_27CB9F;
CODE_27CB97:
    Clc();
    Adc(0x07);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    if (N()) goto CODE_27CBA2;
CODE_27CB9F:
    IncM(0x06C7 + x);
CODE_27CBA2:
    SMB3_ExtSpr0E_Bubble_CODE_27CBB7(); return;
CODE_27CBA5:
    IncM(0x06BD + x);
    Lda(0x06BD + x);
    And(0x30);
    if (Z()) { SMB3_ExtSpr0E_Bubble_CODE_27CBB7(); return; }
    DecM(Ram::Level_ExtSpr_YPosLo + x);
    if (!Z()) { SMB3_ExtSpr0E_Bubble_CODE_27CBB7(); return; }
    DecM(Ram::Level_ExtSpr_YPosHi + x);
    SMB3_ExtSpr0E_Bubble_CODE_27CBB7();
}

// SMB3_ExtSpr0E_Bubble_CODE_27CBB7 ($27CBB7; line 123737).
void LevelEngine::SMB3_ExtSpr0E_Bubble_CODE_27CBB7() {
    Lda(0x0565);
    And(0x0C);
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21C731 + y);
    Sta(0x00);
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
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Clc();
    Adc(0x08);
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Clc();
    AdcM(0x00);
    Sec();
    SbcM(0x0210);
    Sta(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Sta(0x0804 + y); // SMB3_OAMBuffer[$01].XDisp
    LdaImm(0xC6);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    LdaImm(0x23);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Sep(0x10);
}

// CODE_27CC1B ($27CC1B; line 70819).
void LevelEngine::CODE_27CC1B() {
    SMB3_UpdateExtendedSpritePosition_X();
    SMB3_UpdateExtendedSpritePosition_Y();
    CODE_27CC21();
}

// CODE_27CC21 ($27CC21; line 70822).
void LevelEngine::CODE_27CC21() {
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    if (N()) goto CODE_27CC2A;
    Cmp(0x6E);
    if (C()) { CODE_27CC30(); return; }
CODE_27CC2A:
    IncM(Ram::Level_ExtSpr_YSpeed + x);
    IncM(Ram::Level_ExtSpr_YSpeed + x);
    CODE_27CC30();
}

// CODE_27CC30 ($27CC30; line 70830). RTS.
void LevelEngine::CODE_27CC30() {}

// SMB3_ExtSpr0B_Cannonball_Main ($27CC31; line 123460).
void LevelEngine::SMB3_ExtSpr0B_Cannonball_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_27CC46;
    CODE_27CC1B();
    CODE_27CD5F();
    Lda(0x06C7 + x);
    if (!Z()) goto CODE_27CC46;
    DecM(Ram::Level_ExtSpr_YSpeed + x);
    DecM(Ram::Level_ExtSpr_YSpeed + x);
CODE_27CC46:
    CODE_27D72B();
    if (!Z()) { CODE_27CC30(); return; }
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
    LdaImm(0x2A);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Sta(0x080B + y); // SMB3_OAMBuffer[$02].Prop
    Sta(0x080F + y); // SMB3_OAMBuffer[$03].Prop
    LdaImm(0xCE);
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Ina();
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    LdaImm(0xCC);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Lda(0xDB);
    And(0x01);
    Sta(0x0A22 + y); // SMB3_OAMTileSizeBuffer[$02].Slot
    Sta(0x0A23 + y); // SMB3_OAMTileSizeBuffer[$03].Slot
    Sep(0x10);
    Lda(0x06C7 + x);
    OraM(Ram::Level_Player_DeathState);
    OraM(0x0583);
    if (!Z()) goto CODE_27CD25;
    LdyImm(0x00);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_27CCBB;
    Lda(0x056F);
    if (!Z()) goto CODE_27CCBB;
    Iny();
CODE_27CCBB:
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Sec();
    SbcM(0x70);
    Sec();
    SbcM(kDATA_21C7BE + y);
    CmpM(kDATA_21C7C0 + y);
    if (C()) goto CODE_27CD25;
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sec();
    SbcM(0x5E);
    Cmp(0x14);
    if (C()) goto CODE_27CD25;
    Lda(Ram::Level_Player_StarPowerTimer);
    if (!Z()) goto CODE_27CD09;
    Lda(Ram::Level_Player_YSpeed);
    if (N()) goto CODE_27CD22;
    Lda(Ram::Level_ExtSpr_YPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Sec();
    Sbc(0x0013);
    Sta(0xD8);
    Sep(0x20);
    CmpM(Ram::Level_Player_OnScreenYPos);
    Php();
    Ldy(Ram::Level_Player_IsAboveTopOfLevelFlag);
    if (!N()) goto CODE_27CD06;
    Ldy(0xD9);
    if (N()) goto CODE_27CD06;
    Plp();
    if (C()) goto CODE_27CD22;
    goto CODE_27CD09;
CODE_27CD06:
    Plp();
    if (!C()) goto CODE_27CD22;
CODE_27CD09:
    LdaImm(0x01);
    Sta(0x06C7 + x);
    LdaImm(0x00);
    Sta(Ram::Level_ExtSpr_XSpeed + x);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    LdaImm(0xD0);
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    SMB3_ExtSpr0B_Cannonball_CODE_27CD26(); return;
CODE_27CD22:
    CODE_27D339(); return;
CODE_27CD25:
    return;
}

// SMB3_ExtSpr0B_Cannonball_CODE_27CD26 ($27CD26; line 123587).
void LevelEngine::SMB3_ExtSpr0B_Cannonball_CODE_27CD26() {
    CODE_278ADB();
    LdaImm(0x85);
    SMB3_ExtSpr0B_Cannonball_CODE_27CD2B();
}

// SMB3_ExtSpr0B_Cannonball_CODE_27CD2B ($27CD2B; line 123590).
void LevelEngine::SMB3_ExtSpr0B_Cannonball_CODE_27CD2B() {
    Clc();
    AdcM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    Sta(0x079F + y);
    IncM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    LdaImm(0x30);
    Sta(0x07A4 + y);
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Sec();
    SbcM(0x0543);
    Sbc(0x06);
    Cmp(0xC0);
    if (!C()) goto CODE_27CD49;
    LdaImm(0x05);
CODE_27CD49:
    Sta(0x07A9 + y);
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Sta(0x07AE + y);
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    SbcM(0x0211);
    Sta(0x0251 + y);
}

// CODE_27CD5F ($27CD5F; line 70839).
void LevelEngine::CODE_27CD5F() {
    Lda(0x05FC);
    if (Z()) goto CODE_27CD7A;
    LdyImm(0x00);
    Lda(0x0780);
    if (!N()) goto CODE_27CD6C;
    Dey();
CODE_27CD6C:
    Clc();
    AdcM(Ram::Level_ExtSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + x);
    Tya();
    AdcM(Ram::Level_ExtSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + x);
CODE_27CD7A:
    return;
}

// SMB3_ExtSpr0A_ThrownWrench_Main ($27CD7B; line 123375).
void LevelEngine::SMB3_ExtSpr0A_ThrownWrench_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_27CD90;
    CODE_27CD5F();
    SMB3_UpdateExtendedSpritePosition_X();
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    if (Z()) goto CODE_27CD8D;
    IncM(Ram::Level_ExtSpr_YSpeed + x);
CODE_27CD8D:
    SMB3_UpdateExtendedSpritePosition_Y();
CODE_27CD90:
    CODE_27D305();
    CODE_27D72B();
    if (!Z()) goto CODE_27CE15;
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    And(0x80);
    Sta(0x00);
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Ldy(0xC6 + x);
    Lda(0x0565);
    Lsr();
    Clc();
    AdcM(0x9B);
    And(0x0003);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C7C2 + x);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Lda(kDATA_21C7C6 + x);
    EorM(0x00);
    Ora(0x20);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    And(0x80);
    if (Z()) goto CODE_27CDE5;
    Lda(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pha();
    Lda(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pla();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
CODE_27CDE5:
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    CODE_27CE16();
    Lda(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Sta(0x0804 + y); // SMB3_OAMBuffer[$01].XDisp
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Clc();
    Adc(0x08);
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Sep(0x10);
CODE_27CE15:
    return;
}

// CODE_27CE16 ($27CE16; line 70862).
void LevelEngine::CODE_27CE16() {
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Sec();
    SbcM(0x0543);
    Sta(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Sta(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
}

// SMB3_ExtSpr08_WandBlast_Main ($27CE2B; line 123209).
void LevelEngine::SMB3_ExtSpr08_WandBlast_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_27CE35;
    SMB3_UpdateExtendedSpritePosition_X();
    SMB3_UpdateExtendedSpritePosition_Y();
CODE_27CE35:
    CODE_27D72B();
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Ldy(0xC6 + x);
    Lda(0x06D1 + x);
    And(0x00FF);
    Tax();
    Sep(0x20);
    LdaImm(0xBE);
    Cpx(0x00E0);
    if (C()) goto CODE_27CE61;
    LdaImm(0xBA);
    Cpx(0x00C0);
    if (C()) goto CODE_27CE61;
    LdaImm(0xBC);
CODE_27CE61:
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    CODE_27CE16();
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Clc();
    Adc(0x08);
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    Lda(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Sta(0x0804 + y); // SMB3_OAMBuffer[$01].XDisp
    Txa();
    Lsr();
    Ror();
    And(0x80);
    Sta(0x00);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    Ror();
    And(0x80);
    Ora(0x22);
    EorM(0x00);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    And(0x80);
    if (Z()) goto CODE_27CEAF;
    Lda(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pha();
    Lda(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pla();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
CODE_27CEAF:
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Ply();
    Sep(0x10);
    CODE_27D305(); return;
}

// SMB3_ExtSpr09_PowerDownSuit_Main ($27CEC9; line 123302).
void LevelEngine::SMB3_ExtSpr09_PowerDownSuit_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_27CED0;
    CODE_27CC1B();
CODE_27CED0:
    CODE_27D72B();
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
    Ldy(0xC6 + x);
    Lda(0x06C7 + x);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C7D2 + x);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Cpx(0x0000);
    if (Z()) goto CODE_27CF02;
    Ora(0x40);
CODE_27CF02:
    Sta(0x080B + y); // SMB3_OAMBuffer[$02].Prop
    Sta(0x080F + y); // SMB3_OAMBuffer[$03].Prop
    Txa();
    Asl();
    Tax();
    Lda(kDATA_21C7CA + x);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Lda(kDATA_21C7CB + x);
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Ina();
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Phy();
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Lda(0xDB);
    And(0x01);
    Sta(0x0A22 + y); // SMB3_OAMTileSizeBuffer[$02].Slot
    Sta(0x0A23 + y); // SMB3_OAMTileSizeBuffer[$03].Slot
    Ply();
    CODE_27CF49();
    Sep(0x10);
}

// CODE_27CF49 ($27CF49; line 70880).
void LevelEngine::CODE_27CF49() {
    CODE_27CE16();
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Sta(0x0809 + y); // SMB3_OAMBuffer[$02].YDisp
    Clc();
    Adc(0x08);
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    Sta(0x080D + y); // SMB3_OAMBuffer[$03].YDisp
    Lda(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Sta(0x0804 + y); // SMB3_OAMBuffer[$01].XDisp
    Clc();
    Adc(0x08);
    Sta(0x0808 + y); // SMB3_OAMBuffer[$02].XDisp
    Sta(0x080C + y); // SMB3_OAMBuffer[$03].XDisp
}

// SMB3_ExtSpr07_SpikeBall_Main ($27CF6B; line 123115).
void LevelEngine::SMB3_ExtSpr07_SpikeBall_Main() {
    Lda(0x9C);
    if (!Z()) { SMB3_ExtSpr07_SpikeBall_CODE_27CF7D(); return; }
    Lda(0x06C7 + x);
    if (Z()) goto CODE_27CF7A;
    CODE_27CC1B();
    SMB3_ExtSpr07_SpikeBall_CODE_27CF7D(); return;
CODE_27CF7A:
    SMB3_UpdateExtendedSpritePosition_X();
    SMB3_ExtSpr07_SpikeBall_CODE_27CF7D();
}

// SMB3_ExtSpr07_SpikeBall_CODE_27CF7D ($27CF7D; line 123125).
void LevelEngine::SMB3_ExtSpr07_SpikeBall_CODE_27CF7D() {
    CODE_27D72B();
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Clc();
    Adc(0x0008);
    Sta(0xDA);
    Sep(0x20);
    Rep(0x10);
    Ldy(0xC6 + x);
    LdaImm(0x94);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    CODE_27CF49();
    Lda(0x0565);
    Lsr();
    Lsr();
    Lsr();
    Ror();
    And(0x80);
    Ora(0x2A);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Eor(0xC0);
    Sta(0x080B + y); // SMB3_OAMBuffer[$02].Prop
    Sta(0x080F + y); // SMB3_OAMBuffer[$03].Prop
    And(0x80);
    if (Z()) goto CODE_27CFD7;
    Lda(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Pha();
    Lda(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Pla();
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
CODE_27CFD7:
    Lda(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    And(0x80);
    if (Z()) goto CODE_27CFEC;
    Lda(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pha();
    Lda(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pla();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
CODE_27CFEC:
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Lda(0xDB);
    And(0x01);
    Sta(0x0A22 + y); // SMB3_OAMTileSizeBuffer[$02].Slot
    Sta(0x0A23 + y); // SMB3_OAMTileSizeBuffer[$03].Slot
    Sep(0x10);
    Lda(0x06C7 + x);
    if (!Z()) goto CODE_27D012;
    CODE_27D305(); return;
CODE_27D012:
    return;
}

// SMB3_ExtSpr06_MicroGoomba_Main ($27D013; line 122912).
void LevelEngine::SMB3_ExtSpr06_MicroGoomba_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_27D01A;
    SMB3_ExtSpr06_MicroGoomba_CODE_27D0DC(); return;
CODE_27D01A:
    Lda(0x06C7 + x);
    if (!Z()) goto CODE_27D022;
    SMB3_ExtSpr06_MicroGoomba_CODE_27D0AE(); return;
CODE_27D022:
    if (!N()) goto CODE_27D02A;
    CODE_27CC1B();
    SMB3_ExtSpr06_MicroGoomba_CODE_27D0DC(); return;
CODE_27D02A:
    Ldy(Ram::Level_Player_StarPowerTimer);
    if (!Z()) goto CODE_27D04F;
    Ldy(Ram::Level_Player_IsSwimmingFlag);
    if (!Z()) goto CODE_27D04F;
    IncM(Ram::Level_Player_NumberOfClingingMicroGoombas);
    Cmp(0x05);
    if (C()) goto CODE_27D044;
    Lda(Ram::Global_FrameCounter);
    And(0x0F);
    if (!Z()) goto CODE_27D044;
    IncM(0x06C7 + x);
CODE_27D044:
    Lda(Ram::Global_ControllerPress1);
    And(0xFF);  // any button: shake the micro-Goombas off
    if (Z()) goto CODE_27D065;
    DecM(0x06C7 + x);
    if (!Z()) goto CODE_27D065;
CODE_27D04F:
    LdaImm(0xFF);
    Sta(0x06C7 + x);
    LdaImm(0xE0);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    LdaImm(0x08);
    Ldy(Ram::Global_RandomByte02 + x);
    if (!N()) goto CODE_27D062;
    LdaImm(0xF8);
CODE_27D062:
    Sta(Ram::Level_ExtSpr_XSpeed + x);
CODE_27D065:
    IncM(0x06BD + x);
    Lda(0x06BD + x);
    Lsr();
    Lsr();
    And(0x1F);
    Cmp(0x10);
    And(0x0F);
    if (!C()) goto CODE_27D079;
    Eor(0x0F);
    Adc(0x00);
CODE_27D079:
    Clc();
    Ldy(0x056F);
    if (!Z()) goto CODE_27D083;
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_27D087;
CODE_27D083:
    Lsr();
    Clc();
    Adc(0x08);
CODE_27D087:
    AdcM(Ram::Level_Player_YPosLo);
    Sta(Ram::Level_ExtSpr_YPosLo + x);
    Lda(Ram::Level_Player_YPosHi);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + x);
    Lda(0x06BD + x);
    And(0x1F);
    Cmp(0x10);
    And(0x0F);
    if (!C()) goto CODE_27D0A2;
    Eor(0x0F);
    Adc(0x00);
CODE_27D0A2:
    Sec();
    Sbc(0x03);
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_ExtSpr_XPosLo + x);
    SMB3_ExtSpr06_MicroGoomba_CODE_27D0DC(); return;
}

// SMB3_ExtSpr06_MicroGoomba_CODE_27D0AE ($27D0AE; line 122998).
void LevelEngine::SMB3_ExtSpr06_MicroGoomba_CODE_27D0AE() {
    SMB3_UpdateExtendedSpritePosition_X();
    SMB3_UpdateExtendedSpritePosition_Y();
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    Cmp(0x10);
    if (!N()) goto CODE_27D0BE;
    IncM(Ram::Level_ExtSpr_YSpeed + x);
CODE_27D0BE:
    Lda(Ram::Global_FrameCounter);
    And(0x00);
    if (!Z()) { SMB3_ExtSpr06_MicroGoomba_CODE_27D0DC(); return; }
    Lda(0x06BD + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21C7D6 + y);
    Sta(Ram::Level_ExtSpr_XSpeed + x);
    CmpM(kDATA_21C7D8 + y);
    if (!Z()) { SMB3_ExtSpr06_MicroGoomba_CODE_27D0DC(); return; }
    IncM(0x06BD + x);
    SMB3_ExtSpr06_MicroGoomba_CODE_27D0DC();
}

// SMB3_ExtSpr06_MicroGoomba_CODE_27D0DC ($27D0DC; line 123019).
void LevelEngine::SMB3_ExtSpr06_MicroGoomba_CODE_27D0DC() {
    CODE_27D72B();
    if (Z()) goto CODE_27D0E4;
    SMB3_ExtSpr06_MicroGoomba_CODE_27D170(); return;
CODE_27D0E4:
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Sep(0x20);
    Ldy(0xC6 + x);
    Lda(0x06C7 + x);
    if (Z()) goto CODE_27D115;
    if (N()) goto CODE_27D115;
    Txa();
    Asl();
    Asl();
    Asl();
    Asl();
    EorM(0x06BD + x);
    And(0x10);
    if (Z()) goto CODE_27D115;
    Phx();
    Rep(0x20);
    Txa();
    Asl();
    Tax();
    Sep(0x20);
    Ldy(kDATA_21C7DA + x);
    Plx();
CODE_27D115:
    CODE_27CE16();
    Lda(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Sta(0x0804 + y); // SMB3_OAMBuffer[$01].XDisp
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    LdaImm(0xFE);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    LdxImm(0x0002);
    Lda(0x0565);
    And(0x08);
    if (Z()) goto CODE_27D13A;
    LdxImm(0x0042);
CODE_27D13A:
    Txa();
    Ora(0x20);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Ply();
    Rep(0x20);
    Lda(0x9B);  // 16-bit, and the USA build has no AND #$00FF: X picks up $9C (retail)
    Tax();
    Sep(0x20);
    Lda(0x06C7 + x);
    if (Z()) { SMB3_ExtSpr06_MicroGoomba_CODE_27D173(); return; }
    if (!N()) { SMB3_ExtSpr06_MicroGoomba_CODE_27D170(); return; }
    LdaImm(0xA6);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    SMB3_ExtSpr06_MicroGoomba_CODE_27D170();
}

// SMB3_ExtSpr06_MicroGoomba_CODE_27D170 ($27D16D; line 123098).
void LevelEngine::SMB3_ExtSpr06_MicroGoomba_CODE_27D170() {
    Sep(0x10);
}

// SMB3_ExtSpr06_MicroGoomba_CODE_27D173 ($27D170; line 123102).
void LevelEngine::SMB3_ExtSpr06_MicroGoomba_CODE_27D173() {
    Sep(0x10);
    CODE_27D305(); return;
}

// SMB3_ExtSpr01_Hammer_Main ($27D175; line 122473).
void LevelEngine::SMB3_ExtSpr01_Hammer_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_27D17F;
    CODE_27D234(); return;
CODE_27D17F:
    Lda(0x06C7 + x);
    And(0x0F);
    if (!Z()) { SMB3_ExtSpr01_Hammer_CODE_27D189(); return; }
    CODE_27D22E(); return;
}

// SMB3_ExtSpr01_Hammer_CODE_27D189 ($27D186; line 122484).
void LevelEngine::SMB3_ExtSpr01_Hammer_CODE_27D189() {
    DecM(0x06C7 + x);
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr01_Hammer);
    if (!Z()) goto CODE_27D19F;
    Lda(0x06C7 + x);
    And(0x0F);
    if (!Z()) goto CODE_27D19F;
    LdaImm(Def::Define_SMAS_Sound0060_EnemyProjectileThrow);
    Sta(Ram::Global_SoundCh1);
CODE_27D19F:
    Lda(0x06C7 + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Sty(0x01);
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    Cmp(0x02);
    if (!Z()) goto CODE_27D1B7;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + y);
    And(0xC0);
    if (Z()) goto CODE_27D1BA;
CODE_27D1B7:
    CODE_27D382(); return;
CODE_27D1BA:
    Lda(0x0679 + y);
    And(0x40);
    Sta(0x02);
    Asl();
    Asl();
    Rol();
    And(0x01);
    Sta(0x00);
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr01_Hammer);
    if (Z()) goto CODE_27D1D3;
    IncM(0x00);
    IncM(0x00);
CODE_27D1D3:
    Lda(Ram::Level_NorSpr_SpriteID + y);
    Cmp(Def::SpriteID_NorSpr086_SledgeBro);
    if (!Z()) goto CODE_27D1E1;
    Lda(0x00);
    Clc();
    Adc(0x04);
    Sta(0x00);
CODE_27D1E1:
    Lda(Ram::Level_NorSpr_XPosLo + y);
    Ldy(0x00);
    Clc();
    AdcM(kDATA_21C7EE + y);
    Sta(Ram::Level_ExtSpr_XPosLo + x);
    Ldy(0x00);
    Stz(0xDD);
    Lda(kDATA_21C7F4 + y);
    Sta(0xDC);
    if (!N()) goto CODE_27D1FA;
    DecM(0xDD);
CODE_27D1FA:
    Ldy(0x01);
    Lda(Ram::Level_NorSpr_YPosHi + y);
    Xba();
    Lda(Ram::Level_NorSpr_YPosLo + y);
    Rep(0x20);
    Clc();
    AdcM(0xDC);
    Sep(0x20);
    Sta(Ram::Level_ExtSpr_YPosLo + x);
    Xba();
    Sta(Ram::Level_ExtSpr_YPosHi + x);
    LdaImm(0x00);
    Ldy(Ram::Level_ExtSpr_XSpeed + x);
    if (N()) goto CODE_27D21A;
    LdaImm(0x40);
CODE_27D21A:
    CmpM(0x02);
    if (Z()) goto CODE_27D22B;
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_ExtSpr_XSpeed + x);
    IncM(0x0597 + x);
CODE_27D22B:
    CODE_27D234(); return;
}

// CODE_27D22E ($27D22B; line 70904).
void LevelEngine::CODE_27D22E() {
    IncM(0x06BD + x);
    CODE_27CC1B();
    CODE_27D234();
}

// CODE_27D234 ($27D231; line 70913).
void LevelEngine::CODE_27D234() {
    CODE_27D72B();
    if (Z()) goto CODE_27D23A;
    return;
CODE_27D23A:
    Sty(0x01);
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    Ldy(Ram::Level_ExtSpr_SpriteID + x);
    Cpy(Def::SpriteID_ExtSpr01_Hammer);
    if (Z()) goto CODE_27D248;
    Eor(0x80);
CODE_27D248:
    Lsr();
    And(0x40);
    Sta(0x00);
    Cpy(Def::SpriteID_ExtSpr01_Hammer);
    if (!Z()) goto CODE_27D259;
    Ldy(0x01);
    CODE_27D398();
    CODE_27D2F3(); return;
CODE_27D259:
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
    Ldy(0xC6 + x);
    Lda(0x06BD + x);
    And(0x000C);
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Lda(0x00);
    EorM(kDATA_21C81C + x);
    Ora(0x23);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Sta(0x080B + y); // SMB3_OAMBuffer[$02].Prop
    Sta(0x080F + y); // SMB3_OAMBuffer[$03].Prop
    Lda(0x00);
    if (Z()) goto CODE_27D293;
    Inx();
    Inx();
CODE_27D293:
    Rep(0x20);
    Txa();
    And(0x0003);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C820 + x);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Lda(kDATA_21C822 + x);
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Ina();
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Lda(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    And(0x80);
    if (Z()) goto CODE_27D2D3;
    Lda(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pha();
    Lda(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pla();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Lda(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Pha();
    Lda(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Pla();
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
CODE_27D2D3:
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Lda(0xDB);
    And(0x01);
    Sta(0x0A22 + y); // SMB3_OAMTileSizeBuffer[$02].Slot
    Sta(0x0A23 + y); // SMB3_OAMTileSizeBuffer[$03].Slot
    Ply();
    Sep(0x10);
    CODE_27D2F3();
}

// CODE_27D2F3 ($27D2F0; line 71011).
void LevelEngine::CODE_27D2F3() {
    Ldx(0x9B);
    Rep(0x10);
    Ldy(0xC6 + x);
    CODE_27CF49();
    Sep(0x10);
    Lda(0x06C7 + x);
    And(0x0F);
    if (!Z()) { CODE_27D35A(); return; }
    CODE_27D305();
}

// CODE_27D305 ($27D302; line 71020).
void LevelEngine::CODE_27D305() {
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) { CODE_27D35A(); return; }
    LdyImm(0x00);
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_27D318;
    Lda(Ram::Level_Player_DuckingFlag);
    if (!Z()) goto CODE_27D318;
    Iny();
CODE_27D318:
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Clc();
    Adc(0x08);
    Sec();
    SbcM(Ram::Level_Player_YPosLo);
    Sec();
    SbcM(kDATA_21C7FA + y);
    CmpM(kDATA_21C7FC + y);
    if (C()) { CODE_27D387(); return; }
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Clc();
    Adc(0x06);
    Sec();
    SbcM(Ram::Level_Player_XPosLo);
    Sbc(0x00);
    Cmp(0x10);
    if (C()) { CODE_27D387(); return; }
    CODE_27D339();
}

// CODE_27D339 ($27D336; line 71050).
void LevelEngine::CODE_27D339() {
    Lda(Ram::Level_Player_HurtTimer);
    OraM(Ram::Level_Player_IsTanookiStatueTimer);
    OraM(0x9C);
    OraM(Ram::Level_Player_DeathState);
    OraM(0x0583);
    OraM(Ram::Level_Player_BehindLayer1Flag);
    OraM(0x0D);
    if (!Z()) { CODE_27D387(); return; }
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr06_MicroGoomba);
    if (!Z()) goto CODE_27D35B;
    LdaImm(0x05);
    Sta(0x06C7 + x);
    CODE_27D35A();
    return;
    // CODE_27D35B ($27D358) sits after CODE_27D35A's RTS and is reached
    // only by the branch above.
CODE_27D35B:
    Cmp(Def::SpriteID_ExtSpr10_MagicWand);
    if (!Z()) goto CODE_27D378;
    IncM(0x07BE);
    LdaImm(0x01);
    Sta(0x02D9);
    LdaImm(Def::LevelMusic_PassedBoss);
    Sta(Ram::Global_MusicCh1);
    LdaImm(0x60);
    Sta(0x02E3);
    LdaImm(0x01);
    Sta(0x02E4);
    CODE_27D382(); return;
CODE_27D378:
    Lda(Ram::Level_Player_StarPowerTimer);
    if (!Z()) { CODE_27D388(); return; }
    CODE_27A4C7();
}

// CODE_27D35A ($27D357; line 71064). RTS.
void LevelEngine::CODE_27D35A() {}

// CODE_27D382 ($27D37F; line 71091).
void LevelEngine::CODE_27D382() {
    LdaImm(Def::SpriteID_ExtSpr00_NoSprite);
    Sta(Ram::Level_ExtSpr_SpriteID + x);
    CODE_27D387();
}

// CODE_27D387 ($27D384; line 71094). RTS.
void LevelEngine::CODE_27D387() {}

// CODE_27D388 ($27D385; line 71097).
void LevelEngine::CODE_27D388() {
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    CODE_27D38D();
}

// CODE_27D38D ($27D38A; line 71100).
void LevelEngine::CODE_27D38D() {
    LdaImm(Def::SpriteID_ExtSpr16_SmokePuff);
    Sta(Ram::Level_ExtSpr_SpriteID + x);
    LdaImm(0x1F);
    Sta(0x06C7 + x);
}

// CODE_27D398 ($27D395; line 71107).
void LevelEngine::CODE_27D398() {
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
    Ldy(0xC6 + x);
    Lda(0x06BD + x);
    And(0x001C);
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Lda(0xD9);
    Sta(0xDC);
    Lda(0xDB);
    Sta(0xDD);
    Lda(0x00);
    EorM(kDATA_21C800 + x);
    Ora(0x21);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Sta(0x080B + y); // SMB3_OAMBuffer[$02].Prop
    Sta(0x080F + y); // SMB3_OAMBuffer[$03].Prop
    Lda(0x00);
    if (Z()) goto CODE_27D3DC;
    Inx();
    Inx();
    Inx();
    Inx();
CODE_27D3DC:
    Rep(0x20);
    Txa();
    And(0x0007);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C808 + x);
    Sta(0xD8);
    Ina();
    Sta(0xD9);
    Lda(kDATA_21C80C + x);
    Sta(0xDA);
    Ina();
    Sta(0xDB);
    Lda(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    And(0x80);
    if (Z()) goto CODE_27D410;
    Lda(0xD8);
    Pha();
    Lda(0xD9);
    Sta(0xD8);
    Pla();
    Sta(0xD9);
    Lda(0xDA);
    Pha();
    Lda(0xDB);
    Sta(0xDA);
    Pla();
    Sta(0xDB);
CODE_27D410:
    Lda(0xD8);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Lda(0xD9);
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Lda(0xDA);
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Lda(0xDB);
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xDC);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Lda(0xDD);
    And(0x01);
    Sta(0x0A22 + y); // SMB3_OAMTileSizeBuffer[$02].Slot
    Sta(0x0A23 + y); // SMB3_OAMTileSizeBuffer[$03].Slot
    Ply();
    Sep(0x10);
}

// SMB3_ExtSpr02_Boomerang_Main ($27D442; line 122580).
void LevelEngine::SMB3_ExtSpr02_Boomerang_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_27D44C;
    CODE_27D234(); return;
CODE_27D44C:
    Lda(0x06C7 + x);
    And(0x0F);
    if (Z()) goto CODE_27D456;
    SMB3_ExtSpr01_Hammer_CODE_27D189(); return;
CODE_27D456:
    IncM(0x06BD + x);
    Lda(Ram::Global_FrameCounter);
    And(0x0A);
    if (!Z()) goto CODE_27D464;
    LdaImm(Def::Define_SMAS_Sound0063_Boomerang);
    Sta(Ram::Global_SoundCh3);
CODE_27D464:
    Lda(0x0597 + x);
    if (N()) goto CODE_27D495;
    Lda(0x06D1 + x);
    if (!Z()) goto CODE_27D495;
    Lda(0x0597 + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21C814 + y);
    Sta(Ram::Level_ExtSpr_XSpeed + x);
    CmpM(kDATA_21C816 + y);
    if (!Z()) goto CODE_27D495;
    LdaImm(0x30);
    Sta(0x06D1 + x);
    IncM(0x0597 + x);
    Lda(0x05B5 + x);
    if (Z()) goto CODE_27D495;
    LdaImm(0xFF);
    Sta(0x0597 + x);
CODE_27D495:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (C()) { SMB3_ExtSpr02_Boomerang_CODE_27D4BB(); return; }
    Lda(0x05B5 + x);
    Cmp(0x01);
    if (!C()) goto CODE_27D4A6;
    Ldy(Ram::Level_ExtSpr_YSpeed + x);
    if (Z()) { SMB3_ExtSpr02_Boomerang_CODE_27D4BB(); return; }
CODE_27D4A6:
    And(0x01);
    Tay();
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21C818 + y);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    CmpM(kDATA_21C81A + y);
    if (!Z()) { SMB3_ExtSpr02_Boomerang_CODE_27D4BB(); return; }
    IncM(0x05B5 + x);
    SMB3_ExtSpr02_Boomerang_CODE_27D4BB();
}

// SMB3_ExtSpr02_Boomerang_CODE_27D4BB ($27D4B8; line 122643).
void LevelEngine::SMB3_ExtSpr02_Boomerang_CODE_27D4BB() {
    SMB3_UpdateExtendedSpritePosition_X();
    SMB3_UpdateExtendedSpritePosition_Y();
    CODE_27D234();
    Lda(0x0597 + x);
    if (!N()) goto CODE_27D50A;
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (C()) goto CODE_27D50A;
    Lda(0x06C7 + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    Cmp(0x02);
    if (!Z()) goto CODE_27D50A;
    Lda(Ram::Level_NorSpr_SpriteID + y);
    Cmp(Def::SpriteID_NorSpr082_BoomerangBro);
    if (!Z()) goto CODE_27D50A;
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Clc();
    Adc(0x08);
    Sec();
    SbcM(Ram::Level_NorSpr_YPosLo + y);
    Sec();
    Sbc(0x08);
    Cmp(0x10);
    if (C()) goto CODE_27D50A;
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Clc();
    Adc(0x08);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + y);
    Sbc(0x00);
    Cmp(0x10);
    if (C()) goto CODE_27D50A;
    CODE_27D382(); return;
CODE_27D50A:
    return;
}

// SMB3_ExtSpr03_UnusedProjectile_Main ($27D508; line 122697).
void LevelEngine::SMB3_ExtSpr03_UnusedProjectile_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_27D512;
    CODE_27D234(); return;
CODE_27D512:
    Lda(0x06C7 + x);
    And(0x0F);
    if (Z()) goto CODE_27D51C;
    SMB3_ExtSpr01_Hammer_CODE_27D189(); return;
CODE_27D51C:
    DecM(0x06BD + x);
    Ldy(0x06D1 + x);
    if (Z()) goto CODE_27D52A;
    Dey();
    if (!Z()) goto CODE_27D54D;
    IncM(0x05B5 + x);
CODE_27D52A:
    Lda(Ram::Global_FrameCounter);
    And(0x00);
    if (!Z()) goto CODE_27D54D;
    Lda(0x0597 + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21C826 + y);
    Sta(Ram::Level_ExtSpr_XSpeed + x);
    CmpM(kDATA_21C828 + y);
    if (!Z()) goto CODE_27D54D;
    LdaImm(0x50);
    Sta(0x06D1 + x);
    IncM(0x0597 + x);
CODE_27D54D:
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_27D576;
    Lda(0x05B5 + x);
    if (Z()) goto CODE_27D576;
    Cmp(0x03);
    if (!C()) goto CODE_27D561;
    Ldy(Ram::Level_ExtSpr_YSpeed + x);
    if (Z()) goto CODE_27D576;
CODE_27D561:
    And(0x01);
    Tay();
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    Clc();
    AdcM(kDATA_21C82A + y);
    Sta(Ram::Level_ExtSpr_YSpeed + x);
    CmpM(kDATA_21C82C + y);
    if (!Z()) goto CODE_27D576;
    IncM(0x05B5 + x);
CODE_27D576:
    SMB3_ExtSpr02_Boomerang_CODE_27D4BB(); return;
}

// SMB3_ExtSprXX_EnemyFireball_Main ($27D576; line 122763).
void LevelEngine::SMB3_ExtSprXX_EnemyFireball_Main() {
    Lda(0x9C);
    if (!Z()) { SMB3_ExtSprXX_EnemyFireball_CODE_27D5B4(); return; }
    IncM(0x06BD + x);
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr05_PiranhaPlantFire);
    if (Z()) goto CODE_27D5AE;
    Cmp(Def::SpriteID_ExtSpr12_FireChompFire);
    if (Z()) goto CODE_27D5AE;
    CODE_27CC1B();
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    Cmp(0x30);
    if (!N()) goto CODE_27D59B;
    IncM(Ram::Level_ExtSpr_YSpeed + x);
    IncM(Ram::Level_ExtSpr_YSpeed + x);
CODE_27D59B:
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr0C_FireBroFire);
    if (!Z()) goto CODE_27D5A5;
    CODE_27C442();
CODE_27D5A5:
    SMB3_ExtSprXX_EnemyFireball_CODE_27D5B4(); return;
    // CODE_27D5A8 (JSR CODE_27CC1B / JMP CODE_27D5B4) is unreachable.
CODE_27D5AE:
    SMB3_UpdateExtendedSpritePosition_X();
    SMB3_UpdateExtendedSpritePosition_Y();
    SMB3_ExtSprXX_EnemyFireball_CODE_27D5B4();
}

// SMB3_ExtSprXX_EnemyFireball_CODE_27D5B4 ($27D5B1; line 122793).
void LevelEngine::SMB3_ExtSprXX_EnemyFireball_CODE_27D5B4() {
    CODE_27D72B();
    if (Z()) goto CODE_27D5BC;
    SMB3_ExtSprXX_EnemyFireball_CODE_27D674(); return;
CODE_27D5BC:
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
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Clc();
    Adc(0x08);
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    Lda(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Sta(0x0804 + y); // SMB3_OAMBuffer[$01].XDisp
    Lda(Ram::Level_ExtSpr_SpriteID + x);
    Cmp(Def::SpriteID_ExtSpr12_FireChompFire);
    if (!Z()) goto CODE_27D5FD;
    Lda(0x0565);
    Lsr();
    Lsr();
    LdaImm(0x88);
    if (!C()) goto CODE_27D5F2;
    LdaImm(0x8A);
CODE_27D5F2:
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    LdaImm(0x2A);
    goto CODE_27D637;
CODE_27D5FD:
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    Lsr();
    And(0x40);
    Pha();
    Rep(0x20);
    Lda(0x06BD + x);
    And(0x00FF);
    Lsr();
    Lsr();
    And(0x0003);
    Tax();
    Sep(0x20);
    Lda(kDATA_21C82E + x);
    Cpx(0x0002);
    if (Z()) goto CODE_27D62A;
    Cpx(0x0003);
    if (Z()) goto CODE_27D62A;
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    goto CODE_27D631;
CODE_27D62A:
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Ina();
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
CODE_27D631:
    Pla();
    EorM(kDATA_21C832 + x);
    Ora(0x20);
CODE_27D637:
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Ply();
    Sep(0x10);
    Ldx(0x9B);
    Lda(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x06);
    if (!Z()) goto CODE_27D671;
    Lda(0x056F);
    if (Z()) goto CODE_27D671;
    Lda(Ram::Level_Player_StarPowerTimer);
    Pha();
    LdaImm(0x10);
    Sta(Ram::Level_Player_StarPowerTimer);
    CODE_27D305();
    Pla();
    Sta(Ram::Level_Player_StarPowerTimer);
    return;
CODE_27D671:
    CODE_27D305(); return;
}

// SMB3_ExtSprXX_EnemyFireball_CODE_27D674 ($27D671; line 122896). RTS.
void LevelEngine::SMB3_ExtSprXX_EnemyFireball_CODE_27D674() {}

// SMB3_ExtSpr16_SmokePuff_Main ($27D672; line 124277).
void LevelEngine::SMB3_ExtSpr16_SmokePuff_Main() {
    Lda(0x06C7 + x);
    if (!Z()) goto CODE_27D67D;
    CODE_27D382(); return;
CODE_27D67D:
    Cmp(0x18);
    if (!C()) goto CODE_27D686;
    LdaImm(0x17);
    Sta(0x06C7 + x);
CODE_27D686:
    Lda(0x9C);
    if (!Z()) goto CODE_27D68D;
    DecM(0x06C7 + x);
CODE_27D68D:
    CODE_27D72B();
    if (!Z()) { SMB3_ExtSprXX_EnemyFireball_CODE_27D674(); return; }
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Rep(0x30);
    Sec();
    SbcM(0x0210);
    Sta(0x00);
    Clc();
    Adc(0x0008);
    Sta(0x02);
    Sep(0x20);
    Ldy(0xC6 + x);
    CODE_27CF49();
    Lda(0x0565);
    Lsr();
    Lsr();
    Lsr();
    Ror();
    And(0x80);
    Ora(0x22);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Eor(0x40);
    Sta(0x080B + y); // SMB3_OAMBuffer[$02].Prop
    Sta(0x080F + y); // SMB3_OAMBuffer[$03].Prop
    Rep(0x20);
    Lda(0x06C7 + x);
    And(0x00FF);
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Sep(0x20);
    Lda(kDATA_21C836 + x);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Lda(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    And(0x80);
    if (Z()) goto CODE_27D708;
    Lda(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pha();
    Lda(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Pla();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Lda(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Pha();
    Lda(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Pla();
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
CODE_27D708:
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x01);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Lda(0x03);
    And(0x01);
    Sta(0x0A22 + y); // SMB3_OAMTileSizeBuffer[$02].Slot
    Sta(0x0A23 + y); // SMB3_OAMTileSizeBuffer[$03].Slot
    Ply();
    Sep(0x10);
    Ldx(0x9B);
}

// CODE_27D72B ($27D728; line 71208).
void LevelEngine::CODE_27D72B() {
    Rep(0x10);
    LdaImm(0x07);
    Sta(0xDA);
    Stx(0xD8);
    Stz(0xD9);
CODE_27D735:
    LdaImm(0x00);
    Xba();
    Rep(0x20);
    Lda(0xD8);
    And(0x00FF);
    Asl();
    Tay();
    // `.w` under the caller's DB: the lava splash calls this under DB $27
    // and so reads $27AF6E, not the table (retail).
    Lda(Abs(static_cast<uint16_t>(kDATA_21AF6E)) + y);
    Sta(0xC6 + x);
    Tay();
    Sep(0x20);
    Lda(0xD8);
    Ina();
    And(0x07);
    Sta(0xD8);
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    CmpM(0x0809 + y); // SMB3_OAMBuffer[$02].YDisp
    if (!Z()) goto CODE_27D75C;
    Cmp(0xF0);
    if (Z()) goto CODE_27D786;
CODE_27D75C:
    DecM(0xDA);
    if (!N()) goto CODE_27D735;
    LdyImm(0x0080);
CODE_27D763:
    Sty(0xC6 + x);
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    CmpM(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    if (!Z()) goto CODE_27D771;
    Cmp(0xF0);
    if (Z()) goto CODE_27D786;
CODE_27D771:
    Rep(0x20);
    Tya();
    Clc();
    Adc(0x0008);
    Tay();
    Sep(0x20);
    Cpy(0x0200);
    if (!Z()) goto CODE_27D763;
    LdaImm(0x00);
    Sta(0xC6 + x);
    Sta(0xC7 + x);
CODE_27D786:
    Sep(0x10);
    Lda(0x0D);
}

// CODE_27D78B ($27D788; line 71267).
void LevelEngine::CODE_27D78B() {
    Txa();
    EorM(Ram::Global_FrameCounter);
    And(0x01);
    Tay();
    Lda(Abs(static_cast<uint16_t>(kDATA_21C77A)) + y);  // `.w` under the caller's DB
    Tay();
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    CmpM(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    if (!Z()) goto CODE_27D7AB;
    CmpM(0x0809 + y); // SMB3_OAMBuffer[$02].YDisp
    if (!Z()) goto CODE_27D7AB;
    CmpM(0x080D + y); // SMB3_OAMBuffer[$03].YDisp
    if (!Z()) goto CODE_27D7AB;
    Cmp(0xF0);
    if (Z()) goto CODE_27D7CE;
CODE_27D7AB:
    LdyImm(0x00);
CODE_27D7AD:
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    CmpM(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    if (!Z()) goto CODE_27D7C3;
    CmpM(0x0809 + y); // SMB3_OAMBuffer[$02].YDisp
    if (!Z()) goto CODE_27D7C3;
    CmpM(0x080D + y); // SMB3_OAMBuffer[$03].YDisp
    if (!Z()) goto CODE_27D7C3;
    Cmp(0xF0);
    if (Z()) goto CODE_27D7CE;
CODE_27D7C3:
    Tya();
    Clc();
    Adc(0x10);
    Tay();
    Cpy(0x40);
    if (!Z()) goto CODE_27D7AD;
    Sec();
    return;
CODE_27D7CE:
    Clc();
}

// CODE_27D7D0 ($27D7CD; line 71313).
void LevelEngine::CODE_27D7D0() {
    LdyImm(0x00);
CODE_27D7D2:
    Lda(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Cmp(0xF0);
    if (Z()) goto CODE_27D7E4;
    Tya();
    Clc();
    Adc(0x04);
    Tay();
    Cpy(0x40);
    if (!Z()) goto CODE_27D7D2;
    Sec();
    return;
CODE_27D7E4:
    Clc();
}

// SMB3_UpdateExtendedSpritePosition_X ($27D7E3; line 102800).
void LevelEngine::SMB3_UpdateExtendedSpritePosition_X() {
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(Ram::Level_ExtSpr_SubXPos + x);
    Sta(Ram::Level_ExtSpr_SubXPos + x);
    Php();
    Lda(Ram::Level_ExtSpr_XSpeed + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    LdyImm(0x00);
    if (!C()) goto L_27D802;
    Ora(0xF0);
    Dey();
L_27D802:
    Plp();
    AdcM(Ram::Level_ExtSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + x);
    Tya();
    AdcM(Ram::Level_ExtSpr_XPosHi + x);
    Sta(Ram::Level_ExtSpr_XPosHi + x);
}

// SMB3_UpdateExtendedSpritePosition_Y ($27D80F; line 102829).
void LevelEngine::SMB3_UpdateExtendedSpritePosition_Y() {
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Clc();
    AdcM(Ram::Level_ExtSpr_SubYPos + x);
    Sta(Ram::Level_ExtSpr_SubYPos + x);
    Php();
    Lda(Ram::Level_ExtSpr_YSpeed + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    LdyImm(0x00);
    if (!C()) goto L_27D82E;
    Ora(0xF0);
    Dey();
L_27D82E:
    Plp();
    AdcM(Ram::Level_ExtSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + x);
    Tya();
    AdcM(Ram::Level_ExtSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + x);
}

// SMB3_ProcessShooterSprites_Main ($27D83D; line 103470).
void LevelEngine::SMB3_ProcessShooterSprites_Main() {
    Lda(0x9C);
    OraM(0x7E3973);
    if (!Z()) { SMB3_ProcessShooterSprites_CODE_27D852(); return; }
    LdxImm(0x07);
CODE_27D84A:
    Stx(0x9B);
    SMB3_ProcessShooterSprites_Sub();
    Dex();
    if (!N()) goto CODE_27D84A;
    SMB3_ProcessShooterSprites_CODE_27D852();
}

// SMB3_ProcessShooterSprites_CODE_27D852 ($27D84F; line 103482). RTS.
void LevelEngine::SMB3_ProcessShooterSprites_CODE_27D852() {}

// SMB3_ShooterSpr00_NoShooter_Main ($27D84F; line 103481). RTS (the same
// byte as SMB3_ProcessShooterSprites_CODE_27D852).
void LevelEngine::SMB3_ShooterSpr00_NoShooter_Main() {}

// SMB3_ProcessShooterSprites_Sub ($27D850; line 103485).
void LevelEngine::SMB3_ProcessShooterSprites_Sub() {
    Lda(Ram::Level_ShooterSpr_SpriteID + x);
    if (Z()) { SMB3_ProcessShooterSprites_CODE_27D852(); return; }
    Pha();
    Lda(0x06E3 + x);
    if (Z()) goto CODE_27D861;
    DecM(0x06E3 + x);
CODE_27D861:
    Lda(0x1A57 + x);
    if (Z()) goto CODE_27D869;
    DecM(0x1A57 + x);
CODE_27D869:
    Pla();
    // JSL SMB3_ExecutePtr_Absolute: DATA_27D86E ($27D86B), by shooter ID.
    const uint8_t index = ExecutePtrAbsolute(kDATA_27D86E);
    switch (index) {
        case 0x00: SMB3_ShooterSpr00_NoShooter_Main(); return;
        case 0x01:  // the Bullet Bill launcher
        case 0x02:  // and the homing one
            SMB3_ShooterSprXX_BulletShooter_Main(); return;
        case 0x03: SMB3_ShooterSpr03_RockyWrenchSpawner_Main(); return;
        case 0x04: SMB3_ShooterSpr04_RotatingCannonballShooter_Main(); return;
        case 0x05:  // the pipes, facing left
        case 0x06:  // and right
            SMB3_ShooterSprXX_PipeSpawningGoombas_Main(); return;
        case 0x07: case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D:
        case 0x0E: case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14:
            SMB3_ShooterSprXX_Cannons_Main(); return;  // every cannon
        case 0x15: SMB3_ShooterSpr15_LaserBowserStatue_Main(); return;
        default: DispatchOverrun("DATA_27D86E", index);
    }
}

// SMB3_ShooterSpr15_LaserBowserStatue_Main ($27D897; line 125014).
void LevelEngine::SMB3_ShooterSpr15_LaserBowserStatue_Main() {
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    CmpM(0x0210);
    Lda(Ram::Level_ShooterSpr_XPosHi + x);
    SbcM(0x12);
    if (!Z()) goto CODE_27D8BF;
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Sec();
    SbcM(Ram::Level_Player_XPosLo);
    Cmp(0x38);
    if (!C()) goto CODE_27D8BF;
    Cmp(0x4C);
    if (C()) goto CODE_27D8BF;
    LdyImm(0x07);
CODE_27D8B7:
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (Z()) goto CODE_27D8C0;
    Dey();
    if (!N()) goto CODE_27D8B7;
CODE_27D8BF:
    return;
CODE_27D8C0:
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
    LdaImm(Def::SpriteID_ExtSpr15_Laser);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(Ram::Level_ShooterSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Rep(0x20);
    Sec();
    Sbc(0x0008);
    Sep(0x20);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Xba();
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_ShooterSpr_YPosLo + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_ShooterSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
}

// SMB3_ShooterSprXX_Cannons_Main ($27D8ED; line 124858).
void LevelEngine::SMB3_ShooterSprXX_Cannons_Main() {
    Lda(0x06E3 + x);
    if (!Z()) goto CODE_27D92F;
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    CmpM(0x0210);
    Lda(Ram::Level_ShooterSpr_XPosHi + x);
    SbcM(0x12);
    if (!Z()) goto CODE_27D92F;
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Cmp(0xF0);
    if (C()) goto CODE_27D92F;
    LdaImm(0x87);
    Sta(0x06E3 + x);
    Lda(Ram::Level_ShooterSpr_SpriteID + x);
    Sta(0x00);
    Cmp(Def::SpriteID_ShooterSpr12_RightFacingBigCannon);
    if (Z()) goto CODE_27D91F;
    Cmp(Def::SpriteID_ShooterSpr08_LeftFacingBigCannon);
    if (!Z()) goto CODE_27D922;
CODE_27D91F:
    SMB3_ShooterSprXX_Cannons_CODE_27D930(); return;
CODE_27D922:
    Cmp(Def::SpriteID_ShooterSpr13_LeftFacingBobOmbCannon);
    if (!C()) goto CODE_27D929;
    SMB3_ShooterSprXX_Cannons_CODE_27D98D(); return;
CODE_27D929:
    Clc();
    Adc(0x01);
    CODE_27DADE(); return;
CODE_27D92F:
    return;
}

// SMB3_ShooterSprXX_Cannons_CODE_27D930 ($27D92D; line 124895).
void LevelEngine::SMB3_ShooterSprXX_Cannons_CODE_27D930() {
    CODE_27DC88(); if (Unwound()) return;
    LdaImm(Def::SpriteID_NorSpr0B0_BigCannonBall);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    IncM(0x1FF9 + x);
    Ldy(0x9B);
    Lda(Ram::Level_ShooterSpr_YPosLo + y);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_ShooterSpr_YPosHi + y);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(0x00);
    Cmp(0x11);
    LdaImm(0x30);
    LdyImm(0x12);
    if (C()) goto CODE_27D955;
    LdyImm(0x09);
    LdaImm(0xD0);
CODE_27D955:
    Sty(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Eor(0x80);
    Ldy(0x9B);
    Asl();
    Lda(Ram::Level_ShooterSpr_XPosLo + y);
    if (C()) goto CODE_27D966;
    Sec();
    Sbc(0x10);
CODE_27D966:
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_ShooterSpr_XPosHi + y);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    LdaImm(0x05);
    Sta(0x1FE9 + x);
    SMB3_ShooterSprXX_Cannons_CODE_27D9E7();
    CODE_27DB51();
    Lda(Ram::Level_ShooterSpr_YPosLo + x);
    Sec();
    SbcM(0x0543);
    Clc();
    Adc(0x04);
    Sta(Ram::Level_MExtSpr_YPosLo);
    Adc(0x08);
    Sta(0x1FA0); // !RAM_SMB3_Level_MExtSpr_YPosLo+$01
}

// SMB3_ShooterSprXX_Cannons_CODE_27D98D ($27D98A; line 124941).
void LevelEngine::SMB3_ShooterSprXX_Cannons_CODE_27D98D() {
    CODE_27DC88(); if (Unwound()) return;
    LdaImm(Def::SpriteID_NorSpr050_BobOmb);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x80);
    Sta(0x06A6 + x);
    IncM(0x1021 + x);
    IncM(0x0689 + x);
    Ldy(0x9B);
    Lda(Ram::Level_ShooterSpr_YPosLo + y);
    Sec();
    Sbc(0x08);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_ShooterSpr_YPosHi + y);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(0x00);
    Cmp(0x14);
    LdaImm(0x10);
    LdyImm(0x0B);
    if (C()) goto CODE_27D9C2;
    Dey();
    LdaImm(0xF0);
CODE_27D9C2:
    Sty(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    LdaImm(0x00);
    Sta(0x01);
    Ldy(0x9B);
    LdaImm(0x08);
    if (!C()) goto CODE_27D9D5;
    LdaImm(0xF8);
    DecM(0x01);
CODE_27D9D5:
    Clc();
    AdcM(Ram::Level_ShooterSpr_XPosLo + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_ShooterSpr_XPosHi + y);
    AdcM(0x01);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    LdaImm(0x05);
    Sta(0x1FE9 + x);
    SMB3_ShooterSprXX_Cannons_CODE_27D9E7();
}

// SMB3_ShooterSprXX_Cannons_CODE_27D9E7 ($27D9E4; line 124986).
void LevelEngine::SMB3_ShooterSprXX_Cannons_CODE_27D9E7() {
    Ldx(0x9B);
    CODE_27DB51(); return;
}

// SMB3_ShooterSprXX_PipeSpawningGoombas_Main ($27D9E9; line 124791).
void LevelEngine::SMB3_ShooterSprXX_PipeSpawningGoombas_Main() {
    Lda(0x06E3 + x);
    if (!Z()) goto CODE_27DA52;
    Txa();
    Tay();
    LdaImm(0x70);
    Sta(0x06E3 + y);
    IncM(0x06DB + x);
    Lda(0x06DB + x);
    And(0x03);
    if (Z()) goto CODE_27DA52;
    CODE_27DC88(); if (Unwound()) return;
    Lda(Ram::Level_ShooterSpr_XPosLo + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_ShooterSpr_XPosHi + y);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Sty(0x01);
    Ldy(0x9B);
    Lda(Ram::Level_ShooterSpr_SpriteID + y);
    LdyImm(0x00);
    Cmp(Def::SpriteID_ShooterSpr05_LeftFacingPipeSpawningGoombas);
    if (!Z()) goto CODE_27DA21;
    Iny();
CODE_27DA21:
    CpyM(0x01);
    if (!Z()) goto CODE_27DA53;
    Lda(kDATA_21C843 + y);
    Sta(0x0679 + x);
    Ldy(0x9B);
    Lda(Ram::Level_ShooterSpr_YPosLo + y);
    Sec();
    Sbc(0x03);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_ShooterSpr_YPosHi + y);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    LdaImm(Def::SpriteID_NorSpr072_Goomba);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x01);
    Sta(0x1FE9 + x);
    LdaImm(0x28);
    Sta(0x0689 + x);
    LdaImm(0xFF);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
CODE_27DA50:
    Ldx(0x9B);
CODE_27DA52:
    return;
CODE_27DA53:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    goto CODE_27DA50;  // BEQ, always taken (A = 0)
}

// SMB3_ShooterSpr04_RotatingCannonballShooter_Main ($27DA57; line 124731).
void LevelEngine::SMB3_ShooterSpr04_RotatingCannonballShooter_Main() {
    Lda(0x1A57 + x);
    if (!Z()) goto CODE_27DA95;
    LdaImm(0x3D);
    Sta(0x1A57 + x);
    Lda(Ram::Level_ShooterSpr_YPosLo + x);
    CmpM(0x0543);
    Lda(Ram::Level_ShooterSpr_YPosHi + x);
    SbcM(0x0542);
    if (!Z()) goto CODE_27DAC7;
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    CmpM(0x0210);
    Lda(Ram::Level_ShooterSpr_XPosHi + x);
    SbcM(0x12);
    if (!Z()) goto CODE_27DAC7;
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Clc();
    Adc(0x20);
    Cmp(0x28);
    if (!C()) goto CODE_27DAC7;
    LdaImm(0x20);
    Sta(0x06E3 + x);
    IncM(0x06DB + x);
CODE_27DA95:
    Lda(0x06E3 + x);
    if (Z()) goto CODE_27DAC7;
    Cmp(0x1D);
    if (!Z()) { CODE_27DAC8(); return; }
    Lda(0x0564);
    if (Z()) goto CODE_27DAAA;
    LdaImm(0x1E);
    Sta(0x06E3 + x);
    goto CODE_27DAC7;
CODE_27DAAA:
    LdaImm(0x15);
    Sta(0x0564);
    Lda(Ram::Level_ShooterSpr_YPosLo + x);
    Sta(0x052B);
    Lda(Ram::Level_ShooterSpr_YPosHi + x);
    Sta(0x052A);
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Sta(0x0529);
    Lda(Ram::Level_ShooterSpr_XPosHi + x);
    Sta(0x0528);
CODE_27DAC7:
    return;
}

// CODE_27DAC8 ($27DAC5; line 71345).
void LevelEngine::CODE_27DAC8() {
    Cmp(0x01);
    if (!Z()) { CODE_27DAED(); return; }
    Lda(0x06DB + x);
    And(0x07);
    Sta(0x00);
    CODE_27DAE3();
    Lda(0x06DB + x);
    Clc();
    Adc(0x04);
    And(0x07);
    CODE_27DADE();
}

// CODE_27DADE ($27DADB; line 71356).
void LevelEngine::CODE_27DADE() {
    Sta(0x00);
    CODE_27DAE3(); return;
}

// CODE_27DAE3 ($27DAE0; line 71360).
void LevelEngine::CODE_27DAE3() {
    LdyImm(0x05);
CODE_27DAE5:
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (Z()) goto CODE_27DAEE;
    Dey();
    if (!N()) goto CODE_27DAE5;
    CODE_27DAED();
    return;
    // CODE_27DAEE ($27DAEB) sits after CODE_27DAED's RTS and is reached
    // only by the branch above: a cannonball in extended slot Y, from the
    // shooter in slot $9B, aimed by direction $00.
CODE_27DAEE:
    LdaImm(Def::SpriteID_ExtSpr0B_Cannonball);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(Ram::Level_ShooterSpr_XPosHi + x);
    Sta(0xD9);
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Sta(0xD8);
    Ldx(0x00);
    Rep(0x20);
    Lda(kDATA_21C875 + x);
    And(0x00FF);
    Cmp(0x0080);
    if (!C()) goto CODE_27DB0F;
    Ora(0xFF00);
CODE_27DB0F:
    Clc();
    AdcM(0xD8);
    Sta(0xD8);
    Sep(0x20);
    Lda(0xD8);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(0xD9);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(kDATA_21C861 + x);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Lda(kDATA_21C84D + x);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(0x00);
    Sta(0x02);
    Lda(kDATA_21C88B + x);
    if (!N()) goto CODE_27DB37;
    DecM(0x02);
CODE_27DB37:
    Clc();
    Ldx(0x9B);
    AdcM(Ram::Level_ShooterSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_ShooterSpr_YPosHi + x);
    AdcM(0x02);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0x00);
    Sta(0x06C7 + y);
    CODE_27DB51(); return;
}

// CODE_27DAED ($27DAEA; line 71367). RTS.
void LevelEngine::CODE_27DAED() {}

// CODE_27DB51 ($27DB4E; line 71419).
void LevelEngine::CODE_27DB51() {
    LdaImm(Def::Define_SMAS_Sound0063_CannonShoot);
    Sta(Ram::Global_SoundCh3);
    CODE_279545();
    LdaImm(0x01);
    Sta(Ram::Level_MExtSpr_SpriteID);
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Clc();
    Ldx(0x00);
    AdcM(kDATA_21C875 + x);
    Sec();
    SbcM(0x0210);
    Sta(Ram::Level_MExtSpr_XPosLo);
    Lda(kDATA_21C88B + x);
    Ldx(0x9B);
    Clc();
    AdcM(Ram::Level_ShooterSpr_YPosLo + x);
    Sec();
    SbcM(0x0543);
    Sta(Ram::Level_MExtSpr_YPosLo);
    LdaImm(0x1F);
    Sta(Ram::Level_MExtSpr_Table7E1FAE);
}

// SMB3_ShooterSpr03_RockyWrenchSpawner_Main ($27DB84; line 124679).
void LevelEngine::SMB3_ShooterSpr03_RockyWrenchSpawner_Main() {
    Lda(0x06E3 + x);
    if (!Z()) { SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6(); return; }
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    CmpM(0x0210);
    Lda(Ram::Level_ShooterSpr_XPosHi + x);
    SbcM(0x12);
    if (!Z()) { SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6(); return; }
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Cmp(0xF0);
    if (C()) { SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6(); return; }
    LdaImm(0xC0);
    Sta(0x06E3 + x);
    CODE_27DC88(); if (Unwound()) return;
    Ldy(0x9B);
    LdaImm(Def::SpriteID_NorSpr0AD_RockyWrench);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Lda(Ram::Level_ShooterSpr_YPosLo + y);
    Sec();
    Sbc(0x06);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_ShooterSpr_YPosHi + y);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Level_ShooterSpr_XPosHi + y);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::Level_ShooterSpr_XPosLo + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    LdaImm(0x00);
    Sta(0x68 + x);
    LdaImm(0x28);
    Sta(0x0518 + x);
    LdaImm(0x05);
    Sta(0x1FE9 + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_27DB85_UnderDB21 + y);
    Sta(0x0679 + x);
    Ldx(0x9B);
    SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6();
}

// SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6 ($27DBE3; line 124719). RTS.
void LevelEngine::SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6() {}

// SMB3_ShooterSprXX_BulletShooter_Main ($27DBE4; line 124593).
void LevelEngine::SMB3_ShooterSprXX_BulletShooter_Main() {
    Lda(0x06E3 + x);
    if (!Z()) { SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6(); return; }
    Lda(Ram::Level_ShooterSpr_YPosLo + x);
    CmpM(0x0543);
    Lda(Ram::Level_ShooterSpr_YPosHi + x);
    SbcM(0x0542);
    if (!Z()) { SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6(); return; }
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    CmpM(0x0210);
    Lda(Ram::Level_ShooterSpr_XPosHi + x);
    SbcM(0x12);
    if (!Z()) { SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6(); return; }
    Lda(Ram::Global_RandomByte02 + x);
    And(0x1F);
    Ora(0x80);
    Sta(0x06E3 + x);
    Lda(Ram::Level_ShooterSpr_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Clc();
    Adc(0x10);
    Cmp(0x20);
    if (!C()) { SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6(); return; }
    Lda(0x5E);
    SbcM(Ram::Level_ShooterSpr_XPosLo + x);
    Clc();
    Adc(0x11);
    Cmp(0x22);
    if (!C()) { SMB3_ShooterSpr03_RockyWrenchSpawner_CODE_27DBE6(); return; }
    CODE_27DC88(); if (Unwound()) return;
    Ldy(0x9B);
    Lda(Ram::Level_ShooterSpr_SpriteID + y);
    Lsr();
    LdaImm(Def::SpriteID_NorSpr078_BulletBill);
    if (C()) goto CODE_27DC3A;
    LdaImm(Def::SpriteID_NorSpr079_HomingBill);
CODE_27DC3A:
    Sta(Ram::Level_NorSpr_SpriteID + x);
    LdaImm(0x00);
    Sta(0x1FE9 + x);
    Lda(Ram::Level_ShooterSpr_YPosLo + y);
    Sec();
    Sbc(0x01);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_ShooterSpr_YPosHi + y);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Level_ShooterSpr_XPosHi + y);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Lda(Ram::Level_ShooterSpr_XPosLo + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x1CD7 + x);
    LdaImm(0x0C);
    Sta(0x0518 + x);
    LdaImm(0x20);
    Sta(0x1FD2 + x);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C8A1 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(kDATA_21C8A3 + y);
    Sta(0x0679 + x);
    Lda(kDATA_21C8A5 + y);
    Sta(0x4D + x);
    Ldx(0x9B);
    Tya();
    Clc();
    Adc(0x14);
    Sta(0x00);
    CODE_27DB51();
}

// CODE_27DC88 ($27DC85; line 71450).
void LevelEngine::CODE_27DC88() {
    LdxImm(0x04);
CODE_27DC8A:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    if (Z()) goto CODE_27DC97;
    Dex();
    if (!N()) goto CODE_27DC8A;
    // PLA / PLA: no free slot, so the caller's JSR return is thrown away
    // and the shooter's handler returns with it.
    Ldx(0x9B);
    DiscardCallerReturn();
    return;
CODE_27DC97:
    CODE_279C97();
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
}

// CODE_27DCA1 ($27DC9E; line 71470).
void LevelEngine::CODE_27DCA1() {
    Lda(0x034E);
    if (!Z()) goto CODE_27DCA7;
    return;
CODE_27DCA7:
    IncM(0x034E);
    Cmp(0x10);
    if (!Z()) goto CODE_27DCB5;
    Php();
    LdxImm(Def::Define_SMAS_Sound0063_Door2);
    Stx(Ram::Global_SoundCh3);
    Plp();
CODE_27DCB5:
    if (C()) goto CODE_27DD11;
    CODE_27DD67();
    LdxImm(0x00);
    CODE_27D72B();
    Rep(0x10);
    Ldy(0xC6);
    LdxImm(0x0000);
CODE_27DCC6:
    Lda(0x0A);
    Sta(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Clc();
    Adc(0x08);
    Sta(0x0804 + y); // SMB3_OAMBuffer[$01].XDisp
    Lda(0x0B);
    Sta(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    Clc();
    Adc(0x08);
    Sta(0x0B);
    Lda(0x0C);
    IncM(0x0C);
    IncM(0x0C);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Ina();
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    LdaImm(0x20);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Phx();
    Tax();
    Sep(0x20);
    Stz(0x0A20 + x); // SMB3_OAMTileSizeBuffer[$00].Slot
    Stz(0x0A21 + x); // SMB3_OAMTileSizeBuffer[$01].Slot
    Plx();
    Tya();
    Clc();
    Adc(0x08);
    Tay();
    Inx();
    Cpx(0x0004);
    if (!Z()) goto CODE_27DCC6;
    Sep(0x10);
    return;
CODE_27DD11:
    Cmp(0x20);
    if (C()) goto CODE_27DD66;
    Eor(0x1F);
    CODE_27DD67();
    LdaImm(0x04);
    Sta(0x0D);
CODE_27DD1E:
    CODE_27D7D0();
    Lda(0x0A);
    Sta(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Tya();
    Lsr();
    Lsr();
    Tax();
    Stz(0x0A20 + x); // SMB3_OAMTileSizeBuffer[$00].Slot
    Stz(0x0A21 + x); // SMB3_OAMTileSizeBuffer[$01].Slot
    Lda(0x0B);
    Sta(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Lda(0x0C);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    LdaImm(0x20);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    IncM(0x0C);
    CODE_27D7D0();
    Lda(0x0A);
    Clc();
    Adc(0x08);
    Sta(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Lda(0x0B);
    Sta(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Clc();
    Adc(0x08);
    Sta(0x0B);
    Lda(0x0C);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    LdaImm(0x20);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    IncM(0x0C);
    DecM(0x0D);
    if (!Z()) goto CODE_27DD1E;
CODE_27DD66:
    return;
}

// CODE_27DD67 ($27DD64; line 71576).
void LevelEngine::CODE_27DD67() {
    Rep(0x20);
    And(0x00FC);
    Lsr();
    Lsr();
    Xba();
    Clc();
    Adc(0xD000); // #SMB3_Bank42Graphics_Sprite_DynamicDoorAndLetters
    Sta(0x022C);
    Clc();
    Adc(0x0040);
    Sta(0x022E);
    Clc();
    Adc(0x0040);
    Sta(0x0230);
    Clc();
    Adc(0x0040);
    Sta(0x0232);
    Sep(0x20);
    LdaImm(0x32); // #SMB3_Bank42Graphics_Sprite_DynamicDoorAndLetters>>16
    Sta(0x0239);
    Lda(Ram::Level_Player_YPosLo);
    Sta(0xD8);
    Lda(Ram::Level_Player_YPosHi);
    Sta(0xD9);
    Lda(0x43);
    Xba();
    Lda(Ram::Level_Player_XPosLo);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sta(0x0A);
    Lda(0xD8);
    Sec();
    SbcM(0x0216);
    Dea();
    Sta(0x0B);
    Sep(0x20);
    LdaImm(0x10);
    Sta(0x0C);
    CODE_27DDBC();
}

// CODE_27DDBC ($27DDB3; line 71620). RTS.
void LevelEngine::CODE_27DDBC() {}

// CODE_27DDD1 ($27DDC8; line 71632).
void LevelEngine::CODE_27DDD1() {
    Stz(0xD8);
    Lda(Ram::Level_Player_CurrentPose);
    CmpM(kDATA_21E984);
    if (Z()) goto CODE_27DDEB;
    CmpM(kDATA_21E985);
    if (Z()) goto CODE_27DDEB;
    Lda(0x7FC522);
    OraM(0x7FC523);
    if (Z()) { CODE_27DDBC(); return; }
    IncM(0xD8);
CODE_27DDEB:
    Lda(Ram::Global_SoundCh2);
    if (!Z()) goto CODE_27DDFB;
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_27DDFB;
    LdaImm(Def::Define_SMAS_Sound0061_TurnAround);
    Sta(Ram::Global_SoundCh2);
CODE_27DDFB:
    LdxImm(0x01);
CODE_27DDFD:
    Lda(0x7FC522 + x);
    if (Z()) goto CODE_27DE53;
    Ina();
    Sta(0x7FC522 + x);
    And(0x0F);
    Cmp(0x04);
    if (!Z()) goto CODE_27DE49;
    Ldy(0xD8);
    if (!Z()) goto CODE_27DE49;
    Phx();
    Txa();
    Eor(0x01);
    Tax();
    Lda(0x7FC522 + x);
    And(0xF0);
    Cmp(0x40);
    if (Z()) goto CODE_27DE24;
    Clc();
    Adc(0x10);
CODE_27DE24:
    Sta(0x7FC522 + x);
    Lda(Ram::Level_Player_XPosLo);
    Sta(0x7FC524 + x);
    Lda(0x43);
    Sta(0x7FC526 + x);
    Lda(Ram::Level_Player_YPosLo);
    Sta(0x7FC528 + x);
    Lda(Ram::Level_Player_YPosHi);
    Sta(0x7FC52A + x);
    Lda(0xBD);
    Sta(0x7FC52C + x);
    Plx();
    goto CODE_27DE53;
CODE_27DE49:
    Cmp(0x08);
    if (!Z()) goto CODE_27DE53;
    LdaImm(0x00);
    Sta(0x7FC522 + x);
CODE_27DE53:
    Dex();
    if (!N()) goto CODE_27DDFD;
    LdxImm(0x01);
    CODE_27DE58();
}

// CODE_27DE58 ($27DE4F; line 71697).
void LevelEngine::CODE_27DE58() {
    Lda(0x7FC522 + x);
    if (!Z()) goto CODE_27DE61;
    CODE_27DEF3(); return;
CODE_27DE61:
    CODE_27D7D0();
    Phx();
    Lda(0x7FC52C + x);
    And(0x40);
    Lsr();
    Lsr();
    Lsr();
    Sta(0xD8);
    Lda(0x7FC522 + x);
    Sta(0xDC);
    And(0xF0);
    Sec();
    Sbc(0x10);
    Lsr();
    Lsr();
    Lsr();
    Clc();
    AdcM(0xD8);
    Tax();
    Rep(0x20);
    Lda(kDATA_27DDBD + x);
    Sta(0xDA);
    Sep(0x20);
    Lda(0xDC);
    And(0x0F);
    Lsr();
    Tax();
    Lda(kDATA_27DDCD + x);
    Sta(0xDC);
    Plx();
    Lda(0x7FC528 + x);
    Sta(0xD8);
    Lda(0x7FC52A + x);
    Sta(0xD9);
    Lda(0x7FC526 + x);
    Xba();
    Lda(0x7FC524 + x);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Clc();
    AdcM(0xDA);
    Sta(0x0A);
    Lda(0xD8);
    Sec();
    SbcM(0x0216);
    Clc();
    Adc(0x001A);
    Sta(0xD8);
    Sep(0x20);
    Lda(0xD9);
    if (!Z()) { CODE_27DEF3(); return; }
    Lda(0x0A);
    Sta(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Lda(0xD8);
    Sta(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Lda(0xDC);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Phx();
    LdaImm(0x21);
    Ldx(Ram::Level_Player_BehindLayer1Timer);
    if (Z()) goto CODE_27DEE4;
    LdaImm(0x11);
CODE_27DEE4:
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Plx();
    Tya();
    Lsr();
    Lsr();
    Tay();
    Lda(0x0B);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    CODE_27DEF3();
}

// CODE_27DEF3 ($27DEEA; line 71776).
void LevelEngine::CODE_27DEF3() {
    Dex();
    if (N()) goto CODE_27DEF9;
    CODE_27DE58(); return;
CODE_27DEF9:
    return;
}

// CODE_27DEFA ($27DEF1; line 71786).
void LevelEngine::CODE_27DEFA() {
    Lda(Ram::Level_RunScrollSpritesFlag);
    if (Z()) goto CODE_27DF2D;
    Lda(0x02C1);
    Cmp(0x34);
    if (!Z()) goto CODE_27DF2D;
    Cpy(0x01);
    if (Z()) goto CODE_27DF2B;
    Lda(0x71 + x);
    Sec();
    SbcM(0x0543);
    Cmp(0x9E);
    if (!C()) goto CODE_27DF2B;
    Cmp(0xA4);
    if (C()) goto CODE_27DF2B;
    Lda(0x0520 + x);
    if (!Z()) goto CODE_27DF2B;
    LdaImm(0x10);
    Sta(0x0520 + x);
    CODE_278F34();
    LdaImm(0x82);
    Sta(Ram::Level_SplashSpr_YPosLo + y);
CODE_27DF2B:
    Clc();
    return;
CODE_27DF2D:
    Sec();
    // CODE_27DF2F and CODE_27DFBA follow: a Bowser/sprite drawing helper
    // nothing in the unit reaches (not in LevelEngineRoutines.inc).
}

// SMB3_ExtSpr17_PodobooFire_Main ($27DFF2; line 124384).
void LevelEngine::SMB3_ExtSpr17_PodobooFire_Main() {
    Lda(0x9C);
    if (!Z()) goto CODE_27E018;
    Lda(0x06D1 + x);
    if (!Z()) goto CODE_27E018;
    LdaImm(0x04);
    Sta(0x06D1 + x);
    IncM(0x06BD + x);
    Lda(0x06BD + x);
    Cmp(0x03);
    if (!C()) goto CODE_27E018;
    Stz(Ram::Level_ExtSpr_SpriteID + x);
    goto CODE_27E063;
CODE_27E018:
    CODE_27D72B();
    if (!Z()) goto CODE_27E063;
    Lda(0x06BD + x);
    Cmp(0x03);
    if (C()) goto CODE_27E063;
    Phx();
    Tax();
    Lda(kDATA_27DFF5 + x);
    Sta(0xDA);
    Lda(kDATA_27DFF8 + x);
    Sta(0xDB);
    Plx();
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
    Lda(0xDA);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Lda(0xDB);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0xD9);
    And(0x01);
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Sep(0x10);
CODE_27E063:
    return;
}

// SMB3_ExtSpr18_LavaSplash_Main ($27E05B; line 124447).
void LevelEngine::SMB3_ExtSpr18_LavaSplash_Main() {
    Lda(0x06D1 + x);
    if (!Z()) goto CODE_27E06D;
    Stz(Ram::Level_ExtSpr_SpriteID + x);
    return;
CODE_27E06D:
    Phb();
    Phk(0x27);
    Plb(); // DB = $27
    Lda(0x06D1 + x);
    And(0xFC);
    Lsr();
    Tay();
    Lda(Ram::Level_ExtSpr_XPosLo + x);
    Sta(0x0E);
    Lda(Ram::Level_ExtSpr_XPosHi + x);
    Sta(0x0F);
    Rep(0x30);
    Lda(0x0E);
    Clc();
    Adc(0x0004);
    Sec();
    SbcM(0x0210);
    Sta(0x0E);
    Sec();
    SbcM(kDATA_27E14C + y);
    Sta(0x00);
    Lda(0x0E);
    Sec();
    SbcM(kDATA_27E158 + y);
    Sta(0x02);
    Lda(0x0E);
    Clc();
    AdcM(kDATA_27E14C + y);
    Sta(0x04);
    Lda(0x0E);
    Clc();
    AdcM(kDATA_27E158 + y);
    Sta(0x06);
    Tya();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(Ram::Level_ExtSpr_YPosLo + x);
    Sec();
    SbcM(0x0216);
    Sta(0x08);
    Clc();
    AdcM(kDATA_27E16A + y);
    Sta(0x09);
    Lda(0x08);
    Clc();
    AdcM(kDATA_27E164 + y);
    Sta(0x08);
    Lda(kDATA_27E170 + y);
    Sta(0x0A);
    Lda(kDATA_27E176 + y);
    Sta(0x0B);
    CODE_27D72B();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x00);
    Sta(0x0800 + y); // SMB3_OAMBuffer[$00].XDisp
    Lda(0x02);
    Sta(0x0804 + y); // SMB3_OAMBuffer[$01].XDisp
    Lda(0x04);
    Sta(0x0808 + y); // SMB3_OAMBuffer[$02].XDisp
    Lda(0x06);
    Sta(0x080C + y); // SMB3_OAMBuffer[$03].XDisp
    Lda(0x08);
    Sta(0x0801 + y); // SMB3_OAMBuffer[$00].YDisp
    Sta(0x080D + y); // SMB3_OAMBuffer[$03].YDisp
    Lda(0x09);
    Sta(0x0805 + y); // SMB3_OAMBuffer[$01].YDisp
    Sta(0x0809 + y); // SMB3_OAMBuffer[$02].YDisp
    Lda(0x0A);
    Sta(0x0802 + y); // SMB3_OAMBuffer[$00].Tile
    Sta(0x0806 + y); // SMB3_OAMBuffer[$01].Tile
    Sta(0x080A + y); // SMB3_OAMBuffer[$02].Tile
    Sta(0x080E + y); // SMB3_OAMBuffer[$03].Tile
    Lda(0x0B);
    Sta(0x0803 + y); // SMB3_OAMBuffer[$00].Prop
    Sta(0x0807 + y); // SMB3_OAMBuffer[$01].Prop
    Ora(0x40);
    Sta(0x080B + y); // SMB3_OAMBuffer[$02].Prop
    Sta(0x080F + y); // SMB3_OAMBuffer[$03].Prop
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(0x01);
    if (Z()) goto CODE_27E12A;
    LdaImm(0x01);
CODE_27E12A:
    Sta(0x0A20 + y); // SMB3_OAMTileSizeBuffer[$00].Slot
    Lda(0x03);
    if (Z()) goto CODE_27E133;
    LdaImm(0x01);
CODE_27E133:
    Sta(0x0A21 + y); // SMB3_OAMTileSizeBuffer[$01].Slot
    Lda(0x05);
    if (Z()) goto CODE_27E13C;
    LdaImm(0x01);
CODE_27E13C:
    Sta(0x0A22 + y); // SMB3_OAMTileSizeBuffer[$02].Slot
    Lda(0x07);
    if (Z()) goto CODE_27E145;
    LdaImm(0x01);
CODE_27E145:
    Sta(0x0A23 + y); // SMB3_OAMTileSizeBuffer[$03].Slot
    Sep(0x10);
    Plb(); // DB = $21
}

} // namespace Games::SMB3
