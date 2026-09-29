// CODE_0DBC49 (line 12639) and everything it reaches: bumping a block
// from below, the bounce sprite that rises out of it, the brick that
// shatters into four pieces, the coin that pops out of a block and the
// "200 points" popup that follows it -- plus CODE_0E877D, the castle's
// own tiles re-uploaded in front of the player after the flagpole.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
//
// **Written from SMBLL's listing with SMB1's Blocks.cpp as the skeleton**,
// after auditing SMB1's copy against its own listing. The mechanics are
// SMB1's; what moves is the tile map and the item table:
//   - the used block is $FD (SMB1 $FC), the bumped block $2C ($27), the
//     multi-coin blocks $54/$5A ($5B/$60), and the coin a bump collects
//     from on top of a block $EA ($E9);
//   - DATA_0DBD6E lists 21 bumpable tiles (SMB1 14), and indexes from $0D
//     fold down by 6 (SMB1: from $09, by 5) onto DATA_0DBD33's 15 rewards
//     (SMB1 9) -- which include power-up type 4, the Lost Levels' poison
//     mushroom, from CODE_0DBD59.
// The audit found one SMB1 divergence, fixed in both games: in the score
// popup's expanding steps, both edge checks (CODE_0FEB06, SMB1
// CODE_05DCBA) run with Y still at the popup's base, so the right-hand
// pair's check shrinks the *left* pair's OAM entries -- a retail quirk the
// port had quietly corrected. Plus the scratch bytes these routines leave.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Randomizer/Checks.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// Every table below was byte-checked against rom/ on 2026-09-23. Bank $0D
// is unshifted; the bank-$0F popup and coin tables sit $4B below their
// labels (at $0FEA81 and $0FEAE8).

// DATA_0DBC47: how far below the player's Y the bumped block sits,
// big/not-ducking first.
constexpr uint8_t kBumpedBlockYOffset[2] = {0x04, 0x12};

// DATA_0DBD6E: every block tile that produces something when bumped.
// CODE_0DBD83 searches it from the top ($14) down, so the index it returns
// is what picks the reward.
constexpr uint8_t kBumpableBlockTiles[21] = {
    0xE8, 0xE9, 0xE7, 0x5C, 0x5D, 0x5E, 0x5F, 0x50, 0x51, 0x52, 0x53,
    0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x60, 0x61,
};

// DATA_0DBD33 as rewards rather than code pointers: BD51 BD59 BA2C BA2C
// BD5D BD59 BD51 BD51 BD59 BD65 BD55 BA2C BD5D BD65 BD55. Types 0 (the
// mushroom, or the flower for a big player), 2 (star), 3 (1-up) and 4 (the
// poison mushroom) go to $020C; CODE_0DBA2C is a coin and CODE_0DBD65 the
// vine.
enum class BumpReward : uint8_t { PowerupType0, PowerupType2, PowerupType3, PowerupType4, Coin, Vine };
constexpr BumpReward kBumpRewards[15] = {
    BumpReward::PowerupType0, // CODE_0DBD51
    BumpReward::PowerupType4, // CODE_0DBD59
    BumpReward::Coin,         // CODE_0DBA2C
    BumpReward::Coin,
    BumpReward::PowerupType3, // CODE_0DBD5D
    BumpReward::PowerupType4,
    BumpReward::PowerupType0,
    BumpReward::PowerupType0,
    BumpReward::PowerupType4,
    BumpReward::Vine,         // CODE_0DBD65
    BumpReward::PowerupType2, // CODE_0DBD55
    BumpReward::Coin,
    BumpReward::PowerupType3,
    BumpReward::Vine,
    BumpReward::PowerupType2,
};

// DATA_0DBF40: CODE_0DBF46 only reads entry 1, the bounce sprite's maximum
// fall speed.
constexpr uint8_t kBounceSpriteFallConstants[6] = {0x06, 0x08, 0xA0, 0x00, 0x80, 0x00};
constexpr uint8_t kBounceSpriteGravity = 0x50; // the USA arm of CODE_0DBF46

// A rising coin's flight (CODE_0DBAC1).
constexpr uint8_t kCoinGravity = 0x50;
constexpr uint8_t kCoinFriction = 0x03;
constexpr uint8_t kCoinMaxYSpeed = 0x06;
constexpr uint8_t kCoinInitialYSpeed = 0xFB;

// DATA_0FEB33 ($0FEAE8): the spinning coin's four animation tiles.
constexpr uint8_t kSpinningCoinTiles[4] = {0x28, 0x2A, 0x2C, 0x2E};

// DATA_0FEACC / DATA_0FEAD2 / DATA_0FEAD8 ($0FEA81, contiguous): the
// "200 points" popup's per-step X and Y displacements.
constexpr uint8_t kScorePopupLeftX[6] = {0x00, 0xFC, 0xFB, 0xFA, 0xFA, 0xFA};
constexpr uint8_t kScorePopupRightX[6] = {0x00, 0x04, 0x05, 0x06, 0x06, 0x06};
constexpr uint8_t kScorePopupY[6] = {0x00, 0xFC, 0xFC, 0xFE, 0xFE, 0xFF};

// DATA_0FEADE / DATA_0FEAF2: the popup's four tiles and their properties,
// per step.
constexpr uint8_t kScorePopupTiles[20] = {
    0x27, 0x27, 0x28, 0x28, 0x36, 0x37, 0x36, 0x37, 0x36, 0x37,
    0x36, 0x37, 0x38, 0x29, 0x38, 0x29, 0x38, 0x29, 0x38, 0x29,
};
constexpr uint8_t kScorePopupProperties[20] = {
    0x29, 0xA9, 0x29, 0xA9, 0x29, 0x29, 0x69, 0x69, 0x29, 0x29,
    0x69, 0x69, 0x29, 0x29, 0x69, 0x69, 0x29, 0x29, 0x69, 0x69,
};

// DATA_0E872D / DATA_0E8753: the two stripe images that put the castle's
// own tiles in front of the player at the end of a level, byte-identical
// to SMB1's DATA_048C9E/DATA_048CC4.
constexpr uint8_t kCastleStripeImages[2][38] = {
    {
        0x00, 0x00, 0x80, 0x07, 0x62, 0x2E, 0x72, 0x2E, 0x73, 0x2E, 0x72, 0x2E,
        0x00, 0x00, 0x80, 0x07, 0x63, 0x2E, 0x73, 0x2E, 0x72, 0x2E, 0x73, 0x2E,
        0x00, 0x00, 0x80, 0x07, 0x64, 0x2E, 0x74, 0x2E, 0x4E, 0x2E, 0x74, 0x2E,
        0xFF, 0xFF,
    },
    {
        0x00, 0x00, 0x80, 0x07, 0x73, 0x2E, 0x72, 0x2E, 0x73, 0x2E, 0x72, 0x2E,
        0x00, 0x00, 0x80, 0x07, 0x72, 0x2E, 0x73, 0x2E, 0x72, 0x2E, 0x73, 0x2E,
        0x00, 0x00, 0x80, 0x07, 0x5E, 0x2E, 0x66, 0x2E, 0x67, 0x6E, 0x66, 0xAE,
        0xFF, 0xFF,
    },
};

// The tiles the bump code writes or tests by value.
constexpr uint8_t kTile_UsedBlock = 0xFD;       // an emptied item block
constexpr uint8_t kTile_BumpedBlock = 0x2C;     // what sits in the buffer while it bounces
constexpr uint8_t kTile_MultiCoinA = 0x54;      // CODE_0DBC76's two multi-coin blocks
constexpr uint8_t kTile_MultiCoinB = 0x5A;
constexpr uint8_t kTile_CoinOnTopOfBlock = 0xEA; // CODE_0DBDB4

} // namespace

// ---------------------------------------------------------------------------
// CODE_0DBC49 (line 12639): the player's head hit `tile`. Decide what the
// block turns into, stage the bounce sprite and start it moving.
// ---------------------------------------------------------------------------

void Game::BumpBlock(uint8_t tile) {
    if (guestTriggersOnly_) return; // not in the cartridge: a guest player's own (GuestPlayer.cpp)
    if (GuestPlayerEngineBump()) return; // not in the cartridge: a guest player engine reports it (SmbPlayerGuest.inc)
    const uint8_t bumpedTile = tile; // the original PHA/PLA
    uint8_t slot = blockSlotIndex_;
    // A small player only bumps ($11); a big one breaks bricks ($12).
    WriteRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot),
             (playerCurrentSize_ != 0) ? 0x11 : 0x12);
    QueueRevertedBlockStripe(0x00, blockSlotIndex_); // CODE_0D9061: blank the block for now

    slot = blockSlotIndex_;
    SlotWrite(kRAM_BlockYPosIndex, slot, scratch02_);
    SlotWrite(kRAM_BlockXPosIndex, slot, scratch06_);
    const uint16_t column = static_cast<uint16_t>(scratch06_ | (scratch07_ << 8));

    // CODE_0DBD83 against what is actually in the Map16 buffer right now;
    // the tile is left in $00.
    uint8_t rewardIndex = 0;
    const uint8_t currentTile = ReadRam(static_cast<uint16_t>(column + scratch02_));
    const bool bumpable = FindBumpableBlockTile(currentTile, rewardIndex);
    if (bumpable) {
        ReportPickup(Randomizer::CheckKind::Block, lastProbeColumn_, lastProbeRow_); // not in the cartridge
    }
    scratch00_ = currentTile;

    uint8_t restoredTile = currentTile;
    if (playerCurrentSize_ == 0) {
        restoredTile = 0x00; // TYA with Y = CurrentSize = 0
    }
    if (bumpable) {
        // A block with something in it never breaks, and it comes back as
        // the used-block tile.
        WriteRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot), 0x11);
        restoredTile = kTile_UsedBlock;
        if (currentTile == kTile_MultiCoinA || currentTile == kTile_MultiCoinB) {
            // CODE_0DBC88: the multi-coin block keeps its own tile until its
            // timer runs out, and starts that timer on the first hit.
            if (tenCoinBlockHasBeenHitFlag_ == 0) {
                timers0788_[0x25] = 0x0B; // $07AD
                ++tenCoinBlockHasBeenHitFlag_;
            }
            restoredTile = (timers0788_[0x25] != 0) ? currentTile : kTile_UsedBlock;
        }
    }
    // CODE_0DBC9D
    SlotWrite(kRAM_BlockTile, slot, restoredTile);
    SpawnBlockBounceSprite(slot);
    WriteRam(static_cast<uint16_t>(column + scratch02_), kTile_BumpedBlock);
    timers0788_[0x04] = 0x10; // $078C; the E builds use $0C
    scratch05_ = bumpedTile;

    // The block ends up on the 16-pixel grid above the player's head --
    // further above a small or ducking player.
    const uint8_t offsetIndex =
        (playerIsDuckingFlag_ != 0 || playerCurrentSize_ != 0) ? 1 : 0;
    SlotWrite(kRAM_BounceSpr_YPosLo, slot,
              static_cast<uint8_t>((playerYPosLo_ + kBumpedBlockYOffset[offsetIndex]) & 0xF0));

    if (ReadRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot)) == 0x11) {
        BumpItemBlock(slot); // CODE_0DBD01
    } else {
        BreakBrick(slot);    // CODE_0DBD8F
    }
    // CODE_0DBCD9: the other slot is next.
    blockSlotIndex_ = static_cast<uint8_t>(blockSlotIndex_ ^ 0x01);
}

// CODE_0DBCE2: put the bounce sprite on the 16-pixel grid at the player's
// X. $0E16/$0E17 are what the level's "a block changed here" bookkeeping
// reads.
void Game::SpawnBlockBounceSprite(uint8_t slot) {
    bool carry = false;
    const uint8_t xLow = AddWithCarry(playerXPosLo_, 0x08, carry);
    const uint8_t snapped = static_cast<uint8_t>(xLow & 0xF0); // AND leaves the carry alone
    SlotWrite(kRAM_BounceSpr_XPosLo, slot, snapped);
    WriteRam(0x0E16, snapped);
    const uint8_t xHigh = AddWithCarry(playerXPosHi_, 0x00, carry);
    SlotWrite(kRAM_BounceSpr_XPosHi, slot, xHigh);
    SlotWrite(kRAM_CoinSprBlockPosXHi, slot, xHigh);
    WriteRam(0x0E17, xHigh);
    SlotWrite(kRAM_BounceSpr_YPosHi, slot, playerYPosHi_);
}

// CODE_0DBD83: is `tile` one of the 21 tiles that give something up?
// Searched from index $14 downwards.
bool Game::FindBumpableBlockTile(uint8_t tile, uint8_t& index) {
    for (int y = 20; y >= 0; --y) {
        if (tile == kBumpableBlockTiles[y]) {
            index = static_cast<uint8_t>(y);
            return true;
        }
    }
    index = 0xFF;
    return false;
}

// CODE_0DBD01: an item block. It rises as one tile and hands out whatever
// DATA_0DBD33 says.
void Game::BumpItemBlock(uint8_t slot) {
    CollectCoinAboveBumpedBlock(slot);
    soundCh1_ = kSound0060_HitHead;
    SlotWrite(kRAM_BounceSpr_XSpeed, slot, 0x00);
    SlotWrite(kRAM_BounceSpr_SubYSpeed, slot, 0x00);
    playerYSpeed_ = 0x00;
    SlotWrite(kRAM_BounceSpr_YSpeed, slot, 0xFE);

    uint8_t index = 0;
    if (!FindBumpableBlockTile(scratch05_, index)) {
        return; // CODE_0DBD6D: nothing in it after all
    }
    // Fold the 21 tiles down onto the 15 rewards: `CMP #$0D / BCC / SBC #$06`.
    if (index >= 0x0D) {
        index = static_cast<uint8_t>(index - 0x06);
    }
    uint8_t type;
    switch (kBumpRewards[index]) {
        case BumpReward::Coin:
            SpawnCoinSpriteFromBounce(slot); // CODE_0DBA2C
            return;
        case BumpReward::Vine:
            InitializeVineSprite(blockSlotIndex_); // CODE_0DBD65: X = 9, Y = the block slot
            return;
        case BumpReward::PowerupType0: type = 0x00; break;
        case BumpReward::PowerupType2: type = 0x02; break;
        case BumpReward::PowerupType3: type = 0x03; break;
        case BumpReward::PowerupType4: type = 0x04; break;
        default: return;
    }
    WriteRam(kRAM_Powerup_PowerupType, type); // CODE_0DBD5F
    SpawnPowerupFromBlock(slot);              // JMP CODE_0DBB4C
}

// CODE_0DBDB4: a coin sitting directly on top of the block the player just
// hit is collected by the bump, not by touching it. $02 moves up a row
// whether or not there is a coin there.
void Game::CollectCoinAboveBumpedBlock(uint8_t slot) {
    (void)slot; // the original reloads X from $03F0 here
    const uint8_t blockSlot = blockSlotIndex_;
    if (scratch02_ == 0) {
        return; // the block is on the top row, so there is nothing above it
    }
    scratch02_ = static_cast<uint8_t>(scratch02_ - 0x10);
    const uint16_t column = static_cast<uint16_t>(scratch06_ | (scratch07_ << 8));
    if (ReadRam(static_cast<uint16_t>(column + scratch02_)) != kTile_CoinOnTopOfBlock) {
        return;
    }
    ReportPickup(Randomizer::CheckKind::Coin, lastProbeColumn_, lastProbeRow_ - 1); // not in the cartridge
    WriteRam(static_cast<uint16_t>(column + scratch02_), 0x00);
    soundCh3_ = kSound0063_Coin;
    QueueErasedTileStripe(blockSlot); // CODE_0D9046
    SpawnCoinSpriteFromBlock(blockSlot);
}

// CODE_0DBD8F: a brick a big player hit. It shatters, and the pieces are
// two bounce-table entries wide.
void Game::BreakBrick(uint8_t slot) {
    CollectCoinAboveBumpedBlock(slot);
    SlotWrite(kRAM_RevertBlockStateFlag, slot, 0x01);
    if (soundCh3_ == 0) {
        soundCh3_ = kSound0063_BreakBlock;
    }
    StartBrickShatter(slot);
    // Retail glitch, flagged in the disassembly: this should be #$01. #$FE
    // leaves the player rising slowly into the gap the brick left, where the
    // side probes catch the blocks either side and kill his horizontal
    // speed. Options::nesBrickBounce uses the #$01 instead, as SMB1's does.
    playerYSpeed_ = options_.nesBrickBounce ? 0x01 : 0xFE;
    WriteRam(0x014A, 0x05);
    AddScoreAndBufferStripe(); // CODE_0DBB27
}

// CODE_0DBDDB: give the four brick pieces their starting speeds. The
// second pair lives two entries further along every table.
void Game::StartBrickShatter(uint8_t slot) {
    const uint8_t second = static_cast<uint8_t>(slot + 2);
    SlotWrite(kRAM_BrickShatterXPos, slot, SlotRead(kRAM_BounceSpr_XPosLo, slot));
    SlotWrite(kRAM_BounceSpr_XSpeed, slot, 0xF0);
    SlotWrite(kRAM_BounceSpr_XSpeed, second, 0xF0);
    SlotWrite(kRAM_BounceSpr_YSpeed, slot, 0xFA);
    SlotWrite(kRAM_BounceSpr_YSpeed, second, 0xFC);
    SlotWrite(kRAM_BounceSpr_SubYSpeed, slot, 0x00);
    SlotWrite(kRAM_BounceSpr_SubYSpeed, second, 0x00);
    SlotWrite(kRAM_BounceSpr_XPosHi, second, SlotRead(kRAM_BounceSpr_XPosHi, slot));
    SlotWrite(kRAM_BounceSpr_XPosLo, second, SlotRead(kRAM_BounceSpr_XPosLo, slot));
    SlotWrite(kRAM_BounceSpr_YPosLo, second,
              static_cast<uint8_t>(SlotRead(kRAM_BounceSpr_YPosLo, slot) + 0x08));
    SlotWrite(kRAM_BounceSpr_YSpeed, slot, 0xFA); // redundant in the original too
}

// CODE_0DBB4C + CODE_0DBB67: put the power-up in sprite slot 9, sitting on
// top of the block. Its per-frame routine is the sprite engine's (M3).
void Game::SpawnPowerupFromBlock(uint8_t slot) {
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + 0x09), kSpriteID_Powerup);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + 0x09), SlotRead(kRAM_BounceSpr_XPosHi, slot));
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosLo + 0x09), SlotRead(kRAM_BounceSpr_XPosLo, slot));
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosHi + 0x09), 0x01);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + 0x09),
             static_cast<uint8_t>(SlotRead(kRAM_BounceSpr_YPosLo, slot) - 0x08));
    InitializePowerupSprite();
}

// CODE_0DBB67: identical to SMB1's. A mushroom (type < 2) becomes a flower
// once the player is big; the poison mushroom (4) is left alone.
void Game::InitializePowerupSprite() {
    WriteRam(0x0032, 0x01); // $32: the power-up's own state
    WriteRam(0x0019, 0x01);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_HitboxSizeIndex + 0x09), 0x03);
    uint8_t type = ReadRam(kRAM_Powerup_PowerupType);
    if (type < 0x02) {
        type = playerCurrentPowerUp_;
        if (type >= 0x02) {
            type = static_cast<uint8_t>(type >> 1);
        }
        WriteRam(kRAM_Powerup_PowerupType, type);
    }
    WriteRam(0x0260, 0x30);
    soundCh3_ = kSound0063_HitItemBlock;
}

// ---------------------------------------------------------------------------
// CODE_0DBE0F: one frame of one bounce slot.
// ---------------------------------------------------------------------------

void Game::ProcessBouncedBlockSprite(uint8_t slot) {
    const uint8_t state = ReadRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot));
    if (state == 0) {
        return;
    }
    const uint8_t kind = static_cast<uint8_t>(state & 0x0F); // $11 -> 1, $12 -> 2
    const uint8_t table = static_cast<uint8_t>(slot + kSlotBounceSpr);

    if (kind == 1) {
        // CODE_0DBE55: a whole block rising and falling back into place.
        ApplyBounceSpriteGravity(table);
        ComputeBounceSpritePositions(slot);
        ComputeOffscreenFlags(static_cast<uint8_t>(slot + kSlotBounceSpr), 0x04);
        DrawBumpedBlockSprite(slot);
        WriteRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot), kind);
        if ((SlotRead(kRAM_BounceSpr_YPosLo, slot) & 0x0F) < 0x05) {
            // Back within five pixels of the grid: put the tile back.
            SlotWrite(kRAM_RevertBlockStateFlag, slot, 0x01);
            WriteRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot), 0x00);
        }
        return;
    }

    // Four brick pieces, two table entries apart (`TXA / CLC / ADC #$02`
    // where SMB1 has `INX INX`).
    ApplyBounceSpriteGravity(table);
    UpdateXPosition(table);
    ApplyBounceSpriteGravity(static_cast<uint8_t>(table + 2));
    UpdateXPosition(static_cast<uint8_t>(table + 2));
    ComputeBounceSpritePositions(slot);
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + kSlotBounceSpr), 0x04);
    DrawBrickShatterSprites(slot);

    if (SlotRead(kRAM_BounceSpr_YPosHi, slot) == 0) {
        return;
    }
    // The pieces have fallen off the bottom of the screen.
    if (0xF0 < SlotRead(kRAM_BounceSpr_YPosLo, static_cast<uint8_t>(slot + 2))) {
        SlotWrite(kRAM_BounceSpr_YPosLo, static_cast<uint8_t>(slot + 2), 0xF0);
    }
    if (SlotRead(kRAM_BounceSpr_YPosLo, slot) >= 0xF0) {
        WriteRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot), 0x00);
    }
}

// CODE_0DBF46: the bounce sprite's own gravity. The USA arm's $50 is a
// touch weaker than the European build's $58.
void Game::ApplyBounceSpriteGravity(uint8_t slot) {
    UpdateYPosition(slot, 0x00, kBounceSpriteGravity, 0x00, kBounceSpriteFallConstants[1]);
}

// CODE_0DFD56: screen positions for both halves of a bounce slot, into
// entries 4 and 5 of the shared per-sprite screen tables.
void Game::ComputeBounceSpritePositions(uint8_t slot) {
    ComputeScreenPosition(static_cast<uint8_t>(slot + kSlotBounceSpr), 0x04);
    ComputeScreenPosition(static_cast<uint8_t>(slot + 2 + kSlotBounceSpr), 0x05);
}

// CODE_0DBE77: a bounce sprite that finished puts its tile back into the
// Map16 buffer and queues the stripe that pushes it into VRAM.
void Game::RevertBouncedBlocks() {
    for (int slot = 1; slot >= 0; --slot) {
        const uint8_t index = static_cast<uint8_t>(slot);
        unknownRAM009E_ = index;
        if (SlotRead(kRAM_RevertBlockStateFlag, index) == 0) {
            continue;
        }
        scratch06_ = SlotRead(kRAM_BlockXPosIndex, index);
        scratch07_ = 0x05;
        scratch02_ = SlotRead(kRAM_BlockYPosIndex, index);
        const uint8_t tile = SlotRead(kRAM_BlockTile, index);
        const uint16_t column = static_cast<uint16_t>(scratch06_ | (scratch07_ << 8));
        WriteRam(static_cast<uint16_t>(column + scratch02_), tile);
        // CODE_0D9057 = CODE_0D9063 plus this pair of counters.
        QueueRevertedBlockStripe(tile, index);
        ++blocksThatChangedStateCounter_;
        SlotWrite(kRAM_RevertBlockStateFlag, index,
                  static_cast<uint8_t>(SlotRead(kRAM_RevertBlockStateFlag, index) - 1));
        SlotWrite(kRAM_RevertBlockStateFlag, index, 0x00);
    }
}

// CODE_0DF348: the single 16x16 tile a bumped block draws.
void Game::DrawBumpedBlockSprite(uint8_t slot) {
    const uint32_t y = bus_.Read8(kSpriteOAMIndexTable + 0x0C + slot);
    const uint32_t oam = kOAMBuffer + y;
    bus_.Write8(oam + 0, ReadRam(static_cast<uint16_t>(kTblScreenXLo + 0x04)));
    bus_.Write8(oam + 1, ReadRam(static_cast<uint16_t>(kTblScreenY + 0x04)));
    bus_.Write8(oam + 3, 0x2B);
    bus_.Write8(kOAMTileSizeBuffer + y, 0x02);
    // An emptied item block uses tile 0, everything else tile 2.
    bus_.Write8(oam + 2, (SlotRead(kRAM_BlockTile, slot) == kTile_UsedBlock) ? 0x00 : 0x02);

    scratch00E5_ = SlotRead(kRAM_BounceSpr_XPosHi, slot);
    scratch00E4_ = SlotRead(kRAM_BounceSpr_XPosLo, slot);
    const uint16_t position = static_cast<uint16_t>(scratch00E4_ | (scratch00E5_ << 8));
    const uint16_t distance = static_cast<uint16_t>(position - scratch0042_);
    scratch00E4_ = static_cast<uint8_t>(distance & 0xFF);
    scratch00E5_ = static_cast<uint8_t>(distance >> 8);
    if (scratch00E5_ != 0) {
        bus_.Write8(kOAMTileSizeBuffer + y, 0x03);
    }
}

// CODE_0DF39C: the four pieces of a broken brick. The two `INY`s before the
// shared Y-position writers turn them into tile and property writes.
void Game::DrawBrickShatterSprites(uint8_t slot) {
    uint8_t property;
    uint8_t tile;
    if (playerCurrentState_ == 0x05) {
        property = 0x2C;
        tile = 0x75;
    } else {
        property = 0x2A;
        tile = 0x84;
    }
    scratch00_ = property;
    const uint32_t base = bus_.Read8(kSpriteOAMIndexTable + 0x0C + slot);
    const uint32_t oam = kOAMBuffer + base;
    // CODE_0DEB84 with Y = base + 1: the .Tile byte of slots 0-3.
    for (int n = 0; n < 4; ++n) {
        bus_.Write8(oam + n * 4 + 2, tile);
    }
    // ...and with Y = base + 2: the .Prop byte, animated on the frame counter.
    const uint8_t animatedProperty =
        static_cast<uint8_t>(((frameCounter_ << 4) & 0xC0) | property);
    for (int n = 0; n < 4; ++n) {
        bus_.Write8(oam + n * 4 + 3, animatedProperty);
    }

    const uint8_t topY = ReadRam(static_cast<uint16_t>(kTblScreenY + 0x04));
    const uint8_t clampedTop = (topY < 0xF0) ? topY : 0xF0;
    bus_.Write8(oam + 0 * 4 + 1, clampedTop);
    bus_.Write8(oam + 1 * 4 + 1, clampedTop);

    const uint8_t leftX = ReadRam(static_cast<uint16_t>(kTblScreenXLo + 0x04));
    bus_.Write8(oam + 0 * 4 + 0, leftX);
    // CODE_0DF3CE's tail: mirror the left piece around where the brick
    // started.
    bool carry = true;
    const uint8_t origin = SubWithBorrow(SlotRead(kRAM_BrickShatterXPos, slot), unknownRAM071C_, carry);
    scratch00_ = origin;
    carry = true;
    uint8_t mirrored = SubWithBorrow(origin, leftX, carry);
    mirrored = AddWithCarry(mirrored, origin, carry);
    mirrored = AddWithCarry(mirrored, 0x06, carry);
    bus_.Write8(oam + 1 * 4 + 0, mirrored);

    const uint8_t bottomY = ReadRam(static_cast<uint16_t>(kTblScreenY + 0x05));
    const uint8_t clampedBottom = (bottomY < 0xF0) ? bottomY : 0xF0;
    bus_.Write8(oam + 2 * 4 + 1, clampedBottom);
    bus_.Write8(oam + 3 * 4 + 1, clampedBottom);

    const uint8_t lowerX = ReadRam(static_cast<uint16_t>(kTblScreenXLo + 0x05));
    bus_.Write8(oam + 2 * 4 + 0, lowerX);
    carry = true;
    uint8_t lowerMirrored = SubWithBorrow(scratch00_, lowerX, carry);
    lowerMirrored = AddWithCarry(lowerMirrored, scratch00_, carry);
    lowerMirrored = AddWithCarry(lowerMirrored, 0x06, carry);
    bus_.Write8(oam + 3 * 4 + 0, lowerMirrored);

    // CODE_0DF418: hide or shrink the pieces that have left the screen.
    const uint8_t topOffscreen = ReadRam(static_cast<uint16_t>(kTblOffscreenBits + 0x04));
    if (IsNegative(topOffscreen)) {
        bus_.Write8(oam + 0 * 4 + 1, 0xF0);
        bus_.Write8(oam + 1 * 4 + 1, 0xF0);
    }
    if (topOffscreen != 0) {
        bus_.Write8(kOAMTileSizeBuffer + 0 * 4 + base, 0x01);
        bus_.Write8(kOAMTileSizeBuffer + 2 * 4 + base, 0x01);
    }
    const uint8_t bottomOffscreen = ReadRam(static_cast<uint16_t>(kTblOffscreenBits + 0x05));
    if (bottomOffscreen != 0) {
        bus_.Write8(kOAMTileSizeBuffer + 1 * 4 + base, 0x01);
        bus_.Write8(kOAMTileSizeBuffer + 3 * 4 + base, 0x01);
    }
}

// ---------------------------------------------------------------------------
// CODE_0DBA8C: the nine coin/hammer slots. A slot holding 1 is a coin
// rising out of a block; 2-$2F is a hammer in flight, which is the sprite
// engine's (M3).
// ---------------------------------------------------------------------------

void Game::ProcessCoinAndHammerSprites() {
    for (int index = 8; index >= 0; --index) {
        const uint8_t slot = static_cast<uint8_t>(index);
        unknownRAM009E_ = slot;
        const uint8_t state = SlotRead(kRAM_CoinSpr_State, slot);
        if (state == 0) {
            continue;
        }
        if (IsNegative(state)) {
            ProcessHammerSprite(slot); // CODE_0DB990 -- M3
            continue;
        }
        if (state != 0x01) {
            // CODE_0DBA9D: a thrown hammer drifts with the screen.
            SlotWrite(kRAM_CoinSpr_State, slot, static_cast<uint8_t>(state + 1));
            bool carry = false;
            SlotWrite(kRAM_CoinSpr_XPosLo, slot,
                      AddWithCarry(SlotRead(kRAM_CoinSpr_XPosLo, slot), unknownRAM0775_, carry));
            SlotWrite(kRAM_CoinSpr_XPosHi, slot,
                      AddWithCarry(SlotRead(kRAM_CoinSpr_XPosHi, slot), 0x00, carry));
            if (SlotRead(kRAM_CoinSpr_State, slot) == 0x30) {
                SlotWrite(kRAM_CoinSpr_State, slot, 0x00);
                continue;
            }
        } else {
            // CODE_0DBAC1: a coin rising out of a block. `LDA #$06 / STA $02
            // / LSR / STA $01` leaves 3 in $01 although the friction half
            // of CODE_0DBF7E is not asked for.
            scratch01_ = kCoinFriction;
            UpdateYPosition(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x00, kCoinGravity,
                            kCoinFriction, kCoinMaxYSpeed);
            if (SlotRead(kRAM_CoinSpr_YSpeed, slot) == 0x05) {
                SlotWrite(kRAM_CoinSpr_State, slot,
                          static_cast<uint8_t>(SlotRead(kRAM_CoinSpr_State, slot) + 1));
            }
        }
        // CODE_0DBAE0
        if (SlotRead(kRAM_CoinSpr_YSpeed, slot) == 0) {
            QueueCoinScoreSprite(slot); // CODE_0FEB15
        }
        ComputeScreenPosition(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x06); // CODE_0DFD46
        ComputeOffscreenFlags(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x06); // CODE_0DFDCD
        // CODE_0DE93B adds $0D, not the $11 the two routines above use.
        // That is what the ROM does; the coin's hitbox is never read.
        ComputeHitbox(static_cast<uint8_t>(slot + kSlotBounceSpr), 0x06);
        ClampHitboxToScreen(static_cast<uint8_t>(slot + kSlotBounceSpr));
        DrawSpinningCoinSprite(slot); // CODE_0FEB37
    }
}

// CODE_0DBA7A: the last free coin slot, searching 8 down to 6. If all three
// are busy it reuses slot 8. `carry` is threaded because both callers go
// straight on to an SBC/ADC that reads it: the search leaves it set
// whenever the loop ran (the `CPY #$05` that ends each pass), and untouched
// when slot 8 was free straight away.
uint8_t Game::FindFreeCoinSlot(bool& carry) {
    uint8_t y = 0x08;
    while (SlotRead(kRAM_CoinSpr_State, y) != 0) {
        --y;
        carry = (y >= 0x05); // CPY #$05
        if (y == 0x05) {
            y = 0x08;
            break;
        }
    }
    WriteRam(0x06B7, y);
    return y;
}

// CODE_0DBA2C: the coin an item block gives up, placed from the bounce
// sprite's own position. The dispatch that reaches this clears the carry
// (the `ASL` on an index of $0E or less), so a coin taking the first free
// slot lands one pixel higher than one that had to search.
void Game::SpawnCoinSpriteFromBounce(uint8_t slot) {
    bool carry = false;
    const uint8_t coin = FindFreeCoinSlot(carry);
    SlotWrite(kRAM_CoinSpr_XPosHi, coin, SlotRead(kRAM_BounceSpr_XPosHi, slot));
    SlotWrite(kRAM_CoinSpr_XPosLo, coin,
              static_cast<uint8_t>(SlotRead(kRAM_BounceSpr_XPosLo, slot) | 0x05));
    SlotWrite(kRAM_CoinSpr_YPosLo, coin,
              SubWithBorrow(SlotRead(kRAM_BounceSpr_YPosLo, slot), 0x10, carry));
    StartCoinSprite(coin, slot);
}

// CODE_0DBA46: the coin that was sitting on top of the block, placed from
// the Map16 column and row the probe left in $06/$02. The carry into the
// `ADC #$20` is bit 4 of $06, left by the fourth `ASL`.
void Game::SpawnCoinSpriteFromBlock(uint8_t slot) {
    // The four ASLs that shift $06 into place run *after* CODE_0DBA7A, so the
    // `ADC #$20` below always takes bit 4 of $06 -- whatever carry the slot
    // search left is gone (until 2026-09-24 the port let the search's
    // carry through when coin slot 8 was busy).
    bool searchCarry = false;
    const uint8_t coin = FindFreeCoinSlot(searchCarry);
    bool carry = (scratch06_ & 0x10) != 0;
    SlotWrite(kRAM_CoinSpr_XPosHi, coin, SlotRead(kRAM_CoinSprBlockPosXHi, slot));
    SlotWrite(kRAM_CoinSpr_XPosLo, coin, static_cast<uint8_t>((scratch06_ << 4) | 0x05));
    SlotWrite(kRAM_CoinSpr_YPosLo, coin, AddWithCarry(scratch02_, 0x20, carry));
    StartCoinSprite(coin, slot);
}

// CODE_0DBA61: the shared tail -- launch it, score it, count it. $9E keeps
// the *block* slot, not the coin's.
void Game::StartCoinSprite(uint8_t coinSlot, uint8_t blockSlot) {
    SlotWrite(kRAM_CoinSpr_YSpeed, coinSlot, kCoinInitialYSpeed);
    SlotWrite(kRAM_CoinSpr_YPosHi, coinSlot, 0x01);
    SlotWrite(kRAM_CoinSpr_State, coinSlot, 0x01);
    soundCh3_ = kSound0063_Coin; // the same 1 that was just stored
    unknownRAM009E_ = blockSlot;
    GivePlayerCoin(); // CODE_0DBAFF
    ++unknownRAM0748_;
}

// CODE_0FEB15: when the coin reaches the top of its arc, arm the "200
// points" popup that rises out of it.
void Game::QueueCoinScoreSprite(uint8_t slot) {
    WriteRam(0x0E6D, static_cast<uint8_t>(SlotRead(kRAM_CoinSpr_YPosLo, slot) + 0x04));
    WriteRam(0x0E70, SlotRead(kRAM_CoinSpr_XPosLo, slot));
    WriteRam(0x0E71, SlotRead(kRAM_CoinSpr_XPosHi, slot));
    WriteRam(0x0E6E, 0x06);
    WriteRam(0x0E6F, 0x00);
}

// CODE_0FEB37: the spinning coin, and the popup it turns into once it
// starts falling again.
void Game::DrawSpinningCoinSprite(uint8_t slot) {
    const uint32_t y = bus_.Read8(kSpriteOAMIndexTable + 0x1D + slot);
    if (SlotRead(kRAM_CoinSpr_State, slot) >= 0x02) {
        DrawSettlingCoinSprite(slot, y); // CODE_0FEA12
        return;
    }
    if (!IsNegative(SlotRead(kRAM_CoinSpr_YSpeed, slot))) {
        DrawCoinScorePopup(); // CODE_0FE995
        return;
    }
    // CODE_0FEB4D: the USA build does not clamp the coin's Y here (the
    // clamp is the `== $00` arm of `(!ROM_SMAS_U|!ROM_SMAS_J1)`).
    const uint32_t oam = kOAMBuffer + y;
    bus_.Write8(oam + 1, SlotRead(kRAM_CoinSpr_YPosLo, slot));
    const uint8_t screenX =
        static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kTblScreenXLo + 0x06)) - 0x04);
    scratch00E4_ = screenX;
    bus_.Write8(kOAMTileSizeBuffer + y, (screenX >= 0xF0) ? 0x03 : 0x02);
    bus_.Write8(oam + 0, screenX);
    bus_.Write8(oam + 2, kSpinningCoinTiles[(frameCounter_ >> 1) & 0x03]);
    bus_.Write8(oam + 3, 0x28);
}

// CODE_0FEA12: once the coin has fallen at full speed it turns into a
// single tile that creeps back up a pixel every other frame while the
// score popup expands behind it.
void Game::DrawSettlingCoinSprite(uint8_t slot, uint32_t y) {
    if ((frameCounter_ & 0x01) == 0) {
        SlotWrite(kRAM_CoinSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_CoinSpr_YPosLo, slot) - 1));
    }
    const uint32_t oam = kOAMBuffer + y;
    bus_.Write8(oam + 1, SlotRead(kRAM_CoinSpr_YPosLo, slot));
    bus_.Write8(oam + 0, ReadRam(static_cast<uint16_t>(kTblScreenXLo + 0x06)));
    // The `CMP #$F8` here tests the $02 that was just loaded, not a
    // position, so the large-size branch below it can never be taken.
    bus_.Write8(kOAMTileSizeBuffer + y, 0x02);
    bus_.Write8(oam + 3, 0x23);
    bus_.Write8(oam + 2, 0x2E);
    DrawCoinScorePopup();
}

// CODE_0FE995: the "200 points" that expands out of a collected coin. $0E6E
// counts frames per step, $0E6F is the step (0 = just the plain tile, 1-5
// the expanding pair of rows).
void Game::DrawCoinScorePopup() {
    const uint32_t y = bus_.Read8(kSpriteOAMIndexTable + 0x0E);
    const uint16_t position = static_cast<uint16_t>(ReadRam(0x0E70) | (ReadRam(0x0E71) << 8));
    const uint16_t relative = static_cast<uint16_t>(position - scratch0042_);
    WriteRam(0x0E6B, static_cast<uint8_t>(relative & 0xFF));
    WriteRam(0x0E6C, static_cast<uint8_t>(relative >> 8));
    const uint8_t screenX = static_cast<uint8_t>(relative & 0xFF);
    const uint8_t popupY = ReadRam(0x0E6D);

    // CODE_0FEB06: the OAM entries at Y+0 and Y+4 -- whichever X it was
    // handed -- go to the small size near the right edge.
    auto shrinkIfNearEdge = [&](uint8_t x) {
        if (x >= 0xF8) {
            bus_.Write8(kOAMTileSizeBuffer + 0 * 4 + y, 0x01);
            bus_.Write8(kOAMTileSizeBuffer + 1 * 4 + y, 0x01);
        }
    };

    const uint8_t step = ReadRam(0x0E6F);
    if (step == 0) {
        const uint32_t oam = kOAMBuffer + y;
        bus_.Write8(oam + 1, popupY);
        shrinkIfNearEdge(screenX);
        bus_.Write8(oam + 0, screenX);
        bus_.Write8(oam + 2, 0x26);
        bus_.Write8(oam + 3, 0x29);
        WriteRam(0x0E6E, static_cast<uint8_t>(ReadRam(0x0E6E) - 1));
        if (ReadRam(0x0E6E) == 0) {
            WriteRam(0x0E6E, 0x06);
            WriteRam(0x0E6F, static_cast<uint8_t>(step + 1));
        }
        return;
    }
    // CODE_0FE9D5: the USA arm is the inline block, the *if* arm of
    // `(!ROM_SMAS_U|!ROM_SMAS_J1)`.
    if (step >= 0x06) {
        return;
    }
    const uint32_t oam = kOAMBuffer + y;
    const uint8_t left = static_cast<uint8_t>(kScorePopupLeftX[step] + screenX);
    bus_.Write8(oam + 0 * 4 + 0, left);
    bus_.Write8(oam + 1 * 4 + 0, left);
    shrinkIfNearEdge(left);
    const uint8_t top = static_cast<uint8_t>(kScorePopupY[step] + popupY);
    bus_.Write8(oam + 0 * 4 + 1, top);
    bus_.Write8(oam + 1 * 4 + 1, static_cast<uint8_t>(top + 0x08));
    const uint8_t right = static_cast<uint8_t>(kScorePopupRightX[step] + screenX);
    bus_.Write8(oam + 2 * 4 + 0, right);
    bus_.Write8(oam + 3 * 4 + 0, right);
    // Y has not moved, so this is the *left* pair's size entries again: a
    // right pair near the edge never gets its own. Retail behaviour.
    shrinkIfNearEdge(right);
    bus_.Write8(oam + 2 * 4 + 1, top);
    bus_.Write8(oam + 3 * 4 + 1, static_cast<uint8_t>(top + 0x08));

    // CODE_0FE9EC: four tiles from the row for this step, counted in $04.
    const uint32_t row = static_cast<uint32_t>(step - 1) * 4;
    for (uint32_t n = 0; n < 4; ++n) {
        bus_.Write8(oam + n * 4 + 2, kScorePopupTiles[row + n]);
        bus_.Write8(oam + n * 4 + 3, kScorePopupProperties[row + n]);
    }
    scratch04_ = 0xFF; // `DEC $04 / BPL` runs it down past zero
    WriteRam(0x0E6E, static_cast<uint8_t>(ReadRam(0x0E6E) - 1));
    if (ReadRam(0x0E6E) == 0) {
        WriteRam(0x0E6E, 0x06);
        WriteRam(0x0E6F, static_cast<uint8_t>(step + 1));
    }
}

// ---------------------------------------------------------------------------
// CODE_0E877D: once the player has grabbed the flagpole, the castle's own
// tiles are re-uploaded so they draw in front of them as they walk in.
// Three stripe entries, with the VRAM addresses computed from the current
// Layer 1 write position. SMB1's SMB1_SpawnCastleTilesWithPriority less a
// dead `TYA`.
// ---------------------------------------------------------------------------

void Game::SpawnCastleTilesWithPriority() {
    const uint8_t* image = kCastleStripeImages[unknownRAM0EE6_ & 0x01];
    const uint16_t index = bus_.Read16(kStripeImageUploadIndex);
    const uint32_t start = kStripeImageUploadTable + index;
    // CODE_0E879B: copy until (and including) the $FFFF terminator.
    for (uint32_t offset = 0;; offset += 2) {
        const uint8_t low = image[offset];
        const uint8_t high = image[offset + 1];
        bus_.Write8(start + offset, low);
        bus_.Write8(start + offset + 1, high);
        if (low == 0xFF && high == 0xFF) {
            break;
        }
    }
    // Patch the three VRAM addresses. Bit 5 of the Layer 1 position
    // selects the second tilemap screen, which is folded into bit 10.
    uint16_t layer1 = static_cast<uint16_t>(unknownRAM0EF4_ | (unknownRAM0EF5_ << 8));
    if ((layer1 & 0x0020) != 0) {
        layer1 = static_cast<uint16_t>((layer1 & 0x0FDF) ^ 0x0400);
        unknownRAM0EF4_ = static_cast<uint8_t>(layer1 & 0xFF);
        unknownRAM0EF5_ = static_cast<uint8_t>(layer1 >> 8);
    }
    uint16_t address = static_cast<uint16_t>((layer1 + 0x02C1) & 0x0FDF);
    auto putSwapped = [&](uint32_t entry, uint16_t value) {
        const uint16_t swapped = static_cast<uint16_t>((value << 8) | (value >> 8)); // XBA
        bus_.Write8(start + entry, static_cast<uint8_t>(swapped & 0xFF));
        bus_.Write8(start + entry + 1, static_cast<uint8_t>(swapped >> 8));
    };
    putSwapped(0x00, address);
    ++address;
    if ((address & 0x0020) != 0) {
        address = static_cast<uint16_t>((address & 0x0FDF) ^ 0x0400);
    }
    putSwapped(0x0C, address);
    ++address;
    putSwapped(0x18, address);

    bus_.Write16(kStripeImageUploadIndex, static_cast<uint16_t>(index + 0x0024));
    unknownRAM0EE6_ = 0x00;
    stripeImageToUpload_ = 0x06;
}

} // namespace Games::SMBLL
