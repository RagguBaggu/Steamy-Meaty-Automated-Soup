// The SMB1 level engine: CODE_03AD74 (line 6203) and everything the
// player itself reaches -- the 13-state player machine (DATA_03AF28),
// the four physics handlers (DATA_03B39D), the horizontal/vertical
// movement primitives, the scroll trigger that feeds the column
// pipeline, the screen-position and offscreen bookkeeping every sprite
// shares, the level timer and the score adder.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only (the
// `else` of every `!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB1_E` ifdef). This
// code runs with the direct page at $0000, so a `.b $xx` operand is
// $00xx -- the $0700 TCD in the disassembly is only around the main
// loop's timer block, which Game.cpp already covers.
//
// The sprite engine (CODE_03C3B0 and the ~55 per-sprite routines) used
// to be stubbed at the bottom of this file while M2 was in progress.
// M3 landed, so those stubs are gone and the real routines live in
// Sprites.cpp / SpritesEnemies.cpp / SpritesScenery.cpp / SpritesBowser.cpp.

#include "Games/SMB1/Game.h"

#include <cstdint>
#include <utility>

#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

// The parallel player+sprite table bases live in Constants.h -- the
// fireball and sprite code index the same tables.

// SMB1_SpriteClippingValues (line 15747, $03E982): four bytes per hitbox
// size -- left, top, right, bottom displacement. Verified byte-exact
// against rom/ (index $09 is the USA `else` arm, $03,$0E,$0D,$14).
constexpr uint8_t kSpriteClippingValues[13][4] = {
    {0x02, 0x08, 0x0E, 0x20}, // 00 big player
    {0x03, 0x14, 0x0D, 0x20}, // 01 small player
    {0x02, 0x14, 0x0E, 0x20}, // 02 ducking player
    {0x02, 0x09, 0x0E, 0x15}, {0x00, 0x00, 0x18, 0x06}, {0x00, 0x00, 0x20, 0x0D},
    {0x00, 0x00, 0x30, 0x0D}, {0x00, 0x00, 0x08, 0x08}, {0x06, 0x04, 0x0A, 0x0C},
    {0x03, 0x0E, 0x0D, 0x14}, {0x04, 0x04, 0x1C, 0x1C}, {0x04, 0x04, 0x0C, 0x1C},
    {0x03, 0x07, 0x0D, 0x16},
};

// CODE_039FBD's level-entry tables (line 3995-4023), verified against rom/.
// DATA_039FA2 is only two bytes long, but CODE_039FF1 indexes it with
// the screen-exit flag and that flag is 2 for a vine, so the ROM reads
// straight on into DATA_039FA4. The ROM bytes are 28 18 | 38 28 08 00,
// so entry 2 is $38. Four entries here, indexed the same way its
// neighbour is, rather than a mask that can never reach the overlap.
constexpr uint8_t kEntryXPosByExit[4] = {0x28, 0x18, 0x38, 0x28};  // DATA_039FA2 (+DATA_039FA4)
constexpr uint8_t kEntryIndexByExit[4] = {0x38, 0x28, 0x08, 0x00}; // DATA_039FA4
constexpr uint8_t kEntryYPos[9] = {0x00, 0x20, 0xB0, 0x50, 0x00, 0x00, 0xB0, 0xB0, 0xF0}; // DATA_039FA8
// DATA_039FB1 is eight bytes long, but entrance index $08 is reachable
// (DATA_039FA4+2, which is what screen-exit kind 2 selects), so the ROM
// reads one byte past it into DATA_039FB9 and gets $0E -- priority bits
// 0, i.e. the player composited *behind* BG1. Nine entries here so the
// overlap is spelled out rather than masked away; wrapping index 8 back
// to 0 gave $2E and drew the player over the pipe he is rising out of.
constexpr uint8_t kEntryOAMProperty[9] = {0x2E, 0x0E, 0x2E, 0x2E, 0x2E,
                                          0x2E, 0x2E, 0x2E, 0x0E}; // DATA_039FB1 (+DATA_039FB9)
constexpr uint8_t kTimerHundredsByHeader[4] = {0x0E, 0x04, 0x03, 0x02}; // DATA_039FB9

// DATA_03A050 (line 4096): per world, the starting screen to resume a
// level at, packed as two nibbles (halves 1-2 and 3-4 of the world).
constexpr uint8_t kResumeScreenByWorld[16] = {
    0x56, 0x40, 0x65, 0x70, 0x66, 0x40, 0x66, 0x40,
    0x66, 0x40, 0x66, 0x60, 0x65, 0x70, 0x00, 0x00,
};

// DATA_03B323 (line 7090): per world, the coin count above which the
// hidden 1-up block can still be found in level 3.
constexpr uint8_t kHidden1upCoinThreshold[8] = {0x15, 0x23, 0x16, 0x1B, 0x17, 0x18, 0x23, 0x63};

// The free-movement debug step tables DATA_03AFE6/DATA_03AFE8.
constexpr uint8_t kDebugStepLo[2] = {0x03, 0xFD};
constexpr uint8_t kDebugStepHi[2] = {0x00, 0xFF};

// DATA_03AF0B/DATA_03AF0D: the camera-relative X the player is pinned to
// at the screen edges, and -- note the sense -- the one d-pad direction
// that *keeps* the speed there. CODE_03AEF9 is `CMP / BEQ skip / STZ`,
// so the speed is zeroed for every direction except this one: at the
// left edge only holding Right (walking back out) preserves it.
constexpr uint8_t kEdgeXDisplacement[2] = {0x00, 0x10};
constexpr uint8_t kEdgeKeepsSpeedDirection[2] = {kPad1_Right, kPad1_Left};

// The vine-climb side-step tables DATA_03B417/DATA_03B41B.
constexpr uint8_t kVineStepLo[4] = {0x0E, 0x04, 0xFC, 0xF2};
constexpr uint8_t kVineStepHi[4] = {0x00, 0x00, 0xFF, 0xFF};

// SetJumpAndGravityValues' tables (DATA_03B481.., line 7024, USA arm),
// verified against rom/ at $03B481. Indexed by the speed band the jump
// starts in (0-4), or 5/6 underwater.
constexpr uint8_t kJumpGravity[7] = {0x20, 0x20, 0x1E, 0x28, 0x28, 0x0D, 0x04};       // DATA_03B481 -> $0709
constexpr uint8_t kJumpFallGravity[7] = {0x70, 0x70, 0x60, 0x90, 0x90, 0x0A, 0x09};   // DATA_03B488 -> $070A
constexpr uint8_t kJumpYSpeed[7] = {0xFC, 0xFC, 0xFC, 0xFB, 0xFB, 0xFE, 0xFF};        // DATA_03B48F
constexpr uint8_t kJumpSubYSpeed[7] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00};     // DATA_03B496
constexpr uint8_t kMinimumXSpeeds[3] = {0xD8, 0xE8, 0xF0};                            // DATA_03B49D
constexpr uint8_t kMaximumXSpeeds[4] = {0x28, 0x18, 0x10, 0x0C};                      // DATA_03B4A0
constexpr uint8_t kXAccelerations[3] = {0xE4, 0x98, 0xD0};                            // DATA_03B4A4
constexpr uint8_t kVineYSpeed[3] = {0x00, 0xFF, 0x01};                                // DATA_03B4A7
constexpr uint8_t kVineSubYSpeed[3] = {0x00, 0x20, 0xFF};                             // DATA_03B4AA
constexpr uint8_t kAnimationSpeeds[3] = {0x02, 0x04, 0x07};                           // DATA_03B5ED (USA)

// The offscreen-bit tables CODE_03FE1E/CODE_03FE62 walk.
constexpr uint8_t kOffscreenMasks[16] = {
    0x7F, 0x3F, 0x1F, 0x0F, 0x07, 0x03, 0x01, 0x00,
    0x80, 0xC0, 0xE0, 0xF0, 0xF8, 0xFC, 0xFE, 0xFF,
};                                                                     // DATA_03FE0B
constexpr uint8_t kHorizontalOffscreenIndex[3] = {0x07, 0x0F, 0x07};   // DATA_03FE1B
constexpr uint8_t kVerticalOffscreenMasks[9] = {0x00, 0x08, 0x0C, 0x0E, 0x0F, 0x07, 0x03, 0x01, 0x00}; // DATA_03FE54
constexpr uint8_t kVerticalOffscreenIndex[3] = {0x04, 0x00, 0x04};     // DATA_03FE5D
constexpr uint8_t kVerticalScreenEdge[2] = {0xFF, 0x00};               // DATA_03FE60

// CODE_03FDC4/DATA_03FDC1: the slot displacement per sprite family.
constexpr uint8_t kSlotFamilyOffset[3] = {0x0B, 0x1A, 0x11};           // DATA_03FDC1

// DATA_03BD2E/DATA_03BD30 (USA at $03BD26): where in the digit tables a
// coin and a score award are added, per character.
constexpr uint8_t kCoinDigitOffset[2] = {0x17, 0x1D};
constexpr uint8_t kScoreDigitOffset[2] = {0x0B, 0x11};

// SMB1_PlayerPalettes: DATA_05ED91 (line 35556), USA at $05ED40.
constexpr uint32_t kROM_StarPowerPlayerPalettes = 0x05ED40;

// RAM_SMB1_TitleScreen_TopScoreMillionsDigit ($07C8): the base of the
// contiguous digit tables CODE_039D06 indexes into.
constexpr uint16_t kTblScoreDigitsBase = 0x07C8;
// RAM_SMB1_Player_MariosScoreMillionsDigit: where CODE_039D40's 999999 cap
// writes, whichever player's score overflowed.
constexpr uint16_t kRAM_MariosScoreMillionsDigit = 0x07CE;

// 6502 helpers: ADC/SBC with an explicit carry, and the signed tests the
// BPL/BMI branches make on a byte.
// AddWithCarry/SubWithBorrow live in Constants.h.
inline bool IsNegative(uint8_t v) { return (v & 0x80) != 0; }

} // namespace

// ---------------------------------------------------------------------------
// CODE_05C860 (line 31102): fold the A/X buttons of the "2" joypad byte
// into the B/Y bits of the "1" byte, so the level engine only ever reads
// the "1" byte. Which way round depends on the shell's controller-type
// setting in SRAM.
// ---------------------------------------------------------------------------

void Game::ApplyControllerTypeRemap() {
    if (bus_.Read8(kSRAM_ControllerTypeX) == 0) {
        for (int player = 0; player < 2; ++player) {
            controllerHold1_[player] |= static_cast<uint8_t>(controllerHold2_[player] & 0xC0);
            controllerPress1_[player] |= static_cast<uint8_t>(controllerPress2_[player] & 0xC0);
        }
        return;
    }
    // CODE_05C88B: B also counts as Y, then A/X replace B/Y outright.
    for (int player = 0; player < 2; ++player) {
        controllerHold1_[player] |= static_cast<uint8_t>((controllerHold1_[player] & 0x80) >> 1);
        controllerHold1_[player] = static_cast<uint8_t>((controllerHold1_[player] & 0x7F) |
                                                        (controllerHold2_[player] & 0xC0));
        controllerPress1_[player] |= static_cast<uint8_t>((controllerPress1_[player] & 0x80) >> 1);
        controllerPress1_[player] = static_cast<uint8_t>((controllerPress1_[player] & 0x7F) |
                                                         (controllerPress2_[player] & 0xC0));
    }
}

// ---------------------------------------------------------------------------
// CODE_03AD74 (line 6203): one frame of the level engine.
// ---------------------------------------------------------------------------

void Game::Gameplay() {
    if (playerCurrentPhysicsType_ == 0) {
        unknownRAM0E67_ = 0;
    }
    // The engine always reads player 1's byte; whose it is depends on
    // which character is active.
    controllerHold1_[0] = controllerHold1_[currentCharacter_];
    GuestPlayerFrame(); // not in the cartridge: a guest player (GuestPlayer.cpp)
    PlayerStateMachine();
    if (currentState_ < 0x03) {
        return;
    }
    // CODE_03AD8F
    ProcessPlayerFireballsAndBreath();
    bool loopWasCutShort = false;
    for (uint8_t slot = 0; slot < 0x0A; ++slot) {
        unknownRAM009E_ = slot;
        if (unknownRAM0E67_ != 0 && unknownRAM0E67_ == 0x7F) {
            loopWasCutShort = true;
            break;
        }
        SkinBeforeSlot(); // not in the cartridge: a pack's skinned sprites (E9, SmbReskinTags.inc)
        ProcessNormalSprite(slot);
        SkinAfterSlot(slot);
        if (unknownRAM0E67_ == 0) {
            DrawScoreSprite(slot);
        }
    }
    if (!loopWasCutShort) {
        ProcessContactSprites();
        if (unknownRAM0E67_ != 0) {
            unknownRAM0E67_ = 0x7F;
        }
    }
    GuestFrame(); // not in the cartridge: guest enemies (Games/Guest)
    GuestPlayerAfterContact(); // not in the cartridge: a guest player's stomp (GuestPlayer.cpp)
    // CODE_03ADBD
    ComputeOffscreenFlags(0, 0);
    ComputeScreenPosition(0, 0);
    if (guestPlayer_ != nullptr) {
        unknownRAM0755_ = ReadRam(0x03AD); // not in the cartridge: he is drawn instead, bar the scroll trigger
    } else {
        UploadPlayerPose();
    }
    unknownRAM009E_ = 1;
    ProcessBouncedBlockSprite(1);
    unknownRAM009E_ = 0;
    ProcessBouncedBlockSprite(0);
    RevertBouncedBlocks();
    ProcessCoinAndHammerSprites();
    ProcessBulletShooters();
    ProcessWhirlpools();
    ProcessFlagpole();
    DecrementLevelTimer();
    // CODE_03935F is an RTS in this build.

    // `LDA YPosHi / CMP #$02 / BPL CODE_03AE00` goes straight to the
    // star-power palette cycle with no test of the star timer, so a player
    // who has fallen below the level cycles the palette (and skips
    // CODE_03B2FD) whether or not he has a star. Until 2026-09-23 this
    // gated that path on the timer and fell into CODE_03AE23 otherwise;
    // found while porting SMBLL's identical CODE_0DAC0E. `BPL` is a signed
    // test of the difference, as in the fall check, so this is not
    // `YPosHi >= 2`.
    const bool belowLevel = !IsNegative(static_cast<uint8_t>(playerYPosHi_ - 0x02));
    if (belowLevel || timers0788_[0x27] != 0) { // StarPowerTimer
        if (!belowLevel && timers0788_[0x27] == 0x04 && genericTimer_ == 0) {
            SetLevelMusic();
        }
        // CODE_03AE00: the star flicker steps four times slower once the
        // timer is nearly out.
        uint8_t step = frameCounter_;
        if (timers0788_[0x27] < 0x08) {
            step = static_cast<uint8_t>(step >> 2);
        }
        ApplyStarPowerPalette(step);
    } else {
        // CODE_03AE12
        if (genericTimer_ == 0x01 && playerCurrentState_ != 0x0C) {
            SetLevelPalette();
        }
        SetPlayerColorMath(); // CODE_03AE23
    }
    // CODE_03AE26
    copyOfControllerABXYHeld_ = controllerABXYHeld_;
    controllerLeftRightHeld_ = 0;
    TriggerColumnPipeline();
}

// CODE_03AE2C: once the screen has scrolled a whole metatile, hand the
// column pipeline another two columns to decode.
void Game::TriggerColumnPipeline() {
    if (stripeImageToUpload_ == 0x06) {
        return;
    }
    if (unknownRAM071F_ == 0) {
        uint8_t columnProgress = ReadRam(0x073D);
        if (IsNegative(static_cast<uint8_t>(columnProgress - 0x20))) {
            return; // BMI: less than $20 pixels of scroll banked
        }
        // The ROM's SBC here runs with the carry SET, not clear: the
        // `CMP #$20` two instructions earlier sets carry whenever
        // A >= $20 unsigned, and the only way to reach the SBC is for the
        // BMI not to have been taken, which means A is in $20..$9F. So the
        // subtraction is a plain -$20, never -$21.
        //
        // Getting this wrong drained $073D by 33 pixels per column build
        // instead of 32, so the pipeline asked for a new column one pixel
        // later every time. That lag is cumulative, and it is what split
        // Layer 2's hills: CODE_03A295 samples the Layer 2 position only
        // at the END of each 8-step build, and CODE_049B35 rounds that
        // sample down with `(lo + $20) & $F0`, which absorbs at most 15
        // pixels of lateness. Once the drift passes 16 Layer-2 pixels the
        // emitter starts two tile columns further along than it should,
        // and the two columns it skipped keep the loader's $1024 fill
        // forever -- a blank vertical band through the scenery. At one
        // pixel per 32, that is one band roughly every 1024 pixels of
        // travel, which is why it showed up further into a level, got
        // worse the more the player backtracked, and never appeared in a
        // short scripted run.
        bool carry = true;
        WriteRam(0x073D, SubWithBorrow(columnProgress, 0x20, carry));
        bus_.Write8(kLevelColumnStripeBuffer, 0x00);
    }
    BufferLevelColumn();
}

// ---------------------------------------------------------------------------
// CODE_03AF21 (line 6441) -> DATA_03AF28: the player's own state machine.
// ---------------------------------------------------------------------------

void Game::PlayerStateMachine() {
    switch (playerCurrentState_) {
        case 0x00: PlayerState00_EnterLevelSetup(); break;
        case 0x01: PlayerState01_ClimbVine(); break;
        case 0x02: PlayerState02_EndOfVineClimb(); break;
        case 0x03: PlayerState03_InPipe(); break;
        case 0x04: PlayerState04_GrabbedFlagpole(); break;
        case 0x05: PlayerState05_LevelEndWalk(); break;
        case 0x06: PlayerState06_ShowLevelIntro(); break;
        case 0x07: PlayerState07_EnterLevel(); break;
        case 0x08: PlayerState08_Normal(); break;
        case 0x09: PlayerState09_Grow(); break;
        case 0x0A: PlayerState0A_Shrink(); break;
        case 0x0B: PlayerState0B_Dead(); break;
        case 0x0C: PlayerState0C_SizeChangeTail(); break;
        default: break;
    }
}

// CODE_039FBD (line 4024): put the player where the level (or the pipe/
// vine it was left through) says, and set up everything that depends on
// the level type. Reached as state 0, which the loader leaves set.
void Game::PlayerState00_EnterLevelSetup() {
    playerXPosHi_ = layer1XPosHi_;
    fallingGravity_ = 0x28;
    playerFacingDirection_ = 0x01;
    playerYPosHi_ = 0x01;
    playerCurrentPhysicsType_ = 0x00;
    --enabledJoypadMask_; // $00 -> $FF: every button is live again
    currentStartingScreen_ = 0;
    underwaterLevelFlag_ = (currentLevelType_ == 0) ? 0x01 : 0x00;

    uint8_t entrance = levelEntrancePositionIndex_;
    uint8_t exitKind = triggeredScreenExitFlag_;
    if (exitKind != 0 && exitKind != 0x01) {
        entrance = kEntryIndexByExit[exitKind & 0x03];
    }
    playerXPosLo_ = kEntryXPosByExit[exitKind & 0x03];
    playerYPosLo_ = kEntryYPos[entrance % 9];
    unknownRAM0256_ = kEntryOAMProperty[entrance % 9];
    ComputeHitbox(0, 0);
    SetLevelPalette();

    // CODE_03A00F: a fresh level (not a sublevel) gets its timer.
    if (unknownRAM0715_ != 0 && unknownRAM0757_ != 0) {
        timerDigits_[0] = kTimerHundredsByHeader[unknownRAM0715_ & 0x03];
        timerDigits_[2] = 0x01;
        timerDigits_[1] = 0x00;
        unknownRAM0757_ = 0x00;
        timers0788_[0x27] = 0x00; // StarPowerTimer
    }
    // CODE_03A02B: left the last area by a vine, so arrive on one.
    uint8_t breathSlot = 0x00;
    if (vineScreenExitFlag_ != 0) {
        playerCurrentPhysicsType_ = 0x03;
        SpawnBlockBounceSprite(0);
        WriteRam(0x0044, 0xF0); // BounceSpr_YPosLo+0
        InitializeVineSprite(0x00);
        breathSlot = 0x09; // the vine routine leaves X at $09
    }
    // CODE_03A044: X is whatever the path above left it as. Only the
    // slot-0 case is reachable (no water level is entered by a vine).
    if (currentLevelType_ == 0) {
        StartPlayerBreathBubble(breathSlot);
    }
    playerCurrentState_ = 0x07;
}

// CODE_03B1E3: riding a vine up out of the top of the screen.
void Game::PlayerState01_ClimbVine() {
    if (playerYPosHi_ == 0 && playerYPosLo_ < 0xE4) {
        TriggerScreenExit();
        return;
    }
    vineScreenExitFlag_ = 0x08;
    unknownRAM0E67_ = 0x08;
    playerCurrentPhysicsType_ = 0x03;
    DriveControllerFromEngine(kPad1_Up);
}

// CODE_03B1FD
void Game::TriggerScreenExit() {
    triggeredScreenExitFlag_ = 0x02;
    FadeOutAndRestartState();
}

// CODE_03B233: the top of the vine climb is done, warp out.
void Game::PlayerState02_EndOfVineClimb() {
    unknownRAM0E67_ = 0x01;
    enableMosaicFadesFlag_ = 0x01;
    WalkIntoPipe();
    // CODE_03B240 with Y = 2
    if (--playerWaitBeforeWarpingInPipe_ == 0) {
        triggeredScreenExitFlag_ = 0x02;
        FadeOutAndRestartState();
    }
}

// CODE_03B205: walking down (or along) a pipe.
void Game::PlayerState03_InPipe() {
    enableMosaicFadesFlag_ = 0x01;
    WriteRam(0x0218, 0x01);
    if ((frameCounter_ & 0x01) != 0) {
        MovePlayerY(0x01);
    }
    ScrollLevel();
    uint8_t exitKind = 0x00;
    if (warpZoneActiveFlag_ == 0) {
        exitKind = 0x01;
        if (currentLevelType_ == 0x03) {
            exitKind = 0x02;
        }
    }
    // CODE_03B240
    if (--playerWaitBeforeWarpingInPipe_ == 0) {
        triggeredScreenExitFlag_ = exitKind;
        FadeOutAndRestartState();
    }
}

// CODE_03B248: fade out and restart the level state machine from 0.
void Game::FadeOutAndRestartState() {
    fadeDirection_ = 0x01;
    unknownRAM0E67_ = 0x01;
    currentState_ = 0x00;
    copyOfDisableSpriteOAMResetFlag_ = 0x00;
}

// CODE_03B22B
void Game::MovePlayerY(uint8_t delta) {
    playerYPosLo_ = static_cast<uint8_t>(playerYPosLo_ + delta);
}

// CODE_03B259: walk the player to the middle of a pipe, then stop.
void Game::WalkIntoPipe() {
    playerXSpeed_ = 0x08;
    uint8_t held = 0x01;
    if ((playerXPosLo_ & 0x0F) == 0) {
        playerXSpeed_ = 0x00;
        held = 0x00;
    }
    DriveControllerFromEngine(held);
}

// CODE_03AFEA: the engine holds the controller this frame instead of the
// player, then runs the normal body.
void Game::DriveControllerFromEngine(uint8_t buttons) {
    controllerHold1_[0] = buttons;
    unknownRAM0B7A_ = 0x01;
    PlayerNormalBody();
}

// CODE_03B309: the frame the flagpole is grabbed.
void Game::PlayerState04_GrabbedFlagpole() {
    if (SlotRead(kRAM_NorSpr_SpriteID, 0x05) != kSpriteID_Flagpole) {
        ++playerCurrentState_;
        return;
    }
    unknownRAM0713_ = 0x00;
    uint8_t held = (playerYPosLo_ >= 0x9E) ? 0x00 : kPad1_Down;
    DriveControllerFromEngine(held);
}

// CODE_03B32B: the walk into the castle after the flagpole.
void Game::PlayerState05_LevelEndWalk() {
    // CODE_05CBE5 returns 1 while the player should still be walking and
    // 0 while the walk is holding them still (`BEQ CODE_03B340`).
    if (LevelEndWalkStep()) {
        DriveControllerFromEngine(kPad1_Right);
        if (playerYPosLo_ >= 0xAE) {
            disableScrollingFlag_ = 0x00;
        }
    }
    // CODE_03B340
    if (unknownRAM0746_ != 0x05) {
        return;
    }
    ReportLevelClear();  // not in the cartridge: the check catalogue (Randomizer/Checks.h)
    if (EndForeignLevel(ForeignResult::Cleared)) return; // not in the cartridge: a guest's level is over
    RandoLeaveToSlot(0); // not in the cartridge: the run moves on from the randomizer's slot
    // Not in the cartridge: a pack's campaign moves its own place on, the
    // hidden 1-up armed as below on the way into a world's fourth level.
    if (const std::optional<bool> fourth = CampaignFlagpole()) {
        if (*fourth && unknownRAM0748_ >= kHidden1upCoinThreshold[currentWorld_ & 0x07]) {
            ++canFindHidden1upFlag_;
        }
        currentStartingScreen_ = 0x00;
        SwapToOtherPlayer();
        LoadNextSublevel();
        return;
    }
    ++currentLevelNumberDisplay_;
    if (currentLevelNumberDisplay_ == 0x03) {
        if (unknownRAM0748_ >= kHidden1upCoinThreshold[currentWorld_ & 0x07]) {
            ++canFindHidden1upFlag_;
        }
    }
    // CODE_03B35F
    ++currentLevel_;
    currentStartingScreen_ = 0x00;
    SwapToOtherPlayer();
    LoadNextSublevel();
}

// CODE_03B368
void Game::LoadNextSublevel() {
    LoadLevelID();
    ++unknownRAM0757_;
    FadeOutAndRestartState();
}

// CODE_03A060 (line 4101): the player lost a life; either restart the
// level or hand over to the game-over screen.
void Game::PlayerState06_ShowLevelIntro() {
    if (EndForeignLevel(ForeignResult::Died)) return; // not in the cartridge: the host takes the life
    fadeDirection_ = 0x01;
    unknownRAM0E67_ = 0x01;
    copyOfDisableSpriteOAMResetFlag_ = 0x00;
    --playerCurrentLifeCount_;
    ++deaths_; // not in the cartridge: DeathLink's count of lives taken
    if (IsNegative(playerCurrentLifeCount_)) {
        RandoLeaveToSlot(0); // not in the cartridge: a continue restarts the slot's world
        currentState_ = 0x00;
        gameMode_ = 0x03;
        return;
    }
    // CODE_03A079: resume at the checkpoint the world table gives, as
    // long as the level has already scrolled past it.
    uint8_t index = static_cast<uint8_t>(currentWorld_ * 2);
    if ((currentLevelNumberDisplay_ & 0x02) != 0) {
        ++index;
    }
    uint8_t packed = kResumeScreenByWorld[index & 0x0F];
    uint8_t screen = ((currentLevelNumberDisplay_ & 0x01) != 0) ? packed
                                                                : static_cast<uint8_t>(packed >> 4);
    screen &= 0x0F;
    // `CMP $071A / BEQ keep / BCC keep / LDA #$00`: the checkpoint is kept
    // when it is at or behind the screen the camera reached, and only a
    // checkpoint *past* it is dropped. This was `>=` until 2026-09-23, which
    // restarted a death on exactly the checkpoint screen from the level's
    // start; found while porting SMBLL's identical CODE_0D9F97.
    if (screen > layer1XPosHi_) {
        screen = 0x00;
    }
    currentStartingScreen_ = screen;
    SwapToOtherPlayer();
    StartNextLevelAfterDeath();
}

// CODE_03A204
void Game::StartNextLevelAfterDeath() {
    LoadLevelID();
    if (unknownRAM1680_ == 0 && twoPlayerGameFlag_ == 0) {
        playerCurrentSize_ = 0x01;
        playerCurrentPowerUp_ = 0x00;
    }
    ++unknownRAM0757_;
    freezeSpritesTimer_ = 0x00;
    playerCurrentState_ = 0x00;
    currentState_ = 0x00;
    gameMode_ = 0x01;
}

// CODE_03A22B (line 4365): in a two-player game, swap every per-player
// variable with the other player's. Returns the original's carry: set
// means nothing was swapped.
bool Game::SwapToOtherPlayer() {
    if (twoPlayerGameFlag_ == 0 || IsNegative(otherPlayersLifeCount_)) {
        // CODE_03A280
        return unknownRAM0F03_ != 0;
    }
    std::swap(playerCurrentSize_, unknownRAM077F_);
    std::swap(playerCurrentPowerUp_, unknownRAM0780_);
    std::swap(hardModeActiveFlag_, unknownRAM0781_);
    currentCharacter_ ^= 0x01;
    unknownRAM0EC2_ = currentCharacter_;
    // The seven bytes from CurrentLifeCount ($075A) to CurrentLevel.
    std::swap(playerCurrentLifeCount_, otherPlayersLifeCount_);
    std::swap(currentStartingScreen_, otherPlayersStartingScreen_);
    std::swap(currentLevelNumberDisplay_, otherPlayersLevelNumberDisplay_);
    std::swap(canFindHidden1upFlag_, unknownRAM0764_);
    std::swap(playerCurrentCoinCount_, otherPlayersCoinCount_);
    std::swap(currentWorld_, otherPlayersWorld_);
    std::swap(currentLevel_, otherPlayersLevel_);
    std::swap(rando_[0], rando_[1]); // not in the cartridge: each player's randomizer slot
    std::swap(campaign_[0], campaign_[1]); // and campaign place (Campaign.cpp)
    return false;
}

// CODE_03AF42: the first frames of a level, before the player has
// control -- walking out of a pipe, dropping in, or just standing.
void Game::PlayerState07_EnterLevel() {
    if (triggeredScreenExitFlag_ == 0x02) {
        // CODE_03AF85
        if (vineScreenExitFlag_ == 0) {
            // `LDA YPosLo / CMP #$B0 / BNE / LDA #IntoPipe / STA SoundCh1 /
            // CODE_03AF96: STA $0E4E`: $0E4E gets whatever A holds -- the
            // sound ID on the frame the player is at $B0, and the player's
            // own Y on every other frame of the rise. This used to write
            // $0E4E only on the $B0 frame and leave it alone otherwise.
            uint8_t a = playerYPosLo_;
            if (playerYPosLo_ == 0xB0) {
                a = kSound0060_IntoPipe;
                soundCh1_ = a;
            }
            unknownRAM0E4E_ = a;
            MovePlayerY(0xFF);
            if (playerYPosLo_ >= 0x91) {
                return;
            }
        } else {
            // CODE_03AFA6: arriving at the bottom of a vine.
            if (ReadRam(0x0399) != 0x60) {
                return;
            }
            uint8_t disableInteraction = 0x00;
            // The held buttons are whatever A holds when CODE_03AFC2 calls
            // CODE_03AFEA, and the climbing branch leaves A = $08 there:
            // `LDA #$08 / STA $05B4` stores it but does not reload A, so
            // the same $08 is the pad value -- UP, which is what makes the
            // player climb. Only the not-yet-at-the-vine branch keeps
            // `LDA #!Joypad_DPadR>>8`. Holding Right in both meant the
            // player never climbed off the bottom of the screen, X never
            // reached $48, and state $07 never handed over to $08: the
            // engine kept driving the controller ($0B7A = 1), so the pause
            // menu would not open either -- a hard lock.
            uint8_t held = kPad1_Right;
            if (playerYPosLo_ >= 0x99) {
                playerCurrentPhysicsType_ = 0x03;
                disableInteraction = 0x01;
                WriteRam(0x05B4, 0x08);
                held = kPad1_Up;
            }
            playerDisableObjectInteractionFlag_ = disableInteraction;
            DriveControllerFromEngine(held);
            if (playerXPosLo_ < 0x48) {
                return;
            }
        }
    } else if (playerYPosLo_ < 0x30) {
        DriveControllerFromEngine(0x00);
        return;
    } else if (levelEntrancePositionIndex_ == 0x06 || levelEntrancePositionIndex_ == 0x07) {
        // CODE_03AF60: the level starts inside a pipe, walk out of it.
        if ((unknownRAM0256_ & 0xF0) != 0) {
            DriveControllerFromEngine(kPad1_Right);
            return;
        }
        WalkIntoPipe();
        if (--playerWaitBeforeWarpingInPipe_ != 0) {
            return;
        }
        fadeDirection_ = 0x01;
        enableMosaicFadesFlag_ = 0x01;
        ++unknownRAM0769_;
        ++currentLevel_;
        LoadNextSublevel();
        return;
    }
    // CODE_03AFCF: hand control to the player.
    unknownRAM0E4E_ = 0x00;
    playerCurrentState_ = 0x08;
    playerFacingDirection_ = 0x01;
    triggeredScreenExitFlag_ = 0x00;
    playerDisableObjectInteractionFlag_ = 0x00;
    vineScreenExitFlag_ = 0x00;
}

// CODE_03AFF4
void Game::PlayerState08_Normal() {
    unknownRAM0B7A_ = 0x00;
    PlayerNormalBody();
}

// CODE_03AFF7: what states 08, 0A and 0B share -- split the joypad byte
// into the three "held" mirrors, run the physics, move, and then check
// whether the player has fallen out of the level.
void Game::PlayerNormalBody() {
    if (playerCurrentState_ != 0x0B) {
        // Underwater the pad is ignored off the visible page and at its very
        // bottom: `LDY YPosHi / DEY / BNE zero` catches every page but 1,
        // then `YPosLo >= $D0` the bottom of page 1. This used to test only
        // the second half.
        if (currentLevelType_ == 0 && (playerYPosHi_ != 0x01 || playerYPosLo_ >= 0xD0)) {
            controllerHold1_[0] = 0x00;
        }
        controllerABXYHeld_ = static_cast<uint8_t>(controllerHold1_[0] & (kPad2_A | kPad1_B | kPad2_X | kPad1_Y));
        controllerLeftRightHeld_ = static_cast<uint8_t>(controllerHold1_[0] & (kPad1_Left | kPad1_Right));
        controllerUpDownHeld_ = static_cast<uint8_t>(controllerHold1_[0] & (kPad1_Up | kPad1_Down));
        // Ducking on the ground cancels left/right.
        if ((controllerUpDownHeld_ & kPad1_Down) != 0 && playerCurrentPhysicsType_ == 0 &&
            controllerLeftRightHeld_ != 0) {
            controllerLeftRightHeld_ = 0x00;
            controllerUpDownHeld_ = 0x00;
        }
    }
    // CODE_03B035: the shell's debug mode adds free movement and the
    // power-up/timer shortcuts. Off unless the SMAS debug flag is set.
    const bool guest = GuestPlayerSteps(); // not in the cartridge: a guest player moves the proxy
    if (guest) {
        GuestPlayerStep();
    } else if (guestPlayerEngine_) {
        RunPlayerPhysics(); // not in the cartridge: a guest player engine (SmbPlayerGuest.inc) never takes the debug arm
    } else if (bus_.Read8(kSRAM_EnableSMASDebugModeFlag) != 0) {
        RunDebugMovement();
    } else {
        RunPlayerPhysics();
    }
    // CODE_03B12C
    uint8_t hitbox = 0x01;
    if (playerCurrentSize_ == 0) {
        hitbox = playerIsDuckingFlag_ != 0 ? 0x02 : 0x00;
    }
    playerHitboxSizeIndex_ = hitbox;
    if (playerXSpeed_ != 0) {
        movementDirection_ = IsNegative(playerXSpeed_) ? 0x02 : 0x01;
    }
    if (!guestPlayerEngine_) { // not in the cartridge: a guest player engine's camera is the host's
        ScrollLevel();
    }
    if (guest) {
        GuestPlayerAfterScroll();
    }
    ComputeOffscreenFlags(0, 0);
    ComputeScreenPosition(0, 0);
    ComputeHitbox(0, 0);
    if (!guest) {
        HandlePlayerLevelCollision();
    } else {
        GuestPlayerTriggers(); // not in the cartridge: SMB1's triggers for a guest player
    }

    // CODE_03B155: the OAM priority the player is drawn with.
    if (playerYPosLo_ >= 0x40 && playerCurrentState_ != 0x05 && playerCurrentState_ != 0x07 &&
        playerCurrentState_ >= 0x04) {
        uint8_t bits = (playerCurrentState_ == 0x0B) ? 0x30 : 0x20;
        unknownRAM0256_ = static_cast<uint8_t>((unknownRAM0256_ & 0xCE) | bits);
    }
    if (guestPlayerEngine_) {
        return; // not in the cartridge: a guest player engine's pits are the host's
    }
    // CODE_03B189: fallen below the level.
    if (!IsNegative(static_cast<uint8_t>(playerYPosHi_ - 0x02))) {
        disableScrollingFlag_ = 0x01;
        uint8_t threshold = 0x04;
        bool belowLevel = true; // X in the original: 0 = this is a real death
        if (unknownRAM0759_ != 0 || unknownRAM0743_ == 0) {
            // CODE_03A1A4: a bonus room or the preview box means the fall
            // is just a transition, not a death.
            if (playerCurrentState_ != 0x0B) {
                if (unknownRAM0712_ == 0) {
                    unknownRAM0712_ = 0x01;
                    musicCh1_ = kLevelMusic_MarioDied;
                    unknownRAM0E67_ = playerYPosHi_;
                    playerCurrentSize_ = 0x01;
                    playerCurrentPowerUp_ = 0x00;
                }
                threshold = 0x06;
            }
        } else {
            belowLevel = false;
        }
        // CODE_03B1C8
        if (!IsNegative(static_cast<uint8_t>(playerYPosHi_ - threshold))) {
            if (!belowLevel) {
                // CODE_03B1D9: leave the bonus room instead of dying.
                vineScreenExitFlag_ = 0x00;
                TriggerScreenExit();
                ++triggeredScreenExitFlag_;
                return;
            }
            if (timers0788_[0x29] == 0) { // $07B1
                playerCurrentState_ = 0x06;
            }
        }
    }
}

// CODE_03B26E: growing after a mushroom.
void Game::PlayerState09_Grow() {
    if (freezeSpritesTimer_ == 0xF8) {
        // CODE_03B290
        if (playerSizeChangeAnimationFlag_ == 0) {
            unknownRAM070D_ = 0x00;
            ++playerSizeChangeAnimationFlag_;
            playerCurrentSize_ ^= 0x01;
        }
        return;
    }
    if (freezeSpritesTimer_ == 0xC4) {
        FinishSizeChange();
    }
}

// CODE_03B280: shrinking after a hit.
void Game::PlayerState0A_Shrink() {
    if (freezeSpritesTimer_ < 0xF0) {
        if (freezeSpritesTimer_ == 0xC8) {
            FinishSizeChange();
            return;
        }
        PlayerState08_Normal();
        return;
    }
    if (freezeSpritesTimer_ != 0xF0) {
        return;
    }
    // CODE_03B290
    if (playerSizeChangeAnimationFlag_ == 0) {
        unknownRAM070D_ = 0x00;
        ++playerSizeChangeAnimationFlag_;
        playerCurrentSize_ ^= 0x01;
    }
}

// CODE_03B2A4: the death fall.
void Game::PlayerState0B_Dead() {
    if (freezeSpritesTimer_ >= 0xF0) {
        return;
    }
    PlayerState08_Normal();
}

// CODE_03B2AE
void Game::FinishSizeChange() {
    freezeSpritesTimer_ = 0x00;
    SetLevelPalette();
    playerCurrentState_ = 0x08;
}

// CODE_03B2BA: the last frames of a size change, flickering the palette.
void Game::PlayerState0C_SizeChangeTail() {
    if (freezeSpritesTimer_ == 0xC0) {
        FinishSizeChange();
        SetPlayerColorMath();
        return;
    }
    ApplyStarPowerPalette(static_cast<uint8_t>((freezeSpritesTimer_ ^ 0xFF) << 1));
}

// CODE_03B2C4: copy one of the five 16-colour player palettes into the
// palette mirror's last two rows. `step` is shifted three more times, so
// only bits 5-6 pick the palette.
void Game::ApplyStarPowerPalette(uint8_t step) {
    uint16_t index = static_cast<uint16_t>((step << 3) & 0x0060);
    if (currentCharacter_ != 0) {
        index = static_cast<uint16_t>(index + 0x0020);
    }
    for (uint16_t y = 0x01E0; y < 0x0200; y += 2, index += 2) {
        uint16_t colour = static_cast<uint16_t>(bus_.Read8(kROM_StarPowerPlayerPalettes + index) |
                                                (bus_.Read8(kROM_StarPowerPlayerPalettes + index + 1) << 8));
        bus_.Write8(kPaletteMirror + y, static_cast<uint8_t>(colour & 0xFF));
        bus_.Write8(kPaletteMirror + y + 1, static_cast<uint8_t>(colour >> 8));
    }
    updateEntirePaletteFlag_ = 0x01;
}

// CODE_03B2FD: the player's normal colour-math/priority bits.
void Game::SetPlayerColorMath() {
    unknownRAM0256_ = static_cast<uint8_t>((unknownRAM0256_ & 0xF1) | 0x0E);
}

// ---------------------------------------------------------------------------
// Physics: CODE_03B373 and DATA_03B39D's four handlers.
// ---------------------------------------------------------------------------

// CODE_03B373
void Game::RunPlayerPhysics() {
    // `LDA #$00 / LDY size / BNE store / LDA physics / BNE skip / LDA
    // down`: a small player's flag is cleared every frame, a big one's is
    // set from Down on the ground and left alone in the air. This used to
    // skip the store for a small player in the air as well.
    if (playerCurrentSize_ != 0) {
        playerIsDuckingFlag_ = 0x00; // CODE_03B382 with A = 0
    } else if (playerCurrentPhysicsType_ == 0) {
        playerIsDuckingFlag_ = static_cast<uint8_t>(controllerUpDownHeld_ & kPad1_Down);
    }
    // CODE_03B385
    SetJumpAndGravityValues();
    if (playerSizeChangeAnimationFlag_ != 0) {
        return;
    }
    if (playerCurrentPhysicsType_ != 0x03) {
        timers0788_[0x09] = 0x18; // $0791: the vine side-step debounce
    }
    switch (playerCurrentPhysicsType_) {
        case 0x00: PlayerPhysics00_OnGround(); break;
        case 0x01: PlayerPhysics01_Jumping(); break;
        case 0x02: PlayerPhysics02_Falling(); break;
        case 0x03: PlayerPhysics03_ClimbingVine(); break;
        default: break;
    }
}

// SMB1_PlayerPhysics00_OnGround (line 7112)
void Game::PlayerPhysics00_OnGround() {
    UpdateSkidState();
    if (controllerLeftRightHeld_ != 0) {
        playerFacingDirection_ = controllerLeftRightHeld_;
    }
    AccelerateHorizontally(controllerLeftRightHeld_);
    unknownRAM06FF_ = UpdateXPosition(0);
}

// CODE_03B3BA: falling -- the jump's "hold to go higher" window is over.
void Game::PlayerPhysics02_Falling() {
    currentGravity_ = fallingGravity_;
    // `JMP CODE_03B3FC` -- past the underwater block. This used to call
    // the whole jump body, so a player falling underwater could turn to
    // face the d-pad and took the skid bookkeeping, neither of which the
    // console does.
    PlayerPhysicsAirborneTail();
}

// CODE_03B3C3: rising. Releasing B (or passing the minimum height)
// switches to the heavier falling gravity.
void Game::PlayerPhysics01_Jumping() {
    if (!IsNegative(playerYSpeed_)) {
        currentGravity_ = fallingGravity_;
    } else {
        uint8_t stillHeld = static_cast<uint8_t>(controllerABXYHeld_ & (kPad2_A | kPad1_B) &
                                                 copyOfControllerABXYHeld_);
        if (stillHeld == 0) {
            // `SEC / SBC YPosLo / CMP $0706 / BCC`: the CMP decides, and
            // the SBC's borrow is thrown away. This used to require no
            // borrow as well.
            const uint8_t risen = static_cast<uint8_t>(unknownRAM0708_ - playerYPosLo_);
            if (risen >= unknownRAM0706_) {
                currentGravity_ = fallingGravity_;
            }
        }
    }
    PlayerPhysics01_JumpBody();
}

// CODE_03B3E1: the shared tail of the jumping and falling handlers.
void Game::PlayerPhysics01_JumpBody() {
    if (underwaterLevelFlag_ != 0) {
        UpdateSkidState();
        if (playerYPosLo_ < 0x14) {
            currentGravity_ = 0x18;
        }
        if (controllerLeftRightHeld_ != 0) {
            playerFacingDirection_ = controllerLeftRightHeld_;
        }
    }
    PlayerPhysicsAirborneTail();
}

// CODE_03B3FC: accelerate, move, and fall -- where the falling handler
// joins the jump body.
void Game::PlayerPhysicsAirborneTail() {
    if (controllerLeftRightHeld_ != 0) {
        AccelerateHorizontally(controllerLeftRightHeld_);
    }
    unknownRAM06FF_ = UpdateXPosition(0);
    if (playerCurrentState_ == 0x0B) {
        currentGravity_ = 0x28;
    }
    ApplyPlayerGravity();
}

// SMB1_PlayerPhysics03_ClimbingVine (line 7185)
void Game::PlayerPhysics03_ClimbingVine() {
    bool carry = false;
    playerSubYPos_ = AddWithCarry(playerSubYPos_, playerSubYSpeed_, carry);
    uint8_t signExtend = IsNegative(playerYSpeed_) ? 0xFF : 0x00;
    playerYPosLo_ = AddWithCarry(playerYSpeed_, playerYPosLo_, carry);
    playerYPosHi_ = AddWithCarry(playerYPosHi_, signExtend, carry);

    uint8_t held = static_cast<uint8_t>(controllerLeftRightHeld_ & enabledJoypadMask_);
    if (held == 0) {
        timers0788_[0x09] = 0x00; // $0791
        return;
    }
    if (timers0788_[0x09] != 0) {
        return;
    }
    timers0788_[0x09] = 0x18;
    // The ROM's `LSR` here shifts **A**, which still holds the *held*
    // direction from the test above -- not the Y it has just loaded with
    // the facing. So bit 0 (Right) picks the step's direction, and the
    // facing only chooses between the big step and the small turning one:
    // index 0 = right while facing right (+$0E), 1 = right while facing
    // left (+$04), 2 = left while facing right (-$04), 3 = left while
    // facing left (-$0E).
    //
    // Reading it as the facing instead is a stall. Stepping right sets the
    // facing to "left" (on a vine the facing is which SIDE the player
    // clings to, so the `EOR #$03` below is right), and the next frame the
    // facing-left branch demands a grown vine -- which a flagpole does not
    // have -- so no further step ever happens. That is what pinned Mario
    // to the flagpole at the end of a level: the side probe re-grabbed him
    // through CODE_03E526 and snapped him back every frame, so he never
    // walked clear of the pole and $0746 never advanced.
    uint8_t index = 0x00;
    if ((held & kPad1_Right) == 0) {
        // Holding Left: only step across once the vine has grown enough.
        if (ReadRam(0x03AD) < 0x10) {
            return;
        }
        index += 2;
    }
    if (playerFacingDirection_ != 0x01) {
        ++index;
    }
    carry = false;
    playerXPosLo_ = AddWithCarry(playerXPosLo_, kVineStepLo[index & 0x03], carry);
    playerXPosHi_ = AddWithCarry(playerXPosHi_, kVineStepHi[index & 0x03], carry);
    playerFacingDirection_ = static_cast<uint8_t>(controllerLeftRightHeld_ ^ (kPad1_Left | kPad1_Right));
}

// CODE_03B4AD (line 7135): decide this frame's jump impulse (if the jump
// button was just pressed) and the acceleration/speed limits.
void Game::SetJumpAndGravityValues() {
    if (playerCurrentPhysicsType_ == 0x03) {
        // On a vine: up/down drive a fixed climb speed.
        uint8_t index = 0x00;
        uint8_t held = static_cast<uint8_t>(controllerUpDownHeld_ & enabledJoypadMask_);
        if (held != 0) {
            index = 0x01;
            if ((held & 0x08) != 0) {
                if ((frameCounter_ & 0x07) == 0) {
                    soundCh1_ = kSound0060_ClimbVine;
                }
            } else {
                index = 0x02;
            }
        }
        playerSubYSpeed_ = kVineSubYSpeed[index];
        playerYSpeed_ = kVineYSpeed[index];
        uint8_t animation = 0x08;
        if (!IsNegative(playerYSpeed_)) {
            animation = static_cast<uint8_t>(animation >> 1);
        }
        unknownRAM070C_ = animation;
        return;
    }
    // CODE_03B4E3: is this the frame a jump starts?
    bool startJump = false;
    // CODE_03B4E3 is `LDA $070E / BNE skip`: no jump starts while a
    // springboard is compressing. This read $078E until 2026-09-23 -- the
    // timer the springboard sets alongside $070E, but which counts down to
    // 0 at the top of a frame and is only reset later in it by the sprite
    // loop, so on that one frame a pressed jump started mid-compression.
    if (unknownRAM070E_ == 0) {
        uint8_t pressed = static_cast<uint8_t>(controllerABXYHeld_ & (kPad2_A | kPad1_B));
        if (pressed != 0 && (pressed & copyOfControllerABXYHeld_) == 0) {
            if (playerCurrentPhysicsType_ == 0) {
                startJump = true;
            } else if (underwaterLevelFlag_ != 0 &&
                       (timers0788_[0x02] != 0 || !IsNegative(playerYSpeed_))) {
                startJump = true; // CODE_03B4F5's swim-stroke path
            }
        }
    }
    if (startJump) {
        // CODE_03B50A
        timers0788_[0x02] = 0x20; // $078A
        playerSubYPos_ = 0x00;
        playerSubYSpeed_ = 0x00;
        unknownRAM0707_ = playerYPosHi_;
        unknownRAM0708_ = playerYPosLo_;
        playerCurrentPhysicsType_ = 0x01;
        // The `else` arm of the disassembly's
        // `if !Define_Global_ROMToAssemble&(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB1_E)`:
        // !ROM_SMAS_U is a different bit, so this port takes the NTSC
        // values, not the PAL-compensated $0A/$12/$1D/$22.
        uint8_t band = 0x00;
        if (absoluteXSpeed_ >= 0x09) {
            band = 0x01;
            if (absoluteXSpeed_ >= 0x10) {
                band = 0x02;
                if (absoluteXSpeed_ >= 0x19) {
                    band = 0x03;
                    if (absoluteXSpeed_ >= 0x1C) {
                        band = 0x04;
                    }
                }
            }
        }
        // CODE_03B53D
        unknownRAM0706_ = 0x01;
        if (underwaterLevelFlag_ != 0) {
            band = (ReadRam(0x027D) != 0) ? 0x06 : 0x05; // BulletShooterTimer
        }
        currentGravity_ = kJumpGravity[band];
        fallingGravity_ = kJumpFallGravity[band];
        playerSubYSpeed_ = kJumpSubYSpeed[band];
        playerYSpeed_ = kJumpYSpeed[band];
        if (underwaterLevelFlag_ != 0) {
            soundCh1_ = kSound0060_Swim;
            if (playerYPosLo_ < 0x14) {
                playerYSpeed_ = 0x00;
            }
        } else {
            soundCh2_ = kSound0061_Jump;
        }
    }
    // CODE_03B580: pick this frame's acceleration and speed limits.
    uint8_t speedIndex = 0x00;
    uint8_t accelIndex = 0x00;
    bool haveIndex = false;
    if (playerCurrentPhysicsType_ != 0) {
        // In the air, the limits are the ones the jump started with
        // unless the player was already running.
        if (absoluteXSpeed_ >= 0x19) { // the non-PAL arm; the E builds use $1D
            haveIndex = true; // CODE_03B5C0 with Y = 0
        }
        // Otherwise `BCC CODE_03B5A8` with Y and $00 still at the 0 the
        // routine opened with: CODE_03B5A8's own INY/INC $00 is what
        // makes them 1. Pre-setting them here as well landed on index 2,
        // which clamped an airborne player to $10/$F0 instead of
        // $18/$E8 -- visible only on a jump taken below $19, which no
        // earlier compare script ever took.
    } else {
        speedIndex = 0x01;
        if (currentLevelType_ != 0) {
            // CODE_03B591's skid test: holding away from the direction
            // of travel, or running with the dash button.
            speedIndex = 0x00;
            if (controllerLeftRightHeld_ == movementDirection_) {
                if ((controllerABXYHeld_ & (kPad2_X | kPad1_Y)) != 0) {
                    timers0788_[0x03] = 0x0A; // $078B: keep running briefly
                    haveIndex = true;         // CODE_03B5BB -> CODE_03B5C0, Y = 0
                } else if (timers0788_[0x03] != 0) {
                    haveIndex = true; // still coasting at running speed
                }
            }
        }
    }
    if (!haveIndex) {
        // CODE_03B5A8
        speedIndex = static_cast<uint8_t>(speedIndex + 1);
        accelIndex = static_cast<uint8_t>(accelIndex + 1);
        // `LDA $0703 / BNE` then `LDA $0700 / CMP #$21 / BCC`: the test
        // is $0703, the running-speed memory -- not $078B's coast timer.
        // Reading $078B here made the skid switch to the slower
        // deceleration the moment that timer expired, which the Mesen
        // compare caught at trace frame 119.
        if (unknownRAM0703_ == 0 && absoluteXSpeed_ < 0x21) {
            // stays at this index
        } else {
            accelIndex = static_cast<uint8_t>(accelIndex + 1);
        }
    }
    // CODE_03B5C0
    minimumXSpeed_ = kMinimumXSpeeds[speedIndex % 3];
    uint8_t maxIndex = speedIndex;
    if (playerCurrentState_ == 0x07) {
        maxIndex = 0x03;
    }
    maximumXSpeed_ = kMaximumXSpeeds[maxIndex & 0x03];
    xAccelerationLo_ = kXAccelerations[accelIndex % 3];
    xAccelerationHi_ = 0x00;
    if (playerFacingDirection_ != movementDirection_) {
        // Turning around doubles the acceleration.
        uint16_t doubled = static_cast<uint16_t>(xAccelerationLo_) << 1;
        xAccelerationLo_ = static_cast<uint8_t>(doubled & 0xFF);
        xAccelerationHi_ = static_cast<uint8_t>((xAccelerationHi_ << 1) | (doubled >> 8));
    }
}

// CODE_03B5F0: pick the walk/run animation speed, and notice a skid.
void Game::UpdateSkidState() {
    uint8_t index = 0x00;
    if (absoluteXSpeed_ < 0x1C) {
        index = 0x01;
        if (absoluteXSpeed_ < 0x0E) {
            index = 0x02;
        }
    } else {
        unknownRAM0703_ = absoluteXSpeed_;
        unknownRAM070C_ = kAnimationSpeeds[0];
        return;
    }
    uint8_t held = static_cast<uint8_t>(controllerHold1_[0] &
                                        (kPad1_Left | kPad1_Right | kPad1_Up | kPad1_Down |
                                         kPad1_Start | kPad1_Select | kPad1_Y));
    if (held != 0) {
        uint8_t direction = static_cast<uint8_t>(held & (kPad1_Left | kPad1_Right));
        if (direction == movementDirection_) {
            unknownRAM0703_ = 0x00;
        } else if (absoluteXSpeed_ < 0x0B) {
            // CODE_03B613: slow enough to just turn around.
            movementDirection_ = playerFacingDirection_;
            playerXSpeed_ = 0x00;
            playerSubXSpeed_ = 0x00;
        }
    }
    unknownRAM070C_ = kAnimationSpeeds[index % 3];
}

// CODE_03B62B (line 7250): accelerate (or decelerate) horizontally.
void Game::AccelerateHorizontally(uint8_t held) {
    uint8_t direction = static_cast<uint8_t>(held & enabledJoypadMask_);
    bool accelerateRight;
    if (direction != 0) {
        accelerateRight = (direction & 0x01) != 0; // LSR: bit 0 is "right"
    } else {
        if (playerXSpeed_ == 0) {
            absoluteXSpeed_ = 0x00;
            return;
        }
        accelerateRight = IsNegative(playerXSpeed_);
    }
    if (accelerateRight) {
        // CODE_03B63B
        bool carry = false;
        playerSubXSpeed_ = AddWithCarry(playerSubXSpeed_, xAccelerationLo_, carry);
        playerXSpeed_ = AddWithCarry(playerXSpeed_, xAccelerationHi_, carry);
        if (!IsNegative(static_cast<uint8_t>(playerXSpeed_ - maximumXSpeed_))) {
            playerXSpeed_ = maximumXSpeed_;
            absoluteXSpeed_ = playerXSpeed_;
            return;
        }
    } else {
        // CODE_03B658
        bool carry = true;
        playerSubXSpeed_ = SubWithBorrow(playerSubXSpeed_, xAccelerationLo_, carry);
        playerXSpeed_ = SubWithBorrow(playerXSpeed_, xAccelerationHi_, carry);
        if (IsNegative(static_cast<uint8_t>(playerXSpeed_ - minimumXSpeed_))) {
            playerXSpeed_ = minimumXSpeed_;
        }
    }
    // CODE_03B673: $0700 is |XSpeed|.
    uint8_t magnitude = playerXSpeed_;
    if (IsNegative(magnitude)) {
        magnitude = static_cast<uint8_t>((magnitude ^ 0xFF) + 1);
    }
    absoluteXSpeed_ = magnitude;
}

// CODE_03C0BC/CODE_03C0C2 (line 9195): move one slot horizontally by its
// X speed. Returns the number of whole pixels it moved, which the player
// hands to the scroll code as $06FF.
uint8_t Game::UpdateXPosition(uint8_t slot) {
    if (slot == 0 && unknownRAM070E_ != 0) {
        // Standing on a compressing springboard: `LDA $070E / BNE` to the
        // RTS (CODE_03C0BC), so the caller's `STA $06FF` scrolls the screen
        // by $070E -- the retail creep on a springboard (0 until 2026-09-24).
        return unknownRAM070E_;
    }
    uint8_t speed = SlotRead(kTblXSpeed, slot);
    uint8_t fraction = static_cast<uint8_t>(speed << 4);
    uint8_t whole = static_cast<uint8_t>(speed >> 4);
    if (whole >= 0x08) {
        whole |= 0xF0; // sign-extend the nibble
    }
    unknownRAM0EB6_ = whole; // CODE_03C0D6 stores it for whichever slot moved
    uint8_t signExtend = IsNegative(whole) ? 0xFF : 0x00;
    bool carry = false;
    SlotWrite(kTblSubXPos, slot, AddWithCarry(SlotRead(kTblSubXPos, slot), fraction, carry));
    bool carryOut = carry;
    SlotWrite(kTblXPosLo, slot, AddWithCarry(SlotRead(kTblXPosLo, slot), whole, carry));
    SlotWrite(kTblXPosHi, slot, AddWithCarry(SlotRead(kTblXPosHi, slot), signExtend, carry));
    return static_cast<uint8_t>((carryOut ? 1 : 0) + whole);
}

// CODE_03C105: apply this frame's gravity to the player.
void Game::ApplyPlayerGravity() {
    if (freezeSpritesTimer_ == 0 && unknownRAM070E_ != 0) {
        return;
    }
    UpdateYPosition(0, 0x00, currentGravity_, 0x00, 0x04);
}

// CODE_03C193 (line 9382): move one slot vertically, accelerating by
// `accel` up to `maxSpeed`. `applyFriction` is the sprite-only second
// half of the routine (it decelerates by `friction` towards -maxSpeed).
void Game::UpdateYPosition(uint8_t slot, uint8_t applyFriction, uint8_t accel, uint8_t friction,
                           uint8_t maxSpeed) {
    // The routine reads its arguments from $00 (accel), $02 (max) and, on
    // the friction path, $01 -- every caller stores them there first -- and
    // uses $07 for the sign extension. Recording them here keeps the
    // scratch bytes faithful for all of its callers at once.
    scratch00_ = accel;
    scratch02_ = maxSpeed;
    if (applyFriction != 0) {
        scratch01_ = friction;
    }
    bool carry = false;
    SlotWrite(kTblSubYPos, slot, AddWithCarry(SlotRead(kTblSubYPos, slot), SlotRead(kTblSubYSpeed, slot), carry));
    uint8_t ySpeed = SlotRead(kTblYSpeed, slot);
    uint8_t signExtend = IsNegative(ySpeed) ? 0xFF : 0x00;
    scratch07_ = signExtend; // `STY $07`
    SlotWrite(kTblYPosLo, slot, AddWithCarry(ySpeed, SlotRead(kTblYPosLo, slot), carry));
    SlotWrite(kTblYPosHi, slot, AddWithCarry(SlotRead(kTblYPosHi, slot), signExtend, carry));

    carry = false;
    SlotWrite(kTblSubYSpeed, slot, AddWithCarry(SlotRead(kTblSubYSpeed, slot), accel, carry));
    SlotWrite(kTblYSpeed, slot, AddWithCarry(SlotRead(kTblYSpeed, slot), 0x00, carry));
    // Clamp downwards at maxSpeed.
    if (!IsNegative(static_cast<uint8_t>(SlotRead(kTblYSpeed, slot) - maxSpeed)) &&
        SlotRead(kTblSubYSpeed, slot) >= 0x80) {
        SlotWrite(kTblYSpeed, slot, maxSpeed);
        SlotWrite(kTblSubYSpeed, slot, 0x00);
    }
    // CODE_03C1D4
    if (applyFriction == 0) {
        return;
    }
    uint8_t negativeMax = static_cast<uint8_t>((maxSpeed ^ 0xFF) + 1);
    scratch07_ = negativeMax; // `EOR #$FF / INC / STA $07`
    carry = true;
    SlotWrite(kTblSubYSpeed, slot, SubWithBorrow(SlotRead(kTblSubYSpeed, slot), friction, carry));
    SlotWrite(kTblYSpeed, slot, SubWithBorrow(SlotRead(kTblYSpeed, slot), 0x00, carry));
    if (IsNegative(static_cast<uint8_t>(SlotRead(kTblYSpeed, slot) - negativeMax)) &&
        SlotRead(kTblSubYSpeed, slot) < 0x80) {
        SlotWrite(kTblYSpeed, slot, negativeMax);
        SlotWrite(kTblSubYSpeed, slot, 0xFF);
    }
}

// ---------------------------------------------------------------------------
// CODE_03AE4E (line 6317): scroll the level after the player has moved,
// then pin the player inside the screen.
// ---------------------------------------------------------------------------

void Game::ScrollLevel() {
    unknownRAM06FF_ = static_cast<uint8_t>(unknownRAM06FF_ + ReadRam(0x03A1));
    bool scrolled = false;
    if (disableScrollingFlag_ == 0 && unknownRAM0755_ >= 0x50 && timers0788_[0x05] == 0) {
        // CODE_03AE60: the player is past the middle of the screen and
        // is not being pushed back by a wall.
        uint8_t amount = unknownRAM06FF_;
        if (!IsNegative(static_cast<uint8_t>(amount - 1))) {
            // The screen lags one pixel behind the player unless they are
            // more than $70 into it.
            if (amount >= 0x02) {
                amount = static_cast<uint8_t>(amount - 1);
            }
            if (unknownRAM0755_ >= 0x70) {
                amount = unknownRAM06FF_;
            }
            ScrollScreenBy(amount); // CODE_03AE82
            scrolled = true;
        }
    }
    if (!scrolled) {
        unknownRAM0775_ = 0x00;
        ClampPlayerToScreenEdges(); // falls into CODE_03AED8
    }
}

// CODE_03AED8: if the player has walked into either screen edge, put them
// back on it and cancel the speed they walked in with. The scroll step
// (CODE_03AE82) ends in a `BRA` to this, so it runs once per frame whether
// or not the screen scrolled -- and also when the end-of-castle
// cutscene calls the scroll step on its own.
void Game::ClampPlayerToScreenEdges() {
    uint8_t offscreen = ComputeHorizontalOffscreenBits(0);
    uint8_t edge = 0xFF;
    if ((offscreen & 0x80) != 0) {
        edge = 0x00; // off the left edge
    } else if ((offscreen & 0x20) != 0) {
        edge = 0x01; // off the right edge
    }
    if (edge != 0xFF) {
        bool carry = true;
        playerXPosLo_ = SubWithBorrow(ReadRam(static_cast<uint16_t>(0x071C + edge)),
                                      kEdgeXDisplacement[edge], carry);
        playerXPosHi_ = SubWithBorrow(ReadRam(static_cast<uint16_t>(0x071A + edge)), 0x00, carry);
        if (controllerLeftRightHeld_ != kEdgeKeepsSpeedDirection[edge]) {
            playerXSpeed_ = 0x00;
        }
    }
    // CODE_03AF05
    WriteRam(0x03A1, 0x00);
}

// CODE_03AE82: move the camera `amount` pixels right and pull the three
// layers' scroll positions along with it. Entered on its own by the
// end-of-castle cutscene, which scrolls without a player to follow.
void Game::ScrollScreenBy(uint8_t amount) {
    unknownRAM0775_ = amount;
    WriteRam(0x073D, static_cast<uint8_t>(ReadRam(0x073D) + amount));
    uint16_t layer1 = static_cast<uint16_t>(unknownRAM071C_ | (layer1XPosHi_ << 8));
    layer1 = static_cast<uint16_t>(layer1 + amount);
    // Both of these are 16-bit stores in the original.
    uint16_t layer2 = static_cast<uint16_t>(layer1 >> 1);
    uint16_t layer3 = static_cast<uint16_t>(layer1 >> 2);
    layer2XPosLo_ = static_cast<uint8_t>(layer2 & 0xFF);
    layer2XPosHi_ = static_cast<uint8_t>(layer2 >> 8);
    layer3XPosLo_ = static_cast<uint8_t>(layer3 & 0xFF);
    layer3XPosHi_ = static_cast<uint8_t>(layer3 >> 8);
    unknownRAM071C_ = static_cast<uint8_t>(layer1 & 0xFF);
    layer1XPosLo_ = unknownRAM071C_;
    scratch0042_ = static_cast<uint16_t>((scratch0042_ & 0xFF00) | unknownRAM071C_);
    layer1XPosHi_ = static_cast<uint8_t>(layer1 >> 8);
    scratch0042_ = static_cast<uint16_t>((scratch0042_ & 0x00FF) | (layer1XPosHi_ << 8));
    unknownRAM0778_ = static_cast<uint8_t>((unknownRAM0778_ & 0xFE) | (layer1XPosHi_ & 0x01));
    unknownRAM071B_ = ComputeRightEdgeScreen();
    timers0788_[0x19] = 0x08; // $07A1
    ClampPlayerToScreenEdges(); // `BRA CODE_03AED8`
}

// ---------------------------------------------------------------------------
// The screen-position and offscreen bookkeeping every sprite shares:
// CODE_03FD58 (line 18410+) and CODE_03FDDB.
// ---------------------------------------------------------------------------

// CODE_03FD58: where is this slot on screen, and how far from the camera?
void Game::ComputeScreenPosition(uint8_t slot, uint8_t entry) {
    SlotWrite(kTblScreenY, entry, SlotRead(kTblYPosLo, slot));
    if (unknownRAM000E_ != 0 && playerXPosLo_ == 0) {
        playerXPosLo_ = 0x28;
    } else {
        bool carry = true;
        SlotWrite(kTblScreenXLo, entry, SubWithBorrow(SlotRead(kTblXPosLo, slot), unknownRAM071C_, carry));
        SlotWrite(kTblScreenXHi, entry, SubWithBorrow(SlotRead(kTblXPosHi, slot), layer1XPosHi_, carry));
    }
    // CODE_03FD80: the signed distance from the camera, as a word.
    uint16_t position = static_cast<uint16_t>(SlotRead(kTblXPosLo, slot) |
                                              (SlotRead(kTblXPosHi, slot) << 8));
    uint16_t distance = static_cast<uint16_t>(position - scratch0042_);
    uint16_t address = static_cast<uint16_t>(kTblDistanceFromCamera + entry * 2);
    WriteRam(address, static_cast<uint8_t>(distance & 0xFF));
    WriteRam(static_cast<uint16_t>(address + 1), static_cast<uint8_t>(distance >> 8));
}

// CODE_03FDDB: pack the horizontal and vertical offscreen bits into
// $03D0,y and split them into the two halves the drawing code reads.
void Game::ComputeOffscreenFlags(uint8_t slot, uint8_t entry) {
    uint8_t horizontal = ComputeHorizontalOffscreenBits(slot);
    uint8_t vertical = ComputeVerticalOffscreenBits(slot);
    // CODE_03FDFF keeps the horizontal mask's high nibble and the whole
    // vertical mask, then CODE_03FDDB packs vertical into the high half.
    uint8_t bits = static_cast<uint8_t>((vertical << 4) | (horizontal >> 4));
    SlotWrite(kTblOffscreenBits, entry, bits);
    SlotWrite(kTblOffscreenLo, entry, static_cast<uint8_t>((bits >> 2) & 0x01));
    SlotWrite(kTblOffscreenHi, entry, static_cast<uint8_t>(bits >> 3));
}

// CODE_03FE1E: how far off the left/right of the screen this slot is.
uint8_t Game::ComputeHorizontalOffscreenBits(uint8_t slot) {
    uint8_t index = 0x00;
    for (int y = 1; y >= 0; --y) {
        bool carry = true;
        uint8_t low = SubWithBorrow(ReadRam(static_cast<uint16_t>(0x071C + y)),
                                    SlotRead(kTblXPosLo, slot), carry);
        uint8_t high = SubWithBorrow(ReadRam(static_cast<uint16_t>(0x071A + y)),
                                     SlotRead(kTblXPosHi, slot), carry);
        index = kHorizontalOffscreenIndex[y];
        if (!IsNegative(high)) {
            index = kHorizontalOffscreenIndex[y + 1];
            if (IsNegative(static_cast<uint8_t>(high - 0x01))) {
                // Within one screen: refine by the low byte.
                index = RefineOffscreenIndex(low, 0x38, 0x08, index, y);
            }
        }
        if (kOffscreenMasks[index & 0x0F] != 0) {
            break;
        }
    }
    return kOffscreenMasks[index & 0x0F];
}

// CODE_03FE62: the same, vertically.
uint8_t Game::ComputeVerticalOffscreenBits(uint8_t slot) {
    uint8_t index = 0x00;
    for (int y = 1; y >= 0; --y) {
        bool carry = true;
        uint8_t low = SubWithBorrow(kVerticalScreenEdge[y], SlotRead(kTblYPosLo, slot), carry);
        uint8_t high = SubWithBorrow(0x01, SlotRead(kTblYPosHi, slot), carry);
        index = kVerticalOffscreenIndex[y];
        if (!IsNegative(high)) {
            index = kVerticalOffscreenIndex[y + 1];
            if (IsNegative(static_cast<uint8_t>(high - 0x01))) {
                index = RefineOffscreenIndex(low, 0x20, 0x04, index, y);
            }
        }
        if (kVerticalOffscreenMasks[index % 9] != 0) {
            break;
        }
    }
    return kVerticalOffscreenMasks[index % 9];
}

// CODE_03FE97: turn a sub-screen distance into a table index.
uint8_t Game::RefineOffscreenIndex(uint8_t distance, uint8_t limit, uint8_t bias, uint8_t fallback,
                                   int y) const {
    if (distance >= limit) {
        return fallback;
    }
    uint8_t index = static_cast<uint8_t>((distance >> 3) & 0x07);
    if (y < 1) {
        index = static_cast<uint8_t>(index + bias);
    }
    return index;
}

// CODE_03EA2D (line 15850): expand one slot's hitbox-size index into the
// four screen-space boundaries the collision code compares against.
void Game::ComputeHitbox(uint8_t slot, uint8_t entry) {
    uint8_t screenY = SlotRead(kTblScreenY, entry);
    uint8_t screenX = SlotRead(kTblScreenXLo, entry);
    // The screen position comes from the entry, but the four output
    // bytes are indexed by the slot (the original's Y = X*4).
    uint16_t out = static_cast<uint16_t>(kTblHitboxLeft + slot * 4);
    const uint8_t* clip = kSpriteClippingValues[SlotRead(kTblHitboxSize, slot) % 13];
    WriteRam(out, static_cast<uint8_t>(screenX + clip[0]));              // left
    WriteRam(static_cast<uint16_t>(out + 2), static_cast<uint8_t>(screenX + clip[2])); // right
    WriteRam(static_cast<uint16_t>(out + 1), static_cast<uint8_t>(screenY + clip[1])); // top
    WriteRam(static_cast<uint16_t>(out + 3), static_cast<uint8_t>(screenY + clip[3])); // bottom
}

// ---------------------------------------------------------------------------
// CODE_03B7DE (line 7818): the level timer.
// ---------------------------------------------------------------------------

void Game::DecrementLevelTimer() {
    if (gameMode_ == 0 || playerCurrentState_ < 0x08 || playerCurrentState_ == 0x0B ||
        !IsNegative(static_cast<uint8_t>(playerYPosHi_ - 0x02)) || timers0788_[0x07] != 0) {
        return;
    }
    if (timerDigits_[0] == 0 && timerDigits_[1] == 0 && timerDigits_[2] == 0) {
        // CODE_03B82F: time up.
        playerCurrentPowerUp_ = 0x00;
        HurtOrKillPlayer();
        ++unknownRAM0759_;
        return;
    }
    if (timerDigits_[0] == 0x01 && timerDigits_[1] == 0 && timerDigits_[2] == 0) {
        soundCh1_ = kSound0060_IncreaseMusicTempo;
    }
    timers0788_[0x07] = 0x18; // WaitBeforeDecrementingTimer
    addToScoreBuffer_[5] = 0xFF;
    if (freeMovementDebugFlag_ == 0) {
        AddToScore(0x23);
    }
    BufferScoreDigits(0xA4);
}

// ---------------------------------------------------------------------------
// CODE_039D06 (line 3662): add the six-digit buffer at $0145 into the
// digit run that starts `digitOffset` bytes past $07C8.
// ---------------------------------------------------------------------------

void Game::AddToScore(uint8_t digitOffset) {
    bool skip = gameMode_ == 0x00;
    if (!skip && gameMode_ == 0x02 && currentState_ != 0x05) {
        skip = true;
    }
    if (!skip) {
        int y = digitOffset;
        for (int x = 5; x >= 0; --x, --y) {
            uint16_t digitAddress = static_cast<uint16_t>(kTblScoreDigitsBase + y);
            uint8_t sum = static_cast<uint8_t>(addToScoreBuffer_[x] + ReadRam(digitAddress));
            if (IsNegative(sum)) {
                // CODE_039D39: borrow from the digit below.
                WriteRam(static_cast<uint16_t>(0x0144 + x), static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(0x0144 + x)) - 1));
                sum = 0x09;
            } else if (sum >= 0x0A) {
                if (x == 0) {
                    // CODE_039D40 with X = 0: the leading digit overflowed,
                    // so the score caps at 999999. `LDX #$05 / LDA #$09 /
                    // STA MariosScoreMillionsDigit,x / DEX / BNE` fills the
                    // five lower digits -- of *Mario's* run at $07CE, even
                    // when this was Luigi's score, which is the original's
                    // own quirk -- and `LDA #$13 / SBC #$0A` makes this
                    // digit 9 too. Until 2026-09-23 the port wrapped to
                    // 0xxxxx instead.
                    for (int i = 5; i >= 1; --i) {
                        WriteRam(static_cast<uint16_t>(kRAM_MariosScoreMillionsDigit + i), 0x09);
                    }
                    sum = 0x09;
                } else {
                    // CODE_039D50: carry into the digit above.
                    sum = static_cast<uint8_t>(sum - 0x0A);
                }
                // `INC $0144,x` runs on both paths; with X = 0 it lands on
                // $0144, which the clear below zeroes anyway.
                WriteRam(static_cast<uint16_t>(0x0144 + x),
                         static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(0x0144 + x)) + 1));
            }
            WriteRam(digitAddress, sum);
        }
    }
    // CODE_039D2E: the buffer is consumed either way.
    for (int x = 6; x >= 0; --x) {
        WriteRam(static_cast<uint16_t>(0x0144 + x), 0x00);
    }
}

// CODE_03BD34: the player picked up a coin.
void Game::GivePlayerCoin() {
    addToScoreBuffer_[5] = 0x01; // $014A
    AddToScore(kCoinDigitOffset[currentCharacter_ & 0x01]);
    ++playerCurrentCoinCount_;
    if (playerCurrentCoinCount_ == 0x64) {
        playerCurrentCoinCount_ = 0x00;
        GiveExtraLife();
        soundCh3_ = kSound0063_1up;
    }
    addToScoreBuffer_[4] = 0x02; // $0149
    AddScoreAndBufferStripe();
}

// CODE_03BD5D
void Game::AddScoreAndBufferStripe() {
    if (GuestReportsScore()) return; // not in the cartridge: a guest's points are the host's (Games/Guest)
    AddToScore(kScoreDigitOffset[currentCharacter_ & 0x01]);
    BufferScoreStripeForCharacter();
}

// ---------------------------------------------------------------------------
// CODE_03DF52 (line 14119): the player was hit. Big players shrink,
// small players die.
// ---------------------------------------------------------------------------

void Game::HurtOrKillPlayer() {
    if (GuestReportsHurt()) return; // not in the cartridge: a guest's hurt is the host's (Games/Guest)
    if (GuestPlayerHurt()) return;  // not in the cartridge: a guest player's own damage (GuestPlayer.cpp)
    if (playerCurrentPowerUp_ != 0) {
        // Not in the cartridge (Options::forgivingDamage): a fire player
        // who is hit keeps his size and loses only the flower -- the hurt
        // sound, the palette rebuilt for super, and the hurt timer's usual
        // blinking invulnerability. No shrink, so no size-change freeze.
        if (options_.forgivingDamage && playerCurrentPowerUp_ == 0x02) {
            playerCurrentPowerUp_ = 0x01;
            timers0788_[0x26] = 0x08; // HurtTimer
            soundCh1_ = kSound0060_IntoPipe;
            SetLevelPalette();
            return;
        }
        playerCurrentPowerUp_ = 0x00;
        timers0788_[0x26] = 0x08; // HurtTimer
        soundCh1_ = kSound0060_IntoPipe;
        SetLevelPalette();
        // CODE_03DF6A with A = $0A
        playerCurrentState_ = 0x0A;
        playerCurrentPhysicsType_ = 0x01;
        freezeSpritesTimer_ = 0xFF;
        unknownRAM0775_ = 0x00;
        return;
    }
    // CODE_03DF7C: kill the player.
    playerXSpeed_ = 0x00;
    playerCurrentSize_ = 0x01;
    SetLevelPalette();
    musicCh1_ = kLevelMusic_MarioDied;
    unknownRAM0E67_ = kLevelMusic_MarioDied;
    disableScrollingFlag_ = kLevelMusic_MarioDied;
    playerYSpeed_ = 0xFC;
    playerCurrentState_ = 0x0B;
    playerCurrentPhysicsType_ = 0x01;
    freezeSpritesTimer_ = 0xFF;
    unknownRAM0775_ = 0x00;
}

// ---------------------------------------------------------------------------
// CODE_03B03E (line 6595): the arm CODE_03B035 takes when the shell's
// debug flag is set. A and X change the player's power-up, Select
// toggles free movement, and while free movement is on the D-pad walks
// the player through the level with no physics at all. R plus a
// direction is the timer/1up shortcut set.
// ---------------------------------------------------------------------------

// DATA_03AFE6 and DATA_03AFE8 ($03AFE6, unshifted), verified byte-exact
// against rom/: the free-movement step, +3 or -3, as a low byte and the
// high byte that goes with it. The routine indexes them as one window
// from `DATA_03AFE6-$01,y`, so holding left and right at once (y = 3)
// reads two bytes past the pair -- reproduced here rather than clamped.
constexpr uint8_t kFreeMovementSteps[6] = {0x03, 0xFD, 0x00, 0xFF, 0x8D, 0xF4};

void Game::DebugSetPowerUp(uint8_t powerUp) {
    // CODE_03B03E's A/X arm writes the pair, and its B arm follows a size
    // change with CODE_049A88; together they are a clean switch.
    playerCurrentPowerUp_ = powerUp;
    playerCurrentSize_ = powerUp == 0 ? 0x01 : 0x00;
    SetLevelPalette(); // CODE_049A88
}

void Game::RunDebugMovement() {
    // CODE_03B03E: A makes the player small-with-mushroom, X small-with-
    // flower. Both read the pad $0EC3 selects, not the player's own.
    const uint8_t abxy = controllerHold2_[unknownRAM0EC3_ & 0x01];
    if ((abxy & (kPad2_A | kPad2_X)) != 0) {
        playerCurrentSize_ = 0x00;
        playerCurrentPowerUp_ = ((abxy & kPad2_A) != 0) ? 0x01 : 0x02;
    }
    // CODE_03B060: Select toggles free movement, and bit 5 of the same
    // flag shifted down to bit 0 is what stops sprites interacting.
    if ((controllerPress1_[0] & kPad1_Select) != 0) {
        freeMovementDebugFlag_ = static_cast<uint8_t>(kPad1_Select ^ freeMovementDebugFlag_);
        playerDisableObjectInteractionFlag_ = static_cast<uint8_t>(freeMovementDebugFlag_ >> 5);
    }
    if (freeMovementDebugFlag_ == 0) {
        RunPlayerPhysics(); // CODE_03B129
        return;
    }
    // CODE_03B07D: free movement keeps the player invincible.
    timers0788_[0x27] = 0x10; // Player_StarPowerTimer $07AF
    const uint8_t shortcutPad = controllerHold2_[currentCharacter_ & 0x01];
    if ((shortcutPad & kPad2_R) != 0 && (frameCounter_ & 0x07) == 0) {
        // CODE_03B097: R plus a direction. Right fills the timer, left
        // empties it and leaves free movement, up is an extra life.
        const uint8_t held = controllerHold1_[0];
        if ((held & kPad1_Right) != 0) {
            timerDigits_[0] = 0x09;
            timerDigits_[1] = 0x09;
            timerDigits_[2] = 0x09;
        } else if ((held & kPad1_Left) != 0) {
            timerDigits_[0] = 0x00;
            timerDigits_[1] = 0x00;
            timerDigits_[2] = 0x00;
            freeMovementDebugFlag_ = 0x00;
        } else if ((held & kPad1_Down) != 0) {
            // CODE_03B0CA is a bare JMP to the tail.
        } else if ((held & kPad1_Up) != 0) {
            GiveExtraLife(); // CODE_048596
        }
        return;
    }
    // CODE_03B0CD: B alone flips between small and big, once every eight
    // frames, and rebuilds the palette to match.
    if ((frameCounter_ & 0x07) == 0 && (controllerHold1_[0] & kPad1_B) != 0) {
        playerCurrentSize_ = static_cast<uint8_t>(playerCurrentSize_ ^ 0x01);
        playerCurrentPowerUp_ = static_cast<uint8_t>(playerCurrentPowerUp_ ^ 0x02);
        SetLevelPalette(); // CODE_049A88
    }
    // CODE_03B0EE: the D-pad moves the player three pixels a frame, with
    // no collision and no speed.
    const uint8_t horizontal =
        static_cast<uint8_t>(controllerHold1_[0] & (kPad1_Left | kPad1_Right));
    if (horizontal != 0) {
        playerFacingDirection_ = controllerLeftRightHeld_;
        bool carry = false;
        playerXPosLo_ = AddWithCarry(playerXPosLo_, kFreeMovementSteps[horizontal - 1], carry);
        playerXPosHi_ = AddWithCarry(playerXPosHi_, kFreeMovementSteps[horizontal + 1], carry);
    }
    // CODE_03B10C: up/down, shifted down into the same 1/2 index.
    const uint8_t vertical =
        static_cast<uint8_t>((controllerHold1_[0] & (kPad1_Up | kPad1_Down)) >> 2);
    if (vertical != 0) {
        bool carry = false;
        playerYPosLo_ = AddWithCarry(playerYPosLo_, kFreeMovementSteps[vertical - 1], carry);
        playerYPosHi_ = AddWithCarry(playerYPosHi_, kFreeMovementSteps[vertical + 1], carry);
    }
}

} // namespace Games::SMB1
