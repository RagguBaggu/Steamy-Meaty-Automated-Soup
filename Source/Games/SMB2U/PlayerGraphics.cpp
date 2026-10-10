// SMB2U's player graphics and HUD (M3 Unit 3): the player's two OAM
// entries and which 16x16 tiles the VBlank uploads for them (CODE_14E57C,
// feeding CODE_138B2A), the star/hurt flashing and power-jump palettes,
// the four level palette animations (candle flames, Giant Phanto's room,
// ice crystals, the Layer 3 stars), the health counter with the POW's
// layer shake, and 6-3's Bob-omb door drawn over its cave.
//
// Register level (RegisterMachine.h), like the other M3 units; checked per
// frame by Tools/Smb2uIndex/frame_check.py with these routines off its
// STUBS list.
//
// Line numbers are Routine_Macros_SMB2U.asm's; addresses are SMAS (USA)'s
// from Tools/Smb2uIndex/labels.json. Tables in bank $13 ($13DF00-$13E4FF)
// and bank $14 ($14E4E4-$14E57B) are manifest entries; bank $11's are in
// SMB2U_Bank11Data; bank $15's four door tables are transcribed.

#include "Games/SMB2U/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB2U/RegisterMachine.h"

namespace Games::SMB2U {

namespace {

// SMB2U_PlayerTilePointerTables ($14E4E4): the head/body rows of every pose
// (DATA_14E4E4 top, DATA_14E52C bottom) and the four characters' offsets
// into bank $2F (DATA_14E574).
constexpr uint32_t kDATA_14E4E4 = 0x14E4E4;
constexpr uint32_t kDATA_14E52C = 0x14E52C;
constexpr uint32_t kDATA_14E574 = 0x14E574;
constexpr uint32_t kDATA_11CC03 = 0x11CC03; // per pose: head row offsets
constexpr uint32_t kDATA_11CC1B = 0x11CC1B; // the hurt flicker's masks
// SMB2U_Bank13PaletteAnimData ($13DF00-$13E4FF).
constexpr uint32_t kDATA_13DF02 = 0x13DF02; // flashing: four long pointers
constexpr uint32_t kDATA_13DFB7 = 0x13DFB7; // power-jump flash: 16 long pointers
constexpr uint32_t kDATA_13E135 = 0x13E135; // candle flame, three colours by step
constexpr uint32_t kDATA_13E13D = 0x13E13D;
constexpr uint32_t kDATA_13E145 = 0x13E145;
constexpr uint32_t kDATA_13E14D = 0x13E14D; // and its eight-step sequence
constexpr uint32_t kDATA_13E193 = 0x13E193; // Giant Phanto's room, three colours by step
constexpr uint32_t kDATA_13E1B1 = 0x13E1B1; // and each step's length
constexpr uint32_t kDATA_13E282 = 0x13E282; // ice crystals, 15 colours by step
constexpr uint32_t kDATA_13E3EA = 0x13E3EA; // and each step's offset
constexpr uint32_t kDATA_13E4E0 = 0x13E4E0; // the Layer 3 stars, four colours by step

class GraphicsEngine : RegisterMachine {
public:
    GraphicsEngine(Soup::Bus& bus, Regs* shared) : RegisterMachine(bus, "PlayerGraphics", shared) {}

    void DrawPlayerSprite() { SMB2U_DrawPlayerSprite(); }
    void DrawHealthCounter() { SMB2U_DrawHealthCounter(); }
    void DrawHearts() { CODE_13FB47(); }
    void CandleFlame() { BufferCandleFlamePaletteAnimationData(); }
    void GiantPhanto() { BufferGiantPhantoBGPaletteAnimationData(); }
    void IceCrystal() { BufferIceCrystalBGPaletteAnimationData(); }
    void Layer3Star() { BufferLayer3StarBGPaletteAnimationData(); }
    void BobOmbDoor() { DrawStationaryBobOmbDoor(); }

private:
    // =====================================================================
    // The player's draw (SMB2U_DrawPlayerSprite, $14E14A; line 42564)
    // =====================================================================

    void SMB2U_DrawPlayerSprite() {
        CODE_14E57C();
        W8(0x64, static_cast<uint8_t>(R8(0x64) & 0xFC));
        y = R8(Ram::Player_CurrentState);
        bool flashing = Cmp(y, Def::PlayerState08_HasBeenHurt) == 0;
        if (!flashing) {
            y = R8(Ram::Player_StarPowerTimer);
            flashing = y != 0;
        }
        if (flashing) {
            // CODE_14E170
            W8(0x0D0A, 0x00);
            BufferPlayerFlashingPaletteAnimationData();
        } else {
            a = R8(Ram::Player_HurtTimer);
            if (a != 0) {
                // Invincibility after a hit: drawn only on the frames the
                // timer's mask (by its high nibble) lets through.
                Lsr(); Lsr(); Lsr(); Lsr();
                y = a;
                a = static_cast<uint8_t>(R8(Ram::Player_HurtTimer) & R8(kDATA_11CC1B + y));
                if (a == 0) return;
            }
            BufferPlayerPowerJumpFlashPaletteAnimationData(); // CODE_14E179
        }
        // CODE_14E17D
        if (R8(Ram::Player_InQuicksandDepth) != 0) W8(0x64, static_cast<uint8_t>(R8(0x64) | 0x20));
        // CODE_14E186
        a = R8(Ram::Player_OnScreenPosXLo);
        W8(OAMBuffer::XDisp(0x20), a);
        W8(OAMBuffer::XDisp(0x21), a);
        W8(0x00, R8(Ram::Player_OnScreenPosYLo));
        W8(0x01, R8(Ram::Player_OnScreenPosYHi));
        y = R8(Ram::Player_BasePose);
        if (Cmp(y, 0x04) != 0 && R8(0x06C2) != 0) {
            a = R8(0x00);
            c = false;
            Adc(0x00); // adds nothing: the big-player offset is 0 here
            W8(0x00, a);
            if (c) Inc(0x01);
        }
        // CODE_14E1AF: every character but Luigi stands a pixel higher.
        if (R8(Ram::Player_CharacterGFXSet) != 0x01 && y == 0x00) {
            if (R8(0x00) == 0) Dec(0x01);
            Dec(0x00); // CODE_14E1BF
        }
        // CODE_14E1C1: each half only if its Y is on the screen (-16..$EF).
        uint16_t y16 = R16(0x00);
        if (y16 >= 0xFFF0 || y16 < 0x00F0) W8(OAMBuffer::YDisp(0x20), static_cast<uint8_t>(y16));
        y16 = static_cast<uint16_t>(y16 + 0x0010); // CODE_14E1D6
        W16(0x00, y16);
        if (y16 >= 0xFFF0 || y16 < 0x00F0) W8(OAMBuffer::YDisp(0x21), static_cast<uint8_t>(y16));
        // CODE_14E1F1: the property byte -- facing into bit 6.
        a = R8(Ram::Player_FacingDirection);
        Lsr();
        Ror();
        Ror();
        a |= R8(0x64);
        a &= 0xF0;
        x = R8(Ram::Player_BasePose);
        if (Cmp(x, 0x07) == 0 || Cmp(x, 0x04) == 0) {
            // CODE_14E206: dead or ducking.
            a &= 0x20;
            a ^= 0x20;
            W8(0x02, a);
            W8(0x02, static_cast<uint8_t>(R8(0x02) | (R8(0x64) & 0xC0)));
            a = static_cast<uint8_t>(((R8(0x64) & 0x03) << 1) | R8(0x02));
        } else {
            // CODE_14E223
            const uint8_t pushed = a; // PHA
            W8(0x02, static_cast<uint8_t>((R8(0x64) & 0x20) ^ 0x20));
            W8(0x02, static_cast<uint8_t>(R8(0x02) | ((R8(0x64) & 0x03) << 1)));
            a = static_cast<uint8_t>((pushed & 0xDC) | R8(0x02));
        }
        W8(OAMBuffer::Prop(0x20), a);
        a &= 0xFE;
        W8(OAMBuffer::Prop(0x21), a);
        // CODE_14E240: ducking hides the top half.
        if (R8(Ram::Player_BasePose) == 0x04) W8(OAMBuffer::YDisp(0x20), 0xF0);
        // CODE_14E24B
        W8(OAMBuffer::Tile(0x20), 0x00);
        W8(OAMBuffer::Tile(0x21), 0x02);
        W8(OAMTileSizeBuffer::Slot(0x20), 0x02);
        W8(OAMTileSizeBuffer::Slot(0x21), 0x02);
        if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) return;
        // A vertical level wraps horizontally: past X $F0, a second copy at
        // X-256 (the large-size bit's X bit 8); not in 5-2 and 7-2.
        if (R8(OAMBuffer::XDisp(0x20)) < 0xF0) return;
        a = R8(Ram::Level_CurrentLevel);
        if (a != Def::LevelID_5_2 && a != Def::LevelID_7_2) {
            W8(OAMBuffer::XDisp(0x22), R8(OAMBuffer::XDisp(0x20)));
            W8(OAMBuffer::XDisp(0x23), R8(OAMBuffer::XDisp(0x20)));
            W8(OAMBuffer::YDisp(0x22), R8(OAMBuffer::YDisp(0x20)));
            W8(OAMBuffer::YDisp(0x23), R8(OAMBuffer::YDisp(0x21)));
            W8(OAMBuffer::Tile(0x22), R8(OAMBuffer::Tile(0x20)));
            W8(OAMBuffer::Tile(0x23), R8(OAMBuffer::Tile(0x21)));
            W8(OAMBuffer::Prop(0x22), R8(OAMBuffer::Prop(0x20)));
            W8(OAMBuffer::Prop(0x23), R8(OAMBuffer::Prop(0x21)));
            W8(OAMTileSizeBuffer::Slot(0x22), 0x02);
            W8(OAMTileSizeBuffer::Slot(0x23), 0x02);
        }
        // CODE_14E2A8
        W8(OAMTileSizeBuffer::Slot(0x20), 0x03);
        W8(OAMTileSizeBuffer::Slot(0x21), 0x03);
    }

    // CODE_14E57C ($14E57C; line 32213): the four 32-byte rows CODE_138B2A
    // uploads for the player -- the head's by pose (DATA_11CC03, big or
    // small by $06C2), the body's by the walk cycle ($078B/$078C, carrying
    // and size) unless $078D holds it -- in the character's graphics.
    void CODE_14E57C() {
        uint16_t x16 = static_cast<uint16_t>((R8(Ram::Player_CharacterGFXSet) & 0xFF) << 1);
        W16(0x0712, R16(kDATA_14E574 + x16));
        uint16_t a16 = static_cast<uint16_t>(R8(Ram::Player_BasePose));
        if (a16 < 0x0006) a16 = static_cast<uint16_t>((a16 | R16(Ram::Player_CarryingSomethingFlag)) & 0x00FF);
        x16 = static_cast<uint16_t>(a16 << 1); // CODE_14E59B
        if (R8(Ram::Player_BasePose) == 0x06 && R8(Ram::Player_CarryingSomethingFlag) == 0) x16 = 0x0016;
        // CODE_14E5B1: the size's half of the table ($40 rows on).
        auto sizeHalf = [&]() {
            // LDA $06C2 / AND #$FF / LSR / ROR / ROR / XBA, 16-bit: bit 0
            // lands in bit 6, bit 1 in bit 7, the rest in the high byte.
            const uint16_t v = static_cast<uint16_t>(R16(0x06C2) & 0x00FF);
            uint16_t r = static_cast<uint16_t>(v >> 1);
            bool carry = (v & 1) != 0;
            for (int i = 0; i < 2; ++i) {
                const bool out = (r & 1) != 0;
                r = static_cast<uint16_t>((r >> 1) | (carry ? 0x8000 : 0));
                carry = out;
            }
            return static_cast<uint16_t>((r >> 8) | (r << 8));
        };
        const uint8_t pose = R8(Ram::Player_BasePose);
        a16 = (pose != 0x07 && pose == 0x04) ? 0x0000 : sizeHalf(); // CODE_14E5C5
        // CODE_14E5CF
        a16 = static_cast<uint16_t>(a16 + R16(kDATA_11CC03 + x16));
        W16(0x0714, static_cast<uint16_t>(a16 & 0x000F));
        W16(0x0716, static_cast<uint16_t>(((a16 & 0x00F0) >> 1) | R16(0x0714)));
        a16 = static_cast<uint16_t>(sizeHalf() + R16(kDATA_11CC03 + 1 + x16));
        W16(0x0714, static_cast<uint16_t>(a16 & 0x000F));
        W16(0x0714, static_cast<uint16_t>(((a16 & 0x00F0) >> 1) | R16(0x0714)));
        x16 = R16(0x0716);
        W16(Ram::Player_TopHeadTileSourceAddressLo, static_cast<uint16_t>(R16(kDATA_14E4E4 + x16) + R16(0x0712)));
        W16(Ram::Player_BottomHeadTileSourceAddressLo, static_cast<uint16_t>(R16(kDATA_14E52C + x16) + R16(0x0712)));
        const bool big = (R8(0x06C2) & 0xFF) != 0;
        const bool carrying = R8(Ram::Player_CarryingSomethingFlag) != 0;
        if (R8(0x078D) != 0 || R8(0x078C) == 0) {
            x16 = R16(0x0714); // CODE_14E690
        } else if (R8(0x078B) == 0) {
            x16 = carrying ? 0x000A : 0x0004; // CODE_14E673
            if (big) x16 = static_cast<uint16_t>(x16 + 0x0020);
        } else if (R8(0x078B) != 0x01) {
            x16 = carrying ? 0x0008 : 0x0002; // CODE_14E656
            if (big) x16 = static_cast<uint16_t>(x16 + 0x0020);
        } else {
            x16 = carrying ? 0x0042 : 0x0040; // CODE_14E648
            if (big) x16 = static_cast<uint16_t>(x16 + 0x0004);
        }
        // CODE_14E693
        W16(Ram::Player_TopBodyTileSourceAddressLo, static_cast<uint16_t>(R16(kDATA_14E4E4 + x16) + R16(0x0712)));
        a16 = static_cast<uint16_t>(R16(kDATA_14E52C + x16) + R16(0x0712));
        W16(Ram::Player_BottomBodyTileSourceAddressLo, a16);
        // SEP #$30
        a = static_cast<uint8_t>(a16);
        x = static_cast<uint8_t>(x16);
    }

    // =====================================================================
    // The player's palettes (bank $13, lines 45536-45700)
    // =====================================================================

    // SMB2U_BufferPlayerFlashingPaletteAnimationData ($13DF6E): star power
    // or the hurt/grow flash cycles the 16 player colours through four
    // palettes (DATA_13DF02), slower once the timer is low.
    void BufferPlayerFlashingPaletteAnimationData() {
        y = R8(Ram::Player_StarPowerTimer);
        if ((R16(Ram::Player_CurrentState) & 0x00FF) == Def::PlayerState08_HasBeenHurt) {
            y = R8(Ram::Player_PickupAnimationTimer);
        }
        // CODE_13DF7F
        uint16_t a16 = static_cast<uint16_t>(R16(Ram::Global_FrameCounter) >> 2);
        if (Cmp(y, 0x18), !c) {
            if (y == 0x01) a16 = 0x0000;
            a16 = static_cast<uint16_t>(a16 >> 1); // CODE_13DF8E
        }
        // CODE_13DF8F
        a16 &= 0x0003;
        W16(0x00, a16);
        x = static_cast<uint8_t>(a16 * 3);
        W16(0x00, R16(kDATA_13DF02 + x));
        W16(0x02, R16(kDATA_13DF02 + 0x02 + x));
        CopyPlayerPalette(0x00);
    }

    // SMB2U_BufferPlayerPowerJumpFlashPaletteAnimationData ($13E0E7): a
    // charged power jump flashes (four palettes per character,
    // DATA_13DFB7); the frame after, the normal palette back once.
    void BufferPlayerPowerJumpFlashPaletteAnimationData() {
        if (Cmp(R8(Ram::Player_PowerJumpCharge), 0x3C), c) {
            W8(0x0D0A, 0x01); // CODE_13E0FB
            W8(0x0C, static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x06) >> 1));
        } else {
            if (R8(0x0D0A) == 0) return; // CODE_13E0FA
            W8(0x0D0A, 0x00);
            W8(0x0C, 0x00);
        }
        // CODE_13E107
        a = static_cast<uint8_t>((R8(Ram::Player_CharacterGFXSet) << 2) + R8(0x0C));
        W8(0x0C, a);
        x = static_cast<uint8_t>(a * 3);
        W8(0x0E, R8(kDATA_13DFB7 + 0x02 + x));
        W16(0x0C, R16(kDATA_13DFB7 + x));
        CopyPlayerPalette(0x0C);
    }

    // The two routines' copy: 16 colours from [dp] into palette row 8,
    // then CODE_13DEDC.
    void CopyPlayerPalette(uint8_t dp) {
        const uint32_t src = Long(dp);
        for (y = 0x00; y != 0x20; y = static_cast<uint8_t>(y + 2)) {
            W16(PaletteMirror::LowByte(0x80) + y, R16(src + y));
        }
        CODE_13DEDC();
    }

    // SMB2U_BufferSlotMachineAndWarpZonePaletteData's CODE_13DEDC: the
    // whole palette to CGRAM this frame.
    void CODE_13DEDC() {
        a = 0x01;
        W8(Ram::Global_UpdateEntirePaletteFlag, a);
    }

    // =====================================================================
    // The level palette animations (bank $13, lines 45703-45970)
    // =====================================================================

    // SMB2U_BufferCandleFlamePaletteAnimationData ($13E155): three colours
    // stepping every 4 frames through an 8-step flicker.
    void BufferCandleFlamePaletteAnimationData() {
        if (R8(Ram::Level_UseCandleFlamePaletteAnimationFlag) == 0) return;
        if (Cmp(Inc(Ram::Level_CandleFlamePaletteAnimationFrameCounter), 0x04), c) {
            W8(Ram::Level_CandleFlamePaletteAnimationFrameCounter, 0x00);
            Inc(Ram::Level_CandleFlamePaletteAnimationIndex);
        }
        // CODE_13E16A
        x = static_cast<uint8_t>(R8(kDATA_13E14D + (R8(Ram::Level_CandleFlamePaletteAnimationIndex) & 0x07)) << 1);
        W16(PaletteMirror::LowByte(0x16), R16(kDATA_13E135 + x));
        W16(PaletteMirror::LowByte(0x17), R16(kDATA_13E13D + x));
        W16(PaletteMirror::LowByte(0x1C), R16(kDATA_13E145 + x));
        CODE_13DEDC();
    }

    // SMB2U_BufferGiantPhantoBGPaletteAnimationData ($13E1B9): carrying the
    // key in Phanto's room, the background colours ramp up step by step
    // (DATA_13E1B1's lengths) with the droning sound; without it they ramp
    // back down.
    void BufferGiantPhantoBGPaletteAnimationData() {
        if (R8(Ram::Level_UseGiantPhantoBGPaletteAnimationFlag) == 0) {
            W8(0x0780, 0x00);
            return;
        }
        // CODE_13E1C2
        bool key = false;
        if (R8(Ram::Player_CarryingSomethingFlag) != 0) {
            x = R8(Ram::Player_CarriedSpriteIndex);
            key = R8(Ram::NorSpr_SpriteID + x) == Def::SpriteID_NorSpr3D_Key;
        }
        if (key) {
            Inc(0x0781);
            x = static_cast<uint8_t>(R8(0x0780) & 0x07);
            if (R8(kDATA_13E1B1 + x) == R8(0x0781)) {
                a = Inc(0x0780);
                if ((a & 0x07) == 0x01) W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_PhantoDroning));
                W8(0x0781, 0x00); // CODE_13E1F2
            }
        } else {
            // CODE_13E20E
            a = static_cast<uint8_t>(R8(0x0780) & 0x07);
            if (a == 0) {
                W8(0x0781, 0xFF); // CODE_13E238
                x = 0x18;         // CODE_13E23D
                StorePhantoColours();
                return;
            }
            Inc(0x0781);
            x = a;
            if (R8(kDATA_13E1B1 + x) == R8(0x0781)) {
                W8(0x0781, 0x00);
                if (Cmp(static_cast<uint8_t>(R8(0x0780) & 0x07), 0x04), c) {
                    Inc(0x0780); // CODE_13E233
                } else {
                    Dec(0x0780);
                }
            }
        }
        // CODE_13E1F5
        a = static_cast<uint8_t>(R8(0x0780) & 0x07);
        if (a == 0) {
            x = 0x18; // CODE_13E23D
        } else {
            --a;
            if (Cmp(a, 0x04), c) a = static_cast<uint8_t>((a ^ 0x07) - 1);
            // CODE_13E204: a step of three words
            a = static_cast<uint8_t>(a << 1);
            W8(0x00, a);
            x = static_cast<uint8_t>((a << 1) + a);
        }
        StorePhantoColours();
    }
    void StorePhantoColours() {
        // CODE_13E23F
        W16(PaletteMirror::LowByte(0x73), R16(kDATA_13E193 + x));
        W16(PaletteMirror::LowByte(0x74), R16(kDATA_13E193 + 0x02 + x));
        W16(PaletteMirror::LowByte(0x75), R16(kDATA_13E193 + 0x04 + x));
        CODE_13DEDC();
    }

    // SMB2U_BufferIceCrystalBGPaletteAnimationData ($13E402): 15 colours,
    // a 12-step cycle every 6 frames.
    void BufferIceCrystalBGPaletteAnimationData() {
        if (R8(Ram::Level_UseIceCrystalBGPaletteAnimationFlag) == 0) return;
        if (Cmp(Inc(Ram::Level_IceCrystalBGPaletteAnimationFrameCounter), 0x06), c) {
            W8(Ram::Level_IceCrystalBGPaletteAnimationFrameCounter, 0x00);
            if (Inc(Ram::Level_IceCrystalBGPaletteAnimationIndex) == 0x0C) {
                W8(Ram::Level_IceCrystalBGPaletteAnimationIndex, 0x00);
            }
        }
        // CODE_13E421
        const uint16_t step = static_cast<uint16_t>((R16(Ram::Level_IceCrystalBGPaletteAnimationIndex) & 0x00FF) << 1);
        uint16_t x16 = R16(kDATA_13E3EA + step);
        for (uint16_t y16 = 0; y16 != 0x001E; y16 = static_cast<uint16_t>(y16 + 2), x16 = static_cast<uint16_t>(x16 + 2)) {
            W16(PaletteMirror::LowByte(0x11) + y16, R16(kDATA_13E282 + x16));
        }
        x = static_cast<uint8_t>(x16);
        y = 0x1E;
        CODE_13DEDC();
    }

    // SMB2U_BufferLayer3StarBGPaletteAnimationData ($13E500): the stars'
    // four colours twinkling on an 8-frame, 64-frame-cycle.
    void BufferLayer3StarBGPaletteAnimationData() {
        if (R8(Ram::Level_UseLayer3StarBGPaletteAnimationFlag) == 0) return;
        a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x38);
        if (Cmp(a, 0x20), c) a = static_cast<uint8_t>((a & 0x18) ^ 0x18);
        y = a; // CODE_13E515
        W16(PaletteMirror::LowByte(0x1C), R16(kDATA_13E4E0 + y));
        W16(PaletteMirror::LowByte(0x1D), R16(kDATA_13E4E0 + 0x02 + y));
        W16(PaletteMirror::LowByte(0x1E), R16(kDATA_13E4E0 + 0x04 + y));
        W16(PaletteMirror::LowByte(0x1F), R16(kDATA_13E4E0 + 0x06 + y));
        CODE_13DEDC();
    }

    // =====================================================================
    // The health counter (bank $13, lines 29107-29200)
    // =====================================================================

    // SMB2U_DrawHealthCounter ($13FB12): the hearts down the left edge
    // (NumberOfHealthUpgrades + 2 of them, full to HP/$10), the $04C7
    // colour flash, and -- while a POW shakes the ground -- Layer 1's hop,
    // which also knocks every normal sprite that is standing into the air.
    void SMB2U_DrawHealthCounter() {
        if (R8(0x04C7) != 0) {
            Dec(0x04C7);
            y = R8(0x04C7);
            uint16_t a16;
            if (y == 0) {
                x = static_cast<uint8_t>(y & 0x03);
                a16 = R16(0x11AB7B + x);
                y = x;
            } else {
                a16 = R16(0x04BC); // CODE_13FB2D
            }
            // CODE_13FB30
            W16(PaletteMirror::LowByte(0x80), a16);
            W16(PaletteMirror::LowByte(0x81), R16(Ram::Player_CurrentCharactersPalette + 0x01 + y));
            W16(PaletteMirror::LowByte(0x82), R16(Ram::Player_CurrentCharactersPalette + 0x02 + y));
            a16 = R16(Ram::Player_CurrentCharactersPalette + 0x03 + y);
            W16(PaletteMirror::LowByte(0x83), a16);
        }
        CODE_13FB47();
    }

    // CODE_13FB47 ($13FB47): the hearts themselves, and the POW's shake
    // (the pause menu redraws them through here).
    void CODE_13FB47() {
        W8(0x00, 0x28);
        a = R8(Ram::Player_CurrentHP);
        if (a != 0) {
            a &= 0xF0;
            Lsr();
            Lsr();
            Adc(0x04);
        }
        x = a; // CODE_13FB56
        y = 0x00;
        W8(0x03, 0xFE);
        do {
            // CODE_13FB5D
            a = R8(0x11AB63 + x);
            W8(OAMBuffer::Tile(0) + y, a);
            W8(OAMBuffer::Tile(1) + y, a);
            W8(OAMBuffer::XDisp(0) + y, 0x08);
            a = static_cast<uint8_t>(((R8(0x11AB63 + x) & 0x02) ^ 0x02) + 0x32);
            W8(OAMBuffer::Prop(0) + y, a);
            a = R8(0x00);
            W8(OAMBuffer::YDisp(0) + y, a);
            c = false;
            Adc(0x10);
            W8(0x00, a);
            W8(OAMTileSizeBuffer::Slot(0) + (y >> 2), 0x02);
            y = static_cast<uint8_t>(y + 0x04);
            ++x;
            a = Inc(0x03);
        } while (a != R8(Ram::Player_NumberOfHealthUpgrades));
        // The POW's shake.
        a = R8(Ram::Level_ShakeLayer1Timer);
        if (a == 0) return;
        Dec(Ram::Level_ShakeLayer1Timer);
        Lsr();
        a &= 0x01;
        y = a;
        if (Neg(R8(Ram::Global_Layer1YPosLo))) y = static_cast<uint8_t>(y + 2);
        W8(Ram::Level_ShakingLayer1DispYLo, R8(0x11AB77 + y)); // CODE_13FBB1
        CODE_12BAB4();
    }

    // CODE_12BAB4 / CODE_12BABA with A = 0 ($12BAB4): every normal sprite
    // standing on something ($5B,x) hops ($D8) and is marked in the air.
    void CODE_12BAB4() {
        a = 0x00;
        W8(0x00, a);
        for (x = static_cast<uint8_t>(Def::MaxNormalSpriteSlot); !Neg(x); --x) { // CODE_12BABE
            if (R8(Ram::NorSpr_CurrentStatus + x) != Def::NorSprStatus01_Normal) continue;
            // $00 = 0: CODE_12BB08 (the A = 1 caller's half is the sprites', M3 Unit 4)
            a = R8(0x5B + x);
            if (a == 0) continue;
            W8(Ram::NorSpr_YSpeed + x, 0xD8);
            W8(0x5B + x, static_cast<uint8_t>(R8(0x5B + x) | 0x10));
        }
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // =====================================================================
    // 6-3's Bob-omb door (bank $15, lines 40678-40770)
    // =====================================================================

    // SMB2U_DrawStationaryBobOmbDoor ($15D11D): outside 6-3's Bob-omb cave,
    // from screen 4 on, the closed door's eight tiles in the first free
    // OAM entries from $01FC down.
    void DrawStationaryBobOmbDoor() {
        static constexpr uint8_t kDATA_15D1A5[] = {0x90, 0xA0, 0x90, 0xA0, 0x90, 0xA0, 0x90, 0xA0}; // $15D1A5
        static constexpr uint8_t kDATA_15D1AD[] = {0x60, 0x60, 0x70, 0x70, 0x80, 0x80, 0x90, 0x90}; // $15D1AD
        static constexpr uint8_t kDATA_15D1B5[] = {0xA0, 0xA2, 0xA4, 0xA6, 0x62, 0x64, 0x66, 0xAE}; // $15D1B5
        static constexpr uint8_t kDATA_15D1BD[] = {0x27, 0x27, 0x27, 0x27, 0x26, 0x26, 0x26, 0x27}; // $15D1BD
        if (R8(Ram::Player_BobombAndBrownDoorState) != 0) return;
        if (R8(Ram::Level_CurrentLevel) != Def::LevelID_6_3) return;
        if (R8(Ram::Level_CurrentSublevelOfLevel) != Def::SublevelID_6_3_OutsideBobOmbCaveEntrance) return;
        if (R8(Ram::Player_XPosHi) < 0x04) return;
        const uint8_t savedX = x, savedY = y; // PHX / PHY
        uint16_t y16 = 0x01FC;
        W8(0x00, R8(Ram::Global_CameraXPosLo));
        W8(0x01, R8(Ram::Global_CameraXPosHi));
        for (int i = 7; i >= 0; --i) { // CODE_15D14D
            while (R8(OAMBuffer::YDisp(0) + y16) != 0xF0) y16 = static_cast<uint16_t>(y16 - 4); // CODE_15D197
            W8(OAMBuffer::YDisp(0) + y16, static_cast<uint8_t>(kDATA_15D1AD[i] - 1));
            W8(OAMBuffer::Tile(0) + y16, kDATA_15D1B5[i]);
            W8(OAMBuffer::Prop(0) + y16, kDATA_15D1BD[i]);
            const uint16_t sx = static_cast<uint16_t>(((0x04 << 8) | kDATA_15D1A5[i]) - R16(0x00));
            W16(0x02, sx);
            W8(OAMBuffer::XDisp(0) + y16, static_cast<uint8_t>(sx));
            W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), static_cast<uint8_t>((R8(0x03) != 0 ? 0x01 : 0x00) | 0x02));
        }
        x = savedX; // PLY / PLX
        y = savedY;
    }
};

} // namespace

void Game::DrawPlayerSprite() {
    if (GuestPlayerHostHides()) return; // not in the cartridge: a guest player is drawn instead (GuestPlayerHost.cpp)
    GraphicsEngine(bus_, &cpu_).DrawPlayerSprite();
}
void Game::DrawHealthCounter() {
    GraphicsEngine(bus_, &cpu_).DrawHealthCounter();
    GuestPlayerHostHidesHearts(); // not in the cartridge: a guest player's own gauge is drawn instead (GuestPlayerHost.cpp)
}
void Game::DrawHearts_CODE_13FB47() {
    GraphicsEngine(bus_, &cpu_).DrawHearts();
    GuestPlayerHostHidesHearts();
}
void Game::BufferCandleFlamePaletteAnimationData() { GraphicsEngine(bus_, &cpu_).CandleFlame(); }
void Game::BufferGiantPhantoBGPaletteAnimationData() { GraphicsEngine(bus_, &cpu_).GiantPhanto(); }
void Game::BufferIceCrystalBGPaletteAnimationData() { GraphicsEngine(bus_, &cpu_).IceCrystal(); }
void Game::BufferLayer3StarBGPaletteAnimationData() { GraphicsEngine(bus_, &cpu_).Layer3Star(); }
void Game::DrawStationaryBobOmbDoor() { GraphicsEngine(bus_, &cpu_).BobOmbDoor(); }

} // namespace Games::SMB2U
