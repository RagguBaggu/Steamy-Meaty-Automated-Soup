// SMB2U's level frame (M3): what the main loop runs once a frame --
// CODE_14DF1F on a horizontal level, CODE_14DFCB on a vertical one -- and
// its small bank-$14 leaves.
//
// The frame is: the player (CODE_128000/CODE_128008, M3 Unit 1), the
// scroll (CODE_14EE7A / CODE_14E754, Unit 2), the player's on-screen
// position and screen exits (CODE_14E0A8), the player's draw (Unit 3), and
// then CODE_14DF7D: the sprites (CODE_129B00, Unit 4), the health counter,
// four palette animations and the Bob-omb door (Unit 3), and the timers.
// The unit-sized pieces are the named stubs at the end of this file; each
// unit replaces its stubs' bodies.
//
// Checked against the cartridge's own code per frame (M3 Unit 0):
// Smb2uProbe --frame-check dumps the state around every frame routine
// call and Tools/Smb2uIndex/frame_check.py runs the cartridge's frame
// routine from each "before", with the routines the port still stubs
// hooked to return at once (frame_check.py's STUBS -- keep the two lists
// the same).
//
// Line numbers are Routine_Macros_SMB2U.asm's; addresses are SMAS (USA)'s
// from Tools/Smb2uIndex/labels.json.

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {

constexpr uint32_t kDATA_11CBF2 = 0x11CBF2; // climbing off the bottom: Y speed
constexpr uint32_t kDATA_11CBF3 = 0x11CBF3; // climbing off the top: Y speed
constexpr uint32_t kDATA_11CE48 = 0x11CE48; // CODE_14E44F: the sixteen special
constexpr uint32_t kDATA_11CE58 = 0x11CE58; //   (level, sublevel) pairs
constexpr uint32_t kDATA_11CE68 = 0x11CE68; //   and each world's (index 7: theirs) delay

} // namespace

// ===========================================================================
// The two frame routines
// ===========================================================================

void Game::LevelFrameHorizontal_CODE_14DF1F() {
    // CODE_14DF1F ($14DF1F; line 31592).
    RotateSpriteSlots_CODE_14DEB1();
    if (R8(Ram::Player_HideAndFreezePlayerFlag) != 0) {
        FrameTail_CODE_14DF7D();
        return;
    }
    if (R8(Reg::APUPort2) != Def::LevelMusic_WorldClear) {
        RestoreMusicTimer();
        // CODE_14DF3E
        if (R8(Ram::Player_DoorTypeBeingEntered) >= 0x05) {
            EnterDoor_CODE_128932();
            if (static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1) != 0) {
                HorizontalPlayerTail_CODE_14DF6F();
                return;
            }
        }
        // CODE_14DF4F
        if (R8(Ram::Player_PlayerLocked) == 0) {
            if (static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1) == 0) {
                PlayerNoInput_CODE_128000();
                Inc8(Ram::Player_PlayerLocked);
                Sprites_CODE_129B00();
                W8(Ram::Player_PlayerLocked, 0x00);
                Timers_CODE_14DF9F(); // JMP CODE_14DF9F
                return;
            }
            Player_CODE_128008(); // CODE_14DF6B
        }
    }
    HorizontalPlayerTail_CODE_14DF6F();
}

void Game::HorizontalPlayerTail_CODE_14DF6F() {
    // CODE_14DF6F: the scroll, the on-screen position, the draw -- then on
    // into CODE_14DF7D. The vertical frame branches here on the world-clear
    // music, horizontal scroll and all (a retail quirk, kept).
    ScrollSpeed_CODE_14E137();
    ScrollHorizontal_CODE_14EE7A();
    OnScreenPosition_CODE_14E0A8();
    DrawPlayerSprite();
    FrameTail_CODE_14DF7D();
}

void Game::LevelFrameVertical_CODE_14DFCB() {
    // CODE_14DFCB ($14DFCB; line 31670).
    RotateSpriteSlots_CODE_14DEB1();
    ScrollLock_CODE_14E2C9();
    if (R8(Ram::Player_HideAndFreezePlayerFlag) == 0) {
        if (R8(Reg::APUPort2) == Def::LevelMusic_WorldClear) {
            HorizontalPlayerTail_CODE_14DF6F(); // BEQ CODE_14DF6F; its RTL ends this frame
            return;
        }
        RestoreMusicTimer();
        // CODE_14DFED: only door type 5 here (the horizontal frame takes 5 and up).
        bool player = true;
        if (R8(Ram::Player_DoorTypeBeingEntered) == 0x05) {
            EnterDoor_CODE_128932();
            if (static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1) != 0) player = false;
        }
        // CODE_14DFFE
        if (player && R8(Ram::Player_PlayerLocked) == 0) {
            if (static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1) == 0) {
                PlayerNoInput_CODE_128000();
                Inc8(Ram::Player_PlayerLocked);
                Sprites_CODE_129B00();
                W8(Ram::Player_PlayerLocked, 0x00);
                Timers_CODE_14DF9F(); // JMP CODE_14DF9F
                return;
            }
            Player_CODE_128008(); // CODE_14E01A
        }
        // CODE_14E01E
        ScrollVertical_CODE_14E754();
        OnScreenPosition_CODE_14E0A8();
        DrawPlayerSprite();
    }
    // CODE_14E029
    FrameTail_CODE_14DF7D();
}

void Game::RestoreMusicTimer() {
    // CODE_14DF30 / CODE_14DFDF: when the "restore the music" timer runs
    // out, the level's music ($0547) again.
    if (R8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer) != 0 &&
        Dec8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer) == 0) {
        W8(Ram::Global_MusicCh1, R8(0x0547));
    }
}

void Game::FrameTail_CODE_14DF7D() {
    // CODE_14DF7D ($14DF7D): everything that runs even with the player
    // hidden -- the sprites, the HUD, the palette animations -- then the
    // timers.
    Sprites_CODE_129B00();
    DrawHealthCounter();
    BufferCandleFlamePaletteAnimationData();
    BufferGiantPhantoBGPaletteAnimationData();
    BufferIceCrystalBGPaletteAnimationData();
    BufferLayer3StarBGPaletteAnimationData();
    PaletteCycleTimer_CODE_14E44F();
    PlayerScreen_CODE_14E2B1();
    DrawStationaryBobOmbDoor();
    Timers_CODE_14DF9F();
}

void Game::Timers_CODE_14DF9F() {
    // CODE_14DF9F: the player's four animation timers, and the star power
    // running out every 8 frames -- at 8 left, the level's music back.
    for (int x = 3; x >= 0; --x) {
        if (R8(Ram::Player_PickupAnimationTimer + x) != 0) Dec8(Ram::Player_PickupAnimationTimer + x);
    }
    const uint8_t star = R8(Ram::Player_StarPowerTimer);
    if (star == 0 || (R8(Ram::Global_FrameCounter) & 0x07) != 0) return;
    Dec8(Ram::Player_StarPowerTimer);
    if (star == 0x08 && R8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer) == 0) {
        W8(0x0547, R8(0x0546));
        W8(Ram::Global_MusicCh1, R8(0x0546));
    }
}

// ===========================================================================
// The small leaves
// ===========================================================================

void Game::RotateSpriteSlots_CODE_14DEB1() {
    // CODE_14DEB1 ($14DEB1): the sprite loop's starting slot, 8 down to 0.
    if (Dec8(0x0400) & 0x80) W8(0x0400, 0x08);
}

void Game::ScrollSpeed_CODE_14E137() {
    // CODE_14E137 ($14E137): the horizontal scroll that would put the
    // player at X $78 on screen, or 0 while scrolling is off.
    uint8_t a = 0x00;
    if (R8(Ram::Level_DisableScrollingFlag) == 0) {
        a = static_cast<uint8_t>(R8(Ram::Player_XPosLo) - 0x78 - R8(Ram::Global_CameraXPosLo));
    }
    W8(Ram::Level_ScreenScrollXSpeed, a);
}

void Game::OnScreenPosition_CODE_14E0A8() {
    // CODE_14E0A8 ($14E0A8; line 31751): the player's on-screen position;
    // falling off the bottom kills, going off the top leaves a vase (or
    // subspace), and climbing past an edge starts the screen exit.
    W8(Ram::Player_OnScreenPosXLo, static_cast<uint8_t>(R8(Ram::Player_XPosLo) - R8(Ram::Global_CameraXPosLo)));
    // CLC / SBC: one more than the difference is taken off; the borrow
    // carries into the page.
    const int lo = R8(Ram::Player_YPosLo) - R8(Ram::Global_CameraYPosLo) - 1;
    W8(Ram::Player_OnScreenPosYLo, static_cast<uint8_t>(lo));
    const uint8_t hi = static_cast<uint8_t>(R8(Ram::Player_YPosHi) - R8(Ram::Global_CameraYPosHi) - (lo < 0 ? 1 : 0));
    W8(Ram::Player_OnScreenPosYHi, hi);
    if (R8(Ram::Player_CurrentState) >= Def::PlayerState02_PickupSomething) return;
    if (hi == 0) {
        ClimbingScreenExit_CODE_14E10D();
        return;
    }
    if (!(hi & 0x80)) {
        // Below the screen.
        W8(Ram::Player_PickupAnimationTimer, 0x00);
        KillPlayer_CODE_14E39F();
        return;
    }
    // CODE_14E0D6: above it.
    if (!(R8(Ram::Player_YPosHi) & 0x80)) return;
    if (R8(Ram::Player_VaseWarpType) == 0) {
        ClimbingScreenExit_CODE_14E10D();
        return;
    }
    if (R8(Ram::Player_YPosLo) >= 0xF0) return;
    W8(Ram::Player_DuckingFlag, 0x00);
    W8(Ram::Player_YSpeed, 0x00);
    W8(Ram::Player_XSpeed, 0x00);
    // CODE_14E0F2
    if (R8(Ram::Player_VaseWarpType) == 0x02) {
        W8(Ram::Player_TeleportFlag, 0x02);
        return;
    }
    // CODE_14E0FF: out of a vase, back to the sublevel it was in.
    W8(Ram::Player_InsideGenericVaseOrSubspaceFlag, 0x00);
    W8(Ram::Level_CurrentSublevelOfLevel, R8(0x051B));
    BufferSpriteListData();
}

void Game::ClimbingScreenExit_CODE_14E10D() {
    // CODE_14E10D: a climbing player at the screen's top or bottom (not in
    // subspace) climbs off it.
    if (R8(Ram::Player_CurrentState) != Def::PlayerState01_Climbing) return;
    if (R8(Ram::Player_InsideGenericVaseOrSubspaceFlag) == 0x02) return;
    uint8_t speed = R8(kDATA_11CBF3);
    if (!(R8(Ram::Player_YPosHi) & 0x80)) {
        if (R8(Ram::Player_OnScreenPosYLo) < 0xB8) return;
        W8(Ram::Player_YPosLo, static_cast<uint8_t>(R8(Ram::Player_YPosLo) | 0x01)); // LSR / SEC / ROL
        speed = R8(kDATA_11CBF2);
    }
    // CODE_14E130
    W8(Ram::Player_YSpeed, speed);
    W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState03_ClimbingScreenExit));
}

void Game::KillPlayer_CODE_14E39F() {
    // CODE_14E39F ($14E39F): the player dies -- HP, jump charge, star
    // power and door cleared, the death pose and music; a carried sprite
    // is dropped with a hop (unless it is sinking in quicksand).
    W8(0x078C, 0x00);
    W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState07_Dead));
    W8(Ram::Player_CurrentHP, 0x00);
    W8(Ram::Player_PowerJumpCharge, 0x00);
    W8(Ram::Player_StarPowerTimer, 0x00);
    W8(Ram::Player_DoorTypeBeingEntered, 0x00);
    W8(Ram::Player_BasePose, 0x07);
    const uint8_t carrying = R8(Ram::Player_CarryingSomethingFlag);
    if (carrying != 0) {
        W8(Ram::Player_CarryingSomethingFlag, static_cast<uint8_t>(carrying - 1));
        const uint8_t y = R8(Ram::Player_CarriedSpriteIndex);
        W8(Ram::NorSpr_HasBeenTossedTimer + y, carrying);
        const uint8_t half = static_cast<uint8_t>(carrying >> 1); // LSR
        W8(Ram::NorSpr_IsBeingCarriedFlag + y, half);
        W8(Ram::NorSpr_XSpeed + y, half);
        // `STX $0D` saves the caller's X here. From CODE_14E0A8 that is
        // whatever the scroll routine left in X (M3 Unit 2); until it is
        // translated at register level the port cannot know it, so the
        // store is left out -- the frame check shows $0D if this path runs.
        if (R8(Ram::NorSpr_CurrentStatus + y) != Def::NorSprStatus07_SinkInQuicksand) {
            W8(Ram::NorSpr_YSpeed + y, 0xE0);
        }
    }
    // CODE_14E3D8
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_Death));
}

void Game::ScrollLock_CODE_14E2C9() {
    // CODE_14E2C9 ($14E2C9): on a vertical level, whether the camera should
    // follow the player -- 2 when he is off the screen's top or bottom
    // band, 1 when he is standing near the top, 0 otherwise -- latched into
    // $D8 on the second frame running.
    uint8_t x = R8(0xD8);
    if (x != 0) return;
    if (R8(Ram::Player_CurrentState) >= Def::PlayerState02_PickupSomething) return;
    const uint8_t lo = R8(Ram::Player_OnScreenPosYLo);
    const uint8_t hi = R8(Ram::Player_OnScreenPosYHi);
    int add;
    if (!(hi & 0x80) && (hi != 0 || lo >= 0xB4)) {
        add = 2; // CODE_14E2EB
    } else if (!(hi & 0x80) && lo >= 0x21) {
        add = 0; // CODE_14E2ED
    } else {
        add = R8(Ram::Player_InAirFlag) != 0 ? 0 : 1; // CODE_14E2E5
    }
    x = static_cast<uint8_t>(x + add);
    const uint8_t previous = R8(0x0425);
    W8(0x0425, x);
    if (previous == 0) W8(0xD8, x);
}

void Game::PlayerScreen_CODE_14E2B1() {
    // CODE_14E2B1 ($14E2B1): the screen the player is on -- his X page on a
    // horizontal level, his 15-row screen on a vertical one (0 above the
    // level).
    uint8_t a;
    if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
        a = R8(Ram::Player_XPosHi); // CODE_14E2C3
    } else {
        a = ScreenOfY_CODE_14E2F8(R8(Ram::Player_YPosLo), R8(Ram::Player_YPosHi));
        if (a & 0x80) a = 0x00;
    }
    W8(0x0537, a);
}

uint8_t Game::ScreenOfY_CODE_14E2F8(uint8_t lo, uint8_t hi) {
    // CODE_14E2F8 ($14E2F8): a vertical level's Y (page:pixel, 256-pixel
    // pages) to its screen (240-pixel screens): the page, plus one if the
    // pixel plus 16 per page runs past $EF. Returns Y; scratch $0F = lo.
    W8(Ram::Global_ScratchRAM00 + 0x0F, lo);
    uint8_t y = hi;
    if (y & 0x80) return y;
    const unsigned a = static_cast<uint8_t>(y << 4) + lo; // ASL x4 / CLC / ADC
    if (a > 0xFF || a >= 0xF0) ++y;
    return y;
}

void Game::PaletteCycleTimer_CODE_14E44F() {
    // CODE_14E44F ($14E44F): every $06C9+1 frames, the next step ($18-$24,
    // in twos) of $06C4; the delay is per world, or entry 7's in the
    // sixteen sublevels DATA_11CE48/DATA_11CE58 list.
    if (!(Dec8(0x06C9) & 0x80)) return;
    uint8_t x = 0x07;
    int y = 0x0F;
    for (; y >= 0; --y) { // CODE_14E458
        if (R8(Ram::Player_CheckpointLevel) == R8(kDATA_11CE48 + y) &&
            R8(Ram::Player_CheckpointSublevel) == R8(kDATA_11CE58 + y)) {
            break;
        }
    }
    if (y < 0) x = R8(Ram::Level_CurrentWorld);
    // CODE_14E46E
    W8(0x06C9, R8(kDATA_11CE68 + x));
    uint8_t step = static_cast<uint8_t>(R8(0x06C4) + 2);
    if (step >= 0x26) step = 0x18;
    W8(0x06C4, step);
}

// ===========================================================================
// The unit-sized pieces, stubbed until their unit lands. Keep
// Tools/Smb2uIndex/frame_check.py's STUBS in step with these.
// ===========================================================================

void Game::PlayerNoInput_CODE_128000() {
    // CODE_128000 ($128000): the player with the controllers cleared (a
    // door's walk-out), falling into CODE_128008. M3 Unit 1.
    Stub("CODE_128000 ($128000, the player without input)", "M3 Unit 1");
}

void Game::Player_CODE_128008() {
    Stub("CODE_128008 ($128008, the player)", "M3 Unit 1");
}

void Game::EnterDoor_CODE_128932() {
    Stub("CODE_128932 ($128932, entering a door)", "M3 Unit 1");
}

void Game::ScrollHorizontal_CODE_14EE7A() {
    Stub("CODE_14EE7A ($14EE7A, the horizontal scroll)", "M3 Unit 2");
}

void Game::ScrollVertical_CODE_14E754() {
    Stub("CODE_14E754 ($14E754, the vertical scroll)", "M3 Unit 2");
}

void Game::DrawPlayerSprite() {
    Stub("SMB2U_DrawPlayerSprite ($14E14A)", "M3 Unit 3");
}

void Game::DrawHealthCounter() {
    Stub("SMB2U_DrawHealthCounter ($13FB12)", "M3 Unit 3");
}

void Game::BufferCandleFlamePaletteAnimationData() {
    Stub("SMB2U_BufferCandleFlamePaletteAnimationData", "M3 Unit 3");
}

void Game::BufferGiantPhantoBGPaletteAnimationData() {
    Stub("SMB2U_BufferGiantPhantoBGPaletteAnimationData", "M3 Unit 3");
}

void Game::BufferIceCrystalBGPaletteAnimationData() {
    Stub("SMB2U_BufferIceCrystalBGPaletteAnimationData", "M3 Unit 3");
}

void Game::BufferLayer3StarBGPaletteAnimationData() {
    Stub("SMB2U_BufferLayer3StarBGPaletteAnimationData", "M3 Unit 3");
}

void Game::DrawStationaryBobOmbDoor() {
    Stub("SMB2U_DrawStationaryBobOmbDoor ($15D11D)", "M3 Unit 3");
}

void Game::Sprites_CODE_129B00() {
    Stub("CODE_129B00 ($129B00, the sprites)", "M3 Unit 4");
}

void Game::BufferSpriteListData() {
    Stub("SMB2U_BufferSpriteListData ($14E3DE)", "M3 Unit 4");
}

} // namespace Games::SMB2U
