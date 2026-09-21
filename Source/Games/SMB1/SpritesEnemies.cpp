// The per-enemy halves of DATA_03C62F and DATA_03CD48 -- everything the
// sprite IDs $00-$14 do once Sprites.cpp's spine has spawned them and
// run the shared per-frame chain.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.
//
// The Koopas, the Buzzy Beetle, the Goomba and the Spiny all share
// CODE_03CF08, which lives in Sprites.cpp because the spine needs it.
// What is here is everything else: the Hammer Bro and the hammer it
// throws, the Blooper, the Bullet Bill, both swimming Cheep-Cheeps, the
// Podoboo, the Piranha Plant, the three Parakoopas, Lakitu and the
// flying-Cheep generator.

#include "Games/SMB1/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;         // $47,x
constexpr uint16_t kRAM_NorSpr_OAMProperty = 0x0257;    // $0257,x
constexpr uint16_t kRAM_NorSpr_HammerThrowTimer = 0x03A2;  // $03A2,x (shared with "standing on")
constexpr uint16_t kRAM_NorSpr_JumpTimer = 0x020F;      // $020F,x
constexpr uint16_t kRAM_NorSpr_StartYOrFlag = 0x0402;   // $0402,x
// $0B00,x / $0B09,x / $0B12,x: the state, the frame counter and the
// resting Y of the lava CODE_05D614 draws under a Podoboo. State 1 and 3
// are the flame it rises out of and falls back into, state 2 the splash;
// even states draw nothing.
constexpr uint16_t kRAM_PodobooSplashState = 0x0B00;
constexpr uint16_t kRAM_PodobooSplashCounter = 0x0B09;
constexpr uint16_t kRAM_PodobooSplashBaseY = 0x0B12;
constexpr uint16_t kRAM_HammerOwnerSlot = 0x06AE;       // $06AE,x
constexpr uint16_t kRAM_HammerHitPlayerFlag = 0x06BE;   // $06BE,x
constexpr uint16_t kRAM_LakituRespawnCounter = 0x06D1;  // $06D1
constexpr uint16_t kRAM_RandomByte1 = 0x07B7;           // RAM_SMB1_Global_RandomByte1,x
constexpr uint8_t kTimerLakituThrow = 0x13;             // $079B

// The hammer sprites: their positions live at the player tables + $11
// (Constants.h's kSlotHammerSpr) but their hitbox size is at + $0D
// (RAM_SMB1_HammerSpr_HitboxSizeIndex), and the hitbox itself is built
// at table slot $0D + n. The layout is not uniform; both offsets are
// what RAM_Map_SMB1.asm says.
constexpr uint8_t kSlotHammerHitbox = 0x0D;

// DATA_03C75C ($03C75C, verified byte-exact against rom/): the three
// speed constants CODE_03D420 picks from when a Lakitu throws a Spiny,
// in four randomly chosen sets.
constexpr uint8_t kSpinyThrowSpeeds[12] = {0x26, 0x2C, 0x32, 0x38, 0x20, 0x22,
                                           0x24, 0x26, 0x13, 0x14, 0x15, 0x16};

// DATA_05DD3C / DATA_05DD40 / DATA_05DD4C / DATA_05DD54 ($05DCEB
// onwards -- bank $05's -$51 shift region, verified byte-exact against
// rom/): the thrown hammer's four spin frames. Only the first four bytes
// of each are ever indexed; the tails of the two longer runs belong to
// nothing this ROM reads.
constexpr uint8_t kHammerXOffset[4] = {0x04, 0x00, 0x04, 0x00};
constexpr uint8_t kHammerYOffset[12] = {0x00, 0x04, 0x00, 0x04, 0x00, 0x08,
                                        0x00, 0x08, 0x08, 0x00, 0x08, 0x00};
constexpr uint8_t kHammerTile[8] = {0x44, 0x46, 0x44, 0x46, 0x81, 0x83, 0x80, 0x82};
constexpr uint8_t kHammerProperty[4] = {0x2A, 0x2A, 0xEA, 0xEA};

// DATA_05D60A / DATA_05D5F2 / DATA_05D610 / DATA_05D5C2 ($05D60A etc --
// this part of bank $05 is unshifted, all verified byte-exact against
// rom/): the column of lava a Podoboo rises out of. One tile per frame,
// drawn four times at the Y offsets and signed 16-bit X offsets below,
// the right-hand pair mirrored.
constexpr uint8_t kPodobooFlameTile[6] = {0x33, 0x33, 0x34, 0x35, 0x36, 0x37};
constexpr uint8_t kPodobooFlameYOffset[24] = {
    0xF8, 0xF5, 0xF5, 0xF8, 0xF7, 0xF4, 0xF4, 0xF7, 0xF5, 0xF2, 0xF2, 0xF5,
    0xF4, 0xF1, 0xF1, 0xF4, 0xF3, 0xF0, 0xF0, 0xF3, 0xF3, 0xF0, 0xF0, 0xF3,
};
constexpr uint8_t kPodobooFlameProperty[4] = {0x28, 0x28, 0x68, 0x68};
constexpr uint16_t kPodobooFlameXOffset[24] = {
    0xFFF1, 0xFFF6, 0x0002, 0x0007, 0xFFEE, 0xFFF3, 0x0005, 0x000A,
    0xFFEC, 0xFFF1, 0x0007, 0x000C, 0xFFEB, 0xFFF0, 0x0008, 0x000D,
    0xFFEA, 0xFFEF, 0x0009, 0x000E, 0xFFEA, 0xFFEF, 0x0009, 0x000E,
};

// DATA_05D670 / DATA_05D67A / DATA_05D684 / DATA_05D689 / DATA_05D68E /
// DATA_05D693 / DATA_05D698 ($05D670 onwards, verified byte-exact
// against rom/): the five-frame splash the Podoboo makes coming back
// down, two tiles wide. $0B12,x drifts by the last of these each frame
// and the other two Y tables are read relative to it.
constexpr uint16_t kPodobooSplashXLeft[5] = {0xFFFF, 0xFFFA, 0xFFFA, 0xFFFA, 0xFFFF};
constexpr uint16_t kPodobooSplashXRight[5] = {0x0000, 0x0000, 0x0000, 0xFFFE, 0xFFFE};
constexpr uint8_t kPodobooSplashYLeft[5] = {0xFF, 0x00, 0x00, 0x00, 0xFF};
constexpr uint8_t kPodobooSplashYRight[5] = {0x12, 0x12, 0x12, 0x10, 0x10};
constexpr uint8_t kPodobooSplashTileLeft[5] = {0xFC, 0x30, 0x31, 0x32, 0xFC};
constexpr uint8_t kPodobooSplashTileRight[5] = {0x30, 0x31, 0x32, 0xFC, 0xFC};
constexpr uint8_t kPodobooSplashDrift[5] = {0xFF, 0xFF, 0xFF, 0x00, 0x00};

// The OAM entries the Podoboo's lava borrows: the sprite's own six start
// at SMB1_OAMBuffer[$40] + its index, and the lava uses entries 1-4.
constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;

// UseLateStageSpriteBehaviorFlag ($06CC) is a COUNTER, not a flag: it is
// INC'd once per level-preview entry from 5-3 on and nothing clears it
// (the loader's own wipe stops at $xx4B), so `LDY $06CC / LDA table,y`
// runs off the end of these two-byte tables all through the back half of
// the game and reads the routines' own opcodes. Each of the three below
// is therefore the full 256 bytes from its label, so any value a uint8_t
// can hold reads what the cartridge reads; all verified byte-exact
// against rom/. See kBulletShooterRandomMask in SpritesScenery.cpp,
// where the same trap made the cannons fire at twice their rate.
//
// DATA_03C6EB: the delay before a freshly spawned Hammer Bro's first
// hammer, written to $07A2,x by its initialisation. This is a DIFFERENT
// table from DATA_03CE5D below -- using the throw delay here started
// every Hammer Bro throwing far too early.
constexpr uint8_t kHammerBroInitialDelay[256] = {
    0x80, 0x50, 0x9E, 0xA2, 0x03, 0x74, 0x5E, 0xAC, 0xCC, 0x06, 0xB9, 0xEB,
    0xC6, 0x9D, 0xA2, 0x07, 0xA9, 0x0B, 0x4C, 0x1F, 0xC7, 0xA9, 0x00, 0x4C,
    0xDE, 0xC6, 0x74, 0x5E, 0xA9, 0x09, 0xD0, 0x14, 0xA0, 0x30, 0xBD, 0x38,
    0x02, 0x9D, 0x02, 0x04, 0x10, 0x02, 0xA0, 0xE0, 0x98, 0x7D, 0x38, 0x02,
    0x95, 0x5E, 0xA9, 0x03, 0x9D, 0x90, 0x04, 0xA9, 0x02, 0x95, 0x47, 0xA9,
    0x00, 0x95, 0xA1, 0x9D, 0x3D, 0x04, 0x60, 0xA9, 0x02, 0x95, 0x47, 0xA9,
    0x09, 0x9D, 0x90, 0x04, 0x60, 0x20, 0x07, 0xC7, 0xBD, 0xB7, 0x07, 0x29,
    0x10, 0x95, 0x5E, 0xBD, 0x38, 0x02, 0x9D, 0x3D, 0x04, 0x60, 0xAD, 0xCB,
    0x06, 0xD0, 0x0B, 0xA9, 0x00, 0x8D, 0xD1, 0x06, 0x20, 0x00, 0xC7, 0x4C,
    0xFA, 0xCB, 0x4C, 0xE2, 0xCD, 0x26, 0x2C, 0x32, 0x38, 0x20, 0x22, 0x24,
    0x26, 0x13, 0x14, 0x15, 0x16, 0xAD, 0x9B, 0x07, 0xD0, 0x3A, 0xE0, 0x09,
    0xB0, 0x36, 0xA9, 0x80, 0x8D, 0x9B, 0x07, 0xA0, 0x08, 0xB9, 0x1C, 0x00,
    0xC9, 0x11, 0xF0, 0x29, 0x88, 0x10, 0xF6, 0xEE, 0xD1, 0x06, 0xAD, 0xD1,
    0x06, 0xC9, 0x07, 0x90, 0x1B, 0xA2, 0x08, 0xB5, 0x10, 0xF0, 0x05, 0xCA,
    0x10, 0xF9, 0x30, 0x0E, 0x74, 0x29, 0xA9, 0x11, 0x95, 0x1C, 0x20, 0x4E,
    0xC7, 0xA9, 0x20, 0x20, 0xE8, 0xC9, 0xA6, 0x9E, 0x60, 0xAD, 0x37, 0x02,
    0xC9, 0x2C, 0x90, 0xF8, 0xB9, 0x29, 0x00, 0xD0, 0xF3, 0xB9, 0x79, 0x00,
    0x95, 0x79, 0xB9, 0x1A, 0x02, 0x9D, 0x1A, 0x02, 0xA9, 0x01, 0x95, 0xBC,
    0xB9, 0x38, 0x02, 0x38, 0xE9, 0x08, 0x9D, 0x38, 0x02, 0xBD, 0xB7, 0x07,
    0x29, 0x03, 0xA8, 0xA2, 0x02, 0xB9, 0x5C, 0xC7, 0x95, 0x01, 0xC8, 0xC8,
    0xC8, 0xC8, 0xCA, 0x10, 0xF4, 0xA6, 0x9E, 0x20, 0x20, 0xD4, 0xA4, 0x5D,
    0xC0, 0x08, 0xB0, 0x0E,
};

// DATA_03CE5D: how long a Hammer Bro waits between hammers.
constexpr uint8_t kHammerThrowDelay[256] = {
    0x30, 0x1C, 0x00, 0xE8, 0x00, 0x18, 0x08, 0xF8, 0x0C, 0xF4, 0xB5, 0x29,
    0x29, 0x20, 0xF0, 0x03, 0x4C, 0x76, 0xCF, 0xBD, 0x0F, 0x02, 0xF0, 0x2E,
    0xDE, 0x0F, 0x02, 0xAD, 0xD1, 0x03, 0x29, 0x0C, 0xD0, 0x6A, 0xBD, 0xA2,
    0x03, 0xD0, 0x17, 0xAC, 0xCC, 0x06, 0xB9, 0x5D, 0xCE, 0x9D, 0xA2, 0x03,
    0x20, 0x8E, 0xBB, 0x90, 0x09, 0xB5, 0x29, 0x09, 0x08, 0x95, 0x29, 0x4C,
    0xE9, 0xCE, 0xDE, 0xA2, 0x03, 0x4C, 0xE9, 0xCE, 0x20, 0x37, 0xB5, 0x29,
    0x29, 0x07, 0xC9, 0x01, 0xF0, 0x3E, 0x64, 0x00, 0xA0, 0xFA, 0xBD, 0x38,
    0x02, 0x30, 0x13, 0xA0, 0xFD, 0xC9, 0x70, 0xE6, 0x00, 0x90, 0x0B, 0xC6,
    0x00, 0xBD, 0xB8, 0x07, 0x29, 0x01, 0xD0, 0x02, 0xA0, 0xFA, 0x94, 0xA1,
    0xB5, 0x29, 0x09, 0x01, 0x95, 0x29, 0xA5, 0x00, 0x3D, 0xB9, 0x07, 0xA8,
    0xAD, 0xCC, 0x06, 0xD0, 0x01, 0xA8, 0xB9, 0xA1, 0xCE, 0x9D, 0x92, 0x07,
    0xBD, 0xB8, 0x07, 0x09, 0xC0, 0x9D, 0x0F, 0x02, 0xA0, 0xFC, 0xA5, 0x09,
    0x29, 0x40, 0xD0, 0x02, 0xA0, 0x04, 0x94, 0x5E, 0xA0, 0x01, 0x20, 0xBC,
    0xE8, 0x30, 0x0A, 0xC8, 0xBD, 0xA2, 0x07, 0xD0, 0x04, 0xA9, 0xF8, 0x95,
    0x5E, 0x94, 0x47, 0xA0, 0x00, 0xB5, 0x29, 0x29, 0x40, 0xD0, 0x19, 0xB5,
    0x29, 0x0A, 0xB0, 0x30, 0xB5, 0x29, 0x29, 0x20, 0xD0, 0x5B, 0xB5, 0x29,
    0x29, 0x07, 0xF0, 0x24, 0xC9, 0x05, 0xF0, 0x04, 0xC9, 0x03, 0xB0, 0x30,
    0x20, 0x13, 0xC1, 0xA0, 0x00, 0xB5, 0x29, 0xC9, 0x02, 0xF0, 0x0C, 0x29,
    0x40, 0xF0, 0x0D, 0xB5, 0x1C, 0xC9, 0x2E, 0xF0, 0x07, 0xD0, 0x03, 0x4C,
    0xAD, 0xC0, 0xA0, 0x01, 0xB5, 0x5E, 0x48, 0x10, 0x02, 0xC8, 0xC8, 0x18,
    0x79, 0x5F, 0xCE, 0x95, 0x5E, 0x20, 0xAD, 0xC0, 0x68, 0x95, 0x5E, 0x60,
    0xBD, 0xA2, 0x07, 0xD0,
};

// DATA_03CEA1 (verified against rom/): between jumps. Indexed by
// `$00 & RandomByte3,x`, and $00 is only ever 0 or 1, so two entries
// really is the whole table here.
constexpr uint8_t kHammerBroJumpDelay[2] = {0x20, 0x37};

// DATA_03D01D (USA `else` arm): how often a Blooper reconsiders which
// way to chase.
constexpr uint8_t kBlooperTurnMask[256] = {
    0x3F, 0x03, 0xB5, 0x29, 0x29, 0x20, 0xD0, 0x53, 0xAC, 0xCC, 0x06, 0xBD,
    0xB8, 0x07, 0x39, 0x1D, 0xD0, 0xD0, 0x12, 0x8A, 0x4A, 0x90, 0x04, 0xA4,
    0x46, 0xB0, 0x08, 0xA0, 0x02, 0x20, 0xBC, 0xE8, 0x10, 0x01, 0x88, 0x94,
    0x47, 0x20, 0x7B, 0xD0, 0xBD, 0x38, 0x02, 0x38, 0xFD, 0x3D, 0x04, 0xC9,
    0x20, 0x90, 0x03, 0x9D, 0x38, 0x02, 0xB4, 0x47, 0x88, 0xD0, 0x10, 0xBD,
    0x1A, 0x02, 0x18, 0x75, 0x5E, 0x9D, 0x1A, 0x02, 0xB5, 0x79, 0x69, 0x00,
    0x95, 0x79, 0x60, 0xBD, 0x1A, 0x02, 0x38, 0xF5, 0x5E, 0x9D, 0x1A, 0x02,
    0xB5, 0x79, 0xE9, 0x00, 0x95, 0x79, 0x60, 0x4C, 0x3A, 0xC1, 0xB5, 0xA1,
    0x29, 0x02, 0xD0, 0x37, 0xA5, 0x09, 0x29, 0x07, 0x48, 0xB5, 0xA1, 0x4A,
    0xB0, 0x15, 0x68, 0xD0, 0x11, 0xBD, 0x3D, 0x04, 0x18, 0x69, 0x01, 0x9D,
    0x3D, 0x04, 0x95, 0x5E, 0xC9, 0x02, 0xD0, 0x02, 0xF6, 0xA1, 0x60, 0x68,
    0xD0, 0x14, 0xBD, 0x3D, 0x04, 0x38, 0xE9, 0x01, 0x9D, 0x3D, 0x04, 0x95,
    0x5E, 0xD0, 0x07, 0xF6, 0xA1, 0xA9, 0x02, 0x9D, 0xA2, 0x07, 0x60, 0xBD,
    0xA2, 0x07, 0xF0, 0x09, 0xA5, 0x09, 0x4A, 0xB0, 0x03, 0xFE, 0x38, 0x02,
    0x60, 0xBD, 0x38, 0x02, 0x69, 0x10, 0xCD, 0x37, 0x02, 0x90, 0xED, 0xA9,
    0x00, 0x95, 0xA1, 0x60, 0xB5, 0x29, 0x29, 0x20, 0xF0, 0x03, 0x4C, 0x40,
    0xC1, 0xA9, 0xE8, 0x95, 0x5E, 0x4C, 0xAD, 0xC0, 0x40, 0x80, 0x04, 0x04,
    0xB5, 0x29, 0x29, 0x20, 0xF0, 0x03, 0x4C, 0x3A, 0xC1, 0x85, 0x03, 0xB5,
    0x1C, 0x38, 0xE9, 0x0A, 0xA8, 0xB9, 0xE5, 0xD0, 0x85, 0x02, 0xBD, 0x02,
    0x04, 0x38, 0xE5, 0x02, 0x9D, 0x02, 0x04, 0xBD, 0x1A, 0x02, 0xE9, 0x00,
    0x9D, 0x1A, 0x02, 0xB5, 0x79, 0xE9, 0x00, 0x95, 0x79, 0xA9, 0x20, 0x85,
    0x02, 0xE0, 0x02, 0x90,
};

// DATA_03D0E5 (verified against rom/): the two swimming Cheep-Cheeps'
// horizontal speed, then the Y step each uses.
constexpr uint8_t kCheepCheepSpeed[4] = {0x40, 0x80, 0x04, 0x04};

// DATA_03D38D / DATA_03D392 (verified against rom/; the whole block only
// exists in the USA/Japanese builds): the heights a flying Cheep-Cheep
// arcs through and the OAM property each one is drawn with.
constexpr uint8_t kFlyingCheepHeights[5] = {0xF8, 0xA0, 0x70, 0xBD, 0x00};
constexpr uint8_t kFlyingCheepProperty[5] = {0x00, 0x00, 0x00, 0x20, 0x20};

// CODE_03D3DB (verified against rom/): Lakitu's three chase speeds.
constexpr uint8_t kLakituChaseSpeeds[3] = {0x15, 0x30, 0x40};

// DATA_03BB8B / DATA_03BB94 (USA at $03BB83/$03BB8C -- bank $03 is
// shifted -8 through this region, the same as Blocks.cpp's tables),
// verified against rom/: which normal-sprite slot each hammer slot
// checks before it may be used, and the X speed a hammer is thrown
// with, by the thrower's facing - 1.
constexpr uint8_t kHammerBlockingSlot[9] = {0x04, 0x04, 0x04, 0x05, 0x05,
                                            0x05, 0x06, 0x06, 0x06};
constexpr uint8_t kHammerXSpeed[2] = {0x10, 0xF0};

} // namespace

// ---------------------------------------------------------------------------
// The initialization routines of DATA_03C62F that Sprites.cpp's switch
// hands over here.
// ---------------------------------------------------------------------------

// SMB1_NorSpr005_HammerBro_InitializationRt ($03C6ED)
void Game::InitHammerBro(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_HammerThrowTimer, slot, 0x00);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
    timers0788_[kTimerNorSpr07A2 + slot] =
        kHammerBroInitialDelay[useLateStageSpriteBehaviorFlag_];
    InitSpriteHitboxAndDirection(slot, 0x0B);
}

// SMB1_NorSpr008_BulletBill_InitializationRt ($03C72E)
void Game::InitBulletBill(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_Facing, slot, 0x02);
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x09);
}

// SMB1_NorSpr00A/00B_SwimmingCheepCheep_InitializationRt ($03C738)
void Game::InitSwimmingCheepCheep(uint8_t slot) {
    InitSpriteHitboxAndDirection(slot, 0x09);
    SlotWrite(kRAM_NorSpr_XSpeed, slot,
              static_cast<uint8_t>(SlotRead(kRAM_RandomByte1, slot) & 0x10));
    SlotWrite(kRAM_NorSpr_SubYSpeed, slot, SlotRead(kRAM_NorSpr_YPosLo, slot));
}

// SMB1_NorSpr00C_Podoboo_InitializationRt / CODE_03C6A4: also the start
// of every jump, which is why the main routine calls it again.
void Game::InitPodoboo(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_YPosLo, slot, 0xD0);
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    timers0788_[kTimerNorSpr07A2 + slot] = 0x01;
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
    SlotWrite(kRAM_PodobooSplashState, slot, 0x01);
    SlotWrite(kRAM_PodobooSplashCounter, slot, 0x00);
    soundCh3_ = kSound0063_Podoboo;
    InitSpriteHitboxAndDirection(slot, 0x09);
}

// SMB1_NorSpr00D_PiranhaPlant_InitializationRt ($03CB99)
void Game::InitPiranhaPlant(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
    const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, slot);
    SlotWrite(kRAM_NorSpr_SubYSpeed, slot, y);          // the lowest point
    SlotWrite(kRAM_NorSpr_SubYPos, slot, static_cast<uint8_t>(y - 0x18));  // the highest
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x0C);
}

// SMB1_NorSpr00E_GreenBouncingParakoopa_InitializationRt ($03CBF2)
void Game::InitBouncingParakoopa(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_Facing, slot, 0x02);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0xF8);  // the USA arm
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x03);
}

// SMB1_NorSpr00F_RedVerticalParakoopa_InitializationRt ($03C70C): $0402
// keeps where it started and $5E,x the far end of its patrol.
void Game::InitVerticalParakoopa(uint8_t slot) {
    const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, slot);
    SlotWrite(kRAM_NorSpr_StartYOrFlag, slot, y);
    const uint8_t span = IsNegative(y) ? 0xE0 : 0x30;
    SlotWrite(kRAM_NorSpr_XSpeed, slot, static_cast<uint8_t>(span + y));
    InitSpriteHitboxAndDirection(slot, 0x03);
}

// SMB1_NorSpr010_GreenHorizontalParakoopa_InitializationRt / CODE_03C700
void Game::InitHorizontalParakoopa(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
    InitSpriteHitboxAndDirection(slot, 0x03);
}

// SMB1_NorSpr011_Lakitu_InitializationRt ($03C749)
void Game::InitLakitu(uint8_t slot) {
    if (spriteToRandomlyGenerate_ != 0) {
        EraseSprite(slot);  // only one Lakitu at a time
        return;
    }
    ResetLakitu(slot);
}

// CODE_03C74E
void Game::ResetLakitu(uint8_t slot) {
    WriteRam(kRAM_LakituRespawnCounter, 0x00);
    InitHorizontalParakoopa(slot);  // CODE_03C700
    // CODE_03CBFA is a different tail: CODE_03CA32 sets the cloud up.
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x08);
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_StartYOrFlag, slot, 0x00);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
}

// SMB1_NorSpr012_Spiny .. NorSpr017_BulletBillGenerator_InitializationRt
// (CODE_03CBB5): the generators all announce themselves in $06CB first.
void Game::InitGeneratorSprite(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    spriteToRandomlyGenerate_ = id;
    switch (id) {
        case kSpriteID_Spiny:
            ThrowSpinyFromLakitu(slot);  // CODE_03C768
            break;
        case kSpriteID_UnknownEnemy:
            break;  // CODE_03CBD8, an RTS
        case kSpriteID_RedFlyingCheepCheepGenerator:
            SpawnFlyingCheepCheep(slot);   // CODE_03C870
            break;
        case kSpriteID_FireworksGenerator:
            SpawnFirework(slot);           // CODE_03CA50
            break;
        case kSpriteID_BulletBillGenerator:
            SpawnGeneratedSwimmerOrBullet(slot);  // CODE_03CAB1
            break;
        case kSpriteID_BowserFireGenerator:
            SpawnBowserFire(slot);         // CODE_03C976
            break;
        default:
            break;
    }
}

// SMB1_NorSpr018_RemoveGenerators_InitializationRt ($03CBD9)
void Game::InitRemoveGenerators(uint8_t slot) {
    for (int other = 0x09; other >= 0; --other) {
        if (SlotRead(kRAM_NorSpr_SpriteID, static_cast<uint8_t>(other)) == kSpriteID_Lakitu) {
            SlotWrite(kRAM_NorSpr_SpriteStatusFlags, static_cast<uint8_t>(other), 0x01);
        }
    }
    spriteToRandomlyGenerate_ = 0;
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x00);
}

// ---------------------------------------------------------------------------
// CODE_03C768: a Lakitu throwing a Spiny, and -- if every Lakitu has
// been killed -- putting a new one back on screen after seven tries.
// ---------------------------------------------------------------------------

void Game::ThrowSpinyFromLakitu(uint8_t slot) {
    if (timers0788_[kTimerLakituThrow] != 0 || slot >= 0x09) {
        return;
    }
    timers0788_[kTimerLakituThrow] = 0x80;
    int lakitu = 0x08;
    for (; lakitu >= 0; --lakitu) {
        if (SlotRead(kRAM_NorSpr_SpriteID, static_cast<uint8_t>(lakitu)) == kSpriteID_Lakitu) {
            break;
        }
    }
    if (lakitu < 0) {
        // CODE_03C783: no Lakitu left, so respawn one eventually.
        const uint8_t tries = static_cast<uint8_t>(ReadRam(kRAM_LakituRespawnCounter) + 1);
        WriteRam(kRAM_LakituRespawnCounter, tries);
        if (tries < 0x07) {
            return;
        }
        int free = 0x08;
        for (; free >= 0; --free) {
            if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, static_cast<uint8_t>(free)) == 0) {
                break;
            }
        }
        if (free < 0) {
            return;
        }
        const uint8_t newSlot = static_cast<uint8_t>(free);
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, newSlot, 0x00);
        SlotWrite(kRAM_NorSpr_SpriteID, newSlot, kSpriteID_Lakitu);
        ResetLakitu(newSlot);
        // CODE_03C9E8: put it $20 pixels off the right edge, at Y $20.
        SlotWrite(kRAM_NorSpr_YPosLo, newSlot, 0x20);
        bool carry = false;
        SlotWrite(kRAM_NorSpr_XPosLo, newSlot, AddWithCarry(unknownRAM071D_, 0x20, carry));
        SlotWrite(kRAM_NorSpr_XPosHi, newSlot, AddWithCarry(unknownRAM071B_, 0x00, carry));
        SlotWrite(kRAM_NorSpr_HitboxSizeIndex, newSlot, 0x08);
        SlotWrite(kRAM_NorSpr_YPosHi, newSlot, 0x01);
        SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, newSlot, 0x01);
        SlotWrite(kRAM_NorSpr_StartYOrFlag, newSlot, 0x00);
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, newSlot, 0x00);
        return;
    }

    // CODE_03C7A8: throw a Spiny from that Lakitu.
    const uint8_t owner = static_cast<uint8_t>(lakitu);
    if (playerYPosLo_ < 0x2C || SlotRead(kRAM_NorSpr_SpriteStatusFlags, owner) != 0) {
        return;
    }
    SlotWrite(kRAM_NorSpr_XPosHi, slot, SlotRead(kRAM_NorSpr_XPosHi, owner));
    SlotWrite(kRAM_NorSpr_XPosLo, slot, SlotRead(kRAM_NorSpr_XPosLo, owner));
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_YPosLo, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, owner) - 0x08));
    // Three of the four speed sets, chosen at random, into $01-$03.
    const uint8_t set = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1, slot) & 0x03);
    uint8_t speeds[3];
    for (int i = 2, y = set; i >= 0; --i, y += 4) {
        speeds[i] = kSpinyThrowSpeeds[y % 12];
    }
    uint8_t xSpeed = ChaseSpeedTowardsPlayer(slot, speeds);  // CODE_03D420
    if (playerXSpeed_ < 0x08) {  // the USA arm
        // CODE_03C7EB: a standing player gets the Spiny thrown either way.
        uint8_t alternate = playerXSpeed_;
        if ((SlotRead(kRAM_RandomByte1 + 1, slot) & 0x03) != 0) {
            alternate = static_cast<uint8_t>((alternate ^ 0xFF) + 1);
        }
        xSpeed = alternate;
    }
    // The original's own bug: this clears the X speed it just chose,
    // which is why Lakitus throw Spinies straight down.
    InitSpriteHitboxAndDirection(slot, 0x09);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, xSpeed);
    SlotWrite(kRAM_NorSpr_Facing, slot, IsNegative(xSpeed) ? 0x02 : 0x01);
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xFD);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x05);
}

// ---------------------------------------------------------------------------
// CODE_03D420: how fast this sprite should move to close on the player,
// given three speed bands in $01-$03.
// ---------------------------------------------------------------------------

uint8_t Game::ChaseSpeedTowardsPlayer(uint8_t slot, const uint8_t (&speeds)[3]) {
    bool carry = true;
    uint8_t distance = SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), playerXPosLo_, carry);
    const uint8_t high = SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), playerXPosHi_, carry);
    uint8_t toward = 0;
    if (IsNegative(high)) {
        toward = 1;
        distance = static_cast<uint8_t>((distance ^ 0xFF) + 1);
    }
    if (distance >= 0x3C) {
        distance = 0x3C;
        if (SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_Lakitu &&
            toward != SlotRead(kRAM_NorSpr_YSpeed, slot)) {
            if (SlotRead(kRAM_NorSpr_YSpeed, slot) != 0) {
                // CODE_03D446: slow to a stop before turning around.
                const uint8_t speed = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XSpeed, slot) - 1);
                SlotWrite(kRAM_NorSpr_XSpeed, slot, speed);
                if (speed != 0) {
                    return speed;
                }
            }
            SlotWrite(kRAM_NorSpr_YSpeed, slot, toward);
        }
    }
    // CODE_03D453: the closer the player, the slower the chase.
    const uint8_t steps = static_cast<uint8_t>((distance & 0x3C) >> 2);
    uint8_t band = 0;
    if (playerXSpeed_ != 0 && unknownRAM0775_ != 0) {
        band = 1;
        if (playerXSpeed_ >= 0x19 && unknownRAM0775_ >= 0x02) {  // the USA arm
            band = 2;
        }
        if (!(SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_Spiny && playerXSpeed_ != 0) &&
            SlotRead(kRAM_NorSpr_YSpeed, slot) == 0) {
            band = 0;
        }
    }
    return static_cast<uint8_t>(speeds[band] - (steps + 1));
}

// ---------------------------------------------------------------------------
// The main routines of DATA_03CD48.
// ---------------------------------------------------------------------------

// SMB1_NorSpr005_HammerBro_MainRt ($03CE67)
void Game::HammerBroMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        // Dead: fall off the screen like any other walker.
        ApplySpriteGravity(slot, 0x3D, 0x03);
        MoveSpriteHorizontally(slot);
        return;
    }
    bool skipToWalk = false;
    if (SlotRead(kRAM_NorSpr_JumpTimer, slot) != 0) {
        SlotWrite(kRAM_NorSpr_JumpTimer, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_JumpTimer, slot) - 1));
        if ((ReadRam(kTblOffscreenBits + 1) & 0x0C) != 0) {
            skipToWalk = true;
        } else if (SlotRead(kRAM_NorSpr_HammerThrowTimer, slot) != 0) {
            SlotWrite(kRAM_NorSpr_HammerThrowTimer, slot,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_HammerThrowTimer, slot) - 1));
            skipToWalk = true;
        } else {
            SlotWrite(kRAM_NorSpr_HammerThrowTimer, slot,
                      kHammerThrowDelay[useLateStageSpriteBehaviorFlag_]);
            if (SpawnThrownHammer(slot)) {
                SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
                          static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) | 0x08));
            }
            skipToWalk = true;
        }
    } else if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x07) == 0x01) {
        skipToWalk = true;
    }

    if (!skipToWalk) {
        // CODE_03CEA3: pick a hop, then how long before the next one.
        uint8_t downwards = 0;                   // $00
        uint8_t jumpSpeed = 0xFA;
        const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, slot);
        if (!IsNegative(y)) {
            jumpSpeed = 0xFD;
            if (y < 0x70) {
                downwards = 1;
            } else if ((SlotRead(kRAM_RandomByte1 + 1, slot) & 0x01) == 0) {
                jumpSpeed = 0xFA;
            }
        }
        HammerBroStartHop(slot, jumpSpeed, downwards);
    }
    HammerBroWalk(slot);
}

// CODE_03CEC7: start the hop and schedule the next one. CODE_03E894
// enters here with a fixed jump speed when a thrown Hammer Bro hits a
// block, so this is not just the tail of CODE_03CEA3.
void Game::HammerBroStartHop(uint8_t slot, uint8_t jumpSpeed, uint8_t downwards) {
    SlotWrite(kRAM_NorSpr_YSpeed, slot, jumpSpeed);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) | 0x01));
    uint8_t index = static_cast<uint8_t>(downwards & SlotRead(kRAM_RandomByte1 + 2, slot));
    if (useLateStageSpriteBehaviorFlag_ == 0) {
        index = 0;
    }
    timers0788_[kTimerNorSpr0792 + slot] = kHammerBroJumpDelay[index & 0x01];
    SlotWrite(kRAM_NorSpr_JumpTimer, slot,
              static_cast<uint8_t>(SlotRead(kRAM_RandomByte1 + 1, slot) | 0xC0));
}

// CODE_03CEE9: the shuffle back and forth, and the charge at the player
// once the "stay put" timer has expired. Falls straight into CODE_03CF08.
void Game::HammerBroWalk(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_XSpeed, slot,
              (frameCounter_ & 0x40) != 0 ? 0xFC : 0x04);  // the USA arm
    uint8_t facing = 0x01;
    if (!IsNegative(static_cast<uint8_t>(PlayerXRelativeToSprite(slot)))) {
        facing = 0x02;
        if (timers0788_[kTimerNorSpr07A2 + slot] == 0) {
            SlotWrite(kRAM_NorSpr_XSpeed, slot, 0xF8);  // the USA arm
        }
    }
    SlotWrite(kRAM_NorSpr_Facing, slot, facing);
    SpriteWalkerMain(slot);
}

// SMB1_SpawnThrownHammerRt ($03BB96): true when a hammer was started.
bool Game::SpawnThrownHammer(uint8_t slot) {
    uint8_t y = static_cast<uint8_t>(ReadRam(kRAM_RandomByte1 + 1) & 0x07);
    if (y == 0) {
        y = static_cast<uint8_t>(ReadRam(kRAM_RandomByte1 + 1) & 0x08);
    }
    if (SlotRead(kRAM_CoinSpr_State, y) != 0) {
        return false;
    }
    const uint8_t blocking = kHammerBlockingSlot[y % 9];
    if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, blocking) != 0) {
        return false;
    }
    SlotWrite(kRAM_HammerOwnerSlot, y, slot);
    SlotWrite(kRAM_CoinSpr_State, y, 0x90);
    SlotWrite(static_cast<uint16_t>(kTblHitboxSize + kSlotHammerHitbox), y, 0x07);
    return true;
}

// CODE_03BBC5: one frame of a hammer in flight.
void Game::ProcessHammerSprite(uint8_t slot) {
    if (freezeSpritesTimer_ == 0) {
        const uint8_t state = static_cast<uint8_t>(SlotRead(kRAM_CoinSpr_State, slot) & 0x7F);
        const uint8_t owner = SlotRead(kRAM_HammerOwnerSlot, slot);
        if (state < 0x02) {
            // CODE_03BBE0: in the air.
            const uint8_t table = static_cast<uint8_t>(slot + kSlotHammerSpr);
            UpdateYPosition(table, 0x00, 0x10, 0x0F, 0x04);  // the USA arm
            UpdateXPosition(table);
            HammerPlayerContact(slot);  // CODE_03DDBE
        } else {
            if (state == 0x02) {
                // CODE_03BBF8: the frame it leaves the Hammer Bro's hand.
                SlotWrite(kRAM_CoinSpr_YSpeed, slot, 0xFE);  // the USA arm
                SlotWrite(kRAM_NorSpr_SpriteStatusFlags, owner,
                          static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SpriteStatusFlags, owner) & 0xF7));
                const uint8_t facing = SlotRead(kRAM_NorSpr_Facing, owner);
                SlotWrite(kRAM_CoinSpr_XSpeed, slot, kHammerXSpeed[(facing - 1) & 0x01]);
            }
            // CODE_03BC0E: still being wound up, so it tracks the thrower.
            const uint8_t next = static_cast<uint8_t>(SlotRead(kRAM_CoinSpr_State, slot) - 1);
            SlotWrite(kRAM_CoinSpr_State, slot, next);
            if (next == 0x81) {
                soundCh1_ = kSound0060_EnemyProjectileThrow;
            }
            uint8_t offset = 0x02;
            if (SlotRead(kRAM_NorSpr_SpriteID, owner) == kSpriteID_Bowser) {
                offset = 0x08;
            } else if (SlotRead(kRAM_NorSpr_Facing, owner) == 0x02) {
                offset = 0x06;
            }
            bool carry = false;
            SlotWrite(kRAM_CoinSpr_XPosLo, slot,
                      AddWithCarry(offset, SlotRead(kRAM_NorSpr_XPosLo, owner), carry));
            SlotWrite(kRAM_CoinSpr_XPosHi, slot,
                      AddWithCarry(SlotRead(kRAM_NorSpr_XPosHi, owner), 0x00, carry));
            SlotWrite(kRAM_CoinSpr_YPosLo, slot,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, owner) - 0x0A));
            SlotWrite(kRAM_CoinSpr_YPosHi, slot, 0x01);
        }
    }
    // CODE_03BC53: position bookkeeping and the hitbox, then the tiles.
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x06);  // CODE_03FDB7
    ComputeScreenPosition(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x06);  // CODE_03FD30
    ComputeHitbox(static_cast<uint8_t>(slot + kSlotHammerHitbox), 0x06);       // CODE_03E9BF
    ClampHitboxToScreen(static_cast<uint8_t>(slot + kSlotHammerHitbox));
    DrawHammerSprite(slot);  // SMB1_DrawHammerSprite ($05DD58)
}

// CODE_03DDBE: the hammer against the player.
void Game::HammerPlayerContact(uint8_t slot) {
    if ((frameCounter_ & 0x01) == 0) {
        return;
    }
    if (freezeSpritesTimer_ != 0 || ReadRam(0x03D6) != 0) {
        return;
    }
    if (!HitboxesOverlap(0x00, static_cast<uint8_t>(slot + kSlotHammerHitbox))) {
        SlotWrite(kRAM_HammerHitPlayerFlag, slot, 0x00);
        return;
    }
    if (SlotRead(kRAM_HammerHitPlayerFlag, slot) != 0) {
        return;
    }
    SlotWrite(kRAM_HammerHitPlayerFlag, slot, 0x01);
    SlotWrite(kRAM_CoinSpr_XSpeed, slot,
              static_cast<uint8_t>((SlotRead(kRAM_CoinSpr_XSpeed, slot) ^ 0xFF) + 1));
    if (timers0788_[kTimerStarPower] != 0) {
        return;
    }
    HurtPlayerFromSprite(slot);
}

// SMB1_NorSpr007_Blooper_MainRt ($03D01F)
void Game::BlooperMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        // CODE_03C142's USA arm: sink at $0F/$02.
        ApplySpriteGravity(slot, 0x0F, 0x02);
        return;
    }
    const uint8_t mask = kBlooperTurnMask[useLateStageSpriteBehaviorFlag_];
    if ((SlotRead(kRAM_RandomByte1 + 1, slot) & mask) == 0) {
        uint8_t facing;
        if ((slot & 0x01) != 0) {
            facing = movementDirection_;
        } else {
            facing = 0x02;
            if (IsNegative(static_cast<uint8_t>(PlayerXRelativeToSprite(slot)))) {
                facing = 0x01;
            }
        }
        SlotWrite(kRAM_NorSpr_Facing, slot, facing);
    }
    // CODE_03D042
    BlooperFloat(slot);
    const uint8_t risen =
        static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - SlotRead(kRAM_NorSpr_SubYSpeed, slot));
    if (risen >= 0x20) {
        SlotWrite(kRAM_NorSpr_YPosLo, slot, risen);
    }
    // CODE_03D053: drift sideways by the whole X speed, no sub-pixels.
    const uint8_t speed = SlotRead(kRAM_NorSpr_XSpeed, slot);
    bool carry = false;
    if (SlotRead(kRAM_NorSpr_Facing, slot) == 0x01) {
        SlotWrite(kRAM_NorSpr_XPosLo, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_XPosLo, slot), speed, carry));
        SlotWrite(kRAM_NorSpr_XPosHi, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry));
    } else {
        carry = true;
        SlotWrite(kRAM_NorSpr_XPosLo, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), speed, carry));
        SlotWrite(kRAM_NorSpr_XPosHi, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry));
    }
}

// CODE_03D07B: the squeeze-and-drift cycle. $A1,x is the phase, $045D,x
// the squeeze amount and $043D,x how far it has risen.
void Game::BlooperFloat(uint8_t slot) {
    const uint8_t phase = SlotRead(kRAM_NorSpr_YSpeed, slot);
    if ((phase & 0x02) == 0) {
        const bool onBeat = (frameCounter_ & 0x07) == 0;
        if ((phase & 0x01) == 0) {
            // Squeezing: rise a little faster each beat.
            if (!onBeat) {
                return;
            }
            const uint8_t squeeze = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SubYSpeed, slot) + 1);
            SlotWrite(kRAM_NorSpr_SubYSpeed, slot, squeeze);
            SlotWrite(kRAM_NorSpr_XSpeed, slot, squeeze);
            if (squeeze == 0x02) {
                SlotWrite(kRAM_NorSpr_YSpeed, slot, static_cast<uint8_t>(phase + 1));
            }
            return;
        }
        // CODE_03D0A0: relaxing again.
        if (!onBeat) {
            return;
        }
        const uint8_t squeeze = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SubYSpeed, slot) - 1);
        SlotWrite(kRAM_NorSpr_SubYSpeed, slot, squeeze);
        SlotWrite(kRAM_NorSpr_XSpeed, slot, squeeze);
        if (squeeze == 0) {
            SlotWrite(kRAM_NorSpr_YSpeed, slot, static_cast<uint8_t>(phase + 1));
            timers0788_[kTimerNorSpr07A2 + slot] = 0x02;
        }
        return;
    }
    // CODE_03D0B8: sinking towards the player.
    if (timers0788_[kTimerNorSpr07A2 + slot] == 0) {
        bool carry = false;
        const uint8_t below = AddWithCarry(SlotRead(kRAM_NorSpr_YPosLo, slot), 0x10, carry);
        if (below >= playerYPosLo_) {
            SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
            return;
        }
    }
    if ((frameCounter_ & 0x01) == 0) {
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 1));
    }
}

// SMB1_NorSpr008_BulletBill_MainRt ($03D0D5)
void Game::BulletBillMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        ApplySpriteGravity(slot, 0x1C, 0x03);  // CODE_03C148's USA arm
        return;
    }
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0xE8);
    MoveSpriteHorizontally(slot);
}

// SMB1_NorSpr00A/00B_SwimmingCheepCheep_MainRt ($03D0E9)
void Game::SwimmingCheepCheepMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        ApplySpriteGravity(slot, 0x0F, 0x02);  // CODE_03C142's USA arm
        return;
    }
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    const uint8_t step = kCheepCheepSpeed[(id - kSpriteID_GreenSwimmingCheepCheep) & 0x03];
    // CODE_03D0FE: swim left at a sub-pixel rate kept in $0402,x.
    bool carry = true;
    SlotWrite(kRAM_NorSpr_StartYOrFlag, slot,
              SubWithBorrow(SlotRead(kRAM_NorSpr_StartYOrFlag, slot), step, carry));
    SlotWrite(kRAM_NorSpr_XPosLo, slot,
              SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), 0x00, carry));
    SlotWrite(kRAM_NorSpr_XPosHi, slot,
              SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry));
    if (slot < 0x02) {
        return;
    }
    // CODE_03D11E: bob up or down, $20 of sub-pixel per frame, and turn
    // around once it is $0F away from where it started.
    const uint8_t sub = 0x20;
    const uint8_t whole = 0x00;  // $03 is the status & $20, which is zero here
    if (SlotRead(kRAM_NorSpr_XSpeed, slot) >= 0x10) {
        carry = false;
        SlotWrite(kRAM_NorSpr_SubYPos, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_SubYPos, slot), sub, carry));
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_YPosLo, slot), whole, carry));
        SlotWrite(kRAM_NorSpr_YPosHi, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_YPosHi, slot), 0x00, carry));
    } else {
        carry = true;
        SlotWrite(kRAM_NorSpr_SubYPos, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_SubYPos, slot), sub, carry));
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_YPosLo, slot), whole, carry));
        SlotWrite(kRAM_NorSpr_YPosHi, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_YPosHi, slot), 0x00, carry));
    }
    // CODE_03D150
    uint8_t drift =
        static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - SlotRead(kRAM_NorSpr_SubYSpeed, slot));
    uint8_t turn = 0x00;
    if (IsNegative(drift)) {
        turn = 0x10;
        drift = static_cast<uint8_t>((drift ^ 0xFF) + 1);
    }
    if (drift >= 0x0F) {
        SlotWrite(kRAM_NorSpr_XSpeed, slot, turn);
    }
}

// SMB1_NorSpr00C_Podoboo_MainRt ($03CE1A)
void Game::PodobooMain(uint8_t slot) {
    if (timers0788_[kTimerNorSpr07A2 + slot] == 0) {
        InitPodoboo(slot);
        const uint8_t random = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1 + 1, slot) | 0x80);
        SlotWrite(kRAM_NorSpr_SubYSpeed, slot, random);
        timers0788_[kTimerNorSpr07A2 + slot] = static_cast<uint8_t>((random & 0x0F) | 0x06);
        SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xF9);
    }
    // CODE_03CE35: the splash back into the lava.
    if (!IsNegative(SlotRead(kRAM_NorSpr_YSpeed, slot)) &&
        SlotRead(kRAM_NorSpr_YPosLo, slot) >= 0xC0 && SlotRead(kRAM_PodobooSplashState, slot) == 0x02) {
        SlotWrite(kRAM_PodobooSplashState, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_PodobooSplashState, slot) + 1));
        SlotWrite(kRAM_PodobooSplashCounter, slot, 0x00);
        soundCh3_ = kSound0063_Podoboo;
    }
    SlotWrite(kRAM_PodobooSplashCounter, slot,
              static_cast<uint8_t>(SlotRead(kRAM_PodobooSplashCounter, slot) + 1));
    DrawPodobooLavaSplash(slot);  // CODE_05D614
    ApplySpriteGravity(slot, 0x1C, 0x03);  // CODE_03C148's USA arm
}

// SMB1_NorSpr00D_PiranhaPlant_MainRt ($03D891)
void Game::PiranhaPlantMain(uint8_t slot) {
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) == 0 &&
        timers0788_[kTimerNorSpr0792 + slot] == 0) {
        bool rise = false;
        if (SlotRead(kRAM_NorSpr_YSpeed, slot) != 0) {
            rise = true;  // already moving
        } else if (IsNegative(SlotRead(kRAM_NorSpr_XSpeed, slot))) {
            rise = true;  // CODE_03D8B6: on its way back down
        } else {
            // Stay hidden while the player is standing over the pipe.
            bool carry = true;
            uint8_t distance =
                SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), playerXPosLo_, carry);
            const uint8_t high =
                SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), playerXPosHi_, carry);
            if (IsNegative(high)) {
                distance = static_cast<uint8_t>((distance ^ 0xFF) + 1);
            }
            rise = distance >= 0x21;
        }
        if (rise && SlotRead(kRAM_NorSpr_YSpeed, slot) == 0) {
            SlotWrite(kRAM_NorSpr_XSpeed, slot,
                      static_cast<uint8_t>((SlotRead(kRAM_NorSpr_XSpeed, slot) ^ 0xFF) + 1));
            SlotWrite(kRAM_NorSpr_YSpeed, slot,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YSpeed, slot) + 1));
        }
        if (rise) {
            // CODE_03D8C1: $043D,x is the bottom of its travel, $041D,x
            // the top; whichever it is heading for is the stop point.
            const uint8_t limit = IsNegative(SlotRead(kRAM_NorSpr_XSpeed, slot))
                                      ? SlotRead(kRAM_NorSpr_SubYPos, slot)
                                      : SlotRead(kRAM_NorSpr_SubYSpeed, slot);
            if ((frameCounter_ & 0x01) != 0 && freezeSpritesTimer_ == 0) {
                const uint8_t y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) +
                                                       SlotRead(kRAM_NorSpr_XSpeed, slot));
                SlotWrite(kRAM_NorSpr_YPosLo, slot, y);
                if (y == limit) {
                    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
                    timers0788_[kTimerNorSpr0792 + slot] = 0x40;
                }
            }
        }
    }
    SlotWrite(kRAM_NorSpr_OAMProperty, slot, 0x00);
}

// SMB1_NorSpr00E_GreenBouncingParakoopa_MainRt ($03CF8A)
void Game::BouncingParakoopaMain(uint8_t slot) {
    ApplySpriteGravity(slot, 0x1C, 0x03);  // CODE_03C148's USA arm
    MoveSpriteHorizontally(slot);
}

// SMB1_NorSpr00F_RedVerticalParakoopa_MainRt ($03CF90)
void Game::VerticalParakoopaMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_YSpeed, slot) | SlotRead(kRAM_NorSpr_SubYSpeed, slot)) == 0) {
        SlotWrite(kRAM_NorSpr_SubYPos, slot, 0x00);
        if (SlotRead(kRAM_NorSpr_YPosLo, slot) < SlotRead(kRAM_NorSpr_StartYOrFlag, slot)) {
            if ((frameCounter_ & 0x07) == 0) {
                SlotWrite(kRAM_NorSpr_YPosLo, slot,
                          static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 1));
            }
            return;
        }
    }
    // CODE_03CFAC -> CODE_03C127/CODE_03C12B: fly up or down between the
    // two ends of the patrol.
    const bool goingDown = SlotRead(kRAM_NorSpr_YPosLo, slot) >= SlotRead(kRAM_NorSpr_XSpeed, slot);
    UpdateYPosition(static_cast<uint8_t>(slot + 1), goingDown ? 0x01 : 0x00, 0x03, 0x06, 0x02);
}

// SMB1_NorSpr010_GreenHorizontalParakoopa_MainRt ($03CFB9)
void Game::HorizontalParakoopaMain(uint8_t slot) {
    ParakoopaAccelerate(slot, 0x13);   // CODE_03CFDB
    ParakoopaMoveHorizontally(slot);   // CODE_03CFFC
    // CODE_03CFC1: a slow vertical wobble.
    if ((frameCounter_ & 0x03) == 0) {
        const uint8_t step = (frameCounter_ & 0x40) != 0 ? 0x01 : 0xFF;
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + step));
    }
}

// CODE_03CFDD: ramp the speed up to the limit, then flip the direction
// bit so the next pass ramps it back down.
void Game::ParakoopaAccelerate(uint8_t slot, uint8_t limit) {
    if ((frameCounter_ & 0x03) != 0) {
        return;
    }
    const uint8_t speed = SlotRead(kRAM_NorSpr_XSpeed, slot);
    if ((SlotRead(kRAM_NorSpr_YSpeed, slot) & 0x01) != 0) {
        // CODE_03CFF6: slowing down.
        if (speed == 0) {
            SlotWrite(kRAM_NorSpr_YSpeed, slot,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YSpeed, slot) + 1));
            return;
        }
        SlotWrite(kRAM_NorSpr_XSpeed, slot, static_cast<uint8_t>(speed - 1));
        return;
    }
    if (speed == limit) {
        SlotWrite(kRAM_NorSpr_YSpeed, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YSpeed, slot) + 1));
        return;
    }
    SlotWrite(kRAM_NorSpr_XSpeed, slot, static_cast<uint8_t>(speed + 1));
}

// CODE_03CFFC: move with the speed negated on alternate half-cycles, so
// the Parakoopa swings back and forth over the same stretch.
uint8_t Game::ParakoopaMoveHorizontally(uint8_t slot) {
    const uint8_t speed = SlotRead(kRAM_NorSpr_XSpeed, slot);
    uint8_t facing = 0x01;
    if ((SlotRead(kRAM_NorSpr_YSpeed, slot) & 0x02) == 0) {
        SlotWrite(kRAM_NorSpr_XSpeed, slot, static_cast<uint8_t>((speed ^ 0xFF) + 1));
        facing = 0x02;
    }
    SlotWrite(kRAM_NorSpr_Facing, slot, facing);
    const uint8_t moved = MoveSpriteHorizontally(slot);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, speed);
    return moved;
}

// SMB1_NorSpr011_Lakitu_MainRt ($03D3DE)
void Game::LakituMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        ApplySpriteGravity(slot,
                           SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) == 0x05 ? 0x20 : 0x3D,
                           0x03);
        return;
    }
    uint8_t speed;
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) != 0) {
        // Leaving: stop generating Spinies and drift away at $10.
        SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
        spriteToRandomlyGenerate_ = 0;
        speed = 0x10;
    } else {
        spriteToRandomlyGenerate_ = kSpriteID_Spiny;
        speed = ChaseSpeedTowardsPlayer(slot, kLakituChaseSpeeds);
    }
    SlotWrite(kRAM_NorSpr_XSpeed, slot, speed);
    uint8_t facing = 0x01;
    if ((SlotRead(kRAM_NorSpr_YSpeed, slot) & 0x01) == 0) {
        SlotWrite(kRAM_NorSpr_XSpeed, slot,
                  static_cast<uint8_t>((SlotRead(kRAM_NorSpr_XSpeed, slot) ^ 0xFF) + 1));
        facing = 0x02;
    }
    SlotWrite(kRAM_NorSpr_Facing, slot, facing);
    MoveSpriteHorizontally(slot);
}

// SMB1_NorSpr014_RedFlyingCheepCheepGenerator_MainRt ($03D397), USA arm
void Game::FlyingCheepCheepMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        SlotWrite(kRAM_NorSpr_OAMProperty, slot, 0x20);
        ApplySpriteGravity(slot, 0x1C, 0x03);  // CODE_03C148's USA arm
        return;
    }
    MoveSpriteHorizontally(slot);
    ApplySpriteGravity(slot, 0x0D, 0x05);  // CODE_03C14C with Y = $0D, A = $05
    // CODE_03D3B0: pick the arc it is on from how far it has risen.
    uint8_t index = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SubYSpeed, slot) >> 4);
    uint8_t offset = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) -
                                          kFlyingCheepHeights[index % 5]);
    if (IsNegative(offset)) {
        offset = static_cast<uint8_t>((offset ^ 0xFF) + 1);
    }
    if (offset < 0x08) {
        index = static_cast<uint8_t>((SlotRead(kRAM_NorSpr_SubYSpeed, slot) + 0x10) >> 4);
    }
    SlotWrite(kRAM_NorSpr_OAMProperty, slot, kFlyingCheepProperty[index % 5]);
}

// ---------------------------------------------------------------------------
// SMB1_DrawHammerSprite ($05DD58): one large tile, spinning on a
// four-frame cycle, that vanishes the moment it leaves the screen.
// ---------------------------------------------------------------------------

void Game::DrawHammerSprite(uint8_t slot) {
    const uint32_t oam = static_cast<uint32_t>(
        ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 0x1D + slot)));
    // A hammer still being wound up (state != 1), or one frozen with
    // every other sprite, holds frame 0.
    uint8_t frame = 0x00;
    if (freezeSpritesTimer_ == 0 && (SlotRead(kRAM_CoinSpr_State, slot) & 0x7F) == 0x01) {
        frame = static_cast<uint8_t>((frameCounter_ >> 2) & 0x03);
    }

    // Entry 6 of the screen-position tables is the hammers' ($03BE is
    // kTblScreenY + 6, $0E93 kTblDistanceFromCamera's seventh word).
    bus_.Write8(kOAMBuffer + oam + 1,
                static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kTblScreenY + 6)) +
                                     kHammerYOffset[frame]));
    const uint16_t distance = static_cast<uint16_t>(
        ReadRam(static_cast<uint16_t>(kTblDistanceFromCamera + 12)) |
        (ReadRam(static_cast<uint16_t>(kTblDistanceFromCamera + 13)) << 8));
    const uint16_t x = static_cast<uint16_t>(kHammerXOffset[frame] + distance - 0x0008);
    bus_.Write8(kOAMBuffer + oam, static_cast<uint8_t>(x & 0xFF));
    bus_.Write8(kOAMTileSizeBuffer + oam, (x & 0xFF00) != 0 ? 0x03 : 0x02);
    bus_.Write8(kOAMBuffer + oam + 2, kHammerTile[frame]);
    bus_.Write8(kOAMBuffer + oam + 3, kHammerProperty[frame]);

    // CODE_05DDB1: gone once every edge bit is set, or it has left the
    // screen sideways at all.
    const uint8_t offscreen = ReadRam(static_cast<uint16_t>(kTblOffscreenBits + 6));
    if ((offscreen & 0x0F) == 0x0F || (offscreen & 0xF0) != 0) {
        SlotWrite(kRAM_CoinSpr_State, slot, 0x00);
    }
}

// ---------------------------------------------------------------------------
// CODE_05D614 ($05D614): the lava a Podoboo rises out of and splashes
// back into -- SMAS's own addition, which the NES game has nothing like.
// ---------------------------------------------------------------------------

void Game::DrawPodobooLavaSplash(uint8_t slot) {
    const uint8_t state = SlotRead(kRAM_PodobooSplashState, slot);
    if (state == 0x02) {
        DrawPodobooSplashTiles(slot);  // CODE_05D69D
        return;
    }
    if ((state & 0x01) == 0) {
        return;  // state 0 or 4: nothing on screen
    }
    // CODE_05D62A: six frames of flame, four game frames each.
    const uint8_t frame =
        static_cast<uint8_t>(SlotRead(kRAM_PodobooSplashCounter, slot) >> 2);
    if (frame == 0x06) {
        // CODE_05D659: the flame is spent. Rising (state 1) that hands
        // over to the splash and records the surface of the lava;
        // falling (state 3) it just stops.
        const uint8_t next = static_cast<uint8_t>(state + 1);
        SlotWrite(kRAM_PodobooSplashState, slot, next);
        SlotWrite(kRAM_PodobooSplashCounter, slot, 0x00);
        if (next == 0x02) {
            SlotWrite(kRAM_PodobooSplashBaseY, slot, SlotRead(kRAM_NorSpr_YPosLo, slot));
        }
        return;
    }
    const uint16_t spriteX = static_cast<uint16_t>(
        SlotRead(kRAM_NorSpr_XPosLo, slot) | (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    const uint16_t screenX = static_cast<uint16_t>(spriteX + 0x0008 - scratch0042_);
    const uint32_t oam = static_cast<uint32_t>(
        ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot)) + 0x04);
    DrawPodobooFlameTiles(frame, kPodobooFlameTile[frame % 6], screenX, oam);  // CODE_05D73C
}

// CODE_05D73C: the four tiles of one flame frame. They all carry the
// same tile number; the table decides where each one sits.
void Game::DrawPodobooFlameTiles(uint8_t frame, uint8_t tile, uint16_t screenX,
                                 uint32_t oam) {
    for (uint32_t i = 0; i < 4; ++i) {
        const uint8_t row = static_cast<uint8_t>(frame * 4 + i);
        const uint16_t x = static_cast<uint16_t>(kPodobooFlameXOffset[row % 24] + screenX);
        const uint32_t entry = oam + i * 4;
        bus_.Write8(kSpriteOAMBase + entry, static_cast<uint8_t>(x & 0xFF));
        bus_.Write8(kSpriteOAMBase + entry + 1,
                    static_cast<uint8_t>(0xD8 + kPodobooFlameYOffset[row % 24]));
        bus_.Write8(kSpriteOAMBase + entry + 2, tile);
        bus_.Write8(kSpriteOAMBase + entry + 3, kPodobooFlameProperty[i]);
        if ((x & 0xFF00) != 0) {
            bus_.Write8(kSpriteOAMSizeBase + entry, 0x01);
        }
    }
}

// CODE_05D69D: the two-tile splash, five frames of eight game frames
// each, sinking a pixel a frame for the first three.
void Game::DrawPodobooSplashTiles(uint8_t slot) {
    const uint8_t frame =
        static_cast<uint8_t>(SlotRead(kRAM_PodobooSplashCounter, slot) >> 3);
    if (frame >= 0x05) {
        // Park the counter where it re-reads as spent, so the splash
        // plays once and the sprite draws nothing from here on.
        SlotWrite(kRAM_PodobooSplashCounter, slot, 0x30);
        return;
    }
    const uint16_t spriteX = static_cast<uint16_t>(
        SlotRead(kRAM_NorSpr_XPosLo, slot) | (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    const uint16_t base = static_cast<uint16_t>(spriteX + 0x0008 - scratch0042_);
    const uint16_t leftX = static_cast<uint16_t>(base + kPodobooSplashXLeft[frame]);
    const uint16_t rightX = static_cast<uint16_t>(base + kPodobooSplashXRight[frame]);

    const uint8_t baseY = static_cast<uint8_t>(SlotRead(kRAM_PodobooSplashBaseY, slot) +
                                               kPodobooSplashDrift[frame]);
    SlotWrite(kRAM_PodobooSplashBaseY, slot, baseY);

    const uint32_t oam = static_cast<uint32_t>(
        ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot)) + 0x04);
    bus_.Write8(kSpriteOAMBase + oam, static_cast<uint8_t>(leftX & 0xFF));
    bus_.Write8(kSpriteOAMBase + oam + 4, static_cast<uint8_t>(rightX & 0xFF));
    bus_.Write8(kSpriteOAMBase + oam + 1,
                static_cast<uint8_t>(kPodobooSplashYLeft[frame] + baseY));
    bus_.Write8(kSpriteOAMBase + oam + 4 + 1,
                static_cast<uint8_t>(kPodobooSplashYRight[frame] + baseY));
    bus_.Write8(kSpriteOAMBase + oam + 2, kPodobooSplashTileLeft[frame]);
    bus_.Write8(kSpriteOAMBase + oam + 4 + 2, kPodobooSplashTileRight[frame]);
    bus_.Write8(kSpriteOAMBase + oam + 3, 0x28);
    bus_.Write8(kSpriteOAMBase + oam + 4 + 3, 0x28);
    if ((leftX & 0xFF00) != 0) {
        bus_.Write8(kSpriteOAMSizeBase + oam, 0x01);
    }
    if ((rightX & 0xFF00) != 0) {
        bus_.Write8(kSpriteOAMSizeBase + oam + 4, 0x01);
    }
}

} // namespace Games::SMB1
