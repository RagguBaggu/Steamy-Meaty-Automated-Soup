#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

// The status bar: its per-frame refresh (CODE_29EAA5 -- the P-meter, the
// coins, the lives, the score and the timer, buffered at $1F40-$1F54 and
// then written into one stripe), the three end-of-level cards
// (CODE_20F58D) and the player letter and world number. The map load (M2)
// is the first caller; the level (M3) calls the same routines every frame.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json (Game.h, point 3). CODE_20F58D sits one
// byte below its name; bank $29's routines are at theirs.

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_21CF0D = 0x21CF0D;  // a card's four tiles, per card
constexpr uint32_t kDATA_21CF15 = 0x21CF15;
constexpr uint32_t kDATA_21CF1D = 0x21CF1D;
constexpr uint32_t kDATA_21CF25 = 0x21CF25;
constexpr uint32_t kDATA_21CF2D = 0x21CF2D;  // the card slot's VRAM address, top row
constexpr uint32_t kDATA_21CF30 = 0x21CF30;  // and bottom row
constexpr uint32_t kDATA_21F000 = 0x21F000;  // the score's powers of ten, high bytes
constexpr uint32_t kDATA_21F006 = 0x21F006;  // middle bytes
constexpr uint32_t kDATA_21F00C = 0x21F00C;  // low bytes
constexpr uint32_t kDATA_21F012 = 0x21F012;  // 999999, the cap
constexpr uint32_t kDATA_21F02A = 0x21F02A;  // the status bar stripe's template, $3F bytes
constexpr uint32_t kStatusBarPlayerLetterTiles = 0x21EFEB;  // SMB3_StatusBarPlayerLetterTiles

constexpr uint8_t kPlayerDataStride = IndividualPlayerData::ReserveSlots(1) - IndividualPlayerData::ReserveSlots(0);
constexpr uint8_t kCoinCountOffset = IndividualPlayerData::CoinCount(0) - IndividualPlayerData::ReserveSlots(0);

// `CMP #imm / BMI`: the sign of the 8-bit difference.
bool Negative(uint8_t a, uint8_t b) {
    return (static_cast<uint8_t>(a - b) & 0x80) != 0;
}

} // namespace

// --- the cards: CODE_20F58D ($20F58C; line 10347) -----------------------------------

void Game::StatusBarCards_CODE_20F58D() {
    W8(Ram::Global_ScratchRAM00, R8(Ram::Level_Player_CurrentCharacter) != 0 ? kPlayerDataStride : 0x00);
    W8(Ram::Global_ScratchRAM01, 0x02);
    do {
        StatusBarCard_CODE_20F5A7(R8(Ram::Global_ScratchRAM00));
        W8(Ram::Global_ScratchRAM00, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM00) + 1));
        W8(Ram::Global_ScratchRAM01, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM01) - 1));
    } while (!(R8(Ram::Global_ScratchRAM01) & 0x80));
}

void Game::StatusBarCard_CODE_20F5A7(uint8_t y) {
    // CODE_20F5A7 ($20F5A6): one card slot, two 2-tile rows.
    W8(Ram::Global_ScratchRAM02, y);
    uint8_t x = static_cast<uint8_t>(R8(IndividualPlayerData::CardSlots(0) + y) << 1);
    y = R8(Ram::Global_StripeImageUploadIndexLo);
    W16(StripeImageUploadTable::LowByte(2) + y, R16(kDATA_21CF0D + x));
    W16(StripeImageUploadTable::LowByte(3) + y, R16(kDATA_21CF15 + x));
    W16(StripeImageUploadTable::LowByte(6) + y, R16(kDATA_21CF1D + x));
    W16(StripeImageUploadTable::LowByte(7) + y, R16(kDATA_21CF25 + x));
    x = R8(Ram::Level_Player_CurrentCharacter) != 0 ? 0x23 : 0x00;
    const uint8_t a = R8(Ram::Global_ScratchRAM02);
    W8(Ram::Global_ScratchRAM02, x);
    x = static_cast<uint8_t>(a - x); // the slot, 0-2
    W8(StripeImageUploadTable::HighByte(0) + y, R8(kDATA_21CF2D + x));
    W8(StripeImageUploadTable::HighByte(4) + y, R8(kDATA_21CF30 + x));
    W8(StripeImageUploadTable::LowByte(0) + y, 0x0F);
    W8(StripeImageUploadTable::LowByte(4) + y, 0x0F);
    W8(StripeImageUploadTable::LowByte(1) + y, 0x00);
    W8(StripeImageUploadTable::LowByte(5) + y, 0x00);
    W8(StripeImageUploadTable::HighByte(1) + y, 0x03);
    W8(StripeImageUploadTable::HighByte(5) + y, 0x03);
    W8(StripeImageUploadTable::LowByte(8) + y, 0xFF);
    W8(Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(y + 0x10));
}

// --- the per-frame refresh: CODE_29EAA5 ($29EAA5; line 88964) ------------------------

void Game::StatusBar_CODE_29EAA5() {
    BufferPMeter_CODE_29E86A();
    BufferCoins_CODE_29E6E0();
    BufferLives_CODE_29E6AA();
    BufferScore_CODE_29E7AA();
    UpdateLevelTimer();
    // With other stripes already queued, every frame; with none, every
    // other frame.
    uint8_t y = R8(Ram::Global_StripeImageUploadIndexLo);
    if (y != 0) {
        W8(0x7E3954, 0x00);
    } else {
        // CODE_29EAC3.
        const uint8_t count = static_cast<uint8_t>(R8(0x7E3954) + 1);
        W8(0x7E3954, count);
        if (!(count & 0x01)) {
            W8(0x7E3954, 0x00);
            return;
        }
    }
    // CODE_29EAD7: the template, then the buffered digits into it.
    for (uint8_t x = 0; x != 0x3F; ++x, ++y) {
        W8(StripeImageUploadTable::LowByte(0) + y, R8(kDATA_21F02A + x));
    }
    y = R8(Ram::Global_StripeImageUploadIndexLo);
    for (uint8_t x = 0; x != 0x08; ++x, y = static_cast<uint8_t>(y + 2)) {
        W8(StripeImageUploadTable::LowByte(2) + y, R8(0x1F40 + x));
    }
    y = R8(Ram::Global_StripeImageUploadIndexLo);
    W8(StripeImageUploadTable::LowByte(0x0C) + y, R8(0x1F48));
    W8(StripeImageUploadTable::LowByte(0x0D) + y, R8(0x1F49));
    W8(StripeImageUploadTable::LowByte(0x10) + y, R8(0x1F4A));
    W8(StripeImageUploadTable::LowByte(0x11) + y, R8(0x1F4B));
    for (uint8_t x = 0; x != 0x06; ++x, y = static_cast<uint8_t>(y + 2)) {
        W8(StripeImageUploadTable::LowByte(0x13) + y, R8(0x1F4C + x));
    }
    y = R8(Ram::Global_StripeImageUploadIndexLo);
    for (uint8_t x = 0; x != 0x03; ++x, y = static_cast<uint8_t>(y + 2)) {
        W8(StripeImageUploadTable::LowByte(0x1C) + y, R8(0x1F52 + x));
    }
    W8(Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(R8(Ram::Global_StripeImageUploadIndexLo) + 0x3E));
}

void Game::BufferLives_CODE_29E6AA() {
    // CODE_29E6AA ($29E6AA): the lives, two digits at $1F4A/$1F4B, a blank
    // ($AD) for a leading zero. $FF lives shows as 0.
    const uint8_t x = R8(Ram::Level_Player_CurrentCharacter);
    uint8_t tens = 0;
    uint8_t a = R8(Ram::Level_Player_MariosLives + x);
    if (a == 0xFF) {
        a = 0x90;
    } else {
        if (!Negative(a, 0x63)) {
            a = 0x62;
            W8(Ram::Level_Player_MariosLives + x, a);
        }
        ++a;
        while (!Negative(a, 0x0A)) {
            a = static_cast<uint8_t>(a - 0x0A);
            ++tens;
        }
        a = static_cast<uint8_t>(a | 0x90);
    }
    W8(0x1F4B, a);
    W8(0x1F4A, tens == 0 ? 0xAD : static_cast<uint8_t>(tens | 0x90));
}

void Game::BufferCoins_CODE_29E6E0() {
    // CODE_29E6E0 ($29E6E0): the coins waiting in $0422 into the player's
    // count, a life (and the 1-up sound) at 100, and the two digits at
    // $1F48/$1F49.
    uint8_t x = kCoinCountOffset;
    if (R8(Ram::Level_Player_CurrentCharacter) != 0) {
        x = static_cast<uint8_t>(x + kPlayerDataStride);
    }
    uint8_t tens = 0;
    uint8_t a = static_cast<uint8_t>(R8(IndividualPlayerData::ReserveSlots(0) + x) + R8(Ram::Global_CoinsToGive));
    W8(IndividualPlayerData::ReserveSlots(0) + x, a);
    if (a >= 0x64) {
        a = static_cast<uint8_t>(a - 0x64);
        W8(IndividualPlayerData::ReserveSlots(0) + x, a);
        const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
        W8(Ram::Level_Player_MariosLives + player, static_cast<uint8_t>(R8(Ram::Level_Player_MariosLives + player) + 1));
        // `LDA #$05 / STA $1203`, and the digits below are made from A: on
        // the frame of a coin 1-up the counter shows " 5" (the cartridge's
        // own quirk, kept).
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_1up);
        W8(Ram::Global_SoundCh3, a);
    }
    while (!Negative(a, 0x0A)) {
        a = static_cast<uint8_t>(a - 0x0A);
        ++tens;
    }
    W8(0x1F49, static_cast<uint8_t>(a | 0x90));
    W8(0x1F48, tens == 0 ? 0xAD : static_cast<uint8_t>(tens | 0x90));
    W8(Ram::Global_CoinsToGive, 0x00);
}

void Game::BufferScore_CODE_29E7AA() {
    // CODE_29E7AA ($29E7AA): the points waiting in $069C/$069D into the
    // score, then its six digits at $1F4C-$1F51 by repeated subtraction of
    // each power of ten (the count in $069E), capped at 999999.
    uint8_t c = 0;
    auto adc = [&c](uint8_t a, uint8_t b) {
        const unsigned s = a + b + c;
        c = s > 0xFF;
        return static_cast<uint8_t>(s);
    };
    auto sbc = [&c](uint8_t a, uint8_t b) {
        const int d = a - b - (c ? 0 : 1);
        c = d >= 0;
        return static_cast<uint8_t>(d);
    };
    c = 0;
    uint8_t a = adc(R8(Ram::Level_Player_CurrentScoreLo), R8(Ram::Global_PointsToGiveLo));
    W8(Ram::Level_Player_CurrentScoreLo, a);
    W8(Ram::Global_ScratchRAM00, a);
    a = adc(R8(Ram::Level_Player_CurrentScoreMid), R8(Ram::Global_PointsToGiveMid));
    W8(Ram::Level_Player_CurrentScoreMid, a);
    W8(Ram::Global_ScratchRAM01, a);
    a = adc(R8(Ram::Level_Player_CurrentScoreHi), 0x00);
    W8(Ram::Level_Player_CurrentScoreHi, a);
    W8(Ram::Global_ScratchRAM02, a);
    uint8_t y = 0;
    for (int x = 5; x >= 0; --x) {
        const uint32_t xx = static_cast<uint32_t>(x);
        for (;;) {
            c = 1;
            W8(Ram::Global_ScratchRAM00, sbc(R8(Ram::Global_ScratchRAM00), R8(kDATA_21F00C + xx)));
            W8(Ram::Global_ScratchRAM01, sbc(R8(Ram::Global_ScratchRAM01), R8(kDATA_21F006 + xx)));
            W8(Ram::Global_ScratchRAM02, sbc(R8(Ram::Global_ScratchRAM02), R8(kDATA_21F000 + xx)));
            if (!c) {
                break;
            }
            W8(0x069E, static_cast<uint8_t>(R8(0x069E) + 1));
        }
        // CODE_29E7EF: add the last one back.
        c = 0;
        W8(Ram::Global_ScratchRAM00, adc(R8(Ram::Global_ScratchRAM00), R8(kDATA_21F00C + xx)));
        W8(Ram::Global_ScratchRAM01, adc(R8(Ram::Global_ScratchRAM01), R8(kDATA_21F006 + xx)));
        W8(Ram::Global_ScratchRAM02, adc(R8(Ram::Global_ScratchRAM02), R8(kDATA_21F000 + xx)));
        W8(0x1F4C + y, static_cast<uint8_t>(R8(0x069E) | 0x90));
        W8(0x069E, 0x00);
        ++y;
    }
    if (R8(0x1F4C) >= 0x9A) {
        for (int x = 2; x >= 0; --x) {
            W8(Ram::Level_Player_CurrentScoreHi + static_cast<uint32_t>(x), R8(kDATA_21F012 + static_cast<uint32_t>(x)));
        }
        for (int x = 5; x >= 0; --x) {
            W8(0x1F4C + static_cast<uint32_t>(x), 0x99);
        }
    }
    W8(Ram::Global_PointsToGiveLo, 0x00);
    W8(Ram::Global_PointsToGiveMid, 0x00);
}

void Game::BufferPMeter_CODE_29E86A() {
    // CODE_29E86A ($29E86A): the six P-meter arrows at $1F40-$1F45 and the
    // "P" at $1F46/$1F47, which flashes every 8 frames once the meter is full.
    uint8_t y = 0;
    W8(Ram::Global_ScratchRAM0E, 0x01);
    do {
        uint8_t x = 0x9F;
        if (R8(Ram::Global_FilledInPMeterSegments) & R8(Ram::Global_ScratchRAM0E)) {
            --x;
        }
        W8(0x1F40 + y, x);
        ++y;
        W8(Ram::Global_ScratchRAM0E, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM0E) << 1));
    } while (R8(Ram::Global_ScratchRAM0E) != 0x40);
    W8(0x1F40 + y, 0x8C);
    uint8_t x = 0x8D;
    if (R8(Ram::Global_FilledInPMeterSegments) & R8(Ram::Global_ScratchRAM0E)) {
        W8(Ram::Global_FullPMeterFrameCounter, static_cast<uint8_t>(R8(Ram::Global_FullPMeterFrameCounter) - 1));
        if (!(R8(Ram::Global_FullPMeterFrameCounter) & 0x08)) {
            W8(0x1F40 + y, 0x8E);
            x = 0x8F;
        }
    }
    W8(0x1F40 + y + 1, x);
}

void Game::UpdateLevelTimer() {
    // SMB3_UpdateLevelTimer_Main ($29E5FE; listing line 105638): in a level
    // (not the map, tileset 0, nor tilesets 7 and $0F-$12), one tick every
    // $29 frames, the hurry-up sound at 100, and the three digits at
    // $1F52-$1F54 either way.
    const uint8_t tileset = R8(Ram::Global_TilesetFromHeader);
    if (tileset != 0x00 && tileset != 0x07 && tileset < 0x0F &&
        ((R8(Ram::Level_FreezeTimeLimitFlag) & 0x7F) | R8(Ram::Level_TemporarilyDisableTimeLimitFlag)) == 0) {
        W8(Ram::Level_WaitBeforeDecrementingTimer, static_cast<uint8_t>(R8(Ram::Level_WaitBeforeDecrementingTimer) - 1));
        if (R8(Ram::Level_WaitBeforeDecrementingTimer) & 0x80) {
            W8(Ram::Level_WaitBeforeDecrementingTimer, 0x28);
            auto dec = [this](uint32_t address) {
                W8(address, static_cast<uint8_t>(R8(address) - 1));
                return (R8(address) & 0x80) != 0;
            };
            if (dec(Ram::Level_TimerOnes)) {
                W8(Ram::Level_TimerOnes, 0x09);
                if (dec(Ram::Level_TimerTens)) {
                    W8(Ram::Level_TimerTens, 0x09);
                    if (dec(Ram::Level_TimerHundreds)) {
                        W8(Ram::Level_TimerHundreds, 0x00);
                        W8(Ram::Level_TimerTens, 0x00);
                        W8(Ram::Level_TimerOnes, 0x00);
                    }
                }
            }
            // CODE_29E641.
            if (R8(Ram::Level_TimerHundreds) == 0x01 && (R8(Ram::Level_TimerTens) | R8(Ram::Level_TimerOnes)) == 0) {
                W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_IncreaseMusicTempo));
            }
        }
    }
    // CODE_29E655.
    for (int x = 2; x >= 0; --x) {
        const uint32_t xx = static_cast<uint32_t>(x);
        W8(0x1F52 + xx, static_cast<uint8_t>(R8(Ram::Level_TimerHundreds + xx) | 0x90));
    }
}

// --- the player letter and world number ------------------------------------------------

void Game::DrawPlayerLetterOnStatusBar() {
    // SMB3_DrawPlayerLetterOnStatusBar_Main ($29E766; listing line 105532):
    // "M" or "L", two tiles at VRAM $420F.
    uint8_t x = static_cast<uint8_t>(LookCharacter() << 1); // (the looks': R4 unit 6)
    W8(Ram::Global_ScratchRAM0E, 0x01);
    uint8_t y = R8(Ram::Global_StripeImageUploadIndexLo);
    do {
        W8(StripeImageUploadTable::LowByte(2) + y, R8(kStatusBarPlayerLetterTiles + x));
        W8(StripeImageUploadTable::HighByte(2) + y, 0x22);
        ++x;
        y = static_cast<uint8_t>(y + 2);
        W8(Ram::Global_ScratchRAM0E, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM0E) - 1));
    } while (!(R8(Ram::Global_ScratchRAM0E) & 0x80));
    W8(StripeImageUploadTable::LowByte(2) + y, 0xFF);
    y = R8(Ram::Global_StripeImageUploadIndexLo);
    W8(StripeImageUploadTable::LowByte(0) + y, 0x0F);
    W8(StripeImageUploadTable::HighByte(0) + y, 0x42);
    W8(StripeImageUploadTable::LowByte(1) + y, 0x00);
    W8(StripeImageUploadTable::HighByte(1) + y, 0x03);
    W8(Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(R8(Ram::Global_StripeImageUploadIndexLo) + 0x08));
}

void Game::DrawWorldNumberOnStatusBar() {
    // SMB3_DrawWorldNumberOnStatusBar_Main ($29E730; listing line 105575):
    // one digit at VRAM $260F.
    const uint8_t y = R8(Ram::Global_StripeImageUploadIndexLo);
    W8(StripeImageUploadTable::LowByte(2) + y, static_cast<uint8_t>((ShownWorld() + 1) | 0x90)); // (the randomizer's slot, a pack map's digit)
    W8(StripeImageUploadTable::HighByte(2) + y, 0x22);
    W8(StripeImageUploadTable::LowByte(3) + y, 0xFF);
    W8(StripeImageUploadTable::LowByte(0) + y, 0x0F);
    W8(StripeImageUploadTable::HighByte(0) + y, 0x26);
    W8(StripeImageUploadTable::LowByte(1) + y, 0x00);
    W8(StripeImageUploadTable::HighByte(1) + y, 0x01);
    W8(Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(R8(Ram::Global_StripeImageUploadIndexLo) + 0x06));
}

} // namespace Games::SMB3
