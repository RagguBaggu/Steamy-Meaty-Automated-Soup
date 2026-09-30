// The five collision passes every normal sprite runs each frame, and
// the two kill routines they share:
//
//   CODE_0DE948   the sprite's hitbox, and whether it is far enough off
//                 camera to be skipped entirely
//   CODE_0DE68D   the sprite against the $0500 Map16 buffer -- standing,
//                 walking into a wall, walking off a ledge
//   CODE_0DE003   sprite against sprite (a kicked shell mowing a row of
//                 Goombas down)
//   CODE_0DDD7D   sprite against the player -- power-ups, stomps, shell
//                 kicks and damage
//   CODE_0DDAFC   the cull that erases a slot the camera has left behind
//
// plus CODE_0DDC98 (the kill) and CODE_0DDBEC (the fireball's half of a
// kill).
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
//
// **From SMB1's SpriteCollision.cpp**, after that file's own audit fixed
// eight divergences in it (commit 540aac8). SMBLL's deltas:
//   - ID $04, the red Piranha Plant, joins the green one in every
//     exemption list (the cull, both sprite-vs-sprite filters, the
//     turn-around, the player contact's "always hurts") and is ignored by
//     the level collision entirely; its kill moves it *up* $18 where the
//     green one moves down $19 (it hangs from the ceiling);
//   - the bumped-block tile is $2C, and the sprite-side routine no longer
//     erases it; a bumped sprite's status becomes 2 outright, except for
//     a Goomba or the power-up, which keep theirs;
//   - the poison mushroom (power-up type 4) hurts the player;
//   - star power stops damage as well as the hurt timer does;
//   - the player bounces off a stomp at $FA ($F8 off a vertical or
//     horizontal Parakoopa) where SMB1 uses $FB and $FD;
//   - a stomp needs Y speed 1-$80 (`LDY $A0 / DEY / BMI`);
//   - the kill's closing sound check compares what CODE_0DDFC3 returns,
//     not the sound channel (the disassembly flags it), and never spawns
//     the contact puff; a shell hitting a walker spawns one instead;
//   - Bowser's defeat picks his disguise from a 13-entry table by world.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// The same slot-indexed tables Sprites.cpp names, repeated here rather
// than exported: they are all bus addresses, not members.
constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;          // $47,x
constexpr uint16_t kRAM_NorSpr_OffCameraFlag = 0x03D9;   // $03D9,x
constexpr uint16_t kRAM_NorSpr_TouchedMask = 0x0481;     // $0481,x
constexpr uint16_t kRAM_ScoreSpr_SpriteID = 0x0110;
constexpr uint16_t kRAM_ScoreSpr_XPosLo = 0x011A;
constexpr uint16_t kRAM_ScoreSpr_YPosLo = 0x0124;
constexpr uint16_t kRAM_ScoreSpr_DisplayTimer = 0x0138;
constexpr uint16_t kRAM_NorSpr_KillCounter = 0x012E;
constexpr uint16_t kRAM_ScoreSpr_CameraDistance = 0x0E50; // $0E50,y, a word per slot
constexpr uint16_t kRAM_Bowser_CurrentHP = 0x0283;
// $0F40,x: how long this shell has been spinning. Kicking one restarts it.
constexpr uint16_t kRAM_NorSpr_ShellSpinFrame = 0x0F40;

// The tile a block turns into while it is bouncing (SMB1's $27).
constexpr uint8_t kTile_BumpedBlock = 0x2C;

// Every table here was byte-checked against rom/ on 2026-09-23.

// DATA_0DDFF5 / DATA_0DDFFC: the "slot x already touched slot y" bit and
// its complement. Seven entries each, indexed by the raw slot, so slots 7
// and 8 read on -- the bit table into the clear table, the clear table
// into CODE_0DE003's first two bytes (`LDA $09` = $A5 $09).
constexpr uint8_t kSpriteContactBit[9] = {0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02,
                                          0x7F, 0xBF};
constexpr uint8_t kSpriteContactBitClear[9] = {0x7F, 0xBF, 0xDF, 0xEF, 0xF7, 0xFB, 0xFD,
                                               0xA5, 0x09};

// DATA_0DDBDF: what the last Bowser of each world turns out to have been,
// by $075F -- thirteen entries, worlds 1-9 and A-D.
constexpr uint8_t kBowserRevealedEnemy[13] = {0x06, 0x00, 0x02, 0x12, 0x11, 0x07, 0x05,
                                              0x2D, 0x2D, 0x01, 0x0A, 0x08, 0x2D};

// DATA_0DDD79 (USA `else` arm) / DATA_0DDD7B: the X speed a kicked shell
// leaves at, and the nudge a Parakoopa gets when stomped into a Koopa.
constexpr uint8_t kKickedShellSpeed[2] = {0x30, 0xD0};
constexpr uint8_t kStompedParakoopaSpeed[2] = {0x08, 0xF8};

// DATA_0DDDCF: the score a shell kicked out of a short chain awards.
constexpr uint8_t kShellChainScore[3] = {0x0A, 0x06, 0x04};

// DATA_0DDEDA: the score sprite a stomp on a Bullet Bill / Hammer Bro /
// Lakitu / Blooper produces.
constexpr uint8_t kStompScoreByClass[4] = {0x02, 0x06, 0x05, 0x06};

// DATA_0DDF47 (USA `else` arm): how long a stomped shell stays still,
// normal then hard mode.
constexpr uint8_t kStompedShellWakeTime[2] = {0x10, 0x0B};

// DATA_0DE685, indexed by the whole status: statuses 6 and 7 read
// DATA_0DE68B that follows it, and status $10 -- which status 6 produces
// -- reads the code after that. Transcribed through index $10, the
// highest status with bit 7 clear that anything writes.
constexpr uint8_t kStatusAfterLeavingGround[0x11] = {
    0x01, 0x01, 0x02, 0x02, 0x02, 0x05, 0x10, 0xF0,
    0xB5, 0x29, 0x29, 0x20, 0xD0, 0xF1, 0x20, 0x44, 0xE8};

// DATA_0DE68B: the X speed a sprite bounced off a block gets, by facing - 1.
constexpr uint8_t kBouncedSpriteXSpeed[2] = {0x10, 0xF0};

// CODE_0DDF66's USA arm: the player's Y speed off a stomp, and off a
// vertical or horizontal Parakoopa.
constexpr uint8_t kStompBounceYSpeed = 0xFA;
constexpr uint8_t kStompBounceYSpeedParakoopa = 0xF8;

} // namespace

// ---------------------------------------------------------------------------
// CODE_0DE948 -> CODE_0DE957: how far off camera is this slot, and what
// is its hitbox? A sprite the camera has already passed gets a blanked
// hitbox so nothing can touch it.
// ---------------------------------------------------------------------------

void Game::ComputeSpriteHitboxAndOffscreen(uint8_t slot) {
    SpriteHitboxFromOffscreenBits(slot, 0x48, 0x44);
}

void Game::SpriteHitboxFromOffscreenBits(uint8_t slot, uint8_t aheadMask, uint8_t behindMask) {
    bool carry = true;
    scratch00_ = aheadMask;
    const uint8_t low = SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), unknownRAM071C_, carry);
    scratch01_ = low;
    const uint8_t high = SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), layer1XPosHi_, carry);
    uint8_t mask = behindMask;
    if (!IsNegative(high) && (high | low) != 0) {
        mask = aheadMask;
    }
    // CODE_0DE96D: only the bits the offscreen bookkeeping already set.
    const uint8_t offCamera = static_cast<uint8_t>(mask & ReadRam(kTblOffscreenBits + 1));
    SlotWrite(kRAM_NorSpr_OffCameraFlag, slot, offCamera);
    if (slot != 0x09 && offCamera != 0) {
        BlankSpriteHitbox(slot);
        return;
    }
    BuildSpriteHitbox(slot);
}

// CODE_0DE989
void Game::BuildSpriteHitbox(uint8_t slot) {
    const uint8_t table = static_cast<uint8_t>(slot + 1);
    ComputeHitbox(table, 0x01);
    ClampHitboxToScreen(table);
}

// CODE_0DE996
void Game::BlankSpriteHitbox(uint8_t slot) {
    const uint16_t base = static_cast<uint16_t>(kTblHitboxLeft + (slot + 1) * 4);
    for (uint16_t i = 0; i < 4; ++i) {
        WriteRam(static_cast<uint16_t>(base + i), 0xFF);
    }
}

// CODE_0DE247: the player's own offscreen bits, asked about by every
// contact routine before it bothers with a sprite.
bool Game::SpriteIsFullyOffscreen() const {
    return (ReadRam(kTblOffscreenBits) & 0xF0) != 0;
}

// ---------------------------------------------------------------------------
// CODE_0DE68D: the sprite against the level. Everything here is keyed on
// the tile under the sprite's feet and the tile in front of its face.
// ---------------------------------------------------------------------------

void Game::HandleNormalSpriteLevelCollision(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        return;  // already dead
    }
    // CODE_0DE844: only rows $C2-$05 of the screen have level data.
    if (!SpriteIsNearGroundRow(slot)) {
        return;
    }
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_Spiny && SlotRead(kRAM_NorSpr_YPosLo, slot) < 0x25) {
        return;  // a Spiny Lakitu has only just dropped
    }
    if (id == kSpriteID_GreenBouncingParakoopa) {
        BounceParakoopa(slot);
        return;
    }
    if (id == kSpriteID_HammerBro) {
        HammerBroLevelCollision(slot);
        return;
    }
    // CODE_0DE6B4: the red Piranha Plant is below $07 but ignores the
    // level like the swimmers and the scenery sprites.
    if (id != kSpriteID_Spiny && id != kSpriteID_Powerup &&
        (id == kSpriteID_RedPiranhaPlant || id >= kSpriteID_Blooper)) {
        return;
    }

    // CODE_0DE6C4: the tile under the sprite's feet. A blank tile, or one
    // of CODE_0DE89F's pass-through tiles, is not ground.
    const uint8_t tile = ProbeSpriteFootTile(slot);
    if (tile == 0 || IsPassthroughTile(tile)) {
        SpriteHitWallOrLedge(slot);
        return;
    }
    if (tile == kTile_BumpedBlock) {
        // A block that was bumped from below throws whatever is standing
        // on it into the air. SMB1 also erases the tile here; SMBLL does
        // not. The kill is a JSR, so a Goomba carries on into the score
        // and the bounce, which sets its fall speed again.
        if (id < kSpriteID_BowserFireGenerator) {
            if (id == kSpriteID_Goomba) {
                KillSpriteFromBelow(slot);  // CODE_0DE878
            }
            SetScoreSprite(slot, 0x01);
        }
        BounceSpriteUpwards(slot);  // CODE_0DE6E7
        return;
    }

    // CODE_0DE743: standing on solid ground. $04 is how far into the tile
    // the sprite's feet are.
    if (static_cast<uint8_t>(scratch04_ - 0x08) >= 0x05) {
        SpriteHitWallOrLedge(slot);
        return;
    }
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    if ((status & 0x40) != 0) {
        SnapSpriteToGround(slot);
        // CODE_0DE7A9's tail
        const uint8_t after = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
                  IsNegative(after) ? static_cast<uint8_t>(after & 0xBF) : 0x00);
        return;
    }
    if (IsNegative(status) || status == 0x00) {
        SpriteWallProbe(slot);
        return;
    }
    // CODE_0DE75A: $05 is tested before the $03 comparison, so it is the
    // only status at or above $03 that reaches CODE_0DE781; $03 asleep
    // and $04 flattened return and keep the status they have.
    if (status != 0x05) {
        if (status >= 0x03) {
            return;
        }
        if (status == 0x02) {
            // A stomped enemy that has landed goes to sleep until its
            // wake timer runs out.
            timers0788_[kTimerNorSpr07A2 + slot] = (id == kSpriteID_Spiny) ? 0x00 : 0x10;
            SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x03);
            SnapSpriteToGround(slot);
            return;
        }
    }

    // CODE_0DE781: a shell rolling along the ground.
    bool skipSideCheck = false;
    if (id == kSpriteID_Goomba) {
        skipSideCheck = true;
    } else if (id == kSpriteID_Spiny) {
        SlotWrite(kRAM_NorSpr_Facing, slot, 0x01);
        SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x08);
        skipSideCheck = (frameCounter_ & 0x07) == 0;
    }
    if (!skipSideCheck) {
        // CODE_0DE799: a shell running into the player's side. The bump
        // is a JSR and falls through into CODE_0DE7A9's snap.
        uint8_t facing = 0x01;
        if (IsNegative(static_cast<uint8_t>(PlayerXRelativeToSprite(slot)))) {
            facing = 0x02;
        }
        if (facing == SlotRead(kRAM_NorSpr_Facing, slot)) {
            BumpAndTurnSprite(slot);
        }
    }
    // CODE_0DE7A9
    SnapSpriteToGround(slot);
    const uint8_t after = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
              IsNegative(after) ? static_cast<uint8_t>(after & 0xBF) : 0x00);
}

// CODE_0DE7BE: nothing solid under the sprite.
void Game::SpriteHitWallOrLedge(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    if (id == kSpriteID_RedKoopaNoLedgeWalk && status == 0x00 && !GuestSlopeUnderFoot(slot)) {
        // A red Koopa turns around at the edge instead of walking off. (Not
        // at a host's slope, in guest mode: that is ground, SmbGuest.inc.)
        BumpAndTurnSprite(slot);
        return;
    }
    if (IsNegative(status)) {
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, static_cast<uint8_t>(status | 0x40));
    } else {
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
                  kStatusAfterLeavingGround[status < sizeof(kStatusAfterLeavingGround) ? status : 0x10]);
    }
    SpriteWallProbe(slot);
}

// CODE_0DE7D9: probe the tile the sprite is facing; a solid one turns it
// around (and, for anything but a Hammer Bro, bumps it). $EB counts the
// facing down from 2.
void Game::SpriteWallProbe(uint8_t slot) {
    if (SlotRead(kRAM_NorSpr_YPosLo, slot) < 0x20) {
        return;
    }
    uint8_t facingWanted = 0x02;
    for (uint8_t probe = 0x16; probe < 0x18; ++probe, --facingWanted) {
        WriteRam(0x00EB, facingWanted);
        if (facingWanted != SlotRead(kRAM_NorSpr_Facing, slot)) {
            continue;
        }
        const uint8_t tile = ProbeLevelTile(probe, 0x01, static_cast<uint8_t>(slot + 1));
        if (tile == 0 || IsPassthroughTile(tile)) {
            continue;
        }
        GuestReportsShellHit(slot); // not in the cartridge: guest mode only (SmbGuest.inc)
        BumpAndTurnSprite(slot);
        return;
    }
    WriteRam(0x00EB, 0x00);
}

// CODE_0DE800: the sprite hit something solid. A sprite that was thrown
// (bit 7) knocks the block it hit.
void Game::BumpAndTurnSprite(uint8_t slot) {
    if (slot != 0x09 && IsNegative(SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot))) {
        soundCh1_ = kSound0060_HitHead;
        InitializeContactSprite(slot);
    }
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_HammerBro) {
        // CODE_0DE816: a Hammer Bro does not turn around -- it hops again
        // instead, with a fixed jump speed and no downwards bias.
        scratch00_ = 0x00;
        HammerBroStartHop(slot, 0xFA, 0x00);  // CODE_0DCDCF
        HammerBroWalk(slot);                  // CODE_0DCDF1
        return;
    }
    TurnSpriteAround(slot);
}

// CODE_0DE10A: turn a sprite around, unless it is one of the ones whose
// direction is not its own to change.
void Game::ReverseSpriteIfNotImmune(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_PiranhaPlant || id == kSpriteID_RedPiranhaPlant ||
        id == kSpriteID_Lakitu || id == kSpriteID_HammerBro) {
        return;
    }
    if (id != kSpriteID_Spiny && id != kSpriteID_GreenBouncingParakoopa &&
        id >= kSpriteID_Blooper) {
        return;
    }
    TurnSpriteAround(slot);
}

// CODE_0DE128
void Game::TurnSpriteAround(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_XSpeed, slot,
              static_cast<uint8_t>((SlotRead(kRAM_NorSpr_XSpeed, slot) ^ 0xFF) + 1));
    SlotWrite(kRAM_NorSpr_Facing, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_Facing, slot) ^ 0x03));
}

// CODE_0DE836: stop falling and sit on top of the tile.
void Game::SnapSpriteToGround(uint8_t slot) {
    ClearSpriteYSpeed(slot);
    SlotWrite(kRAM_NorSpr_YPosLo, slot,
              static_cast<uint8_t>((SlotRead(kRAM_NorSpr_YPosLo, slot) & 0xF0) | 0x08));
}

// CODE_0DE844: is the sprite's Y inside the six rows the level data
// covers? (Returns the carry, which wraps for Y >= $C2.)
bool Game::SpriteIsNearGroundRow(uint8_t slot) {
    return static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 0x3E) >= 0x44;
}

// CODE_0DE84D: the green Parakoopa that hops along the ground.
void Game::BounceParakoopa(uint8_t slot) {
    if (SpriteIsNearGroundRow(slot) &&
        static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YSpeed, slot) + 0x02) >= 0x03) {
        const uint8_t tile = ProbeSpriteFootTile(slot);
        if (tile != 0 && !IsPassthroughTile(tile)) {
            SnapSpriteToGround(slot);
            SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xFD);
        }
    }
    SpriteWallProbe(slot);
}

// CODE_0DE86F: a Hammer Bro only cares whether there is floor to stand
// on; it never turns around at a wall.
void Game::HammerBroLevelCollision(uint8_t slot) {
    const uint8_t tile = ProbeSpriteFootTile(slot);
    if (tile == 0) {
        // CODE_0DE891: falling.
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) | 0x01));
        return;
    }
    if (tile == kTile_BumpedBlock) {
        KillSpriteFromBelow(slot);
        return;
    }
    if (timers0788_[kTimerNorSpr0792 + slot] != 0) {
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) | 0x01));
        return;
    }
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x88));
    SnapSpriteToGround(slot);
    SpriteWallProbe(slot);
}

// CODE_0DE878: killed by the block it was standing on.
void Game::KillSpriteFromBelow(uint8_t slot) {
    KillSprite(slot);
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xFC);
}

// CODE_0DE898: the tile under the sprite's feet.
uint8_t Game::ProbeSpriteFootTile(uint8_t slot) {
    return ProbeLevelTile(0x15, 0x00, static_cast<uint8_t>(slot + 1));
}

// ---------------------------------------------------------------------------
// CODE_0DDC98: throw the sprite into the air, upside down, and give it a
// score popup.
// ---------------------------------------------------------------------------

void Game::KillSprite(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_RedPiranhaPlant || id == kSpriteID_PiranhaPlant) {
        // Both are drawn from their base, so they move before they flip.
        // `ADC #$18` follows a CMP that just matched, so it adds $19; for
        // the red one (which hangs from the ceiling) the matching `CPY
        // #$04` sets the carry again and `SBC #$31` takes it back up, a
        // net -$18.
        uint8_t y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 0x19);
        if (id == kSpriteID_RedPiranhaPlant) {
            y = static_cast<uint8_t>(y - 0x31);
        }
        SlotWrite(kRAM_NorSpr_YPosLo, slot, y);
    }
    BounceSpriteUpwards(slot);  // CODE_0DE6E7 reloads the ID
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot,
              static_cast<uint8_t>((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x1F) | 0x20));
    uint8_t score = 0x02;
    const uint8_t now = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (now == kSpriteID_HammerBro) {
        score = 0x06;
    }
    if (now == kSpriteID_Goomba) {
        score = 0x01;
    }
    FinishKillSound(SetScoreSprite(slot, score));
}

// CODE_0DDCCC's tail: `CMP #KickShell` on whatever CODE_0DDFC3 left in A
// -- SMB1 reloads the sound channel first, and SMBLL does not (the
// disassembly flags it). No contact puff either way.
void Game::FinishKillSound(uint8_t a) {
    if (a != kSound0060_KickShell) {
        soundCh1_ = kSound0060_KickShell;
    }
}

// CODE_0DE6E7: a Parakoopa loses its wings on the way up. The ID is
// loaded fresh here, where SMB1's CODE_03E789 tests whatever A held.
void Game::BounceSpriteUpwards(uint8_t slot) {
    uint8_t a = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (a >= 0x09 && a < 0x11 && a != kSpriteID_PiranhaPlant && a != kSpriteID_RedPiranhaPlant &&
        (a < 0x0A || a >= 0x0D)) {
        a = static_cast<uint8_t>(a & 0x01);
        SlotWrite(kRAM_NorSpr_SpriteID, slot, a);
    }
    BounceSpriteFrom(slot, a);
}

// CODE_0DE706: A decides whether the status is touched -- the power-up
// and a Goomba keep theirs. The stomp enters here with A holding the
// sprite's facing, which never matches either.
void Game::BounceSpriteFrom(uint8_t slot, uint8_t a) {
    if (a != kSpriteID_Powerup && a != kSpriteID_Goomba) {
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x02);
    }
    SlotWrite(kRAM_NorSpr_YPosLo, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - 2));
    uint8_t ySpeed = 0xFD;
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_Blooper || currentLevelType_ == 0x00) {
        ySpeed = 0xFF;
    }
    SlotWrite(kRAM_NorSpr_YSpeed, slot, ySpeed);
    uint8_t facing = 0x01;
    if (IsNegative(static_cast<uint8_t>(PlayerXRelativeToSprite(slot)))) {
        facing = 0x02;
    }
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id != kSpriteID_BulletBillLauncher && id != kSpriteID_BulletBill) {
        SlotWrite(kRAM_NorSpr_Facing, slot, facing);
    }
    SlotWrite(kRAM_NorSpr_XSpeed, slot, kBouncedSpriteXSpeed[facing - 1]);
}

// ---------------------------------------------------------------------------
// CODE_0DDBEC: a fireball reached the sprite. Bowser has his own hit
// points; everything else just dies.
// ---------------------------------------------------------------------------

void Game::KillSpriteWithFireball(uint8_t slot) {
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);  // CODE_0DFD4F
    soundCh1_ = kSound0060_KickShell;  // the `(!ROM_SMAS_U|...)` if arm

    uint8_t target = slot;
    const uint8_t exists = SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, target);
    bool isBowser = false;
    if (IsNegative(exists)) {
        const uint8_t master = static_cast<uint8_t>(exists & 0x0F);
        if (SlotRead(kRAM_NorSpr_SpriteID, master) == kSpriteID_Bowser) {
            target = master;
            isBowser = true;
        }
    }
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, target);
    if (!isBowser) {
        if (id == kSpriteID_BuzzyBeetle) {
            return;  // fireproof
        }
        isBowser = id == kSpriteID_Bowser;
    }

    if (isBowser) {
        WriteRam(0x014B, 0x08);
        unknownRAM0F4C_ = 0x18;
        const uint8_t hp = static_cast<uint8_t>(ReadRam(kRAM_Bowser_CurrentHP) - 1);
        WriteRam(kRAM_Bowser_CurrentHP, hp);
        if (hp != 0) {
            if (hp == 0x01) {
                // CODE_0DDC2B: the woozy stagger before the last hit.
                WriteRam(0x03CA, 0x00);
                WriteRam(0x03CB, 0x01);
            }
            return;
        }
        // CODE_0DDC36: Bowser is beaten and turns back into whatever he
        // was disguising.
        WriteRam(0x014B, 0x08);
        unknownRAM0F4C_ = 0xFF;
        ClearSpriteYSpeed(target);
        // `JSR CODE_0DC5E1 / STA $5E,x`: SMBLL's CODE_0DC5E1 is two STZs,
        // so A still holds the $FF just stored to $0F4C (SMB1: 0).
        SlotWrite(kRAM_NorSpr_XSpeed, target, 0xFF);
        spriteToRandomlyGenerate_ = 0;
        SlotWrite(kRAM_NorSpr_YSpeed, target, 0xFE);
        const uint8_t revealed = kBowserRevealedEnemy[currentWorld_];
        SlotWrite(kRAM_NorSpr_SpriteID, target, revealed);
        WriteRam(0x02FC, static_cast<uint8_t>(target + 1));
        if (revealed != kSpriteID_Bowser && unknownRAM00DB_ != 0x21) {
            WriteRam(0x0077, static_cast<uint8_t>(target + 1));
            // `LDA / DEX / BMI / CMP`: slot 0's ID is loaded and then the
            // loop exits before comparing it.
            for (int other = 0x08; other >= 1; --other) {
                if (SlotRead(kRAM_NorSpr_SpriteID, static_cast<uint8_t>(other)) == kSpriteID_Bowser) {
                    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, static_cast<uint8_t>(other), 0x00);
                    SlotWrite(kRAM_NorSpr_SpriteID, static_cast<uint8_t>(other), 0x00);
                    break;
                }
            }
        }
        // CODE_0DDC7C
        uint8_t status = 0x20;
        if (currentWorld_ < 0x03) {
            status |= 0x03;
        }
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, target, status);
        FinishKillSound(SetScoreSprite(slot, 0x09));
        return;
    }

    // CODE_0DDC8C: the sprites fire does not kill.
    if (id == kSpriteID_BulletBill || id == kSpriteID_Podoboo ||
        id >= kSpriteID_BowserFireGenerator) {
        return;
    }
    KillSprite(target);
}

// ---------------------------------------------------------------------------
// CODE_0DDD7D: the player against the sprite. Runs on every other frame.
// ---------------------------------------------------------------------------

void Game::PlayerSpriteContact(uint8_t slot) {
    if ((frameCounter_ & 0x01) != 0) {
        return;
    }
    if (static_cast<int>(slot) == guestCarrySlot_ || static_cast<int>(slot) == guestThrownSlot_) {
        return; // not in the cartridge: what a guest player carries or threw
    }
    if (SpriteIsFullyOffscreen()) {
        return;
    }
    bool skipOffCameraCheck = false;
    if (slot == 0x09) {
        // The power-up slot is allowed to be collected from just off the
        // left edge of the screen.
        const uint8_t screenX = ReadRam(kTblScreenXLo + 1);
        if (IsNegative(screenX) && screenX >= 0xF4) {
            skipOffCameraCheck = true;
        }
    }
    if (!skipOffCameraCheck && SlotRead(kRAM_NorSpr_OffCameraFlag, slot) != 0) {
        return;
    }
    if (playerCurrentState_ != 0x08) {
        return;
    }
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        return;  // (tested twice in a row in the ROM)
    }
    // CODE_0DE251 leaves Y = this slot's hitbox, and CODE_0DEA33 tests it
    // against the player's.
    if (!HitboxesOverlap(0x00, static_cast<uint8_t>(slot + 1))) {
        SlotWrite(kRAM_NorSpr_TouchedMask, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_TouchedMask, slot) & 0xFE));
        return;
    }

    // CODE_0DDDBE
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_Powerup) {
        CollectPowerup(slot);
        return;
    }
    if (timers0788_[kTimerStarPower] != 0) {
        KillSprite(slot);
        return;
    }
    // CODE_0DDDD2: one reaction per continuous touch.
    if ((SlotRead(kRAM_NorSpr_TouchedMask, slot) & 0x01) != 0 ||
        SlotRead(kRAM_NorSpr_OffCameraFlag, slot) != 0) {
        return;
    }
    SlotWrite(kRAM_NorSpr_TouchedMask, slot,
              static_cast<uint8_t>(SlotRead(kRAM_NorSpr_TouchedMask, slot) | 0x01));

    if (id == kSpriteID_Spiny || id == kSpriteID_BulletBillLauncher) {
        StompOrHurtPlayer(slot);
        return;
    }
    if (id == kSpriteID_PiranhaPlant || id == kSpriteID_RedPiranhaPlant ||
        id == kSpriteID_Podoboo || id >= kSpriteID_BowserFireGenerator ||
        currentLevelType_ == 0x00) {
        HurtPlayerFromSprite(slot);
        return;
    }
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    if (IsNegative(status) || (status & 0x07) < 0x02) {
        StompOrHurtPlayer(slot);
        return;
    }
    if (id == kSpriteID_Goomba) {
        return;  // a squashed Goomba is harmless
    }

    if (GuestPlayerGrabs(slot)) return; // not in the cartridge: a guest player picks it up (GuestPlayer.cpp)
    KickShell(slot, status);
}

// Kick the shell (status: its status flags).
void Game::KickShell(uint8_t slot, uint8_t status) {
    soundCh1_ = kSound0060_KickShell;
    InitializeContactSprite(slot);  // CODE_0FE0AC
    SlotWrite(kRAM_NorSpr_ShellSpinFrame, slot, 0x00);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, static_cast<uint8_t>(status | 0x80));
    const uint8_t side = FaceSpriteAwayFromPlayer(slot);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, kKickedShellSpeed[side]);
    uint8_t score = static_cast<uint8_t>(0x03 + unknownRAM0284_);
    const uint8_t chain = timers0788_[kTimerNorSpr07A2 + slot];
    if (chain < 0x03) {
        score = kShellChainScore[chain];
    }
    SetScoreSprite(slot, score);
}

// CODE_0DDF88: point the sprite away from the player; the return value is
// the Y it leaves, the DATA_0DDD79/DATA_0DDD7B index (0 = player is left
// of it).
uint8_t Game::FaceSpriteAwayFromPlayer(uint8_t slot) {
    uint8_t facing = 0x01;
    if (IsNegative(static_cast<uint8_t>(PlayerXRelativeToSprite(slot)))) {
        facing = 0x02;
    }
    SlotWrite(kRAM_NorSpr_Facing, slot, facing);
    return static_cast<uint8_t>(facing - 1);
}

// ---------------------------------------------------------------------------
// CODE_0DDD18: the player walked into a power-up.
// ---------------------------------------------------------------------------

void Game::CollectPowerup(uint8_t slot) {
    EraseSpriteKeepingTimer(slot);
    const uint8_t type = ReadRam(kRAM_Powerup_PowerupType);
    if (type == 0x04) {
        // The poison mushroom.
        HurtPlayerFromSprite(slot);
        return;
    }
    SetScoreSpriteUnconditionally(slot, 0x06);
    soundCh1_ = kSound0060_GetPowerup;
    if (GuestPlayerCollect(type)) return; // not in the cartridge: a guest player's own collect (GuestPlayer.cpp)
    if (type >= 0x02) {
        if (type == 0x03) {
            // CODE_0DDD5F: a 1up. The score sprite is the popup, and no
            // sound.
            SlotWrite(kRAM_ScoreSpr_SpriteID, slot, 0x0B);
            soundCh1_ = 0x00;
            return;
        }
        // A star.
        if (options_.starTime == 0) return; // not in the cartridge: Archipelago's Starman not held yet
        timers0788_[kTimerStarPower] = options_.starTime > 0 ? static_cast<uint8_t>(options_.starTime) : 0x23;
        musicCh1_ = kLevelMusic_HaveStar;
        return;
    }
    // CODE_0DDD45: a mushroom or a flower.
    if (options_.powerUpCap >= 0 && playerCurrentPowerUp_ >= options_.powerUpCap) {
        return; // not in the cartridge: Archipelago's power-up cap (only the points)
    }
    if (playerCurrentPowerUp_ == 0x00) {
        // CODE_0DDD6A
        playerCurrentPowerUp_ = 0x01;
        StartPlayerSizeChange(0x09, 0x00);
        return;
    }
    if (playerCurrentPowerUp_ != 0x01) {
        return;  // already big and fiery
    }
    playerCurrentPowerUp_ = 0x02;
    SetLevelPalette();  // CODE_0E98C3
    StartPlayerSizeChange(0x0C, 0x00);
}

void Game::DebugCollectPowerup(uint8_t slot, uint8_t type) {
    WriteRam(kRAM_Powerup_PowerupType, type);
    CollectPowerup(slot);
}

// CODE_0DDEA4: hand the player over to a grow/shrink/death state. The
// physics type comes in Y: 0 from a power-up, 1 from the hurt path
// (CODE_0DDEA2, which HurtOrKillPlayer inlines).
void Game::StartPlayerSizeChange(uint8_t state, uint8_t physicsType) {
    playerCurrentState_ = state;
    playerCurrentPhysicsType_ = physicsType;
    freezeSpritesTimer_ = 0xFF;
    unknownRAM0775_ = 0x00;
}

// ---------------------------------------------------------------------------
// CODE_0DDE4A: the player is touching an enemy from above or from the
// side. $03AD/$03AE are the player's and the sprite's screen X.
// ---------------------------------------------------------------------------

void Game::StompOrHurtPlayer(uint8_t slot) {
    // USA arm: `LDY $A0 / DEY / BMI`, so a Y speed of 1-$80 stomps (SMB1
    // stops at $7F).
    if (!IsNegative(static_cast<uint8_t>(playerYSpeed_ - 1))) {
        StompSprite(slot);
        return;
    }
    // CODE_0DDE53 (USA arm): a swimmer or scenery sprite only counts as
    // stomped if the player is genuinely above it.
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) >= kSpriteID_Blooper) {
        if (static_cast<uint8_t>(playerYPosLo_ + 0x0C) < SlotRead(kRAM_NorSpr_YPosLo, slot)) {
            StompSprite(slot);
            return;
        }
    }
    // CODE_0DDE64
    if (timers0788_[kTimerStompChain] != 0) {
        StompSprite(slot);
        return;
    }
    if (timers0788_[kTimerHurt] != 0) {
        return;
    }
    // CODE_0DDF79 and CODE_0DDE79 are mirror images: each turns the
    // sprite round only when it is *already* facing the player.
    if (ReadRam(kTblScreenXLo) >= ReadRam(kTblScreenXLo + 1)) {
        // CODE_0DDF79: the player is to the right of the sprite.
        if (SlotRead(kRAM_NorSpr_Facing, slot) != 0x01) {
            ReverseSpriteIfNotImmune(slot);
        }
    } else if (SlotRead(kRAM_NorSpr_Facing, slot) == 0x01) {
        // CODE_0DDE79: the player is to the left.
        ReverseSpriteIfNotImmune(slot);
    }
    HurtPlayerFromSprite(slot);
}

// CODE_0DDE82: star power protects as well as the hurt timer does.
void Game::HurtPlayerFromSprite(uint8_t slot) {
    (void)slot;
    if ((timers0788_[kTimerHurt] | timers0788_[kTimerStarPower]) != 0) {
        return;
    }
    HurtOrKillPlayer();  // CODE_0DDE8A
}

// ---------------------------------------------------------------------------
// CODE_0DDEDE: the player landed on the sprite.
// ---------------------------------------------------------------------------

void Game::StompSprite(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_Spiny) {
        HurtPlayerFromSprite(slot);
        return;
    }
    if (GuestPlayerStandsOn(slot)) return; // not in the cartridge: SMB2's characters stand on it (GuestPlayer.cpp)
    soundCh1_ = kSound0060_Contact;

    // The four enemies a stomp kills outright rather than flattening.
    int8_t classIndex = -1;
    // Not in the cartridge: a swimming Cheep-Cheep the enemy shuffle put on
    // land (in water every touch hurts) is stomped as the flying one is.
    // The cartridge files it with the Parakoopas (ID $09 on), which turned
    // it into a Koopa.
    const bool landCheep = !options_.enemyMap.empty() &&
                           (id == kSpriteID_GreenSwimmingCheepCheep || id == kSpriteID_RedSwimmingCheepCheep);
    if (id == kSpriteID_RedFlyingCheepCheepGenerator || id == kSpriteID_BulletBill ||
        id == kSpriteID_BulletBillLauncher || id == kSpriteID_Podoboo || landCheep) {
        classIndex = 0;
    } else if (id == kSpriteID_HammerBro) {
        classIndex = 1;
    } else if (id == kSpriteID_Lakitu) {
        classIndex = 2;
    } else if (id == kSpriteID_Blooper) {
        classIndex = 3;
    }
    if (classIndex >= 0) {
        // CODE_0DDF0C: enters the bounce at CODE_0DE706 with A = the
        // facing it pushed.
        SetScoreSprite(slot, kStompScoreByClass[classIndex]);
        const uint8_t facing = SlotRead(kRAM_NorSpr_Facing, slot);
        BounceSpriteFrom(slot, facing);
        SlotWrite(kRAM_NorSpr_Facing, slot, facing);
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x20);
        ClearSpriteYSpeed(slot);
        SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
        SetPlayerStompBounce(slot);
        return;
    }

    if (id >= kSpriteID_StationaryYellowParakoopa) {
        // CODE_0DDF27: a Parakoopa loses its wings and keeps walking. The
        // player's bounce is set first, while the ID is still the
        // Parakoopa's.
        SetPlayerStompBounce(slot);
        SlotWrite(kRAM_NorSpr_SpriteID, slot, static_cast<uint8_t>(id & 0x01));
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
        SetScoreSprite(slot, 0x03);
        ClearSpriteYSpeed(slot);
        const uint8_t side = FaceSpriteAwayFromPlayer(slot);
        SlotWrite(kRAM_NorSpr_XSpeed, slot, kStompedParakoopaSpeed[side]);
        return;
    }

    // CODE_0DDF49: an ordinary stomp, worth more the longer the chain.
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x04);
    ++unknownRAM0284_;
    SetScoreSprite(slot, static_cast<uint8_t>(unknownRAM0284_ + timers0788_[kTimerStompChain]));
    ++timers0788_[kTimerStompChain];
    timers0788_[kTimerNorSpr07A2 + slot] =
        kStompedShellWakeTime[useHardModeEnemyBehaviorFlag_ != 0 ? 1 : 0];
    SetPlayerStompBounce(slot);
}

// CODE_0DDF66 (USA arm): the player's bounce off a stomp.
void Game::SetPlayerStompBounce(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    playerYSpeed_ = (id == kSpriteID_RedVerticalParakoopa || id == kSpriteID_GreenHorizontalParakoopa)
                        ? kStompBounceYSpeedParakoopa
                        : kStompBounceYSpeed;
}

// ---------------------------------------------------------------------------
// CODE_0DDF94 / CODE_0DDFC3: the "+100" popup above a killed enemy.
// CODE_0DDFC3 only ever raises the value already queued.
// ---------------------------------------------------------------------------

void Game::SetScoreSpriteUnconditionally(uint8_t slot, uint8_t id) {
    SlotWrite(kRAM_ScoreSpr_SpriteID, slot, id);
    SlotWrite(kRAM_ScoreSpr_DisplayTimer, slot, 0x30);
    SlotWrite(kRAM_ScoreSpr_YPosLo, slot, SlotRead(kRAM_NorSpr_YPosLo, slot));
    SlotWrite(kRAM_ScoreSpr_XPosLo, slot, ReadRam(kTblScreenXLo + 1));
    const uint16_t x = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) |
                                             (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    WriteRam(0x00ED, static_cast<uint8_t>(x & 0xFF));
    WriteRam(0x00EE, static_cast<uint8_t>(x >> 8));
    const uint16_t distance = static_cast<uint16_t>(x - scratch0042_);
    const uint16_t entry = static_cast<uint16_t>(kRAM_ScoreSpr_CameraDistance + slot * 2);
    WriteRam(entry, static_cast<uint8_t>(distance & 0xFF));
    WriteRam(static_cast<uint16_t>(entry + 1), static_cast<uint8_t>(distance >> 8));
}

// Returns A: the ID when the score is not raised, otherwise the low byte
// of the camera distance it stores last. (SMBLL drops SMB1's copy of
// $03AE into XPosLo, which was overwritten anyway.)
uint8_t Game::SetScoreSprite(uint8_t slot, uint8_t id) {
    if (id < SlotRead(kRAM_ScoreSpr_SpriteID, slot)) {
        return id;
    }
    SlotWrite(kRAM_ScoreSpr_SpriteID, slot, id);
    SlotWrite(kRAM_ScoreSpr_DisplayTimer, slot, 0x30);
    SlotWrite(kRAM_ScoreSpr_YPosLo, slot, SlotRead(kRAM_NorSpr_YPosLo, slot));
    const uint16_t x = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) |
                                             (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    WriteRam(0x00E4, static_cast<uint8_t>(x & 0xFF));
    WriteRam(0x00E5, static_cast<uint8_t>(x >> 8));
    const uint16_t distance = static_cast<uint16_t>(x - scratch0042_);
    const uint16_t entry = static_cast<uint16_t>(kRAM_ScoreSpr_CameraDistance + slot * 2);
    WriteRam(entry, static_cast<uint8_t>(distance & 0xFF));
    WriteRam(static_cast<uint16_t>(entry + 1), static_cast<uint8_t>(distance >> 8));
    SlotWrite(kRAM_ScoreSpr_XPosLo, slot, static_cast<uint8_t>(distance & 0xFF));
    return static_cast<uint8_t>(distance & 0xFF);
}

// ---------------------------------------------------------------------------
// CODE_0DE003: sprite against sprite. Every live slot below this one is
// tested, and $0481 remembers which pairs are already touching so a shell
// only scores once per enemy.
// ---------------------------------------------------------------------------

namespace {

bool IgnoresOtherSprites(uint8_t id) {
    return id >= kSpriteID_BowserFireGenerator || id == kSpriteID_Lakitu ||
           id == kSpriteID_PiranhaPlant || id == kSpriteID_RedPiranhaPlant;
}

} // namespace

void Game::SpriteToSpriteCollision(uint8_t slot) {
    if ((frameCounter_ & 0x01) == 0) {
        return;
    }
    if (currentLevelType_ == 0x00) {
        return;  // water levels have no shells
    }
    if (IgnoresOtherSprites(SlotRead(kRAM_NorSpr_SpriteID, slot)) ||
        SlotRead(kRAM_NorSpr_OffCameraFlag, slot) != 0) {
        return;
    }
    for (int other = static_cast<int>(slot) - 1; other >= 0; --other) {
        const uint8_t b = static_cast<uint8_t>(other);
        scratch01_ = b;
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, b) == 0) {
            continue;
        }
        if (IgnoresOtherSprites(SlotRead(kRAM_NorSpr_SpriteID, b)) ||
            SlotRead(kRAM_NorSpr_OffCameraFlag, b) != 0) {
            continue;
        }
        // X is the other slot's hitbox and Y this one's (CODE_0DE251).
        if (!HitboxesOverlap(static_cast<uint8_t>(b + 1), static_cast<uint8_t>(slot + 1))) {
            // CODE_0DE078: they have come apart again.
            SlotWrite(kRAM_NorSpr_TouchedMask, b,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_TouchedMask, b) &
                                           kSpriteContactBitClear[slot]));
            continue;
        }
        const uint8_t combined = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) |
                                                      SlotRead(kRAM_NorSpr_SpriteStatusFlags, b));
        if ((combined & 0x80) == 0) {
            const uint8_t mask = SlotRead(kRAM_NorSpr_TouchedMask, b);
            if ((mask & kSpriteContactBit[slot]) != 0) {
                continue;  // already counted
            }
            SlotWrite(kRAM_NorSpr_TouchedMask, b,
                      static_cast<uint8_t>(mask | kSpriteContactBit[slot]));
        }
        ResolveSpriteCollision(slot, b);  // CODE_0DE08B
    }
}

// CODE_0DE08B: which of the two sprites, if either, kills the other.
void Game::ResolveSpriteCollision(uint8_t slotA, uint8_t slotB) {
    const uint8_t statusA = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slotA);
    const uint8_t statusB = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slotB);
    if (((statusA | statusB) & 0x20) != 0) {
        return;  // one of them is already dead
    }
    if (SlotRead(kRAM_NorSpr_SpriteID, slotA) == kSpriteID_HammerBro) {
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slotA, 0x00);
    }
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slotA) >= 0x06) {
        // A is a rolling shell.
        if (IsNegative(statusB)) {
            SetScoreSprite(slotA, 0x06);
            KillSprite(slotA);
        }
        KillSprite(slotB);
        const uint8_t chain = SlotRead(kRAM_NorSpr_KillCounter, slotA);
        SetScoreSprite(slotB, static_cast<uint8_t>(chain + 4));
        SlotWrite(kRAM_NorSpr_KillCounter, slotA, static_cast<uint8_t>(chain + 1));
        PlayKillChainSound(SlotRead(kRAM_NorSpr_KillCounter, slotA));
        return;
    }
    // CODE_0DE0CC
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slotB) >= 0x06) {
        if (SlotRead(kRAM_NorSpr_SpriteID, slotB) == kSpriteID_HammerBro) {
            return;
        }
        KillSprite(slotA);
        InitializeContactSprite(slotA);  // CODE_0FE0AC, new in SMBLL
        const uint8_t chain = SlotRead(kRAM_NorSpr_KillCounter, slotB);
        SetScoreSprite(slotA, static_cast<uint8_t>(chain + 4));
        SlotWrite(kRAM_NorSpr_KillCounter, slotB, static_cast<uint8_t>(chain + 1));
        PlayKillChainSound(SlotRead(kRAM_NorSpr_KillCounter, slotB));
        return;
    }
    // CODE_0DE103: two walkers just bounce off each other.
    ReverseSpriteIfNotImmune(slotB);
    ReverseSpriteIfNotImmune(slotA);
}

// CODE_0DE0F3: the rising "stomp" jingle, capped at the seventh step.
void Game::PlayKillChainSound(uint8_t chain) {
    const uint8_t sound = static_cast<uint8_t>(chain + kSound0060_Stomp1 - 1);
    soundCh1_ = sound < static_cast<uint8_t>(kSound0060_Stomp7 + 1) ? sound : 0x00;
}

// ---------------------------------------------------------------------------
// CODE_0DDAFC: a sprite the camera has left far enough behind (or which
// has run far enough ahead) is erased so the slot can be reused.
// ---------------------------------------------------------------------------

void Game::CullSpriteOffCamera(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_RedFlyingCheepCheepGenerator) {
        return;
    }
    // The carry the CPYs leave is load-bearing for the SBC below: each of
    // the three matches leaves it set and adds $39, and otherwise the
    // last `CPY #$0D` leaves id >= $0D.
    uint8_t a = unknownRAM071C_;
    bool carry;
    if (id == kSpriteID_HammerBro || id == kSpriteID_RedPiranhaPlant ||
        id == kSpriteID_PiranhaPlant) {
        carry = true;
        a = AddWithCarry(a, 0x38, carry);
    } else {
        carry = id >= 0x0D;
    }
    const uint8_t leftLo = SubWithBorrow(a, 0x48, carry);
    const uint8_t leftHi = SubWithBorrow(layer1XPosHi_, 0x00, carry);

    carry = false;
    const uint8_t rightLo = AddWithCarry(unknownRAM071D_, 0x48, carry);
    const uint8_t rightHi = AddWithCarry(unknownRAM071B_, 0x00, carry);
    scratch01_ = leftLo;
    scratch00_ = leftHi;
    scratch03_ = rightLo;
    scratch02_ = rightHi;

    if (SpriteIsPastLimit(slot, leftLo, leftHi)) {
        EraseSprite(slot);
        return;
    }
    if (SpriteIsPastLimit(slot, rightLo, rightHi)) {
        return;  // still inside the right limit
    }
    if (SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) == 0x05) {
        return;
    }
    if (id == kSpriteID_PiranhaPlant || id == kSpriteID_RedPiranhaPlant ||
        id == kSpriteID_Flagpole || id == kSpriteID_GoalObject || id == kSpriteID_RedSpringboard) {
        return;
    }
    EraseSprite(slot);
}

// The CMP/SBC/BMI pair CODE_0DDAFC uses twice: is (sprite X - limit)
// negative?
bool Game::SpriteIsPastLimit(uint8_t slot, uint8_t limitLo, uint8_t limitHi) const {
    bool carry = true;
    SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), limitLo, carry);
    return IsNegative(SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), limitHi, carry));
}

} // namespace Games::SMBLL
