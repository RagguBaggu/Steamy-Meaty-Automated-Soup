// SMB2U's sprite engine (M3 Unit 4): the sprite list, the nine normal
// sprite slots and their dispatch.
//
// CODE_129B00 runs once a frame from the level frame: its first call after
// a load initialises the sublevel's sprite state (and a sprite carried
// through the transition) and sweeps the sprite list around the camera;
// every later call is CODE_129C6B -- the sprite list at the camera's edges,
// the stopwatch, then each slot's timers, random numbers, screen position
// and status routine (DATA_129D5D), then the generator.
//
// The dispatch tables are read from the cartridge (bank $12 is mapped
// whole) and the port switches on the routine each entry points at: the
// routines translated so far run, the rest are logged stubs. The frame
// check hooks exactly the same set on the cartridge's side
// (Tools/Smb2uIndex/oracle_level.sprite_hooks, whose IMPLEMENTED list must
// match the cases here).
//
// Register level, on the level frame's shared register file.
//
// Line numbers are Routine_Macros_SMB2U.asm's; addresses are SMAS (USA)'s
// from Tools/Smb2uIndex/labels.json -- bank $12's sprite code sits in
// shifted regions, so the listing's label names are not its addresses.

#include "Games/SMB2U/Game.h"

#include <cstdio>
#include <vector>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB2U/SpriteSlots.h"

namespace Games::SMB2U {

namespace {

// Dispatch tables (the word tables after each ExecutePtr JSL).
constexpr uint32_t kDATA_129D5D = 0x129D56; // status routines, 10
constexpr uint32_t kDATA_129D1A = 0x129D13; // generator routines, 4
constexpr uint32_t kDATA_129D7C = 0x129D75; // sprite list: vertical, horizontal
constexpr uint32_t kDATA_129EF2 = 0x129EEC; // init routines, $47
// Routines the dispatch reaches (SMAS addresses).
constexpr uint32_t kStatus00_EmptySlot = 0x129D20;
constexpr uint32_t kGenSpr49_TurnOffGenerators = 0x129D1B;
constexpr uint32_t kCODE_129D80 = 0x129D79; // the horizontal sprite list
constexpr uint32_t kCODE_129E09 = 0x129E02; // the vertical one
constexpr uint32_t kDefaultInit_CODE_129F9D = 0x129F96;
// Tables in bank $11.
constexpr uint32_t kDATA_11AB47 = 0x11AB47;
constexpr uint32_t kDATA_119780 = 0x119780, kDATA_119784 = 0x119784, kDATA_119788 = 0x119788,
                   kDATA_11978C = 0x11978C;
constexpr uint32_t kDATA_119790 = 0x119790, kDATA_119792 = 0x119792;
constexpr uint32_t kDATA_1197B0 = 0x1197B0;
constexpr uint32_t kDATA_11CC23 = 0x11CC23;
constexpr uint32_t kDATA_11CC45 = 0x11CC45, kDATA_11CC8C = 0x11CC8C, kDATA_11CCD3 = 0x11CCD3,
                   kDATA_11CD1A = 0x11CD1A;
constexpr uint32_t kLevelSpriteData_Ptrs_Hi1 = 0x11F4BB, kLevelSpriteData_Ptrs_Lo1 = 0x11F4D0,
                   kLevelSpriteData_Ptrs_Hi2 = 0x11F4E5, kLevelSpriteData_Ptrs_Lo2 = 0x11F4FA;
constexpr uint8_t kLevelSpriteDataBank = 0x11; // SMB2U_LevelSpriteData_Main>>16

class SpriteEngine : SpriteSlots {
public:
    SpriteEngine(Soup::Bus& bus, Regs* shared) : SpriteSlots(bus, "Sprites", shared) {}

    void Frame() { CODE_129B00(); }
    void BufferSpriteList() { SMB2U_BufferSpriteListData(); }

    // Per-sprite routines reached but not yet translated (Game logs them).
    std::vector<uint32_t> stubs;

private:
    // SMB2U_ExecutePtr_Absolute ($118776) from a bank-$12 JSL whose table
    // is at `table`: the scratch $0A-$0D it leaves, A = the entry's low
    // byte (B its high), the carry of its ASL (clear), Y restored. Returns
    // the routine's address.
    uint32_t ExecutePtr(uint32_t table, uint8_t index) {
        W8(0x0D, y);
        W8(0x0A, static_cast<uint8_t>(table - 1));
        const uint16_t entry = R16(table + static_cast<uint32_t>(index) * 2);
        W16(0x0A, entry);
        W8(0x0C, static_cast<uint8_t>(table >> 16));
        a = static_cast<uint8_t>(entry);
        b = static_cast<uint8_t>(entry >> 8);
        c = false;
        y = R8(0x0D);
        return (table & 0xFF0000) | entry;
    }

    // A dispatched routine the port does not translate yet: return at once
    // (the frame check hooks the same address on the cartridge's side).
    void Untranslated(uint32_t routine) { stubs.push_back(routine); }

    // =====================================================================
    // CODE_129B00: the first frame, or the per-frame engine (lines
    // 10111-10300)
    // =====================================================================

    void CODE_129B00() {
        a = R8(0x04AE);
        if (a != 0) {
            CODE_129C6B();
            return;
        }
        // CODE_129B09: the sublevel's sprite state from scratch (A = 0).
        Inc(0x04AE);
        for (uint32_t addr : {Ram::Level_UnusedRAM7E0593, Ram::Level_ShakeLayer1Timer, uint32_t{0x04C7},
                              Ram::NorSprXX_Hawkmouth_OpenMouthSize, Ram::NorSprXX_Hawkmouth_CloseMouthFlag,
                              Ram::GenSpr_SpriteID, Ram::NorSprXX_Hawkmouth_WaitBeforeOpeningMouthTimer,
                              Ram::Level_DisableScrollingFlag, uint32_t{0x0425}, Ram::Player_XSpeed,
                              Ram::Player_HurtTimer, Ram::Player_CarryingSomethingFlag,
                              Ram::Player_PickupAnimationTimer, Ram::Level_ShakingLayer1DispYLo,
                              Ram::Level_UnusedRAM7E04FE, Ram::Player_PowerJumpCharge, Ram::Player_HoverTimer,
                              Ram::Player_InQuicksandDepth, Ram::Level_DisableReadFromSpriteListTableFlag}) {
            W8(addr, a);
        }
        for (y = 0x1B; !Neg(y); --y) W8(0x1F00 + y, R8(kDATA_11AB47 + y)); // CODE_129B43
        y = R8(Ram::Player_CharacterGFXSet);
        W8(0x1F00, R8(kDATA_119780 + y));
        W8(0x1F07, R8(kDATA_119788 + y));
        W8(0x1F0E, R8(kDATA_119784 + y));
        a = R8(kDATA_11978C + y);
        W8(0x1F15, a);
        a = 0xB6;
        W8(0x0585, a); // the random number seed
        a = static_cast<uint8_t>(R8(Ram::Player_EntranceTypeToUse) | R8(Ram::Level_CurrentLevel));
        if (a == 0) {
            a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_FallIntoSubcon); // 1-1's first entrance
            W8(Ram::Global_SoundCh1, a);
        }
        // CODE_129B78: a sprite carried through the transition.
        a = R8(Ram::NorSpr_SpriteToCarryThroughScreenTransition);
        if (a != 0) CODE_129B80();
        CODE_129C06();
    }

    // CODE_129B80: into slot 5 -- a rocket (placed and launched), or held
    // by the player; a key brings Phanto along into slot 4.
    void CODE_129B80() {
        const uint8_t id = a; // PHA
        for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot); !Neg(x); --x) {
            a = 0x00;
            W8(Ram::NorSpr_IsBeingCarriedFlag + x, a);
        }
        a = id; // PLA
        x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03);
        W8(Ram::NorSpr_CurrentSlotID, x);
        if (Cmp(a, Def::SpriteID_NorSpr3F_Mushroom) == 0) return;
        W8(Ram::NorSpr_SpriteID + x, a);
        y = 0x01;
        W8(0x56, y); // slot 5's status: Normal
        y = 0xFF;
        W8(0x0446, y); // slot 5's sprite-list index: none
        if (Cmp(a, Def::SpriteID_NorSpr38_RocketShip) == 0) {
            W8(Ram::NorSpr38_RocketShip_CanLaunchFlag + x, a);
            W8(Ram::NorSpr_XSpeedOffset - 0x05 + x, a);
            W8(Ram::NorSpr38_RocketShip_CanEjectCharacter + x, a);
            a = 0x00;
            W8(Ram::NorSpr_XPosHi + x, a);
            W8(Ram::NorSpr_YPosHi + x, a);
            CODE_1299A4(); // CODE_129F81: the same instructions
            a = 0xF0;
            W8(Ram::NorSpr_YSpeed + x, a);
            Asl();
            W8(Ram::NorSpr_YPosLo + x, a);
            a = 0x78;
            W8(Ram::NorSpr_XPosLo + x, a);
            return;
        }
        // CODE_129BC0
        const uint8_t pushed = a; // PHA
        W8(Ram::Player_CarriedSpriteIndex, x);
        CODE_129F9D();
        a = 0x01;
        W8(Ram::NorSpr_IsBeingCarriedFlag + x, a);
        W8(Ram::Player_CarryingSomethingFlag, a);
        ProcessCarriedSprite();
        a = pushed; // PLA
        if (Cmp(a, Def::SpriteID_NorSpr3D_Key) != 0) return;
        Inc(Ram::NorSpr_DontClingToBirdoFlag + x);
        --x;
        W8(Ram::NorSpr_CurrentSlotID, x);
        a = static_cast<uint8_t>(Def::NorSprStatus01_Normal);
        W8(Ram::NorSpr_CurrentStatus + x, a);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr17_Phanto);
        W8(Ram::NorSpr_SpriteID + x, a);
        CODE_129F9D();
        // USA (the `(!ROM_SMAS_U|!ROM_SMAS_J1) != $00` arm): no |X speed|.
        a = 0x00;
        W8(Ram::NorSpr17_Phanto_ActivationCountdown, a);
        W8(Ram::NorSpr_YPosLo + x, R8(Ram::Global_CameraYPosLo));
        W8(Ram::NorSpr_YPosHi + x, R8(Ram::Global_CameraYPosHi));
        W8(Ram::NorSpr_XPosLo + x, R8(Ram::Global_CameraXPosLo));
        a = R8(Ram::Global_CameraXPosHi);
        W8(Ram::NorSpr_XPosHi + x, a);
        CODE_1299D5(); // CODE_12A0A3: the same instructions
    }

    // CODE_129C06: point the sprite list at its buffer and spawn what is
    // around the camera -- two passes per 16-pixel row/column ($14 rows up
    // a vertical level from 3 above the camera, $17 columns along).
    void CODE_129C06() {
        W8(Ram::Level_SpriteListDataLo, 0x00);
        a = static_cast<uint8_t>(Ram::Level_SpriteListData >> 8);
        W8(Ram::Level_SpriteListDataHi, a);
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a == 0) {
            a = 0x14;
            W8(0x09, a);
            a = R8(Ram::Global_CameraYPosLo);
            Sbc(0x30); // no SEC: the caller's carry
            a &= 0xF0;
            W8(0x05, a);
            a = R8(Ram::Global_CameraYPosHi);
            Sbc(0x00);
            W8(0x06, a);
            do {
                // CODE_129C22
                a = R8(0x06);
                if (Cmp(a, 0x0B), !c) {
                    CODE_129E2D();
                    CODE_129E2D();
                }
                CODE_129C36(); // CODE_129C2E
            } while (!Neg(Dec(0x09)));
            return;
        }
        // CODE_129C42
        a = R8(Ram::Global_CameraXPosLo);
        c = true;
        Sbc(0x30);
        a &= 0xF0;
        W8(0x05, a);
        a = R8(Ram::Global_CameraXPosHi);
        Sbc(0x00);
        W8(0x06, a);
        a = 0x17;
        W8(0x09, a);
        do {
            // CODE_129C57
            a = R8(0x06);
            if (Cmp(a, 0x0B), !c) {
                CODE_129D99();
                CODE_129D99();
            }
            CODE_129C36(); // CODE_129C63
        } while (!Neg(Dec(0x09)));
    }

    // CODE_129C36: the next 16 pixels ($05, $06).
    void CODE_129C36() {
        a = R8(0x05);
        c = false;
        Adc(0x10);
        W8(0x05, a);
        if (c) Inc(0x06);
    }

    // =====================================================================
    // CODE_129C6B: the per-frame engine (lines 10304-10480)
    // =====================================================================

    void CODE_129C6B() {
        CODE_129D71();
        a = R8(Ram::NorSpr_StopWatchTimer);
        if (a != 0) {
            // The stopwatch ticks every 32 frames and runs down every other.
            a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x1F);
            if (a == 0) {
                y = R8(0x079C);
                if (y == 0) {
                    y = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_StopwatchTick);
                    W8(Ram::Global_SoundCh1, y);
                }
            }
            // CODE_129C83
            Lsr();
            if (c) Dec(Ram::NorSpr_StopWatchTimer);
        }
        // CODE_129C89: the camera's right edge.
        a = R8(Ram::Global_CameraXPosLo);
        c = false;
        Adc(0xFF);
        W8(0x04C2, a);
        a = R8(Ram::Global_CameraXPosHi);
        Adc(0x00);
        W8(0x04C0, a);
        for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot);;) {
            // CODE_129C9C
            W8(Ram::NorSpr_CurrentSlotID, x);
            a = x;
            c = false;
            Adc(R8(0x0400));
            Asl();
            y = a;
            // REP #$20: the slot's OAM entries (rotated by $0400); a carried
            // sprite draws at $70 while the door animation is early. (The
            // rocket test compares A, not Y: it never matches.)
            uint16_t oam = R16(kDATA_11CC23 + y);
            y = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
            if (y != 0) {
                y = R8(Ram::Level_OrangeDoorAnimationFrameCounter);
                if (Cmp(y, 0x19), !c) {
                    oam = 0x0070;
                    y = R8(Ram::NorSpr_SpriteID + x);
                    c = oam >= Def::SpriteID_NorSpr38_RocketShip;
                }
            }
            // CODE_129CC2
            W16(Ram::Level_OAMBufferIndexLo, oam);
            a = static_cast<uint8_t>(oam);
            b = static_cast<uint8_t>(oam >> 8);
            // The timers (an enemy frozen by the stopwatch keeps two).
            bool frozen = false;
            a = R8(Ram::NorSpr_CurrentStatus + x);
            if (Cmp(a, Def::NorSprStatus02_Dead), !c) {
                a = R8(Ram::NorSpr_SpriteID + x);
                if (Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie), !c) {
                    a = R8(Ram::NorSpr_StopWatchTimer);
                    frozen = a != 0;
                }
            }
            if (!frozen) {
                // CODE_129CD8
                a = R8(Ram::NorSpr_DecrementingTable7E0086 + x);
                if (a != 0) Dec(Ram::NorSpr_DecrementingTable7E0086 + x);
                a = R8(Ram::NorSpr_DecrementingTable7E0453 + x); // CODE_129CDE
                if (a != 0) Dec(Ram::NorSpr_DecrementingTable7E0453 + x);
            }
            // CODE_129CE6
            a = R8(Ram::NorSpr_FlashingTimer + x);
            if (a != 0) Dec(Ram::NorSpr_FlashingTimer + x);
            // CODE_129CEE
            a = R8(Ram::NorSpr_DecrementingTable7E0438 + x);
            if (a != 0) {
                a = R8(Ram::Global_FrameCounter);
                Lsr();
                if (c) Dec(Ram::NorSpr_DecrementingTable7E0438 + x);
            }
            // CODE_129CFB
            CODE_129D28();
            CODE_12BB66();
            CODE_129D57();
            x = R8(Ram::NorSpr_CurrentSlotID);
            if (Neg(--x)) break;
        }
        // The generator.
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (a != 0) return;
        a = R8(Ram::GenSpr_SpriteID);
        if (a == 0) return;
        c = true;
        Sbc(static_cast<uint8_t>(Def::SpriteID_NorSpr47_AlbatossGenerator));
        const uint32_t routine = ExecutePtr(kDATA_129D1A, a);
        if (routine == kGenSpr49_TurnOffGenerators) {
            a = 0x00;
            W8(Ram::GenSpr_SpriteID, a);
            return;
        }
        Untranslated(routine);
    }

    // CODE_129D28: the random number generator -- two bytes a slot at
    // $0587/$0588, from a multiply-by-5-plus-1 generator in $0585 and a
    // feedback shift register in $0586.
    void CODE_129D28() {
        y = 0x00;
        CODE_129D2E();
        ++y;
        CODE_129D2E();
    }
    void CODE_129D2E() {
        a = R8(0x0585);
        Asl();
        Asl();
        c = true;
        Adc(R8(0x0585));
        W8(0x0585, a);
        AslM(0x0586);
        a = 0x20;
        const bool bit5 = (R8(0x0586) & a) != 0; // BIT
        // BCC / BEQ / BNE: INC when the shifted-out bit equals bit 5.
        if (c == bit5) Inc(0x0586);
        a = static_cast<uint8_t>(R8(0x0586) ^ R8(0x0585)); // CODE_129D4D
        W8(0x0587 + y, a);
    }

    // CODE_129D57: the slot's status routine (DATA_129D5D).
    void CODE_129D57() {
        a = R8(Ram::NorSpr_CurrentStatus + x);
        const uint32_t routine = ExecutePtr(kDATA_129D5D, a);
        if (routine == kStatus00_EmptySlot) return;
        Untranslated(routine);
    }

    // CODE_12BB66 ($12BB60): the slot's position on the screen ($042C Y,
    // $0429/$021F X) -- a sprite carried by a standing Mario, Toad or Peach
    // (not Luigi) a pixel higher. USA arm: 8-bit Y.
    void CODE_12BB66() {
        a = R8(Ram::NorSpr_YPosLo + x);
        c = false;
        Sbc(R8(Ram::Global_CameraYPosLo));
        y = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if (y != 0) {
            y = R8(Ram::Player_BasePose);
            if (y == 0) {
                y = static_cast<uint8_t>(R8(Ram::Player_CharacterGFXSet) - 1);
                if (y != 0) {
                    c = true; // SEC (both build arms)
                    Sbc(0x01);
                }
            }
        }
        W8(Ram::Level_SpriteTileYDispLo, a); // CODE_12BB7B
        W8(0x0E, R8(Ram::Global_CameraXPosLo));
        W8(0x0F, R8(Ram::Global_CameraXPosHi));
        const uint16_t spriteX = static_cast<uint16_t>((R8(Ram::NorSpr_XPosHi + x) << 8) | R8(Ram::NorSpr_XPosLo + x));
        const unsigned diff = static_cast<unsigned>(spriteX) - R16(0x0E);
        c = spriteX >= R16(0x0E);
        W8(Ram::Level_SpriteTileXDispLo, static_cast<uint8_t>(diff));
        a = static_cast<uint8_t>(diff >> 8);
        b = static_cast<uint8_t>(diff);
        W8(Ram::Level_SpriteTileXDispHi, a);
        W8(0x0248, 0x00);
        W8(0x0249, 0x00);
    }

    // =====================================================================
    // The sprite list (lines 10486-10800)
    // =====================================================================

    // CODE_129D71: spawn from the sprite list at the edge the camera moves
    // toward (DATA_129D7C: vertical, horizontal), unless reading is off.
    void CODE_129D71() {
        a = R8(Ram::Level_DisableReadFromSpriteListTableFlag);
        if (a != 0) return;
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        const uint32_t routine = ExecutePtr(kDATA_129D7C, a);
        if (routine == kCODE_129E09) {
            CODE_129E09();
        } else if (routine == kCODE_129D80) {
            CODE_129D80();
        } else {
            Untranslated(routine);
        }
    }

    // `LDA ($CC),y` -- the sprite list, DB = $11 (below $2000: WRAM).
    uint8_t List(uint8_t index) const {
        return R8((0x110000u | R16(Ram::Level_SpriteListDataLo)) + index);
    }
    void SetList(uint8_t index, uint8_t v) { W8((0x110000u | R16(Ram::Level_SpriteListDataLo)) + index, v); }

    // CODE_129D80: a horizontal level -- the column just past the edge
    // moved toward ($6E: 1 right, 2 left).
    void CODE_129D80() {
        y = R8(0x6E);
        a = R8(Ram::Global_CameraXPosLo);
        c = false;
        Adc(R8(kDATA_119790 - 1 + y));
        a &= 0xF0;
        W8(0x05, a);
        a = R8(Ram::Global_CameraXPosHi);
        Adc(R8(kDATA_119792 - 1 + y));
        W8(0x06, a);
        if (Cmp(a, 0x0A), c) return;
        CODE_129D99();
    }

    // CODE_129D99: spawn the sprites of screen $06 whose column is $05
    // (not in subspace). The list is per screen: a length byte, then
    // (ID, position) pairs; a spawned entry's bit 7 is set.
    void CODE_129D99() {
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (Cmp(a, 0x02) == 0) return;
        FindScreen();
        // CODE_129DB4
        y = R8(0x00);
        a = List(y);
        W8(0x01, a);
        x = 0xFF;
        --y;
        for (;;) {
            // CODE_129DBD
            y = static_cast<uint8_t>(y + 2);
            x = static_cast<uint8_t>(x + 2);
            if (Cmp(x, R8(0x01)), c) {
                x = R8(Ram::NorSpr_CurrentSlotID);
                return;
            }
            // CODE_129DC8
            a = List(y);
            if (Neg(a)) continue;
            ++y;
            a = List(y);
            --y;
            a &= 0xF0;
            if (Cmp(a, R8(0x05)) != 0) continue;
            if (Generator()) return;
            // CODE_129DE4
            if (!FreeSlot()) return;
            // CODE_129DEE
            W8(Ram::NorSpr_CurrentSlotID, x);
            W8(Ram::NorSpr_XPosLo + x, R8(0x05));
            W8(Ram::NorSpr_XPosHi + x, R8(0x06));
            ++y;
            a = List(y);
            --y;
            Asl(); Asl(); Asl(); Asl();
            W8(Ram::NorSpr_YPosLo + x, a);
            a = 0x00;
            W8(Ram::NorSpr_YPosHi + x, a);
            CODE_129E93();
            return;
        }
    }

    // CODE_129E09: a vertical level -- the row past the edge moved toward
    // ($D8's direction, or alternating each frame while still).
    void CODE_129E09() {
        a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x01);
        y = static_cast<uint8_t>(a + 1);
        a = R8(0xD8);
        if (a != 0) {
            a = static_cast<uint8_t>((a & 0x03) ^ 0x03);
            y = a;
        }
        // CODE_129E18
        a = R8(Ram::Global_CameraYPosLo);
        c = false;
        Adc(R8(kDATA_119790 - 1 + y));
        a &= 0xF0;
        W8(0x05, a);
        a = R8(Ram::Global_CameraYPosHi);
        Adc(R8(kDATA_119792 - 1 + y));
        W8(0x06, a);
        if (Cmp(a, 0x0A), c) return;
        CODE_129E2D();
    }

    // CODE_129E2D: CODE_129D99 for a vertical level -- screen $06, row $05.
    void CODE_129E2D() {
        FindScreen();
        // CODE_129E41
        y = R8(0x00);
        a = List(y);
        W8(0x01, a);
        x = 0xFF;
        --y;
        for (;;) {
            // CODE_129E4A
            y = static_cast<uint8_t>(y + 2);
            x = static_cast<uint8_t>(x + 2);
            if (Cmp(x, R8(0x01)), c) {
                x = R8(Ram::NorSpr_CurrentSlotID);
                return;
            }
            // CODE_129E55
            a = List(y);
            if (Neg(a)) continue;
            ++y;
            a = List(y);
            --y;
            Asl(); Asl(); Asl(); Asl();
            if (Cmp(a, R8(0x05)) != 0) continue;
            if (Generator()) return;
            // CODE_129E73
            if (!FreeSlot()) return;
            // CODE_129E7D
            W8(Ram::NorSpr_CurrentSlotID, x);
            W8(Ram::NorSpr_YPosLo + x, R8(0x05));
            W8(Ram::NorSpr_YPosHi + x, R8(0x06));
            ++y;
            a = List(y);
            --y;
            a &= 0xF0;
            W8(Ram::NorSpr_XPosLo + x, a);
            a = 0x00;
            W8(Ram::NorSpr_XPosHi + x, a);
            CODE_129E93();
            return;
        }
    }

    // CODE_129DA4 / CODE_129E31: $00 = the offset of screen $06's list
    // (each screen's first byte is its length).
    void FindScreen() {
        x = 0x00;
        W8(0x00, x);
        while (Cmp(x, R8(0x06)) != 0) {
            a = R8(0x00);
            y = a;
            c = false;
            Adc(List(y));
            W8(0x00, a);
            ++x;
        }
    }

    // An entry $47-$5B is a generator: it takes over GenSpr_SpriteID.
    bool Generator() {
        a = List(y);
        if (Cmp(a, 0x5C), c) return false;
        if (Cmp(a, Def::SpriteID_NorSpr47_AlbatossGenerator), !c) return false;
        W8(Ram::GenSpr_SpriteID, a);
        return true;
    }

    // CODE_129DE4 / CODE_129E73: the first empty slot from 4 down (slots
    // 5-8 are left for thrown and spawned things).
    bool FreeSlot() {
        for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x04); !Neg(x); --x) {
            a = R8(Ram::NorSpr_CurrentStatus + x);
            if (a == 0) return true;
        }
        return false;
    }

    // CODE_129E93: finish the spawn -- on a horizontal level an enemy too
    // close to the player waits; mark the entry spawned; IDs from $DC on
    // are bosses; no Birdo while a Hawkmouth is open; a second Phanto or
    // Mouser replaces the first; then the sprite's init routine
    // (DATA_129EF2).
    void CODE_129E93() {
        W8(Ram::NorSpr_IsABossFlag + x, a);
        W8(0x0C, y);
        a = static_cast<uint8_t>(List(y) & 0x3F);
        if ((Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie), !c) && R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
            CheckPlayerPositionRelativeToSprite();
            a = R8(0x0F);
            Adc(0x18);
            if (Cmp(a, 0x30), !c) return; // CODE_129E54
        }
        // CODE_129EAF
        y = R8(0x0C);
        a = static_cast<uint8_t>(List(y) | 0x80);
        SetList(y, a);
        Cmp(a, 0xDC);
        a &= 0x7F;
        if (c) {
            a &= 0x3F;
            W8(Ram::NorSpr_IsABossFlag + x, a);
        }
        // CODE_129EC2
        if (Cmp(a, Def::SpriteID_NorSpr1C_Birdo) == 0) {
            x = R8(Ram::NorSprXX_Hawkmouth_OpenMouthSize);
            if (x != 0) {
                x = R8(Ram::NorSpr_CurrentSlotID);
                return;
            }
        }
        // CODE_129ECE
        if (Cmp(a, Def::SpriteID_NorSpr17_Phanto) == 0 || Cmp(a, Def::SpriteID_NorSpr1D_Mouser) == 0) {
            for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03); !Neg(x); --x) { // CODE_129ED8
                if (Cmp(a, R8(Ram::NorSpr_SpriteID + x)) == 0) {
                    W8(Ram::NorSpr_CurrentStatus + x, 0x00); // CODE_129EE1
                    break;
                }
            }
        }
        // CODE_129EE3
        x = R8(Ram::NorSpr_CurrentSlotID);
        W8(Ram::NorSpr_SpriteID + x, a);
        a = y;
        W8(Ram::NorSpr_SpriteListIndex + x, a);
        Inc(Ram::NorSpr_CurrentStatus + x);
        a = R8(Ram::NorSpr_SpriteID + x);
        const uint32_t routine = ExecutePtr(kDATA_129EF2, a);
        if (routine == kDefaultInit_CODE_129F9D) {
            CODE_129F9D();
            return;
        }
        Untranslated(routine);
    }

    // =====================================================================
    // The default init and its helpers (lines 10873-10911)
    // =====================================================================

    // CODE_129F9D ($129F96): most sprites' init -- clear the slot's state,
    // load its property bytes, face and walk toward the player
    // (DATA_1197B0; double speed with property $046E bit 6).
    void CODE_129F9D() {
        W8(Ram::NorSpr_DecrementingTable7E0086 + x, 0x00);
        W8(Ram::NorSpr_Table7E0079 + x, 0x00); // CODE_129F9F
        a = 0x00;
        for (uint32_t base : {Ram::NorSpr_Table7E00B1, Ram::NorSpr_HasBeenTossedTimer, Ram::NorSpr_IsBeingCarriedFlag,
                              Ram::NorSpr_Table7E009F, Ram::NorSpr_Table7E044A, uint32_t{0x5B},
                              Ram::NorSpr_DecrementingTable7E0438, Ram::NorSpr_DecrementingTable7E0453,
                              Ram::NorSpr_XSpeedOffset, Ram::NorSpr_YSpeedOffset, Ram::NorSpr_FlashingTimer,
                              Ram::NorSpr_Table7E0477, Ram::NorSpr_Table7E0480, Ram::NorSpr_Table7E0465,
                              Ram::NorSpr_Table7E0702, Ram::NorSpr_Table7E0D00, Ram::NorSpr_YSpeed}) {
            W8(base + x, a);
        }
        CODE_1299A4(); // CODE_129FD1 -> CODE_129F81: the same instructions
        CheckPlayerPositionRelativeToSprite(); // CODE_129FD4
        // CODE_129FD7
        ++y;
        a = y;
        W8(Ram::NorSpr_FacingDirection + x, a);
        a = R8(kDATA_1197B0 + y);
        W8(Ram::NorSpr_XSpeed + x, a);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E + x) & 0x40);
        if (a != 0) AslM(Ram::NorSpr_XSpeed + x);
    }

    // SMB2U_CheckPlayerPositionRelativeToSprite ($12C1DA): $0F = the
    // player's X minus slot X's (no SEC: the caller's carry); Y = 1 if the
    // player is to the left.
    void CheckPlayerPositionRelativeToSprite() {
        a = R8(Ram::Player_XPosLo);
        Sbc(R8(Ram::NorSpr_XPosLo + x));
        W8(0x0F, a);
        a = R8(Ram::Player_XPosHi);
        y = 0x00;
        Sbc(R8(Ram::NorSpr_XPosHi + x));
        if (!c) ++y;
    }

    // SMB2U_ProcessCarriedSprite_Main ($12B692): M3 Unit 4b.
    void ProcessCarriedSprite() { Untranslated(0x12B692); }

    // =====================================================================
    // SMB2U_BufferSpriteListData ($14E3DE; line 43745)
    // =====================================================================

    // The sublevel's sprite list (or the vase interior's, entry 4) into
    // RAM at $1B00, 256 bytes.
    void SMB2U_BufferSpriteListData() {
        x = R8(Ram::Level_CurrentLevel);
        W8(0x00, R8(kLevelSpriteData_Ptrs_Lo1 + x));
        W8(0x01, R8(kLevelSpriteData_Ptrs_Hi1 + x));
        W8(0x02, kLevelSpriteDataBank);
        W8(0x03, R8(kLevelSpriteData_Ptrs_Lo2 + x));
        W8(0x04, R8(kLevelSpriteData_Ptrs_Hi2 + x));
        a = kLevelSpriteDataBank;
        W8(0x05, a);
        y = 0x04;
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (Cmp(a, 0x01) != 0) y = R8(Ram::Level_CurrentSublevelOfLevel);
        // CODE_14E40D
        a = LdaLong(0x00);
        W8(0x01, a);
        a = LdaLong(0x03);
        W8(0x00, a);
        // REP #$20: 128 words.
        const uint32_t src = Long(0x00);
        uint16_t v = 0;
        for (unsigned i = 0; i < 0x100; i += 2) {
            v = R16(src + i);
            W16(Ram::Level_SpriteListData + i, v);
        }
        y = 0x00;
        a = static_cast<uint8_t>(v);
        b = static_cast<uint8_t>(v >> 8);
    }
};

} // namespace

void Game::Sprites_CODE_129B00() {
    SpriteEngine engine(bus_, &cpu_);
    engine.Frame();
    for (uint32_t routine : engine.stubs) {
        char name[64];
        std::snprintf(name, sizeof name, "sprite routine $%06X", routine);
        Stub(name, "M3 Unit 4b/5");
    }
}

void Game::BufferSpriteListData() {
    SpriteEngine(bus_, &cpu_).BufferSpriteList();
}

} // namespace Games::SMB2U
