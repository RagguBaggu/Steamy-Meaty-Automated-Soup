// Battle Mode (M9 unit a), $20AFC3-$26D027: register-level LevelEngine
// members, one per listing routine (see LevelEngine.h).
//
// Battle Mode's per-frame spine and its results screen: the Battle
// graphics (SMB3_BattleMode_LoadSpriteGFX in bank $20, CODE_25F05A's setup,
// SMB3_BattleMode_LoadGFXTilemapsAndPalette), the results screen (its
// tilemap and palette, the loop that waits for Start, the two players'
// portraits and the win pips, CODE_25F670), Battle Mode's RNG (CODE_25F805),
// the players' graphics pointers, the Mode 2 scroll between the stage and
// the results screen; and in bank $26 the three-card bonus
// (SMB3_BattleMode_CheckIfPlayerHas3Cards), the collected cards' sprites,
// the coin counters' stripes (CODE_26CB6A/CODE_26CB77), the pause and the
// two-state round machine (SMB3_BattleMode_ProcessBattleMode), the round's
// init with the hidden mushroom's place, the player loop
// (SMB3_BattleMode_ProcessPlayers, CODE_26CF04's freezes, the POW swap and
// the win) and the first two player states.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json -- every label here sits at its name.
// USA takes the `else` arm of the PAL family (CPX #$70 in CODE_25F96B, no
// `ORA $19C0` in ProcessPlayers, INC/DEC in CODE_26D027 where PAL calls
// CODE_26FBCC/CODE_26FBDA) and of the Japanese one (the results screen's
// cursor at +$058E/+$05A6); the bank-$20 routine takes the arm with
// `!ROM_SMAS_U` in it (LDA #$6000 / JSR SMB3_DMADataToVRAM_Main). All
// three were read off the cartridge's bytes.
//
// Two dispatches are `JMP (table,x)` rather than SMB3_ExecutePtr:
// DATA_26CC11 (the round's two states) and DATA_26CFE8 (the player's four),
// which routines.py lists as routines of their own; each is that dispatch
// on X. No routine here ends `PLA / PLA / RTS`, and none it calls does.
//
// `PHD / LDA #addr / TCD` stretches (the DMA registers at $4300, the
// palette mirror at $1300) address their `.b` operands through D; the
// translation writes the full address, pushes D (0 in main code) and sets
// N/Z from it again at the PLD.
//
// The results screen's loop (SMB3_BattleMode_ProcessResultsScreen_Main)
// waits for the VBlank inside the routine (`JSL CODE_20804D`), so it runs
// on Game's fiber.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21 (read with DB = $21).
constexpr uint32_t kDATA_21EC5A = 0x21EC5A;  // the three-card bonus's extra lives, per combination (from 1)
constexpr uint32_t kDATA_21EC62 = 0x21EC62;  // and its sound
constexpr uint32_t kDATA_21EC6A = 0x21EC6A;  // and the "n UP" sprite's starting rise
constexpr uint32_t kDATA_21EC72 = 0x21EC72;  // each card's bit (from 1), ORed into the combination
constexpr uint32_t kDATA_21EC75 = 0x21EC75;  // the "n UP" sprite's tile per life count (from 1)
constexpr uint32_t kDATA_21EC7A = 0x21EC7A;  // the "n UP" sprite's OAM offset per player
constexpr uint32_t kDATA_21EC7C = 0x21EC7C;  // the coin counters' stripe headers (Mario's 8 bytes, Luigi's 8)
constexpr uint32_t kDATA_21EC8C = 0x21EC8C;  // each counter's first digit tile
constexpr uint32_t kDATA_21EC8E = 0x21EC8E;  // a collected card's X offset per slot
constexpr uint32_t kDATA_21EC90 = 0x21EC90;  // a collected card's tile per card
constexpr uint32_t kDATA_21ECB9 = 0x21ECB9;  // a lost card's Y speed per card
constexpr uint32_t kDATA_21ECBD = 0x21ECBD;  // each player's starting X
constexpr uint32_t kDATA_21ECC1 = 0x21ECC1;  // and facing
constexpr uint32_t kDATA_21ED15 = 0x21ED15;  // the hidden mushroom's Y on the side ledges
constexpr uint32_t kDATA_21ED2A = 0x21ED2A;  // the walking top speed per power-up (+2: leftward)
constexpr uint32_t kDATA_21ED2E = 0x21ED2E;  // the running top speed per power-up (+2: leftward)
// Bank $25.
constexpr uint32_t kDATA_25F000 = 0x25F000;  // the Battle palettes: row 3 (colours 1-15)
constexpr uint32_t kDATA_25F01E = 0x25F01E;  // row 4
constexpr uint32_t kDATA_25F03C = 0x25F03C;  // row 5
constexpr uint32_t kDATA_25F18B = 0x25F18B;  // the results cursor's two tilemap words per position
constexpr uint32_t kDATA_25F191 = 0x25F191;  // the big digits' four tilemap words per digit
constexpr uint32_t kDATA_25F37C = 0x25F37C;  // $0213 per stage
constexpr uint32_t kDATA_25F380 = 0x25F380;  // $0219 per stage
constexpr uint32_t kDATA_25F468 = 0x25F468;  // Mario's portrait, $28 bytes a frame (5x4 words)
constexpr uint32_t kDATA_25F558 = 0x25F558;  // Luigi's portrait
constexpr uint32_t kDATA_25F648 = 0x25F648;  // the name plate's palette cycle, colour A
constexpr uint32_t kDATA_25F650 = 0x25F650;
constexpr uint32_t kDATA_25F658 = 0x25F658;  // colour B
constexpr uint32_t kDATA_25F660 = 0x25F660;
constexpr uint32_t kDATA_25F668 = 0x25F668;  // the winner's colour $39 cycle
constexpr uint32_t kDATA_25F82E = 0x25F82E;  // the players' four graphics pointers per pose (dw)
constexpr uint16_t kDATA_25F82E_Offset = 0xF82E;
constexpr uint32_t kDATA_25F9B6 = 0x25F9B6;  // the Mode 2 scroll's column start per direction
constexpr uint32_t kDATA_25F9BA = 0x25F9BA;  // its fixed rows' value
constexpr uint32_t kDATA_25F9BE = 0x25F9BE;  // its far edge
constexpr uint32_t kDATA_25FD80 = 0x25FD80;  // the stage's background palette, even stages
constexpr uint32_t kDATA_25FDA0 = 0x25FDA0;  // and odd

// Graphics and tilemaps (the immediates' values from the cartridge).
constexpr uint16_t kBattleSprites1Lo = 0xE000;  // SMB3_Bank3FGraphics_Sprite_BattleMode1 = $3FE000
constexpr uint8_t kBattleSprites1Bank = 0x3F;
constexpr uint16_t kBattleSprites2Lo = 0xA000;  // SMB3_Bank3DGraphics_Sprite_BattleMode2 = $3DA000
constexpr uint8_t kBattleSprites2Bank = 0x3D;
constexpr uint16_t kBattleSprites2Size = 0x2000;  // ..._UnusedSMWKoopaEnd - ..._Sprite_BattleMode2
constexpr uint16_t kBattleFg1Lo = 0xA800;  // SMB3_Bank44Graphics_FG_BattleMode1 = $34A800
constexpr uint8_t kBattleFg1Bank = 0x34;
constexpr uint16_t kBattleFg1Size = 0x1800;  // ..._FG_BattleMode1End - ..._FG_BattleMode1
constexpr uint16_t kBattleFg2Lo = 0xD000;  // SMB3_Bank44Graphics_FG_BattleMode2 = $34D000
constexpr uint16_t kToadHouse1Lo = 0xE000;  // SMB3_Bank45Graphics_FG_ToadHouse1 = $35E000
constexpr uint8_t kToadHouse1Bank = 0x35;
constexpr uint16_t kBattleBgLo = 0xB800;  // SMB3_Bank40Graphics_BG_BattleMode = $30B800
constexpr uint8_t kBattleBgBank = 0x30;
constexpr uint16_t kResultsTilemapLo = 0xB800;  // SMB3_BattleModeResultsScreenTilemap_Main = $38B800
constexpr uint8_t kResultsTilemapBank = 0x38;
constexpr uint16_t kResultsTilemapSize = 0x0800;  // ..._End - ..._Main
constexpr uint8_t kBattleLayer2Lo = 0x00;  // BattleModeLayer2BG = $25FE00 (compressed)
constexpr uint8_t kBattleLayer2Hi = 0xFE;
constexpr uint8_t kBattleLayer2Bank = 0x25;
constexpr uint8_t kBattlePlayerGfxBank = 0x3D;  // SMB3_Bank3DGraphics_BattleModePlayer = $3D8000
constexpr uint16_t kLuigiGfxOffset = 0x1000;    // Luigi's frames follow Mario's

// WRAM.
constexpr uint32_t kResultsTilemap = Ram::BattleMode_ResultsScreenTilemapData;  // $7F3800
constexpr uint16_t kResultsTilemapWram = 0x3800;
constexpr uint8_t kResultsTilemapWramBank = 0x7F;
constexpr uint16_t kDecompressionBufferLo = 0xA500;  // $7FA500
constexpr uint8_t kDecompressionBufferBank = 0x7F;
constexpr uint32_t kMode2Table = Ram::BattleMode_Mode2LayerScrollingDataTable;  // $7F5000
constexpr uint32_t kMode2Direction = 0x7F3002;  // the scroll's direction (0: into the results, 2: back)
constexpr uint32_t kScrollGlitchTarget = 0x3002;  // `STA.w $3002` under DB = $21: open bus

// Unnamed RAM.
constexpr uint32_t kFlag14 = 0x0014;             // main code's loop exits on it
constexpr uint32_t kPaused = 0x0076;             // Battle Mode's pause flag
constexpr uint32_t kRoundLoser = 0x078C;        // the round's loser + 1 (1: Mario lost)
constexpr uint32_t kResultsFrame = 0x02DC;       // the results screen's frame count
constexpr uint32_t kRand0 = 0x192B;              // CODE_25F805's three bytes
constexpr uint32_t kRand1 = 0x192C;
constexpr uint32_t kRand2 = 0x192D;
constexpr uint32_t kCurrentPlayer = 0x190E;      // the player ProcessPlayers is running
constexpr uint32_t kPlayerSnapY = 0x193F;        // per player: a Y the paused frame snaps to
constexpr uint32_t kPlayerFreeze = 0x18CB;       // per player (and $0F sprites): a freeze count
constexpr uint32_t kPausedFreezeSave = 0x198B;   // the freezes saved over the pause
constexpr uint32_t kCardFlash = 0x1989;          // per player: a collected card's flash timer
constexpr uint32_t kRoundStartFreeze = 0x1A28;   // set by the round's init
constexpr uint32_t kPowSwapTimer = 0x19C0;       // the POW's player swap
constexpr uint32_t kOneUpRise = 0x19A1;          // per player: the "n UP" sprite's rise
constexpr uint32_t kOneUpY = 0x19A3;
constexpr uint32_t kOneUpX = 0x19A5;
constexpr uint32_t kOneUpLives = 0x19A7;

// Tiles and OAM properties.
constexpr uint8_t kBlackBarTile = 0x9F;
constexpr uint8_t kBlackBarProp = 0x3C;
constexpr uint8_t kOneUpProp = 0x22;
constexpr uint8_t kCardProp = 0x24;
constexpr uint8_t kCardY = 0xD0;
constexpr uint8_t kCardXLeft = 0x10;    // Mario's cards
constexpr uint8_t kCardXRight = 0xC0;   // Luigi's
constexpr uint8_t kWinPipTile = 0x0D;   // a round win on the results screen (the low byte)
constexpr uint8_t kBlankTile = 0x81;    // the pip that blinks
constexpr uint16_t kWinnerBannerTop = 0x0D58;    // "WINNER"'s top row, 8 consecutive tiles
constexpr uint16_t kWinnerBannerBottom = 0x0D6C; // its bottom row, 4 then...
constexpr uint16_t kWinnerBannerBottom2 = 0x0D7E; // ...2 more
constexpr uint16_t kWinnerBannerTail1 = 0x0C59;
constexpr uint16_t kWinnerBannerTail2 = 0x0CA4;
constexpr uint8_t kCoinCounterFirstDigitMario = 0x18;  // Mario's counter's leading tile

// SMB3_OAMBuffer[n].field and SMB3_OAMTileSizeBuffer[n].Slot.
constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }
constexpr uint32_t Pm(uint32_t i) { return PaletteMirror::LowByte(i); }
constexpr uint32_t Cards(uint32_t player) { return IndividualPlayerData::CardSlots(player); }

} // namespace

// --- bank $20 ---------------------------------------------------------------------------

// SMB3_BattleMode_LoadSpriteGFX_Main ($20AFC3; line 4142): Battle Mode's
// two sprite sets, to VRAM $6000 and $7000.
void LevelEngine::SMB3_BattleMode_LoadSpriteGFX_Main() {
    Rep(0x20);
    LdaImm(kBattleSprites1Lo);
    Sta(0x0D);
    LdxImm(kBattleSprites1Bank);
    Stx(0x0F);
    LdaImm(0x2000);
    Sta(0x0B);
    LdaImm(0x6000);
    SMB3_DMADataToVRAM_Main();
    LdaImm(kBattleSprites2Lo);
    Sta(0x0D);
    LdxImm(kBattleSprites2Bank);
    Stx(0x0F);
    LdaImm(0x0800);
    Sta(0x0B);
    LdaImm(0x7000);
    SMB3_DMADataToVRAM_Main();
    Sep(0x20);
}

// --- bank $25: the setup and the results screen -------------------------------------------

// CODE_25F05A ($25F05A; line 51423): Battle Mode's setup -- the screen off,
// the level music bank, tileset $12, no round wins, the palettes
// (CODE_29C82B), stage 0, and VBlank path $C0 with raster effect $80.
void LevelEngine::CODE_25F05A() {
    LdaImm(0x80);
    Sta(Reg::ScreenDisplayRegister);
    Sta(Ram::Global_ScreenDisplayRegisterMirror);
    LdaImm(0x02);
    Sta(0x020C);
    Stz(Reg::BG3And4TileDataDesignation);
    SMB3_UploadMusicBank_Level();
    LdaImm(0xFF);
    Sta(0x0380);
    Sta(0x036C);
    LdaImm(0x02);
    Sta(Ram::Overworld_Load2PlayerBattleFlag);
    LdaImm(0x12);
    Sta(Ram::Global_TilesetFromHeader);
    LdaImm(0x12);
    Sta(Ram::Level_GraphicsAndPaletteSettingFromHeader);
    LdaImm(0x20);
    Sta(0x0350);
    Stz(0x034D);
    Stz(0x0356);
    Stz(Ram::BattleMode_MariosRoundWinCount);
    Stz(Ram::BattleMode_LuigisRoundWinCount);
    CODE_29C82B();
    Stz(Ram::BattleMode_CurrentStage);
    LdaImm(0xC0);
    Sta(Ram::Global_CurrentVBlankRoutinePath);
    LdaImm(0x80);
    Sta(Ram::Global_CurrentRasterEffect);
}

// SMB3_BattleMode_LoadGFXTilemapsAndPalette_Main ($25F0A6; line 51457): the
// stage's Layer 2 decompressed, then seven DMAs on channel 0 (D = $4300):
// the foreground graphics (Battle 1, Battle 2 -- which Nintendo split for no
// reason -- the Toad house's and the background's) to VRAM $2000 on, the
// sprites to $7000, the results screen's tilemap to $0400 and the
// decompressed Layer 2 to $1000; then palette rows 1-5 (D = $1300) and the
// results screen's three words at $7F3008-$7F300D.
void LevelEngine::SMB3_BattleMode_LoadGFXTilemapsAndPalette_Main() {
    LdaImm(kBattleLayer2Lo);
    LdxImm(kBattleLayer2Hi);
    LdyImm(kBattleLayer2Bank);
    SMB3_GraphicsDecompressionRoutines_Main();
    Rep(0x20);
    Push16(0x0000);  // PHD
    LdaImm(Dma::Parameters(0));  // TCD: D = $4300
    LdxImm(0x80);
    Stx(Reg::VRAMAddressIncrementValue);
    LdaImm(((Reg::WriteToVRAMPortLo & 0xFF) << 8) + 0x01);
    Sta(Dma::Parameters(0));
    LdaImm(0x2000);
    Sta(Reg::VRAMAddressLo);
    LdaImm(kBattleFg1Lo);
    Sta(Dma::SourceLo(0));
    LdxImm(kBattleFg1Bank);
    Stx(Dma::SourceBank(0));
    LdaImm(kBattleFg1Size);
    Sta(Dma::SizeLo(0));
    LdxImm(0x01);
    Stx(Reg::DMAEnable);
    LdaImm(kBattleFg2Lo);
    Sta(Dma::SourceLo(0));
    LdaImm(0x0800);
    Sta(Dma::SizeLo(0));
    Stx(Reg::DMAEnable);
    LdaImm(kToadHouse1Lo);
    Sta(Dma::SourceLo(0));
    LdyImm(kToadHouse1Bank);
    Sty(Dma::SourceBank(0));
    LdaImm(0x0800);
    Sta(Dma::SizeLo(0));
    Stx(Reg::DMAEnable);
    LdaImm(kBattleBgLo);
    Sta(Dma::SourceLo(0));
    LdyImm(kBattleBgBank);
    Sty(Dma::SourceBank(0));
    LdaImm(0x0800);
    Sta(Dma::SizeLo(0));
    Stx(Reg::DMAEnable);
    LdaImm(0x7000);
    Sta(Reg::VRAMAddressLo);
    LdaImm(kBattleSprites2Lo);
    Sta(Dma::SourceLo(0));
    LdyImm(kBattleSprites2Bank);
    Sty(Dma::SourceBank(0));
    LdaImm(kBattleSprites2Size);
    Sta(Dma::SizeLo(0));
    Stx(Reg::DMAEnable);
    LdaImm(0x0400);
    Sta(Reg::VRAMAddressLo);
    LdaImm(kResultsTilemapLo);
    Sta(Dma::SourceLo(0));
    LdyImm(kResultsTilemapBank);
    Sty(Dma::SourceBank(0));
    LdaImm(kResultsTilemapSize);
    Sta(Dma::SizeLo(0));
    Stx(Reg::DMAEnable);
    LdaImm(0x1000);
    Sta(Reg::VRAMAddressLo);
    LdaImm(kDecompressionBufferLo);
    Sta(Dma::SourceLo(0));
    LdyImm(kDecompressionBufferBank);
    Sty(Dma::SourceBank(0));
    LdaImm(0x2000);
    Sta(Dma::SizeLo(0));
    Stx(Reg::DMAEnable);
    LdaImm(Pm(0));  // TCD: D = $1300
    LdxImm(0x00);
CODE_25F154:
    Lda(kDATA_25FD80 + 0x02 + x);
    Sta(Pm(0x11) + x);
    Lda(kDATA_25FDA0 + 0x02 + x);
    Sta(Pm(0x21) + x);
    Lda(kDATA_25F000 + x);
    Sta(Pm(0x31) + x);
    Lda(kDATA_25F01E + x);
    Sta(Pm(0x41) + x);
    Lda(kDATA_25F03C + x);
    Sta(Pm(0x51) + x);
    Inx();
    Inx();
    Cpx(0x1E);
    if (!Z()) goto CODE_25F154;
    LdaImm(0x0000);
    Sta(Ram::BattleMode_ResultsScreenTilemapVRAMAddressLo);
    Sta(Ram::BattleMode_UnusedTilemapVRAMAddressLo);
    Sta(Ram::BattleMode_ResultsScreenCursoPosLo);
    SetNZ16(Pull16());  // PLD
    Sep(0x20);
}

// SMB3_BattleMode_UpdateResultsScreenTilemapAndPalette_Main ($25F1E1; line
// 51573): the results screen's tilemap copied to $7F3800
// (SMB3_DMADataBlockToRAM, a SMAS routine), the portraits (CODE_25F670),
// the round number and both players' round wins in big digits, the name
// plates' colours, "WINNER" under a player with five round wins, one pip
// per game won, rows 3-5 of the palette, and the music: "have star", or
// "passed boss" for a match win.
void LevelEngine::SMB3_BattleMode_UpdateResultsScreenTilemapAndPalette_Main() {
    Stz(kResultsFrame);
    Rep(0x20);
    LdaImm(0x0800);
    Sta(0x00);
    LdaImm(kResultsTilemapLo);
    LdyImm(kResultsTilemapBank);
    Sta(0x02);
    Sty(0x04);
    LdaImm(kResultsTilemapWram);
    LdyImm(kResultsTilemapWramBank);
    SMB3_DMADataBlockToRAM_Main();
    Sep(0x20);
    CODE_25F670();
    Lda(Ram::BattleMode_CurrentStage);
    Ina();
    Asl();
    Asl();
    Asl();
    Tax();
    Rep(0x20);
    Lda(kDATA_25F191 + x);
    Sta(kResultsTilemap + 0x0126);
    Lda(kDATA_25F191 + 0x02 + x);
    Sta(kResultsTilemap + 0x0128);
    Lda(kDATA_25F191 + 0x04 + x);
    Sta(kResultsTilemap + 0x0166);
    Lda(kDATA_25F191 + 0x06 + x);
    Sta(kResultsTilemap + 0x0168);
    Stz(0x00);
    Lda(Ram::BattleMode_MariosRoundWinCount);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Tax();
    Lda(kDATA_25F191 + x);
    Sta(kResultsTilemap + 0x041A);
    Lda(kDATA_25F191 + 0x02 + x);
    Sta(kResultsTilemap + 0x041C);
    Lda(kDATA_25F191 + 0x04 + x);
    Sta(kResultsTilemap + 0x045A);
    Lda(kDATA_25F191 + 0x06 + x);
    Sta(kResultsTilemap + 0x045C);
    Stz(0x00);
    Lda(Ram::BattleMode_LuigisRoundWinCount);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Tax();
    Lda(kDATA_25F191 + x);
    Sta(kResultsTilemap + 0x0422);
    Lda(kDATA_25F191 + 0x02 + x);
    Sta(kResultsTilemap + 0x0424);
    Lda(kDATA_25F191 + 0x04 + x);
    Sta(kResultsTilemap + 0x0462);
    Lda(kDATA_25F191 + 0x06 + x);
    Sta(kResultsTilemap + 0x0464);
    LdaImm(0x0400);
    Sta(Ram::BattleMode_ResultsScreenTilemapVRAMAddressLo);
    Lda(kDATA_25F648);
    Sta(Pm(0x4A));
    Lda(kDATA_25F658);
    Sta(Pm(0x4B));
    Lda(kDATA_25F650);
    Sta(Pm(0x5A));
    Lda(kDATA_25F660);
    Sta(Pm(0x5B));
    Sep(0x20);
    Lda(kRoundLoser);
    Dea();
    Eor(0x01);
    Tax();
    Lda(Ram::BattleMode_MariosRoundWinCount + x);
    Cmp(0x05);
    if (!Z()) goto CODE_25F31A;
    Txa();
    Asl();
    Asl();
    Asl();
    Asl();
    Asl();
    Tax();
    Rep(0x20);
    LdaImm(kWinnerBannerTop);
    Sta(kResultsTilemap + 0x04C8 + x);
    Ina();
    Sta(kResultsTilemap + 0x04CA + x);
    Ina();
    Sta(kResultsTilemap + 0x04CC + x);
    Ina();
    Sta(kResultsTilemap + 0x04CE + x);
    Ina();
    Sta(kResultsTilemap + 0x04D0 + x);
    Ina();
    Sta(kResultsTilemap + 0x04D2 + x);
    Ina();
    Sta(kResultsTilemap + 0x04D4 + x);
    Ina();
    Sta(kResultsTilemap + 0x04D6 + x);
    LdaImm(kWinnerBannerBottom);
    Sta(kResultsTilemap + 0x0508 + x);
    Ina();
    Sta(kResultsTilemap + 0x050A + x);
    Ina();
    Sta(kResultsTilemap + 0x050C + x);
    Ina();
    Sta(kResultsTilemap + 0x050E + x);
    LdaImm(kWinnerBannerBottom2);
    Sta(kResultsTilemap + 0x0510 + x);
    Ina();
    Sta(kResultsTilemap + 0x0512 + x);
    LdaImm(kWinnerBannerTail1);
    Sta(kResultsTilemap + 0x0514 + x);
    LdaImm(kWinnerBannerTail2);
    Sta(kResultsTilemap + 0x0516 + x);
CODE_25F31A:
    Sep(0x20);
    Lda(Ram::BattleMode_MariosWinCount);
    if (Z()) goto CODE_25F32F;
    Tay();
    LdxImm(0x00);
    LdaImm(kWinPipTile);
CODE_25F326:
    Sta(kResultsTilemap + 0x034A + x);
    Inx();
    Inx();
    Dey();
    if (!Z()) goto CODE_25F326;
CODE_25F32F:
    Lda(Ram::BattleMode_LuigisWinCount);
    if (Z()) goto CODE_25F342;
    Tay();
    LdxImm(0x00);
    LdaImm(kWinPipTile);
CODE_25F339:
    Sta(kResultsTilemap + 0x036A + x);
    Inx();
    Inx();
    Dey();
    if (!Z()) goto CODE_25F339;
CODE_25F342:
    Rep(0x20);
    Push16(0x0000);  // PHD
    LdaImm(Pm(0));   // TCD: D = $1300
    LdxImm(0x00);
CODE_25F34B:
    Lda(kDATA_25F000 + x);
    Sta(Pm(0x31) + x);
    Lda(kDATA_25F01E + x);
    Sta(Pm(0x41) + x);
    Lda(kDATA_25F03C + x);
    Sta(Pm(0x51) + x);
    Inx();
    Inx();
    Cpx(0x1E);
    if (!Z()) goto CODE_25F34B;
    SetNZ16(Pull16());  // PLD
    Sep(0x20);
    LdyImm(Def::LevelMusic_HaveStar);
    Lda(kRoundLoser);
    Dea();
    Eor(0x01);
    Tax();
    Lda(Ram::BattleMode_MariosRoundWinCount + x);
    Cmp(0x05);
    if (!Z()) goto CODE_25F378;
    LdyImm(Def::LevelMusic_PassedBoss);
CODE_25F378:
    Sty(Ram::Global_MusicCh1);
}

// SMB3_BattleMode_ProcessResultsScreen_Main ($25F384; line 51757): the
// results screen's loop, one pass a frame (`JSL CODE_20804D` waits for the
// VBlank). Once "passed boss" has finished, "have star" again; while the
// SPC700 echoes "have star", Select or Left/Right moves the cursor between
// CONTINUE and QUIT (a sound, the two tilemap words), and Start leaves:
// the next stage, a match win's reset (and the games' reset once one side
// has six), $0213/$0219 for the stage, and palette rows 1-2 for it.
void LevelEngine::SMB3_BattleMode_ProcessResultsScreen_Main() {
CODE_25F384:
    Lda(0x1206);
    Cmp(Def::LevelMusic_PassedBoss);
    if (!Z()) goto CODE_25F395;
    Lda(Reg::APUPort2);
    if (!Z()) goto CODE_25F395;
    LdaImm(Def::LevelMusic_HaveStar);
    Sta(Ram::Global_MusicCh1);
CODE_25F395:
    CODE_25F670();
    Lda(Reg::APUPort2);
    Cmp(Def::LevelMusic_HaveStar);
    if (!Z()) goto CODE_25F3E5;
    Lda(Ram::Global_ControllerPress1P1);
    OraM(Ram::Global_ControllerPress1P2);
    BitImm(Joy::Start >> 8);
    if (!Z()) goto CODE_25F3F6;
    BitImm(Joy::Select >> 8);
    if (!Z()) goto CODE_25F3BF;
    Lda(Ram::Global_ControllerPress1P1);
    OraM(Ram::Global_ControllerPress1P2);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8));
    if (Z()) goto CODE_25F3E5;
    And(Joy::DPadL >> 8);
    Eor(Joy::DPadL >> 8);
    CmpM(Ram::BattleMode_ResultsScreenCursoPosLo);
    if (Z()) goto CODE_25F3E5;
    goto CODE_25F3C5;
CODE_25F3BF:
    Lda(Ram::BattleMode_ResultsScreenCursoPosLo);
    Eor(0x02);
CODE_25F3C5:
    Sta(Ram::BattleMode_ResultsScreenCursoPosLo);
    LdaImm(Def::Define_SMAS_Sound0063_ShootFireball);
    Sta(Ram::Global_SoundCh3);
    Lda(Ram::BattleMode_ResultsScreenCursoPosLo);
    Tax();
    Rep(0x20);
    Lda(kDATA_25F18B + x);
    Sta(kResultsTilemap + 0x058E);
    Lda(kDATA_25F18B + 0x02 + x);
    Sta(kResultsTilemap + 0x05A6);
CODE_25F3E5:
    Rep(0x20);
    LdaImm(0x0400);
    Sta(Ram::BattleMode_ResultsScreenTilemapVRAMAddressLo);
    Sep(0x20);
    CODE_20804D();
    goto CODE_25F384;

CODE_25F3F6:
    LdaImm(Def::Define_SMAS_Sound0063_OverworldTileReveal);
    Sta(Ram::Global_SoundCh3);
    Stz(0x0211);
    IncM(Ram::BattleMode_CurrentStage);
    Lda(kRoundLoser);
    Dea();
    Eor(0x01);
    Tax();
    Lda(Ram::BattleMode_MariosRoundWinCount + x);
    Cmp(0x05);
    if (!C()) goto CODE_25F42C;
    Stz(Ram::BattleMode_MariosRoundWinCount);
    Stz(Ram::BattleMode_LuigisRoundWinCount);
    Stz(Ram::BattleMode_CurrentStage);
    Lda(Ram::BattleMode_MariosWinCount);
    Cmp(0x06);
    if (Z()) goto CODE_25F426;
    Lda(Ram::BattleMode_LuigisWinCount);
    Cmp(0x06);
    if (!Z()) goto CODE_25F42C;
CODE_25F426:
    Stz(Ram::BattleMode_MariosWinCount);
    Stz(Ram::BattleMode_LuigisWinCount);
CODE_25F42C:
    Lda(Ram::BattleMode_CurrentStage);
    And(0x03);
    Tax();
    Lda(kDATA_25F37C + x);
    Sta(0x0213);
    Lda(kDATA_25F380 + x);
    Sta(0x0219);
    Lda(Ram::BattleMode_CurrentStage);
    And(0x02);
    Asl();
    Asl();
    Asl();
    Asl();
    Asl();
    Tax();
    LdyImm(0x00);
    Rep(0x20);
CODE_25F44F:
    Lda(kDATA_25FD80 + 0x02 + x);
    Sta(Pm(0x11) + y);
    Lda(kDATA_25FDA0 + 0x02 + x);
    Sta(Pm(0x21) + y);
    Inx();
    Inx();
    Iny();
    Iny();
    Cpy(0x1E);
    if (!Z()) goto CODE_25F44F;
    Sep(0x20);
}

// CODE_25F670 ($25F670; line 51963): the results screen's animation, once
// a frame. Each player's portrait: frame $A0 when he lost the round ($078C
// is the loser + 1), else $50 with five round wins, else $00; plus $28 (the
// other face) when he has five round wins and the results frame count is in
// $10-$1F or $34-$53 of each $80, or when the *other* player has five and
// the frame counter's $28 bits are clear. Then the round winner's name plate
// cycling its two colours; or, for a match win, the winner's colour $39
// cycle, colours
// $33-$38 rotated every eight frames, and the last game pip blinking.
void LevelEngine::CODE_25F670() {
    IncM(kResultsFrame);
    LdxImm(0xA0);
    Lda(kRoundLoser);
    Cmp(0x01);
    if (Z()) goto CODE_25F687;
    LdxImm(0x00);
    Lda(Ram::BattleMode_MariosRoundWinCount);
    Cmp(0x05);
    if (!Z()) goto CODE_25F687;
    LdxImm(0x50);
CODE_25F687:
    LdaImm(0x05);
    CmpM(Ram::BattleMode_MariosRoundWinCount);
    if (!Z()) goto CODE_25F6A5;
    Lda(kResultsFrame);
    And(0x7F);
    Cmp(0x10);
    if (!C()) goto CODE_25F6B5;
    Cmp(0x20);
    if (!C()) goto CODE_25F6B0;
    Cmp(0x34);
    if (!C()) goto CODE_25F6B5;
    Cmp(0x54);
    if (!C()) goto CODE_25F6B0;
    goto CODE_25F6B5;
CODE_25F6A5:
    // A is still 5: Luigi at five round wins (Mario not) laughs on the
    // frame counter's phase.
    CmpM(Ram::BattleMode_LuigisRoundWinCount);
    if (!Z()) goto CODE_25F6B5;
    Lda(Ram::Global_FrameCounter);
    And(0x28);
    if (!Z()) goto CODE_25F6B5;
CODE_25F6B0:
    Txa();
    Clc();
    Adc(0x28);
    Tax();
CODE_25F6B5:
    Phb();
    LdaImm(kResultsTilemapWramBank);
    Pha();
    Plb();
    Rep(0x20);
    LdyImm(0x00);
CODE_25F6BE:
    Lda(kDATA_25F468 + x);
    Sta(Abs(kResultsTilemapWram + 0x03CA) + y);
    Lda(kDATA_25F468 + 0x0A + x);
    Sta(Abs(kResultsTilemapWram + 0x040A) + y);
    Lda(kDATA_25F468 + 0x14 + x);
    Sta(Abs(kResultsTilemapWram + 0x044A) + y);
    Lda(kDATA_25F468 + 0x1E + x);
    Sta(Abs(kResultsTilemapWram + 0x048A) + y);
    Inx();
    Inx();
    Iny();
    Iny();
    Cpy(0x0A);
    if (!Z()) goto CODE_25F6BE;
    Sep(0x20);
    Plb();
    Ldy(kResultsFrame);
    LdxImm(0xA0);
    Lda(kRoundLoser);
    Cmp(0x02);
    if (Z()) goto CODE_25F6FC;
    LdxImm(0x00);
    Lda(Ram::BattleMode_LuigisRoundWinCount);
    Cmp(0x05);
    if (!Z()) goto CODE_25F6FC;
    LdxImm(0x50);
CODE_25F6FC:
    LdaImm(0x05);
    CmpM(Ram::BattleMode_LuigisRoundWinCount);
    if (!Z()) goto CODE_25F71A;
    Lda(kResultsFrame);
    And(0x7F);
    Cmp(0x10);
    if (!C()) goto CODE_25F72A;
    Cmp(0x20);
    if (!C()) goto CODE_25F725;
    Cmp(0x34);
    if (!C()) goto CODE_25F72A;
    Cmp(0x54);
    if (!C()) goto CODE_25F725;
    goto CODE_25F72A;
CODE_25F71A:
    CmpM(Ram::BattleMode_MariosRoundWinCount);
    if (!Z()) goto CODE_25F72A;
    Lda(Ram::Global_FrameCounter);
    And(0x28);
    if (!Z()) goto CODE_25F72A;
CODE_25F725:
    Txa();
    Clc();
    Adc(0x28);
    Tax();
CODE_25F72A:
    Phb();
    LdaImm(kResultsTilemapWramBank);
    Pha();
    Plb();
    Rep(0x20);
    LdyImm(0x00);
CODE_25F733:
    Lda(kDATA_25F558 + x);
    Sta(Abs(kResultsTilemapWram + 0x03EC) + y);
    Lda(kDATA_25F558 + 0x0A + x);
    Sta(Abs(kResultsTilemapWram + 0x042C) + y);
    Lda(kDATA_25F558 + 0x14 + x);
    Sta(Abs(kResultsTilemapWram + 0x046C) + y);
    Lda(kDATA_25F558 + 0x1E + x);
    Sta(Abs(kResultsTilemapWram + 0x04AC) + y);
    Inx();
    Inx();
    Iny();
    Iny();
    Cpy(0x0A);
    if (!Z()) goto CODE_25F733;
    Sep(0x20);
    Plb();
    LdyImm(0x94);
    LdxImm(0x00);
    Lda(kRoundLoser);
    Cmp(0x01);
    if (!Z()) goto CODE_25F769;
    LdyImm(0xB4);
    LdxImm(0x04);
CODE_25F769:
    Stx(0x00);
    Lda(kRoundLoser);
    Dea();
    Eor(0x01);
    Tax();
    Lda(Ram::BattleMode_MariosRoundWinCount + x);
    Cmp(0x05);
    if (Z()) goto CODE_25F799;
    Lda(Ram::Global_FrameCounter);
    And(0x0C);
    Lsr();
    Lsr();
    AdcM(0x00);  // the carry is the LSR's (bit 1 of the masked count: 0)
    Asl();
    Tax();
    Rep(0x20);
    Lda(kDATA_25F648 + x);
    Sta(Pm(0x00) + y);
    Lda(kDATA_25F658 + x);
    Sta(Pm(0x01) + y);
    Sep(0x20);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
    return;

CODE_25F799:
    Lda(Ram::Global_FrameCounter);
    And(0x0C);
    Lsr();
    Tax();
    Rep(0x20);
    Lda(kDATA_25F668 + x);
    Sta(Pm(0x39));
    Sep(0x20);
    Lda(Ram::Global_FrameCounter);
    And(0x07);
    if (!Z()) goto CODE_25F7D0;
    Rep(0x30);
    Push16(0x0000);  // PHD
    LdaImm(Pm(0));   // TCD: D = $1300
    Ldx(Pm(0x33));
    Lda(Pm(0x37));
    Sta(Pm(0x33));
    Stx(Pm(0x37));
    Ldx(Pm(0x35));
    Lda(Pm(0x34));
    Sta(Pm(0x35));
    Stx(Pm(0x34));
    Ldx(Pm(0x36));
    Lda(Pm(0x38));
    Sta(Pm(0x36));
    Stx(Pm(0x38));
    SetNZ16(Pull16());  // PLD
CODE_25F7D0:
    Sep(0x30);
    LdyImm(kWinPipTile);
    Lda(Ram::Global_FrameCounter);
    And(0x30);
    if (!Z()) goto CODE_25F7DC;
    LdyImm(kBlankTile);
CODE_25F7DC:
    Sty(0x00);
    Lda(kRoundLoser);
    Dea();
    Eor(0x01);
    Tax();
    Lda(Ram::BattleMode_MariosWinCount + x);
    Tay();
    Txa();
    Asl();
    Asl();
    Asl();
    Asl();
    Asl();
    Tax();
    LdaImm(kWinPipTile);
CODE_25F7F2:
    // The last pip takes $00's tile; A keeps it (no game wins: Y wraps and
    // 256 pips are written).
    Cpy(0x01);
    if (!Z()) goto CODE_25F7F8;
    Lda(0x00);
CODE_25F7F8:
    Sta(kResultsTilemap + 0x034A + x);
    Inx();
    Inx();
    Dey();
    if (!Z()) goto CODE_25F7F2;
    IncM(Ram::Global_UpdateEntirePaletteFlag);
}

// CODE_25F805 ($25F805; line 52185): Battle Mode's RNG -- $192B = $192B * 5
// + 1, $192C shifted left with bit 5's feedback into bit 0 (set when the
// shifted-out bit and bit 5 differ), $192D = $192C ^ $192B (returned in A).
void LevelEngine::CODE_25F805() {
    Lda(kRand0);
    Asl();
    Asl();
    Sec();
    AdcM(kRand0);
    Sta(kRand0);
    AslM(kRand1);
    LdaImm(0x20);
    Bit(kRand1);
    if (!C()) goto CODE_25F81F;
    if (Z()) goto CODE_25F824;
    goto CODE_25F821;
CODE_25F81F:
    if (!Z()) goto CODE_25F824;
CODE_25F821:
    IncM(kRand1);
CODE_25F824:
    Lda(kRand1);
    EorM(kRand0);
    Sta(kRand2);
}

// SMB3_BattleMode_SetPlayerGraphicsPointer_Main ($25F8CE; line 52234): the
// four graphics pointers of each player's pose (DATA_25F82E, read as
// `(dp),y` with DB = $25) into the VBlank's upload slots, Luigi's $1000
// further on.
void LevelEngine::SMB3_BattleMode_SetPlayerGraphicsPointer_Main() {
    Phb();
    Phk(0x25);
    Plb();
    LdaImm(kBattlePlayerGfxBank);
    Sta(Abs(0x0238));
    Sta(Abs(0x0239));
    Rep(0x30);
    LdaImm(kDATA_25F82E_Offset);
    Sta(0x04);
    Lda(Ram::BattleMode_MariosPose);
    And(0x00FF);
    Tay();
    LdaIndY(0x04);
    Sta(Abs(0x0220));
    Iny();
    Iny();
    LdaIndY(0x04);
    Sta(Abs(0x0222));
    Iny();
    Iny();
    LdaIndY(0x04);
    Sta(Abs(0x0224));
    Iny();
    Iny();
    LdaIndY(0x04);
    Sta(Abs(0x0226));
    Lda(Ram::BattleMode_LuigisPose);
    And(0x00FF);
    Tay();
    LdaIndY(0x04);
    Clc();
    Adc(kLuigiGfxOffset);
    Sta(Abs(0x022C));
    Iny();
    Iny();
    LdaIndY(0x04);
    Clc();
    Adc(kLuigiGfxOffset);
    Sta(Abs(0x022E));
    Iny();
    Iny();
    LdaIndY(0x04);
    Clc();
    Adc(kLuigiGfxOffset);
    Sta(Abs(0x0230));
    Iny();
    Iny();
    LdaIndY(0x04);
    Clc();
    Adc(kLuigiGfxOffset);
    Sta(Abs(0x0232));
    Sep(0x30);
    Plb();
}

// SMB3_BattleMode_InitializeMode2ScrollingRAM_Main ($25F934; line 52294):
// the Mode 2 scroll's upload ($100 bytes to VRAM $4000), frame 0, its
// table, and BG3SC = $40.
void LevelEngine::SMB3_BattleMode_InitializeMode2ScrollingRAM_Main() {
    Rep(0x20);
    LdaImm(0x4000);
    Sta(Ram::BattleMode_Mode2ScreenScrollVRAMAddressLo);
    LdaImm(0x0100);
    Sta(Ram::BattleMode_Mode2ScreenScrollDataSizeLo);
    LdaImm(0x0000);
    Sta(Ram::BattleMode_Mode2ScreenScrollFrameIndexLo);
    Sep(0x20);
    SMB3_BattleMode_UpdateMode2ScreenScrollingData_Main();
    LdaImm(0x40);
    Sta(Reg::BG3AddressAndSize);
}

// SMB3_BattleMode_ScrollIntoResultsScreen_Main ($25F956; line 52312): one
// step of the slide into the results screen; at step $10 the flag $0014
// ends main code's loop. The `STA.w $3002` meant for $7F3002 lands on open
// bus (DB = $21), kept.
void LevelEngine::SMB3_BattleMode_ScrollIntoResultsScreen_Main() {
    Lda(Ram::BattleMode_Mode2ScreenScrollFrameIndexLo);
    Ina();
    Sta(Ram::BattleMode_Mode2ScreenScrollFrameIndexLo);
    Cmp(0x10);
    if (!C()) {
        CODE_25F96B();
        return;
    }
    LdaImm(0x02);
    Sta(Abs(kScrollGlitchTarget));  // Glitch: open bus
    Stz(Abs(kFlag14));
    CODE_25F96B();
}

// CODE_25F96B ($25F96B; line 52322): the table, then the black bar down the
// results screen's left edge (28 small sprites, OAM 0-$1B) and the tile
// size bytes of OAM 0-$1F cleared.
void LevelEngine::CODE_25F96B() {
    SMB3_BattleMode_UpdateMode2ScreenScrollingData_Main();
    LdxImm(0x00);
    Stz(0x00);
CODE_25F972:
    LdaImm(0x00);
    Sta(Xd(0) + x);
    Lda(0x00);
    Sta(Yd(0) + x);
    Clc();
    Adc(0x08);
    Sta(0x00);
    LdaImm(kBlackBarTile);
    Sta(Tl(0) + x);
    LdaImm(kBlackBarProp);
    Sta(Pr(0) + x);
    Inx();
    Inx();
    Inx();
    Inx();
    Cpx(0x70);
    if (!Z()) goto CODE_25F972;
    LdxImm(0x00);
CODE_25F995:
    Stz(Sz(0x00) + x);
    Stz(Sz(0x10) + x);
    Inx();
    Cpx(0x10);
    if (!Z()) goto CODE_25F995;
}

// SMB3_BattleMode_ScrollIntoBattleScreen_Main ($25F9A1; line 52360): one
// step back; at 0 the flag $0014 (and the open-bus store, as above).
void LevelEngine::SMB3_BattleMode_ScrollIntoBattleScreen_Main() {
    Lda(Ram::BattleMode_Mode2ScreenScrollFrameIndexLo);
    Dea();
    Sta(Ram::BattleMode_Mode2ScreenScrollFrameIndexLo);
    if (!Z()) {
        CODE_25F96B();
        return;
    }
    LdaImm(0x00);
    Sta(Abs(kScrollGlitchTarget));  // Glitch: open bus
    Stz(Abs(kFlag14));
    CODE_25F96B();
}

// SMB3_BattleMode_UpdateMode2ScreenScrollingData_Main ($25F9C2; line
// 52384): the Mode 2 offset-per-tile table at $7F5000 for step $7F3000 --
// cleared, then the columns already slid (8 pixels a step) and the rest.
void LevelEngine::SMB3_BattleMode_UpdateMode2ScreenScrollingData_Main() {
    Rep(0x30);
    Lda(kMode2Direction);
    Tax();
    Lda(kDATA_25F9B6 + x);
    Sta(0x00);
    Lda(kDATA_25F9BA + x);
    Sta(0x02);
    Lda(kDATA_25F9BE + x);
    Sta(0x04);
    LdxImm(0x001E);
    LdaImm(0x0000);
CODE_25F9E1:
    Sta(kMode2Table + x);
    Sta(kMode2Table + 0x20 + x);
    Sta(kMode2Table + 0x40 + x);
    Sta(kMode2Table + 0x60 + x);
    Dex();
    Dex();
    if (!N()) goto CODE_25F9E1;
    Lda(Ram::BattleMode_Mode2ScreenScrollFrameIndexLo);
    if (Z()) goto CODE_25FA3E;
    Tay();
    Asl();
    Tax();
    Lda(0x00);
CODE_25FA00:
    Sec();
    Sbc(0x0008);
    Dey();
    if (!Z()) goto CODE_25FA00;
    Sta(0x0E);
    Phx();
CODE_25FA0A:
    Lda(0x0E);
    Sta(kMode2Table - 0x04 + x);
    Lda(0x02);
    Sta(kMode2Table + 0x3C + x);
    Dex();
    Dex();
    if (!Z()) goto CODE_25FA0A;
    Lda(0x04);
    Sec();
    SbcM(0x0E);
    Sta(0x0E);
    Pla();
    Sta(0x0C);
    LdaImm(0x0020);
    Sec();
    SbcM(0x0C);
    Tax();
CODE_25FA2B:
    Lda(0x0E);
    Sta(kMode2Table + 0x1E + x);
    Lda(0x02);
    Sta(kMode2Table + 0x5E + x);
    Inx();
    Inx();
    Cpx(0x0020);
    if (!Z()) goto CODE_25FA2B;
CODE_25FA3E:
    LdaImm(0x4000);
    Sta(Ram::BattleMode_Mode2ScreenScrollVRAMAddressLo);
    Sep(0x30);
}

// --- bank $26: the cards --------------------------------------------------------------------

// SMB3_BattleMode_CheckIfPlayerHas3Cards_Main ($26CA00; line 54512): the two
// "n UP" sprites (CODE_26CA7C), then each player's three cards, Mario's
// (X = 0, Y = 0) and Luigi's (X = $23, Y = 1, falling into CODE_26CA0D).
void LevelEngine::SMB3_BattleMode_CheckIfPlayerHas3Cards_Main() {
    CODE_26CA7C();
    LdxImm(0x00);
    Txy();
    CODE_26CA0D();
    LdxImm(IndividualPlayerData::ReserveSlots(1) - IndividualPlayerData::ReserveSlots(0));
    LdyImm(0x01);
    CODE_26CA0D();
}

// CODE_26CA0D ($26CA0D; line 54520): with three cards, their combination's
// sound, lives and "n UP" sprite (rising from the player's head); a
// combination worth lives takes the cards away.
void LevelEngine::CODE_26CA0D() {
    Sty(0x00);
    Stx(0x01);
    Lda(Cards(0) + x);
    if (Z()) return;
    Lda(Cards(0) + 0x01 + x);
    if (Z()) return;
    Lda(Cards(0) + 0x02 + x);
    if (Z()) return;
    Ldy(Cards(0) + x);
    Lda(kDATA_21EC72 - 0x01 + y);
    Ldy(Cards(0) + 0x01 + x);
    OraM(kDATA_21EC72 - 0x01 + y);
    Ldy(Cards(0) + 0x02 + x);
    OraM(kDATA_21EC72 - 0x01 + y);
    Tay();
    Ldx(0x00);
    Lda(kDATA_21EC62 - 0x01 + y);
    Sta(Ram::Global_SoundCh3);
    Lda(kDATA_21EC6A - 0x01 + y);
    Sta(kOneUpRise + x);
    Lda(Ram::BattleMode_MariosXPosLo + x);
    Sta(kOneUpX + x);
    Lda(Ram::BattleMode_MariosYPosLo + x);
    Sec();
    Sbc(0x08);
    Sta(kOneUpY + x);
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (!Z()) goto CODE_26CA5F;
    Lda(kOneUpY + x);
    Clc();
    Adc(0x10);
    Sta(kOneUpY + x);
CODE_26CA5F:
    Lda(kDATA_21EC5A - 0x01 + y);
    Pha();
    Sta(kOneUpLives + x);
    Clc();
    AdcM(Ram::Level_Player_MariosLives + x);
    Sta(Ram::Level_Player_MariosLives + x);
    Pla();
    if (Z()) return;
    Ldx(0x01);
    Stz(Cards(0) + x);
    Stz(Cards(0) + 0x01 + x);
    Stz(Cards(0) + 0x02 + x);
}

// CODE_26CA7C ($26CA7C; line 54573): both players' "n UP" sprites.
void LevelEngine::CODE_26CA7C() {
    LdxImm(0x01);
CODE_26CA7E:
    Stx(0x00);
    CODE_26CA87();
    Dex();
    if (!N()) goto CODE_26CA7E;
}

// CODE_26CA87 ($26CA87; line 54573): one "n UP" sprite, rising a pixel every
// other unpaused frame until $20; a second copy (a 16x16 half) when it is
// near the left edge. The edge test reads $19A5 indexed by the life count,
// not the player (X was just reloaded with it) -- kept.
void LevelEngine::CODE_26CA87() {
    Lda(kOneUpRise + x);
    if (Z()) return;
    Cmp(0x20);
    if (!C()) goto CODE_26CA94;
    Stz(kOneUpRise + x);
    return;
CODE_26CA94:
    Lda(kPaused);
    if (!Z()) goto CODE_26CAA1;
    Lda(Ram::Global_FrameCounter);
    Lsr();
    if (!C()) goto CODE_26CAA1;
    IncM(kOneUpRise + x);
CODE_26CAA1:
    Ldy(kDATA_21EC7A + x);
    Lda(kOneUpY + x);
    Sec();
    SbcM(kOneUpRise + x);
    Sta(Yd(0) + y);
    Lda(kOneUpX + x);
    Sta(Xd(0) + y);
    LdaImm(kOneUpProp);
    Sta(Pr(0) + y);
    Lda(kOneUpLives + x);
    Tax();
    Lda(kDATA_21EC75 - 0x01 + x);
    Sta(Tl(0) + y);
    Lda(kOneUpX + x);  // Glitch: X is the life count here
    Sec();
    Sbc(0x08);
    Cmp(0xF1);
    if (!C()) goto CODE_26CAF0;
    Lda(Xd(0) + y);
    Sta(Xd(1) + y);
    Lda(Yd(0) + y);
    Sta(Yd(1) + y);
    Lda(Tl(0) + y);
    Sta(Tl(1) + y);
    Lda(Pr(0) + y);
    Sta(Pr(1) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x03);
    Sta(Sz(1) + y);
    goto CODE_26CAF4;
CODE_26CAF0:
    Tya();
    Lsr();
    Lsr();
    Tay();
CODE_26CAF4:
    LdaImm(0x02);
    Sta(Sz(0) + y);
    Ldx(0x00);
}

// SMB3_BattleMode_DrawCollectedCards_Main ($26CAFC; line 54647): each
// player's collected cards as 16x16 sprites along the bottom (OAM $78 on),
// Mario's at the left and Luigi's at the right; the newest card of each
// flashes its palette while $1989 runs.
void LevelEngine::SMB3_BattleMode_DrawCollectedCards_Main() {
    Stz(0x00);
    LdaImm(0x02);
CODE_26CB00:
    Sta(0x01);
    LdxImm(0x02);
CODE_26CB04:
    Ldy(0x01);
    Stx(0x03);
    Lda(Cards(0) + y);
    if (Z()) goto CODE_26CB51;
    Tay();
    Lda(kDATA_21EC90 + y);
    Ldy(0x00);
    Sta(Tl(0x78) + y);
    LdaImm(kCardY);
    Sta(Yd(0x78) + y);
    LdxImm(0x00);
    Cpy(0x04);
    if (Z()) goto CODE_26CB26;
    Inx();
    Cpy(0x0C);
    if (!Z()) goto CODE_26CB32;
CODE_26CB26:
    Lda(kCardFlash + x);
    if (Z()) goto CODE_26CB32;
    Lsr();
    Lsr();
    Lsr();
    And(0x0E);
    goto CODE_26CB34;
CODE_26CB32:
    LdaImm(kCardProp);
CODE_26CB34:
    Sta(Pr(0x78) + y);
    Ldx(0x03);
    LdaImm(kCardXLeft);
    Cpy(0x0C);
    if (!C()) goto CODE_26CB41;
    LdaImm(kCardXRight);
CODE_26CB41:
    Clc();
    AdcM(kDATA_21EC8E + x);
    Sta(Xd(0x78) + y);
    Tya();
    Lsr();
    Lsr();
    Tay();
    LdaImm(0x02);
    Sta(Sz(0x78) + y);
CODE_26CB51:
    Lda(0x00);
    Clc();
    Adc(0x04);
    Sta(0x00);
    DecM(0x01);
    Dex();
    if (N()) goto CODE_26CB5F;
    goto CODE_26CB04;
CODE_26CB5F:
    LdaImm(0x0C);
    Sta(0x00);
    LdaImm(IndividualPlayerData::ReserveSlots(1) - IndividualPlayerData::ReserveSlots(0) + 0x02);
    Ldy(0x01);
    if (N()) goto CODE_26CB00;
}

// CODE_26CB6A ($26CB6A; line 54721): Luigi's coin counter's stripe ($0F = 1).
void LevelEngine::CODE_26CB6A() {
    Phx();
    Rep(0x30);
    LdaImm(0x0010);
    Sta(0x00);
    LdyImm(0x0008);
    CODE_26CB82();
}

// CODE_26CB77 ($26CB77; line 54729): Mario's ($0F = 0).
void LevelEngine::CODE_26CB77() {
    Phx();
    Rep(0x30);
    LdaImm(0x0008);
    Sta(0x00);
    LdyImm(0x0000);
    CODE_26CB82();
}

// CODE_26CB82 ($26CB82; line 54735): the stripe's eight bytes, the count's
// digit patched in (Mario's leading tile too), and the upload index moved on
// by six; the X CODE_26CB6A/CODE_26CB77 pushed comes back.
void LevelEngine::CODE_26CB82() {
    Ldx(Ram::Global_StripeImageUploadIndexLo);
CODE_26CB85:
    Lda(kDATA_21EC7C + y);
    Sta(StripeImageUploadTable::LowByte(0) + x);
    Inx();
    Inx();
    Iny();
    Iny();
    CpyM(0x00);
    if (!Z()) goto CODE_26CB85;
    Sep(0x30);
    Ldy(0x0F);
    Lda(kDATA_21EC8C + y);
    Clc();
    AdcM(Ram::BattleMode_MariosCoinCount + y);
    Sta(Ram::Global_StripeImageUploadTable - 0x07 + x);
    Tya();
    if (!Z()) goto CODE_26CBA9;
    LdaImm(kCoinCounterFirstDigitMario);
    Sta(Ram::Global_StripeImageUploadTable - 0x03 + x);
CODE_26CBA9:
    Dex();
    Dex();
    Stx(Ram::Global_StripeImageUploadIndexLo);
    Plx();
}

// --- bank $26: the round ---------------------------------------------------------------------

// SMB3_BattleMode_ProcessBattleMode_Main ($26CBB0; line 54766): the frame.
// Start (not while a win or the round's start runs) toggles the pause:
// the music's volume, the pause sound, and the fifteen freeze counts saved
// or restored; while paused they are held at $FF. Then the round's state.
void LevelEngine::SMB3_BattleMode_ProcessBattleMode_Main() {
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    OraM(kRoundStartFreeze);
    if (!Z()) goto CODE_26CBF6;
    Lda(Ram::Global_ControllerPress1P1);
    OraM(Ram::Global_ControllerPress1P2);
    And(Joy::Start >> 8);
    if (Z()) goto CODE_26CBF6;
    Lda(kPaused);
    Eor(0x01);
    Sta(kPaused);
    if (!Z()) goto CODE_26CBE1;
    LdaImm(Def::LevelMusic_RestoreVolumeCommand);
    Sta(Ram::Global_MusicCh1);
    LdaImm(Def::Define_SMAS_Sound0060_Pause1);
    Sta(Ram::Global_SoundCh1);
    LdxImm(0x0E);
CODE_26CBD6:
    Lda(kPausedFreezeSave + x);
    Sta(kPlayerFreeze + x);
    Dex();
    if (!N()) goto CODE_26CBD6;
    goto CODE_26CBF6;  // BMI: always
CODE_26CBE1:
    LdaImm(Def::LevelMusic_LowerVolumeCommand);
    Sta(Ram::Global_MusicCh1);
    LdaImm(Def::Define_SMAS_Sound0060_Pause1);
    Sta(Ram::Global_SoundCh1);
    LdxImm(0x0E);
CODE_26CBED:
    Lda(kPlayerFreeze + x);
    Sta(kPausedFreezeSave + x);
    Dex();
    if (!N()) goto CODE_26CBED;
CODE_26CBF6:
    Lda(kPaused);
    if (Z()) goto CODE_26CC05;
    LdxImm(0x0E);
    LdaImm(0xFF);
CODE_26CBFF:
    Sta(kPlayerFreeze + x);
    Dex();
    if (!N()) goto CODE_26CBFF;
CODE_26CC05:
    CODE_26CC09();
}

// CODE_26CC09 ($26CC09; line 54815): `JMP (DATA_26CC11,x)` on the state.
void LevelEngine::CODE_26CC09() {
    Lda(Ram::BattleMode_CurrentState);
    Asl();
    Tax();
    DATA_26CC11();
}

// DATA_26CC11 ($26CC11; line 54821): the round's two states, on X.
void LevelEngine::DATA_26CC11() {
    switch (x) {
        case 0x00: SMB3_BattleMode_State00_InitializeRound_Main(); return;
        case 0x02: SMB3_BattleMode_State01_ProcessGameplay_Main(); return;
        default: DispatchOverrun("DATA_26CC11", x >> 1);
    }
}

// SMB3_BattleMode_ResetCoinCounterPalettes_Main ($26CC15; line 54828): both
// coin counters' palettes (CODE_26F6EF, rows 4 and 5).
void LevelEngine::SMB3_BattleMode_ResetCoinCounterPalettes_Main() {
    LdxImm(0x40);
    LdyImm(0x00);
    CODE_26F6EF();
    LdxImm(0x50);
    LdyImm(0x20);
    CODE_26F6EF();
}

// SMB3_BattleMode_State00_InitializeRound_Main ($26CC24; line 54841): the
// round's init -- both poses $10, $1800-$1A01 cleared, the first stage's
// round-number text, the eight smoke sprites off, the counters, both
// players big, the RNG seeded from the frame counter, the stage in $199A
// (through a pointless DB = $26 wrapper), the coin counters' palettes and
// the hidden mushroom's place (CODE_26CCCD).
void LevelEngine::SMB3_BattleMode_State00_InitializeRound_Main() {
    Rep(0x30);
    LdaImm(0x0010);
    Sta(Ram::BattleMode_MariosPose);
    Sta(Ram::BattleMode_LuigisPose);
    LdyImm(0x0200);
    LdaImm(0x0000);
CODE_26CC33:
    Sta(Ram::BattleMode_MariosState + y);
    Dey();
    Dey();
    if (!N()) goto CODE_26CC33;
    Sep(0x30);
    Lda(Ram::BattleMode_CurrentStage);
    if (!Z()) goto CODE_26CC4C;
    Stz(0x1A69);
    LdaImm(0x04);
    Sta(0x1A68);
    Stz(Ram::BattleMode_DisplayRoundNumberTextFlag);
CODE_26CC4C:
    LdaImm(0xFF);
    for (uint32_t i = 0; i < 8; ++i) Sta(Ram::BattleSmokeSpr_AnimationFrame + i);
    Sta(kRoundStartFreeze);
    Stz(kPowSwapTimer);
    Stz(0x1A35);
    Stz(0x1A2A);
    Stz(Ram::BattleMode_CoinWinPaletteAnimationIndex);
    LdaImm(0x01);
    Sta(Ram::BattleMode_MariosPowerUp);
    Sta(Ram::BattleMode_LuigisPowerUp);
    Sta(Ram::BattleMode_MushroomSpawnCounter);
    Stz(Ram::BattleMode_CoinWinTileAnimationIndex);
    LdaImm(0x04);
    Sta(0x1A33);
    Sta(Ram::BattleMode_RoundNumberTextAnimationFrameCounter);
    Stz(Ram::BattleMode_RoundNumberTextAnimationFrame);
    LdaImm(0xF0);
    Sta(0x1A37);
    Stz(0x1A3E);
    Stz(0x1A31);
    Stz(0x1A32);
    Stz(Ram::BattleMode_PreventMysteryMushroomSpawns);
    Stz(Ram::BattleMode_PreventMushroomSpawns);
    Stz(0x19BC);
    Lda(Ram::Global_FrameCounter);
    Ora(0x91);
    Sta(kRand0);
    IncM(Ram::BattleMode_CurrentState);
    Phb();
    Phk(0x26);
    Plb();
    Lda(Abs(static_cast<uint16_t>(Ram::BattleMode_CurrentStage)));
    Sta(Abs(0x199A));
    Plb();
    LdxImm(0x40);
    LdyImm(0x00);
    CODE_26F6EF();
    LdxImm(0x50);
    LdyImm(0x20);
    CODE_26F6EF();
    Stz(0x19BB);
    Stz(0x19BD);
    CODE_26CCCD();
}

// CODE_26CCCD ($26CCCD; line 54911): the hidden mushroom's X and Y.
void LevelEngine::CODE_26CCCD() {
    CODE_26CCE1();
    Lda(0x01);
    Sta(Ram::BattleMode_HiddenMushroomXPos);
    Lda(0x02);
    Sta(Ram::BattleMode_HiddenMushroomYPos);
    IncM(0x19BB);
    Ldx(kCurrentPlayer);
}

// CODE_26CCE1 ($26CCE1; line 54923): a random block column 0-$0B and row:
// $01 the X (column * $10, skipping the middle four on the lower rows) and
// $02 the Y ($60/$70 on the upper ledges, DATA_21ED15 on the sides).
void LevelEngine::CODE_26CCE1() {
CODE_26CCE1_Loop:
    CODE_25F805();
    And(0x0F);
    Cmp(0x0C);
    if (C()) goto CODE_26CCE1_Loop;
    Sta(0x00);
    CODE_25F805();
    And(0x03);
    if (Z()) goto CODE_26CD18;
    Cmp(0x03);
    if (Z()) goto CODE_26CD18;
    Lda(0x00);
    Cmp(0x0A);
    if (!C()) goto CODE_26CD0A;
    Clc();
    Adc(0x04);
CODE_26CD02:
    Pha();
    LdaImm(0x70);
    Sta(0x02);
    Pla();
    goto CODE_26CD28;
CODE_26CD0A:
    Cmp(0x02);
    if (!C()) goto CODE_26CD02;
    Pha();
    LdaImm(0x60);
    Sta(0x02);
    Pla();
    Ina();
    Ina();
    goto CODE_26CD28;
CODE_26CD18:
    Lsr();
    Tay();
    Lda(kDATA_21ED15 + y);
    Sta(0x02);
    Lda(0x00);
    Cmp(0x06);
    if (!C()) goto CODE_26CD28;
    Clc();
    Adc(0x04);
CODE_26CD28:
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(0x01);
}

// SMB3_BattleMode_State01_ProcessGameplay_Main ($26CD8E; line 55035): the
// round's frame.
void LevelEngine::SMB3_BattleMode_State01_ProcessGameplay_Main() {
    SMB3_BattleMode_DrawCollectedCards_Main();
    SMB3_BattleMode_CheckIfPlayerHas3Cards_Main();
    SMB3_BattleMode_ProcessPlayers_Main();
    SMB3_BattleMode_HandleSpawningSprites_Main();
    SMB3_BattleMode_ProcessSprites_Main();
    SMB3_BattleMode_DrawBounceSprite_Main();
    SMB3_BattleMode_ProcessPOWBlock_Main();
    CODE_26EE6B();
    SMB3_BattleMode_ProcessSmokeSprites_Main();
    SMB3_BattleMode_Handle5CoinWinEffects_Main();
    SMB3_BattleMode_HandleRoundStart_Main();
    SMB3_BattleMode_DrawPauseText_Main();
}

// CODE_26CE33 ($26CE33; line 55134): a squished player loses his newest
// card -- it flies out of him as sprite slot $0B (a moving card, ID $0C-$0E)
// if that slot is free. X comes back as the player.
void LevelEngine::CODE_26CE33() {
    LdxImm(0x02);
    Txy();
    Lda(kCurrentPlayer);
    if (Z()) goto CODE_26CE3D;
    LdyImm(IndividualPlayerData::ReserveSlots(1) - IndividualPlayerData::ReserveSlots(0) + 0x02);
CODE_26CE3D:
    Sty(0x00);
    Lda(Cards(0) + y);
    if (!Z()) goto CODE_26CE4C;
    Dey();
    Dex();
    if (!N()) goto CODE_26CE3D;
    Ldx(kCurrentPlayer);
    return;
CODE_26CE4C:
    LdxImm(0x0B);
CODE_26CE4E:
    // Only slot $0B is ever tried: the DEX lands on the CPX's $0A.
    Lda(Ram::BattleNorSpr_CurrentStatus + x);
    if (Z()) goto CODE_26CE5C;
    Dex();
    Cpx(0x0A);
    if (!Z()) goto CODE_26CE4E;
    Ldx(kCurrentPlayer);
    return;
CODE_26CE5C:
    Lda(Cards(0) + y);
    Tay();
    Clc();
    Adc(Def::SpriteID_BattleNorSpr0C_MovingCard - 0x01);
    Sta(Ram::BattleNorSpr_SpriteID + x);
    Lda(kDATA_21ECB9 + y);
    Sta(Ram::BattleNorSpr_YSpeed + x);
    IncM(Ram::BattleNorSpr_CurrentStatus + x);
    Ldy(0x00);
    LdaImm(0x00);
    Sta(Cards(0) + y);
    CODE_26DD0B();
    Ldy(kCurrentPlayer);
    Lda(Ram::BattleMode_MariosXPosLo + y);
    Sta(Ram::BattleNorSpr_XPosLo + x);
    Asl();
    LdaImm(0x06);
    if (!C()) goto CODE_26CE89;
    LdaImm(0xFA);
CODE_26CE89:
    Sta(Ram::BattleNorSpr_XSpeed + x);
    Lda(Ram::BattleMode_MariosYPosLo + y);
    Sta(Ram::BattleNorSpr_YPosLo + x);
    Lda(Ram::BattleMode_MariosPowerUp + y);
    if (!Z()) goto CODE_26CEA0;
    Lda(Ram::BattleNorSpr_YPosLo + x);
    Clc();
    Adc(0x10);
    Sta(Ram::BattleNorSpr_YPosLo + x);
CODE_26CEA0:
    Stz(Ram::BattleNorSpr_YPosHi + x);
    LdaImm(0x20);
    Sta(Ram::BattleNorSpr_DecrementingTable7E18E9 + x);
    Ldx(kCurrentPlayer);
}

// --- bank $26: the players --------------------------------------------------------------------

// SMB3_BattleMode_ProcessPlayers_Main ($26CEAC; line 55201): the controller
// merge, no input during a win, then each player (Luigi first): opposite
// d-pad directions cancelled, the death and card-flash timers, his frame
// (CODE_26CF04); then the player-vs-player contact (CODE_26D9E9, not while
// paused) and the graphics pointers.
void LevelEngine::SMB3_BattleMode_ProcessPlayers_Main() {
    CODE_23DF67();
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_26CEBC;
    Stz(kPaused);
    Stz(Ram::Global_ControllerHold1P1);
    Stz(Ram::Global_ControllerHold1P2);
CODE_26CEBC:
    LdxImm(0x01);
CODE_26CEBE:
    Stx(kCurrentPlayer);
    Lda(Ram::Global_ControllerHold1P1 + x);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8));
    Cmp((Joy::DPadL >> 8) | (Joy::DPadR >> 8));
    if (!Z()) goto CODE_26CECB;
    DecM(Ram::Global_ControllerHold1P1 + x);
CODE_26CECB:
    Lda(Ram::Global_ControllerHold1P1 + x);
    And((Joy::DPadU >> 8) | (Joy::DPadD >> 8));
    Cmp((Joy::DPadU >> 8) | (Joy::DPadD >> 8));
    if (!Z()) goto CODE_26CED9;
    Lda(Ram::Global_ControllerHold1P1 + x);
    And((Joy::DPadU >> 8) ^ 0xFF);
    Sta(Ram::Global_ControllerHold1P1 + x);
CODE_26CED9:
    Lda(kPaused);
    if (!Z()) goto CODE_26CEEE;
    Lda(Ram::BattleMode_MariosDeathFreezeTimer + x);
    if (Z()) goto CODE_26CEE6;
    DecM(Ram::BattleMode_MariosDeathFreezeTimer + x);
CODE_26CEE6:
    Lda(kCardFlash + x);
    if (Z()) goto CODE_26CEEE;
    DecM(kCardFlash + x);
CODE_26CEEE:
    // X comes back from the player's frame as it left it (player state 0's
    // round end leaves it one higher).
    CODE_26CF04();
    Stz(kPlayerSnapY + x);
    Dex();
    if (!N()) goto CODE_26CEBE;
    Lda(kPaused);
    if (!Z()) goto CODE_26CEFF;
    CODE_26D9E9();
CODE_26CEFF:
    SMB3_BattleMode_SetPlayerGraphicsPointer_Main();
}

// CODE_26CF04 ($26CF04; line 55251): one player's frame -- the win, a
// freeze count, the round's start, the POW's swap (the power-ups, or both
// players' places, on the frames $19C0 is a multiple of 4), a hurt, or his
// state.
void LevelEngine::CODE_26CF04() {
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) goto CODE_26CF0C;
    CODE_26CF8D();
    return;
CODE_26CF0C:
    Lda(kPlayerFreeze + x);
    if (Z()) goto CODE_26CF19;
    DecM(kPlayerFreeze + x);
    if (Z()) goto CODE_26CF19;
    CODE_26CFBA();
    return;
CODE_26CF19:
    Lda(Ram::BattleMode_MariosState + x);
    if (Z()) goto CODE_26CF26;
    Lda(kRoundStartFreeze);
    if (Z()) goto CODE_26CF26;
    CODE_26CFBF();
    return;
CODE_26CF26:
    Lda(kPowSwapTimer);
    if (Z()) goto CODE_26CF80;
    Txa();
    if (Z()) goto CODE_26CF31;
    CODE_26CFBF();
    return;
CODE_26CF31:
    Lda(kPowSwapTimer);
    And(0x03);
    if (!Z()) goto CODE_26CF7A;
    Lda(Ram::BattleMode_MariosPowerUp);
    EorM(Ram::BattleMode_LuigisPowerUp);
    if (Z()) goto CODE_26CF50;
    Lda(Ram::BattleMode_MariosPowerUp);
    Pha();
    Lda(Ram::BattleMode_LuigisPowerUp);
    Sta(Ram::BattleMode_MariosPowerUp);
    Pla();
    Sta(Ram::BattleMode_LuigisPowerUp);
    goto CODE_26CF7A;
CODE_26CF50:
    Lda(Ram::BattleMode_MariosXPosLo);
    Pha();
    Lda(Ram::BattleMode_LuigisXPosLo);
    Sta(Ram::BattleMode_MariosXPosLo);
    Pla();
    Sta(Ram::BattleMode_LuigisXPosLo);
    Lda(Ram::BattleMode_MariosYPosLo);
    Pha();
    Lda(Ram::BattleMode_LuigisYPosLo);
    Sta(Ram::BattleMode_MariosYPosLo);
    Pla();
    Sta(Ram::BattleMode_LuigisYPosLo);
    Lda(Ram::BattleMode_MariosYPosHi);
    Pha();
    Lda(Ram::BattleMode_LuigisYPosHi);
    Sta(Ram::BattleMode_MariosYPosHi);
    Pla();
    Sta(Ram::BattleMode_LuigisYPosHi);
CODE_26CF7A:
    DecM(kPowSwapTimer);
    CODE_26CFBF();
    return;
CODE_26CF80:
    Lda(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (!Z()) {
        CODE_26CFCA();
        return;
    }
    Ldy(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) {
        CODE_26CFDF();
        return;
    }
    CODE_26CF8D();
}

// CODE_26CF8D ($26CF8D; line 55321): during a win: Luigi's frame goes on
// only while he is dead; Mario's (X = 0) draws "x WIN", counts the win
// timer down, and at its end holds it at 1 and ends the round.
void LevelEngine::CODE_26CF8D() {
    Txa();
    if (Z()) goto CODE_26CF99;
    Lda(Ram::BattleMode_MariosState + x);
    Cmp(0x02);
    if (Z()) {
        CODE_26CFDF();
        return;
    }
    CODE_26CFBA();
    return;
CODE_26CF99:
    SMB3_BattleMode_DrawXWinText_Main();
    DecM(Ram::BattleMode_PlayerHasWonTimer);
    Lda(Ram::BattleMode_MariosState);
    Cmp(0x02);
    if (Z()) {
        CODE_26CFDF();
        return;
    }
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (!Z()) {
        CODE_26CFBA();
        return;
    }
    IncM(Ram::BattleMode_PlayerHasWonTimer);
    CODE_26D217();
    CODE_26CFB1();
}

// CODE_26CFB1 ($26CFB1; line 55339): the round is over -- $0014 ends main
// code's loop, and the state goes back to 0.
void LevelEngine::CODE_26CFB1() {
    LdaImm(0x01);
    Sta(Abs(kFlag14));
    Stz(Ram::BattleMode_CurrentState);
    CODE_26CFB9();
}

// CODE_26CFB9 ($26CFB9; line 55343): RTS.
void LevelEngine::CODE_26CFB9() {}

// CODE_26CFBA ($26CFBA; line 55346): a frozen player (state 0: nothing).
void LevelEngine::CODE_26CFBA() {
    Lda(Ram::BattleMode_MariosState + x);
    if (Z()) {
        CODE_26CFB9();
        return;
    }
    CODE_26CFBF();
}

// CODE_26CFBF ($26CFBF; line 55349): paused, winning or swapping: the snap
// (CODE_26CFCA), else only the drawing.
void LevelEngine::CODE_26CFBF() {
    Lda(kPaused);
    OraM(Ram::BattleMode_PlayerHasWonTimer);
    OraM(kPowSwapTimer);
    if (Z()) {
        // CODE_26CFDB, CODE_26CFCA's tail.
        CODE_26D217();
        return;
    }
    CODE_26CFCA();
}

// CODE_26CFCA ($26CFCA; line 55354): the Y snapped to $193F within its
// 8-pixel row, then the drawing (CODE_26D217).
void LevelEngine::CODE_26CFCA() {
    Lda(kPlayerSnapY + x);
    if (Z()) goto CODE_26CFDB;
    Lda(Ram::BattleMode_MariosYPosLo + x);
    And(0xF8);
    Clc();
    AdcM(kPlayerSnapY + x);
    Sta(Ram::BattleMode_MariosYPosLo + x);
CODE_26CFDB:
    CODE_26D217();
}

// CODE_26CFDF ($26CFDF; line 55366): `JMP (DATA_26CFE8,x)` on the player's
// state, with the player in Y.
void LevelEngine::CODE_26CFDF() {
    Txy();
    Lda(Ram::BattleMode_MariosState + x);
    Asl();
    Tax();
    DATA_26CFE8();
}

// DATA_26CFE8 ($26CFE8; line 55373): the player's four states, on X.
void LevelEngine::DATA_26CFE8() {
    switch (x) {
        case 0x00: SMB3_BattleMode_PlayerState00_Initialization_Main(); return;
        case 0x02: SMB3_BattleMode_PlayerState01_Normal_Main(); return;
        case 0x04: SMB3_BattleMode_PlayerState02_Dead_Main(); return;
        case 0x06: SMB3_BattleMode_PlayerState03_Climbing_Main(); return;
        default: DispatchOverrun("DATA_26CFE8", x >> 1);
    }
}

// SMB3_BattleMode_PlayerState00_Initialization_Main ($26CFF0; line 55382):
// a player placed at his start (X, facing, Y $80, still), state 1 -- or,
// while his death freeze runs, nothing until its last frame, which ends
// the round won by the other player ($078C = X + 1).
void LevelEngine::SMB3_BattleMode_PlayerState00_Initialization_Main() {
    Tyx();
    Ldy(Ram::BattleMode_MariosDeathFreezeTimer + x);
    if (Z()) goto CODE_26D000;
    Dey();
    if (!Z()) {
        CODE_26D01E();
        return;
    }
    Inx();
    Stx(kRoundLoser);
    CODE_26CFB1();
    return;
CODE_26D000:
    Stz(Ram::BattleMode_MariosXSpeed + x);
    Stz(Ram::BattleMode_MariosYSpeed + x);
    LdaImm(0x01);
    Sta(Ram::BattleMode_MariosState + x);
    Txa();
    Tay();
    Lda(kDATA_21ECC1 + y);
    Sta(Ram::BattleMode_MariosFacingDirection + x);
    LdaImm(0x80);
    Sta(Ram::BattleMode_MariosYPosLo + x);
    Lda(kDATA_21ECBD + y);
    Sta(Ram::BattleMode_MariosXPosLo + x);
    CODE_26D01E();
}

// CODE_26D01E ($26D01E; line 55406): RTS.
void LevelEngine::CODE_26D01E() {}

// SMB3_BattleMode_PlayerState01_Normal_Main ($26D01F; line 55412): the
// normal player -- controls and physics (CODE_26D027), then the drawing.
void LevelEngine::SMB3_BattleMode_PlayerState01_Normal_Main() {
    Tyx();
    CODE_26D027();
    CODE_26D217();
}

// CODE_26D027 ($26D027; line 55419): landing ends a duck; Up or Down into a
// vine's tile ($C0 at the head) starts climbing (state 3, drawn blinking
// while hurt, the hurt timer frozen until a button); Down on the ground
// ducks a big player; a hurt animation, or a squish (at its 8th frame the
// player loses a card, CODE_26CE33), takes the controls away; then the X
// speed steps one toward the walking or running top speed for his
// power-up in the held direction, into CODE_26D10A. With no direction
// held, CODE_26D10D.
void LevelEngine::CODE_26D027() {
    Lda(Ram::BattleMode_MariosTileCollisionFlags + x);
    And(0x04);
    if (Z()) goto CODE_26D031;
    Stz(Ram::BattleMode_MariosIsDuckingFlag + x);
CODE_26D031:
    Lda(Ram::BattleMode_DisableMarioToLuigiCollision);
    if (!Z()) goto CODE_26D094;
    Lda(Ram::Global_ControllerHold1P1 + x);
    And((Joy::DPadU >> 8) | (Joy::DPadD >> 8));
    if (Z()) goto CODE_26D094;
    Bit(Ram::BattleMode_MariosTileCollisionFlags + x);
    if (!Z()) goto CODE_26D081;
    Lda(Ram::BattleMode_TileMariosHeadIsIn + x);
    Cmp(0xC0);
    if (!Z()) goto CODE_26D094;
    Stz(Ram::BattleMode_MariosXSpeed + x);
    Stz(Ram::BattleMode_MariosYSpeed + x);
    LdaImm(0x03);
    Sta(Ram::BattleMode_MariosState + x);
    Lda(Ram::BattleMode_MariosHurtTimer + x);
    if (Z()) goto CODE_26D07E;
    Lda(Ram::BattleMode_MariosFreezeHurtTimerFlag + x);
    if (Z()) goto CODE_26D066;
    Lda(Ram::Global_ControllerHold1P1 + x);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8) | (Joy::DPadU >> 8) | (Joy::DPadD >> 8) | Joy::X | (Joy::Y >> 8) |
        Joy::A | (Joy::B >> 8));
    if (Z()) goto CODE_26D078;
    Stz(Ram::BattleMode_MariosFreezeHurtTimerFlag + x);
CODE_26D066:
    Lda(kPaused);
    if (!Z()) goto CODE_26D078;
    DecM(Ram::BattleMode_MariosHurtTimer + x);
    Lda(Ram::BattleMode_MariosHurtTimer + x);
    BitImm(0x01);
    if (!Z()) {
        CODE_26D01E();
        return;
    }
    SMB3_BattleMode_DrawPlayerSprite_Main();
    return;
CODE_26D078:
    Lda(Ram::Global_FrameCounter);
    BitImm(0x01);
    if (!Z()) {
        CODE_26D01E();
        return;
    }
CODE_26D07E:
    SMB3_BattleMode_DrawPlayerSprite_Main();
    return;
CODE_26D081:
    BitImm(Joy::DPadD >> 8);
    if (Z()) goto CODE_26D094;
    Lda(Ram::BattleMode_MariosPowerUp + x);
    if (Z()) goto CODE_26D094;
    LdaImm(0xFF);
    Sta(Ram::BattleMode_MariosIsDuckingFlag + x);
    Stz(Ram::BattleMode_MariosYSpeed + x);
    Stz(Ram::Global_ControllerHold1P1 + x);
CODE_26D094:
    Lda(Ram::BattleMode_MariosHurtAnimationTimer);
    OraM(Ram::BattleMode_LuigisHurtAnimationTimer);
    if (!Z()) goto CODE_26D0AF;
    Lda(Ram::Global_ControllerHold1P1 + x);
    if (Z()) goto CODE_26D0A3;
    Stz(Ram::BattleMode_MariosUnusedFlashingTimer + x);
CODE_26D0A3:
    Lda(Ram::BattleMode_MariosSquishAnimationTimer + x);
    if (Z()) goto CODE_26D0B3;
    Cmp(0x08);
    if (!Z()) goto CODE_26D0AF;
    CODE_26CE33();
CODE_26D0AF:
    Stz(Ram::Global_ControllerHold1P1 + x);
    Stz(Ram::Global_ControllerPress1P1 + x);
CODE_26D0B3:
    Lda(Ram::BattleMode_MariosPowerUp + x);
    Tay();
    Lda(Ram::Global_ControllerHold1P1 + x);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8));
    if (Z()) {
        CODE_26D10D();
        return;
    }
    Sta(Ram::BattleMode_MariosFacingDirection + x);
    Lsr();
    if (!C()) goto CODE_26D0E7;
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(Joy::X | (Joy::Y >> 8));
    if (Z()) goto CODE_26D0D5;
    Lda(Ram::BattleMode_MariosXSpeed + x);
    CmpM(kDATA_21ED2E + y);
    if (!N()) goto CODE_26D0D2;
    Ina();
CODE_26D0D2:
    CODE_26D10A();
    return;
CODE_26D0D5:
    Lda(Ram::BattleMode_MariosXSpeed + x);
    CmpM(kDATA_21ED2A + y);
    if (Z()) goto CODE_26D0E4;
    if (!N()) goto CODE_26D0E3;
    Ina();
    CODE_26D10A();
    return;
CODE_26D0E3:
    Dea();
CODE_26D0E4:
    CODE_26D10A();
    return;
CODE_26D0E7:
    Iny();
    Iny();
    Lda(Ram::Global_ControllerHold1P1 + x);
    And(Joy::X | (Joy::Y >> 8));
    if (Z()) goto CODE_26D0FB;
    Lda(Ram::BattleMode_MariosXSpeed + x);
    CmpM(kDATA_21ED2E + y);
    if (N()) goto CODE_26D0F8;
    Dea();
CODE_26D0F8:
    CODE_26D10A();
    return;
CODE_26D0FB:
    Lda(Ram::BattleMode_MariosXSpeed + x);
    CmpM(kDATA_21ED2A + y);
    if (Z()) {
        CODE_26D10A();
        return;
    }
    if (N()) goto CODE_26D109;
    Dea();
    CODE_26D10A();
    return;
CODE_26D109:
    Ina();
    CODE_26D10A();
}

} // namespace Games::SMB3
