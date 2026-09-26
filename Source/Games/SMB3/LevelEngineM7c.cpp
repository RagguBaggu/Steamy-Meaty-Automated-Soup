// The remaining sprites (M7 unit c), $289471-$28D5EC: register-level
// LevelEngine members, one per listing routine (see LevelEngine.h).
//
// The inline (non-macro) routines of bank $28 between the vine head and the
// Bob-omb's explosion: the unused card items ($21-$23), the overworld pipe
// level controller's init ($25) and the shared CODE_28B470 RTL that ~90
// init/stepped-on slots point at, the hopping Cheep-Cheeps ($42/$43), the
// Hot Foot inits ($30/$45), the cloud and wood platforms' inits and mains
// ($24/$26-$28/$2C/$38, $3A's aliases), the Spike/Ptooie/Blowing Piranha
// Plant spike ball ($29/$2A/$46), the Kuribo's shoe's CODE_28BFB2, the
// Nippers ($33/$39), the Boss Bass/following Cheep-Cheep init ($2D/$3B),
// the upside-down Buzzy Beetle and Spiny ($68/$69) and the Bob-omb ($50/$55)
// with its explosion's stars.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (bank $28 sits at its labels' names in
// this range). None of these routines ends `PLA / PLA / RTS`, and none of
// the routines they call does either.

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_21BC98 = 0x21BC98;  // the hopping Cheep-Cheeps' X speed per hop spot
constexpr uint32_t kDATA_21BC9E = 0x21BC9E;  // and Y speed
constexpr uint32_t kDATA_21BCA4 = 0x21BCA4;  // and the height ($68 + $074D) a hop lands at
constexpr uint32_t kDATA_21BCAA = 0x21BCAA;  // per slot: the Wandering Hot Foot's $68, the Ptooie's turn phase
constexpr uint32_t kDATA_21BD27 = 0x21BD27;  // the Spike's/Ptooie's YXPPCCCT per player side ($25)
constexpr uint32_t kDATA_21BD29 = 0x21BD29;  // and X speed
constexpr uint32_t kDATA_21BD76 = 0x21BD76;  // the spike ball's Y acceleration ramp
constexpr uint32_t kDATA_21BF39 = 0x21BF39;  // the following Cheep-Cheep's X offset from the player, low
constexpr uint32_t kDATA_21BF3B = 0x21BF3B;  // and high
constexpr uint32_t kDATA_21C0DA = 0x21C0DA;  // the upside-down Buzzy/Spiny's X speed toward the player
constexpr uint32_t kDATA_21C0E6 = 0x21C0E6;  // the wind-up Bob-omb's X speed toward the player
constexpr uint32_t kDATA_21C0E8 = 0x21C0E8;  // the Bob-omb's
constexpr uint32_t kDATA_21C0F2 = 0x21C0F2;  // the explosion stars' X step per star (x2 sets of 6)
constexpr uint32_t kDATA_21C0FE = 0x21C0FE;  // and Y step
// Bank $28.
constexpr uint32_t kDATA_288438 = 0x288438;  // the sprite ID a sprite becomes when it falls (3 bytes per ID)
constexpr uint32_t kDATA_28D4A8 = 0x28D4A8;  // the Bob-omb's three states (dw)

// The Bob-omb explosion's star: two 8x8 tiles stacked, the palette cycling
// through the four of OBJ row 0's priority-2 set.
constexpr uint8_t kExplosionStarTopTile = 0x7E;      // +1 for the bottom half
constexpr uint8_t kExplosionStarPropBase = 0x20;     // priority 2; palette ORed in as bits 1-2

} // namespace

// SMB3_NorSpr021_UnusedMushroomCardItem_Status02_Main ($289471; line 73335),
// every unused card item's: fall and land, flash, draw, touch.
void LevelEngine::SMB3_NorSpr021_UnusedMushroomCardItem_Status02_Main() {
    CODE_28949B();
    Lda(0x0565);
    Ora(0x04);
    Sta(0x0769 + x);
    CODE_279BC4();
    CODE_279EDE();
    CODE_27A317();
}

// SMB3_NorSpr022_UnusedFlowerCardItem_Status02_Main ($289471; line 73337).
void LevelEngine::SMB3_NorSpr022_UnusedFlowerCardItem_Status02_Main() {
    SMB3_NorSpr021_UnusedMushroomCardItem_Status02_Main();
}

// SMB3_NorSpr023_UnusedStarCardItem_Status02 ($289471; line 73338).
void LevelEngine::SMB3_NorSpr023_UnusedStarCardItem_Status02() {
    SMB3_NorSpr021_UnusedMushroomCardItem_Status02_Main();
}

// SMB3_NorSpr023_UnusedStarCardItem_Status02_Main ($289471; line 73339).
void LevelEngine::SMB3_NorSpr023_UnusedStarCardItem_Status02_Main() {
    SMB3_NorSpr021_UnusedMushroomCardItem_Status02_Main();
}

// CODE_289489 ($289489; line 73352): a card item collected -- the slot
// freed and the card (ID - $20) given through CODE_20F58A.
void LevelEngine::CODE_289489() {
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Sec();
    Sbc(Def::SpriteID_NorSpr020_UnusedSprite);
    CODE_20F58A();
    Ldx(0x9B);
}

// CODE_28949B ($28949B; line 73364): gravity, then the card item's
// responses to the level: a ceiling stops it, a wall bounces it, the floor
// lands it.
void LevelEngine::CODE_28949B() {
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x08);
    if (Z()) goto CODE_2894A7;
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_2894A7:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) { CODE_2894B5(); return; }
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (Z()) { CODE_2894B5(); return; }
    CODE_279906();
    CODE_2894B5();
}

// SMB3_NorSpr025_OverworldPipeLevelController_Status01_Main ($28B45D; line
// 74362): the controller's init -- its Y as a tile row (Y / 16), and one
// more in the map's don't-destroy count; then CODE_28B470's RTL.
void LevelEngine::SMB3_NorSpr025_OverworldPipeLevelController_Status01_Main() {
    LsrM(Ram::Level_NorSpr_YPosHi + x);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Ror();
    Lsr();
    Lsr();
    Lsr();
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(Ram::Overworld_DontDestroyEnteredSpriteFlag);
    Ina();
    Sta(Ram::Overworld_DontDestroyEnteredSpriteFlag);
}

// CODE_28B470 ($28B470; line 74485) is a bare RTL, and every init and
// stepped-on slot below points at it (the pipe controller's init falls
// into it).

// SMB3_NorSpr025_OverworldPipeLevelController_SteppedOnRt_Main ($28B470; line 74374): RTL.
void LevelEngine::SMB3_NorSpr025_OverworldPipeLevelController_SteppedOnRt_Main() {}

// SMB3_NorSpr026_RightFlyingWoodPlatform_SteppedOnRt_Main ($28B470; line 74375): RTL.
void LevelEngine::SMB3_NorSpr026_RightFlyingWoodPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr027_FizedHorizontalMovementWoodPlatform_SteppedOnRt_Main ($28B470; line 74376): RTL.
void LevelEngine::SMB3_NorSpr027_FizedHorizontalMovementWoodPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_SteppedOnRt_Main ($28B470; line 74377): RTL.
void LevelEngine::SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr029_Spike_SteppedOnRt_Main ($28B470; line 74378): RTL.
void LevelEngine::SMB3_NorSpr029_Spike_SteppedOnRt_Main() {}

// SMB3_NorSpr02B_KuribosShoe_Status01_Main ($28B470; line 74379): RTL.
void LevelEngine::SMB3_NorSpr02B_KuribosShoe_Status01_Main() {}

// SMB3_NorSpr02D_BossBass_SteppedOnRt_Main ($28B470; line 74380): RTL.
void LevelEngine::SMB3_NorSpr02D_BossBass_SteppedOnRt_Main() {}

// SMB3_NorSpr02E_ElevatorPlatform_SteppedOnRt_Main ($28B470; line 74381): RTL.
void LevelEngine::SMB3_NorSpr02E_ElevatorPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr02F_Boo_Status01_Main ($28B470; line 74382): RTL.
void LevelEngine::SMB3_NorSpr02F_Boo_Status01_Main() {}

// SMB3_NorSpr033_NipperPlant_Status01_Main ($28B470; line 74383): RTL.
void LevelEngine::SMB3_NorSpr033_NipperPlant_Status01_Main() {}

// SMB3_NorSpr038_FizedVerticalMovementWoodPlatform_SteppedOnRt_Main ($28B470; line 74389): RTL.
void LevelEngine::SMB3_NorSpr038_FizedVerticalMovementWoodPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr03A_LineGuidedDonutPlatform_SteppedOnRt_Main ($28B470; line 74390): RTL.
void LevelEngine::SMB3_NorSpr03A_LineGuidedDonutPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr03D_FireBreathingNipper_Status01_Main ($28B470; line 74392): RTL.
void LevelEngine::SMB3_NorSpr03D_FireBreathingNipper_Status01_Main() {}

// SMB3_NorSpr03E_BuoyantPlatform_SteppedOnRt_Main ($28B470; line 74393): RTL.
void LevelEngine::SMB3_NorSpr03E_BuoyantPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr040_BusterBeetle_SteppedOnRt_Main ($28B470; line 74394): RTL.
void LevelEngine::SMB3_NorSpr040_BusterBeetle_SteppedOnRt_Main() {}

// SMB3_NorSpr047_GiantBlockHandler_Status01_Main ($28B470; line 74397): RTL.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_Status01_Main() {}

// SMB3_NorSpr047_GiantBlockHandler_SteppedOnRt_Main ($28B470; line 74398): RTL.
void LevelEngine::SMB3_NorSpr047_GiantBlockHandler_SteppedOnRt_Main() {}

// SMB3_NorSpr048_MiniBossBass_Status01_Main ($28B470; line 74399): RTL.
void LevelEngine::SMB3_NorSpr048_MiniBossBass_Status01_Main() {}

// SMB3_NorSpr048_MiniBossBass_SteppedOnRt_Main ($28B470; line 74400): RTL.
void LevelEngine::SMB3_NorSpr048_MiniBossBass_SteppedOnRt_Main() {}

// SMB3_NorSpr049_BGCloud_Status01_Main ($28B470; line 74401): RTL.
void LevelEngine::SMB3_NorSpr049_BGCloud_Status01_Main() {}

// SMB3_NorSpr049_BGCloud_SteppedOnRt_Main ($28B470; line 74402): RTL.
void LevelEngine::SMB3_NorSpr049_BGCloud_SteppedOnRt_Main() {}

// SMB3_NorSpr04A_GoalSphere_Status01_Main ($28B470; line 74403): RTL.
void LevelEngine::SMB3_NorSpr04A_GoalSphere_Status01_Main() {}

// SMB3_NorSpr04A_GoalSphere_SteppedOnRt_Main ($28B470; line 74404): RTL.
void LevelEngine::SMB3_NorSpr04A_GoalSphere_SteppedOnRt_Main() {}

// SMB3_NorSpr04C_FlyingBoomBoom_SteppedOnRt_Main ($28B470; line 74406): RTL.
void LevelEngine::SMB3_NorSpr04C_FlyingBoomBoom_SteppedOnRt_Main() {}

// SMB3_NorSpr04D_UnusedSprite_Status01_Main ($28B470; line 74407): RTL.
void LevelEngine::SMB3_NorSpr04D_UnusedSprite_Status01_Main() {}

// SMB3_NorSpr04D_UnusedSprite_Status02_Main ($28B470; line 74408): RTL.
void LevelEngine::SMB3_NorSpr04D_UnusedSprite_Status02_Main() {}

// SMB3_NorSpr04D_UnusedSprite_SteppedOnRt_Main ($28B470; line 74409): RTL.
void LevelEngine::SMB3_NorSpr04D_UnusedSprite_SteppedOnRt_Main() {}

// SMB3_NorSpr04E_UnusedSprite_Status01_Main ($28B470; line 74410): RTL.
void LevelEngine::SMB3_NorSpr04E_UnusedSprite_Status01_Main() {}

// SMB3_NorSpr04E_UnusedSprite_Status02_Main ($28B470; line 74411): RTL.
void LevelEngine::SMB3_NorSpr04E_UnusedSprite_Status02_Main() {}

// SMB3_NorSpr04E_UnusedSprite_SteppedOnRt_Main ($28B470; line 74412): RTL.
void LevelEngine::SMB3_NorSpr04E_UnusedSprite_SteppedOnRt_Main() {}

// SMB3_NorSpr04F_FreeChainChomp_Status01_Main ($28B470; line 74413): RTL.
void LevelEngine::SMB3_NorSpr04F_FreeChainChomp_Status01_Main() {}

// SMB3_NorSpr04F_FreeChainChomp_SteppedOnRt_Main ($28B470; line 74414): RTL.
void LevelEngine::SMB3_NorSpr04F_FreeChainChomp_SteppedOnRt_Main() {}

// SMB3_NorSpr050_BobOmb_SteppedOnRt_Main ($28B470; line 74415): RTL.
void LevelEngine::SMB3_NorSpr050_BobOmb_SteppedOnRt_Main() {}

// SMB3_NorSpr051_DoubleCounterclockwiseRotoDisc_SteppedOnRt_Main ($28B470; line 74416): RTL.
void LevelEngine::SMB3_NorSpr051_DoubleCounterclockwiseRotoDisc_SteppedOnRt_Main() {}

// SMB3_NorSpr053_UpsideDownPodoboo_SteppedOnRt_Main ($28B470; line 74418): RTL.
void LevelEngine::SMB3_NorSpr053_UpsideDownPodoboo_SteppedOnRt_Main() {}

// SMB3_NorSpr054_DonutBlock_Status01_Main ($28B470; line 74419): RTL.
void LevelEngine::SMB3_NorSpr054_DonutBlock_Status01_Main() {}

// SMB3_NorSpr054_DonutBlock_SteppedOnRt_Main ($28B470; line 74420): RTL.
void LevelEngine::SMB3_NorSpr054_DonutBlock_SteppedOnRt_Main() {}

// SMB3_NorSpr055_WindupBobOmb_SteppedOnRt_Main ($28B470; line 74421): RTL.
void LevelEngine::SMB3_NorSpr055_WindupBobOmb_SteppedOnRt_Main() {}

// SMB3_NorSpr056_LeftFacingSidewaysPiranhaPlant_SteppedOnRt_Main ($28B470; line 74422): RTL.
void LevelEngine::SMB3_NorSpr056_LeftFacingSidewaysPiranhaPlant_SteppedOnRt_Main() {}

// SMB3_NorSpr057_RightFacingSidewaysPiranhaPlant_SteppedOnRt_Main ($28B470; line 74423): RTL.
void LevelEngine::SMB3_NorSpr057_RightFacingSidewaysPiranhaPlant_SteppedOnRt_Main() {}

// SMB3_NorSpr058_FireChomp_SteppedOnRt_Main ($28B470; line 74424): RTL.
void LevelEngine::SMB3_NorSpr058_FireChomp_SteppedOnRt_Main() {}

// SMB3_NorSpr059_FireSnake_SteppedOnRt_Main ($28B470; line 74425): RTL.
void LevelEngine::SMB3_NorSpr059_FireSnake_SteppedOnRt_Main() {}

// SMB3_NorSpr05C_ThrowBlock_Status01_Main ($28B470; line 74428): RTL.
void LevelEngine::SMB3_NorSpr05C_ThrowBlock_Status01_Main() {}

// SMB3_NorSpr05C_ThrowBlock_SteppedOnRt_Main ($28B470; line 74429): RTL.
void LevelEngine::SMB3_NorSpr05C_ThrowBlock_SteppedOnRt_Main() {}

// SMB3_NorSpr05D_Whirlwind_SteppedOnRt_Main ($28B470; line 74430): RTL.
void LevelEngine::SMB3_NorSpr05D_Whirlwind_SteppedOnRt_Main() {}

// SMB3_NorSpr05E_DoubleHorizontalCrossingRotoDisc_SteppedOnRt_Main ($28B470; line 74431): RTL.
void LevelEngine::SMB3_NorSpr05E_DoubleHorizontalCrossingRotoDisc_SteppedOnRt_Main() {}

// SMB3_NorSpr05F_DoubleVerticalCrossingRotoDisc_SteppedOnRt_Main ($28B470; line 74432): RTL.
void LevelEngine::SMB3_NorSpr05F_DoubleVerticalCrossingRotoDisc_SteppedOnRt_Main() {}

// SMB3_NorSpr060_DoubleClockwiseRotoDisc_SteppedOnRt_Main ($28B470; line 74433): RTL.
void LevelEngine::SMB3_NorSpr060_DoubleClockwiseRotoDisc_SteppedOnRt_Main() {}

// SMB3_NorSpr061_FollowingBlooperNanny_SteppedOnRt_Main ($28B470; line 74434): RTL.
void LevelEngine::SMB3_NorSpr061_FollowingBlooperNanny_SteppedOnRt_Main() {}

// SMB3_NorSpr062_Blooper_Status01_Main ($28B470; line 74435): RTL.
void LevelEngine::SMB3_NorSpr062_Blooper_Status01_Main() {}

// SMB3_NorSpr062_Blooper_SteppedOnRt_Main ($28B470; line 74436): RTL.
void LevelEngine::SMB3_NorSpr062_Blooper_SteppedOnRt_Main() {}

// SMB3_NorSpr063_BigBertha_SteppedOnRt_Main ($28B470; line 74437): RTL.
void LevelEngine::SMB3_NorSpr063_BigBertha_SteppedOnRt_Main() {}

// SMB3_NorSpr064_WaterHoppingRedCheepCheep_SteppedOnRt_Main ($28B470; line 74438): RTL.
void LevelEngine::SMB3_NorSpr064_WaterHoppingRedCheepCheep_SteppedOnRt_Main() {}

// SMB3_NorSpr065_UpwardsAirCurrent_Status01_Main ($28B470; line 74439): RTL.
void LevelEngine::SMB3_NorSpr065_UpwardsAirCurrent_Status01_Main() {}

// SMB3_NorSpr065_UpwardsAirCurrent_SteppedOnRt_Main ($28B470; line 74440): RTL.
void LevelEngine::SMB3_NorSpr065_UpwardsAirCurrent_SteppedOnRt_Main() {}

// SMB3_NorSpr066_DownwardsAirCurrent_Status01_Main ($28B470; line 74441): RTL.
void LevelEngine::SMB3_NorSpr066_DownwardsAirCurrent_Status01_Main() {}

// SMB3_NorSpr066_DownwardsAirCurrent_SteppedOnRt_Main ($28B470; line 74442): RTL.
void LevelEngine::SMB3_NorSpr066_DownwardsAirCurrent_SteppedOnRt_Main() {}

// SMB3_NorSpr067_LavaLotus_SteppedOnRt_Main ($28B470; line 74443): RTL.
void LevelEngine::SMB3_NorSpr067_LavaLotus_SteppedOnRt_Main() {}

// SMB3_NorSpr06A_LaunchingBlooperNanny_SteppedOnRt_Main ($28B470; line 74444): RTL.
void LevelEngine::SMB3_NorSpr06A_LaunchingBlooperNanny_SteppedOnRt_Main() {}

// SMB3_NorSpr06B_JumpingFakeBrick_Status01_Main ($28B470; line 74445): RTL.
void LevelEngine::SMB3_NorSpr06B_JumpingFakeBrick_Status01_Main() {}

// SMB3_NorSpr06B_JumpingFakeBrick_SteppedOnRt_Main ($28B470; line 74446): RTL.
void LevelEngine::SMB3_NorSpr06B_JumpingFakeBrick_SteppedOnRt_Main() {}

// SMB3_NorSpr090_WeightedPeaPlatform_SteppedOnRt_Main ($28B470; line 74447): RTL.
void LevelEngine::SMB3_NorSpr090_WeightedPeaPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr091_AutoRotatingPeaPlatform_SteppedOnRt_Main ($28B470; line 74448): RTL.
void LevelEngine::SMB3_NorSpr091_AutoRotatingPeaPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr092_ClockwiseRotatingPeaPlatform_SteppedOnRt_Main ($28B470; line 74449): RTL.
void LevelEngine::SMB3_NorSpr092_ClockwiseRotatingPeaPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr093_CounterclockwiseRotatingPeaPlatform_SteppedOnRt_Main ($28B470; line 74450): RTL.
void LevelEngine::SMB3_NorSpr093_CounterclockwiseRotatingPeaPlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr094_GiantQuestionMarkBlockWithThree1ups_SteppedOnRt_Main ($28B470; line 74451): RTL.
void LevelEngine::SMB3_NorSpr094_GiantQuestionMarkBlockWithThree1ups_SteppedOnRt_Main() {}

// SMB3_NorSpr095_GiantQuestionMarkBlockWithMushroom_SteppedOnRt_Main ($28B470; line 74452): RTL.
void LevelEngine::SMB3_NorSpr095_GiantQuestionMarkBlockWithMushroom_SteppedOnRt_Main() {}

// SMB3_NorSpr096_GiantQuestionMarkBlockWithFireFlower_SteppedOnRt_Main ($28B470; line 74453): RTL.
void LevelEngine::SMB3_NorSpr096_GiantQuestionMarkBlockWithFireFlower_SteppedOnRt_Main() {}

// SMB3_NorSpr097_GiantQuestionMarkBlockWithRaccoonLeaf_SteppedOnRt_Main ($28B470; line 74454): RTL.
void LevelEngine::SMB3_NorSpr097_GiantQuestionMarkBlockWithRaccoonLeaf_SteppedOnRt_Main() {}

// SMB3_NorSpr098_GiantQuestionMarkBlockWithTanookiSuit_SteppedOnRt_Main ($28B470; line 74455): RTL.
void LevelEngine::SMB3_NorSpr098_GiantQuestionMarkBlockWithTanookiSuit_SteppedOnRt_Main() {}

// SMB3_NorSpr099_GiantQuestionMarkBlockWithFrogSuit_SteppedOnRt_Main ($28B470; line 74456): RTL.
void LevelEngine::SMB3_NorSpr099_GiantQuestionMarkBlockWithFrogSuit_SteppedOnRt_Main() {}

// SMB3_NorSpr09A_GiantQuestionMarkBlockWithHammerSuit_SteppedOnRt_Main ($28B470; line 74457): RTL.
void LevelEngine::SMB3_NorSpr09A_GiantQuestionMarkBlockWithHammerSuit_SteppedOnRt_Main() {}

// SMB3_NorSpr09B_UnusedSprite_Status01_Main ($28B470; line 74458): RTL.
void LevelEngine::SMB3_NorSpr09B_UnusedSprite_Status01_Main() {}

// SMB3_NorSpr09B_UnusedSprite_Status02_Main ($28B470; line 74459): RTL.
void LevelEngine::SMB3_NorSpr09B_UnusedSprite_Status02_Main() {}

// SMB3_NorSpr09B_UnusedSprite_SteppedOnRt_Main ($28B470; line 74460): RTL.
void LevelEngine::SMB3_NorSpr09B_UnusedSprite_SteppedOnRt_Main() {}

// SMB3_NorSpr09C_UnusedSprite_Status01_Main ($28B470; line 74461): RTL.
void LevelEngine::SMB3_NorSpr09C_UnusedSprite_Status01_Main() {}

// SMB3_NorSpr09C_UnusedSprite_Status02_Main ($28B470; line 74462): RTL.
void LevelEngine::SMB3_NorSpr09C_UnusedSprite_Status02_Main() {}

// SMB3_NorSpr09C_UnusedSprite_SteppedOnRt_Main ($28B470; line 74463): RTL.
void LevelEngine::SMB3_NorSpr09C_UnusedSprite_SteppedOnRt_Main() {}

// SMB3_NorSpr09D_UpwardFacingFireJet_SteppedOnRt_Main ($28B470; line 74464): RTL.
void LevelEngine::SMB3_NorSpr09D_UpwardFacingFireJet_SteppedOnRt_Main() {}

// SMB3_NorSpr09F_Parabuzzy_SteppedOnRt_Main ($28B470; line 74466): RTL.
void LevelEngine::SMB3_NorSpr09F_Parabuzzy_SteppedOnRt_Main() {}

// SMB3_NorSpr0A1_UpsideDownRedClassicPiranhaPlant_SteppedOnRt_Main ($28B470; line 74468): RTL.
void LevelEngine::SMB3_NorSpr0A1_UpsideDownRedClassicPiranhaPlant_SteppedOnRt_Main() {}

// SMB3_NorSpr0A2_RedClassicPiranhaPlant_SteppedOnRt_Main ($28B470; line 74469): RTL.
void LevelEngine::SMB3_NorSpr0A2_RedClassicPiranhaPlant_SteppedOnRt_Main() {}

// SMB3_NorSpr0A5_UpsideDownRedVenusFireTrap_SteppedOnRt_Main ($28B470; line 74472): RTL.
void LevelEngine::SMB3_NorSpr0A5_UpsideDownRedVenusFireTrap_SteppedOnRt_Main() {}

// SMB3_NorSpr0A7_UpsideDownRedVenusFireTrap_SteppedOnRt_Main ($28B470; line 74474): RTL.
void LevelEngine::SMB3_NorSpr0A7_UpsideDownRedVenusFireTrap_SteppedOnRt_Main() {}

// SMB3_NorSpr0A8_StaticOutlinePlatform_Status01_Main ($28B470; line 74475): RTL.
void LevelEngine::SMB3_NorSpr0A8_StaticOutlinePlatform_Status01_Main() {}

// SMB3_NorSpr0A8_StaticOutlinePlatform_SteppedOnRt_Main ($28B470; line 74476): RTL.
void LevelEngine::SMB3_NorSpr0A8_StaticOutlinePlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr0A9_SwitchableOutlinePlatform_Status01_Main ($28B470; line 74477): RTL.
void LevelEngine::SMB3_NorSpr0A9_SwitchableOutlinePlatform_Status01_Main() {}

// SMB3_NorSpr0A9_SwitchableOutlinePlatform_SteppedOnRt_Main ($28B470; line 74478): RTL.
void LevelEngine::SMB3_NorSpr0A9_SwitchableOutlinePlatform_SteppedOnRt_Main() {}

// SMB3_NorSpr0AB_UnusedSprite_SteppedOnRt_Main ($28B470; line 74480): RTL.
void LevelEngine::SMB3_NorSpr0AB_UnusedSprite_SteppedOnRt_Main() {}

// SMB3_NorSpr0AC_LeftwardFacingFireJet_SteppedOnRt_Main ($28B470; line 74481): RTL.
void LevelEngine::SMB3_NorSpr0AC_LeftwardFacingFireJet_SteppedOnRt_Main() {}

// SMB3_NorSpr0AD_RockyWrench_SteppedOnRt_Main ($28B470; line 74482): RTL.
void LevelEngine::SMB3_NorSpr0AD_RockyWrench_SteppedOnRt_Main() {}

// SMB3_NorSpr0AE_MetalLugnut_SteppedOnRt_Main ($28B470; line 74483): RTL.
void LevelEngine::SMB3_NorSpr0AE_MetalLugnut_SteppedOnRt_Main() {}

// SMB3_NorSpr0AF_AngrySun_SteppedOnRt_Main ($28B470; line 74484): RTL.
void LevelEngine::SMB3_NorSpr0AF_AngrySun_SteppedOnRt_Main() {}

// SMB3_NorSpr043_2SpotHoppingRedCheepCheep_Status01_Main ($28B4D2; line
// 74495): the two-spot Cheep-Cheep starts at hop spot 4.
void LevelEngine::SMB3_NorSpr043_2SpotHoppingRedCheepCheep_Status01_Main() {
    LdaImm(0x04);
    Sta(0x4D + x);
    CODE_28B4D6();
}

// SMB3_NorSpr042_3SpotHoppingRedCheepCheep_Status01_Main ($28B4D6; line 74500).
void LevelEngine::SMB3_NorSpr042_3SpotHoppingRedCheepCheep_Status01_Main() {
    CODE_28B4D6();
}

// CODE_28B4D6 ($28B4D6; line 74501): a hopping Cheep-Cheep's wait before its
// next hop ($40 frames) and its facing ($10 in YXPPCCCT).
void LevelEngine::CODE_28B4D6() {
    LdaImm(0x40);
    Sta(0x0518 + x);
    Lsr();
    Lsr();
    Sta(0x0679 + x);
}

// SMB3_NorSpr042_3SpotHoppingRedCheepCheep_Status02_Main ($28B4E1; line
// 74512): the three-spot Cheep-Cheep -- wait, then hop to the next spot
// down the list (3, 2, 1, 0, 3 ...).
void LevelEngine::SMB3_NorSpr042_3SpotHoppingRedCheepCheep_Status02_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_28B4E8;
    CODE_28B597();  // BRL
    return;
CODE_28B4E8:
    Lda(0x0518 + x);
    if (Z()) { CODE_28B51A(); return; }
    Lsr();
    if (Z()) goto CODE_28B4F3;
    CODE_28B593();  // JMP
    return;
CODE_28B4F3:
    Ldy(0x4D + x);
    Dey();
    if (!N()) { CODE_28B4FA(); return; }
    LdyImm(0x03);
    CODE_28B4FA();
}

// CODE_28B4FA ($28B4FA; line 74530): start the hop to spot Y -- its X and Y
// speeds, except a two-spot Cheep-Cheep over Layer 3 water ($02BF = 1),
// which always jumps at $B0.
void LevelEngine::CODE_28B4FA() {
    Sty(0x4D + x);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr043_2SpotHoppingRedCheepCheep);
    if (!Z()) goto CODE_28B510;
    Lda(Ram::Level_Layer3BGFromHeader);
    Cmp(0x01);
    if (!Z()) goto CODE_28B510;
    LdaImm(0xB0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    goto CODE_28B515;
CODE_28B510:
    Lda(kDATA_21BC9E + y);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28B515:
    Lda(kDATA_21BC98 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_28B51A();
}

// CODE_28B51A ($28B51A; line 74548): the hop -- move, touch the player,
// the water check with a Y speed two higher, the facing, and the landing
// (snapped to the tile, with a wall pushing it back a tile) at the spot's
// height.
void LevelEngine::CODE_28B51A() {
    CODE_27A7F0();
    CODE_27A7D9();
    CODE_279B70();
    Ldy(Ram::Level_NorSpr_YSpeed + x);
    Iny();
    Iny();
    Tya();
    Pha();
    LdyImm(0x00);
    CODE_27DEFA();
    if (!C()) goto CODE_28B538;
    CODE_278CF3();
CODE_28B538:
    Pla();
    Sta(Ram::Level_NorSpr_YSpeed + x);
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    And(0x40);
    Eor(0x40);
    Sta(0x0679 + x);
    Ldy(0x4D + x);
    Lda(0x68 + x);
    Clc();
    AdcM(0x074D);
    CmpM(kDATA_21BCA4 + y);
    if (N()) goto CODE_28B587;
    Ldy(Ram::Level_NorSpr_YSpeed + x);
    if (N()) goto CODE_28B587;
    LdyImm(0x01);
    CODE_27DEFA();
    if (C()) goto CODE_28B575;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    And(0x08);
    if (Z()) goto CODE_28B575;
    Lda(Ram::Level_NorSpr_XPosLo + x);
    And(0xF0);
    Clc();
    Adc(0x10);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    goto CODE_28B57B;
CODE_28B575:
    Lda(Ram::Level_NorSpr_XPosLo + x);
    And(0xF0);
    Sta(Ram::Level_NorSpr_XPosLo + x);
CODE_28B57B:
    Lda(Ram::Level_NorSpr_YPosLo + x);
    And(0xF0);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    CODE_28B4D6();
    LdaImm(0x00);
CODE_28B587:
    Sta(0x68 + x);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Lsr();
    And(0x01);
    Sta(0x0669 + x);
    CODE_28B593();
}

// CODE_28B593 ($28B593; line 74611): the Cheep-Cheep against the player,
// then CODE_28B597.
void LevelEngine::CODE_28B593() {
    CODE_279BC4();
    CODE_28B597();
}

// CODE_28B597 ($28B597; line 74613): the offscreen check and the draw.
void LevelEngine::CODE_28B597() {
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279EBC();
}

// SMB3_NorSpr043_2SpotHoppingRedCheepCheep_Status02_Main ($28B5A0; line
// 74619): the two-spot Cheep-Cheep -- the same hop between spots 4 and 5.
void LevelEngine::SMB3_NorSpr043_2SpotHoppingRedCheepCheep_Status02_Main() {
    Lda(0x9C);
    if (!Z()) { CODE_28B597(); return; }
    Lda(0x0518 + x);
    if (!Z()) goto CODE_28B5AC;
    CODE_28B51A();  // JMP
    return;
CODE_28B5AC:
    Lsr();
    if (!Z()) { CODE_28B593(); return; }
    Lda(0x4D + x);
    Eor(0x01);
    Tay();
    // A spot of $80+ would run the Wandering Hot Foot's init (never, in
    // retail: the spot is 4 or 5).
    if (N()) { CODE_28B5B9(); return; }
    CODE_28B4FA();  // JMP
}

// SMB3_NorSpr045_WanderingHotFoot_Status01_Main ($28B5B9; line 74636).
void LevelEngine::SMB3_NorSpr045_WanderingHotFoot_Status01_Main() {
    CODE_28B5B9();
}

// CODE_28B5B9 ($28B5B9; line 74637): the wandering Hot Foot's $68 from its
// slot, then the following Hot Foot's init.
void LevelEngine::CODE_28B5B9() {
    Lda(kDATA_21BCAA + x);
    Sta(0x68 + x);
    SMB3_NorSpr030_FollowingHotFoot_Status01_Main();
}

// SMB3_NorSpr030_FollowingHotFoot_Status01_Main ($28B5BE; line 74641): a
// Hot Foot's init -- four pixels right.
void LevelEngine::SMB3_NorSpr030_FollowingHotFoot_Status01_Main() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Ora(0x04);
    Sta(Ram::Level_NorSpr_XPosLo + x);
}

// CODE_28B6BC ($28B6BC; line 74653): a Hot Foot's $68 counts up to $14
// while the player faces away from it, and back to 0 when he faces it.
void LevelEngine::CODE_28B6BC() {
    Ldy(0x68 + x);
    CODE_27A7AE();
    EorM(0xBD);
    Asl();
    if (!N()) goto CODE_28B6C9;
    LdyImm(0x00);
CODE_28B6C9:
    Cpy(0x14);
    if (C()) return;
    Iny();
    Sty(0x68 + x);
}

// CODE_28B73A ($28B73A; line 74674): against the player, the offscreen
// check and the draw.
void LevelEngine::CODE_28B73A() {
    CODE_279BC4();
    SMB3_CheckIfSpriteIsHorizontallyOffScreen_Main();
    CODE_279EBC();
}

// SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status01_Main ($28B88D; line
// 74690): X speed -$0A, then CODE_28B88F.
void LevelEngine::SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status01_Main() {
    LdaImm(0xF6);
    CODE_28B88F();
}

// SMB3_NorSpr026_RightFlyingWoodPlatform_Status01_Main ($28B891; line
// 74696): CODE_28B891 (one pixel up).
void LevelEngine::SMB3_NorSpr026_RightFlyingWoodPlatform_Status01_Main() {
    CODE_28B891();
}

// SMB3_NorSpr027_FizedHorizontalMovementWoodPlatform_Status01 ($28B891; line 74697).
void LevelEngine::SMB3_NorSpr027_FizedHorizontalMovementWoodPlatform_Status01() {
    CODE_28B891();
}

// SMB3_NorSpr027_FizedHorizontalMovementWoodPlatform_Status01_Main ($28B891; line 74698).
void LevelEngine::SMB3_NorSpr027_FizedHorizontalMovementWoodPlatform_Status01_Main() {
    CODE_28B891();
}

// SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_Status01 ($28B891; line 74699).
void LevelEngine::SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_Status01() {
    CODE_28B891();
}

// SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_Status01_Main ($28B891; line 74700).
void LevelEngine::SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_Status01_Main() {
    CODE_28B891();
}

// SMB3_NorSpr02C_SlowLeftMovingCloudPlatform_Status01_Main ($28B89A; line
// 74711): X speed -$06, then CODE_28B88F.
void LevelEngine::SMB3_NorSpr02C_SlowLeftMovingCloudPlatform_Status01_Main() {
    LdaImm(0xFA);
    CODE_28B88F();  // BNE, always taken
}

// SMB3_NorSpr038_FizedVerticalMovementWoodPlatform_Status01_Main ($28B8A2;
// line 74723): $37's init (the same address).
void LevelEngine::SMB3_NorSpr038_FizedVerticalMovementWoodPlatform_Status01_Main() {
    SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status01_Main();
}

// SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status02 ($28B8A6; line 74729),
// both cloud platforms' main: the platform, then move left and touch the
// player.
void LevelEngine::SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status02() {
    CODE_28B960();
    Lda(0x9C);
    if (!Z()) { CODE_28B899(); return; }
    CODE_27A7F0();
    CODE_27A317();
}

// SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status02_Main ($28B8A6; line 74730).
void LevelEngine::SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status02_Main() {
    SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status02();
}

// SMB3_NorSpr02C_SlowLeftMovingCloudPlatform_Status02 ($28B8A6; line 74731).
void LevelEngine::SMB3_NorSpr02C_SlowLeftMovingCloudPlatform_Status02() {
    SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status02();
}

// SMB3_NorSpr02C_SlowLeftMovingCloudPlatform_Status02_Main ($28B8A6; line 74732).
void LevelEngine::SMB3_NorSpr02C_SlowLeftMovingCloudPlatform_Status02_Main() {
    SMB3_NorSpr024_FastLeftMovingCloudPlatform_Status02();
}

// CODE_28B8B7 ($28B8B7; line 74743): on odd frames of $0B, with the player
// not rising, put him on the platform (CODE_28B8C0).
void LevelEngine::CODE_28B8B7() {
    Lda(0x0B);
    Lsr();
    if (!C()) { CODE_28B8E1(); return; }
    Lda(0x9D);
    if (N()) { CODE_28B8E1(); return; }
    CODE_28B8C0();
}

// CODE_28B8E1 ($28B8E1; line 74769): RTL.
void LevelEngine::CODE_28B8E1() {}

// SMB3_NorSpr026_RightFlyingWoodPlatform_Status02_Main ($28B8E2; line
// 74775): the platform flies right once stood on, speeding up to $10 on
// every other $0565 frame.
void LevelEngine::SMB3_NorSpr026_RightFlyingWoodPlatform_Status02_Main() {
    CODE_28B960();
    Lda(0x9C);
    if (!Z()) return;
    CODE_27A7F0();
    CODE_28C8C5();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    if (!Z()) goto CODE_28B8F8;
    if (C()) goto CODE_28B902;  // CODE_28C8C5's carry: stood on
    return;
CODE_28B8F8:
    Cmp(0x10);
    if (Z()) return;
    Lda(0x0565);
    Lsr();
    if (C()) return;
CODE_28B902:
    IncM(Ram::Level_NorSpr_XSpeed + x);
}

// CODE_28B91F ($28B91F; line 74813): CODE_28B905's tail -- land on a floor.
void LevelEngine::CODE_28B91F() {
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    CODE_278B67();
}

// SMB3_NorSpr027_FizedHorizontalMovementWoodPlatform_Status02_Main ($28B92A;
// line 74824): $37's main (the same address).
void LevelEngine::SMB3_NorSpr027_FizedHorizontalMovementWoodPlatform_Status02_Main() {
    SMB3_NorSpr037_FizedHorizontalMovementWoodPlatform_Status02_Main();
}

// SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_Status02_Main ($28B968;
// line 74863), $38's too: the horizontal platform's back-and-forth run
// through the X speed slot, applied to Y.
void LevelEngine::SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_Status02_Main() {
    Lda(0x9C);
    if (!Z()) { CODE_28B960(); return; }
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    CODE_28B93A();
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_27A7D9();
    LdaImm(0x00);
    Sta(0x074D);
    CODE_28C8C5();
}

// SMB3_NorSpr038_FizedVerticalMovementWoodPlatform_Status02_Main ($28B968; line 74865).
void LevelEngine::SMB3_NorSpr038_FizedVerticalMovementWoodPlatform_Status02_Main() {
    SMB3_NorSpr028_FizedVerticalMovementWoodPlatform_Status02_Main();
}

// SMB3_NorSpr03A_LineGuidedDonutPlatform_Status01_Main ($28BA11; line
// 74912): $44's init (the same address).
void LevelEngine::SMB3_NorSpr03A_LineGuidedDonutPlatform_Status01_Main() {
    SMB3_NorSpr044_FallingWoodPlatform_Status01_Main();
}

// SMB3_NorSpr03A_LineGuidedDonutPlatform_Status02_Main ($28BA1E; line
// 74927): $3C's main (the same address).
void LevelEngine::SMB3_NorSpr03A_LineGuidedDonutPlatform_Status02_Main() {
    SMB3_NorSpr03C_LineGuidedWoodPlatform_Status02_Main();
}

// SMB3_NorSpr029_Spike_Status01_Main ($28BAC6; line 75029).
void LevelEngine::SMB3_NorSpr029_Spike_Status01_Main() {
    CODE_28BAC6();
}

// CODE_28BAC6 ($28BAC6; line 75032): the Spike's (and Dry Bones', Ptooie's)
// init -- facing and X speed toward the player's side ($25).
void LevelEngine::CODE_28BAC6() {
    Ldy(0x0025);
    Lda(kDATA_21BD27 + y);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    Lda(kDATA_21BD29 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr046_BlowingPiranhaPlant_Status01_Main ($28BC51; line 75047):
// half a tile right, the spike ball $10 above.
void LevelEngine::SMB3_NorSpr046_BlowingPiranhaPlant_Status01_Main() {
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Ora(0x08);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    LdaImm(0x10);
    CODE_28BC61();  // BNE, always taken
}

// SMB3_NorSpr02A_Ptooie_Status01_Main ($28BC5B; line 75056): the walker's
// init, the spike ball $0C above.
void LevelEngine::SMB3_NorSpr02A_Ptooie_Status01_Main() {
    CODE_28BAC6();
    LdaImm(0x0C);
    CODE_28BC61();
}

// CODE_28BC61 ($28BC61; line 75060): the spike ball's Y offset.
void LevelEngine::CODE_28BC61() {
    Sta(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YOffsetOfSpikeBall + x);
}

// SMB3_NorSpr046_BlowingPiranhaPlant_Status02_Main ($28BC64; line 75067):
// the plant; killed (status 6) it drops the ball as an extended sprite.
void LevelEngine::SMB3_NorSpr046_BlowingPiranhaPlant_Status02_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_28BC69;
    return;
CODE_28BC69:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (Z()) goto CODE_28BC73;
    CODE_28BCFE();  // JMP
    return;
CODE_28BC73:
    LdaImm(0x08);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0x1F);
    Sta(0x0518 + x);
    CODE_28BC7D();
}

// CODE_28BC7D ($28BC7D; line 75084): the spike ball let go -- an extended
// spike ball where the ball is, falling with the ball's current Y speed.
void LevelEngine::CODE_28BC7D() {
    IncM(0x1CF6 + x);
    // The carry (no free slot) is not tested (retail).
    SMB3_FindFreeExtendedSpriteSlot_FixedPriority();
    LdaImm(Def::SpriteID_ExtSpr07_SpikeBall);
    Sta(Ram::Level_ExtSpr_SpriteID + y);
    Lda(Ram::Level_NorSpr_XPosLo + x);
    Sta(Ram::Level_ExtSpr_XPosLo + y);
    Lda(Ram::Level_NorSpr_XPosHi + x);
    Sta(Ram::Level_ExtSpr_XPosHi + y);
    Lda(Ram::Level_NorSpr_YPosLo + x);
    Sec();
    SbcM(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YOffsetOfSpikeBall + x);
    Sta(Ram::Level_ExtSpr_YPosLo + y);
    Lda(Ram::Level_NorSpr_YPosHi + x);
    Sbc(0x00);
    Sta(Ram::Level_ExtSpr_YPosHi + y);
    LdaImm(0x01);
    Sta(0x06C7 + y);
    Lsr();
    Sta(Ram::Level_ExtSpr_XSpeed + y);
    Lda(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YAccelerationIndexOfSpikeBall + x);
    And(0x7C);
    Lsr();
    Lsr();
    Tax();
    Lda(kDATA_21BD76 + x);
    SMB3_UnnecessaryInvertARt_Main();
    Asl();
    Asl();
    Asl();
    Asl();
    Sta(Ram::Level_ExtSpr_YSpeed + y);
    Ldx(0x9B);
    CODE_28BD4E();  // JMP
}

// SMB3_NorSpr02A_Ptooie_Status02_Main ($28BCC6; line 75120): the Ptooie --
// walk, turn now and then, blow the ball.
void LevelEngine::SMB3_NorSpr02A_Ptooie_Status02_Main() {
    Lda(0x9C);
    if (Z()) goto CODE_28BCCB;
    return;
CODE_28BCCB:
    Lda(Ram::Level_NorSpr_CurrentStatus + x);
    Cmp(0x06);
    if (!Z()) goto CODE_28BCDA;
    Lda(0x1CF6 + x);
    if (Z()) { CODE_28BC7D(); return; }
    CODE_28BD4E();  // JMP
    return;
CODE_28BCDA:
    CODE_28B905();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) { CODE_28BCFE(); return; }
    Lda(Ram::Global_FrameCounter);
    AdcM(kDATA_21BCAA + x);  // no CLC: the carry CODE_28B905 left (retail)
    And(0x9F);
    if (!Z()) goto CODE_28BCF4;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28BCF4:
    Lda(Ram::Global_FrameCounter);
    Asl();
    Asl();
    Asl();
    And(0x40);
    Sta(Ram::Level_NorSpr_YXPPCCCT + x);
    CODE_28BCFE();
}

// CODE_28BCFE ($28BCFE; line 75153): the spike ball's bob -- the
// acceleration index counts down every other $0565 frame and is rearmed at
// $BF or $5F (from $0565's sign); the mouth frame, and the ball's offset.
void LevelEngine::CODE_28BCFE() {
    Lda(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YAccelerationIndexOfSpikeBall + x);
    if (Z()) goto CODE_28BD0C;
    Lda(0x0565);
    Lsr();
    if (!C()) goto CODE_28BD0C;
    DecM(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YAccelerationIndexOfSpikeBall + x);
CODE_28BD0C:
    LdyImm(0x00);
    Lda(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YAccelerationIndexOfSpikeBall + x);
    Pha();
    And(0xC0);
    Lsr();
    Lsr();
    Sta(0x00);
    Pla();
    Asl();
    EorM(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YAccelerationIndexOfSpikeBall + x);
    AndM(0x00);
    if (Z()) goto CODE_28BD22;
    Iny();
CODE_28BD22:
    Tya();
    Sta(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_AnimationFrame + x);
    Lda(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YAccelerationIndexOfSpikeBall + x);
    And(0x3F);
    if (!Z()) goto CODE_28BD3A;
    LdyImm(0xBF);
    Lda(0x0565);
    if (!N()) goto CODE_28BD36;
    LdyImm(0x5F);
CODE_28BD36:
    Tya();
    Sta(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YAccelerationIndexOfSpikeBall + x);
CODE_28BD3A:
    Lda(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YAccelerationIndexOfSpikeBall + x);
    And(0x7C);
    Lsr();
    Lsr();
    Tay();
    Lda(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YOffsetOfSpikeBall + x);
    Clc();
    AdcM(kDATA_21BD76 + y);
    Sta(Ram::NorSprXXX_SpikeBlowingPiranhaPlant_YOffsetOfSpikeBall + x);
    CODE_27A317();
    CODE_28BD4E();
}

// CODE_28BD4E ($28BD4E; line 75198): against the player, then the draw
// (CODE_28BD52).
void LevelEngine::CODE_28BD4E() {
    CODE_279BC4();
    CODE_28BD52();
}

// CODE_28BFB2 ($28BFB2; line 75397): the Kuribo's shoe touched -- taken
// ($4D set: the contact sound, $0578 = $80 and the slot freed), or else
// bounced on from above on odd $0B frames (CODE_28CEA8), or the usual
// contact.
void LevelEngine::CODE_28BFB2() {
    Lda(0x4D + x);
    if (Z()) goto CODE_28BFC5;
    LdaImm(Def::Define_SMAS_Sound0060_Contact);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x80);
    Sta(0x0578);
    Asl();
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    return;
CODE_28BFC5:
    Lda(0x0689 + x);
    if (!Z()) goto CODE_28BFD4;
    Lda(0x0B);
    Lsr();
    if (C()) goto CODE_28BFD4;
    CODE_28CEA8();
    return;
CODE_28BFD4:
    CODE_279B74();
}

// SMB3_NorSpr039_HoppingNipperPlant_Status01_Main ($28C059; line 75491): set
// the hop-around flag.
void LevelEngine::SMB3_NorSpr039_HoppingNipperPlant_Status01_Main() {
    IncM(Ram::NorSprXXX_Nipper_HopAroundFlag + x);
}

// SMB3_NorSpr033_NipperPlant_Status02_Main ($28C05C; line 75498), $39's too.
void LevelEngine::SMB3_NorSpr033_NipperPlant_Status02_Main() {
    Lda(0x9C);
    if (Z()) { CODE_28C065(); return; }
    CODE_28B73A();
}

// SMB3_NorSpr039_HoppingNipperPlant_Status02_Main ($28C05C; line 75500).
void LevelEngine::SMB3_NorSpr039_HoppingNipperPlant_Status02_Main() {
    SMB3_NorSpr033_NipperPlant_Status02_Main();
}

// CODE_28C065 ($28C065; line 75507): the Nipper -- chomp at a player within
// three tiles (jumping at one above it), face him, and for the hopping one
// eight hops toward him then a $20-frame rest.
void LevelEngine::CODE_28C065() {
    CODE_28B905();
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    And(0x02);
    Tay();
    CODE_27A7AE();
    Sta(0x0D);
    Lda(0x0E);
    Clc();
    Adc(0x03);
    Cmp(0x06);
    if (C()) goto CODE_28C095;
    CODE_27A7C5();
    Lda(0x0E);
    if (N()) goto CODE_28C095;
    Iny();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_28C095;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28C095:
    Tya();
    Sta(Ram::NorSprXXX_Nipper_AnimationFrame + x);
    CODE_28B73A();
    CODE_27A317();
    Lda(Ram::NorSprXXX_Nipper_HopAroundFlag + x);
    if (!Z()) goto CODE_28C0AB;
    Lda(0x0D);
    Sta(0x0679 + x);
    return;
CODE_28C0AB:
    Lda(Ram::NorSprXXX_Nipper_WaitBeforeHoppingAgainTimer + x);
    if (Z()) goto CODE_28C0B7;
    Lsr();
    if (!Z()) return;
    CODE_27990E();
CODE_28C0B7:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) return;
    Lda(Ram::Level_NorSpr_YSpeed + x);
    if (N()) return;
    DecM(Ram::NorSprXXX_Nipper_HopAroundTimer + x);
    if (!N()) goto CODE_28C0D3;
    LdaImm(0x08);
    Sta(Ram::NorSprXXX_Nipper_HopAroundTimer + x);
    LdaImm(0x20);
    Sta(Ram::NorSprXXX_Nipper_WaitBeforeHoppingAgainTimer + x);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    return;
CODE_28C0D3:
    SMB3_NorSpr029_Spike_Status02_CODE_28BC43();
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
}

// CODE_28C5C4 ($28C5C4; line 75760): the following Cheep-Cheep's spawn --
// beside the player on his side ($25), then the Boss Bass's init.
void LevelEngine::CODE_28C5C4() {
    Ldy(0x25);
    Lda(Ram::Level_Player_XPosLo);
    Clc();
    AdcM(kDATA_21BF39 + y);
    Sta(Ram::Level_NorSpr_XPosLo + x);
    Lda(Ram::Level_Player_XPosHi);
    AdcM(kDATA_21BF3B + y);
    Sta(Ram::Level_NorSpr_XPosHi + x);
    Tya();
    Sta(0x68 + x);
    SMB3_NorSpr02D_BossBass_Status01_Main();
}

// SMB3_NorSpr02D_BossBass_Status01_Main ($28C5D8; line 75772), $3B's too:
// $A0 below the water line ($0542/$0543), leaping at -8.
void LevelEngine::SMB3_NorSpr02D_BossBass_Status01_Main() {
    Lda(0x0543);
    Clc();
    Adc(0xA0);
    Sta(Ram::Level_NorSpr_YPosLo + x);
    Lda(0x0542);
    Adc(0x00);
    Sta(Ram::Level_NorSpr_YPosHi + x);
    LdaImm(0xF8);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdaImm(0xFF);
    Sta(0x0669 + x);
}

// SMB3_NorSpr03B_FollowingCheepCheep_Status01 ($28C5D8; line 75773).
void LevelEngine::SMB3_NorSpr03B_FollowingCheepCheep_Status01() {
    SMB3_NorSpr02D_BossBass_Status01_Main();
}

// SMB3_NorSpr03B_FollowingCheepCheep_Status01_Main ($28C5D8; line 75774).
void LevelEngine::SMB3_NorSpr03B_FollowingCheepCheep_Status01_Main() {
    SMB3_NorSpr02D_BossBass_Status01_Main();
}

// SMB3_NorSpr068_UpsideDownBuzzyBeetle_Status01_Main ($28D323; line 76251),
// $69's too: walk toward the player, upside down, a pixel higher.
void LevelEngine::SMB3_NorSpr068_UpsideDownBuzzyBeetle_Status01_Main() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C0DA + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    LdaImm(0x80);
    Sta(0x0679 + x);
    DecM(Ram::Level_NorSpr_YPosLo + x);
    Ldy(Ram::Level_NorSpr_YPosLo + x);
    Iny();
    if (!Z()) { CODE_28D33A(); return; }
    DecM(Ram::Level_NorSpr_YPosHi + x);
    CODE_28D33A();
}

// SMB3_NorSpr069_UpsideDownSpiny_Status01_Main ($28D323; line 76253).
void LevelEngine::SMB3_NorSpr069_UpsideDownSpiny_Status01_Main() {
    SMB3_NorSpr068_UpsideDownBuzzyBeetle_Status01_Main();
}

// CODE_28D33A ($28D33A; line 76265): RTL.
void LevelEngine::CODE_28D33A() {}

// SMB3_NorSpr068_UpsideDownBuzzyBeetle_Status02_Main ($28D33B; line 76271),
// $69's too: the draw, then walk the ceiling.
void LevelEngine::SMB3_NorSpr068_UpsideDownBuzzyBeetle_Status02_Main() {
    CODE_279BC4();
    CODE_28D3C7();
    Lda(0x9C);
    if (!Z()) { CODE_28D3BC(); return; }
    CODE_279B6C();
    Lda(Ram::Level_NorSpr_SpriteID + x);
    Cmp(Def::SpriteID_NorSpr070_BuzzyBeetle);
    if (!Z()) { CODE_28D356(); return; }
    CODE_279B78();
}

// SMB3_NorSpr069_UpsideDownSpiny_Status02_Main ($28D33B; line 76273).
void LevelEngine::SMB3_NorSpr069_UpsideDownSpiny_Status02_Main() {
    SMB3_NorSpr068_UpsideDownBuzzyBeetle_Status02_Main();
}

// CODE_28D356 ($28D356; line 76286): walk along the ceiling (Y speed -1
// into it); off its edge for two frames, or with the player within $30
// pixels, drop as the right-way-up sprite from DATA_288438.
void LevelEngine::CODE_28D356() {
    LdyImm(0x00);
    Lda(Ram::Global_FrameCounter);
    And(0x08);
    if (Z()) goto CODE_28D35F;
    Iny();
CODE_28D35F:
    Tya();
    Sta(0x0669 + x);
    CODE_27A7F0();
    LdaImm(0xFF);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_278B93();
    Lda(0xA7 + x);
    And(0x08);
    if (!Z()) goto CODE_28D389;
    IncM(0x1021 + x);
    Lda(0x1021 + x);
    Cmp(0x02);
    if (C()) goto CODE_28D39B;
    CODE_279906();
    CODE_27A7F0();
    goto CODE_28D38E;
CODE_28D389:
    LdaImm(0x00);
    Sta(0x1021 + x);
CODE_28D38E:
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(0x0F);
    Clc();
    Adc(0x30);
    Cmp(0x60);
    if (C()) { CODE_28D3BC(); return; }
CODE_28D39B:
    LdaImm(0x05);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    Phx();
    Rep(0x30);
    Lda(Ram::Level_NorSpr_SpriteID + x);
    And(0x00FF);
    Sta(0xD8);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Lda(kDATA_288438 + x);
    Sep(0x30);
    Plx();
    Sta(Ram::Level_NorSpr_SpriteID + x);
    Stz(Ram::Level_NorSpr_XSpeed + x);
    CODE_28D3BC();
}

// CODE_28D3BC ($28D3BC; line 76337): a wall turns it round.
void LevelEngine::CODE_28D3BC() {
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) return;
    CODE_279906();
}

// CODE_28D3C7 ($28D3C7; line 76345): the upside-down walker's draw -- its
// frames 2+ (the falling ones) without the X flip.
void LevelEngine::CODE_28D3C7() {
    CODE_28E6F7();
    Lda(0x0669 + x);
    Cmp(0x02);
    if (!C()) goto CODE_28D3D9;
    Lda(0x0679 + x);
    And(0xBF);
    Sta(0x0679 + x);
CODE_28D3D9:
    CODE_279EBC();
}

// SMB3_NorSpr055_WindupBobOmb_Status01_Main ($28D46E; line 76364): walk
// toward the player.
void LevelEngine::SMB3_NorSpr055_WindupBobOmb_Status01_Main() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C0E6 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
}

// SMB3_NorSpr050_BobOmb_Status01_Main ($28D478; line 76374): walk toward the
// player, with the fuse lit ($1021).
void LevelEngine::SMB3_NorSpr050_BobOmb_Status01_Main() {
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C0E8 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
    IncM(0x1021 + x);
}

// SMB3_NorSpr050_BobOmb_Status02_Main ($28D489; line 76391), $55's too:
// against the player, the draw (not while exploding), and the state.
void LevelEngine::SMB3_NorSpr050_BobOmb_Status02_Main() {
    CODE_279BC4();
    Lda(0x68 + x);
    Cmp(0x02);
    if (Z()) { CODE_28D49E(); return; }
    CODE_279EBC();
    Lda(0x9C);
    if (!Z()) { CODE_28D4A1(); return; }
    CODE_28E6F7();
    CODE_28D49E();
}

// SMB3_NorSpr055_WindupBobOmb_Status02_Main ($28D489; line 76393).
void LevelEngine::SMB3_NorSpr055_WindupBobOmb_Status02_Main() {
    SMB3_NorSpr050_BobOmb_Status02_Main();
}

// CODE_28D49E ($28D49E; line 76403): the state, then CODE_28D4A1's RTL.
void LevelEngine::CODE_28D49E() {
    CODE_28D4A2();
    CODE_28D4A1();
}

// CODE_28D4A1 ($28D4A1; line 76405): RTL.
void LevelEngine::CODE_28D4A1() {}

// CODE_28D4A2 ($28D4A2; line 76408): the Bob-omb's state ($68) through
// DATA_28D4A8: walking, stunned, exploding.
void LevelEngine::CODE_28D4A2() {
    Lda(0x68 + x);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_28D4A8); i) {
        case 0: CODE_28D4AE(); return;
        case 1: CODE_28D529(); return;
        case 2: CODE_28D5D4(); return;
        default: DispatchOverrun("DATA_28D4A8", i);
    }
}

// CODE_28D4AE ($28D4AE; line 76417): walking -- hop along, turn toward the
// player every $40 frames with the fuse lit, and once off screen ($06A6)
// start the fuse; stomped, stunned (or, in the Kuribo's shoe, kicked away).
void LevelEngine::CODE_28D4AE() {
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0x1021 + x);
    if (Z()) goto CODE_28D4C5;
    Lda(0x06A6 + x);
    OraM(0x68 + x);
    if (!Z()) goto CODE_28D4C5;
    IncM(0x68 + x);
    LdaImm(0x60);
    Sta(0x0518 + x);
CODE_28D4C5:
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_28D4F8;
    LdaImm(0xE0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    LdyImm(0x00);
    Lda(Ram::Global_FrameCounter);
    And(0x08);
    if (Z()) goto CODE_28D4D8;
    Iny();
CODE_28D4D8:
    Tya();
    Sta(0x0669 + x);
    CODE_278B67();
    Lda(0x1021 + x);
    if (Z()) goto CODE_28D4F8;
    IncM(0x1FD2 + x);
    Lda(0x1FD2 + x);
    And(0x3F);
    if (!Z()) goto CODE_28D4F8;
    SMB3_CheckPlayerPositionRelativeToSprite_X();
    Lda(kDATA_21C0E8 + y);
    Sta(Ram::Level_NorSpr_XSpeed + x);
CODE_28D4F8:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_28D502;
    CODE_279906();
CODE_28D502:
    CODE_279B6C();
    if (!C()) return;
    Lda(0x0797 + x);
    if (Z()) return;
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (Z()) goto CODE_28D515;
    CODE_28D5B7();  // JMP
    return;
CODE_28D515:
    IncM(0x68 + x);
    LdaImm(0xFF);
    Sta(0x0518 + x);
    LdaImm(0x08);
    Sta(0x0520 + x);
    // The USA build's arm (the PAL one bounces at $C0).
    LdaImm(0xD0);
    Sta(Ram::Level_Player_YSpeed);
    CODE_28D5C4();  // JMP
}

// CODE_28D529 ($28D529; line 76482): stunned -- the flashing frames; at the
// end of the $0518 wait it explodes (CODE_28D53B).
void LevelEngine::CODE_28D529() {
    LdyImm(0x02);
    Lda(Ram::Global_FrameCounter);
    And(0x08);
    if (Z()) goto CODE_28D532;
    Iny();
CODE_28D532:
    Tya();
    Sta(0x0669 + x);
    Lda(0x0518 + x);
    if (!Z()) { CODE_28D557(); return; }
    CODE_28D53B();
}

// CODE_28D557 ($28D557; line 76508): stunned, still waiting -- flash for
// the last $40 frames, slide with friction and bounce, turn at walls; kicked
// (status 4) when the player grabs it, unless he is in the Kuribo's shoe.
void LevelEngine::CODE_28D557() {
    Cmp(0x40);
    if (C()) goto CODE_28D55E;
    Sta(0x0769 + x);
CODE_28D55E:
    SMB3_HandleNormalSpriteGravity_Main();
    Lda(0xA7 + x);
    And(0x04);
    if (Z()) goto CODE_28D590;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    Php();
    if (!N()) goto CODE_28D571;
    SMB3_UnnecessaryInvertARt_Main();
CODE_28D571:
    Lsr();
    Plp();
    if (!N()) goto CODE_28D579;
    SMB3_UnnecessaryInvertARt_Main();
CODE_28D579:
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Lda(Ram::Level_NorSpr_YSpeed + x);
    Pha();
    CODE_278B67();
    Pla();
    if (N()) goto CODE_28D590;
    Lsr();
    SMB3_UnnecessaryInvertARt_Main();
    Cmp(0xFC);
    if (C()) goto CODE_28D590;
    Sta(Ram::Level_NorSpr_YSpeed + x);
CODE_28D590:
    Lda(0xA7 + x);
    And(0x03);
    if (Z()) goto CODE_28D5A1;
    Lda(Ram::Level_NorSpr_XSpeed + x);
    SMB3_UnnecessaryInvertARt_Main();
    Sta(Ram::Level_NorSpr_XSpeed + x);
    Asl();
    RorM(Ram::Level_NorSpr_XSpeed + x);
CODE_28D5A1:
    CODE_27A313();
    if (!C()) return;
    Lda(0x0520 + x);
    if (!Z()) return;
    Lda(Ram::Level_Player_InKuriboShoeFlag);
    if (!Z()) { CODE_28D5B7(); return; }
    LdaImm(0x04);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
}

// CODE_28D5B7 ($28D5B7; line 76559): the Kuribo's shoe stomps it -- the
// player bounces, the Bob-omb is knocked out (status 6) upward, and the
// stomp scores.
void LevelEngine::CODE_28D5B7() {
    // The USA build's arm (the PAL one bounces at $C0).
    LdaImm(0xD0);
    Sta(Ram::Level_Player_YSpeed);
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
    LdaImm(0xF0);
    Sta(Ram::Level_NorSpr_YSpeed + x);
    CODE_28D5C4();
}

// CODE_28D5C4 ($28D5C4; line 76570): the stomp's score (the chain count,
// then one more) and the kick sound.
void LevelEngine::CODE_28D5C4() {
    Lda(Ram::Level_ConsecutiveEnemiesStompedCounter);
    IncM(Ram::Level_ConsecutiveEnemiesStompedCounter);
    CODE_278A8A();
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
}

// CODE_28D5D4 ($28D5D4; line 76578): exploding -- the stars spread ($4D)
// until the $0518 wait ends and frees the slot; six stars are drawn.
void LevelEngine::CODE_28D5D4() {
    Lda(0x9C);
    if (!Z()) goto CODE_28D5DA;
    IncM(0x4D + x);
CODE_28D5DA:
    Lda(0x0518 + x);
    if (!Z()) goto CODE_28D5E4;
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_CurrentStatus + x);
CODE_28D5E4:
    SMB3_GetNormalSpriteOnScreenPosition_Main();
    LdaImm(0x05);
    Sta(0x0F);
    CODE_28D5EC();
}

// CODE_28D5EC ($28D5EC; line 76591): star $0F of the explosion -- stepped
// out ($4D / 2) & 3 + 1 times along its direction (the second set of six
// when $4D bit 3 is set), drawn as two stacked tiles if it is on screen
// (CODE_28E708); then the explosion's kill of any sprite it touches.
void LevelEngine::CODE_28D5EC() {
CODE_28D5EC:
    Lda(Ram::Level_NorSpr_OnScreenYPos + x);
    Sta(0x00);
    Lda(Ram::Level_NorSpr_OnScreenXPos + x);
    Clc();
    Adc(0x04);
    Sta(0x01);
    Lda(0x4D + x);
    Lsr();
    Pha();
    And(0x03);
    Sta(0x02);
    Ldx(0x0F);
    Pla();
    And(0x04);
    if (Z()) goto CODE_28D60B;
    Txa();
    Clc();
    Adc(0x06);
    Tax();
CODE_28D60B:
    Lda(0x00);
    Clc();
    AdcM(kDATA_21C0FE + x);
    Sta(0x00);
    Lda(0x01);
    Clc();
    AdcM(kDATA_21C0F2 + x);
    Sta(0x01);
    DecM(0x02);
    if (!N()) goto CODE_28D60B;
    Ldx(0x9B);
    CODE_28E708();
    if (C()) goto CODE_28D684;
    Lda(0x0F);
    Pha();
    Rep(0x30);
    // 16-bit shifts: the star number's bits go on into $10 (retail).
    AslM(0x0F);
    AslM(0x0F);
    AslM(0x0F);
    Lda(0x0F);
    And(0x00FF);
    Clc();
    AdcM(0xC6 + x);
    Tay();
    Sep(0x20);
    Lda(0x00);
    Sta(OAMBuffer::YDisp(0) + y);
    Clc();
    Adc(0x08);
    Sta(OAMBuffer::YDisp(1) + y);
    Lda(0x01);
    Sta(OAMBuffer::XDisp(0) + y);
    Sta(OAMBuffer::XDisp(1) + y);
    LdaImm(kExplosionStarTopTile);
    Sta(OAMBuffer::Tile(0) + y);
    Ina();
    Sta(OAMBuffer::Tile(1) + y);
    Lda(Ram::Global_FrameCounter);
    Lsr();
    Lsr();
    Clc();
    AdcM(0x9B);
    And(0x03);
    Asl();
    Ora(kExplosionStarPropBase);
    Sta(OAMBuffer::Prop(0) + y);
    Sta(OAMBuffer::Prop(1) + y);
    Phy();
    Rep(0x20);
    Tya();
    Lsr();
    Lsr();
    Tay();
    Sep(0x20);
    LdaImm(0x00);
    Sta(OAMTileSizeBuffer::Slot(0) + y);
    Sta(OAMTileSizeBuffer::Slot(1) + y);
    Ply();
    Sep(0x10);
    Pla();
    Sta(0x0F);
    CODE_28EC58();
CODE_28D684:
    DecM(0x0F);
    if (N()) goto CODE_28D68B;
    goto CODE_28D5EC;  // BRL
CODE_28D68B:
    SMB3_CheckIfNormalSpriteOffScreen_Main();
    if (!Z()) return;
    CODE_28D6BD();
    LdaImm(0x00);
    Sta(0x0C);
    CODE_27A75A();
    if (!C()) return;
    LdaImm(Def::Define_SMAS_Sound0060_KickShell);
    Sta(Ram::Global_SoundCh1);
    LdaImm(0x06);
    Sta(Ram::Level_NorSpr_CurrentStatus + y);
    LdaImm(0xD0);
    Sta(Ram::Level_NorSpr_YSpeed + y);
    LdaImm(0x00);
    Sta(Ram::Level_NorSpr_XSpeed + y);
    Lda(0x1FD2 + x);
    IncM(0x1FD2 + x);
    CODE_278A86();
}

} // namespace Games::SMB3
