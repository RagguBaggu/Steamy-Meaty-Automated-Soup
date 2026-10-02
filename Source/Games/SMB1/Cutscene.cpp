// SMB1_GameMode02_Cutscene (line 1394) and everything under it: the
// end-of-castle cutscene, in both of its forms --
//
//   DATA_0388EC   the Toad cutscene, worlds 1-7: the bridge drops, the
//                 player walks right to the bag, Toad breaks out of it
//                 and says his line, the timer counts into the score.
//   DATA_0388FA   the Peach cutscene, world 8: the same opening, then
//                 the player is grown if small, Peach runs over, and
//                 the ending palette/text/graphics come up behind the
//                 close-up image and its circular window.
//
// SMB1_GameMode03_GameOverScreen (line 4144) lives here too, because it
// shares CODE_03A22B/CODE_03A204 with the cutscene's own last state.
//
// The bank-$04 halves are here as well (the scripted controller input
// the world-8 walk is played back from, Peach's own little state
// machine, the ending palette and "THANK YOU MARIO!" text, the
// per-frame graphics uploads, the close-up image's OAM tables and the
// circular window's HDMA generator): nothing outside the cutscene calls
// any of them.
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.
// NOTE the two different build conditionals in this area: the USA build
// takes the `else` arm of `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB1_E)` (that
// `if` arm is PAL), but the `if` arm of `(!ROM_SMAS_U|!ROM_SMAS_J1)`,
// because !Define_Global_ROMToAssemble *is* !ROM_SMAS_U here.

#include "Games/SMB1/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// ---- bank $04, at their label addresses (all verified against rom/) ----

// DATA_04D883 / DATA_04D8A3: the 16 colours the ending screen writes
// over SMB1_PaletteMirror[$B0], Mario's set then Luigi's.
constexpr uint32_t kROM_EndingPalettes = 0x04D883;
// DATA_04D926: four word offsets into DATA_04D92E, by character and by
// "hard mode" -- the four ending texts.
constexpr uint32_t kROM_EndingTextPointers = 0x04D926;
constexpr uint32_t kROM_EndingText = 0x04D92E;
// DATA_04DC3F / DATA_04DC4F: the world-8 walk is not played by the
// player -- these are eight (hold time, buttons) pairs per character
// that CODE_04DBDA feeds the engine instead.
constexpr uint32_t kROM_CutsceneInputFrames = 0x04DC3F;
constexpr uint32_t kROM_CutsceneInputButtons = 0x04DC4F;
// DATA_04DCB4: how long each of Peach's seven states lasts.
constexpr uint32_t kROM_PeachStateTimers = 0x04DCB4;
// DATA_04DD87 / DATA_04DD9B / DATA_04DDAF: the ten $800-byte graphics
// chunks the ending uploads, one a frame (bank, pointer, VRAM address).
constexpr uint32_t kROM_EndingGfxBank = 0x04DD87;
constexpr uint32_t kROM_EndingGfxPointer = 0x04DD9B;
constexpr uint32_t kROM_EndingGfxVRAM = 0x04DDAF;
// DATA_04E255 / DATA_04E259: the four tiles and X nudges of the heart
// that floats up out of the close-up image.
constexpr uint32_t kROM_CloseupHeartTile = 0x04E255;
// DATA_04DD4E ($04DD4E, byte-checked against rom/): the tile the world-8
// pair draws, by Peach's own cutscene state.
constexpr uint8_t kPeachCastleTile[7] = {0x88, 0x88, 0x80, 0x82, 0x86, 0x86, 0x86};
// The sprite half of the OAM buffer, which both of these draw into.
constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;
constexpr uint32_t kROM_CloseupHeartXOffset = 0x04E259;
// DATA_04E25D / DATA_04E266 / DATA_04E276: how long each close-up frame
// is held, one table per variant.
constexpr uint32_t kROM_CloseupFrameHold[3] = {0x04E25D, 0x04E266, 0x04E276};
// DATA_04E280 / DATA_04E2A0: the offset into DATA_04E2FA of Peach's own
// tiles for this frame (variants 0 and 1 share the first table).
constexpr uint32_t kROM_CloseupPeachTiles[3] = {0x04E280, 0x04E280, 0x04E2A0};
// DATA_04E2B4 / DATA_04E2C6 / DATA_04E2E6: the same, for the player's.
constexpr uint32_t kROM_CloseupPlayerTiles[3] = {0x04E2B4, 0x04E2C6, 0x04E2E6};
// DATA_04E2FA: the OAM data itself -- (Y, X, tile, property)
// quadruplets, each frame's run $FF-terminated.
constexpr uint32_t kROM_CloseupOAMData = 0x04E2FA;
// DATA_04ED5A: which half of the Peach/Toad sprite graphics the second
// upload takes, per world.
constexpr uint32_t kROM_PeachAndToadGfxPointer = 0x04ED5A;
// SMB1_UncompressedGFX_Sprite_PeachAndToad, the blob those point into.
constexpr uint32_t kROM_PeachAndToadGfx = 0x1EC000;

// ---- SMAS shared data, bank $00. The USA build places this block at
// $0096FF, $42 past the disassembly's labels. ----
// DATA_0096BD: 129 radii, indexed by the circle's angle.
constexpr uint32_t kROM_CircleRadii = 0x0096FF;
// DATA_00973E: 257 reciprocals, indexed by the circle's current size --
// the angle step that walks its edge one scanline at a time.
constexpr uint32_t kROM_CircleAngleSteps = 0x009780;

// DATA_05E27B, USA at $05E22A (bank $05's -$51 region): the two-entry
// indirect HDMA table. Each $F8 entry covers 120 scanlines of (left,
// right) byte pairs: $7FF000 holds lines 0-119, $7FF0F0 lines 120-239.
constexpr uint32_t kROM_CutsceneWindowHDMATable = 0x05E22A;

// $7FF000: the window table CODE_04871F fills and channel 3 reads, one
// (left, right) pair per scanline in two 120-line halves (see DATA_05E27B).
constexpr uint32_t kWindowTable = 0x7FF000;

// ---- bank $03 ----
// DATA_03A0C8: the game-over cursor's whole OAM entry (X, Y, tile,
// property); DATA_03A0CC, the Y it moves to per menu row.
constexpr uint8_t kGameOverCursorOAM[4] = {0x42, 0x73, 0x0C, 0x2B};
constexpr uint8_t kGameOverCursorY[3] = {0x63, 0x73, 0x83};
// DATA_0486DB / DATA_0486D9: the same, for the two-player game-over
// screen, whose cursor has only two rows ($10 apart) and whose score
// wipe starts at a different digit per character.
constexpr uint8_t kTwoPlayerGameOverCursorOAM[4] = {0x50, 0x6C, 0x0C, 0x2B};
constexpr uint8_t kTwoPlayerScoreWipeStart[2] = {0x00, 0x06};

// CODE_04FD74's hand-built "PUSH START" stripe image.
constexpr uint16_t kPushStartStripe[12] = {
    0xF15A, 0x1300, 0x0019, 0x001E, 0x001C, 0x0011,
    0x0028, 0x001C, 0x001D, 0x000A, 0x001B, 0x001D,
};

} // namespace

// ---------------------------------------------------------------------------
// SMB1_GameMode02_Cutscene (line 1394).
// ---------------------------------------------------------------------------

void Game::GameMode02_Cutscene() {
    CutsceneStateDispatch(); // CODE_0388D0
    // Not in the cartridge: a guest's castle ends once the bridge has
    // fallen (state $00); Toad or Peach is the host's.
    if (currentState_ != 0 && EndForeignLevel(ForeignResult::ClearedBoss)) return;
    if (currentState_ != 0) {
        // State $00 (the bridge falling) runs the sprite engine itself;
        // every other one needs it run here, for Peach and the mushroom.
        unknownRAM009E_ = 0x0000;
        ProcessNormalSprite(0x00); // CODE_03C3B0
    }
    ComputeScreenPosition(0x00, 0x00); // CODE_03FD13
    // Not in the cartridge: a guest player walks the cutscene in SMB1's
    // player's place, drawn instead of him (GuestPlayer.cpp).
    GuestPlayerFrame();
    if (guestPlayer_ != nullptr) {
        unknownRAM0755_ = ReadRam(0x03AD);
    } else {
        UploadPlayerPose(); // CODE_03F710
    }
}

// CODE_0388D0: world 8 -- and anything re-entered with $1680 set, i.e.
// out of the ending's own pause menu -- gets Peach's table, everything
// else Toad's.
void Game::CutsceneStateDispatch() {
    if (unknownRAM1680_ != 0 || currentWorld_ == 0x07) {
        // CODE_0388E4 -> DATA_0388FA. The USA build has no state $0F:
        // SMB1_PeachCutscene_State0F_FadeOut and its pointer are both
        // inside a `(!ROM_SMAS_U|!ROM_SMAS_J1) == $00` guard.
        switch (currentState_) {
            case 0x00: BridgeDestructionState(); break;
            case 0x01: PeachCutscene_State01_LoadPeachGraphics(); break;
            case 0x02: Cutscene_WalkRight(); break;
            case 0x03: PeachCutscene_State03_CheckIfPlayerIsSmall(); break;
            case 0x04: PeachCutscene_State04_WaitForPlayerToFinishGrowing(); break;
            case 0x05: Cutscene_AddTimerToScore(); break;
            case 0x06: PeachCutscene_State06_PreparePeachToStandUp(); break;
            case 0x07: PeachCutscene_State07_PeachRunsTowardsPlayer(); break;
            case 0x08: PeachCutscene_State08_InitializeCloseupImage(); break;
            case 0x09: PeachCutscene_State09_ProcessCloseupImage(); break;
            case 0x0A: ++currentState_; break; // SMB1_PeachCutscene_State0A_UnusedState
            case 0x0B: ++currentState_; break; // SMB1_PeachCutscene_State0B_UnusedState
            case 0x0C: Cutscene_Finish(); break;
            case 0x0D: EndingPauseMenuInitialize(); break; // CODE_04862A (Pause.cpp)
            case 0x0E: EndingPauseMenuProcess(); break;    // CODE_048640
            default: break;
        }
        return;
    }
    // DATA_0388EC
    switch (currentState_) {
        case 0x00: BridgeDestructionState(); break;
        case 0x01: ToadCutscene_State01_LoadToadGraphics(); break;
        case 0x02: Cutscene_WalkRight(); break;
        case 0x03: ToadCutscene_State03_WaitForToadToBreakOutOfBag(); break;
        case 0x04: ToadCutscene_State04_SayFamousLine(); break;
        case 0x05: Cutscene_AddTimerToScore(); break;
        case 0x06: Cutscene_Finish(); break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
// State $01: load the cutscene's graphics.
// ---------------------------------------------------------------------------

// SMB1_PeachCutscene_State01_LoadPeachGraphics (line 1614).
void Game::PeachCutscene_State01_LoadPeachGraphics() {
    StartEndingGraphicsUpload(); // CODE_04DE54
    Cutscene_LatchWalkTarget();  // CODE_0389E8
}

// SMB1_ToadCutscene_State01_LoadToadGraphics (line 1620): two passes of
// one $800-byte chunk each, paced by $0B76.
void Game::ToadCutscene_State01_LoadToadGraphics() {
    if (unknownRAM0B76_ == 0) {
        // CODE_0389F2 -> CODE_04ECCA: the first chunk, plus the flags
        // the rustling bag animates from.
        const uint16_t low = static_cast<uint16_t>(
            (kROM_PeachAndToadGfx & 0xFFFF) + (currentWorld_ == 0x07 ? 0x1000 : 0x0000));
        graphicsUploadPointer_ = (kROM_PeachAndToadGfx & 0xFF0000) | low;
        graphicsUploadSize_ = 0x0800;
        graphicsUploadVRAMAddress_ = 0x7800;
        cutsceneRustlingBagFrame_ = 0x00;
        cutsceneToadPoppedOutFlag_ = 0x00;
        cutsceneToadBreakoutTimer_ = 0x00;
        cutsceneToadInitializedFlag_ = 0x00;
        unknownRAM0B76_ = 0x02;
        return;
    }
    // CODE_04ED07: the second chunk, whose source is per world.
    graphicsUploadPointer_ = (kROM_PeachAndToadGfx & 0xFF0000) |
                             bus_.Read16(kROM_PeachAndToadGfxPointer + currentWorld_ * 2);
    graphicsUploadSize_ = 0x0800;
    graphicsUploadVRAMAddress_ = 0x7C00;
    Cutscene_LatchWalkTarget();
}

// CODE_0389E8: the walk ends one screen past the level's right edge as
// it stands now. (The `STZ $0705 / STZ XSpeed` here is the PAL arm.)
void Game::Cutscene_LatchWalkTarget() {
    WriteRam(kRAM_Cutscene_MaxXPosHi, static_cast<uint8_t>(unknownRAM071B_ + 1));
    ++currentState_; // CODE_038F23
}

// ---------------------------------------------------------------------------
// State $02: walk right. SMB1_ToadCutscene_State02_WalkRight and
// SMB1_PeachCutscene_State02_WalkRight are the same routine (line 1641).
// ---------------------------------------------------------------------------

void Game::Cutscene_WalkRight() {
    if (unknownRAM0096_ != 0) {
        return;
    }
    // CODE_0389FC: while $0F82 is set the ending's own graphics are
    // still streaming in, one chunk a frame.
    if (unknownRAM0F82_ != 0) {
        QueueEndingGraphicsChunk(); // CODE_04DD55
    }
    // CODE_038A05: $0204 counts the things that moved this frame.
    uint8_t buttons = 0x00;
    WriteRam(kRAM_Cutscene_CanScrollFlag, 0x00);
    if (playerXPosHi_ != ReadRam(kRAM_Cutscene_MaxXPosHi)) {
        // CODE_038A35: still a screen short of the target.
        BumpCutsceneScrollFlag();
        buttons = kPad1_Right;
    } else if (currentWorld_ == 0x07) {
        // CODE_038A1A: world 8's walk is played back from a script.
        BumpCutsceneScrollFlag();
        buttons = CutsceneScriptedInput(); // CODE_04DBDA
    } else if (currentWorld_ == 0x02) {
        // CODE_038A21: world 3's bag sits a little further left.
        if (playerXPosLo_ < 0x44) {
            BumpCutsceneScrollFlag();
            buttons = kPad1_Right;
        }
    } else if (playerXPosLo_ < 0x54) {
        // CODE_038A2E
        BumpCutsceneScrollFlag();
        buttons = kPad1_Right;
    }
    // CODE_038A39
    DriveControllerFromEngine(buttons); // CODE_03AFEA
    if (layer1XPosHi_ != ReadRam(kRAM_Cutscene_MaxXPosHi)) {
        // The camera keeps going at 1.5 pixels a frame until it has
        // caught the target screen.
        bool carry = false;
        WriteRam(0x0768, AddWithCarry(ReadRam(0x0768), 0x80, carry));
        ScrollScreenBy(AddWithCarry(0x01, 0x00, carry)); // CODE_03AE82
        TriggerColumnPipeline();                         // CODE_03AE2C
        BumpCutsceneScrollFlag();
    }
    // CODE_038A5C: nothing moved this frame, so the walk is over.
    if (ReadRam(kRAM_Cutscene_CanScrollFlag) == 0) {
        ++currentState_; // CODE_038ADD
    }
}

void Game::BumpCutsceneScrollFlag() {
    WriteRam(kRAM_Cutscene_CanScrollFlag,
             static_cast<uint8_t>(ReadRam(kRAM_Cutscene_CanScrollFlag) + 1));
}

// CODE_04DBDA: the world-8 walk's canned controller input -- eight
// (hold time, buttons) pairs per character. The frame the third pair
// starts is the frame Peach's sprite is given its upward speed.
uint8_t Game::CutsceneScriptedInput() {
    if (cutsceneInputHoldTimer_ == 0) {
        uint8_t base = bus_.Read8(kSRAM_CutsceneHeartEyesFlag);
        if (base != 0) {
            base = currentCharacter_;
        }
        const uint8_t index = static_cast<uint8_t>((base << 3) | cutsceneInputIndex_);
        ++cutsceneInputIndex_;
        if (cutsceneInputIndex_ == 0x03) {
            SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0xFF);
            SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
        }
        // CODE_04DC02: a zero hold time is the end of the script.
        const uint8_t hold = bus_.Read8(kROM_CutsceneInputFrames + index);
        if (hold == 0) {
            ++currentState_;
            playerSubXSpeed_ = 0x00;
            playerXSpeed_ = 0x00;
        }
        cutsceneInputHoldTimer_ = hold;
        cutsceneInputButtons_ = bus_.Read8(kROM_CutsceneInputButtons + index);
    }
    // CODE_04DC1B: bit 3 of the script byte is A, which lives in the
    // other controller byte, four bits up.
    --cutsceneInputHoldTimer_;
    copyOfControllerABXYHeld_ = static_cast<uint8_t>((cutsceneInputButtons_ & 0x08) << 4);
    if (disableScrollingFlag_ != 0 && playerXPosLo_ >= 0xA2) {
        playerXPosLo_ = 0xA2;
    }
    return cutsceneInputButtons_;
}

// CODE_04DD55: one $800-byte chunk of the ending's graphics a frame,
// ten of them, after which $0F82 stops asking.
void Game::QueueEndingGraphicsChunk() {
    if (endingGfxChunkIndex_ >= 0x0A) {
        return;
    }
    const uint16_t offset = static_cast<uint16_t>(endingGfxChunkIndex_ * 2);
    ++endingGfxChunkIndex_;
    graphicsUploadPointer_ =
        (static_cast<uint32_t>(bus_.Read8(kROM_EndingGfxBank + offset)) << 16) |
        bus_.Read16(kROM_EndingGfxPointer + offset);
    graphicsUploadSize_ = 0x0800;
    graphicsUploadVRAMAddress_ = bus_.Read16(kROM_EndingGfxVRAM + offset);
    ++unknownRAM0B76_;
}

// CODE_04DE54: start that upload. (The world/hard-mode shuffle the
// original does first is dead code -- it writes both values straight
// back, which the disassembly notes.)
void Game::StartEndingGraphicsUpload() {
    unknownRAM0F82_ = 0x01;
    endingGfxChunkIndex_ = 0x00;
    WriteRam(0x0717, 0x00);
}

// ---------------------------------------------------------------------------
// The Toad half: states $03 and $04.
// ---------------------------------------------------------------------------

// SMB1_ToadCutscene_State03_WaitForToadToBreakOutOfBag (line 1713).
void Game::ToadCutscene_State03_WaitForToadToBreakOutOfBag() {
    ++cutsceneToadBreakoutTimer_;
    if (cutsceneToadBreakoutTimer_ != 0x70) {
        return;
    }
    cutsceneToadPoppedOutFlag_ = 0x01;
    cutsceneToadBreakoutTimer_ = 0x00;
    ++currentState_;
}

// SMB1_ToadCutscene_State04_SayFamousLine (line 1729): one stripe image
// per line of text, with $0749 pacing them four counts at a time so
// that $0719 -- the line number -- advances every 64 frames.
void Game::ToadCutscene_State04_SayFamousLine() {
    if (cutsceneToadTextTimer_ == 0) {
        uint8_t line = cutsceneToadLineToDisplay_;
        bool haveLine = false;
        if (line == 0) {
            haveLine = true; // CODE_038A99 reached with A = 0
        } else if (line < 0x09) {
            if (currentWorld_ == 0x07) {
                // Peach's speech is a line longer, so it starts later
                // and is shifted down by one.
                if (line >= 0x03) {
                    line = static_cast<uint8_t>(line - 1);
                    haveLine = true;
                }
            } else if (line >= 0x02) {
                haveLine = true;
            }
        }
        if (haveLine) {
            // CODE_038A99
            uint8_t y = line;
            bool buffer = true;
            if (y == 0) {
                // The first line is "THANK YOU MARIO!" or Luigi's.
                if (currentCharacter_ != 0) {
                    y = 0x01;
                }
            } else {
                // CODE_038AA4
                ++y;
                if (currentWorld_ != 0x07) {
                    --y;
                    if (y >= 0x04) {
                        // CODE_038AD3 entered with carry set: the
                        // speech is over rather than drawn.
                        ToadCutscene_FinishSpeech();
                        return;
                    }
                    if (y >= 0x03) {
                        buffer = false;
                    }
                }
            }
            if (buffer) {
                // CODE_038AB9
                stripeImageToUpload_ = static_cast<uint8_t>(y + 0x0C);
            }
        }
    }
    // CODE_038AC0
    bool carry = false;
    cutsceneToadTextTimer_ = AddWithCarry(cutsceneToadTextTimer_, 0x04, carry);
    cutsceneToadLineToDisplay_ = AddWithCarry(cutsceneToadLineToDisplay_, 0x00, carry);
    if (cutsceneToadLineToDisplay_ >= 0x07) {
        ToadCutscene_FinishSpeech();
    }
}

// CODE_038AD3's tail: hold the screen for a while, then move on.
void Game::ToadCutscene_FinishSpeech() {
    timers0788_[0x29] = 0x06; // $07B1
    unknownRAM0E67_ = 0x06;
    ++currentState_; // CODE_038ADD
}

// ---------------------------------------------------------------------------
// The Peach half: states $03, $04, $06-$09.
// ---------------------------------------------------------------------------

// SMB1_PeachCutscene_State03_CheckIfPlayerIsSmall (line 1455). $0754 is
// 1 when the player is small, so a small player is handed a mushroom
// and state $04 waits for them to finish growing.
void Game::PeachCutscene_State03_CheckIfPlayerIsSmall() {
    if (playerCurrentSize_ == 0) {
        currentState_ = static_cast<uint8_t>(currentState_ + 2); // CODE_038927
        return;
    }
    SpawnMushroomDuringPeachCutscene();
    ++currentState_;
}

// SMB1_SpawnMushroomDuringPeachCutscene ($04DE2D): sprite slot 9 --
// past the nine the level engine uses, so nothing can evict it.
void Game::SpawnMushroomDuringPeachCutscene() {
    SlotWrite(kRAM_NorSpr_SpriteID, 0x09, kSpriteID_Powerup);
    SlotWrite(kRAM_NorSpr_SpriteStatusFlags, 0x09, 0x80);
    SlotWrite(kRAM_NorSpr_SpriteSlotExistsFlag, 0x09, 0x01);
    SlotWrite(kRAM_NorSpr_XPosHi, 0x09, playerXPosHi_);
    SlotWrite(kRAM_NorSpr_XPosLo, 0x09, playerXPosLo_);
    SlotWrite(kRAM_NorSpr_YPosHi, 0x09, 0x01);
    SlotWrite(kRAM_NorSpr_YPosLo, 0x09, 0x18);
    SlotWrite(kRAM_NorSpr_XSpeed, 0x09, 0x00);
    WriteRam(kRAM_Powerup_PowerupType, 0x00);
}

// SMB1_PeachCutscene_State04_WaitForPlayerToFinishGrowing (line 1471):
// the level engine still runs, but with the controller held down.
void Game::PeachCutscene_State04_WaitForPlayerToFinishGrowing() {
    controllerHold1_[0] = 0x00;
    controllerPress1_[0] = 0x00;
    controllerHold1_[1] = 0x00;
    controllerPress1_[1] = 0x00;
    controllerHold2_[0] = 0x00;
    controllerHold2_[1] = 0x00;
    controllerPress2_[0] = 0x00;
    controllerPress2_[1] = 0x00;
    timers0788_[0x07] = 0x02;  // Level_WaitBeforeDecrementingTimer, $078F
    Level_State03_Gameplay();  // CODE_03AD70
    if (playerCurrentSize_ == 0) {
        ++currentState_;
    }
}

// SMB1_PeachCutscene_State06_PreparePeachToStandUp (line 1493).
void Game::PeachCutscene_State06_PreparePeachToStandUp() {
    ++currentState_;
    ++cutscenePeachState_;
}

// SMB1_PeachCutscene_State07_PeachRunsTowardsPlayer (line 1502).
void Game::PeachCutscene_State07_PeachRunsTowardsPlayer() {
    ProcessPeachMovement();
    if (cutscenePeachState_ >= 0x06) {
        ++currentState_;
    }
}

// SMB1_ProcessPeachMovement ($04DC5F): seven timed states, of which
// only two do anything -- state 4 gives Peach a hop, and states 3 and 4
// walk her one pixel left a frame.
void Game::ProcessPeachMovement() {
    --cutscenePeachStateTimer_;
    if (IsNegative(cutscenePeachStateTimer_)) {
        ++cutscenePeachState_;
        if (cutscenePeachState_ == 0x05) {
            playerXPosLo_ = 0xA0;
        }
        cutscenePeachStateTimer_ = bus_.Read8(kROM_PeachStateTimers + cutscenePeachState_);
    }
    // CODE_04DC7D -> DATA_04DC91. Peach is sprite slot 0, which the
    // player-based tables reach as slot 1. The dispatch leaves the target
    // address in $00/$01 (CODE_04DCB0, CODE_04DCA0 or the RTL at $04DC9F).
    scratch00_ = cutscenePeachState_ == 0x03   ? 0xB0
                 : cutscenePeachState_ == 0x04 ? 0xA0
                                               : 0x9F;
    scratch01_ = 0xDC;
    switch (cutscenePeachState_) {
        case 0x04:
            // CODE_04DCA0, which then falls into CODE_04DCB0.
            UpdateYPosition(0x01, 0x00, 0x20, 0x00, 0x04); // CODE_03C18F
            [[fallthrough]];
        case 0x03:
            // CODE_04DCB0
            SlotWrite(kRAM_NorSpr_XPosLo, 0x00,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) - 1));
            break;
        default:
            break; // CODE_04DC9F, an RTL
    }
}

// SMB1_PeachCutscene_State08_InitializeCloseupImage (line 1515).
void Game::PeachCutscene_State08_InitializeCloseupImage() {
    musicCh1_ = kLevelMusic_SMB1PeachRescued;
    LoadEndingPaletteAndText(); // CODE_04D860
    SetUpCutsceneWindow();      // CODE_05DE63
    ++currentState_;
}

// CODE_04D860: the ending screen's 16 colours, then its text.
void Game::LoadEndingPaletteAndText() {
    // The original's test is a 16-bit read of $0753/$0754, so it is
    // really "character 0 and big" -- which comes to the same thing,
    // because state $04 does not let a small player through.
    const uint16_t characterAndSize =
        static_cast<uint16_t>(currentCharacter_ | (playerCurrentSize_ << 8));
    const uint32_t source = kROM_EndingPalettes + (characterAndSize != 0 ? 0x20 : 0x00);
    for (uint8_t x = 0; x < 0x20; x += 2) {
        bus_.Write16(kPaletteMirror + 0xB0 * 2 + x, bus_.Read16(source + x));
    }
    ++updateEntirePaletteFlag_;
    BufferEndingText(); // CODE_04D8C3
}

// CODE_04D8C3: "THANK YOU MARIO!..." into the stripe queue, plus the
// layer configuration the ending screen runs with.
void Game::BufferEndingText() {
    layer3XPosLo_ = 0xFF;
    layer3XPosHi_ = 0x00;
    WriteRam(0x0BA3, 0x00);
    mainScreenLayersMirror_ = 0x15;
    subScreenLayersMirror_ = 0x02;
    // The world is briefly forced to $0C so that (world & 8) picks the
    // "NOW TRY A MORE DIFFICULT QUEST" variant, then put straight back.
    uint8_t world = currentWorld_;
    if (bus_.Read8(kSRAM_CutsceneHeartEyesFlag) == 0 && hardModeActiveFlag_ != 0) {
        world = 0x0C;
    }
    scratch00_ = static_cast<uint8_t>(currentCharacter_ << 2); // `STA $00` before the ORA
    const uint8_t y = static_cast<uint8_t>((currentCharacter_ << 2) | ((world & 0x08) >> 2));
    uint32_t source = kROM_EndingText + bus_.Read16(kROM_EndingTextPointers + y);
    uint16_t index = StripeIndex();
    for (;;) {
        const uint8_t value = bus_.Read8(source);
        bus_.Write8(kStripeImageUploadTable + index, value);
        if (value == 0xFF) {
            break; // CODE_04D91E: the terminator is written but not counted
        }
        ++index;
        ++source;
    }
    SetStripeIndex(index);
}

// SMB1_PeachCutscene_State09_ProcessCloseupImage (line 1527) ->
// SMB1_PeachCutscene_State09_ProcessCloseupImage_Bank04 ($04DE8B).
void Game::PeachCutscene_State09_ProcessCloseupImage() {
    if (bus_.Read8(kSRAM_CutsceneHeartEyesFlag) == 0) {
        DrawCloseupImage(0); // CODE_04DE94
        return;
    }
    DrawCloseupImage(currentWorld_ < 0x08 ? 1 : 2); // CODE_04DFC9 / CODE_04E0F6
}

// The three variants ($04DE94, $04DFC9, $04E0F6) differ only in which
// frame they stop at, which frame the heart starts on, and which
// pointer tables they read; the rest is the same code three times.
void Game::DrawCloseupImage(uint8_t variant) {
    GrowCutsceneWindow(); // CODE_04871F

    if (cutsceneCloseupTimer_ >=
        bus_.Read8(kROM_CloseupFrameHold[variant] + cutsceneCloseupFrame_)) {
        cutsceneCloseupTimer_ = 0x00;
        ++cutsceneCloseupFrame_;
        if (variant == 0) {
            if (cutsceneCloseupFrame_ >= 0x08) {
                if (cutsceneCloseupFrame_ == 0x08) {
                    cutsceneHeartCounter_ = 0x00;
                }
                cutsceneCloseupFrame_ = 0x08;
            }
        } else if (variant == 1) {
            if (cutsceneCloseupFrame_ == 0x05) {
                cutsceneHeartCounter_ = 0x00;
            }
            if (cutsceneCloseupFrame_ >= 0x0F) {
                cutsceneCloseupFrame_ = 0x06; // the last three frames loop
            }
        } else {
            if (cutsceneCloseupFrame_ >= 0x09) {
                if (cutsceneCloseupFrame_ == 0x09) {
                    cutsceneHeartCounter_ = 0x00;
                }
                cutsceneCloseupFrame_ = 0x09;
            }
        }
    }
    ++cutsceneCloseupTimer_;

    const uint16_t frameOffset = static_cast<uint16_t>(cutsceneCloseupFrame_ * 2);
    scratchED_ = bus_.Read16(kROM_CloseupPlayerTiles[variant] + frameOffset);
    const uint16_t peachTiles = bus_.Read16(kROM_CloseupPeachTiles[variant] + frameOffset);
    uint16_t y = 0x0004;
    y = EmitCloseupTiles(peachTiles, y, false); // CODE_04DED5
    y = EmitCloseupTiles(scratchED_, y, true);  // CODE_04DF15
    (void)y;

    const bool heartFrame = (variant == 0)   ? (cutsceneCloseupFrame_ == 0x08)
                            : (variant == 1) ? (cutsceneCloseupFrame_ >= 0x06)
                                             : (cutsceneCloseupFrame_ == 0x09);
    if (heartFrame) {
        DrawCutsceneHeart(); // CODE_04DF64's tail
    }
    FixUpLuigiCloseupTiles(); // CODE_04E221
}

// One $FF-terminated run of (Y, X, tile, property) out of DATA_04E2FA
// into the OAM buffer, starting at byte `y`; returns where it stopped.
uint16_t Game::EmitCloseupTiles(uint16_t source, uint16_t y, bool offsetByCharacter) {
    for (;;) {
        const uint8_t yPos = bus_.Read8(kROM_CloseupOAMData + source);
        if (yPos == 0xFF) {
            return y;
        }
        ++source;
        bus_.Write8(kOAMBuffer + 1 + y, static_cast<uint8_t>(yPos + 0x80));
        uint8_t xPos = static_cast<uint8_t>(bus_.Read8(kROM_CloseupOAMData + source) + 0xC0);
        ++source;
        if (offsetByCharacter) {
            // A CLC, one ADC, then three more that carry into each
            // other -- so this is not quite "+ 4 * character".
            bool carry = false;
            xPos = AddWithCarry(xPos, currentCharacter_, carry);
            xPos = AddWithCarry(xPos, currentCharacter_, carry);
            xPos = AddWithCarry(xPos, currentCharacter_, carry);
            xPos = AddWithCarry(xPos, currentCharacter_, carry);
        }
        bus_.Write8(kOAMBuffer + 0 + y, xPos);
        const uint8_t tile = bus_.Read8(kROM_CloseupOAMData + source);
        ++source;
        bus_.Write8(kOAMBuffer + 2 + y, tile);
        // Tiles below $80 are the player's, so they take his palette.
        const uint8_t paletteBit = (tile < 0x80) ? currentCharacter_ : 0x00;
        scratch00_ = paletteBit; // built in $00 before the ORA
        bus_.Write8(kOAMBuffer + 3 + y,
                    static_cast<uint8_t>(bus_.Read8(kROM_CloseupOAMData + source) | paletteBit | 0x20));
        ++source;
        bus_.Write8(kOAMTileSizeBuffer + y, 0x02);
        y = static_cast<uint16_t>(y + 4);
    }
}

// CODE_04DF64's tail: the heart drifts up and wobbles left and right
// through four tiles, over OAM entry 0.
void Game::DrawCutsceneHeart() {
    ScrollEndingLayer3(); // CODE_04FD43
    uint8_t x = static_cast<uint8_t>((cutsceneHeartCounter_ >> 3) & 0x03);
    bus_.Write8(kOAMBuffer + 0,
                static_cast<uint8_t>(bus_.Read8(kROM_CloseupHeartXOffset + x) + 0xB0));
    scratch00_ = static_cast<uint8_t>(cutsceneHeartCounter_ >> 2); // `STA $00`, then $60 - $00
    bus_.Write8(kOAMBuffer + 1, static_cast<uint8_t>(0x60 - scratch00_));
    x = static_cast<uint8_t>((cutsceneHeartCounter_ >> 5) & 0x03);
    bus_.Write8(kOAMBuffer + 2, bus_.Read8(kROM_CloseupHeartTile + x));
    bus_.Write8(kOAMBuffer + 3, 0x26);
    bus_.Write8(kOAMTileSizeBuffer + 0, 0x00);
    ++cutsceneHeartCounter_;
    if (x == 0x03) {
        cutsceneHeartCounter_ = 0x00;
    }
}

// CODE_04E221: Luigi's close-up needs four different tiles from
// Mario's, patched in after the fact.
void Game::FixUpLuigiCloseupTiles() {
    if (currentCharacter_ == 0 || bus_.Read8(kOAMBuffer + 0x04 + 2) != 0xEE) {
        return;
    }
    const uint8_t x = static_cast<uint8_t>(bus_.Read8(kOAMBuffer + 0x04 + 0) - 2);
    bus_.Write8(kOAMBuffer + 0x04 + 0, x);
    bus_.Write8(kOAMBuffer + 0x08 + 0, x);
    bus_.Write8(kOAMBuffer + 0x04 + 2, 0x82);
    bus_.Write8(kOAMBuffer + 0x08 + 2, 0x83);
    bus_.Write8(kOAMBuffer + 0x08 + 0, static_cast<uint8_t>(x + 0x08));
    bus_.Write8(kOAMBuffer + 0x0C + 2, 0x85);
    bus_.Write8(kOAMBuffer + 0x10 + 2, 0x89);
}

// CODE_04FD43: the ending screen's Layer 3 slides in, and once it has
// arrived "PUSH START" goes up.
void Game::ScrollEndingLayer3() {
    if (layer3XPosLo_ != 0) {
        --layer3XPosLo_;
        return;
    }
    uint8_t position = ReadRam(0x0BA3);
    if (position >= 0xC0) {
        EndingWaitForStart(); // CODE_048600
        return;
    }
    ++position;
    WriteRam(0x0BA3, position);
    if (position == 0xC0) {
        BufferPushStartText(); // CODE_04FD74
    }
}

// CODE_048600: Start shrinks the circular window back down, two pixels
// a frame, and then opens the ending's pause menu.
void Game::EndingWaitForStart() {
    if (IsNegative(unknownRAM1680_)) {
        return;
    }
    if (unknownRAM1680_ == 0) {
        const uint8_t pad = static_cast<uint8_t>(currentCharacter_ & 1);
        if ((controllerPress1_[pad] & kPad1_Start) == 0) {
            return;
        }
        ++unknownRAM1680_;
        soundCh1_ = kSound0060_Pause1;
    }
    // CODE_048619
    unknownRAM0B9A_ = static_cast<uint8_t>(unknownRAM0B9A_ - 2);
    if (IsNegative(unknownRAM0B9A_)) {
        currentState_ = 0x0D;
    }
}

// CODE_04FD74: "PUSH START" as a stripe image, built by hand over the
// queue rather than copied out of ROM.
void Game::BufferPushStartText() {
    for (uint8_t i = 0; i < 12; ++i) {
        bus_.Write16(kStripeImageUploadTable + i * 2, kPushStartStripe[i]);
    }
    bus_.Write8(kStripeImageUploadTable + 24, 0xFF);
    soundCh3_ = kSound0063_OverworldTileReveal;
}

// ---------------------------------------------------------------------------
// State $05 of either table (line 1581): the timer counts into the
// score. SMB1_ToadCutscene_State05 and SMB1_PeachCutscene_State05 are
// the same routine.
// ---------------------------------------------------------------------------

void Game::Cutscene_AddTimerToScore() {
    if (timers0788_[0x29] >= 0x06) { // $07B1
        return;
    }
    if ((bus_.Read8(0x2143) & 0x7F) != kSound0063_AddTimerToScore) {
        soundCh3_ = kSound0063_AddTimerToScore;
    }
    CountTimerIntoScoreStep(); // CODE_03D809
    if (timerDigits_[0] != 0 || timerDigits_[1] != 0 || timerDigits_[2] != 0) {
        return;
    }
    soundCh3_ = kSound0063_FinishAddTimerToScore;
    unknownRAM0E1A_ = kSound0063_FinishAddTimerToScore;
    timers0788_[0x00] = 0x30; // $0788
    timers0788_[0x29] = 0x06; // $07B1
    ++currentState_;
}

// ---------------------------------------------------------------------------
// The last state of either table (line 1795): SMB1_ToadCutscene_State06
// and SMB1_PeachCutscene_State0C are the same routine.
// ---------------------------------------------------------------------------

void Game::Cutscene_Finish() {
    if (timers0788_[0x29] != 0) {
        return;
    }
    if (CampaignCutsceneFinish()) return; // not in the cartridge: a pack's campaign moves on (Campaign.cpp)
    if (unknownRAM1680_ != 0 || currentWorld_ >= 0x07) {
        // CODE_038B15: world 8, or the ending's pause menu was used --
        // straight into the next game rather than the next world.
        StartNextLevelAfterDeath(); // CODE_03A204
        return;
    }
    currentLevel_ = 0x00;
    currentLevelNumberDisplay_ = 0x00;
    currentState_ = 0x00;
    ++currentWorld_;
    unknownRAM0BA5_ = 0x01;
    SwapToOtherPlayer(); // CODE_03A22B
    LoadLevelID();       // CODE_04C00B
    ++unknownRAM0757_;
    gameMode_ = 0x01;
}

// ---------------------------------------------------------------------------
// The circular window: CODE_05DE63 sets it up, CODE_04871F grows it one
// ring a frame.
// ---------------------------------------------------------------------------

// CODE_05DE63
void Game::SetUpCutsceneWindow() {
    FillCutsceneWindowTable(); // CODE_05E282
    ArmCutsceneWindowHDMA();   // CODE_05E21F
    bg1And2WindowMaskSettingsMirror_ = 0x22;
    bg3And4WindowMaskSettingsMirror_ = 0x02;
    mainScreenWindowMaskMirror_ = 0x15;
    subScreenWindowMaskMirror_ = 0x02;
}

// CODE_05E282: every scanline's window starts fully closed ($00FF: left
// $FF, right $00, an empty span because the left edge is past the right
// one). ArmCutsceneWindowHDMA then zeroes the first $200 bytes, so only
// $7FF200-$7FF3BF keeps it.
void Game::FillCutsceneWindowTable() {
    for (int32_t x = 0x01A0; x >= 0; x -= 0x20) {
        for (uint32_t i = 0; i < 0x20; i += 2) {
            bus_.Write16(kWindowTable + static_cast<uint32_t>(x) + i, 0x00FF);
            bus_.Write16(kWindowTable + 0x200 + static_cast<uint32_t>(x) + i, 0x00FF);
        }
    }
}

// CODE_05E21F: clear the first $200 bytes and point HDMA channel 3 at
// the table through DATA_05E27B.
void Game::ArmCutsceneWindowHDMA() {
    for (int32_t x = 0x7E; x >= 0; x -= 2) {
        bus_.Write16(kWindowTable + static_cast<uint32_t>(x), 0x0000);
        bus_.Write16(kWindowTable + 0x080 + static_cast<uint32_t>(x), 0x0000);
        bus_.Write16(kWindowTable + 0x100 + static_cast<uint32_t>(x), 0x0000);
        bus_.Write16(kWindowTable + 0x180 + static_cast<uint32_t>(x), 0x0000);
    }
    bus_.Write8(0x4330, 0x41); // indirect, transfer mode 1 (two registers)
    bus_.Write8(0x4331, 0x26); // $2126 Window1Left, $2127 Window1Right
    bus_.Write8(0x4332, static_cast<uint8_t>(kROM_CutsceneWindowHDMATable & 0xFF));
    bus_.Write8(0x4333, static_cast<uint8_t>((kROM_CutsceneWindowHDMATable >> 8) & 0xFF));
    bus_.Write8(0x4334, static_cast<uint8_t>(kROM_CutsceneWindowHDMATable >> 16));
    bus_.Write8(0x4337, static_cast<uint8_t>(kWindowTable >> 16));
    bg1And2WindowMaskSettingsMirror_ = 0x00;
    bg3And4WindowMaskSettingsMirror_ = 0x00;
    objectAndColorWindowSettingsMirror_ |= 0x03;
    mainScreenWindowMaskMirror_ |= 0x10;
    subScreenWindowMaskMirror_ = 0x00;
    hdmaEnableMirror_ |= 0x08;
}

// CODE_04871F: $0B9A is the circle's current radius, one pixel a frame
// up to $30. Each call walks out from the centre row, writing a (left,
// right) column pair per scanline into $7FF000 and mirroring it above
// and below. $0B80-$0B98 are scratch nothing else in the ROM reads, so
// they are locals here.
void Game::GrowCutsceneWindow() {
    if (unknownRAM0B9A_ >= 0x30) {
        return;
    }
    // CODE_048727
    constexpr uint16_t kCentreRow = 0x0078;    // $0B96
    constexpr uint16_t kCentreColumn = 0x00B0; // $0B98
    uint16_t row = 0;   // $0B90
    uint16_t angle = 0; // $0B92
    // The original's `CMP.b $0B9A` runs in 16-bit mode, so it really
    // compares against the word at $0B9A/$0B9B.
    const uint16_t radius =
        static_cast<uint16_t>(ReadRam(0x0B9A) | (ReadRam(0x0B9B) << 8));
    const uint16_t angleStep = bus_.Read16(kROM_CircleAngleSteps + unknownRAM0B9A_ * 2); // $0B94

    for (;;) {
        // CODE_048750
        uint16_t left = 0x0100;  // $0B80
        uint16_t right = 0x0100; // $0B82
        if (static_cast<uint16_t>(row + 1) < radius) {
            angle = static_cast<uint16_t>(angle + angleStep);
            const uint8_t index = static_cast<uint8_t>(((angle >> 8) & 0xFF) >> 1);
            // $4202 * $4203 -> $4216, of which only the high byte is
            // kept: half the circle's width at this scanline.
            const uint16_t product =
                static_cast<uint16_t>(bus_.Read8(kROM_CircleRadii + index) * unknownRAM0B9A_);
            const uint16_t halfWidth = static_cast<uint16_t>((product >> 8) & 0xFF); // $0B88
            right = static_cast<uint16_t>(halfWidth + kCentreColumn);
            left = static_cast<uint16_t>(kCentreColumn - halfWidth);
        }
        // CODE_048794: the row above the centre.
        const uint16_t rowOffsetUp = static_cast<uint16_t>((kCentreRow - row - 1) * 2); // $0B84
        uint16_t leftByte;
        if ((left & 0x8000) != 0) {
            leftByte = 0x0000; // CODE_0487B2
        } else if ((left & 0xFF00) == 0x0000) {
            leftByte = left & 0x00FF;
        } else if ((left & 0xFF00) == 0x0100) {
            leftByte = 0x00FF;
        } else {
            leftByte = 0x0000;
        }
        // CODE_0487B5/CODE_0487C6: left in the low byte, right in the
        // high one -- the pair channel 3 writes to $2126/$2127.
        const uint16_t rightByte = ((right & 0xFF00) != 0) ? 0x00FF : (right & 0x00FF);
        const uint16_t pair = static_cast<uint16_t>((rightByte << 8) | leftByte);
        const uint16_t written = (pair == 0xFFFF) ? 0x00FF : pair;
        if (rowOffsetUp < 0x01C0) {
            bus_.Write16(kWindowTable + rowOffsetUp, written);
        }
        // CODE_0487E0: and the mirrored row below it.
        const uint16_t rowOffsetDown = static_cast<uint16_t>((kCentreRow + row - 1) * 2); // $0B8E
        if (rowOffsetDown < 0x01C0) {
            bus_.Write16(kWindowTable + rowOffsetDown, written);
        }
        // CODE_0487FD: keep going until both rows have run off the
        // bottom of the table.
        ++row;
        if (rowOffsetUp >= 0x01C0 && rowOffsetDown >= 0x01C0) {
            break; // CODE_048810
        }
    }
    ++unknownRAM0B9A_;
}

// (The ending's own pause menu, states $0D/$0E, lives in Pause.cpp with
// the rest of CODE_05DE9D.)

// ---------------------------------------------------------------------------
// SMB1_GameMode03_GameOverScreen (line 4144) -> DATA_03A0B0.
// ---------------------------------------------------------------------------

void Game::GameMode03_GameOverScreen() {
    switch (currentState_) {
        case 0x00: GameOver_State00_InitializeRAM(); break;
        case 0x01: LevelLoader(); break; // CODE_038C25
        case 0x02: GameOver_State02_Process(); break;
        default: break;
    }
}

// SMB1_GameOverScreen_State00_InitializeRAM ($03A0B6).
void Game::GameOver_State00_InitializeRAM() {
    unknownRAM073C_ = 0x00;
    copyOfDisableSpriteOAMResetFlag_ = 0x00;
    musicCh1_ = kLevelMusic_GameOver;
    ++unknownRAM0774_;
    ++currentState_;
}

// CODE_03A0CF: the one-player menu (continue / save and continue / save
// and quit). A two-player game hands over to the other player instead.
void Game::GameOver_State02_Process() {
    if (twoPlayerGameFlag_ != 0 && !IsNegative(otherPlayersLifeCount_)) {
        TwoPlayerGameOver(); // CODE_03A1E4
        return;
    }
    // CODE_03A0DC: either pad drives this menu.
    uint8_t pressed = static_cast<uint8_t>(controllerPress1_[0] | controllerPress1_[1]);
    controllerPress1_[0] = pressed;
    const uint8_t upDown = static_cast<uint8_t>(pressed & (kPad1_Up | kPad1_Down));
    if (upDown != 0) {
        soundCh3_ = kSound0063_Coin;
        uint8_t cursor = gameOverBlinkingCursorPos_;
        if ((upDown & kPad1_Up) != 0) {
            --cursor;
            if (IsNegative(cursor)) {
                ++cursor;
                soundCh3_ = 0x00; // CODE_03A101: already at the top
            }
        } else {
            ++cursor;
            if (cursor == 0x03) {
                --cursor;
                soundCh3_ = 0x00; // already at the bottom
            }
        }
        gameOverBlinkingCursorPos_ = cursor;
    }
    // CODE_03A107
    if (unknownRAM0F8A_ != 0) {
        GameOver_Confirm(); // CODE_03A181
        return;
    }
    pressed = static_cast<uint8_t>(controllerPress1_[0] | controllerPress1_[1]);
    if ((pressed & kPad1_Start) != 0) {
        // CODE_03A168
        unknownRAM0F8A_ = 0x20;
        soundCh1_ = kSound0060_Pause1;
        musicCh1_ = kLevelMusic_CopyOfMusicFade;
        if (gameOverBlinkingCursorPos_ != 0) {
            soundCh1_ = kSound0060_SaveGame;
        }
        GameOver_Confirm();
        return;
    }
    if ((pressed & kPad1_Select) != 0) {
        soundCh3_ = kSound0063_Coin;
        ++gameOverBlinkingCursorPos_;
        if (gameOverBlinkingCursorPos_ == 0x03) {
            gameOverBlinkingCursorPos_ = 0x00;
        }
    }
    // CODE_03A132: world 9 -- the hard-mode bonus world -- has no menu.
    if (currentWorld_ == 0x08) {
        return;
    }
    if (soundCh3_ != 0) {
        unknownRAM0B78_ = 0x00;
    }
    DrawGameOverCursor(); // CODE_03A142
}

// CODE_03A142: the cursor blinks by flipping its OAM size bit.
void Game::DrawGameOverCursor() {
    ++unknownRAM0B78_;
    bus_.Write8(kOAMTileSizeBuffer, static_cast<uint8_t>(((unknownRAM0B78_ & 0x10) >> 4) | 0x02));
    for (int8_t y = 3; y >= 0; --y) {
        bus_.Write8(kOAMBuffer + static_cast<uint32_t>(y), kGameOverCursorOAM[y]);
    }
    bus_.Write8(kOAMBuffer + 1, kGameOverCursorY[gameOverBlinkingCursorPos_]);
}

// CODE_03A181: $20 more frames of blinking, then the choice is acted on.
void Game::GameOver_Confirm() {
    DrawGameOverCursor();
    --unknownRAM0F8A_;
    if (unknownRAM0F8A_ != 0) {
        return;
    }
    // CODE_03A18D
    RandoLeaveToSlot(0); // not in the cartridge: both players continue from their randomizer slots
    RandoLeaveToSlot(1);
    CampaignGameOver(); // and from their campaign places' worlds (Campaign.cpp)
    unknownRAM0B78_ = 0x00;
    playerCurrentLifeCount_ = 0x04;
    unknownRAM0F03_ = 0x00;
    playerCurrentCoinCount_ = 0x00;
    otherPlayersCoinCount_ = 0x00;
    bus_.Write8(kSRAM_InitialSelectedWorld, currentWorld_);
    currentLevelNumberDisplay_ = 0x00;
    unknownRAM0E24_ = 0x00;
    otherPlayersLevelNumberDisplay_ = 0x00;
    otherPlayersLevel_ = 0x00;
    currentLevel_ = 0x00;
    bus_.Write8(kSRAM_InitialSelectedLevel, 0x00);
    // The USA build takes the `(!ROM_SMAS_U|!ROM_SMAS_J1) != 0` arm, so
    // this is LDY #$11: $07CE-$07DF, both scores plus the first six
    // status-bar digit buffers, not $07CE-$07E5.
    for (int16_t y = 0x11; y >= 0; --y) {
        if (y < 12) {
            scoreDigits_[static_cast<size_t>(y)] = 0x00;
        } else {
            unknownRAM07DA_[static_cast<size_t>(y - 12)] = 0x00;
        }
    }
    ++canFindHidden1upFlag_;
    if (gameOverBlinkingCursorPos_ != 0) {
        SaveGame(); // SMB1_SaveGame_Main
        if (gameOverBlinkingCursorPos_ != 0x01) {
            // JML SMAS_ResetToSMASTitleScreen_Main: "save and quit".
            exitToShellRequested_ = true;
            return;
        }
    }
    GameOver_StartNextTurn(); // CODE_03A1DE -> CODE_03A1EF
}

// CODE_03A1EF
void Game::GameOver_StartNextTurn() {
    if (SwapToOtherPlayer()) { // carry set: nothing was swapped
        WriteRam(0x07FD, currentWorld_);
        currentState_ = 0x00;
        timers0788_[0x28] = 0x00; // $07B0
        gameMode_ = 0x00;
        return;
    }
    StartNextLevelAfterDeath(); // CODE_03A204
}

// CODE_03A1E4 -> CODE_048650 and DATA_03A1EB: the two-player screen's
// cursor has two rows, and Start hands the turn over.
void Game::TwoPlayerGameOver() {
    const uint8_t pad = static_cast<uint8_t>(currentCharacter_ & 1);
    if ((controllerPress1_[pad] & (kPad1_Up | kPad1_Down | kPad1_Select)) != 0) {
        soundCh3_ = kSound0063_Coin;
        unknownRAM0B78_ = 0x00;
        gameOverBlinkingCursorPos_ ^= 0x10;
    }
    // CODE_04866D: this cursor's Y is nudged by the selection itself.
    for (int8_t y = 3; y >= 0; --y) {
        bus_.Write8(kOAMBuffer + static_cast<uint32_t>(y), kTwoPlayerGameOverCursorOAM[y]);
    }
    bus_.Write8(kOAMBuffer + 1,
                static_cast<uint8_t>(bus_.Read8(kOAMBuffer + 1) + gameOverBlinkingCursorPos_));
    ++unknownRAM0B78_;
    bus_.Write8(kOAMTileSizeBuffer, static_cast<uint8_t>(((unknownRAM0B78_ & 0x10) >> 4) | 0x02));

    if ((controllerPress1_[pad] & kPad1_Start) == 0) {
        return; // DATA_03A1EB[0] = CODE_03A22A, an RTS
    }
    soundCh3_ = kSound0063_Correct;
    currentStartingScreen_ = 0x00;
    playerCurrentCoinCount_ = 0x00;
    currentLevel_ = 0x00;
    currentLevelNumberDisplay_ = 0x00;
    if (gameOverBlinkingCursorPos_ != 0) {
        currentWorld_ = 0x00;
    }
    // CODE_0486B8: seven bytes of $07DA.. and of the score digits (the
    // `(!ROM_SMAS_U|!ROM_SMAS_J1) != 0` arm's LDY #$07). By flat address:
    // for Luigi X runs 6..12, so the last pair is $07E0 and $07E6 -- one
    // past both 12-byte arrays, and $07E6 is nothing else's. Indexing the
    // arrays ran off their ends (a Debug abort, and in Release the timer's
    // hundreds digit zeroed instead of $07E6).
    uint8_t x = kTwoPlayerScoreWipeStart[currentCharacter_ & 1];
    for (uint8_t count = 0; count < 0x07; ++count, ++x) {
        WriteRam(static_cast<uint16_t>(0x07DA + x), 0x00);
        WriteRam(static_cast<uint16_t>(0x07CE + x), 0x00);
    }
    if (gameOverBlinkingCursorPos_ == 0) {
        playerCurrentLifeCount_ = 0x04;
        ++canFindHidden1upFlag_;
    }
    GameOver_StartNextTurn(); // DATA_03A1EB[1] = CODE_03A1EF
}

// ---------------------------------------------------------------------------
// The Peach-and-Toad sprite's own drawing, which the draw engine hands
// off to instead of DrawSpriteTiles (CODE_03EF27). World 8 gets
// CODE_04DCBB, everything else SMB1_DrawToadAndRelatedSprites.
// ---------------------------------------------------------------------------

// CODE_04FCFD: one 16x16 column of the pair -- the same X into two
// entries $08 apart, palette 2 with the priority bits, and the ninth X
// bit from the high byte of the screen position.
void Game::DrawCutscenePairColumn(uint16_t position, uint8_t y) {
    const uint16_t screen = static_cast<uint16_t>(position - 0x0008 - scratch0042_);
    scratch01_ = static_cast<uint8_t>(screen & 0xFF); // 16-bit `STA $01`
    scratch02_ = static_cast<uint8_t>(screen >> 8);
    const uint8_t low = static_cast<uint8_t>(screen & 0xFF);
    bus_.Write8(kSpriteOAMBase + y + 0x00, low);
    bus_.Write8(kSpriteOAMBase + y + 0x08, low);
    bus_.Write8(kSpriteOAMBase + y + 0x03, 0x2D);
    bus_.Write8(kSpriteOAMBase + y + 0x0B, 0x2D);
    const uint8_t size = static_cast<uint8_t>(((screen >> 8) != 0 ? 0x01 : 0x00) | 0x02);
    bus_.Write8(kSpriteOAMSizeBase + y + 0x00, size);
    bus_.Write8(kSpriteOAMSizeBase + y + 0x08, size);
}

// SMB1_DrawToadAndRelatedSprites ($04ED7A): before Toad breaks out it is
// just the bag, rustling on a three-frame cycle that picks its next
// state from the RNG.
void Game::DrawToadAndRelatedSprites() {
    if (cutsceneToadPoppedOutFlag_ != 0) {
        DrawToadBreakingOutOfBag(); // CODE_04EE26, in CutsceneToad.cpp
        return;
    }
    // CODE_04ED82: one step every eight frames.
    uint8_t frame = cutsceneRustlingBagFrame_;
    if ((frameCounter_ & 0x07) == 0) {
        frame = static_cast<uint8_t>(cutsceneRustlingBagFrame_ + 1);
        cutsceneRustlingBagFrame_ = frame;
        if (frame >= 0x03) {
            if (((randomBytes_[2] ^ randomBytes_[3]) & 0x01) != 0) {
                cutsceneRustlingBagFrame_ = 0x00; // CODE_04EDAA
                frame = 0x00;
            } else {
                cutsceneRustlingBagFrame_ = 0x03;
                frame = 0x01;
            }
        }
    }

    // CODE_04EDAF: two columns, 8 pixels apart. `STA $00` keeps the
    // frame for the tile pick below.
    scratch00_ = frame;
    const uint16_t position = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) |
                                                   (SlotRead(kRAM_NorSpr_XPosHi, 0x00) << 8));
    DrawCutscenePairColumn(position, 0x00);
    DrawCutscenePairColumn(static_cast<uint16_t>(position + 0x0008), 0x04);

    if (frame == 0x02) {
        // CODE_04EE02: the bag on its side.
        bus_.Write8(kSpriteOAMBase + 0x02, 0x86);
        bus_.Write8(kSpriteOAMBase + 0x06, 0x87);
        bus_.Write8(kSpriteOAMBase + 0x0A, 0x96);
        bus_.Write8(kSpriteOAMBase + 0x0E, 0x97);
        bus_.Write8(kSpriteOAMBase + 0x01, 0xB8);
        bus_.Write8(kSpriteOAMBase + 0x05, 0xB8);
        bus_.Write8(kSpriteOAMBase + 0x09, 0xC0);
        bus_.Write8(kSpriteOAMBase + 0x0D, 0xC0);
        return;
    }
    // CODE_04EDDF: upright, leaning one way or the other.
    const uint8_t tile = (frame == 0x00) ? 0x83 : 0x80;
    bus_.Write8(kSpriteOAMBase + 0x02, tile);
    bus_.Write8(kSpriteOAMBase + 0x06, static_cast<uint8_t>(tile + 1));
    bus_.Write8(kSpriteOAMBase + 0x0A, static_cast<uint8_t>(tile + 1 + 0x1F));
    bus_.Write8(kSpriteOAMBase + 0x0E, static_cast<uint8_t>(tile + 1 + 0x1F + 1));
    bus_.Write8(kSpriteOAMBase + 0x01, 0xB0);
    bus_.Write8(kSpriteOAMBase + 0x05, 0xB0);
    bus_.Write8(kSpriteOAMBase + 0x09, 0xC0);
    bus_.Write8(kSpriteOAMBase + 0x0D, 0xC0);
}

// CODE_04DCBB: world 8's pair -- Peach standing in the last castle,
// two 16x16 entries at $2C/$2D whose tile comes from her own state.
void Game::DrawPeachInFinalCastle() {
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01); // $03AE
    const uint8_t screenY = SlotRead(kTblScreenY, 0x01);   // $03B9
    const uint32_t first = kOAMBuffer + 0x2C * 4;
    const uint32_t second = kOAMBuffer + 0x2D * 4;
    bus_.Write8(first + 0, static_cast<uint8_t>(screenX + 0x07));
    bus_.Write8(second + 0, static_cast<uint8_t>(screenX + 0x07));
    bus_.Write8(first + 1, screenY);
    bus_.Write8(second + 1, static_cast<uint8_t>(screenY + 0x10));

    // State $03 blinks between two tiles on bit 2 of the frame counter.
    uint8_t tile = kPeachCastleTile[cutscenePeachState_ % 7];
    if (cutscenePeachState_ == 0x03 && (frameCounter_ & 0x04) == 0) {
        tile = static_cast<uint8_t>(tile + 2);
    }
    bus_.Write8(first + 2, tile);
    bus_.Write8(second + 2, static_cast<uint8_t>(tile + 0x20));
    bus_.Write8(first + 3, 0x25);
    bus_.Write8(second + 3, 0x25);

    // CODE_04DD0B: the ninth X bit. The +7 is a byte add whose carry is
    // thrown away by the SEC that follows, so this is not the same as a
    // 16-bit (position + 7 - $42).
    bool carry = false;
    const uint8_t low = AddWithCarry(SlotRead(kRAM_NorSpr_XPosLo, 0x00), 0x07, carry);
    carry = true;
    SubWithBorrow(low, static_cast<uint8_t>(scratch0042_ & 0xFF), carry);
    const uint8_t size = static_cast<uint8_t>(
        SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, 0x00),
                      static_cast<uint8_t>(scratch0042_ >> 8), carry) |
        0x02);
    bus_.Write8(kOAMTileSizeBuffer + 0x2C * 4, size);
    bus_.Write8(kOAMTileSizeBuffer + 0x2D * 4, size);

    // CODE_04DD1B: tile $F6 in the player's own band means the pose that
    // must not be drawn here, so its two entries go off screen.
    const uint32_t playerOAM = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 0x13));
    if (bus_.Read8(kOAMBuffer + playerOAM + 2) == 0xF6) {
        bus_.Write8(kOAMBuffer + playerOAM + 1, 0xF0);
        bus_.Write8(kOAMBuffer + playerOAM + 5, 0xF0);
    }

    // CODE_04DD28: and Toad, if slot 9 holds him, in entries $78-$7B.
    if (SlotRead(kRAM_NorSpr_SpriteID, 0x09) == 0) {
        return;
    }
    for (uint32_t entry = 0x78; entry <= 0x7B; ++entry) {
        bus_.Write8(kOAMBuffer + entry * 4 + 3, 0x1C);
    }
    bus_.Write8(kOAMBuffer + 0x78 * 4 + 2, 0x80);
    bus_.Write8(kOAMBuffer + 0x79 * 4 + 2, 0x81);
    bus_.Write8(kOAMBuffer + 0x7A * 4 + 2, 0x90);
    bus_.Write8(kOAMBuffer + 0x7B * 4 + 2, 0x91);
}

} // namespace Games::SMB1
