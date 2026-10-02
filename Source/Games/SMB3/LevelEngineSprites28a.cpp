// The level engine's routines, $2886D3-$28C94A (M5, the sprites; see LevelEngine.h).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json.
//
// The items (mushroom, 1-up, fire flower, leaf, star and the bouncing
// power-ups), the bounce blocks, the vine, the airship anchor, the Toad
// House warp, Toad and his chest item, the Koopa Kids, the wood platforms,
// Dry Bones and the end-of-level card's first state. Each routine was read
// off the cartridge's own bytes instruction by instruction (opcodes,
// operands, branch targets), with the listing supplying the names; the
// tables are all in bank $21 (DB = $21 throughout: nothing here moves DB).
// Three `SMB3_ExecutePtr_Absolute` state tables (DATA_289500, DATA_28C128,
// DATA_28C93A) dispatch within the file. None of these routines ends
// `PLA / PLA / RTS`, and none calls one that does.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_218200 = 0x218200;
constexpr uint32_t kDATA_21AE78 = 0x21AE78;
constexpr uint32_t kDATA_21AF6E = 0x21AF6E;
constexpr uint32_t kDATA_21B4C1 = 0x21B4C1;
constexpr uint32_t kDATA_21B5A2 = 0x21B5A2;
constexpr uint32_t kDATA_21B8AD = 0x21B8AD;
constexpr uint32_t kDATA_21B8B5 = 0x21B8B5;
constexpr uint32_t kDATA_21B8BD = 0x21B8BD;
constexpr uint32_t kDATA_21B8C8 = 0x21B8C8;
constexpr uint32_t kDATA_21B8D4 = 0x21B8D4;
constexpr uint32_t kDATA_21B8E4 = 0x21B8E4;
constexpr uint32_t kDATA_21B8E8 = 0x21B8E8;
constexpr uint32_t kDATA_21B8F4 = 0x21B8F4;
constexpr uint32_t kDATA_21B8F8 = 0x21B8F8;
constexpr uint32_t kDATA_21B8FC = 0x21B8FC;
constexpr uint32_t kDATA_21B8FE = 0x21B8FE;
constexpr uint32_t kDATA_21B900 = 0x21B900;
constexpr uint32_t kDATA_21B903 = 0x21B903;
constexpr uint32_t kDATA_21B905 = 0x21B905;
constexpr uint32_t kDATA_21B94B = 0x21B94B;
constexpr uint32_t kDATA_21B94D = 0x21B94D;
constexpr uint32_t kDATA_21B950 = 0x21B950;
constexpr uint32_t kDATA_21B965 = 0x21B965;
constexpr uint32_t kDATA_21B97A = 0x21B97A;
constexpr uint32_t kDATA_21B98F = 0x21B98F;
constexpr uint32_t kDATA_21B991 = 0x21B991;
constexpr uint32_t kDATA_21B993 = 0x21B993;
constexpr uint32_t kDATA_21B995 = 0x21B995;
constexpr uint32_t kDATA_21B996 = 0x21B996;
constexpr uint32_t kDATA_21B9A7 = 0x21B9A7;
constexpr uint32_t kDATA_21BA80 = 0x21BA80;
constexpr uint32_t kDATA_21BA84 = 0x21BA84;
constexpr uint32_t kDATA_21BA90 = 0x21BA90;
constexpr uint32_t kDATA_21BAA8 = 0x21BAA8;
constexpr uint32_t kDATA_21BAB4 = 0x21BAB4;
constexpr uint32_t kDATA_21BAC0 = 0x21BAC0;
constexpr uint32_t kDATA_21BAC7 = 0x21BAC7;
constexpr uint32_t kDATA_21BACF = 0x21BACF;
constexpr uint32_t kDATA_21BAD7 = 0x21BAD7;
constexpr uint32_t kDATA_21BADC = 0x21BADC;
constexpr uint32_t kDATA_21BAE5 = 0x21BAE5;
constexpr uint32_t kDATA_21BAE9 = 0x21BAE9;
constexpr uint32_t kDATA_21BAEC = 0x21BAEC;
constexpr uint32_t kDATA_21BAEE = 0x21BAEE;
constexpr uint32_t kDATA_21BAF0 = 0x21BAF0;
constexpr uint32_t kDATA_21BAF2 = 0x21BAF2;
constexpr uint32_t kDATA_21BAF4 = 0x21BAF4;
constexpr uint32_t kDATA_21BAFC = 0x21BAFC;
constexpr uint32_t kDATA_21BB00 = 0x21BB00;
constexpr uint32_t kDATA_21BB04 = 0x21BB04;
constexpr uint32_t kDATA_21BB08 = 0x21BB08;
constexpr uint32_t kDATA_21BB0A = 0x21BB0A;
constexpr uint32_t kDATA_21BB30 = 0x21BB30;
constexpr uint32_t kDATA_21BC08 = 0x21BC08;
constexpr uint32_t kDATA_21BC20 = 0x21BC20;
constexpr uint32_t kDATA_21BCBC = 0x21BCBC;
constexpr uint32_t kDATA_21BCBE = 0x21BCBE;
constexpr uint32_t kDATA_21BCC0 = 0x21BCC0;
constexpr uint32_t kDATA_21BCC8 = 0x21BCC8;
constexpr uint32_t kDATA_21BCD5 = 0x21BCD5;
constexpr uint32_t kDATA_21BCE5 = 0x21BCE5;
constexpr uint32_t kDATA_21BCF5 = 0x21BCF5;
constexpr uint32_t kDATA_21BD05 = 0x21BD05;
constexpr uint32_t kDATA_21BD16 = 0x21BD16;
constexpr uint32_t kDATA_21BD27 = 0x21BD27;
constexpr uint32_t kDATA_21BD29 = 0x21BD29;
constexpr uint32_t kDATA_21BD3A = 0x21BD3A;
constexpr uint32_t kDATA_21BD58 = 0x21BD58;
constexpr uint32_t kDATA_21BD8E = 0x21BD8E;
constexpr uint32_t kDATA_21BD96 = 0x21BD96;
constexpr uint32_t kDATA_21BEEE = 0x21BEEE;
constexpr uint32_t kDATA_21BEF1 = 0x21BEF1;
constexpr uint32_t kDATA_21BEFE = 0x21BEFE;
constexpr uint32_t kDATA_21BF0B = 0x21BF0B;
constexpr uint32_t kDATA_21BF18 = 0x21BF18;
constexpr uint32_t kDATA_21BF1B = 0x21BF1B;
constexpr uint32_t kDATA_21BF1D = 0x21BF1D;
constexpr uint32_t kDATA_21BF25 = 0x21BF25;
constexpr uint32_t kDATA_21BF2C = 0x21BF2C;
constexpr uint32_t kDATA_21BF30 = 0x21BF30;
constexpr uint32_t kDATA_289500 = 0x289500;
constexpr uint32_t kDATA_28C128 = 0x28C128;
constexpr uint32_t kDATA_28C93A = 0x28C93A;
constexpr uint32_t kSMB3_ToadHouseTextBoxStripeImage = 0x21BDA9;
constexpr uint32_t kSMB3_ToadHouseToadTextBoxWindowRowIndex = 0x21BE15;
constexpr uint32_t kSMB3_ToadHouseToadText_TopHalf = 0x21BE1C;

// Not in the cartridge: Toad's words when every chest is a check
// (ToadHouse::allChests), in place of "Pick a box." -- the message at
// offsets $00-$45 of SMB3_ToadHouseToadText, five rows of 14. The text's
// own encoding: a-z from $A0, A-Z from $BA, '!' $D4, '.' $D7, space $FE.
constexpr uint8_t kPickABoxEnd = 0x46;
constexpr uint8_t ToadHouseTextChar(char c) {
    return c >= 'a' && c <= 'z'   ? static_cast<uint8_t>(0xA0 + (c - 'a'))
           : c >= 'A' && c <= 'Z' ? static_cast<uint8_t>(0xBA + (c - 'A'))
           : c == '!'             ? 0xD4
           : c == '.'             ? 0xD7
                                  : 0xFE;
}
constexpr char kOpenAllChestsText[kPickABoxEnd + 1] =
    "Open all three"
    "boxes! Their  "
    "contents will "
    "help you on   "
    "your way.     ";

} // namespace

// SMB3_NorSpr017_SpinyCheepCheep_Status02_CODE_2886D3 ($2886D3; line 111714): the RTL
// that ends the Spiny Cheep Cheep's main routine, and the shared do-nothing
// pointer for every unused sprite ID's init, main and stepped-on entries.
void LevelEngine::SMB3_NorSpr017_SpinyCheepCheep_Status02_CODE_2886D3() {
}

// SMB3_NorSpr006_VerticalBounceSprite_Status01_Main ($288902; line 110642): sprite $06 (vertical bounce sprite)'s init (status 1).
void LevelEngine::SMB3_NorSpr006_VerticalBounceSprite_Status01_Main() {
    Lda(0x057D);
    Sta(0x0691 + x);
    if (Z()) goto CODE_288913;
    Lda(0x057E);
    if (!Z()) goto CODE_28891A;
    LdaImm(0x20);
    Sta(Ram::Level_Player_YSpeed);
CODE_288913:
    Stx(0xA6);
    LdaImm(0x00);
    Sta(Ram::Level_Player_SomersaultJumpFlag);
CODE_28891A:
    Lda(0x057C);
    Sta(0x0689 + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x0669 + x);
    LdaImm(0x00);
    Sta(0x057C);
    Sta(0x057E);
    Sta(0x0679 + x);
    Sta(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    LdaImm(0x0A);
    Sta(Ram::NorSpr006_VerticalBounceSprite_BounceTimer + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_288A45();
}

// SMB3_NorSpr006_VerticalBounceSprite_Status02_Main ($288945; line 110682): sprite $06 (vertical bounce sprite)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr006_VerticalBounceSprite_Status02_Main() {
    Ldy(Ram::NorSpr006_VerticalBounceSprite_BounceTimer + x);
    if (!Z()) goto CODE_2889B0;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(0x0689 + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21B8B5 + y);
    Cmp(0x07);
    if (!Z()) goto CODE_288965;
    Ldy(Ram::Level_PSwitchTimer);
    if (Z()) goto CODE_288965;
    LdaImm(0x11);
CODE_288965:
    Sta(0x0B);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0F);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x0C);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    And(0xF0);
    Sta(0x0D);
    CODE_27A8B2();
    Lda(0x0691 + x);
    if (!Z()) { return; }
    LdaImm(0xC8);
    Sta(Ram::Level_Player_YSpeed);
    Sta(0x0579);
    Lda(0x0520 + x);
    if (Z()) { return; }
    LdaImm(0x90);
    Sta(Ram::Level_Player_YSpeed);
    Lda(0x0689 + x);
    And(0xF0);
    Cmp(0x10);
    if (!Z()) { return; }
    Lda(Ram::Level_Player_IsSwimmingFlag);
    if (!Z()) { return; }
    LdaImm(0x80);
    Sta(Ram::Level_WarpToCoinHeavenTimer);
    LdaImm(Def::Define_SMAS_Sound0063_Springboard);
    Sta(Ram::Global_SoundCh3);
    LdaImm(Def::LevelMusic_MusicFade);
    Sta(Ram::Global_MusicCh1);
    return;
CODE_2889B0:
    Lda(Ram::NorSpr006_VerticalBounceSprite_BounceTimer + x);
    Cmp(0x0A);
    if (!Z()) goto CODE_288A17;
    Lda(0x0689 + x);
    And(0x0F);
    Tay();
    Lda(kDATA_21B8AD + y);
    if (Z()) goto CODE_2889FC;
    Sta(0x00);
    LdyImm(0x05);
    Lda(0x00);
    Sta(Ram::Level_NorSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_NorSpr_XPosHi + y);
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x00);
    LdaImm(0x08);
    Sty(0x01);
    Ldy(0x0691 + x);
    if (Z()) goto CODE_2889EB;
    DecM(0x00);
    LdaImm(0xFF);
CODE_2889EB:
    Ldy(0x01);
    Clc();
    AdcM(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_NorSpr_YPosLo + y);
    if (!C()) goto CODE_2889F7;
    IncM(0x00);
CODE_2889F7:
    Lda(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + y);
CODE_2889FC:
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x0C);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x0D);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0F);
    Lda(0x0691 + x);
    if (Z()) goto CODE_288A17;
    LdaImm(0xF3);
    CODE_27A75E();
CODE_288A17:
    CODE_27A7D9();
    CODE_288A45();
    Ldy(Ram::NorSpr006_VerticalBounceSprite_BounceTimer + x);
    Lda(kDATA_21B8BD + y);
    Ldy(0x0691 + x);
    if (Z()) goto CODE_288A32;
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_NorSpr_YSpeed + x);
    SMB3_NorSpr006_VerticalBounceSprite_Status02_CODE_288A41(); return;
CODE_288A32:
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Sta(Ram::Level_Player_YSpeed);
    Lda(Ram::Global_ControllerPress1);
    And(0x80);  // #!Joypad_A|(!Joypad_B>>8)
    if (Z()) { SMB3_NorSpr006_VerticalBounceSprite_Status02_CODE_288A41(); return; }
    LdaImm(0x0B);
    Sta(0x0520 + x);
    SMB3_NorSpr006_VerticalBounceSprite_Status02_CODE_288A41();
}

// SMB3_NorSpr006_VerticalBounceSprite_Status02_CODE_288A41 ($288A41; line 110812): part of sprite $06 (vertical bounce sprite)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr006_VerticalBounceSprite_Status02_CODE_288A41() {
    DecM(Ram::NorSpr006_VerticalBounceSprite_BounceTimer + x);
}

// CODE_288A45 ($288A45; line 72297).
void LevelEngine::CODE_288A45() {
    Lda(0x0689 + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21B8C8 + y);
    Asl();
    Sta(0x00);
    Tya();
    Asl();
    Tay();
    Lda(kDATA_21B8D4 + y);
    Sta(0x01);
    Lda(kDATA_21B8D4 + 1 + y);
    Sta(0x02);
    LdaImm(0x00);
    Ldy(0x01);
    CpyM(0x02);
    if (!Z()) goto CODE_288A6A;
    LdaImm(0x40);
CODE_288A6A:
    Sta(0x03);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x5F + x);
    Sec();
    SbcM(0x0210);
    Sta(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x0800 + y);
    Sta(0x0808 + y);
    Clc();
    Adc(0x08);
    Sta(0x0804 + y);
    Sta(0x080C + y);
    Lda(0x56 + x);
    Xba();
    Lda(0x71 + x);
    Rep(0x20);
    Sec();
    SbcM(0x0216);
    Sec();
    Sbc(0x0001);
    Cmp(0x00F0);
    if (!C()) goto CODE_288AA0;
    Cmp(0xFFE0);
    if (!C()) goto CODE_288AF9;
CODE_288AA0:
    Sep(0x20);
    Sta(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x0801 + y);
    Sta(0x0805 + y);
    Clc();
    Adc(0x08);
    Sta(0x0809 + y);
    Sta(0x080D + y);
    Lda(0x01);
    Sta(0x0802 + y);
    Ina();
    Sta(0x080A + y);
    Lda(0x02);
    Sta(0x0806 + y);
    Ina();
    Sta(0x080E + y);
    Lda(0x00);
    Ora(0x20);
    Sta(0x0803 + y);
    Sta(0x080B + y);
    OraM(0x03);
    Sta(0x0807 + y);
    Sta(0x080F + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Rol();
    Rol();
    Php();
    And(0x01);
    Sta(0x0A20 + y);
    Sta(0x0A22 + y);
    Plp();
    Rol();
    And(0x01);
    Sta(0x0A21 + y);
    Sta(0x0A23 + y);
    Ply();
CODE_288AF9:
    Sep(0x30);
}

// SMB3_NorSpr009_AirshipAnchor_Status01_Main ($288AFC; line 110950): sprite $09 (airship anchor)'s init (status 1).
void LevelEngine::SMB3_NorSpr009_AirshipAnchor_Status01_Main() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Ora(0x0C);
    Sta(Ram::Level_NorSpr_XPosLo + x);
}

// SMB3_NorSpr009_AirshipAnchor_Status02_Main ($288B03; line 110964): sprite $09 (airship anchor)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr009_AirshipAnchor_Status02_Main() {
    Lda(Ram::Level_Player_BoardAirshipAnimationState);
    Cmp(0x03);
    if (!Z()) goto CODE_288B12;
    LdaImm(0xF4);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7D9();
CODE_288B12:
    LdaImm(0xB0);
    Sta(0xC6 + x);
    Stz(0xC7 + x);
    CODE_279F6C();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x080B + y);
    Ora(0x40);
    Sta(0x080B + y);
    Sta(0x0817 + y);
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
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Clc();
    Adc(0x0008);
    Sta(0xDA);
    Cmp(0xFFF0);
    if (C()) goto CODE_288B55;
    Cmp(0x00F0);
    if (C()) goto CODE_288B5A;
CODE_288B55:
    Sep(0x20);
    Sta(0x081D + y);
CODE_288B5A:
    Rep(0x20);
    Lda(0xD8);
    Cmp(0xFFF0);
    if (C()) goto CODE_288B68;
    Cmp(0x00F0);
    if (C()) goto CODE_288B6D;
CODE_288B68:
    Sep(0x20);
    Sta(0x0819 + y);
CODE_288B6D:
    Sep(0x20);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    Adc(0x08);
    Sta(0x01);
    Sta(0x0818 + y);
    Sta(0x081C + y);
    LdaImm(0xC6);
    Sta(0x081A + y);
    Ina();
    Sta(0x081E + y);
    Lda(0x1FE9 + x);
    Asl();
    Ora(0x20);
    Sta(0x081B + y);
    Sta(0x081F + y);
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Rol();
    Rol();
    Rol();
    And(0x01);
    Sta(0x0A26 + y);
    Sta(0x0A27 + y);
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
    Sta(0xD8);
    Sep(0x20);
    LdyImm(0x00E0);
CODE_288BC2:
    Rep(0x20);
    Lda(0xD8);
    Sec();
    Sbc(0x0010);
    Sta(0xD8);
    Cmp(0xFFF0);
    if (C()) goto CODE_288BD6;
    Cmp(0x00F0);
    if (C()) goto CODE_288C20;
CODE_288BD6:
    Sep(0x20);
    Sta(0x0801 + y);
    Clc();
    Adc(0x08);
    Sta(0x0805 + y);
    LdaImm(0xCA);
    Sta(0x0802 + y);
    Ina();
    Sta(0x0806 + y);
    Lda(0x1FE9 + x);
    Asl();
    Ora(0x20);
    Sta(0x0803 + y);
    Sta(0x0807 + y);
    Lda(0x01);
    Sta(0x0800 + y);
    Sta(0x0804 + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Rol();
    Rol();
    Rol();
    And(0x01);
    Sta(0x0A20 + y);
    Sta(0x0A21 + y);
    Ply();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    goto CODE_288BC2;
CODE_288C20:
    Sep(0x30);
}

// SMB3_NorSpr00B_1upMushroom_Status02_Main ($288CA2; line 72466): sprite $0B (1up mushroom)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00B_1upMushroom_Status02_Main() {
    CODE_288EC5();
    Lda(0x0518 + x);
    if (!Z()) { return; }
    Lda(0x9C);
    if (Z()) goto CODE_288CB3;
    CODE_279EDE();
    return;
CODE_288CB3:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_288CC0;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!Z()) goto CODE_288CC0;
    CODE_288FA3();
CODE_288CC0:
    CODE_288FAF();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279EDE();
    CODE_279BC4();
    CODE_288DF0();
}

// CODE_288CD4 ($288CD4; line 72494).
void LevelEngine::CODE_288CD4() {
    LdaImm(0x0D);
    CODE_278A94();
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
}

// SMB3_NorSpr00C_BouncingPowerUps_Status01_Main ($288CE0; line 72504): sprite $0C (bouncing power ups)'s init (status 1).
void LevelEngine::SMB3_NorSpr00C_BouncingPowerUps_Status01_Main() {
    CODE_288F92();
    LdaImm(0x10);
    Sta(0x0520 + x);
    LdyImm(0x10);
    Lda(0x057D);
    if (Z()) goto CODE_288CF6;
    LdyImm(0xC8);
    LdaImm(0x3D);
    Sta(0x0518 + x);
CODE_288CF6:
    Sty(Ram::Level_NorSpr_YSpeed + x);
    Sty(0xA7 + x);
    CODE_288FA3();
    Lda(0x0586);
    And(0x03);
    Sta(Ram::NorSpr00C_BouncingPowerUps_AnimationFrame + x);
    Tay();
    Lda(kDATA_21B8E4 + y);
    Sta(0x1FE9 + x);
}

// SMB3_NorSpr00C_BouncingPowerUps_Status02_Main ($288D0D; line 72530): sprite $0C (bouncing power ups)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00C_BouncingPowerUps_Status02_Main() {
    Lda(0x0586);
    if (!N()) goto CODE_288D17;
    Lda(Ram::Global_FrameCounter);
    Sta(0x0769 + x);
CODE_288D17:
    CODE_288EC5();
    Lda(0x0518 + x);
    if (!Z()) goto CODE_288D42;
    Lda(0x9C);
    if (Z()) goto CODE_288D28;
    CODE_279EDE();
    return;
CODE_288D28:
    CODE_288FAF();
    Lda(0xA7 + x);
    Tay();
    And(0x04);
    if (Z()) goto CODE_288D36;
    LdaImm(0xC0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_288D36:
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279EDE();
    CODE_279BC4();
CODE_288D42:
    CODE_288DF0();
}

// CODE_288D47 ($288D47; line 72563).
void LevelEngine::CODE_288D47() {
    Lda(Ram::NorSpr00C_BouncingPowerUps_AnimationFrame + x);
    if (!Z()) goto CODE_288D65;
    if (powerUpRules_ != nullptr && powerUpRules_->StarTime() == 0) {
        CODE_288D81(); // not in the cartridge: Archipelago's Starman not held yet (only collected)
        return;
    }
    Lda(Ram::Level_PSwitchTimer);
    if (!Z()) goto CODE_288D56;
    LdaImm(Def::LevelMusic_HaveStar);
    Sta(Ram::Global_MusicCh1);
CODE_288D56:
    LdaImm(powerUpRules_ != nullptr ? powerUpRules_->StarTime() : 0xE0); // not in the cartridge's: Archipelago's Starman
    Sta(Ram::Level_Player_StarPowerTimer);
    Stz(0x02C7);
    LdaImm(0x03);
    Sta(0x02C6);
    CODE_288D81(); return;
CODE_288D65:
    Tay();
    Lda(kDATA_21B8E8 + y);
    CmpM(Ram::Level_Player_CurrentPowerUp);
    if (Z()) { CODE_288D7E(); return; }
    Tay();
    Iny();
    Sty(0x0578);
    CODE_288D72();
}

// CODE_288D72 ($288D72; line 72586).
void LevelEngine::CODE_288D72() {
    LdaImm(0x17);
    Sta(Ram::Level_Player_SmokePuffAnimationTimer);
    LdaImm(Def::Define_SMAS_Sound0060_CarryItemToGoal);
    Sta(Ram::Global_SoundCh1);
    CODE_288D81(); return;
}

// CODE_288D7E ($288D7E; line 72593).
void LevelEngine::CODE_288D7E() {
    CODE_288EBF();
    CODE_288D81();
}

// CODE_288D81 ($288D81; line 72595).
void LevelEngine::CODE_288D81() {
    CODE_288EB3();
}

// SMB3_NorSpr00B_1upMushroom_Status01_Main ($288D86; line 72602): sprite $0B (1up mushroom)'s init (status 1).
void LevelEngine::SMB3_NorSpr00B_1upMushroom_Status01_Main() {
    CODE_288F92();
    LdaImm(0x10);
    Sta(0x0520 + x);
    Lda(0x0586);
    if (Z()) { CODE_288D9E(); return; }
    CODE_288DB0();
    LdyImm(0xC8);
    CODE_288DAB();
    CODE_288DA5(); return;
}

// SMB3_NorSpr00D_Mushroom_Status01_Main ($288D86; line 72604): the same code as SMB3_NorSpr00B_1upMushroom_Status01_Main.
void LevelEngine::SMB3_NorSpr00D_Mushroom_Status01_Main() { SMB3_NorSpr00B_1upMushroom_Status01_Main(); }

// CODE_288D9E ($288D9E; line 72616).
void LevelEngine::CODE_288D9E() {
    LdyImm(0x10);
    Lda(0x057D);
    if (Z()) { CODE_288DAB(); return; }
    CODE_288DA5();
}

// CODE_288DA5 ($288DA5; line 72620).
void LevelEngine::CODE_288DA5() {
    LdaImm(0x3D);
    Sta(0x0518 + x);
}

// CODE_288DAB ($288DAB; line 72625).
void LevelEngine::CODE_288DAB() {
    Sty(Ram::Level_NorSpr_YSpeed + x);
    Sty(0xA7 + x);
}

// CODE_288DB0 ($288DB0; line 72630).
void LevelEngine::CODE_288DB0() {
    LdyImm(0x10);
    Lda(Ram::Level_Player_XPosLo);
    And(0x10);
    if (!Z()) goto CODE_288DBA;
    LdyImm(0xF0);
CODE_288DBA:
    Sty(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr00D_Mushroom_Status02_Main ($288DBD; line 72643): sprite $0D (mushroom)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00D_Mushroom_Status02_Main() {
    CODE_288EC5();
    Lda(0x0518 + x);
    if (!Z()) { CODE_288DF0(); return; }
    Lda(0x9C);
    if (Z()) goto CODE_288DD1;
    CODE_279EDE();
    CODE_288DFA();
    return;
CODE_288DD1:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_288DDE;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!Z()) goto CODE_288DDE;
    CODE_288FA3();
CODE_288DDE:
    CODE_288FAF();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279EDE();
    CODE_288DFA();
    CODE_279BC4();
    CODE_288DF0();
}

// CODE_288DF0 ($288DF0; line 72667).
void LevelEngine::CODE_288DF0() {
    Lda(0x0520 + x);
    if (!Z()) { return; }
    CODE_27A317();
}

// CODE_288DFA ($288DFA; line 72676).
void LevelEngine::CODE_288DFA() {
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (!Z()) goto CODE_288E02;
    CODE_288E8F(); return;
CODE_288E02:
    Rep(0x30);
    Lda(0xC6 + x);
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(0x0A20 + y);
    Sta(0x0A21 + y);
    Sta(0x0A22 + y);
    Sta(0x0A23 + y);
    Ldy(0xC6 + x);
    LdxImm(0x0000);
    Lda(0x0800 + y);
    Cmp(0xF8);
    if (C()) goto CODE_288E2F;
    LdxImm(0x0004);
    Lda(0x0804 + y);
    Cmp(0xF8);
    if (!C()) { CODE_288E8F(); return; }
CODE_288E2F:
    Stx(0xD8);
    Rep(0x20);
    Tya();
    Clc();
    AdcM(0xD8);
    Sta(0xDC);
    Sep(0x30);
    Ldx(0x9B);
    CODE_27A19E();
    Rep(0x10);
    Ldy(0xC6 + x);
    Ldx(0xDC);
    Lda(0x0800 + x);
    Sta(0x0800 + y);
    Sta(0x0808 + y);
    Lda(0x0801 + x);
    Sta(0x0801 + y);
    Lda(0x0809 + x);
    Sta(0x0809 + y);
    Lda(0x0802 + x);
    Sta(0x0802 + y);
    Lda(0x080A + x);
    Sta(0x080A + y);
    Lda(0x0803 + x);
    Sta(0x0803 + y);
    Lda(0x080B + x);
    Sta(0x080B + y);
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
    LdaImm(0x01);
    Sta(0x0A20 + x);
    Sta(0x0A22 + x);
    Dea();
    Sta(0x0A20 + y);
    Sta(0x0A22 + y);
    CODE_288E8F();
}

// CODE_288E8F ($288E8F; line 72746).
void LevelEngine::CODE_288E8F() {
    Sep(0x10);
    Ldx(0x9B);
}

// CODE_288E94 ($288E94; line 72753).
void LevelEngine::CODE_288E94() {
    LdaImm(0x01);
    Sta(0x00);
    CODE_288E98();
}

// CODE_288E98 ($288E98; line 72756).
void LevelEngine::CODE_288E98() {
    CODE_288EBF();
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) { CODE_288EB3(); return; }
    LdaImm(0x02);
    Sta(0x0578);
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_288EAE;
    CODE_288D72();
    return;
CODE_288EAE:
    LdaImm(0x2F);
    Sta(Ram::Level_Player_SizeChangeAnimationTimer);
    CODE_288EB3();
}

// CODE_288EB3 ($288EB3; line 72770).
void LevelEngine::CODE_288EB3() {
    LdaImm(0x09);
    CODE_278A94();
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
}

// CODE_288EBF ($288EBF; line 72779).
void LevelEngine::CODE_288EBF() {
    LdaImm(Def::Define_SMAS_Sound0060_GetPowerup);
    Sta(Ram::Global_SoundCh1);
}

// CODE_288EC5 ($288EC5; line 72786).
void LevelEngine::CODE_288EC5() {
    Lda(0x0518 + x);
    if (!Z()) goto CODE_288ECD;
    CODE_288F89(); return;
CODE_288ECD:
    Cmp(0x2D);
    if (!Z()) goto CODE_288ED6;
    LdaImm(Def::Define_SMAS_Sound0063_HitItemBlock);
    Sta(Ram::Global_SoundCh3);
CODE_288ED6:
    if (!C()) goto CODE_288EDB;
    CODE_288F88(); return;
CODE_288EDB:
    LdaImm(0x08);
    Sta(0x1A4F + x);
    DecM(0x0689 + x);
    if (!N()) goto CODE_288EFB;
    LdaImm(0x02);
    Sta(0x0689 + x);
    Lda(0x9C);
    if (!Z()) goto CODE_288EFB;
    Lda(0x71 + x);
    Sec();
    Sbc(0x01);
    Sta(0x71 + x);
    Lda(0x56 + x);
    Sbc(0x00);
    Sta(0x56 + x);
CODE_288EFB:
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    CODE_279EDE();
    Lda(0x0586);
    Asl();
    if (!Z()) goto CODE_288F84;
    LdyImm(0x00);
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_288F84;
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x71 + x);
    And(0xF0);
    Clc();
    Adc(0x0F);
    Sec();
    SbcM(0x0543);
    Sta(0x07F1 + y);
    Sta(0x07F5 + y);
    Clc();
    Adc(0x08);
    Sta(0x07F9 + y);
    Sta(0x07FD + y);
    LdaImm(0x76);
    Sta(0x07F2 + y);
    Sta(0x07F6 + y);
    Ina();
    Sta(0x07FA + y);
    Sta(0x07FE + y);
    LdaImm(0x10);
    Sta(0x07F3 + y);
    Sta(0x07F7 + y);
    Sta(0x07FB + y);
    Sta(0x07FF + y);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x07F0 + y);
    Sta(0x07F8 + y);
    Clc();
    Adc(0x08);
    Sta(0x07F4 + y);
    Sta(0x07FC + y);
    Phy();
    Rep(0x20);
    Tya();
    Sec();
    Sbc(0x0010);
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(0x0A20 + y);
    Sta(0x0A21 + y);
    Sta(0x0A22 + y);
    Sta(0x0A23 + y);
    Ply();
    Sep(0x10);
CODE_288F84:
    CODE_279BC4();
    CODE_288F88();
}

// CODE_288F88 ($288F88; line 72880).
void LevelEngine::CODE_288F88() {
}

// CODE_288F89 ($288F89; line 72883).
void LevelEngine::CODE_288F89() {
    Lda(0x9C);
    if (Z()) { return; }
    CODE_279EDE();
}

// CODE_288F92 ($288F92; line 72892).
void LevelEngine::CODE_288F92() {
    LdyImm(0x00);
    Lda(0x5F + x);
    Sec();
    SbcM(0x0210);
    CmpM(Ram::Level_Player_OnScreenXPos);
    if (!C()) goto CODE_288F9F;
    Iny();
CODE_288F9F:
    Sty(0x058D);
}

// CODE_288FA3 ($288FA3; line 72906).
void LevelEngine::CODE_288FA3() {
    LdyImm(0x10);
    Lda(0x058D);
    if (!Z()) goto CODE_288FAC;
    LdyImm(0xF0);
CODE_288FAC:
    Sty(0x8C + x);
}

// CODE_288FAF ($288FAF; line 72917).
void LevelEngine::CODE_288FAF() {
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    Tay();
    And(0x04);
    if (Z()) goto CODE_288FBE;
    CODE_278B67();
CODE_288FBE:
    Tya();
    And(0x08);
    if (Z()) goto CODE_288FC7;
    LdaImm(0x04);
    Sta(0x9E + x);
CODE_288FC7:
    Lda(0x1F76);
    Cmp(0xF3);
    if (!Z()) goto CODE_288FDE;
    LdaImm(0xD0);
    Sta(0x9E + x);
    Lda(0x5F + x);
    Asl();
    Asl();
    Asl();
    Asl();
    EorM(0x8C + x);
    And(0x80);
    if (!Z()) goto CODE_288FFC;
CODE_288FDE:
    Tya();
    And(0x03);
    if (Z()) { return; }
    Cpx(0x05);
    if (!Z()) goto CODE_288FFC;
    Lsr();
    Lda(0x5F + x);
    And(0x0F);
    LdyImm(0x03);
    if (C()) goto CODE_288FF2;
    LdyImm(0x03);
CODE_288FF2:
    Sty(0x00);
    Clc();
    AdcM(0x00);
    Cmp(0x08);
    if (C()) goto CODE_288FFC;
    return;
CODE_288FFC:
    CODE_279906();
    CODE_27990E();
}

// SMB3_NorSpr019_FireFlower_Status01_Main ($289005; line 72973): sprite $19 (fire flower)'s init (status 1).
void LevelEngine::SMB3_NorSpr019_FireFlower_Status01_Main() {
    LdaImm(0x10);
    Sta(Ram::NorSpr019_FireFlower_DisableInteractionTimer + x);
    Lda(0x0586);
    if (Z()) goto CODE_289015;
    CODE_288DB0();
    CODE_28901C(); return;
CODE_289015:
    LdyImm(0x10);
    Lda(0x057D);
    if (Z()) { CODE_289022(); return; }
    CODE_28901C();
}

// CODE_28901C ($28901C; line 72986).
void LevelEngine::CODE_28901C() {
    LdaImm(0x3D);
    Sta(0x0518 + x);
}

// CODE_289022 ($289022; line 72991).
void LevelEngine::CODE_289022() {
    Sty(Ram::Level_NorSpr_YSpeed + x);
    Sty(0xA7 + x);
}

// SMB3_NorSpr019_FireFlower_Status02_Main ($289027; line 72999): sprite $19 (fire flower)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr019_FireFlower_Status02_Main() {
    Lda(0x0586);
    if (!N()) goto CODE_289031;
    Lda(Ram::Global_FrameCounter);
    Sta(0x0769 + x);
CODE_289031:
    CODE_288EC5();
    Lda(0x0518 + x);
    if (!Z()) goto CODE_289053;
    Lda(0x9C);
    if (Z()) goto CODE_289042;
    CODE_279EDE();
    return;
CODE_289042:
    CODE_288FAF();
    CODE_279EDE();
    CODE_279BC4();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!Z()) goto CODE_289053;
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_289053:
    CODE_288DF0();
}

// CODE_289058 ($289058; line 73027).
void LevelEngine::CODE_289058() {
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_289064;
    Ldy(0x0586);
    if (!Z()) goto CODE_289064;
    CODE_288E98(); return;
CODE_289064:
    Cmp(0x02);
    if (Z()) goto CODE_289072;
    LdaImm(0x1F);
    Sta(Ram::Level_Player_FireFlowerGetPaletteAnimationTimer);
    LdaImm(0x03);
    Sta(0x0578);
CODE_289072:
    CODE_288EBF();
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Sta(Ram::Level_Player_IsTanookiStatueTimer);
    CODE_288EB3();
}

// SMB3_NorSpr01B_HorizontalBounceSprite_Status01_Main ($2890A7; line 73067): sprite $1B (horizontal bounce sprite)'s init (status 1).
void LevelEngine::SMB3_NorSpr01B_HorizontalBounceSprite_Status01_Main() {
    Lda(0x057D);
    Sta(0x0691 + x);
    LdyImm(0xF0);
    Cmp(0x02);
    if (Z()) goto CODE_2890B5;
    LdyImm(0x10);
CODE_2890B5:
    Sty(Ram::Level_Player_XSpeed);
    Lda(0x057C);
    Sta(0x0689 + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_YOffscreenFlag + x);
    Sta(Ram::Level_NorSpr_XOffscreenFlag + x);
    Sta(0x057C);
    Sta(0x0679 + x);
    LdaImm(0x0A);
    Sta(0x0526 + x);
    CODE_288A45();
}

// SMB3_NorSpr01B_HorizontalBounceSprite_Status02_Main ($2890D4; line 73092): sprite $1B (horizontal bounce sprite)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr01B_HorizontalBounceSprite_Status02_Main() {
    Ldy(0x0526 + x);
    if (!Z()) goto CODE_289112;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(0x0689 + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_21B8B5 + y);
    Sta(0x0B);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0x0E);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0F);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(0x0C);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x0D);
    CODE_27A8B2();
    LdyImm(0x0A);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) goto CODE_289107;
    LdyImm(0xF6);
CODE_289107:
    Tya();
    Clc();
    AdcM(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(Ram::Level_NorSpr_OnScreenXPos + x);
    CODE_27A317();
    return;
CODE_289112:
    Lda(0x0526 + x);
    Cmp(0x05);
    if (!Z()) goto CODE_289126;
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x07B4);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x07B3);
    CODE_289160(); return;
CODE_289126:
    Cmp(0x0A);
    if (!Z()) { CODE_289160(); return; }
    Lda(0x0689 + x);
    And(0x0F);
    Tay();
    Lda(kDATA_21B8AD + y);
    if (Z()) { CODE_289160(); return; }
    Sta(0x00);
    LdyImm(0x05);
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    Lda(0x00);
    Sta(Ram::Level_NorSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_NorSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_NorSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    Sbc(0x01);
    Sta(Ram::Level_NorSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + y);
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    CODE_289160();
}

// CODE_289160 ($289160; line 73163).
void LevelEngine::CODE_289160() {
    CODE_27A7F0();
    CODE_288A45();
    Ldy(0x0526 + x);
    Lda(kDATA_21B8BD + y);
    Ldy(0x0691 + x);
    Cpy(0x02);
    if (Z()) goto CODE_289178;
    SMB3_UnnecessaryInvertARt_Main();
CODE_289178:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    DecM(0x0526 + x);
}

// CODE_28917E ($28917E; line 73179).
void LevelEngine::CODE_28917E() {
    LdyImm(0x10);
    Lda(Ram::Level_Player_XPosLo);
    CmpM(Ram::Level_NorSpr_XPosLo + x);
    if (!N()) goto CODE_289188;
    LdyImm(0xF0);
CODE_289188:
    Sty(Ram::Level_Player_XSpeed);
    LdyImm(0x0F);
    Lda(Ram::Level_Player_XPosLo);
    Pha();
    And(0x0F);
    Cmp(0x08);
    if (!N()) goto CODE_289197;
    LdyImm(0x00);
CODE_289197:
    Sty(0x00);
    Pla();
    And(0xF0);
    OraM(0x00);
    Sta(Ram::Level_Player_XPosLo);
}

// SMB3_NorSpr01E_RaccoonLeaf_Status01_Main ($2891F9; line 73210): sprite $1E (raccoon leaf)'s init (status 1).
void LevelEngine::SMB3_NorSpr01E_RaccoonLeaf_Status01_Main() {
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::NorSpr01E_RaccoonLeaf_HorizontalMovementDirection + x);
    LdaImm(0x0C);
    Ldy(0x057D);
    if (Z()) goto CODE_28920B;
    LdaImm(0xF3);
    DecM(Ram::Level_NorSpr_YPosHi + x);
CODE_28920B:
    Clc();
    AdcM(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    if (!C()) goto CODE_289214;
    IncM(Ram::Level_NorSpr_YPosHi + x);
CODE_289214:
    Lda(kDATA_21B8F8 + y);
    Sta(Ram::NorSpr01E_RaccoonLeaf_FlyingOutOfBlockTimer + x);
    Lda(kDATA_21B8F4 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0x10);
    Sta(Ram::NorSpr01E_RaccoonLeaf_DisableInteractionTimer + x);
    Lda(0x0586);
    if (Z()) { return; }
    LdaImm(0x02);
    Sta(0x1FE9 + x);
}

// SMB3_NorSpr01E_RaccoonLeaf_Status02_Main ($28922F; line 73243): sprite $1E (raccoon leaf)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr01E_RaccoonLeaf_Status02_Main() {
    Lda(0x9C);
    if (!Z()) { CODE_289284(); return; }
    Lda(Ram::NorSpr01E_RaccoonLeaf_FlyingOutOfBlockTimer + x);
    if (Z()) goto CODE_28924C;
    CODE_27A7E5();
    IncM(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Cmp(0x00);
    if (Z()) goto CODE_289247;
    CODE_289277(); return;
CODE_289247:
    LdaImm(0x00);
    Sta(Ram::NorSpr01E_RaccoonLeaf_FlyingOutOfBlockTimer + x);
CODE_28924C:
    Lda(Ram::NorSpr01E_RaccoonLeaf_HorizontalMovementDirection + x);
    And(0x01);
    Tay();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    AdcM(kDATA_21B8FC + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21B8FE + y);
    if (!Z()) goto CODE_289262;
    IncM(Ram::NorSpr01E_RaccoonLeaf_HorizontalMovementDirection + x);
CODE_289262:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!N()) goto CODE_289267;
    Iny();
CODE_289267:
    Lda(kDATA_21B900 + y);
    Clc();
    Adc(0x06);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7F0();
    CODE_27A7E5();
    CODE_289277();
}

// CODE_289277 ($289277; line 73281).
void LevelEngine::CODE_289277() {
    LdaImm(0x40);
    Ldy(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) { CODE_289284(); return; }
    if (!N()) goto CODE_289281;
    LdaImm(0x00);
CODE_289281:
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_289284();
}

// CODE_289284 ($289284; line 73289).
void LevelEngine::CODE_289284() {
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279EBC();
    CODE_279BC4();
    CODE_288DF0();
}

// CODE_289295 ($289295; line 73298).
void LevelEngine::CODE_289295() {
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (!Z()) goto CODE_2892A1;
    Lda(0x0586);
    if (!Z()) goto CODE_2892A1;
    CODE_288E98(); return;
CODE_2892A1:
    Cmp(0x03);
    if (!Z()) goto CODE_2892AA;
    CODE_288EBF();
    if (!Z()) goto CODE_2892B9;
CODE_2892AA:
    LdaImm(Def::Define_SMAS_Sound0060_CarryItemToGoal);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x17);
    Sta(Ram::Level_Player_SmokePuffAnimationTimer);
    LdaImm(0x04);
    Sta(0x0578);
CODE_2892B9:
    LdaImm(0x00);
    Sta(Ram::Level_Player_IsTanookiStatueTimer);
    CODE_288EB3();
}

// SMB3_NorSpr01F_VineHead_Status01_Main ($2892C3; line 111858): sprite $1F (vine head)'s init (status 1).
void LevelEngine::SMB3_NorSpr01F_VineHead_Status01_Main() {
    LdaImm(0x20);
    Sta(0x0679 + x);
}

// SMB3_NorSpr01F_VineHead_Status02_Main ($2892C9; line 111871): sprite $1F (vine head)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr01F_VineHead_Status02_Main() {
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7D9();
    Lda(Ram::Level_NorSpr_YPosHi + x);
    if (N()) goto CODE_2892E9;
    CODE_278B93();
    Lda(0x064B);
    Pha();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Tay();
    Pla();
    CmpM(Ram::Global_Map16FloorTileAttributeTable + y);
    if (!C()) goto CODE_2892EF;
CODE_2892E9:
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    return;
CODE_2892EF:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    And(0x0F);
    if (!Z()) goto CODE_2892FB;
    Sta(0x0679 + x);
    SMB3_NorSpr01F_VineHead_Status02_CODE_289312();
CODE_2892FB:
    Lda(0x0518 + x);
    if (!Z()) goto CODE_28930D;
    LdaImm(0x0C);
    Sta(0x0518 + x);
    Lda(0x0669 + x);
    Eor(0x01);
    Sta(0x0669 + x);
CODE_28930D:
    CODE_279EDE();
}

// SMB3_NorSpr01F_VineHead_Status02_CODE_289312 ($289312; line 111911): part of sprite $1F (vine head)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr01F_VineHead_Status02_CODE_289312() {
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Asl();
    Tay();
    Lda(kDATA_218200 + y);
    Sta(0xD8);
    Lda(kDATA_218200 + 1 + y);
    Sta(0xD9);
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0xDA);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    if (Z()) goto CODE_28932A;
    IncM(0xD9);
CODE_28932A:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    And(0xF0);
    Sta(0x02);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Tay();
    LdaImm(0x85);
    StaLongY(0xD8);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Cmp(0x03);
    if (!C()) goto CODE_289347;
    SMB3_NorSpr01F_VineHead_Status02_CODE_2893C8(); return;
CODE_289347:
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    And(0x01);
    if (Z()) goto CODE_289351;
    LdyImm(0x04);
CODE_289351:
    Sty(0xDB);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Ldy(Ram::Level_NorSpr_YPosHi + x);
    if (!Z()) goto CODE_28935D;
    Cmp(0xF0);
    if (!C()) goto CODE_28935D;  // both arms land here (retail); only the carry differs
CODE_28935D:
    Asl();
    Adc(0x00);
    Asl();
    Adc(0x00);
    Pha();
    And(0x03);
    OraM(kDATA_21B903 + y);
    Clc();
    AdcM(0xDB);
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    Sta(0x1602 + y);
    Sta(0x160A + y);
    Pla();
    And(0xC0);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Lsr();
    Lsr();
    Lsr();
    OraM(0x00);
    Sta(0x1603 + y);
    Clc();
    Adc(0x01);
    Sta(0x160B + y);
    LdaImm(0x80);
    Sta(0x1604 + y);
    Sta(0x160C + y);
    LdaImm(0x03);
    Sta(0x1605 + y);
    Sta(0x160D + y);
    LdaImm(0xC4);
    Sta(0x1606 + y);
    LdaImm(0xC4);
    Sta(0x1608 + y);
    LdaImm(0xC6);
    Sta(0x160E + y);
    LdaImm(0xC6);
    Sta(0x1610 + y);
    LdaImm(0x1C);
    Sta(0x1607 + y);
    Sta(0x1609 + y);
    Sta(0x160F + y);
    Sta(0x1611 + y);
    LdaImm(0xFF);
    Sta(0x1612 + y);
    Tya();
    Clc();
    Adc(0x10);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    SMB3_NorSpr01F_VineHead_Status02_CODE_2893C8();
}

// SMB3_NorSpr01F_VineHead_Status02_CODE_2893C8 ($2893C8; line 112005): part of sprite $1F (vine head)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr01F_VineHead_Status02_CODE_2893C8() {
}

// SMB3_NorSpr007_SecretToadHouseWarp_Status01_Main ($2893D2; line 110825): sprite $07 (secret toad house warp)'s init (status 1).
void LevelEngine::SMB3_NorSpr007_SecretToadHouseWarp_Status01_Main() {
    Lda(0x7E396E);
    if (Z()) { return; }
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
}

// SMB3_NorSpr007_SecretToadHouseWarp_Status02_Main ($2893DE; line 110842): sprite $07 (secret toad house warp)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr007_SecretToadHouseWarp_Status02_Main() {
    Lda(0x9C);
    if (!Z()) { return; }
    CODE_279BC4();
    Lda(Ram::Level_Player_BehindLayer1Timer);
    if (Z()) { return; }
    CODE_27A7AE();
    Lda(0x0E);
    Clc();
    Adc(0x04);
    Cmp(0x08);
    if (C()) { return; }
    CODE_27A7C5();
    Lda(0x0E);
    Clc();
    Adc(0x08);
    Cmp(0x10);
    if (C()) { return; }
    LdaImm(0x01);
    Sta(Ram::Level_ToadHouseChestContentsIndex);
    Lsr();
    Sta(0x8B);
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(0xE8);  // #SMB3_LevelData_SpecialToadHouse_Sprite_Main
    Sta(Ram::Level_SpriteDataPtrLo);
    LdaImm(0xE5);  // #SMB3_LevelData_SpecialToadHouse_Sprite_Main>>8
    Sta(Ram::Level_SpriteDataPtrHi);
    LdaImm(0x8D);  // #SMB3_LevelData_SpecialToadHouse_Level_Main
    Sta(Ram::Level_LevelDataPtrLo);
    LdaImm(0x96);  // #SMB3_LevelData_SpecialToadHouse_Level_Main>>8
    Sta(Ram::Level_LevelDataPtrHi);
    LdaImm(0x25);  // #SMB3_LevelData_SpecialToadHouse_Level_Main>>16
    Sta(Ram::Level_LevelDataPtrBank);
    LdaImm(0x05);
    Sta(0x0414);
    Sta(0x7E396E);
}

// CODE_2894B5 ($2894B5; line 73377).
void LevelEngine::CODE_2894B5() {
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) { return; }
    CODE_278B67();
}

// SMB3_NorSpr00E_KoopaKid_Status01_Main ($2894C0; line 111162): sprite $0E (koopa kid)'s init (status 1).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status01_Main() {
    Lda(Ram::Global_CurrentWorld);
    Asl();
    Asl();
    Asl();
    Tay();
    Rep(0x20);
    Lda(kDATA_21B905 + y);
    Sta(0x1440);
    Lda(kDATA_21B905 + 2 + y);
    Sta(0x1442);
    Lda(kDATA_21B905 + 4 + y);
    Sta(0x1444);
    Lda(kDATA_21B905 + 6 + y);
    Sta(0x1446);
    Sep(0x20);
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
    Ldx(0x9B);
    LdaImm(0x0A);
    Sta(0x1CF6 + x);
    LdaImm(0x40);
    Sta(0x1FD2 + x);
}

// SMB3_NorSpr00E_KoopaKid_Status02_Main ($2894F5; line 111195): sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_Main() {
    SMB3_NorSpr00E_KoopaKid_Status02_Sub();
}

// SMB3_NorSpr00E_KoopaKid_Status02_Sub ($2894F9; line 111200): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_Sub() {
    Lda(0x07BE);
    switch (ExecutePtrAbsolute(kDATA_289500)) {
    case 0x00: SMB3_NorSpr00E_KoopaKid_Status02_CODE_289556(); return;
    case 0x01: SMB3_NorSpr00E_KoopaKid_Status02_CODE_289510(); return;
    case 0x02: SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABE(); return;
    case 0x03: SMB3_NorSpr00E_KoopaKid_Status02_CODE_289AB6(); return;
    case 0x04: SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABF(); return;
    case 0x05: SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ACC(); return;
    case 0x06: SMB3_NorSpr00E_KoopaKid_Status02_CODE_289AFE(); return;
    case 0x07: SMB3_NorSpr00E_KoopaKid_Status02_CODE_289B18(); return;
    default: DispatchOverrun("DATA_289500", a);
    }
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289510 ($289510; line 111214): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289510() {
    CODE_28981D();
    Lda(0x9C);
    if (!Z()) { return; }
    Lda(0x0520 + x);
    Cmp(0x08);
    if (!C()) goto CODE_28952B;
    if (!Z()) { return; }
    LdaImm(Def::Define_SMAS_Sound0063_BossDefeat);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0xFF);
    Sta(0x02E1);
    return;
CODE_28952B:
    Ora(0x04);
    Sta(0x0520 + x);
    Cmp(0x08);
    if (!Z()) goto CODE_289534;
CODE_289534:
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    Cmp(0x03);
    if (!Z()) goto CODE_289549;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sbc(0x78);
    Cmp(0x10);
    if (C()) goto CODE_289549;
    IncM(0x07BE);
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_28975A(); return;
CODE_289549:
    CODE_27A7F0();
    LdaImm(0xA0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7D9();
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289556 ($289556; line 111252): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289556() {
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x05);
    if (!Z()) goto CODE_289560;
    CODE_289CC4(); return;
CODE_289560:
    Lda(0x0689 + x);
    if (Z()) goto CODE_289580;
    DecM(0x0689 + x);
    Lda(0xA6);
    if (!Z()) goto CODE_289580;
    IncM(0xA6);
    LdaImm(0x20);
    Sta(Ram::Level_Player_DisableControlsTimer);
    LdaImm(0xF0);
    Sta(Ram::Level_Player_YSpeed);
    DecM(Ram::Level_Player_YPosLo);
    Ldy(Ram::Level_Player_YPosLo);
    Iny();
    if (!Z()) goto CODE_289580;
    DecM(Ram::Level_Player_YPosHi);
CODE_289580:
    CODE_28981D();
    Lda(0x9C);
    if (!Z()) { return; }
    CODE_289C50();
    CODE_28964E();
    CODE_27A317();
    CODE_27A7AE();
    Lda(0x0520 + x);
    if (Z()) goto CODE_2895BE;
    Cmp(0x40);
    if (C()) { return; }
    Lsr();
    if (!Z()) goto CODE_2895AA;
    Sta(0x0669 + x);
    Lda(0x0F);
    Sta(0x0679 + x);
    return;
CODE_2895AA:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) { return; }
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21B94B + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xB8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    return;
CODE_2895BE:
    Lda(0x0518 + x);
    if (Z()) goto CODE_2895D9;
    And(0x07);
    if (!Z()) { return; }
    LdaImm(0x03);
    Sta(0x0669 + x);
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x02);
    if (!Z()) goto CODE_2895D6;
    CODE_289E79(); return;
CODE_2895D6:
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_28965C(); return;
CODE_2895D9:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) { SMB3_NorSpr00E_KoopaKid_Status02_CODE_28964D(); return; }
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_2895F3;
    Lda(0x0F);
    Sta(0x0679 + x);
    LdyImm(0x10);
    Asl();
    if (N()) goto CODE_2895F1;
    LdyImm(0xF0);
CODE_2895F1:
    Sty(Ram::Level_NorSpr_XSpeed + x);
CODE_2895F3:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    Ldy(0x4D + x);
    Lda(kDATA_21B94D + y);
    Clc();
    AdcM(Ram::Global_CurrentWorld);
    Tay();
    Lda(Ram::Global_FrameCounter);
    AndM(kDATA_21B965 + y);
    if (!Z()) goto CODE_289614;
    Lda(kDATA_21B97A + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    return;
CODE_289614:
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x02);
    if (!Z()) goto CODE_289627;
    Lda(0x4D + x);
    CmpM(0x0771 + x);
    if (!C()) { SMB3_NorSpr00E_KoopaKid_Status02_CODE_28964D(); return; }
    IncM(0x0771 + x);
    if (!Z()) goto CODE_28962E;
CODE_289627:
    Lda(Ram::Global_FrameCounter);
    AndM(kDATA_21B950 + y);
    if (!Z()) { SMB3_NorSpr00E_KoopaKid_Status02_CODE_28964D(); return; }
CODE_28962E:
    Lda(0x0F);
    Sta(0x0679 + x);
    LdaImm(0x02);
    Sta(0x0669 + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x10);
    Ldy(Ram::Global_CurrentWorld);
    Cpy(0x02);
    if (Z()) goto CODE_28964A;
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_2896C5();
    LdaImm(0x20);
CODE_28964A:
    Sta(0x0518 + x);
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_28964D();
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_28964D ($28964D; line 111382): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_28964D() {
}

// CODE_28964E ($28964E; line 73392).
void LevelEngine::CODE_28964E() {
    Lda(0x1CF6 + x);
    if (!Z()) { SMB3_NorSpr00E_KoopaKid_Status02_CODE_28964D(); return; }
    LdaImm(0x02);
    Sta(0x4D + x);
    CODE_2897D0();
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_28965C ($28965C; line 111391): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_28965C() {
    Lda(0x0679 + x);
    Asl();
    Rol();
    Rol();
    And(0x01);
    Tay();
    Lda(kDATA_21B98F + y);
    Sta(0x00);
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    if (C()) { return; }
    LdaImm(Def::SpriteID_ExtSpr08_WandBlast);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0xD9);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0xD8);
    Rep(0x20);
    Lda(0x00);
    And(0x00FF);
    Cmp(0x0080);
    if (!C()) goto CODE_28968C;
    Ora(0xFF00);
CODE_28968C:
    Clc();
    AdcM(0xD8);
    Sep(0x20);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Xba();
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Clc();
    Adc(0x0A);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Lda(0x077B + x);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Lda(0x0776 + x);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    LdaImm(0xFF);
    Sta(0x06D1 + y);
    Lda(0x04E2);
    And(0x80);
    if (!Z()) { return; }
    LdaImm(Def::Define_SMAS_Sound0060_CarryItemToGoal);
    Sta(Ram::Global_SoundCh1);
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_2896C5 ($2896C5; line 111442): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_2896C5() {
    LdaImm(0x14);
    Sta(0x01);
    Txa();
    Pha();
    Tya();
    Pha();
    Lda(Ram::Level_Player_YPosLo);
    Pha();
    Cmp(0x50);
    if (C()) goto CODE_2896D8;
    LdaImm(0x50);
    Sta(Ram::Level_Player_YPosLo);
CODE_2896D8:
    SMB3_CheckPlayerPositionRelativeToSprite_Y();
    Sty(0x02);
    Lda(0x0F);
    if (!N()) goto CODE_2896E6;
    SMB3_UnnecessaryInvertARt_Main();
CODE_2896E6:
    Sta(0x0C);
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Sty(0x03);
    Lda(0x0F);
    if (!N()) goto CODE_2896F6;
    SMB3_UnnecessaryInvertARt_Main();
CODE_2896F6:
    Sta(0x0D);
    LdyImm(0x00);
    Lda(0x0D);
    CmpM(0x0C);
    if (C()) goto CODE_289709;
    Iny();
    Pha();
    Lda(0x0C);
    Sta(0x0D);
    Pla();
    Sta(0x0C);
CODE_289709:
    LdaImm(0x00);
    Sta(0x0B);
    Sta(0x00);
    Ldx(0x01);
CODE_289711:
    Lda(0x0B);
    Clc();
    AdcM(0x0C);
    CmpM(0x0D);
    if (!C()) goto CODE_28971E;
    SbcM(0x0D);
    IncM(0x00);
CODE_28971E:
    Sta(0x0B);
    Dex();
    if (!Z()) goto CODE_289711;
    Tya();
    if (Z()) goto CODE_289730;
    Lda(0x00);
    Pha();
    Lda(0x01);
    Sta(0x00);
    Pla();
    Sta(0x01);
CODE_289730:
    Lda(0x00);
    Ldy(0x02);
    if (Z()) goto CODE_28973C;
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x00);
CODE_28973C:
    Lda(0x01);
    Ldy(0x03);
    if (Z()) goto CODE_289748;
    SMB3_UnnecessaryInvertARt_Main();
    Sta(0x01);
CODE_289748:
    Pla();
    Sta(Ram::Level_Player_YPosLo);
    Pla();
    Tay();
    Pla();
    Tax();
    Lda(0x00);
    Sta(0x077B + x);
    Lda(0x01);
    Sta(0x0776 + x);
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_28975A ($28975A; line 111530): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_28975A() {
    LdyImm(0x05);
CODE_28975C:
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (Z()) goto CODE_289765;
    Dey();
    if (!N()) goto CODE_28975C;
    return;
CODE_289765:
    LdaImm(Def::SpriteID_ExtSpr10_MagicWand);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    LdaImm(0x80);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0x00);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    LdaImm(0x50);
    Sta(0x06BD + y);
    Stz(0x1CFE);
}

// CODE_28978D ($28978D; line 73406).
void LevelEngine::CODE_28978D() {
    Lda(0x0669 + x);
    Cmp(0x04);
    if (!C()) goto CODE_2897AE;
    CODE_27A7C5();
    Ldy(0x0E);
    Cpy(0x04);
    if (!N()) { return; }
    Dey();
    if (N()) goto CODE_2897AE;
    Lda(Ram::Global_FrameCounter);
    Lsr();
    LdaImm(0x30);
    if (C()) goto CODE_2897AA;
    LdaImm(0xD0);
CODE_2897AA:
    Sta(0x8B);
    goto CODE_2897B8;
CODE_2897AE:
    Lda(0x0B);
    Lsr();
    if (C()) goto CODE_2897B8;
    CODE_27A4C7();
    return;
CODE_2897B8:
    LdaImm(0xD0);
    Sta(0x9D);
    Lda(0x0520 + x);
    if (!Z()) { CODE_28981C(); return; }
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x05);
    if (!Z()) { CODE_2897D0(); return; }
    CODE_289E2A();
    CODE_2897D0();
}

// CODE_2897D0 ($2897D0; line 73448).
void LevelEngine::CODE_2897D0() {
    LdaImm(0x00);
    Sta(0x8C + x);
    Ldy(0x9E + x);
    if (!N()) goto CODE_2897DA;
    Sta(0x9E + x);
CODE_2897DA:
    IncM(0x4D + x);
    Lda(0x4D + x);
    Cmp(0x03);
    if (C()) goto CODE_2897E8;
    LdaImm(0x80);
    Sta(0x0520 + x);
    return;
CODE_2897E8:
    LdyImm(0x04);
CODE_2897EA:
    CpyM(0x9B);
    if (Z()) goto CODE_2897FD;
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (Z()) goto CODE_2897FD;
    LdaImm(0x08);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    LdaImm(0x1F);
    Sta(0x0518 + y);
CODE_2897FD:
    Dey();
    if (!N()) goto CODE_2897EA;
    IncM(0x07BE);
    LdaImm(0x81);
    Sta(0x05F3);
    LdaImm(0x7F);
    Sta(0x1CF6 + x);
    LdaImm(0x80);
    Sec();
    SbcM(0x5F + x);
    Sta(0x8C + x);
    Asl();
    RorM(0x8C + x);
    LdaImm(0xA0);
    Sta(0x0520 + x);
    CODE_28981C();
}

// CODE_28981C ($28981C; line 73490).
void LevelEngine::CODE_28981C() {
}

// CODE_28981D ($28981D; line 73493).
void LevelEngine::CODE_28981D() {
    Lda(0x9C);
    if (!Z()) goto CODE_28985C;
    Lda(0x0520 + x);
    if (Z()) goto CODE_28985C;
    And(0x03);
    if (!Z()) goto CODE_289845;
    Ldy(0x07BE);
    IncM(0x0669 + x);
    Lda(0x0669 + x);
    CmpM(kDATA_21B991 + y);
    if (!C()) goto CODE_28983E;
    Lda(kDATA_21B993 + y);
    Sta(0x0669 + x);
CODE_28983E:
    Tay();
    Lda(kDATA_21B995 + y);
    Sta(0x0679 + x);
CODE_289845:
    Lda(0x02E1);
    if (N()) goto CODE_28985C;
    IncM(0x02E1);
    Lda(0x02E1);
    Cmp(0x0A);
    if (!C()) goto CODE_28985C;
    Stz(0x02E1);
    LdaImm(Def::Define_SMAS_Sound0063_Boomerang);
    Sta(Ram::Global_SoundCh3);
CODE_28985C:
    CODE_279BC4();
    Lda(0xC6 + x);
    Pha();
    Lda(0xC7 + x);
    Pha();
    CODE_289937();
    Pla();
    Sta(0xC7 + x);
    Pla();
    Sta(0xC6 + x);
    CODE_279DF9();
    Ldx(0x9B);
    Lda(0x0669 + x);
    Cmp(0x04);
    if (!C()) goto CODE_28988B;
    Cmp(0x0A);
    if (!C()) goto CODE_289897;
    Tay();
    Lda(0x01);
    Clc();
    Adc(0x04);
    Sta(0x01);
    Tya();
    if (!Z()) goto CODE_289897;
CODE_28988B:
    Cmp(0x03);
    if (!Z()) goto CODE_289891;
    LdaImm(0x00);
CODE_289891:
    Ldy(Ram::Global_CurrentWorld);
    AdcM(kDATA_21B9A7 + y);
CODE_289897:
    Asl();
    Sta(0x0F);
    Asl();
    AdcM(0x0F);
    Tax();
    CODE_2899DE();
    Phx();
    Ldx(0x9B);
    Lda(0xC6 + x);
    Sta(0xDC);
    Lda(0xC7 + x);
    Sta(0xDD);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0018);
    Sta(0xC6 + x);
    Sep(0x20);
    Plx();
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    Inx();
    Inx();
    Inx();
    CODE_2899DE();
    Ldx(0x9B);
    Lda(0x0669 + x);
    Cmp(0x0C);
    if (Z()) goto CODE_2898D3;
    Cmp(0x10);
    if (!Z()) goto CODE_2898EB;
CODE_2898D3:
    Rep(0x10);
    Ldy(0xDC);
    Lda(0x0807 + y);
    Ora(0x40);
    Sta(0x0807 + y);
    Sta(0x0813 + y);
    Sta(0x081F + y);
    Sta(0x082B + y);
    Sep(0x10);
    return;
CODE_2898EB:
    Cmp(0x04);
    if (!C()) { CODE_289934(); return; }
    Cmp(0x0A);
    if (C()) { CODE_289934(); return; }
    Rep(0x10);
    Ldy(0xDC);
    Lda(0x0801 + y);
    Clc();
    Adc(0x06);
    Sta(0x0801 + y);
    Sta(0x0809 + y);
    Clc();
    Adc(0x08);
    Sta(0x080D + y);
    Sta(0x0815 + y);
    Lda(0x0803 + y);
    And(0x3F);
    Sta(0x0803 + y);
    Sta(0x080F + y);
    Ora(0x40);
    Sta(0x080B + y);
    Sta(0x0817 + y);
    Lda(0x0520 + x);
    Cmp(0x60);
    if (C()) { CODE_289934(); return; }
    LdaImm(0x3E);
    Sta(0x0802 + y);
    Sta(0x080A + y);
    Sta(0x080E + y);
    Sta(0x0816 + y);
    CODE_289934();
}

// CODE_289934 ($289934; line 73630).
void LevelEngine::CODE_289934() {
    Sep(0x10);
}

// CODE_289937 ($289937; line 73634).
void LevelEngine::CODE_289937() {
    Lda(0x0669 + x);
    Cmp(0x04);
    if (C()) { CODE_289934(); return; }
    Ldy(Ram::Global_CurrentWorld);
    Lda(0x0669 + x);
    Clc();
    AdcM(kDATA_21BAC0 + y);
    Tay();
    Lda(0x71 + x);
    Pha();
    Clc();
    AdcM(kDATA_21BA84 + y);
    Sta(0x71 + x);
    Lda(0x56 + x);
    Pha();
    AdcM(kDATA_21BAB4 + y);
    Sta(0x56 + x);
    Lda(0x0679 + x);
    Asl();
    if (!N()) goto CODE_289965;
    Tya();
    Clc();
    Adc(0x0C);
    Tay();
CODE_289965:
    Lda(0x5F + x);
    Pha();
    Clc();
    AdcM(kDATA_21BA90 + y);
    Sta(0x5F + x);
    Lda(0x44 + x);
    Pha();
    AdcM(kDATA_21BAA8 + y);
    Sta(0x44 + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Main();
    CODE_279DF9();
    Lda(0x02);
    And(0xFE);
    Sta(0x02);
    Ldx(0x9B);
    LdyImm(0x02);
    Lda(0x0518 + x);
    if (Z()) goto CODE_289994;
    And(0x06);
    Tay();
CODE_289994:
    Sty(0x03);
    LdaImm(0x20);
    Sta(0xC6 + x);
    Stz(0xC7 + x);
    Ldy(0x0669 + x);
    Ldx(kDATA_21BA80 + y);
    CODE_279F91();
    Ldx(0x9B);
    Bit(0x02);
    if (V()) goto CODE_2899B8;
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0004);
    Sta(0xC6 + x);
    Sep(0x20);
CODE_2899B8:
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x0803 + y);
    Eor(0x40);
    Sta(0x0803 + y);
    Sta(0x080B + y);
    Sep(0x10);
    Pla();
    Sta(0x44 + x);
    Pla();
    Sta(0x5F + x);
    Pla();
    Sta(0x56 + x);
    Pla();
    Sta(0x71 + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Main();
}

// CODE_2899DE ($2899DE; line 73718).
void LevelEngine::CODE_2899DE() {
    Rep(0x10);
    Phx();
    Rep(0x20);
    Lda(0x9B);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Ldy(0xC6 + x);
    Plx();
    LsrM(0x04);
    if (!C()) goto CODE_2899F5;
    CODE_289AB3(); return;
CODE_2899F5:
    Lda(0x07);
    Asl();
    Sta(0x0F);
    Lda(0x00);
    if (C()) goto CODE_289A07;
    Sta(0x0801 + y);
    Clc();
    Adc(0x08);
    Sta(0x080D + y);
CODE_289A07:
    Bit(0x0F);
    if (N()) goto CODE_289A18;
    Php();
    Lda(0x00);
    Sta(0x0805 + y);
    Clc();
    Adc(0x08);
    Sta(0x0811 + y);
    Plp();
CODE_289A18:
    if (V()) goto CODE_289A25;
    Lda(0x00);
    Sta(0x0809 + y);
    Clc();
    Adc(0x08);
    Sta(0x0815 + y);
CODE_289A25:
    Lda(0x01);
    Sta(0x0800 + y);
    Sta(0x080C + y);
    Clc();
    Adc(0x08);
    Sta(0x0804 + y);
    Sta(0x0810 + y);
    Clc();
    Adc(0x08);
    Sta(0x0808 + y);
    Sta(0x0814 + y);
    Lda(kDATA_21B996 + x);
    Sta(0x0802 + y);
    Ina();
    Sta(0x080E + y);
    Lda(kDATA_21B996 + 1 + x);
    Sta(0x0806 + y);
    Ina();
    Sta(0x0812 + y);
    Lda(kDATA_21B996 + 2 + x);
    Sta(0x080A + y);
    Ina();
    Sta(0x0816 + y);
    Lda(0x02);
    OraM(0x03);
    Ora(0x20);
    Sta(0x0803 + y);
    Sta(0x0807 + y);
    Sta(0x080F + y);
    Sta(0x080B + y);
    Sta(0x0813 + y);
    Sta(0x0817 + y);
    Bit(0x02);
    if (!V()) goto CODE_289A95;
    Lda(0x0802 + y);
    Pha();
    Lda(0x080A + y);
    Sta(0x0802 + y);
    Pla();
    Sta(0x080A + y);
    Lda(0x080E + y);
    Pha();
    Lda(0x0816 + y);
    Sta(0x080E + y);
    Pla();
    Sta(0x0816 + y);
CODE_289A95:
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(0x0A20 + y);
    Sta(0x0A21 + y);
    Sta(0x0A22 + y);
    Sta(0x0A23 + y);
    Sta(0x0A24 + y);
    Sta(0x0A25 + y);
    Ply();
    CODE_289AB3();
}

// CODE_289AB3 ($289AB3; line 73822).
void LevelEngine::CODE_289AB3() {
    Sep(0x10);
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289AB6 ($289AB6; line 111563): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289AB6() {
    LdaImm(0x9E);
    Sta(Ram::Level_ScreenFlashTimer);
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABB();
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABB ($289ABB; line 111566): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABB() {
    IncM(0x07BE);
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABE();
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABE ($289ABE; line 111568): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABE() {
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABF ($289ABF; line 111571): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABF() {
    CODE_278A17();
    if (!Z()) { SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABE(); return; }
    LdaImm(0xC0);
    Sta(0x0518 + x);
    if (!Z()) { SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABB(); return; }
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ACC();
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ACC ($289ACC; line 111577): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ACC() {
    Lda(0x0518 + x);
    if (!Z()) goto CODE_289AE0;
    LdaImm(Def::LevelMusic_ThroneRoom);
    Sta(Ram::Global_MusicCh1);
    CODE_289B38();
    LdaImm(0xFF);
    Sta(0x0518 + x);
    if (!Z()) { SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABB(); return; }
CODE_289AE0:
    Cmp(0x80);
    if (C()) { SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABE(); return; }
    Asl();
    Asl();
    Rol();
    Rol();
    And(0x03);
    Tay();
    Lda(kDATA_21BAE5 + y);
    LdyImm(0x00);
    AndM(0x0518 + x);
    if (Z()) goto CODE_289AF7;
    LdyImm(0xEF);
CODE_289AF7:
    Sty(0x0216);
    Sty(0x0218);
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289AFE ($289AFE; line 111605): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289AFE() {
    Lda(0x0518 + x);
    Cmp(0x9A);
    if (C()) goto CODE_289B08;
    CODE_289EA7();
CODE_289B08:
    Lda(0x0518 + x);
    if (!Z()) { SMB3_NorSpr00E_KoopaKid_Status02_CODE_289B10(); return; }
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_289ABB();
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_289B10();
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289B10 ($289B10; line 111614): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289B10() {
    CODE_289B58();
    CODE_278A17();
}

// SMB3_NorSpr00E_KoopaKid_Status02_CODE_289B18 ($289B18; line 111619): part of sprite $0E (koopa kid)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr00E_KoopaKid_Status02_CODE_289B18() {
    CODE_289EA7();
    SMB3_NorSpr00E_KoopaKid_Status02_CODE_289B10();
    if (!Z()) { return; }
    Lda(Ram::Level_Player_YPosHi);
    if (N()) { return; }
    Cmp(0x02);
    if (!C()) { return; }
    Ldy(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x01);
    Sta(0x073D + y);
    Lsr();
    Sta(0x0713);
    IncM(0x0014);
}

// CODE_289B38 ($289B38; line 73832).
void LevelEngine::CODE_289B38() {
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    Tay();
    LdxImm(0x04);
CODE_289B3F:
    LdaImm(0x01);
    Sta(0x56 + x);
    Lda(kDATA_21BACF + y);
    Sta(0x71 + x);
    Lda(kDATA_21BAC7 + y);
    Sta(0x5F + x);
    LdaImm(0xFF);
    Sta(0x9E + x);
    Iny();
    Dex();
    if (!N()) goto CODE_289B3F;
    Ldx(0x9B);
}

// CODE_289B58 ($289B58; line 73854).
void LevelEngine::CODE_289B58() {
    Lda(Ram::Global_FrameCounter);
    Asl();
    Rol();
    Rol();
    Rol();
    And(0x03);
    Sta(0x00);
    Lda(0x0518 + x);
    Sta(0x01);
    LdxImm(0x04);
CODE_289B69:
    Stx(0x02);
    Txa();
    Clc();
    AdcM(0x055D);
    Asl();
    Tay();
    Rep(0x20);
    Lda(kDATA_21AF6E + y);
    Sta(0xC6 + x);
    Sep(0x20);
    CODE_289BB8();
    CODE_27A7D9();
    Ldx(0x02);
    Lda(kDATA_21BAD7 + x);
    Ldy(0x01);
    if (!Z()) goto CODE_289B8D;
    Sec();
    Ror();
CODE_289B8D:
    CmpM(0x9E + x);
    if (C()) goto CODE_289B95;
    Lda(0x9E + x);
    Sbc(0x00);
CODE_289B95:
    Sta(0x9E + x);
    Lda(0x56 + x);
    if (!N()) goto CODE_289BB0;
    Lda(0x71 + x);
    Cmp(0xF0);
    if (C()) goto CODE_289BB0;
    Ldy(0x00);
    Lda(kDATA_21BAC7 + y);
    Sta(0x5F + x);
    LdaImm(0x00);
    Sta(0x56 + x);
    LdaImm(0xC8);
    Sta(0x71 + x);
CODE_289BB0:
    IncM(0x00);
    Dex();
    if (!N()) goto CODE_289B69;
    Ldx(0x9B);
}

// CODE_289BB8 ($289BB8; line 73910).
void LevelEngine::CODE_289BB8() {
    Lda(0x56 + x);
    if (N()) goto CODE_289BC6;
    if (Z()) goto CODE_289BBF;
    return;
CODE_289BBF:
    Lda(0x71 + x);
    Cmp(0xF0);
    if (!C()) goto CODE_289BC6;
    return;
CODE_289BC6:
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x5F + x);
    Sta(0x0E);
    Lda(0x71 + x);
    Sta(0x0F);
    Rep(0x20);
    Lda(kDATA_21BADC + x);
    And(0x00FF);
    Tax();
    Sep(0x20);
CODE_289BDD:
    Lda(0x0F);
    Sta(0x0801 + y);
    Clc();
    Adc(0x08);
    Sta(0x0805 + y);
    LdaImm(0xD6);
    Sta(0x0802 + y);
    Ina();
    Sta(0x0806 + y);
    LdaImm(0x20);
    Sta(0x0803 + y);
    LdaImm(0x2C);
    Sta(0x0807 + y);
    Lda(0x0E);
    Sta(0x0800 + y);
    Sta(0x0804 + y);
    Clc();
    Adc(0x08);
    Sta(0x0E);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(0x0A20 + y);
    Sta(0x0A21 + y);
    Sta(0x0A22 + y);
    Sta(0x0A23 + y);
    Ply();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Iny();
    Dex();
    if (!N()) goto CODE_289BDD;
    LdaImm(0xD4);
    Sta(0x07FA + y);
    Ina();
    Sta(0x07FE + y);
    LdaImm(0x60);
    Sta(0x07FB + y);
    Ora(0x0C);
    Sta(0x07FF + y);
    Stz(0x03);
    Ldx(0x02);
    Ldy(0xC6 + x);
    LdaImm(0xD4);
    Sta(0x0802 + y);
    Ina();
    Sta(0x0806 + y);
    Sep(0x10);
}

// CODE_289C50 ($289C50; line 73995).
void LevelEngine::CODE_289C50() {
    CODE_27A7F0();
    CODE_27A7E5();
    CODE_278B93();
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x04);
    if (Z()) goto CODE_289C71;
    Cmp(0x06);
    if (Z()) goto CODE_289C71;
    IncM(0x9E + x);
    IncM(0x9E + x);
    CODE_2894B5();
    CODE_289CAD(); return;
CODE_289C71:
    Lda(0x9E + x);
    if (N()) goto CODE_289C7B;
    Cmp(0x78);
    if (C()) goto CODE_289C89;
    if (!C()) goto CODE_289C7F;
CODE_289C7B:
    SMB3_UnnecessaryInvertARt_Main();
CODE_289C7F:
    Lsr();
    Lsr();
    Lsr();
    Clc();
    Adc(0x01);
    AdcM(0x9E + x);
    Sta(0x9E + x);
CODE_289C89:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) { CODE_289CAD(); return; }
    Lda(0x9E + x);
    Cmp(0x20);
    if (!C()) goto CODE_289CA9;
    LdaImm(Def::Define_SMAS_Sound0063_BulletShoot);
    Sta(Ram::Global_SoundCh3);
    Ldy(0x4D + x);
    Lda(kDATA_21BAE9 + y);
    Sta(Ram::Level_ShakeLayer1Timer);
    Ldy(0xA6);
    if (!Z()) goto CODE_289CA9;
    Sta(0x0689 + x);
CODE_289CA9:
    CODE_278B67();
    CODE_289CAD();
}

// CODE_289CAD ($289CAD; line 74043).
void LevelEngine::CODE_289CAD() {
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_289CB5;
    Sta(0x9E + x);
CODE_289CB5:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) { return; }
    CODE_279906();
    CODE_27990E();
}

// CODE_289CC4 ($289CC4; line 74057).
void LevelEngine::CODE_289CC4() {
    CODE_289D49();
    CODE_27A317();
    CODE_28964E();
    Lda(0x9C);
    OraM(0x0520 + x);
    if (!Z()) { return; }
    Lda(0x8C + x);
    if (!N()) goto CODE_289CDD;
    SMB3_UnnecessaryInvertARt_Main();
CODE_289CDD:
    Lsr();
    Lsr();
    Lsr();
    And(0x07);
    Tay();
    Lda(kDATA_21BAF4 + y);
    Clc();
    AdcM(0x1021 + x);
    Sta(0x1021 + x);
    if (!C()) goto CODE_289CF5;
    IncM(0x0771 + x);
    IncM(0x0669 + x);
CODE_289CF5:
    Lda(0x0669 + x);
    And(0x01);
    Sta(0x0669 + x);
    Lda(Ram::Global_FrameCounter);
    And(0x7F);
    if (!Z()) goto CODE_289D0D;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21BAF2 + y);
    Sta(0x0679 + x);
CODE_289D0D:
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (C()) goto CODE_289D27;
    DecM(0x1FD2 + x);
    if (!Z()) goto CODE_289D27;
    IncM(0x0776 + x);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x3F);
    Ora(0x80);
    Sta(0x1FD2 + x);
    CODE_289E2A();
CODE_289D27:
    Lda(0x0776 + x);
    And(0x01);
    Tay();
    Lda(kDATA_21BAEC + y);
    CmpM(0x5F + x);
    LdyImm(0x00);
    if (C()) goto CODE_289D37;
    Iny();
CODE_289D37:
    Lda(0x8C + x);
    CmpM(kDATA_21BAEE + y);
    if (Z()) goto CODE_289D44;
    Clc();
    AdcM(kDATA_21BAF0 + y);
    Sta(0x8C + x);
CODE_289D44:
    CODE_27A7F0();
}

// CODE_289D49 ($289D49; line 74123).
void LevelEngine::CODE_289D49() {
    LdyImm(0x00);
    Lda(0x0669 + x);
    Cmp(0x02);
    if (C()) goto CODE_289D53;
    Tay();
CODE_289D53:
    Sty(0x00);
    Lda(0x71 + x);
    Pha();
    Sec();
    SbcM(0x00);
    Sta(0x71 + x);
    Lda(0x56 + x);
    Pha();
    Sbc(0x00);
    Sta(0x56 + x);
    CODE_28981D();
    Pla();
    Sta(0x56 + x);
    Pla();
    Sta(0x71 + x);
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Lda(0x8C + x);
    Asl();
    Lda(0x0771 + x);
    if (!C()) goto CODE_289D7B;
    Eor(0x03);
CODE_289D7B:
    And(0x03);
    Tay();
    Lda(kDATA_21BAFC + y);
    Sta(0x0832);
    Ina();
    Sta(0x083A);
    Lda(kDATA_21BB00 + y);
    Sta(0x0836);
    Ina();
    Sta(0x083E);
    Lda(kDATA_21BB04 + y);
    Sta(0x0833);
    Sta(0x0837);
    Sta(0x083B);
    Sta(0x083F);
    And(0x80);
    if (Z()) goto CODE_289DC1;
    Lda(0x0832);
    Pha();
    Lda(0x083A);
    Sta(0x0832);
    Pla();
    Sta(0x083A);
    Lda(0x0836);
    Pha();
    Lda(0x083E);
    Sta(0x0836);
    Pla();
    Sta(0x083E);
CODE_289DC1:
    LdaImm(0x04);
    Ldy(0x0520 + x);
    if (!Z()) goto CODE_289DD3;
    Lda(0x0679 + x);
    Asl();
    Asl();
    LdaImm(0x00);
    if (C()) goto CODE_289DD3;
    LdaImm(0x08);
CODE_289DD3:
    Clc();
    AdcM(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x0830);
    Sta(0x0838);
    Sta(0x01);
    Clc();
    Adc(0x08);
    Sta(0x0834);
    Sta(0x083C);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Clc();
    Adc(0x20);
    Sta(0x0831);
    Sta(0x0835);
    Clc();
    Adc(0x08);
    Sta(0x0839);
    Sta(0x083D);
    LdaImm(0x00);
    Sta(0x0A2C);
    Sta(0x0A2D);
    Sta(0x0A2E);
    Sta(0x0A2F);
    Lda(Ram::Level_Player_OnScreenXPos);
    SbcM(0x01);
    Clc();
    Adc(0x0C);
    Cmp(0x18);
    if (C()) { return; }
    Lda(Ram::Level_Player_OnScreenYPos);
    SbcM(0x0831);
    Clc();
    Adc(0x20);
    Cmp(0x20);
    if (C()) { return; }
    Lda(0x0583);
    if (!Z()) { return; }
    CODE_27A4C7();
}

// CODE_289E2A ($289E2A; line 74235).
void LevelEngine::CODE_289E2A() {
    LdyImm(0x02);
CODE_289E2C:
    Lda(Ram::Level_NorSpr_CurrentStatus + y);
    if (Z()) goto CODE_289E35;
    Dey();
    if (!N()) goto CODE_289E2C;
    return;
CODE_289E35:
    Tya();
    Tax();
    CODE_279C97();
    Ldx(0x9B);
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    LdaImm(Def::SpriteID_NorSpr075_BossProjectile);
    Sta(Ram::Level_NorSpr_SpriteID + y);
    Lda(0x71 + x);
    Clc();
    Adc(0x20);
    Sta(0x0071 + y);
    Lda(0x56 + x);
    Adc(0x00);
    Sta(0x0056 + y);
    Lda(0x5F + x);
    Clc();
    Adc(0x04);
    Sta(0x005F + y);
    Lda(0x44 + x);
    Adc(0x00);
    Sta(0x0044 + y);
    Lda(0x0776 + x);
    And(0x01);
    Tax();
    Lda(kDATA_21BB08 + x);
    Sta(0x008C + y);
    LdaImm(0x04);
    Sta(0x1FE9 + y);
    Ldx(0x9B);
}

// CODE_289E79 ($289E79; line 74279).
void LevelEngine::CODE_289E79() {
    CODE_289E2A();
    if (N()) { return; }
    LdaImm(0x01);
    Sta(0x0068 + y);
    Lda(0x71 + x);
    Sta(0x0071 + y);
    Lda(0x56 + x);
    Sta(0x0056 + y);
    LdaImm(0xF0);
    Sta(0x009E + y);
    Sty(0x00);
    LdyImm(0x00);
    Lda(0x0679 + x);
    And(0x40);
    if (!Z()) goto CODE_289E9E;
    Iny();
CODE_289E9E:
    Lda(kDATA_21BB0A + y);
    Ldy(0x00);
    Sta(0x008C + y);
}

// CODE_289EA7 ($289EA7; line 74305).
void LevelEngine::CODE_289EA7() {
    Lda(Ram::Global_FrameCounter);
    BitImm(0x03);
    if (!Z()) goto CODE_289EC9;
    IncM(Ram::Global_FixedColorData2Mirror);
    IncM(Ram::Global_FixedColorData3Mirror);
    Lda(Ram::Global_FixedColorData2Mirror);
    Cmp(0x58);
    if (!Z()) goto CODE_289EBD;
    DecM(Ram::Global_FixedColorData2Mirror);
CODE_289EBD:
    Lda(Ram::Global_FixedColorData3Mirror);
    Cmp(0xA0);
    if (!Z()) goto CODE_289EC7;
    DecM(Ram::Global_FixedColorData3Mirror);
CODE_289EC7:
    Lda(Ram::Global_FrameCounter);
CODE_289EC9:
    BitImm(0x07);
    if (Z()) goto CODE_289ECE;
    return;
CODE_289ECE:
    IncM(Ram::Global_FixedColorData1Mirror);
    Lda(Ram::Global_FixedColorData1Mirror);
    Cmp(0x2E);
    if (!Z()) { return; }
    DecM(Ram::Global_FixedColorData1Mirror);
}

// CODE_28B257 ($28B257; line 74343).
void LevelEngine::CODE_28B257() {
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (Z()) { return; }
    Clc();
    Lda(0x9C);
    if (Z()) { return; }
    Sec();
}

// SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B3A6 ($28B3A6; line 114080): part of sprite $40 (buster beetle)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B3A6() {
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279DF9();
    Lda(0x02);
    if (!N()) goto CODE_28B3C1;
    Ldx(0x9B);
    Lda(Ram::NorSpr040_BusterBeetle_HeldBlockPositionIndex + x);
    Tax();
    Lda(0x00);
    Clc();
    AdcM(kDATA_21BC20 + x);
    Sta(0x00);
    Ldx(0x05);
CODE_28B3C1:
    CODE_279F91();
    Ldx(0x9B);
    Lda(Ram::NorSpr040_BusterBeetle_HoldingBlockFlag + x);
    if (!Z()) goto CODE_28B3CE;
    SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B45C(); return;
CODE_28B3CE:
    Pha();
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Ldy(Ram::NorSpr040_BusterBeetle_HeldBlockPositionIndex + x);
    Bit(0x02);
    if (N()) goto CODE_28B3DB;
    Clc();
    AdcM(kDATA_21BC20 + y);
CODE_28B3DB:
    Sta(0x00);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0xD8);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0xD9);
    Lda(kDATA_21BC08 + y);
    Bit(0x02);
    if (V()) goto CODE_28B3F0;
    SMB3_UnnecessaryInvertARt_Main();
CODE_28B3F0:
    Rep(0x20);
    And(0x00FF);
    Cmp(0x0080);
    if (!C()) goto CODE_28B3FD;
    Ora(0xFF00);
CODE_28B3FD:
    Clc();
    AdcM(0xD8);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Clc();
    Adc(0x0008);
    Sta(0xDA);
    Sep(0x20);
    Lda(0xD8);
    Sta(0x01);
    Stz(0x07);
    Lda(0xD9);
    And(0x01);
    Asl();
    Sta(0xD9);
    Lda(0xDB);
    And(0x01);
    OraM(0xD9);
    Ror();
    Ror();
    Ror();
    Tsb(0x07);
    CODE_27AA8E();
    Asl();
    Sta(0x03);
    Pla();
    Tay();
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    Phx();
    LdxImm(0xBE);
    CODE_279F91();
    Plx();
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x0803 + y);
    And(0xBF);
    Sta(0x0803 + y);
    Sta(0x080B + y);
    Ora(0x40);
    Sta(0x0807 + y);
    Sta(0x080F + y);
    Sep(0x10);
    SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B45C();
}

// SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B45C ($28B45C; line 114173): part of sprite $40 (buster beetle)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr040_BusterBeetle_Status02_CODE_28B45C() {
}

// SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main ($28B470; line 74384): sprite $34 (toad house toad)'s stepped-on handler.
void LevelEngine::SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main() {
}

// SMB3_NorSpr035_ToadHouseChestItem_Status01_Main ($28B470; line 74385): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr035_ToadHouseChestItem_Status01_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr035_ToadHouseChestItem_SteppedOnRt_Main ($28B470; line 74386): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr035_ToadHouseChestItem_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr036_LeftFlyingWoodPlatformThatFalls_SteppedOnRt_Main ($28B470; line 74387): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr036_LeftFlyingWoodPlatformThatFalls_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_SteppedOnRt_Main ($28B470; line 74388): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr03C_LineGuidedWoodPlatform_SteppedOnRt_Main ($28B470; line 74391): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr03C_LineGuidedWoodPlatform_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr041_EndOfLevelCard_Status01_Main ($28B470; line 74395): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status01_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr044_FallingWoodPlatform_SteppedOnRt_Main ($28B470; line 74396): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr044_FallingWoodPlatform_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr04B_BoomBoom_SteppedOnRt_Main ($28B470; line 74405): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr04B_BoomBoom_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr052_MiniChest_SteppedOnRt_Main ($28B470; line 74417): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr052_MiniChest_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr05A_SingleClockwiseRotoDisc_SteppedOnRt_Main ($28B470; line 74426): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr05A_SingleClockwiseRotoDisc_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_SteppedOnRt_Main ($28B470; line 74427): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr05B_SingleCounterclockwiseRotoDisc_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr09E_Podoboo_SteppedOnRt_Main ($28B470; line 74465): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr09E_Podoboo_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr0A0_GreenClassicPiranhaPlant_SteppedOnRt_Main ($28B470; line 74467): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr0A0_GreenClassicPiranhaPlant_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_SteppedOnRt_Main ($28B470; line 74470): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr0A3_UpsideDownRedClassicPiranhaPlant_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr0A4_GreenVenusFireTrap_SteppedOnRt_Main ($28B470; line 74471): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr0A4_GreenVenusFireTrap_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr0A6_RedVenusFireTrap_SteppedOnRt_Main ($28B470; line 74473): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr0A6_RedVenusFireTrap_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr0AA_AirshipPropeller_SteppedOnRt_Main ($28B470; line 74479): the same code as SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main.
void LevelEngine::SMB3_NorSpr0AA_AirshipPropeller_SteppedOnRt_Main() { SMB3_NorSpr034_ToadHouseToad_SteppedOnRt_Main(); }

// SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B625 ($28B625; line 112945): part of sprite $XX (hot foot)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr0XX_HotFoot_Status02_CODE_28B625() {
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) { return; }
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    Ldy(0x0418);
    Lda(kDATA_21B4C1 + y);
    Clc();
    AdcM(0x0669 + x);
    Tay();
    Rep(0x10);
    Lda(kDATA_21B5A2 + y);
    Ldy(0xC6 + x);
    Sta(0x0802 + y);
    Ina();
    Sta(0x0806 + y);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x0801 + y);
    Clc();
    Adc(0x08);
    Sta(0x0805 + y);
    Lda(0x1FE9 + x);
    Asl();
    OraM(0x0679 + x);
    Ora(0x20);
    Sta(0x0803 + y);
    Sta(0x0807 + y);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x0800 + y);
    Sta(0x0804 + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    Rol();
    Rol();
    And(0x01);
    Sta(0x0A20 + y);
    Sta(0x0A21 + y);
    Ply();
    Sep(0x10);
}

// CODE_28B88F ($28B88F; line 74693).
void LevelEngine::CODE_28B88F() {
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_28B891();
}

// CODE_28B891 ($28B891; line 74701).
void LevelEngine::CODE_28B891() {
    Lda(Ram::Level_NorSpr_YPosLo + x);
    if (!Z()) goto CODE_28B897;
    DecM(Ram::Level_NorSpr_YPosHi + x);
CODE_28B897:
    DecM(Ram::Level_NorSpr_YPosLo + x);
    CODE_28B899();
}

// CODE_28B899 ($28B899; line 74707).
void LevelEngine::CODE_28B899() {
}

// SMB3_NorSpr036_LeftFlyingWoodPlatformThatFalls_Status01_Main ($28B89E; line 74716): sprite $36 (left flying wood platform that falls)'s init (status 1).
void LevelEngine::SMB3_NorSpr036_LeftFlyingWoodPlatformThatFalls_Status01_Main() {
    LdaImm(0xF8);
    if (!Z()) { CODE_28B88F(); return; }
    SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status01_Main();
}

// SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status01_Main ($28B8A2; line 74721): sprite $37 (fized horizontal movement wood platform)'s init (status 1).
void LevelEngine::SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status01_Main() {
    IncM(0x4D + x);
    if (!Z()) { CODE_28B891(); return; }
    CODE_28B960();
    Lda(0x9C);
    if (!Z()) { CODE_28B899(); return; }
    CODE_27A7F0();
    CODE_27A317();
}

// SMB3_NorSpr038_FizedVerticalMovementWoodPlatform_Status01 ($28B8A2; line 74722): the same code as SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status01_Main.
void LevelEngine::SMB3_NorSpr038_FizedVerticalMovementWoodPlatform_Status01() { SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status01_Main(); }

// CODE_28B8C0 ($28B8C0; line 74749).
void LevelEngine::CODE_28B8C0() {
    Lda(0x71 + x);
    Sec();
    Sbc(0x1F);
    Sta(0x70);
    Lda(0x56 + x);
    Sbc(0x00);
    Sta(0x55);
    LdyImm(0x00);
    Sty(0xA6);
    Lda(0x074D);
    if (!N()) goto CODE_28B8D7;
    Dey();
CODE_28B8D7:
    Clc();
    AdcM(0x5E);
    Sta(0x5E);
    Tya();
    AdcM(0x43);
    Sta(0x43);
}

// CODE_28B905 ($28B905; line 74800).
void LevelEngine::CODE_28B905() {
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_28B911;
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28B911:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_28B91F;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_28B91F;
    CODE_279906();
CODE_28B91F:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) { return; }
    CODE_278B67();
}

// SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status02_Main ($28B92A; line 74826): sprite $37 (fized horizontal movement wood platform)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status02_Main() {
    Lda(0x9C);
    if (!Z()) { CODE_28B960(); return; }
    CODE_28B93A();
    CODE_27A7F0();
    CODE_28C8C5();
}

// CODE_28B93A ($28B93A; line 74837).
void LevelEngine::CODE_28B93A() {
    Lda(0x0518 + x);
    if (!Z()) { CODE_28B960(); return; }
    Lda(0x0565);
    Lsr();
    if (C()) { CODE_28B960(); return; }
    Ldy(0x68 + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    AdcM(kDATA_21BCBE + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CmpM(kDATA_21BCBC + y);
    if (!Z()) { CODE_28B960(); return; }
    Tya();
    Eor(0x01);
    Sta(0x68 + x);
    Ldy(0x4D + x);
    Lda(kDATA_21BCC0 + y);
    Sta(0x0518 + x);
    CODE_28B960();
}

// CODE_28B960 ($28B960; line 74855).
void LevelEngine::CODE_28B960() {
    CODE_279BC4();
    CODE_28C308();
}

// SMB3_NorSpr036_LeftFlyingWoodPlatformThatFalls_Status02_Main ($28B9F1; line 74888): sprite $36 (left flying wood platform that falls)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr036_LeftFlyingWoodPlatformThatFalls_Status02_Main() {
    CODE_28B960();
    Lda(0x9C);
    if (!Z()) { return; }
    CODE_27A7D9();
    CODE_27A7F0();
    CODE_28C8C5();
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (!Z()) goto CODE_28BA0C;
    if (!C()) { return; }
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28BA0C:
    IncM(Ram::Level_NorSpr_YSpeed + x);
}

// SMB3_NorSpr03C_LineGuidedWoodPlatform_Status01_Main ($28BA0F; line 74908): sprite $3C (line guided wood platform)'s init (status 1).
void LevelEngine::SMB3_NorSpr03C_LineGuidedWoodPlatform_Status01_Main() {
    IncM(0x4D + x);
    SMB3_NorSpr044_FallingWoodPlatform_Status01_Main();
}

// SMB3_NorSpr044_FallingWoodPlatform_Status01_Main ($28BA11; line 74914): sprite $44 (falling wood platform)'s init (status 1).
void LevelEngine::SMB3_NorSpr044_FallingWoodPlatform_Status01_Main() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Ora(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Ora(0x06);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    CODE_28BA1D();
}

// CODE_28BA1D ($28BA1D; line 74921).
void LevelEngine::CODE_28BA1D() {
}

// SMB3_NorSpr03C_LineGuidedWoodPlatform_Status02_Main ($28BA1E; line 74929): sprite $3C (line guided wood platform)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr03C_LineGuidedWoodPlatform_Status02_Main() {
    CODE_28B960();
    Lda(0x9C);
    if (!Z()) { CODE_28BA1D(); return; }
    Lda(0x4D + x);
    if (Z()) { CODE_28BA2F(); return; }
    Lsr();
    if (Z()) { CODE_28BA32(); return; }
    IncM(Ram::Level_NorSpr_YSpeed + x);
    CODE_28BA2F();
}

// SMB3_NorSpr044_FallingWoodPlatform_Status02_Main ($28BA1E; line 74931): the same code as SMB3_NorSpr03C_LineGuidedWoodPlatform_Status02_Main.
void LevelEngine::SMB3_NorSpr044_FallingWoodPlatform_Status02_Main() { SMB3_NorSpr03C_LineGuidedWoodPlatform_Status02_Main(); }

// CODE_28BA2F ($28BA2F; line 74941).
void LevelEngine::CODE_28BA2F() {
    CODE_28BAB2(); return;
}

// CODE_28BA32 ($28BA32; line 74944).
void LevelEngine::CODE_28BA32() {
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (Z()) goto CODE_28BA40;
    Lda(Ram::Level_NorSpr_YPosLo + x);
    And(0x0F);
    Cmp(0x06);
    if (!Z()) { CODE_28BAB2(); return; }
    if (Z()) goto CODE_28BA48;
CODE_28BA40:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    And(0x0F);
    Cmp(0x08);
    if (!Z()) { CODE_28BAB2(); return; }
CODE_28BA48:
    LdaImm(0x03);
    Sta(0x0C);
    Ldy(0x0418);
    Lda(kDATA_21BB30 + y);
    And(0xF0);
    Lsr();
    Tay();
CODE_28BA56:
    Sty(0x0D);
    CODE_278E13();
    Ldy(0x0C);
    Sta(0x0008 + y);
    Ldy(0x0D);
    Iny();
    Iny();
    DecM(0x0C);
    if (!N()) goto CODE_28BA56;
    LdaImm(0x0C);
    Sta(0x0C);
    Lda(0x68 + x);
    Sta(0x0D);
CODE_28BA71:
    Ldy(0x0C);
    Lda(kDATA_21BCC8 + y);
    Clc();
    AdcM(0x0D);
    And(0x0F);
    Tay();
    Ldx(kDATA_21BCD5 + y);
    Lda(0x08 + x);
    CmpM(kDATA_21BCE5 + y);
    if (Z()) goto CODE_28BAA3;
    CmpM(kDATA_21BCF5 + y);
    if (Z()) goto CODE_28BAA3;
    CpyM(0x0D);
    if (!Z()) goto CODE_28BA99;
    Cmp(0xD0);
    if (!Z()) goto CODE_28BA99;
    Tya();
    Eor(0x08);
    Tay();
    if (!N()) goto CODE_28BAA3;
CODE_28BA99:
    DecM(0x0C);
    if (!N()) goto CODE_28BA71;
    Ldx(0x9B);
    IncM(0x4D + x);
    LdyImm(0x10);
CODE_28BAA3:
    Ldx(0x9B);
    Tya();
    Sta(0x68 + x);
    Lda(kDATA_21BD16 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(kDATA_21BD05 + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_28BAB2();
}

// CODE_28BAB2 ($28BAB2; line 75015).
void LevelEngine::CODE_28BAB2() {
    CODE_27A7D9();
    CODE_27A7F0();
    CODE_28C8C5();
    if (!C()) { return; }
    Lda(0x4D + x);
    Ora(0x01);
    Sta(0x4D + x);
}

// SMB3_NorSpr03F_DryBones_Status01_Main ($28BAC6; line 75031): sprite $3F (dry bones)'s init (status 1).
void LevelEngine::SMB3_NorSpr03F_DryBones_Status01_Main() {
    Ldy(0x0025);
    Lda(kDATA_21BD27 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(kDATA_21BD29 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr029_Spike_Status02_CODE_28BB64 ($28BB64; line 112164): part of sprite $29 (spike)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr029_Spike_Status02_CODE_28BB64() {
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279DF9();
    Lda(0x02);
    if (!N()) goto CODE_28BB7F;
    Ldx(0x9B);
    Lda(Ram::NorSpr029_Spike_HeldSpikeBallPositionIndex + x);
    Tax();
    Lda(0x00);
    Clc();
    AdcM(kDATA_21BD58 + x);
    Sta(0x00);
    Ldx(0x05);
CODE_28BB7F:
    CODE_279F91();
    Ldx(0x9B);
    Ldy(Ram::NorSpr029_Spike_HeldSpikeBallPositionIndex + x);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Bit(0x02);
    if (N()) goto CODE_28BB91;
    Clc();
    AdcM(kDATA_21BD58 + y);
CODE_28BB91:
    Sta(0x00);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(0xD9);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0xD8);
    Lda(kDATA_21BD3A + y);
    Bit(0x02);
    if (!V()) goto CODE_28BBA6;
    SMB3_UnnecessaryInvertARt_Main();
CODE_28BBA6:
    Stz(0x07);
    Rep(0x20);
    And(0x00FF);
    Cmp(0x0080);
    if (!C()) goto CODE_28BBB5;
    Ora(0xFF00);
CODE_28BBB5:
    Clc();
    AdcM(0xD8);
    Sec();
    SbcM(0x0210);
    Sta(0xD8);
    Clc();
    Adc(0x0008);
    Sta(0xDA);
    Sep(0x20);
    Lda(0xD8);
    Sta(0x01);
    Lda(0xD9);
    And(0x01);
    Asl();
    Sta(0xD9);
    Lda(0xDB);
    And(0x01);
    OraM(0xD9);
    Ror();
    Ror();
    Ror();
    Tsb(0x07);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    LdxImm(0x6E);
    CODE_279F91();
    Ldx(0x9B);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x0803 + y);
    And(0x80);
    Ora(0x2A);
    Sta(0x0803 + y);
    Sta(0x080B + y);
    Ora(0x40);
    Sta(0x0807 + y);
    Sta(0x080F + y);
    Sep(0x10);
}

// CODE_28BD52 ($28BD52; line 75200).
void LevelEngine::CODE_28BD52() {
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279DF9();
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr046_BlowingPiranhaPlant);
    if (Z()) goto CODE_28BD6A;
    Lda(0x00);
    Clc();
    Adc(0x06);
    Sta(0x00);
CODE_28BD6A:
    Ldx(0x05);
    Lda(0x02);
    if (!N()) goto CODE_28BD73;
    CODE_28BEC6();
CODE_28BD73:
    CODE_279F91();
    Ldx(0x9B);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    LsrM(0x04);
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    Ldx(0x05);
    Lda(0x02);
    if (N()) goto CODE_28BD97;
    CODE_28BEC6();
CODE_28BD97:
    CODE_279F91();
    Ldx(0x9B);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x02);
    if (!N()) goto CODE_28BDAF;
    Rep(0x20);
    Tya();
    Clc();
    Adc(0x0010);
    Tay();
    Sep(0x20);
CODE_28BDAF:
    Lda(0x02);
    And(0xB8);
    Ora(0x02);
    Sta(0x07F3 + y);
    Sta(0x07FB + y);
    Ora(0x40);
    Sta(0x07F7 + y);
    Sta(0x07FF + y);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr046_BlowingPiranhaPlant);
    if (!Z()) goto CODE_28BDDD;
    Lda(0x0803 + y);
    And(0xBF);
    Sta(0x0803 + y);
    Sta(0x080B + y);
    Ora(0x40);
    Sta(0x0807 + y);
    Sta(0x080F + y);
CODE_28BDDD:
    Sep(0x10);
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (!Z()) goto CODE_28BDE9;
    CODE_28C058(); return;
CODE_28BDE9:
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Pha();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Sec();
    SbcM(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YOffsetOfSpikeBall + x);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Lda(0x0565);
    And(0x06);
    Tay();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Xba();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Rep(0x20);
    Clc();
    AdcM(kDATA_21BD8E + y);
    Sep(0x20);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Xba();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    LdyImm(0x00);
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Entry2();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279DF9();
    Ldx(0x9B);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    LdxImm(0x6E);
    CODE_279F91();
    Ldx(0x9B);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x0565);
    Lsr();
    Lsr();
    Lsr();
    Ror();
    And(0x80);
    Ora(0x2A);
    Sta(0x0803 + y);
    Sta(0x080B + y);
    Eor(0xC0);
    Sta(0x0807 + y);
    Sta(0x080F + y);
    And(0x80);
    if (Z()) goto CODE_28BE6B;
    Lda(0x0806 + y);
    Pha();
    Lda(0x080E + y);
    Sta(0x0806 + y);
    Pla();
    Sta(0x080E + y);
CODE_28BE6B:
    Lda(0x0803 + y);
    And(0x80);
    if (Z()) goto CODE_28BE80;
    Lda(0x0802 + y);
    Pha();
    Lda(0x080A + y);
    Sta(0x0802 + y);
    Pla();
    Sta(0x080A + y);
CODE_28BE80:
    Sep(0x10);
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (Z()) goto CODE_28BEAF;
    Lda(0x9C);
    if (!Z()) goto CODE_28BEAF;
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) goto CODE_28BEAF;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Pha();
    LdaImm(Def::SpriteID_NorSpr042_3SpotHoppingRedCheepCheep);
    Sta(Ram::Level_NorSpr_SpriteID + x);
    CODE_27A313();
    if (!C()) goto CODE_28BEAB;
    Lda(Ram::Level_Player_StarPowerTimer);
    if (!Z()) goto CODE_28BEAB;
    CODE_27A49D();
CODE_28BEAB:
    Pla();
    Sta(Ram::Level_NorSpr_SpriteID + x);
CODE_28BEAF:
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Main();
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    CODE_28C058(); return;
}

// CODE_28BEC6 ($28BEC6; line 75381).
void LevelEngine::CODE_28BEC6() {
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    LdxImm(0x82);
    Cmp(Def::SpriteID_NorSpr02A_Ptooie);
    if (Z()) { return; }
    LdxImm(0x84);
}

// CODE_28BFD9 ($28BFD9; line 75423).
void LevelEngine::CODE_28BFD9() {
    CODE_279DF9();
    Lda(0x02);
    if (!N()) goto CODE_28BFF0;
    Ldx(0x9B);
    Lda(0x68 + x);
    Tax();
    Lda(0x00);
    Clc();
    AdcM(kDATA_21BD96 + x);
    Sta(0x00);
    Ldx(0x05);
CODE_28BFF0:
    CODE_279F91();
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Bit(0x02);
    if (N()) goto CODE_28C002;
    Ldy(0x68 + x);
    Clc();
    AdcM(kDATA_21BD96 + y);
CODE_28C002:
    Sta(0x00);
    Bit(0x02);
    if (V()) goto CODE_28C013;
    Lda(0x01);
    Clc();
    Adc(0x01);
    Sta(0x01);
    if (!C()) goto CODE_28C013;
    AslM(0x07);
CODE_28C013:
    LdaImm(0x02);
    Sta(0x03);
    Lda(0x02);
    And(0xFE);
    Sta(0x02);
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0010);
    Sta(0xC6 + x);
    Sep(0x20);
    LdxImm(0x70);
    CODE_279F91();
    Ldx(0x9B);
    Rep(0x10);
    Ldy(0xC6 + x);
    Lda(0x0803 + y);
    And(0xBF);
    Sta(0x0803 + y);
    Sta(0x080B + y);
    Ora(0x40);
    Sta(0x0807 + y);
    Sta(0x080F + y);
    Lda(0x0804 + y);
    Sec();
    Sbc(0x01);
    Sta(0x0804 + y);
    Sta(0x080C + y);
    Sep(0x10);
    Ldx(0x9B);
    CODE_28C058();
}

// CODE_28C058 ($28C058; line 75485).
void LevelEngine::CODE_28C058() {
}

// SMB3_NorSpr034_ToadHouseToad_Status01_Main ($28C0DB; line 113153): sprite $34 (toad house toad)'s init (status 1).
void LevelEngine::SMB3_NorSpr034_ToadHouseToad_Status01_Main() {
    Ldy(Ram::Level_NorSpr_YPosHi + x);
    if (Z()) goto CODE_28C0E5;
    Lda(Ram::Overworld_OWSprIDBeingEntered);
    if (Z()) goto CODE_28C0E5;
    Iny();
CODE_28C0E5:
    Sty(Ram::NorSpr034_ToadHouseToad_MessageToDisplay + x);
    LdaImm(0x01);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    Sta(Ram::Level_FreezeTimeLimitFlag);
    LdaImm(0x76);
    Sta(Ram::Level_Player_FreezePlayerTimer);
    Stz(0xA8);
    Stz(Ram::Level_Player_BehindLayer1Timer);
    Stz(0x02D4);
    LdaImm(0x50);
    Sta(0x070B);
    LdaImm(0xC7);
    Sta(0x070C);
    LdaImm(0x10);
    Sta(0x0208);
    LdaImm(0x07);
    Sta(0x0209);
}

// SMB3_NorSpr034_ToadHouseToad_Status02_Main ($28C110; line 113191): sprite $34 (toad house toad)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr034_ToadHouseToad_Status02_Main() {
    CODE_27A7AE();
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    SMB3_NorSpr034_ToadHouseToad_Status02_CODE_28C122();
    CODE_279F52();
    SMB3_NorSpr034_ToadHouseToad_Status02_CODE_28C122();
}

// SMB3_NorSpr034_ToadHouseToad_Status02_CODE_28C122 ($28C122; line 113199): part of sprite $34 (toad house toad)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr034_ToadHouseToad_Status02_CODE_28C122() {
    Lda(Ram::NorSpr034_ToadHouseToad_CurrentState + x);
    switch (ExecutePtrAbsolute(kDATA_28C128)) {
    case 0x00: SMB3_NorSpr034_ToadHouseToad_Status02_State00_DrawTextBox(); return;
    case 0x01: SMB3_NorSpr034_ToadHouseToad_Status02_State01_WriteMessage(); return;
    case 0x02: SMB3_NorSpr034_ToadHouseToad_Status02_State02_DoNothing(); return;
    default: DispatchOverrun("DATA_28C128", a);
    }
}

// SMB3_NorSpr034_ToadHouseToad_Status02_State00_DrawTextBox ($28C12E; line 113208): sprite $34 (toad house toad)'s main routine (status 2), state 0 (draw text box).
void LevelEngine::SMB3_NorSpr034_ToadHouseToad_Status02_State00_DrawTextBox() {
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x070B);
    Sta(0x1602 + x);
    Lda(0x070C);
    Sta(0x1603 + x);
    Clc();
    Adc(0x20);
    Sta(0x070C);
    if (!C()) goto CODE_28C148;
    IncM(0x070B);
CODE_28C148:
    LdaImm(0x23);
    Stz(0x1604 + x);
    Sta(0x1605 + x);
    Ina();
    Sta(0x00);
    Ldy(0x02D4);
    Lda(kSMB3_ToadHouseToadTextBoxWindowRowIndex + y);
    Tay();
CODE_28C15A:
    Rep(0x20);
    Lda(kSMB3_ToadHouseTextBoxStripeImage + y);
    Sta(0x1606 + x);
    Sep(0x20);
    Iny();
    Iny();
    Inx();
    Inx();
    DecM(0x00);
    DecM(0x00);
    if (!Z()) goto CODE_28C15A;
    LdaImm(0xFF);
    Sta(0x1606 + x);
    Txa();
    Clc();
    Adc(0x04);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    Ldx(0x9B);
    IncM(0x02D4);
    Lda(0x02D4);
    Cmp(0x07);  // #SMB3_ToadHouseToadTextBoxWindowRowIndex_End-SMB3_ToadHouseToadTextBoxWindowRowIndex
    if (!C()) { return; }
    Ldy(Ram::NorSpr034_ToadHouseToad_MessageToDisplay + x);
    Lda(kDATA_21BEEE + y);
    Sta(0x02D4);
    LdaImm(0x50);
    Sta(0x070B);
    LdaImm(0xE9);
    Sta(0x070C);
    LdaImm(0x10);
    Sta(Ram::NorSpr034_ToadHouseToad_WaitBeforeWritingNextLetter + x);
    IncM(Ram::NorSpr034_ToadHouseToad_CurrentState + x);
}

// SMB3_NorSpr034_ToadHouseToad_Status02_State01_WriteMessage ($28C1A0; line 113268): sprite $34 (toad house toad)'s main routine (status 2), state 1 (write message).
void LevelEngine::SMB3_NorSpr034_ToadHouseToad_Status02_State01_WriteMessage() {
    Lda(Ram::NorSpr034_ToadHouseToad_WaitBeforeWritingNextLetter + x);
    if (!Z()) { SMB3_NorSpr034_ToadHouseToad_Status02_State02_DoNothing(); return; }
    Ldy(0x02D4);
    Lda(kSMB3_ToadHouseToadText_TopHalf + y);
    if (toadHouse_ != nullptr && toadHouse_->allChests && y < kPickABoxEnd) {
        LdaImm(ToadHouseTextChar(kOpenAllChestsText[y])); // not in the cartridge (kOpenAllChestsText)
    }
    Pha();
    Cmp(0xFE);
    if (Z()) goto CODE_28C1BB;
    Lda(0x070C);
    Lsr();
    if (!C()) goto CODE_28C1BB;
    LdaImm(Def::Define_SMAS_Sound0060_Stomp7);
    Sta(Ram::Global_SoundCh1);
CODE_28C1BB:
    Pla();
    Ldx(Ram::Global_StripeImageUploadIndexLo);
    Sta(0x1606 + x);
    LdaImm(0x21);
    Sta(0x1607 + x);
    Lda(0x070B);
    Sta(0x1602 + x);
    LdaImm(0x00);
    Sta(0x1604 + x);
    LdaImm(0x01);
    Sta(0x1605 + x);
    LdaImm(0xFF);
    Sta(0x1608 + x);
    Txa();
    Clc();
    Adc(0x06);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x070C);
    Sta(0x1603 + x);
    IncM(0x02D4);
    IncM(0x070C);
    Ldx(0x9B);
    Lda(0x070C);
    And(0x1F);
    Cmp(0x17);
    if (!Z()) goto CODE_28C212;
    Lda(0x070C);
    Adc(0x11);
    Sta(0x070C);
    if (!C()) goto CODE_28C207;
    IncM(0x070B);
CODE_28C207:
    Cmp(0x89);
    if (!Z()) goto CODE_28C212;
    IncM(Ram::NorSpr034_ToadHouseToad_CurrentState + x);
    LdaImm(0x00);
    Sta(0x02D4);
CODE_28C212:
    LdaImm(0x04);
    Sta(Ram::NorSpr034_ToadHouseToad_WaitBeforeWritingNextLetter + x);
    SMB3_NorSpr034_ToadHouseToad_Status02_State02_DoNothing();
}

// SMB3_NorSpr034_ToadHouseToad_Status02_State02_DoNothing ($28C217; line 113358): sprite $34 (toad house toad)'s main routine (status 2), state 2 (do nothing).
void LevelEngine::SMB3_NorSpr034_ToadHouseToad_Status02_State02_DoNothing() {
}

// SMB3_NorSpr035_ToadHouseChestItem_Status02_Main ($28C218; line 113370): sprite $35 (toad house chest item)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr035_ToadHouseChestItem_Status02_Main() {
    if (toadHouse_ != nullptr && toadHouse_->apItems) {
        ApChestItem(); // not in the cartridge: an Archipelago item
        return;
    }
    Lda(Ram::Level_Player_FreezePlayerTimer);
    if (Z()) goto CODE_28C220;
    Stz(Ram::Level_Player_SmokePuffAnimationTimer);
CODE_28C220:
    Lda(Ram::NorSpr035_ToadHouseChestItem_OpenReserveBoxFlag + x);
    OraM(Ram::Global_ReserveBoxState);
    if (!Z()) goto CODE_28C23E;
    Lda(Ram::NorSpr035_ToadHouseChestItem_ReserveBoxPageIndex + x);
    Sta(Ram::Overworld_ReserveBoxPageIndex);
    LdaImm(0x01);
    Sta(Ram::Global_OpenReserveBoxFlag);
    Sta(Ram::Global_ReserveBoxState);
    Lsr();
    Sta(0x041B);
    LdaImm(0x0F);
    Sta(0x0419);
CODE_28C23E:
    LdaImm(0x00);
    Sta(Ram::NorSpr035_ToadHouseChestItem_OpenReserveBoxFlag + x);
    Sta(Ram::Global_ControllerPress1);
    Phx();
    Ldx(Ram::Level_Player_CurrentCharacter);
    Sta(Ram::Global_ControllerPress2P1 + x);
    Plx();
    Lda(Ram::NorSpr035_ToadHouseChestItem_WaitBeforeExitingLevelTimer + x);
    if (!Z()) goto CODE_28C256;
    if (toadHouse_ != nullptr && toadHouse_->allChests && toadHouse_->chestClosed(toadHouse_->context, -1)) {
        // Not in the cartridge (LevelEngine::ToadHouse): a chest is still
        // closed, so the item goes, the box closes as CODE_29DB11 closes it,
        // and the player stays in the house.
        const uint16_t slot = x;
        Sta(Ram::Level_NorSpr_CurrentStatus + x);
        if (R8(0x7E0000 | Ram::Global_OpenReserveBoxFlag) != 0) CODE_29DB11();
        x = slot;
        return;
    }
    Sta(0x0713);
    IncM(0x0014);
CODE_28C256:
    Lda(Ram::Global_ReserveBoxState);
    Cmp(0x04);
    if (Z()) goto CODE_28C25E;
    return;
CODE_28C25E:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0xC8);
    if (Z()) goto CODE_28C28F;
    CODE_27A7F0();
    CODE_27A7D9();
    IncM(Ram::Level_NorSpr_YSpeed + x);
    IncM(Ram::Level_NorSpr_YSpeed + x);
    LdyImm(0x00);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Cmp(0xC8);
    if (!C()) goto CODE_28C297;
    LdaImm(0xC8);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Ldy(Ram::NorSpr035_ToadHouseChestItem_ReserveBoxSlotIndex + x);
    Lda(Ram::NorSpr035_ToadHouseChestItem_ItemToGive + x);
    Sta(0x1D80 + y);
    LdaImm(0x03);
    Sta(Ram::Global_ReserveBoxState);
    LdaImm(0x0C);
    Sta(0x041B);
CODE_28C28F:
    Lda(Ram::Global_FrameCounter);
    And(0x18);
    if (Z()) { return; }
    LdyImm(0x30);
CODE_28C297:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Dea();
    Sta(0x0801 + y);
    Sta(0x0805 + y);
    Clc();
    Adc(0x08);
    Sta(0x0809 + y);
    Sta(0x080D + y);
    Lda(Ram::NorSpr035_ToadHouseChestItem_ItemToGive + x);
    Tax();
    Lda(kDATA_21BEF1 - 1 + x);
    Sta(0x0802 + y);
    Ina();
    Sta(0x080A + y);
    Lda(kDATA_21BEFE - 1 + x);
    Sta(0x0806 + y);
    Ina();
    Sta(0x080E + y);
    Lda(kDATA_21BF0B - 1 + x);
    And(0x0F);
    Ora(0x20);
    Sta(0x0803 + y);
    Sta(0x080B + y);
    Lda(kDATA_21BF0B - 1 + x);
    Ora(0x20);
    Sta(0x0807 + y);
    Sta(0x080F + y);
    Ldx(0x9B);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(0x0800 + y);
    Sta(0x0808 + y);
    Clc();
    Adc(0x08);
    Sta(0x0804 + y);
    Sta(0x080C + y);
    Phy();
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x00);
    Sta(0x0A20 + y);
    Sta(0x0A21 + y);
    Sta(0x0A22 + y);
    Sta(0x0A23 + y);
    Ply();
    Tya();
    Sec();
    Sbc(0x10);
    Tay();
    if (!N()) goto CODE_28C297;
    if (BoxGuestId(R8(Ram::NorSpr035_ToadHouseChestItem_ItemToGive + x))) {
        // Not in the cartridge: another game's item (BoxGuests) has no tiles
        // here -- off screen, and Game draws it in their place.
        for (uint32_t row = 0; row <= 0x30; row += 0x10) {
            for (uint32_t e = 1; e < 0x10; e += 4) W8(0x0800 + row + e, 0xF0);
        }
    }
}

// Not in the cartridge (ToadHouse::apItems): the chest item's main routine
// when the item is another world's. What the cartridge's does first stays
// -- no smoke puff, the pads cleared while the item is out, the wait that
// ends the house (or, with allChests and a chest still closed, only the
// item) -- but the item box never opens and nothing goes in it: the item
// rises straight out of the chest (its YSpeed $D0 falling off by 2 a frame,
// as the cartridge's) and holds at the top, drawn as the Archipelago icon.
void LevelEngine::ApChestItem() {
    Lda(Ram::Level_Player_FreezePlayerTimer);
    if (!Z()) Stz(Ram::Level_Player_SmokePuffAnimationTimer);
    LdaImm(0x00);
    Sta(Ram::Global_ControllerPress1);
    Phx();
    Ldx(Ram::Level_Player_CurrentCharacter);
    Sta(Ram::Global_ControllerPress2P1 + x);
    Plx();
    Lda(Ram::NorSpr035_ToadHouseChestItem_WaitBeforeExitingLevelTimer + x);
    if (Z()) {
        if (toadHouse_->allChests && toadHouse_->chestClosed(toadHouse_->context, -1)) {
            Sta(Ram::Level_NorSpr_CurrentStatus + x); // the item goes; the player stays
            return;
        }
        Sta(0x0713); // the house is over, as the cartridge's STA $0713 / INC $14
        IncM(0x0014);
        return;
    }
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) {
        CODE_27A7D9();
        IncM(Ram::Level_NorSpr_YSpeed + x);
        IncM(Ram::Level_NorSpr_YSpeed + x);
    }
    // The icon: 24x24 of nine 8x8 entries at OAM 0-8, centred where the
    // cartridge draws its 16x16 item (Y - 1, X as it is: a Toad house is one
    // screen).
    const uint8_t top = static_cast<uint8_t>(R8(0x7E0000 | Ram::Level_NorSpr_YPosLo + x) - 1 - 4);
    const uint8_t left = static_cast<uint8_t>(R8(0x7E0000 | Ram::Level_NorSpr_XPosLo + x) - 4);
    for (uint32_t e = 0; e < static_cast<uint32_t>(kApIconEntries); ++e) {
        const uint32_t oam = 0x7E0800 + e * 4, col = e % 3, row = e / 3;
        W8(oam + 0, static_cast<uint8_t>(left + col * 8));
        W8(oam + 1, static_cast<uint8_t>(top + row * 8));
        W8(oam + 2, static_cast<uint8_t>(kApIconTile + col + row * 16));
        W8(oam + 3, kApIconAttr);
        W8(0x7E0A20 + e, 0x00); // small, X bit 8 clear
    }
    toadHouse_->iconDrawn = true;
}

// CODE_28C308 ($28C308; line 75580).
void LevelEngine::CODE_28C308() {
    CODE_279DF9();
    Lda(0x02);
    And(0x3F);
    Sta(0x02);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Php();
    if (!C()) goto CODE_28C328;
    Rep(0x20);
    Ldy(0x9B);
    Lda(0x00C6 + y);
    Clc();
    Adc(0x0018);
    Sta(0x00C6 + y);
    Sep(0x20);
CODE_28C328:
    CODE_27A07A();
    Plp();
    if (C()) goto CODE_28C341;
    Rep(0x20);
    Ldy(0x9B);
    Lda(0x00C6 + y);
    Clc();
    Adc(0x0018);
    Sta(0x00C6 + y);
    Sep(0x20);
    goto CODE_28C351;
CODE_28C341:
    Rep(0x20);
    Ldy(0x9B);
    Lda(0x00C6 + y);
    Sec();
    Sbc(0x0018);
    Sta(0x00C6 + y);
    Sep(0x20);
CODE_28C351:
    Inx();
    Inx();
    Inx();
    LdaImm(0x18);
    Clc();
    AdcM(0x01);
    Sta(0x01);
    AslM(0x07);
    AslM(0x07);
    AslM(0x07);
    CODE_27A07A();
    Ldx(0x9B);
}

// SMB3_NorSpr03F_DryBones_Status02_Main ($28C3F3; line 113765): sprite $3F (dry bones)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr03F_DryBones_Status02_Main() {
    CODE_28B257();
    if (C()) { SMB3_NorSpr03F_DryBones_Status02_CODE_28C45D(); return; }
    CODE_28B905();
    CODE_279BC4();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    SMB3_NorSpr03F_DryBones_Status02_CODE_28C45D();
    CODE_27A317();
    CODE_28C527();
    Lda(Ram::NorSpr03F_DryBones_CollapsedAnimationFrame + x);
    if (!Z()) goto CODE_28C43D;
    CODE_278B48();
    Ldy(0x07B5);
    Iny();
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    Asl();
    Lda(kDATA_21BF18 + y);
    if (C()) goto CODE_28C428;
    SMB3_UnnecessaryInvertARt_Main();
CODE_28C428:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) { return; }
    Lda(Ram::Global_FrameCounter);
    AndM(kDATA_21BF1B + y);
    if (Z()) goto CODE_28C439;
    LdaImm(0x01);
CODE_28C439:
    Sta(Ram::NorSpr03F_DryBones_WalkingAnimationFrame + x);
    return;
CODE_28C43D:
    Lda(Ram::NorSpr03F_DryBones_StunTimer + x);
    if (!Z()) { return; }
    DecM(Ram::NorSpr03F_DryBones_CollapsedAnimationFrame + x);
    if (!Z()) goto CODE_28C44E;
    CODE_27A7AE();
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    return;
CODE_28C44E:
    Ldy(Ram::NorSpr03F_DryBones_CollapsedAnimationFrame + x);
    Lda(kDATA_21BF1D + y);
    Sta(Ram::NorSpr03F_DryBones_WalkingAnimationFrame + x);
    Lda(kDATA_21BF25 + y);
    Sta(Ram::NorSpr03F_DryBones_StunTimer + x);
}

// SMB3_NorSpr03F_DryBones_Status02_CODE_28C45D ($28C45D; line 113817): part of sprite $3F (dry bones)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr03F_DryBones_Status02_CODE_28C45D() {
    Lda(Ram::NorSpr03F_DryBones_WalkingAnimationFrame + x);
    Cmp(0x02);
    if (C()) goto CODE_28C48C;
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Pha();
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Pha();
    Sec();
    Sbc(0x10);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    if (C()) goto CODE_28C473;
    DecM(Ram::Level_NorSpr_YPosHi + x);
CODE_28C473:
    LdyImm(0x01);
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Entry2();
    CODE_279F52();
    Pla();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Pla();
    Sta(Ram::Level_NorSpr_YPosHi + x);
    SMB3_CheckIfSpriteIsVerticallyOffScreen_Main();
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    return;
CODE_28C48C:
    Lda(Ram::Level_NorSpr_YXPPCCCT + x);
    Asl();
    Asl();
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Pha();
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Pha();
    if (C()) goto CODE_28C4A2;
    Sec();
    Sbc(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    if (C()) goto CODE_28C4A2;
    DecM(Ram::Level_NorSpr_XPosHi + x);
CODE_28C4A2:
    LdyImm(0x02);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Entry2();
    CODE_279DF9();
    Ldx(0x9B);
    Ldy(Ram::NorSpr03F_DryBones_WalkingAnimationFrame + x);
    Ldx(kDATA_21BF2C + y);
    CODE_27A07A();
    Ldx(0x9B);
    Bit(0x02);
    if (!V()) goto CODE_28C4CA;
    Rep(0x20);
    Lda(0xC6 + x);
    Clc();
    Adc(0x0008);
    Sta(0xC6 + x);
    Sep(0x20);
CODE_28C4CA:
    Rep(0x30);
    Lda(0xC6 + x);
    Sta(0xD8);
    Lda(Ram::NorSpr03F_DryBones_CollapsedAnimationFrame + x);
    And(0x00FF);
    Tax();
    Sep(0x20);
    Ldy(0xD8);
    Lda(0x0801 + y);
    Clc();
    AdcM(kDATA_21BF30 + x);
    Sta(0x0801 + y);
    Clc();
    Adc(0x08);
    Sta(0x080D + y);
    Sep(0x10);
    Ldx(0x9B);
    Pla();
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Pla();
    Sta(Ram::Level_NorSpr_XPosHi + x);
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    SMB3_GetNormalSpriteOnScreenPosition_Main();
}

// CODE_28C4FD ($28C4FD; line 75641).
void LevelEngine::CODE_28C4FD() {
    Lda(Ram::NorSpr03F_DryBones_CollapsedAnimationFrame + x);
    if (!Z()) { return; }
    Lda(0x0B);
    Lsr();
    if (!C()) goto CODE_28C522;
    LdaImm(0x09);
    Sta(Ram::NorSpr03F_DryBones_CollapsedAnimationFrame + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xC0);
    Sta(0x9D);
    LdaImm(Def::Define_SMAS_Sound0060_DryBonesCollapse);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Level_ConsecutiveEnemiesStompedCounter);
    CODE_278A8A();
    IncM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    return;
CODE_28C522:
    CODE_28CEA8();
}

// CODE_28C527 ($28C527; line 75673).
void LevelEngine::CODE_28C527() {
    Txa();
    Clc();
    AdcM(Ram::Global_FrameCounter);
    Lsr();
    if (C()) goto CODE_28C52F;
    return;
CODE_28C52F:
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) { return; }
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) { return; }
    CODE_27A43A();
    Txa();
    if (Z()) { return; }
    Dex();
CODE_28C545:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (Z()) goto CODE_28C550;
    Cmp(0x03);
    if (!Z()) goto CODE_28C5BE;
CODE_28C550:
    Ldy(Ram::Level_NorSpr_SpriteID + x);
    Lda(kDATA_21AE78 + y);
    And(0x10);
    if (Z()) goto CODE_28C5BE;
    Lda(Ram::Level_NorSpr_YOffscreenFlag + x);
    if (!Z()) goto CODE_28C5BE;
    Lda(Ram::Level_NorSpr_XOffscreenFlag + x);
    And(0xC0);
    Cmp(0xC0);
    if (Z()) goto CODE_28C5BE;
    CODE_27A414();
    CODE_27A460();
    if (!C()) goto CODE_28C5BE;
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
    if (!Z()) goto CODE_28C5BE;
    LsrM(0x01);
    LdyImm(0x00);
    if (C()) goto CODE_28C595;
    LdyImm(0x40);
CODE_28C595:
    Tya();
    Sta(0x00);
    Ldy(0x9B);
    Lda(0x0068 + y);
    if (!Z()) goto CODE_28C5A4;
    Lda(0x00);
    Sta(0x0679 + y);
CODE_28C5A4:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x02);
    if (!Z()) goto CODE_28C5BE;
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr03F_DryBones);
    if (!Z()) goto CODE_28C5B7;
    Lda(Ram::NorSpr03F_DryBones_CollapsedAnimationFrame + x);
    if (!Z()) goto CODE_28C5BE;
CODE_28C5B7:
    Lda(0x00);
    Eor(0x40);
    Sta(0x0679 + x);
CODE_28C5BE:
    Dex();
    if (!N()) goto CODE_28C545;
    Ldx(0x9B);
}

// CODE_28C8C5 ($28C8C5; line 75795).
void LevelEngine::CODE_28C8C5() {
    CODE_27A313();
    if (!C()) { return; }
    Lda(Ram::Level_Player_OnScreenYPos);
    Clc();
    Adc(0x18);
    CmpM(Ram::Level_NorSpr_OnScreenYPos + x);
    if (C()) goto CODE_28C8DE;
    Lda(Ram::Level_Player_YSpeed);
    if (N()) { return; }
    CODE_28B8C0();
    Sec();
    return;
CODE_28C8DE:
    LdaImm(0xF8);
    Ldy(Ram::Level_Player_CurrentPowerUp);
    if (Z()) goto CODE_28C8E9;
    Ldy(0x056F);
    if (Z()) goto CODE_28C8EB;
CODE_28C8E9:
    LdaImm(0x08);
CODE_28C8EB:
    Clc();
    AdcM(Ram::Level_Player_OnScreenYPos);
    CmpM(Ram::Level_NorSpr_OnScreenYPos + x);
    if (!C()) goto CODE_28C8FC;
    Lda(Ram::Level_Player_YSpeed);
    if (!N()) goto CODE_28C8FA;
    LdaImm(0x10);
    Sta(Ram::Level_Player_YSpeed);
CODE_28C8FA:
    Clc();
    return;
CODE_28C8FC:
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) goto CODE_28C914;
    Lda(Ram::Level_Player_XPosLo);
    Sec();
    SbcM(Ram::Level_NorSpr_XPosLo + x);
    EorM(Ram::Level_NorSpr_XSpeed + x);
    Clc();
    if (N()) goto CODE_28C90F;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_Player_XSpeed);
    return;
CODE_28C90F:
    LdaImm(0x00);
    Sta(Ram::Level_Player_XSpeed);
    return;
CODE_28C914:
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Iny();
    Lda(Ram::Global_ControllerHold1);
    And(0x03);  // #(!Joypad_DPadL>>8)|(!Joypad_DPadR>>8)
    Sta(0x00);
    CpyM(0x00);
    Clc();
    if (!Z()) goto CODE_28C90F;
    Phx();
    Tyx();
    Lda(0x28C92D + x);
    Sta(Ram::Level_Player_XSpeed);
    Plx();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_Main ($28C930; line 114185): sprite $41 (end of level card)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_Main() {
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C934();
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C934 ($28C934; line 114189): part of sprite $41 (end of level card)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C934() {
    Lda(0xA7 + x);
    switch (ExecutePtrAbsolute(kDATA_28C93A)) {
    case 0x00: SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C94A(); return;
    case 0x01: SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C974(); return;
    case 0x02: SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA09(); return;
    case 0x03: SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CA5F(); return;
    case 0x04: SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAA1(); return;
    case 0x05: SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CAF0(); return;
    case 0x06: SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CB6C(); return;
    case 0x07: SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28CBA2(); return;
    default: DispatchOverrun("DATA_28C93A", a);
    }
}

// SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C94A ($28C94A; line 114203): part of sprite $41 (end of level card)'s main routine (status 2).
void LevelEngine::SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C94A() {
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_28C95F;
    IncM(0x0669 + x);
    Lda(0x0669 + x);
    Cmp(0x03);
    if (!C()) goto CODE_28C95F;
    LdaImm(0x00);
    Sta(0x0669 + x);
CODE_28C95F:
    Lda(0x0669 + x);
    Sta(0xED);
    Stz(0x0280);
    CODE_27A317();
    CODE_279BC4();
    SMB3_NorSpr041_EndOfLevelCard_Status02_CODE_28C96F();
}


} // namespace Games::SMB3
