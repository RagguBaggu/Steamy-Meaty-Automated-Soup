// CODE_0DB42F (line 11394) and everything it reaches: throwing, moving,
// drawing and exploding the player's two fireballs, and the three breath
// bubbles that follow the player around an underwater level.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
//
// Two primitives the sprite engine (M3) will also want live here, because
// the fireball is the first caller of either: CODE_0DE9EB, the clamp that
// keeps a hitbox from wrapping around the screen edge, and CODE_0DEA35,
// the two-axis hitbox overlap test.
//
// **Produced from SMB1's Fireballs.cpp**, after auditing that file against
// SMB1's own listing. Every routine classes identical to SMB1's except
// CODE_0DE89F, the tiles a fireball flies through (SMBLL's coins and its
// six climbable tiles), and CODE_0DDB80, which adds `STX $E4`. The audit
// found one SMB1 divergence, fixed in both games: CODE_0DB542 (SMB1
// CODE_03B793), which puts a breath bubble at the player's mouth, falls
// straight into the rise step, so the level-entry call moves the bubble
// on its first frame too. The scratch bytes these routines leave ($00,
// $01, $02, $06, $07) are written where the ROM writes them.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

// DATA_0DB493 (the USA `else` arm), byte-checked against rom/: the X speed
// a fireball is thrown with, by facing direction - 1.
constexpr uint8_t kFireballXSpeed[2] = {0x40, 0xC0};

// The USA arm's fireball flight constants (CODE_0DB4D5).
constexpr uint8_t kFireballGravity = 0x50;      // $00
constexpr uint8_t kFireballMaxYSpeed = 0x03;    // $02
constexpr uint8_t kFireballInitialYSpeed = 0x04;
constexpr uint8_t kFireballBounceYSpeed = 0xFD; // CODE_0DE8C2
constexpr uint8_t kFireballHitboxSize = 0x07;

// DATA_0DF494: the exploding fireball's three tiles. The fourth entry is
// never reached, because CODE_0DF4D6 gives up once the frame reaches 3.
constexpr uint8_t kFireballExplosionTiles[4] = {0xCC, 0xCB, 0xCA, 0xFC};

// DATA_0DB589 / DATA_0DB58B: how fast a breath bubble drifts up, and how
// long until the next one. A bit of the RNG picks between the two.
constexpr uint8_t kBreathRiseSpeed[2] = {0xFF, 0x50};
constexpr uint8_t kBreathRespawnDelay[2] = {0x40, 0x20};

// $0251,x = $F8 is a breath bubble's "gone, waiting to respawn" Y.
constexpr uint8_t kBreathParkedY = 0xF8;

// The fireball's and the breath bubble's tiles and properties.
constexpr uint8_t kTile_FireballSpinBase = 0xBE; // EOR'd with the spin bit
constexpr uint8_t kTile_BreathBubble = 0x9F;

// CODE_0DE89F's pass-through tiles: the water surface ($2F), both coins
// and the six climbable tiles. SMB1's are $2A, $E9/$EA, $62/$63.
constexpr uint8_t kTile_WaterSurface = 0x2F;
constexpr uint8_t kTile_CoinA = 0xEA;
constexpr uint8_t kTile_CoinB = 0xEB;
constexpr uint8_t kTile_ClimbableFirst = 0x5C;
constexpr uint8_t kTile_ClimbableEnd = 0x62;

// The OAM index table entries each drawing routine starts at.
constexpr uint16_t kOAMIndexExplodingFireball = kSpriteOAMIndexTable + 0x0C; // $0B51,x
constexpr uint16_t kOAMIndexBreathBubble = kSpriteOAMIndexTable + 0x0E;      // $0B53,x
constexpr uint16_t kOAMIndexBouncingFireball = kSpriteOAMIndexTable + 0x11;  // $0B56,x

inline bool IsNegative(uint8_t v) { return (v & 0x80) != 0; }

} // namespace

// ---------------------------------------------------------------------------
// CODE_0DB42F (line 11394): one frame of both fireballs and, underwater,
// all three breath bubbles.
// ---------------------------------------------------------------------------

void Game::ProcessPlayerFireballsAndBreath() {
    if (playerCurrentPowerUp_ >= 0x02) {
        // X or Y, pressed this frame and not last frame.
        const uint8_t button = static_cast<uint8_t>(kPad2_X | kPad1_Y);
        const uint8_t pressed = static_cast<uint8_t>(controllerABXYHeld_ & button);
        const uint8_t slot = static_cast<uint8_t>(unknownRAM06CE_ & 0x01);
        // (Not in the cartridge: a guest player throws his own -- GuestPlayer.cpp.)
        if (pressed != 0 && (pressed & copyOfControllerABXYHeld_) == 0 && guestPlayer_ == nullptr &&
            fireballState_[slot] == 0 && playerYPosHi_ == 0x01 && playerIsDuckingFlag_ == 0 &&
            playerCurrentPhysicsType_ != 0x03) {
            soundCh3_ = kSound0063_ShootFireball;
            fireballState_[slot] = 0x02; // "thrown this frame"
            unknownRAM0711_ = unknownRAM070C_;
            timers0788_[0x01] = static_cast<uint8_t>(unknownRAM070C_ - 1); // $0789
            ++unknownRAM06CE_;
        }
        // CODE_0DB470
        ProcessPlayerFireball(0);
        ProcessPlayerFireball(1);
    }
    // CODE_0DB47A: only water levels blow bubbles.
    if (currentLevelType_ != 0) {
        return;
    }
    for (int slot = 2; slot >= 0; --slot) {
        unknownRAM009E_ = static_cast<uint8_t>(slot);
        MovePlayerBreathBubble(static_cast<uint8_t>(slot));
        const uint8_t tableSlot = static_cast<uint8_t>(kSlotBreathSpr + slot);
        ComputeScreenPosition(tableSlot, 0x03);  // CODE_0DFD30
        ComputeOffscreenFlags(tableSlot, 0x03);  // CODE_0DFDC3
        DrawPlayerBreathBubble(static_cast<uint8_t>(slot)); // JSL CODE_0FEC71
    }
}

// ---------------------------------------------------------------------------
// CODE_0DB495: one fireball slot. $0033,x is its whole state: 0 = unused,
// 2 = thrown this frame, 1 = in flight, and anything with bit 7 set is the
// explosion's frame counter.
// ---------------------------------------------------------------------------

void Game::ProcessPlayerFireball(uint8_t slot) {
    unknownRAM009E_ = slot;
    if (IsNegative(fireballState_[slot])) {
        // CODE_0DB529: exploding.
        ComputeScreenPosition(static_cast<uint8_t>(kSlotFireSpr + slot), 0x02);
        DrawExplodingFireball(slot);
        return;
    }
    if (fireballState_[slot] == 0) {
        return; // CODE_0DB528
    }
    const uint8_t tableSlot = static_cast<uint8_t>(kSlotFireSpr + slot);
    if (fireballState_[slot] != 0x01) {
        // The frame it leaves the player's hand. The ASL that got us here
        // left the carry clear, so both ADCs are plain adds.
        bool carry = false;
        SlotWrite(kTblXPosLo, tableSlot, AddWithCarry(playerXPosLo_, 0x04, carry));
        SlotWrite(kTblXPosHi, tableSlot, AddWithCarry(playerXPosHi_, 0x00, carry));
        SlotWrite(kTblYPosLo, tableSlot, playerYPosLo_);
        SlotWrite(kTblYPosHi, tableSlot, 0x01);
        SlotWrite(kTblXSpeed, tableSlot, kFireballXSpeed[(playerFacingDirection_ - 1) & 0x01]);
        SlotWrite(kTblYSpeed, tableSlot, kFireballInitialYSpeed);
        SlotWrite(kTblHitboxSize, tableSlot, kFireballHitboxSize);
        --fireballState_[slot];
    }
    // CODE_0DB4D5: the gravity and the speed cap go through $00/$02,
    // which UpdateYPosition records.
    UpdateYPosition(tableSlot, 0x00, kFireballGravity, 0x00, kFireballMaxYSpeed);
    UpdateXPosition(tableSlot);              // CODE_0DBEAD
    ComputeScreenPosition(tableSlot, 0x02);  // CODE_0DFD39
    ComputeOffscreenFlags(tableSlot, 0x02);  // CODE_0DFDB9
    ComputeHitbox(tableSlot, 0x02);          // CODE_0DE932
    ClampHitboxToScreen(tableSlot);
    FireballLevelCollision(slot);            // CODE_0DE8C2

    // How far off screen the fireball is decides whether it survives.
    // Anything vertical kills it; horizontally, only the edge it is
    // flying towards does.
    const uint8_t offscreen = SlotRead(kTblOffscreenBits, 0x02); // $03D2
    bool kill = false;
    if ((offscreen & 0xFC) == 0) {
        FireballEnemyCollision(slot); // CODE_0DB51E -> CODE_0DDB80
    } else if ((offscreen & 0xF0) != 0) {
        kill = true;
    } else if (IsNegative(SlotRead(kTblXSpeed, tableSlot))) {
        kill = (offscreen & 0x0C) == 0x0C; // CODE_0DB513: flying left
    } else {
        kill = (offscreen & 0x0F) == 0x0F; // flying right
    }
    if (kill) {
        fireballState_[slot] = 0x00; // CODE_0DB524
        return;
    }
    DrawBouncingFireball(slot); // JMP CODE_0DF433
}

// ---------------------------------------------------------------------------
// CODE_0DE8C2: a fireball against the level. It bounces once per tile it
// lands on and explodes on anything it hits from below or from the side.
// ---------------------------------------------------------------------------

void Game::FireballLevelCollision(uint8_t slot) {
    const uint8_t tableSlot = static_cast<uint8_t>(kSlotFireSpr + slot);
    bool hit = false;
    if (SlotRead(kTblYPosLo, tableSlot) >= 0x18) {
        // CODE_0DEAAA: probe $1A, the fireball's own displacement pair.
        const uint8_t tile = ProbeLevelTile(0x1A, 0x00, tableSlot);
        hit = tile != 0x00 && !IsPassthroughTile(tile);
    }
    if (!hit) {
        WriteRam(static_cast<uint16_t>(kRAM_FireSpr_HitGroundFlag + slot), 0x00);
        return;
    }
    if (!IsNegative(SlotRead(kTblYSpeed, tableSlot)) &&
        ReadRam(static_cast<uint16_t>(kRAM_FireSpr_HitGroundFlag + slot)) == 0) {
        // Falling onto a tile it has not already bounced off: bounce.
        SlotWrite(kTblYSpeed, tableSlot, kFireballBounceYSpeed);
        WriteRam(static_cast<uint16_t>(kRAM_FireSpr_HitGroundFlag + slot), 0x01);
        SlotWrite(kTblYPosLo, tableSlot,
                  static_cast<uint8_t>(SlotRead(kTblYPosLo, tableSlot) & 0xF8));
        return;
    }
    fireballState_[slot] = 0x80;
    soundCh1_ = kSound0060_HitHead;
}

// CODE_0DE89F: the tiles a fireball flies straight through.
bool Game::IsPassthroughTile(uint8_t tile) {
    return tile == kTile_WaterSurface || tile == kTile_CoinA || tile == kTile_CoinB ||
           (tile >= kTile_ClimbableFirst && tile < kTile_ClimbableEnd);
}

// ---------------------------------------------------------------------------
// CODE_0DE9EB: a sprite far enough past the left camera edge has wrapped
// in screen space, so its hitbox is pushed flat against whichever edge it
// went round. Called straight after CODE_0DE9A9 built the hitbox.
// ---------------------------------------------------------------------------

void Game::ClampHitboxToScreen(uint8_t slot) {
    const uint16_t left = static_cast<uint16_t>(kTblHitboxLeft + slot * 4);
    const uint16_t right = static_cast<uint16_t>(left + 2);

    // The camera's X + $80, through $02 (low) and $01 (high).
    bool carry = false;
    const uint8_t edgeLo = AddWithCarry(unknownRAM071C_, 0x80, carry);
    const uint8_t edgeHi = AddWithCarry(layer1XPosHi_, 0x00, carry);
    scratch02_ = edgeLo;
    scratch01_ = edgeHi;
    carry = SlotRead(kTblXPosLo, slot) >= edgeLo;
    SubWithBorrow(SlotRead(kTblXPosHi, slot), edgeHi, carry);

    if (carry) {
        // More than half a screen to the right of the camera: it is really
        // off the left edge, so pin the hitbox to $FF.
        if (IsNegative(ReadRam(right))) {
            return;
        }
        if (!IsNegative(ReadRam(left))) {
            WriteRam(left, 0xFF);
        }
        WriteRam(right, 0xFF);
        return;
    }
    // The mirror case, pinned to $00. `LDX Right / BPL skip / STA Right`:
    // the right edge is zeroed only when it is negative too -- both edges
    // wrapped, so the whole box collapses onto the left screen edge.
    const uint8_t leftValue = ReadRam(left);
    if (!IsNegative(leftValue) || leftValue < 0xA0) {
        return;
    }
    if (IsNegative(ReadRam(right))) {
        WriteRam(right, 0x00);
    }
    WriteRam(left, 0x00);
}

// ---------------------------------------------------------------------------
// CODE_0DEA35: do two hitboxes overlap? The original runs the same
// comparison chain twice, once over the left/right byte pair and once over
// the top/bottom pair that follows it, and reports the answer in the
// carry. `slotA` is the X side, `slotB` the Y side; $06 keeps Y's index
// and $07 counts the axes down from 1.
// ---------------------------------------------------------------------------

bool Game::HitboxesOverlap(uint8_t slotA, uint8_t slotB) {
    uint16_t a = static_cast<uint16_t>(kTblHitboxLeft + slotA * 4);
    uint16_t b = static_cast<uint16_t>(kTblHitboxLeft + slotB * 4);
    scratch06_ = static_cast<uint8_t>(slotB * 4);
    scratch07_ = 0x01;
    for (int axis = 0; axis < 2; ++axis, ++a, ++b) {
        const uint8_t lowA = ReadRam(a);
        const uint8_t highA = ReadRam(static_cast<uint16_t>(a + 2));
        const uint8_t lowB = ReadRam(b);
        const uint8_t highB = ReadRam(static_cast<uint16_t>(b + 2));
        bool touch;
        if (lowB >= lowA) {
            // B starts at or after A starts.
            if (lowB == lowA || lowB <= highA) {
                touch = true;
            } else if (lowB <= highB) {
                touch = false;
            } else {
                touch = highB >= lowA; // B wraps
            }
        } else if (lowB < highA) {
            touch = highA < lowA || highB >= lowA;
        } else if (lowB == highA) {
            touch = true;
        } else {
            touch = highB < lowB || highB >= lowA;
        }
        if (!touch) {
            return false;
        }
        --scratch07_; // `DEC $07`
    }
    return true;
}

// ---------------------------------------------------------------------------
// CODE_0DDB80: a fireball against the nine normal sprite slots.
// ---------------------------------------------------------------------------

void Game::FireballEnemyCollision(uint8_t slot) {
    if (fireballState_[slot] == 0 || IsNegative(fireballState_[slot]) ||
        (frameCounter_ & 0x01) != 0) {
        return;
    }
    const uint8_t fireballHitbox = static_cast<uint8_t>(kSlotFireSpr + slot);
    for (int sprite = 8; sprite >= 0; --sprite) {
        const uint8_t s = static_cast<uint8_t>(sprite);
        scratch01_ = s; // `STX $01`
        if ((ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteStatusFlags + s)) & 0x20) != 0) {
            continue;
        }
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + s)) == 0) {
            continue;
        }
        const uint8_t id = ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + s));
        if (id >= kSpriteID_PulleyGirderPlatform && id < kSpriteID_UpMovingGirderPlatformLift) {
            continue; // the girder platforms and lifts do not burn
        }
        if (id == kSpriteID_Goomba &&
            ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteStatusFlags + s)) >= 0x02) {
            continue; // a Goomba that is already dying
        }
        if (ReadRam(static_cast<uint16_t>(0x03D9 + s)) != 0) {
            continue;
        }
        scratch00E4_ = s; // `STX $E4`, which SMB1 does not have
        if (!HitboxesOverlap(static_cast<uint8_t>(s + 1), fireballHitbox)) {
            continue;
        }
        fireballState_[slot] = 0x80;
        KillSpriteWithFireball(s); // CODE_0DDBEC
    }
}

// ---------------------------------------------------------------------------
// CODE_0DF433: the bouncing fireball, one 8x8 tile, spinning.
// ---------------------------------------------------------------------------

void Game::DrawBouncingFireball(uint8_t slot) {
    const uint32_t y = bus_.Read8(static_cast<uint32_t>(kOAMIndexBouncingFireball + slot));
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x02);
    bus_.Write8(kOAMBuffer + y + 1, SlotRead(kTblScreenY, 0x02));
    bus_.Write8(kOAMBuffer + y, screenX);
    // Two frames per tile, four per horizontal flip.
    const uint8_t spin = static_cast<uint8_t>(frameCounter_ >> 2);
    bus_.Write8(kOAMBuffer + y + 2, static_cast<uint8_t>((spin & 0x01) ^ kTile_FireballSpinBase));
    uint8_t property = 0x28;
    if ((spin & 0x02) != 0) {
        property |= 0xC0;
    }
    bus_.Write8(kOAMBuffer + y + 3, property);
    // Flying left and nearly off the left edge: the OAM high table's entry
    // is set so the hardware reads X bit 8 for this tile.
    if (IsNegative(SlotRead(kTblXSpeed, static_cast<uint8_t>(kSlotFireSpr + slot))) &&
        screenX >= 0xF8) {
        bus_.Write8(kOAMTileSizeBuffer + y, 0x01);
    }
}

// ---------------------------------------------------------------------------
// CODE_0DF498: the exploding fireball, a 2x2 block of tiles that runs for
// six frames and then frees the slot.
// ---------------------------------------------------------------------------

void Game::DrawExplodingFireball(uint8_t slot) {
    const uint32_t y = bus_.Read8(static_cast<uint32_t>(kOAMIndexExplodingFireball + slot));
    uint8_t screenX = SlotRead(kTblScreenXLo, 0x02);
    const bool movingLeft =
        IsNegative(SlotRead(kTblXSpeed, static_cast<uint8_t>(kSlotFireSpr + slot)));
    // Whichever half of the explosion has wrapped past the left edge gets
    // its high-table entry set, for the same reason as above.
    if (!movingLeft) {
        screenX = static_cast<uint8_t>(screenX - 0x04);
        SlotWrite(kTblScreenXLo, 0x02, screenX);
        if (screenX >= 0xF8) {
            bus_.Write8(kOAMTileSizeBuffer + 0x02 * 4 + y, 0x01);
            bus_.Write8(kOAMTileSizeBuffer + 0x03 * 4 + y, 0x01);
        }
    } else if (screenX >= 0xF0) {
        bus_.Write8(kOAMTileSizeBuffer + 0x00 * 4 + y, 0x01);
        bus_.Write8(kOAMTileSizeBuffer + 0x01 * 4 + y, 0x01);
        if (screenX < 0xF8) {
            bus_.Write8(kOAMTileSizeBuffer + 0x02 * 4 + y, 0x01);
            bus_.Write8(kOAMTileSizeBuffer + 0x03 * 4 + y, 0x01);
        }
    }
    // Two frames per tile, three tiles, then done.
    const uint8_t state = fireballState_[slot];
    ++fireballState_[slot];
    const uint8_t frame = static_cast<uint8_t>((state >> 1) & 0x07);
    if (frame >= 0x03) {
        fireballState_[slot] = 0x00;
        return;
    }
    const uint8_t tile = kFireballExplosionTiles[frame];
    for (int i = 0; i < 4; ++i) {
        bus_.Write8(kOAMBuffer + i * 4 + y + 2, tile); // CODE_0DEB84, entered with Y+1
    }
    const uint8_t top = static_cast<uint8_t>(SlotRead(kTblScreenY, 0x02) - 0x04);
    bus_.Write8(kOAMBuffer + 0x00 * 4 + y + 1, top);
    bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 1, top);
    const uint8_t bottom = static_cast<uint8_t>(top + 0x08);
    bus_.Write8(kOAMBuffer + 0x01 * 4 + y + 1, bottom);
    bus_.Write8(kOAMBuffer + 0x03 * 4 + y + 1, bottom);
    const uint8_t leftX = SlotRead(kTblScreenXLo, 0x02);
    bus_.Write8(kOAMBuffer + 0x00 * 4 + y, leftX);
    bus_.Write8(kOAMBuffer + 0x01 * 4 + y, leftX);
    const uint8_t rightX = static_cast<uint8_t>(leftX + 0x08);
    bus_.Write8(kOAMBuffer + 0x02 * 4 + y, rightX);
    bus_.Write8(kOAMBuffer + 0x03 * 4 + y, rightX);
    // The four quadrants are one tile, flipped into place.
    bus_.Write8(kOAMBuffer + 0x00 * 4 + y + 3, 0x28);
    bus_.Write8(kOAMBuffer + 0x01 * 4 + y + 3, 0xA8);
    bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 3, 0x68);
    bus_.Write8(kOAMBuffer + 0x03 * 4 + y + 3, 0xE8);
}

// ---------------------------------------------------------------------------
// CODE_0DB52F: move one breath bubble up, and respawn it at the player's
// mouth once it has drifted off the top.
// ---------------------------------------------------------------------------

void Game::MovePlayerBreathBubble(uint8_t slot) {
    const uint8_t tableSlot = static_cast<uint8_t>(kSlotBreathSpr + slot);
    scratch07_ = static_cast<uint8_t>(randomBytes_[1 + slot] & 0x01); // $07B8,x
    if (SlotRead(kTblYPosLo, tableSlot) == kBreathParkedY) {
        if (timers0788_[0x16] != 0) { // $079E
            return;
        }
        StartPlayerBreathBubble(slot); // falls into the rise step itself
        return;
    }
    RaisePlayerBreathBubble(slot);
}

// CODE_0DB542: put a breath bubble at the player's mouth, then fall into
// CODE_0DB56E's rise step. Also called on its own on entering a water
// level (CODE_0D9F58), where X is 0 -- and there too the bubble rises one
// step on its first frame.
void Game::StartPlayerBreathBubble(uint8_t slot) {
    const uint8_t tableSlot = static_cast<uint8_t>(kSlotBreathSpr + slot);
    // The `LSR` on the facing direction leaves the offset in Y *and* the
    // carry the following ADC picks up, so facing right is +9 and facing
    // left is +0.
    bool carry = (playerFacingDirection_ & 0x01) != 0;
    const uint8_t offset = carry ? 0x08 : 0x00;
    SlotWrite(kTblXPosLo, tableSlot, AddWithCarry(offset, playerXPosLo_, carry));
    SlotWrite(kTblXPosHi, tableSlot, AddWithCarry(playerXPosHi_, 0x00, carry));
    SlotWrite(kTblYPosLo, tableSlot, static_cast<uint8_t>(playerYPosLo_ + 0x08));
    SlotWrite(kTblYPosHi, tableSlot, 0x01);
    // The standalone entry point arrives with whatever $07 held, and both
    // tables here are two bytes long. The index is masked rather than
    // reproducing an out-of-range read of an unmodelled $07.
    timers0788_[0x16] = kBreathRespawnDelay[scratch07_ & 0x01];
    RaisePlayerBreathBubble(slot);
}

// CODE_0DB56E: the rise step, and parking the bubble once it is off the
// top of the screen.
void Game::RaisePlayerBreathBubble(uint8_t slot) {
    const uint8_t tableSlot = static_cast<uint8_t>(kSlotBreathSpr + slot);
    const uint8_t which = static_cast<uint8_t>(scratch07_ & 0x01);
    bool carry = true;
    const uint16_t subYPos = static_cast<uint16_t>(kTblSubYPos + tableSlot);
    WriteRam(subYPos, SubWithBorrow(ReadRam(subYPos), kBreathRiseSpeed[which], carry));
    uint8_t yPos = SubWithBorrow(SlotRead(kTblYPosLo, tableSlot), 0x00, carry);
    if (yPos < 0x20) {
        yPos = kBreathParkedY; // off the top: park it until $079E runs out
    }
    SlotWrite(kTblYPosLo, tableSlot, yPos);
}

// CODE_0FEC71: one tile, hidden while the level-end pause is running or
// the bubble is off screen.
void Game::DrawPlayerBreathBubble(uint8_t slot) {
    if (unknownRAM02F7_ != 0 || playerYPosHi_ != 0x01 ||
        (SlotRead(kTblOffscreenBits, 0x03) & 0x08) != 0) {
        return;
    }
    const uint32_t y = bus_.Read8(static_cast<uint32_t>(kOAMIndexBreathBubble + slot));
    bus_.Write8(kOAMBuffer + y, SlotRead(kTblScreenXLo, 0x03));
    bus_.Write8(kOAMBuffer + y + 1, SlotRead(kTblScreenY, 0x03));
    bus_.Write8(kOAMBuffer + y + 2, kTile_BreathBubble);
    bus_.Write8(kOAMBuffer + y + 3, playerCurrentState_ == 0x07 ? 0x0A : 0x2A);
}

} // namespace Games::SMBLL
