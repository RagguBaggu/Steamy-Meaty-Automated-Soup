// SMB1_HandlePlayerLevelCollision (line 14698) and everything it reaches:
// the tile probes against the $0500 Map16 buffer, the ground/ceiling/wall
// responses, coins, pipes, springboards and the flagpole, plus the
// single-block stripe writer (CODE_0393CE) that pushes a changed tile
// back into VRAM.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.
// Direct page is $0000 here, so a `.b $xx` operand is $00xx.
//
// A note on the two threshold tables: DATA_03E6F7 and DATA_03E702 are
// compared with CMP, so the routines below are named after the
// comparison rather than after a guess at what "solid" means. Each call
// site branches on the carry exactly the way the original does.

#include "Games/SMB1/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Randomizer/Checks.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

// DATA_03EB3F (line 16024): the probe index each player size starts at.
constexpr uint8_t kFirstProbeBySize[3] = {0x00, 0x07, 0x0E};

// DATA_03EB42 / DATA_03EB5E (line 16030): per probe, the X and Y
// displacement from the player's position. Both verified byte-exact
// against rom/ at their label addresses.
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

// DATA_03E307 (line 14694): the lowest Y the ceiling probe runs at, per
// player size (+1 when ducking).
constexpr uint8_t kCeilingProbeMinimumY[2] = {0x20, 0x10};

// DATA_03E6F7 / DATA_03E702: per tile class (the tile's top two bits),
// the values CODE_03E6FB and CODE_03E706 compare the tile against.
constexpr uint8_t kBumpLimit[4] = {0x14, 0x64, 0x8C, 0xFC};
constexpr uint8_t kLandLimit[4] = {0x28, 0x77, 0x8E, 0xFE};

// DATA_03E4C6: how long walking into a side pipe takes, by screen.
constexpr uint8_t kSidePipeWarpDelay[2] = {0x34, 0x34};

// CODE_03E526's flagpole tables.
constexpr uint8_t kFlagpoleXDisplacement[2] = {0xF9, 0x07};  // DATA_03E51D
constexpr uint8_t kFlagpoleXPage[2] = {0xFF, 0x00};          // DATA_03E51F
constexpr uint8_t kFlagpoleScoreHeights[5] = {0x18, 0x22, 0x50, 0x68, 0x90}; // DATA_03E521

// DATA_039360 (line 2769), USA at $039353 (the -13 region of bank $03,
// located by signature against rom/): per changed-block group, the four
// tiles of the 2x2 metatile it becomes.
constexpr uint16_t kChangedBlockTiles[4][4] = {
    {0x0C45, 0x0C45, 0x0C47, 0x0C47}, // 00
    {0x0C47, 0x0C47, 0x0C47, 0x0C47}, // 01
    {0x0C57, 0x0C58, 0x0C59, 0x0C5A}, // 02
    {0x0024, 0x0024, 0x0024, 0x0024}, // 03 blank
};

// RAM_SMB1_Level_LevelDataMap16Lo: the two-screen metatile buffer the
// probes read. CODE_03ACF6 picks between its two screen halves.
constexpr uint16_t kMap16Buffer = 0x0500;

// DATA_0390E5, USA at $0390D8 (the -13 region): the warp-zone worlds,
// three sets of four. Shared with LevelText.cpp's own copy of the name.
constexpr uint32_t kROM_WarpZoneWorlds = 0x0390D8;

inline bool IsNegative(uint8_t v) { return (v & 0x80) != 0; }

// AddWithCarry lives in Constants.h.

} // namespace

// ---------------------------------------------------------------------------
// CODE_03EB83 (line 16053): read the Map16 tile at probe `probe`.
// `horizontal` picks which coordinate's low nibble is reported in $04 (0
// = the Y position, for the vertical probes; 1 = the X position, for the
// side probes) -- CODE_03EB7A/CODE_03EB7B enter with 0, CODE_03EB7F with
// 1. Leaves the buffer pointer in $06/$07 and the row offset in $02 so
// the caller can write the tile back.
// ---------------------------------------------------------------------------

uint8_t Game::ProbeLevelTile(uint8_t probe, uint8_t horizontal, uint8_t slot) {
    // Every position read here is `,x`: the player is slot 0, but
    // CODE_03EB2E probes the level with a fireball's slot ($0B/$0C).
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
    const uint16_t column = static_cast<uint16_t>((((xHigh & 0x01) << 8) | xLow) >> 4);

    // CODE_03ACF6: screen 1's half of the buffer starts $D0 in.
    const uint16_t pointer = static_cast<uint16_t>(kMap16Buffer + (column >= 0x10 ? 0xD0 : 0x00) +
                                                   (column & 0x0F));
    scratch06_ = static_cast<uint8_t>(pointer & 0xFF);
    scratch07_ = static_cast<uint8_t>(pointer >> 8);

    // The probe's Y, rounded down to a metatile row, minus the two rows
    // the status bar occupies.
    const uint8_t row = static_cast<uint8_t>(
        ((yPosLo + kProbeYDisplacement[probe % 28]) & 0xF0) - 0x20);
    scratch02_ = row;
    lastProbeColumn_ = (xHigh << 4) | (xLow >> 4); // not in the cartridge: the check catalogue's key
    lastProbeRow_ = row >> 4;
    uint8_t tile = ReadRam(static_cast<uint16_t>(pointer + row));
    scratch03_ = tile;

    scratch04_ = static_cast<uint8_t>((horizontal != 0 ? xPosLo : yPosLo) & 0x0F);
    // Climbable tiles only count for the caller that asked for them.
    if (scratch00E4_ == 0 && (tile == 0x62 || tile == 0x63)) {
        scratch03_ = 0x00;
    }
    return scratch03_;
}

// CODE_03E71D: a tile's class is its top two bits.
uint8_t Game::TileClass(uint8_t tile) { return static_cast<uint8_t>(tile >> 6); }

// CODE_03E6FB / CODE_03E706: the two CMPs, reported as their carry.
bool Game::TileAtOrAboveBumpLimit(uint8_t tile) { return tile >= kBumpLimit[TileClass(tile)]; }
bool Game::TileAtOrAboveLandLimit(uint8_t tile) { return tile >= kLandLimit[TileClass(tile)]; }

// CODE_03E70D: a coin also asks for its sound the moment it is seen.
bool Game::IsCoinTile(uint8_t tile) {
    if (tile != 0xE9 && tile != 0xEA) {
        return false;
    }
    soundCh3_ = kSound0063_Coin;
    return true;
}

// CODE_03E5FA / CODE_03E61A
bool Game::IsClimbableTile(uint8_t tile) { return tile == 0x62 || tile == 0x63; }
bool Game::IsSpringboardTile(uint8_t tile) { return tile == 0x6F || tile == 0x70; }

// CODE_03E601: landing on a springboard.
void Game::StartSpringboard(uint8_t tile) {
    if (!IsSpringboardTile(tile)) {
        return;
    }
    currentGravity_ = 0x70;
    unknownRAM06DB_ = 0xF9;
    timers0788_[0x06] = 0x03; // $078E
    unknownRAM070E_ = 0x01;
}

// ---------------------------------------------------------------------------
// SMB1_HandlePlayerLevelCollision (line 14698).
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

    // CODE_03E33E: which probe set this size and pose uses.
    uint8_t sizeIndex = 0x02;
    if (playerIsDuckingFlag_ == 0 && playerCurrentSize_ == 0) {
        sizeIndex = (underwaterLevelFlag_ != 0) ? 0x01 : 0x00;
    }
    const uint8_t firstProbe = kFirstProbeBySize[sizeIndex];
    WriteRam(0x00EB, firstProbe);

    const uint8_t heightIndex =
        static_cast<uint8_t>(playerCurrentSize_ + (playerIsDuckingFlag_ != 0 ? 1 : 0));

    // ---- CODE_03E360: the ceiling probe ----
    if (playerYPosLo_ >= kCeilingProbeMinimumY[heightIndex & 0x01]) {
        scratch00E4_ = 0x01;
        const uint8_t tile = ProbeLevelTile(firstProbe, 0x00); // CODE_03EB7B
        if (tile != 0) {
            if (IsCoinTile(tile)) {
                CollectCoinTile();
                return;
            }
            // Only while rising, and only once far enough into the tile.
            if (IsNegative(playerYSpeed_) && scratch04_ >= 0x04) {
                if (TileAtOrAboveBumpLimit(tile)) {
                    // CODE_03E393
                    if (tile != 0x2A) {
                        soundCh1_ = kSound0060_HitHead;
                    }
                    playerYSpeed_ = 0x01;
                } else if (currentLevelType_ != 0 && timers0788_[0x04] == 0) {
                    BumpBlock(tile); // CODE_03BE7D; it does not stop the rise itself
                } else {
                    playerYSpeed_ = 0x01; // CODE_03E39C
                }
            }
        }
    }

    // ---- CODE_03E3A0: the two floor probes ----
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
        if (first == 0) {
            if (second == 0) {
                haveTile = false;
            } else {
                landed = second;
                if (IsCoinTile(landed)) {
                    CollectCoinTile();
                    return;
                }
            }
        }
        // CODE_03E3CC
        if (haveTile && !TileAtOrAboveLandLimit(landed) && !IsNegative(playerYSpeed_)) {
            if (landed == 0xFD) {
                ReachedCastleAxe();
                return;
            }
            if (!IsClimbableTile(landed)) {
                if (unknownRAM070E_ != 0) {
                    playerCurrentPhysicsType_ = 0x00; // CODE_03E40B
                } else if (scratch04_ >= 0x05) {
                    // Too far into the tile to be standing on it: this is
                    // a wall, so push the player back out of it. The ROM's
                    // `JMP CODE_03E6B5` ends the whole routine there -- the
                    // side probes do not run this frame. Until 2026-09-23
                    // the port went on into them; found porting SMBLL's
                    // identical CODE_0DE336.
                    scratch00_ = movementDirection_;
                    PushPlayerOutOfWall();
                    return;
                } else {
                    // CODE_03E3F3: land.
                    StartSpringboard(landed);
                    playerYPosLo_ = static_cast<uint8_t>(playerYPosLo_ & 0xF0);
                    EnterPipeDownwards();
                    playerYSpeed_ = 0x00;
                    playerSubYSpeed_ = 0x00;
                    unknownRAM0284_ = 0x00;
                    playerCurrentPhysicsType_ = 0x00;
                }
            }
        }
    }

    // ---- CODE_03E40F: up to two pairs of side probes ----
    uint8_t probe = static_cast<uint8_t>(ReadRam(0x00EB) + 2);
    for (uint8_t remaining = 0x02; remaining != 0; --remaining) {
        scratch00_ = remaining; // $00, which CODE_03E4C2 pushes the player by
        ++probe;                // CODE_03E417
        WriteRam(0x00EB, probe);
        uint8_t tile = 0x00;
        bool hit = false;
        if (playerYPosLo_ >= 0x20) {
            if (playerYPosLo_ >= 0xE4) {
                return; // CODE_03E452
            }
            scratch00E4_ = 0x00;
            tile = ProbeLevelTile(probe, 0x01); // CODE_03EB7F
            if (tile != 0 && tile != 0x20 && tile != 0x75 && !TileAtOrAboveLandLimit(tile)) {
                hit = true;
            }
        }
        if (!hit) {
            // CODE_03E439: the lower probe of the pair.
            probe = static_cast<uint8_t>(ReadRam(0x00EB) + 1);
            if (playerYPosLo_ < 0x08 || playerYPosLo_ >= 0xD0) {
                return; // CODE_03E452
            }
            scratch00E4_ = 0x00;
            tile = ProbeLevelTile(probe, 0x01);
            if (tile == 0) {
                continue; // back to CODE_03E417 with the next pair
            }
        }
        // CODE_03E453
        if (IsClimbableTile(tile)) {
            return;
        }
        if (TileAtOrAboveLandLimit(tile)) {
            GrabFlagpole(tile); // CODE_03E526
            return;
        }
        // CODE_03E460
        if (IsCoinTile(tile)) {
            CollectCoinTile();
            return;
        }
        if (IsSpringboardTile(tile)) {
            if (unknownRAM070E_ != 0) {
                return;
            }
            PushPlayerOutOfWall(); // CODE_03E4C2
            return;
        }
        // CODE_03E472: walking right into the side of a pipe enters it.
        if (playerCurrentPhysicsType_ == 0x00 && playerFacingDirection_ == 0x01 &&
            (tile == 0x76 || tile == 0x23)) {
            EnterPipeSideways();
            return;
        }
        PushPlayerOutOfWall(); // CODE_03E4C2
        return;
    }
}

// CODE_03E486: the side-pipe entry the wall probe found.
void Game::EnterPipeSideways() {
    if (unknownRAM0256_ != 0 && unknownRAM009A_ == 0) {
        soundCh1_ = kSound0060_IntoPipe;
        unknownRAM009A_ = kSound0060_IntoPipe;
        timers0788_[0x27] = 0x00; // StarPowerTimer
    }
    unknownRAM0256_ = static_cast<uint8_t>(unknownRAM0256_ & 0xCF);
    if ((playerXPosLo_ & 0x0F) != 0) {
        playerWaitBeforeWarpingInPipe_ = kSidePipeWarpDelay[layer1XPosHi_ != 0 ? 1 : 0];
    }
    // CODE_03E4B3
    if (playerCurrentState_ == 0x08) {
        playerCurrentState_ = 0x02;
    }
}

// CODE_03E625: holding Down on the seam between a pipe's two top tiles.
// $00 and $01 still hold the two floor probes' tiles.
void Game::EnterPipeDownwards() {
    if ((controllerUpDownHeld_ & kPad1_Down) == 0) {
        return;
    }
    if (scratch00_ != 0x15 || scratch01_ != 0x14) {
        return;
    }
    playerWaitBeforeWarpingInPipe_ = 0x30;
    playerCurrentState_ = 0x03;
    timers0788_[0x26] = 0x04; // HurtTimer
    timers0788_[0x27] = 0x00; // StarPowerTimer
    unknownRAM0256_ = 0x00;
    if (warpZoneActiveFlag_ != 0) {
        if (warpZoneActiveFlag_ < 0x04) {
            // CODE_03E64F: which of the three warp-zone sets this is.
            uint8_t set = 0x04;
            if (currentWorld_ != 0) {
                set = 0x05;
                if (static_cast<uint8_t>(currentLevelType_ - 1) == 0) {
                    set = 0x06;
                }
            }
            warpZoneActiveFlag_ = set;
        }
        // CODE_03E668: which of the set's three pipes was entered.
        uint8_t index = static_cast<uint8_t>((warpZoneActiveFlag_ & 0x03) << 2);
        if (playerXPosLo_ >= 0x60) {
            ++index;
            if (playerXPosLo_ >= 0xA0) {
                ++index;
            }
        }
        const uint8_t world = static_cast<uint8_t>(bus_.Read8(kROM_WarpZoneWorlds + index) - 1);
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
        rando_[0].inContent = false;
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
    // CODE_03E6AF
    soundCh1_ = kSound0060_IntoPipe;
}

// CODE_03E6B5: the player walked into a wall -- step them back out of it
// by a pixel, stop them, and mask off the direction they walked in with.
void Game::PushPlayerOutOfWall() {
    if (guestTriggersOnly_) return; // not in the cartridge: a guest player's own (GuestPlayer.cpp)
    uint8_t maskBit;
    uint8_t step = 0x00;
    bool move = false;
    if (scratch00_ == 0x01) {
        maskBit = 0x01;
        if (!IsNegative(playerXSpeed_)) {
            step = 0xFF;
            move = true;
        }
    } else {
        // CODE_03E6C8: `CPY #$01 / BPL skip` is a sign test of XSpeed - 1,
        // so 0 and $81-$FF move the player and $01-$80 do not. This was
        // `XSpeed == 0 || negative` until 2026-09-23, which also moved $80.
        maskBit = 0x02;
        if (IsNegative(static_cast<uint8_t>(playerXSpeed_ - 0x01))) {
            step = 0x01;
            move = true;
        }
    }
    if (move) {
        timers0788_[0x05] = 0x10; // $078D: hold the scroll still briefly
        playerXSpeed_ = 0x00;
        const uint8_t high = IsNegative(step) ? 0xFF : 0x00;
        scratch00_ = high; // `STY $00`
        bool carry = false;
        playerXPosLo_ = AddWithCarry(step, playerXPosLo_, carry);
        playerXPosHi_ = AddWithCarry(playerXPosHi_, high, carry);
    }
    // CODE_03E6ED
    enabledJoypadMask_ = static_cast<uint8_t>(enabledJoypadMask_ & static_cast<uint8_t>(~maskBit));
}

// CODE_03E526: the side probes found the flagpole (or a vine's top).
void Game::GrabFlagpole(uint8_t tile) {
    if (scratch04_ < 0x06 || scratch04_ >= 0x0A) {
        return; // CODE_03E530
    }
    if (tile == 0x28 || tile == 0x29) {
        // CODE_03E539
        if (playerCurrentState_ == 0x05) {
            // already walking into the castle; fall through to the tail
        } else {
            playerFacingDirection_ = 0x01;
            ++disableScrollingFlag_;
            if (playerCurrentState_ != 0x04) {
                RemoveSpritesOfID(kSpriteID_BulletBillLauncher);
                SpawnCastleTilesWithPriority();
                musicCh1_ = kLevelMusic_StopMusicCommand;
                soundCh1_ = kSound0060_GrabFlagpole;
                unknownRAM0713_ = static_cast<uint8_t>(kSound0060_GrabFlagpole >> 1);
                unknownRAM070F_ = playerYPosLo_;
                uint8_t index = 0x04;
                while (index != 0 && playerYPosLo_ < kFlagpoleScoreHeights[index]) {
                    --index;
                }
                goalFlagScoreAmountIndex_ = index;
            }
            playerCurrentState_ = 0x04; // CODE_03E577
        }
    } else if (tile == 0x2A && playerYPosLo_ < 0x20) {
        // CODE_03E57E: the top of a vine.
        playerCurrentState_ = 0x01;
    }
    // CODE_03E58D
    playerCurrentPhysicsType_ = 0x03;
    playerXSpeed_ = 0x00;
    playerSubXSpeed_ = 0x00;
    const uint8_t screenX = ReadRam(0x03AE); // the vine sprite's screen X
    if (ReadRam(0x0398) != 0 && IsNegative(screenX) && screenX >= 0xF8) {
        // CODE_03E5AF: snap to the vine the player is riding.
        // The sum goes through $E4/$E5, which the ROM leaves holding it.
        uint16_t vine = static_cast<uint16_t>(ReadRam(0x0223) | (ReadRam(0x0082) << 8));
        vine = static_cast<uint16_t>(vine + 7);
        scratch00E4_ = static_cast<uint8_t>(vine & 0xFF);
        scratch00E5_ = static_cast<uint8_t>(vine >> 8);
        playerXPosLo_ = scratch00E4_;
        playerXPosHi_ = scratch00E5_;
        playerFacingDirection_ = 0x02;
        return;
    }
    // CODE_03E5CC: snap to the tile the probe hit.
    if (static_cast<uint8_t>(playerXPosLo_ - unknownRAM071C_) < 0x10) {
        playerFacingDirection_ = 0x02;
    }
    const uint8_t index = static_cast<uint8_t>((playerFacingDirection_ - 1) & 0x01);
    playerXPosLo_ = static_cast<uint8_t>((scratch06_ << 4) + kFlagpoleXDisplacement[index]);
    if (scratch06_ == 0) {
        playerXPosHi_ = static_cast<uint8_t>(unknownRAM071B_ + kFlagpoleXPage[index]);
    }
}

// CODE_03E4C8: a coin was touched -- erase it and score it.
void Game::CollectCoinTile() {
    if (guestTriggersOnly_) return; // not in the cartridge: a guest player's own (GuestPlayer.cpp)
    if (GuestPlayerEngineCoin()) return; // not in the cartridge: a guest player engine reports it (SmbPlayerGuest.inc)
    ReportPickup(Randomizer::CheckKind::Coin, lastProbeColumn_, lastProbeRow_); // not in the cartridge
    EraseCollidedTile();
    ++unknownRAM0748_;
    GivePlayerCoin();
}

// CODE_03E514: blank the tile the probe just read and queue the stripe
// that pushes the change into VRAM.
void Game::EraseCollidedTile() {
    const uint16_t pointer = static_cast<uint16_t>(scratch06_ | (scratch07_ << 8));
    WriteRam(static_cast<uint16_t>(pointer + scratch02_), 0x00);
    QueueErasedTileStripe();
}

// CODE_03E4D1: the player walked into the axe at the end of a castle.
void Game::ReachedCastleAxe() {
    ReportLevelClear(); // not in the cartridge: the check catalogue (Randomizer/Checks.h)
    // Not in the cartridge: the cutscene is the randomizer's slot's -- Toad,
    // or Peach and the ending only in the eighth world's castle slot.
    RandoLeaveToSlot(0);
    CampaignAtAxe(); // not in the cartridge: and a pack's campaign world's (Campaign.cpp)
    currentState_ = 0x00;
    gameMode_ = 0x02; // the cutscene
    if (bus_.Read8(0x2142) != kLevelMusic_PassedBoss) {
        musicCh1_ = kLevelMusic_StopMusicCommand;
    }
    playerXSpeed_ = 0x18;
    // CODE_03E4EE: every live Bowser is redrawn once more, at a screen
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
        DrawBowser(x); // SMB1_BowserGFXRt
    }
    EraseCollidedTile();
}

// ---------------------------------------------------------------------------
// The single-block stripe writer: CODE_039380 / CODE_03939B / CODE_0393CE.
// ---------------------------------------------------------------------------

// CODE_039380: the tile just became blank. `x` is whatever X holds, which
// CODE_0393CE parks in $00.
void Game::QueueErasedTileStripe(uint8_t x) {
    BufferChangedBlockStripe(0x03, x);
    stripeImageToUpload_ = 0x06;
    AdvanceStripeIndex();
}

// CODE_03939B / CODE_03939D: a bumped block is settling back; which of
// the four tile groups it shows depends on what it turned into.
void Game::QueueRevertedBlockStripe(uint8_t tile, uint8_t x) {
    uint8_t group = 0x03;
    if (tile != 0x00) {
        group = 0x00;
        if (tile != 0x5B && tile != 0x51) {
            group = 0x01;
            if (tile != 0x60 && tile != 0x52) {
                group = 0x02;
            }
        }
    }
    BufferChangedBlockStripe(group, x);
    AdvanceStripeIndex();
}

// CODE_0393CE: write the two 8-byte stripe entries (the top and bottom
// halves of one 2x2 metatile) plus a terminator, using the buffer
// pointer in $06 and the row in $02 that the probe left behind. The
// original indexes the table with the low byte of the stripe index only.
// It also leaves X in $00, the index in $01, the page in $03 and the
// address in $04/$05, none of which the port wrote until 2026-09-23.
void Game::BufferChangedBlockStripe(uint8_t group, uint8_t x) {
    scratch00_ = x;
    scratch01_ = static_cast<uint8_t>((StripeIndex() & 0xFF) + 1);
    scratch03_ = (scratch06_ >= 0xD0) ? 0x04 : 0x00;
    const uint8_t rowPlusStatusBar = static_cast<uint8_t>(scratch02_ + 0x20);
    uint16_t address = static_cast<uint16_t>((rowPlusStatusBar << 2) +
                                             ((scratch06_ & 0x0F) << 1));
    address = static_cast<uint16_t>(address + (scratch03_ << 8));
    scratch04_ = static_cast<uint8_t>(address & 0xFF);
    scratch05_ = static_cast<uint8_t>(address >> 8);
    BufferStripeAtAddress(address, group);
}

// CODE_039400: the half of the writer that takes the tilemap word it has
// been handed. The bridge destruction jumps straight in here with an
// address of its own.
void Game::BufferStripeAtAddress(uint16_t address, uint8_t group) {
    const uint16_t swapped = static_cast<uint16_t>((address << 8) | (address >> 8)); // XBA

    // Both callers enter with `LDY $1700 / INY` in 8-bit index mode, and
    // the entries go at $1701,y: the low byte plus one, wrapping at $FF.
    // `$1702 + lo` agreed everywhere but that wrap.
    const uint8_t y = static_cast<uint8_t>((StripeIndex() & 0xFF) + 1);
    const uint32_t base = kStripeImageUploadTable - 1 + y;
    auto put = [&](uint32_t offset, uint16_t value) {
        bus_.Write8(base + offset, static_cast<uint8_t>(value & 0xFF));
        bus_.Write8(base + offset + 1, static_cast<uint8_t>(value >> 8));
    };
    const uint16_t* tiles = kChangedBlockTiles[group & 0x03];
    put(0x00, swapped);
    put(0x02, 0x0300);
    put(0x04, tiles[0]);
    put(0x06, tiles[1]);
    put(0x08, static_cast<uint16_t>(swapped + 0x2000));
    put(0x0A, 0x0300);
    put(0x0C, tiles[2]);
    put(0x0E, tiles[3]);
    put(0x10, 0xFFFF);
}

// CODE_0393BF
void Game::AdvanceStripeIndex() {
    SetStripeIndex(static_cast<uint16_t>(StripeIndex() + 0x0010));
}

} // namespace Games::SMB1
