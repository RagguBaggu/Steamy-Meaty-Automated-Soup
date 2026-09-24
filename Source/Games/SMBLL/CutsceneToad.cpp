// CODE_00D626 ($00D626-$00E528) and everything under it: the second half
// of CODE_00D57A -- Toad breaking out of the bag at the end of a castle,
// and the little scene he puts on once he is out. M4 Unit 5.
//
// SMBLL's copy of SMB1's CODE_04EE26 is byte-identical once relocated:
// SMB1's bank-$04 code moved $1800 lower into bank $00, where 128 of the
// 146 differing bytes are that in-bank shift and the other 18 are six
// `JSL $03C187` becoming `JSL $0DBF7A` (UpdateYPosition in each game).
// So this file is SMB1's CutsceneToad.cpp -- audited against SMB1's
// listing first (docs/SMB1_AUDIT_LOG.md) -- relabelled, with one value
// changed: the `$02` world 6's fall clamp reads is SMBLL's VBlank leftover,
// $0F, where SMB1's is $03. The dispatch covers all 13 worlds; worlds 8
// and D (indices 7 and 12) never reach it, being Peach's.
//
// Up to this point Cutscene.cpp's DrawToadAndRelatedSprites has only
// been rustling the bag. The frame $0F7E (the popped-out flag) goes
// non-zero, control comes here instead and stays here for the
// rest of the cutscene.
//
// The shape is one dispatch on the world (DATA_00D645, 13 entries over
// seven distinct scenes) plus a chassis every scene calls into:
//
//   CODE_00E3A4   one-time setup, keyed on $0B9C: the "pop" sound, the
//                 player's forced on-screen Y, a wipe of $0B9C-$0BBE and
//                 a second per-world dispatch (DATA_00E3E4) that gives
//                 Toad his first upward speed.
//   CODE_00E27B   the bag itself coming apart, four states $08 frames
//                 apart. Scenes 1-6 run it every frame; world 7 does not
//                 (it reuses $0F7F as its own long ramp instead).
//   CODE_00E1FC   the three tiles one Toad is drawn from, posed by an
//                 index into DATA_00E24B/DATA_00E263.
//   CODE_00E529   step the player down toward where he will stand.
//   CODE_00E1D5   the shared tail: park the player once he is down.
//
// Each scene then draws itself, and the seven of them share almost
// nothing beyond that.
//
// CODE_00DEA4 is *dead code* -- nothing in the disassembly
// calls it (it reads like an earlier take on world 6's CODE_00DEF9), so
// it is deliberately not translated, as in SMB1's port.
//
// Hand-translated from SMBLL/Routine_Macros_SMBLL.asm, USA arms only.

#include "Games/SMBLL/Game.h"

#include <cstdint>

#include "Core/Bus.h"
#include "Games/SMBLL/Constants.h"

namespace Games::SMBLL {
namespace {

bool IsNegative(uint8_t value) { return (value & 0x80) != 0; }

// The sprite half of the OAM buffer. `SMB1_OAMBuffer[$40+n].Field,y`
// assembles to OAMBuffer + $40*4 + n*4 + field + y, where `y` is always
// a byte offset the scene carries around (its "band"), not an entry.
constexpr uint32_t kSpriteOAMBase = kOAMBuffer + 0x40 * 4;
constexpr uint32_t kSpriteOAMSizeBase = kOAMTileSizeBuffer + 0x40 * 4;
constexpr uint8_t kX = 0, kY = 1, kTile = 2, kProp = 3;

constexpr uint32_t Oam(uint8_t entry, uint8_t field, uint8_t band = 0) {
    return kSpriteOAMBase + entry * 4u + field + band;
}
constexpr uint32_t OamSize(uint8_t entry, uint8_t band = 0) {
    return kSpriteOAMSizeBase + entry * 4u + band;
}

// The scene's own RAM. $0B9C is the only one of these with a name in
// RAM_Map_SMB1.asm (RAM_SMB1_Cutscene_ToadHasBeenInitializedFlag, which
// doubles as a small counter); the rest are the block CODE_00E3A4 wipes,
// reused differently by each scene, so the names below are this port's.
constexpr uint16_t kToadBand = 0x0B9D;       // 0 or 1: which DATA_00D65F band to draw into
constexpr uint16_t kToadPose = 0x0B9E;       // index into DATA_00E24B (world 5: a Y speed)
constexpr uint16_t kToadTimer = 0x0B9F;      // per-scene counter
constexpr uint16_t kToadPhase = 0x0BA0;      // per-scene second counter
constexpr uint16_t kToadHold = 0x0BA1;       // world 4's pause before the stack poses
constexpr uint16_t kToadSoundFlag = 0x0BA4;  // "the jump sound has been played" (and which)
constexpr uint16_t kToadLandTimer = 0x0BA6;  // counts down before the player is parked
constexpr uint16_t kToadLandedFlag = 0x0BA7; // "the player has been parked"
// Three 4-byte tables with two lives each: world 4 stacks four Toads,
// world 5 scatters four sparkles.
constexpr uint16_t kToadTableX = 0x0BB0;     // w4: each Toad's X;  w5: each sparkle's X
constexpr uint16_t kToadTableY = 0x0BB4;     // w4: $0BB4 alone is "the stack is up"; w5: sparkle Y
constexpr uint16_t kToadTableState = 0x0BB8; // w4: per-Toad pose bias; w5: sparkle age
// $021D is normal-sprite slot 3's XPosLo, free during the cutscene (the
// same trick RAM_SMB1_Cutscene_MaxXPosHi plays with slots 0 and 1);
// world 3 keeps how far its two outer Toads have spread there.
constexpr uint16_t kWorld3ArmSpread = 0x021D;
// $03CE: the forced player pose that SMB1_DrawPlayer honours
// while it is non-zero -- the same byte the castle walk (CODE_0FD2CD)
// drives.
constexpr uint16_t kForcedPlayerPose = 0x03CE;

// ---- bank $04 tables, at their label addresses (every one byte-checked
// against rom/; bank $04 is unshifted here) ----

// DATA_00D645 and DATA_00E3E4 are the two 13-entry pointer tables, and
// they pair scene-with-init all the way down, so one index serves both.
constexpr uint8_t kToadSceneByWorld[13] = {0, 1, 2, 3, 4, 5, 6, 0, 0, 4, 5, 6, 0};
// DATA_00D65F: the OAM byte offset each band starts at.
constexpr uint8_t kToadBandOffset[2] = {0x90, 0x00};
// DATA_00E24B / DATA_00E263: eight poses, three (tile, property) each.
constexpr uint8_t kToadPoseTiles[24] = {
    0xB6, 0xB6, 0xC9, 0xB7, 0xB7, 0xCB, 0xB8, 0xB9, 0xEC, 0xB9, 0xB8, 0xEC,
    0xE3, 0xE2, 0xE4, 0xF3, 0xF2, 0xE6, 0xE2, 0xE3, 0xE4, 0xF2, 0xF3, 0xE6,
};
constexpr uint8_t kToadPoseProps[24] = {
    0x2D, 0x6D, 0x2D, 0x2D, 0x6D, 0x2D, 0x2D, 0x2D, 0x2D, 0x6D, 0x6D, 0x6D,
    0x6D, 0x6D, 0x6D, 0x6D, 0x6D, 0x6D, 0x2D, 0x2D, 0x2D, 0x2D, 0x2D, 0x2D,
};
// DATA_00DB88 / DATA_00DB7A: world 4's banner picks one of seven "which
// planks are still 16x16" routines by a threshold on $0B9F.
constexpr uint8_t kWorld4BannerThresholds[7] = {0x40, 0x48, 0x58, 0x60, 0x70, 0x78, 0xBF};
// DATA_00DB8F: the banner's nine (YDisp, tile) pairs.
constexpr uint8_t kWorld4BannerTiles[18] = {
    0x97, 0xEA, 0xA2, 0xEA, 0xAD, 0xEA, 0xB8, 0xB6, 0xB8,
    0xB6, 0xC0, 0xC9, 0xB3, 0xEA, 0xA8, 0xEA, 0x9D, 0xEA,
};
// DATA_00DD82: world 5's sparkle tile, by age>>3.
constexpr uint8_t kWorld5SparkleTiles[4] = {0xF5, 0xE4, 0xF4, 0xE5};
// DATA_00DDDA / DATA_00DDEA: world 5's spin, four frames of four tiles.
constexpr uint8_t kWorld5SpinTiles[16] = {
    0xCE, 0xCE, 0xEE, 0xEE, 0xE0, 0xE2, 0xE0, 0xE2,
    0xEE, 0xEE, 0xCE, 0xCE, 0xE2, 0xE0, 0xE2, 0xE0,
};
constexpr uint8_t kWorld5SpinProps[16] = {
    0x2D, 0x4D, 0x2D, 0x4D, 0x2D, 0x2D, 0xAD, 0xAD,
    0xAD, 0xCD, 0xAD, 0xCD, 0x4D, 0x4D, 0xCD, 0xCD,
};
// DATA_00E1B5: world 7's two lead OAM entries, four phases of eight
// bytes (two whole entries: X, Y, tile, property each).
constexpr uint8_t kWorld7LeadOAM[32] = {
    0x98, 0xC0, 0xE4, 0x2D, 0x90, 0xC0, 0xA1, 0x2D,
    0x99, 0xBF, 0xE4, 0x2D, 0x90, 0xC0, 0xA1, 0x2D,
    0x9B, 0xBF, 0xE2, 0x2D, 0x90, 0xC0, 0xE0, 0x2D,
    0x90, 0xC0, 0xE0, 0x2D, 0x90, 0xC0, 0xE0, 0x2D,
};

} // namespace

// ---------------------------------------------------------------------------
// The shared chassis
// ---------------------------------------------------------------------------

// CODE_00E566: the jump sound, once per scene. $0BA4 doubles as the
// "already played" flag and (world 6) as a record of what was played.
void Game::ToadJumpSoundOnce() {
    if (ReadRam(kToadSoundFlag) != 0) {
        return;
    }
    soundCh2_ = kSound0061_Jump;
    WriteRam(kToadSoundFlag, kSound0061_Jump);
}

// CODE_00E529: walk the player's forced on-screen Y down toward where he
// will stand, $08 at a time, and re-arm the tail's countdown each step.
void Game::StepToadLanding() {
    const uint8_t forced = ReadRam(kForcedPlayerPose);
    if (forced < 0xD0 || (forced & 0x08) == 0) {
        return;
    }
    WriteRam(kForcedPlayerPose, static_cast<uint8_t>(forced - 0x08));
    WriteRam(kToadLandTimer, 0x30);
}

// CODE_00E1D5: every scene's exit. $0BA6 starts at $FF (CODE_00E3A4's
// DEC of a byte it has just zeroed), so nothing happens here until
// CODE_00E529 has set it to $30 at least once; when that runs out the
// player is parked on the ground for good and $03CE stops moving.
void Game::FinishToadScene() {
    const uint8_t landTimer = ReadRam(kToadLandTimer);
    if (landTimer != 0) {
        if (IsNegative(landTimer)) {
            return;
        }
        WriteRam(kToadLandTimer, static_cast<uint8_t>(landTimer - 1));
        return;
    }
    if (ReadRam(kToadLandedFlag) != 0) {
        return;
    }
    WriteRam(kToadLandedFlag, 0x01);
    WriteRam(kForcedPlayerPose, 0xB8);
    if (playerCurrentSize_ == 0) {
        WriteRam(kForcedPlayerPose, 0xC8);
    }
}

// CODE_00E1FC: one Toad -- a 16x16 head pair with an 8x8 body under it
// -- at ($00, $01), posed by `pose`. Only the third entry's size byte is
// written; the two above it keep whatever the scene left there.
void Game::DrawToadPose(uint8_t pose, uint8_t band) {
    scratch02_ = pose; // `STA $02` on entry
    const uint8_t index = static_cast<uint8_t>(pose * 3); // ASL / CLC / ADC $02
    const uint8_t x = scratch00_;
    bus_.Write8(Oam(0x00, kX, band), x);
    bus_.Write8(Oam(0x02, kX, band), x);
    bus_.Write8(Oam(0x01, kX, band), static_cast<uint8_t>(x + 0x08));
    const uint8_t y = scratch01_;
    bus_.Write8(Oam(0x00, kY, band), y);
    bus_.Write8(Oam(0x01, kY, band), y);
    bus_.Write8(Oam(0x02, kY, band), static_cast<uint8_t>(y + 0x08));
    for (uint8_t entry = 0; entry < 3; ++entry) {
        bus_.Write8(Oam(entry, kTile, band), kToadPoseTiles[index + entry]);
        bus_.Write8(Oam(entry, kProp, band), kToadPoseProps[index + entry]);
    }
    bus_.Write8(OamSize(0x02, band), 0x02);
}

// CODE_00E27B: the bag coming apart, one step every eight frames, into
// OAM entries $56 and $58/$59/$5C/$5D. $0F7D and $0F7F are the rustling
// bag's own two bytes, reused here as a down-counter and a phase.
void Game::AdvanceBagBreakout() {
    cutsceneRustlingBagFrame_ = static_cast<uint8_t>(cutsceneRustlingBagFrame_ - 1);
    if (IsNegative(cutsceneRustlingBagFrame_)) {
        cutsceneToadBreakoutTimer_ = static_cast<uint8_t>(cutsceneToadBreakoutTimer_ + 1);
        cutsceneRustlingBagFrame_ = 0x07;
    }
    uint8_t phase = cutsceneToadBreakoutTimer_;
    if (phase >= 0x03) {
        phase = 0x03;
        cutsceneToadBreakoutTimer_ = 0x03;
    }

    // DATA_00E2A7. State 3 is the tail of state 2, so it draws the lower
    // pair without the knot above it. The dispatch leaves the state's
    // routine address in $00/$01.
    // SMBLL's own addresses, SMB1's $04FAAF... relocated $1800 lower (until
    // 2026-09-24 these were still SMB1's; addrcheck.py).
    static constexpr uint16_t kBagStateRoutine[4] = {0xE2AF, 0xE318, 0xE35E, 0xE377};
    scratch00_ = static_cast<uint8_t>(kBagStateRoutine[phase] & 0xFF);
    scratch01_ = static_cast<uint8_t>(kBagStateRoutine[phase] >> 8);
    if (phase == 0x00) {
        // CODE_00E2AF: the knot still tied, and both halves of the bag.
        bus_.Write8(Oam(0x16, kX), 0x94);
        bus_.Write8(Oam(0x16, kY), 0xBB);
        bus_.Write8(Oam(0x16, kTile), 0xC0);
        bus_.Write8(Oam(0x16, kProp), 0x2D);
        bus_.Write8(OamSize(0x16), 0x02);
        bus_.Write8(Oam(0x18, kX), 0x88);
        bus_.Write8(Oam(0x1C, kX), 0x88);
        bus_.Write8(Oam(0x19, kX), 0x90);
        bus_.Write8(Oam(0x1D, kX), 0x90);
        bus_.Write8(Oam(0x1C, kY), 0xC0);
        bus_.Write8(Oam(0x1D, kY), 0xC0);
        bus_.Write8(Oam(0x1C, kTile), 0x9C);
        bus_.Write8(Oam(0x1D, kTile), 0x9D);
        bus_.Write8(Oam(0x18, kY), 0xB8);
        bus_.Write8(Oam(0x19, kY), 0xB8);
        bus_.Write8(Oam(0x18, kTile), 0x8C);
        bus_.Write8(Oam(0x19, kTile), 0x8D);
        for (uint8_t entry : {0x1C, 0x1D, 0x18, 0x19}) {
            bus_.Write8(Oam(entry, kProp), 0x2D);
        }
        for (uint8_t entry : {0x1C, 0x1D, 0x18, 0x19}) {
            bus_.Write8(OamSize(entry), 0x02);
        }
        return;
    }
    if (phase == 0x01) {
        // CODE_00E318: the knot half undone, the top half gone.
        bus_.Write8(Oam(0x16, kX), 0x9A);
        bus_.Write8(Oam(0x16, kY), 0xBE);
        bus_.Write8(Oam(0x16, kTile), 0xC2);
        bus_.Write8(Oam(0x16, kProp), 0x2D);
        bus_.Write8(OamSize(0x16), 0x02);
        bus_.Write8(Oam(0x1C, kX), 0x88);
        bus_.Write8(Oam(0x1D, kX), 0x90);
        bus_.Write8(Oam(0x1C, kY), 0xC0);
        bus_.Write8(Oam(0x1D, kY), 0xC0);
        bus_.Write8(Oam(0x1C, kTile), 0x99);
        bus_.Write8(Oam(0x1D, kTile), 0x9A);
        bus_.Write8(Oam(0x1C, kProp), 0x2D);
        bus_.Write8(Oam(0x1D, kProp), 0x2D);
        bus_.Write8(OamSize(0x1C), 0x02);
        bus_.Write8(OamSize(0x1D), 0x02);
        return;
    }
    if (phase == 0x02) {
        // CODE_00E35E: the knot fully off, then CODE_00E377's tail.
        bus_.Write8(Oam(0x16, kX), 0x9C);
        bus_.Write8(Oam(0x16, kY), 0xC1);
        bus_.Write8(Oam(0x16, kTile), 0xC4);
        bus_.Write8(Oam(0x16, kProp), 0x2D);
        bus_.Write8(OamSize(0x16), 0x02);
    }
    // CODE_00E377: the empty bag on the ground, which state 3 enters on
    // its own.
    bus_.Write8(Oam(0x1C, kX), 0x88);
    bus_.Write8(Oam(0x1D, kX), 0x90);
    bus_.Write8(Oam(0x1C, kY), 0xC0);
    bus_.Write8(Oam(0x1D, kY), 0xC0);
    bus_.Write8(Oam(0x1C, kTile), 0xC6);
    bus_.Write8(Oam(0x1D, kTile), 0xC7);
    bus_.Write8(Oam(0x1C, kProp), 0x2D);
    bus_.Write8(Oam(0x1D, kProp), 0x2D);
    bus_.Write8(OamSize(0x1C), 0x02);
    bus_.Write8(OamSize(0x1D), 0x02);
}

// CODE_00E3A4: one-time setup. The wipe covers $0B9C-$0BBE, which is
// every byte this file uses except $021D and $03CE -- and it clears
// $0B9C first, so the INC that follows is what makes the flag stick.
void Game::InitializeToadScene() {
    soundCh1_ = kSound0060_HurtWhileFlying;
    // A small player stands $10 lower, so Toad starts $10 further down.
    const uint8_t start = static_cast<uint8_t>(((playerCurrentSize_ ^ 0x01) << 4) + 0xE0 + 0x08);
    WriteRam(kForcedPlayerPose, start);
    WipeWRAM(0x0B9C, 0x0BBE);
    cutsceneToadInitializedFlag_ = static_cast<uint8_t>(cutsceneToadInitializedFlag_ + 1);
    WriteRam(kToadLandTimer, 0xFF); // DEC of the byte just zeroed

    // DATA_00E3E4: the first hop, per world.
    const uint8_t scene = kToadSceneByWorld[currentWorld_ < 13 ? currentWorld_ : 12];
    switch (scene) {
        case 0:   // CODE_00E3FE
        case 2:   // CODE_00E44E
        case 3: { // CODE_00E47C
            const uint8_t x = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) - 0x04);
            SlotWrite(kRAM_NorSpr_XPosLo, 0x00, x);
            const uint8_t screenX = static_cast<uint8_t>(SlotRead(kTblScreenXLo, 0x01) - 0x04);
            SlotWrite(kTblScreenXLo, 0x01, screenX);
            if (scene == 3) {
                // World 4's four Toads all start where he is. Note this
                // arm is the one that does *not* touch $0F7D.
                for (uint8_t i = 0; i < 4; ++i) {
                    WriteRam(static_cast<uint16_t>(kToadTableX + i), screenX);
                }
            } else {
                cutsceneRustlingBagFrame_ = 0x08;
                if (scene == 2) {
                    WriteRam(kWorld3ArmSpread, 0x00);
                }
            }
            soundCh2_ = kSound0061_Jump;
            SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0xFE);
            SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
            SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
            if (scene == 2) {
                WriteRam(kToadPhase, 0x00);
            }
            if (scene == 3) {
                unknownRAM0E67_ = 0x00;
            }
            return;
        }
        case 1: { // CODE_00E426
            SlotWrite(kRAM_NorSpr_XPosLo, 0x00,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) - 0x0C));
            SlotWrite(kTblScreenXLo, 0x01,
                      static_cast<uint8_t>(SlotRead(kTblScreenXLo, 0x01) - 0x0C));
            cutsceneRustlingBagFrame_ = 0x08;
            soundCh2_ = kSound0061_Jump;
            SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0xFE);
            SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
            SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
            return;
        }
        case 4: { // CODE_00E4AE: world 5 starts up and to the left.
            SlotWrite(kRAM_NorSpr_XPosLo, 0x00,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) - 0x0C));
            SlotWrite(kRAM_NorSpr_YPosLo, 0x00,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, 0x00) - 0x0C));
            soundCh2_ = kSound0061_Jump;
            WriteRam(kToadPose, 0xFE); // counted up to 0 as he lands
            SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0xFE);
            SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
            SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
            return;
        }
        case 5: { // CODE_00E4D4
            SlotWrite(kRAM_NorSpr_XPosLo, 0x00,
                      static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) - 0x0C));
            soundCh2_ = kSound0061_Jump;
            SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0xFD);
            SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
            SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
            return;
        }
        default: { // CODE_00E4EE: world 7 silences channel 1 instead.
            soundCh1_ = 0x00;
            SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0xFE);
            SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
            SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
            return;
        }
    }
}

// The gravity every scene but world 6 applies to Toad: $00 = $20 a
// frame, clamped downwards at $02 = $04, with no friction pass.
void Game::ApplyToadGravity() {
    scratch00_ = 0x20;
    scratch02_ = 0x04;
    UpdateYPosition(0x01, 0x00, scratch00_, scratch01_, scratch02_);
}

// ---------------------------------------------------------------------------
// CODE_00D626: the dispatcher
// ---------------------------------------------------------------------------

void Game::DrawToadBreakingOutOfBag() {
    if (cutsceneToadInitializedFlag_ == 0) {
        InitializeToadScene();
    }
    // DATA_00D645, 13 entries over seven scenes.
    switch (kToadSceneByWorld[currentWorld_ < 13 ? currentWorld_ : 12]) {
        case 0: ToadScene_World1(); return;
        case 1: ToadScene_World2(); return;
        case 2: ToadScene_World3(); return;
        case 3: ToadScene_World4(); return;
        case 4: ToadScene_World5(); return;
        case 5: ToadScene_World6(); return;
        default: ToadScene_World7(); return;
    }
}

// ---------------------------------------------------------------------------
// CODE_00D661: world 1 -- Toad hops out, bounces once and stands there.
// ---------------------------------------------------------------------------

void Game::ToadScene_World1() {
    AdvanceBagBreakout();
    if (cutsceneToadBreakoutTimer_ == 0) {
        FinishToadScene();
        return;
    }
    // CODE_00D66C: nothing moves until the bag is fully open.
    if (cutsceneToadBreakoutTimer_ == 0x03 && ReadRam(kToadTimer) == 0) {
        ToadJumpSoundOnce();
        ApplyToadGravity();
        uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
        if (y < 0xB0) {
            WriteRam(kToadBand, 0x01);
            y = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
        }
        if (y >= 0xB8) {
            // CODE_00D697: he lands, and takes one more little bounce.
            SlotWrite(kRAM_NorSpr_YPosLo, 0x00, 0xB8);
            SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0xFE);
            SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
            SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
            WriteRam(kToadPose, 0x00);
            WriteRam(kToadTimer, 0x18);
            WriteRam(kToadSoundFlag, 0x00);
            StepToadLanding();
        }
    }
    // CODE_00D6BB
    const uint8_t timer = ReadRam(kToadTimer);
    if (timer == 0) {
        WriteRam(kToadPose, 0x01);
    } else {
        WriteRam(kToadTimer, static_cast<uint8_t>(timer - 1));
    }
    // CODE_00D6CA
    scratch00_ = SlotRead(kTblScreenXLo, 0x01);
    scratch01_ = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
    DrawToadPose(ReadRam(kToadPose), kToadBandOffset[ReadRam(kToadBand) & 0x01]);
    FinishToadScene();
}

// ---------------------------------------------------------------------------
// CODE_00D6E4: world 2 -- two Toads, the second $10 to the right.
// ---------------------------------------------------------------------------

void Game::ToadScene_World2() {
    AdvanceBagBreakout();
    if (cutsceneToadBreakoutTimer_ == 0) {
        FinishToadScene();
        return;
    }
    // CODE_00D6EF
    if (cutsceneToadBreakoutTimer_ == 0x03) {
        const uint8_t timer = ReadRam(kToadTimer);
        if (timer != 0) {
            WriteRam(kToadTimer, static_cast<uint8_t>(timer - 1)); // CODE_00D74C
        } else if (cutsceneToadInitializedFlag_ == 0x02) {
            WriteRam(kToadPose, 0x02);
        } else {
            // CODE_00D704
            ToadJumpSoundOnce();
            WriteRam(kToadPose, 0x01);
            ApplyToadGravity();
            uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
            if (y < 0xB0) {
                WriteRam(kToadBand, 0x01);
                y = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
            }
            if (y >= 0xB8) {
                // CODE_00D72B: down for good, and the pair pose starts.
                SlotWrite(kRAM_NorSpr_YPosLo, 0x00, 0xB8);
                SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0x00);
                SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
                SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
                WriteRam(kToadTimer, 0x28);
                cutsceneToadInitializedFlag_ = 0x02;
                WriteRam(kToadPose, 0x00);
                // CODE_00D72B does not branch away: it falls straight
                // into CODE_00D74C, so the $28 it has just written is
                // decremented on this very frame.
                WriteRam(kToadTimer, 0x27);
            }
        }
    }
    // CODE_00D74F: the first Toad, then the second $10 across. $01 is
    // deliberately not reloaded between the two -- they share a Y.
    const uint8_t band = kToadBandOffset[ReadRam(kToadBand) & 0x01];
    scratch00_ = SlotRead(kTblScreenXLo, 0x01);
    scratch01_ = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
    const uint8_t pose = ReadRam(kToadPose);
    DrawToadPose(pose, band);
    scratch00_ = static_cast<uint8_t>(SlotRead(kTblScreenXLo, 0x01) + 0x10);
    uint8_t secondPose = pose;
    if (pose == 0x02) {
        StepToadLanding();
        secondPose = 0x03;
    }
    DrawToadPose(secondPose, static_cast<uint8_t>(band + 0x10));
    FinishToadScene();
}

// ---------------------------------------------------------------------------
// CODE_00D785: world 3 -- a pair of arms goes up over the bag, then
// three Toads, the outer two sliding steadily apart.
// ---------------------------------------------------------------------------

void Game::ToadScene_World3() {
    AdvanceBagBreakout();
    if (cutsceneToadBreakoutTimer_ == 0) {
        FinishToadScene();
        return;
    }
    if (cutsceneToadBreakoutTimer_ != 0x03) {
        ToadScene_World3_DrawOne(); // CODE_00D817
        FinishToadScene();
        return;
    }
    // CODE_00D797
    const uint8_t phase = ReadRam(kToadPhase);
    if (phase >= 0x58) {
        // The jump, once the arms are done.
        ToadJumpSoundOnce();
        ApplyToadGravity();
        WriteRam(kToadPose, 0x01);
        const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
        if (y < 0xB0) {
            WriteRam(kToadBand, 0x01);
        } else if (y >= 0xB8) {
            // CODE_00D7CC
            SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0x00);
            SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
            SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
            SlotWrite(kRAM_NorSpr_YPosLo, 0x00, 0xB8);
            WriteRam(kToadPose, 0x00);
            WriteRam(kToadTimer, 0x01);
            StepToadLanding();
        }
        // CODE_00D7E9: once he is down the outer two keep sliding out.
        if (ReadRam(kToadTimer) == 0 && (frameCounter_ & 0x01) == 0) {
            WriteRam(kWorld3ArmSpread, static_cast<uint8_t>(ReadRam(kWorld3ArmSpread) + 1));
        }
        ToadScene_World3_DrawThree(); // CODE_00D7F7
        FinishToadScene();
        return;
    }
    if (phase >= 0x50) {
        ToadScene_World3_DrawThree();
        FinishToadScene();
        return;
    }
    if (phase >= 0x28) {
        // CODE_00D7FD: the arms go up through three widths, then stay
        // wide for the rest of the window (there is no modulo here).
        if (phase < 0x2C) {
            ToadScene_World3_ArmsNarrow(0xA0); // CODE_00D924
        } else if (phase < 0x30) {
            ToadScene_World3_ArmsMid(0xA0);    // CODE_00D8ED
        } else {
            ToadScene_World3_ArmsWide(0xA0);   // CODE_00D891
        }
    }
    WriteRam(kToadPhase, static_cast<uint8_t>(phase + 1)); // CODE_00D814
    ToadScene_World3_DrawOne();
    FinishToadScene();
}

// CODE_00D817: just the one Toad.
void Game::ToadScene_World3_DrawOne() {
    scratch00_ = SlotRead(kTblScreenXLo, 0x01);
    scratch01_ = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
    DrawToadPose(ReadRam(kToadPose), kToadBandOffset[ReadRam(kToadBand) & 0x01]);
}

// CODE_00D831: the middle Toad plus one either side, each $021D+$07
// further out, and the phase counter advancing until it goes negative.
void Game::ToadScene_World3_DrawThree() {
    const uint8_t band = kToadBandOffset[ReadRam(kToadBand) & 0x01];
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01);
    const uint8_t spread = ReadRam(kWorld3ArmSpread);
    const uint8_t pose = ReadRam(kToadPose);
    // `LDA $0B9F / DEC / BEQ`: the outer two lose their pose bias on the
    // single frame $0B9F is 1.
    const uint8_t timer = static_cast<uint8_t>(ReadRam(kToadTimer) - 1);

    scratch00_ = screenX;
    scratch01_ = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
    DrawToadPose(pose, band);

    scratch00_ = static_cast<uint8_t>(screenX - spread - 0x07);
    DrawToadPose(timer == 0 ? 0x00 : static_cast<uint8_t>(0x04 + pose),
                 static_cast<uint8_t>(band + 0x10));

    scratch00_ = static_cast<uint8_t>(screenX + spread + 0x07);
    DrawToadPose(timer == 0 ? 0x00 : static_cast<uint8_t>(0x06 + pose),
                 static_cast<uint8_t>(band + 0x20));

    const uint8_t phase = ReadRam(kToadPhase);
    if (!IsNegative(phase)) {
        WriteRam(kToadPhase, static_cast<uint8_t>(phase + 1));
    }
}

// CODE_00D891: the arms at their widest -- two 16x16 forearms mirrored
// either side with a hand above each.
void Game::ToadScene_World3_ArmsWide(uint8_t band) {
    const uint8_t y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, 0x00) + 1);
    bus_.Write8(Oam(0x01, kY, band), y);
    bus_.Write8(Oam(0x03, kY, band), y);
    const uint8_t lower = static_cast<uint8_t>(y + 0x07);
    bus_.Write8(Oam(0x00, kY, band), lower);
    bus_.Write8(Oam(0x02, kY, band), lower);
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01);
    const uint8_t left = static_cast<uint8_t>(screenX - 0x0D);
    bus_.Write8(Oam(0x01, kX, band), left);
    bus_.Write8(Oam(0x00, kX, band), static_cast<uint8_t>(left - 1));
    const uint8_t right = static_cast<uint8_t>(screenX + 0x0D);
    bus_.Write8(Oam(0x03, kX, band), right);
    bus_.Write8(Oam(0x02, kX, band), static_cast<uint8_t>(right + 1));
    bus_.Write8(Oam(0x01, kTile, band), 0xE0);
    bus_.Write8(Oam(0x03, kTile, band), 0xE0);
    bus_.Write8(Oam(0x00, kTile, band), 0xCE);
    bus_.Write8(Oam(0x02, kTile, band), 0xCE);
    bus_.Write8(Oam(0x02, kProp, band), 0x2D);
    bus_.Write8(Oam(0x03, kProp, band), 0x2D);
    bus_.Write8(Oam(0x00, kProp, band), 0x6D);
    bus_.Write8(Oam(0x01, kProp, band), 0x6D);
    for (uint8_t entry = 0; entry < 4; ++entry) {
        bus_.Write8(OamSize(entry, band), 0x02);
    }
}

// CODE_00D8ED: halfway up, two hands $09 either side.
void Game::ToadScene_World3_ArmsMid(uint8_t band) {
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01);
    bus_.Write8(Oam(0x00, kX, band), static_cast<uint8_t>(screenX - 0x09));
    bus_.Write8(Oam(0x01, kX, band), static_cast<uint8_t>(screenX + 0x09));
    const uint8_t y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, 0x00) + 1);
    bus_.Write8(Oam(0x00, kY, band), y);
    bus_.Write8(Oam(0x01, kY, band), y);
    bus_.Write8(Oam(0x00, kTile, band), 0xE0);
    bus_.Write8(Oam(0x01, kTile, band), 0xE0);
    bus_.Write8(Oam(0x00, kProp, band), 0x6D);
    bus_.Write8(Oam(0x01, kProp, band), 0x2D);
    bus_.Write8(OamSize(0x00, band), 0x02);
    bus_.Write8(OamSize(0x01, band), 0x02);
}

// CODE_00D924: only just parted, $05 either side and no +1 on the Y.
void Game::ToadScene_World3_ArmsNarrow(uint8_t band) {
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01);
    bus_.Write8(Oam(0x00, kX, band), static_cast<uint8_t>(screenX - 0x05));
    bus_.Write8(Oam(0x01, kX, band), static_cast<uint8_t>(screenX + 0x05));
    const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
    bus_.Write8(Oam(0x00, kY, band), y);
    bus_.Write8(Oam(0x01, kY, band), y);
    bus_.Write8(Oam(0x00, kTile, band), 0xE0);
    bus_.Write8(Oam(0x01, kTile, band), 0xE0);
    bus_.Write8(Oam(0x00, kProp, band), 0x6D);
    bus_.Write8(Oam(0x01, kProp, band), 0x2D);
    bus_.Write8(OamSize(0x00, band), 0x02);
    bus_.Write8(OamSize(0x01, band), 0x02);
}

// ---------------------------------------------------------------------------
// CODE_00D95A: world 4 -- four Toads climb onto each other behind a
// banner, then all four strike a pose.
// ---------------------------------------------------------------------------

void Game::ToadScene_World4() {
    AdvanceBagBreakout();
    if (cutsceneToadBreakoutTimer_ == 0) {
        FinishToadScene();
        return;
    }
    // CODE_00D965: $0B9F is a plain ramp here, up to $C0.
    const uint8_t timer = static_cast<uint8_t>(ReadRam(kToadTimer) + 1);
    WriteRam(kToadTimer, timer);
    if (timer >= 0xC0) {
        WriteRam(kToadTimer, 0xC0);
        cutsceneToadInitializedFlag_ = 0x02;
        for (uint8_t i = 0; i < 4; ++i) {
            WriteRam(static_cast<uint16_t>(kToadTableState + i), 0x01);
        }
    }
    // CODE_00D987
    unknownRAM0E67_ = 0x00;
    if (ReadRam(kToadTableY) == 0) {
        if (cutsceneToadInitializedFlag_ == 0x02) {
            ToadScene_World4_RaiseStack(); // CODE_00D9D7
        } else {
            ToadScene_World4_DrawBanner(); // CODE_00DAAB
        }
        FinishToadScene();
        return;
    }
    // CODE_00D9A2: the stack is up -- hold it, then all four pose.
    uint8_t pose;
    const uint8_t hold = ReadRam(kToadHold);
    if (hold != 0) {
        WriteRam(kToadHold, static_cast<uint8_t>(hold - 1));
        pose = 0x00;
    } else {
        StepToadLanding();
        pose = 0x02;
    }
    WriteRam(kToadPose, pose);
    uint8_t band = 0x00;
    for (int8_t slot = 3; slot >= 0; --slot) {
        scratch00_ = ReadRam(static_cast<uint16_t>(kToadTableX + slot));
        scratch01_ = 0xB8;
        DrawToadPose(pose, band);
        band = static_cast<uint8_t>(band + 0x10);
        unknownRAM0E67_ = band;
    }
    FinishToadScene();
}

// CODE_00D9D7: the four of them rising. Toads 2-4 hang $0C, $18 and $24
// above the one below and drift sideways until they land.
void Game::ToadScene_World4_RaiseStack() {
    ToadJumpSoundOnce();
    ApplyToadGravity();
    if (SlotRead(kRAM_NorSpr_YPosLo, 0x00) < 0xB0) {
        WriteRam(kToadBand, 0x01);
    }
    // CODE_00D9F6: the bottom Toad.
    uint8_t band = kToadBandOffset[ReadRam(kToadBand) & 0x01];
    scratch00_ = SlotRead(kTblScreenXLo, 0x01);
    uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
    if (y >= 0xB8) {
        y = 0xB8;
        WriteRam(static_cast<uint16_t>(kToadTableState + 0), 0x00);
    }
    scratch01_ = y;
    DrawToadPose(ReadRam(static_cast<uint16_t>(kToadTableState + 0)), band);

    // The second, $0C up, sliding right every other frame.
    scratch00_ = ReadRam(static_cast<uint16_t>(kToadTableX + 1));
    y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, 0x00) - 0x0C);
    if (y >= 0xB8) {
        y = 0xB8;
        WriteRam(static_cast<uint16_t>(kToadTableState + 1), 0x00);
    } else {
        if ((frameCounter_ & 0x01) != 0) {
            WriteRam(static_cast<uint16_t>(kToadTableX + 1),
                     static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kToadTableX + 1)) + 1));
        }
        y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, 0x00) - 0x0C);
    }
    scratch01_ = y;
    band = static_cast<uint8_t>(band + 0x10);
    DrawToadPose(
        static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kToadTableState + 1)) + 0x06), band);

    // The third, $18 up, sliding left every frame.
    scratch00_ = ReadRam(static_cast<uint16_t>(kToadTableX + 2));
    y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, 0x00) - 0x18);
    if (y >= 0xB8) {
        y = 0xB8;
        WriteRam(static_cast<uint16_t>(kToadTableState + 2), 0x00);
    } else {
        WriteRam(static_cast<uint16_t>(kToadTableX + 2),
                 static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kToadTableX + 2)) - 1));
    }
    scratch01_ = y;
    band = static_cast<uint8_t>(band + 0x10);
    DrawToadPose(
        static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kToadTableState + 2)) + 0x04), band);

    // The fourth, $24 up. NOTE: its landing branch loads #$B8 and then
    // immediately clobbers A with #$28 on its way to $0BA1, so unlike
    // the three above it this one's Y is the *unclamped* YPosLo-$24.
    // The cartridge really does that; it is not a transcription slip.
    scratch00_ = ReadRam(static_cast<uint16_t>(kToadTableX + 3));
    y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, 0x00) - 0x24);
    if (y >= 0xB8) {
        WriteRam(static_cast<uint16_t>(kToadTableState + 3), 0x00);
        WriteRam(kToadTableY, static_cast<uint8_t>(ReadRam(kToadTableY) + 1));
        WriteRam(kToadHold, 0x28);
        y = static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, 0x00) - 0x24);
    } else {
        WriteRam(static_cast<uint16_t>(kToadTableX + 3),
                 static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kToadTableX + 3)) + 1));
    }
    scratch01_ = y;
    band = static_cast<uint8_t>(band + 0x10);
    DrawToadPose(
        static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kToadTableState + 3)) + 0x06), band);
}

// CODE_00DAAB: the banner they hide behind -- nine entries at $6C-$74,
// of which a threshold on $0B9F decides which stay 16x16.
void Game::ToadScene_World4_DrawBanner() {
    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01);
    for (uint8_t i = 0; i < 9; ++i) {
        const uint8_t entry = static_cast<uint8_t>(0x2C + i);
        bus_.Write8(Oam(entry, kX), screenX);
        bus_.Write8(Oam(entry, kY), kWorld4BannerTiles[i * 2 + 0]);
        bus_.Write8(Oam(entry, kTile), kWorld4BannerTiles[i * 2 + 1]);
        bus_.Write8(Oam(entry, kProp), 0x2D);
        bus_.Write8(OamSize(entry), 0x02);
    }
    bus_.Write8(Oam(0x30, kProp), 0x6D);
    bus_.Write8(OamSize(0x30), 0x00);
    bus_.Write8(OamSize(0x2F), 0x00);
    bus_.Write8(Oam(0x30, kX), static_cast<uint8_t>(bus_.Read8(Oam(0x2F, kX)) + 0x08));

    // CODE_00DAEB: the first threshold at or above $0B9F, else index 6.
    const uint8_t timer = ReadRam(kToadTimer);
    uint8_t index = 0;
    while (index < 6 && kWorld4BannerThresholds[index] < timer) {
        ++index;
    }
    // DATA_00DB7A: seven sets of "these entries drop back to 8x8".
    static constexpr uint8_t kShrunk[7][6] = {
        {0x2C, 0x2D, 0x2E, 0x32, 0x33, 0x34}, // CODE_00DB0A
        {0x2C, 0x2D, 0x2E, 0x33, 0x34, 0xFF}, // CODE_00DB1D
        {0x2C, 0x2D, 0x32, 0x33, 0x34, 0xFF}, // CODE_00DB32
        {0x2C, 0x2D, 0x32, 0x34, 0xFF, 0xFF}, // CODE_00DB42
        {0x2C, 0x32, 0x33, 0x34, 0xFF, 0xFF}, // CODE_00DB54
        {0x2C, 0x32, 0x33, 0xFF, 0xFF, 0xFF}, // CODE_00DB61
        {0x32, 0x33, 0x34, 0xFF, 0xFF, 0xFF}, // CODE_00DB70
    };
    for (uint8_t entry : kShrunk[index]) {
        if (entry == 0xFF) {
            break;
        }
        bus_.Write8(OamSize(entry), 0x01);
    }
    // Three of the seven also cue the flutter.
    if (index == 1 || index == 3 || index == 5) {
        soundCh1_ = kSound0060_FlyWithCape;
    }
}

// ---------------------------------------------------------------------------
// CODE_00DBA1: world 5 -- Toad spins through the air, then lands in
// front of a firework display with sparkles going off around him.
// ---------------------------------------------------------------------------

void Game::ToadScene_World5() {
    AdvanceBagBreakout();
    if (cutsceneToadBreakoutTimer_ == 0) {
        FinishToadScene();
        return;
    }
    // CODE_00DBAC
    ToadJumpSoundOnce();
    ApplyToadGravity();
    if (SlotRead(kRAM_NorSpr_YPosLo, 0x00) < 0xA0) {
        WriteRam(kToadBand, 0x01);
    }
    // CODE_00DBCB: he settles on the spot, $0B9E counting $FE up to 0.
    // NOTE the second STZ here is RAM_SMB1_Player_SubYPos ($041C), not
    // the sprite's own $041D that every other scene clears. The ROM's.
    if (SlotRead(kRAM_NorSpr_YPosLo, 0x00) >= 0xB0) {
        SlotWrite(kRAM_NorSpr_YPosLo, 0x00, 0xB0);
        SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
        SlotWrite(kTblSubYPos, 0x00, 0x00);
        uint8_t speed = static_cast<uint8_t>(ReadRam(kToadPose) + 1);
        WriteRam(kToadPose, speed);
        if (!IsNegative(speed)) {
            speed = 0x00;
            WriteRam(kToadPose, 0x00);
        }
        SlotWrite(kRAM_NorSpr_YSpeed, 0x00, speed);
    }
    // CODE_00DBED
    const uint8_t timer = static_cast<uint8_t>(ReadRam(kToadTimer) + 1);
    WriteRam(kToadTimer, timer);
    if (timer < 0x44) {
        ToadScene_World5_DrawSpin(); // CODE_00DD86
        FinishToadScene();
        return;
    }
    if (timer == 0x44) {
        soundCh1_ = kSound0060_EchoSpinJumpKill;
    }
    WriteRam(kToadTimer, 0x45);
    ToadScene_World5_DrawFinale();
    StepToadLanding();
    FinishToadScene();
}

// CODE_00DD86: four tiles of Toad mid-spin, the frame picked by two
// bits of $0B9F.
void Game::ToadScene_World5_DrawSpin() {
    const uint8_t band = kToadBandOffset[ReadRam(kToadBand) & 0x01];
    const uint8_t x = static_cast<uint8_t>(SlotRead(kTblScreenXLo, 0x01) + ReadRam(kToadTimer));
    bus_.Write8(Oam(0x00, kX, band), x);
    bus_.Write8(Oam(0x02, kX, band), x);
    bus_.Write8(Oam(0x01, kX, band), static_cast<uint8_t>(x + 0x10));
    bus_.Write8(Oam(0x03, kX, band), static_cast<uint8_t>(x + 0x10));
    const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
    bus_.Write8(Oam(0x00, kY, band), y);
    bus_.Write8(Oam(0x01, kY, band), y);
    bus_.Write8(Oam(0x02, kY, band), static_cast<uint8_t>(y + 0x10));
    bus_.Write8(Oam(0x03, kY, band), static_cast<uint8_t>(y + 0x10));
    const uint8_t frame = static_cast<uint8_t>(ReadRam(kToadTimer) & 0x0C);
    for (uint8_t i = 0; i < 4; ++i) {
        bus_.Write8(Oam(i, kTile, band), kWorld5SpinTiles[frame + i]);
        bus_.Write8(Oam(i, kProp, band), kWorld5SpinProps[frame + i]);
        bus_.Write8(OamSize(i, band), 0x02);
    }
}

// CODE_00DC12: the finale -- Toad, two flags and two banners, plus four
// sparkles that live in OAM entries $00-$03 (the low band, not the
// sprite band everything else in this file draws into).
void Game::ToadScene_World5_DrawFinale() {
    const uint8_t origin =
        static_cast<uint8_t>(SlotRead(kTblScreenXLo, 0x01) + ReadRam(kToadTimer));
    scratch00_ = origin;
    bus_.Write8(Oam(0x00, kX), static_cast<uint8_t>(origin + 0x06));
    bus_.Write8(Oam(0x01, kX), static_cast<uint8_t>(origin + 0x16));
    bus_.Write8(Oam(0x04, kX), origin);
    bus_.Write8(Oam(0x06, kX), origin);
    bus_.Write8(Oam(0x05, kX), static_cast<uint8_t>(origin + 0x08));
    bus_.Write8(Oam(0x08, kX), static_cast<uint8_t>(origin + 0x1C));
    bus_.Write8(Oam(0x0A, kX), static_cast<uint8_t>(origin + 0x1C));
    bus_.Write8(Oam(0x09, kX), static_cast<uint8_t>(origin + 0x24));
    bus_.Write8(Oam(0x0C, kX), static_cast<uint8_t>(origin + 0x06));
    bus_.Write8(Oam(0x0E, kX), static_cast<uint8_t>(origin + 0x06));
    bus_.Write8(Oam(0x0D, kX), static_cast<uint8_t>(origin + 0x0E));
    bus_.Write8(Oam(0x10, kX), static_cast<uint8_t>(origin + 0x16));
    bus_.Write8(Oam(0x12, kX), static_cast<uint8_t>(origin + 0x16));
    bus_.Write8(Oam(0x11, kX), static_cast<uint8_t>(origin + 0x1E));
    for (uint8_t entry : {0x04, 0x05, 0x08, 0x09, 0x0C, 0x0D, 0x10, 0x11}) {
        bus_.Write8(Oam(entry, kY), 0xB8);
    }
    for (uint8_t entry : {0x00, 0x01, 0x06, 0x0A, 0x0E, 0x12}) {
        bus_.Write8(Oam(entry, kY), 0xC0);
    }
    bus_.Write8(Oam(0x04, kTile), 0xBE);
    bus_.Write8(Oam(0x09, kTile), 0xBE);
    bus_.Write8(Oam(0x05, kTile), 0xBF);
    bus_.Write8(Oam(0x08, kTile), 0xBF);
    bus_.Write8(Oam(0x06, kTile), 0xEC);
    bus_.Write8(Oam(0x0A, kTile), 0xEC);
    bus_.Write8(Oam(0x00, kTile), 0xEA);
    bus_.Write8(Oam(0x01, kTile), 0xEA);
    for (uint8_t entry : {0x0C, 0x0D, 0x10, 0x11}) {
        bus_.Write8(Oam(entry, kTile), 0xB6);
    }
    bus_.Write8(Oam(0x0E, kTile), 0xC9);
    bus_.Write8(Oam(0x12, kTile), 0xC9);
    for (uint8_t entry : {0x00, 0x04, 0x05, 0x06, 0x0C, 0x0E, 0x10, 0x12}) {
        bus_.Write8(Oam(entry, kProp), 0x2D);
    }
    for (uint8_t entry : {0x01, 0x08, 0x09, 0x0A, 0x0D, 0x11}) {
        bus_.Write8(Oam(entry, kProp), 0x6D);
    }
    for (uint8_t entry : {0x00, 0x01, 0x06, 0x0A, 0x0E, 0x12}) {
        bus_.Write8(OamSize(entry), 0x02);
    }

    // CODE_00DD10: age each live sparkle, retiring it at $1E.
    for (int8_t slot = 3; slot >= 0; --slot) {
        const uint16_t address = static_cast<uint16_t>(kToadTableState + slot);
        const uint8_t age = ReadRam(address);
        if (age == 0) {
            continue;
        }
        WriteRam(address, age >= 0x1E ? 0x00 : static_cast<uint8_t>(age + 1));
    }
    // CODE_00DD2C: every eighth frame, light the first free slot. The
    // `DEX / BNE` walks down from 3 and falls out at 0 either way, so
    // slot 0 is reused when all four are already busy.
    if ((frameCounter_ & 0x07) == 0) {
        uint8_t slot = 3;
        while (ReadRam(static_cast<uint16_t>(kToadTableState + slot)) != 0) {
            --slot;
            if (slot == 0) {
                break;
            }
        }
        const uint8_t pick = static_cast<uint8_t>(frameCounter_ & 0x03);
        const uint8_t x =
            static_cast<uint8_t>(((randomBytes_[2 + pick] ^ frameCounter_) & 0x1F) + 0xCC);
        WriteRam(static_cast<uint16_t>(kToadTableX + slot), x);
        const uint8_t y =
            static_cast<uint8_t>(((randomBytes_[3 + pick] ^ frameCounter_) & 0x07) + 0xB0);
        WriteRam(static_cast<uint16_t>(kToadTableY + slot), y);
        WriteRam(static_cast<uint16_t>(kToadTableState + slot),
                 static_cast<uint8_t>(ReadRam(static_cast<uint16_t>(kToadTableState + slot)) + 1));
    }
    // CODE_00DD56: draw all four.
    for (int8_t slot = 3; slot >= 0; --slot) {
        const uint8_t tile =
            kWorld5SparkleTiles[ReadRam(static_cast<uint16_t>(kToadTableState + slot)) >> 3];
        const uint32_t entry = kOAMBuffer + static_cast<uint32_t>(slot) * 4;
        bus_.Write8(entry + kX, ReadRam(static_cast<uint16_t>(kToadTableX + slot)));
        bus_.Write8(entry + kY, ReadRam(static_cast<uint16_t>(kToadTableY + slot)));
        bus_.Write8(entry + kTile, tile);
        bus_.Write8(entry + kProp, 0x25);
    }
}

// ---------------------------------------------------------------------------
// CODE_00DDFA: world 6 -- Toad drops into water and swims off to the
// right, trailing a line of bubbles.
// ---------------------------------------------------------------------------

void Game::ToadScene_World6() {
    AdvanceBagBreakout();
    if (cutsceneToadBreakoutTimer_ == 0) {
        FinishToadScene();
        return;
    }
    // CODE_00DE05. The SMAS build sets $00 and *$01* and leaves $02
    // alone, so CODE_0DBF7E's downward clamp runs against what the VBlank
    // routine left there: SMBLL's stripe bank, $0F (SMB1's is $03). Any
    // value from 3 to $7F gives the same arc.
    ToadJumpSoundOnce();
    scratch00_ = 0x20;
    scratch01_ = 0x04;
    UpdateYPosition(0x01, 0x00, scratch00_, scratch01_, scratch02_);

    if (SlotRead(kRAM_NorSpr_YPosLo, 0x00) < 0xA0) {
        WriteRam(kToadBand, 0x01);
    }
    // CODE_00DE24
    if (SlotRead(kRAM_NorSpr_YPosLo, 0x00) < 0xB8) {
        // CODE_00DE4A: still falling.
        ToadScene_World6_DrawJump(kToadBandOffset[ReadRam(kToadBand) & 0x01]);
        FinishToadScene();
        return;
    }
    SlotWrite(kRAM_NorSpr_YPosLo, 0x00, 0xB8);
    SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0x00);
    SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
    SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
    // The splash, on the one frame $0BA4 still holds the jump sound.
    if (ReadRam(kToadSoundFlag) == kSound0061_Jump) {
        soundCh1_ = kSound0060_YoshiSpit;
        WriteRam(kToadSoundFlag, kSound0060_YoshiSpit);
    }
    // CODE_00DE5A: the one-off shuffle $08 to the left as he hits.
    if (cutsceneToadInitializedFlag_ != 0x02) {
        cutsceneToadInitializedFlag_ = static_cast<uint8_t>(cutsceneToadInitializedFlag_ + 1);
        SlotWrite(kTblScreenXLo, 0x01,
                  static_cast<uint8_t>(SlotRead(kTblScreenXLo, 0x01) - 0x08));
        SlotWrite(kRAM_NorSpr_XPosLo, 0x00,
                  static_cast<uint8_t>(SlotRead(kRAM_NorSpr_XPosLo, 0x00) - 0x08));
        frameCounter_ = 0x00;
    }
    // CODE_00DE78: $0B9F ramps to $40 first, and only then does $0BA0
    // start carrying him to the right.
    bool advancePhase = true;
    if (ReadRam(kToadPhase) == 0) {
        const uint8_t timer = static_cast<uint8_t>(ReadRam(kToadTimer) + 1);
        WriteRam(kToadTimer, timer);
        if (timer < 0x40) {
            advancePhase = false;
        } else {
            WriteRam(kToadTimer, 0x40);
        }
    }
    if (advancePhase) {
        const uint8_t phase = static_cast<uint8_t>(ReadRam(kToadPhase) + 1);
        WriteRam(kToadPhase, phase);
        if (phase >= 0x88) {
            WriteRam(kToadPhase, 0x88);
        }
    }
    ToadScene_World6_DrawSwim();
    StepToadLanding();
    FinishToadScene();
}

// CODE_00DEF9: four tiles while he is still in the air -- the lower two
// his body, the upper two his arms.
void Game::ToadScene_World6_DrawJump(uint8_t band) {
    const uint8_t x = SlotRead(kTblScreenXLo, 0x01);
    bus_.Write8(Oam(0x00, kX, band), x);
    bus_.Write8(Oam(0x02, kX, band), x);
    bus_.Write8(Oam(0x01, kX, band), static_cast<uint8_t>(x + 0x10));
    bus_.Write8(Oam(0x03, kX, band), static_cast<uint8_t>(x + 0x10));
    const uint8_t y = SlotRead(kRAM_NorSpr_YPosLo, 0x00);
    bus_.Write8(Oam(0x02, kY, band), y);
    bus_.Write8(Oam(0x03, kY, band), y);
    bus_.Write8(Oam(0x00, kY, band), static_cast<uint8_t>(y + 0x08));
    bus_.Write8(Oam(0x01, kY, band), static_cast<uint8_t>(y + 0x08));
    bus_.Write8(Oam(0x02, kTile, band), 0xCE);
    bus_.Write8(Oam(0x03, kTile, band), 0xCE);
    bus_.Write8(Oam(0x00, kTile, band), 0xDE);
    bus_.Write8(Oam(0x01, kTile, band), 0xDE);
    bus_.Write8(Oam(0x00, kProp, band), 0x2D);
    bus_.Write8(Oam(0x02, kProp, band), 0x2D);
    bus_.Write8(Oam(0x01, kProp, band), 0x6D);
    bus_.Write8(Oam(0x03, kProp, band), 0x6D);
    for (uint8_t entry = 0; entry < 4; ++entry) {
        bus_.Write8(OamSize(entry, band), 0x02);
    }
}

// CODE_00DF4C: the swim itself. Six tiles of Toad drifting right and
// bobbing, then eight bubbles trailing back behind him.
void Game::ToadScene_World6_DrawSwim() {
    uint8_t rise = static_cast<uint8_t>(ReadRam(kToadTimer) - 0x28);
    if (IsNegative(rise)) {
        rise = 0x00;
    }
    scratch00_ = static_cast<uint8_t>(rise >> 2);
    const uint8_t phase = ReadRam(kToadPhase);
    scratch01_ = static_cast<uint8_t>((phase & 0x08) >> 3);

    const uint8_t screenX = SlotRead(kTblScreenXLo, 0x01);
    uint8_t x = static_cast<uint8_t>(screenX + phase + scratch01_);
    bus_.Write8(Oam(0x00, kX), x);
    bus_.Write8(Oam(0x04, kX), x);
    x = static_cast<uint8_t>(x + 0x10 - scratch01_);
    bus_.Write8(Oam(0x01, kX), x);
    bus_.Write8(Oam(0x05, kX), x);
    x = static_cast<uint8_t>(x + 0x10 - scratch01_);
    bus_.Write8(Oam(0x02, kX), x);
    bus_.Write8(Oam(0x06, kX), x);

    const uint8_t upper =
        static_cast<uint8_t>(SlotRead(kRAM_NorSpr_YPosLo, 0x00) - scratch00_ + scratch01_);
    bus_.Write8(Oam(0x04, kY), upper);
    bus_.Write8(Oam(0x05, kY), upper);
    bus_.Write8(Oam(0x06, kY), upper);
    const uint8_t lower = static_cast<uint8_t>(upper + 0x08);
    bus_.Write8(Oam(0x00, kY), lower);
    bus_.Write8(Oam(0x01, kY), lower);
    bus_.Write8(Oam(0x02, kY), lower);

    bus_.Write8(Oam(0x00, kTile), 0xDE);
    bus_.Write8(Oam(0x02, kTile), 0xDE);
    bus_.Write8(Oam(0x01, kTile), 0xEC);
    bus_.Write8(Oam(0x04, kTile), 0xCE);
    bus_.Write8(Oam(0x06, kTile), 0xCE);
    bus_.Write8(Oam(0x05, kTile), 0xEA);
    for (uint8_t entry : {0x00, 0x01, 0x04, 0x05}) {
        bus_.Write8(Oam(entry, kProp), 0x2D);
    }
    bus_.Write8(Oam(0x02, kProp), 0x6D);
    bus_.Write8(Oam(0x06, kProp), 0x6D);
    for (uint8_t entry : {0x00, 0x01, 0x02, 0x04, 0x05, 0x06}) {
        bus_.Write8(OamSize(entry), 0x02);
    }

    // The bubble trail: eight 8x8s in a row, $08 apart with a one-pixel
    // stagger on every other one, all on the same scanline.
    uint8_t bubbleX = static_cast<uint8_t>(screenX + phase + 2);
    bus_.Write8(Oam(0x08, kX), bubbleX);
    for (uint8_t entry = 0x09; entry <= 0x0F; ++entry) {
        bubbleX = (entry & 1) != 0 ? static_cast<uint8_t>(bubbleX + 0x08)
                                   : static_cast<uint8_t>(bubbleX + 1);
        bus_.Write8(Oam(entry, kX), bubbleX);
    }
    for (uint8_t entry = 0x08; entry <= 0x0F; ++entry) {
        bus_.Write8(Oam(entry, kY), 0xC8);
    }
    if ((phase & 0x0F) == 0x0F) {
        soundCh1_ = kSound0060_Swim;
    }
    const uint8_t bubbleTile = static_cast<uint8_t>(((phase & 0x08) << 1) | 0xCB);
    for (uint8_t entry : {0x08, 0x0A, 0x0C, 0x0E}) {
        bus_.Write8(Oam(entry, kTile), bubbleTile);
    }
    for (uint8_t entry : {0x09, 0x0B, 0x0D, 0x0F}) {
        bus_.Write8(Oam(entry, kTile), static_cast<uint8_t>(bubbleTile + 1));
    }
    for (uint8_t entry = 0x08; entry <= 0x0F; ++entry) {
        bus_.Write8(Oam(entry, kProp), 0x2D);
    }
    // CODE_00E083: anything that has drifted off the left of the screen
    // is hidden, across the whole $40-$7F band.
    for (uint8_t entry = 0x00; entry < 0x40; ++entry) {
        if (bus_.Read8(Oam(entry, kX)) < 0x40) {
            bus_.Write8(Oam(entry, kY), 0xF0);
        }
    }
}

// ---------------------------------------------------------------------------
// CODE_00E096: world 7 -- a whole line of Toads marching in from the
// right. The only scene that does not run CODE_00E27B: it reuses $0F7F
// as its own $D0-frame ramp instead of the bag's four-state phase.
// ---------------------------------------------------------------------------

void Game::ToadScene_World7() {
    uint8_t ramp = static_cast<uint8_t>(cutsceneToadBreakoutTimer_ + 1);
    cutsceneToadBreakoutTimer_ = ramp;
    if (ramp >= 0xD0) {
        StepToadLanding();
        ramp = 0xD0;
        cutsceneToadBreakoutTimer_ = 0xD0;
    } else if (ramp >= 0x20 && (ramp & 0x0F) == 0) {
        soundCh1_ = kSound0060_Swim;
    }
    // CODE_00E0BA: four poses, one every $08 frames of the ramp.
    uint8_t phase = static_cast<uint8_t>(ramp >> 3);
    if (phase >= 0x03) {
        phase = 0x03;
    }
    ToadScene_World7_Draw(phase);
    if (phase == 0x02 && ReadRam(kToadSoundFlag) == 0) {
        soundCh1_ = kSound0060_SMB2UPickupItem;
        WriteRam(kToadSoundFlag, kSound0060_SMB2UPickupItem);
    }
    FinishToadScene();
}

// CODE_00E0DC: the lead pair (whose two whole OAM entries come straight
// out of DATA_00E1B5), the three behind them, the one walking in, and
// six more pairs trailing back $0A at a time.
void Game::ToadScene_World7_Draw(uint8_t phase) {
    // Entries $42-$44 first; DATA_00E1B5 then overwrites $40/$41 whole.
    bus_.Write8(Oam(0x02, kX), 0x88);
    bus_.Write8(Oam(0x04, kX), 0x88);
    bus_.Write8(Oam(0x03, kX), 0x90);
    bus_.Write8(Oam(0x02, kY), 0xB0);
    bus_.Write8(Oam(0x03, kY), 0xB0);
    bus_.Write8(Oam(0x04, kY), 0xC0);
    bus_.Write8(Oam(0x02, kTile), 0x80);
    bus_.Write8(Oam(0x03, kTile), 0x81);
    bus_.Write8(Oam(0x04, kTile), 0xA0);
    bus_.Write8(Oam(0x02, kProp), 0x2D);
    bus_.Write8(Oam(0x03, kProp), 0x2D);
    bus_.Write8(Oam(0x04, kProp), 0x2D);
    for (uint8_t i = 0; i < 8; ++i) {
        bus_.Write8(kSpriteOAMBase + i, kWorld7LeadOAM[phase * 8 + i]);
    }
    for (uint8_t entry = 0x00; entry <= 0x04; ++entry) {
        bus_.Write8(OamSize(entry), 0x02);
    }

    // The one walking in at $47, hidden until it is on screen, its tile
    // alternating on bit 3 of the frame counter.
    const uint8_t ramp = cutsceneToadBreakoutTimer_;
    const uint8_t walkerX = static_cast<uint8_t>(0x7E + ramp);
    bus_.Write8(Oam(0x07, kX), walkerX);
    bus_.Write8(Oam(0x07, kY), walkerX >= 0x88 ? 0xC0 : 0xF0);
    scratch01_ = static_cast<uint8_t>((frameCounter_ >> 2) & 0x02);
    bus_.Write8(Oam(0x07, kTile), static_cast<uint8_t>(scratch01_ + 0xE6));
    bus_.Write8(Oam(0x07, kProp), 0x2D);
    bus_.Write8(OamSize(0x07), 0x02);

    // CODE_00E16E: six more pairs at $48/$49, $4A/$4B ... $52/$53.
    scratch00_ = static_cast<uint8_t>(0x78 + ramp);
    uint8_t band = 0x20;
    for (uint8_t pair = 0; pair < 6; ++pair) {
        const uint8_t x = scratch00_;
        bus_.Write8(Oam(0x00, kX, band), x);
        bus_.Write8(Oam(0x01, kX, band), x);
        if (x < 0x91) {
            bus_.Write8(Oam(0x00, kY, band), 0xF0);
            bus_.Write8(Oam(0x01, kY, band), 0xF0);
        } else {
            bus_.Write8(Oam(0x00, kY, band), 0xC0);
            bus_.Write8(Oam(0x01, kY, band), 0xC8);
        }
        const uint8_t tile = static_cast<uint8_t>(0xBA + scratch01_);
        bus_.Write8(Oam(0x00, kTile, band), tile);
        bus_.Write8(Oam(0x01, kTile, band), static_cast<uint8_t>(tile + 1));
        bus_.Write8(Oam(0x00, kProp, band), 0x2D);
        bus_.Write8(Oam(0x01, kProp, band), 0x2D);
        band = static_cast<uint8_t>(band + 0x08);
        scratch00_ = static_cast<uint8_t>(scratch00_ - 0x0A);
    }
}

// ---------------------------------------------------------------------------
// Debug staging (see the declarations in Game.h)
// ---------------------------------------------------------------------------

void Game::DebugStageToadScene(uint8_t world) {
    currentWorld_ = world;
    playerCurrentSize_ = 0x01;
    cutsceneToadPoppedOutFlag_ = 0x01;
    // Where CODE_0D867C's state $03 leaves the pair: standing on the
    // ground a little right of centre, not moving.
    SlotWrite(kRAM_NorSpr_XPosLo, 0x00, 0x80);
    SlotWrite(kRAM_NorSpr_XPosHi, 0x00, 0x00);
    // $B8, where CODE_0DC56E puts the pair (SMB1's staging had $C0, which landed
    // world 6's jump on its first frame and hid its fall clamp).
    SlotWrite(kRAM_NorSpr_YPosLo, 0x00, 0xB8);
    SlotWrite(kRAM_NorSpr_YPosHi, 0x00, 0x01);
    SlotWrite(kRAM_NorSpr_YSpeed, 0x00, 0x00);
    SlotWrite(kRAM_NorSpr_SubYSpeed, 0x00, 0x00);
    SlotWrite(kRAM_NorSpr_SubYPos, 0x00, 0x00);
    SlotWrite(kTblSubYPos, 0x00, 0x00);
    SlotWrite(kTblScreenXLo, 0x01, 0x80);
    WriteRam(kForcedPlayerPose, 0x00);
    WriteRam(kWorld3ArmSpread, 0x00);
    unknownRAM0E67_ = 0x00;
    cutsceneRustlingBagFrame_ = 0x00;
    cutsceneToadBreakoutTimer_ = 0x00;
    cutsceneToadInitializedFlag_ = 0x00; // makes the next step run CODE_00E3A4
    scratch00_ = 0x00;
    scratch01_ = 0x00;
    scratch02_ = 0x0F; // what SMBLL's VBlank leaves (see DebugStepToadScene)
    soundCh1_ = 0x00;
    soundCh2_ = 0x00;
    for (uint32_t byte = 0; byte < 0x80 * 4; ++byte) {
        bus_.Write8(kOAMBuffer + byte, 0x00);
        bus_.Write8(kOAMTileSizeBuffer + byte, 0x00);
    }
}

void Game::DebugStepToadScene(uint8_t frame) {
    frameCounter_ = frame;
    soundCh1_ = 0x00;
    soundCh2_ = 0x00;
    scratch02_ = 0x0F; // SMBLL's VBlank `STA $02` (its stripe bank, $0F), every frame
    DrawToadBreakingOutOfBag();
}

} // namespace Games::SMBLL
