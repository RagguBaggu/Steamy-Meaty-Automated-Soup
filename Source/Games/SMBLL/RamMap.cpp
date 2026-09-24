#include "Games/SMBLL/Game.h"

#include <bit>

#include "Core/Bus.h"

namespace Games::SMBLL {

// The address map that lets a routine index across member boundaries the
// way the cartridge indexes across WRAM, and -- more importantly -- lets
// CODE_0FF784's page wipe actually clear the members.
//
// **Why this exists at all.** This port keeps most of SMBLL's WRAM in C++
// members rather than in Soup::Bus, which is what makes the translation
// readable. But the ROM's own clears are block wipes over address ranges,
// and CODE_0D983D reads `$07C8,y` with a Y that runs off the end of the
// top-score digits into the score, coin and timer digits that follow. Both
// need an address view of the members. SMB1 learned this the expensive way
// -- see docs/SMB1_RENDERING_PLAN.md §R7.5, where an under-clearing wipe
// was the single root cause of four separate reported defects -- and
// SMBLL's wipe has exactly the same shape, so it needs exactly the same
// machinery. Without it ClearRAMPages clears the bus and silently leaves
// every member holding the previous level's value.
//
// Multi-byte members are registered by pointer, so their in-memory byte
// order has to be the SNES's for the map to read them as a dump would.
static_assert(std::endian::native == std::endian::little, "RAM map assumes little-endian members");

void Game::Reg(uint16_t address, uint8_t& value, const char* name) {
    ramMap_.push_back(RamVar{address, 1, &value, name});
}

void Game::Reg16(uint16_t address, uint16_t& value, const char* name) {
    ramMap_.push_back(RamVar{address, 2, reinterpret_cast<uint8_t*>(&value), name});
}

void Game::Reg24(uint16_t address, uint32_t& value, const char* name) {
    ramMap_.push_back(RamVar{address, 3, reinterpret_cast<uint8_t*>(&value), name});
}

// Every member that mirrors a byte of WRAM. Addresses are SMB1's, because
// SMBLL's WRAM layout is SMB1's (see the Constants.h header comment); the
// handful SMBLL's own RAM map names agree.
void Game::RegisterRamMap() {
    ramMap_.clear();

    // Direct page.
    Reg(0x0009, frameCounter_, "$0009");
    Reg(0x000A, controllerABXYHeld_, "ControllerABXYHeld");
    Reg(0x000B, controllerUpDownHeld_, "ControllerUpDownHeld");
    Reg(0x000C, controllerLeftRightHeld_, "ControllerLeftRightHeld");
    Reg(0x000D, copyOfControllerABXYHeld_, "CopyOfControllerABXYHeld");
    Reg(0x000E, unknownRAM000E_, "$000E");
    Reg(0x000F, playerCurrentState_, "$000F");
    Reg(0x001B, disableSpriteOAMResetFlag_, "$001B");
    Reg(0x0028, playerCurrentPhysicsType_, "Level_Player_CurrentPhysicsType");
    Reg(0x0033, fireballState_, "$0033 (fireball slots)");
    Reg16(0x0042, scratch0042_, "$0042");
    Reg(0x0046, movementDirection_, "$0046");
    Reg(0x005C, currentLevelType_, "$005C");
    Reg(0x005D, playerXSpeed_, "Player_XSpeed");
    Reg(0x0078, playerXPosHi_, "Player_XPosHi");
    Reg(0x0096, unknownRAM0096_, "$0096");
    Reg(0x0099, unknownRAM0099_, "$0099");
    Reg(0x009B, unknownRAM009B_, "$009B");
    Reg(0x009C, unknownRAM009C_, "$009C");
    Reg(0x009D, unknownRAM009D_, "$009D");
    Reg16(0x009E, unknownRAM009E_, "$009E");
    Reg(0x00A0, playerYSpeed_, "Player_YSpeed");
    Reg(0x00BA, unknownRAM00BA_, "$00BA");
    Reg(0x00BB, playerYPosHi_, "Player_YPosHi");
    Reg(0x00DB, unknownRAM00DB_, "$00DB");
    Reg16(0x00E2, scratchE2_, "ScratchRAME2-E3");
    Reg(0x00E4, scratch00E4_, "$00E4");
    Reg(0x00E5, scratch00E5_, "$00E5");
    Reg(0x00E6, scratch00E6_, "$00E6");
    Reg(0x00E8, scratchE8_, "ScratchRAME8");
    Reg16(0x00EB, scratchEB_, "ScratchRAMEB-EC");
    Reg16(0x00ED, scratchED_, "ScratchRAMED-EE");
    Reg16(0x00EF, scratchEF_, "ScratchRAMEF-F0");
    Reg16(0x00F1, scratchF1_, "ScratchRAMF1-F2");
    Reg24(0x00F3, scratchF3_, "ScratchRAMF3-F5");
    Reg(0x00F6, useAlternateObjectsFlag_, "Level_UseAlternateObjectsFlag");
    Reg16(0x00F7, scratchF7_, "ScratchRAMF7-F8");
    Reg(0x00F9, scratchF9_, "ScratchRAMF9");
    Reg24(0x00FA, levelDataPointer_, "Level_LevelDataPtr");
    Reg24(0x00FD, spriteListDataPointer_, "Level_SpriteListDataPtr");
    Reg(0x0109, unknownRAM0109_, "$0109");
    Reg(0x010B, threeByteObjectFlag_, "Level_3ByteObjectFlag");
    Reg(0x010D, goalFlagScoreYPosLo_, "Level_GoalFlagScoreYPosLo");

    // Pages $02-$06.
    Reg(0x0145, addToScoreBuffer_, "Level_ScoreSpr_AddToScoreBuffer");
    Reg(0x0202, playerFacingDirection_, "Level_Player_FacingDirection");
    Reg(0x0219, playerXPosLo_, "Player_XPosLo");
    Reg(0x0236, growVineAtLevelEntranceFlag_, "Level_GrowVineAtLevelEntranceFlag");
    Reg(0x0237, playerYPosLo_, "Player_YPosLo");
    Reg(0x0254, disableAutoPaletteUpdate_, "$0254");
    Reg(0x0256, unknownRAM0256_, "$0256");
    Reg(0x026A, unknownRAM026A_, "$026A");
    Reg(0x026B, bulletShooterXPosHi_, "Level_BulletShooterXPosHi");
    Reg(0x0271, bulletShooterXPosLo_, "Level_BulletShooterXPosLo");
    Reg(0x0277, bulletShooterYPosLo_, "Level_BulletShooterYPosLo");
    Reg(0x0284, unknownRAM0284_, "$0284");
    Reg24(0x0285, graphicsUploadPointer_, "GraphicsUploadPointer");
    Reg16(0x0288, graphicsUploadSize_, "GraphicsUploadSize");
    Reg16(0x028A, graphicsUploadVRAMAddress_, "GraphicsUploadVRAMAddress");
    Reg(0x028C, unknownRAM028C_, "$028C");
    Reg(0x028D, unknownRAM028D_, "$028D");
    Reg(0x028E, unknownRAM028E_, "$028E");
    Reg24(0x028F, playerGraphicsPointer_, "Player_GraphicsPointer");
    Reg16(0x0293, playerGraphicsUploadSize_, "Player_GraphicsUploadSize");
    Reg16(0x0295, playerVRAMAddress_, "Player_VRAMAddress");
    Reg(0x02F7, unknownRAM02F7_, "$02F7");
    Reg(0x02F8, unknownRAM02F8_, "$02F8");
    Reg(0x03A0, unknownRAM03A0_, "$03A0");
    Reg(0x03AD, unknownRAM03AD_, "$03AD");
    Reg(0x03B8, unknownRAM03B8_, "$03B8");
    Reg(0x03F0, blockSlotIndex_, "Level_BlockSlotIndex");
    Reg(0x03F2, blocksThatChangedStateCounter_, "$03F2");
    Reg(0x041C, playerSubYPos_, "Player_SubYPos");
    Reg(0x043C, playerSubYSpeed_, "Player_SubYSpeed");
    Reg(0x045D, minimumXSpeed_, "$045D");
    Reg(0x0463, maximumXSpeed_, "$0463");
    Reg(0x0480, enabledJoypadMask_, "$0480");
    Reg(0x048F, playerHitboxSizeIndex_, "Player_HitboxSizeIndex");
    Reg(0x0500, levelDataMap16_, "Level_LevelDataMap16");
    Reg(0x06A0, unknownRAM06A0_, "$06A0");
    Reg(0x06A1, nextColumnOfLevelData_, "Level_NextColumnOfLevelDataTable");
    Reg(0x06BC, tenCoinBlockHasBeenHitFlag_, "Level_10CoinBlockHasBeenHitFlag");
    Reg(0x06C9, unknownRAM06C9_, "$06C9");
    Reg(0x06CB, spriteToRandomlyGenerate_, "Level_SpriteToRandomlyGenerate");
    Reg(0x06CC, useLateStageSpriteBehaviorFlag_, "$06CC");
    Reg(0x06CD, spriteToSpawnFromGeneratorObject_, "Level_SpriteToSpawnFromGeneratorObject");
    Reg(0x06CE, unknownRAM06CE_, "$06CE");
    Reg(0x06D3, unknownRAM06D3_, "$06D3");
    Reg(0x06D5, playerCurrentPose_, "Player_CurrentPose");
    Reg(0x06D6, warpZoneActiveFlag_, "Level_WarpZoneActiveFlag");
    Reg(0x06D9, unknownRAM06D9_, "$06D9");
    Reg(0x06DA, unknownRAM06DA_, "$06DA");
    Reg(0x06DB, unknownRAM06DB_, "$06DB");

    // Page $07: the level and player bookkeeping the wipes bound.
    Reg(0x06DE, playerWaitBeforeWarpingInPipe_, "Player_WaitBeforeWarpingInPipe");
    Reg(0x06FF, unknownRAM06FF_, "$06FF");
    Reg(0x0700, absoluteXSpeed_, "$0700");
    Reg(0x0701, xAccelerationHi_, "$0701");
    Reg(0x0702, xAccelerationLo_, "$0702");
    Reg(0x0703, unknownRAM0703_, "$0703");
    Reg(0x0704, underwaterLevelFlag_, "Level_UnderwaterLevelFlag");
    Reg(0x0705, playerSubXSpeed_, "$0705");
    Reg(0x0706, unknownRAM0706_, "$0706");
    Reg(0x0707, unknownRAM0707_, "$0707");
    Reg(0x0708, unknownRAM0708_, "$0708");
    Reg(0x0709, currentGravity_, "$0709");
    Reg(0x070A, fallingGravity_, "$070A");
    Reg(0x070B, playerSizeChangeAnimationFlag_, "Level_Player_SizeChangeAnimationFlag");
    Reg(0x070C, unknownRAM070C_, "$070C");
    Reg(0x070D, unknownRAM070D_, "$070D");
    Reg(0x070E, unknownRAM070E_, "$070E");
    Reg(0x0710, levelEntrancePositionIndex_, "$0710");
    Reg(0x0711, unknownRAM0711_, "$0711");
    Reg(0x0712, unknownRAM0712_, "$0712");
    Reg(0x0713, unknownRAM0713_, "$0713");
    Reg(0x0714, playerIsDuckingFlag_, "Level_Player_IsDuckingFlag");
    Reg(0x0715, unknownRAM0715_, "$0715");
    Reg(0x0716, playerDisableObjectInteractionFlag_, "Level_Player_DisableObjectInteractionFlag");
    Reg(0x0717, attractDemoScriptIndex_, "$0717");
    Reg(0x0718, attractDemoHoldCounter_, "$0718");
    Reg(0x0719, cutsceneToadLineToDisplay_, "$0719");
    Reg(0x071A, layer1XPosHi_, "$071A");
    Reg(0x071B, unknownRAM071B_, "$071B");
    Reg(0x071C, unknownRAM071C_, "$071C");
    Reg(0x071D, unknownRAM071D_, "$071D");
    Reg(0x071E, unknownRAM071E_, "$071E");
    Reg(0x071F, unknownRAM071F_, "$071F");
    Reg(0x0720, unknownRAM0720_, "$0720");
    Reg(0x0721, unknownRAM0721_, "$0721");
    Reg(0x0722, copyOfDisableSpriteOAMResetFlag_, "$0722");
    Reg(0x0723, disableScrollingFlag_, "Level_DisableScrollingFlag");
    Reg(0x0725, unknownRAM0725_, "$0725");
    Reg(0x0726, unknownRAM0726_, "$0726");
    Reg(0x0727, unknownRAM0727_, "$0727");
    Reg(0x0728, unknownRAM0728_, "$0728");
    Reg(0x0729, unknownRAM0729_, "$0729");
    Reg(0x072A, unknownRAM072A_, "$072A");
    Reg(0x072B, unknownRAM072B_, "$072B");
    Reg16(0x072C, levelDataIndex_, "Level_LevelDataIndex");
    Reg(0x0733, unknownRAM0733_, "$0733");
    Reg(0x0734, unknownRAM0734_, "$0734");
    Reg(0x0735, unknownRAM0735_, "$0735");
    Reg(0x0739, spriteListDataIndex_, "Level_SpriteListDataIndex");
    Reg(0x073A, initialXPosHiOfSpriteListSprite_, "Level_InitialXposHiOfSpriteListSprite");
    Reg(0x073B, unknownRAM073B_, "$073B");
    Reg(0x073C, unknownRAM073C_, "$073C");
    Reg(0x073F, layer1XPosLo_, "$073F");
    Reg(0x0740, layer1YPosLo_, "$0740");
    Reg(0x0741, unknownRAM0741_, "$0741");
    Reg(0x0742, unknownRAM0742_, "$0742");
    Reg(0x0743, unknownRAM0743_, "$0743");
    Reg(0x0744, unknownRAM0744_, "$0744");
    Reg(0x0745, unknownRAM0745_, "$0745");
    Reg(0x0746, unknownRAM0746_, "$0746");
    Reg(0x0747, freezeSpritesTimer_, "$0747");
    Reg(0x0748, unknownRAM0748_, "$0748");
    Reg(0x0749, cutsceneToadTextTimer_, "$0749");
    Reg(0x074F, levelLoadScratch074F_, "$074F");
    Reg(0x0750, sublevelIDAndTileset_, "Level_SublevelIDAndTileset");
    Reg(0x0751, sublevelStartingScreen_, "$0751");
    Reg(0x0752, triggeredScreenExitFlag_, "$0752");
    Reg(0x0753, currentCharacter_, "$0753");
    Reg(0x0754, playerCurrentSize_, "$0754");
    Reg(0x0755, unknownRAM0755_, "$0755");
    Reg(0x0756, playerCurrentPowerUp_, "$0756");
    Reg(0x0757, unknownRAM0757_, "$0757");
    Reg(0x0758, vineScreenExitFlag_, "Player_VineScreenExitFlag");
    Reg(0x0759, unknownRAM0759_, "$0759");
    Reg(0x075A, playerCurrentLifeCount_, "$075A");
    Reg(0x075B, currentStartingScreen_, "$075B");
    Reg(0x075C, currentLevelNumberDisplay_, "$075C");
    Reg(0x075D, canFindHidden1upFlag_, "$075D");
    Reg(0x075E, playerCurrentCoinCount_, "$075E");
    Reg(0x075F, currentWorld_, "$075F");
    Reg(0x0760, currentLevel_, "$0760");
    Reg(0x0761, otherPlayersLifeCount_, "$0761");
    Reg(0x0762, otherPlayersStartingScreen_, "Player_OtherPlayersStartingScreen");
    Reg(0x0763, otherPlayersLevelNumberDisplay_, "$0763");
    Reg(0x0764, unknownRAM0764_, "$0764");
    Reg(0x0765, otherPlayersCoinCount_, "Player_OtherPlayersCoinCount");
    Reg(0x0766, otherPlayersWorld_, "$0766");
    Reg(0x0767, otherPlayersLevel_, "$0767");
    Reg(0x0769, unknownRAM0769_, "$0769");
    Reg(0x076A, useHardModeEnemyBehaviorFlag_, "$076A");
    Reg(0x0770, gameMode_, "$0770");
    Reg(0x0772, currentState_, "$0772");
    Reg(0x0773, stripeImageToUpload_, "$0773");
    Reg(0x0774, unknownRAM0774_, "$0774");
    Reg(0x0775, unknownRAM0775_, "$0775");
    Reg(0x0776, displayPauseMenuFlag_, "$0776");
    Reg(0x0778, unknownRAM0778_, "$0778");
    Reg(0x077A, menuSelectionIndex077A_, "$077A");
    Reg(0x077F, unknownRAM077F_, "$077F");
    Reg(0x0780, unknownRAM0780_, "$0780");
    Reg(0x0781, unknownRAM0781_, "$0781");
    Reg(0x0787, genericTimer_, "$0787");
    Reg(0x0788, timers0788_, "$0788");
    Reg(0x07B7, randomBytes_, "$07B7");
    // $07C8 onward is the digit run CODE_0D983D indexes past the end of.
    Reg(0x07C8, topScoreDigits_, "$07C8");
    Reg(0x07DA, unknownRAM07DA_, "$07DA");
    Reg(0x07E9, timerDigits_, "Level_Timer digits");
    Reg(0x07FB, hardModeActiveFlag_, "$07FB");
    Reg(0x07FF, unknownRAM07FF_, "$07FF");

    // Pages $0B-$0F.
    Reg(0x0B75, unknownRAM0B75_, "$0B75");
    Reg(0x0B76, unknownRAM0B76_, "$0B76");
    Reg(0x0B78, blinkingCursorFrameCounter_, "$0B78");
    Reg(0x0B7A, unknownRAM0B7A_, "$0B7A");
    Reg(0x0B9A, unknownRAM0B9A_, "$0B9A");
    Reg(0x0B9C, cutsceneToadInitializedFlag_, "$0B9C");
    Reg(0x0BA5, unknownRAM0BA5_, "$0BA5");
    Reg(0x0E1A, unknownRAM0E1A_, "$0E1A");
    Reg(0x0E21, levelPreviewImageToUse_, "$0E21");
    Reg(0x0E22, unknownRAM0E22_, "$0E22");
    Reg(0x0E24, unknownRAM0E24_, "$0E24");
    Reg(0x0E40, unknownRAM0E40_, "$0E40");
    Reg(0x0E41, unknownRAM0E41_, "$0E41");
    Reg(0x0E42, skidDustFrame_, "SkidDustFrame");
    Reg(0x0E46, skidDustXPos_, "SkidDustXPos");
    Reg(0x0E4A, skidDustYPos_, "SkidDustYPos");
    Reg(0x0E4E, unknownRAM0E4E_, "$0E4E");
    Reg(0x0E4F, enableMosaicFadesFlag_, "$0E4F");
    Reg(0x0E65, unknownRAM0E65_, "$0E65");
    Reg(0x0E66, unknownRAM0E66_, "$0E66");
    Reg(0x0E67, unknownRAM0E67_, "$0E67");
    Reg(0x0E68, unknownRAM0E68_, "$0E68");
    Reg(0x0E73, freeMovementDebugFlag_, "$0E73");
    Reg(0x0E7E, mosaicSizeAndBGEnableMirror_, "$0E7E");
    Reg(0x0E7F, fadeDirection_, "$0E7F");
    Reg(0x0EB6, unknownRAM0EB6_, "$0EB6");
    Reg16(0x0EC0, unknownRAM0EC0_, "$0EC0");
    Reg(0x0EC2, unknownRAM0EC2_, "$0EC2");
    Reg(0x0EC3, unknownRAM0EC3_, "$0EC3");
    Reg(0x0EC4, unknownRAM0EC4_, "$0EC4");
    Reg(0x0EC8, unknownRAM0EC8_, "$0EC8");
    Reg(0x0EC9, unknownRAM0EC9_, "$0EC9");
    Reg(0x0ECA, unknownRAM0ECA_, "$0ECA");
    Reg(0x0ECB, unknownRAM0ECB_, "$0ECB");
    Reg16(0x0ECC, unknownRAM0ECC_, "$0ECC");
    Reg16(0x0ECE, unknownRAM0ECE_, "$0ECE");
    Reg(0x0ED0, unknownRAM0ED0_, "$0ED0");
    Reg(0x0ED1, unknownRAM0ED1_, "$0ED1");
    Reg(0x0ED2, layer2YPosLo_, "$0ED2");
    Reg(0x0ED3, layer2YPosHi_, "$0ED3");
    Reg(0x0ED4, layer2QueuePendingFlag_, "$0ED4");
    Reg(0x0ED6, unknownRAM0ED6_, "$0ED6");
    Reg(0x0ED7, unknownRAM0ED7_, "$0ED7");
    Reg16(0x0ED9, unknownRAM0ED9_, "$0ED9");
    Reg(0x0EDB, unknownRAM0EDB_, "$0EDB");
    Reg(0x0EDC, enableLayer3BGFlag_, "$0EDC");
    Reg(0x0EDD, unknownRAM0EDD_, "$0EDD");
    Reg(0x0EDE, irqEnableFlag_, "$0EDE");
    Reg(0x0EDF, unknownRAM0EDF_, "$0EDF");
    Reg(0x0EE0, fixedColorDataMirror_, "$0EE0");
    Reg(0x0EE6, unknownRAM0EE6_, "$0EE6");
    Reg(0x0EE7, unknownRAM0EE7_, "$0EE7");
    Reg(0x0EE8, unknownRAM0EE8_, "$0EE8");
    Reg(0x0EE9, unknownRAM0EE9_, "$0EE9");
    Reg16(0x0EEC, unknownRAM0EEC_, "$0EEC");
    Reg(0x0EEE, layer3XPosLo_, "$0EEE");
    Reg(0x0EEF, layer3XPosHi_, "$0EEF");
    Reg(0x0EF0, unknownRAM0EF0_, "$0EF0");
    Reg(0x0EF2, scanlineToTriggerIRQ_, "$0EF2");
    Reg(0x0EF3, unknownRAM0EF3_, "$0EF3");
    Reg(0x0EF4, unknownRAM0EF4_, "$0EF4");
    Reg(0x0EF5, unknownRAM0EF5_, "$0EF5");
    Reg(0x0EF6, unknownRAM0EF6_, "$0EF6");
    Reg(0x0EF7, unknownRAM0EF7_, "$0EF7");
    Reg(0x0EF8, unknownRAM0EF8_, "$0EF8");
    Reg(0x0EF9, layer1QueuePendingFlag_, "$0EF9");
    Reg16(0x0EFA, unknownRAM0EFA_, "$0EFA");
    Reg(0x0EFC, unknownRAM0EFC_, "$0EFC");
    Reg(0x0EFD, layer2XPosLo_, "$0EFD");
    Reg(0x0EFE, layer2XPosHi_, "$0EFE");
    Reg(0x0F02, unknownRAM0F02_, "$0F02");
    Reg(0x0F03, unknownRAM0F03_, "$0F03");
    Reg(0x0F04, unknownRAM0F04_, "$0F04");
    Reg(0x0F05, unknownRAM0F05_, "$0F05");
    Reg(0x0F06, gameOverBlinkingCursorPos_, "$0F06");
    Reg(0x0F07, unknownRAM0F07_, "$0F07");
    Reg(0x0F08, unknownRAM0F08_, "$0F08");
    Reg(0x0F09, unknownRAM0F09_, "$0F09");
    Reg(0x0F0B, unknownRAM0F0B_, "$0F0B");
    Reg(0x0F24, unknownRAM0F24_, "$0F24");
    Reg(0x0F25, unknownRAM0F25_, "$0F25");
    Reg(0x0F26, unknownRAM0F26_, "$0F26");
    Reg(0x0F2B, noWorld9Flag_, "$0F2B");
    Reg(0x0F30, sceneryPaletteSelect_, "$0F30-$0F32");
    Reg(0x0F35, unknownRAM0F35_, "$0F35");
    Reg(0x0F4C, unknownRAM0F4C_, "$0F4C");
    Reg(0x0F7D, cutsceneRustlingBagFrame_, "$0F7D");
    Reg(0x0F7E, cutsceneToadPoppedOutFlag_, "$0F7E");
    Reg(0x0F7F, cutsceneToadBreakoutTimer_, "$0F7F");
    Reg(0x0F80, cutsceneCloseupFrame_, "$0F80");
    Reg(0x0F81, cutsceneCloseupTimer_, "$0F81");
    Reg(0x0F82, unknownRAM0F82_, "$0F82");
    Reg(0x0F83, endingGfxChunkIndex_, "$0F83");
    Reg(0x0F84, cutsceneInputIndex_, "$0F84");
    Reg(0x0F85, cutsceneInputHoldTimer_, "$0F85");
    Reg(0x0F86, cutsceneInputButtons_, "$0F86");
    Reg(0x0F87, cutscenePeachState_, "$0F87");
    Reg(0x0F88, cutscenePeachStateTimer_, "$0F88");
    Reg(0x0F89, cutsceneHeartCounter_, "$0F89");
    Reg(0x0FB4, unknownRAM0FB4_, "$0FB4-$0FB7");
    Reg(0x0FF4, controllerHold1_, "$0FF4");
    Reg(0x0FF6, controllerPress1_, "$0FF6");
    Reg(0x0FF8, controllerHold2_, "$0FF8");
    Reg(0x0FFA, controllerPress2_, "$0FFA");
    Reg(0x0FFC, p1CtrlDisableLo_, "$0FFC");
    Reg(0x0FFD, p1CtrlDisableHi_, "$0FFD");

    // The $12xx PPU mirrors and the $16xx sound requests. Outside every
    // wipe CODE_0FF784 performs, but registered so the debug views and
    // any address-indexed read see them.
    Reg(0x1200, updateEntirePaletteFlag_, "$1200");
    Reg(0x1201, screenDisplayRegisterMirror_, "$1201");
    Reg(0x1203, hdmaEnableMirror_, "$1203");
    Reg(0x120B, mainScreenLayersMirror_, "$120B");
    Reg(0x120C, subScreenLayersMirror_, "$120C");
    Reg(0x120D, bgModeAndTileSizeSettingMirror_, "$120D");

    // The object decoder's five slots ($1300-$1318), outside every
    // page CODE_0FF784 wipes but registered so the loader's own
    // address-indexed reads and the debug views see them.
    Reg(0x1300, unknownRAM1300_, "$1300-$1304");
    Reg(0x1305, unknownRAM1305_, "$1305-$130E");
    Reg(0x130F, unknownRAM130F_, "$130F-$1313");
    Reg(0x1314, unknownRAM1314_, "$1314-$1318");
    Reg(0x15E5, unknownRAM15E5_, "$15E5");
    Reg(0x1600, soundCh1_, "$1600");
    Reg(0x1601, soundCh2_, "$1601");
    Reg(0x1602, musicCh1_, "$1602");
    Reg(0x1603, soundCh3_, "$1603");
    Reg(0x1680, unknownRAM1680_, "$1680");
}

uint8_t Game::ReadRam(uint16_t address) const {
    for (const RamVar& var : ramMap_) {
        if (address >= var.address && address < static_cast<uint32_t>(var.address) + var.size) {
            return var.data[address - var.address];
        }
    }
    return bus_.Read8(address);
}

void Game::WriteRam(uint16_t address, uint8_t value) {
    for (const RamVar& var : ramMap_) {
        if (address >= var.address && address < static_cast<uint32_t>(var.address) + var.size) {
            var.data[address - var.address] = value;
            return;
        }
    }
    bus_.Write8(address, value);
}

void Game::WipeWRAM(uint16_t begin, uint16_t end) {
    for (const RamVar& var : ramMap_) {
        uint32_t last = static_cast<uint32_t>(var.address) + var.size - 1;
        if (last < begin || var.address > end) {
            continue;
        }
        for (uint32_t a = var.address; a <= last; ++a) {
            if (a >= begin && a <= end) {
                var.data[a - var.address] = 0;
            }
        }
    }
    for (uint32_t a = begin; a <= end; ++a) {
        bus_.Write8(static_cast<uint16_t>(a), 0x00);
    }
}

uint8_t Game::DebugPeekRam(uint16_t address) const {
    return ReadRam(address);
}

void Game::DebugPokeRam(uint16_t address, uint8_t value) {
    WriteRam(address, value);
}

} // namespace Games::SMBLL
