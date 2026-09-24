// SMB2U's Layer 2 background decoder (M2 Unit 3a): CODE_12FD9A, run by the
// level preview CODE_118921 when a new level is entered -- clear the
// Layer 2 Map16 table ($7F2000, $A000 bytes of $FF, CODE_12F29A), then run
// every sublevel's background object stream (headers DATA_139E16/139EE8,
// SMB2U_LoadLayer2BGHeader's) through the bank-$13 interpreter
// CODE_139729. The Layer 2 streamer (CODE_13F000, Unit 3b) builds BG2's
// tilemap from the result.
//
// Translated at register level (RegisterMachine.h), like the level decoder
// it mirrors (LevelLoad.cpp): the same object-stream shape, the same kind
// of handlers, values passed in A/X/Y and the carry.
//
// Checked like Unit 1: Tools/Smb2uIndex/oracle_level.py runs CODE_12FD9A
// in the cartridge's code from a snapshot, Game::DebugDecodeLayer2 runs
// this file, and decode_sweep.py --layer2 compares WRAM on every level and
// sublevel.
//
// Line numbers are Routine_Macros_SMB2U.asm's; `$xxxxxx` are SMAS (USA)
// addresses from Tools/Smb2uIndex/labels.json (bank $13 is unshifted).
// DB = $11 throughout. Bank $13's data (DATA_139E00 up to CODE_13DC00) is
// read through the bus (manifest SMB2U_Bank13Layer2Data); the small tables
// between code are transcribed and byte-checked by check_tables.py.

#include "Games/SMB2U/Game.h"

#include <initializer_list>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB2U/RegisterMachine.h"

namespace Games::SMB2U {

namespace {

// --- tables between code (Tools/Smb2uIndex/check_tables.py) ---
constexpr uint8_t kDATA_1393DA[] = {0x3C, 0x02}; // $1393DA
constexpr uint8_t kDATA_139431[] = {0xFF, 0x2A, 0xFF, 0xFF, 0xFF, 0xFF, 0x2D, 0xFF}; // $139431
constexpr uint8_t kDATA_139723[] = {0x00, 0x10, 0x20, 0x30, 0x40, 0x50}; // $139723

// TABLES

class Layer2Decoder : RegisterMachine {
public:
    explicit Layer2Decoder(Soup::Bus& bus) : RegisterMachine(bus, "Layer2Decode") {}

    void DecodeAllSublevels() { CODE_12FD9A(); }

private:
    // =====================================================================
    // CODE_12FD9A: every sublevel's Layer 2 background, highest first
    // (lines 20588-20616).
    // =====================================================================
    void CODE_12FD9A() {
        CODE_12F29A();
        const uint8_t savedSublevel = R8(Ram::Level_CurrentSublevelOfLevel); // PHA
        x = R8(Ram::Level_CurrentLevel);
        a = R8(0x11CF30 + x);
        W8(Ram::Level_CurrentSublevelOfLevel, a);
        do { // CODE_12FDAB
            x = R8(Ram::Level_CurrentLevel);
            a = R8(0x139E00 + x);
            c = false;
            Adc(R8(Ram::Level_CurrentSublevelOfLevel));
            x = a;
            a = R8(0x139E16 + x);
            W8(0x05, a);
            a = R8(0x139EE8 + x);
            W8(0x06, a);
            a = R8(0x139E15);
            W8(0x07, a);
            W8(0xE9, 0x00);
            W8(0xE6, 0x00);
            W8(0xE5, 0x00);
            W8(0x04, 0x00);
            CODE_139729();
        } while (!Neg(Dec(Ram::Level_CurrentSublevelOfLevel)));
        a = savedSublevel; // PLA
        W8(Ram::Level_CurrentSublevelOfLevel, a);
    }

    // CODE_12F29A: $7F2000-$7FBFFF <- $FF (lines 18932-18944).
    void CODE_12F29A() {
        W16(0x00, 0xA000);
        W16(0x02, 0xFFFF); // LDA #$00FF / XBA / ORA #$00FF
        y = static_cast<uint8_t>(Ram::Global_Layer2Map16Table >> 16);
        InitializeSelectedRAM_Entry2(static_cast<uint16_t>(Ram::Global_Layer2Map16Table & 0xFFFF));
        SetA16(R16(0x00)); // A still holds the size
    }

    // =====================================================================
    // CODE_139729: one sublevel's background stream (lines 23525-23600).
    // Its header's second byte, if bit 7 is clear, names a whole-screen
    // fill pattern (CODE_13986E) first.
    // =====================================================================
    void CODE_139729() {
        W8(0xE9, 0x00);
        y = 0x01;
        a = LdaLong(0x05) & 0x80;
        if (a == 0) CODE_13986E();
        Inc(0x04);
        for (;;) {
            // CODE_139738
            y = R8(0x04);
            for (;;) { // CODE_13973A
                ++y;
                a = LdaLong(0x05);
                if (Cmp(a, 0xFF) == 0) return; // RTL
                // CODE_139742
                a = LdaLong(0x05) & 0x0F;
                W8(0xE5, a);
                a = LdaLong(0x05) & 0xF0;
                if (Cmp(a, 0xF0) != 0) break;
                a = R8(0xE5);
                W8(0x08, y);
                CODE_1397C1();
                CODE_13992F();
                y = R8(0x08);
            }
            // CODE_13975E
            W8(0xE6, a);
            ++y;
            W8(0x04, y);
            CODE_1397D3();
            a = LdaLong(0x05);
            Lsr(); Lsr(); Lsr(); Lsr();
            W8(0x050F, a);
            Cmp(a, 0x07);
            if (c) {
                // CODE_1397A2
                a = LdaLong(0x05) & 0x0F;
                W8(0x050E, a);
                a = R8(0x050F);
                c = true;
                Sbc(0x07);
                W8(0x050F, a);
                CODE_139300();
                continue;
            }
            const uint8_t pushed = a; // PHA
            a = LdaLong(0x05) & 0x0F;
            W8(0x050F, a);
            a = pushed; // PLA
            if (a == 0) {
                // CODE_1397B8
                a = R8(0x050F);
                CODE_139309();
                continue;
            }
            if (Cmp(a, 0x01) == 0) {
                CODE_139318();
                continue;
            }
            // CODE_139788
            if (!Neg(Cmp(a, 0x07))) continue; // BPL CODE_13979F (never: A < 7 here)
            --a;
            x = a;
            a = R8(0x050F);
            c = false;
            Adc(T(kDATA_139723, x));
            W8(0x050F, a);
            CODE_139318();
        }
    }

    // CODE_1397C1: a $Fx command -- skip one or two screens.
    void CODE_1397C1() {
        Asl();
        x = a;
        switch (x >> 1) { // JMP (DATA_1397C6,x)
        case 0: CODE_1397CC(); return;
        case 1: Inc(0xE9); CODE_1397CC(); return; // CODE_1397CA
        default: DispatchOverrun("DATA_1397C6", x);
        }
    }
    void CODE_1397CC() {
        Inc(0xE9);
        a = 0x00;
        W8(0xE6, a);
    }

    // CODE_1397D3 / CODE_1397DC: $E7 = $E6 + $E5; [$01] = screen X of
    // this sublevel's Layer 2 Map16 table ($7F2000 + sublevel * $1000).
    void CODE_1397D3() {
        x = R8(0xE9);
        a = R8(0xE6);
        c = false;
        Adc(R8(0xE5));
        W8(0xE7, a);
        CODE_1397DC();
    }
    void CODE_1397DC() {
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        Asl(); Asl(); Asl(); Asl();
        c = false;
        Adc(R8(Db(0x11AAFB) + x));
        W8(0x02, a);
        a = R8(Db(0x11AAF0) + x);
        W8(0x01, a);
        a = static_cast<uint8_t>(Ram::Global_Layer2Map16Table >> 16);
        W8(0x03, a);
    }

    // CODE_13992F: after a command, the next byte may name a fill pattern.
    void CODE_13992F() {
        y = static_cast<uint8_t>(R8(0x08) + 1);
        a = LdaLong(0x05) & 0x80;
        if (a == 0) CODE_13986E();
        Inc(0x08);
    }

    // =====================================================================
    // CODE_13986E: fill every still-empty ($FF) cell of the sublevel with a
    // repeating pattern from DATA_13C661 (lines 23719-23848).
    // =====================================================================
    void CODE_13986E() {
        a = LdaLong(0x05) & 0x7F;
        Asl();
        x = a;
        a = R8(0x13C661 + x);
        W8(0xC4, a);
        ++x;
        a = R8(0x13C661 + x);
        W8(0xC5, a);
        a = 0x13; // DATA_13C6AF>>16
        W8(0xC6, a);
        y = 0x00;
        a = LdaLong(0xC4) & 0xF0;
        W8(0x02DC, a);
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(0x02DE, a);
        a = LdaLong(0xC4) & 0x0F;
        W8(0x02DD, a);
        Inc(0x02DD);
        W8(0x0C, 0x00);
        W8(0x0E, 0x00);
        do { // CODE_1398A3
            W8(0x0D, 0x00);
            W8(0x0F, 0x00);
            CODE_139913();
            CODE_1398C4();
            CODE_1398D6();
            a = Inc(0x0C);
            if (!Neg(Cmp(a, R8(0x02DD)))) W8(0x0C, 0x00); // CMP $02DD / BMI keeps it
            // CODE_1398BB
            a = Inc(0x0E);
        } while (Cmp(a, 0x10) != 0);
    }

    // CODE_1398C4: $0F = the pattern's first row, $02DC.
    void CODE_1398C4() {
        a = R8(0x02DC);
        if (a == 0) return;
        do { // CODE_1398C9
            a = R8(0x0F);
            c = false;
            Adc(0x10);
            W8(0x0F, a);
        } while (Cmp(a, R8(0x02DC)) != 0);
    }

    // CODE_1398D6: one column of the pattern into the empty cells.
    void CODE_1398D6() {
        CODE_1398F7();
        do { // CODE_1398D9
            y = R8(0x0F);
            a = Ld01();
            if (Cmp(a, 0xFF) == 0) {
                y = R8(0x0D);
                a = LdaLong(0xC4);
                y = R8(0x0F);
                St01(a);
            }
            // CODE_1398E9
            Inc(0x0D);
            a = R8(0x0F);
            c = false;
            Adc(0x10);
            W8(0x0F, a);
        } while (Cmp(a, 0xF0) != 0);
    }

    // CODE_1398F7: $0D = the pattern column's first byte.
    void CODE_1398F7() {
        a = R8(0x0C);
        if (a != 0) {
            Asl(); Asl(); Asl(); Asl();
            W8(0x0D, a);
            x = R8(0x0C);
            for (;;) { // CODE_139903
                --x;
                if (Neg(x)) break;
                a = R8(0x0D);
                c = true;
                Sbc(R8(0x02DE));
                W8(0x0D, a);
            }
        }
        // CODE_139910
        Inc(0x0D);
    }

    // CODE_139913: [$01] = column $0E of screen $E9.
    void CODE_139913() {
        x = R8(0xE9);
        a = R8(Db(0x11AAF0) + x);
        c = false;
        Adc(R8(0x0E));
        W8(0x01, a);
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        Asl(); Asl(); Asl(); Asl();
        c = false;
        Adc(R8(Db(0x11AAFB) + x));
        W8(0x02, a);
        a = 0x7F;
        W8(0x03, a);
    }

    // =====================================================================
    // Dispatch (lines 22853-23035)
    // =====================================================================

    // CODE_139300: a sized object ($7x/$8x): a horizontal band.
    void CODE_139300() {
        Asl();
        x = a;
        switch (x >> 1) { // JMP (DATA_139305,x)
        case 0: case 1: CODE_1393DC(); return;
        default: DispatchOverrun("DATA_139305", x);
        }
    }

    // CODE_139309: a special object ($0x).
    void CODE_139309() {
        Asl();
        x = a;
        switch (x >> 1) { // JMP (DATA_13930E,x)
        case 0: CODE_139439(); return;
        case 1: case 2: case 3: case 4: CODE_139472(); return;
        default: DispatchOverrun("DATA_13930E", x);
        }
    }

    // CODE_139318: a regular object, by $050F (DATA_139320, 93 entries).
    void CODE_139318() {
        a = R8(0x050F);
        Asl();
        x = a;
        switch (R8(0x050F)) { // JMP (DATA_139320,x)
        case 0: case 10: case 20: case 21: case 56: CODE_1394CF(); return;
        case 1: case 22: case 40: CODE_1394B5(); return;
        case 2: case 48: CODE_1395AE(); return;
        case 3: case 11: case 64: case 73: CODE_13993E(); return;
        case 4: CODE_13997C(); return;
        case 5: case 6: case 7: case 8: case 9: case 23: case 24: case 25: case 26: case 27: case 28: case 29: case 30: case 31: case 32: case 33: case 34: case 35: case 37: case 38: case 39: case 41: case 42: case 43: case 44: case 45: case 46: case 47: case 53: case 54: case 55: case 61: case 62: case 71: case 72: case 75: case 76: case 77: case 79: case 80: case 81: case 82: case 83: case 84: case 85: case 86: case 87: case 88: case 89: case 90: case 91: case 92: CODE_1399A9(); return;
        case 12: case 13: case 17: case 18: case 78: CODE_13951D(); return;
        case 14: case 15: case 16: CODE_139A2A(); return;
        case 19: CODE_139AA2(); return;
        case 36: CODE_139AEF(); return;
        case 49: case 50: case 51: case 52: CODE_139B34(); return;
        case 57: case 58: case 59: case 60: CODE_139BA6(); return;
        case 63: CODE_139C94(); return;
        case 65: case 66: case 67: case 68: case 69: case 70: CODE_1394F6(); return;
        case 74: CODE_139D38(); return;
        default: DispatchOverrun("DATA_139320", x);
        }
    }

    // CODE_1393DC: rows of one 16-bit pattern ($3C3C or $0202) across the
    // screen, $050E+1 rows, wrapping to the next screen (lines 23035-23065).
    void CODE_1393DC() {
        a = LdaLong(0x05);
        c = true;
        Sbc(0x70);
        Lsr(); Lsr(); Lsr(); Lsr();
        x = a;
        a = T(kDATA_1393DA, x);
        W8(0x0712, a);
        a = R8(0x050E);
        W8(0x08, a);
        a = R8(0xE9);
        W8(0x0E, a);
        for (;;) { // CODE_1393F6
            x = R8(0x0E);
            CODE_1397DC();
            x = 0x07;
            a = R8(0xE7) & 0xF0;
            y = a;
            a = R8(0x0712);
            Xba();
            a = R8(0x0712);
            do { // CODE_139409 (REP #$20 / STA [$01],y)
                W16(Long(0x01) + y, A16());
                y = static_cast<uint8_t>(y + 2);
                --x;
            } while (!Neg(x));
            if (Neg(Dec(0x08))) return; // CODE_139430
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            Cmp(a, 0xF0);
            if (c) {
                a = Inc(0x0E);
                if (Cmp(a, 0x0A) == 0) return;
                a = 0x00;
            }
            // CODE_13942B
            W8(0xE7, a);
        }
    }

    // CODE_139439: the whole background from a pseudo-random pattern,
    // rows 0-2 of every screen (lines 23041-23068).
    void CODE_139439() {
        a = R8(0xE9);
        W8(0x0247, a);
        W8(0x0A, 0x80);
        W8(0x09, 0x31);
        for (;;) { // CODE_139446
            CODE_139705();
            a &= 0x07;
            x = a;
            a = T(kDATA_139431, x);
            St01(a);
            CODE_1396D2();
            Cmp(y, 0x30);
            if (!c) continue;
            a = y & 0x0F;
            y = a;
            CODE_1396B0();
            a = R8(0x0247);
            W8(0xE9, a);
            if (Cmp(a, 0x0A) != 0) continue;
            a = 0x00;
            W8(0xE9, a);
            W8(0xE6, a);
            W8(0xE5, a);
            return;
        }
    }

    // CODE_139472: a fixed list of (offset, tile) pairs from DATA_13DA0E;
    // $F0 steps to the next screen (lines 23072-23103).
    void CODE_139472() {
        W8(0x0E, 0x00);
        a = R8(0xE9);
        W8(0x0F, a);
        a = R8(0x050F);
        c = true;
        Sbc(0x01);
        Asl();
        x = a;
        a = R8(0x13DA0E + x);
        W8(0xC4, a);
        a = R8(0x13DA0F + x);
        W8(0xC5, a);
        a = 0x13; // DATA_13DA16>>16
        W8(0xC6, a);
        for (;;) { // CODE_139490
            y = R8(0x0E);
            a = LdaLong(0xC4);
            if (Cmp(a, 0xFF) == 0) return; // CODE_1394B4
            if (Cmp(a, 0xF0) == 0) {
                // CODE_1394A9
                x = Inc(0x0F);
                CODE_1397DC();
            } else {
                W8(0x0D, a);
                ++y;
                a = LdaLong(0xC4);
                y = R8(0x0D);
                St01(a);
                Inc(0x0E);
            }
            // CODE_1394B0
            Inc(0x0E);
        }
    }

    // Search helper: X = the last index <= `from` where DATA[x] == A, or
    // $FF (the CMP.l table,x / BEQ / DEX / BPL loops).
    void Find(uint32_t table, uint8_t from) {
        x = from;
        for (;;) {
            if (Cmp(a, R8(table + x)) == 0) return;
            --x;
            if (Neg(x)) return;
        }
    }

    // CODE_1394B5: a single tile (lines 23107-23120).
    void CODE_1394B5() {
        a = R8(0x050F);
        c = false;
        Adc(0x10);
        Find(0x13D464, 0x01); // CODE_1394BD
        // CODE_1394C6
        y = R8(0xE7);
        a = R8(0x13D466 + x);
        St01(a);
    }

    // CODE_1394CF: a two-tile horizontal pair (lines 23124-23145).
    void CODE_1394CF() {
        a = R8(0x050F);
        c = false;
        Adc(0x10);
        Find(0x13D468, 0x02); // CODE_1394D7
        // CODE_1394E0
        a = x;
        Asl();
        x = a;
        y = R8(0xE7);
        a = R8(0x13D46B + x);
        St01(a);
        ++x;
        CODE_1396B0();
        a = R8(0x13D46B + x);
        St01(a);
    }

    // CODE_1394F6: a two-tile vertical pair (lines 23149-23170).
    void CODE_1394F6() {
        a = R8(0x050F);
        c = false;
        Adc(0x10);
        Find(0x13D471, 0x05); // CODE_1394FE
        // CODE_139507
        a = x;
        Asl();
        x = a;
        y = R8(0xE7);
        a = R8(0x13D477 + x);
        St01(a);
        ++x;
        CODE_1396D2();
        a = R8(0x13D477 + x);
        St01(a);
    }

    // CODE_13951D: a 3x2 block -- the rocky wall's plants (lines 23174-23228).
    void CODE_13951D() {
        a = R8(0x050F);
        c = false;
        Adc(0x10);
        Find(0x13D497, 0x04); // CODE_139525
        // CODE_13952E
        a = x;
        Asl();
        W8(0x0E, a);
        Asl();
        W8(0x0F, a);
        c = false;
        Adc(R8(0x0E));
        x = a;
        y = R8(0xE7);
        W8(0x0E, y);
        W8(0x0F, 0x00);
        for (;;) { // CODE_13953F
            a = R8(0x0F);
            bool special = false;
            if (Cmp(a, 0x02) == 0) {
                const uint8_t savedX = x; // PHX
                CODE_139580();
                x = savedX; // PLX
                special = Cmp(a, 0x00) != 0;
            }
            if (!special) a = R8(0x13D49C + x); // CODE_13954E
            // CODE_139552
            St01(a);
            ++x;
            CODE_1396D2();
            a = R8(0x0F);
            special = false;
            if (Cmp(a, 0x02) == 0) {
                const uint8_t savedX = x;
                CODE_139580();
                x = savedX;
                special = Cmp(a, 0x00) != 0;
            }
            if (!special) a = R8(0x13D49C + x); // CODE_139567
            // CODE_13956B
            St01(a);
            a = Inc(0x0F);
            if (Cmp(a, 0x03) == 0) return; // CODE_13957F
            ++x;
            y = R8(0x0E);
            CODE_1396B0();
            W8(0x0E, y);
        }
    }

    // CODE_139580: in DATA_13D4BA/D4C4's ten sublevels, the tile already
    // there (DATA_13D4CE) picks a joined form (DATA_13D4D5); else 0.
    void CODE_139580() {
        x = 0x09;
        for (;;) { // CODE_139582
            a = R8(Ram::Level_CurrentLevel);
            if (Cmp(a, R8(0x13D4BA + x)) == 0) {
                a = R8(Ram::Level_CurrentSublevelOfLevel);
                if (Cmp(a, R8(0x13D4C4 + x)) == 0) break; // CODE_139599
            }
            // CODE_139594
            --x;
            if (Neg(x)) {
                a = 0x00; // CODE_1395A6
                return;
            }
        }
        x = 0x06;
        for (;;) { // CODE_13959B
            a = Ld01();
            if (Cmp(a, R8(0x13D4CE + x)) == 0) {
                a = R8(0x13D4D5 + x); // CODE_1395A9
                return;
            }
            --x;
            if (Neg(x)) break;
        }
        a = 0x00; // CODE_1395A6
    }

    // CODE_1395AE: a descending diagonal band -- the hill slopes
    // (lines 23252-23385). $0F picks the kind (0-3); CODE_139660 moves a
    // cell right and reports C when it runs off the last screen.
    void CODE_1395AE() {
        W8(0x0F, 0x00);
        a = R8(0x050F);
        if (Cmp(a, 0x02) != 0) {
            a = 0x03;
            W8(0x0F, a);
        }
        // CODE_1395BB
        y = R8(0xE7);
        a = R8(0xE9);
        W8(0x0712, a);
        W8(0x08, 0x00);
        for (;;) {
            // CODE_1395C4
            x = R8(0x0F);
            if (Cmp(x, 0x01) == 0) {
                --y;
                a = R8(0x13DAA2);
                St01(a);
                ++y;
            }
            // CODE_1395D2
            a = R8(0x13DA8E + x);
            St01(a);
            x = R8(0x08);
            if (x != 0) {
                do { // CODE_1395DC
                    CODE_139660();
                    if (c) goto CODE_139621;
                    const uint8_t savedX = x; // PHX
                    x = R8(0x0F);
                    a = R8(0x13DA93 + x);
                    St01(a);
                    x = savedX; // PLX
                    --x;
                } while (x != 0);
                x = R8(0x08);
                do { // CODE_1395F0
                    CODE_139660();
                    if (c) goto CODE_139621;
                    const uint8_t savedX = x;
                    x = R8(0x0F);
                    a = R8(0x13DA98 + x);
                    St01(a);
                    x = savedX;
                    --x;
                } while (x != 0);
            }
            // CODE_139602
            CODE_139660();
            if (c) goto CODE_139621;
            x = R8(0x0F);
            a = R8(0x13DA9D + x);
            St01(a);
            if (Cmp(x, 0x01) == 0) {
                ++y;
                a = R8(0x13DAA3);
                St01(a);
                ++y;
                a = R8(0x13DAA4);
                St01(a);
            }
        CODE_139621:
            Inc(0x08);
            x = R8(0xE9);
            W8(0x0712, x);
            CODE_1397DC();
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            W8(0xE7, a);
            c = true;
            Sbc(R8(0x08));
            y = a;
            a = R8(0x0F);
            if (!Neg(Cmp(a, 0x03))) {
                // CODE_13964C
                a = y & 0xF0;
                if (Cmp(a, 0xA0) == 0) return; // CODE_13965F
                if (Cmp(a, 0x90) == 0) Inc(0x0F);
            } else {
                a = R8(0x0F);
                if (Cmp(a, 0x02) == 0) return;
                a = Ld01();
                if (Cmp(a, 0xFF) != 0) Inc(0x0F);
            }
            // CODE_139659
            CODE_139689();
        }
    }

    // CODE_139660: one cell right along the row; wrapping to the next
    // screen repoints [$01]. Returns C set once that runs past screen 9.
    void CODE_139660() {
        const uint8_t savedX = x; // PHX
        a = R8(0xE7) & 0xF0;
        W8(0x0713, a);
        ++y;
        a = y & 0xF0;
        if (Cmp(a, R8(0x0713)) != 0) {
            a = R8(0xE7) & 0xF0;
            y = a;
            x = Inc(0x0712);
            CODE_1397DC();
            if (Cmp(x, 0x0A) == 0) {
                x = savedX; // PLX
                c = true;
                return;
            }
        }
        // CODE_139686
        x = savedX;
        c = false;
    }

    // CODE_139689: if the row has moved to the previous screen's copy,
    // step back a screen.
    void CODE_139689() {
        a = R8(0xE7) & 0xF0;
        W8(0x0713, a);
        a = y & 0xF0;
        if (Cmp(a, R8(0x0713)) == 0) return; // CODE_1396AF
        a = y & 0x0F;
        W8(0x0713, a);
        a = static_cast<uint8_t>((R8(0xE7) & 0xF0) | R8(0x0713));
        y = a;
        x = Dec(0x0712);
        CODE_1397DC();
    }

    // CODE_1396B0: one column right, wrapping to the next screen
    // (lines 23389-23408). X survives through $0B -- which on the no-wrap
    // path with $02E4 set is whatever $0B last held.
    void CODE_1396B0() {
        ++y;
        a = y & 0x0F;
        if (a != 0) {
            a = R8(0x02E4);
            if (a == 0) return; // CODE_1396D1
            x = R8(0xE9);
        } else {
            // CODE_1396BF
            a = y;
            c = true;
            Sbc(0x10);
            y = a;
            W8(0x0B, x);
            x = static_cast<uint8_t>(R8(0xE9) + 1);
            W8(0x0247, x);
        }
        // CODE_1396CC
        CODE_1397DC();
        x = R8(0x0B);
    }

    // CODE_1396D2: one row down; past the bottom, the next screen (except
    // for object $2A), and the objects in DATA_13DB60 set $02E4 so later
    // column steps repoint too (lines 23412-23441).
    void CODE_1396D2() {
        a = y;
        c = false;
        Adc(0x10);
        y = a;
        Cmp(a, 0xF0);
        if (!c) return; // CODE_139704
        a = R8(0x050F);
        c = false;
        Adc(0x10);
        if (Cmp(a, 0x2A) != 0) {
            x = static_cast<uint8_t>(R8(0xE9) + 1);
            CODE_1397DC();
        }
        // CODE_1396EB
        a = y & 0x0F;
        y = a;
        x = 0x06;
        a = R8(0x050F);
        c = false;
        Adc(0x10);
        for (;;) { // CODE_1396F7
            if (Cmp(a, R8(0x13DB60 + x)) == 0) {
                Inc(0x02E4); // CODE_139701
                return;
            }
            --x;
            if (Neg(x)) return;
        }
    }

    // CODE_139705: the pseudo-random generator for CODE_139439
    // ($09 = $09 * 5 + 1; $0A a shift register).
    void CODE_139705() {
        a = R8(0x09);
        Asl();
        Asl();
        c = true;
        Adc(R8(0x09));
        W8(0x09, a);
        const uint8_t shifted = AslM(0x0A);
        const bool bit5Clear = (0x20 & shifted) == 0; // BIT: Z
        if (c == bit5Clear) Inc(0x0A);               // CODE_13971C
        // CODE_13971E
        a = static_cast<uint8_t>(R8(0x0A) ^ R8(0x09));
    }

    // CODE_13993E: a 2x2 block -- the small jungle tree (lines 23855-23892).
    void CODE_13993E() {
        a = R8(0x050F);
        c = false;
        Adc(0x10);
        Find(0x13D483, 0x03); // CODE_139946
        // CODE_13994F
        a = x;
        Asl();
        Asl();
        x = a;
        y = R8(0xE7);
        a = R8(0x13D487 + x);
        St01(a);
        CODE_1396D2();
        ++x;
        a = R8(0x13D487 + x);
        St01(a);
        ++x;
        y = R8(0xE7);
        CODE_1396B0();
        a = R8(0x13D487 + x);
        St01(a);
        CODE_1396D2();
        ++x;
        a = R8(0x13D487 + x);
        St01(a);
    }

    // CODE_13997C: the large jungle tree, 10 tiles from DATA_13D4DC
    // (lines 23896-23918).
    void CODE_13997C() {
        y = R8(0xE7);
        x = 0x00;
        for (;;) { // CODE_139980
            a = R8(0x13D4DC + x);
            St01(a);
            W8(0x02DE, y);
            y = R8(0xE7);
            ++x;
            if (Cmp(x, 0x02) == 0) {
                CODE_1396B0(); // CODE_1399A3
                continue;
            }
            if (Cmp(x, 0x07) == 0) {
                CODE_1396B0(); // CODE_1399A0
                CODE_1396B0();
                continue;
            }
            if (Cmp(x, 0x0A) == 0) return; // CODE_1399A8
            y = R8(0x02DE);
            CODE_1396D2();
        }
    }

    // CODE_1399A9: a sized block from DATA_13D51A's list: the first byte
    // is (width-1, height-1), then the tiles column by column
    // (lines 23922-23997).
    void CODE_1399A9() {
        a = R8(0x050F);
        c = false;
        Adc(0x10);
        Find(0x13D4E6, 0x33); // CODE_1399B1
        // CODE_1399BA
        a = x;
        Asl();
        x = a;
        a = R8(0x13D51A + x);
        W8(0x08, a);
        ++x;
        a = R8(0x13D51A + x);
        W8(0x09, a);
        a = 0x13; // DATA_13D582>>16
        W8(0x0A, a);
        y = 0x00;
        a = LdaLong(0x08) & 0xF0;
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(0x0E, a);
        W8(0x0D, a);
        a = LdaLong(0x08) & 0x0F;
        W8(0x0F, a);
        CODE_1399E9();
        W8(0x02E4, 0x00);
    }
    void CODE_1399E9() {
        a = 0x01;
        W8(0x02E3, a);
        a = R8(0xE7);
        W8(0x02E2, a);
        a = R8(0xE7);
        W8(0x0C, a);
        for (;;) { // CODE_1399F7
            y = R8(0x02E3);
            a = LdaLong(0x08);
            y = R8(0x02E2);
            St01(a);
            Inc(0x02E3);
            y = R8(0x02E2);
            CODE_1396D2();
            W8(0x02E2, y);
            if (!Neg(Dec(0x0E))) continue;
            if (Neg(Dec(0x0F))) return; // CODE_139A29
            y = R8(0x0C);
            CODE_1396B0();
            W8(0x0C, y);
            W8(0x02E2, y);
            a = R8(0x0D);
            W8(0x0E, a);
        }
    }

    // CODE_139A2A: pillars -- a top, 5 or 6 pairs of body rows, a base,
    // column by column (lines 24001-24070).
    void CODE_139A2A() {
        a = R8(0x050F);
        c = true;
        Sbc(0x0E);
        W8(0x0C, a);
        Asl();
        c = false;
        Adc(R8(0x0C));
        W8(0x0F, a);
        x = a;
        y = R8(0xE7);
        W8(0x0E, y);
        for (;;) {
            // CODE_139A3D
            const uint8_t level = R8(Ram::Level_CurrentLevel);
            const uint8_t sub = R8(Ram::Level_CurrentSublevelOfLevel);
            const bool tall = (level == Def::LevelID_2_3 && sub == 0x04) ||
                              (level == Def::LevelID_6_1 && sub >= 0x03 && sub <= 0x06);
            a = tall ? 0x05 : 0x04; // CODE_139A65 / CODE_139A69
            W8(0x0D, a);
            do { // CODE_139A6D
                a = R8(0x13D9BE + x);
                St01(a);
                a = y;
                c = false;
                Adc(0x10);
                y = a;
                a = R8(0x13D9C8 + x);
                St01(a);
                a = y;
                c = false;
                Adc(0x10);
                y = a;
            } while (!Neg(Dec(0x0D)));
            a = R8(0x13D9D2 + x);
            St01(a);
            ++x;
            a = x;
            x = R8(0x0C);
            if (Cmp(a, R8(0x13D9DC + x)) == 0) return; // CODE_139AA1
            x = a;
            y = R8(0x0E);
            CODE_1396B0();
            W8(0x0E, y);
        }
    }

    // CODE_139AA2: a 4x4 block from DATA_13D9DF, joined into what is
    // already there below each tile (lines 24074-24122).
    void CODE_139AA2() {
        y = R8(0xE7);
        a = 0x03;
        W8(0x0F, a);
        for (;;) {
            W8(0x0E, a); // CODE_139AA8
            do { // CODE_139AAA
                x = R8(0x0E);
                a = R8(0x13D9DF + x);
                St01(a);
                W8(0x0D, y);
                a = y;
                c = false;
                Adc(0x10);
                y = a;
                W8(0x0C, x);
                CODE_139ADA();
                x = R8(0x0C);
                if (Cmp(a, 0x00) == 0) a = R8(0x13D9E3);
                // CODE_139AC8
                St01(a);
                y = static_cast<uint8_t>(R8(0x0D) + 1);
            } while (!Neg(Dec(0x0E)));
            if (Neg(Dec(0x0F))) return; // CODE_139AD9
            a = 0x03;
        }
    }
    void CODE_139ADA() {
        x = 0x05;
        for (;;) {
            a = Ld01();
            if (Cmp(a, R8(0x13D9E4 + x)) == 0) {
                a = R8(0x13D9EA + x); // CODE_139AEA
                return;
            }
            --x;
            if (Neg(x)) break;
        }
        a = 0x00;
    }

    // CODE_139AEF: an irregular block -- column heights from DATA_13D9F0,
    // 23 tiles from DATA_13D9F7 (lines 24126-24160).
    void CODE_139AEF() {
        y = R8(0xE7);
        W8(0x0C, y);
        W8(0x0D, 0x00);
        W8(0x0F, 0x00);
        for (;;) {
            W8(0x0E, 0x00); // CODE_139AF7
            for (;;) { // CODE_139AF9
                x = R8(0x0D);
                a = R8(0x13D9F7 + x);
                St01(a);
                a = Inc(0x0D);
                if (Cmp(a, 0x17) == 0) return; // CODE_139B32
                Inc(0x0E);
                x = R8(0x0F);
                a = R8(0x13D9F0 + x);
                if (Cmp(a, R8(0x0E)) == 0) break; // CODE_139B27
                a = y & 0xF0;
                if (Cmp(a, 0xE0) == 0) {
                    Inc(0x0D); // CODE_139B21
                    Inc(0x0D);
                    Inc(0x0D);
                    break;
                }
                CODE_1396D2();
            }
            // CODE_139B27
            Inc(0x0F);
            y = R8(0x0C);
            CODE_1396B0();
            W8(0x0C, y);
        }
    }

    // CODE_139B34: a column group down to the bottom row -- top three
    // tiles, then the body; DATA_13DAA5 sets how many columns
    // (lines 24164-24215).
    void CODE_139B34() {
        W8(0x0D, 0x00);
        W8(0x0E, 0x00);
        a = R8(0x050F);
        c = true;
        Sbc(0x31);
        W8(0x0F, a);
        y = R8(0xE7);
        for (;;) {
            // CODE_139B42
            x = R8(0x0D);
            y = R8(0xE7);
            a = R8(0x13DAA9 + x);
            St01(a);
            CODE_1396D2();
            a = R8(0x13DAAE + x);
            St01(a);
            CODE_1396D2();
            a = R8(0x13DAB3 + x);
            St01(a);
            do { // CODE_139B5E
                CODE_1396D2();
                a = R8(0x13DAB8 + x);
                St01(a);
                a = y & 0xF0;
            } while (Cmp(a, 0xE0) != 0);
            x = R8(0x0F);
            a = Inc(0x0E);
            if (Cmp(a, R8(0x13DAA5 + x)) == 0) return; // CODE_139BA5
            bool step = true;
            if (Cmp(x, 0x02) == 0) {
                if (Cmp(a, 0x02) == 0) Inc(0x0D);
            } else if (!Neg(Cmp(a, 0x03))) { // CODE_139B86 / CODE_139B8C
                a = R8(0x13DAA5 + x);
                c = true;
                Sbc(0x03);
                Cmp(a, R8(0x0E));
                if (c) step = false; // BCS CODE_139B99
            }
            if (step) Inc(0x0D); // CODE_139B97
            // CODE_139B99
            y = R8(0x00E7);
            CODE_1396B0();
            W8(0x00E7, y);
        }
    }

    // CODE_139BA6: a 4-column structure down to the bottom row, joined
    // into what is there (CODE_139C24), then its base (CODE_139C57)
    // (lines 24219-24289).
    void CODE_139BA6() {
        W8(0x0E, 0x00);
        a = R8(0x050F);
        c = true;
        Sbc(0x39);
        Asl();
        Asl();
        W8(0x0D, a);
        for (;;) {
            // CODE_139BB2
            W8(0x0C, 0x00);
            W8(0x0F, 0x00);
            y = R8(0xE7);
            a = R8(0x0D);
            c = false;
            Adc(R8(0x0E));
            x = a;
            a = R8(0x13DABD + x);
            {
                const uint8_t savedX = x; // PHX
                CODE_139C24();
                x = savedX; // PLX
            }
            St01(a);
            Inc(0x0C);
            CODE_1396D2();
            a = R8(0x13DACD + x);
            {
                const uint8_t savedX = x;
                CODE_139C24();
                x = savedX;
            }
            St01(a);
            Inc(0x0C);
            a = y & 0xF0;
            if (Cmp(a, 0xE0) != 0) {
                for (;;) { // CODE_139BE2
                    CODE_1396D2();
                    a = R8(0x0D);
                    c = false;
                    Adc(R8(0x0E));
                    c = false;
                    Adc(R8(0x0F));
                    x = a;
                    a = R8(0x13DADD + x);
                    St01(a);
                    a = y & 0xF0;
                    if (Cmp(a, 0xE0) == 0) break;
                    a = R8(0x0F);
                    c = false;
                    Adc(0x10);
                    W8(0x0F, a);
                    if (Cmp(a, 0x50) == 0) W8(0x0F, 0x00);
                }
            }
            // CODE_139C0A
            a = R8(0x0E);
            if (Cmp(a, 0x03) == 0) {
                // CODE_139C1E
                const uint8_t savedX = x;
                CODE_139C57();
                x = savedX;
                return;
            }
            y = R8(0x00E7);
            CODE_1396B0();
            W8(0x00E7, y);
            Inc(0x0E);
        }
    }
    void CODE_139C24() {
        W8(0x0247, a);
        a = R8(0x0D);
        if (Cmp(a, 0x0C) == 0) goto CODE_139C53;
        a = R8(0x0C);
        if (a != 0) {
            a = R8(0x0E);
            if (a != 0 && Cmp(a, 0x03) != 0) goto CODE_139C53;
        }
        // CODE_139C3B
        a = Ld01();
        if (Cmp(a, 0xFF) == 0) goto CODE_139C53;
        x = 0x05;
        for (;;) { // CODE_139C43
            if (Cmp(a, R8(0x13DB2D + x)) == 0) {
                a = R8(0x13DB33 + x); // CODE_139C4E
                return;
            }
            --x;
            if (Neg(x)) break;
        }
    CODE_139C53:
        a = R8(0x0247);
    }
    void CODE_139C57() {
        y = R8(0x00E7);
        CODE_1396B0();
        a = y;
        c = false;
        Adc(0x10);
        y = a;
        a = Ld01();
        if (Cmp(a, 0x32) == 0) {
            a = 0x45;
            St01(a);
            goto CODE_139C87;
        }
        for (;;) {
            // CODE_139C6E
            a = Ld01();
            if (Cmp(a, 0xFF) != 0) {
                x = 0x05;
                for (;;) { // CODE_139C76
                    if (Cmp(a, R8(0x13DB39 + x)) == 0) {
                        a = R8(0x13DB3F + x); // CODE_139C81
                        St01(a);
                        break;
                    }
                    --x;
                    if (Neg(x)) break;
                }
            }
        CODE_139C87:
            a = y & 0xF0;
            if (Cmp(a, 0xE0) == 0) return; // CODE_139C93
            CODE_1396D2();
        }
    }

    // CODE_139C94: two columns down to row $B0 ($C0 in 5-2's sublevels 2
    // and 3; USA arm), joined at both ends (lines 24293-24410).
    void CODE_139C94() {
        a = R8(Ram::Level_CurrentLevel);
        const uint8_t sub = R8(Ram::Level_CurrentSublevelOfLevel);
        a = (a == Def::LevelID_5_2 && (sub == 0x02 || sub == 0x03)) ? 0xC0 : 0xB0;
        W8(0x0D, a); // CODE_139CAC
        W8(0x0E, 0x00);
        y = R8(0xE7);
        for (;;) { // CODE_139CB2
            x = R8(0x0E);
            a = R8(0x13DB45 + x);
            CODE_139CE0();
            St01(a);
            for (;;) { // CODE_139CBD
                CODE_1396D2();
                a = y & 0xF0;
                if (Cmp(a, R8(0x0D)) == 0) break;
                a = R8(0x13DB47 + x);
                St01(a);
            }
            // CODE_139CCF
            CODE_139D04();
            a = R8(0x0E);
            if (a != 0) return; // CODE_139CDF
            y = R8(0xE7);
            CODE_1396B0();
            Inc(0x0E);
        }
    }
    void CODE_139CE0() {
        W8(0x0247, a);
        W8(0x0F, x);
        a = Ld01();
        bool found = false;
        if (Cmp(a, 0xFF) != 0) {
            x = 0x01;
            for (;;) { // CODE_139CED
                if (Cmp(a, R8(0x13DB49 + x)) == 0) {
                    a = R8(0x13DB4B + x); // CODE_139CF8
                    found = true;
                    break;
                }
                --x;
                if (Neg(x)) break;
            }
        }
        if (!found) a = R8(0x0247); // CODE_139CFE
        // CODE_139D01
        x = R8(0x0F);
    }
    void CODE_139D04() {
        a = R8(0x0E);
        Asl();
        x = a;
        a = Ld01();
        if (Cmp(a, R8(0x13DB4D + x)) == 0 || (++x, Cmp(a, R8(0x13DB4D + x)) == 0)) {
            a = R8(0x13DB51 + x); // CODE_139D17
            St01(a);
            return;
        }
        // CODE_139D1E
        a = R8(0x0E);
        Asl();
        x = a;
        a = Ld01();
        if (Cmp(a, R8(0x13DB55 + x)) == 0 || (++x, Cmp(a, R8(0x13DB55 + x)) == 0)) {
            a = R8(0x13DB59 + x); // CODE_139D31
            St01(a);
        }
    }

    // CODE_139D38: three tiles down, DATA_13DB5D-5F (lines 24414-24428).
    void CODE_139D38() {
        y = R8(0xE7);
        a = R8(0x13DB5D);
        St01(a);
        CODE_1396D2();
        a = R8(0x13DB5E);
        St01(a);
        CODE_1396D2();
        a = R8(0x13DB5F);
        St01(a);
    }

    // ROUTINES
};

} // namespace

void Game::DecodeLayer2Backgrounds_CODE_12FD9A() {
    Layer2Decoder(bus_).DecodeAllSublevels();
}

} // namespace Games::SMB2U
