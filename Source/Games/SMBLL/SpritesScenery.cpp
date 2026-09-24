// The scenery sprites: everything in DATA_0DC4DD/DATA_0DCBCC that is not
// an enemy, plus the services they share. M3c.
//
//   the firebars              IDs $1B-$22, CODE_0DD0DF
//   the girder platforms      IDs $24-$2A, CODE_0DCCAB -> DATA_0DCCDC
//   the girder lifts          IDs $2B/$2C, CODE_0DCC93
//   the power-up              ID  $2E, CODE_0DBB8F
//   the vine                  ID  $2F
//   the goal object           ID  $31 (the castle flag and the fireworks)
//   the springboard           ID  $32
//   the bullet-bill launcher  ID  $33, CODE_0DB875
//   the warp zone             ID  $34, and CODE_0DB5FA
//   Peach and Toad            ID  $35
//   the generators' spawn halves (CODE_0DC736/CODE_0DC930/CODE_0DC991)
//
// The shared services that had no caller before this step: the "player is
// standing on this sprite" pass (CODE_0DE137/CODE_0DE16E -> CODE_0DE1AF),
// the platform hitbox entries (CODE_0DE951/CODE_0DE980), and the two
// platform drawing routines (CODE_0DEBA6/CODE_0DF5A2).
//
// Bowser, his bridge and his fire live in SpritesBowser.cpp.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
//
// **From SMB1's SpritesScenery.cpp** (as corrected in 43560b0), with its
// comments' routine labels mapped to SMBLL's through the aligner and every
// table re-checked at SMBLL's own address. SMBLL's deltas:
//   - the power-up has a fifth type, the poison mushroom (tiles
//     $7E/$7F/$85/$86, palette $2C), which walks like a mushroom and keeps
//     one palette; its type is used unmasked, as is the $05 the listing
//     also walks;
//   - the vine writes climbable tile $2F, fills its whole column upwards
//     in one frame from any height (no four-blocks-tall gate), and carries
//     on to that fill even on the frame it scrolls off;
//   - the goal object's fireworks come when the timer's last digit matches
//     the coin count's: three when it is odd, six when it is even;
//   - the level-end score is always from the $0B digit run, Luigi or not;
//   - a player the platform snap leaves on Y page 0 is let go and falls;
//   - the firebar's burn writes its knock direction to its own facing;
//   - the pulley only runs with a partner whose ID is $24, and a falling
//     pulley pulls both halves down unconditionally;
//   - the warp-zone sprite no longer bumps $06D6.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// The sprite drawing base: OAM entry $40, i.e. byte 0x100 -- the same
// two bases SpriteGraphics.cpp uses.
constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;

// Slot-indexed tables these routines share with the rest of the engine.
constexpr uint16_t kRAM_RandomByte1 = 0x07B7;            // $07B7,x
constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;            // $47,x
constexpr uint16_t kRAM_NorSpr_OAMProperty = 0x0257;       // $0257,x
constexpr uint16_t kRAM_NorSpr_Table0203 = 0x0203;         // $0203,x
constexpr uint16_t kRAM_NorSpr_SubXPos = 0x0402;           // $0402,x
constexpr uint16_t kRAM_NorSpr_RiderSlot = 0x03A2;         // $03A2,x: who is standing on me
constexpr uint16_t kRAM_NorSpr_FirebarSpeed = 0x0388;      // $0388,x
constexpr uint16_t kRAM_PulleyPartnerSlot = 0x03A0;        // $03A0
constexpr uint16_t kRAM_PlatformCarriedPlayerDir = 0x03A1; // $03A1
constexpr uint16_t kRAM_PartnerSpriteSlot = 0x06CF;        // $06CF
constexpr uint16_t kRAM_ScoreSpr_XPosLo = 0x011A;          // $011A,x
constexpr uint16_t kRAM_ScoreSpr_YPosLo = 0x0124;          // $0124,x
constexpr uint16_t kRAM_PlayerEnteredCoinHeavenFlag = 0x02FF;

// The six-entry tables the level's objects fill in, shared between the
// bullet shooters and (on water levels) the whirlpools.
constexpr uint16_t kRAM_BulletShooterXPosHi = 0x026B;  // = WhirlpoolXPosHi
constexpr uint16_t kRAM_BulletShooterXPosLo = 0x0271;  // = WhirlpoolXPosLoLeftBoundary
constexpr uint16_t kRAM_BulletShooterYPosLo = 0x0277;  // = WhirlpoolXPosLoRightBoundary
constexpr uint16_t kRAM_BulletShooterTimer = 0x027D;
constexpr uint16_t kRAM_WhirlpoolXPosHi = kRAM_BulletShooterXPosHi;
constexpr uint16_t kRAM_WhirlpoolLeftLo = kRAM_BulletShooterXPosLo;
constexpr uint16_t kRAM_WhirlpoolRightLo = kRAM_BulletShooterYPosLo;
// Not indexed -- $027D, the whirlpool flag, shares the
// bullet shooters' first timer byte.
constexpr uint16_t kRAM_WhirlpoolActiveFlag = 0x027D;

// The cannon's muzzle smoke, one set per launcher slot.
constexpr uint16_t kRAM_CannonSmokeState = 0x0E9D;  // $0E9D,x
constexpr uint16_t kRAM_CannonSmokeTimer = 0x0EA2;  // $0EA2,x
constexpr uint16_t kRAM_CannonSmokeXHi = 0x0EA7;    // $0EA7,x
constexpr uint16_t kRAM_CannonSmokeXLo = 0x0EAC;    // $0EAC,x
constexpr uint16_t kRAM_CannonSmokeY = 0x0EB1;      // $0EB1,x

// The vine's bookkeeping.
constexpr uint16_t kRAM_VineCount = 0x0398;
constexpr uint16_t kRAM_VineGrowth = 0x0399;
constexpr uint16_t kRAM_VineSlotTable = 0x039A;
constexpr uint16_t kRAM_VineStartY = 0x039D;

// $06D7: how many fireworks the goal object still owes, $FF for none.
constexpr uint16_t kRAM_FireworksRemaining = 0x06D7;
// $079B: the delay every generator shares, and $06DD the eight "this row
// already has one" bits the swimming Cheeps and Bullet Bills pick from.
constexpr uint16_t kRAM_GeneratorDelay = 0x079B;
constexpr uint16_t kRAM_GeneratorRowsUsed = 0x06DD;

// DATA_0DC6DA / DATA_0DC6DF ($0DC6DA, verified byte-exact against rom/,
// USA `else` arm): how fast each firebar turns, and which way.
constexpr uint8_t kFirebarSpeed[5] = {0x28, 0x38, 0x28, 0x38, 0x28};
constexpr uint8_t kFirebarDirection[5] = {0x00, 0x00, 0x10, 0x10, 0x00};

// DATA_0DD06A ($0DD06A, 99 bytes, verified byte-exact against rom/): the
// sine table, eleven rows of nine, one row per firebar segment radius.
constexpr uint8_t kFirebarSine[99] = {
    0x00, 0x01, 0x03, 0x04, 0x05, 0x06, 0x07, 0x07, 0x08, 0x00, 0x03, 0x06, 0x09, 0x0B, 0x0D, 0x0E,
    0x0F, 0x10, 0x00, 0x04, 0x09, 0x0D, 0x10, 0x13, 0x16, 0x17, 0x18, 0x00, 0x06, 0x0C, 0x12, 0x16,
    0x1A, 0x1D, 0x1F, 0x20, 0x00, 0x07, 0x0F, 0x16, 0x1C, 0x21, 0x25, 0x27, 0x28, 0x00, 0x09, 0x12,
    0x1B, 0x21, 0x27, 0x2C, 0x2F, 0x30, 0x00, 0x0B, 0x15, 0x1F, 0x27, 0x2E, 0x33, 0x37, 0x38, 0x00,
    0x0C, 0x18, 0x24, 0x2D, 0x35, 0x3B, 0x3E, 0x40, 0x00, 0x0E, 0x1B, 0x28, 0x32, 0x3B, 0x42, 0x46,
    0x48, 0x00, 0x0F, 0x1F, 0x2D, 0x38, 0x42, 0x4A, 0x4E, 0x50, 0x00, 0x11, 0x22, 0x31, 0x3E, 0x49,
    0x51, 0x56, 0x58,
};

// DATA_0DD0CD: the sign bits per quadrant (bit 0 = +X, bit 1 = +Y).
constexpr uint8_t kFirebarQuadrantSigns[4] = {0x01, 0x03, 0x02, 0x00};
// DATA_0DD0D1: where each segment's row starts inside kFirebarSine. The
// twelfth entry is never reached -- the longest firebar is eleven
// segments, so the highest index this table produces is $5A + 8 = 98.
constexpr uint8_t kFirebarRadiusRow[12] = {0x00, 0x09, 0x12, 0x1B, 0x24, 0x2D,
                                           0x36, 0x3F, 0x48, 0x51, 0x5A, 0x63};
// DATA_0DD0DD: the two extra body points a standing big player is
// checked at, below the first.
constexpr uint8_t kFirebarPlayerProbeOffset[2] = {0x0C, 0x18};

// DATA_0DCB98 / DATA_0DCB9B ($0DCB98, verified against rom/): the X nudge
// each platform variant gets at init.
constexpr uint8_t kPlatformXNudgeLo[3] = {0x08, 0x0C, 0xF8};
constexpr uint8_t kPlatformXNudgeHi[3] = {0x00, 0x00, 0xFF};

// DATA_0DE20A - $01 ($0DE209): the Y offset CODE_0DE20C adds before it
// decides the player has fallen off the bottom of a lift. The original
// indexes from 1, so the leading byte here is never read, and nor is the
// fourth (the next routine's first byte, $A8): a lift's $03A2 is only ever
// 1 or 2 by the time this runs.
constexpr uint8_t kPlatformFallOffset[4] = {0x60, 0x80, 0x00, 0xA8};

// DATA_0FD5C3 / DATA_0FD5E3 / DATA_0FD603 ($0FD5C3 -- this part of bank
// $05 is unshifted, verified byte-exact against rom/): the coin-heaven
// cloud's five tiles and their palettes, four animation frames of eight,
// plus the X offsets the tiles sit at.
constexpr uint8_t kCoinHeavenCloudTiles[32] = {
    0x40, 0x41, 0x41, 0x42, 0x42, 0x00, 0x00, 0x00,
    0x60, 0x61, 0x61, 0x62, 0x62, 0x00, 0x00, 0x00,
    0x42, 0x41, 0x41, 0x40, 0x40, 0x00, 0x00, 0x00,
    0x62, 0x61, 0x61, 0x60, 0x60, 0x00, 0x00, 0x00,
};
constexpr uint8_t kCoinHeavenCloudProperties[32] = {
    0x2A, 0x6A, 0x6A, 0x2A, 0x2A, 0x00, 0x00, 0x00,
    0x2A, 0x6A, 0x6A, 0x2A, 0x2A, 0x00, 0x00, 0x00,
    0x6A, 0x2A, 0x2A, 0x6A, 0x6A, 0x00, 0x00, 0x00,
    0x6A, 0x2A, 0x2A, 0x6A, 0x6A, 0x00, 0x00, 0x00,
};
constexpr uint8_t kCoinHeavenCloudXOffset[5] = {0x00, 0x10, 0x20, 0x30, 0x20};

// DATA_0DB740 ($0DB740, unshifted, verified against rom/): how far the
// springboard's top plate has sunk, per frame of the squash.
// Indexed by $070E - 1 with no mask; $070E keeps counting while a
// freeze skips the squash's reset, so the ROM can read on into the code
// after it -- carried for the few steps a freeze can add.
constexpr uint8_t kSpringboardPlateOffset[12] = {0x08, 0x10, 0x08, 0x00, 0x20, 0xE1,
                                                 0xFD, 0xAD, 0x47, 0x07, 0xD0, 0x61};

// CODE_0DB7FB's two immediates:
// how tall the vine grows -- $60 when the player arrived on one from the
// area below, $90 when they hit a block for it.
constexpr uint8_t kVineHeightFromEntrance = 0x60;
constexpr uint8_t kVineHeightFromBlock = 0x90;
// The climbable tile the vine writes into the Map16 buffer (SMB1's $2A).
constexpr uint8_t kTile_VineClimbable = 0x2F;

// DATA_0DB873 (USA $0DB873 -- bank $03's -8 shifted region, verified
// byte-exact against rom/): the RNG mask the bullet shooters pick a slot
// with, loosened in the second half of the game. $07 is what doubles a
// cannon's rate, which is correct from 5-3 on and wrong before it.
// UseLateStageSpriteBehaviorFlag ($06CC) really is 0 or 1, so two-entry
// tables are right: CODE_0FF784 wipes the whole of page 6 on every level
// load and CODE_0D9E1A's INC then runs at most once. That wipe is the
// load-bearing part -- see ClearRAMPages in GameModes.cpp, whose bound
// applies to page 7 alone.
constexpr uint8_t kBulletShooterRandomMask[2] = {0x0F, 0x07};
constexpr uint8_t kBulletBillLaunchSpeed[2] = {0x18, 0xE8};

// DATA_0DEC37 / DATA_0DEC4B ($0DEC37, verified against rom/): the
// power-up's four tiles per type, and its OAM property.
// SMBLL's table has a fifth row, the poison mushroom's, and its property
// table a fifth entry. Both are indexed by the type unmasked, so type $05
// (which CODE_0DBB8F also walks) reads on: its tiles into the property
// table, its property into CODE_0DEC50's first byte ($AD).
constexpr uint8_t kPowerupTiles[24] = {
    0xE9, 0xEA, 0x78, 0x79, 0xD6, 0xD6, 0xD9, 0xD9,
    0x8D, 0x8D, 0xE4, 0xE4, 0xE9, 0xEA, 0x78, 0x79,
    0x7E, 0x7F, 0x85, 0x86, 0x2C, 0x28, 0x28, 0x2A,
};
constexpr uint8_t kPowerupProperty[6] = {0x2C, 0x28, 0x28, 0x2A, 0x2C, 0xAD};

// DATA_0DC924 / DATA_0DC92A ($0DC924, verified against rom/): where each
// of the six fireworks goes off, relative to the goal object.
constexpr uint8_t kFireworkXOffset[6] = {0x00, 0x30, 0x60, 0x60, 0x00, 0x20};
constexpr uint8_t kFireworkYPosition[6] = {0x60, 0x40, 0x70, 0x40, 0x60, 0x30};
// DATA_0DF52B / DATA_0DF52F ($0DF52B, verified against rom/): the
// firework's tile per frame and the palettes its four corners take.
constexpr uint8_t kFireworkTile[4] = {0x48, 0x4A, 0x4C, 0x4E};
constexpr uint8_t kFireworkPalette[9] = {0x0C, 0x08, 0x0A, 0x0C, 0x08, 0x0A, 0x0C, 0x08, 0x0A};

// DATA_0DC716 / DATA_0DC726 / DATA_0DC732 ($0DC716, verified against
// rom/, USA `else` arm): the flying Cheep-Cheep generator's spawn
// distance from the player, its X speeds and its respawn delay.
constexpr uint8_t kFlyingCheepSpawnDistance[16] = {
    0x80, 0x30, 0x40, 0x80, 0x30, 0x50, 0x50, 0x70,
    0x20, 0x40, 0x80, 0xA0, 0x70, 0x40, 0x90, 0x68,
};
constexpr uint8_t kFlyingCheepXSpeed[12] = {
    0x0E, 0x05, 0x06, 0x0E, 0x1C, 0x20, 0x10, 0x0C, 0x1E, 0x22, 0x18, 0x14,
};
constexpr uint8_t kFlyingCheepRespawnDelay[4] = {0x10, 0x60, 0x20, 0x48};

// DATA_0DC97F / DATA_0DC987 / DATA_0DC98F ($0DC97F, verified against
// rom/): the swimming Cheep-Cheep generator's "which of eight rows is
// still occupied" bits, the Y each row spawns at, and the two Cheep IDs.
constexpr uint8_t kSwimCheepRowBit[8] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
constexpr uint8_t kSwimCheepRowY[8] = {0x40, 0x30, 0x90, 0x50, 0x20, 0x60, 0xA0, 0x70};
constexpr uint8_t kSwimCheepID[2] = {kSpriteID_GreenSwimmingCheepCheep,
                                     kSpriteID_RedSwimmingCheepCheep};

// DATA_0DC851: the four heights Bowser's fire and a generated Cheep can
// come in at. Shared with SpritesBowser.cpp through kGeneratorSpawnY.
constexpr uint8_t kGeneratorSpawnY[4] = {0x90, 0x80, 0x70, 0x90};
// DATA_0DC855: which way a generated sprite drifts to reach that height.
constexpr uint8_t kGeneratorDriftSpeed[2] = {0xFF, 0x01};

// The 0-8 triangle wave CODE_0DD23C folds the 32-step angle into.
uint8_t FoldFirebarAngle(uint8_t angle) {
    uint8_t folded = static_cast<uint8_t>(angle & 0x0F);
    if (folded >= 0x09) {
        folded = static_cast<uint8_t>((folded ^ 0x0F) + 0x01);
    }
    return folded;
}

} // namespace

uint16_t Game::StripeIndex() const {
    return bus_.Read16(kStripeImageUploadIndex);
}

void Game::SetStripeIndex(uint16_t index) {
    bus_.Write16(kStripeImageUploadIndex, index);
}

// ---------------------------------------------------------------------------
// CODE_0DC827: the long firebar and Bowser both need a second sprite slot
// to hang their extra OAM entries off. The partner is marked with the
// owner's slot number plus bit 7 so nothing else claims it, and its
// number is left in $06CF.
// ---------------------------------------------------------------------------

void Game::AllocatePartnerSprite(uint8_t slot) {
    uint8_t partner = 0x00;
    while (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, partner) != 0) {
        ++partner;
    }
    WriteRam(kRAM_PartnerSpriteSlot, partner);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, partner, static_cast<uint8_t>(slot | 0x80));
    SlotWrite(kRAM_NorSpr_XPosHi, partner, SlotRead(kRAM_NorSpr_XPosHi, slot));
    SlotWrite(kRAM_NorSpr_XPosLo, partner, SlotRead(kRAM_NorSpr_XPosLo, slot));
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_YPosHi, partner, 0x01);
    SlotWrite(kRAM_NorSpr_YPosLo, partner, SlotRead(kRAM_NorSpr_YPosLo, slot));
}

// ---------------------------------------------------------------------------
// The firebars' initialization (CODE_0DC6E7 and the one that shares its
// tail). The long one takes a partner slot first, because eleven
// segments do not fit in six OAM entries. IDs $20-$22, the stationary
// firebars, have no initialization at all -- they share CODE_0DC54B's RTS
// and so never get a turn rate.
// ---------------------------------------------------------------------------

void Game::InitFirebar(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_LargeClockwiseFirebar) {
        AllocatePartnerSprite(slot);
    }
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
    const uint8_t index = static_cast<uint8_t>(id - kSpriteID_SlowClockwiseFirebar);
    SlotWrite(kRAM_NorSpr_FirebarSpeed, slot, kFirebarSpeed[index]);
    SlotWrite(kRAM_NorSpr_Table0203, slot, kFirebarDirection[index]);
    // The firebar's centre sits four pixels into its block.
    SlotWrite(kRAM_NorSpr_YPosLo, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 0x04));
    bool carry = false;
    SlotWrite(kRAM_NorSpr_XPosLo, slot,
              AddWithCarry(SlotRead(kRAM_NorSpr_XPosLo, slot), 0x04, carry));
    SlotWrite(kRAM_NorSpr_XPosHi, slot,
              AddWithCarry(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry));
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x03);  // CODE_0DCB06
}

// ---------------------------------------------------------------------------
// CODE_0DD7E4: turn the firebar. $5E/$A1 (the sprite's X and Y speed
// bytes) are reused as a 16-bit angle accumulator and $0203 says which
// way it winds; the return value is the accumulator's high byte.
// ---------------------------------------------------------------------------

uint8_t Game::AdvanceFirebarAngle(uint8_t slot, uint8_t speed) {
    bool carry;
    if (SlotRead(kRAM_NorSpr_Table0203, slot) == 0) {
        carry = false;
        SlotWrite(kRAM_NorSpr_XSpeed, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_XSpeed, slot), speed, carry));
        return AddWithCarry(SlotRead(kRAM_NorSpr_YSpeed, slot), 0x00, carry);
    }
    carry = true;
    SlotWrite(kRAM_NorSpr_XSpeed, slot,
              SubWithBorrow(SlotRead(kRAM_NorSpr_XSpeed, slot), speed, carry));
    return SubWithBorrow(SlotRead(kRAM_NorSpr_YSpeed, slot), 0x00, carry);
}

// ---------------------------------------------------------------------------
// CODE_0DD23C: one 32-step angle into an X offset, a Y offset and the
// quadrant's two sign bits. The Y offset is the same table read a
// quarter-turn along.
// ---------------------------------------------------------------------------

void Game::DecomposeFirebarAngle(uint8_t angle, uint8_t segment, uint8_t& dx, uint8_t& dy,
                                 uint8_t& signs) {
    const uint8_t row = kFirebarRadiusRow[segment];
    dx = kFirebarSine[row + FoldFirebarAngle(angle)];
    dy = kFirebarSine[row + FoldFirebarAngle(static_cast<uint8_t>(angle + 0x08))];
    signs = kFirebarQuadrantSigns[(angle >> 3) & 0x03];
}

// ---------------------------------------------------------------------------
// CODE_0DD0DF: the firebar's whole frame. It is the only sprite that
// draws itself tile by tile out of its own main routine, and the only one
// that runs its own player-contact test once per tile.
// ---------------------------------------------------------------------------

void Game::FirebarMain(uint8_t slot) {
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);  // CODE_0DFDE1
    if ((SlotRead(kTblOffscreenBits, 0x01) & 0x08) != 0) {
        return;
    }
    if (freezeSpritesTimer_ == 0) {
        const uint8_t turned = AdvanceFirebarAngle(slot, SlotRead(kRAM_NorSpr_FirebarSpeed, slot));
        SlotWrite(kRAM_NorSpr_YSpeed, slot, static_cast<uint8_t>(turned & 0x1F));
    }
    uint8_t angle = SlotRead(kRAM_NorSpr_YSpeed, slot);
    // The long firebar skips the two angles where its far end would sit
    // exactly on a block edge.
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) >= kSpriteID_LargeClockwiseFirebar &&
        (angle == 0x08 || angle == 0x18)) {
        angle = static_cast<uint8_t>(angle + 0x01);
        SlotWrite(kRAM_NorSpr_YSpeed, slot, angle);
    }
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);  // CODE_0DFD4F
    // The disassembly's own CODE_0DD23C call at this point is dead:
    // CODE_0DFD4F has already clobbered A, and the loop below recomputes
    // $01-$03 before anything reads them.

    const uint8_t centreY = SlotRead(kTblScreenY, 0x01);
    const uint8_t centreX = SlotRead(kTblScreenXLo, 0x01);
    uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
    bus_.Write8(kSpriteOAMBase + oam + 1, centreY);
    bus_.Write8(kSpriteOAMBase + oam, centreX);
    // CODE_0DD1B5 for the ball at the centre. $06/$07 hold its screen
    // position while the contact test runs, and $06 comes back as the
    // next OAM entry.
    oam = DrawFirebarTileAndTestPlayer(oam, centreX, centreY);

    const uint8_t length =
        SlotRead(kRAM_NorSpr_SpriteID, slot) >= kSpriteID_LargeClockwiseFirebar ? 0x0B : 0x05;
    for (uint8_t segment = 0; segment < length; ++segment) {
        uint8_t dx = 0;
        uint8_t dy = 0;
        uint8_t signs = 0;
        DecomposeFirebarAngle(angle, segment, dx, dy, signs);
        oam = DrawFirebarSegment(oam, dx, dy, signs);
        if (segment == 0x04) {
            // Out of this slot's six OAM entries: carry on in the
            // partner slot's block.
            const uint8_t partner = ReadRam(kRAM_PartnerSpriteSlot);
            oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + partner));
        }
    }
}

// CODE_0DD15A: place one segment's tile, then fall into CODE_0DD1B5.
uint32_t Game::DrawFirebarSegment(uint32_t oam, uint8_t dx, uint8_t dy, uint8_t signs) {
    const uint8_t centreX = SlotRead(kTblScreenXLo, 0x01);
    const uint8_t centreY = SlotRead(kTblScreenY, 0x01);

    uint8_t offset = dx;
    if ((signs & 0x01) == 0) {
        offset = static_cast<uint8_t>((offset ^ 0xFF) + 0x01);
    }
    const uint8_t tileX = static_cast<uint8_t>(offset + centreX);
    bus_.Write8(kSpriteOAMBase + oam, tileX);

    // More than $59 pixels of screen away means the segment has wrapped
    // round the edge, so its tile is parked instead.
    const uint8_t distance = tileX >= centreX ? static_cast<uint8_t>(tileX - centreX)
                                              : static_cast<uint8_t>(centreX - tileX);
    uint8_t tileY;
    if (distance >= 0x59 || centreY == 0xF8) {
        tileY = 0xF8;
    } else {
        uint8_t yOffset = dy;
        if ((signs & 0x02) == 0) {
            yOffset = static_cast<uint8_t>((yOffset ^ 0xFF) + 0x01);
        }
        tileY = static_cast<uint8_t>(yOffset + centreY);
    }
    bus_.Write8(kSpriteOAMBase + oam + 1, tileY);
    bus_.Write8(kSpriteOAMSizeBase + oam, tileY >= 0xF0 ? 0x01 : 0x00);
    return DrawFirebarTileAndTestPlayer(oam, tileX, tileY);
}

// CODE_0DD1B5: the tile itself (CODE_0DF47B) plus the player-contact test
// this one fireball makes. The return value is the next OAM entry, which
// is what the original leaves in $06.
uint32_t Game::DrawFirebarTileAndTestPlayer(uint32_t oam, uint8_t tileX, uint8_t tileY) {
    // CODE_0DF47B: a two-frame flicker whose mirroring flips every fourth
    // frame.
    const uint8_t phase = static_cast<uint8_t>(frameCounter_ >> 2);
    bus_.Write8(kSpriteOAMBase + oam + 2, static_cast<uint8_t>((phase & 0x01) ^ 0xBE));
    bus_.Write8(kSpriteOAMBase + oam + 3, (phase & 0x02) != 0 ? 0xF8 : 0x38);

    if (timers0788_[kTimerStarPower] == 0 && freezeSpritesTimer_ == 0 && playerYPosHi_ == 0x01) {
        uint8_t probe = 0x00;
        const uint8_t playerY = playerYPosLo_;
        uint8_t y = playerY;
        if (playerCurrentSize_ != 0 || playerIsDuckingFlag_ != 0) {
            probe = 0x02;  // small, or ducking: only the feet are tested
            y = static_cast<uint8_t>(y + 0x18);
        }
        for (;;) {
            uint8_t delta = static_cast<uint8_t>(y - tileY);
            if (IsNegative(delta)) {
                delta = static_cast<uint8_t>((delta ^ 0xFF) + 0x01);
            }
            if (delta < 0x08 && tileX < 0xF0) {
                const uint8_t playerX = static_cast<uint8_t>(ReadRam(kTblScreenXLo) + 0x04);
                uint8_t across = static_cast<uint8_t>(playerX - tileX);
                if (IsNegative(across)) {
                    across = static_cast<uint8_t>((across ^ 0xFF) + 0x01);
                }
                if (across < 0x08) {
                    // CODE_0DD21A: burnt. SMBLL writes the knock direction
                    // to the firebar's own facing (`LDX $9E / STA $47,x`,
                    // where SMB1 wrote slot 0's), then calls CODE_0DDE82
                    // with X = 0.
                    SlotWrite(kRAM_NorSpr_Facing, static_cast<uint8_t>(unknownRAM009E_),
                              playerX >= tileX ? 0x01 : 0x02);
                    HurtPlayerFromSprite(0x00);
                    break;
                }
            }
            if (probe == 0x02) {
                break;
            }
            y = static_cast<uint8_t>(playerY + kFirebarPlayerProbeOffset[probe]);
            ++probe;
        }
    }
    return oam + 4;
}

// ---------------------------------------------------------------------------
// The girder platforms and lifts. Seven platform variants share
// CODE_0DCCAB's frame and split at DATA_0DCCDC; the two lifts share
// CODE_0DCC93's, which is a different shape because a lift is two rows of
// three tiles and has no behaviour of its own beyond falling.
// ---------------------------------------------------------------------------

// CODE_0DCB9E: nudge the sprite's X by one of three signed offsets.
void Game::NudgePlatformX(uint8_t slot, uint8_t index) {
    bool carry = false;
    SlotWrite(kRAM_NorSpr_XPosLo, slot,
              AddWithCarry(SlotRead(kRAM_NorSpr_XPosLo, slot), kPlatformXNudgeLo[index], carry));
    SlotWrite(kRAM_NorSpr_XPosHi, slot,
              AddWithCarry(SlotRead(kRAM_NorSpr_XPosHi, slot), kPlatformXNudgeHi[index], carry));
}

// CODE_0DCB5B: a platform is six tiles wide in the overworld and four in
// a castle or once the second half of the game's behaviour is on.
void Game::FinishPlatformInit(uint8_t slot) {
    uint8_t hitbox = 0x05;
    if (currentLevelType_ != 0x03 && useLateStageSpriteBehaviorFlag_ == 0) {
        hitbox = 0x06;
    }
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, hitbox);
}

// CODE_0DCB0C: the two
// halves of a pulley pair find each other through $03A0. The first one to
// initialize leaves its own slot there and takes $FF (bit 7 set, so its
// main routine does nothing); the second reads the first's slot as its
// partner and puts $FF back.
void Game::InitPulleyGirderPlatform(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_YPosLo, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - 0x02));
    if (useLateStageSpriteBehaviorFlag_ == 0) {
        NudgePlatformX(slot, 0x02);
    }
    uint8_t next = 0xFF;
    const uint8_t pending = ReadRam(kRAM_PulleyPartnerSlot);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, pending);
    if (IsNegative(pending)) {
        next = slot;
    }
    WriteRam(kRAM_PulleyPartnerSlot, next);
    SlotWrite(kRAM_NorSpr_Facing, slot, 0x00);
    NudgePlatformX(slot, 0x00);
    InitWeighedDownGirderPlatform(slot);
}

// CODE_0DCB31
void Game::InitWeighedDownGirderPlatform(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_RiderSlot, slot, 0xFF);
    ClearSpriteYSpeed(slot);  // CODE_0DCB58
    FinishPlatformInit(slot);
}

// CODE_0DCB39
void Game::InitHorizontalGirderPlatform(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
    ClearSpriteYSpeed(slot);
    FinishPlatformInit(slot);
}

// CODE_0DCB40: the
// sprite's Y in the level data is really the travel distance, signed.
void Game::InitVerticalGirderPlatform(uint8_t slot) {
    uint8_t distance = SlotRead(kRAM_NorSpr_YPosLo, slot);
    uint8_t centre = 0x40;
    if (IsNegative(distance)) {
        distance = static_cast<uint8_t>((distance ^ 0xFF) + 0x01);
        centre = 0xC0;
    }
    SlotWrite(kRAM_NorSpr_SubXPos, slot, distance);
    SlotWrite(kRAM_NorSpr_XSpeed, slot,
              static_cast<uint8_t>(centre + SlotRead(kRAM_NorSpr_YPosLo, slot)));
    ClearSpriteYSpeed(slot);
    FinishPlatformInit(slot);
}

// CODE_0DCB6E/CODE_0DCB74: a screen-wrapping platform is a lift that gets the
// platform's own hitbox.
void Game::InitScreenWrappingUpPlatform(uint8_t slot) {
    InitUpMovingLift(slot);
    FinishPlatformInit(slot);
}

void Game::InitScreenWrappingDownPlatform(uint8_t slot) {
    InitDownMovingLift(slot);
    FinishPlatformInit(slot);
}

// CODE_0DCB7A
void Game::InitUpMovingLift(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_SubYSpeed, slot, 0x10);
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xFF);
    FinishLiftInit(slot);
}

// CODE_0DCB86 (the disassembly labels it 02D, but it is ID $2C)
void Game::InitDownMovingLift(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_SubYSpeed, slot, 0xF0);
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
    FinishLiftInit(slot);
}

// CODE_0DCB8D
void Game::FinishLiftInit(uint8_t slot) {
    NudgePlatformX(slot, 0x01);
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x04);
}

// ---------------------------------------------------------------------------
// CODE_0DCC93: the two lifts' frame.
// ---------------------------------------------------------------------------

void Game::GirderLiftMain(uint8_t slot) {
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    SpriteHitboxFromOffscreenBits(slot, 0x08, 0x04);  // CODE_0DE951
    LiftRiderCheck(slot);                             // CODE_0DE16E
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    DrawGirderLift(slot);                             // CODE_0DF5A2
    MovePlatformVertically(slot);                     // CODE_0DDAD1
    CarryPlayerWithLift(slot);
    CullSpriteOffCamera(slot);
}

// ---------------------------------------------------------------------------
// CODE_0DCCAB: the seven platform variants' frame.
// ---------------------------------------------------------------------------

void Game::GirderPlatformMain(uint8_t slot) {
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    PlatformHitbox(slot);                             // CODE_0DE980
    PlatformRiderCheck(slot);                         // CODE_0DE137
    if (freezeSpritesTimer_ == 0) {
        DispatchGirderPlatform(slot);                 // CODE_0DCCC8
    }
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    DrawGirderPlatform(slot);                         // CODE_0DEBA6
    CullSpriteOffCamera(slot);
}

// CODE_0DCCC8 -> DATA_0DCCDC
void Game::DispatchGirderPlatform(uint8_t slot) {
    switch (SlotRead(kRAM_NorSpr_SpriteID, slot)) {
        case kSpriteID_PulleyGirderPlatform:                  // CODE_0DD807
            PulleyPlatformMain(slot);
            break;
        case kSpriteID_VerticalMovingGirderPlatform:          // CODE_0DDA4C
            VerticalPlatformMain(slot);
            break;
        case kSpriteID_ScreenWrappingUpMovingGirderPlatform:  // CODE_0DDACB
        case kSpriteID_ScreenWrappingDownMovingGirderPlatform:
            ScreenWrappingPlatformMain(slot);
            break;
        case kSpriteID_HorizontalMovingGirderPlatform:        // CODE_0DDA82
            HorizontalPlatformMain(slot);
            break;
        case kSpriteID_WeighedDownGirderPlatform:             // CODE_0DDAAD
            WeighedDownPlatformMain(slot);
            break;
        case kSpriteID_RightMovingGirderPlatform:             // CODE_0DDAB9
            RightMovingPlatformMain(slot);
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// CODE_0DE980 / CODE_0DE137 / CODE_0DE16E / CODE_0DE1AF: the platform half
// of the player's collision. A platform's hitbox is built from the
// distance-from-camera test rather than the offscreen mask, and the
// "player is standing on me" answer goes into $03A2,x, which the movement
// routines then read to decide whether to drag the player along.
// ---------------------------------------------------------------------------

// CODE_0DE980
void Game::PlatformHitbox(uint8_t slot) {
    if (ComputeHorizontalOffscreenBits(static_cast<uint8_t>(slot + 1)) >= 0xFE) {
        BlankSpriteHitbox(slot);
        return;
    }
    BuildSpriteHitbox(slot);
}

// CODE_0DE137
void Game::PlatformRiderCheck(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_RiderSlot, slot, 0xFF);
    if (freezeSpritesTimer_ != 0) {
        return;
    }
    if (IsNegative(SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot))) {
        return;
    }
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_PulleyGirderPlatform) {
        // A pulley pair is one sprite as far as the player is concerned,
        // so the partner half is tested first and can claim $03A2.
        PlatformRiderTest(slot, SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot));
    }
    PlatformRiderTest(slot, slot);
}

// CODE_0DE151
void Game::PlatformRiderTest(uint8_t owner, uint8_t tested) {
    if (SpriteIsFullyOffscreen()) {
        return;
    }
    const uint8_t table = static_cast<uint8_t>(tested + 1);
    // The original stashes the tested sprite's Y in $00 here, which only
    // the lift path (CODE_0DE16E) ever reads back.
    if (!HitboxesOverlap(0x00, table)) {
        return;
    }
    ResolvePlayerOnPlatform(owner, tested, table, 0x00);
}

// CODE_0DE16E: a lift is tested twice, the second time against a hitbox
// shifted a half-screen down, and $00 (2 then 1) records which half was
// hit so CODE_0DE20C can offset the player back onto it.
void Game::LiftRiderCheck(uint8_t slot) {
    if (freezeSpritesTimer_ != 0) {
        return;
    }
    SlotWrite(kRAM_NorSpr_RiderSlot, slot, 0x00);
    if (SpriteIsFullyOffscreen()) {
        return;
    }
    const uint8_t table = static_cast<uint8_t>(slot + 1);
    const uint16_t hitbox = static_cast<uint16_t>(kTblHitboxLeft + table * 4);
    for (uint8_t half = 0x02; half != 0; --half) {
        // CODE_0DE251's own test: bit 1 of the sprite's offscreen nibble.
        if ((SlotRead(kTblOffscreenBits, 0x01) & 0x02) != 0) {
            return;
        }
        if (ReadRam(static_cast<uint16_t>(hitbox + 1)) >= 0x20 && HitboxesOverlap(0x00, table)) {
            ResolvePlayerOnPlatform(slot, slot, table, half);
            return;
        }
        // Two passes of +$80 leave the hitbox where it started, so only an
        // early exit above leaves it shifted.
        WriteRam(static_cast<uint16_t>(hitbox + 1),
                 static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(hitbox + 1)) + 0x80));
        WriteRam(static_cast<uint16_t>(hitbox + 3),
                 static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(hitbox + 3)) + 0x80));
    }
}

// CODE_0DE1AF
void Game::ResolvePlayerOnPlatform(uint8_t owner, uint8_t tested, uint8_t table, uint8_t half) {
    const uint16_t sprite = static_cast<uint16_t>(kTblHitboxLeft + table * 4);
    const uint16_t player = kTblHitboxLeft;

    bool carry = true;
    // The platform's underside against the player's head: stop a rising
    // player dead.
    if (SubWithBorrow(ReadRam(static_cast<uint16_t>(sprite + 3)),
                      ReadRam(static_cast<uint16_t>(player + 1)), carry) < 0x04 &&
        IsNegative(playerYSpeed_)) {
        playerYSpeed_ = 0x01;
    }
    carry = true;
    if (SubWithBorrow(ReadRam(static_cast<uint16_t>(player + 3)),
                      ReadRam(static_cast<uint16_t>(sprite + 1)), carry) < 0x06 &&
        !IsNegative(playerYSpeed_)) {
        // Landed on top. A lift records which of its two halves; anything
        // else records the slot itself.
        const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, tested);
        const uint8_t rider = (id == kSpriteID_UpMovingGirderPlatformLift ||
                               id == kSpriteID_DownMovingGirderPlatformLift)
                                  ? half
                                  : tested;
        SlotWrite(kRAM_NorSpr_RiderSlot, owner, rider);
        playerCurrentPhysicsType_ = 0x00;
        return;
    }

    // CODE_0DE1E8: a side hit. Which side decides which way out, and the
    // second subtraction is the original's `CLC : SBC` (a borrow in).
    carry = true;
    uint8_t side = 0x01;
    bool push = true;
    if (SubWithBorrow(ReadRam(static_cast<uint16_t>(player + 2)), ReadRam(sprite), carry) >= 0x08) {
        side = 0x02;
        carry = false;
        if (SubWithBorrow(ReadRam(static_cast<uint16_t>(sprite + 2)), ReadRam(player), carry) >=
            0x09) {
            push = false;
        }
    }
    scratch00_ = side;
    if (push) {
        PushPlayerOutOfWall();  // CODE_0DE614
    }
}

// CODE_0DE20C / CODE_0DE21B: put the player on top of the sprite. The
// $03A2 value a lift stores picks the half-screen offset, and a lift
// whose row has wrapped to Y 0 drops the player out of the level instead.
void Game::SnapPlayerToPlatformHalf(uint8_t slot, uint8_t half) {
    bool carry = false;
    const uint8_t y = AddWithCarry(SlotRead(kRAM_NorSpr_YPosLo, slot),
                                  kPlatformFallOffset[half & 0x03], carry);
    if (y == 0x00) {
        playerYPosHi_ = 0x02;
        return;
    }
    SnapPlayerToY(slot, y);
}

void Game::SnapPlayerToPlatform(uint8_t slot) {
    SnapPlayerToY(slot, SlotRead(kRAM_NorSpr_YPosLo, slot));
}

// CODE_0DE21E
void Game::SnapPlayerToY(uint8_t slot, uint8_t y) {
    if (playerCurrentState_ == 0x0B) {
        return;
    }
    const uint8_t high = SlotRead(kRAM_NorSpr_YPosHi, slot);
    if (high != 0x01) {
        return;
    }
    bool carry = true;
    playerYPosLo_ = SubWithBorrow(y, 0x20, carry);
    playerYPosHi_ = SubWithBorrow(high, 0x00, carry);
    if (playerYPosHi_ == 0x00) {
        // SMBLL: a player the snap leaves on Y page 0 is let go.
        SlotWrite(kRAM_NorSpr_RiderSlot, slot, 0x00);
        playerCurrentPhysicsType_ = 0x01;
    }
    playerYSpeed_ = 0x00;
    playerSubYSpeed_ = 0x00;
}

// ---------------------------------------------------------------------------
// The platform behaviours of DATA_0DCCDC.
// ---------------------------------------------------------------------------

// CODE_0DDAD6: the plain "fall by my Y speed" step.
void Game::MovePlatformVertically(uint8_t slot) {
    if (freezeSpritesTimer_ != 0) {
        return;
    }
    bool carry = false;
    SlotWrite(kRAM_NorSpr_SubYPos, slot,
              AddWithCarry(SlotRead(kRAM_NorSpr_SubYPos, slot),
                           SlotRead(kRAM_NorSpr_SubYSpeed, slot), carry));
    SlotWrite(kRAM_NorSpr_YPosLo, slot,
              AddWithCarry(SlotRead(kRAM_NorSpr_YPosLo, slot),
                           SlotRead(kRAM_NorSpr_YSpeed, slot), carry));
}

// CODE_0DDAEE: the lift's half of dragging the player.
void Game::CarryPlayerWithLift(uint8_t slot) {
    const uint8_t rider = SlotRead(kRAM_NorSpr_RiderSlot, slot);
    if (rider == 0x00 || rider == 0xFF) {
        return;
    }
    SnapPlayerToPlatformHalf(slot, rider);
}

// CODE_0DDA79: the platforms' half of the same thing.
void Game::CarryPlayerOnPlatformTop(uint8_t slot) {
    if (IsNegative(SlotRead(kRAM_NorSpr_RiderSlot, slot))) {
        return;
    }
    SnapPlayerToPlatform(slot);
}

// CODE_0DDACB
void Game::ScreenWrappingPlatformMain(uint8_t slot) {
    MovePlatformVertically(slot);
    CarryPlayerOnPlatformTop(slot);
}

// CODE_0DBF56 / CODE_0DBF5A: the platforms' gravity. The weighed-down
// platform accelerates almost twice as fast as the rest.
void Game::PlatformGravity(uint8_t slot, uint8_t applyFriction) {
    const uint8_t accel =
        SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_WeighedDownGirderPlatform ? 0x09 : 0x05;
    UpdateYPosition(static_cast<uint8_t>(slot + 1), applyFriction, accel, 0x0A, 0x03);
}

// CODE_0DDA4C: the platform that drifts up and down between two limits.
void Game::VerticalPlatformMain(uint8_t slot) {
    if (SlotRead(kRAM_NorSpr_YSpeed, slot) == 0 && SlotRead(kRAM_NorSpr_SubYSpeed, slot) == 0) {
        SlotWrite(kRAM_NorSpr_SubYPos, slot, 0x00);
        if (SlotRead(kRAM_NorSpr_YPosLo, slot) < SlotRead(kRAM_NorSpr_SubXPos, slot)) {
            if ((frameCounter_ & 0x07) == 0) {
                SlotWrite(kRAM_NorSpr_YPosLo, slot,
                          static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 1));
            }
            CarryPlayerOnPlatformTop(slot);
            return;
        }
    }
    // CODE_0DDA69
    if (SlotRead(kRAM_NorSpr_YPosLo, slot) >= SlotRead(kRAM_NorSpr_XSpeed, slot)) {
        PlatformGravity(slot, 0x01);
    } else {
        PlatformGravity(slot, 0x00);
    }
    CarryPlayerOnPlatformTop(slot);
}

// CODE_0DDA8F: drag the player the same distance the platform moved.
void Game::CarryPlayerHorizontally(uint8_t displacement) {
    bool carry = false;
    playerXPosLo_ = AddWithCarry(playerXPosLo_, displacement, carry);
    if (IsNegative(displacement)) {
        playerXPosHi_ = SubWithBorrow(playerXPosHi_, 0x00, carry);
    } else {
        playerXPosHi_ = AddWithCarry(playerXPosHi_, 0x00, carry);
    }
    WriteRam(kRAM_PlatformCarriedPlayerDir, displacement);
}

// CODE_0DDA82
void Game::HorizontalPlatformMain(uint8_t slot) {
    ParakoopaAccelerate(slot, 0x0E);
    const uint8_t displacement = ParakoopaMoveHorizontally(slot);
    if (IsNegative(SlotRead(kRAM_NorSpr_RiderSlot, slot))) {
        return;
    }
    CarryPlayerHorizontally(displacement);
    SnapPlayerToPlatform(slot);
}

// CODE_0DDAAD: the platform that sinks under the player's weight.
void Game::WeighedDownPlatformMain(uint8_t slot) {
    if (IsNegative(SlotRead(kRAM_NorSpr_RiderSlot, slot))) {
        return;
    }
    ApplySpriteGravity(slot, 0x7F, 0x02);  // CODE_0DBF29
    SnapPlayerToPlatform(slot);
}

// CODE_0DDAB9: the platform that only starts moving right once someone
// stands on it -- and then keeps its speed for good.
void Game::RightMovingPlatformMain(uint8_t slot) {
    const uint8_t displacement = MoveSpriteHorizontally(slot);
    if (IsNegative(SlotRead(kRAM_NorSpr_RiderSlot, slot))) {
        return;
    }
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x10);
    CarryPlayerHorizontally(displacement);
    SnapPlayerToPlatform(slot);
}

// ---------------------------------------------------------------------------
// CODE_0DD807: the pulley pair. Only the second half of a pair runs this
// -- the first's status flags are $FF, whose bit 7 makes it return at
// once -- and it drives both halves, mirroring every pixel one moves onto
// the other and rewriting the two ropes' tilemap columns as it goes.
// ---------------------------------------------------------------------------

void Game::PulleyPlatformMain(uint8_t slot) {
    if (SlotRead(kRAM_NorSpr_YPosHi, slot) == 0x03) {
        EraseSprite(slot);
        return;
    }
    const uint8_t flags = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    if (IsNegative(flags)) {
        return;
    }
    const uint8_t partner = flags;
    if (SlotRead(kRAM_NorSpr_SpriteID, partner) != kSpriteID_PulleyGirderPlatform) {
        return;  // SMBLL: only a partner that is itself a pulley half
    }
    const uint8_t rider = SlotRead(kRAM_NorSpr_RiderSlot, slot);
    if (SlotRead(kRAM_NorSpr_Facing, slot) != 0) {
        PulleyPlatformFalling(slot, partner);
        return;
    }
    // CODE_0DD829: either half hitting the top of its travel snaps back,
    // unless the player is on the one that hit -- then the rope snaps.
    if (0x2D >= SlotRead(kRAM_NorSpr_YPosLo, slot)) {
        if (partner == rider) {
            PulleyRopeSnaps(slot, partner);
            return;
        }
        SlotWrite(kRAM_NorSpr_YPosLo, slot, 0x2D + 0x02);
        StopPulleyPair(slot, partner, 0x2D + 0x02); // A is still $2F
        return;
    }
    if (0x2D >= SlotRead(kRAM_NorSpr_YPosLo, partner)) {
        if (slot == rider) {
            PulleyRopeSnaps(slot, partner);
            return;
        }
        SlotWrite(kRAM_NorSpr_YPosLo, partner, 0x2D + 0x02);
        StopPulleyPair(slot, partner, 0x2D + 0x02); // A is still $2F
        return;
    }

    // CODE_0DD852
    const uint8_t startY = SlotRead(kRAM_NorSpr_YPosLo, slot);
    bool stopped = false;
    if (IsNegative(rider)) {
        // Nobody aboard: creep back towards a standstill.
        bool carry = false;
        const uint8_t low = AddWithCarry(SlotRead(kRAM_NorSpr_SubYSpeed, slot), 0x05, carry);
        const uint8_t high = AddWithCarry(SlotRead(kRAM_NorSpr_YSpeed, slot), 0x00, carry);
        if (IsNegative(high)) {
            PlatformGravity(slot, 0x00);
        } else if (high != 0x00) {
            PlatformGravity(slot, 0x01);
        } else if (low < 0x0B) {
            StopPulleyPair(slot, partner, low); // `LDA $00` -- A is the low sum
            stopped = true;
        } else {
            PlatformGravity(slot, 0x01);
        }
    } else if (rider == slot) {
        PlatformGravity(slot, 0x00);
    } else {
        PlatformGravity(slot, 0x01);
    }
    (void)stopped;

    // CODE_0DD886: whatever this half moved, the other half moves the
    // opposite way.
    const uint8_t link = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    bool carry = true;
    const uint8_t moved = SubWithBorrow(startY, SlotRead(kRAM_NorSpr_YPosLo, slot), carry);
    carry = false;
    SlotWrite(kRAM_NorSpr_YPosLo, link,
              AddWithCarry(moved, SlotRead(kRAM_NorSpr_YPosLo, link), carry));
    const uint8_t riderNow = SlotRead(kRAM_NorSpr_RiderSlot, slot);
    if (!IsNegative(riderNow)) {
        SnapPlayerToPlatform(riderNow);
    }

    // CODE_0DD89D
    if (SlotRead(kRAM_NorSpr_YSpeed, slot) == 0 && SlotRead(kRAM_NorSpr_SubYSpeed, slot) == 0) {
        return;
    }
    const uint8_t ySpeed = SlotRead(kRAM_NorSpr_YSpeed, slot);
    QueuePulleyRopeStripe(slot, ySpeed, (ySpeed & 0x80) == 0);
    const uint8_t other = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    QueuePulleyRopeStripe(other, static_cast<uint8_t>(ySpeed ^ 0xFF), (ySpeed & 0x80) != 0, true);
}

// CODE_0DDA11: the player rode one half all the way up, so the rope
// snaps. `TYX` hands the partner to CODE_0DFDE1 only -- that routine ends
// `LDX $9E` -- so the score, the facing flag that sends this slot into
// CODE_0DDA34's fall next frame, and CODE_0DC5E1's speed clear all land
// on the running slot. CODE_0DFDE1 also returns Y = 1 (CODE_0DDFC3 keeps
// it), and A holds the 1 just stored to $47: so CODE_0DDA2A's
// `STA $00A1,y / STA $043D,y` sets *sprite slot 1's* speeds to 1 and
// leaves the partner alone (until 2026-09-24 the port zeroed the partner).
void Game::PulleyRopeSnaps(uint8_t slot, uint8_t partner) {
    ComputeOffscreenFlags(static_cast<uint8_t>(partner + 1), 0x01);
    SetScoreSprite(slot, 0x06);
    SlotWrite(kRAM_ScoreSpr_XPosLo, slot, ReadRam(kTblScreenXLo));
    SlotWrite(kRAM_ScoreSpr_YPosLo, slot, playerYPosLo_);
    SlotWrite(kRAM_NorSpr_Facing, slot, 0x01);
    (void)partner;
    StopPulleyPair(slot, 0x01, 0x01);  // CODE_0DDA2A with Y = 1, A = 1
}

// CODE_0DDA2A: `JSR CODE_0DC5E1 / STA $00A1,y / STA $043D,y`. SMBLL's
// CODE_0DC5E1 is two STZs and leaves A alone, so the Y slot's speeds get
// whatever A held on the way in -- not 0, as SMB1's `LDA #$00` version
// gives (until 2026-09-24 the port stored 0 here too).
void Game::StopPulleyPair(uint8_t slot, uint8_t target, uint8_t a) {
    ClearSpriteYSpeed(slot);
    SlotWrite(kRAM_NorSpr_YSpeed, target, a);
    SlotWrite(kRAM_NorSpr_SubYSpeed, target, a);
}

// CODE_0DDA34
void Game::PulleyPlatformFalling(uint8_t slot, uint8_t partner) {
    // SMBLL drops SMB1's `LDA status,x / BPL` test: both halves fall.
    ApplySpriteGravity(slot, 0x20, 0x03);  // CODE_0DBF0E
    ApplySpriteGravity(partner, 0x20, 0x03);
    const uint8_t rider = SlotRead(kRAM_NorSpr_RiderSlot, slot);
    if (!IsNegative(rider)) {
        SnapPlayerToPlatform(rider);
    }
}

// ---------------------------------------------------------------------------
// CODE_0DD9BC and the two stripe writes under CODE_0DD8AA: the rope a
// pulley platform hangs from is BG1 tiles, so every pixel it moves has to
// be pushed into VRAM as a stripe image.
// ---------------------------------------------------------------------------

// CODE_0DD9BC: which tilemap word the rope's next tile belongs in.
uint16_t Game::ComputePulleyRopeAddress(uint8_t slot, uint8_t sign) {
    bool carry = false;
    uint8_t x = AddWithCarry(SlotRead(kRAM_NorSpr_XPosLo, slot), 0x08, carry);
    if (useLateStageSpriteBehaviorFlag_ == 0) {
        carry = false;
        x = AddWithCarry(x, 0x10, carry);
    }
    const uint8_t xHigh = AddWithCarry(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry);

    // `PLA / BPL CODE_0DD9E6`: the eight-pixel step is for a negative
    // sign (the half moving up).
    uint8_t tileY = SlotRead(kRAM_NorSpr_YPosLo, slot);
    if (IsNegative(sign)) {
        tileY = static_cast<uint8_t>(tileY + 0x08);
    }
    // TXA/ASL/ROL/PHA/ROL: the row's top two bits become the address's
    // high bits and the rest its low bits.
    const uint8_t rotated = static_cast<uint8_t>((tileY << 2) | (tileY >> 7));
    uint8_t high = static_cast<uint8_t>(0x20 | ((tileY >> 6) & 0x03) | ((xHigh & 0x01) << 2));
    uint8_t low = static_cast<uint8_t>((rotated & 0xE0) + ((x & 0xF0) >> 3));
    if (SlotRead(kRAM_NorSpr_YPosLo, slot) >= 0xE8) {
        low = static_cast<uint8_t>(low & 0xBF);
    }
    return static_cast<uint16_t>(low | (high << 8));
}

// CODE_0DD8AA / CODE_0DD962: one rope column's stripe. `drawRope` false
// writes the blank tile instead, and `secondHalf` swaps the two tile
// choices the way the original's second copy of this code does.
void Game::QueuePulleyRopeStripe(uint8_t slot, uint8_t sign, bool drawRope, bool secondHalf) {
    const uint16_t address = ComputePulleyRopeAddress(slot, sign);

    // The camera's own column window: a rope tile inside it is left for
    // the level's column pipeline to draw.
    // `LDA.b $42 / LSR x3`: the low byte only, so $00-$1F.
    const uint8_t windowLowStart = static_cast<uint8_t>((scratch0042_ & 0xFF) >> 3);
    WriteRam(0x00F3, windowLowStart);
    const uint8_t windowHighStart =
        static_cast<uint8_t>((((scratch0042_ >> 8) & 0x01) << 2) | 0x20);
    const uint8_t wrapped = static_cast<uint8_t>(windowLowStart + 0x1F);
    const uint8_t windowLowEnd = static_cast<uint8_t>(wrapped & 0x1F);
    WriteRam(0x00F4, windowHighStart);
    WriteRam(0x00F5, windowLowEnd);
    if ((wrapped & 0x20) != 0) {
        // The original writes the end window's high byte over $F6, which
        // is also Level_UseAlternateObjectsFlag.
        WriteRam(0x00F6, static_cast<uint8_t>(windowHighStart ^ 0x04));
    }
    const uint16_t window = static_cast<uint16_t>(windowLowStart | (windowHighStart << 8));
    const uint16_t windowEnd = static_cast<uint16_t>(windowLowEnd | (ReadRam(0x00F6) << 8));
    const uint16_t masked = static_cast<uint16_t>(address & 0x241F);
    if (masked < window && masked >= windowEnd) {
        return;
    }

    const uint16_t index = StripeIndex();
    const uint32_t base = kStripeImageUploadTable + index;
    auto put = [&](uint32_t offset, uint16_t value) {
        bus_.Write8(base + offset, static_cast<uint8_t>(value & 0xFF));
        bus_.Write8(base + offset + 1, static_cast<uint8_t>(value >> 8));
    };
    const uint16_t vram = static_cast<uint16_t>(address & 0x1FFF);
    const uint16_t header = static_cast<uint16_t>((vram << 8) | (vram >> 8));  // XBA
    put(0x00, header);
    put(0x02, 0x0300);
    if (drawRope) {
        const uint16_t kind = static_cast<uint16_t>(header & 0xF003);
        const bool atJoint = kind == 0xA000 || kind == 0xB000;
        if (!secondHalf) {
            put(0x04, atJoint ? 0x185C : 0x10A2);
            put(0x06, 0x18A3);
        } else {
            put(0x04, 0x10A2);
            put(0x06, atJoint ? 0x183F : 0x18A3);
        }
    } else {
        put(0x04, 0x0024);
        put(0x06, 0x0024);
    }
    put(0x08, 0xFFFF);
    SetStripeIndex(static_cast<uint16_t>(index + 0x0008));
}

// ---------------------------------------------------------------------------
// CODE_0DEBA6 / CODE_0DF5A2: the platforms' and lifts' six OAM entries.
// The original writes one value across all six at a time by pointing Y at
// the field it wants (CODE_0DEB93 and friends), which is why the tile and
// the palette are single stores here too.
// ---------------------------------------------------------------------------

namespace {

// CODE_0DEB93/51/54/57: A into the .YDisp (or, with the caller's Y
// already nudged, the .Tile or .Prop) of the top `count` entries.
void FillSpriteOAMField(Soup::Bus& bus, uint32_t oam, uint32_t field, uint32_t count,
                        uint8_t value) {
    for (uint32_t entry = 0; entry < count; ++entry) {
        bus.Write8(kSpriteOAMBase + oam + entry * 4 + field, value);
    }
}

} // namespace

void Game::DrawGirderPlatform(uint8_t slot) {
    if (unknownRAM0743_ != 0) {
        DrawCoinHeavenPlatform(slot);  // CODE_0FD4D3
        return;
    }
    const uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));

    // CODE_0DEB6A: six tiles, eight pixels apart.
    uint8_t x = SlotRead(kTblScreenXLo, 0x01);
    for (uint32_t entry = 0; entry < 6; ++entry) {
        bus_.Write8(kSpriteOAMBase + oam + entry * 4, x);
        x = static_cast<uint8_t>(x + 0x08);
    }

    const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, slot);
    FillSpriteOAMField(bus_, oam, 1, 4, y);
    // The last two tiles only exist on the wide platform.
    const uint8_t tailY =
        (currentLevelType_ == 0x03 || useLateStageSpriteBehaviorFlag_ != 0) ? 0xF0 : y;
    bus_.Write8(kSpriteOAMBase + oam + 4 * 4 + 1, tailY);
    bus_.Write8(kSpriteOAMBase + oam + 5 * 4 + 1, tailY);
    FillSpriteOAMField(bus_, oam, 2, 6, 0x87);
    FillSpriteOAMField(bus_, oam, 3, 6, 0x2C);
    // The original's CODE_0DFE34 call here is dead: it is passed the
    // sprite slot rather than the slot + 1 every other caller uses, and
    // its result is discarded.

    // CODE_0DFEC2/CODE_0DFEDB/CODE_0DFF51: each tile's own 8x8-or-16x16
    // bit, from how far past the camera its absolute X is.
    uint16_t absoluteX = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) |
                                               (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    for (uint32_t entry = 0; entry < 6; ++entry) {
        const uint16_t distance = static_cast<uint16_t>(absoluteX - scratch0042_);
        bus_.Write8(kSpriteOAMSizeBase + oam + entry * 4, (distance >> 8) != 0 ? 0x01 : 0x00);
        absoluteX = static_cast<uint16_t>(absoluteX + 0x08);
    }

    // CODE_0DEC2E: a platform that has scrolled off the bottom is parked.
    if ((SlotRead(kTblOffscreenBits, 0x01) & 0x80) == 0) {
        return;
    }
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_ScreenWrappingDownMovingGirderPlatform ||
        id == kSpriteID_ScreenWrappingUpMovingGirderPlatform) {
        return;
    }
    if (SlotRead(kRAM_NorSpr_YPosHi, slot) == 0x01 && SlotRead(kTblScreenY, 0x01) < 0xF0) {
        return;
    }
    FillSpriteOAMField(bus_, oam, 1, 6, 0xF0);
}

void Game::DrawGirderLift(uint8_t slot) {
    const uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
    FillSpriteOAMField(bus_, oam, 2, 6, 0x87);
    FillSpriteOAMField(bus_, oam, 3, 6, 0x2C);

    // Two rows of three, a half-screen apart -- a lift that has run off
    // the bottom comes back in at the top.
    uint8_t x = SlotRead(kTblScreenXLo, 0x01);
    for (uint32_t column = 0; column < 3; ++column) {
        bus_.Write8(kSpriteOAMBase + oam + column * 4, x);
        bus_.Write8(kSpriteOAMBase + oam + (column + 3) * 4, x);
        x = static_cast<uint8_t>(x + 0x08);
    }
    const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, slot);
    // The original's two `CPX #$00 : BCS` tests always branch, so the
    // $F0 arms below them are unreachable.
    FillSpriteOAMField(bus_, oam, 1, 3, y);
    const uint8_t lowerY = static_cast<uint8_t>(y + 0x80);
    for (uint32_t entry = 3; entry < 6; ++entry) {
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 1, lowerY);
    }

    const uint8_t offscreen = SlotRead(kTblOffscreenBits, 0x01);
    for (uint32_t column = 0; column < 3; ++column) {
        const uint8_t bit = static_cast<uint8_t>(0x08 >> column);
        if ((offscreen & bit) != 0) {
            bus_.Write8(kSpriteOAMSizeBase + oam + column * 4, 0x01);
            bus_.Write8(kSpriteOAMSizeBase + oam + (column + 3) * 4, 0x01);
        }
    }
}

// ---------------------------------------------------------------------------
// CODE_0FD4D3: SMAS's own cloud lift, which replaces the girder
// platform inside a coin-heaven bonus room. It draws into OAM entries
// $00-$05 at the very start of the buffer rather than into the sprite's
// own block, and its six 16x16 tiles' size bits come out of a chain of
// deliberately overlapping 16-bit stores in $DD-$EA.
// ---------------------------------------------------------------------------

void Game::DrawCoinHeavenPlatform(uint8_t slot) {
    WriteRam(kRAM_PlayerEnteredCoinHeavenFlag, 0x04);

    const uint8_t baseX = static_cast<uint8_t>(SlotRead(kTblScreenXLo, 0x01) - 0x08);
    const uint8_t frameRow = static_cast<uint8_t>(frameCounter_ & 0x18);
    for (uint32_t tile = 0; tile < 5; ++tile) {
        const uint32_t entry = kOAMBuffer + (tile + 1) * 4;
        bus_.Write8(entry, static_cast<uint8_t>(kCoinHeavenCloudXOffset[tile] + baseX));
        bus_.Write8(entry + 1, static_cast<uint8_t>(SlotRead(kTblScreenY, 0x01) - 0x04));
        const uint8_t index = static_cast<uint8_t>(frameRow + tile);
        bus_.Write8(entry + 3, kCoinHeavenCloudProperties[index & 0x1F]);
        bus_.Write8(entry + 2, kCoinHeavenCloudTiles[index & 0x1F]);
    }

    // CODE_0FD4D3's size half: six copies of "how far past the camera is this tile",
    // stored so that they overlap into the single byte each one is read
    // back through. The five the size loop reads work out to the same
    // offsets DATA_0FD603 places the tiles at.
    // `LDX $9E`: the size half reads the slot in $9E, not the caller's X.
    // The same slot from the platform's own draw; from the fade's final
    // redraw (FadeOutAndRestartState) whatever $9E last held.
    (void)slot;
    const uint8_t sizeSlot = static_cast<uint8_t>(unknownRAM009E_ & 0xFF);
    const uint16_t absoluteX = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, sizeSlot) |
                                                    (SlotRead(kRAM_NorSpr_XPosHi, sizeSlot) << 8));
    const uint16_t d0 = static_cast<uint16_t>(absoluteX - 0x0008 - scratch0042_);
    const uint16_t highBytes[5] = {
        static_cast<uint16_t>(d0),          // entry 1: + $00
        static_cast<uint16_t>(d0 + 0x10),   // entry 2: + $10
        static_cast<uint16_t>(d0 + 0x20),   // entry 3: + $20
        static_cast<uint16_t>(d0 + 0x30),   // entry 4: + $30
        static_cast<uint16_t>(d0 + 0x20),   // entry 5: + $20
    };
    for (uint32_t tile = 0; tile < 5; ++tile) {
        bus_.Write8(kOAMTileSizeBuffer + (tile + 1) * 4,
                    static_cast<uint8_t>(0x02 | ((highBytes[tile] >> 8) != 0 ? 0x01 : 0x00)));
    }

    // The extra sixth tile at OAM entry 0 sits between two of the others,
    // and which gap it fills depends on how wide the cloud is.
    uint16_t extra;
    if (useLateStageSpriteBehaviorFlag_ == 0) {
        bus_.Write8(kOAMBuffer + 5 * 4 + 1, 0xF0);
        extra = static_cast<uint16_t>(d0 + 0x1C);
    } else {
        bus_.Write8(kOAMBuffer + 3 * 4 + 1, 0xF0);
        bus_.Write8(kOAMBuffer + 4 * 4 + 1, 0xF0);
        extra = static_cast<uint16_t>(d0 + 0x14);
    }
    bus_.Write8(kOAMTileSizeBuffer, (extra >> 8) != 0 ? 0x01 : 0x00);
    bus_.Write8(kOAMBuffer, static_cast<uint8_t>(extra & 0xFF));
    bus_.Write8(kOAMBuffer + 1,
                static_cast<uint8_t>(((frameCounter_ & 0x10) >> 4) + SlotRead(kTblScreenY, 0x01)));
    bus_.Write8(kOAMBuffer + 2, 0xE7);
    bus_.Write8(kOAMBuffer + 3, 0x2C);
}

// ---------------------------------------------------------------------------
// CODE_0DCC11: position bookkeeping and
// the draw engine, nothing else. The bob SMAS gives them is in
// CODE_0FFA9E, which the draw engine already calls.
// ---------------------------------------------------------------------------

void Game::PeachAndToadMain(uint8_t slot) {
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    DrawGenericSprite(slot);
}

// ---------------------------------------------------------------------------
// CODE_0DB5E8: the invisible sprite sitting
// at the end of a warp-zone pipe row. It waits for the scroll stop the
// level's own object put in place and for the player to land back at
// Y 0, then hands over to the pipe code and erases itself.
// ---------------------------------------------------------------------------

void Game::WarpZoneMain(uint8_t slot) {
    if (disableScrollingFlag_ == 0) {
        return;
    }
    const uint8_t landed = static_cast<uint8_t>(playerYPosLo_ & playerYPosHi_);
    if (landed != 0) {
        return;
    }
    disableScrollingFlag_ = landed;  // = 0 (SMBLL does not bump $06D6)
    EraseSprite(slot);
}

// ---------------------------------------------------------------------------
// CODE_0DB5FA: water levels only, and nothing to do
// with the sprite slots -- five whirlpools' boundaries live in the same
// $026B/$0271/$0277/$027D tables the bullet shooters use on land. A
// player inside one is dragged towards its centre on odd frames and
// pulled down every frame.
// ---------------------------------------------------------------------------

void Game::ProcessWhirlpools() {
    if (currentLevelType_ != 0x00) {
        return;
    }
    WriteRam(kRAM_WhirlpoolActiveFlag, 0x00);
    AdjustUnderwaterHDMAGradient();
    if (freezeSpritesTimer_ != 0) {
        return;
    }
    for (int index = 4; index >= 0; --index) {
        const uint8_t y = static_cast<uint8_t>(index);
        bool carry = false;
        const uint8_t rightLo = AddWithCarry(SlotRead(kRAM_WhirlpoolLeftLo, y),
                                             SlotRead(kRAM_WhirlpoolRightLo, y), carry);
        const uint8_t high = SlotRead(kRAM_WhirlpoolXPosHi, y);
        if (high == 0) {
            continue;
        }
        const uint8_t rightHi = AddWithCarry(high, 0x00, carry);
        carry = true;
        SubWithBorrow(playerXPosLo_, SlotRead(kRAM_WhirlpoolLeftLo, y), carry);
        if (IsNegative(SubWithBorrow(playerXPosHi_, SlotRead(kRAM_WhirlpoolXPosHi, y), carry))) {
            continue;  // left of this whirlpool
        }
        carry = true;
        SubWithBorrow(rightLo, playerXPosLo_, carry);
        if (IsNegative(SubWithBorrow(rightHi, playerXPosHi_, carry))) {
            continue;  // right of it
        }
        DragPlayerIntoWhirlpool(y);
        return;
    }
}

// ---------------------------------------------------------------------------
// SMB1_AdjustUnderwaterHDMAGradient ($048378, SMB1's own routine, which
// SMBLL's CODE_0DB5FA JSLs into): a water level's sky
// gradient breathes, one scanline count nudged up or down every twelve
// (or twenty-eight) frames through an eight-step cycle.
// ---------------------------------------------------------------------------

void Game::AdjustUnderwaterHDMAGradient() {
    // SMB1's own DATA_048360 / DATA_048368 / DATA_048370 -- SMBLL's CODE_0DB5FA
    // JSLs straight into SMB1's routine ($048360, verified
    // byte-exact against rom/): which scanline entry each step moves,
    // how long the step lasts, and which way it moves.
    static constexpr uint8_t kGradientStepEntry[8] = {0x00, 0x03, 0x06, 0x09,
                                                     0x09, 0x06, 0x03, 0x00};
    static constexpr uint8_t kGradientStepLength[8] = {0x0C, 0x0C, 0x0C, 0x1C,
                                                      0x0C, 0x0C, 0x0C, 0x1C};
    static constexpr uint8_t kGradientStepDelta[8] = {0x01, 0x01, 0x01, 0x01,
                                                     0xFF, 0xFF, 0xFF, 0xFF};
    static constexpr uint16_t kGradientScanlineTable[3] = {0x1520, 0x1560, 0x15A0};

    const uint8_t remaining = static_cast<uint8_t>(ReadRam(0x15E0) - 1);
    WriteRam(0x15E0, remaining);
    if (remaining != 0) {
        return;
    }
    const uint8_t step = static_cast<uint8_t>(ReadRam(0x15E2) & 0x07);
    WriteRam(0x15E0, kGradientStepLength[step]);
    const uint8_t entry = kGradientStepEntry[step];
    const uint8_t moved = static_cast<uint8_t>(
        ReadRam(static_cast<uint16_t>(kGradientScanlineTable[0] + entry)) +
        kGradientStepDelta[step]);
    for (uint16_t channel = 0; channel < 3; ++channel) {
        WriteRam(static_cast<uint16_t>(kGradientScanlineTable[channel] + entry), moved);
    }
    WriteRam(0x15E2, static_cast<uint8_t>((step + 1) & 0x07));
}

// CODE_0DB63C
void Game::DragPlayerIntoWhirlpool(uint8_t index) {
    // The centre: the left edge plus half the width.
    bool carry = false;
    const uint8_t half = static_cast<uint8_t>(SlotRead(kRAM_WhirlpoolRightLo, index) >> 1);
    const uint8_t centreLo = AddWithCarry(SlotRead(kRAM_WhirlpoolLeftLo, index), half, carry);
    const uint8_t centreHi = AddWithCarry(SlotRead(kRAM_WhirlpoolXPosHi, index), 0x00, carry);

    if ((frameCounter_ & 0x01) != 0) {
        carry = true;
        SubWithBorrow(centreLo, playerXPosLo_, carry);
        if (IsNegative(SubWithBorrow(centreHi, playerXPosHi_, carry))) {
            // Right of centre: drift left.
            carry = true;
            playerXPosLo_ = SubWithBorrow(playerXPosLo_, 0x01, carry);
            playerXPosHi_ = SubWithBorrow(playerXPosHi_, 0x00, carry);
        } else if ((enabledJoypadMask_ & 0x01) != 0) {
            // Left of centre, and the level has not disabled rightward
            // movement: drift right.
            carry = false;
            playerXPosLo_ = AddWithCarry(playerXPosLo_, 0x01, carry);
            playerXPosHi_ = AddWithCarry(playerXPosHi_, 0x00, carry);
        }
    }
    // CODE_0DB687: and down, hard, every frame.
    WriteRam(kRAM_WhirlpoolActiveFlag, 0x01);
    UpdateYPosition(0x00, 0x00, 0x10, 0x00, 0x01);
}

// ---------------------------------------------------------------------------
// CODE_0DB744: the plate squashes over
// four frames ($070E counts them, one every fourth frame through $078E),
// and the launch speed is chosen on the second -- holding a jump button
// down that was not already held turns the bounce into the tall one.
// ---------------------------------------------------------------------------

void Game::SpringboardMain(uint8_t slot) {
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
    const uint8_t phase = unknownRAM070E_;
    if (freezeSpritesTimer_ == 0 && phase != 0) {
        const uint8_t frame = static_cast<uint8_t>(phase - 1);
        if ((frame & 0x02) != 0) {
            playerYPosLo_ = static_cast<uint8_t>(playerYPosLo_ - 2);
        } else {
            playerYPosLo_ = static_cast<uint8_t>(playerYPosLo_ + 2);
        }
        // The plate's own Y: its resting X speed byte plus the squash.
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XSpeed, slot) +
                                       kSpringboardPlateOffset[frame < sizeof(kSpringboardPlateOffset) ? frame : 0x0B]));
        if (frame >= 0x01) {
            const uint8_t jump = static_cast<uint8_t>(controllerABXYHeld_ & (kPad2_A | kPad1_B));
            if (jump != 0 && (jump & copyOfControllerABXYHeld_) == 0) {
                // The tall bounce -- and CODE_0DB767's world test: worlds
                // 2, 3, 7 and C ($075F = 1, 2, 6, $0B) get the Lost Levels'
                // super springboard, $E0 (USA; PAL $E1).
                const uint8_t w = currentWorld_;
                unknownRAM06DB_ = (w == 0x0B || w == 0x01 || w == 0x02 || w == 0x06) ? 0xE0 : 0xF4;
            }
        }
        if (frame == 0x03) {
            playerYSpeed_ = unknownRAM06DB_;
            unknownRAM070E_ = 0x00;
            soundCh3_ = kSound0063_Springboard;
        }
    }
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    DrawGenericSprite(slot);
    CullSpriteOffCamera(slot);
    // CODE_0DB744's tail: one squash frame every four game frames.
    if (unknownRAM070E_ != 0 && timers0788_[0x06] == 0) {
        timers0788_[0x06] = 0x04;
        ++unknownRAM070E_;
    }
}

// ---------------------------------------------------------------------------
// The vine. Its initialization is called from the block code and from
// level entry rather than from the sprite list, always into slot 9; its
// main routine grows it one tile at a time, writes the block it grows
// through into the Map16 buffer, and hands the player a climbable
// surface.
// ---------------------------------------------------------------------------

// CODE_0DB7C9
void Game::InitializeVineSprite(uint8_t bounceSlot) {
    const uint8_t slot = 0x09;
    SlotWrite(kRAM_NorSpr_SpriteID, slot, kSpriteID_Vine);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_XPosHi, slot, SlotRead(kRAM_BounceSpr_XPosHi, bounceSlot));
    SlotWrite(kRAM_NorSpr_XPosLo, slot, SlotRead(kRAM_BounceSpr_XPosLo, bounceSlot));
    uint8_t y = SlotRead(kRAM_BounceSpr_YPosLo, bounceSlot);
    if (y == 0x00) {
        y = 0xF0;
    }
    SlotWrite(kRAM_NorSpr_YPosLo, slot, y);
    const uint8_t count = ReadRam(kRAM_VineCount);
    if (count == 0) {
        WriteRam(kRAM_VineStartY, y);
    }
    WriteRam(static_cast<uint16_t>(kRAM_VineSlotTable + count), slot);
    WriteRam(kRAM_VineCount, static_cast<uint8_t>(count + 1));
    soundCh3_ = kSound0063_HitVineBlock;
}

// CODE_0DB7FB
void Game::VineMain(uint8_t slot) {
    if (slot != 0x09) {
        return;
    }
    const uint8_t height =
        growVineAtLevelEntranceFlag_ != 0 ? kVineHeightFromEntrance : kVineHeightFromBlock;
    uint8_t grown = ReadRam(kRAM_VineGrowth);
    if (height != grown) {
        // One pixel every other frame; the USA arm's SBC leaves the
        // borrow in, so this is a plain decrement.
        if ((frameCounter_ & 0x01) != 0) {
            bool carry = true;
            SlotWrite(kRAM_NorSpr_YPosLo, 0x09,
                      SubWithBorrow(SlotRead(kRAM_NorSpr_YPosLo, 0x09), 0x01, carry));
            ++grown;
            WriteRam(kRAM_VineGrowth, grown);
        }
    }
    if (grown < 0x08) {
        return;
    }
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
    DrawVineSprite(0x00);  // CODE_0FE8BE
    if ((ReadRam(kTblOffscreenBits + 1) & 0x0F) == 0x0F) {
        // Scrolled clean off: give the slot back and forget the vine --
        // and, in SMBLL, carry on into the column fill below regardless.
        EraseSprite(0x09);
        WriteRam(kRAM_VineCount, 0x00);
        WriteRam(kRAM_VineGrowth, 0x00);
    }
    // CODE_0DB842: SMBLL has no "four blocks tall" gate. `LDX #$0A / LDA
    // #$01 / LDY #$1B / JSR CODE_0DEAFF` (Y the probe, A the horizontal
    // flag), then climbable tile $2F all the way up the column: a block's
    // vine only from a row on the screen, a level-entrance vine from any.
    ProbeLevelTile(0x1B, 0x01, 0x0A);
    uint8_t row = scratch02_;
    if (row >= 0xD0) {
        return;
    }
    if (growVineAtLevelEntranceFlag_ == 0 && IsNegative(row)) {
        return;
    }
    const uint16_t base = static_cast<uint16_t>(scratch06_ | (scratch07_ << 8));
    for (;;) {
        const uint16_t address = static_cast<uint16_t>(base + row);
        if (ReadRam(address) != 0x00) {
            break;
        }
        WriteRam(address, kTile_VineClimbable);
        if (IsNegative(row)) {
            break;
        }
        row = static_cast<uint8_t>(row - 0x10);
        if (row == 0x00 || IsNegative(row)) {
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// CODE_0FE8BE: the vine is nine 16x16 tiles stacked upwards
// from the sprite's own position, with however many its growth counter
// has not reached yet parked off screen.
// ---------------------------------------------------------------------------

void Game::DrawVineSprite(uint8_t vineIndex) {
    const uint8_t slot = ReadRam(static_cast<uint16_t>(kRAM_VineSlotTable + vineIndex));
    const uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));

    // CODE_0FE94B: ten entries' Y, sixteen pixels apart, each with its own
    // 16x16 size bit. The first is one pixel above the screen position.
    // `LDX #$09 ... DEX / BNE`: nine entries (`LDX #$09 ... DEX / BNE` in CODE_0FE94B).
    uint8_t y = static_cast<uint8_t>(SlotRead(kTblScreenY, 0x01) - 1);
    for (uint32_t entry = 0; entry < 9; ++entry) {
        uint8_t drawn = y;
        // CODE_0FE94B's hide test: a vine grown from a block is hidden above the
        // status bar, one grown at level entry is not.
        // CODE_0FE94B's hide test: `BPL` and `BCS` both branch PAST the store, so a
        // segment is hidden only when its screen Y is NEGATIVE and below
        // $F0 -- i.e. $80..$EF, which is the vine that has grown off the
        // top of the screen and wrapped round into the 8-bit Y. Testing
        // `IsNegative(drawn) == false` inverted it: the segments that
        // should have been drawn climbing up the screen (Y $00..$7F) were
        // parked at $F0 instead, and the wrapped ones the ROM hides were
        // drawn -- a vine sprouting out of the ground below the block,
        // with its tip wrapping to the top of the screen.
        if (growVineAtLevelEntranceFlag_ == 0 && IsNegative(drawn) && drawn < 0xF0) {
            drawn = 0xF0;
        }
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 1, drawn);
        const uint16_t absoluteX = static_cast<uint16_t>(ReadRam(0x0223) | (ReadRam(0x0082) << 8));
        const uint16_t distance = static_cast<uint16_t>(absoluteX - scratch0042_);
        bus_.Write8(kSpriteOAMSizeBase + oam + entry * 4,
                    static_cast<uint8_t>(0x02 | ((distance >> 8) != 0 ? 0x01 : 0x00)));
        y = static_cast<uint8_t>(y + 0x10);
    }

    const uint8_t x = SlotRead(kTblScreenXLo, 0x01);
    for (uint32_t entry = 0; entry < 9; ++entry) {
        bus_.Write8(kSpriteOAMBase + oam + entry * 4, x);
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 3, 0x1B);
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 2, 0x2C);
    }
    if (vineIndex == 0) {
        bus_.Write8(kSpriteOAMBase + oam + 2, 0x2A);  // the tip
    }

    // CODE_0FE927: park the tiles the vine has not grown into yet.
    uint8_t first = static_cast<uint8_t>((ReadRam(kRAM_VineGrowth) >> 4) + 1);
    for (uint8_t entry = first; entry < 0x09; ++entry) {
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 1, 0xF0);
    }
}

// ---------------------------------------------------------------------------
// The power-up. It lives in sprite slot 9 and keeps its state in that
// slot's own status-flag byte ($32): bit 7 clear is the rise out of the
// block, bit 7 set is the mushroom/flower/star behaving like a sprite.
// ---------------------------------------------------------------------------

// CODE_0DBB8F
void Game::PowerupMain() {
    const uint8_t slot = 0x09;
    uint8_t state = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    if (state == 0) {
        return;
    }
    if (IsNegative(state)) {
        // CODE_0DBB9A: out of the block and moving.
        if (freezeSpritesTimer_ == 0) {
            const uint8_t type = ReadRam(kRAM_Powerup_PowerupType);
            if (type == 0x00 || type == 0x03 || type == 0x04 || type == 0x05) {
                SpriteWalkerMain(slot);                  // a mushroom walks, poison too
                HandleNormalSpriteLevelCollision(slot);
            } else if (type == 0x02) {
                BouncingParakoopaMain(slot);             // a star bounces
                BounceParakoopa(slot);
            }
        }
        DrawAndTestPowerup(slot, false);
        return;
    }

    // CODE_0DBBC9: still rising, one pixel every fourth frame, seventeen
    // of them before it starts moving.
    if ((frameCounter_ & 0x03) == 0) {
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - 1));
        const uint8_t before = state;
        state = static_cast<uint8_t>(state + 1);
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, state);
        if (before >= 0x11) {
            SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x10);
            state = 0x80;
            SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, state);
            SlotWrite(kRAM_NorSpr_OAMProperty, slot, 0x00);  // ASL of $80
            SlotWrite(kRAM_NorSpr_Facing, slot, 0x01);       // ROL of $00 with the carry
        }
    }
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) < 0x06) {
        return;  // still inside the block, nothing to draw
    }
    DrawAndTestPowerup(slot, false);
}

// CODE_0DBBF5/CODE_0DBC34: the shared "draw it and let the player touch
// it" tail. `wrapped` is the CODE_0DBBF5 arm, which nudges a power-up
// that has wrapped round the left edge so its hitbox lands correctly.
void Game::DrawAndTestPowerup(uint8_t slot, bool wrapped) {
    uint8_t savedLo = 0;
    uint8_t savedHi = 0;
    if (wrapped) {
        savedLo = SlotRead(kRAM_NorSpr_XPosLo, slot);
        savedHi = SlotRead(kRAM_NorSpr_XPosHi, slot);
        const uint16_t absolute = static_cast<uint16_t>(savedLo | (savedHi << 8));
        if (absolute < scratch0042_) {
            const uint16_t moved = static_cast<uint16_t>(absolute + 0x000C);
            SlotWrite(kRAM_NorSpr_XPosLo, slot, static_cast<uint8_t>(moved & 0xFF));
            SlotWrite(kRAM_NorSpr_XPosHi, slot, static_cast<uint8_t>(moved >> 8));
        }
    }
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeSpriteHitboxAndOffscreen(slot);
    DrawPowerupSprite();
    PlayerSpriteContact(slot);
    CullSpriteOffCamera(slot);
    if (wrapped) {
        SlotWrite(kRAM_NorSpr_XPosLo, slot, savedLo);
        SlotWrite(kRAM_NorSpr_XPosHi, slot, savedHi);
    }
}

// CODE_0DEC50: the power-up's four tiles. The star flashes by cycling its
// palette, and the mushroom's second column is the first one mirrored.
void Game::DrawPowerupSprite() {
    // NB the base is kSpriteOAMBase (OAM entry $40), not kOAMBuffer
    // (entry 0): CODE_0DEC50 reaches the shared two-tile writer
    // CODE_0DFFAC, which stores through `$0902,y` (OAM entry $40 onwards),
    // so the index this routine reads out of SpriteOAMIndexTable is
    // relative to entry $40 like every other normal sprite's. Using
    // kOAMBuffer here put the power-up 64 entries low -- straight on
    // top of the player's own eight entries, which the player's draw
    // then overwrote every frame. The power-up spawned, moved and could
    // be collected; it just never appeared.
    const uint32_t oam = static_cast<uint32_t>(ReadRam(kSpriteOAMIndexTable + 0x0A) + 0x08);
    const uint8_t y = static_cast<uint8_t>(SlotRead(kTblScreenY, 0x01) + 0x08);
    const uint8_t x = SlotRead(kTblScreenXLo, 0x01);
    // `LDX $020C` with no mask: types 4 (poison) and 5 index on.
    const uint8_t type = ReadRam(kRAM_Powerup_PowerupType);
    const uint8_t property =
        static_cast<uint8_t>(kPowerupProperty[type] ^ SlotRead(kRAM_NorSpr_OAMProperty, 0x09));

    // CODE_0DEC7A: two pairs of tiles, drawn through the shared
    // two-tile writer.
    // CODE_0DF2EF's `$02 == $F9 -> $F0` guard writes the corrected value
    // back to $02, and the next row is built from *that*, so the second
    // row of a power-up caught on that scanline lands at $F8 and not at
    // $01. Recomputing row 2 as `y + 8` instead put the bottom half of
    // the mushroom on the first scanline of the screen.
    uint8_t writeY = y;
    for (int pair = 1; pair >= 0; --pair) {
        const uint32_t entry = kSpriteOAMBase + oam + static_cast<uint32_t>(1 - pair) * 8;
        if (writeY == 0xF9) {
            writeY = 0xF0;
        }
        for (int column = 0; column < 2; ++column) {
            const uint8_t tile = kPowerupTiles[type * 4 + (1 - pair) * 2 + column];
            bus_.Write8(entry + column * 4, static_cast<uint8_t>(x + column * 8));
            bus_.Write8(entry + column * 4 + 1, writeY);
            bus_.Write8(entry + column * 4 + 2, tile);
            bus_.Write8(entry + column * 4 + 3, property);
        }
        writeY = static_cast<uint8_t>(writeY + 0x08);
    }

    if (type == 0x00 || type == 0x03 || type == 0x04) {
        // A mushroom keeps one palette, and so does the poison one -- but CODE_0DEC50's own exit for
        // it is `BEQ CODE_0DECD3`, which still runs the shared tail.
        FinishPowerupOAM(oam);
        return;
    }
    // CODE_0DEC50's palette cycle: the flower and the star cycle two palettes, and the
    // star's lower half lags behind its upper.
    uint8_t cycled = static_cast<uint8_t>(frameCounter_ & 0x06);
    if (cycled == 0x06) {
        cycled = 0x0E;
    }
    const uint8_t flashing =
        static_cast<uint8_t>((cycled | SlotRead(kRAM_NorSpr_OAMProperty, 0x09)) ^ 0x28);
    // All four entries, every time. CODE_0DECA7 stores the flashing
    // property to $40/$41/$42/$43 unconditionally; the only conditional
    // part is the *extra* pair of stores to $42/$43 after it, which is
    // redundant because those two were just written. Writing two entries
    // for the star left its bottom half on the base palette.
    for (uint32_t entry = 0; entry < 4u; ++entry) {
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 3, flashing);
    }
    // CODE_0DECC3: the right-hand tile of each row is the left mirrored.
    for (uint32_t entry = 1; entry < 4; entry += 2) {
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 3,
                    static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + entry * 4 + 3) | 0x40));
    }
    FinishPowerupOAM(oam);
}

// CODE_0DECD3: the `JMP CODE_0DF29F` both of CODE_0DEC50's exits end on.
// CODE_0DF29F is the shared tail every other sprite's drawing runs -- the
// per-tile 8x8/16x16 size bits, and the offscreen mask in $03D1 parking
// whole tile rows at Y $F0. Leaving it out is why a power-up that walked
// off the camera stayed drawn: nothing ever hid its four tiles, so they
// kept being composited at whatever screen X the wrapped 8-bit position
// happened to give, which is a ghost of the mushroom sliding back into
// view as the camera scrolls. It also skipped the routine's own
// "fallen out of the level" erase.
//
// Note it enters at CODE_0DF29F, NOT CODE_0DF247, so the Piranha Plant
// palette fixup above it is deliberately not part of this path -- the
// power-up's ID is never $0D, so passing it through is equivalent.
void Game::FinishPowerupOAM(uint32_t oam) {
    const uint8_t slot = 0x09;
    FinishSpriteOAM(slot, SlotRead(kRAM_NorSpr_SpriteID, slot), oam);
}

// ---------------------------------------------------------------------------
// CODE_0DB875: the cannons. They are not sprite
// list entries -- the level's objects fill six slots of $026B/$0271/$0277
// and this sweeps sprite slots 0-2 looking for a free one to put a
// launcher into, six frames of firing at a time.
// ---------------------------------------------------------------------------

void Game::ProcessBulletShooters() {
    if (currentLevelType_ == 0x00) {
        return;  // water levels use the same tables for whirlpools
    }
    for (int slotIndex = 2; slotIndex >= 0; --slotIndex) {
        const uint8_t slot = static_cast<uint8_t>(slotIndex);
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0) {
            const uint8_t mask = kBulletShooterRandomMask[useLateStageSpriteBehaviorFlag_ & 0x01];
            const uint8_t shooter = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1 + 1, slot) & mask);
            if (shooter < 0x06 && SlotRead(kRAM_BulletShooterXPosHi, shooter) != 0) {
                const uint8_t timer = SlotRead(kRAM_BulletShooterTimer, shooter);
                if (timer != 0) {
                    // `SBC #$00` with the carry the CMP left set.
                    SlotWrite(kRAM_BulletShooterTimer, shooter, static_cast<uint8_t>(timer - 1));
                } else if (freezeSpritesTimer_ == 0) {
                    SpawnBulletShooter(slot, shooter);
                    continue;
                }
            }
        }
        // CODE_0DB8D2
        if (SlotRead(kRAM_NorSpr_SpriteID, slot) != kSpriteID_BulletBillLauncher) {
            continue;
        }
        CullSpriteOffCamera(slot);
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0) {
            continue;
        }
        ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
        BulletShooterMain(slot);
    }
}

// CODE_0DB8A0
void Game::SpawnBulletShooter(uint8_t slot, uint8_t shooter) {
    SlotWrite(kRAM_BulletShooterTimer, shooter, 0x0E);
    SlotWrite(kRAM_NorSpr_XPosHi, slot, SlotRead(kRAM_BulletShooterXPosHi, shooter));
    SlotWrite(kRAM_NorSpr_XPosLo, slot, SlotRead(kRAM_BulletShooterXPosLo, shooter));
    SlotWrite(kRAM_NorSpr_YPosLo, slot,
              static_cast<uint8_t>(SlotRead(kRAM_BulletShooterYPosLo, shooter) - 0x08));
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x09);
    SlotWrite(kRAM_NorSpr_SpriteID, slot, kSpriteID_BulletBillLauncher);
}

// CODE_0DB8EB: the launcher's frame. Status 0 is "aiming" -- it waits
// until the player is between $28 and $50 pixels away, then fires.
void Game::BulletShooterMain(uint8_t slot) {
    if (freezeSpritesTimer_ != 0) {
        DrawBulletShooter(slot);
        return;
    }
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) == 0x00) {
        if ((ReadRam(kTblOffscreenBits + 1) & 0x0C) == 0x0C) {
            EraseSprite(slot);
            return;
        }
        uint8_t facing = 0x01;
        if (!IsNegative(static_cast<uint8_t>(PlayerXRelativeToSprite(slot)))) {
            facing = 0x02;
        }
        SlotWrite(kRAM_NorSpr_Facing, slot, facing);
        SlotWrite(kRAM_NorSpr_XSpeed, slot, kBulletBillLaunchSpeed[facing - 1]);
        // $00 is the distance the check above left behind, added to with
        // the carry its own high-byte SBC produced: a launcher fires only
        // while the player is between $28 and $50 pixels to one side, and
        // gives its slot back otherwise.
        bool carry = playerRelativeCarry_;
        if (AddWithCarry(scratch00_, 0x28, carry) < 0x50) {
            EraseSprite(slot);
            return;
        }
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x01);
        timers0788_[kTimerNorSpr0792 + slot] = 0x0A;
        soundCh3_ = kSound0063_CannonShoot;
        // CODE_0DC06E is entered with A still holding the sound number,
        // so that is what lands in $0E9D,x.
        StartCannonSmoke(slot, kSound0063_CannonShoot);
    }
    // CODE_0DB926
    if ((ReadRam(kTblOffscreenBits + 1) & 0xF0) == 0xF0) {
        EraseSprite(slot);
        return;
    }
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        // CODE_0DBF06: a shell falls slower than anything else.
        ApplySpriteGravity(slot,
                           SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) == 0x05 ? 0x20 : 0x3D,
                           0x03);
    }
    if (ReadRam(0x0E67) == 0) {
        MoveSpriteHorizontally(slot);
        DrawCannonSmoke(slot);  // CODE_0DBFED
    }
    DrawBulletShooter(slot);
}

// CODE_0DB943
void Game::DrawBulletShooter(uint8_t slot) {
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeSpriteHitboxAndOffscreen(slot);
    PlayerSpriteContact(slot);
    DrawGenericSprite(slot);
}

// CODE_0DC06E: remember where the muzzle was, so the smoke can be drawn
// there for the next three eighths of a second.
void Game::StartCannonSmoke(uint8_t slot, uint8_t state) {
    SlotWrite(kRAM_CannonSmokeState, slot, state);
    SlotWrite(kRAM_CannonSmokeTimer, slot, 0x00);
    SlotWrite(kRAM_CannonSmokeXLo, slot, SlotRead(kRAM_NorSpr_XPosLo, slot));
    SlotWrite(kRAM_CannonSmokeXHi, slot, SlotRead(kRAM_NorSpr_XPosHi, slot));
    SlotWrite(kRAM_CannonSmokeY, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 0x08));
}

// CODE_0DBFED: three frames of smoke, then the tile is parked.
void Game::DrawCannonSmoke(uint8_t slot) {
    if (SlotRead(kRAM_CannonSmokeState, slot) == 0) {
        return;
    }
    const uint8_t timer = static_cast<uint8_t>(SlotRead(kRAM_CannonSmokeTimer, slot) + 1);
    SlotWrite(kRAM_CannonSmokeTimer, slot, timer);
    const uint8_t frame = static_cast<uint8_t>(timer >> 3);
    if (frame == 0x03) {
        // CODE_0DC055: done. `TXA / ASL x3 / STA $E8 / ASL / ADC $E8` is
        // slot*8 + slot*16 = slot*24 bytes -- OAM entry slot*6, the
        // six-entry stride of a sprite block (ROM bytes 8A 0A 0A 0A 85 E8
        // 0A 18 65 E8 at $0DC058).
        SlotWrite(kRAM_CannonSmokeState, slot, 0x00);
        const uint32_t entry = static_cast<uint32_t>(slot * 24);
        bus_.Write8(kSpriteOAMBase + entry + 1, 0xF0);
        bus_.Write8(kSpriteOAMSizeBase + entry, 0x00);
        return;
    }
    const uint8_t tile = static_cast<uint8_t>(frame * 2 + 0x40);
    const uint16_t absolute = static_cast<uint16_t>(SlotRead(kRAM_CannonSmokeXLo, slot) |
                                                   (SlotRead(kRAM_CannonSmokeXHi, slot) << 8));
    uint16_t x = static_cast<uint16_t>(absolute - scratch0042_);
    // `LDA $0EB5 / BMI` runs with `REP #$20` still in force -- the two
    // `ADC`/`SBC #$000C` immediates below it in the ROM are three bytes
    // each, which pins the accumulator at 16 bits. So this is a 16-bit
    // load of $0EB5 (low) and $0EB6 (high), and the BMI tests bit 15,
    // i.e. the SIGN OF $0EB6: the integer part of the X movement
    // CODE_0DBEC1 last stored, which is $01 for a cannon firing right
    // and $FE for one firing left. Reading it as a byte at $0EB5 -- a
    // byte nothing ever writes, so always zero -- made the puff drift
    // right whichever way the cannon fired.
    const uint16_t side = static_cast<uint16_t>(ReadRam(0x0EB5) |
                                                (ReadRam(0x0EB6) << 8));
    x = (side & 0x8000) != 0 ? static_cast<uint16_t>(x - 0x000C)
                             : static_cast<uint16_t>(x + 0x000C);
    const uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
    bus_.Write8(kSpriteOAMBase + oam, static_cast<uint8_t>(x & 0xFF));
    bus_.Write8(kSpriteOAMBase + oam + 1, SlotRead(kRAM_CannonSmokeY, slot));
    bus_.Write8(kSpriteOAMBase + oam + 2, tile);
    bus_.Write8(kSpriteOAMBase + oam + 3, 0x2D);
    // the cannon smoke's size store reads `$E6`, which is the high byte of the 16-bit
    // value CODE_0DC028 has just stored -- the *screen* X, after both
    // `SBC $42` and the +/-$0C drift. Taking bit 0 from $0EA7's stored
    // page instead left the puff carrying X bit 8 wherever the level was
    // past $0100, and libSoup sign-extends a 9-bit OBJ X, so it drew at
    // screenX - 256: off at the left edge of the screen.
    bus_.Write8(kSpriteOAMSizeBase + oam, (x >> 8) != 0 ? 0x03 : 0x02);
}

// ---------------------------------------------------------------------------
// The goal object: the flag on the castle at the end of a castle level,
// the routine that pays the remaining time into the score, and the
// fireworks that go off if the timer's ones digit was 1, 3 or 6.
// ---------------------------------------------------------------------------

// CODE_0DD6A0 -> DATA_0DD6AD
void Game::GoalObjectMain(uint8_t slot) {
    spriteToRandomlyGenerate_ = 0x00;
    // DATA_0DD6AD, indexed by $0746 -- five entries, 0 through 4. The
    // `CMP #$05 : BCS` guard above it only rules out index 5 and higher,
    // which the table does not have; every index it *does* have is
    // reachable, CODE_0DD772 included. Getting that wrong shifted every
    // state from 2 up by one and dropped CODE_0DD772 entirely, so $0746
    // stalled and CODE_0DB07D -- which advances the level only on
    // `$0746 == 5` -- never fired.
    switch (unknownRAM0746_) {
        case 0x01:  // CODE_0DD6B7
            CountTimerIntoScoreStart(slot);
            break;
        case 0x02:  // CODE_0DD6F4
            CountTimerIntoScore();
            break;
        case 0x03:  // CODE_0DD71F
            RaiseCastleFlag(slot);
            break;
        case 0x04:  // CODE_0DD772
            GoalObjectFinish(slot);
            break;
        default:
            // Index 0 is an RTS, and $0746 >= 5 is the guard's no-op.
            break;
    }
}

// CODE_0DD772: the last state. Hold while the six-frame timer
// RaiseCastleFlag set is still running and while $07B1 is busy, then take
// $0746 to 5 -- the value CODE_0DB07D waits for before it loads the next
// level.
void Game::GoalObjectFinish(uint8_t slot) {
    DrawCastleFlag(slot);
    if (timers0788_[kTimerNorSpr07A2 + slot] != 0) {
        return;
    }
    if (timers0788_[0x29] != 0) { // $07B1
        return;
    }
    ++unknownRAM0746_;
}

// CODE_0DD6B7: how many fireworks. SMBLL's rule is its own: the timer's
// last digit has to match the coin count's ($07DF), and then an odd digit
// gives three and an even one six.
void Game::CountTimerIntoScoreStart(uint8_t slot) {
    const uint8_t ones = timerDigits_[2];
    uint8_t count = 0x00;
    uint8_t stored = 0xFF;  // no fireworks
    if (ones == ReadRam(0x07DF)) {
        if ((ones & 0x01) != 0) {
            count = 0x03;
            stored = 0x03;
        } else {
            stored = 0x06;
        }
    }
    WriteRam(kRAM_FireworksRemaining, stored);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, count);
    if ((bus_.Read8(0x2143) & 0x7F) != kSound0063_AddTimerToScore) {
        soundCh3_ = kSound0063_AddTimerToScore;
    }
    ++unknownRAM0746_;
}

// CODE_0DD6F4: one point of timer per frame, fifty points of score.
void Game::CountTimerIntoScore() {
    if (timerDigits_[0] == 0 && timerDigits_[1] == 0 && timerDigits_[2] == 0) {
        // CODE_0DD6EA
        soundCh3_ = kSound0063_FinishAddTimerToScore;
        unknownRAM0E1A_ = kSound0063_FinishAddTimerToScore;
        ++unknownRAM0746_;
        return;
    }
    CountTimerIntoScoreStep();
}

// CODE_0DD6FF: $014A = $FF takes one off the timer digits, and fifty
// points go on the score. The cutscene's own "add timer to score" state
// enters here, past CODE_0DD6F4's test.
void Game::CountTimerIntoScoreStep() {
    addToScoreBuffer_[5] = 0xFF;
    AddToScore(0x23);
    addToScoreBuffer_[5] = 0x05;
    AwardFiftyPoints();
}

// CODE_0DD70E, also the fireworks' own score
void Game::AwardFiftyPoints() {
    AddToScore(0x0B);  // SMBLL: always $0B (SMB1 used $11 for Luigi)
    BufferScoreStripe(static_cast<uint8_t>((currentCharacter_ << 4) | 0x04));
}

// CODE_0DD71F: the flag climbs the castle, and the fireworks start once
// it is up.
void Game::RaiseCastleFlag(uint8_t slot) {
    disableSpriteOAMResetFlag_ = 0x01;
    if (SlotRead(kRAM_NorSpr_YPosLo, slot) >= 0x72) {
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - 1));
        DrawCastleFlag(slot);
        return;
    }
    const uint8_t remaining = ReadRam(kRAM_FireworksRemaining);
    if (remaining == 0x00 || IsNegative(remaining)) {
        // CODE_0DD766: no more fireworks, so hold the flag for six
        // frames and move on.
        DrawCastleFlag(slot);
        timers0788_[kTimerNorSpr07A2 + slot] = 0x06;
        ++unknownRAM0746_;
        return;
    }
    spriteToRandomlyGenerate_ = kSpriteID_FireworksGenerator;
    DrawCastleFlag(slot);
}

// CODE_0DD73B
void Game::DrawCastleFlag(uint8_t slot) {
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    const uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
    bus_.Write8(kSpriteOAMBase + oam + 1, SlotRead(kTblScreenY, 0x01));
    bus_.Write8(kSpriteOAMBase + oam + 2,
                static_cast<uint8_t>(((frameCounter_ & 0x18) >> 2) + 0x04));
    bus_.Write8(kSpriteOAMBase + oam + 3, 0x0B);
    bus_.Write8(kSpriteOAMBase + oam, SlotRead(kTblScreenXLo, 0x01));
    bus_.Write8(kSpriteOAMSizeBase + oam, 0x02);
}

// ---------------------------------------------------------------------------
// CODE_0DD652: one firework. Its
// Y speed byte counts eight frames per animation frame, its X speed byte
// is the frame, and after four of them the slot is given back and 500
// points are paid.
// ---------------------------------------------------------------------------

void Game::FireworksGeneratorMain(uint8_t slot) {
    const uint8_t countdown = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YSpeed, slot) - 1);
    SlotWrite(kRAM_NorSpr_YSpeed, slot, countdown);
    if (countdown == 0) {
        SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x08);
        const uint8_t frame = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XSpeed, slot) + 1);
        SlotWrite(kRAM_NorSpr_XSpeed, slot, frame);
        if (frame == 0x01) {
            soundCh1_ = kSound0060_LouderFireworksBang;
        } else if (frame >= 0x04) {
            // CODE_0DD685: gone. Its four tiles are parked and the
            // points are awarded.
            SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x00);
            const uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
            for (uint32_t entry = 0; entry < 4; ++entry) {
                bus_.Write8(kSpriteOAMSizeBase + oam + entry * 4, 0x03);
            }
            addToScoreBuffer_[4] = 0x05;
            AwardFiftyPoints();  // CODE_0DD70E with the hundreds digit set
            return;
        }
    }
    // CODE_0DD66D
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    WriteRam(0x03BA, SlotRead(kTblScreenY, 0x01));
    WriteRam(0x03AF, SlotRead(kTblScreenXLo, 0x01));
    DrawFireworkSprite(slot, SlotRead(kRAM_NorSpr_XSpeed, slot));
}

// CODE_0DF538: four 16x16 tiles round the burst's centre, mirrored into
// the four quadrants.
void Game::DrawFireworkSprite(uint8_t slot, uint8_t frame) {
    const uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
    // The original writes the tile through CODE_0DEB99 with Y nudged one
    // entry on, so it lands in the .Tile field of entries 0-3.
    const uint8_t tile = kFireworkTile[frame & 0x03];
    for (uint32_t entry = 0; entry < 4; ++entry) {
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 2, tile);
    }

    const uint8_t centreY = ReadRam(0x03BA);
    const uint8_t centreX = ReadRam(0x03AF);
    const uint8_t topY = static_cast<uint8_t>(centreY - 0x10);
    const uint8_t bottomY = static_cast<uint8_t>(topY + 0x10);
    const uint8_t leftX = static_cast<uint8_t>(centreX - 0x08);
    const uint8_t rightX = static_cast<uint8_t>(leftX + 0x10);
    bus_.Write8(kSpriteOAMBase + oam + 1, topY);
    bus_.Write8(kSpriteOAMBase + oam + 2 * 4 + 1, topY);
    bus_.Write8(kSpriteOAMBase + oam + 1 * 4 + 1, bottomY);
    bus_.Write8(kSpriteOAMBase + oam + 3 * 4 + 1, bottomY);
    bus_.Write8(kSpriteOAMBase + oam, leftX);
    bus_.Write8(kSpriteOAMBase + oam + 1 * 4, leftX);
    bus_.Write8(kSpriteOAMBase + oam + 2 * 4, rightX);
    bus_.Write8(kSpriteOAMBase + oam + 3 * 4, rightX);
    for (uint32_t entry = 0; entry < 4; ++entry) {
        bus_.Write8(kSpriteOAMSizeBase + oam + entry * 4, 0x02);
    }

    const uint8_t palette =
        kFireworkPalette[static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YSpeed, slot) - 1) % 9];
    static constexpr uint8_t kQuadrantFlip[4] = {0x20, 0xA0, 0x60, 0xE0};
    for (uint32_t entry = 0; entry < 4; ++entry) {
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 3,
                    static_cast<uint8_t>(palette | kQuadrantFlip[entry]));
    }
}

// ---------------------------------------------------------------------------
// The generators' spawn halves (DATA_0DCADA). Each is reached from the
// generator sprite's own initialization, which the sprite engine re-runs
// out of $06CB every time a slot comes free.
// ---------------------------------------------------------------------------

// CODE_0DC736: the flying Cheep-Cheeps of worlds 2-3 and 7-3. They are
// thrown from off screen, ahead of or behind the player depending on how
// fast they are running.
void Game::SpawnFlyingCheepCheep(uint8_t slot) {
    if (ReadRam(kRAM_GeneratorDelay) != 0) {
        return;
    }
    InitSpriteHitboxAndDirection(slot, 0x09);  // CODE_0DC5C2
    WriteRam(kRAM_GeneratorDelay,
             kFlyingCheepRespawnDelay[SlotRead(kRAM_RandomByte1 + 1, slot) & 0x03]);
    const uint8_t limit = useLateStageSpriteBehaviorFlag_ != 0 ? 0x04 : 0x03;
    if (slot >= limit) {
        return;  // only the first few slots may hold a flying Cheep
    }

    // CODE_0DC75B
    uint8_t scatter = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1, slot) & 0x03);
    const uint8_t pick = scatter;
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xFB);
    uint8_t speedRow = 0x00;
    if (playerXSpeed_ != 0) {
        speedRow = 0x04;
        if (playerXSpeed_ >= 0x19) {
            speedRow = 0x08;
        }
    }
    // CODE_0DC775
    scatter = static_cast<uint8_t>(speedRow + scatter);
    uint8_t spread = pick;
    if ((SlotRead(kRAM_RandomByte1 + 1, slot) & 0x03) != 0) {
        spread = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1 + 2, slot) & 0x0F);
    }
    // CODE_0DC789
    SlotWrite(kRAM_NorSpr_XSpeed, slot, kFlyingCheepXSpeed[scatter % 12]);
    SlotWrite(kRAM_NorSpr_Facing, slot, 0x01);
    uint8_t distanceIndex = scatter;
    if (playerXSpeed_ == 0 && (spread & 0x02) == 0) {
        distanceIndex = spread;
        SlotWrite(kRAM_NorSpr_XSpeed, slot,
                  static_cast<uint8_t>((SlotRead(kRAM_NorSpr_XSpeed, slot) ^ 0xFF) + 1));
        SlotWrite(kRAM_NorSpr_Facing, slot, 0x02);
    } else if (playerXSpeed_ == 0) {
        distanceIndex = spread;
    }
    // CODE_0DC7AD
    bool carry = false;
    if ((distanceIndex & 0x02) != 0) {
        SlotWrite(kRAM_NorSpr_XPosLo, slot,
                  AddWithCarry(playerXPosLo_, kFlyingCheepSpawnDistance[distanceIndex & 0x0F],
                               carry));
        SlotWrite(kRAM_NorSpr_XPosHi, slot, AddWithCarry(playerXPosHi_, 0x00, carry));
    } else {
        carry = true;
        SlotWrite(kRAM_NorSpr_XPosLo, slot,
                  SubWithBorrow(playerXPosLo_, kFlyingCheepSpawnDistance[distanceIndex & 0x0F],
                                carry));
        SlotWrite(kRAM_NorSpr_XPosHi, slot, SubWithBorrow(playerXPosHi_, 0x00, carry));
    }
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_YPosLo, slot, 0xF8);
}

// CODE_0DC930: a firework, placed relative to the goal object it belongs
// to.
void Game::SpawnFirework(uint8_t slot) {
    if (ReadRam(kRAM_GeneratorDelay) != 0) {
        return;
    }
    WriteRam(kRAM_GeneratorDelay, 0x20);
    const uint8_t remaining = static_cast<uint8_t>(ReadRam(kRAM_FireworksRemaining) - 1);
    WriteRam(kRAM_FireworksRemaining, remaining);
    uint8_t goal = 0x0A;
    do {
        --goal;
    } while (SlotRead(kRAM_NorSpr_SpriteID, goal) != kSpriteID_GoalObject);

    bool carry = true;
    const uint8_t baseLo = SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, goal), 0x30, carry);
    const uint8_t baseHi = SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, goal), 0x00, carry);
    const uint8_t index = static_cast<uint8_t>(
        (remaining + SlotRead(kRAM_NorSpr_SpriteStatusFlags, goal)) % 6);
    carry = false;
    SlotWrite(kRAM_NorSpr_XPosLo, slot, AddWithCarry(baseLo, kFireworkXOffset[index], carry));
    SlotWrite(kRAM_NorSpr_XPosHi, slot, AddWithCarry(baseHi, 0x00, carry));
    SlotWrite(kRAM_NorSpr_YPosLo, slot, kFireworkYPosition[index]);
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);  // the LSR of $01
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x08);
}

// CODE_0DC991: the swimming Cheep-Cheeps of a water level, and the Bullet
// Bills of everything else.
void Game::SpawnGeneratedSwimmerOrBullet(uint8_t slot) {
    if (ReadRam(kRAM_GeneratorDelay) != 0) {
        return;
    }
    if (currentLevelType_ != 0x00) {
        // CODE_0DC9EE: only one Bullet Bill at a time.
        for (uint8_t other = 0; other < 0x09; ++other) {
            if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, other) != 0 &&
                SlotRead(kRAM_NorSpr_SpriteID, other) == kSpriteID_BulletBill) {
                return;
            }
        }
        soundCh3_ = kSound0063_BulletShoot;
        SpawnGeneratedSprite(slot, kSpriteID_BulletBill);
        return;
    }
    if (slot >= 0x03) {
        return;
    }
    uint8_t which = SlotRead(kRAM_RandomByte1, slot) >= 0xAA ? 0x01 : 0x00;
    if (currentWorld_ != 0x01) {
        ++which;
    }
    SpawnGeneratedSprite(slot, kSwimCheepID[which & 0x01]);
}

// CODE_0DC9B7: pick a row that has nothing in it yet, put the sprite
// there and run its own initialization.
void Game::SpawnGeneratedSprite(uint8_t slot, uint8_t id) {
    SlotWrite(kRAM_NorSpr_SpriteID, slot, id);
    if (ReadRam(kRAM_GeneratorRowsUsed) == 0xFF) {
        WriteRam(kRAM_GeneratorRowsUsed, 0x00);
    }
    uint8_t row = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1, slot) & 0x07);
    while ((kSwimCheepRowBit[row] & ReadRam(kRAM_GeneratorRowsUsed)) != 0) {
        row = static_cast<uint8_t>((row + 1) & 0x07);
    }
    WriteRam(kRAM_GeneratorRowsUsed,
             static_cast<uint8_t>(kSwimCheepRowBit[row] | ReadRam(kRAM_GeneratorRowsUsed)));
    // CODE_0DC8C9: put it a little right of the camera's right edge.
    // `JSR CODE_0DC8C9 / STA SubYPos,x`: A on return is CODE_0DC912's
    // `LDA #$01 ... LSR`, so 0, not the row's Y.
    PlaceGeneratedSprite(slot, kSwimCheepRowY[row]);
    SlotWrite(kRAM_NorSpr_SubYPos, slot, 0x00);
    WriteRam(kRAM_GeneratorDelay, 0x20);
    InitializeSprite(slot);
}


} // namespace Games::SMBLL
