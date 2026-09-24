// SMB2U's layer streamers (M2 Unit 3b): what turns the level buffers into
// BG1/BG2/BG3 tilemaps. The level loader's horizontal-level tail,
// CODE_118257, loops with NMI off: upload the stripes built so far
// (CODE_119451, SMB2U_UpdateLayer2Tilemap, SMB2U_UpdateLayer3Tilemap),
// then let each layer's streamer build one more column -- Layer 1
// CODE_14ED60 (bank $14, from the $7E2000 level buffer), Layer 2
// CODE_13F000 (bank $13, from the $7F2000 background table) and Layer 3
// CODE_158000 (bank $15, from the $7FC000 table) -- until Layer 1 says it
// is done ($13). The same routines scroll the level during play.
//
// Layer 1's first call also places the player for the entrance type
// (CODE_128DB6 and SMB2U_ExecutePtr's six handlers), which for a potion
// door spawns the door sprite (CODE_1298DD and the slot helpers after it).
//
// The streamers are translated at register level (RegisterMachine.h),
// like the decoders; the three stripe uploads are ordinary Game members,
// because the VBlank routine runs them every frame too.
//
// Checked against the cartridge's own code like Units 1-2:
// oracle_level.run_stream runs the loop in cpu65816 after the Layer 2
// decode, the terrain pass and the loader's graphics half, and
// decode_sweep.py --stream compares WRAM and VRAM.
//
// Line numbers are Routine_Macros_SMB2U.asm's; addresses are SMAS (USA)'s
// from Tools/Smb2uIndex/labels.json. DB = $11 in the streamers' `.w` data
// reads (bank $13's CODE_13F277 sets DB = $13 but reads only WRAM through
// it, which every bank below $40 mirrors).

#include "Games/SMB2U/Game.h"

#include <cstdio>
#include <cstdlib>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB2U/RegisterMachine.h"

namespace Games::SMB2U {

namespace {

// SOUP_SMB2U_STRIPES=1 logs every record the three stripe uploads send
// (queue, VRAM address, VMAIN, size, source) -- the tool for a VRAM
// difference in decode_sweep.py --stream.
bool LogStripes() {
    static const bool on = std::getenv("SOUP_SMB2U_STRIPES") != nullptr;
    return on;
}
void LogStripe(const char* queue, uint16_t vram, uint8_t vmain, uint16_t size, uint32_t src) {
    if (LogStripes()) {
        std::fprintf(stderr, "stripe %s: VRAM $%04X vmain %02X size $%04X src $%06X\n", queue, vram, vmain, size, src);
    }
}

// !RAM_SMB3_Global_Layer2Map16DataPtr* -- SMB2U's own RAM map defines these
// three bytes under an SMB3 prefix (RAM_Map_SMB2U.asm lines 275-277), so the
// generated Defs.h has no SMB2U name for them.
constexpr uint32_t kLayer2Map16DataPtrLo = 0x0002DF;
constexpr uint32_t kLayer2Map16DataPtrHi = 0x0002E0;
constexpr uint32_t kLayer2Map16DataPtrBank = 0x0002E1;

// The stripe table the Layer 1 streamer builds (SMB2U_StripeImageUploadTable
// at $0302): record k's words sit at +k*2 and, for the column's second
// half, +$40.
constexpr uint32_t kStripe = StripeImageUploadTable::Base; // $0302

class LayerStreamer : RegisterMachine {
public:
    explicit LayerStreamer(Soup::Bus& bus) : RegisterMachine(bus, "LayerStreamers") {}

    void Layer1() { CODE_14ED60(); }
    void Layer2() { CODE_13F000(); }
    void Layer3() { CODE_158000(); }
    void Layer1Vertical() { CODE_14E6B0(); }
    void Layer2Vertical() { CODE_13F500(); }
    void Layer3Vertical() { CODE_158500(); }
    void SetLevelMusic() { SMB2U_SetLevelMusic(); }

private:
    // `LDA [dp],y` with a 16-bit Y (REP #$30 stretches).
    uint16_t Lda16Long(uint8_t dp, uint16_t y16) const { return R16(Long(dp) + y16); }

    // =====================================================================
    // Layer 1 (bank $14, lines 33287-34253)
    // =====================================================================

    // CODE_14ED60: on the first call, the starting screen's column
    // pointers $CE-$D0, the player's entrance position, and the scroll
    // state; every call, one column (CODE_14F19A). Sets $13 when done.
    void CODE_14ED60() {
        a = R8(0x0503);
        if (a == 0) {
            CODE_128DB6();
            W16(Ram::Global_Layer1YPosLo, 0x0000);
            a = R8(0x0535);
            if (a == 0) {
                a = 0x09;
            } else {
                c = true; // CODE_14ED79
                Sbc(0x01);
            }
            // CODE_14ED7C
            a |= 0xD0;
            W8(0xCF, a);
            c = true;
            Sbc(0x20);
            W8(0xCE, a);
            a = R8(0x0535);
            c = false;
            Adc(0x01);
            if (Cmp(a, 0x0A) == 0) a = 0x00;
            // CODE_14ED91
            a |= 0x10;
            W8(0xD0, a);
            a = R8(0x0535);
            y = 0x01;
            CODE_14F0D7();
            Inc(0x0503);
            a = R8(0x0535);
            W8(Ram::Global_CameraXPosHi, a);
            a = 0x01;
            W8(0x053C, a);
            W8(0x06, 0x00);
            a = 0xFF;
            W8(0x0506, a);
            a = 0x0F;
            W8(0x0508, a);
            CODE_14EDD3();
            for (x = 0x02; !Neg(x); --x) W8(0x02B2 + x, R8(0xCE + x)); // CODE_14EDBC
        }
        // CODE_14EDC4
        CODE_14F19A();
        a = R8(0x053C);
        if (a != 0) return; // CODE_14EDD2
        W8(0x0503, a);
        Inc(0x13);
    }

    // CODE_14EDD3: apply the entrance's scroll offset ($3C/ScreenScrollX)
    // to the column pointers, the camera and Layer 1 (lines 33346-33445).
    void CODE_14EDD3() {
        const uint32_t scroll = Ram::Level_ScreenScrollXSpeed;
        x = R8(0x0535);
        if (x == 0 && Neg(R8(scroll))) goto CODE_14EE51;
        // CODE_14EDDC
        if (Cmp(x, R8(Ram::Level_ScreensInLvl)) == 0 && !Neg(R8(scroll))) goto CODE_14EE51;
        // CODE_14EDE8
        W8(0x0B, 0x00);
        x = 0x02;
        if (Neg(R8(scroll))) Dec(0x0B);
        do { // CODE_14EDF2
            a = R8(scroll) & 0xF0;
            c = false;
            Adc(R8(0xCE + x));
            {
                const bool saved = c; // PHP
                Adc(R8(0x0B));
                c = saved; // PLP
            }
            W8(0x0C, a);
            a = R8(0x0B);
            if (a != 0) {
                // CODE_14EE13
                if (!c && (R8(0xCE + x) & 0x0F) == 0) {
                    a = R8(0x0C) & 0xF0;
                    Adc(0x09);
                } else {
                    a = R8(0x0C); // CODE_14EE23
                }
            } else if (c && (R8(0xCE + x) & 0x0F) == 0x09) {
                Cmp(0x09, 0x09);
                a = R8(0x0C) & 0xF0;
            } else {
                a = R8(0x0C);
            }
            // CODE_14EE25
            W8(0xCE + x, a);
            --x;
        } while (!Neg(x));
        a = R8(scroll);
        W8(Ram::Global_Layer1XPosLo, a);
        W8(Ram::Global_CameraXPosLo, a);
        W8(0x0538, a & 0xF0);
        if (Neg(R8(scroll))) {
            Dec(Ram::Global_CameraXPosHi);
            W8(Ram::Global_Layer1XPosHi, static_cast<uint8_t>(R8(Ram::Global_Layer1XPosHi) ^ 0x01));
            W8(0x0508, 0x01);
            Inc(0x02B6);
            Inc(0x0751);
        }
    CODE_14EE51:
        a = R8(scroll);
        if (!Neg(a)) {
            Lsr();
        } else {
            Lsr(); // CODE_14EE58
            a |= 0x80;
        }
        // CODE_14EE5B
        W8(0x02C2, a);
        a &= 0x0F;
        c = true;
        Sbc(0x0A);
        if (!Neg(a)) {
            a = R8(0x02C2);
            if (!Neg(a)) {
                c = false;
                Adc(0x10);
            } else {
                c = true; // CODE_14EE6F
                Sbc(0x10);
            }
            W8(0x02C2, a); // CODE_14EE72
        }
        // CODE_14EE75
        W8(scroll, 0x00);
        W8(0x3C, 0x00);
    }

    // CODE_14F0D7: Layer 1's starting X page from the screen number's
    // parity (lines 33746-33764).
    void CODE_14F0D7() {
        W8(Ram::Global_Layer1XPosHi, 0x00);
        W8(Ram::Global_Layer1YPosHi, 0x00);
        Lsr();
        if (c) {
            a = R8(Db(0x119B3C) + y); // CODE_14F0F0
            W8(0x0507, a);
            return;
        }
        if (Cmp(y, 0x01) == 0 || R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0) {
            Inc(Ram::Global_Layer1XPosHi); // CODE_14F0E9
        }
        // CODE_14F0EC
        W8(0x0507, 0x00);
    }

    // CODE_14F19A: one Layer 1 column into the stripe table; clears $053C
    // once the last one is built (lines 33849-33878).
    void CODE_14F19A() {
        x = 0x00;
        W8(0x0539, x);
        W8(0x051E, x);
        W8(0xD8, x);
        CODE_14F203();
        CODE_14F24C();
        a = R8(0x0507);
        if (Cmp(a, R8(0xD1)) == 0) {
            a = R8(0x0508);
            c = false;
            Adc(0x01);
            if (Cmp(a, R8(0xD2)) == 0) goto CODE_14F1BB;
        }
        // CODE_14F1CA
        a = R8(0xCE);
        if (Cmp(a, R8(0x0506)) == 0) goto CODE_14F1BB;
        x = 0x00;
        CODE_14F1ED();
        return;
    CODE_14F1BB:
        a = 0x00;
        W8(0x053C, a);
        W8(0x053F, a);
        W8(0x0540, a);
        Inc(0x0539);
    }

    // CODE_14F1ED: the next column pointer ($CE,x: screen in the low
    // nibble, column in the high; ten screens).
    void CODE_14F1ED() {
        a = R8(0xCE + x);
        c = false;
        Adc(0x10);
        W8(0xCE + x, a);
        if (!c) return;
        a = Inc(0xCE + x);
        if (Cmp(a, 0x0A) == 0) {
            a = 0x00;
            W8(0xCE + x, a);
        }
    }

    // CODE_14F203: $0266-$0268 = column $CE,x's screen of the level
    // buffer; $D7 its column, $D1/$D2 its tilemap address (lines 33916-33951).
    void CODE_14F203() {
        const uint8_t savedY = y; // PHY
        a = R8(0xCE + x) & 0x0F;
        y = a;
        W8(0x02F5, x);
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (a != 0) {
            y = 0x0A;
            a = 0x00;
        } else {
            x = R8(Ram::Level_CurrentSublevelOfLevel); // CODE_14F217
            a = R8(Db(0x11AB11) + x);
        }
        // CODE_14F21E
        c = false;
        Adc(R8(Db(0x11AAFB) + y));
        W8(0x0267, a);
        a = R8(Db(0x11AAF0) + y);
        W8(0x0266, a);
        a = R8(Db(0x11AB06) + y);
        W8(0x0268, a);
        x = R8(0x02F5);
        a = R8(0xCE + x);
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(0xD7, a);
        Asl();
        W8(0xD2, a);
        y = 0x00;
        a = R8(0xCE + x);
        Lsr();
        if (!c) y = 0x04;
        W8(0xD1, y); // CODE_14F248
        y = savedY; // PLY
    }

    // CODE_14F24C: build one BG1 column -- 15 metatiles, 4 tilemap words
    // each, split over two stripe records (left and right halves) --
    // picking each tile's words from the level's Map16 tables by world,
    // flag layer and special cases (lines 33962-34228).
    void CODE_14F24C() {
        x = R8(Ram::Global_StripeImageUploadIndexLo);
        W8(0xC4, R8(0x0266));
        W8(0xC5, R8(0x0267));
        W8(0xC6, R8(0x0268));
        // REP #$20
        {
            uint16_t a16 = R16(0xD1);
            W16(kStripe + x, a16);
            a16 = static_cast<uint16_t>((a16 >> 8) | (a16 << 8)); // XBA
            a16 = static_cast<uint16_t>(a16 + 0x0001);
            a16 = static_cast<uint16_t>((a16 >> 8) | (a16 << 8));
            W16(kStripe + 0x40 + x, a16);
            x = static_cast<uint8_t>(x + 2);
            W16(kStripe + x, 0x3B80);
            W16(kStripe + 0x40 + x, 0x3B80);
            x = static_cast<uint8_t>(x + 2);
        }
        // SEP #$20
        W8(0xD6, 0x00);
        W8(0xE3, 0x0F);
        W8(0xD5, 0x00);
        for (;;) {
            // CODE_14F285
            W8(0x0769, 0x00);
            W8(0x076C, 0x00);
            y = R8(0xD7);
            a = R8(0xC5);
            W8(0x0712, a);
            c = false;
            Adc(0x70);
            W8(0xC5, a);
            a = LdaLong(0xC4);
            uint16_t a16;
            if (a != 0) {
                CODE_14F464();
                Inc(0x076C);
                W8(0xC5, R8(0x0712));
                if (R8(Ram::Level_CurrentWorld) == 0x03) Inc(0x0769);
                // CODE_14F2DB: REP #$30
                a16 = static_cast<uint16_t>(Lda16Long(0xC4, y) & 0x00FF);
            } else {
                // CODE_14F2B2
                W8(0xC5, R8(0x0712));
                a = LdaLong(0xC4);
                W8(0x0720, a);
                y = static_cast<uint8_t>(a >> 6); // AND #$C0 / ASL / ROL / ROL
                W8(0x00, R8(Db(0x11AD64) + y));
                W8(0x01, R8(Db(0x11AD68) + y));
                W8(0x02, 0x11); // DATA_11AD6C>>16
                y = R8(0xD7);
                a16 = static_cast<uint16_t>(Lda16Long(0xC4, y) & 0x003F);
            }
            // CODE_14F2E2
            uint16_t y16 = static_cast<uint16_t>(a16 << 3);
            const uint32_t src = Long(0x00);
            auto word = [&]() {
                const uint16_t v = R16(src + y16);
                y16 = static_cast<uint16_t>(y16 + 2);
                return v;
            };
            const uint16_t vase = static_cast<uint16_t>(R16(Ram::Player_InsideGenericVaseOrSubspaceFlag) & 0x000F);
            if (vase == 0x0002) {
                // CODE_14F33C
                if ((R16(0x0769) & 0x00FF) == 0) {
                    // CODE_14F347: flipped
                    W16(kStripe + 0x40 + x, static_cast<uint16_t>(word() ^ 0x4000));
                    W16(kStripe + x, static_cast<uint16_t>(word() ^ 0x4000));
                    W16(kStripe + 0x42 + x, static_cast<uint16_t>(word() ^ 0x4000));
                    W16(kStripe + 0x02 + x, static_cast<uint16_t>(word() ^ 0x4000));
                } else {
                    // CODE_14F3D9: flipped, world 4's palette
                    W16(kStripe + 0x40 + x, static_cast<uint16_t>((word() & 0x00FF) ^ 0x4A00));
                    W16(kStripe + x, static_cast<uint16_t>((word() & 0x00FF) ^ 0x4A00));
                    W16(kStripe + 0x42 + x, static_cast<uint16_t>((word() & 0x00FF) ^ 0x4A00));
                    W16(kStripe + 0x02 + x, static_cast<uint16_t>((word() & 0x00FF) ^ 0x4A00));
                }
            } else if (vase == 0x0001 && (R16(0x0720) & 0x00FF) == 0x00AB) {
                // CODE_14F40D: the vase's own tile, in front
                W16(kStripe + x, static_cast<uint16_t>(word() | 0x2000));
                W16(kStripe + 0x40 + x, static_cast<uint16_t>(word() | 0x2000));
                W16(kStripe + 0x02 + x, static_cast<uint16_t>(word() | 0x2000));
                W16(kStripe + 0x42 + x, static_cast<uint16_t>(word() | 0x2000));
            } else if ((R16(0x0769) & 0x000F) != 0) {
                // CODE_14F370: world 4's palette
                W16(kStripe + x, static_cast<uint16_t>((word() & 0x00FF) ^ 0x0A00));
                W16(kStripe + 0x40 + x, static_cast<uint16_t>((word() & 0x00FF) ^ 0x0A00));
                W16(kStripe + 0x02 + x, static_cast<uint16_t>((word() & 0x00FF) ^ 0x0A00));
                W16(kStripe + 0x42 + x, static_cast<uint16_t>((word() & 0x00FF) ^ 0x0A00));
            } else if ((R16(0x0773) & 0x000F) != 0 && (R16(0x076C) & 0x000F) != 0) {
                // CODE_14F3A5: the pyramid interior's tiles
                W16(kStripe + x, static_cast<uint16_t>((word() & 0x01FF) | 0x1800));
                W16(kStripe + 0x40 + x, static_cast<uint16_t>((word() & 0x01FF) | 0x1800));
                W16(kStripe + 0x02 + x, static_cast<uint16_t>((word() & 0x01FF) | 0x1800));
                W16(kStripe + 0x42 + x, static_cast<uint16_t>((word() & 0x01FF) | 0x1800));
            } else {
                // CODE_14F31F
                W16(kStripe + x, word());
                W16(kStripe + 0x40 + x, word());
                W16(kStripe + 0x02 + x, word());
                W16(kStripe + 0x42 + x, word());
            }
            // CODE_14F433: SEP #$30 (Y: the last word's offset -- three INY
            // pairs, not four)
            y = static_cast<uint8_t>(y16 - 2);
            a = Inc(0xD6);
            x = static_cast<uint8_t>(x + 4);
            a = R8(0xD7);
            c = false;
            Adc(0x10);
            W8(0xD7, a);
            a = R8(0xD6);
            Cmp(a, 0x0F);
            if (c) break;
        }
        // CODE_14F44B
        W8(kStripe + 0x40 + x, 0xFF);
        a = x;
        c = false;
        Adc(0x40);
        W8(Ram::Global_StripeImageUploadIndexLo, a);
        Inc(0x051E);
    }

    // CODE_14F464: $00-$02 = DATA_15A4C8's pointer (the flagged tiles'
    // Map16 table). Preserves X.
    void CODE_14F464() {
        W8(0x0713, x);
        x = 0x00;
        a = R8(0x15A4C8 + x);
        W8(0x00, a);
        ++x;
        a = R8(0x15A4C8 + x);
        W8(0x01, a);
        a = 0x15; // DATA_15A4CE>>16
        W8(0x02, a);
        x = R8(0x0713);
    }

    // =====================================================================
    // Layer 1, vertical levels (bank $14, lines 32369-33276): one BG1 *row*
    // per call -- 16 metatiles, their top or bottom halves ($D5) -- into
    // the same $0302 stripe table. $CE-$D0 are row pointers here (row in
    // the high nibble, 15 rows a screen), $D1:$D2 the big-endian tilemap
    // address.
    // =====================================================================

    // CODE_14E6B0: on the first call, the row pointers for Layers 1-3, the
    // camera's Y and the player's entrance; every call, one row. Sets $13
    // when done.
    void CODE_14E6B0() {
        if (R8(0x0503) == 0) {
            W8(0xD1, 0x02);
            a = R8(0x0535);
            if (a == 0) {
                a = 0x09;
            } else {
                c = true; // CODE_14E6C2
                Sbc(0x01);
            }
            // CODE_14E6C5
            a |= 0x70;
            W8(0xCF, a);
            W8(0x0258, a);
            W8(0x0726, a);
            W8(0xCE, a);
            W8(0x0257, a);
            W8(0x0725, a);
            a = R8(0x0535);
            c = false;
            Adc(0x01);
            if (Cmp(a, 0x0A) == 0) a = 0x00;
            // CODE_14E6E3
            a |= 0x30;
            W8(0xD0, a);
            W8(0x0259, a);
            W8(0x0727, a);
            a = R8(0x0535);
            y = 0x00;
            CODE_14F0D7();
            W8(0x0215, 0x02);
            W8(0x0216, 0x00);
            W8(0xD3, 0x20);
            W8(0xD4, 0xA0);
            Inc(0x0503);
            a = 0x01;
            W8(0xE4, a);
            W8(0x053C, a);
            Lsr();
            W8(0xD2, a);
            y = R8(0x0535);
            CODE_128F1F();
            W8(Ram::Global_CameraYPosLo, a);
            W8(0x02BD, a);
            W8(0x074A, a);
            W8(Ram::Global_CameraYPosHi, y);
            W8(0x02BC, y);
            W8(0x0749, y);
            CODE_128DB6();
        }
        // CODE_14E72D
        W8(0x06, 0x00);
        W8(0x0506, 0xFF);
        W8(0x0508, 0xA0);
        CODE_14EAFB();
        if (R8(0x053C) != 0) return; // CODE_14E747
        Inc(0x13);
        W8(0x0503, 0x00);
    }

    // CODE_14EAFB: one row, then the next half row or row pointer; clears
    // $053C+$06 once the address reaches $0507:$0508+$20.
    void CODE_14EAFB() {
        x = 0x00;
        W8(0x0539, x);
        CODE_14EBCF();
        CODE_14EC4C();
        x = 0x00;
        CODE_14EB5F();
        a = R8(0x0507);
        if (Cmp(a, R8(0xD1)) == 0) {
            a = R8(0x0508);
            c = false;
            Adc(0x20);
            if (Cmp(a, R8(0xD2)) == 0) goto CODE_14EB1C;
        }
        // CODE_14EB2B
        a = R8(0xD2) & 0x20;
        if (a != 0) return;
        a = R8(0xCE);
        if (Cmp(a, R8(0x0506)) == 0) goto CODE_14EB1C;
        x = 0x00;
        CODE_14EBB1();
        return;
    CODE_14EB1C:
        x = R8(0x06);
        Inc(0x0539);
        W8(0x053C + x, 0x00);
        W8(0x053F, 0x00);
        W8(0x0540, 0x00);
    }

    // CODE_14EB5F: the tilemap address one row on ($D2,x += $20, carrying
    // into $D1 -- or, for X > 0, into the wrapped $0215,x-1).
    void CODE_14EB5F() {
        a = R8(0xD2 + x);
        c = false;
        Adc(0x20);
        W8(0xD2 + x, a);
        if (!c) return; // CODE_14EB8D
        if (x == 0) {
            a = R8(0xD1);
            c = false;
            Adc(0x01);
            W8(0xD1, a);
            return;
        }
        --x; // CODE_14EB75
        a = R8(0x0215 + x);
        c = false;
        Adc(0x01);
        if (Cmp(a, 0x04) == 0) {
            a = 0x08;
        } else if (Cmp(a, 0x0C) == 0) { // CODE_14EB84
            a = 0x00;
        }
        W8(0x0215 + x, a); // CODE_14EB8A
    }

    // CODE_14EBB1: the next row pointer ($CE,x += $10; past row 14, row 0
    // of the next screen; ten screens).
    void CODE_14EBB1() {
        a = R8(0xCE + x);
        c = false;
        Adc(0x10);
        W8(0xCE + x, a);
        a &= 0xF0;
        if (Cmp(a, 0xF0) != 0) return; // CODE_14EBCE
        a = static_cast<uint8_t>(R8(0xCE + x) & 0x0F);
        W8(0xCE + x, a);
        a = Inc(0xCE + x);
        if (Cmp(a, 0x0A) == 0) W8(0xCE + x, 0x00);
    }

    // CODE_14EBCF: $0266-$0268 = row $CE,x's screen of the level buffer
    // (no vase case, unlike CODE_14F203), $D7 its first cell; $D1 wrapped
    // into the two name tables ($FF -> $0B, $04 -> $08, $0C -> $00), $D2
    // from $D2,x.
    void CODE_14EBCF() {
        const uint8_t savedX = x; // PHX
        a = R8(0xCE + x) & 0x0F;
        y = a;
        W8(0x02F5, x);
        x = R8(Ram::Level_CurrentSublevelOfLevel);
        a = R8(0x11AB11 + x);
        c = false;
        Adc(R8(Db(0x11AAFB) + y));
        W8(0x0267, a);
        W8(0x0266, R8(Db(0x11AAF0) + y));
        W8(0x0268, R8(Db(0x11AB06) + y));
        x = R8(0x02F5);
        a = R8(0xCE + x) & 0xF0;
        W8(0xD7, a);
        if (x == 0) {
            a = R8(0xD1);
            if (Cmp(a, 0xFF) == 0) {
                a = 0x0B;
            } else if (Cmp(a, 0x04) == 0) { // CODE_14EC09
                a = 0x08;
            } else if (Cmp(a, 0x0C) == 0) { // CODE_14EC11
                a = 0x00;
            }
        } else {
            --x; // CODE_14EC19
            a = R8(0x0215 + x);
        }
        W8(0xD1, a); // CODE_14EC1D
        x = savedX; // PLX
        a = R8(0xD2 + x);
        W8(0xD2, a);
    }

    // CODE_14EC4C: one BG1 row -- 16 metatiles, two tilemap words each
    // (the top pair, or the bottom with $D5 set) -- as one $40-byte stripe
    // record. The word loop runs with 16-bit X and Y.
    void CODE_14EC4C() {
        x = R8(Ram::Global_StripeImageUploadIndexLo);
        W8(0xC4, R8(0x0266));
        W8(0xC5, R8(0x0267));
        W8(0xC6, R8(0x0268));
        W8(kStripe + x, R8(0xD1));
        ++x;
        W8(kStripe + x, R8(0xD2));
        ++x;
        W8(kStripe + x, 0x00);
        ++x;
        W8(kStripe + x, 0x3F);
        ++x;
        W8(0xD6, 0x00);
        W8(0xE3, 0x0F);
        for (;;) {
            // CODE_14EC7C
            W8(0x076C, 0x00);
            y = R8(0xD7);
            a = R8(0xC5);
            W8(0x0712, a);
            c = false;
            Adc(0x70);
            W8(0xC5, a);
            a = LdaLong(0xC4);
            uint16_t a16;
            if (a != 0) {
                CODE_14F464();
                Inc(0x076C);
                W8(0xC5, R8(0x0712));
                a16 = static_cast<uint16_t>(Lda16Long(0xC4, y) & 0x00FF); // CODE_14ECC5
            } else {
                // CODE_14EC9C
                W8(0xC5, R8(0x0712));
                a = LdaLong(0xC4);
                W8(0x0720, a);
                y = static_cast<uint8_t>(a >> 6); // AND #$C0 / ASL / ROL / ROL
                W8(0x00, R8(Db(0x11AD64) + y));
                W8(0x01, R8(Db(0x11AD68) + y));
                W8(0x02, 0x11); // DATA_11AD6C>>16
                y = R8(0xD7);
                a16 = static_cast<uint16_t>(Lda16Long(0xC4, y) & 0x003F);
            }
            // CODE_14ECCC
            uint16_t y16 = static_cast<uint16_t>(a16 << 3);
            if ((R16(0xD5) & 0x00FF) != 0) y16 = static_cast<uint16_t>(y16 + 4);
            uint16_t x16 = x;
            do {
                // CODE_14ECDB
                const uint32_t src = Long(0x00) + y16;
                uint16_t word;
                if (R8(Ram::Player_VaseWarpType) != 0 && R8(0x0720) == 0xAB) {
                    word = static_cast<uint16_t>(R16(src) | 0x2000); // CODE_14ED0F
                } else if (R8(0x0773) != 0 && R8(0x076C) != 0) {
                    word = static_cast<uint16_t>((R16(src) & 0x01FF) | 0x1800); // CODE_14ECFE
                } else {
                    word = R16(src); // CODE_14ECF3
                }
                W16(kStripe + x16, word);
                // CODE_14ED1B
                Inc(0xD6);
                x16 = static_cast<uint16_t>(x16 + 2);
                y16 = static_cast<uint16_t>(y16 + 2);
                a = R8(0xD6);
                Lsr();
            } while (c);
            Inc(0xD7);
            // SEP #$30
            x = static_cast<uint8_t>(x16);
            y = static_cast<uint8_t>(y16);
            a = R8(0xD6);
            Cmp(a, 0x20);
            if (c) break;
        }
        // CODE_14ED33
        W8(kStripe + x, 0xFF);
        W8(Ram::Global_StripeImageUploadIndexLo, x);
        W8(0xD5, static_cast<uint8_t>(R8(0xD5) ^ 0x01));
    }

    // =====================================================================
    // The player's entrance position (bank $12, lines 8405-8678)
    // =====================================================================

    // CODE_128DB6: place the player for the entrance type, then the
    // screen scroll that centres the camera on him.
    void CODE_128DB6() {
        a = R8(Ram::Player_EntranceTypeToUse);
        if (Cmp(a, 0x02) == 0 && R8(Ram::Player_VaseWarpType) == 0) {
            SMB2U_GoToReturnPointUponLeavingVaseOrSubspace();
            goto CODE_128E0D;
        }
        // CODE_128DC9
        a = R8(0x0535);
        y = 0x00;
        x = R8(Ram::Level_IsHorizontalLevelFlag);
        if (x == 0) {
            W8(Ram::Player_XPosHi, y);
            W8(Ram::Player_YPosHi, a);
        } else {
            W8(Ram::Player_XPosHi, a); // CODE_128DD8
            W8(Ram::Player_YPosHi, y);
        }
        // CODE_128DDC
        CODE_128E15();
        y = R8(Ram::Player_YPosHi);
        a = R8(Ram::Player_YPosLo);
        CODE_128F1F();
        W8(Ram::Player_YPosHi, y);
        W8(Ram::Player_YPosLo, a);
        OnScreenPosition();
        a = R8(Ram::Player_EntranceTypeToUse);
        if (Cmp(a, 0x04) == 0) CODE_1298DD();
    CODE_128E0D:
        a = R8(Ram::Player_XPosLo);
        c = true;
        Sbc(0x78);
        W8(Ram::Level_ScreenScrollXSpeed, a);
    }

    // The on-screen position both entry paths compute.
    void OnScreenPosition() {
        a = R8(Ram::Player_XPosLo);
        c = true;
        Sbc(R8(Ram::Global_CameraXPosLo));
        W8(Ram::Player_OnScreenPosXLo, a);
        a = R8(Ram::Player_YPosLo);
        c = true;
        Sbc(R8(Ram::Global_CameraYPosLo));
        W8(Ram::Player_OnScreenPosYLo, a);
        a = R8(Ram::Player_YPosHi);
        Sbc(R8(Ram::Global_CameraYPosHi));
        W8(Ram::Player_OnScreenPosYHi, a);
    }

    // SMB2U_GoToReturnPointUponLeavingVaseOrSubspace_Main ($128D71).
    void SMB2U_GoToReturnPointUponLeavingVaseOrSubspace() {
        W8(Ram::Player_XPosHi, R8(Ram::Player_ReturnPointXPosHi));
        W8(Ram::Player_XPosLo, R8(Ram::Player_ReturnPointXPosLo));
        W8(Ram::Player_YPosHi, R8(Ram::Player_ReturnPointYPosHi));
        W8(Ram::Player_YPosLo, R8(Ram::Player_ReturnPointYPosLo));
        OnScreenPosition();
        a = R8(Ram::Player_EntranceTypeToUse);
        c = true;
        Sbc(0x04);
        if (a != 0) return; // CODE_128DB5
        W8(Ram::Player_CurrentState, a); // !Define_SMB2U_PlayerState00_Normal
        W8(Ram::Player_PlayerLocked, a);
        W8(Ram::NorSpr3C_Door_WaitBeforeBeingKickedOutOfSubspaceTimer, a);
        CODE_1298DD();
        W8(Ram::NorSpr3C_Door_DespawnTimer, 0x0A);
    }

    // CODE_128E15: JSL SMB2U_ExecutePtr_Absolute on the entrance type.
    // ExecutePtr ($118776) builds its jump in scratch RAM, and those bytes
    // outlive the call: $0A-$0B = the handler's address (read from the
    // word table after the JSL, DATA_118E1C at $128E1C), $0C = the
    // caller's bank, $0D = the caller's Y.
    void CODE_128E15() {
        static constexpr uint8_t kDATA_118E1C[] = {0x28, 0x8E, 0x60, 0x8E, 0xCD, 0x8E,
                                                    0xDA, 0x8E, 0xFC, 0x8E, 0x17, 0x8F}; // $128E1C
        a = R8(Ram::Player_EntranceTypeToUse);
        W8(0x0D, y);
        W8(0x0A, T(kDATA_118E1C, a * 2u));
        W8(0x0B, T(kDATA_118E1C, a * 2u + 1));
        W8(0x0C, 0x12);
        y = R8(0x0D);
        switch (a) { // DATA_118E1C
        case 0: CODE_128E28(); return; // level entrance
        case 1: CODE_128E60(); return; // door
        case 2: CODE_128ECD(); return; // vase
        case 3: CODE_128EDA(); return; // vine
        case 4: CODE_128EFC(); return; // potion door
        case 5: CODE_128F17(); return; // rocket
        default: DispatchOverrun("DATA_118E1C", a);
        }
    }

    // CODE_128E28: the level entrance -- drop the player from row $D0 up
    // to the first empty cell above the ground at X $78.
    void CODE_128E28() {
        a = 0x01;
        W8(Ram::Player_FacingDirection, a);
        CODE_128ED1();
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(0xE5, a);
        a = 0xD0;
        W8(Ram::Player_YPosLo, a);
        W8(0xE6, a);
        a = R8(0x0535);
        W8(0xE9, a);
        a = 0x0C;
        W8(0x04, a);
        for (;;) { // CODE_128E44
            CODE_1299DB();
            y = R8(0xE7);
            a = Ld01();
            if (Cmp(a, 0x40) == 0) break;
            CODE_128E58();
            W8(0xE6, a);
            if (Dec(0x04) == 0) break;
        }
        CODE_128E58();
    }

    // CODE_128E58: one row up.
    void CODE_128E58() {
        a = R8(Ram::Player_YPosLo);
        c = true;
        Sbc(0x10);
        W8(Ram::Player_YPosLo, a);
    }

    // CODE_128E60: a door -- mirror X, then climb from row $E0 to the
    // door tile (DATA_119BAD, the two light doors only when unflagged).
    void CODE_128E60() {
        a = R8(Ram::Player_XPosLo);
        c = false;
        Adc(0x08);
        a &= 0xF0;
        a ^= 0xF0;
        W8(Ram::Player_XPosLo, a);
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(0xE5, a);
        a = 0xE0;
        W8(Ram::Player_YPosLo, a);
        W8(0xE6, a);
        a = R8(0x0535);
        W8(0xE9, a);
        a = 0x0D;
        W8(0x0715, a);
        for (;;) { // CODE_128E81
            CODE_1299DB();
            {
                const unsigned r = R16(0x01) + 0x7000;
                c = r > 0xFFFF;
                W16(0xC4, static_cast<uint16_t>(r));
            }
            a = R8(0x03);
            W8(0xC6, a);
            y = R8(0xE7);
            a = LdaLong(0xC4);
            W8(0x0712, a);
            a = Ld01();
            for (y = 0x08;; ) { // CODE_128E9F
                if (Cmp(a, R8(Db(0x119BAD) + y)) == 0) {
                    bool found = true;
                    if (Cmp(a, 0x2A) == 0 || Cmp(a, 0x2B) == 0) {
                        // CODE_128EAC: a light door counts only if flagged;
                        // otherwise the search goes on -- comparing $0712
                        // (0), not the tile, from here.
                        a = R8(0x0712);
                        found = a != 0;
                    }
                    if (found) {
                        // CODE_128EC4
                        CODE_128E58();
                        W8(Ram::Player_PlayerLocked, 0x00);
                        return;
                    }
                }
                // CODE_128EB1
                --y;
                if (y == 0) break;
            }
            if (Dec(0x0715) == 0) {
                CODE_128ED1(); // CODE_128EC1
                CODE_128E58();
                W8(Ram::Player_PlayerLocked, 0x00);
                return;
            }
            CODE_128E58();
            W8(0xE6, a);
        }
    }

    // CODE_128ECD / CODE_128ED1: a vase -- top of the screen, X $78, in
    // the air.
    void CODE_128ECD() {
        a = 0x00;
        W8(Ram::Player_YPosLo, a);
        CODE_128ED1();
    }
    void CODE_128ED1() {
        a = 0x01;
        W8(Ram::Player_InAirFlag, a);
        a = 0x78;
        W8(Ram::Player_XPosLo, a);
    }

    // CODE_128EDA: a vine -- mirrored X, climbing in from below.
    void CODE_128EDA() {
        a = R8(Ram::Player_XPosLo);
        c = false;
        Adc(0x08);
        a = static_cast<uint8_t>((a & 0xF0) ^ 0xF0);
        W8(Ram::Player_XPosLo, a);
        a = R8(Ram::Player_OnScreenPosYLo);
        c = false;
        Adc(0x08);
        a = static_cast<uint8_t>((a & 0xF0) ^ 0x10);
        W8(Ram::Player_YPosLo, a);
        if (Cmp(a, 0xF0) != 0) Dec(Ram::Player_YPosHi);
        // CODE_128EF7
        a = 0x0A;
        W8(Ram::Player_BasePose, a);
    }

    // CODE_128EFC: a potion door -- mirrored on-screen X, locked.
    void CODE_128EFC() {
        a = R8(Ram::Player_OnScreenPosXLo);
        c = true;
        Sbc(R8(Ram::Level_ScreenScrollXSpeed));
        a ^= 0xFF;
        c = false;
        Adc(0xF1);
        W8(Ram::Player_XPosLo, a);
        a = R8(Ram::Player_OnScreenPosYLo);
        W8(Ram::Player_YPosLo, a);
        Dec(Ram::Player_PlayerLocked);
        a = 0x60;
        W8(Ram::NorSpr3C_Door_WaitBeforeBeingKickedOutOfSubspaceTimer, a);
    }

    // CODE_128F17: the rocket.
    void CODE_128F17() {
        CODE_128ED1();
        a = 0x60;
        W8(Ram::Player_YPosLo, a);
    }

    // CODE_128F1F: Y:A (page, pixel) minus Y*16 -- the vertical level's
    // page stride (RTL).
    void CODE_128F1F() {
        if (Neg(Cmp(y, 0x00))) return;
        const uint8_t pushed = a; // PHA
        a = y;
        Asl(); Asl(); Asl(); Asl();
        W8(0x0F, a);
        a = pushed; // PLA
        c = true;
        Sbc(R8(0x0F));
        if (!c) --y;
    }

    // CODE_1299DB / CODE_1299E8: $E7 = $E6 + $E5, [$01] = screen $E9 of
    // the level buffer (no sublevel offset inside a vase).
    void CODE_1299DB() {
        x = R8(0xE9);
        CODE_1299E8();
        a = R8(0xE6);
        c = false;
        Adc(R8(0xE5));
        W8(0xE7, a);
    }
    void CODE_1299E8() {
        W8(0x02F5, y);
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (a != 0) {
            a = 0x00;
        } else {
            y = R8(Ram::Level_CurrentSublevelOfLevel); // CODE_1299F4
            a = R8(Db(0x11AB11) + y);
        }
        // CODE_1299FA
        c = false;
        Adc(R8(Db(0x11AAFB) + x));
        W8(0x02, a);
        a = R8(Db(0x11AAF0) + x);
        W8(0x01, a);
        a = R8(Db(0x11AB06) + x);
        W8(0x03, a);
        y = R8(0x02F5);
    }

    // CODE_1298DD: the door sprite the player came out of (a potion door):
    // any door sprite already there becomes a smoke puff, then a new one
    // takes a free slot -- or the last slot, forced (lines 9773-9827).
    void CODE_1298DD() {
        a = 0x00;
        const uint8_t pushed = a; // PHA
        for (y = Def::MaxNormalSpriteSlot; !Neg(y); --y) { // CODE_1298E2
            if (R8(Ram::NorSpr_CurrentStatus + y) == 0) continue;
            if (R8(Ram::NorSpr_SpriteID + y) != Def::SpriteID_NorSpr3C_Door) continue;
            W8(Ram::NorSpr_CurrentStatus + y, static_cast<uint8_t>(Def::NorSprStatus05_SmokePuff));
            W8(Ram::NorSprStatus05_SmokePuff_DespawnTimer + y, 0x20);
        }
        if (!CODE_129AA5()) { // BPL on its N: no free slot
            y = Def::MaxNormalSpriteSlot;
            CODE_129AB4();
        }
        // CODE_129905
        a = 0x00;
        W8(Ram::Level_OrangeDoorAnimationFrameCounter, a);
        W8(Ram::NorSpr3C_Door_DespawnTimer, a);
        x = R8(0x00);
        a = pushed; // PLA
        W8(Ram::NorSpr3C_Door_IsLockedFlag + x, a);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr3C_Door);
        W8(Ram::NorSpr_SpriteID + x, a);
        a = R8(Ram::Player_XPosLo);
        Adc(0x08); // carry from CODE_129AB4's last ADC
        a &= 0xF0;
        W8(Ram::NorSpr_XPosLo + x, a);
        a = R8(Ram::Player_XPosHi);
        Adc(0x00);
        W8(Ram::NorSpr_XPosHi + x, a);
        y = R8(Ram::Player_EntranceTypeToUse) == 0x01 ? 0x00 : 0x01;
        a = y; // CODE_129930
        c = false;
        Adc(R8(Ram::Player_YPosLo));
        W8(Ram::NorSpr_YPosLo + x, a);
        a = R8(Ram::Player_YPosHi);
        Adc(0x00);
        W8(Ram::NorSpr_YPosHi + x, a);
        a = 0x41;
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // CODE_129AA5: the first free normal sprite slot from the top, set up
    // by CODE_129AB4. Returns false (N set) if there is none.
    bool CODE_129AA5() {
        for (y = Def::MaxNormalSpriteSlot; !Neg(y); --y) { // CODE_129AAB
            if (R8(Ram::NorSpr_CurrentStatus + y) == 0) {
                CODE_129AB4();
                return !Neg(x); // LDX NorSpr_CurrentSlotID's N
            }
        }
        return false;
    }

    // CODE_129AB4: slot Y becomes a normal red Shy Guy placed at slot X's
    // position + 5, then CODE_129970's reset. $00 = the slot.
    void CODE_129AB4() {
        a = static_cast<uint8_t>(Def::NorSprStatus01_Normal);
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
        CODE_129970();
        CODE_1299D5();
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // CODE_129970 / CODE_129978 / CODE_1299A4: clear slot X's state and
    // load its property bytes for its sprite ID.
    void CODE_129970() {
        a = 0x00;
        W8(Ram::NorSpr_DecrementingTable7E0086 + x, a);
        W8(Ram::NorSpr_Table7E0079 + x, a);
        for (uint32_t base : {Ram::NorSpr_Table7E00B1, Ram::NorSpr_HasBeenTossedTimer,
                              Ram::NorSpr_IsBeingCarriedFlag, Ram::NorSpr_Table7E009F,
                              Ram::NorSpr_DisableHorizontalMovement, uint32_t{0x5B},
                              Ram::NorSpr_DecrementingTable7E0438, Ram::NorSpr_DecrementingTable7E0453,
                              Ram::NorSpr_XSpeedOffset, Ram::NorSpr_YSpeedOffset, Ram::NorSpr_FlashingTimer,
                              Ram::NorSpr_Table7E0477, Ram::NorSpr_Table7E0480, Ram::NorSpr_Table7E0465,
                              Ram::NorSpr_YSpeed, Ram::NorSpr_XSpeed}) {
            W8(base + x, 0x00);
        }
        // CODE_1299A4
        y = R8(Ram::NorSpr_SpriteID + x);
        a = static_cast<uint8_t>(R8(Db(0x11CC45) + y) & 0x7F);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a = R8(Db(0x11CC8C) + y);
        W8(Ram::NorSpr_PropertyBits046E + x, a);
        a = R8(Db(0x11CD1A) + y);
        W8(Ram::NorSpr_PropertyBits0489 + x, a);
        a = R8(Db(0x11CCD3) + y);
        W8(Ram::NorSpr_PropertyBits0492 + x, a);
    }
    void CODE_1299D5() {
        a = 0xFF;
        W8(Ram::NorSpr_SpriteListIndex + x, a);
    }

    // =====================================================================
    // Layer 2 (bank $13, lines 27638-28258)
    // =====================================================================

    // CODE_13F000: on the first call, the starting column pointers $0257-
    // $0259, Layer 2's position and its Map16 data pointer; every call,
    // one column (CODE_13F1BF).
    void CODE_13F000() {
        if (R8(0x02AB) == 0) {
            if (R8(Ram::Level_DisableLayer2Scroll) != 0) {
                for (x = 0x02; !Neg(x); --x) W8(0x0257 + x, R8(0x02B2 + x)); // CODE_13F00C
            } else {
                x = R8(0x0535); // CODE_13F017
                W8(0x0257, R8(0x11CE8E + x));
                W8(0x0258, R8(0x11CE98 + x));
                W8(0x0259, R8(0x11CEA2 + x));
            }
            // CODE_13F02F
            a = R8(0x0535);
            y = 0x01;
            CODE_13F109();
            if (R8(Ram::Level_CurrentLevel) == Def::LevelID_3_3 && R8(Ram::Level_CurrentSublevelOfLevel) == 0x08) {
                W8(Ram::Global_Layer2YPosLo, 0x10);
            } else {
                W8(Ram::Global_Layer2YPosLo, 0x00); // CODE_13F04C
            }
            // CODE_13F04F
            W8(Ram::Global_Layer2YPosHi, 0x00);
            Inc(0x02AB);
            a = R8(0x0535);
            W8(0x0260, a);
            a = 0x01;
            W8(0x02AC, a);
            Lsr();
            W8(0x06, a);
            W8(0x0263, 0xFF);
            W8(0x0262, 0x0F);
            CODE_13F07D();
            SMB2U_GetLayer2Map16DataPointer();
        }
        // CODE_13F073
        CODE_13F1BF();
        a = R8(0x02AC);
    }

    // The shared "apply the scroll offset to three column pointers" loop
    // (CODE_14EDF2's shape): Layer 2's CODE_13F0AE and Layer 3's
    // CODE_1580AC.
    void ApplyScrollToColumns(uint32_t scroll, uint32_t columns) {
        x = 0x02;
        W8(0x0B, Neg(R8(scroll)) ? 0xFF : 0x00);
        do {
            a = R8(scroll) & 0xF0;
            c = false;
            Adc(R8(columns + x));
            {
                const bool saved = c; // PHP
                Adc(R8(0x0B));
                c = saved; // PLP
            }
            W8(0x0C, a);
            a = R8(0x0B);
            if (a != 0) {
                if (!c && (R8(columns + x) & 0x0F) == 0) {
                    a = R8(0x0C) & 0xF0;
                    Adc(0x09);
                } else {
                    a = R8(0x0C);
                }
            } else if (c && (R8(columns + x) & 0x0F) == 0x09) {
                Cmp(0x09, 0x09);
                a = R8(0x0C) & 0xF0;
            } else {
                a = R8(0x0C);
            }
            W8(columns + x, a);
            --x;
        } while (!Neg(x));
    }

    // CODE_13F07D: Layer 2's version of CODE_14EDD3, from $02C2.
    void CODE_13F07D() {
        if (R8(Ram::Level_DisableLayer2Scroll) == 0) {
            a = R8(0x0535);
            bool skip = false;
            if (a == 0) {
                if (Neg(R8(0x02C2))) skip = true; // JMP CODE_13F102
                else a = R8(0x0535);
            }
            if (!skip) {
                // CODE_13F095
                if (Cmp(a, R8(Ram::Level_ScreensInLvl)) == 0 && !Neg(R8(0x02C2))) skip = true;
            }
            if (!skip) {
                // CODE_13F09F
                ApplyScrollToColumns(0x02C2, 0x0257);
                if (Neg(R8(0x02C2))) {
                    Dec(0x0260);
                    W8(Ram::Global_Layer2XPosHi, static_cast<uint8_t>(R8(Ram::Global_Layer2XPosHi) ^ 0x01));
                    W8(0x0262, 0x01);
                }
            }
            // CODE_13F102
            W8(0x02C2, 0x00);
        }
        // CODE_13F105
        CODE_13F343();
    }

    // CODE_13F109: Layer 2's starting page.
    void CODE_13F109() {
        Lsr();
        if (!c) {
            if (Cmp(y, 0x01) == 0 || R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0) {
                W8(Ram::Global_Layer2XPosHi, 0x01); // CODE_13F115
            } else {
                W8(Ram::Global_Layer2XPosHi, 0x00); // CODE_13F11C
            }
            // CODE_13F11F
            W8(Ram::Global_Layer2YPosHi, 0x00);
            a = 0x00;
        } else {
            // CODE_13F126
            if (Cmp(y, 0x01) == 0) {
                W8(Ram::Global_Layer2XPosHi, 0x01); // CODE_13F12F
                W8(Ram::Global_Layer2YPosHi, 0x01);
                W8(Ram::Global_Layer2XPosLo, 0x80);
            } else {
                W8(Ram::Global_Layer2XPosHi, 0x00);
            }
            a = R8(Db(0x119B3C) + y); // CODE_13F13C
        }
        W8(0x0261, a); // CODE_13F13F
    }

    // CODE_13F1BF: one Layer 2 column.
    void CODE_13F1BF() {
        x = 0x00;
        W8(0x0264, x);
        W8(0x0265, x);
        W8(0xD8, x);
        CODE_13F238();
        CODE_13F277();
        a = R8(0x0261);
        Cmp(a, R8(0x025A)); // BNE / BRA: both reach CODE_13F1F3
        // CODE_13F1F3
        a = R8(0x0257);
        if (Cmp(a, R8(0x0263)) == 0) {
            // CODE_13F1E6
            W8(0x02AC, 0x00);
            W8(0x02B0, 0x00);
            W8(0x02B1, 0x00);
            Inc(0x0264);
            return;
        }
        x = 0x00;
        NextColumn(0x0257); // CODE_13F21D
    }

    // CODE_13F21D / CODE_15821B (CODE_14F1ED's shape): the next column
    // pointer at table+x.
    void NextColumn(uint32_t table) {
        a = R8(table + x);
        c = false;
        Adc(0x10);
        W8(table + x, a);
        if (!c) return;
        a = Inc(table + x);
        if (Cmp(a, 0x0A) == 0) {
            a = 0x00;
            W8(table + x, a);
        }
    }

    // CODE_13F238: $0269-$026B = the Layer 2 table's screen, $0256 the
    // column, $025A/$025B the tilemap address.
    void CODE_13F238() {
        W8(0x0F, y);
        a = R8(0x0257 + x) & 0x0F;
        y = a;
        W8(0x0269, R8(Db(0x11AAF0) + y));
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        Asl(); Asl(); Asl(); Asl();
        c = false;
        Adc(R8(Db(0x11AAFB) + y));
        W8(0x026A, a);
        W8(0x026B, 0x7F);
        a = R8(0x0257 + x);
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(0x0256, a);
        Asl();
        W8(0x025B, a);
        y = 0x00;
        a = R8(0x0257 + x);
        Lsr();
        if (!c) y = 0x04;
        W8(0x025A, y); // CODE_13F271
        y = R8(0x0F);
    }

    // CODE_13F277: one BG2 column into the $7F0002 stripe queue -- 15
    // metatiles (10 on a VCount-split level, CODE_13F3E0).
    void CODE_13F277() {
        x = R8(0x7F0000);
        W8(0xC4, R8(0x0269));
        W8(0xC5, R8(0x026A));
        W8(0xC6, R8(0x026B));
        if (R8(Ram::Global_VCountTimerLo) != 0) {
            CODE_13F3E0();
            return;
        }
        // REP #$20
        {
            uint16_t a16 = static_cast<uint16_t>(R16(0x025A) | 0x0010);
            W16(0x7F0002 + x, a16);
            a16 = static_cast<uint16_t>((a16 >> 8) | (a16 << 8));
            a16 = static_cast<uint16_t>(a16 + 0x0001);
            a16 = static_cast<uint16_t>(((a16 >> 8) | (a16 << 8)) | 0x0010);
            W16(0x7F0042 + x, a16);
            x = static_cast<uint8_t>(x + 2);
            W16(0x7F0002 + x, 0x3C00);
            W16(0x7F0042 + x, 0x3C00);
            x = static_cast<uint8_t>(x + 2);
        }
        W8(0x0255, 0x00);
        W8(0xD5, 0x00);
        do { // CODE_13F2C7
            Layer2Tile(0x7F0002, 0x7F0042, 0x7F0004, 0x7F0044);
            Inc(0x0255);
            x = static_cast<uint8_t>(x + 4);
            a = R8(0x0256);
            c = false;
            Adc(0x10);
            W8(0x0256, a);
            a = R8(0x0255);
            Cmp(a, 0x0F);
        } while (!c);
        W8(0x7F0042 + x, 0xFF);
        a = x;
        c = false;
        Adc(0x40);
        W8(0x7F0000, a);
        Inc(0x0265);
    }

    // One Layer 2 metatile's four tilemap words (CODE_13F2C7-CODE_13F2F9 /
    // CODE_13F41C-CODE_13F44E): $FF is empty (DATA_13A613's tile).
    void Layer2Tile(uint32_t d0, uint32_t d1, uint32_t d2, uint32_t d3) {
        W8(0x00, R8(kLayer2Map16DataPtrLo));
        W8(0x01, R8(kLayer2Map16DataPtrHi));
        W8(0x02, R8(kLayer2Map16DataPtrBank));
        y = R8(0x0256);
        // REP #$30
        uint16_t a16 = static_cast<uint16_t>(Lda16Long(0xC4, y) & 0x00FF);
        uint16_t y16;
        if (a16 == 0x00FF) {
            W16(0x00, R16(0x13A613));
            W16(0x02, 0x0013); // LDA #DATA_13A615>>16 / STA $02, 16-bit: $03 too
            y16 = 0x0000;
        } else {
            y16 = static_cast<uint16_t>(a16 << 3); // CODE_13F2F5
        }
        // CODE_13F2F9
        const uint32_t src = Long(0x00);
        W16(d0 + x, R16(src + y16));
        W16(d1 + x, R16(src + y16 + 2));
        W16(d2 + x, R16(src + y16 + 4));
        W16(d3 + x, R16(src + y16 + 6));
        y = static_cast<uint8_t>(y16 + 6); // SEP #$30 keeps Y's low byte
    }

    // CODE_13F3E0: the VCount-split variant -- 10 metatiles from row 5,
    // a second name table, $2C-byte records.
    void CODE_13F3E0() {
        {
            uint16_t a16 = static_cast<uint16_t>(R16(0x025A) | 0x0010);
            a16 = static_cast<uint16_t>(a16 + 0x4001);
            W16(0x7F0002 + x, a16);
            a16 = static_cast<uint16_t>((a16 >> 8) | (a16 << 8));
            a16 = static_cast<uint16_t>(a16 + 0x0001);
            a16 = static_cast<uint16_t>(((a16 >> 8) | (a16 << 8)) | 0x0010);
            W16(0x7F002E + x, a16);
            x = static_cast<uint8_t>(x + 2);
            W16(0x7F0002 + x, 0x2800);
            W16(0x7F002E + x, 0x2800);
            x = static_cast<uint8_t>(x + 2);
        }
        W8(0x0255, 0x00);
        W8(0xD5, 0x00);
        a = R8(0x0256);
        c = false;
        Adc(0x50);
        W8(0x0256, a);
        do { // CODE_13F41C
            Layer2Tile(0x7F0002, 0x7F002E, 0x7F0004, 0x7F0030);
            Inc(0x0255);
            x = static_cast<uint8_t>(x + 4);
            a = R8(0x0256);
            c = false;
            Adc(0x10);
            W8(0x0256, a);
            a = R8(0x0255);
            Cmp(a, 0x0A);
        } while (!c);
        W8(0x7F002E + x, 0xFF);
        a = x;
        c = false;
        Adc(0x2C);
        W8(0x7F0000, a);
        Inc(0x0265);
    }

    // CODE_13F343: Layer 2's X from Layer 1's (half speed, or locked).
    void CODE_13F343() {
        if (R8(Ram::Level_DisableLayer2Scroll) != 0) {
            W8(Ram::Global_Layer2XPosLo, R8(Ram::Global_Layer1XPosLo));
            W8(Ram::Global_Layer2XPosHi, R8(Ram::Global_Layer1XPosHi));
        } else {
            const bool odd = (R8(0x0535) & 0x02) != 0;
            if (!odd) {
                a = R8(0x02B6) != 0 ? R8(Ram::Global_Layer1XPosHi) : 0x01; // CODE_13F367
            } else {
                a = R8(0x02B6) != 0 ? static_cast<uint8_t>(R8(Ram::Global_Layer1XPosHi) ^ 0x01) : 0x00;
            }
            W8(Ram::Global_Layer2XPosHi, a);
            a = R8(Ram::Global_Layer1XPosLo);
            Lsr();
            if (R8(Ram::Global_Layer1XPosHi) == 0) a |= 0x80;
            W8(Ram::Global_Layer2XPosLo, a);
        }
        // CODE_13F3AD
        W8(0x026C, R8(Ram::Global_Layer2XPosLo) & 0xF0);
        W8(0x02B6, 0x00);
    }

    // SMB2U_GetLayer2Map16DataPointer_Main ($13F3B9).
    void SMB2U_GetLayer2Map16DataPointer() {
        x = R8(0x11D098 + R8(Ram::Level_CurrentLevel));
        a = x;
        c = false;
        Adc(R8(Ram::Level_CurrentSublevelOfLevel));
        x = a;
        a = R8(0x13A61D + x);
        Asl();
        x = a;
        W8(kLayer2Map16DataPtrLo, R8(0x13A6E5 + x));
        ++x;
        W8(kLayer2Map16DataPtrHi, R8(0x13A6E5 + x));
        a = 0x13; // DATA_13A701>>16
        W8(kLayer2Map16DataPtrBank, a);
    }

    // --- Layer 2, vertical levels (lines 28264-28737) ---------------------

    // CODE_13F500: CODE_14E6B0's shape for Layer 2 -- rows from the $7F2000
    // background table into the $7F0002 queue, $0257-$0259 the row
    // pointers, $025A:$025B the address, $02B9/$025C the scroll-back copies.
    void CODE_13F500() {
        if (R8(0x02AB) == 0) {
            W8(0x025A, 0x02);
            if (R8(Ram::Level_DisableLayer2Scroll) == 0) {
                x = R8(0x0535);
                a = R8(0x11CEAC + x);
                W8(0x0257, a);
                W8(0x0258, a);
                W8(0x0259, R8(0x11CEB6 + x));
            }
            // CODE_13F523
            a = R8(0x0535);
            y = 0x00;
            CODE_13F109();
            W8(0x02B9, 0x02);
            W8(0x02BA, 0x00);
            W8(0x025C, 0x20);
            W8(0x025D, 0xA0);
            Inc(0x02AB);
            W8(0xE2, 0xE0);
            a = 0x01;
            W8(0xE4, a);
            W8(0x02AC, a);
            Lsr();
            W8(0x025B, a);
            SMB2U_GetLayer2Map16DataPointer();
        }
        // CODE_13F554
        W8(0x06, 0x00);
        W8(0x0263, 0xFF);
        W8(0x0262, 0xA0);
        CODE_13F5FE();
        if (R8(0x02AC) != 0) return; // CODE_13F571
        W8(0xE1, 0xE8);
        W8(0xE2, 0xC8);
    }

    // CODE_13F5FE: CODE_14EAFB for Layer 2.
    void CODE_13F5FE() {
        x = 0x00;
        W8(0x0264, x);
        CODE_13F6F7();
        CODE_13F77D();
        x = 0x00;
        CODE_13F674();
        a = R8(0x0261);
        if (Cmp(a, R8(0x025A)) == 0) {
            a = R8(0x0262);
            c = false;
            Adc(0x20);
            if (Cmp(a, R8(0x025B)) == 0) goto CODE_13F624;
        }
        // CODE_13F63B
        a = R8(0x025B) & 0x20;
        if (a != 0) return;
        a = R8(0x0257);
        if (Cmp(a, R8(0x0263)) == 0) goto CODE_13F624;
        x = 0x00;
        RowPointerDown(0x0257); // CODE_13F6D0
        return;
    CODE_13F624:
        a = R8(0x06);
        x = a;
        if (x != 0) W8(0xE1, R8(0x0519));
        Inc(0x0264); // CODE_13F62E
        W8(0x02AC, 0x00);
        W8(0x02B0, 0x00);
        W8(0x02B1, 0x00);
    }

    // CODE_13F674 / CODE_15866E (CODE_14EB5F's shape): the address one row
    // on -- lo += $20 at table+1+x, carrying into the address byte (X = 0)
    // or into the wrapped scroll-back copy at copies+x-1.
    void AddressDown(uint32_t hi, uint32_t copies) {
        a = R8(hi + 1 + x);
        c = false;
        Adc(0x20);
        W8(hi + 1 + x, a);
        if (!c) return;
        if (x == 0) {
            a = R8(hi);
            c = false;
            Adc(0x01);
            W8(hi, a);
            return;
        }
        --x;
        a = R8(copies + x);
        c = false;
        Adc(0x01);
        if (Cmp(a, 0x04) == 0) {
            a = 0x08;
        } else if (Cmp(a, 0x0C) == 0) {
            a = 0x00;
        }
        W8(copies + x, a);
    }
    void CODE_13F674() { AddressDown(0x025A, 0x02B9); }

    // CODE_13F6D0 / CODE_1586CA (CODE_14EBB1's shape): the next row pointer.
    void RowPointerDown(uint32_t table) {
        a = R8(table + x);
        c = false;
        Adc(0x10);
        W8(table + x, a);
        a &= 0xF0;
        if (Cmp(a, 0xF0) != 0) return;
        a = static_cast<uint8_t>(R8(table + x) & 0x0F);
        W8(table + x, a);
        a = Inc(table + x);
        if (Cmp(a, 0x0A) == 0) {
            a = 0x00;
            W8(table + x, a);
        }
    }

    // The name-table wrap CODE_14EBCF, CODE_13F6F7 and CODE_1586F1 share
    // for X = 0 ($FF -> $0B, $04 -> $08, $0C -> $00).
    void WrapAddressHi() {
        if (Cmp(a, 0xFF) == 0) {
            a = 0x0B;
        } else if (Cmp(a, 0x04) == 0) {
            a = 0x08;
        } else if (Cmp(a, 0x0C) == 0) {
            a = 0x00;
        }
    }

    // CODE_13F6F7: $0269-$026B = row $0257,x's screen of the background
    // table, $0256 its first cell, $025A/$025B the address.
    void CODE_13F6F7() {
        const uint8_t savedX = x; // PHX
        a = R8(0x0257 + x) & 0x0F;
        y = a;
        W8(0x0269, R8(Db(0x11AAF0) + y));
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        Asl(); Asl(); Asl(); Asl();
        c = false;
        Adc(R8(Db(0x11AAFB) + y));
        W8(0x026A, a);
        W8(0x026B, 0x7F);
        a = R8(0x0257 + x) & 0xF0;
        W8(0x0256, a);
        if (x == 0) {
            a = R8(0x025A);
            WrapAddressHi();
        } else {
            --x; // CODE_13F73E
            a = R8(0x02B9 + x);
        }
        W8(0x025A, a); // CODE_13F742
        x = savedX; // PLX
        a = R8(0x025B + x);
        W8(0x025B, a);
    }

    // CODE_13F77D: one BG2 row into the $7F0002 queue (a $40-byte record
    // whose length word is the DMA size), then CODE_13F862's $02C1 toggle.
    void CODE_13F77D() {
        x = R8(0x7F0000);
        W8(0xC4, R8(0x0269));
        W8(0xC5, R8(0x026A));
        W8(0xC6, R8(0x026B));
        W8(0x7F0002 + x, static_cast<uint8_t>(R8(0x025A) | 0x10));
        ++x;
        W8(0x7F0002 + x, R8(0x025B));
        ++x;
        W8(0x7F0002 + x, 0x00);
        ++x;
        W8(0x7F0002 + x, 0x40);
        ++x;
        W8(0x0255, 0x00);
        W8(0xE3, 0x0F);
        do {
            // CODE_13F7B8
            W8(0x00, R8(kLayer2Map16DataPtrLo));
            W8(0x01, R8(kLayer2Map16DataPtrHi));
            W8(0x02, R8(kLayer2Map16DataPtrBank));
            y = R8(0x0256);
            const uint16_t a16 = static_cast<uint16_t>(Lda16Long(0xC4, y) & 0x00FF);
            uint16_t y16;
            if (a16 == 0x00FF) {
                W16(0x00, R16(0x13A613));
                W16(0x02, 0x0013); // LDA #DATA_13A615>>16 / STA $02, 16-bit: $03 too
                y16 = 0x0000;
            } else {
                y16 = static_cast<uint16_t>(a16 << 3); // CODE_13F7E6
            }
            // CODE_13F7EA
            if ((R16(0x02C1) & 0x00FF) != 0) y16 = static_cast<uint16_t>(y16 + 4);
            uint16_t x16 = x;
            do {
                // CODE_13F7F6
                W16(0x7F0002 + x16, R16(Long(0x00) + y16));
                Inc(0x0255);
                x16 = static_cast<uint16_t>(x16 + 2);
                y16 = static_cast<uint16_t>(y16 + 2);
                a = R8(0x0255);
                Lsr();
            } while (c);
            Inc(0x0256);
            // SEP #$30
            x = static_cast<uint8_t>(x16);
            y = static_cast<uint8_t>(y16);
            a = R8(0x0255);
            Cmp(a, 0x20);
        } while (!c);
        W8(0x7F0002 + x, 0xFF);
        a = x;
        W8(0x7F0000, a);
        // BRA CODE_13F862
        W8(0x02C1, static_cast<uint8_t>(R8(0x02C1) ^ 0x01));
    }

    // =====================================================================
    // Layer 3 (bank $15, lines 34918-35525)
    // =====================================================================

    // CODE_158000: Layer 2's structure again, for Layer 3.
    void CODE_158000() {
        if (R8(0x0724) == 0) {
            if (R8(Ram::Level_IsAnInteriorAreaFlag) != 0) {
                for (x = 0x02; !Neg(x); --x) W8(0x0725 + x, R8(0x02B2 + x)); // CODE_15800C
            } else {
                x = R8(0x0535); // CODE_158017
                W8(0x0725, R8(0x11D01A + x));
                W8(0x0726, R8(0x11D024 + x));
                W8(0x0727, R8(0x11D02E + x));
            }
            // CODE_15802F
            a = R8(0x0535);
            y = 0x01;
            CODE_158107();
            const uint8_t level = R8(Ram::Level_CurrentLevel);
            if ((level == Def::LevelID_3_1 || level == Def::LevelID_3_2 || level == Def::LevelID_5_1) &&
                R8(Ram::Level_CurrentSublevelOfLevel) == 0) {
                W8(Ram::Global_Layer3YPosLo, 0x10);
            } else {
                W8(Ram::Global_Layer3YPosLo, 0x00); // CODE_158052
            }
            // CODE_158055
            W8(Ram::Global_Layer3YPosHi, 0x00);
            Inc(0x0724);
            a = R8(0x0535);
            W8(0x0728, a);
            a = 0x01;
            W8(0x0729, a);
            Lsr();
            W8(0x06, a);
            W8(0x072A, 0xFF);
            W8(0x072B, 0x0F);
            CODE_158083();
            CODE_1583F2();
        }
        // CODE_158079
        CODE_1581BD();
        a = R8(0x0729);
    }

    // CODE_158083: CODE_13F07D for Layer 3 ($072C, $0725).
    void CODE_158083() {
        a = R8(0x0535);
        bool skip = false;
        if (a == 0) {
            if (Neg(R8(0x072C))) skip = true;
            else a = R8(0x0535);
        }
        if (!skip && Cmp(a, R8(Ram::Level_ScreensInLvl)) == 0 && !Neg(R8(0x072C))) skip = true;
        if (!skip) {
            ApplyScrollToColumns(0x072C, 0x0725); // CODE_15809D
            if (Neg(R8(0x072C))) {
                Dec(0x0728);
                W8(Ram::Global_Layer3XPosHi, static_cast<uint8_t>(R8(Ram::Global_Layer3XPosHi) ^ 0x01));
                W8(0x072B, 0x01);
            }
        }
        // CODE_158100
        W8(0x072C, 0x00);
        CODE_15832E();
    }

    // CODE_158107: Layer 3's starting page.
    void CODE_158107() {
        Lsr();
        if (!c) {
            if (Cmp(y, 0x01) == 0 || R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0) {
                W8(Ram::Global_Layer3XPosHi, 0x01); // CODE_158113
            } else {
                W8(Ram::Global_Layer3XPosHi, 0x00); // CODE_15811A
            }
            W8(Ram::Global_Layer3YPosHi, 0x00); // CODE_15811D
            a = 0x00;
        } else {
            if (Cmp(y, 0x01) == 0) { // CODE_158124
                W8(Ram::Global_Layer3XPosHi, 0x01); // CODE_15812D
                W8(Ram::Global_Layer3YPosHi, 0x01);
                W8(Ram::Global_Layer3XPosLo, 0x40);
            } else {
                W8(Ram::Global_Layer3XPosHi, 0x00);
            }
            a = R8(Db(0x119B3C) + y); // CODE_15813A
        }
        W8(0x0730, a); // CODE_15813D
    }

    // CODE_1581BD: one Layer 3 column.
    void CODE_1581BD() {
        x = 0x00;
        W8(0x0739, x);
        W8(0x073A, x);
        W8(0xD8, x);
        CODE_158236();
        CODE_15826D();
        a = R8(0x0730);
        Cmp(a, R8(0x073B)); // BNE / BRA: both reach CODE_1581F1
        // CODE_1581F1
        a = R8(0x0725);
        if (Cmp(a, R8(0x072A)) == 0) {
            // CODE_1581E4
            W8(0x0729, 0x00);
            W8(0x0736, 0x00);
            W8(0x0738, 0x00);
            Inc(0x0739);
            return;
        }
        x = 0x00;
        NextColumn(0x0725); // CODE_15821B
    }

    // CODE_158236: the Layer 3 table's screen and the column's address.
    void CODE_158236() {
        W8(0x0F, y);
        a = R8(0x0725 + x) & 0x0F;
        y = a;
        W8(0x073F, R8(Db(0x11AB1B) + y));
        W8(0x0740, R8(Db(0x11AB25) + y));
        W8(0x0741, 0x7F);
        a = R8(0x0725 + x);
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(0x0742, a);
        Asl();
        W8(0x073C, a);
        y = 0x00;
        a = R8(0x0725 + x);
        Lsr();
        if (!c) y = 0x04;
        W8(0x073B, y); // CODE_158267
        y = R8(0x0F);
    }

    // CODE_15826D: one BG3 column into the $7F0802 stripe queue.
    void CODE_15826D() {
        const uint32_t table = Ram::Global_Layer3TilemapStripeImageUploadTable; // $7F0802
        x = R8(Ram::Global_Layer3BGStripeImageUploadIndexLo);
        W8(0xC4, R8(0x073F));
        W8(0xC5, R8(0x0740));
        W8(0xC6, R8(0x0741));
        {
            uint16_t a16 = static_cast<uint16_t>(R16(0x073B) + 0x0048);
            W16(table + x, a16);
            a16 = static_cast<uint16_t>((a16 >> 8) | (a16 << 8));
            a16 = static_cast<uint16_t>(a16 + 0x0001);
            a16 = static_cast<uint16_t>((a16 >> 8) | (a16 << 8));
            W16(table + 0x40 + x, a16);
            x = static_cast<uint8_t>(x + 2);
            W16(table + x, 0x3C00);
            W16(table + 0x40 + x, 0x3C00);
            x = static_cast<uint8_t>(x + 2);
        }
        W8(0x0743, 0x00);
        W8(0x074F, 0x00);
        do { // CODE_1582AF
            W8(0x00, R8(0x0744));
            W8(0x01, R8(0x0745));
            W8(0x02, R8(0x0746));
            y = R8(0x0742);
            uint16_t a16 = static_cast<uint16_t>(Lda16Long(0xC4, y) & 0x00FF);
            uint16_t y16;
            if (a16 == 0x00FF) {
                W16(0x00, R16(0x15934F));
                W16(0x02, 0x0015); // 16-bit store: $03 too
                y16 = 0x0000;
            } else {
                y16 = static_cast<uint16_t>(a16 << 3); // CODE_1582DD
            }
            // CODE_1582E1
            const uint32_t src = Long(0x00);
            W16(table + x, R16(src + y16));
            W16(table + 0x40 + x, R16(src + y16 + 2));
            W16(table + 0x02 + x, R16(src + y16 + 4));
            W16(table + 0x42 + x, R16(src + y16 + 6));
            y = static_cast<uint8_t>(y16 + 6);
            Inc(0x0743);
            x = static_cast<uint8_t>(x + 4);
            a = R8(0x0742);
            c = false;
            Adc(0x10);
            W8(0x0742, a);
            a = R8(0x0743);
            Cmp(a, 0x0F);
        } while (!c);
        W8(table + 0x40 + x, 0xFF);
        a = x;
        c = false;
        Adc(0x40);
        W8(Ram::Global_Layer3BGStripeImageUploadIndexLo, a);
        Inc(0x073A);
    }

    // CODE_15832E: Layer 3's X from Layer 1's (quarter speed, offset per
    // screen by DATA_15832A, or locked indoors).
    void CODE_15832E() {
        // DATA_15832A and the byte before it (CODE_158236's RTL, $6B): X can
        // be -1, and LDA.l DATA_15832A,x then reads that byte.
        static constexpr uint8_t kDATA_158329[] = {0x6B, 0x00, 0x40, 0x80, 0xC0}; // $158329
        const uint8_t screen = R8(0x0535);
        const uint8_t hi = R8(Ram::Global_Layer1XPosHi);
        const uint8_t lo = R8(Ram::Global_Layer1XPosLo);
        if (R8(Ram::Level_IsAnInteriorAreaFlag) != 0) {
            W8(Ram::Global_Layer3XPosLo, lo);
            W8(Ram::Global_Layer3XPosHi, hi);
        } else if (!(screen & 0x04) && (screen & 0x07) == 0 && hi == 0) {
            W8(Ram::Global_Layer3XPosHi, 0x00);
            W8(Ram::Global_Layer3XPosLo, static_cast<uint8_t>((lo >> 2) | 0xC0));
        } else if ((screen & 0x04) && screen == 0x04 && hi == 0) { // CODE_158399
            W8(Ram::Global_Layer3XPosHi, 0x01);
            W8(Ram::Global_Layer3XPosLo, static_cast<uint8_t>((lo >> 2) | 0xC0));
        } else {
            // CODE_158365 (pages 1-3) / CODE_1583B6 (page 4 on)
            W8(Ram::Global_Layer3XPosHi, (screen & 0x04) ? 0x00 : 0x01);
            W8(Ram::Global_Layer3XPosLo, static_cast<uint8_t>(lo >> 2));
            x = screen & 0x03;
            const bool dec = (screen & 0x01) ? hi != 0 : hi == 0; // CODE_15838B / CODE_1583DA
            if (dec) --x;
            // CODE_15838C / CODE_1583DB: X = $FF reads the byte before the table
            a = T(kDATA_158329, static_cast<uint8_t>(x + 1));
            c = false;
            Adc(R8(Ram::Global_Layer3XPosLo));
            W8(Ram::Global_Layer3XPosLo, a);
        }
        // CODE_1583E6
        W8(0x0750, R8(Ram::Global_Layer3XPosLo) & 0xF0);
        W8(0x0751, 0x00);
    }

    // CODE_1583F2: $0744-$0746 = this sublevel's Layer 3 Map16 tiles.
    void CODE_1583F2() {
        x = R8(0x11D098 + R8(Ram::Level_CurrentLevel));
        a = x;
        c = false;
        Adc(R8(Ram::Level_CurrentSublevelOfLevel));
        x = a;
        a = R8(0x15916B + x);
        Asl();
        x = a;
        W8(0x0744, R8(0x159233 + x));
        ++x;
        W8(0x0745, R8(0x159233 + x));
        W8(0x0746, 0x15); // DATA_159237>>16
    }

    // --- Layer 3, vertical levels (lines 35535-35816) ---------------------

    // CODE_158500: CODE_13F500 for Layer 3 -- the $7FC000 table into the
    // $7F0802 queue; $0725-$0727 the row pointers, $073B:$073C the address
    // (VRAM high byte + $48), $0747/$073D the scroll-back copies.
    void CODE_158500() {
        if (R8(0x0724) == 0) {
            W8(0x073B, 0x02);
            if (R8(Ram::Level_IsAnInteriorAreaFlag) == 0) {
                x = R8(0x0535);
                a = R8(0x11D038 + x);
                W8(0x0725, a);
                W8(0x0726, a);
                W8(0x0727, R8(0x11D042 + x));
            }
            // CODE_158523
            a = R8(0x0535);
            y = 0x00;
            CODE_158107();
            W8(0x0747, 0x02);
            W8(0x0748, 0x00);
            W8(0x073D, 0x20);
            W8(0x073E, 0xA0);
            Inc(0x0724);
            W8(0xE2, 0xE0);
            a = 0x01;
            W8(0xE4, a);
            W8(0x0729, a);
            Lsr();
            W8(0x073C, a);
            CODE_1583F2();
        }
        // CODE_158554
        W8(0x06, 0x00);
        W8(0x072A, 0xFF);
        W8(0x072B, 0xA0);
        CODE_1585F8();
        if (R8(0x0729) != 0) return; // CODE_158571
        W8(0xE1, 0xE8);
        W8(0xE2, 0xC8);
    }

    // CODE_1585F8: CODE_13F5FE for Layer 3.
    void CODE_1585F8() {
        x = 0x00;
        W8(0x0739, x);
        CODE_1586F1();
        CODE_15876F();
        x = 0x00;
        AddressDown(0x073B, 0x0747); // CODE_15866E
        a = R8(0x0730);
        if (Cmp(a, R8(0x073B)) == 0) {
            a = R8(0x072B);
            c = false;
            Adc(0x20);
            if (Cmp(a, R8(0x073C)) == 0) goto CODE_15861E;
        }
        // CODE_158635
        a = R8(0x073C) & 0x20;
        if (a != 0) return;
        a = R8(0x0725);
        if (Cmp(a, R8(0x072A)) == 0) goto CODE_15861E;
        x = 0x00;
        RowPointerDown(0x0725); // CODE_1586CA
        return;
    CODE_15861E:
        a = R8(0x06);
        x = a;
        if (x != 0) W8(0xE1, R8(0x0519));
        Inc(0x0739); // CODE_158628
        W8(0x0729, 0x00);
        W8(0x0736, 0x00);
        W8(0x0738, 0x00);
    }

    // CODE_1586F1: $073F-$0741 = row $0725,x's screen of the Layer 3
    // table, $0742 its first cell, $073B/$073C the address.
    void CODE_1586F1() {
        const uint8_t savedX = x; // PHX
        a = R8(0x0725 + x) & 0x0F;
        y = a;
        W8(0x073F, R8(Db(0x11AB1B) + y));
        W8(0x0740, R8(Db(0x11AB25) + y));
        W8(0x0741, 0x7F);
        a = R8(0x0725 + x) & 0xF0;
        W8(0x0742, a);
        if (x == 0) {
            a = R8(0x073B);
            WrapAddressHi();
        } else {
            --x; // CODE_158730
            a = R8(0x0747 + x);
        }
        W8(0x073B, a); // CODE_158734
        x = savedX; // PLX
        a = R8(0x073C + x);
        W8(0x073C, a);
    }

    // CODE_15876F: one BG3 row into the $7F0802 queue.
    void CODE_15876F() {
        const uint32_t table = Ram::Global_Layer3TilemapStripeImageUploadTable; // $7F0802
        x = R8(Ram::Global_Layer3BGStripeImageUploadIndexLo);
        W8(0xC4, R8(0x073F));
        W8(0xC5, R8(0x0740));
        W8(0xC6, R8(0x0741));
        a = R8(0x073B);
        c = false;
        Adc(0x48);
        W8(table + x, a);
        ++x;
        W8(table + x, R8(0x073C));
        ++x;
        W8(table + x, 0x00);
        ++x;
        W8(table + x, 0x40);
        ++x;
        W8(0x0743, 0x00);
        W8(0xE3, 0x0F);
        do {
            // CODE_1587AB
            W8(0x00, R8(0x0744));
            W8(0x01, R8(0x0745));
            W8(0x02, R8(0x0746));
            y = R8(0x0742);
            const uint16_t a16 = static_cast<uint16_t>(Lda16Long(0xC4, y) & 0x00FF);
            uint16_t y16;
            if (a16 == 0x00FF) {
                W16(0x00, R16(0x15934F));
                W16(0x02, 0x0015); // 16-bit store: $03 too
                y16 = 0x0000;
            } else {
                y16 = static_cast<uint16_t>(a16 << 3); // CODE_1587D9
            }
            // CODE_1587DD
            if ((R16(0x074F) & 0x00FF) != 0) y16 = static_cast<uint16_t>(y16 + 4);
            uint16_t x16 = x;
            do {
                // CODE_1587E9
                W16(table + x16, R16(Long(0x00) + y16));
                Inc(0x0743);
                x16 = static_cast<uint16_t>(x16 + 2);
                y16 = static_cast<uint16_t>(y16 + 2);
                a = R8(0x0743);
                Lsr();
            } while (c);
            Inc(0x0742);
            // SEP #$30
            x = static_cast<uint8_t>(x16);
            y = static_cast<uint8_t>(y16);
            a = R8(0x0743);
            Cmp(a, 0x20);
        } while (!c);
        W8(table + x, 0xFF);
        a = x;
        W8(Ram::Global_Layer3BGStripeImageUploadIndexLo, a);
        W8(0x074F, static_cast<uint8_t>(R8(0x074F) ^ 0x01));
    }

    // SMB2U_SetLevelMusic_Main ($14E32E): the sublevel's music, unless it
    // is already playing or star power is.
    void SMB2U_SetLevelMusic() {
        x = R8(0x11D098 + R8(Ram::Level_CurrentLevel));
        a = x;
        c = false;
        Adc(R8(Ram::Level_CurrentSublevelOfLevel));
        x = a;
        a = R8(0x11B839 + x);
        W8(0x0546, a);
        // CODE_14E341
        if (Cmp(a, R8(0x0547)) == 0) return;
        a = R8(Ram::Player_StarPowerTimer);
        Cmp(a, 0x08);
        if (c) return;
        a = R8(0x0546);
        W8(Ram::Global_MusicCh1, a);
        W8(0x0547, a);
    }
};

} // namespace

// ===========================================================================
// The stripe uploads (Game members: the VBlank routine runs them too)
// ===========================================================================

void Game::UploadLevelStripes_CODE_119451() {
    // CODE_119451 ($1193F5; line 2095): the Layer 1 stripe table at $0302,
    // fixed-size records ($44 bytes, $40 on a horizontal level outside a
    // vase), each: VRAM address, length-1 (big-endian), data. VMAIN
    // increments by 32 on a horizontal level (columns).
    uint8_t stride = 0x44;
    uint8_t vmain = 0x00;
    if (R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0x01 && R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
        stride = 0x40;
        vmain = 0x01;
    }
    W8(Ram::Global_ScratchRAM03, stride);
    W8(Ram::Global_ScratchRAM04, 0x00);
    W8(Reg::VRAMAddressIncrementValue, static_cast<uint8_t>(vmain | 0x80));
    W8(Dma::SourceBank(1), 0x00);
    W16(Dma::Parameters(1), static_cast<uint16_t>(((Reg::WriteToVRAMPortLo & 0x0000FF) << 8) + 0x01));
    const uint32_t base = StripeImageUploadTable::Base - 2; // [$00].LowByte-$02
    // `LDA.w table,x` with a 16-bit X and DB = $11: past $FFFF the address
    // carries into the next bank, as the scan can when records and stride
    // disagree (a vase on a horizontal level). Below $2000 bank $11 is WRAM.
    auto tbl8 = [&](uint32_t offset) { return R8(0x110000 + offset); };
    auto tbl16 = [&](uint32_t offset) {
        return static_cast<uint16_t>(tbl8(offset) | (tbl8(offset + 1) << 8));
    };
    uint16_t x = 0x0002;
    while (!(tbl8(base + x) & 0x80)) { // CODE_119482
        const uint16_t addr = tbl16(base + x);
        W16(Reg::VRAMAddressLo, static_cast<uint16_t>((addr >> 8) | (addr << 8)));
        const uint16_t header = tbl16(base + 2 + x);
        W16(Dma::SizeLo(1), static_cast<uint16_t>((((header >> 8) | (header << 8)) & 0x3FFF) + 1));
        W16(Dma::SourceLo(1), static_cast<uint16_t>(x + 0x0004 + base));
        LogStripe("L1", R16(Reg::VRAMAddressLo), R8(Reg::VRAMAddressIncrementValue), R16(Dma::SizeLo(1)),
                  static_cast<uint32_t>(x + 0x0004 + base));
        x = static_cast<uint16_t>(x + R16(Ram::Global_ScratchRAM03));
        W8(Reg::DMAEnable, 0x02);
    }
}

void Game::UpdateLayer2Tilemap() {
    // SMB2U_UpdateLayer2Tilemap_Main ($11945A; line 2153): the $7F0002
    // queue CODE_13F277 builds; records $44 bytes ($84 in a vase, $40 on
    // a horizontal level, $2C with the VCount split). The length word is
    // the DMA size itself.
    uint8_t stride = 0x44;
    uint8_t vmain = 0x80;
    if (R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) == 0x01) {
        stride = 0x84;
    } else if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
        stride = R8(Ram::Global_VCountTimerLo) != 0 ? 0x2C : 0x40;
        vmain = 0x81;
    }
    W8(Ram::Global_ScratchRAM03, stride);
    W8(Ram::Global_ScratchRAM04, 0x00);
    W8(Reg::VRAMAddressIncrementValue, vmain);
    W8(Dma::SourceBank(1), 0x7F);
    W16(Dma::Parameters(1), static_cast<uint16_t>(((Reg::WriteToVRAMPortLo & 0x0000FF) << 8) + 0x01));
    uint16_t x = 0x0002;
    while (!(R8(0x7F0000 + x) & 0x80)) { // CODE_1194F0
        const uint16_t addr = R16(0x7F0000 + x);
        W16(Reg::VRAMAddressLo, static_cast<uint16_t>((addr >> 8) | (addr << 8)));
        const uint16_t size = R16(0x7F0002 + x);
        W16(Dma::SizeLo(1), static_cast<uint16_t>((size >> 8) | (size << 8)));
        W16(Dma::SourceLo(1), static_cast<uint16_t>(x + 0x0004));
        LogStripe("L2", static_cast<uint16_t>((addr >> 8) | (addr << 8)), 0, static_cast<uint16_t>((size >> 8) | (size << 8)),
                  0x7F0000u + x + 0x0004);
        x = static_cast<uint16_t>(x + R16(Ram::Global_ScratchRAM03));
        W8(Reg::DMAEnable, 0x02);
    }
}

void Game::UpdateLayer3Tilemap() {
    // SMB2U_UpdateLayer3Tilemap_Main ($158419; line 35471): the same for
    // the $7F0802 queue CODE_15826D builds.
    uint8_t stride = 0x44;
    uint8_t vmain = 0x00;
    if (R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) == 0x01) {
        stride = 0x84;
    } else if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
        stride = 0x40;
        vmain = 0x01;
    }
    W8(Ram::Global_ScratchRAM03, stride);
    W8(Ram::Global_ScratchRAM04, 0x00);
    W8(Reg::VRAMAddressIncrementValue, static_cast<uint8_t>(vmain | 0x80));
    W8(Dma::SourceBank(1), 0x7F);
    W16(Dma::Parameters(1), static_cast<uint16_t>(((Reg::WriteToVRAMPortLo & 0x0000FF) << 8) + 0x01));
    const uint32_t table = Ram::Global_Layer3TilemapStripeImageUploadTable; // $7F0802
    uint16_t x = 0x0002;
    while (!(R8(table - 2 + x) & 0x80)) { // CODE_15844F
        const uint16_t addr = R16(table - 2 + x);
        W16(Reg::VRAMAddressLo, static_cast<uint16_t>((addr >> 8) | (addr << 8)));
        const uint16_t size = R16(table + x);
        W16(Dma::SizeLo(1), static_cast<uint16_t>((size >> 8) | (size << 8)));
        W16(Dma::SourceLo(1), static_cast<uint16_t>(x + 0x0004 + 0x0800));
        LogStripe("L3", static_cast<uint16_t>((addr >> 8) | (addr << 8)), 0, static_cast<uint16_t>((size >> 8) | (size << 8)),
                  0x7F0000u + x + 0x0004 + 0x0800);
        x = static_cast<uint16_t>(x + R16(Ram::Global_ScratchRAM03));
        W8(Reg::DMAEnable, 0x02);
    }
}

// ===========================================================================
// The loops (CODE_118257 and CODE_11833B, the loader's two tails)
// ===========================================================================

void Game::StreamLevel_CODE_118257() {
    // CODE_118257 ($118257; line 327): a horizontal level, a column a pass.
    StreamLevelPasses(false);
}

void Game::StreamLevelVertical_CODE_11833B() {
    // CODE_11833B ($118329; line 422): a vertical level, a row a pass --
    // the same loop around the vertical streamers.
    StreamLevelPasses(true);
}

void Game::StreamLevelPasses(bool vertical) {
    // With NMI off, upload and build until Layer 1's streamer sets $13.
    // SOUP_SMB2U_STREAM_TRACE=1 prints Layer 1's state each pass and gives
    // up after 400 passes (the cartridge never needs more than a few dozen).
    static const bool trace = std::getenv("SOUP_SMB2U_STREAM_TRACE") != nullptr;
    int passes = 0;
    do {
        if (trace) {
            std::fprintf(stderr, "pass %d: CE=%02X CF=%02X D0=%02X 0507=%02X 0508=%02X D1=%02X D2=%02X 0506=%02X 053C=%02X\n",
                         passes, R8(0xCE), R8(0xCF), R8(0xD0), R8(0x0507), R8(0x0508), R8(0xD1), R8(0xD2),
                         R8(0x0506), R8(0x053C));
            if (++passes > 400) break;
        }
        W8(Reg::HDMAEnable, 0x00);
        WriteNmiTimen(0x00);
        UploadLevelStripes_CODE_119451();
        UpdateLayer2Tilemap();
        UpdateLayer3Tilemap();
        W8(Ram::Global_StripeImageUploadIndexLo, 0x00);
        W8(Ram::Global_StripeImageUploadIndexHi, 0x00);
        W8(0x7F0000, 0x00);
        W8(0x7F0001, 0x00);
        W8(Ram::Global_Layer3BGStripeImageUploadIndexLo, 0x00);
        W8(Ram::Global_Layer3BGStripeImageUploadIndexHi, 0x00);
        W8(StripeImageUploadTable::LowByte(0), 0xFF); // DEC: $00 -> $FF
        W8(0x7F0002, 0xFF);
        W8(Ram::Global_Layer3TilemapStripeImageUploadTable, 0xFF);
        LayerStreamer streamer(bus_);
        if (vertical) {
            streamer.Layer1Vertical();
            streamer.Layer2Vertical();
            streamer.Layer3Vertical();
        } else {
            streamer.Layer1();
            streamer.Layer2();
            streamer.Layer3();
        }
        streamer.SetLevelMusic();
    } while (R8(0x0013) == 0);
}

void Game::DebugStreamLevel(const std::vector<std::pair<uint32_t, uint8_t>>& beforeLoad) {
    // M2 Units 3 and 5's gate: the preview's Layer 2 decode, the loader's
    // terrain pass and graphics half (DebugLoadLevel), then the level's
    // streaming loop, as oracle_level.run_stream runs them.
    DecodeLayer2Backgrounds_CODE_12FD9A();
    DebugLoadLevel(beforeLoad);
    if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
        StreamLevel_CODE_118257();
    } else {
        StreamLevelVertical_CODE_11833B();
    }
}

} // namespace Games::SMB2U
