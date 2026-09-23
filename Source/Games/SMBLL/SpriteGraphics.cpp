// CODE_0DEE40 and CODE_0DEE6F: the sprite draw engine. Every normal
// sprite's tiles, palette, flips and priority come out of here, and the
// sprites with their own drawing code (the Podoboo, the Bullet Bill and
// its launcher, Bowser, Peach/Toad) are branched off before it starts.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
//
// **From SMB1's SpriteGraphics.cpp.** DATA_0DEDDF and DATA_0DEDFA are
// indexed by the *effective sprite ID* ($EF), while $EC is a second index
// derived from the status flags that picks between the walking, flattened
// and shell frames. Each sprite gets six OAM entries from $0900 onwards,
// at the slot's byte offset in $0B46. SMBLL's deltas:
//   - ID $04, the red Piranha Plant, has its own tiles and palette, is
//     always drawn upside down (it hangs from the ceiling), and gets the
//     Piranha's palette fix on its top row where the green one gets it on
//     its bottom; either Piranha hides all six tiles once dead;
//   - the green Piranha's palette is $0F24, which CODE_0DCA79 sets to $2C
//     or, in worlds 1-3 outside hard mode, $2A;
//   - the scenery sprites' palette follows $0F30, which this routine
//     itself sets per world, and the cutscene stand-ins' follows $0201;
//   - Peach and Toad (ID $15 once drawn) are Peach in worlds 8 and D and
//     Toad everywhere else, and their bob keys on $0EC4, not the world;
//   - Hammer Bro and Lakitu frames moved in the tile table.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// The sprite drawing base: OAM entry $40, i.e. byte 0x100 ($0900).
constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;

constexpr uint16_t kRAM_NorSpr_OAMProperty = 0x0257;   // $0257,x
constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;        // $47,x
constexpr uint16_t kRAM_NorSpr_PodobooFrame = 0x0E1B;  // $0E1B,x
constexpr uint16_t kRAM_NorSpr_ShellSpinFrame = 0x0F40; // $0F40,x
// $0F49: set by the shell-spin overlay so CODE_0DF1A2 leaves its tiles
// alone. $0F4A is Peach and Toad's bob phase, $0F4F,x the Bullet Bill's
// animation counter and $0EA2,x the launcher's firing counter.
constexpr uint16_t kRAM_ShellSpinOverlayFlag = 0x0F49;
constexpr uint16_t kRAM_PeachToadWobblePhase = 0x0F4A;
constexpr uint16_t kRAM_NorSpr_BulletBillFrame = 0x0F4F;
constexpr uint16_t kRAM_NorSpr_LauncherFireCounter = 0x0EA2;

// Every table here was byte-checked against rom/ on 2026-09-23.

// DATA_0FFB2A ($0FFAD9 -- bank $0F's -$51 region): the spinning shell's
// four tiles per frame, four frames each for a Koopa shell, a Buzzy
// Beetle shell and a shell the player is carrying. Identical to SMB1's.
constexpr uint8_t kShellSpinTiles[64] = {
    0x6E, 0x6E, 0x6F, 0x6F, 0xC2, 0xC4, 0xC3, 0xC5, 0xC0, 0xC0, 0xC1, 0xC1, 0xC4, 0xC2, 0xC5, 0xC3,
    0xF5, 0xF5, 0xF4, 0xF4, 0x80, 0x82, 0x81, 0x83, 0x68, 0x68, 0x90, 0x90, 0x82, 0x80, 0x83, 0x81,
    0x6F, 0x6F, 0x6E, 0x6E, 0xC3, 0xC5, 0xC2, 0xC4, 0xC1, 0xC1, 0xC0, 0xC0, 0xC5, 0xC3, 0xC4, 0xC2,
    0xF4, 0xF4, 0xF5, 0xF5, 0x81, 0x83, 0x80, 0x82, 0x90, 0x90, 0x68, 0x68, 0x83, 0x81, 0x82, 0x80,
};

// DATA_0FFB6A ($0FFB19): which of the four tiles of each spin frame are
// drawn mirrored, indexed by the frame alone.
constexpr uint8_t kShellSpinProperties[16] = {
    0x00, 0x40, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x40, 0x00, 0x40, 0x40, 0x40, 0x40, 0x40,
};

// DATA_0FFA7E ($0FFA2D): Peach and Toad's vertical bob, a 32-frame cycle
// whose second half is flat.
constexpr uint8_t kPeachToadWobble[32] = {
    0x00, 0xFC, 0xF9, 0xF7, 0xF5, 0xF4, 0xF3, 0xF2, 0xF2, 0xF2, 0xF3, 0xF4, 0xF5, 0xF7, 0xF9, 0xFC,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// The tied-up tiles CODE_0FFA9E draws for the first half of the bob.
constexpr uint8_t kTiedUpTiles[6] = {0xFF, 0xFF, 0xD7, 0xD7, 0xEE, 0xEE};

// DATA_0FD220 ($0FD220, unshifted): the Bullet Bill's and its launcher's
// ten animation tiles. The index is `($0F4F,x >> 2) & $0F`, so frames
// 10-15 would read on into CODE_0FD22A's first six bytes; never reached
// (the counter resets at $24), but carried rather than wrapped.
constexpr uint8_t kBulletBillTiles[16] = {
    0x0E, 0x0E, 0x0E, 0x66, 0x66, 0x64, 0x64, 0x64, 0x66, 0x66,
    0x8B, 0x4B, 0xAB, 0x5A, 0xBD, 0x46,
};

// The Podoboo's tile base and the two properties it flips between.
constexpr uint8_t kPodobooTileBase = 0x62;
constexpr uint8_t kPodobooRisingProperty = 0x29;
constexpr uint8_t kPodobooFallingProperty = 0xA9;

// DATA_0DECDD (258 bytes): every enemy's tiles, three left/right pairs
// per frame. SMB1's DATA_03ED8C with the Hammer Bro's and Lakitu's
// frames (bytes 210-233) redrawn.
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
    0xD7, 0xD7, 0xC8, 0xC9, 0xD8, 0xD9, 0xE8, 0xE9, 0xD6, 0xD7, 0xE6, 0xE7, 0xF8, 0xF7, 0xEE, 0xEF,
    0xFE, 0xFF, 0xE2, 0xE3, 0xDA, 0xDB, 0xEA, 0xEB, 0xFA, 0xFB, 0xFC, 0xFC, 0x64, 0x65, 0x74, 0x75,
    0xF2, 0xF2, 0xF3, 0xF3, 0xF2, 0xF2, 0xF1, 0xF1, 0xF1, 0xF1, 0xFC, 0xFC, 0xF0, 0xF0, 0xFC, 0xFC,
    0xFC, 0xFC,
};

// DATA_0DEDDF onwards (97 contiguous bytes). The original indexes
// DATA_0DEDDF and DATA_0DEDFA with the whole sprite ID, and the scenery
// sprites (IDs $1B and up) read straight past the end of each into the
// tables that follow, so the block is one run: DATA_0DEDDF at 0,
// DATA_0DEDFA at 27, DATA_0DEE15 at 54, DATA_0DEE17 at 56, DATA_0DEE1C at
// 61 and DATA_0DEE2E at 79. SMB1's block but for ID $04's two entries.
constexpr uint8_t kSpriteGraphicsTables[97] = {
    0x0C, 0x0C, 0x00, 0x0C, 0xC0, 0xA8, 0x54, 0x3C, 0xEA, 0x18, 0x48, 0x48, 0xCC, 0xC0, 0x18, 0x18,
    0x18, 0x90, 0x24, 0xFF, 0x48, 0x9C, 0xD2, 0xD8, 0xF0, 0xF6, 0xFC, 0x0A, 0x0C, 0x0A, 0x0C, 0x2C,
    0x0A, 0x02, 0x08, 0x0A, 0x08, 0x0A, 0x0C, 0x08, 0x2A, 0x0A, 0x0C, 0x0A, 0x0A, 0x0C, 0xFF, 0x0C,
    0x0C, 0x00, 0x00, 0x2C, 0x2C, 0x2C, 0x08, 0x18, 0x18, 0x19, 0x1A, 0x19, 0x18, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0xFC,
    0xFC, 0xD0, 0xD0, 0xD7, 0xD7, 0xFC, 0xFC, 0x7E, 0x7E, 0x7F, 0x7F, 0xFC, 0xFC, 0xE0, 0xE0, 0xE1,
    0xE1,
};
constexpr int kTileOffsetTable = 0;    // DATA_0DEDDF
constexpr int kPropertyTable = 27;     // DATA_0DEDFA
constexpr int kAnimationMaskTable = 54;// DATA_0DEE15
constexpr int kSpringboardTable = 56;  // DATA_0DEE17
constexpr int kPodobooFrameTable = 61; // DATA_0DEE1C
constexpr int kPodobooTileTable = 79;  // DATA_0DEE2E

// The table is read with an 8-bit index, so nothing can reach past it.
inline uint8_t TableByte(int base, uint8_t index) {
    const int at = base + index;
    return at < 97 ? kSpriteGraphicsTables[at] : 0x00;
}

// The tile-table offsets the frame substitutions pick.
constexpr uint8_t kTiles_Spiny = 0x24;
constexpr uint8_t kTiles_SpinyEgg = 0x30;
constexpr uint8_t kTiles_Lakitu = 0x90;
constexpr uint8_t kTiles_LakituThrowing = 0x96;
constexpr uint8_t kTiles_KoopaShell = 0x5A;
constexpr uint8_t kTiles_BuzzyShell = 0x7E;
constexpr uint8_t kTiles_BuzzyUpsideDown = 0x72;
constexpr uint8_t kTiles_KoopaUpsideDown = 0x66;
constexpr uint8_t kTiles_GoombaDead = 0x54;
constexpr uint8_t kTiles_GoombaFlat = 0x8A;
constexpr uint8_t kTiles_HammerBroThrowing = 0xB4;
constexpr uint8_t kTiles_Blooper = 0x3C;
constexpr uint8_t kTiles_OneFrame = 0x48;
constexpr uint8_t kTiles_Toad = 0xA2;
constexpr uint8_t kTiles_CutscenePeachWave = 0xDE;
constexpr uint8_t kTiles_CutsceneToadBow = 0xE4;

// The scenery sprites' two palettes, picked by $0F30.
constexpr uint8_t kSceneryPropertyEven = 0xAC;
constexpr uint8_t kSceneryPropertyOdd = 0xAA;

// The worlds CODE_0DEE91 gives the other scenery palette: 2, 3, 7 and C.
bool UsesOddSceneryPalette(uint8_t world) {
    return world == 0x01 || world == 0x02 || world == 0x06 || world == 0x0B;
}

// Worlds 8 and D, where Peach waits.
bool IsPeachWorld(uint8_t world) { return world == 0x07 || world == 0x0C; }

} // namespace

// ---------------------------------------------------------------------------
// CODE_0DEE40: the sprites that never reach CODE_0DEE6F, then the engine.
// ---------------------------------------------------------------------------

void Game::DrawGenericSprite(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_Podoboo) {
        DrawPodobooSprite(slot);  // CODE_0FF964
        return;
    }
    if (id == kSpriteID_BulletBill || id == kSpriteID_BulletBillLauncher) {
        if (SlotRead(kRAM_NorSpr_YPosHi, slot) == 0x02) {
            EraseSprite(slot);
        }
        DrawBulletBillSprite(slot);  // CODE_0FD22A
        return;
    }
    DrawSpriteFromID(slot);
}

// ---------------------------------------------------------------------------
// CODE_0DEE6F: the level preview's entry point too.
// ---------------------------------------------------------------------------

void Game::DrawSpriteFromID(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id == kSpriteID_Bowser) {
        DrawBowser(slot);  // CODE_0FD73D
        return;
    }
    if (id == kSpriteID_PeachAndToad) {
        if (IsPeachWorld(currentWorld_)) {
            DrawPeachInFinalCastle();     // CODE_00C4BB
        } else {
            DrawToadAndRelatedSprites();  // CODE_00D57A
        }
        return;
    }
    DrawSpriteTiles(slot);
}

// ---------------------------------------------------------------------------
// CODE_0DEE91: pick the tiles, the palette and the flips, write the six
// OAM entries, then hide the ones that fell off the screen.
// ---------------------------------------------------------------------------

void Game::DrawSpriteTiles(uint8_t slot) {
    const uint8_t sceneryPalette = UsesOddSceneryPalette(currentWorld_) ? 0x01 : 0x02;
    for (uint8_t& byte : sceneryPaletteSelect_) {
        byte = sceneryPalette;  // $0F30-$0F32
    }

    uint8_t yPos = SlotRead(kRAM_NorSpr_YPosLo, slot);       // $02
    const uint8_t xPos = ReadRam(kTblScreenXLo + 1);         // $05
    const uint32_t oam = static_cast<uint32_t>(
        ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 1 + slot)));  // $EB
    uint8_t flipOrPriority = 0;                              // $F0
    uint8_t facing = SlotRead(kRAM_NorSpr_Facing, slot);     // $03
    uint8_t property = SlotRead(kRAM_NorSpr_OAMProperty, slot);  // $04
    const uint8_t rawID = SlotRead(kRAM_NorSpr_SpriteID, slot);

    // Only the green Piranha hides inside its pipe; the red one hangs.
    if (rawID == kSpriteID_PiranhaPlant && !IsNegative(SlotRead(kRAM_NorSpr_XSpeed, slot)) &&
        timers0788_[kTimerNorSpr0792 + slot] != 0) {
        return;
    }

    // CODE_0DEEDC: $ED keeps the raw status, $EC the frame index.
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
        // A launcher borrows the Bullet Bill's tiles.
        --yPos;
        property = timers0788_[kTimerNorSpr0792 + slot] != 0 ? 0x10 : 0x20;
        frame = 0x00;
        statusForFlips = 0x00;
        effectiveID = kSpriteID_BulletBill;
    }
    if (effectiveID == kSpriteID_RedSpringboard) {
        frame = 0x03;
        effectiveID = TableByte(kSpringboardTable, unknownRAM070E_);
    }
    if (effectiveID == kSpriteID_Podoboo && !IsNegative(SlotRead(kRAM_NorSpr_YSpeed, slot))) {
        ++flipOrPriority;
    }
    const uint8_t cutscene = ReadRam(0x036A);
    if (cutscene != 0) {
        // The end-of-game cutscene draws everything as one of two
        // stand-in sprites.
        effectiveID = cutscene == 0x01 ? 0x16 : 0x17;
    }

    // CODE_0DEF32: a Goomba's two-frame waddle, and its squashed frame.
    if (effectiveID == kSpriteID_Goomba) {
        if (status >= 0x02) {
            frame = 0x04;
        }
        if ((status & 0x20) == 0 && freezeSpritesTimer_ == 0 && (frameCounter_ & 0x08) == 0) {
            facing ^= 0x03;
        }
    }

    // CODE_0DEF55: the palette/priority byte.
    uint8_t attribute;
    if (effectiveID == kSpriteID_PiranhaPlant) {
        attribute = static_cast<uint8_t>(unknownRAM0F24_ ^ property);
    } else if (effectiveID == 0x14) {
        attribute = 0x3C;
    } else if (effectiveID == 0x16 || effectiveID == 0x17) {
        attribute = static_cast<uint8_t>(((ReadRam(0x0201) & 0x01) != 0 ? 0x06 : 0x00) ^ property);
    } else {
        attribute = static_cast<uint8_t>(TableByte(kPropertyTable, effectiveID) ^ property);
    }
    property = attribute;
    if (effectiveID == 0x15 && IsPeachWorld(currentWorld_)) {
        property = static_cast<uint8_t>((property & 0xF0) | 0x04);
    }

    // CODE_0DEF98: where in DATA_0DECDD this sprite's tiles start.
    uint8_t tileIndex = TableByte(kTileOffsetTable, effectiveID);
    if (ReadRam(0x0E85) != 0) {
        tileIndex = static_cast<uint8_t>(tileIndex + 0x06);
    }

    if (cutscene != 0) {
        // Peach waving, and Toad's bow.
        const uint8_t wave = ReadRam(0x0363);
        if (cutscene == 0x01) {
            if (IsNegative(wave)) {
                tileIndex = kTiles_CutscenePeachWave;
            }
        } else if ((wave & 0x01) != 0) {
            tileIndex = kTiles_CutsceneToadBow;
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

    // CODE_0DEFDF: the per-sprite frame substitutions.
    bool skipAnimationStep = false;
    if (tileIndex == kTiles_Spiny) {
        if (frame == 0x05) {
            tileIndex = kTiles_SpinyEgg;
            facing = 0x02;
            frame = 0x05;
        }
    } else if (tileIndex == kTiles_Lakitu) {
        // Lakitu ducks behind his cloud while throwing.
        if ((statusForFlips & 0x20) == 0 && ReadRam(0x079B) < 0x10) {
            tileIndex = kTiles_LakituThrowing;
        }
        skipAnimationStep = true;
    } else {
        // CODE_0DF009
        if (effectiveID < kSpriteID_RedPiranhaPlant && frame >= 0x02) {
            tileIndex = kTiles_KoopaShell;
            if (effectiveID == kSpriteID_BuzzyBeetle) {
                tileIndex = kTiles_BuzzyShell;
                ++yPos;
            }
        }
        if (frame == 0x04) {
            tileIndex = kTiles_BuzzyUpsideDown;
            ++yPos;
            if (effectiveID != kSpriteID_BuzzyBeetle) {
                tileIndex = kTiles_KoopaUpsideDown;
                ++yPos;
            }
            if (effectiveID == kSpriteID_Goomba) {
                tileIndex = kTiles_GoombaDead;
                if ((statusForFlips & 0x20) == 0) {
                    tileIndex = kTiles_GoombaFlat;
                    --yPos;
                }
            }
        }
    }

    // CODE_0DF043: should the walk cycle advance this frame? Three labels
    // meet here: CODE_0DF072 (run the per-ID checks), CODE_0DF0A5
    // (advance unless the sprite is frozen) and CODE_0DF0B3 (leave it).
    bool runIDChecks = false;
    bool reachedF0A5 = false;
    if (skipAnimationStep) {
        // Lakitu jumps straight to CODE_0DF0B3.
    } else if (effectiveID == kSpriteID_HammerBro) {
        if (statusForFlips == 0x00) {
            runIDChecks = true;
        } else if ((statusForFlips & 0x08) != 0) {
            tileIndex = kTiles_HammerBroThrowing;
            runIDChecks = true;
        }
    } else if (tileIndex == kTiles_OneFrame) {
        runIDChecks = true;
    } else if (timers0788_[kTimerNorSpr07A2 + slot] >= 0x05) {
        // CODE_0DF0B3
    } else if (tileIndex != kTiles_Blooper) {
        runIDChecks = true;
    } else if (timers0788_[kTimerNorSpr07A2 + slot] != 0x01) {
        // A Blooper drifting down sits three pixels lower.
        yPos = static_cast<uint8_t>(yPos + 3);
        reachedF0A5 = true;
    }

    if (runIDChecks) {
        // CODE_0DF072: the sprites with only one frame. ID $15 is never
        // animated either way: Peach keeps her tiles in worlds 8 and D,
        // and everywhere else the stand-in becomes Toad.
        if (effectiveID != kSpriteID_Goomba && effectiveID != kSpriteID_BulletBill &&
            effectiveID != kSpriteID_Podoboo && effectiveID < kSpriteID_RemoveGenerators) {
            if (effectiveID == kSpriteID_BowserFireGenerator) {
                if (!IsPeachWorld(currentWorld_)) {
                    tileIndex = kTiles_Toad;
                    frame = 0x03;
                }
            } else if ((frameCounter_ & TableByte(kAnimationMaskTable, 0)) == 0) {
                reachedF0A5 = true;
            }
        }
    }

    if (reachedF0A5) {
        if ((statusForFlips & 0xA0) == 0 && freezeSpritesTimer_ == 0) {
            tileIndex = static_cast<uint8_t>(tileIndex + 0x06);
        }
    }

    // CODE_0DF0B3: a dead sprite is drawn upside down, and so is the red
    // Piranha Plant always.
    if (effectiveID == kSpriteID_RedPiranhaPlant ||
        ((statusForFlips & 0x20) != 0 && effectiveID >= kSpriteID_RedPiranhaPlant)) {
        flipOrPriority = 0x01;
        frame = 0x00;
    }

    EmitSpriteOAM(slot, tileIndex, frame, effectiveID, statusForFlips, flipOrPriority, facing,
                  property, yPos, xPos, oam);
}

// ---------------------------------------------------------------------------
// CODE_0DF0CD onwards: the six OAM entries themselves, the per-sprite
// flip fix-ups, and hiding the tiles that have gone off screen.
// ---------------------------------------------------------------------------

void Game::EmitSpriteOAM(uint8_t slot, uint8_t tileIndex, uint8_t frame, uint8_t effectiveID,
                         uint8_t statusForFlips, uint8_t flipOrPriority, uint8_t facing,
                         uint8_t property, uint8_t yPos, uint8_t xPos, uint32_t oam) {
    scratch02_ = yPos;
    scratch03_ = facing;
    scratch04_ = property;
    scratch05_ = xPos;
    // CODE_0FF9BD draws a spinning shell itself; the carry it returns is
    // what skips the three tile pairs below and CODE_0FFA9E after them.
    if (!DrawSpinningShellOverlay(slot, property, oam)) {
        uint32_t entry = oam;
        uint8_t index = tileIndex;
        for (int pair = 0; pair < 3; ++pair) {
            // CODE_0DF2E7 -> CODE_0DFFAC: one left/right tile pair. An
            // 8-bit X, so the pair can reach byte 256 of the table.
            const uint8_t left = kSpriteTiles[index];
            const uint8_t right = kSpriteTiles[static_cast<uint8_t>(index + 1)];
            scratch00_ = left;
            scratch01_ = right;
            if (scratch02_ == 0xF9) {
                scratch02_ = 0xF0;
            }
            const bool flipped = (facing & 0x02) != 0;
            bus_.Write8(kSpriteOAMBase + entry + 2, flipped ? right : left);
            bus_.Write8(kSpriteOAMBase + entry + 4 + 2, flipped ? left : right);
            const uint8_t prop = static_cast<uint8_t>((flipped ? 0x40 : 0x00) | property);
            bus_.Write8(kSpriteOAMBase + entry + 3, prop);
            bus_.Write8(kSpriteOAMBase + entry + 4 + 3, prop);
            bus_.Write8(kSpriteOAMBase + entry + 1, scratch02_);
            bus_.Write8(kSpriteOAMBase + entry + 4 + 1, scratch02_);
            bus_.Write8(kSpriteOAMBase + entry, xPos);
            bus_.Write8(kSpriteOAMBase + entry + 4, static_cast<uint8_t>(xPos + 0x08));
            scratch02_ = static_cast<uint8_t>(scratch02_ + 0x08);
            entry += 8;
            index = static_cast<uint8_t>(index + 2);
        }
        DrawPeachAndToadWobble(slot, oam);  // CODE_0FFA9E
    }

    // CODE_0DF0E2: the Podoboo's flame runs on its own 18-frame cycle.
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
    }

    // CODE_0DF128
    if (effectiveID == kSpriteID_BulletBill) {
        FinishSpriteOAM(slot, effectiveID, oam);
        return;
    }
    if (flipOrPriority != 0) {
        // CODE_0DF131: an upside-down sprite swaps its top and bottom tile
        // rows and gets vertical flip.
        const uint8_t prop =
            static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 3) | 0x80);
        for (uint32_t i = 0; i < 6; ++i) {
            bus_.Write8(kSpriteOAMBase + oam + i * 4 + 3, prop);
        }
        uint32_t swapEntry = oam;
        if (effectiveID != kSpriteID_HammerBro && effectiveID != kSpriteID_RedPiranhaPlant &&
            effectiveID != kSpriteID_Lakitu && effectiveID < kSpriteID_BowserFireGenerator) {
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

    // CODE_0DF176: the horizontal flips the tile table cannot express.
    if (ReadRam(0x036A) != 0 || effectiveID == kSpriteID_HammerBro) {
        FinishSpriteOAM(slot, effectiveID, oam);
        return;
    }
    bool mirrorRows = false;
    if (effectiveID == kSpriteID_Blooper || effectiveID == kSpriteID_PiranhaPlant ||
        effectiveID == kSpriteID_RedPiranhaPlant || effectiveID == kSpriteID_Podoboo) {
        mirrorRows = true;
    } else if (effectiveID == kSpriteID_Spiny) {
        mirrorRows = frame == 0x05;
    } else {
        mirrorRows = frame >= 0x02;
    }
    if (mirrorRows && ReadRam(0x036A) == 0 && ReadRam(kRAM_ShellSpinOverlayFlag) == 0) {
        // CODE_0DF1A2: draw the right half as a mirror of the left.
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
            // A flattened enemy's bottom row flips too.
            const uint8_t low = static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 8 + 3) | 0x80);
            bus_.Write8(kSpriteOAMBase + oam + 8 + 3, low);
            bus_.Write8(kSpriteOAMBase + oam + 16 + 3, low);
            const uint8_t lowFlipped = static_cast<uint8_t>(low | 0x40);
            bus_.Write8(kSpriteOAMBase + oam + 12 + 3, lowFlipped);
            bus_.Write8(kSpriteOAMBase + oam + 20 + 3, lowFlipped);
        }
    }

    // CODE_0DF1E2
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
            // CODE_0DF20D
            bus_.Write8(kSpriteOAMBase + oam + 3,
                        static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 3) & 0xBF));
            bus_.Write8(kSpriteOAMBase + oam + 4 + 3,
                        static_cast<uint8_t>(bus_.Read8(kSpriteOAMBase + oam + 4 + 3) | 0x40));
        }
    } else if (effectiveID >= kSpriteID_RemoveGenerators) {
        // CODE_0DF21D: the scenery sprites share one palette per world.
        const uint8_t base = (sceneryPaletteSelect_[0] & 0x01) != 0 ? kSceneryPropertyOdd
                                                                    : kSceneryPropertyEven;
        bus_.Write8(kSpriteOAMBase + oam + 8 + 3, base);
        bus_.Write8(kSpriteOAMBase + oam + 16 + 3, base);
        bus_.Write8(kSpriteOAMBase + oam + 12 + 3, static_cast<uint8_t>(base | 0x40));
        bus_.Write8(kSpriteOAMBase + oam + 20 + 3, static_cast<uint8_t>(base | 0x40));
        bus_.Write8(kSpriteOAMBase + oam + 3, static_cast<uint8_t>(base & 0x3F));
        bus_.Write8(kSpriteOAMBase + oam + 4 + 3, static_cast<uint8_t>((base & 0x3F) | 0x40));
    }

    FinishSpriteOAM(slot, effectiveID, oam);
}

// CODE_0DF247/CODE_0DF29F: the Piranha Plants' palettes, the tile-size
// buffer and the offscreen tile hiding.
void Game::FinishSpriteOAM(uint8_t slot, uint8_t effectiveID, uint32_t oam) {
    if (effectiveID == kSpriteID_PiranhaPlant || effectiveID == kSpriteID_RedPiranhaPlant) {
        if ((SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) & 0x20) != 0) {
            // CODE_0DF28B: a dead Piranha Plant is not drawn at all.
            for (uint32_t i = 0; i < 6; ++i) {
                bus_.Write8(kSpriteOAMBase + oam + i * 4 + 1, 0xF0);
            }
        } else {
            // The green one's head is its bottom row until the flip; the
            // red one hangs, so its head is the top row.
            const uint32_t first = effectiveID == kSpriteID_PiranhaPlant ? 4 : 0;
            for (uint32_t i = first; i < first + 2; ++i) {
                const uint8_t prop = static_cast<uint8_t>(
                    (bus_.Read8(kSpriteOAMBase + oam + i * 4 + 3) & 0xF0) | 0x08);
                bus_.Write8(kSpriteOAMBase + oam + i * 4 + 3, prop);
            }
        }
    }

    // CODE_0DFEC2 / CODE_0DFEFB / CODE_0DFF51: the sprite's absolute X in
    // $0E14, its camera distance in $0E12, and the per-tile size bits
    // from its high byte, once for each column.
    uint16_t absoluteX = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) |
                                               (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    for (int half = 0; half < 2; ++half) {
        scratch04_ = 0x00;
        WriteRam(0x0E14, static_cast<uint8_t>(absoluteX & 0xFF));
        WriteRam(0x0E15, static_cast<uint8_t>(absoluteX >> 8));
        const uint16_t distance = static_cast<uint16_t>(absoluteX - scratch0042_);
        WriteRam(0x0E12, static_cast<uint8_t>(distance & 0xFF));
        WriteRam(0x0E13, static_cast<uint8_t>(distance >> 8));
        const uint8_t size = (distance >> 8) != 0 ? 0x01 : 0x00;
        const uint32_t base = kSpriteOAMSizeBase + oam + half * 4;
        bus_.Write8(base, size);
        bus_.Write8(base + 8, size);
        bus_.Write8(base + 16, size);
        if (half == 0) {
            absoluteX = static_cast<uint16_t>(absoluteX + 0x0008);
        }
    }

    // CODE_0DF2C6: the top three bits of the sprite's offscreen mask say
    // which tile rows have left the screen. CODE_0DF303 rebuilds the
    // row's OAM index from the slot's own entry in $0B46 (slot $0A uses
    // slot 9's), not from the Y it was handed -- which matters for the
    // power-up, whose drawing starts eight bytes in.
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
// CODE_0FF964: the Podoboo is one large tile, and it is the only sprite
// whose whole drawing is a single OAM entry.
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
                IsNegative(SlotRead(kRAM_NorSpr_YSpeed, slot)) ? kPodobooRisingProperty
                                                               : kPodobooFallingProperty);
    bus_.Write8(kSpriteOAMBase + oam + 2,
                static_cast<uint8_t>(kPodobooTileBase + ((unknownRAM0E68_ & 0x18) >> 2)));

    // A large tile, plus X's ninth bit. $E4 holds the X, $E6 the distance.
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
// CODE_0FD22A: the Bullet Bill and the launcher it comes out of, one
// large tile in the sprite's *second* OAM entry.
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

    // CODE_0FD257: ten animation frames, four game frames each. The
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

    // CODE_0FD27D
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

    // CODE_0FD2B8: hide it unless it is on the visible part of the one
    // screen row a Bullet Bill ever flies along.
    if (screenY >= 0xE0 || SlotRead(kRAM_NorSpr_YPosHi, slot) != 0x01) {
        bus_.Write8(kSpriteOAMBase + oam + 1, 0xF0);
    }
}

// ---------------------------------------------------------------------------
// CODE_0FF9BD: SMAS's own drawing for a shell spinning through the air.
// It replaces the sprite's middle four tiles outright, which is what the
// returned carry tells CODE_0DF0CD.
// ---------------------------------------------------------------------------

bool Game::DrawSpinningShellOverlay(uint8_t slot, uint8_t& property, uint32_t oam) {
    WriteRam(kRAM_ShellSpinOverlayFlag, 0x00);
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    if (id >= kSpriteID_RedPiranhaPlant ||
        (!IsNegative(status) && (status & 0x06) != 0)) {
        return false;
    }
    WriteRam(0x00E0, status);
    // Bit 7 (set the frame a shell is kicked) is the only way past here:
    // the three comparisons are unreachable, but transcribed as they are.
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

    // CODE_0FF9FB: four frames of spin, a second set for the Buzzy
    // Beetle's shell and a third for one the player is carrying.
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

    // CODE_0FFA20: the four tiles are the sprite's OAM entries 2-5, one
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

    // Which of the four are mirrored, indexed by the frame alone.
    for (uint32_t i = 0; i < 4; ++i) {
        bus_.Write8(kSpriteOAMBase + oam + 8 + i * 4 + 3,
                    static_cast<uint8_t>(kShellSpinProperties[frame + i] | property));
    }
    WriteRam(kRAM_ShellSpinOverlayFlag,
             static_cast<uint8_t>(ReadRam(kRAM_ShellSpinOverlayFlag) + 1));
    return true;
}

// CODE_0FFB01: one left/right pair of the spinning shell, advancing both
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
// CODE_0FFA9E: Peach and Toad bob up and down on a 32-frame cycle, and for
// the first half of it their tiles are the tied-up set. Not in the two
// final castles ($0EC4), where CODE_00C4BB draws Peach instead.
// ---------------------------------------------------------------------------

void Game::DrawPeachAndToadWobble(uint8_t slot, uint32_t oam) {
    if (SlotRead(kRAM_NorSpr_SpriteID, slot) != kSpriteID_PeachAndToad || unknownRAM0EC4_ != 0) {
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
        for (uint32_t i = 0; i < 6; ++i) {
            bus_.Write8(kSpriteOAMBase + oam + i * 4 + 2, kTiedUpTiles[i]);
        }
    }
    WriteRam(kRAM_PeachToadWobblePhase,
             static_cast<uint8_t>(ReadRam(kRAM_PeachToadWobblePhase) + 1));
}

} // namespace Games::SMBLL
