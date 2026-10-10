#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Core/IRQ.h"
#include "Games/SMB3/Generated/Defs.h"

// SMB3_IRQRoutine ($20F304; listing line 102297): the V-count raster
// splits. Addresses are SMAS (USA)'s; this region has a -1 shift from
// CODE_20F529 on (Tools/Smb3Index/labels.json).
//
// It runs on Soup::IRQ's fiber (Cartridge turns SetHandlerMayWaitForHBlank
// on while SMB3 runs), so each `BIT $4212 / BVC -` is WaitForHBlank(): the
// first returns at once -- the IRQ is delivered in VTIME's own HBlank -- and
// each later one costs a scanline. That is what makes the status bar's
// force blank cover the two lines it does on the console (plan section 3).
//
// The shell's IRQ wrapper enters with D = $0000 and DB = $00; the routine
// sets D = $2100, so its `.b` stores are PPU registers and its `.w` loads
// are low WRAM. Arms that set up another split re-arm VTIME; `$037C` counts
// the splits within a frame and the last split of each frame resets it.
// `$021C` counts status-bar splits; nothing reads it.

namespace Games::SMB3 {

namespace {

constexpr uint32_t kDATA_21CEE4 = 0x21CEE4; // the sliding picture's three row splits
constexpr uint32_t kDATA_21CEE8 = 0x21CEE8; // the airship's four parallax rows

void WaitForHBlank() {
    Soup::IRQ::WaitForHBlank();
}

} // namespace

void Game::HandleIRQ(Soup::Bus& bus) {
    (void)bus; // the same Soup::Bus as bus_
    ++irqCount_;
    // `LDA $4211 / BMI`: Soup::IRQ only calls this for an IRQ it raised, so
    // the flag is always set.

    // `LDA $4211 / LDA #vtime / STA $4209 / STZ $420A / STZ $4207 / STZ $4208`
    // -- the next split this frame.
    auto rearm = [this](uint8_t vtime) {
        W8(Reg::VCountTimerLo, vtime);
        W8(Reg::VCountTimerHi, 0x00);
        W8(Reg::HCountTimerLo, 0x00);
        W8(Reg::HCountTimerHi, 0x00);
    };
    auto incrementStatusBarCount = [this] {
        W8(0x021C, static_cast<uint8_t>(R8(0x021C) + 1));
    };
    // BG1 at (0, $100): the status bar's own position in its tilemap.
    auto statusBarScroll = [this] {
        W8(Reg::BG1HorizScrollOffset, 0x00);
        W8(Reg::BG1HorizScrollOffset, 0x01);
        W8(Reg::BG1VertScrollOffset, 0x00);
        W8(Reg::BG1VertScrollOffset, 0x01);
    };
    // The status bar's BG mode and layers.
    auto statusBarMode = [this] {
        W8(Reg::BGModeAndTileSizeSetting, R8(Ram::Global_SpecialLayerBGModeAndTileSizeSettingMirror));
        W8(Reg::MainScreenLayers, R8(0x020F));
    };
    // Not in the cartridge (R6.5): while another game's character plays the
    // level, the status bar is its proxy's, not his (his own gauge is drawn
    // with him), so a level's status-bar split leaves the screen blanked from
    // there down. The VBlank puts the display back each frame.
    auto hideStatusBar = [this] {
        if (guestPlayer_ != nullptr) W8(Reg::ScreenDisplayRegister, 0x80);
    };

    switch (R8(Ram::Global_CurrentRasterEffect)) {
        case 0x80:
        case 0x20: // CODE_20F4C4: JMP CODE_20F38E
            return;

        case 0x40: { // CODE_20F392: the map -- the border, then the status bar
            if (R8(0x037C) != 0) {
                // CODE_20F3E6
                WaitForHBlank();
                statusBarMode();
                statusBarScroll();
                W8(0x037C, 0x00);
                incrementStatusBarCount();
                return;
            }
            WaitForHBlank();
            W8(Reg::BG1VertScrollOffset, 0xEF);
            W8(Reg::BG1VertScrollOffset, 0x00);
            W8(Reg::BG1HorizScrollOffset, R8(0x0210));
            W8(Reg::BG1HorizScrollOffset, R8(0x0211));
            rearm(0xC0);
            if (MapStyle(kFeatureDarkLandLook, R8(Ram::Global_CurrentWorld) == 0x07) && R8(0x7E3977) == 0) {
                // World 8's darkness: Layer 3 moves to the sub screen.
                WaitForHBlank();
                W8(Reg::MainScreenLayers, static_cast<uint8_t>(R8(Ram::Global_MainScreenLayersMirror) & 0x0F));
                W8(Reg::SubScreenLayers, static_cast<uint8_t>(R8(Ram::Global_SubScreenLayersMirror) | 0x10));
            }
            W8(0x037C, static_cast<uint8_t>(R8(0x037C) + 1)); // INX / STX
            return;
        }

        case 0x60: { // CODE_20F408: the sliding picture's three rows
            const uint8_t x = R8(0x037C);
            if (x == 0x03) {
                // CODE_20F440
                WaitForHBlank();
                statusBarMode();
                statusBarScroll();
                W8(0x037C, 0x00);
                incrementStatusBarCount();
                return;
            }
            WaitForHBlank();
            W8(Reg::BG1VertScrollOffset, 0x00);
            W8(Reg::BG1VertScrollOffset, 0x00);
            W8(Reg::BG1HorizScrollOffset, R8(Ram::SlidingPictureGame_TopRowXPosLo + x));
            W8(Reg::BG1HorizScrollOffset, static_cast<uint8_t>(R8(Ram::SlidingPictureGame_TopRowXPosHi + x) & 0x01));
            rearm(R8(kDATA_21CEE4 + x));
            W8(0x037C, static_cast<uint8_t>(x + 1));
            return;
        }

        case 0xA0: // CODE_20F462
            if (R8(0x037C) != 0) {
                break; // CODE_20F495, below
            }
            WaitForHBlank();
            W8(Reg::BG1VertScrollOffset, 0xEF);
            W8(Reg::BG1VertScrollOffset, 0x00);
            W8(Reg::BG1HorizScrollOffset, R8(0x0210));
            W8(Reg::BG1HorizScrollOffset, R8(0x0211));
            rearm(0xC0);
            W8(0x037C, static_cast<uint8_t>(R8(0x037C) + 1));
            return;

        case 0x55: { // CODE_20F4C7: BG1 at half Layer 1's X above the status bar
            if (R8(0x037C) != 0) {
                break; // CODE_20F495
            }
            const uint16_t half = static_cast<uint16_t>(R16(0x0210) >> 1);
            WaitForHBlank();
            W8(Reg::BG1HorizScrollOffset, static_cast<uint8_t>(half));
            W8(Reg::BG1HorizScrollOffset, static_cast<uint8_t>(half >> 8));
            rearm(0xC0);
            W8(0x037C, static_cast<uint8_t>(R8(0x037C) + 1));
            return;
        }

        case 0x75: { // CODE_20F4F5
            if (R8(0x037C) != 0) {
                // CODE_20F560 ($20F55F)
                WaitForHBlank();
                statusBarScroll();
                statusBarMode();
                W8(Reg::ColorMathSelectAndEnable, 0x20);
                W8(Reg::BG3And4WindowMaskSettings, 0x00);
                W8(Reg::SubScreenWindowMask, 0x00);
                W8(0x037C, 0x00);
                incrementStatusBarCount();
                hideStatusBar();
                return;
            }
            const uint16_t half = static_cast<uint16_t>(R16(0x0210) >> 1);
            WaitForHBlank();
            W8(Reg::BG1HorizScrollOffset, static_cast<uint8_t>(half));
            W8(Reg::BG1HorizScrollOffset, static_cast<uint8_t>(half >> 8));
            W8(Reg::BG1VertScrollOffset, 0xEF);
            W8(Reg::BG1VertScrollOffset, 0x00);
            rearm(0xC0);
            W8(0x037C, static_cast<uint8_t>(R8(0x037C) + 1));
            return;
        }

        case 0x95: { // CODE_20F529 ($20F528): the airship's parallax rows
            uint8_t x = R8(0x037C);
            if (x >= 0x08) {
                // CODE_20F560 ($20F55F)
                WaitForHBlank();
                statusBarScroll();
                statusBarMode();
                W8(Reg::ColorMathSelectAndEnable, 0x20);
                W8(Reg::BG3And4WindowMaskSettings, 0x00);
                W8(Reg::SubScreenWindowMask, 0x00);
                W8(0x037C, 0x00);
                incrementStatusBarCount();
                hideStatusBar();
                return;
            }
            W8(0x037C, static_cast<uint8_t>(R8(0x037C) + 1));
            W8(0x037C, static_cast<uint8_t>(R8(0x037C) + 1));
            WaitForHBlank();
            W8(Reg::BG3HorizScrollOffset, R8(Ram::Level_AirshipLayer3BGParallaxRow1XPosLo + x));
            W8(Reg::BG3HorizScrollOffset,
               static_cast<uint8_t>(R8(Ram::Level_AirshipLayer3BGParallaxRow1XPosHi + x) & 0x01));
            x = static_cast<uint8_t>(x >> 1);
            rearm(R8(kDATA_21CEE8 + x));
            return;
        }

        default: // CODE_20F34D: the status bar in a level
            // (`LDA IsVerticalLevelFlag / BEQ CODE_20F352` branches to the
            // next instruction either way.)
            WaitForHBlank();
            W8(Reg::ScreenDisplayRegister, 0x80);
            W8(Reg::HDMAEnable, 0x00);
            W8(Reg::BG1And2WindowMaskSettings, 0x00);
            W8(Reg::BG3And4WindowMaskSettings, 0x00);
            W8(Reg::SubScreenWindowMask, 0x00);
            WaitForHBlank();
            statusBarMode();
            W8(Reg::ColorMathSelectAndEnable, 0x20);
            statusBarScroll();
            WaitForHBlank();
            W8(Reg::ScreenDisplayRegister, R8(Ram::Global_ScreenDisplayRegisterMirror));
            incrementStatusBarCount();
            hideStatusBar();
            return;
    }

    // CODE_20F495, reached from $A0 and $55 on their second split. SMAS
    // (USA) takes the `(!ROM_SMAS_U|!ROM_SMAS_J1) != $00` arm: no HBlank wait
    // between the mode switch and the rest, and BG1's scroll written last,
    // through `.w` -- one wait fewer than the names' revision (listing lines
    // 102539-102558; Tools/Smb3Index/README.md).
    WaitForHBlank();
    statusBarMode();
    W8(Reg::ColorMathSelectAndEnable, 0x20);
    W8(Reg::BG1And2WindowMaskSettings, 0x00);
    W8(Reg::SubScreenWindowMask, 0x00);
    W8(0x037C, 0x00);
    statusBarScroll();
    incrementStatusBarCount();
    hideStatusBar();
}

} // namespace Games::SMB3
