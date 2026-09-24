// Bowser: his initialization and behaviour, the bridge he stands on
// coming apart under him, and the fire he breathes. M3 Unit 6, produced
// from SMB1's SpritesBowser.cpp (audited against SMB1's listing first,
// see docs/SMB1_AUDIT_LOG.md) with SMBLL's deltas:
//
//   - CODE_0DC7DE clears every *other* Bowser in slots 0-4 before it
//     claims its partner, so a second one never coexists with the first;
//   - a defeated Bowser that has fallen off the bottom wipes the room only
//     when $0EC4 is set or $0201 is 2 -- otherwise he just stops;
//   - the battle music is the final one when $0EC4 is set, where SMB1
//     tests world 8;
//   - his draw erases him once he is more than $40 pixels off the left
//     edge (CODE_0FD73D's `$E2/$E3`).
//
//   CODE_0DC7DE                              his initialization
//   CODE_0DD448                              his main
//   CODE_0DD5C5 / CODE_0DD5EA                his draw chain and fire delay
//   CODE_0DD38A                              a bridge segment's sprite
//   CODE_0DD3BA                              the bridge coming down
//   CODE_0DC857 / CODE_0DD5FC / CODE_0FD3E9  the fire: spawn, flight, tiles
//   CODE_0FD73D / CODE_0FD0BB                his drawing, the planks
//   CODE_0FE26D / CODE_0FE2ED                the lava check and splash
//
// Bowser takes two sprite slots: the one the sprite list gave him and a
// partner CODE_0DC827 claims, whose position and status he mirrors every
// frame so the draw engine has twelve OAM entries to work with.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;

constexpr uint16_t kRAM_RandomByte1 = 0x07B7;            // !RAM_SMBLL_Global_RandomByte1,x
constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;         // $47,x
constexpr uint16_t kRAM_NorSpr_OAMProperty = 0x0257;    // $0257,x
constexpr uint16_t kRAM_NorSpr_SubXPos = 0x0402;        // $0402,x
constexpr uint16_t kRAM_PartnerSpriteSlot = 0x06CF;     // $06CF

// Bowser's own RAM and the bridge sprites' tables -- the same addresses
// as SMB1's.
constexpr uint16_t kRAM_Bowser_Slot = 0x0368;
constexpr uint16_t kRAM_Bowser_FacingPhase = 0x0363;     // bit 0 = which way he looks, bit 7 = breathing
constexpr uint16_t kRAM_Bowser_BridgeTimer = 0x0364;     // _WaitBeforeBreakingNextBridgeSegment
constexpr uint16_t kRAM_Bowser_XAcceleration = 0x0365;
constexpr uint16_t kRAM_Bowser_InitialXPosLo = 0x0366;
constexpr uint16_t kRAM_Bowser_BrokenBridgeSegments = 0x0369;
constexpr uint16_t kRAM_Bowser_UnusedBridgeSegmentIndex = 0x0334;
constexpr uint16_t kRAM_Bowser_CurrentHP = 0x0283;
constexpr uint16_t kRAM_Bowser_UnknownRAM = 0x0201;      // _UnknownRAM: 1 suppresses the lava check
constexpr uint16_t kRAM_Bowser_WoozyFrame = 0x03CA;      // _WoozyEffectAnimationFrame
constexpr uint16_t kRAM_Bowser_FeelingWoozyFlag = 0x03CB;
constexpr uint16_t kRAM_Bowser_TileRow = 0x014C;         // $014C: DATA_0FD65C's pick for this frame
constexpr uint16_t kRAM_LavaSplashSlot = 0x02FC;         // $02FC: which sprite fell in, 1-based
constexpr uint16_t kRAM_LavaSplashFrame = 0x02F9;        // $02F9
constexpr uint16_t kRAM_LavaSplashXLo = 0x02FA;          // $02FA/$02FB, 16-bit
constexpr uint16_t kRAM_LavaSplashWidth = 0x0096;        // $96: 8 for Bowser, 4 for anything else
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

// DATA_0DD444 (byte-checked against SMBLL's listing): how long
// Bowser waits before his next jump, and how far he wanders from where
// he started.
constexpr uint8_t kBowserJumpDelay[4] = {0x21, 0x41, 0x11, 0x31};

// DATA_0DD37B: the tilemap
// column of each of the fifteen bridge segments, in the order they fall.
constexpr uint8_t kBridgeSegmentColumn[15] = {
    0x1A, 0x58, 0x98, 0x96, 0x94, 0x92, 0x90, 0x8E,
    0x8C, 0x8A, 0x88, 0x86, 0x84, 0x82, 0x80,
};

// DATA_0DD5E2 (the USA `else` arm; the `if` arm is PAL's): the eight delays between Bowser's fireballs, cycled through.
constexpr uint8_t kBowserFireDelay[8] = {0xBF, 0x40, 0xBF, 0xBF, 0xBF, 0x40, 0x40, 0xBF};

// DATA_0DC851 / DATA_0DC855: the heights his fire can come in at, and
// which way it drifts to reach one.
constexpr uint8_t kBowserFireY[4] = {0x90, 0x80, 0x70, 0x90};
constexpr uint8_t kBowserFireDrift[2] = {0xFF, 0x01};

// DATA_0FD4CA / DATA_0FD4CD: the fireball's three
// animation tiles, and the three trail tiles plus the three palettes
// SMAS gives the trail.
constexpr uint8_t kBowserFireTile[3] = {0x86, 0xA6, 0x89};
constexpr uint8_t kBowserFireTrailTile[6] = {0x30, 0x31, 0x32, 0x06, 0x0A, 0x0E};

// Bowser's own drawing tables. Every table in this file was byte-checked
// against SMBLL's listing by script; all match SMB1's bytes.

// DATA_0FD608: six tiles per row, 14 rows -- seven poses
// facing left then the same seven facing right, $2A bytes on.
constexpr uint8_t kBowserTiles[84] = {
    0xC0, 0xE0, 0xC4, 0xC2, 0xE2, 0xC5, 0xC6, 0xE6, 0xD4, 0xC8, 0xE8, 0xD5, 0xCA, 0xEA, 0xE4, 0xC8,
    0xEC, 0xE5, 0xCC, 0xE0, 0xF4, 0xCE, 0xE2, 0xF5, 0xC0, 0xE0, 0xC4, 0xEE, 0xE2, 0xC5, 0xCC, 0xE0,
    0x94, 0xA4, 0xE2, 0x95, 0x80, 0xA0, 0x84, 0x82, 0xA2, 0x85, 0xC2, 0xE2, 0xC5, 0xC0, 0xE0, 0xC4,
    0xC8, 0xE8, 0xD5, 0xC6, 0xE6, 0xD4, 0xC8, 0xEC, 0xE5, 0xCA, 0xEA, 0xE4, 0xCE, 0xE2, 0xF5, 0xCC,
    0xE0, 0xF4, 0xEE, 0xE2, 0xC5, 0xC0, 0xE0, 0xC4, 0xA4, 0xE2, 0x95, 0xCC, 0xE0, 0x94, 0x82, 0xA2,
    0x85, 0x80, 0xA0, 0x84,
};
// DATA_0FD65C: animation step -> row of the table above.
constexpr uint8_t kBowserTileRow[10] = {0x00, 0x01, 0x01, 0x00, 0x02, 0x02, 0x03, 0x04, 0x05, 0x06};
// DATA_0FD666: and the two rows the open mouth alternates.
constexpr uint8_t kBowserFireRow[2] = {0x08, 0x09};

// DATA_0FD668-DATA_0FD6C3 (8 x 13): the two stars that circle
// his head after a fireball hits -- X, Y, tile and property for each,
// one step every four frames. A zero Y means "not this frame".
constexpr uint8_t kWoozyXA[13] = {0xEE, 0xEE, 0xEE, 0x00, 0xF6, 0xF6, 0xF6, 0x00, 0xEC, 0xEC, 0xEC, 0x00, 0x00};
constexpr uint8_t kWoozyXB[13] = {0x00, 0x00, 0xE8, 0xE8, 0xE8, 0x00, 0xF2, 0xF2, 0xF2, 0x00, 0xFA, 0xFA, 0xFA};
constexpr uint8_t kWoozyYA[13] = {0xEA, 0xEA, 0xEA, 0x00, 0xE5, 0xE5, 0xE5, 0x00, 0xE4, 0xE4, 0xE4, 0x00, 0x00};
constexpr uint8_t kWoozyYB[13] = {0x00, 0x00, 0xE8, 0xE8, 0xE8, 0x00, 0xED, 0xED, 0xED, 0x00, 0xE5, 0xE5, 0xE5};
constexpr uint8_t kWoozyTileA[13] = {0xA9, 0xB9, 0xE8, 0x00, 0xA9, 0xB9, 0xE8, 0x00, 0xA9, 0xB9, 0xE8, 0x00, 0x00};
constexpr uint8_t kWoozyTileB[13] = {0x00, 0x00, 0xA9, 0xB9, 0xE8, 0x00, 0xA9, 0xB9, 0xE8, 0x00, 0xA9, 0xB9, 0xE8};
constexpr uint8_t kWoozyPropA[13] = {0x27, 0x27, 0x26, 0x27, 0x27, 0x27, 0x26, 0x27, 0x27, 0x27, 0x26, 0x27, 0x27};
constexpr uint8_t kWoozyPropB[13] = {0x27, 0x27, 0x27, 0x27, 0x26, 0x27, 0x27, 0x27, 0x26, 0x27, 0x27, 0x27, 0x26};

// DATA_0FD1CD (9 x 8): the eight tiles of a falling bridge
// plank, one row per animation frame.
constexpr uint8_t kBridgeTiles[72] = {
    0x10, 0x20, 0xFC, 0xFC, 0x11, 0x21, 0xFC, 0xFC,
    0x10, 0x20, 0xFC, 0xFC, 0x11, 0x21, 0xFC, 0xFC,
    0x12, 0x22, 0xFC, 0xFC, 0x13, 0x23, 0xFC, 0xFC,
    0x14, 0x24, 0x16, 0xFC, 0x15, 0x25, 0x17, 0xFC,
    0x4C, 0x5C, 0x4E, 0x5E, 0x4D, 0x5D, 0x4F, 0x5F,
    0x8C, 0x9C, 0x8E, 0x9E, 0x8D, 0x9D, 0x8F, 0x9F,
    0xAC, 0xBC, 0xAE, 0xBE, 0xAD, 0xBD, 0xAF, 0xBF,
    0xAC, 0xBC, 0xAE, 0xBE, 0xAD, 0xBD, 0xAF, 0xBF,
    0xAC, 0xBC, 0xAE, 0xBE, 0xAD, 0xBD, 0xAF, 0xBF,
};
// DATA_0FD215: how far the plank has fallen, per frame. Two
// consecutive entries are read, so the two halves tilt apart.
constexpr uint8_t kBridgeRowOffset[11] = {0x00, 0x00, 0x01, 0x03, 0x06, 0x0A, 0x0F, 0x14, 0x1C, 0x24, 0x3C};

// The lava splash CODE_0FE26D throws up: DATA_0FE35E
// (X, sign-extended and alternating either side of the centre),
// DATA_0FE386 (Y), DATA_0FE3AE (property, alternating X-flip) and
// DATA_0FE3B7 (tile).
// Step 5 indexes 40-47, past the end of both tables: the ROM reads on
// into the next table, so its X offsets are DATA_0FE386's first eight
// bytes and its Y bytes DATA_0FE3AE's (the tables are contiguous at
// $0FE35E/$0FE386/$0FE3AE). Carried here as the tail of each.
constexpr uint8_t kLavaSplashX[48] = {
    0xF6, 0x02, 0xF1, 0x07, 0xF2, 0x06, 0xED, 0x0B,
    0xF3, 0x05, 0xEE, 0x0A, 0xEF, 0x09, 0xEA, 0x0E,
    0xF1, 0x07, 0xEC, 0x0C, 0xED, 0x0B, 0xE8, 0x10,
    0xF0, 0x08, 0xEB, 0x0D, 0xEC, 0x0C, 0xE7, 0x11,
    0xEF, 0x09, 0xEA, 0x0E, 0xEB, 0x0D, 0xE6, 0x12,
    0xF5, 0xF5, 0xF8, 0xF8, 0xF1, 0xF1, 0xF4, 0xF4, // DATA_0FE386[0-7]
};
constexpr uint8_t kLavaSplashY[48] = {
    0xF5, 0xF5, 0xF8, 0xF8, 0xF1, 0xF1, 0xF4, 0xF4,
    0xF4, 0xF4, 0xF7, 0xF7, 0xF0, 0xF0, 0xF3, 0xF3,
    0xF2, 0xF2, 0xF5, 0xF5, 0xEE, 0xEE, 0xF1, 0xF1,
    0xF1, 0xF1, 0xF4, 0xF4, 0xED, 0xED, 0xF0, 0xF0,
    0xF0, 0xF0, 0xF3, 0xF3, 0xEC, 0xEC, 0xEF, 0xEF,
    0x28, 0x68, 0x28, 0x68, 0x28, 0x68, 0x28, 0x68, // DATA_0FE3AE[0-7]
};
constexpr uint8_t kLavaSplashProperty[9] = {0x28, 0x68, 0x28, 0x68, 0x28, 0x68, 0x28, 0x68, 0x28};
constexpr uint8_t kLavaSplashTile[6] = {0x33, 0x33, 0x34, 0x35, 0x36, 0x37};

} // namespace

// ---------------------------------------------------------------------------
// CODE_0DC7DE
// ---------------------------------------------------------------------------

void Game::InitBowser(uint8_t slot) {
    // `LDY #$04 / CPY $9E / BEQ / ... DEY / BPL`: slots 4 down to 0, his
    // own skipped, and any other Bowser is removed (ID and exists flag).
    for (int y = 0x04; y >= 0; --y) {
        const uint8_t other = static_cast<uint8_t>(y);
        if (other == (unknownRAM009E_ & 0xFF) || SlotRead(kRAM_NorSpr_SpriteID, other) != kSpriteID_Bowser) {
            continue;
        }
        SlotWrite(kRAM_NorSpr_SpriteID, other, 0x00);
        SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, other, 0x00);
    }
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
// CODE_0DD448: he paces a fixed distance
// either side of where he started, jumps on a random cadence, breathes
// fire in worlds 1-5 and 8, and throws hammers in worlds 6-8 (world
// index 5 and up).
// ---------------------------------------------------------------------------

void Game::BowserMain(uint8_t slot) {
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
        // Killed: he falls, and once he is off the bottom every sprite
        // in the room goes with him.
        if (SlotRead(kRAM_NorSpr_YPosLo, slot) >= 0xE0) {
            // SMBLL only wipes the room when $0EC4 is set or $0201 is 2;
            // otherwise the `RTS` leaves him parked below the screen.
            if (unknownRAM0EC4_ != 0 || ReadRam(kRAM_Bowser_UnknownRAM) == 0x02) {
                EraseAllSprites();  // CODE_0DD462
            }
            return;
        }
        ApplySpriteGravity(slot, 0x0F, 0x02);  // CODE_0DBF2D's USA arm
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

    // CODE_0DD483: he turns to face the other way every $20 frames.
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
        // CODE_0DD4C1: every fourth frame he steps, and he picks a new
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

// CODE_0DD500: the jump timer either runs him through a hop or, while it
// is zero, lets gravity bring him down (and, in world 8, lets him throw a
// hammer on the way).
void Game::BowserJumpOrLand(uint8_t slot, bool frozen) {
    const uint8_t timer = timers0788_[kTimerNorSpr0792 + slot];
    if (!frozen && timer == 0) {
        ApplySpriteGravity(slot, 0x0F, 0x02);  // CODE_0DBF2D
        if (currentWorld_ >= 0x05 && (frameCounter_ & 0x03) == 0) {
            SpawnThrownHammer(slot);
        }
        if (SlotRead(kRAM_NorSpr_YPosLo, slot) >= 0x80) {
            // Landed, so wind the jump timer again.
            timers0788_[kTimerNorSpr0792 + slot] =
                kBowserJumpDelay[SlotRead(kRAM_RandomByte1, slot) & 0x03];
        }
    } else if (!frozen && timer == 0x01) {
        // CODE_0DD52E: the frame the timer runs out, he leaves the ground.
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) - 1));
        ClearSpriteYSpeed(slot);
        SlotWrite(kRAM_NorSpr_YSpeed, slot, 0xFE);
    }
    BowserBreatheFire(slot);
}

// CODE_0DD53C: world index 7 or below 5 breathes fire -- worlds 1-5
// and 8.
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
                continue;  // the original's `BMI CODE_0DD53C`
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

// CODE_0DD56E: draw him, then put the partner slot where his other half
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
            unknownRAM0EC4_ != 0 ? kLevelMusic_FinalBowserBattle : kLevelMusic_BowserBattle;
        musicCh1_ = music;
        WriteRam(kRAM_Bowser_MusicLatch, music);
    }
    SlotWrite(kRAM_NorSpr_SpriteID, partner, kSpriteID_Bowser);
    SlotWrite(kRAM_NorSpr_OAMProperty, partner, 0x20);
    WriteRam(kRAM_Bowser_DrawPass, 0x00);
}

// CODE_0DD5C5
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

// CODE_0DD5EA: the eight-entry fire delay ring.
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

// CODE_0DD38A
void Game::InitializeBridgeSegmentSprite(uint8_t column, uint8_t page) {
    const uint8_t index = static_cast<uint8_t>(ReadRam(kRAM_Bowser_BrokenBridgeSegments) - 2);
    WriteRam(kRAM_Bowser_UnusedBridgeSegmentIndex, index);
    if ((column & 0x80) == 0) {
        return;  // the first two columns are the bridge's anchors
    }
    SlotWrite(kRAM_BridgeSpr_AnimationFrame, index, 0x00);
    SlotWrite(kRAM_BridgeSpr_SpriteSlotExistsFlag, index, 0x01);
    const uint8_t pixels = static_cast<uint8_t>((column & 0x1F) << 3);
    scratch00E4_ = pixels;
    SlotWrite(kRAM_BridgeSpr_XPosLo, index,
              static_cast<uint8_t>(pixels - static_cast<uint8_t>(scratch0042_ & 0xFF)));
    SlotWrite(kRAM_BridgeSpr_AnimationFrameTimer, index, 0x03);
    (void)page;
}

// CODE_0DD3BA. Reached from the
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
        // CODE_0DD3E7: he is falling into the lava.
        ApplySpriteGravity(slot, 0x0F, 0x02);
        BowserDrawAndBreathe(slot);
        return;
    }

    // CODE_0DD3ED: one segment every four frames.
    const uint8_t timer = static_cast<uint8_t>(ReadRam(kRAM_Bowser_BridgeTimer) - 1);
    WriteRam(kRAM_Bowser_BridgeTimer, timer);
    if (timer == 0) {
        WriteRam(kRAM_Bowser_BridgeTimer, 0x04);
        WriteRam(kRAM_Bowser_FacingPhase,
                 static_cast<uint8_t>(ReadRam(kRAM_Bowser_FacingPhase) ^ 0x01));
        const uint8_t broken = ReadRam(kRAM_Bowser_BrokenBridgeSegments);
        // Unbounded in the ROM; unreachable past 14, since at $0F the
        // status becomes $40 and this path is never taken again.
        const uint8_t column = kBridgeSegmentColumn[broken % 15];
        scratch05_ = 0x02;
        scratch04_ = column;
        InitializeBridgeSegmentSprite(column, 0x02);
        // The blank-tile group of the single-block stripe writer, at the
        // tilemap word ($02 << 8) | column, then CODE_0D9085's advance.
        BufferStripeAtAddress(static_cast<uint16_t>(0x0200 | column), 0x03,
                              static_cast<uint8_t>(bus_.Read8(kStripeImageUploadIndex) + 1));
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

// CODE_0DD3D4
void Game::BridgeDestructionFinished() {
    if (ReadRam(0x0095) == 0) {
        musicCh1_ = kLevelMusic_PassedBoss;
        WriteRam(0x0095, kLevelMusic_PassedBoss);
    }
    ++currentState_;
    EraseAllSprites();
}

// ---------------------------------------------------------------------------
// The fire he breathes. CODE_0DC857 is the generator's spawn half:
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
        // The `BEQ` fell through: no Bowser to breathe it, so it comes from the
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

// CODE_0FD399: the other spawn path, used when Bowser himself is there --
// reached from his draw when his mouth opens. (CODE_0DC8DE in bank $03
// is an identical copy nothing references.)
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
    // `LDA target / LDY #$00 / CMP YPosLo,x / BCC + / INY / + LDA
    // DATA_0FD397,y`: the CMP sets the carry when the target is at or
    // below the mouth (a larger Y), and the BCC is what skips the INY --
    // so index 0 ($FF, drift upwards) is the target-is-ABOVE case and
    // index 1 ($01) is target-below. Inverted, the fireball drifts away
    // from its target instead of towards it, never arrives, and keeps
    // going: with Bowser's mouth above most of the four target heights
    // that is three fireballs out of four sailing off the top of the
    // screen while the X movement carries them left.
    SlotWrite(kRAM_NorSpr_SubYSpeed, slot,
              kBowserFireDrift[target >= SlotRead(kRAM_NorSpr_YPosLo, slot) ? 1 : 0]);
    spriteToRandomlyGenerate_ = 0x00;
    // CODE_0DC912
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, 0x08);
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SubXPos, slot, 0x00);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
}

// CODE_0DD5FC: the fireball in flight. It moves left a fixed amount each
// frame and creeps towards the height its spawn picked.
void Game::BowserFireMain(uint8_t slot) {
    if (slot == ReadRam(kRAM_Fire_OwnerSlot) && ReadRam(kRAM_Fire_Active) != 0 &&
        ReadRam(kRAM_Fire_AnimationPhase) == 0x06) {
        return;  // still inside Bowser's mouth
    }
    if (freezeSpritesTimer_ == 0) {
        const uint8_t step = useLateStageSpriteBehaviorFlag_ != 0 ? 0x60 : 0x40;
        scratch00_ = step;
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

// CODE_0DCC7B
void Game::BowserFireGeneratorMain(uint8_t slot) {
    BowserFireMain(slot);
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);
    ComputeSpriteHitboxAndOffscreen(slot);
    PlayerSpriteContact(slot);
    CullSpriteOffCamera(slot);
}

// ---------------------------------------------------------------------------
// CODE_0FD3E9: the fireball is two tiles side by side, and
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
        // `CMP #$03 / BNE`: leave a trail tile where the fireball was.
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
    scratch00E4_ = frame; // `STX $E4`
    bus_.Write8(kSpriteOAMBase + oam + 2, kBowserFireTile[frame % 3]);
    bus_.Write8(kSpriteOAMBase + oam + 4 + 2, static_cast<uint8_t>(kBowserFireTile[frame % 3] + 1));

    // The two tile-size bytes. Bit 0 is X's ninth bit, and CODE_0FD46C
    // takes it from the high byte of the *screen* X -- `$E5/$E6` after
    // `SBC $42` -- not from the sprite's level-space page. Using XPosHi
    // meant the left tile carried bit 0 for the whole of 8-4 (X is past
    // $0100 everywhere on the bridge), so libSoup sign-extended its X to
    // screenX - 256 and drew it off the left edge. It only came into
    // view on the frames after the fireball crossed the left edge, where
    // the wrapped byte makes screenX - 256 land at about -1 -- which is
    // exactly where it is supposed to be by then.
    const uint16_t absolute = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) |
                                                   (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    const uint16_t left = static_cast<uint16_t>(absolute - scratch0042_);
    const uint16_t right = static_cast<uint16_t>(left + 0x0008);
    WriteRam(0x00E5, static_cast<uint8_t>(left & 0xFF));
    WriteRam(0x00E6, static_cast<uint8_t>(left >> 8));
    WriteRam(0x00E7, static_cast<uint8_t>(right & 0xFF));
    WriteRam(0x00E8, static_cast<uint8_t>(right >> 8));
    WriteRam(0x00E9, 0x02);
    bus_.Write8(kSpriteOAMSizeBase + oam,
                static_cast<uint8_t>(0x02 | ((left >> 8) != 0 ? 0x01 : 0x00)));
    bus_.Write8(kSpriteOAMSizeBase + oam + 4,
                static_cast<uint8_t>(0x02 | ((right >> 8) != 0 ? 0x01 : 0x00)));

    if (SlotRead(kRAM_Fire_TrailFlag, slot) != 0) {
        const uint16_t trail = static_cast<uint16_t>(SlotRead(kRAM_Fire_TrailXLo, slot) |
                                                    (SlotRead(kRAM_Fire_TrailXHi, slot) << 8));
        const uint16_t trailScreen = static_cast<uint16_t>(trail - scratch0042_);
        WriteRam(0x00E5, static_cast<uint8_t>(trailScreen & 0xFF));
        WriteRam(0x00E6, static_cast<uint8_t>(trailScreen >> 8));
        WriteRam(0x00E9, 0x00);
        bus_.Write8(kSpriteOAMBase + oam + 8, static_cast<uint8_t>(trailScreen & 0xFF));
        bus_.Write8(kSpriteOAMBase + oam + 8 + 1,
                    static_cast<uint8_t>((SlotRead(kRAM_Fire_Frame, slot) >> 1) + 0x04 +
                                         SlotRead(kRAM_Fire_TrailY, slot)));
        bus_.Write8(kSpriteOAMBase + oam + 8 + 2, kBowserFireTrailTile[frame % 6]);
        bus_.Write8(kSpriteOAMBase + oam + 8 + 3, 0x28);
        // CODE_0FD4BE reads the same `$E6` the fireball's own bytes do,
        // after the trail's `SBC $42` -- so again the screen X's high
        // byte, not $0F6B's page.
        bus_.Write8(kSpriteOAMSizeBase + oam + 8,
                    (trailScreen >> 8) != 0 ? 0x01 : 0x00);
    }
    SlotWrite(kRAM_Fire_Frame, slot,
              static_cast<uint8_t>(SlotRead(kRAM_Fire_Frame, slot) + 1));
}

// ---------------------------------------------------------------------------
// CODE_0FD73D. Bowser is six 16x16 tiles in two columns
// of three, and which six they are comes out of DATA_0FD608 through an
// index that is either his walk cycle ($014B, stepping every eight
// frames) or, while he is breathing, a fixed pair from DATA_0FD666.
//
// This is also what launches his fireball: the cycle reaching $06 is
// the mouth opening, and that is where CODE_0FD399 is called.
// ---------------------------------------------------------------------------

void Game::DrawBowser(uint8_t slot) {
    if (ReadRam(kRAM_Bowser_FeelingWoozyFlag) != 0) {
        DrawBowserWoozyStars(); // CODE_0FD6D0
    }

    // CODE_0FD748: pick the row of DATA_0FD608 this frame draws.
    uint8_t row;
    if (ReadRam(kRAM_Fire_Active) != 0) {
        const uint8_t phase = ReadRam(kRAM_Fire_AnimationPhase);
        // Note the asymmetry: only the $08 case divides, the others
        // index DATA_0FD65C with the raw phase.
        row = (phase == 0x08) ? kBowserFireRow[(ReadRam(kRAM_Fire_Active) >> 2) & 0x01] : phase;
    } else {
        // CODE_0FD762: the walk cycle restarts while he is stunned.
        if (timers0788_[kTimerNorSpr0792 + slot] == 0) {
            WriteRam(kRAM_Fire_AnimationPhase, 0x00);
        }
        row = static_cast<uint8_t>(ReadRam(kRAM_Fire_AnimationPhase) >> 3);
    }
    const uint8_t tileRow = kBowserTileRow[row % 10]; // DATA_0FD65C -> $014C
    WriteRam(kRAM_Bowser_TileRow, tileRow);

    // The six entries' positions. Two columns 8 apart, and
    // the far one is three entries wide.
    uint32_t oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01); // $03AE
    const uint8_t screenY = SlotRead(kTblScreenY, 0x01);   // $03B9
    bus_.Write8(kSpriteOAMBase + oam + 0x00, screenX);
    bus_.Write8(kSpriteOAMBase + oam + 0x04, screenX);
    const uint8_t midX = static_cast<uint8_t>(screenX + 0x08);
    bus_.Write8(kSpriteOAMBase + oam + 0x08, midX);
    const uint8_t farX = static_cast<uint8_t>(midX + 0x08);
    bus_.Write8(kSpriteOAMBase + oam + 0x0C, farX);
    bus_.Write8(kSpriteOAMBase + oam + 0x10, farX);
    bus_.Write8(kSpriteOAMBase + oam + 0x14, farX);
    bus_.Write8(kSpriteOAMBase + oam + 0x01, screenY);
    bus_.Write8(kSpriteOAMBase + oam + 0x0D, screenY);
    const uint8_t lowY = static_cast<uint8_t>(screenY + 0x10);
    bus_.Write8(kSpriteOAMBase + oam + 0x05, lowY);
    bus_.Write8(kSpriteOAMBase + oam + 0x11, lowY);
    const uint8_t highY = static_cast<uint8_t>(lowY - 0x18);
    bus_.Write8(kSpriteOAMBase + oam + 0x09, highY);
    bus_.Write8(kSpriteOAMBase + oam + 0x15, highY);

    // CODE_0FD7BD / CODE_0FD7BF: facing 1 draws unflipped, anything else X-flipped.
    const uint8_t facing = SlotRead(kRAM_NorSpr_Facing, slot); // $DE
    WriteRam(0x00DE, facing);
    const uint8_t property = (facing == 0x01) ? 0x21 : 0x61;
    for (uint32_t entry = 0; entry < 6; ++entry) {
        bus_.Write8(kSpriteOAMBase + oam + entry * 4 + 3, property);
    }

    // CODE_0FD7F4: six tiles from row * 6, or from row * 6 + $2A when he
    // faces the other way -- the table holds both halves.
    unknownRAM009E_ = slot;
    uint8_t index = static_cast<uint8_t>(tileRow * 6);
    uint8_t last = static_cast<uint8_t>(index + 0x06); // $DD
    if (facing != 0x01) {
        last = static_cast<uint8_t>(last + 0x2A);
        index = static_cast<uint8_t>(last - 0x06);
    }
    WriteRam(0x00DD, last);
    for (; index != last; ++index) {
        bus_.Write8(kSpriteOAMBase + oam + 2, kBowserTiles[index % 84]);
        bus_.Write8(kSpriteOAMSizeBase + oam, 0x02);
        oam = static_cast<uint8_t>(oam + 4);
    }
    // After that loop: two entries measured from where the loop left off --
    // the woozy stars' pair, kept 8x8.
    bus_.Write8(kOAMTileSizeBuffer + 0x3F * 4 + oam, 0x00);
    bus_.Write8(kOAMTileSizeBuffer + 0x3C * 4 + oam, 0x00);

    // CODE_0FD848 on: the ninth X bit per column. Note that entries 2-5 are
    // set to $01, not $03, which drops the 16x16 bit the tile loop just
    // wrote -- that is what the cartridge does.
    const uint16_t absolute = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) |
                                                   (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    const uint16_t nearColumn = static_cast<uint16_t>(absolute - scratch0042_);
    const uint16_t midColumn = static_cast<uint16_t>(nearColumn + 0x0008);
    const uint16_t farColumn = static_cast<uint16_t>(midColumn + 0x0008);
    WriteRam(0x00E4, static_cast<uint8_t>(nearColumn & 0xFF));
    WriteRam(0x00E5, static_cast<uint8_t>(nearColumn >> 8));
    WriteRam(0x00E6, static_cast<uint8_t>(midColumn & 0xFF));
    WriteRam(0x00E7, static_cast<uint8_t>(midColumn >> 8));
    WriteRam(0x00E8, static_cast<uint8_t>(farColumn & 0xFF));
    WriteRam(0x00E9, static_cast<uint8_t>(farColumn >> 8));
    // SMBLL only: `ADC #$0030 / STA $E2`, and a high byte of $FF -- the
    // far column more than $30 pixels past the left edge -- removes him.
    // The drawing below still runs this frame.
    scratchE2_ = static_cast<uint16_t>(farColumn + 0x0030);
    if ((scratchE2_ >> 8) == 0xFF) {
        SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x00);
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
        SlotWrite(kRAM_NorSpr_SpriteID, slot, 0x00);
    }
    oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
    if ((nearColumn >> 8) != 0) {
        bus_.Write8(kSpriteOAMSizeBase + oam + 0x00, 0x03);
        bus_.Write8(kSpriteOAMSizeBase + oam + 0x04, 0x03);
    }
    if ((midColumn >> 8) != 0) {
        bus_.Write8(kSpriteOAMSizeBase + oam + 0x08, 0x01);
    }
    if ((farColumn >> 8) != 0) {
        bus_.Write8(kSpriteOAMSizeBase + oam + 0x0C, 0x01);
        bus_.Write8(kSpriteOAMSizeBase + oam + 0x10, 0x01);
        bus_.Write8(kSpriteOAMSizeBase + oam + 0x14, 0x01);
    }

    // CODE_0FD86C: advance the animation. Not breathing, the walk cycle
    // runs to $30 and wraps; breathing, the countdown runs out and phase
    // $06 -- the open mouth -- is where the fireball leaves.
    if (ReadRam(kRAM_Fire_Active) == 0) {
        WriteRam(kRAM_Fire_Active, 0x00);
        const uint8_t phase = static_cast<uint8_t>(ReadRam(kRAM_Fire_AnimationPhase) + 1);
        WriteRam(kRAM_Fire_AnimationPhase, phase >= 0x30 ? 0x00 : phase);
    } else {
        const uint8_t remaining = static_cast<uint8_t>(ReadRam(kRAM_Fire_Active) - 1);
        WriteRam(kRAM_Fire_Active, remaining);
        if (remaining == 0) {
            if (ReadRam(kRAM_Fire_AnimationPhase) == 0x06) {
                WriteRam(kRAM_Fire_AnimationPhase, 0x07);
                WriteRam(kRAM_Fire_Active, 0x28);
                soundCh1_ = kSound0060_BowserBreathFire;
                SpawnBowserFireFromMouth(ReadRam(kRAM_Fire_LastSlot),
                                         ReadRam(kRAM_Bowser_Slot)); // CODE_0FD399
            } else {
                WriteRam(kRAM_Fire_AnimationPhase, 0x00);
            }
        }
    }

    // CODE_0FD8A7: with no HP left he is on his back -- every entry gets
    // the Y-flip and the three rows swap places.
    if (ReadRam(kRAM_Bowser_CurrentHP) == 0) {
        oam = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
        for (uint32_t entry = 0; entry < 6; ++entry) {
            const uint32_t at = kSpriteOAMBase + oam + entry * 4 + 3;
            bus_.Write8(at, static_cast<uint8_t>(bus_.Read8(at) | 0x80));
        }
        const uint8_t top = static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 0x01) + 0x08);
        bus_.Write8(kSpriteOAMBase + oam + 0x01, top);
        bus_.Write8(kSpriteOAMBase + oam + 0x0D, top);
        const uint8_t middle = static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 0x05) - 0x18);
        bus_.Write8(kSpriteOAMBase + oam + 0x05, middle);
        bus_.Write8(kSpriteOAMBase + oam + 0x11, middle);
        const uint8_t bottom = static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 0x09) + 0x20);
        bus_.Write8(kSpriteOAMBase + oam + 0x09, bottom);
        bus_.Write8(kSpriteOAMBase + oam + 0x15, bottom);
    }
    DrawCrumblingBridgeSegments(slot); // CODE_0FD0BB
}

// CODE_0FD6D0: the two stars that circle his head after a fireball
// lands. $34 frames, one table step every four.
void Game::DrawBowserWoozyStars() {
    const uint8_t frame = static_cast<uint8_t>(ReadRam(kRAM_Bowser_WoozyFrame) + 1);
    WriteRam(kRAM_Bowser_WoozyFrame, frame);
    if (frame >= 0x34) {
        WriteRam(kRAM_Bowser_FeelingWoozyFlag, 0x00); // CODE_0FD738
        return;
    }
    const uint8_t x = static_cast<uint8_t>(frame >> 2);
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01);
    const uint8_t screenY = SlotRead(kTblScreenY, 0x01);
    const uint32_t first = kOAMBuffer + 0x3E * 4;
    const uint32_t second = kOAMBuffer + 0x3F * 4;
    bus_.Write8(first + 0, static_cast<uint8_t>(kWoozyXA[x] + screenX + 0x18));
    bus_.Write8(second + 0, static_cast<uint8_t>(kWoozyXB[x] + screenX + 0x18));
    // A zero in the Y tables means "this star is not on screen".
    bus_.Write8(first + 1,
                kWoozyYA[x] == 0 ? 0xF0 : static_cast<uint8_t>(kWoozyYA[x] + screenY + 0x10));
    bus_.Write8(second + 1,
                kWoozyYB[x] == 0 ? 0xF0 : static_cast<uint8_t>(kWoozyYB[x] + 0x10 + screenY));
    bus_.Write8(first + 2, kWoozyTileA[x]);
    bus_.Write8(second + 2, kWoozyTileB[x]);
    bus_.Write8(first + 3, kWoozyPropA[x]);
    bus_.Write8(second + 3, kWoozyPropB[x]);
}

// ---------------------------------------------------------------------------
// CODE_0FD0BB: the planks falling into the
// lava. They are drawn into OAM entries $00-$1F, which is why the first
// thing this does, once any segment has broken, is move Bowser's own
// entries down there and park his originals off screen.
// ---------------------------------------------------------------------------

void Game::DrawCrumblingBridgeSegments(uint8_t slot) {
    if (ReadRam(kRAM_Bowser_BrokenBridgeSegments) != 0) {
        // CODE_0FD0C7: $20 raw bytes, not entries -- the loop walks both
        // buffers a byte at a time and uses Y & 3 to spot the Y byte.
        uint8_t source = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot));
        for (uint32_t x = 0; x < 0x20; ++x) {
            const uint8_t value = bus_.Read8(kSpriteOAMBase + source);
            bus_.Write8(kOAMBuffer + x, value);
            if ((source & 0x03) == 0x01 && value >= 0xF0) {
                // An off-screen entry must not stay 16x16.
                bus_.Write8(kOAMBuffer + x, 0xF0);
                bus_.Write8(kSpriteOAMSizeBase + source, 0x00);
            }
            bus_.Write8(kOAMTileSizeBuffer + x, bus_.Read8(kSpriteOAMSizeBase + source));
            bus_.Write8(kSpriteOAMSizeBase + source, 0x00);
            bus_.Write8(kSpriteOAMBase + source, 0xF0);
            source = static_cast<uint8_t>(source + 1);
        }
    }
    // CODE_0FD0FB: every live segment, $20 OAM bytes apart.
    uint8_t oamOffset = 0x00; // $E7
    WriteRam(0x00E7, oamOffset);
    for (uint8_t segment = 0; segment < 0x0D; ++segment) {
        if (SlotRead(kRAM_BridgeSpr_SpriteSlotExistsFlag, segment) == 0) {
            continue;
        }
        DrawOneBridgeSegment(segment, oamOffset); // CODE_0FD116
        oamOffset = static_cast<uint8_t>(oamOffset + 0x20);
        WriteRam(0x00E7, oamOffset);
    }
}

// CODE_0FD116: one segment -- four columns of four tiles, whose rows
// come from two consecutive DATA_0FD215 entries, so the plank tilts as
// it falls.
void Game::DrawOneBridgeSegment(uint8_t segment, uint8_t oamOffset) {
    WriteRam(kRAM_LavaSplashSlot, static_cast<uint8_t>((unknownRAM009E_ & 0xFF) + 1));
    const uint8_t frame = SlotRead(kRAM_BridgeSpr_AnimationFrame, segment); // $E6
    const uint8_t rowA = static_cast<uint8_t>(kBridgeRowOffset[frame % 11] + 0xA0);
    const uint8_t rowB = static_cast<uint8_t>(kBridgeRowOffset[(frame + 1) % 11] + 0xA0);
    WriteRam(0x00E6, frame);
    WriteRam(0x00E4, rowA);
    WriteRam(0x00E5, rowB);

    const uint8_t x = SlotRead(kRAM_BridgeSpr_XPosLo, segment);
    uint8_t y = WriteBridgeColumnX(x, oamOffset);
    WriteBridgeColumnX(static_cast<uint8_t>(x + 0x08), y);

    WriteBridgeColumnY(rowA, oamOffset);
    WriteBridgeColumnY(rowB, static_cast<uint8_t>(oamOffset + 0x10));

    // Three bytes on from the X byte is the *property*
    // byte, so these two calls write $22/$23 over eight entries'
    // properties -- the palette the lava half of the plank uses.
    const uint8_t lavaProperty = (frame < 0x04) ? 0x22 : 0x23;
    y = WriteBridgeColumnX(lavaProperty, static_cast<uint8_t>(oamOffset + 0x03));
    WriteBridgeColumnX(lavaProperty, y);

    // Eight tiles, one row of DATA_0FD1CD per *animation
    // frame* (X is reloaded from $E6 here, not from the segment index).
    y = oamOffset;
    uint8_t index = static_cast<uint8_t>(frame * 8);
    for (uint8_t count = 0; count < 8; ++count, ++index) {
        bus_.Write8(kSpriteOAMBase + y + 2, kBridgeTiles[index % 72]);
        y = static_cast<uint8_t>(y + 4);
    }
    WriteRam(0x00E8, 0x00); // the `DEC $E8` count

    // CODE_0FD1A5's caller, then the frame timer, and the segment vanishing once its
    // animation reaches 9.
    const uint8_t timer =
        static_cast<uint8_t>(SlotRead(kRAM_BridgeSpr_AnimationFrameTimer, segment) - 1);
    SlotWrite(kRAM_BridgeSpr_AnimationFrameTimer, segment, timer);
    if (timer != 0) {
        return;
    }
    SlotWrite(kRAM_BridgeSpr_AnimationFrameTimer, segment, 0x03);
    const uint8_t next = static_cast<uint8_t>(SlotRead(kRAM_BridgeSpr_AnimationFrame, segment) + 1);
    SlotWrite(kRAM_BridgeSpr_AnimationFrame, segment, next);
    if ((next & 0x0F) == 0x09) {
        SlotWrite(kRAM_BridgeSpr_SpriteSlotExistsFlag, segment, 0x00);
    }
}

// CODE_0FD1BB: one value into four entries at the same byte offset,
// then $10 bytes on.
uint8_t Game::WriteBridgeColumnX(uint8_t value, uint8_t y) {
    for (uint32_t entry = 0; entry < 4; ++entry) {
        bus_.Write8(kSpriteOAMBase + y + entry * 4, value);
    }
    return static_cast<uint8_t>(y + 0x10);
}

// CODE_0FD1A5: four Y values 8 apart down one column.
void Game::WriteBridgeColumnY(uint8_t value, uint8_t y) {
    for (uint32_t entry = 0; entry < 4; ++entry) {
        bus_.Write8(kSpriteOAMBase + y + entry * 4 + 1, value);
        value = static_cast<uint8_t>(value + 0x08);
    }
}

// ---------------------------------------------------------------------------
// CODE_0FE26D, which the main loop calls
// every frame: if Bowser (or whatever the bridge dropped) has fallen
// past the lava line, start a splash; then, always, hand over to the
// palette animation engine.
// ---------------------------------------------------------------------------

void Game::CheckIfBowserTouchedLava() {
    bool startSplash = false;
    bool drawSplash = false;
    if (ReadRam(kRAM_Bowser_UnknownRAM) != 0x01 && currentWorld_ != 0x08 &&
        unknownRAM00BA_ == 0x03) {
        if (ReadRam(kRAM_LavaSplashWidth) != 0) {
            drawSplash = true; // CODE_0FE2E6: one already running
        } else if (ReadRam(kRAM_LavaSplashSlot) != 0) {
            // CODE_0FE28F: Bowser himself first.
            int8_t found = -1;
            for (int8_t x = 8; x >= 0; --x) {
                if (SlotRead(kRAM_NorSpr_SpriteID, static_cast<uint8_t>(x)) != kSpriteID_Bowser) {
                    continue;
                }
                // CODE_0FE29A: above the lava line, nothing happens at
                // all -- not even the fall-through to the other check.
                if (SlotRead(kRAM_NorSpr_YPosLo, static_cast<uint8_t>(x)) < 0xB8) {
                    HandlePaletteAnimations(); // CODE_0FE2E9
                    return;
                }
                if ((SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, static_cast<uint8_t>(x)) & 0x80) != 0) {
                    continue; // CODE_0FE295
                }
                found = x;
                break;
            }
            if (found >= 0) {
                const uint8_t slot = static_cast<uint8_t>(found);
                bool carry = false;
                const uint8_t low =
                    AddWithCarry(SlotRead(kRAM_NorSpr_XPosLo, slot), 0x10, carry);
                WriteRam(kRAM_LavaSplashXLo, low);
                WriteRam(static_cast<uint16_t>(kRAM_LavaSplashXLo + 1),
                         AddWithCarry(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry));
                WriteRam(kRAM_LavaSplashWidth, 0x08);
                startSplash = true;
            } else {
                // CODE_0FE2BD: otherwise whatever $02FC named.
                const uint8_t slot = static_cast<uint8_t>(ReadRam(kRAM_LavaSplashSlot) - 1);
                if (SlotRead(kRAM_NorSpr_YPosLo, slot) < 0xB8) {
                    HandlePaletteAnimations();
                    return;
                }
                bool carry = false;
                const uint8_t low = AddWithCarry(SlotRead(kRAM_NorSpr_XPosLo, slot), 0x04, carry);
                WriteRam(kRAM_LavaSplashXLo, low);
                WriteRam(static_cast<uint16_t>(kRAM_LavaSplashXLo + 1),
                         AddWithCarry(SlotRead(kRAM_NorSpr_XPosHi, slot), 0x00, carry));
                WriteRam(kRAM_LavaSplashWidth, 0x04);
                startSplash = true;
            }
        }
    }
    if (startSplash) {
        soundCh1_ = kSound0060_BlarggRoar;
        soundCh3_ = kSound0063_LemmyWendyLandInLava;
        drawSplash = true;
    }
    if (drawSplash) {
        DrawLavaSplash(); // CODE_0FE2ED
    }
    HandlePaletteAnimations(); // CODE_0FE2E9
}

// CODE_0FE2ED: the splash itself, $18 frames long, into OAM entries
// $08 up. Four or eight tiles depending on what fell in.
void Game::DrawLavaSplash() {
    uint8_t remaining = ReadRam(kRAM_LavaSplashWidth); // $E4
    scratch00E4_ = remaining;
    const uint8_t frame = static_cast<uint8_t>(ReadRam(kRAM_LavaSplashFrame) + 1);
    WriteRam(kRAM_LavaSplashFrame, frame);
    const uint8_t step = static_cast<uint8_t>(frame >> 2); // $DD
    if (step >= 0x06) {
        // CODE_0FE358
        WriteRam(kRAM_LavaSplashSlot, 0x00);
        WriteRam(kRAM_LavaSplashWidth, 0x00);
        return;
    }
    WriteRam(0x00DD, step);
    WriteRam(0x00E9, 0x00);
    const uint16_t centre = static_cast<uint16_t>(ReadRam(kRAM_LavaSplashXLo) |
                                                 (ReadRam(static_cast<uint16_t>(kRAM_LavaSplashXLo + 1)) << 8));
    uint8_t index = static_cast<uint8_t>(step * 8);
    uint8_t y = 0x20; // OAM entry 8
    for (; remaining != 0; --remaining, ++index) {
        // The X table alternates negative and positive offsets, and the
        // sign extension is done by hand: an even index gets $FF in the
        // high byte, an odd one $00.
        const uint16_t offset =
            static_cast<uint16_t>(kLavaSplashX[index] | ((index & 1) ? 0x0000 : 0xFF00));
        const uint16_t screen = static_cast<uint16_t>(offset + centre - scratch0042_);
        WriteRam(0x00E7, static_cast<uint8_t>(screen & 0xFF));
        WriteRam(0x00E8, static_cast<uint8_t>(screen >> 8));
        bus_.Write8(kOAMBuffer + y, static_cast<uint8_t>(screen & 0xFF));
        // (The original tests the result's high byte here and then loads
        // 0 either way, so the size byte is always 0.)
        bus_.Write8(kOAMTileSizeBuffer + y, 0x00);
        bus_.Write8(kOAMBuffer + y + 1, static_cast<uint8_t>(kLavaSplashY[index] + 0xD8));
        bus_.Write8(kOAMBuffer + y + 2, kLavaSplashTile[step % 6]);
        bus_.Write8(kOAMBuffer + y + 3, kLavaSplashProperty[remaining % 9]);
        y = static_cast<uint8_t>(y + 4);
        scratch00E4_ = static_cast<uint8_t>(remaining - 1); // `DEC $E4`
    }
}

} // namespace Games::SMBLL
