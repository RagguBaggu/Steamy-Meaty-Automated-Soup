// SMB2U_VBlankRoutine and the routines it owns (the NMI half of the game).
//
// Runs on the HOST stack, after the game fiber has yielded, and only when
// NMI is enabled (Game::RunFrame). Line numbers are Routine_Macros_SMB2U.asm's;
// `$xxxxxx` are SMAS (USA) addresses from Tools/Smb2uIndex/labels.json. This
// whole routine sits in bank $11's shift -$5C region, so every CODE_1191xx
// name here is $5C above its cartridge address.
//
// Register widths matter throughout: where the original runs with a 16-bit
// accumulator or index a store writes two consecutive bytes (two PPU or DMA
// registers, two mirrors), and those are written as W16 or as two W8s in
// the original's order.

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {
constexpr uint8_t kForceBlank = 0x80; // ScreenDisplayRegister_SetForceBlank|MinBrightness00

// `LDA.b operand,x` with the direct page at `dp`: native mode, so D + the
// operand's low byte + X, wrapping in bank 0 and never within the page.
constexpr uint32_t DirectPageX(uint16_t dp, uint32_t operand, uint16_t x) {
    return static_cast<uint16_t>(dp + (operand & 0xFF) + x);
}
} // namespace

void Game::VBlankRoutine() {
    // SMB2U_VBlankRoutine_Main ($1191C2; line 42222). The SMAS arm: no
    // register save/restore prologue, the shell's NMI vector does that.
    // (The listing warns this routine uses scratch RAM that is not
    // VBlank-safe: $00-$07 are shared with the main loop. That is the
    // cartridge's behaviour and is kept -- plan section 1.1.)
    ++vblankCount_;
    bus_.Read8(Reg::NMIEnable); // LDA $4210: acknowledge the NMI
    W8(Reg::ScreenDisplayRegister, kForceBlank);
    W8(Reg::HDMAEnable, 0x00);
    DynamicGraphicsDma_CODE_138B2A();

    if (R8(Ram::Global_WaitForVBlankFlag) != 0) {
        // CODE_119216 ($1191BA): nobody armed a wait (a lag frame) --
        // restore the screen and do only the register half. The flag is
        // NOT decremented, so no waiter is released.
        W8(Reg::ScreenDisplayRegister, R8(Ram::Global_ScreenDisplayRegisteMirror));
        VBlank_CODE_1192B7();
        return;
    }

    UploadOamMode2AndPalette_CODE_11937D();
    UploadLevelPreviewOrPauseMenuGraphics();

    // BIT.w $0100: N = bit 7, V = bit 6.
    const uint8_t mode = R8(0x0100);
    if (!(mode & 0x80)) {
        // CODE_119204 ($1191A8): not in a level -- stripes only, Layer 1's
        // vertical scroll and shake cleared.
        UploadStripeImages_CODE_119523();
        W8(Ram::Global_Layer1YPosLo, 0x00);
        W8(Ram::Global_Layer1YPosHi, 0x00);
        W8(Ram::Level_ShakingLayer1DispYLo, 0x00);
        W8(0x04C7, 0x00);
    } else if (mode & 0x40) {
        // CODE_119245 ($1191E9): in a level.
        if (R8(Ram::Level_IsHorizontalLevelFlag) != 0 && R8(0x051E) != 0) {
            W8(0x051E, 0x00);
            W8(Ram::Global_ScratchRAM00, R8(0x00D2));
            W8(Ram::Global_ScratchRAM00 + 1, R8(0x00D1));
            W8(Ram::Global_ScratchRAM00 + 2, 0x00);
        }
        // CODE_11925D
        UploadStripeImages_CODE_119523();
        UpdateLayer2Tilemap(); // LayerStreamers.cpp
        UpdateLayer3Tilemap();
        uint8_t a = static_cast<uint8_t>(0xB0 | R8(Ram::Global_Layer1XPosHi));
        if (R8(Ram::Level_IsHorizontalLevelFlag) == 0) { // LDY / BNE CODE_119275
            a = static_cast<uint8_t>((a & 0xFE) | R8(Ram::Global_Layer1YPosHi));
        }
        // CODE_119275
        W8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror, static_cast<uint8_t>(a & 0x80));
        W8(Ram::Global_FrameCounter, static_cast<uint8_t>(R8(Ram::Global_FrameCounter) + 1));
        const uint8_t flash = static_cast<uint8_t>(R8(Ram::Global_BossFlashingPaletteIndex) + 1);
        W8(Ram::Global_BossFlashingPaletteIndex, flash);
        if (flash >= 0x06) { // CMP #$06 / BCC
            W8(Ram::Global_BossFlashingPaletteIndex, 0x00);
        }
    } else {
        // BRA CODE_1191F0 ($119194): bit 7 set, bit 6 clear -- screen back
        // on, NMI state from the mirror (+ auto-joypad), release the waiter,
        // registers. No stripe upload and no CODE_119288 on this path.
        W8(Reg::ScreenDisplayRegister, R8(Ram::Global_ScreenDisplayRegisteMirror));
        WriteNmiTimen(static_cast<uint8_t>((R8(Ram::Global_IRQNMIAndJoypadEnableFlagsMirror) & 0x80) | 0x01));
        W8(Ram::Global_WaitForVBlankFlag, static_cast<uint8_t>(R8(Ram::Global_WaitForVBlankFlag) - 1));
        VBlank_CODE_1192B7();
        return;
    }

    // CODE_119288 ($11922C): reset the Layer 3 queues at $7F0000 and the
    // stripe table (unless a stripe image was requested this frame).
    W8(0x7F0000, 0x00);
    W8(0x7F0001, 0x00);
    W8(Ram::Global_Layer3BGStripeImageUploadIndexLo, 0x00);
    W8(Ram::Global_Layer3BGStripeImageUploadIndexHi, 0x00);
    W8(0x7F0002, 0xFF); // DEC: A $00 -> $FF
    W8(Ram::Global_Layer3TilemapStripeImageUploadTable, 0xFF);
    if (R8(Ram::Global_StripeImageToUpload) == 0) {
        W8(Ram::Global_StripeImageUploadIndexLo, 0x00);
        W8(Ram::Global_StripeImageUploadIndexHi, 0x00);
        W8(StripeImageUploadTable::LowByte(0), 0xFF);
    }
    // CODE_1192B2
    W8(Ram::Global_StripeImageToUpload, 0x00);
    W8(Ram::Global_WaitForVBlankFlag, static_cast<uint8_t>(R8(Ram::Global_WaitForVBlankFlag) - 1));
    VBlank_CODE_1192B7();
}

void Game::VBlank_CODE_1192B7() {
    // CODE_1192B7 ($11925B). PHD; D = $2100, so the `.b` stores are PPU
    // registers.
    W8(Reg::BG1HorizScrollOffset, R8(Ram::Global_Layer1XPosLo));
    W8(Reg::BG1HorizScrollOffset, R8(Ram::Global_Layer1XPosHi));
    // CLC / ADC: the shake is added to the low byte only; the carry is
    // dropped (the high byte is stored unadjusted).
    W8(Reg::BG1VertScrollOffset,
       static_cast<uint8_t>(R8(Ram::Global_Layer1YPosLo) + R8(Ram::Level_ShakingLayer1DispYLo)));
    W8(Reg::BG1VertScrollOffset, R8(Ram::Global_Layer1YPosHi));
    W8(Reg::BG2HorizScrollOffset, R8(Ram::Global_Layer2XPosLo));
    W8(Reg::BG2HorizScrollOffset, R8(Ram::Global_Layer2XPosHi));
    W8(Reg::BG2VertScrollOffset, R8(Ram::Global_Layer2YPosLo));
    W8(Reg::BG2VertScrollOffset, R8(Ram::Global_Layer2YPosHi));
    W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_Layer3XPosLo));
    W8(Reg::BG3HorizScrollOffset, R8(Ram::Global_Layer3XPosHi));
    W8(Reg::BG3VertScrollOffset, R8(Ram::Global_Layer3YPosLo));
    W8(Reg::BG3VertScrollOffset, R8(Ram::Global_Layer3YPosHi));

    // REP #$10: the LDX/STX pairs move two mirrors into two registers.
    W8(Reg::BG1And2WindowMaskSettings, R8(Ram::Global_BG1And2WindowMaskSettingsMirror));
    W8(Reg::BG1And2WindowMaskSettings + 1, R8(Ram::Global_BG1And2WindowMaskSettingsMirror + 1));
    W8(Reg::ObjectAndColorWindowSettings, R8(Ram::Global_ObjectAndColorWindowSettingsMirror));
    W8(Reg::ColorMathInitialSettings, R8(Ram::Global_ColorMathInitialSettingsMirror));
    W8(Reg::ColorMathInitialSettings + 1, R8(Ram::Global_ColorMathInitialSettingsMirror + 1));
    W8(Reg::MainScreenWindowMask, R8(Ram::Global_MainScreenWindowMaskMirror));
    W8(Reg::MainScreenWindowMask + 1, R8(Ram::Global_MainScreenWindowMaskMirror + 1));
    W8(Reg::FixedColorData, R8(Ram::Global_FixedColorData1Mirror));
    W8(Reg::FixedColorData, R8(Ram::Global_FixedColorData2Mirror));
    W8(Reg::FixedColorData, R8(Ram::Global_FixedColorData3Mirror));
    W8(Reg::MainScreenLayers, R8(Ram::Global_MainScreenLayersMirror));
    W8(Reg::MainScreenLayers + 1, R8(Ram::Global_MainScreenLayersMirror + 1));
    W8(Reg::BG1AddressAndSize, R8(Ram::Global_BG1AddressAndSize));
    W8(Reg::BGModeAndTileSizeSetting, R8(Ram::Global_BGModeAndTileSizeSetting));
    // SEP #$10

    const uint8_t vcount = R8(Ram::Global_VCountTimerLo);
    if (vcount != 0) {
        if (vcount != 0xBE) {
            // BG2 above the split scrolls at a quarter of the camera:
            // (CameraXPosHi:Layer1XPosLo) >> 2, 16-bit (XBA / REP #$20 /
            // LSR / LSR), stored low then high.
            const uint16_t camera = static_cast<uint16_t>(
                (R8(Ram::Global_CameraXPosHi) << 8) | R8(Ram::Global_Layer1XPosLo));
            const uint16_t quarter = static_cast<uint16_t>(camera >> 2);
            W8(Reg::BG2HorizScrollOffset, static_cast<uint8_t>(quarter & 0xFF));
            W8(Reg::BG2HorizScrollOffset, static_cast<uint8_t>(quarter >> 8));
        }
        // CODE_119350 ($1192F4): arm the V-count IRQ for this frame.
        bus_.Read8(Reg::IRQEnable); // LDX $4211: acknowledge
        W8(Reg::VCountTimerLo, R8(Ram::Global_VCountTimerLo));
        W8(Reg::VCountTimerHi, 0x00);
        W8(Reg::HCountTimerLo, 0x00);
        W8(Reg::HCountTimerHi, 0x00);
        WriteNmiTimen(0xA1);
    }

    // CODE_119367 ($11930B): PLD.
    W8(Reg::ScreenDisplayRegister, R8(Ram::Global_ScreenDisplayRegisteMirror));
    W8(Reg::HDMAEnable, R8(Ram::Global_HDMAEnableMirror));
    LevelTileAnimations();
    UpdateApuPorts_CODE_119640();
    // PLB / RTL
}

void Game::UploadOamMode2AndPalette_CODE_11937D() {
    // CODE_11937D ($119321; line 42319).
    CompressOamHighTable_CODE_1193F8();
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    // REP #$20, D = $4300 (DMA registers). STZ.w $2102 is 16-bit: OAM
    // address and priority rotation both cleared.
    W16(Reg::OAMAddressLo, 0x0000);
    // #(!REGISTER_OAMDataWritePort&$0000FF<<8)+$00 = $0400, left to right:
    // parameters $00, destination $04 ($2104).
    W16(Dma::Parameters(0), static_cast<uint16_t>(((Reg::OAMDataWritePort & 0x0000FF) << 8) + 0x00));
    W16(Dma::SourceLo(0), static_cast<uint16_t>(OAMBuffer::XDisp(0) & 0xFFFF));
    W16(Dma::SourceBank(0), 0x0000); // STZ.b under REP #$20: SourceBank and SizeLo
    W16(Dma::SizeLo(0), 0x0220);
    W8(Reg::DMAEnable, 0x01); // LDY #$01 / STY
    RandoSendGuestTags(); // not in the cartridge: GuGFX's tags travel with the OAM (Randomizer.cpp)
    GuestPresent();       // and guest enemies' sprites (GuestHost.cpp)
    if (R8(Ram::Level_UseVaseInteriorWindowHDMAFlag) != 0) {
        W16(Hdma::SourceLo(7), static_cast<uint16_t>(Ram::Level_VaseInteriorWindowHDMATable & 0xFFFF));
    }
    // CODE_1193AF: the Mode 2 offset table, when one is live.
    const uint16_t mode2Vram = R16(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo);
    if (mode2Vram != 0) {
        W16(Reg::VRAMAddressLo, mode2Vram);
        // ($2118 & $FF) << 8, then + $01: parameters $01, destination $18.
        W16(Dma::Parameters(0), static_cast<uint16_t>(((Reg::WriteToVRAMPortLo & 0x0000FF) << 8) + 0x01));
        W16(Dma::SourceLo(0), static_cast<uint16_t>(Ram::TitleScreen_Mode2LayerScrollingDataTable & 0xFFFF));
        W8(Dma::SourceBank(0), static_cast<uint8_t>(Ram::TitleScreen_Mode2LayerScrollingDataTable >> 16));
        W16(Dma::SizeLo(0), R16(Ram::TitleScreen_Mode2ScreenScrollDataSizeLo));
        W8(Reg::DMAEnable, 0x01);
    }
    // CODE_1193CF: SEP #$20. The whole palette, when flagged.
    if (R8(Ram::Global_UpdateEntirePaletteFlag) != 0) {
        W8(Reg::CGRAMAddress, 0x00);
        W16(Dma::Parameters(0), static_cast<uint16_t>(((Reg::WriteToCGRAMPort & 0x0000FF) << 8) + 0x00));
        W16(Dma::SourceLo(0), static_cast<uint16_t>(PaletteMirror::LowByte(0) & 0xFFFF));
        W8(Dma::SourceBank(0), static_cast<uint8_t>(PaletteMirror::LowByte(0) >> 16));
        W16(Dma::SizeLo(0), 0x0200);
        W8(Reg::DMAEnable, 0x01);
    }
    // CODE_1193F1
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x00);
    // PLD / RTS
}

void Game::UploadLevelPreviewOrPauseMenuGraphics() {
    // SMB2U_UploadLevelPreviewOrPauseMenuGraphics_Main ($138A10), under
    // REP #$20 with 8-bit X. Two independent uploads:
    //  - while UploadLevelPreviewGraphicsIndex counts down from $10, one
    //    $200-byte chunk of the preview/character-select BG graphics a
    //    frame, from DATA_1389C0/E0/F0 (manifest SMB2U_PreviewGfxTables);
    //  - the pause menu's graphics, when its flag is set (1: the menu's
    //    tiles, 2: the standard enemies back).
    constexpr uint32_t kDATA_1389C0 = 0x1389C0; // source addresses
    constexpr uint32_t kDATA_1389E0 = 0x1389E0; // source banks
    constexpr uint32_t kDATA_1389F0 = 0x1389F0; // VRAM addresses
    const uint32_t s = Ram::Global_ScratchRAM00;
    const uint16_t index = static_cast<uint16_t>(R16(Ram::Global_UploadLevelPreviewGraphicsIndex) & 0x00FF);
    if (index != 0) {
        // DEC.w under REP #$20 decrements the whole word.
        W16(Ram::Global_UploadLevelPreviewGraphicsIndex,
            static_cast<uint16_t>(R16(Ram::Global_UploadLevelPreviewGraphicsIndex) - 1));
        uint8_t x = static_cast<uint8_t>(index - 1); // DEC / TAX (8-bit X)
        // LDA.l DATA_1389E0,x / STA.b $0F -- a 16-bit load and store: the
        // next entry's bank byte lands in $10, which is
        // RAM_SMB2U_Global_FrameCounter. A retail side effect, kept.
        W16(s + 0x0F, R16(kDATA_1389E0 + x));
        x = static_cast<uint8_t>(x << 1); // TXA / ASL / TAX
        W16(s + 0x0D, R16(kDATA_1389C0 + x));
        W16(s + 0x0B, 0x0200);
        UploadVram_CODE_138AC4(R16(kDATA_1389F0 + x));
    }
    // CODE_138A3A
    const uint16_t pause = static_cast<uint16_t>(R16(Ram::Global_HandlePauseMenuGraphicsUploadFlag) & 0x00FF);
    if (pause != 0) {
        // Read from the routine's own operands in the cartridge: flag 2 is
        // SMB2U_UncompressedGFX_Sprite_StandardEnemies, anything else
        // SMB2U_UncompressedGFX_PauseMenu.
        const uint32_t source = pause == 0x0002 ? 0x16D000 : 0x1AE000;
        W16(s + 0x0D, static_cast<uint16_t>(source & 0xFFFF));
        W8(s + 0x0F, static_cast<uint8_t>(source >> 16)); // STX (8-bit)
        W16(s + 0x0B, 0x0800);
        UploadVram_CODE_138AC4(0x7000); // CODE_138AE7, a duplicate of CODE_138AC4
    }
    // CODE_138A62: SEP #$20
    W8(Ram::Global_HandlePauseMenuGraphicsUploadFlag, 0x00);
}

void Game::CompressOamHighTable_CODE_1193F8() {
    // CODE_1193F8 ($11939C; line 42373). D = $0A00 (the upper OAM table),
    // so `LDA.b SMB2U_OAMTileSizeBuffer[$k].Slot,x` reads D + low byte of
    // that address + X. Packs four 2-bit size/X-high entries per byte, 16
    // entries per pass, for Y = $1C down to 0 by 4. All 8-bit.
    constexpr uint16_t kDP = 0x0A00;
    for (int y = 0x1C; y >= 0; y -= 4) {
        const uint16_t x = static_cast<uint16_t>(static_cast<uint8_t>(y << 2)); // TYA / ASL / ASL / TAX
        for (int k = 0; k < 4; ++k) {
            const int s = 4 * k;
            auto size = [&](int i) { return R8(DirectPageX(kDP, OAMTileSizeBuffer::Slot(i), x)); };
            uint8_t b = size(s + 3);
            b = static_cast<uint8_t>((b << 2) | size(s + 2));
            b = static_cast<uint8_t>((b << 2) | size(s + 1));
            b = static_cast<uint8_t>((b << 2) | size(s + 0));
            W8(UpperOAMBuffer::Slot(static_cast<uint32_t>(k)) + static_cast<uint32_t>(y), b);
        }
    }
}

void Game::UploadStripeImages_CODE_119523() {
    // CODE_119523 ($1194C7; line 2215): the stripe-image loader. Each record
    // is `hi lo` VRAM address, then a 16-bit big-endian header -- bit 15 =
    // increment by 32, bit 14 = fill, bits 13-0 = length-1 -- then the
    // data; a byte with bit 7 set where an address would start ends the
    // list. Y is 16-bit throughout (REP #$10).
    const uint32_t s = Ram::Global_ScratchRAM00;
    W8(Dma::SourceBank(1), R8(Ram::Global_StripeImageDataBank));
    const uint32_t ptr = static_cast<uint32_t>(R8(Ram::Global_StripeImageDataLo) |
                                               (R8(Ram::Global_StripeImageDataHi) << 8) |
                                               (R8(Ram::Global_StripeImageDataBank) << 16));
    auto rd = [&](uint16_t y) { return bus_.Read8((ptr + y) & 0xFFFFFF); };

    uint16_t y = 0;
    uint8_t a = rd(y);
    if (a & 0x80) {
        return; // BMI CODE_119520
    }
    W8(s + 0x06, 0x00);
    for (;;) {
        // CODE_119533
        W8(s + 0x04, a);
        ++y;
        W8(s + 0x03, rd(y));
        ++y;
        const uint8_t header = rd(y);
        W8(s + 0x07, (header & 0x80) ? 0x01 : 0x00); // AND #$80 / ASL / ROL
        const uint8_t fill = static_cast<uint8_t>(header & 0x40);
        W8(s + 0x05, fill);
        W8(Dma::Parameters(1), static_cast<uint8_t>((fill >> 3) | 0x01));
        W8(Dma::Destination(1), static_cast<uint8_t>(Reg::WriteToVRAMPortLo & 0xFF));
        // REP #$20
        W16(Reg::VRAMAddressLo, R16(s + 0x03));
        const uint16_t word = static_cast<uint16_t>(rd(y) | (rd(static_cast<uint16_t>(y + 1)) << 8));
        uint16_t x = static_cast<uint16_t>((static_cast<uint16_t>((word << 8) | (word >> 8)) & 0x3FFF) + 1); // XBA / AND / TAX / INX
        W16(Dma::SizeLo(1), x);
        y = static_cast<uint16_t>(y + 2);
        W16(Dma::SourceLo(1), static_cast<uint16_t>(y + R16(Ram::Global_StripeImageDataLo)));
        if (R16(s + 0x05) != 0) { // LDA.b $05 is 16-bit: $05 and $06 ($06 is zero)
            // Fill: low bytes then high bytes, each a fixed-source DMA.
            x = static_cast<uint16_t>((x + 1) >> 1); // INX / TXA / LSR / TAX
            W16(Dma::SizeLo(1), x);
            // SEP #$20
            W8(Dma::Parameters(1), static_cast<uint8_t>(R8(s + 0x05) >> 3));
            W8(Reg::VRAMAddressIncrementValue, R8(s + 0x07));
            W8(Reg::DMAEnable, 0x02);
            W8(Dma::Destination(1), static_cast<uint8_t>(Reg::WriteToVRAMPortHi & 0xFF));
            // REP #$21: 16-bit, carry clear; then INC.
            W16(Dma::SourceLo(1), static_cast<uint16_t>(y + R16(Ram::Global_StripeImageDataLo) + 1));
            W16(Reg::VRAMAddressLo, R16(s + 0x03));
            W16(Dma::SizeLo(1), x);
            x = 0x0002;
        }
        // CODE_1195A9: STX.b $03 is 16-bit ($03 and $04).
        W16(s + 0x03, x);
        y = static_cast<uint16_t>(y + R16(s + 0x03));
        // SEP #$20
        W8(Reg::VRAMAddressIncrementValue, static_cast<uint8_t>(R8(s + 0x07) | 0x80));
        W8(Reg::DMAEnable, 0x02);
        a = rd(y);
        if (a & 0x80) {
            return; // BMI CODE_1195C5
        }
    }
}

void Game::UpdateApuPorts_CODE_119640() {
    // CODE_119640 ($1195E4; line 2336): the four sound mirrors to the APU
    // ports. $1DE4-$1DE7 remember what each port was last given, $1DEA-
    // $1DED count frames a port has disagreed with it (reads return the
    // engine's echo -- Core/SpcSongProvider), and $1DEF toggles bit 7 on
    // the repeatable port-3 sounds so a repeat is still a *change*.
    auto clearRequests = [&] {
        W8(Ram::Global_SoundCh1, 0x00);
        W8(Ram::Global_SoundCh2, 0x00);
        W8(Ram::Global_MusicCh1, 0x00);
        W8(Ram::Global_SoundCh3, 0x00);
    };

    // Port 0.
    {
        uint8_t a = R8(Ram::Global_SoundCh1);
        bool write = true;
        if (a == 0) {
            if (R8(Reg::APUPort0) == R8(0x1DE4)) {
                a = 0x00; // BEQ CODE_119657
            } else {
                W8(0x1DEA, static_cast<uint8_t>(R8(0x1DEA) + 1));
                if (R8(0x1DEA) < 0x03) {
                    write = false; // BCC CODE_119662
                }
                a = 0x00;
            }
        }
        if (write) { // CODE_119659
            W8(Reg::APUPort0, a);
            W8(0x1DE4, a);
            W8(0x1DEA, 0x00);
        }
    }

    // Port 1 (CODE_119662): compared on its low nibble.
    {
        uint8_t a = R8(Ram::Global_SoundCh2);
        bool write = true;
        if (a == 0) {
            if (static_cast<uint8_t>(R8(Reg::APUPort1) & 0x0F) == R8(0x1DE5)) {
                a = 0x00;
            } else {
                W8(0x1DEB, static_cast<uint8_t>(R8(0x1DEB) + 1));
                if (R8(0x1DEB) < 0x03) {
                    write = false; // BCC CODE_119688
                }
                a = 0x00;
            }
        }
        if (write) { // CODE_11967D
            W8(Reg::APUPort1, a);
            W8(0x1DE5, static_cast<uint8_t>(a & 0x0F));
            W8(0x1DEB, 0x00);
        }
    }

    // Port 2 (CODE_119688): music.
    {
        const uint8_t a = R8(Ram::Global_MusicCh1);
        if (a != 0) {
            W8(0x1DEC, 0x04);
            W8(Reg::APUPort2, a);
            if (a < Def::LevelMusic_StopMusicCommand) { // CMP / BCS CODE_11969C
                W8(0x1DE6, a);
            }
        } else {
            // CODE_119703: once the engine echoes the song back, count down
            // four frames and then clear the port.
            if (R8(Reg::APUPort2) == R8(0x1DE6)) {
                W8(0x1DEC, static_cast<uint8_t>(R8(0x1DEC) - 1));
                const uint8_t left = R8(0x1DEC);
                if (left == 0) {
                    W8(0x1DEC, static_cast<uint8_t>(R8(0x1DEC) + 1));
                    W8(Reg::APUPort2, left);
                }
            }
        }
    }

    // Port 3 (CODE_11969C).
    const uint8_t a = R8(Ram::Global_SoundCh3);
    if (a == 0) {
        if (static_cast<uint8_t>(R8(Reg::APUPort3) & 0x7F) != R8(0x1DE7)) {
            W8(0x1DED, static_cast<uint8_t>(R8(0x1DED) + 1));
            if (R8(0x1DED) < 0x03) {
                clearRequests(); // BCC CODE_1196E6
                return;
            }
        }
        // CODE_1196B5
        W8(Reg::APUPort3, 0x00);
        W8(0x1DE7, 0x00);
        W8(0x1DED, 0x00);
        clearRequests();
        return;
    }
    // CODE_1196C2
    W8(0x1DE7, a);
    if (a == Def::Define_SMAS_Sound0063_Coin || a == Def::Define_SMAS_Sound0063_1up ||
        a == Def::Define_SMAS_Sound0063_ShootFireball || a == Def::Define_SMAS_Sound0063_CannonShoot) {
        // CODE_1196D5: repeatable sounds carry the toggling bit 7.
        W8(Reg::APUPort3, static_cast<uint8_t>(a | R8(0x1DEF)));
        W8(0x1DEF, static_cast<uint8_t>(R8(0x1DEF) ^ 0x80));
        W8(0x1DED, 0x00);
        clearRequests();
        return;
    }
    // CODE_1196F3
    W8(Reg::APUPort3, a);
    clearRequests();
}

// ---------------------------------------------------------------------------
// CODE_138B2A and SMB2U_LevelTileAnimations (bank $13, lines 21920-22085)
// ---------------------------------------------------------------------------

namespace {

// The cartridge's operands and tables (the listing's graphics labels are
// placeholder incbins; these are the ROM's bytes, checked by
// Tools/Smb2uIndex/check_tables.py).
constexpr uint8_t kGFX_PlayerBank = 0x2F;         // SMB2U_UncompressedGFX_Player>>16
constexpr uint8_t kGFX_DynamicSpritesBank = 0x16; // SMB2U_UncompressedGFX_Sprite_DynamicSprites>>16
constexpr uint8_t kGFX_AnimatedSleepingMarioBank = 0x1A; // SMB2U_UncompressedGFX_AnimatedSleepingMario>>16
// DATA_138B0A / DATA_138B1A: the dynamic sprites' top and bottom rows by
// animation frame (words, little-endian).
constexpr uint8_t kDATA_138B0A[] = {0x00, 0xE0, 0xC0, 0xE0, 0x80, 0xE1, 0x40, 0xE2, 0x00, 0xE3, 0xC0, 0xE3, 0x80, 0xE4, 0x40, 0xE5}; // $138B0A
constexpr uint8_t kDATA_138B1A[] = {0x00, 0xE6, 0xC0, 0xE6, 0x80, 0xE7, 0x40, 0xE8, 0x00, 0xE9, 0xC0, 0xE9, 0x80, 0xEA, 0x40, 0xEB}; // $138B1A
// DATA_138BED: the animated foreground tiles' eight frames; DATA_138BFD the
// three $200-byte slices, DATA_138C03 where each goes in VRAM.
constexpr uint8_t kDATA_138BED[] = {0x00, 0xD0, 0x00, 0xD6, 0x00, 0xDC, 0x00, 0xE2, 0x00, 0xE8, 0x00, 0xEE, 0x00, 0xF4, 0x00, 0xFA}; // $138BED
constexpr uint8_t kDATA_138BFD[] = {0x00, 0x00, 0x00, 0x02, 0x00, 0x04}; // $138BFD
constexpr uint8_t kDATA_138C03[] = {0x00, 0x20, 0x00, 0x21, 0x00, 0x22}; // $138C03
// DATA_138C09: AnimatedTilesBank18 / Bank1D.
constexpr uint32_t kDATA_138C09 = 0x138C09;

uint16_t Word(const uint8_t* table, unsigned index) {
    return static_cast<uint16_t>(table[index * 2] | (table[index * 2 + 1] << 8));
}

} // namespace

void Game::DynamicGraphicsDma_CODE_138B2A() {
    // CODE_138B2A ($138B2A; line 21920), D = $4300. Its first test reads
    // the screen mirror as `LDY.b $FE` -- with D = $4300 that is $43FE,
    // open bus, which returns the last byte on the bus: the operand, $FE.
    // So the force-blank test never passes (a retail glitch, kept).
    const uint8_t openBus = 0xFE;
    if (openBus != (Hw::ScreenDisplayRegister_SetForceBlank | Hw::ScreenDisplayRegister_MinBrightness00)) {
        if (R8(0x0217) == 0) {
            if (R8(Ram::Ending_SleepingMarioAnimationIndex) != 0) {
                // CODE_138C7D: the sleeping Mario's frame, $800 bytes from
                // bank $1A to VRAM $2000.
                W8(Reg::VRAMAddressIncrementValue, 0x80);
                W16(Dma::Parameters(0), static_cast<uint16_t>(((Reg::WriteToVRAMPortLo & 0x0000FF) << 8) + 0x01));
                W16(Dma::SizeLo(0), 0x0800);
                W16(Reg::VRAMAddressLo, 0x2000);
                W16(Dma::SourceLo(0), R16(Ram::Global_TileAnimationSourceAddressLo));
                W8(Dma::SourceBank(0), kGFX_AnimatedSleepingMarioBank);
                W8(Reg::DMAEnable, 0x01);
            }
            return; // CODE_138B44
        }
    } else {
        return;
    }
    // CODE_138B48: the player's four 32-pixel rows and the dynamic sprites'
    // frame (channels 0-2 together), unless the pause menu owns VRAM; then
    // the level's animated tiles and the conveyor belt.
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    const uint16_t toVram = static_cast<uint16_t>(((Reg::WriteToVRAMPortLo & 0x0000FF) << 8) + 0x01);
    W16(Dma::Parameters(0), toVram);
    if (R8(Ram::Global_HandlePauseMenuGraphicsUploadFlag) == 0) {
        W16(Dma::Parameters(1), toVram);
        W16(Dma::Parameters(2), toVram);
        W8(Dma::SourceBank(0), kGFX_PlayerBank);
        W8(Dma::SourceBank(1), kGFX_PlayerBank);
        W8(Dma::SourceBank(2), kGFX_DynamicSpritesBank);
        W16(Dma::SizeLo(0), 0x0040);
        W16(Dma::SizeLo(1), 0x0040);
        W16(Dma::SizeLo(2), 0x00C0);
        W16(Reg::VRAMAddressLo, 0x6000);
        // LDA.w FrameCounter / AND #$0038 / LSR / LSR: the frame, as a word index.
        const unsigned frame = (R16(Ram::Global_FrameCounter) & 0x0038) >> 3;
        W16(Dma::SourceLo(0), R16(Ram::Player_TopHeadTileSourceAddressLo));
        W16(Dma::SourceLo(1), R16(Ram::Player_TopBodyTileSourceAddressLo));
        W16(Dma::SourceLo(2), Word(kDATA_138B0A, frame));
        W8(Reg::DMAEnable, 0x07);
        W16(Dma::SizeLo(0), 0x0040);
        W16(Dma::SizeLo(1), 0x0040);
        W16(Dma::SizeLo(2), 0x00C0);
        W16(Reg::VRAMAddressLo, 0x6100);
        W16(Dma::SourceLo(0), R16(Ram::Player_BottomHeadTileSourceAddressLo));
        W16(Dma::SourceLo(1), R16(Ram::Player_BottomBodyTileSourceAddressLo));
        W16(Dma::SourceLo(2), Word(kDATA_138B1A, frame));
        W8(Reg::DMAEnable, 0x07);
    }
    // CODE_138BBA
    W16(Dma::SizeLo(0), 0x0200);
    W16(Reg::VRAMAddressLo, R16(Ram::Global_TileAnimationVRAMAddressLo));
    W16(Dma::SourceLo(0), R16(Ram::Global_TileAnimationSourceAddressLo));
    const uint8_t bank = R8(Ram::Global_TileAnimationSourceAddressBank);
    W8(Dma::SourceBank(0), bank);
    W8(Reg::DMAEnable, 0x01);
    W16(Dma::SizeLo(0), 0x0040);
    W16(Reg::VRAMAddressLo, 0x22E0);
    W16(Dma::SourceLo(0), R16(Ram::Global_ConveyorBeltTileAnimationSourceAddressLo));
    W8(Dma::SourceBank(0), bank);
    W8(Reg::DMAEnable, 0x01);
}

void Game::SetSleepingMariosAnimationFrame() {
    // SMB2U_SetSleepingMariosAnimationFrame_Main ($138CCE): the source of
    // the sleeping Mario's next frame for CODE_138C7D -- DATA_138CC0 (his
    // stirring) when the animation index is 2 in its low bits, otherwise
    // DATA_138CA4 (his breathing).
    const uint32_t x = static_cast<uint32_t>(static_cast<uint8_t>(R8(Ram::Ending_SleepingMarioAnimationFrame) << 1));
    const uint32_t table = (R16(Ram::Ending_SleepingMarioAnimationIndex) & 0x0003) == 0x0002 ? 0x138CC0 : 0x138CA4;
    W16(Ram::Global_TileAnimationSourceAddressLo, R16(table + x));
}

void Game::LevelTileAnimations() {
    // SMB2U_LevelTileAnimations_Main ($138C0B; line 22031): next frame's
    // animated-tile upload for CODE_138BBA -- one of three $200-byte slices
    // a frame, the animation stepping every 8 frames -- and the conveyor
    // belt's $40 bytes, stepping every frame.
    if (R8(Ram::Ending_SleepingMarioAnimationIndex) != 0) {
        SetSleepingMariosAnimationFrame(); // JMP
        return;
    }
    // CODE_138C13
    uint8_t slice = static_cast<uint8_t>(R8(Ram::Global_TileAnimationUploadIndex) + 1);
    if (slice >= 0x03) slice = 0x00;
    W8(Ram::Global_TileAnimationUploadIndex, slice);
    // CODE_138C20
    uint8_t counter = static_cast<uint8_t>(R8(Ram::Global_TileAnimationFrameCounter) + 1);
    W8(Ram::Global_TileAnimationFrameCounter, counter);
    if (counter >= 0x08) {
        W8(Ram::Global_TileAnimationFrameIndex, static_cast<uint8_t>(R8(Ram::Global_TileAnimationFrameIndex) + 1));
        W8(Ram::Global_TileAnimationFrameCounter, 0x00);
    }
    // CODE_138C30 (REP #$20)
    const unsigned frame = R8(Ram::Global_TileAnimationFrameIndex) & 0x07;
    W16(Ram::Global_TileAnimationSourceAddressLo, static_cast<uint16_t>(Word(kDATA_138BED, frame) + Word(kDATA_138BFD, slice)));
    W16(Ram::Global_TileAnimationVRAMAddressLo, Word(kDATA_138C03, slice));
    // LDX.w AnimatedTileBankToUse (8-bit X) / LDA.l DATA_138C09,x (16-bit)
    // / AND #$00FF / TAY / STY (8-bit Y).
    // Read off the cartridge (bank $13 is mapped whole), so an index past
    // the table's two entries reads the code after it, as the ROM does.
    const uint8_t which = R8(Ram::Level_AnimatedTileBankToUse);
    W8(Ram::Global_TileAnimationSourceAddressBank, R8(kDATA_138C09 + which));
    const unsigned beltFrame = R8(Ram::Global_FrameCounter) & 0x07;
    W16(Ram::Global_ConveyorBeltTileAnimationSourceAddressLo, static_cast<uint16_t>(Word(kDATA_138BED, beltFrame) + 0x05C0));
}

} // namespace Games::SMB2U
