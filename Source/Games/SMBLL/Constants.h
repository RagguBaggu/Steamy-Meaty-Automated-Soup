#pragma once

#include <cstdint>

#include "Games/Common/Arithmetic.h"

// Addresses and IDs shared by the Games::SMBLL::Game translation units.
//
// SMBLL's WRAM layout **is** SMB1's: `RAM_Map_SMBLL.asm` names only about
// forty addresses where `RAM_Map_SMB1.asm` names thousands, and every one
// it does name agrees with SMB1's. So the values here that address WRAM
// are deliberately the same as `Games/SMB1/Constants.h`'s, and the names
// are kept identical on purpose -- a routine copied from the SMB1 module
// should compile here unchanged wherever the two games agree.
//
// The ROM addresses are SMBLL's own, and they are **located** addresses,
// not the disassembly's label addresses: banks $0D/$0E and bank $0F up to
// $0FE475 are unshifted, but bank $0F's tail is -$4B from $0FEADE and
// -$51 from $0FEB8C. Run `py -3.13 Tools/SmbllAlign/shiftmap.py` before
// adding one; the label address alone is not reliable there.
namespace Games::SMBLL {

using Games::Common::AddWithCarry;
using Games::Common::SubWithBorrow;

// ---------------------------------------------------------------------------
// WRAM the original addresses absolutely and hardware DMAs from, used by
// address rather than through a named view in Game.h.
// ---------------------------------------------------------------------------
inline constexpr uint32_t kOAMBuffer = 0x000800;          // RAM_SMBLL_Global_OAMBuffer, 128 x 4
inline constexpr uint32_t kUpperOAMBuffer = 0x000A00;     // SMBLL_UpperOAMBuffer, 32 bytes
inline constexpr uint32_t kOAMTileSizeBuffer = 0x000C00;  // RAM_SMBLL_Global_OAMTileSizeBuffer, 128 x 4
inline constexpr uint32_t kPaletteMirror = 0x001000;      // RAM_SMBLL_Global_PaletteMirror, 256 words
inline constexpr uint32_t kStripeImageUploadIndex = 0x001700;
inline constexpr uint32_t kLayer1TilemapQueue = 0x7F0000;
inline constexpr uint32_t kLayer2TilemapQueue = 0x7F2000;

// ---------------------------------------------------------------------------
// WRAM the game-mode code addresses absolutely.
// ---------------------------------------------------------------------------
inline constexpr uint32_t kStripeImageUploadTable = 0x001702;
inline constexpr uint32_t kContactSpriteAnimationFrame = 0x000B25;  // 5 bytes
// $1A00 = the index, $1A02 = the Layer 1 column stripes CODE_0D8EF0
// builds and SMBLL_VBlankRoutine uploads as stripe image 6.
inline constexpr uint32_t kLevelColumnStripeBuffer = 0x001A00;

// ---------------------------------------------------------------------------
// The normal-sprite tables, indexed by slot. Only $001C is named in
// RAM_Map_SMBLL.asm; the rest are the addresses the SMBLL listing writes
// literally (`STA.b $10,x`, `STA.w $021A,x`, ...) and they agree with
// SMB1's, like the rest of the WRAM layout.
// ---------------------------------------------------------------------------
inline constexpr uint16_t kRAM_NorSpr_SpriteSlotExistsFlag = 0x0010;
inline constexpr uint16_t kRAM_NorSpr_SpriteID = 0x001C;            // !RAM_SMBLL_NorSpr_SpriteID
inline constexpr uint16_t kRAM_NorSpr_SpriteStatusFlags = 0x0029;
// The player's fireballs and breath bubbles share the parallel sprite
// tables: DATA_0DFDD7 puts them $0B and $1A slots in.
inline constexpr uint8_t kSlotFireSpr = 0x0B;
inline constexpr uint8_t kSlotBreathSpr = 0x1A;
inline constexpr uint16_t kRAM_FireSpr_HitGroundFlag = 0x020D; // $020D,x (CODE_0DE8C2)
// The block bounce sprites ($0D slots in) and the coin/hammer sprites
// ($11 in), the same layout as SMB1's.
inline constexpr uint8_t kSlotBounceSpr = 0x0D;
inline constexpr uint8_t kSlotHammerSpr = 0x11;
inline constexpr uint16_t kRAM_BounceSpr_State = 0x0035;      // $35,x: 0 free, $11 block, $12 brick
inline constexpr uint16_t kRAM_BounceSpr_XSpeed = 0x006A;
inline constexpr uint16_t kRAM_BounceSpr_XPosHi = 0x0085;
inline constexpr uint16_t kRAM_BounceSpr_YSpeed = 0x00AD;
inline constexpr uint16_t kRAM_BounceSpr_YPosHi = 0x00C8;
inline constexpr uint16_t kRAM_BounceSpr_XPosLo = 0x0226;
inline constexpr uint16_t kRAM_BounceSpr_YPosLo = 0x0244;
inline constexpr uint16_t kRAM_BounceSpr_SubYSpeed = 0x0449;
inline constexpr uint16_t kRAM_CoinSpr_State = 0x0039;        // $39,x: 0 free, 1 rising, 2+ a hammer
inline constexpr uint16_t kRAM_CoinSpr_XPosHi = 0x0089;
inline constexpr uint16_t kRAM_CoinSpr_YSpeed = 0x00B1;
inline constexpr uint16_t kRAM_CoinSpr_YPosHi = 0x00CC;
inline constexpr uint16_t kRAM_CoinSpr_XPosLo = 0x022A;
inline constexpr uint16_t kRAM_CoinSpr_YPosLo = 0x0248;
inline constexpr uint16_t kRAM_BlockYPosIndex = 0x03E6;
inline constexpr uint16_t kRAM_BlockXPosIndex = 0x03E8;
inline constexpr uint16_t kRAM_BlockTile = 0x03EA;
inline constexpr uint16_t kRAM_CoinSprBlockPosXHi = 0x03EC;
inline constexpr uint16_t kRAM_RevertBlockStateFlag = 0x03EE;
inline constexpr uint16_t kRAM_BrickShatterXPos = 0x03F3;
inline constexpr uint16_t kRAM_Powerup_PowerupType = 0x020C;   // 0 mushroom/flower, 2 star, 3 1-up, 4 poison
inline constexpr uint16_t kRAM_NorSpr_XSpeed = 0x005E;
inline constexpr uint16_t kRAM_NorSpr_XPosHi = 0x0079;
inline constexpr uint16_t kRAM_NorSpr_YSpeed = 0x00A1;
inline constexpr uint16_t kRAM_NorSpr_YPosHi = 0x00BC;
inline constexpr uint16_t kRAM_NorSpr_XPosLo = 0x021A;
inline constexpr uint16_t kRAM_NorSpr_YPosLo = 0x0238;
inline constexpr uint16_t kRAM_NorSpr_SubYPos = 0x041D;
inline constexpr uint16_t kRAM_NorSpr_SubYSpeed = 0x043D;
inline constexpr uint16_t kRAM_NorSpr_HitboxSizeIndex = 0x0490;     // CODE_0DCB08

// Sprite IDs the level-data objects spawn. Same values as SMB1's.
inline constexpr uint8_t kSpriteID_HammerBro = 0x05;
inline constexpr uint8_t kSpriteID_Goomba = 0x06;
inline constexpr uint8_t kSpriteID_BulletBill = 0x08;
inline constexpr uint8_t kSpriteID_PiranhaPlant = 0x0D;
inline constexpr uint8_t kSpriteID_GreenBouncingParakoopa = 0x0E;
inline constexpr uint8_t kSpriteID_RedVerticalParakoopa = 0x0F;
inline constexpr uint8_t kSpriteID_GreenHorizontalParakoopa = 0x10;
inline constexpr uint8_t kSpriteID_Spiny = 0x12;
inline constexpr uint8_t kSpriteID_FireworksGenerator = 0x16;
inline constexpr uint8_t kSpriteID_RedFlyingCheepCheepGenerator = 0x14;
inline constexpr uint8_t kSpriteID_BulletBillGenerator = 0x17;
inline constexpr uint8_t kSpriteID_RemoveGenerators = 0x18;
inline constexpr uint8_t kSpriteID_PulleyGirderPlatform = 0x24;       // CODE_0DDB80's range
inline constexpr uint8_t kSpriteID_UpMovingGirderPlatformLift = 0x2B; // (exclusive end)
inline constexpr uint8_t kSpriteID_Bowser = 0x2D;
inline constexpr uint8_t kSpriteID_Powerup = 0x2E;
inline constexpr uint8_t kSpriteID_Flagpole = 0x30;
inline constexpr uint8_t kSpriteID_GoalObject = 0x31;
inline constexpr uint8_t kSpriteID_RedSpringboard = 0x32;
inline constexpr uint8_t kSpriteID_BulletBillLauncher = 0x33;
inline constexpr uint8_t kSpriteID_GreenKoopa = 0x00;
inline constexpr uint8_t kSpriteID_RedKoopa = 0x01;
inline constexpr uint8_t kSpriteID_BuzzyBeetle = 0x02;
inline constexpr uint8_t kSpriteID_RedKoopaNoLedgeWalk = 0x03;
// SMB1's stationary green Koopa. SMBLL's DATA_0DC4DD/DATA_0DCC50 give ID
// $04 the Piranha Plant's initializer and CODE_0DAB1F's rise-and-sink.
inline constexpr uint8_t kSpriteID_RedPiranhaPlant = 0x04;
inline constexpr uint8_t kSpriteID_Blooper = 0x07;
inline constexpr uint8_t kSpriteID_StationaryYellowParakoopa = 0x09;
inline constexpr uint8_t kSpriteID_GreenSwimmingCheepCheep = 0x0A;
inline constexpr uint8_t kSpriteID_RedSwimmingCheepCheep = 0x0B;
inline constexpr uint8_t kSpriteID_Podoboo = 0x0C;
inline constexpr uint8_t kSpriteID_Lakitu = 0x11;
inline constexpr uint8_t kSpriteID_UnknownEnemy = 0x13;
inline constexpr uint8_t kSpriteID_BowserFireGenerator = 0x15;
inline constexpr uint8_t kSpriteID_SlowClockwiseFirebar = 0x1B;
inline constexpr uint8_t kSpriteID_FastClockwiseFirebar = 0x1C;
inline constexpr uint8_t kSpriteID_SlowCounterClockwiseFirebar = 0x1D;
inline constexpr uint8_t kSpriteID_FastCounterClockwiseFirebar = 0x1E;
inline constexpr uint8_t kSpriteID_LargeClockwiseFirebar = 0x1F;
inline constexpr uint8_t kSpriteID_StationaryFirebar0 = 0x20;
inline constexpr uint8_t kSpriteID_StationaryFirebar1 = 0x21;
inline constexpr uint8_t kSpriteID_StationaryFirebar2 = 0x22;
inline constexpr uint8_t kSpriteID_VerticalMovingGirderPlatform = 0x25;
inline constexpr uint8_t kSpriteID_ScreenWrappingUpMovingGirderPlatform = 0x26;
inline constexpr uint8_t kSpriteID_ScreenWrappingDownMovingGirderPlatform = 0x27;
inline constexpr uint8_t kSpriteID_HorizontalMovingGirderPlatform = 0x28;
inline constexpr uint8_t kSpriteID_WeighedDownGirderPlatform = 0x29;
inline constexpr uint8_t kSpriteID_RightMovingGirderPlatform = 0x2A;
inline constexpr uint8_t kSpriteID_DownMovingGirderPlatformLift = 0x2C;
inline constexpr uint8_t kSpriteID_Vine = 0x2F;
inline constexpr uint8_t kSpriteID_WarpZone = 0x34;
inline constexpr uint8_t kSpriteID_PeachAndToad = 0x35;
inline constexpr uint8_t kSpriteID_SpawnTwoGoombasYB0 = 0x37;   // $37-$3A goombas, $3B-$3E koopas
inline constexpr uint8_t kSpriteID_SpawnTwoKoopasYB0 = 0x3B;
inline constexpr uint8_t kSpriteID_SpawnThreeKoopasY70 = 0x3E;

// The two per-slot countdown tables inside $0788 ($0792,x and $07A2,x),
// as indices into Game::timers0788_. Same layout as SMB1's.
inline constexpr uint8_t kTimerNorSpr0792 = 0x0A;
inline constexpr uint8_t kTimerNorSpr07A2 = 0x1A;
inline constexpr uint8_t kTimerStompChain = 0x15;    // $079D
inline constexpr uint8_t kTimerHurt = 0x26;          // $07AE
inline constexpr uint8_t kTimerStarPower = 0x27;     // $07AF

// ---------------------------------------------------------------------------
// The $7FFB00 save buffer the shell fills before handing over, and the
// one byte of it SMBLL adds. +0 world, +1 level, +2 sublevel, +5 the
// title-screen menu-options index SMB1 does not have.
// ---------------------------------------------------------------------------
inline constexpr uint32_t kSaveBuffer = 0x7FFB00;
inline constexpr uint32_t kDisplayTitleScreenMenuOptionsIndex = 0x7FFB05;

// ---------------------------------------------------------------------------
// SRAM the shell writes before it launches us.
// ---------------------------------------------------------------------------
// SMBLL's own top-score digits: $701FE8, **not** SMB1's $701FE0. The two
// games keep separate high scores in the same SRAM page.
inline constexpr uint32_t kSRAM_SMBLL_TopScoreDigits = 0x701FE8;    // 6 digits
inline constexpr uint32_t kSRAM_RunningDemoFlag = 0x701FF2;
// $700008/$700009, from SRAM_Map_SMAS.asm's own defines -- **not**
// $701FF2/$701FF3, which is where these sat until Unit 2 of M1. $701FF2
// is RunningDemoFlag, so the game-select screen's world and level were
// being read out of the demo flag and the byte after it: every level
// started as 1-1, and a demo would have started world 2.
inline constexpr uint32_t kSRAM_InitialSelectedWorld = 0x700008;
inline constexpr uint32_t kSRAM_CurrentSaveFile = 0x70000E; // SRAM_SMAS_Global_CurrentSaveFile
inline constexpr uint32_t kSRAM_InitialSelectedLevel = 0x700009;
inline constexpr uint32_t kSRAM_Controller1PluggedInFlag = 0x701FF4;
inline constexpr uint32_t kSRAM_Controller2PluggedInFlag = 0x701FF6;
// $700007, not $701FF7 (which SRAM_Map_SMAS.asm marks empty, between the
// two plugged-in flags): the frame-advance debug in RunFrame and the
// level engine's CODE_0FDEFE arm both read the wrong byte until M2.
inline constexpr uint32_t kSRAM_EnableSMASDebugModeFlag = 0x700007;
inline constexpr uint32_t kSRAM_ControllerTypeX = 0x700006;

// ---------------------------------------------------------------------------
// ROM. Graphics first: SMBLL has three blobs of its own in bank $10 and
// shares the rest with SMB1, because `%SetDuplicateOrNullPointer` in
// Routine_Macros_SMB1.asm aliases every `SMBLL_UncompressedGFX_*` label
// onto SMB1's. They are already in the asset manifest under their SMB1_
// names; the addresses are what matters here.
// ---------------------------------------------------------------------------
// SMBLL_UncompressedGFX_FG_GlobalTiles ($108000) through
// SMBLL_UncompressedGFX_FG_TitleLogo_End ($10C000) -- one contiguous run,
// which is how CODE_0E8000 DMAs it. SMBLL's own tiles and title logo.
inline constexpr uint32_t kROM_GFX_FG_GlobalTiles = 0x108000;
inline constexpr uint16_t kROM_GFX_FG_GlobalTilesSize = 0x4000;
// Shared with SMB1.
inline constexpr uint32_t kROM_GFX_Sprite_GlobalTiles = 0x078000;
// SMBLL_UncompressedGFX_Player_Mario, aliased onto SMB1's; Luigi is the
// same run with bit $40 set in the pointer's high byte ($0AC000).
inline constexpr uint32_t kROM_GFX_Player_Mario = 0x0A8000;
inline constexpr uint16_t kPlayerVRAMAddress = 0x6000;
inline constexpr uint16_t kPlayerGraphicsUploadSize = 0x0100;
inline constexpr uint32_t kROM_GFX_Layer3 = 0x0CF800;

// CODE_0D8BD4: the status-bar/preview text strings, $1A6 bytes.
// DATA_0D8D39 is the same run at +$165.
inline constexpr uint32_t kROM_StatusBarTextStrings = 0x0D8BD4;
inline constexpr uint16_t kStatusBarTextGameOverOffset = 0x0165; // DATA_0D8D39

// The level palette chain: DATA_0E93B8 (71 areas x 16 slot indices),
// DATA_0EACA3 (66 word offsets) and DATA_0EAD27 (the colour pool).
inline constexpr uint32_t kROM_LevelPaletteIndexes = 0x0E93B8;
inline constexpr uint32_t kROM_PaletteOffsetTable = 0x0EACA3;
inline constexpr uint32_t kROM_PaletteColorPool = 0x0EAD27;

// DATA_0E9140: the indirect HDMA table for a water level's Layer 2.
inline constexpr uint32_t kROM_UnderwaterLayer2HDMATable = 0x0E9140;

// DATA_0E9828 (8 words) and DATA_0E9838 (4 rows x 16 words): the
// back-area colours and the player palettes CODE_0E98C3 builds from.
inline constexpr uint32_t kROM_BackAreaColors = 0x0E9828;
inline constexpr uint32_t kROM_PlayerPalettes = 0x0E9838;

// DATA_0FE653: the title logo's stripe image, $240 bytes ending in
// $FFFF, copied into the $1702 buffer by CODE_0FE893.
inline constexpr uint32_t kROM_TitleScreenLogoStripe = 0x0FE653;

// The level-data chain CODE_0EC3BD walks, all in unshifted bank $0E and
// all inside the SMBLL_LevelData manifest blob: per-world offsets into
// SMBLL_LevelIDsAndTileset (thirteen worlds, four or five areas each),
// then the sprite- and object-stream pointer tables, then the streams.
inline constexpr uint32_t kROM_LevelData_LevelIDRelativePtrs = 0x0EC499;  // DATA_0EC499 (13)
inline constexpr uint32_t kROM_LevelData_LevelIDsAndTileset = 0x0EC4A6;   // SMBLL_LevelIDsAndTileset
inline constexpr uint32_t kROM_LevelData_SpriteDataRelativePtrs = 0x0EC4EC; // DATA_0EC4EC (4)
inline constexpr uint32_t kROM_LevelData_SpriteDataPtrs_Lo = 0x0EC4F0;    // DATA_0EC4F0
inline constexpr uint32_t kROM_LevelData_SpriteDataPtrs_Hi = 0x0EC537;    // DATA_0EC537
inline constexpr uint32_t kROM_LevelData_ObjectDataRelativePtrs = 0x0EC57E; // DATA_0EC57E (4)
inline constexpr uint32_t kROM_LevelData_ObjectDataPtrs_Lo = 0x0EC582;    // DATA_0EC582
inline constexpr uint32_t kROM_LevelData_ObjectDataPtrs_Hi = 0x0EC5C9;    // DATA_0EC5C9

// The column pipeline's own tables (LevelLoad.cpp). Banks $0D and $0E are
// unshifted; DATA_0FF7CB is not -- it is in bank $0F's -$51 region, which
// is why the scenery patterns are the one entry below whose address is
// not its label. It lands inside the SMBLL_StripeImages blob, which is
// one contiguous run of bank-$0F data rather than stripe images alone.
inline constexpr uint32_t kROM_Map16PointerLo = 0x0D910B;        // DATA_0D910B (4)
inline constexpr uint32_t kROM_Map16PointerHi = 0x0D910F;        // DATA_0D910F (4, bank $0D implied)
inline constexpr uint32_t kROM_SceneryPatternOffsets = 0x0DA0F0; // DATA_0DA0F0 (3, indexed y-1)
inline constexpr uint32_t kROM_SceneryPatterns = 0x0FF77A;       // DATA_0FF7CB at -$51 (3 x 48)
inline constexpr uint32_t kROM_SceneryTiles = 0x0DA0F3;          // DATA_0DA0F3 (35)
inline constexpr uint32_t kROM_DecorationOffsets = 0x0DA116;     // DATA_0DA116 (4)
inline constexpr uint32_t kROM_DecorationTiles = 0x0DA11A;       // DATA_0DA11A (39)
inline constexpr uint32_t kROM_GroundTilePerLevelType = 0x0DA141;// DATA_0DA141 (4)
inline constexpr uint32_t kROM_GroundShapeMasks = 0x0DA145;      // DATA_0DA145 (16 x 2)
inline constexpr uint32_t kROM_AlternateObjectTiles = 0x0E89DC;  // DATA_0E89DC (11 rows x 10)

// DATA_0FE06D: world*4+level -> real sublevel index, read by CODE_0E8000
// when the shell hands over a world/level. 13 worlds x 4.
inline constexpr uint32_t kROM_WorldLevelIndexTable = 0x0FE06D;

// DATA_0FF391 (lo) / DATA_0FF3B3 (hi), located at -$51: the 34 stripe
// images SMBLL_VBlankRoutine selects between. SMB1 has 19; SMBLL's three
// extra tilesets are why it has $22.
inline constexpr uint32_t kROM_StripeImagePointersLo = 0x0FF340;
inline constexpr uint32_t kROM_StripeImagePointersHi = 0x0FF362;
inline constexpr uint8_t kStripeImageCount = 0x22;
// The bank CODE_0D81C5 hard-wires into DMA channel 1's source bank,
// whatever the pointer says (`LDA.b #DATA_0FF69F>>16`).
inline constexpr uint32_t kStripeImageBank = 0x0F0000;

// ---------------------------------------------------------------------------
// Sound and music IDs, from Misc_Defines_SMBLL.asm. SMBLL shares SMAS's
// sound engine and SMB1's music bank, so these agree with SMB1's.
// ---------------------------------------------------------------------------
inline constexpr uint8_t kLevelMusic_MusicFade = 0x80;
inline constexpr uint8_t kLevelMusic_StopMusicCommand = 0xF0;
// SMBLL's title music is $15 where SMB1's is $14 -- the one real
// difference in CODE_0D9E3F (see align.py --diff 0D9E3F).
inline constexpr uint8_t kLevelMusic_SMBLLTitleScreen = 0x15;
inline constexpr uint8_t kSound0060_EchoSpinJumpKill = 0x08;
// $1601 bit 5. SMBLL's wind is a *sound-engine* effect, so entering a
// level turns it off through the sound channel rather than a game flag;
// SMB1 has no counterpart. Misc_Defines_SMBLL.asm line 82.
inline constexpr uint8_t kSound0061_TurnAround = 0x04;
inline constexpr uint8_t kSound0061_TurnOnWind = 0x10;
inline constexpr uint8_t kSound0061_TurnOffWind = 0x20;
inline constexpr uint8_t kSound0063_Correct = 0x29;
inline constexpr uint8_t kSound0063_Wrong = 0x2A;
inline constexpr uint8_t kSound0063_BulletShoot = 0x09;
inline constexpr uint8_t kSound0063_AddTimerToScore = 0x4B;
inline constexpr uint8_t kSound0063_FinishAddTimerToScore = 0x4C;
inline constexpr uint8_t kSound0060_LouderFireworksBang = 0x29;
inline constexpr uint8_t kSound0063_Coin = 0x01;
inline constexpr uint8_t kSound0063_1up = 0x05;
inline constexpr uint8_t kSound0063_ShootFireball = 0x06;
inline constexpr uint8_t kSound0063_CannonShoot = 0x4A;
// The rest of the set SMB1's module uses, copied from its Constants.h:
// the music values match Misc_Defines_SMBLL.asm's !Define_SMBLL_LevelMusic_*
// for every ID the two games share, and the sounds are SMAS-wide defines.
inline constexpr uint8_t kLevelMusic_MarioDied = 0x09;
inline constexpr uint8_t kLevelMusic_GameOver = 0x0A;
inline constexpr uint8_t kLevelMusic_HaveStar = 0x0D;
inline constexpr uint8_t kLevelMusic_BowserBattle = 0x04;
inline constexpr uint8_t kLevelMusic_FinalBowserBattle = 0x05;
inline constexpr uint8_t kLevelMusic_PassedBoss = 0x0B;
inline constexpr uint8_t kLevelMusic_PassedLevel = 0x0C;
inline constexpr uint8_t kLevelMusic_LowerVolumeCommand = 0xF1;
inline constexpr uint8_t kLevelMusic_RestoreVolumeCommand = 0xF2;
inline constexpr uint8_t kLevelMusic_CopyOfMusicFade = 0xF3;
inline constexpr uint8_t kLevelMusic_SMBLLPeachRescued = 0x10;
inline constexpr uint8_t kSound0060_HitHead = 0x01;
inline constexpr uint8_t kSound0060_Contact = 0x02;
inline constexpr uint8_t kSound0060_Stomp1 = 0x13;
inline constexpr uint8_t kSound0060_Stomp7 = 0x19;
inline constexpr uint8_t kSound0060_KickShell = 0x03;
inline constexpr uint8_t kSound0060_IntoPipe = 0x04;
inline constexpr uint8_t kSound0060_GetPowerup = 0x0A;
inline constexpr uint8_t kSound0060_Swim = 0x0E;
inline constexpr uint8_t kSound0060_ClimbVine = 0x30;
inline constexpr uint8_t kSound0060_GrabFlagpole = 0x46;
inline constexpr uint8_t kSound0060_IncreaseMusicTempo = 0xFF;
inline constexpr uint8_t kSound0060_BlarggRoar = 0x25;
inline constexpr uint8_t kSound0060_BowserBreathFire = 0x3A;
inline constexpr uint8_t kSound0060_SaveGame = 0x3B;
inline constexpr uint8_t kSound0060_FlyWithCape = 0x09;
inline constexpr uint8_t kSound0060_HurtWhileFlying = 0x0F;
inline constexpr uint8_t kSound0060_YoshiSpit = 0x20;
inline constexpr uint8_t kSound0060_SMB2UPickupItem = 0x2B;
inline constexpr uint8_t kSound0060_Pause1 = 0x43;
inline constexpr uint8_t kSound0061_Jump = 0x01;
inline constexpr uint8_t kSound0063_HitItemBlock = 0x02;
inline constexpr uint8_t kSound0063_BreakBlock = 0x07;
inline constexpr uint8_t kSound0063_Springboard = 0x08;
inline constexpr uint8_t kSound0063_HitVineBlock = 0x03;
inline constexpr uint8_t kSound0063_CastleCollapse = 0x16;
inline constexpr uint8_t kSound0063_FireSpit = 0x17;
inline constexpr uint8_t kSound0063_LemmyWendyLandInLava = 0x20;
inline constexpr uint8_t kSound0063_Thunder = 0x18;
inline constexpr uint8_t kSound0063_OverworldTileReveal = 0x15;

// !Joypad_* as SMB1 masks them: "1" bytes are the $4219 half (B Y Sel St
// U D L R), "2" bytes the $4218 half (A X L R).
inline constexpr uint8_t kPad1_B = 0x80;
inline constexpr uint8_t kPad1_Y = 0x40;
inline constexpr uint8_t kPad1_Select = 0x20;
inline constexpr uint8_t kPad1_Start = 0x10;
inline constexpr uint8_t kPad1_Up = 0x08;
inline constexpr uint8_t kPad1_Down = 0x04;
inline constexpr uint8_t kPad1_Left = 0x02;
inline constexpr uint8_t kPad1_Right = 0x01;
inline constexpr uint8_t kPad2_A = 0x80;
inline constexpr uint8_t kPad2_X = 0x40;
inline constexpr uint8_t kPad2_L = 0x20;
inline constexpr uint8_t kPad2_R = 0x10;

// ---------------------------------------------------------------------------
// The parallel player+sprite tables, copied from SMB1's Constants.h: the
// WRAM layout is SMB1's, and SMBLL's listing indexes the same bases
// (`LDA.b $5D,x`, `STA.w $0219,x`). Slot 0 is the player, the normal
// sprites 1-9, the fireballs $0B/$0C.
// ---------------------------------------------------------------------------
inline constexpr uint16_t kTblXSpeed = 0x005D;
inline constexpr uint16_t kTblXPosHi = 0x0078;
inline constexpr uint16_t kTblYSpeed = 0x00A0;
inline constexpr uint16_t kTblYPosHi = 0x00BB;
inline constexpr uint16_t kTblXPosLo = 0x0219;
inline constexpr uint16_t kTblYPosLo = 0x0237;
inline constexpr uint16_t kTblSubXPos = 0x0401;
inline constexpr uint16_t kTblSubYPos = 0x041C;
inline constexpr uint16_t kTblSubYSpeed = 0x043C;
inline constexpr uint16_t kTblHitboxSize = 0x048F;
// Indexed by the entry number (the Y in CODE_0DFD6E/CODE_0DFDF1).
inline constexpr uint16_t kTblScreenXLo = 0x03AD;
inline constexpr uint16_t kTblScreenY = 0x03B8;
inline constexpr uint16_t kTblScreenXHi = 0x03C1;
inline constexpr uint16_t kTblOffscreenBits = 0x03D0;
inline constexpr uint16_t kTblOffscreenHi = 0x0E00;
inline constexpr uint16_t kTblOffscreenLo = 0x0E08;
inline constexpr uint16_t kTblDistanceFromCamera = 0x0E87;
inline constexpr uint16_t kTblHitboxLeft = 0x0F9C;

// RAM_SMB1_Level_SpriteOAMIndexTable; SMBLL writes the same fixed slots
// through DP $0700 as `$62`..`$68` (= $0B45 + $1D..$23).
inline constexpr uint32_t kSpriteOAMIndexTable = 0x000B45;

} // namespace Games::SMBLL
