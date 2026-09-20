#pragma once

#include <cstdint>

// Addresses and IDs shared by the Games::SMB1::Game translation units.
// Everything here is transcribed from the disassembly's RAM_Map_SMB1.asm,
// SMAS/SRAM_Map_SMAS.asm, Misc_Defines_SMB1.asm / Misc_Defines_SMAS.asm
// and the `;$xxxxxx` address comments in Routine_Macros_SMB1.asm.
namespace Games::SMB1 {

// ADC/SBC with an explicit carry, the way every multi-byte position and
// speed update in this game is written. `carry` is both the flag coming
// in and the flag going out.
inline uint8_t AddWithCarry(uint8_t a, uint8_t b, bool& carry) {
    uint16_t sum = static_cast<uint16_t>(a) + b + (carry ? 1 : 0);
    carry = sum > 0xFF;
    return static_cast<uint8_t>(sum);
}

inline uint8_t SubWithBorrow(uint8_t a, uint8_t b, bool& carry) {
    uint16_t difference = static_cast<uint16_t>(a) - b - (carry ? 0 : 1);
    carry = difference <= 0xFF;
    return static_cast<uint8_t>(difference);
}

// WRAM blocks the original addresses absolutely and hardware DMAs from
// (they stay in Soup::Bus WRAM, see the class comment in Game.h).
inline constexpr uint32_t kOAMBuffer = 0x000800;          // RAM_SMB1_Global_OAMBuffer, 128 x 4
inline constexpr uint32_t kUpperOAMBuffer = 0x000A00;     // SMB1_UpperOAMBuffer, 32 bytes
inline constexpr uint32_t kOAMTileSizeBuffer = 0x000C00;  // RAM_SMB1_Global_OAMTileSizeBuffer, 128 x 4
inline constexpr uint32_t kContactSpriteAnimationFrame = 0x000B25; // RAM_Level_ContactSpr_AnimationFrame, 5 bytes
inline constexpr uint32_t kSpriteOAMIndexTable = 0x000B45;// RAM_SMB1_Level_SpriteOAMIndexTable
inline constexpr uint32_t kPaletteMirror = 0x001000;      // RAM_SMB1_Global_PaletteMirror, 0x200
inline constexpr uint32_t kStripeImageUploadIndex = 0x001700; // RAM_SMB1_Global_StripeImageUploadIndexLo (+2 = table)
inline constexpr uint32_t kStripeImageUploadTable = 0x001702; // SMB1_StripeImageUploadTable[$00].LowByte
inline constexpr uint32_t kLevelColumnStripeBuffer = 0x001A00; // $1A00 = index, $1A02 = the Layer 1 column stripes
inline constexpr uint32_t kLayer1TilemapQueue = 0x7F0000; // "$7F0002 = Layer 2 tilemap VRAM address" per the RAM map's comment
inline constexpr uint32_t kLayer2TilemapQueue = 0x7F2000;
inline constexpr uint32_t kSaveBuffer = 0x7FFB00;         // RAM_SMB1_Global_SaveBuffer (+0 world, +1 level, +3 lives, +4 other lives, +5 hard mode, +6 2-player flag)

// The normal-sprite tables (RAM_SMB1_NorSpr_* = the matching Player_*
// address + 1; slots 0-8). Accessed by address through Game::ReadRam/
// WriteRam until the sprite engine (M3) gives them members.
inline constexpr uint16_t kRAM_NorSpr_SpriteSlotExistsFlag = 0x0010;
inline constexpr uint16_t kRAM_NorSpr_SpriteID = 0x001C;
inline constexpr uint16_t kRAM_NorSpr_SpriteStatusFlags = 0x0029;
inline constexpr uint16_t kRAM_NorSpr_XSpeed = 0x005E;
inline constexpr uint16_t kRAM_NorSpr_XPosHi = 0x0079;
inline constexpr uint16_t kRAM_NorSpr_YSpeed = 0x00A1;
inline constexpr uint16_t kRAM_NorSpr_YPosHi = 0x00BC;
inline constexpr uint16_t kRAM_NorSpr_XPosLo = 0x021A;
inline constexpr uint16_t kRAM_NorSpr_YPosLo = 0x0238;
inline constexpr uint16_t kRAM_NorSpr_SubYPos = 0x041D;
inline constexpr uint16_t kRAM_NorSpr_SubYSpeed = 0x043D;
inline constexpr uint16_t kRAM_NorSpr_HitboxSizeIndex = 0x0490;

// The two cutscene bytes that share the $0203 sprite table's first two
// entries (RAM_SMB1_Cutscene_MaxXPosHi / _CanScrollFlag).
inline constexpr uint16_t kRAM_Cutscene_MaxXPosHi = 0x0203;
inline constexpr uint16_t kRAM_Cutscene_CanScrollFlag = 0x0204;
// The parallel player+sprite tables, by their RAM_Map_SMB1.asm base.
// Slot 0 is the player; the normal sprites are 1-9 (RAM_SMB1_NorSpr_* is
// always the matching RAM_SMB1_Player_* address + 1), the two player
// fireballs are $0B/$0C, the hammers $0D/$0E and the three breath
// bubbles $1A-$1C -- exactly the offsets DATA_03FDC1 ($0B,$1A,$11) and
// the `ADC #$0B` idioms add to the slot before indexing.
inline constexpr uint16_t kTblXSpeed = 0x005D;      // RAM_SMB1_Player_XSpeed
inline constexpr uint16_t kTblXPosHi = 0x0078;      // RAM_SMB1_Player_XPosHi
inline constexpr uint16_t kTblYSpeed = 0x00A0;      // RAM_SMB1_Player_YSpeed
inline constexpr uint16_t kTblYPosHi = 0x00BB;      // RAM_SMB1_Player_YPosHi
inline constexpr uint16_t kTblXPosLo = 0x0219;      // RAM_SMB1_Player_XPosLo
inline constexpr uint16_t kTblYPosLo = 0x0237;      // RAM_SMB1_Player_YPosLo
inline constexpr uint16_t kTblSubXPos = 0x0401;     // $0401,x: the fractional X position
inline constexpr uint16_t kTblSubYPos = 0x041C;     // RAM_SMB1_Player_SubYPos
inline constexpr uint16_t kTblSubYSpeed = 0x043C;   // RAM_SMB1_Player_SubYSpeed
inline constexpr uint16_t kTblHitboxSize = 0x048F;  // RAM_SMB1_Player_HitboxSizeIndex

// The per-sprite "where is it on screen" tables, indexed by the entry
// number (the Y register in CODE_03FD58/CODE_03FDDB), not by slot.
inline constexpr uint16_t kTblScreenXLo = 0x03AD;   // $03AD,y
inline constexpr uint16_t kTblScreenY = 0x03B8;     // $03B8,y
inline constexpr uint16_t kTblScreenXHi = 0x03C1;   // $03C1,y
inline constexpr uint16_t kTblOffscreenBits = 0x03D0;  // $03D0,y
inline constexpr uint16_t kTblOffscreenHi = 0x0E00;    // $0E00,y
inline constexpr uint16_t kTblOffscreenLo = 0x0E08;    // $0E08,y
inline constexpr uint16_t kTblDistanceFromCamera = 0x0E87; // $0E87,y (word)

// Hitbox boundary tables, four bytes per slot ($000F9C+): left, top,
// right, bottom.
inline constexpr uint16_t kTblHitboxLeft = 0x0F9C;  // RAM_SMB1_Player_HitboxLeftBoundary

// The fireball and breath-bubble tables that do not simply fall out of
// the slot offsets above.
inline constexpr uint16_t kRAM_FireSpr_State = 0x0033;        // $0033/$0034
inline constexpr uint16_t kRAM_FireSpr_HitGroundFlag = 0x020D;// RAM_SMB1_NorSpr_Table7E0203+$0A
inline constexpr uint8_t kSlotFireSpr = 0x0B;                 // DATA_03FDC1[0]
inline constexpr uint8_t kSlotBounceSpr = 0x0D;               // the `ADC #$0D` in CODE_03C027/CODE_03FD40
inline constexpr uint8_t kSlotHammerSpr = 0x11;               // DATA_03FDC1[2]; $022A - $0219
inline constexpr uint8_t kSlotBreathSpr = 0x1A;               // DATA_03FDC1[1]

// The bumped-block bookkeeping and the bounce/coin/hammer sprite tables.
// Two bounce slots (one per block the player can have in the air at
// once), nine coin/hammer slots. All slot-indexed, so they stay
// addressed rather than becoming members.
inline constexpr uint16_t kRAM_BounceSpr_State = 0x0035;      // $35,x: 0 free, $11 block, $12 brick
inline constexpr uint16_t kRAM_BounceSpr_XSpeed = 0x006A;
inline constexpr uint16_t kRAM_BounceSpr_XPosHi = 0x0085;
inline constexpr uint16_t kRAM_BounceSpr_YSpeed = 0x00AD;
inline constexpr uint16_t kRAM_BounceSpr_YPosHi = 0x00C8;
inline constexpr uint16_t kRAM_BounceSpr_XPosLo = 0x0226;
inline constexpr uint16_t kRAM_BounceSpr_YPosLo = 0x0244;
inline constexpr uint16_t kRAM_BounceSpr_SubYSpeed = 0x0449;
inline constexpr uint16_t kRAM_CoinSpr_State = 0x0039;        // $39,x: 0 free, 1 rising, 2+ a hammer
inline constexpr uint16_t kRAM_CoinSpr_XSpeed = 0x006E;       // = HammerSpr_XSpeed
inline constexpr uint16_t kRAM_CoinSpr_XPosHi = 0x0089;
inline constexpr uint16_t kRAM_CoinSpr_YSpeed = 0x00B1;
inline constexpr uint16_t kRAM_CoinSpr_YPosHi = 0x00CC;
inline constexpr uint16_t kRAM_CoinSpr_XPosLo = 0x022A;
inline constexpr uint16_t kRAM_CoinSpr_YPosLo = 0x0248;
inline constexpr uint16_t kRAM_BlockYPosIndex = 0x03E6;       // RAM_SMB1_Level_BlockYPosIndex
inline constexpr uint16_t kRAM_BlockXPosIndex = 0x03E8;       // RAM_SMB1_Level_BlockXPosIndex
inline constexpr uint16_t kRAM_BlockTile = 0x03EA;            // RAM_SMB1_Level_BlockTile
inline constexpr uint16_t kRAM_CoinSprBlockPosXHi = 0x03EC;   // RAM_SMB1_CoinSpr_BlockPosXHi
inline constexpr uint16_t kRAM_RevertBlockStateFlag = 0x03EE; // RAM_SMB1_Level_RevertBlockStateFlag
inline constexpr uint16_t kRAM_BrickShatterXPos = 0x03F3;     // $03F3,x: where the two brick halves started

// RAM_SMB1_NorSpr_Table7E0203 + $09: which power-up a bumped item block
// hands to sprite slot 9.
inline constexpr uint16_t kRAM_Powerup_PowerupType = 0x020C;

// !Define_SMB1_SpriteID_NorSpr* (Misc_Defines_SMB1.asm).
inline constexpr uint8_t kSpriteID_BulletBill = 0x08;
inline constexpr uint8_t kSpriteID_Goomba = 0x06;
inline constexpr uint8_t kSpriteID_GreenBouncingParakoopa = 0x0E;
inline constexpr uint8_t kSpriteID_RedVerticalParakoopa = 0x0F;
inline constexpr uint8_t kSpriteID_GreenHorizontalParakoopa = 0x10;
inline constexpr uint8_t kSpriteID_Spiny = 0x12;
inline constexpr uint8_t kSpriteID_FireworksGenerator = 0x16;
inline constexpr uint8_t kSpriteID_Powerup = 0x2E;
inline constexpr uint8_t kSpriteID_PiranhaPlant = 0x0D;
inline constexpr uint8_t kSpriteID_SlowClockwiseFirebar = 0x1B;
inline constexpr uint8_t kSpriteID_FastClockwiseFirebar = 0x1C;
inline constexpr uint8_t kSpriteID_SlowCounterClockwiseFirebar = 0x1D;
inline constexpr uint8_t kSpriteID_FastCounterClockwiseFirebar = 0x1E;
inline constexpr uint8_t kSpriteID_LargeClockwiseFirebar = 0x1F;
inline constexpr uint8_t kSpriteID_StationaryFirebar0 = 0x20;
inline constexpr uint8_t kSpriteID_StationaryFirebar1 = 0x21;
inline constexpr uint8_t kSpriteID_StationaryFirebar2 = 0x22;
inline constexpr uint8_t kSpriteID_PulleyGirderPlatform = 0x24;
inline constexpr uint8_t kSpriteID_VerticalMovingGirderPlatform = 0x25;
inline constexpr uint8_t kSpriteID_ScreenWrappingUpMovingGirderPlatform = 0x26;
inline constexpr uint8_t kSpriteID_ScreenWrappingDownMovingGirderPlatform = 0x27;
inline constexpr uint8_t kSpriteID_HorizontalMovingGirderPlatform = 0x28;
inline constexpr uint8_t kSpriteID_WeighedDownGirderPlatform = 0x29;
inline constexpr uint8_t kSpriteID_RightMovingGirderPlatform = 0x2A;
inline constexpr uint8_t kSpriteID_UpMovingGirderPlatformLift = 0x2B;
inline constexpr uint8_t kSpriteID_RedFlyingCheepCheepGenerator = 0x14;
inline constexpr uint8_t kSpriteID_BulletBillGenerator = 0x17;
inline constexpr uint8_t kSpriteID_RemoveGenerators = 0x18;
inline constexpr uint8_t kSpriteID_Flagpole = 0x30;
inline constexpr uint8_t kSpriteID_GoalObject = 0x31;
inline constexpr uint8_t kSpriteID_RedSpringboard = 0x32;
inline constexpr uint8_t kSpriteID_BulletBillLauncher = 0x33;
inline constexpr uint8_t kSpriteID_GreenKoopa = 0x00;
inline constexpr uint8_t kSpriteID_RedKoopa = 0x01;
inline constexpr uint8_t kSpriteID_BuzzyBeetle = 0x02;
inline constexpr uint8_t kSpriteID_RedKoopaNoLedgeWalk = 0x03;
inline constexpr uint8_t kSpriteID_StationaryGreenKoopa = 0x04;
inline constexpr uint8_t kSpriteID_HammerBro = 0x05;
inline constexpr uint8_t kSpriteID_Blooper = 0x07;
inline constexpr uint8_t kSpriteID_StationaryYellowParakoopa = 0x09;
inline constexpr uint8_t kSpriteID_GreenSwimmingCheepCheep = 0x0A;
inline constexpr uint8_t kSpriteID_RedSwimmingCheepCheep = 0x0B;
inline constexpr uint8_t kSpriteID_Podoboo = 0x0C;
inline constexpr uint8_t kSpriteID_Lakitu = 0x11;
inline constexpr uint8_t kSpriteID_UnknownEnemy = 0x13;
inline constexpr uint8_t kSpriteID_BowserFireGenerator = 0x15;
inline constexpr uint8_t kSpriteID_DownMovingGirderPlatformLift = 0x2C;
inline constexpr uint8_t kSpriteID_Bowser = 0x2D;
inline constexpr uint8_t kSpriteID_Vine = 0x2F;
inline constexpr uint8_t kSpriteID_WarpZone = 0x34;
inline constexpr uint8_t kSpriteID_PeachAndToad = 0x35;
inline constexpr uint8_t kSpriteID_SpawnTwoGoombasYB0 = 0x37;   // $37-$3A goombas, $3B-$3E koopas
inline constexpr uint8_t kSpriteID_SpawnTwoKoopasYB0 = 0x3B;
inline constexpr uint8_t kSpriteID_SpawnThreeKoopasY70 = 0x3E;

// The normal-sprite slots: 0-8 are the real ones CODE_03CB2B and the
// kill loops sweep, 9 is the power-up/vine slot the sprite list can only
// put a power-up into (CODE_03C4E6's `CPX #$08`).
inline constexpr uint8_t kNormalSpriteSlots = 0x0A;

// The two per-slot countdown tables inside RAM7E0788 (the RAM map's
// RAM_SMB1_NorSpr_DecrementingTable7E0792/7E07A2), as indices into
// Game::timers0788_.
inline constexpr uint8_t kTimerNorSpr0792 = 0x0A;
inline constexpr uint8_t kTimerNorSpr07A2 = 0x1A;
inline constexpr uint8_t kTimerStompChain = 0x15;    // $079D
inline constexpr uint8_t kTimerHurt = 0x26;          // RAM_SMB1_Player_HurtTimer
inline constexpr uint8_t kTimerStarPower = 0x27;     // RAM_SMB1_Player_StarPowerTimer

// SRAM the shell hands over (SMAS/SRAM_Map_SMAS.asm).
inline constexpr uint32_t kSRAM_ControllerTypeX = 0x700006;
inline constexpr uint32_t kSRAM_EnableSMASDebugModeFlag = 0x700007;
inline constexpr uint32_t kSRAM_InitialSelectedWorld = 0x700008;
inline constexpr uint32_t kSRAM_InitialSelectedLevel = 0x700009;
inline constexpr uint32_t kSRAM_CutsceneHeartEyesFlag = 0x70000F; // SRAM_SMB1_Cutscene_HeartEyesFlag
inline constexpr uint32_t kSRAM_SMB1_TopScoreDigits = 0x701FE0;   // SRAM_SMB1_Global_TopScoreMillionsDigit.. (6)
// SRAM_SMAS_Global_SaveFileIndexLo/Hi: the byte offset of the save file
// the shell handed this game, and the base every file is measured from.
inline constexpr uint32_t kSRAM_SaveFileIndex = 0x700004;
inline constexpr uint32_t kSRAM_SaveFileBase = 0x700010;
// SRAM_SMB1_Global_CopyOfHardModeActiveFlag/CopyOfCurrentWorld: where
// CODE_05EBAB parks the finished game's progress while the ending's
// "continue" restarts world 1 in hard mode (SRAM_SMAS_Global_UnusedRAM701FF8/9).
inline constexpr uint32_t kSRAM_CopyOfHardModeActiveFlag = 0x701FF8;
inline constexpr uint32_t kSRAM_CopyOfCurrentWorld = 0x701FF9;
inline constexpr uint32_t kSRAM_RunningDemoFlag = 0x701FF2;
inline constexpr uint32_t kSRAM_Controller1PluggedInFlag = 0x701FF4;
inline constexpr uint32_t kSRAM_Controller2PluggedInFlag = 0x701FF6;

// ROM tables read through the bus's sparse ROM (Assets/AssetManifest.h).
inline constexpr uint32_t kROM_WorldLevelIndexTable = 0x05D272;   // UNK_05D272
inline constexpr uint32_t kROM_GFX_FG_GlobalTiles = 0x068000;     // SMB1_UncompressedGFX_FG_GlobalTiles
inline constexpr uint32_t kROM_GFX_Sprite_GlobalTiles = 0x078000; // SMB1_UncompressedGFX_Sprite_GlobalTiles
inline constexpr uint32_t kROM_GFX_Layer3 = 0x0CF800;             // SMB1_UncompressedGFX_Layer3
// DATATABLE_SMB1_LevelData (line 36206) at $04C11C, laid out back to back:
inline constexpr uint32_t kROM_LevelData_LevelIDRelativePtrs = 0x04C11C;    // 8 bytes, per world
inline constexpr uint32_t kROM_LevelData_LevelIDsAndTileset = 0x04C124;     // 36 bytes
inline constexpr uint32_t kROM_LevelData_SpriteDataRelativePtrs = 0x04C148; // 4 bytes, per level type
inline constexpr uint32_t kROM_LevelData_SpriteDataPtrs_Lo = 0x04C14C;      // 34 bytes
inline constexpr uint32_t kROM_LevelData_SpriteDataPtrs_Hi = 0x04C16E;      // 34 bytes
inline constexpr uint32_t kROM_LevelData_ObjectDataRelativePtrs = 0x04C190; // 4 bytes
inline constexpr uint32_t kROM_LevelData_ObjectDataPtrs_Lo = 0x04C194;      // 34 bytes
inline constexpr uint32_t kROM_LevelData_ObjectDataPtrs_Hi = 0x04C1B6;      // 34 bytes

// DATA_0382DE / DATA_0382F1 (line 292): stripe-image pointers indexed by
// RAM_SMB1_Global_StripeImageToUpload, all in bank $03 (the bank byte
// comes from `DATA_0399C5>>16` -- the disassembly notes changing it also
// affects the world 6 Toad cutscene). $1702/$1A02 are the two WRAM
// stripe tables (bank $03's low 8KB mirrors WRAM); the rest are ROM.
// The values are the USA ROM's own bytes at $0382DE/$0382F1: the
// disassembly's DATA_0399xx label names are 13 bytes higher than where
// the USA build actually places them (see AssetManifest.cpp).
inline constexpr uint16_t kStripeImagePointers[19] = {
    0x1702, 0x99B8, 0x99B8, 0x99B8, 0x99B8, 0x1702, 0x1A02, 0x1A02, 0x99B8, 0x99B8,
    0x99B8, 0x99B8, 0x99B9, 0x99DE, 0x9A03, 0x9A56, 0x9A81, 0x9ABC, 0x9ADB,
};
inline constexpr uint32_t kStripeImageBank = 0x030000;

// !Define_SMB1_LevelMusic_* (Misc_Defines_SMB1.asm).
inline constexpr uint8_t kLevelMusic_MarioDied = 0x09;
inline constexpr uint8_t kLevelMusic_GameOver = 0x0A;
inline constexpr uint8_t kLevelMusic_SMB1PeachRescued = 0x0E;
inline constexpr uint8_t kLevelMusic_HaveStar = 0x0D;
inline constexpr uint8_t kLevelMusic_BowserBattle = 0x04;
inline constexpr uint8_t kLevelMusic_FinalBowserBattle = 0x05;
inline constexpr uint8_t kLevelMusic_PassedBoss = 0x0B;
inline constexpr uint8_t kLevelMusic_PassedLevel = 0x0C;
inline constexpr uint8_t kLevelMusic_SMB1TitleScreen = 0x14;
inline constexpr uint8_t kLevelMusic_MusicFade = 0x80;
inline constexpr uint8_t kLevelMusic_StopMusicCommand = 0xF0;
inline constexpr uint8_t kLevelMusic_LowerVolumeCommand = 0xF1;
inline constexpr uint8_t kLevelMusic_RestoreVolumeCommand = 0xF2;
inline constexpr uint8_t kLevelMusic_CopyOfMusicFade = 0xF3;
// !Define_SMAS_Sound00xx_* (Misc_Defines_SMAS.asm).
inline constexpr uint8_t kSound0060_HitHead = 0x01;
inline constexpr uint8_t kSound0060_Contact = 0x02;
inline constexpr uint8_t kSound0060_KickShell = 0x03;
inline constexpr uint8_t kSound0060_IntoPipe = 0x04;
inline constexpr uint8_t kSound0060_GetPowerup = 0x0A;
inline constexpr uint8_t kSound0060_EnemyProjectileThrow = 0x37;
inline constexpr uint8_t kSound0060_Stomp1 = 0x13;
inline constexpr uint8_t kSound0060_Stomp7 = 0x19;
inline constexpr uint8_t kSound0060_EchoSpinJumpKill = 0x08;
inline constexpr uint8_t kSound0060_FlyWithCape = 0x09;
inline constexpr uint8_t kSound0060_Swim = 0x0E;
inline constexpr uint8_t kSound0060_HurtWhileFlying = 0x0F;
inline constexpr uint8_t kSound0060_YoshiSpit = 0x20;
inline constexpr uint8_t kSound0060_SMB2UPickupItem = 0x2B;
inline constexpr uint8_t kSound0060_ClimbVine = 0x30;
inline constexpr uint8_t kSound0060_GrabFlagpole = 0x46;
inline constexpr uint8_t kSound0060_BowserBreathFire = 0x3A;
inline constexpr uint8_t kSound0060_BlarggRoar = 0x25;
inline constexpr uint8_t kSound0060_IncreaseMusicTempo = 0xFF;
inline constexpr uint8_t kSound0061_Jump = 0x01;
inline constexpr uint8_t kSound0063_Coin = 0x01;
inline constexpr uint8_t kSound0063_HitItemBlock = 0x02;
inline constexpr uint8_t kSound0063_BreakBlock = 0x07;
inline constexpr uint8_t kSound0063_1up = 0x05;
inline constexpr uint8_t kSound0063_ShootFireball = 0x06;
inline constexpr uint8_t kSound0063_Podoboo = 0x27;
inline constexpr uint8_t kSound0063_Correct = 0x29;
inline constexpr uint8_t kSound0063_Wrong = 0x2A;
inline constexpr uint8_t kSound0063_CannonShoot = 0x4A;
inline constexpr uint8_t kSound0063_Springboard = 0x08;
inline constexpr uint8_t kSound0063_HitVineBlock = 0x03;
inline constexpr uint8_t kSound0063_BulletShoot = 0x09;
inline constexpr uint8_t kSound0063_CastleCollapse = 0x16;
inline constexpr uint8_t kSound0063_FireSpit = 0x17;
inline constexpr uint8_t kSound0063_AddTimerToScore = 0x4B;
inline constexpr uint8_t kSound0063_FinishAddTimerToScore = 0x4C;
inline constexpr uint8_t kSound0060_LouderFireworksBang = 0x29;
inline constexpr uint8_t kSound0060_SaveGame = 0x3B;
inline constexpr uint8_t kSound0060_Pause1 = 0x43;
inline constexpr uint8_t kSound0063_OverworldTileReveal = 0x15;
inline constexpr uint8_t kSound0063_Thunder = 0x18;
inline constexpr uint8_t kSound0063_LemmyWendyLandInLava = 0x20;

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

} // namespace Games::SMB1
