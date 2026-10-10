#include "Assets/AssetManifest.h"

#include <array>
#include <cstring>

namespace Assets {

namespace {

constexpr Kind R = Kind::RomRange;
constexpr Kind S = Kind::SpcUploadStream;

constexpr std::array kManifest = {
    // ------------------------------------------------------------------
    // SMAS shell. Title/game-select assets: Routine_Macros_SMAS.asm's
    // InitializeCurrentGamemode DMA sequence (lines 2580-2819) plus the
    // GameMode00/02 uploads; see Games::SMAS::Boot::TitleScreenAssets.
    // ------------------------------------------------------------------
    // Mode 0 (splash + title), CODE_0085BE's DMA order. Section2 lands
    // right after Section1 in VRAM via auto-increment.
    Entry{Game::SMAS, "SMAS_TitleScreenGFX_Section1", 0x018000, 0x8000, R}, // whole bank $01
    Entry{Game::SMAS, "SMAS_TitleScreenGFX_Section2", 0x3DCC00, 0x1400, R},
    // 0xC00, not 0x800: Mesen tracing showed the per-frame 0x800-byte DMA
    // reads from a source offset that slides up to 0x400.
    Entry{Game::SMAS, "SMAS_TriangleTransitionalEffectGFX", 0x029000, 0xC00, R},
    Entry{Game::SMAS, "SMAS_SplashScreenGFX", 0x028000, 0x1000, R},
    Entry{Game::SMAS, "SMAS_TriangleTransitionalEffectTilemap", 0x02C000, 0x800, R},
    Entry{Game::SMAS, "SMAS_TitleScreenTilemap", 0x3C8000, 0x800, R},
    // Mode 1 (game-select init), CODE_008643's DMA order.
    Entry{Game::SMAS, "SMAS_BoxArtGFX_Section1", 0x2B8000, 0x8000, R}, // whole bank $2B
    Entry{Game::SMAS, "SMAS_BoxArtGFX_Section2", 0x2C8000, 0x5800, R},
    Entry{Game::SMAS, "SMAS_GameSelectScreenTilemap", 0x02F000, 0x1000, R},
    Entry{Game::SMAS, "SMAS_GameSelectScreenPalette", 0x3CB400, 0x200, R},
    // SMAS_FileSelectGFX_Main (line 8812): controller-icon tiles plus the
    // disassembly's "blank fallback" data concatenated after them, to the
    // end of bank $2C -- the exact split isn't determinable from source.
    Entry{Game::SMAS, "SMAS_FileSelectGFX", 0x2CD800, 0x2800, R},
    // Real title/splash colors (Dark first, Light once the lights come on)
    // and the "SUPER MARIO ALL-STARS" logo characters (VRAM $6000).
    Entry{Game::SMAS, "SMAS_TitleScreenPalette_Dark", 0x02C800, 0x200, R},
    Entry{Game::SMAS, "SMAS_TitleScreenPalette_Light", 0x02CA00, 0x200, R},
    Entry{Game::SMAS, "SMAS_TitleScreenTextGFX", 0x02A000, 0x2000, R},
    // SMAS_CircleHDMAData (Routine_Macros_SMAS.asm line 9020), USA at
    // $0096FF -- $42 past the disassembly's DATA_0096BD/DATA_00973E
    // labels. The 129 radii and 257 reciprocals CODE_04871F grows the
    // ending's circular window with; shared with SMBLL and SMB3.
    Entry{Game::SMAS, "SMAS_CircleHDMAData", 0x0096FF, 0x283, R},
    // DATATABLE_SMAS_PremadeSaveFileData: one save file's worth of default
    // template bytes (SMB1 9 + SMBLL 8 + SMB2U 9 + SMB3 262 = 0x120), the
    // repair source for VerifySaveDataIsValid.
    Entry{Game::SMAS, "SMAS_PremadeSaveFileData", 0x008DE3, 0x120, R},
    // DATATABLE_SMAS_PauseMenuGFX: the pause menu's letter tiles, which
    // CODE_05DE25 uploads over VRAM $7C00 and CODE_05DE44 replaces with
    // the sprite tiles that normally live there. Shared by SMB1, SMBLL
    // and SMB3, hence the SMAS name; $38B800 is the next table along.
    Entry{Game::SMAS, "SMAS_PauseMenuGFX", 0x38B000, 0x800, R},
    // Audio (see the smas_audio_extraction memory note and RomImporter):
    // the boot image, then the two sample banks the title screen swaps
    // between (SMAS_SPCEngine_RandomChatterSampleData at $3BA251 -- the
    // tail of the boot upload -- and ROUTINE_RT01_SMAS_UploadMainSampleData
    // at $0B8000). Both target the same APU RAM ($3C00 table, $4000 bank).
    Entry{Game::SMAS, "SMAS_SPCEngine", 0, 0, Kind::SpcBootImage},
    Entry{Game::SMAS, "SMAS_RandomChatterSamples", 0x3BA251, 0x5DAF, S}, // to the end of bank $3B
    Entry{Game::SMAS, "SMAS_MainSamples", 0x0B8000, 0x8000, S},

    // ------------------------------------------------------------------
    // SMB1. Graphics: SMAS/AsarScripts/AssetPointersAndFiles.asm's
    // SMB1_GFXPointersStart table -- raw uncompressed 4bpp/2bpp planar
    // tiles, DMA'd to VRAM as-is by the game (no decompression anywhere in
    // SMB1). Region-independent, but they assume a full SMAS cart.
    // ------------------------------------------------------------------
    Entry{Game::SMB1, "SMB1_GFX_BG_BonusRoomLuigi", 0x08F000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_BonusRoomMario", 0x08E000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_Castle", 0x08A000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_Cave", 0x098000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_DeathScreen1", 0x08D000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_DeathScreen2", 0x09F800, 0x0800, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_DottedHills", 0x089800, 0x0800, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_FinalCastle1", 0x09E800, 0x0800, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_FinalCastle2", 0x09F000, 0x0800, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_HillsAndTrees", 0x06A000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_Mushrooms", 0x089000, 0x0800, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_Night", 0x09E000, 0x0800, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_Pillars", 0x08B800, 0x0800, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_Underwater", 0x088000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_UnderwaterCastle", 0x099000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_BG_Waterfalls", 0x08B000, 0x0800, R},
    Entry{Game::SMB1, "SMB1_GFX_Ending", 0x2FD000, 0x3000, R}, // $2FD000-$2FFFFF then $308000-$309FFF: contiguous in ROM-file order
    Entry{Game::SMB1, "SMB1_GFX_FG_BG_Castle", 0x09A000, 0x2000, R},
    Entry{Game::SMB1, "SMB1_GFX_FG_Cave", 0x09D000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_FG_Grassland", 0x09C000, 0x1000, R},
    // _SMASU and _USA are two names for the same ROM range in the
    // disassembly's table; kept as one entry here.
    Entry{Game::SMB1, "SMB1_GFX_FG_SMB1_GlobalTiles", 0x068000, 0x2000, R},
    Entry{Game::SMB1, "SMB1_GFX_FG_SMB1_TitleLogo", 0x06B000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_FG_SMBLL_GlobalTiles", 0x108000, 0x2000, R},
    Entry{Game::SMB1, "SMB1_GFX_FG_SMBLL_TitleLogo", 0x10B000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_FG_Snow", 0x08C000, 0x1000, R},
    Entry{Game::SMB1, "SMB1_GFX_Layer3", 0x0CF800, 0x0800, R},
    Entry{Game::SMB1, "SMB1_GFX_Player_Luigi", 0x0AC000, 0x4000, R},
    Entry{Game::SMB1, "SMB1_GFX_Player_Mario", 0x0A8000, 0x4000, R},
    Entry{Game::SMB1, "SMB1_GFX_SMB1_AnimatedTiles", 0x06C000, 0x4000, R},
    Entry{Game::SMB1, "SMB1_GFX_SMBLL_AnimatedTiles", 0x10C000, 0x4000, R},
    Entry{Game::SMB1, "SMB1_GFX_Sprite_GlobalTiles", 0x078000, 0x4000, R},
    Entry{Game::SMB1, "SMB1_GFX_Sprite_PeachAndToad", 0x1EC000, 0x4000, R},
    // Palettes (Routine_Macros_SMB1.asm, label addresses): SMB1 stores
    // palettes as a shared color pool addressed through two index tables
    // -- per-level 16 slot indices -> word offset -> 32-byte window.
    Entry{Game::SMB1, "SMB1_LevelPaletteIndexes", 0x0497CD, 0x220, R}, // 34 levels x 16 slot indices
    Entry{Game::SMB1, "SMB1_PaletteOffsetTable", 0x04AE3F, 0x84, R},   // 66 word offsets into the pool
    Entry{Game::SMB1, "SMB1_PaletteColorPool", 0x04AEC3, 0x7C0, R},    // DATA_04AEC3 + DATA_04B623 (the last three rows), up to DATA_04B683
    Entry{Game::SMB1, "SMB1_BackAreaFlashColors", 0x0499ED, 0x10, R},  // DATA_0499ED, 8 colors
    // The palette engine's cycles (SMB1_HandlePaletteAnimations), bank $05's
    // -$51 region: DATA_05E330-DATA_05E378 (coins, ? block) and DATA_05E390
    // (the cave) up to its code; DATA_05E528-DATA_05E568 (the bonus room),
    // DATA_05E578 (8-4's sky) and DATA_05E5B8 (its flash).
    Entry{Game::SMB1, "SMB1_PaletteCycleTables", 0x05E2DF, 0xE0, R},
    Entry{Game::SMB1, "SMB1_PaletteCycleTablesB", 0x05E4D7, 0xB0, R},
    Entry{Game::SMB1, "SMB1_PlayerPalettes", 0x0499FD, 0x80, R},       // DATA_0499FD, 4 palettes x 16 colors
    // Static tilemaps: the ending screen (incbin Tilemap_1AE800.bin) and
    // the Layer 3 cloud background (SMB1_Layer3CloudBGTilemap, 192 words).
    Entry{Game::SMB1, "SMB1_EndScreenTilemap", 0x1AE800, 0x800, R},
    Entry{Game::SMB1, "SMB1_Layer3CloudBGTilemap", 0x04BD09, 0x180, R},
    // DATATABLE_SMB1_LevelData (line 36206, placed at $04C11C): the whole
    // NES-format level table -- per-world level-ID pointers, packed
    // level-ID/tileset bytes, sprite- and object-stream pointer tables,
    // and the streams themselves, through DATA_04D70D's last byte.
    Entry{Game::SMB1, "SMB1_LevelData", 0x04C11C, 0x165A, R},
    // UNK_05D272 (line 32384): world*4+level -> real sublevel index, read
    // by SMASSMB1Reset when the shell hands over a world/level.
    Entry{Game::SMB1, "SMB1_WorldLevelIndexTable", 0x05D272, 0x34, R},
    // ADDRESS RULE for bank $03: the disassembly's DATA_/CODE_ label names
    // are NOT the USA ROM's addresses everywhere -- region-specific code
    // sizes shift the USA build by -13 bytes between ~$038EBD and the
    // FREE_BYTES pad after CODE_039D06 (~$039D5x), and by -8 between
    // ~$03ABD5 and the pad at ~$03C3B0; bank $05 is -81 bytes from
    // somewhere after $05D850. Every address below was located in the
    // USA ROM by byte signature (scratch findsig.py), not taken from the
    // label. The label is named in the comment for cross-reference.
    //
    // DATA_0399C5..DATA_039AE8 (line 3149), USA at $0399B8: the ROM-
    // resident stripe images SMB1_VBlankRoutine's DATA_0382DE/DATA_0382F1
    // pointer table selects (the "THANK YOU MARIO!"-style cutscene text),
    // up to the next routine CODE_039B2A. Read by address through the bus.
    Entry{Game::SMB1, "SMB1_StripeImages", 0x0399B8, 0x165, R},
    // DATA_038F27..DATA_0390F1 (line 2409), USA at $038F1A: the status-bar
    // / level-preview / game-over text stripes (DATA_038F27), the extra
    // 2-player text (DATA_03903D), the MARIO/LUIGI name patches
    // (DATA_0390C7/D1/DB), the warp-zone digits (DATA_0390E5) and the
    // block-offset table (DATA_0390F1), up to CODE_039109.
    Entry{Game::SMB1, "SMB1_TextStripes", 0x038F1A, 0x1E2, R},
    // DATA_039445/DATA_039449 + DATA_03944D..DATA_0397D5 (line 3036), USA
    // at $039438: the Map16 pointer table (4 lo + 4 hi bytes) and the four
    // metatile -> 4-tile tables CODE_03923A converts columns through, up
    // to the stripe images above.
    Entry{Game::SMB1, "SMB1_Map16Tables", 0x039438, 0x580, R},
    // DATA_03A331..DATA_03A416 (line 4550), USA at $03A331 (unshifted): the
    // column framework tables CODE_03A436 lays down before the objects --
    // scenery pattern offsets/patterns, decoration patterns, ground shapes.
    Entry{Game::SMB1, "SMB1_ColumnFrameworkTables", 0x03A331, 0x105, R},
    // DATA_048ED6 (line 20511): the 110-byte tile table the alternate
    // object loader's CODE_048F44 (SMAS-only extended objects) fills
    // columns from.
    Entry{Game::SMB1, "SMB1_AlternateObjectTable", 0x048ED6, 0x6E, R},
    // DATA_04B683 (line 23133): the tile-behaviour map CODE_04973C expands
    // into $7F3000 -- {position, behaviour|flags} words, $FFFF-terminated,
    // up to the level data at $04C000.
    Entry{Game::SMB1, "SMB1_TileBehaviorMap", 0x04B683, 0x97D, R},
    // DATA_04823E..DATA_048594 (line 19176): the sky-gradient HDMA data
    // SMB1_InitializeGradientHDMA copies into $1400-$15FF (index tables,
    // R/G/B scanline+pointer tables, R/G/B colour bytes) plus the
    // underwater window HDMA table DATA_0483A5 and its two entries, up to
    // CODE_048596.
    Entry{Game::SMB1, "SMB1_GradientHDMATables", 0x04823E, 0x358, R},
    // DATA_049564 (line 21373): the 7-byte HDMA table that drives BG2's X
    // from $7F2000/$7F20F0 on water levels (CODE_04956B). Read by the
    // HDMA hardware, so it has to be on the bus.
    Entry{Game::SMB1, "SMB1_UnderwaterLayer2HDMATable", 0x049564, 0x7, R},
    // DATA_048949 (line 19983): one period of a sine, 256 signed words,
    // that CODE_0488BF turns into the $7F2000 indirect table above --
    // the wobble a water level's Layer 2 scrolls with. Up to CODE_048B49.
    Entry{Game::SMB1, "SMB1_UnderwaterWaveTable", 0x048949, 0x200, R},
    // DATA_04927E + CODE_0492C6 (data, line 21020): per level-preview
    // image, its word offset into the stripe images and its tileset |
    // flags byte, up to CODE_0492E7.
    Entry{Game::SMB1, "SMB1_LevelPreviewTables", 0x04927E, 0x69, R},
    // SMB1_LevelPreviewStripeImages (line 22124, $049DAD): the sky fill
    // stripe then the 15 level-type images, up to DATA_04AD6F; then the
    // two extra stripes DATA_04AD6F/DATA_04AD9B up to DATA_04AE3F.
    Entry{Game::SMB1, "SMB1_LevelPreviewStripeImages", 0x049DAD, 0xFC2, R},
    Entry{Game::SMB1, "SMB1_LevelPreviewExtraStripes", 0x04AD6F, 0xD0, R},
    // DATA_05E7B3/E7E5/E817/E849 (line 35011), USA at $05E762 (bank $05
    // is -81 bytes from somewhere after $05D850): the four 25-word tileset
    // upload tables (bank, pointer, VRAM address, size), up to
    // SMB1_UploadTilesetGraphicsRt.
    Entry{Game::SMB1, "SMB1_TilesetUploadTables", 0x05E762, 0xC8, R},
    // DATA_05EBED + DATA_05EC92 (line 35462), USA at $05EB9C: the five
    // sprites the level-preview screen shows, per world*5+level, in a
    // normal table and a hard-mode one. 35 x 5 bytes each, back to back,
    // running right up to SMB1_LevelIntroTables below.
    Entry{Game::SMB1, "SMB1_LevelPreviewSpriteTables", 0x05EB9C, 0x14A, R},
    // DATA_05ED37 + DATA_05ED64 (line 35532), USA at $05ECE6: per
    // world*5+level, the level-intro flags ($0E22) and preview image
    // ($0E21) CODE_03F98F loads, up to DATA_05ED91.
    Entry{Game::SMB1, "SMB1_LevelIntroTables", 0x05ECE6, 0x5A, R},
    // DATA_05ED91 (line 35556), USA at $05ED40: the five 16-colour player
    // palettes CODE_03B2C4 cycles through for star power (Mario's four
    // rows then Luigi's). $9E bytes of table; the last star-power step
    // reads one byte past it, which is reproduced, so $A0 is mapped.
    Entry{Game::SMB1, "SMB1_StarPowerPlayerPalettes", 0x05ED40, 0xA0, R},
    // SMB1_GameOverScreenStripeImage (line 22048, $049C55): the Mario,
    // Luigi and small-logo images for the game-over screen, each
    // $FFFF-terminated, back to back up to the level-preview images.
    Entry{Game::SMB1, "SMB1_GameOverStripeImages", 0x049C55, 0x158, R},
    // The end-of-castle cutscene's bank-$04 data (Games/SMB1/Cutscene.cpp).
    // DATA_04D883 .. DATA_04DE19's last word, mapped as one region and
    // read at the label addresses: the ending palettes, the four ending
    // texts and their pointer table, the world-8 walk's canned
    // controller script, Peach's state timers, and the ten graphics
    // chunks the ending streams in. The routines between them
    // (CODE_04D8C3, CODE_04DBDA, ...) are never executed from the blob.
    Entry{Game::SMB1, "SMB1_EndingCutsceneTables", 0x04D883, 0x5AA, R},
    // DATA_04E255 .. DATA_04E2FA's last run: the close-up image's frame
    // hold times, its per-frame pointer tables and the (Y, X, tile,
    // property) quadruplets themselves, up to CODE_04ECCA.
    Entry{Game::SMB1, "SMB1_PeachCloseupTables", 0x04E255, 0xA75, R},
    // DATA_04ED5A: which half of the Peach/Toad sprite graphics the
    // Toad cutscene's second upload takes, per world.
    Entry{Game::SMB1, "SMB1_PeachAndToadGfxPointers", 0x04ED5A, 0x20, R},
    // DATA_05E27B, USA at $05E22A: the two-entry indirect HDMA table
    // the cutscene's circular window is driven through.
    Entry{Game::SMB1, "SMB1_CutsceneWindowHDMATable", 0x05E22A, 0x07, R},
    // TitleScreenLogoAndMenuStripeImage (line 33175, $05D850): the SMB1
    // title logo + "1 PLAYER GAME / 2 PLAYER GAME" stripe image, up to
    // and including its $FFFF terminator (measured in the ROM).
    Entry{Game::SMB1, "SMB1_TitleScreenLogoStripe", 0x05D850, 0x220, R},
    // The Layer 2 background interpreter CODE_058000 (line 27078) keeps
    // ~30 small tables between its handlers ($0581E1 DATA_0581E1 through
    // DATA_0590E3); they are mapped as one region and read at their label
    // addresses (Games/SMB1/Layer2.cpp) rather than transcribed one by
    // one. The code between them is never executed from the blob.
    Entry{Game::SMB1, "SMB1_Layer2InterpreterTables", 0x0581E1, 0xF41, R},
    // DATA_0591CE..DATA_05B557.. (line 29466): the Layer 2 Map16 tables,
    // DATA_0591E4, the per-area command-stream offsets (DATA_05AD04), the
    // run tables (DATA_05AD48/05B1A5/05B323/05B3E2/05B494) and the command
    // streams themselves, up to CODE_05C860.
    Entry{Game::SMB1, "SMB1_Layer2Tables", 0x0591CE, 0x3692, R},
    // SMB1Bank1FMacros: the SMB1+SMBLL music bank as its upload-block
    // stream (whole bank $1F), which SMAS_GameMode07 streams into APU RAM
    // through the real handshake before launching either game.
    Entry{Game::SMB1, "SMB1_MusicBank", 0x1F8000, 0x8000, S},

    // -------------------------------------------------------------------
    // SMBLL (Games/SMBLL, docs/SMBLL_PORT_PLAN.md). Graphics need no
    // entries at all: %SetDuplicateOrNullPointer in Routine_Macros_SMB1.asm
    // aliases every SMBLL_UncompressedGFX_* label onto SMB1's, and SMBLL's
    // own three blobs are already mapped above as SMB1_GFX_FG_SMBLL_*
    // and SMB1_GFX_SMBLL_AnimatedTiles. So do the music bank and the
    // pause-menu graphics, which the SMAS ROM map also aliases.
    //
    // ADDRESS RULE for SMBLL, the counterpart of bank $03's above: banks
    // $0D and $0E are unshifted throughout, and so is bank $0F up to
    // $0FE475 -- but $0FEADE..$0FEAF2 is -$4B and $0FEB8C..$0FFC82 is
    // -$51, exactly as SMB1's bank $05 is. Every address below is the
    // located one, produced by `py -3.13 Tools/SmbllAlign/shiftmap.py`
    // (317 of 317 data blocks found, 316 uniquely); the disassembly's
    // label is named in the comment. Do not take a bank-$0F label address
    // at face value.
    //
    // SMBLL_UncompressedGFX_BG_HillsAndTrees ($10A000). The *content* is
    // SMB1's, already mapped at $06A000 -- but SMBLL's boot DMA reads one
    // contiguous $4000-byte run from $108000, straight through this copy,
    // so the bytes have to exist at SMBLL's address too. Leaving the hole
    // made the sparse ROM feed $FF into VRAM $2000-$2FFF; the
    // `Smb1PlayerProbe --smbll` checksum caught it. SMB1 never hit this
    // because its own run in bank $06 is mapped end to end.
    Entry{Game::SMBLL, "SMBLL_GFX_BG_HillsAndTrees", 0x10A000, 0x1000, R},
    // DATA_0FE06D (unshifted): world*4+level -> real sublevel index, read
    // by CODE_0E8000 when the shell hands over a world/level. Thirteen
    // worlds (1-8, then 9 and A-D) x 4, where SMB1's has nine.
    Entry{Game::SMBLL, "SMBLL_WorldLevelIndexTable", 0x0FE06D, 0x34, R},
    // DATA_0FF391 (lo) + DATA_0FF3B3 (hi), USA at $0FF340 (-$51): the
    // $22-entry stripe-image pointer table SMBLL_VBlankRoutine indexes,
    // up to the images themselves. SMB1's equivalent has 19 entries.
    Entry{Game::SMBLL, "SMBLL_StripeImagePointers", 0x0FF340, 0x44, R},
    // DATA_0FF3D5..DATA_0FFC91 (line 36540), USA at $0FF384 (-$51): the
    // ROM-resident stripe images those pointers select, read by address
    // through the bus the way SMB1_StripeImages is.
    Entry{Game::SMBLL, "SMBLL_StripeImages", 0x0FF384, 0x8BC, R},
    // DATA_0FE653: the title logo's stripe image, copied wholesale into
    // the $1702 upload buffer by CODE_0FE893. $240 bytes up to and
    // including its $FFFF terminator, found by scanning for it rather
    // than by counting the disassembly's `db` lines, because the block
    // is wrapped in nested build conditionals.
    //
    // shiftmap.py cannot place this one -- it reports "no literal data
    // block", so the address is established a different way: the ROM at
    // $0FE653 holds the USA arm's bytes ($00 $A5 $40 $2A ...) where the
    // disassembly's first arm is Japanese's ($00 $A4 $40 $2C ...), the
    // same stripe entries with different values. That is delta 0, which
    // extends the measured $0F8256-$0FE475 region past its last located
    // block, short of where -$4B begins at $0FEADE.
    Entry{Game::SMBLL, "SMBLL_TitleScreenLogoStripe", 0x0FE653, 0x240, R},
    // CODE_0D8BD4 (labelled CODE_, used as data): the status-bar and
    // preview text strings CODE_0D8DBF copies into the $1702 buffer,
    // indexed by DATA_0D8DA3 (low) + DATA_0D8DAD (high). $1A6 bytes, up
    // to DATA_0D8D7A. DATA_0D8D39 is *inside* this run -- it is the base
    // plus $165, which is exactly the offset table's last pair -- so one
    // entry covers both. Bank $0D is unshifted; the five small tables
    // around it were byte-checked against rom/ on 2026-09-21, which is
    // also what settled DATA_0D8D8E (plan question 2).
    Entry{Game::SMBLL, "SMBLL_StatusBarTextStrings", 0x0D8BD4, 0x1A6, R},
    // DATA_0E9828 / DATA_0E9838: the eight back-area colours CODE_0E98C3
    // picks colour 0 from, and the four 16-colour player palette rows it
    // copies into the mirror at $11E0/$11F0. Bank $0E is unshifted, and
    // both were byte-checked against rom/ on 2026-09-21. SMB1's
    // counterparts are DATA_0499ED and DATA_0499FD.
    // DATA_0E9140: the seven-byte indirect HDMA table CODE_0E9147 arms
    // channel 2 with on a water level -- two $F8-scanline runs pointing
    // at $7F2000 and $7F20F0. Below the "a few dozen bytes" threshold
    // CLAUDE.md sets for manifest entries, but the DMA engine reads it
    // from ROM *by address*, so transcribing it into C++ would not do:
    // it has to exist in the sparse ROM.
    Entry{Game::SMBLL, "SMBLL_UnderwaterLayer2HDMATable", 0x0E9140, 0x07, R},
    // DATA_0FDE7E: the pause menu's indirect HDMA table (channel 3 ->
    // $7FF000/$7FF0F0). Seven bytes, identical to SMB1's $05E22A, but HDMA
    // reads it by address at SMBLL's own location (M4 Unit 2, Pause.cpp).
    Entry{Game::SMBLL, "SMBLL_PauseWindowHDMATable", 0x0FDE7E, 0x07, R},
    // The ending (M4 Unit 4, Cutscene.cpp): SMB1's bank-$04 cutscene tables
    // relocated $1800 lower into bank $00 -- the same bytes, read by
    // address at SMBLL's labels. Same spans as SMB1's three entries.
    Entry{Game::SMBLL, "SMBLL_EndingCutsceneTables", 0x00C083, 0x5AA, R},    // DATA_00C083..
    Entry{Game::SMBLL, "SMBLL_PeachCloseupTables", 0x00CA55, 0xA75, R},      // DATA_00CA55..
    Entry{Game::SMBLL, "SMBLL_PeachAndToadGfxPointers", 0x00D55A, 0x20, R},  // DATA_00D55A
    // The level palette chain CODE_0E91C1 walks: per-area slot
    // indices -> a word offset -> a 32-byte window of the pool. All
    // three placed by shiftmap.py at delta 0. SMBLL has 71 areas of
    // sixteen slots where SMB1 has 34, which is the thirteen worlds
    // showing up in the data.
    Entry{Game::SMBLL, "SMBLL_LevelPaletteIndexes", 0x0E93B8, 0x470, R},
    Entry{Game::SMBLL, "SMBLL_PaletteOffsetTable", 0x0EACA3, 0x84, R},
    Entry{Game::SMBLL, "SMBLL_PaletteColorPool", 0x0EAD27, 0x760, R},
    // The palette engine's cycles (CODE_0FED86), bank $0F's -$51 region:
    // DATA_0FECA6-DATA_0FED06, and DATA_0FEEA3-DATA_0FEF33 -- SMB1's bytes.
    Entry{Game::SMBLL, "SMBLL_PaletteCycleTables", 0x0FEC55, 0xE0, R},
    Entry{Game::SMBLL, "SMBLL_PaletteCycleTablesB", 0x0FEE52, 0xB0, R},
    Entry{Game::SMBLL, "SMBLL_BackAreaColors", 0x0E9828, 0x10, R},
    Entry{Game::SMBLL, "SMBLL_PlayerPalettes", 0x0E9838, 0x80, R},
    // DATA_0DC19C (line 13492), unshifted: the five 16-colour star-power
    // palettes CODE_0DB018 cycles. Byte-identical to SMB1_StarPowerPlayerPalettes.
    Entry{Game::SMBLL, "SMBLL_StarPowerPlayerPalettes", 0x0DC19C, 0xA0, R},
    // DATA_0D910B/DATA_0D910F + DATA_0D9113..DATA_0D949B (line 6510),
    // unshifted: the Map16 pointer table (4 lo + 4 hi bytes) and the four
    // metatile -> 4-tile tables CODE_0D8EF0 converts columns through, up
    // to CODE_0D9693. SMB1's counterpart is SMB1_Map16Tables.
    Entry{Game::SMBLL, "SMBLL_Map16Tables", 0x0D910B, 0x588, R},
    // DATA_0DA0F0..DATA_0DA145 (line 8322), unshifted: the column
    // framework tables CODE_0DA165 lays down before the objects --
    // scenery pattern offsets, scenery tiles, decoration offsets and
    // tiles, ground tiles and the ground shape masks, up to CODE_0DA165.
    // **The 144-byte scenery *pattern* table is not here**: SMBLL keeps
    // it in bank $0F as DATA_0FF7CB (read `LDA.l`, which is the one
    // instruction the aligner's diff of CODE_0DA165 flags), located at
    // $0FF77A inside SMBLL_StripeImages below.
    Entry{Game::SMBLL, "SMBLL_ColumnFrameworkTables", 0x0DA0F0, 0x75, R},
    // DATA_0E89DC (line 23791), unshifted: the 110-byte tile table the
    // alternate object loader's CODE_0E8A4A fills columns from. Same size
    // as SMB1's DATA_048ED6 and the same role.
    Entry{Game::SMBLL, "SMBLL_AlternateObjectTable", 0x0E89DC, 0x6E, R},
    // DATA_0EC499..DATA_0EF3EF's last byte (line 26935), unshifted: the
    // whole NES-format level table -- the thirteen per-world offsets into
    // SMBLL_LevelIDsAndTileset ($0EC4A6), the packed level-ID/tileset
    // bytes, the sprite- and object-stream pointer tables, and the
    // streams themselves. The end is where bank $0E's FREE_BYTES pad
    // starts ($0F0000 - 2872 = $0EF4C8), which the ROM confirms: the last
    // stream byte at $0EF4C7 is $FD and $FF follows.
    Entry{Game::SMBLL, "SMBLL_LevelData", 0x0EC499, 0x302F, R},
    // DATA_0EC300..DATA_0EC320 (line 26642): four streams placed before
    // CODE_0EC34C, outside the block above -- the empty sprite list at
    // $0EC300, and the object streams of area $29 (the enter-pipe
    // cutscene every pipe intro uses), $34 (the 1-2/5-2 vine bonus / warp
    // zone) and $3B (the exit sublevel). Unmapped, they read as $FF, and
    // $29's header of $FF $FF filled the sky with cloud blocks.
    Entry{Game::SMBLL, "SMBLL_LevelDataLow", 0x0EC300, 0x4C, R},
    // DATA_0F8256..DATA_0F9190 (line 28590), unshifted: the ~30 small
    // tables that sit between CODE_0F8000's object handlers. Mapped as
    // one region and read at their label addresses (Games/SMBLL/
    // Layer2.cpp) rather than transcribed one by one; the code between
    // them is never executed from the blob. Ends where DATA_0F923C, the
    // area -> Map16-table index, begins -- that one is transcribed.
    Entry{Game::SMBLL, "SMBLL_Layer2InterpreterTables", 0x0F8256, 0xFE6, R},
    // DATA_0F92CC..DATA_0FB6A1.. (line 28914), unshifted: the Layer 2
    // Map16 tables, DATA_0F92E2, the per-area command-stream offsets
    // (DATA_0FAE02), the run tables and the command streams themselves.
    // The end is where bank $0F's FREE_BYTES pad starts, which the ROM
    // confirms: $0FCC7C is the last non-$FF byte before CODE_0FD000, and
    // the 899-byte pad matches the USA arm's own FREE_BYTES count.
    Entry{Game::SMBLL, "SMBLL_Layer2Tables", 0x0F92CC, 0x39B1, R},
    // DATA_0FF138 / DATA_0FF16A / DATA_0FF19C / DATA_0FF1CE (line 36400),
    // at -$51: the four parallel tileset tables CODE_0FF200 indexes by
    // tileset*2 -- source bank, source pointer, VRAM address and size,
    // 25 entries each, contiguous. The graphics they DMA from need no
    // entries of their own: SMBLL shares SMB1's banks $08/$09 outright,
    // and bank $10's three blobs are already mapped, so all 21 distinct
    // (bank, pointer, size) triples the tables name are covered.
    Entry{Game::SMBLL, "SMBLL_TilesetTables", 0x0FF0E7, 0xC8, R},
    // DATA_0E83D8, unshifted: 256 signed words, one sine period, which
    // CODE_0E834E walks eight words at a time to build a water level's
    // BG2 scroll table. Ends exactly where CODE_0E85D8 begins.
    Entry{Game::SMBLL, "SMBLL_UnderwaterWaveTable", 0x0E83D8, 0x200, R},
    // DATA_0EB4E7 (line 26489), unshifted: the tile-behaviour map
    // CODE_0E9327 expands into $7F3000, 835 words to the $FFFF
    // terminator -- which is where the next entry starts.
    // DATA_0EB487, unshifted: 48 colours CODE_0E930F copies into palette
    // rows 5-7 for the game-over screen. Begins exactly where
    // SMBLL_PaletteColorPool ends and ends where the next entry begins.
    Entry{Game::SMBLL, "SMBLL_GameOverPaletteRows", 0x0EB487, 0x60, R},
    Entry{Game::SMBLL, "SMBLL_TileBehaviorMap", 0x0EB4E7, 0x686, R},
    // DATA_0EBB6D, unshifted: the Layer 3 cloud tilemap, 24 rows of 16
    // bytes, one 2x2 cell per 8. The FREE_BYTES pad that follows confirms
    // the size and the build arm: the USA (`else`) arm's 1555 bytes are
    // exactly $0EC300 - ($0EBB6D + $180).
    Entry{Game::SMBLL, "SMBLL_Layer3CloudBGTilemap", 0x0EBB6D, 0x180, R},
    // DATA_0E8DCF..DATA_0E8EF4's last byte (line 24362), unshifted, up
    // to CODE_0E8F35: the preview screen's five parallel tables -- the
    // word offset into the stripe images per image, the per-area Layer 2
    // variant (DATA_0E8E37, transcribed in Layer2.cpp and mapped here
    // only because it sits between the others), the tileset per image,
    // and the intro flags and image index per world*5+level.
    Entry{Game::SMBLL, "SMBLL_PreviewTables", 0x0E8DCF, 0x166, R},
    // DATA_0E9C0F + SMBLL_LevelPreviewStripeImages ($0E9C4D), unshifted:
    // the sky fill CODE_0E8F43 lays down first and then every preview
    // image, up to DATA_0EABD3. The largest offset DATA_0E8DCF names is
    // $D1C, which is inside this range.
    // DATA_0E9A9F / DATA_0E9B11 / DATA_0E9BA3 (line 25452), unshifted:
    // the game-over screen's three stripe images -- Mario's picture,
    // Luigi's and the small title logo -- each $FFFF-terminated, ending
    // exactly where the preview's sky fill begins.
    Entry{Game::SMBLL, "SMBLL_GameOverImages", 0x0E9A9F, 0x170, R},
    Entry{Game::SMBLL, "SMBLL_PreviewStripeImages", 0x0E9C0F, 0xFC4, R},
    // DATA_0EABD3 and DATA_0EABFF, unshifted: the two extra stripes the
    // $0E22 == $11 and $0E22 & $F0 cases append. Ends where
    // SMBLL_PaletteOffsetTable begins.
    Entry{Game::SMBLL, "SMBLL_PreviewExtraStripes", 0x0EABD3, 0xD0, R},

    // --- SMB2U --------------------------------------------------------
    // Addresses here are SMAS (USA)'s, from Tools/Smb2uIndex/labels.json --
    // NOT the label names, which are SMASW (USA) addresses and differ in
    // whole regions of banks $00/$11/$12 (docs/SMB2U_PORT_PLAN.md 2.6).
    // Sizes are the gap to the next label in *cartridge* order, also from
    // labels.json; the listing's file order is not ROM order.
    //
    // Two data-only regions, mapped whole because the game reaches into
    // them through pointer tables (stripe images, story text, preview
    // tilemaps, palettes) and there is no code between the tables:
    //  - bank $11 from DATA_119780 -- right after CODE_119703's RTS, the
    //    bank's last code -- to the end: the four WaitForVBlank variants'
    //    stripe-pointer tables (DATA_11C1D0, DATA_119C17, DATA_11BDA6), the
    //    stripe images they point at, and the level data from DATA_11D251.
    //  - bank $15 from DATA_15E000 to the end: the title/warp-zone/game-over
    //    stripe-pointer table and its images, the title and slot-machine
    //    palettes, the story text, the character-select stripes, the level
    //    preview tilemaps and palettes, and the vase-interior HDMA data.
    Entry{Game::SMB2U, "SMB2U_Bank11Data", 0x119780, 0x6880, R},
    Entry{Game::SMB2U, "SMB2U_Bank15Data", 0x15E000, 0x2000, R},
    // The level decoder's two data regions in bank $15 (M2 Unit 1), both
    // with no code inside: DATA_158900 up to CODE_159400 (the decoder reads
    // DATA_159359, 6-3's Bob-omb cave door frame, from it), and DATA_15A400
    // up to CODE_15D007 (per-sublevel terrain kinds, the cave and vertical
    // cave templates and their pointer tables, the ground-set lists, the
    // vase interiors, 5-3's tree interior and the level-data hacks' lists).
    Entry{Game::SMB2U, "SMB2U_Bank15PreCaveTables", 0x158900, 0x0B00, R},
    Entry{Game::SMB2U, "SMB2U_Bank15LevelData", 0x15A400, 0x2C07, R},
    // CODE_12F1F3's two tables, DATA_12F1E3 and DATA_12F1ED, and the code
    // bytes after them: the first index grows without bound on 4-3's tower
    // roof ($076A is never reset), so the reads run on through
    // DATA_12F1ED and into CODE_12F1F3 itself. Mapped out to the furthest
    // byte an 8-bit index can reach from DATA_12F1ED ($12F2EC).
    Entry{Game::SMB2U, "SMB2U_TowerRoofTileTables", 0x12F1E3, 0x010A, R},
    // SMB2U's graphics: every bank that holds nothing else, mapped whole
    // (M2 Unit 2 -- the level loader DMAs from all of them, by per-sublevel
    // tables). The listing's graphics are placeholder incbins, so no label
    // past each bank's first can be sized; the banks' contents are the
    // SMB2UBank16..1EMacros in Routine_Macros_SMB2U.asm, and the addresses
    // the port uses are read from the cartridge's own tables and operands.
    //  - $16/$17: sprites (enemies, bosses, Wart), $18: foreground tiles,
    //    $19: title/character-select/game-over/font graphics (with the
    //    shell's error-message font at $199800), $1B/$1C: level-preview
    //    border, rocky ground and the backgrounds, $1D: the loader's
    //    special foreground sets (ice rock, giant tree, brick building,
    //    vegetable machine, pyramid, sky fortress) and Giant Phanto.
    //  - $1A: only $1A8000-$1AE7FF is SMB2U's (the sleeping-Mario animation
    //    and the pause menu); SMB1 and SMBLL share the rest of the bank.
    //  - $1E: the Layer 3 tiles, $1E8000-$1E8FFF.
    Entry{Game::SMB2U, "SMB2U_GFX_Bank16", 0x168000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_GFX_Bank17", 0x178000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_GFX_Bank18", 0x188000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_GFX_Bank19", 0x198000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_GFX_Bank1A", 0x1A8000, 0x6800, R},
    Entry{Game::SMB2U, "SMB2U_GFX_Bank1B", 0x1B8000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_GFX_Bank1C", 0x1C8000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_GFX_Bank1D", 0x1D8000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_GFX_Layer3", 0x1E8000, 0x1000, R},
    // The player graphics (SMB2U_UncompressedGFX_Player, the four
    // characters), DMAed each frame by CODE_138B2A.
    Entry{Game::SMB2U, "SMB2U_GFX_Player", 0x2F8000, 0x8000, R},
    // SMB2U_UploadLevelPreviewOrPauseMenuGraphics ($138A10) streams the
    // level-preview/character-select BG graphics into VRAM $2000-$2FFF in
    // 16 $200-byte chunks, one per VBlank, from DATA_1389C0/E0/F0 -- 80
    // bytes of tables in a code bank, ending exactly at the routine. The
    // four sources and the pause menu's two (flag 1 / flag 2) are read from
    // those tables and the routine's operands in the cartridge.
    Entry{Game::SMB2U, "SMB2U_PreviewGfxTables", 0x1389C0, 0x50, R},
    // SMB2U_BufferLevelPreviewPaletteData's DATA_13DCDA/DATA_13DCE8 (7 words
    // each) plus the routine's code bytes after them: the tables are indexed
    // by world*2 with world masked only to 0-15, so an out-of-range world
    // reads on into that code -- mapped so the port over-reads the same way.
    Entry{Game::SMB2U, "SMB2U_PreviewPaletteTables", 0x13DCDA, 0x30, R},
    // M2 Unit 2's tables in bank $13:
    //  - DATA_138000 up to CODE_138062: the boss sprite graphics list
    //    (DATA_13802A, low words in bank $17) and the tables before it.
    //  - DATA_13812A up to SMB2U_UploadBossSpriteGraphics: the per-sublevel
    //    graphics picks CODE_1385DA reads (DATA_13812A/1381F2/1382BA/
    //    138382/13844A/138512), that routine's own code, DATA_138739 (the
    //    ice rock / giant tree pick, indexed by Player_VaseWarpType, which
    //    is set from Y at vase entry -- mapped with the bytes after it so
    //    any index reads what the CPU reads) and DATA_138779 (boss rooms).
    //  - DATA_139E00 up to CODE_13DC00: the Layer 2 background headers and
    //    their data (SMB2U_LoadLayer2BGHeader, CODE_12F5EF).
    Entry{Game::SMB2U, "SMB2U_Bank13BossGfxTables", 0x138000, 0x0062, R},
    Entry{Game::SMB2U, "SMB2U_Bank13LevelGfxTables", 0x13812A, 0x0656, R},
    Entry{Game::SMB2U, "SMB2U_Bank13Layer2Data", 0x139E00, 0x3E00, R},
    // Bank $14's palettes, DATA_148000 up to the cast list's OAM data
    // ($14C564): the per-world level palettes behind DATA_148000's
    // pointer tables, the per-level and boss-room sprite palettes, and the
    // fixed rows the loader patches in (DATA_14B9BC/B9CC, DATA_14BF00-BF80).
    Entry{Game::SMB2U, "SMB2U_Bank14Palettes", 0x148000, 0x4564, R},
    // SMB2U_BufferHDMAGradient's four index tables and its scanline and
    // colour tables (M2 Unit 4), $14FAC8-$14FD63 around its code.
    Entry{Game::SMB2U, "SMB2U_HDMAGradientTables", 0x14FAC8, 0x029C, R},
    // DATA_14CCBD, a flagged cell's tile for the collision probes (M3 Unit
    // 1): $93 bytes, mapped as $100 because a tile past the table reads on
    // into the code after it.
    Entry{Game::SMB2U, "SMB2U_FlaggedTileTable", 0x14CCBD, 0x0100, R},
    // M3 Unit 3: the player's and the levels' palette animations' data
    // ($13DF02-$13E4FF), and the player's tile pointers ($14E4E4-$14E57B).
    Entry{Game::SMB2U, "SMB2U_Bank13PaletteAnimData", 0x13DF00, 0x0600, R},
    Entry{Game::SMB2U, "SMB2U_PlayerTilePointerTables", 0x14E4E4, 0x0098, R},
    // SMB2U's code banks whole (M3 Unit 4): the sprite engine and every
    // sprite read tables all over banks $11-$15, and bank $12 has shifted
    // regions that make sizing them one by one error-prone. The entries
    // above that fall inside these stay (the mapping is a flat copy, so an
    // overlap maps the same bytes twice).
    Entry{Game::SMB2U, "SMB2U_Bank11", 0x118000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_Bank12", 0x128000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_Bank13", 0x138000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_Bank14", 0x148000, 0x8000, R},
    Entry{Game::SMB2U, "SMB2U_Bank15", 0x158000, 0x8000, R},
    // SMB2U_UploadMusicBank_MusicBank ($1FC000): the upload stream the
    // shell's SMAS_UploadSMB2UMusicBank ($008B27) hands to HandleSPCUploads
    // before launching SMB2U. One $2CCE-byte block for SPC $C000 plus its
    // terminator, ending at $1FECD6 where the listing's FREE_BYTES begins;
    // the size here is only a bound (the importer stops at the terminator).
    Entry{Game::SMB2U, "SMB2U_MusicBank", 0x1FC000, 0x4000, S},

    // ------------------------------------------------------------------
    // SMB3 (docs/SMB3_PORT_PLAN.md section 5). Addresses from
    // Tools/Smb3Index/labels.json, not from label names.
    // ------------------------------------------------------------------
    // The eleven code banks, whole. SMB3 keeps its tables inside its code
    // banks (the VBlank's in $21, the waits' stripe pointers in $20 and $22,
    // the level data between the tileset routines in $24-$27), and bank $21
    // is nothing but tables; mapping each bank whole puts every `LDA.l
    // table,x` -- over-reads into the neighbouring code included -- on the
    // cartridge's own bytes. Each ends in $FF padding.
    Entry{Game::SMB3, "SMB3_Bank20", 0x208000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank21", 0x218000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank22", 0x228000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank23", 0x238000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank24", 0x248000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank25", 0x258000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank26", 0x268000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank27", 0x278000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank28", 0x288000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank29", 0x298000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_Bank2A", 0x2A8000, 0x8000, R},
    // The two music banks the shell and SMB3 upload through the SPC
    // handshake: SMB3_UploadMusicBank_Level ($008B47, and the shell's
    // $008B37 before launching SMB3) and SMB3_UploadMusicBank_Overworld
    // ($008B63). One block each, to SPC $C000; the sizes include the
    // zero-size terminator (walked in the cartridge).
    Entry{Game::SMB3, "SMB3_MusicBank_Level", 0x0C8000, 0x3475, S},
    Entry{Game::SMB3, "SMB3_MusicBank_Overworld", 0x07C000, 0x1CFE, S},
    // Graphics (M1 on), placed per SMAS/RomMap/ROM_Map_SMAS_U.asm. The banks
    // SMB3 has to itself are mapped whole: $2D/$2E (backgrounds), $30-$37
    // (the NES game's CHR banks $40-$47), $39, $3A, $3E and $3F. The
    // listing's graphics are placeholder incbins, so everything past a
    // bank's start is addressed from labels.json.
    Entry{Game::SMB3, "SMB3_GFX_Bank2D", 0x2D8000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank2E", 0x2E8000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank30", 0x308000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank31", 0x318000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank32", 0x328000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank33", 0x338000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank34", 0x348000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank35", 0x358000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank36", 0x368000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank37", 0x378000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank39", 0x398000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank3A", 0x3A8000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank3E", 0x3E8000, 0x8000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank3F", 0x3F8000, 0x8000, R},
    // SMB3's parts of the banks it shares:
    //  - $0C: the world roll call's Mario sprites, after the level music bank.
    //  - $38: the Layer 3 graphics up to SMAS_PauseMenuGFX ($38B000), then
    //    Battle Mode's results tilemap ($38B800) and the overworld sprites.
    //  - $3C: the palettes (SMB3_Palettes, $3C8800, with SMAS's unused
    //    blank palette at $3C8E00 inside the range) up to
    //    SMAS_GameSelectScreenPalette ($3CB400), and the eight compressed
    //    tilemaps with their pads ($3CC600 to the bank's end).
    //  - $3D: Battle Mode's players and sprites up to SMAS's blank
    //    game-select graphics ($3DA800), the unused SMW Koopa ($3DB000),
    //    and the roll call's Luigi sprites ($3DE000).
    Entry{Game::SMB3, "SMB3_GFX_Bank0C", 0x0CD000, 0x2800, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank38Layer3", 0x388000, 0x3000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank38Upper", 0x38B800, 0x4800, R},
    Entry{Game::SMB3, "SMB3_Palettes", 0x3C8800, 0x2C00, R},
    Entry{Game::SMB3, "SMB3_CompressedTilemaps", 0x3CC600, 0x3A00, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank3DBattleMode", 0x3D8000, 0x2800, R},
    // M9: Battle Mode's LoadGFXTilemapsAndPalette DMAs $3DA000-$3DBFFF in one
    // go, so the blank block between the two above is read too.
    Entry{Game::SMB3, "SMB3_GFX_Bank3DBlank", 0x3DA800, 0x0800, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank3DKoopa", 0x3DB000, 0x1000, R},
    Entry{Game::SMB3, "SMB3_GFX_Bank3DRollcall", 0x3DE000, 0x1800, R},
};

} // namespace

std::span<const Entry> Manifest() {
    return {kManifest.data(), kManifest.size()};
}

const Entry* FindEntry(std::string_view name) {
    for (const Entry& entry : kManifest) {
        if (name == entry.name) {
            return &entry;
        }
    }
    return nullptr;
}

const char* GameDirectoryName(Game game) {
    switch (game) {
        case Game::SMAS: return "SMAS";
        case Game::SMB1: return "SMB1";
        case Game::SMBLL: return "SMBLL";
        case Game::SMB2U: return "SMB2U";
        case Game::SMB3: return "SMB3";
    }
    return "Unknown";
}

std::filesystem::path RelativePath(const Entry& entry) {
    return std::filesystem::path(GameDirectoryName(entry.game)) / (std::string(entry.name) + ".bin");
}

size_t LoRomToFileOffset(uint32_t snesAddress) {
    uint8_t bankLow = static_cast<uint8_t>(snesAddress >> 16) & 0x7F;
    return static_cast<size_t>(bankLow) * 0x8000u + (snesAddress & 0x7FFFu);
}

} // namespace Assets
