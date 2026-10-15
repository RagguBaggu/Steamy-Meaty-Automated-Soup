#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

// SMB3_VBlankRoutine ($20F000) and everything under it. Line numbers are
// Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s (Game.h, point 3).
//
// Register state on entry: the shell's NMI wrapper (SMAS_VBlankRoutine,
// $00833D-ish, Routine_Macros_SMAS.asm line 478) has set D = $0000, DB = $00
// and SEP #$30, and saved $00-$01. The routine saves $02 itself. Everything
// else it writes to low WRAM -- $03-$05, the scroll copies -- the main code
// sees changed after its wait, as on the cartridge.
//
// DMA is register writes plus $420B, as in Common.cpp; W16 is a 16-bit
// store (low byte first).

namespace Games::SMB3 {

namespace {

// Bank $21 tables (SMB3_MainDataBank; DB = $21 inside CODE_20F651).
constexpr uint32_t kDATA_21CEC3 = 0x21CEC3; // $0427 -> VBlank path
constexpr uint32_t kDATA_21CECB = 0x21CECB; // $0427 -> raster effect
constexpr uint32_t kDATA_21CA2C = 0x21CA2C; // ?-block/coin frames, first half (source high byte)
constexpr uint32_t kDATA_21CA30 = 0x21CA30; // ... second half
constexpr uint32_t kDATA_21CA34 = 0x21CA34; // the $60C0 sprite tiles (source high byte)
constexpr uint32_t kDATA_21CA39 = 0x21CA39; // ... (source low byte)
constexpr uint32_t kDrawbridgeAnimationPtrs = 0x21CA3E;
constexpr uint32_t kDATA_21CA40 = 0x21CA40; // the animated Layer 3 frames (source high byte)
constexpr uint32_t kDATA_21CA48 = 0x21CA48; // the spade game's animated tiles (high)
constexpr uint32_t kDATA_21CA4C = 0x21CA4C; // ... (low)
// Bank $22: the minigames' stripe image pointer (path $40).
constexpr uint32_t kDATA_2282BB = 0x2282BB;

// Source banks of the animated-tile DMAs (`LDA.b #label>>16`), and the one
// source low byte taken from a label (`LDA.b #label+$0640`).
constexpr uint8_t kBank47Graphics = 0x37; // SMB3_Bank47Graphics_FG_AnimatedOverworldTiles2 ($378000)
constexpr uint8_t kDrawbridgeSourceLo = 0x40; // ($378000 + $0640) & $FF
constexpr uint8_t kBank46Graphics = 0x36; // SMB3_Bank46Graphics_FG_AnimatedLevelTiles2 ($368000)
constexpr uint8_t kBank41Graphics = 0x31; // SMB3_Bank41Graphics_Sprite_LavaLotus ($31D800)
constexpr uint8_t kBank38Graphics = 0x38; // SMB3_Bank38Graphics_Layer3 ($388000)
constexpr uint8_t kBank43Graphics = 0x33; // SMB3_Bank43Graphics_FG_AnimatedStripeNSpadeTiles ($33D800)

// The ending's world roll call (M8): CODE_20CF66's two requests and
// CODE_20CFD9's uploads (bank $20, 3 bytes above their names).
constexpr uint32_t kDATA_20CF6E = 0x20CF71;  // CODE_20CF66's SMB3_ExecutePtr table
constexpr uint32_t kWorldRollcallScreenGraphicsPtrBank = 0x20CF75;  // five slots x eight worlds
constexpr uint32_t kWorldRollcallScreenGraphicsPtrHi = 0x20CF9D;
constexpr uint32_t kDATA_20CFC2 = 0x20CFC5;  // each slot's row in those tables
constexpr uint32_t kDATA_20CFC7 = 0x20CFCA;  // each slot's VRAM offset from $2000 (dw)
constexpr uint32_t kDATA_20CFD1 = 0x20CFD4;  // each world's Layer 1 tilemap, from its four-world block (dw)
constexpr uint16_t kRollcallCurtainTile = 0x085C;  // CODE_20D117's tilemap word

} // namespace

// --- the routine ----------------------------------------------------------------

void Game::VBlankRoutine() {
    // SMB3_VBlankRoutine_Main ($20F000; listing line 101907), SMAS arm.
    ++vblankCount_;
    const uint16_t shellSaved00 = R16(Ram::Global_ScratchRAM00); // the shell's wrapper
    // (LDA $4210: the NMI acknowledge. Soup has no NMI flag to clear.)
    const uint8_t saved02 = R8(Ram::Global_ScratchRAM02); // LDA $02 / PHA

    W8(Reg::ScreenDisplayRegister, 0x80);
    W8(Reg::HDMAEnable, 0x00);
    W8(Reg::OAMSizeAndDataAreaDesignation, R8(Ram::Global_OAMSizeAndDataAreaDesignationMirror));
    const uint8_t pathOverride = R8(0x0427);
    if (pathOverride != 0) {
        const uint8_t x = static_cast<uint8_t>(pathOverride & 0x7F);
        W8(Ram::Global_CurrentVBlankRoutinePath, R8(kDATA_21CEC3 + x));
        W8(Ram::Global_CurrentRasterEffect, R8(kDATA_21CECB + x));
    }
    if (R8(0x7E3955) != 0) {
        VBlankTail_CODE_20F0BA(); // JMP CODE_20F0BA
    } else {
        switch (R8(Ram::Global_CurrentVBlankRoutinePath)) {
            case 0x00: VBlankPath_CODE_20F11A(); break;
            case 0x80: VBlankPath_CODE_20F0CF(); break;
            case 0x40: VBlankPath_CODE_20F25A(); break;
            case 0xA0: VBlankPath_CODE_20F141(); break;
            case 0x20: VBlankPath_CODE_20F18C(); break;
            case 0x95: VBlankPath_CODE_20F1C0(); break;
            default: VBlankPath_CODE_20F05E(); break;
        }
    }

    W8(Ram::Global_ScratchRAM02, saved02); // PLA / STA $02 / RTL
    W16(Ram::Global_ScratchRAM00, shellSaved00);
}

void Game::VBlankTail_CODE_20F0AC() {
    // CODE_20F0AC ($20F0AC): only a waiting main loop ($1C) gets its joypads
    // polled, the RNG advanced and its wait released.
    if (R8(0x1C) == 0) {
        VBlankTail_CODE_20F0BA();
        return;
    }
    PollJoypadInputs();
    GetRand();
    VBlankTail_CODE_20F0B7();
}

void Game::VBlankTail_CODE_20F0B7() {
    // CODE_20F0B7 ($20F0B7): DEC turns the waiter's $00 into $FF -- bit 7,
    // the release.
    W8(Ram::Global_WaitForVBlankFlag, static_cast<uint8_t>(R8(Ram::Global_WaitForVBlankFlag) - 1));
    VBlankTail_CODE_20F0BA();
}

void Game::VBlankTail_CODE_20F0BA() {
    // CODE_20F0BA ($20F0BA).
    W8(Ram::Global_FrameCounter, static_cast<uint8_t>(R8(Ram::Global_FrameCounter) + 1));
    W8(Reg::ScreenDisplayRegister, R8(Ram::Global_ScreenDisplayRegisterMirror));
    W8(Reg::HDMAEnable, R8(Ram::Global_HDMAEnableMirror));
    VBlankTail_CODE_20F0C7();
}

void Game::VBlankTail_CODE_20F0C7() {
    // CODE_20F0C7 ($20F0C7).
    UpdateApuPorts_CODE_22E677();
}

void Game::ArmStatusBarIrq(uint8_t vtime) {
    // `LDA $4211 / LDA #vtime / STA $4209 / STZ $420A / STZ $4207 /
    // STZ $4208 / LDA #$A1 / STA $4200 / CLI`: the V-count IRQ at `vtime`,
    // with NMI and auto-joypad. (The $4211 read acknowledges a stale IRQ;
    // Soup::IRQ keeps no flag to acknowledge.)
    W8(Reg::VCountTimerLo, vtime);
    W8(Reg::VCountTimerHi, 0x00);
    W8(Reg::HCountTimerLo, 0x00);
    W8(Reg::HCountTimerHi, 0x00);
    WriteNmiTimen(0xA1);
}

void Game::ClearStripeTableIfDone() {
    // `LDA $28 / BNE + / STZ $1600 / STZ $1601 / DEC / STA $1602 / STA $1603
    // / +: STZ $28`: unless a numbered stripe image ($28) was just uploaded,
    // the WRAM stripe table was, so empty it.
    if (R8(0x28) == 0) {
        W8(Ram::Global_StripeImageUploadIndexLo, 0x00);
        W8(Ram::Global_StripeImageUploadIndexHi, 0x00);
        W8(StripeImageUploadTable::LowByte(0), 0xFF);
        W8(StripeImageUploadTable::HighByte(0), 0xFF);
    }
    W8(0x28, 0x00);
}

// --- the seven paths ----------------------------------------------------------------

void Game::VBlankPath_CODE_20F05E() {
    // CODE_20F05E ($20F05E): the default path -- the map and most levels
    // ($C0). Uploads only when the main loop is waiting (flag == 0).
    UploadOamAndGraphics_CODE_20F651();
    if (R8(Ram::Global_WaitForVBlankFlag) == 0) {
        UploadTileRow_CODE_29E953();
        if (R8(0x02BB) != 0) {
            UploadLevelColumn_CODE_20FF07();
            W8(0x28, 0x00);
        }
        UploadStripeImage();
        UploadBlockTile_CODE_29EA69();
        ClearStripeTableIfDone();
    }
    // CODE_20F08F
    WriteColorAndLayerRegisters_CODE_20F20B();
    WriteLayerScroll_CODE_20FCC0();
    ArmStatusBarIrq(0xC0);
    VBlankTail_CODE_20F0AC();
}

void Game::VBlankPath_CODE_20F0CF() {
    // CODE_20F0CF ($20F0CF): path $80.
    UploadOamAndGraphics_CODE_20F651();
    if (R8(Ram::Global_WaitForVBlankFlag) == 0) {
        UploadTileRow_CODE_29EA32();
        UploadTileRow_CODE_29E9F8();
        UploadStripeImage();
        UploadBlockTile_CODE_29EA69();
        ClearStripeTableIfDone();
    }
    WriteColorAndLayerRegisters_CODE_20F20B();
    WriteLayerScroll_CODE_20FBC6();
    ArmStatusBarIrq(0xC0);
    VBlankTail_CODE_20F0AC();
}

void Game::VBlankPath_CODE_20F11A() {
    // CODE_20F11A ($20F11A): path $00. No uploads, and it releases the wait
    // whether or not anyone armed $1C (JMP CODE_20F0B7). (`LDA $20 / BEQ
    // CODE_20F121` branches to the next instruction either way.)
    UploadOamAndGraphics_CODE_20F651();
    WriteColorAndLayerRegisters_CODE_20F20B();
    WriteLayerScroll_CODE_20FCC0();
    ArmStatusBarIrq(0xC0);
    VBlankTail_CODE_20F0B7();
}

void Game::VBlankPath_CODE_20F141() {
    // CODE_20F141 ($20F141): path $A0.
    UploadOamAndGraphics_CODE_20F651();
    if (R8(Ram::Global_WaitForVBlankFlag) == 0) {
        UploadTileRow_CODE_29E953();
        UploadTileRow_CODE_29E9A3();
        UploadStripeImage();
        UploadBlockTile_CODE_29EA69();
        ClearStripeTableIfDone();
    }
    WriteColorAndLayerRegisters_CODE_20F20B();
    WriteLayerScroll_CODE_20FBC6();
    ArmStatusBarIrq(0xA0);
    VBlankTail_CODE_20F0AC();
}

void Game::VBlankPath_CODE_20F18C() {
    // CODE_20F18C ($20F18C): path $20 -- the title screen and the ending.
    // No raster IRQ is armed.
    UploadOamAndGraphics_CODE_20F651();
    if (R8(Ram::Global_WaitForVBlankFlag) == 0) {
        if (R8(0xC2) != 0) {
            // CODE_20CF66, then BRA CODE_20F1B4 -- it skips the `STZ $28`.
            RollcallTilemap_CODE_20CF66();
        } else {
            UploadStripeImage();
            ClearStripeTableIfDone();
        }
    }
    // CODE_20F1B4
    RollcallGraphics_CODE_20CFD9();
    WriteColorAndLayerRegisters_CODE_20F20B();
    WriteLayerScroll_CODE_20FBC6();
    VBlankTail_CODE_20F0AC();
}

void Game::VBlankPath_CODE_20F1C0() {
    // CODE_20F1C0 ($20F1C0): path $95 -- the airships' parallax (raster
    // effect $95 splits from line $91).
    UploadOamAndGraphics_CODE_20F651();
    if (R8(Ram::Global_WaitForVBlankFlag) == 0) {
        UploadTileRow_CODE_29E953();
        UploadTileRow_CODE_29E9A3();
        UploadStripeImage();
        UploadBlockTile_CODE_29EA69();
        ClearStripeTableIfDone();
    }
    WriteColorAndLayerRegisters_CODE_20F20B();
    WriteLayerScroll_CODE_20FCC0();
    ArmStatusBarIrq(0x91);
    VBlankTail_CODE_20F0AC();
}

void Game::VBlankPath_CODE_20F25A() {
    // CODE_20F25A ($20F25A): path $40 -- the sliding-picture and spade games,
    // which run inside the NMI. It never releases a wait: the main code sits
    // in CODE_20801F's loop until the game's exit clears $0427 and the next
    // NMI takes the default path.
    UploadOam_CODE_20F64D();
    W8(Ram::Global_StripeImageDataLo, R8(kDATA_2282BB));
    W8(Ram::Global_StripeImageDataHi, R8(kDATA_2282BB + 1));
    W8(Ram::Global_StripeImageDataBank, R8(kDATA_2282BB + 2));
    UploadStripeImage();
    W8(0x28, 0x00);
    W16(Ram::Global_StripeImageUploadIndexLo, 0x0000);
    W16(StripeImageUploadTable::LowByte(0), 0xFFFF);
    WriteColorAndLayerRegisters_CODE_20F20B();
    W8(Reg::BG1HorizScrollOffset, R8(0x0210));
    W8(Reg::BG1HorizScrollOffset, R8(0x0211));
    W8(Reg::BG1VertScrollOffset, R8(0x0216));
    W8(Reg::BG1VertScrollOffset, R8(0x0217));
    W8(Reg::BG2HorizScrollOffset, R8(0x0212));
    W8(Reg::BG2HorizScrollOffset, R8(0x0213));
    W8(Reg::BG2VertScrollOffset, R8(0x0218));
    W8(Reg::BG2VertScrollOffset, R8(0x0219));
    ArmStatusBarIrq(0x28);
    // Its own two-byte RNG step (CODE_20F2E2): GetRand's feedback, rotated
    // through RandomByte01-02 only.
    const uint8_t b1 = static_cast<uint8_t>(R8(Ram::Global_RandomByte01) & 0x02);
    W8(Ram::Global_ScratchRAM00, b1);
    bool carry = ((R8(Ram::Global_RandomByte02) & 0x02) ^ b1) != 0;
    for (uint32_t address = Ram::Global_RandomByte01; address <= Ram::Global_RandomByte02; ++address) {
        const uint8_t v = R8(address);
        W8(address, static_cast<uint8_t>((carry ? 0x80 : 0x00) | (v >> 1)));
        carry = (v & 0x01) != 0;
    }
    PollJoypadInputs();
    RunLevelEngine(0x239953, 0x00, 0x00, 0x00);  // SMB3_ProcessSlidingPictureSpadeGame_Main
    W8(Ram::Global_FrameCounter, static_cast<uint8_t>(R8(Ram::Global_FrameCounter) + 1));
    W8(Reg::ScreenDisplayRegister, R8(Ram::Global_ScreenDisplayRegisterMirror));
    W8(Reg::HDMAEnable, R8(Ram::Global_HDMAEnableMirror));
    StatusBar_CODE_29EAA5();
    VBlankTail_CODE_20F0C7();
}

// --- registers ----------------------------------------------------------------------

void Game::WriteColorAndLayerRegisters_CODE_20F20B() {
    // CODE_20F20B ($20F20B): D = $2100, every window, colour-math and layer
    // mirror to its register, the BG mode last.
    W8(Reg::BG1And2WindowMaskSettings, R8(Ram::Global_BG1And2WindowMaskSettingsMirror));
    W8(Reg::BG3And4WindowMaskSettings, R8(Ram::Global_BG3And4WindowMaskSettingsMirror));
    W8(Reg::ObjectAndColorWindowSettings, R8(Ram::Global_ObjectAndColorWindowSettingsMirror));
    W8(Reg::ColorMathInitialSettings, R8(Ram::Global_ColorMathInitialSettingsMirror));
    W8(Reg::ColorMathSelectAndEnable, R8(Ram::Global_ColorMathSelectAndEnableMirror));
    W8(Reg::FixedColorData, R8(Ram::Global_FixedColorData1Mirror));
    W8(Reg::FixedColorData, R8(Ram::Global_FixedColorData2Mirror));
    W8(Reg::FixedColorData, R8(Ram::Global_FixedColorData3Mirror));
    W8(Reg::MainScreenLayers, R8(Ram::Global_MainScreenLayersMirror));
    W8(Reg::SubScreenLayers, R8(Ram::Global_SubScreenLayersMirror));
    W8(Reg::MainScreenWindowMask, R8(Ram::Global_MainScreenWindowMaskMirror));
    W8(Reg::SubScreenWindowMask, R8(Ram::Global_SubScreenWindowMaskMirror));
    W8(Reg::MosaicSizeAndBGEnable, R8(Ram::Global_MosaicSizeAndBGEnableMirror));
    W8(Reg::BGModeAndTileSizeSetting, R8(Ram::Global_BGModeAndTileSizeSettingMirror));
}

void Game::WriteLayerScroll_CODE_20FBC6() {
    // CODE_20FBC6 ($20FBC5): the scroll registers for paths $80, $A0 and $20.
    // BG1's Y also goes to $02/$03, which the Layer 3 arms below read.
    W8(Reg::BG1HorizScrollOffset, R8(0x0210));
    W8(Reg::BG1HorizScrollOffset, R8(0x0211));
    W8(Reg::BG1VertScrollOffset, R8(0x0216));
    W8(Ram::Global_ScratchRAM02, R8(0x0216));
    W8(Reg::BG1VertScrollOffset, R8(0x0217));
    W8(Ram::Global_ScratchRAM03, R8(0x0217));
    W8(Reg::BG2HorizScrollOffset, R8(0x0212));
    W8(Reg::BG2HorizScrollOffset, R8(0x0213));
    W8(Reg::BG2VertScrollOffset, R8(0x0218));
    W8(Reg::BG2VertScrollOffset, R8(0x0219));
    const auto tailFCA7 = [this] {
        // CODE_20FCA7 / CODE_20FCB3
        W8(Reg::BG3VertScrollOffset, R8(0x021A));
        W8(Reg::BG3VertScrollOffset, R8(0x021B));
        W8(Reg::BG3HorizScrollOffset, R8(0x0214));
        W8(Reg::BG3HorizScrollOffset, R8(0x0215));
    };
    const auto tailFCB3 = [this] {
        W8(Reg::BG3HorizScrollOffset, R8(0x0214));
        W8(Reg::BG3HorizScrollOffset, R8(0x0215));
    };
    if (R8(Ram::Global_CurrentVBlankRoutinePath) == 0x20) {
        tailFCA7();
        return;
    }
    const uint8_t layer3 = R8(Ram::Level_Layer3BGFromHeader);
    if (layer3 == 0x01) {
        if (R8(0x02C1) == 0x1C) {
            // REP #$20: BG3's Y is Layer 1's less $0950, floored at 0.
            W16(0x02CC, 0x0000);
            const uint16_t y = R16(0x0216);
            if (y >= 0x0950) {
                W16(0x02CC, static_cast<uint16_t>(y - 0x0950));
            }
            W8(Reg::BG3VertScrollOffset, R8(0x02CC));
            W8(Reg::BG3VertScrollOffset, R8(0x02CD));
        } else {
            W8(Reg::BG3VertScrollOffset, 0x00);
            W8(Reg::BG3VertScrollOffset, 0x01);
        }
        tailFCB3();
        return;
    }
    if (layer3 == 0x08) {
        // CODE_20FC48: X at 1/8 of Layer 1's; $02C3 = Y - Y/8.
        W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(R16(0x0210) >> 3));
        const uint16_t y = R16(Ram::Global_ScratchRAM02);
        W16(0x02C3, static_cast<uint16_t>(y - (y >> 3)));
        W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM00));
        W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM01));
        W8(Reg::BG3VertScrollOffset, 0x17);
        W8(Reg::BG3VertScrollOffset, 0x00);
        return;
    }
    if (layer3 == 0x09) {
        // CODE_20FC7C: X at 1/4 of Layer 1's, Y at Layer 2's + $11.
        W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(R16(0x0210) >> 2));
        W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM00));
        W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM01));
        const unsigned lo = R8(0x0218) + 0x11u;
        W8(Reg::BG3VertScrollOffset, static_cast<uint8_t>(lo));
        W8(Reg::BG3VertScrollOffset, static_cast<uint8_t>(R8(0x0219) + (lo >> 8)));
        return;
    }
    tailFCA7();
}

void Game::WriteLayerScroll_CODE_20FCC0() {
    // CODE_20FCC0 ($20FCBF): the scroll registers for paths $C0, $00 and
    // $95, with each Layer 2/3 background's own parallax.
    W8(Reg::BG1HorizScrollOffset, R8(0x0210));
    W8(Reg::BG1HorizScrollOffset, R8(0x0211));
    // The shake offset is added to the low byte only (no carry into the
    // high byte) -- kept.
    const uint8_t bg1YLo = static_cast<uint8_t>(R8(0x0216) + R8(Ram::Level_ShakeLayer1YOffset));
    W8(Reg::BG1VertScrollOffset, bg1YLo);
    W8(Ram::Global_ScratchRAM02, bg1YLo);
    W8(Reg::BG1VertScrollOffset, R8(0x0217));
    W8(Ram::Global_ScratchRAM03, R8(0x0217));

    uint8_t layer3 = R8(Ram::Level_Layer3BGFromHeader);
    if (layer3 == 0x03 || layer3 == 0x04) {
        // CODE_20FCED
        if (R8(0x9C) == 0 && R8(0x037A) == 0) {
            ScrollLayer2_CODE_20FF4B();
        }
        W8(Reg::BG2HorizScrollOffset, R8(0x0353));
        W8(Reg::BG2HorizScrollOffset, R8(0x0354));
        W8(Reg::BG2VertScrollOffset, 0x3F);
        W8(Reg::BG2VertScrollOffset, 0x00);
        W8(Reg::BG3HorizScrollOffset, R8(0x0212));
        W8(Reg::BG3HorizScrollOffset, R8(0x0213));
        W8(Reg::BG3VertScrollOffset, R8(0x0218));
        W8(Reg::BG3VertScrollOffset, R8(0x0219));
        return;
    }

    // CODE_20FD26
    if (R8(Ram::Level_Layer2BGFromHeader) == 0x12) {
        if (R8(Ram::Level_Layer3BGFromHeader) != 0) {
            W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(R16(0x0210) >> 1));
            const uint16_t y = R16(Ram::Global_ScratchRAM02);
            W16(0x02C3, static_cast<uint16_t>(y - (y >> 3)));
            W8(Reg::BG2HorizScrollOffset, R8(Ram::Global_ScratchRAM00));
            W8(Reg::BG2HorizScrollOffset, R8(Ram::Global_ScratchRAM01));
            const unsigned lo = R8(0x02C3) + 0x20u;
            W8(Reg::BG2VertScrollOffset, static_cast<uint8_t>(lo));
            W8(Reg::BG2VertScrollOffset, static_cast<uint8_t>(R8(0x02C4) + (lo >> 8)));
        } else {
            // CODE_20FD6B
            W8(Reg::BG2VertScrollOffset, R8(0x02CC));
            W8(Reg::BG2VertScrollOffset, R8(0x02CD));
            W8(Reg::BG2HorizScrollOffset, R8(0x02CE));
            W8(Reg::BG2HorizScrollOffset, R8(0x02CF));
        }
        Layer3Scroll_CODE_20FEEE();
        return;
    }

    // CODE_20FD86
    W8(Reg::BG2HorizScrollOffset, R8(0x0212));
    W8(Reg::BG2HorizScrollOffset, R8(0x0213));
    W8(Reg::BG2VertScrollOffset, R8(0x0218));
    W8(Reg::BG2VertScrollOffset, R8(0x0219));
    layer3 = R8(Ram::Level_Layer3BGFromHeader);
    const auto bg3YFromLayer1 = [this] { // CODE_20FDB6
        W8(Reg::BG3VertScrollOffset, R8(Ram::Global_ScratchRAM02));
        W8(Reg::BG3VertScrollOffset, R8(Ram::Global_ScratchRAM03));
    };
    const auto bg3XFromLayer1 = [this] { // CODE_20FDC0
        W8(Reg::BG3HorizScrollOffset, R8(0x0210));
        W8(Reg::BG3HorizScrollOffset, R8(0x0211));
    };
    switch (layer3) {
        case 0x01:
            if (R8(0x02C1) == 0x34) {
                W8(Reg::BG3VertScrollOffset, 0x00);
                W8(Reg::BG3VertScrollOffset, 0x01);
            } else {
                bg3YFromLayer1();
            }
            bg3XFromLayer1();
            return;
        case 0x08: // CODE_20FDCD
            W8(Reg::BG3VertScrollOffset, 0x17);
            W8(Reg::BG3VertScrollOffset, 0x00);
            bg3XFromLayer1();
            return;
        case 0x05: // CODE_20FDDB
            W8(Reg::BG3VertScrollOffset, 0x00);
            W8(Reg::BG3VertScrollOffset, 0x00);
            bg3XFromLayer1();
            return;
        case 0x06: // CODE_20FDE7
            W8(Reg::BG3VertScrollOffset, 0x00);
            W8(Reg::BG3VertScrollOffset, 0x01);
            bg3XFromLayer1();
            return;
        case 0x07: { // CODE_20FDF5: BG2's Y is Layer 1's + $B8
            W16(Ram::Global_ScratchRAM04, static_cast<uint16_t>(0x00B8 + R16(Ram::Global_ScratchRAM02)));
            W8(Reg::BG2VertScrollOffset, R8(Ram::Global_ScratchRAM04));
            W8(Reg::BG2VertScrollOffset, R8(Ram::Global_ScratchRAM05));
            bg3YFromLayer1();
            bg3XFromLayer1();
            return;
        }
        case 0x02: { // CODE_20FE4B
            const uint16_t x = static_cast<uint16_t>(R16(0x0210) >> 2);
            W16(Ram::Global_ScratchRAM00, x);
            W16(0x0353, x);
            const uint16_t y = R16(Ram::Global_ScratchRAM02);
            W16(0x02C3, static_cast<uint16_t>(y - (y >> 3)));
            W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM00));
            W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM01));
            const unsigned lo = R8(0x02C3) + 0x20u;
            W8(Reg::BG3VertScrollOffset, static_cast<uint8_t>(lo));
            W8(Reg::BG3VertScrollOffset, static_cast<uint8_t>(R8(0x02C4) + (lo >> 8)));
            return;
        }
        case 0x09:
        case 0x0A:
        case 0x0F: { // CODE_20FE24
            W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(R16(0x0210) >> 2));
            W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM00));
            W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM01));
            const unsigned lo = R8(0x0218) + 0x11u;
            W8(Reg::BG3VertScrollOffset, static_cast<uint8_t>(lo));
            W8(Reg::BG3VertScrollOffset, static_cast<uint8_t>(R8(0x0219) + (lo >> 8)));
            return;
        }
        case 0x0E: // CODE_20FE86
            W8(Reg::BG3VertScrollOffset, R8(Ram::Global_ScratchRAM02));
            W8(Reg::BG3VertScrollOffset, R8(Ram::Global_ScratchRAM03));
            W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(R16(0x0210) >> 3));
            W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM00));
            W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_ScratchRAM01));
            return;
        case 0x0B: { // CODE_20FEAB
            if (R8(0x9C) == 0 && R8(0x037A) == 0) {
                ScrollLayer2_CODE_20FF4B();
            }
            const uint16_t y = R16(Ram::Global_ScratchRAM02);
            W16(0x02C3, static_cast<uint16_t>(y - (y >> 3)));
            W8(Reg::BG3HorizScrollOffset, R8(0x0353));
            W8(Reg::BG3HorizScrollOffset, R8(0x0354));
            const unsigned lo = R8(0x02C3) + 0x28u;
            W8(Reg::BG3VertScrollOffset, static_cast<uint8_t>(lo));
            W8(Reg::BG3VertScrollOffset, static_cast<uint8_t>(R8(0x02C4) + (lo >> 8)));
            return;
        }
        default:
            Layer3Scroll_CODE_20FEEE();
            return;
    }
}

void Game::Layer3Scroll_CODE_20FEEE() {
    // CODE_20FEEE ($20FEED): Layer 3's own position mirrors.
    W8(Reg::BG3HorizScrollOffset, R8(0x0214));
    W8(Reg::BG3HorizScrollOffset, R8(0x0215));
    W8(Reg::BG3VertScrollOffset, R8(0x021A));
    W8(Reg::BG3VertScrollOffset, R8(0x021B));
}

void Game::ScrollLayer2_CODE_20FF4B() {
    // CODE_20FF4B ($20FF4A): advance $0353-$0354 by the signed 4.4 speed at
    // $0351, the fraction in $0352.
    const uint8_t speed = R8(0x0351);
    const unsigned fraction = static_cast<uint8_t>(speed << 4) + R8(0x0352);
    W8(0x0352, static_cast<uint8_t>(fraction));
    const unsigned carry = fraction >> 8; // PHP / PLP around the next bit
    uint8_t whole = static_cast<uint8_t>(speed >> 4);
    uint8_t extend = 0x00;
    if (whole >= 0x08) {
        whole |= 0xF0;
        extend = 0xFF;
    }
    const unsigned lo = whole + R8(0x0353) + carry;
    W8(0x0353, static_cast<uint8_t>(lo));
    W8(0x0354, static_cast<uint8_t>(extend + R8(0x0354) + (lo >> 8)));
}

// --- uploads --------------------------------------------------------------------------

void Game::UploadOamAndGraphics_CODE_20F651() {
    // CODE_20F651 ($20F650): DB = $21, D = $4300 (the `.b` stores are
    // channel 0's registers). Animated tiles, the Battle Mode and BG3 fills,
    // the palette, then the OAM (CODE_20F94C).
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    // REP #$10. X is tracked because two Battle Mode DMAs start with
    // `STX $420B` and whatever X was left holding.
    uint16_t x = 0x1801;
    W16(Dma::Parameters(0), x);
    const uint8_t spriteBank = R8(0x0238);
    if (spriteBank != 0) {
        // CODE_20F671: twelve $40-byte sprite tile uploads, six to VRAM
        // $6000 from bank $0238 and six to $6100 from bank $0239.
        W8(Dma::SourceBank(0), spriteBank);
        W16(Reg::VRAMAddressLo, 0x6000);
        const uint16_t y = 0x0040;
        for (uint32_t source = 0x0220; source <= 0x022A; source += 2) {
            x = R16(source);
            W16(Dma::SourceLo(0), x);
            W16(Dma::SizeLo(0), y);
            W8(Reg::DMAEnable, 0x01);
        }
        W16(Reg::VRAMAddressLo, 0x6100);
        x = R16(0x0239);
        W16(Dma::SourceBank(0), x); // 16-bit: $4305 gets $023A, overwritten below
        for (uint32_t source = 0x022C; source <= 0x0236; source += 2) {
            x = R16(source);
            W16(Dma::SourceLo(0), x);
            W16(Dma::SizeLo(0), y);
            W8(Reg::DMAEnable, 0x01);
        }
        W8(0x0238, 0x00);
    }

    // CODE_20F704: Battle Mode's three WRAM-to-VRAM uploads.
    if (R8(Ram::TitleScreen_MenuSelectionIndex) == 0x03) {
        x &= 0x00FF; // SEP #$10
        if (R16(Ram::BattleMode_Mode2ScreenScrollVRAMAddressLo) != 0) {
            W16(Reg::VRAMAddressLo, R16(Ram::BattleMode_Mode2ScreenScrollVRAMAddressLo));
            W16(Dma::SourceLo(0), static_cast<uint16_t>(Ram::BattleMode_Mode2LayerScrollingDataTable));
            x = static_cast<uint8_t>(Ram::BattleMode_Mode2LayerScrollingDataTable >> 16);
            W8(Dma::SourceBank(0), static_cast<uint8_t>(x));
            W16(Dma::SizeLo(0), R16(Ram::BattleMode_Mode2ScreenScrollDataSizeLo));
            x = 0x01;
            W8(Reg::DMAEnable, static_cast<uint8_t>(x));
            W16(Ram::BattleMode_Mode2ScreenScrollVRAMAddressLo, 0x0000);
        }
        // CODE_20F733
        if (R16(Ram::BattleMode_ResultsScreenTilemapVRAMAddressLo) != 0) {
            W16(Reg::VRAMAddressLo, R16(Ram::BattleMode_ResultsScreenTilemapVRAMAddressLo));
            W16(Dma::SourceLo(0), static_cast<uint16_t>(Ram::BattleMode_ResultsScreenTilemapData));
            W16(Dma::SourceBank(0), static_cast<uint16_t>(Ram::BattleMode_ResultsScreenTilemapData >> 16));
            W16(Dma::SizeLo(0), 0x0800);
            W8(Reg::DMAEnable, static_cast<uint8_t>(x));
            W16(Ram::BattleMode_ResultsScreenTilemapVRAMAddressLo, 0x0000);
        }
        // CODE_20F755
        if (R16(Ram::BattleMode_UnusedTilemapVRAMAddressLo) != 0) {
            W16(Reg::VRAMAddressLo, R16(Ram::BattleMode_UnusedTilemapVRAMAddressLo));
            W16(Dma::SourceLo(0), static_cast<uint16_t>(Ram::BattleMode_UnusedTilemapData));
            W16(Dma::SourceBank(0), static_cast<uint16_t>(Ram::BattleMode_UnusedTilemapData >> 16));
            W16(Dma::SizeLo(0), 0x0800);
            W8(Reg::DMAEnable, static_cast<uint8_t>(x));
            W16(Ram::BattleMode_UnusedTilemapVRAMAddressLo, 0x0000);
        }
    }

    // CODE_20F77B: $02D1 bit 7 asks for the first $300 words of BG3's
    // tilemap (VRAM $5000) to be filled with $21FF, written to $02/$03 first.
    if (R8(0x02D1) & 0x80) {
        W16(Reg::VRAMAddressIncrementValue, 0x0000); // STZ.w $2115 (and $2116)
        W16(0x0002, 0x21FF);
        W16(Reg::VRAMAddressLo, 0x5000);
        W16(Dma::Parameters(0), 0x1808);
        W16(Dma::SourceBank(0), 0x0000);
        W16(Dma::SourceLo(0), 0x0002);
        W16(Dma::SizeLo(0), 0x0300);
        W8(Reg::DMAEnable, 0x01);
        W8(Reg::VRAMAddressIncrementValue, 0x80);
        W16(Dma::SizeLo(0), 0x0300);
        W16(Reg::VRAMAddressLo, 0x5000);
        W16(Dma::Parameters(0), 0x1908);
        W16(Dma::SourceLo(0), 0x0003);
        W8(Reg::DMAEnable, 0x01);
        W8(0x02D1, 0x01);
        // JMP CODE_20F924
    } else {
        // CODE_20F7CD: one queued upload -- VRAM address $023E, source
        // $0240-$0242, size $02CA.
        const uint16_t vram = R16(0x023E);
        if (vram != 0) {
            W16(Reg::VRAMAddressLo, vram);
            W8(Dma::SourceBank(0), R8(0x0242));
            W16(Dma::SourceLo(0), R16(0x0240));
            W16(Dma::SizeLo(0), R16(0x02CA));
            W8(Reg::DMAEnable, 0x01);
            W8(0x023E, 0x00);
            W8(0x023F, 0x00);
            KeepPackMapCharsStill(vram, R16(0x02CA)); // (not in the cartridge: pack maps only)
        }
        // CODE_20F7EF: SEP #$10.
        bool animate = false;       // fall into CODE_20F850
        bool spriteTilesOnly = false; // CODE_20F8A8 with X = 0
        if (R8(0x02D3) & 0x80) {
            animate = true;
        } else {
            const uint8_t setting = R8(Ram::Level_GraphicsAndPaletteSettingFromHeader);
            if (setting == 0) {
                // The map: world 3's drawbridges.
                const bool bridges = MapStyle(kFeatureDrawbridges, R8(Ram::Global_CurrentWorld) == 0x02);
                if (bridges && R8(0x02D7) == 0 && options_.drawbridges != 0) {
                    // Not in the cartridge: every bridge held one way. The
                    // frame's first $80 bytes are the bridge up and down
                    // (map tile $B1, lowered in frame 1), its second the
                    // bridge across ($B2, lowered in frame 0).
                    const bool lowered = options_.drawbridges == 2;
                    const uint8_t halves[2] = {static_cast<uint8_t>(lowered ? 1 : 0), static_cast<uint8_t>(lowered ? 0 : 1)};
                    for (uint8_t h = 0; h < 2; ++h) {
                        W16(Reg::VRAMAddressLo, static_cast<uint16_t>(0x2320 + h * 0x40));
                        W16(Dma::SizeLo(0), 0x0080);
                        W8(Dma::SourceBank(0), kBank47Graphics);
                        W8(Dma::SourceHi(0), R8(kDrawbridgeAnimationPtrs + halves[h]));
                        W8(Dma::SourceLo(0), static_cast<uint8_t>(kDrawbridgeSourceLo + h * 0x80));
                        W8(Reg::DMAEnable, 0x01);
                    }
                } else if (bridges && R8(0x02D7) == 0) {
                    const uint8_t frame = R8(Ram::Overworld_DrawbridgeState);
                    W16(Reg::VRAMAddressLo, 0x2320);
                    W16(Dma::SizeLo(0), 0x0100);
                    W8(Dma::SourceBank(0), kBank47Graphics);
                    W8(Dma::SourceHi(0), R8(kDrawbridgeAnimationPtrs + frame));
                    W8(Dma::SourceLo(0), kDrawbridgeSourceLo);
                    W8(Reg::DMAEnable, 0x01);
                }
            } else if (setting == 0x07) {
                // nothing
            } else if (setting < 0x0F) {
                // CODE_20F849
                if (R8(Ram::Level_PSwitchTimer) != 0) {
                    spriteTilesOnly = true;
                } else {
                    animate = true;
                }
            } else if (setting == 0x11) {
                UploadAnimatedTiles_CODE_20F9C5();
            } else if (setting < 0x13 || setting == 0x16 || setting == 0x2C) {
                // nothing
            } else {
                if (R8(Ram::Level_PSwitchTimer) != 0) {
                    spriteTilesOnly = true;
                } else {
                    animate = true;
                }
            }
        }
        bool doSpriteTiles = spriteTilesOnly;
        uint8_t spriteFrame = 0;
        bool doLayer3 = spriteTilesOnly;
        if (animate) {
            // CODE_20F850: the ?-block and coin frames, two $80-byte halves.
            const uint8_t frame = static_cast<uint8_t>((R8(Ram::Level_CoinAndQuestionBlockAnimationFrameIndex) & 0x18) >> 3);
            W16(Reg::VRAMAddressLo, 0x2980);
            W8(Dma::SourceBank(0), kBank46Graphics);
            W8(Dma::SourceHi(0), R8(kDATA_21CA2C + frame));
            W8(Dma::SourceLo(0), 0x00);
            W8(Dma::SizeLo(0), 0x80); // 8-bit: the last DMA left $4306 at 0
            W8(Reg::DMAEnable, 0x01);
            W16(Reg::VRAMAddressLo, 0x2DC0);
            W8(Dma::SourceHi(0), R8(kDATA_21CA30 + frame));
            W8(Dma::SourceLo(0), 0x80);
            W8(Dma::SizeLo(0), 0x80);
            W8(Reg::DMAEnable, 0x01);
            W8(Ram::Level_CoinAndQuestionBlockAnimationFrameIndex,
               static_cast<uint8_t>(R8(Ram::Level_CoinAndQuestionBlockAnimationFrameIndex) + 1));
            const uint8_t request = R8(0x0245);
            doLayer3 = true;
            if (!(request & 0x80)) {
                doSpriteTiles = true;
                if (request != 0) {
                    if (R8(Ram::Global_AnimatedFGTileAnimationFrameIndex) == 0x04) {
                        W8(0x02B2, request);
                    }
                    spriteFrame = R8(0x02B2);
                }
            }
        }
        if (doSpriteTiles) {
            // CODE_20F8A8: $80 bytes of sprite tiles at VRAM $60C0.
            W16(Reg::VRAMAddressLo, 0x60C0);
            W8(Dma::SourceBank(0), kBank41Graphics);
            W8(Dma::SourceHi(0), R8(kDATA_21CA34 + spriteFrame));
            W8(Dma::SourceLo(0), R8(kDATA_21CA39 + spriteFrame));
            W8(Dma::SizeLo(0), 0x80);
            W8(Reg::DMAEnable, 0x01);
        }
        if (doLayer3) {
            // CODE_20F8C9: the animated Layer 3 backgrounds (1, 5, 6, 7 from
            // frame set 0; $0D from set 4), a frame every ten VBlanks.
            const uint8_t layer3 = R8(Ram::Level_Layer3BGFromHeader);
            uint8_t set = 0x00;
            bool upload = layer3 == 0x01 || layer3 == 0x05 || layer3 == 0x06 || layer3 == 0x07;
            if (!upload) {
                set = 0x04;
                upload = layer3 == 0x0D;
            }
            if (upload) {
                W8(0x0004, set);
                W16(Reg::VRAMAddressLo, 0x5A00);
                W16(Dma::SizeLo(0), 0x0100);
                uint8_t delay = static_cast<uint8_t>(R8(0x02C2) + 1);
                if (delay == 0x0A) {
                    W8(0x02C0, static_cast<uint8_t>((R8(0x02C0) + 1) & 0x03));
                    delay = 0x00;
                }
                W8(0x02C2, delay);
                const uint8_t index = static_cast<uint8_t>(R8(0x02C0) + R8(0x0004));
                W8(Dma::SourceBank(0), kBank38Graphics);
                W8(Dma::SourceHi(0), R8(kDATA_21CA40 + index));
                W8(Dma::SourceLo(0), 0x00);
                W8(Reg::DMAEnable, 0x01);
            }
        }
    }

    // CODE_20F924: the whole palette, on channel 1, when asked.
    if (R8(Ram::Global_UpdateEntirePaletteFlag) != 0) {
        W8(Reg::CGRAMAddress, 0x00);
        W16(Dma::Parameters(1), 0x2200);
        W16(Dma::SourceLo(1), static_cast<uint16_t>(PaletteMirror::LowByte(0)));
        W8(Dma::SourceBank(1), static_cast<uint8_t>(PaletteMirror::LowByte(0) >> 16));
        W16(Dma::SizeLo(1), 0x0200);
        W8(Reg::DMAEnable, 0x02);
        W8(Ram::Global_UpdateEntirePaletteFlag, 0x00);
    }
    // PLB, then CODE_20F94C.
    CompressOamAndUpload_CODE_20F94C();
}

void Game::UploadOam_CODE_20F64D() {
    // CODE_20F64D ($20F64C): PHD / BRL CODE_20F94C -- the OAM only.
    CompressOamAndUpload_CODE_20F94C();
}

void Game::UploadAnimatedTiles_CODE_20F9C5() {
    // CODE_20F9C5 ($20F9C4): the N-Spade game's animated tiles.
    const uint8_t x = R8(0x02D2);
    W16(Reg::VRAMAddressLo, 0x3060);
    W8(Dma::SourceBank(0), kBank43Graphics);
    W8(Dma::SourceHi(0), R8(kDATA_21CA48 + x));
    W8(Dma::SourceLo(0), R8(kDATA_21CA4C + x));
    W8(Dma::SizeLo(0), 0x80);
    W8(Reg::DMAEnable, 0x01);
}

void Game::CompressOamAndUpload_CODE_20F94C() {
    // CODE_20F94C ($20F94B): pack the 128 two-bit size/X-high entries of
    // SMB3_OAMTileSizeBuffer ($0A20) into the 32 bytes of the upper OAM
    // table ($0A00), four per byte, then DMA all $220 bytes of OAM.
    for (int y = 0x1C; y >= 0; y -= 4) {
        const uint32_t x = static_cast<uint32_t>(y) << 2;
        for (uint32_t k = 0; k < 4; ++k) {
            const uint32_t s = x + k * 4;
            uint8_t v = R8(OAMTileSizeBuffer::Slot(3) + s);
            v = static_cast<uint8_t>((v << 2) | R8(OAMTileSizeBuffer::Slot(2) + s));
            v = static_cast<uint8_t>((v << 2) | R8(OAMTileSizeBuffer::Slot(1) + s));
            v = static_cast<uint8_t>((v << 2) | R8(OAMTileSizeBuffer::Slot(0) + s));
            W8(UpperOAMBuffer::Slot(k) + static_cast<uint32_t>(y), v);
        }
    }
    W16(Reg::OAMAddressLo, 0x0000);
    W16(Dma::Parameters(0), 0x0400);
    W16(Dma::SourceLo(0), static_cast<uint16_t>(OAMBuffer::XDisp(0)));
    W16(Dma::SourceBank(0), 0x0000);
    W16(Dma::SizeLo(0), 0x0220);
    W8(Reg::DMAEnable, 0x01);
    RandoSendGuestTags();
    GuestPresent();
}

void Game::UploadLevelColumn_CODE_20FF07() {
    // CODE_20FF07 ($20FF06): the $400-byte Layer 1 column buffer at $7FA000
    // into whichever 32x32 screen (VRAM $0080 or $0480) Layer 1's X + $10
    // falls in.
    const unsigned lo = R8(0x0210) + 0x10u;
    const uint8_t screen = static_cast<uint8_t>((R8(0x0211) + (lo >> 8)) & 0x01);
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Dma::Parameters(0), 0x1801);
    W16(Dma::SizeLo(0), 0x0400);
    W16(Dma::SourceLo(0), 0xA000);
    W8(Dma::SourceBank(0), 0x7F);
    W16(Reg::VRAMAddressLo, screen != 0 ? 0x0480 : 0x0080);
    W8(Reg::DMAEnable, 0x01);
    W8(0x02BB, 0x00);
}

void Game::UploadTileRow_CODE_29E953() {
    // CODE_29E953 ($29E953): a queued tile row from $0382 -- $40 bytes, then
    // $2C more from $03C2 at the address + $0800 -- with VMAIN $81 (a
    // column). The VRAM address is $0380's word byte-swapped.
    if (R8(0x0380) & 0x80) {
        return;
    }
    const uint16_t address = static_cast<uint16_t>((R8(0x0380) << 8) | R8(0x0381));
    W16(Reg::VRAMAddressLo, address);
    W8(Reg::VRAMAddressIncrementValue, 0x81);
    W16(Dma::Parameters(0), 0x1801);
    W16(Dma::SourceLo(0), 0x0382);
    W8(Dma::SourceBank(0), 0x00);
    W16(Dma::SizeLo(0), 0x0040);
    W8(Reg::DMAEnable, 0x01);
    W16(Reg::VRAMAddressLo, static_cast<uint16_t>(address | 0x0800));
    W16(Dma::SourceLo(0), 0x03C2);
    W16(Dma::SizeLo(0), 0x002C);
    W8(Reg::DMAEnable, 0x01);
    W8(0x0380, 0xFF);
}

void Game::UploadTileRow_CODE_29E9A3() {
    // CODE_29E9A3 ($29E9A3): as CODE_29E953 from the $7F2000 queue, the
    // second half at the address + $0800 by addition, not ORA.
    if (R8(0x7F2000) & 0x80) {
        return;
    }
    W8(Reg::VRAMAddressIncrementValue, 0x81);
    const uint16_t address = static_cast<uint16_t>((R8(0x7F2000) << 8) | R8(0x7F2001));
    W16(Reg::VRAMAddressLo, address);
    W16(Dma::Parameters(0), 0x1801);
    W16(Dma::SourceLo(0), 0x2002);
    W8(Dma::SourceBank(0), 0x7F);
    W16(Dma::SizeLo(0), 0x0040);
    W8(Reg::DMAEnable, 0x01);
    W16(Reg::VRAMAddressLo, static_cast<uint16_t>(address + 0x0800));
    W16(Dma::SourceLo(0), 0x2042);
    W16(Dma::SizeLo(0), 0x002C);
    W8(Reg::DMAEnable, 0x01);
    W8(0x7F2000, 0xFF);
}

void Game::UploadTileRow_CODE_29E9F8() {
    // CODE_29E9F8 ($29E9F8): $40 bytes from $7F2002, VMAIN $80 (a row).
    if (R8(0x7F2000) & 0x80) {
        return;
    }
    W16(Reg::VRAMAddressLo, static_cast<uint16_t>((R8(0x7F2000) << 8) | R8(0x7F2001)));
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Dma::Parameters(0), 0x1801);
    W16(Dma::SourceLo(0), 0x2002);
    W8(Dma::SourceBank(0), 0x7F);
    W16(Dma::SizeLo(0), 0x0040);
    W8(Reg::DMAEnable, 0x01);
    W8(0x7F2000, 0xFF);
}

void Game::UploadTileRow_CODE_29EA32() {
    // CODE_29EA32 ($29EA32): $40 bytes from $0382, VMAIN $80.
    if (R8(0x0380) & 0x80) {
        return;
    }
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Reg::VRAMAddressLo, static_cast<uint16_t>((R8(0x0380) << 8) | R8(0x0381)));
    W16(Dma::Parameters(0), 0x1801);
    W16(Dma::SourceLo(0), 0x0382);
    W8(Dma::SourceBank(0), 0x00);
    W16(Dma::SizeLo(0), 0x0040);
    W8(Reg::DMAEnable, 0x01);
    W8(0x0380, 0xFF);
}

void Game::UploadBlockTile_CODE_29EA69() {
    // CODE_29EA69 ($29EA69): one 16x16 block -- two words at $036C:$036D,
    // two more a row ($20 words) below. Only the low byte of the address is
    // re-set for the second row, and `ADC #$20` has no carry into the high
    // byte -- kept.
    const uint8_t high = R8(0x036C);
    if (high & 0x80) {
        return;
    }
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W8(Reg::VRAMAddressHi, high);
    const uint8_t low = R8(0x036D);
    W8(Reg::VRAMAddressLo, low);
    const uint8_t nextRow = static_cast<uint8_t>(low + 0x20);
    W16(Reg::WriteToVRAMPortLo, R16(0x036E));
    W16(Reg::WriteToVRAMPortLo, R16(0x0370));
    W8(Reg::VRAMAddressLo, nextRow);
    W16(Reg::WriteToVRAMPortLo, R16(0x0372));
    W16(Reg::WriteToVRAMPortLo, R16(0x0374));
    W8(0x036C, 0xFF);
}

void Game::RollcallGraphics_CODE_20CFD9() {
    // CODE_20CFD9 ($20CFDC). `CMP #$FF / BEQ / BPL`: the BPL tests
    // $02D3 - $FF, i.e. $02D3 + 1, so only $7F-$FE go on.
    // Set to $80 by CODE_20D154, it steps once a VBlank: slots 0-4 (the
    // world's five $800-byte graphics files), 5 (its Layer 1 tilemap), 6
    // (the Layer 2 tilemap CODE_2A84B0 built), then $FF.
    const uint8_t state = R8(0x02D3);
    if (state == 0xFF || !(static_cast<uint8_t>(state + 1) & 0x80)) {
        return;
    }
    const uint8_t slot = static_cast<uint8_t>(state & 0x7F);
    if (slot == 0x05) {
        // CODE_20D024: the world's quarter of its four-world Layer 1
        // tilemap to VRAM $0400.
        W8(0x02D3, static_cast<uint8_t>(R8(0x02D3) + 1));
        W8(Reg::VRAMAddressIncrementValue, 0x80);
        W16(Dma::Parameters(0), 0x1801);
        W16(Dma::SizeLo(0), 0x0800);
        const uint8_t world = R8(Ram::WorldRollcall_CurrentWorld);
        const uint16_t block = static_cast<uint16_t>(world < 0x04 ? Ram::WorldRollcall_Layer1World1To4Tilemap
                                                                  : Ram::WorldRollcall_Layer1World5To8Tilemap);
        W16(Ram::Global_ScratchRAM00, block);
        W16(Dma::SourceLo(0), static_cast<uint16_t>(R16(kDATA_20CFD1 + ((world & 0x03) << 1)) + R16(Ram::Global_ScratchRAM00)));
        W8(Dma::SourceBank(0), static_cast<uint8_t>(Ram::WorldRollcall_Layer1World1To4Tilemap >> 16));
        W16(Reg::VRAMAddressLo, 0x0400);
        W8(Reg::DMAEnable, 0x01);
        return;
    }
    if (slot == 0x06) {
        // CODE_20D06C: the Layer 2 tilemap ($7F2000) to VRAM $0800; done.
        W8(0x02D3, 0xFF);
        W16(Reg::VRAMAddressLo, 0x0800);
        W8(Reg::VRAMAddressIncrementValue, 0x80);
        W16(Dma::Parameters(0), 0x1801);
        W16(Dma::SourceLo(0), 0x2000);
        W8(Dma::SourceBank(0), 0x7F);
        W16(Dma::SizeLo(0), 0x0600);
        W8(Reg::DMAEnable, 0x01);
        return;
    }
    // CODE_20CFEF: a graphics slot, $800 bytes from the world's file.
    W8(Ram::Global_ScratchRAM00, static_cast<uint8_t>(slot << 1));
    const uint8_t x = static_cast<uint8_t>(R8(kDATA_20CFC2 + slot) + R8(Ram::WorldRollcall_CurrentWorld));
    W8(Ram::Global_ScratchRAM0F, R8(kWorldRollcallScreenGraphicsPtrBank + x));
    W8(Ram::Global_ScratchRAM0E, R8(kWorldRollcallScreenGraphicsPtrHi + x));
    W8(Ram::Global_ScratchRAM0D, 0x00);
    W16(Ram::Global_ScratchRAM0B, 0x0800);
    DmaDataToVram(static_cast<uint16_t>(0x2000 + R16(kDATA_20CFC7 + R8(Ram::Global_ScratchRAM00))));  // SMB3_CopyOfDMADataToVRAM_Main
    W8(0x02D3, static_cast<uint8_t>(R8(0x02D3) + 1));
}

void Game::RollcallTilemap_CODE_20CF66() {
    // CODE_20CF66 ($20CF69): DEC $C2, then SMB3_ExecutePtr_Absolute through
    // DATA_20CF6E -- CODE_20D117 for the main code's request 1, CODE_20D154
    // for 2. (The ExecutePtr's $03 -- the caller's Y -- is not written: see
    // ExecutePtrAbsoluteScratch.)
    const uint8_t request = static_cast<uint8_t>(R8(0xC2) - 1);
    W8(0xC2, request);
    ExecutePtrAbsoluteScratch(kDATA_20CF6E, request);
    switch (request) {
        case 0x00:
            RollcallCurtainRow_CODE_20D117();
            return;
        case 0x01:
            // CODE_20D154: the roll call's state steps on, and CODE_20CFD9
            // starts the next world's uploads (this same VBlank).
            W8(Ram::WorldRollcall_CurrentState, static_cast<uint8_t>(R8(Ram::WorldRollcall_CurrentState) + 1));
            W8(0x02D3, 0x80);
            return;
        default:
            // $C2 >= 3: the ROM jumps through whatever follows the table.
            Stub("CODE_20CF66 past DATA_20CF6E", "never on the cartridge's own paths");
            return;
    }
}

void Game::RollcallCurtainRow_CODE_20D117() {
    // CODE_20D117 ($20D11A): one row of 32 curtain words at VRAM $46:$47;
    // $44 counts the rows, then the roll call's state steps on.
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W8(Reg::VRAMAddressLo, R8(0x47));  // `LDA $46 / XBA / STA $2116` (16-bit)
    W8(Reg::VRAMAddressHi, R8(0x46));
    for (int y = 0x1F; y >= 0; --y) {
        W16(Reg::WriteToVRAMPortLo, kRollcallCurtainTile);
    }
    const uint8_t rows = static_cast<uint8_t>(R8(0x44) - 1);
    W8(0x44, rows);
    if (rows & 0x80) {
        W8(Ram::WorldRollcall_CurrentState, static_cast<uint8_t>(R8(Ram::WorldRollcall_CurrentState) + 1));
        return;
    }
    // CODE_20D2BE: the next row, skipping $1400-$17FF.
    const unsigned lo = R8(0x47) + 0x20u;
    W8(0x47, static_cast<uint8_t>(lo));
    const uint8_t hi = static_cast<uint8_t>(R8(0x46) + (lo >> 8));
    W8(0x46, hi);
    if (hi >= 0x18 || hi < 0x14) {
        return;
    }
    W8(0x46, 0x18);
    W8(0x47, static_cast<uint8_t>(R8(0x47) & 0x1F));
}

// --- the stripe uploader ----------------------------------------------------------

void Game::UploadStripeImage() {
    // SMB3_UploadStripeImage_Main ($29E8AB; listing line 103909): SMW's
    // stripe format at [$36]. Each entry: VRAM address (big-endian), then
    // a word whose top bit picks the increment (row/column), bit 6 a
    // one-tile run, and the low 14 bits the byte count - 1. $FF-or-more
    // (bit 7) as a first byte ends the list. Channel 1, 16-bit Y.
    const uint32_t base = R24(Ram::Global_StripeImageDataLo);
    auto at = [this, base](uint16_t y) { return R8((base + y) & 0xFFFFFF); };
    W8(Dma::SourceBank(1), R8(Ram::Global_StripeImageDataBank));
    uint16_t y = 0;
    uint8_t a = at(y);
    if (a & 0x80) {
        return;
    }
    W8(Ram::Global_ScratchRAM06, 0x00);
    for (;;) {
        // CODE_29E8BE
        W8(Ram::Global_ScratchRAM04, a);
        ++y;
        W8(Ram::Global_ScratchRAM03, at(y));
        ++y;
        const uint8_t flags = at(y);
        W8(Ram::Global_ScratchRAM07, static_cast<uint8_t>((flags & 0x80) ? 0x01 : 0x00)); // AND / ASL / ROL
        W8(Ram::Global_ScratchRAM05, static_cast<uint8_t>(flags & 0x40));
        W8(Dma::Parameters(1), static_cast<uint8_t>(((flags & 0x40) >> 3) | 0x01));
        W8(Dma::Destination(1), static_cast<uint8_t>(Reg::WriteToVRAMPortLo));
        W16(Reg::VRAMAddressLo, R16(Ram::Global_ScratchRAM03));
        const uint16_t word = static_cast<uint16_t>(at(y) | (at(static_cast<uint16_t>(y + 1)) << 8));
        uint16_t x = static_cast<uint16_t>((static_cast<uint16_t>((word << 8) | (word >> 8)) & 0x3FFF) + 1);
        W16(Dma::SizeLo(1), x);
        y = static_cast<uint16_t>(y + 2);
        W16(Dma::SourceLo(1), static_cast<uint16_t>(y + R16(Ram::Global_StripeImageDataLo)));
        if (R16(Ram::Global_ScratchRAM05) != 0) {
            // The run: the tile's low byte to $2118 with the increment on
            // the low write, then its high byte to $2119 -- two fixed-source
            // DMAs of half the count each.
            x = static_cast<uint16_t>((x + 1) >> 1);
            W16(Dma::SizeLo(1), x);
            W8(Dma::Parameters(1), static_cast<uint8_t>(R8(Ram::Global_ScratchRAM05) >> 3));
            W8(Reg::VRAMAddressIncrementValue, R8(Ram::Global_ScratchRAM07));
            W8(Reg::DMAEnable, 0x02);
            W8(Dma::Destination(1), static_cast<uint8_t>(Reg::WriteToVRAMPortHi));
            W16(Dma::SourceLo(1), static_cast<uint16_t>(y + R16(Ram::Global_StripeImageDataLo) + 1));
            W16(Reg::VRAMAddressLo, R16(Ram::Global_ScratchRAM03));
            W16(Dma::SizeLo(1), x);
            x = 0x0002;
        }
        // CODE_29E934
        W16(Ram::Global_ScratchRAM03, x);
        y = static_cast<uint16_t>(y + x);
        W8(Reg::VRAMAddressIncrementValue, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM07) | 0x80));
        W8(Reg::DMAEnable, 0x02);
        a = at(y);
        if (a & 0x80) {
            return; // SEP #$30 / RTL
        }
    }
}

// --- the APU ports ------------------------------------------------------------------

void Game::UpdateApuPorts_CODE_22E677() {
    // CODE_22E677 ($22E677): SoundCh1-3 and MusicCh1 ($1200-$1203) to
    // $2140-$2143. A channel with nothing new is cleared once the engine
    // has echoed back something other than what was sent, or after three
    // frames of waiting. The music port is re-sent for four frames while the
    // engine's echo disagrees. Sound $01/$05/$06/$4A toggles bit 7 ($120F)
    // so the same effect twice in a row still reads as a change.
    auto clearQueue = [this] {
        W8(Ram::Global_SoundCh1, 0x00);
        W8(Ram::Global_SoundCh2, 0x00);
        W8(Ram::Global_MusicCh1, 0x00);
        W8(Ram::Global_SoundCh3, 0x00);
    };

    // Port 0.
    uint8_t a = R8(Ram::Global_SoundCh1);
    bool send0 = true;
    if (a == 0) {
        if (R8(Reg::APUPort0) != R8(0x1204)) {
            W8(0x120A, static_cast<uint8_t>(R8(0x120A) + 1));
            send0 = R8(0x120A) >= 0x03;
        }
        a = 0x00;
    }
    if (send0) { // CODE_22E690
        W8(Reg::APUPort0, a);
        W8(0x1204, a);
        W8(0x120A, 0x00);
    }

    // CODE_22E699: port 1, compared on its low nybble.
    a = R8(Ram::Global_SoundCh2);
    bool send1 = true;
    if (a == 0) {
        if ((R8(Reg::APUPort1) & 0x0F) != R8(0x1205)) {
            W8(0x120B, static_cast<uint8_t>(R8(0x120B) + 1));
            send1 = R8(0x120B) >= 0x03;
        }
        a = 0x00;
    }
    if (send1) { // CODE_22E6B4
        W8(Reg::APUPort1, a);
        W8(0x1205, static_cast<uint8_t>(a & 0x0F));
        W8(0x120B, 0x00);
    }

    // CODE_22E6BF: port 2, the music.
    a = R8(Ram::Global_MusicCh1);
    if (a != 0) {
        W8(0x120C, 0x04);
        W8(Reg::APUPort2, a);
        if (a < static_cast<uint8_t>(Def::LevelMusic_StopMusicCommand)) {
            W8(0x1206, a);
        }
    } else if (R8(Reg::APUPort2) == R8(0x1206)) {
        // CODE_22E73A: counts down the re-sends; at 0 it writes the 0 it
        // just loaded and sets the counter back to 1.
        W8(0x120C, static_cast<uint8_t>(R8(0x120C) - 1));
        if (R8(0x120C) == 0) {
            W8(0x120C, 0x01);
            W8(Reg::APUPort2, 0x00);
        }
    }

    // CODE_22E6D3: port 3.
    a = R8(Ram::Global_SoundCh3);
    if (a == 0) {
        if ((R8(Reg::APUPort3) & 0x7F) != R8(0x1207)) {
            W8(0x120D, static_cast<uint8_t>(R8(0x120D) + 1));
            if (R8(0x120D) < 0x03) {
                clearQueue(); // CODE_22E71D
                return;
            }
        }
        // CODE_22E6EC
        W8(Reg::APUPort3, 0x00);
        W8(0x1207, 0x00);
        W8(0x120D, 0x00);
        clearQueue();
        return;
    }
    // CODE_22E6F9
    W8(0x1207, a);
    if (a == Def::Define_SMAS_Sound0063_Coin || a == Def::Define_SMAS_Sound0063_1up ||
        a == Def::Define_SMAS_Sound0063_ShootFireball || a == Def::Define_SMAS_Sound0063_CannonShoot) {
        // CODE_22E70C
        W8(Reg::APUPort3, static_cast<uint8_t>(a | R8(0x120F)));
        W8(0x120F, static_cast<uint8_t>(R8(0x120F) ^ 0x80));
        W8(0x120D, 0x00);
        clearQueue();
        return;
    }
    // CODE_22E72A
    W8(Reg::APUPort3, a);
    clearQueue();
}

} // namespace Games::SMB3
