// The end-of-castle cutscene (GameMode02, CODE_0D8667) and everything
// under it -- M4 Unit 4 -- plus the game-over screen (M4 Unit 3) and the
// Peach-and-Toad sprite's own drawing (M3 Unit 6). Toad's per-world scenes
// once he breaks out of the bag (CODE_00D626) are M4 Unit 5's.
//
// The cutscene is SMB1's Cutscene.cpp (audited, docs/SMB1_AUDIT_LOG.md)
// with SMBLL's deltas: $0EC4 picks Peach's table; worlds 8 and D play the
// walk back from a script; Toad's speech is two stripes ($0C/$0D) and ends
// on an $08 hold; the finish is SMBLL's world advance (CODE_0D8857, the
// world-9 skip included); PUSH START also sets $07FC; and the ending's
// pause menu moves the file on to world 9 or A (CODE_0E819D) instead of
// SMB1's restart in hard mode. The window is the pause menu's.
//
// Produced from SMB1's Cutscene.cpp, audited against SMB1's listing first
// (docs/SMB1_AUDIT_LOG.md). Bank $00's three routines match SMB1's bank
// $04 ones instruction for instruction, and DATA_00C54E is SMB1's
// DATA_04DD4E byte for byte.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

// DATA_00C54E: the tile the pair draws, by Peach's own cutscene state.
constexpr uint8_t kPeachCastleTile[7] = {0x88, 0x88, 0x80, 0x82, 0x86, 0x86, 0x86};
// The sprite half of the OAM buffer, which both of these draw into.
constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// ---- bank $00. SMBLL's ending is SMB1's bank-$04 cutscene relocated
// $1800 lower into bank $00 of the SMAS cartridge; every table below is
// SMB1's bytes at its SMBLL label (checked by script against rom/).
// Manifest entries: SMBLL_EndingCutsceneTables ($00C083),
// SMBLL_PeachCloseupTables ($00CA55), SMBLL_PeachAndToadGfxPointers
// ($00D55A). ----

// DATA_00C083 / DATA_00C0A3: the 16 colours the ending screen writes over
// the palette mirror's $B0, Mario's set then Luigi's.
constexpr uint32_t kROM_EndingPalettes = 0x00C083;
// DATA_00C126: four word offsets into DATA_00C12E, by character and by
// "hard mode" -- the four ending texts.
constexpr uint32_t kROM_EndingTextPointers = 0x00C126;
constexpr uint32_t kROM_EndingText = 0x00C12E;
// DATA_00C43F / DATA_00C44F: the scripted walk -- eight (hold time,
// buttons) pairs per character that CODE_00C3DA feeds the engine.
constexpr uint32_t kROM_CutsceneInputFrames = 0x00C43F;
constexpr uint32_t kROM_CutsceneInputButtons = 0x00C44F;
// DATA_00C4B4: how long each of Peach's seven states lasts.
constexpr uint32_t kROM_PeachStateTimers = 0x00C4B4;
// DATA_00C587 / DATA_00C59B / DATA_00C5AF: the ten $800-byte graphics
// chunks the ending uploads, one a frame (bank, pointer, VRAM address).
constexpr uint32_t kROM_EndingGfxBank = 0x00C587;
constexpr uint32_t kROM_EndingGfxPointer = 0x00C59B;
constexpr uint32_t kROM_EndingGfxVRAM = 0x00C5AF;
// DATA_00CA55 / DATA_00CA59: the heart's four tiles and X nudges.
constexpr uint32_t kROM_CloseupHeartTile = 0x00CA55;
constexpr uint32_t kROM_CloseupHeartXOffset = 0x00CA59;
// DATA_00CA5D / DATA_00CA66 / DATA_00CA76: each close-up frame's hold,
// one table per variant.
constexpr uint32_t kROM_CloseupFrameHold[3] = {0x00CA5D, 0x00CA66, 0x00CA76};
// DATA_00CA80 / DATA_00CAA0: Peach's tiles per frame (variants 0 and 1
// share the first); DATA_00CAB4 / DATA_00CAC6 / DATA_00CAE6: the player's.
constexpr uint32_t kROM_CloseupPeachTiles[3] = {0x00CA80, 0x00CA80, 0x00CAA0};
constexpr uint32_t kROM_CloseupPlayerTiles[3] = {0x00CAB4, 0x00CAC6, 0x00CAE6};
// DATA_00CAFA: the OAM data itself, (Y, X, tile, property), $FF-ended runs.
constexpr uint32_t kROM_CloseupOAMData = 0x00CAFA;
// DATA_00D55A: which half of the Peach/Toad sprite graphics the second
// upload takes, per world.
constexpr uint32_t kROM_PeachAndToadGfxPointer = 0x00D55A;
// SMBLL_UncompressedGFX_Sprite_PeachAndToad aliases SMB1's blob.
constexpr uint32_t kROM_PeachAndToadGfx = 0x1EC000;

// ---- SMAS shared data, bank $00 (USA $0096FF, $42 past the labels). ----
constexpr uint32_t kROM_CircleRadii = 0x0096FF;      // DATA_0096BD: 129 radii
constexpr uint32_t kROM_CircleAngleSteps = 0x009780; // DATA_00973E: 257 steps

// $7FF000: the window table CODE_0E81F6 fills and channel 3 reads, one
// (left, right) pair per scanline in two 120-line halves (DATA_0FDE7E).
constexpr uint32_t kWindowTable = 0x7FF000;

// The cutscene's two RAM bytes the walk keeps (the SMB1 names).
constexpr uint16_t kRAM_Cutscene_MaxXPosHi = 0x0203;
constexpr uint16_t kRAM_Cutscene_CanScrollFlag = 0x0204;
// !SRAM_SMB1_Cutscene_HeartEyesFlag -- SMBLL reads SMB1's own flag.
constexpr uint32_t kSRAM_CutsceneHeartEyesFlag = 0x70000F;

// CODE_00E574's hand-built "PUSH START" stripe image.
constexpr uint16_t kPushStartStripe[12] = {
    0xF15A, 0x1300, 0x0019, 0x001E, 0x001C, 0x0011,
    0x0028, 0x001C, 0x001D, 0x000A, 0x001B, 0x001D,
};

} // namespace

// ---------------------------------------------------------------------------
// CODE_0D8667.
// ---------------------------------------------------------------------------

void Game::GameMode02_Cutscene() {
    CutsceneStateDispatch(); // CODE_0D867C
    // Not in the cartridge: a guest's castle ends once the bridge has
    // fallen (state $00); Toad or Peach is the host's.
    if (currentState_ != 0 && EndForeignLevel(ForeignResult::ClearedBoss)) return;
    if (currentState_ != 0) {
        // State $00 (the bridge falling) runs the sprite engine itself;
        // every other one needs it run here, for Peach and the mushroom.
        unknownRAM009E_ = 0x0000;
        ProcessNormalSprite(0x00); // CODE_0DC250
    }
    ComputeScreenPosition(0x00, 0x00); // CODE_0DFD29
    // Not in the cartridge: a guest player walks the cutscene in the host's
    // player's place, drawn instead of him (GuestPlayer.cpp).
    GuestPlayerFrame();
    if (guestPlayer_ != nullptr) {
        unknownRAM0755_ = ReadRam(0x03AD);
    } else {
        UploadPlayerPose(); // CODE_0DF700
    }
}

// CODE_0D867C: $0EC4 -- set by the two final castles, 8-4 and D-4 --
// gets Peach's table (DATA_0D869B), everything else Toad's (DATA_0D8667).
// SMB1 tests world 8 and $1680 here instead.
void Game::CutsceneStateDispatch() {
    if (unknownRAM0EC4_ != 0) {
        switch (currentState_) {
            case 0x00: BridgeDestructionState(); break;                    // CODE_0DD3BA
            case 0x01: PeachCutscene_State01_LoadPeachGraphics(); break;   // CODE_0D876D
            case 0x02: Cutscene_WalkRight(); break;                        // CODE_0D878B
            case 0x03: PeachCutscene_State03_CheckIfPlayerIsSmall(); break; // CODE_0D86B9
            case 0x04: PeachCutscene_State04_WaitForPlayerToFinishGrowing(); break; // CODE_0D86CD
            case 0x05: Cutscene_AddTimerToScore(); break;                  // CODE_0D8734
            case 0x06: PeachCutscene_State06_PreparePeachToStandUp(); break; // CODE_0D86F6
            case 0x07: PeachCutscene_State07_PeachRunsTowardsPlayer(); break; // CODE_0D86FD
            case 0x08: PeachCutscene_State08_InitializeCloseupImage(); break; // CODE_0D870C
            case 0x09: PeachCutscene_State09_ProcessCloseupImage(); break; // CODE_0D871D
            case 0x0A: ++currentState_; break;                             // CODE_0D8722
            case 0x0B: ++currentState_; break;                             // CODE_0D8726
            case 0x0C: Cutscene_Finish(); break;                           // CODE_0D8857
            case 0x0D: EndingPauseMenuInitialize(); break;                 // CODE_0D872A -> CODE_0E819D
            case 0x0E: EndingPauseMenuProcess(); break;                    // CODE_0D872F -> CODE_0E81E3
            default: break;
        }
        return;
    }
    switch (currentState_) {
        case 0x00: BridgeDestructionState(); break;                        // CODE_0DD3BA
        case 0x01: ToadCutscene_State01_LoadToadGraphics(); break;         // CODE_0D8773
        case 0x02: Cutscene_WalkRight(); break;                            // CODE_0D878B
        case 0x03: ToadCutscene_State03_WaitForToadToBreakOutOfBag(); break; // CODE_0D87FA
        case 0x04: ToadCutscene_State04_SayFamousLine(); break;            // CODE_0D8810
        case 0x05: Cutscene_AddTimerToScore(); break;                      // CODE_0D8734
        case 0x06: Cutscene_Finish(); break;                               // CODE_0D8857
        default: break;
    }
}

// ---------------------------------------------------------------------------
// State $01: load the cutscene's graphics.
// ---------------------------------------------------------------------------

// CODE_0D876D.
void Game::PeachCutscene_State01_LoadPeachGraphics() {
    StartEndingGraphicsUpload(); // CODE_00C654
    Cutscene_LatchWalkTarget();  // CODE_0D877C
}

// CODE_0D8773: two passes of
// one $800-byte chunk each, paced by $0B76.
void Game::ToadCutscene_State01_LoadToadGraphics() {
    if (unknownRAM0B76_ == 0) {
        // CODE_0D8786 -> CODE_00D4CA: the first chunk, plus the flags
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
    // CODE_00D507: the second chunk, whose source is per world.
    graphicsUploadPointer_ = (kROM_PeachAndToadGfx & 0xFF0000) |
                             bus_.Read16(kROM_PeachAndToadGfxPointer + currentWorld_ * 2);
    graphicsUploadSize_ = 0x0800;
    graphicsUploadVRAMAddress_ = 0x7C00;
    Cutscene_LatchWalkTarget();
}

// CODE_0D877C: the walk ends one screen past the level's right edge as
// it stands now. (The `STZ $0705 / STZ XSpeed` here is the PAL arm.)
void Game::Cutscene_LatchWalkTarget() {
    WriteRam(kRAM_Cutscene_MaxXPosHi, static_cast<uint8_t>(unknownRAM071B_ + 1));
    ++currentState_; // CODE_0D8BD0
}

// ---------------------------------------------------------------------------
// State $02: walk right -- CODE_0D878B, in both tables. SMB1's
// SMB1_ToadCutscene_State02_WalkRight and
// CODE_0D878B are the same routine.
// ---------------------------------------------------------------------------

void Game::Cutscene_WalkRight() {
    if (unknownRAM0096_ != 0) {
        return;
    }
    // CODE_0D8790: while $0F82 is set the ending's own graphics are
    // still streaming in, one chunk a frame.
    if (unknownRAM0F82_ != 0) {
        QueueEndingGraphicsChunk(); // CODE_00C555
    }
    // CODE_0D8799: $0204 counts the things that moved this frame.
    uint8_t buttons = 0x00;
    WriteRam(kRAM_Cutscene_CanScrollFlag, 0x00);
    if (playerXPosHi_ != ReadRam(kRAM_Cutscene_MaxXPosHi)) {
        // CODE_0D87CD: still a screen short of the target.
        BumpCutsceneScrollFlag();
        buttons = kPad1_Right;
    } else if (currentWorld_ == 0x07 || currentWorld_ == 0x0C) {
        // CODE_0D87B0: worlds 8 and D play the walk back from a script
        // (SMB1: world 8 only).
        BumpCutsceneScrollFlag();
        buttons = CutsceneScriptedInput(); // CODE_00C3DA
    } else if (currentWorld_ == 0x02) {
        // CODE_0D87B9: world 3's bag sits a little further left.
        if (playerXPosLo_ < 0x44) {
            BumpCutsceneScrollFlag();
            buttons = kPad1_Right;
        }
    } else if (playerXPosLo_ < 0x54) {
        // CODE_0D87C6
        BumpCutsceneScrollFlag();
        buttons = kPad1_Right;
    }
    // CODE_0D87D1
    DriveControllerFromEngine(buttons); // CODE_0DAE12
    if (layer1XPosHi_ != ReadRam(kRAM_Cutscene_MaxXPosHi)) {
        // The camera keeps going at 1.5 pixels a frame until it has
        // caught the target screen.
        bool carry = false;
        WriteRam(0x0768, AddWithCarry(ReadRam(0x0768), 0x80, carry));
        ScrollScreenBy(AddWithCarry(0x01, 0x00, carry)); // CODE_0DACAA
        TriggerColumnPipeline();                         // CODE_0DAC52
        BumpCutsceneScrollFlag();
    }
    // CODE_0D87F4: nothing moved this frame, so the walk is over.
    if (ReadRam(kRAM_Cutscene_CanScrollFlag) == 0) {
        ++currentState_; // CODE_0D8853
    }
}

void Game::BumpCutsceneScrollFlag() {
    WriteRam(kRAM_Cutscene_CanScrollFlag,
             static_cast<uint8_t>(ReadRam(kRAM_Cutscene_CanScrollFlag) + 1));
}

// CODE_00C3DA: the world-8 walk's canned controller input -- eight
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
        // CODE_00C402: a zero hold time is the end of the script.
        const uint8_t hold = bus_.Read8(kROM_CutsceneInputFrames + index);
        if (hold == 0) {
            ++currentState_;
            playerSubXSpeed_ = 0x00;
            playerXSpeed_ = 0x00;
        }
        cutsceneInputHoldTimer_ = hold;
        cutsceneInputButtons_ = bus_.Read8(kROM_CutsceneInputButtons + index);
    }
    // CODE_00C41B: bit 3 of the script byte is A, which lives in the
    // other controller byte, four bits up.
    --cutsceneInputHoldTimer_;
    copyOfControllerABXYHeld_ = static_cast<uint8_t>((cutsceneInputButtons_ & 0x08) << 4);
    if (disableScrollingFlag_ != 0 && playerXPosLo_ >= 0xA2) {
        playerXPosLo_ = 0xA2;
    }
    return cutsceneInputButtons_;
}

// CODE_00C555: one $800-byte chunk of the ending's graphics a frame,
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

// CODE_00C654: start that upload. (The world/hard-mode shuffle the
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

// CODE_0D87FA.
void Game::ToadCutscene_State03_WaitForToadToBreakOutOfBag() {
    ++cutsceneToadBreakoutTimer_;
    if (cutsceneToadBreakoutTimer_ != 0x70) {
        return;
    }
    cutsceneToadPoppedOutFlag_ = 0x01;
    cutsceneToadBreakoutTimer_ = 0x00;
    ++currentState_;
}

// CODE_0D8810: one stripe image
// per line of text, with $0749 pacing them four counts at a time so
// that $0719 -- the line number -- advances every 64 frames.
void Game::ToadCutscene_State04_SayFamousLine() {
    // CODE_0D8810. SMBLL's is shorter than SMB1's: no Luigi line and no
    // world-8 case. Line 0 buffers stripe $0C, line 1 stripe $0D, line 2
    // nothing, and a timer rollover onto line 3 or later ends the speech.
    if (cutsceneToadTextTimer_ == 0) {
        const uint8_t line = cutsceneToadLineToDisplay_;
        if (line < 0x08) { // `CMP #$08 / BCS` (and `CMP #$01 / BCC` never taken)
            if (line >= 0x03) {
                ToadCutscene_FinishSpeech(); // CODE_0D8847 with the carry set
                return;
            }
            if (line < 0x02) {
                stripeImageToUpload_ = static_cast<uint8_t>(line + 0x0C); // CODE_0D882D
            }
        }
    }
    // CODE_0D8834
    bool carry = false;
    cutsceneToadTextTimer_ = AddWithCarry(cutsceneToadTextTimer_, 0x04, carry);
    cutsceneToadLineToDisplay_ = AddWithCarry(cutsceneToadLineToDisplay_, 0x00, carry);
    if (cutsceneToadLineToDisplay_ >= 0x06) {
        ToadCutscene_FinishSpeech();
    }
}

// CODE_0D8847's tail: hold the screen for a while, then move on.
void Game::ToadCutscene_FinishSpeech() {
    // `LDA #$06 / LDA #$08`: the first load is dead, so both get $08
    // (SMB1: $06).
    timers0788_[0x29] = 0x08; // $07B1
    unknownRAM0E67_ = 0x08;
    ++currentState_; // CODE_0D8853
}

// ---------------------------------------------------------------------------
// The Peach half: states $03, $04, $06-$09.
// ---------------------------------------------------------------------------

// CODE_0D86B9. $0754 is
// 1 when the player is small, so a small player is handed a mushroom
// and state $04 waits for them to finish growing.
void Game::PeachCutscene_State03_CheckIfPlayerIsSmall() {
    if (playerCurrentSize_ == 0) {
        currentState_ = static_cast<uint8_t>(currentState_ + 2); // CODE_0D86C6
        return;
    }
    SpawnMushroomDuringPeachCutscene();
    ++currentState_;
}

// CODE_00C62D: sprite slot 9 --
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

// CODE_0D86CD:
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
    Level_State03_Gameplay();  // CODE_0DAB99
    if (playerCurrentSize_ == 0) {
        ++currentState_;
    }
}

// CODE_0D86F6.
void Game::PeachCutscene_State06_PreparePeachToStandUp() {
    ++currentState_;
    ++cutscenePeachState_;
}

// CODE_0D86FD.
void Game::PeachCutscene_State07_PeachRunsTowardsPlayer() {
    ProcessPeachMovement();
    if (cutscenePeachState_ >= 0x06) {
        ++currentState_;
    }
}

// CODE_00C45F: seven timed states, of which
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
    // CODE_00C47D -> DATA_00C491. Peach is sprite slot 0, which the
    // player-based tables reach as slot 1. The dispatch leaves the target
    // address in $00/$01 (CODE_00C4B0, CODE_00C4A0 or the RTL at CODE_00C49F).
    scratch00_ = cutscenePeachState_ == 0x03   ? 0xB0
                 : cutscenePeachState_ == 0x04 ? 0xA0
                                               : 0x9F;
    scratch01_ = 0xC4; // SMBLL's bank-$00 targets (SMB1's were $DCxx)
    switch (cutscenePeachState_) {
        case 0x04:
            // CODE_00C4A0, which then falls into CODE_00C4B0.
            UpdateYPosition(0x01, 0x00, 0x20, 0x00, 0x04); // CODE_0DBF7A
            [[fallthrough]];
        case 0x03:
            // CODE_00C4B0
            SlotWrite(kRAM_NorSpr_XPosLo, 0x00,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) - 1));
            break;
        default:
            break; // CODE_00C49F, an RTL
    }
}

// CODE_0D870C.
void Game::PeachCutscene_State08_InitializeCloseupImage() {
    musicCh1_ = kLevelMusic_SMBLLPeachRescued;
    LoadEndingPaletteAndText(); // CODE_00C060
    SetUpCutsceneWindow();      // CODE_0FD9F9
    ++currentState_;
}

// CODE_00C060: the ending screen's 16 colours, then its text.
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
    BufferEndingText(); // CODE_00C0C3
}

// CODE_00C0C3: "THANK YOU MARIO!..." into the stripe queue, plus the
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
    // `LDA $07FC`: in SMBLL's RAM map that is not hardModeActiveFlag_
    // (which is $07FB here) -- it is the byte the ending's Start sets.
    if (bus_.Read8(kSRAM_CutsceneHeartEyesFlag) == 0 && ReadRam(0x07FC) != 0) {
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
            break; // CODE_00C11E: the terminator is written but not counted
        }
        ++index;
        ++source;
    }
    SetStripeIndex(index);
}

// CODE_0D871D ->
// CODE_00C68B.
void Game::PeachCutscene_State09_ProcessCloseupImage() {
    if (bus_.Read8(kSRAM_CutsceneHeartEyesFlag) == 0) {
        DrawCloseupImage(0); // CODE_00C694
        return;
    }
    DrawCloseupImage(currentWorld_ < 0x08 ? 1 : 2); // CODE_00C7C9 / CODE_00C8F6
}

// The three variants (CODE_00C694, CODE_00C7BF, CODE_00C8F6) differ only in which
// frame they stop at, which frame the heart starts on, and which
// pointer tables they read; the rest is the same code three times.
void Game::DrawCloseupImage(uint8_t variant) {
    GrowCutsceneWindow(); // CODE_0E81F6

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
    y = EmitCloseupTiles(peachTiles, y, false); // CODE_00C6D5
    y = EmitCloseupTiles(scratchED_, y, true);  // CODE_00C715
    (void)y;

    const bool heartFrame = (variant == 0)   ? (cutsceneCloseupFrame_ == 0x08)
                            : (variant == 1) ? (cutsceneCloseupFrame_ >= 0x06)
                                             : (cutsceneCloseupFrame_ == 0x09);
    if (heartFrame) {
        DrawCutsceneHeart(); // CODE_00C764's tail
    }
    FixUpLuigiCloseupTiles(); // CODE_00CA21
}

// One $FF-terminated run of (Y, X, tile, property) out of DATA_00CAFA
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

// CODE_00C764's tail: the heart drifts up and wobbles left and right
// through four tiles, over OAM entry 0.
void Game::DrawCutsceneHeart() {
    ScrollEndingLayer3(); // CODE_00E543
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

// CODE_00CA21: Luigi's close-up needs four different tiles from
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

// CODE_00E543: the ending screen's Layer 3 slides in, and once it has
// arrived "PUSH START" goes up.
void Game::ScrollEndingLayer3() {
    if (layer3XPosLo_ != 0) {
        --layer3XPosLo_;
        return;
    }
    uint8_t position = ReadRam(0x0BA3);
    if (position >= 0xC0) {
        EndingWaitForStart(); // CODE_0E8171
        return;
    }
    ++position;
    WriteRam(0x0BA3, position);
    if (position == 0xC0) {
        BufferPushStartText(); // CODE_00E574
    }
}

// CODE_0E8171: Start shrinks the circular window back down, two pixels
// a frame, and then opens the ending's pause menu.
void Game::EndingWaitForStart() {
    if (IsNegative(unknownRAM1680_)) {
        return;
    }
    if (unknownRAM1680_ == 0) {
        if ((controllerPress1_[0] & kPad1_Start) == 0) { // $0FF6, one controller
            return;
        }
        ++unknownRAM1680_;
        soundCh1_ = kSound0060_Pause1;
    }
    // CODE_0E8187
    unknownRAM0B9A_ = static_cast<uint8_t>(unknownRAM0B9A_ - 2);
    if (IsNegative(unknownRAM0B9A_)) {
        currentState_ = 0x0D;
        WriteRam(0x07FC, 0x01); // `STA $07FC`: SMBLL only
    }
}

// CODE_00E574: "PUSH START" as a stripe image, built by hand over the
// queue rather than copied out of ROM.
void Game::BufferPushStartText() {
    for (uint8_t i = 0; i < 12; ++i) {
        bus_.Write16(kStripeImageUploadTable + i * 2, kPushStartStripe[i]);
    }
    bus_.Write8(kStripeImageUploadTable + 24, 0xFF);
    soundCh3_ = kSound0063_OverworldTileReveal;
}

// ---------------------------------------------------------------------------
// State $05 of either table: the timer counts into the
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
    CountTimerIntoScoreStep(); // CODE_0DD6FF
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
// The last state of either table: SMB1_ToadCutscene_State06
// and SMB1_PeachCutscene_State0C are the same routine.
// ---------------------------------------------------------------------------

void Game::Cutscene_Finish() {
    // CODE_0D8857, SMBLL's own: no player swap and no "straight into the
    // next game" arm. The world moves on by one -- by two past world 8
    // when NoWorld9Flag is set, which also turns hard mode's $07FB on --
    // except when the ending's pause menu left $1680 at $90.
    if (timers0788_[0x29] != 0) {
        return;
    }
    if (CampaignCutsceneFinish()) return; // not in the cartridge: a pack's campaign moves on (Campaign.cpp)
    AdvanceToNextWorld(); // CODE_0D885C
}

// CODE_0D885C: the world increment, then the next level's ID. Also the
// tail of CODE_0D9BD4's world-9 path.
void Game::AdvanceToNextWorld() {
    currentLevel_ = 0x00;
    currentLevelNumberDisplay_ = 0x00;
    currentState_ = 0x00;
    if (unknownRAM1680_ != 0x90) {
        // The capped value is only compared: the INCs act on $075F.
        uint8_t next = static_cast<uint8_t>(currentWorld_ + 1);
        if (next >= 0x0C) {
            next = 0x0C;
        }
        if (next == 0x08 && noWorld9Flag_ != 0 && !RandoWorld9AlwaysOpen()) { // (the randomizer may keep 9 open)
            hardModeActiveFlag_ = 0x01; // $07FB
            ++currentWorld_;
        }
        ++currentWorld_;
    }
    // CODE_0D888C
    LoadLevelID(); // JSL CODE_0EC34C
    ++unknownRAM0757_;
    gameMode_ = 0x01;
}

// ---------------------------------------------------------------------------
// The circular window: CODE_0FD9F9 sets it up, CODE_0E81F6 grows it one
// ring a frame.
// ---------------------------------------------------------------------------

// CODE_0FD9F9
void Game::SetUpCutsceneWindow() {
    FillWindowTable(); // CODE_0FDE85 (Pause.cpp)
    ArmWindowHDMA();   // CODE_0FDE22 (Pause.cpp)
    bus_.Write8(0x1204, 0x22); // the window mirrors, by address here
    bus_.Write8(0x1205, 0x02);
    bus_.Write8(0x1207, 0x15);
    bus_.Write8(0x1208, 0x02);
}

// CODE_0E81F6: $0B9A is the circle's current radius, one pixel a frame
// up to $30. Each call walks out from the centre row, writing a (left,
// right) column pair per scanline into $7FF000 and mirroring it above
// and below. $0B80-$0B98 are scratch nothing else in the ROM reads, so
// they are locals here.
void Game::GrowCutsceneWindow() {
    if (unknownRAM0B9A_ >= 0x30) {
        return;
    }
    // CODE_0E81FE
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
        // CODE_0E8227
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
        // CODE_0E826B: the row above the centre.
        const uint16_t rowOffsetUp = static_cast<uint16_t>((kCentreRow - row - 1) * 2); // $0B84
        uint16_t leftByte;
        if ((left & 0x8000) != 0) {
            leftByte = 0x0000; // CODE_0E8289
        } else if ((left & 0xFF00) == 0x0000) {
            leftByte = left & 0x00FF;
        } else if ((left & 0xFF00) == 0x0100) {
            leftByte = 0x00FF;
        } else {
            leftByte = 0x0000;
        }
        // CODE_0E828C/CODE_0E829D: left in the low byte, right in the
        // high one -- the pair channel 3 writes to $2126/$2127.
        const uint16_t rightByte = ((right & 0xFF00) != 0) ? 0x00FF : (right & 0x00FF);
        const uint16_t pair = static_cast<uint16_t>((rightByte << 8) | leftByte);
        const uint16_t written = (pair == 0xFFFF) ? 0x00FF : pair;
        if (rowOffsetUp < 0x01C0) {
            bus_.Write16(kWindowTable + rowOffsetUp, written);
        }
        // CODE_0E82B7: and the mirrored row below it.
        const uint16_t rowOffsetDown = static_cast<uint16_t>((kCentreRow + row - 1) * 2); // $0B8E
        if (rowOffsetDown < 0x01C0) {
            bus_.Write16(kWindowTable + rowOffsetDown, written);
        }
        // CODE_0E82D4: keep going until both rows have run off the
        // bottom of the table.
        ++row;
        if (rowOffsetUp >= 0x01C0 && rowOffsetDown >= 0x01C0) {
            break; // CODE_0E82E7
        }
    }
    ++unknownRAM0B9A_;
}

// (The ending's own pause menu, states $0D/$0E, lives in Pause.cpp with
// the rest of CODE_0FDA33.)


// ---------------------------------------------------------------------------
// The ending's own pause menu: CODE_0E8171 (PUSH START) shrinks the circle
// away and leaves for state $0D.
// ---------------------------------------------------------------------------

// CODE_0E819D (CODE_0D872A's JSL). **SMBLL's own**: SMB1's CODE_04862A
// restarts the game in hard mode here; SMBLL instead moves the file on --
// out of worlds 1-8, to world 9 (or straight to A, with hard mode, when
// NoWorld9Flag is set), with $1680 = $10 so CONTINUE/SAVE hand back to
// state $0E. A $077A of non-zero instead leaves the menu hidden with
// $1680 = $04.
void Game::EndingPauseMenuInitialize() {
    OpenPauseMenu(); // JSL CODE_0FDA18
    // Not in the cartridge: a randomizer run of worlds 1-8 is complete here,
    // so the 8-4 ending closes it the way D-4's does ($1680 stays 1); and a
    // pack's Add campaign follows D-4 (Campaign.cpp).
    if (!CampaignAfterLastCastle() && currentWorld_ < 0x08 && !RandoEndsAfterWorld8()) {
        unknownRAM1680_ = 0x10;
        currentLevel_ = 0x00;
        currentLevelNumberDisplay_ = 0x00;
        if (noWorld9Flag_ != 0 && !RandoWorld9AlwaysOpen()) { // (the randomizer may keep 9 open)
            hardModeActiveFlag_ = 0x01; // $07FB
            ++currentWorld_;
        }
        ++currentWorld_; // CODE_0E81C0
    }
    // CODE_0E81C3
    bus_.Write8(0x1204, 0x22);
    bus_.Write8(0x1205, 0x02);
    ++currentState_;
    if (menuSelectionIndex077A_ != 0) {
        bus_.Write8(0x1208, 0x02);
        displayPauseMenuFlag_ = 0x00;
        unknownRAM1680_ = 0x04;
    }
}

// CODE_0E81E3 (CODE_0D872F's JSL): wait for the APU to go quiet, then
// state $0A (the USA arm; the J builds use $0C) with $1680's bit 7 set,
// which keeps the pause menu running after the cutscene has stopped.
void Game::EndingPauseMenuProcess() {
    if (bus_.Read8(0x2140) != 0) {
        return;
    }
    currentState_ = 0x0A;
    unknownRAM1680_ = static_cast<uint8_t>(unknownRAM1680_ | 0x80);
}

// CODE_00E4FD: one 16x16 column of the pair -- the same X into two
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

// CODE_00D57A: before Toad breaks out it is
// just the bag, rustling on a three-frame cycle that picks its next
// state from the RNG.
void Game::DrawToadAndRelatedSprites() {
    if (cutsceneToadPoppedOutFlag_ != 0) {
        DrawToadBreakingOutOfBag(); // CODE_00D626, M4
        return;
    }
    // CODE_00D582: one step every eight frames.
    uint8_t frame = cutsceneRustlingBagFrame_;
    if ((frameCounter_ & 0x07) == 0) {
        frame = static_cast<uint8_t>(cutsceneRustlingBagFrame_ + 1);
        cutsceneRustlingBagFrame_ = frame;
        if (frame >= 0x03) {
            if (((randomBytes_[2] ^ randomBytes_[3]) & 0x01) != 0) {
                cutsceneRustlingBagFrame_ = 0x00; // CODE_00D5AA
                frame = 0x00;
            } else {
                cutsceneRustlingBagFrame_ = 0x03;
                frame = 0x01;
            }
        }
    }

    // CODE_00D5AF: two columns, 8 pixels apart. `STA $00` keeps the
    // frame for the tile pick below.
    scratch00_ = frame;
    const uint16_t position = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) |
                                                   (SlotRead(kRAM_NorSpr_XPosHi, 0x00) << 8));
    DrawCutscenePairColumn(position, 0x00);
    DrawCutscenePairColumn(static_cast<uint16_t>(position + 0x0008), 0x04);

    if (frame == 0x02) {
        // CODE_00D602: the bag on its side.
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
    // CODE_00D5DD/CODE_00D5DF: upright, leaning one way or the other.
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

// CODE_00C4BB: world 8's pair -- Peach standing in the last castle,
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

    // The ninth X bit. The +7 is a byte add whose carry is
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

    // Tile $F6 in the player's own band means the pose that
    // must not be drawn here, so its two entries go off screen.
    const uint32_t playerOAM = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 0x13));
    if (bus_.Read8(kOAMBuffer + playerOAM + 2) == 0xF6) {
        bus_.Write8(kOAMBuffer + playerOAM + 1, 0xF0);
        bus_.Write8(kOAMBuffer + playerOAM + 5, 0xF0);
    }

    // CODE_00C528: and Toad, if slot 9 holds him, in entries $78-$7B.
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

// ---------------------------------------------------------------------------
// CODE_0D9FC6 -> DATA_0D9FCE: the game-over screen. M4 Unit 3. SMB1's
// SMB1_GameMode03_GameOverScreen with its one-player path only -- SMBLL
// has no second player, so no two-player screen and no pad merging -- and
// without SMB1's world-9 skip of the cursor. The menu's cursor is $0F06.
// ---------------------------------------------------------------------------

void Game::GameMode03_GameOverScreen() {
    switch (currentState_) {
        case 0x00: GameOver_State00_InitializeRAM(); break; // CODE_0D9FD4
        case 0x01: LevelLoader(); break;                    // CODE_0D89BD
        case 0x02: GameOver_State02_Process(); break;       // CODE_0D9FEC -> CODE_0D9980
        default: break;
    }
}

// CODE_0D9FD4. SMBLL also zeroes the menu cursor and its blink here,
// where SMB1 leaves them.
void Game::GameOver_State00_InitializeRAM() {
    unknownRAM073C_ = 0x00;
    copyOfDisableSpriteOAMResetFlag_ = 0x00; // $0722
    gameOverBlinkingCursorPos_ = 0x00;       // $0F06
    blinkingCursorFrameCounter_ = 0x00;      // $0B78
    musicCh1_ = kLevelMusic_GameOver;
    ++unknownRAM0774_;
    ++currentState_;
}

// CODE_0D9980: CONTINUE / SAVE & CONTINUE / SAVE & QUIT.
void Game::GameOver_State02_Process() {
    const uint8_t press = controllerPress1_[0]; // $0FF6
    if ((press & (kPad1_Up | kPad1_Down)) != 0) {
        soundCh3_ = kSound0063_Coin;
        uint8_t cursor = gameOverBlinkingCursorPos_;
        if ((press & kPad1_Up) != 0) {
            // `DEY / BPL`: at the top already, step back and stay silent.
            --cursor;
            if ((cursor & 0x80) != 0) {
                ++cursor;
                soundCh3_ = 0x00; // CODE_0D999F
            }
        } else {
            // CODE_0D9999
            ++cursor;
            if (cursor == 0x03) {
                --cursor;
                soundCh3_ = 0x00;
            }
        }
        gameOverBlinkingCursorPos_ = cursor; // CODE_0D99A2
    }
    // CODE_0D99A5
    if (ReadRam(0x0F8A) != 0) {
        GameOver_Confirm(); // CODE_0D9A11
        return;
    }
    if ((press & kPad1_Start) != 0) {
        // CODE_0D99F8 (the USA arm: the sound before the music fade).
        WriteRam(0x0F8A, 0x20);
        soundCh1_ = kSound0060_Pause1;
        musicCh1_ = kLevelMusic_CopyOfMusicFade;
        if (gameOverBlinkingCursorPos_ != 0) {
            soundCh1_ = kSound0060_SaveGame;
        }
        GameOver_Confirm();
        return;
    }
    if ((press & kPad1_Select) != 0) {
        soundCh3_ = kSound0063_Coin;
        ++gameOverBlinkingCursorPos_;
        if (gameOverBlinkingCursorPos_ == 0x03) {
            gameOverBlinkingCursorPos_ = 0x00;
        }
    }
    BufferGameOverCursor(); // CODE_0D99CA
}

// CODE_0D9A11: $20 frames of blinking, then the choice is acted on.
void Game::GameOver_Confirm() {
    DrawGameOverCursor(); // JSR CODE_0D99D2
    const uint8_t hold = static_cast<uint8_t>(ReadRam(0x0F8A) - 1);
    WriteRam(0x0F8A, hold);
    if (hold != 0) {
        return;
    }
    // CODE_0D9A1D
    RandoLeaveToSlot(0); // not in the cartridge: both players continue from their randomizer slots
    RandoLeaveToSlot(1);
    CampaignGameOver(); // and from their campaign places' worlds (Campaign.cpp)
    blinkingCursorFrameCounter_ = 0x00;
    playerCurrentLifeCount_ = 0x04;
    playerCurrentCoinCount_ = 0x00;
    // `LDY #$11 / STA $07CE,y / DEY / BPL`: $07CE-$07DF.
    for (int y = 0x11; y >= 0; --y) {
        WriteRam(static_cast<uint16_t>(0x07CE + y), 0x00);
    }
    ++canFindHidden1upFlag_; // $075D
    if (gameOverBlinkingCursorPos_ != 0) {
        SaveGame(); // JSL SMBLL_SaveGame_Main
        if (gameOverBlinkingCursorPos_ != 0x01) {
            // The SMAS build's `else` arm: JML SMAS_ResetToSMASTitleScreen_Main.
            exitToShellRequested_ = true;
            return;
        }
    }
    StartNextLevelAfterDeath(); // CODE_0D9A49: JMP CODE_0DA009
}

} // namespace Games::SMBLL
