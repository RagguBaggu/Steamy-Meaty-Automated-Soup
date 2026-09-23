// SMB1_GenericSpriteGraphicsRt ($03EEEF) and CODE_03EF1E: the sprite
// draw engine. Every normal sprite's tiles, palette, flips and priority
// come out of here, and the four sprites with their own drawing code
// (the Podoboo, the Bullet Bill and its launcher, Bowser, Peach/Toad)
// are branched off before it starts.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.
//
// Two indices drive the whole routine and are easy to confuse:
// DATA_03EE8E and DATA_03EEA9 are indexed by the *effective sprite ID*
// ($EF), while $EC is a second index derived from the status flags that
// picks between the walking, flattened and shell frames. Each sprite
// gets six OAM entries, at `SMB1_OAMBuffer[$40] + the slot's byte offset
// from RAM_SMB1_Level_SpriteOAMIndexTable+1` -- that $40 is an entry
// index, so it is 0x100 bytes into the buffer.

#include "Games/SMB1/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// The sprite drawing base: OAM entry $40, i.e. byte 0x100.
constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;

constexpr uint16_t kRAM_NorSpr_OAMProperty = 0x0257;   // $0257,x
constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;        // $47,x
constexpr uint16_t kRAM_NorSpr_PodobooFrame = 0x0E1B;  // $0E1B,x
// $0F40,x: how long this shell has been spinning. CODE_03DF00 zeroes it
// the frame the shell is kicked, which is also where the status flags
// gain bit 7.
constexpr uint16_t kRAM_NorSpr_ShellSpinFrame = 0x0F40;
// $0F49: set by the shell-spin overlay so CODE_03F1FA leaves its tiles
// alone. $0F4A is Peach and Toad's wobble phase, $0F4F,x the Bullet
// Bill's animation counter and $0EA2,x the launcher's firing counter.
constexpr uint16_t kRAM_ShellSpinOverlayFlag = 0x0F49;
constexpr uint16_t kRAM_PeachToadWobblePhase = 0x0F4A;
constexpr uint16_t kRAM_NorSpr_BulletBillFrame = 0x0F4F;
constexpr uint16_t kRAM_NorSpr_LauncherFireCounter = 0x0EA2;

// DATA_05EA39 ($05E9E8 -- bank $05's -$51 shift region, verified
// byte-exact against rom/): the spinning shell's four tiles per frame,
// four frames each for a Koopa shell, a Buzzy Beetle shell and a shell
// the player is carrying.
constexpr uint8_t kShellSpinTiles[64] = {
    0x6E, 0x6E, 0x6F, 0x6F, 0xC2, 0xC4, 0xC3, 0xC5, 0xC0, 0xC0, 0xC1, 0xC1, 0xC4, 0xC2, 0xC5, 0xC3,
    0xF5, 0xF5, 0xF4, 0xF4, 0x80, 0x82, 0x81, 0x83, 0x68, 0x68, 0x90, 0x90, 0x82, 0x80, 0x83, 0x81,
    0x6F, 0x6F, 0x6E, 0x6E, 0xC3, 0xC5, 0xC2, 0xC4, 0xC1, 0xC1, 0xC0, 0xC0, 0xC5, 0xC3, 0xC4, 0xC2,
    0xF4, 0xF4, 0xF5, 0xF5, 0x81, 0x83, 0x80, 0x82, 0x90, 0x90, 0x68, 0x68, 0x83, 0x81, 0x82, 0x80,
};

// DATA_05EA79 ($05EA28, verified byte-exact against rom/): which of the
// four tiles of each spin frame are drawn mirrored. Indexed by the frame
// alone, so the Buzzy and carried-shell tile rows share these.
constexpr uint8_t kShellSpinProperties[16] = {
    0x00, 0x40, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x40, 0x00, 0x40, 0x40, 0x40, 0x40, 0x40,
};

// DATA_05E98B ($05E93A, verified byte-exact against rom/): the vertical
// bob SMAS gives Peach and Toad, a 32-frame cycle whose second half is
// flat.
constexpr uint8_t kPeachToadWobble[32] = {
    0x00, 0xFC, 0xF9, 0xF7, 0xF5, 0xF4, 0xF3, 0xF2, 0xF2, 0xF2, 0xF3, 0xF4, 0xF5, 0xF7, 0xF9, 0xFC,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// DATA_05CB38 ($05CB38 -- this part of bank $05 is unshifted, verified
// byte-exact against rom/): the Bullet Bill's and its launcher's ten
// animation tiles.
// The index is `($0F4F,x >> 2) & $0F`, so frames 10-15 would read on into
// the drawing routine's own first six bytes (`PHB / PHK / PLB / PHY /
// LDA $0B46,x`); the counter resets at $24, so they are never reached,
// but the table carries them rather than wrapping.
constexpr uint8_t kBulletBillTiles[16] = {
    0x0E, 0x0E, 0x0E, 0x66, 0x66, 0x64, 0x64, 0x64, 0x66, 0x66,
    0x8B, 0x4B, 0xAB, 0x5A, 0xBD, 0x46,
};

// DATA_03ED8C ($03ED8C, 258 bytes, verified byte-exact against rom/):
// every enemy's tiles, three left/right pairs per frame. DATA_03EE8E
// indexes into it.
constexpr uint8_t kSpriteTiles[258] = {
    0xFC, 0xFC, 0xAA, 0xAB, 0xAC, 0xAD, 0xFC, 0xFC, 0xAE, 0xAF, 0xB0, 0xB1, 0xFC, 0xA5, 0xA6, 0xA7,
    0xA8, 0xA9, 0xFC, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0x69, 0xA5, 0x6A, 0xA7, 0xA8, 0xA9, 0x6B, 0xA0,
    0x6C, 0xA2, 0xA3, 0xA4, 0xFC, 0xFC, 0x96, 0x97, 0x98, 0x99, 0xFC, 0xFC, 0x9A, 0x9B, 0x9C, 0x9D,
    0xFC, 0xFC, 0x8F, 0x8E, 0x8E, 0x8F, 0xFC, 0xFC, 0x95, 0x94, 0x94, 0x95, 0xFC, 0xFC, 0xDC, 0xDC,
    0xDF, 0xDF, 0xDC, 0xDC, 0xDD, 0xDD, 0xDE, 0xDE, 0xFC, 0xFC, 0xB2, 0xB3, 0xB4, 0xB5, 0xFC, 0xFC,
    0xB6, 0xB3, 0xB7, 0xB5, 0xFC, 0xFC, 0xC6, 0xC7, 0xC8, 0xC9, 0xFC, 0xFC, 0x6E, 0x6E, 0x6F, 0x6F,
    0xFC, 0xFC, 0x6D, 0x6D, 0x6F, 0x6F, 0xFC, 0xFC, 0x6F, 0x6F, 0x6E, 0x6E, 0xFC, 0xFC, 0x6F, 0x6F,
    0x6D, 0x6D, 0xFC, 0xFC, 0xF4, 0xF4, 0xF5, 0xF5, 0xFC, 0xFC, 0xF4, 0xF4, 0xF5, 0xF5, 0xFC, 0xFC,
    0xF5, 0xF5, 0xF4, 0xF4, 0xFC, 0xFC, 0xF5, 0xF5, 0xF4, 0xF4, 0xFC, 0xFC, 0xFC, 0xFC, 0xEF, 0xEF,
    0xB9, 0xB8, 0xBB, 0xBA, 0xBC, 0xBC, 0xFC, 0xFC, 0xBD, 0xBD, 0xBC, 0xBC, 0x7A, 0x7B, 0xDA, 0xDB,
    0xD8, 0x9E, 0xCD, 0xCD, 0xCE, 0xCE, 0xCF, 0xCF, 0x7D, 0x7C, 0xD1, 0x8C, 0xD3, 0xD2, 0x7D, 0x7C,
    0x89, 0x88, 0x8B, 0x8A, 0xD5, 0xD4, 0xE3, 0xE2, 0xD3, 0xD2, 0xD5, 0xD4, 0xE3, 0xE2, 0x8B, 0x8A,
    0xE5, 0xE5, 0xE6, 0xE6, 0xEB, 0xEB, 0xEC, 0xEC, 0xED, 0xED, 0xEB, 0xEB, 0xFC, 0xFC, 0xD0, 0xD0,
    0xD7, 0xD7, 0xBF, 0xBE, 0xC1, 0xC0, 0xC2, 0xFC, 0xC4, 0xC3, 0xC6, 0xC5, 0xC8, 0xC7, 0xBF, 0xBE,
    0xCA, 0xC9, 0xC2, 0xFC, 0xC4, 0xC3, 0xC6, 0xC5, 0xCC, 0xCB, 0xFC, 0xFC, 0x64, 0x65, 0x74, 0x75,
    0xF2, 0xF2, 0xF3, 0xF3, 0xF2, 0xF2, 0xF1, 0xF1, 0xF1, 0xF1, 0xFC, 0xFC, 0xF0, 0xF0, 0xFC, 0xFC,
    0xFC, 0xFC,
};

// DATA_03EE8E onwards ($03EE8E, 97 contiguous bytes, verified
// byte-exact against rom/). The original indexes DATA_03EE8E and
// DATA_03EEA9 with the whole sprite ID, and the scenery sprites (IDs
// $1B and up) read straight past the end of each into the tables that
// follow, so the block is transcribed as one run rather than as six
// separate tables: DATA_03EE8E at 0, DATA_03EEA9 at 27, DATA_03EEC4 at
// 54, DATA_03EEC6 at 56, DATA_03EECB at 61 and DATA_03EEDD at 79.
constexpr uint8_t kSpriteGraphicsTables[97] = {
    0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0xA8, 0x54, 0x3C, 0xEA, 0x18, 0x48, 0x48, 0xCC, 0xC0, 0x18, 0x18,
    0x18, 0x90, 0x24, 0xFF, 0x48, 0x9C, 0xD2, 0xD8, 0xF0, 0xF6, 0xFC, 0x0A, 0x0C, 0x0A, 0x0C, 0x0A,
    0x0A, 0x02, 0x08, 0x0A, 0x08, 0x0A, 0x0C, 0x08, 0x2A, 0x0A, 0x0C, 0x0A, 0x0A, 0x0C, 0xFF, 0x0C,
    0x0C, 0x00, 0x00, 0x2C, 0x2C, 0x2C, 0x08, 0x18, 0x18, 0x19, 0x1A, 0x19, 0x18, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0xFC,
    0xFC, 0xD0, 0xD0, 0xD7, 0xD7, 0xFC, 0xFC, 0x7E, 0x7E, 0x7F, 0x7F, 0xFC, 0xFC, 0xE0, 0xE0, 0xE1,
    0xE1,
};
constexpr int kTileOffsetTable = 0;    // DATA_03EE8E
constexpr int kPropertyTable = 27;     // DATA_03EEA9
constexpr int kAnimationMaskTable = 54;// DATA_03EEC4
constexpr int kSpringboardTable = 56;  // DATA_03EEC6
constexpr int kPodobooFrameTable = 61; // DATA_03EECB
constexpr int kPodobooTileTable = 79;  // DATA_03EEDD

// The table is read with an 8-bit index, so nothing can reach past it.
inline uint8_t TableByte(int base, uint8_t index) {
    const int at = base + index;
    return at < 97 ? kSpriteGraphicsTables[at] : 0x00;
}

} // namespace

// ---------------------------------------------------------------------------
// SMB1_GenericSpriteGraphicsRt ($03EEEF): the four sprites that never
// reach CODE_03EF1E, then the engine proper.
// ---------------------------------------------------------------------------

void Game::DrawGenericSprite(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_Podoboo) {
        DrawPodobooSprite(slot);  // CODE_05EA89
        return;
    }
    if (id == kSpriteID_BulletBill || id == kSpriteID_BulletBillLauncher) {
        if (SlotRead(kRAM_NorSpr_YPosHi, slot) == 0x02) {
            EraseSprite(slot);
        }
        DrawBulletBillSprite(slot);  // CODE_05CB42
        return;
    }
    DrawSpriteFromID(slot);
}

// ---------------------------------------------------------------------------
// CODE_03EF1E: the tail SMB1_GenericSpriteGraphicsRt falls into, and the
// entry point the level preview uses directly -- the preview never draws
// a Podoboo or a Bullet Bill, so it skips the three cases above.
// ---------------------------------------------------------------------------

void Game::DrawSpriteFromID(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_Bowser) {
        DrawBowser(slot); // SMB1_BowserGFXRt
        return;
    }
    if (id == kSpriteID_PeachAndToad) {
        // CODE_03EF27: world 8 has its own drawing routine for the pair.
        if (currentWorld_ == 0x07) {
            DrawPeachInFinalCastle(); // CODE_04DCBB
        } else {
            DrawToadAndRelatedSprites(); // SMB1_DrawToadAndRelatedSprites
        }
        return;
    }
    DrawSpriteTiles(slot);
}

// ---------------------------------------------------------------------------
// CODE_03EF3C: pick the tiles, the palette and the flips, write the six
// OAM entries, then hide the ones that fell off the screen.
// ---------------------------------------------------------------------------

void Game::DrawSpriteTiles(uint8_t slot) {
    uint8_t yPos = SlotRead(kRAM_NorSpr_YPosLo, slot);       // $02
    const uint8_t xPos = ReadRam(kTblScreenXLo + 1);         // $05
    const uint32_t oam = static_cast<uint32_t>(
        ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot)));  // $EB
    uint8_t flipOrPriority = 0;                              // $F0
    uint8_t facing = SlotRead(kRAM_NorSpr_Facing, slot);     // $03
    uint8_t property = SlotRead(kRAM_NorSpr_OAMProperty, slot);  // $04
    const uint8_t rawID = SlotRead(kRAM_NorSpr_SpriteID, slot);

    if (rawID == kSpriteID_PiranhaPlant && !IsNegative(SlotRead(kRAM_NorSpr_XSpeed, slot)) &&
        timers0788_[kTimerNorSpr0792 + slot] != 0) {
        return;  // hidden inside its pipe
    }

    // CODE_03EF68: $ED keeps the raw status, $EC the frame index.
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    uint8_t frame = static_cast<uint8_t>(status & 0x1F);     // $EC
    uint8_t effectiveID = rawID;                             // $EF
    if (rawID == kSpriteID_PeachAndToad) {
        frame = 0x00;
        facing = 0x01;
        effectiveID = kSpriteID_BowserFireGenerator;
    }
    uint8_t statusForFlips = status;                         // the $ED the tail reads
    if (effectiveID == kSpriteID_BulletBillLauncher) {
        // CODE_03EF7D: a launcher borrows the Bullet Bill's tiles.
        --yPos;
        property = timers0788_[kTimerNorSpr0792 + slot] != 0 ? 0x10 : 0x20;
        frame = 0x00;
        statusForFlips = 0x00;
        effectiveID = kSpriteID_BulletBill;
    }
    if (effectiveID == kSpriteID_RedSpringboard) {
        // CODE_03EF94
        frame = 0x03;
        effectiveID = TableByte(kSpringboardTable, ReadRam(0x070E));
    }
    if (effectiveID == kSpriteID_Podoboo && !IsNegative(SlotRead(kRAM_NorSpr_YSpeed, slot))) {
        ++flipOrPriority;  // CODE_03EFB0's predecessor
    }
    const uint8_t cutscene = ReadRam(0x036A);
    if (cutscene != 0) {
        // The end-of-game cutscene draws everything as one of two
        // stand-in sprites.
        effectiveID = cutscene == 0x01 ? 0x16 : 0x17;
    }

    // CODE_03EFBE: a Goomba's two-frame waddle, and its squashed frame.
    if (effectiveID == kSpriteID_Goomba) {
        if (status >= 0x02) {
            frame = 0x04;
        }
        if ((status & 0x20) == 0 && freezeSpritesTimer_ == 0 && (frameCounter_ & 0x08) == 0) {
            facing ^= 0x03;
        }
    }

    // CODE_03EFE1: the palette/priority byte.
    uint8_t attribute = TableByte(kPropertyTable, effectiveID);
    if (effectiveID == 0x14) {
        attribute = 0x3C;
    } else {
        attribute ^= property;
    }
    property = attribute;
    if (effectiveID == 0x15 && currentWorld_ == 0x07) {
        property = static_cast<uint8_t>((property & 0xF0) | 0x04);
    }

    // CODE_03F003: where in DATA_03ED8C this sprite's tiles start.
    uint8_t tileIndex = TableByte(kTileOffsetTable, effectiveID);
    if (ReadRam(0x0E85) != 0) {
        tileIndex = static_cast<uint8_t>(tileIndex + 0x06);
    }

    if (cutscene != 0) {
        // CODE_03F015's cutscene arm: Peach waving, and Toad's bow.
        const uint8_t wave = ReadRam(0x0363);
        if (cutscene == 0x01) {
            if (IsNegative(wave)) {
                tileIndex = 0xDE;
            }
        } else if ((wave & 0x01) != 0) {
            tileIndex = 0xE4;
        }
        if ((statusForFlips & 0x20) != 0) {
            if (cutscene != 0x01) {
                yPos = static_cast<uint8_t>(yPos - 0x10);
            }
            flipOrPriority = tileIndex;
        }
        EmitSpriteOAM(slot, tileIndex, frame, effectiveID, statusForFlips, flipOrPriority, facing,
                      property, yPos, xPos, oam);
        return;
    }

    // CODE_03F04A: the per-sprite frame substitutions.
    bool skipAnimationStep = false;
    if (tileIndex == 0x24) {
        if (frame == 0x05) {
            tileIndex = 0x30;
            facing = 0x02;
            frame = 0x05;
        }
    } else if (tileIndex == 0x90) {
        // CODE_03F05E: Lakitu ducks behind his cloud while throwing.
        if ((statusForFlips & 0x20) == 0 && ReadRam(0x079B) < 0x10) {
            tileIndex = 0x96;
        }
        skipAnimationStep = true;
    } else {
        // CODE_03F074
        if (effectiveID < kSpriteID_StationaryGreenKoopa && frame >= 0x02) {
            tileIndex = 0x5A;
            if (effectiveID == kSpriteID_BuzzyBeetle) {
                tileIndex = 0x7E;
                ++yPos;
            }
        }
        if (frame == 0x04) {
            tileIndex = 0x72;
            ++yPos;
            if (effectiveID != kSpriteID_BuzzyBeetle) {
                tileIndex = 0x66;
                ++yPos;
            }
            if (effectiveID == kSpriteID_Goomba) {
                tileIndex = 0x54;
                if ((statusForFlips & 0x20) == 0) {
                    tileIndex = 0x8A;
                    --yPos;
                }
            }
        }
    }

    // CODE_03F0AE: should the walk cycle advance this frame? Three
    // labels meet here, so they are kept as three explicit outcomes:
    // CODE_03F0DD (run the per-ID checks), CODE_03F10C (advance unless
    // the sprite is frozen) and CODE_03F11A (leave the frame alone).
    bool runIDChecks = false;
    bool reachedF10C = false;
    if (skipAnimationStep) {
        // Lakitu jumps straight to CODE_03F11A.
    } else if (effectiveID == kSpriteID_HammerBro) {
        if (statusForFlips == 0x00) {
            runIDChecks = true;
        } else if ((statusForFlips & 0x08) != 0) {
            tileIndex = 0xB4;
            runIDChecks = true;
        }
    } else if (tileIndex == 0x48) {
        runIDChecks = true;
    } else if (timers0788_[kTimerNorSpr07A2 + slot] >= 0x05) {
        // CODE_03F11A
    } else if (tileIndex != 0x3C) {
        runIDChecks = true;
    } else if (timers0788_[kTimerNorSpr07A2 + slot] != 0x01) {
        // A Blooper drifting down sits three pixels lower.
        yPos = static_cast<uint8_t>(yPos + 3);
        reachedF10C = true;
    }

    if (runIDChecks) {
        // CODE_03F0DD: the sprites with only one frame.
        if (effectiveID != kSpriteID_Goomba && effectiveID != kSpriteID_BulletBill &&
            effectiveID != kSpriteID_Podoboo && effectiveID < kSpriteID_RemoveGenerators) {
            if (effectiveID == kSpriteID_BowserFireGenerator) {
                // ID $15 is what Peach and Toad are drawn as, and it is
                // never animated: `CMP #$07 / BCS CODE_03F11A` keeps
                // Peach's own tiles in world 8, and below that the tiles
                // become Toad's ($A2, frame 3). Either way it skips
                // CODE_03F105, so DATA_03EEC4's second byte is never used.
                if (currentWorld_ < 0x07) {
                    tileIndex = 0xA2;
                    frame = 0x03;
                }
            } else if ((frameCounter_ & TableByte(kAnimationMaskTable, 0)) == 0) {
                reachedF10C = true;
            }
        }
    }

    if (reachedF10C) {
        // CODE_03F10C
        if ((statusForFlips & 0xA0) == 0 && freezeSpritesTimer_ == 0) {
            tileIndex = static_cast<uint8_t>(tileIndex + 0x06);
        }
    }

    // CODE_03F11A: a dead sprite is drawn upside down.
    if ((statusForFlips & 0x20) != 0 && effectiveID >= kSpriteID_StationaryGreenKoopa) {
        flipOrPriority = 0x01;
        frame = 0x00;
    }

    EmitSpriteOAM(slot, tileIndex, frame, effectiveID, statusForFlips, flipOrPriority, facing,
                  property, yPos, xPos, oam);
}

// ---------------------------------------------------------------------------
// CODE_03F12D onwards: the six OAM entries themselves, the per-sprite
// flip fix-ups, and hiding the tiles that have gone off screen.
// ---------------------------------------------------------------------------

void Game::EmitSpriteOAM(uint8_t slot, uint8_t tileIndex, uint8_t frame, uint8_t effectiveID,
                         uint8_t statusForFlips, uint8_t flipOrPriority, uint8_t facing,
                         uint8_t property, uint8_t yPos, uint8_t xPos, uint32_t oam) {
    // CODE_05E8CA draws a spinning shell itself; the carry it returns is
    // what skips the three tile pairs below and CODE_05E9AB after them.
    if (!DrawSpinningShellOverlay(slot, property, oam)) {
        scratch02_ = yPos;
        scratch03_ = facing;
        scratch04_ = property;
        scratch05_ = xPos;
        uint8_t& writeY = scratch02_;
        uint32_t entry = oam;
        uint8_t index = tileIndex;
        for (int pair = 0; pair < 3; ++pair) {
            // CODE_03F2F7 -> CODE_03FF96: one left/right tile pair.
            // An 8-bit X, so the pair can reach byte 256 of the table.
            const uint8_t left = kSpriteTiles[index];
            const uint8_t right = kSpriteTiles[index + 1];
            scratch00_ = left;
            scratch01_ = right;
            if (writeY == 0xF9) {
                writeY = 0xF0;
            }
            const bool flipped = (facing & 0x02) != 0;
            bus_.Write8(kSpriteOAMBase + entry + 2, flipped ? right : left);
            bus_.Write8(kSpriteOAMBase + entry + 4 + 2, flipped ? left : right);
            const uint8_t prop = static_cast<uint8_t>((flipped ? 0x40 : 0x00) | property);
            bus_.Write8(kSpriteOAMBase + entry + 3, prop);
            bus_.Write8(kSpriteOAMBase + entry + 4 + 3, prop);
            bus_.Write8(kSpriteOAMBase + entry + 1, writeY);
            bus_.Write8(kSpriteOAMBase + entry + 4 + 1, writeY);
            bus_.Write8(kSpriteOAMBase + entry, xPos);
            bus_.Write8(kSpriteOAMBase + entry + 4, static_cast<uint8_t>(xPos + 0x08));
            writeY = static_cast<uint8_t>(writeY + 0x08);
            entry += 8;
            index = static_cast<uint8_t>(index + 2);
        }
        DrawPeachAndToadWobble(slot, oam);  // CODE_05E9AB
    }

    // CODE_03F142: the Podoboo's flame runs on its own 18-frame cycle.
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_Podoboo) {
        uint8_t podobooFrame =
            static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kRAM_NorSpr_PodobooFrame + slot)) + 1);
        if (podobooFrame >= 0x12) {
            podobooFrame = 0x00;
        }
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_PodobooFrame + slot), podobooFrame);
        const uint8_t base = TableByte(kPodobooFrameTable, podobooFrame);
        for (uint32_t i = 0; i < 6; ++i) {
            bus_.Write8(kSpriteOAMBase + oam + i * 4 + 2,
                        TableByte(kPodobooTileTable, static_cast<uint8_t>(base + i)));
        }
        // `LDX $9E` and on into CODE_03F188 -- no RTS, so the flip, the
        // mirror and the size bits all follow. (Unreached in retail: the
        // Podoboo draws through CODE_05EA89, and the preview has none.)
    }

    if (effectiveID == kSpriteID_BulletBill) {
        FinishSpriteOAM(slot, effectiveID, oam);
        return;
    }
    if (flipOrPriority != 0) {
        // CODE_03F191: an upside-down sprite swaps its top and bottom
        // tile rows and gets vertical flip.
        const uint8_t prop =
            static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 3) | 0x80);
        for (uint32_t i = 0; i < 6; ++i) {
            bus_.Write8(kSpriteOAMBase + oam + i * 4 + 3, prop);
        }
        uint32_t swapEntry = oam;
        if (effectiveID != kSpriteID_HammerBro && effectiveID != kSpriteID_Lakitu &&
            effectiveID < kSpriteID_BowserFireGenerator) {
            swapEntry += 8;
        }
        const uint8_t keepLeft = bus_.Read8(kSpriteOAMBase + swapEntry + 2);
        const uint8_t keepRight = bus_.Read8(kSpriteOAMBase + swapEntry + 4 + 2);
        bus_.Write8(kSpriteOAMBase + swapEntry + 2, bus_.Read8(kSpriteOAMBase + oam + 16 + 2));
        bus_.Write8(kSpriteOAMBase + swapEntry + 4 + 2,
                    bus_.Read8(kSpriteOAMBase + oam + 20 + 2));
        bus_.Write8(kSpriteOAMBase + oam + 20 + 2, keepRight);
        bus_.Write8(kSpriteOAMBase + oam + 16 + 2, keepLeft);
    }

    // CODE_03F1D2: the horizontal flips the tile table cannot express.
    if (ReadRam(0x036A) != 0 || effectiveID == kSpriteID_HammerBro) {
        FinishSpriteOAM(slot, effectiveID, oam);
        return;
    }
    bool mirrorRows = false;
    if (effectiveID == kSpriteID_Blooper || effectiveID == kSpriteID_PiranhaPlant ||
        effectiveID == kSpriteID_Podoboo) {
        mirrorRows = true;
    } else if (effectiveID == kSpriteID_Spiny) {
        mirrorRows = frame == 0x05;
    } else {
        mirrorRows = frame >= 0x02;
    }
    if (mirrorRows && ReadRam(0x036A) == 0 && ReadRam(kRAM_ShellSpinOverlayFlag) == 0) {
        // CODE_03F1FA: draw the right half as a mirror of the left.
        const uint8_t base = static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 3) & 0xBE);
        bus_.Write8(kSpriteOAMBase + oam + 3, base);
        bus_.Write8(kSpriteOAMBase + oam + 8 + 3, base);
        bus_.Write8(kSpriteOAMBase + oam + 16 + 3, base);
        uint8_t mirrored = static_cast<uint8_t>(base | 0x40);
        if (frame == 0x05) {
            mirrored |= 0x80;
        }
        bus_.Write8(kSpriteOAMBase + oam + 4 + 3, mirrored);
        bus_.Write8(kSpriteOAMBase + oam + 12 + 3, mirrored);
        bus_.Write8(kSpriteOAMBase + oam + 20 + 3, mirrored);
        if (frame == 0x04) {
            // CODE_03F22E: a flattened enemy's bottom row flips too.
            const uint8_t low = static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 8 + 3) | 0x80);
            bus_.Write8(kSpriteOAMBase + oam + 8 + 3, low);
            bus_.Write8(kSpriteOAMBase + oam + 16 + 3, low);
            const uint8_t lowFlipped = static_cast<uint8_t>(low | 0x40);
            bus_.Write8(kSpriteOAMBase + oam + 12 + 3, lowFlipped);
            bus_.Write8(kSpriteOAMBase + oam + 20 + 3, lowFlipped);
        }
    }

    // CODE_03F23A
    if (effectiveID == kSpriteID_Lakitu) {
        if (flipOrPriority == 0) {
            const uint8_t right =
                static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 16 + 3) & 0xBF);
            bus_.Write8(kSpriteOAMBase + oam + 16 + 3, right);
            const uint8_t mirrored =
                static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 20 + 3) | 0x40);
            bus_.Write8(kSpriteOAMBase + oam + 20 + 3, mirrored);
            if (ReadRam(0x079B) < 0x10) {
                bus_.Write8(kSpriteOAMBase + oam + 12 + 3, mirrored);
                bus_.Write8(kSpriteOAMBase + oam + 8 + 3,
                            static_cast<uint8_t>(mirrored & 0xBF));
            }
        } else {
            // CODE_03F265
            bus_.Write8(kSpriteOAMBase + oam + 3,
                        static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 3) & 0xBF));
            bus_.Write8(kSpriteOAMBase + oam + 4 + 3,
                        static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 4 + 3) | 0x40));
        }
    } else if (effectiveID >= kSpriteID_RemoveGenerators) {
        // CODE_03F275: the scenery sprites all share one palette.
        bus_.Write8(kSpriteOAMBase + oam + 8 + 3, 0xAC);
        bus_.Write8(kSpriteOAMBase + oam + 16 + 3, 0xAC);
        bus_.Write8(kSpriteOAMBase + oam + 12 + 3, 0xEC);
        bus_.Write8(kSpriteOAMBase + oam + 20 + 3, 0xEC);
        bus_.Write8(kSpriteOAMBase + oam + 3, 0x2C);
        bus_.Write8(kSpriteOAMBase + oam + 4 + 3, 0x6C);
    }

    FinishSpriteOAM(slot, effectiveID, oam);
}

// CODE_03F295/CODE_03F2AF: the Piranha Plant's palette, the tile-size
// buffer and the offscreen tile hiding.
void Game::FinishSpriteOAM(uint8_t slot, uint8_t effectiveID, uint32_t oam) {
    if (effectiveID == kSpriteID_PiranhaPlant) {
        for (uint32_t i = 4; i < 6; ++i) {
            const uint8_t prop =
                static_cast<uint8_t>((bus_.Read8(kSpriteOAMBase + oam + i * 4 + 3) & 0xF0) | 0x08);
            bus_.Write8(kSpriteOAMBase + oam + i * 4 + 3, prop);
        }
    }

    // CODE_03FEAC: the sprite's absolute X, which CODE_03FEE5 turns into
    // the per-tile 8x8/16x16 size bits.
    const uint16_t absoluteX = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) |
                                                     (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    for (int half = 0; half < 2; ++half) {
        // $0E14 holds the X, $0E12 its camera distance; `STZ $04` first.
        scratch04_ = 0x00;
        const uint16_t columnX = static_cast<uint16_t>(absoluteX + half * 8);
        WriteRam(0x0E14, static_cast<uint8_t>(columnX & 0xFF));
        WriteRam(0x0E15, static_cast<uint8_t>(columnX >> 8));
        const uint16_t distance = static_cast<uint16_t>(columnX - scratch0042_);
        WriteRam(0x0E12, static_cast<uint8_t>(distance & 0xFF));
        WriteRam(0x0E13, static_cast<uint8_t>(distance >> 8));
        const uint8_t size = (distance >> 8) != 0 ? 0x01 : 0x00;
        const uint32_t base = kSpriteOAMSizeBase + oam + half * 4;
        bus_.Write8(base, size);
        bus_.Write8(base + 8, size);
        bus_.Write8(base + 16, size);
    }

    // CODE_03F2C4: the top three bits of the sprite's offscreen mask say
    // which tile rows have left the screen.
    //
    // CODE_03F313 rebuilds the row's OAM index from the slot's own entry
    // in SpriteOAMIndexTable -- it does NOT reuse the Y it was handed.
    // For every sprite whose drawing starts at its table entry the two
    // are the same, but the power-up's drawing starts eight bytes in
    // (CODE_03ED03's `ADC #$08`), so hiding relative to the Y passed in
    // moved all three rows down by one and the bottom row's hide landed
    // on OAM the power-up does not own. That is why a mushroom that fell
    // into a hole went on being composited -- wrapped round to the top
    // of the screen -- until the slot was recycled.
    const uint32_t hideBase = static_cast<uint32_t>(
        ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 +
                                      (slot == 0x0A ? 0x09 : slot))));
    uint8_t offscreen = static_cast<uint8_t>(ReadRam(kTblOffscreenBits + 1) >> 5);
    for (int row = 0; row < 3; ++row) {
        if ((offscreen & 0x01) != 0) {
            const uint32_t rowOam = hideBase + static_cast<uint32_t>((2 - row) * 8);
            bus_.Write8(kSpriteOAMBase + rowOam + 1, 0xF0);
            bus_.Write8(kSpriteOAMBase + rowOam + 4 + 1, 0xF0);
            if (row == 2 && SlotRead(kRAM_NorSpr_SpriteID, slot) != kSpriteID_Podoboo &&
                SlotRead(kRAM_NorSpr_YPosHi, slot) == 0x02) {
                EraseSprite(slot);
            }
        }
        offscreen >>= 1;
    }
}

// ---------------------------------------------------------------------------
// CODE_05EA89 ($05EA89): the Podoboo is one large tile, and it is the
// only sprite whose whole drawing is a single OAM entry.
// ---------------------------------------------------------------------------

void Game::DrawPodobooSprite(uint8_t slot) {
    const uint32_t oam = static_cast<uint32_t>(
        ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot)));
    bus_.Write8(kSpriteOAMBase + oam, ReadRam(static_cast<uint16_t>(kTblScreenXLo + 1)));

    // Off the bottom of the level, or below the last visible scanline,
    // and the tile is parked at Y $F0.
    uint8_t screenY = 0xF0;
    if (SlotRead(kRAM_NorSpr_YPosHi, slot) < 0x02) {
        const uint8_t onScreen = ReadRam(static_cast<uint16_t>(kTblScreenY + 1));
        if (onScreen < 0xE8) {
            screenY = onScreen;
        }
    }
    bus_.Write8(kSpriteOAMBase + oam + 1, screenY);
    // Rising it points up, falling it points down.
    bus_.Write8(kSpriteOAMBase + oam + 3,
                IsNegative(SlotRead(kRAM_NorSpr_YSpeed, slot)) ? 0x29 : 0xA9);
    bus_.Write8(kSpriteOAMBase + oam + 2,
                static_cast<uint8_t>(0x62 + ((podobooAnimationFrameCounter_ & 0x18) >> 2)));

    // CODE_05EAD1: a large tile, plus X's ninth bit.
    const uint16_t spriteX = static_cast<uint16_t>(
        SlotRead(kRAM_NorSpr_XPosLo, slot) | (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    const uint16_t x = static_cast<uint16_t>(spriteX - scratch0042_);
    WriteRam(0x00E4, static_cast<uint8_t>(spriteX & 0xFF));
    WriteRam(0x00E5, static_cast<uint8_t>(spriteX >> 8));
    WriteRam(0x00E6, static_cast<uint8_t>(x & 0xFF));
    WriteRam(0x00E7, static_cast<uint8_t>(x >> 8));
    bus_.Write8(kSpriteOAMSizeBase + oam, (x & 0xFF00) != 0 ? 0x03 : 0x02);
}

// ---------------------------------------------------------------------------
// CODE_05CB42 ($05CB42): the Bullet Bill and the launcher it comes out
// of, one large tile in the sprite's *second* OAM entry.
// ---------------------------------------------------------------------------

void Game::DrawBulletBillSprite(uint8_t slot) {
    const uint32_t oam = static_cast<uint32_t>(
        ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot)) + 0x04);

    // Facing $02 is the one direction the tile itself cannot express, so
    // it becomes the flip bit instead.
    const uint8_t facing = SlotRead(kRAM_NorSpr_Facing, slot);
    uint8_t property = static_cast<uint8_t>((facing == 0x02 ? 0x41 : facing) ^ 0x2B);
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) != kSpriteID_BulletBill &&
        ReadRam(static_cast<uint16_t>(kRAM_NorSpr_LauncherFireCounter + slot)) < 0x0A) {
        // A launcher that has just fired flips vertically for a moment.
        property ^= 0x20;
    }
    bus_.Write8(kSpriteOAMBase + oam + 3, property);

    // CODE_05CB6F: ten animation frames, four game frames each. The
    // counter is what gets restarted, not the index, so the frame drawn
    // on the wrapping frame is still the last one.
    const uint8_t frame = static_cast<uint8_t>(
        (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_BulletBillFrame + slot)) >> 2) & 0x0F);
    if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0 || frame >= 0x09) {
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_BulletBillFrame + slot), 0x00);
    }
    if (playerCurrentState_ < 0x09 && unknownRAM0E67_ == 0) {
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_BulletBillFrame + slot),
                 static_cast<uint8_t>(
                     ReadRam(static_cast<uint16_t>(kRAM_NorSpr_BulletBillFrame + slot)) + 1));
    }

    // CODE_05CB95
    bus_.Write8(kSpriteOAMBase + oam, ReadRam(static_cast<uint16_t>(kTblScreenXLo + 1)));
    const uint8_t screenY = ReadRam(static_cast<uint16_t>(kTblScreenY + 1));
    bus_.Write8(kSpriteOAMBase + oam + 1, static_cast<uint8_t>(screenY + 0x08));
    bus_.Write8(kSpriteOAMBase + oam + 2, kBulletBillTiles[frame]);

    const uint16_t spriteX = static_cast<uint16_t>(
        SlotRead(kRAM_NorSpr_XPosLo, slot) | (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    const uint16_t x = static_cast<uint16_t>(spriteX - scratch0042_);
    WriteRam(0x00E4, static_cast<uint8_t>(x & 0xFF));
    WriteRam(0x00E5, static_cast<uint8_t>(x >> 8));
    bus_.Write8(kSpriteOAMSizeBase + oam, (x & 0xFF00) != 0 ? 0x03 : 0x02);

    // CODE_05CBD0: hide it unless it is on the visible part of the one
    // screen row a Bullet Bill ever flies along.
    if (screenY >= 0xE0 || SlotRead(kRAM_NorSpr_YPosHi, slot) != 0x01) {
        bus_.Write8(kSpriteOAMBase + oam + 1, 0xF0);
    }
}

// ---------------------------------------------------------------------------
// CODE_05E8CA ($05E8CA): SMAS's own drawing for a shell spinning through
// the air. It replaces the sprite's middle four tiles outright, which is
// what the returned carry tells CODE_03F12D.
// ---------------------------------------------------------------------------

bool Game::DrawSpinningShellOverlay(uint8_t slot, uint8_t& property, uint32_t oam) {
    WriteRam(kRAM_ShellSpinOverlayFlag, 0x00);
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    if (id >= kSpriteID_StationaryGreenKoopa ||
        (!IsNegative(status) && (status & 0x06) != 0)) {
        return false;
    }
    WriteRam(0x00E0, status);
    // CODE_03DF00 sets bit 7 the frame a shell is kicked, and that is
    // the only way past the test below: the three comparisons are
    // unreachable (a status with bit 1 or 2 set and bit 7 clear already
    // bailed out above), but they are transcribed as the ROM has them.
    if (status == 0x02 || status == 0x03 || status == 0x04) {
        WriteRam(static_cast<uint16_t>(kRAM_NorSpr_ShellSpinFrame + slot), 0x00);
    } else {
        if ((status & 0x80) == 0) {
            return false;
        }
        if (playerCurrentState_ < 0x0A) {
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_ShellSpinFrame + slot),
                     static_cast<uint8_t>(
                         ReadRam(static_cast<uint16_t>(kRAM_NorSpr_ShellSpinFrame + slot)) + 1));
        }
    }

    // CODE_05E908: four frames of spin, a second set of four for the
    // Buzzy Beetle's shell and a third for one the player is carrying.
    const uint8_t frame = static_cast<uint8_t>(
        ReadRam(static_cast<uint16_t>(kRAM_NorSpr_ShellSpinFrame + slot)) & 0x0C);
    WriteRam(0x00E4, frame);
    uint8_t tileIndex = frame;
    if (id == kSpriteID_BuzzyBeetle) {
        tileIndex = static_cast<uint8_t>(tileIndex + 0x10);
    }
    if ((status & 0x0F) == 0x04) {
        tileIndex = static_cast<uint8_t>(tileIndex + 0x20);
        property |= 0x80;  // carried, so the whole shell is upside down
    }
    scratch04_ = property;

    // CODE_05E92D: the four tiles are the sprite's OAM entries 2-5 (the
    // original advances Y by eight *bytes*, which is two entries), one
    // row eight pixels below the sprite and one sixteen -- eighteen when
    // the shell is upside down.
    const uint8_t screenY = ReadRam(static_cast<uint16_t>(kTblScreenY + 1));
    uint8_t rowY = static_cast<uint8_t>(screenY + 0x08);
    if (rowY >= 0xF0) {
        rowY = 0xF0;
    }
    if (IsNegative(property)) {
        rowY = static_cast<uint8_t>(rowY + 0x02);
    }
    uint32_t entry = oam + 8;
    EmitShellSpinTilePair(tileIndex, rowY, entry);
    EmitShellSpinTilePair(tileIndex,
                          static_cast<uint8_t>(screenY + (IsNegative(property) ? 0x12 : 0x10)),
                          entry);

    // CODE_05E95F: which of the four are mirrored, indexed by the frame
    // alone -- the Buzzy and carried tile rows share one set of flips.
    // The same +8 bytes, so these are entries 2-5 as well.
    for (uint32_t i = 0; i < 4; ++i) {
        bus_.Write8(kSpriteOAMBase + oam + 8 + i * 4 + 3,
                    static_cast<uint8_t>(kShellSpinProperties[frame + i] | property));
    }
    WriteRam(kRAM_ShellSpinOverlayFlag,
             static_cast<uint8_t>(ReadRam(kRAM_ShellSpinOverlayFlag) + 1));
    return true;
}

// CODE_05EA10: one left/right pair of the spinning shell, advancing both
// the OAM cursor and the tile index the way the original's Y and X do.
void Game::EmitShellSpinTilePair(uint8_t& tileIndex, uint8_t rowY, uint32_t& entry) {
    const uint8_t screenX = ReadRam(static_cast<uint16_t>(kTblScreenXLo + 1));
    bus_.Write8(kSpriteOAMBase + entry + 1, rowY);
    bus_.Write8(kSpriteOAMBase + entry + 4 + 1, rowY);
    bus_.Write8(kSpriteOAMBase + entry, screenX);
    bus_.Write8(kSpriteOAMBase + entry + 4, static_cast<uint8_t>(screenX + 0x08));
    bus_.Write8(kSpriteOAMBase + entry + 2, kShellSpinTiles[tileIndex % 64]);
    bus_.Write8(kSpriteOAMBase + entry + 4 + 2, kShellSpinTiles[(tileIndex + 1) % 64]);
    entry += 8;
    tileIndex = static_cast<uint8_t>(tileIndex + 2);
}

// ---------------------------------------------------------------------------
// CODE_05E9AB ($05E9AB): Peach and Toad bob up and down on a 32-frame
// cycle, and for the first half of it their tiles are the tied-up set.
// Worlds 1-7 draw them through SMB1_DrawToadAndRelatedSprites instead,
// so in practice only the level preview reaches this.
// ---------------------------------------------------------------------------

void Game::DrawPeachAndToadWobble(uint8_t slot, uint32_t oam) {
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) != kSpriteID_PeachAndToad ||
        currentWorld_ == 0x07) {
        return;
    }
    const uint8_t phase = static_cast<uint8_t>(ReadRam(kRAM_PeachToadWobblePhase) & 0x1F);
    const uint8_t shift = kPeachToadWobble[phase];
    WriteRam(0x00DD, shift);
    for (uint32_t i = 0; i < 6; ++i) {
        const uint32_t at = kSpriteOAMBase + oam + i * 4 + 1;
        bus_.Write8(at, static_cast<uint8_t>(bus_.Read8(at) + shift));
    }
    if (phase < 0x10) {
        static constexpr uint8_t kTiedUpTiles[6] = {0xFF, 0xFF, 0xD7, 0xD7, 0xEE, 0xEE};
        for (uint32_t i = 0; i < 6; ++i) {
            bus_.Write8(kSpriteOAMBase + oam + i * 4 + 2, kTiedUpTiles[i]);
        }
    }
    WriteRam(kRAM_PeachToadWobblePhase,
             static_cast<uint8_t>(ReadRam(kRAM_PeachToadWobblePhase) + 1));
}

} // namespace Games::SMB1
