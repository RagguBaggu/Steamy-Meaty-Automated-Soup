// SMB2U's level data decoder (M2 Unit 1): the buffer clear CODE_12F240,
// CODE_12F4F1 (every sublevel's terrain, then the bank-$15 passes),
// CODE_12FAD5 (the current sublevel's header and load-time objects) and
// SMB2U_HandleLevelDataHacks (the loader's fix-ups after it), with
// everything they reach in banks $12, $14 and $15.
//
// The decoder writes the level buffer at $7E2000 (per screen $F0 bytes of
// Map16 metatiles, 16x15; $40 is empty) and its flag layer at +$7000. It is
// pure data transformation -- it never waits for VBlank -- so it is checked
// byte for byte against the cartridge's own machine code:
// Tools/Smb2uIndex/oracle_level.py runs CODE_12F240/CODE_12F4F1/CODE_12FAD5
// in cpu65816 from a `Smb2uProbe --snapshot`, and `Smb2uProbe
// --decode-check` runs this file from the same snapshot.
//
// **Translation style.** Translated at register level (RegisterMachine.h):
// the decoder's ~600 routines pass values in A, X, Y and the carry far
// more than in RAM, and fall into and branch across each other freely, so
// the class below keeps A/X/Y/C as members and every routine reads like
// its listing, line for line, with `goto` for the branches. Where a
// routine's caller branches on flags the routine left, the routine says
// so.
//
// Line numbers are Routine_Macros_SMB2U.asm's; `$xxxxxx` are SMAS (USA)
// addresses from Tools/Smb2uIndex/labels.json -- bank $12's code here spans
// three shift regions, so a CODE_ name is not its address. DB = $11 during
// the whole decoder: `.w` data reads and `($D9),y` read bank $11. Tables
// in bank $11 and in bank $15's two data regions are read through the bus
// (manifest SMB2U_Bank11Data, SMB2U_Bank15PreCaveTables,
// SMB2U_Bank15LevelData); the small tables that sit between code in banks
// $12 and $15 are transcribed below, each tagged with its cartridge address
// so Tools/Smb2uIndex/check_tables.py can byte-check it against the ROM.

#include "Games/SMB2U/Game.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB2U/RegisterMachine.h"

namespace Games::SMB2U {

namespace {

// --- tables between code (byte-checked by Tools/Smb2uIndex/check_tables.py) ---
// Format for the checker: `constexpr uint8_t kDATA_xxxxxx[] = {...}; // $ADDRESS`.
// Word tables are stored as their little-endian bytes.
constexpr uint8_t kDATA_12E4CC[] = {0x3D, 0x3C}; // $12E4CC
constexpr uint8_t kDATA_12E5AE[] = {0x04, 0x10}; // $12E5AE
constexpr uint8_t kDATA_12E5B0[] = {0x07, 0x13}; // $12E5B0
constexpr uint8_t kDATA_12E5B2[] = {0x09, 0x18}; // $12E5B2
constexpr uint8_t kDATA_12E697[] = {0x01, 0x02, 0x05, 0x06, 0x11, 0x12, 0x00, 0x04, 0x10, 0x03, 0x07, 0x13}; // $12E697
constexpr uint8_t kDATA_12E6A3[] = {0x02, 0x01, 0x06, 0x05, 0x12, 0x11, 0x01, 0x05, 0x11, 0x02, 0x06, 0x12}; // $12E6A3
constexpr uint8_t kDATA_12E6AF[] = {0x08, 0x09, 0x18}; // $12E6AF
constexpr uint8_t kDATA_12E6B2[] = {0x00, 0x10, 0x04}; // $12E6B2
constexpr uint8_t kDATA_12E6B5[] = {0x01, 0x06, 0x12}; // $12E6B5
constexpr uint8_t kDATA_12E6B8[] = {0x03, 0x07, 0x13}; // $12E6B8
constexpr uint8_t kDATA_12E6BB[] = {0x01, 0x05, 0x11}; // $12E6BB

constexpr uint8_t kDATA_12E900[] = {0x07, 0x13}; // $12E900

constexpr uint8_t kDATA_12F16E[] = {0x20, 0x1C, 0x1C, 0x1C, 0x1C, 0x21}; // $12F16E
constexpr uint8_t kDATA_12F230[] = {0x40, 0x40, 0x40, 0x40, 0x00, 0x00, 0x00, 0x00}; // $12F230
constexpr uint8_t kDATA_12F238[] = {0x00, 0x20, 0x00, 0x58, 0x00, 0x90, 0x00, 0xC8}; // $12F238

// DATA_12FAC5/DATA_12FACD: the (level, sublevel) pairs whose terrain
// CODE_12FAD5 decodes again at load -- the vases and sand rooms.
constexpr uint8_t kDATA_12FAC5[] = {0x03, 0x04, 0x05, 0x0D, 0x0F, 0x0F, 0x0F, 0x01}; // $12FAC1
constexpr uint8_t kDATA_12FACD[] = {0x01, 0x03, 0x03, 0x04, 0x03, 0x05, 0x06, 0x03}; // $12FAC9
// DATA_12FB8D: the object IDs CODE_12FBA8 places at load time.
constexpr uint8_t kDATA_12FB8D[] = {0x09, 0x0A, 0x0B, 0x13, 0x14, 0x1C, 0x1D, 0x05, 0x03, 0x2B, 0x2D, 0x21, 0x26, 0x27,
                                     0x22, 0x25, 0x2A, 0x23, 0x24, 0x28, 0x50, 0x00, 0x01, 0x29, 0x04, 0x02, 0x12}; // $12FB89

constexpr uint8_t kDATA_159512[] = {0x0F, 0x1E, 0x2D, 0x3C, 0x4B}; // $159512

constexpr uint8_t kDATA_1597B1[] = {0x05, 0x06}; // $1597B1
constexpr uint8_t kDATA_1597B3[] = {0x11, 0x12, 0x04, 0x10}; // $1597B3

constexpr uint8_t kDATA_159C4F[] = {0x15, 0x16}; // $159C4F
constexpr uint8_t kDATA_159C51[] = {0x01, 0x02}; // $159C51

constexpr uint8_t kDATA_159C86[] = {0xF1, 0xF2, 0xF3, 0xF4, 0xEF, 0xF0}; // $159C86
constexpr uint8_t kDATA_159D1B[] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B,
                                     0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B}; // $159D1B
constexpr uint8_t kDATA_159D33[] = {0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B,
                                     0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B}; // $159D33
constexpr uint8_t kDATA_159DC3[] = {0x06, 0x05, 0x12, 0x11, 0x0A}; // $159DC3
constexpr uint8_t kDATA_159DC8[] = {0x01, 0x02}; // $159DC8

constexpr uint8_t kDATA_15A087[] = {0x04, 0x10, 0x14}; // $15A087
constexpr uint8_t kDATA_15A08A[] = {0x06, 0x05, 0x15}; // $15A08A
constexpr uint8_t kDATA_15A08D[] = {0x12, 0x11, 0x16}; // $15A08D
// DATA_15A0EA/DATA_15A0F0: the six boss rooms (1-3/3-3 Mouser, 2-3/6-3
// Tryclyde, 4-3 Fryguy, 5-3 Clawgrip).
constexpr uint8_t kDATA_15A0EA[] = {0x02, 0x05, 0x08, 0x0B, 0x0E, 0x11}; // $15A0EA
constexpr uint8_t kDATA_15A0F0[] = {0x04, 0x06, 0x08, 0x07, 0x05, 0x06}; // $15A0F0
constexpr uint8_t kDATA_15A0F6[] = {0x2C, 0xA9, 0xDC, 0x2C, 0xA9, 0xDC, 0x2C, 0xA9, 0xDC, 0x2C, 0xA9, 0xDC, 0x2C, 0xA9, 0xDC}; // $15A0F6
constexpr uint8_t kDATA_15A105[] = {0xBA, 0xBD, 0xBE, 0xBB, 0xBC, 0xBF, 0xBA, 0xBD, 0xBE, 0xBB, 0xBC, 0xBF, 0xBA, 0xBD, 0xBE}; // $15A105
constexpr uint8_t kDATA_15A114[] = {0xBB, 0xBC, 0xBF, 0xBA, 0xBD, 0xBE, 0xBB, 0xBC, 0xBF, 0xBA, 0xBD, 0xBE, 0xBB, 0xBC, 0xBF}; // $15A114
constexpr uint8_t kDATA_15A194[] = {0x5C, 0x2F, 0x7E, 0x36, 0x86, 0x4C, 0x63, 0x4E, 0x44, 0x51}; // $15A194
constexpr uint8_t kDATA_15A19E[] = {0x03, 0x05, 0x0D, 0x04, 0x07}; // $15A19E
constexpr uint8_t kDATA_15A2A1[] = {0x28, 0x29, 0x26, 0x2A, 0x2B, 0x27}; // $15A2A1

constexpr uint8_t kDATA_159FC1[] = {0x07, 0x13}; // $159FC1
// DATA_159FEE and DATA_159FF0 together: CODE_15A004 indexes the first with
// ($0712 & 1) + $0713, $0713 being 0 or 2, so it reads on into the second.
constexpr uint8_t kDATA_159FEE[] = {0x11, 0x05, 0x12, 0x06}; // $159FEE
constexpr uint8_t kDATA_159FF0[] = {0x12, 0x06}; // $159FF0
// DATA_15A230: tiles CODE_15A244 writes at an absolute address, without
// the sublevel's buffer offset.
constexpr uint8_t kDATA_15A230[] = {0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF, 0x70, 0xF5, 0x3F, 0x76,
                                     0x62, 0x63, 0xA4, 0xA5, 0xCA, 0xCE, 0xC7, 0xC9, 0xD2, 0xD3}; // $15A230

// TABLES

class LevelDecoder : RegisterMachine {
public:
    explicit LevelDecoder(Soup::Bus& bus, Game::StreamLog* log = nullptr, uint8_t bank = 0x11,
                          std::vector<Game::LayoutWrite>* layoutLog = nullptr)
        : RegisterMachine(bus, "LevelLoad"), streamLog_(log), layoutLog_(log ? layoutLog : nullptr) {
        dataBank = bank;
    }

    // The three entry points (see the file comment).
    // CODE_12F240 reads the brightness mirror $FE itself.
    void ClearStep() { CODE_12F240(); }
    void DecodeAllSublevels() { CODE_12F4F1(); }
    void LoadCurrentSublevel() { CODE_12FAD5(); }
    void ApplyLevelDataHacks() { HandleLevelDataHacks(); }
    void GenerateSubspace() { GenerateSubspaceLevelData(); }
    void LoadGenericVase() { LoadGenericVaseLevelData(); }

private:

    // =====================================================================
    // Object dispatch (lines 16707-16781)
    // =====================================================================

    // CODE_12E460: a regular object's handler, by A = its type's high nibble.
    void CODE_12E460() {
        Asl();
        x = a;
        switch (x >> 1) { // JMP (DATA_12E465,x)
        case 0: case 1: case 2: case 3: case 4: CODE_12E7E9(); return;
        case 5: case 6: case 7: CODE_12E89A(); return;
        case 8: CODE_12EDA1(); return;
        case 9: CODE_12E994(); return;
        case 10: case 11: CODE_12E958(); return;
        case 12: CODE_12EC18(); return;
        default: DispatchOverrun("DATA_12E465", x);
        }
    }

    // CODE_12E47F: a special (single-byte) object's handler, by A = its type.
    void CODE_12E47F() {
        Asl();
        x = a;
        switch (x >> 1) { // JMP (DATA_12E484,x)
        case 0: case 1: case 2: case 3: case 4: case 5: CODE_12E921(); return;
        case 6: case 7: case 8: CODE_12EB07(); return;
        case 9: case 10: case 11: CODE_12EF72(); return;
        case 12: case 13: CODE_12EB32(); return;
        case 14: CODE_12ED1C(); return;
        case 15: CODE_12F040(); return;
        default: DispatchOverrun("DATA_12E484", x);
        }
    }

    // CODE_12E4A4: the ground-type handler, by $050F.
    void CODE_12E4A4() {
        a = R8(0x050F);
        Asl();
        x = a;
        switch (x >> 1) { // JMP (DATA_12E4AC,x)
        case 0: CODE_12EACF(); return;
        case 1: CODE_12EAEF(); return;
        case 2: CODE_12EB7F(); return;
        case 3: CODE_12E7F7(); return;
        case 4: CODE_12E870(); return;
        case 5: case 6: CODE_12EA71(); return;
        case 7: CODE_12EC63(); return;
        case 8: case 9: CODE_12EBC6(); return;
        case 10: CODE_12F06A(); return;
        case 11: CODE_12F091(); return;
        case 12: case 13: CODE_12EF72(); return;
        case 14: CODE_12EF23(); return;
        case 15: CODE_12EE90(); return;
        default: DispatchOverrun("DATA_12E4AC", x);
        }
    }

    // =====================================================================
    // CODE_12E4CE: the ground tile at [$01],y, picked by ground type, world
    // and the neighbouring tiles (lines 16783-16906)
    // =====================================================================
    void CODE_12E4CE() {
        a = R8(0x050F);
        Asl();
        Asl();
        W8(0x0F, a);
        a = R8(0x0545);
        x = R8(0x050F);
        Cmp(x, 0x07);
        if (!c) a = R8(0x0544);
        // CODE_12E4E2
        c = false;
        Adc(R8(0x0F));
        x = a;
        a = R8(0x050F);
        if (Cmp(a, 0x03) == 0) {
            a = Ld01();
            if (Cmp(a, 0x1C) == 0) { a = 0x2A; goto CODE_12E5A8; }
            // CODE_12E4F8
            if (Cmp(a, 0x20) == 0) { a = 0x29; goto CODE_12E5A8; }
            // CODE_12E501
            if (Cmp(a, 0x21) == 0) { a = 0x2B; goto CODE_12E5A8; }
            // CODE_12E50A
            a = R8(Ram::Level_CurrentLevel);
            if (Cmp(a, Def::LevelID_1_3) == 0 || Cmp(a, Def::LevelID_4_3) == 0) {
                // CODE_12E515
                a = 0x28;
                goto CODE_12E5A8;
            }
        }
        // CODE_12E51A
        W8(0x07, x);
        W8(0x08, y);
        x = R8(Ram::Level_CurrentWorld);
        a = R8(Db(0x11B564) + x);
        W8(0x0C, a);
        a = R8(Db(0x11B56B) + x);
        W8(0x0D, a);
        a = 0x11; // DATA_11B572>>16
        W8(0x0E, a);
        y = R8(0x07);
        a = LdaLong(0x0C);
        W8(0x0762, 0);
        x = R8(Ram::Level_CurrentLevel);
        if (Cmp(x, Def::LevelID_6_3) == 0) {
            x = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(x, Def::SublevelID_6_3_Cliff) == 0) goto CODE_12E55C;
        }
        // CODE_12E546
        x = R8(Ram::Level_CurrentLevel);
        if (Cmp(x, Def::LevelID_5_2) == 0) {
            x = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(x, Def::SublevelID_5_2_Cliff) == 0) goto CODE_12E55C;
            if (Cmp(x, Def::SublevelID_5_2_POWBlockShaft) == 0) goto CODE_12E55C;
        }
        // CODE_12E558
        x = R8(Ram::Level_IsHorizontalLevelFlag);
        if (x == 0) goto CODE_12E564;
    CODE_12E55C:
        CODE_12E5B4();
        x = R8(0x0762);
        if (x != 0) return; // CODE_12E5AD
    CODE_12E564:
        CODE_12E7A6();
        y = R8(0x08);
        x = R8(0x07);
        if (Cmp(a, 0xB0) == 0) {
            x = R8(Ram::Level_CurrentLevel);
            if (Cmp(x, Def::LevelID_4_3) == 0) {
                x = R8(Ram::Level_CurrentSublevelOfLevel);
                if (Cmp(x, Def::SublevelID_4_3_TowerRoof) == 0) {
                    CODE_12F1F3();
                    x = R8(0x050E);
                    a = T(kDATA_12E4CC, x);
                    goto CODE_12E5A4;
                }
            }
        }
        // CODE_12E589
        if (Cmp(a, 0xB0) != 0) goto CODE_12E5A4;
        x = R8(Ram::Level_CurrentLevel);
        if (Cmp(x, Def::LevelID_1_3) == 0) {
            x = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(x, Def::SublevelID_1_3_TowerBasement) == 0) goto CODE_12E5A2;
        }
        // CODE_12E59B
        x = R8(Ram::Level_CurrentLevel);
        if (Cmp(x, Def::LevelID_3_3) != 0) goto CODE_12E5A4;
    CODE_12E5A2:
        a = 0x3E;
    CODE_12E5A4:
        St01(a);
        goto CODE_12E5AA;
    CODE_12E5A8:
        St01(a);
    CODE_12E5AA:
        CODE_12F13A();
        // CODE_12E5AD: RTS
    }

    // CODE_12E5B4: a cliff/tower tile $AE is shaped by its neighbours
    // (lines 16917-16999). Returns with A = the tile it was given; $0762
    // counts the tiles it placed itself.
    void CODE_12E5B4() {
        W8(0x0721, a);
        if (Cmp(a, 0xAE) != 0) return;
        // CODE_12E5BC
        a = R8(0x0768);
        if (a == 0) goto CODE_12E690;
        // CODE_12E5C4
        W8(0x0713, R8(0x01));
        a = R8(0x02);
        W8(0x0714, a);
        a = R8(0x08) & 0x0F;
        if (a == 0) goto CODE_12E65C;
        // CODE_12E5D7
        y = static_cast<uint8_t>(R8(0x08) - 1);
        a = Ld01();
        if (Cmp(a, 0x40) != 0) goto CODE_12E610;
        y = static_cast<uint8_t>(y + 2);
        a = Ld01();
        if (Cmp(a, 0x40) == 0) goto CODE_12E65C;
        CODE_12E763();
        a = R8(0x08) & 0xF0;
        if (a == 0) goto CODE_12E601;
        a = R8(0x08);
        c = true;
        Sbc(0x10);
        y = a;
        a = Ld01();
        if (Cmp(a, 0x40) != 0) goto CODE_12E601;
        a = 0x00;
        goto CODE_12E67F;
    CODE_12E601:
        a = R8(0x08) & 0x10;
        Lsr(); Lsr(); Lsr(); Lsr();
        x = a;
        a = T(kDATA_12E5AE, x);
        goto CODE_12E67F;
    CODE_12E610:
        a = R8(0x08) & 0x0F;
        if (a != 0) CODE_12E6BE();
        // CODE_12E619
        a = R8(0x08) & 0xF0;
        if (a == 0) goto CODE_12E63F;
        a = R8(0x08);
        c = true;
        Sbc(0x10);
        y = a;
        a = Ld01();
        if (Cmp(a, 0x40) == 0) goto CODE_12E63B;
        {
            // REP #$20 / LDA $01 / CLC / ADC #$7000 / STA $01 / SEP #$20
            const unsigned r = R16(0x01) + 0x7000;
            c = r > 0xFFFF;
            W16(0x01, static_cast<uint16_t>(r));
        }
        a = Ld01();
        if (a != 0) goto CODE_12E63F;
    CODE_12E63B:
        a = 0x03;
        goto CODE_12E67F;
    CODE_12E63F:
        a = R8(0x0714);
        W8(0x02, a);
        y = static_cast<uint8_t>(R8(0x08) - 1);
        a = Ld01();
        if (Cmp(a, 0xC2) == 0) goto CODE_12E601;
        a = R8(0x08) & 0x10;
        Lsr(); Lsr(); Lsr(); Lsr();
        x = a;
        a = T(kDATA_12E5B0, x);
        goto CODE_12E67F;
    CODE_12E65C:
        a = R8(0x08) & 0xF0;
        if (a == 0) goto CODE_12E672;
        a = R8(0x08);
        c = true;
        Sbc(0x10);
        y = a;
        a = Ld01();
        if (Cmp(a, 0x40) != 0) goto CODE_12E672;
        a = 0x08;
        goto CODE_12E67F;
    CODE_12E672:
        a = R8(0x08) & 0x10;
        Lsr(); Lsr(); Lsr(); Lsr();
        x = a;
        a = T(kDATA_12E5B2, x);
    CODE_12E67F:
        x = R8(0x0713);
        W8(0x01, x);
        x = R8(0x0714);
        W8(0x02, x);
        y = R8(0x08);
        St01(a);
        CODE_12F154();
    CODE_12E690:
        Inc(0x0762);
        a = R8(0x0721);
    }

    // CODE_12E6BE: the tile left of $08, matched against its neighbour's
    // edge (lines 17081-17178).
    void CODE_12E6BE() {
        y = static_cast<uint8_t>(R8(0x08) - 1);
        a = R8(0x02);
        W8(0x0714, a);
        c = false;
        Adc(0x70);
        W8(0x02, a);
        a = Ld01();
        if (a == 0) goto CODE_12E75D;
        // CODE_12E6D2
        a = R8(0x0714);
        W8(0x02, a);
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_5_1) != 0) goto CODE_12E6FA;
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        if (Cmp(a, Def::SublevelID_5_1_WaterfallCave) != 0) goto CODE_12E6FA;
        x = 0x02;
        a = Ld01();
        for (;;) { // CODE_12E6E9
            if (Cmp(a, T(kDATA_12E6AF, x)) == 0) {
                // CODE_12E6F4
                a = T(kDATA_12E6B5, x);
                goto CODE_12E758;
            }
            --x;
            if (Neg(x)) break;
        }
        goto CODE_12E713;
    CODE_12E6FA:
        a = Ld01();
        if (a == 0) goto CODE_12E75D;
        if (Cmp(a, 0x04) == 0) goto CODE_12E75D;
        if (Cmp(a, 0x10) == 0) goto CODE_12E75D;
        x = 0x02;
        a = Ld01();
        for (;;) { // CODE_12E70A
            if (Cmp(a, T(kDATA_12E6AF, x)) == 0) goto CODE_12E754;
            --x;
            if (Neg(x)) break;
        }
    CODE_12E713:
        --y;
        a = R8(0x02);
        c = false;
        Adc(0x70);
        W8(0x02, a);
        a = Ld01();
        if (a != 0) goto CODE_12E73A;
        a = R8(0x0714);
        W8(0x02, a);
        x = 0x02;
        ++y;
        a = Ld01();
        for (;;) { // CODE_12E729
            if (Cmp(a, T(kDATA_12E6B8, x)) == 0) {
                // CODE_12E734
                a = T(kDATA_12E6BB, x);
                goto CODE_12E758;
            }
            --x;
            if (Neg(x)) break;
        }
        goto CODE_12E75D;
    CODE_12E73A:
        a = R8(0x0714);
        W8(0x02, a);
        x = 0x0B;
        a = Ld01();
        for (;;) { // CODE_12E743
            if (Cmp(a, T(kDATA_12E697, x)) == 0) {
                // CODE_12E74E
                a = T(kDATA_12E6A3, x);
                goto CODE_12E758;
            }
            --x;
            if (Neg(x)) break;
        }
        goto CODE_12E75D;
    CODE_12E754:
        a = T(kDATA_12E6B2, x);
    CODE_12E758:
        y = static_cast<uint8_t>(R8(0x08) - 1);
        St01(a);
    CODE_12E75D:
        a = R8(0x0714);
        W8(0x02, a);
    }

    // CODE_12E763: the same for the tile right of $08 (lines 17180-17219).
    void CODE_12E763() {
        y = static_cast<uint8_t>(R8(0x08) + 1);
        a = R8(0x02);
        W8(0x0714, a);
        c = false;
        Adc(0x70);
        W8(0x02, a);
        a = Ld01();
        if (a == 0) goto CODE_12E7A0;
        a = R8(0x0714);
        W8(0x02, a);
        a = Ld01();
        if (Cmp(a, 0x03) == 0) goto CODE_12E7A0;
        if (Cmp(a, 0x07) == 0) goto CODE_12E7A0;
        if (Cmp(a, 0x13) == 0) goto CODE_12E7A0;
        x = 0x05;
        ++y;
        a = Ld01();
        for (;;) { // CODE_12E78C
            if (Cmp(a, T(kDATA_12E697, x)) == 0) {
                // CODE_12E797
                a = T(kDATA_12E6A3, x);
                y = static_cast<uint8_t>(R8(0x08) + 1);
                St01(a);
                goto CODE_12E7A0;
            }
            --x;
            if (Neg(x)) break;
        }
        // BRA CODE_12E75D: the same two instructions as CODE_12E7A0.
    CODE_12E7A0:
        a = R8(0x0714);
        W8(0x02, a);
    }

    // CODE_12E7A6 (lines 17221-17234).
    void CODE_12E7A6() {
        if (Cmp(a, 0x07) != 0) return;
        y = R8(0x08);
        if (!Neg(y)) {
            if (Neg(Cmp(y, 0x10))) CODE_12E7BD(); // CPY #$10 / BPL skips
        }
        // CODE_12E7B5
        x = R8(0x050E);
        if (x != 0) return;
        a = 0x18;
    }

    // CODE_12E7BD: a tile $18 one row up becomes $07 (lines 17236-17257).
    // Returns A = the tile it was given.
    void CODE_12E7BD() {
        W8(0x02C6, a);
        {
            const uint16_t p = R16(0x01);
            W16(0x02C9, p);
            c = p >= 0x0010;
            W16(0x01, static_cast<uint16_t>(p - 0x0010));
        }
        a = Ld01();
        if (Cmp(a, 0x18) == 0) {
            a = 0x07;
            St01(a);
            CODE_12F13A();
        }
        // CODE_12E7DC
        W16(0x01, R16(0x02C9));
        a = R8(0x02C6);
    }

    // CODE_12E7E9: a horizontal run of ground tiles, $050E+1 long.
    void CODE_12E7E9() {
        y = R8(0xE7);
        do { // CODE_12E7EB
            CODE_12E4CE();
            CODE_12F8DA();
        } while (!Neg(Dec(0x050E)));
    }

    // CODE_12E7F7: a door (lines 17272-17343).
    void CODE_12E7F7() {
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x05) == 0) goto CODE_12E827;
        y = R8(0xE7);
        a = 0x52;
        St01(a);
        CODE_12F13A();
        a = R8(0xE7);
        c = false;
        Adc(0x10);
        y = a;
        a = 0x52;
        St01(a);
        CODE_12F13A();
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x05) != 0 && Cmp(a, 0x06) != 0) CODE_12F92C();
        // CODE_12E822
        CODE_14F7B2();
        return;
    CODE_12E827:
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_6_3) == 0) {
            a = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(a, Def::SublevelID_6_3_BobOmbCave) == 0) goto CODE_12E851;
        }
        // CODE_12E835
        y = R8(0xE7);
        a = 0x52;
        St01(a);
        CODE_12F13A();
        a = y; // LDA $08 / TYA: the load is dead
        c = false;
        Adc(0x10);
        y = a;
        a = 0x52;
        St01(a);
        CODE_12F13A();
        CODE_14F7B2();
        return;
    CODE_12E851:
        y = static_cast<uint8_t>(R8(0xE7) - 1);
        a = 0x52;
        St01(a);
        ++y;
        St01(a);
        x = 0x02;
        do { // CODE_12E85F
            a = y;
            c = false;
            Adc(0x10);
            y = a;
            a = 0x52;
            St01(a);
            --x;
        } while (!Neg(x));
        CODE_14F7FC();
    }

    // CODE_12E870: the light doors (lines 17345-17370).
    void CODE_12E870() {
        y = R8(0xE7);
        a = 0x52;
        St01(a);
        CODE_12F13A();
        y = R8(0xE7);
        a = y;
        c = false;
        Adc(0x10);
        y = a;
        a = 0x52;
        St01(a);
        CODE_12F13A();
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x05) != 0 && Cmp(a, 0x06) != 0) CODE_12F92C();
        // CODE_12E895
        CODE_14F7D7();
    }

    // CODE_12E89A: a vertical run of ground tiles, and its special cases
    // (lines 17372-17456).
    void CODE_12E89A() {
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_4_3) == 0) {
            a = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(a, Def::SublevelID_4_3_ColdLake) == 0) goto CODE_12E902;
        }
        // CODE_12E8A8
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_5_3) == 0) {
            a = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(a, Def::SublevelID_5_3_TreeInterior) == 0) return; // CODE_12E8FF
        }
        // CODE_12E8B6
        y = R8(0xE7);
        a = R8(0x050F);
        if (Cmp(a, 0x06) == 0) {
            a = R8(Ram::Level_CurrentLevel);
            if (Cmp(a, Def::LevelID_5_3) == 0) {
                a = R8(Ram::Level_CurrentSublevelOfLevel);
                if (Cmp(a, Def::SublevelID_5_3_ClawgripsRoom) == 0) {
                    do { // CODE_12E8CD: Clawgrip's rocks
                        a = 0x36;
                        St01(a);
                        CODE_12F13A();
                        CODE_12F918();
                    } while (!Neg(Dec(0x050E)));
                    return;
                }
            }
        }
        // CODE_12E8DD
        a = R8(0x050F);
        if (Cmp(a, 0x06) == 0) {
            a = 0x00;
            St01(a);
            CODE_12F154();
            W8(0x08, y);
            CODE_12E763();
            y = R8(0x08);
            goto CODE_12E8F7;
        }
        for (;;) {
            // CODE_12E8F4
            CODE_12E4CE();
        CODE_12E8F7:
            CODE_12F918();
            if (Neg(Dec(0x050E))) break;
        }
        return;
    CODE_12E902:
        y = R8(0xE7);
        for (;;) { // CODE_12E904
            a = y & 0x10;
            Lsr(); Lsr(); Lsr(); Lsr();
            x = a;
            a = T(kDATA_12E900, x);
            St01(a);
            CODE_12F154();
            a = y;
            c = false;
            Adc(0x10);
            Cmp(a, 0xB0);
            if (c) return; // BCS CODE_12E920
            y = a;
        }
    }

    // CODE_12E921: a mushroom block, POW block, breakable rock, vine/chain,
    // mini vase or ladder (lines 17458-17489).
    void CODE_12E921() {
        x = R8(0x050F);
        if (Cmp(x, 0x05) == 0 && R8(0x0545) != 0) ++x;
        // CODE_12E92E
        a = R8(Db(0x11B675) + x);
        y = R8(Ram::Level_CurrentWorld);
        if (Cmp(y, 0x06) != 0) a = R8(Db(0x11B66E) + x);
        // CODE_12E93B
        y = R8(0xE7);
        const uint8_t pushed = a; // PHA
        --y;
        CODE_12F0BF();
        CODE_159895();
        y = static_cast<uint8_t>(y + 2);
        CODE_12F0FC();
        CODE_1598DF();
        --y;
        a = pushed; // PLA
        St01(a);
        CODE_12F13A();
    }

    // CODE_12E958: cloud/log platforms (lines 17491-17524).
    void CODE_12E958() {
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x04) == 0) {
            CODE_12EE3F(); // JMP
            return;
        }
        // CODE_12E962
        y = R8(0xE7);
        a = R8(0x050F);
        c = true;
        Sbc(0x0A);
        x = a;
        a = R8(Db(0x11B67C) + x);
        St01(a);
        CODE_12F13A();
        if (Dec(0x050E) != 0) {
            do { // CODE_12E978
                CODE_12F8DA();
                a = R8(Db(0x11B67E) + x);
                St01(a);
                CODE_12F13A();
            } while (Dec(0x050E) != 0);
        }
        // CODE_12E988
        CODE_12F8DA();
        a = R8(Db(0x11B680) + x);
        St01(a);
        CODE_12F13A();
    }

    // CODE_12E994: the wavy hill ledges (lines 17526-17576).
    void CODE_12E994() {
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x06) == 0) {
            CODE_12EFF7(); // JMP
            return;
        }
        // CODE_12E99E
        a = R8(Ram::Level_CurrentLevel);
        if (a == 0) { // !Define_SMB2U_LevelID_1_1
            a = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(a, Def::SublevelID_5_3_Cave) == 0) {
                a = R8(0xE9);
                if (Cmp(a, 0x09) == 0) {
                    a = R8(0xE7);
                    if (Cmp(a, 0x0F) == 0) return; // CODE_12E9F0
                }
            }
        }
        // CODE_12E9B8
        x = 0x00;
        for (;;) { // CODE_12E9BA
            W8(0x0B, x);
            x = R8(0xE9);
            CODE_12F8B4();
            x = R8(0x0B);
            y = R8(0xE7);
            a = R8(0x050E);
            W8(0x07, a);
            CODE_12E9F1();
            ++x;
            a = R8(0x07);
            if (a != 0) {
                do { // CODE_12E9D2
                    CODE_12F8DA();
                    CODE_12E9F1();
                } while (R8(0x07) != 0); // BNE on CODE_12E9F1's DEC $07
            }
            // CODE_12E9DA
            CODE_12F8DA();
            ++x;
            CODE_12E9F1();
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            Cmp(a, 0xF0);
            if (c) return; // CODE_12E9F0
            x = 0x03;
            W8(0xE7, a);
        }
    }

    // CODE_12E9F1: one tile of a hill ledge, X = which part (0 left end,
    // 1 middle, 2 right end, +3 for the rows below). Leaves Z from its
    // `DEC $07` -- CODE_12E994's loop tests it.
    void CODE_12E9F1() {
        W8(0x08, x);
        a = R8(0x02);
        W8(0x0714, a);
        c = false;
        Adc(0x70);
        W8(0x02, a);
        a = Ld01();
        if (a != 0) {
            a = R8(0x0714);
            W8(0x02, a);
            goto CODE_12EA6C;
        }
        // CODE_12EA08
        a = R8(0x0714);
        W8(0x02, a);
        a = x;
        if (a == 0) {
            x = 0x02;
            a = Ld01();
            if (Cmp(a, R8(Db(0x11B68B) + x)) != 0) {
                --x;
                if (Cmp(a, R8(Db(0x11B68B) + x)) != 0) {
                    --x;
                    if (Cmp(a, R8(Db(0x11B68B) + x)) != 0) goto CODE_12EA48;
                }
            }
            // CODE_12EA25
            a = R8(Db(0x11B68E) + x);
            if (a != 0) goto CODE_12EA5B;
        }
        // CODE_12EA2A
        x = R8(0x08);
        if (Cmp(x, 0x02) != 0) goto CODE_12EA48;
        a = Ld01();
        if (Cmp(a, R8(Db(0x11B68B) + x)) != 0) {
            --x;
            if (Cmp(a, R8(Db(0x11B68B) + x)) != 0) {
                --x;
                if (Cmp(a, R8(Db(0x11B68B) + x)) != 0) goto CODE_12EA48;
            }
        }
        // CODE_12EA43
        a = R8(Db(0x11B691) + x);
        if (a != 0) goto CODE_12EA5B;
    CODE_12EA48:
        x = 0x08;
        for (;;) { // CODE_12EA4A
            a = Ld01();
            if (Cmp(a, R8(Db(0x11B682) + x)) == 0) break;
            --x;
            if (Neg(x)) goto CODE_12EA6C;
        }
        // CODE_12EA56
        x = R8(0x08);
        a = R8(Db(0x11B682) + x);
    CODE_12EA5B:
        {
            const uint8_t pushed = a; // PHA
            --y;
            CODE_12F0BF();
            ++y;
            a = pushed; // PLA
        }
        St01(a);
        CODE_12F13A();
        ++y;
        CODE_12F0FC();
        --y;
    CODE_12EA6C:
        x = R8(0x08);
        Dec(0x07);
    }

    // CODE_12EA71: a palm tree (lines 17649-17713).
    void CODE_12EA71() {
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x04) == 0) goto CODE_12EAA1;
        a = R8(0x050F);
        c = true;
        Sbc(0x05);
        W8(0x07, a);
        x = a;
        y = R8(0xE7);
        a = R8(Db(0x11B694) + x);
        St01(a);
        CODE_12F13A();
        for (;;) { // CODE_12EA8B
            CODE_12F918();
            a = Ld01();
            if (Cmp(a, 0x40) != 0) return; // CODE_12EAA0
            x = R8(0x07);
            a = R8(Db(0x11B696) + x);
            St01(a);
            CODE_12F13A();
            if (a == 0) return; // BNE CODE_12EA8B on CODE_12F13A's A
        }
    CODE_12EAA1:
        x = 0x00;
        a = R8(0x050F);
        if (Cmp(a, 0x05) != 0) ++x;
        // CODE_12EAAB
        W8(0x07, x);
        y = R8(0xE7);
        a = R8(Db(0x11B698) + x);
        St01(a);
        CODE_12F13A();
        for (;;) { // CODE_12EAB7
            CODE_12F918();
            a = Ld01();
            if (Cmp(a, 0x40) != 0) return; // CODE_12EACE
            x = R8(0x07);
            a = R8(Db(0x11B69A) + x);
            St01(a);
            CODE_12F13A();
            Cmp(y, 0xE0);
            if (c) return; // BCC CODE_12EAB7
        }
    }

    // CODE_12EACF: two-tile small clouds, 3-1's sky cliff only (lines 17715-17736).
    void CODE_12EACF() {
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_3_1) != 0) return;
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        if (Cmp(a, Def::SublevelID_3_1_SkyCliff) != 0) return;
        y = R8(0xE7);
        a = 0x01;
        St01(a);
        CODE_12F13A();
        ++y;
        a = 0x02;
        St01(a);
        CODE_12F13A();
    }

    // CODE_12EAEF: one-tile small clouds, 3-1's sky cliff only (lines 17738-17750).
    void CODE_12EAEF() {
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_3_1) != 0) return;
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        if (Cmp(a, Def::SublevelID_3_1_SkyCliff) != 0) return;
        y = R8(0xE7);
        a = 0x03;
        St01(a);
        CODE_12F13A();
    }

    // =====================================================================
    // Buffer helpers (lines 18772-18845)
    // =====================================================================

    // CODE_12F0A5: step Y one column left, wrapping to the previous screen.
    void CODE_12F0A5() {
        --y;
        a = y & 0x0F;
        if (Cmp(a, 0x0F) != 0) return;
        a = y;
        c = false;
        Adc(0x10);
        y = a;
        W8(0x0B, x);
        x = static_cast<uint8_t>(R8(0xE9) - 1);
        W8(0x0D, x);
        CODE_12F8B4();
        x = R8(0x0B);
    }

    // CODE_12F0BF: blend the tile at Y with its left neighbour's edge
    // (DATA_11B731 -> DATA_11B735). Preserves X and Y.
    void CODE_12F0BF() {
        const uint8_t savedX = x; // PHX
        W8(0x02C7, y);
        a = y & 0x0F;
        if (Cmp(a, 0x0F) == 0) goto CODE_12F0F7;
        a = y;
        if (!Neg(a)) {
            if (Neg(Cmp(a, 0x10))) goto CODE_12F0F7;
        }
        // CODE_12F0D1
        c = true;
        Sbc(0x10);
        y = a;
        x = 0x03;
        a = Ld01();
        if (Cmp(a, R8(Db(0x11B731) + x)) == 0) goto CODE_12F0F7;
        x = 0x03;
        y = R8(0x02C7);
        a = Ld01();
        for (;;) { // CODE_12F0E5
            if (Cmp(a, R8(Db(0x11B731) + x)) == 0) {
                a = R8(Db(0x11B735) + x);
                St01(a);
                CODE_12F13A();
                break;
            }
            // CODE_12F0F4
            --x;
            if (Neg(x)) break;
        }
    CODE_12F0F7:
        y = R8(0x02C7);
        x = savedX; // PLX
    }

    // CODE_12F0FC: the same for the right neighbour (DATA_11B739 ->
    // DATA_11B73D). Preserves X and Y.
    void CODE_12F0FC() {
        const uint8_t savedX = x; // PHX
        W8(0x02C7, y);
        a = y & 0x0F;
        if (a == 0) goto CODE_12F135;
        a = y;
        if (!Neg(a)) {
            if (Neg(Cmp(a, 0x10))) goto CODE_12F135;
        }
        // CODE_12F10C
        c = true;
        Sbc(0x10);
        y = a;
        x = 0x03;
        a = Ld01();
        for (;;) { // CODE_12F114
            if (Cmp(a, R8(Db(0x11B739) + x)) == 0) goto CODE_12F135;
            --x;
            if (Neg(x)) break;
        }
        x = 0x03;
        y = R8(0x02C7);
        a = Ld01();
        for (;;) { // CODE_12F123
            if (Cmp(a, R8(Db(0x11B739) + x)) == 0) {
                a = R8(Db(0x11B73D) + x);
                St01(a);
                CODE_12F13A();
                break;
            }
            // CODE_12F132
            --x;
            if (Neg(x)) break;
        }
    CODE_12F135:
        y = R8(0x02C7);
        x = savedX; // PLX
    }

    // CODE_12F13A / CODE_12F154: write 0 / 1 into the flag layer ($7000
    // above the tile at [$01],y). A is preserved, and the caller's Z/N
    // are A's again (the routine ends `LDA $076E`); C is the `ADC #$70`'s.
    void CODE_12F13A() { WriteFlag(0x00); }
    void CODE_12F154() { WriteFlag(0x01); }
    void WriteFlag(uint8_t flag) {
        W8(0x076E, a);
        a = R8(0x02);
        W8(0x076F, a);
        c = false;
        Adc(0x70);
        W8(0x02, a);
        a = flag;
        St01(a);
        a = R8(0x076F);
        W8(0x02, a);
        a = R8(0x076E);
    }

    // CODE_12EB07: an enterable vase, extending down to the ground
    // (lines 17756-17785).
    void CODE_12EB07() {
        y = R8(0xE7);
        a = R8(0x050F);
        c = true;
        Sbc(0x06);
        x = a;
        a = R8(Db(0x11B69C) + x);
        for (;;) { // CODE_12EB13
            St01(a);
            CODE_12F13A();
            CODE_12F918();
            a = Ld01();
            if (Cmp(a, 0x40) != 0) break;
            a = 0x6B;
        }
        // CODE_12EB25
        a = y;
        c = true;
        Sbc(0x10);
        y = a;
        a = 0x6C;
        St01(a);
        CODE_12F13A();
    }

    // CODE_12EB32: the top of a vine, then the vine down (lines 17787-17822).
    void CODE_12EB32() {
        y = R8(0xE7);
        a = R8(0x050F);
        if (Cmp(a, 0x0D) == 0) goto CODE_12EB57;
        --y;
        CODE_12F0BF();
        CODE_159895();
        ++y;
        a = 0xC1;
        St01(a);
        CODE_12F13A();
        ++y;
        CODE_12F0FC();
        CODE_1598DF();
        --y;
        for (;;) {
            // CODE_12EB54
            CODE_12F918();
        CODE_12EB57:
            a = Ld01();
            if (Cmp(a, 0x40) != 0) return; // CODE_12EB7E
            --y;
            CODE_12F0BF();
            CODE_159895();
            ++y;
            a = 0xC2;
            St01(a);
            CODE_12F13A();
            ++y;
            CODE_12F0FC();
            CODE_1598DF();
            --y;
            a = R8(Ram::Level_IsHorizontalLevelFlag);
            if (a == 0) continue;
            Cmp(y, 0xE0);
            if (c) return; // BCC CODE_12EB54
        }
    }

    // CODE_12EB7F: the bottom of a vine, then the vine up (lines 17831-17856).
    void CODE_12EB7F() {
        y = static_cast<uint8_t>(R8(0xE7) - 1);
        CODE_159895();
        ++y;
        a = 0xC3;
        for (;;) { // CODE_12EB89
            St01(a);
            CODE_12F13A();
            ++y;
            CODE_1598DF();
            --y;
            a = y;
            c = true;
            Sbc(0x10);
            y = a;
            Cmp(a, 0xF0);
            if (c) return; // CODE_12EBA7
            a = Ld01();
            if (Cmp(a, 0x40) != 0) return;
            a = 0xC2;
        }
    }

    // CODE_12EBA8: collectable items and a few misc. things (lines 17862-17876).
    void CODE_12EBA8() {
        x = R8(0x050F);
        a = R8(Db(0x11B69F) + x);
        if (Cmp(a, 0x5A) == 0) {
            a = R8(Db(0x11B69F) + x);
            y = R8(0x0242);
            if (y == 0) a = 0xEB;
        }
        // CODE_12EBBC
        y = R8(0xE7);
        St01(a);
        CODE_12F13A();
    }

    // CODE_12EBC6: bricks / waterfall tops, row by row down the screen
    // (lines 17881-17929). CODE_12EBC4 is its loop's `STA $E7`.
    void CODE_12EBC6() {
        for (;;) {
            a = R8(Ram::Level_CurrentLevel);
            if (Cmp(a, Def::LevelID_1_3) == 0 || Cmp(a, Def::LevelID_3_3) == 0 ||
                Cmp(a, Def::LevelID_4_3) == 0) {
                CODE_12F174(); // CODE_12EBD5: BRL
                return;
            }
            // CODE_12EBD8
            a = R8(0x050F);
            c = true;
            Sbc(0x08);
            W8(0x08, a);
            x = R8(0xE9);
            CODE_12F8B4();
            y = R8(0xE7);
            a = 0x05;
            W8(0x07, a);
            a = Ld01();
            if (Cmp(a, 0x40) != 0) return; // CODE_12EC17
            do { // CODE_12EBF1
                x = R8(0x08);
                a = R8(Ram::Level_CurrentWorld);
                if (Cmp(a, 0x06) == 0) {
                    CODE_15A090();
                    return;
                }
                // CODE_12EBFF
                a = R8(Db(0x11B6AE) + x);
                St01(a);
                CODE_12F13A();
                CODE_12F8DA();
            } while (!Neg(Dec(0x07)));
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            Cmp(a, 0xF0);
            if (c) return; // CODE_12EC17
            W8(0xE7, a); // CODE_12EBC4
        }
    }

    // CODE_12EC18: a waterfall's body (lines 17934-17975). CODE_12EC26 is
    // its loop's `STA $E7`.
    void CODE_12EC18() {
        W8(0x08, 0x00);
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x03) == 0) {
            CODE_159DCA();
            return;
        }
        for (;;) { // CODE_12EC28
            x = R8(0xE9);
            CODE_12F8B4();
            y = static_cast<uint8_t>(R8(0xE7) - 1);
            CODE_12F0BF();
            CODE_159895();
            ++y;
            a = R8(0x050E);
            W8(0x07, a);
            x = R8(0x08);
            do { // CODE_12EC3F
                a = R8(Db(0x11B6B2) + x);
                St01(a);
                CODE_12F13A();
                CODE_12F8DA();
            } while (!Neg(Dec(0x07)));
            CODE_12F0FC();
            CODE_1598DF();
            a = 0x01;
            W8(0x08, a);
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            Cmp(a, 0xF0);
            if (c) return;
            W8(0xE7, a); // CODE_12EC26
        }
    }

    // CODE_12EC63: a pyramid, widening by one tile a row (lines 17977-18109).
    void CODE_12EC63() {
        y = R8(0xE7);
        W8(0x08, 0x00);
        W8(0x0242, 0x00);
        for (;;) { // CODE_12EC6A
            {
                const uint8_t savedY = y; // PHY
                a = y;
                c = false;
                Adc(0x10);
                y = a;
                a = Ld01();
                if (Cmp(a, 0x40) != 0) Inc(0x0242);
                // CODE_12EC79
                y = savedY; // PLY
            }
            a = R8(0x0242) != 0 ? 0x8A : 0x84;
            // CODE_12EC85
            St01(a);
            CODE_12F13A();
            x = R8(0x08);
            if (x != 0) {
                ++y;
                a = R8(0x0242) != 0 ? 0x8B : 0x88;
                // CODE_12EC9A
                St01(a);
                CODE_12F13A();
                --x;
                if (x != 0) {
                    do { // CODE_12ECA2
                        ++y;
                        a = R8(0x0242) != 0 ? 0x8C : 0x85;
                        // CODE_12ECAE
                        St01(a);
                        CODE_12F13A();
                        --x;
                    } while (x != 0);
                    x = R8(0x08);
                    do { // CODE_12ECB8
                        ++y;
                        a = R8(0x0242) != 0 ? 0x8D : 0x86;
                        // CODE_12ECC4
                        St01(a);
                        CODE_12F13A();
                        --x;
                    } while (Cmp(x, 0x01) != 0);
                }
                // CODE_12ECCE
                ++y;
                a = R8(0x0242) != 0 ? 0x8E : 0x89;
                // CODE_12ECDA
                St01(a);
                CODE_12F13A();
            }
            // CODE_12ECDF
            ++y;
            a = R8(0x0242) != 0 ? 0x8F : 0x87;
            // CODE_12ECEB
            St01(a);
            CODE_12F13A();
            if (Cmp(a, 0x8F) == 0) return;
            // CODE_12ECF5
            Inc(0x08);
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            W8(0xE7, a);
            c = true;
            Sbc(R8(0x08));
            y = a;
        }
    }

    // CODE_12ED1C: an unused object slot (line 18111).
    void CODE_12ED1C() {}

    // CODE_12ED1D: one row of a whale (lines 18118-18175). $050F - $0C
    // picks the row; $0246 set means "not the top row".
    void CODE_12ED1D() {
        y = R8(0xE7);
        a = R8(0x050F);
        c = true;
        Sbc(0x0C);
        x = a;
        if (Cmp(a, 0x03) != 0) {
            a = R8(0x0246);
            if (a == 0) goto CODE_12ED41;
        }
        // CODE_12ED2F
        {
            const uint8_t savedX = x; // PHX
            x = a;
            --x;
            CODE_12F0A5();
            a = R8(Db(0x11B6D7) + x);
            St01(a);
            CODE_12F13A();
            CODE_12F8DA();
            x = savedX; // PLX
        }
    CODE_12ED41:
        a = R8(Db(0x11B6C3) + x);
        St01(a);
        CODE_12F13A();
        Dec(0x050E);
        CODE_12F8DA();
        a = R8(Db(0x11B6C7) + x);
        St01(a);
        CODE_12F13A();
        Dec(0x050E);
        do { // CODE_12ED5A
            CODE_12F8DA();
            a = R8(Db(0x11B6CB) + x);
            St01(a);
            CODE_12F13A();
            Dec(0x050E);
            a = R8(0x050E);
        } while (Cmp(a, 0x01) != 0);
        CODE_12F8DA();
        a = R8(Db(0x11B6CF) + x);
        St01(a);
        CODE_12F13A();
        Dec(0x050E);
        CODE_12F8DA();
        a = R8(Db(0x11B6D3) + x);
        St01(a);
        CODE_12F13A();
        if (Cmp(x, 0x03) != 0) {
            x = R8(0x0246);
            if (x == 0) return; // CODE_12EDA0
        }
        // CODE_12ED91
        --x;
        CODE_12F8DA();
        a = R8(Db(0x11B6DA) + x);
        St01(a);
        CODE_12F13A();
        CODE_12F0A5();
    }

    // CODE_12EDA1: a whale, or world 7's diagonal chain (lines 18184-18264).
    void CODE_12EDA1() {
        W8(0x0242, 0x00);
        W8(0x0246, 0x00);
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x06) == 0) {
            CODE_12F091(); // JMP
            return;
        }
        // CODE_12EDB1
        a = R8(0x050E);
        W8(0x07, a);
        a = 0x0C;
        W8(0x050F, a);
        CODE_12ED1D();
        Inc(0x050F);
        a = R8(0x07);
        W8(0x050E, a);
        a = R8(0xE7);
        c = false;
        Adc(0x10);
        W8(0xE7, a);
        x = R8(0xE9);
        CODE_12F8B4();
        Inc(0x0246);
        CODE_12ED1D();
        Inc(0x050F);
        a = y & 0xF0;
        if (Cmp(a, 0xB0) == 0) {
            a = R8(0x07);
            if (!Neg(Cmp(a, 0x0D))) Inc(0x0242); // CMP #$0D / BMI skips
            goto CODE_12EE15;
        }
        // CODE_12EDED
        Inc(0x0242);
        for (;;) {
            // CODE_12EDF0
            W8(0x0247, 0x00);
            a = R8(0x07);
            W8(0x050E, a);
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            W8(0xE7, a);
            Cmp(a, 0xB0); // BCC CODE_12EE03: both arms land there
            // CODE_12EE03
            x = R8(0xE9);
            CODE_12F8B4();
            Inc(0x0246);
            CODE_12ED1D();
            a = y & 0xF0;
            if (Cmp(a, 0xB0) != 0) {
                // CODE_12EE2A
                a = R8(0x050F);
                Cmp(a, 0x0E);
                if (!c) continue; // BCC CODE_12EDF0
                CODE_12F8DA();
                CODE_12F8DA();
                a = 0x11;
                St01(a);
                CODE_12F13A();
                return;
            }
        CODE_12EE15:
            Inc(0x0247);
            CODE_12F8DA();
            CODE_12F8DA();
            a = 0xE1;
            St01(a);
            CODE_12F13A();
            Inc(0x050F);
        }
    }

    // CODE_12EE3F: world 5's log/cloud platform (lines 18266-18301).
    void CODE_12EE3F() {
        y = R8(0xE7);
        a = R8(0x050F);
        c = true;
        Sbc(0x0A);
        x = a;
        CODE_12EE85();
        a = R8(Db(0x11B6DF) + x);
        St01(a);
        CODE_12F13A();
        CODE_159D4B();
        x = R8(0x07);
        if (Dec(0x050E) != 0) {
            do { // CODE_12EE5E
                CODE_12F8DA();
                a = R8(Db(0x11B6E2) + x);
                St01(a);
                CODE_12F13A();
                CODE_159D4B();
            } while (Dec(0x050E) != 0);
        }
        // CODE_12EE72
        CODE_12F8DA();
        CODE_12EE85();
        a = R8(Db(0x11B6E4) + x);
        St01(a);
        CODE_12F13A();
        CODE_159D4B();
    }

    // CODE_12EE85: X = 2 (the "joined" variant) unless the cell is empty.
    void CODE_12EE85() {
        W8(0x07, x);
        a = Ld01();
        if (Cmp(a, 0x40) != 0) x = 0x02;
    }

    // CODE_12EE90: 5-3's large trees (lines 18303-18395).
    void CODE_12EE90() {
        W8(0x07, 0x00);
    CODE_12EE92:
        W8(0x024A, 0x00);
    CODE_12EE95:
        y = R8(0xE7);
        x = R8(0xE9);
        CODE_12F8B4();
        a = Ld01();
        if (Cmp(a, 0x40) != 0) goto CODE_12EED5;
        for (;;) { // CODE_12EEA2
            a = R8(0x024A);
            c = false;
            Adc(0x5C);
            St01(a);
            CODE_12F154();
            a = Inc(0x024A);
            a &= 0x0F;
            if (Cmp(a, 0x0C) == 0) break;
            CODE_12F8DA();
        }
        // CODE_12EEBE
        y = R8(0xE7);
        CODE_12F918();
        W8(0xE7, y);
        Inc(0x07);
        a = R8(0x024A);
        if (Cmp(a, 0x1C) == 0) goto CODE_12EE92;
        a = 0x10;
        W8(0x024A, a);
        goto CODE_12EE95;
    CODE_12EED5:
        a = R8(0x07);
        if (Cmp(a, 0x0F) == 0) return; // CODE_12EF22
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_5_3) == 0) {
            a = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(a, Def::SublevelID_5_3_BigTreePlain) == 0) {
                a = R8(0xE9);
                if (Cmp(a, 0x08) != 0) return;
            }
        }
        // CODE_12EEEF
        a = y;
        c = true;
        Sbc(0x11);
        y = a;
        a = 0x0E;
        c = false;
        Adc(0x5C);
        St01(a);
        CODE_12F154();
        ++y;
        a = 0x0F;
        c = false;
        Adc(0x5C);
        St01(a);
        x = 0x0A;
        do { // CODE_12EF08
            CODE_12F8DA();
            --x;
        } while (!Neg(x));
        a = 0x0C;
        c = false;
        Adc(0x5C);
        St01(a);
        CODE_12F8DA();
        a = 0x0D;
        c = false;
        Adc(0x5C);
        St01(a);
        CODE_12F154();
    }

    // CODE_12EF23: the dirt wall behind 6-3's Bob-omb door gate, three
    // tiles a row for nine rows (lines 18397-18446).
    void CODE_12EF23() {
        a = R8(0xE7);
        W8(0x0721, a);
        x = 0x00;
        do { // CODE_12EF2A
            y = R8(0xE7);
            a = R8(Db(0x11B6ED) + x);
            St01(a);
            if (Cmp(a, 0x83) != 0) CODE_12F154();
            else CODE_12F13A(); // CODE_12EF3A
            // CODE_12EF3D
            ++x;
            ++y;
            a = R8(Db(0x11B6ED) + x);
            St01(a);
            if (Cmp(a, 0x83) != 0) CODE_12F154();
            else CODE_12F13A(); // CODE_12EF4D
            // CODE_12EF50
            ++x;
            ++y;
            a = R8(Db(0x11B6ED) + x);
            St01(a);
            CODE_12F154();
            ++x;
            ++y;
            y = R8(0xE7);
            a = y;
            c = false;
            Adc(0x10);
            W8(0xE7, a);
        } while (Cmp(x, 0x1B) != 0);
        a = R8(0x0721);
        W8(0xE7, a);
        CODE_15A2A7();
    }

    // CODE_12EF72: the doors -- locked, then five colours (lines 18448-18486).
    void CODE_12EF72() {
        y = R8(0xE7);
        a = R8(0x050F);
        if (Cmp(a, 0x09) == 0 && R8(Ram::Player_HasUnlockedDoor) != 0) Inc(0x050F);
        // CODE_12EF83
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_7_2) == 0) {
            a = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(a, Def::SublevelID_7_2_LevelEntrance) == 0) {
                a = R8(0x050F);
                if (Cmp(a, 0x0B) == 0) {
                    x = 0x05;
                    goto CODE_12EFA3;
                }
            }
        }
        // CODE_12EF9C
        a = R8(0x050F);
        c = true;
        Sbc(0x09);
        x = a;
    CODE_12EFA3:
        a = R8(Db(0x11B708) + x);
        St01(a);
        CODE_12F13A();
        CODE_12F918();
        a = R8(Db(0x11B70E) + x);
        St01(a);
        CODE_12F13A();
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x05) != 0 && Cmp(a, 0x06) != 0) CODE_12F92C();
    }

    // CODE_12EFC5: one row of world 7's wavy ledge (lines 18490-18514).
    void CODE_12EFC5() {
        y = R8(0xE7);
        a = R8(0x050F);
        c = true;
        Sbc(0x0A);
        x = a;
        a = R8(Db(0x11B714) + x);
        St01(a);
        CODE_12F13A();
        if (Dec(0x050E) != 0) {
            do { // CODE_12EFDB
                CODE_12F8DA();
                a = R8(Db(0x11B719) + x);
                St01(a);
                CODE_12F13A();
            } while (Dec(0x050E) != 0);
        }
        // CODE_12EFEB
        CODE_12F8DA();
        a = R8(Db(0x11B71E) + x);
        St01(a);
        CODE_12F13A();
    }

    // CODE_12EFF7: world 7's wavy ledge, top, second row, then fill rows
    // down to the ground (lines 18516-18561).
    void CODE_12EFF7() {
        a = R8(0x050E);
        W8(0x07, a);
        a = 0x0C;
        W8(0x050F, a);
        CODE_12EFC5();
        a = R8(0xE7);
        c = false;
        Adc(0x10);
        W8(0xE7, a);
        y = a;
        a = 0x0D;
        W8(0x050F, a);
        a = R8(0x07);
        W8(0x050E, a);
        CODE_12EFC5();
        for (;;) { // CODE_12F019
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            W8(0xE7, a);
            y = a;
            a = 0x0E;
            W8(0x050F, a);
            a = R8(0x07);
            W8(0x050E, a);
            x = R8(0xE9);
            CODE_12F8B4();
            a = Ld01();
            if (Cmp(a, 0x40) != 0) return; // CODE_12F03F
            CODE_12EFC5();
            a = R8(0xE7);
            Cmp(a, 0xE0);
            if (c) return;
        }
    }

    // CODE_12F040: vertical logs, down to the ground (lines 18567-18590).
    void CODE_12F040() {
        x = R8(Ram::Level_CurrentWorld);
        y = R8(0xE7);
        a = R8(Db(0x11B723) + x);
        St01(a);
        CODE_12F13A();
        for (;;) { // CODE_12F04D
            CODE_12F918();
            a = Ld01();
            if (Cmp(a, 0x40) != 0) return; // CODE_12F069
            x = R8(Ram::Level_CurrentWorld);
            a = R8(Db(0x11B72A) + x);
            St01(a);
            CODE_12F13A();
            if (Cmp(x, 0x04) != 0) continue;
            Cmp(y, 0xE0);
            if (c) return;
        }
    }

    // CODE_12F06A: Wart's vegetable machine, 6x4 tiles from DATA_11D04C
    // (lines 18596-18617).
    void CODE_12F06A() {
        Dec(0xE7);
        Dec(0xE7);
        x = 0x00;
        for (;;) { // CODE_12F070
            y = R8(0xE7);
            a = 0x05;
            W8(0x0712, a);
            do { // CODE_12F077
                a = R8(Db(0x11D04C) + x);
                St01(a);
                ++x;
                if (Cmp(x, 0x18) == 0) return; // CODE_12F090
                ++y;
            } while (!Neg(Dec(0x0712)));
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            W8(0xE7, a);
        }
    }

    // CODE_12F091: 7-2's diagonal chain (lines 18623-18634).
    void CODE_12F091() {
        y = R8(0xE7);
        do { // CODE_12F093
            a = 0x58;
            St01(a);
            CODE_12F13A();
            a = y;
            c = false;
            Adc(0x0F);
            y = a;
        } while (Dec(0x050E) != 0);
    }

    // CODE_12F174: 1-3/3-3/4-3's brick rows, row by row down the screen
    // (lines 18772-18812).
    void CODE_12F174() {
        for (;;) {
            W8(0x08, 0x00);
            x = R8(0xE9);
            CODE_12F8B4();
            CODE_12F1C5();
            y = R8(0xE7);
            a = 0x05;
            W8(0x07, a);
            a = Ld01();
            if (Cmp(a, 0x40) != 0) {
                if (Cmp(a, 0x1B) != 0 && Cmp(a, 0x1D) != 0) return; // CODE_12F1C4
                goto CODE_12F1AE;
            }
            for (;;) { // CODE_12F194
                x = R8(0x08);
                a = R8(0x0719);
                if (a != 0) {
                    x = a;
                    W8(0x0719, 0x00);
                }
                // CODE_12F19F
                a = Ld01();
                if (Cmp(a, 0x1D) != 0) {
                    a = T(kDATA_12F16E, x);
                    St01(a);
                    CODE_12F13A();
                }
            CODE_12F1AE:
                CODE_12F8DA();
                Inc(0x08);
                if (Neg(Dec(0x07))) break;
            }
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            Cmp(a, 0xF0);
            if (c) return;
            W8(0xE7, a);
        }
    }

    // CODE_12F1C5: close off the brick row's left end (lines 18814-18830).
    void CODE_12F1C5() {
        W8(0x0719, 0x00);
        y = R8(0xE7);
        CODE_12F0A5();
        a = Ld01();
        if (Cmp(a, 0x21) == 0) {
            a = 0x1C; // CODE_12F1DB
        } else if (Cmp(a, 0x2B) == 0) {
            a = 0x2A;
        } else {
            return; // CODE_12F1E2
        }
        // CODE_12F1DD
        St01(a);
        Inc(0x0719);
    }

    // CODE_12F1F3: 4-3's tower roof, one tile a row below (lines 18847-18876).
    void CODE_12F1F3() {
        a = R8(0x0768);
        if (a == 0) return;
        W8(0x0715, R8(0x01));
        a = R8(0x02);
        W8(0x0716, a);
        W8(0x0717, y);
        CODE_12F918();
        // DATA_12F1E3 (10 bytes) and DATA_12F1ED (6) are read through the
        // bus (manifest SMB2U_TowerRoofTileTables): $076A is only ever
        // INCed -- nothing resets it -- so on 4-3's tower roof the first
        // index runs past its table into DATA_12F1ED and CODE_12F1F3's own
        // bytes, and the port has to read what the CPU reads there.
        a = R8(0x076A);
        Lsr();
        x = a;
        a = R8(0x12F1E3 + x);
        c = false;
        Adc(R8(0x050E));
        x = a;
        a = R8(0x12F1ED + x);
        St01(a);
        CODE_12F13A();
        Inc(0x076A);
        a = R8(0x0715);
        W8(0x01, a);
        a = R8(0x0716);
        W8(0x02, a);
        y = R8(0x0717);
    }

    // =====================================================================
    // CODE_12F240: clear a quarter of the level buffer, one per step of
    // the preview's fade-out -- X = the brightness mirror $FE ^ $0F picks
    // $7E2000/$5800 (<- $40, empty) or $9000/$C800 (<- 0, the flag layer),
    // $3800 bytes each (lines 18883-18899).
    // =====================================================================
    void CODE_12F240() {
        a = R8(0x00FE) ^ 0x0F;
        x = a;
        // REP #$20
        W16(0x00, 0x3800);
        W16(0x02, static_cast<uint16_t>(T(kDATA_12F230, x) | (T(kDATA_12F230, x + 1) << 8)));
        const uint16_t dest = static_cast<uint16_t>(T(kDATA_12F238, x) | (T(kDATA_12F238, x + 1) << 8));
        y = 0x7E; // #$7E2000>>16
        InitializeSelectedRAM_Entry2(dest);
        // SEP #$20: A's low byte is what Entry2 left, the $3800 size.
        a = 0x00;
    }

    // =====================================================================
    // CODE_12F4F1: decode every sublevel of the current level, highest
    // first, then the whole-level passes (lines 19280-19311).
    // =====================================================================
    void CODE_12F4F1() {
        const uint8_t savedSublevel = R8(Ram::Level_CurrentSublevelOfLevel); // PHA
        x = R8(Ram::Level_CurrentLevel);
        a = R8(0x11CF30 + x);
        W8(0x02E5, a);
        W8(Ram::Level_CurrentSublevelOfLevel, a);
        do { // CODE_12F502
            x = R8(Ram::Level_CurrentLevel);
            a = R8(0x11D098 + x);
            c = false;
            Adc(R8(Ram::Level_CurrentSublevelOfLevel));
            x = a;
            a = R8(0x11D0AD + x);
            W8(0xD9, a);
            a = R8(0x11D17F + x);
            W8(0xDA, a);
            CODE_12F55F();
            CODE_15A123();
            CODE_159C8C();
        } while (!Neg(Dec(Ram::Level_CurrentSublevelOfLevel)));
        a = savedSublevel; // PLA
        W8(Ram::Level_CurrentSublevelOfLevel, a);
        CODE_159C53();
        CODE_15A1A3();
        CODE_12F53A();
    }

    // CODE_12F53A: 1-1's hard-coded column at $7E3E7F -- $CA, then $C7
    // down to row $C0 (lines 19313-19333).
    void CODE_12F53A() {
        a = R8(Ram::Level_CurrentLevel);
        if (a != 0) return; // !Define_SMB2U_LevelID_1_1
        W8(0x01, 0x7F);
        W8(0x02, 0x3E);
        W8(0x03, 0x7E);
        y = 0x00;
        a = 0xCA;
        for (;;) { // CODE_12F54F
            St01(a);
            a = y;
            c = false;
            Adc(0x10);
            if (Cmp(a, 0xD0) == 0) return;
            y = a;
            a = 0xC7;
        }
    }

    // CODE_12F55F: one sublevel's header, then its terrain (lines 19335-19400).
    void CODE_12F55F() {
        y = 0x03;
        a = LdaInd(0xD9);
        Lsr();
        a &= 0x1C;
        W8(0x0560, a);
        y = 0x00;
        a = LdaInd(0xD9);
        Asl();
        a = 0x00;
        Rol();
        W8(Ram::Level_IsHorizontalLevelFlag, a);
        W8(0xE9, 0x00);
        y = 0x02;
        a = LdaInd(0xD9);
        x = a;
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(Ram::Level_ScreensInLvl, a);
        a = x & 0x03;
        W8(0x0544, a);
        a = x;
        Lsr(); Lsr();
        a &= 0x03;
        W8(0x0545, a);
        --y;
        a = LdaInd(0xD9) & 0x1F;
        if (Cmp(a, 0x1F) != 0) {
            W8(0x0543, a);
            y = static_cast<uint8_t>(y + 3);
            W8(0xE5, 0x00);
            W8(0xE6, 0x00);
            x = R8(Ram::Level_CurrentLevel);
            a = R8(0x11D098 + x);
            c = false;
            Adc(R8(Ram::Level_CurrentSublevelOfLevel));
            x = a;
            a = R8(0x15A400 + x); // DATA_15A400
            if (a == 0) {
                CODE_12F720(); // CODE_12F5BE
            } else if (Cmp(a, 0x01) == 0) {
                CODE_159400();
            }
        }
        // CODE_12F5C1
        W8(0xE6, 0x00);
        a = 0x03;
        W8(0x04, a);
        CODE_12F60E();
        a = 0x22 | R8(Ram::Global_FrameCounter);
        W8(0x0585, a);
    }

    // =====================================================================
    // The object stream (lines 19441-19662)
    // =====================================================================

    // CODE_12F5E8 ($12F5E4): ($D9) = $1A00, where CODE_14E425 put a
    // vase's header and objects.
    void CODE_12F5E8() {
        a = 0x1A;
        W8(0xDA, a);
        W8(0xD9, 0x00);
    }

    // CODE_12F60E: a sublevel's object stream from ($D9) + $04 + 1 to its
    // $FF: $Fx bytes are commands (CODE_12F690), anything else a position
    // byte followed by an object byte (lines 19441-19498).
    void CODE_12F60E() {
        W8(0xE9, 0x00);
        CODE_12F610();
    }
    // CODE_12F610 ($12F60C): the same with the screen $E9 already set (a
    // vase interior's stream).
    void CODE_12F610() {
        // Not in the cartridge: the object pass's writes, by entry
        // (Game::DebugLogLayoutWrites).
        struct Watch {
            LevelDecoder& d;
            explicit Watch(LevelDecoder& decoder) : d(decoder) {
                if (d.layoutLog_) d.SetDebugWriteWatch(&LevelDecoder::LogWrite, &d);
            }
            ~Watch() { d.SetDebugWriteWatch(nullptr, nullptr); }
        } watch(*this);
        for (;;) {
            y = R8(0x04);
            for (;;) { // CODE_12F612
                ++y;
                if (streamLog_) streamLog_->push_back({R16(0xD9), y}); // not in the cartridge (Game::DebugLogObjectStream)
                a = LdaInd(0xD9);
                if (Cmp(a, 0xFF) == 0) return; // CODE_12F60D
                a &= 0x0F;
                W8(0xE5, a);
                a = LdaInd(0xD9) & 0xF0;
                if (Cmp(a, 0xF0) != 0) break;
                a = R8(0xE5);
                W8(0x0F, y);
                CODE_12F690();
                y = R8(0x0F);
            }
            // CODE_12F630
            CODE_12F67C();
            ++y;
            W8(0x04, y);
            CODE_12F8A7();
            a = LdaInd(0xD9);
            Lsr(); Lsr(); Lsr(); Lsr();
            W8(0x050F, a);
            Cmp(a, 0x03);
            if (c) {
                // CODE_12F65F
                a = LdaInd(0xD9) & 0x0F;
                W8(0x050E, a);
                a = R8(0x050F);
                c = true;
                Sbc(0x03);
                W8(0x050F, a);
                CODE_12E460();
                continue;
            }
            const uint8_t pushed = a; // PHA
            a = LdaInd(0xD9) & 0x0F;
            W8(0x050F, a);
            a = pushed; // PLA
            if (a == 0) {
                // CODE_12F674
                a = R8(0x050F);
                CODE_12E47F();
            } else if (Cmp(a, 0x01) == 0) {
                CODE_12E4A4();
            } else {
                CODE_12EBA8(); // CODE_12F65A
            }
        }
    }

    // CODE_12F67C: advance the position $E6 by A, wrapping to the next
    // screen ($E9) at $F0 (lines 19502-19514).
    void CODE_12F67C() {
        c = false;
        Adc(R8(0xE6));
        if (c) {
            Adc(0x0F); // carry set: +$10
        } else {
            // CODE_12F685
            if (Cmp(a, 0xF0) != 0) {
                W8(0xE6, a); // CODE_12F68D
                return;
            }
            a = 0x00;
        }
        // CODE_12F68B
        Inc(0xE9);
        W8(0xE6, a);
    }

    // CODE_12F690: a $Fx command in the object stream (JSR table).
    void CODE_12F690() {
        Asl();
        x = a;
        switch (x >> 1) { // JMP (DATA_12F695,x)
        case 0: case 1: case 6: CODE_12F6CA(); return;
        case 2: CODE_12F6B8(); return;
        case 3: CODE_12F6B6(); return;
        case 4: CODE_12F708(); return;
        case 5: CODE_12F6CD(); return;
        default: DispatchOverrun("DATA_12F695", x);
        }
    }

    // CODE_12F6A3: a $Fx command in the terrain stream (JSL table).
    void CODE_12F6A3() {
        Asl();
        x = a;
        switch (x >> 1) { // JMP (DATA_12F6A8,x)
        case 0: CODE_12F6EE(); return;
        case 1: CODE_12F6F3(); return;
        case 2: CODE_12F6C0(); return;
        case 3: CODE_12F6BD(); return;
        case 4: CODE_12F70D(); return;
        case 5: return; // CODE_12F712: RTL
        case 6: CODE_12F713(); return;
        default: DispatchOverrun("DATA_12F6A8", x);
        }
    }

    // CODE_12F6B6 / CODE_12F6B8: skip two / one screens.
    void CODE_12F6B6() {
        Inc(0xE9);
        CODE_12F6B8();
    }
    void CODE_12F6B8() {
        Inc(0xE9);
        W8(0xE6, 0x00);
    }

    // CODE_12F6BD / CODE_12F6C0: the terrain runs on two / one more screens.
    void CODE_12F6BD() {
        Inc(0x0542);
        CODE_12F6C0();
    }
    void CODE_12F6C0() {
        Inc(0x0542);
        W8(0x0E, 0x00);
        W8(0x09, 0x00);
    }

    // CODE_12F6CA: skip a parameter byte.
    void CODE_12F6CA() { Inc(0x0F); }

    // CODE_12F6CD: this screen's two pointer bytes into $051F.
    void CODE_12F6CD() {
        y = static_cast<uint8_t>(R8(0x0F) + 1);
        a = R8(0xE9);
        Asl();
        x = a;
        a = LdaInd(0xD9);
        W8(0x051F + x, a);
        ++y;
        ++x;
        a = LdaInd(0xD9);
        W8(0x051F + x, a);
        W8(0x0F, y);
    }

    // CODE_12F6E3: the next stream byte's top three bits.
    void CODE_12F6E3() {
        y = static_cast<uint8_t>(R8(0x0F) + 1);
        a = LdaInd(0xD9);
        Lsr(); Lsr(); Lsr(); Lsr(); Lsr();
    }

    // CODE_12F6EE / CODE_12F6F3: where the terrain run ends ($0E), in
    // columns (horizontal) or rows (vertical, x16).
    void CODE_12F6EE() {
        CODE_12F6E3();
        CODE_12F6F9();
    }
    void CODE_12F6F3() {
        CODE_12F6E3();
        c = false;
        Adc(0x08);
        CODE_12F6F9();
    }
    void CODE_12F6F9() {
        W8(0x0E, a);
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a != 0) return;
        a = R8(0x0E);
        Asl(); Asl(); Asl(); Asl();
        W8(0x0E, a);
    }

    // CODE_12F708: back to screen 0.
    void CODE_12F708() {
        W8(0xE9, 0x00);
        W8(0xE6, 0x00);
    }

    // CODE_12F70D: the terrain run ends on this screen.
    void CODE_12F70D() {
        W8(0x0542, 0x00);
        W8(0x0E, 0x00);
    }

    // CODE_12F713: a new ground type set ($0560).
    void CODE_12F713() {
        y = static_cast<uint8_t>(R8(0x0F) + 1);
        a = LdaInd(0xD9) & 0x0F;
        Asl(); Asl();
        W8(0x0560, a);
    }

    // =====================================================================
    // CODE_12F720: the sublevel's terrain -- scan the stream for the next
    // ground-setting change, fill every column/row up to it with the
    // current ground (CODE_12F7D2), repeat (lines 19662-19767).
    // =====================================================================
    void CODE_12F720() {
        W8(0x0542, 0x00);
        W8(0x09, 0x00);
    CODE_12F725:
        a = LdaInd(0xD9);
        if (Cmp(a, 0xFF) == 0) {
            a = static_cast<uint8_t>(R8(Ram::Level_ScreensInLvl) + 2);
            W8(0x0542, a);
            W8(0x0E, 0x00);
            goto CODE_12F77D;
        }
        // CODE_12F737
        a = LdaInd(0xD9) & 0xF0;
        if (a == 0) goto CODE_12F761;
        if (Cmp(a, 0xF0) != 0) {
            // CODE_12F765
            c = false;
            Adc(R8(0x09));
            if (c) {
                Adc(0x0F);
            } else {
                // CODE_12F76E
                if (Cmp(a, 0xF0) != 0) goto CODE_12F777;
                a = 0x00;
            }
            // CODE_12F774
            Inc(0x0542);
        CODE_12F777:
            W8(0x09, a);
            y = static_cast<uint8_t>(y + 2);
            goto CODE_12F725;
        }
        W8(0x02C8, 0x00);
        a = LdaInd(0xD9) & 0x0F;
        W8(0x0F, y);
        CODE_12F6A3();
        y = R8(0x0F);
        a = LdaInd(0xD9) & 0x0F;
        Cmp(a, 0x02);
        if (!c) goto CODE_12F77D;
        if (Cmp(a, 0x06) == 0) goto CODE_12F761;
        if (Cmp(a, 0x05) != 0) goto CODE_12F762;
        ++y;
    CODE_12F761:
        ++y;
    CODE_12F762:
        ++y;
        goto CODE_12F725;

    CODE_12F77D:
        CODE_12F8A7();
        CODE_12F7D2();
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a != 0) {
            a = Inc(0xE5);
            if (Cmp(a, 0x10) == 0) {
                Inc(0xE9);
                W8(0xE5, 0x00);
            }
        } else {
            // CODE_12F796
            a = 0x10;
            CODE_12F67C();
        }
        // CODE_12F79B
        a = R8(0xE9);
        if (Cmp(a, R8(0x0542)) != 0) goto CODE_12F77D;
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a != 0) {
            a = R8(0xE5);
            Cmp(a, R8(0x0E));
            if (!c) goto CODE_12F77D;
        } else {
            // CODE_12F7AE
            a = R8(0xE6);
            Cmp(a, R8(0x0E));
            if (!c) goto CODE_12F77D;
        }
        // CODE_12F7B4
        a = LdaInd(0xD9);
        if (Cmp(a, 0xFF) == 0) return; // CODE_12F7D1
        ++y;
        a = LdaInd(0xD9) & 0x1F;
        W8(0x0543, a);
        ++y;
        goto CODE_12F725;
    }

    // CODE_12F7D2: one column (horizontal level) or row (vertical) of
    // ground at $E7 from ground set $0543: each DATA_11B741/DATA_11B7BD
    // byte holds four 2-bit ground kinds (lines 19779-19814).
    void CODE_12F7D2() {
        W8(0x04, y);
        a = R8(0x0543);
        Asl(); Asl();
        x = a;
        y = R8(0xE7);
        for (;;) { // CODE_12F7DC
            a = R8(Ram::Level_IsHorizontalLevelFlag);
            a = a != 0 ? R8(0x11B741 + x) : R8(0x11B7BD + x); // CODE_12F7E6 / DATA_11B7BD
            // CODE_12F7EA
            W8(0x0717, a);
            Lsr(); Lsr(); Lsr(); Lsr(); Lsr(); Lsr(); // CODE_12F815
            CODE_12F81B();
            a = R8(0x0717);
            Lsr(); Lsr(); Lsr(); Lsr(); // CODE_12F817
            CODE_12F81B();
            a = R8(0x0717);
            Lsr(); Lsr(); // CODE_12F819
            CODE_12F81B();
            a = R8(0x0717);
            CODE_12F81B();
            a = R8(Ram::Level_IsHorizontalLevelFlag);
            if (a != 0) {
                ++x;
                if (!c) continue; // BCC: CODE_12F81B's carry out of Y + $10
                y = R8(0x04);
                return;
            }
            // CODE_12F80C
            ++x;
            a = y & 0x0F;
            if (a != 0) continue;
            y = R8(0x04);
            return;
        }
    }

    // CODE_12F81B: one ground cell, A = its 2-bit kind (0 = leave it).
    // Leaves C from `ADC #$10` on a horizontal level -- CODE_12F7D2's loop
    // runs until Y wraps (lines 19817-19875).
    void CODE_12F81B() {
        a &= 0x03;
        W8(0x0210, x); // !RAM_SMB2U_Global_ScratchRAM7E0210
        if (a == 0) goto CODE_12F88C;
        c = false;
        Adc(R8(0x0560));
        x = a;
        W8(0x0C, x);
        W8(0x0D, y);
        x = R8(Ram::Level_CurrentWorld);
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a == 0) {
            W8(0xDC, R8(0x11AB8F + x));
            W8(0xDD, R8(0x11AB9D + x));
        } else {
            // CODE_12F842
            W8(0xDC, R8(0x11AB88 + x));
            W8(0xDD, R8(0x11AB96 + x));
        }
        a = 0x11; // DATA_11ABC4>>16 / DATA_11ABA4>>16
        W8(0xDE, a);
        // CODE_12F850
        y = R8(0x0C);
        a = LdaLong(0xDC);
        {
            const uint8_t pushed = a; // PHA
            if (R8(0xE9) == 0 && (R8(0x0D) & 0x0F) == 0) {
                a = pushed; // PLA
                goto CODE_12F880;
            }
            // CODE_12F862
            if ((R8(0x0D) & 0xF0) == 0) {
                a = pushed;
                goto CODE_12F883;
            }
            // CODE_12F86B
            a = pushed;
        }
        CODE_12FEF4();
        if (Cmp(y, 0x00) == 0) goto CODE_12F880;
        x = R8(0x02C8);
        if (x == 0) CODE_12FE34();
        else CODE_12FE84(); // CODE_12F87D
    CODE_12F880:
        CODE_12FF2F();
    CODE_12F883:
        CODE_12FFC6();
        x = R8(0x0C);
        y = R8(0x0D);
        St01(a);
    CODE_12F88C:
        x = R8(0x0210);
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a == 0) {
            ++y;
            return;
        }
        // CODE_12F895
        a = y;
        c = false;
        Adc(0x10);
        y = a;
        a &= 0xF0;
        if (a != 0) return;
        if (R8(0x02C8) != 0) return;
        Inc(0x02C8);
    }

    // =====================================================================
    // Position helpers (lines 19877-19946)
    // =====================================================================

    // CODE_12F8A7: point [$01] at screen $E9 and set $E7 = $E6 + $E5.
    void CODE_12F8A7() {
        x = R8(0xE9);
        CODE_12F8B4();
        a = R8(0xE6);
        c = false;
        Adc(R8(0xE5));
        W8(0xE7, a);
    }

    // CODE_12F8B4: [$01] = screen X of the current sublevel's buffer
    // (DATA_11AAF0/AAFB/AB06), offset by the sublevel's DATA_11AB11 unless
    // the player is inside a vase or subspace. Preserves X and Y.
    void CODE_12F8B4() {
        W8(0x02F5, y);
        a = static_cast<uint8_t>(R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) - 1);
        if (a != 0) {
            const uint8_t savedX = x; // PHX
            x = R8(Ram::Level_CurrentSublevelOfLevel);
            a = R8(0x11AB11 + x);
            x = savedX; // PLX
        }
        // CODE_12F8C6
        c = false;
        Adc(R8(Db(0x11AAFB) + x));
        W8(0x02, a);
        a = R8(Db(0x11AAF0) + x);
        W8(0x01, a);
        a = R8(Db(0x11AB06) + x);
        W8(0x03, a);
        y = R8(0x02F5);
    }

    // CODE_12F8DA: step Y one column right, wrapping to the next screen
    // (world 7's diagonal chain has its own exception). Preserves X.
    void CODE_12F8DA() {
        ++y;
        a = y & 0x0F;
        if (a != 0) return;
        a = y;
        c = true;
        Sbc(0x10);
        y = a;
        W8(0x0B, x);
        x = R8(0xE9);
        if (Cmp(x, 0x06) == 0) {
            a = R8(0x0246);
            bool check = false;
            if (Cmp(a, 0x01) == 0) {
                check = Cmp(y, 0xB0) == 0; // CODE_12F8FA
            } else if (Cmp(a, 0x02) == 0) {
                check = Cmp(y, 0xC0) == 0; // CODE_12F900
            }
            if (check) {
                // CODE_12F904
                a = R8(0x07);
                if (Cmp(a, 0x04) == 0) {
                    a = R8(0x0247);
                    if (a == 0) goto CODE_12F910;
                }
            }
        }
        // CODE_12F90F
        ++x;
    CODE_12F910:
        W8(0x0D, x);
        CODE_12F8B4();
        x = R8(0x0B);
    }

    // CODE_12F918: step Y one row down, wrapping to the next screen.
    // Leaves X = the next screen when it wraps.
    void CODE_12F918() {
        a = y;
        c = false;
        Adc(0x10);
        y = a;
        Cmp(a, 0xF0);
        if (!c) return;
        x = static_cast<uint8_t>(R8(0xE9) + 1);
        CODE_12F8B4();
        a = y & 0x0F;
        y = a;
    }

    // CODE_12F92C: a door's two destination bytes from the stream into
    // this screen's $051F pair (lines 20008-20025).
    void CODE_12F92C() {
        y = static_cast<uint8_t>(R8(0x04) + 1);
        a = LdaInd(0xD9);
        W8(0x07, a);
        ++y;
        a = LdaInd(0xD9);
        W8(0x08, a);
        W8(0x04, y);
        a = R8(0xE9);
        Asl();
        y = a;
        a = R8(0x07);
        W8(0x051F + y, a);
        ++y;
        a = R8(0x08);
        W8(0x051F + y, a);
    }

    // CODE_12F263: reset the layer and camera positions unless $0776
    // (lines 18906-18928).
    void CODE_12F263() {
        a = R8(0x0776);
        if (a != 0) return;
        for (uint32_t address : {Ram::Global_Layer1XPosLo, Ram::Global_Layer1YPosLo, Ram::Global_Layer2XPosLo,
                                 Ram::Global_Layer2YPosLo, Ram::Global_Layer3XPosLo, Ram::Global_Layer3YPosLo,
                                 uint32_t{0x0538}, uint32_t{0x026C}, uint32_t{0x0750}, uint32_t{0x00D5},
                                 uint32_t{0x02C1}, uint32_t{0x074F}, uint32_t{0x00E6}, Ram::Global_CameraYPosHi,
                                 Ram::Global_CameraYPosLo, Ram::Global_CameraXPosHi, Ram::Global_CameraXPosLo,
                                 uint32_t{0x00D8}}) {
            W8(address, 0x00);
        }
    }

    // =====================================================================
    // CODE_12FAD5: the current sublevel -- its header, its terrain again
    // if it is one of DATA_12FAC5's vases, the two fix-up passes, then the
    // load-time objects (lines 20193-20285).
    // =====================================================================
    void CODE_12FAD5() {
        CODE_12F263();
        x = R8(Ram::Level_CurrentLevel);
        a = R8(0x11D098 + x);
        c = false;
        Adc(R8(Ram::Level_CurrentSublevelOfLevel));
        x = a;
        a = R8(Db(0x11D0AD) + x);
        W8(0xD9, a);
        a = R8(Db(0x11D17F) + x);
        W8(0xDA, a);
        y = 0x00;
        a = LdaInd(0xD9);
        Asl();
        a = 0x00;
        Rol();
        W8(Ram::Level_IsHorizontalLevelFlag, a);
        y = 0x02;
        a = LdaInd(0xD9);
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(Ram::Level_ScreensInLvl, a);
        a = LdaInd(0xD9) & 0x03;
        W8(0x0544, a);
        a = LdaInd(0xD9);
        Lsr(); Lsr();
        a &= 0x03;
        W8(0x0545, a);
        x = 0x08;
        for (;;) { // CODE_12FB15
            a = R8(Ram::Level_CurrentLevel);
            --x;
            if (Neg(x)) goto CODE_12FB7B;
            if (Cmp(a, T(kDATA_12FAC5, x)) != 0) continue;
            a = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(a, T(kDATA_12FACD, x)) == 0) break;
        }
        y = 0x03;
        a = LdaInd(0xD9);
        Lsr();
        a &= 0x1C;
        W8(0x0560, a);
        y = static_cast<uint8_t>(y - 2);
        a = LdaInd(0xD9) & 0x1F;
        if (Cmp(a, 0x1F) == 0) goto CODE_12FB7B;
        W8(0x0543, a);
        W8(0xE9, 0x00);
        W8(0xE5, 0x00);
        W8(0xE6, 0x00);
        y = static_cast<uint8_t>(y + 3);
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a != 0) goto CODE_12FB78;
        x = R8(Ram::Level_CurrentLevel);
        a = R8(0x11D098 + x);
        c = false;
        Adc(R8(Ram::Level_CurrentSublevelOfLevel));
        x = a;
        a = R8(0x15A400 + x); // DATA_15A400
        if (a == 0) goto CODE_12FB78;
        if (Cmp(a, 0x01) == 0) {
            CODE_159400();
            goto CODE_12FB7B;
        }
        // CODE_12FB6A
        a = static_cast<uint8_t>(a - 2);
        W8(Ram::Level_CurrentVaseInteriorSublevel, a);
        CODE_12FF98();
        LoadVaseInteriorLevelData();
        goto CODE_12FB7B;
    CODE_12FB78:
        CODE_12F720();
    CODE_12FB7B:
        CODE_12FC45();
        CODE_12FCA5();
        W8(0xE9, 0x00);
        W8(0xE6, 0x00);
        W8(0xE5, 0x00);
        W8(0x04, 0x00);
        CODE_12FBA8();
    }

    // CODE_12FBA8: the sublevel's object stream again, placing only the
    // objects that belong in the buffer at load time -- DATA_12FB8D's IDs
    // and the $3x/$4x/$5x/$8x/$Ax families (lines 20293-20374).
    void CODE_12FBA8() {
        y = 0x03;
        W8(0x04, y);
        for (;;) {
            // CODE_12FBAC
            y = R8(0x04);
            for (;;) { // CODE_12FBAE
                ++y;
                a = LdaInd(0xD9);
                if (Cmp(a, 0xFF) == 0) return;
                // CODE_12FBB6
                a = LdaInd(0xD9) & 0x0F;
                W8(0xE5, a);
                a = LdaInd(0xD9) & 0xF0;
                if (Cmp(a, 0xF0) != 0) break;
                a = R8(0xE5);
                W8(0x0F, y);
                CODE_12F690();
                y = R8(0x0F);
            }
            // CODE_12FBCF
            CODE_12F67C();
            ++y;
            W8(0x04, y);
            x = 0x1A;
            a = LdaInd(0xD9);
            bool place = false;
            for (;;) { // CODE_12FBD9
                if (Cmp(a, T(kDATA_12FB8D, x)) == 0) {
                    place = true;
                    break;
                }
                --x;
                if (Neg(x)) break;
            }
            if (!place) {
                a &= 0xF0;
                place = Cmp(a, 0x50) == 0 || Cmp(a, 0x80) == 0 || Cmp(a, 0x30) == 0 ||
                        Cmp(a, 0x40) == 0 || Cmp(a, 0xA0) == 0;
                if (!place) continue; // BRA CODE_12FBAC
            }
            // CODE_12FBFA
            W8(0x04, y);
            CODE_12F8A7();
            a = LdaInd(0xD9);
            Lsr(); Lsr(); Lsr(); Lsr();
            W8(0x050F, a);
            Cmp(a, 0x03);
            if (c) {
                // CODE_12FC26
                a = LdaInd(0xD9) & 0x0F;
                W8(0x050E, a);
                a = R8(0x050F);
                c = true;
                Sbc(0x03);
                W8(0x050F, a);
                CODE_12E460();
                continue;
            }
            const uint8_t pushed = a; // PHA
            a = LdaInd(0xD9) & 0x0F;
            W8(0x050F, a);
            a = pushed; // PLA
            if (a == 0) {
                // CODE_12FC3C
                a = R8(0x050F);
                CODE_12E47F();
            } else if (Cmp(a, 0x01) == 0) {
                CODE_12E4A4();
            } else {
                CODE_12EBA8(); // CODE_12FC20
            }
        }
    }

    // CODE_12FC45: over the whole sublevel ($F0 x screens, counting down
    // with a 16-bit Y), a tile $64 with a 0 flag becomes empty. Leaves
    // $02C9 = the sublevel's last offset for CODE_12FCA5 (lines 20376-20418).
    void CODE_12FC45() {
        a = R8(0x0776);
        if (a != 0) return;
        x = 0x00;
        CODE_12F8B4();
        y = R8(Ram::Level_ScreensInLvl);
        // REP #$30
        uint16_t y16 = y;
        uint16_t a16 = 0x00F0;
        for (;;) { // CODE_12FC57
            --y16;
            if (y16 & 0x8000) break;
            const unsigned r = a16 + 0x00F0;
            c = r > 0xFFFF;
            a16 = static_cast<uint16_t>(r);
        }
        // CODE_12FC60
        --a16;
        W16(0x02C9, a16);
        y16 = a16;
        a = static_cast<uint8_t>(a16); // SEP #$20
        do { // CODE_12FC67
            a = R8(Long(0x01) + y16);
            if (Cmp(a, 0x64) == 0) {
                W8(0x0713, R8(0x01));
                a = R8(0x02);
                W8(0x0714, a);
                {
                    const unsigned r = R16(0x01) + 0x7000;
                    c = r > 0xFFFF;
                    W16(0x01, static_cast<uint16_t>(r));
                }
                a = R8(Long(0x01) + y16);
                if (a == 0) {
                    W8(0x01, R8(0x0713));
                    W8(0x02, R8(0x0714));
                    a = 0x40;
                    W8(Long(0x01) + y16, a);
                }
                // CODE_12FC95
                W8(0x01, R8(0x0713));
                a = R8(0x0714);
                W8(0x02, a);
            }
            // CODE_12FC9F
            --y16;
        } while (!(y16 & 0x8000));
        y = static_cast<uint8_t>(y16); // SEP #$10
    }

    // CODE_12FCA5: in DATA_11CF44/CF4B's sublevels, tile $56 becomes empty;
    // world 7's also get the two $B9 tiles at $7E5998 (lines 20420-20452).
    void CODE_12FCA5() {
        x = 0x06;
        a = R8(Ram::Level_CurrentLevel);
        for (;;) { // CODE_12FCAA
            if (Cmp(a, R8(0x11CF44 + x)) == 0) break;
            --x;
            if (Neg(x)) return; // CODE_12FCEE
        }
        // CODE_12FCB5
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        if (Cmp(a, R8(0x11CF4B + x)) != 0) return;
        x = 0x00;
        CODE_12F8B4();
        // REP #$10
        uint16_t y16 = R16(0x02C9);
        do { // CODE_12FCC8
            a = R8(Long(0x01) + y16);
            if (Cmp(a, 0x56) == 0) {
                a = 0x40;
                W8(Long(0x01) + y16, a);
            }
            // CODE_12FCD2
            --y16;
        } while (!(y16 & 0x8000));
        y = static_cast<uint8_t>(y16); // SEP #$10
        a = R8(Ram::Level_CurrentWorld);
        if (Cmp(a, 0x06) != 0) return;
        x = 0x59; // #$7E5998>>8
        W8(0x02, x);
        x = 0x98;
        W8(0x01, x);
        a = 0xB9;
        W8(Long(0x01), a); // STA [$01]
        y = 0x10;
        St01(a);
    }

    // =====================================================================
    // The ground cell's neighbours (lines 20620-20813), for CODE_12F81B
    // =====================================================================

    // CODE_12FDDF: the cell up and to the left, if it is empty or $A7,
    // gets its right edge closed (DATA_11B735 -> DATA_11B731).
    void CODE_12FDDF() {
        a = R8(0x0D);
        if (!Neg(a)) {
            if (Neg(Cmp(a, 0x10))) return; // CODE_12FE33
        }
        // CODE_12FDE7
        W16(0x02C9, R16(0x01));
        a = R8(0x0D) & 0x0F;
        if (a == 0) {
            const uint16_t p = R16(0x01);
            c = p >= 0x00E0;
            W16(0x01, static_cast<uint16_t>(p - 0x00E0));
        }
        // CODE_12FE02
        a = R8(0x0D);
        c = true;
        Sbc(0x11);
        y = a;
        a = Ld01();
        if (Cmp(a, 0xA7) == 0 || Cmp(a, 0x40) == 0) {
            // CODE_12FE12
            y = static_cast<uint8_t>(R8(0x0D) - 1);
            x = 0x03;
            a = Ld01();
            for (;;) { // CODE_12FE19
                if (Cmp(a, R8(0x11B735 + x)) == 0) {
                    // CODE_12FE24
                    a = R8(0x11B731 + x);
                    St01(a);
                    break;
                }
                --x;
                if (Neg(x)) break;
            }
        }
        // CODE_12FE2A
        W16(0x01, R16(0x02C9));
    }

    // CODE_12FE34: a ground cell on a horizontal level that is not on
    // the first column -- A in, A out (the tile, maybe edged).
    void CODE_12FE34() {
        W8(0x02C5, a);
        CODE_12FDDF();
        a = R8(0x0D);
        if (!Neg(a)) {
            if (Neg(Cmp(a, 0x10))) goto CODE_12FE80;
        }
        // CODE_12FE42
        a = R8(0x02C5);
        if (Cmp(a, 0xA7) != 0) {
            a = R8(0x0D);
            c = true;
            Sbc(0x10);
            y = a;
            x = 0x03;
            a = Ld01();
            for (;;) { // CODE_12FE53
                if (Cmp(a, R8(0x11B73D + x)) == 0) goto CODE_12FE80;
                --x;
                if (Neg(x)) break;
            }
            if (Cmp(a, R8(0x02C5)) == 0) goto CODE_12FE80;
        }
        // CODE_12FE61
        y = static_cast<uint8_t>(R8(0x0D) - 1);
        a = Ld01();
        if (Cmp(a, 0x40) != 0) goto CODE_12FE80;
        x = 0x03;
        a = R8(0x02C5);
        for (;;) { // CODE_12FE6F
            if (Cmp(a, R8(0x11B739 + x)) == 0) {
                // CODE_12FE7A
                a = R8(0x11B73D + x);
                return;
            }
            --x;
            if (Neg(x)) break;
        }
    CODE_12FE80:
        a = R8(0x02C5);
    }

    // CODE_12FE84: the same once $02C8 is set (the column has wrapped).
    void CODE_12FE84() {
        W8(0x02C5, a);
        W16(0x02C9, R16(0x01));
        a = R8(0x0D) & 0x0F;
        if (a == 0) {
            const uint16_t p = R16(0x01);
            c = p >= 0x00E0;
            W16(0x01, static_cast<uint16_t>(p - 0x00E0));
        }
        // CODE_12FEA2
        x = 0x03;
        y = static_cast<uint8_t>(R8(0x0D) - 1);
        a = Ld01();
        for (;;) { // CODE_12FEA9
            if (Cmp(a, R8(0x11B735 + x)) == 0) {
                // CODE_12FEB4
                a = R8(0x11B731 + x);
                St01(a);
                break;
            }
            --x;
            if (Neg(x)) break;
        }
        // CODE_12FEBA
        W16(0x01, R16(0x02C9));
        a = R8(0x02C5);
        if (Cmp(a, 0xA7) == 0) {
            a = 0x3A;
            return;
        }
        // CODE_12FECE
        a = R8(0x0D);
        c = true;
        Sbc(0x10);
        y = a;
        a = Ld01();
        if (Cmp(a, 0x40) == 0) {
            x = 0x03;
            a = R8(0x02C5);
            for (;;) { // CODE_12FEDF
                if (Cmp(a, R8(0x11B731 + x)) == 0) {
                    // CODE_12FEEA
                    a = R8(0x11B735 + x);
                    return;
                }
                --x;
                if (Neg(x)) break;
            }
        }
        // CODE_12FEF0
        a = R8(0x02C5);
    }

    // CODE_12FEF4: Y = 0 if tile A is exempt from edging in this sublevel
    // (DATA_11CF12/CF1A/CF22), else 1. A is preserved.
    void CODE_12FEF4() {
        W8(0x02C5, a);
        y = 0x00;
        x = 0x07;
        for (;;) { // CODE_12FEFB
            a = R8(0x02C5);
            if (Cmp(a, R8(0x11CF12 + x)) == 0) {
                a = R8(Ram::Level_CurrentLevel);
                if (Cmp(a, R8(0x11CF1A + x)) == 0) {
                    a = R8(Ram::Level_CurrentSublevelOfLevel);
                    if (Cmp(a, R8(0x11CF22 + x)) == 0) break; // CODE_12FF1A
                }
            }
            // CODE_12FF16
            --x;
            if (Neg(x)) {
                ++y;
                break;
            }
        }
        // CODE_12FF1A
        a = R8(0x02C5);
    }

    // CODE_12FF2F: 4-3's cold lake swaps three ground tiles
    // (DATA_11CF2A -> DATA_11CF2D). A in, A out.
    void CODE_12FF2F() {
        x = R8(Ram::Level_CurrentLevel);
        if (Cmp(x, Def::LevelID_4_3) != 0) return;
        x = R8(Ram::Level_CurrentSublevelOfLevel);
        if (Cmp(x, Def::SublevelID_4_3_ColdLake) != 0) return;
        x = 0x02;
        for (;;) { // CODE_12FF3F
            if (Cmp(a, R8(0x11CF2A + x)) == 0) {
                a = R8(0x11CF2D + x);
                return;
            }
            --x;
            if (Neg(x)) return;
        }
    }

    // CODE_12FF98: $C4-$C6 = the current sublevel's first screen.
    void CODE_12FF98() {
        x = R8(Ram::Level_CurrentSublevelOfLevel);
        a = R8(0x11AB11 + x);
        c = false;
        Adc(R8(Db(0x11AAFB)));
        W8(0xC5, a);
        a = R8(Db(0x11AAF0));
        W8(0xC4, a);
        a = R8(Db(0x11AB06));
        W8(0xC6, a);
    }

    // CODE_12FFC6: the castle levels' ground tile $B0 on a vertical level
    // becomes a wall edge ($3F left column, $76 right column) or $3E.
    // A in, A out.
    void CODE_12FFC6() {
        if (Cmp(a, 0xB0) != 0) return;
        x = R8(Ram::Level_CurrentLevel);
        if (Cmp(x, Def::LevelID_1_3) != 0 && Cmp(x, Def::LevelID_3_3) != 0 &&
            Cmp(x, Def::LevelID_4_3) != 0 && Cmp(x, Def::LevelID_6_3) != 0) {
            return;
        }
        // CODE_12FFDD
        x = R8(Ram::Level_IsHorizontalLevelFlag);
        if (x == 0) {
            a = R8(0x0D) & 0x0F;
            if (a == 0) {
                a = 0x3F;
                return;
            }
            // CODE_12FFEB
            if (Cmp(a, 0x0F) == 0) {
                a = 0x76;
                return;
            }
        }
        // CODE_12FFF3
        a = 0x3E;
    }

    // =====================================================================
    // Bank $15: cave terrain (CODE_159400, when DATA_15A400 says 1), built
    // from DATA_15A90E's 15-tile column templates that blend into each
    // other (lines 36392-36733)
    // =====================================================================

    // `[$C4]` += DATA_159512[x] (a 16-bit add of the zero-extended byte).
    void AddTemplateStep(uint8_t index) {
        a = T(kDATA_159512, index);
        const unsigned r = R16(0xC4) + a;
        c = r > 0xFFFF;
        W16(0xC4, static_cast<uint16_t>(r));
    }
    // [$C4] = DATA_15A90E's template for `set` (word pointer, bank $15).
    void LoadTemplatePointer(uint8_t set) {
        a = set;
        Asl();
        x = a;
        a = R8(0x15A90E + x);
        W8(0xC4, a);
        ++x;
        a = R8(0x15A90E + x);
        W8(0xC5, a);
    }

    void CODE_159400() {
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_5_3) == 0) {
            a = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(a, Def::SublevelID_5_3_TreeInterior) == 0) {
                CODE_159E65(); // JMP
                return;
            }
        }
        // CODE_159411
        W8(0x0542, 0x00);
        a = 0xFF;
        W8(0x0756, a);
        W8(0x09, 0x00);
    CODE_15941B:
        W8(0x0757, 0x00);
        a = LdaInd(0xD9);
        if (Cmp(a, 0xFF) == 0) {
            a = static_cast<uint8_t>(R8(Ram::Level_ScreensInLvl) + 2);
            W8(0x0542, a);
            W8(0x0E, 0x00);
            W8(0x02C8, 0x00);
            goto CODE_159479;
        }
        // CODE_159433
        a = LdaInd(0xD9) & 0xF0;
        if (a == 0) goto CODE_15945D;
        if (Cmp(a, 0xF0) != 0) {
            // CODE_159461
            c = false;
            Adc(R8(0x09));
            if (c) {
                Adc(0x0F);
            } else {
                // CODE_15946A
                if (Cmp(a, 0xF0) != 0) goto CODE_159473;
                a = 0x00;
            }
            // CODE_159470
            Inc(0x0542);
        CODE_159473:
            W8(0x09, a);
            y = static_cast<uint8_t>(y + 2);
            goto CODE_15941B;
        }
        W8(0x02C8, 0x00);
        a = LdaInd(0xD9) & 0x0F;
        W8(0x0F, y);
        CODE_12F6A3();
        y = R8(0x0F);
        a = LdaInd(0xD9) & 0x0F;
        Cmp(a, 0x02);
        if (!c) goto CODE_159479;
        if (Cmp(a, 0x06) == 0) goto CODE_15945D;
        if (Cmp(a, 0x05) != 0) goto CODE_15945E;
        ++y;
    CODE_15945D:
        ++y;
    CODE_15945E:
        ++y;
        goto CODE_15941B;

    CODE_159479:
        a = static_cast<uint8_t>(R8(0xE5) + 1);
        Cmp(a, R8(0x0E));
        if (c) {
            a = LdaInd(0xD9);
            if (Cmp(a, 0xFF) != 0) CODE_159691();
        }
        for (;;) {
            // CODE_159489
            CODE_1594EC();
            CODE_159995();
            a = R8(0x0764);
            if (a != 0) {
                CODE_12F7D2();
            } else {
                // CODE_15949A
                a = R8(Ram::Level_IsHorizontalLevelFlag);
                if (a != 0) CODE_159517();
                else CODE_1599F1(); // CODE_1594A3
            }
            // CODE_1594A6
            W8(0x0757, 0x00);
            a = R8(Ram::Level_IsHorizontalLevelFlag);
            if (a != 0) {
                a = Inc(0xE5);
                if (Cmp(a, 0x10) == 0) {
                    Inc(0xE9);
                    W8(0xE5, 0x00);
                }
            } else {
                // CODE_1594BB
                a = 0x10;
                CODE_15967D();
            }
            // CODE_1594C0
            a = R8(0xE9);
            if (Cmp(a, R8(0x0542)) != 0) continue; // BNE CODE_159489
            a = R8(Ram::Level_IsHorizontalLevelFlag);
            if (a != 0) {
                a = R8(0xE5);
                Cmp(a, R8(0x0E));
                if (!c) goto CODE_159479;
            } else {
                // CODE_1594D3
                a = R8(0xE6);
                Cmp(a, R8(0x0E));
                if (!c) goto CODE_159479;
            }
            break;
        }
        // CODE_1594D9
        a = LdaInd(0xD9);
        if (Cmp(a, 0xFF) == 0) return; // CODE_1594EB: RTL
        ++y;
        a = LdaInd(0xD9) & 0x1F;
        W8(0x0543, a);
        ++y;
        goto CODE_15941B;
    }

    // CODE_1594EC / CODE_1594F1: CODE_12F8B4 without the vase test, and
    // $E7 = $E6 + $E5. Preserves Y.
    void CODE_1594EC() {
        W8(0x0713, y);
        x = R8(0xE9);
        CODE_1594F1();
    }
    void CODE_1594F1() {
        y = R8(Ram::Level_CurrentSublevelOfLevel);
        a = R8(Db(0x11AB11) + y);
        c = false;
        Adc(R8(Db(0x11AAFB) + x));
        W8(0x02, a);
        a = R8(Db(0x11AAF0) + x);
        W8(0x01, a);
        a = R8(Db(0x11AB06) + x);
        W8(0x03, a);
        a = R8(0xE6);
        c = false;
        Adc(R8(0xE5));
        W8(0xE7, a);
        y = R8(0x0713);
    }

    // CODE_159517: one cave column on a horizontal level (lines 36499-36563).
    void CODE_159517() {
        W8(0x04, y);
        Inc(0x0756);
        LoadTemplatePointer(R8(0x0543));
        a = 0x15; // DATA_15A94A>>16
        W8(0xC6, a);
        a = R8(0x02C8);
        if (a == 0) {
            a = R8(0x075A);
            if (a != 0) {
                W8(0x075A, 0x00);
                goto CODE_159577;
            }
            // CODE_159541
            a = R8(0x0757);
            if (Cmp(a, 0x01) == 0) Inc(0x075A);
            goto CODE_159561;
        }
        // CODE_15954D
        a = R8(0x0757);
        if (a == 0) goto CODE_159561;
        if (Cmp(a, 0xFF) == 0) goto CODE_159561;
        if (Cmp(a, 0x01) != 0) {
            x = 0x04;
            goto CODE_159567;
        }
        // CODE_15955E
        Inc(0x075A);
    CODE_159561:
        a = R8(0x0756) & 0x03;
        x = a;
    CODE_159567:
        AddTemplateStep(x);
    CODE_159577:
        y = R8(0xE7);
        CODE_15958C();
        y = R8(0xE7);
        CODE_1597B7();
        a = R8(0x02C8);
        if (a == 0) Inc(0x02C8);
        // CODE_159589
        y = R8(0x04);
    }

    // CODE_15958C: copy the template's 15 tiles down the column, switching
    // to the plain template ($0543) partway when $0715 says so
    // (lines 36565-36649).
    void CODE_15958C() {
        W8(0x0713, 0x00);
        a = R8(0xC4);
        W8(0x0716, a);
        a = R8(0xC5);
        W8(0x0717, a);
        a = R8(0x0757) & 0xF0;
        if (a != 0) {
            // CODE_1595AF
            a = R8(0x075B) & 0x0F;
            if (a != 0) goto CODE_1595A7;
            a = 0x0E;
            c = true;
            Sbc(R8(0x0758));
            goto CODE_1595BC;
        }
        a = R8(0x075B) & 0x0F;
        if (a == 0) goto CODE_1595C2;
    CODE_1595A7:
        a = 0x0E;
        c = true;
        Sbc(R8(0x075C));
    CODE_1595BC:
        W8(0x0715, a);
        W8(0x0757, 0x00);
    CODE_1595C2:
        for (;;) {
            a = R8(0x0715);
            if (a != 0 && Neg(Cmp(a, R8(0x0713)))) { // BEQ / BPL skip
                // switch templates for the rest of this column
                a = R8(0xC4);
                W8(0x0716, a);
                a = R8(0xC5);
                W8(0x0717, a);
                LoadTemplatePointer(R8(0x0543));
                a = R8(0x0756) & 0x03;
                x = a;
                AddTemplateStep(x);
            }
            // CODE_1595FE
            W8(0x0714, y);
            y = R8(0x0713);
            a = LdaLong(0xC4);
            y = R8(0x0714);
            St01(a);
            if (Cmp(a, 0x40) != 0) {
                // REP #$30 / TYA / AND #$00FF / CLC / ADC #$7000 / TAY / SEP #$20
                const uint16_t y16 = static_cast<uint16_t>(y + 0x7000);
                c = false;
                a = 0x01;
                W8(Long(0x01) + y16, a);
                // SEP #$10
                y = R8(0x0714);
            }
            // CODE_159625
            a = R8(0x0716);
            W8(0xC4, a);
            a = R8(0x0717);
            W8(0xC5, a);
            a = y;
            c = false;
            Adc(0x10);
            y = a;
            a = Inc(0x0713);
            if (Cmp(a, 0x0F) == 0) break;
        }
        // CODE_159641
        a = R8(0x0757);
        W8(0x075B, a);
        a = R8(0x0758);
        W8(0x075C, a);
        W8(0x0715, 0x00);
    }

    // CODE_159651: step Y one column right, wrapping to the next screen.
    void CODE_159651() {
        ++y;
        a = y & 0x0F;
        if (a != 0) return;
        a = y;
        c = true;
        Sbc(0x10);
        y = a;
        W8(0x0B, x);
        x = static_cast<uint8_t>(R8(0xE9) + 1);
        W8(0x0D, x);
        CODE_1594F1();
        x = R8(0x0B);
    }

    // CODE_159669: step Y one row down, wrapping to the next screen.
    void CODE_159669() {
        a = y;
        c = false;
        Adc(0x10);
        y = a;
        Cmp(a, 0xF0);
        if (!c) return;
        x = static_cast<uint8_t>(R8(0xE9) + 1);
        CODE_1594F1();
        a = y & 0x0F;
        y = a;
    }

    // CODE_15967D: bank $15's copy of CODE_12F67C.
    void CODE_15967D() {
        c = false;
        Adc(R8(0xE6));
        if (c) {
            Adc(0x0F);
        } else {
            if (Cmp(a, 0xF0) != 0) {
                W8(0xE6, a);
                return;
            }
            a = 0x00;
        }
        Inc(0xE9);
        W8(0xE6, a);
    }

    // CountTemplateRuns: CODE_1596BE / CODE_15970E -- walk the 15-tile
    // template at [$C4], counting solid tiles into $base+[$071A] where
    // $071A counts the empty runs seen so far.
    void CountTemplateRuns(uint32_t base) {
        y = 0x00;
        do {
            a = LdaLong(0xC4);
            if (Cmp(a, 0x40) != 0) {
                x = R8(0x071A);
                Inc(base + x);
            } else if (Cmp(y, 0x00) == 0) {
                Inc(0x071A); // CODE_1596D8 / CODE_159728
            } else {
                --y;
                a = LdaLong(0xC4);
                if (Cmp(a, 0x40) == 0) {
                    ++y; // CODE_1596DD / CODE_15972D
                } else {
                    ++y;
                    Inc(0x071A);
                }
            }
            // CODE_1596DE / CODE_15972E
            ++y;
        } while (Cmp(y, 0x0F) != 0);
    }

    // CODE_159691: compare the next ground set's template with the
    // current one, and record how the next column must blend
    // ($0757/$0758 top, $075D/$075E/$0763 bottom) (lines 36751-36921).
    void CODE_159691() {
        W8(0x0712, y);
        ++y;
        a = LdaInd(0xD9);
        if (Cmp(a, 0xFF) == 0) goto CODE_1597AD;
        // CODE_15969E
        LoadTemplatePointer(a & 0x1F);
        a = 0x15;
        W8(0xC6, a);
        W8(0x0716, 0x00);
        W8(0x0717, 0x00);
        W8(0x071A, 0x00);
        CountTemplateRuns(0x0716);
        a = R8(0x0716);
        if (Cmp(a, 0x0F) == 0) W8(0x0717, a);
        // CODE_1596ED
        LoadTemplatePointer(R8(0x0543));
        a = 0x15;
        W8(0xC6, a);
        W8(0x0718, 0x00);
        W8(0x0719, 0x00);
        W8(0x071A, 0x00);
        CountTemplateRuns(0x0718);
        a = R8(0x0718);
        if (Cmp(a, 0x0F) == 0) W8(0x0719, a);
        // CODE_15973D
        a = R8(0x0719);
        {
            const uint8_t d = Cmp(a, R8(0x0717));
            if (d == 0) {
                // CODE_159754
                W8(0x0757, 0xFF);
                W8(0x0758, R8(0x0717));
            } else if (Neg(d)) {
                // CODE_159761
                W8(0x0757, 0x01);
                W8(0x0758, R8(0x0719));
            } else {
                W8(0x0757, 0x10);
                W8(0x0758, R8(0x0717));
            }
        }
        // CODE_15976C
        a = R8(0x0718);
        {
            const uint8_t d = Cmp(a, R8(0x0716));
            if (d == 0) {
                // CODE_159788
                a = R8(0x0718);
                if (a != 0) {
                    W8(0x075E, a);
                    W8(0x075D, 0xFF);
                }
            } else if (Neg(d)) {
                // CODE_159797
                a = R8(0x0718);
                if (a != 0) {
                    W8(0x075D, 0x11);
                    W8(0x075E, R8(0x0718));
                    W8(0x0763, R8(0x0716));
                }
            } else {
                a = R8(0x0716);
                if (a != 0) {
                    W8(0x075D, 0x10);
                    W8(0x075E, R8(0x0716));
                }
            }
        }
    CODE_1597AD:
        y = R8(0x0712);
    }

    // CODE_1597B7: blend the cave column's run edges into the previous
    // column's (lines 36931-37041).
    void CODE_1597B7() {
        W8(0x0713, 0x00);
        a = R8(0x075D) & 0xF0;
        if (a != 0) {
            // CODE_1597CB
            a = R8(0x075E);
            W8(0x0715, a);
            W8(0x0761, 0x00);
            goto CODE_1597E3;
        }
        a = R8(0x075F) & 0x0F;
        if (a == 0) goto CODE_159882;
        // CODE_1597D6
        a = R8(0x0760);
        W8(0x0715, a);
        a = 0x01;
        W8(0x0761, a);
        goto CODE_15981C;

    CODE_1597E3:
        a = y & 0x10;
        if (a == 0) {
            a = Ld01();
            if (Cmp(a, 0x07) == 0) {
                a = R8(0x0756) & 0x01;
                goto CODE_159855;
            }
            // CODE_1597F5
            if (Cmp(a, 0x13) != 0) goto CODE_159863;
            a = (R8(0x0756) & 0x01) ^ 0x01;
            goto CODE_159855;
        }
        // CODE_159802
        a = Ld01();
        if (Cmp(a, 0x07) == 0) {
            a = (R8(0x0756) & 0x01) ^ 0x01;
            goto CODE_15985C;
        }
        // CODE_159811
        if (Cmp(a, 0x13) != 0) goto CODE_159863;
        a = R8(0x0756) & 0x01;
        goto CODE_15985C;

    CODE_15981C:
        a = y & 0x10;
        if (a == 0) {
            a = Ld01();
            if (Cmp(a, 0x04) == 0) {
                a = R8(0x0756) & 0x01;
                goto CODE_159855;
            }
            // CODE_15982E
            if (Cmp(a, 0x10) != 0) goto CODE_159863;
            a = (R8(0x0756) & 0x01) ^ 0x01;
            goto CODE_159855;
        }
        // CODE_15983B
        a = Ld01();
        if (Cmp(a, 0x04) == 0) {
            a = (R8(0x0756) & 0x01) ^ 0x01;
            goto CODE_15985C;
        }
        // CODE_15984A
        if (Cmp(a, 0x10) != 0) goto CODE_159863;
        a = R8(0x0756) & 0x01;
        goto CODE_15985C;

    CODE_159855:
        x = a;
        a = T(kDATA_1597B1, x);
        goto CODE_159861;
    CODE_15985C:
        x = a;
        a = T(kDATA_1597B3, x);
    CODE_159861:
        St01(a);
    CODE_159863:
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a == 0) {
            ++y;
        } else {
            // CODE_15986A
            a = y;
            c = false;
            Adc(0x10);
            y = a;
        }
        // CODE_15986F
        a = Inc(0x0713);
        if (!Neg(Cmp(a, R8(0x0715)))) goto CODE_159882;
        a = R8(0x0761);
        if (a != 0) goto CODE_15981C;
        goto CODE_1597E3;

    CODE_159882:
        a = R8(0x075D);
        W8(0x075F, a);
        a = R8(0x075E);
        W8(0x0760, a);
        W8(0x075D, 0x00);
        W8(0x0715, 0x00);
    }

    // CODE_159895: a flagged tile at Y becomes its right-edge form
    // (lines 37043-37086). Preserves Y.
    void CODE_159895() {
        W8(0x0712, y);
        CODE_159929();
        a = R8(0x0713);
        if (a == 0) return; // CODE_1598DE
        a = Ld01();
        if (Cmp(a, 0x01) == 0 || Cmp(a, 0x02) == 0) {
            a = 0x03; // CODE_1598C4
        } else if (Cmp(a, 0x05) == 0 || Cmp(a, 0x06) == 0 || Cmp(a, 0x11) == 0 || Cmp(a, 0x12) == 0) {
            // CODE_1598C8
            a = R8(0x0712) & 0x10;
            a = a != 0 ? 0x13 : 0x07; // CODE_1598D3
        } else if (Cmp(a, 0x15) == 0 || Cmp(a, 0x16) == 0) {
            a = 0x17; // CODE_1598D7
        } else {
            return;
        }
        // CODE_1598D9
        y = R8(0x0712);
        St01(a);
    }

    // CODE_1598DF: the same, left-edge forms (lines 37090-37133).
    void CODE_1598DF() {
        W8(0x0712, y);
        CODE_159929();
        a = R8(0x0713);
        if (a == 0) return; // CODE_159928
        a = Ld01();
        if (Cmp(a, 0x01) == 0 || Cmp(a, 0x02) == 0) {
            a = 0x00; // CODE_15990E
        } else if (Cmp(a, 0x05) == 0 || Cmp(a, 0x06) == 0 || Cmp(a, 0x11) == 0 || Cmp(a, 0x12) == 0) {
            // CODE_159912
            a = R8(0x0712) & 0x10;
            a = a != 0 ? 0x10 : 0x04; // CODE_15991D
        } else if (Cmp(a, 0x15) == 0 || Cmp(a, 0x16) == 0) {
            a = 0x14; // CODE_159921
        } else {
            return;
        }
        // CODE_159923
        y = R8(0x0712);
        St01(a);
    }

    // CODE_159929: $0713 = the flag layer's byte at Y (a 16-bit Y + $7000
    // for the read; SEP #$10 leaves Y's low byte, which is unchanged).
    void CODE_159929() {
        const uint16_t y16 = static_cast<uint16_t>(y + 0x7000);
        c = false;
        a = R8(Long(0x01) + y16);
        W8(0x0713, a);
    }

    // CODE_159995: $0764 = 1 if DATA_15B3A8's list for this level pairs
    // this sublevel with ground set $0543 (it then uses the ordinary
    // terrain, CODE_12F7D2). Preserves [$01] and Y (lines 37228-37267).
    void CODE_159995() {
        W8(0x0712, y);
        W8(0x0713, R8(0x01));
        W8(0x0714, R8(0x02));
        a = R8(0x03);
        W8(0x0715, a);
        W8(0x0764, 0x00);
        a = R8(Ram::Level_CurrentLevel);
        Asl();
        x = a;
        a = R8(0x15B3A8 + x);
        W8(0x01, a);
        ++x;
        a = R8(0x15B3A8 + x);
        W8(0x02, a);
        a = 0x15; // DATA_15B3D0>>16
        W8(0x03, a);
        y = 0x00;
        for (;;) { // CODE_1599C2
            a = Ld01();
            if (Cmp(a, 0xFF) == 0) break;
            if (Cmp(a, R8(Ram::Level_CurrentSublevelOfLevel)) != 0) {
                ++y; // CODE_1599DA
            } else {
                ++y;
                a = Ld01();
                if (Cmp(a, R8(0x0543)) == 0) {
                    Inc(0x0764);
                    break;
                }
            }
            // CODE_1599DB
            ++y;
        }
        // CODE_1599DE
        y = R8(0x0712);
        W8(0x01, R8(0x0713));
        W8(0x02, R8(0x0714));
        a = R8(0x0715);
        W8(0x03, a);
    }

    // CODE_1599F1: one cave row on a vertical level, from DATA_15B106's
    // 16-tile templates (two alternating halves) (lines 37269-37305).
    void CODE_1599F1() {
        W8(0x04, y);
        Inc(0x0756);
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_5_2) == 0) {
            a = R8(Ram::Level_CurrentSublevelOfLevel);
            if (Cmp(a, Def::SublevelID_5_2_POWBlockShaft) == 0) {
                a = R8(0xE9);
                if (Cmp(a, 0x01) == 0) {
                    a = 0x1F;
                    goto CODE_159A1B;
                }
                // CODE_159A0E
                a = R8(0xE9);
                if (Cmp(a, 0x02) == 0) {
                    a = 0x20;
                    goto CODE_159A1B;
                }
            }
        }
        // CODE_159A18
        a = R8(0x0543);
    CODE_159A1B:
        Asl();
        x = a;
        a = R8(0x15B106 + x);
        W8(0xC4, a);
        ++x;
        a = R8(0x15B106 + x);
        W8(0xC5, a);
        a = 0x15; // DATA_15B148>>16
        W8(0xC6, a);
        a = R8(0x0756) & 0x01;
        Asl(); Asl(); Asl(); Asl();
        {
            const unsigned r = R16(0xC4) + a; // REP #$20 / AND #$00FF / CLC / ADC $C4
            c = r > 0xFFFF;
            W16(0xC4, static_cast<uint16_t>(r));
        }
        y = R8(0xE7);
        CODE_159A4B();
        y = R8(0x04);
    }

    // CODE_159A4B: the row's 16 cells, with 3-1's waterfall-cliff tiles
    // and the per-set flag exceptions (lines 37307-37421; USA arms).
    void CODE_159A4B() {
        W8(0x0713, 0x00);
        for (;;) {
            // CODE_159A4E
            W8(0x0714, y);
            y = R8(0x0713);
            a = LdaLong(0xC4);
            if (Cmp(a, 0x9D) == 0) {
                x = R8(Ram::Level_CurrentLevel);
                if (Cmp(x, Def::LevelID_3_1) == 0) {
                    x = R8(Ram::Level_CurrentSublevelOfLevel);
                    if (Cmp(x, Def::SublevelID_3_1_WaterfallCliff) == 0) a = 0x05;
                }
            }
            // CODE_159A6A
            y = R8(0x0714);
            St01(a);
            if (Cmp(a, 0x40) == 0) goto CODE_159AF8;
            // CODE_159A76
            if (Cmp(a, 0x9D) == 0) goto CODE_159AF8;
            if (Cmp(a, 0x05) != 0) goto CODE_159AB4;
            a = R8(0x0543);
            if (Cmp(a, 0x0C) == 0) goto CODE_159AF8;
            if (Cmp(a, 0x0A) == 0) {
                a = y & 0x0F;
                if (Cmp(a, 0x0F) != 0) goto CODE_159AF8;
                goto CODE_159AB4;
            }
            // CODE_159A92
            if (Cmp(a, 0x11) == 0) {
                a = y & 0x0F;
                if (Neg(Cmp(a, 0x06))) goto CODE_159AE5;
                if (Cmp(a, 0x0F) == 0) goto CODE_159AE5;
                goto CODE_159AF8;
            }
            // CODE_159AA3
            if (Cmp(a, 0x0B) != 0) goto CODE_159AE5;
            a = y & 0x0F;
            if (Cmp(a, 0x07) == 0) goto CODE_159AE5;
            if (Cmp(a, 0x0F) == 0) goto CODE_159AE5;
            goto CODE_159AF8;
        CODE_159AB4:
            if (Cmp(a, 0x06) != 0) goto CODE_159AE5;
            a = R8(Ram::Level_CurrentLevel);
            if (Cmp(a, Def::LevelID_3_1) != 0) goto CODE_159AE5;
            a = R8(0xE9);
            if (Cmp(a, 0x09) != 0) {
                if (!c) goto CODE_159AE5; // BCC
                goto CODE_159AF8;         // BNE
            }
            a = y & 0xF0;
            if (Cmp(a, 0xC0) == 0) {
                a = 0x05;
                St01(a);
                goto CODE_159AF8;
            }
            // CODE_159AD4
            Cmp(y, 0xD0);
            if (!c) goto CODE_159AE5;
            a = y & 0x0F;
            if (a == 0) goto CODE_159AE5;
            Cmp(a, 0x06);
            if (!c) goto CODE_159AF8;
            Cmp(a, 0x0A);
            if (c) goto CODE_159AF8;
        CODE_159AE5:
            a = R8(0x02);
            W8(0x0715, a);
            c = false;
            Adc(0x70);
            W8(0x02, a);
            a = 0x01;
            St01(a);
            a = R8(0x0715);
            W8(0x02, a);
        CODE_159AF8:
            ++y;
            a = y & 0x0F;
            W8(0x0713, a);
            if (a == 0) return; // CODE_159B04
        }
    }

    // =====================================================================
    // Vase interiors (lines 37464-37653): SMB2U_LoadVaseInteriorLevelData
    // stamps the vase's block list (SMB2U_VaseInteriorLevelDataPtrs) of
    // rectangles (SMB2U_VaseInteriorObjectPtrs) into the buffer at [$C4].
    // =====================================================================

    // SMB2U_LoadVaseInteriorLevelData_Main ($159B05). Preserves $05/$06.
    void LoadVaseInteriorLevelData() {
        W8(0x0717, R8(0x05));
        a = R8(0x06);
        W8(0x0718, a);
        y = 0x00;
        for (;;) { // CODE_159B11
            a = R8(Ram::Level_CurrentVaseInteriorSublevel);
            Asl();
            x = a;
            a = R8(0x15C440 + x); // SMB2U_VaseInteriorLevelDataPtrs
            W8(0x05, a);
            ++x;
            a = R8(0x15C440 + x);
            W8(0x06, a);
            a = 0x15; // DATA_15C44C>>16
            W8(0x07, a);
            a = LdaLong(0x05);
            if (Cmp(a, 0xFF) == 0) break;
            W8(0x076D, a);
            const uint8_t savedY = y; // PHY
            CODE_159B43();
            y = savedY; // PLY
            ++y;
        }
        // CODE_159B38
        W8(0x05, R8(0x0717));
        a = R8(0x0718);
        W8(0x06, a);
    }

    // CODE_159B43: one rectangle, A = its index: position, width-1 ($0D),
    // height-1 ($0F), then the tiles.
    void CODE_159B43() {
        Asl();
        x = a;
        a = R8(0x15C140 + x); // SMB2U_VaseInteriorObjectPtrs
        W8(0x05, a);
        ++x;
        a = R8(0x15C140 + x);
        W8(0x06, a);
        a = 0x15; // DATA_15C152>>16
        W8(0x07, a);
        y = 0x00;
        a = LdaLong(0x05);
        W8(0xE7, a);
        ++y;
        a = LdaLong(0x05) & 0xF0;
        Lsr(); Lsr(); Lsr(); Lsr();
        W8(0x0E, a);
        W8(0x0D, a);
        a = LdaLong(0x05) & 0x0F;
        W8(0x0F, a);
        CODE_159B76();
        W8(0x02E4, 0x00);
    }

    // CODE_159B76: the rectangle's tiles, column by column down, flagged
    // (+$2C) unless empty/$AB/$9D/$9C; a $5B already there is kept.
    void CODE_159B76() {
        a = 0x02;
        W8(0x02E3, a);
        a = R8(0xE7);
        W8(0x02E2, a);
        W8(0x0C, a);
        for (;;) {
            // CODE_159B82
            W8(0x076C, 0x00);
            y = R8(0x02E2);
            a = LdaLong(0xC4);
            if (Cmp(a, 0x5B) != 0) {
                y = R8(0x02E3);
                a = LdaLong(0x05);
                if (Cmp(a, 0x40) != 0 && Cmp(a, 0xAB) != 0 && Cmp(a, 0x9D) != 0 && Cmp(a, 0x9C) != 0) {
                    c = false;
                    Adc(0x2C);
                    Inc(0x076C);
                }
                // CODE_159BA9
                y = R8(0x02E2);
                StaLong(0xC4, a);
                x = R8(0x076C);
                if (x != 0) {
                    a = R8(0xC5);
                    W8(0x0714, a);
                    c = false;
                    Adc(0x70);
                    W8(0xC5, a);
                    a = 0x01;
                    StaLong(0xC4, a);
                    a = R8(0x0714);
                    W8(0xC5, a);
                }
            }
            // CODE_159BC6
            Inc(0x02E3);
            y = R8(0x02E2);
            CODE_159BEF();
            W8(0x02E2, y);
            Dec(0x0E);
            a = R8(0x0E);
            if (!Neg(a)) continue;
            Dec(0x0F);
            a = R8(0x0F);
            if (Neg(a)) return; // CODE_159BEE
            y = R8(0x0C);
            CODE_159C04();
            W8(0x0C, y);
            W8(0x02E2, y);
            a = R8(0x0D);
            W8(0x0E, a);
        }
    }

    // CODE_159BEF: one row down, wrapping to the next screen.
    void CODE_159BEF() {
        a = y;
        c = false;
        Adc(0x10);
        y = a;
        Cmp(a, 0xF0);
        if (!c) return;
        Inc(0xE9);
        x = R8(0xE9);
        CODE_159C2D();
        a = y & 0x0F;
        y = a;
    }

    // CODE_159C04: back to the rectangle's top, one column right.
    void CODE_159C04() {
        ++y;
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (a != 0) {
            x = 0x0A;
        } else {
            // CODE_159C0E
            a = R8(0x076D);
            if (Cmp(a, 0x07) == 0 || Cmp(a, 0x08) == 0) {
                x = 0x01; // CODE_159C27
            } else {
                Dec(0xE9);
                x = R8(0xE9);
                if (Cmp(x, 0xFF) == 0) {
                    x = 0x00;
                    W8(0xE9, x);
                }
            }
        }
        // CODE_159C29
        CODE_159C2D();
    }

    // CODE_159C2D: [$C4] = screen X (sublevel 0's in a vase). Preserves Y.
    void CODE_159C2D() {
        const uint8_t savedY = y; // PHY
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        y = a != 0 ? 0x00 : R8(Ram::Level_CurrentSublevelOfLevel);
        // CODE_159C3A
        a = R8(Db(0x11AB11) + y);
        c = false;
        Adc(R8(Db(0x11AAFB) + x));
        W8(0xC5, a);
        a = R8(Db(0x11AAF0) + x);
        W8(0xC4, a);
        a = R8(Db(0x11AB06) + x);
        W8(0xC6, a);
        y = savedY; // PLY
    }

    // CODE_159C53: 2-3's two fixed rows of 14 at $7E6D11 / $7E6DC1
    // (lines 37655-37692).
    void CODE_159C53() {
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_2_3) != 0) return;
        W8(0x00, 0x11);
        W8(0x03, 0xC1);
        a = 0x6D;
        W8(0x01, a);
        W8(0x04, a);
        a = 0x7E;
        W8(0x02, a);
        W8(0x05, a);
        y = 0x00;
        do { // CODE_159C70
            a = y & 0x01;
            x = a;
            a = T(kDATA_159C4F, x);
            StaLong(0x00, a);
            a = T(kDATA_159C51, x);
            StaLong(0x03, a);
            ++y;
        } while (Cmp(y, 0x0E) != 0);
    }

    // CODE_159C8C: Wart's room -- the conveyor/pipe tiles $AA/$DD/$2D
    // become DATA_159C86's six-tile cycle, offset per row (lines 37699-37770).
    void CODE_159C8C() {
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_7_2) != 0) return;
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        if (Cmp(a, Def::SublevelID_7_2_WartsRoom) != 0) return;
        W8(0x0712, 0x00);
        W8(0x0713, 0x00);
        W8(0x0714, 0x00);
        do { // CODE_159CA3
            x = 0x00;
            CODE_159C2D();
            {
                // REP #$20 / LDA $0712 / AND #$00FF / ASL x4 / CLC / ADC $C4
                const uint16_t step = static_cast<uint16_t>((R8(0x0712) & 0xFF) << 4);
                const unsigned r = R16(0xC4) + step;
                c = r > 0xFFFF;
                W16(0xC4, static_cast<uint16_t>(r));
            }
            a = R8(Ram::Level_ScreensInLvl);
            W8(0x0715, a);
            a = R8(0x0713);
            W8(0x0714, a);
            do { // CODE_159CC7
                y = 0x00;
                do { // CODE_159CC9
                    a = LdaLong(0xC4);
                    if (Cmp(a, 0xAA) == 0 || Cmp(a, 0xDD) == 0 || Cmp(a, 0x2D) == 0) {
                        // CODE_159CD7
                        x = R8(0x0714);
                        a = T(kDATA_159C86, x);
                        StaLong(0xC4, a);
                    }
                    // CODE_159CE0
                    a = Inc(0x0714);
                    if (Cmp(a, 0x06) == 0) W8(0x0714, 0x00);
                    // CODE_159CED
                    ++y;
                } while (Cmp(y, 0x10) != 0);
                {
                    const unsigned r = R16(0xC4) + 0x00F0;
                    c = r > 0xFFFF;
                    W16(0xC4, static_cast<uint16_t>(r));
                }
            } while (!Neg(Dec(0x0715)));
            a = Inc(0x0713);
            if (Cmp(a, 0x06) == 0) W8(0x0713, 0x00);
            // CODE_159D10
            a = Inc(0x0712);
        } while (Cmp(a, 0x0F) != 0);
    }

    // CODE_159D4B: world 5's log platform, a flagged ledge tile under it
    // gets its "covered" form (DATA_159D1B -> DATA_159D33, +$5C).
    // Preserves X and Y (lines 37796-37843).
    void CODE_159D4B() {
        W8(0x0712, y);
        W8(0x0715, x);
        a = R8(0x050F);
        if (Cmp(a, 0x0A) != 0) goto CODE_159DBC;
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        if (Cmp(a, 0x02) == 0) {
            a = y & 0xF0;
            if (Cmp(a, 0x90) == 0) goto CODE_159DBC;
        }
        // CODE_159D66
        a = y;
        c = false;
        Adc(0x10);
        y = a;
        a = Ld01();
        if (Cmp(a, 0x40) == 0) goto CODE_159DBC;
        W8(0x0716, a);
        W8(0x0713, R8(0x01));
        W8(0x0714, R8(0x02));
        {
            const unsigned r = R16(0x01) + 0x7000;
            c = r > 0xFFFF;
            W16(0x01, static_cast<uint16_t>(r));
        }
        a = Ld01();
        if (a != 0) {
            W8(0x01, R8(0x0713));
            W8(0x02, R8(0x0714));
            a = R8(0x0716);
            c = true;
            Sbc(0x5C);
            x = 0x17;
            for (;;) { // CODE_159DA0
                if (Cmp(a, T(kDATA_159D1B, x)) == 0) break;
                --x;
                if (Neg(x)) break;
            }
            // CODE_159DA9
            a = T(kDATA_159D33, x);
            c = false;
            Adc(0x5C);
            St01(a);
        }
        // CODE_159DB2
        W8(0x01, R8(0x0713));
        a = R8(0x0714);
        W8(0x02, a);
    CODE_159DBC:
        y = R8(0x0712);
        x = R8(0x0715);
    }

    // CODE_159DCA: world 4's waterfall ground (lines 37855-37922).
    void CODE_159DCA() {
        W8(0x0714, 0x00);
        W8(0x0716, 0x00);
        for (;;) { // CODE_159DD0
            x = R8(0xE9);
            CODE_159E48();
            a = R8(0x050E);
            W8(0x07, a);
            y = R8(0xE7);
            do { // CODE_159DDC
                x = 0x00;
                if (y & 0x10) x = static_cast<uint8_t>(x + 2);
                // CODE_159DE5
                if (y & 0x01) ++x;
                // CODE_159DEB
                a = R8(0x0714);
                if (a != 0) x = 0x04;
                // CODE_159DF2
                a = R8(0x0716);
                if (a == 0 && Cmp(Ld01(), 0x40) == 0) {
                    a = x & 0x01;
                    x = a;
                    a = T(kDATA_159DC8, x);
                } else {
                    a = T(kDATA_159DC3, x); // CODE_159E07
                }
                // CODE_159E0B
                St01(a);
                a = R8(0x02);
                W8(0x0715, a);
                c = false;
                Adc(0x70);
                W8(0x02, a);
                a = R8(0x0714) != 0 ? 0x00 : 0x01; // CODE_159E20 / CODE_159E22
                St01(a);
                a = R8(0x0715);
                W8(0x02, a);
                CODE_159651();
            } while (!Neg(Dec(0x07)));
            a = 0x01;
            W8(0x0716, a);
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            W8(0xE7, a);
            Cmp(a, 0xC0);
            if (!c) continue;
            Inc(0x0714);
            Cmp(a, 0xD0);
            if (!c) continue;
            return;
        }
    }

    // CODE_159E48: bank $15's CODE_12F8B4 without the vase test.
    void CODE_159E48() {
        W8(0x02F5, y);
        y = R8(Ram::Level_CurrentSublevelOfLevel);
        a = R8(Db(0x11AB11) + y);
        c = false;
        Adc(R8(Db(0x11AAFB) + x));
        W8(0x02, a);
        a = R8(Db(0x11AAF0) + x);
        W8(0x01, a);
        a = R8(Db(0x11AB06) + x);
        W8(0x03, a);
        y = R8(0x02F5);
    }

    // CODE_159E65: 5-3's tree interior, copied whole-row by row from
    // DATA_15C5CE's (template, rows) pairs (lines 37942-37991).
    void CODE_159E65() {
        W8(0xE9, 0x00);
        CODE_1594EC();
        W8(0x0F, 0x00);
        for (;;) { // CODE_159E6C
            x = R8(0x0F);
            a = R8(0x15C5CE + x);
            if (Cmp(a, 0xFF) == 0) return; // CODE_159E9C: RTL
            Asl();
            x = a;
            a = R8(0x15C466 + x);
            W8(0xC4, a);
            ++x;
            a = R8(0x15C466 + x);
            W8(0xC5, a);
            a = 0x15; // DATA_15C48E>>16
            W8(0xC6, a);
            x = static_cast<uint8_t>(R8(0x0F) + 1);
            a = static_cast<uint8_t>(R8(0x15C5CE + x) - 1);
            W8(0x0E, a);
            CODE_159E9D();
            Inc(0x0F);
            Inc(0x0F);
        }
    }

    // CODE_159E9D: copy $0E+1 rows of 16 from [$C4] to [$01].
    void CODE_159E9D() {
        do {
            y = 0x00;
            do { // CODE_159E9F
                a = LdaLong(0xC4);
                St01(a);
                ++y;
            } while (Neg(Cmp(y, 0x10)));
            {
                const unsigned r = R16(0x01) + 0x0010;
                c = r > 0xFFFF;
                W16(0x01, static_cast<uint16_t>(r));
            }
        } while (!Neg(Dec(0x0E)));
    }

    // CODE_15A06D: bank $15's copy of CODE_12F154 (flag 1). A preserved.
    void CODE_15A06D() { WriteFlag(0x01); }

    // CODE_15A090: world 7's brick wall, row by row until the row at $C0
    // (lines 38287-38346).
    void CODE_15A090() {
        W8(0x0719, 0x00);
        for (;;) { // CODE_15A093
            a = R8(0xE7);
            y = a;
            a &= 0xF0;
            if (Cmp(a, 0xC0) != 0) {
                a &= 0x10;
                Lsr(); Lsr(); Lsr(); Lsr();
                x = a;
            } else {
                // CODE_15A0A5
                Inc(0x0719);
                x = 0x02;
            }
            // CODE_15A0AA
            a = T(kDATA_15A087, x);
            St01(a);
            CODE_15A06D();
            ++y;
            do { // CODE_15A0B4
                a = R8(0x0719);
                if (a == 0) {
                    a = y & 0x01;
                    x = a;
                } else {
                    x = 0x02; // CODE_15A0BF
                }
                // CODE_15A0C1
                a = y & 0x10;
                a = a == 0 ? T(kDATA_15A08A, x) : T(kDATA_15A08D, x); // CODE_15A0CC
                // CODE_15A0D0
                St01(a);
                CODE_15A06D();
                ++y;
                a = y & 0x0F;
            } while (a != 0);
            a = R8(0x0719);
            if (a != 0) return; // CODE_15A0E9
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            W8(0xE7, a);
        }
    }

    // CODE_15A123: the boss rooms' checkered wall -- screens 0 and 1,
    // DATA_15A0F6's tile per row becomes DATA_15A105/DATA_15A114's by
    // column parity (lines 38378-38427).
    void CODE_15A123() {
        x = 0x05;
        a = R8(Ram::Level_CurrentLevel);
        for (;;) { // CODE_15A128
            if (Cmp(a, T(kDATA_15A0EA, x)) == 0) break;
            --x;
            if (Neg(x)) return; // CODE_15A131
        }
        // CODE_15A132
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        if (Cmp(a, T(kDATA_15A0F0, x)) != 0) return;
        W8(0xE9, 0x00);
        for (;;) { // CODE_15A13D
            x = R8(0xE9);
            CODE_15A177();
            W8(0xE7, 0x00);
            a = R8(0xE7);
            do { // CODE_15A146
                y = a;
                Lsr(); Lsr(); Lsr(); Lsr();
                x = a;
                a = Ld01();
                if (Cmp(a, T(kDATA_15A0F6, x)) == 0) {
                    a = R8(0xE7) & 0x01;
                    a = a == 0 ? T(kDATA_15A105, x) : T(kDATA_15A114, x); // CODE_15A160
                    // CODE_15A164
                    St01(a);
                }
                // CODE_15A166
                a = Inc(0xE7);
            } while (Cmp(a, 0xF0) != 0);
            a = R8(0xE9);
            if (a != 0) return; // CODE_15A176
            Inc(0xE9);
        }
    }

    // CODE_15A177: bank $15's CODE_12F8B4 without the vase test.
    void CODE_15A177() { CODE_159E48(); }

    // CODE_15A1A3: 5-3's five fixed ledges ($B2, $FD..., $FE) at
    // DATA_15A194's addresses in bank $7E (lines 38455-38503).
    void CODE_15A1A3() {
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_5_3) != 0) return;
        x = 0x04;
        do { // CODE_15A1AC
            W8(0x0714, x);
            a = x;
            Asl();
            x = a;
            W16(0x01, static_cast<uint16_t>(T(kDATA_15A194, x) | (T(kDATA_15A194, x + 1) << 8)));
            a = 0x7E;
            W8(0x03, a);
            x = R8(0x0714);
            a = R8(0x01) & 0x0F;
            y = a;
            a = R8(0x01) & 0xF0;
            W8(0x01, a);
            a = 0xB2;
            St01(a);
            CODE_15A1F0();
            a = T(kDATA_15A19E, x);
            W8(0x0713, a);
            do { // CODE_15A1DC
                a = 0xFD;
                St01(a);
                CODE_15A1F0();
            } while (!Neg(Dec(0x0713)));
            a = 0xFE;
            St01(a);
            --x;
        } while (!Neg(x));
    }

    // CODE_15A1F0: one column right; past a row's end Y becomes $F0.
    void CODE_15A1F0() {
        ++y;
        a = y & 0x0F;
        if (a == 0) y = 0xF0;
    }

    // CODE_15A2A7: the 6-3 Bob-omb gate's lintel -- two rows of three,
    // twice, $20 apart (lines 38572-38608).
    void CODE_15A2A7() {
        {
            const unsigned r = R16(0x01) + 0x0050;
            c = r > 0xFFFF;
            W16(0x01, static_cast<uint16_t>(r));
        }
        y = R8(0xE7);
        x = 0x00;
        for (;;) { // CODE_15A2B7
            a = T(kDATA_15A2A1, x);
            St01(a);
            CODE_15A06D();
            const uint8_t savedY = y; // PHY
            a = y;
            c = false;
            Adc(0x20);
            y = a;
            a = T(kDATA_15A2A1, x);
            St01(a);
            CODE_15A06D();
            y = savedY; // PLY
            ++y;
            ++x;
            if (Cmp(x, 0x06) == 0) return; // CODE_15A2E5
            if (Cmp(x, 0x03) != 0) continue;
            a = R8(0x01);
            c = false;
            Adc(0x10);
            W8(0x01, a);
            y = R8(0xE7);
        }
    }

    // =====================================================================
    // Bank $14: doors' Layer 3 tiles (lines 34447-34735)
    // =====================================================================

    // CODE_14F634: [$01] = screen X's Layer 3 Map16 table (screen 4's
    // when $0771 is set).
    void CODE_14F634() {
        a = R8(0x0771);
        if (a != 0) x = 0x04;
        // CODE_14F63B
        a = R8(Db(0x11AB1B) + x);
        W8(0x01, a);
        a = R8(Db(0x11AB25) + x);
        W8(0x02, a);
        a = static_cast<uint8_t>(Ram::Global_Layer3Map16Table >> 16);
        W8(0x03, a);
    }

    // CODE_14F7B2: a door's Layer 3 frame.
    void CODE_14F7B2() {
        x = R8(0xE9);
        CODE_14F634();
        y = R8(0xE7);
        a = 0x00;
        St01(a);
        ++y;
        a = 0x01;
        St01(a);
        a = R8(0xE7);
        c = false;
        Adc(0x10);
        y = a;
        a = 0x02;
        St01(a);
        ++y;
        a = 0x03;
        St01(a);
        ++y;
        a = 0x01;
        St01(a);
    }

    // CODE_14F7D7: a light door's Layer 3 frame.
    void CODE_14F7D7() {
        x = R8(0xE9);
        CODE_14F634();
        y = R8(0xE7);
        a = 0x04;
        St01(a);
        --y;
        a = 0x05;
        St01(a);
        a = R8(0xE7);
        c = false;
        Adc(0x10);
        y = a;
        a = 0x02;
        St01(a);
        --y;
        a = 0x06;
        St01(a);
        --y;
        a = 0x05;
        St01(a);
    }

    // CODE_14F7FC: 6-3's Bob-omb cave door, 6x4 Layer 3 tiles from
    // DATA_159359.
    void CODE_14F7FC() {
        x = R8(0xE9);
        CODE_14F634();
        x = 0x00;
        Dec(0xE7);
        for (;;) { // CODE_14F805
            y = R8(0xE7);
            a = 0x05;
            W8(0x0712, a);
            do { // CODE_14F80C
                a = R8(0x159359 + x); // DATA_159359
                St01(a);
                ++x;
                if (Cmp(x, 0x18) == 0) return; // CODE_14F826
                ++y;
            } while (!Neg(Dec(0x0712)));
            a = R8(0xE7);
            c = false;
            Adc(0x10);
            W8(0xE7, a);
        }
    }

    // =====================================================================
    // SMB2U_HandleLevelDataHacks ($12FF1A; lines 20819-20826): the post-
    // decode fix-ups the loader runs after CODE_12FAD5 and the Layer 2
    // header -- single tiles, fixed columns in 7-1/1-2/1-3/5-2, Wart's
    // room's pieces, per-level tile lists, and 3-1's cut-off ledges.
    // =====================================================================
    void HandleLevelDataHacks() {
        CODE_15A244();
        CODE_159EB9();
        CODE_15993E();
        FixCutoffLedgesIn3_1VerticalSublevel();
    }

    // CODE_15A244: single-tile patches -- DATA_15C8D8/DATA_15C970 name
    // the (level, sublevel), DATA_15CA08 the address, DATA_15CB38 the tile
    // (lines 38516-38565; USA's X = $97).
    void CODE_15A244() {
        x = 0x97;
        for (;;) {
            // CODE_15A246
            a = R8(Ram::Level_CurrentLevel);
            if (Cmp(a, R8(0x15C8D8 + x)) == 0) {
                a = R8(Ram::Level_CurrentSublevelOfLevel);
                if (Cmp(a, R8(0x15C970 + x)) == 0) {
                    W8(0x0719, x);
                    {
                        // REP #$30 / TXA / AND #$00FF / ASL / TAX / LDA.l DATA_15CA08,x / STA $01
                        const uint32_t index = static_cast<uint32_t>(x) << 1;
                        W16(0x01, R16(0x15CA08 + index));
                    }
                    // SEP #$30
                    a = 0x7E; // #$7E2000>>16
                    W8(0x03, a);
                    x = R8(0x0719);
                    a = R8(0x15CB38 + x);
                    W8(0x071A, a);
                    x = 0x13;
                    bool absolute = false;
                    for (;;) { // CODE_15A27B
                        if (Cmp(a, T(kDATA_15A230, x)) == 0) {
                            absolute = true;
                            break;
                        }
                        --x;
                        if (Neg(x)) break;
                    }
                    if (!absolute) {
                        x = R8(Ram::Level_CurrentSublevelOfLevel);
                        a = R8(0x11AB11 + x);
                        c = false;
                        Adc(R8(0x02));
                        W8(0x02, a);
                        a = R8(0x071A);
                    }
                    // CODE_15A293
                    W8(Long(0x01), a);
                    x = R8(0x0719);
                }
            }
            // CODE_15A298
            --x;
            if (Cmp(x, 0xFF) == 0) return; // CODE_15A2A0
        }
    }

    // CODE_159EB9: per-level fixed columns (lines 37995-38090).
    void CODE_159EB9() {
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_7_2) == 0) goto CODE_159EDD;
        if (Cmp(a, Def::LevelID_7_1) == 0) {
            CODE_159FC3(); // JMP
            return;
        }
        // CODE_159EC7
        if (Cmp(a, Def::LevelID_1_2) == 0) {
            CODE_159FF2();
            return;
        }
        // CODE_159ECE
        if (Cmp(a, Def::LevelID_1_3) == 0) {
            CODE_15A037();
            return;
        }
        // CODE_159ED5
        if (Cmp(a, Def::LevelID_5_2) == 0) {
            CODE_15A03F();
            return;
        }
        return; // CODE_159EDC
    CODE_159EDD:
        // 7-2: DATA_15C625's list of 5-byte pieces (kind, template,
        // length, address), $FF-terminated.
        W8(0x0F, 0x00);
        x = 0x00;
        a = R8(0x15C625 + x);
        W8(0x04, a);
        ++x;
        a = R8(0x15C625 + x);
        W8(0x05, a);
        ++x;
        a = R8(0x15C625 + x);
        W8(0x06, a);
        for (;;) { // CODE_159EF5
            y = 0x00;
            a = LdaLong(0x04);
            if (Cmp(a, 0xFF) == 0) return; // CODE_159F60
            if (Cmp(a, 0x01) != 0) {
                ++y;
                a = LdaLong(0x04);
                Asl();
                x = a;
                a = R8(0x15C890 + x);
                W8(0xC4, a);
                ++x;
                a = R8(0x15C890 + x);
                W8(0xC5, a);
                a = 0x15; // DATA_15C8A2>>16
                W8(0xC6, a);
            } else {
                // CODE_159F19
                ++y;
                a = LdaLong(0x04);
                Asl();
                x = a;
                a = R8(0x15C8B4 + x);
                W8(0xC4, a);
                ++x;
                a = R8(0x15C8B4 + x);
                W8(0xC5, a);
                a = 0x15; // DATA_15C8C6>>16
                W8(0xC6, a);
            }
            // CODE_159F2F
            ++y;
            a = static_cast<uint8_t>(LdaLong(0x04) - 1);
            W8(0x0721, a);
            ++y;
            a = LdaLong(0x04);
            W8(0x01, a);
            ++y;
            a = LdaLong(0x04);
            W8(0x02, a);
            a = 0x7E;
            W8(0x03, a);
            y = 0x00;
            a = LdaLong(0x04);
            if (a == 0) CODE_159F61();
            else CODE_159F88(); // CODE_159F4F
            // CODE_159F52
            {
                const unsigned r = R16(0x04) + 0x0005;
                c = r > 0xFFFF;
                W16(0x04, static_cast<uint16_t>(r));
            }
        }
    }

    // CODE_159F61: a vertical piece, alternating the template's two tiles.
    void CODE_159F61() {
        W8(0x0712, 0x00);
        for (;;) { // CODE_159F64
            a = R8(0x0712) & 0x01;
            y = a;
            a = LdaLong(0xC4);
            W8(Long(0x01), a);
            CODE_15A06B();
            if (Neg(Dec(0x0721))) return; // CODE_159F87
            Inc(0x0712);
            const unsigned r = R16(0x01) + 0x0010;
            c = r > 0xFFFF;
            W16(0x01, static_cast<uint16_t>(r));
        }
    }

    // CODE_159F88: a horizontal piece, wrapping to the next screen at
    // column $0F.
    void CODE_159F88() {
        W8(0x0712, 0x00);
        for (;;) { // CODE_159F8B
            a = R8(0x0712) & 0x01;
            y = a;
            a = LdaLong(0xC4);
            W8(Long(0x01), a);
            CODE_15A06B();
            if (Neg(Dec(0x0721))) return; // CODE_159FC0
            Inc(0x0712);
            a = R8(0x01) & 0x0F;
            if (Cmp(a, 0x0F) != 0) {
                Inc(0x01);
                continue;
            }
            // CODE_159FAC
            a = R8(0x01) & 0xF0;
            W8(0x01, a);
            const unsigned r = R16(0x01) + 0x00F0;
            c = r > 0xFFFF;
            W16(0x01, static_cast<uint16_t>(r));
        }
    }

    // CODE_159FC3: 7-1's column at $7E5720 ($07/$13 alternating, 11 rows).
    void CODE_159FC3() {
        W8(0x01, 0x20);
        W8(0x02, 0x57);
        W8(0x03, 0x7E);
        W8(0x0712, 0x00);
        do { // CODE_159FD2
            a = R8(0x0712) & 0x01;
            x = a;
            a = R8(0x0712);
            Asl(); Asl(); Asl(); Asl();
            y = a;
            a = T(kDATA_159FC1, x);
            St01(a);
            Inc(0x0712);
        } while (Cmp(y, 0xA0) != 0);
    }

    // CODE_159FF2: 1-2's first sublevel -- the rightmost column at
    // $7E269F, then the same with the other tiles at $7E3600.
    void CODE_159FF2() {
        W8(0x0713, 0x00);
        W8(0x01, 0x9F);
        W8(0x02, 0x26);
        for (;;) { // CODE_159FFD
            W8(0x03, 0x7E);
            W8(0x0712, 0x00);
            do { // CODE_15A004
                a = R8(0x0712) & 0x01;
                c = false;
                Adc(R8(0x0713));
                x = a;
                a = R8(0x0712);
                Asl(); Asl(); Asl(); Asl();
                y = a;
                a = T(kDATA_159FEE, x);
                St01(a);
                Inc(0x0712);
            } while (Cmp(y, 0xC0) != 0);
            a = R8(0x0713);
            if (a != 0) return; // CODE_15A036
            W8(0x01, 0x00);
            a = 0x36; // #$7E3600>>8
            W8(0x02, a);
            Inc(0x0713);
            Inc(0x0713);
        }
    }

    // CODE_15A037 / CODE_15A03F: 1-3's column at $7E2000, 5-2's at $7E337F.
    void CODE_15A037() {
        W8(0x01, 0x00);
        a = 0x20;
        W8(0x02, a);
        CODE_15A047();
    }
    void CODE_15A03F() {
        W8(0x01, 0x7F);
        a = 0x33;
        W8(0x02, a);
        CODE_15A047();
    }
    void CODE_15A047() {
        a = 0x7E;
        W8(0x03, a);
        W8(0x0712, 0x00);
        do { // CODE_15A04F
            a = R8(0x0712) & 0x01;
            x = a;
            a = R8(0x0712);
            Asl(); Asl(); Asl(); Asl();
            y = a;
            a = T(kDATA_159FF0, x);
            St01(a);
            Inc(0x0712);
        } while (Cmp(y, 0xA0) != 0);
    }

    // CODE_15A06B: CODE_15A06D at Y = 0.
    void CODE_15A06B() {
        y = 0x00;
        CODE_15A06D();
    }

    // CODE_15993E: per-level tile lists at DATA_15B3F8 -- 16-bit words,
    // $FEtt sets the tile, any other word is an address in bank $7E that
    // gets it (flagged); $FFFF ends (lines 37178-37224).
    void CODE_15993E() {
        a = R8(Ram::Level_CurrentLevel);
        Asl();
        x = a;
        a = R8(0x15B3F8 + x);
        W8(0x01, a);
        ++x;
        a = R8(0x15B3F8 + x);
        W8(0x02, a);
        a = 0x15; // DATA_15B420>>16
        W8(0x03, a);
        a = 0x7E;
        W8(0x0F, a);
        // REP #$10
        uint16_t y16 = 0x0000;
        for (;;) { // CODE_15995D (REP #$30)
            uint16_t w = static_cast<uint16_t>(R8(Long(0x01) + y16) | (R8(Long(0x01) + y16 + 1) << 8));
            if (w == 0xFFFF) break; // CODE_159992
            if ((w & 0xFF00) == 0xFE00) {
                W16(0x0721, static_cast<uint16_t>(w & 0x00FF));
                y16 = static_cast<uint16_t>(y16 + 2);
            }
            // CODE_159978
            w = static_cast<uint16_t>(R8(Long(0x01) + y16) | (R8(Long(0x01) + y16 + 1) << 8));
            W16(0x0D, w);
            // SEP #$20
            a = R8(0x0721);
            W8(Long(0x0D), a);
            a = R8(0x0E);
            c = false;
            Adc(0x70);
            W8(0x0E, a);
            a = 0x01;
            W8(Long(0x0D), a);
            y16 = static_cast<uint16_t>(y16 + 2);
        }
        // SEP #$30
        a = 0xFF;
        y = static_cast<uint8_t>(y16);
    }

    // SMB2U_FixCutoffLedgesIn3_1VerticalSublevel ($15A1F9): in 3-1's
    // waterfall cliff, tiles $04/$07 in $7E3180-$7E345F become $1C/$1D.
    void FixCutoffLedgesIn3_1VerticalSublevel() {
        a = R8(Ram::Level_CurrentLevel);
        if (Cmp(a, Def::LevelID_3_1) != 0) return;
        a = R8(Ram::Level_CurrentSublevelOfLevel);
        if (Cmp(a, Def::SublevelID_3_1_WaterfallCliff) != 0) return;
        W8(0x03, 0x7E);
        W8(0x02, 0x31);
        W8(0x01, 0x80);
        // REP #$10
        uint16_t y16 = 0x02DF;
        do { // CODE_15A218
            a = R8(Long(0x01) + y16);
            if (Cmp(a, 0x04) == 0) {
                a = 0x1C;
                W8(Long(0x01) + y16, a);
            } else if (Cmp(a, 0x07) == 0) {
                a = 0x1D;
                W8(Long(0x01) + y16, a);
            }
            // CODE_15A22A
            --y16;
        } while (!(y16 & 0x8000));
        y = static_cast<uint8_t>(y16); // SEP #$10
    }

    // =====================================================================
    // Subspace (M3 Unit 6; lines 19076-19170)
    // =====================================================================

    // SMB2U_LoadGenericVaseLevelData ($12F44F; line 19189): a vase's
    // interior -- buffer screen $0A filled with $40, the level's vase
    // (DATA_15A400 entry 4) built into it, the sublevel parked in $051B for
    // GenericVase (4), and the vase header CODE_14E425 put at $1A00 read for
    // its two tilesets and its objects.
    void LoadGenericVaseLevelData() {
        x = 0x00;
        W8(Ram::Level_IsHorizontalLevelFlag, x);
        CODE_12FFB0();
        CODE_12FF86();
        y = 0x00;
        a = 0x40;
        do { // CODE_12F45D
            W8(Long(0xC4) + y, a);
            ++y;
        } while (y != 0);
        x = R8(Ram::Level_CurrentLevel);
        a = R8(0x11D098 + x);
        c = false;
        Adc(0x04);
        x = a;
        a = static_cast<uint8_t>(R8(0x15A400 + x) - 2); // DATA_15A400, DEC x2
        W8(Ram::Level_CurrentVaseInteriorSublevel, a);
        LoadVaseInteriorLevelData();
        W8(0x051B, R8(Ram::Level_CurrentSublevelOfLevel));
        a = Def::SublevelID_X_X_GenericVase;
        W8(Ram::Level_CurrentSublevelOfLevel, a);
        a = 0x0A;
        CODE_12F5E8();
        y = 0x02;
        a = LdaInd(0xD9) & 0x03;
        W8(0x0544, a);
        a = LdaInd(0xD9);
        Lsr(); Lsr();
        a &= 0x03;
        W8(0x0545, a);
        CODE_12F5E8();
        W8(0xE9, 0x0A);
        a = 0x00;
        W8(0xE6, a);
        W8(0xE5, a);
        W8(0x04, 0x03);
        CODE_12F610();
        W8(Ram::Level_IsHorizontalLevelFlag, 0x01);
    }

    // SMB2U_GenerateSubspaceLevelData ($12F394): the screen on view,
    // mirrored left-right, into the subspace buffer (DATA_11AAF0 entry $0A,
    // $7E9960 cleared first); its $70-page flags come along as a 1, and the
    // subspace mushrooms ($41/$42) not yet collected become sprites.
    void GenerateSubspaceLevelData() {
        CODE_12FFB0();
        W8(0x051B, R8(Ram::Level_CurrentSublevelOfLevel));
        W8(0x0F, 0x30);
        BufferSubspacePaletteData();
        W8(0xE9, R8(Ram::Global_CameraXPosHi));
        a = R8(Ram::Global_CameraXPosLo);
        c = false;
        Adc(0x08);
        if (c) Inc(0xE9);
        a &= 0xF0; // CODE_12F3B4
        const uint8_t column = a; // PHA
        c = true;
        Sbc(R8(Ram::Global_CameraXPosLo));
        W8(Ram::Level_ScreenScrollXSpeed, a);
        a = static_cast<uint8_t>(column >> 4); // PLA / LSR x4
        W8(0xE5, a);
        W8(0xE6, 0x00);
        W8(0x0D, R8(0xE9));
        CODE_12FF86();
        CODE_12F8A7();
        y = R8(0xE7);
        x = 0x0F;
        for (;;) {
            do { // CODE_12F3D6
                a = R8(Long(0x01) + y);
                CODE_12F427();
                W8(0x0713, y);
                y = x;
                W8(Long(0xC4) + y, a);
                W8(0x0714, R8(0x02));
                a = R8(0x02);
                c = false;
                Adc(0x70);
                W8(0x02, a);
                y = R8(0x0713);
                a = R8(Long(0x01) + y);
                if (a != 0) {
                    W8(0x0715, R8(0xC5));
                    a = R8(0xC5);
                    c = false;
                    Adc(0x70);
                    W8(0xC5, a);
                    y = x;
                    a = 0x01;
                    W8(Long(0xC4) + y, a);
                    a = R8(0x0715);
                    W8(0xC5, a);
                }
                W8(0x02, R8(0x0714)); // CODE_12F406
                y = R8(0x0713);
                a = y;
                c = false;
                Adc(0x10);
                y = a;
                a = x;
                c = false;
                Adc(0x10);
                x = a;
                a &= 0xF0;
            } while (a != 0);
            y &= 0x0F;
            CODE_12F8DA();
            if (Neg(--x)) return;
        }
    }

    // CODE_12F427: a subspace mushroom tile ($41/$42): if that mushroom has
    // not been collected, its sprite at this cell; either way tile $41.
    // X and Y come back unchanged.
    void CODE_12F427() {
        W8(0x08, y);
        W8(0x07, x);
        if (Cmp(a, 0x41) == 0 || Cmp(a, 0x42) == 0) {
            c = true; // CODE_12F435
            Sbc(0x41);
            y = a;
            a = R8(Ram::NorSpr3F_Mushroom_CollectedMushroom1 + y);
            if (a == 0) {
                x = R8(0x07);
                SpawnSubspaceMushroom();
            }
            a = 0x41; // CODE_12F443
        }
        x = R8(0x07); // CODE_12F44A
        y = R8(0x08);
    }

    // SMB2U_SpawnSubspaceMushroom ($12F95F): slot 0 becomes mushroom Y at
    // cell X of screen $0A.
    void SpawnSubspaceMushroom() {
        const uint8_t cell = x; // TXA / PHA
        W8(Ram::NorSpr_YPosLo, static_cast<uint8_t>(cell & 0xF0));
        W8(Ram::NorSpr_XPosLo, static_cast<uint8_t>(cell << 4));
        W8(Ram::NorSpr_XPosHi, 0x0A);
        x = 0x00;
        W8(Ram::NorSpr_CurrentSlotID, x);
        W8(Ram::NorSpr_YPosHi, x);
        W8(Ram::NorSpr_SpriteID, static_cast<uint8_t>(Def::SpriteID_NorSpr3F_Mushroom));
        W8(Ram::NorSpr_CurrentStatus, static_cast<uint8_t>(Def::NorSprStatus01_Normal));
        W8(0x79, y);
        a = 0x00;
        for (uint32_t base : {uint32_t{0x86}, uint32_t{0xB1}, Ram::NorSpr_IsBeingCarriedFlag, uint32_t{0x9F},
                              Ram::NorSpr_DisableHorizontalMovement, uint32_t{0x5B}, uint32_t{0x0438},
                              uint32_t{0x0453}, Ram::NorSpr_FlashingTimer, Ram::NorSpr_YSpeed,
                              Ram::NorSpr_XSpeed}) {
            W8(base + x, a);
        }
        y = R8(Ram::NorSpr_SpriteID + x);
        W8(Ram::NorSpr_PropertyBits0065 + x, static_cast<uint8_t>(R8(Db(0x11CC45) + y) & 0x7F));
        W8(Ram::NorSpr_PropertyBits046E + x, R8(Db(0x11CC8C) + y));
        W8(Ram::NorSpr_PropertyBits0489 + x, R8(Db(0x11CD1A) + y));
        W8(Ram::NorSpr_PropertyBits0492 + x, R8(Db(0x11CCD3) + y));
        a = 0xFF;
        W8(Ram::NorSpr_SpriteListIndex + x, a);
        a = cell; // PLA / TAX
        x = a;
    }

    // SMB2U_BufferSubspacePaletteData ($13DEE2): subspace's colour math
    // (the dark tint) and backdrop.
    void BufferSubspacePaletteData() {
        W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x81);
        W8(Ram::Global_FixedColorData1Mirror, 0x38);
        W8(Ram::Global_FixedColorData2Mirror, 0x52);
        W8(Ram::Global_FixedColorData3Mirror, 0x80);
        W16(PaletteMirror::LowByte(0), 0x3D25);
        a = 0x01; // CODE_13DEDC
        W8(Ram::Global_UpdateEntirePaletteFlag, a);
    }

    // CODE_12FFB0 ($12FFAC): $7E9960-$7E9A5F cleared.
    void CODE_12FFB0() {
        x = 0xFE;
        do {
            W16(0x7E9960 + x, 0x0000);
            x = static_cast<uint8_t>(x - 2);
        } while (x != 0xFE);
    }

    // CODE_12FF86 ($12FF82): [$C4] = buffer screen $0A (DATA_11AAF0 entry
    // $0A, no sublevel offset).
    void CODE_12FF86() {
        x = 0x0A;
        W8(0xC4, R8(Db(0x11AAF0) + x));
        W8(0xC5, R8(Db(0x11AAFB) + x));
        a = R8(Db(0x11AB06) + x);
        W8(0xC6, a);
    }

    // ROUTINES

    Game::StreamLog* streamLog_ = nullptr; // not in the cartridge (Game::DebugLogObjectStream)
    std::vector<Game::LayoutWrite>* layoutLog_ = nullptr; // nor this (Game::DebugLogLayoutWrites)
    static void LogWrite(void* context, uint32_t address) {
        LevelDecoder& d = *static_cast<LevelDecoder*>(context);
        if (!d.streamLog_->empty()) d.layoutLog_->push_back({static_cast<uint32_t>(d.streamLog_->size() - 1), address});
    }
};

} // namespace

void Game::ClearLevelBuffer_CODE_12F240() {
    LevelDecoder(bus_, nullptr, LevelDataBank()).ClearStep();
}

void Game::DecodeAllSublevels_CODE_12F4F1() {
    LevelDecoder(bus_, debugStreamLog_, LevelDataBank(), debugLayoutLog_).DecodeAllSublevels();
}

void Game::LoadCurrentSublevel_CODE_12FAD5() {
    LevelDecoder(bus_, debugStreamLog_, LevelDataBank(), debugLayoutLog_).LoadCurrentSublevel();
}

void Game::GenerateSubspaceLevelData() {
    LevelDecoder(bus_, nullptr, LevelDataBank()).GenerateSubspace();
}

void Game::LoadGenericVaseLevelData() {
    LevelDecoder(bus_, debugStreamLog_, LevelDataBank(), debugLayoutLog_).LoadGenericVase();
}

void Game::HandleLevelDataHacks() {
    LevelDecoder(bus_, nullptr, LevelDataBank()).ApplyLevelDataHacks();
}

void Game::DebugDecodeLevel(const std::vector<std::pair<uint32_t, uint8_t>>& beforeSublevel) {
    // CODE_118921 INCs $0768 when a new level is entered, before
    // CODE_12F4D0 (the clear and the terrain pass), and clears it after --
    // so the terrain pass runs with it set, CODE_12FAD5 with it clear.
    W8(0x0768, static_cast<uint8_t>(R8(0x0768) + 1));
    const uint8_t savedBrightness = R8(0x00FE);
    for (uint8_t x : {0, 2, 4, 6}) {
        W8(0x00FE, static_cast<uint8_t>(x ^ 0x0F));
        ClearLevelBuffer_CODE_12F240();
    }
    W8(0x00FE, savedBrightness);
    DecodeAllSublevels_CODE_12F4F1();
    W8(0x0768, 0x00);
    for (const auto& [address, value] : beforeSublevel) W8(address, value);
    LoadCurrentSublevel_CODE_12FAD5();
    HandleLevelDataHacks();
}

} // namespace Games::SMB2U
