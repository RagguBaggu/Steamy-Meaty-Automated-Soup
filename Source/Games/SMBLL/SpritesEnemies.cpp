// The per-enemy halves of DATA_0DC4DD and DATA_0DCC50 -- everything the
// sprite IDs $00-$14 do once Sprites.cpp's spine has spawned them and run
// the shared per-frame chain.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
//
// **From SMB1's SpritesEnemies.cpp.** The Koopas, the Buzzy Beetle, the
// Goomba and the Spiny share CODE_0DCE10 in Sprites.cpp; what is here is
// the Hammer Bro and its hammer, the Blooper, the Bullet Bill, both
// swimming Cheep-Cheeps, the Podoboo and its lava, both Piranha Plants,
// the three Parakoopas, Lakitu and its Spiny, and the flying Cheep-Cheep.
// SMBLL's deltas:
//   - ID $04's rise-and-sink, CODE_0DAB1F: no wait for the player, a move
//     every frame, a $20 pause, and its ends swapped (it hangs down);
//   - the green Piranha waits until the player is $0F25 away (SMB1 $21)
//     and moves every frame when its palette $0F24 is $2C;
//   - from world 7 on a Hammer Bro's first hammer is not delayed, and one
//     that cannot find a hammer slot still counts its timer down;
//   - a Lakitu comes back after three tries (SMB1 seven), lower in hard
//     mode or from world 7 on, and its reset leaves it hitbox 3;
//   - the bouncing Parakoopa starts at $F4, the swimming Cheep-Cheeps bob
//     at $40 a frame, the hammer's last two frames use palettes $AA/$6A,
//     and a Podoboo's flame is hidden on a water level;
//   - the hammer skips the player while the player is off screen.
// The generators' spawn halves (bar the Spiny's) are M3 Units 5 and 6.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;         // $47,x
constexpr uint16_t kRAM_NorSpr_OAMProperty = 0x0257;    // $0257,x
constexpr uint16_t kRAM_NorSpr_HammerThrowTimer = 0x03A2;  // $03A2,x (shared with "standing on")
constexpr uint16_t kRAM_NorSpr_JumpTimer = 0x020F;      // $020F,x
constexpr uint16_t kRAM_NorSpr_StartYOrFlag = 0x0402;   // $0402,x
// $0B00,x / $0B09,x / $0B12,x: the state, the frame counter and the
// resting Y of the lava CODE_0FE40F draws under a Podoboo.
constexpr uint16_t kRAM_PodobooSplashState = 0x0B00;
constexpr uint16_t kRAM_PodobooSplashCounter = 0x0B09;
constexpr uint16_t kRAM_PodobooSplashBaseY = 0x0B12;
constexpr uint16_t kRAM_HammerOwnerSlot = 0x06AE;       // $06AE,x
constexpr uint16_t kRAM_HammerHitPlayerFlag = 0x06BE;   // $06BE,x
constexpr uint16_t kRAM_LakituRespawnCounter = 0x06D1;  // $06D1
constexpr uint16_t kRAM_RandomByte1 = 0x07B7;           // $07B7,x
constexpr uint16_t kRAM_CoinSpr_XSpeed = 0x006E;        // $6E,x = the hammer's X speed
constexpr uint8_t kTimerLakituThrow = 0x13;             // $079B
constexpr uint8_t kSound0060_EnemyProjectileThrow = 0x37;
constexpr uint8_t kSound0063_Podoboo = 0x27;

// The hammers' hitbox slots start at $0D (their position tables at $11).
constexpr uint8_t kSlotHammerHitbox = 0x0D;

// Every table here was byte-checked against rom/ on 2026-09-23.

// DATA_0DC613 / DATA_0DC617 / DATA_0DC61B: the three speed constants
// CODE_0DD30E picks from when a Lakitu throws a Spiny, in four randomly
// chosen sets. Same bytes as SMB1's.
constexpr uint8_t kSpinyThrowSpeeds[12] = {0x26, 0x2C, 0x32, 0x38, 0x20, 0x22,
                                           0x24, 0x26, 0x13, 0x14, 0x15, 0x16};

// DATA_0FEB88 / DATA_0FEB8C / DATA_0FEB98 / DATA_0FEBA0 ($0FEB37 onwards,
// bank $0F's -$51 region): the thrown hammer's four spin frames. SMB1's
// but for the last two palettes ($AA/$6A where SMB1 has $EA/$EA).
constexpr uint8_t kHammerXOffset[4] = {0x04, 0x00, 0x04, 0x00};
constexpr uint8_t kHammerYOffset[12] = {0x00, 0x04, 0x00, 0x04, 0x00, 0x08,
                                        0x00, 0x08, 0x08, 0x00, 0x08, 0x00};
constexpr uint8_t kHammerTile[8] = {0x44, 0x46, 0x44, 0x46, 0x81, 0x83, 0x80, 0x82};
constexpr uint8_t kHammerProperty[4] = {0x2A, 0x2A, 0xAA, 0x6A};

// The Podoboo's lava ($0FE3B7 onwards, byte-identical to SMB1's): one
// flame tile per frame drawn four times at these offsets, and the
// five-frame splash.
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
constexpr uint16_t kPodobooSplashXLeft[5] = {0xFFFF, 0xFFFA, 0xFFFA, 0xFFFA, 0xFFFF};
constexpr uint16_t kPodobooSplashXRight[5] = {0x0000, 0x0000, 0x0000, 0xFFFE, 0xFFFE};
constexpr uint8_t kPodobooSplashYLeft[5] = {0xFF, 0x00, 0x00, 0x00, 0xFF};
constexpr uint8_t kPodobooSplashYRight[5] = {0x12, 0x12, 0x12, 0x10, 0x10};
constexpr uint8_t kPodobooSplashTileLeft[5] = {0xFC, 0x30, 0x31, 0x32, 0xFC};
constexpr uint8_t kPodobooSplashTileRight[5] = {0x30, 0x31, 0x32, 0xFC, 0xFC};
constexpr uint8_t kPodobooSplashDrift[5] = {0xFF, 0xFF, 0xFF, 0x00, 0x00};
constexpr uint8_t kPodobooLavaProperty = 0x28;

constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;

// DATA_0DC59F: the delay before a fresh Hammer Bro's first hammer.
constexpr uint8_t kHammerBroInitialDelay[2] = {0x80, 0x50};
// DATA_0DCD65 / DATA_0DCDA9: between hammers, and between jumps.
constexpr uint8_t kHammerThrowDelay[2] = {0x30, 0x1C};
constexpr uint8_t kHammerBroJumpDelay[2] = {0x20, 0x37};

// DATA_0DCF23 (USA `else` arm): how often a Blooper reconsiders.
constexpr uint8_t kBlooperTurnMask[2] = {0x3F, 0x03};

// DATA_0DCFE5: the two swimming Cheep-Cheeps' horizontal step.
constexpr uint8_t kCheepCheepSpeed[4] = {0x40, 0x80, 0x04, 0x04};
// CODE_0DCFE9's vertical sub-pixel step (SMB1's is $20).
constexpr uint8_t kCheepCheepBob = 0x40;

// DATA_0DD27F / DATA_0DD284 (the USA/Japanese `else` block).
// Both are indexed with the whole high nibble of $043D,x, so they read on
// -- the heights into the properties, the properties into the main
// routine's own first bytes; carried for all sixteen indices. (The byte
// written ends up dead: the shared chain rewrites $0257 before drawing.)
constexpr uint8_t kFlyingCheepHeights[16] = {0xF8, 0xA0, 0x70, 0xBD, 0x00, 0x00, 0x00, 0x00,
                                             0x20, 0x20, 0xB5, 0x29, 0x29, 0x20, 0xF0, 0x08};
constexpr uint8_t kFlyingCheepProperty[16] = {0x00, 0x00, 0x00, 0x20, 0x20, 0xB5, 0x29, 0x29,
                                              0x20, 0xF0, 0x08, 0xA9, 0x20, 0x9D, 0x57, 0x02};

// DATA_0DD2CB: Lakitu's three chase speeds.
constexpr uint8_t kLakituChaseSpeeds[3] = {0x15, 0x30, 0x40};

// DATA_0DB956 / DATA_0DB95F (USA `else` arm): which normal-sprite slot
// each hammer slot checks before it may be used, and the X speed a
// hammer is thrown with, by the thrower's facing - 1.
constexpr uint8_t kHammerBlockingSlot[9] = {0x04, 0x04, 0x04, 0x05, 0x05,
                                            0x05, 0x06, 0x06, 0x06};
// Indexed by the facing - 1 with no mask (`LDX $47,y / DEX`), so a
// facing of 0 reads the blocking table's last byte; carried as entry 0.
constexpr uint8_t kHammerXSpeedByFacing[3] = {0x06, 0x10, 0xF0};

} // namespace

// ---------------------------------------------------------------------------
// The initialization routines of DATA_0DC4DD that Sprites.cpp's switch
// hands over here.
// ---------------------------------------------------------------------------

// CODE_0DC5A1: from world 7 on the first-hammer delay is left alone.
void Game::InitHammerBro(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_HammerThrowTimer, slot, 0x00);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
    if (currentWorld_ < 0x06) {
        timers0788_[kTimerNorSpr07A2 + slot] =
            kHammerBroInitialDelay[useLateStageSpriteBehaviorFlag_ & 0x01];
    }
    InitSpriteHitboxAndDirection(slot, 0x0B);
}

// CODE_0DC5E7
void Game::InitBulletBill(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_Facing, slot, 0x02);
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x09);
}

// CODE_0DC5F1
void Game::InitSwimmingCheepCheep(uint8_t slot) {
    InitSpriteHitboxAndDirection(slot, 0x09);
    SlotWrite(kRAM_NorSpr_XSpeed, slot,
              static_cast<uint8_t>(SlotRead(kRAM_RandomByte1, slot) & 0x10));
    SlotWrite(kRAM_NorSpr_SubYSpeed, slot, SlotRead(kRAM_NorSpr_YPosLo, slot));
}

// CODE_0DC552: also the start of every jump, which is why the main
// routine calls it again.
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

// CODE_0DCAFE: $F4 where SMB1 has $F8, and no Y-speed clear.
void Game::InitBouncingParakoopa(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_Facing, slot, 0x02);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0xF4);
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x03);
}

// CODE_0DC5C6: $0402 keeps where it started and $5E,x the far end of its
// patrol. The ADC has no CLC; the dispatch's `ASL` of ID $0F left the
// carry clear.
void Game::InitVerticalParakoopa(uint8_t slot) {
    const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, slot);
    SlotWrite(kRAM_NorSpr_StartYOrFlag, slot, y);
    const uint8_t span = IsNegative(y) ? 0xE0 : 0x30;
    SlotWrite(kRAM_NorSpr_XSpeed, slot, static_cast<uint8_t>(span + y));
    InitSpriteHitboxAndDirection(slot, 0x03);
}

// CODE_0DC5BB
void Game::InitHorizontalParakoopa(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
    InitSpriteHitboxAndDirection(slot, 0x03);
}

// CODE_0DC602
void Game::InitLakitu(uint8_t slot) {
    if (spriteToRandomlyGenerate_ != 0) {
        EraseSprite(slot);  // only one Lakitu at a time
        return;
    }
    ResetLakitu(slot);
}

// CODE_0DC607: CODE_0DC5BB, then CODE_0DCB06's hitbox 3 (SMB1's tail sets
// hitbox 8 and the spawn state instead).
void Game::ResetLakitu(uint8_t slot) {
    WriteRam(kRAM_LakituRespawnCounter, 0x00);
    InitHorizontalParakoopa(slot);
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x03);
}

// CODE_0DCAC3 -> DATA_0DCADA: the generators all announce themselves in
// $06CB first.
void Game::InitGeneratorSprite(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    spriteToRandomlyGenerate_ = id;
    switch (id) {
        case kSpriteID_Spiny:
            ThrowSpinyFromLakitu(slot);           // CODE_0DC61F
            break;
        case kSpriteID_UnknownEnemy:
            break;                                // CODE_0DCAE6, an RTS
        case kSpriteID_RedFlyingCheepCheepGenerator:
            SpawnFlyingCheepCheep(slot);          // CODE_0DC736
            break;
        case kSpriteID_BowserFireGenerator:
            SpawnBowserFire(slot);                // CODE_0DC857
            break;
        case kSpriteID_FireworksGenerator:
            SpawnFirework(slot);                  // CODE_0DC930
            break;
        case kSpriteID_BulletBillGenerator:
            SpawnGeneratedSwimmerOrBullet(slot);  // CODE_0DC991
            break;
        default:
            break;
    }
}

// CODE_0DCAE7
void Game::InitRemoveGenerators(uint8_t slot) {
    for (int other = 0x09; other >= 0; --other) {
        if (SlotRead(kRAM_NorSpr_SpriteID, static_cast<uint8_t>(other)) == kSpriteID_Lakitu) {
            SlotWrite(kRAM_NorSpr_SpriteStatusFlags, static_cast<uint8_t>(other), 0x01);
        }
    }
    spriteToRandomlyGenerate_ = 0;
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x00);
}

// CODE_0DC8C9 -> CODE_0DC912: put a generated sprite $20 pixels past the
// right edge of the screen, at the Y given.
void Game::PlaceGeneratedSprite(uint8_t slot, uint8_t y) {
    SlotWrite(kRAM_NorSpr_YPosLo, slot, y);
    bool carry = false;
    SlotWrite(kRAM_NorSpr_XPosLo, slot, AddWithCarry(unknownRAM071D_, 0x20, carry));
    SlotWrite(kRAM_NorSpr_XPosHi, slot, AddWithCarry(unknownRAM071B_, 0x00, carry));
    FinishGeneratedSprite(slot);
}

// CODE_0DC912
void Game::FinishGeneratedSprite(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x08);
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_StartYOrFlag, slot, 0x00);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
}

// ---------------------------------------------------------------------------
// CODE_0DC61F: a Lakitu throwing a Spiny, and -- if every Lakitu has been
// killed -- putting a new one back on screen after three tries.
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
        const uint8_t tries = static_cast<uint8_t>(ReadRam(kRAM_LakituRespawnCounter) + 1);
        WriteRam(kRAM_LakituRespawnCounter, tries);
        if (tries < 0x03) {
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
        // Lower in hard mode and from world 7 on.
        const uint8_t y = (hardModeActiveFlag_ != 0 || currentWorld_ >= 0x06) ? 0x60 : 0x20;
        PlaceGeneratedSprite(newSlot, y);
        return;
    }

    // CODE_0DC66D: throw a Spiny from that Lakitu.
    const uint8_t owner = static_cast<uint8_t>(lakitu);
    if (playerYPosLo_ < 0x2C || SlotRead(kRAM_NorSpr_SpriteStatusFlags, owner) != 0) {
        return;
    }
    SlotWrite(kRAM_NorSpr_XPosHi, slot, SlotRead(kRAM_NorSpr_XPosHi, owner));
    SlotWrite(kRAM_NorSpr_XPosLo, slot, SlotRead(kRAM_NorSpr_XPosLo, owner));
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_YPosLo, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, owner) - 0x08));
    // Three of the four speed sets, chosen at random, into $03/$02/$01.
    const uint8_t set = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1, slot) & 0x03);
    const uint8_t speeds[3] = {kSpinyThrowSpeeds[set + 8], kSpinyThrowSpeeds[set + 4],
                               kSpinyThrowSpeeds[set]};
    uint8_t a = ChaseSpeedTowardsPlayer(slot, speeds);  // CODE_0DD30E
    if (playerXSpeed_ < 0x08 && (SlotRead(kRAM_RandomByte1 + 1, slot) & 0x03) != 0) {
        a = static_cast<uint8_t>((a ^ 0xFF) + 1);  // the USA arm
    }
    (void)a;
    // `JSR CODE_0DC5C2` ends `LDA #$02 / STA $47,x / STZ ...`, so the
    // speed just chosen is lost and the X speed is always 2 -- the NES
    // original lost it too, to a 0. The facing follows the 2.
    InitSpriteHitboxAndDirection(slot, 0x09);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x02);
    SlotWrite(kRAM_NorSpr_Facing, slot, 0x01);
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xFD);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x05);
}

// ---------------------------------------------------------------------------
// CODE_0DD30E: how fast this sprite should move to close on the player,
// given three speed bands in $01-$03. $00 is left holding the step count.
// ---------------------------------------------------------------------------

uint8_t Game::ChaseSpeedTowardsPlayer(uint8_t slot, const uint8_t (&speeds)[3]) {
    scratch01_ = speeds[0];
    scratch02_ = speeds[1];
    scratch03_ = speeds[2];
    const int8_t high = PlayerXRelativeToSprite(slot);  // $00 = low byte
    uint8_t toward = 0;
    uint8_t distance = scratch00_;
    if (high < 0) {
        toward = 1;
        distance = static_cast<uint8_t>((distance ^ 0xFF) + 1);
    }
    if (distance >= 0x3C) {
        distance = 0x3C;
        if (SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_Lakitu &&
            toward != SlotRead(kRAM_NorSpr_YSpeed, slot)) {
            if (SlotRead(kRAM_NorSpr_YSpeed, slot) != 0) {
                // Slow to a stop before turning around.
                const uint8_t speed = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XSpeed, slot) - 1);
                SlotWrite(kRAM_NorSpr_XSpeed, slot, speed);
                if (speed != 0) {
                    scratch00_ = distance;
                    return speed;
                }
            }
            SlotWrite(kRAM_NorSpr_YSpeed, slot, toward);
        }
    }
    // CODE_0DD33F: the closer the player, the slower the chase.
    const uint8_t steps = static_cast<uint8_t>((distance & 0x3C) >> 2);
    scratch00_ = steps;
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
// The main routines of DATA_0DCC50.
// ---------------------------------------------------------------------------

// CODE_0DCD6F
void Game::HammerBroMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        // CODE_0DCE7E: dead, falling off the screen like any walker.
        ApplySpriteGravity(slot, 0x3D, 0x03);
        MoveSpriteHorizontally(slot);
        return;
    }
    bool skipToWalk = false;
    if (SlotRead(kRAM_NorSpr_JumpTimer, slot) != 0) {
        SlotWrite(kRAM_NorSpr_JumpTimer, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_JumpTimer, slot) - 1));
        skipToWalk = true;
        if ((ReadRam(kTblOffscreenBits + 1) & 0x0C) == 0) {
            bool countDown = true;
            if (SlotRead(kRAM_NorSpr_HammerThrowTimer, slot) == 0) {
                SlotWrite(kRAM_NorSpr_HammerThrowTimer, slot,
                          kHammerThrowDelay[useLateStageSpriteBehaviorFlag_ & 0x01]);
                if (SpawnThrownHammer(slot)) {
                    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
                              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) | 0x08));
                    countDown = false;
                }
                // No hammer slot: `BCC CODE_0DCDA3` still counts the
                // freshly set timer down.
            }
            if (countDown) {
                SlotWrite(kRAM_NorSpr_HammerThrowTimer, slot,
                          static_cast<uint8_t>(SlotRead(kRAM_NorSpr_HammerThrowTimer, slot) - 1));
            }
        }
    } else if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x07) == 0x01) {
        skipToWalk = true;
    }

    if (!skipToWalk) {
        // CODE_0DCDAB: pick a hop, then how long before the next one.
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
            // Not in the cartridge: as a guest its Y is where the host's camera
            // puts it, so a Bro on the lowest ground could take the hop down
            // through it and off the stage. Down only onto a floor.
            if (jumpSpeed == 0xFD && !GuestFloorBelow(slot)) jumpSpeed = 0xFA;
        }
        scratch00_ = downwards;
        HammerBroStartHop(slot, jumpSpeed, downwards);
    }
    HammerBroWalk(slot);
}

// CODE_0DCDCF: start the hop and schedule the next one. CODE_0DE800
// enters here with a fixed jump speed when a thrown Hammer Bro hits a
// block.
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

// CODE_0DCDF1: the shuffle back and forth, and the charge at the player
// once the "stay put" timer has expired. Falls into CODE_0DCE10.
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

// CODE_0DB961: true (the carry) when a hammer was started.
bool Game::SpawnThrownHammer(uint8_t slot) {
    uint8_t y = static_cast<uint8_t>(ReadRam(kRAM_RandomByte1 + 1) & 0x07);
    if (y == 0) {
        y = static_cast<uint8_t>(ReadRam(kRAM_RandomByte1 + 1) & 0x08);
    }
    if (SlotRead(kRAM_CoinSpr_State, y) != 0) {
        return false;
    }
    if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, kHammerBlockingSlot[y]) != 0) {
        return false;
    }
    SlotWrite(kRAM_HammerOwnerSlot, y, slot);
    SlotWrite(kRAM_CoinSpr_State, y, 0x90);
    SlotWrite(static_cast<uint16_t>(kTblHitboxSize + kSlotHammerHitbox), y, 0x07);
    return true;
}

// CODE_0DB990: one frame of a hammer in flight.
void Game::ProcessHammerSprite(uint8_t slot) {
    if (freezeSpritesTimer_ == 0) {
        const uint8_t state = static_cast<uint8_t>(SlotRead(kRAM_CoinSpr_State, slot) & 0x7F);
        const uint8_t owner = SlotRead(kRAM_HammerOwnerSlot, slot);
        if (state < 0x02) {
            // In the air.
            const uint8_t table = static_cast<uint8_t>(slot + kSlotHammerSpr);
            UpdateYPosition(table, 0x00, 0x10, 0x0F, 0x04);  // the USA arm
            UpdateXPosition(table);
            HammerPlayerContact(slot);  // CODE_0DDCD9
        } else {
            if (state == 0x02) {
                // CODE_0DB9C3: the frame it leaves the Hammer Bro's hand.
                SlotWrite(kRAM_CoinSpr_YSpeed, slot, 0xFE);  // the USA arm
                SlotWrite(kRAM_NorSpr_SpriteStatusFlags, owner,
                          static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SpriteStatusFlags, owner) & 0xF7));
                const uint8_t facing = SlotRead(kRAM_NorSpr_Facing, owner);
                SlotWrite(kRAM_CoinSpr_XSpeed, slot, kHammerXSpeedByFacing[facing < 3 ? facing : 0]);
            }
            // CODE_0DB9D9: still being wound up, so it tracks the thrower.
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
    // CODE_0DBA1E: position bookkeeping and the hitbox, then the tile.
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x06);  // CODE_0DFDCD
    ComputeScreenPosition(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x06);  // CODE_0DFD46
    ComputeHitbox(static_cast<uint8_t>(slot + kSlotHammerHitbox), 0x06);       // CODE_0DE93B
    ClampHitboxToScreen(static_cast<uint8_t>(slot + kSlotHammerHitbox));
    DrawHammerSprite(slot);  // CODE_0FEBA4
}

// CODE_0DDCD9: the hammer against the player. SMBLL adds the player's own
// offscreen bits ($03D0) to the reasons to skip.
void Game::HammerPlayerContact(uint8_t slot) {
    if ((frameCounter_ & 0x01) == 0) {
        return;
    }
    if ((ReadRam(kTblOffscreenBits) | freezeSpritesTimer_ | ReadRam(0x03D6)) != 0) {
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

// CODE_0DCF25
void Game::BlooperMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        ApplySpriteGravity(slot, 0x0F, 0x02);  // CODE_0DBF2D's USA arm
        return;
    }
    // The carry CODE_0DCFC6's ADC will see: clear from the dispatch's
    // `ASL`, unless the turn below ran -- then the odd slot's `LSR`, or
    // the even slot's CODE_0DE828 subtraction, sets it.
    bool carry = false;
    const uint8_t mask = kBlooperTurnMask[useLateStageSpriteBehaviorFlag_ & 0x01];
    if ((SlotRead(kRAM_RandomByte1 + 1, slot) & mask) == 0) {
        uint8_t facing;
        if ((slot & 0x01) != 0) {
            facing = movementDirection_;
            carry = true;
        } else {
            facing = 0x02;
            if (PlayerXRelativeToSprite(slot) < 0) {
                facing = 0x01;
            }
            carry = playerRelativeCarry_;
        }
        SlotWrite(kRAM_NorSpr_Facing, slot, facing);
    }
    // CODE_0DCF48
    BlooperFloat(slot, carry);
    const uint8_t risen =
        static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - SlotRead(kRAM_NorSpr_SubYSpeed, slot));
    if (risen >= 0x20) {
        SlotWrite(kRAM_NorSpr_YPosLo, slot, risen);
    }
    // CODE_0DCF59: drift sideways by the whole X speed, no sub-pixels.
    const uint8_t speed = SlotRead(kRAM_NorSpr_XSpeed, slot);
    if (SlotRead(kRAM_NorSpr_Facing, slot) == 0x01) {
        carry = false;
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

// CODE_0DCF81: the squeeze-and-drift cycle. $A1,x is the phase, $043D,x
// the squeeze amount.
void Game::BlooperFloat(uint8_t slot, bool carry) {
    const uint8_t phase = SlotRead(kRAM_NorSpr_YSpeed, slot);
    if ((phase & 0x02) == 0) {
        const bool onBeat = (frameCounter_ & 0x07) == 0;
        if (!onBeat) {
            return;
        }
        if ((phase & 0x01) == 0) {
            // Squeezing: rise a little faster each beat.
            const uint8_t squeeze = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SubYSpeed, slot) + 1);
            SlotWrite(kRAM_NorSpr_SubYSpeed, slot, squeeze);
            SlotWrite(kRAM_NorSpr_XSpeed, slot, squeeze);
            if (squeeze == 0x02) {
                SlotWrite(kRAM_NorSpr_YSpeed, slot, static_cast<uint8_t>(phase + 1));
            }
            return;
        }
        // CODE_0DCFA3: relaxing again.
        const uint8_t squeeze = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SubYSpeed, slot) - 1);
        SlotWrite(kRAM_NorSpr_SubYSpeed, slot, squeeze);
        SlotWrite(kRAM_NorSpr_XSpeed, slot, squeeze);
        if (squeeze == 0) {
            SlotWrite(kRAM_NorSpr_YSpeed, slot, static_cast<uint8_t>(phase + 1));
            timers0788_[kTimerNorSpr07A2 + slot] = 0x02;
        }
        return;
    }
    // CODE_0DCFB8: sinking towards the player. `ADC #$10` with no CLC.
    if (timers0788_[kTimerNorSpr07A2 + slot] == 0) {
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

// CODE_0DCFD5
void Game::BulletBillMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        ApplySpriteGravity(slot, 0x1C, 0x03);  // CODE_0DBF33's USA arm
        return;
    }
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0xE8);
    MoveSpriteHorizontally(slot);
}

// CODE_0DCFE9
void Game::SwimmingCheepCheepMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        ApplySpriteGravity(slot, 0x0F, 0x02);  // CODE_0DBF2D's USA arm
        return;
    }
    scratch03_ = 0x00;  // the status & $20, which is zero here
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    const uint8_t step = kCheepCheepSpeed[(id - kSpriteID_GreenSwimmingCheepCheep) & 0x03];
    scratch02_ = step;
    // Swim left at a sub-pixel rate kept in $0402,x.
    bool carry = true;
    SlotWrite(kRAM_NorSpr_StartYOrFlag, slot,
              SubWithBorrow(SlotRead(kRAM_NorSpr_StartYOrFlag, slot), step, carry));
    SlotWrite(kRAM_NorSpr_XPosLo, slot,
              SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), 0x00, carry));
    SlotWrite(kRAM_NorSpr_XPosHi, slot,
              SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry));
    scratch02_ = kCheepCheepBob;
    if (slot < 0x02) {
        return;
    }
    // Bob up or down and turn around once it is $0F from where it started.
    if (SlotRead(kRAM_NorSpr_XSpeed, slot) >= 0x10) {
        carry = false;
        SlotWrite(kRAM_NorSpr_SubYPos, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_SubYPos, slot), kCheepCheepBob, carry));
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_YPosLo, slot), scratch03_, carry));
        SlotWrite(kRAM_NorSpr_YPosHi, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_YPosHi, slot), 0x00, carry));
    } else {
        carry = true;
        SlotWrite(kRAM_NorSpr_SubYPos, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_SubYPos, slot), kCheepCheepBob, carry));
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_YPosLo, slot), scratch03_, carry));
        SlotWrite(kRAM_NorSpr_YPosHi, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_YPosHi, slot), 0x00, carry));
    }
    // CODE_0DD050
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

// CODE_0DCD22
void Game::PodobooMain(uint8_t slot) {
    if (timers0788_[kTimerNorSpr07A2 + slot] == 0) {
        InitPodoboo(slot);
        const uint8_t random = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1 + 1, slot) | 0x80);
        SlotWrite(kRAM_NorSpr_SubYSpeed, slot, random);
        timers0788_[kTimerNorSpr07A2 + slot] = static_cast<uint8_t>((random & 0x0F) | 0x06);
        SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xF9);
    }
    // CODE_0DCD3D: the splash back into the lava.
    if (!IsNegative(SlotRead(kRAM_NorSpr_YSpeed, slot)) &&
        SlotRead(kRAM_NorSpr_YPosLo, slot) >= 0xC0 && SlotRead(kRAM_PodobooSplashState, slot) == 0x02) {
        SlotWrite(kRAM_PodobooSplashState, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_PodobooSplashState, slot) + 1));
        SlotWrite(kRAM_PodobooSplashCounter, slot, 0x00);
        soundCh3_ = kSound0063_Podoboo;
    }
    SlotWrite(kRAM_PodobooSplashCounter, slot,
              static_cast<uint8_t>(SlotRead(kRAM_PodobooSplashCounter, slot) + 1));
    DrawPodobooLavaSplash(slot);  // CODE_0FE40F
    ApplySpriteGravity(slot, 0x1C, 0x03);  // CODE_0DBF33's USA arm
}

// CODE_0DD780: the green Piranha Plant. It waits in its pipe until the
// player is $0F25 away, and the $2C-palette plant (worlds 4 and up, or
// hard mode) moves every frame where the other moves every second one.
void Game::PiranhaPlantMain(uint8_t slot) {
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) == 0 &&
        timers0788_[kTimerNorSpr0792 + slot] == 0) {
        bool move = true;
        if (SlotRead(kRAM_NorSpr_YSpeed, slot) == 0) {
            if (!IsNegative(SlotRead(kRAM_NorSpr_XSpeed, slot))) {
                // Stay hidden while the player is close to the pipe.
                const int8_t high = PlayerXRelativeToSprite(slot);
                uint8_t distance = scratch00_;
                if (high < 0) {
                    distance = static_cast<uint8_t>((distance ^ 0xFF) + 1);
                    scratch00_ = distance;
                }
                move = distance >= unknownRAM0F25_;
            }
            if (move) {
                // CODE_0DD7A4
                SlotWrite(kRAM_NorSpr_XSpeed, slot,
                          static_cast<uint8_t>((SlotRead(kRAM_NorSpr_XSpeed, slot) ^ 0xFF) + 1));
                SlotWrite(kRAM_NorSpr_YSpeed, slot,
                          static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YSpeed, slot) + 1));
            }
        }
        if (move) {
            // CODE_0DD7AD: $043D,x is the bottom of its travel, $041D,x
            // the top; whichever it is heading for is the stop point.
            const uint8_t limit = IsNegative(SlotRead(kRAM_NorSpr_XSpeed, slot))
                                      ? SlotRead(kRAM_NorSpr_SubYPos, slot)
                                      : SlotRead(kRAM_NorSpr_SubYSpeed, slot);
            scratch00_ = limit;
            if ((unknownRAM0F24_ == 0x2C || (frameCounter_ & 0x01) != 0) &&
                freezeSpritesTimer_ == 0) {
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

// CODE_0DAB1F: the red Piranha Plant, hanging from a ceiling pipe. It
// never waits for the player, moves every frame and pauses $20, and its
// travel runs the other way: heading down it stops at $041D, heading up
// at $043D. Unlike the green one it leaves $0257 alone.
void Game::RedPiranhaPlantMain(uint8_t slot) {
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) != 0 ||
        timers0788_[kTimerNorSpr0792 + slot] != 0) {
        return;
    }
    if (SlotRead(kRAM_NorSpr_YSpeed, slot) == 0) {
        SlotWrite(kRAM_NorSpr_XSpeed, slot,
                  static_cast<uint8_t>((SlotRead(kRAM_NorSpr_XSpeed, slot) ^ 0xFF) + 1));
        SlotWrite(kRAM_NorSpr_YSpeed, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YSpeed, slot) + 1));
    }
    const uint8_t limit = IsNegative(SlotRead(kRAM_NorSpr_XSpeed, slot))
                              ? SlotRead(kRAM_NorSpr_SubYSpeed, slot)
                              : SlotRead(kRAM_NorSpr_SubYPos, slot);
    scratch00_ = limit;
    if (freezeSpritesTimer_ != 0) {
        return;
    }
    const uint8_t y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) +
                                           SlotRead(kRAM_NorSpr_XSpeed, slot));
    SlotWrite(kRAM_NorSpr_YPosLo, slot, y);
    if (y == limit) {
        SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
        timers0788_[kTimerNorSpr0792 + slot] = 0x20;
    }
}

// CODE_0DCE92
void Game::BouncingParakoopaMain(uint8_t slot) {
    ApplySpriteGravity(slot, 0x1C, 0x03);  // CODE_0DBF33's USA arm
    MoveSpriteHorizontally(slot);
}

// CODE_0DCE98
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
    // CODE_0DCEB4 -> CODE_0DBF12/CODE_0DBF16: fly up or down between the
    // two ends of the patrol.
    const bool goingDown = SlotRead(kRAM_NorSpr_YPosLo, slot) >= SlotRead(kRAM_NorSpr_XSpeed, slot);
    UpdateYPosition(static_cast<uint8_t>(slot + 1), goingDown ? 0x01 : 0x00, 0x03, 0x06, 0x02);
}

// CODE_0DCEC1
void Game::HorizontalParakoopaMain(uint8_t slot) {
    ParakoopaAccelerate(slot, 0x13);   // CODE_0DCEE3
    ParakoopaMoveHorizontally(slot);   // CODE_0DCF04
    // A slow vertical wobble.
    if ((frameCounter_ & 0x03) == 0) {
        const uint8_t step = (frameCounter_ & 0x40) != 0 ? 0x01 : 0xFF;
        scratch00_ = step;
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + step));
    }
}

// CODE_0DCEE5: ramp the speed up to the limit ($01), then flip the
// direction bit so the next pass ramps it back down.
void Game::ParakoopaAccelerate(uint8_t slot, uint8_t limit) {
    scratch01_ = limit;
    if ((frameCounter_ & 0x03) != 0) {
        return;
    }
    const uint8_t speed = SlotRead(kRAM_NorSpr_XSpeed, slot);
    if ((SlotRead(kRAM_NorSpr_YSpeed, slot) & 0x01) != 0) {
        // CODE_0DCEFE: slowing down.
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

// CODE_0DCF04: move with the speed negated on alternate half-cycles, so
// the Parakoopa swings back and forth over the same stretch. SMBLL keeps
// the pixels moved in $00.
uint8_t Game::ParakoopaMoveHorizontally(uint8_t slot) {
    const uint8_t speed = SlotRead(kRAM_NorSpr_XSpeed, slot);
    uint8_t facing = 0x01;
    if ((SlotRead(kRAM_NorSpr_YSpeed, slot) & 0x02) == 0) {
        SlotWrite(kRAM_NorSpr_XSpeed, slot, static_cast<uint8_t>((speed ^ 0xFF) + 1));
        facing = 0x02;
    }
    SlotWrite(kRAM_NorSpr_Facing, slot, facing);
    const uint8_t moved = MoveSpriteHorizontally(slot);
    scratch00_ = moved;
    SlotWrite(kRAM_NorSpr_XSpeed, slot, speed);
    return moved;
}

// CODE_0DD2CE
void Game::LakituMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        // CODE_0DBF06: gravity only.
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

// CODE_0DD289 (USA arm)
void Game::FlyingCheepCheepMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        SlotWrite(kRAM_NorSpr_OAMProperty, slot, 0x20);
        ApplySpriteGravity(slot, 0x1C, 0x03);  // CODE_0DBF33's USA arm
        return;
    }
    MoveSpriteHorizontally(slot);
    ApplySpriteGravity(slot, 0x0D, 0x05);  // CODE_0DBF37 with Y = $0D, A = $05
    // CODE_0DD2A0: pick the arc it is on from how far it has risen.
    uint8_t index = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SubYSpeed, slot) >> 4);
    uint8_t offset = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) -
                                          kFlyingCheepHeights[index]);
    if (IsNegative(offset)) {
        offset = static_cast<uint8_t>((offset ^ 0xFF) + 1);
    }
    if (offset < 0x08) {
        // An 8-bit ADC: $F0 and up wraps to index 0.
        index = static_cast<uint8_t>(
            static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SubYSpeed, slot) + 0x10) >> 4);
    }
    SlotWrite(kRAM_NorSpr_OAMProperty, slot, kFlyingCheepProperty[index]);
}

// ---------------------------------------------------------------------------
// CODE_0FEBA4: one large tile, spinning on a four-frame cycle, that
// vanishes the moment it leaves the screen.
// ---------------------------------------------------------------------------

void Game::DrawHammerSprite(uint8_t slot) {
    const uint32_t oam = static_cast<uint32_t>(
        ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 0x1D + slot)));
    uint8_t frame = 0x00;
    if (freezeSpritesTimer_ == 0 && (SlotRead(kRAM_CoinSpr_State, slot) & 0x7F) == 0x01) {
        frame = static_cast<uint8_t>((frameCounter_ >> 2) & 0x03);
    }
    // Entry 6 of the screen-position tables is the hammers' ($03BE, and
    // the seventh distance word at $0E93).
    bus_.Write8(kOAMBuffer + oam + 1,
                static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kTblScreenY + 6)) +
                                     kHammerYOffset[frame]));
    const uint16_t distance = static_cast<uint16_t>(
        ReadRam(static_cast<uint16_t>(kTblDistanceFromCamera + 12)) |
        (ReadRam(static_cast<uint16_t>(kTblDistanceFromCamera + 13)) << 8));
    const uint16_t x = static_cast<uint16_t>(kHammerXOffset[frame] + distance - 0x0008);
    WriteRam(0x00E4, static_cast<uint8_t>(x & 0xFF));
    WriteRam(0x00E5, static_cast<uint8_t>(x >> 8));
    bus_.Write8(kOAMBuffer + oam, static_cast<uint8_t>(x & 0xFF));
    bus_.Write8(kOAMTileSizeBuffer + oam, (x & 0xFF00) != 0 ? 0x03 : 0x02);
    bus_.Write8(kOAMBuffer + oam + 2, kHammerTile[frame]);
    bus_.Write8(kOAMBuffer + oam + 3, kHammerProperty[frame]);

    // Gone once every edge bit is set, or it has left the screen sideways.
    const uint8_t offscreen = ReadRam(static_cast<uint16_t>(kTblOffscreenBits + 6));
    if ((offscreen & 0x0F) == 0x0F || (offscreen & 0xF0) != 0) {
        SlotWrite(kRAM_CoinSpr_State, slot, 0x00);
    }
}

// ---------------------------------------------------------------------------
// CODE_0FE40F: the lava a Podoboo rises out of and splashes back into.
// ---------------------------------------------------------------------------

void Game::DrawPodobooLavaSplash(uint8_t slot) {
    const uint8_t state = SlotRead(kRAM_PodobooSplashState, slot);
    if (state == 0x02) {
        DrawPodobooSplashTiles(slot);  // CODE_0FE467
        return;
    }
    if ((state & 0x01) == 0) {
        return;  // state 0 or 4: nothing on screen
    }
    // Six frames of flame, four game frames each.
    const uint8_t frame =
        static_cast<uint8_t>(SlotRead(kRAM_PodobooSplashCounter, slot) >> 2);
    if (frame == 0x06) {
        // The flame is spent. Rising (state 1) that hands over to the
        // splash and records the surface of the lava; falling it stops.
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
    DrawPodobooFlameTiles(frame, kPodobooFlameTile[frame % 6], screenX, oam);  // CODE_0FE537
}

// CODE_0FE537: the four tiles of one flame frame. On a water level
// ($5C == 0) SMBLL parks them all at Y $F0.
void Game::DrawPodobooFlameTiles(uint8_t frame, uint8_t tile, uint16_t screenX,
                                 uint32_t oam) {
    for (uint32_t i = 0; i < 4; ++i) {
        const uint8_t row = static_cast<uint8_t>(frame * 4 + i);
        const uint16_t x = static_cast<uint16_t>(kPodobooFlameXOffset[row % 24] + screenX);
        const uint32_t entry = oam + i * 4;
        uint8_t y = static_cast<uint8_t>(0xD8 + kPodobooFlameYOffset[row % 24]);
        if (currentLevelType_ == 0x00) {
            y = 0xF0;
        }
        bus_.Write8(kSpriteOAMBase + entry, static_cast<uint8_t>(x & 0xFF));
        bus_.Write8(kSpriteOAMBase + entry + 1, y);
        bus_.Write8(kSpriteOAMBase + entry + 2, tile);
        bus_.Write8(kSpriteOAMBase + entry + 3, kPodobooFlameProperty[i]);
        if ((x & 0xFF00) != 0) {
            bus_.Write8(kSpriteOAMSizeBase + entry, 0x01);
        }
    }
}

// CODE_0FE467: the two-tile splash, five frames of eight game frames
// each, sinking a pixel a frame for the first three.
void Game::DrawPodobooSplashTiles(uint8_t slot) {
    const uint8_t frame =
        static_cast<uint8_t>(SlotRead(kRAM_PodobooSplashCounter, slot) >> 3);
    if (frame >= 0x05) {
        // Park the counter where it re-reads as spent.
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
    bus_.Write8(kSpriteOAMBase + oam + 3, kPodobooLavaProperty);
    bus_.Write8(kSpriteOAMBase + oam + 4 + 3, kPodobooLavaProperty);
    if ((leftX & 0xFF00) != 0) {
        bus_.Write8(kSpriteOAMSizeBase + oam, 0x01);
    }
    if ((rightX & 0xFF00) != 0) {
        bus_.Write8(kSpriteOAMSizeBase + oam + 4, 0x01);
    }
}

} // namespace Games::SMBLL
