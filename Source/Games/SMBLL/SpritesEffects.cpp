// The two little effect sprite families the level engine drives outside
// the nine normal-sprite slots:
//
//   CODE_0D88D5   the score popup that floats up out of a stomped enemy
//                 ("100", "200", ... , "1UP"), ten slots, one per sprite
//   CODE_0FE0AC   the puff of smoke a kicked shell or a stomp leaves
//                 where it connected
//   CODE_0FE0FB   that puff's three-stage animation
//
// M3 Unit 6. Produced from SMB1's SpritesEffects.cpp, audited against
// SMB1's listing first (docs/SMB1_AUDIT_LOG.md). The aligner classes all
// four routines identical but for the listing's OAM field names, and
// every table matches SMBLL's listing byte for byte, so there are no
// SMBLL deltas here.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

// The score sprite's own tables ($0110-$014E, the same as SMB1's), all
// bus addresses rather than members, indexed by the sprite slot that
// earned the points.
constexpr uint16_t kRAM_ScoreSpr_SpriteID = 0x0110;
constexpr uint16_t kRAM_ScoreSpr_YPosLo = 0x0124;
constexpr uint16_t kRAM_ScoreSpr_DisplayTimer = 0x0138;
constexpr uint16_t kRAM_ScoreSpr_AddToScoreBuffer = 0x0145;
// $0E50,x: a word per slot, the screen X latched when the popup spawned
// (CODE_0DDF94/CODE_0DDFC9, already translated, write it).
constexpr uint16_t kRAM_ScoreSpr_CameraDistance = 0x0E50;

// The contact ("puff of smoke") sprite tables, five slots.
constexpr uint16_t kRAM_ContactSpr_AnimationFrame = 0x0B25;
constexpr uint16_t kRAM_ContactSpr_XPosHi = 0x0B2A;
constexpr uint16_t kRAM_ContactSpr_XPosLo = 0x0B2F;
constexpr uint16_t kRAM_ContactSpr_YPosLo = 0x0B34;
// $0B39/$0B3A/$0B3B: CODE_0FE253's unpacked copy of the slot's position.
constexpr uint16_t kRAM_ContactSpr_ScratchXLo = 0x0B39;
constexpr uint16_t kRAM_ContactSpr_ScratchXHi = 0x0B3A;
constexpr uint16_t kRAM_ContactSpr_ScratchY = 0x0B3B;

// DATA_0D88B1: the two tiles each score value draws, indexed by the score
// sprite's id * 2.
constexpr uint8_t kScoreSpriteTiles[24] = {
    0xFF, 0xFF, 0xF6, 0xFB, 0xF7, 0xFB, 0xF8, 0xFB,
    0xF9, 0xFB, 0xFA, 0xFB, 0xF6, 0x0E, 0xF7, 0x0E,
    0xF8, 0x0E, 0xF9, 0x0E, 0xFA, 0x0E, 0xFD, 0xFE,
};

// DATA_0D88C9: the points each id is worth, packed as
// (digit index << 4) | value, so $41 means "4 into digit 4" = 400.
constexpr uint8_t kScoreSpriteValue[12] = {
    0xFF, 0x41, 0x42, 0x44, 0x45, 0x48, 0x31, 0x32, 0x34, 0x35, 0x38, 0x00,
};

// DATA_0FE268: the OAM byte offset each of the five contact slots
// draws at.
constexpr uint8_t kContactSpriteOAMOffset[5] = {0x00, 0x10, 0x20, 0x40, 0x50};

// DATA_0FE1A7 / DATA_0FE1AB: the four-frame drift the last stage's two
// tile columns are nudged by, left one negative and right one positive.
constexpr uint8_t kContactSpriteLeftNudge[4] = {0xFF, 0xFE, 0xFC, 0xF9};
constexpr uint8_t kContactSpriteRightNudge[4] = {0x01, 0x02, 0x04, 0x07};

} // namespace

// ---------------------------------------------------------------------------
// CODE_0D88D5 (line 1843): the score popup for sprite slot `slot`. It
// runs for $30 frames; five frames in, the points are actually added to
// the score (and id $0B, the 1UP, hands out the life instead).
// ---------------------------------------------------------------------------

void Game::DrawScoreSprite(uint8_t slot) {
    uint8_t id = SlotRead(kRAM_ScoreSpr_SpriteID, slot);
    if (id == 0) {
        return;
    }
    if (id >= 0x0B) {
        // Nothing above the 1UP exists, and the kill chain
        // in $0284 is capped with it -- except for slot $09, the one the
        // block bumps and the shell kicks use.
        id = 0x0B;
        SlotWrite(kRAM_ScoreSpr_SpriteID, slot, 0x0B);
        if (slot != 0x09) {
            unknownRAM0284_ = 0x0B;
        }
    }

    const uint8_t timer = SlotRead(kRAM_ScoreSpr_DisplayTimer, slot);
    if (timer == 0) {
        SlotWrite(kRAM_ScoreSpr_SpriteID, slot, 0x00);
        return;
    }
    SlotWrite(kRAM_ScoreSpr_DisplayTimer, slot, static_cast<uint8_t>(timer - 1));
    if (timer == 0x2B) {
        if (id == 0x0B) {
            GiveExtraLife(); // JSL CODE_048596, SMB1's own routine
            soundCh3_ = kSound0063_1up;
        }
        const uint8_t packed = kScoreSpriteValue[id];
        WriteRam(static_cast<uint16_t>(kRAM_ScoreSpr_AddToScoreBuffer + (packed >> 4)),
                 static_cast<uint8_t>(packed & 0x0F));
        AddScoreAndBufferStripe(); // CODE_0DBB27
    }

    // CODE_0D891B: walk the popup band of OAM (the entry $0B58 points at
    // through $90, two entries at a time) for a pair parked off screen;
    // if every pair is busy, draw over the first one.
    const uint8_t oamBase = bus_.Read8(kSpriteOAMIndexTable + 0x13);
    uint8_t y = oamBase;
    while (bus_.Read8(kOAMBuffer + 1 + y) != 0xF0) {
        y = static_cast<uint8_t>(y + 8);
        if (y == 0x90) {
            y = oamBase;
            break;
        }
    }

    // CODE_0D8936: the popup creeps up a pixel a frame until it reaches
    // the status bar.
    uint8_t popupY = SlotRead(kRAM_ScoreSpr_YPosLo, slot);
    if (popupY >= 0x18) {
        popupY = static_cast<uint8_t>(popupY - 1);
        SlotWrite(kRAM_ScoreSpr_YPosLo, slot, popupY);
    }
    const uint32_t oam = kOAMBuffer + y;
    bus_.Write8(oam + 1, popupY); // CODE_0DEB8A: both tiles of the pair
    bus_.Write8(oam + 5, popupY);

    const uint16_t screenX = static_cast<uint16_t>(
        bus_.Read8(kRAM_ScoreSpr_CameraDistance + slot * 2) |
        (bus_.Read8(kRAM_ScoreSpr_CameraDistance + slot * 2 + 1) << 8));
    WriteRam(0x00E0, slot); // `STX $E0`
    scratchE2_ = screenX;
    const uint16_t screenX2 = static_cast<uint16_t>(screenX + 0x0008);
    WriteRam(0x00DE, static_cast<uint8_t>(screenX2 & 0xFF));
    WriteRam(0x00DF, static_cast<uint8_t>(screenX2 >> 8));

    // $DD is the OAM size byte being assembled: bit 0 is the ninth X
    // bit, bit 1 the 16x16 size. The left tile is always small; the
    // right one is large for the "x00" values (ids 6-$0A) only.
    uint8_t sizeBits = ((screenX >> 8) != 0) ? 0x01 : 0x00;
    bus_.Write8(kOAMTileSizeBuffer + y, sizeBits);

    const uint8_t currentID = SlotRead(kRAM_ScoreSpr_SpriteID, slot);
    sizeBits = (currentID < 0x06 || currentID == 0x0B) ? 0x00 : 0x02;
    if ((screenX2 >> 8) != 0) {
        sizeBits |= 0x01;
    }
    bus_.Write8(kOAMTileSizeBuffer + 4 + y, sizeBits);
    WriteRam(0x00DD, sizeBits); // the size byte is assembled in $DD

    bus_.Write8(oam + 0, static_cast<uint8_t>(screenX & 0xFF));
    bus_.Write8(oam + 4, static_cast<uint8_t>(screenX2 & 0xFF));
    const uint8_t leftTile = kScoreSpriteTiles[currentID * 2];
    const uint8_t rightTile = kScoreSpriteTiles[currentID * 2 + 1];
    bus_.Write8(oam + 2, leftTile);
    bus_.Write8(oam + 6, rightTile);
    bus_.Write8(oam + 3, 0x32);
    // CODE_0D89B7: tile $0E, the shared "00", sits in the next palette.
    bus_.Write8(oam + 7, static_cast<uint8_t>(rightTile == 0x0E ? 0x33 : 0x32));
}

// ---------------------------------------------------------------------------
// CODE_0FE0AC: claim a contact slot for the
// puff of smoke sprite `slot` just made, eight pixels ahead of whichever
// way it was moving.
// ---------------------------------------------------------------------------

void Game::InitializeContactSprite(uint8_t slot) {
    uint8_t entry = 0;
    while (entry < 5 &&
           ReadRam(static_cast<uint16_t>(kRAM_ContactSpr_AnimationFrame + entry)) != 0) {
        ++entry;
    }
    if (entry == 5) {
        entry = 0; // CODE_0FE0AF falls out with Y = 0: reuse the first
    }
    WriteRam(static_cast<uint16_t>(kRAM_ContactSpr_AnimationFrame + entry), 0x01);

    const uint16_t spriteX = static_cast<uint16_t>(SlotRead(kRAM_NorSpr_XPosLo, slot) |
                                                   (SlotRead(kRAM_NorSpr_XPosHi, slot) << 8));
    const bool movingLeft = (SlotRead(kRAM_NorSpr_XSpeed, slot) & 0x80) != 0;
    const uint16_t puffX =
        static_cast<uint16_t>(movingLeft ? spriteX - 0x0008 : spriteX + 0x0008);
    WriteRam(static_cast<uint16_t>(kRAM_ContactSpr_XPosLo + entry),
             static_cast<uint8_t>(puffX & 0xFF));
    WriteRam(static_cast<uint16_t>(kRAM_ContactSpr_XPosHi + entry),
             static_cast<uint8_t>(puffX >> 8));
    // CODE_0FE0F0: $03B9 is entry 1 of the screen-position tables, the
    // one the per-sprite chain has already filled in for this slot.
    WriteRam(static_cast<uint16_t>(kRAM_ContactSpr_YPosLo + entry),
             static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kTblScreenY + 0x01)) + 0x0C));
}

// ---------------------------------------------------------------------------
// CODE_0FE0FB: the five puffs, each running a
// three-stage animation off the low bits of its frame counter.
// ---------------------------------------------------------------------------

void Game::ProcessContactSprites() {
    for (uint8_t entry = 0; entry < 5; ++entry) {
        const uint32_t oam = kOAMBuffer + kContactSpriteOAMOffset[entry];
        const uint32_t size = kOAMTileSizeBuffer + kContactSpriteOAMOffset[entry];
        const uint8_t frame =
            ReadRam(static_cast<uint16_t>(kRAM_ContactSpr_AnimationFrame + entry));
        if (frame == 0) {
            continue;
        }
        scratch00E4_ = static_cast<uint8_t>(frame & 0x0C);
        switch (scratch00E4_) {
        case 0x00: ContactSpriteStage0(entry, oam, size); break; // CODE_0FE134
        case 0x04: ContactSpriteStage1(entry, oam, size); break; // CODE_0FE16F
        case 0x08: ContactSpriteStage2(entry, oam, size); break; // CODE_0FE1AF
        default:
            // CODE_0FE128: frame $0C, the animation is over.
            WriteRam(static_cast<uint16_t>(kRAM_ContactSpr_AnimationFrame + entry), 0x00);
            break;
        }
    }
}

// CODE_0FE253: unpack the slot's position into $0B39-$0B3B.
void Game::LoadContactSpritePosition(uint8_t entry) {
    WriteRam(kRAM_ContactSpr_ScratchY,
             ReadRam(static_cast<uint16_t>(kRAM_ContactSpr_YPosLo + entry)));
    WriteRam(kRAM_ContactSpr_ScratchXLo,
             ReadRam(static_cast<uint16_t>(kRAM_ContactSpr_XPosLo + entry)));
    WriteRam(kRAM_ContactSpr_ScratchXHi,
             ReadRam(static_cast<uint16_t>(kRAM_ContactSpr_XPosHi + entry)));
}

void Game::AdvanceContactSpriteFrame(uint8_t entry) {
    const uint16_t address = static_cast<uint16_t>(kRAM_ContactSpr_AnimationFrame + entry);
    WriteRam(address, static_cast<uint8_t>(ReadRam(address) + 1));
}

// CODE_0FE134 (frames 1-3): the single small tile the puff starts as.
// The +4 is folded back into $0B39, which is scratch, so it does not
// move the slot itself.
void Game::ContactSpriteStage0(uint8_t entry, uint32_t oam, uint32_t size) {
    LoadContactSpritePosition(entry);
    bus_.Write8(oam + 1, static_cast<uint8_t>(ReadRam(kRAM_ContactSpr_ScratchY) + 0x04));
    bus_.Write8(oam + 2, 0x26);
    bus_.Write8(oam + 3, 0x25);
    const uint16_t x = static_cast<uint16_t>(
        (ReadRam(kRAM_ContactSpr_ScratchXLo) | (ReadRam(kRAM_ContactSpr_ScratchXHi) << 8)) +
        0x0004 - scratch0042_);
    WriteRam(kRAM_ContactSpr_ScratchXLo, static_cast<uint8_t>(x & 0xFF));
    WriteRam(kRAM_ContactSpr_ScratchXHi, static_cast<uint8_t>(x >> 8));
    bus_.Write8(oam + 0, static_cast<uint8_t>(x & 0xFF));
    bus_.Write8(size, static_cast<uint8_t>((x >> 8) != 0 ? 0x01 : 0x00));
    AdvanceContactSpriteFrame(entry);
}

// CODE_0FE16F (frames 4-7): one 16x16 tile.
void Game::ContactSpriteStage1(uint8_t entry, uint32_t oam, uint32_t size) {
    LoadContactSpritePosition(entry);
    bus_.Write8(oam + 1, ReadRam(kRAM_ContactSpr_ScratchY));
    bus_.Write8(oam + 2, 0x60);
    bus_.Write8(oam + 3, 0x25);
    const uint16_t x = static_cast<uint16_t>(
        (ReadRam(kRAM_ContactSpr_ScratchXLo) | (ReadRam(kRAM_ContactSpr_ScratchXHi) << 8)) -
        scratch0042_);
    WriteRam(kRAM_ContactSpr_ScratchXLo, static_cast<uint8_t>(x & 0xFF));
    WriteRam(kRAM_ContactSpr_ScratchXHi, static_cast<uint8_t>(x >> 8));
    bus_.Write8(oam + 0, static_cast<uint8_t>(x & 0xFF));
    bus_.Write8(size, static_cast<uint8_t>((x >> 8) != 0 ? 0x03 : 0x02));
    AdvanceContactSpriteFrame(entry);
}

// CODE_0FE1AF (frames 8-$0B): the puff blows apart into four tiles that
// drift away from each other over its last four frames.
void Game::ContactSpriteStage2(uint8_t entry, uint32_t oam, uint32_t size) {
    scratchF1_ = entry;
    LoadContactSpritePosition(entry);
    const uint8_t step = static_cast<uint8_t>(
        ReadRam(static_cast<uint16_t>(kRAM_ContactSpr_AnimationFrame + entry)) & 0x03);

    const uint8_t puffY = ReadRam(kRAM_ContactSpr_ScratchY);
    const uint8_t topY = static_cast<uint8_t>(puffY + kContactSpriteLeftNudge[step]);
    const uint8_t bottomY = static_cast<uint8_t>(puffY + kContactSpriteRightNudge[step] + 0x08);
    bus_.Write8(oam + 1, topY);
    bus_.Write8(oam + 5, topY);
    bus_.Write8(oam + 9, bottomY);
    bus_.Write8(oam + 13, bottomY);
    for (uint32_t n = 0; n < 4; ++n) {
        bus_.Write8(oam + n * 4 + 2, 0x39);
        bus_.Write8(oam + n * 4 + 3, 0x25);
    }

    const uint16_t puffX = static_cast<uint16_t>(ReadRam(kRAM_ContactSpr_ScratchXLo) |
                                                 (ReadRam(kRAM_ContactSpr_ScratchXHi) << 8));

    // The left column: the screen X plus the negative nudge, which is
    // sign extended by hand through $EF/$F0.
    scratchEF_ = static_cast<uint16_t>(0xFF00 | kContactSpriteLeftNudge[step]);
    scratchED_ = static_cast<uint16_t>(puffX - scratch0042_ + scratchEF_);
    bus_.Write8(oam + 0, static_cast<uint8_t>(scratchED_ & 0xFF));
    bus_.Write8(oam + 8, static_cast<uint8_t>(scratchED_ & 0xFF));
    uint8_t sizeBits = static_cast<uint8_t>((scratchED_ >> 8) != 0 ? 0x01 : 0x00);
    bus_.Write8(size + 0, sizeBits);
    bus_.Write8(size + 8, sizeBits);

    // The right column, eight pixels over and nudged the other way.
    scratchEF_ = kContactSpriteRightNudge[step];
    scratchED_ = static_cast<uint16_t>(puffX + 0x0008 - scratch0042_ + scratchEF_);
    bus_.Write8(oam + 4, static_cast<uint8_t>(scratchED_ & 0xFF));
    bus_.Write8(oam + 12, static_cast<uint8_t>(scratchED_ & 0xFF));
    sizeBits = static_cast<uint8_t>((scratchED_ >> 8) != 0 ? 0x01 : 0x00);
    bus_.Write8(size + 4, sizeBits);
    bus_.Write8(size + 12, sizeBits);

    AdvanceContactSpriteFrame(entry);
}

} // namespace Games::SMBLL
