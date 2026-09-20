#include <cstdio>
#include <cstdlib>

#include "Games/SMB1/Game.h"

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

// The Layer 2 background: CODE_058000's interpreter (line 27078) turns
// the area's command stream (DATA_05B557.., one word per object: row/2 in
// bits 13-15, column/2 in bits 10-12, object id in bits 4-9, a parameter
// in bits 0-3) into a cell map at $7ED000 -- 13 screens of 16 rows x 16
// cells, $100 bytes each, cell = Map16 number; then
// SMB1_GenerateLayer2Map16 (line 29399) expands the cells through the
// area type's Map16 table into the 32-tile-wide tilemap at $7E2000 ($800
// bytes per screen), and CODE_049BBC (line 21963) emits tile columns
// from it into the $7F0002 queue that SMB1_VBlankRoutine DMAs into BG2.
// Line numbers are SMB1/Routine_Macros_SMB1.asm's; bank $05 addresses
// here are unshifted in the USA ROM (the shift starts after $05D850).
//
// The interpreter's ~30 inline tables sit between its handlers, so they
// are mapped as one region (SMB1_Layer2InterpreterTables) and read at
// their label addresses rather than transcribed; the code-pointer tables
// (DATA_0580E1 and the per-area handler lists) are transcribed as enums.
// Its direct-page scratch ($E2-$F2) is mirrored by the scratchXX_
// members so the RAM map stays comparable with Mesen.

namespace Games::SMB1 {

// The object handlers, named after their CODE_ labels.
enum class Layer2Handler : uint8_t {
    None,
    C05823F, C058244, C0581F5,                                    // DATA_058125 goomba pillars
    C0582E2,                                                      // DATA_05812B underwater ruins
    C059004, C05864E, C05864C, C058643, C058639,                  // DATA_05812D castle wall
    C058724, C058726, C05875E, C058760,                           // DATA_058141 (glitched water)
    C058995, C0586E9, C058845, C058843, C05883A, C058838,         // DATA_058149 hills
    C0587EA, C0587F4, C058800, C05880C, C058818, C058824, C05882C, C05848D,
    C0589E0, C0589FD, C058A2E,                                    // DATA_058169 underground
    C0585EE, C0585EC,                                             // DATA_05816F final castle
    C058B51, C058B8F, C058C66, C058CE0, C058D8A, C058B22, C058A68, C058AD5, C058DD3, C058DD1, C058DC5, // DATA_05818F castle
    C058699,                                                      // DATA_0581A7 dotted hills
    C058445, C058443, C058439, C058437, C058432, C058430, C058426, C058424, // DATA_0581C7 mushrooms
    C0583E9, C0583E7, C0583DD, C0583DB,
    C058307,                                                      // DATA_0581DF waterfalls
};

namespace {

using L2 = Layer2Handler;

constexpr uint32_t kRAM_Layer2BGData = 0x7ED000;    // RAM_SMB1_Global_Layer2BGData (cells)
constexpr uint32_t kRAM_Layer2Map16Table = 0x7E2000;// RAM_SMB1_Global_Layer2Map16Table (tiles)

// Inline tables (SMB1_Layer2InterpreterTables blob, $0581E1-$059122).
constexpr uint32_t kROM_DATA_0581E1 = 0x0581E1; // goomba-pillar sand columns (5 x 4)
constexpr uint32_t kROM_DATA_058223 = 0x058223; // goomba pillar tiles (14 x 2)
constexpr uint32_t kROM_DATA_0582DC = 0x0582DC; // underwater ruins: 3 word offsets into DATA_05B494
constexpr uint32_t kROM_DATA_0583B0 = 0x0583B0; // waterfall edge tiles (5)
constexpr uint32_t kROM_DATA_0583B5 = 0x0583B5; // (5)
constexpr uint32_t kROM_DATA_0583BA = 0x0583BA; // mushroom ledge tiles (23)
constexpr uint32_t kROM_DATA_0583D1 = 0x0583D1; // mushroom ledge run lengths (5)
constexpr uint32_t kROM_DATA_0583D6 = 0x0583D6; // mushroom ledge run starts (5)
constexpr uint32_t kROM_DATA_058420 = 0x058420; // mushroom stalk top tiles (2)
constexpr uint32_t kROM_DATA_058422 = 0x058422; // mushroom stalk tiles (2)
constexpr uint32_t kROM_DATA_05871E = 0x05871E; // (6)
constexpr uint32_t kROM_DATA_05878A = 0x05878A; // final castle: 16 word offsets into DATA_05B323
constexpr uint32_t kROM_DATA_0587AA = 0x0587AA; // castle wall: 10 word offsets into DATA_05B3E2
constexpr uint32_t kROM_DATA_0587BE = 0x0587BE; // dotted hills: 15 word offsets into DATA_05AD48
constexpr uint32_t kROM_DATA_0587DC = 0x0587DC; // hills: 7 word offsets into DATA_05B1A5
constexpr uint32_t kROM_DATA_058971 = 0x058971; // (6 x 6)
constexpr uint32_t kROM_DATA_058A5F = 0x058A5F; // (9)
constexpr uint32_t kROM_DATA_058AC5 = 0x058AC5; // "CODE_058AC5", data (16)
constexpr uint32_t kROM_DATA_058B1A = 0x058B1A; // (8)
constexpr uint32_t kROM_DATA_058B4D = 0x058B4D; // (2)
constexpr uint32_t kROM_DATA_058B4F = 0x058B4F; // (2)
constexpr uint32_t kROM_DATA_058B7A = 0x058B7A; // (21)
constexpr uint32_t kROM_DATA_058C5B = 0x058C5B; // (11)
constexpr uint32_t kROM_DATA_058CD0 = 0x058CD0; // (16)
constexpr uint32_t kROM_DATA_058D76 = 0x058D76; // (20)
constexpr uint32_t kROM_DATA_058DF9 = 0x058DF9; // cave-BG modifier: 4 word pointers (bank $05) by level type
constexpr uint32_t kROM_DATA_058F3F = 0x058F3F; // sand rows (3 x 16)
constexpr uint32_t kROM_DATA_058F87 = 0x058F87; // (16)
constexpr uint32_t kROM_DATA_05905B = 0x05905B; // (4)
constexpr uint32_t kROM_DATA_0590DD = 0x0590DD; // (6)
constexpr uint32_t kROM_DATA_0590E3 = 0x0590E3; // (6)
// The SMB1_Layer2Tables blob ($0591CE-$05C860).
constexpr uint32_t kROM_DATA_0591E4 = 0x0591E4; // 12 x 16 tile quads
constexpr uint32_t kROM_DATA_05AD04 = 0x05AD04; // per area: word offset of its command stream into DATA_05B557
constexpr uint32_t kROM_DATA_05AD48 = 0x05AD48; // dotted-hill runs
constexpr uint32_t kROM_DATA_05B1A5 = 0x05B1A5; // hill runs
constexpr uint32_t kROM_DATA_05B323 = 0x05B323; // final-castle runs
constexpr uint32_t kROM_DATA_05B3E2 = 0x05B3E2; // castle-wall runs
constexpr uint32_t kROM_DATA_05B494 = 0x05B494; // underwater-ruin runs
constexpr uint32_t kROM_DATA_05B557 = 0x05B557; // the command streams

// DATA_059122 (xxd-verified): area number -> Map16 table index (DATA_0591CE).
constexpr uint8_t kLayer2Map16TableIndex[34] = {
    0x00, 0x00, 0x09, 0x04, 0x06, 0x01, 0x04, 0x04, 0x01, 0x08, 0x0A, 0x01, 0x01, 0x01, 0x01, 0x07,
    0x04, 0x04, 0x07, 0x01, 0x01, 0x01, 0x01, 0x01, 0x04, 0x02, 0x02, 0x01, 0x03, 0x03, 0x03, 0x03,
    0x03, 0x05,
};
// DATA_0591CE: the 11 Map16 tables (bank $05), 8 bytes per entry.
constexpr uint16_t kLayer2Map16Tables[11] = {
    0x9A2C, 0x9C2C, 0xAC14, 0xA614, 0xA364, 0x972C, 0x9564, 0x94EC, 0x944C, 0xA4C4, 0x92A4,
};

struct HandlerTable {
    const L2* entries;
    uint8_t count;
};
constexpr L2 kTable_058125[3] = {L2::C05823F, L2::C058244, L2::C0581F5};
constexpr L2 kTable_05812B[1] = {L2::C0582E2};
constexpr L2 kTable_05812D[10] = {L2::C059004, L2::C05864E, L2::C05864C, L2::C058643, L2::C058639,
                                  L2::C05864E, L2::C05864E, L2::C058639, L2::C05864C, L2::C05864E};
constexpr L2 kTable_058141[4] = {L2::C058724, L2::C058726, L2::C05875E, L2::C058760};
constexpr L2 kTable_058149[16] = {L2::C058995, L2::C0586E9, L2::C0586E9, L2::C0586E9, L2::C058845, L2::C058843,
                                  L2::C05883A, L2::C058838, L2::C0587EA, L2::C0587F4, L2::C058800, L2::C05880C,
                                  L2::C058818, L2::C058824, L2::C05882C, L2::C05848D};
constexpr L2 kTable_058169[3] = {L2::C0589E0, L2::C0589FD, L2::C058A2E};
constexpr L2 kTable_05816F[16] = {L2::C0585EE, L2::C0585EC, L2::C0585EE, L2::C0585EC, L2::C0585EE, L2::C0585EC,
                                  L2::C0585EE, L2::C0585EC, L2::C0585EE, L2::C0585EC, L2::C0585EE, L2::C0585EC,
                                  L2::C0585EE, L2::C0585EC, L2::C0585EE, L2::C0585EC};
constexpr L2 kTable_05818F[12] = {L2::C058B51, L2::C058B51, L2::C058B8F, L2::C058C66, L2::C058CE0, L2::C058D8A,
                                  L2::C058B22, L2::C058A68, L2::C058AD5, L2::C058DD3, L2::C058DD1, L2::C058DC5};
constexpr L2 kTable_0581A7[16] = {L2::C058699, L2::C058699, L2::C058699, L2::C058699, L2::C058699, L2::C058699,
                                  L2::C058699, L2::C058699, L2::C058699, L2::C058699, L2::C058699, L2::C058699,
                                  L2::C058699, L2::C058699, L2::C058699, L2::C058699};
constexpr L2 kTable_0581C7[12] = {L2::C058445, L2::C058443, L2::C058439, L2::C058437, L2::C058432, L2::C058430,
                                  L2::C058426, L2::C058424, L2::C0583E9, L2::C0583E7, L2::C0583DD, L2::C0583DB};
constexpr L2 kTable_0581DF[1] = {L2::C058307};
// DATA_0580E1: area number -> handler table.
constexpr HandlerTable kHandlerTableByArea[34] = {
    {kTable_058141, 4}, {kTable_058141, 4}, {kTable_05812B, 1},                       // $00-$02 water
    {kTable_058149, 16}, {kTable_05812D, 10}, {kTable_058149, 16}, {kTable_058149, 16}, // $03-$06
    {kTable_058149, 16}, {kTable_058149, 16}, {kTable_0581DF, 1}, {kTable_058125, 3},   // $07-$0A
    {kTable_0581A7, 16}, {kTable_058149, 16}, {kTable_0581A7, 16}, {kTable_058149, 16}, // $0B-$0E
    {kTable_0581C7, 12}, {kTable_058149, 16}, {kTable_058149, 16}, {kTable_0581C7, 12}, // $0F-$12
    {kTable_058149, 16}, {kTable_0581A7, 16}, {kTable_0581A7, 16}, {kTable_0581A7, 16}, // $13-$16
    {kTable_058149, 16}, {kTable_058149, 16},                                           // $17-$18
    {kTable_058169, 3}, {kTable_058169, 3}, {kTable_058149, 16},                        // $19-$1B underground
    {kTable_05818F, 12}, {kTable_05818F, 12}, {kTable_05818F, 12}, {kTable_05818F, 12}, // $1C-$1F castle
    {kTable_05818F, 12}, {kTable_05816F, 16},                                           // $20-$21
};

constexpr uint16_t Swap16(uint16_t v) {
    return static_cast<uint16_t>((v << 8) | (v >> 8));
}

} // namespace

// ---------------------------------------------------------------------------
// Cell-map accessors ($7ED000; the original's X can go slightly negative
// or past the map, which just lands in neighbouring WRAM).
// ---------------------------------------------------------------------------

uint8_t Game::L2Cell(int32_t offset) const {
    return bus_.Read8(static_cast<uint32_t>(static_cast<int32_t>(kRAM_Layer2BGData) + offset));
}

void Game::SetL2Cell(int32_t offset, uint8_t value) {
    bus_.Write8(static_cast<uint32_t>(static_cast<int32_t>(kRAM_Layer2BGData) + offset), value);
}

void Game::SetL2Cell16(int32_t offset, uint16_t value) {
    bus_.Write16(static_cast<uint32_t>(static_cast<int32_t>(kRAM_Layer2BGData) + offset), value);
}

void Game::L2NextCell(uint16_t& x) {
    // The row-wrap idiom: INX; TXA; AND #$0F; BNE +; TXA; CLC; ADC #$F0;
    // TAX -- past column 15, continue on the same row of the next screen.
    ++x;
    if ((x & 0x0F) == 0) {
        x = static_cast<uint16_t>(x + 0x00F0);
    }
}

void Game::L2FillColumnAllScreens(uint16_t x, uint16_t value, bool wide) {
    // CODE_058EDC: the same value into cell x of every screen (15 pages).
    for (uint32_t page = 0; page < 15; ++page) {
        if (wide) {
            SetL2Cell16(static_cast<int32_t>(page * 0x100 + x), value);
        } else {
            SetL2Cell(static_cast<int32_t>(page * 0x100 + x), static_cast<uint8_t>(value));
        }
    }
}

// ---------------------------------------------------------------------------
// CODE_058000 (line 27078): the interpreter.
// ---------------------------------------------------------------------------

void Game::GenerateLayer2Map() {
    enableLayer3BGFlag_ = 0;
    for (uint32_t i = 0; i < 0x0D00; i += 2) {
        bus_.Write16(kRAM_Layer2BGData + i, 0x0000);
    }
    unknownRAM0EC0_ = 0;
    if (unknownRAM0E65_ != 0) {
        unknownRAM00DB_ = unknownRAM0E65_;
    }
    uint16_t stream = bus_.Read16(kROM_DATA_05AD04 + static_cast<uint32_t>(unknownRAM00DB_) * 2); // $02
    for (;;) { // CODE_05805B
        uint16_t command = bus_.Read16(kROM_DATA_05B557 + stream); // $04
        stream = static_cast<uint16_t>(stream + 2);
        scratchEF_ = static_cast<uint16_t>((command & 0x03F0) >> 4);
        scratchF1_ = static_cast<uint16_t>(command & 0x000F);
        uint16_t position = static_cast<uint16_t>((command & 0xE000) | ((command >> 1) & 0x0E00));
        scratchED_ = Swap16(position); // row/2 * $20 + column/2 * 2
        if ((scratchED_ & 0x00F0) == 0x00E0) {
            // A side command in the escape row.
            if (scratchEF_ == 0x003F) {
                unknownRAM0EC0_ = static_cast<uint16_t>(unknownRAM0EC0_ + 2);
                bus_.Write16(kRAM_Layer2BGData + Swap16(unknownRAM0EC0_), 0xFFFF);
                GenerateLayer2Map16();
                return;
            }
            Layer2SideCommand(scratchEF_); // CODE_058F19
            continue;
        }
        // CODE_0580B3
        scratchEB_ = static_cast<uint16_t>(Swap16(unknownRAM0EC0_) + scratchED_);
        if (scratchEF_ >= 0x0010) {
            Layer2ModifyCaveBG(); // CODE_058E85
            continue;
        }
        // CODE_0580C9: dispatch through the area's handler list.
        const HandlerTable& table = kHandlerTableByArea[unknownRAM00DB_ < 34 ? unknownRAM00DB_ : 0];
        L2 handler = scratchEF_ < table.count ? table.entries[scratchEF_] : L2::None;
        Layer2Object(handler);
    }
}

void Game::Layer2SideCommand(uint16_t id) {
    // CODE_058F19 -> DATA_058F25.
    switch (id) {
        case 0x00: // CODE_0590B6: next screen
            ++unknownRAM0EC0_;
            break;
        case 0x01: { // CODE_0590BA: the sky gradient (parameter 1 = Layer 3 cloud mode, 2 = none)
            uint8_t a = static_cast<uint8_t>(scratchF1_);
            if (a == 0x02) {
                a = 0xFF;
            }
            if (a == 0x01) {
                unknownRAM0ED1_ = a;
            }
            InitializeGradientHDMA(a);
            break;
        }
        case 0x02: // CODE_0590D2: the underwater gradient
            InitializeGradientHDMA(0x02);
            break;
        case 0x03: { // CODE_0590E9: rows 13-15 from two 16-bit patterns, in every screen
            uint16_t x = 0x00D0;
            uint16_t a = bus_.Read16(kROM_DATA_0590DD + scratchF1_);
            while (x != 0x00E0) {
                L2FillColumnAllScreens(x, a, true);
                ++x;
            }
            a = bus_.Read16(kROM_DATA_0590E3 + scratchF1_);
            while (x != 0x00F0) {
                L2FillColumnAllScreens(x, a, true);
                ++x;
            }
            L2FillColumnAllScreens(x, 0x0050, true);
            break;
        }
        case 0x04: // CODE_05910D: upload tileset $00-$0F
            unknownRAM0099_ = static_cast<uint8_t>(scratchF1_);
            UploadTilesetGraphics();
            break;
        case 0x05: { // CODE_059099: the top two rows
            uint8_t a = (currentLevelType_ == 0x02) ? 0x00 : 0x5F;
            for (uint16_t x = 0; x != 0x0020; ++x) {
                L2FillColumnAllScreens(x, a, false);
            }
            break;
        }
        case 0x06: { // CODE_05905F: a 2x2 pattern over the first eight screens
            uint16_t x = 0;
            do {
                SetL2Cell(x, bus_.Read8(kROM_DATA_05905B + 0));
                SetL2Cell(x + 1, bus_.Read8(kROM_DATA_05905B + 1));
                SetL2Cell(x + 0x10, bus_.Read8(kROM_DATA_05905B + 2));
                SetL2Cell(x + 0x11, bus_.Read8(kROM_DATA_05905B + 3));
                x = static_cast<uint16_t>(x + 2);
                if ((x & 0x0F) == 0) {
                    x = static_cast<uint16_t>(x + 0x0010);
                }
            } while (x != 0x0800);
            break;
        }
        case 0x07: { // CODE_05903D: rows 0-1 = $02, row 2 = $01, in every screen
            uint16_t x = 0;
            while (x != 0x0020) {
                L2FillColumnAllScreens(x, 0x0202, true);
                x = static_cast<uint16_t>(x + 2);
            }
            while (x != 0x0030) {
                L2FillColumnAllScreens(x, 0x0101, true);
                x = static_cast<uint16_t>(x + 2);
            }
            break;
        }
        case 0x08: // CODE_059004
            Layer2Object(L2::C059004);
            break;
        case 0x09: // CODE_058FFA: turn on the Layer 3 background
            enableLayer3BGFlag_ = static_cast<uint8_t>(scratchF1_);
            break;
        case 0x0A: { // CODE_058F97: brick columns from row 10 on six screens
            scratch00E4_ = 0;
            do {
                uint16_t x = static_cast<uint16_t>((static_cast<uint16_t>(scratch00E4_) << 8) + 0x00A0);
                uint16_t y = 0;
                do { // CODE_058FA9
                    SetL2Cell(x, bus_.Read8(kROM_DATA_058F87 + y));
                    if ((x & 0x01) == 0) {
                        SetL2Cell(x + 0x10, 0x0C);
                        SetL2Cell(x + 0x30, 0x0C);
                        SetL2Cell(x + 0x50, 0x0C);
                        SetL2Cell(x + 0x20, 0x10);
                        SetL2Cell(x + 0x40, 0x10);
                    } else {
                        SetL2Cell(x + 0x10, 0x0D);
                        SetL2Cell(x + 0x30, 0x0D);
                        SetL2Cell(x + 0x50, 0x0D);
                        SetL2Cell(x + 0x20, 0x11);
                        SetL2Cell(x + 0x40, 0x11);
                    }
                    ++x;
                    ++y;
                } while ((y & 0x0F) != 0);
                ++scratch00E4_;
            } while (scratch00E4_ != 0x06);
            break;
        }
        case 0x0B: // CODE_059116: upload tileset $10-$1F
            unknownRAM0099_ = static_cast<uint8_t>(scratchF1_ | 0x0010);
            UploadTilesetGraphics();
            break;
        case 0x0C: { // CODE_058F6F: sand rows 13-15 on every screen
            uint16_t x = 0x00D0;
            for (uint16_t y = 0; y != 0x0030; ++y) {
                L2FillColumnAllScreens(x, bus_.Read8(kROM_DATA_058F3F + y), false);
                ++x;
            }
            break;
        }
        default:
            break; // beyond DATA_058F25: the data never does this
    }
}

void Game::Layer2ModifyCaveBG() {
    // CODE_058E85: object ids $10+ index the level type's 4-byte quads
    // (DATA_058DF9 -> DATA_058E01/49/55/85), laid down every two columns.
    //
    // CODE_058EAB is the LOOP label and the `LDA $EF / SBC #$0010 / ASL /
    // ASL / TAY` sits inside it, so Y is re-derived from the object id on
    // every iteration and each column lays down the SAME quad. Hoisting
    // that out -- leaving the three INYs to carry Y forward -- advanced
    // the pointer by 3 per column, so every column after the first read a
    // drifting, wrong quad and long runs walked off into unrelated data.
    // That is what punched holes through the underwater rock formations.
    uint32_t pointer = 0x050000u | bus_.Read16(kROM_DATA_058DF9 + static_cast<uint32_t>(currentLevelType_ & 0x03) * 2);
    uint16_t x = scratchEB_;
    if (currentLevelType_ < 0x02) {
        x = static_cast<uint16_t>(x + 0x0010);
    }
    do { // CODE_058EAB
        const uint16_t y = static_cast<uint16_t>((scratchEF_ - 0x0010) << 2);
        SetL2Cell(x + 0x20, bus_.Read8(pointer + y));
        SetL2Cell(x + 0x21, bus_.Read8(pointer + y + 1));
        SetL2Cell(x + 0x30, bus_.Read8(pointer + y + 2));
        SetL2Cell(x + 0x31, bus_.Read8(pointer + y + 3));
        x = static_cast<uint16_t>(x + 2);
        --scratchF1_;
    } while (!(scratchF1_ & 0x8000));
}

// A run table walker shared by the castle/hill handlers: bytes from
// `table`+y into cells from x, 0 = skip, $FE = next row (from the row
// start in $E2), $FF = end. `onNextRow` handles the $FE case's row step
// (it differs per handler) and returns false to stop.
template <typename NextRow, typename Transform>
void Game::L2WalkRuns(uint32_t table, uint16_t y, uint16_t x, NextRow onNextRow, Transform transform) {
    scratchE2_ = x;
    for (;;) {
        uint8_t v = bus_.Read8(table + y);
        if (v == 0xFF) {
            return;
        }
        if (v == 0xFE) {
            ++y;
            if (!onNextRow(x)) {
                return;
            }
            continue;
        }
        if (v != 0) {
            SetL2Cell(x, transform(v, x));
        }
        ++y;
        L2NextCell(x);
    }
}

uint8_t Game::L2TransformHillTile(uint8_t v, uint16_t x) {
    // CODE_058874: some hill run tiles depend on what is already in the
    // cell (overlaps between hills and trees).
    scratch00E4_ = v;
    uint8_t u = L2Cell(x);
    switch (v) {
        case 0x12: // CODE_0588CB
            if (u == 0) return v;
            if (u == 0x18) return 0x02;
            if (u == 0x06) return 0x11;
            if (u == 0x16) return 0x01;
            if (u == 0x05) return 0x62;
            return 0x10;
        case 0x03: // CODE_0588F8
            return u != 0 ? 0x36 : v;
        case 0x04: // CODE_058905
            if (u == 0) return v;
            return (u == 0x12) ? 0x14 : 0x37;
        case 0x05: // CODE_05891A
            if (u == 0) return v;
            return (u == 0x13) ? 0x15 : 0x38;
        case 0x18: // CODE_05892F
            if (u == 0) return v;
            return (u == 0x16 || u == 0x13) ? 0x1E : 0x1D;
        case 0x07: // CODE_05894C
            if (u == 0) return v;
            if (u == 0x16) return 0x0E;
            if (u == 0x04) return 0x70;
            if (u == 0x0B) return 0x90;
            return 0x49;
        default:
            return v;
    }
}

void Game::Layer2Object(L2 handler) {
    auto read = [&](uint32_t address) { return bus_.Read8(address); };
    auto nextRowPlain = [&](uint16_t& x) { // CODE_058624 / CODE_058684: next row from the row start
        scratchE2_ = static_cast<uint16_t>(scratchE2_ + 0x0010);
        x = scratchE2_;
        return true;
    };
    auto identity = [](uint8_t v, uint16_t) { return v; };

    switch (handler) {
        case L2::None:
            break;

        // ----- goomba pillars (DATA_058125) -----
        case L2::C0581F5: { // sand column
            uint16_t y = scratchF1_;
            uint16_t x = scratchEB_;
            for (uint32_t i = 0; i < 5; ++i) {
                SetL2Cell(x + static_cast<int32_t>(i * 0x10), read(kROM_DATA_0581E1 + y + i));
            }
            break;
        }
        case L2::C05823F:
        case L2::C058244: { // a pillar (two variants of DATA_058223)
            uint16_t y = (handler == L2::C05823F) ? 0x000E : 0x0000;
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 1);
            const uint32_t t = kROM_DATA_058223 + y;
            SetL2Cell(x, read(t + 0));
            SetL2Cell(x + 1, read(t + 1));
            SetL2Cell(x + 0x10, read(t + 2));
            SetL2Cell(x + 0x11, read(t + 3));
            SetL2Cell(x + 0x20, read(t + 6));
            SetL2Cell(x + 0x21, read(t + 7));
            scratch00E4_ = 0x30;
            scratch00E5_ = 0;
            for (;;) { // CODE_05827C
                x = static_cast<uint16_t>(x + (scratch00E4_ | (scratch00E5_ << 8)));
                if ((x & 0xFF) >= 0xD0) {
                    // CODE_0582AD: the base
                    SetL2Cell(x, read(t + 8));
                    SetL2Cell(x + 1, read(t + 9));
                    SetL2Cell(x + 0x10, read(t + 0xA));
                    SetL2Cell(x + 0x11, read(t + 0xB));
                    SetL2Cell(x + 0x20, read(t + 0xC));
                    SetL2Cell(x + 0x21, read(t + 0xD));
                    break;
                }
                SetL2Cell(x, read(t + 4));
                SetL2Cell(x + 1, read(t + 5));
                SetL2Cell(x + 0x10, read(t + 6));
                SetL2Cell(x + 0x11, read(t + 7));
                scratch00E4_ = 0x20;
                scratch00E5_ = 0;
            }
            break;
        }

        // ----- underwater ruins (DATA_05812B) -----
        case L2::C0582E2: {
            uint16_t y = bus_.Read16(kROM_DATA_0582DC + scratchF1_ * 2);
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 0x0010);
            for (;;) { // CODE_0582F3
                uint8_t v = read(kROM_DATA_05B494 + y);
                if (v == 0xFF) {
                    break;
                }
                SetL2Cell(x, v);
                ++y;
                ++x;
            }
            break;
        }

        // ----- waterfalls (DATA_0581DF) -----
        case L2::C058307: {
            uint16_t x = scratchEB_;
            scratchE6_ = static_cast<uint8_t>(scratchF1_);
            scratchE8_ = 0;
            auto column = [&](uint8_t side, uint8_t top) {
                SetL2Cell(x, 0x09);
                SetL2Cell(x + 0x10, side);
                SetL2Cell(x + 0x30, side);
                SetL2Cell(x + 0x50, side);
                SetL2Cell(x + 0x20, top);
                SetL2Cell(x + 0x40, top);
                ++x;
                if ((x & 0x0F) == 0) {
                    x = static_cast<uint16_t>(x + 0x00F0);
                    ++scratchE8_;
                }
            };
            for (;;) { // CODE_058311
                column(0x0E, 0x12);
                --scratchE6_;
                if (scratchE6_ & 0x80) {
                    break;
                }
                column(0x0F, 0x13);
                --scratchE6_;
                if (scratchE6_ & 0x80) {
                    break;
                }
            }
            // CODE_05837F: the edges
            x = scratchEB_;
            uint8_t y = static_cast<uint8_t>(scratchF1_);
            if (y >= 0x04) {
                y = 0x04;
            }
            SetL2Cell(static_cast<int32_t>(x) - 1, read(kROM_DATA_0583B0 + y));
            if (scratchE8_ != 0) {
                x = static_cast<uint16_t>(x + 0x00F0);
            }
            x = static_cast<uint16_t>(x + scratchF1_);
            SetL2Cell(x + 1, read(kROM_DATA_0583B5 + y));
            break;
        }

        // ----- mushroom platforms (DATA_0581C7) -----
        case L2::C0583DB:
        case L2::C0583DD:
        case L2::C0583E7:
        case L2::C0583E9: { // a ledge run from DATA_0583BA
            if (handler == L2::C0583DB || handler == L2::C0583E7) {
                ++scratchEB_;
            }
            if (handler == L2::C0583DB || handler == L2::C0583DD) {
                scratchEB_ = static_cast<uint16_t>(scratchEB_ + 0x0010);
            }
            uint16_t x = scratchEB_;
            uint16_t y = scratchF1_;
            scratchF1_ = read(kROM_DATA_0583D1 + y);
            y = read(kROM_DATA_0583D6 + y);
            for (;;) { // CODE_0583FF
                SetL2Cell(x, read(kROM_DATA_0583BA + y));
                ++y;
                L2NextCell(x);
                uint8_t low = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1); // DEC.b $F1
                scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | low);
                if (low & 0x80) {
                    break;
                }
            }
            break;
        }
        case L2::C058424:
        case L2::C058426:
        case L2::C058430:
        case L2::C058432:
        case L2::C058437:
        case L2::C058439:
        case L2::C058443:
        case L2::C058445: { // a stalk
            if (handler == L2::C058424 || handler == L2::C058430 || handler == L2::C058437 || handler == L2::C058443) {
                ++scratchEB_;
            }
            if (handler == L2::C058424 || handler == L2::C058426 || handler == L2::C058437 || handler == L2::C058439) {
                scratchEB_ = static_cast<uint16_t>(scratchEB_ + 0x0010);
            }
            uint16_t y = (handler == L2::C058424 || handler == L2::C058426 || handler == L2::C058430 || handler == L2::C058432) ? 1 : 0;
            uint16_t x = scratchEB_;
            SetL2Cell(x, read(kROM_DATA_058420 + y));
            x = static_cast<uint16_t>(x + 0x0010);
            uint8_t count = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
            for (;;) { // CODE_05845F
                uint8_t v = L2Cell(x);
                uint8_t a;
                if (v == 0x0E) {
                    a = 0x0D;
                } else if (v == 0x02) {
                    a = 0x0B;
                } else {
                    a = read(kROM_DATA_058422 + y);
                }
                SetL2Cell(x, a);
                x = static_cast<uint16_t>(x + 0x0010);
                --count;
                if (count & 0x80) {
                    break;
                }
            }
            scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | count);
            break;
        }

        // ----- hills and trees (DATA_058149) -----
        case L2::C05848D: { // a tree line
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 0x0010);
            SetL2Cell(x + 0x30, 0x4E);
            SetL2Cell(x, L2Cell(x) != 0 ? 0x38 : 0x34);
            uint8_t v = L2Cell(x + 0x10);
            SetL2Cell(x + 0x10, (v != 0 && v != 0x12) ? 0x44 : 0x40);
            v = L2Cell(x + 0x20);
            SetL2Cell(x + 0x20, (v != 0 && v != 0x12) ? 0x4D : 0x4C);
            ++x;
            v = L2Cell(x);
            uint8_t a;
            if (v == 0 || v == 0x12) {
                a = 0x35;
            } else if (v == 0x18 || v == 0x07) {
                a = 0x36;
            } else if (v == 0x17) {
                a = 0x3D;
            } else {
                a = 0x39;
            }
            SetL2Cell(x, a);
            SetL2Cell(x + 0x10, 0x41);
            SetL2Cell(x + 0x20, 0x48);
            SetL2Cell(x + 0x30, 0x4E);
            ++x;
            for (;;) { // CODE_058510
                uint8_t low = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
                scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | low);
                if (low == 0) {
                    break;
                }
                v = L2Cell(x);
                if (v == 0 || v == 0x18) {
                    SetL2Cell(x, 0x36);
                    SetL2Cell(x + 1, 0x35);
                } else {
                    SetL2Cell(x, 0x3A);
                    SetL2Cell(x + 1, 0x39);
                }
                SetL2Cell(x + 0x10, 0x42);
                SetL2Cell(x + 0x11, 0x41);
                // CODE_05856F
                SetL2Cell(x + 0x20, 0x47);
                SetL2Cell(x + 0x21, 0x48);
                SetL2Cell(x + 0x30, 0x4E);
                SetL2Cell(x + 0x31, 0x4E);
                x = static_cast<uint16_t>(x + 2);
                if ((x & 0x0F) == 0) {
                    x = static_cast<uint16_t>(x + 0x00F0);
                }
            }
            // CODE_058599: the right end
            SetL2Cell(x + 0x10, 0x42);
            SetL2Cell(x + 0x20, 0x47);
            SetL2Cell(x + 0x30, 0x4E);
            SetL2Cell(x + 0x31, 0x4E);
            if (L2Cell(x) == 0) {
                SetL2Cell(x, 0x36);
                SetL2Cell(x + 1, 0x37);
                SetL2Cell(x + 0x11, 0x43);
                SetL2Cell(x + 0x21, 0x49);
            } else {
                SetL2Cell(x, 0x3A);
                SetL2Cell(x + 1, 0x3B);
                SetL2Cell(x + 0x11, 0x45);
                SetL2Cell(x + 0x21, 0x4A);
            }
            break;
        }
        case L2::C0586E9: { // a 2x2 quad from DATA_0591E4
            --scratchEF_;
            uint16_t y = static_cast<uint16_t>((((scratchEF_ & 0x0003) << 4) | scratchF1_) << 2);
            uint16_t x = scratchEB_;
            SetL2Cell(x, read(kROM_DATA_0591E4 + y));
            SetL2Cell(x + 1, read(kROM_DATA_0591E4 + y + 1));
            SetL2Cell(x + 0x10, read(kROM_DATA_0591E4 + y + 2));
            SetL2Cell(x + 0x11, read(kROM_DATA_0591E4 + y + 3));
            break;
        }
        case L2::C0587EA:
        case L2::C0587F4:
        case L2::C058800:
        case L2::C05880C:
        case L2::C058818:
        case L2::C058824:
        case L2::C05882C:
        case L2::C058838:
        case L2::C05883A:
        case L2::C058843:
        case L2::C058845: { // hill runs from DATA_05B1A5
            uint16_t y = 0;
            uint16_t x;
            switch (handler) {
                case L2::C0587EA: y = bus_.Read16(kROM_DATA_0587DC + 0x0); x = static_cast<uint16_t>(scratchEB_ + 2); break;
                case L2::C0587F4: y = bus_.Read16(kROM_DATA_0587DC + 0x2); x = static_cast<uint16_t>(scratchEB_ + 0x12); break;
                case L2::C058800: y = bus_.Read16(kROM_DATA_0587DC + 0x4); x = static_cast<uint16_t>(scratchEB_ + 1); break;
                case L2::C05880C: y = bus_.Read16(kROM_DATA_0587DC + 0x6); x = static_cast<uint16_t>(scratchEB_ + 0x11); break;
                case L2::C058818: y = bus_.Read16(kROM_DATA_0587DC + 0x8); x = static_cast<uint16_t>(scratchEB_ + 0x20); break;
                case L2::C058824: y = bus_.Read16(kROM_DATA_0587DC + 0xA); x = static_cast<uint16_t>(scratchEB_ + 1); break;
                case L2::C05882C: y = bus_.Read16(kROM_DATA_0587DC + 0xC); x = static_cast<uint16_t>(scratchEB_ + 0x12); break;
                case L2::C058838: ++scratchEB_; [[fallthrough]];
                case L2::C05883A: x = static_cast<uint16_t>(scratchEB_ + 0x10); break;
                case L2::C058843: ++scratchEB_; [[fallthrough]];
                default: x = scratchEB_; break;
            }
            // CODE_05884A, with CODE_0588A1's row step: next row, one
            // column left; done when the row wraps into the next screen.
            auto nextRow = [&](uint16_t& xx) {
                uint16_t a = static_cast<uint16_t>(scratchE2_ + 0x0010);
                xx = a;
                if ((a & 0x00F0) == 0) {
                    return false;
                }
                --xx;
                if ((xx & 0x000F) == 0x000F) {
                    xx = static_cast<uint16_t>(xx - 0x00F0);
                }
                scratchE2_ = xx;
                return true;
            };
            L2WalkRuns(kROM_DATA_05B1A5, y, x, nextRow, [&](uint8_t v, uint16_t xx) { return L2TransformHillTile(v, xx); });
            break;
        }
        case L2::C058995: { // DATA_058971: a 6x6 block from row +2
            uint16_t x = scratchEB_;
            for (uint16_t y = 0; y != 0x0024; y = static_cast<uint16_t>(y + 6)) {
                for (uint32_t i = 0; i < 6; ++i) {
                    SetL2Cell(x + 0x20 + static_cast<int32_t>(i), read(kROM_DATA_058971 + y + i));
                }
                x = static_cast<uint16_t>(x + 0x0010);
            }
            break;
        }

        // ----- underground (DATA_058169) -----
        case L2::C0589E0: {
            uint16_t x = scratchEB_;
            do {
                SetL2Cell(x + 0x20, 0x09);
                SetL2Cell(x + 0x21, 0x0B);
                x = static_cast<uint16_t>(x + 2);
                --scratchF1_;
            } while (!(scratchF1_ & 0x8000));
            break;
        }
        case L2::C0589FD: {
            uint16_t x = scratchEB_;
            do {
                SetL2Cell(x + 0x20, L2Cell(x + 0x20) == 0x09 ? 0x0A : 0x04);
                SetL2Cell(x + 0x30, 0x01);
                x = static_cast<uint16_t>(x + 0x0020);
                --scratchF1_;
            } while (!(scratchF1_ & 0x8000));
            break;
        }
        case L2::C058A2E: {
            uint16_t x = scratchEB_;
            do {
                SetL2Cell(x + 0x21, L2Cell(x + 0x21) == 0x0B ? 0x0A : 0x04);
                SetL2Cell(x + 0x31, 0x01);
                x = static_cast<uint16_t>(x + 0x0020);
                --scratchF1_;
            } while (!(scratchF1_ & 0x8000));
            break;
        }

        // ----- final castle (DATA_05816F) -----
        case L2::C0585EC:
        case L2::C0585EE: {
            if (handler == L2::C0585EC) {
                ++scratchEB_;
            }
            uint16_t x = scratchEB_;
            uint16_t y = bus_.Read16(kROM_DATA_05878A + scratchEF_ * 2);
            L2WalkRuns(kROM_DATA_05B323, y, x, nextRowPlain, identity);
            break;
        }

        // ----- castle wall (DATA_05812D) -----
        case L2::C058639:
        case L2::C058643:
        case L2::C05864C:
        case L2::C05864E: {
            uint16_t x;
            if (handler == L2::C058639) {
                x = static_cast<uint16_t>(scratchEB_ + 0x0011);
            } else if (handler == L2::C058643) {
                x = static_cast<uint16_t>(scratchEB_ + 0x0010);
            } else {
                if (handler == L2::C05864C) {
                    ++scratchEB_;
                }
                x = scratchEB_;
            }
            uint16_t y = bus_.Read16(kROM_DATA_0587AA + scratchEF_ * 2);
            L2WalkRuns(kROM_DATA_05B3E2, y, x, nextRowPlain, identity);
            break;
        }
        case L2::C059004: { // CODE_059004: rows 8-14 of every screen
            uint16_t x = 0x0080;
            for (;;) {
                SetL2Cell16(x, 0x0403);
                for (int32_t off = 0x10; off <= 0x60; off += 0x10) {
                    SetL2Cell16(x + off, 0x0909);
                }
                x = static_cast<uint16_t>(x + 2);
                if ((x & 0x000F) != 0) {
                    continue;
                }
                x = static_cast<uint16_t>(x + 0x00F0);
                if (x >= 0x1000) {
                    break;
                }
            }
            break;
        }

        // ----- castle interior (DATA_05818F) -----
        case L2::C058B51: { // DATA_058B4D/4F columns
            uint16_t x = scratchEB_;
            uint16_t y = scratchEF_;
            do {
                SetL2Cell(x + 0x20, read(kROM_DATA_058B4D + y));
                SetL2Cell(x + 0x21, read(kROM_DATA_058B4F + y));
                x = static_cast<uint16_t>(x + 0x0010);
                uint8_t low = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
                scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | low);
                if (low & 0x80) {
                    break;
                }
            } while (true);
            break;
        }
        case L2::C058B8F: {
            const uint32_t t = kROM_DATA_058B7A;
            uint16_t x = scratchEB_;
            for (;;) { // CODE_058B93
                bool big = false;
                if ((x & 0xF0) != 0) {
                    if (L2Cell(x + 0x20) == 0x0C) {
                        big = true;
                    } else {
                        SetL2Cell(x + 0x20, read(t + 0));
                        SetL2Cell(x + 0x21, read(t + 1));
                        SetL2Cell(x + 0x22, read(t + 2));
                    }
                } else {
                    SetL2Cell(x + 0x20, read(t + 6));
                    SetL2Cell(x + 0x21, read(t + 7));
                    SetL2Cell(x + 0x22, read(t + 8));
                }
                if (!big) {
                    SetL2Cell(x + 0x30, read(t + 3));
                    SetL2Cell(x + 0x31, read(t + 4));
                    SetL2Cell(x + 0x32, read(t + 5));
                } else {
                    // CODE_058BE3
                    SetL2Cell(x + 0x20, read(t + 0x9));
                    SetL2Cell(x + 0x21, read(t + 0xA));
                    SetL2Cell(x + 0x22, read(t + 0xB));
                    SetL2Cell(x + 0x30, read(t + 0xC));
                    SetL2Cell(x + 0x31, read(t + 0xD));
                    SetL2Cell(x + 0x32, read(t + 0xE));
                    SetL2Cell(x + 0x40, read(t + 0xF));
                    SetL2Cell(x + 0x41, read(t + 0x10));
                    SetL2Cell(x + 0x42, read(t + 0x11));
                    SetL2Cell(x + 0x50, read(t + 0x12));
                    SetL2Cell(x + 0x51, read(t + 0x13));
                    SetL2Cell(x + 0x52, read(t + 0x14));
                    x = static_cast<uint16_t>(x + 0x0020);
                    scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | static_cast<uint8_t>((scratchF1_ & 0xFF) - 1));
                }
                // CODE_058C43
                x = static_cast<uint16_t>(x + 0x0020);
                uint8_t low = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
                scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | low);
                if (low & 0x80) {
                    break;
                }
            }
            break;
        }
        case L2::C058C66: {
            const uint32_t t = kROM_DATA_058C5B;
            uint16_t x = scratchEB_;
            for (;;) { // CODE_058C6A
                if (L2Cell(x + 0x20) == 0x1F) {
                    SetL2Cell(x + 0x10, read(t + 3));
                    SetL2Cell(x + 0x11, read(t + 4));
                    SetL2Cell(x + 0x20, read(t + 5));
                    SetL2Cell(x + 0x21, read(t + 6));
                    SetL2Cell(x + 0x30, read(t + 7));
                    SetL2Cell(x + 0x31, read(t + 8));
                    SetL2Cell(x + 0x40, read(t + 9));
                    SetL2Cell(x + 0x41, read(t + 0xA));
                    ++x;
                    scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | static_cast<uint8_t>((scratchF1_ & 0xFF) - 1));
                } else {
                    SetL2Cell(x + 0x20, read(t + 0));
                    SetL2Cell(x + 0x30, read(t + 1));
                    SetL2Cell(x + 0x40, read(t + 2));
                }
                // CODE_058CC4
                ++x;
                uint8_t low = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
                scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | low);
                if (low & 0x80) {
                    break;
                }
            }
            break;
        }
        case L2::C058CE0: {
            const uint32_t t = kROM_DATA_058CD0;
            uint16_t x = scratchEB_;
            uint32_t base = (L2Cell(x + 0x20) == 0x0C) ? t : t + 8;
            SetL2Cell(x + 0x10, read(base + 0));
            SetL2Cell(x + 0x11, read(base + 1));
            SetL2Cell(x + 0x20, read(base + 2));
            SetL2Cell(x + 0x21, read(base + 3));
            SetL2Cell(x + 0x30, read(base + 4));
            SetL2Cell(x + 0x31, read(base + 5));
            SetL2Cell(x + 0x40, read(base + 6));
            SetL2Cell(x + 0x41, read(base + 7));
            // CODE_058D5E
            scratchF1_ = static_cast<uint16_t>(scratchF1_ - 3);
            scratchEB_ = static_cast<uint16_t>(scratchEB_ + 0x0030);
            scratchEF_ = 0x0001;
            Layer2Object(L2::C058B51);
            break;
        }
        case L2::C058D8A: { // DATA_058D76: a 5x4 block from row +2
            uint16_t x = scratchEB_;
            for (uint16_t y = 0; y != 0x0014; y = static_cast<uint16_t>(y + 4)) {
                for (uint32_t i = 0; i < 4; ++i) {
                    SetL2Cell(x + 0x20 + static_cast<int32_t>(i), read(kROM_DATA_058D76 + y + i));
                }
                x = static_cast<uint16_t>(x + 0x0010);
            }
            break;
        }
        case L2::C058B22: { // DATA_058B1A: four 2-wide rows from row +2
            uint16_t x = scratchEB_;
            for (uint16_t y = 0; y != 0x0008; y = static_cast<uint16_t>(y + 2)) {
                SetL2Cell(x + 0x20, read(kROM_DATA_058B1A + y));
                SetL2Cell(x + 0x21, read(kROM_DATA_058B1A + y + 1));
                x = static_cast<uint16_t>(x + 0x0010);
            }
            break;
        }
        case L2::C058A68: { // DATA_058A5F: a chain
            const uint32_t t = kROM_DATA_058A5F;
            uint16_t x = scratchEB_;
            scratchF1_ = 0x0006;
            SetL2Cell(x + 0x20, read(t + 0));
            SetL2Cell(x + 0x21, read(t + 1));
            do { // CODE_058A7F
                SetL2Cell(x + 0x30, read(t + 2));
                SetL2Cell(x + 0x31, read(t + 3));
                x = static_cast<uint16_t>(x + 0x0010);
                uint8_t low = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
                scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | low);
                if (low == 0) {
                    break;
                }
            } while (true);
            SetL2Cell(x + 0x30, read(t + 4));
            SetL2Cell(x + 0x31, read(t + 5));
            SetL2Cell(x + 0x40, read(t + 6));
            SetL2Cell(x + 0x41, read(t + 7));
            SetL2Cell(x + 0x42, read(t + 8));
            break;
        }
        case L2::C058AD5: { // CODE_058AC5's data: a 4x4 block, one row per screen row
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 1);
            scratch00E5_ = 0;
            uint16_t y = 0;
            do {
                for (uint32_t i = 0; i < 4; ++i) {
                    SetL2Cell(x + static_cast<int32_t>(i), read(kROM_DATA_058AC5 + y + i));
                }
                y = static_cast<uint16_t>(y + 4);
                x = static_cast<uint16_t>(x + 4 + 0x000C);
                ++scratch00E5_;
            } while (scratch00E5_ != 0x04);
            break;
        }
        case L2::C058DC5:
            SetL2Cell16(scratchEB_, 0x1B1A);
            break;
        case L2::C058DD1:
        case L2::C058DD3: {
            if (handler == L2::C058DD1) {
                ++scratchEB_;
            }
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 0x0010);
            SetL2Cell(x, 0x67);
            SetL2Cell(x + 1, 0x69);
            SetL2Cell(x + 0x10, 0x68);
            SetL2Cell(x + 0x11, 0x6A);
            break;
        }

        // ----- dotted hills (DATA_0581A7) -----
        case L2::C058699: {
            uint16_t x = scratchEB_;
            uint16_t y = bus_.Read16(kROM_DATA_0587BE + scratchEF_ * 2);
            auto nextRow = [&](uint16_t& xx) { // CODE_0586CC: stop at the last row
                scratchE2_ = static_cast<uint16_t>(scratchE2_ + 0x0010);
                xx = scratchE2_;
                return (xx & 0x00F0) != 0x00F0;
            };
            L2WalkRuns(kROM_DATA_05AD48, y, x, nextRow, identity);
            break;
        }

        // ----- the glitched water set (DATA_058141) -----
        case L2::C058724:
        case L2::C058726: {
            if (handler == L2::C058724) {
                ++scratchEB_;
            }
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 0x0020);
            SetL2Cell(x, read(kROM_DATA_05871E + 0));
            SetL2Cell(x + 1, read(kROM_DATA_05871E + 1));
            SetL2Cell(x + 0x10, read(kROM_DATA_05871E + 2));
            SetL2Cell(x + 0x11, read(kROM_DATA_05871E + 3));
            SetL2Cell(x + 0x20, read(kROM_DATA_05871E + 4));
            SetL2Cell(x + 0x21, read(kROM_DATA_05871E + 5));
            break;
        }
        case L2::C05875E:
        case L2::C058760: {
            if (handler == L2::C05875E) {
                ++scratchEB_;
            }
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 0x0020);
            SetL2Cell(x + 0x10, read(kROM_DATA_05871E + 0));
            SetL2Cell(x + 0x11, read(kROM_DATA_05871E + 1));
            SetL2Cell(x + 0x20, read(kROM_DATA_05871E + 2));
            SetL2Cell(x + 0x21, read(kROM_DATA_05871E + 3));
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// SMB1_GenerateLayer2Map16 (line 29399): cells -> tiles at $7E2000.
// ---------------------------------------------------------------------------

void Game::GenerateLayer2Map16() {
    uint8_t area = unknownRAM00DB_ < 34 ? unknownRAM00DB_ : 0;
    uint32_t table = 0x050000u | kLayer2Map16Tables[kLayer2Map16TableIndex[area] % 11]; // $00-$02
    uint32_t x = 0;
    for (uint32_t y = 0; y != 0x1000; ) { // CODE_05917F
        uint16_t cell = bus_.Read16(kRAM_Layer2BGData + y);
        if (cell == 0xFFFF) {
            break;
        }
        uint32_t entry = table + (static_cast<uint32_t>(cell & 0x00FF) << 3);
        bus_.Write16(kRAM_Layer2Map16Table + x, bus_.Read16(entry + 0));
        bus_.Write16(kRAM_Layer2Map16Table + x + 0x02, bus_.Read16(entry + 2));
        bus_.Write16(kRAM_Layer2Map16Table + x + 0x40, bus_.Read16(entry + 4));
        bus_.Write16(kRAM_Layer2Map16Table + x + 0x42, bus_.Read16(entry + 6));
        ++y;
        if ((y & 0x000F) == 0) {
            x += 0x0040; // skip the row of bottom tiles
        }
        x += 4;
    }
}

// ---------------------------------------------------------------------------
// The tile-column producer: CODE_049B96 sets up the column pointers for
// the current Layer 2 position, CODE_049B35 (from the level pipeline)
// advances them, CODE_049BBC emits 4 (castles: 8) tile columns into the
// $7F0002 queue.
// ---------------------------------------------------------------------------

void Game::ResetLayer2ColumnQueue() {
    // CODE_049B96.
    unknownRAM0EF7_ = static_cast<uint8_t>((layer2XPosLo_ & 0xF0) >> 2);
    layer2Column00_ = static_cast<uint8_t>(unknownRAM0EF7_ >> 1);
    unknownRAM0EF8_ = static_cast<uint8_t>(layer2XPosHi_ << 3);
    layer2Column01_ = (layer2XPosHi_ & 0x01) ? 0x14 : 0x10;
}

void Game::BufferLayer2Column() {
    // CODE_049B35 (line 21860): the pipeline's trigger, 32 (castles: 64)
    // pixels ahead of the Layer 2 position.
    uint8_t ahead = 0x20;
    if (unknownRAM00BA_ == 0x03) {
        ahead = static_cast<uint8_t>(ahead << 1);
    }
    uint8_t a = static_cast<uint8_t>((layer2XPosLo_ + ahead) & 0xF0);
    a = static_cast<uint8_t>(a >> 2);
    unknownRAM0EF7_ = a;
    a = static_cast<uint8_t>(a >> 1);
    layer2Column00_ = a;
    if (a != 0) {
        layer2Column01_ = (layer2XPosHi_ & 0x01) ? 0x10 : 0x14;
    } else if (unknownRAM0EF6_ != 0) {
        unknownRAM0EF6_ = 0;
        layer2Column01_ = 0x14;
    } else {
        unknownRAM0EF6_ = 0x10;
        layer2Column01_ = 0x10;
    }
    a = static_cast<uint8_t>(layer2XPosHi_ & 0x0F);
    if (layer2Column00_ == 0) {
        ++a;
    }
    ++a;
    unknownRAM0EF8_ = static_cast<uint8_t>(a << 3);
    EmitLayer2Columns();
}

void Game::EmitLayer2Columns() {
    // SOUP_L2_EMIT=1: watch the producer itself rather than its output.
    //
    // Each call emits a fixed run of tile columns starting wherever the
    // caller's `(layer2XPos + $20) & $F0` landed, so consecutive calls are
    // supposed to tile exactly: this call's first column must be the last
    // call's last column plus one. A gap means columns nobody will ever go
    // back and write -- they keep the loader's $1024 fill and draw as a
    // blank vertical band through whatever Layer 2 scenery belonged there.
    //
    // This catches the defect at the instant it is created, which the
    // VRAM-side --l2check cannot: that one only sees the 33 columns
    // currently on screen, only while gameplay is running, and only if a
    // scripted run happens to reach the spot. The bug has only ever been
    // reproduced in continuous play.
    {
        static const bool watch = std::getenv("SOUP_L2_EMIT") != nullptr;
        if (watch) {
            const uint16_t m16 =
                static_cast<uint16_t>(unknownRAM0EF7_ | (unknownRAM0EF8_ << 8));
            const int firstCol = (m16 >> 11) * 32 + ((m16 & 0x07FF) >> 1);
            const int count = (unknownRAM00BA_ == 0x03) ? 8 : 4;
            static int previousEnd = -1;
            const char* verdict = "";
            if (previousEnd >= 0 && firstCol != previousEnd + 1) {
                verdict = (firstCol > previousEnd + 1) ? "  <<<< GAP" : "  (overlap)";
            }
            std::fprintf(stderr,
                         "L2EMIT x=%02X%02X cols %d..%d (prev end %d)%s\n",
                         layer2XPosHi_, layer2XPosLo_, firstCol, firstCol + count - 1,
                         previousEnd, verdict);
            std::fflush(stderr);
            previousEnd = firstCol + count - 1;
        }
    }
    // CODE_049BBC (line 21963).
    unknownRAM0EFA_ = 0x0004;
    if (unknownRAM00BA_ == 0x03) {
        unknownRAM0EFA_ = static_cast<uint16_t>(unknownRAM0EFA_ << 1);
    }
    uint16_t address = static_cast<uint16_t>(layer2Column00_ | (layer2Column01_ << 8)); // $00 (16-bit)
    uint16_t y = bus_.Read16(kLayer1TilemapQueue);
    do { // CODE_049BD6
        if (address & 0x0020) {
            address = static_cast<uint16_t>((address + 0x0400) & 0x1400);
        }
        bus_.Write16(kLayer1TilemapQueue + 2 + y, static_cast<uint16_t>(address - 0x0800));
        uint16_t map16 = static_cast<uint16_t>(unknownRAM0EF7_ | (unknownRAM0EF8_ << 8));
        if (map16 & 0x0040) {
            map16 = static_cast<uint16_t>((map16 + 0x0800) & 0xFF00);
            unknownRAM0EF7_ = static_cast<uint8_t>(map16 & 0xFF);
            unknownRAM0EF8_ = static_cast<uint8_t>(map16 >> 8);
        }
        uint16_t x = map16; // $04
        for (int i = 0x20; i >= 0; --i) { // CODE_049C13: 33 words
            bus_.Write16(kLayer1TilemapQueue + 4 + y, bus_.Read16(kRAM_Layer2Map16Table + x));
            y = static_cast<uint16_t>(y + 2);
            x = static_cast<uint16_t>(x + 0x0040);
        }
        bus_.Write16(kLayer1TilemapQueue + y, 0x0024); // the 32nd row is blank
        map16 = static_cast<uint16_t>((unknownRAM0EF7_ | (unknownRAM0EF8_ << 8)) + 2);
        unknownRAM0EF7_ = static_cast<uint8_t>(map16 & 0xFF);
        unknownRAM0EF8_ = static_cast<uint8_t>(map16 >> 8);
        ++address;
        --unknownRAM0EFA_;
    } while (unknownRAM0EFA_ != 0);
    layer2Column00_ = static_cast<uint8_t>(address & 0xFF);
    layer2Column01_ = static_cast<uint8_t>(address >> 8);
    bus_.Write16(kLayer1TilemapQueue, y);
    bus_.Write16(kLayer1TilemapQueue + 2 + y, 0xFFFF);
    layer1QueuePendingFlag_ = 0x01;
}

} // namespace Games::SMB1
