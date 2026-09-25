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
constexpr uint32_t kStatus01_Normal = 0x12A84C;
constexpr uint32_t kDATA_12A943 = 0x12A93D; // the sprites' status-1 routines, $47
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
constexpr uint32_t kDATA_1197E0 = 0x1197E0, kDATA_1197E4 = 0x1197E4; // CODE_12A700's edges
constexpr uint32_t kDATA_11986F = 0x11986F, kDATA_11993B = 0x11993B, kDATA_119992 = 0x119992; // the tile sets
constexpr uint32_t kDATA_15EBA5 = 0x15EBA5, kDATA_15EBEC = 0x15EBEC; // palette/size, Y offset by ID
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
        if (routine == kStatus01_Normal) {
            NorSprStatus01_Normal();
            return;
        }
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

    // =====================================================================
    // Status 1, the normal sprite (lines 12014-12400)
    // =====================================================================

    // SMB2U_NorSprStatus01_Normal ($12A84C): the offscreen check, then --
    // unless the player is hurt, the camera is moving a row, or the
    // stopwatch (or the $0438 stun) freezes it -- the thrown/carried
    // handling, collisions and the draw; otherwise the sprite's own
    // status-1 routine (DATA_12A943), then collisions.
    void NorSprStatus01_Normal() {
        W8(0x04A4 + x, 0x01);
        y = R8(Ram::NorSpr_HasBeenTossedTimer + x);
        --y;
        if (Cmp(y, 0x1F), !c) Inc(Ram::NorSpr_HasBeenTossedTimer + x);
        // CODE_12A862
        SubOffScreen();
        a = R8(Ram::Player_CurrentState);
        if (Cmp(a, Def::PlayerState08_HasBeenHurt) == 0) goto CODE_12A887;
        a = static_cast<uint8_t>(R8(0xD8) & 0x04);
        if (a != 0) goto CODE_12A8B6;
        a = R8(Ram::NorSpr_StopWatchTimer);
        if (a != 0) {
            a = R8(Ram::NorSpr_SpriteID + x);
            if (Cmp(a, Def::SpriteID_NorSpr1A_Pokey) == 0) goto CODE_12A8C6;
            if (Cmp(a, Def::SpriteID_NorSpr08_Ostro) == 0) goto CODE_12A8C6;
            goto CODE_12A887;
        }
        // CODE_12A882
        a = R8(Ram::NorSpr_DecrementingTable7E0438 + x);
        if (a == 0) goto CODE_12A8C6;
    CODE_12A887:
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr2B_MiniFryGuy) == 0) goto CODE_12A8C6;
        if (Cmp(a, Def::SpriteID_NorSpr00_RecoveryHeart) == 0) goto CODE_12A8C6;
        if (Cmp(a, Def::SpriteID_NorSpr41_MagicCarpet) != 0) {
            if (Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie), c) goto CODE_12A8C6;
        }
        // CODE_12A899
        if (CODE_12BB1C()) return; // killed: its PLA/PLA returns from here
        a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
        if (a != 0) {
            a = R8(Ram::Player_CurrentState);
            if (Cmp(a, Def::PlayerState08_HasBeenHurt) != 0) CODE_12A0B1();
        }
        // CODE_12A8AA
        a = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if (a != 0) {
            Dec(0x9F + x);
            ProcessCarriedSprite(); // JMP
            return;
        }
        CheckForSpriteToSpriteCollision(); // CODE_12A8B3
    CODE_12A8B6:
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr18_VaseDwellingCobrat) == 0) {
            a = static_cast<uint8_t>(R8(0x5B + x) & 0x08);
            if (a != 0) return;
        }
        GenericSpriteGraphicsRt(); // CODE_12A8C3: JMP
        return;

    CODE_12A8C6:
        // The sprite's own behaviour: its facing from its X speed first.
        y = 0x01;
        a = R8(Ram::NorSpr_XSpeed + x);
        if (a != 0) {
            if (Neg(a)) ++y;
            a = y; // CODE_12A8CF
            W8(Ram::NorSpr_FacingDirection + x, a);
        }
        // CODE_12A8D2: a carried sprite that can be ridden stands in
        // front of the player (property $0065 bit 5).
        y = R8(Ram::NorSpr_SpriteID + x);
        a = static_cast<uint8_t>(R8(kDATA_11CC45 + y) & 0x20);
        if (a == 0) {
            a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0xDF);
            W8(Ram::NorSpr_PropertyBits0065 + x, a);
            a = 0x06;
            W8(0x0712, a);
            a = R8(0x06C2);
            if (a != 0) {
                a = 0x04;
                W8(0x0712, a);
            }
            // CODE_12A8F0
            a = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
            if ((Cmp(a, R8(0x0712)), c)) {
                a = R8(Ram::NorSpr_Table7E0D00 + x);
                if (a == 0) {
                    bool front = false;
                    a = R8(Ram::NorSpr_SpriteID + x);
                    if (Cmp(a, Def::SpriteID_NorSpr09_BobOmb) == 0) {
                        a = static_cast<uint8_t>(R8(0x5B + x) & 0x04);
                        front = a != 0;
                    }
                    if (!front) {
                        a = R8(kDATA_11CC45 + y); // CODE_12A908
                        front = Neg(a);
                    }
                    if (front) {
                        a = R8(Ram::Player_VaseWarpType); // CODE_12A90D
                        if (a == 0) {
                            a = static_cast<uint8_t>((R8(Ram::NorSpr_PropertyBits0065 + x) | 0x20) & 0xEF);
                            W8(Ram::NorSpr_PropertyBits0065 + x, a);
                        }
                    }
                }
            }
        }
        // CODE_12A91A
        CODE_12A93D();
        if (R8(Ram::Level_IsHorizontalLevelFlag) == 0) {
            a = R8(Ram::NorSpr_SpriteID + x);
            if (Cmp(a, Def::SpriteID_NorSpr0F_YellowBeezo) == 0) {
                a = R8(Ram::Level_SpriteTileXDispLo);
                if (Cmp(a, 0xF4), c) return; // CODE_12A939
            }
        }
        // CODE_12A92E
        a = R8(Ram::NorSpr_YPosHi + x);
        if (!Neg(a)) {
            a = R8(Ram::Level_SpriteTileYDispLo);
            if (Cmp(a, 0xE8), c) return;
        }
        CheckForSpriteToSpriteCollision(); // CODE_12A93A: JMP
    }

    // CODE_12A93D: the sprite's own status-1 routine (DATA_12A943).
    void CODE_12A93D() {
        a = R8(Ram::NorSpr_SpriteID + x);
        const uint32_t routine = ExecutePtr(kDATA_12A943, a);
        Untranslated(routine);
    }

    // CODE_12A700: which of the sprite's edges (two, or four for the wide
    // ones) are off the camera's screen horizontally ($04C3 bits,
    // DATA_1197E0 by the edge's offset DATA_1197E4).
    void CODE_12A700() {
        a = 0x00;
        W8(Ram::Level_XOffscreenSpriteFlags, a);
        a = R8(Ram::NorSpr_PropertyBits0065 + x);
        y = 0x01;
        a &= 0x04;
        bool wide = a != 0;
        if (!wide) {
            a = R8(Ram::NorSpr_SpriteID + x);
            wide = Cmp(a, Def::SpriteID_NorSpr1A_Pokey) == 0 || Cmp(a, Def::SpriteID_NorSpr08_Ostro) == 0 ||
                   Cmp(a, Def::SpriteID_NorSpr2D_HawkmouthBoss) == 0 || Cmp(a, Def::SpriteID_NorSpr21_Clawgrip) == 0;
            if (!wide) {
                a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E + x) & 0x20);
                wide = a != 0;
            }
        }
        if (wide) y = 0x03; // CODE_12A725
        do {
            // CODE_12A727
            a = R8(Ram::NorSpr_XPosLo + x);
            c = false;
            Adc(R8(kDATA_1197E4 + y));
            W8(0x0E, a);
            a = R8(Ram::NorSpr_XPosHi + x);
            Adc(0x00);
            W8(0x0F, a);
            a = R8(0x0E);
            Cmp(a, R8(Ram::Global_CameraXPosLo));
            a = R8(0x0F);
            Sbc(R8(Ram::Global_CameraXPosHi));
            if (a != 0) {
                a = static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) | R8(kDATA_1197E0 + y));
                W8(Ram::Level_XOffscreenSpriteFlags, a);
            }
            --y; // CODE_12A748
        } while (!Neg(y));
    }

    // SMB2U_SubOffScreen ($12A74C), the USA arm: the vertical offscreen
    // flag (checking a height by sprite: $30 Wart, $1E the rocket and
    // Pidgit, $22 the big ones, $10 the rest), then -- every other frame
    // for each slot, not for Phanto, the magic carpet or the Hawkmouths --
    // erase the sprite once it is $30 past the camera's edges (unless it is
    // carried or property $046E bit 3 keeps it alive horizontally).
    void SubOffScreen() {
        CODE_12A700();
        a = 0x30;
        y = R8(Ram::NorSpr_SpriteID + x);
        bool found = Cmp(y, Def::SpriteID_NorSpr2C_Wart) == 0;
        if (!found) {
            a = 0x1E;
            // The USA arm's CPY.w: the magic carpet's ID as an address --
            // Y is compared with RAM $0041 (a retail glitch).
            found = Cmp(y, Def::SpriteID_NorSpr38_RocketShip) == 0 || Cmp(y, Def::SpriteID_NorSpr12_Pidgit) == 0 ||
                    Cmp(y, R8(0x0041)) == 0;
        }
        if (!found) {
            a = 0x22;
            for (uint32_t id : {Def::SpriteID_NorSpr1F_Tryclyde, Def::SpriteID_NorSpr18_VaseDwellingCobrat,
                                Def::SpriteID_NorSpr19_GroundDwellingCobrat, Def::SpriteID_NorSpr1C_Birdo,
                                Def::SpriteID_NorSpr1D_Mouser, Def::SpriteID_NorSpr21_Clawgrip,
                                Def::SpriteID_NorSpr08_Ostro, Def::SpriteID_NorSpr26_Autobomb,
                                Def::SpriteID_NorSpr2D_HawkmouthBoss, Def::SpriteID_NorSpr35_KoopaShell}) {
                if (Cmp(y, static_cast<uint8_t>(id)) == 0) {
                    found = true;
                    break;
                }
            }
            if (!found) a = 0x10;
        }
        // CODE_12A791 (the carry is the last CPY's)
        Adc(R8(Ram::NorSpr_YPosLo + x));
        W8(0x00, a);
        a = R8(Ram::NorSpr_YPosHi + x);
        Adc(0x00);
        W8(0x01, a);
        a = R8(0x00);
        Cmp(a, R8(Ram::Global_CameraYPosLo));
        a = R8(0x01);
        Sbc(R8(Ram::Global_CameraYPosHi));
        W8(Ram::Level_YOffscreenSpriteFlag, a);
        if (Cmp(y, Def::SpriteID_NorSpr17_Phanto) == 0 || Cmp(y, Def::SpriteID_NorSpr41_MagicCarpet) == 0 ||
            Cmp(y, Def::SpriteID_NorSpr43_LeftFacingHawkmouth) == 0 ||
            Cmp(y, Def::SpriteID_NorSpr2D_HawkmouthBoss) == 0) {
            return;
        }
        a = static_cast<uint8_t>(x & 0x01);
        W8(0x00, a);
        a = static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x01) ^ R8(0x00));
        if (a != 0) return;
        // The camera's window, $30 beyond each edge (the carries chained
        // as the cartridge chains them).
        a = R8(Ram::Global_CameraYPosLo);
        Sbc(0x30);
        W8(0x01, a);
        a = R8(Ram::Global_CameraYPosHi);
        Sbc(0x00);
        W8(0x00, a);
        Inc(0x00);
        a = R8(Ram::Global_CameraYPosLo);
        Adc(0xFF);
        {
            const bool saved = c; // PHP
            Adc(0x30);
            W8(0x03, a);
            a = R8(Ram::Global_CameraYPosHi);
            Adc(0x00);
            c = saved; // PLP
        }
        Adc(0x00);
        W8(0x02, a);
        Inc(0x02);
        a = R8(Ram::NorSpr_YPosLo + x);
        Cmp(a, R8(0x01));
        y = static_cast<uint8_t>(R8(Ram::NorSpr_YPosHi + x) + 1);
        a = y;
        Sbc(R8(0x00));
        if (Neg(a)) goto CODE_12A83D;
        a = R8(Ram::NorSpr_YPosLo + x);
        Cmp(a, R8(0x03));
        y = static_cast<uint8_t>(R8(Ram::NorSpr_YPosHi + x) + 1);
        a = y;
        Sbc(R8(0x02));
        if (!Neg(a)) goto CODE_12A83D;
        a = R8(Ram::Global_CameraXPosLo);
        Sbc(0x30);
        W8(0x01, a);
        a = R8(Ram::Global_CameraXPosHi);
        Sbc(0x00);
        W8(0x00, a);
        Inc(0x00);
        a = R8(0x04C2);
        Adc(0x30);
        W8(0x03, a);
        a = R8(0x04C0);
        Adc(0x00);
        W8(0x02, a);
        Inc(0x02);
        a = R8(Ram::NorSpr_XPosLo + x);
        Cmp(a, R8(0x01));
        y = static_cast<uint8_t>(R8(Ram::NorSpr_XPosHi + x) + 1);
        a = y;
        Sbc(R8(0x00));
        if (!Neg(a)) {
            a = R8(Ram::NorSpr_XPosLo + x);
            Cmp(a, R8(0x03));
            y = static_cast<uint8_t>(R8(Ram::NorSpr_XPosHi + x) + 1);
            a = y;
            Sbc(R8(0x02));
            if (Neg(a)) return; // on screen
        }
        // CODE_12A834
        y = R8(Ram::NorSpr_SpriteID + x);
        a = static_cast<uint8_t>(R8(kDATA_11CC8C + y) & 0x08);
        if (a != 0) return;
    CODE_12A83D:
        a = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if (a != 0) return;
        SubOffScreen_EraseSprite();
    }

    // SMB2U_SubOffScreen_EraseSprite: the slot empties; its list entry can
    // spawn again.
    void SubOffScreen_EraseSprite() {
        y = R8(Ram::NorSpr_SpriteListIndex + x);
        if (!Neg(y)) {
            a = static_cast<uint8_t>(List(y) & 0x7F);
            SetList(y, a);
        }
        // CODE_12A84C
        W8(Ram::NorSpr_CurrentStatus + x, 0x00);
        W8(Ram::NorSpr_HasBeenTossedTimer + x, 0x00);
    }

    // CODE_12BB1C: a sprite knocked out ($5B bit 4, by a POW or a hit):
    // the kill sound, a Pidgit drops its carpet, status Dead, drawn once
    // more. Returns true for its PLA/PLA (out of the status routine).
    bool CODE_12BB1C() {
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x10);
        if (a == 0) return false; // CODE_12BB65
        a = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if (a != 0) {
            a = 0x00;
            W8(Ram::Player_CarryingSomethingFlag, a);
        }
        // CODE_12BB2A
        y = R8(Ram::NorSpr_SpriteID + x);
        a = static_cast<uint8_t>(R8(kDATA_11CC8C + y) & 0x08);
        Asl();
        if (a != 0) {
            W8(Ram::Global_SoundCh1, a); // CODE_12BB40
        } else {
            a = R8(Ram::Global_SoundCh2);
            if (a == 0) {
                a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_SMB2UKillEnemy);
                W8(Ram::Global_SoundCh1, a);
            }
        }
        // CODE_12BB43
        if (Cmp(y, Def::SpriteID_NorSpr12_Pidgit) == 0) {
            a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
            if (a == 0) SpawnMagicCarpet();
        }
        // CODE_12BB4F
        a = static_cast<uint8_t>(Def::NorSprStatus02_Dead);
        W8(Ram::NorSpr_CurrentStatus + x, a);
        W8(Ram::NorSpr_IsBeingCarriedFlag + x, 0x00);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0xDF);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        const uint8_t savedX = x, savedY = y; // PHX / PHY
        GenericSpriteGraphicsRt();
        y = savedY; // PLY / PLX
        x = savedX;
        return true;
    }

    // CODE_12A0B1: move slot X by its speeds (X unless disabled), then
    // gravity: +2 a frame up to $3E.
    void CODE_12A0B1() {
        a = R8(Ram::NorSpr_DisableHorizontalMovement + x);
        if (a == 0) UpdateNormalSpritePosition_X();
        UpdateNormalSpritePosition_Y(); // CODE_12A0B9
        a = R8(Ram::NorSpr_YSpeed + x);
        if (!Neg(a) && (Cmp(a, 0x3E), c)) return; // CODE_12A0C8
        Inc(Ram::NorSpr_YSpeed + x); // CODE_12A0C4
        Inc(Ram::NorSpr_YSpeed + x);
    }

    // SMB2U_UpdateNormalSpritePosition_Y / _X ($12C1F0): slot X's position
    // plus its speed and speed offset in 1/16 pixels (X + $0A for the Y
    // axis). On a vertical level X does not carry into the page, except for
    // the Bullet and the Beezos; X ends as the current slot.
    void UpdateNormalSpritePosition_Y() {
        a = x;
        c = false;
        Adc(0x0A);
        x = a;
        UpdateNormalSpritePosition_X();
    }
    void UpdateNormalSpritePosition_X() {
        a = R8(Ram::NorSpr_XSpeed + x);
        c = false;
        Adc(R8(Ram::NorSpr_XSpeedOffset + x));
        const uint8_t speed = a; // PHA
        W8(0x01, static_cast<uint8_t>(speed << 4));
        a = static_cast<uint8_t>(speed >> 4);
        if (Cmp(a, 0x08), c) a |= 0xF0;
        W8(0x00, a); // CODE_12C20D
        y = 0x00;
        Asl();
        if (c) --y;
        W8(0x02, y); // CODE_12C215
        a = R8(Ram::NorSpr_SubXPos + x);
        c = false;
        Adc(R8(0x01));
        W8(Ram::NorSpr_SubXPos + x, a);
        a = R8(Ram::NorSpr_XPosLo + x);
        Adc(R8(0x00));
        W8(Ram::NorSpr_XPosLo + x, a);
        RolM(0x01); // keep the carry in bit 0
        Cmp(x, 0x0A); // the Y axis always carries into its page
        bool page = c;
        if (!page) {
            W8(0x04A4 + x, 0x00);
            a = R8(Ram::NorSpr_SpriteID + x);
            page = Cmp(a, Def::SpriteID_NorSpr1B_Bullet) == 0 || Cmp(a, Def::SpriteID_NorSpr0F_YellowBeezo) == 0 ||
                   Cmp(a, Def::SpriteID_NorSpr10_RedBeezo) == 0;
            if (!page) {
                y = R8(Ram::Level_IsHorizontalLevelFlag);
                page = y != 0;
            }
        }
        if (page) {
            // CODE_12C243
            LsrM(0x01);
            a = R8(Ram::NorSpr_XPosHi + x);
            Adc(R8(0x02));
            W8(Ram::NorSpr_XPosHi + x, a);
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12C24B
    }

    // =====================================================================
    // The generic sprite draw (lines 14059-14860)
    // =====================================================================

    // SMB2U_GenericSpriteGraphicsRt ($12BD29): no tiles ($FF in
    // DATA_11993B) draws nothing; twenty sprites have their own drawing
    // (M3 Unit 5 or M4 translates them; until then logged and skipped, and
    // the frame check hooks them); the rest draw through Entry2 from their
    // tile set.
    void GenericSpriteGraphicsRt() {
        y = R8(Ram::NorSpr_SpriteID + x);
        a = R8(kDATA_11993B + y);
        if (Cmp(a, 0xFF) == 0) return; // CODE_12BD54
        // The JMP targets, in the ROM's order (CODE_12BD3F-CODE_12BDA9).
        static constexpr struct {
            uint8_t id;
            uint32_t target;
        } kOwnDraw[] = {
            {0x1D, 0x12C885}, // Mouser
            {0x21, 0x12C331}, // Clawgrip
            {0x22, 0x12C4A2}, // Clawgrip's rock
            {0x2D, 0x12D8FE}, // the Hawkmouth boss
            {0x12, 0x12C68E}, // Pidgit
            {0x04, 0x12C1A1}, // Porcupo (CODE_12C1A7)
            {0x33, 0x12B147}, // the large vegetable (CODE_12B14D)
            {0x26, 0x12D50D}, // Autobomb
            {0x2A, 0x12D209}, // Fryguy
            {0x43, 0x12AD30}, // the left-facing Hawkmouth
            {0x2C, 0x12DC2A}, // Wart
            {0x28, 0x12D5D6}, // the water spout
            {0x1A, 0x12CED0}, // Pokey
            {0x00, 0x12AEDD}, // the recovery heart
            {0x08, 0x12C8FD}, // Ostro
            {0x1F, 0x12CAB7}, // Tryclyde
            {0x1C, 0x12BBA0}, // Birdo (CODE_12BBA6)
        };
        for (const auto& own : kOwnDraw) {
            if (Cmp(y, own.id) == 0) {
                Untranslated(own.target);
                return;
            }
        }
        // CODE_12BDB0: the three Albatosses (CODE_12BCEF).
        if ((Cmp(y, Def::SpriteID_NorSpr0A_AlbatossCarryingBobomb), c) &&
            (Cmp(y, Def::SpriteID_NorSpr0D_FollowingNinji), !c)) {
            Untranslated(0x12BCE9);
            return;
        }
        // CODE_12BDBB: the magic carpet (CODE_12C6E5).
        if (Cmp(y, Def::SpriteID_NorSpr41_MagicCarpet) == 0) {
            W8(0x02F8, R8(Ram::Level_OAMBufferIndexLo));
            W8(0x02F9, R8(Ram::Level_OAMBufferIndexHi));
            Untranslated(0x12C6E5);
            return;
        }
        CODE_12BDCF();
    }

    // CODE_12BDCF ($12BDC9): the rocket has its own drawing; everything
    // else goes through Entry2 with its tile set.
    void CODE_12BDCF() {
        y = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(y, Def::SpriteID_NorSpr38_RocketShip) == 0) {
            Untranslated(0x12D1A8);
            return;
        }
        a = R8(kDATA_11993B + y); // CODE_12BDD8
        GenericSpriteGraphicsRt_Entry2();
    }

    // SMB2U_GenericSpriteGraphicsRt_Entry2 ($12BDD5): A = the tile set.
    // One or two 16x16 columns (property $0065 bit 6), one or two rows
    // (bit 2), the frame from $9F bit 3 (animation) and the facing, the
    // palette/priority from DATA_15EBA5 and the flash, placed at the
    // sprite's screen position (DATA_15EBEC's Y offset); then the vertical
    // level's horizontal wrap copy.
    void GenericSpriteGraphicsRt_Entry2() {
        W8(0x0F, a);
        a = R8(Ram::Level_YOffscreenSpriteFlag);
        if (a != 0) return; // CODE_12BDCE
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E + x) & 0x10);
        W8(0x0B, a);
        y = R8(Ram::NorSpr_FacingDirection + x);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0x18);
        if (a != 0) {
            y = 0x02;
            a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
            if (Cmp(a, 0x02) == 0) {
                a = R8(Ram::NorSpr_SpriteID + x);
                if (Cmp(a, Def::SpriteID_NorSpr3D_Key) != 0) --y;
            }
        }
        W8(0x02, y); // CODE_12BE00
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0x44);
        W8(0x05, a);
        a = R8(Ram::Level_SpriteTileYDispLo);
        W8(0x00, a);
        W8(0x0700, 0x00);
        W8(0x0701, 0x00);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_DisableHorizontalMovement + x) & 0x02);
        Lsr();
        y = R8(Ram::Level_XOffscreenSpriteFlags);
        if (y != 0) a = 0x00;
        Adc(R8(Ram::Level_SpriteTileXDispLo)); // CODE_12BE1F
        W8(0x01, a);
        const uint8_t slot = x; // PHX
        x = R8(Ram::NorSpr_SpriteID + x);
        a = R8(kDATA_15EBA5 + x);
        const uint8_t attr = a; // PHA
        a = static_cast<uint8_t>((a & 0x0F) | R8(0x0249));
        if (Cmp(x, Def::SpriteID_NorSpr17_Phanto) == 0) a |= 0x10;
        W8(0x0213, a); // CODE_12BE38
        W8(0x0218, 0x00);
        a = attr;
        if (a & 0x40) {
            a = static_cast<uint8_t>((R8(0x0213) & 0xF1) | R8(0x0248));
            W8(0x0213, a);
        }
        // CODE_12BE4F: bit 7 of the attribute -> the tile-size byte's bit 1.
        a = attr;
        Asl();
        RolM(0x0218);
        AslM(0x0218);
        a = R8(kDATA_15EBEC + x);
        c = false;
        Adc(R8(0x00));
        W8(0x00, a);
        x = slot; // PLX
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0xA0);
        y = R8(Ram::NorSpr_FlashingTimer + x);
        if (y != 0) {
            W8(0x08, a);
            CODE_1391DC();
            if (!c) {
                a = static_cast<uint8_t>(R8(0x0213) & 0xF1);
                W8(0x0213, a);
                a = y;
                Lsr();
                a = static_cast<uint8_t>((a & 0x03) | R8(0x08));
            }
        }
        // CODE_12BE80
        W8(0x03, a);
        a = R8(Ram::NorSpr_PropertyBits046E + x);
        W8(0x0C, a);
        Asl();
        a = R8(0x9F + x);
        x = R8(0x0F);
        a &= 0x08;
        if (a != 0) {
            if (c) {
                a = 0x01;
                W8(0x02, a);
            } else {
                // CODE_12BE98: the animation's second frame.
                x = static_cast<uint8_t>(x + 2);
                a = static_cast<uint8_t>(R8(0x05) & 0x40);
                if (a != 0) {
                    x = static_cast<uint8_t>(x + 2);
                    a = static_cast<uint8_t>(R8(0x0C) & 0x20);
                    if (a != 0) x = static_cast<uint8_t>(x + 2);
                }
            }
        }
        // CODE_12BEAA
        W8(0x02F8, R8(Ram::Level_OAMBufferIndexLo));
        W8(0x02F9, R8(Ram::Level_OAMBufferIndexHi));
        a = static_cast<uint8_t>(R8(0x05) & 0x40);
        if (a != 0) {
            a = static_cast<uint8_t>(R8(0x05) & 0x04);
            if (a != 0) {
                W8(0x08, R8(Ram::Level_XOffscreenSpriteFlags));
                a = R8(0x02);
                if (Cmp(a, 0x01) == 0) {
                    a = R8(0x01);
                    Adc(0x0F);
                    W8(0x01, a);
                    AslM(Ram::Level_XOffscreenSpriteFlags);
                    AslM(Ram::Level_XOffscreenSpriteFlags);
                }
            }
            // CODE_12BED6
            CODE_12C041();
            a = static_cast<uint8_t>(R8(0x05) & 0x04);
            if (a != 0) {
                W8(0x00, R8(Ram::Level_SpriteTileYDispLo));
                W8(0x01, R8(Ram::Level_SpriteTileXDispLo));
                W8(Ram::Level_XOffscreenSpriteFlags, R8(0x08));
                a = R8(0x02);
                if (Cmp(a, 0x01) != 0) {
                    a = R8(0x01);
                    Adc(0x0F);
                    W8(0x01, a);
                    AslM(Ram::Level_XOffscreenSpriteFlags);
                    AslM(Ram::Level_XOffscreenSpriteFlags);
                }
            }
        }
        // CODE_12BEFD
        CODE_12C041();
        // USA arm: a two-row sprite flipped vertically swaps its rows' Y
        // (the $20 case swaps with its second column's pair instead, then
        // BCS on CMP #$40's carry, which is always set, past CODE_12BF38).
        a = R8(0x05);
        if (Cmp(a, 0x40) == 0 && Neg(R8(0x03))) {
            a = static_cast<uint8_t>(R8(0x0C) & 0x20);
            if (a == 0) {
                // CODE_12BF38
                const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
                const uint8_t t = R8(OAMBuffer::YDisp(0) + y16);
                W8(OAMBuffer::YDisp(0) + y16, R8(OAMBuffer::YDisp(1) + y16));
                W8(OAMBuffer::YDisp(1) + y16, t);
                a = t;
                y = static_cast<uint8_t>(y16);
            } else {
                // CODE_12BF0A (the $20 two-column case): swap with the
                // first entry's pair, then BCS on CMP #$40's carry.
                const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
                const uint16_t x16 = R16(0x0700);
                for (unsigned k = 0; k < 2; ++k) {
                    const uint8_t t = R8(OAMBuffer::YDisp(k) + x16);
                    W8(OAMBuffer::YDisp(k) + x16, R8(OAMBuffer::YDisp(k) + y16));
                    W8(OAMBuffer::YDisp(k) + y16, t);
                    a = t;
                }
                y = static_cast<uint8_t>(y16);
                x = static_cast<uint8_t>(x16);
            }
        }
        // CODE_12BF4D
        x = R8(Ram::NorSpr_CurrentSlotID);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0x10);
        if (a != 0) {
            const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
            a = R8(0x03);
            Asl();
            a = static_cast<uint8_t>(((a | R8(0x0213)) & 0x3F) | 0x20);
            W8(OAMBuffer::Prop(0) + y16, a);
            a |= 0x40;
            W8(OAMBuffer::Prop(1) + y16, a);
            y = static_cast<uint8_t>(y16);
        }
        // CODE_12BF6E: a vertical level's wrap copy.
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a != 0) return;
        W16(0x0700, static_cast<uint16_t>(R16(0x02F8) - 0x0004));
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr0F_YellowBeezo) == 0 || Cmp(a, Def::SpriteID_NorSpr10_RedBeezo) == 0 ||
            Cmp(a, Def::SpriteID_NorSpr1B_Bullet) == 0 || Cmp(a, Def::SpriteID_NorSpr20_Fireball) == 0) {
            return;
        }
        uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        a = R8(OAMBuffer::XDisp(0) + y16);
        if (Cmp(a, 0xF0), !c) return;
        // CODE_12BFA1
        bool find = true;
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr2A_Fryguy) == 0 && R8(Ram::Level_OAMBufferIndexHi) == 0 &&
            R8(Ram::Level_OAMBufferIndexLo) == 0x20) {
            find = false;
        } else if (R8(Ram::NorSpr_IsBeingCarriedFlag + x) != 0) { // CODE_12BFB3
            a = R8(Ram::Level_OrangeDoorAnimationFrameCounter);
            if (Cmp(a, 0x19), !c) find = false;
        }
        if (find) CODE_14E483(); // CODE_12BFBE
        // CODE_12BFC2
        CopyWrapEntry(R16(Ram::Level_OAMBufferIndexLo));
        a = static_cast<uint8_t>(R8(0x05) & 0x40);
        if (a == 0) {
            x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12C03C
            return;
        }
        CODE_14E483();
        CopyWrapEntry(R16(0x0700));
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12C03C
    }

    // The wrap copy's one entry: OAM entry `from` to the free pair at
    // $02F8, the original large with X bit 8, the copy large.
    void CopyWrapEntry(uint16_t from) {
        const uint16_t to = R16(0x02F8);
        W8(OAMBuffer::XDisp(0) + to, R8(OAMBuffer::XDisp(0) + from));
        W8(OAMBuffer::YDisp(0) + to, R8(OAMBuffer::YDisp(0) + from));
        W8(OAMBuffer::Tile(0) + to, R8(OAMBuffer::Tile(0) + from));
        a = R8(OAMBuffer::Prop(0) + from);
        W8(OAMBuffer::Prop(0) + to, a);
        a = static_cast<uint8_t>(R8(0x0218) | 0x01);
        W8(OAMTileSizeBuffer::Slot(0) + (from >> 2), a);
        --a;
        W8(OAMTileSizeBuffer::Slot(0) + (to >> 2), a);
        y = static_cast<uint8_t>(from >> 2);
        x = static_cast<uint8_t>(to >> 2);
    }

    // CODE_12C041: one row of the sprite (tile set index X; X advances by
    // 2, or 3 for a two-tile row): skipped if the sprite is more than $80
    // off the screen horizontally; otherwise its tile and properties at
    // OAM $02F8, which moves on.
    void CODE_12C041() {
        W8(0x0712, R8(Ram::Level_SpriteTileXDispLo));
        W8(0x0713, R8(Ram::Level_SpriteTileXDispHi));
        const uint16_t sx = R16(0x0712);
        const bool onScreen = (sx & 0x8000) ? sx >= 0xFF80 : sx < 0x0180;
        if (!onScreen) return; // CODE_12C060 -> CODE_12C104
        // CODE_12C065
        a = static_cast<uint8_t>(R8(0x0C) & 0x20);
        if (a != 0) {
            CODE_12C105();
            return;
        }
        a = R8(0x0B) == 0 ? R8(kDATA_11986F + x) : R8(kDATA_119992 + x); // CODE_12C070 / CODE_12C079
        W8(0x0712, a);
        a = R8(0x02);
        Lsr();
        const bool flip = c; // PHP
        a = static_cast<uint8_t>(R8(0x03) & 0xC0);
        W8(0x0213, static_cast<uint8_t>(R8(0x0213) | a));
        {
            const uint8_t saved = x; // PHX
            x = R8(Ram::NorSpr_CurrentSlotID);
            a = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
            if (a != 0) {
                a = R8(Ram::NorSpr_SpriteID + x);
                if (Cmp(a, Def::SpriteID_NorSpr19_GroundDwellingCobrat) == 0) {
                    a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0xDF);
                    W8(Ram::NorSpr_PropertyBits0065 + x, a);
                    a = static_cast<uint8_t>(R8(0x03) & 0xDF);
                    W8(0x03, a);
                }
            }
            x = saved; // CODE_12C0A3: PLX
        }
        a = static_cast<uint8_t>((R8(0x03) & 0x20) ^ 0x20);
        W8(0x0213, static_cast<uint8_t>(R8(0x0213) | a));
        a = static_cast<uint8_t>((R8(0x03) & 0x03) << 1);
        c = flip; // PLP
        if (c) a |= 0x40;
        a |= R8(0x0213); // CODE_12C0B7
        W8(0x0713, a);
        CODE_15D007();
        const uint16_t y16 = R16(0x02F8);
        a = R8(0x00);
        W8(OAMBuffer::YDisp(0) + y16, a);
        c = false;
        Adc(0x10);
        W8(0x00, a);
        W8(OAMBuffer::XDisp(0) + y16, R8(0x01));
        W8(OAMBuffer::Tile(0) + y16, R8(0x0712));
        W8(OAMBuffer::Prop(0) + y16, R8(0x0713));
        W16(0x02F8, static_cast<uint16_t>(R16(0x02F8) + 0x0004));
        a = static_cast<uint8_t>((((R8(Ram::Level_XOffscreenSpriteFlags) & 0x08) >> 3)) | R8(0x0218));
        W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), a);
        y = static_cast<uint8_t>(y16 >> 2);
        x = static_cast<uint8_t>(x + 2);
    }

    // CODE_12C105: a row of two 8-pixel-wide tiles side by side (property
    // $046E bit 5), swapped when flipped.
    void CODE_12C105() {
        a = R8(0x02);
        Lsr();
        const bool flip = c; // PHP
        a = static_cast<uint8_t>(R8(0x03) & 0xC0);
        W8(0x0213, static_cast<uint8_t>(R8(0x0213) | a));
        a = static_cast<uint8_t>((R8(0x03) & 0x03) << 1);
        c = flip; // PLP
        if (c) a |= 0x40;
        a = static_cast<uint8_t>(a | 0x20 | R8(0x0213)); // CODE_12C11A
        W8(0x0712, a);
        uint8_t first, second;
        if (!(a & 0x40)) {
            first = R8(kDATA_119992 + x);
            second = R8(kDATA_119992 + 0x01 + x);
        } else {
            first = R8(kDATA_119992 + 0x01 + x); // CODE_12C12F
            second = R8(kDATA_119992 + x);
        }
        // CODE_12C136
        const uint16_t y16 = R16(0x02F8);
        W8(OAMBuffer::Tile(1) + y16, second);
        W8(OAMBuffer::Tile(0) + y16, first);
        a = R8(0x00);
        W8(OAMBuffer::YDisp(0) + y16, a);
        W8(OAMBuffer::YDisp(1) + y16, a);
        c = false;
        Adc(0x10);
        W8(0x00, a);
        a = R8(0x01);
        W8(OAMBuffer::XDisp(0) + y16, a);
        Adc(0x08); // the carry of the ADC #$10 above
        W8(OAMBuffer::XDisp(1) + y16, a);
        a = R8(0x0712);
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        const uint16_t size = static_cast<uint16_t>(y16 >> 2);
        W8(OAMTileSizeBuffer::Slot(0) + size,
           static_cast<uint8_t>(((R8(Ram::Level_XOffscreenSpriteFlags) & 0x08) >> 3) | R8(0x0218)));
        a = static_cast<uint8_t>(((R8(Ram::Level_XOffscreenSpriteFlags) & 0x04) >> 2) | R8(0x0218));
        W8(OAMTileSizeBuffer::Slot(1) + size, a);
        {
            const uint8_t saved = x; // TXA / PHA
            CODE_14E483();
            a = saved; // PLA / TAX
            x = a;
        }
        if (R8(0x0700) == 0 && R8(0x0701) == 0) {
            y = R8(0x02F8);
            W8(0x0700, y);
            y = R8(0x02F9);
            W8(0x0701, y);
        }
        x = static_cast<uint8_t>(x + 3); // CODE_12C1A3
    }

    // CODE_14E483 ($14E483): $02F8 = the next free OAM pair (both Y $F0):
    // an empty slot's own pair first, else a scan from $90. X ends as the
    // current slot. (With every candidate taken the cartridge loops; the
    // port stops there instead.)
    void CODE_14E483() {
        uint16_t x16 = static_cast<uint16_t>(Def::MaxNormalSpriteSlot);
        uint16_t y16 = 0;
        for (int guard = 0;; ++guard) {
            if (guard > 0x10000) DispatchOverrun("CODE_14E483 (no free OAM pair)", 0);
            bool candidate = false;
            // CODE_14E488 / CODE_14E48F
            while (!(x16 & 0x8000)) {
                if (R8(Ram::NorSpr_CurrentStatus + x16) == 0) {
                    candidate = true;
                    break;
                }
                --x16;
            }
            if (!candidate) {
                for (y16 = 0x0090; y16 != 0x01A0; y16 = static_cast<uint16_t>(y16 + 8)) { // CODE_14E495
                    if (R8(OAMBuffer::YDisp(0) + y16) == 0xF0 && R8(OAMBuffer::YDisp(1) + y16) == 0xF0) {
                        W16(0x02F8, y16); // CODE_14E4DC
                        x = R8(Ram::NorSpr_CurrentSlotID);
                        y = static_cast<uint8_t>(y16);
                        return;
                    }
                }
            }
            // CODE_14E4B8
            const uint16_t index = static_cast<uint16_t>(((x16 + R16(0x0400)) & 0x00FF) << 1);
            y16 = R16(kDATA_11CC23 + index);
            if (R8(OAMBuffer::YDisp(0) + y16) == 0xF0 && R8(OAMBuffer::YDisp(1) + y16) == 0xF0) {
                W16(0x02F8, y16); // CODE_14E4DC
                x = R8(Ram::NorSpr_CurrentSlotID);
                y = static_cast<uint8_t>(y16);
                return;
            }
            --x16; // CODE_14E48F
        }
    }

    // CODE_1391DC ($1391DC): a flashing boss (DATA_1391D0) flashes through
    // its own palettes (DATA_1391D6 by $0254), carry set; others carry
    // clear. A = $08.
    void CODE_1391DC() {
        const uint8_t savedX = x; // PHX
        a = R8(Ram::NorSpr_SpriteID + x);
        for (x = 0x05; !Neg(x); --x) { // CODE_1391E1
            if (Cmp(a, R8(0x1391D0 + x)) == 0) {
                // CODE_1391EF
                x = R8(Ram::Global_BossFlashingPaletteIndex);
                W8(0x0712, R8(0x1391D6 + x));
                W8(0x0213, static_cast<uint8_t>((R8(0x0213) & 0xF1) | R8(0x0712)));
                a = R8(0x08);
                c = true;
                x = savedX;
                return;
            }
        }
        a = R8(0x08);
        c = false;
        x = savedX; // CODE_139207
    }

    // CODE_15D007 ($15D007): a spinning coin (from the list, $79 set)
    // takes its frame from DATA_15D000 by $079E (0-$0D), flipped for the
    // back half.
    void CODE_15D007() {
        const uint8_t savedX = x; // PHX
        x = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr36_Coin) == 0 && R8(0x79 + x) != 0) {
            a = Inc(0x079E);
            if (Cmp(a, 0x0E), c) {
                a = 0x00;
                W8(0x079E, a);
            }
            // CODE_15D023
            Lsr();
            x = a;
            W8(0x0712, R8(0x15D000 + x));
            if (Cmp(x, 0x04), c) {
                a = static_cast<uint8_t>(R8(0x0713) | 0x40);
                W8(0x0713, a);
            }
        }
        x = savedX; // CODE_15D038
    }

    // Routines this part hooks until they are translated (M3 Unit 4b).
    void CheckForSpriteToSpriteCollision() { Untranslated(0x12DE6A); }
    void SpawnMagicCarpet() { Untranslated(0x12C5D8); }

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
