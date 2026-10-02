#include "Games/SMB1/Game.h"

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

// The level-data column pipeline: CODE_03A295's eight-step state machine
// that turns the NES-format object stream into 13-metatile columns
// (RAM_SMB1_Level_NextColumnOfLevelDataTable, $06A1), copies each into
// the two-screen Map16 buffer ($0500) and converts it, one 8-pixel
// half-column at a time, into the Layer 1 tile stripes at $1A02 that
// SMB1_VBlankRoutine uploads as stripe image 6. Line numbers are
// SMB1/Routine_Macros_SMB1.asm's.
//
// Step order (DATA_03A305, walked from index 7 down to 0 as $071F runs
// 8 -> 1): lay the column (CODE_03A436: scenery/decoration/ground
// framework, then the objects), convert its left half (CODE_03923A),
// convert its right half, advance ($0725/$0726/$06A0, CODE_03A315);
// twice per group of eight.
//
// Data: every table under ~64 bytes is transcribed here and was byte-
// checked against the USA ROM (scratch findsig.py); the larger ones (the
// framework tables DATA_03A331.., the Map16 tables DATA_03944D.., the
// alternate-object tile table DATA_048ED6) are manifest blobs read
// through the bus at their ROM addresses. Label names are the
// disassembly's; where the USA ROM places the bytes elsewhere
// (AssetManifest.cpp's bank $03 address rule) the USA address is given.
//
// The 65816 scratch bytes $00-$07 the decoder and its handlers pass
// values through are the scratch0x_ members (see Game.h).

namespace Games::SMB1 {

namespace {

// Pieces of the SMB1_Map16Tables blob (USA $039438, label DATA_039445).
constexpr uint32_t kROM_Map16PointerLo = 0x039438;   // DATA_039445: 4 low bytes
constexpr uint32_t kROM_Map16PointerHi = 0x03943C;   // DATA_039449: 4 high bytes (bank $03 implied)
// Pieces of the SMB1_ColumnFrameworkTables blob ($03A331, unshifted).
constexpr uint32_t kROM_SceneryPatternOffsets = 0x03A331; // DATA_03A331 (3, indexed y-1)
constexpr uint32_t kROM_SceneryPatterns = 0x03A334;       // DATA_03A334 (3 x 48)
constexpr uint32_t kROM_SceneryTiles = 0x03A3C4;          // DATA_03A3C4 (35)
constexpr uint32_t kROM_DecorationOffsets = 0x03A3E7;     // DATA_03A3E7 (4)
constexpr uint32_t kROM_DecorationTiles = 0x03A3EB;       // DATA_03A3EB (39)
constexpr uint32_t kROM_GroundTilePerLevelType = 0x03A412;// DATA_03A412 (4)
constexpr uint32_t kROM_GroundShapeMasks = 0x03A416;      // DATA_03A416 (16 x 2)
// The SMB1_AlternateObjectTable blob.
constexpr uint32_t kROM_AlternateObjectTiles = 0x048ED6;  // DATA_048ED6 (11 rows x 10)

// DATA_03CA9F ($03CA9F): one bit per metatile row of a ground-shape mask.
constexpr uint8_t kRowBits[8] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
// DATA_03A5C8: per metatile class (bits 6-7) the lowest ID that stays
// in the Map16 buffer; anything below becomes 0 (empty).
constexpr uint8_t kMap16BufferClamp[4] = {0x14, 0x51, 0x8C, 0xE7};
// DATA_03A897: generator sprite IDs for ExtObj2A-2C.
constexpr uint8_t kGeneratorSpriteIDs[3] = {
    kSpriteID_RedFlyingCheepCheepGenerator, kSpriteID_BulletBillGenerator, kSpriteID_RemoveGenerators};
// DATA_03A975: pulley-rope tiles.
constexpr uint8_t kPulleyRopeTiles[3] = {0x42, 0x41, 0x43};
// DATA_03A9E3/E7/EB/EF/F1/F3 ($03A9E3-$03A9F6, contiguous): J-pipe tiles
// and the pipe top/body tiles (DATA_03A9EF and DATA_03A9F1 are indexed
// past their own 2 bytes into DATA_03A9F3, so they're kept as one run).
constexpr uint8_t kJPipeTopTiles[4] = {0x19, 0x18, 0x00, 0x00};   // DATA_03A9E3
constexpr uint8_t kJPipeLeftTiles[4] = {0x19, 0x22, 0x21, 0x20};  // DATA_03A9E7
constexpr uint8_t kJPipeRightTiles[4] = {0x19, 0x25, 0x24, 0x23}; // DATA_03A9EB
constexpr uint8_t kPipeTiles[8] = {0x15, 0x14, 0x19, 0x18, 0x17, 0x16, 0x19, 0x18}; // DATA_03A9EF.. (top = [y], body = [y+2])
// DATA_03AA78 / DATA_03AA7C: water/lava hole tiles per level type.
constexpr uint8_t kHoleSurfaceTiles[4] = {0x86, 0x87, 0x00, 0x88};
constexpr uint8_t kHoleFillTiles[2] = {0x8A, 0x8B};
// DATA_03AB26: coin tile per level type.
constexpr uint8_t kCoinTiles[4] = {0xEA, 0xE9, 0xE9, 0xE9};
// DATA_03AB32 / DATA_03AB35: axe / axe chain / Bowser bridge row + tile.
constexpr uint8_t kCastleObjectRows[3] = {0x06, 0x07, 0x08};
constexpr uint8_t kCastleObjectTiles[3] = {0xFD, 0x10, 0x8D};
// DATA_03AB5A / DATA_03AB5E: stone and brick tiles per level type (+ bonus room).
constexpr uint8_t kStoneTiles[4] = {0x71, 0x64, 0x64, 0x6A};
constexpr uint8_t kBrickTiles[5] = {0x26, 0x51, 0x52, 0x52, 0x8C};
// DATA_03BF8F (USA $03BF87): the block tiles for ExtObj16-1E.
constexpr uint8_t kBlockTiles[14] = {0xE8, 0xE7, 0x62, 0x63, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x60, 0x61};
// DATA_049009 / DATA_049012: the alternate staircase object's run length
// and start row per step.
constexpr uint8_t kStairRunLengths[9] = {0x07, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00};
constexpr uint8_t kStairStartRows[9] = {0x03, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A};
// (DATA_049172/76/7A are byte-identical copies of the three J-pipe tables.)

// The water-surface stripes CODE_048D71 queues: the tiles of the surface
// start (a column of $0024/$10A4 next to water) and its end ($0A08).
constexpr uint16_t kWaterSurfaceStartTiles[4] = {0x0A0D, 0x0A1D, 0x0A0F, 0x0A1F};
constexpr uint16_t kWaterSurfaceEndTiles[4] = {0x0A0C, 0x0A1C, 0x0A0E, 0x0A1E};

constexpr uint8_t kColumnRows = 13;

} // namespace

// ---------------------------------------------------------------------------
// Small accessors
// ---------------------------------------------------------------------------

uint8_t Game::ReadLevelData(uint16_t index) const {
    return bus_.Read8(levelDataPointer_ + index);
}

uint16_t Game::ObjectSlotIndex(uint8_t slot) const {
    return static_cast<uint16_t>(unknownRAM1305_[slot * 2] | (unknownRAM1305_[slot * 2 + 1] << 8));
}

void Game::SetObjectSlotIndex(uint8_t slot, uint16_t index) {
    unknownRAM1305_[slot * 2] = static_cast<uint8_t>(index & 0xFF);
    unknownRAM1305_[slot * 2 + 1] = static_cast<uint8_t>(index >> 8);
}

uint8_t Game::ColumnTile(uint8_t row) const {
    // The original reads $06A1,x for whatever x the data gives. Rows past
    // 12 are real RAM, and not idle: $06AE is the hammer-owner slot, which
    // a tree-top stalk built at row 11 reaches (the row loop's X = $0D).
    // Until 2026-09-24 the port read 0 there and dropped the write.
    return row < kColumnRows ? nextColumnOfLevelData_[row]
                             : ReadRam(static_cast<uint16_t>(0x06A1 + row));
}

void Game::SetColumnTile(uint8_t row, uint8_t tile) {
    if (row < kColumnRows) {
        nextColumnOfLevelData_[row] = tile;
    } else {
        WriteRam(static_cast<uint16_t>(0x06A1 + row), tile);
    }
}

uint8_t Game::ObjectXPositionInScreen() const {
    // CODE_03ACE0: column within the screen * 16.
    return static_cast<uint8_t>(unknownRAM0726_ << 4);
}

uint8_t Game::ObjectYPosition() const {
    // CODE_03ACE8: row * 16 + $20 (the two status-bar metatile rows).
    return static_cast<uint8_t>((scratch07_ << 4) + 0x20);
}

// ---------------------------------------------------------------------------
// CODE_03A295 (line 4445): one pipeline step per call, plus the Layer 2
// (after the eighth step) and Layer 3 column triggers.
// ---------------------------------------------------------------------------

void Game::BufferLevelColumn() {
    uint8_t y = unknownRAM071F_;
    if (y == 0) {
        y = 0x08;
        unknownRAM071F_ = 0x08;
    }
    --y;
    ColumnPipelineStep(y);
    --unknownRAM071F_;
    // USA arm: BNE CODE_03A2DE -- the Layer 2 check only runs once the
    // eight steps are done.
    if (unknownRAM071F_ == 0) {
        scratch00_ = 0x20;
        if (unknownRAM00BA_ == 0x03) {
            scratch00_ = static_cast<uint8_t>(scratch00_ << 1);
        }
        // CODE_03A2B5: not in cloud mode, and the Layer 2 position has
        // crossed a 32/64-pixel boundary since the last trigger.
        if (unknownRAM0ED1_ == 0) {
            bool trigger = false;
            if (layer2XPosLo_ & scratch00_) {
                if (unknownRAM0EFC_ == 0) {
                    unknownRAM0EFC_ = 0x01;
                    trigger = true;
                }
            } else if (unknownRAM0EFC_ != 0) {
                unknownRAM0EFC_ = 0;
                trigger = true;
            }
            if (trigger) {
                BufferLayer2Column(); // CODE_049B35 (+ CODE_03935E, an RTS)
            }
        }
    }
    // CODE_03A2DE: the same for Layer 3 on 16-pixel boundaries.
    bool trigger3 = false;
    if (layer3XPosLo_ & 0x10) {
        if (unknownRAM0EDD_ == 0) {
            unknownRAM0EDD_ = 0x01;
            trigger3 = true;
        }
    } else if (unknownRAM0EDD_ != 0) {
        unknownRAM0EDD_ = 0;
        trigger3 = true;
    }
    if (trigger3) {
        BufferLayer3Tilemap();
    }
}

void Game::DebugScrollOneMetatile() {
    // Layer 1 by 16, Layers 2 and 3 at their 1/2 and 1/4 ratios, then
    // one full 8-step pipeline group (two metatile columns), as
    // CODE_03AE2C's screen-edge trigger does. Not in the original.
    uint16_t layer1 = static_cast<uint16_t>((layer1XPosLo_ | (layer1XPosHi_ << 8)) + 16);
    layer1XPosLo_ = static_cast<uint8_t>(layer1 & 0xFF);
    layer1XPosHi_ = static_cast<uint8_t>(layer1 >> 8);
    uint16_t layer2 = static_cast<uint16_t>((layer2XPosLo_ | (layer2XPosHi_ << 8)) + 8);
    layer2XPosLo_ = static_cast<uint8_t>(layer2 & 0xFF);
    layer2XPosHi_ = static_cast<uint8_t>(layer2 >> 8);
    uint16_t layer3 = static_cast<uint16_t>((layer3XPosLo_ | (layer3XPosHi_ << 8)) + 4);
    layer3XPosLo_ = static_cast<uint8_t>(layer3 & 0xFF);
    layer3XPosHi_ = static_cast<uint8_t>(layer3 >> 8);
    if (layer1XPosLo_ & 0x10) {
        return; // the pipeline runs every other metatile (two columns per group)
    }
    do {
        BufferLevelColumn();
    } while (unknownRAM071F_ != 0);
    stripeImageToUpload_ = 0x06;
}

void Game::ColumnPipelineStep(uint8_t index) {
    // CODE_03A300 -> DATA_03A305.
    switch (index & 0x07) {
        case 0: case 4: AdvanceColumnPosition(); break;
        case 1: case 2: case 5: case 6: ConvertColumnToTiles(); break;
        case 3: case 7: LayColumnFramework(); break;
        default: break;
    }
}

void Game::AdvanceColumnPosition() {
    // CODE_03A315: next column; a new screen every 16.
    ++unknownRAM0726_;
    if ((unknownRAM0726_ & 0x0F) == 0) {
        unknownRAM0726_ = 0;
        ++unknownRAM0725_;
    }
    unknownRAM06A0_ = static_cast<uint8_t>((unknownRAM06A0_ + 1) & 0x1F);
}

// ---------------------------------------------------------------------------
// CODE_03A436 (line 4586): lay one metatile column.
// ---------------------------------------------------------------------------

void Game::LayColumnFramework() {
    if (unknownRAM0728_ != 0) {
        DecodeObjectStream();
    }
    nextColumnOfLevelData_.fill(0);

    // Scenery ($0742: 1-3): the 48-column pattern for this level type,
    // repeating every three screens.
    uint8_t y = unknownRAM0742_;
    if (y != 0) {
        uint8_t a = unknownRAM0725_;
        // CODE_03A450: A mod 3 (CMP/BMI then SBC/BPL).
        while (!(static_cast<uint8_t>(a - 3) & 0x80)) {
            a = static_cast<uint8_t>(a - 3);
            if (a & 0x80) {
                break;
            }
        }
        a = static_cast<uint8_t>((a << 4) + bus_.Read8(kROM_SceneryPatternOffsets - 1 + y) + unknownRAM0726_);
        uint8_t pattern = bus_.Read8(kROM_SceneryPatterns + a);
        if (pattern != 0) {
            uint8_t t = static_cast<uint8_t>((pattern & 0x0F) - 1);
            scratch00_ = t;
            uint8_t x = static_cast<uint8_t>((t << 1) + t); // 3 tiles per pattern
            y = static_cast<uint8_t>(pattern >> 4);        // start row
            scratch00_ = 0x03;
            for (;;) { // CODE_03A47F
                SetColumnTile(y, bus_.Read8(kROM_SceneryTiles + x));
                ++x;
                ++y;
                if (y == 0x0B) {
                    break;
                }
                if (--scratch00_ == 0) {
                    break;
                }
            }
        }
    }

    // Decorations ($0741: 1-3): a 13-row column pattern; water levels
    // alternate two variants, castles bump one tile.
    uint8_t x = unknownRAM0741_;
    if (x != 0) {
        y = bus_.Read8(kROM_DecorationOffsets + x);
        x = 0;
        do { // CODE_03A499
            uint8_t a = bus_.Read8(kROM_DecorationTiles + y);
            if (a != 0) {
                if (currentLevelType_ == 0) {
                    if (unknownRAM0EF0_ == 0) {
                        ++unknownRAM0EF0_;
                        a = static_cast<uint8_t>(a + 3); // INC; INC; INC
                    } else {
                        unknownRAM0EF0_ = 0;
                    }
                } else if (currentLevelType_ == 0x03 && a == 0x86) {
                    a = static_cast<uint8_t>(a + 2);
                }
                SetColumnTile(x, a);
            }
            ++y;
            ++x;
        } while (x != kColumnRows);
    }

    // CODE_03A4C7: ground/ceiling from the shape mask ($0727 -> two mask
    // bytes: rows 0-7 and 8-12).
    unknownRAM0109_ = 0;
    scratchF9_ = 0;
    unknownRAM0EE9_ = unknownRAM0EE8_;
    ++unknownRAM0EE8_;
    uint8_t ground;
    if (currentLevelType_ == 0 && currentWorld_ == 0x07) {
        ground = 0x65;
    } else {
        ground = bus_.Read8(kROM_GroundTilePerLevelType + currentLevelType_);
        if (unknownRAM0743_ != 0) {
            ground = 0x8C;
        }
    }
    scratch07_ = ground;
    x = 0;
    y = static_cast<uint8_t>(unknownRAM0727_ << 1);
    for (;;) { // CODE_03A4F7
        scratch00_ = bus_.Read8(kROM_GroundShapeMasks + y);
        ++y;
        scratch01_ = y;
        if (unknownRAM0743_ != 0 && x != 0) {
            scratch00_ &= 0x08; // bonus rooms: only the row-3 ceiling bit past row 0
        }
        for (uint8_t bit = 0; ; ++bit) { // CODE_03A510
            if (kRowBits[bit] & scratch00_) {
                uint8_t v;
                if (unknownRAM00BA_ == 0x03 && scratchF9_ != 0) {
                    scratch07_ = 0x68;
                    v = 0x68;
                } else {
                    v = scratch07_;
                }
                SetColumnTile(x, v);
                if (scratchF9_ != 0 && unknownRAM00BA_ == 0x03) {
                    uint8_t a = scratchF9_;
                    ++scratchF9_;
                    ++a;
                    if (a == 0) {
                        SetColumnTile(x, static_cast<uint8_t>(ColumnTile(x) + 1));
                        ++scratch07_;
                    }
                } else if (unknownRAM00BA_ == 0x03 && unknownRAM0109_ == 0 && !(unknownRAM0EE9_ & 0x01)) {
                    // CODE_03A544: the castle wall checkerboard.
                    SetColumnTile(x, static_cast<uint8_t>(ColumnTile(x) + 1));
                }
            } else {
                // CODE_03A55B
                scratchF9_ = 0xFE;
                ++unknownRAM0109_;
            }
            // CODE_03A562
            ++x;
            if (x == kColumnRows) {
                goto framework_done;
            }
            if (currentLevelType_ == 0x02 && x == 0x0B) {
                scratch07_ = 0x56; // underground floor
            }
            ++unknownRAM0EE9_;
            if (bit == 7) {
                break;
            }
        }
        y = scratch01_;
        if (y == 0) {
            break;
        }
    }
framework_done:
    // CODE_03A584: the bottom row's floor tile becomes its "left edge"
    // variant when it is the underground/night one.
    if (nextColumnOfLevelData_[12] == 0x56 || nextColumnOfLevelData_[12] == 0x72) {
        ++nextColumnOfLevelData_[12];
    }
    DecodeObjectStream();
    CopyColumnToMap16Buffer(Map16BufferOffset(unknownRAM06A0_));
}

uint16_t Game::Map16BufferOffset(uint8_t column) const {
    // CODE_03ACF6: DATA_03ACF2/DATA_03ACF4 -- the second screen's half of
    // the buffer starts $D0 in.
    uint8_t screen = static_cast<uint8_t>(column >> 4);
    return static_cast<uint16_t>((column & 0x0F) + (screen ? 0xD0 : 0x00));
}

void Game::CopyColumnToMap16Buffer(uint16_t offset) {
    // CODE_03A59F: store the column 16 bytes apart per row, dropping
    // anything below its class's clamp; stops dead once $0EC9 is set.
    uint16_t y = 0;
    for (uint8_t x = 0; x < kColumnRows; ++x) {
        if (unknownRAM0EC9_ != 0) {
            return;
        }
        uint8_t v = nextColumnOfLevelData_[x];
        if (v < kMap16BufferClamp[v >> 6]) {
            v = 0;
        }
        levelDataMap16_[static_cast<size_t>(offset + y)] = v;
        y = static_cast<uint16_t>(y + 0x10);
    }
}

// ---------------------------------------------------------------------------
// CODE_03A5CC (line 4829): the object-stream decoder. Five slots hold
// objects in progress ($1300,x = remaining width, $FF = free; $1305,x =
// the object's stream index). Objects are 2 bytes (X|Y, type|size) or
// 3 (a $xF X nibble marks the SMAS "alternate" objects); $FD ends the
// stream, type $D with bit 6 clear skips ahead to a screen, type $E
// with $0728 set is the area loop.
// ---------------------------------------------------------------------------

void Game::DecodeObjectStream() {
    for (;;) { // CODE_03A5CC
        int slot = 4;
        for (;;) { // CODE_03A5D1
            uint8_t x = static_cast<uint8_t>(slot);
            threeByteObjectFlag_ = 0;
            unknownRAM009E_ = x;
            unknownRAM0729_ = 0;
            uint16_t y = levelDataIndex_;
            uint8_t a = ReadLevelData(y);
            bool process = false;
            bool skip = false;
            if (a == 0xFD) {
                process = true;
            } else {
                if ((a & 0x0F) == 0x0F) {
                    ++threeByteObjectFlag_;
                }
                if (!(unknownRAM1300_[x] & 0x80)) {
                    process = true; // the slot is mid-object: keep drawing it
                } else {
                    if (threeByteObjectFlag_ != 0) {
                        ++y;
                    }
                    ++y;
                    if (ReadLevelData(y) & 0x80) { // "next screen" bit
                        if (unknownRAM072B_ == 0) {
                            ++unknownRAM072B_;
                            ++unknownRAM072A_;
                        }
                    }
                    y = levelDataIndex_;
                    a = static_cast<uint8_t>(ReadLevelData(y) & 0x0F);
                    bool compare = true;
                    if (a == 0x0D) {
                        uint8_t second = ReadLevelData(static_cast<uint16_t>(y + 1));
                        if (!(second & 0x40) && unknownRAM072B_ == 0) {
                            // Screen-skip command: jump the stream's screen.
                            if (threeByteObjectFlag_ != 0) {
                                ++y;
                            }
                            ++y;
                            unknownRAM072A_ = static_cast<uint8_t>(ReadLevelData(y) & 0x1F);
                            ++unknownRAM072B_;
                            skip = true;
                            compare = false;
                        }
                    } else if (a == 0x0E) {
                        if (unknownRAM0728_ != 0) {
                            process = true;
                            compare = false;
                        }
                    }
                    if (compare) { // CODE_03A63D
                        if (unknownRAM072A_ < unknownRAM0725_) {
                            ++unknownRAM0729_;
                            skip = true;
                        } else {
                            process = true;
                        }
                    }
                }
            }
            if (process) {
                ProcessObject(x); // CODE_03A645
            } else if (skip) {
                SkipObject();     // CODE_03A64F
            }
            // CODE_03A652: X is reloaded from $9E, which the area-loop
            // command zeroes -- the DEX then ends the slot loop early.
            x = static_cast<uint8_t>(unknownRAM009E_);
            if (!(unknownRAM1300_[x] & 0x80)) {
                --unknownRAM1300_[x];
            }
            slot = static_cast<int>(x) - 1;
            if (slot < 0) {
                break;
            }
        }
        // CODE_03A662
        if (unknownRAM0729_ == 0 && unknownRAM0728_ == 0) {
            return;
        }
    }
}

void Game::SkipObject() {
    // CODE_03A675: past this object in the stream.
    levelDataIndex_ = static_cast<uint16_t>(levelDataIndex_ + 2);
    if (threeByteObjectFlag_ != 0) {
        ++levelDataIndex_;
    }
    unknownRAM072B_ = 0;
    threeByteObjectFlag_ = 0;
}

void Game::ProcessObject(uint8_t slot) {
    // CODE_03A693 (line 4929): classify the object at the slot's (or the
    // stream's) index into a handler number, claim the slot for it when
    // its column is reached, and dispatch.
    uint8_t x = slot;
    uint16_t y = (unknownRAM1300_[x] & 0x80) ? levelDataIndex_ : ObjectSlotIndex(x);
    if (unknownRAM0F82_ != 0) {
        ClearLevelDataForEnding(); // CODE_048817
        unknownRAM0F82_ = 0;
        return;
    }
    scratchF7_ = y;
    useAlternateObjectsFlag_ = 0;
    threeByteObjectFlag_ = 0;
    uint8_t base = 0x10; // LDX #$0010 -> $07: the handler-table base
    uint8_t a = ReadLevelData(y);
    if (a == 0xFD) {
        return; // CODE_03A672
    }
    a &= 0x0F;
    if (a == 0x0F) {
        ++useAlternateObjectsFlag_;
    } else {
        base = (a == 0x0C) ? 0x08 : 0x00;
    }
    scratch07_ = base;
    x = static_cast<uint8_t>(unknownRAM009E_);
    uint8_t value;
    if (a == 0x0E) {
        scratch07_ = 0;
        value = 0x2E; // SMB1_ExtObj2E_ChangeSceneryCommand
    } else if (a == 0x0D) {
        scratch07_ = 0x22;
        if (useAlternateObjectsFlag_ != 0) {
            ++y;
        }
        ++y;
        uint8_t b = ReadLevelData(y);
        if (!(b & 0x40)) {
            return; // CODE_03A766: a screen-skip, not an object
        }
        b &= 0x7F;
        if (b == 0x4B) {
            ++unknownRAM0745_;
        }
        value = static_cast<uint8_t>(b & 0x3F);
    } else if (a < 0x0C) {
        if (useAlternateObjectsFlag_ != 0) {
            ++y;
        }
        ++y;
        uint8_t b = ReadLevelData(y);
        if ((b & 0x70) == 0) {
            scratch07_ = 0x16; // the single-block objects
            value = static_cast<uint8_t>(b & 0x0F);
        } else {
            scratch00_ = static_cast<uint8_t>(b & 0x70);
            if (scratch00_ == 0x70 && (b & 0x08)) {
                scratch00_ = 0; // $78-$7F: enterable pipe
            }
            value = static_cast<uint8_t>(scratch00_ >> 4); // CODE_03A743
        }
    } else {
        // CODE_03A739: types $C (X = 8) and $F (alternate).
        if (useAlternateObjectsFlag_ != 0) {
            ++y;
        }
        ++y;
        value = static_cast<uint8_t>((ReadLevelData(y) & 0x70) >> 4);
    }
    // CODE_03A747
    scratch00_ = value;
    if (unknownRAM1300_[x] & 0x80) {
        // The slot is free: is this object's column here yet?
        if (unknownRAM072A_ == unknownRAM0725_) {
            // CODE_03A769
            if (unknownRAM0728_ != 0) {
                unknownRAM0728_ = 0;
                unknownRAM0729_ = 0;
                unknownRAM009E_ = 0;
                return; // SMB1_ExtObj2D_AreaLoopCommand
            }
            // CODE_03A77D
            y = levelDataIndex_;
            if (static_cast<uint8_t>((ReadLevelData(y) & 0xF0) >> 4) != unknownRAM0726_) {
                return;
            }
        } else {
            y = levelDataIndex_;
            if ((ReadLevelData(y) & 0x0F) != 0x0E) {
                return;
            }
            if (unknownRAM0728_ == 0) {
                return;
            }
        }
        // CODE_03A78D: claim the slot at this stream position and step
        // the stream past the object.
        if (debugObjectHook_) debugObjectHook_(levelDataIndex_, unknownRAM072A_, unknownRAM0726_); // not in the cartridge
        SetObjectSlotIndex(x, levelDataIndex_);
        if (useAlternateObjectsFlag_ != 0) {
            ++threeByteObjectFlag_;
        }
        SkipObject();
    }
    // CODE_03A7A6
    if (useAlternateObjectsFlag_ != 0) {
        LoadAlternateObject(scratchF7_, x); // CODE_048E15
        return;
    }
    DispatchExtendedObject(static_cast<uint8_t>(scratch00_ + scratch07_), x); // CODE_03A7B3
}

// ---------------------------------------------------------------------------
// Handler helpers
// ---------------------------------------------------------------------------

void Game::StoreColumnRun(uint8_t tile, uint8_t row, uint8_t count) {
    // CODE_03AC78 (line 6015): store `tile` into rows row..row+count
    // (clamped to 12) unless the row already holds something the object
    // must not overwrite: a mushroom-platform edge ($1B/$1E/$46/$4A), any
    // $E7+ tile, or a floor tile ($56/$57) when placing a $50.
    unknownRAM0735_ = count;
    uint8_t x = row;
    for (;;) {
        uint8_t cur = ColumnTile(x);
        bool keep;
        if (cur == 0) {
            keep = false;
        } else if (cur == 0x1B || cur == 0x1E) {
            keep = true;
        } else if (cur == 0xE7) {
            keep = false;
        } else if (cur == 0x46 || cur == 0x4A) {
            keep = true;
        } else if (cur >= 0xE7) {
            keep = true;
        } else if (cur == 0x57 || cur == 0x56) {
            keep = (tile == 0x50);
        } else {
            keep = false;
        }
        if (!keep) {
            SetColumnTile(x, tile);
        }
        ++x;
        if (x >= kColumnRows) {
            return;
        }
        uint8_t y = static_cast<uint8_t>(unknownRAM0735_ - 1);
        if (y & 0x80) {
            return;
        }
        unknownRAM0735_ = y;
    }
}

bool Game::ClaimObjectSlot(uint8_t slot, uint8_t size) {
    // CODE_03ACB6: a free slot takes the object's size as its countdown
    // (carry set); an active one is left alone (carry clear).
    if (!(unknownRAM1300_[slot] & 0x80)) {
        return false;
    }
    unknownRAM1300_[slot] = size;
    return true;
}

uint8_t Game::ReadObjectHeader(uint8_t slot) {
    // CODE_03ACC2: row nibble of the first byte -> $07, size nibble of
    // the second byte -> Y.
    uint16_t y = ObjectSlotIndex(slot);
    scratch07_ = static_cast<uint8_t>(ReadLevelData(y) & 0x0F);
    return static_cast<uint8_t>(ReadLevelData(static_cast<uint16_t>(y + 1)) & 0x0F);
}

bool Game::ReadObjectHeaderAndClaimSlot(uint8_t slot, uint8_t& size) {
    // CODE_03ACB3.
    size = ReadObjectHeader(slot);
    return ClaimObjectSlot(slot, size);
}

bool Game::FindFreeSpriteSlotFromStart(uint8_t& slot) {
    // CODE_03AA5E: slots 0-7; leaves X = 8 (carry set) when all are used.
    for (uint8_t x = 0; x < 8; ++x) {
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + x)) == 0) {
            slot = x;
            return true;
        }
    }
    slot = 8;
    return false;
}

bool Game::FindFreeSpriteSlotFromEnd(uint8_t& slot) {
    // CODE_03AA6B: slots 8-0; X wraps to $FF (carry set) when none is free.
    for (int x = 8; x >= 0; --x) {
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + x)) == 0) {
            slot = static_cast<uint8_t>(x);
            return true;
        }
    }
    slot = 0xFF;
    return false;
}

void Game::RemoveSpritesOfID(uint8_t id) {
    // CODE_03A885: clear the exists flag of every sprite with this ID.
    for (int x = 8; x >= 0; --x) {
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + x)) == id) {
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + x), 0x00);
        }
    }
}

void Game::InitializePiranhaPlant(uint8_t slot) {
    // SMB1_NorSpr00D_PiranhaPlant_InitializationRt ($03CB99): moving up,
    // its Y position doubles as the "resting" position, hitbox size $0C.
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XSpeed + slot), 0x01);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteStatusFlags + slot), 0x00);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YSpeed + slot), 0x00);
    uint8_t yPos = ReadRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot));
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SubYSpeed + slot), yPos);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SubYPos + slot), static_cast<uint8_t>(yPos - 0x18));
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_HitboxSizeIndex + slot), 0x0C); // CODE_03CBFC
}

void Game::ClearLevelDataForEnding() {
    // CODE_048817 (line 19823): blank the second screen's half of the
    // Map16 buffer ($05D0-$069F) except a few castle floor/wall tiles,
    // and freeze the pipeline ($0EC9).
    for (size_t x = 0; x < 16; ++x) {
        for (size_t row = 0; row < kColumnRows; ++row) {
            levelDataMap16_[0xD0 + row * 0x10 + x] = 0;
        }
    }
    for (uint16_t address : {0x0640, 0x0641, 0x0642, 0x0673, 0x0674, 0x0675, 0x0676,
                             0x0649, 0x064A, 0x064B, 0x064C, 0x064D, 0x064E}) {
        levelDataMap16_[static_cast<size_t>(address - 0x0500)] = 0x68;
    }
    unknownRAM0EC9_ = 0x01;
}

// ---------------------------------------------------------------------------
// CODE_03A7B3 -> DATA_03A7C9: the SMB1_ExtObjXX handlers (lines 5186-6015).
// `slot` is the object's decoder slot (X), scratch00_ its value nibble
// and scratch07_ the handler-table base on entry (the handlers reuse $07
// as the object's row once ReadObjectHeader runs).
// ---------------------------------------------------------------------------

void Game::DispatchExtendedObject(uint8_t index, uint8_t slot) {
    const uint8_t x0 = slot;
    uint8_t y = 0;

    // CODE_03A96E: a run from the object's row, rows [row, row+0].
    auto storeAtRow = [&](uint8_t tile) { StoreColumnRun(tile, scratch07_, 0x00); };
    // CODE_03A968: a run from the row after x to the bottom.
    auto storeBelow = [&](uint8_t tile, uint8_t x) { StoreColumnRun(tile, static_cast<uint8_t>(x + 1), 0x0F); };
    // CODE_03AB77: a horizontal row object (claim the slot, store one tile).
    auto rowObject = [&](uint8_t tile) {
        uint8_t size;
        ReadObjectHeaderAndClaimSlot(x0, size);
        StoreColumnRun(tile, scratch07_, 0x00);
    };
    // CODE_03AB8F: a vertical column object (rows row..row+size).
    auto columnObject = [&](uint8_t tile) {
        uint8_t size = ReadObjectHeader(x0);
        StoreColumnRun(tile, scratch07_, size);
    };
    // CODE_03AC2A: one block tile at the object's row.
    auto blockObject = [&](uint8_t tileIndex) {
        uint8_t tile = tileIndex < sizeof(kBlockTiles) ? kBlockTiles[tileIndex] : 0;
        ReadObjectHeader(x0);
        SetColumnTile(scratch07_, tile);
    };
    // CODE_03AC18: a brick block; the overworld set is 5 entries in.
    auto brickBlock = [&]() {
        scratch07_ = scratch00_;
        uint8_t a = (currentLevelType_ == 0x01) ? 0x00 : 0x05;
        blockObject(static_cast<uint8_t>(a + scratch07_));
    };

    switch (index) {
        case 0x00: // SMB1_ExtObj00_EnterablePipe ($03A9F7)
        case 0x07: { // SMB1_ExtObj07_Pipe
            // CODE_03AA4D
            ClaimObjectSlot(x0, 0x01);
            y = ReadObjectHeader(x0);
            scratch06_ = static_cast<uint8_t>(y & 0x07);
            y = unknownRAM1300_[x0];
            if (scratch00_ != 0) {
                y = static_cast<uint8_t>(y + 4);
            }
            uint8_t saved = y;
            // A piranha plant in every pipe outside 1-1, if a sprite slot is free.
            if ((currentLevel_ | currentWorld_) != 0 && unknownRAM1300_[x0] != 0) {
                uint8_t s;
                if (FindFreeSpriteSlotFromEnd(s)) {
                    uint16_t xPos = static_cast<uint16_t>(ObjectXPositionInScreen() + 8);
                    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosLo + s), static_cast<uint8_t>(xPos & 0xFF));
                    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + s), static_cast<uint8_t>(unknownRAM0725_ + (xPos >> 8)));
                    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosHi + s), 0x01);
                    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + s), 0x01);
                    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + s), ObjectYPosition());
                    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + s), kSpriteID_PiranhaPlant);
                    InitializePiranhaPlant(s);
                }
            }
            // CODE_03AA39
            y = saved;
            uint8_t x = scratch07_;
            SetColumnTile(x, y < 8 ? kPipeTiles[y] : 0);
            ++x;
            uint8_t body = (y + 2) < 8 ? kPipeTiles[y + 2] : 0;
            StoreColumnRun(body, x, static_cast<uint8_t>(scratch06_ - 1));
            break;
        }
        case 0x01: { // SMB1_ExtObj01_GrassyOrMushroomPlatform ($03A8AF) -> DATA_03A8C1 by $0733
            switch (unknownRAM0733_) {
                case 0: { // CODE_03A8C7: mushroom/tree-top platform
                    y = ReadObjectHeader(x0);
                    unknownRAM0ECA_ = x0;
                    uint8_t a = unknownRAM1300_[x0];
                    if (a == 0) {
                        storeAtRow(0x1C); // right edge
                        break;
                    }
                    if (a & 0x80) {
                        unknownRAM1300_[x0] = y;
                        a = static_cast<uint8_t>(unknownRAM0725_ | unknownRAM0726_);
                        if (a != 0) {
                            storeAtRow(0x1A); // left edge
                            break;
                        }
                    }
                    // CODE_03A8E5: the middle, with the stalk below.
                    unknownRAM0ECB_ = a;
                    uint8_t x = scratch07_;
                    SetColumnTile(x, 0x1B);
                    uint8_t yy = static_cast<uint8_t>(x + 1);
                    x = unknownRAM0ECA_;
                    --unknownRAM0ECB_;
                    if (unknownRAM0ECB_ != 0) {
                        if (unknownRAM130F_[x] == 0) {
                            ++unknownRAM130F_[x];
                            SetColumnTile(yy, 0x45);
                            a = 0x49;
                        } else {
                            SetColumnTile(yy, 0x46);
                            a = 0x4A;
                        }
                    } else {
                        if (unknownRAM130F_[x] != 0) {
                            unknownRAM130F_[x] = 0;
                            SetColumnTile(yy, 0x47);
                            a = 0x4B;
                        } else {
                            unknownRAM130F_[x] = 0;
                            SetColumnTile(yy, 0x48);
                            a = 0x4C;
                        }
                    }
                    storeBelow(a, yy); // CODE_03A92E -> CODE_03A968
                    break;
                }
                case 1: { // CODE_03A937: cloud/tree platform with a trunk in the middle
                    bool fresh = ReadObjectHeaderAndClaimSlot(x0, y);
                    scratch06_ = y;
                    if (fresh) {
                        unknownRAM1314_[x0] = static_cast<uint8_t>(unknownRAM1300_[x0] >> 1);
                        storeAtRow(0x1D);
                        break;
                    }
                    uint8_t a = 0x1F;
                    y = unknownRAM1300_[x0];
                    if (y == 0) {
                        storeAtRow(a);
                        break;
                    }
                    scratch06_ = unknownRAM1314_[x0];
                    uint8_t x = scratch07_;
                    SetColumnTile(x, 0x1E);
                    if (y != scratch06_) {
                        break; // CODE_03A98C
                    }
                    ++x;
                    SetColumnTile(x, 0x4F);
                    storeBelow(0x50, x);
                    break;
                }
                case 2: { // CODE_03AB99: bullet-bill shooter
                    y = ReadObjectHeader(x0);
                    uint8_t x = scratch07_;
                    SetColumnTile(x, 0x6C);
                    ++x;
                    int8_t remaining = static_cast<int8_t>(y - 1);
                    if (remaining >= 0) {
                        SetColumnTile(x, 0x6D);
                        ++x;
                        --remaining;
                        if (remaining >= 0) {
                            StoreColumnRun(0x6E, x, static_cast<uint8_t>(remaining));
                        }
                    }
                    // CODE_03ABB5: register the shooter's position.
                    uint8_t i = unknownRAM026A_ % 6;
                    bulletShooterYPosLo_[i] = ObjectYPosition();
                    bulletShooterXPosHi_[i] = unknownRAM0725_;
                    bulletShooterXPosLo_[i] = ObjectXPositionInScreen();
                    ++i;
                    if (i >= 0x06) {
                        i = 0;
                    }
                    unknownRAM026A_ = i;
                    break;
                }
                default:
                    break;
            }
            break;
        }
        case 0x02: { // SMB1_ExtObj02_RowOfBricks ($03AB63)
            y = currentLevelType_;
            if (unknownRAM0743_ != 0) {
                y = 0x04;
            }
            rowObject(kBrickTiles[y]);
            break;
        }
        case 0x03: // SMB1_ExtObj03_RowOfStoneBlocks
            rowObject(kStoneTiles[currentLevelType_ & 0x03]);
            break;
        case 0x04: // SMB1_ExtObj04_RowOfCoins ($03AB2A)
            rowObject(kCoinTiles[currentLevelType_ & 0x03]);
            break;
        case 0x05: // SMB1_ExtObj05_ColumnOfBricks ($03AB83)
            columnObject(kBrickTiles[currentLevelType_ & 0x03]);
            break;
        case 0x06: // SMB1_ExtObj06_ColumnOfStoneBlocks
            columnObject(kStoneTiles[currentLevelType_ & 0x03]);
            break;
        case 0x08: { // SMB1_ExtObj08_Hole ($03AC3F)
            bool fresh = ReadObjectHeaderAndClaimSlot(x0, y);
            if (fresh && currentLevelType_ == 0) {
                // A whirlpool over every water-level hole.
                uint8_t i = unknownRAM026A_ % 6;
                uint8_t xPos = ObjectXPositionInScreen();
                bulletShooterXPosLo_[i] = static_cast<uint8_t>(xPos - 0x10);
                bulletShooterXPosHi_[i] = static_cast<uint8_t>(unknownRAM0725_ - (xPos < 0x10 ? 1 : 0));
                y = static_cast<uint8_t>(y + 2);
                bulletShooterYPosLo_[i] = static_cast<uint8_t>(y << 4);
                ++i;
                if (i >= 0x05) {
                    i = 0;
                }
                unknownRAM026A_ = i;
            }
            // CODE_03AC70
            StoreColumnRun(0x00, 0x08, 0x0F);
            break;
        }
        case 0x09: { // SMB1_ExtObj09_PulleyRope ($03A978)
            bool fresh = ReadObjectHeaderAndClaimSlot(x0, y);
            y = 0;
            if (!fresh) {
                y = 1;
                if (unknownRAM1300_[x0] == 0) {
                    y = 2;
                }
            }
            SetColumnTile(0, kPulleyRopeTiles[y]);
            break;
        }
        case 0x0A: // SMB1_ExtObj0A_Bridge_Y07 ($03AAB0)
        case 0x0B: // SMB1_ExtObj0B_Bridge_Y08
        case 0x0C: { // SMB1_ExtObj0C_Bridge_Y10
            uint8_t row = (index == 0x0A) ? 0x06 : (index == 0x0B) ? 0x07 : 0x09;
            ReadObjectHeaderAndClaimSlot(x0, y);
            uint8_t a;
            if (unknownRAM1300_[x0] != 0) {
                if (unknownRAM130F_[x0] == 0) {
                    ++unknownRAM130F_[x0];
                    a = 0x0E;
                } else {
                    a = 0x0D;
                }
            } else {
                unknownRAM130F_[x0] = 0;
                a = 0x0F;
            }
            SetColumnTile(row, a);
            StoreColumnRun(0x6B, static_cast<uint8_t>(row + 1), 0x00);
            break;
        }
        case 0x0D: { // SMB1_ExtObj0D_WaterOrLavaHole ($03AA7E)
            ReadObjectHeaderAndClaimSlot(x0, y);
            uint8_t x = 0x0A;
            if (currentLevelType_ == 0x03) {
                ++x;
            }
            y = currentLevelType_ & 0x03;
            SetColumnTile(x, kHoleSurfaceTiles[y]);
            ++x;
            StoreColumnRun(kHoleFillTiles[y >> 1], x, 0x01);
            break;
        }
        case 0x0E: // SMB1_ExtObj0E_RowOfCoinQuestionBlocks_Y03 ($03AA9E)
        case 0x0F: { // SMB1_ExtObj0F_RowOfCoinQuestionBlocks_Y07
            uint8_t row = (index == 0x0E) ? 0x03 : 0x07;
            ReadObjectHeaderAndClaimSlot(x0, y);
            SetColumnTile(row, 0xE7);
            break;
        }
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15:
            break; // SMB1_ExtObj10-15_Unused ($03A827: RTS)
        case 0x16: // SMB1_ExtObj16_QuestionBlockWithPowerup ($03AC0F)
        case 0x17: // SMB1_ExtObj17_QuestionBlockWithCoin
        case 0x18: // SMB1_ExtObj18_InvisibleCoinBlock
            blockObject(scratch00_); // CODE_03AC38: Y = $00
            break;
        case 0x19: // SMB1_ExtObj19_Invisible1upBlock ($03AC05)
            if (canFindHidden1upFlag_ == 0) {
                break;
            }
            canFindHidden1upFlag_ = 0;
            brickBlock();
            break;
        case 0x1A: // SMB1_ExtObj1A_BrickBlockWithPowerup
        case 0x1B: // SMB1_ExtObj1B_BrickBlockWithVine
        case 0x1C: // SMB1_ExtObj1C_BrickBlockWithStar
        case 0x1E: // SMB1_ExtObj1E_BrickBlockWith1up
            brickBlock();
            break;
        case 0x1D: // SMB1_ExtObj1D_BrickBlockWith10Coins
            tenCoinBlockHasBeenHitFlag_ = 0;
            brickBlock();
            break;
        case 0x1F: { // SMB1_ExtObj1F_LeftFacingEnterablePipe ($03A98D)
            ReadObjectHeader(x0);
            uint8_t x = scratch07_;
            SetColumnTile(x, 0x75);
            SetColumnTile(static_cast<uint8_t>(x + 1), 0x76);
            break;
        }
        case 0x20: // SMB1_ExtObj20_FirebarBlock ($03AB4E)
            ReadObjectHeader(x0);
            storeAtRow(0xFC);
            break;
        case 0x21: { // SMB1_ExtObj21_RedSpringBoard ($03ABD5)
            ReadObjectHeader(x0);
            uint8_t s;
            if (!FindFreeSpriteSlotFromStart(s)) {
                break; // USA arm: BCS CODE_03AC04
            }
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosLo + s), ObjectXPositionInScreen());
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + s), unknownRAM0725_);
            uint8_t yPos = ObjectYPosition();
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + s), yPos);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XSpeed + s), yPos);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + s), kSpriteID_RedSpringboard);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosHi + s), 0x01);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + s),
                     static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + s)) + 1));
            uint8_t x = scratch07_;
            SetColumnTile(x, 0x6F);
            SetColumnTile(static_cast<uint8_t>(x + 1), 0x70);
            break;
        }
        case 0x22: { // SMB1_ExtObj22_JPipe ($03A9A0)
            ClaimObjectSlot(x0, 0x03);
            scratch05_ = 0x08; // LDY #$0A; DEY; DEY
            y = unknownRAM1300_[x0];
            scratch06_ = y;
            uint8_t x = static_cast<uint8_t>(scratch05_ + 1);
            bool carry;
            uint8_t top = y < 4 ? kJPipeTopTiles[y] : 0;
            if (top != 0) {
                StoreColumnRun(top, 0x00, scratch05_);
                carry = false;
            } else {
                carry = true;
            }
            y = scratch06_ & 0x03;
            SetColumnTile(x, kJPipeLeftTiles[y]);
            SetColumnTile(static_cast<uint8_t>(x + 1), kJPipeRightTiles[y]); // $06A2,x
            if (carry) {
                break;
            }
            for (uint8_t row = 0; row <= 6; ++row) {
                SetColumnTile(row, 0x00);
            }
            SetColumnTile(7, kPipeTiles[y]); // $06A8 = DATA_03A9EF,y
            break;
        }
        case 0x23: { // SMB1_ExtObj23_Flagpole ($03AAE4)
            SetColumnTile(0, 0x28);
            StoreColumnRun(0x29, 0x01, 0x08);
            SetColumnTile(10, 0x64); // $06AB
            // The flagpole sprite goes in slot 5 (USA arm).
            uint8_t xPos = ObjectXPositionInScreen();
            WriteRam(kRAM_NorSpr_XPosLo + 5, static_cast<uint8_t>(xPos - 8));
            WriteRam(kRAM_NorSpr_XPosHi + 5, static_cast<uint8_t>(unknownRAM0725_ - (xPos < 8 ? 1 : 0)));
            WriteRam(kRAM_NorSpr_YPosLo + 5, 0x30);
            goalFlagScoreYPosLo_ = 0xB0;
            WriteRam(kRAM_NorSpr_SpriteID + 5, kSpriteID_Flagpole);
            WriteRam(kRAM_NorSpr_SpriteSlotExistsFlag + 5,
                     static_cast<uint8_t>(ReadRam(kRAM_NorSpr_SpriteSlotExistsFlag + 5) + 1)); // INC $15
            unknownRAM0FB4_.fill(0xFF);
            break;
        }
        case 0x24: // SMB1_ExtObj24_Axe ($03AB3E)
            stripeImageToUpload_ = 0x08;
            [[fallthrough]];
        case 0x25: { // SMB1_ExtObj25_AxeChain -> CODE_03AB44
            y = scratch00_;
            if (y >= 2 && y <= 4) {
                StoreColumnRun(kCastleObjectTiles[y - 2], kCastleObjectRows[y - 2], 0x00);
            }
            break;
        }
        case 0x26: { // SMB1_ExtObj26_BowserBridge ($03AB38)
            ClaimObjectSlot(x0, 0x0C);
            y = scratch00_;
            if (y >= 2 && y <= 4) {
                StoreColumnRun(kCastleObjectTiles[y - 2], kCastleObjectRows[y - 2], 0x00);
            }
            break;
        }
        case 0x27: { // SMB1_ExtObj27_WarpZoneScrollStop ($03A862)
            uint8_t x = 0x04;
            if (currentWorld_ != 0) {
                ++x;
                if (currentLevelType_ == 0x01) {
                    ++x;
                }
            }
            warpZoneActiveFlag_ = x;
            BufferStatusBarText(x); // CODE_039109: the "WELCOME TO WARP ZONE!" text
            RemoveSpritesOfID(kSpriteID_PiranhaPlant);
            disableScrollingFlag_ ^= 0x01;
            break;
        }
        case 0x28: // SMB1_ExtObj28_ScrollStop
        case 0x29: // SMB1_ExtObj29_ScrollStop
            disableScrollingFlag_ ^= 0x01;
            break;
        case 0x2A: // SMB1_ExtObj2A_FlyingCheepCheepGenerator ($03A89A)
        case 0x2B: // SMB1_ExtObj2B_SwimmingCheepCheepOrBulletBillGenerator
        case 0x2C: { // SMB1_ExtObj2C_DisableGenerators
            uint8_t x = scratch00_;
            uint8_t a = (x >= 8 && x <= 10) ? kGeneratorSpriteIDs[x - 8] : 0;
            for (int yy = 8; yy >= 0; --yy) {
                if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + yy)) == a) {
                    a = 0; // already spawned
                    break;
                }
            }
            spriteToSpawnFromGeneratorObject_ = a;
            break;
        }
        case 0x2D: // SMB1_ExtObj2D_AreaLoopCommand: handled by ProcessObject
            break;
        case 0x2E: { // SMB1_ExtObj2E_ChangeSceneryCommand ($03A828)
            uint16_t yy = static_cast<uint16_t>(ObjectSlotIndex(x0) + 1);
            uint8_t b = ReadLevelData(yy);
            if (b & 0x40) {
                // CODE_03A850: new decoration type
                uint8_t a = static_cast<uint8_t>(b & 0x07);
                if (a >= 0x04) {
                    unknownRAM0744_ = static_cast<uint8_t>(a & 0x04);
                    a = 0;
                }
                unknownRAM0741_ = a;
            } else {
                unknownRAM0727_ = static_cast<uint8_t>(b & 0x0F);
                unknownRAM0742_ = static_cast<uint8_t>((b & 0x30) >> 4);
            }
            break;
        }
        default:
            break; // beyond DATA_03A7C9's 47 entries: the data never does this
    }
}

// ---------------------------------------------------------------------------
// CODE_048E15 (line 20440): the SMAS "alternate" objects (3-byte, X nibble
// $F). The third byte's low 7 bits index DATA_048E43 as a word table, so
// only even values name a handler.
// ---------------------------------------------------------------------------

uint8_t Game::ReadAlternateObjectHeader(uint8_t slot) {
    // CODE_0491C0: the second byte's high nibble is the row -> $07, its
    // low nibble the size -> Y.
    uint16_t y = static_cast<uint16_t>(ObjectSlotIndex(slot) + 1);
    uint8_t b = bus_.Read8(scratchF3_ + y);
    scratch07_ = static_cast<uint8_t>(b >> 4);
    return static_cast<uint8_t>(b & 0x0F);
}

void Game::LoadAlternateObject(uint16_t index, uint8_t slot) {
    index = static_cast<uint16_t>(index + 2);
    scratchF3_ = levelDataPointer_;
    uint8_t id = static_cast<uint8_t>(bus_.Read8(scratchF3_ + index) & 0x7F);
    if ((id & 0x01) || (id >> 1) >= 48) {
        return; // a misaligned table read: the data never does this
    }
    const uint8_t x0 = slot;
    uint8_t y;
    switch (id >> 1) {
        case 0: // CODE_048EB5
            StoreColumnRun(0x40, 0x00, 0x0F);
            break;
        case 8: // CODE_048EBB
            StoreColumnRun(0x44, 0x01, 0x0F);
            y = ReadAlternateObjectHeader(x0);
            StoreColumnRun(0x40, 0x01, y);
            break;
        case 9: // CODE_048EA5
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            SetColumnTile(scratch07_, 0x00);
            break;
        case 16: { // CODE_048F44: a tile-table object (DATA_048ED6) that also spawns the goal object
            y = ReadAlternateObjectHeader(x0);
            scratch07_ = y;
            unknownRAM0EE7_ = 0;
            uint8_t count = (y != 0) ? y : 0x08;
            ++count;
            ClaimObjectSlot(x0, count);
            uint8_t ty = unknownRAM1300_[x0];
            uint8_t x = scratch07_;
            scratch06_ = 0x16;
            while (x != 0x0B && x < kColumnRows) { // CODE_048F60
                SetColumnTile(x, bus_.Read8(kROM_AlternateObjectTiles + ty));
                ++x;
                if (scratch06_ != 0) {
                    ty = static_cast<uint8_t>(ty + 0x0A);
                    --scratch06_;
                }
            }
            if (scratch07_ != 0 && unknownRAM1300_[x0] == 0) {
                SetColumnTile(10, 0x00); // STZ $06AB
            }
            if (unknownRAM0725_ != 0 && unknownRAM1300_[x0] == 0x05) {
                uint8_t xPos = ObjectXPositionInScreen();
                uint8_t s;
                FindFreeSpriteSlotFromStart(s); // the result is used even when none is free (slot 8)
                uint16_t sum = static_cast<uint16_t>(xPos + 8);
                WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosLo + s), static_cast<uint8_t>(sum & 0xFF));
                WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + s), static_cast<uint8_t>(unknownRAM0725_ + (sum >> 8)));
                WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosHi + s), 0x01);
                WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + s), 0x01);
                WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + s), 0x90);
                WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + s), kSpriteID_GoalObject);
                ++unknownRAM0EE7_;
                if (scratch07_ != 0) {
                    ++unknownRAM0EE7_;
                }
            }
            // CODE_048FBF
            if (unknownRAM0725_ != 0 && ColumnTile(11) == 0x56) {
                SetColumnTile(11, 0xFB); // $06AC
            }
            break;
        }
        case 20: { // CODE_048FD2: alternate two tiles (col[0], col[0]-1 or +1 for $65) down the column
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            uint8_t first = ColumnTile(0);
            uint8_t second = (first == 0x65) ? static_cast<uint8_t>(first + 1) : static_cast<uint8_t>(first - 1);
            y = scratch07_;
            bool odd = (scratch07_ & 0x01) != 0;
            for (;;) {
                if (odd) { // CODE_048FEF
                    SetColumnTile(y, second);
                    if (--unknownRAM1300_[x0] & 0x80) {
                        break;
                    }
                    ++y;
                }
                // CODE_048FFA
                SetColumnTile(y, first);
                if (--unknownRAM1300_[x0] & 0x80) {
                    break;
                }
                ++y;
                odd = true;
            }
            break;
        }
        case 24: { // CODE_04901B: a 9-step staircase
            y = ReadAlternateObjectHeader(x0);
            if (ClaimObjectSlot(x0, y)) {
                unknownRAM0734_ = 0x09;
            }
            --unknownRAM0734_;
            y = unknownRAM0734_;
            if (y < 9) {
                StoreColumnRun(0x64, kStairStartRows[y], kStairRunLengths[y]);
            }
            break;
        }
        case 25: { // CODE_04903E
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            bool skipCheck = false;
            if (unknownRAM1300_[x0] == 0) {
                SetColumnTile(y, 0xF3);
                ++y;
                if (ColumnTile(y) == 0) {
                    SetColumnTile(y, 0xF4);
                    ++y;
                }
            } else {
                // CODE_04905F
                if (ColumnTile(y) != 0) {
                    skipCheck = true;
                } else {
                    SetColumnTile(y, 0xF5);
                }
            }
            for (;;) { // CODE_049069
                if (!skipCheck && ColumnTile(y) == 0) {
                    SetColumnTile(y, 0xF6);
                }
                skipCheck = false;
                ++y; // CODE_049073
                if (y == kColumnRows) {
                    break;
                }
            }
            break;
        }
        case 26: { // CODE_04907A
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            SetColumnTile(y, 0x67);
            y = static_cast<uint8_t>(y + 2);
            while (y < kColumnRows && (ColumnTile(y) == 0x65 || ColumnTile(y) == 0x66)) { // CODE_04908A
                SetColumnTile(y, 0x67);
                y = static_cast<uint8_t>(y + 2);
            }
            break;
        }
        case 27: { // CODE_0490A0
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            SetColumnTile(y, 0xF7);
            ++y;
            while (y != kColumnRows) { // CODE_0490AF
                if (ColumnTile(y) == 0xEB) {
                    break;
                }
                SetColumnTile(y, 0xF8);
                ++y;
            }
            break;
        }
        case 28: { // CODE_0490C2
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            if (ColumnTile(y) != 0xFC) {
                SetColumnTile(y, 0xF9);
            }
            ++y;
            while (y != kColumnRows) { // CODE_0490D8
                if (ColumnTile(y) == 0xF0) {
                    break;
                }
                SetColumnTile(y, 0xFA);
                ++y;
            }
            break;
        }
        case 29: { // CODE_0490EB
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            if (unknownRAM1300_[x0] == 0) {
                SetColumnTile(y, 0x02);
                SetColumnTile(static_cast<uint8_t>(y + 1), 0xED);
            } else {
                uint8_t a = (ColumnTile(y) == 0x68) ? 0xEE : 0xEB;
                SetColumnTile(y, a);
                SetColumnTile(static_cast<uint8_t>(y + 1), 0xEC);
                SetColumnTile(12, 0x69); // $06AD
            }
            break;
        }
        case 30: { // CODE_049121
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            if (unknownRAM1300_[x0] == 0) {
                uint8_t a = (ColumnTile(y) == 0x68) ? 0xF2 : 0xF0;
                SetColumnTile(y, a);
                SetColumnTile(static_cast<uint8_t>(y + 1), 0xF1);
                for (++y; y != 0x0C; ++y) { // CODE_049144
                    SetColumnTile(static_cast<uint8_t>(y + 1), 0x69);
                }
            } else {
                SetColumnTile(y, 0x03);
                SetColumnTile(static_cast<uint8_t>(y + 1), 0xEF);
            }
            break;
        }
        case 31: { // CODE_04915C
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            do { // CODE_049165
                SetColumnTile(y, 0x71);
                ++y;
            } while (!(--unknownRAM1300_[x0] & 0x80) && y < kColumnRows);
            break;
        }
        case 32: { // CODE_04917E: the J-pipe as an alternate object
            ClaimObjectSlot(x0, 0x03);
            y = ReadAlternateObjectHeader(x0);
            scratch05_ = static_cast<uint8_t>(y - 2);
            y = unknownRAM1300_[x0];
            scratch06_ = y;
            uint8_t x = static_cast<uint8_t>(scratch05_ + 1);
            uint8_t top = y < 4 ? kJPipeTopTiles[y] : 0;
            if (top != 0) {
                StoreColumnRun(top, 0x00, scratch05_);
            }
            y = scratch06_ & 0x03;
            SetColumnTile(x, kJPipeLeftTiles[y]);
            SetColumnTile(static_cast<uint8_t>(x + 1), kJPipeRightTiles[y]);
            break;
        }
        case 40: // CODE_0491B3
            y = ReadAlternateObjectHeader(x0);
            StoreColumnRun(0x77, 0x02, y);
            break;
        default:
            break; // CODE_048EA3: PLB; RTL
    }
}

// ---------------------------------------------------------------------------
// CODE_03923A (line 2766): convert the current column ($06A1) into one
// 8-pixel-wide tile column of the Layer 1 stripe at $1A02. Each Map16
// entry is four tile words {top-left, bottom-left, top-right,
// bottom-right}; the pipeline step's parity picks the half. The stripe
// is: VRAM address (page $0720 : column $0721), $80|$3D (vertical, 62
// bytes), four blank status-bar rows, then 26 tiles.
// ---------------------------------------------------------------------------

void Game::ConvertColumnToTiles() {
    if (unknownRAM0EC9_ != 0) {
        return; // CODE_039239
    }
    const uint16_t start = bus_.Read16(kLevelColumnStripeBuffer); // $1A00
    uint16_t index = start;                                         // $00
    const uint32_t stripe = kLevelColumnStripeBuffer + 2 + start;   // $1A02,y
    bus_.Write8(stripe + 0, unknownRAM0720_); // LDA.w $0720 (16-bit): lo = page, hi = column
    bus_.Write8(stripe + 1, unknownRAM0721_);
    unknownRAM0ECC_ = static_cast<uint16_t>((unknownRAM0720_ << 8) | unknownRAM0721_); // XBA
    bus_.Write16(stripe + 2, 0x3D80);
    for (uint32_t i = 0; i < 4; ++i) {
        bus_.Write16(stripe + 4 + i * 2, 0x0024);
    }
    if (unknownRAM0EE7_ != 0) {
        unknownRAM0EE6_ = unknownRAM0EE7_;
        unknownRAM0EF5_ = unknownRAM0720_;
        unknownRAM0EF4_ = static_cast<uint8_t>(unknownRAM0721_ + 1);
    }
    const uint16_t half = static_cast<uint16_t>(((unknownRAM071F_ & 0x01) ^ 0x01) << 2);
    for (uint8_t x = 0; x < kColumnRows; ++x) { // CODE_03927E
        uint8_t m = nextColumnOfLevelData_[x];
        uint8_t cls = static_cast<uint8_t>(m >> 6);
        uint16_t table = static_cast<uint16_t>(bus_.Read8(kROM_Map16PointerLo + cls) |
                                               (bus_.Read8(kROM_Map16PointerHi + cls) << 8));
        uint16_t entry = static_cast<uint16_t>(table + ((m & 0x3F) << 3) + half);
        uint32_t source = 0x030000u | entry;
        bus_.Write16(kLevelColumnStripeBuffer + 0x0E + index, bus_.Read16(source));
        bus_.Write16(kLevelColumnStripeBuffer + 0x10 + index, bus_.Read16(source + 2));
        index = static_cast<uint16_t>(index + 4);
    }
    // CODE_0392D5: a $18A2/$18A3 top tile (the flagpole/castle tops that
    // reach into the status-bar rows) is extended up through the blanks.
    uint16_t first = bus_.Read16(kLevelColumnStripeBuffer + 0x0E + start);
    if (first == 0x18A2 || first == 0x18A3) {
        for (uint32_t i = 0; i < 4; ++i) {
            bus_.Write16(stripe + 4 + i * 2, first);
        }
    }
    uint16_t next = static_cast<uint16_t>(index + 0x0E);
    bus_.Write16(kLevelColumnStripeBuffer + 2 + next, 0xFFFF);
    bus_.Write16(kLevelColumnStripeBuffer, next);
    // Water surfaces (overworld/underground only, not bonus rooms): note
    // whether metatile row 11's top tile starts or ends a surface.
    if (unknownRAM0743_ == 0 && currentLevelType_ != 0 && currentLevelType_ != 0x03) {
        uint16_t tile = bus_.Read16(kLevelColumnStripeBuffer + 2 - 0x0A + next);
        if (tile == 0x0024 || tile == 0x10A4) {
            unknownRAM0ECE_ |= 0x0100;
        } else if (tile == 0x0A08) {
            unknownRAM0ECE_ &= 0xFF00;
        }
        BufferWaterSurfaceStripe(); // CODE_048D71
    }
    // CODE_039341: next VRAM column; the other tilemap page every 32.
    ++unknownRAM0721_;
    if ((unknownRAM0721_ & 0x1F) == 0) {
        unknownRAM0721_ = 0;
        unknownRAM0720_ ^= 0x04;
    }
    stripeImageToUpload_ = 0x06;
}

void Game::BufferWaterSurfaceStripe() {
    // CODE_048D71: queue a 4-tile vertical stripe of water-surface tiles
    // (rows 26-29 = metatile rows 11-12) into the $1700 table when a
    // surface starts (the column before it) or ends (this column).
    const uint16_t next = bus_.Read16(kLevelColumnStripeBuffer);
    const uint16_t tile = bus_.Read16(kLevelColumnStripeBuffer + 2 - 0x0A + next);
    uint16_t address;
    const uint16_t* tiles;
    if (tile == 0x0024 || tile == 0x10A4) {
        if (unknownRAM0ECE_ & 0x00FF) {
            return;
        }
        ++unknownRAM0ECE_;
        address = static_cast<uint16_t>(((unknownRAM0ECC_ - 1) & 0x041F) + 0x0340);
        tiles = kWaterSurfaceStartTiles;
    } else if (tile == 0x0A08) {
        if ((unknownRAM0ECE_ >> 8) == 0) {
            return;
        }
        unknownRAM0ECE_ = 0;
        uint16_t v43 = static_cast<uint16_t>(ReadRam(0x0043) | (ReadRam(0x0044) << 8)); // LDA.b $43 (16-bit)
        if (v43 == 0 && unknownRAM0ECC_ == 0) {
            return;
        }
        address = static_cast<uint16_t>(unknownRAM0ECC_ + 0x0340);
        tiles = kWaterSurfaceEndTiles;
    } else {
        return;
    }
    uint16_t x = StripeIndex();
    uint32_t t = kStripeImageUploadTable + x;
    bus_.Write8(t + 0, static_cast<uint8_t>(address >> 8)); // XBA: big-endian VRAM address
    bus_.Write8(t + 1, static_cast<uint8_t>(address & 0xFF));
    bus_.Write16(t + 2, 0x0780); // vertical, 8 bytes
    for (uint32_t i = 0; i < 4; ++i) {
        bus_.Write16(t + 4 + i * 2, tiles[i]);
    }
    bus_.Write16(t + 12, 0xFFFF);
    SetStripeIndex(static_cast<uint16_t>(x + 0x0C));
}

} // namespace Games::SMB1
