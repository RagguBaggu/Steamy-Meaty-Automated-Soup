// The end of a level: CODE_0DB6A1 (the flag sliding down the pole and the
// score it awards), CODE_0FFC91 (the flag and the score that floats up the
// pole), CODE_0FD2CD (the walk from the pole into the castle) and
// CODE_0FD354 (the palette fade that goes with it).
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.
//
// From SMB1's LevelEnd.cpp, after auditing it against SMB1's listing (it
// matched, bar the scratch bytes). SMBLL's deltas:
//   - score index 5 -- the flagpole 1-up that CODE_0DE47C sets when both
//     coin digits equal the timer's last digit -- is paid as an extra life
//     and the 1-up sound (CODE_0DB6EA) instead of points;
//   - the flag's screen X has no `+$10`, the draw gives up early when the
//     score's right tile is far off the left edge, and DATA_0FFC82 has a
//     sixth pair of score tiles ($FD $FE, "1UP") for index 5.
// The walk into the castle and the palette fade are identical to SMB1's.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

// CODE_0DB6A1's `LDX #$05`: the flagpole lives in normal-sprite slot 5 in
// this build (slot 9 on the European and standalone arms).
constexpr uint8_t kFlagpoleSlot = 0x05;

// DATA_0DB697 / DATA_0DB69C, byte-identical to SMB1's: the digit each of
// the five flagpole heights awards, and which digit of the add-to-score
// buffer it goes in -- 100, 200, 400, 800 and 5000.
constexpr uint8_t kGoalFlagScoreDigit[5] = {0x05, 0x02, 0x08, 0x04, 0x01};
constexpr uint8_t kGoalFlagScoreColumn[5] = {0x03, 0x03, 0x04, 0x04, 0x04};
constexpr uint8_t kGoalFlagScoreIndex1up = 0x05;

// DATA_0FFC8E (at $0FFC3D, bank $0F's -$51 region): the flag's three
// animation tiles.
constexpr uint8_t kFlagTiles[3] = {0x20, 0x22, 0x24};

// DATA_0FFC82 (at $0FFC31): the two tiles of the score that floats up the
// pole, by score index * 2. SMB1 has five pairs; the sixth is "1UP".
constexpr uint8_t kGoalFlagScoreTiles[12] = {
    0xF9, 0x0E, 0xF7, 0x0E, 0xFA, 0xFB, 0xF8, 0xFB, 0xF6, 0xFB, 0xFD, 0xFE,
};

// CODE_0FFC91 writes at a fixed OAM offset rather than through the sprite
// index table.
constexpr uint32_t kFlagOAMOffset = 0xF0;

// CODE_0DB709's two hold counters, $20 on this build ($18 in the E builds).
constexpr uint8_t kLevelEndWalkHold = 0x20;
// The pause once the player reaches the castle door.
constexpr uint8_t kCastleDoorPause = 0x34;

} // namespace

// ---------------------------------------------------------------------------
// CODE_0DB6A1 (line 11764): the flag slides down the pole while the player
// does, and when either reaches the bottom the level ends.
// ---------------------------------------------------------------------------

void Game::ProcessFlagpole() {
    unknownRAM009E_ = kFlagpoleSlot;
    if (ReadRam(static_cast<uint16_t>(kRAM_NorSpr_SpriteID + kFlagpoleSlot)) !=
        kSpriteID_Flagpole) {
        return;
    }
    const uint8_t tableSlot = kFlagpoleSlot + 1;
    bool finished = false;
    if (playerCurrentState_ == 0x04 && playerCurrentPhysicsType_ == 0x03) {
        if (SlotRead(kTblYPosLo, tableSlot) >= 0xAA || playerYPosLo_ >= 0xA2) {
            finished = true;
        } else {
            // The flag drops one pixel a frame, and the score sprite rises
            // at the same rate. The CMP that got us here left the carry
            // clear, so `ADC #$FF` is a plain -1 on the fractional byte
            // with the borrow carried upwards.
            bool carry = false;
            const uint16_t subYPos = static_cast<uint16_t>(kTblSubYPos + tableSlot);
            WriteRam(subYPos, AddWithCarry(ReadRam(subYPos), 0xFF, carry));
            SlotWrite(kTblYPosLo, tableSlot,
                      AddWithCarry(SlotRead(kTblYPosLo, tableSlot), 0x01, carry));
            carry = true;
            WriteRam(0x010E, SubWithBorrow(ReadRam(0x010E), 0xFF, carry));
            goalFlagScoreYPosLo_ = SubWithBorrow(goalFlagScoreYPosLo_, 0x01, carry);
        }
    }
    if (finished) {
        // CODE_0DB6EA: award whatever the height (or the 1-up) was worth,
        // and hand the player over to the level-end walk.
        const uint8_t index = ReadRam(0x010F);
        if (index == kGoalFlagScoreIndex1up) {
            GiveExtraLife(); // JSL CODE_048596
            soundCh3_ = kSound0063_1up;
        } else {
            // `LDA DATA_0DB697,y / LDX DATA_0DB69C,y`: only indexes 0-4
            // reach here.
            addToScoreBuffer_[kGoalFlagScoreColumn[index % 5] % 6] = kGoalFlagScoreDigit[index % 5];
            AddScoreAndBufferStripe(); // CODE_0DBB27
        }
        // CODE_0DB709
        playerCurrentState_ = 0x05;
        musicCh1_ = kLevelMusic_PassedLevel;
        // Facing left means the player swung round the pole, so the walk
        // starts a little further along.
        WriteRam(0x02FD, (playerFacingDirection_ & 0x02) != 0 ? 0x60 : 0x6E);
        WriteRam(0x03CC, playerXPosLo_);
        WriteRam(0x03CD, playerXPosHi_);
        WriteRam(0x03FB, kLevelEndWalkHold);
        WriteRam(0x03FA, kLevelEndWalkHold);
    }
    // CODE_0DB735
    ComputeOffscreenFlags(tableSlot, 0x01);  // CODE_0DFDE1
    ComputeScreenPosition(tableSlot, 0x01);  // CODE_0DFD4F
    DrawFlagSpriteTile(kFlagpoleSlot);       // JSL CODE_0FFC91
}

// ---------------------------------------------------------------------------
// CODE_0FFC91: the flag itself, plus the two-tile score that floats up the
// pole once it has been grabbed.
// ---------------------------------------------------------------------------

void Game::DrawFlagSpriteTile(uint8_t slot) {
    const uint32_t y = kFlagOAMOffset;
    const uint8_t tableSlot = static_cast<uint8_t>(slot + 1);
    // $E4/$E6/$E8 hold three 16-bit screen X positions for the flag and the
    // two score tiles; their high bytes ($E5/$E7/$E9) become the OAM high
    // table's X bit 8. SMBLL has no `+$10` on the first.
    const uint16_t spriteX = static_cast<uint16_t>(SlotRead(kTblXPosLo, tableSlot) |
                                                   (SlotRead(kTblXPosHi, tableSlot) << 8));
    const uint16_t flagX = static_cast<uint16_t>(spriteX - scratch0042_);
    const uint16_t scoreLeftX = static_cast<uint16_t>(flagX + 0x0004);
    const uint16_t scoreRightX = static_cast<uint16_t>(scoreLeftX + 0x0008);
    scratch00E4_ = static_cast<uint8_t>(flagX & 0xFF);
    scratch00E5_ = static_cast<uint8_t>(flagX >> 8);
    WriteRam(0x00E6, static_cast<uint8_t>(scoreLeftX & 0xFF));
    WriteRam(0x00E7, static_cast<uint8_t>(scoreLeftX >> 8));
    WriteRam(0x00E8, static_cast<uint8_t>(scoreRightX & 0xFF));
    WriteRam(0x00E9, static_cast<uint8_t>(scoreRightX >> 8));
    // `BPL / CMP #$FF80 / BCS`: well past the left edge, draw nothing.
    if ((scoreRightX & 0x8000) != 0 && scoreRightX < 0xFF80) {
        return;
    }

    bus_.Write8(kOAMBuffer + y, static_cast<uint8_t>(flagX & 0xFF));
    bus_.Write8(kOAMBuffer + y + 1, SlotRead(kTblYPosLo, tableSlot));
    bus_.Write8(kOAMBuffer + y + 3, 0x2B);
    // Four frames of flag animation, but the fourth repeats the second.
    uint8_t frame = static_cast<uint8_t>((frameCounter_ & 0x18) >> 3);
    if (frame == 0x03) {
        frame = 0x01;
    }
    bus_.Write8(kOAMBuffer + y + 2, kFlagTiles[frame % 3]);

    // X is the flagpole's slot unless the score is showing, in which case
    // it becomes the score index * 2 -- which is also what the two
    // `CPX #$04` tests below read.
    uint8_t scoreIndex = slot;
    if (ReadRam(0x070F) != 0) {
        scoreIndex = static_cast<uint8_t>(ReadRam(0x010F) * 2);
        bus_.Write8(kOAMBuffer + 0x01 * 4 + y, static_cast<uint8_t>(scoreLeftX & 0xFF));
        bus_.Write8(kOAMBuffer + 0x02 * 4 + y, static_cast<uint8_t>(scoreRightX & 0xFF));
        bus_.Write8(kOAMBuffer + 0x01 * 4 + y + 1, goalFlagScoreYPosLo_);
        bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 1, goalFlagScoreYPosLo_);
        bus_.Write8(kOAMBuffer + 0x01 * 4 + y + 2, kGoalFlagScoreTiles[scoreIndex % 12]);
        bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 2, kGoalFlagScoreTiles[(scoreIndex + 1) % 12]);
        bus_.Write8(kOAMBuffer + 0x01 * 4 + y + 3, 0x22);
        bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 3, 0x22);
        if (scoreIndex < 0x04) {
            bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 3, 0x23);
        }
    }
    // CODE_0FFD21: the high table, built through $DD. Bit 1 is the tile
    // size, bit 0 is X's ninth bit. Only the flag is a large tile, and the
    // third score tile joins it when the score is one of the two-digit ones.
    bus_.Write8(kOAMTileSizeBuffer + 0x00 * 4 + y,
                static_cast<uint8_t>(0x02 | ((flagX & 0xFF00) != 0 ? 0x01 : 0x00)));
    bus_.Write8(kOAMTileSizeBuffer + 0x01 * 4 + y,
                static_cast<uint8_t>((scoreLeftX & 0xFF00) != 0 ? 0x01 : 0x00));
    const uint8_t thirdSize = static_cast<uint8_t>(scoreIndex < 0x04 ? 0x02 : 0x00);
    WriteRam(0x00DD, thirdSize);
    bus_.Write8(kOAMTileSizeBuffer + 0x02 * 4 + y,
                static_cast<uint8_t>(thirdSize | ((scoreRightX & 0xFF00) != 0 ? 0x01 : 0x00)));
}

// ---------------------------------------------------------------------------
// CODE_0FD2CD: one frame of the walk into the castle. Returns true while
// the player should keep walking right, which is the A != 0 that
// CODE_0DB07D's `BEQ` falls through on.
// ---------------------------------------------------------------------------

bool Game::LevelEndWalkStep() {
    if (ReadRam(0x03FA) != 0) {
        // Still walking: stop once the player is $02FD pixels past wherever
        // the pole was grabbed. The player's X goes through $E4/$E5.
        const uint16_t playerX = static_cast<uint16_t>(playerXPosLo_ | (playerXPosHi_ << 8));
        scratch00E4_ = playerXPosLo_;
        scratch00E5_ = playerXPosHi_;
        WriteRam(0x02FE, 0x00);
        const uint16_t target = static_cast<uint16_t>(ReadRam(0x02FD) | (ReadRam(0x02FE) << 8));
        const uint16_t doorX = static_cast<uint16_t>(
            target + (ReadRam(0x03CC) | (ReadRam(0x03CD) << 8)));
        if (doorX >= playerX) {
            return true;
        }
        // CODE_0FD2F1: reached the door.
        WriteRam(0x03FA, 0x00);
        unknownRAM02F7_ = kCastleDoorPause;
        WriteRam(0x03CF, kCastleDoorPause);
    }
    // CODE_0FD2FE
    const uint8_t pause = ReadRam(0x03CF);
    if (pause != 0) {
        // Standing in the doorway: the player's pose is forced (the peace
        // sign), one frame earlier for a small player.
        uint8_t pose = pause >= 0x28 ? 0xF8 : 0xF0;
        if (playerCurrentSize_ != 0) {
            pose = static_cast<uint8_t>(pose - 0x10);
        }
        WriteRam(0x03CE, pose);
        WriteRam(0x03CF, static_cast<uint8_t>(pause - 1));
        playerXSpeed_ = 0x00;
        playerSubXSpeed_ = 0x00;
        return false;
    }
    // CODE_0FD32E: inside. Hold the camera, darken the sprite palette a
    // step a frame, and only then let the level advance.
    disableScrollingFlag_ = 0x01;
    disableAutoPaletteUpdate_ = 0x01;
    DarkenSpritePaletteStep();
    WriteRam(0x03CE, 0x00);
    const uint8_t hold = ReadRam(0x03FB);
    if (hold != 0) {
        WriteRam(0x03FB, static_cast<uint8_t>(hold - 1));
        return true;
    }
    if (unknownRAM0746_ < 0x01) {
        ++unknownRAM0746_;
    }
    return false;
}

// CODE_0FD354: take one step of brightness off each of the 16 colours of
// the player's palette row, so the player fades into the castle. Each
// colour passes through $E4/$E5, which keep the last one.
void Game::DarkenSpritePaletteStep() {
    for (uint32_t x = 0; x < 0x20; x += 2) {
        const uint32_t address = kPaletteMirror + 0xF0 * 2 + x;
        uint16_t colour = static_cast<uint16_t>(bus_.Read8(address) |
                                                (bus_.Read8(address + 1) << 8));
        if ((colour & 0x7C00) != 0) {
            colour = static_cast<uint16_t>(colour - 0x0400);
        }
        if ((colour & 0x03E0) != 0) {
            colour = static_cast<uint16_t>(colour - 0x0020);
        }
        if ((colour & 0x001F) != 0) {
            colour = static_cast<uint16_t>(colour - 1);
        }
        bus_.Write8(address, static_cast<uint8_t>(colour & 0xFF));
        bus_.Write8(address + 1, static_cast<uint8_t>(colour >> 8));
        scratch00E4_ = static_cast<uint8_t>(colour & 0xFF);
        scratch00E5_ = static_cast<uint8_t>(colour >> 8);
    }
    ++updateEntirePaletteFlag_;
}

} // namespace Games::SMBLL
