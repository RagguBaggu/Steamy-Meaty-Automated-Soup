// CODE_03C3B0 (line 9686) and the rest of the normal-sprite engine's
// spine: deciding whether a slot spawns something or runs something,
// the sprite-list parser that feeds it, the two dispatch tables, the
// shared per-frame service chain every ID $00-$14 runs, and the routine
// that erases a slot again.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.
//
// The engine is called once per slot per frame from CODE_03AD74
// (Player.cpp), with the slot in X and a copy in $9E. Slots 0-8 take
// anything; slot 9 is reserved for the power-up/vine the sprite list
// may hand it (CODE_03C4E6's `CPX #$08`). Every per-slot table lives in
// bus WRAM and is reached through SlotRead/SlotWrite, so the parallel
// player+sprite layout the movement primitives depend on still holds.

#include "Games/SMB1/Game.h"
#include "Randomizer/Catalog.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// DATA_03C3D4 / DATA_03C3DF / DATA_03C3EA ($03C3D4, verified byte-exact
// against rom/): the eleven "walk out the right way or start the room
// over" checks -- the world, the screen inside it, and the Y the player
// has to be standing at. Worlds 4, 7 and 8's castle mazes.
constexpr uint8_t kLoopCheckWorld[11] = {0x03, 0x03, 0x06, 0x06, 0x06, 0x06,
                                         0x06, 0x06, 0x07, 0x07, 0x07};
constexpr uint8_t kLoopCheckScreen[11] = {0x05, 0x09, 0x04, 0x05, 0x06, 0x08,
                                          0x09, 0x0A, 0x07, 0x0B, 0x10};
constexpr uint8_t kLoopCheckPlayerY[11] = {0x40, 0xB0, 0xB0, 0x80, 0x40, 0x40,
                                           0x80, 0x40, 0xF0, 0xF0, 0xF0};

// DATA_04C000 (verified against rom/): the object-stream index each maze
// restarts its level data from.
constexpr uint8_t kLoopRestartLevelDataIndex[11] = {0x26, 0xAC, 0x26, 0x26, 0x26, 0x72,
                                                    0x72, 0x72, 0x13, 0x59, 0x8B};

// DATA_03C6D1 (verified against rom/, USA `else` arm): a walking
// enemy's starting X speed, normal then hard mode.
constexpr uint8_t kWalkingEnemyXSpeed[2] = {0xF8, 0xF4};

// DATA_03CE5F / DATA_03CE63 ($03CE5F, verified against rom/): the
// per-state X-speed bias CODE_03CF45 adds before moving a walker, and
// the speed a stomped shell wakes up at (normal pair then hard mode).
constexpr uint8_t kWalkerSpeedBias[4] = {0x00, 0xE8, 0x00, 0x18};
constexpr uint8_t kWokenShellXSpeed[4] = {0x08, 0xF8, 0x0C, 0xF4};

// CODE_03C11B / CODE_03C14A's USA arm: a walker's fall acceleration
// (a kicked shell falls slower) and the speed it is clamped at.
constexpr uint8_t kWalkerGravity = 0x3D;
constexpr uint8_t kShellGravity = 0x20;
constexpr uint8_t kWalkerMaxFallSpeed = 0x03;

// $0257,x: the sprite's OAM property byte before the draw engine has
// touched it.
constexpr uint16_t kRAM_NorSpr_OAMProperty = 0x0257;
// $47,x: which way the sprite is facing/moving (1 = right, 2 = left).
constexpr uint16_t kRAM_NorSpr_Facing = 0x0047;
// $03D9,x: nonzero once the slot is far enough off camera to be skipped.
constexpr uint16_t kRAM_NorSpr_OffCameraFlag = 0x03D9;
// $03A2,x: which slot (if any) the player is standing on this frame.
constexpr uint16_t kRAM_NorSpr_PlayerStandingOn = 0x03A2;
// RAM_SMB1_Level_ScoreSpr_SpriteID / _KillCounter, both slot-indexed.
constexpr uint16_t kRAM_ScoreSpr_SpriteID = 0x0110;
constexpr uint16_t kRAM_NorSpr_KillCounter = 0x012E;

} // namespace

// ---------------------------------------------------------------------------
// CODE_03C3B0 (line 9686): one slot, one frame. An empty slot tries to
// spawn; a live one runs its main routine; a slot whose exists-flag has
// bit 7 set is the second half of a multi-slot sprite and only lives as
// long as the slot named in its low nibble does.
// ---------------------------------------------------------------------------

void Game::ProcessNormalSprite(uint8_t slot) {
    const uint8_t exists = SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, slot);
    if (IsNegative(exists)) {
        // CODE_03C3C8
        const uint8_t master = static_cast<uint8_t>(exists & 0x0F);
        if (SlotRead(kRAM_NorSpr_SpriteSlotExistsFlag, master) == 0) {
            SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, slot, 0x00);
        }
        return;
    }
    if (exists != 0) {
        RunSpriteMain(slot);
        return;
    }
    // CODE_03C3BC: nothing spawns on the frame the column pipeline is
    // about to run, because $071B/$071D are mid-update.
    if ((unknownRAM071F_ & 0x07) == 0x07) {
        return;
    }
    CheckLevelLoopBack();
    SpawnFromSpriteList(slot);
}

// ---------------------------------------------------------------------------
// CODE_03C3F5: a maze room restarts by pretending the level scrolled
// back four screens and re-seeding the object and sprite streams.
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
// CODE_03C43C: the castle mazes. $0745 is set by the level header's
// type-$0D object; each time the player crosses one of the eleven
// checkpoints the room either advances or snaps back four screens.
// ---------------------------------------------------------------------------

void Game::CheckLevelLoopBack() {
    if (unknownRAM0745_ == 0 || unknownRAM0726_ != 0) {
        return;
    }
    int entry = 10;
    for (; entry >= 0; --entry) {
        if (currentWorld_ == kLoopCheckWorld[entry] &&
            unknownRAM0725_ == kLoopCheckScreen[entry]) {
            break;
        }
    }
    if (entry < 0) {
        return;
    }

    bool restart = false;  // the CODE_03C4B6 arm
    if (playerYPosLo_ == kLoopCheckPlayerY[entry] && playerCurrentPhysicsType_ == 0x00) {
        // The right way out of this room.
        if (unknownRAM0EDB_ == 0) {
            soundCh3_ = kSound0063_Correct;
            if (currentWorld_ != 0x06) {
                // CODE_03C4BC: worlds 4 and 8 have one correct room, so
                // one right answer finishes the maze.
                unknownRAM06DA_ = 0;
                unknownRAM06D9_ = 0;
                unknownRAM0745_ = 0;
                return;
            }
            ++unknownRAM06D9_;
        }
        // CODE_03C48F
        ++unknownRAM06DA_;
        if (unknownRAM06DA_ != 0x03) {
            unknownRAM0745_ = 0;
            return;
        }
        restart = unknownRAM06D9_ != 0x03;
    } else if (currentWorld_ == 0x06) {
        // CODE_03C482: world 7's maze counts three rooms either way.
        if (unknownRAM0EDB_ == 0) {
            soundCh3_ = kSound0063_Wrong;
            unknownRAM0EDB_ = kSound0063_Wrong;
        }
        ++unknownRAM06DA_;
        if (unknownRAM06DA_ != 0x03) {
            unknownRAM0745_ = 0;
            return;
        }
        restart = unknownRAM06D9_ != 0x03;
    } else {
        // CODE_03C4A2: the wrong way out of a world 4 / world 8 room.
        if (unknownRAM0EDB_ == 0) {
            soundCh3_ = kSound0063_Wrong;
            unknownRAM0EDB_ = kSound0063_Wrong;
        }
        restart = true;
    }

    if (restart) {
        RestartLevelLoop(static_cast<uint8_t>(entry));
        EraseAllSprites();
    }
    // CODE_03C4BC
    unknownRAM06DA_ = 0;
    unknownRAM06D9_ = 0;
    unknownRAM0745_ = 0;
}

// ---------------------------------------------------------------------------
// CODE_03C4C7/CODE_03C4DA: what an empty slot can be filled with -- the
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
        InitializeSprite(slot);
        return;
    }

    // CODE_03C4DA
    const uint32_t list = spriteListDataPointer_;
    uint8_t first = bus_.Read8(list + spriteListDataIndex_);
    if (first == 0xFF) {
        SpawnRandomlyGeneratedSprite(slot);
        return;
    }
    if ((first & 0x0F) != 0x0E && slot >= 0x08) {
        // Only a power-up (or a $XE sublevel-change entry) may go into
        // slots 8 and 9.
        const uint8_t id = static_cast<uint8_t>(bus_.Read8(list + spriteListDataIndex_ + 1) & 0x3F);
        if (id != kSpriteID_Powerup) {
            return;
        }
    }

    // CODE_03C4FA: the rightmost column the camera will accept a spawn
    // at, three screens' worth of pixels ahead of the right edge.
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
    // CODE_03C51F
    --y;
    first = bus_.Read8(list + y);
    if ((first & 0x0F) == 0x0F && unknownRAM073B_ == 0) {
        // A $XF entry names the screen the following sprites live on.
        initialXPosHiOfSpriteListSprite_ =
            static_cast<uint8_t>(bus_.Read8(list + y + 1) & 0x3F);
        spriteListDataIndex_ = static_cast<uint8_t>(spriteListDataIndex_ + 2);
        ++unknownRAM073B_;
        CheckLevelLoopBack();
        SpawnFromSpriteList(slot);
        return;
    }

    // CODE_03C541
    SlotWrite(kRAM_NorSpr_XPosHi, slot, initialXPosHiOfSpriteListSprite_);
    const uint8_t xLo = static_cast<uint8_t>(first & 0xF0);
    SlotWrite(kRAM_NorSpr_XPosLo, slot, xLo);
    if (debugSpriteHook_) debugSpriteHook_(spriteListDataIndex_, initialXPosHiOfSpriteListSprite_, static_cast<uint8_t>(xLo >> 4)); // not in the cartridge
    carry = true;
    SubWithBorrow(xLo, unknownRAM071D_, carry);
    SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), unknownRAM071B_, carry);
    if (!carry) {
        // Still behind the camera: drop the entry and move on.
        if ((bus_.Read8(list + y) & 0x0F) == 0x0E) {
            ApplySublevelChangeEntry();
        } else {
            FinishSpriteListEntry();
        }
        return;
    }

    // CODE_03C562: too far ahead to spawn yet?
    carry = true;
    SubWithBorrow(limitLo, SlotRead(kRAM_NorSpr_XPosLo, slot), carry);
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
    // CODE_03C58A
    uint8_t id = static_cast<uint8_t>(second & 0x3F);
    if (id >= kSpriteID_SpawnTwoGoombasYB0 && id <= kSpriteID_SpawnThreeKoopasY70) {
        SpawnMultipleSprites(id);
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
            Randomizer::PickEnemyAcross(0, options_.enemyMap, id, (list << 8) | (y & 0xFF));
        if (pick.game != 0) {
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
    SlotWrite(kRAM_NorSpr_SpriteID, slot, id);
    if (id == kSpriteID_Bowser) {
        unknownRAM0F4C_ = 0;
    }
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
// CODE_03C5D3: a $XE entry does not spawn anything -- it rewrites which
// sublevel the pipe or vine at this point leads to, if it names this
// world.
// ---------------------------------------------------------------------------

void Game::ApplySublevelChangeEntry() {
    const uint32_t list = spriteListDataPointer_;
    const uint16_t y = static_cast<uint16_t>(spriteListDataIndex_ + 2);
    if ((bus_.Read8(list + y) >> 5) == currentWorld_) {
        sublevelIDAndTileset_ = bus_.Read8(list + y - 1);
        sublevelStartingScreen_ = static_cast<uint8_t>(bus_.Read8(list + y) & 0x1F);
    }
    AdvanceSpriteListEntryWide();
}

// ---------------------------------------------------------------------------
// CODE_03C5F1/CODE_03C5FC/CODE_03C5FF: step past the entry just handled.
// A $XE entry is three bytes, everything else two.
// ---------------------------------------------------------------------------

void Game::FinishSpriteListEntry() {
    // CODE_03C5F1 re-reads the first byte to decide for itself.
    const uint8_t first = bus_.Read8(spriteListDataPointer_ + spriteListDataIndex_);
    if ((first & 0x0F) == 0x0E) {
        AdvanceSpriteListEntryWide();
        return;
    }
    AdvanceSpriteListEntry();
}

// CODE_03C5FC: a $XE entry is three bytes.
void Game::AdvanceSpriteListEntryWide() {
    ++spriteListDataIndex_;
    AdvanceSpriteListEntry();
}

// CODE_03C5FF: everything else is two.
void Game::AdvanceSpriteListEntry() {
    spriteListDataIndex_ = static_cast<uint8_t>(spriteListDataIndex_ + 2);
    unknownRAM073B_ = 0;
}

// ---------------------------------------------------------------------------
// CODE_03C5B6: past the end of the list. Lakitu's Spinies and the flying
// Cheep-Cheeps keep refilling slots from $06CB; a $0398 of 1 (the world
// 6 Toad cutscene) spawns a green Koopa instead.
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
// CODE_03CB2B: sprite IDs $37-$3E are shorthand for two or three Goombas
// or Koopas in a row, laid out $18 pixels apart.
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
    // $02/$03 hold the next sprite's X, advanced by $18 per spawn.
    scratch02_ = xHi;
    scratch03_ = xLo;
}

// ---------------------------------------------------------------------------
// CODE_03C60B -> DATA_03C62F: the initialization dispatch. Everything
// below ID $15 is a real enemy, and gets nudged down eight pixels (the
// sprite list stores the tile it stands on, not where it is drawn) and
// marked on-camera before its own routine runs.
// ---------------------------------------------------------------------------

void Game::InitializeSprite(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id < kSpriteID_BowserFireGenerator) {
        SlotWrite(kRAM_NorSpr_YPosLo, slot,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, slot) + 0x08));
        SlotWrite(kRAM_NorSpr_OffCameraFlag, slot, 0x01);
    }
    switch (id) {
        case kSpriteID_GreenKoopa:              // SMB1_NorSpr000/001/002_InitializationRt
        case kSpriteID_RedKoopa:
        case kSpriteID_BuzzyBeetle:
            InitWalkingEnemy(slot);
            break;
        case kSpriteID_RedKoopaNoLedgeWalk:     // SMB1_NorSpr003_InitializationRt
            InitWalkingEnemy(slot);
            SlotWrite(kRAM_NorSpr_SpriteStatusFlags, slot, 0x01);
            break;
        case kSpriteID_Goomba:                  // SMB1_NorSpr006_InitializationRt
            InitWalkingEnemy(slot);
            InitSpriteHitboxAndDirection(slot, 0x09);  // CODE_03C707
            break;
        case kSpriteID_StationaryGreenKoopa:    // the shared $03C69D RTS
        case kSpriteID_StationaryYellowParakoopa:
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
            break;
        case kSpriteID_SlowClockwiseFirebar:    // $03C81E and its four tails
        case kSpriteID_FastClockwiseFirebar:
        case kSpriteID_SlowCounterClockwiseFirebar:
        case kSpriteID_FastCounterClockwiseFirebar:
        case kSpriteID_LargeClockwiseFirebar:
            InitFirebar(slot);
            break;
        case kSpriteID_PulleyGirderPlatform:
            InitPulleyGirderPlatform(slot);
            break;
        case kSpriteID_VerticalMovingGirderPlatform:
            InitVerticalGirderPlatform(slot);
            break;
        case kSpriteID_ScreenWrappingUpMovingGirderPlatform:
            InitScreenWrappingUpPlatform(slot);
            break;
        case kSpriteID_ScreenWrappingDownMovingGirderPlatform:
            InitScreenWrappingDownPlatform(slot);
            break;
        case kSpriteID_HorizontalMovingGirderPlatform:
        case kSpriteID_RightMovingGirderPlatform:
            InitHorizontalGirderPlatform(slot);
            break;
        case kSpriteID_WeighedDownGirderPlatform:
            InitWeighedDownGirderPlatform(slot);
            break;
        case kSpriteID_UpMovingGirderPlatformLift:
            InitUpMovingLift(slot);
            break;
        case kSpriteID_DownMovingGirderPlatformLift:
            InitDownMovingLift(slot);
            break;
        case kSpriteID_Bowser:
            InitBowser(slot);
            break;
        case kSpriteID_HammerBro:
            InitHammerBro(slot);
            break;
        case kSpriteID_Blooper:                 // SMB1_NorSpr007_..._InitializationRt
            SlotWrite(kRAM_NorSpr_XSpeed, slot, 0x00);
            InitSpriteHitboxAndDirection(slot, 0x09);  // CODE_03C707
            break;
        case kSpriteID_BulletBill:
            InitBulletBill(slot);
            break;
        case kSpriteID_GreenSwimmingCheepCheep:
        case kSpriteID_RedSwimmingCheepCheep:
            InitSwimmingCheepCheep(slot);
            break;
        case kSpriteID_Podoboo:
            InitPodoboo(slot);
            break;
        case kSpriteID_PiranhaPlant:
            InitPiranhaPlant(slot);
            break;
        case kSpriteID_GreenBouncingParakoopa:
            InitBouncingParakoopa(slot);
            break;
        case kSpriteID_RedVerticalParakoopa:
            InitVerticalParakoopa(slot);
            break;
        case kSpriteID_GreenHorizontalParakoopa:
            InitHorizontalParakoopa(slot);
            break;
        case kSpriteID_Lakitu:
            InitLakitu(slot);
            break;
        case kSpriteID_Spiny:                   // CODE_03CBB5: the generators
        case kSpriteID_RedFlyingCheepCheepGenerator:
        case kSpriteID_BowserFireGenerator:
        case kSpriteID_FireworksGenerator:
        case kSpriteID_BulletBillGenerator:
            InitGeneratorSprite(slot);
            break;
        case kSpriteID_RemoveGenerators:
            InitRemoveGenerators(slot);
            break;
        case kSpriteID_PeachAndToad:            // SMB1_NorSpr035_..._InitializationRt
            SlotWrite(kRAM_NorSpr_YPosLo, slot, currentWorld_ == 0x07 ? 0x70 : 0xB8);
            break;
        default:
            // The rest of DATA_03C62F is the shared $03C69D RTS. The
            // power-up's and the vine's own entries are never reached
            // this way: a block spawns those, and Blocks.cpp calls
            // InitializePowerupSprite/InitializeVineSprite directly.
            break;
    }
}

// ---------------------------------------------------------------------------
// CODE_03C6D3 / CODE_03C71D / CODE_03C71F / CODE_03C726: the set-up the
// walking enemies share.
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
// CODE_03CCA8 -> DATA_03CCC4: the main dispatch. IDs below $15 all share
// SMB1_NorSprXXX_Sprites00To14_MainRt; everything above gets its own
// entry, indexed by id - $14.
// ---------------------------------------------------------------------------

void Game::RunSpriteMain(uint8_t slot) {
    const uint8_t id = SlotRead(kRAM_NorSpr_SpriteID, slot);
    if (id < kSpriteID_BowserFireGenerator) {
        RunWalkerSpriteMain(slot);
        return;
    }
    switch (id) {
        case kSpriteID_BulletBillGenerator:     // the shared $03CD08 RTS
        case kSpriteID_RemoveGenerators:
        case 0x19:
        case 0x1A:
        case 0x23:
        case kSpriteID_Flagpole:
        case kSpriteID_BulletBillLauncher:
            break;
        case kSpriteID_SlowClockwiseFirebar:    // the shared $03CD85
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
        case kSpriteID_UpMovingGirderPlatformLift:  // the shared $03CD8B
        case kSpriteID_DownMovingGirderPlatformLift:
            GirderLiftMain(slot);
            break;
        case kSpriteID_PulleyGirderPlatform:        // the shared $03CDA3
        case kSpriteID_VerticalMovingGirderPlatform:
        case kSpriteID_ScreenWrappingUpMovingGirderPlatform:
        case kSpriteID_ScreenWrappingDownMovingGirderPlatform:
        case kSpriteID_HorizontalMovingGirderPlatform:
        case kSpriteID_WeighedDownGirderPlatform:
        case kSpriteID_RightMovingGirderPlatform:
            GirderPlatformMain(slot);
            break;
        case kSpriteID_FireworksGenerator:
            FireworksGeneratorMain(slot);
            break;
        case kSpriteID_Powerup:
            PowerupMain();
            break;
        case kSpriteID_Vine:
            VineMain(slot);
            break;
        case kSpriteID_GoalObject:
            GoalObjectMain(slot);
            break;
        case kSpriteID_RedSpringboard:
            SpringboardMain(slot);
            break;
        case kSpriteID_WarpZone:
            WarpZoneMain(slot);
            break;
        case kSpriteID_PeachAndToad:
            PeachAndToadMain(slot);
            break;
        case kSpriteID_Bowser:
            BowserMain(slot);
            break;
        case kSpriteID_BowserFireGenerator:
            BowserFireGeneratorMain(slot);
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// SMB1_NorSprXXX_Sprites00To14_MainRt ($03CD12): the shared per-frame
// chain. Position bookkeeping, drawing, the three collision passes and
// the offscreen cull happen for every enemy whether or not its own
// routine runs -- only the behaviour in the middle is frozen by
// FreezeSpritesTimer.
// ---------------------------------------------------------------------------

void Game::RunWalkerSpriteMain(uint8_t slot) {
    SlotWrite(kRAM_NorSpr_OAMProperty, slot, 0x20);
    ComputeOffscreenFlags(static_cast<uint8_t>(slot + 1), 0x01);  // CODE_03FDCB
    ComputeScreenPosition(static_cast<uint8_t>(slot + 1), 0x01);  // CODE_03FD39
    DrawGenericSprite(slot);
    ComputeSpriteHitboxAndOffscreen(slot);                        // CODE_03E9CC
    HandleNormalSpriteLevelCollision(slot);
    SpriteToSpriteCollision(slot);                                // CODE_03E0C4
    PlayerSpriteContact(slot);                                    // CODE_03DE55
    if (freezeSpritesTimer_ == 0) {
        DispatchWalkerSpriteMain(slot);
    }
    CullSpriteOffCamera(slot);                                    // CODE_03DC03
}

// ---------------------------------------------------------------------------
// CODE_03CD37 -> DATA_03CD48: the 21 behaviours of IDs $00-$14.
// ---------------------------------------------------------------------------

void Game::DispatchWalkerSpriteMain(uint8_t slot) {
    switch (SlotRead(kRAM_NorSpr_SpriteID, slot)) {
        case kSpriteID_GreenKoopa:
        case kSpriteID_RedKoopa:
        case kSpriteID_BuzzyBeetle:
        case kSpriteID_RedKoopaNoLedgeWalk:
        case kSpriteID_StationaryGreenKoopa:
        case kSpriteID_Goomba:
        case kSpriteID_Spiny:
            SpriteWalkerMain(slot);
            break;
        case kSpriteID_HammerBro:
            HammerBroMain(slot);
            break;
        case kSpriteID_Blooper:
            BlooperMain(slot);
            break;
        case kSpriteID_BulletBill:
            BulletBillMain(slot);
            break;
        case kSpriteID_GreenSwimmingCheepCheep:
        case kSpriteID_RedSwimmingCheepCheep:
            SwimmingCheepCheepMain(slot);
            break;
        case kSpriteID_Podoboo:
            PodobooMain(slot);
            break;
        case kSpriteID_PiranhaPlant:
            PiranhaPlantMain(slot);
            break;
        case kSpriteID_GreenBouncingParakoopa:
            BouncingParakoopaMain(slot);
            break;
        case kSpriteID_RedVerticalParakoopa:
            VerticalParakoopaMain(slot);
            break;
        case kSpriteID_GreenHorizontalParakoopa:
            HorizontalParakoopaMain(slot);
            break;
        case kSpriteID_Lakitu:
            LakituMain(slot);
            break;
        case kSpriteID_RedFlyingCheepCheepGenerator:
            FlyingCheepCheepMain(slot);
            break;
        case kSpriteID_StationaryYellowParakoopa:  // the shared $03CD72 RTS
        case kSpriteID_UnknownEnemy:
            break;
    }
}

// ---------------------------------------------------------------------------
// CODE_03CF08: every Koopa, Buzzy Beetle, Goomba and Spiny runs this.
// The status flags pick between walking, sitting in a shell, sliding as
// a kicked shell and lying dead.
// ---------------------------------------------------------------------------

void Game::SpriteWalkerMain(uint8_t slot) {
    uint8_t y = 0;
    const uint8_t status = SlotRead(kRAM_NorSpr_SpriteStatusFlags, slot);
    bool applyGravityFirst = false;  // the CODE_03CF29 arm

    if ((status & 0x40) != 0) {
        applyGravityFirst = true;
    } else if (IsNegative(status)) {
        // straight to CODE_03CF45
    } else if ((status & 0x20) != 0) {
        // CODE_03CF76: dead, still falling off the screen.
        ApplySpriteGravity(slot, kWalkerGravity, kWalkerMaxFallSpeed);
        MoveSpriteHorizontally(slot);
        return;
    } else {
        const uint8_t state = static_cast<uint8_t>(status & 0x07);
        if (state == 0x00) {
            // straight to CODE_03CF45
        } else if (state == 0x05) {
            applyGravityFirst = true;
        } else if (state >= 0x03) {
            // CODE_03CF59: a stomped shell counting down to waking up.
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
            // CODE_03CF7C: a Goomba that has been squashed long enough
            // just disappears.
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
        // CODE_03CF29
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
            y = 1;  // CODE_03CF43
        }
    }

    // CODE_03CF45: move horizontally with a per-state bias, then put the
    // real speed back.
    const uint8_t xSpeed = SlotRead(kRAM_NorSpr_XSpeed, slot);
    if (IsNegative(xSpeed)) {
        y = static_cast<uint8_t>(y + 2);
    }
    SlotWrite(kRAM_NorSpr_XSpeed, slot, static_cast<uint8_t>(xSpeed + kWalkerSpeedBias[y]));
    MoveSpriteHorizontally(slot);
    SlotWrite(kRAM_NorSpr_XSpeed, slot, xSpeed);
}

// CODE_03C14C -> CODE_03C164: gravity for a sprite slot.
void Game::ApplySpriteGravity(uint8_t slot, uint8_t accel, uint8_t maxSpeed) {
    UpdateYPosition(static_cast<uint8_t>(slot + 1), 0x00, accel, 0x00, maxSpeed);
}

// CODE_03C0B5: the sprite half of the shared X-movement primitive.
uint8_t Game::MoveSpriteHorizontally(uint8_t slot) {
    return UpdateXPosition(static_cast<uint8_t>(slot + 1));
}

// SMB1_CheckPlayerPositionRelativeToSprite_X ($03E8BC): the high byte of
// (sprite X - player X), so a negative result means the player is to the
// right of the sprite.
int8_t Game::PlayerXRelativeToSprite(uint8_t slot) {
    bool carry = true;
    // The low byte goes to $00, which the Piranha Plant and the bullet
    // shooters read back as the distance.
    scratch00_ = SubWithBorrow(SlotRead(kRAM_NorSpr_XPosLo, slot), playerXPosLo_, carry);
    const uint8_t high =
        SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, slot), playerXPosHi_, carry);
    playerRelativeCarry_ = carry;
    return static_cast<int8_t>(high);
}

// ---------------------------------------------------------------------------
// CODE_03CDE2 / CODE_03CDE5: give the slot back. Slot 9 is the power-up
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

// CODE_03D56B: wipe every slot (Bowser falling into the lava, and a maze
// room restarting).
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

} // namespace Games::SMB1
