// SMB2U's level frame (M3): what the main loop runs once a frame --
// CODE_14DF1F on a horizontal level, CODE_14DFCB on a vertical one -- and
// its small bank-$14 leaves.
//
// The frame is: the player (CODE_128000/CODE_128008, M3 Unit 1), the
// scroll (CODE_14EE7A / CODE_14E754, Unit 2), the player's on-screen
// position and screen exits (CODE_14E0A8), the player's draw (Unit 3), and
// then CODE_14DF7D: the sprites (CODE_129B00, Unit 4), the health counter,
// four palette animations and the Bob-omb door (Unit 3), and the timers.
//
// Register level, on the register file the level frame's units share
// (Game::cpu_, RegisterMachine.h): the pieces pass values in A, X, Y and
// the carry across their calls -- the sprites' first frame reads the carry
// the health counter left, the sprite list's ExecutePtr saves the Y the
// player's draw left -- so the frame keeps its registers like the
// cartridge does. The units are called through their Game wrappers, which
// run on the same file.
//
// Checked against the cartridge's own code per frame (M3 Unit 0):
// Smb2uProbe --frame-check dumps the state (registers included) around
// every frame routine call and Tools/Smb2uIndex/frame_check.py runs the
// cartridge's frame routine from each "before", with the routines the port
// still stubs hooked to return at once.
//
// Line numbers are Routine_Macros_SMB2U.asm's; addresses are SMAS (USA)'s
// from Tools/Smb2uIndex/labels.json.

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB2U/RegisterMachine.h"

namespace Games::SMB2U {

namespace {

constexpr uint32_t kDATA_11CBF2 = 0x11CBF2; // climbing off the bottom: Y speed
constexpr uint32_t kDATA_11CBF3 = 0x11CBF3; // climbing off the top: Y speed
constexpr uint32_t kDATA_11CE48 = 0x11CE48; // CODE_14E44F: the sixteen special
constexpr uint32_t kDATA_11CE58 = 0x11CE58; //   (level, sublevel) pairs
constexpr uint32_t kDATA_11CE68 = 0x11CE68; //   and each world's (index 7: theirs) delay

} // namespace

class LevelFrameEngine : RegisterMachine {
public:
    LevelFrameEngine(Game& game, Soup::Bus& bus, Regs* shared)
        : RegisterMachine(bus, "LevelFrame", shared), g_(game) {}

    void Horizontal() { CODE_14DF1F(); }
    void Vertical() { CODE_14DFCB(); }
    void KillPlayer() { CODE_14E39F(); }
    void Subspace() { CODE_14DEBC(); }
    void Timers() { CODE_14DF9F(); } // (a guest player engine's, GuestPlayer.cpp)

private:
    Game& g_;

    // =====================================================================
    // The two frame routines (lines 31592-31700)
    // =====================================================================

    // CODE_14DF1F ($14DF1F).
    void CODE_14DF1F() {
        CODE_14DEB1();
        if (R8(Ram::Player_HideAndFreezePlayerFlag) != 0) {
            CODE_14DF7D();
            return;
        }
        a = R8(Reg::APUPort2);
        if (Cmp(a, Def::LevelMusic_WorldClear) != 0) {
            RestoreMusicTimer();
            // CODE_14DF3E
            a = R8(Ram::Player_DoorTypeBeingEntered);
            if (Cmp(a, 0x05), c) {
                g_.EnterDoor_CODE_128932();
                a = static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1);
                if (a != 0) {
                    CODE_14DF6F();
                    return;
                }
            }
            // CODE_14DF4F
            a = R8(Ram::Player_PlayerLocked);
            if (a == 0) {
                a = static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1);
                if (a == 0) {
                    g_.PlayerNoInput_CODE_128000();
                    Inc(Ram::Player_PlayerLocked);
                    g_.Sprites_CODE_129B00();
                    W8(Ram::Player_PlayerLocked, 0x00);
                    CODE_14DF9F(); // JMP CODE_14DF9F
                    return;
                }
                g_.Player_CODE_128008(); // CODE_14DF6B
            }
        }
        CODE_14DF6F();
    }

    // CODE_14DEBC ($14DEBC): the frame inside a vase or subspace --
    // CODE_14DF1F without the scroll: the music timers ($079B, the
    // mushroom's fanfare, first), the doors, the player and the sprites.
    void CODE_14DEBC() {
        CODE_14DEB1();
        if (R8(Ram::Player_HideAndFreezePlayerFlag) != 0) {
            CODE_14DF7D(); // CODE_14DF1A
            return;
        }
        bool restore = false;
        a = R8(0x079B);
        if (a != 0) {
            restore = Dec(0x079B) == 0;
        } else {
            a = R8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer); // CODE_14DED0
            if (a != 0) restore = Dec(Ram::Level_WaitBeforeRestoringPreviousMusicTimer) == 0;
        }
        if (restore) {
            a = R8(0x0547); // CODE_14DEDA
            W8(Ram::Global_MusicCh1, a);
        }
        // CODE_14DEE0
        bool draw = false;
        a = R8(Ram::Player_DoorTypeBeingEntered);
        if (!Neg(a) && (Cmp(a, 0x05), c)) {
            g_.EnterDoor_CODE_128932();
            a = static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1);
            if (a != 0) draw = true;
        }
        if (!draw) {
            // CODE_14DEF3
            a = R8(Ram::Player_PlayerLocked);
            if (a == 0) {
                a = static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1);
                if (a == 0) {
                    g_.PlayerNoInput_CODE_128000();
                    Inc(Ram::Player_PlayerLocked);
                    g_.Sprites_CODE_129B00();
                    W8(Ram::Player_PlayerLocked, 0x00);
                    CODE_14DF9F(); // JMP
                    return;
                }
                g_.Player_CODE_128008(); // CODE_14DF0F
            }
        }
        CODE_14E0A8(); // CODE_14DF13
        g_.DrawPlayerSprite();
        CODE_14DF7D(); // CODE_14DF1A
    }

    // CODE_14DF6F: the scroll, the on-screen position, the draw -- then on
    // into CODE_14DF7D. The vertical frame branches here on the world-clear
    // music, horizontal scroll and all (a retail quirk, kept).
    void CODE_14DF6F() {
        CODE_14E137();
        g_.ScrollHorizontal_CODE_14EE7A();
        CODE_14E0A8();
        g_.DrawPlayerSprite();
        CODE_14DF7D();
    }

    // CODE_14DFCB ($14DFCB).
    void CODE_14DFCB() {
        CODE_14DEB1();
        CODE_14E2C9();
        if (R8(Ram::Player_HideAndFreezePlayerFlag) == 0) {
            a = R8(Reg::APUPort2);
            if (Cmp(a, Def::LevelMusic_WorldClear) == 0) {
                CODE_14DF6F(); // BEQ CODE_14DF6F; its RTL ends this frame
                return;
            }
            RestoreMusicTimer();
            // CODE_14DFED: door type 5 only (the horizontal frame takes 5 and up).
            bool player = true;
            a = R8(Ram::Player_DoorTypeBeingEntered);
            if (Cmp(a, 0x05) == 0) {
                g_.EnterDoor_CODE_128932();
                a = static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1);
                if (a != 0) player = false;
            }
            // CODE_14DFFE
            if (player) {
                a = R8(Ram::Player_PlayerLocked);
                if (a == 0) {
                    a = static_cast<uint8_t>(R8(Ram::Player_DoorTypeBeingEntered) + 1);
                    if (a == 0) {
                        g_.PlayerNoInput_CODE_128000();
                        Inc(Ram::Player_PlayerLocked);
                        g_.Sprites_CODE_129B00();
                        W8(Ram::Player_PlayerLocked, 0x00);
                        CODE_14DF9F(); // JMP CODE_14DF9F
                        return;
                    }
                    g_.Player_CODE_128008(); // CODE_14E01A
                }
            }
            // CODE_14E01E
            g_.ScrollVertical_CODE_14E754();
            CODE_14E0A8();
            g_.DrawPlayerSprite();
        }
        // CODE_14E029
        CODE_14DF7D();
    }

    // CODE_14DF30 / CODE_14DFDF: when the "restore the music" timer runs
    // out, the level's music ($0547) again.
    void RestoreMusicTimer() {
        a = R8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer);
        if (a == 0) return;
        if (Dec(Ram::Level_WaitBeforeRestoringPreviousMusicTimer) != 0) return;
        a = R8(0x0547);
        W8(Ram::Global_MusicCh1, a);
    }

    // CODE_14DF7D ($14DF7D): everything that runs even with the player
    // hidden -- the sprites, the HUD, the palette animations -- then the
    // timers.
    void CODE_14DF7D() {
        g_.Sprites_CODE_129B00();
        g_.DrawHealthCounter();
        g_.BufferCandleFlamePaletteAnimationData();
        g_.BufferGiantPhantoBGPaletteAnimationData();
        g_.BufferIceCrystalBGPaletteAnimationData();
        g_.BufferLayer3StarBGPaletteAnimationData();
        CODE_14E44F();
        CODE_14E2B1();
        g_.DrawStationaryBobOmbDoor();
        CODE_14DF9F();
    }

    // CODE_14DF9F: the player's four animation timers, and the star power
    // running out every 8 frames -- at 8 left, the level's music back.
    void CODE_14DF9F() {
        for (x = 0x03; !Neg(x); --x) { // CODE_14DFA1
            a = R8(Ram::Player_PickupAnimationTimer + x);
            if (a != 0) Dec(Ram::Player_PickupAnimationTimer + x);
        }
        y = R8(Ram::Player_StarPowerTimer);
        if (y == 0) return;
        a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x07);
        if (a != 0) return;
        Dec(Ram::Player_StarPowerTimer);
        if (Cmp(y, 0x08) != 0) return;
        a = R8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer);
        if (a != 0) return;
        a = R8(0x0546);
        W8(0x0547, a);
        W8(Ram::Global_MusicCh1, a);
    }

    // =====================================================================
    // The small leaves (lines 31583-32130)
    // =====================================================================

    // CODE_14DEB1 ($14DEB1): the sprite loop's starting slot, 8 down to 0.
    void CODE_14DEB1() {
        if (!Neg(Dec(0x0400))) return;
        a = 0x08;
        W8(0x0400, a);
    }

    // CODE_14E137 ($14E137): the horizontal scroll that would put the
    // player at X $78 on screen, or 0 while scrolling is off.
    void CODE_14E137() {
        a = 0x00;
        y = R8(Ram::Level_DisableScrollingFlag);
        if (y == 0) {
            a = R8(Ram::Player_XPosLo);
            c = true;
            Sbc(0x78);
            c = true;
            Sbc(R8(Ram::Global_CameraXPosLo));
        }
        W8(Ram::Level_ScreenScrollXSpeed, a); // CODE_14E147
    }

    // CODE_14E0A8 ($14E0A8; line 31751): the player's on-screen position;
    // falling off the bottom kills, going off the top leaves a vase (or
    // subspace), and climbing past an edge starts the screen exit.
    void CODE_14E0A8() {
        a = R8(Ram::Player_XPosLo);
        c = true;
        Sbc(R8(Ram::Global_CameraXPosLo));
        W8(Ram::Player_OnScreenPosXLo, a);
        a = R8(Ram::Player_YPosLo);
        c = false; // CLC / SBC: one more is taken off
        Sbc(R8(Ram::Global_CameraYPosLo));
        W8(Ram::Player_OnScreenPosYLo, a);
        a = R8(Ram::Player_YPosHi);
        Sbc(R8(Ram::Global_CameraYPosHi));
        W8(Ram::Player_OnScreenPosYHi, a);
        a = R8(Ram::Player_CurrentState);
        if (Cmp(a, Def::PlayerState02_PickupSomething), c) return;
        a = R8(Ram::Player_OnScreenPosYHi);
        if (a == 0) {
            CODE_14E10D();
            return;
        }
        if (!Neg(a)) {
            // Below the screen.
            a = 0x00;
            W8(Ram::Player_PickupAnimationTimer, a);
            CODE_14E39F();
            return;
        }
        // CODE_14E0D6: above it.
        a = R8(Ram::Player_YPosHi);
        if (!Neg(a)) return;
        a = R8(Ram::Player_VaseWarpType);
        if (a == 0) {
            CODE_14E10D();
            return;
        }
        a = R8(Ram::Player_YPosLo);
        if (Cmp(a, 0xF0), c) return;
        y = 0x00;
        W8(Ram::Player_DuckingFlag, y);
        W8(Ram::Player_YSpeed, y);
        W8(Ram::Player_XSpeed, y);
        a = R8(0x0D09); // (junk: both arms meet at CODE_14E0F2)
        // CODE_14E0F2
        a = R8(Ram::Player_VaseWarpType);
        if (Cmp(a, 0x02) == 0) {
            a = 0x02;
            W8(Ram::Player_TeleportFlag, a);
            return;
        }
        // CODE_14E0FF: out of a vase, back to the sublevel it was in.
        W8(Ram::Player_InsideGenericVaseOrSubspaceFlag, y);
        a = R8(0x051B);
        W8(Ram::Level_CurrentSublevelOfLevel, a);
        g_.BufferSpriteListData();
    }

    // CODE_14E10D: a climbing player at the screen's top or bottom (not in
    // subspace) climbs off it.
    void CODE_14E10D() {
        a = R8(Ram::Player_CurrentState);
        if (Cmp(a, Def::PlayerState01_Climbing) != 0) return;
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (Cmp(a, 0x02) == 0) return;
        a = R8(kDATA_11CBF3);
        y = R8(Ram::Player_YPosHi);
        if (!Neg(y)) {
            a = R8(Ram::Player_OnScreenPosYLo);
            if (Cmp(a, 0xB8), !c) return;
            LsrM(Ram::Player_YPosLo);
            c = true;
            RolM(Ram::Player_YPosLo);
            a = R8(kDATA_11CBF2);
        }
        // CODE_14E130
        W8(Ram::Player_YSpeed, a);
        a = static_cast<uint8_t>(Def::PlayerState03_ClimbingScreenExit);
        W8(Ram::Player_CurrentState, a);
    }

    // CODE_14E39F ($14E39F): the player dies -- HP, jump charge, star power
    // and door cleared, the death pose and music; a carried sprite is
    // dropped with a hop (unless it is sinking in quicksand).
    void CODE_14E39F() {
        W8(0x078C, 0x00);
        a = static_cast<uint8_t>(Def::PlayerState07_Dead);
        W8(Ram::Player_CurrentState, a);
        W8(Ram::Player_CurrentHP, 0x00);
        W8(Ram::Player_PowerJumpCharge, 0x00);
        W8(Ram::Player_StarPowerTimer, 0x00);
        W8(Ram::Player_DoorTypeBeingEntered, 0x00);
        a = 0x07;
        W8(Ram::Player_BasePose, a);
        a = R8(Ram::Player_CarryingSomethingFlag);
        if (a != 0) {
            Dec(Ram::Player_CarryingSomethingFlag);
            y = R8(Ram::Player_CarriedSpriteIndex);
            W8(Ram::NorSpr_HasBeenTossedTimer + y, a);
            Lsr();
            W8(Ram::NorSpr_IsBeingCarriedFlag + y, a);
            W8(Ram::NorSpr_XSpeed + y, a);
            a = 0xE0;
            W8(0x0D, x);
            x = R8(Ram::NorSpr_CurrentStatus + y);
            if (Cmp(x, Def::NorSprStatus07_SinkInQuicksand) != 0) W8(Ram::NorSpr_YSpeed + y, a);
            x = R8(0x0D); // CODE_14E3D6
        }
        // CODE_14E3D8
        a = static_cast<uint8_t>(Def::LevelMusic_Death);
        W8(Ram::Global_MusicCh1, a);
    }

    // CODE_14E2C9 ($14E2C9): on a vertical level, whether the camera should
    // follow the player -- 2 when he is off the screen's top or bottom
    // band, 1 when he stands near the top, 0 otherwise -- latched into $D8
    // when the last frame's verdict was 0.
    void CODE_14E2C9() {
        x = R8(0xD8);
        if (x != 0) return;
        a = R8(Ram::Player_CurrentState);
        if (Cmp(a, Def::PlayerState02_PickupSomething), c) return;
        a = R8(Ram::Player_OnScreenPosYLo);
        y = R8(Ram::Player_OnScreenPosYHi);
        bool air = false;
        if (Neg(y)) {
            air = true; // CODE_14E2E5
        } else if (y != 0) {
            x = static_cast<uint8_t>(x + 2); // CODE_14E2EB
        } else if (Cmp(a, 0xB4), c) {
            x = static_cast<uint8_t>(x + 2);
        } else if (Cmp(a, 0x21), !c) {
            air = true;
        }
        if (air) {
            y = R8(Ram::Player_InAirFlag);
            if (y == 0) ++x; // CODE_14E2EC
        }
        // CODE_14E2ED
        a = R8(0x0425);
        W8(0x0425, x);
        if (a != 0) return;
        W8(0xD8, x);
    }

    // CODE_14E2B1 ($14E2B1): the screen the player is on -- his X page on a
    // horizontal level, his 15-row screen on a vertical one (0 above the
    // level).
    void CODE_14E2B1() {
        if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
            a = R8(Ram::Player_XPosHi); // CODE_14E2C3
        } else {
            y = R8(Ram::Player_YPosHi);
            a = R8(Ram::Player_YPosLo);
            CODE_14E2F8();
            a = y;
            if (Neg(a)) a = 0x00;
        }
        W8(0x0537, a); // CODE_14E2C5
    }

    // CODE_14E2F8 ($14E2F8): Y:A (page, pixel) to the 240-pixel screen.
    void CODE_14E2F8() {
        W8(0x0F, a);
        a = y;
        if (Neg(a)) return;
        Asl(); Asl(); Asl(); Asl();
        c = false;
        Adc(R8(0x0F));
        if (!c && (Cmp(a, 0xF0), !c)) return;
        c = false; // CODE_14E30A
        Adc(0x10);
        ++y;
    }

    // CODE_14E44F ($14E44F): every $06C9+1 frames, the next step ($18-$24,
    // in twos) of $06C4; the delay is per world, or entry 7's in the
    // sixteen sublevels DATA_11CE48/DATA_11CE58 list.
    void CODE_14E44F() {
        if (!Neg(Dec(0x06C9))) return;
        x = 0x07;
        for (y = 0x0F; !Neg(y); --y) { // CODE_14E458
            a = R8(Ram::Player_CheckpointLevel);
            if (Cmp(a, R8(kDATA_11CE48 + y)) != 0) continue;
            a = R8(Ram::Player_CheckpointSublevel);
            if (Cmp(a, R8(kDATA_11CE58 + y)) == 0) break;
        }
        if (Neg(y)) x = R8(Ram::Level_CurrentWorld);
        // CODE_14E46E
        a = R8(kDATA_11CE68 + x);
        W8(0x06C9, a);
        y = static_cast<uint8_t>(R8(0x06C4) + 2);
        if (Cmp(y, 0x26), c) y = 0x18;
        W8(0x06C4, y); // CODE_14E47F
    }
};

// ===========================================================================
// The Game side
// ===========================================================================

void Game::LevelFrameHorizontal_CODE_14DF1F() {
    LevelFrameEngine(*this, bus_, &cpu_).Horizontal();
}

void Game::LevelFrameVertical_CODE_14DFCB() {
    LevelFrameEngine(*this, bus_, &cpu_).Vertical();
}

void Game::SubspaceFrame_CODE_14DEBC() {
    LevelFrameEngine(*this, bus_, &cpu_).Subspace();
}

void Game::GuestPlayerTimers_CODE_14DF9F() {
    LevelFrameEngine(*this, bus_, &cpu_).Timers();
}

void Game::KillPlayer_CODE_14E39F() {
    if (GuestReportsHurt()) return; // not in the cartridge: a guest's kill is the host's hit
    LevelFrameEngine(*this, bus_, &cpu_).KillPlayer();
}

} // namespace Games::SMB2U
