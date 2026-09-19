// Bowser: his initialization and behaviour, the bridge he stands on
// coming apart under him, and the fire he breathes. M3c.
//
//   SMB1_NorSpr02D_Bowser_InitializationRt   $03C918
//   SMB1_NorSpr02D_Bowser_MainRt             $03D55E
//   CODE_03D6D4 / CODE_03D6F9                his draw chain and fire delay
//   SMB1_InitializeBridgeSegmentSprite       $03D497
//   SMB1_ToadCutscene_State00_BridgeDestruction  $03D4D0
//   CODE_03C976 / CODE_03D70B / CODE_05CD01  the fire: spawn, flight, tiles
//
// Bowser takes two sprite slots: the one the sprite list gave him and a
// partner CODE_03C946 claims, whose position and status he mirrors every
// frame so the draw engine has twelve OAM entries to work with.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.

#include "Games/SMB1/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;

constexpr uint16_t kRAM_RandomByte1 = 0x07B7;            // RAM_SMB1_Global_RandomByte1,x
constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;         // $47,x
constexpr uint16_t kRAM_NorSpr_OAMProperty = 0x0257;    // $0257,x
constexpr uint16_t kRAM_NorSpr_SubXPos = 0x0402;        // $0402,x
constexpr uint16_t kRAM_PartnerSpriteSlot = 0x06CF;     // $06CF

// RAM_SMB1_NorSpr02D_Bowser_* and the bridge sprites' own tables.
constexpr uint16_t kRAM_Bowser_Slot = 0x0368;
constexpr uint16_t kRAM_Bowser_FacingPhase = 0x0363;     // bit 0 = which way he looks, bit 7 = breathing
constexpr uint16_t kRAM_Bowser_BridgeTimer = 0x0364;     // _WaitBeforeBreakingNextBridgeSegment
constexpr uint16_t kRAM_Bowser_XAcceleration = 0x0365;
constexpr uint16_t kRAM_Bowser_InitialXPosLo = 0x0366;
constexpr uint16_t kRAM_Bowser_BrokenBridgeSegments = 0x0369;
constexpr uint16_t kRAM_Bowser_UnusedBridgeSegmentIndex = 0x0334;
constexpr uint16_t kRAM_Bowser_CurrentHP = 0x0283;
constexpr uint16_t kRAM_Bowser_DrawPass = 0x036A;        // $036A
constexpr uint16_t kRAM_Bowser_FireCycleIndex = 0x0367;   // $0367
constexpr uint16_t kRAM_Bowser_TurnRange = 0x06DC;       // $06DC
constexpr uint16_t kRAM_Bowser_FireDelay = 0x079C;       // $079C
constexpr uint16_t kRAM_Bowser_MusicLatch = 0x0097;      // $97
constexpr uint16_t kRAM_BridgeSpr_SpriteSlotExistsFlag = 0x0300;
constexpr uint16_t kRAM_BridgeSpr_AnimationFrame = 0x030D;
constexpr uint16_t kRAM_BridgeSpr_XPosLo = 0x031A;
constexpr uint16_t kRAM_BridgeSpr_AnimationFrameTimer = 0x0327;

// The fire's own bookkeeping, and the "who is breathing" handshake
// between Bowser and the generator.
constexpr uint16_t kRAM_GeneratorDelay = 0x079B;
constexpr uint16_t kRAM_Fire_OwnerSlot = 0x0F4D;
constexpr uint16_t kRAM_Fire_Active = 0x0F4C;
constexpr uint16_t kRAM_Fire_LastSlot = 0x0F4E;
constexpr uint16_t kRAM_Fire_AnimationPhase = 0x014B;
constexpr uint16_t kRAM_Fire_Frame = 0x0F58;        // $0F58,x
constexpr uint16_t kRAM_Fire_TrailFlag = 0x0F36;    // $0F36,x
constexpr uint16_t kRAM_Fire_TrailXLo = 0x0F62;     // $0F62,x
constexpr uint16_t kRAM_Fire_TrailXHi = 0x0F6B;     // $0F6B,x
constexpr uint16_t kRAM_Fire_TrailY = 0x0F74;       // $0F74,x

// DATA_03D55A ($03D55A, verified byte-exact against rom/): how long
// Bowser waits before his next jump, and how far he wanders from where
// he started.
constexpr uint8_t kBowserJumpDelay[4] = {0x21, 0x41, 0x11, 0x31};

// DATA_03D491 ($03D491, verified byte-exact against rom/): the tilemap
// column of each of the fifteen bridge segments, in the order they fall.
constexpr uint8_t kBridgeSegmentColumn[15] = {
    0x1A, 0x58, 0x98, 0x96, 0x94, 0x92, 0x90, 0x8E,
    0x8C, 0x8A, 0x88, 0x86, 0x84, 0x82, 0x80,
};

// DATA_03D6F1 ($03D6F1, verified byte-exact against rom/, USA `else`
// arm): the eight delays between Bowser's fireballs, cycled through.
constexpr uint8_t kBowserFireDelay[8] = {0xBF, 0x40, 0xBF, 0xBF, 0xBF, 0x40, 0x40, 0xBF};

// DATA_03C970 / DATA_03C974: the heights his fire can come in at, and
// which way it drifts to reach one.
constexpr uint8_t kBowserFireY[4] = {0x90, 0x80, 0x70, 0x90};
constexpr uint8_t kBowserFireDrift[2] = {0xFF, 0x01};

// DATA_05CDE2 / DATA_05CDE5 ($05CDE2 -- this part of bank $05 is
// unshifted, verified byte-exact against rom/): the fireball's three
// animation tiles, and the three trail tiles plus the three palettes
// SMAS gives the trail.
constexpr uint8_t kBowserFireTile[3] = {0x86, 0xA6, 0x89};
constexpr uint8_t kBowserFireTrailTile[6] = {0x30, 0x31, 0x32, 0x06, 0x0A, 0x0E};

} // namespace

// ---------------------------------------------------------------------------
// SMB1_NorSpr02D_Bowser_InitializationRt ($03C918)
// ---------------------------------------------------------------------------

void Game::InitBowser(uint8_t slot) {
    AllocatePartnerSprite(slot);
    WriteRam(kRAM_Bowser_Slot, slot);
    WriteRam(kRAM_Bowser_FacingPhase, 0x00);
    WriteRam(kRAM_Bowser_BrokenBridgeSegments, 0x00);
    WriteRam(kRAM_Bowser_InitialXPosLo, SlotRead(kRAM_NorSpr_XPosLo, slot));
    WriteRam(kRAM_Bowser_FireDelay, 0xDF);
    SlotWrite(kRAM_NorSpr_Facing, slot, 0xDF);
    WriteRam(kRAM_Bowser_BridgeTimer, 0x20);
    timers0788_[kTimerNorSpr0792 + slot] = 0x20;
    SlotWrite(kRAM_NorSpr_OAMProperty, slot, 0x20);
    WriteRam(kRAM_Bowser_CurrentHP, 0x05);
    WriteRam(kRAM_Bowser_XAcceleration, 0x02);  // the LSR of $05
}

// ---------------------------------------------------------------------------
// SMB1_NorSpr02D_Bowser_MainRt ($03D55E): he paces a fixed distance
// either side of where he started, jumps on a random cadence, breathes
// fire in worlds 5 and up, and throws hammers in world 8.
// ---------------------------------------------------------------------------

void Game::BowserMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        // Killed: he falls, and once he is off the bottom every sprite
        // in the room goes with him.
        if (SlotRead(kRAM_NorSpr_YPosLo, slot) >= 0xE0) {
            EraseAllSprites();  // CODE_03D56B
            return;
        }
        ApplySpriteGravity(slot, 0x0F, 0x02);  // CODE_03C142's USA arm
        BowserDrawAndBreathe(slot);
        return;
    }

    spriteToRandomlyGenerate_ = 0x00;
    if (freezeSpritesTimer_ != 0) {
        BowserJumpOrLand(slot, true);
        return;
    }
    if (IsNegative(ReadRam(kRAM_Bowser_FacingPhase))) {
        BowserJumpOrLand(slot, false);
        return;
    }

    // CODE_03D58C: he turns to face the other way every $20 frames.
    const uint8_t bridgeTimer = static_cast<uint8_t>(ReadRam(kRAM_Bowser_BridgeTimer) - 1);
    WriteRam(kRAM_Bowser_BridgeTimer, bridgeTimer);
    if (bridgeTimer == 0) {
        WriteRam(kRAM_Bowser_BridgeTimer, 0x20);
        WriteRam(kRAM_Bowser_FacingPhase,
                 static_cast<uint8_t>(ReadRam(kRAM_Bowser_FacingPhase) ^ 0x01));
    }
    if ((frameCounter_ & 0x0F) == 0) {
        SlotWrite(kRAM_NorSpr_Facing, slot, 0x02);
    }

    bool pace = true;
    if (timers0788_[kTimerNorSpr0792 + slot] != 0 &&
        IsNegative(static_cast<uint8_t>(PlayerXRelativeToSprite(slot)))) {
        // The player has got behind him: charge.
        SlotWrite(kRAM_NorSpr_Facing, slot, 0x01);
        WriteRam(kRAM_Bowser_XAcceleration, 0x02);
        timers0788_[kTimerNorSpr0792 + slot] = 0x20;
        WriteRam(kRAM_Bowser_FireDelay, 0x20);
        if (SlotRead(kRAM_NorSpr_XPosLo, slot) >= 0xB0) {
            pace = false;
        }
    }
    if (pace && (frameCounter_ & 0x03) == 0) {
        // CODE_03D5CA: every fourth frame he steps, and he picks a new
        // wander range each time he passes his starting point.
        if (SlotRead(kRAM_NorSpr_XPosLo, slot) == ReadRam(kRAM_Bowser_InitialXPosLo)) {
            WriteRam(kRAM_Bowser_TurnRange, kBowserJumpDelay[SlotRead(kRAM_RandomByte1, slot) & 0x03]);
        }
        const uint8_t moved = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) +
                                                   ReadRam(kRAM_Bowser_XAcceleration));
        SlotWrite(kRAM_NorSpr_XPosLo, slot, moved);
        if (SlotRead(kRAM_NorSpr_Facing, slot) != 0x01) {
            uint8_t away = static_cast<uint8_t>(moved - ReadRam(kRAM_Bowser_InitialXPosLo));
            uint8_t reverse = 0xFF;
            if (IsNegative(away)) {
                away = static_cast<uint8_t>((away ^ 0xFF) + 0x01);
                reverse = 0x01;
            }
            if (away >= ReadRam(kRAM_Bowser_TurnRange)) {
                WriteRam(kRAM_Bowser_XAcceleration, reverse);
            }
        }
    }
    BowserJumpOrLand(slot, false);
}

// CODE_03D60B: the jump timer either runs him through a hop or, while it
// is zero, lets gravity bring him down (and, in world 8, lets him throw a
// hammer on the way).
void Game::BowserJumpOrLand(uint8_t slot, bool frozen) {
    const uint8_t timer = timers0788_[kTimerNorSpr0792 + slot];
    if (!frozen && timer == 0) {
        ApplySpriteGravity(slot, 0x0F, 0x02);  // CODE_03C142
        if (currentWorld_ >= 0x05 && (frameCounter_ & 0x03) == 0) {
            SpawnThrownHammer(slot);
        }
        if (SlotRead(kRAM_NorSpr_YPosLo, slot) >= 0x80) {
            // CODE_03D626: landed, so wind the jump timer again.
            timers0788_[kTimerNorSpr0792 + slot] =
                kBowserJumpDelay[SlotRead(kRAM_RandomByte1, slot) & 0x03];
        }
    } else if (!frozen && timer == 0x01) {
        // CODE_03D639: the frame the timer runs out, he leaves the ground.
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - 1));
        ClearSpriteYSpeed(slot);
        SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xFE);
    }
    BowserBreatheFire(slot);
}

// CODE_03D647: worlds 5 and 7 (and 6, through the `BCS`) breathe fire.
// The delay table is walked twice per cycle: once to open his mouth and
// once to close it again.
void Game::BowserBreatheFire(uint8_t slot) {
    if (currentWorld_ == 0x07 || currentWorld_ < 0x05) {
        while (ReadRam(kRAM_Bowser_FireDelay) == 0) {
            WriteRam(kRAM_Bowser_FireDelay, 0x20);
            const uint8_t phase =
                static_cast<uint8_t>(ReadRam(kRAM_Bowser_FacingPhase) ^ 0x80);
            WriteRam(kRAM_Bowser_FacingPhase, phase);
            if (IsNegative(phase)) {
                continue;  // the original's `BMI CODE_03D647`
            }
            uint8_t delay = NextBowserFireDelay();
            if (useLateStageSpriteBehaviorFlag_ != 0) {
                delay = static_cast<uint8_t>(delay - 0x10);
            }
            WriteRam(kRAM_Bowser_FireDelay, delay);
            spriteToRandomlyGenerate_ = kSpriteID_BowserFireGenerator;
            break;
        }
    }
    BowserDrawAndBreathe(slot);
}

// CODE_03D679: draw him, then put the partner slot where his other half
// belongs and give it his own ID so the draw engine picks it up.
void Game::BowserDrawAndBreathe(uint8_t slot) {
    BowserDrawPass(slot);

    const uint8_t offset = (SlotRead(kRAM_NorSpr_Facing, slot) & 0x01) != 0 ? 0xF0 : 0x10;
    const uint8_t partner = ReadRam(kRAM_PartnerSpriteSlot);
    SlotWrite(kRAM_NorSpr_XPosLo, partner,
              static_cast<uint8_t>(offset + SlotRead(kRAM_NorSpr_XPosLo, slot)));
    SlotWrite(kRAM_NorSpr_YPosLo, partner,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 0x08));
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, partner,
              SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot));
    SlotWrite(kRAM_NorSpr_Facing, partner, SlotRead(kRAM_NorSpr_Facing, slot));

    if (ReadRam(kRAM_Bowser_MusicLatch) == 0) {
        const uint8_t music =
            currentWorld_ == 0x07 ? kLevelMusic_FinalBowserBattle : kLevelMusic_BowserBattle;
        musicCh1_ = music;
        WriteRam(kRAM_Bowser_MusicLatch, music);
    }
    SlotWrite(kRAM_NorSpr_SpriteID, partner, kSpriteID_Bowser);
    SlotWrite(kRAM_NorSpr_OAMProperty, partner, 0x20);
    WriteRam(kRAM_Bowser_DrawPass, 0x00);
}

// CODE_03D6D4
void Game::BowserDrawPass(uint8_t slot) {
    WriteRam(kRAM_Bowser_DrawPass,
             static_cast<uint8_t>(ReadRam(kRAM_Bowser_DrawPass) + 1));
    PeachAndToadMain(slot);  // the offscreen/screen-position/draw chain
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) != 0) {
        return;
    }
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x0A);
    ComputeSpriteHitboxAndOffscreen(slot);
    if (gameMode_ == 0x02) {
        return;  // the cutscene draws him but he cannot be touched
    }
    PlayerSpriteContact(slot);
}

// CODE_03D6F9: the eight-entry fire delay ring.
uint8_t Game::NextBowserFireDelay() {
    const uint8_t index = static_cast<uint8_t>(ReadRam(kRAM_Bowser_FireCycleIndex) & 0x07);
    WriteRam(kRAM_Bowser_FireCycleIndex, static_cast<uint8_t>((index + 1) & 0x07));
    return kBowserFireDelay[index];
}

// ---------------------------------------------------------------------------
// The bridge. Every four frames of the cutscene one more segment falls:
// its tilemap column is blanked through the stripe queue and a falling
// bridge sprite takes its place. After fifteen, Bowser goes with it.
// ---------------------------------------------------------------------------

// SMB1_InitializeBridgeSegmentSprite ($03D497)
void Game::InitializeBridgeSegmentSprite(uint8_t column, uint8_t page) {
    const uint8_t index = static_cast<uint8_t>(ReadRam(kRAM_Bowser_BrokenBridgeSegments) - 2);
    WriteRam(kRAM_Bowser_UnusedBridgeSegmentIndex, index);
    if ((column & 0x80) == 0) {
        return;  // the first two columns are the bridge's anchors
    }
    SlotWrite(kRAM_BridgeSpr_AnimationFrame, index, 0x00);
    SlotWrite(kRAM_BridgeSpr_SpriteSlotExistsFlag, index, 0x01);
    const uint8_t pixels = static_cast<uint8_t>((column & 0x1F) << 3);
    SlotWrite(kRAM_BridgeSpr_XPosLo, index,
              static_cast<uint8_t>(pixels - static_cast<uint8_t>(scratch0042_ & 0xFF)));
    SlotWrite(kRAM_BridgeSpr_AnimationFrameTimer, index, 0x03);
    (void)page;
}

// SMB1_ToadCutscene_State00_BridgeDestruction ($03D4D0). Reached from the
// cutscene's own state machine (M3e) and, once the bridge is gone, from
// Bowser's death.
void Game::BridgeDestructionState() {
    const uint8_t slot = ReadRam(kRAM_Bowser_Slot);
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) != kSpriteID_Bowser) {
        BridgeDestructionFinished();
        return;
    }
    unknownRAM009E_ = slot;  // $9E, the 16-bit copy of X
    const uint8_t flags = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    if (flags != 0) {
        if ((flags & 0x40) == 0 || SlotRead(kRAM_NorSpr_YPosLo, slot) >= 0xE0) {
            BridgeDestructionFinished();
            return;
        }
        // CODE_03D4FD: he is falling into the lava.
        ApplySpriteGravity(slot, 0x0F, 0x02);
        BowserDrawAndBreathe(slot);
        return;
    }

    // CODE_03D503: one segment every four frames.
    const uint8_t timer = static_cast<uint8_t>(ReadRam(kRAM_Bowser_BridgeTimer) - 1);
    WriteRam(kRAM_Bowser_BridgeTimer, timer);
    if (timer == 0) {
        WriteRam(kRAM_Bowser_BridgeTimer, 0x04);
        WriteRam(kRAM_Bowser_FacingPhase,
                 static_cast<uint8_t>(ReadRam(kRAM_Bowser_FacingPhase) ^ 0x01));
        const uint8_t broken = ReadRam(kRAM_Bowser_BrokenBridgeSegments);
        const uint8_t column = kBridgeSegmentColumn[broken % 15];
        InitializeBridgeSegmentSprite(column, 0x02);
        // The blank-tile group of the single-block stripe writer, at the
        // tilemap word ($02 << 8) | column, then CODE_0393BF's advance.
        BufferStripeAtAddress(static_cast<uint16_t>(0x0200 | column), 0x03);
        AdvanceStripeIndex();
        soundCh3_ = kSound0063_CastleCollapse;
        if (broken == 0) {
            WriteRam(0x014B, 0x08);
            WriteRam(0x0F4C, 0xFF);
        }
        WriteRam(kRAM_Bowser_BrokenBridgeSegments, static_cast<uint8_t>(broken + 1));
        if (broken + 1 == 0x0F) {
            ClearSpriteYSpeed(slot);
            SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x40);
        }
    }
    BowserDrawAndBreathe(slot);
}

// CODE_03D4EA
void Game::BridgeDestructionFinished() {
    if (ReadRam(0x0095) == 0) {
        musicCh1_ = kLevelMusic_PassedBoss;
        WriteRam(0x0095, kLevelMusic_PassedBoss);
    }
    ++currentState_;
    EraseAllSprites();
}

// ---------------------------------------------------------------------------
// The fire he breathes. CODE_03C976 is the generator's spawn half:
// nothing happens while an earlier fireball is still travelling, and the
// handshake through $0F4C/$0F4D is what stops two being alive at once.
// ---------------------------------------------------------------------------

void Game::SpawnBowserFire(uint8_t slot) {
    if (ReadRam(kRAM_GeneratorDelay) != 0) {
        return;
    }
    SlotWrite(kRAM_NorSpr_SubYSpeed, slot, 0x00);
    WriteRam(kRAM_Fire_AnimationPhase, 0x06);
    WriteRam(kRAM_Fire_Active, 0x18);
    WriteRam(kRAM_Fire_OwnerSlot, slot);
    const uint8_t owner = ReadRam(kRAM_Bowser_Slot);
    if (SlotRead(kRAM_NorSpr_SpriteID, owner) != kSpriteID_Bowser) {
        // CODE_03C99B: no Bowser to breathe it, so it comes from the
        // level's own fire bar of a generator instead.
        uint8_t delay = static_cast<uint8_t>(NextBowserFireDelay() + 0x20);
        if (useLateStageSpriteBehaviorFlag_ != 0) {
            delay = static_cast<uint8_t>(delay - 0x10);
        }
        WriteRam(kRAM_GeneratorDelay, delay);
        const uint8_t row = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1, slot) & 0x03);
        SlotWrite(kRAM_NorSpr_SubYPos, slot, row);
        SlotWrite(kRAM_NorSpr_YPosLo, slot, kBowserFireY[row]);
        bool carry = false;
        SlotWrite(kRAM_NorSpr_XPosLo, slot, AddWithCarry(unknownRAM071D_, 0x20, carry));
        SlotWrite(kRAM_NorSpr_XPosHi, slot, AddWithCarry(unknownRAM071B_, 0x00, carry));
        WriteRam(kRAM_Fire_Active, 0x00);
        WriteRam(kRAM_Fire_OwnerSlot, 0x00);
        WriteRam(kRAM_Fire_AnimationPhase, 0x00);
        soundCh3_ = kSound0063_FireSpit;
        SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x08);
        SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
        SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
        SlotWrite(kRAM_NorSpr_SubXPos, slot, 0x00);
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
    }
    WriteRam(kRAM_Fire_LastSlot, slot);
}

// CODE_03C9FE: the other spawn path, used when Bowser himself is there --
// the fireball starts at his mouth and drifts towards one of four heights.
void Game::SpawnBowserFireFromMouth(uint8_t slot, uint8_t bowserSlot) {
    bool carry = true;
    SlotWrite(kRAM_NorSpr_XPosLo, slot,
              SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, bowserSlot), 0x0E, carry));
    SlotWrite(kRAM_NorSpr_XPosHi, slot, SlotRead(kRAM_NorSpr_XPosHi, bowserSlot));
    SlotWrite(kRAM_NorSpr_YPosLo, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, bowserSlot) + 0x08));
    const uint8_t row = static_cast<uint8_t>(SlotRead(kRAM_RandomByte1, slot) & 0x03);
    SlotWrite(kRAM_NorSpr_SubYPos, slot, row);
    const uint8_t target = kBowserFireY[row];
    SlotWrite(kRAM_NorSpr_SubYSpeed, slot,
              kBowserFireDrift[target < SlotRead(kRAM_NorSpr_YPosLo, slot) ? 1 : 0]);
    spriteToRandomlyGenerate_ = 0x00;
    // CODE_03CA32
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x08);
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SubXPos, slot, 0x00);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
}

// CODE_03D70B: the fireball in flight. It moves left a fixed amount each
// frame and creeps towards the height its spawn picked.
void Game::BowserFireMain(uint8_t slot) {
    if (slot == ReadRam(kRAM_Fire_OwnerSlot) && ReadRam(kRAM_Fire_Active) != 0 &&
        ReadRam(kRAM_Fire_AnimationPhase) == 0x06) {
        return;  // still inside Bowser's mouth
    }
    if (freezeSpritesTimer_ == 0) {
        const uint8_t step = useLateStageSpriteBehaviorFlag_ != 0 ? 0x60 : 0x40;
        bool carry = true;
        SlotWrite(kRAM_NorSpr_SubXPos, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_SubXPos, slot), step, carry));
        SlotWrite(kRAM_NorSpr_XPosLo, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), 0x01, carry));
        SlotWrite(kRAM_NorSpr_XPosHi, slot,
                  SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry));
        const uint8_t target = kBowserFireY[SlotRead(kRAM_NorSpr_SubYPos, slot) & 0x03];
        if (SlotRead(kRAM_NorSpr_YPosLo, slot) != target) {
            SlotWrite(kRAM_NorSpr_YPosLo, slot,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) +
                                           SlotRead(kRAM_NorSpr_SubYSpeed, slot)));
        }
    }
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) != 0) {
        return;
    }
    DrawBowserFireSprite(slot);
}

// SMB1_NorSpr015_BowserFireGenerator_MainRt ($03CD73)
void Game::BowserFireGeneratorMain(uint8_t slot) {
    BowserFireMain(slot);
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeSpriteHitboxAndOffscreen(slot);
    PlayerSpriteContact(slot);
    CullSpriteOffCamera(slot);
}

// ---------------------------------------------------------------------------
// CODE_05CD01 ($05CD01): the fireball is two tiles side by side, and
// every third animation frame it drops a third tile behind as a trail --
// SMAS's own addition.
// ---------------------------------------------------------------------------

void Game::DrawBowserFireSprite(uint8_t slot) {
    const uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01);
    const uint8_t screenY = SlotRead(kTblScreenY, 0x01);
    bus_.Write8(kSpriteOAMBase + oam, screenX);
    bus_.Write8(kSpriteOAMBase + oam + 4, static_cast<uint8_t>(screenX + 0x08));
    bus_.Write8(kSpriteOAMBase + oam + 1, screenY);
    bus_.Write8(kSpriteOAMBase + oam + 4 + 1, screenY);
    bus_.Write8(kSpriteOAMBase + oam + 3, 0x21);
    bus_.Write8(kSpriteOAMBase + oam + 4 + 3, 0x21);

    uint8_t frame = static_cast<uint8_t>(SlotRead(kRAM_Fire_Frame, slot) >> 3);
    if (frame == 0x03) {
        // CODE_05CD32: leave a trail tile where the fireball was.
        SlotWrite(kRAM_Fire_TrailFlag, slot, 0x01);
        SlotWrite(kRAM_Fire_TrailXLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) + 0x10));
        bool carry = false;
        AddWithCarry(SlotRead(kRAM_NorSpr_XPosLo, slot), 0x10, carry);
        SlotWrite(kRAM_Fire_TrailXHi, slot,
                  AddWithCarry(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry));
        SlotWrite(kRAM_Fire_TrailY, slot, screenY);
        SlotWrite(kRAM_Fire_Frame, slot, 0x00);
        frame = 0x00;
    }
    bus_.Write8(kSpriteOAMBase + oam + 2, kBowserFireTile[frame % 3]);
    bus_.Write8(kSpriteOAMBase + oam + 4 + 2, static_cast<uint8_t>(kBowserFireTile[frame % 3] + 1));

    // The two tile-size bytes, from how far past the camera each is.
    const uint16_t absolute = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) |
                                                   (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    const uint16_t left = static_cast<uint16_t>(absolute - scratch0042_);
    const uint16_t right = static_cast<uint16_t>(left + 0x0008);
    bus_.Write8(kSpriteOAMSizeBase + oam,
                static_cast<uint8_t>(0x02 | (SlotRead(kRAM_NorSpr_XPosHi, slot) != 0 ? 0x01 : 0x00)));
    bus_.Write8(kSpriteOAMSizeBase + oam + 4,
                static_cast<uint8_t>(0x02 | ((right >> 8) != 0 ? 0x01 : 0x00)));
    (void)left;

    if (SlotRead(kRAM_Fire_TrailFlag, slot) != 0) {
        const uint16_t trail = static_cast<uint16_t>(SlotRead(kRAM_Fire_TrailXLo, slot) |
                                                    (SlotRead(kRAM_Fire_TrailXHi, slot) << 8));
        const uint16_t trailScreen = static_cast<uint16_t>(trail - scratch0042_);
        bus_.Write8(kSpriteOAMBase + oam + 8, static_cast<uint8_t>(trailScreen & 0xFF));
        bus_.Write8(kSpriteOAMBase + oam + 8 + 1,
                    static_cast<uint8_t>((SlotRead(kRAM_Fire_Frame, slot) >> 1) + 0x04 +
                                         SlotRead(kRAM_Fire_TrailY, slot)));
        bus_.Write8(kSpriteOAMBase + oam + 8 + 2, kBowserFireTrailTile[frame % 6]);
        bus_.Write8(kSpriteOAMBase + oam + 8 + 3, 0x28);
        bus_.Write8(kSpriteOAMSizeBase + oam + 8,
                    SlotRead(kRAM_Fire_TrailXHi, slot) != 0 ? 0x01 : 0x00);
    }
    SlotWrite(kRAM_Fire_Frame, slot,
              static_cast<uint8_t>(SlotRead(kRAM_Fire_Frame, slot) + 1));
}

} // namespace Games::SMB1
