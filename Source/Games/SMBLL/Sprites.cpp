// CODE_0DC250 (line 13510) and the rest of the normal-sprite engine's
// spine: deciding whether a slot spawns something or runs something, the
// sprite-list parser that feeds it, the two dispatch tables, the shared
// per-frame service chain every ID $00-$14 runs, and the routine that
// erases a slot again.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
//
// **From SMB1's Sprites.cpp**, after auditing that file against SMB1's
// listing (it matched, bar the scratch bytes). SMBLL's deltas:
//   - the castle mazes have twelve checkpoints and a per-checkpoint count
//     of rooms to get right (DATA_0DC298), in place of SMB1's "world 7
//     counts three" special case; the right way always bumps $06D9;
//   - only a power-up may spawn into slots 5 and up (`CPX #$05`, SMB1
//     `#$08`);
//   - spawning Bowser runs CODE_0DDB63 (in the two final castles it bumps
//     $0201 and clears $0F4C), spawning Peach/Toad clears $0F4A;
//   - a sublevel-change entry ignores its world byte in world 9, and
//     otherwise compares it plus 9 in hard mode (CODE_0DC4A7), because
//     worlds A-D reuse the data of 1-4;
//   - ID $04 is not SMB1's stationary green Koopa but the Lost Levels'
//     red Piranha Plant: CODE_0DCA79's initialization and CODE_0DAB1F's
//     rise-and-sink as its main.
// The per-enemy halves of both dispatch tables are later M3 units.

#include "Games/SMBLL/Game.h"
#include "Randomizer/Catalog.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// Every table here was byte-checked against rom/ on 2026-09-23.

// DATA_0DC274 / DATA_0DC280 / DATA_0DC28C / DATA_0DC298: the twelve maze
// checkpoints -- the world, the screen inside it, the Y the player has to
// be standing at to be going the right way, and how many rooms in a row
// have to be got right.
constexpr uint8_t kLoopCheckWorld[12] = {0x02, 0x02, 0x02, 0x02, 0x05, 0x05,
                                         0x05, 0x05, 0x06, 0x07, 0x07, 0x04};
constexpr uint8_t kLoopCheckScreen[12] = {0x03, 0x05, 0x08, 0x09, 0x03, 0x06,
                                          0x07, 0x0A, 0x05, 0x05, 0x0B, 0x05};
constexpr uint8_t kLoopCheckPlayerY[12] = {0xB0, 0xB0, 0x40, 0x30, 0xB0, 0x30,
                                           0xB0, 0xB0, 0xF0, 0xF0, 0xB0, 0xF0};
constexpr uint8_t kLoopCheckRoomsNeeded[12] = {0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
                                               0x02, 0x02, 0x01, 0x01, 0x01, 0x01};

// DATA_0EC4E0 (line 26929): the object-stream index each maze restarts its
// level data from.
constexpr uint8_t kLoopRestartLevelDataIndex[12] = {0x15, 0x15, 0x6F, 0x6F, 0x18, 0x18,
                                                    0x45, 0x45, 0x08, 0x1A, 0x83, 0x08};

// CODE_0DC587's USA arm: a walking enemy's starting X speed, normal then
// hard mode.
constexpr uint8_t kWalkingEnemyXSpeed[2] = {0xF8, 0xF4};

// DATA_0DCD67 / DATA_0DCD6B: the per-state X-speed bias CODE_0DCE54 adds
// before moving a walker, and the speed a stomped shell wakes up at.
constexpr uint8_t kWalkerSpeedBias[4] = {0x00, 0xE8, 0x00, 0x18};
constexpr uint8_t kWokenShellXSpeed[4] = {0x08, 0xF8, 0x0C, 0xF4};

// CODE_0DBF06 / CODE_0DBF37's USA arm: a walker's fall acceleration (a
// kicked shell falls slower) and the speed it is clamped at.
constexpr uint8_t kWalkerGravity = 0x3D;
constexpr uint8_t kShellGravity = 0x20;
constexpr uint8_t kWalkerMaxFallSpeed = 0x03;

// The world index CODE_0DC46A treats as "any world": world 9.
constexpr uint8_t kWorld9 = 0x08;

// $0257,x: the sprite's OAM property byte before the draw engine.
constexpr uint16_t kRAM_NorSpr_OAMProperty = 0x0257;
// $47,x: which way the sprite is facing/moving (1 = right, 2 = left).
constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;
// $03D9,x: nonzero once the slot is far enough off camera to be skipped.
constexpr uint16_t kRAM_NorSpr_OffCameraFlag = 0x03D9;
// $03A2,x: which slot (if any) the player is standing on this frame.
constexpr uint16_t kRAM_NorSpr_PlayerStandingOn = 0x03A2;
// The score sprite's ID and the kill counter, both slot-indexed.
constexpr uint16_t kRAM_ScoreSpr_SpriteID = 0x0110;
constexpr uint16_t kRAM_NorSpr_KillCounter = 0x012E;

} // namespace

// ---------------------------------------------------------------------------
// CODE_0DC250 (line 13510): one slot, one frame. An empty slot tries to
// spawn; a live one runs its main routine; a slot whose exists-flag has
// bit 7 set is the second half of a multi-slot sprite and only lives as
// long as the slot named in its low nibble does.
// ---------------------------------------------------------------------------

void Game::ProcessNormalSprite(uint8_t slot) {
    const uint8_t exists = SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot);
    if (IsNegative(exists)) {
        // CODE_0DC267
        const uint8_t master = static_cast<uint8_t>(exists & 0x0F);
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, master) == 0) {
            SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x00);
        }
        return;
    }
    if (exists != 0) {
        RunSpriteMain(slot); // CODE_0DCBB0
        return;
    }
    // CODE_0DC25B: nothing spawns on the frame the column pipeline is
    // about to run, because $071B/$071D are mid-update.
    if ((unknownRAM071F_ & 0x07) == 0x07) {
        return;
    }
    CheckLevelLoopBack();
    SpawnFromSpriteList(slot);
}

// ---------------------------------------------------------------------------
// CODE_0DC2A4: a maze room restarts by pretending the level scrolled back
// four screens and re-seeding the object and sprite streams.
// ---------------------------------------------------------------------------

void Game::RestartLevelLoop(uint8_t entry) {
    playerXPosHi_ = static_cast<uint8_t>(playerXPosHi_ - 4);
    unknownRAM0725_ = static_cast<uint8_t>(unknownRAM0725_ - 4);
    layer1XPosHi_ = static_cast<uint8_t>(layer1XPosHi_ - 4);
    unknownRAM071B_ = static_cast<uint8_t>(unknownRAM071B_ - 4);
    unknownRAM072A_ = static_cast<uint8_t>(unknownRAM072A_ - 4);
    unknownRAM073B_ = 0;
    unknownRAM072B_ = 0;
    spriteListDataIndex_ = 0;
    initialXPosHiOfSpriteListSprite_ = 0;
    // An 8-bit store into the low half of the 16-bit $072C.
    levelDataIndex_ = static_cast<uint16_t>((levelDataIndex_ & 0xFF00) |
                                            kLoopRestartLevelDataIndex[entry]);
    unknownRAM0EDB_ = 0;
}

// ---------------------------------------------------------------------------
// CODE_0DC2E9: the castle mazes. $0745 is set by the level's maze object;
// each time the player crosses a checkpoint, the room is counted as right
// or wrong, and once enough rooms have gone by the maze either lets the
// player through or snaps back four screens.
// ---------------------------------------------------------------------------

void Game::CheckLevelLoopBack() {
    if (unknownRAM0745_ == 0 || unknownRAM0726_ != 0) {
        return;
    }
    int entry = 11;
    for (; entry >= 0; --entry) {
        if (currentWorld_ == kLoopCheckWorld[entry] &&
            unknownRAM0725_ == kLoopCheckScreen[entry]) {
            break;
        }
    }
    if (entry < 0) {
        return;
    }
    if (playerYPosLo_ == kLoopCheckPlayerY[entry] && playerCurrentPhysicsType_ == 0x00) {
        // The right way out of this room. The count goes up whether or not
        // the sound has already been played.
        ++unknownRAM06D9_;
        if (unknownRAM0EDB_ == 0) {
            soundCh3_ = kSound0063_Correct;
        }
    } else if (unknownRAM0EDB_ == 0) {
        // CODE_0DC325
        soundCh3_ = kSound0063_Wrong;
        unknownRAM0EDB_ = kSound0063_Wrong;
    }
    // CODE_0DC332
    ++unknownRAM06DA_;
    if (unknownRAM06DA_ == kLoopCheckRoomsNeeded[entry]) {
        if (unknownRAM06D9_ != kLoopCheckRoomsNeeded[entry]) {
            RestartLevelLoop(static_cast<uint8_t>(entry));
            EraseAllSprites(); // CODE_0DD462
        }
        // CODE_0DC34B
        unknownRAM06DA_ = 0;
        unknownRAM06D9_ = 0;
    }
    // CODE_0DC351
    unknownRAM0745_ = 0;
}

// ---------------------------------------------------------------------------
// CODE_0DC354/CODE_0DC367: what an empty slot can be filled with -- the
// sprite a generator object asked for, or the next entry of the level's
// sprite list once the camera has reached its column.
// ---------------------------------------------------------------------------

void Game::DebugParseSpriteList() {
    // The screen's edges from Layer 1, as the scroll (CODE_03AE4E) leaves
    // them; the debug scroll moves only the layers.
    unknownRAM071C_ = layer1XPosLo_;
    ComputeRightEdgeScreen();
    for (int i = 0; i < 64; ++i) {
        const uint8_t before = spriteListDataIndex_;
        SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, 0, 0x00);
        SpawnFromSpriteList(0);
        if (spriteListDataIndex_ == before) break;
    }
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, 0, 0x00);
}

void Game::SpawnFromSpriteList(uint8_t slot) {
    if (spriteToSpawnFromGeneratorObject_ != 0) {
        SlotWrite(kRAM_NorSpr_SpriteID, slot, spriteToSpawnFromGeneratorObject_);
        SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
        SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
        spriteToSpawnFromGeneratorObject_ = 0;
        InitializeSprite(slot); // JMP CODE_0DC461
        return;
    }

    // CODE_0DC367
    const uint32_t list = spriteListDataPointer_;
    uint8_t first = bus_.Read8(list + spriteListDataIndex_);
    if (first == 0xFF) {
        SpawnRandomlyGeneratedSprite(slot);
        return;
    }
    if ((first & 0x0F) != 0x0E && slot >= 0x05) {
        // Only a power-up (or a $XE sublevel-change entry) may go into
        // slots 5 and up. SMB1 draws the line at 8.
        const uint8_t id = static_cast<uint8_t>(bus_.Read8(list + spriteListDataIndex_ + 1) & 0x3F);
        if (id != kSpriteID_Powerup) {
            return;
        }
    }

    // CODE_0DC387: the rightmost column the camera will accept a spawn at,
    // left in $07 (low) / $06 (high).
    bool carry = false;
    const uint8_t limitLo = static_cast<uint8_t>(AddWithCarry(unknownRAM071D_, 0x30, carry) & 0xF0);
    const uint8_t limitHi = AddWithCarry(unknownRAM071B_, 0x00, carry);
    scratch07_ = limitLo;
    scratch06_ = limitHi;

    uint16_t y = static_cast<uint16_t>(spriteListDataIndex_ + 1);
    if (IsNegative(bus_.Read8(list + y)) && unknownRAM073B_ == 0) {
        // Bit 7 of the second byte means "this entry is on the next
        // screen"; only the first such entry per screen counts.
        ++unknownRAM073B_;
        ++initialXPosHiOfSpriteListSprite_;
    }
    // CODE_0DC3AC
    --y;
    first = bus_.Read8(list + y);
    if ((first & 0x0F) == 0x0F && unknownRAM073B_ == 0) {
        // A $XF entry names the screen the following sprites live on.
        initialXPosHiOfSpriteListSprite_ =
            static_cast<uint8_t>(bus_.Read8(list + y + 1) & 0x3F);
        spriteListDataIndex_ = static_cast<uint8_t>(spriteListDataIndex_ + 2);
        ++unknownRAM073B_;
        CheckLevelLoopBack(); // JMP CODE_0DC2E9
        SpawnFromSpriteList(slot);
        return;
    }

    // CODE_0DC3CE
    SlotWrite(kRAM_NorSpr_XPosHi, slot, initialXPosHiOfSpriteListSprite_);
    const uint8_t xLo = static_cast<uint8_t>(first & 0xF0);
    SlotWrite(kRAM_NorSpr_XPosLo, slot, xLo);
    if (debugSpriteHook_) debugSpriteHook_(spriteListDataIndex_, initialXPosHiOfSpriteListSprite_, static_cast<uint8_t>(xLo >> 4)); // not in the cartridge
    carry = xLo >= unknownRAM071D_;
    SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), unknownRAM071B_, carry);
    if (!carry) {
        // Still behind the camera: drop the entry and move on.
        if ((bus_.Read8(list + y) & 0x0F) == 0x0E) {
            ApplySublevelChangeEntry(); // CODE_0DC46A
        } else {
            FinishSpriteListEntry();    // CODE_0DC48D
        }
        return;
    }

    // CODE_0DC3EF: too far ahead to spawn yet?
    carry = limitLo >= SlotRead(kRAM_NorSpr_XPosLo, slot);
    SubWithBorrow(limitHi, SlotRead(kRAM_NorSpr_XPosHi, slot), carry);
    if (!carry) {
        SpawnRandomlyGeneratedSprite(slot);
        return;
    }

    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    const uint8_t yLo = static_cast<uint8_t>(bus_.Read8(list + y) << 4);
    SlotWrite(kRAM_NorSpr_YPosLo, slot, yLo);
    if (yLo == 0xE0) {
        ApplySublevelChangeEntry();
        return;
    }
    ++y;
    const uint8_t second = bus_.Read8(list + y);
    if ((second & 0x40) != 0 && useLateStageSpriteBehaviorFlag_ == 0) {
        // A "second time through the game only" entry.
        AdvanceSpriteListEntry();
        return;
    }
    // CODE_0DC41A
    uint8_t id = static_cast<uint8_t>(second & 0x3F);
    if (id >= kSpriteID_SpawnTwoGoombasYB0 && id <= kSpriteID_SpawnThreeKoopasY70) {
        SpawnMultipleSprites(id); // CODE_0DCA0B
        AdvanceSpriteListEntry();
        return;
    }
    if (id == kSpriteID_Goomba && useHardModeEnemyBehaviorFlag_ != 0) {
        id = kSpriteID_BuzzyBeetle;
    }
    // Not in the cartridge: the randomizer's enemy shuffle (Randomizer/Catalog.h)
    // -- this entry's enemy, the same one every time it spawns.
    if (!options_.enemyMap.empty()) {
        const Randomizer::EnemyPick pick =
            Randomizer::PickEnemyAcross(1, options_.enemyMap, id, (list << 8) | (y & 0xFF));
        if (pick.game != 1) {
            // Another game's enemy (Games/Guest): a guest takes the entry and
            // the slot stays empty. With no room for it, the entry's own.
            if (GuestSpawnFromList(pick.game, pick.id, slot)) {
                AdvanceSpriteListEntry();
                return;
            }
        } else {
            id = pick.id;
        }
    }
    if (id == kSpriteID_Bowser) {
        // CODE_0DDB63: only the two final castles ($0EC4) touch $0201 and
        // $0F4C here. SMB1 clears $0F4C for every Bowser.
        if (unknownRAM0EC4_ != 0) {
            WriteRam(0x0201, static_cast<uint8_t>(ReadRam(0x0201) + 1));
            unknownRAM0F4C_ = 0;
        }
    }
    if (id == kSpriteID_PeachAndToad) {
        WriteRam(0x0F4A, 0x00); // the USA arm; the J builds JSL CODE_00C05A
    }
    SlotWrite(kRAM_NorSpr_SpriteID, slot, id);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
    InitializeSprite(slot);
    if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) != 0) {
        AdvanceSpriteListEntry();
    }
    // A sprite whose initialization erased itself again leaves the list
    // index alone, so the next free slot re-reads the same entry.
}

// ---------------------------------------------------------------------------
// CODE_0DC46A: a $XE entry does not spawn anything -- it rewrites which
// sublevel the pipe or vine at this point leads to, if it names this
// world. In world 9 it always applies; otherwise its world byte counts
// nine higher in hard mode (CODE_0DC4A7).
// ---------------------------------------------------------------------------

void Game::ApplySublevelChangeEntry() {
    const uint32_t list = spriteListDataPointer_;
    const uint16_t y = static_cast<uint16_t>(spriteListDataIndex_ + 2);
    bool applies = currentWorld_ == kWorld9;
    if (!applies) {
        uint8_t world = static_cast<uint8_t>(bus_.Read8(list + y) >> 5);
        if (hardModeActiveFlag_ != 0) {
            world = static_cast<uint8_t>(world + 0x09);
        }
        applies = world == currentWorld_;
    }
    if (applies) {
        // CODE_0DC47D
        sublevelIDAndTileset_ = bus_.Read8(list + y - 1);
        sublevelStartingScreen_ = static_cast<uint8_t>(bus_.Read8(list + y) & 0x1F);
    }
    AdvanceSpriteListEntryWide(); // CODE_0DC498
}

// ---------------------------------------------------------------------------
// CODE_0DC48D/CODE_0DC498/CODE_0DC49B: step past the entry just handled.
// A $XE entry is three bytes, everything else two.
// ---------------------------------------------------------------------------

void Game::FinishSpriteListEntry() {
    const uint8_t first = bus_.Read8(spriteListDataPointer_ + spriteListDataIndex_);
    if ((first & 0x0F) == 0x0E) {
        AdvanceSpriteListEntryWide();
        return;
    }
    AdvanceSpriteListEntry();
}

void Game::AdvanceSpriteListEntryWide() {
    ++spriteListDataIndex_;
    AdvanceSpriteListEntry();
}

void Game::AdvanceSpriteListEntry() {
    spriteListDataIndex_ = static_cast<uint8_t>(spriteListDataIndex_ + 2);
    unknownRAM073B_ = 0;
}

// ---------------------------------------------------------------------------
// CODE_0DC44D: past the end of the list. Lakitu's Spinies and the flying
// Cheep-Cheeps keep refilling slots from $06CB; a $0398 of 1 spawns a
// green Koopa instead.
// ---------------------------------------------------------------------------

void Game::SpawnRandomlyGeneratedSprite(uint8_t slot) {
    uint8_t id = spriteToRandomlyGenerate_;
    if (id == 0) {
        if (ReadRam(0x0398) != 0x01) {
            return;
        }
        id = kSpriteID_GreenKoopa;
    }
    if (slot != 0x09) {
        SlotWrite(kRAM_NorSpr_SpriteID, slot, id);
    }
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
    InitializeSprite(slot);
}

// ---------------------------------------------------------------------------
// CODE_0DCA0B: sprite IDs $37-$3E are shorthand for two or three Goombas
// or Koopas in a row, laid out $18 pixels apart. The ID, Y and X travel
// through $01, $00 and $02/$03.
// ---------------------------------------------------------------------------

void Game::SpawnMultipleSprites(uint8_t id) {
    const uint8_t index = static_cast<uint8_t>(id - kSpriteID_SpawnTwoGoombasYB0);
    uint8_t spawnID = kSpriteID_GreenKoopa;
    if (index < static_cast<uint8_t>(kSpriteID_SpawnTwoKoopasYB0 - kSpriteID_SpawnTwoGoombasYB0)) {
        spawnID = useHardModeEnemyBehaviorFlag_ != 0 ? kSpriteID_BuzzyBeetle : kSpriteID_Goomba;
    }
    const uint8_t yPos = (index & 0x02) != 0 ? 0x70 : 0xB0;
    uint8_t xHi = unknownRAM071B_;
    uint8_t xLo = unknownRAM071D_;
    scratch01_ = spawnID;
    scratch00_ = yPos;
    unknownRAM06D3_ = static_cast<uint8_t>((index & 0x01) != 0 ? 0x03 : 0x02);

    while (true) {
        uint8_t slot = 0;
        for (; slot < 0x09; ++slot) {
            if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot) == 0) {
                break;
            }
        }
        if (slot >= 0x09) {
            break;
        }
        SlotWrite(kRAM_NorSpr_SpriteID, slot, spawnID);
        SlotWrite(kRAM_NorSpr_XPosHi, slot, xHi);
        SlotWrite(kRAM_NorSpr_XPosLo, slot, xLo);
        bool carry = false;
        xLo = AddWithCarry(xLo, 0x18, carry);
        xHi = AddWithCarry(xHi, 0x00, carry);
        SlotWrite(kRAM_NorSpr_YPosLo, slot, yPos);
        SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
        SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
        InitializeSprite(slot);
        if (--unknownRAM06D3_ == 0) {
            break;
        }
    }
    scratch02_ = xHi;
    scratch03_ = xLo;
}

// ---------------------------------------------------------------------------
// CODE_0DC4B9 -> DATA_0DC4DD: the initialization dispatch. Everything
// below ID $15 is a real enemy, and gets nudged down eight pixels (the
// sprite list stores the tile it stands on) and marked on-camera before
// its own routine runs. The `ADC #$08` runs with the carry the `CMP #$15`
// left clear.
// ---------------------------------------------------------------------------

void Game::InitializeSprite(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id < kSpriteID_BowserFireGenerator) {
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 0x08));
        SlotWrite(kRAM_NorSpr_OffCameraFlag, slot, 0x01);
    }
    switch (id) {
        case kSpriteID_GreenKoopa:              // CODE_0DC587
        case kSpriteID_RedKoopa:
        case kSpriteID_BuzzyBeetle:
            InitWalkingEnemy(slot);
            break;
        case kSpriteID_RedKoopaNoLedgeWalk:     // CODE_0DC597
            InitWalkingEnemy(slot);
            SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x01);
            break;
        case kSpriteID_RedPiranhaPlant:         // CODE_0DCA79, as the Piranha Plant
        case kSpriteID_PiranhaPlant:
            InitializePiranhaPlant(slot);
            break;
        case kSpriteID_Goomba:                  // CODE_0DC54C
            InitWalkingEnemy(slot);
            InitSpriteHitboxAndDirection(slot, 0x09);  // CODE_0DC5C2
            break;
        case kSpriteID_StationaryYellowParakoopa: // the shared CODE_0DC54B RTS
        case kSpriteID_UnknownEnemy:
        case 0x19:
        case 0x1A:
        case kSpriteID_StationaryFirebar0:
        case kSpriteID_StationaryFirebar1:
        case kSpriteID_StationaryFirebar2:
        case 0x23:
        case kSpriteID_Flagpole:
        case kSpriteID_GoalObject:
        case kSpriteID_RedSpringboard:
        case kSpriteID_BulletBillLauncher:
        case kSpriteID_WarpZone:
        case 0x36:                              // CODE_0DCBAF, another bare RTS
            break;
        case kSpriteID_SlowClockwiseFirebar:    // CODE_0DC6E7 and CODE_0DC6E4
        case kSpriteID_FastClockwiseFirebar:
        case kSpriteID_SlowCounterClockwiseFirebar:
        case kSpriteID_FastCounterClockwiseFirebar:
        case kSpriteID_LargeClockwiseFirebar:
            InitFirebar(slot);
            break;
        case kSpriteID_PulleyGirderPlatform:
            InitPulleyGirderPlatform(slot);           // CODE_0DCB0C
            break;
        case kSpriteID_VerticalMovingGirderPlatform:
            InitVerticalGirderPlatform(slot);         // CODE_0DCB40
            break;
        case kSpriteID_ScreenWrappingUpMovingGirderPlatform:
            InitScreenWrappingUpPlatform(slot);       // CODE_0DCB6E
            break;
        case kSpriteID_ScreenWrappingDownMovingGirderPlatform:
            InitScreenWrappingDownPlatform(slot);     // CODE_0DCB74
            break;
        case kSpriteID_HorizontalMovingGirderPlatform:
        case kSpriteID_RightMovingGirderPlatform:
            InitHorizontalGirderPlatform(slot);       // CODE_0DCB39
            break;
        case kSpriteID_WeighedDownGirderPlatform:
            InitWeighedDownGirderPlatform(slot);      // CODE_0DCB31
            break;
        case kSpriteID_UpMovingGirderPlatformLift:
            InitUpMovingLift(slot);                   // CODE_0DCB7A
            break;
        case kSpriteID_DownMovingGirderPlatformLift:
            InitDownMovingLift(slot);                 // CODE_0DCB86
            break;
        case kSpriteID_Bowser:
            InitBowser(slot);                         // CODE_0DC7DE
            break;
        case kSpriteID_HammerBro:
            InitHammerBro(slot);                      // CODE_0DC5A1
            break;
        case kSpriteID_Blooper:                       // CODE_0DC5C0
            SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
            InitSpriteHitboxAndDirection(slot, 0x09);
            break;
        case kSpriteID_BulletBill:
            InitBulletBill(slot);                     // CODE_0DC5E7
            break;
        case kSpriteID_GreenSwimmingCheepCheep:
        case kSpriteID_RedSwimmingCheepCheep:
            InitSwimmingCheepCheep(slot);             // CODE_0DC5F1
            break;
        case kSpriteID_Podoboo:
            InitPodoboo(slot);                        // CODE_0DC552
            break;
        case kSpriteID_GreenBouncingParakoopa:
            InitBouncingParakoopa(slot);              // CODE_0DCAFE
            break;
        case kSpriteID_RedVerticalParakoopa:
            InitVerticalParakoopa(slot);              // CODE_0DC5C6
            break;
        case kSpriteID_GreenHorizontalParakoopa:
            InitHorizontalParakoopa(slot);            // CODE_0DC5BB
            break;
        case kSpriteID_Lakitu:
            InitLakitu(slot);                         // CODE_0DC602
            break;
        case kSpriteID_Spiny:                   // CODE_0DCAC3: the generators
        case kSpriteID_RedFlyingCheepCheepGenerator:
        case kSpriteID_BowserFireGenerator:
        case kSpriteID_FireworksGenerator:
        case kSpriteID_BulletBillGenerator:
            InitGeneratorSprite(slot);
            break;
        case kSpriteID_RemoveGenerators:
            InitRemoveGenerators(slot);               // CODE_0DCAE7
            break;
        case kSpriteID_PeachAndToad:            // CODE_0DC56E: world 8's castle
            // and the final one ($0C, world D) stand Peach higher.
            SlotWrite(kRAM_NorSpr_YPosLo, slot,
                      currentWorld_ == 0x07 || currentWorld_ == 0x0C ? 0x70 : 0xB8);
            break;
        case kSpriteID_Powerup:
            // CODE_0DBB67 works on slot 9 whatever X says; a block is its
            // usual caller (Blocks.cpp), but the table entry is live.
            InitializePowerupSprite();
            break;
        default:
            // The vine's entry (CODE_0DB7C9) is never reached this way: it
            // reads the bounce slot out of Y, which the dispatch has left
            // holding the table offset. A block spawns it, via Blocks.cpp.
            break;
    }
}

// ---------------------------------------------------------------------------
// CODE_0DC587 / CODE_0DC5D8 / CODE_0DC5DA: the set-up the walking enemies
// share.
// ---------------------------------------------------------------------------

void Game::InitWalkingEnemy(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_XSpeed, slot,
              kWalkingEnemyXSpeed[useHardModeEnemyBehaviorFlag_ != 0 ? 1 : 0]);
    InitSpriteHitboxAndDirection(slot, 0x03);
}

void Game::InitSpriteHitboxAndDirection(uint8_t slot, uint8_t hitbox) {
    SlotWrite(kRAM_NorSpr_HitboxSizeIndex, slot, hitbox);
    SlotWrite(kRAM_NorSpr_Facing, slot, 0x02);
    ClearSpriteYSpeed(slot);
}

void Game::ClearSpriteYSpeed(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_YSpeed, slot, 0x00);
    SlotWrite(kRAM_NorSpr_SubYSpeed, slot, 0x00);
}

// ---------------------------------------------------------------------------
// CODE_0DCBB0 -> DATA_0DCBCC: the main dispatch. IDs below $15 all share
// CODE_0DCC1A; everything above gets its own entry, indexed by id - $14.
// ---------------------------------------------------------------------------

void Game::RunSpriteMain(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id < kSpriteID_BowserFireGenerator) {
        RunWalkerSpriteMain(slot);
        return;
    }
    switch (id) {
        case kSpriteID_BulletBillGenerator:     // the shared CODE_0DCC10 RTS
        case kSpriteID_RemoveGenerators:
        case 0x19:
        case 0x1A:
        case 0x23:
        case kSpriteID_Flagpole:
        case kSpriteID_BulletBillLauncher:
            break;
        case kSpriteID_SlowClockwiseFirebar:    // the shared CODE_0DCC8D
        case kSpriteID_FastClockwiseFirebar:
        case kSpriteID_SlowCounterClockwiseFirebar:
        case kSpriteID_FastCounterClockwiseFirebar:
        case kSpriteID_LargeClockwiseFirebar:
        case kSpriteID_StationaryFirebar0:
        case kSpriteID_StationaryFirebar1:
        case kSpriteID_StationaryFirebar2:
            FirebarMain(slot);
            CullSpriteOffCamera(slot);
            break;
        case kSpriteID_UpMovingGirderPlatformLift:  // the shared CODE_0DCC93
        case kSpriteID_DownMovingGirderPlatformLift:
            GirderLiftMain(slot);
            break;
        case kSpriteID_PulleyGirderPlatform:        // the shared CODE_0DCCAB
        case kSpriteID_VerticalMovingGirderPlatform:
        case kSpriteID_ScreenWrappingUpMovingGirderPlatform:
        case kSpriteID_ScreenWrappingDownMovingGirderPlatform:
        case kSpriteID_HorizontalMovingGirderPlatform:
        case kSpriteID_WeighedDownGirderPlatform:
        case kSpriteID_RightMovingGirderPlatform:
            GirderPlatformMain(slot);
            break;
        case kSpriteID_FireworksGenerator:
            FireworksGeneratorMain(slot);       // CODE_0DD652
            break;
        case kSpriteID_Powerup:
            PowerupMain();                      // CODE_0DBB8F
            break;
        case kSpriteID_Vine:
            VineMain(slot);                     // CODE_0DB7FB
            break;
        case kSpriteID_GoalObject:
            GoalObjectMain(slot);               // CODE_0DD6A0
            break;
        case kSpriteID_RedSpringboard:
            SpringboardMain(slot);              // CODE_0DB744
            break;
        case kSpriteID_WarpZone:
            WarpZoneMain(slot);                 // CODE_0DB5E8
            break;
        case kSpriteID_PeachAndToad:
            PeachAndToadMain(slot);             // CODE_0DCC11
            break;
        case kSpriteID_Bowser:
            BowserMain(slot);                   // CODE_0DD448
            break;
        case kSpriteID_BowserFireGenerator:
            BowserFireGeneratorMain(slot);      // CODE_0DCC7B
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// CODE_0DCC1A: the shared per-frame chain. Position bookkeeping, drawing,
// the collision passes and the offscreen cull happen for every enemy
// whether or not its own routine runs -- only the behaviour in the middle
// is frozen by FreezeSpritesTimer ($0747).
// ---------------------------------------------------------------------------

void Game::RunWalkerSpriteMain(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_OAMProperty, slot, 0x20);
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);  // CODE_0DFDE1
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);  // CODE_0DFD4F
    DrawGenericSprite(slot);                                      // CODE_0DEE40
    ComputeSpriteHitboxAndOffscreen(slot);                        // CODE_0DE948
    HandleNormalSpriteLevelCollision(slot);                       // CODE_0DE68D
    SpriteToSpriteCollision(slot);                                // CODE_0DE003
    PlayerSpriteContact(slot);                                    // CODE_0DDD7D
    if (freezeSpritesTimer_ == 0) {
        DispatchWalkerSpriteMain(slot);                           // CODE_0DCC3F
    }
    CullSpriteOffCamera(slot);                                    // CODE_0DDAFC
}

// ---------------------------------------------------------------------------
// CODE_0DCC3F -> DATA_0DCC50: the 21 behaviours of IDs $00-$14.
// ---------------------------------------------------------------------------

void Game::DispatchWalkerSpriteMain(uint8_t slot) {
    switch (SlotRead(kRAM_NorSpr_SpriteID, slot)) {
        case kSpriteID_GreenKoopa:              // CODE_0DCE10
        case kSpriteID_RedKoopa:
        case kSpriteID_BuzzyBeetle:
        case kSpriteID_RedKoopaNoLedgeWalk:
        case kSpriteID_Goomba:
        case kSpriteID_Spiny:
            SpriteWalkerMain(slot);
            break;
        case kSpriteID_RedPiranhaPlant:         // CODE_0DAB1F, SMBLL only
            RedPiranhaPlantMain(slot);
            break;
        case kSpriteID_HammerBro:
            HammerBroMain(slot);                // CODE_0DCD6F
            break;
        case kSpriteID_Blooper:
            BlooperMain(slot);                  // CODE_0DCF25
            break;
        case kSpriteID_BulletBill:
            BulletBillMain(slot);               // CODE_0DCFD5
            break;
        case kSpriteID_GreenSwimmingCheepCheep:
        case kSpriteID_RedSwimmingCheepCheep:
            SwimmingCheepCheepMain(slot);       // CODE_0DCFE9
            break;
        case kSpriteID_Podoboo:
            PodobooMain(slot);                  // CODE_0DCD22
            break;
        case kSpriteID_PiranhaPlant:
            PiranhaPlantMain(slot);             // CODE_0DD780
            break;
        case kSpriteID_GreenBouncingParakoopa:
            BouncingParakoopaMain(slot);        // CODE_0DCE92
            break;
        case kSpriteID_RedVerticalParakoopa:
            VerticalParakoopaMain(slot);        // CODE_0DCE98
            break;
        case kSpriteID_GreenHorizontalParakoopa:
            HorizontalParakoopaMain(slot);      // CODE_0DCEC1
            break;
        case kSpriteID_Lakitu:
            LakituMain(slot);                   // CODE_0DD2CE
            break;
        case kSpriteID_RedFlyingCheepCheepGenerator:
            FlyingCheepCheepMain(slot);         // CODE_0DD289
            break;
        case kSpriteID_StationaryYellowParakoopa: // the shared CODE_0DCC7A RTS
        case kSpriteID_UnknownEnemy:
            break;
    }
}

// ---------------------------------------------------------------------------
// CODE_0DCE10: every Koopa, Buzzy Beetle, Goomba and Spiny runs this. The
// status flags pick between walking, sitting in a shell, sliding as a
// kicked shell and lying dead.
// ---------------------------------------------------------------------------

void Game::SpriteWalkerMain(uint8_t slot) {
    uint8_t y = 0;
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    bool applyGravityFirst = false;

    if ((status & 0x40) != 0) {
        applyGravityFirst = true;
    } else if (IsNegative(status)) {
        // straight to the move
    } else if ((status & 0x20) != 0) {
        // CODE_0DCE7E: dead, still falling off the screen.
        ApplySpriteGravity(slot, kWalkerGravity, kWalkerMaxFallSpeed);
        MoveSpriteHorizontally(slot);
        return;
    } else {
        const uint8_t state = static_cast<uint8_t>(status & 0x07);
        if (state == 0x00) {
            // straight to the move
        } else if (state == 0x05) {
            applyGravityFirst = true;
        } else if (state >= 0x03) {
            // A stomped shell counting down to waking up.
            if (timers0788_[kTimerNorSpr07A2 + slot] == 0) {
                SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
                uint8_t index = static_cast<uint8_t>(frameCounter_ & 0x01);
                SlotWrite(kRAM_NorSpr_Facing, slot, static_cast<uint8_t>(index + 1));
                if (useHardModeEnemyBehaviorFlag_ != 0) {
                    index = static_cast<uint8_t>(index + 2);
                }
                SlotWrite(kRAM_NorSpr_XSpeed, slot, kWokenShellXSpeed[index]);
                return;
            }
            // A Goomba that has been squashed long enough just disappears
            // (the USA arm's $0E).
            if (timers0788_[kTimerNorSpr07A2 + slot] == 0x0E &&
                SlotRead(kRAM_NorSpr_SpriteID, slot) == kSpriteID_Goomba) {
                EraseSprite(slot);
            }
            return;
        } else {
            applyGravityFirst = true;
        }
    }

    if (applyGravityFirst) {
        ApplySpriteGravity(slot,
                           SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot) == 0x05 ? kShellGravity
                                                                                 : kWalkerGravity,
                           kWalkerMaxFallSpeed);
        y = 0;
        const uint8_t after = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
        if (after == 0x02) {
            MoveSpriteHorizontally(slot);
            return;
        }
        if ((after & 0x40) != 0 && SlotRead(kRAM_NorSpr_SpriteID, slot) != kSpriteID_Powerup) {
            y = 1;
        }
    }

    // CODE_0DCE54: move horizontally with a per-state bias, then put the
    // real speed back.
    const uint8_t xSpeed = SlotRead(kRAM_NorSpr_XSpeed, slot);
    if (IsNegative(xSpeed)) {
        y = static_cast<uint8_t>(y + 2);
    }
    SlotWrite(kRAM_NorSpr_XSpeed, slot, static_cast<uint8_t>(xSpeed + kWalkerSpeedBias[y]));
    MoveSpriteHorizontally(slot);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, xSpeed);
}

// CODE_0DBF06 -> CODE_0DBF4F: gravity for a sprite slot.
void Game::ApplySpriteGravity(uint8_t slot, uint8_t accel, uint8_t maxSpeed) {
    UpdateYPosition(static_cast<uint8_t>(slot + 1), 0x00, accel, 0x00, maxSpeed);
}

// CODE_0DBEA0: the sprite half of the shared X-movement primitive.
uint8_t Game::MoveSpriteHorizontally(uint8_t slot) {
    return UpdateXPosition(static_cast<uint8_t>(slot + 1));
}

// CODE_0DE828: the high byte of (sprite X - player X), so a negative
// result means the player is to the right of the sprite. The low byte goes
// to $00, which the Piranha Plant and the bullet shooters read back.
int8_t Game::PlayerXRelativeToSprite(uint8_t slot) {
    bool carry = true;
    scratch00_ = SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), playerXPosLo_, carry);
    const uint8_t high =
        SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), playerXPosHi_, carry);
    playerRelativeCarry_ = carry;
    return static_cast<int8_t>(high);
}

// ---------------------------------------------------------------------------
// CODE_0DCCEA / CODE_0DCCED: give the slot back. Slot 9 is the power-up
// slot, whose four OAM tiles have to be parked off screen by hand.
// ---------------------------------------------------------------------------

void Game::EraseSprite(uint8_t slot) {
    timers0788_[kTimerNorSpr07A2 + slot] = 0;
    EraseSpriteKeepingTimer(slot);
}

void Game::EraseSpriteKeepingTimer(uint8_t slot) {
    if (slot == 0x09) {
        for (uint32_t entry = 0x78; entry <= 0x7B; ++entry) {
            bus_.Write8(kOAMBuffer + entry * 4 + 1, 0xF0);
        }
        if (unknownRAM00DB_ == 0x22) {
            unknownRAM0743_ = 0;
        }
    }
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x00);
    SlotWrite(kRAM_NorSpr_SpriteID, slot, 0x00);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
    SlotWrite(kRAM_ScoreSpr_SpriteID, slot, 0x00);
    SlotWrite(kRAM_NorSpr_KillCounter, slot, 0x00);
    timers0788_[kTimerNorSpr0792 + slot] = 0;
    SlotWrite(kRAM_NorSpr_PlayerStandingOn, slot, 0x00);
    SlotWrite(kRAM_NorSpr_OAMProperty, slot, 0x20);
}

// CODE_0DD462: wipe every slot (Bowser falling into the lava, and a maze
// room restarting). The erase leaves A = 0, which is what lands in $06CB.
void Game::EraseAllSprites() {
    for (int slot = 0x08; slot >= 0; --slot) {
        EraseSprite(static_cast<uint8_t>(slot));
    }
    spriteToRandomlyGenerate_ = 0;
}

void Game::DebugSpawnSprite(uint8_t slot, uint8_t id, int x, int y) {
    SlotWrite(kRAM_NorSpr_XPosLo, slot, static_cast<uint8_t>(x));
    SlotWrite(kRAM_NorSpr_XPosHi, slot, static_cast<uint8_t>(x >> 8));
    SlotWrite(kRAM_NorSpr_YPosLo, slot, static_cast<uint8_t>(y));
    SlotWrite(kRAM_NorSpr_YPosHi, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteID, slot, id);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x01);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x00);
    InitializeSprite(slot);
}

} // namespace Games::SMBLL
