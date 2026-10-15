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

#include <algorithm>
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
constexpr uint32_t kDATA_12DFB1 = 0x12DFB1; // the collision types, 5
constexpr uint32_t kDATA_11CAFD = 0x11CAFD, kDATA_11AB2F = 0x11AB2F, kDATA_11AB31 = 0x11AB31,
                   kDATA_11AB39 = 0x11AB39; // sprite-vs-tile probe points, conveyor speeds, classes, side bits
constexpr uint32_t kDATA_11982C = 0x11982C, kDATA_119808 = 0x119808, kDATA_11980A = 0x11980A,
                   kDATA_119B50 = 0x119B50; // Ninji jumps, Hoopster speeds/properties, climbable tiles
constexpr uint32_t kDATA_119819 = 0x119819, kDATA_11981D = 0x11981D; // an item's bounce, thrown off Birdo
constexpr uint32_t kDATA_119BAE = 0x119BAE, kDATA_11983C = 0x11983C; // a potion's no-door tiles, the door's swing
constexpr uint32_t kDATA_12B8E2 = 0x12B8DC, kDATA_12B8EA = 0x12B8E4, kDATA_12B8F2 = 0x12B8EC,
                   kDATA_12B8FA = 0x12B8F4, kDATA_12B902 = 0x12B8FC; // the door's tiles (bank $12 shifted -6)
constexpr uint32_t kDATA_119806 = 0x119806, kDATA_1197FA = 0x1197FA; // the Trouter's waterline, jumps
constexpr uint32_t kDATA_11980C = 0x11980C, kDATA_11980E = 0x11980E, kDATA_119811 = 0x119811,
                   kDATA_119814 = 0x119814; // Birdo: properties, mouth, spit rate, fire chance
constexpr uint32_t kDATA_12BBA2 = 0x12BB9C, kDATA_12BC1C = 0x12BC16, kCODE_12BC1F = 0x12BC19,
                   kDATA_12BC25 = 0x12BC1F; // Birdo's frames and bow (bank $12 shifted -6)
constexpr uint32_t kDATA_12B9EB = 0x12B9E5, kDATA_11986C = 0x11986C; // the shell's spin tiles, slide speed
constexpr uint32_t kDATA_11982F = 0x11982F; // a Snifit bullet's X speed by facing
constexpr uint32_t kDATA_119832 = 0x119832;                        // a carried sprite's lift while ducking
constexpr uint32_t kDATA_139209 = 0x139209, kDATA_13920C = 0x13920C; // the bomb fuse's tiles, X offsets
// Statuses 02-09 (SMAS (USA) addresses; bank $12's are shifted -7).
constexpr uint32_t kDATA_12A0D9 = 0x12A0D2, kDATA_12A0DD = 0x12A0D6; // the mini Fryguy's burst
constexpr uint32_t kDATA_12A1B0 = 0x12A1A9;                        // the POW cloud's tiles
constexpr uint32_t kDATA_12A2BA = 0x12A2B3, kDATA_12A2BE = 0x12A2B7, kDATA_12A2C2 = 0x12A2BB; // the blast
constexpr uint32_t kDATA_12A5CF = 0x12A5C8;                        // the smoke puff's tiles
constexpr uint32_t kDATA_1197B6 = 0x1197B6, kDATA_1197BF = 0x1197BF, kDATA_1197C8 = 0x1197C8,
                   kDATA_1197D1 = 0x1197D1, kDATA_1197DA = 0x1197DA, kDATA_1197DC = 0x1197DC;
constexpr uint32_t kDATA_11AB11 = 0x11AB11, kDATA_11AB1B = 0x11AB1B, kDATA_11AB25 = 0x11AB25,
                   kDATA_11AB83 = 0x11AB83, kDATA_11CE40 = 0x11CE40;
constexpr uint32_t kDATA_119BBA = 0x119BBA, kDATA_11AB41 = 0x11AB41, kDATA_11AB43 = 0x11AB43,
                   kDATA_11AB45 = 0x11AB45, kDATA_11CBEE = 0x11CBEE;
constexpr uint32_t kDATA_11CC45 = 0x11CC45, kDATA_11CC8C = 0x11CC8C, kDATA_11CCD3 = 0x11CCD3,
                   kDATA_11CD1A = 0x11CD1A;
constexpr uint32_t kLevelSpriteData_Ptrs_Hi1 = 0x11F4BB, kLevelSpriteData_Ptrs_Lo1 = 0x11F4D0,
                   kLevelSpriteData_Ptrs_Hi2 = 0x11F4E5, kLevelSpriteData_Ptrs_Lo2 = 0x11F4FA;
constexpr uint8_t kLevelSpriteDataBank = 0x11; // SMB2U_LevelSpriteData_Main>>16

} // namespace

class SpriteEngine : SpriteSlots {
public:
    SpriteEngine(Game& game, Soup::Bus& bus, Regs* shared) : SpriteSlots(bus, "Sprites", shared), game_(game) {}

    void Frame() { CODE_129B00(); }
    void BufferSpriteList() { SMB2U_BufferSpriteListData(); }

    // Per-sprite routines reached but not yet translated (Game logs them).
    std::vector<uint32_t> stubs;

private:
    Game& game_; // the other units' entry points (the door, the death, the HP refill)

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
        game_.RandoBeginSpriteFrame(); // not in the cartridge: GuGFX's OAM tags (Randomizer.cpp)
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
            game_.RandoBeforeSlot(); // not in the cartridge: which OAM entries this slot draws (GuGFX)
            CODE_129D28();
            CODE_12BB66();
            CODE_129D57();
            game_.RandoAfterSlot(R8(Ram::NorSpr_CurrentSlotID));
            if (unwindSpriteFrame_) { // the Hawkmouth boss's PLA x4: to CODE_129B00's RTL
                unwindSpriteFrame_ = false;
                return;
            }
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
        switch (routine) {
        case 0x12AA48: AlbatossGenerator(); return;    // $47
        case 0x12AA79: YellowBeezoGenerator(); return; // $48
        case 0x12DAF6: VeggieGenerator(); return;      // $4A
        default: Untranslated(routine);
        }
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
        switch (routine) {
        case kStatus01_Normal: NorSprStatus01_Normal(); return;
        case 0x12A024: NorSprStatus02_Dead(); return;
        case 0x12A164: NorSprStatus03_DrawCrumblingRock(); return;
        case 0x12A2BF: NorSprStatus04_Explosion(); return;
        case 0x12A483: NorSprStatus05_SmokePuff(); return;
        case 0x12A6AB: NorSprStatus06_DrawDugUpSand(); return;
        case 0x12A276: NorSprStatus07_SinkInQuicksand(); return;
        case 0x12A1AC: NorSprStatus08_DrawPOWBlockSmoke(); return;
        case 0x12A0C2: NorSprStatus09_DrawDeadMiniFryguy(); return;
        default: Untranslated(routine);
        }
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
        a = game_.RandoSpawnEnemy(x, a, y); // not in the cartridge: the randomizer's enemy shuffle
        if (game_.GuestTookEntry(x, y)) {  // not in the cartridge: another game's enemy (Games/Guest)
            x = R8(Ram::NorSpr_CurrentSlotID);
            return;
        }
        W8(Ram::NorSpr_SpriteID + x, a);
        a = y;
        W8(Ram::NorSpr_SpriteListIndex + x, a);
        Inc(Ram::NorSpr_CurrentStatus + x);
        InitFromTable();
    }

    // CODE_129EE3's tail: slot X's init routine from DATA_129EF2.
    void InitFromTable() {
        a = R8(Ram::NorSpr_SpriteID + x);
        const uint32_t routine = ExecutePtr(kDATA_129EF2, a);
        switch (routine) {
        case kDefaultInit_CODE_129F9D: CODE_129F9D(); return;
        case 0x12AC85: CODE_12AC8B(); return;       // no walking speed
        case 0x12BA59: FallingLog_InitRt(); return; // ID $3B
        case 0x12ABAA: Key_InitRt(); return;        // $3D
        case 0x12ABCA: Crystal_InitRt(); return;    // $44-$46
        case 0x12AE10: Trouter_InitRt(); return;    // $13
        case 0x12AF2D: Birdo_InitRt(); return;      // $1C
        case 0x12AC78: Hawkmouth_InitRt(); return;  // $42, $43
        case 0x129FE3: YellowBeezo_InitRt(); return; // $0F
        case 0x12A00F: Phanto_InitRt(); return;     // $17
        case 0x12A9D3: Spark_InitRt(); return;      // $2E-$31
        case 0x12CCBA: Cobrat_InitRt(); return;     // $18, $19
        case 0x12A01C: BobOmb_InitRt(); return;     // $09
        case 0x12C7F8: Mouser_InitRt(); return;     // $1D
        case 0x12CA80: Tryclyde_InitRt(); return;   // $1F
        case 0x12CDE8: Pokey_InitRt(); return;      // $1A
        case 0x12B27D: RightFlyingAlbatoss_InitRt(); return; // $0B
        case 0x12B276: LeftFlyingAlbatoss_InitRt(); return;  // $0C
        case 0x12A9CB: EnemySpawningVase_InitRt(); return;   // $15, $16
        case 0x12D595: WaterSpout_InitRt(); return;  // $28
        case 0x12D2FD: FryGuy_InitRt(); return;      // $2A, $2B
        case 0x12C270: Clawgrip_InitRt(); return;    // $21
        case 0x12D800: HawkmouthBoss_InitRt(); return; // $2D
        case 0x12DB43: Wart_InitRt(); return;        // $2C
        default: Untranslated(routine);
        }
    }

    // =====================================================================
    // The default init and its helpers (lines 10873-10911)
    // =====================================================================

    // CODE_129F9D ($129F96): most sprites' init -- clear the slot's state,
    // load its property bytes, face and walk toward the player
    // (DATA_1197B0; double speed with property $046E bit 6).
    void CODE_129F9D() {
        W8(Ram::NorSpr_DecrementingTable7E0086 + x, 0x00);
        CODE_129F9F();
    }
    // CODE_129F9F: the same without $0086 (a spawned crumbling rock).
    void CODE_129F9F() {
        W8(Ram::NorSpr_Table7E0079 + x, 0x00);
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
        if (game_.guestFreezesWorld_) goto CODE_12A8B6; // not in the cartridge: a guest player's own freeze (GuestPlayerHost.cpp)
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
        if (unwindSpriteFrame_) return; // the Hawkmouth boss's PLA x4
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
        switch (routine) {
        case 0x12B4D1: Walker_CODE_12B4D7(); return; // IDs $01-$07
        case 0x12B41A: JumpingNinji_Status01(); return;   // $0E
        case 0x12B43E: FollowingNinji_Status01(); return; // $0D
        case 0x12AE5D: Hoopster_Status01(); return;       // $14
        case 0x12BA64: FallingLog_Status01(); return;     // $3B
        case 0x12B027: Coin_Status01(); return;           // $36
        case 0x12B038: OneUp_Status01(); return;          // $40
        case 0x12B05E: Crystal_Status01(); return;        // $44
        case 0x12B064: CODE_12B06A(); return;             // $3F, $46
        case 0x12B0D3: Key_Status01(); return;            // $3D
        case 0x12B0D6: CODE_12B0DC(); return;             // $37
        case 0x12B13D: SmallVeggie_Status01(); return;    // $32-$34
        case 0x12AC11: Star_Status01(); return;           // $45
        case 0x12B46E: Beezo_Status01(); return;          // $0F, $10
        case 0x12AEC3: RecoveryHeart_Status01(); return;  // $00
        case 0x12B151: Potion_Status01(); return;         // $3E
        case 0x12B7BA: Door_Status01(); return;           // $3C
        case 0x12B717: MushroomBlock_Status01(); return;  // $39, $3A
        case 0x12AE26: Trouter_Status01(); return;        // $13
        case 0x12AF56: Birdo_Status01(); return;          // $1C
        case 0x12B2F3: Bullet_Status01(); return;         // $1B, $1E
        case 0x12B9E9: KoopaShell_Status01(); return;     // $35
        case 0x12AC8D: Hawkmouth_Status01(); return;      // $42, $43
        case 0x12B373: Phanto_Status01(); return;         // $17
        case 0x12A9E3: Spark_Status01(); return;          // $2E-$31
        case 0x12CCC5: GroundCobrat_Status01(); return;   // $19
        case 0x12CD44: VaseCobrat_Status01(); return;     // $18
        case 0x12AACE: Fireball_Status01(); return;       // $20
        case 0x12B4A3: BobOmb_Status01(); return;         // $09
        case 0x12C613: Pidgit_Status01(); return;         // $12
        case 0x12C4F6: MagicCarpet_Status01(); return;    // $41
        case 0x12C808: Mouser_Status01(); return;         // $1D
        case 0x12CA91: Tryclyde_Status01(); return;       // $1F
        case 0x12CDF0: Pokey_Status01(); return;          // $1A
        case 0x12AB21: Panser_Status01(); return;         // $23, $25
        case 0x12AB19: BluePanser_Status01(); return;     // $24
        case 0x12C97A: Ostro_Status01(); return;          // $08
        case 0x12B29D: Albatoss_Status01(); return;       // $0A-$0C
        case 0x12D796: Flurry_Status01(); return;         // $29
        case 0x12AC25: EnemySpawningVase_Status01(); return; // $15, $16
        case 0x12D440: Autobomb_Status01(); return;       // $26
        case 0x12B2E6: AutobombFireball_Status01(); return; // $27
        case 0x12D59D: WaterSpout_Status01(); return;     // $28
        case 0x12D30A: FryGuy_Status01(); return;         // $2A
        case 0x12D3C4: MiniFryguy_Status01(); return;     // $2B
        case 0x12C286: Clawgrip_Status01(); return;       // $21
        case 0x12C469: ClawgripRock_Status01(); return;   // $22
        case 0x12D809: HawkmouthBoss_Status01(); return;  // $2D
        case 0x12DB51: Wart_Status01(); return;           // $2C
        case 0x12DC1C: WartBubble_Status01(); return;     // $11
        case 0x12CFC3: RocketShip_Status01(); return;     // $38
        default: Untranslated(routine);
        }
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
                if (own.target == 0x12B147) {
                    CODE_12B14D();
                } else if (own.target == 0x12AEDD) {
                    CODE_12AEE3();
                } else if (own.target == 0x12BBA0) {
                    Birdo_CODE_12BBA6();
                } else if (own.target == 0x12AD30) {
                    CODE_12AD36();
                } else if (own.target == 0x12C68E) {
                    CODE_12C68E();
                } else if (own.target == 0x12C885) {
                    Mouser_GFXRt();
                } else if (own.target == 0x12CAB7) {
                    Tryclyde_CODE_12CAB7();
                } else if (own.target == 0x12CED0) {
                    Pokey_GFXRt();
                } else if (own.target == 0x12C8FD) {
                    CODE_12C8FD(); // Y = the sprite's ID
                } else if (own.target == 0x12C1A1) {
                    CODE_12C1A7();
                } else if (own.target == 0x12D50D) {
                    CODE_12D50D();
                } else if (own.target == 0x12D5D6) {
                    CODE_12D5D6();
                } else if (own.target == 0x12D209) {
                    CODE_12D209();
                } else if (own.target == 0x12C331) {
                    Clawgrip_GFXRt();
                } else if (own.target == 0x12C4A2) {
                    ClawgripRock_GFXRt();
                } else if (own.target == 0x12D8FE) {
                    HawkmouthBoss_GFXRt();
                } else if (own.target == 0x12DC2A) {
                    CODE_12DC2A();
                } else {
                    Untranslated(own.target);
                }
                return;
            }
        }
        // CODE_12BDB0: the three Albatosses (CODE_12BCEF).
        if ((Cmp(y, Def::SpriteID_NorSpr0A_AlbatossCarryingBobomb), c) &&
            (Cmp(y, Def::SpriteID_NorSpr0D_FollowingNinji), !c)) {
            CODE_12BCEF();
            return;
        }
        // CODE_12BDBB: the magic carpet (CODE_12C6E5).
        if (Cmp(y, Def::SpriteID_NorSpr41_MagicCarpet) == 0) {
            W8(0x02F8, R8(Ram::Level_OAMBufferIndexLo));
            W8(0x02F9, R8(Ram::Level_OAMBufferIndexHi));
            CODE_12C6E5();
            return;
        }
        CODE_12BDCF();
    }

    // CODE_12BDCF ($12BDC9): the rocket has its own drawing; everything
    // else goes through Entry2 with its tile set.
    void CODE_12BDCF() {
        y = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(y, Def::SpriteID_NorSpr38_RocketShip) == 0) {
            CODE_12D1A8();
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
        // Not in the cartridge (Game::Options::keepExtraHearts): the 1-up
        // mushroom the meter's four-heart most makes of a subspace mushroom
        // draws in OBJ palette 4 instead of DATA_15EBA5's 1. The cap's
        // colour slots 3-5 are the reds in palette 1 and greens in palette 4,
        // and every other slot the mushroom's tiles use is the same colour
        // in both, so only the cap changes. A plain comparison, not Cmp:
        // with the option off, the flags are exactly the cartridge's.
        if (x == Def::SpriteID_NorSpr3F_Mushroom && game_.GreenOneUpMushroom()) {
            a = static_cast<uint8_t>((a & 0xF1) | 0x08);
        }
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
            CODE_12BED6();
            return;
        }
        CODE_12BEFD();
    }

    // CODE_12BED6: a two-column sprite's first column (CODE_12C041), the
    // second's X and off-screen bits, then CODE_12BEFD. The rocket enters
    // here.
    void CODE_12BED6() {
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
        CODE_12BEFD();
    }

    // CODE_12BEFD: the tail of GenericSpriteGraphicsRt_Entry2 -- the (last)
    // row through CODE_12C041, the vertical-flip row swap, the flashing
    // palette and a vertical level's wrap copy. The Albatosses enter here.
    void CODE_12BEFD() {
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

    // =====================================================================
    // Sprite-to-sprite collision (lines 15803-16460; $12DE6A-$12E456)
    // =====================================================================

    // SMB2U_CheckForSpriteToSpriteCollision ($12DE6A): slot X's hitbox
    // (the $1100-$113C tables by $0489) against every lower slot and the
    // player -- X runs from the slot down to 0 as a combined index, 0 the
    // player and k slot k-1 -- and each overlapping pair to the slot's
    // collision type (DATA_12DFB1).
    void CheckForSpriteToSpriteCollision() {
        W8(Ram::NorSpr_XSpeedOffset + x, 0x00);
        W8(0x5B + x, static_cast<uint8_t>(R8(0x5B + x) & 0x0F));
        a = R8(Ram::NorSpr_CurrentStatus + x);
        if (Cmp(a, Def::NorSprStatus04_Explosion) == 0) {
            y = 0x06;
        } else {
            // CODE_12DE7F
            if (Cmp(a, Def::NorSprStatus07_SinkInQuicksand) != 0) {
                bool statusCheck = true;
                y = R8(Ram::NorSpr_SpriteID + x);
                if (Cmp(y, Def::SpriteID_NorSpr1E_BirdoEgg) != 0 && Cmp(y, Def::SpriteID_NorSpr1A_Pokey) != 0) {
                    y = R8(Ram::NorSpr_HasBeenTossedTimer + x);
                    if (y != 0) statusCheck = false; // -> CODE_12DE96
                }
                if (statusCheck && Cmp(a, Def::NorSprStatus01_Normal) != 0) return; // CODE_12DE92 -> CODE_12DE69
            }
            // CODE_12DE96
            a = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
            if (a != 0) return;
            y = R8(Ram::NorSpr_PropertyBits0489 + x);
        }
        // CODE_12DE9D: the slot's box: $05/$01 X, $07/$03 Y, $09 wide, $0B high.
        HitboxAxis(0x05, 0x01, 0x09, Ram::NorSpr_XPosLo + x, Ram::NorSpr_XPosHi + x, true);
        HitboxAxis(0x07, 0x03, 0x0B, Ram::NorSpr_YPosLo + x, Ram::NorSpr_YPosHi + x, false);
        for (;;) {
            // CODE_12DED9
            W8(0xEC, x);
            bool test = false;
            if (x == 0) {
                a = static_cast<uint8_t>(R8(Ram::Player_HideAndFreezePlayerFlag) | R8(Ram::Player_PlayerLocked));
                if (a == 0) {
                    a = R8(Ram::NorSpr_CurrentStatus - 1 + x);
                    if (Cmp(a, Def::NorSprStatus02_Dead), !c) {
                        // CODE_12DEEF
                        y = R8(Ram::NorSpr_CurrentSlotID);
                        a = R8(Ram::NorSpr_HasBeenTossedTimer + y);
                        if (a == 0 || (Cmp(a, 0x20), c)) {
                            y = R8(Ram::Player_DuckingFlag); // CODE_12DEFA
                            test = true;
                        }
                    }
                }
            } else {
                test = OtherTakesPart(); // CODE_12DEFF
            }
            if (test) {
                // CODE_12DF44: the other's box: $06/$02, $08/$04, $0A, $0C.
                HitboxAxis(0x06, 0x02, 0x0A, Ram::Player_XPosLo + x, Ram::Player_XPosHi + x, true);
                HitboxAxis(0x08, 0x04, 0x0C, Ram::Player_YPosLo + x, Ram::Player_YPosHi + x, false);
                CODE_13FAE9();
                if (!c) {
                    const uint8_t height = R8(0x0B); // PHA
                    CODE_12DF96();
                    W8(0x0B, height); // PLA
                    a = height;
                }
            }
            // CODE_12DF8D
            --x;
            if (Neg(x)) break;
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12DF93
    }

    // CODE_12DE9D/CODE_12DEBE/CODE_12DF44/CODE_12DF65: one axis of a box
    // (hitbox entry Y): the position plus the signed offset into lo/hi, the
    // size into `size`. A vertical level's X page is 0.
    void HitboxAxis(uint8_t lo, uint8_t hi, uint8_t size, uint32_t posLo, uint32_t posHi, bool xAxis) {
        W8(size, R8((xAxis ? 0x1128u : 0x113Cu) + y));
        W8(0x00, 0x00);
        a = R8((xAxis ? 0x1100u : 0x1114u) + y);
        if (Neg(a)) Dec(0x00);
        c = false;
        Adc(R8(posLo));
        W8(lo, a);
        a = R8(posHi);
        Adc(R8(0x00));
        W8(hi, a);
        if (xAxis) {
            a = R8(Ram::Level_IsHorizontalLevelFlag);
            if (a == 0) W8(hi, a);
        }
    }

    // CODE_12DEFF: whether the other sprite (combined X) takes part; Y its
    // hitbox entry if so.
    bool OtherTakesPart() {
        y = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(Ram::NorSpr_CurrentStatus + y);
        if (Cmp(a, Def::NorSprStatus04_Explosion) != 0) {
            a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E + y) & 0x04);
            if (a != 0) return false; // CODE_12DF2E
        }
        // CODE_12DF0F
        a = R8(Ram::NorSpr_CurrentStatus - 1 + x);
        if (Cmp(a, Def::NorSprStatus04_Explosion) == 0) {
            y = 0x06;
            return true;
        }
        // CODE_12DF19
        if (Cmp(a, Def::NorSprStatus07_SinkInQuicksand) != 0) {
            bool statusCheck = true;
            y = R8(Ram::NorSpr_SpriteID - 1 + x);
            if (Cmp(y, Def::SpriteID_NorSpr1E_BirdoEgg) != 0 && Cmp(y, Def::SpriteID_NorSpr1A_Pokey) != 0) {
                y = R8(Ram::NorSpr_HasBeenTossedTimer - 1 + x);
                if (y != 0) statusCheck = false; // -> CODE_12DF30
            }
            if (statusCheck && Cmp(a, Def::NorSprStatus01_Normal) != 0) return false; // CODE_12DF2C
        }
        // CODE_12DF30
        a = R8(Ram::NorSpr_IsBeingCarriedFlag - 1 + x);
        if (a != 0) return false;
        a = static_cast<uint8_t>(R8(0x5A + x) & 0x10);
        if (a != 0) return false;
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E - 1 + x) & 0x04);
        if (a != 0) return false;
        y = R8(Ram::NorSpr_PropertyBits0489 - 1 + x);
        return true;
    }

    // CODE_13FAE9 ($13FAE9): carry clear if the boxes overlap on both axes
    // (Y, then X -- a vertical level's X only 8-bit), each axis's depth
    // (negative) into $0427/$0426.
    void CODE_13FAE9() {
        const uint8_t savedX = x; // TXA / PHA
        for (y = 0x02;; y = static_cast<uint8_t>(y - 2)) {
            x = static_cast<uint8_t>(y + 1); // CODE_13FAED
            if (y == 0 && R8(Ram::Level_IsHorizontalLevelFlag) == 0) {
                CODE_13FAA6();
            } else {
                CODE_13FAB9();
            }
            if (c) break; // CODE_13FB00
            const uint8_t depth = a; // PHA
            x = static_cast<uint8_t>(y >> 1);
            a = depth;
            W8(0x0426 + x, a);
            if (y == 0) {
                y = 0xFE;
                c = false;
                break;
            }
        }
        x = savedX; // CODE_13FB0F
    }

    // CODE_13FAA6: the 8-bit axis: |$05 - $06| minus the size (the box
    // further along the axis's is X-1).
    void CODE_13FAA6() {
        a = R8(0x05 + y);
        c = true;
        Sbc(R8(0x06 + y));
        if (Neg(a)) {
            a = static_cast<uint8_t>((a ^ 0xFF) + 1);
            --x;
        }
        c = true; // CODE_13FAB5
        Sbc(R8(0x09 + x));
    }

    // CODE_13FAB9: the 16-bit axis: a page apart never overlaps (carry
    // set); otherwise |lo difference| minus the size.
    void CODE_13FAB9() {
        a = R8(0x05 + y);
        c = true;
        Sbc(R8(0x06 + y));
        W8(0x06 + y, a);
        a = R8(0x01 + y);
        Sbc(R8(0x02 + y));
        if (Neg(a)) {
            const uint8_t hi = static_cast<uint8_t>(a ^ 0xFF); // PHA
            a = static_cast<uint8_t>(R8(0x06 + y) ^ 0xFF);
            c = false;
            Adc(0x01);
            W8(0x06 + y, a);
            a = hi; // PLA
            Adc(0x00);
            --x;
        }
        // CODE_13FADD
        if (Cmp(a, 0x00) != 0) {
            c = true;
            return;
        }
        a = R8(0x06 + y); // CODE_13FAE3
        Sbc(R8(0x09 + x));
    }

    // CODE_12DF96: the pair to the slot's collision type, unless the other
    // is the player carrying this sprite.
    void CODE_12DF96() {
        if (x == 0) {
            a = R8(Ram::Player_CarryingSomethingFlag);
            if (a != 0) {
                a = R8(Ram::Player_CarriedSpriteIndex);
                if (Cmp(a, R8(Ram::NorSpr_CurrentSlotID)) == 0) return;
            }
        }
        // CODE_12DFA4
        y = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(Ram::NorSpr_SpriteID + y);
        y = a;
        a = R8(Ram::NorSpr_SpriteCollisionTypeTable + y);
        if (a >= 5) DispatchOverrun("DATA_12DFB1", a);
        switch (ExecutePtr(kDATA_12DFB1, a)) {
        case 0x12E018: SpriteCollisionType00_StandardCollision(); break;
        case 0x12E22F: SpriteCollisionType01_HurtSpriteOnContact(); break;
        case 0x12E1A2: SpriteCollisionType02_SolidOnSidesToPlayer(); break;
        case 0x12E229: SpriteCollisionType03_NoPlayerCollision(); break;
        case 0x12DFBB: SpriteCollisionType04_ActLikeDoor(); break;
        default: DispatchOverrun("DATA_12DFB1's target", a);
        }
    }

    // SMB2U_SpriteCollisionType04_ActLikeDoor ($12DFBB): the player
    // standing on it pressing up goes through (a door sprite).
    void SpriteCollisionType04_ActLikeDoor() {
        if (x != 0) return;
        a = static_cast<uint8_t>(R8(Ram::Global_ControllerPress1) & (Joy::DPadU >> 8));
        if (a == 0) return;
        a = static_cast<uint8_t>(R8(0x5A) & 0x04);
        if (a == 0) return;
        a = R8(0x0426);
        if (Cmp(a, 0xFA), c) return;
        a = static_cast<uint8_t>(R8(Ram::Level_OrangeDoorAnimationFrameCounter) | R8(Ram::NorSpr3C_Door_DespawnTimer));
        if (a != 0) return;
        a = R8(Ram::Player_CarryingSomethingFlag);
        if (a != 0) {
            y = R8(Ram::Player_CarriedSpriteIndex);
            a = R8(Ram::NorSpr_SpriteID + y);
            if (Cmp(a, Def::SpriteID_NorSpr3D_Key) != 0) return;
        }
        // CODE_12DFE7
        a = R8(Ram::Player_TeleportFlag);
        if (a != 0) return;
        y = R8(Ram::NorSpr_CurrentSlotID);
        W8(Ram::Player_XPosLo, R8(Ram::NorSpr_XPosLo + y));
        a = R8(Ram::NorSpr_XPosHi + y);
        W8(Ram::Player_XPosHi, a);
        game_.SetReturnPoint_CODE_13FA42();
        a = 0x04;
        W8(Ram::Player_EntranceTypeToUse, a);
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (a == 0) {
            W8(0x079D, R8(Ram::NorSpr_StopWatchTimer));
            a = 0x80;
            W8(Ram::NorSpr_StopWatchTimer, a);
            W8(0x079C, a);
        }
        game_.DoorEntered_CODE_128B20(); // CODE_12E014: JMP
    }

    // SMB2U_SpriteCollisionType00_StandardCollision ($12E018): the player
    // touching it (CODE_12E0A3); between sprites, a thrown one (either
    // one) or an explosion hurts the other, and takes a hit itself.
    void SpriteCollisionType00_StandardCollision() {
        y = R8(Ram::NorSpr_CurrentSlotID);
        if (x == 0) {
            CODE_12E0A3(); // BRL
            return;
        }
        // CODE_12E020
        a = static_cast<uint8_t>(R8(Ram::NorSpr_FlashingTimer + y) | R8(Ram::NorSpr_FlashingTimer - 1 + x));
        if (a != 0) return;
        bool hit = R8(Ram::NorSpr_HasBeenTossedTimer + y) != 0;
        if (!hit) {
            a = R8(Ram::NorSpr_CurrentStatus + y);
            hit = Cmp(a, Def::NorSprStatus04_Explosion) == 0;
        }
        if (!hit) {
            // Is the other one the thrown one? Swap the roles.
            a = x;
            y = static_cast<uint8_t>(a - 1);
            x = static_cast<uint8_t>(R8(Ram::NorSpr_CurrentSlotID) + 1);
            a = R8(Ram::NorSpr_CurrentStatus + y);
            if (Cmp(a, Def::NorSprStatus04_Explosion) != 0) {
                a = R8(Ram::NorSpr_HasBeenTossedTimer + y);
                if (a == 0) {
                    x = R8(0xEC); // CODE_12E0A0
                    return;
                }
                a = static_cast<uint8_t>(R8(0x5A + x) & 0x10);
                if (a != 0) {
                    x = R8(0xEC);
                    return;
                }
            }
        }
        CODE_12E04C();
        // CODE_12E091: the one that hit it takes a hit too, unless a
        // vegetable (or anything from $32 on) or already dead.
        a = R8(Ram::NorSpr_SpriteID - 1 + x);
        if (Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie), !c) {
            a = R8(Ram::NorSpr_CurrentStatus - 1 + x);
            if (Cmp(a, Def::NorSprStatus02_Dead) != 0) CODE_12E332();
        }
        x = R8(0xEC); // CODE_12E0A0
    }

    // CODE_12E04C: Y is hit -- a hit point off ($0465) with the stun sound
    // and $21 frames of flashing, or knocked out (falling, $5B bit 4) when
    // none are left; nothing while it is flashing or $0453 holds. (X: the
    // other, for CODE_12E352's Wart test.)
    void CODE_12E04C() {
        a = static_cast<uint8_t>(R8(0x0453 + y) | R8(Ram::NorSpr_FlashingTimer + y));
        if (a == 0) {
            a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E + y) & 0x08);
            if (a != 0) CODE_12E352();
            // CODE_12E05E
            a = R8(0x0465 + y);
            c = true;
            Sbc(0x01);
            W8(0x0465 + y, a);
            if (!Neg(a)) {
                CODE_12E352();
                a = 0x21;
                W8(Ram::NorSpr_FlashingTimer + y, a);
                Lsr();
                W8(0x0438 + y, a);
            } else {
                // CODE_12E077: knocked out.
                a = static_cast<uint8_t>(R8(0x005B + y) | 0x10);
                W8(0x005B + y, a);
                a = 0xE0;
                W8(Ram::NorSpr_YSpeed + y, a);
                a = R8(Ram::NorSpr_XSpeed + y);
                W8(0x00, a);
                Asl();
                RorM(0x00);
                a = R8(0x00);
                W8(Ram::NorSpr_XSpeed + y, a);
            }
        }
    }

    // CODE_12E0A3: the player touching a standard sprite.
    void CODE_12E0A3() {
        a = static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) & 0x08);
        if (a != 0) return;
        a = R8(Ram::Player_CurrentState);
        if (Cmp(a, Def::PlayerState04_EnterVase) == 0) return;
        a = R8(Ram::NorSpr_SpriteID + y);
        if (a == 0) {
            // The recovery heart (A = 0).
            W8(Ram::NorSpr_CurrentStatus + y, a);
            a = R8(Ram::Player_CurrentHP);
            if (Cmp(a, 0x0F) != 0) {
                a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_CollectCherry);
                W8(Ram::Global_SoundCh3, a);
            }
            // CODE_12E0C3
            y = R8(Ram::Player_NumberOfHealthUpgrades);
            a = R8(Ram::Player_CurrentHP);
            c = false;
            Adc(0x10);
            W8(Ram::Player_CurrentHP, a);
            if (Cmp(a, R8(kDATA_11CBEE + y)), !c) return;
            game_.LoadCheckpointHP_CODE_14E098();
            y = R8(Ram::Player_NumberOfHealthUpgrades);
            a = R8(Ram::Player_CurrentHP);
            return;
        }
        // CODE_12E0D9
        if (Cmp(a, Def::SpriteID_NorSpr17_Phanto) == 0) {
            y = R8(Ram::NorSpr17_Phanto_ActivationCountdown);
            if (y != 0) return;
        }
        // CODE_12E0E2: the USA arm's $3F.
        if (Cmp(a, Def::SpriteID_NorSpr45_Star) == 0) {
            if (game_.options_.starTime == 0) { // not in the cartridge: Archipelago's Starman not held yet
                W8(Ram::NorSpr_CurrentStatus + y, static_cast<uint8_t>(Def::NorSprStatus00_EmptySlot));
                return;
            }
            a = game_.options_.starTime > 0 ? static_cast<uint8_t>(game_.options_.starTime) : 0x3F;
            W8(Ram::Player_StarPowerTimer, a);
            a = static_cast<uint8_t>(Def::LevelMusic_HaveStar);
            W8(Ram::Global_MusicCh1, a);
            a = static_cast<uint8_t>(Def::NorSprStatus00_EmptySlot);
            W8(Ram::NorSpr_CurrentStatus + y, a);
            return;
        }
        // CODE_12E0F6
        if (Cmp(a, Def::SpriteID_NorSpr28_WaterSpout) == 0) {
            a = R8(0x0079 + y);
            if (Cmp(a, 0xDC), c) return;
            a = R8(Ram::Player_StarPowerTimer);
            if (a == 0) {
                CODE_12E14A();
                return;
            }
            a = 0xDC;
            W8(0x0079 + y, a);
            a = 0x00;
            W8(Ram::NorSpr_YSpeed + y, a);
            return;
        }
        // CODE_12E111
        if (Cmp(a, Def::SpriteID_NorSpr2C_Wart) == 0) {
            const uint8_t id = a;
            a = R8(Ram::NorSpr2C_Wart_IsFallingOffscreenFlag + x);
            if (a != 0) return;
            a = id;
        }
        // CODE_12E119: star power knocks it away.
        y = R8(Ram::Player_StarPowerTimer);
        if (y == 0) {
            CODE_12E14A();
            return;
        }
        x = R8(Ram::NorSpr_CurrentSlotID);
        if (Cmp(a, Def::SpriteID_NorSpr27_AutombombFireball) == 0 || Cmp(a, Def::SpriteID_NorSpr20_Fireball) == 0) {
            a = 0x00; // CODE_12E128
            W8(Ram::NorSpr_PropertyBits046E + x, a);
            CODE_12BA00();
        } else {
            CheckPlayerPositionRelativeToSprite(); // CODE_12E133
            a = R8(kDATA_11AB41 + y);
            W8(Ram::NorSpr_XSpeed + x, a);
            a = 0xE0;
            W8(Ram::NorSpr_YSpeed + x, a);
            a = static_cast<uint8_t>(R8(0x5B + x) | 0x10);
            W8(0x5B + x, a);
        }
        x = R8(0xEC); // CODE_12E145
        y = R8(Ram::NorSpr_CurrentSlotID);
    }

    // CODE_12E14A: without star power -- hurt by an explosion or a
    // harmful sprite, or by touching it anywhere but its top.
    void CODE_12E14A() {
        y = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(Ram::NorSpr_CurrentStatus + y);
        if (Cmp(a, Def::NorSprStatus04_Explosion) == 0) {
            DamagePlayer(); // CODE_12E166
            return;
        }
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E + y) & 0x01);
        if (a != 0) {
            DamagePlayer();
            return;
        }
        CODE_12E37E();
        a = R8(0x0F);
        if (a == 0) return;
        a &= 0x0B; // CODE_12E162
        if (a != 0) {
            DamagePlayer();
            return;
        }
        CODE_12E169();
    }

    // CODE_12E169: the player stands on the sprite; with Y pressed (and
    // nothing in hand, not ducking) picks it up.
    void CODE_12E169() {
        a = 0x00;
        W8(Ram::Player_InAirFlag, a);
        x = R8(Ram::NorSpr_CurrentSlotID);
        a = static_cast<uint8_t>(R8(0x5B + x) | 0x20);
        W8(0x5B + x, a);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E + x) & 0x02);
        if (a == 0 && (R8(Ram::Global_ControllerPress1) & 0x40)) { // BIT / BVC
            a = static_cast<uint8_t>(R8(Ram::Player_CarryingSomethingFlag) | R8(Ram::Player_DuckingFlag));
            if (a == 0) {
                W8(0x5B + x, a);
                W8(Ram::Player_CarriedSpriteIndex, x);
                W8(Ram::NorSpr_DisableHorizontalMovement + x, a);
                a = 0x07;
                W8(Ram::NorSpr_IsBeingCarriedFlag + x, a);
                CODE_13F9D7();
                a = R8(Ram::NorSpr_SpriteID + x);
                if (Cmp(a, Def::SpriteID_NorSpr12_Pidgit) == 0) SpawnMagicCarpet();
            }
        }
        x = R8(0xEC); // CODE_12E19F
    }

    // CODE_13F9D7 ($13F9D7): the player's pick-up state.
    void CODE_13F9D7() {
        a = static_cast<uint8_t>(Def::PlayerState02_PickupSomething);
        W8(Ram::Player_CurrentState, a);
        W8(0x078C, 0x00);
        a = 0x06;
        W8(Ram::Player_PickupAnimationTimer, a);
        a = 0x08;
        W8(Ram::Player_BasePose, a);
        Inc(Ram::Player_CarryingSomethingFlag);
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_SMB2UPickupItem);
        W8(Ram::Global_SoundCh3, a);
    }

    // CODE_13F9BB ($13F9BB): pushing into the side of a solid sprite stops
    // the player's speed (and offset) toward it.
    void CODE_13F9BB() {
        x = 0x00;
        y = R8(0x6E);
        a = static_cast<uint8_t>(R8(Ram::Player_XSpeed) ^ R8(kDATA_119BBA + y));
        if (!Neg(a)) W8(Ram::Player_XSpeed, x);
        a = static_cast<uint8_t>(R8(Ram::Player_XSpeedOffset) ^ R8(kDATA_119BBA + y)); // CODE_13F9C8
        if (!Neg(a)) W8(Ram::Player_XSpeedOffset, x);
        W8(Ram::Player_SubXPos, x); // CODE_13F9D3
    }

    // SMB2U_SpriteCollisionType02_SolidOnSidesToPlayer ($12E1A2): solid to
    // the player; sprites walking into it turn around, and a thrown one
    // takes a hit.
    void SpriteCollisionType02_SolidOnSidesToPlayer() {
        y = R8(Ram::NorSpr_CurrentSlotID);
        if (x == 0) {
            CODE_12E1D4();
            return;
        }
        a = R8(Ram::NorSpr_SpriteID + y);
        if (Cmp(a, Def::SpriteID_NorSpr3D_Key) == 0) {
            a = static_cast<uint8_t>(R8(0x005B + y) & 0x04);
            if (a != 0) return;
        }
        // CODE_12E1B5
        a = R8(Ram::NorSpr_HasBeenTossedTimer + y);
        if (a != 0) {
            CODE_12E2BD();
            return;
        }
        CODE_12E37E();
        a = static_cast<uint8_t>(R8(0x0F) & R8(0x6E + x));
        if (a != 0) {
            --x;
            CODE_12C24E();
            x = R8(0xEC);
        }
        CODE_12E42C(); // CODE_12E1C9
        if (Cmp(y, 0x00) == 0) return;
        CODE_12E2BD();
    }

    // CODE_12E1D4: the player against a solid sprite.
    void CODE_12E1D4() {
        a = static_cast<uint8_t>(R8(0x005B + y) | 0x40);
        W8(0x005B + y, a);
        CODE_12E37E();
        a = static_cast<uint8_t>(R8(0x0F) & R8(0x6E));
        if (a != 0) CODE_13F9BB();
        a = static_cast<uint8_t>(R8(0x0F) & 0x04); // CODE_12E1E9
        if (a != 0) CODE_12E169();
        CODE_12E42C(); // CODE_12E1F2
        if (Cmp(y, 0x01) != 0) return;
        y = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(Ram::NorSpr_YSpeed + y);
        if (a == 0) return;
        a &= 0x80;
        Asl();
        Rol();
        y = a;
        a = static_cast<uint8_t>(R8(0x0F) & R8(kDATA_11AB43 + y));
        if (a == 0) return;
        // Squeezed between it and the ceiling or floor: bounce it back.
        y = R8(Ram::NorSpr_CurrentSlotID);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_YSpeed + y) ^ 0xFF);
        c = false;
        Adc(0x01);
        W8(Ram::NorSpr_YSpeed + y, a);
        a = 0x01;
        W8(Ram::Player_DuckingFlag, a);
        a = 0x04;
        W8(0x078C, 0x00);
        W8(Ram::Player_BasePose, a);
        a = 0x10;
        W8(Ram::Player_PickupAnimationTimer, a);
    }

    // SMB2U_SpriteCollisionType03_NoPlayerCollision ($12E229).
    void SpriteCollisionType03_NoPlayerCollision() {
        if (x == 0) return;
        CODE_12E2BD();
    }

    // SMB2U_SpriteCollisionType01_HurtSpriteOnContact ($12E22F): an
    // explosion hurts the player; touched from below it is carried off (the
    // Hoopster/vegetable case); stood on like any other. Against sprites it
    // knocks them away, and Wart takes a hit while spitting.
    void SpriteCollisionType01_HurtSpriteOnContact() {
        y = R8(Ram::NorSpr_CurrentSlotID);
        if (x != 0) {
            CODE_12E266();
            return;
        }
        a = R8(Ram::NorSpr_CurrentStatus + y);
        if (Cmp(a, Def::NorSprStatus04_Explosion) == 0) {
            a = R8(Ram::Player_StarPowerTimer);
            if (a == 0) DamagePlayer(); // CODE_12E263
            return;
        }
        // CODE_12E241
        CODE_12E37E();
        a = static_cast<uint8_t>(R8(0x0F) & 0x08);
        if (a != 0 && !game_.guestHandsTied_) { // not in the cartridge: a guest player who can hold nothing (GuestPlayerHost.cpp)
            a = R8(Ram::Player_CarryingSomethingFlag);
            if (a != 0) return;
            y = R8(Ram::NorSpr_CurrentSlotID);
            W8(Ram::Player_CarriedSpriteIndex, y);
            a = 0x01;
            W8(Ram::NorSpr_IsBeingCarriedFlag + y, a);
            Inc(Ram::Player_CarryingSomethingFlag);
        }
        a = static_cast<uint8_t>(R8(0x0F) & 0x04); // CODE_12E25A
        if (a == 0) return;
        CODE_12E169();
    }

    // CODE_12E266: a type-1 sprite against another sprite.
    void CODE_12E266() {
        a = R8(Ram::NorSpr_SpriteID - 1 + x);
        if (Cmp(a, Def::SpriteID_NorSpr2C_Wart) == 0) {
            a = R8(Ram::NorSpr2C_Wart_SpitBubblesTimer - 1 + x);
            if (a == 0) return;
            a = static_cast<uint8_t>(Def::NorSprStatus00_EmptySlot);
            W8(Ram::NorSpr_CurrentStatus + y, a);
            CODE_12E332();
            a = 0x60;
            W8(Ram::NorSpr_FlashingTimer - 1 + x, a);
            Lsr();
            W8(0x0438 - 1 + x, a);
            a = R8(Ram::NorSpr2C_Wart_CurrentHP - 1 + x);
            if (a == 0) Inc(Ram::Level_DisableScrollingFlag); // the retail softlock the listing notes
            return;
        }
        // CODE_12E28A
        if (Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie), c) return;
        if (Cmp(a, Def::SpriteID_NorSpr11_WartBubble) == 0) {
            a = static_cast<uint8_t>(Def::NorSprStatus05_SmokePuff);
            W8(Ram::NorSpr_CurrentStatus + y, a);
            a = 0x1E;
            W8(Ram::NorSprStatus05_SmokePuff_DespawnTimer + y, a);
            return;
        }
        // CODE_12E29D
        a = R8(Ram::NorSpr_CurrentStatus + y);
        if (Cmp(a, 0x04) == 0) {
            CODE_12E2BF();
            return;
        }
        a = R8(Ram::NorSpr_SpriteID + y);
        if (Cmp(a, Def::SpriteID_NorSpr35_KoopaShell) != 0) {
            a = 0xE8;
            W8(Ram::NorSpr_YSpeed + y, a);
            W8(0x00, x);
            x = R8(Ram::NorSpr_XSpeed + y);
            if (!Neg(x)) a = 0x18;
            W8(Ram::NorSpr_XSpeed + y, a); // CODE_12E2B8
            x = R8(0x00);
        }
        CODE_12E2BD();
    }

    // CODE_12E2BD/CODE_12E2BF: combined X takes a hit; if that didn't
    // knock it out, its X speed is shifted down twice (the second shift
    // taking bit 6 of the original as its sign).
    void CODE_12E2BD() {
        y = R8(Ram::NorSpr_CurrentSlotID);
        CODE_12E2BF();
    }
    void CODE_12E2BF() {
        if (!CODE_12E332()) return;
        a = R8(Ram::Player_XSpeed + x);
        Asl();
        RorM(Ram::Player_XSpeed + x);
        Asl();
        RorM(Ram::Player_XSpeed + x);
    }

public:
    // Not in the cartridge: guest mode (Games/Guest, SMB2U/Guest.cpp).
    // Enemy `id` into slot `slot` at (x, y), as CODE_129E7D and CODE_129EE3
    // put a list entry there, with no list entry behind it ($0441 = $FF, so
    // SubOffScreen_EraseSprite leaves $1B00 alone).
    // Not in the cartridge: another game's attack hitting slot `slot`
    // (Game::GuestCanHitSlot says which), as a thrown thing hits it
    // (CODE_12E04C): a hit point off with the stun sound and flashing, or
    // knocked out -- and the next frame CODE_12BB1C's kill sound, its death,
    // a Pidgit's carpet.
    void GuestHit(uint8_t slot) {
        y = slot;
        x = static_cast<uint8_t>(slot + 1); // (CODE_12E352 tests the hit one for Wart)
        CODE_12E04C();
    }

    void GuestSpawn(uint8_t slot, uint8_t id, uint16_t xPos, uint16_t yPos) {
        W8(Ram::NorSpr_CurrentSlotID, slot);
        x = slot;
        W8(Ram::NorSpr_XPosLo + x, static_cast<uint8_t>(xPos));
        W8(Ram::NorSpr_XPosHi + x, static_cast<uint8_t>(xPos >> 8));
        W8(Ram::NorSpr_YPosLo + x, static_cast<uint8_t>(yPos));
        W8(Ram::NorSpr_YPosHi + x, static_cast<uint8_t>(yPos >> 8));
        for (uint32_t table : {0x0408u, 0x0412u, 0x005Bu, 0x04A4u}) W8(table + x, 0x00);
        W8(Ram::NorSpr_IsABossFlag + x, 0x00);
        W8(Ram::NorSpr_SpriteID + x, id);
        W8(Ram::NorSpr_SpriteListIndex + x, 0xFF);
        W8(Ram::NorSpr_CurrentStatus + x, 0x01);
        c = false;
        InitFromTable();
    }

    // Not in the cartridge: a guest enemy's hit (Game::GuestDamagePlayer).
    // DamagePlayer pushes the player away from the sprite's screen X,
    // $0429: a guest is taken to be on the side he is moving toward.
    void GuestDamagePlayer() {
        const uint8_t screenX = R8(Ram::Player_OnScreenPosXLo);
        W8(Ram::Level_SpriteTileXDispLo,
           static_cast<uint8_t>(Neg(R8(Ram::Player_XSpeed)) ? screenX - 0x08 : screenX + 0x08));
        DamagePlayer();
    }
private:

    // SMB2U_DamagePlayer ($12E2CD): a hit (HP down $10, the hurt timer,
    // pushed away while one heart or more is left); out of HP, death.
    void DamagePlayer() {
        if (game_.GuestReportsHurt()) return; // not in the cartridge: a guest's hit is the host's
        if (game_.GuestPlayerHostHurt()) return; // not in the cartridge: a guest player's own damage (GuestPlayerHost.cpp)
        a = R8(Ram::Player_HurtTimer);
        if (a != 0) return;
        a = R8(Ram::Player_CurrentHP);
        c = true;
        Sbc(0x10);
        if (!c) {
            CODE_12E305();
            return;
        }
        W8(Ram::Player_CurrentHP, a);
        y = 0x7F;
        W8(Ram::Player_HurtTimer, y);
        y = 0x00;
        W8(Ram::Player_YSpeed, y);
        W8(Ram::Player_XSpeed, y);
        if (Cmp(a, 0x10), c) {
            a = R8(Ram::Player_OnScreenPosXLo);
            c = true;
            Sbc(R8(Ram::Level_SpriteTileXDispLo));
            Asl();
            Asl();
            W8(Ram::Player_XSpeed, a);
            a = 0xC0;
            y = R8(Ram::Player_YSpeed);
            if (Neg(y)) a = 0x00;
            W8(Ram::Player_YSpeed, a); // CODE_12E2FD
        }
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_SMB2UHurt); // CODE_12E2FF
        W8(Ram::Global_SoundCh1, a);
    }

    // CODE_12E305: the last hit -- the sprite turns to face the player,
    // the player jumps up and dies.
    void CODE_12E305() {
        const uint8_t savedX = x; // TXA / PHA
        x = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr0F_YellowBeezo), !c) {
            CheckPlayerPositionRelativeToSprite();
            ++y;
            a = y;
            if (Cmp(a, R8(Ram::NorSpr_FacingDirection + x)) != 0) CODE_12C24E();
        }
        a = savedX; // CODE_12E31B: PLA / TAX
        x = a;
        a = 0xC0;
        W8(Ram::Player_YSpeed, a);
        a = 0x20;
        W8(Ram::Player_PickupAnimationTimer, a);
        y = R8(Ram::NorSpr_CurrentSlotID);
        if (!Neg(y)) {
            Lsr();
            W8(0x0438 + y, a);
        }
        game_.KillPlayer_CODE_14E39F(); // CODE_12E32D
    }

    // CODE_12E332: combined X takes a hit unless stunned or flashing: HP
    // down (the stun sound, or Wart's defeat) and flashing for $21 frames;
    // or, out of HP, knocked out (true: the Z of its LDA #$00).
    bool CODE_12E332() {
        a = static_cast<uint8_t>(R8(0x0452 + x) | R8(Ram::NorSpr_FlashingTimer - 1 + x));
        if (a != 0) return false;
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E - 1 + x) & 0x08);
        if (a != 0) CODE_12E352();
        if (!Neg(Dec(0x0464 + x))) { // CODE_12E344
            a = 0x21;
            W8(Ram::NorSpr_FlashingTimer - 1 + x, a);
            Lsr();
            W8(0x0438 - 1 + x, a);
            CODE_12E352();
            return false;
        }
        // CODE_12E36C
        a = static_cast<uint8_t>(R8(0x5A + x) | 0x10);
        W8(0x5A + x, a);
        a = 0xE0;
        W8(Ram::Player_YSpeed + x, a);
        a = R8(Ram::NorSpr_XSpeed + y);
        W8(Ram::Player_XSpeed + x, a);
        a = 0x00;
        return true;
    }

    // CODE_12E352: the stun sound, or the boss-defeat one for Wart out of
    // HP.
    void CODE_12E352() {
        a = R8(Ram::NorSpr_SpriteID - 1 + x);
        if (Cmp(a, Def::SpriteID_NorSpr2C_Wart) == 0) {
            a = R8(Ram::NorSpr2C_Wart_CurrentHP - 1 + x);
            if (a == 0) {
                a = static_cast<uint8_t>(Def::LevelMusic_StopMusicCommand);
                W8(Ram::Global_MusicCh1, a);
                a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_BossDefeat);
                W8(Ram::Global_SoundCh3, a); // BRA CODE_12E368
                return;
            }
        }
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_StunEnemy); // CODE_12E366
        W8(Ram::Global_SoundCh3, a);
    }

    // CODE_12E37E: which way combined X touched the slot's sprite, into
    // $0F: 1/2 a side, 4 on top of it, 8 from below. Riding it carries its
    // speeds into X's speed offsets.
    void CODE_12E37E() {
        a = 0x00;
        W8(0x0F, a);
        y = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(0x0427);
        if (Cmp(a, 0xF4), !c) {
            a = R8(Ram::NorSpr_XPosLo + y);
            y = 0x02;
            if (!Neg(Cmp(a, R8(Ram::Player_XPosLo + x)))) y = 0x01;
            W8(0x0F, y); // CODE_12E396
            a = static_cast<uint8_t>(y & R8(0x6E + x));
            if (a == 0) return;
            y = R8(Ram::NorSpr_CurrentSlotID);
            a = R8(0x04A4 + y);
            if (a != 0) return;
            a = R8(Ram::NorSpr_XSpeed + y);
            W8(Ram::Player_XSpeedOffset + x, a);
            return;
        }
        // CODE_12E3AB: top or bottom (the player's top is lower ducking).
        a = R8(Ram::NorSpr_YPosLo + y);
        if (Cmp(x, 0x01), !c) {
            const uint8_t top = a; // PHA
            y = R8(Ram::Player_DuckingFlag);
            a = top; // PLA
            c = true;
            Sbc(R8(kDATA_11AB45 + y));
        }
        // CODE_12E3BA
        if (Neg(Cmp(a, R8(Ram::Player_YPosLo + x)))) {
            CODE_12E3F5();
            return;
        }
        a = R8(Ram::Player_YSpeed + x);
        if (Neg(a)) {
            y = R8(Ram::NorSpr_CurrentSlotID);
            a = R8(Ram::NorSpr_YSpeed + y);
            if (!Neg(a)) return; // BRA CODE_12E42B
        } else {
            y = R8(Ram::NorSpr_CurrentSlotID); // CODE_12E3CB
            a = R8(0x04A4 + y);
            if (a == 0) {
                a = R8(Ram::NorSpr_XSpeed + y);
                W8(Ram::Player_XSpeedOffset + x, a);
            }
        }
        // CODE_12E3D8: X is on top of it -- pushed back up out of it.
        y = 0x00;
        if (Neg(Inc(0x0427))) --y;
        a = R8(0x0427); // CODE_12E3E0
        c = false;
        Adc(R8(Ram::Player_YPosLo + x));
        W8(Ram::Player_YPosLo + x, a);
        a = y;
        Adc(R8(Ram::Player_YPosHi + x));
        W8(Ram::Player_YPosHi + x, a);
        a = R8(Ram::Player_YSpeed + x);
        if (Neg(a)) return;
        y = 0x04;
        CODE_12E413();
    }

    // CODE_12E3F5: X is below it.
    void CODE_12E3F5() {
        a = R8(Ram::Player_YSpeed + x);
        if (a != 0) {
            if (!Neg(a)) return;
            y = R8(Ram::NorSpr_CurrentSlotID);
            a = R8(Ram::NorSpr_SpriteID + y);
            if (Cmp(a, Def::SpriteID_NorSpr36_Coin) == 0) return;
        }
        // CODE_12E404
        y = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(Ram::NorSpr_SpriteID + y);
        if (Cmp(a, Def::SpriteID_NorSpr44_Crystal) == 0) return;
        if (Cmp(a, Def::SpriteID_NorSpr39_MushroomBlock) == 0) return;
        y = 0x08;
        CODE_12E413();
    }

    // CODE_12E413: $0F = Y; X lands (Y speed $10, riding its Y speed).
    void CODE_12E413() {
        W8(0x0F, y);
        y = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(0x04A4 + y);
        if (a == 0) {
            a = R8(Ram::NorSpr_YSpeed + y);
            W8(Ram::Player_YSpeedOffset + x, a);
        }
        a = 0x10; // CODE_12E422
        W8(Ram::Player_YSpeed + x, a);
        W8(0x0411 + x, 0x00);
        Inc(0x9E + x);
    }

    // CODE_12E42C: Y = 1 if squeezed top and bottom (X's $5A plus this
    // contact), 2 if on both sides, else 0.
    void CODE_12E42C() {
        y = 0x00;
        a = static_cast<uint8_t>((R8(0x5A + x) | R8(0x0F)) & 0x0C);
        if (Cmp(a, 0x0C) == 0) {
            ++y; // CODE_12E443
            return;
        }
        a = static_cast<uint8_t>((R8(0x5A + x) | R8(0x0F)) & 0x03);
        if (Cmp(a, 0x03) != 0) return;
        y = 0x02;
    }

    // CODE_12C24E ($12C248): turn slot X around, then move it.
    void CODE_12C24E() {
        a = static_cast<uint8_t>(R8(Ram::NorSpr_XSpeed + x) ^ 0xFF);
        c = false;
        Adc(0x01);
        W8(Ram::NorSpr_XSpeed + x, a);
        if (a != 0) {
            a = static_cast<uint8_t>(R8(Ram::NorSpr_FacingDirection + x) ^ 0x03);
            W8(Ram::NorSpr_FacingDirection + x, a);
        }
        UpdateNormalSpritePosition_X(); // CODE_12C25F: JMP
    }

    // SMB2U_NorSpr35_KoopaShell_Status01's CODE_12BA00 ($12B9FA): the
    // sound, then the puff of smoke.
    void CODE_12BA00() {
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_HurtWhileFlying);
        W8(Ram::Global_SoundCh1, a);
        CODE_12B1FF();
    }

    // SMB2U_NorSpr3E_Potion_Status01's CODE_12B1FF ($12B1F9): slot X
    // becomes a puff of smoke.
    void CODE_12B1FF() {
        a = static_cast<uint8_t>((R8(Ram::NorSpr_PropertyBits0065 + x) & 0xFC) | 0x01);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a = static_cast<uint8_t>(Def::NorSprStatus05_SmokePuff);
        W8(Ram::NorSpr_CurrentStatus + x, a);
        W8(0x9F + x, a);
        a = 0x1F;
        W8(Ram::NorSprStatus05_SmokePuff_DespawnTimer + x, a);
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // SMB2U_FindFreeNormalSpriteSlot ($12B331 high priority: from slot 8;
    // $12B335 low: from slot 5): a free slot becomes a red Shy Guy at slot
    // X's position + 5 with the default init and no list entry; $00 = the
    // slot. False (N set) if there is none, or from LDX's N.
    bool FindFreeNormalSpriteSlot(uint8_t first) {
        for (y = first; !Neg(y); --y) { // CODE_12B33D
            if (R8(Ram::NorSpr_CurrentStatus + y) != 0) continue;
            a = static_cast<uint8_t>(Def::NorSprStatus01_Normal); // CODE_12B346
            W8(Ram::NorSpr_CurrentStatus + y, a);
            Lsr();
            W8(Ram::NorSpr_IsABossFlag + y, a);
            a = static_cast<uint8_t>(Def::SpriteID_NorSpr01_RedShyGuy);
            W8(Ram::NorSpr_SpriteID + y, a);
            a = R8(Ram::NorSpr_XPosLo + x);
            Adc(0x05);
            W8(Ram::NorSpr_XPosLo + y, a);
            a = R8(Ram::NorSpr_XPosHi + x);
            Adc(0x00);
            W8(Ram::NorSpr_XPosHi + y, a);
            W8(Ram::NorSpr_YPosLo + y, R8(Ram::NorSpr_YPosLo + x));
            a = R8(Ram::NorSpr_YPosHi + x);
            W8(Ram::NorSpr_YPosHi + y, a);
            W8(0x00, y);
            a = y;
            x = a;
            CODE_129F9D();
            a = 0xFF; // CODE_12A0A3
            W8(Ram::NorSpr_SpriteListIndex + x, a);
            x = R8(Ram::NorSpr_CurrentSlotID);
            return !Neg(x);
        }
        return false;
    }

    // SMB2U_SpawnMagicCarpet ($12C5D8): the carpet a Pidgit was riding,
    // under where it was, for $A0 frames.
    void SpawnMagicCarpet() {
        if (FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot))) {
            x = R8(0x00);
            y = R8(Ram::NorSpr_CurrentSlotID);
            a = 0x00;
            W8(Ram::NorSpr_XSpeed + x, a);
            W8(Ram::NorSpr_YSpeed + x, a);
            a = static_cast<uint8_t>(Def::SpriteID_NorSpr41_MagicCarpet);
            W8(Ram::NorSpr_SpriteID + x, a);
            a = R8(Ram::NorSpr_XPosLo + y);
            c = true;
            Sbc(0x08);
            W8(Ram::NorSpr_XPosLo + x, a);
            a = R8(Ram::NorSpr_XPosHi + y);
            Sbc(0x00);
            W8(Ram::NorSpr_XPosHi + x, a);
            a = R8(Ram::NorSpr_YPosLo + y);
            c = false;
            Adc(0x0E);
            W8(Ram::NorSpr_YPosLo + x, a);
            a = R8(Ram::NorSpr_YPosHi + y);
            Adc(0x00);
            W8(Ram::NorSpr_YPosHi + x, a);
            CODE_1299A4(); // CODE_129F81: the same instructions
            a = 0xA0;
            W8(Ram::NorSpr41_MagicCarpet_DespawnTimer + x, a);
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12C610
    }

    // =====================================================================
    // Statuses 02-09 (lines 10921-11960)
    // =====================================================================

    // SMB2U_NorSprStatus02_Dead ($12A024): falling off the screen. Once it
    // has gone (the offscreen check empties the slot), a boss opens the
    // exit (CODE_12A043), and every eighth enemy killed comes back as a
    // recovery heart.
    void NorSprStatus02_Dead() {
        CheckForSpriteToSpriteCollision();
        SubOffScreen();
        a = static_cast<uint8_t>(R8(0xD8) & 0x04);
        if (a != 0) {
            GenericSpriteGraphicsRt();
            return;
        }
        // CODE_12A03A
        a = R8(Ram::NorSpr_CurrentStatus + x);
        if (a != 0) {
            CODE_12A0A9();
            return;
        }
        a = R8(Ram::NorSpr_IsABossFlag + x);
        if (a != 0) {
            CODE_12A043();
            return;
        }
        // CODE_12A073
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr1B_Bullet) == 0) {
            CODE_12A0A9();
            return;
        }
        Inc(Ram::NorSpr_EnemiesKilledCounter);
        y = R8(Ram::NorSpr_EnemiesKilledCounter);
        if (Cmp(y, 0x08), !c) {
            CODE_12A0A9();
            return;
        }
        a = 0x00;
        W8(Ram::NorSpr_EnemiesKilledCounter, a);
        a = 0x01;
        W8(Ram::NorSpr_CurrentStatus + x, a);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a = 0x07;
        W8(Ram::NorSpr_PropertyBits046E + x, a);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr00_RecoveryHeart);
        W8(Ram::NorSpr_SpriteID + x, a);
        a = R8(Ram::NorSpr_YPosLo + x);
        Sbc(0x60); // the USA arm; the carry of CPY #$08
        W8(Ram::NorSpr_YPosLo + x, a);
        a = R8(Ram::NorSpr_YPosHi + x);
        Sbc(0x00);
        W8(Ram::NorSpr_YPosHi + x, a);
        a = 0xFF; // CODE_12A0A3
        W8(Ram::NorSpr_SpriteListIndex + x, a);
    }

    // CODE_12A043: a boss is beaten -- the sprite list stops, every enemy
    // puffs away (CODE_12BABA with A nonzero), the generator stops, the
    // world-clear music, and the slot becomes the puff at the exit.
    void CODE_12A043() {
        W8(Ram::Level_DisableReadFromSpriteListTableFlag, a);
        CODE_12BABA();
        a = 0x00; // SMB2U_GenSpr49_TurnOffGenerators
        W8(Ram::GenSpr_SpriteID, a);
        a = static_cast<uint8_t>(Def::LevelMusic_WorldClear);
        W8(Ram::Global_MusicCh1, a);
        a = R8(Ram::NorSpr_Table7E04F0 + x);
        W8(Ram::NorSpr_XPosHi + x, a);
        a = 0x80;
        W8(Ram::NorSpr_XPosLo + x, a);
        Asl();
        W8(Ram::NorSpr_YPosHi + x, a);
        a = 0xB0;
        y = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(y, Def::SpriteID_NorSpr21_Clawgrip) == 0) a = 0x70;
        W8(Ram::NorSpr_YPosLo + x, a); // CODE_12A067
        a = 0x41;
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        W8(Ram::NorSpr_PropertyBits046E + x, a);
        CODE_12B1FF(); // JMP
    }

    // CODE_12A0A9: drawn behind, then falls (CODE_12A0AE/CODE_12A0B1).
    void CODE_12A0A9() {
        AslM(Ram::NorSpr_PropertyBits0065 + x);
        c = true;
        RorM(Ram::NorSpr_PropertyBits0065 + x);
        GenericSpriteGraphicsRt(); // CODE_12A0AE
        CODE_12A0B1();
    }

    // CODE_12BABA: every normal sprite: with $00 = A nonzero, enemies (and
    // mushroom blocks and bombs) puff away, those off the screen at once;
    // with A = 0, those standing hop.
    void CODE_12BABA() {
        W8(0x00, a);
        for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot); !Neg(x); --x) { // CODE_12BABE
            a = R8(Ram::NorSpr_CurrentStatus + x);
            if (Cmp(a, Def::NorSprStatus01_Normal) != 0) continue;
            a = R8(0x00);
            if (a == 0) {
                // CODE_12BB08
                a = R8(0x5B + x);
                if (a == 0) continue;
                a = 0xD8;
                W8(Ram::NorSpr_YSpeed + x, a);
                a = static_cast<uint8_t>(R8(0x5B + x) | 0x10);
                W8(0x5B + x, a);
                continue;
            }
            a = R8(Ram::NorSpr_SpriteID + x);
            if (Cmp(a, Def::SpriteID_NorSpr39_MushroomBlock) != 0 && Cmp(a, Def::SpriteID_NorSpr37_PurpleBomb) != 0 &&
                (Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie), c)) {
                continue;
            }
            // CODE_12BAD6
            a = R8(Ram::Player_CarryingSomethingFlag);
            if (a != 0 && Cmp(x, R8(Ram::Player_CarriedSpriteIndex)) == 0) {
                a = 0x00;
                W8(Ram::Player_CarryingSomethingFlag, a);
            }
            W8(0x0E, x); // CODE_12BAE3
            CODE_12B1FF();
            x = R8(0x0E);
            a = R8(Ram::NorSpr_YPosLo + x);
            c = true;
            Sbc(R8(Ram::Global_CameraYPosLo));
            W8(0x0797, a);
            a = R8(Ram::NorSpr_YPosHi + x);
            Sbc(R8(Ram::Global_CameraYPosHi));
            W8(0x0798, a);
            if (a != 0 || (a = R8(0x0797), Cmp(a, 0xF0), c)) W8(Ram::NorSpr_CurrentStatus + x, 0x00); // CODE_12BB02
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12BB16
    }

    // SMB2U_NorSprStatus09_DrawDeadMiniFryguy ($12A0C2): the burst a mini
    // Fryguy leaves; when it ends, the last one brings Fryguy's defeat.
    void NorSprStatus09_DrawDeadMiniFryguy() {
        SubOffScreen();
        a = R8(Ram::NorSprStatus09_DrawDeadMiniFryguy_DespawnTimer + x);
        if (a == 0) {
            CODE_12A5B9();
            return;
        }
        CODE_12A0E1(); // CODE_12A0D3
        CODE_12A4A8();
    }

    // CODE_12A0E1: the burst's tile for this quarter of the timer
    // (DATA_12A0D9/DATA_12A0DD), copied for the vertical level's wrap. The
    // copy's second size byte goes to Y+1, not X (as the cartridge does).
    void CODE_12A0E1() {
        a = static_cast<uint8_t>(R8(Ram::NorSprStatus09_DrawDeadMiniFryguy_DespawnTimer + x) & 0x18);
        a = static_cast<uint8_t>(a >> 3);
        x = a;
        a = R8(kDATA_12A0D9 + x);
        if (a != 0) {
            W8(0x0712, a);
            W8(0x0713, R8(kDATA_12A0DD + x));
            uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
            W8(OAMBuffer::XDisp(0) + y16, R8(Ram::Level_SpriteTileXDispLo));
            a = R8(Ram::Level_SpriteTileYDispLo);
            c = false;
            Adc(R8(0x0713));
            W8(OAMBuffer::YDisp(0) + y16, a);
            W8(OAMBuffer::Tile(0) + y16, R8(0x0712));
            a = 0x2B;
            W8(OAMBuffer::Prop(0) + y16, a);
            y16 = static_cast<uint16_t>(y16 >> 2);
            a = 0x02;
            W8(OAMTileSizeBuffer::Slot(0) + y16, a);
            y = static_cast<uint8_t>(y16);
            a = R8(Ram::Level_SpriteTileXDispLo);
            if (Cmp(a, 0xF0), c) {
                CODE_14E483();
                const uint16_t from = R16(Ram::Level_OAMBufferIndexLo);
                const uint16_t to = R16(0x02F8);
                W8(OAMBuffer::XDisp(0) + to, R8(OAMBuffer::XDisp(0) + from));
                W8(OAMBuffer::YDisp(0) + to, R8(OAMBuffer::YDisp(0) + from));
                W8(OAMBuffer::Tile(0) + to, R8(OAMBuffer::Tile(0) + from));
                a = R8(OAMBuffer::Prop(0) + from);
                W8(OAMBuffer::Prop(0) + to, a);
                a = 0x03;
                W8(OAMTileSizeBuffer::Slot(0) + (from >> 2), a);
                --a;
                W8(OAMTileSizeBuffer::Slot(1) + (from >> 2), a);
                y = static_cast<uint8_t>(from >> 2);
            }
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12A166
    }

    // CODE_12A5B9: a mini Fryguy's burst is over: when it was the last,
    // Fryguy is beaten (the slot becomes a boss, ID $2C... +1); otherwise
    // the slot empties.
    void CODE_12A5B9() {
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr2B_MiniFryGuy) == 0 && Neg(Dec(Ram::NorSpr2A_Fryguy_RemainingMiniFryguys))) {
            Inc(Ram::NorSpr_IsABossFlag + x);
            Inc(Ram::NorSpr_SpriteID + x);
            CODE_12A043(); // A still the ID
            return;
        }
        SubOffScreen_EraseSprite(); // CODE_12A5CC
    }

    // SMB2U_NorSprStatus03_DrawCrumblingRock ($12A164): a rock breaking
    // (two frames of the $3C/$3E tiles, flipping); when done, the flash
    // off and the slot empties.
    void NorSprStatus03_DrawCrumblingRock() {
        SubOffScreen();
        a = R8(Ram::NorSprStatus03_DrawCrumblingRock_DespawnTimer + x);
        if (a == 0) {
            CODE_12A1A7();
            return;
        }
        y = a;
        a = static_cast<uint8_t>((a >> 2) & 0x01);
        W8(Ram::NorSpr_FacingDirection + x, a);
        a = 0x01;
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        W8(Ram::NorSpr_PropertyBits046E + x, a);
        a = 0x3C;
        if (Cmp(y, 0x0C), c) a = 0x3E;
        CODE_12A188();
    }

    // CODE_12A188: draw with tile set A, then the first tile's palette: $22
    // for the POW block's smoke, else palette 2.
    void CODE_12A188() {
        GenericSpriteGraphicsRt_Entry2();
        const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr3A_POWBlock) == 0) {
            a = 0x22;
        } else {
            a = static_cast<uint8_t>((R8(OAMBuffer::Prop(0) + y16) & 0xF0) | 0x04); // CODE_12A19A
        }
        W8(OAMBuffer::Prop(0) + y16, a); // CODE_12A1A1
        y = static_cast<uint8_t>(y16);
    }

    // CODE_12A1A7 / CODE_12A274: the flash off, the slot empty.
    void CODE_12A1A7() {
        a = 0x00;
        CODE_13FBC2();
        SubOffScreen_EraseSprite();
    }

    // SMB2U_NorSprStatus08_DrawPOWBlockSmoke ($12A1AC): the POW block's
    // cloud (DATA_12A1B0 by the timer's eighths, the block itself drawn
    // under it at first), a mirrored pair 12 pixels either side.
    void NorSprStatus08_DrawPOWBlockSmoke() {
        SubOffScreen();
        a = R8(Ram::NorSprStatus08_DrawPOWBlockSmoke_DespawnTimer + x);
        if (a == 0) {
            CODE_12A1A7();
            return;
        }
        const uint8_t slot = x; // PHX
        x = static_cast<uint8_t>(a >> 3);
        W8(0x0711, R8(kDATA_12A1B0 + x));
        y = x; // TXY
        x = slot; // PLX
        a = 0x01;
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        W8(Ram::NorSpr_PropertyBits046E + x, a);
        W8(Ram::NorSpr_FacingDirection + x, a);
        W8(0x02F8, R8(Ram::Level_OAMBufferIndexLo));
        a = R8(Ram::Level_OAMBufferIndexHi);
        W8(0x02F9, a);
        if (Cmp(y, 0x02) == 0) {
            a = 0xCA;
            CODE_12A188();
            CODE_14E483();
        }
        // CODE_12A1EA
        W8(0x0716, R8(Ram::NorSpr_YPosLo + x));
        W8(0x0717, R8(Ram::NorSpr_YPosHi + x));
        W8(0x070F, R8(Ram::Global_CameraYPosLo));
        W8(0x0710, R8(Ram::Global_CameraYPosHi));
        const uint16_t sx = static_cast<uint16_t>((R8(Ram::Level_SpriteTileXDispHi) << 8) | R8(Ram::Level_SpriteTileXDispLo));
        W16(0x0712, static_cast<uint16_t>(sx + 0xFFF4));
        W16(0x0714, static_cast<uint16_t>(R16(0x0712) + 0x0018));
        W16(0x0716, static_cast<uint16_t>(R16(0x0716) - R16(0x070F) + 0xFFFC));
        a = R8(0x0717); // the USA arm
        if (a == 0) {
            const uint16_t y16 = R16(0x02F8);
            W8(OAMBuffer::XDisp(0) + y16, R8(0x0712));
            W8(OAMBuffer::XDisp(1) + y16, R8(0x0714));
            a = R8(0x0716);
            W8(OAMBuffer::YDisp(0) + y16, a);
            W8(OAMBuffer::YDisp(1) + y16, a);
            a = R8(0x0711);
            W8(OAMBuffer::Tile(0) + y16, a);
            W8(OAMBuffer::Tile(1) + y16, a);
            a = 0x66;
            W8(OAMBuffer::Prop(0) + y16, a);
            a &= 0xBF;
            W8(OAMBuffer::Prop(1) + y16, a);
            W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), static_cast<uint8_t>((R8(0x0713) & 0x01) | 0x02));
            a = static_cast<uint8_t>((R8(0x0715) & 0x01) | 0x02);
            W8(OAMTileSizeBuffer::Slot(1) + (y16 >> 2), a);
            y = static_cast<uint8_t>(y16 >> 2);
        }
    }

    // SMB2U_NorSprStatus07_SinkInQuicksand ($12A276): sinking (a lifted
    // one is normal again); enemies struggle; when the timer ends, gone.
    void NorSprStatus07_SinkInQuicksand() {
        SubOffScreen();
        if (CODE_12BB1C()) return;
        a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
        if (a != 0) W8(Ram::NorSpr_HasBeenTossedTimer + x, 0x00);
        a = R8(Ram::NorSpr_IsBeingCarriedFlag + x); // CODE_12A28B
        if (a != 0) {
            a = static_cast<uint8_t>(Def::NorSprStatus01_Normal);
            W8(Ram::NorSpr_CurrentStatus + x, a);
            return;
        }
        a = R8(Ram::NorSprStatus07_SinkInQuicksand_DespawnTimer + x); // CODE_12A294
        if (a == 0) {
            CODE_12A1A7(); // CODE_12A274
            return;
        }
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie), !c) {
            Inc(0x9F + x); // CODE_12AA49
            Inc(0x9F + x);
            a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x03);
            W8(Ram::NorSpr_DisableHorizontalMovement + x, a);
            a = static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x10) >> 4);
            c = false; // LSR's last bit out: bit 3, masked off
            Adc(0x01);
            W8(Ram::NorSpr_FacingDirection + x, a);
        }
        CODE_12B4F0(); // CODE_12A2B4
        CheckForSpriteToSpriteCollision();
    }

    // CODE_12B4F0: drawn in front, falls, drawn.
    void CODE_12B4F0() {
        a = static_cast<uint8_t>((R8(Ram::NorSpr_PropertyBits0065 + x) & 0xEF) | 0x20);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        UpdateNormalSpritePosition_Y();
        GenericSpriteGraphicsRt();
    }

    // SMB2U_NorSprStatus04_Explosion ($12A2BF): a bomb's blast -- the
    // screen flash, eight frames of breaking any bombable rock around it,
    // four tiles at OAM $20-$2F, then collisions (it hurts).
    void NorSprStatus04_Explosion() {
        SubOffScreen();
        a = static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) | R8(Ram::Level_YOffscreenSpriteFlag));
        if (a != 0) {
            CODE_12A1A7(); // CODE_12A274
            return;
        }
        a = R8(Ram::NorSprStatus04_Explosion_DespawnTimer + x);
        if (a == 0) {
            CODE_12A1A7();
            return;
        }
        if ((Cmp(a, 0x1A), !c)) {
            Sbc(0x11);
            if (!Neg(a)) {
                y = a;
                CODE_12A334();
            }
        }
        a = 0x01; // CODE_12A2DF
        CODE_13FBC2();
        for (uint16_t i = 0; i < 4; ++i) { // CODE_12A2ED
            const uint16_t y16 = static_cast<uint16_t>(0x0020 + i * 4);
            a = R8(Ram::Level_SpriteTileXDispLo);
            c = false;
            Adc(R8(kDATA_12A2BE + i));
            W8(OAMBuffer::XDisp(0) + y16, a);
            a = R8(Ram::Level_SpriteTileYDispLo);
            c = false;
            Adc(R8(kDATA_12A2C2 + i));
            W8(OAMBuffer::YDisp(0) + y16, a);
            W8(OAMBuffer::Tile(0) + y16, R8(kDATA_12A2BA + i));
            a = static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x06) | 0x20);
            W8(OAMBuffer::Prop(0) + y16, a);
            a = 0x02;
            W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), a);
            y = static_cast<uint8_t>(y16 + 4);
        }
        x = R8(Ram::NorSpr_CurrentSlotID);
        CheckForSpriteToSpriteCollision(); // JMP
    }

    // CODE_12A334: the level tile at the blast's direction Y
    // (DATA_1197B6-DATA_1197D1); a bombable rock ($AB/$9D/$6D, with no
    // Layer 3 cell over it) becomes empty ($40) -- its two stripe rows to
    // VRAM -- and a crumbling-rock sprite takes its place.
    void CODE_12A334() {
        a = R8(Ram::NorSpr_XPosLo + x);
        c = false;
        Adc(R8(kDATA_1197B6 + y));
        W8(0x0C, a);
        a = R8(Ram::NorSpr_XPosHi + x);
        Adc(R8(kDATA_1197BF + y));
        W8(0x0D, a);
        if (Cmp(a, 0x0B), c) return;
        a = R8(Ram::NorSpr_YPosLo + x);
        Adc(R8(kDATA_1197C8 + y));
        a &= 0xF0;
        W8(0x0E, a);
        W8(0x0B, a);
        a = R8(Ram::NorSpr_YPosHi + x);
        Adc(R8(kDATA_1197D1 + y));
        W8(0x0F, a);
        if (Cmp(a, 0x0A), c) return;
        y = R8(Ram::Level_IsHorizontalLevelFlag);
        if (y == 0) {
            // A vertical level: the 240-pixel screen and row.
            for (int i = 0; i < 4; ++i) {
                Lsr();
                RorM(0x0E);
            }
            a = R8(0x0E);
            y = 0xFF;
            do { // CODE_12A371
                c = true;
                Sbc(0x0F);
                ++y;
            } while (c);
            W8(0x0D, y);
            Adc(0x0F);
            a = static_cast<uint8_t>(a << 4);
            W8(0x0E, a);
        }
        // CODE_12A381
        a = static_cast<uint8_t>(R8(0x0C) >> 4);
        W8(0x04, a);
        a |= R8(0x0E);
        W8(0x05, a);
        a = 0x7E;
        W8(0x09, a);
        y = 0x00;
        a = R8(Ram::Global_CameraXPosHi);
        if (Cmp(a, 0x0A) == 0) {
            W8(0x0D, y);
            W8(0x09, 0x00);
            ++y;
        }
        a = 0x10; // CODE_12A39F
        W8(0x07, a);
        W8(0x08, R8(kDATA_1197DA + y));
        y = R8(Ram::Level_CurrentSublevelOfLevel);
        a = R8(kDATA_11AB11 + y);
        c = false;
        Adc(R8(0x08));
        W8(0x08, a);
        y = R8(0x0D);
        do { // CODE_12A3B5
            a = R8(0x07);
            c = false;
            Adc(0xF0);
            W8(0x07, a);
            a = R8(0x08);
            Adc(0x00);
            W8(0x08, a);
        } while (!Neg(--y));
        W16(0x00, static_cast<uint16_t>(R16(0x07) + 0x7000));
        a = R8(0x09);
        W8(0x02, a);
        y = R8(0x05);
        a = R8(Long(0x00) + y);
        if (a != 0) return;
        a = R8(Long(0x07) + y);
        if (Cmp(a, 0xAB) != 0 && Cmp(a, 0x9D) != 0 && Cmp(a, 0x6D) != 0) return;
        // CODE_12A3EA
        a = 0x40;
        W8(Long(0x07) + y, a);
        a = static_cast<uint8_t>(((R8(0x0D) & 0x01) ^ 0x01) << 2);
        y = R8(Ram::Level_IsHorizontalLevelFlag);
        if (y == 0) a = static_cast<uint8_t>(a << 1);
        const uint8_t page = a; // PHA (CODE_12A3FB)
        W8(0x02, R8(0x0E));
        a = static_cast<uint8_t>(R8(0x0C) & 0xF0);
        W8(0x03, a);
        a = 0x08;
        W8(0x00, a);
        a = R8(0x02);
        Asl();
        RolM(0x00);
        Asl();
        RolM(0x00);
        a &= 0xE0;
        W8(0x01, a);
        x = R8(Ram::Global_StripeImageUploadIndexLo);
        a = static_cast<uint8_t>((R8(0x03) >> 3) | R8(0x01));
        W8(StripeImageUploadTable::HighByte(0) + x, a);
        c = false;
        Adc(0x20);
        W8(StripeImageUploadTable::HighByte(4) + x, a);
        a = static_cast<uint8_t>((page | R8(0x00)) & 0x0F); // PLA
        W8(StripeImageUploadTable::LowByte(0) + x, a);
        Adc(0x00);
        W8(StripeImageUploadTable::LowByte(4) + x, a);
        W16(StripeImageUploadTable::LowByte(1) + x, 0x0300);
        W16(StripeImageUploadTable::LowByte(5) + x, 0x0300);
        for (unsigned i : {2u, 3u, 6u, 7u}) W16(StripeImageUploadTable::LowByte(i) + x, 0x00BF);
        W16(Ram::Global_StripeImageUploadIndexLo, static_cast<uint16_t>(x + 0x0010));
        a = 0xFF;
        W8(StripeImageUploadTable::LowByte(8) + x, a);
        // The crumbling rock, in the first free slot.
        for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot); !Neg(x); --x) { // CODE_12A461
            if (R8(Ram::NorSpr_CurrentStatus + x) != 0) continue;
            a = static_cast<uint8_t>(R8(0x0C) & 0xF0); // CODE_12A46A
            W8(Ram::NorSpr_XPosLo + x, a);
            a = R8(0x0D);
            y = R8(Ram::Level_IsHorizontalLevelFlag);
            if (y == 0) a = y;
            W8(Ram::NorSpr_XPosHi + x, a); // CODE_12A477
            W8(Ram::NorSpr_YPosLo + x, R8(0x0B));
            a = R8(0x0F);
            W8(Ram::NorSpr_YPosHi + x, a);
            CODE_129F9F();
            a = static_cast<uint8_t>(Def::NorSprStatus03_DrawCrumblingRock); // CODE_12BA43
            W8(Ram::NorSpr_CurrentStatus + x, a);
            a = 0x18;
            W8(Ram::NorSprStatus03_DrawCrumblingRock_DespawnTimer + x, a);
            break;
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12A487
    }

    // CODE_13FBC2 ($13FBC2): the explosion's screen flash (A = 1: the
    // backdrop cycles DATA_11AB83 by the frame, the fixed colour follows
    // it) or its end (A = 0: the backdrop and fixed colour back to the
    // level's -- $04BC, or a vase's own dark tint). Not inside subspace.
    void CODE_13FBC2() {
        const uint8_t savedX = x; // PHX
        x = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (Cmp(x, 0x02) != 0) {
            uint16_t colour;
            bool fixed = true;
            if (a != 0) {
                x = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x03);
                colour = R16(kDATA_11AB83 + x);
                W16(PaletteMirror::LowByte(0), colour);
            } else {
                W16(PaletteMirror::LowByte(0), 0x0000); // CODE_13FBDF
                if (R8(Ram::Player_VaseWarpType) != 0) {
                    // CODE_13FC1C: a vase: the backdrop, and a dark tint.
                    colour = R16(0x04BC);
                    W16(PaletteMirror::LowByte(0), colour);
                    b = static_cast<uint8_t>(colour >> 8);
                    x = 0x0A;
                    a = R8(Ram::Level_CurrentLevel);
                    bool five = Cmp(a, Def::LevelID_2_3) == 0;
                    if (!five && Cmp(a, Def::LevelID_6_1) == 0) {
                        a = R8(Ram::Level_CurrentSublevelOfLevel);
                        five = Cmp(a, Def::SublevelID_6_1_SandyVase) == 0 ||
                               Cmp(a, Def::SublevelID_6_1_SandyVaseWithPhanto) == 0 ||
                               (Cmp(a, Def::SublevelID_6_1_GenericVase) == 0 && (a = R8(0x051B)) != 0);
                    }
                    if (five) x = 0x05; // CODE_13FC45
                    W8(Ram::Global_FixedColorData1Mirror, static_cast<uint8_t>(x | 0x20)); // CODE_13FC47
                    W8(Ram::Global_FixedColorData2Mirror, static_cast<uint8_t>(x | 0x40));
                    a = static_cast<uint8_t>(x | 0x80);
                    W8(Ram::Global_FixedColorData3Mirror, a);
                    fixed = false;
                } else {
                    colour = R16(0x04BC);
                }
            }
            if (fixed) {
                // CODE_13FBED: the fixed colour = the backdrop.
                W16(0x0712, colour);
                W8(Ram::Global_FixedColorData2Mirror, static_cast<uint8_t>(((colour >> 5) & 0x1F) | 0x40));
                W8(Ram::Global_FixedColorData1Mirror, static_cast<uint8_t>((colour & 0x1F) | 0x20));
                a = static_cast<uint8_t>(((R8(0x0713) >> 2) & 0x1F) | 0x80);
                W8(Ram::Global_FixedColorData3Mirror, a);
                b = 0x00;
            }
            a = 0x01; // CODE_13FC15
            W8(Ram::Global_UpdateEntirePaletteFlag, a);
        }
        x = savedX; // CODE_13FC1A
    }

    // SMB2U_NorSprStatus05_SmokePuff ($12A483): a puff of smoke; a boss's
    // puff, three frames from its end, opens the exit door.
    void NorSprStatus05_SmokePuff() {
        SubOffScreen();
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) | 0x10);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a &= 0x40;
        W8(0x0E, a);
        a = R8(Ram::NorSprStatus05_SmokePuff_DespawnTimer + x);
        if (a == 0) {
            CODE_12A5B9();
            return;
        }
        y = static_cast<uint8_t>(a >> 3); // CODE_12A49E
        a = R8(kDATA_1197DC + y);
        DrawSmokePuff();
        CODE_12A4A8();
    }

    // CODE_12A4A8: a boss's puff at timer 3 writes the light door: its
    // stripe image (page bits, the world's door tiles, horizontal or
    // vertical) and its cells in the level and Layer 3 buffers.
    void CODE_12A4A8() {
        a = R8(Ram::NorSpr_IsABossFlag + x);
        if (a == 0) return;
        a = R8(Ram::NorSprStatus05_SmokePuff_DespawnTimer + x);
        if (Cmp(a, 0x03) != 0) return;
        const uint32_t door = Ram::Level_SpawningLightDoorStripeImage;
        auto doorTiles = [&](uint8_t first) {
            a = first;
            W8(door + 0x38, a);
            W8(door + 0x42, a);
            ++a;
            W8(door + 0x4E, a);
            W8(door + 0x5C, a);
        };
        y = 0x02;
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr21_Clawgrip) == 0) {
            --y;
            doorTiles(0x49);
        }
        W8(door, y); // CODE_12A4CB
        W8(door + 0x0C, y);
        ++y;
        W8(door + 0x18, y);
        W8(door + 0x28, y);
        for (y = 0x03; !Neg(y); --y) { // CODE_12A4DA
            a = static_cast<uint8_t>(((R8(Ram::NorSpr_Table7E04F0 + x) & 0x01) << 2) ^ 0x04);
            x = R8(Ram::Level_IsHorizontalLevelFlag);
            if (x == 0) a = static_cast<uint8_t>(a << 1);
            x = R8(kDATA_11CE40 + y); // CODE_12A4E8
            a |= R8(door + x);
            W8(door + x, a);
            x = R8(Ram::NorSpr_CurrentSlotID);
        }
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a == 0) {
            doorTiles(0x52);
        } else if (a = R8(Ram::Level_CurrentWorld), Cmp(a, 0x06) == 0) { // CODE_12A50B
            doorTiles(0x4E);
        }
        a = 0x14; // CODE_12A521
        W8(Ram::Global_StripeImageToUpload, a);
        y = R8(Ram::NorSpr_Table7E04F0 + x);
        W8(0x02, 0x7E);
        a = 0x1F;
        W8(0x01, a);
        {
            const uint8_t screens = y; // PHY
            y = R8(Ram::Level_CurrentSublevelOfLevel);
            a = R8(kDATA_11AB11 + y);
            c = false;
            Adc(R8(0x01));
            W8(0x01, a);
            y = screens; // PLY
        }
        W8(0x00, 0x10);
        do { // CODE_12A541
            a = R8(0x00);
            c = false;
            Adc(0xF0);
            W8(0x00, a);
            a = R8(0x01);
            Adc(0x00);
            W8(0x01, a);
        } while (!Neg(--y));
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr21_Clawgrip) == 0) {
            a = R8(0x00);
            c = true;
            Sbc(0x40);
            W8(0x00, a);
            a = R8(0x01);
            Sbc(0x00);
            W8(0x01, a);
        }
        W8(0x05, static_cast<uint8_t>(Ram::Global_Layer3Map16Table >> 16)); // CODE_12A564
        x = R8(Ram::NorSpr_Table7E04F0 + x);
        W8(0x04, R8(kDATA_11AB25 + x));
        a = R8(kDATA_11AB1B + x);
        W8(0x03, a);
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x04) == 0) {
            a = R8(0x03);
            c = true;
            Sbc(0x40);
            W8(0x03, a);
        }
        // CODE_12A586: the door's five cells.
        static constexpr uint8_t kCell[] = {0xB8, 0xC8, 0xB9, 0xC9, 0xCA};
        static constexpr uint8_t kTile[] = {0x56, 0x56, 0x40, 0x40, 0x40};
        static constexpr uint8_t kLayer3[] = {0x00, 0x02, 0x01, 0x03, 0x01};
        for (int i = 0; i < 5; ++i) {
            y = kCell[i];
            W8(Long(0x00) + y, kTile[i]);
            a = kLayer3[i];
            W8(Long(0x03) + y, a);
        }
    }

    // SMB2U_DrawSmokePuff ($12A5CC): the puff's 16x16 frame Y (tiles
    // DATA_12A5CF and +$10 below, mirrored pairs), twice as tall with
    // $0E = $40. A (kept in $0F) is not used by the drawing.
    void DrawSmokePuff() {
        const uint8_t slot = x; // PHX
        const uint8_t arg = a;  // PHA
        W8(0x08, R8(Ram::NorSpr_XPosLo + x));
        W8(0x09, R8(Ram::NorSpr_XPosHi + x));
        W8(0x0A, R8(Ram::Global_CameraXPosLo));
        W8(0x0B, R8(Ram::Global_CameraXPosHi));
        W8(Ram::Level_XOffscreenSpriteFlags, 0x00);
        const uint16_t sx = R16(0x08), cx = R16(0x0A);
        if ((static_cast<uint16_t>(sx - cx) & 0xFF00) != 0) W8(Ram::Level_XOffscreenSpriteFlags, R8(Ram::Level_XOffscreenSpriteFlags) | 0x01);
        if ((static_cast<uint16_t>(sx + 0x0008 - cx) & 0xFF00) != 0) {
            W8(Ram::Level_XOffscreenSpriteFlags, R8(Ram::Level_XOffscreenSpriteFlags) | 0x02); // CODE_12A5FA
        }
        W8(0x0F, arg); // CODE_12A60D
        const uint8_t frame = y; // TYX
        uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        for (;;) {
            // CODE_12A61F: the USA arm (no vertical check).
            W8(0x0713, R8(Ram::Level_SpriteTileYDispLo));
            W8(0x0712, R8(kDATA_12A5CF + frame));
            CODE_12A672(y16);
            CODE_14E483(); // CODE_12A62F
            y16 = R16(0x02F8);
            a = R8(kDATA_12A5CF + frame);
            c = false;
            Adc(0x10);
            W8(0x0712, a);
            a = R8(Ram::Level_SpriteTileYDispLo);
            c = false;
            Adc(0x08);
            W8(0x0713, a);
            CODE_12A672(y16);
            CODE_14E483(); // CODE_12A650
            y16 = R16(0x02F8);
            a = static_cast<uint8_t>(R8(0x0E) ^ 0x40);
            W8(0x0E, a);
            if (a != 0) break;
            a = R8(Ram::Level_SpriteTileYDispLo);
            c = false;
            Adc(0x11);
            W8(Ram::Level_SpriteTileYDispLo, a);
        }
        y = static_cast<uint8_t>(y16); // CODE_12A66E
        x = slot;
    }

    // CODE_12A672: a mirrored pair of 8x8 tiles at OAM Y.
    void CODE_12A672(uint16_t y16) {
        a = R8(Ram::Level_SpriteTileXDispLo);
        W8(OAMBuffer::XDisp(0) + y16, a);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::XDisp(1) + y16, a);
        a = R8(0x0713);
        W8(OAMBuffer::YDisp(0) + y16, a);
        W8(OAMBuffer::YDisp(1) + y16, a);
        a = R8(0x0712);
        W8(OAMBuffer::Tile(0) + y16, a);
        W8(OAMBuffer::Tile(1) + y16, a);
        a = 0x26;
        W8(OAMBuffer::Prop(0) + y16, a);
        a |= 0x40;
        W8(OAMBuffer::Prop(1) + y16, a);
        W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) & 0x01));
        a = static_cast<uint8_t>((R8(Ram::Level_XOffscreenSpriteFlags) >> 1) & 0x01);
        W8(OAMTileSizeBuffer::Slot(1) + (y16 >> 2), a);
    }

    // SMB2U_NorSprStatus06_DrawDugUpSand ($12A6AB): sand flying up from a
    // dig; its second half is the dug-up thing's own frame.
    void NorSprStatus06_DrawDugUpSand() {
        SubOffScreen();
        a = 0x12;
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a = R8(Ram::NorSprStatus06_DrawDugUpSand_DespawnTimer + x);
        if (a == 0) {
            // CODE_12A6F4
            if (Cmp(x, R8(Ram::Player_CarriedSpriteIndex)) == 0) {
                a = 0x00;
                W8(Ram::Player_CarryingSomethingFlag, a);
            }
            SubOffScreen_EraseSprite();
            return;
        }
        a = 0xF8;
        W8(Ram::NorSpr_YSpeed + x, a);
        UpdateNormalSpritePosition_Y();
        a = 0xB2;
        y = R8(Ram::NorSprStatus06_DrawDugUpSand_DespawnTimer + x);
        if (Cmp(y, 0x10), !c) {
            a = 0x80;
            W8(Ram::NorSpr_PropertyBits046E + x, a);
            a = 0x01;
            W8(Ram::NorSpr_PropertyBits0065 + x, a);
            Asl();
            W8(Ram::NorSpr_FacingDirection + x, a);
            Inc(0x9F + x);
            Inc(0x9F + x); // CODE_12AA49
            Inc(0x9F + x);
            a = 0xB4;
        }
        GenericSpriteGraphicsRt_Entry2(); // CODE_12A6DF
        const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        a = static_cast<uint8_t>((R8(OAMBuffer::Prop(0) + y16) & 0xF0) | 0x02);
        W8(OAMBuffer::Prop(0) + y16, a);
        y = static_cast<uint8_t>(y16);
    }

    // =====================================================================
    // M3 Unit 5: 1-1's sprites
    // =====================================================================

    // SMB2U_HandleNormalSpriteLevelCollision ($12DDAB; Entry2 $12DDA7 uses
    // the second set of probe points): the sprite's $5A,x solid-side bits
    // from the level (DATA_11CAFD's probe points, DATA_11AB31's solidity
    // classes, DATA_11AB39's bits) -- above or below by its Y speed, then
    // the side it is moving toward. Standing on quicksand ($92/$93) starts
    // sinking; on a conveyor ($60/$61) a vegetable is carried along
    // (DATA_11AB2F) and anything else walks in place. X is the slot, as a
    // combined index (INX) inside.
    void HandleNormalSpriteLevelCollision() { CODE_12DDAD(0x00); }
    void HandleNormalSpriteLevelCollision_Entry2() { CODE_12DDAD(0x04); }
    void CODE_12DDAD(uint8_t set) {
        a = set;
        W8(0x07, a);
        W8(0x0B, 0x00);
        W8(0x0E, 0x00);
        // CODE_12DE5A
        ++x;
        a = R8(0x5A + x);
        W8(0x0D, a);
        a &= 0xF0;
        W8(0x5A + x, a);
        y = R8(Ram::NorSpr_PropertyBits0492 - 1 + x);
        a = R8(kDATA_11CAFD + y);
        W8(0x08, a);
        a = R8(Ram::NorSpr_YSpeed - 1 + x);
        if (Neg(a)) {
            CODE_12DE38(); // above
            Inc(0x07);
            Inc(0x08); // BNE CODE_12DE27 (never 0)
        } else {
            // CODE_12DDC5: below.
            Inc(0x07);
            Inc(0x08);
            CODE_12DE38();
            a = R8(Ram::NorSpr_SpriteID - 1 + x);
            if (Cmp(a, Def::SpriteID_NorSpr18_VaseDwellingCobrat) != 0 &&
                Cmp(a, Def::SpriteID_NorSpr19_GroundDwellingCobrat) != 0) {
                a = R8(0x00);
                c = true;
                Sbc(0x92);
                if ((Cmp(a, 0x02), !c)) {
                    // Quicksand: sink (faster in the deep tile).
                    Asl();
                    Adc(0x01);
                    W8(Ram::NorSpr_YSpeed - 1 + x, a);
                    a = static_cast<uint8_t>(Def::NorSprStatus07_SinkInQuicksand);
                    W8(Ram::NorSpr_CurrentStatus - 1 + x, a);
                    a = 0xFF;
                    W8(Ram::NorSprStatus07_SinkInQuicksand_DespawnTimer - 1 + x, a);
                }
            }
            // CODE_12DDEC
            a = R8(0x00);
            W8(0x0E, a);
            c = true;
            Sbc(0x60);
            if ((Cmp(a, 0x02), !c)) {
                y = R8(0x0438 - 1 + x);
                if (y == 0) {
                    bool walk = true;
                    y = R8(Ram::NorSpr_SpriteID - 1 + x);
                    if ((Cmp(y, Def::SpriteID_NorSpr32_SmallVeggie), c)) {
                        y = a;
                        a = R8(Ram::NorSpr_YSpeed - 1 + x);
                        if ((Cmp(a, 0x03), c)) {
                            walk = false;
                        } else if ((a = static_cast<uint8_t>(R8(0x0D) & 0x03)) != 0) {
                            walk = false;
                        } else {
                            a = R8(kDATA_11AB2F + y);
                            W8(Ram::NorSpr_XSpeed - 1 + x, a);
                            W8(0x0B, a);
                            if (a != 0) walk = false; // BNE CODE_12DE27
                        }
                    }
                    if (walk) {
                        // CODE_12DE18: the animation counter runs with or
                        // against the belt.
                        y = R8(Ram::NorSpr_XSpeed - 1 + x);
                        if (y != 0) {
                            a ^= R8(0x6E + x);
                            Lsr();
                            if (!c) {
                                Dec(0x9E + x);
                                Dec(0x9E + x);
                            }
                        }
                        Inc(0x9E + x); // CODE_12DE25
                    }
                }
            }
        }
        // CODE_12DE27: the side it moves toward.
        a = R8(Ram::NorSpr_XSpeed - 1 + x);
        c = false;
        Adc(R8(Ram::NorSpr_XSpeedOffset - 1 + x));
        if (!Neg(a)) {
            Inc(0x07);
            Inc(0x08);
        }
        CODE_12DE38(); // CODE_12DE33
        --x;
    }

    // CODE_12DE38: probe point $08; if the tile is solid for class
    // DATA_11AB31[$07], $5A,x gets DATA_11AB39[$07]. Both step on.
    void CODE_12DE38() {
        y = R8(0x08);
        CODE_13F900();
        y = R8(0x07);
        a = R8(kDATA_11AB31 + y);
        y = a;
        a = R8(0x00);
        CODE_13F99C();
        if (c) {
            y = R8(0x07);
            a = static_cast<uint8_t>(R8(kDATA_11AB39 + y) | R8(0x5A + x));
            W8(0x5A + x, a);
        }
        Inc(0x07); // CODE_12DE55
        Inc(0x08);
    }

    // SMB2U_EndSpriteProcessingIfBeingCarried ($12BA46): a carried sprite
    // is handled by ProcessCarriedSprite instead (true: the caller's
    // PLA/PLA return).
    bool EndSpriteProcessingIfBeingCarried() {
        a = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if (a == 0) return false;
        ProcessCarriedSprite();
        return true;
    }

    // The walkers ($12B4D1: Shy Guys, Tweeter, Porcupo, the Snifits): walk,
    // turn at walls, the Tweeter hops, the Snifits shoot, the blue ones turn
    // at ledges; thrown, they bounce and slow down.
    void Walker_CODE_12B4D7() {
        HandleNormalSpriteLevelCollision();
        CODE_12B4DA();
    }
    // CODE_12B4DA ($12B4D4): the walker after its level collision (Flurry
    // off the ice enters here).
    void CODE_12B4DA() {
        if (CODE_12BB1C()) return;
        a = R8(Ram::NorSpr09_BobOmb_EmergeFromVaseTimer + x);
        if (a != 0) {
            a = static_cast<uint8_t>(R8(0x5B + x) & 0x08);
            if (a != 0) {
                SubOffScreen_EraseSprite();
                return;
            }
            Dec(Ram::NorSpr09_BobOmb_EmergeFromVaseTimer + x); // CODE_12B4EB
            Inc(Ram::NorSpr09_BobOmb_WaitBeforeExplosionTimer + x);
            CODE_12B4F0();
            return;
        }
        // CODE_12B4FE: a wall ahead: turn around (a thrown one slows).
        a = static_cast<uint8_t>(R8(0x5B + x) & R8(Ram::NorSpr_FacingDirection + x));
        if (a != 0) {
            CODE_12C24E();
            a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
            if (a != 0) {
                CODE_12B641();
                CODE_12B641();
            }
        }
        Inc(0x9F + x); // CODE_12B512
        if (EndSpriteProcessingIfBeingCarried()) return;
        GenericSpriteGraphicsRt();
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr06_GreySnifit) == 0) {
            a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
            if (a == 0) W8(Ram::NorSpr_XSpeed + x, a);
        }
        CODE_12A0B1(); // CODE_12B527
        a = R8(0x5B + x);
        y = R8(Ram::NorSpr_YSpeed + x);
        if (!Neg(y)) {
            // CODE_12B594
            a &= 0x04;
            if (a != 0) {
                CODE_12B59A();
                return;
            }
        } else {
            a &= 0x08;
            if (a != 0) {
                a = 0x00;
                W8(Ram::NorSpr_YSpeed + x, a);
                return;
            }
        }
        CODE_12B539();
    }

    // CODE_12B539: in the air.
    void CODE_12B539() {
        a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
        bool dec = true;
        if (a == 0) {
            a = R8(Ram::NorSpr_SpriteID + x);
            if (Cmp(a, Def::SpriteID_NorSpr02_Tweeter) == 0) {
                dec = false;
                Dec(0x9F + x);
                a = R8(Ram::NorSpr_YSpeed + x);
                if (!Neg(a)) {
                    W8(0x9F + x, 0x00);
                } else {
                    // CODE_12B54E: flap every other (or every fourth) frame.
                    y = 0x03;
                    a = static_cast<uint8_t>(R8(Ram::NorSpr02_Tweeter_HopCounter + x) & 0x03);
                    if (a == 0) y = 0x01;
                    a = static_cast<uint8_t>(y & R8(Ram::Global_FrameCounter)); // CODE_12B558
                    if (a == 0) {
                        a = static_cast<uint8_t>(R8(0x9F + x) ^ 0x08);
                        W8(0x9F + x, a);
                    }
                }
            } else if (Cmp(a, Def::SpriteID_NorSpr06_GreySnifit) == 0) { // CODE_12B565
                a = R8(Ram::NorSpr_YSpeed + x);
                if (Cmp(a, 0xFE) == 0) {
                    a = R8(0x0587);
                    if (Neg(a)) SpawnBulletProjectile_LowPriority();
                }
            }
        }
        if (dec) Dec(0x9F + x); // CODE_12B577
        // CODE_12B579: a blue one turns at a ledge (once per fall).
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr07_BlueSnifit) != 0 && Cmp(a, Def::SpriteID_NorSpr03_BlueShyGuy) != 0) return;
        a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
        if (a != 0) return;
        a = R8(Ram::NorSpr_Table7E0477 + x);
        if (a != 0) return;
        Inc(Ram::NorSpr_Table7E0477 + x);
        CODE_12C24E(); // JMP
    }

    // CODE_12B59A: on the ground.
    void CODE_12B59A() {
        a = 0x00;
        W8(Ram::NorSpr_Table7E0477 + x, a);
        y = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(y, Def::SpriteID_NorSpr02_Tweeter) == 0) {
            a = 0x3F;
            CODE_12B62A();
            Inc(Ram::NorSpr02_Tweeter_HopCounter + x);
            y = 0xF0;
            a = static_cast<uint8_t>(R8(Ram::NorSpr02_Tweeter_HopCounter + x) & 0x03);
            if (a == 0) y = 0xE0;
            W8(Ram::NorSpr_YSpeed + x, y); // CODE_12B5B4
            UpdateNormalSpritePosition_Y(); // JMP
            return;
        }
        // CODE_12B5B9
        a = 0x1F;
        if (Cmp(y, Def::SpriteID_NorSpr09_BobOmb) == 0 || Cmp(y, Def::SpriteID_NorSpr29_Flurry) == 0) {
            CODE_12B62A();
            return;
        }
        a = 0x3F;
        if (Cmp(y, Def::SpriteID_NorSpr0D_FollowingNinji) == 0) {
            CODE_12B62A();
            return;
        }
        a = 0x7F;
        if (Cmp(y, Def::SpriteID_NorSpr05_RedSnifit) == 0 || Cmp(y, Def::SpriteID_NorSpr07_BlueSnifit) == 0) {
            CODE_12B5F3();
            return;
        }
        if (Cmp(y, Def::SpriteID_NorSpr06_GreySnifit) != 0) {
            CODE_12B62E();
            return;
        }
        a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
        if (a != 0) {
            CODE_12B62E();
            return;
        }
        // The grey Snifit faces the player and hops.
        CheckPlayerPositionRelativeToSprite();
        ++y;
        W8(Ram::NorSpr_FacingDirection + x, y);
        a = static_cast<uint8_t>(R8(0x9F + x) & 0x3F);
        if (a != 0) {
            CODE_12B5F3();
            return;
        }
        a = 0xE8;
        W8(Ram::NorSpr_YSpeed + x, a);
        UpdateNormalSpritePosition_Y(); // JMP
    }

    // CODE_12B5F3: a Snifit stops to shoot (DisableHorizontalMovement
    // counts down the pause); otherwise now and then, or when level with
    // the player.
    void CODE_12B5F3() {
        a = R8(Ram::NorSpr_DisableHorizontalMovement + x);
        if (a != 0) {
            Dec(0x9F + x);
            if (Dec(Ram::NorSpr_DisableHorizontalMovement + x) == 0) {
                SpawnBulletProjectile_LowPriority();
                CODE_12B64C(); // JMP
                return;
            }
        }
        // CODE_12B605
        a = x;
        Asl();
        Asl();
        Asl();
        Adc(R8(Ram::Global_FrameCounter));
        Asl();
        if (a == 0) {
            a = R8(Ram::NorSpr_SpriteID + x);
            if (Cmp(a, Def::SpriteID_NorSpr06_GreySnifit) == 0) {
                SpawnBulletProjectile_LowPriority();
                CODE_12B65B(); // JMP
                return;
            }
            a = R8(Ram::NorSpr_YPosLo + x); // CODE_12B61A
            c = true;
            Sbc(0x10);
            if (Cmp(a, R8(Ram::Player_YPosLo)) == 0) {
                a = 0x30;
                W8(Ram::NorSpr_DisableHorizontalMovement + x, a);
            }
        }
        a = 0x7F; // CODE_12B628
        CODE_12B62A();
    }

    // CODE_12B62A: every (A+1) frames of $9F, the walk speed is reset
    // (CODE_129F9F: toward the player); then the landing.
    void CODE_12B62A() {
        a &= R8(0x9F + x);
        if (a == 0) {
            CODE_12B649();
            return;
        }
        CODE_12B62E();
    }

    // CODE_12B62E: a thrown one bounces off the ground while falling fast
    // enough, and slows.
    void CODE_12B62E() {
        a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
        if (a == 0) {
            CODE_12B64C();
            return;
        }
        a = R8(Ram::NorSpr_YSpeed + x);
        if ((Cmp(a, 0x1A), !c)) {
            CODE_12B649();
            return;
        }
        a = 0xF0;
        CODE_12B63B();
    }
    void CODE_12B63B() {
        CODE_12B661();
        UpdateNormalSpritePosition_Y();
        CODE_12B641();
    }

    // CODE_12B641: friction on a thrown sprite (its X speed halved).
    void CODE_12B641() {
        a = R8(Ram::NorSpr_XSpeed + x);
        W8(0x00, a);
        Asl();
        RorM(Ram::NorSpr_XSpeed + x);
    }

    void CODE_12B649() {
        CODE_129F9F();
        CODE_12B64C();
    }

    // CODE_12B64C: a red Shy Guy landing from a fall resets its walk.
    void CODE_12B64C() {
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr01_RedShyGuy) == 0) {
            a = R8(Ram::NorSpr_YSpeed + x);
            if ((Cmp(a, 0x04), c)) CODE_129F9F();
        }
        CODE_12B65B();
    }

    // CODE_12B65B/CODE_12B65F/CODE_12B661: landed: drawn in front again,
    // Y speed A (0), snapped to the tile row (enemies rounded).
    void CODE_12B65B() {
        AslM(Ram::NorSpr_PropertyBits0065 + x);
        LsrM(Ram::NorSpr_PropertyBits0065 + x);
        CODE_12B65F();
    }
    void CODE_12B65F() {
        a = 0x00;
        CODE_12B661();
    }
    void CODE_12B661() {
        W8(Ram::NorSpr_YSpeed + x, a);
        a = R8(Ram::NorSpr_SpriteID + x);
        Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie);
        a = R8(Ram::NorSpr_YPosLo + x);
        if (!c) {
            Adc(0x08);
            if (c) Inc(Ram::NorSpr_YPosHi + x);
        }
        a &= 0xF0; // CODE_12B671
        W8(Ram::NorSpr_YPosLo + x, a);
    }

    // SMB2U_SpawnBulletProjectile ($12B670 high, $12B676 low): a Snifit's
    // bullet from slot X, flying its way (DATA_11982F).
    // True if it spawned (the N its callers' BMI tests is clear).
    bool SpawnBulletProjectile_HighPriority() {
        return CODE_12B67F(FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot)));
    }
    bool SpawnBulletProjectile_LowPriority() {
        return CODE_12B67F(FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03)));
    }
    bool CODE_12B67F(bool found) {
        if (!found) return false;
        y = R8(Ram::NorSpr_FacingDirection + x);
        x = R8(0x00);
        a = R8(kDATA_11982F + y);
        W8(Ram::NorSpr_XSpeed + x, a);
        a = 0x00;
        W8(Ram::NorSpr_YSpeed + x, a);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr1B_Bullet);
        W8(Ram::NorSpr_SpriteID + x, a);
        CODE_1299A4(); // CODE_129F81: the same instructions
        x = R8(Ram::NorSpr_CurrentSlotID);
        return !Neg(x);
    }

    // CODE_12AC8B ($12AC85): the default init with no walking speed (the
    // grey Snifit, the Ninjis, the Pansers, the mushrooms, the 1-up).
    void CODE_12AC8B() {
        CODE_129F9D();
        a = 0x00;
        W8(Ram::NorSpr_XSpeed + x, a);
    }

    // SMB2U_NorSpr0E_JumpingNinji_Status01 ($12B41A): stands still, and
    // every 64 frames jumps (one of DATA_11982C's heights by $9F's top
    // bits); then the walker.
    void JumpingNinji_Status01() {
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x04);
        if (a != 0) {
            a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
            if (a == 0) W8(Ram::NorSpr_XSpeed + x, a);
            // CODE_12B42D
            a = x;
            Asl();
            Asl();
            Asl();
            Adc(R8(Ram::Global_FrameCounter));
            a &= 0x3F;
            if (a == 0) {
                a = static_cast<uint8_t>(R8(0x9F + x) & 0xC0);
                Asl();
                Rol();
                Rol();
                y = a;
                a = R8(kDATA_11982C + y);
                CODE_12B466(); // BNE: the table has no 0
            }
        }
        Walker_CODE_12B4D7(); // CODE_12B471
    }

    // SMB2U_NorSpr0D_FollowingNinji_Status01 ($12B43E): jumps when the
    // player is level with it, in front and within $28 pixels.
    void FollowingNinji_Status01() {
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x04);
        if (a != 0) {
            a = R8(Ram::Player_YPosLo);
            c = false;
            Adc(0x10);
            if (Cmp(a, R8(Ram::NorSpr_YPosLo + x)) == 0) {
                CheckPlayerPositionRelativeToSprite();
                ++y;
                a = y;
                if (Cmp(a, R8(Ram::NorSpr_FacingDirection + x)) == 0) {
                    a = R8(0x0F);
                    Adc(0x28);
                    if ((Cmp(a, 0x50), !c)) {
                        a = 0xD8;
                        CODE_12B466();
                    }
                }
            }
        }
        Walker_CODE_12B4D7(); // CODE_12B471
    }

    // CODE_12B466: jump with Y speed A.
    void CODE_12B466() {
        W8(Ram::NorSpr_YSpeed + x, a);
        a = static_cast<uint8_t>(R8(0x9F + x) & 0xF0);
        W8(0x9F + x, a);
        UpdateNormalSpritePosition_Y();
    }

    // CODE_12BA55 ($12BA4F): a thrown sprite just falls (true: its PLA/PLA
    // return from the caller).
    bool CODE_12BA55() {
        a = R8(Ram::NorSpr_HasBeenTossedTimer + x);
        if (a == 0) return false;
        GenericSpriteGraphicsRt(); // CODE_12A0AE
        CODE_12A0B1();
        return true;
    }

    // CODE_12DD90: carry set if the sprite is on a climbable tile
    // (DATA_119B50) or tile $82, probing above or below by its Y speed.
    void CODE_12DD90() {
        // CODE_12DE5A
        ++x;
        a = R8(0x5A + x);
        W8(0x0D, a);
        a &= 0xF0;
        W8(0x5A + x, a);
        y = R8(Ram::NorSpr_PropertyBits0492 - 1 + x);
        a = R8(kDATA_11CAFD + y);
        y = a;
        a = R8(Ram::Player_YSpeed + x);
        if (!Neg(a)) ++y;
        CODE_12E445(); // CODE_12DD99
        if (!c) {
            a = R8(0x00);
            if (Cmp(a, 0x82) != 0) c = false;
        }
        --x; // CODE_12DDA5
    }

    // CODE_12E445: carry set if the tile at probe Y is one of DATA_119B50's
    // ten climbable tiles.
    void CODE_12E445() {
        CODE_13F900();
        a = R8(0x00);
        for (y = 0x09; !Neg(y); --y) { // CODE_12E44D
            if (Cmp(a, R8(kDATA_119B50 + y)) == 0) return;
        }
        c = false;
    }

    // SMB2U_NorSpr14_Hoopster_Status01 ($12AE5D): climbs its vine up and
    // down, turning at the vine's ends (or the screen's), twice as fast
    // with the player within 16 pixels across. Inside subspace, drawn once.
    void Hoopster_Status01() {
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (Cmp(a, 0x02) == 0) {
            a = R8(Ram::NorSpr_Table7E0702 + x);
            if (a != 0) return;
            Inc(Ram::NorSpr_Table7E0702 + x); // CODE_12AE70
            GenericSpriteGraphicsRt();
            return;
        }
        if (CODE_12BB1C()) return; // CODE_12AE76
        Inc(0x9F + x);
        if (EndSpriteProcessingIfBeingCarried()) return;
        GenericSpriteGraphicsRt();
        if (CODE_12BA55()) return;
        a = 0x00;
        W8(Ram::NorSpr_XSpeed + x, a);
        CODE_12DD90();
        y = R8(Ram::NorSpr14_Hoopster_MovementDirection + x);
        bool set = true;
        if (c) {
            a = R8(Ram::NorSpr14_Hoopster_PreventTurnAroundTimer + x);
            if (a != 0) {
                set = false;
            } else {
                // Off the screen vertically: head back toward it.
                a = R8(Ram::NorSpr_YPosLo + x);
                Cmp(a, R8(Ram::Global_CameraYPosLo));
                a = R8(Ram::NorSpr_YPosHi + x);
                Sbc(R8(Ram::Global_CameraYPosHi));
                if (a == 0) {
                    set = false;
                } else {
                    Asl();
                    Rol();
                    a &= 0x01;
                }
            }
        } else {
            // CODE_12AEA4: off the vine: turn.
            a = 0x20;
            W8(Ram::NorSpr14_Hoopster_PreventTurnAroundTimer + x, a);
            a = static_cast<uint8_t>(y ^ 0x01);
        }
        if (set) {
            W8(Ram::NorSpr14_Hoopster_MovementDirection + x, a); // CODE_12AEAB
            y = a;
        }
        a = R8(kDATA_119808 + y); // CODE_12AEAF
        W8(Ram::NorSpr_YSpeed + x, a);
        a = R8(kDATA_11980A + y);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        CheckPlayerPositionRelativeToSprite();
        a = R8(0x0F);
        Adc(0x10);
        if ((Cmp(a, 0x20), !c)) AslM(Ram::NorSpr_YSpeed + x);
        UpdateNormalSpritePosition_Y(); // CODE_12AEC6: JMP
    }

    // SMB2U_NorSpr3B_FallingLog_InitRt ($12BA59).
    void FallingLog_InitRt() {
        CODE_12AC8B();
        W8(0x0438 + x, a);
        a = R8(Ram::NorSpr_YPosLo + x);
        W8(Ram::NorSpr3B_FallingLog_InitialYPos + x, a);
    }

    // SMB2U_NorSpr3B_FallingLog_Status01 ($12BA64): rises 12 pixels out of
    // the water behind the waterfall, then falls in front of it, faster
    // every 8 frames, and starts again from the bottom of the screen;
    // flipped every 16 frames.
    void FallingLog_Status01() {
        AslM(Ram::NorSpr_PropertyBits0065 + x);
        a = R8(Ram::Global_FrameCounter);
        Asl();
        Asl();
        Asl();
        Asl();
        RorM(Ram::NorSpr_PropertyBits0065 + x);
        y = R8(Ram::NorSpr3B_FallingLog_IsInFrontOfWaterfall + x);
        if (y == 0) {
            a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) | 0x20);
            W8(Ram::NorSpr_PropertyBits0065 + x, a);
            a = R8(Ram::NorSpr3B_FallingLog_InitialYPos + x);
            c = true;
            Sbc(0x0C);
            Cmp(a, R8(Ram::NorSpr_YPosLo + x));
            a = 0xFE;
            if (c) {
                a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0xDF);
                W8(Ram::NorSpr_PropertyBits0065 + x, a);
                Inc(Ram::NorSpr3B_FallingLog_IsInFrontOfWaterfall + x);
                a = 0x04;
            }
            W8(Ram::NorSpr_YSpeed + x, a); // CODE_12BA93
        } else {
            a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x07); // CODE_12BA98
            if (a == 0) Inc(Ram::NorSpr_YSpeed + x);
        }
        UpdateNormalSpritePosition_Y(); // CODE_12BAA0
        a = R8(Ram::NorSpr_YPosLo + x);
        if ((Cmp(a, 0xF0), c)) {
            a = 0x00;
            W8(Ram::NorSpr3B_FallingLog_IsInFrontOfWaterfall + x, a);
            a = R8(Ram::NorSpr3B_FallingLog_InitialYPos + x);
            W8(Ram::NorSpr_YPosLo + x, a);
        }
        GenericSpriteGraphicsRt(); // CODE_12BAB1: JMP
    }

    // SMB2U_NorSpr36_Coin_Status01 ($12B027): the coin out of a pulled
    // pot... rises with a sound and a count, and puffs once it falls back.
    void Coin_Status01() {
        Inc(0x9F + x); // CODE_12AA49
        Inc(0x9F + x);
        a = R8(Ram::NorSpr_YSpeed + x);
        if (Cmp(a, 0xEA) == 0) {
            a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Coin);
            W8(Ram::Global_SoundCh3, a);
            Inc(Ram::Player_CurrentCoinCount);
        }
        OneUp_Status01();
    }

    // SMB2U_NorSpr40_1Up_Status01 ($12B038): while it rises it is a
    // mushroom (CODE_12B06A); falling, it puffs -- the 1-up paying a life.
    void OneUp_Status01() {
        a = R8(Ram::NorSpr_YSpeed + x);
        if (Neg(Cmp(a, 0x10))) {
            CODE_12B06A();
            return;
        }
        CODE_12B1FF();
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr40_1Up) != 0) return;
        Inc(Ram::Player_HasCollected1UpMushroom); // CODE_12B04E
        a = static_cast<uint8_t>(R8(Ram::Player_CurrentLifeCount) + 1);
        if ((Cmp(a, 0x64), c)) a = 0x63;
        W8(Ram::Player_CurrentLifeCount, a); // CODE_12B05B
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_1up);
        W8(Ram::Global_SoundCh3, a);
    }

    // SMB2U_NorSpr44_Crystal_Status01 ($12B05E): drawn a pixel lower,
    // clinging to Birdo while she holds it; then as a mushroom.
    void Crystal_Status01() {
        Inc(Ram::Level_SpriteTileYDispLo);
        if (CODE_12B214()) return;
        CODE_12B06A();
    }

    // SMB2U_NorSpr3F_Mushroom_Status01 / _NorSpr46_Stopwatch ($12B064,
    // CODE_12B06A): picked up and lifted (not ducking), it is collected:
    // the crystal opens the Hawkmouth, the 1-up jumps out, the stopwatch
    // freezes enemies, the mushroom adds a heart. Otherwise it lies about
    // like a key.
    void CODE_12B06A() {
        a = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if (Cmp(a, 0x01) != 0 || (a = R8(Ram::Player_DuckingFlag)) != 0) {
            CODE_12B0DC(); // CODE_12B074
            return;
        }
        ProcessCarriedSprite(); // CODE_12B077
        a = 0x00;
        W8(Ram::Player_CarryingSomethingFlag, a);
        W8(Ram::NorSpr_IsBeingCarriedFlag + x, a);
        CODE_12B1FF();
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr44_Crystal) == 0) {
            a = R8(Ram::NorSprXX_Hawkmouth_OpenMouthSize);
            if (a != 0) return;
            a = static_cast<uint8_t>(Def::LevelMusic_WonSlots);
            W8(Ram::Global_MusicCh1, a);
            a = 0x60;
            W8(Ram::NorSprXX_Hawkmouth_WaitBeforeOpeningMouthTimer, a);
            a = 0xA4; // the USA arm
            W8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer, a);
            Inc(Ram::NorSprXX_Hawkmouth_OpenMouthSize);
            return;
        }
        // CODE_12B0A1
        if (Cmp(a, Def::SpriteID_NorSpr40_1Up) == 0) {
            a = 0x09; // CODE_12B0C6
            W8(Ram::NorSpr_PropertyBits0065 + x, a);
        } else if (Cmp(a, Def::SpriteID_NorSpr46_Stopwatch) == 0) {
            a = 0xFF; // CODE_12B0D3
            W8(Ram::NorSpr_StopWatchTimer, a);
            return;
        } else if (Cmp(a, Def::SpriteID_NorSpr3F_Mushroom) == 0) {
            x = R8(0x79); // LDX.b $79 (slot 0's byte, as the cartridge does)
            Inc(Ram::NorSpr3F_Mushroom_CollectedMushroom1 + x);
            game_.ReportMushroom(x); // not in the cartridge: the check catalogue
            x = R8(Ram::NorSpr_CurrentSlotID);
            if (game_.options_.healthUpgrades >= 0) {
                // Not in the cartridge: Archipelago's hearts come from items;
                // the mushroom is a check, and refills the meter.
                game_.LoadCheckpointHP_CODE_14E098();
                W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_Fanfare1));
                W8(0x079B, 0x58);
                return;
            }
            // Game::Options::keepExtraHearts carries the upgrades across
            // levels, so a mushroom can arrive at the most there is (2, four
            // hearts; DATA_11CBEE has three entries). It is then a 1-up
            // mushroom (green, see Game::GreenOneUpMushroom): it refills the
            // meter and pays a life, with the 1-up's own sound and cap of 99
            // (OneUp_Status01) instead of the heart's fanfare. The cartridge
            // never gets there -- a level has two mushrooms.
            if (game_.GreenOneUpMushroom()) {
                game_.LoadCheckpointHP_CODE_14E098();
                a = static_cast<uint8_t>(R8(Ram::Player_CurrentLifeCount) + 1);
                if ((Cmp(a, 0x64), c)) a = 0x63;
                W8(Ram::Player_CurrentLifeCount, a);
                W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_1up));
                return;
            }
            Inc(Ram::Player_NumberOfHealthUpgrades);
            game_.LoadCheckpointHP_CODE_14E098();
            y = R8(Ram::Player_NumberOfHealthUpgrades);
            a = static_cast<uint8_t>(Def::LevelMusic_Fanfare1);
            W8(Ram::Global_MusicCh1, a);
            a = 0x58;
            W8(0x079B, a);
            return;
        }
        a = 0xE0; // CODE_12B0CA
        W8(Ram::NorSpr_YSpeed + x, a);
        a = static_cast<uint8_t>(Def::NorSprStatus01_Normal);
        W8(Ram::NorSpr_CurrentStatus + x, a);
    }

    // SMB2U_NorSpr3D_Key_Status01 ($12B0D3): clings to Birdo first.
    void Key_Status01() {
        if (CODE_12B214()) return;
        CODE_12B0DC();
    }

    // SMB2U_NorSpr37_PurpleBomb_Status01 ($12B0D6, CODE_12B0DC): a thrown
    // item bounces off walls and the ground (DATA_119819) and slides to a
    // stop; a bomb flashes in its last $40 frames and explodes. Then as a
    // vegetable.
    void CODE_12B0DC() {
        HandleNormalSpriteLevelCollision();
        a = R8(0x5B + x);
        const uint8_t sides = a; // PHA
        a &= R8(Ram::NorSpr_FacingDirection + x);
        if (a != 0) {
            CODE_12C24E();
            CODE_12B641();
            CODE_12B641();
            CODE_12B641();
        }
        a = static_cast<uint8_t>(sides & 0x04); // CODE_12B0F2: PLA
        if (a != 0) {
            a = R8(Ram::NorSpr_YSpeed + x);
            if ((Cmp(a, 0x09), c)) {
                y = static_cast<uint8_t>(a >> 4);
                a = R8(kDATA_119819 + y);
                CODE_12B63B();
            } else {
                CODE_12B65F(); // CODE_12B10B
                a = R8(0x0B);
                if (a == 0) W8(Ram::NorSpr_XSpeed + x, a);
            }
        }
        // CODE_12B114
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr37_PurpleBomb) == 0) {
            a = R8(0x86 + x);
            if (a == 0) {
                y = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
                if (y != 0) {
                    W8(Ram::Player_CarryingSomethingFlag, a);
                    W8(Ram::NorSpr_IsBeingCarriedFlag + x, a);
                }
                CODE_12B126();
                return;
            }
            if ((Cmp(a, 0x40), !c)) { // CODE_12B13A
                a = R8(Ram::Global_FrameCounter);
                W8(Ram::NorSpr_FlashingTimer + x, a);
            }
        }
        SmallVeggie_Status01();
    }

    // SMB2U_NorSpr32_SmallVeggie_Status01 ($12B13D, CODE_12B143): carried,
    // or falling; drawn (a bomb with its fuse).
    void SmallVeggie_Status01() {
        if (EndSpriteProcessingIfBeingCarried()) return;
        CODE_12A0B1();
        CODE_139210();
        CODE_12B14D();
    }

    // CODE_12B14D ($12B147): drawn with the tile set in $B1,x if it has one
    // (the large vegetable's size), else its own.
    void CODE_12B14D() {
        a = R8(0xB1 + x);
        if (a == 0) {
            CODE_12BDCF();
            return;
        }
        GenericSpriteGraphicsRt_Entry2(); // CODE_12B154
    }

    // CODE_12B214 ($12B20E): the key or the crystal rides on the Birdo in
    // its screen until she is beaten and falls; then it is thrown out
    // toward the player (true: its PLA/PLA return from the caller).
    // Without a Birdo, it stops looking (DontClingToBirdoFlag).
    bool CODE_12B214() {
        a = R8(Ram::NorSpr_DontClingToBirdoFlag + x);
        if (a == 0) {
            for (y = static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03); !Neg(y); --y) { // CODE_12B21A
                a = R8(Ram::NorSpr_SpriteID + y);
                if (Cmp(a, Def::SpriteID_NorSpr1C_Birdo) != 0) continue;
                // CODE_12B22B
                a = R8(Ram::NorSpr_XPosHi + y);
                if (Cmp(a, R8(Ram::NorSpr_XPosHi + x)) != 0) break;
                a = R8(Ram::NorSpr1C_Birdo_FinalHitTimer + y);
                if (Neg(a)) {
                    a = 0x00;
                    W8(Ram::NorSpr1C_Birdo_FinalHitTimer + y, a);
                }
                // CODE_12B23C
                a = (R8(Ram::NorSpr_FacingDirection + y) == 0x01) ? 0x08 : 0xF8;
                Cmp(R8(Ram::NorSpr_FacingDirection + y), 0x01);
                W8(Ram::NorSpr_XSpeed + x, a);
                a = R8(Ram::NorSpr_CurrentStatus + y);
                if (Cmp(a, Def::NorSprStatus02_Dead) == 0) {
                    a = R8(Ram::NorSpr_YSpeed + y);
                    if (!Neg(a) && (Cmp(a, 0x12), c)) break;
                }
                // CODE_12B25C: sit on her.
                W8(Ram::NorSpr_XPosLo + x, R8(Ram::NorSpr_XPosLo + y));
                a = R8(Ram::NorSpr_YPosLo + y);
                Adc(0x00);
                W8(Ram::NorSpr_YPosLo + x, a);
                CheckPlayerPositionRelativeToSprite();
                a = R8(kDATA_11981D + y);
                W8(Ram::NorSpr_XSpeed + x, a);
                a = 0xE0;
                W8(Ram::NorSpr_YSpeed + x, a);
                a = 0x07; // PLA / PLA
                W8(Ram::NorSpr_PropertyBits046E + x, a);
                return true;
            }
        }
        // CODE_12B224
        a = 0x01;
        W8(Ram::NorSpr_DontClingToBirdoFlag + x, a);
        CODE_1299A4(); // CODE_129F81: JMP
        return false;
    }

    // SMB2U_NorSpr45_Star_Status01 ($12AC11): floats up, swaying, flashing.
    void Star_Status01() {
        a = 0xFC; // the USA arm
        W8(Ram::NorSpr_YSpeed + x, a);
        y = 0xF8;
        a = R8(Ram::Global_FrameCounter);
        W8(Ram::NorSpr_FlashingTimer + x, a);
        if (Neg(a)) y = 0x08;
        W8(Ram::NorSpr_XSpeed + x, y); // CODE_12AC26
        GenericSpriteGraphicsRt();      // CODE_12A0AE
        CODE_12A0B1();
    }

    // SMB2U_NorSprXX_Beezo_Status01 ($12B46E): flies straight, diving at
    // first (its Y speed winds down every other frame).
    void Beezo_Status01() {
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (Cmp(a, 0x02) == 0) return;
        if (CODE_12BB1C()) return; // CODE_12B47C
        GenericSpriteGraphicsRt();
        Inc(0x9F + x);
        if (CODE_12BA55()) return;
        Inc(0x9F + x); // CODE_12AA49
        Inc(0x9F + x);
        if (EndSpriteProcessingIfBeingCarried()) return;
        a = R8(Ram::NorSpr_YSpeed + x);
        if (a == 0) {
            UpdateNormalSpritePosition_X(); // CODE_12B4A3
            CODE_12B49D();
            return;
        }
        if (Neg(a)) W8(Ram::NorSpr_HasBeenTossedTimer + x, a);
        a = R8(Ram::Global_FrameCounter); // CODE_12B496
        Lsr();
        if (c) Dec(Ram::NorSpr_YSpeed + x);
        CODE_12B49D();
    }
    void CODE_12B49D() {
        UpdateNormalSpritePosition_X();
        UpdateNormalSpritePosition_Y();
    }

    // SMB2U_NorSpr00_RecoveryHeart_Status01 ($12AEC3): floats up, swaying;
    // gone once off the screen vertically (the USA arm).
    void RecoveryHeart_Status01() {
        a = R8(Ram::Level_YOffscreenSpriteFlag);
        if (a != 0) {
            SubOffScreen_EraseSprite();
            return;
        }
        y = 0xFC; // CODE_12AED0
        a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x20);
        if (a != 0) y = 0x04;
        W8(Ram::NorSpr_XSpeed + x, y); // CODE_12AEDA
        a = 0xF8;
        W8(Ram::NorSpr_YSpeed + x, a);
        CODE_12B49D();
        CODE_12AEE3();
    }

    // CODE_12AEE3 ($12AEDD): the heart's two 8x8 tiles, flickering between
    // palettes every 32 frames.
    void CODE_12AEE3() {
        a = static_cast<uint8_t>((R8(Ram::Level_XOffscreenSpriteFlags) & 0x08) | R8(Ram::Level_YOffscreenSpriteFlag));
        if (a != 0) return;
        const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        a = R8(Ram::Level_SpriteTileXDispLo);
        W8(OAMBuffer::XDisp(0) + y16, a);
        W8(OAMBuffer::XDisp(1) + y16, a);
        a = R8(Ram::Level_SpriteTileYDispLo);
        W8(OAMBuffer::YDisp(0) + y16, a);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::YDisp(1) + y16, a);
        W8(OAMBuffer::Tile(0) + y16, 0x8A);
        a = 0x9A;
        W8(OAMBuffer::Tile(1) + y16, a);
        a = static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x20) ^ 0x20);
        Asl();
        a |= 0x22;
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        a = 0x00;
        W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), a);
        W8(OAMTileSizeBuffer::Slot(1) + (y16 >> 2), a);
        y = static_cast<uint8_t>(y16);
    }

    // SMB2U_NorSpr3E_Potion_Status01 ($12B151): thrown, it bounces off
    // walls; landing, any other door puffs away and it becomes a door on
    // the tile above (a puff instead on a DATA_119BAE tile), with a puff
    // beside it. Not on a vertical level (the door is erased) or off the
    // screen's top on a horizontal one.
    void Potion_Status01() {
        if (EndSpriteProcessingIfBeingCarried()) return;
        HandleNormalSpriteLevelCollision();
        a = R8(0x5B + x);
        const uint8_t sides = a; // PHA
        a &= 0x03;
        if (a != 0) {
            CODE_12C24E();
            CODE_12B641();
            CODE_12B641();
        }
        a = static_cast<uint8_t>(sides & 0x04); // CODE_12B16D: PLA
        if (a == 0) {
            SmallVeggie_Status01(); // CODE_12B143
            return;
        }
        CODE_12B65F();
        {
            const uint8_t slot = x; // PHX
            for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot); !Neg(x); --x) { // CODE_12B178
                a = R8(Ram::NorSpr_CurrentStatus + x);
                if (Cmp(a, Def::NorSprStatus01_Normal) != 0) continue;
                a = R8(Ram::NorSpr_SpriteID + x);
                if (Cmp(a, Def::SpriteID_NorSpr3C_Door) != 0) continue;
                CODE_12B1FF(); // leaves X = the current slot, and the loop goes on from there
            }
            x = slot; // PLX
        }
        a = R8(Ram::NorSpr_XPosLo + x);
        Adc(0x07);
        a &= 0xF0;
        W8(Ram::NorSpr_XPosLo + x, a);
        a = R8(Ram::NorSpr_XPosHi + x);
        Adc(0x00);
        W8(Ram::NorSpr_XPosHi + x, a);
        HandleNormalSpriteLevelCollision(); // PHX / PLX
        a = R8(Ram::NorSpr_YPosLo + x);
        c = true;
        Sbc(0x10);
        W8(Ram::NorSpr_YPosLo + x, a);
        if ((Cmp(a, 0xE0), c) && R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
            SubOffScreen_EraseSprite();
            return;
        }
        // CODE_12B1B1
        a = 0x10;
        W8(0x0453 + x, a);
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_MagicShoot);
        W8(Ram::Global_SoundCh1, a);
        Inc(0xB1 + x);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr3C_Door);
        W8(Ram::NorSpr_SpriteID + x, a);
        {
            const uint8_t slot = x; // PHX
            bool puff = false;
            for (x = 0x05; !Neg(x); --x) { // CODE_12B1C4
                a = R8(kDATA_119BAE + x);
                if (Cmp(a, R8(0x00)) == 0) {
                    puff = true;
                    break;
                }
            }
            x = slot; // PLX
            if (puff) {
                a = static_cast<uint8_t>(Def::NorSprStatus05_SmokePuff); // CODE_12B1D2
                W8(Ram::NorSpr_CurrentStatus + x, a);
            }
        }
        CODE_1299A4(); // CODE_12B1D8 -> CODE_129F81: the same instructions
        a = 0x10;
        W8(Ram::NorSpr3C_Door_UnusedRAM7E0594, a);
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a == 0) SubOffScreen_EraseSprite();
        // CODE_12B1E7: the puff beside it.
        if (!FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) return;
        y = R8(0x00);
        W8(Ram::NorSpr_XPosLo + y, R8(Ram::NorSpr_XPosLo + x));
        a = R8(Ram::NorSpr_XPosHi + x);
        W8(Ram::NorSpr_XPosHi + y, a);
        a = 0x41;
        W8(Ram::NorSpr_PropertyBits0065 + y, a);
        a = y;
        x = a;
        CODE_12B1FF();
    }

    // SMB2U_NorSpr3C_Door_Status01 ($12B7BA): a potion's door (or the
    // subspace one back): the subspace timer throwing the player out,
    // opening as the player enters (its right half swinging, drawn at OAM
    // $1D8/$1E0 or $0040 once through), and when it shuts behind the
    // player, into or out of subspace -- or the teleport.
    void Door_Status01() {
        a = 0x04;
        W8(Ram::NorSpr_PropertyBits0489 + x, a);
        a = 0x02;
        W8(Ram::NorSpr_FacingDirection + x, a);
        y = R8(Ram::NorSpr3C_Door_WaitBeforeBeingKickedOutOfSubspaceTimer);
        if (y != 0 && (a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x03)) == 0 &&
            (y = R8(Ram::Player_CurrentState), Cmp(y, Def::PlayerState07_Dead) != 0) &&
            (a = R8(Ram::Level_OrangeDoorAnimationFrameCounter)) == 0 &&
            Dec(Ram::NorSpr3C_Door_WaitBeforeBeingKickedOutOfSubspaceTimer) == 0) {
            W8(Ram::Player_InsideGenericVaseOrSubspaceFlag, a);
            game_.ClearSpriteSlots_CODE_14E35A();
            x = R8(Ram::NorSpr_CurrentSlotID); // JMP CODE_12B8DF
            return;
        }
        // CODE_12B7EE
        a = R8(0x0453 + x);
        if (a != 0) return; // CODE_12B7BF
        a = R8(Ram::NorSpr3C_Door_DespawnTimer);
        if (a != 0 && Dec(Ram::NorSpr3C_Door_DespawnTimer) == 0) {
            CODE_12B1FF(); // JMP
            return;
        }
        // CODE_12B800
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) | 0x40);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        y = R8(Ram::Level_OrangeDoorAnimationFrameCounter);
        a = R8(kDATA_11983C + y);
        y = 0x00;
        Asl();
        if (c) {
            ++y;
            W8(Ram::NorSpr_FacingDirection + x, y);
        }
        // CODE_12B814: the swinging half.
        a = R8(Ram::Level_OrangeDoorAnimationFrameCounter);
        if (a != 0) {
            y = 0xF8;
            a = R8(Ram::Level_OrangeDoorAnimationFrameCounter);
            if ((Cmp(a, 0x09), c)) y = 0xD8;
            W8(Ram::Level_OAMBufferIndexLo, y); // CODE_12B824
            y = 0x01;
            W8(Ram::Level_OAMBufferIndexHi, y);
            W8(0x02F8, R8(Ram::Level_OAMBufferIndexLo));
            W8(0x02F9, R8(Ram::Level_OAMBufferIndexHi));
            a = 0x78;
            GenericSpriteGraphicsRt_Entry2();
            const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
            a = R8(OAMBuffer::XDisp(0) + y16);
            W8(OAMBuffer::XDisp(1) + y16, a);
            y = static_cast<uint8_t>(y16);
        }
        // CODE_12B84A
        y = 0xE0;
        a = R8(Ram::Level_OAMBufferIndexLo);
        if (Cmp(a, 0xD8) != 0) y = 0xD8;
        W8(Ram::Level_OAMBufferIndexLo, y); // CODE_12B855
        y = 0x01;
        W8(Ram::Level_OAMBufferIndexHi, y);
        a = R8(Ram::Level_OrangeDoorAnimationFrameCounter);
        if ((Cmp(a, 0x19), c)) {
            if (Cmp(a, 0x30) == 0) {
                a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Door2);
                W8(Ram::Global_SoundCh3, a);
            }
            y = 0x40; // CODE_12B86D
            W8(Ram::Level_OAMBufferIndexLo, y);
            W8(Ram::Level_OAMBufferIndexHi, 0x00);
        }
        // CODE_12B875
        a = 0x74;
        y = R8(Ram::NorSpr3C_Door_IsLockedFlag + x);
        if (y != 0) a = 0x7C;
        CODE_12B90A(); // CODE_12B87E
        x = R8(Ram::Level_OrangeDoorAnimationFrameCounter);
        if (x != 0) {
            Inc(Ram::Level_OrangeDoorAnimationFrameCounter);
            y = R8(Ram::Level_OAMBufferIndexLo);
            a = R8(kDATA_11983C + x);
            if (!Neg(a)) {
                const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
                c = false;
                Adc(R8(OAMBuffer::XDisp(0) + y16));
                for (unsigned k = 0; k < 4; ++k) W8(OAMBuffer::XDisp(k) + y16, a);
                y = static_cast<uint8_t>(y16);
                if (Cmp(x, 0x30) == 0) {
                    // Shut: every door sprite goes, and the player is
                    // through.
                    W8(Ram::Level_OrangeDoorAnimationFrameCounter, 0x00);
                    for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot); !Neg(x); --x) { // CODE_12B8B1
                        a = R8(Ram::NorSpr_SpriteID + x);
                        if (Cmp(a, Def::SpriteID_NorSpr3C_Door) != 0) continue;
                        W8(Ram::NorSpr_SpriteID + x, 0x00);
                        W8(Ram::NorSpr_CurrentStatus + x, 0x00);
                        y = R8(Ram::NorSpr_SpriteListIndex + x);
                        if (Neg(y)) continue;
                        a = static_cast<uint8_t>(List(y) & 0x7F);
                        SetList(y, a);
                    }
                    x = R8(Ram::NorSpr_CurrentSlotID);
                    a = R8(Ram::Player_EntranceTypeToUse);
                    if (Cmp(a, 0x01) == 0) {
                        Inc(Ram::Player_TeleportFlag);
                    } else {
                        a = static_cast<uint8_t>(R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) ^ 0x02); // CODE_12B8D7
                        W8(Ram::Player_InsideGenericVaseOrSubspaceFlag, a);
                    }
                }
            }
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12B8DF
    }

    // CODE_12B90A: the door's eight 8x8 tiles (DATA_12B8E2, or the locked
    // door's DATA_12B8EA with its palettes), each tile's X bit 8 its own.
    void CODE_12B90A() {
        a &= 0x08;
        W8(0x00, a);
        uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        W8(0x02, 0x07);
        for (uint16_t k = 0;; ++k) { // CODE_12B91A
            W8(0x04, R8(Ram::Level_SpriteTileXDispLo));
            W8(0x05, R8(Ram::Level_SpriteTileXDispHi));
            const uint16_t sx = static_cast<uint16_t>(R8(kDATA_12B8F2 + k) + R16(0x04));
            W16(0x04, (sx & 0xFF00) ? 0x0100 : 0x0000);
            a = R8(kDATA_12B8F2 + k);
            c = false;
            Adc(R8(Ram::Level_SpriteTileXDispLo));
            W8(OAMBuffer::XDisp(0) + y16, a);
            a = R8(kDATA_12B8FA + k);
            c = false;
            Adc(R8(Ram::Level_SpriteTileYDispLo));
            W8(OAMBuffer::YDisp(0) + y16, a);
            uint8_t tile;
            if (R8(0x00) == 0) {
                tile = R8(kDATA_12B8E2 + k);
                a = 0x22;
            } else {
                tile = R8(kDATA_12B8EA + k); // CODE_12B961
                a = R8(kDATA_12B902 + k);
            }
            W8(OAMBuffer::Prop(0) + y16, a); // CODE_12B96A
            a = tile;
            W8(OAMBuffer::Tile(0) + y16, a);
            a = R8(0x05);
            W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), a);
            y16 = static_cast<uint16_t>(y16 + 4); // CODE_12B980
            x = static_cast<uint8_t>(k + 1);
            if (Neg(Dec(0x02))) break;
        }
        y = static_cast<uint8_t>(y16);
    }

    // SMB2U_NorSpr39_MushroomBlock_Status01 / _NorSpr3A_POWBlock ($12B717):
    // carried, or lying still; thrown, it snaps to the tile column against
    // a wall, bounces off the ground once, and lands: a POW shakes the
    // screen, a mushroom block turns back into its tile.
    void MushroomBlock_Status01() {
        // CODE_12B721
        if (EndSpriteProcessingIfBeingCarried()) return;
        GenericSpriteGraphicsRt(); // CODE_12B72A
        a = R8(Ram::NorSpr_SpriteID + x);
        if ((Cmp(a, Def::SpriteID_NorSpr3A_POWBlock), c)) {
            HandleNormalSpriteLevelCollision(); // CODE_12B738
        } else {
            HandleNormalSpriteLevelCollision_Entry2();
        }
        a = R8(Ram::NorSpr_HasBeenTossedTimer + x); // CODE_12B73B
        if (a == 0) return;
        CODE_12A0B1();
        a = R8(0x5B + x); // PLA / PLA: out of the status routine after this
        const uint8_t sides = a;
        a &= 0x03;
        if (a != 0) {
            a = 0x00;
            W8(Ram::NorSpr_XSpeed + x, a);
            a = R8(Ram::NorSpr_XPosLo + x);
            Adc(0x08);
            a &= 0xF0;
            W8(Ram::NorSpr_XPosLo + x, a);
            a = R8(Ram::Level_IsHorizontalLevelFlag);
            if (a != 0) {
                a = R8(Ram::NorSpr_XPosHi + x);
                Adc(0x00);
                W8(Ram::NorSpr_XPosHi + x, a);
            }
        }
        a = sides; // CODE_12B762: PLA
        y = R8(Ram::NorSpr_YSpeed + x);
        if (Neg(y)) return;
        a &= 0x04;
        if (a == 0) return;
        a = R8(0x0E);
        if (Cmp(a, 0x26) == 0) {
            a = R8(Ram::NorSpr_XSpeed + x);
            if (a != 0) {
                a = 0x14;
                CODE_12B661(); // JMP
                return;
            }
        }
        // CODE_12B77A
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr3A_POWBlock) == 0) {
            a = 0x20;
            W8(Ram::Level_ShakeLayer1Timer, a);
            a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_BulletShoot);
            W8(Ram::Global_SoundCh3, a);
            a = static_cast<uint8_t>(Def::NorSprStatus08_DrawPOWBlockSmoke);
            W8(Ram::NorSpr_CurrentStatus + x, a); // CODE_12BA45
            a = 0x18;
            W8(Ram::NorSprStatus03_DrawCrumblingRock_DespawnTimer + x, a);
            return;
        }
        // CODE_12B78F
        a = R8(Ram::NorSpr_YSpeed + x);
        if ((Cmp(a, 0x16), c)) {
            CODE_12B65F(); // CODE_12B7AB
            a = 0xF5;
            CODE_12B63B(); // JMP
            return;
        }
        a = R8(Ram::NorSpr_XSpeed + x);
        if (Neg(a)) a = static_cast<uint8_t>((a ^ 0xFF) + 1);
        if ((Cmp(a, 0x30), c)) { // CODE_12B79C
            a = Neg(R8(Ram::NorSpr_XSpeed + x)) ? 0xD1 : 0x2F;
            W8(Ram::NorSpr_XSpeed + x, a); // CODE_12B7A8
            return;
        }
        CODE_12B65F(); // CODE_12B7B3
        a = R8(Ram::NorSpr39_MushroomBlock_TileToTurnInto + x);
        game_.WriteTileAtSprite_CODE_13FA0D();
        SubOffScreen_EraseSprite(); // JMP
    }

    // SMB2U_NorSpr3D_Key_InitRt ($12ABAA): a second key, or one for a door
    // already unlocked, is not spawned.
    void Key_InitRt() {
        for (y = static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03); !Neg(y); --y) { // CODE_12ABB2
            a = R8(Ram::NorSpr_CurrentStatus + y);
            if (a == 0 || Cmp(y, R8(Ram::NorSpr_CurrentSlotID)) == 0) continue;
            a = R8(Ram::NorSpr_SpriteID + y);
            if (Cmp(a, Def::SpriteID_NorSpr3D_Key) == 0) {
                SubOffScreen_EraseSprite(); // CODE_12ABCD
                return;
            }
        }
        a = R8(Ram::Player_HasUnlockedDoor);
        if (a != 0) {
            SubOffScreen_EraseSprite();
            return;
        }
        CODE_12AC8B(); // CODE_12ABCA
    }

    // SMB2U_NorSpr44_Crystal_InitRt / _Star / _Stopwatch ($12ABCA): not
    // a second crystal, nor one once the Hawkmouth has opened.
    void Crystal_InitRt() {
        for (y = static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03); !Neg(y); --y) { // CODE_12ABD2
            a = R8(Ram::NorSpr_CurrentStatus + y);
            if (a == 0 || Cmp(y, R8(Ram::NorSpr_CurrentSlotID)) == 0) continue;
            a = R8(Ram::NorSpr_SpriteID + y);
            if (Cmp(a, Def::SpriteID_NorSpr44_Crystal) == 0) {
                SubOffScreen_EraseSprite();
                return;
            }
        }
        a = R8(Ram::NorSprXX_Hawkmouth_OpenMouthSize);
        if (a != 0) {
            SubOffScreen_EraseSprite();
            return;
        }
        CODE_12AC8B();
    }

    // SMB2U_NorSpr13_Trouter_InitRt ($12AE10): centred on its tile, its
    // jump height from its row.
    void Trouter_InitRt() {
        CODE_12AC8B();
        a = R8(Ram::NorSpr_XPosLo + x);
        Adc(0x08);
        W8(Ram::NorSpr_XPosLo + x, a);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_YPosLo + x) >> 4);
        W8(Ram::NorSpr13_Trouter_YSpeedIndex + x, a);
        a = 0x80;
        W8(Ram::NorSpr13_Trouter_WaitBeforeJumping + x, a);
    }

    // SMB2U_NorSpr13_Trouter_Status01 ($12AE26): leaps out of the water
    // (DATA_1197FA by its row), upside down on the way down, and waits
    // below the waterline (DATA_119806) before the next.
    void Trouter_Status01() {
        if (CODE_12BB1C()) return;
        Inc(0x9F + x);
        if (CODE_12BA55()) return;
        if (EndSpriteProcessingIfBeingCarried()) return;
        a = 0x09;
        y = R8(Ram::NorSpr_YSpeed + x);
        if (!Neg(y)) a = 0x89;
        W8(Ram::NorSpr_PropertyBits0065 + x, a); // CODE_12AE3F
        y = R8(Ram::Level_IsHorizontalLevelFlag);
        a = R8(Ram::NorSpr_YPosLo + x);
        if ((Cmp(a, R8(kDATA_119806 + y)), c)) {
            y = R8(Ram::NorSpr13_Trouter_WaitBeforeJumping + x);
            if (y != 0) return; // CODE_12AE2B
            W8(Ram::NorSpr_YPosLo + x, a);
            y = R8(Ram::NorSpr13_Trouter_YSpeedIndex + x);
            a = R8(kDATA_1197FA + y);
            W8(Ram::NorSpr_YSpeed + x, a);
            a = 0xC0;
            W8(Ram::NorSpr13_Trouter_WaitBeforeJumping + x, a);
        }
        CODE_12B49D(); // CODE_12AE5B
        Inc(Ram::NorSpr_YSpeed + x);
        GenericSpriteGraphicsRt(); // JMP
    }

    // SMB2U_NorSpr1C_Birdo_InitRt ($12AF2D): her type by her X in the
    // screen ($A0 eggs, $B0 eggs and fire, else fire), three hits.
    void Birdo_InitRt() {
        CODE_129F9D();
        a = 0xFF;
        W8(Ram::NorSpr1C_Birdo_FinalHitTimer + x, a);
        y = 0x00;
        a = R8(Ram::NorSpr_XPosLo + x);
        if (Cmp(a, 0xA0) != 0) {
            ++y;
            if (Cmp(a, 0xB0) != 0) ++y;
        }
        a = y; // CODE_12AF49
        W8(Ram::NorSpr1C_Birdo_BirdoType + x, a);
        a = R8(kDATA_11980C + y);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a = 0x02;
        W8(0x0465 + x, a);
        a = R8(Ram::NorSpr_XPosHi + x); // CODE_12AF56
        W8(Ram::NorSpr_Table7E04F0 + x, a);
    }

    // SMB2U_NorSpr1C_Birdo_Status01 ($12AF56): faces the player, hops now
    // and then, paces, and spits (an egg or fire by her type); her last hit
    // flashes her for $11 frames before she falls.
    void Birdo_Status01() {
        a = R8(Ram::NorSpr1C_Birdo_FinalHitTimer + x);
        if (!Neg(a)) {
            if (a == 0) {
                // CODE_12AF75
                a = static_cast<uint8_t>(R8(0x5B + x) & 0x10);
                if (a != 0) {
                    a = 0x11;
                    W8(Ram::NorSpr_FlashingTimer + x, a);
                    W8(Ram::NorSpr1C_Birdo_FinalHitTimer + x, a);
                    CODE_12AF83();
                    return;
                }
            } else {
                a = Dec(Ram::NorSpr1C_Birdo_FinalHitTimer + x);
                if (a != 0) {
                    CODE_12AF83();
                    return;
                }
                a = static_cast<uint8_t>(R8(0x5B + x) | 0x10);
                W8(0x5B + x, a);
                CODE_12BB1C();
                return;
            }
        }
        // CODE_12AF8C
        if (CODE_12BB1C()) return;
        HandleNormalSpriteLevelCollision();
        a = 0x00;
        W8(Ram::NorSpr_XSpeed + x, a);
        CheckPlayerPositionRelativeToSprite();
        ++y;
        W8(Ram::NorSpr_FacingDirection + x, y);
        GenericSpriteGraphicsRt();
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x04);
        if (a == 0) {
            CODE_12A0B9(); // CODE_12AFE1
            return;
        }
        CODE_12B65F();
        a = R8(Ram::Global_FrameCounter);
        if (a == 0) {
            a = 0xE0;
            W8(Ram::NorSpr_YSpeed + x, a);
            CODE_12A0B9();
            return;
        }
        y = R8(Ram::NorSpr1C_Birdo_BirdoType + x); // CODE_12AFB2
        a = static_cast<uint8_t>(R8(kDATA_119811 + y) & R8(Ram::Global_FrameCounter));
        if (a == 0) {
            a = static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) & 0x0C);
            if (a == 0) {
                a = 0x1C;
                W8(Ram::NorSpr1C_Birdo_SpitEggTimer + x, a);
            }
        }
        y = R8(Ram::NorSpr1C_Birdo_SpitEggTimer + x); // CODE_12AFC5
        if (y != 0) {
            // CODE_12AFE4: spit on the timer's 8.
            if (Cmp(y, 0x08) == 0) {
                a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_YoshiSpit);
                W8(Ram::Global_SoundCh1, a);
                if (SpawnBulletProjectile_HighPriority()) {
                    CODE_12AFF0(); // ends in CODE_12B013's JMP CODE_12B02A (the draw)
                    return;
                }
            }
            GenericSpriteGraphicsRt(); // CODE_12B02A: JMP
            return;
        }
        Inc(Ram::NorSpr1C_Birdo_MovementTimer + x);
        a = static_cast<uint8_t>(R8(Ram::NorSpr1C_Birdo_MovementTimer + x) & 0x40);
        if (a == 0) {
            GenericSpriteGraphicsRt();
            return;
        }
        Inc(0x9F + x); // CODE_12AA49
        Inc(0x9F + x);
        a = 0x0A;
        y = R8(Ram::NorSpr1C_Birdo_MovementTimer + x);
        if (!Neg(y)) a = 0xF6;
        W8(Ram::NorSpr_XSpeed + x, a); // CODE_12AFDC
        UpdateNormalSpritePosition_X(); // JMP
    }

    // CODE_12AF83: turn about and draw.
    void CODE_12AF83() {
        a = static_cast<uint8_t>(R8(Ram::NorSpr_FacingDirection + x) ^ 0x03);
        W8(Ram::NorSpr_FacingDirection + x, a);
        GenericSpriteGraphicsRt(); // JMP CODE_12B02A
    }

    // CODE_12AFF0: what she spat (in slot $00) becomes fire (type 2; type
    // 1 by chance, DATA_119814 by her HP) or an egg, at her mouth.
    void CODE_12AFF0() {
        y = R8(0x0465 + x);
        a = R8(Ram::NorSpr1C_Birdo_BirdoType + x);
        x = R8(0x00);
        bool fire = false;
        if (Cmp(a, 0x02) == 0) {
            fire = true;
        } else if (Cmp(a, 0x01) == 0) {
            a = static_cast<uint8_t>(R8(0x0587) & 0x1F);
            fire = (Cmp(a, R8(kDATA_119814 + y)), !c);
        }
        if (fire) {
            Inc(Ram::NorSpr20_Fireball_DisableGravity + x); // CODE_12B00B
            a = static_cast<uint8_t>(Def::SpriteID_NorSpr20_Fireball);
        } else {
            a = static_cast<uint8_t>(Def::SpriteID_NorSpr1E_BirdoEgg); // CODE_12B011
        }
        CODE_12B013(); // (SpritesM4C.inc; the Autobomb spits through it too)
    }

    // CODE_12A0B9 ($12A0B2): CODE_12A0B1 without the X move.
    void CODE_12A0B9() {
        UpdateNormalSpritePosition_Y();
        a = R8(Ram::NorSpr_YSpeed + x);
        if (!Neg(a) && (Cmp(a, 0x3E), c)) return;
        Inc(Ram::NorSpr_YSpeed + x);
        Inc(Ram::NorSpr_YSpeed + x);
    }

    // CODE_12BBA6 ($12BBA0): Birdo's draw -- her body (the spitting and
    // flashing frames, or tumbling when beaten), then her bow, one 16x16
    // tile at the first free OAM pair from $120 (CODE_13FC5B), placed by
    // her frame and facing.
    void Birdo_CODE_12BBA6() {
        a = R8(Ram::NorSpr_CurrentStatus + x);
        if (Cmp(a, Def::NorSprStatus01_Normal) == 0) {
            a = R8(Ram::NorSpr_FlashingTimer + x);
            if (a != 0) {
                a = 0x68;
                CODE_12BC0E();
                return;
            }
            a = R8(Ram::NorSpr1C_Birdo_SpitEggTimer + x); // CODE_12BC08
            if (a != 0) {
                a = 0x60;
                CODE_12BC0E();
                return;
            }
            CODE_12BDCF(); // CODE_12BC15
            a = 0x00;
            CODE_12BC2B();
            return;
        }
        // CODE_12BBB5: beaten.
        y = 0x02;
        a = R8(Ram::NorSpr_XSpeed + x);
        if (Neg(a)) --y;
        W8(Ram::NorSpr_FacingDirection + x, y); // CODE_12BBBC
        a = R8(Ram::NorSpr_YSpeed + x);
        if (Neg(a) || (Cmp(a, 0x18), !c)) {
            a = static_cast<uint8_t>((R8(Ram::NorSpr_PropertyBits0065 + x) & 0x3F) | 0x40); // CODE_12BBC2
            W8(Ram::NorSpr_PropertyBits0065 + x, a);
        } else {
            a = static_cast<uint8_t>(R8(Ram::NorSpr_FacingDirection + x) ^ 0x03);
            W8(Ram::NorSpr_FacingDirection + x, a);
            a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) | 0x80);
            W8(Ram::NorSpr_PropertyBits0065 + x, a);
        }
        y = 0x00; // CODE_12BBDC
        a = R8(Ram::NorSpr1C_Birdo_FinalHitTimer + x);
        if (!Neg(a)) {
            a = R8(Ram::NorSpr_YSpeed + x);
            if (Neg(a)) {
                if ((Cmp(a, 0xF8), c)) ++y;
            } else if ((Cmp(a, 0x18), !c)) { // CODE_12BBEE
                ++y;
                if ((Cmp(a, 0x08), c)) {
                    ++y;
                    if ((Cmp(a, 0x10), c)) ++y;
                }
            }
        }
        // CODE_12BBFD
        a = R8(kDATA_12BBA2 + y);
        W8(0x9F + x, 0x00);
        CODE_12BC0E();
    }
    void CODE_12BC0E() {
        const uint8_t set = a; // PHA
        GenericSpriteGraphicsRt_Entry2();
        a = set; // PLA
        CODE_12BC2B();
    }

    // CODE_12BC2B: the bow for body frame A (0, $60 or other).
    void CODE_12BC2B() {
        y = 0x00;
        if (Cmp(a, 0x00) != 0) {
            ++y;
            if (Cmp(a, 0x60) != 0) ++y;
        }
        const uint8_t frame = y; // CODE_12BC37: PHY
        a = static_cast<uint8_t>(R8(Ram::NorSpr_FacingDirection + x) & 0x01);
        Lsr();
        Ror();
        Ror();
        W8(0x0712, a);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0x80);
        W8(0x0713, a);
        CODE_13FC5B();
        y = frame; // PLY
        a = R8(Ram::Level_YOffscreenSpriteFlag); // the USA arm
        if (a != 0) return;
        // CODE_12BC53
        x = y;
        uint8_t k = x;
        if (R8(0x0713) != 0) k = static_cast<uint8_t>(k + 3);
        a = R8(kCODE_12BC1F + k); // CODE_12BC5F
        c = false;
        Adc(R8(Ram::Level_SpriteTileYDispLo));
        W8(0x00, a);
        k = x;
        if (R8(0x0712) != 0) k = static_cast<uint8_t>(k + 3);
        uint16_t dx = R8(kDATA_12BC25 + k); // CODE_12BC75
        if (dx >= 0x0080) dx |= 0xFF00;
        W16(0x0716, dx);
        const uint16_t sx = static_cast<uint16_t>(((R8(Ram::Level_SpriteTileXDispHi) << 8) | R8(Ram::Level_SpriteTileXDispLo)) + dx);
        if (sx >= 0x0180 && sx < 0xFF80) {
            x = R8(Ram::NorSpr_CurrentSlotID); // PLX / CODE_12BCEA
            return;
        }
        W8(0x01, static_cast<uint8_t>(sx)); // CODE_12BCA5
        W8(0x02, static_cast<uint8_t>(sx >> 8));
        W8(0x0714, R8(kDATA_12BC1C + x));
        const uint16_t y16 = R16(0x02F8);
        W8(OAMBuffer::XDisp(0) + y16, R8(0x01));
        W8(OAMBuffer::YDisp(0) + y16, R8(0x00));
        W8(OAMBuffer::Tile(0) + y16, R8(0x0714));
        a = static_cast<uint8_t>(R8(0x0713) | R8(0x0712) | 0x2A);
        W8(OAMBuffer::Prop(0) + y16, a);
        a = static_cast<uint8_t>((R8(0x02) != 0 ? 0x01 : 0x00) | 0x02);
        W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), a);
        y = static_cast<uint8_t>(y16 >> 2);
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12BCEA
    }

    // CODE_13FC5B ($13FC5B): $02F8 = the first free OAM pair from $120 (or
    // $1C0).
    void CODE_13FC5B() {
        uint16_t y16 = 0x0120;
        while (y16 != 0x01C0) { // CODE_13FC60
            if (R8(OAMBuffer::YDisp(0) + y16) == 0xF0 && R8(OAMBuffer::YDisp(1) + y16) == 0xF0) break;
            y16 = static_cast<uint16_t>(y16 + 4);
        }
        W16(0x02F8, y16); // CODE_13FC81
        y = static_cast<uint8_t>(y16);
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // SMB2U_NorSpr1B_Bullet_Status01 / _NorSpr1E_BirdoEgg ($12B2F3): flies
    // straight; hitting a wall it bounces back (a bullet dies); once it
    // has hit something or been thrown, it falls.
    void Bullet_Status01() {
        HandleNormalSpriteLevelCollision();
        CODE_12B2FC();
    }
    void CODE_12B2FC() {
        if (CODE_12BB1C()) return;
        if (EndSpriteProcessingIfBeingCarried()) return;
        a = static_cast<uint8_t>(R8(Ram::NorSprXX_StraightEnemyProjectile_HasHitWall + x) |
                                 R8(Ram::NorSpr_HasBeenTossedTimer + x));
        if (a != 0) {
            GenericSpriteGraphicsRt(); // CODE_12A0AE
            CODE_12A0B1();
            return;
        }
        a = R8(Ram::NorSpr_YSpeed + x); // CODE_12B30C
        if (Neg(a)) W8(Ram::NorSprXX_StraightEnemyProjectile_HasHitWall + x, a);
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x03); // CODE_12B312
        if (a != 0) {
            W8(Ram::NorSprXX_StraightEnemyProjectile_HasHitWall + x, a);
            a = R8(Ram::NorSpr_SpriteID + x);
            if (Cmp(a, Def::SpriteID_NorSpr1B_Bullet) == 0) {
                a = static_cast<uint8_t>(Def::NorSprStatus02_Dead);
                W8(Ram::NorSpr_CurrentStatus + x, a);
                Inc(Ram::NorSpr_YPosLo + x);
                Inc(Ram::NorSpr_YPosLo + x);
            }
            CODE_12C24E(); // CODE_12B328
            CODE_12B641();
            CODE_12B641();
        }
        UpdateNormalSpritePosition_X(); // CODE_12B331
        GenericSpriteGraphicsRt(); // JMP
    }

    // SMB2U_NorSpr42/43_Hawkmouth_InitRt ($12AC78): two pixels up, its
    // mouth's hitbox (entry $0B) shut.
    void Hawkmouth_InitRt() {
        Dec(Ram::NorSpr_YPosLo + x);
        Dec(Ram::NorSpr_YPosLo + x);
        y = 0x01;
        W8(0x111F, y);
        ++y;
        W8(0x110B, y);
        CODE_12AC8B();
    }

    // SMB2U_NorSprXX_Hawkmouth_Status01 ($12AC8D): with the crystal taken
    // it opens (the mouth hitbox growing every fourth frame); the player
    // standing in front of the open mouth, empty-handed, is swallowed; once
    // shut again, the level ends (or the teleport, after world 6's...).
    void Hawkmouth_Status01() {
        a = R8(Ram::Level_XOffscreenSpriteFlags);
        if (a != 0) {
            CODE_12AD36();
            return;
        }
        a = R8(Ram::NorSprXX_Hawkmouth_WaitBeforeOpeningMouthTimer); // CODE_12AC9A
        if (a != 0) {
            if (Dec(Ram::NorSprXX_Hawkmouth_WaitBeforeOpeningMouthTimer) != 0) {
                CODE_12AD36();
                return;
            }
            a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_HawkmouthOpen);
            W8(Ram::Global_SoundCh1, a);
        }
        // CODE_12ACA9
        a = R8(Ram::NorSprXX_Hawkmouth_CloseMouthFlag);
        if (a != 0) {
            if (Dec(Ram::NorSprXX_Hawkmouth_OpenMouthSize) != 0) {
                CODE_12AD36();
                return;
            }
            a = 0x00;
            W8(Ram::NorSprXX_Hawkmouth_CloseMouthFlag, a);
            a = 0x01;
            W8(Ram::Player_EntranceTypeToUse, a);
            a = 0x01;
            CODE_12AD47();
            a = 0xF0;
            W8(OAMBuffer::YDisp(0x20), a);
            W8(OAMBuffer::YDisp(0x21), a);
            y = R8(0x0629);
            a = R8(Ram::Level_CurrentWorld);
            if (Cmp(a, 0x06) == 0) ++y;
            if ((Cmp(y, 0x02), c)) { // CODE_12ACD5
                Inc(Ram::Player_TeleportFlag);
                return;
            }
            a = 0x03; // CODE_12ACDD
            W8(Ram::Level_ExitLevelAction, a);
            return;
        }
        // CODE_12ACE3
        a = R8(Ram::NorSprXX_Hawkmouth_OpenMouthSize);
        if (a == 0) {
            CODE_12AD36();
            return;
        }
        if (Cmp(a, 0x30) != 0) {
            a = static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) & 0x04);
            if (a == 0) {
                Inc(Ram::NorSprXX_Hawkmouth_OpenMouthSize);
                a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x03);
                if (a == 0) {
                    Dec(0x111F);
                    Inc(0x110B);
                }
            }
            CODE_12AD36(); // CODE_12AD01
            return;
        }
        // CODE_12AD04: wide open: swallow a player standing in it.
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x40);
        if (a != 0) {
            a = R8(Ram::NorSpr_YPosLo + x);
            if ((Cmp(a, R8(Ram::Player_YPosLo)), !c)) {
                a = static_cast<uint8_t>(R8(0x5A) & 0x04);
                if (a != 0) {
                    a = R8(Ram::Player_CarryingSomethingFlag);
                    if (a == 0) {
                        a = static_cast<uint8_t>(Def::PlayerState06_InHawkmouth);
                        W8(Ram::Player_CurrentState, a);
                        a = 0x30;
                        W8(Ram::Player_InHawkmouthTimer, a);
                        a = 0xFC; // the USA arm
                        W8(Ram::Player_YSpeed, a);
                        a = static_cast<uint8_t>(Def::LevelMusic_MusicFade);
                        W8(Ram::Global_MusicCh1, a);
                        W8(0x0547, a);
                        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_HawkmouthClose);
                        W8(Ram::Global_SoundCh1, a);
                        Inc(Ram::NorSprXX_Hawkmouth_CloseMouthFlag);
                    }
                }
            }
        }
        CODE_12AD36();
    }

    // CODE_12AD36 ($12AD30; also the left-facing one's draw): the head
    // raised by half the mouth's opening.
    void CODE_12AD36() {
        a = R8(Ram::Level_YOffscreenSpriteFlag); // the USA arm
        if (a != 0) {
            x = R8(Ram::NorSpr_CurrentSlotID); // BRL CODE_12AE13
            return;
        }
        a = R8(Ram::NorSpr_SpriteID + x);
        c = true;
        Sbc(static_cast<uint8_t>(Def::SpriteID_NorSpr42_RightFacingHawkmouth - 1));
        W8(Ram::NorSpr_FacingDirection + x, a);
        a = R8(Ram::NorSprXX_Hawkmouth_OpenMouthSize);
        CODE_12AD47();
    }

    // CODE_12AD47: draw with the mouth open A ($07): the head (tile set $8C
    // shut, $90 open) at OAM $60 while open or closing, then the lower
    // jaw's two rows (tile sets $98, or $94 at OAM $68 while open), and the
    // left-facing one's back half at OAM $38.
    void CODE_12AD47() {
        W8(0x07, a);
        a = static_cast<uint8_t>(a >> 2);
        a ^= 0xFF;
        c = true;
        Adc(R8(Ram::Level_SpriteTileYDispLo));
        W8(Ram::Level_SpriteTileYDispLo, a);
        a = R8(0x07);
        if (a != 0 || (a = R8(Ram::NorSprXX_Hawkmouth_CloseMouthFlag)) != 0) {
            y = 0x60; // CODE_12AD5D
            W8(Ram::Level_OAMBufferIndexLo, y);
            W8(0x02F8, y);
            W8(Ram::Level_OAMBufferIndexHi, 0x00);
            W8(0x02F9, 0x00);
        }
        a = 0x8C; // CODE_12AD6B
        y = R8(0x07);
        if (y != 0) a = 0x90;
        GenericSpriteGraphicsRt_Entry2(); // CODE_12AD73
        // The USA arm.
        a = R8(0x07);
        y = a;
        Lsr();
        c = false;
        Adc(R8(Ram::Level_SpriteTileYDispLo));
        Adc(0x08);
        if (Cmp(y, 0x00) == 0) Adc(0x07); // CPY sets the carry
        W8(0x00, a); // CODE_12AD86
        CODE_14E483();
        x = 0x98;
        a = R8(0x07);
        if (a != 0 || (a = R8(Ram::NorSprXX_Hawkmouth_CloseMouthFlag)) != 0) {
            y = 0x68; // CODE_12AD97
            W8(0x02F8, y);
            W8(0x02F9, 0x00);
            x = 0x94;
        }
        CODE_12C041(); // CODE_12ADA1
        CODE_12C041();
        x = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr2D_HawkmouthBoss) == 0) return;
        a = R8(Ram::NorSpr_FacingDirection + x);
        if (Cmp(a, 0x01) == 0) return;
        // The left-facing one's back half, 16 pixels right.
        W8(0x0714, R8(Ram::NorSpr_YPosLo + x));
        W8(0x0715, R8(Ram::NorSpr_YPosHi + x));
        W8(0x0716, R8(Ram::Global_CameraYPosLo));
        W8(0x0717, R8(Ram::Global_CameraYPosHi));
        const uint16_t sx = static_cast<uint16_t>(((R8(Ram::Level_SpriteTileXDispHi) << 8) | R8(Ram::Level_SpriteTileXDispLo)) + 0x0010);
        W16(0x0712, sx);
        a = static_cast<uint8_t>(R16(0x0714) - R16(0x0716) + 0x000A);
        W8(Ram::Level_SpriteTileYDispLo, a);
        W8(Ram::Level_SpriteTileXDispLo, R8(0x0712));
        a = R8(0x0713);
        W8(Ram::Level_SpriteTileXDispHi, a);
        a = static_cast<uint8_t>((a & 0x01) << 3);
        W8(Ram::Level_XOffscreenSpriteFlags, a);
        const uint8_t props = R8(Ram::NorSpr_PropertyBits0065 + x); // PHA
        a = static_cast<uint8_t>(props | 0x20);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a = 0x38;
        W8(Ram::Level_OAMBufferIndexLo, a);
        W8(Ram::Level_OAMBufferIndexHi, 0x00);
        a = 0x78;
        GenericSpriteGraphicsRt_Entry2();
        a = props; // PLA
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12AE13
    }

    // SMB2U_NorSpr35_KoopaShell_Status01 ($12B9E9): kicked (thrown), it
    // slides along the ground at DATA_11986C's speed, spinning (DATA_12B9EB
    // by the frame), and breaks into a puff against a wall.
    void KoopaShell_Status01() {
        HandleNormalSpriteLevelCollision();
        if (EndSpriteProcessingIfBeingCarried()) return;
        a = 0x01;
        W8(Ram::NorSpr_Table7E0D00 + x, a);
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x03);
        if (a != 0) {
            CODE_12BA00(); // JMP
            return;
        }
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x04); // CODE_12BA08
        if (a != 0) CODE_12B65F();
        // CODE_12BA11: drawn facing right, flipped every fourth step.
        const uint8_t facing = R8(Ram::NorSpr_FacingDirection + x); // PHA
        const uint8_t slot = x;                                      // PHX
        a = 0x02;
        W8(Ram::NorSpr_FacingDirection + x, a);
        a = static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x0C) >> 2);
        x = a;
        if (Cmp(x, 0x03) == 0) {
            x = R8(Ram::NorSpr_CurrentSlotID);
            a = static_cast<uint8_t>(R8(Ram::NorSpr_FacingDirection + x) ^ 0x03);
            W8(Ram::NorSpr_FacingDirection + x, a);
            x = 0x03; // PLX
        }
        a = R8(kDATA_12B9EB + x); // CODE_12BA2E
        x = slot; // PLX
        GenericSpriteGraphicsRt_Entry2();
        a = facing; // PLA
        W8(Ram::NorSpr_FacingDirection + x, a);
        y = a;
        a = R8(kDATA_11986C + y);
        W8(Ram::NorSpr_XSpeed + x, a);
        CODE_12A0B1(); // JMP
    }

    // SMB2U_ProcessCarriedSprite ($12B692): a carried sprite faces the
    // player's way and sits on the player's head (DATA_119832 lifts it
    // while ducking, the $1F00/$1F0E rows by the lift stage in
    // $IsBeingCarriedFlag); a lifted enemy animates and is drawn behind
    // ($0065 bit 7). Then the draw.
    void ProcessCarriedSprite() {
        a = static_cast<uint8_t>(R8(Ram::Player_FacingDirection) ^ 0x01);
        y = static_cast<uint8_t>(a + 1);
        W8(Ram::NorSpr_FacingDirection + x, y);
        W8(Ram::NorSpr_XPosLo + x, R8(Ram::Player_XPosLo));
        a = R8(Ram::Player_XPosHi);
        W8(Ram::NorSpr_XPosHi + x, a);
        a = R8(Ram::Player_YPosHi);
        W8(0x07, a);
        a = R8(Ram::Player_YPosLo);
        y = R8(Ram::NorSpr_PropertyBits0489 + x);
        if (Cmp(y, 0x03) != 0 && Cmp(y, 0x02) != 0) {
            Sbc(0x0E); // the carry of CPY #$02
            if (!c) Dec(0x07);
        }
        // CODE_12B6BF
        y = R8(Ram::Player_BasePose);
        Cmp(y, 0x04);
        const bool ducking = y == 0x04;
        c = false;
        if (ducking) {
            y = R8(0x06C2);
            Cmp(y, 0x01);
            y = R8(Ram::Player_CharacterGFXSet);
            if (c) y = static_cast<uint8_t>(y + 4);
            Adc(R8(kDATA_119832 + y)); // CODE_12B6D3
        }
        // CODE_12B6D6
        const bool saved = c; // PHP
        y = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        c = false;
        x = R8(0x06C2);
        if (x != 0) y = static_cast<uint8_t>(y + 7);
        Adc(R8(0x1F00 - 1 + y)); // CODE_12B6E6
        x = R8(Ram::NorSpr_CurrentSlotID);
        W8(Ram::NorSpr_YPosLo + x, a);
        a = R8(0x07);
        Adc(R8(0x1F0E - 1 + y));
        c = saved; // PLP
        Adc(0x00);
        W8(Ram::NorSpr_YPosHi + x, a);
        // Not in the cartridge: an SMB3 guest player holds it where SMB3
        // holds a carried sprite (Game::GuestCarrySpot) -- in front of him,
        // at his hands. While SMB2U's lift is still rising, it comes up from
        // the ground there and stops at his hands, not over his head.
        if (int gx = 0, gy = 0; game_.GuestCarrySpot(gx, gy)) {
            const int lifted = static_cast<int16_t>(R8(Ram::NorSpr_YPosLo + x) | (R8(Ram::NorSpr_YPosHi + x) << 8));
            const int toY = std::max(lifted, gy);
            W8(Ram::NorSpr_XPosLo + x, static_cast<uint8_t>(gx));
            W8(Ram::NorSpr_XPosHi + x, static_cast<uint8_t>(gx >> 8));
            W8(Ram::NorSpr_YPosLo + x, static_cast<uint8_t>(toY));
            W8(Ram::NorSpr_YPosHi + x, static_cast<uint8_t>(toY >> 8));
        }
        y = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if ((Cmp(y, 0x05), !c)) {
            a = R8(Ram::NorSpr_SpriteID + x);
            if (Cmp(a, Def::SpriteID_NorSpr22_ClawgripRock) != 0 && (Cmp(a, Def::SpriteID_NorSpr32_SmallVeggie), !c)) {
                a = R8(0x0438 + x);
                if (a == 0) Inc(0x9F + x);
                AslM(Ram::NorSpr_PropertyBits0065 + x); // CODE_12B70E
                c = true;
                RorM(Ram::NorSpr_PropertyBits0065 + x);
            }
        }
        CODE_12BB66(); // CODE_12B713
        CODE_139210();
        GenericSpriteGraphicsRt(); // JMP
    }

    // CODE_139210 ($139210): a purple bomb's fuse spark (three frames, a
    // $0714 step every fourth frame), one 8x8 tile ahead of it -- skipped
    // more than $80 off the screen or off it vertically.
    void CODE_139210() {
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr37_PurpleBomb) != 0) return;
        a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x03);
        if (a == 0) Inc(0x9F + x);
        a = R8(0x9F + x); // CODE_13921E
        if (Cmp(a, 0x03), c) {
            a = 0x00;
            W8(0x9F + x, 0x00);
        }
        W8(0x0714, a); // CODE_139228
        W8(0x0712, R8(Ram::Level_SpriteTileXDispLo));
        a = R8(Ram::Level_SpriteTileXDispHi);
        W8(0x0713, a);
        const uint16_t sx = R16(0x0712);
        if ((sx & 0x8000) ? sx < 0xFF80 : sx >= 0x0180) return; // CODE_139252
        a = R8(Ram::Level_YOffscreenSpriteFlag); // CODE_13924C
        if (a != 0) return;
        // CODE_139255
        x = static_cast<uint8_t>((R8(Ram::NorSpr_FacingDirection + x) - 1) << 1);
        W16(0x0712, static_cast<uint16_t>(R16(kDATA_13920C + x) + R16(0x0712)));
        x = R8(0x0714);
        W8(0x0716, R8(kDATA_139209 + x));
        const uint16_t y16 = static_cast<uint16_t>(R16(Ram::Level_OAMBufferIndexLo) + 0x0004);
        W8(OAMBuffer::XDisp(0) + y16, R8(0x0712));
        a = R8(Ram::Level_SpriteTileYDispLo);
        c = false;
        Adc(0xFB);
        W8(OAMBuffer::YDisp(0) + y16, a);
        W8(OAMBuffer::Tile(0) + y16, R8(0x0716));
        a = 0x24;
        W8(OAMBuffer::Prop(0) + y16, a);
        y = static_cast<uint8_t>(y16 >> 2);
        a = R8(0x0713);
        if (Neg(a)) a = static_cast<uint8_t>((a ^ 0xFF) + 1);
        a &= 0x01; // CODE_1392A9
        W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), a);
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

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
        // REP #$20: 128 words. (Not in the cartridge: a pack level's lists
        // are in its own bank, Game::LevelDataBank; $02 keeps the cartridge's.)
        const uint32_t src = (Long(0x00) & 0xFFFF) | (static_cast<uint32_t>(game_.LevelDataBank()) << 16);
        uint16_t v = 0;
        for (unsigned i = 0; i < 0x100; i += 2) {
            v = R16(src + i);
            W16(Ram::Level_SpriteListData + i, v);
        }
        y = 0x00;
        a = static_cast<uint8_t>(v);
        b = static_cast<uint8_t>(v >> 8);
    }

    // M4's sprites, one file per group (world 1's enemies, the world 1-2
    // bosses and world 2, worlds 3-4, the late bosses).
#include "Games/SMB2U/SpritesM4A.inc"
#include "Games/SMB2U/SpritesM4B.inc"
#include "Games/SMB2U/SpritesM4C.inc"
#include "Games/SMB2U/SpritesM4D.inc"
};

void Game::Sprites_CODE_129B00() {
    SpriteEngine engine(*this, bus_, &cpu_);
    engine.Frame();
    for (uint32_t routine : engine.stubs) {
        char name[64];
        std::snprintf(name, sizeof name, "sprite routine $%06X", routine);
        Stub(name, "M3 Unit 4b/5");
    }
}

// Not in the cartridge: another game's attack on slot `slot` -- a guest
// player's fireball, hammer or tail, a guest enemy's kicked shell -- hits it
// as a thrown thing would: only a sprite in its normal status, not carried,
// thrown or knocked out, that takes part in sprite collisions ($046E bit 2
// clear, OtherTakesPart), and below the vegetables -- CODE_12E091 and
// CODE_12E28A spare $32 and up (the vegetables, shells, POW, logs, potions,
// keys, mushroom blocks, Birdo's crystal and the items). Every enemy and boss
// but Wart, whom only a vegetable in his open mouth hurts (CODE_12E266).
bool Game::GuestCanHitSlot(uint8_t slot) const {
    if (slot > Def::MaxNormalSpriteSlot || R8(Ram::NorSpr_CurrentStatus + slot) != Def::NorSprStatus01_Normal ||
        R8(Ram::NorSpr_IsBeingCarriedFlag + slot) != 0 || R8(Ram::NorSpr_HasBeenTossedTimer + slot) != 0 ||
        (R8(0x005B + slot) & 0x10) != 0 || (R8(Ram::NorSpr_PropertyBits046E + slot) & 0x04) != 0) {
        return false;
    }
    const uint8_t id = R8(Ram::NorSpr_SpriteID + slot);
    return id < Def::SpriteID_NorSpr32_SmallVeggie && id != Def::SpriteID_NorSpr2C_Wart;
}

void Game::GuestHitSlot(uint8_t slot) {
    SpriteEngine(*this, bus_, &cpu_).GuestHit(slot);
}

void Game::GuestSpawnSlot(uint8_t slot, uint8_t id, uint16_t x, uint16_t y) {
    SpriteEngine(*this, bus_, &cpu_).GuestSpawn(slot, id, x, y);
}

void Game::GuestRunSprites() {
    guestOamOwner_.fill(0xFF);
    guestMode_ = true;
    Sprites_CODE_129B00();
    guestMode_ = false;
}

void Game::GuestDamagePlayer() {
    SpriteEngine(*this, bus_, &cpu_).GuestDamagePlayer();
}

void Game::BufferSpriteListData() {
    SpriteEngine(*this, bus_, &cpu_).BufferSpriteList();
}

} // namespace Games::SMB2U
