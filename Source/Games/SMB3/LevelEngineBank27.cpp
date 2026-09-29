// The level engine's routines, $278ED2-$27AA8D (M4; see LevelEngine.h).
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Most of this stretch of bank $27 sits
// one byte below its label names (CODE_27A4C7 is $27A4C6).

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_21AF92 = 0x21AF92;  // the Map16 tiles a P-switch changes
constexpr uint32_t kDATA_21AF96 = 0x21AF96;  // what each one becomes
constexpr uint32_t kDATA_21AF9A = 0x21AF9A;  // and the $B4 value that goes with it
constexpr uint32_t kDATA_21B024 = 0x21B024;  // the power-down suit sprite's frame per power-up
constexpr uint32_t kDATA_21B03C = 0x21B03C;  // the reserve box page per row
constexpr uint32_t kDATA_21B040 = 0x21B040;  // the reserve box slots' X positions
constexpr uint32_t kDATA_218200 = 0x218200;  // the layout rows' addresses per screen
constexpr uint32_t kDATA_21823C = 0x21823C;  // a vertical level's, low bytes
constexpr uint32_t kDATA_21824C = 0x21824C;  // and high bytes
constexpr uint32_t kDATA_27AA9E = 0x27AA9D;  // a four-step 0-1-2-1 animation frame

} // namespace

// SMB3_ModifyMap16IDForPSwitchAffectedBlocks_Main ($278ED2; line 63591):
// while the P-switch runs, swap A (a Map16 tile) for its coin/brick twin.
void LevelEngine::SMB3_ModifyMap16IDForPSwitchAffectedBlocks_Main() {
    Ldy(Ram::Level_PSwitchTimer);
    if (Z()) return;
    LdyImm(0x03);
CODE_278ED9:
    CmpM(kDATA_21AF92 + y);
    if (!Z()) goto CODE_278EE7;
    Lda(kDATA_21AF9A + y);
    Sta(0xB4);
    Lda(kDATA_21AF96 + y);
    return;
CODE_278EE7:
    Dey();
    if (!N()) goto CODE_278ED9;
}

// CODE_279C97 ($279C96; line 65513): clear sprite slot X's per-sprite state
// (a giant Piranha Plant keeps its Y in $0691).
void LevelEngine::CODE_279C97() {
    Stz(0x0691 + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr07F_GiantPiranhaPlantInGiantPipe);
    if (Z()) goto CODE_279CA5;
    Cmp(Def::SpriteID_NorSpr07D_GiantPiranhaPlantInSmallPipe);
    if (!Z()) goto CODE_279CAA;
CODE_279CA5:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sta(0x0691 + x);
CODE_279CAA:
    LdaImm(0x00);
    Sta(0x0689 + x);
    Sta(Ram::Level_NorSpr_OnScreenXPos + x);
    Sta(0x0518 + x);
    Sta(0x0520 + x);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Sta(0x0679 + x);
    Sta(0x0669 + x);
    Sta(0x0769 + x);
    Sta(0xA7 + x);
    Cpx(0x06);
    if (C()) goto CODE_279CD6;
    Sta(0x1A49 + x);
    Sta(0x1A4F + x);
    Sta(0x06EB + x);
    Sta(0x06B7 + x);
CODE_279CD6:
    Cpx(0x05);
    if (C()) return;
    Sta(0x0797 + x);
    Sta(0x06AB + x);
    Sta(0x06A6 + x);
    Sta(0x07B6 + x);
    Sta(0x1021 + x);
    Sta(0x68 + x);
    Sta(0x4D + x);
    Sta(0x1FD2 + x);
    Sta(0x0771 + x);
    Sta(0x0776 + x);
    Sta(0x077B + x);
    Sta(0x1FF9 + x);
    Sta(0x1FF1 + x);
    Sta(0x1CF6 + x);
    Sta(0x1A49 + x);
    Sta(0x1CC8 + x);
    Sta(0x1CCD + x);
    Sta(0x1CD2 + x);
    Sta(0x1CD7 + x);
    Sta(0x1CDC + x);
}

// CODE_27A4C7 ($27A4C6; line 66666): hurt the player -- unless something
// protects him, drop a power level (the Kuribo's shoe and the suits fly
// off as a power-down sprite), or die when small.
void LevelEngine::CODE_27A4C7() {
    if (guestReport_ != nullptr) { // not in the cartridge: a guest's hurt is the host's
        guestReport_->hurt = true;
        return;
    }
    Lda(Ram::Level_Player_HurtTimer);
    OraM(Ram::Level_Player_IsTanookiStatueTimer);
    OraM(Ram::Level_Player_StarPowerTimer);
    OraM(Ram::Level_Player_SmokePuffAnimationTimer);
    OraM(0x9C);
    OraM(Ram::Level_Player_FreezePlayerTimer);
    OraM(0x1CFF);
    if (Z()) goto CODE_27A4E0;
    CODE_27A544();
    return;
CODE_27A4E0:
    if (ProxyCall(ProxyPoint::Hurt)) return; // not in the cartridge: a guest player's own damage (ProxyHook)
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (!Z()) goto CODE_27A4EB;
    Lda(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x04);
    if (N()) goto CODE_27A516;
CODE_27A4EB:
    LdaImm(Def::Define_SMAS_Sound0060_HurtWhileFlying);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_27A4F9;
    LdaImm(0x00);
    goto CODE_27A4FE;
CODE_27A4F9:
    Ldy(Ram::Level_Player_CurrentPowerUp);
    Lda(kDATA_21B024 + y);
CODE_27A4FE:
    Sta(0x00);
    CODE_27A580();
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_27A50F;
    LdaImm(0x00);
    Sta(Ram::Level_Player_InKuriboShoeFlag);
    goto CODE_27A538;
CODE_27A50F:
    LdaImm(0x02);
    Sta(0x0578);
    goto CODE_27A538;
CODE_27A516:
    Lda(Ram::Level_Player_CurrentPowerUp);
    if (Z()) { CODE_27A545(); return; }
    LdaImm(0x02);
    Sta(0x0578);
    Lda(Ram::Level_Player_CurrentPowerUp);
    Cmp(0x04);
    if (!N()) goto CODE_27A52C;
    LdaImm(Def::Define_SMAS_Sound0060_IntoPipe);
    Sta(Ram::Global_SoundCh1);
    Lda(Ram::Level_Player_CurrentPowerUp);
CODE_27A52C:
    Cmp(0x02);
    if (C()) goto CODE_27A538;
    LdaImm(0x2F);
    Sta(Ram::Level_Player_SizeChangeAnimationTimer);
    DecM(0x0578);
CODE_27A538:
    LdaImm(0x71);
    Sta(Ram::Level_Player_HurtTimer);
    LdaImm(0x00);
    Sta(Ram::Level_Player_SomersaultJumpFlag);
    if (Z()) { CODE_27A579(); return; }
    CODE_27A544();
}

// CODE_27A544 ($27A543; line 66731): an RTL CODE_27A4C7 jumps to.
void LevelEngine::CODE_27A544() {}

// CODE_27A545 ($27A544; line 66734): reload X with the current sprite slot
// and kill the player.
void LevelEngine::CODE_27A545() {
    Ldx(0x9B);
    CODE_27A547();
}

// CODE_27A547 ($27A546; line 66736): kill the player -- the death music,
// every timer off, the hop up.
void LevelEngine::CODE_27A547() {
    if (guestReport_ != nullptr) { // not in the cartridge: a guest's kill is the host's
        guestReport_->killed = true;
        return;
    }
    LdaImm(Def::LevelMusic_MarioDied);
    Sta(Ram::Global_MusicCh1);
    LdaImm(0x01);
    Sta(0x02D9);
    Stz(Ram::Level_Player_XSpeed);
    Stz(0xC1);
    Stz(Ram::Level_Player_SomersaultJumpFlag);
    Stz(Ram::Level_Player_HurtTimer);
    Stz(Ram::Level_Player_InKuriboShoeFlag);
    Stz(Ram::Level_Player_StarPowerTimer);
    Stz(Ram::Level_PSwitchTimer);
    Stz(Ram::Level_Player_IsTanookiStatueTimer);
    LdaImm(0x01);
    Sta(0x0578);
    LdaImm(0xC0);
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(0x30);
    Sta(0x0510);
    LdaImm(0x01);
    Sta(Ram::Level_Player_DeathState);
    CODE_27A579();
}

// CODE_27A579 ($27A578; line 66757): clear bit 7 of $BD.
void LevelEngine::CODE_27A579() {
    Lda(0xBD);
    And(0x7F);
    Sta(0xBD);
}

// CODE_27A580 ($27A57F; line 66765): spawn the power-down suit extended
// sprite at the player, frame $00, flying away from his facing.
void LevelEngine::CODE_27A580() {
    LdyImm(0x05);
CODE_27A582:
    Lda(Ram::Level_ExtSpr_SpriteID + y);
    if (Z()) goto CODE_27A58B;
    Dey();
    if (!N()) goto CODE_27A582;
    return;
CODE_27A58B:
    LdaImm(Def::SpriteID_ExtSpr09_PowerDownSuit);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(Ram::Level_Player_YPosLo);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_Player_YPosHi);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    Lda(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(0x43);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    LdaImm(0xD0);
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    LdaImm(0x00);
    CmpM(0xBD);
    LdaImm(0x10);
    if (C()) goto CODE_27A5B3;
    LdaImm(0xF0);
CODE_27A5B3:
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    Lda(0x00);
    Sta(0x06C7 + y);
}

// CODE_27A75E ($27A75D; line 67022): write A as the Map16 tile at the
// level position $0C/$0D (Y) and $0E/$0F (X).
void LevelEngine::CODE_27A75E() {
    Pha();
    Lda(Ram::Level_IsVerticalLevelFlag);
    if (Z()) goto CODE_27A77F;
    Ldy(0x0C);
    Lda(0x0D);
    CODE_209F86();
    Pha();
    Phx();
    Tyx();
    Lda(kDATA_21823C + x);
    Sta(0x00);
    Lda(kDATA_21824C + x);
    Sta(0x01);
    Plx();
    Pla();
    goto CODE_27A799;
CODE_27A77F:
    Phx();
    Lda(0x0E);
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Sta(0x00);
    Lda(kDATA_218200 + 1 + x);
    Sta(0x01);
    Plx();
    Lda(0x0C);
    if (Z()) goto CODE_27A797;
    IncM(0x01);
CODE_27A797:
    Lda(0x0D);
CODE_27A799:
    And(0xF0);
    Sta(0x02);
    Lda(0x0F);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x02);
    Tay();
    LdaImm(0x7E);  // #$7E2000>>16
    Sta(0x02);
    Pla();
    StaLongY(0x00);
}

// SMB3_UnnecessaryInvertARt_Main ($27A859; line 102907): A = -A.
void LevelEngine::SMB3_UnnecessaryInvertARt_Main() {
    Eor(0xFF);
    Clc();
    Adc(0x01);
}

// CODE_27A8B2 ($27A8B1; line 67210): queue a tile change ($0B at $0C-$0F)
// in the first of the two free $052E slots.
void LevelEngine::CODE_27A8B2() {
    LdyImm(0x00);
    Lda(0x052E + y);
    if (Z()) goto CODE_27A8BF;
    Iny();
    Lda(0x052E + y);
    if (!Z()) return;
CODE_27A8BF:
    Lda(0x0B);
    Sta(0x052E + y);
    Lda(0x0E);
    Sta(0x0531 + y);
    Lda(0x0F);
    Sta(0x0534 + y);
    Lda(0x0C);
    Sta(0x0537 + y);
    Lda(0x0D);
    Sta(0x053A + y);
}

// CODE_27A8D9 ($27A8D8; line 67235): open a Toad House chest -- the item X
// flies out of it (sprite slot 0) towards the first free reserve slot.
void LevelEngine::CODE_27A8D9() {
    Stx(Ram::NorSpr035_ToadHouseChestItem_ItemToGive);
    Sta(Ram::Level_NorSpr_XPosLo);
    Lsr();
    Lsr();
    Sta(0x00);
    Ldy(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_27A8E9;
    LdyImm(0x23);  // IndividualPlayerData[1].ReserveSlots - [0].ReserveSlots
CODE_27A8E9:
    LdxImm(0x00);
CODE_27A8EB:
    Lda(IndividualPlayerData::ReserveSlots(0) + y);
    if (Z()) goto CODE_27A8F6;
    Iny();
    Inx();
    Cpx(0x1B);  // CardSlots - ReserveSlots - 1
    if (!C()) goto CODE_27A8EB;
CODE_27A8F6:
    Sty(Ram::NorSpr035_ToadHouseChestItem_ReserveBoxSlotIndex);
    Txa();
    LdyImm(0x03);
CODE_27A8FC:
    Cmp(0x07);
    if (!C()) goto CODE_27A905;
    Sbc(0x07);
    Dey();
    if (!Z()) goto CODE_27A8FC;
CODE_27A905:
    Tax();
    Lda(kDATA_21B03C + y);
    Sta(Ram::NorSpr035_ToadHouseChestItem_ReserveBoxPageIndex);
    LdaImm(0x02);
    Sta(Ram::Level_NorSpr_CurrentStatus);
    LdaImm(Def::SpriteID_NorSpr035_ToadHouseChestItem);
    Sta(Ram::Level_NorSpr_SpriteID);
    LdaImm(0x90);
    Sta(Ram::Level_NorSpr_YPosLo);
    Lda(kDATA_21B040 + x);
    Lsr();
    Lsr();
    Sec();
    SbcM(0x00);
    Sta(Ram::Level_NorSpr_XSpeed);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed);
    LdaImm(0x00);
    Sta(0x074F);
    Sta(0x0758);
    LdaImm(0xFF);
    Sta(Ram::NorSpr035_ToadHouseChestItem_WaitBeforeExitingLevelTimer);
    Sta(Ram::NorSpr035_ToadHouseChestItem_OpenReserveBoxFlag);
    LdaImm(Def::Define_SMAS_Sound0063_OpenBox2);
    Sta(Ram::Global_SoundCh3);
}

// CODE_27A93D ($27A93C; line 67293): carry the player along with the
// moving platform/scroll offsets $0780/$0781 (saved to $7E3952/$7E3953 for
// the sprites, CODE_27A995).
void LevelEngine::CODE_27A93D() {
    Lda(0x05FF);
    Sta(0x05FE);
    CODE_27A9B3();
    if (Unwound()) return;
    LdyImm(0x00);
    Lda(0x1A13);
    Lsr();
    if (!C()) goto CODE_27A952;
    Iny();
    DecM(0x0781);
CODE_27A952:
    Lda(0x0781);
    Sta(0x7E3952);
    Sty(0x0781);
    Clc();
    AdcM(Ram::Level_Player_XPosLo);
    Sta(Ram::Level_Player_XPosLo);
    if (!C()) goto CODE_27A965;
    IncM(0x43);
CODE_27A965:
    LdyImm(0x00);
    Lda(0x1A13);
    Lsr();
    if (!C()) goto CODE_27A971;
    Dey();
    IncM(0x0780);
CODE_27A971:
    Lda(0x0780);
    Sta(0x7E3953);
    Sty(0x0780);
    Ldy(0xA6);
    if (Z()) goto CODE_27A98A;
    LdyImm(0x00);
    Clc();
    AdcM(0x0780);
    Cmp(0xFF);
    if (!Z()) goto CODE_27A98A;
    Dey();
CODE_27A98A:
    Clc();
    AdcM(Ram::Level_Player_YPosLo);
    Sta(Ram::Level_Player_YPosLo);
    Tya();
    AdcM(Ram::Level_Player_YPosHi);
    Sta(Ram::Level_Player_YPosHi);
}

// CODE_27A9B3 ($27A9B2; line 67362): go on only when $05FE is set and $9C
// is clear; otherwise `PLA / PLA / RTL` ends the JSL'd caller too
// (CODE_27A93D here, CODE_27A995 in the sprite code).
void LevelEngine::CODE_27A9B3() {
    Lda(0x05FE);
    if (Z()) goto CODE_27A9BC;
    Lda(0x9C);
    if (Z()) return;
CODE_27A9BC:
    // PLA / PLA pulls the JSR's return address; A is left with its high
    // byte, $A9 from both call sites ($27A944 and $27A996).
    LdaImm(0xA9);
    DiscardCallerReturn();
}

// CODE_27AA8E ($27AA8D; line 67506): a 0-1-2-1 frame from the frame counter.
void LevelEngine::CODE_27AA8E() {
    Phb();
    Phk(0x27);
    Plb();
    Phx();
    Lda(Ram::Global_FrameCounter);
    Lsr();
    And(0x03);
    Tax();
    Lda(kDATA_27AA9E + x);
    Plx();
    Plb();
}

// CODE_278AE8 ($278AE8; line 62996): a coin popping out of a block at the
// tile $00 (Y) / $0E:$01 (X) -- the first free of the four coin sprites
// (slot 3 if none is free), rising at $FB.
void LevelEngine::CODE_278AE8() {
    LdyImm(0x03);
    do {  // CODE_278AEA
        Lda(Ram::CoinSpr_SpriteExitsFlag + y);
        if (Z()) goto CODE_278AF4;
        Dey();
    } while (!N());
    LdyImm(0x03);
CODE_278AF4:
    LdaImm(Def::Define_SMAS_Sound0063_Coin);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x01);
    Sta(Ram::CoinSpr_SpriteExitsFlag + y);
    Lda(0x00);
    Sec();
    SbcM(0x0543);
    Sbc(0x18);
    Sta(Ram::CoinSpr_YPosLo + y);
    Lda(0x0E);
    Xba();
    Lda(0x01);
    Rep(0x20);
    Sec();
    SbcM(0x0210);
    Sep(0x20);
    Sta(Ram::CoinSpr_XPosLo + y);
    Xba();
    Sta(Ram::CoinSpr_XPosHi + y);
    LdaImm(0xFB);
    Sta(Ram::CoinSpr_YSpeed + y);
    LdaImm(0x01);
    Sta(Ram::CoinSpr_AnimationFrameCounter + y);
}

// CODE_279545 ($279544; line 64461): the special extended sprite in slot 0
// moves to slot 1, freeing slot 0 for the caller's new one.
void LevelEngine::CODE_279545() {
    Lda(Ram::Level_MExtSpr_SpriteID);
    Sta(Ram::Level_MExtSpr_SpriteID + 1);
    Lda(Ram::Level_MExtSpr_YPosLo);
    Sta(Ram::Level_MExtSpr_YPosLo + 1);
    Lda(Ram::Level_MExtSpr_Table7E1FAB);
    Sta(Ram::Level_MExtSpr_Table7E1FAB + 1);
    Lda(Ram::Level_MExtSpr_XPosLo);
    Sta(Ram::Level_MExtSpr_XPosLo + 1);
    Lda(Ram::Level_MExtSpr_Table7E1FA5);
    Sta(Ram::Level_MExtSpr_Table7E1FA5 + 1);
    Lda(Ram::Level_MExtSpr_Table7E1FA8);
    Sta(Ram::Level_MExtSpr_Table7E1FA8 + 1);
    Lda(Ram::Level_MExtSpr_Table7E1FAE);
    Sta(Ram::Level_MExtSpr_Table7E1FAE + 1);
    Lda(Ram::Level_MExtSpr_Table7E1FB1);
    Sta(Ram::Level_MExtSpr_Table7E1FB1 + 1);
    Lda(Ram::Level_MExtSpr_Table7E00DF);
    Sta(Ram::Level_MExtSpr_Table7E00DF + 1);
    Lda(Ram::Level_MExtSpr_XPosHi);
    Sta(Ram::Level_MExtSpr_XPosHi + 1);
}

} // namespace Games::SMB3
