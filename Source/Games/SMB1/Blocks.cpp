// CODE_03BE7D (line 8847) and everything it reaches: bumping a block
// from below, the bounce sprite that rises out of it, the brick that
// shatters into four pieces, the coin that pops out of a block and the
// "200 points" popup that follows it.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.
//
// Two block bounce slots exist (RAM_SMB1_Level_BlockSlotIndex picks the
// next one), so the player can have two blocks in the air at once. A
// broken brick uses the same slot plus the *next two* entries of every
// parallel table for its second pair of pieces -- that is what the
// `INX INX` in CODE_03C027 and the `$6C,x` / `$AF,x` / `$0246,x`
// writes in CODE_03BFF5 are reaching.

#include "Games/SMB1/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Randomizer/Checks.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// DATA_03BE7B (USA at $03BE73 -- bank $03 is shifted -8 through this
// region), verified byte-exact against rom/: how far below the player's
// Y the bumped block sits, big/not-ducking first.
constexpr uint8_t kBumpedBlockYOffset[2] = {0x04, 0x12};

// DATA_03BF8F (USA at $03BF87), verified against rom/: every block tile
// that produces something when bumped. CODE_03BF9D searches it from the
// top down, so the index it returns is what picks the reward.
constexpr uint8_t kBumpableBlockTiles[14] = {
    0xE8, 0xE7, 0x62, 0x63, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x60, 0x61,
};

// DATA_03BF64 (USA at $03BF5C) as rewards rather than code pointers.
// The ROM's nine words are BF76 BC61 BC61 BF7E BF76 BF86 BF7A BC61 BF7E
// (label space), verified against rom/.
enum class BumpReward : uint8_t { PowerupType0, Coin, PowerupType3, Vine, PowerupType2 };
constexpr BumpReward kBumpRewards[9] = {
    BumpReward::PowerupType0, // CODE_03BF76
    BumpReward::Coin,         // CODE_03BC61
    BumpReward::Coin,
    BumpReward::PowerupType3, // CODE_03BF7E
    BumpReward::PowerupType0,
    BumpReward::Vine,         // CODE_03BF86
    BumpReward::PowerupType2, // CODE_03BF7A
    BumpReward::Coin,
    BumpReward::PowerupType3,
};

// DATA_03C155 (USA at $03C14D), verified against rom/. CODE_03C15B only
// reads entry 1, the bounce sprite's maximum fall speed.
constexpr uint8_t kBounceSpriteFallConstants[6] = {0x06, 0x08, 0xA0, 0x00, 0x80, 0x00};
constexpr uint8_t kBounceSpriteGravity = 0x50;  // the USA arm of CODE_03C15B

// A rising coin's flight (CODE_03BCF6).
constexpr uint8_t kCoinGravity = 0x50;
constexpr uint8_t kCoinMaxYSpeed = 0x06;
constexpr uint8_t kCoinInitialYSpeed = 0xFB;

// DATA_05DCE7 (USA at $05DC9C -- bank $05 is shifted -$4B here, not the
// -$51 that puts DATA_05ED91 at $05ED40), verified against rom/: the
// spinning coin's four animation tiles.
constexpr uint8_t kSpinningCoinTiles[4] = {0x28, 0x2A, 0x2C, 0x2E};

// DATA_05DC80 / DATA_05DC86 / DATA_05DC8C (USA at $05DC35, contiguous),
// verified against rom/: the "200 points" popup's per-step X and Y
// displacements as it expands out of the coin.
constexpr uint8_t kScorePopupLeftX[6] = {0x00, 0xFC, 0xFB, 0xFA, 0xFA, 0xFA};
constexpr uint8_t kScorePopupRightX[6] = {0x00, 0x04, 0x05, 0x06, 0x06, 0x06};
constexpr uint8_t kScorePopupY[6] = {0x00, 0xFC, 0xFC, 0xFE, 0xFE, 0xFF};

// DATA_05DC92 / DATA_05DCA6 (USA at $05DC47 / $05DC5B), verified against
// rom/: the popup's four tiles and their properties, per step.
constexpr uint8_t kScorePopupTiles[20] = {
    0x27, 0x27, 0x28, 0x28, 0x36, 0x37, 0x36, 0x37, 0x36, 0x37,
    0x36, 0x37, 0x38, 0x29, 0x38, 0x29, 0x38, 0x29, 0x38, 0x29,
};
constexpr uint8_t kScorePopupProperties[20] = {
    0x29, 0xA9, 0x29, 0xA9, 0x29, 0x29, 0x69, 0x69, 0x29, 0x29,
    0x69, 0x69, 0x29, 0x29, 0x69, 0x69, 0x29, 0x29, 0x69, 0x69,
};

// DATA_048C9E and DATA_048CC4 (both unshifted in the USA ROM), verified
// byte-exact against rom/: the two stripe images that put the castle's
// own tiles in front of the player at the end of a level. Each is three
// 12-byte entries and an $FFFF terminator; CODE_048CEE picks between
// them on bit 0 of $0EE6 and patches the three VRAM addresses in.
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

} // namespace

// ---------------------------------------------------------------------------
// CODE_03BE7D (line 8847): the player's head hit `tile`. Decide what the
// block turns into, stage the bounce sprite and start it moving.
// ---------------------------------------------------------------------------

void Game::BumpBlock(uint8_t tile) {
    if (guestTriggersOnly_) return; // not in the cartridge: a guest player's own (GuestPlayer.cpp)
    if (GuestPlayerEngineBump()) return; // not in the cartridge: a guest player engine reports it (SmbPlayerGuest.inc)
    const uint8_t bumpedTile = tile; // the original PHA/PLA
    uint8_t slot = blockSlotIndex_;
    // A big player breaks bricks ($12), a small one only bumps them ($11).
    WriteRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot),
             (playerCurrentSize_ != 0) ? 0x11 : 0x12);
    QueueRevertedBlockStripe(0x00, blockSlotIndex_); // CODE_03939B: blank the block for now

    slot = blockSlotIndex_;
    SlotWrite(kRAM_BlockYPosIndex, slot, scratch02_);
    SlotWrite(kRAM_BlockXPosIndex, slot, scratch06_);
    const uint16_t column = static_cast<uint16_t>(scratch06_ | (scratch07_ << 8));

    // CODE_03BF9D against what is actually in the Map16 buffer right now.
    uint8_t rewardIndex = 0; // only CODE_03BF34 acts on it, from $05
    const uint8_t currentTile = ReadRam(static_cast<uint16_t>(column + scratch02_));
    const bool bumpable = FindBumpableBlockTile(currentTile, rewardIndex);
    if (bumpable) {
        ReportPickup(Randomizer::CheckKind::Block, lastProbeColumn_, lastProbeRow_); // not in the cartridge
    }
    (void)rewardIndex;
    scratch00_ = currentTile; // `STA $00`

    uint8_t restoredTile = currentTile;
    if (playerCurrentSize_ == 0) {
        restoredTile = 0x00; // TYA with Y = CurrentSize = 0
    }
    if (bumpable) {
        // CODE_03BEAA: a block with something in it never breaks, and it
        // comes back as the used-block tile $FC.
        WriteRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot), 0x11);
        restoredTile = 0xFC;
        if (currentTile == 0x5B || currentTile == 0x60) {
            // CODE_03BEBC: the multi-coin block keeps its own tile until
            // its timer runs out, and starts that timer on the first hit.
            if (tenCoinBlockHasBeenHitFlag_ == 0) {
                timers0788_[0x25] = 0x0B; // Player_10CoinBlockGivesCoinsTimer $07AD
                ++tenCoinBlockHasBeenHitFlag_;
            }
            restoredTile = (timers0788_[0x25] != 0) ? currentTile : 0xFC;
        }
    }
    // CODE_03BED1
    SlotWrite(kRAM_BlockTile, slot, restoredTile);
    SpawnBlockBounceSprite(slot);
    WriteRam(static_cast<uint16_t>(column + scratch02_), 0x27); // the bumped-block tile
    WriteRam(0x078C, 0x10);                                     // USA; the E arm uses $0C
    scratch05_ = bumpedTile;

    // CODE_03BEEA: the block ends up on the 16-pixel grid above the
    // player's head -- further above a small or ducking player.
    const uint8_t offsetIndex =
        (playerIsDuckingFlag_ != 0 || playerCurrentSize_ != 0) ? 1 : 0;
    SlotWrite(kRAM_BounceSpr_YPosLo, slot,
              static_cast<uint8_t>((playerYPosLo_ + kBumpedBlockYOffset[offsetIndex]) & 0xF0));

    if (ReadRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot)) == 0x11) {
        BumpItemBlock(slot);
    } else {
        BreakBrick(slot);
    }
    // CODE_03BF0C: the other slot is next.
    blockSlotIndex_ = static_cast<uint8_t>(blockSlotIndex_ ^ 0x01);
}

// CODE_03BF15: put the bounce sprite on the 16-pixel grid at the
// player's X. $0E16/$0E17 are what the level's "a block changed here"
// bookkeeping reads.
void Game::SpawnBlockBounceSprite(uint8_t slot) {
    bool carry = false;
    const uint8_t xLow = AddWithCarry(playerXPosLo_, 0x08, carry);
    const uint8_t snapped = static_cast<uint8_t>(xLow & 0xF0); // AND leaves the carry alone
    SlotWrite(kRAM_BounceSpr_XPosLo, slot, snapped);
    bus_.Write8(0x000E16, snapped);
    const uint8_t xHigh = AddWithCarry(playerXPosHi_, 0x00, carry);
    SlotWrite(kRAM_BounceSpr_XPosHi, slot, xHigh);
    SlotWrite(kRAM_CoinSprBlockPosXHi, slot, xHigh);
    bus_.Write8(0x000E17, xHigh);
    SlotWrite(kRAM_BounceSpr_YPosHi, slot, playerYPosHi_);
}

// CODE_03BF9D: is `tile` one of the fourteen tiles that give something
// up? Searched from index $0D downwards, which is what makes the later
// entries (the coin blocks) win ties.
bool Game::FindBumpableBlockTile(uint8_t tile, uint8_t& index) {
    for (int y = 13; y >= 0; --y) {
        if (tile == kBumpableBlockTiles[y]) {
            index = static_cast<uint8_t>(y);
            return true;
        }
    }
    index = 0xFF;
    return false;
}

// CODE_03BF34: an item block. It rises as one tile and hands out
// whatever DATA_03BF64 says.
void Game::BumpItemBlock(uint8_t slot) {
    CollectCoinAboveBumpedBlock(slot);
    soundCh1_ = kSound0060_HitHead;
    SlotWrite(kRAM_BounceSpr_XSpeed, slot, 0x00);
    SlotWrite(kRAM_BounceSpr_SubYSpeed, slot, 0x00);
    playerYSpeed_ = 0x00;
    SlotWrite(kRAM_BounceSpr_YSpeed, slot, 0xFE);

    uint8_t index = 0;
    if (!FindBumpableBlockTile(scratch05_, index)) {
        return; // CODE_03BF8E: nothing in it after all
    }
    // CODE_03BF4E: fold the fourteen tiles down onto the nine rewards.
    if (index >= 0x09) {
        index = static_cast<uint8_t>(index - 0x05);
    }
    switch (kBumpRewards[index]) {
        case BumpReward::Coin:
            SpawnCoinSpriteFromBounce(slot);
            return;
        case BumpReward::Vine:
            // CODE_03BF86: the vine grows out of the block in sprite slot 9.
            InitializeVineSprite(blockSlotIndex_);
            return;
        case BumpReward::PowerupType0:
            WriteRam(kRAM_Powerup_PowerupType, 0x00);
            break;
        case BumpReward::PowerupType2:
            WriteRam(kRAM_Powerup_PowerupType, 0x02);
            break;
        case BumpReward::PowerupType3:
            WriteRam(kRAM_Powerup_PowerupType, 0x03);
            break;
    }
    SpawnPowerupFromBlock(slot);
}

// CODE_03BFCE: a coin sitting directly on top of the block the player
// just hit is collected by the bump, not by touching it.
void Game::CollectCoinAboveBumpedBlock(uint8_t slot) {
    (void)slot; // the original reloads X from BlockSlotIndex here
    const uint8_t blockSlot = blockSlotIndex_;
    if (scratch02_ == 0) {
        return; // the block is on the top row, so there is nothing above it
    }
    scratch02_ = static_cast<uint8_t>(scratch02_ - 0x10);
    const uint16_t column = static_cast<uint16_t>(scratch06_ | (scratch07_ << 8));
    if (ReadRam(static_cast<uint16_t>(column + scratch02_)) != 0xE9) {
        return;
    }
    ReportPickup(Randomizer::CheckKind::Coin, lastProbeColumn_, lastProbeRow_ - 1); // not in the cartridge
    WriteRam(static_cast<uint16_t>(column + scratch02_), 0x00);
    soundCh3_ = kSound0063_Coin;
    QueueErasedTileStripe(blockSlot); // CODE_039380
    SpawnCoinSpriteFromBlock(blockSlot);
}

// CODE_03BFA9: a brick a big player hit. It shatters, and the pieces are
// two bounce-table entries wide.
void Game::BreakBrick(uint8_t slot) {
    CollectCoinAboveBumpedBlock(slot);
    SlotWrite(kRAM_RevertBlockStateFlag, slot, 0x01);
    if (soundCh3_ == 0) {
        soundCh3_ = kSound0063_BreakBlock;
    }
    StartBrickShatter(slot);
    // Retail glitch, flagged in the disassembly: this should be #$01.
    // #$FE leaves the player rising slowly into the gap the brick left,
    // where the side probes catch the blocks either side and kill his
    // horizontal speed. Options::nesBrickBounce uses the #$01 the listing
    // names instead, so he falls away from the brick at once.
    playerYSpeed_ = options_.nesBrickBounce ? 0x01 : 0xFE;
    WriteRam(0x014A, 0x05);
    AddScoreAndBufferStripe(); // CODE_03BD5D
}

// CODE_03BFF5: give the four brick pieces their starting speeds. The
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

// CODE_03BD88 + SMB1_NorSpr02E_Powerup_InitializationRt: put the
// power-up in sprite slot 9, sitting on top of the block. Its per-frame
// routine is the sprite engine's (M3); this is the whole spawn.
void Game::SpawnPowerupFromBlock(uint8_t slot) {
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + 0x09), kSpriteID_Powerup);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + 0x09), SlotRead(kRAM_BounceSpr_XPosHi, slot));
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosLo + 0x09), SlotRead(kRAM_BounceSpr_XPosLo, slot));
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosHi + 0x09), 0x01);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + 0x09),
             static_cast<uint8_t>(SlotRead(kRAM_BounceSpr_YPosLo, slot) - 0x08));
    InitializePowerupSprite();
}

void Game::InitializePowerupSprite() {
    WriteRam(0x0032, 0x01); // $32: the power-up's own state
    WriteRam(0x0019, 0x01);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_HitboxSizeIndex + 0x09), 0x03);
    uint8_t type = ReadRam(kRAM_Powerup_PowerupType);
    if (type < 0x02) {
        // CODE_03BDB3: a mushroom becomes a flower once the player is big.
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
// CODE_03C027 (line 9104): one frame of one bounce slot.
// ---------------------------------------------------------------------------

void Game::ProcessBouncedBlockSprite(uint8_t slot) {
    const uint8_t state = ReadRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot));
    if (state == 0) {
        return;
    }
    const uint8_t kind = static_cast<uint8_t>(state & 0x0F); // $11 -> 1, $12 -> 2
    const uint8_t table = static_cast<uint8_t>(slot + kSlotBounceSpr);

    if (kind == 1) {
        // CODE_03C06A: a whole block rising and falling back into place.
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

    // CODE_03C03A: four brick pieces, two table entries apart.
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
    // CODE_03C053: the pieces have fallen off the bottom of the screen.
    if (0xF0 < SlotRead(kRAM_BounceSpr_YPosLo, static_cast<uint8_t>(slot + 2))) {
        SlotWrite(kRAM_BounceSpr_YPosLo, static_cast<uint8_t>(slot + 2), 0xF0);
    }
    if (SlotRead(kRAM_BounceSpr_YPosLo, slot) >= 0xF0) {
        WriteRam(static_cast<uint16_t>(kRAM_BounceSpr_State + slot), 0x00);
    }
}

// CODE_03C15B: the bounce sprite's own gravity. The USA arm's $50 is a
// touch weaker than the European build's $58.
void Game::ApplyBounceSpriteGravity(uint8_t slot) {
    UpdateYPosition(slot, 0x00, kBounceSpriteGravity, 0x00, kBounceSpriteFallConstants[1]);
}

// CODE_03FD40: screen positions for both halves of a bounce slot, into
// entries 4 and 5 of the shared per-sprite screen tables.
void Game::ComputeBounceSpritePositions(uint8_t slot) {
    ComputeScreenPosition(static_cast<uint8_t>(slot + kSlotBounceSpr), 0x04);
    ComputeScreenPosition(static_cast<uint8_t>(slot + 2 + kSlotBounceSpr), 0x05);
}

// CODE_03C08C: a bounce sprite that finished puts its tile back into the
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
        // CODE_039391 = CODE_03939D plus this pair of counters.
        QueueRevertedBlockStripe(tile, index);
        ++blocksThatChangedStateCounter_;
        SlotWrite(kRAM_RevertBlockStateFlag, index,
                  static_cast<uint8_t>(SlotRead(kRAM_RevertBlockStateFlag, index) - 1));
        SlotWrite(kRAM_RevertBlockStateFlag, index, 0x00);
    }
}

// CODE_03F358: the single 16x16 tile a bumped block draws.
void Game::DrawBumpedBlockSprite(uint8_t slot) {
    const uint32_t y = bus_.Read8(kSpriteOAMIndexTable + 0x0C + slot);
    const uint32_t oam = kOAMBuffer + y;
    bus_.Write8(oam + 0, ReadRam(static_cast<uint16_t>(kTblScreenXLo + 0x04)));
    bus_.Write8(oam + 1, ReadRam(static_cast<uint16_t>(kTblScreenY + 0x04)));
    bus_.Write8(oam + 3, 0x2B);
    bus_.Write8(kOAMTileSizeBuffer + y, 0x02);
    // $FC (an emptied item block) uses tile 0, everything else tile 2.
    bus_.Write8(oam + 2, (SlotRead(kRAM_BlockTile, slot) == 0xFC) ? 0x00 : 0x02);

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

// CODE_03F3AC: the four pieces of a broken brick. The two `INY`s before
// the shared Y-position writers turn them into tile and property writes,
// which is how one routine fills three different OAM fields.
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
    const uint32_t base = bus_.Read8(kSpriteOAMIndexTable + 0x0C + slot);
    const uint32_t oam = kOAMBuffer + base;
    // CODE_03EC3C with Y = base + 1: the .Tile byte of slots 0-3.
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
    // CODE_03F3E1: mirror the left piece around where the brick started.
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

    // CODE_03F41E: hide or shrink the pieces that have left the screen.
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
// CODE_03BCC1 (line 8569): the nine coin/hammer slots. A slot holding 1
// is a coin rising out of a block; 2-$2F is a hammer in flight, which is
// the sprite engine's (M3).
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
            ProcessHammerSprite(slot); // CODE_03BBC5 -- M3
            continue;
        }
        if (state != 0x01) {
            // CODE_03BCD2: a thrown hammer drifts with the screen.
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
            // CODE_03BCF6: a coin rising out of a block. `LDA #$06 / STA $02
            // / LSR / STA $01` leaves 3 in $01 although the friction half of
            // CODE_03C193 is not asked for.
            scratch01_ = 0x03;
            UpdateYPosition(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x00, kCoinGravity,
                            0x03, kCoinMaxYSpeed);
            if (SlotRead(kRAM_CoinSpr_YSpeed, slot) == 0x05) {
                SlotWrite(kRAM_CoinSpr_State, slot,
                          static_cast<uint8_t>(SlotRead(kRAM_CoinSpr_State, slot) + 1));
            }
        }
        // CODE_03BD15
        if (SlotRead(kRAM_CoinSpr_YSpeed, slot) == 0) {
            QueueCoinScoreSprite(slot);
        }
        ComputeScreenPosition(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x06); // CODE_03FD30
        ComputeOffscreenFlags(static_cast<uint8_t>(slot + kSlotHammerSpr), 0x06); // CODE_03FDB7
        // CODE_03E9BF adds $0D, not the $11 the two routines above use.
        // That is what the ROM does; the coin's hitbox is never read, so
        // nothing depends on it.
        ComputeHitbox(static_cast<uint8_t>(slot + kSlotBounceSpr), 0x06);
        ClampHitboxToScreen(static_cast<uint8_t>(slot + kSlotBounceSpr));
        DrawSpinningCoinSprite(slot);
    }
}

// CODE_03BCAF: the last free coin slot, searching 8 down to 6. If all
// three are busy it reuses slot 8. `carry` is threaded because both
// callers go straight on to an SBC/ADC that reads it: the search leaves
// it set whenever the loop ran (the `CPY #$05` that ends each pass),
// and untouched when slot 8 was free straight away.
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

// CODE_03BC61: the coin an item block gives up, placed from the bounce
// sprite's own position. The dispatch that reaches this clears the carry
// (CODE_03BF55's `ASL` on an index of 8 or less), so a coin taking the
// first free slot lands one pixel higher than one that had to search.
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

// CODE_03BC7B: the coin that was sitting on top of the block, placed
// from the Map16 column and row the probe left in $06/$02. The carry
// into the `ADC #$20` is bit 4 of $06, left by the fourth `ASL`.
void Game::SpawnCoinSpriteFromBlock(uint8_t slot) {
    // The four ASLs that shift $06 into place run *after* the slot search, so the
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

// CODE_03BC96: the shared tail -- launch it, score it, count it. $9E
// keeps the *block* slot, not the coin's; it is only there so the score
// routine can restore X.
void Game::StartCoinSprite(uint8_t coinSlot, uint8_t blockSlot) {
    SlotWrite(kRAM_CoinSpr_YSpeed, coinSlot, kCoinInitialYSpeed);
    SlotWrite(kRAM_CoinSpr_YPosHi, coinSlot, 0x01);
    SlotWrite(kRAM_CoinSpr_State, coinSlot, 0x01);
    soundCh3_ = kSound0063_Coin;
    unknownRAM009E_ = blockSlot;
    GivePlayerCoin(); // CODE_03BD34
    ++unknownRAM0748_;
}

// CODE_05DCC9: when the coin reaches the top of its arc, arm the "200
// points" popup that rises out of it.
void Game::QueueCoinScoreSprite(uint8_t slot) {
    bus_.Write8(0x000E6D, static_cast<uint8_t>(SlotRead(kRAM_CoinSpr_YPosLo, slot) + 0x04));
    bus_.Write8(0x000E70, SlotRead(kRAM_CoinSpr_XPosLo, slot));
    bus_.Write8(0x000E71, SlotRead(kRAM_CoinSpr_XPosHi, slot));
    bus_.Write8(0x000E6E, 0x06);
    bus_.Write8(0x000E6F, 0x00);
}

// SMB1_DrawSpinningCoinSprite ($05DCEB) and CODE_05DB49, the popup it
// turns into once it starts falling again.
void Game::DrawSpinningCoinSprite(uint8_t slot) {
    const uint32_t y = bus_.Read8(kSpriteOAMIndexTable + 0x1D + slot);
    if (SlotRead(kRAM_CoinSpr_State, slot) >= 0x02) {
        DrawSettlingCoinSprite(slot, y); // CODE_05DBC6
        return;
    }
    if (!IsNegative(SlotRead(kRAM_CoinSpr_YSpeed, slot))) {
        DrawCoinScorePopup();
        return;
    }
    // CODE_05DD01: USA does not clamp the coin's Y here.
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

// CODE_05DBC6: once the coin has fallen at full speed it turns into a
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
    // Reproduced rather than corrected.
    bus_.Write8(kOAMTileSizeBuffer + y, 0x02);
    bus_.Write8(oam + 3, 0x23);
    bus_.Write8(oam + 2, 0x2E);
    DrawCoinScorePopup();
}

// CODE_05DB49: the "200 points" that expands out of a collected coin.
// $0E6E counts frames per step, $0E6F is the step (0 = just the plain
// tile, 1-5 the expanding pair of rows).
void Game::DrawCoinScorePopup() {
    const uint32_t y = bus_.Read8(kSpriteOAMIndexTable + 0x0E);
    const uint16_t position =
        static_cast<uint16_t>(bus_.Read8(0x000E70) | (bus_.Read8(0x000E71) << 8));
    const uint16_t relative = static_cast<uint16_t>(position - scratch0042_);
    bus_.Write8(0x000E6B, static_cast<uint8_t>(relative & 0xFF));
    bus_.Write8(0x000E6C, static_cast<uint8_t>(relative >> 8));
    const uint8_t screenX = static_cast<uint8_t>(relative & 0xFF);
    const uint8_t popupY = bus_.Read8(0x000E6D);

    // CODE_05DCBA: the OAM entries at Y+0 and Y+4 -- whichever X it was
    // handed -- go to the small size near the right edge.
    auto shrinkIfNearEdge = [&](uint8_t x) {
        if (x >= 0xF8) {
            bus_.Write8(kOAMTileSizeBuffer + 0 * 4 + y, 0x01);
            bus_.Write8(kOAMTileSizeBuffer + 1 * 4 + y, 0x01);
        }
    };

    const uint8_t step = bus_.Read8(0x000E6F);
    if (step == 0) {
        const uint32_t oam = kOAMBuffer + y;
        bus_.Write8(oam + 1, popupY);
        shrinkIfNearEdge(screenX);
        bus_.Write8(oam + 0, screenX);
        bus_.Write8(oam + 2, 0x26);
        bus_.Write8(oam + 3, 0x29);
        bus_.Write8(0x000E6E, static_cast<uint8_t>(bus_.Read8(0x000E6E) - 1));
        if (bus_.Read8(0x000E6E) == 0) {
            bus_.Write8(0x000E6E, 0x06);
            bus_.Write8(0x000E6F, static_cast<uint8_t>(step + 1));
        }
        return;
    }
    // CODE_05DB89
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
    // Y has not moved, so CODE_05DCBA shrinks the *left* pair's entries
    // again and the right pair never gets its own. The port shrank slots 2
    // and 3 here until 2026-09-23 -- a retail quirk quietly corrected; found
    // porting SMBLL's identical CODE_0FE9D5.
    shrinkIfNearEdge(right);
    bus_.Write8(oam + 2 * 4 + 1, top);
    bus_.Write8(oam + 3 * 4 + 1, static_cast<uint8_t>(top + 0x08));

    // CODE_03DB9C: four tiles from the row for this step.
    const uint32_t row = static_cast<uint32_t>(step - 1) * 4;
    for (uint32_t n = 0; n < 4; ++n) {
        bus_.Write8(oam + n * 4 + 2, kScorePopupTiles[row + n]);
        bus_.Write8(oam + n * 4 + 3, kScorePopupProperties[row + n]);
    }
    scratch04_ = 0xFF; // `DEC $04 / BPL` runs it down past zero
    bus_.Write8(0x000E6E, static_cast<uint8_t>(bus_.Read8(0x000E6E) - 1));
    if (bus_.Read8(0x000E6E) == 0) {
        bus_.Write8(0x000E6E, 0x06);
        bus_.Write8(0x000E6F, static_cast<uint8_t>(step + 1));
    }
}

// ---------------------------------------------------------------------------
// SMB1_SpawnCastleTilesWithPriority ($048CEE): once the player has
// grabbed the flagpole, the castle's own tiles are re-uploaded so they
// draw in front of them as they walk in. Three stripe entries, with the
// VRAM addresses computed from the current Layer 1 write position.
// ---------------------------------------------------------------------------

void Game::SpawnCastleTilesWithPriority() {
    const uint8_t* image = kCastleStripeImages[unknownRAM0EE6_ & 0x01];
    uint16_t index = StripeIndex();
    const uint32_t start = kStripeImageUploadTable + index;
    // CODE_048D0C: copy until (and including) the $FFFF terminator.
    for (uint32_t offset = 0;; offset += 2) {
        const uint8_t low = image[offset];
        const uint8_t high = image[offset + 1];
        bus_.Write8(start + offset, low);
        bus_.Write8(start + offset + 1, high);
        if (low == 0xFF && high == 0xFF) {
            break;
        }
    }
    // CODE_048D22: patch the three VRAM addresses. Bit 5 of the Layer 1
    // position selects the second tilemap screen, which is folded into
    // bit 10 instead.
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

    SetStripeIndex(static_cast<uint16_t>(StripeIndex() + 0x0024));
    unknownRAM0EE6_ = 0x00;
    stripeImageToUpload_ = 0x06;
}

// Debug entry point (see the declaration in Game.h): put a tile into the
// Map16 buffer where the block probe would have found it, then run the
// real CODE_03BE7D against it.
void Game::DebugBumpBlock(uint8_t column, uint8_t row, uint8_t tile) {
    scratch06_ = static_cast<uint8_t>(column & 0x1F);
    scratch07_ = 0x05;
    scratch02_ = static_cast<uint8_t>((row % 13) * 0x10);
    const uint16_t address = static_cast<uint16_t>(0x0500 + scratch06_ + scratch02_);
    WriteRam(address, tile);
    BumpBlock(tile);
}

} // namespace Games::SMB1
