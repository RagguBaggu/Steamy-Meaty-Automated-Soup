// The end of a level: CODE_03B8F5 (the flag sliding down the pole and
// the score it awards), SMB1_DrawFlagSpriteTile ($05EAF1), CODE_05CBE5
// (the walk from the pole into the castle, and the palette fade that
// goes with it) and CODE_048596 (an extra life).
//
// Hand-translated from SMB1/Routine_Macros_SMB1.asm, USA arms only.

#include "Games/SMB1/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"

namespace Games::SMB1 {
namespace {

// The flagpole lives in normal-sprite slot 5 in this build (CODE_03B8F5
// picks slot 9 only on the European/standalone arms).
constexpr uint8_t kFlagpoleSlot = 0x05;

// DATA_03B8EB / DATA_03B8F0 ($03B8EB/$03B8F0), verified byte-exact
// against rom/: the digit each of the five flagpole heights awards, and
// which digit of the six-byte add-to-score buffer it goes in. Together
// they spell 100, 200, 400, 800 and 5000.
constexpr uint8_t kGoalFlagScoreDigit[5] = {0x05, 0x02, 0x08, 0x04, 0x01};
constexpr uint8_t kGoalFlagScoreColumn[5] = {0x03, 0x03, 0x04, 0x04, 0x04};

// DATA_05EAEE, verified by signature at $05EA9D (bank $05's -$51 shift,
// the same one SMB1_StarPowerPlayerPalettes sits in): the flag's three
// animation tiles.
constexpr uint8_t kFlagTiles[3] = {0x20, 0x22, 0x24};

// DATA_05EAE4, verified by signature at $05EA93: the two tiles of the
// score that floats up the pole, by score index * 2.
constexpr uint8_t kGoalFlagScoreTiles[10] = {
    0xF9, 0x0E, 0xF7, 0x0E, 0xFA, 0xFB, 0xF8, 0xFB, 0xF6, 0xFB,
};

// SMB1_DrawFlagSpriteTile writes at a fixed OAM offset rather than
// through the sprite index table.
constexpr uint32_t kFlagOAMOffset = 0xF0;

// CODE_05CBE5's two hold counters, both $20 on this build.
constexpr uint8_t kLevelEndWalkHold = 0x20;
// The pause once the player reaches the castle door.
constexpr uint8_t kCastleDoorPause = 0x34;

} // namespace

// ---------------------------------------------------------------------------
// CODE_03B8F5 (line 7978): the flag slides down the pole while the
// player does, and when either reaches the bottom the level ends.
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
            // CODE_03B916: the flag drops one pixel a frame, and the
            // score sprite rises at the same rate. The CMP that got us
            // here left the carry clear, so `ADC #$FF` is a plain -1 on
            // the fractional byte with the borrow carried upwards.
            bool carry = false;
            const uint16_t subYPos = static_cast<uint16_t>(kTblSubYPos + tableSlot);
            WriteRam(subYPos, AddWithCarry(ReadRam(subYPos), 0xFF, carry));
            SlotWrite(kTblYPosLo, tableSlot,
                      AddWithCarry(SlotRead(kTblYPosLo, tableSlot), 0x01, carry));
            carry = true;
            goalFlagScoreSubYPos_ = SubWithBorrow(goalFlagScoreSubYPos_, 0xFF, carry);
            goalFlagScoreYPosLo_ = SubWithBorrow(goalFlagScoreYPosLo_, 0x01, carry);
        }
    }
    if (finished) {
        // CODE_03B93F: award the score for however high the pole was
        // grabbed, and hand the player over to the level-end walk.
        const uint8_t index = static_cast<uint8_t>(goalFlagScoreAmountIndex_ % 5);
        addToScoreBuffer_[kGoalFlagScoreColumn[index] % 6] = kGoalFlagScoreDigit[index];
        AddScoreAndBufferStripe();
        playerCurrentState_ = 0x05;
        musicCh1_ = kLevelMusic_PassedLevel;
        // Facing left means the player swung round the pole, so the walk
        // starts a little further along.
        unknownRAM02FD_ = (playerFacingDirection_ & 0x02) != 0 ? 0x60 : 0x6E;
        WriteRam(0x03CC, playerXPosLo_);
        WriteRam(0x03CD, playerXPosHi_);
        WriteRam(0x03FB, kLevelEndWalkHold);
        WriteRam(0x03FA, kLevelEndWalkHold);
    }
    // CODE_03B982
    ComputeOffscreenFlags(tableSlot, 0x01);  // CODE_03FDCB
    ComputeScreenPosition(tableSlot, 0x01);  // CODE_03FD39
    DrawFlagSpriteTile(kFlagpoleSlot);
}

// ---------------------------------------------------------------------------
// SMB1_DrawFlagSpriteTile ($05EAF1): the flag itself, plus the two-tile
// score that floats up the pole once it has been grabbed.
// ---------------------------------------------------------------------------

void Game::DrawFlagSpriteTile(uint8_t slot) {
    const uint32_t y = kFlagOAMOffset;
    const uint8_t tableSlot = static_cast<uint8_t>(slot + 1);
    // $E4/$E6/$E8 hold three 16-bit screen X positions, eight pixels
    // apart, for the flag and the two score digits. Their high bytes
    // ($E5/$E7/$E9) become the OAM high table's X bit 8.
    const uint16_t spriteX = static_cast<uint16_t>(SlotRead(kTblXPosLo, tableSlot) |
                                                   (SlotRead(kTblXPosHi, tableSlot) << 8));
    const uint16_t flagX = static_cast<uint16_t>(spriteX + 0x0010 - scratch0042_);
    const uint16_t scoreLeftX = static_cast<uint16_t>(flagX + 0x0004);
    const uint16_t scoreRightX = static_cast<uint16_t>(scoreLeftX + 0x0008);
    scratch00E4_ = static_cast<uint8_t>(flagX & 0xFF);
    scratch00E5_ = static_cast<uint8_t>(flagX >> 8);
    WriteRam(0x00E6, static_cast<uint8_t>(scoreLeftX & 0xFF));
    WriteRam(0x00E7, static_cast<uint8_t>(scoreLeftX >> 8));
    WriteRam(0x00E8, static_cast<uint8_t>(scoreRightX & 0xFF));
    WriteRam(0x00E9, static_cast<uint8_t>(scoreRightX >> 8));

    bus_.Write8(kOAMBuffer + y, static_cast<uint8_t>(flagX & 0xFF));
    bus_.Write8(kOAMBuffer + y + 1, SlotRead(kTblYPosLo, tableSlot));
    bus_.Write8(kOAMBuffer + y + 3, 0x2B);
    // Four frames of flag animation, but the third repeats the second.
    uint8_t frame = static_cast<uint8_t>((frameCounter_ & 0x18) >> 3);
    if (frame == 0x03) {
        frame = 0x01;
    }
    bus_.Write8(kOAMBuffer + y + 2, kFlagTiles[frame % 3]);

    // X is the flagpole's slot unless the score is showing, in which
    // case it becomes the score index * 2 -- which is also what the two
    // `CPX #$04` tests below read.
    uint8_t scoreIndex = slot;
    if (unknownRAM070F_ != 0) {
        scoreIndex = static_cast<uint8_t>(goalFlagScoreAmountIndex_ * 2);
        bus_.Write8(kOAMBuffer + 0x01 * 4 + y, static_cast<uint8_t>(scoreLeftX & 0xFF));
        bus_.Write8(kOAMBuffer + 0x02 * 4 + y, static_cast<uint8_t>(scoreRightX & 0xFF));
        bus_.Write8(kOAMBuffer + 0x01 * 4 + y + 1, goalFlagScoreYPosLo_);
        bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 1, goalFlagScoreYPosLo_);
        bus_.Write8(kOAMBuffer + 0x01 * 4 + y + 2, kGoalFlagScoreTiles[scoreIndex % 10]);
        bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 2,
                    kGoalFlagScoreTiles[(scoreIndex + 1) % 10]);
        bus_.Write8(kOAMBuffer + 0x01 * 4 + y + 3, 0x22);
        bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 3, 0x22);
        if (scoreIndex < 0x04) {
            bus_.Write8(kOAMBuffer + 0x02 * 4 + y + 3, 0x23);
        }
    }
    // CODE_05EB7A: the high table. Bit 1 is the tile size, bit 0 is X's
    // ninth bit. Only the flag is a large tile, and only the third score
    // tile joins it when the score is one of the two-digit ones.
    bus_.Write8(kOAMTileSizeBuffer + 0x00 * 4 + y,
                static_cast<uint8_t>(0x02 | ((flagX & 0xFF00) != 0 ? 0x01 : 0x00)));
    bus_.Write8(kOAMTileSizeBuffer + 0x01 * 4 + y,
                static_cast<uint8_t>((scoreLeftX & 0xFF00) != 0 ? 0x01 : 0x00));
    const uint8_t thirdSize = static_cast<uint8_t>(scoreIndex < 0x04 ? 0x02 : 0x00);
    WriteRam(0x00DD, thirdSize); // the high-table bits go through $DD
    bus_.Write8(kOAMTileSizeBuffer + 0x02 * 4 + y,
                static_cast<uint8_t>(thirdSize | ((scoreRightX & 0xFF00) != 0 ? 0x01 : 0x00)));
}

// ---------------------------------------------------------------------------
// CODE_05CBE5 (line 31572): one frame of the walk into the castle.
// Returns true while the player should keep walking right, which is the
// A != 0 that CODE_03B32B's `BEQ` falls through on.
// ---------------------------------------------------------------------------

bool Game::LevelEndWalkStep() {
    if (ReadRam(0x03FA) != 0) {
        // Still walking: stop once the player is $02FD pixels past
        // wherever the pole was grabbed.
        const uint16_t playerX = static_cast<uint16_t>(playerXPosLo_ | (playerXPosHi_ << 8));
        scratch00E4_ = playerXPosLo_; // the player's X goes through $E4/$E5
        scratch00E5_ = playerXPosHi_;
        unknownRAM02FE_ = 0x00;
        const uint16_t target = static_cast<uint16_t>(unknownRAM02FD_ |
                                                      (unknownRAM02FE_ << 8));
        const uint16_t doorX = static_cast<uint16_t>(
            target + (ReadRam(0x03CC) | (ReadRam(0x03CD) << 8)));
        if (doorX >= playerX) {
            return true;
        }
        // CODE_05CC09: reached the door.
        WriteRam(0x03FA, 0x00);
        unknownRAM02F7_ = kCastleDoorPause;
        WriteRam(0x03CF, kCastleDoorPause);
    }
    // CODE_05CC16
    const uint8_t pause = ReadRam(0x03CF);
    if (pause != 0) {
        // Standing in the doorway: the player's pose is forced, and the
        // sprite is nudged down once the pause is half over.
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
    // CODE_05CC46: inside. Hold the camera, darken the sprite palette a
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

// CODE_05CC6C: take one step of brightness off each of the 16 colours
// of the player's palette row, so the player fades into the castle.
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
        scratch00E4_ = static_cast<uint8_t>(colour & 0xFF); // through $E4/$E5
        scratch00E5_ = static_cast<uint8_t>(colour >> 8);
    }
    ++updateEntirePaletteFlag_;
}

// ---------------------------------------------------------------------------
// CODE_048596 (line 19490): one more life, capped at $7F.
// ---------------------------------------------------------------------------

void Game::GiveExtraLife() {
    if (GuestReportsExtraLife()) return; // not in the cartridge: a guest's 1UP is the host's (Games/Guest)
    ++playerCurrentLifeCount_;
    if (playerCurrentLifeCount_ >= 0x80) {
        playerCurrentLifeCount_ = 0x7F;
    }
}

} // namespace Games::SMB1
