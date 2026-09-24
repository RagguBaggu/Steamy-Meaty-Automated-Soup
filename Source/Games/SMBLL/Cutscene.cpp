// The Peach-and-Toad sprite's own drawing, which the draw engine hands off
// to instead of drawing the sprite's tiles itself: Peach standing in the
// last castle (CODE_00C4BB) and Toad's rustling bag (CODE_00D57A). M3
// Unit 6. The cutscene around them -- GameMode02, the ending, and Toad's
// per-world scenes once he breaks out of the bag (CODE_00D626) -- is
// M4's and lands in this file then, as SMB1's Cutscene.cpp and
// CutsceneToad.cpp did.
//
// Produced from SMB1's Cutscene.cpp, audited against SMB1's listing first
// (docs/SMB1_AUDIT_LOG.md). Bank $00's three routines match SMB1's bank
// $04 ones instruction for instruction, and DATA_00C54E is SMB1's
// DATA_04DD4E byte for byte.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

// DATA_00C54E: the tile the pair draws, by Peach's own cutscene state.
constexpr uint8_t kPeachCastleTile[7] = {0x88, 0x88, 0x80, 0x82, 0x86, 0x86, 0x86};
// The sprite half of the OAM buffer, which both of these draw into.
constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;

} // namespace

// CODE_00E4FD: one 16x16 column of the pair -- the same X into two
// entries $08 apart, palette 2 with the priority bits, and the ninth X
// bit from the high byte of the screen position.
void Game::DrawCutscenePairColumn(uint16_t position, uint8_t y) {
    const uint16_t screen = static_cast<uint16_t>(position - 0x0008 - scratch0042_);
    scratch01_ = static_cast<uint8_t>(screen & 0xFF); // 16-bit `STA $01`
    scratch02_ = static_cast<uint8_t>(screen >> 8);
    const uint8_t low = static_cast<uint8_t>(screen & 0xFF);
    bus_.Write8(kSpriteOAMBase + y + 0x00, low);
    bus_.Write8(kSpriteOAMBase + y + 0x08, low);
    bus_.Write8(kSpriteOAMBase + y + 0x03, 0x2D);
    bus_.Write8(kSpriteOAMBase + y + 0x0B, 0x2D);
    const uint8_t size = static_cast<uint8_t>(((screen >> 8) != 0 ? 0x01 : 0x00) | 0x02);
    bus_.Write8(kSpriteOAMSizeBase + y + 0x00, size);
    bus_.Write8(kSpriteOAMSizeBase + y + 0x08, size);
}

// CODE_00D57A: before Toad breaks out it is
// just the bag, rustling on a three-frame cycle that picks its next
// state from the RNG.
void Game::DrawToadAndRelatedSprites() {
    if (cutsceneToadPoppedOutFlag_ != 0) {
        DrawToadBreakingOutOfBag(); // CODE_00D626, M4
        return;
    }
    // CODE_00D582: one step every eight frames.
    uint8_t frame = cutsceneRustlingBagFrame_;
    if ((frameCounter_ & 0x07) == 0) {
        frame = static_cast<uint8_t>(cutsceneRustlingBagFrame_ + 1);
        cutsceneRustlingBagFrame_ = frame;
        if (frame >= 0x03) {
            if (((randomBytes_[2] ^ randomBytes_[3]) & 0x01) != 0) {
                cutsceneRustlingBagFrame_ = 0x00; // CODE_00D5AA
                frame = 0x00;
            } else {
                cutsceneRustlingBagFrame_ = 0x03;
                frame = 0x01;
            }
        }
    }

    // CODE_00D5AF: two columns, 8 pixels apart. `STA $00` keeps the
    // frame for the tile pick below.
    scratch00_ = frame;
    const uint16_t position = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) |
                                                   (SlotRead(kRAM_NorSpr_XPosHi, 0x00) << 8));
    DrawCutscenePairColumn(position, 0x00);
    DrawCutscenePairColumn(static_cast<uint16_t>(position + 0x0008), 0x04);

    if (frame == 0x02) {
        // CODE_00D602: the bag on its side.
        bus_.Write8(kSpriteOAMBase + 0x02, 0x86);
        bus_.Write8(kSpriteOAMBase + 0x06, 0x87);
        bus_.Write8(kSpriteOAMBase + 0x0A, 0x96);
        bus_.Write8(kSpriteOAMBase + 0x0E, 0x97);
        bus_.Write8(kSpriteOAMBase + 0x01, 0xB8);
        bus_.Write8(kSpriteOAMBase + 0x05, 0xB8);
        bus_.Write8(kSpriteOAMBase + 0x09, 0xC0);
        bus_.Write8(kSpriteOAMBase + 0x0D, 0xC0);
        return;
    }
    // CODE_00D5DD/CODE_00D5DF: upright, leaning one way or the other.
    const uint8_t tile = (frame == 0x00) ? 0x83 : 0x80;
    bus_.Write8(kSpriteOAMBase + 0x02, tile);
    bus_.Write8(kSpriteOAMBase + 0x06, static_cast<uint8_t>(tile + 1));
    bus_.Write8(kSpriteOAMBase + 0x0A, static_cast<uint8_t>(tile + 1 + 0x1F));
    bus_.Write8(kSpriteOAMBase + 0x0E, static_cast<uint8_t>(tile + 1 + 0x1F + 1));
    bus_.Write8(kSpriteOAMBase + 0x01, 0xB0);
    bus_.Write8(kSpriteOAMBase + 0x05, 0xB0);
    bus_.Write8(kSpriteOAMBase + 0x09, 0xC0);
    bus_.Write8(kSpriteOAMBase + 0x0D, 0xC0);
}

// CODE_00C4BB: world 8's pair -- Peach standing in the last castle,
// two 16x16 entries at $2C/$2D whose tile comes from her own state.
void Game::DrawPeachInFinalCastle() {
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01); // $03AE
    const uint8_t screenY = SlotRead(kTblScreenY, 0x01);   // $03B9
    const uint32_t first = kOAMBuffer + 0x2C * 4;
    const uint32_t second = kOAMBuffer + 0x2D * 4;
    bus_.Write8(first + 0, static_cast<uint8_t>(screenX + 0x07));
    bus_.Write8(second + 0, static_cast<uint8_t>(screenX + 0x07));
    bus_.Write8(first + 1, screenY);
    bus_.Write8(second + 1, static_cast<uint8_t>(screenY + 0x10));

    // State $03 blinks between two tiles on bit 2 of the frame counter.
    uint8_t tile = kPeachCastleTile[cutscenePeachState_ % 7];
    if (cutscenePeachState_ == 0x03 && (frameCounter_ & 0x04) == 0) {
        tile = static_cast<uint8_t>(tile + 2);
    }
    bus_.Write8(first + 2, tile);
    bus_.Write8(second + 2, static_cast<uint8_t>(tile + 0x20));
    bus_.Write8(first + 3, 0x25);
    bus_.Write8(second + 3, 0x25);

    // The ninth X bit. The +7 is a byte add whose carry is
    // thrown away by the SEC that follows, so this is not the same as a
    // 16-bit (position + 7 - $42).
    bool carry = false;
    const uint8_t low = AddWithCarry(SlotRead(kRAM_NorSpr_XPosLo, 0x00), 0x07, carry);
    carry = true;
    SubWithBorrow(low, static_cast<uint8_t>(scratch0042_ & 0xFF), carry);
    const uint8_t size = static_cast<uint8_t>(
        SubWithBorrow(SlotRead(kRAM_NorSpr_XPosHi, 0x00),
                      static_cast<uint8_t>(scratch0042_ >> 8), carry) |
        0x02);
    bus_.Write8(kOAMTileSizeBuffer + 0x2C * 4, size);
    bus_.Write8(kOAMTileSizeBuffer + 0x2D * 4, size);

    // Tile $F6 in the player's own band means the pose that
    // must not be drawn here, so its two entries go off screen.
    const uint32_t playerOAM = ReadRam(static_cast<uint16_t>(kSpriteOAMIndexTable + 0x13));
    if (bus_.Read8(kOAMBuffer + playerOAM + 2) == 0xF6) {
        bus_.Write8(kOAMBuffer + playerOAM + 1, 0xF0);
        bus_.Write8(kOAMBuffer + playerOAM + 5, 0xF0);
    }

    // CODE_00C528: and Toad, if slot 9 holds him, in entries $78-$7B.
    if (SlotRead(kRAM_NorSpr_SpriteID, 0x09) == 0) {
        return;
    }
    for (uint32_t entry = 0x78; entry <= 0x7B; ++entry) {
        bus_.Write8(kOAMBuffer + entry * 4 + 3, 0x1C);
    }
    bus_.Write8(kOAMBuffer + 0x78 * 4 + 2, 0x80);
    bus_.Write8(kOAMBuffer + 0x79 * 4 + 2, 0x81);
    bus_.Write8(kOAMBuffer + 0x7A * 4 + 2, 0x90);
    bus_.Write8(kOAMBuffer + 0x7B * 4 + 2, 0x91);
}

} // namespace Games::SMBLL
