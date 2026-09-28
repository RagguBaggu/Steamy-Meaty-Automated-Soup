#include "Games/SMB1/Game.h"

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

// Text and title-logo stripes: the status-bar / level-preview / game-over
// text (CODE_039109 and its patch routines), the score / coin / timer
// digit stripes (CODE_039C8F), the game-over screen's images
// (CODE_0491DD), the two-player game-over text, the SMB1 title logo +
// menu (CODE_038E7A's copy) and the Layer 3 trigger shell
// (SMB3_BufferLayer3Tilemap). Line numbers are
// SMB1/Routine_Macros_SMB1.asm's. Bank $03 data here lives in the -13
// byte region of the USA ROM (AssetManifest.cpp's rule): the USA address
// is what the constants hold, the label is in the comment.

namespace Games::SMB1 {

namespace {

// The SMB1_TextStripes blob (USA $038F1A = DATA_038F27).
constexpr uint32_t kROM_TextStripes = 0x038F1A;          // DATA_038F27: $FF-terminated stripes, back to back
constexpr uint32_t kROM_TextStripeOffsets = 0x0390E4;    // DATA_0390F1: 12 word offsets into the above
constexpr uint32_t kROM_TwoPlayerGameOverText = 0x039030;// DATA_03903D: one-player game-over text, $FF-terminated
constexpr uint32_t kROM_NamePatchMario = 0x0390BA;       // DATA_0390C7: "MARIO" tiles for the 2P preview text
constexpr uint32_t kROM_NamePatchLuigi = 0x0390C4;       // DATA_0390D1: "LUIGI"
constexpr uint32_t kROM_NamePatchOther = 0x0390CE;       // DATA_0390DB
constexpr uint32_t kROM_WarpZoneDigits = 0x0390D8;       // DATA_0390E5: 3 x 4 digit tiles for the warp-zone text
// The SMB1_GameOverStripeImages blob ($049C55, bank $04 unshifted): three
// $FFFF-terminated stripe images back to back (sizes measured in the ROM).
constexpr uint32_t kROM_GameOverImage_Mario = 0x049C55;    // SMB1_GameOverScreenStripeImage_Mario
constexpr uint32_t kROM_GameOverImage_Luigi = 0x049CC7;    // .Luigi
constexpr uint32_t kROM_GameOverImage_TitleLogo = 0x049D59;// .TitleLogo
constexpr uint32_t kROM_PaletteRows_04B623 = 0x04B623;     // DATA_04B623: three palette rows (in the colour-pool blob)
// The SMB1_TitleScreenLogoStripe blob ($05D850, unshifted: the bank $05
// shift starts after it).
constexpr uint32_t kROM_TitleScreenLogoStripe = 0x05D850;  // TitleScreenLogoAndMenuStripeImage, $FFFF-terminated

// DATA_048877 / DATA_048886: the "MARIO" / "LUIGI" name stripes for the
// level-preview text, each a complete $FF-terminated stripe (VRAM $5843).
constexpr uint8_t kNameStripeMario[15] = {0x58, 0x43, 0x00, 0x09, 0x16, 0x20, 0x0A, 0x20, 0x1B, 0x20, 0x12, 0x20, 0x18, 0x20, 0xFF};
constexpr uint8_t kNameStripeLuigi[15] = {0x58, 0x43, 0x00, 0x09, 0x15, 0x20, 0x1E, 0x20, 0x12, 0x20, 0x10, 0x20, 0x12, 0x20, 0xFF};
// DATA_0486FD (USA arm): the two-player game-over text, two stripes + $FFFF.
constexpr uint8_t kTwoPlayerGameOverText[34] = {
    0x09, 0xCD, 0x00, 0x0F, 0xA1, 0x02, 0xA2, 0x02, 0xA3, 0x02, 0xA4, 0x02, 0xA5, 0x02, 0xA6, 0x02, 0xA7, 0x02, 0xA8, 0x02,
    0x0A, 0x0D, 0x00, 0x07, 0xA9, 0x02, 0xAA, 0x02, 0xAB, 0x02, 0xAC, 0x02,
    0xFF, 0xFF,
};
// DATA_039C71 (USA $039C64): per digit-stripe entry {VRAM low byte,
// flags, digit count, pad}; the VRAM high byte is $58 (BG3 status bar)
// except entry 0, the title screen's top score at $02EF.
constexpr uint8_t kScoreStripeHeaders[6][4] = {
    {0xEF, 0x00, 0x06, 0x00}, // top score
    {0x62, 0x00, 0x06, 0x00}, // Mario's score
    {0x62, 0x00, 0x06, 0x00}, // Luigi's score
    {0x6D, 0x00, 0x02, 0x00}, // Mario's coins
    {0x6D, 0x00, 0x02, 0x00}, // Luigi's coins
    {0x7A, 0x00, 0x03, 0x00}, // timer
};
// DATA_039C89 (USA $039C7C): where each entry's digits END in the digit
// RAM run at RAM_SMB1_TitleScreen_TopScoreMillionsDigit ($07C8).
constexpr uint8_t kScoreDigitEnds[6] = {0x06, 0x0C, 0x12, 0x18, 0x1E, 0x24};
constexpr uint16_t kRAM_DigitRun = 0x07C8;
// DATA_03BD32: the CODE_039C8F argument per character (low nibble = score
// entry - 1, high nibble = coin entry - 1).
constexpr uint8_t kScoreStripeForCharacter[2] = {0x02, 0x13};

} // namespace

// ---------------------------------------------------------------------------
// CODE_039109 (line 2575): copy one of the fixed text stripes into the
// $1702 table (the caller's sub-state is one frame, so the VBlank upload
// picks it up), then patch it per `which`:
//   0 = status bar ("MARIO   WORLD   TIME" ...), 1 = level preview
//   ("WORLD x-y", lives), 2/3 = preview/game-over variants (2P name
//   patches), 4+ = the warp-zone text with its three digits.
// ---------------------------------------------------------------------------

void Game::BufferStatusBarText(uint8_t which) {
    uint8_t entry = static_cast<uint8_t>(which << 1);
    if (entry >= 0x04) {
        if (entry >= 0x08) {
            entry = 0x08;
        }
        if (twoPlayerGameFlag_ == 0) {
            ++entry;
        }
    }
    uint16_t x = bus_.Read16(kROM_TextStripeOffsets + static_cast<uint32_t>(entry) * 2);
    uint16_t y = StripeIndex();
    for (;;) { // CODE_039130
        uint8_t b = bus_.Read8(kROM_TextStripes + x);
        if (b == 0xFF) {
            break;
        }
        bus_.Write8(kStripeImageUploadTable + y, b);
        ++x;
        ++y;
    }
    bus_.Write8(kStripeImageUploadTable + y, 0xFF);
    scratch00E4_ = static_cast<uint8_t>(y & 0xFF); // STY.b $E4 (16-bit)
    scratch00E5_ = static_cast<uint8_t>(y >> 8);
    if (which >= 0x04) {
        // CODE_0391E7: the warp-zone digits at 6-byte steps from +$32.
        uint8_t digit = static_cast<uint8_t>((which - 4) << 2);
        uint8_t yy = static_cast<uint8_t>(StripeIndex() & 0xFF);
        uint8_t end = static_cast<uint8_t>(0x12 + (StripeIndex() & 0xFF));
        do { // CODE_039200
            bus_.Write8(kStripeImageUploadTable + 0x32 + yy, bus_.Read8(kROM_WarpZoneDigits + digit));
            ++digit;
            yy = static_cast<uint8_t>(yy + 6);
        } while (yy < end);
        SetStripeIndex(static_cast<uint16_t>(StripeIndex() + 0x0040));
        return;
    }
    if (which == 0x01) {
        // CODE_039150: the name stripe is appended (CODE_048895), then
        // the lives count, world and level go into the text's digit slots.
        const uint8_t* name = currentCharacter_ != 0 ? kNameStripeLuigi : kNameStripeMario;
        for (uint32_t i = 0; i < 15; ++i) {
            bus_.Write8(kStripeImageUploadTable + y + i, name[i]);
        }
        uint16_t base = StripeIndex();
        uint8_t a = static_cast<uint8_t>(playerCurrentLifeCount_ + 1);
        if (a >= 0x0A) {
            scratch00E4_ = 0; // hundreds
            scratch00E5_ = 0; // tens
            while (a >= 0x64) { // CODE_039167
                a = static_cast<uint8_t>(a - 0x64);
                ++scratch00E4_;
            }
            while (a >= 0x0A) { // CODE_039173
                a = static_cast<uint8_t>(a - 0x0A);
                ++scratch00E5_;
            }
            if (scratch00E4_ != 0) {
                bus_.Write8(kStripeImageUploadTable + 0x0C + base, scratch00E4_); // [$06].LowByte,x
            }
            bus_.Write8(kStripeImageUploadTable + 0x0E + base, scratch00E5_);     // [$07]
        }
        bus_.Write8(kStripeImageUploadTable + 0x10 + base, a);                                        // [$08]
        bus_.Write8(kStripeImageUploadTable + 0x2C + base, static_cast<uint8_t>(RandoShownWorld(0) + 1));  // [$16] (the randomizer's slot)
        bus_.Write8(kStripeImageUploadTable + 0x30 + base, static_cast<uint8_t>(RandoShownLevel(0) + 1)); // [$18]
        if (hardModeActiveFlag_ != 0) {
            bus_.Write8(kStripeImageUploadTable + 0x2A + base, 0x2A); // [$15]
        }
        return;
    }
    // CODE_0391AF (which 2 and 3): in a two-player game the second
    // player's text gets the other name. Not in the cartridge: so does a
    // one-player game played as Luigi (the randomizer's characters, plan §6),
    // whose $0EC3 is still the last level's here.
    const bool soloLuigi = twoPlayerGameFlag_ == 0 && currentCharacter_ != 0 && entry != 0x04 && entry != 0x06;
    if (!soloLuigi && (twoPlayerGameFlag_ == 0 || unknownRAM0EC3_ == 0)) {
        return;
    }
    uint8_t yy = static_cast<uint8_t>((StripeIndex() & 0xFF) + 9);
    if (entry == 0x04 || entry == 0x06) {
        for (int i = yy; i >= 0; --i) { // CODE_0391CB
            bus_.Write8(kStripeImageUploadTable + 0x04 + static_cast<uint32_t>(i), bus_.Read8(kROM_NamePatchMario + static_cast<uint32_t>(i)));
            bus_.Write8(kStripeImageUploadTable + 0x12 + static_cast<uint32_t>(i), bus_.Read8(kROM_NamePatchLuigi + static_cast<uint32_t>(i)));
        }
    } else {
        for (int i = yy; i >= 0; --i) { // CODE_0391DC
            bus_.Write8(kStripeImageUploadTable + 0x04 + static_cast<uint32_t>(i), bus_.Read8(kROM_NamePatchOther + static_cast<uint32_t>(i)));
        }
    }
}

void Game::BufferGameOverPlayerText() {
    // CODE_038E1B: the one-player game-over text appended at $E4, byte by
    // byte through its $FF (INC/BNE on the byte).
    uint16_t y = static_cast<uint16_t>(scratch00E4_); // STZ $E5; LDY $E4 (16-bit)
    scratch00E5_ = 0;
    uint32_t x = 0;
    for (;;) { // CODE_038E26
        uint8_t b = bus_.Read8(kROM_TwoPlayerGameOverText + x);
        bus_.Write8(kStripeImageUploadTable + y, b);
        ++x;
        ++y;
        if (b == 0xFF) {
            break;
        }
    }
    SetStripeIndex(y);
}

void Game::BufferTwoPlayerGameOverText() {
    // CODE_0486DF: DATA_0486FD's words appended at Y (= $E4's low byte
    // after CODE_039109) through the $FFFF.
    uint16_t y = static_cast<uint16_t>(scratch00E4_);
    for (uint32_t x = 0; x < sizeof(kTwoPlayerGameOverText); x += 2) {
        bus_.Write8(kStripeImageUploadTable + y, kTwoPlayerGameOverText[x]);
        bus_.Write8(kStripeImageUploadTable + y + 1, kTwoPlayerGameOverText[x + 1]);
        y = static_cast<uint16_t>(y + 2);
    }
    SetStripeIndex(y);
}

// ---------------------------------------------------------------------------
// Digit stripes: CODE_039C8F (line 3437, SMAS arm) builds up to two of
// the six score/coin/timer stripes from a packed argument; CODE_03BD6C
// wraps it with the leading-zero blanking.
// ---------------------------------------------------------------------------

void Game::BufferScoreDigitsEntry(uint8_t a) {
    // CODE_039C9A: A + 1 (low nibble) selects the entry; 6+ is nothing.
    a = static_cast<uint8_t>((a + 1) & 0x0F);
    if (a >= 0x06) {
        return;
    }
    const uint8_t entry = a;
    uint8_t vramHi = 0x58;
    uint8_t attribute = 0x20;
    if (entry == 0) {
        vramHi = 0x02; // the title screen's top score, on BG1
        attribute = 0x28;
    }
    scratchF9_ = attribute;
    uint16_t x = StripeIndex();
    const uint8_t count = kScoreStripeHeaders[entry][2]; // $03
    bus_.Write8(kStripeImageUploadTable + x + 0, vramHi);
    bus_.Write8(kStripeImageUploadTable + x + 1, kScoreStripeHeaders[entry][0]);
    bus_.Write8(kStripeImageUploadTable + x + 2, kScoreStripeHeaders[entry][1]);
    bus_.Write8(kStripeImageUploadTable + x + 3, static_cast<uint8_t>((count << 1) - 1));
    uint8_t digit = static_cast<uint8_t>(kScoreDigitEnds[entry] - count);
    for (uint8_t i = 0; i < count; ++i) { // CODE_039CDF
        bus_.Write8(kStripeImageUploadTable + x + 4 + i * 2, ReadRam(static_cast<uint16_t>(kRAM_DigitRun + digit + i)));
        bus_.Write8(kStripeImageUploadTable + x + 5 + i * 2, scratchF9_);
    }
    uint16_t next = static_cast<uint16_t>(x + 4 + count * 2);
    bus_.Write8(kStripeImageUploadTable + next, 0xFF);
    SetStripeIndex(next);
}

void Game::BufferScoreDigits(uint8_t which) {
    // CODE_039C8F: the low nibble's entry, then the high nibble's.
    scratch00_ = which;
    BufferScoreDigitsEntry(which);
    BufferScoreDigitsEntry(static_cast<uint8_t>(which >> 4));
}

void Game::BufferScoreStripe(uint8_t which) {
    // CODE_03BD6C: after the digits, blank a leading zero of the last
    // 6-digit stripe (tile $28, or $24 for the title screen's BG1 copy).
    BufferScoreDigits(which);
    uint16_t y = StripeIndex();
    if (bus_.Read8(0x0016F6 + y) == 0) {
        uint8_t blank = 0x28;
        if (bus_.Read8(0x0016F2 + y) == 0x02) {
            blank = 0x24;
        }
        bus_.Write8(0x0016F6 + y, blank);
    }
}

void Game::BufferScoreStripeForCharacter() {
    // CODE_03BD66: the current player's score + coins (DATA_03BD32[$0EC3]).
    BufferScoreStripe(kScoreStripeForCharacter[unknownRAM0EC3_ & 0x01]);
}

// ---------------------------------------------------------------------------
// CODE_0491DD (line 20935): the game-over screen's image into the $1A02
// table (the character's picture, then the small title logo), three
// palette rows, and the game-over tileset.
// ---------------------------------------------------------------------------

void Game::BufferGameOverText() {
    uint16_t y = bus_.Read16(kLevelColumnStripeBuffer); // $1A00
    // Each copy stops ON its $FFFF (INC/BEQ before the INY), so the next
    // image overwrites the terminator and the index ends on the last one.
    auto copyImage = [&](uint32_t source) {
        for (;;) {
            uint16_t word = bus_.Read16(source);
            bus_.Write16(kLevelColumnStripeBuffer + 2 + y, word);
            if (word == 0xFFFF) {
                break;
            }
            source += 2;
            y = static_cast<uint16_t>(y + 2);
        }
    };
    copyImage(unknownRAM0EC3_ != 0 ? kROM_GameOverImage_Luigi : kROM_GameOverImage_Mario);
    copyImage(kROM_GameOverImage_TitleLogo);
    bus_.Write16(kLevelColumnStripeBuffer, y);
    // CODE_049724 x3: DATA_04B623's three rows into palettes 5-7.
    for (uint32_t i = 0; i < 48; ++i) {
        bus_.Write16(kPaletteMirror + 0xA0 + i * 2, bus_.Read16(kROM_PaletteRows_04B623 + i * 2));
    }
    layer2XPosLo_ = 0; // STZ.w (16-bit)
    layer2XPosHi_ = 0;
    layer3XPosLo_ = 0;
    layer3XPosHi_ = 0;
    stripeImageToUpload_ = 0x06;
    unknownRAM0ED1_ = 0;
    bus_.Write8(0x210F, 0x00);
    bus_.Write8(0x210F, 0x00);
    bus_.Write8(0x2111, 0x00);
    bus_.Write8(0x2111, 0x00);
    mainScreenLayersMirror_ = 0x17;
    unknownRAM0099_ = 0x0A;
    unknownRAM0E20_ = 0x0A;
    updateEntirePaletteFlag_ = 0x01;
    UploadTilesetGraphics(); // CODE_05E702
    unknownRAM0E66_ = 0xFF;
    layer2YPosLo_ = 0;
    layer2YPosHi_ = 0;
    bus_.Write8(0x2110, 0x00);
    bus_.Write8(0x2110, 0x00);
}

// ---------------------------------------------------------------------------
// CODE_038E7A (line 2298): the SMB1 title logo + menu text stripe image.
// ---------------------------------------------------------------------------

void Game::BufferTitleScreenLogo() {
    uint16_t x = StripeIndex();
    uint32_t source = kROM_TitleScreenLogoStripe;
    for (;;) { // CODE_038E8C
        uint16_t word = bus_.Read16(source);
        bus_.Write16(kStripeImageUploadTable + x, word);
        if (word == 0xFFFF) {
            break; // the index lands on the terminator
        }
        source += 2;
        x = static_cast<uint16_t>(x + 2);
    }
    SetStripeIndex(x);
}

// ---------------------------------------------------------------------------
// SMB3_BufferLayer3Tilemap (line 20021, misnamed: it lives in the SMB1
// file): the Layer 3 column trigger. Only does anything once the Layer 2
// interpreter has enabled the Layer 3 background.
// ---------------------------------------------------------------------------

void Game::BufferLayer3Tilemap() {
    if (enableLayer3BGFlag_ == 0) {
        return;
    }
    ComputeLayer3Column(); // CODE_048C77
    BufferLayer3TilemapBody();
}

void Game::BufferLayer3TilemapBody() {
    // CODE_048B49 -> CODE_048B59: water levels animate the surface, the
    // overworld gets two more cloud columns; either arms the raster IRQ.
    unknownRAM0ED6_ &= 0x80;
    if (currentLevelType_ == 0) {
        BufferAnimatedWaterSurfaceTiles(); // $048C28
        stripeImageToUpload_ = 0x06;
    } else if (currentLevelType_ == 0x01) {
        BufferLayer3CloudTilemap();
        layer2QueuePendingFlag_ = 0x01; // $0ED4: the $7F2002 queue has entries
    } else {
        return;
    }
    irqEnableFlag_ = 0x01;
}

void Game::ComputeLayer3Column() {
    // CODE_048C77: ($F3 | $F4 << 8) = the Layer 3 position + $120 with
    // its bytes swapped: $F3 = screen/page byte, $F4 = pixel byte.
    uint16_t sum = static_cast<uint16_t>((layer3XPosLo_ | (layer3XPosHi_ << 8)) + 0x0120);
    scratchF3_ = (scratchF3_ & 0xFF0000u) | static_cast<uint32_t>(sum >> 8) | (static_cast<uint32_t>(sum & 0xFF) << 8);
    // CODE_048C77 has no RTS: it FALLS THROUGH into CODE_048C85, which
    // turns that position into the BG3 tilemap address the stripe actually
    // needs. Without this the cloud columns keep the raw position as their
    // VRAM address and land in BG1's tilemap ($00xx/$04xx) instead of
    // BG3's ($58xx/$5Cxx) -- the status bar's black/white "garbage
    // columns" were misdirected cloud columns. CODE_048C85 has its own
    // callers (BufferLayer3CloudRows), which is why it stays a separate
    // function rather than being inlined here.
    Layer3ColumnVRAMAddress(); // falls through to CODE_048C85
}

void Game::Layer3ColumnVRAMAddress() {
    // CODE_048C85: $F3 -> the BG3 tilemap page ($58 or $5C by the screen's
    // parity), $F4 -> $80 + tile column (row 4's word address low byte).
    uint8_t f3 = static_cast<uint8_t>(scratchF3_ & 0xFF);
    uint8_t f4 = static_cast<uint8_t>((scratchF3_ >> 8) & 0xFF);
    f3 = (f3 & 0x01) ? 0x5C : 0x58;
    f4 = static_cast<uint8_t>((f4 >> 3) + 0x80);
    scratchF3_ = (scratchF3_ & 0xFF0000u) | f3 | (static_cast<uint32_t>(f4) << 8);
}

void Game::BufferLayer3CloudTilemap() {
    // SMB3_BufferLayer3CloudTilemap ($048B87): 14 cloud cells down the
    // column at $0ED9 in the $7F3000 cloud map, each 2x2 tiles from
    // SMB1_Layer3CloudBGTilemap, as two 28-tile vertical entries of the
    // $7F2002 queue (VRAM $F4 | $F3 << 8 and the next column).
    constexpr uint32_t kROM_Layer3CloudBGTilemap = 0x04BD09;
    uint16_t cell = unknownRAM0ED9_;                                    // $00
    uint16_t x = bus_.Read16(kLayer2TilemapQueue);                       // $7F2000
    uint16_t address = static_cast<uint16_t>(((scratchF3_ & 0xFF) << 8) | ((scratchF3_ >> 8) & 0xFF)); // XBA of $F3/$F4
    bus_.Write16(kLayer2TilemapQueue + 0x02 + x, address);
    bus_.Write16(kLayer2TilemapQueue + 0x3C + x, static_cast<uint16_t>(address + 1));
    for (uint32_t i = 0; i < 0x0E; ++i) { // CODE_048BA4, $F7 = $0E
        uint32_t entry = kROM_Layer3CloudBGTilemap + (static_cast<uint32_t>(bus_.Read8(0x7F3000 + cell)) << 3);
        bus_.Write16(kLayer2TilemapQueue + 0x04 + x, bus_.Read16(entry + 0));
        bus_.Write16(kLayer2TilemapQueue + 0x06 + x, bus_.Read16(entry + 2));
        bus_.Write16(kLayer2TilemapQueue + 0x3E + x, bus_.Read16(entry + 4));
        bus_.Write16(kLayer2TilemapQueue + 0x40 + x, bus_.Read16(entry + 6));
        x = static_cast<uint16_t>(x + 4);
        cell = static_cast<uint16_t>(cell + 0x0010);
    }
    uint16_t base = bus_.Read16(kLayer2TilemapQueue);
    bus_.Write16(kLayer2TilemapQueue + 0x76 + base, 0xFFFF);
    bus_.Write16(kLayer2TilemapQueue, static_cast<uint16_t>(base + 0x0074));
    // Next cloud column; the next screen's block every 16, wrapping at $A80.
    if (((unknownRAM0ED9_ + 1) & 0x000F) == 0) {
        unknownRAM0ED9_ = static_cast<uint16_t>((unknownRAM0ED9_ & 0xFFF0) + 0x00E0);
    } else {
        ++unknownRAM0ED9_;
    }
    if (unknownRAM0ED9_ >= 0x0A80) {
        unknownRAM0ED9_ = 0;
    }
    // $F3/$F4 += $0200: two tile columns on.
    uint16_t f34 = static_cast<uint16_t>(((scratchF3_ & 0xFF) | ((scratchF3_ >> 8) & 0xFF) << 8) + 0x0200);
    scratchF3_ = (scratchF3_ & 0xFF0000u) | (f34 & 0xFF) | (static_cast<uint32_t>(f34 >> 8) << 8);
}

// ---------------------------------------------------------------------------
// SMB1_BufferAnimatedWaterSurfaceTiles ($048C28, line 20139): a water
// level's Layer 3 is one row of surface tiles, so instead of the clouds'
// 28-tile columns it queues two single-tile stripe entries a tile row
// apart, and alternates between the two tile pairs every other column --
// which is what makes the surface ripple as the level scrolls.
//
// $F3/$F4 is the byte-swapped VRAM word address CODE_048C77 just left
// there, read here as the plain 16-bit value at $F3 because that is
// already the order a stripe header wants it in.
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
    const bool secondPair = (next & 0x0200) != 0;
    bus_.Write16(kLevelColumnStripeBuffer + 0x06 + x, secondPair ? 0x2C2E : 0x2C2C);
    bus_.Write16(kLevelColumnStripeBuffer + 0x0C + x, secondPair ? 0x2C2F : 0x2C2D);
    bus_.Write16(kLevelColumnStripeBuffer + 0x0E + x, 0xFFFF);
    bus_.Write16(kLevelColumnStripeBuffer,
                 static_cast<uint16_t>(bus_.Read16(kLevelColumnStripeBuffer) + 0x000C));
}

} // namespace Games::SMB1
