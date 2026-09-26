// Battle Mode (M9 unit d), $26F678-$26F71A plus the shared routines Battle
// Mode reaches outside its banks: register-level LevelEngine members, one
// per listing routine.
//
// Battle Mode's own code here is the five-coin win's flashing
// (SMB3_BattleMode_Handle5CoinWinEffects) and its palette writer
// (CODE_26F6EF). The rest are routines the Game already has, reached from
// Battle Mode's engine code (all three calls are in bank $25, M9a's):
//
//   CODE_25F05A   JSL SMB3_UploadMusicBank_Level ($008B47)   -> HostCall
//                 JSL CODE_29C82B                            -> HostCall
//   $25F0A6       JSL SMB3_GraphicsDecompressionRoutines_Main -> register copy (A/X/Y in)
//   $25F1E1       JSL SMB3_DMADataBlockToRAM_Main ($00866D)  -> register copy (A/Y in)
//
// The two forwarders take no register input: Game runs its own copy
// (UploadMusicBankLevel / LoadPalettes_CODE_29C82B) through
// Game::EngineHostCall. The decompressor and the WRAM DMA take their
// arguments in A/X/Y, which HostCall cannot carry, so they are translated
// again at register level (the decompressor is LevelSetup's copy, already
// checked against the cartridge). CODE_29C82B's inner routines and
// SMB3_HandleSPCUploads are reached only from inside the forwarded
// routines, so they stay Untranslated.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. SMB3_DMADataBlockToRAM ($00866D) and
// SMB3_HandleSPCUploads ($008BAC) are SMAS routines with no labels.json
// address: theirs are the JSL/JSR operands in the cartridge ($25F1F9,
// $008B5F). No routine here ends `PLA / PLA / RTS`.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $26.
constexpr uint32_t kDATA_26F71B = 0x26F71B;  // the five-coin flash's colours: four $10-byte frames

// Battle Mode's scratch counters with no RAM-map name.
constexpr uint32_t kBattleUnknown1A3A = 0x1A3A;  // 16-bit, incremented every frame
constexpr uint32_t kBattleUnknown1A3C = 0x1A3C;  // 16-bit, incremented every frame
constexpr uint32_t kBattleWinningPlayer = 0x078C;  // bit 0: which player's coin counter flashes

constexpr uint8_t kCoinsToWin = 0x05;
constexpr uint8_t kCoinWinTileFrames = 0x06;  // CoinWinTileAnimationIndex runs 0-5
// Luigi's half of the palette rows (colours $67-$6F + $10).
constexpr uint8_t kLuigiPaletteOffset = 0x20;

} // namespace

// CODE_26F678 ($26F678; line 61298): the `RTS` that ends the routine above
// it (SMB3_BattleMode_UpdateSpritePosition, M9c's), shared as an exit by
// SMB3_BattleMode_Handle5CoinWinEffects' early returns.
void LevelEngine::CODE_26F678() {}

// SMB3_BattleMode_Handle5CoinWinEffects_Main ($26F679; line 61304): two
// frame counters, then -- while a win is being shown, every fourth frame,
// and only for a player on five coins -- the 1-up sound (if channel 3 is
// free), the next of four flash colours for that player's palette rows, and
// the coin counter redrawn with the next of six animation tiles in place of
// the count (index 0 draws the count itself). The count is put back after.
void LevelEngine::SMB3_BattleMode_Handle5CoinWinEffects_Main() {
    Rep(0x30);
    IncM(kBattleUnknown1A3C);
    IncM(kBattleUnknown1A3A);
    Sep(0x30);
    Lda(Ram::BattleMode_PlayerHasWonTimer);
    if (Z()) { CODE_26F678(); return; }
    BitImm(0x03);
    if (!Z()) { CODE_26F678(); return; }
    Lda(kBattleWinningPlayer);
    And(0x01);
    Sta(0x0F);
    Tax();
    Lda(Ram::BattleMode_MariosCoinCount + x);
    Cmp(kCoinsToWin);
    if (!Z()) { CODE_26F678(); return; }
    Lda(Reg::APUPort3);
    if (!Z()) goto CODE_26F6A5;
    LdaImm(Def::Define_SMAS_Sound0063_1up);
    Sta(Ram::Global_SoundCh3);
CODE_26F6A5:
    LdyImm(0x00);
    Lda(0x0F);
    if (Z()) goto CODE_26F6AD;
    LdyImm(kLuigiPaletteOffset);
CODE_26F6AD:
    IncM(Ram::BattleMode_CoinWinPaletteAnimationIndex);
    Lda(Ram::BattleMode_CoinWinPaletteAnimationIndex);
    And(0x03);
    Asl();
    Asl();
    Asl();
    Asl();
    Tax();
    CODE_26F6EF();
    Ldx(0x0F);
    Lda(Ram::BattleMode_MariosCoinCount + x);
    Pha();
    Lda(Ram::BattleMode_CoinWinTileAnimationIndex);
    if (Z()) goto CODE_26F6CE;
    Sta(Ram::BattleMode_MariosCoinCount + x);
    CODE_26CB77();
CODE_26F6CE:
    IncM(Ram::BattleMode_CoinWinTileAnimationIndex);
    Lda(Ram::BattleMode_CoinWinTileAnimationIndex);
    Cmp(kCoinWinTileFrames);
    if (!C()) goto CODE_26F6DB;
    Stz(Ram::BattleMode_CoinWinTileAnimationIndex);
CODE_26F6DB:
    Lda(Ram::BattleMode_CoinWinTileAnimationIndex);
    if (Z()) goto CODE_26F6E8;
    Ldx(0x0F);
    Sta(Ram::BattleMode_MariosCoinCount + x);
    CODE_26CB6A();
CODE_26F6E8:
    Ldx(0x0F);
    Pla();
    Sta(Ram::BattleMode_MariosCoinCount + x);
}

// CODE_26F6EF ($26F6EF; line 61367): colours $67-$69 and $6E-$6F (+ Y/2)
// from frame X of DATA_26F71B. The frame's fourth word (+$06) is skipped.
void LevelEngine::CODE_26F6EF() {
    Rep(0x30);
    Phb();
    Phk(0x26);
    Plb();
    Lda(kDATA_26F71B + x);
    Sta(PaletteMirror::LowByte(0x67) + y);
    Lda(kDATA_26F71B + 0x02 + x);
    Sta(PaletteMirror::LowByte(0x68) + y);
    Lda(kDATA_26F71B + 0x04 + x);
    Sta(PaletteMirror::LowByte(0x69) + y);
    Lda(kDATA_26F71B + 0x08 + x);
    Sta(PaletteMirror::LowByte(0x6E) + y);
    Lda(kDATA_26F71B + 0x0A + x);
    Sta(PaletteMirror::LowByte(0x6F) + y);
    Plb();
    Sep(0x30);
    IncM(Ram::Global_UpdateEntirePaletteFlag);
}

// --- the palette loader (bank $29): forwarded to Game -------------------------

// CODE_29C82B ($29C82B; line 85068): the whole palette mirror for the
// tileset in $070A (Battle Mode's $12 takes CODE_29CCB6), the fixed colour
// and $1500 set. Game's LoadPalettes_CODE_29C82B runs it; it takes no
// register input (entered with an 8-bit accumulator, as CODE_25F05A has
// it). The cartridge returns from `SEP #$30 / LDA #$01 / STA $1500 / RTL`,
// so the registers are left that way; X/Y (the last block move's ends)
// are not reproduced -- the one engine caller, CODE_25F05A, loads A next
// and never reads X/Y again. Its stack pushes are masked by the oracle.
void LevelEngine::CODE_29C82B() {
    HostCall(0x29C82B);
    Sep(0x30);
    LdaImm(0x01);
}

// CODE_29C82B's inner routines: reached only from CODE_29C82B (and each
// other), which is forwarded whole to Game, whose copies are
// TilesetPalettes_*, World8Palette_*, OverworldPalettes_*, PlayerPalette_*
// and BattlePalettes_*.
void LevelEngine::CODE_29CAA0() { Untranslated("CODE_29CAA0 ($29CAA0; only inside CODE_29C82B, Game's)"); } // line 85296
void LevelEngine::CODE_29CB36() { Untranslated("CODE_29CB36 ($29CB36; only inside CODE_29C82B, Game's)"); } // line 85366
void LevelEngine::CODE_29CB7E() { Untranslated("CODE_29CB7E ($29CB7E; only inside CODE_29C82B, Game's)"); } // line 85400
void LevelEngine::CODE_29CBC0() { Untranslated("CODE_29CBC0 ($29CBC0; only inside CODE_29C82B, Game's)"); } // line 85431
void LevelEngine::CODE_29CC14() { Untranslated("CODE_29CC14 ($29CC14; only inside CODE_29C82B, Game's)"); } // line 85471
void LevelEngine::CODE_29CC7C() { Untranslated("CODE_29CC7C ($29CC7C; only inside CODE_29C82B, Game's)"); } // line 85522
void LevelEngine::CODE_29CCB6() { Untranslated("CODE_29CCB6 ($29CCB6; only inside CODE_29C82B, Game's)"); } // line 85551

// --- the level music bank (bank $00): forwarded to Game -----------------------

// SMB3_UploadMusicBank_Level ($008B47; line 101705): SEI, $4200/$420C
// cleared, APU port 1 = $FF, $00-$02 = LevelMusicBank ($0C8000), and the
// SPC700 upload handshake (SMB3_HandleSPCUploads). Game's
// UploadMusicBankLevel runs it; no register input. The handshake ends
// `PLP / RTS`, so P comes back as it went in (the forwarder leaves it
// alone); A/X/Y are the handshake's leftovers, which the one engine caller,
// CODE_25F05A, never reads (it loads A next).
void LevelEngine::SMB3_UploadMusicBank_Level() {
    HostCall(0x008B47);
}

// SMB3_HandleSPCUploads_Main ($008BAC; line 127280): reached only from the
// music/sample upload routines, of which Battle Mode's engine reaches just
// SMB3_UploadMusicBank_Level -- forwarded whole to Game.
void LevelEngine::SMB3_HandleSPCUploads_Main() {
    Untranslated("SMB3_HandleSPCUploads_Main ($008BAC; only inside SMB3_UploadMusicBank_Level, Game's)");
}

// --- the WRAM block DMA (bank $00): register copy -----------------------------

// SMB3_DMADataBlockToRAM_Main ($00866D; line 127243), a SMAS routine: DMA
// channel 0 through the WRAM port $2180 -- $00 bytes from $02-$04 to the
// address in A (16-bit) and Y (the bank, 8-bit X).
void LevelEngine::SMB3_DMADataBlockToRAM_Main() {
    Sta(Reg::WRAMAddressLo);
    Sty(Reg::WRAMAddressBank);
    LdaImm(0x8000);  // #(!REGISTER_ReadOrWriteToWRAMPort&$FF<<8)+$00: A to B, one register
    Sta(Dma::Parameters(0));
    Lda(Ram::Global_ScratchRAM02);
    Sta(Dma::SourceLo(0));
    Ldy(Ram::Global_ScratchRAM04);
    Sty(Dma::SourceBank(0));
    Lda(Ram::Global_ScratchRAM00);
    Sta(Dma::SizeLo(0));
    LdyImm(0x01);
    Sty(Reg::DMAEnable);
}

// --- the decompressor (bank $20): register copy -------------------------------
// LevelSetup's translation, repeated here for the engine: the source comes
// in A/X/Y, which a HostCall cannot carry.

// SMB3_GraphicsDecompressionRoutines_Main ($20A1BE; line 110185): the data
// at A/X/Y (lo/hi/bank) into the decompression buffer $7FA500.
void LevelEngine::SMB3_GraphicsDecompressionRoutines_Main() {
    Sta(0x08);
    Stx(0x09);
    Sty(0x0A);
    Stz(0x00);
    LdaImm(static_cast<uint8_t>(Ram::Global_DecompressionBuffer >> 8));
    Sta(0x01);
    LdaImm(static_cast<uint8_t>(Ram::Global_DecompressionBuffer >> 16));
    Sta(0x02);
    SMB3_GraphicsDecompressionRoutines_CODE_20A1CF();
}

// CODE_20A1CF ($20A20A; line 110230).
void LevelEngine::SMB3_GraphicsDecompressionRoutines_CODE_20A1CF() {
    Rep(0x10);
    LdyImm(0x0000);
    SMB3_GraphicsDecompressionRoutines_CODE_20A1D4();
}

// CODE_20A1D4 ($20A20F; line 110233): one command per pass until $FF.
// 000 literal, 001 repeat a byte, 010 alternate two bytes, 011 an
// increasing run, 1xx copy from a big-endian offset into the output.
void LevelEngine::SMB3_GraphicsDecompressionRoutines_CODE_20A1D4() {
CODE_20A1D4:
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    Cmp(0xFF);
    if (!Z()) goto CODE_20A1DE;
    Sep(0x10);
    return;
CODE_20A1DE:
    Sta(0x05);
    And(0xE0);
    Cmp(0xE0);
    if (Z()) goto CODE_20A1F0;
    Pha();
    Lda(0x05);
    Rep(0x20);
    And(0x001F);
    goto CODE_20A202;
CODE_20A1F0:
    Lda(0x05);
    Asl();
    Asl();
    Asl();
    And(0xE0);
    Pha();
    Lda(0x05);
    And(0x03);
    Xba();
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    Rep(0x20);
CODE_20A202:
    Ina();
    Sta(0x03);
    Sep(0x20);
    Pla();
    if (Z()) goto CODE_20A220;
    if (N()) goto CODE_20A252;
    Asl();
    if (!N()) goto CODE_20A22F;
    Asl();
    if (!N()) goto CODE_20A23C;
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    Ldx(0x03);
CODE_20A217:
    StaLongY(0x00);
    Ina();
    Iny();
    Dex();
    if (!Z()) goto CODE_20A217;
    goto CODE_20A1D4;
CODE_20A220:
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    StaLongY(0x00);
    Iny();
    Ldx(0x03);
    Dex();
    Stx(0x03);
    if (!Z()) goto CODE_20A220;
    goto CODE_20A1D4;
CODE_20A22F:
    SMB3_GraphicsDecompressionRoutines_CODE_20A26A();
    Ldx(0x03);
CODE_20A234:
    StaLongY(0x00);
    Iny();
    Dex();
    if (!Z()) goto CODE_20A234;
    goto CODE_20A1D4;
CODE_20A23C:
    SMB3_GraphicsDecompressionRoutines_CODE_20A279();
    Ldx(0x03);
CODE_20A241:
    Xba();
    StaLongY(0x00);
    Iny();
    Dex();
    if (Z()) goto CODE_20A1D4;  // CODE_20A24F: JMP CODE_20A1D4
    Xba();
    StaLongY(0x00);
    Iny();
    Dex();
    if (!Z()) goto CODE_20A241;
    goto CODE_20A1D4;
CODE_20A252:
    SMB3_GraphicsDecompressionRoutines_CODE_20A279();
    Tax();
CODE_20A256:
    Phy();
    Txy();
    LdaLongY(0x00);
    Ply();
    StaLongY(0x00);
    Iny();
    Inx();
    Rep(0x20);
    DecM(0x03);
    Sep(0x20);
    if (!Z()) goto CODE_20A256;
    goto CODE_20A1D4;
}

// CODE_20A26A ($20A2A5; line 110338): the next source byte, stepping
// through LoROM (past $xxFFFF to the next bank's $8000).
void LevelEngine::SMB3_GraphicsDecompressionRoutines_CODE_20A26A() {
    LdaLong(0x08);
    Ldx(0x08);
    Inx();
    if (!Z()) goto CODE_20A276;
    LdxImm(0x8000);
    IncM(0x0A);
CODE_20A276:
    Stx(0x08);
}

// CODE_20A279 ($20A2B4; line 110349): the next two, first byte in B.
void LevelEngine::SMB3_GraphicsDecompressionRoutines_CODE_20A279() {
    LdaLong(0x08);
    Ldx(0x08);
    Inx();
    if (!Z()) goto CODE_20A285;
    LdxImm(0x8000);
    IncM(0x0A);
CODE_20A285:
    Stx(0x08);
    Xba();
    LdaLong(0x08);
    Inx();
    if (!Z()) goto CODE_20A292;
    LdxImm(0x8000);
    IncM(0x0A);
CODE_20A292:
    Stx(0x08);
}

} // namespace Games::SMB3
