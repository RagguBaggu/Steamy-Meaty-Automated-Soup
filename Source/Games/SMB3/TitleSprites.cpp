#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

// The title screen's sprite engine (M1, Unit 2): the Mario/Luigi scene
// (CODE_20BB4A and everything under it, listing lines 5183-6687), the menu's
// walking enemies (CODE_20C565), and the player drawing the ending shares
// (SMB3_DrawCutscenePlayerSprites, SMB3_SetPointersForCutscenePlayerGraphics).
// Addresses are SMAS (USA)'s; this part of bank $20 sits 3 above its names.
//
// The RAM: every per-object array is indexed the same way -- 0 Mario, 1
// Luigi, 2-7 the six title sprites (the Koopa shell, the leaf, the Goombas,
// ...) -- and each Y array sits 8 bytes above its X twin, which is how the
// ROM moves things vertically: CODE_20C505 calls the X mover, CODE_20BCDC,
// with X + 8. The RAM map's Luigi_* names are unreliable (several are
// $0054); everything here is Mario's name + the index. The routines that do
// `PHK / PLB` read their `.w` tables from bank $20.

namespace Games::SMB3 {

namespace {

// Per-object arrays (RAM_Map_SMB3.asm's TitleScreen_Mario_* are index 0).
constexpr uint32_t kXHi = 0x43;
constexpr uint32_t kXLo = 0x53;
constexpr uint32_t kXSpeed = 0x63;
constexpr uint32_t kSubX = 0x73;
constexpr uint32_t kYHi = kXHi + 8;
constexpr uint32_t kYLo = kXLo + 8;
constexpr uint32_t kYSpeed = kXSpeed + 8;
// Players only (0 Mario, 1 Luigi).
constexpr uint32_t kInAir = 0x83;
constexpr uint32_t kProps = 0x85;    // YXPPCCCT
constexpr uint32_t kMoveDir = 0x87;
constexpr uint32_t kWalkIndex = 0x89;
constexpr uint32_t kWalkCounter = 0x8B;
constexpr uint32_t kPose = 0x8D;
constexpr uint32_t kGfxSet = 0x8F;   // 0 small, 1 big, 2 raccoon
constexpr uint32_t kOamIndex = 0x91;
constexpr uint32_t kOffscreen = 0x93;
constexpr uint32_t kTailGlide = 0x95;
constexpr uint32_t kCarrying = 0x97;
constexpr uint32_t kBonked = 0x99;
constexpr uint32_t kKick = 0x9B;
constexpr uint32_t kShrink = 0x9D;   // Mario's only
constexpr uint32_t kHoldInPlace = 0x9E;
constexpr uint32_t kSpriteIndex = 0x9F;
constexpr uint32_t kHeld = 0xB8;     // this frame's script buttons, per player
constexpr uint32_t kPressed = 0xBA;  // new this frame
// Title sprites only (0-5).
constexpr uint32_t kSpriteProps = 0xA0;
constexpr uint32_t kSpriteState = 0xA6;
constexpr uint32_t kSpriteTimer = 0x0513;
constexpr uint32_t kSpriteAux = 0x0519;
constexpr uint32_t kSpriteFrame = 0x051F;
constexpr uint32_t kPoofTimer = 0x0511;  // TitleScreen_Mario_PowerUpPoofAnimationTimer
constexpr uint32_t kSubSpeedPhase = 0x0510;
constexpr uint32_t kHoldTimer = 0x0512;

// Tables (bank $20).
constexpr uint32_t kDATA_20BA3E = 0x20BA41; // pose -> offset into DATA_20BA5A
constexpr uint32_t kDATA_20BA5A = 0x20BA5D; // six tile-graphics indices per pose
constexpr uint32_t kDATA_20BB02 = 0x20BB05; // pose -> graphics page (>= $F0: a fixed set)
constexpr uint32_t kDATA_20BB1E = 0x20BB21; // walk poses by GFX set
constexpr uint32_t kDATA_20BB2E = 0x20BB31; // looking-up poses
constexpr uint32_t kDATA_20BB31 = 0x20BB34; // skid poses
constexpr uint32_t kDATA_20BB33 = 0x20BB36; // tail-glide poses
constexpr uint32_t kDATA_20BB36 = 0x20BB39; // carrying poses
constexpr uint32_t kDATA_20BB3A = 0x20BB3D; // shrink poses
constexpr uint32_t kDATA_20BB46 = 0x20BB49; // held-in-place X
constexpr uint32_t kDATA_20BB48 = 0x20BB4B; // held-in-place facing
constexpr uint32_t kDATA_20BBCA = 0x20BBCD; // acceleration, high
constexpr uint32_t kDATA_20BBCD = 0x20BBD0; // acceleration, low
constexpr uint32_t kDATA_20BC5A = 0x20BC5D; // jump speed base
constexpr uint32_t kDATA_20BC5B = 0x20BC5E; // jump speed by run speed (read past its 4 entries)
constexpr uint32_t kDATA_20BD23 = 0x20BD26; // walk frame lengths (read past its 9 entries)
constexpr uint32_t kDATA_20BE75 = 0x20BE78; // column X offsets
constexpr uint32_t kDATA_20BE78 = 0x20BE7B; // top-half tiles
constexpr uint32_t kDATA_20BE7B = 0x20BE7E; // bottom-half tiles
constexpr uint32_t kDATA_20BE84 = 0x20BE87; // per-player tile table start
constexpr uint32_t kDATA_20BE86 = 0x20BE89; // the kick's foot tile
constexpr uint32_t kDATA_20BE88 = 0x20BE8B; // per-player palette
constexpr uint32_t kDATA_20C012 = 0x20C015; // off-screen test, high
constexpr uint32_t kDATA_20C018 = 0x20C01B; // off-screen test, low
constexpr uint32_t kDATA_20C01E = 0x20C021; // off-screen flags
constexpr uint32_t kDATA_20C052 = 0x20C055; // the poof's tiles
constexpr uint32_t kDATA_20C103 = 0x20C106; // title sprites' start X
constexpr uint32_t kDATA_20C11C = 0x20C11F; // their init dispatch (SMB3_ExecutePtr)
constexpr uint32_t kDATA_20C142 = 0x20C145; // their main dispatch
constexpr uint32_t kDATA_20C170 = 0x20C173; // the leaf's sway: acceleration
constexpr uint32_t kDATA_20C172 = 0x20C175; // ... turn speeds
constexpr uint32_t kDATA_20C174 = 0x20C177; // ... fall speeds
constexpr uint32_t kDATA_20C279 = 0x20C27C; // the shell's states
constexpr uint32_t kDATA_20C35C = 0x20C35F; // the carried shell's swing (read past its 16 entries)
constexpr uint32_t kDATA_20C3C7 = 0x20C3CA; // off-screen kill test, low
constexpr uint32_t kDATA_20C3C9 = 0x20C3CC; // ... high
constexpr uint32_t kDATA_20C3EF = 0x20C3F2; // title sprite tile pairs
constexpr uint32_t kDATA_20C403 = 0x20C406; // ... per sprite start
constexpr uint32_t kDATA_20C409 = 0x20C40C; // ... OAM offset
constexpr uint32_t kDATA_20C40F = 0x20C412; // ... palette
constexpr uint32_t kDATA_20C519 = 0x20C51C; // menu enemies: OAM offset
constexpr uint32_t kDATA_20C54C = 0x20C54F; // ... stack heights
constexpr uint32_t kDATA_20C54F = 0x20C552; // ... X at which the next one starts
constexpr uint32_t kDATA_20C553 = 0x20C556; // ... left-half palette
constexpr uint32_t kDATA_20C556 = 0x20C559; // ... right-half palette
constexpr uint32_t kDATA_20C559 = 0x20C55C; // ... left tiles
constexpr uint32_t kDATA_20C55F = 0x20C562; // ... right tiles
// SMB3_SetPointersForCutscenePlayerGraphics's tables.
constexpr uint32_t kDATA_20E061 = 0x20E064; // Mario's graphics page, high byte, per GFX set
constexpr uint32_t kDATA_20E067 = 0x20E06A; // Luigi's
constexpr uint32_t kDATA_20E06D = 0x20E070; // Mario's bank
constexpr uint32_t kDATA_20E073 = 0x20E076; // Luigi's
constexpr uint32_t kDATA_2189E7 = 0x2189E7; // tile index -> byte offset (bank $21, the data bank)

uint8_t Negate(uint8_t v) { return static_cast<uint8_t>(~v + 1); }
bool Minus(uint8_t v) { return (v & 0x80) != 0; }
// `CMP m / BMI` and `BPL`: the N flag of the 8-bit difference.
bool CmpMinus(uint8_t a, uint8_t m) { return Minus(static_cast<uint8_t>(a - m)); }

} // namespace

// --- the scene: CODE_20BB4A ($20BB4D) ------------------------------------------------------

void Game::TitleSprites_CODE_20BB4A() {
    ResetSpriteOAM();
    W8(kSubSpeedPhase, static_cast<uint8_t>((R8(kSubSpeedPhase) & 0xF0) - 0x90));
    W8(kOamIndex + 0, 0x10);
    W8(kOamIndex + 1, 0x40);
    for (int ix = 1; ix >= 0; --ix) {
        const uint8_t x = static_cast<uint8_t>(ix);
        W8(kSpriteIndex, x); // CODE_20BB63
        if (R8(kHoldInPlace) != 0) {
            // Behind the curtain: walk in place, facing each other.
            uint8_t speed = 0x08;
            if (R8(kHoldTimer) != 0) {
                W8(kHoldTimer, static_cast<uint8_t>(R8(kHoldTimer) - 1));
                speed = 0x00;
            }
            W8(kXSpeed + x, speed);
            W8(kXLo + x, R8(kDATA_20BB46 + x));
            W8(kYLo + x, 0xA0);
            W8(kProps + x, R8(kDATA_20BB48 + x));
            PlayerPose_CODE_20BD2C(x);
            DrawCutscenePlayerSprites_TitleScreenEntry(x);
            W8(kXSpeed + x, 0x00);
            continue;
        }
        // CODE_20BB92
        PlayerRun_CODE_20BBD0(x);
        PlayerJump_CODE_20BC5F(x);
        PlayerPose_CODE_20BD2C(x);
        CheckWhichTitleScreenPlayerTilesAreOffScreen(x);
        DrawTitleScreenPowerUpPoofAnimation(x);
        if (R8(kPoofTimer) == 0) {
            DrawCutscenePlayerSprites_TitleScreenEntry(x);
        }
        // CODE_20BBA9: keep the players on the screen's page.
        const uint8_t hi = R8(kXHi + x);
        if (hi != 0) {
            if (Minus(hi)) {
                if (R8(kXLo + x) < 0xC0) {
                    W8(kXLo + x, 0xC0);
                }
            } else if (R8(kXLo + x) >= 0x40) {
                W8(kXLo + x, 0x3F);
            }
        }
    }
    TitleSpritesMain_CODE_20C0E4();
}

void Game::PlayerRun_CODE_20BBD0(uint8_t x) {
    // CODE_20BBD0 ($20BBD3): accelerate from the script's d-pad (and B to
    // run faster), decelerate otherwise, then move.
    uint8_t speed = R8(kXSpeed + x);
    uint8_t y = 0x02;
    if (Minus(speed)) {
        speed = Negate(speed);
        y = 0x01;
    }
    if (speed == 0) {
        y = 0x00; // TAY
    }
    W8(0x0E, speed);
    W8(kMoveDir + x, y);
    W8(0x0D, (R8(kHeld + x) & 0x40) ? 0x28 : 0x18);
    y = 0x00;
    const uint8_t dpad = static_cast<uint8_t>(R8(kHeld + x) & 0x03);
    bool accelerate = false; // CODE_20BC39, else CODE_20BC21
    if (dpad == 0) {
        if (R8(kInAir + x) != 0 || R8(kXSpeed + x) == 0) {
            MoveObject_CODE_20BCDC(x);
            return;
        }
        accelerate = !Minus(R8(kXSpeed + x)); // brake toward 0
    } else {
        // CODE_20BC07
        y = 0x02;
        bool held = (dpad & R8(kMoveDir + x)) != 0;
        if (!held) {
            --y;
            const uint8_t magnitude = R8(0x0E);
            if (magnitude == R8(0x0D)) {
                MoveObject_CODE_20BCDC(x);
                return;
            }
            if (!CmpMinus(magnitude, R8(0x0D))) {
                if (R8(kInAir + x) != 0) {
                    MoveObject_CODE_20BCDC(x);
                    return;
                }
                --y;
            }
        }
        // CODE_20BC1B
        accelerate = (R8(kHeld + x) & 0x01) != 0;
    }
    if (accelerate) {
        // CODE_20BC39
        W8(0x00, R8(kDATA_20BBCD + y));
        W8(0x01, R8(kDATA_20BBCA + y));
    } else {
        // CODE_20BC21: the negated acceleration, 16-bit.
        const uint8_t lo = static_cast<uint8_t>(0x00 - R8(kDATA_20BBCD + y));
        W8(0x00, lo);
        W8(0x01, static_cast<uint8_t>(R8(kDATA_20BBCA + y) ^ 0xFF));
        if (lo == 0) {
            W8(0x01, static_cast<uint8_t>(R8(0x01) + 1));
        }
    }
    // CODE_20BC43: `LDA $00 / CLC / ADC $0510` only sets the carry.
    const unsigned carry = (R8(0x00) + R8(kSubSpeedPhase)) >> 8;
    W8(kXSpeed + x, static_cast<uint8_t>(R8(kXSpeed + x) + R8(0x01) + carry));
    MoveObject_CODE_20BCDC(x);
}

void Game::PlayerJump_CODE_20BC5F(uint8_t x) {
    // CODE_20BC5F ($20BC62): jump on the script's B press (higher the faster
    // the run), gravity (lighter while it is held and rising), the tail's
    // slow fall, and the floor at Y = $A0.
    const uint8_t jump = static_cast<uint8_t>(R8(kPressed + x) & 0x80);
    W8(0x00, jump);
    if (jump != 0 && R8(kInAir + x) == 0) {
        uint8_t speed = R8(kXSpeed + x);
        if (Minus(speed)) {
            speed = Negate(speed);
        }
        const uint8_t y = static_cast<uint8_t>(speed >> 4);
        W8(kYSpeed + x, static_cast<uint8_t>(R8(kDATA_20BC5A) - R8(kDATA_20BC5B + y)));
        W8(kInAir + x, 0x01);
        W8(kTailGlide + x, 0x00);
    }
    if (R8(kInAir + x) != 0) {
        // CODE_20BC8D
        uint8_t gravity = 0x05;
        if (CmpMinus(R8(kYSpeed + x), 0xE0) && (R8(kHeld + x) & 0x80)) {
            gravity = 0x01;
        }
        W8(kYSpeed + x, static_cast<uint8_t>(R8(kYSpeed + x) + gravity));
        if (R8(kGfxSet + x) == 0x02 && (R8(kHeld + x) & 0x80) && !CmpMinus(R8(kYSpeed + x), 0x08)) {
            W8(kYSpeed + x, 0x08);
        }
    }
    // CODE_20BCBD
    MovePlayerY_CODE_20BD0B(x);
    if (R8(kYHi + x) != 0) {
        W8(kYSpeed + x, 0x20);
        return;
    }
    if (R8(kYLo + x) >= 0xA0) {
        W8(kYLo + x, 0xA0);
        W8(kInAir + x, 0x00);
        W8(kYSpeed + x, 0x00);
    }
}

void Game::MoveObject_CODE_20BCDC(uint8_t i) {
    // CODE_20BCDC ($20BCDF): position += speed (4.4 fixed point) for array
    // index `i` -- X for 0-7, Y for 8-15.
    const uint8_t speed = R8(kXSpeed + i);
    W8(0x0B, static_cast<uint8_t>(speed << 4));
    uint8_t whole = static_cast<uint8_t>(speed >> 4);
    uint8_t extend = 0x00;
    if (whole >= 0x08) {
        extend = 0xFF;
        whole |= 0xF0;
    }
    W8(0x0A, whole);
    W8(0x0C, extend);
    const unsigned sub = R8(kSubX + i) + R8(0x0B);
    W8(kSubX + i, static_cast<uint8_t>(sub));
    const unsigned lo = R8(kXLo + i) + R8(0x0A) + (sub >> 8);
    W8(kXLo + i, static_cast<uint8_t>(lo));
    W8(kXHi + i, static_cast<uint8_t>(R8(kXHi + i) + R8(0x0C) + (lo >> 8)));
}

void Game::MovePlayerY_CODE_20BD0B(uint8_t x) {
    // CODE_20BD0B ($20BD0E): fall at most $40, then CODE_20BD17 (the X mover
    // on the Y arrays).
    const uint8_t speed = R8(kYSpeed + x);
    if (!Minus(speed) && !CmpMinus(speed, 0x40)) {
        W8(kYSpeed + x, 0x40);
    }
    MoveObject_CODE_20BCDC(static_cast<uint8_t>(x + 8));
}

void Game::PlayerPose_CODE_20BD2C(uint8_t x) {
    // CODE_20BD2C ($20BD2F): the walk cycle (faster with speed), facing,
    // then the pose by priority: skid, looking up (which also launches the
    // other brother), ducking, the air poses, kick, bonk, the shrink, and
    // carrying a shell.
    uint8_t speed = R8(kXSpeed + x);
    if (Minus(speed)) {
        speed = Negate(speed);
    }
    uint8_t y = static_cast<uint8_t>(speed >> 3);
    const uint8_t counter = static_cast<uint8_t>(R8(kWalkCounter + x) + 1);
    W8(kWalkCounter + x, counter);
    if (!CmpMinus(counter, R8(kDATA_20BD23 + y))) {
        W8(kWalkCounter + x, 0x00);
        const uint8_t index = static_cast<uint8_t>(R8(kWalkIndex + x) + 1);
        W8(kWalkIndex + x, index);
        if (!CmpMinus(index, 0x04)) {
            W8(kWalkIndex + x, 0x00);
        }
    }
    // CODE_20BD55
    if ((R8(kHeld + x) & 0x03) == 0 && R8(kXSpeed + x) == 0) {
        W8(kWalkIndex + x, 0x02);
    }
    // CODE_20BD63: facing from the d-pad; $00 = whether it changed.
    W8(0x00, R8(kProps + x));
    if (R8(kHeld + x) & 0x03) {
        W8(kProps + x, (R8(kHeld + x) & 0x02) ? 0x00 : 0x40);
    }
    W8(0x00, static_cast<uint8_t>(R8(kProps + x) ^ R8(0x00)));
    W8(kPose + x, R8(kDATA_20BB1E + static_cast<uint8_t>((R8(kGfxSet + x) << 2) | R8(kWalkIndex + x))));
    if (static_cast<uint8_t>(R8(kXSpeed + x) + 1) >= 0x03 && (R8(kMoveDir + x) & R8(kHeld + x))) {
        W8(kPose + x, R8(kDATA_20BB31 + (R8(kGfxSet + x) == 0 ? 0 : 1))); // the skid
    }
    // CODE_20BDA6
    if (R8(kHeld + x) & 0x04) {
        W8(kPose + x, R8(kDATA_20BB2E + R8(kGfxSet + x)));
        if (R8(kPressed + x) & 0x04) {
            const uint8_t other = x == 0 ? 1 : 0;
            W8(kInAir + other, 0xA0);
            W8(kYSpeed + other, 0xA0);
        }
    }
    // CODE_20BDC7
    if (R8(kHeld + x) & 0x08) {
        W8(kPose + x, 0x17);
    }
    // CODE_20BDD1
    if (R8(kInAir + x) != 0 && R8(kGfxSet + x) != 0) {
        uint8_t pose;
        if (R8(kGfxSet + x) == 0x02) {
            pose = 0x15;
            if (!Minus(R8(kYSpeed + x))) {
                if (R8(kTailGlide + x) != 0) {
                    W8(kTailGlide + x, static_cast<uint8_t>(R8(kTailGlide + x) - 1));
                } else if (R8(kHeld + x) & 0x80) {
                    W8(kTailGlide + x, 0x0A);
                }
                pose = R8(kDATA_20BB33 + (R8(kTailGlide + x) >> 2));
            }
        } else {
            pose = Minus(R8(kYSpeed + x)) ? 0x14 : 0x00;
        }
        W8(kPose + x, pose);
    }
    // CODE_20BE0B
    if (R8(kKick + x) != 0) {
        W8(kKick + x, static_cast<uint8_t>(R8(kKick + x) - 1));
        W8(kPose + x, 0x0D);
    }
    if (R8(kBonked + x) != 0) {
        W8(kBonked + x, static_cast<uint8_t>(R8(kBonked + x) - 1));
        W8(kPose + x, 0x16);
    }
    // CODE_20BE1F: Mario shrinking back to small.
    if (x == 0 && R8(kShrink) != 0) {
        const uint8_t pose = R8(kDATA_20BB3A + (R8(kShrink) >> 2));
        W8(kPose, pose);
        W8(kGfxSet, pose == 0x11 ? 0x00 : 0x01);
        W8(kShrink, static_cast<uint8_t>(R8(kShrink) - 1));
    }
    // CODE_20BE3A: picking up and carrying the shell.
    if (R8(kCarrying + x) == 0) {
        const uint8_t grab = static_cast<uint8_t>(R8(kPressed + x) & 0x20);
        if (grab == 0) {
            return;
        }
        W8(kCarrying + x, grab);
    }
    // CODE_20BE46
    W8(kPose + x, R8(kDATA_20BB36 + (R8(kInAir + x) != 0 ? 0 : R8(kWalkIndex + x))));
    if (R8(0x00) != 0) {
        W8(kBonked + x, 0x08); // turned round while carrying
    }
    if (R8(kBonked + x) != 0) {
        W8(kBonked + x, static_cast<uint8_t>(R8(kBonked + x) - 1));
        W8(kPose + x, 0x0A);
    }
    if (R8(kPressed + x) & 0x40) {
        W8(kCarrying + x, 0x00);
        W8(kBonked + x, 0x00);
        W8(kKick + x, 0x0A);
    }
}

void Game::CheckWhichTitleScreenPlayerTilesAreOffScreen(uint8_t x) {
    // SMB3_CheckWhichTitleScreenPlayerTilesAreOffScreen_Main ($20C027): one
    // flag per tile column whose X lands off the screen's page.
    W8(kOffscreen + x, 0x00);
    int y = (R8(kProps + x) & 0x40) ? 5 : 2;
    for (;;) {
        const unsigned lo = R8(kXLo + x) + R8(kDATA_20C018 + static_cast<uint32_t>(y));
        const uint8_t hi = static_cast<uint8_t>(R8(kXHi + x) + R8(kDATA_20C012 + static_cast<uint32_t>(y)) + (lo >> 8));
        if (hi != 0) {
            W8(kOffscreen + x, static_cast<uint8_t>(R8(kOffscreen + x) | R8(kDATA_20C01E + static_cast<uint32_t>(y))));
        }
        --y;
        if (y < 0 || y == 2) {
            break;
        }
    }
}

void Game::DrawTitleScreenPowerUpPoofAnimation(uint8_t x) {
    // SMB3_DrawTitleScreenPowerUpPoofAnimation_Main ($20C059): Mario's
    // raccoon transformation -- two 8x16 puffs, the first flipped both ways
    // and shifted right -- then his speeds are zeroed.
    if (x != 0) {
        return;
    }
    const uint8_t timer = R8(kPoofTimer);
    if (timer == 0) {
        return;
    }
    W8(kPoofTimer, static_cast<uint8_t>(timer - 1));
    W8(0x01, R8(kDATA_20C052 + ((timer & 0x0C) >> 2)));
    uint32_t y = R8(kOamIndex);
    W8(0x00, 0xC0);
    for (;;) {
        const uint8_t top = static_cast<uint8_t>(R8(kYLo) + 0x08);
        W8(OAMBuffer::YDisp(0) + y, top);
        W8(OAMBuffer::YDisp(1) + y, static_cast<uint8_t>(top + 0x08));
        W8(OAMBuffer::Tile(0) + y, R8(0x01));
        W8(OAMBuffer::Tile(1) + y, static_cast<uint8_t>(R8(0x01) + 1));
        const uint8_t props = static_cast<uint8_t>(R8(0x00) | 0x24);
        W8(OAMBuffer::Prop(0) + y, props);
        W8(OAMBuffer::Prop(1) + y, props);
        W8(OAMBuffer::XDisp(0) + y, R8(kXLo));
        W8(OAMBuffer::XDisp(1) + y, R8(kXLo));
        if (R8(0x00) & 0xF0) {
            const uint8_t shifted = static_cast<uint8_t>(R8(OAMBuffer::XDisp(0) + y) + 0x08);
            W8(OAMBuffer::XDisp(0) + y, shifted);
            W8(OAMBuffer::XDisp(1) + y, shifted);
            const uint8_t y0 = R8(OAMBuffer::YDisp(0) + y);
            W8(OAMBuffer::YDisp(0) + y, R8(OAMBuffer::YDisp(1) + y));
            W8(OAMBuffer::YDisp(1) + y, y0);
        }
        W8(OAMTileSizeBuffer::Slot(0) + (y >> 2), 0x00);
        W8(OAMTileSizeBuffer::Slot(1) + (y >> 2), 0x00);
        y += 8; // CODE_20C0CD
        const uint8_t next = static_cast<uint8_t>(R8(0x00) - 0xC0);
        const bool noBorrow = R8(0x00) >= 0xC0;
        W8(0x00, next);
        if (!noBorrow) {
            break;
        }
    }
    W8(kYSpeed, 0x00);
    W8(kXSpeed, 0x00);
}

// --- the players' graphics and OAM --------------------------------------------------------

void Game::SetPlayerGraphicsPointers(uint8_t page, uint32_t pose, uint32_t firstPointer) {
    // CODE_20E0BE's second half: the pose's six tiles (DATA_20BA3E/20BA5A)
    // as source addresses in the player's graphics page, into the six
    // pointers the VBlank's CODE_20F651 uploads from. $04-$06 is the table
    // pointer, $00-$01 the page (16-bit adds).
    W8(0x06, static_cast<uint8_t>(kDATA_20BA5A >> 16));
    W16(0x04, static_cast<uint16_t>(kDATA_20BA5A));
    W8(0x01, page);
    W8(0x00, 0x00);
    uint16_t y = static_cast<uint16_t>(R16(kDATA_20BA3E + pose) & 0x00FF);
    for (uint32_t k = 0; k < 6; ++k) {
        const uint16_t tile = static_cast<uint16_t>(R16(R24(0x04) + y) & 0x00FF);
        W16(firstPointer + k * 2, static_cast<uint16_t>(R16(kDATA_2189E7 + tile) + R16(0x00)));
        ++y;
    }
}

void Game::SetPointersForCutscenePlayerGraphics(bool endingEntry) {
    // SMB3_SetPointersForCutscenePlayerGraphics ($20E0A2 Main, $20E07C
    // Entry2): each brother's graphics page from his pose (DATA_20BB02) and
    // GFX set; a page byte >= $F0 picks a fixed set instead. Entry2 (the
    // ending) draws Luigi's graphics into Mario's slots when Luigi is the
    // current player. The `.w DATA_2189E7` reads use the caller's data bank,
    // $21.
    auto page = [this](uint32_t poseAddress, uint32_t gfxAddress, uint32_t pageTable, uint32_t bankTable,
                       uint8_t& pageOut, uint8_t& bankOut) {
        uint8_t a = R8(kDATA_20BB02 + R8(poseAddress));
        uint8_t x = R8(gfxAddress);
        if (a >= 0xF0) {
            x = static_cast<uint8_t>(a - 0xF0);
            a = 0x00;
        }
        pageOut = static_cast<uint8_t>(a + R8(pageTable + x));
        bankOut = R8(bankTable + x);
    };
    uint8_t p = 0, b = 0;
    if (endingEntry && R8(Ram::Level_Player_CurrentCharacter) != 0) {
        page(kPose, kGfxSet, kDATA_20E067, kDATA_20E073, p, b);
    } else {
        page(kPose, kGfxSet, kDATA_20E061, kDATA_20E06D, p, b);
    }
    W8(0x0238, b);
    SetPlayerGraphicsPointers(p, R8(kPose), 0x0220);
    page(kPose + 1, kGfxSet + 1, kDATA_20E067, kDATA_20E073, p, b);
    W8(0x0239, b);
    SetPlayerGraphicsPointers(p, R8(kPose + 1), 0x022C);
}

void Game::DrawCutscenePlayerSprites_TitleScreenEntry(uint8_t x) {
    // SMB3_DrawCutscenePlayerSprites_TitleScreenEntry ($20BE94).
    SetPointersForCutscenePlayerGraphics(false);
    DrawCutscenePlayerSprites(x);
}

void Game::DrawCutscenePlayerSprites(uint8_t x) {
    // CODE_20BE96 ($20BE99): a brother as three columns of four 8x8 tiles
    // from his OAM index, facing from his properties, with a small Mario's
    // priority lowered while the script holds Up ($10); flipped columns and
    // the kick's extra foot follow.
    W8(0x0B, 0x20);
    if (R8(kGfxSet + x) == 0 && (R8(kHeld + x) & 0x10)) {
        W8(0x0B, 0x10);
    }
    W8(0x0E, R8(kYLo + x));
    W8(0x0F, R8(kXLo + x));
    W8(0x0D, R8(kProps + x));
    W8(0x0C, R8(kOffscreen + x));
    W8(0x08, static_cast<uint8_t>(R8(kDATA_20BE88 + R8(kSpriteIndex)) << 1));
    W8(0x00, R8(kDATA_20BE84 + x));
    const uint32_t base = R8(kOamIndex + x);
    uint32_t o = base;
    for (int y = 2; y >= 0; --y) {
        const uint32_t idx = R8(0x00);
        W8(OAMBuffer::Tile(6) + o, R8(kDATA_20BE78 + idx));
        W8(OAMBuffer::Tile(7) + o, static_cast<uint8_t>(R8(kDATA_20BE78 + idx) + 1));
        W8(OAMBuffer::Tile(0) + o, R8(kDATA_20BE7B + idx));
        W8(OAMBuffer::Tile(1) + o, static_cast<uint8_t>(R8(kDATA_20BE7B + idx) + 1));
        const uint8_t props = static_cast<uint8_t>((R8(0x0D) & 0xC0) | R8(0x08) | R8(0x0B));
        for (uint32_t k : {0u, 1u, 6u, 7u}) {
            W8(OAMBuffer::Prop(k) + o, props);
        }
        const uint8_t flags = R8(0x0C);
        W8(0x0C, static_cast<uint8_t>(flags << 1));
        if (!(flags & 0x80)) {
            const uint8_t top = R8(0x0E);
            W8(OAMBuffer::YDisp(6) + o, top);
            W8(OAMBuffer::YDisp(7) + o, static_cast<uint8_t>(top + 0x08));
            W8(OAMBuffer::YDisp(0) + o, static_cast<uint8_t>(top + 0x10));
            W8(OAMBuffer::YDisp(1) + o, static_cast<uint8_t>(top + 0x18));
        }
        // CODE_20BF16
        const uint8_t column = static_cast<uint8_t>(R8(0x0F) + R8(kDATA_20BE75 + static_cast<uint32_t>(y)));
        for (uint32_t k : {0u, 1u, 6u, 7u}) {
            W8(OAMBuffer::XDisp(k) + o, column);
            W8(OAMTileSizeBuffer::Slot(k) + (o >> 2), 0x00);
        }
        o += 8;
        W8(0x00, static_cast<uint8_t>(R8(0x00) + 1));
    }
    o = base;
    if (R8(0x0D) & 0x40) {
        // Facing left: swap the outer columns' tiles, pull the middle
        // column's pair left, swap the tops too.
        auto swap = [this, o](uint32_t a, uint32_t b) {
            const uint8_t t = R8(OAMBuffer::Tile(a) + o);
            W8(OAMBuffer::Tile(a) + o, R8(OAMBuffer::Tile(b) + o));
            W8(OAMBuffer::Tile(b) + o, t);
        };
        swap(0, 2);
        swap(1, 3);
        const uint8_t shifted = static_cast<uint8_t>(R8(OAMBuffer::XDisp(4) + o) + 0xE8);
        for (uint32_t k : {4u, 5u, 0xAu, 0xBu}) {
            W8(OAMBuffer::XDisp(k) + o, shifted);
        }
        swap(6, 8);
        swap(7, 9);
    }
    // CODE_20BF9A: when the pose's two middle tiles are the same graphics,
    // the right column mirrors the left.
    const uint32_t pointer = R8(kSpriteIndex) != 0 ? 0x0C : 0x00;
    if (R16(0x0226 + pointer) == R16(0x0228 + pointer)) {
        const uint8_t left = static_cast<uint8_t>(R8(OAMBuffer::Prop(6) + o) & 0xBF);
        for (uint32_t k : {0u, 1u, 6u, 7u}) {
            W8(OAMBuffer::Prop(k) + o, left);
        }
        for (uint32_t k : {2u, 3u, 8u, 9u}) {
            W8(OAMBuffer::Prop(k) + o, static_cast<uint8_t>(left | 0x40));
        }
    }
    // CODE_20BFD0: the kick's foot.
    const uint8_t who = R8(kSpriteIndex);
    if (R8(kPose + who) == 0x0D) {
        W8(OAMBuffer::YDisp(4) + o, R8(OAMBuffer::YDisp(0) + o));
        W8(OAMBuffer::YDisp(5) + o, R8(OAMBuffer::YDisp(1) + o));
        const uint8_t dx = R8(0x0D) != 0 ? 0x10 : 0xF8;
        const uint8_t footX = static_cast<uint8_t>(dx + R8(OAMBuffer::XDisp(6) + o));
        W8(OAMBuffer::XDisp(4) + o, footX);
        W8(OAMBuffer::XDisp(5) + o, footX);
        W8(OAMBuffer::Tile(4) + o, R8(kDATA_20BE86 + who));
        W8(OAMBuffer::Tile(5) + o, static_cast<uint8_t>(R8(kDATA_20BE86 + who) + 1));
        W8(OAMBuffer::Prop(4) + o, R8(OAMBuffer::Prop(6) + o));
        W8(OAMBuffer::Prop(5) + o, R8(OAMBuffer::Prop(6) + o));
    }
}

// --- the six title sprites: CODE_20C0E4 ($20C0E7) ----------------------------------------------

void Game::TitleSpritesMain_CODE_20C0E4() {
    for (int ix = 5; ix >= 0; --ix) {
        const uint8_t x = static_cast<uint8_t>(ix);
        const uint8_t state = R8(kSpriteState + x);
        if (state == 1) {
            TitleSpriteInit_CODE_20C109(x);
        } else if (state != 0) {
            TitleSpriteMain_CODE_20C13D(x);
        }
        // CODE_20C0F7
        if (R8(kSpriteTimer + x) != 0) {
            W8(kSpriteTimer + x, static_cast<uint8_t>(R8(kSpriteTimer + x) - 1));
        }
    }
}

void Game::TitleSpriteInit_CODE_20C109(uint8_t x) {
    // CODE_20C109 ($20C10C).
    const uint32_t s = static_cast<uint32_t>(x) + 2; // the sprite's index in the shared arrays
    W8(kXLo + s, R8(kDATA_20C103 + x));
    W8(kYLo + s, 0x00);
    W8(kXSpeed + s, 0x00);
    W8(kYSpeed + s, 0x00);
    W8(kSpriteState + x, static_cast<uint8_t>(R8(kSpriteState + x) + 1));
    ExecutePtrAbsoluteScratch(kDATA_20C11C, x);
    if (x == 2) {
        // CODE_20C128: the leaf floats.
        W8(kXSpeed + s, 0x00);
        W8(kSpriteAux + x, 0x00);
        W8(kSpriteTimer + x, 0x10);
        W8(kYSpeed + s, 0x04);
    } else if (x == 3) {
        W8(kSpriteAux + x, 0xB9); // CODE_20C137
    }
}

bool Game::TitleSpriteFall_CODE_20C3AF(uint8_t x) {
    // CODE_20C3AF ($20C3B2): gravity 4, move, and land on the floor at $B0.
    // The ROM returns the Z flag of the `CMP #$B0` -- true = landed.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    W8(kYSpeed + s, static_cast<uint8_t>(R8(kYSpeed + s) + 0x04));
    TitleSpriteMoveY_CODE_20C505(x);
    MoveObject_CODE_20BCDC(static_cast<uint8_t>(s)); // CODE_20C4FD
    const uint8_t row = static_cast<uint8_t>(R8(kYLo + s) & 0xF0);
    if (row != 0xB0) {
        return false;
    }
    W8(kYLo + s, row);
    return true;
}

void Game::TitleSpriteMoveY_CODE_20C505(uint8_t x) {
    // CODE_20C505 ($20C508): fall at most $60, then the Y mover.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    const uint8_t speed = R8(kYSpeed + s);
    if (!Minus(speed) && !CmpMinus(speed, 0x60)) {
        W8(kYSpeed + s, 0x60);
    }
    MoveObject_CODE_20BCDC(static_cast<uint8_t>(s + 8));
}

void Game::TitleSpriteKillIfOffscreen_CODE_20C3CB(uint8_t x) {
    // CODE_20C3CB ($20C3CE): a sprite more than a screen's width off stops.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    const uint8_t hi = R8(kXHi + s);
    if (hi == 0) {
        return;
    }
    const uint32_t k = Minus(hi) ? 1 : 0;
    const unsigned lo = R8(kXLo + s) + R8(kDATA_20C3C7 + k);
    if (static_cast<uint8_t>(hi + R8(kDATA_20C3C9 + k) + (lo >> 8)) != 0) {
        W8(kSpriteState + x, 0x00);
    }
}

void Game::TitleSpriteAnimate_CODE_20C33F(uint8_t x) {
    // CODE_20C33F ($20C342): the walk frame and flip from the frame counter
    // while moving (not while Mario shrinks), then draw.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    if (R8(kXSpeed + s) != 0 && R8(kShrink) == 0) {
        const uint8_t a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x06);
        W8(kSpriteFrame + x, static_cast<uint8_t>(a >> 1));
        W8(kSpriteProps + x, static_cast<uint8_t>((a & 0x04) << 4));
    }
    TitleSpriteDraw_CODE_20C415(x);
}

void Game::TitleSpriteMain_CODE_20C13D(uint8_t x) {
    // CODE_20C13D ($20C140): DATA_20C142, by sprite.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    ExecutePtrAbsoluteScratch(kDATA_20C142, x);
    switch (x) {
        case 0: // CODE_20C14E: bounces off to the right
            if (TitleSpriteFall_CODE_20C3AF(x)) {
                W8(kXSpeed + s, 0x20);
                W8(kYSpeed + s, 0xB0);
            }
            TitleSpriteDraw_CODE_20C415(x);
            TitleSpriteKillIfOffscreen_CODE_20C3CB(x);
            return;
        case 1: // CODE_20C161: walks left once it lands
            if (TitleSpriteFall_CODE_20C3AF(x)) {
                W8(kXSpeed + s, 0xF0);
            }
            TitleSpriteDraw_CODE_20C415(x);
            TitleSpriteKillIfOffscreen_CODE_20C3CB(x);
            return;
        case 2: TitleSpriteLeaf_CODE_20C177(x); return;
        case 3: TitleSpriteGoomba_CODE_20C1DA(x); return;
        case 4: TitleSpriteBuzzy_CODE_20C226(x); return;
        default: TitleSpriteShell_CODE_20C270(x); return;
    }
}

void Game::TitleSpriteLeaf_CODE_20C177(uint8_t x) {
    // CODE_20C177 ($20C17A): the super leaf -- a rise, then swinging down;
    // at row $50 it disappears and Mario turns raccoon.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    bool sway = true;
    if (R8(kSpriteTimer + x) != 0) {
        TitleSpriteMoveY_CODE_20C505(x);
        W8(kYSpeed + s, static_cast<uint8_t>(R8(kYSpeed + s) + 1));
        if (R8(kYSpeed + s) != 0) {
            sway = false; // BNE CODE_20C1B4
        } else {
            W8(kSpriteTimer + x, 0x00);
        }
    }
    if (sway) {
        // CODE_20C18B
        uint32_t y = R8(kSpriteAux + x) & 0x01;
        const uint8_t speed = static_cast<uint8_t>(R8(kDATA_20C170 + y) + R8(kXSpeed + s));
        W8(kXSpeed + s, speed);
        if (speed == R8(kDATA_20C172 + y)) {
            W8(kSpriteAux + x, static_cast<uint8_t>(R8(kSpriteAux + x) + 1));
        }
        if (Minus(R8(kXSpeed + s))) {
            ++y;
        }
        W8(kYSpeed + s, static_cast<uint8_t>(R8(kDATA_20C174 + y) + 0x06));
        MoveObject_CODE_20BCDC(static_cast<uint8_t>(s)); // CODE_20C4FD
        TitleSpriteMoveY_CODE_20C505(x);
    }
    // CODE_20C1B4
    const uint8_t xs = R8(kXSpeed + s);
    if (xs != 0) {
        W8(kSpriteProps + x, Minus(xs) ? 0x00 : 0x40);
    }
    TitleSpriteDraw_CODE_20C415(x);
    if ((R8(kYLo + s) & 0xF0) == 0x50) {
        W8(kSpriteState + x, 0x00);
        W8(kPoofTimer, 0x13);
        W8(kGfxSet, 0x02);
    }
}

void Game::TitleSpriteGoomba_CODE_20C1DA(uint8_t x) {
    // CODE_20C1DA ($20C1DD): the Goomba walks in and gets flattened.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    if (!TitleSpriteFall_CODE_20C3AF(x)) {
        // CODE_20C21A
        W8(kSpriteProps + x, static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x08) << 3));
        TitleSpriteDraw_CODE_20C415(x);
        return;
    }
    if (R8(kSpriteAux + x) != 0) {
        W8(kSpriteAux + x, static_cast<uint8_t>(R8(kSpriteAux + x) - 1));
        TitleSpriteDraw_CODE_20C415(x);
        return;
    }
    // CODE_20C1EA
    if (R8(kXLo + s) >= 0x30) {
        W8(kXSpeed + s, 0xF8); // CODE_20C216
        W8(kSpriteProps + x, static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x08) << 3));
        TitleSpriteDraw_CODE_20C415(x);
        return;
    }
    uint8_t a = R8(kSpriteTimer + x);
    if (a == 0) {
        a = 0x10;
        W8(kSpriteTimer + x, a);
    }
    if (a == 0x01) {
        W8(kSpriteState + x, 0x00);
    }
    if (R8(kXSpeed + s) != 0) {
        W8(kXSpeed + s, 0x00);
        W8(kYSpeed, 0xD0); // Mario bounces off it
    }
    W8(kSpriteFrame + x, 0x01);
    TitleSpriteDraw_CODE_20C415(x);
}

void Game::TitleSpriteBuzzy_CODE_20C226(uint8_t x) {
    // CODE_20C226 ($20C229): lands, then hops away upside down once sprite
    // 5 (the shell) comes within $10.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    if (R8(kSpriteAux + x) == 0) {
        if (static_cast<uint8_t>(R8(kXLo + s) - R8(kXLo + 2 + 5)) >= 0x10) {
            // CODE_20C25D: bounce, losing $20 of speed each landing.
            if (TitleSpriteFall_CODE_20C3AF(x)) {
                const uint8_t speed = R8(kYSpeed + s);
                W8(kYSpeed + s, speed > 0x20 ? static_cast<uint8_t>(0x20 - speed) : 0x00);
            }
            TitleSpriteDraw_CODE_20C415(x);
            return;
        }
        W8(kSpriteAux + x, static_cast<uint8_t>(R8(kSpriteAux + x) + 1));
    }
    // CODE_20C237
    if (R8(kXSpeed + s) == 0) {
        W8(kXSpeed + s, 0x10);
        W8(kYSpeed + s, 0xC0);
        W8(kSpriteProps + x, 0x80);
    }
    W8(kYSpeed + s, static_cast<uint8_t>(R8(kYSpeed + s) + 0x04));
    MoveObject_CODE_20BCDC(static_cast<uint8_t>(s));
    TitleSpriteMoveY_CODE_20C505(x);
    if (R8(kYHi + s) != 0) {
        W8(kSpriteState + x, 0x00);
        return;
    }
    TitleSpriteDraw_CODE_20C415(x);
}

void Game::TitleSpriteShell_CODE_20C270(uint8_t x) {
    // CODE_20C270 ($20C273): the Koopa shell, by its own state 2-6 --
    // lands, kicked by Mario, picked up by Luigi, then by Mario, sent off,
    // and back to hit Mario (who shrinks).
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    const uint8_t state = R8(kSpriteState + x);
    ExecutePtrAbsoluteScratch(kDATA_20C279, static_cast<uint8_t>(state - 2));
    switch (state) {
        case 2: // CODE_20C283
            if (TitleSpriteFall_CODE_20C3AF(x)) {
                W8(kSpriteState + x, static_cast<uint8_t>(state + 1));
                W8(kXSpeed + s, 0x00);
            } else if (R8(kYLo + s) >= 0x90 && R8(kXSpeed + s) == 0) {
                W8(kXSpeed + s, 0xE8);
                W8(kYSpeed + s, 0xE8);
                W8(kBonked, 0x10);
            }
            TitleSpriteAnimate_CODE_20C33F(x);
            return;
        case 3: // CODE_20C2A5
            TitleSpriteFall_CODE_20C3AF(x);
            if (R8(kPressed) & 0x10) {
                W8(kKick, 0x0A);
                W8(kXSpeed + s, 0x30);
            }
            if (R8(kXHi + s) != 0) {
                W8(kXSpeed + s, 0x00);
            }
            if (R8(kCarrying + 1) != 0) {
                W8(kSpriteState + x, static_cast<uint8_t>(state + 1));
            }
            TitleSpriteAnimate_CODE_20C33F(x);
            return;
        case 4: // CODE_20C2C7
            if (R8(kCarrying + 1) != 0) {
                W8(kXSpeed + s, 0xD0);
                TitleSpriteCarried_CODE_20C36C(x, 1);
                return;
            }
            TitleSpriteFall_CODE_20C3AF(x);
            if (R8(kXLo + s) < 0x38 && R8(kXSpeed + s) != 0) {
                W8(kXSpeed + s, 0x00);
                W8(kYSpeed, 0xD0);
            }
            if (R8(kCarrying) != 0) {
                W8(kSpriteState + x, static_cast<uint8_t>(state + 1));
            }
            TitleSpriteAnimate_CODE_20C33F(x);
            return;
        case 5: // CODE_20C2F0
            if (R8(kCarrying) != 0) {
                TitleSpriteCarried_CODE_20C36C(x, 0);
                return;
            }
            TitleSpriteFall_CODE_20C3AF(x);
            W8(kXSpeed + s, 0x30);
            if (R8(kXHi + s) != 0) {
                W8(kXHi + s, 0xFF);
                W8(kXLo + s, 0xF0);
                W8(kSpriteTimer + x, 0x30);
                W8(kSpriteState + x, static_cast<uint8_t>(state + 1));
                return;
            }
            TitleSpriteAnimate_CODE_20C33F(x);
            return;
        case 6: // CODE_20C317
            if (R8(kSpriteTimer + x) != 0) {
                return;
            }
            if (R8(kShrink) == 0) {
                TitleSpriteFall_CODE_20C3AF(x);
                if (R8(kXHi + s) == 0 && R8(kGfxSet) != 0 &&
                    static_cast<uint8_t>(R8(kXLo) - R8(kXLo + s)) < 0x10) {
                    W8(kShrink, 0x2C);
                }
            }
            TitleSpriteKillIfOffscreen_CODE_20C3CB(x);
            TitleSpriteAnimate_CODE_20C33F(x);
            return;
        default:
            // SMB3_ExecutePtr indexes past its five entries; the title never
            // gets here.
            return;
    }
}

void Game::TitleSpriteCarried_CODE_20C36C(uint8_t x, uint8_t carrier) {
    // CODE_20C36C ($20C36F): the shell in a brother's hands, swinging with
    // his turn (DATA_20C35C by his bonk timer, +8 when facing left -- read
    // past the table's 16 entries at the top of the turn). While turning it
    // is drawn from OAM offset 0.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    W8(kXLo + s, R8(kXLo + carrier));
    W8(kXHi + s, R8(kXHi + carrier));
    W8(kYLo + s, static_cast<uint8_t>(R8(kYLo + carrier) + 0x0D));
    const bool facingLeft = R8(kProps + carrier) != 0; // `PHP` after LDA, `PLP` after the next
    const uint8_t bonk = R8(kBonked + carrier);
    uint8_t index = bonk;
    if (facingLeft) {
        index = static_cast<uint8_t>(bonk + 0x08);
    }
    W8(0x0F, x);
    const uint8_t swing = R8(kDATA_20C35C + index);
    if (Minus(swing)) {
        W8(kXHi + s, static_cast<uint8_t>(R8(kXHi + s) - 1));
    }
    const unsigned lo = swing + R8(kXLo + s);
    W8(kXLo + s, static_cast<uint8_t>(lo));
    if (lo > 0xFF) {
        W8(kXHi + s, static_cast<uint8_t>(R8(kXHi + s) + 1));
    }
    if (bonk != 0) {
        TitleSpriteDrawAt_CODE_20C419(x, 0x00);
    } else {
        TitleSpriteDraw_CODE_20C415(x);
    }
}

void Game::TitleSpriteDraw_CODE_20C415(uint8_t x) {
    TitleSpriteDrawAt_CODE_20C419(x, R8(kDATA_20C409 + x));
}

void Game::TitleSpriteDrawAt_CODE_20C419(uint8_t x, uint8_t oam) {
    // CODE_20C419 ($20C41C): a 16x16 title sprite from four 8x8 tiles at
    // OAM entry $40 + oam/4, flipped by its properties; nothing below $E8.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    W8(0x02, static_cast<uint8_t>(R8(kDATA_20C40F + x) << 1));
    const uint8_t pair = static_cast<uint8_t>((R8(kSpriteFrame + x) << 1) + R8(kDATA_20C403 + x));
    W8(0x00, R8(kDATA_20C3EF + pair));
    W8(0x01, R8(kDATA_20C3EF + static_cast<uint8_t>(pair + 1)));
    const uint32_t y = oam;
    const uint8_t top = R8(kYLo + s);
    if (top >= 0xE8) {
        return;
    }
    W8(OAMBuffer::YDisp(0x40) + y, top);
    W8(OAMBuffer::YDisp(0x41) + y, top);
    W8(OAMBuffer::YDisp(0x42) + y, static_cast<uint8_t>(top + 0x08));
    W8(OAMBuffer::YDisp(0x43) + y, static_cast<uint8_t>(top + 0x08));
    const uint8_t left = R8(kXLo + s);
    W8(OAMBuffer::XDisp(0x40) + y, left);
    W8(OAMBuffer::XDisp(0x42) + y, left);
    W8(OAMBuffer::XDisp(0x41) + y, static_cast<uint8_t>(left + 0x08));
    W8(OAMBuffer::XDisp(0x43) + y, static_cast<uint8_t>(left + 0x08));
    const uint8_t props = static_cast<uint8_t>(R8(0x02) | R8(kSpriteProps + x) | 0x30);
    for (uint32_t k = 0x40; k <= 0x43; ++k) {
        W8(OAMBuffer::Prop(k) + y, props);
    }
    const uint8_t a = R8(0x00), b = R8(0x01);
    W8(OAMBuffer::Tile(0x40) + y, a);
    W8(OAMBuffer::Tile(0x42) + y, static_cast<uint8_t>(a + 1));
    W8(OAMBuffer::Tile(0x41) + y, b);
    W8(OAMBuffer::Tile(0x43) + y, static_cast<uint8_t>(b + 1));
    if (R8(kSpriteProps + x) != 0) {
        W8(OAMBuffer::Tile(0x40) + y, b);
        W8(OAMBuffer::Tile(0x42) + y, static_cast<uint8_t>(b + 1));
        W8(OAMBuffer::Tile(0x41) + y, a);
        W8(OAMBuffer::Tile(0x43) + y, static_cast<uint8_t>(a + 1));
    }
    if (R8(kSpriteProps + x) & 0x80) {
        W8(OAMBuffer::Tile(0x42) + y, b);
        W8(OAMBuffer::Tile(0x40) + y, static_cast<uint8_t>(b + 1));
        W8(OAMBuffer::Tile(0x43) + y, a);
        W8(OAMBuffer::Tile(0x41) + y, static_cast<uint8_t>(a + 1));
    }
    if (a == b) {
        // A symmetric sprite: the right half mirrors the left.
        const uint8_t p = static_cast<uint8_t>(R8(OAMBuffer::Prop(0x40) + y) & 0xBF);
        W8(OAMBuffer::Prop(0x40) + y, p);
        W8(OAMBuffer::Prop(0x42) + y, p);
        W8(OAMBuffer::Prop(0x41) + y, static_cast<uint8_t>(p | 0x40));
        W8(OAMBuffer::Prop(0x43) + y, static_cast<uint8_t>(p | 0x40));
    }
    TitleSpriteSizes_CODE_20C4CD(x, y);
}

void Game::TitleSpriteSizes_CODE_20C4CD(uint8_t x, uint32_t y) {
    // CODE_20C4CD ($20C4D0): each column's X high bit into the size buffer
    // ($D8 left, $D9 right).
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    W8(0xD8, 0x00);
    W8(0xD9, 0x00);
    const uint8_t hi = R8(kXHi + s);
    if (hi != 0) {
        W8(0xD8, static_cast<uint8_t>(R8(0xD8) + 1));
    }
    const unsigned lo = R8(kXLo + s) + 0x08;
    if (static_cast<uint8_t>(hi + (lo >> 8)) != 0) {
        W8(0xD9, static_cast<uint8_t>(R8(0xD9) + 1));
    }
    const uint32_t slot = y >> 2;
    W8(OAMTileSizeBuffer::Slot(0x40) + slot, static_cast<uint8_t>(R8(0xD8) & 0x01));
    W8(OAMTileSizeBuffer::Slot(0x42) + slot, static_cast<uint8_t>(R8(0xD8) & 0x01));
    W8(OAMTileSizeBuffer::Slot(0x41) + slot, static_cast<uint8_t>(R8(0xD9) & 0x01));
    W8(OAMTileSizeBuffer::Slot(0x43) + slot, static_cast<uint8_t>(R8(0xD9) & 0x01));
}

// --- the menu's walking enemies: CODE_20C565 ($20C568) -------------------------------------

void Game::MenuEnemy_CODE_20C565(uint8_t x) {
    // A stack of three enemies walking along the bottom of the menu; when
    // one passes DATA_20C54F's X, the next starts.
    const uint32_t s = static_cast<uint32_t>(x) + 2;
    MoveObject_CODE_20BCDC(static_cast<uint8_t>(s)); // CODE_20C4FD
    TitleSpriteKillIfOffscreen_CODE_20C3CB(x);
    if (R8(kXHi + s) == 0) {
        const uint8_t start = R8(kDATA_20C54F + x);
        if (start != 0 && start < R8(kXLo + s)) {
            if (R8(kSpriteState + x + 1) == 0) {
                W8(kSpriteState + x + 1, static_cast<uint8_t>(R8(kSpriteState + x + 1) + 1));
            }
        }
    }
    // CODE_20C581: the walk frame, twice as fast for sprite 3.
    uint8_t frame = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) >> 2);
    if (x != 3) {
        frame = static_cast<uint8_t>(frame >> 1);
    }
    frame = (frame & 0x01) ? 0x03 : 0x00;
    W8(kSpriteFrame + x, frame);
    W8(0x02, x);
    W8(0x00, R8(kXLo + s));
    W8(0x01, R8(kSpriteFrame + x));
    uint32_t y = R8(kDATA_20C519 + x);
    for (int k = 2; k >= 0; --k) {
        const uint32_t uk = static_cast<uint32_t>(k);
        const uint8_t top = static_cast<uint8_t>(0xBA + R8(kDATA_20C54C + uk)); // `LDA.b #$BA`
        W8(OAMBuffer::YDisp(0x40) + y, top);
        W8(OAMBuffer::YDisp(0x41) + y, top);
        W8(OAMBuffer::YDisp(0x42) + y, static_cast<uint8_t>(top + 0x08));
        W8(OAMBuffer::YDisp(0x43) + y, static_cast<uint8_t>(top + 0x08));
        const uint8_t t = static_cast<uint8_t>(uk + R8(0x01));
        W8(OAMBuffer::Tile(0x40) + y, R8(kDATA_20C559 + t));
        W8(OAMBuffer::Tile(0x42) + y, static_cast<uint8_t>(R8(kDATA_20C559 + t) + 1));
        W8(OAMBuffer::Tile(0x41) + y, R8(kDATA_20C55F + t));
        W8(OAMBuffer::Tile(0x43) + y, static_cast<uint8_t>(R8(kDATA_20C55F + t) + 1));
        TitleSpriteSizes_CODE_20C4CD(R8(0x02), y);
        const uint8_t leftProps = static_cast<uint8_t>(R8(kDATA_20C553 + uk) | 0x20);
        const uint8_t rightProps = static_cast<uint8_t>(R8(kDATA_20C556 + uk) | 0x20);
        W8(OAMBuffer::Prop(0x40) + y, leftProps);
        W8(OAMBuffer::Prop(0x42) + y, leftProps);
        W8(OAMBuffer::Prop(0x41) + y, rightProps);
        W8(OAMBuffer::Prop(0x43) + y, rightProps);
        W8(OAMBuffer::XDisp(0x40) + y, R8(0x00));
        W8(OAMBuffer::XDisp(0x42) + y, R8(0x00));
        W8(OAMBuffer::XDisp(0x41) + y, static_cast<uint8_t>(R8(0x00) + 0x08));
        W8(OAMBuffer::XDisp(0x43) + y, static_cast<uint8_t>(R8(0x00) + 0x08));
        y += 0x10;
    }
}

} // namespace Games::SMB3
