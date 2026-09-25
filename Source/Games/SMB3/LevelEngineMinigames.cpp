// The level engine's routines, $20AF6F-$2A8287 (M6, the spade games; see
// LevelEngine.h): the sliding-picture game (SMB3_ProcessSlidingPictureSpadeGame_Main,
// which the VBlank's path $40 runs every frame, its six states and the
// three rows' six, the win's background animation in bank $2A) and its
// setup (the graphics, CODE_239D00's picture tilemaps, the side borders),
// the N-spade card game (its three initialisation states, its nine play
// states, the card stripes, the cursor, the flip animation and the prize),
// the fade-in CODE_29E29D, and the shared DMA and RNG helpers.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Every label here sits at its name
// except the DMA helpers in bank $20 (three bytes above).
//
// Four dispatches are `JMP (table,x)` / `JSR (table,x)` rather than
// SMB3_ExecutePtr: DATA_23995F, DATA_239987 and DATA_2A8019, which
// routines.py listed as routines of their own. Each is that dispatch on X.
// Two row states end `PLA / PLA / RTS` (SMB3_SlidingPictureRowState04_...
// and ..._RowState05_...): both are reached only through CODE_239A3C,
// whose one call site (CODE_239A29) checks Unwound().

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21998B = 0x21998B;  // the sliding picture's top-left OAM, $30 bytes
constexpr uint32_t kDATA_2199BB = 0x2199BB;  // the two pictures that match each top-row picture
constexpr uint32_t kDATA_2199C3 = 0x2199C3;  // the lives a matching picture awards
constexpr uint32_t kDATA_2199CE = 0x2199CE;  // the card cursor's tiles
constexpr uint32_t kDATA_2199D4 = 0x2199D4;  // and properties
constexpr uint32_t kDATA_2199DA = 0x2199DA;  // each card's X on screen
constexpr uint32_t kDATA_2199EC = 0x2199EC;  // and Y
constexpr uint32_t kDATA_219A03 = 0x219A03;  // the flipping card's tiles
constexpr uint32_t kDATA_219A17 = 0x219A17;  // their offset per animation frame
constexpr uint32_t kDATA_219A1C = 0x219A1C;  // the unshuffled deck, $12 cards
constexpr uint32_t kDATA_219A2E = 0x219A2E;  // each card's VRAM address (dw)
constexpr uint32_t kDATA_219A52 = 0x219A52;  // a face-up card's picture tiles, 8 bytes per card
constexpr uint32_t kDATA_219A82 = 0x219A82;  // CODE_23A144's attribute bytes (unreferenced routine)
constexpr uint32_t kDATA_219A87 = 0x219A87;  // the coin cards' extra tiles, low
constexpr uint32_t kDATA_219A8D = 0x219A8D;  // and high
constexpr uint32_t kDATA_219A93 = 0x219A93;  // the border's palette cycle: colour $43
constexpr uint32_t kDATA_219A9B = 0x219A9B;  // colour $49
constexpr uint32_t kDATA_219AA3 = 0x219AA3;  // colour $4A
constexpr uint32_t kDATA_219AAB = 0x219AAB;  // colour $4B
constexpr uint32_t kDATA_219AB3 = 0x219AB3;  // colour $4C
constexpr uint32_t kDATA_219ABB = 0x219ABB;  // colour $4E
constexpr uint32_t kDATA_219AC3 = 0x219AC3;  // the face-up card's stripe image, $3C bytes
constexpr uint32_t kDATA_219AFF = 0x219AFF;  // the blank (mid-flip) card's stripe image, $3E bytes
constexpr uint32_t kDATA_219B3D = 0x219B3D;  // the face-down card's stripe image, $3C bytes
// Bank $22.
constexpr uint32_t kDATA_2282FB = 0x2282FB;  // CODE_239D21's picture tilemaps (dl)
// Bank $23.
constexpr uint32_t kDATA_23996A = 0x23996A;  // CODE_239963's two steps (dw)
constexpr uint32_t kDATA_239A43 = 0x239A43;  // the rows' six states (dw)
constexpr uint32_t kDATA_239BDC = 0x239BDC;  // the "n UP" digit tile per life count, from 1
constexpr uint32_t kDATA_239DF3 = 0x239DF3;  // the card game's three initialisation states (dw)
constexpr uint32_t kDATA_239E7D = 0x239E7D;  // the card game's nine states (dw)
constexpr uint32_t kDATA_23A451 = 0x23A451;  // the item cards' reserve power-ups
// Bank $2A (read with DB = $2A).
constexpr uint32_t kDATA_2A80C5 = 0x2A80C5;  // the win animation's tiles, left column
constexpr uint32_t kDATA_2A80CD = 0x2A80CD;  // and right column
constexpr uint32_t kDATA_2A8105 = 0x2A8105;  // the VRAM-address lists' lengths
constexpr uint32_t kDATA_2A8156 = 0x2A8156;  // the win's frame tile per picture
constexpr uint32_t kDATA_2A815E = 0x2A815E;  // each picture's two VRAM-address lists (dw)
constexpr uint32_t kDATA_2A816E = 0x2A816E;  // the first list's length per picture
constexpr uint32_t kDATA_2A8176 = 0x2A8176;  // the second's
constexpr uint32_t kDATA_2A82B2 = 0x2A82B2;  // the four VRAM-address lists (dw)
constexpr uint32_t kDATA_2A82B4 = 0x2A82B4;
constexpr uint32_t kDATA_2A82B8 = 0x2A82B8;
constexpr uint32_t kDATA_2A82BA = 0x2A82BA;  // the frame's 24 VRAM addresses (dw)
// Graphics (the immediates' values from the cartridge).
constexpr uint16_t kThroneRoomGfxLo = 0xC000;  // SMB3_Bank42Graphics_FG_ThroneRoom = $32C000
constexpr uint8_t kThroneRoomGfxBank = 0x32;
constexpr uint16_t kThroneRoomGfxSize = 0x1000;  // ..._ThroneRoomEnd - ..._ThroneRoom
constexpr uint16_t kSpadeGameGfxLo = 0x8000;  // SMB3_Bank3AGraphics_FG_SpadeGamePowerUps4 = $3A8000
constexpr uint8_t kSpadeGameGfxBank = 0x3A;
constexpr uint16_t kGlobal1GfxLo = 0xB400;  // SMB3_Bank3FGraphics_Sprite_Global1+$0400 = $3FB400
constexpr uint8_t kGlobal1GfxBank = 0x3F;
constexpr uint16_t kDoorLettersGfxLo = 0xD400;  // SMB3_Bank42Graphics_Sprite_DynamicDoorAndLetters+$0400 = $32D400
constexpr uint8_t kDoorLettersGfxBank = 0x32;

// Scratch and unnamed RAM.
constexpr uint32_t kFlag14 = 0x0014;           // the game's done flag (main code's loop exits on it)
constexpr uint32_t kRowIndex = 0x0019;         // the row being run (CODE_239A29's X)
constexpr uint32_t kPicturePhase = 0x1009;     // CODE_239957's phase
constexpr uint32_t kPictureStep = 0x100A;      // CODE_239963's step
constexpr uint32_t kWinAnimTimer = 0x034A;     // the win animation's frame counter
constexpr uint32_t kWinAnimPhase = 0x034B;     // and its phase
constexpr uint32_t kBeepTimer = 0x02E0;        // the sliding beep's frame countdown
constexpr uint32_t kXUpDelay = 0x02D8;         // the wait before "n UP" rises
constexpr uint32_t kCardBorderCycle = 0x02D2;  // the card border's palette step
constexpr uint32_t kCardVramAddress = 0x102E;  // the card being buffered's VRAM address (big-endian)

} // namespace

// CODE_20AF6F ($20AF6F; line 4095): the throne room's graphics (the card
// game's) to VRAM $6000.
void LevelEngine::CODE_20AF6F() {
    Rep(0x20);
    LdaImm(kThroneRoomGfxLo);
    Sta(0x0D);
    LdxImm(kThroneRoomGfxBank);
    Stx(0x0F);
    LdaImm(kThroneRoomGfxSize);
    Sta(0x0B);
    SMB3_DMADataToVRAM_Entry2();
    Sep(0x20);
}

// SMB3_LoadSpadeGameGFX_Main ($20AF85; line 4110): the sliding picture's
// background and sprite graphics.
void LevelEngine::SMB3_LoadSpadeGameGFX_Main() {
    Rep(0x20);
    LdaImm(kSpadeGameGfxLo);
    Sta(0x0D);
    LdxImm(kSpadeGameGfxBank);
    Stx(0x0F);
    LdaImm(0x1000);
    Sta(0x0B);
    LdaImm(0x3800);
    SMB3_CopyOfDMADataToVRAM_Main();
    LdaImm(kGlobal1GfxLo);
    Sta(0x0D);
    LdxImm(kGlobal1GfxBank);
    Stx(0x0F);
    LdaImm(0x0400);
    Sta(0x0B);
    SMB3_DMADataToVRAM_Entry2();
    LdaImm(kDoorLettersGfxLo);
    Sta(0x0D);
    LdxImm(kDoorLettersGfxBank);
    Stx(0x0F);
    LdaImm(0x0C00);
    Sta(0x0B);
    LdaImm(0x6200);
    SMB3_DMADataToVRAM_Main();
    Sep(0x20);
}

// SMB3_CopyOfDMADataToVRAM_Main ($20AFF0; line 103884): SMB3_DMADataToVRAM_Main's
// body again. 16-bit A = the VRAM address; $0B size, $0D-$0F source.
void LevelEngine::SMB3_CopyOfDMADataToVRAM_Main() {
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x1801);
    Sta(Dma::Parameters(0));
    Lda(0x0D);
    Sta(Dma::SourceLo(0));
    Ldx(0x0F);
    Stx(Dma::SourceBank(0));
    Lda(0x0B);
    Sta(Dma::SizeLo(0));
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
}

// SMB3_DMADataToVRAM_Entry2 ($20B013; line 103856): to VRAM $6000.
void LevelEngine::SMB3_DMADataToVRAM_Entry2() {
    LdaImm(0x6000);
    SMB3_DMADataToVRAM_Main();
}

// SMB3_DMADataToVRAM_Main ($20B016; line 103858): channel 0, $0B bytes from
// $0D-$0F to the VRAM address in 16-bit A.
void LevelEngine::SMB3_DMADataToVRAM_Main() {
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x1801);
    Sta(Dma::Parameters(0));
    Lda(0x0D);
    Sta(Dma::SourceLo(0));
    Ldx(0x0F);
    Stx(Dma::SourceBank(0));
    Lda(0x0B);
    Sta(Dma::SizeLo(0));
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
}

// SMB3_GetRand_Main ($22E103; line 101624): the 80-bit LFSR. A is left 0
// or 2 (the feedback bits' EOR).
void LevelEngine::SMB3_GetRand_Main() {
    Lda(Ram::Global_RandomByte01);
    And(0x02);
    Sta(0x00);
    Lda(Ram::Global_RandomByte02);
    And(0x02);
    EorM(0x00);
    Clc();
    if (!Z()) Sec();
    for (uint32_t address = Ram::Global_RandomByte01; address <= Ram::Global_RandomByte0A; ++address) {
        RorM(address);
    }
}

// SMB3_DrawSpadeGameSideBorders_Main ($239871; line 31062): the side
// borders' OAM, ten rows of eight tiles from slot Y = $160 down.
void LevelEngine::SMB3_DrawSpadeGameSideBorders_Main() {
    Rep(0x10);
    LdaImm(0x1F);
    Sta(0x00);
    LdyImm(0x0160);
    CODE_23987A();
}

// CODE_23987A ($23987A; line 31068): one row (16-bit Y), then the next, then
// the picture frame's top corner from DATA_21998B.
void LevelEngine::CODE_23987A() {
    LdaImm(0x08);
    Sta(OAMBuffer::XDisp(0x00) + y);
    Sta(OAMBuffer::XDisp(0x01) + y);
    LdaImm(0xF0);
    Sta(OAMBuffer::XDisp(0x02) + y);
    Sta(OAMBuffer::XDisp(0x03) + y);
    LdaImm(0xF8);
    Sta(OAMBuffer::XDisp(0x04) + y);
    Sta(OAMBuffer::XDisp(0x05) + y);
    LdaImm(0x00);
    Sta(OAMBuffer::XDisp(0x06) + y);
    Sta(OAMBuffer::XDisp(0x07) + y);
    Lda(0x00);
    Sta(OAMBuffer::YDisp(0x00) + y);
    Sta(OAMBuffer::YDisp(0x02) + y);
    Sta(OAMBuffer::YDisp(0x04) + y);
    Sta(OAMBuffer::YDisp(0x06) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x01) + y);
    Sta(OAMBuffer::YDisp(0x03) + y);
    Sta(OAMBuffer::YDisp(0x05) + y);
    Sta(OAMBuffer::YDisp(0x07) + y);
    LdaImm(0x70);
    Sta(OAMBuffer::Tile(0x00) + y);
    Sta(OAMBuffer::Tile(0x02) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x01) + y);
    Sta(OAMBuffer::Tile(0x03) + y);
    LdaImm(0x7A);
    Sta(OAMBuffer::Tile(0x04) + y);
    Sta(OAMBuffer::Tile(0x06) + y);
    Ina();
    Sta(OAMBuffer::Tile(0x05) + y);
    Sta(OAMBuffer::Tile(0x07) + y);
    LdaImm(0x2A);
    for (uint32_t i = 0; i < 8; ++i) Sta(OAMBuffer::Prop(i) + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    for (uint32_t i = 0; i < 8; ++i) Sta(OAMTileSizeBuffer::Slot(i) + y);
    Ply();
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    Rep(0x20);
    Tya();
    Sec();
    Sbc(0x0020);
    Tay();
    Sep(0x20);
    Cpy(0x0020);
    if (!Z()) { CODE_23987A(); return; }  // BRL CODE_23987A
    // CODE_23992C:
    Sep(0x10);
    LdyImm(0x2F);
    do {
        Lda(kDATA_21998B + y);
        Sta(OAMBuffer::XDisp(0x00) + y);
        Dey();
    } while (!N());
    Rep(0x20);
    LdaImm(0x0000);
    Sta(OAMTileSizeBuffer::Slot(0x00));
    Sta(OAMTileSizeBuffer::Slot(0x02));
    Sta(OAMTileSizeBuffer::Slot(0x04));
    Sta(OAMTileSizeBuffer::Slot(0x06));
    Sta(OAMTileSizeBuffer::Slot(0x08));
    Sta(OAMTileSizeBuffer::Slot(0x0A));
    Sep(0x20);
}

// SMB3_ProcessSlidingPictureSpadeGame_Main ($239953; line 31166): the
// sliding picture's frame (the VBlank's path $40 JSLs it).
void LevelEngine::SMB3_ProcessSlidingPictureSpadeGame_Main() {
    CODE_239957();
}

// CODE_239957 ($239957; line 31171): `JMP (DATA_23995F,x)` on $1009.
void LevelEngine::CODE_239957() {
    Lda(kPicturePhase);
    Asl();
    Tax();
    DATA_23995F();
}

// DATA_23995F ($23995F; line 31177): the phase table, as the jump through it.
void LevelEngine::DATA_23995F() {
    switch (x >> 1) {
        case 0: CODE_239963(); return;
        case 1: CODE_23997B(); return;
        default: DispatchOverrun("DATA_23995F", x >> 1);
    }
}

// CODE_239963 ($239963; line 31183): the first two frames' steps.
void LevelEngine::CODE_239963() {
    Lda(kPictureStep);
    const uint8_t index = ExecutePtrAbsolute(kDATA_23996A);
    switch (index) {
        case 0: CODE_23996E(); return;
        case 1: CODE_239972(); return;
        default: DispatchOverrun("DATA_23996A", index);
    }
}

// CODE_23996E ($23996E; line 31193).
void LevelEngine::CODE_23996E() {
    IncM(kPictureStep);
}

// CODE_239972 ($239972; line 31199): on to the game, with no extra rounds.
void LevelEngine::CODE_239972() {
    IncM(kPicturePhase);
    LdaImm(0x00);
    Sta(Ram::SlidingPictureGame_NumberOfRoundsToPlay);
}

// CODE_23997B ($23997B; line 31207): the win's background animation, then
// the game's state through `JMP (DATA_239987,x)`.
void LevelEngine::CODE_23997B() {
    SMB3_HandleSlidingPictureBGWinningAnimations_Main();
    Lda(Ram::SlidingPictureGame_CurrentState);
    Asl();
    Tax();
    DATA_239987();
}

// DATA_239987 ($239987; line 31214): the state table, as the jump through it.
void LevelEngine::DATA_239987() {
    switch (x >> 1) {
        case 0: SMB3_SlidingPictureGameState00_InitializeRowRAM_Main(); return;
        case 1: SMB3_SlidingPictureGameState01_PlayGame_Main(); return;
        case 2: SMB3_SlidingPictureGameState02_FadeOut_Main(); return;
        case 3: SMB3_SlidingPictureGameState03_ExitToOverworld_Main(); return;
        case 4: SMB3_SlidingPictureGameState04_DelayXUpText_Main(); return;
        case 5: SMB3_SlidingPictureGameState05_RewardLivesAndDisplayXUpText_Main(); return;
        default: DispatchOverrun("DATA_239987", x >> 1);
    }
}

// SMB3_SlidingPictureGameState00_InitializeRowRAM_Main ($239993; line 31225).
void LevelEngine::SMB3_SlidingPictureGameState00_InitializeRowRAM_Main() {
    Stz(Ram::SlidingPictureGame_TopRowState);
    Stz(Ram::SlidingPictureGame_MiddleRowState);
    Stz(Ram::SlidingPictureGame_BottomRowState);
    Stz(Ram::SlidingPictureGame_NumberOfLivesToAward);
    LdaImm(0x70);
    Sta(Ram::SlidingPictureGame_TopRowXSpeed);
    LdaImm(0x90);
    Sta(Ram::SlidingPictureGame_MiddleRowXSpeed);
    LdaImm(0x7F);
    Sta(Ram::SlidingPictureGame_BottomRowXSpeed);
    Stz(Ram::SlidingPictureGame_BeepNoiseCounter);
    Stz(Ram::SlidingPictureGame_TopRowSubXPos);
    Stz(Ram::SlidingPictureGame_MiddleRowSubXPos);
    Stz(Ram::SlidingPictureGame_BottomRowSubXPos);
    Stz(Ram::SlidingPictureGame_TopRowXPosLo);
    Stz(Ram::SlidingPictureGame_MiddleRowXPosLo);
    Stz(Ram::SlidingPictureGame_BottomRowXPosLo);
    Stz(Ram::SlidingPictureGame_TopRowXPosHi);
    Stz(Ram::SlidingPictureGame_MiddleRowXPosHi);
    Stz(Ram::SlidingPictureGame_BottomRowXPosHi);
    LdaImm(0x30);
    Sta(Ram::SlidingPictureGame_BeepNoiseCounterOffset);
    IncM(Ram::SlidingPictureGame_CurrentState);
}

// SMB3_SlidingPictureGameState01_PlayGame_Main ($2399D5; line 31255): a
// button stops the next row still sliding (after a random delay), then
// each row runs.
void LevelEngine::SMB3_SlidingPictureGameState01_PlayGame_Main() {
    SMB3_CheckIfAXYBArePressed_Main();
    if (!C()) { CODE_239A29(); return; }
    Lda(Ram::SlidingPictureGame_TopRowState);
    if (!Z()) goto CODE_2399EF;
    IncM(Ram::SlidingPictureGame_TopRowState);
    Lda(Ram::Global_RandomByte02);
    And(0x0F);
    Ora(0x20);
    Sta(Ram::SlidingPictureGame_TopRowDelayTimer);
    CODE_239A24();
    return;
CODE_2399EF:
    Lda(Ram::SlidingPictureGame_MiddleRowState);
    if (!Z()) goto CODE_239A0B;
    Lda(Ram::SlidingPictureGame_TopRowState);
    Cmp(0x02);
    if (!C()) goto CODE_239A0B;
    IncM(Ram::SlidingPictureGame_MiddleRowState);
    Lda(Ram::Global_RandomByte03);
    And(0x1F);
    Ora(0x20);
    Sta(Ram::SlidingPictureGame_MiddleRowDelayTimer);
    CODE_239A24();
    return;
CODE_239A0B:
    Lda(Ram::SlidingPictureGame_BottomRowState);
    if (!Z()) { CODE_239A29(); return; }
    Lda(Ram::SlidingPictureGame_MiddleRowState);
    Cmp(0x02);
    if (!C()) { CODE_239A29(); return; }
    IncM(Ram::SlidingPictureGame_BottomRowState);
    Lda(Ram::Global_RandomByte04);
    And(0x3F);
    Ora(0x40);
    Sta(Ram::SlidingPictureGame_BottomRowDelayTimer);
    CODE_239A24();
}

// CODE_239A24 ($239A24; line 31292): the stop sound.
void LevelEngine::CODE_239A24() {
    LdaImm(Def::Define_SMAS_Sound0063_StepOnLevelTile);
    Sta(Ram::Global_SoundCh3);
    CODE_239A29();
}

// CODE_239A29 ($239A29; line 31295): the three rows, bottom (X = 2) first,
// each with its delay timer ticked. A row state that throws away this
// JSR's return ends the frame.
void LevelEngine::CODE_239A29() {
    LdxImm(0x02);
CODE_239A2B:
    Stx(kRowIndex);
    Lda(Ram::SlidingPictureGame_TopRowDelayTimer + x);
    if (Z()) goto CODE_239A35;
    DecM(Ram::SlidingPictureGame_TopRowDelayTimer + x);
CODE_239A35:
    CODE_239A3C();
    if (Unwound()) return;
    Dex();
    if (!N()) goto CODE_239A2B;
}

// CODE_239A3C ($239A3C; line 31308): row X's state.
void LevelEngine::CODE_239A3C() {
    Lda(Ram::SlidingPictureGame_TopRowState + x);
    const uint8_t index = ExecutePtrAbsolute(kDATA_239A43);
    switch (index) {
        case 0: SMB3_SlidingPictureRowState00_Sliding_Main(); return;
        case 1: SMB3_SlidingPictureRowState01_DelaySlidingIntoPlace_Main(); return;
        case 2: SMB3_SlidingPictureRowState02_SlowDown_Main(); return;
        case 3: SMB3_SlidingPictureRowState03_LockInPlace_Main(); return;
        case 4: SMB3_SlidingPictureRowState04_JiggleAndCheckIfPictureIsLinedUp_Main(); return;
        case 5: SMB3_SlidingPictureRowState05_CheckIfAnotherRoundShouldBegin_Main(); return;
        default: DispatchOverrun("DATA_239A43", index);
    }
}

// CODE_239A4F ($239A4F; line 31324): the bottom row beeps as it goes (every
// seventh frame); every row moves by its speed.
void LevelEngine::CODE_239A4F() {
    Cpx(0x02);
    if (!Z()) goto CODE_239A6C;
    Lda(Ram::SlidingPictureGame_BeepNoiseCounter);
    Clc();
    AdcM(Ram::SlidingPictureGame_BeepNoiseCounterOffset);
    Sta(Ram::SlidingPictureGame_BeepNoiseCounter);
    DecM(kBeepTimer);
    if (!N()) goto CODE_239A6C;
    LdaImm(0x06);
    Sta(kBeepTimer);
    LdaImm(Def::Define_SMAS_Sound0060_SelectCard);
    Sta(Ram::Global_SoundCh1);
CODE_239A6C:
    CODE_239CC5();
}

// SMB3_SlidingPictureRowState00_Sliding_Main ($239A4F; line 31323): CODE_239A4F.
void LevelEngine::SMB3_SlidingPictureRowState00_Sliding_Main() {
    CODE_239A4F();
}

// SMB3_SlidingPictureRowState01_DelaySlidingIntoPlace_Main ($239A6F; line 31343).
void LevelEngine::SMB3_SlidingPictureRowState01_DelaySlidingIntoPlace_Main() {
    Lda(Ram::SlidingPictureGame_TopRowDelayTimer + x);
    if (!Z()) { CODE_239A4F(); return; }
    IncM(Ram::SlidingPictureGame_TopRowState + x);
    CODE_239A4F();
}

// SMB3_SlidingPictureRowState02_SlowDown_Main ($239A7A; line 31353): the
// speed eases toward 0 (the bottom row's beep slows with it).
void LevelEngine::SMB3_SlidingPictureRowState02_SlowDown_Main() {
    Lda(Ram::SlidingPictureGame_TopRowXSpeed + x);
    Clc();
    Adc(0x3F);
    Cmp(0x7F);
    if (C()) goto CODE_239A8A;
    IncM(Ram::SlidingPictureGame_TopRowState + x);
    CODE_239A4F();
    return;
CODE_239A8A:
    Cpx(0x02);
    if (!Z()) goto CODE_239AA1;
    Lda(Ram::SlidingPictureGame_BeepNoiseCounterOffset);
    Cmp(0x11);
    if (!C()) goto CODE_239AA1;
    DecM(Ram::SlidingPictureGame_BeepNoiseCounterOffset);
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) goto CODE_239AA1;
    DecM(Ram::SlidingPictureGame_BeepNoiseCounterOffset);
CODE_239AA1:
    Lda(Ram::SlidingPictureGame_TopRowXSpeed + x);
    if (!N()) goto CODE_239AAF;
    Lda(Ram::SlidingPictureGame_TopRowXSpeed + x);
    Clc();
    Adc(0x04);
    Sta(Ram::SlidingPictureGame_TopRowXSpeed + x);
CODE_239AAF:
    Lda(Ram::SlidingPictureGame_TopRowXSpeed + x);
    Sec();
    Sbc(0x02);
    Sta(Ram::SlidingPictureGame_TopRowXSpeed + x);
    CODE_239A4F();
}

// SMB3_SlidingPictureRowState03_LockInPlace_Main ($239ABB; line 31391): once
// the row is near a picture's edge, snap it to the nearest $80.
void LevelEngine::SMB3_SlidingPictureRowState03_LockInPlace_Main() {
    Lda(Ram::SlidingPictureGame_TopRowXPosLo + x);
    And(0x7C);
    if (!Z()) goto CODE_239AE2;
    LdaImm(Def::Define_SMAS_Sound0063_OpenBox2);
    Sta(Ram::Global_SoundCh3);
    LdaImm(0x12);
    Sta(Ram::SlidingPictureGame_TopRowDelayTimer + x);
    Lda(Ram::SlidingPictureGame_TopRowXPosLo + x);
    Clc();
    Adc(0x20);
    And(0x80);
    Sta(Ram::SlidingPictureGame_TopRowXPosLo + x);
    Lda(Ram::SlidingPictureGame_TopRowXPosHi + x);
    Adc(0x00);
    Sta(Ram::SlidingPictureGame_TopRowXPosHi + x);
    IncM(Ram::SlidingPictureGame_TopRowState + x);
CODE_239AE2:
    CODE_239A4F();
}

// SMB3_SlidingPictureRowState04_JiggleAndCheckIfPictureIsLinedUp_Main
// ($239AE5; line 31415): the row jiggles while its timer runs, then settles
// on its picture; the bottom row's settling checks the three pictures. A
// match ends the frame with `PLA / PLA / RTS`.
void LevelEngine::SMB3_SlidingPictureRowState04_JiggleAndCheckIfPictureIsLinedUp_Main() {
    Lda(Ram::SlidingPictureGame_TopRowDelayTimer + x);
    if (!Z()) goto CODE_239B5E;
    Lda(Ram::SlidingPictureGame_TopRowXPosLo + x);
    Clc();
    Adc(0x20);
    And(0x80);
    Sta(Ram::SlidingPictureGame_TopRowXPosLo + x);
    Sta(0x00);
    Lda(Ram::SlidingPictureGame_TopRowXPosHi + x);
    Adc(0x00);
    Sta(Ram::SlidingPictureGame_TopRowXPosHi + x);
    AslM(0x00);
    Rol();
    And(0x03);
    Sta(Ram::SlidingPictureGame_TopRowImage + x);
    Cpx(0x02);
    if (!Z()) goto CODE_239B58;
    LdaImm(0x50);
    Sta(Ram::SlidingPictureGame_TopRowDelayTimer + x);
    Lda(Ram::SlidingPictureGame_TopRowImage);
    Asl();
    Tax();
    LdyImm(0x01);
CODE_239B17:
    Lda(Ram::SlidingPictureGame_MiddleRowImage + y);
    CmpM(kDATA_2199BB + x);
    if (Z()) goto CODE_239B26;
    CmpM(kDATA_2199BB + 1 + x);
    if (!Z()) goto CODE_239B53;
CODE_239B26:
    Dey();
    if (!N()) goto CODE_239B17;
    Ldx(Ram::SlidingPictureGame_TopRowImage);
    Lda(kDATA_2199C3 + x);
    Sta(Ram::SlidingPictureGame_NumberOfLivesToAward);
    CODE_2A810D();
    LdaImm(Def::LevelMusic_Victory);
    Sta(Ram::Global_MusicCh1);
    LdaImm(0x60);
    Sta(kXUpDelay);
    LdaImm(0x04);
    Sta(Ram::SlidingPictureGame_CurrentState);
    LdaImm(0xF0);
    Sta(Ram::SlidingPictureGame_XUpTextYPosLo);
    Stz(Ram::SlidingPictureGame_WaitBeforeGoingBackToOverworldTimer);
    Ldx(kRowIndex);
    DiscardCallerReturn();  // PLA / PLA / RTS
    return;
CODE_239B53:
    LdaImm(Def::Define_SMAS_Sound0063_Wrong);
    Sta(Ram::Global_SoundCh3);
CODE_239B58:
    Ldx(kRowIndex);
    IncM(Ram::SlidingPictureGame_TopRowState + x);
    return;
CODE_239B5E:
    LdyImm(0x10);
    And(0x04);
    if (!Z()) goto CODE_239B66;
    LdyImm(0xF0);
CODE_239B66:
    Tya();
    Sta(Ram::SlidingPictureGame_TopRowXSpeed + x);
    CODE_239A4F();
}

// SMB3_SlidingPictureRowState05_CheckIfAnotherRoundShouldBegin_Main
// ($239B6D; line 31488): once the bottom row's wait is over, another round
// on a button if one is left; else the fade (`PLA / PLA`, then CODE_239B8D).
void LevelEngine::SMB3_SlidingPictureRowState05_CheckIfAnotherRoundShouldBegin_Main() {
    Cpx(0x02);
    if (!Z()) return;
    Lda(Ram::SlidingPictureGame_TopRowDelayTimer + x);
    if (Z()) goto CODE_239B77;
    return;
CODE_239B77:
    Lda(Ram::SlidingPictureGame_NumberOfRoundsToPlay);
    if (Z()) goto CODE_239B8B;
    Lda(Ram::Global_ControllerHold1);
    And(0xD0);  // Start, X, Y, A, B
    if (Z()) return;
    DecM(Ram::SlidingPictureGame_NumberOfRoundsToPlay);
    LdaImm(0x00);
    Sta(Ram::SlidingPictureGame_CurrentState);
    return;
CODE_239B8B:
    DiscardCallerReturn();  // PLA / PLA, a destructive return
    CODE_239B8D();
}

// CODE_239B8D ($239B8D; line 31512): on to the fade out.
void LevelEngine::CODE_239B8D() {
    LdaImm(0x02);
    Sta(Ram::SlidingPictureGame_CurrentState);
    LdaImm(0x00);
    Sta(Ram::SlidingPictureGame_XUpTextYPosLo);
}

// SMB3_SlidingPictureGameState02_FadeOut_Main ($239B98; line 31522).
void LevelEngine::SMB3_SlidingPictureGameState02_FadeOut_Main() {
    Lda(Ram::SlidingPictureGame_XUpTextYPosLo);
    if (!Z()) goto CODE_239BA5;
    IncM(Ram::SlidingPictureGame_XUpTextYPosLo);
    CODE_29E26B();
    return;
CODE_239BA5:
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) return;
    DecM(Ram::Global_ScreenDisplayRegisterMirror);
    Lda(Ram::Global_ScreenDisplayRegisterMirror);
    if (!Z()) return;
    IncM(Ram::SlidingPictureGame_CurrentState);
}

// SMB3_SlidingPictureGameState03_ExitToOverworld_Main ($239BB5; line 31544).
void LevelEngine::SMB3_SlidingPictureGameState03_ExitToOverworld_Main() {
    LdaImm(0x01);
    Sta(0x101E);
    LdaImm(0x01);
    Sta(kFlag14);
    LdaImm(0x80);
    Sta(Ram::Global_ScreenDisplayRegisterMirror);
    LdaImm(0xC0);
    Sta(Ram::Global_CurrentVBlankRoutinePath);
    LdaImm(0x00);
    Sta(0x0427);
}

// SMB3_SlidingPictureGameState04_DelayXUpText_Main ($239BCD; line 31561).
void LevelEngine::SMB3_SlidingPictureGameState04_DelayXUpText_Main() {
    Lda(kXUpDelay);
    if (!Z()) goto CODE_239BD8;
    LdaImm(0x05);
    Sta(Ram::SlidingPictureGame_CurrentState);
    return;
CODE_239BD8:
    DecM(kXUpDelay);
}

// SMB3_SlidingPictureGameState05_RewardLivesAndDisplayXUpText_Main ($239BE1;
// line 31579): "n UP" rises to $60, then pays a life every $20 frames.
void LevelEngine::SMB3_SlidingPictureGameState05_RewardLivesAndDisplayXUpText_Main() {
    Lda(Ram::SlidingPictureGame_WaitBeforeGoingBackToOverworldTimer);
    if (Z()) goto CODE_239C14;
    DecM(Ram::SlidingPictureGame_WaitBeforeGoingBackToOverworldTimer);
    if (!Z()) goto CODE_239BEE;
    CODE_239B8D();
    return;
CODE_239BEE:
    Lda(Ram::Global_FrameCounter);
    And(0x1F);
    if (!Z()) goto CODE_239C11;
    Lda(Ram::SlidingPictureGame_RemainingLivesToAward);
    if (Z()) goto CODE_239C11;
    LdaImm(0xA0);
    Sta(Ram::SlidingPictureGame_WaitBeforeGoingBackToOverworldTimer);
    DecM(Ram::SlidingPictureGame_RemainingLivesToAward);
    LdaImm(Def::Define_SMAS_Sound0063_1up);
    Sta(Ram::Global_SoundCh3);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Level_Player_MariosLives + x);
    if (N()) goto CODE_239C11;
    IncM(Ram::Level_Player_MariosLives + x);
CODE_239C11:
    CODE_239C32();
    return;
CODE_239C14:
    DecM(Ram::SlidingPictureGame_XUpTextYPosLo);
    DecM(Ram::SlidingPictureGame_XUpTextYPosLo);
    DecM(Ram::SlidingPictureGame_XUpTextYPosLo);
    DecM(Ram::SlidingPictureGame_XUpTextYPosLo);
    Lda(Ram::SlidingPictureGame_XUpTextYPosLo);
    Cmp(0x60);
    if (C()) { CODE_239C32(); return; }
    Lda(Ram::SlidingPictureGame_NumberOfLivesToAward);
    Sta(Ram::SlidingPictureGame_RemainingLivesToAward);
    LdaImm(0x50);
    Sta(Ram::SlidingPictureGame_WaitBeforeGoingBackToOverworldTimer);
    CODE_239C32();
}

// CODE_239C32 ($239C32; line 31617): "n UP" in OAM slots $74-$79.
void LevelEngine::CODE_239C32() {
    LdaImm(0x70);
    Sta(OAMBuffer::XDisp(0x74));
    Sta(OAMBuffer::XDisp(0x77));
    LdaImm(0x7C);
    Sta(OAMBuffer::XDisp(0x75));
    Sta(OAMBuffer::XDisp(0x78));
    LdaImm(0x84);
    Sta(OAMBuffer::XDisp(0x76));
    Sta(OAMBuffer::XDisp(0x79));
    Lda(Ram::SlidingPictureGame_XUpTextYPosLo);
    Sta(OAMBuffer::YDisp(0x74));
    Sta(OAMBuffer::YDisp(0x75));
    Sta(OAMBuffer::YDisp(0x76));
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(0x77));
    Sta(OAMBuffer::YDisp(0x78));
    Sta(OAMBuffer::YDisp(0x79));
    Ldx(Ram::SlidingPictureGame_NumberOfLivesToAward);
    Lda(kDATA_239BDC - 1 + x);
    Sta(OAMBuffer::Tile(0x74));
    Ina();
    Sta(OAMBuffer::Tile(0x77));
    LdaImm(0x0C);
    Sta(OAMBuffer::Tile(0x75));
    Ina();
    Sta(OAMBuffer::Tile(0x78));
    Ina();
    Sta(OAMBuffer::Tile(0x76));
    Ina();
    Sta(OAMBuffer::Tile(0x79));
    LdaImm(0x22);
    Sta(OAMBuffer::Prop(0x74));
    Sta(OAMBuffer::Prop(0x77));
    Sta(OAMBuffer::Prop(0x75));
    Sta(OAMBuffer::Prop(0x78));
    Sta(OAMBuffer::Prop(0x76));
    Sta(OAMBuffer::Prop(0x79));
    LdaImm(0x00);
    for (uint32_t i = 0x74; i <= 0x79; ++i) Sta(OAMTileSizeBuffer::Slot(i));
}

// CODE_239CC5 ($239CC5; line 31686): row X moves by its 4.4 speed.
void LevelEngine::CODE_239CC5() {
    Lda(Ram::SlidingPictureGame_TopRowXSpeed + x);
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x01);
    Lda(Ram::SlidingPictureGame_TopRowXSpeed + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Cmp(0x08);
    if (!C()) goto CODE_239CDB;
    Ora(0xF0);
CODE_239CDB:
    Sta(0x00);
    LdyImm(0x00);
    Cmp(0x00);
    if (!N()) goto CODE_239CE4;
    Dey();
CODE_239CE4:
    Sty(0x02);
    Lda(Ram::SlidingPictureGame_TopRowSubXPos + x);
    Clc();
    AdcM(0x01);
    Sta(Ram::SlidingPictureGame_TopRowSubXPos + x);
    Lda(Ram::SlidingPictureGame_TopRowXPosLo + x);
    AdcM(0x00);
    Sta(Ram::SlidingPictureGame_TopRowXPosLo + x);
    Lda(Ram::SlidingPictureGame_TopRowXPosHi + x);
    AdcM(0x02);
    Sta(Ram::SlidingPictureGame_TopRowXPosHi + x);
}

// CODE_239D00 ($239D00; line 31725): the sliding picture's background --
// CODE_2A81A5's frame, then the picture tilemaps twice (VRAM $0080 and
// $0480; JSL CODE_239D21, then falls into it).
void LevelEngine::CODE_239D00() {
    CODE_2A81A5();
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    LdaImm(0x80);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x00);
    Sta(Reg::VRAMAddressHi);
    CODE_239D21();
    LdaImm(0x80);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x04);
    Sta(Reg::VRAMAddressHi);
    CODE_239D21();
}

// CODE_239D21 ($239D21; line 31738): $130 blank words, then the three rows'
// pictures from DATA_2282FB's tilemaps (16-bit X/Y).
void LevelEngine::CODE_239D21() {
    Rep(0x30);
    LdyImm(0x0000);
    do {
        LdaImm(0x00FC);
        Sta(Reg::WriteToVRAMPortLo);
        Sta(Reg::WriteToVRAMPortLo);
        Iny();
        Cpy(0x0130);
    } while (!Z());
    And(0x0000);
    Sep(0x30);
    Rep(0x10);
    Stz(0x01);
    Stz(0x04);
    CODE_239D40();
}

// CODE_239D40 ($239D40; line 31753): a row of pictures from VRAM $xxC0.
void LevelEngine::CODE_239D40() {
    LdaImm(0xC0);
    Sta(0x00);
    LdyImm(0x000C);
    CODE_239D47();
}

// CODE_239D47 ($239D47; line 31757): picture $04's tilemap, six words a line
// down to the row's end, then the next picture (the middle one twice).
void LevelEngine::CODE_239D47() {
    Lda(0x04);
    Asl();
    Clc();
    AdcM(0x04);
    Tax();
    Lda(kDATA_2282FB + x);
    Sta(0x0D);
    Lda(kDATA_2282FB + 1 + x);
    Sta(0x0E);
    Lda(kDATA_2282FB + 2 + x);
    Sta(0x0F);
CODE_239D60:
    Rep(0x20);
    Lda(0x00);
    Sta(Reg::VRAMAddressLo);
    LdxImm(0x0000);
    do {
        LdaLongY(0x0D);
        Sta(Reg::WriteToVRAMPortLo);
        Iny();
        Iny();
        Inx();
        Cpx(0x0006);
    } while (!Z());
    Tya();
    Clc();
    Adc(0x000C);
    Tay();
    And(0x00FF);
    Sep(0x20);
    Lda(0x00);
    Clc();
    Adc(0x20);
    if (!C()) goto CODE_239D8B;
    IncM(0x01);
CODE_239D8B:
    Sta(0x00);
    And(0xE0);
    Cmp(0x80);
    if (!Z()) goto CODE_239D60;
    Lda(0x01);
    And(0x03);
    Cmp(0x02);
    if (!Z()) goto CODE_239D60;
    DecM(0x01);
    DecM(0x01);
    Lda(0x00);
    Clc();
    Adc(0x46);
    Sta(0x00);
    Lda(0x04);
    Cmp(0x01);
    if (!Z()) goto CODE_239DB6;
    Cpy(0x015C);
    if (Z()) goto CODE_239DB6;
    LdyImm(0x000C);
    goto CODE_239D60;
CODE_239DB6:
    Lda(0x00);
    Clc();
    Adc(0x04);
    Sta(0x00);
    LdyImm(0x0000);
    Lda(0x01);
    Cmp(0x04);
    if (Z()) goto CODE_239DD5;
    IncM(0x04);
    Lda(0x04);
    Cmp(0x03);
    if (Z()) goto CODE_239DD1;
    CODE_239D47();  // BRL CODE_239D47
    return;
CODE_239DD1:
    LdaImm(0x04);
    Sta(0x01);
CODE_239DD5:
    DecM(0x04);
    if (N()) goto CODE_239DE2;
    Lda(0x04);
    Cmp(0x02);
    if (Z()) { CODE_239D40(); return; }  // CODE_239DE5: BRL CODE_239D40
    CODE_239D47();
    return;
CODE_239DE2:
    Sep(0x10);
}

// SMB3_ProcessInitializationOfCardFlipGame_Main ($239DE8; line 31852).
void LevelEngine::SMB3_ProcessInitializationOfCardFlipGame_Main() {
    CODE_239DEC();
}

// CODE_239DEC ($239DEC; line 31857).
void LevelEngine::CODE_239DEC() {
    Lda(Ram::CardFlipGame_CurrentInitializationState);
    const uint8_t index = ExecutePtrAbsolute(kDATA_239DF3);
    switch (index) {
        case 0: SMB3_CardFlipGameInitState00_ShuffleDeck_Main(); return;
        case 1: SMB3_CardFlipGameInitState01_BufferCardStripeImages_Main(); return;
        case 2: SMB3_CardFlipGameInitState02_InitializeRAM_Main(); return;
        default: DispatchOverrun("DATA_239DF3", index);
    }
}

// SMB3_CardFlipGameInitState00_ShuffleDeck_Main ($239DF9; line 31869): a
// new deck, shuffled, unless the last game's is still being played.
void LevelEngine::SMB3_CardFlipGameInitState00_ShuffleDeck_Main() {
    Lda(Ram::Global_DontShuffleCardGameDeckFlag);
    if (!Z()) goto CODE_239E0F;
    LdyImm(0x11);
    do {
        Lda(kDATA_219A1C + y);
        Sta(Ram::Global_CardFlipGameCardContentsTable + y);
        Dey();
    } while (!N());
    CODE_239FE6();
    IncM(Ram::Global_DontShuffleCardGameDeckFlag);
CODE_239E0F:
    IncM(Ram::CardFlipGame_CurrentInitializationState);
    LdaImm(0x11);
    Sta(Ram::CardFlipGame_CursorPosIndex);
}

// SMB3_CardFlipGameInitState01_BufferCardStripeImages_Main ($239E18; line
// 31890): one card a frame, $11 down to 0, face up or down.
void LevelEngine::SMB3_CardFlipGameInitState01_BufferCardStripeImages_Main() {
    Ldy(Ram::CardFlipGame_CursorPosIndex);
    Sty(0x0A);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    And(0x80);
    if (!Z()) goto CODE_239E2A;
    SMB3_BufferCardFlipGameFaceDownCardStripeImage_Main();
    CODE_239E2D();
    return;
CODE_239E2A:
    SMB3_BufferCardFlipGameFaceUpCardStripeImage_Main();
    CODE_239E2D();
}

// CODE_239E2D ($239E2D; line 31902).
void LevelEngine::CODE_239E2D() {
    DecM(Ram::CardFlipGame_CursorPosIndex);
    if (!N()) return;
    IncM(Ram::CardFlipGame_CurrentInitializationState);
}

// SMB3_CardFlipGameInitState02_InitializeRAM_Main ($239E36; line 31912).
void LevelEngine::SMB3_CardFlipGameInitState02_InitializeRAM_Main() {
    IncM(Ram::CardFlipGame_CurrentInitializationState);
    LdyImm(0x19);
    do {
        LdaImm(0x00);
        Sta(Ram::Global_ScratchRAM7E1026 + y);
        Dey();
    } while (!N());
    LdyImm(0x03);
    do {
        LdaImm(0xFF);
        Sta(0x1037 + y);
        Dey();
    } while (!N());
    LdaImm(0x20);
    Sta(0x1032);
    LdaImm(0xDA);
    Sta(0x1033);
    LdaImm(0xCE);
    Sta(0x103B);
    LdaImm(0x01);
    Sta(Ram::CardFlipGame_RemainingTries);
}

// SMB3_ProcessCardFlipSpadeGame_Main ($239E62; line 31940): the card game's
// frame -- a coin a frame from a coin prize, then the state.
void LevelEngine::SMB3_ProcessCardFlipSpadeGame_Main() {
    Lda(Ram::CardFlipGame_CoinsToGive);
    if (Z()) goto CODE_239E72;
    IncM(Ram::Global_CoinsToGive);
    LdaImm(0x0A);
    Sta(Ram::Global_PointsToGiveLo);
    DecM(Ram::CardFlipGame_CoinsToGive);
CODE_239E72:
    CODE_239E76();
}

// CODE_239E76 ($239E76; line 31952).
void LevelEngine::CODE_239E76() {
    Lda(Ram::CardFlipGame_CurrentState);
    const uint8_t index = ExecutePtrAbsolute(kDATA_239E7D);
    switch (index) {
        case 0: SMB3_CardFlipGameState00_Normal_Main(); return;
        case 1: SMB3_CardFlipGameState01_InitializeCardFlip_Main(); return;
        case 2: SMB3_CardFlipGameState02_CardFlipAnimation_Main(); return;
        case 3: SMB3_CardFlipGameState03_CheckForMatch_Main(); return;
        case 4: SMB3_CardFlipGameState04_GivePrizeAndDoWinAnimation_Main(); return;
        case 5: SMB3_CardFlipGameState05_InitializeFailedMatch_Main(); return;
        case 6: SMB3_CardFlipGameState06_ExitToOverworld_Main(); return;
        case 7: SMB3_CardFlipGameState07_WaitAfterFailedMatch_Main(); return;
        case 8: SMB3_CardFlipGameState08_FlipCardOverAgain_Main(); return;
        default: DispatchOverrun("DATA_239E7D", index);
    }
}

// SMB3_CardFlipGameState00_Normal_Main ($239E8F; line 31970).
void LevelEngine::SMB3_CardFlipGameState00_Normal_Main() {
    SMB3_HandleCardFlipCursorMovement_Main();
    SMB3_DrawCardFlipCursor_Main();
    Stz(kCardBorderCycle);
}

// SMB3_CardFlipGameState01_InitializeCardFlip_Main ($239E99; line 31980): a
// face-down card starts flipping; a face-up one goes back to state 0.
void LevelEngine::SMB3_CardFlipGameState01_InitializeCardFlip_Main() {
    Ldy(Ram::CardFlipGame_CursorPosIndex);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    And(0x80);
    if (!Z()) goto CODE_239EC0;
    LdaImm(0x04);
    Sta(Ram::CardFlipGame_CardFlipAnimationFrame);
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Sta(0x0A);
    CODE_23A1C0();
    LdaImm(0x00);
    Sta(Ram::CardFlipGame_CardFlipAnimationTimer);
    IncM(Ram::CardFlipGame_CurrentState);
    LdaImm(Def::Define_SMAS_Sound0060_SelectCard);
    Sta(Ram::Global_SoundCh1);
    SMB3_CardFlipGameState02_CardFlipAnimation_Main();
    return;
CODE_239EC0:
    DecM(Ram::CardFlipGame_CurrentState);
}

// SMB3_CardFlipGameState02_CardFlipAnimation_Main ($239EC4; line 32005).
void LevelEngine::SMB3_CardFlipGameState02_CardFlipAnimation_Main() {
    Lda(Ram::CardFlipGame_CardFlipAnimationTimer);
    if (Z()) goto CODE_239ECD;
    DecM(Ram::CardFlipGame_CardFlipAnimationTimer);
    return;
CODE_239ECD:
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Sta(0x0A);
    SMB3_DrawFlippingCardFlipGameCard_Main();
    DecM(Ram::CardFlipGame_CardFlipAnimationFrame);
    Lda(Ram::CardFlipGame_CardFlipAnimationFrame);
    Cmp(0xFE);
    if (!Z()) goto CODE_239EEA;
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Sta(0x0A);
    SMB3_BufferCardFlipGameFaceUpCardStripeImage_Main();
    IncM(Ram::CardFlipGame_CurrentState);
CODE_239EEA:
    LdaImm(0x04);
    Sta(Ram::CardFlipGame_CardFlipAnimationTimer);
}

// SMB3_CardFlipGameState03_CheckForMatch_Main ($239EF0; line 32032).
void LevelEngine::SMB3_CardFlipGameState03_CheckForMatch_Main() {
    IncM(Ram::CardFlipGame_NumberOfCardsFlipped);
    CODE_23A20B();
}

// SMB3_CardFlipGameState04_GivePrizeAndDoWinAnimation_Main ($239EF7; line
// 32041): the prize on the first frame, then $50 frames of border palette;
// nine matches end the game.
void LevelEngine::SMB3_CardFlipGameState04_GivePrizeAndDoWinAnimation_Main() {
    Ldy(Ram::CardFlipGame_CursorPosIndex);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    Ora(0x80);
    Sta(Ram::Global_CardFlipGameCardContentsTable + y);
    LdaImm(0x04);
    Sta(Ram::CardFlipGame_CurrentState);
    Lda(Ram::CardFlipGame_BorderPaletteAnimationTimer);
    if (!Z()) goto CODE_239F12;
    SMB3_DetermineCardFlipPrizeForCorrectMatch_Main();
    IncM(Ram::Global_NumberOfCardGameMatches);
CODE_239F12:
    IncM(Ram::CardFlipGame_BorderPaletteAnimationTimer);
    Lda(Ram::CardFlipGame_BorderPaletteAnimationTimer);
    Cmp(0x51);
    if (Z()) goto CODE_239F20;
    SMB3_CyclePaletteOfCardFlipGameBorder_Main();
    return;
CODE_239F20:
    Stz(Ram::CardFlipGame_CurrentState);
    Stz(Ram::CardFlipGame_BorderPaletteAnimationTimer);
    LdyImm(0x00);
    CODE_23A4B0();
    Stz(kCardBorderCycle);
    Lda(Ram::Global_NumberOfCardGameMatches);
    Cmp(0x09);
    if (!Z()) return;
    LdaImm(0x06);
    Sta(Ram::CardFlipGame_CurrentState);
    LdaImm(0x40);
    Sta(Ram::CardFlipGame_DelayTimer);
    Stz(Ram::Global_DontShuffleCardGameDeckFlag);
    Stz(Ram::Global_NumberOfCardGameMatches);
}

// SMB3_CardFlipGameState05_InitializeFailedMatch_Main ($239F46; line 32082):
// both cards to turn back over ($0B = 1, 0: this card, then the first); a
// second miss ends the game.
void LevelEngine::SMB3_CardFlipGameState05_InitializeFailedMatch_Main() {
    LdaImm(0x00);
    Sta(Ram::CardFlipGame_CardFlipAnimationFrame);
    LdaImm(0x01);
    Sta(0x0B);
    IncM(Ram::CardFlipGame_CurrentState);
    IncM(Ram::CardFlipGame_CurrentState);
    LdaImm(0x40);
    Sta(Ram::CardFlipGame_DelayTimer);
    Ldy(Ram::CardFlipGame_CursorPosIndex);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    And(0x7F);
    Sta(Ram::Global_CardFlipGameCardContentsTable + y);
    Ldy(Ram::CardFlipGame_FirstCardFlippedIndex);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    And(0x7F);
    Sta(Ram::Global_CardFlipGameCardContentsTable + y);
    LdaImm(Def::Define_SMAS_Sound0063_Wrong);
    Sta(Ram::Global_SoundCh3);
    DecM(Ram::CardFlipGame_RemainingTries);
    if (!N()) return;
    DecM(Ram::CardFlipGame_CurrentState);
}

// SMB3_CardFlipGameState06_ExitToOverworld_Main ($239F7E; line 32111).
void LevelEngine::SMB3_CardFlipGameState06_ExitToOverworld_Main() {
    DecM(Ram::CardFlipGame_DelayTimer);
    if (!N()) return;
    IncM(kFlag14);
}

// SMB3_CardFlipGameState07_WaitAfterFailedMatch_Main ($239F86; line 32122):
// the wait, then card $0B's flip back starts; falls into state 8.
void LevelEngine::SMB3_CardFlipGameState07_WaitAfterFailedMatch_Main() {
    Lda(Ram::CardFlipGame_DelayTimer);
    if (Z()) goto CODE_239F8F;
    DecM(Ram::CardFlipGame_DelayTimer);
    return;
CODE_239F8F:
    LdaImm(0x00);
    Sta(Ram::CardFlipGame_CardFlipAnimationFrame);
    Ldy(0x0B);
    Lda(Ram::CardFlipGame_CursorPosIndex + y);  // $1028 or, for $0B = 1, $1029
    Sta(0x0A);
    CODE_23A1C0();
    IncM(Ram::CardFlipGame_CurrentState);
    LdaImm(0x00);
    Sta(Ram::CardFlipGame_CardFlipAnimationTimer);
    SMB3_CardFlipGameState08_FlipCardOverAgain_Main();
}

// SMB3_CardFlipGameState08_FlipCardOverAgain_Main ($239FA6; line 32140).
void LevelEngine::SMB3_CardFlipGameState08_FlipCardOverAgain_Main() {
    Lda(Ram::CardFlipGame_CardFlipAnimationTimer);
    if (Z()) { CODE_239FAF(); return; }
    DecM(Ram::CardFlipGame_CardFlipAnimationTimer);
}

// CODE_239FAF ($239FAF; line 32146): a flip frame; the last one lays the
// card face down, then the other card (state 7) or back to state 0.
void LevelEngine::CODE_239FAF() {
    Ldy(0x0B);
    Lda(Ram::CardFlipGame_CursorPosIndex + y);
    Sta(0x0A);
    SMB3_DrawFlippingCardFlipGameCard_Main();
    IncM(Ram::CardFlipGame_CardFlipAnimationFrame);
    Lda(Ram::CardFlipGame_CardFlipAnimationFrame);
    Cmp(0x06);
    if (!C()) goto CODE_239FE0;
    Ldy(0x0B);
    Lda(Ram::CardFlipGame_CursorPosIndex + y);
    Sta(0x0A);
    SMB3_BufferCardFlipGameFaceDownCardStripeImage_Main();
    DecM(0x0B);
    if (!N()) goto CODE_239FD7;
    LdaImm(0x00);
    Sta(Ram::CardFlipGame_CurrentState);
    return;
CODE_239FD7:
    LdaImm(0x02);
    Sta(Ram::CardFlipGame_DelayTimer);
    DecM(Ram::CardFlipGame_CurrentState);
    return;
CODE_239FE0:
    LdaImm(0x04);
    Sta(Ram::CardFlipGame_CardFlipAnimationTimer);
}

// CODE_239FE6 ($239FE6; line 32178): the shuffle, three passes of a
// rotation by GetRand's A (which is only ever 0 or 2) and a swap of card 0
// with cards 5 and $0A (the `DEX / DEX / BPL` loop runs once: retail).
void LevelEngine::CODE_239FE6() {
    LdaImm(0x02);
    Sta(0x0A);
CODE_239FEA:
    SMB3_GetRand_Main();
    And(0x1F);
    Tay();
    do {
        Lda(Ram::Global_CardFlipGameCardContentsTable + 0x0E);
        Sta(0x0B);
        LdxImm(0x0D);
        do {
            Lda(Ram::Global_CardFlipGameCardContentsTable + x);
            Sta(Ram::Global_CardFlipGameCardContentsTable + 0x01 + x);
            Dex();
        } while (!N());
        Lda(0x0B);
        Sta(Ram::Global_CardFlipGameCardContentsTable);
        Dey();
    } while (!N());
    LdxImm(0x00);
    do {
        Lda(Ram::Global_CardFlipGameCardContentsTable + x);
        Sta(0x0B);
        Lda(Ram::Global_CardFlipGameCardContentsTable + 0x05 + x);
        Sta(Ram::Global_CardFlipGameCardContentsTable + x);
        Lda(Ram::Global_CardFlipGameCardContentsTable + 0x0A + x);
        Sta(Ram::Global_CardFlipGameCardContentsTable + 0x05 + x);
        Lda(0x0B);
        Sta(Ram::Global_CardFlipGameCardContentsTable + 0x0A + x);
        Dex();
        Dex();
    } while (!N());
    DecM(0x0A);
    if (!N()) goto CODE_239FEA;
}

// SMB3_BufferCardFlipGameFaceUpCardStripeImage_Main ($23A02A; line 32218):
// card $0A's face-up stripe image (five rows at its VRAM address, its
// picture tiles, a coin card's extra tiles) and the flip sprites hidden.
void LevelEngine::SMB3_BufferCardFlipGameFaceUpCardStripeImage_Main() {
    Rep(0x20);
    LdyImm(0x3A);
    do {
        Lda(kDATA_219AC3 + y);
        Sta(StripeImageUploadTable::LowByte(0x00) + y);
        Dey();
        Dey();
    } while (!N());
    Lda(0x0A);
    And(0x00FF);
    Asl();
    Tay();
    Lda(kDATA_219A2E + y);
    Sta(kCardVramAddress);
    LdyImm(0x00);
    LdxImm(0x04);
    do {
        Lda(kCardVramAddress);
        Sta(StripeImageUploadTable::LowByte(0x00) + y);
        Sep(0x20);
        Tya();
        Clc();
        Adc(0x0C);
        Tay();
        Lda(kCardVramAddress + 1);
        Clc();
        Adc(0x20);
        Sta(kCardVramAddress + 1);
        Lda(kCardVramAddress);
        Adc(0x00);
        Sta(kCardVramAddress);
        Rep(0x20);
        Dex();
    } while (!N());
    Sep(0x20);
    Ldy(0x0A);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    And(0x7F);
    Sta(0x0B);
    Asl();
    Asl();
    Asl();
    Tay();
    Rep(0x20);
    Lda(kDATA_219A52 + y);
    Sta(StripeImageUploadTable::LowByte(0x09));
    Iny();
    Iny();
    Lda(kDATA_219A52 + y);
    Sta(StripeImageUploadTable::LowByte(0x0A));
    Iny();
    Iny();
    Lda(kDATA_219A52 + y);
    Sta(StripeImageUploadTable::LowByte(0x0F));
    Iny();
    Iny();
    Lda(kDATA_219A52 + y);
    Sta(StripeImageUploadTable::LowByte(0x10));
    LdaImm(0xFFFF);
    Sta(StripeImageUploadTable::LowByte(0x1E));
    Sep(0x20);
    LdaImm(0x3C);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x0B);
    Cmp(0x03);
    if (!C()) goto CODE_23A0BF;
    Sec();
    Sbc(0x03);
    Asl();
    Tay();
    Lda(kDATA_219A87 + y);
    Sta(StripeImageUploadTable::LowByte(0x15));
    Lda(kDATA_219A8D + y);
    Sta(StripeImageUploadTable::LowByte(0x16));
CODE_23A0BF:
    LdaImm(0xF0);
    for (uint32_t i = 0x07; i <= 0x0E; ++i) Sta(OAMBuffer::YDisp(i));
}

// SMB3_BufferCardFlipGameFaceDownCardStripeImage_Main ($23A0DA; line 32309).
void LevelEngine::SMB3_BufferCardFlipGameFaceDownCardStripeImage_Main() {
    Rep(0x20);
    LdyImm(0x3A);
    do {
        Lda(kDATA_219B3D + y);
        Sta(StripeImageUploadTable::LowByte(0x00) + y);
        Dey();
        Dey();
    } while (!N());
    Lda(0x0A);
    And(0x00FF);
    Asl();
    Tay();
    Lda(kDATA_219A2E + y);
    Sta(kCardVramAddress);
    LdyImm(0x00);
    LdxImm(0x04);
    do {
        Lda(kCardVramAddress);
        Sta(StripeImageUploadTable::LowByte(0x00) + y);
        Sep(0x20);
        Tya();
        Clc();
        Adc(0x0C);
        Tay();
        Lda(kCardVramAddress + 1);
        Clc();
        Adc(0x20);
        Sta(kCardVramAddress + 1);
        Lda(kCardVramAddress);
        Adc(0x00);
        Sta(kCardVramAddress);
        Rep(0x20);
        Dex();
    } while (!N());
    LdaImm(0xFFFF);
    Sta(StripeImageUploadTable::LowByte(0x1E));
    Sep(0x20);
    LdaImm(0x3C);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    LdaImm(0xF0);
    for (uint32_t i = 0x07; i <= 0x0E; ++i) Sta(OAMBuffer::YDisp(i));
}

// CODE_23A1C0 ($23A1C0; line 32429): card $0A's blank (mid-flip) stripe image.
void LevelEngine::CODE_23A1C0() {
    Rep(0x20);
    LdyImm(0x3C);
    do {
        Lda(kDATA_219AFF + y);
        Sta(StripeImageUploadTable::LowByte(0x00) + y);
        Dey();
        Dey();
    } while (!N());
    Lda(0x0A);
    And(0x00FF);
    Asl();
    Tay();
    Lda(kDATA_219A2E + y);
    Sta(kCardVramAddress);
    LdaImm(0x003C);
    Sta(Ram::Global_StripeImageUploadIndexLo);
    LdyImm(0x00);
    LdxImm(0x04);
    do {
        Lda(kCardVramAddress);
        Sta(StripeImageUploadTable::LowByte(0x00) + y);
        Sep(0x20);
        Tya();
        Clc();
        Adc(0x0C);
        Tay();
        Lda(kCardVramAddress + 1);
        Clc();
        Adc(0x20);
        Sta(kCardVramAddress + 1);
        Lda(kCardVramAddress);
        Adc(0x00);
        Sta(kCardVramAddress);
        Rep(0x20);
        Dex();
    } while (!N());
    Sep(0x20);
}

// CODE_23A20B ($23A20B; line 32471): the first card of a pair is kept; the
// second matches it (card 8, the star, matches anything), or starts the
// miss (state 5).
void LevelEngine::CODE_23A20B() {
    Lda(Ram::CardFlipGame_NumberOfCardsFlipped);
    And(0x01);
    if (!Z()) { CODE_23A24B(); return; }
    Ldy(Ram::CardFlipGame_CursorPosIndex);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    CmpM(Ram::CardFlipGame_ContentsOfFirstCardFlipped);
    if (Z()) { CODE_23A265(); return; }
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    Cmp(0x08);
    if (!Z()) goto CODE_23A22A;
    Lda(Ram::CardFlipGame_ContentsOfFirstCardFlipped);
    CODE_23A239();
    return;
CODE_23A22A:
    Lda(Ram::CardFlipGame_ContentsOfFirstCardFlipped);
    Cmp(0x08);
    if (!Z()) { CODE_23A23F(); return; }
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    Ora(0x80);
    Ldy(Ram::CardFlipGame_FirstCardFlippedIndex);
    CODE_23A239();
}

// CODE_23A239 ($23A239; line 32492).
void LevelEngine::CODE_23A239() {
    Sta(Ram::Global_CardFlipGameCardContentsTable + y);
    CODE_23A265();
}

// CODE_23A23F ($23A23F; line 32496): no match -- state 5 after $30 frames.
void LevelEngine::CODE_23A23F() {
    IncM(Ram::CardFlipGame_CurrentState);
    IncM(Ram::CardFlipGame_CurrentState);
    LdaImm(0x30);
    Sta(Ram::CardFlipGame_DelayTimer);
}

// CODE_23A24B ($23A24B; line 32503): the pair's first card, left face up.
void LevelEngine::CODE_23A24B() {
    Ldy(Ram::CardFlipGame_CursorPosIndex);
    Sty(Ram::CardFlipGame_FirstCardFlippedIndex);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    Sta(Ram::CardFlipGame_ContentsOfFirstCardFlipped);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    Ora(0x80);
    Sta(Ram::Global_CardFlipGameCardContentsTable + y);
    LdaImm(0x00);
    Sta(Ram::CardFlipGame_CurrentState);
}

// CODE_23A265 ($23A265; line 32515): a match (state 4).
void LevelEngine::CODE_23A265() {
    IncM(Ram::CardFlipGame_CurrentState);
}

// SMB3_HandleCardFlipCursorMovement_Main ($23A269; line 32522): a button
// picks the card (state 1); the d-pad moves over the 6x3 grid, wrapping.
void LevelEngine::SMB3_HandleCardFlipCursorMovement_Main() {
    Lda(Ram::CardFlipGame_DelayTimer);
    if (Z()) goto CODE_23A272;
    DecM(Ram::CardFlipGame_DelayTimer);
    return;
CODE_23A272:
    SMB3_CheckIfAXYBArePressed_Main();
    if (!C()) goto CODE_23A27B;
    IncM(Ram::CardFlipGame_CurrentState);
    return;
CODE_23A27B:
    Lda(Ram::Global_ControllerHold1);
    And(0x0F);  // the d-pad
    if (Z()) return;
    LdaImm(0x08);
    Sta(Ram::CardFlipGame_DelayTimer);
    LdaImm(Def::Define_SMAS_Sound0063_Coin);
    Sta(Ram::Global_SoundCh3);
    Lda(Ram::Global_ControllerHold1);
    And(Joy::DPadU >> 8);
    if (Z()) goto CODE_23A2A5;
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Sec();
    Sbc(0x06);
    Sta(Ram::CardFlipGame_CursorPosIndex);
    if (C()) goto CODE_23A2A5;
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Clc();
    Adc(0x12);
    Sta(Ram::CardFlipGame_CursorPosIndex);
CODE_23A2A5:
    Lda(Ram::Global_ControllerHold1);
    And(Joy::DPadD >> 8);
    if (Z()) goto CODE_23A2C4;
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Clc();
    Adc(0x06);
    Sta(Ram::CardFlipGame_CursorPosIndex);
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Cmp(0x12);
    if (!C()) goto CODE_23A2C4;
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Sec();
    Sbc(0x12);
    Sta(Ram::CardFlipGame_CursorPosIndex);
CODE_23A2C4:
    Lda(Ram::Global_ControllerHold1);
    And(Joy::DPadR >> 8);
    if (Z()) goto CODE_23A2D9;
    IncM(Ram::CardFlipGame_CursorPosIndex);
    Lda(Ram::CardFlipGame_CursorPosIndex);
    Cmp(0x12);
    if (!C()) goto CODE_23A2D9;
    LdaImm(0x00);
    Sta(Ram::CardFlipGame_CursorPosIndex);
CODE_23A2D9:
    Lda(Ram::Global_ControllerHold1);
    And(Joy::DPadL >> 8);
    if (Z()) return;
    DecM(Ram::CardFlipGame_CursorPosIndex);
    if (!N()) return;
    LdaImm(0x11);
    Sta(Ram::CardFlipGame_CursorPosIndex);
}

// CODE_23A2EA ($23A2EA; line 32593): one cursor tile X at ($1026, $1027)
// into OAM slot Y/4 + 1; Y += 4, X += 1.
void LevelEngine::CODE_23A2EA() {
    Lda(Ram::Global_ScratchRAM7E1026);
    Sta(OAMBuffer::XDisp(0x01) + y);
    Lda(Ram::Global_ScratchRAM7E1027);
    Sta(OAMBuffer::YDisp(0x01) + y);
    Lda(kDATA_2199CE + x);
    Sta(OAMBuffer::Tile(0x01) + y);
    Lda(kDATA_2199D4 + x);
    Sta(OAMBuffer::Prop(0x01) + y);
    Tya();
    Clc();
    Adc(0x04);
    Tay();
    Inx();
}

// SMB3_DrawCardFlipCursor_Main ($23A309; line 32610): the cursor's six
// 16x16 tiles, three rows of two, around the card.
void LevelEngine::SMB3_DrawCardFlipCursor_Main() {
    Ldx(Ram::CardFlipGame_CursorPosIndex);
    Lda(kDATA_2199DA + x);
    Sta(Ram::Global_ScratchRAM7E1026);
    Sta(Ram::Global_ScratchRAM7E102A);
    Lda(kDATA_2199EC + x);
    Sta(Ram::Global_ScratchRAM7E1027);
    LdxImm(0x00);
    LdyImm(0x00);
    do {
        CODE_23A2EA();
        Lda(Ram::Global_ScratchRAM7E1026);
        Clc();
        Adc(0x10);
        Sta(Ram::Global_ScratchRAM7E1026);
        Cpx(0x02);
    } while (!C());
    Lda(Ram::Global_ScratchRAM7E1027);
    Clc();
    Adc(0x10);
    Sta(Ram::Global_ScratchRAM7E1027);
    Lda(Ram::Global_ScratchRAM7E102A);
    Sta(Ram::Global_ScratchRAM7E1026);
    CODE_23A2EA();
    Lda(Ram::Global_ScratchRAM7E1026);
    Clc();
    Adc(0x10);
    Sta(Ram::Global_ScratchRAM7E1026);
    CODE_23A2EA();
    Lda(Ram::Global_ScratchRAM7E1027);
    Clc();
    Adc(0x10);
    Sta(Ram::Global_ScratchRAM7E1027);
    Lda(Ram::Global_ScratchRAM7E102A);
    Sta(Ram::Global_ScratchRAM7E1026);
    do {
        CODE_23A2EA();
        Lda(Ram::Global_ScratchRAM7E1026);
        Clc();
        Adc(0x10);
        Sta(Ram::Global_ScratchRAM7E1026);
        Cpx(0x06);
    } while (!C());
    Sty(Ram::CardFlipGame_CardOAMIndex);
    Rep(0x20);
    LdaImm(0x0202);
    Sta(OAMTileSizeBuffer::Slot(0x00));
    Sta(OAMTileSizeBuffer::Slot(0x02));
    Sta(OAMTileSizeBuffer::Slot(0x04));
    Sta(OAMTileSizeBuffer::Slot(0x06));
    Sep(0x20);
}

// SMB3_DrawFlippingCardFlipGameCard_Main ($23A383; line 32667): card $0A mid
// flip, four rows of two 8x8 tiles from OAM slot CardOAMIndex/4 + 1.
void LevelEngine::SMB3_DrawFlippingCardFlipGameCard_Main() {
    Ldx(0x0A);
    Lda(kDATA_2199DA + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Global_ScratchRAM7E1026);
    Sta(Ram::Global_ScratchRAM7E102A);
    Lda(kDATA_2199EC + x);
    Clc();
    Adc(0x08);
    Sta(Ram::Global_ScratchRAM7E1027);
    LdxImm(0x00);
    Ldy(Ram::CardFlipGame_CardOAMIndex);
    CODE_23A39F();
}

// CODE_23A39F ($23A39F; line 32681): tile pair X (a pair of vertically
// stacked 8x8s; Y steps through the entries' bytes), then the next; after
// the fourth, the flips and the small tile size.
void LevelEngine::CODE_23A39F() {
    Lda(Ram::Global_ScratchRAM7E1026);
    Sta(OAMBuffer::XDisp(0x01) + y);
    Sta(OAMBuffer::XDisp(0x02) + y);
    Iny();
    Lda(Ram::Global_ScratchRAM7E1027);
    Sta(OAMBuffer::XDisp(0x01) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::XDisp(0x02) + y);
    Iny();
    CODE_23A439();
    Sta(OAMBuffer::XDisp(0x01) + y);
    Cpx(0x02);
    if (!C()) goto CODE_23A3C7;
    Lda(0x00);
    Sta(OAMBuffer::XDisp(0x02) + y);
    goto CODE_23A3CB;
CODE_23A3C7:
    Ina();
    Sta(OAMBuffer::XDisp(0x02) + y);
CODE_23A3CB:
    Iny();
    LdaImm(0x00);
    LdaImm(0x0C);
    Sta(OAMBuffer::XDisp(0x01) + y);
    Sta(OAMBuffer::XDisp(0x02) + y);
    Tya();
    Clc();
    Adc(0x05);
    Tay();
    Inx();
    Cpx(0x04);
    if (C()) goto CODE_23A400;
    Lda(Ram::Global_ScratchRAM7E1026);
    Clc();
    Adc(0x08);
    Sta(Ram::Global_ScratchRAM7E1026);
    Txa();
    And(0x01);
    if (!Z()) goto CODE_23A3FD;
    Lda(Ram::Global_ScratchRAM7E1027);
    Clc();
    Adc(0x10);
    Sta(Ram::Global_ScratchRAM7E1027);
    Lda(Ram::Global_ScratchRAM7E102A);
    Sta(Ram::Global_ScratchRAM7E1026);
CODE_23A3FD:
    CODE_23A39F();  // JMP CODE_23A39F
    return;
CODE_23A400:
    Lda(OAMBuffer::Prop(0x09));
    Ora(0x40);
    Sta(OAMBuffer::Prop(0x09));
    Lda(OAMBuffer::Prop(0x0A));
    Ora(0x40);
    Sta(OAMBuffer::Prop(0x0A));
    Lda(OAMBuffer::Prop(0x0C));
    Ora(0x80);
    Sta(OAMBuffer::Prop(0x0C));
    Lda(OAMBuffer::Prop(0x0D));
    Ora(0x40);
    Sta(OAMBuffer::Prop(0x0D));
    Lda(OAMBuffer::Prop(0x0E));
    Ora(0xC0);
    Sta(OAMBuffer::Prop(0x0E));
    Rep(0x20);
    Stz(OAMTileSizeBuffer::Slot(0x07));
    Stz(OAMTileSizeBuffer::Slot(0x09));
    Stz(OAMTileSizeBuffer::Slot(0x0B));
    Stz(OAMTileSizeBuffer::Slot(0x0D));
    Sep(0x20);
}

// CODE_23A439 ($23A439; line 32756): pair X's tile for this animation frame
// (in A; the top pairs' also into $00). Uses $0A for X, so the card index
// there is lost (retail; the callers reload it).
void LevelEngine::CODE_23A439() {
    Stx(0x0A);
    Ldx(Ram::CardFlipGame_CardFlipAnimationFrame);
    Lda(kDATA_219A17 + x);
    Clc();
    AdcM(0x0A);
    Tax();
    Lda(kDATA_219A03 + x);
    Ldx(0x0A);
    Cpx(0x02);
    if (C()) return;
    Sta(0x00);
}

// SMB3_DetermineCardFlipPrizeForCorrectMatch_Main ($23A454; line 32779): a
// 1-up, 10 or 20 coins, or a power-up into the reserve.
void LevelEngine::SMB3_DetermineCardFlipPrizeForCorrectMatch_Main() {
    Ldy(Ram::CardFlipGame_CursorPosIndex);
    Lda(Ram::Global_CardFlipGameCardContentsTable + y);
    And(0x0F);
    Sta(0x0C);
    Cmp(0x03);
    if (!Z()) goto CODE_23A46F;
    Ldx(Ram::Level_Player_CurrentCharacter);
    IncM(Ram::Level_Player_MariosLives + x);
    LdaImm(Def::Define_SMAS_Sound0063_1up);
    Sta(Ram::Global_SoundCh3);
    return;  // BNE, always taken
CODE_23A46F:
    Cmp(0x04);
    if (!C()) goto CODE_23A48A;
    LdyImm(0x0A);
    Cmp(0x04);
    if (Z()) goto CODE_23A47B;
    LdyImm(0x14);
CODE_23A47B:
    Tya();
    Clc();
    AdcM(Ram::CardFlipGame_CoinsToGive);
    Sta(Ram::CardFlipGame_CoinsToGive);
    LdaImm(Def::Define_SMAS_Sound0063_Coin);
    Sta(Ram::Global_SoundCh3);
    return;  // BNE, always taken
CODE_23A48A:
    Lda(0x0C);
    Cmp(0x03);
    if (C()) return;
    Tax();
    Lda(kDATA_23A451 + x);
    SMB3_AddNewItemToReserveInventory_Main();
    LdaImm(Def::Define_SMAS_Sound0063_Correct);
    Sta(Ram::Global_SoundCh3);
}

// SMB3_CyclePaletteOfCardFlipGameBorder_Main ($23A49F; line 32824).
void LevelEngine::SMB3_CyclePaletteOfCardFlipGameBorder_Main() {
    Lda(Ram::CardFlipGame_BorderPaletteAnimationTimer);
    Dea();
    Pha();
    And(0x06);
    Tay();
    Pla();
    And(0x18);
    Lsr();
    Lsr();
    Lsr();
    Sta(kCardBorderCycle);
    CODE_23A4B0();
}

// CODE_23A4B0 ($23A4B0; line 32837): the border's six colours, step Y.
void LevelEngine::CODE_23A4B0() {
    Rep(0x20);
    Lda(kDATA_219A93 + y);
    Sta(PaletteMirror::LowByte(0x43));
    Lda(kDATA_219A9B + y);
    Sta(PaletteMirror::LowByte(0x49));
    Lda(kDATA_219AA3 + y);
    Sta(PaletteMirror::LowByte(0x4A));
    Lda(kDATA_219AAB + y);
    Sta(PaletteMirror::LowByte(0x4B));
    Lda(kDATA_219AB3 + y);
    Sta(PaletteMirror::LowByte(0x4C));
    Lda(kDATA_219ABB + y);
    Sta(PaletteMirror::LowByte(0x4E));
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
}

// SMB3_CheckIfAXYBArePressed_Main ($23A4DC; line 32858): carry set on a new
// B/Y press, or A/X on the current player's pad. Leaves X = the player.
void LevelEngine::SMB3_CheckIfAXYBArePressed_Main() {
    Lda(Ram::Global_ControllerPress1);
    And(0xC0);  // (Y | B) >> 8
    if (!Z()) goto CODE_23A4EC;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerPress2P1 + x);
    And(0xC0);  // X | A
    if (Z()) goto CODE_23A4EE;
CODE_23A4EC:
    Sec();
    return;
CODE_23A4EE:
    Clc();
}

// CODE_29E24A ($29E24A; line 88021): start the mosaic/fade counters.
void LevelEngine::CODE_29E24A() {
    LdaImm(0x04);
    Sta(0x101D);
    Sta(0x101C);
    IncM(0x101B);
}

// CODE_29E256 ($29E256; line 88030): one fade-in step every other frame;
// at full brightness the counters stop.
void LevelEngine::CODE_29E256() {
    Lda(Ram::Global_FrameCounter);
    And(0x01);
    if (!Z()) return;
    IncM(Ram::Global_ScreenDisplayRegisterMirror);
    Lda(Ram::Global_ScreenDisplayRegisterMirror);
    Cmp(0x0F);
    if (!Z()) return;
    Stz(0x101D);
    Stz(0x101B);
}

// CODE_29E26B ($29E26B; line 88045).
void LevelEngine::CODE_29E26B() {
    Lda(0x101E);
    if (!Z()) return;
    CODE_29E24A();
}

// CODE_29E29D ($29E29D; line 88079): the spade games' fade in from black,
// a frame at a time (waits for the VBlank).
void LevelEngine::CODE_29E29D() {
    CODE_29E24A();
    LdaImm(0x80);
    Sta(Reg::IRQNMIAndJoypadEnableFlags);
    LdaImm(0x00);
    Sta(Ram::Global_ScreenDisplayRegisterMirror);
    do {
        CODE_20804D();
        CODE_29E256();
        Lda(0x101D);
    } while (!Z());
}

// SMB3_HandleSlidingPictureBGWinningAnimations_Main ($2A8000; line 90940):
// from state 4 (a win), the background's frame animation, DB = $2A.
void LevelEngine::SMB3_HandleSlidingPictureBGWinningAnimations_Main() {
    Lda(Ram::SlidingPictureGame_CurrentState);
    Cmp(0x04);
    if (!C()) return;
    Phb();
    Phk(0x2A);
    Plb();
    Phx();
    IncM(kWinAnimTimer);
    Lda(kWinAnimPhase);
    Asl();
    Tax();
    DATA_2A8019();
    Plx();
    Plb();
}

// DATA_2A8019 ($2A8019; line 90960): the phase table, as `JSR (DATA_2A8019,x)`.
void LevelEngine::DATA_2A8019() {
    switch (x >> 1) {
        case 0: CODE_2A801D(); return;
        case 1: CODE_2A8083(); return;
        default: DispatchOverrun("DATA_2A8019", x >> 1);
    }
}

// CODE_2A801D ($2A801D; line 90966): the first $18 frames: the frame's
// corners every 8, then the blanked frame and phase 1.
void LevelEngine::CODE_2A801D() {
    Lda(kWinAnimTimer);
    And(0x07);
    if (!Z()) goto CODE_2A804E;
    Rep(0x20);
    Lda(kWinAnimTimer);
    And(0x0018);
    Asl();
    Sta(0x00);
    Lda(Ram::SlidingPictureGame_TopRowImage);
    And(0x000F);
    Asl();
    OraM(0x00);
    Tax();
    Lda(kDATA_2A80C5 + x);
    Sta(0x00);
    Ina();
    Sta(0x04);
    Lda(kDATA_2A80CD + x);
    Sta(0x02);
    Ina();
    Sta(0x06);
    CODE_2A817E();
    Sep(0x20);
CODE_2A804E:
    Lda(kWinAnimTimer);
    Cmp(0x18);
    if (!Z()) return;
    Rep(0x20);
    Lda(Ram::SlidingPictureGame_TopRowImage);
    And(0x000F);
    Asl();
    Tax();
    Lda(kDATA_2A82B2 + x);
    Sta(0x0A);
    LdaImm(0x00FC);
    Sta(0x00);
    Sta(0x04);
    LdaImm(0x00FC);
    Sta(0x02);
    Sta(0x06);
    Lda(kDATA_2A8105 + x);
    Sta(0x08);
    CODE_2A8287();
    Sep(0x20);
    Stz(kWinAnimTimer);
    IncM(kWinAnimPhase);
}

// CODE_2A8083 ($2A8083; line 91018): phase 1, for good: every 8 frames the
// next list's tiles.
void LevelEngine::CODE_2A8083() {
    Lda(kWinAnimTimer);
    And(0x07);
    if (!Z()) return;
    Lda(kWinAnimTimer);
    And(0x18);
    Asl();
    Sta(0x00);
    Lda(Ram::SlidingPictureGame_TopRowImage);
    Asl();
    AdcM(0x00);  // no CLC: the ASL's carry (retail)
    Tay();
    Lda(kWinAnimTimer);
    And(0x60);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Tax();
    Rep(0x20);
    Lda(kDATA_2A82B2 + x);
    Sta(0x0A);
    Lda(kDATA_2A80C5 + y);
    Sta(0x00);
    Ina();
    Sta(0x04);
    Lda(kDATA_2A80CD + y);
    Sta(0x02);
    Ina();
    Sta(0x06);
    Lda(kDATA_2A8105 + x);
    Sta(0x08);
    CODE_2A8287();
    Sep(0x20);
}

// CODE_2A810D ($2A810D; line 91069): a win -- the picture's frame blanked,
// then its 24 frame tiles in the winning picture's colour.
void LevelEngine::CODE_2A810D() {
    Phb();
    Phk(0x2A);
    Plb();
    Phx();
    Phy();
    Rep(0x20);
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    LdaImm(0x00FC);
    Sta(0x00);
    Sta(0x04);
    LdaImm(0x00FC);
    Sta(0x02);
    Sta(0x06);
    CODE_2A817E();
    Lda(Ram::SlidingPictureGame_TopRowImage);
    And(0x000F);
    Asl();
    Tax();
    Lda(kDATA_2A8156 + x);
    Sta(0x00);
    LdyImm(0x00);
    do {
        Lda(kDATA_2A82BA + y);
        Sta(Reg::VRAMAddressLo);
        Lda(0x00);
        Sta(Reg::WriteToVRAMPortLo);
        Iny();
        Iny();
        Cpy(0x30);
    } while (!Z());
    Sep(0x20);
    Ply();
    Plx();
    Plb();
    Stz(kWinAnimTimer);
    Stz(kWinAnimPhase);
}

// CODE_2A817E ($2A817E; line 91130): the picture's two VRAM-address lists
// with $00-$06's tiles (16-bit A, DB = $2A).
void LevelEngine::CODE_2A817E() {
    Lda(Ram::SlidingPictureGame_TopRowImage);
    And(0x000F);
    Asl();
    Tay();
    Asl();
    Tax();
    Lda(kDATA_2A815E + x);
    Sta(0x0A);
    Lda(kDATA_2A816E + y);
    Sta(0x08);
    Phy();
    CODE_2A8287();
    Ply();
    Lda(kDATA_2A815E + 0x02 + x);
    Sta(0x0A);
    Lda(kDATA_2A8176 + y);
    Sta(0x08);
    CODE_2A8287();
}

// CODE_2A81A5 ($2A81A5; line 91153): the sliding picture's frame -- the
// Layer 1 map at VRAM $1000 cleared to $00FC by two fixed-source DMAs from
// $00:0000/$0001, the three picture frames, then the 24 frame edges.
void LevelEngine::CODE_2A81A5() {
    Phb();
    Phk(0x2A);
    Plb();
    Stz(Reg::VRAMAddressIncrementValue);
    Rep(0x20);
    LdaImm(0x00FC);
    Sta(0x00);
    LdaImm(0x1000);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x1808);
    Sta(Dma::Parameters(0));
    LdaImm(0x0000);
    Sta(Dma::SourceLo(0));
    Stz(Dma::SourceBank(0));  // 16-bit: $4304 and $4305
    LdaImm(0x1000);
    Sta(Dma::SizeLo(0));
    LdyImm(0x01);
    Sty(Reg::DMAEnable);
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    Sta(Dma::SizeLo(0));
    LdaImm(0x1000);
    Sta(Reg::VRAMAddressLo);
    LdaImm(0x1908);
    Sta(Dma::Parameters(0));
    LdaImm(0x0001);
    Sta(Dma::SourceLo(0));
    Sty(Reg::DMAEnable);
    Lda(kDATA_2A82B2);
    Sta(0x0A);
    LdaImm(0x09A5);
    Sta(0x00);
    Ina();
    Sta(0x04);
    LdaImm(0x49A5);
    Sta(0x02);
    Ina();
    Sta(0x06);
    LdaImm(0x0006);
    Sta(0x08);
    CODE_2A8287();
    Lda(kDATA_2A82B4);
    Sta(0x0A);
    LdaImm(0x05A7);
    Sta(0x00);
    Ina();
    Sta(0x04);
    LdaImm(0x45A7);
    Sta(0x02);
    Ina();
    Sta(0x06);
    LdaImm(0x0005);
    Sta(0x08);
    CODE_2A8287();
    Lda(kDATA_2A82B8);
    Sta(0x0A);
    LdaImm(0x09A9);
    Sta(0x00);
    Ina();
    Sta(0x04);
    LdaImm(0x49A9);
    Sta(0x02);
    Ina();
    Sta(0x06);
    LdaImm(0x0007);
    Sta(0x08);
    CODE_2A8287();
    LdaImm(0x09AE);
    Sta(0x02);
    LdaImm(0x09AF);
    Sta(0x04);
    LdyImm(0x00);
CODE_2A8252:
    LdaImm(0x09AB);
    Sta(0x00);
CODE_2A8257:
    Lda(kDATA_2A82BA + y);
    Sta(Reg::VRAMAddressLo);
    Lda(0x00);
    Sta(Reg::WriteToVRAMPortLo);
    Lda(0x02);
    Sta(Reg::WriteToVRAMPortLo);
    Lda(0x04);
    Sta(Reg::WriteToVRAMPortLo);
    Iny();
    Iny();
    Cpy(0x30);
    if (Z()) goto CODE_2A8283;
    Tya();
    And(0x0002);
    if (!Z()) goto CODE_2A8257;
    IncM(0x00);
    Lda(0x00);
    Cmp(0x09AE);
    if (!Z()) goto CODE_2A8257;
    goto CODE_2A8252;
CODE_2A8283:
    Sep(0x20);
    Plb();
}

// CODE_2A8287 ($2A8287; line 91258): $08 two-by-two tiles ($00/$02 over
// $04/$06) at the VRAM addresses listed at ($0A) (16-bit A, DB = $2A).
void LevelEngine::CODE_2A8287() {
    LdyImm(0x00);
    do {
        LdaIndY(0x0A);
        Sta(Reg::VRAMAddressLo);
        Lda(0x00);
        Sta(Reg::WriteToVRAMPortLo);
        Lda(0x02);
        Sta(Reg::WriteToVRAMPortLo);
        LdaIndY(0x0A);
        Clc();
        Adc(0x0020);
        Sta(Reg::VRAMAddressLo);
        Lda(0x04);
        Sta(Reg::WriteToVRAMPortLo);
        Lda(0x06);
        Sta(Reg::WriteToVRAMPortLo);
        Iny();
        Iny();
        DecM(0x08);
    } while (!Z());
}

} // namespace Games::SMB3
