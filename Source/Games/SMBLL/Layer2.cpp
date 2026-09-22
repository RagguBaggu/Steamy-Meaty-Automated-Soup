#include <cstdio>
#include <cstdlib>

#include "Games/SMBLL/Game.h"

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

// The Layer 2 background: CODE_0F8000's interpreter turns the area's
// command stream (DATA_0FB6A1.., one word per object: row/2 in bits
// 13-15, column/2 in bits 10-12, object id in bits 4-9, a parameter in
// bits 0-3) into a cell map at $7ED000 -- **19** screens of 16 rows x 16
// cells, $100 bytes each, cell = Map16 number; then CODE_0F91CF expands
// the cells through the area type's Map16 table into the 32-tile-wide
// tilemap at $7E2000 ($800 bytes per screen), and CODE_0E9A06 emits tile
// columns from it into the $7F0002 queue that SMBLL_VBlankRoutine DMAs
// into BG2. Every address here is in bank $0E or in bank $0F below
// $0FE475, so the shift map leaves them all unshifted.
//
// Seeded from Source/Games/SMB1/Layer2.cpp per docs/SMBLL_PORT_PLAN.md
// 6.1. This is the most-identical file in the game: `align.py --file
// Layer2.cpp` matches 57 object handlers one-to-one with SMB1's and
// classes **56 of them identical**, so almost all of the work is address
// retargeting. Each of the seven real deltas is marked DELTA below.
//
// **The label renames were not done by eye.** The handler names came out
// of the aligner's own pairing, the data labels out of a single pass of
// `--refs` over every matched routine, and the inner comment labels out
// of a positional pairing of each routine pair's bodies; the six it could
// not place sit on a routine boundary and were read out of the listing
// instead. The two tables the interpreter is steered by (DATA_0F923C and
// DATA_0F92CC) were byte-checked against rom/.
//
// The interpreter's ~30 inline tables sit between its handlers, so they
// are mapped as one region (SMBLL_Layer2InterpreterTables) and read at
// their label addresses rather than transcribed; the code-pointer tables
// (DATA_0F810A and the per-area handler lists) are transcribed as enums.
// Its direct-page scratch ($E2-$F2) is mirrored by the scratchXX_
// members so the RAM map stays comparable with Mesen.

namespace Games::SMBLL {

// The object handlers, named after their CODE_ labels.
enum class Layer2Handler : uint8_t {
    None,
    C0F82B4, C0F82B9, C0F826A,                                    // DATA_0F819A goomba pillars
    C0F8357,                                                      // DATA_0F81A0 underwater ruins
    C0F90A0, C0F86C3, C0F86C1, C0F86B8, C0F86AE,                  // DATA_0F81A2 castle wall
    C0F8799, C0F879B, C0F87D3, C0F87D5,                           // DATA_0F81B6 (glitched water)
    C0F8A0A, C0F875E, C0F88BA, C0F88B8, C0F88AF, C0F88AD,         // DATA_0F81BE hills
    C0F885F, C0F8869, C0F8875, C0F8881, C0F888D, C0F8899, C0F88A1, C0F8502,
    C0F8A78, C0F8A95, C0F8AC6,                                    // DATA_0F81DE underground
    C0F8663, C0F8661,                                             // DATA_0F81E4 final castle
    C0F8BE9, C0F8C27, C0F8CFE, C0F8D78, C0F8E22, C0F8BBA, C0F8B00, C0F8B6D, C0F8E6B, C0F8E69, C0F8E5D, // DATA_0F8204 castle
    C0F870E,                                                      // DATA_0F821C dotted hills
    C0F84BA, C0F84B8, C0F84AE, C0F84AC, C0F84A7, C0F84A5, C0F849B, C0F8499, // DATA_0F823C mushrooms
    C0F845E, C0F845C, C0F8452, C0F8450,
    C0F837C,                                                      // DATA_0F8254 waterfalls
};

namespace {

using L2 = Layer2Handler;

constexpr uint32_t kRAM_Layer2BGData = 0x7ED000;    // RAM_SMBLL_Global_Layer2BGData (cells)
constexpr uint32_t kRAM_Layer2Map16Table = 0x7E2000;// RAM_SMBLL_Global_Layer2Map16Table (tiles)

// Inline tables (SMBLL_Layer2InterpreterTables blob, $0F8256-$0F923C).
constexpr uint32_t kROM_DATA_0F8256 = 0x0F8256; // goomba-pillar sand columns (5 x 4)
constexpr uint32_t kROM_DATA_0F8298 = 0x0F8298; // goomba pillar tiles (14 x 2)
constexpr uint32_t kROM_DATA_0F8351 = 0x0F8351; // underwater ruins: 3 word offsets into DATA_0FB5DE
constexpr uint32_t kROM_DATA_0F8425 = 0x0F8425; // waterfall edge tiles (5)
constexpr uint32_t kROM_DATA_0F842A = 0x0F842A; // (5)
constexpr uint32_t kROM_DATA_0F842F = 0x0F842F; // mushroom ledge tiles (23)
constexpr uint32_t kROM_DATA_0F8446 = 0x0F8446; // mushroom ledge run lengths (5)
constexpr uint32_t kROM_DATA_0F844B = 0x0F844B; // mushroom ledge run starts (5)
constexpr uint32_t kROM_DATA_0F8495 = 0x0F8495; // mushroom stalk top tiles (2)
constexpr uint32_t kROM_DATA_0F8497 = 0x0F8497; // mushroom stalk tiles (2)
constexpr uint32_t kROM_DATA_0F8793 = 0x0F8793; // (6)
constexpr uint32_t kROM_DATA_0F87FF = 0x0F87FF; // final castle: 16 word offsets into DATA_0FB46D
constexpr uint32_t kROM_DATA_0F881F = 0x0F881F; // castle wall: 10 word offsets into DATA_0FB52C
constexpr uint32_t kROM_DATA_0F8833 = 0x0F8833; // dotted hills: 15 word offsets into DATA_0FAE92
constexpr uint32_t kROM_DATA_0F8851 = 0x0F8851; // hills: 7 word offsets into DATA_0FB2EF
constexpr uint32_t kROM_DATA_0F89E6 = 0x0F89E6; // (6 x 6)
constexpr uint32_t kROM_DATA_0F8AF7 = 0x0F8AF7; // (9)
constexpr uint32_t kROM_DATA_0F8B5D = 0x0F8B5D; // a 4x4 block (16); SMB1 labels its copy CODE_058AC5
constexpr uint32_t kROM_DATA_0F8BB2 = 0x0F8BB2; // (8)
constexpr uint32_t kROM_DATA_0F8BE5 = 0x0F8BE5; // (2)
constexpr uint32_t kROM_DATA_0F8BE7 = 0x0F8BE7; // (2)
constexpr uint32_t kROM_DATA_0F8C12 = 0x0F8C12; // (21)
constexpr uint32_t kROM_DATA_0F8CF3 = 0x0F8CF3; // (11)
constexpr uint32_t kROM_DATA_0F8D68 = 0x0F8D68; // (16)
constexpr uint32_t kROM_DATA_0F8E0E = 0x0F8E0E; // (20)
constexpr uint32_t kROM_DATA_0F8E91 = 0x0F8E91; // cave-BG modifier: 4 word pointers (bank $0F) by level type
constexpr uint32_t kROM_DATA_0F8FDB = 0x0F8FDB; // sand rows (3 x 16)
constexpr uint32_t kROM_DATA_0F9023 = 0x0F9023; // (16)
constexpr uint32_t kROM_DATA_0F90F7 = 0x0F90F7; // (4)
constexpr uint32_t kROM_DATA_0F918A = 0x0F918A; // (6)
constexpr uint32_t kROM_DATA_0F9190 = 0x0F9190; // (6)
// The SMBLL_Layer2Tables blob ($0F92CC-$0FCC7D).
constexpr uint32_t kROM_DATA_0F92E2 = 0x0F92E2; // 12 x 16 tile quads
constexpr uint32_t kROM_DATA_0FAE02 = 0x0FAE02; // per area: word offset of its command stream into DATA_0FB6A1
constexpr uint32_t kROM_DATA_0FAE92 = 0x0FAE92; // dotted-hill runs
constexpr uint32_t kROM_DATA_0FB2EF = 0x0FB2EF; // hill runs
constexpr uint32_t kROM_DATA_0FB46D = 0x0FB46D; // final-castle runs
constexpr uint32_t kROM_DATA_0FB52C = 0x0FB52C; // castle-wall runs
constexpr uint32_t kROM_DATA_0FB5DE = 0x0FB5DE; // underwater-ruin runs
constexpr uint32_t kROM_DATA_0FB6A1 = 0x0FB6A1; // the command streams

// DATA_0F923C: area number -> Map16 table index (DATA_0F92CC). A word
// table whose high byte is always zero, kept as bytes the way SMB1's port
// keeps DATA_059122. **72 areas, not SMB1's 34** -- thirteen worlds.
// Byte-checked against rom/ at $0F923C.
constexpr uint8_t kLayer2Map16TableIndex[72] = {
    0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x05, 0x01, 0x01, 0x03, 0x03, 0x03, 0x05, 0x01, 0x08,
    0x04, 0x04, 0x04, 0x01, 0x08, 0x01, 0x01, 0x01, 0x08, 0x01, 0x08, 0x01, 0x0A, 0x04, 0x04, 0x04,
    0x01, 0x01, 0x08, 0x01, 0x07, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x0A, 0x01, 0x08, 0x04,
    0x04, 0x04, 0x01, 0x01, 0x06, 0x01, 0x01, 0x02, 0x02, 0x01, 0x02, 0x01, 0x02, 0x01, 0x00, 0x00,
    0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
};
// DATA_0F92CC: the 11 Map16 tables (bank $0F), 8 bytes per entry. Each is
// SMB1's counterpart plus $FE. Byte-checked against rom/ at $0F92CC.
constexpr uint16_t kLayer2Map16Tables[11] = {
    0x9B2A, 0x9D2A, 0xAD12, 0xA712, 0xA462, 0x982A, 0x9662, 0x95EA, 0x954A, 0xA5C2, 0x93A2,
};
// DATA_0E8E37: the per-area byte CODE_0E8F35 drops into $0F26 before the
// interpreter runs. SMB1's CODE_03AD23 has no table behind it -- this is a
// DELTA, and the reason GenerateLayer2Map opens with a call SMB1's does
// not have. Byte-checked against rom/ at $0E8E37.
constexpr uint8_t kAreaLayer2Variant[72] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x01,
    0x02, 0x02, 0x02, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x02, 0x02, 0x02,
    0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02,
    0x02, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x03, 0x00, 0x03, 0x00, 0x03, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
// The number of areas DATA_0F810A, DATA_0F923C and DATA_0E8E37 all cover.
constexpr uint8_t kAreaCount = 72;

struct HandlerTable {
    const L2* entries;
    uint8_t count;
};
constexpr L2 kTable_0F819A[3] = {L2::C0F82B4, L2::C0F82B9, L2::C0F826A};
constexpr L2 kTable_0F81A0[1] = {L2::C0F8357};
constexpr L2 kTable_0F81A2[10] = {L2::C0F90A0, L2::C0F86C3, L2::C0F86C1, L2::C0F86B8, L2::C0F86AE,
                                  L2::C0F86C3, L2::C0F86C3, L2::C0F86AE, L2::C0F86C1, L2::C0F86C3};
constexpr L2 kTable_0F81B6[4] = {L2::C0F8799, L2::C0F879B, L2::C0F87D3, L2::C0F87D5};
constexpr L2 kTable_0F81BE[16] = {L2::C0F8A0A, L2::C0F875E, L2::C0F875E, L2::C0F875E, L2::C0F88BA, L2::C0F88B8,
                                  L2::C0F88AF, L2::C0F88AD, L2::C0F885F, L2::C0F8869, L2::C0F8875, L2::C0F8881,
                                  L2::C0F888D, L2::C0F8899, L2::C0F88A1, L2::C0F8502};
constexpr L2 kTable_0F81DE[3] = {L2::C0F8A78, L2::C0F8A95, L2::C0F8AC6};
constexpr L2 kTable_0F81E4[16] = {L2::C0F8663, L2::C0F8661, L2::C0F8663, L2::C0F8661, L2::C0F8663, L2::C0F8661,
                                  L2::C0F8663, L2::C0F8661, L2::C0F8663, L2::C0F8661, L2::C0F8663, L2::C0F8661,
                                  L2::C0F8663, L2::C0F8661, L2::C0F8663, L2::C0F8661};
constexpr L2 kTable_0F8204[12] = {L2::C0F8BE9, L2::C0F8BE9, L2::C0F8C27, L2::C0F8CFE, L2::C0F8D78, L2::C0F8E22,
                                  L2::C0F8BBA, L2::C0F8B00, L2::C0F8B6D, L2::C0F8E6B, L2::C0F8E69, L2::C0F8E5D};
constexpr L2 kTable_0F821C[16] = {L2::C0F870E, L2::C0F870E, L2::C0F870E, L2::C0F870E, L2::C0F870E, L2::C0F870E,
                                  L2::C0F870E, L2::C0F870E, L2::C0F870E, L2::C0F870E, L2::C0F870E, L2::C0F870E,
                                  L2::C0F870E, L2::C0F870E, L2::C0F870E, L2::C0F870E};
constexpr L2 kTable_0F823C[12] = {L2::C0F84BA, L2::C0F84B8, L2::C0F84AE, L2::C0F84AC, L2::C0F84A7, L2::C0F84A5,
                                  L2::C0F849B, L2::C0F8499, L2::C0F845E, L2::C0F845C, L2::C0F8452, L2::C0F8450};
constexpr L2 kTable_0F8254[1] = {L2::C0F837C};
// DATA_0F810A: area number -> handler table. **72 entries against SMB1's
// 34**, and the tables themselves line up one-to-one with SMB1's, entry
// for entry -- so only this outer table is new work. Read out of the
// disassembly rather than extended from SMB1's shape, which is plan
// 6.3 item 11.
constexpr HandlerTable kHandlerTableByArea[kAreaCount] = {
    {kTable_0F8204, 12}, {kTable_0F8204, 12}, {kTable_0F8204, 12}, {kTable_0F8204, 12}, // $00-$03
    {kTable_0F8204, 12}, {kTable_0F8204, 12}, {kTable_0F8204, 12}, {kTable_0F81E4, 16}, // $04-$07
    {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F8204, 12}, {kTable_0F8204, 12}, // $08-$0B
    {kTable_0F8204, 12}, {kTable_0F81E4, 16}, {kTable_0F81BE, 16}, {kTable_0F8254, 1},  // $0C-$0F
    {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F821C, 16}, // $10-$13
    {kTable_0F8254, 1},  {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, // $14-$17
    {kTable_0F8254, 1},  {kTable_0F821C, 16}, {kTable_0F8254, 1},  {kTable_0F821C, 16}, // $18-$1B
    {kTable_0F819A, 3},  {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, // $1C-$1F
    {kTable_0F821C, 16}, {kTable_0F81BE, 16}, {kTable_0F8254, 1},  {kTable_0F821C, 16}, // $20-$23
    {kTable_0F823C, 12}, {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, // $24-$27
    {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, // $28-$2B
    {kTable_0F819A, 3},  {kTable_0F81BE, 16}, {kTable_0F8254, 1},  {kTable_0F81BE, 16}, // $2C-$2F
    {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F821C, 16}, {kTable_0F821C, 16}, // $30-$33
    {kTable_0F81A2, 10}, {kTable_0F81BE, 16}, {kTable_0F81BE, 16}, {kTable_0F81DE, 3},  // $34-$37
    {kTable_0F81DE, 3},  {kTable_0F81BE, 16}, {kTable_0F81DE, 3},  {kTable_0F81BE, 16}, // $38-$3B
    {kTable_0F81DE, 3},  {kTable_0F81BE, 16}, {kTable_0F81B6, 4},  {kTable_0F81B6, 4},  // $3C-$3F
    {kTable_0F81B6, 4},  {kTable_0F81A0, 1},  {kTable_0F81B6, 4},  {kTable_0F81B6, 4},  // $40-$43
    {kTable_0F81B6, 4},  {kTable_0F81B6, 4},  {kTable_0F81B6, 4},  {kTable_0F81BE, 16}, // $44-$47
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
    // CODE_0F8F74: the same value into cell x of every screen. DELTA: 16
    // pages ($7ED000-$7EDF00) where SMB1's CODE_058EDC writes 15, because
    // SMBLL's cell map is taller.
    for (uint32_t page = 0; page < 16; ++page) {
        if (wide) {
            SetL2Cell16(static_cast<int32_t>(page * 0x100 + x), value);
        } else {
            SetL2Cell(static_cast<int32_t>(page * 0x100 + x), static_cast<uint8_t>(value));
        }
    }
}

void Game::SetAreaLayer2Variant() {
    // CODE_0E8F35, which SMB1 has no counterpart for: one byte per area
    // into $0F26, read before the interpreter runs.
    unknownRAM0F26_ = kAreaLayer2Variant[unknownRAM00DB_ < kAreaCount ? unknownRAM00DB_ : 0];
}

// ---------------------------------------------------------------------------
// CODE_0F8000: the interpreter.
// ---------------------------------------------------------------------------

void Game::GenerateLayer2Map() {
    // DELTA: three things SMB1's CODE_058000 does not do. CODE_0E8F35
    // first, which is the per-area byte into $0F26; then the area is
    // stashed in $0F35 so CODE_0F91CF can put it back; then area $23
    // becomes area $47 when $43 holds $0C, which is how one castle
    // borrows another's background.
    SetAreaLayer2Variant();                 // JSL CODE_0E8F35
    enableLayer3BGFlag_ = 0;
    unknownRAM0F35_ = unknownRAM00DB_;
    if (unknownRAM00DB_ == 0x23 && static_cast<uint8_t>(scratch0042_ >> 8) == 0x0C) {
        unknownRAM00DB_ = 0x47;             // CODE_0F801F
    }
    // 19 pages of cells, not SMB1's 13.
    for (uint32_t i = 0; i < 0x1300; i += 2) {
        bus_.Write16(kRAM_Layer2BGData + i, 0x0000);
    }
    unknownRAM0EC0_ = 0;
    if (unknownRAM0E65_ != 0) {
        unknownRAM00DB_ = unknownRAM0E65_;
    }
    uint16_t stream = bus_.Read16(kROM_DATA_0FAE02 + static_cast<uint32_t>(unknownRAM00DB_) * 2); // $02
    for (;;) { // CODE_0F8084
        uint16_t command = bus_.Read16(kROM_DATA_0FB6A1 + stream); // $04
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
            Layer2SideCommand(scratchEF_); // CODE_0F8FB5
            continue;
        }
        // CODE_0F80DC
        scratchEB_ = static_cast<uint16_t>(Swap16(unknownRAM0EC0_) + scratchED_);
        if (scratchEF_ >= 0x0010) {
            Layer2ModifyCaveBG(); // CODE_0F8F1D
            continue;
        }
        // CODE_0F80F2: dispatch through the area's handler list.
        const HandlerTable& table = kHandlerTableByArea[unknownRAM00DB_ < kAreaCount ? unknownRAM00DB_ : 0];
        L2 handler = scratchEF_ < table.count ? table.entries[scratchEF_] : L2::None;
        Layer2Object(handler);
    }
}

void Game::Layer2SideCommand(uint16_t id) {
    // CODE_0F8FB5 -> DATA_0F8FC1.
    switch (id) {
        case 0x00: // CODE_0F9152: next screen
            ++unknownRAM0EC0_;
            break;
        case 0x01: { // CODE_0F9156: the sky gradient (parameter 1 = Layer 3 cloud mode, 2 = none)
            // DELTA: world 2 (index 1) forces cloud mode on outside its
            // underground areas, whatever the command's parameter says.
            // SMB1's CODE_0590BA starts at the `LDA $F1` below.
            uint8_t a;
            if (currentWorld_ == 0x01 && currentLevelType_ != 0x02) {
                a = 0x01;
            } else {
                a = static_cast<uint8_t>(scratchF1_);
                if (a == 0x02) {
                    a = 0xFF;
                }
            }
            if (a == 0x01) {
                unknownRAM0ED1_ = a;
            }
            InitializeGradientHDMA(a);
            break;
        }
        case 0x02: // CODE_0F917F: the underwater gradient
            InitializeGradientHDMA(0x02);
            break;
        case 0x03: { // CODE_0F9196: rows 13-15 from two 16-bit patterns, in every screen
            uint16_t x = 0x00D0;
            uint16_t a = bus_.Read16(kROM_DATA_0F918A + scratchF1_);
            while (x != 0x00E0) {
                L2FillColumnAllScreens(x, a, true);
                ++x;
            }
            a = bus_.Read16(kROM_DATA_0F9190 + scratchF1_);
            while (x != 0x00F0) {
                L2FillColumnAllScreens(x, a, true);
                ++x;
            }
            L2FillColumnAllScreens(x, 0x0050, true);
            break;
        }
        case 0x04: // CODE_0F91BA: upload tileset $00-$0F
            unknownRAM0099_ = static_cast<uint8_t>(scratchF1_);
            UploadTilesetGraphics();
            break;
        case 0x05: { // CODE_0F9135: the top two rows
            uint8_t a = (currentLevelType_ == 0x02) ? 0x00 : 0x5F;
            for (uint16_t x = 0; x != 0x0020; ++x) {
                L2FillColumnAllScreens(x, a, false);
            }
            break;
        }
        case 0x06: { // CODE_0F90FB: a 2x2 pattern over the first eight screens
            uint16_t x = 0;
            do {
                SetL2Cell(x, bus_.Read8(kROM_DATA_0F90F7 + 0));
                SetL2Cell(x + 1, bus_.Read8(kROM_DATA_0F90F7 + 1));
                SetL2Cell(x + 0x10, bus_.Read8(kROM_DATA_0F90F7 + 2));
                SetL2Cell(x + 0x11, bus_.Read8(kROM_DATA_0F90F7 + 3));
                x = static_cast<uint16_t>(x + 2);
                if ((x & 0x0F) == 0) {
                    x = static_cast<uint16_t>(x + 0x0010);
                }
            } while (x != 0x0800);
            break;
        }
        case 0x07: { // CODE_0F90D9: rows 0-1 = $02, row 2 = $01, in every screen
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
        case 0x08: // CODE_0F90A0
            Layer2Object(L2::C0F90A0);
            break;
        case 0x09: // CODE_0F9096: turn on the Layer 3 background
            enableLayer3BGFlag_ = static_cast<uint8_t>(scratchF1_);
            break;
        case 0x0A: { // CODE_0F9033: brick columns from row 10 on eight screens
            scratch00E4_ = 0;
            do {
                uint16_t x = static_cast<uint16_t>((static_cast<uint16_t>(scratch00E4_) << 8) + 0x00A0);
                uint16_t y = 0;
                do { // CODE_0F9045
                    SetL2Cell(x, bus_.Read8(kROM_DATA_0F9023 + y));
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
            } while (scratch00E4_ != 0x08); // DELTA: eight screens, SMB1's six
            break;
        }
        case 0x0B: // CODE_0F91C3: upload tileset $10-$1F
            unknownRAM0099_ = static_cast<uint8_t>(scratchF1_ | 0x0010);
            UploadTilesetGraphics();
            break;
        case 0x0C: { // CODE_0F900B: sand rows 13-15 on every screen
            uint16_t x = 0x00D0;
            for (uint16_t y = 0; y != 0x0030; ++y) {
                L2FillColumnAllScreens(x, bus_.Read8(kROM_DATA_0F8FDB + y), false);
                ++x;
            }
            break;
        }
        default:
            break; // beyond DATA_0F8FC1: the data never does this
    }
}

void Game::Layer2ModifyCaveBG() {
    // CODE_0F8F1D: object ids $10+ index the level type's 4-byte quads
    // (DATA_0F8E91 -> DATA_0F8E99/49/55/85), laid down every two columns.
    //
    // CODE_0F8F43 is the LOOP label and the `LDA $EF / SBC #$0010 / ASL /
    // ASL / TAY` sits inside it, so Y is re-derived from the object id on
    // every iteration and each column lays down the SAME quad. Hoisting
    // that out -- leaving the three INYs to carry Y forward -- advanced
    // the pointer by 3 per column, so every column after the first read a
    // drifting, wrong quad and long runs walked off into unrelated data.
    // That is what punched holes through the underwater rock formations.
    uint32_t pointer = 0x0F0000u | bus_.Read16(kROM_DATA_0F8E91 + static_cast<uint32_t>(currentLevelType_ & 0x03) * 2);
    uint16_t x = scratchEB_;
    if (currentLevelType_ < 0x02) {
        x = static_cast<uint16_t>(x + 0x0010);
    }
    do { // CODE_0F8F43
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
    // CODE_0F88E9: some hill run tiles depend on what is already in the
    // cell (overlaps between hills and trees).
    scratch00E4_ = v;
    uint8_t u = L2Cell(x);
    switch (v) {
        case 0x12: // CODE_0F8940
            if (u == 0) return v;
            if (u == 0x18) return 0x02;
            if (u == 0x06) return 0x11;
            if (u == 0x16) return 0x01;
            if (u == 0x05) return 0x62;
            return 0x10;
        case 0x03: // CODE_0F896D
            return u != 0 ? 0x36 : v;
        case 0x04: // CODE_0F897A
            if (u == 0) return v;
            return (u == 0x12) ? 0x14 : 0x37;
        case 0x05: // CODE_0F898F
            if (u == 0) return v;
            return (u == 0x13) ? 0x15 : 0x38;
        case 0x18: // CODE_0F89A4
            if (u == 0) return v;
            return (u == 0x16 || u == 0x13) ? 0x1E : 0x1D;
        case 0x07: // CODE_0F89C1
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
    auto nextRowPlain = [&](uint16_t& x) { // CODE_0F8699 / CODE_0F86F9: next row from the row start
        scratchE2_ = static_cast<uint16_t>(scratchE2_ + 0x0010);
        x = scratchE2_;
        return true;
    };
    auto identity = [](uint8_t v, uint16_t) { return v; };

    switch (handler) {
        case L2::None:
            break;

        // ----- goomba pillars (DATA_0F819A) -----
        case L2::C0F826A: { // sand column
            uint16_t y = scratchF1_;
            uint16_t x = scratchEB_;
            for (uint32_t i = 0; i < 5; ++i) {
                SetL2Cell(x + static_cast<int32_t>(i * 0x10), read(kROM_DATA_0F8256 + y + i));
            }
            break;
        }
        case L2::C0F82B4:
        case L2::C0F82B9: { // a pillar (two variants of DATA_0F8298)
            uint16_t y = (handler == L2::C0F82B4) ? 0x000E : 0x0000;
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 1);
            const uint32_t t = kROM_DATA_0F8298 + y;
            SetL2Cell(x, read(t + 0));
            SetL2Cell(x + 1, read(t + 1));
            SetL2Cell(x + 0x10, read(t + 2));
            SetL2Cell(x + 0x11, read(t + 3));
            SetL2Cell(x + 0x20, read(t + 6));
            SetL2Cell(x + 0x21, read(t + 7));
            scratch00E4_ = 0x30;
            scratch00E5_ = 0;
            for (;;) { // CODE_0F82F1
                x = static_cast<uint16_t>(x + (scratch00E4_ | (scratch00E5_ << 8)));
                if ((x & 0xFF) >= 0xD0) {
                    // CODE_0F8322: the base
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

        // ----- underwater ruins (DATA_0F81A0) -----
        case L2::C0F8357: {
            uint16_t y = bus_.Read16(kROM_DATA_0F8351 + scratchF1_ * 2);
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 0x0010);
            for (;;) { // CODE_0F8368
                uint8_t v = read(kROM_DATA_0FB5DE + y);
                if (v == 0xFF) {
                    break;
                }
                SetL2Cell(x, v);
                ++y;
                ++x;
            }
            break;
        }

        // ----- waterfalls (DATA_0F8254) -----
        case L2::C0F837C: {
            uint16_t x = scratchEB_;
            scratch00E6_ = static_cast<uint8_t>(scratchF1_);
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
            for (;;) { // CODE_0F8386
                column(0x0E, 0x12);
                --scratch00E6_;
                if (scratch00E6_ & 0x80) {
                    break;
                }
                column(0x0F, 0x13);
                --scratch00E6_;
                if (scratch00E6_ & 0x80) {
                    break;
                }
            }
            // CODE_0F83F4: the edges
            x = scratchEB_;
            uint8_t y = static_cast<uint8_t>(scratchF1_);
            if (y >= 0x04) {
                y = 0x04;
            }
            SetL2Cell(static_cast<int32_t>(x) - 1, read(kROM_DATA_0F8425 + y));
            if (scratchE8_ != 0) {
                x = static_cast<uint16_t>(x + 0x00F0);
            }
            x = static_cast<uint16_t>(x + scratchF1_);
            SetL2Cell(x + 1, read(kROM_DATA_0F842A + y));
            break;
        }

        // ----- mushroom platforms (DATA_0F823C) -----
        case L2::C0F8450:
        case L2::C0F8452:
        case L2::C0F845C:
        case L2::C0F845E: { // a ledge run from DATA_0F842F
            if (handler == L2::C0F8450 || handler == L2::C0F845C) {
                ++scratchEB_;
            }
            if (handler == L2::C0F8450 || handler == L2::C0F8452) {
                scratchEB_ = static_cast<uint16_t>(scratchEB_ + 0x0010);
            }
            uint16_t x = scratchEB_;
            uint16_t y = scratchF1_;
            scratchF1_ = read(kROM_DATA_0F8446 + y);
            y = read(kROM_DATA_0F844B + y);
            for (;;) { // CODE_0F8474
                SetL2Cell(x, read(kROM_DATA_0F842F + y));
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
        case L2::C0F8499:
        case L2::C0F849B:
        case L2::C0F84A5:
        case L2::C0F84A7:
        case L2::C0F84AC:
        case L2::C0F84AE:
        case L2::C0F84B8:
        case L2::C0F84BA: { // a stalk
            if (handler == L2::C0F8499 || handler == L2::C0F84A5 || handler == L2::C0F84AC || handler == L2::C0F84B8) {
                ++scratchEB_;
            }
            if (handler == L2::C0F8499 || handler == L2::C0F849B || handler == L2::C0F84AC || handler == L2::C0F84AE) {
                scratchEB_ = static_cast<uint16_t>(scratchEB_ + 0x0010);
            }
            uint16_t y = (handler == L2::C0F8499 || handler == L2::C0F849B || handler == L2::C0F84A5 || handler == L2::C0F84A7) ? 1 : 0;
            uint16_t x = scratchEB_;
            SetL2Cell(x, read(kROM_DATA_0F8495 + y));
            x = static_cast<uint16_t>(x + 0x0010);
            uint8_t count = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
            for (;;) { // CODE_0F84D4
                uint8_t v = L2Cell(x);
                uint8_t a;
                if (v == 0x0E) {
                    a = 0x0D;
                } else if (v == 0x02) {
                    a = 0x0B;
                } else {
                    a = read(kROM_DATA_0F8497 + y);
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

        // ----- hills and trees (DATA_0F81BE) -----
        case L2::C0F8502: { // a tree line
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
            for (;;) { // CODE_0F8585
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
                // CODE_0F85E4
                SetL2Cell(x + 0x20, 0x47);
                SetL2Cell(x + 0x21, 0x48);
                SetL2Cell(x + 0x30, 0x4E);
                SetL2Cell(x + 0x31, 0x4E);
                x = static_cast<uint16_t>(x + 2);
                if ((x & 0x0F) == 0) {
                    x = static_cast<uint16_t>(x + 0x00F0);
                }
            }
            // CODE_0F860E: the right end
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
        case L2::C0F875E: { // a 2x2 quad from DATA_0F92E2
            --scratchEF_;
            uint16_t y = static_cast<uint16_t>((((scratchEF_ & 0x0003) << 4) | scratchF1_) << 2);
            uint16_t x = scratchEB_;
            SetL2Cell(x, read(kROM_DATA_0F92E2 + y));
            SetL2Cell(x + 1, read(kROM_DATA_0F92E2 + y + 1));
            SetL2Cell(x + 0x10, read(kROM_DATA_0F92E2 + y + 2));
            SetL2Cell(x + 0x11, read(kROM_DATA_0F92E2 + y + 3));
            break;
        }
        case L2::C0F885F:
        case L2::C0F8869:
        case L2::C0F8875:
        case L2::C0F8881:
        case L2::C0F888D:
        case L2::C0F8899:
        case L2::C0F88A1:
        case L2::C0F88AD:
        case L2::C0F88AF:
        case L2::C0F88B8:
        case L2::C0F88BA: { // hill runs from DATA_0FB2EF
            uint16_t y = 0;
            uint16_t x;
            switch (handler) {
                case L2::C0F885F: y = bus_.Read16(kROM_DATA_0F8851 + 0x0); x = static_cast<uint16_t>(scratchEB_ + 2); break;
                case L2::C0F8869: y = bus_.Read16(kROM_DATA_0F8851 + 0x2); x = static_cast<uint16_t>(scratchEB_ + 0x12); break;
                case L2::C0F8875: y = bus_.Read16(kROM_DATA_0F8851 + 0x4); x = static_cast<uint16_t>(scratchEB_ + 1); break;
                case L2::C0F8881: y = bus_.Read16(kROM_DATA_0F8851 + 0x6); x = static_cast<uint16_t>(scratchEB_ + 0x11); break;
                case L2::C0F888D: y = bus_.Read16(kROM_DATA_0F8851 + 0x8); x = static_cast<uint16_t>(scratchEB_ + 0x20); break;
                case L2::C0F8899: y = bus_.Read16(kROM_DATA_0F8851 + 0xA); x = static_cast<uint16_t>(scratchEB_ + 1); break;
                case L2::C0F88A1: y = bus_.Read16(kROM_DATA_0F8851 + 0xC); x = static_cast<uint16_t>(scratchEB_ + 0x12); break;
                case L2::C0F88AD: ++scratchEB_; [[fallthrough]];
                case L2::C0F88AF: x = static_cast<uint16_t>(scratchEB_ + 0x10); break;
                case L2::C0F88B8: ++scratchEB_; [[fallthrough]];
                default: x = scratchEB_; break;
            }
            // CODE_0F88BF, with CODE_0F8916's row step: next row, one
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
            L2WalkRuns(kROM_DATA_0FB2EF, y, x, nextRow, [&](uint8_t v, uint16_t xx) { return L2TransformHillTile(v, xx); });
            break;
        }
        case L2::C0F8A0A: { // DATA_0F89E6: a 6x6 block from row +2
            // DELTA: each of the six cells is written at +$20 from an X
            // that CODE_0F8A66 -- the row-wrap idiom -- steps, so a block
            // starting near a screen edge continues on the same row of
            // the next screen. SMB1's CODE_058995 writes +$20..+$25 from
            // one X and runs off the edge instead. The next row starts
            // from the saved X (the PHX/PLX pair), not from the wrap.
            uint16_t x = scratchEB_;
            for (uint16_t y = 0; y != 0x0024; y = static_cast<uint16_t>(y + 6)) {
                uint16_t cell = x;
                for (uint32_t i = 0; i < 6; ++i) {
                    SetL2Cell(cell + 0x20, read(kROM_DATA_0F89E6 + y + i));
                    if (i != 5) {
                        L2NextCell(cell); // CODE_0F8A66
                    }
                }
                x = static_cast<uint16_t>(x + 0x0010);
            }
            break;
        }

        // ----- underground (DATA_0F81DE) -----
        case L2::C0F8A78: {
            uint16_t x = scratchEB_;
            do {
                SetL2Cell(x + 0x20, 0x09);
                SetL2Cell(x + 0x21, 0x0B);
                x = static_cast<uint16_t>(x + 2);
                --scratchF1_;
            } while (!(scratchF1_ & 0x8000));
            break;
        }
        case L2::C0F8A95: {
            uint16_t x = scratchEB_;
            do {
                SetL2Cell(x + 0x20, L2Cell(x + 0x20) == 0x09 ? 0x0A : 0x04);
                SetL2Cell(x + 0x30, 0x01);
                x = static_cast<uint16_t>(x + 0x0020);
                --scratchF1_;
            } while (!(scratchF1_ & 0x8000));
            break;
        }
        case L2::C0F8AC6: {
            uint16_t x = scratchEB_;
            do {
                SetL2Cell(x + 0x21, L2Cell(x + 0x21) == 0x0B ? 0x0A : 0x04);
                SetL2Cell(x + 0x31, 0x01);
                x = static_cast<uint16_t>(x + 0x0020);
                --scratchF1_;
            } while (!(scratchF1_ & 0x8000));
            break;
        }

        // ----- final castle (DATA_0F81E4) -----
        case L2::C0F8661:
        case L2::C0F8663: {
            if (handler == L2::C0F8661) {
                ++scratchEB_;
            }
            uint16_t x = scratchEB_;
            uint16_t y = bus_.Read16(kROM_DATA_0F87FF + scratchEF_ * 2);
            L2WalkRuns(kROM_DATA_0FB46D, y, x, nextRowPlain, identity);
            break;
        }

        // ----- castle wall (DATA_0F81A2) -----
        case L2::C0F86AE:
        case L2::C0F86B8:
        case L2::C0F86C1:
        case L2::C0F86C3: {
            uint16_t x;
            if (handler == L2::C0F86AE) {
                x = static_cast<uint16_t>(scratchEB_ + 0x0011);
            } else if (handler == L2::C0F86B8) {
                x = static_cast<uint16_t>(scratchEB_ + 0x0010);
            } else {
                if (handler == L2::C0F86C1) {
                    ++scratchEB_;
                }
                x = scratchEB_;
            }
            uint16_t y = bus_.Read16(kROM_DATA_0F881F + scratchEF_ * 2);
            L2WalkRuns(kROM_DATA_0FB52C, y, x, nextRowPlain, identity);
            break;
        }
        case L2::C0F90A0: { // CODE_0F90A0: rows 8-14 of every screen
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

        // ----- castle interior (DATA_0F8204) -----
        case L2::C0F8BE9: { // DATA_0F8BE5/4F columns
            uint16_t x = scratchEB_;
            uint16_t y = scratchEF_;
            do {
                SetL2Cell(x + 0x20, read(kROM_DATA_0F8BE5 + y));
                SetL2Cell(x + 0x21, read(kROM_DATA_0F8BE7 + y));
                x = static_cast<uint16_t>(x + 0x0010);
                uint8_t low = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
                scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | low);
                if (low & 0x80) {
                    break;
                }
            } while (true);
            break;
        }
        case L2::C0F8C27: {
            const uint32_t t = kROM_DATA_0F8C12;
            uint16_t x = scratchEB_;
            for (;;) { // CODE_0F8C2B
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
                    // CODE_0F8C7B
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
                // CODE_0F8CDB
                x = static_cast<uint16_t>(x + 0x0020);
                uint8_t low = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
                scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | low);
                if (low & 0x80) {
                    break;
                }
            }
            break;
        }
        case L2::C0F8CFE: {
            const uint32_t t = kROM_DATA_0F8CF3;
            uint16_t x = scratchEB_;
            for (;;) { // CODE_0F8D02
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
                // CODE_0F8D5C
                ++x;
                uint8_t low = static_cast<uint8_t>((scratchF1_ & 0xFF) - 1);
                scratchF1_ = static_cast<uint16_t>((scratchF1_ & 0xFF00) | low);
                if (low & 0x80) {
                    break;
                }
            }
            break;
        }
        case L2::C0F8D78: {
            const uint32_t t = kROM_DATA_0F8D68;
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
            // CODE_0F8DF6
            scratchF1_ = static_cast<uint16_t>(scratchF1_ - 3);
            scratchEB_ = static_cast<uint16_t>(scratchEB_ + 0x0030);
            scratchEF_ = 0x0001;
            Layer2Object(L2::C0F8BE9);
            break;
        }
        case L2::C0F8E22: { // DATA_0F8E0E: a 5x4 block from row +2
            uint16_t x = scratchEB_;
            for (uint16_t y = 0; y != 0x0014; y = static_cast<uint16_t>(y + 4)) {
                for (uint32_t i = 0; i < 4; ++i) {
                    SetL2Cell(x + 0x20 + static_cast<int32_t>(i), read(kROM_DATA_0F8E0E + y + i));
                }
                x = static_cast<uint16_t>(x + 0x0010);
            }
            break;
        }
        case L2::C0F8BBA: { // DATA_0F8BB2: four 2-wide rows from row +2
            uint16_t x = scratchEB_;
            for (uint16_t y = 0; y != 0x0008; y = static_cast<uint16_t>(y + 2)) {
                SetL2Cell(x + 0x20, read(kROM_DATA_0F8BB2 + y));
                SetL2Cell(x + 0x21, read(kROM_DATA_0F8BB2 + y + 1));
                x = static_cast<uint16_t>(x + 0x0010);
            }
            break;
        }
        case L2::C0F8B00: { // DATA_0F8AF7: a chain
            const uint32_t t = kROM_DATA_0F8AF7;
            uint16_t x = scratchEB_;
            scratchF1_ = 0x0006;
            SetL2Cell(x + 0x20, read(t + 0));
            SetL2Cell(x + 0x21, read(t + 1));
            do { // CODE_0F8B17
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
        case L2::C0F8B6D: { // DATA_0F8B5D's data: a 4x4 block, one row per screen row
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 1);
            scratch00E5_ = 0;
            uint16_t y = 0;
            do {
                for (uint32_t i = 0; i < 4; ++i) {
                    SetL2Cell(x + static_cast<int32_t>(i), read(kROM_DATA_0F8B5D + y + i));
                }
                y = static_cast<uint16_t>(y + 4);
                x = static_cast<uint16_t>(x + 4 + 0x000C);
                ++scratch00E5_;
            } while (scratch00E5_ != 0x04);
            break;
        }
        case L2::C0F8E5D:
            SetL2Cell16(scratchEB_, 0x1B1A);
            break;
        case L2::C0F8E69:
        case L2::C0F8E6B: {
            if (handler == L2::C0F8E69) {
                ++scratchEB_;
            }
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 0x0010);
            SetL2Cell(x, 0x67);
            SetL2Cell(x + 1, 0x69);
            SetL2Cell(x + 0x10, 0x68);
            SetL2Cell(x + 0x11, 0x6A);
            break;
        }

        // ----- dotted hills (DATA_0F821C) -----
        case L2::C0F870E: {
            uint16_t x = scratchEB_;
            uint16_t y = bus_.Read16(kROM_DATA_0F8833 + scratchEF_ * 2);
            auto nextRow = [&](uint16_t& xx) { // CODE_0F8741: stop at the last row
                scratchE2_ = static_cast<uint16_t>(scratchE2_ + 0x0010);
                xx = scratchE2_;
                return (xx & 0x00F0) != 0x00F0;
            };
            L2WalkRuns(kROM_DATA_0FAE92, y, x, nextRow, identity);
            break;
        }

        // ----- the glitched water set (DATA_0F81B6) -----
        case L2::C0F8799:
        case L2::C0F879B: {
            if (handler == L2::C0F8799) {
                ++scratchEB_;
            }
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 0x0020);
            SetL2Cell(x, read(kROM_DATA_0F8793 + 0));
            SetL2Cell(x + 1, read(kROM_DATA_0F8793 + 1));
            SetL2Cell(x + 0x10, read(kROM_DATA_0F8793 + 2));
            SetL2Cell(x + 0x11, read(kROM_DATA_0F8793 + 3));
            SetL2Cell(x + 0x20, read(kROM_DATA_0F8793 + 4));
            SetL2Cell(x + 0x21, read(kROM_DATA_0F8793 + 5));
            break;
        }
        case L2::C0F87D3:
        case L2::C0F87D5: {
            if (handler == L2::C0F87D3) {
                ++scratchEB_;
            }
            uint16_t x = static_cast<uint16_t>(scratchEB_ + 0x0020);
            SetL2Cell(x + 0x10, read(kROM_DATA_0F8793 + 0));
            SetL2Cell(x + 0x11, read(kROM_DATA_0F8793 + 1));
            SetL2Cell(x + 0x20, read(kROM_DATA_0F8793 + 2));
            SetL2Cell(x + 0x21, read(kROM_DATA_0F8793 + 3));
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// CODE_0F91CF: cells -> tiles at $7E2000.
// ---------------------------------------------------------------------------

void Game::GenerateLayer2Map16() {
    uint8_t area = unknownRAM00DB_ < kAreaCount ? unknownRAM00DB_ : 0;
    uint32_t table = 0x0F0000u | kLayer2Map16Tables[kLayer2Map16TableIndex[area] % 11]; // $00-$02
    uint32_t x = 0;
    // DELTA: $1200 cells, not SMB1's $1000 -- the taller cell map again.
    for (uint32_t y = 0; y != 0x1200; ) { // CODE_0F91E8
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
    // CODE_0F9233. DELTA: put the area back, in case the prologue
    // redirected $23 to $47.
    unknownRAM00DB_ = unknownRAM0F35_;
}

// ---------------------------------------------------------------------------
// The tile-column producer: CODE_0E99E0 sets up the column pointers for
// the current Layer 2 position, CODE_0E9970 (from the level pipeline)
// advances them, CODE_0E9A06 emits 4 (castles: 8) tile columns into the
// $7F0002 queue. All three are in bank $0E, not with the interpreter --
// SMB1 keeps its three in bank $04. Their inner labels below were paired
// off the listing directly: the two bodies' labels sit at identical
// relative lines.
// ---------------------------------------------------------------------------

void Game::ResetLayer2ColumnQueue() {
    // CODE_0E99E0.
    unknownRAM0EF7_ = static_cast<uint8_t>((layer2XPosLo_ & 0xF0) >> 2);
    layer2Column00_ = static_cast<uint8_t>(unknownRAM0EF7_ >> 1);
    unknownRAM0EF8_ = static_cast<uint8_t>(layer2XPosHi_ << 3);
    layer2Column01_ = (layer2XPosHi_ & 0x01) ? 0x14 : 0x10;
}

void Game::BufferLayer2Column() {
    // CODE_0E9970: the pipeline's trigger, 32 (castles: 64) pixels ahead
    // of the Layer 2 position.
    //
    // DELTA: SMB1's CODE_049B35 reads $0EFE (the Layer 2 screen byte)
    // directly in the three places below. SMBLL first derives an
    // *effective* one into $F3: $7F is a sentinel meaning "hold what you
    // had", so the byte is remembered in $0ED0 on every other frame and
    // read back from there when the sentinel turns up.
    uint8_t effectiveHi;
    if (layer2XPosHi_ == 0x7F) {
        effectiveHi = unknownRAM0ED0_;
    } else {
        unknownRAM0ED0_ = layer2XPosHi_;
        effectiveHi = layer2XPosHi_;
    }
    scratchF3_ = (scratchF3_ & 0xFFFF00u) | effectiveHi;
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
        layer2Column01_ = (effectiveHi & 0x01) ? 0x10 : 0x14;
    } else if (unknownRAM0EF6_ != 0) {
        unknownRAM0EF6_ = 0;
        layer2Column01_ = 0x14;
    } else {
        unknownRAM0EF6_ = 0x10;
        layer2Column01_ = 0x10;
    }
    a = static_cast<uint8_t>(effectiveHi & 0x0F);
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
    // CODE_0E9A06.
    unknownRAM0EFA_ = 0x0004;
    if (unknownRAM00BA_ == 0x03) {
        unknownRAM0EFA_ = static_cast<uint16_t>(unknownRAM0EFA_ << 1);
    }
    uint16_t address = static_cast<uint16_t>(layer2Column00_ | (layer2Column01_ << 8)); // $00 (16-bit)
    uint16_t y = bus_.Read16(kLayer1TilemapQueue);
    do { // CODE_0E9A20
        if (address & 0x0020) {
            // DELTA: $16C0, SMB1's $1400 -- BG2's tilemap is bigger here.
            address = static_cast<uint16_t>((address + 0x0400) & 0x16C0);
        }
        bus_.Write16(kLayer1TilemapQueue + 2 + y, static_cast<uint16_t>(address - 0x0800));
        uint16_t map16 = static_cast<uint16_t>(unknownRAM0EF7_ | (unknownRAM0EF8_ << 8));
        if (map16 & 0x0040) {
            map16 = static_cast<uint16_t>((map16 + 0x0800) & 0xFF00);
            unknownRAM0EF7_ = static_cast<uint8_t>(map16 & 0xFF);
            unknownRAM0EF8_ = static_cast<uint8_t>(map16 >> 8);
        }
        uint16_t x = map16; // $04
        for (int i = 0x20; i >= 0; --i) { // CODE_0E9A5D: 33 words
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

} // namespace Games::SMBLL
