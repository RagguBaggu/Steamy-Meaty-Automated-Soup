#include "Games/SMBLL/Game.h"

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

// The level-data column pipeline: CODE_0DA054's eight-step state machine
// that turns the NES-format object stream into 13-metatile columns
// ($06A1), copies each into the two-screen Map16 buffer ($0500) and
// converts it, one 8-pixel half-column at a time, into the Layer 1 tile
// stripes at $1A02 that SMBLL_VBlankRoutine uploads as stripe image 6.
// Line numbers are SMBLL/Routine_Macros_SMBLL.asm's.
//
// Seeded from Source/Games/SMB1/LevelLoad.cpp per docs/SMBLL_PORT_PLAN.md
// 6.1 and edited against `align.py --file LevelLoad.cpp`. Most of this
// file is one of the most-identical in the game -- CODE_0DA054,
// CODE_0DA0D4, CODE_0DA31B, CODE_0DA3BF, CODE_0D8EF0 and the majority of
// the ExtObj handlers score *identical* -- so the interesting parts are
// the deltas, and each is called out where it lands. The three that
// change behaviour rather than tile numbers:
//
//  - **Every pipe gets a piranha plant.** SMB1's CODE_03AA4D skips the
//    spawn when `(level | world) == 0`; CODE_0DA76E has no such test,
//    which is why Lost Levels 1-1 has plants where SMB1's does not.
//  - **DATA_0DA513 has 55 entries where SMB1's DATA_03A7C9 has 47**, and
//    the extra eight are not at the end: the unused block grows from six
//    ($10-$15) to eight ($10-$17) and the single-block run from ten to
//    sixteen, so ProcessObject's handler-table bases are $18/$28/$36
//    where SMB1's are $16/$22/$2E. Reading the table rather than
//    assuming SMB1's shape is plan §6.3 item 11.
//  - **DATA_0E88EE has 64 alternate-object entries against SMB1's**,
//    with seven live handlers SMB1 has no counterpart for (11, 12, 17,
//    18, 19, 48, 56).
//
// Data: every table under ~64 bytes is transcribed here and was
// byte-checked against rom/ on 2026-09-21; the larger ones (the framework
// tables, the Map16 tables, the alternate-object tile table, the level
// data itself) are manifest blobs read through the bus at their ROM
// addresses. Banks $0D and $0E are unshifted, so those label addresses
// are the cartridge's -- the one exception is the scenery pattern table,
// which SMBLL keeps in bank $0F (see kROM_SceneryPatterns).
//
// The 65816 scratch bytes $00-$07 the decoder and its handlers pass
// values through are the scratch0x_ members (see Game.h).

namespace Games::SMBLL {

namespace {

// DATA_0DC97F: one bit per metatile row of a ground-shape mask.
constexpr uint8_t kRowBits[8] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
// DATA_0DA312: per metatile class (bits 6-7) the lowest ID that stays in
// the Map16 buffer; anything below becomes 0 (empty).
constexpr uint8_t kMap16BufferClamp[4] = {0x16, 0x49, 0x86, 0xE7};
// DATA_0DA62C: generator sprite IDs for the three generator objects.
constexpr uint8_t kGeneratorSpriteIDs[3] = {
    kSpriteID_RedFlyingCheepCheepGenerator, kSpriteID_BulletBillGenerator, kSpriteID_RemoveGenerators};
// DATA_0E88A3: pulley-rope tiles.
constexpr uint8_t kPulleyRopeTiles[3] = {0x42, 0x41, 0x43};
// DATA_0DA75A/5E/62/66: the J-pipe tiles and the pipe top/body tiles
// (the body is read at [y + 2] of the same run, exactly as SMB1's is).
constexpr uint8_t kJPipeTopTiles[4] = {0x1B, 0x1A, 0x00, 0x00};
constexpr uint8_t kJPipeLeftTiles[4] = {0x1B, 0x27, 0x26, 0x25};
constexpr uint8_t kJPipeRightTiles[4] = {0x1B, 0x2A, 0x29, 0x28};
constexpr uint8_t kPipeTiles[8] = {0x17, 0x16, 0x1B, 0x1A, 0x19, 0x18, 0x1B, 0x1A};
// DATA_0DA80B / DATA_0DA80F: water/lava hole tiles per level type.
constexpr uint8_t kHoleSurfaceTiles[4] = {0x80, 0x81, 0x81, 0x82};
constexpr uint8_t kHoleFillTiles[2] = {0x84, 0x85};
// DATA_0DA8B9: coin tile per level type.
constexpr uint8_t kCoinTiles[4] = {0xEB, 0xEA, 0xEA, 0xEA};
// DATA_0DA8C5 / DATA_0DA8C8: axe / axe chain / Bowser bridge row + tile.
constexpr uint8_t kCastleObjectRows[3] = {0x06, 0x07, 0x08};
constexpr uint8_t kCastleObjectTiles[3] = {0xFE, 0x0A, 0x87};
// DATA_0DA8ED / DATA_0DA8F1: stone and brick tiles per level type
// (+ the bonus room's brick).
constexpr uint8_t kStoneTiles[4] = {0x70, 0x62, 0x62, 0x68};
constexpr uint8_t kBrickTiles[5] = {0x2B, 0x49, 0x4A, 0x4A, 0x86};
// DATA_0DBD6E: the block tiles the single-block objects pick from. **21
// entries where SMB1's DATA_03BF8F has 14**, and the non-overworld brick
// run starts 6 in rather than 5 -- CODE_0DA9B5's `LDA #$06`.
constexpr uint8_t kBlockTiles[21] = {
    0xE8, 0xE9, 0xE7, 0x5C, 0x5D, 0x5E, 0x5F, 0x50, 0x51, 0x52, 0x53,
    0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x60, 0x61,
};
// DATA_0E8B48 / DATA_0E8B51: the alternate staircase object's run length
// and start row per step. Byte-identical to SMB1's.
constexpr uint8_t kStairRunLengths[9] = {0x07, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00};
constexpr uint8_t kStairStartRows[9] = {0x03, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A};
// (DATA_0E8CC3/C7/CB are byte-identical copies of the three J-pipe
// tables, the same duplication SMB1 has at DATA_049172/76/7A.)

// The water-surface stripes CODE_0E87FF queues. The tile words are the
// same as SMB1's -- the surface graphics are shared.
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
    // a tree-top stalk built at row 11 reaches (CODE_0DAA15 X = $0D).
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
    // CODE_0DAA79: column within the screen * 16.
    return static_cast<uint8_t>(unknownRAM0726_ << 4);
}

uint8_t Game::ObjectYPosition() const {
    // CODE_0DAA81: row * 16 + $20 (the two status-bar metatile rows).
    return static_cast<uint8_t>((scratch07_ << 4) + 0x20);
}

// ---------------------------------------------------------------------------
// CODE_0DA054 (line 8220): one pipeline step per call, plus the Layer 2
// (after the eighth step) and Layer 3 column triggers. Identical to
// SMB1's CODE_03A295.
// ---------------------------------------------------------------------------

void Game::DebugScrollOneMetatile() {
    // SMB1's (Games/SMB1/LevelLoad.cpp): Layer 1 by 16, Layers 2 and 3 at
    // their 1/2 and 1/4 ratios, then one full 8-step pipeline group every
    // other metatile, as CODE_0DAF2E's screen-edge trigger does. Not in the
    // original.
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
        return;
    }
    do {
        BufferLevelColumn();
    } while (unknownRAM071F_ != 0);
    stripeImageToUpload_ = 0x06;
}

void Game::BufferLevelColumn() {
    uint8_t y = unknownRAM071F_;
    if (y == 0) {
        y = 0x08;
        unknownRAM071F_ = 0x08;
    }
    --y;
    ColumnPipelineStep(y);
    --unknownRAM071F_;
    // USA arm: BNE CODE_0DA09D -- the Layer 2 check only runs once the
    // eight steps are done.
    if (unknownRAM071F_ == 0) {
        scratch00_ = 0x20;
        if (unknownRAM00BA_ == 0x03) {
            scratch00_ = static_cast<uint8_t>(scratch00_ << 1);
        }
        // CODE_0DA074: not in cloud mode, and the Layer 2 position has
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
                BufferLayer2Column(); // CODE_0E9970 (+ CODE_0D9024, an RTS)
            }
        }
    }
    // CODE_0DA09D: the same for Layer 3 on 16-pixel boundaries.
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

void Game::ColumnPipelineStep(uint8_t index) {
    // CODE_0DA0BF -> DATA_0DA0C4.
    switch (index & 0x07) {
        case 0: case 4: AdvanceColumnPosition(); break;
        case 1: case 2: case 5: case 6: ConvertColumnToTiles(); break;
        case 3: case 7: LayColumnFramework(); break;
        default: break;
    }
}

void Game::AdvanceColumnPosition() {
    // CODE_0DA0D4: next column; a new screen every 16.
    ++unknownRAM0726_;
    if ((unknownRAM0726_ & 0x0F) == 0) {
        unknownRAM0726_ = 0;
        ++unknownRAM0725_;
    }
    unknownRAM06A0_ = static_cast<uint8_t>((unknownRAM06A0_ + 1) & 0x1F);
}

// ---------------------------------------------------------------------------
// CODE_0DA165 (line 8354): lay one metatile column.
// ---------------------------------------------------------------------------

void Game::LayColumnFramework() {
    if (unknownRAM0728_ != 0) {
        DecodeObjectStream();
    }
    nextColumnOfLevelData_.fill(0);

    // Scenery ($0742: 1-3): the 48-column pattern for this level type,
    // repeating every three screens. The patterns themselves are the one
    // table SMBLL moved out of bank $0D -- `LDA.l DATA_0FF7CB,x`, which
    // is the single instruction the aligner flags in this half.
    uint8_t y = unknownRAM0742_;
    if (y != 0) {
        uint8_t a = unknownRAM0725_;
        // CODE_0DA17F: A mod 3 (CMP/BMI then SBC/BPL).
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
            for (;;) { // CODE_0DA1AF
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
    // alternate two variants, castles bump one tile. SMBLL adds the
    // `$DB == $45` exception -- that one water area does not alternate.
    uint8_t x = unknownRAM0741_;
    if (x != 0) {
        y = bus_.Read8(kROM_DecorationOffsets + x);
        x = 0;
        do { // CODE_0DA1C9
            uint8_t a = bus_.Read8(kROM_DecorationTiles + y);
            if (a != 0) {
                if (currentLevelType_ == 0) {
                    if (unknownRAM00DB_ != 0x45) {
                        if (unknownRAM0EF0_ == 0) {
                            ++unknownRAM0EF0_;
                            a = static_cast<uint8_t>(a + 3); // INC, then CODE_0DA1F1's INC INC
                        } else {
                            unknownRAM0EF0_ = 0;
                        }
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

    // CODE_0DA1FD: ground/ceiling from the shape mask ($0727 -> two mask
    // bytes: rows 0-7 and 8-12). SMBLL keys the special ground tile on
    // the area number ($DB == $41) where SMB1 keys it on world 7.
    unknownRAM0109_ = 0;
    scratchF9_ = 0;
    unknownRAM0EE9_ = unknownRAM0EE8_;
    ++unknownRAM0EE8_;
    uint8_t ground;
    if (currentLevelType_ == 0 && unknownRAM00DB_ == 0x41) {
        ground = 0x63;
    } else {
        ground = bus_.Read8(kROM_GroundTilePerLevelType + currentLevelType_);
        if (unknownRAM0743_ != 0) {
            ground = 0x86;
        }
    }
    scratch07_ = ground;
    x = 0;
    y = static_cast<uint8_t>(unknownRAM0727_ << 1);
    for (;;) { // CODE_0DA22C
        scratch00_ = bus_.Read8(kROM_GroundShapeMasks + y);
        ++y;
        scratch01_ = y;
        if (unknownRAM0743_ != 0 && x != 0) {
            scratch00_ &= 0x08; // bonus rooms: only the row-3 ceiling bit past row 0
        }
        for (uint8_t bit = 0; ; ++bit) { // CODE_0DA245
            if (kRowBits[bit] & scratch00_) {
                uint8_t v;
                // CODE_0DA24D: area 9 is exempt from the castle wall's
                // gap tile -- SMBLL's own addition here.
                if (unknownRAM00DB_ != 0x09 && unknownRAM00BA_ == 0x03 && scratchF9_ != 0) {
                    scratch07_ = 0x66;
                    v = 0x66;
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
                } else if (unknownRAM00BA_ == 0x03 && unknownRAM0743_ == 0 && unknownRAM0109_ == 0 &&
                           !(unknownRAM0EE9_ & 0x01)) {
                    // CODE_0DA280: the castle wall checkerboard. SMBLL
                    // adds the bonus-room guard SMB1 lacks.
                    SetColumnTile(x, static_cast<uint8_t>(ColumnTile(x) + 1));
                }
            } else {
                // CODE_0DA29C
                scratchF9_ = 0xFE;
                ++unknownRAM0109_;
            }
            // CODE_0DA2A3
            ++x;
            if (x == kColumnRows) {
                goto framework_done;
            }
            if (currentLevelType_ == 0x02 && x == 0x0B) {
                scratch07_ = 0x4E; // underground floor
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
    // CODE_0DA2C5: the bottom row's floor tile becomes its "left edge"
    // variant when it is the underground/night one.
    if (nextColumnOfLevelData_[12] == 0x4E || nextColumnOfLevelData_[12] == 0x71) {
        ++nextColumnOfLevelData_[12];
    }
    DecodeObjectStream();
    const uint16_t offset = Map16BufferOffset(unknownRAM06A0_);
    // CODE_0DA2E1, which SMB1 has no counterpart for: row 11's $70 is
    // carried down into row 12 before the column is committed.
    if (nextColumnOfLevelData_[11] == 0x70) {
        nextColumnOfLevelData_[12] = 0x70;
    }
    CopyColumnToMap16Buffer(offset);
}

uint16_t Game::Map16BufferOffset(uint8_t column) const {
    // CODE_0DAA8F: DATA_0DAA8B/DATA_0DAA8D -- the second screen's half of
    // the buffer starts $D0 in.
    uint8_t screen = static_cast<uint8_t>(column >> 4);
    return static_cast<uint16_t>((column & 0x0F) + (screen ? 0xD0 : 0x00));
}

void Game::CopyColumnToMap16Buffer(uint16_t offset) {
    // CODE_0DA2E9: store the column 16 bytes apart per row, dropping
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
// CODE_0DA316 (line 8610): the object-stream decoder. Five slots hold
// objects in progress ($1300,x = remaining width, $FF = free; $1305,x =
// the object's stream index). Objects are 2 bytes (X|Y, type|size) or
// 3 (a $xF X nibble marks the SMAS "alternate" objects); $FD ends the
// stream, type $D with bit 6 clear skips ahead to a screen, type $E
// with $0728 set is the area loop. Identical to SMB1's CODE_03A5CC.
// ---------------------------------------------------------------------------

void Game::DecodeObjectStream() {
    for (;;) { // CODE_0DA316
        int slot = 4;
        for (;;) { // CODE_0DA31B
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
                    if (compare) { // CODE_0DA387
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
                ProcessObject(x); // CODE_0DA38F
            } else if (skip) {
                SkipObject();     // CODE_0DA399
            }
            // CODE_0DA39C: X is reloaded from $9E, which the area-loop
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
        // CODE_0DA3AC
        if (unknownRAM0729_ == 0 && unknownRAM0728_ == 0) {
            return;
        }
    }
}

void Game::SkipObject() {
    // CODE_0DA3BF: past this object in the stream.
    levelDataIndex_ = static_cast<uint16_t>(levelDataIndex_ + 2);
    if (threeByteObjectFlag_ != 0) {
        ++levelDataIndex_;
    }
    unknownRAM072B_ = 0;
    threeByteObjectFlag_ = 0;
}

void Game::ProcessObject(uint8_t slot) {
    // CODE_0DA3DD (line 8721): classify the object at the slot's (or the
    // stream's) index into a handler number, claim the slot for it when
    // its column is reached, and dispatch. The three handler-table bases
    // are $18/$28/$36 against SMB1's $16/$22/$2E -- DATA_0DA513 is eight
    // entries longer, and not at its end.
    uint8_t x = slot;
    uint16_t y = (unknownRAM1300_[x] & 0x80) ? levelDataIndex_ : ObjectSlotIndex(x);
    if (unknownRAM0F82_ != 0) {
        ClearLevelDataForEnding(); // CODE_0E82EE
        unknownRAM0F82_ = 0;
        return;
    }
    scratchF7_ = y;
    useAlternateObjectsFlag_ = 0;
    threeByteObjectFlag_ = 0;
    uint8_t base = 0x10; // LDX #$0010 -> $07: the handler-table base
    uint8_t a = ReadLevelData(y);
    if (a == 0xFD) {
        return; // CODE_0DA3BC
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
        value = 0x36; // the change-scenery command, SMB1's $2E
    } else if (a == 0x0D) {
        scratch07_ = 0x28;
        if (useAlternateObjectsFlag_ != 0) {
            ++y;
        }
        ++y;
        uint8_t b = ReadLevelData(y);
        if (!(b & 0x40)) {
            return; // CODE_0DA4B0: a screen-skip, not an object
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
            scratch07_ = 0x18; // the single-block objects
            value = static_cast<uint8_t>(b & 0x0F);
        } else {
            scratch00_ = static_cast<uint8_t>(b & 0x70);
            if (scratch00_ == 0x70 && (b & 0x08)) {
                scratch00_ = 0; // $78-$7F: enterable pipe
            }
            value = static_cast<uint8_t>(scratch00_ >> 4); // CODE_0DA48D
        }
    } else {
        // CODE_0DA483: types $C (X = 8) and $F (alternate).
        if (useAlternateObjectsFlag_ != 0) {
            ++y;
        }
        ++y;
        value = static_cast<uint8_t>((ReadLevelData(y) & 0x70) >> 4);
    }
    // CODE_0DA491
    scratch00_ = value;
    if (unknownRAM1300_[x] & 0x80) {
        // The slot is free: is this object's column here yet?
        if (unknownRAM072A_ == unknownRAM0725_) {
            // CODE_0DA4B3
            if (unknownRAM0728_ != 0) {
                unknownRAM0728_ = 0;
                unknownRAM0729_ = 0;
                unknownRAM009E_ = 0;
                return; // the area-loop command
            }
            // CODE_0DA4C7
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
        // CODE_0DA4D7: claim the slot at this stream position and step
        // the stream past the object.
        if (debugObjectHook_) debugObjectHook_(levelDataIndex_, unknownRAM072A_, unknownRAM0726_); // not in the cartridge
        SetObjectSlotIndex(x, levelDataIndex_);
        if (useAlternateObjectsFlag_ != 0) {
            ++threeByteObjectFlag_;
        }
        SkipObject();
    }
    // CODE_0DA4F0
    if (useAlternateObjectsFlag_ != 0) {
        LoadAlternateObject(scratchF7_, x); // CODE_0E88C0
        return;
    }
    DispatchExtendedObject(static_cast<uint8_t>(scratch00_ + scratch07_), x); // CODE_0DA4FD
}

// ---------------------------------------------------------------------------
// Handler helpers
// ---------------------------------------------------------------------------

uint8_t Game::StoreColumnRun(uint8_t tile, uint8_t row, uint8_t count) {
    // CODE_0DAA15: store `tile` into rows row..row+count (clamped to 12)
    // unless the row already holds something the object must not
    // overwrite. SMBLL's keep-list is its own: $1F/$22 (the mushroom
    // platform's middle and its stalk), $0F/$13, any tile above $E7, and
    // $4E only when a $48 is being laid -- against SMB1's $1B/$1E,
    // $46/$4A and $57/$56-under-$50.
    unknownRAM0735_ = count;
    uint8_t x = row;
    for (;;) {
        uint8_t cur = ColumnTile(x);
        bool keep;
        if (cur == 0) {
            keep = false;
        } else if (cur == 0x1F || cur == 0x22) {
            keep = true;
        } else if (cur == 0xE7) {
            keep = false;
        } else if (cur == 0x0F || cur == 0x13) {
            keep = true;
        } else if (cur >= 0xE7) {
            keep = true;
        } else if (cur == 0x4E) {
            keep = (tile == 0x48);
        } else {
            keep = false;
        }
        if (!keep) {
            SetColumnTile(x, tile);
        }
        ++x;
        if (x >= kColumnRows) {
            return x;
        }
        uint8_t y = static_cast<uint8_t>(unknownRAM0735_ - 1);
        if (y & 0x80) {
            return x;
        }
        unknownRAM0735_ = y;
    }
}

bool Game::ClaimObjectSlot(uint8_t slot, uint8_t size) {
    // CODE_0DAA4F: a free slot takes the object's size as its countdown
    // (carry set); an active one is left alone (carry clear).
    if (!(unknownRAM1300_[slot] & 0x80)) {
        return false;
    }
    unknownRAM1300_[slot] = size;
    return true;
}

uint8_t Game::ReadObjectHeader(uint8_t slot) {
    // CODE_0DAA5B: row nibble of the first byte -> $07, size nibble of
    // the second byte -> Y.
    uint16_t y = ObjectSlotIndex(slot);
    scratch07_ = static_cast<uint8_t>(ReadLevelData(y) & 0x0F);
    return static_cast<uint8_t>(ReadLevelData(static_cast<uint16_t>(y + 1)) & 0x0F);
}

bool Game::ReadObjectHeaderAndClaimSlot(uint8_t slot, uint8_t& size) {
    // CODE_0DAA4C.
    size = ReadObjectHeader(slot);
    return ClaimObjectSlot(slot, size);
}

bool Game::FindFreeSpriteSlotFromStart(uint8_t& slot) {
    // CODE_0DA7F1: slots 0-7; leaves X = 8 (carry set) when all are used.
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
    // CODE_0DA7FE: slots 8-0; X wraps to $FF (carry set) when none is free.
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
    // CODE_0DA61A: clear the exists flag of every sprite with this ID.
    for (int x = 8; x >= 0; --x) {
        if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + x)) == id) {
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + x), 0x00);
        }
    }
}

void Game::InitializePiranhaPlant(uint8_t slot) {
    // CODE_0DCA79: moving up, its Y position doubles as the "resting"
    // position, hitbox size $0C -- and, unlike SMB1's initializer, it
    // first sets $0F24 (the OAM property: $2C, or $2A in worlds 1-3
    // outside hard mode, which also makes CODE_0DD780 move it only every
    // second frame) and $0F25 (how close the player may come before it
    // stays in its pipe: $13, or $21 in those early worlds).
    scratch00_ = 0x2C;
    scratch01_ = 0x13;
    unknownRAM0F25_ = 0x13;
    if (hardModeActiveFlag_ == 0 && currentWorld_ < 0x03) {
        scratch00_ = static_cast<uint8_t>(scratch00_ - 2);
        scratch01_ = 0x21;
        unknownRAM0F25_ = 0x21;
    }
    unknownRAM0F24_ = scratch00_;
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XSpeed + slot), 0x01);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteStatusFlags + slot), 0x00);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YSpeed + slot), 0x00);
    uint8_t yPos = ReadRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + slot));
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SubYSpeed + slot), yPos);
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SubYPos + slot), static_cast<uint8_t>(yPos - 0x18));
    WriteRam(static_cast<uint16_t>(kRAM_NorSpr_HitboxSizeIndex + slot), 0x0C); // CODE_0DCB08
}

void Game::ClearLevelDataForEnding() {
    // CODE_0E82EE: blank the second screen's half of the Map16 buffer
    // ($05D0-$069F) except a few castle floor/wall tiles, and freeze the
    // pipeline ($0EC9). SMBLL's castle tile is $66 where SMB1's is $68.
    for (size_t x = 0; x < 16; ++x) {
        for (size_t row = 0; row < kColumnRows; ++row) {
            levelDataMap16_[0xD0 + row * 0x10 + x] = 0;
        }
    }
    for (uint16_t address : {0x0640, 0x0641, 0x0642, 0x0673, 0x0674, 0x0675, 0x0676,
                             0x0649, 0x064A, 0x064B, 0x064C, 0x064D, 0x064E}) {
        levelDataMap16_[static_cast<size_t>(address - 0x0500)] = 0x66;
    }
    unknownRAM0EC9_ = 0x01;
}

// ---------------------------------------------------------------------------
// CODE_0DA4FD -> DATA_0DA513: the extended-object handlers (lines
// 8892-9560). `slot` is the object's decoder slot (X), scratch00_ its
// value nibble and scratch07_ the handler-table base on entry (the
// handlers reuse $07 as the object's row once ReadObjectHeader runs).
//
// The index is SMBLL's, **not** SMB1's: $00-$0F line up, $10-$17 are the
// unused run (SMB1 has six, $10-$15), $18-$27 are the single-block
// objects (SMB1 has $16-$25), $28-$35 the type-$D objects (SMB1
// $22-$2D), and $36 the change-scenery command (SMB1 $2E).
// ---------------------------------------------------------------------------

void Game::DispatchExtendedObject(uint8_t index, uint8_t slot) {
    const uint8_t x0 = slot;
    uint8_t y = 0;

    // CODE_0DA6F8: a run from the object's row, rows [row, row+0].
    auto storeAtRow = [&](uint8_t tile) { StoreColumnRun(tile, scratch07_, 0x00); };
    // CODE_0DA6F2: a run from the row after x to the bottom.
    auto storeBelow = [&](uint8_t tile, uint8_t x) { StoreColumnRun(tile, static_cast<uint8_t>(x + 1), 0x0F); };
    // CODE_0DA909: a horizontal row object (claim the slot, store one tile).
    auto rowObject = [&](uint8_t tile) {
        uint8_t size;
        ReadObjectHeaderAndClaimSlot(x0, size);
        StoreColumnRun(tile, scratch07_, 0x00);
    };
    // CODE_0DA921: a vertical column object (rows row..row+size).
    auto columnObject = [&](uint8_t tile) {
        uint8_t size = ReadObjectHeader(x0);
        StoreColumnRun(tile, scratch07_, size);
    };
    // CODE_0DA9C7: one block tile at the object's row.
    auto blockObject = [&](uint8_t tileIndex) {
        uint8_t tile = tileIndex < sizeof(kBlockTiles) ? kBlockTiles[tileIndex] : 0;
        ReadObjectHeader(x0);
        SetColumnTile(scratch07_, tile);
    };
    // CODE_0DA9B5: a brick block; the non-overworld set is **6** entries
    // in, not SMB1's 5, because DATA_0DBD6E is seven entries longer.
    auto brickBlock = [&]() {
        scratch07_ = scratch00_;
        uint8_t a = (currentLevelType_ == 0x01) ? 0x00 : 0x06;
        blockObject(static_cast<uint8_t>(a + scratch07_));
    };

    switch (index) {
        case 0x00: // CODE_0DA76E, entered as the enterable pipe
        case 0x07: { // the pipe
            // CODE_0DA7BC
            ClaimObjectSlot(x0, 0x01);
            y = ReadObjectHeader(x0);
            scratch06_ = static_cast<uint8_t>(y & 0x07);
            y = unknownRAM1300_[x0];
            if (scratch00_ != 0) {
                y = static_cast<uint8_t>(y + 4);
            }
            uint8_t saved = y;
            // A piranha plant in every pipe, if a sprite slot is free.
            // **SMB1 skips this in 1-1** (`(level | world) != 0`);
            // CODE_0DA76E has no such test.
            if (unknownRAM1300_[x0] != 0) {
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
            // CODE_0DA7A8
            y = saved;
            uint8_t x = scratch07_;
            SetColumnTile(x, y < 8 ? kPipeTiles[y] : 0);
            ++x;
            uint8_t body = (y + 2) < 8 ? kPipeTiles[y + 2] : 0;
            StoreColumnRun(body, x, static_cast<uint8_t>(scratch06_ - 1));
            break;
        }
        case 0x01: { // CODE_0DA644 -> DATA_0DA656 by $0733
            switch (unknownRAM0733_) {
                case 0: { // CODE_0DA65C: mushroom/tree-top platform
                    y = ReadObjectHeader(x0);
                    unknownRAM0ECA_ = x0;
                    uint8_t a = unknownRAM1300_[x0];
                    if (a == 0) {
                        storeAtRow(0x20); // right edge
                        break;
                    }
                    if (a & 0x80) {
                        unknownRAM1300_[x0] = y;
                        a = static_cast<uint8_t>(unknownRAM0725_ | unknownRAM0726_);
                        if (a != 0) {
                            storeAtRow(0x1E); // left edge
                            break;
                        }
                    }
                    // CODE_0DA67A: the middle, with the stalk below.
                    unknownRAM0ECB_ = a;
                    uint8_t x = scratch07_;
                    SetColumnTile(x, 0x1F);
                    uint8_t yy = static_cast<uint8_t>(x + 1);
                    x = unknownRAM0ECA_;
                    --unknownRAM0ECB_;
                    if (unknownRAM0ECB_ != 0) {
                        if (unknownRAM130F_[x] == 0) {
                            ++unknownRAM130F_[x];
                            SetColumnTile(yy, 0x0E);
                            a = 0x12;
                        } else {
                            SetColumnTile(yy, 0x0F);
                            a = 0x13;
                        }
                    } else {
                        if (unknownRAM130F_[x] != 0) {
                            unknownRAM130F_[x] = 0;
                            SetColumnTile(yy, 0x10);
                            a = 0x14;
                        } else {
                            unknownRAM130F_[x] = 0;
                            SetColumnTile(yy, 0x11);
                            a = 0x15;
                        }
                    }
                    storeBelow(a, yy); // CODE_0DA6C3 -> CODE_0DA6F2
                    break;
                }
                case 1: { // CODE_0DA6CC: cloud/tree platform. **No trunk**
                          // -- SMB1's CODE_03A937 draws one at the half
                          // width, and this drops that whole tail.
                    bool fresh = ReadObjectHeaderAndClaimSlot(x0, y);
                    scratch06_ = y;
                    if (fresh) {
                        unknownRAM1314_[x0] = static_cast<uint8_t>(unknownRAM1300_[x0] >> 1);
                        storeAtRow(0x21);
                        break;
                    }
                    y = unknownRAM1300_[x0];
                    if (y == 0) {
                        storeAtRow(0x23);
                        break;
                    }
                    scratch06_ = unknownRAM1314_[x0];
                    SetColumnTile(scratch07_, 0x22);
                    break;
                }
                case 2: { // CODE_0DA92B: bullet-bill shooter
                    y = ReadObjectHeader(x0);
                    uint8_t x = scratch07_;
                    SetColumnTile(x, 0x6B);
                    ++x;
                    int8_t remaining = static_cast<int8_t>(y - 1);
                    if (remaining >= 0) {
                        SetColumnTile(x, 0x6C);
                        ++x;
                        --remaining;
                        if (remaining >= 0) {
                            StoreColumnRun(0x6D, x, static_cast<uint8_t>(remaining));
                        }
                    }
                    // CODE_0DA947: register the shooter's position.
                    uint8_t i = static_cast<uint8_t>(unknownRAM026A_ % 6);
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
        case 0x02: { // CODE_0DA8F6: a row of bricks
            y = currentLevelType_;
            if (unknownRAM0743_ != 0) {
                y = 0x04;
            }
            rowObject(kBrickTiles[y]);
            break;
        }
        case 0x03: // CODE_0DA904: a row of stone blocks
            rowObject(kStoneTiles[currentLevelType_ & 0x03]);
            break;
        case 0x04: // CODE_0DA8BD: a row of coins
            rowObject(kCoinTiles[currentLevelType_ & 0x03]);
            break;
        case 0x05: // CODE_0DA915: a column of bricks
            columnObject(kBrickTiles[currentLevelType_ & 0x03]);
            break;
        case 0x06: // CODE_0DA91C: a column of stone blocks
            columnObject(kStoneTiles[currentLevelType_ & 0x03]);
            break;
        case 0x08: { // CODE_0DA9DC: a hole
            bool fresh = ReadObjectHeaderAndClaimSlot(x0, y);
            if (fresh && currentLevelType_ == 0) {
                // A whirlpool over every water-level hole.
                uint8_t i = static_cast<uint8_t>(unknownRAM026A_ % 6);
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
            // CODE_0DAA0D
            StoreColumnRun(0x00, 0x08, 0x0F);
            break;
        }
        case 0x09: { // CODE_0DA6FF -> CODE_0E88A6: the pulley rope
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
        case 0x0A: // CODE_0DA843: bridge at row 6
        case 0x0B: // CODE_0DA847: bridge at row 7
        case 0x0C: { // CODE_0DA84B: bridge at row 9
            uint8_t row = (index == 0x0A) ? 0x06 : (index == 0x0B) ? 0x07 : 0x09;
            ReadObjectHeaderAndClaimSlot(x0, y);
            uint8_t a;
            if (unknownRAM1300_[x0] != 0) {
                if (unknownRAM130F_[x0] == 0) {
                    ++unknownRAM130F_[x0];
                    a = 0x08;
                } else {
                    a = 0x07;
                }
            } else {
                unknownRAM130F_[x0] = 0;
                a = 0x09;
            }
            SetColumnTile(row, a);
            StoreColumnRun(0x6A, static_cast<uint8_t>(row + 1), 0x00);
            break;
        }
        case 0x0D: { // CODE_0DA811: a water or lava hole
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
        case 0x0E: // CODE_0DA831: a row of coin question blocks at row 3
        case 0x0F: { // CODE_0DA835: the same at row 7
            uint8_t row = (index == 0x0E) ? 0x03 : 0x07;
            ReadObjectHeaderAndClaimSlot(x0, y);
            SetColumnTile(row, 0xE7);
            break;
        }
        case 0x10: case 0x11: case 0x12: case 0x13:
        case 0x14: case 0x15: case 0x16: case 0x17:
            break; // CODE_0DA58B: RTS. **Eight of these, not SMB1's six.**
        case 0x18: // CODE_0DA9AC: the question blocks and the plain
        case 0x19: // coin/1up blocks -- six indices here against SMB1's
        case 0x1A: // three, which is where DATA_0DA513's extra length
        case 0x1B: // comes from.
        case 0x1D:
        case 0x1E:
            blockObject(scratch00_); // CODE_0DA9D5: Y = $00
            break;
        case 0x1C: // CODE_0DA9A2: the invisible 1up block
            if (canFindHidden1upFlag_ == 0) {
                break;
            }
            canFindHidden1upFlag_ = 0;
            brickBlock();
            break;
        case 0x1F: // CODE_0DA9B5: the brick blocks
        case 0x20:
        case 0x21:
        case 0x22:
        case 0x24:
            brickBlock();
            break;
        case 0x23: // CODE_0DA9B2: the 10-coin brick
            tenCoinBlockHasBeenHitFlag_ = 0;
            brickBlock();
            break;
        case 0x25: { // CODE_0DA704: the left-facing enterable pipe
            ReadObjectHeader(x0);
            uint8_t x = scratch07_;
            SetColumnTile(x, 0x76);
            SetColumnTile(static_cast<uint8_t>(x + 1), 0x77);
            break;
        }
        case 0x26: // CODE_0DA8E1: the firebar block
            ReadObjectHeader(x0);
            storeAtRow(0xFD);
            break;
        case 0x27: { // CODE_0DA967: the red springboard
            ReadObjectHeader(x0);
            // CODE_0DA96C scans slots 0-6 and, on USA, **falls through to
            // slot 7 when none is free** -- the `BCS` that would bail out
            // is inside the PAL-only arm.
            uint8_t s = 0;
            while (s < 7 && ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + s)) != 0) {
                ++s;
            }
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosLo + s), ObjectXPositionInScreen());
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + s), unknownRAM0725_);
            uint8_t yPos = ObjectYPosition();
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + s), yPos);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XSpeed + s), yPos);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + s), kSpriteID_RedSpringboard);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosHi + s), 0x01);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + s), 0x01);
            uint8_t x = scratch07_;
            SetColumnTile(x, 0x6E);
            SetColumnTile(static_cast<uint8_t>(x + 1), 0x6F);
            break;
        }
        case 0x28: { // CODE_0DA717: the J-pipe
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
            SetColumnTile(7, kPipeTiles[y]); // $06A8 = DATA_0DA766,y
            break;
        }
        case 0x29: { // CODE_0DA877: the flagpole
            SetColumnTile(0, 0x2D);
            StoreColumnRun(0x2E, 0x01, 0x08);
            SetColumnTile(10, 0x62); // $06AB
            // The flagpole sprite goes in slot 5 (USA arm). SMBLL puts it
            // eight pixels to the *right* of the column, where SMB1 puts
            // it eight to the left.
            uint8_t xPos = ObjectXPositionInScreen();
            uint16_t sum = static_cast<uint16_t>(xPos + 8);
            WriteRam(kRAM_NorSpr_XPosLo + 5, static_cast<uint8_t>(sum & 0xFF));
            WriteRam(kRAM_NorSpr_XPosHi + 5, static_cast<uint8_t>(unknownRAM0725_ + (sum >> 8)));
            WriteRam(kRAM_NorSpr_YPosLo + 5, 0x30);
            goalFlagScoreYPosLo_ = 0xB0;
            WriteRam(kRAM_NorSpr_SpriteID + 5, kSpriteID_Flagpole);
            WriteRam(kRAM_NorSpr_SpriteSlotExistsFlag + 5,
                     static_cast<uint8_t>(ReadRam(kRAM_NorSpr_SpriteSlotExistsFlag + 5) + 1)); // INC $15
            unknownRAM0FB4_.fill(0xFF);
            break;
        }
        case 0x2A: // CODE_0DA8D2: the axe
            stripeImageToUpload_ = 0x08;
            [[fallthrough]];
        case 0x2B: { // CODE_0DA8D7: the axe chain
            y = scratch00_;
            if (y >= 2 && y <= 4) {
                StoreColumnRun(kCastleObjectTiles[y - 2], kCastleObjectRows[y - 2], 0x00);
            }
            break;
        }
        case 0x2C: { // CODE_0DA8CB: Bowser's bridge
            ClaimObjectSlot(x0, 0x0C);
            y = scratch00_;
            if (y >= 2 && y <= 4) {
                StoreColumnRun(kCastleObjectTiles[y - 2], kCastleObjectRows[y - 2], 0x00);
            }
            break;
        }
        case 0x2D: { // CODE_0DA5C4: the warp zone's scroll stop and text.
            // **Nothing like SMB1's**: `align.py` classes this `new`.
            // SMB1 picks one of three text indices from the world and the
            // level type; SMBLL picks one of eight ($80-$87, and $87+the
            // level number in hard mode) and pushes it through
            // CODE_0D8EB3, the stripe-with-a-tail-byte routine, rather
            // than CODE_0D8DBF.
            uint8_t a;
            bool haveA = false;
            uint8_t x = 0x80;
            if (hardModeActiveFlag_ != 0) {
                a = static_cast<uint8_t>(0x87 + currentLevelNumberDisplay_);
                if (a != 0) {
                    haveA = true;
                }
            }
            if (!haveA) {
                if (hardModeActiveFlag_ != 0 || currentWorld_ != 0) {
                    // CODE_0DA5E6
                    x = 0x83;
                    if (currentWorld_ != 0x02) {
                        ++x; // $84
                        if (currentWorld_ != 0x04) {
                            x = static_cast<uint8_t>(x + 3); // CODE_0DA602's three INX
                        } else if (levelLoadScratch074F_ != 0x0B) {
                            x = static_cast<uint8_t>(x + (currentLevelType_ == 0x01 ? 2 : 1));
                        }
                    }
                } else {
                    // CODE_0DA5C4's own branch
                    if (currentLevelType_ == 0x01) {
                        x = 0x81;
                    } else if (levelLoadScratch074F_ != 0) {
                        x = 0x82;
                    }
                }
                a = x;
            }
            warpZoneActiveFlag_ = a;
            BufferGameOverStripe(a); // CODE_0D8EB3
            RemoveSpritesOfID(kSpriteID_PiranhaPlant);
            disableScrollingFlag_ ^= 0x01;
            break;
        }
        case 0x2E: // CODE_0DA611: a scroll stop
        case 0x2F:
            disableScrollingFlag_ ^= 0x01;
            break;
        case 0x30: // CODE_0DA62F: the three generator objects
        case 0x31:
        case 0x32: {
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
        case 0x33: // CODE_0DA4C4: the area-loop command, handled by ProcessObject
            break;
        case 0x34: // CODE_0DA581 -> CODE_0FF32A: the wind starts
            TurnWindOn();
            break;
        case 0x35: // CODE_0DA586 -> CODE_0FF34D: the wind stops
            TurnWindOff();
            break;
        case 0x36: { // CODE_0DA58C: the change-scenery command
            uint16_t yy = static_cast<uint16_t>(ObjectSlotIndex(x0) + 1);
            uint8_t b = ReadLevelData(yy);
            if (b & 0x40) {
                // CODE_0DA5B4: new decoration type
                uint8_t a = static_cast<uint8_t>(b & 0x07);
                if (a >= 0x04) {
                    unknownRAM0744_ = a;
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
            break; // beyond DATA_0DA513's 55 entries: the data never does this
    }
}

// ---------------------------------------------------------------------------
// CODE_0E88C0 (line 23617): the SMAS "alternate" objects (3-byte, X nibble
// $F). The third byte's low 7 bits index DATA_0E88EE as a word table, so
// only even values name a handler. SMBLL's table has 64 entries with
// seven live handlers SMB1's has no counterpart for.
// ---------------------------------------------------------------------------

uint8_t Game::ReadAlternateObjectHeader(uint8_t slot) {
    // CODE_0E8D11: the second byte's high nibble is the row -> $07, its
    // low nibble the size -> Y.
    uint16_t y = static_cast<uint16_t>(ObjectSlotIndex(slot) + 1);
    uint8_t b = bus_.Read8(scratchF3_ + y);
    scratch07_ = static_cast<uint8_t>(b >> 4);
    return static_cast<uint8_t>(b & 0x0F);
}

uint8_t Game::AlternateObjectPipeWithSprite(uint8_t row, uint8_t slot) {
    // CODE_0DAACC, which SMB1 has no counterpart for: CODE_0DA76E's pipe
    // body, but the caller's byte **replaces $07** -- so it is the pipe's
    // row, not a sprite ID; the sprite is always $04. The extra block
    // after CODE_0DA7CD then drops that sprite by the pipe's own height
    // and re-derives its rest position, which is what makes it sit in
    // the pipe's mouth rather than at the row's top.
    //
    // The order is reversed from CODE_0DA76E's: the body run goes down
    // first and the top tile is written at the row the run *ended* on --
    // where the two callers immediately overwrite it with their own
    // $1C/$1D. Returning that row is the point of this function.
    const uint8_t x0 = slot;
    // CODE_0DA7BC
    ClaimObjectSlot(x0, 0x01);
    uint8_t size = ReadObjectHeader(x0);
    scratch06_ = static_cast<uint8_t>(size & 0x07);
    const uint8_t saved = unknownRAM1300_[x0]; // TYA / PHA
    scratch07_ = row;                          // PLA / STA $0007
    if (unknownRAM1300_[x0] != 0) {
        uint8_t s;
        if (FindFreeSpriteSlotFromStart(s)) {
            // CODE_0DA7CD with sprite ID $04.
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + s), 0x04);
            uint16_t sum = static_cast<uint16_t>(ObjectXPositionInScreen() + 8);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosLo + s), static_cast<uint8_t>(sum & 0xFF));
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_XPosHi + s),
                     static_cast<uint8_t>(unknownRAM0725_ + (sum >> 8)));
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosHi + s), 0x01);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteSlotExistsFlag + s), 0x01);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + s), ObjectYPosition());
            InitializePiranhaPlant(s); // CODE_0DCA79
            // CODE_0DAAE6: down by the pipe's height, less $0A.
            uint8_t yPos = static_cast<uint8_t>(
                ReadRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + s)) + (scratch06_ << 4) - 0x0A);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YPosLo + s), yPos);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SubYSpeed + s), yPos);
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_SubYPos + s), static_cast<uint8_t>(yPos + 0x18));
            WriteRam(static_cast<uint16_t>(kRAM_NorSpr_YSpeed + s),
                     static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kRAM_NorSpr_YSpeed + s)) + 1));
        }
    }
    // CODE_0DAB05
    const uint8_t y = saved;
    const uint8_t body = (y + 2) < 8 ? kPipeTiles[y + 2] : 0;
    const uint8_t endRow = StoreColumnRun(body, scratch07_, static_cast<uint8_t>(scratch06_ - 1));
    SetColumnTile(endRow, y < 8 ? kPipeTiles[y] : 0);
    return endRow;
}

void Game::LoadAlternateObject(uint16_t index, uint8_t slot) {
    index = static_cast<uint16_t>(index + 2);
    scratchF3_ = levelDataPointer_;
    uint8_t id = static_cast<uint8_t>(bus_.Read8(scratchF3_ + index) & 0x7F);
    if ((id & 0x01) || (id >> 1) >= 64) {
        return; // a misaligned table read: the data never does this
    }
    const uint8_t x0 = slot;
    uint8_t y;
    switch (id >> 1) {
        case 0: // CODE_0E89BB
            StoreColumnRun(0x40, 0x00, 0x0F);
            break;
        case 8: // CODE_0E89C1
            StoreColumnRun(0x44, 0x01, 0x0F);
            y = ReadAlternateObjectHeader(x0);
            StoreColumnRun(0x40, 0x01, y);
            break;
        case 9: // CODE_0E8970
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            SetColumnTile(scratch07_, 0x00);
            break;
        case 11: // CODE_0E8980 -- new in SMBLL
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            SetColumnTile(scratch07_, 0x60);
            break;
        case 12: // CODE_0E8990 -- new in SMBLL
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            SetColumnTile(scratch07_, 0x61);
            break;
        case 16: { // CODE_0E8A4A: a tile-table object (DATA_0E89DC) that also spawns the goal object
            y = ReadAlternateObjectHeader(x0);
            scratch07_ = y;
            unknownRAM0EE7_ = 0;
            uint8_t count = (y != 0) ? y : 0x08;
            ++count;
            ClaimObjectSlot(x0, count);
            uint8_t ty = unknownRAM1300_[x0];
            uint8_t x = scratch07_;
            scratch06_ = 0x16;
            while (x != 0x0B && x < kColumnRows) { // CODE_0E8A66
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
            // CODE_0E8AC5: SMBLL rewrites row 11 from a small table of
            // floor tiles where SMB1 only patches $56 -> $FB, and it
            // stamps row 12 as well on the $70 case.
            if (unknownRAM0725_ != 0) {
                uint8_t cur = ColumnTile(11);
                uint8_t replacement;
                if (cur == 0x4E) {
                    replacement = 0xFC;
                } else if (cur == 0x22) {
                    replacement = 0x24;
                } else if (cur == 0x70) {
                    replacement = 0x73;
                    SetColumnTile(12, 0x73);
                } else if (cur == 0x66) {
                    replacement = 0x69;
                } else {
                    replacement = 0x74;
                }
                SetColumnTile(11, replacement);
            }
            break;
        }
        case 17: // CODE_0E8AF7 -- new in SMBLL: a bridge-like $07 at a
        case 18: // CODE_0E8AFB    fixed row, the row being the constant
        case 19: { // CODE_0E8AFF  the entry point pushes ($06/$07/$09).
            const uint8_t row = (id >> 1) == 17 ? 0x06 : (id >> 1) == 18 ? 0x07 : 0x09;
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            SetColumnTile(row, 0x07);
            break;
        }
        case 20: { // CODE_0E8B11: alternate two tiles (col[0], col[0]-1 or +1 for $63) down the column
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            uint8_t first = ColumnTile(0);
            uint8_t second = (first == 0x63) ? static_cast<uint8_t>(first + 1) : static_cast<uint8_t>(first - 1);
            y = scratch07_;
            bool odd = (scratch07_ & 0x01) != 0;
            for (;;) {
                if (odd) { // CODE_0E8B2E
                    SetColumnTile(y, second);
                    if (--unknownRAM1300_[x0] & 0x80) {
                        break;
                    }
                    ++y;
                }
                // CODE_0E8B39
                SetColumnTile(y, first);
                if (--unknownRAM1300_[x0] & 0x80) {
                    break;
                }
                ++y;
                odd = true;
            }
            break;
        }
        case 24: { // CODE_0E8B5A: a 9-step staircase
            y = ReadAlternateObjectHeader(x0);
            if (ClaimObjectSlot(x0, y)) {
                unknownRAM0734_ = 0x09;
            }
            --unknownRAM0734_;
            y = unknownRAM0734_;
            if (y < 9) {
                StoreColumnRun(0x62, kStairStartRows[y], kStairRunLengths[y]);
            }
            break;
        }
        case 25: { // CODE_0E8B7D
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            bool skipCheck = false;
            if (unknownRAM1300_[x0] == 0) {
                SetColumnTile(y, 0xF4);
                ++y;
                if (ColumnTile(y) == 0) {
                    SetColumnTile(y, 0xF5);
                    ++y;
                }
            } else {
                // CODE_0E8B9E
                if (ColumnTile(y) != 0) {
                    skipCheck = true;
                } else {
                    SetColumnTile(y, 0xF6);
                }
            }
            for (;;) { // CODE_0E8BA8
                if (!skipCheck && ColumnTile(y) == 0) {
                    SetColumnTile(y, 0xF7);
                }
                skipCheck = false;
                ++y; // CODE_0E8BB2
                if (y == kColumnRows) {
                    break;
                }
            }
            break;
        }
        case 26: { // CODE_0E8BB9
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            SetColumnTile(y, 0x65);
            y = static_cast<uint8_t>(y + 2);
            while (y < kColumnRows && (ColumnTile(y) == 0x63 || ColumnTile(y) == 0x64)) { // CODE_0E8BC9
                SetColumnTile(y, 0x65);
                y = static_cast<uint8_t>(y + 2);
            }
            break;
        }
        case 27: { // CODE_0E8BDF
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            SetColumnTile(y, 0xF8);
            ++y;
            while (y != kColumnRows) { // CODE_0E8BEE
                if (ColumnTile(y) == 0xEC) {
                    break;
                }
                SetColumnTile(y, 0xF9);
                ++y;
            }
            break;
        }
        case 28: { // CODE_0E8C01
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            if (ColumnTile(y) != 0xFD) {
                SetColumnTile(y, 0xFA);
            }
            ++y;
            while (y != kColumnRows) { // CODE_0E8C17
                if (ColumnTile(y) == 0xF1) {
                    break;
                }
                SetColumnTile(y, 0xFB);
                ++y;
            }
            break;
        }
        case 29: { // CODE_0E8C2A
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            if (unknownRAM1300_[x0] == 0) {
                if (ColumnTile(y) != 0x68) {
                    SetColumnTile(y, 0x02);
                }
                SetColumnTile(static_cast<uint8_t>(y + 1), 0xEE);
            } else {
                uint8_t a = (ColumnTile(y) == 0x66) ? 0xEF : 0xEC;
                SetColumnTile(y, a);
                SetColumnTile(static_cast<uint8_t>(y + 1), 0xED);
                SetColumnTile(12, 0x67); // $06AD
            }
            break;
        }
        case 30: { // CODE_0E8C67
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            if (unknownRAM1300_[x0] == 0) {
                uint8_t a;
                if (ColumnTile(y) == 0x66) {
                    a = 0xF3;
                } else {
                    // CODE_0E8C80: fill from two rows down to the bottom
                    // with $67 first (store, then test), then go back to
                    // the object's row.
                    for (uint8_t row = static_cast<uint8_t>(y + 2); row < kColumnRows; ++row) {
                        SetColumnTile(row, 0x67);
                    }
                    y = scratch07_;
                    a = 0xF1;
                }
                SetColumnTile(y, a);
                SetColumnTile(static_cast<uint8_t>(y + 1), 0xF2);
            } else {
                if (ColumnTile(y) != 0x68) {
                    SetColumnTile(y, 0x03);
                }
                SetColumnTile(static_cast<uint8_t>(y + 1), 0xF0);
            }
            break;
        }
        case 31: { // CODE_0E8CAD
            y = ReadAlternateObjectHeader(x0);
            ClaimObjectSlot(x0, y);
            y = scratch07_;
            do { // CODE_0E8CB6
                SetColumnTile(y, 0x70);
                ++y;
            } while (!(--unknownRAM1300_[x0] & 0x80) && y < kColumnRows);
            break;
        }
        case 32: { // CODE_0E8CCF: the J-pipe as an alternate object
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
        case 40: // CODE_0E8D04
            y = ReadAlternateObjectHeader(x0);
            StoreColumnRun(0x78, 0x02, y);
            break;
        case 48: // CODE_0E89A0 -- new in SMBLL: the pipe-with-a-sprite at
        case 56: { // row 1, and CODE_0E89A4 the same at row 4.
            const uint8_t x = AlternateObjectPipeWithSprite((id >> 1) == 48 ? 0x01 : 0x04, x0);
            // CODE_0E89A6's tail: a $1C where the body run ended, bumped
            // to $1D when the row above already holds a $1B.
            SetColumnTile(x, 0x1C);
            if (x > 0 && ColumnTile(static_cast<uint8_t>(x - 1)) == 0x1B) {
                SetColumnTile(x, 0x1D);
            }
            break;
        }
        default:
            break; // CODE_0E896E: PLB; RTL
    }
}

// ---------------------------------------------------------------------------
// CODE_0D8EF0 (line 6369): convert the current column ($06A1) into one
// 8-pixel-wide tile column of the Layer 1 stripe at $1A02. Each Map16
// entry is four tile words {top-left, bottom-left, top-right,
// bottom-right}; the pipeline step's parity picks the half. The stripe
// is: VRAM address (page $0720 : column $0721), $80|$3D (vertical, 62
// bytes), four blank status-bar rows, then 26 tiles.
// ---------------------------------------------------------------------------

void Game::ConvertColumnToTiles() {
    if (unknownRAM0EC9_ != 0) {
        return; // CODE_0D8EEF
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
    for (uint8_t x = 0; x < kColumnRows; ++x) { // CODE_0D8F34
        uint8_t m = nextColumnOfLevelData_[x];
        uint8_t cls = static_cast<uint8_t>(m >> 6);
        uint16_t table = static_cast<uint16_t>(bus_.Read8(kROM_Map16PointerLo + cls) |
                                               (bus_.Read8(kROM_Map16PointerHi + cls) << 8));
        uint16_t entry = static_cast<uint16_t>(table + ((m & 0x3F) << 3) + half);
        uint32_t source = 0x0D0000u | entry;
        bus_.Write16(kLevelColumnStripeBuffer + 0x0E + index, bus_.Read16(source));
        bus_.Write16(kLevelColumnStripeBuffer + 0x10 + index, bus_.Read16(source + 2));
        index = static_cast<uint16_t>(index + 4);
    }
    // CODE_0D8F8B: a $18A2/$18A3 top tile (the flagpole/castle tops that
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
        // CODE_0D8FD3, which SMB1 has no counterpart for: the two lava
        // surface tiles also count a column, before the water test.
        if (tile == 0x086A || tile == 0x0863) {
            ++unknownRAM0ECE_;
        }
        tile = bus_.Read16(kLevelColumnStripeBuffer + 2 - 0x0A + next);
        if (tile == 0x0024 || tile == 0x10A4) {
            unknownRAM0ECE_ |= 0x0100;
        } else if (tile == 0x0A08) {
            unknownRAM0ECE_ &= 0xFF00;
        }
        BufferWaterSurfaceStripe(); // CODE_0E87FF
    }
    // CODE_0D9007: next VRAM column; the other tilemap page every 32.
    ++unknownRAM0721_;
    if ((unknownRAM0721_ & 0x1F) == 0) {
        unknownRAM0721_ = 0;
        unknownRAM0720_ ^= 0x04;
    }
    stripeImageToUpload_ = 0x06;
}

void Game::BufferWaterSurfaceStripe() {
    // CODE_0E87FF: queue a 4-tile vertical stripe of water-surface tiles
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
    uint16_t x = bus_.Read16(kStripeImageUploadIndex);
    uint32_t t = kStripeImageUploadTable + x;
    bus_.Write8(t + 0, static_cast<uint8_t>(address >> 8)); // XBA: big-endian VRAM address
    bus_.Write8(t + 1, static_cast<uint8_t>(address & 0xFF));
    bus_.Write16(t + 2, 0x0780); // vertical, 8 bytes
    for (uint32_t i = 0; i < 4; ++i) {
        bus_.Write16(t + 4 + i * 2, tiles[i]);
    }
    bus_.Write16(t + 12, 0xFFFF);
    bus_.Write16(kStripeImageUploadIndex, static_cast<uint16_t>(x + 0x0C));
}

} // namespace Games::SMBLL
