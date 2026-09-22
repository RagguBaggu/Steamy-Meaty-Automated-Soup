#include "Games/SMBLL/Game.h"

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

// The Layer 3 background: CODE_0E85DD's per-column trigger, the two cloud
// columns it queues (CODE_0E8616) and the water surface's animated pair
// (CODE_0E86B7). The status-bar, preview and score text already live in
// GameModes.cpp where the loader's sub-states call them; the game-over
// screen's image (CODE_0E8D2E) is the one still to come.
//
// The whole chain is classed identical to SMB1's by the aligner, so it is
// seeded from Source/Games/SMB1/LevelText.cpp -- which matters here more
// than usual, because SMB1's port carries a fix the listing does not: see
// ComputeLayer3Column. Bank $0E is unshifted.

namespace Games::SMBLL {

namespace {

// DATA_0EBB6D (line 26600, "Note: Layer 3 cloud tilemap"): 24 rows of 16
// bytes = 0x180, one 2x2 cell per 8 bytes, indexed by the cloud map's
// byte << 3. The FREE_BYTES pad that follows confirms both the size and
// the build arm -- the `else` arm's 1555 bytes are exactly
// $0EC300 - ($0EBB6D + $180).
constexpr uint32_t kROM_Layer3CloudBGTilemap = 0x0EBB6D;

} // namespace

// ---------------------------------------------------------------------------
// CODE_0E85DD (line 23240): the Layer 3 column trigger, run by the column
// pipeline. Does nothing until the Layer 2 interpreter has turned the
// Layer 3 background on.
// ---------------------------------------------------------------------------

void Game::BufferLayer3Tilemap() {
    if (enableLayer3BGFlag_ == 0) {
        return;
    }
    ComputeLayer3Column(); // JSR CODE_0E8706
    BufferLayer3TilemapBody();
}

void Game::BufferLayer3TilemapBody() {
    // CODE_0E85E8, which CODE_0E85D8 is the JSL-able entry to: water
    // levels animate the surface, the overworld gets two more cloud
    // columns; either arms the raster IRQ.
    unknownRAM0ED6_ &= 0x80;
    if (currentLevelType_ == 0) {
        BufferAnimatedWaterSurfaceTiles(); // JSR CODE_0E86B7
        stripeImageToUpload_ = 0x06;
    } else if (currentLevelType_ == 0x01) {
        BufferLayer3CloudTilemap(); // JSR CODE_0E8616
        layer2QueuePendingFlag_ = 0x01; // $0ED4: the $7F2002 queue has entries
    } else {
        return; // CODE_0E8612
    }
    // CODE_0E860D
    irqEnableFlag_ = 0x01;
}

void Game::ComputeLayer3Column() {
    // CODE_0E8706: ($F3 | $F4 << 8) = the Layer 3 position + $120 with its
    // bytes swapped ($0EEE is read 16-bit under REP #$30, then XBA), so
    // $F3 is the screen/page byte and $F4 the pixel byte.
    const uint16_t sum =
        static_cast<uint16_t>((layer3XPosLo_ | (layer3XPosHi_ << 8)) + 0x0120);
    scratchF3_ = (scratchF3_ & 0xFF0000u) | static_cast<uint32_t>(sum >> 8) |
                 (static_cast<uint32_t>(sum & 0xFF) << 8);
    // CODE_0E8706 has no RTS: it FALLS THROUGH into CODE_0E8714, which
    // turns that position into the BG3 tilemap address the stripe needs.
    // Without it the cloud columns keep the raw position as their VRAM
    // address and land in BG1's tilemap ($00xx/$04xx) instead of BG3's
    // ($58xx/$5Cxx). That is a real defect SMB1 shipped and had reported
    // from play-testing (the status bar's "garbage columns"), which is
    // why this file is seeded from SMB1's port and not from the listing.
    // CODE_0E8714 has its own caller in BufferLayer3CloudRows, so it
    // stays a separate function rather than being inlined here.
    Layer3ColumnVRAMAddress();
}

void Game::Layer3ColumnVRAMAddress() {
    // CODE_0E8714: $F3 -> the BG3 tilemap page ($58 or $5C by the screen's
    // parity), $F4 -> $80 + tile column (row 4's word address low byte).
    uint8_t f3 = static_cast<uint8_t>(scratchF3_ & 0xFF);
    uint8_t f4 = static_cast<uint8_t>((scratchF3_ >> 8) & 0xFF);
    f3 = (f3 & 0x01) ? 0x5C : 0x58;
    f4 = static_cast<uint8_t>((f4 >> 3) + 0x80);
    scratchF3_ = (scratchF3_ & 0xFF0000u) | f3 | (static_cast<uint32_t>(f4) << 8);
}

void Game::BufferLayer3CloudTilemap() {
    // CODE_0E8616: 14 cloud cells down the column at $0ED9 in the $7F3000
    // cloud map, each 2x2 tiles from DATA_0EBB6D, as two 28-tile vertical
    // entries of the $7F2002 queue (VRAM $F4 | $F3 << 8 and the next
    // column).
    uint16_t cell = unknownRAM0ED9_;                // $00
    uint16_t x = bus_.Read16(kLayer2TilemapQueue);  // $7F2000
    const uint16_t address = static_cast<uint16_t>(((scratchF3_ & 0xFF) << 8) |
                                                   ((scratchF3_ >> 8) & 0xFF)); // XBA of $F3/$F4
    bus_.Write16(kLayer2TilemapQueue + 0x02 + x, address);
    bus_.Write16(kLayer2TilemapQueue + 0x3C + x, static_cast<uint16_t>(address + 1));
    for (uint32_t i = 0; i < 0x0E; ++i) { // CODE_0E8633, $F7 = $0E
        const uint32_t entry = kROM_Layer3CloudBGTilemap +
                               (static_cast<uint32_t>(bus_.Read8(0x7F3000 + cell)) << 3);
        bus_.Write16(kLayer2TilemapQueue + 0x04 + x, bus_.Read16(entry + 0));
        bus_.Write16(kLayer2TilemapQueue + 0x06 + x, bus_.Read16(entry + 2));
        bus_.Write16(kLayer2TilemapQueue + 0x3E + x, bus_.Read16(entry + 4));
        bus_.Write16(kLayer2TilemapQueue + 0x40 + x, bus_.Read16(entry + 6));
        x = static_cast<uint16_t>(x + 4);
        cell = static_cast<uint16_t>(cell + 0x0010);
    }
    const uint16_t base = bus_.Read16(kLayer2TilemapQueue);
    bus_.Write16(kLayer2TilemapQueue + 0x76 + base, 0xFFFF);
    bus_.Write16(kLayer2TilemapQueue, static_cast<uint16_t>(base + 0x0074));
    // Next cloud column; the next screen's block every 16, wrapping at $A80.
    if (((unknownRAM0ED9_ + 1) & 0x000F) == 0) {
        unknownRAM0ED9_ = static_cast<uint16_t>((unknownRAM0ED9_ & 0xFFF0) + 0x00E0);
    } else {
        ++unknownRAM0ED9_; // CODE_0E869E
    }
    if (unknownRAM0ED9_ >= 0x0A80) { // CODE_0E86A1
        unknownRAM0ED9_ = 0;
    }
    // $F3/$F4 += $0200: two tile columns on.
    const uint16_t f34 =
        static_cast<uint16_t>(((scratchF3_ & 0xFF) | (((scratchF3_ >> 8) & 0xFF) << 8)) + 0x0200);
    scratchF3_ = (scratchF3_ & 0xFF0000u) | (f34 & 0xFF) |
                 (static_cast<uint32_t>(f34 >> 8) << 8);
}

// ---------------------------------------------------------------------------
// CODE_0E86B7 (line 23383): a water level's surface, two 2-tile stripe
// entries whose tiles alternate on bit 9 of $F3.
// ---------------------------------------------------------------------------

void Game::BufferAnimatedWaterSurfaceTiles() {
    const uint16_t x = bus_.Read16(kLevelColumnStripeBuffer);
    const uint16_t address = static_cast<uint16_t>(scratchF3_ & 0xFFFF);
    bus_.Write16(kLevelColumnStripeBuffer + 0x02 + x, address);
    bus_.Write16(kLevelColumnStripeBuffer + 0x08 + x, static_cast<uint16_t>(address + 0x0100));
    // $F3 ends up two tile rows on, and its bit 9 is what picks the pair.
    const uint16_t next = static_cast<uint16_t>(address + 0x0200);
    scratchF3_ = (scratchF3_ & 0xFF0000u) | next;
    bus_.Write16(kLevelColumnStripeBuffer + 0x04 + x, 0x0100);
    bus_.Write16(kLevelColumnStripeBuffer + 0x0A + x, 0x0100);
    const bool secondPair = (next & 0x0200) != 0; // CODE_0E86E6
    bus_.Write16(kLevelColumnStripeBuffer + 0x06 + x, secondPair ? 0x2C2E : 0x2C2C);
    bus_.Write16(kLevelColumnStripeBuffer + 0x0C + x, secondPair ? 0x2C2F : 0x2C2D);
    bus_.Write16(kLevelColumnStripeBuffer + 0x0E + x, 0xFFFF);
    bus_.Write16(kLevelColumnStripeBuffer,
                 static_cast<uint16_t>(bus_.Read16(kLevelColumnStripeBuffer) + 0x000C));
}

} // namespace Games::SMBLL
