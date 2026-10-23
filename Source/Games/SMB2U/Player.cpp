// SMB2U's player (M3 Unit 1): CODE_128008 and everything under it --
// the nine states off DATA_12803F, the per-character physics (the stats
// CODE_12FA39 copies into RAM), tile collision against the level buffer,
// vines, cherries, pulling and throwing, vases and doors -- and the
// bank-$13/$14/$15 helpers they share with the sprites.
//
// Translated at register level (RegisterMachine.h), through SpriteSlots.h
// for the bank-$12 slot helpers the layer streamers and the sprite engine
// also use: these routines pass values in A, X, Y and the carry, unwind
// the stack (the vine grab's PLA x4, the vase's PLA/PLA), and dispatch
// through SMB2U_ExecutePtr, whose scratch $0A-$0D the port writes too.
//
// Checked per frame against the cartridge's code by M3's frame check
// (Tools/Smb2uIndex/frame_check.py): the player's routines are no longer
// on its STUBS list.
//
// Line numbers are Routine_Macros_SMB2U.asm's; addresses are SMAS (USA)'s
// from Tools/Smb2uIndex/labels.json. `.w` data reads assume DB = $11, as
// the level's frame has it. The USA build takes the `else` arm of every
// `(!ROM_SMASW_E|!ROM_SMAS_E|!ROM_SMB2U_E)` conditional here: the
// power-jump charge is $3C frames, the Hawkmouth's pull X speed 4, the
// landing window the cell's top 4 pixels, and the movement routine the
// shift-and-add one (not the multiplier).

#include "Games/SMB2U/Game.h"

#include <cstddef>
#include <vector>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB2U/SpriteSlots.h"
#include "Randomizer/Checks.h"

namespace Games::SMB2U {

namespace {

// LoadGenericVaseLevelData's buffer screen: a generic vase is built there,
// in the first sublevel's region (Game::ReportPlucks).
constexpr uint8_t kVaseBufferScreen = 0x0A;

// DATA_14CCBD: a flagged cell's tile as the probes see it (manifest
// SMB2U_FlaggedTileTable, 256 bytes from $14CCBD: the table is $93 bytes
// and a larger tile reads on into the code after it, as on the cartridge).
constexpr uint32_t kDATA_14CCBD = 0x14CCBD;

class PlayerEngine : SpriteSlots {
public:
    PlayerEngine(Soup::Bus& bus, Regs* shared) : SpriteSlots(bus, "Player", shared) {}

    void Player() { CODE_128008(); }
    void PlayerNoInput() { CODE_128000(); }
    void EnterDoor() { CODE_128932(); }
    void DoorEntered() { CODE_128B20(); }
    void SetReturnPoint() { SMB2U_SetReturnPointForWhenLeavingVaseOrSubspace(); }
    void WriteTile() { CODE_13FA0D(); }
    void Hurt() { CODE_129A52(); } // (a guest player engine's damage, GuestPlayer.cpp)
    bool Collision() { return CODE_128565(); } // (a guest player's proxy, GuestPlayerHost.cpp)
    // A guest player's hands in SMB2U's levels (GuestPlayerHost.cpp, AP2 2b):
    // the throw of what is carried, and the run button as SMB2U's own frame
    // folds it (X with Y).
    void Throw() { CODE_128468(); }
    void CombineButtons() { SMB2U_CombineButtonInputs(); }
    // The routines the ending's part 1 borrows (Ending.cpp).
    void Ending_CODE_1283D1() { CODE_1283D1(); }
    void Ending_CODE_1280D2() { CODE_1280D2(); }
    void Ending_CODE_12830B() { CODE_12830B(); }
    void Ending_UpdatePlayerSpritePosition_Y() { UpdatePlayerSpritePosition_Y(); }

    // Routines this unit reaches but does not translate (logged by Game).
    std::vector<const char*> stubs;
    // Not in the cartridge: the grass cells pulled this frame, outside
    // subspace, for the check catalogue (Game::ReportPlucks).
    struct Pluck {
        uint8_t screen, cell, tile;
    };
    std::vector<Pluck> plucks;
    // Not in the cartridge: the lives PlayerState07_Dead took (DeathLink).
    int livesTaken = 0;

private:
    // =====================================================================
    // The state machine (bank $12, lines 6344-6760)
    // =====================================================================

    // CODE_128000: the player with no input (a door's walk-out).
    void CODE_128000() {
        W8(Ram::Global_ControllerHold1, 0x00);
        W8(Ram::Global_ControllerPress1, 0x00);
        W8(Ram::Global_ControllerHold2, 0x00);
        W8(Ram::Global_ControllerPress2, 0x00);
        CODE_128008();
    }

    // CODE_128008: the hurt/grow sound when HP crosses $10 (small <-> big),
    // then the state.
    void CODE_128008() {
        a = R8(Ram::Player_CurrentState);
        if (Cmp(a, Def::PlayerState02_PickupSomething), !c) {
            a = 0x00;
            y = 0x10;
            Cmp(y, R8(Ram::Player_CurrentHP));
            Rol();
            a ^= R8(0x06C2);
            if (a != 0) {
                // Glitch (kept): in subspace the sound is skipped.
                if (R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0x02) {
                    y = R8(0x06C2);
                    W8(Ram::Global_SoundCh1, R8(0x119B3F + y));
                }
                // CODE_12802B
                W8(Ram::Player_PickupAnimationTimer, 0x1E);
                W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState08_HasBeenHurt));
            }
        }
        // CODE_128033
        CODE_128037();
    }

    // CODE_128037: SMB2U_ExecutePtr on the state (DATA_12803F at $12803F),
    // leaving its jump in scratch $0A-$0D as the cartridge's does.
    void CODE_128037() {
        static constexpr uint8_t kDATA_12803F[] = {0x71, 0x80, 0x3B, 0x81, 0x09, 0x81, 0xF1, 0x81, 0xA7, 0x81,
                                                   0xD5, 0x81, 0x2C, 0x82, 0xDE, 0x80, 0x4D, 0x82}; // $12803F
        W8(0x64, 0x00);
        a = R8(Ram::Player_CurrentState);
        W8(0x0D, y);
        W8(0x0A, T(kDATA_12803F, a * 2u));
        W8(0x0B, T(kDATA_12803F, a * 2u + 1));
        W8(0x0C, 0x12);
        const uint8_t state = a;
        a = R8(0x0A);
        y = R8(0x0D);
        switch (state) {
        case 0: PlayerState00_Normal(); return;
        case 1: PlayerState01_Climbing(); return;
        case 2: PlayerState02_PickupSomething(); return;
        case 3: PlayerState03_ClimbingScreenExit(); return;
        case 4: PlayerState04_EnterVase(); return;
        case 5: PlayerState05_ExitVase(); return;
        case 6: PlayerState06_InHawkmouth(); return;
        case 7: PlayerState07_Dead(); return;
        case 8: PlayerState08_HasBeenHurt(); return;
        default: DispatchOverrun("DATA_12803F", state);
        }
    }

    // SMB2U_PlayerState00_Normal ($128071): the SMAS debug mode's free
    // movement (A on pad 2 toggles it, X gives star power and full HP), or
    // the physics.
    void PlayerState00_Normal() {
        static constexpr uint8_t kDATA_128051[] = {0x00, 0x00, 0x00, 0x00, 0x40, 0x40, 0x40, 0x00,
                                                   0xC0, 0xC0, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00}; // $128051
        static constexpr uint8_t kDATA_128061[] = {0x00, 0x40, 0xC0, 0x00, 0x00, 0x40, 0xC0, 0x00,
                                                   0x00, 0x40, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00}; // $128061
        SMB2U_CombineButtonInputs();
        if (R8(Smas::SRAM_SMAS_Global_EnableSMASDebugModeFlag) != 0) {
            if (R8(Ram::Global_ControllerPress2) & Joy::A) {
                W8(Ram::Level_FreeMovementDebugFlag,
                   static_cast<uint8_t>((R8(Ram::Level_FreeMovementDebugFlag) & 0x01) ^ 0x01));
            }
            // CODE_12808B
            if (R8(Ram::Global_ControllerPress2) & Joy::X) {
                W8(Ram::Player_StarPowerTimer, 0x30);
                W8(Ram::Player_NumberOfHealthUpgrades, 0x02);
                W8(Ram::Player_CurrentHP, 0x3F);
                W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_HaveStar));
            }
            // CODE_1280A5
            if (R8(Ram::Level_FreeMovementDebugFlag) != 0) {
                a = static_cast<uint8_t>(R8(Ram::Global_ControllerHold1) &
                                         ((Joy::DPadU >> 8) | (Joy::DPadD >> 8) | (Joy::DPadL >> 8) | (Joy::DPadR >> 8)));
                x = a;
                const uint8_t pushed = x; // PHX
                W8(Ram::Player_YSpeed, T(kDATA_128051, x));
                UpdatePlayerSpritePosition_Y();
                x = pushed; // PLX
                W8(Ram::Player_XSpeed, T(kDATA_128061, x));
                CODE_1280D2();
                return;
            }
        }
        // CODE_1280C3
        CODE_12834B();
        CODE_128272();
        if (CODE_128565()) return; // the vine grab's PLA x4
        CheckIfPlayerIsTouchingTheScreenEdge();
        UpdatePlayerSpritePosition_Y();
        CODE_1280D2();
    }

    // CODE_1280D2: X movement for slot 0; on a vertical level the X page
    // is always 0.
    void CODE_1280D2() {
        x = 0x00;
        UpdatePlayerSpritePosition_X();
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a == 0) W8(Ram::Player_XPosHi, a);
    }

    // SMB2U_PlayerState07_Dead ($1280DE): hop and fall off the screen,
    // then take a life and leave (ExitLevelAction 1, or 2 on the last).
    void PlayerState07_Dead() {
        if (R8(Ram::Player_PickupAnimationTimer) != 0) return;
        if (R8(Ram::Player_OnScreenPosYHi) == 0x02) {
            // CODE_1280F9
            W8(Ram::Player_BasePose, 0x02);
            y = 0x01;
            if (Dec(Ram::Player_CurrentLifeCount) == 0) ++y;
            ++livesTaken; // not in the cartridge
            W8(Ram::Level_ExitLevelAction, y); // CODE_128105
            return;
        }
        UpdatePlayerSpritePosition_Y();
        a = R8(Ram::Player_YSpeed);
        if (!Neg(a) && (Cmp(a, 0x39), c)) return;
        // CODE_1280F4
        W8(Ram::Player_YSpeed, static_cast<uint8_t>(R8(Ram::Player_YSpeed) + 2));
    }

    // SMB2U_PlayerState02_PickupSomething ($128109): the pick-up animation's
    // steps, timed per step by the character's stats; then back to normal,
    // in the air and ducking (both undone next frame).
    void PlayerState02_PickupSomething() {
        a = R8(Ram::Player_PickupAnimationTimer);
        if (a != 0) return; // CODE_12813A
        x = R8(Ram::Player_CarriedSpriteIndex);
        y = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if (Cmp(y, 0x02), !c) {
            // CODE_128134: A is still 0.
            W8(Ram::Player_CurrentState, a);
            Inc(Ram::Player_InAirFlag);
            Inc(Ram::Player_DuckingFlag);
            return;
        }
        Dec(Ram::NorSpr_IsBeingCarriedFlag + x);
        W8(Ram::Player_BasePose, R8(0x119B47 - 0x02 + y));
        a = R8(Ram::NorSpr_CurrentStatus + x);
        bool quick = a == Def::NorSprStatus06_DrawDugUpSand;
        if (!quick) {
            a = R8(Ram::NorSpr_SpriteID + x);
            quick = a == Def::SpriteID_NorSpr32_SmallVeggie;
        }
        if (quick) a = R8(0x119B41 - 0x02 + y); // CODE_128129
        // BPL CODE_128131: a negative quick delay falls through to the
        // character's own.
        if (!quick || Neg(a)) a = R8(Ram::Player_GrabBigObjectDelayFrame6 - 0x02 + y); // CODE_12812E
        W8(Ram::Player_PickupAnimationTimer, a); // CODE_128131
    }

    // SMB2U_PlayerState01_Climbing ($12813B): up/down and left/right at the
    // vine's speeds; off the vine when the cell ahead is not climbable or
    // the player is not centred on it.
    void PlayerState01_Climbing() {
        a = static_cast<uint8_t>(R8(Ram::Global_ControllerHold1) & ((Joy::DPadU >> 8) | (Joy::DPadD >> 8)));
        Lsr();
        Lsr();
        y = a;
        if (Cmp(y, 0x02) == 0) HandleVineClimbingSoundAndAnimation();
        // CODE_128149
        W8(Ram::Player_YSpeed, R8(0x11CBF1 + y));
        a = static_cast<uint8_t>(R8(Ram::Global_ControllerHold1) & ((Joy::DPadL >> 8) | (Joy::DPadR >> 8)));
        y = a;
        W8(Ram::Player_XSpeed, R8(0x119B4D + y));
        a = R8(Ram::Player_XPosLo);
        c = false;
        Adc(0x04);
        a &= 0x0F;
        if (Cmp(a, 0x08), !c) {
            y = R8(0x11CB08);
            if (!Neg(R8(Ram::Player_YSpeed))) ++y;
            // CODE_12816B
            x = 0x00;
            CODE_128195();
            if (c || Neg(R8(Ram::Player_YSpeed))) {
                if (!c) W8(Ram::Player_YSpeed, x); // STX: stop climbing up off the vine's top
                // CODE_128178
                CODE_1280D2();
                UpdatePlayerSpritePosition_Y();
                return;
            }
        }
        // CODE_12817E
        W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState00_Normal));
    }

    // SMB2U_HandleVineClimbingSoundAndAnimation ($128183): every 8 frames,
    // flip the facing and play the climbing sound.
    void HandleVineClimbingSoundAndAnimation() {
        a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x07);
        if (a != 0) return;
        a = static_cast<uint8_t>(R8(Ram::Player_FacingDirection) ^ 0x01);
        W8(Ram::Player_FacingDirection, a);
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_ClimbVine);
        W8(Ram::Global_SoundCh1, a);
    }

    // CODE_128195: carry set if the tile the probe (CODE_13F900, entry Y)
    // finds is one of DATA_119B50's twelve climbable tiles.
    void CODE_128195() {
        CODE_13F900();
        a = R8(0x00);
        for (y = 0x0B; !Neg(y); --y) { // CODE_12819D
            if (Cmp(a, R8(0x119B50 + y)) == 0) return; // carry set
        }
        c = false;
    }

    // SMB2U_PlayerState04_EnterVase ($1281A7): sink into the vase a pixel a
    // frame; on the next cell boundary, set the return point and warp (a
    // level exit, a teleport, or into the generic vase). PLA/PLA: returns
    // out of the whole player routine.
    void PlayerState04_EnterVase() {
        W8(0x64, 0x20);
        a = Inc(Ram::Player_YPosLo);
        if ((a & 0x0F) != 0) return;
        SMB2U_SetReturnPointForWhenLeavingVaseOrSubspace();
        W8(Ram::Player_EntranceTypeToUse, 0x02);
        a = R8(Ram::Player_VaseWarpType);
        if (a == 0) {
            W8(Ram::Level_ExitLevelAction, 0x04);
            return;
        }
        if (Cmp(a, 0x01) != 0) {
            W8(Ram::Player_TeleportFlag, a); // CODE_1281C9
            return;
        }
        W8(Ram::Player_InsideGenericVaseOrSubspaceFlag, a); // CODE_1281D1
    }

    // SMB2U_PlayerState05_ExitVase ($1281D5): rise out of the vase.
    void PlayerState05_ExitVase() {
        W8(0x64, 0x20);
        a = Dec(Ram::Player_YPosLo);
        a &= 0x0F;
        if (Cmp(a, 0x0F) == 0) W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_ExitVase));
        // CODE_1281E8
        a = static_cast<uint8_t>(R8(Ram::Player_YPosLo) & 0x0F);
        if (a == 0) W8(Ram::Player_CurrentState, a);
    }

    // SMB2U_PlayerState03_ClimbingScreenExit ($1281F1): climb on until the
    // screen edge the direction points at (DATA_119B5C/5E), then teleport
    // (entrance type 3, the vine); or climbing again at DATA_119B60's row.
    // USA: the plain CMP arms.
    void PlayerState03_ClimbingScreenExit() {
        a = R8(Ram::Player_YSpeed);
        Asl();
        Rol();
        a &= 0x01;
        y = a;
        if (Cmp(R8(Ram::Player_OnScreenPosYHi), R8(0x119B5C + y)) == 0 &&
            Cmp(R8(Ram::Player_OnScreenPosYLo), R8(0x119B5E + y)) == 0) {
            Inc(Ram::Player_TeleportFlag);
            W8(Ram::Player_EntranceTypeToUse, 0x03);
            return;
        }
        // CODE_128211
        a = R8(Ram::Player_OnScreenPosYHi);
        if (a == 0) {
            a = R8(Ram::Player_OnScreenPosYLo);
            if (Cmp(a, R8(0x119B60 + y)) == 0) {
                W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState01_Climbing)); // CODE_128227
                return;
            }
        }
        // CODE_12821E
        a = y;
        if (a != 0) HandleVineClimbingSoundAndAnimation();
        UpdatePlayerSpritePosition_Y(); // CODE_128224
    }

    // SMB2U_PlayerState06_InHawkmouth ($12822C): carried into the Hawkmouth
    // (X speed 4 on USA), or back to normal when its timer runs out.
    void PlayerState06_InHawkmouth() {
        a = R8(Ram::Player_InHawkmouthTimer);
        if (a == 0) {
            W8(Ram::Player_CurrentState, a); // CODE_12824A
            return;
        }
        UpdatePlayerSpritePosition_Y();
        a = R8(0x005A);
        if (a == 0) return; // CODE_12824C
        W8(0x64, 0x20);
        W8(Ram::Player_XSpeed, 0x04);
        W8(Ram::Player_FacingDirection, 0x01);
        CODE_1280D2();
        CODE_1283D1();
    }

    // SMB2U_PlayerState08_HasBeenHurt ($12824D): the hurt/grow flash --
    // $06C2 flips on the five frames DATA_119B62 lists; then normal (or
    // climbing, on the climbing pose).
    void PlayerState08_HasBeenHurt() {
        a = R8(Ram::Player_PickupAnimationTimer);
        if (a != 0) {
            Inc(Ram::Player_HurtTimer);
            for (y = 0x04; !Neg(y); --y) { // CODE_128255
                if (Cmp(a, R8(0x119B62 + y)) == 0) {
                    W8(0x06C2, static_cast<uint8_t>(R8(0x06C2) ^ 0x01));
                    return;
                }
            }
            return;
        }
        // CODE_128267: A is 0 (Normal) unless the pose is climbing.
        y = R8(Ram::Player_BasePose);
        if (Cmp(y, 0x0A) == 0) a = static_cast<uint8_t>(Def::PlayerState01_Climbing);
        W8(Ram::Player_CurrentState, a);
    }

    // =====================================================================
    // Walking, jumping and gravity (lines 6760-7200)
    // =====================================================================

    // CODE_128272: the ground controls -- jump, duck and the power-jump
    // charge, walking acceleration -- then the speed caps and throwing.
    void CODE_128272() {
        CODE_1283D1();
        if (R8(Ram::Player_InAirFlag) != 0) goto CODE_1282D5;
        if (R8(Ram::Player_DuckingFlag) != 0) {
            if (R8(Ram::Player_PickupAnimationTimer) != 0) goto CODE_128304;
            Dec(Ram::Player_DuckingFlag); // CODE_128284
        }
        // CODE_128286
        if (Neg(R8(Ram::Global_ControllerPress1))) { // A or B
            Inc(Ram::Player_InAirFlag);
            W8(Ram::Player_BasePose, 0x06);
            CODE_12830B();
            W8(Ram::Global_SoundCh2, static_cast<uint8_t>(Def::Define_SMAS_Sound0061_Jump));
            W8(0x078C, 0x00);
        }
        // CODE_12829B
        if (R8(Ram::Player_RidingMagicCarpetFlag) != 0) goto CODE_128304;
        if (R8(Ram::Player_InQuicksandDepth) != 0) goto CODE_1282D5;
        if ((R8(Ram::Global_ControllerHold1) & (Joy::DPadD >> 8)) == 0) goto CODE_1282D5;
        if (R8(Ram::Player_DoorTypeBeingEntered) != 0) goto CODE_1282D5;
        Inc(Ram::Player_DuckingFlag);
        W8(0x078C, 0x00);
        W8(Ram::Player_BasePose, 0x04);
        if (R8(Ram::Player_InAirFlag) != 0) goto CODE_1282D5;
        // The power-jump charge: $3C frames on USA ($30 on PAL).
        if (Cmp(R8(Ram::Player_PowerJumpCharge), 0x3C), c) goto CODE_128304;
        if (Cmp(Inc(Ram::Player_PowerJumpCharge), 0x3C) == 0) {
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_ChargeJump));
        }
        goto CODE_128304;

    CODE_1282D5:
        if (Cmp(R8(Ram::Player_PowerJumpCharge), 0x3C), !c) W8(Ram::Player_PowerJumpCharge, 0x00);
        // CODE_1282E1
        a = static_cast<uint8_t>(R8(Ram::Global_ControllerHold1) & ((Joy::DPadL >> 8) | (Joy::DPadR >> 8)));
        if (a == 0) goto CODE_128304;
        a &= (Joy::DPadR >> 8);
        W8(Ram::Player_FacingDirection, a);
        y = a;
        a = R8(0x0624);
        Lsr();
        Lsr();
        a &= R8(Ram::Global_FrameCounter);
        if (a == 0) {
            a = R8(Ram::Player_XSpeed);
            c = false;
            Adc(R8(0x119B67 + y));
            W8(Ram::Player_XSpeed, a);
        }
        // CODE_1282FD
        W8(Ram::Player_PowerJumpCharge, 0x00);
        CODE_128423(); // CODE_128307
        return;

    CODE_128304:
        CODE_128398();
        CODE_128423();
    }

    // CODE_12830B: the jump's Y speed -- from quicksand, or the character's
    // table by (running, power jump, carrying); a power jump drops the
    // controller's hold for this frame.
    void CODE_12830B() {
        if (Cmp(R8(Ram::Player_InQuicksandDepth), 0x02), c) {
            a = R8(Ram::Player_QuicksandJumpYSpeed);
            W8(Ram::Player_YSpeed, a);
            if (a != 0) {
                W8(Ram::Player_PowerJumpCharge, 0x00); // CODE_128345
                return;
            }
        }
        // CODE_128319
        a = R8(Ram::Player_XSpeed);
        if (Neg(a)) {
            a ^= 0xFF;
            c = false;
            Adc(0x01);
        }
        // CODE_128322
        Cmp(a, 0x08);
        a = 0x00;
        W8(Ram::Player_SubYPos, a);
        Rol();
        y = R8(Ram::Player_PowerJumpCharge);
        if (Cmp(y, 0x3C), c) {
            // LDA #Joypad_None also zeroes A, and the CPY's carry goes into
            // the ROL below: the power-jump row (2) of the table.
            a = static_cast<uint8_t>(Joy::None);
            W8(Ram::Global_ControllerHold1, a);
        }
        // CODE_128335
        Rol();
        Asl();
        a |= R8(Ram::Player_CarryingSomethingFlag);
        y = a;
        W8(Ram::Player_YSpeed, R8(Ram::Player_StandingJumpSpeed + y));
        W8(Ram::Player_HoverTimer, R8(Ram::Player_MaxHoverTime));
        W8(Ram::Player_PowerJumpCharge, 0x00); // CODE_128345
    }

    // CODE_12834B: gravity -- quicksand's, or the character's with or
    // without the jump button held; Peach hovers (HoverTimer) while it is
    // held at the top of a jump; the fall speed caps at $39.
    void CODE_12834B() {
        if (Cmp(R8(Ram::Player_InQuicksandDepth), 0x02), c) {
            a = R8(Ram::Player_QuicksandJumpYAcceleration);
            if (a != 0) goto CODE_128385;
        }
        // CODE_128357
        a = R8(Ram::Player_GravityNoHoldButton);
        y = R8(Ram::Global_ControllerHold1);
        if (Neg(y)) {
            a = R8(Ram::Player_GravityHoldButton);
            y = R8(Ram::Player_YSpeed);
            // CPY #$FC / BMI: signed on the difference.
            if (!Neg(static_cast<uint8_t>(y - 0xFC))) {
                y = R8(Ram::Player_HoverTimer);
                if (y != 0) {
                    Dec(Ram::Player_HoverTimer);
                    a = R8(Ram::Global_FrameCounter);
                    Lsr();
                    Lsr();
                    Lsr();
                    a &= 0x03;
                    y = a;
                    W8(Ram::Player_YSpeed, R8(0x119B69 + y));
                    return;
                }
            }
        }
        // CODE_12837D
        y = R8(Ram::Player_YSpeed);
        if (!Neg(y) && (Cmp(y, 0x39), c)) goto CODE_12838A;
    CODE_128385:
        c = false;
        Adc(R8(Ram::Player_YSpeed));
        W8(Ram::Player_YSpeed, a);
    CODE_12838A:
        if (R8(Ram::Player_HoverTimer) != R8(Ram::Player_MaxHoverTime)) W8(Ram::Player_HoverTimer, 0x00);
    }

    // CODE_128398: on the ground, friction every ($0624+1)th frame, and the
    // standing pose.
    void CODE_128398() {
        if (R8(Ram::Player_InAirFlag) != 0) return;
        a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & R8(0x0624));
        if (a == 0) {
            a = static_cast<uint8_t>(R8(Ram::Player_XSpeed) & 0x80);
            Asl();
            Rol();
            y = a;
            a = R8(Ram::Player_XSpeed);
            Adc(R8(0x119B6D + y)); // carry from the ROL (0)
            x = a;
            a ^= R8(0x119B67 + y);
            if (!Neg(a)) x = 0x00; // reached zero
            W8(Ram::Player_XSpeed, x); // CODE_1283B7
        }
        // CODE_1283B9
        if (R8(Ram::Player_DuckingFlag) != 0) return;
        if (R8(Ram::Player_BasePose) == 0x09) return;
        W8(Ram::Player_BasePose, 0x02);
        a = 0x00;
        W8(Ram::Player_WalkingFrameTimer, a);
        W8(Ram::Player_WalkBobbingIndex, a);
        W8(0x078B, a);
    }

    // CODE_1283D1: the walking animation -- the frame length from the X
    // speed (DATA_119B6F), Peach's float pose in the air.
    void CODE_1283D1() {
        if (R8(Ram::Player_DuckingFlag) != 0) return;
        if (R8(Ram::Player_InAirFlag) != 0) {
            if (R8(Ram::Player_CharacterGFXSet) != 0x03) return;
            if (R8(Ram::Player_WalkingFrameTimer) != 0) goto CODE_12841B;
            a = 0x02;
        } else {
            // CODE_1283E7
            if (R8(Ram::Player_WalkingFrameTimer) != 0) goto CODE_12841B;
            a = 0x05;
            if (R8(0x0624) == 0) {
                a = R8(Ram::Player_XSpeed);
                if (Neg(a)) {
                    a ^= 0xFF;
                    c = false;
                    Adc(0x01);
                }
                // CODE_1283FB
                Lsr();
                Lsr();
                Lsr();
                y = a;
                a = R8(0x119B6F + y);
            }
        }
        // CODE_128402
        W8(Ram::Player_WalkingFrameTimer, a);
        W8(0x078C, 0x02);
        if (Dec(0x078B) & 0x80) W8(0x078B, 0x02);
        // CODE_128413
        if (Dec(Ram::Player_WalkBobbingIndex) & 0x80) W8(Ram::Player_WalkBobbingIndex, 0x01);
    CODE_12841B:
        y = R8(Ram::Player_WalkBobbingIndex);
        W8(Ram::Player_BasePose, R8(0x119B79 + y));
    }

    // CODE_128423: the X speed caps (walk, carrying or quicksand; half
    // again running), then throwing what is carried (X/Y pressed) unless
    // something solid is in the way.
    void CODE_128423() {
        y = 0x02;
        if (Cmp(R8(Ram::Player_InQuicksandDepth), 0x02), !c) {
            --y;
            if (R8(Ram::Player_CarryingSomethingFlag) == 0) {
                --y; // CODE_128442
            } else {
                x = R8(Ram::Player_CarriedSpriteIndex);
                a = R8(Ram::NorSpr_SpriteID + x);
                if (Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie), !c) {
                    // CODE_128443: y = 1
                } else if (Cmp(a, Def::SpriteID_NorSpr39_MushroomBlock), !c) {
                    --y;
                } else if (Cmp(a, Def::SpriteID_NorSpr3B_FallingLog), !c) {
                    // y = 1
                } else {
                    --y;
                }
            }
        }
        // CODE_128443
        const bool running = (R8(Ram::Global_ControllerHold1) & 0x40) != 0; // BIT / BVC: X or Y
        a = R8(Ram::Player_RightWalkSpeed + y);
        if (running) {
            Lsr();
            c = false;
            Adc(R8(Ram::Player_RightWalkSpeed + y));
        }
        // CODE_12844F
        if (Neg(Cmp(a, R8(Ram::Player_XSpeed)))) W8(Ram::Player_XSpeed, a);
        // CODE_128455
        a = R8(Ram::Player_LeftWalkSpeed + y);
        if (running) {
            c = true;
            Ror();
            c = false;
            Adc(R8(Ram::Player_LeftWalkSpeed + y));
        }
        // CODE_128462
        if (!Neg(Cmp(a, R8(Ram::Player_XSpeed)))) W8(Ram::Player_XSpeed, a);
        CODE_128468();
    }

    // CODE_128468: throwing what is carried (X/Y pressed) unless something
    // solid is in the way. (Its own member, not in the listing, for a guest
    // player's hands: GuestPlayerHost.cpp.)
    void CODE_128468() {
        if (!(R8(Ram::Global_ControllerPress1) & 0x40)) return;
        if (R8(Ram::Player_CarryingSomethingFlag) == 0) return;
        y = 0x00;
        x = R8(Ram::Player_CarriedSpriteIndex);
        if (R8(Ram::NorSpr_CurrentStatus + x) == Def::NorSprStatus06_DrawDugUpSand) return;
        a = R8(Ram::NorSpr_SpriteID + x);
        if ((Cmp(a, Def::SpriteID_NorSpr39_MushroomBlock), c) && (Cmp(a, Def::SpriteID_NorSpr3A_POWBlock), !c)) {
            // the mushroom block: y = 0
        } else {
            // CODE_128485
            if (Cmp(a, Def::SpriteID_NorSpr37_PurpleBomb), !c) {
                CODE_1284BE();
                return;
            }
            y = 0x02;
        }
        // CODE_12848B: a solid cell ahead blocks the throw.
        W8(0x07, y);
        a = static_cast<uint8_t>((R8(Ram::Player_FacingDirection) << 1) | R8(Ram::Player_DuckingFlag));
        x = a;
        y = R8(0x11CB03 + x);
        x = R8(Ram::Player_CarriedSpriteIndex);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr36_Coin);
        if (Cmp(a, R8(Ram::NorSpr_SpriteID + x)), c) {
            ++y; // CODE_1284AC
        } else {
            a = R8(Ram::Player_XSpeed);
            if (Neg(a)) {
                a ^= 0xFF;
                c = false;
                Adc(0x01);
            }
            // CODE_1284A8
            if (Cmp(a, 0x08), c) ++y;
        }
        // CODE_1284AD
        x = 0x00;
        CODE_13F900();
        a = R8(0x00);
        y = R8(0x07);
        CODE_13F99C();
        if (!c) CODE_1284BE();
    }

    // CODE_1284BE: the throw -- the pose, the sound, and the sprite's speeds
    // by (heavy?, moving?) and facing; a standing throw nudges it ahead.
    void CODE_1284BE() {
        W8(Ram::Player_BasePose, 0x09);
        W8(Ram::Player_WalkBobbingIndex, 0x02);
        W8(Ram::Player_WalkingFrameTimer, 0x0A);
        Dec(Ram::Player_CarryingSomethingFlag);
        W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_SMB2UThrow));
        W8(Ram::NorSpr_SpriteToCarryThroughScreenTransition, 0x00);
        W8(Ram::Player_DuckingFlag, 0x00);
        W8(Ram::Global_ControllerPress1, 0x00);
        W8(0x01, 0x00);
        x = R8(Ram::Player_CarriedSpriteIndex);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr36_Coin);
        Cmp(a, R8(Ram::NorSpr_SpriteID + x));
        RolM(0x01);
        a = R8(Ram::Player_XSpeed);
        if (Neg(a)) {
            a ^= 0xFF;
            c = false;
            Adc(0x01);
        }
        // CODE_1284EC
        Cmp(a, 0x08);
        if (RolM(0x01) == 0) {
            y = R8(Ram::Player_FacingDirection);
            a = R8(0x119B88 + y);
            c = false;
            Adc(R8(Ram::NorSpr_XPosLo + x));
            W8(Ram::NorSpr_XPosLo + x, a);
            if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
                --y;
                a = y;
                Adc(R8(Ram::NorSpr_XPosHi + x));
                W8(Ram::NorSpr_XPosHi + x, a);
            }
        }
        // CODE_128506
        y = R8(0x01);
        W8(Ram::NorSpr_YSpeed + x, R8(0x119B84 + y));
        a = static_cast<uint8_t>((R8(0x01) << 1) | R8(Ram::Player_FacingDirection));
        y = a;
        W8(Ram::NorSpr_XSpeed + x, R8(0x119B7C + y));
        W8(Ram::NorSpr_HasBeenTossedTimer + x, 0x01);
        W8(Ram::NorSpr_IsBeingCarriedFlag + x, 0x00);
        W8(0x5B + x, 0x00);
    }

    // =====================================================================
    // Tile collision and what the player touches (lines 7205-7560)
    // =====================================================================

    // `ROR mem` (the RegisterMachine has ASL/LSR/ROL only).
    uint8_t RorM(uint32_t addr) {
        uint8_t v = R8(addr);
        const bool out = (v & 0x01) != 0;
        v = static_cast<uint8_t>((v >> 1) | (c ? 0x80 : 0));
        c = out;
        W8(addr, v);
        return v;
    }

    // CODE_128565: the player against the level. The vine/cherry probe
    // first, then two probe pairs vertically (the feet if falling, the head
    // if rising) and one horizontally; landing snaps Y to the cell, picks
    // up conveyor ($0A), slippery ($0C) and spike ($0E) flags, and checks
    // vases, doors and pulling; walls stop the X speed. Returns true when
    // the vine grab unwound the stack (PLA x4 in CODE_1286A6): the rest of
    // PlayerState00_Normal is skipped.
    bool CODE_128565() {
        a = 0x00;
        W8(0x5A, a);
        W8(0x0624, a);
        W8(0x07, a);
        W8(0x0A, a);
        W8(0x0E, a);
        W8(0x0C, a);
        if (CODE_12866A()) return true;
        a = static_cast<uint8_t>((R8(Ram::Player_DuckingFlag) << 1) | R8(Ram::Player_CarryingSomethingFlag));
        x = a;
        W8(0x08, R8(0x11CAFD + x));
        a = R8(Ram::Player_YSpeed);
        c = false;
        Adc(R8(Ram::Player_YSpeedOffset));
        if (Neg(a)) {
            // Rising: the head probes.
            CODE_12861D();
            CODE_128662();
            if (R8(0x5A) != 0) goto CODE_1285E5;
            goto CODE_128600;
        }
        // CODE_128596: falling or standing -- the feet.
        CODE_128662();
        CODE_12861D();
        if (R8(0x5A) == 0) {
            // In the air; in worlds 2 and 6, quicksand.
            a = 0x00;
            x = 0x01;
            y = R8(Ram::Level_CurrentWorld);
            if (Cmp(y, 0x01) == 0 || Cmp(y, 0x05) == 0) CODE_129A0E();
            // CODE_1285B2
            W8(Ram::Player_InQuicksandDepth, a);
            W8(Ram::Player_InAirFlag, x);
            goto CODE_128600;
        }
        // CODE_1285BA: landed (USA: only within the cell's top 4 pixels).
        W8(Ram::Player_InQuicksandDepth, 0x00);
        a = static_cast<uint8_t>(R8(Ram::Player_YPosLo) & 0x0C);
        if (a != 0) goto CODE_128600;
        W8(Ram::Player_InAirFlag, a);
        W8(Ram::Player_YPosLo, static_cast<uint8_t>(R8(Ram::Player_YPosLo) & 0xF0));
        LsrM(0x0A);
        if (c) {
            x = R8(0x0A);
            W8(Ram::Player_XSpeedOffset, R8(0x119B9A + x));
        }
        // CODE_1285D9
        LsrM(0x0C);
        if (c) W8(0x0624, 0x0F);
        // CODE_1285E2
        CODE_12877B();
    CODE_1285E5:
        W8(Ram::Player_YSpeed, 0x00);
        W8(Ram::Player_YSpeedOffset, 0x00);
        if (R8(Ram::Player_StarPowerTimer) == 0) {
            LsrM(0x0E);
            if (c) {
                W8(Ram::Level_SpriteTileXDispLo, R8(Ram::Player_OnScreenPosXLo));
                RorM(Ram::NorSpr_CurrentSlotID); // carry set: marks "not a sprite"
                CODE_129A52();
            }
        }
    CODE_128600:
        y = 0x02;
        a = R8(Ram::Player_XSpeed);
        c = false;
        Adc(R8(Ram::Player_XSpeedOffset));
        if (!Neg(a)) {
            --y;
            CODE_128662();
        }
        // CODE_12860E
        W8(0x6E, y);
        CODE_12861D();
        if (R8(0x5A) & 0x03) CODE_128BD8();
        return false;
    }

    // CODE_12861D: CODE_128620 twice.
    void CODE_12861D() {
        CODE_128620();
        CODE_128620();
    }

    // CODE_128620: probe offset $08 against solidity class $07
    // (DATA_119B8A), noting spikes ($2E), ice ($26) and conveyors ($60/
    // $61), and OR the side's bit (DATA_119B92) into $5A.
    void CODE_128620() {
        x = 0x00;
        y = R8(0x08);
        CODE_13F900();
        x = R8(0x07);
        y = R8(0x119B8A + x);
        a = R8(0x00);
        CODE_13F99C();
        if (c) {
            if (Cmp(a, 0x2E) == 0) {
                a = R8(0x119B8A + x);
                W8(0x0E, a);
                if (a != 0) goto CODE_128658;
            }
            // CODE_128640
            if (Cmp(a, 0x26) == 0) {
                a = R8(0x119B8A + x);
                W8(0x0C, a);
                if (a != 0) goto CODE_128658;
            }
            // CODE_12864B
            c = true;
            Sbc(0x60);
            if (Cmp(a, 0x02), !c) {
                Asl();
                a |= R8(0x119B8A + x);
                W8(0x0A, a);
            }
        CODE_128658:
            W8(0x5A, static_cast<uint8_t>(R8(0x119B92 + x) | R8(0x5A)));
        }
        // CODE_12865F
        CODE_128665();
    }

    // CODE_128662 / CODE_128665: the next probe ($07, $08), twice or once.
    void CODE_128662() {
        CODE_128665();
        CODE_128665();
    }
    void CODE_128665() {
        Inc(0x07);
        Inc(0x08);
    }

    // CODE_12866A: the body probe (alternating frames between two points):
    // a vine to grab (Up/Down, hands free, centred), or a cherry (every
    // fifth a star). Returns true when grabbing the vine unwinds.
    bool CODE_12866A() {
        y = R8(0x11CB07);
        a = R8(Ram::Global_FrameCounter);
        Lsr();
        if (!c) ++y;
        // CODE_128673
        x = 0x00;
        CODE_128195();
        if (c) {
            // CODE_1286A6
            if ((R8(Ram::Global_ControllerHold1) & ((Joy::DPadU >> 8) | (Joy::DPadD >> 8))) == 0) return false;
            y = R8(Ram::Player_CarryingSomethingFlag);
            if (y != 0) return false;
            a = R8(Ram::Player_XPosLo);
            c = false;
            Adc(0x04);
            a &= 0x0F;
            if (Cmp(a, 0x08), c) return false;
            W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState01_Climbing));
            W8(0x078C, 0x00);
            W8(Ram::Player_InAirFlag, y);
            W8(Ram::Player_DuckingFlag, y);
            W8(Ram::Player_BasePose, 0x0A);
            return true; // PLA x4
        }
        a = R8(0x00);
        if (Cmp(a, 0x4E) != 0) return false;
        // A cherry (the CMP left the carry set for the SBC).
        a = Inc(Ram::Player_CurrentCherryCount);
        Sbc(0x05);
        if (a == 0) {
            W8(Ram::Player_CurrentCherryCount, a);
            CODE_129945();
        }
        // CODE_128690
        W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_CollectCherry));
        a = R8(0x06);
        c = false;
        Adc(0x08);
        a &= 0xF0;
        W8(0x0212, a);
        a = 0x40;
        CODE_128BF4();
        return false;
    }

    // CODE_1286CF: pull what the player is standing on into a free slot
    // (6-8) -- $09 picks the item (DATA_119B9F); a sixth big vegetable is a
    // stopwatch, a second 1-up mushroom a small vegetable -- and start the
    // pick-up.
    void CODE_1286CF() {
        for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x02);; ) { // CODE_1286D1
            if (R8(Ram::NorSpr_CurrentStatus + x) == 0) break;
            ++x;
            if (Cmp(x, static_cast<uint8_t>(Def::MaxNormalSpriteSlot + 0x01)), c) return;
        }
        // CODE_1286DB
        W8(0x79 + x, R8(0x00));
        W8(Ram::NorSpr_XPosHi + x, R8(0x03));
        W8(Ram::NorSpr_YPosHi + x, R8(0x04));
        W8(Ram::NorSpr_XPosLo + x, R8(0x05));
        W8(Ram::NorSpr_YPosLo + x, R8(0x06));
        a = 0x00;
        W8(Ram::NorSpr_HasBeenTossedTimer + x, a);
        W8(0x9F + x, a);
        W8(0xB1 + x, a);
        W8(0x0D00 + x, a);
        CODE_1299D5();
        a = static_cast<uint8_t>(Def::NorSprStatus01_Normal);
        y = R8(0x09);
        if (Cmp(y, 0x0E) == 0) {
            W8(Ram::NorSprStatus06_DrawDugUpSand_DespawnTimer + x, 0x20);
            a = static_cast<uint8_t>(Def::NorSprStatus06_DrawDugUpSand);
        }
        // CODE_12870C
        W8(Ram::NorSpr_CurrentStatus + x, a);
        a = R8(0x119B9F + y);
        W8(Ram::NorSpr_SpriteID + x, a);
        if (Cmp(a, Def::SpriteID_NorSpr36_Coin) == 0) W8(0x079E, 0x00);
        // CODE_12871A
        y = 0xFF;
        if (Cmp(a, Def::SpriteID_NorSpr37_PurpleBomb) == 0 || (Cmp(a, Def::SpriteID_NorSpr09_BobOmb) == 0 && (y = 0x50, true))) {
            // CODE_128726
            a = y;
            W8(0x86 + x, a);
        } else if (Cmp(a, Def::SpriteID_NorSpr40_1Up) == 0) {
            // CODE_12872B
            if (R8(Ram::Player_HasCollected1UpMushroom) != 0) {
                W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr32_SmallVeggie));
            }
        } else if (Cmp(a, Def::SpriteID_NorSpr33_LargeVeggie) == 0) {
            // CODE_12873B
            y = static_cast<uint8_t>(R8(Ram::Player_BigVeggiePluckedCounter) + 1);
            if (Cmp(y, 0x05), c) {
                W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr46_Stopwatch));
                y = 0x00;
            }
            W8(Ram::Player_BigVeggiePluckedCounter, y); // CODE_12874D
        }
        // CODE_128750
        CODE_129978();
        W8(0x5B + x, 0x04);
        a = 0x40;
        CODE_13FA0D();
        W8(Ram::NorSpr_IsBeingCarriedFlag + x, 0x07);
        W8(Ram::Player_CarriedSpriteIndex, x);
        W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState02_PickupSomething));
        W8(Ram::Player_PickupAnimationTimer, 0x06);
        W8(Ram::Player_BasePose, 0x08);
        Inc(Ram::Player_CarryingSomethingFlag);
        W8(0x078C, 0x00);
        W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_SMB2UPickupItem));
    }

    // CODE_12877B: standing on something, hands free -- ducking on a vase
    // ($6E generic, $6A warp; $6F the warp-zone vase in subspace) goes in;
    // X/Y pulls a mushroom block, POW or the sand ($9D); otherwise the
    // cell above is checked for doors and grass.
    void CODE_12877B() {
        y = R8(Ram::Player_CarryingSomethingFlag);
        if (y != 0) {
            CODE_1287F5();
            return;
        }
        if (R8(Ram::Player_DuckingFlag) == 0) {
            CODE_1287CE();
            return;
        }
        a = R8(0x00);
        x = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (Cmp(x, 0x02) == 0) {
            if (Cmp(a, 0x6F) != 0) {
                CODE_1287F5();
                return;
            }
        } else {
            // CODE_128792
            ++y;
            if (Cmp(a, 0x6E) != 0) {
                if (Cmp(a, 0x6A) != 0) {
                    CODE_1287F5();
                    return;
                }
                ++y;
            }
        }
        // CODE_12879C: centred on it?
        a = R8(Ram::Player_XPosLo);
        c = false;
        Adc(0x04);
        a &= 0x0F;
        if (Cmp(a, 0x08), c) {
            CODE_1287F5();
            return;
        }
        W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_EnterVase));
        W8(Ram::Player_XSpeed, 0x00);
        W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState04_EnterVase));
        W8(Ram::Player_VaseWarpType, y);
        CODE_1287BC();
    }

    // CODE_1287BC: snap the player's X to the nearest cell.
    void CODE_1287BC() {
        a = R8(Ram::Player_XPosLo);
        c = false;
        Adc(0x08);
        a &= 0xF0;
        W8(Ram::Player_XPosLo, a);
        if (c && R8(Ram::Level_IsHorizontalLevelFlag) != 0) Inc(Ram::Player_XPosHi);
    }

    // CODE_1287CE: X/Y on a mushroom block, POW ($64-$67) or diggable sand.
    void CODE_1287CE() {
        if (!(R8(Ram::Global_ControllerPress1) & 0x40)) {
            CODE_1287F5();
            return;
        }
        a = R8(Ram::Player_XPosLo);
        c = false;
        Adc(0x06);
        a &= 0x0F;
        if (Cmp(a, 0x0C), c) {
            CODE_1287F5();
            return;
        }
        a = R8(0x00);
        if (Cmp(a, 0x9D) == 0) {
            a = 0x0E;
        } else {
            // CODE_1287E7
            if (Cmp(a, 0x68), c) {
                CODE_1287F5();
                return;
            }
            c = true;
            Sbc(0x64);
            if (!c) {
                CODE_1287F5();
                return;
            }
        }
        // CODE_1287F0
        W8(0x09, a);
        CODE_1286CF();
    }

    // CODE_1287F5: the cell the player stands in (one up from the feet):
    // Up at a door (or a key-locked one while holding the key), X/Y on
    // pluckable grass ($43-$4C; in subspace the first two coins, then
    // mushrooms).
    void CODE_1287F5() {
        if (R8(Ram::Player_DuckingFlag) != 0) return;
        a = R8(0x06);
        c = true;
        Sbc(0x10);
        W8(0x06, a);
        W8(0xE6, a);
        a = R8(0x04);
        Sbc(0x00);
        W8(0x04, a);
        W8(0x01, a);
        W8(0x02, R8(0x03));
        CODE_128B6D();
        if (c) return;
        x = R8(0x03);
        const uint8_t pushedX = x; // PHX
        CODE_1299DB();
        {
            const unsigned r = R16(0x01) + 0x7000;
            W16(0xC4, static_cast<uint16_t>(r));
        }
        W8(0xC6, R8(0x03));
        y = R8(0xE7);
        a = LdaLong(0xC4);
        if (a != 0) {
            a = Ld01();
            if (Cmp(a, 0x2B) != 0 && Cmp(a, 0x2A) != 0) {
                x = a;
                a = R8(kDATA_14CCBD + x);
            }
        } else {
            a = Ld01(); // CODE_128840
        }
        // CODE_128842
        x = pushedX; // PLX
        W8(0x03, x);
        W8(0x00, a);
        if (R8(Ram::Player_CarryingSomethingFlag) != 0) {
            x = R8(Ram::Player_CarriedSpriteIndex);
            y = R8(Ram::NorSpr_SpriteID + x);
            if (Cmp(y, Def::SpriteID_NorSpr3D_Key) != 0) return;
        }
        // CODE_128854
        x = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (Cmp(x, 0x02) != 0) {
            for (y = 0x07; !Neg(y); --y) { // CODE_12885D
                if (Cmp(a, R8(0x119BAE + y)) == 0) {
                    CODE_128896();
                    return;
                }
            }
        }
        // CODE_128865
        if (!(R8(Ram::Global_ControllerPress1) & 0x40)) return;
        W8(0x00, a);
        if (Cmp(a, 0x4D), c) return;
        c = true;
        Sbc(0x43);
        if (!c) return;
        // CODE_128875: pluckable grass.
        x = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (Cmp(x, 0x02) == 0) {
            if (Cmp(R8(Ram::Level_HasCollectedCoinDuringSubspaceTripCounter), 0x02), !c) {
                Inc(0x0622);
                x = 0x00;
            }
            a = x; // CODE_128888
        }
        // CODE_128889
        c = false;
        Adc(0x04);
        W8(0x09, a);
        if (R8(0x04AE) == 0) {
            CODE_128896();
            return;
        }
        // Not in the cartridge: the cell ($E9 its buffer screen, $E7 its
        // row and column) and the grass tile, kept for the check catalogue
        // if the pull finds a free slot. In subspace ($E9 is the room's own
        // screen) the grass is a copy of the level's, and is no check; a
        // generic vase's is its own (Game::ReportPlucks).
        const Pluck pluck{R8(0xE9), R8(0xE7), R8(0x00)};
        const bool inLevel = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0x02;
        const uint8_t carrying = R8(Ram::Player_CarryingSomethingFlag);
        CODE_1286CF();
        if (inLevel && R8(Ram::Player_CarryingSomethingFlag) != carrying) plucks.push_back(pluck);
    }

    // CODE_128896: a door (Y = its index in DATA_119BAE): Up, centred
    // (6-3's Bob-omb cave entrances by position), the locked door only
    // with the key; the stopwatch is parked, and the door type dispatched
    // (DATA_128922) -- a potion door (type 4) exits the level.
    void CODE_128896() {
        a = static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1);
        if (a != 0) {
            if (!(R8(Ram::Global_ControllerPress1) & (Joy::DPadU >> 8))) return;
            CODE_15D1C5();
            if (!c) {
                a = R8(0x00);
                if (Cmp(a, R8(0x119BAE + 0x01)) == 0) {
                    if (R8(Ram::Player_CarryingSomethingFlag) == 0) return;
                    x = R8(Ram::Player_CarriedSpriteIndex);
                    if (R8(Ram::NorSpr_SpriteID + x) != Def::SpriteID_NorSpr3D_Key) return;
                }
                // CODE_1288BC
                a = R8(Ram::Player_XPosLo);
                c = false;
                Adc(0x05);
                a &= 0x0F;
                if (Cmp(a, 0x0A), c) return;
                W8(0x079D, R8(Ram::NorSpr_StopWatchTimer));
                W8(Ram::NorSpr_StopWatchTimer, 0x80);
                W8(0x079C, 0x80);
                if (R8(Ram::Player_XPosLo) & 0x08) {
                    a = R8(Ram::Player_XPosLo);
                    c = false;
                    Adc(0x08);
                    W8(Ram::Player_XPosLo, a);
                    a = R8(Ram::Player_XPosHi);
                    Adc(0x00);
                    W8(Ram::Player_XPosHi, a);
                }
                // CODE_1288E8
                W8(Ram::Player_XPosLo, static_cast<uint8_t>(R8(Ram::Player_XPosLo) & 0xF0));
            }
            // CODE_1288EE
            a = 0x01;
            W8(Ram::NorSpr3C_Door_DespawnTimer, a);
            W8(Ram::Player_HurtTimer, a);
            W8(Ram::Player_XSpeed, 0x00);
            W8(Ram::Player_DoorTypeBeingEntered, y);
            W8(Ram::Player_BobombAndBrownDoorState, 0x00);
            W8(Ram::Level_OrangeDoorAnimationFrameCounter, 0x00);
        }
        // CODE_128900
        if (Cmp(y, 0x04) == 0) {
            --y;
            W8(Ram::Level_ExitLevelAction, y);
            return;
        }
        // CODE_128909
        a = R8(Ram::Player_DoorTypeBeingEntered);
        if (!Neg(a) && (Cmp(a, 0x05), c)) {
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Door1));
            return;
        }
        // CODE_128918: ExecutePtr on the door type.
        static constexpr uint8_t kDATA_128922[] = {0x1D, 0x8B, 0x30, 0x8B, 0x4F, 0x8B, 0x4F, 0x8B,
                                                   0x4F, 0x8B, 0x4F, 0x8B, 0x4F, 0x8B, 0x4F, 0x8B}; // $128922
        W8(Ram::Player_EntranceTypeToUse, 0x01);
        a = y;
        const uint8_t door = a;
        ExecutePtrScratch(kDATA_128922, sizeof kDATA_128922, door);
        switch (door) {
        case 0: CODE_128B1D(); return;
        case 1: CODE_128B30(); return;
        case 2: case 3: case 4: case 5: case 6: case 7: CODE_128B4F(); return;
        default: DispatchOverrun("DATA_128922", door);
        }
    }

    // SMB2U_ExecutePtr's scratch: $0D = Y, $0A-$0B = the entry, $0C = bank
    // $12; A ends as the entry's low byte, Y restored.
    void ExecutePtrScratch(const uint8_t* table, std::size_t size, uint8_t index) {
        if (index * 2u + 1 >= size) DispatchOverrun("an ExecutePtr table", index);
        W8(0x0D, y);
        W8(0x0A, table[index * 2u]);
        W8(0x0B, table[index * 2u + 1]);
        W8(0x0C, 0x12);
        a = table[index * 2u];
        y = R8(0x0D);
    }

    // CODE_128B1D: an ordinary door -- its sprite, then CODE_128B20.
    void CODE_128B1D() {
        CODE_1298DD();
        CODE_128B20();
    }
    void CODE_128B20() {
        Inc(Ram::Level_OrangeDoorAnimationFrameCounter);
        Inc(Ram::Player_PlayerLocked);
        CODE_1287BC();
        W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Door1));
    }

    // CODE_128B30: the locked door -- with the key, unlock it (the key puffs
    // away, the door sprite opens).
    void CODE_128B30() {
        W8(Ram::Player_DoorTypeBeingEntered, 0x00);
        if (R8(Ram::Player_CarryingSomethingFlag) == 0) return;
        y = R8(Ram::Player_CarriedSpriteIndex);
        if (R8(Ram::NorSpr_SpriteID + y) != Def::SpriteID_NorSpr3D_Key) return;
        Inc(Ram::Player_HasUnlockedDoor);
        a = y;
        x = a;
        CODE_1299C0();
        CODE_1298D9();
        CODE_128B20();
    }

    // CODE_128B4F: a teleporting door.
    void CODE_128B4F() {
        W8(Ram::Player_DoorTypeBeingEntered, 0x00);
        Inc(Ram::Player_TeleportFlag);
    }

    // =====================================================================
    // The brown door (door type 5) and the Bob-omb door (lines 7430-7560,
    // 7870-8100)
    // =====================================================================

    // CODE_128932: door types 5 and up, while being entered.
    void CODE_128932() {
        if (Cmp(R8(Ram::Player_DoorTypeBeingEntered), 0x05) != 0) {
            SMB2U_ProcessBobOmbDoor();
            return;
        }
        CODE_128942();
    }

    // CODE_128942: the brown door's four states (DATA_128950). $071E gets
    // the caller's Y first, which the frame routine does not set here --
    // the port has no Y to give it (every state but the first overwrites
    // it; see LevelFrame.cpp).
    void CODE_128942() {
        static constexpr uint8_t kDATA_128950[] = {0x58, 0x89, 0x6E, 0x89, 0xA2, 0x8A, 0x95, 0x89}; // $128950
        W8(Ram::Player_HurtTimer, 0x01);
        W8(0x071E, y);
        a = R8(Ram::Player_BobombAndBrownDoorState);
        const uint8_t state = a;
        ExecutePtrScratch(kDATA_128950, sizeof kDATA_128950, state);
        switch (state) {
        case 0: CODE_128958(); return;
        case 1: CODE_12896E(); return;
        case 2: BobombAndBrownDoorState02_FadeOutPlayerPalette(); return;
        case 3: CODE_128995(); return;
        default: DispatchOverrun("DATA_128950", state);
        }
    }

    void CODE_128958() {
        W8(0x077A, 0x00);
        Inc(Ram::Player_BobombAndBrownDoorState);
        W8(0x077B, R8(Ram::Player_StarPowerTimer));
        W8(Ram::Player_StarPowerTimer, 0x00);
        W8(Ram::Player_PowerJumpCharge, 0x00);
        Inc(Ram::Player_PlayerLocked);
    }

    // CODE_12896E: the door opening, 16 frames.
    void CODE_12896E() {
        W8(0x071C, 0xC0);
        W8(0x071D, 0x01);
        W8(0x071F, 0x01);
        W8(0x071E, 0xE0);
        DrawBrownDoorOpeningAnimation();
        a = Inc(0x077A);
        if (Cmp(a, 0x10), !c) return;
        Inc(Ram::Player_BobombAndBrownDoorState); // CODE_12898E
        W8(0x077A, 0x00);
    }

    // CODE_128995: the door closing; then the walk-out (door type $FF).
    void CODE_128995() {
        W8(0x071C, 0x20);
        W8(0x071D, 0x00);
        W8(0x071F, 0x00);
        W8(0x071E, 0x40);
        DrawBrownDoorOpeningAnimation();
        a = Dec(0x077A);
        if (!Neg(a)) return;
        // CODE_1289B3 (the USA arm's `LDA XSpeedOffset / BEQ / NOP` does
        // nothing)
        W8(Ram::Player_DoorTypeBeingEntered, 0xFF);
        W8(Ram::Player_StarPowerTimer, R8(0x077B));
        W8(Ram::Player_PlayerLocked, 0x00);
        W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Door2));
        a = R8(Ram::Player_XSpeedOffset);
    }

    // SMB2U_DrawBrownDoorOpeningAnimation ($1289DD): the door's two 8-tile
    // halves at the OAM slots $071C and $071E, the frame from $077A.
    void DrawBrownDoorOpeningAnimation() {
        static constexpr uint8_t kDATA_1289CD[] = {0x48, 0x58, 0x49, 0x59, 0x4A, 0x5A, 0x4B, 0x5B,
                                                   0x4C, 0x5C, 0x4D, 0x5D, 0x4E, 0x5E, 0x4F, 0x5F}; // $1289CD
        const uint8_t savedY = y, savedX = x; // PHY / PHX
        const unsigned frame = R8(0x077A) & 0x0C;
        uint16_t slot = R16(0x071C);
        CODE_128A45(slot, 0x22);
        for (unsigned i = 0; i < 4; ++i) {
            W8(OAMBuffer::Tile(i) + slot, kDATA_1289CD[frame + i]);
            W8(OAMBuffer::Tile(4 + i) + slot, kDATA_1289CD[frame + i]);
        }
        slot = R16(0x071E);
        CODE_128A45(slot, 0x20);
        for (unsigned i = 0; i < 8; ++i) W8(OAMBuffer::Tile(i) + slot, 0xE4);
        x = savedX; // PLX / PLY
        y = savedY;
        a = 0xE4;
    }

    // CODE_128A45: eight OAM entries at `slot` (16-bit Y) -- two columns of
    // four at the player's on-screen position, the right one flipped.
    void CODE_128A45(uint16_t slot, uint8_t prop) {
        for (unsigned i = 0; i < 4; ++i) {
            W8(OAMBuffer::Prop(i) + slot, prop);
            W8(OAMBuffer::Prop(4 + i) + slot, static_cast<uint8_t>(prop | 0x40));
        }
        const uint8_t sx = R8(Ram::Player_OnScreenPosXLo);
        for (unsigned i = 0; i < 4; ++i) {
            W8(OAMBuffer::XDisp(i) + slot, sx);
            W8(OAMBuffer::XDisp(4 + i) + slot, static_cast<uint8_t>(sx + 8));
        }
        uint8_t sy = R8(Ram::Player_OnScreenPosYLo);
        for (unsigned i = 0; i < 4; ++i) {
            W8(OAMBuffer::YDisp(i) + slot, sy);
            W8(OAMBuffer::YDisp(4 + i) + slot, sy);
            sy = static_cast<uint8_t>(sy + 8);
        }
        a = static_cast<uint8_t>(sy - 8);
    }

    // SMB2U_BobombAndBrownDoorState02_FadeOutPlayerPalette ($128AA2): each
    // frame, every component of the player's 16 colours down one step; the
    // door stays drawn; when all are black, the next state.
    void BobombAndBrownDoorState02_FadeOutPlayerPalette() {
        W16(0x0720, 0x0000);
        uint16_t v = 0;
        for (uint16_t x16 = 0x0100; x16 != 0x0120; x16 = static_cast<uint16_t>(x16 + 2)) {
            const uint32_t at = PaletteMirror::LowByte(0x80) - 0x0100 + x16;
            v = R16(at);
            if (v & 0x7C00) v = static_cast<uint16_t>(v - 0x0400);
            if (v & 0x03E0) v = static_cast<uint16_t>(v - 0x0020);
            if (v & 0x001F) v = static_cast<uint16_t>(v - 1);
            W16(0x071C, v);
            W16(at, v);
            W16(0x0720, static_cast<uint16_t>(R16(0x0720) | v)); // TSB
        }
        x = 0x20;
        Inc(Ram::Global_UpdateEntirePaletteFlag);
        W8(0x077A, 0x0F);
        W8(0x071C, 0x20);
        W8(0x071D, 0x00);
        W8(0x071F, 0x01);
        W8(0x071E, 0xE0);
        DrawBrownDoorOpeningAnimation();
        if ((R8(0x0720) | R8(0x0721)) != 0) return;
        Inc(Ram::Player_BobombAndBrownDoorState); // CODE_128B14
        W8(0x077A, 0x0F);
    }

    // SMB2U_ProcessBobOmbDoor_Main ($15D03A): 6-3's Bob-omb cave door (door
    // types above 5). M4, with the rest of 6-3.
    void SMB2U_ProcessBobOmbDoor() {
        stubs.push_back("SMB2U_ProcessBobOmbDoor ($15D03A, 6-3's Bob-omb door)");
    }

    // CODE_15D1C5 ($15D1C5): carry set in front of 6-3's two Bob-omb cave
    // doorways (by X position), which need no door tile.
    void CODE_15D1C5() {
        c = false;
        if (R8(Ram::Level_CurrentLevel) != Def::LevelID_6_3) return;
        const uint8_t sub = R8(Ram::Level_CurrentSublevelOfLevel);
        if (sub == Def::SublevelID_6_3_BobOmbCave) {
            // CODE_15D1E9
            if (R8(Ram::Player_XPosHi) != 0) return;
            a = R8(Ram::Player_XPosLo);
            c = a >= 0x50 && a < 0x60;
            return;
        }
        if (sub != Def::SublevelID_6_3_OutsideBobOmbCaveEntrance) return;
        if (R8(Ram::Player_XPosHi) != 0x04) return;
        a = R8(Ram::Player_XPosLo);
        c = a >= 0x90 && a < 0xA0;
    }

    // =====================================================================
    // The screen edge and walls (lines 8138-8160)
    // =====================================================================

    // SMB2U_CheckIfPlayerIsTouchingTheScreenEdge ($128BBB): on a
    // horizontal level the screen's edges are walls.
    void CheckIfPlayerIsTouchingTheScreenEdge() {
        if (R8(Ram::Level_IsHorizontalLevelFlag) == 0) return;
        a = R8(Ram::Player_OnScreenPosXLo);
        y = R8(0x6E);
        if (Cmp(y, 0x01) == 0) {
            if (Cmp(a, 0xE8), !c) return; // CODE_128BCD
        } else {
            if (Cmp(a, 0x08), c) return;
        }
        // CODE_128BD1
        W8(0x5A, static_cast<uint8_t>(R8(0x5A) | R8(0x119BB8 + y)));
        CODE_128BD8();
    }

    // CODE_128BD8: a wall on side $6E stops speed into it.
    void CODE_128BD8() {
        x = 0x00;
        y = R8(0x6E);
        a = static_cast<uint8_t>(R8(Ram::Player_XSpeed) ^ R8(0x119BBA + y));
        if (Neg(a)) W8(Ram::Player_XSpeed, x);
        a = static_cast<uint8_t>(R8(Ram::Player_XSpeedOffset) ^ R8(0x119BBA + y));
        if (Neg(a)) W8(Ram::Player_XSpeedOffset, x);
        W8(Ram::Player_SubXPos, x); // CODE_128BF0
    }

    // =====================================================================
    // Writing one tile (lines 8160-8300)
    // =====================================================================

    // CODE_128BF4: A into the level buffer at the probed cell ($E5/$E6/$E9)
    // and a two-row stripe for it (the vertical level's tilemap address
    // through CODE_128CAE/CODE_128CFE).
    void CODE_128BF4() {
        W8(Ram::Global_ScratchRAM7E0210, x);
        const uint8_t tile = a; // PHA
        CODE_1299DB();
        a = tile;
        y = R8(0xE7);
        St01(a);
        x = R8(Ram::Global_StripeImageUploadIndexLo);
        W8(StripeImageUploadTable::LowByte(0) + x, 0x00);
        if (R8(Ram::Level_IsHorizontalLevelFlag) == 0) {
            a = R8(0x0212);
            c = false;
            Adc(R8(0xE5));
            y = a;
        }
        // CODE_128C14
        a = static_cast<uint8_t>(y & 0xF0);
        Asl();
        RolM(StripeImageUploadTable::LowByte(0) + x);
        Asl();
        RolM(StripeImageUploadTable::LowByte(0) + x);
        W8(StripeImageUploadTable::HighByte(0) + x, a);
        a = static_cast<uint8_t>(y & 0x0F);
        Asl();
        Adc(R8(StripeImageUploadTable::HighByte(0) + x));
        W8(StripeImageUploadTable::HighByte(0) + x, a);
        c = false;
        Adc(0x20);
        W8(StripeImageUploadTable::HighByte(4) + x, a);
        const uint8_t savedX = x; // PHX
        CODE_128CAE();
        CODE_128CFE();
        x = savedX; // PLX
        bool masked = true;
        if (R8(0x0228) != 0) {
            if (y != 0) {
                a = R8(StripeImageUploadTable::LowByte(0) + x);
                masked = false;
            } else {
                y = 0x01; // CODE_128C48
            }
        }
        if (masked) {
            // CODE_128C4A
            a = R8(0x119BBD + y);
            c = false;
            Adc(R8(StripeImageUploadTable::LowByte(0) + x));
            a &= 0x0F;
            W8(StripeImageUploadTable::LowByte(0) + x, a);
        }
        // CODE_128C56
        W8(StripeImageUploadTable::LowByte(4) + x, a);
        W16(StripeImageUploadTable::LowByte(1) + x, 0x0300);
        W16(StripeImageUploadTable::LowByte(5) + x, 0x0300);
        // The tile's four words (DATA_11AD64/68 by its page, DB = $11).
        y = static_cast<uint8_t>(tile >> 6);
        W8(0x00, R8(0x11AD64 + y));
        W8(0x01, R8(0x11AD68 + y));
        uint16_t y16 = static_cast<uint16_t>((tile & 0x3F) << 3);
        auto word = [&]() {
            const uint16_t v = R16((0x110000u | R16(0x00)) + y16);
            y16 = static_cast<uint16_t>(y16 + 2);
            return v;
        };
        W16(StripeImageUploadTable::LowByte(2) + x, word());
        W16(StripeImageUploadTable::LowByte(3) + x, word());
        W16(StripeImageUploadTable::LowByte(6) + x, word());
        W16(StripeImageUploadTable::LowByte(7) + x, static_cast<uint16_t>(R16((0x110000u | R16(0x00)) + y16)));
        y = static_cast<uint8_t>(y16);
        W8(StripeImageUploadTable::LowByte(8) + x, 0xFF);
        a = static_cast<uint8_t>(x + 0x10);
        W8(Ram::Global_StripeImageUploadIndexLo, a);
        x = R8(Ram::Global_ScratchRAM7E0210);
    }

    // CODE_128CAE: on a vertical level past screen 0, move the stripe's
    // address down by the screen's rows (DATA_119C14/DATA_119C11), wrapping
    // through the two name tables; $0228 flags the bottom one.
    void CODE_128CAE() {
        W8(0x0228, 0x00);
        if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) return;
        a = R8(0x0535);
        if (a == 0) return;
        Lsr();
        Lsr();
        y = a;
        a = R8(StripeImageUploadTable::HighByte(0) + x);
        c = false;
        Adc(R8(0x119C14 + y));
        W8(StripeImageUploadTable::HighByte(0) + x, a);
        if (c) Inc(StripeImageUploadTable::LowByte(0) + x);
        // CODE_128CCC
        c = false;
        Adc(0x20);
        W8(StripeImageUploadTable::HighByte(4) + x, a);
        a = R8(StripeImageUploadTable::LowByte(0) + x);
        c = false;
        Adc(R8(0x119C11 + y));
        if (Neg(Cmp(a, 0x04))) {
            // CODE_128CFA
        } else if (Neg(Cmp(a, 0x08))) {
            // CODE_128CE7
            c = false;
            Adc(0x04);
            if (Neg(Cmp(a, 0x0C))) W8(0x0228, 0x01);
        } else if (!Neg(Cmp(a, 0x0C))) {
            c = true; // CODE_128CF7
            Sbc(0x0C);
        }
        W8(StripeImageUploadTable::LowByte(0) + x, a); // CODE_128CFA
    }

    // CODE_128CFE: Y = which name-table half the cell is in -- on a
    // horizontal level from the screen's parity, on a vertical one by
    // searching DATA_119BC1's row bounds for this screen (DATA_119C01/09
    // keep the row inside its $200 window).
    void CODE_128CFE() {
        a = static_cast<uint8_t>(R8(Ram::Level_IsHorizontalLevelFlag) << 1);
        y = a;
        if (y != 0) {
            if (!(R8(0x01) & 0x10)) ++y;
            return;
        }
        // CODE_128D0D
        CODE_128F33();
        y = 0x00;
        uint16_t a16 = static_cast<uint16_t>(((R16(0x00E7) & 0x00FF) + R16(0x01)) & 0x0FF0);
        W16(0x0226, a16);
        a16 = static_cast<uint16_t>(R16(0x0535) & 0x00FF);
        if (a16 != 0) a16 = static_cast<uint16_t>(((a16 >> 2) + 1) << 1);
        x = static_cast<uint8_t>(a16); // TAX, 8-bit X
        a16 = R16(0x0226);
        if (a16 < R16(0x119C09 + x)) {
            a16 = static_cast<uint16_t>(a16 + 0x0200);
            W16(0x0226, a16);
        } else {
            // CODE_128D41
            while (!(static_cast<uint16_t>(a16 - R16(0x119C01 + x)) & 0x8000)) {
                a16 = static_cast<uint16_t>(a16 - 0x0200);
                W16(0x0226, a16);
            }
        }
        // CODE_128D4F
        x = static_cast<uint8_t>(x << 3);
        a16 = R16(0x0226);
        while (!(static_cast<uint16_t>(a16 - R16(0x119BC1 + x)) & 0x8000)) { // CODE_128D5A
            x = static_cast<uint8_t>(x + 2);
            ++y;
        }
        // CODE_128D64
        y = static_cast<uint8_t>(((y & 0xFF) >> 2) ^ 0x01);
        a = y;
    }

    // CODE_128F33: $01-$02 = screen $E9 of the current sublevel's buffer.
    void CODE_128F33() {
        x = R8(0xE9);
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        Asl(); Asl(); Asl(); Asl();
        c = false;
        Adc(R8(0x11AAFB + x));
        W8(0x02, a);
        W8(0x01, R8(0x11AAF0 + x));
    }


    // CODE_13FA0D: write tile A at the cell under slot X's centre (a pulled
    // item's grass becomes $40), unless outside the level.
    void CODE_13FA0D() {
        const uint8_t tile = a; // PHA
        a = R8(Ram::NorSpr_XPosLo + x);
        c = false;
        Adc(0x08);
        {
            const bool saved = c; // PHP
            Lsr(); Lsr(); Lsr(); Lsr();
            W8(0xE5, a);
            c = saved; // PLP
        }
        a = R8(Ram::NorSpr_XPosHi + x);
        y = R8(Ram::Level_IsHorizontalLevelFlag);
        if (y != 0) Adc(0x00);
        W8(0x02, a); // CODE_13FA23
        a = R8(Ram::NorSpr_YPosLo + x);
        c = false;
        Adc(0x08);
        a &= 0xF0;
        W8(0xE6, a);
        W8(0x0212, a);
        a = R8(Ram::NorSpr_YPosHi + x);
        Adc(0x00);
        W8(0x01, a);
        CODE_128B6D(); // CODE_13F9EE
        a = tile; // PLA
        if (!c) CODE_128BF4();
    }

    // SMB2U_SetReturnPointForWhenLeavingVaseOrSubspace ($13FA42): outside a
    // vase, remember where the player is.
    void SMB2U_SetReturnPointForWhenLeavingVaseOrSubspace() {
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (a != 0) return;
        W8(Ram::Player_ReturnPointXPosHi, R8(Ram::Player_XPosHi));
        W8(Ram::Player_ReturnPointXPosLo, R8(Ram::Player_XPosLo));
        W8(Ram::Player_ReturnPointYPosHi, R8(Ram::Player_YPosHi));
        a = R8(Ram::Player_YPosLo);
        W8(Ram::Player_ReturnPointYPosLo, a);
    }

    // =====================================================================
    // Input and movement
    // =====================================================================

    // SMB2U_CombineButtonInputs ($14DE60): fold pad 2's low byte (A, X)
    // into the high byte the game reads -- with the SMAS controller type
    // set, B also counts as Y.
    void SMB2U_CombineButtonInputs() {
        const uint32_t hold1 = Ram::Global_ControllerHold1, press1 = Ram::Global_ControllerPress1;
        if (R8(Smas::SRAM_SMAS_Global_ControllerTypeX) == 0) {
            a = static_cast<uint8_t>(R8(Ram::Global_ControllerHold2) & (Joy::A | Joy::X));
            W8(hold1, static_cast<uint8_t>(R8(hold1) | a));
            a = static_cast<uint8_t>(R8(Ram::Global_ControllerPress2) &
                                     (Joy::A | (Joy::B >> 8) | Joy::X | (Joy::Y >> 8)));
            W8(press1, static_cast<uint8_t>(R8(press1) | a));
            return;
        }
        // CODE_14DE7B
        constexpr uint8_t kKeep = static_cast<uint8_t>(
            (Joy::DPadU >> 8) | (Joy::DPadD >> 8) | (Joy::DPadL >> 8) | (Joy::DPadR >> 8) | (Joy::Start >> 8) |
            (Joy::Select >> 8) | (Joy::Y >> 8));
        a = static_cast<uint8_t>((R8(hold1) & (Joy::B >> 8)) >> 1);
        W8(hold1, static_cast<uint8_t>(R8(hold1) | a));
        W8(0x00, static_cast<uint8_t>(R8(Ram::Global_ControllerHold2) & (Joy::A | Joy::X)));
        W8(hold1, static_cast<uint8_t>((R8(hold1) & kKeep) | R8(0x00)));
        a = static_cast<uint8_t>((R8(press1) & (Joy::B >> 8)) >> 1);
        W8(press1, static_cast<uint8_t>(R8(press1) | a));
        W8(0x00, static_cast<uint8_t>(R8(Ram::Global_ControllerPress2) & (Joy::A | Joy::X)));
        a = static_cast<uint8_t>((R8(press1) & kKeep) | R8(0x00));
        W8(press1, a);
    }

    // SMB2U_UpdatePlayerSpritePosition_Y / _X ($1284F8-ish; the macro at
    // line 46514), the USA arm: slot X's position (X = $0A for the Y axis,
    // whose variables sit $0A bytes on) plus its speed and speed offset in
    // 1/16 pixels, through the sub-pixel byte. The offset is cleared.
    void UpdatePlayerSpritePosition_Y() {
        x = 0x0A;
        UpdatePlayerSpritePosition_X();
    }
    void UpdatePlayerSpritePosition_X() {
        a = R8(Ram::Player_XSpeed + x);
        c = false;
        Adc(R8(Ram::Player_XSpeedOffset + x));
        const bool negative = Neg(a); // PHP (N)
        if (negative) {
            a ^= 0xFF;
            c = false;
            Adc(0x01);
        }
        // CODE_128533
        const uint8_t magnitude = a; // PHA
        y = static_cast<uint8_t>(magnitude >> 4);
        a = static_cast<uint8_t>(magnitude << 4); // PLA / ASL x4
        c = false;
        Adc(R8(Ram::Player_SubXPos + x));
        W8(Ram::Player_SubXPos + x, a);
        a = y;
        Adc(0x00);
        if (negative) { // PLP / BPL
            a ^= 0xFF;
            c = false;
            Adc(0x01);
        }
        // CODE_128550
        y = 0x00;
        if (Neg(Cmp(a, 0x00))) --y;
        c = false; // CODE_128557
        Adc(R8(Ram::Player_XPosLo + x));
        W8(Ram::Player_XPosLo + x, a);
        a = y;
        Adc(R8(Ram::Player_XPosHi + x));
        W8(Ram::Player_XPosHi + x, a);
        W8(Ram::Player_XSpeedOffset + x, 0x00);
    }

    // =====================================================================
    // Bank $12's player-side helpers (lines 9839-10100)
    // =====================================================================

    // CODE_129945: the star, spawned at the camera's bottom right (the fifth
    // cherry). The ADCs have no CLC: the carry is CODE_129AB4's.
    void CODE_129945() {
        if (!CODE_129AA9()) return;
        x = R8(0x00);
        W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr45_Star));
        a = R8(Ram::Global_CameraXPosLo);
        Adc(0xD0);
        W8(Ram::NorSpr_XPosLo + x, a);
        a = R8(Ram::Global_CameraXPosHi);
        Adc(0x00);
        W8(Ram::NorSpr_XPosHi + x, a);
        a = R8(Ram::Global_CameraYPosLo);
        Adc(0xE0);
        W8(Ram::NorSpr_YPosLo + x, a);
        a = R8(Ram::Global_CameraYPosHi);
        Adc(0x00);
        W8(Ram::NorSpr_YPosHi + x, a);
        CODE_1299A4();
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // CODE_129A0E: quicksand ($92 shallow, $93 deep): sink at that speed;
    // sinking a whole cell ($04EC, the entry cell's parity) past row $0C
    // kills. Returns the depth in A (0 if not quicksand) and X one less
    // (the caller's in-air flag).
    void CODE_129A0E() {
        a = 0x01;
        y = R8(0x00);
        if (Cmp(y, 0x92) != 0) {
            if (Cmp(y, 0x93) != 0) {
                a = 0x00;
                return;
            }
            a = 0x08; // CODE_129A1D
        }
        // CODE_129A1F
        W8(Ram::Player_YSpeed, a);
        if (R8(Ram::Player_InQuicksandDepth) == 0) {
            W8(0x04EC, static_cast<uint8_t>(R8(Ram::Player_YPosLo) & 0x10));
        }
        // CODE_129A2D
        y = static_cast<uint8_t>(R8(Ram::Player_YPosLo) & 0x0F);
        a = static_cast<uint8_t>((R8(0x04EC) ^ R8(Ram::Player_YPosLo)) & 0x10);
        if (a != 0) {
            if (Cmp(y, 0x0C), c) {
                W8(Ram::Player_PickupAnimationTimer, 0x00);
                CODE_14E39F();
            }
            y = 0x04; // CODE_129A47
        }
        // CODE_129A49
        if (Cmp(y, 0x04), !c) y = 0x01;
        a = y; // CODE_129A4F
        --x;
    }

    // CODE_129A52: spikes (or a hurting sprite) -- lose $10 HP, knocked
    // back from $0429 with a hop and $7F frames of invincibility; at no HP,
    // die.
    void CODE_129A52() {
        if (R8(Ram::Player_HurtTimer) != 0) return;
        a = R8(Ram::Player_CurrentHP);
        c = true;
        Sbc(0x10);
        if (!c) {
            // CODE_129A80
            W8(Ram::Player_YSpeed, 0xC0);
            a = 0x20;
            W8(Ram::Player_PickupAnimationTimer, a);
            y = R8(Ram::NorSpr_CurrentSlotID);
            if (!Neg(y)) {
                Lsr();
                W8(0x0438 + y, a);
            }
            CODE_14E39F(); // CODE_129A90
            return;
        }
        W8(Ram::Player_CurrentHP, a);
        W8(Ram::Player_HurtTimer, 0x7F);
        a = R8(Ram::Player_OnScreenPosXLo);
        c = true;
        Sbc(R8(Ram::Level_SpriteTileXDispLo));
        Asl();
        Asl();
        W8(Ram::Player_XSpeed, a);
        a = 0xC0;
        y = R8(Ram::Player_YSpeed);
        if (Neg(y)) a = 0x00;
        W8(Ram::Player_YSpeed, a); // CODE_129A78
        W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_IntoPipe));
    }

    // CODE_14E39F ($14E39F): the player dies (Game::KillPlayer_CODE_14E39F
    // is the same routine for callers that do not track X; this one saves
    // the X it has, as the cartridge does).
    void CODE_14E39F() {
        W8(0x078C, 0x00);
        W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState07_Dead));
        W8(Ram::Player_CurrentHP, 0x00);
        W8(Ram::Player_PowerJumpCharge, 0x00);
        W8(Ram::Player_StarPowerTimer, 0x00);
        W8(Ram::Player_DoorTypeBeingEntered, 0x00);
        W8(Ram::Player_BasePose, 0x07);
        a = R8(Ram::Player_CarryingSomethingFlag);
        if (a != 0) {
            Dec(Ram::Player_CarryingSomethingFlag);
            y = R8(Ram::Player_CarriedSpriteIndex);
            W8(Ram::NorSpr_HasBeenTossedTimer + y, a);
            Lsr();
            W8(Ram::NorSpr_IsBeingCarriedFlag + y, a);
            W8(Ram::NorSpr_XSpeed + y, a);
            a = 0xE0;
            W8(0x0D, x);
            x = R8(Ram::NorSpr_CurrentStatus + y);
            if (Cmp(x, Def::NorSprStatus07_SinkInQuicksand) != 0) W8(Ram::NorSpr_YSpeed + y, a);
            x = R8(0x0D); // CODE_14E3D6
        }
        // CODE_14E3D8
        a = static_cast<uint8_t>(Def::LevelMusic_Death);
        W8(Ram::Global_MusicCh1, a);
    }
};

} // namespace

void Game::Player_CODE_128008() {
    if (((foreign_ && foreignStart_.star) || pendingStarArmed_) && R8(Ram::Player_CurrentState) == 0x00) {
        pendingStarArmed_ = false;
        ForeignStarAtStart(); // not in the cartridge (Foreign.cpp; and the counted box's Starman)
    }
    if (GuestPlayerHostFrame()) return; // not in the cartridge: a guest player's frame (GuestPlayerHost.cpp)
    PlayerEngine engine(bus_, &cpu_);
    engine.Player();
    for (const char* name : engine.stubs) Stub(name, "M4");
    if (!foreign_) deaths_ += engine.livesTaken; // not in the cartridge: a guest's lives are the host's
    GuestPlayerHostPlace(); // not in the cartridge: a guest player follows SMB2U's own
    ReportPlucks(engine);
}

// Not in the cartridge: a pulled patch of grass is a check (Randomizer/
// Checks.h), keyed by the level and sublevel it is in and its cell -- pulled
// by SMB2U's player or by a guest player's hands.
//
// Inside a generic vase SMB2 builds the level's vase (sublevel entry 4,
// SublevelID_X_X_GenericVase) into the buffer's screen $0A and plays it as
// sublevel 4 (LoadGenericVaseLevelData); the scan decodes that entry as a
// sublevel of its own, on screen 0. So a patch pulled there is sublevel 4's,
// screen 0 -- reported as screen $0A, it named no location, and 1-2's 1-up
// grass in its first vase never went (a tester's report, 2026-10-22).
// Subspace's grass is the level's own, mirrored: no check of its own.
template <typename Engine>
void Game::ReportPlucks(const Engine& engine) {
    if (!options_.reportChecks) return;
    const uint8_t inside = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
    if (inside == 0x02) return;
    const uint8_t area = static_cast<uint8_t>(R8(Ram::Level_CurrentLevel) * 10 + R8(Ram::Level_CurrentSublevelOfLevel));
    for (const auto& p : engine.plucks) {
        const uint8_t screen = inside == 0x01 && p.screen == kVaseBufferScreen ? 0x00 : p.screen;
        checks_.push_back(Randomizer::PickupLocation(2, Randomizer::CheckKind::Grass, area,
                                                     static_cast<uint16_t>(screen << 8 | p.cell), false));
    }
}

bool Game::GuestPlayerCollision_CODE_128565() {
    PlayerEngine engine(bus_, &cpu_);
    const bool unwound = engine.Collision();
    for (const char* name : engine.stubs) Stub(name, "R6");
    ReportPlucks(engine); // his hands pull grass too (AP2 2b)
    return unwound;
}

void Game::GuestPlayerThrow_CODE_128468() {
    PlayerEngine engine(bus_, &cpu_);
    engine.Throw();
    for (const char* name : engine.stubs) Stub(name, "R6");
}

void Game::GuestPlayerCombineButtons() {
    PlayerEngine engine(bus_, &cpu_);
    engine.CombineButtons();
}

void Game::GuestPlayerHurt_CODE_129A52() {
    PlayerEngine engine(bus_, &cpu_);
    engine.Hurt();
    for (const char* name : engine.stubs) Stub(name, "R6");
}

void Game::PlayerNoInput_CODE_128000() {
    PlayerEngine engine(bus_, &cpu_);
    engine.PlayerNoInput();
    for (const char* name : engine.stubs) Stub(name, "M4");
    if (!foreign_) deaths_ += engine.livesTaken; // not in the cartridge
    GuestPlayerHostPlace(); // not in the cartridge: a guest player follows SMB2U's own
}

void Game::EnterDoor_CODE_128932() {
    PlayerEngine engine(bus_, &cpu_);
    engine.EnterDoor();
    for (const char* name : engine.stubs) Stub(name, "M4");
}

void Game::Player_CODE_1283D1() {
    PlayerEngine engine(bus_, &cpu_);
    engine.Ending_CODE_1283D1();
    for (const char* name : engine.stubs) Stub(name, "M5");
}

void Game::Player_CODE_1280D2() {
    PlayerEngine engine(bus_, &cpu_);
    engine.Ending_CODE_1280D2();
    for (const char* name : engine.stubs) Stub(name, "M5");
}

void Game::Player_CODE_12830B() {
    PlayerEngine engine(bus_, &cpu_);
    engine.Ending_CODE_12830B();
    for (const char* name : engine.stubs) Stub(name, "M5");
}

void Game::Player_UpdatePlayerSpritePosition_Y() {
    PlayerEngine engine(bus_, &cpu_);
    engine.Ending_UpdatePlayerSpritePosition_Y();
    for (const char* name : engine.stubs) Stub(name, "M5");
}

void Game::DoorEntered_CODE_128B20() {
    PlayerEngine engine(bus_, &cpu_);
    engine.DoorEntered();
    for (const char* name : engine.stubs) Stub(name, "M4");
}

void Game::SetReturnPoint_CODE_13FA42() {
    PlayerEngine engine(bus_, &cpu_);
    engine.SetReturnPoint();
    for (const char* name : engine.stubs) Stub(name, "M4");
}

void Game::WriteTileAtSprite_CODE_13FA0D() {
    PlayerEngine engine(bus_, &cpu_);
    engine.WriteTile();
    for (const char* name : engine.stubs) Stub(name, "M4");
}

} // namespace Games::SMB2U
