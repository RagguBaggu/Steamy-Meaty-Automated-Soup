// CODE_0DE263 (line 18413), SMBLL's player/level collision, and everything
// it reaches: the tile probes against the $0500 Map16 buffer, the ground/
// ceiling/wall responses, coins, pipes, springboards and the flagpole,
// plus the single-block stripe writer (CODE_0D9094) that pushes a changed
// tile back into VRAM.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
// Direct page is $0000 here, so a `.b $xx` operand is $00xx.
//
// **Read from SMBLL's own listing, with SMB1's Collision.cpp only as the
// skeleton.** The routines line up one for one with SMB1's, but the tile
// map does not: the head-bump exception is $2F (SMB1 $2A), the axe $FE
// ($FD), the side probes' pass-throughs $25/$76 ($20/$75), the side pipe
// $77/$28 ($76/$23), the springboard $6E/$6F ($6F/$70), coins $EA/$EB
// ($E9/$EA), the flagpole $2D/$2E ($28/$29), the vine top $2F ($2A), the
// climbable tiles six of them at $5C-$61 (two, $62/$63), both threshold
// tables, and the pipe seam $17/$16 ($15/$14). Beyond the tiles:
//   - the flagpole does not turn the player to face right, and adds the
//     Lost Levels' flagpole 1-up (the coin count's two digits both equal
//     to the timer's last digit makes the score index 5);
//   - the springboard sets the falling gravity as well as the rising one;
//   - a warp-zone pipe indexes DATA_0D8D98 with $06D6 directly (SMB1
//     picks one of three pipes by X) and, taken from worlds 1-8, sets
//     NoWorld9Flag -- warping is what locks world 9 away.
//
// Reading this against SMB1's listing (not its port) also turned up SMB1
// port divergences that SMBLL shares the code for, all fixed here from
// the start: the floor path's wall push is a `JMP`, so the routine ends
// there rather than going on to the side probes; the push spares an X
// speed of exactly $80 (`CPY #$01 / BPL`); the push, the probe, the
// vine snap and the stripe writer all leave scratch bytes the port did
// not write ($00, $05, $E4/$E5, $01/$03/$04/$05); and the stripe goes at
// $1701 + (uint8)(index + 1), an 8-bit `INY`.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Randomizer/Checks.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

// Every table here was byte-checked against rom/ on 2026-09-23 (bank $0D
// is unshifted). All but the threshold tables match SMB1's bytes.

// DATA_0DEABB (line 19724): the probe index each player size starts at.
constexpr uint8_t kFirstProbeBySize[3] = {0x00, 0x07, 0x0E};

// DATA_0DEABE / DATA_0DEADA: per probe, the X and Y displacement from the
// player's position.
constexpr uint8_t kProbeXDisplacement[28] = {
    0x08, 0x03, 0x0C, 0x02, 0x02, 0x0D, 0x0D, 0x08,
    0x03, 0x0C, 0x02, 0x02, 0x0D, 0x0D, 0x08, 0x03,
    0x0C, 0x02, 0x02, 0x0D, 0x0D, 0x08, 0x00, 0x10,
    0x04, 0x14, 0x04, 0x04,
};
constexpr uint8_t kProbeYDisplacement[28] = {
    0x04, 0x20, 0x20, 0x08, 0x18, 0x08, 0x18, 0x02,
    0x20, 0x20, 0x08, 0x18, 0x08, 0x18, 0x12, 0x20,
    0x20, 0x18, 0x18, 0x18, 0x18, 0x18, 0x14, 0x14,
    0x06, 0x06, 0x08, 0x10,
};

// DATA_0DE261: the lowest Y the ceiling probe runs at, per player size
// (+1 when ducking).
// Three entries: a small player ducking makes X = 2, and the ROM reads on
// past the table's two bytes into the next instruction's $AD (ROM
// $0DE261 = 20 10 AD). Probably unreachable -- CODE_0DB0E5 clears $0714
// for a small player every frame -- but it is what the cartridge reads.
constexpr uint8_t kCeilingProbeMinimumY[3] = {0x20, 0x10, 0xAD};

// DATA_0DE656 / DATA_0DE661: per tile class (the tile's top two bits),
// the values CODE_0DE65A and CODE_0DE665 compare the tile against. SMB1's
// are 14 64 8C FC / 28 77 8E FE.
constexpr uint8_t kBumpLimit[4] = {0x16, 0x62, 0x86, 0xFD};
constexpr uint8_t kLandLimit[4] = {0x2D, 0x78, 0x88, 0xFF};

// DATA_0DE41E: how long walking into a side pipe takes, by screen.
constexpr uint8_t kSidePipeWarpDelay[2] = {0x34, 0x34};

// CODE_0DE47C's flagpole tables.
constexpr uint8_t kFlagpoleXDisplacement[2] = {0xF9, 0x07};  // DATA_0DE473
constexpr uint8_t kFlagpoleXPage[2] = {0xFF, 0x00};          // DATA_0DE475
constexpr uint8_t kFlagpoleScoreHeights[5] = {0x18, 0x22, 0x50, 0x68, 0x90}; // DATA_0DE477

// DATA_0D8D98 (line 6160): the world a warp-zone pipe sends the player to,
// plus one, indexed by $06D6 & $0F. Eleven entries; the five bytes after
// them are DATA_0D8DA3's head, which an index of $0B-$0F reads.
// GameModes.cpp holds the same bytes as kGameOverStripeTail.
constexpr uint8_t kWarpZoneWorlds[16] = {
    0x02, 0x03, 0x04, 0x01, 0x06, 0x07, 0x08, 0x05,
    0x0B, 0x0C, 0x0D, 0x00, 0x37, 0x6E, 0x6E, 0xA5,
};

// DATA_0D9026 (line 6525): per changed-block group, the four tiles of the
// 2x2 metatile it becomes. Byte-identical to SMB1's DATA_039360.
constexpr uint16_t kChangedBlockTiles[4][4] = {
    {0x0C45, 0x0C45, 0x0C47, 0x0C47}, // 00
    {0x0C47, 0x0C47, 0x0C47, 0x0C47}, // 01
    {0x0C57, 0x0C58, 0x0C59, 0x0C5A}, // 02
    {0x0024, 0x0024, 0x0024, 0x0024}, // 03 blank
};

// The tiles the collision code tests by value. Named so the faithful path
// is the identity mapping when a tile atlas arrives.
constexpr uint8_t kTile_Blank = 0x00;
constexpr uint8_t kTile_HeadBumpSilent = 0x2F; // CODE_0DE2ED: no bump sound
constexpr uint8_t kTile_Axe = 0xFE;            // CODE_0DE326
constexpr uint8_t kTile_SideProbeSkipA = 0x25; // CODE_0DE36F's pass-throughs
constexpr uint8_t kTile_SideProbeSkipB = 0x76;
constexpr uint8_t kTile_SidePipeA = 0x77;      // CODE_0DE3CA
constexpr uint8_t kTile_SidePipeB = 0x28;
constexpr uint8_t kTile_PipeSeamLeft = 0x17;   // CODE_0DE598: $00 / $01
constexpr uint8_t kTile_PipeSeamRight = 0x16;
constexpr uint8_t kTile_SpringboardTop = 0x6E; // CODE_0DE58D
constexpr uint8_t kTile_SpringboardBottom = 0x6F;
constexpr uint8_t kTile_CoinA = 0xEA;          // CODE_0DE66C
constexpr uint8_t kTile_CoinB = 0xEB;
constexpr uint8_t kTile_FlagpoleTop = 0x2D;    // CODE_0DE487
constexpr uint8_t kTile_FlagpoleShaft = 0x2E;
constexpr uint8_t kTile_VineTop = 0x2F;        // CODE_0DE4E0
constexpr uint8_t kTile_ClimbableFirst = 0x5C; // CODE_0DE55A / CODE_0DEB3E: $5C-$61
constexpr uint8_t kTile_ClimbableEnd = 0x62;
// CODE_0D9063's revert groups.
constexpr uint8_t kTile_RevertGroup0A = 0x54;
constexpr uint8_t kTile_RevertGroup0B = 0x49;
constexpr uint8_t kTile_RevertGroup1A = 0x5A;
constexpr uint8_t kTile_RevertGroup1B = 0x4A;

// RAM_SMBLL_Level_LevelDataMap16Lo: the two-screen metatile buffer the
// probes read. CODE_0DAA8F picks between its two screen halves.
constexpr uint16_t kMap16Buffer = 0x0500;

inline bool IsNegative(uint8_t v) { return (v & 0x80) != 0; }

} // namespace

// ---------------------------------------------------------------------------
// CODE_0DEAFF (line 19751): read the Map16 tile at probe `probe`.
// `horizontal` picks which coordinate's low nibble is reported in $04 (0
// = the Y position, for the vertical probes; 1 = the X position, for the
// side probes) -- CODE_0DEAF6/CODE_0DEAF7 enter with 0, CODE_0DEAFB with
// 1. Leaves the buffer pointer in $06/$07 and the row offset in $02 so
// the caller can write the tile back.
// ---------------------------------------------------------------------------

uint8_t Game::ProbeLevelTile(uint8_t probe, uint8_t horizontal, uint8_t slot) {
    // Every position read here is `,x`: the player is slot 0, but the
    // fireball probes the level with its own slot.
    const uint8_t xPosLo = SlotRead(kTblXPosLo, slot);
    const uint8_t xPosHi = SlotRead(kTblXPosHi, slot);
    const uint8_t yPosLo = SlotRead(kTblYPosLo, slot);
    const uint8_t displacement = kProbeXDisplacement[probe % 28];
    const uint8_t xLow = static_cast<uint8_t>(displacement + xPosLo);
    scratch05_ = xLow; // `STA $05`
    const bool carry = (static_cast<uint16_t>(displacement) + xPosLo) > 0xFF;
    const uint8_t xHigh = static_cast<uint8_t>(xPosHi + (carry ? 1 : 0));
    // `AND #$01 / LSR / ORA $05 / ROR / LSR x3`: the page's bit 0 becomes
    // bit 8 of the position, and the whole thing is divided by 16.
    const uint8_t column = static_cast<uint8_t>((((xHigh & 0x01) << 8) | xLow) >> 4);

    const uint16_t pointer = static_cast<uint16_t>(kMap16Buffer + Map16BufferOffset(column));
    scratch06_ = static_cast<uint8_t>(pointer & 0xFF);
    scratch07_ = static_cast<uint8_t>(pointer >> 8);

    // The probe's Y, rounded down to a metatile row, minus the two rows
    // the status bar occupies.
    const uint8_t row = static_cast<uint8_t>(
        ((yPosLo + kProbeYDisplacement[probe % 28]) & 0xF0) - 0x20);
    scratch02_ = row;
    lastProbeColumn_ = (xHigh << 4) | (xLow >> 4); // not in the cartridge: the check catalogue's key
    lastProbeRow_ = row >> 4;
    const uint8_t tile = ReadRam(static_cast<uint16_t>(pointer + row));
    scratch03_ = tile;

    // CODE_0DEB3E
    scratch04_ = static_cast<uint8_t>((horizontal != 0 ? xPosLo : yPosLo) & 0x0F);
    // Climbable tiles only count for the caller that asked for them. SMBLL
    // tests a range, $5C-$61, where SMB1 tests $62 and $63.
    if (scratch00E4_ == 0 && tile >= kTile_ClimbableFirst && tile < kTile_ClimbableEnd) {
        scratch03_ = kTile_Blank;
    }
    return scratch03_;
}

// CODE_0DE67C: a tile's class is its top two bits.
uint8_t Game::TileClass(uint8_t tile) { return static_cast<uint8_t>(tile >> 6); }

// CODE_0DE65A / CODE_0DE665: the two CMPs, reported as their carry.
bool Game::TileAtOrAboveBumpLimit(uint8_t tile) { return tile >= kBumpLimit[TileClass(tile)]; }
bool Game::TileAtOrAboveLandLimit(uint8_t tile) { return tile >= kLandLimit[TileClass(tile)]; }

// CODE_0DE66C: a coin also asks for its sound the moment it is seen.
bool Game::IsCoinTile(uint8_t tile) {
    if (tile != kTile_CoinA && tile != kTile_CoinB) {
        return false;
    }
    soundCh3_ = kSound0063_Coin;
    return true;
}

// CODE_0DE55A (the Z flag) and CODE_0DE58D (the carry).
bool Game::IsClimbableTile(uint8_t tile) {
    return tile >= kTile_ClimbableFirst && tile < kTile_ClimbableEnd;
}
bool Game::IsSpringboardTile(uint8_t tile) {
    return tile == kTile_SpringboardTop || tile == kTile_SpringboardBottom;
}

// CODE_0DE571: landing on a springboard. SMBLL also sets the falling
// gravity ($070A), which SMB1's CODE_03E601 leaves alone.
void Game::StartSpringboard(uint8_t tile) {
    if (!IsSpringboardTile(tile)) {
        return;
    }
    currentGravity_ = 0x70;
    fallingGravity_ = 0x70;
    WriteRam(0x06DB, 0xF9); // the USA arm; the E builds store $F8
    timers0788_[0x06] = 0x03; // $078E
    unknownRAM070E_ = 0x01;
}

// ---------------------------------------------------------------------------
// CODE_0DE263 (line 18413).
// ---------------------------------------------------------------------------

void Game::HandlePlayerLevelCollision() {
    if (playerDisableObjectInteractionFlag_ != 0) {
        return;
    }
    if (playerCurrentState_ == 0x0B || playerCurrentState_ < 0x04) {
        return;
    }
    // Airborne unless underwater, where the swim physics stay selected.
    if (underwaterLevelFlag_ != 0) {
        playerCurrentPhysicsType_ = 0x01;
    } else if (playerCurrentPhysicsType_ == 0x00 || playerCurrentPhysicsType_ == 0x03) {
        playerCurrentPhysicsType_ = 0x02;
    }
    if (playerYPosHi_ != 0x01) {
        return;
    }
    enabledJoypadMask_ = 0xFF;
    if (playerYPosLo_ >= 0xCF) {
        return;
    }

    // CODE_0DE298: which probe set this size and pose uses.
    uint8_t sizeIndex = 0x02;
    if (playerIsDuckingFlag_ == 0 && playerCurrentSize_ == 0) {
        sizeIndex = (underwaterLevelFlag_ != 0) ? 0x01 : 0x00;
    }
    const uint8_t firstProbe = kFirstProbeBySize[sizeIndex];
    WriteRam(0x00EB, firstProbe);

    const uint8_t heightIndex =
        static_cast<uint8_t>(playerCurrentSize_ + (playerIsDuckingFlag_ != 0 ? 1 : 0));

    // ---- CODE_0DE2BA: the ceiling probe ----
    if (playerYPosLo_ >= kCeilingProbeMinimumY[heightIndex]) {
        scratch00E4_ = 0x01;
        const uint8_t tile = ProbeLevelTile(firstProbe, 0x00); // CODE_0DEAF7
        if (tile != kTile_Blank) {
            if (IsCoinTile(tile)) {
                CollectCoinTile(); // CODE_0DE323 -> CODE_0DE420
                return;
            }
            // Only while rising, and only once far enough into the tile.
            if (IsNegative(playerYSpeed_) && scratch04_ >= 0x04) {
                if (TileAtOrAboveBumpLimit(tile)) {
                    // CODE_0DE2ED
                    if (tile != kTile_HeadBumpSilent) {
                        soundCh1_ = kSound0060_HitHead;
                    }
                    playerYSpeed_ = 0x01;
                } else if (currentLevelType_ != 0 && timers0788_[0x04] == 0) { // $078C
                    BumpBlock(tile); // CODE_0DBC49; it does not stop the rise itself
                } else {
                    playerYSpeed_ = 0x01; // CODE_0DE2F6
                }
            }
        }
    }

    // ---- CODE_0DE2FA: the two floor probes ----
    if (playerYPosLo_ < 0xCF) {
        scratch00E4_ = 0x00;
        const uint8_t first = ProbeLevelTile(static_cast<uint8_t>(firstProbe + 1), 0x00);
        if (IsCoinTile(first)) {
            CollectCoinTile();
            return;
        }
        scratch00E4_ = 0x00;
        const uint8_t second = ProbeLevelTile(static_cast<uint8_t>(firstProbe + 2), 0x00);
        scratch00_ = second; // $00
        scratch01_ = first;  // $01
        uint8_t landed = first;
        bool haveTile = true;
        if (first == kTile_Blank) {
            if (second == kTile_Blank) {
                haveTile = false;
            } else {
                landed = second;
                if (IsCoinTile(landed)) {
                    CollectCoinTile();
                    return;
                }
            }
        }
        // CODE_0DE326
        if (haveTile && !TileAtOrAboveLandLimit(landed) && !IsNegative(playerYSpeed_)) {
            if (landed == kTile_Axe) {
                ReachedCastleAxe(); // CODE_0DE429
                return;
            }
            if (!IsClimbableTile(landed)) { // CODE_0DE336
                if (unknownRAM070E_ != 0) {
                    playerCurrentPhysicsType_ = 0x00; // CODE_0DE363
                } else if (scratch04_ >= 0x05) {
                    // Too far into the tile to be standing on it: this is
                    // a wall. `JMP CODE_0DE614`, so the push ends the whole
                    // routine -- the side probes do not run this frame.
                    // (SMB1's port went on into them until 2026-09-23.)
                    scratch00_ = movementDirection_;
                    PushPlayerOutOfWall();
                    return;
                } else {
                    // CODE_0DE34D: land.
                    StartSpringboard(landed);
                    playerYPosLo_ = static_cast<uint8_t>(playerYPosLo_ & 0xF0);
                    EnterPipeDownwards(); // CODE_0DE598
                    playerYSpeed_ = 0x00;
                    playerSubYSpeed_ = 0x00;
                    WriteRam(0x0284, 0x00);
                    playerCurrentPhysicsType_ = 0x00;
                }
            }
        }
    }

    // ---- CODE_0DE367: up to two pairs of side probes ----
    uint8_t probe = static_cast<uint8_t>(ReadRam(0x00EB) + 2);
    for (uint8_t remaining = 0x02; remaining != 0; --remaining) {
        scratch00_ = remaining; // $00, which the push reads as a direction
        ++probe;                // CODE_0DE36F
        WriteRam(0x00EB, probe);
        uint8_t tile = kTile_Blank;
        bool hit = false;
        if (playerYPosLo_ >= 0x20) {
            if (playerYPosLo_ >= 0xE4) {
                return; // CODE_0DE3AA
            }
            scratch00E4_ = 0x00;
            tile = ProbeLevelTile(probe, 0x01); // CODE_0DEAFB
            if (tile != kTile_Blank && tile != kTile_SideProbeSkipA && tile != kTile_SideProbeSkipB &&
                !TileAtOrAboveLandLimit(tile)) {
                hit = true;
            }
        }
        if (!hit) {
            // CODE_0DE391: the lower probe of the pair.
            probe = static_cast<uint8_t>(ReadRam(0x00EB) + 1);
            if (playerYPosLo_ < 0x08 || playerYPosLo_ >= 0xD0) {
                return; // CODE_0DE3AA
            }
            scratch00E4_ = 0x00;
            tile = ProbeLevelTile(probe, 0x01);
            if (tile == kTile_Blank) {
                continue; // `DEC $00 / BNE CODE_0DE36F`
            }
        }
        // CODE_0DE3AB
        if (IsClimbableTile(tile)) {
            return;
        }
        if (TileAtOrAboveLandLimit(tile)) {
            GrabFlagpole(tile); // CODE_0DE47C
            return;
        }
        // CODE_0DE3B8
        if (IsCoinTile(tile)) {
            CollectCoinTile();
            return;
        }
        if (IsSpringboardTile(tile)) {
            if (unknownRAM070E_ != 0) {
                return;
            }
            PushPlayerOutOfWall(); // CODE_0DE41A
            return;
        }
        // CODE_0DE3CA: walking right into the side of a pipe enters it.
        if (playerCurrentPhysicsType_ == 0x00 && playerFacingDirection_ == 0x01 &&
            (tile == kTile_SidePipeA || tile == kTile_SidePipeB)) {
            EnterPipeSideways();
            return;
        }
        PushPlayerOutOfWall(); // CODE_0DE41A
        return;
    }
}

// CODE_0DE3DE: the side-pipe entry the wall probe found.
void Game::EnterPipeSideways() {
    if (unknownRAM0256_ != 0 && ReadRam(0x009A) == 0) {
        soundCh1_ = kSound0060_IntoPipe;
        WriteRam(0x009A, kSound0060_IntoPipe);
        timers0788_[0x27] = 0x00; // StarPowerTimer
    }
    // CODE_0DE3F1
    unknownRAM0256_ = static_cast<uint8_t>(unknownRAM0256_ & 0xCF);
    if ((playerXPosLo_ & 0x0F) != 0) {
        playerWaitBeforeWarpingInPipe_ = kSidePipeWarpDelay[layer1XPosHi_ != 0 ? 1 : 0];
    }
    // CODE_0DE40B
    if (playerCurrentState_ == 0x08) {
        playerCurrentState_ = 0x02;
    }
}

// CODE_0DE598: holding Down on the seam between a pipe's two top tiles.
// $00 and $01 still hold the two floor probes' tiles.
void Game::EnterPipeDownwards() {
    if ((controllerUpDownHeld_ & kPad1_Down) == 0) {
        return;
    }
    if (scratch00_ != kTile_PipeSeamLeft || scratch01_ != kTile_PipeSeamRight) {
        return;
    }
    playerWaitBeforeWarpingInPipe_ = 0x30; // the USA arm; the E builds use $28
    playerCurrentState_ = 0x03;
    timers0788_[0x26] = 0x04; // HurtTimer $07AE
    timers0788_[0x27] = 0x00; // StarPowerTimer $07AF
    unknownRAM0256_ = 0x00;
    if (warpZoneActiveFlag_ != 0) {
        // The warp-zone flag indexes the world table directly -- SMB1 works
        // out which of three pipes this is from the player's X.
        const uint8_t x = static_cast<uint8_t>(warpZoneActiveFlag_ & 0x0F);
        if (currentWorld_ < 0x08 && !RandoWorld9AlwaysOpen()) {
            noWorld9Flag_ = 0x01; // warping from worlds 1-8 forfeits world 9 (unless the randomizer keeps it open)
        }
        // CODE_0DE5D4. The `LDX.w DATA_0EC499,y` here reads bank $0D (the
        // DBR) and is overwritten by the TYX after it; it has no effect.
        const uint8_t world = static_cast<uint8_t>(kWarpZoneWorlds[x] - 1);
        ReportLevelClear(); // not in the cartridge: a warp clears the level it leaves (Randomizer/Checks.h)
        currentWorld_ = world;
        const uint8_t relative = bus_.Read8(kROM_LevelData_LevelIDRelativePtrs + world);
        sublevelIDAndTileset_ = bus_.Read8(kROM_LevelData_LevelIDsAndTileset + relative);
        musicCh1_ = kLevelMusic_MusicFade;
        sublevelStartingScreen_ = 0x00;
        currentLevel_ = 0x00;
        currentLevelNumberDisplay_ = 0x00;
        // Not in the cartridge: a guest's warp zone is its level's way out.
        if (EndForeignLevel(ForeignResult::Cleared)) return;
        // Not in the cartridge: the warp's world is a randomizer slot, or a
        // content pack's (Options::levelEntry), so load the level that plays
        // there.
        RandoAbandonContent();
        if (RandoSlotLocked()) { // not in the cartridge: a warp to a locked world (Archipelago), saved as LoadLevelID does
            SaveGame();
            exitToShellRequested_ = exitToGameSelect_ = true;
        }
        if (RandoEnterSlot() || CampaignWarp(world) || options_.levelEntry) {
            sublevelIDAndTileset_ = ReadLevelIDByte();
        }
        triggeredScreenExitFlag_ = 0x00;
        ++canFindHidden1upFlag_;
        ++unknownRAM0757_;
        musicCh1_ = kLevelMusic_CopyOfMusicFade;
        unknownRAM0E1A_ = kLevelMusic_CopyOfMusicFade;
    }
    // CODE_0DE60D
    soundCh1_ = kSound0060_IntoPipe;
}

// CODE_0DE614: the player walked into a wall -- step them back out of it
// by a pixel, stop them, and mask off the direction they walked in with.
// $00 is the direction: 1 (right) against the right-hand wall, anything
// else the left.
void Game::PushPlayerOutOfWall() {
    if (guestTriggersOnly_) return; // not in the cartridge: a guest player's own (GuestPlayer.cpp)
    uint8_t maskBit;
    uint8_t step = 0x00;
    bool move = false;
    if (scratch00_ == 0x01) {
        maskBit = 0x01;
        if (!IsNegative(playerXSpeed_)) { // `CPY #$00 / BMI`
            step = 0xFF;
            move = true;
        }
    } else {
        // CODE_0DE627: `CPY #$01 / BPL skip` is a sign test of XSpeed - 1,
        // so a speed of 0 or $81-$FF moves the player and $01-$80 does not.
        maskBit = 0x02;
        if (IsNegative(static_cast<uint8_t>(playerXSpeed_ - 0x01))) {
            step = 0x01;
            move = true;
        }
    }
    if (move) {
        // CODE_0DE62F
        timers0788_[0x05] = 0x10; // $078D: hold the scroll still briefly
        playerXSpeed_ = 0x00;
        const uint8_t high = IsNegative(step) ? 0xFF : 0x00;
        scratch00_ = high; // `STY $00`
        bool carry = false;
        playerXPosLo_ = AddWithCarry(step, playerXPosLo_, carry);
        playerXPosHi_ = AddWithCarry(playerXPosHi_, high, carry);
    }
    // CODE_0DE64C
    enabledJoypadMask_ = static_cast<uint8_t>(enabledJoypadMask_ & static_cast<uint8_t>(~maskBit));
}

// CODE_0DE47C: the side probes found the flagpole (or a vine's top).
void Game::GrabFlagpole(uint8_t tile) {
    if (scratch04_ < 0x06 || scratch04_ >= 0x0A) {
        return; // CODE_0DE486
    }
    if (tile == kTile_FlagpoleTop || tile == kTile_FlagpoleShaft) {
        // CODE_0DE48F. Unlike SMB1, the player is not turned to face right.
        if (playerCurrentState_ != 0x05) {
            ++disableScrollingFlag_;
            if (playerCurrentState_ != 0x04) {
                RemoveSpritesOfID(kSpriteID_BulletBillLauncher);
                SpawnCastleTilesWithPriority(); // CODE_0E877D
                musicCh1_ = kLevelMusic_StopMusicCommand;
                soundCh1_ = kSound0060_GrabFlagpole;
                unknownRAM0713_ = static_cast<uint8_t>(kSound0060_GrabFlagpole >> 1);
                WriteRam(0x070F, playerYPosLo_);
                uint8_t index = 0x04;
                while (index != 0 && playerYPosLo_ < kFlagpoleScoreHeights[index]) {
                    --index;
                }
                // CODE_0DE4C5. The Lost Levels' flagpole 1-up: when the coin
                // count's tens and ones digits ($07DE/$07DF) and the timer's
                // ones digit ($07EB) are all the same, the flag awards index
                // 5 whatever the height.
                const uint8_t coinTens = ReadRam(0x07DE);
                if (coinTens == ReadRam(0x07DF) && coinTens == timerDigits_[2]) {
                    index = 0x05;
                }
                WriteRam(0x010F, index);
            }
            playerCurrentState_ = 0x04; // CODE_0DE4DA
        }
    } else if (tile == kTile_VineTop && playerYPosLo_ < 0x20) {
        // CODE_0DE4E0: the top of a vine.
        playerCurrentState_ = 0x01;
    }
    // CODE_0DE4EF
    playerCurrentPhysicsType_ = 0x03;
    playerXSpeed_ = 0x00;
    playerSubXSpeed_ = 0x00;
    const uint8_t screenX = ReadRam(0x03AE); // the vine sprite's screen X
    if (ReadRam(0x0398) != 0 && IsNegative(screenX) && screenX >= 0xF8) {
        // Snap to the vine the player is riding, through $E4/$E5.
        uint16_t vine = static_cast<uint16_t>(ReadRam(0x0223) | (ReadRam(0x0082) << 8));
        vine = static_cast<uint16_t>(vine + 7);
        scratch00E4_ = static_cast<uint8_t>(vine & 0xFF);
        scratch00E5_ = static_cast<uint8_t>(vine >> 8);
        playerXPosLo_ = scratch00E4_;
        playerXPosHi_ = scratch00E5_;
        playerFacingDirection_ = 0x02;
        return;
    }
    // CODE_0DE52C: snap to the tile the probe hit.
    if (static_cast<uint8_t>(playerXPosLo_ - unknownRAM071C_) < 0x10) {
        playerFacingDirection_ = 0x02;
    }
    // CODE_0DE53C: `DATA_0DE473-$01,y` with Y = the facing (1 or 2).
    const uint8_t index = static_cast<uint8_t>((playerFacingDirection_ - 1) & 0x01);
    playerXPosLo_ = static_cast<uint8_t>((scratch06_ << 4) + kFlagpoleXDisplacement[index]);
    if (scratch06_ == 0) {
        playerXPosHi_ = static_cast<uint8_t>(unknownRAM071B_ + kFlagpoleXPage[index]);
    }
}

// CODE_0DE420: a coin was touched -- erase it and score it.
void Game::CollectCoinTile() {
    if (guestTriggersOnly_) return; // not in the cartridge: a guest player's own (GuestPlayer.cpp)
    if (GuestPlayerEngineCoin()) return; // not in the cartridge: a guest player engine reports it (SmbPlayerGuest.inc)
    ReportPickup(Randomizer::CheckKind::Coin, lastProbeColumn_, lastProbeRow_); // not in the cartridge
    EraseCollidedTile();
    ++unknownRAM0748_;
    GivePlayerCoin(); // JMP CODE_0DBAFF
}

// CODE_0DE46A: blank the tile the probe just read and queue the stripe
// that pushes the change into VRAM.
void Game::EraseCollidedTile() {
    const uint16_t pointer = static_cast<uint16_t>(scratch06_ | (scratch07_ << 8));
    WriteRam(static_cast<uint16_t>(pointer + scratch02_), kTile_Blank);
    QueueErasedTileStripe(); // JMP CODE_0D9046
}

// CODE_0DE429: the player walked into the axe at the end of a castle.
void Game::ReachedCastleAxe() {
    ReportLevelClear(); // not in the cartridge: the check catalogue (Randomizer/Checks.h)
    // Not in the cartridge: the cutscene is the randomizer's slot's -- Toad,
    // or Peach and an ending only in the 8-4 and D-4 slots.
    RandoLeaveToSlot(0);
    CampaignAtAxe(); // not in the cartridge: and a pack's campaign world's (Campaign.cpp)
    currentState_ = 0x00;
    gameMode_ = 0x02; // the cutscene
    if (bus_.Read8(0x2142) != kLevelMusic_PassedBoss) {
        musicCh1_ = kLevelMusic_StopMusicCommand;
    }
    playerXSpeed_ = 0x18;
    // CODE_0DE444: every live Bowser is redrawn once more, at a screen
    // position computed here rather than by the draw engine -- the axe
    // has already stopped the sprite loop for this frame.
    for (uint8_t x = 0; x < 0x09; ++x) {
        if (SlotRead(kRAM_NorSpr_SpriteID, x) != kSpriteID_Bowser) {
            continue;
        }
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, x) != 0x01) {
            continue;
        }
        SlotWrite(kTblScreenXLo, 0x01,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, x) - layer1XPosLo_));
        SlotWrite(kTblScreenY, 0x01, SlotRead(kRAM_NorSpr_YPosLo, x));
        DrawBowser(x); // CODE_0FD73D
    }
    EraseCollidedTile(); // falls into CODE_0DE46A
}

// ---------------------------------------------------------------------------
// The single-block stripe writer: CODE_0D9046 / CODE_0D9061 / CODE_0D9094.
// ---------------------------------------------------------------------------

// CODE_0D9046: the tile just became blank. `x` is whatever X holds,
// which CODE_0D9094 parks in $00.
void Game::QueueErasedTileStripe(uint8_t x) {
    BufferChangedBlockStripe(0x03, x);
    stripeImageToUpload_ = 0x06;
    AdvanceStripeIndex(); // JMP CODE_0D9085
}

// CODE_0D9061 / CODE_0D9063: a bumped block is settling back; which of
// the four tile groups it shows depends on what it turned into.
void Game::QueueRevertedBlockStripe(uint8_t tile, uint8_t x) {
    uint8_t group = 0x03;
    if (tile != kTile_Blank) {
        group = 0x00;
        if (tile != kTile_RevertGroup0A && tile != kTile_RevertGroup0B) {
            group = 0x01;
            if (tile != kTile_RevertGroup1A && tile != kTile_RevertGroup1B) {
                group = 0x02;
            }
        }
    }
    BufferChangedBlockStripe(group, x);
    AdvanceStripeIndex();
}

// CODE_0D9094: write the two 8-byte stripe entries (the top and bottom
// halves of one 2x2 metatile) plus a terminator, using the buffer pointer
// in $06 and the row in $02 that the probe left behind. `x` is the X
// register the routine saves in $00 and restores -- 0 from the collision
// code, the bounce slot from the block revert.
void Game::BufferChangedBlockStripe(uint8_t group, uint8_t x) {
    scratch00_ = x;
    // `LDY $1700 / INY` in 8-bit index mode: the low byte of the index,
    // plus one, wrapping at $FF.
    const uint8_t y = static_cast<uint8_t>(bus_.Read8(kStripeImageUploadIndex) + 1);
    scratch01_ = y;
    scratch03_ = (scratch06_ >= 0xD0) ? 0x04 : 0x00;
    const uint8_t rowPlusStatusBar = static_cast<uint8_t>(scratch02_ + 0x20);
    const uint16_t address = static_cast<uint16_t>((rowPlusStatusBar << 2) + ((scratch06_ & 0x0F) << 1) +
                                                   (scratch03_ << 8));
    scratch04_ = static_cast<uint8_t>(address & 0xFF);
    scratch05_ = static_cast<uint8_t>(address >> 8);
    BufferStripeAtAddress(address, group, y);
}

// CODE_0D90C6: the half of the writer that takes the tilemap word already
// in $04/$05 and the index in Y. Entries go at $1701,y.
void Game::BufferStripeAtAddress(uint16_t address, uint8_t group, uint8_t y) {
    const uint16_t swapped = static_cast<uint16_t>((address << 8) | (address >> 8)); // XBA

    const uint32_t base = kStripeImageUploadIndex + 1 + y;
    auto put = [&](uint32_t offset, uint16_t value) {
        bus_.Write8(base + offset, static_cast<uint8_t>(value & 0xFF));
        bus_.Write8(base + offset + 1, static_cast<uint8_t>(value >> 8));
    };
    const uint16_t* tiles = kChangedBlockTiles[group & 0x03];
    put(0x00, swapped);
    put(0x08, static_cast<uint16_t>(swapped + 0x2000));
    put(0x02, 0x0300);
    put(0x0A, 0x0300);
    put(0x04, tiles[0]);
    put(0x06, tiles[1]);
    put(0x0C, tiles[2]);
    put(0x0E, tiles[3]);
    put(0x10, 0xFFFF);
}

// CODE_0D9085: the 16-bit index moves on by one entry pair.
void Game::AdvanceStripeIndex() {
    bus_.Write16(kStripeImageUploadIndex,
                 static_cast<uint16_t>(bus_.Read16(kStripeImageUploadIndex) + 0x0010));
}

} // namespace Games::SMBLL
