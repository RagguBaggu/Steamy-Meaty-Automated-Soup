// Screen helpers shared by SMB2U's title, character select, level preview,
// game over and ending: the VRAM clear, the OAM hide, the VRAM DMA helper
// and the two brightness fades.
//
// Line numbers are Routine_Macros_SMB2U.asm's; `$xxxxxx` are SMAS (USA)
// addresses from Tools/Smb2uIndex/labels.json. Register widths matter:
// under REP #$20 a store writes two consecutive registers.

#include "Games/SMB2U/Game.h"

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

void Game::ClearVram_CODE_14F953() {
    // CODE_14F953 ($14F953; line 34776): blank the screen, then fill VRAM
    // $0000-$1FFF with the word $00BF using two fixed-source DMAs out of
    // scratch $00/$01 (low bytes, then high bytes), then fall through into
    // CODE_14F9B0 with X = $80.
    W8(Ram::Global_ScreenDisplayRegisteMirror, 0x80);
    W8(Reg::ScreenDisplayRegister, 0x80);
    W8(Reg::HDMAEnable, 0x00);
    // REP #$20
    W16(Ram::Global_ScratchRAM00, 0x00BF);
    W16(Reg::VRAMAddressIncrementValue, 0x0000); // STZ.w $2115: also $2116
    W16(Reg::VRAMAddressLo, 0x0000);
    W16(Dma::Parameters(1), static_cast<uint16_t>(((Reg::WriteToVRAMPortLo & 0x0000FF) << 8) + 0x08));
    W16(Dma::SourceBank(1), 0x0000); // STZ.w under REP #$20: SourceBank and SizeLo
    W16(Dma::SourceLo(1), 0x0000);
    W16(Dma::SizeLo(1), 0x2000);
    const uint8_t y = 0x02;
    W8(Reg::DMAEnable, y);
    const uint8_t x = 0x80;
    W8(Reg::VRAMAddressIncrementValue, x);
    W16(Reg::VRAMAddressLo, 0x0000);
    W16(Dma::SizeLo(1), 0x2000); // A still $2000
    W16(Dma::Parameters(1), static_cast<uint16_t>(((Reg::WriteToVRAMPortHi & 0x0000FF) << 8) + 0x08));
    W16(Dma::SourceLo(1), 0x0001);
    W8(Reg::DMAEnable, y);
    ClearMode2TableAreaAndHideOam_CODE_14F9B0(x);
}

void Game::ClearMode2TableAreaAndHideOam_CODE_14F9B0(uint8_t x) {
    // CODE_14F9B0 ($14F9B0): the same two fills over VRAM $4800-$4FFF with
    // the word $053F, then CODE_14F9F0. `x` is whatever the caller left in
    // X -- it becomes VMAIN for the high-byte pass.
    const uint8_t y = 0x02;
    W16(Ram::Global_ScratchRAM00, 0x053F);
    W16(Reg::VRAMAddressIncrementValue, 0x0000);
    W16(Reg::VRAMAddressLo, 0x4800);
    W16(Dma::Parameters(1), static_cast<uint16_t>(((Reg::WriteToVRAMPortLo & 0x0000FF) << 8) + 0x08));
    W16(Dma::SourceLo(1), 0x0000);
    W16(Dma::SizeLo(1), 0x0800);
    W8(Reg::DMAEnable, y);
    W8(Reg::VRAMAddressIncrementValue, x);
    W16(Dma::SizeLo(1), 0x0800);
    W16(Reg::VRAMAddressLo, 0x4800);
    W16(Dma::Parameters(1), static_cast<uint16_t>(((Reg::WriteToVRAMPortHi & 0x0000FF) << 8) + 0x08));
    W16(Dma::SourceLo(1), 0x0001);
    W8(Reg::DMAEnable, y);
    // SEP #$20
    HideOam_CODE_14F9F0();
}

void Game::HideOam_CODE_14F9F0() {
    // CODE_14F9F0 ($14F9F0): every OAM entry's Y to $F0 (off screen), then
    // every tile-size entry to 0. The first loop stores entries k, k+32,
    // k+64 and k+96 for k = 0-7, at X = $60, $40, $20, $00 -- 128 entries.
    for (int x = 0x60; x >= 0; x -= 0x20) { // TXA / SEC / SBC #$20 / TAX / BPL
        for (int group = 0; group < 4; ++group) {
            for (int k = 0; k < 8; ++k) {
                W8(OAMBuffer::YDisp(static_cast<uint32_t>(group * 0x20 + k)) + static_cast<uint32_t>(x), 0xF0);
            }
        }
    }
    for (int x = 0; x != 0x80; x += 0x10) { // CODE_14FA5D
        for (int k = 0; k < 16; ++k) {
            W8(OAMTileSizeBuffer::Slot(static_cast<uint32_t>(k)) + static_cast<uint32_t>(x), 0x00);
        }
    }
    // What it leaves in the registers the level frame's units share: A = X
    // = $80 (TXA after the last ADC #$10), the carry of CPX #$80. Y passes
    // through.
    cpu_.a = 0x80;
    cpu_.x = 0x80;
    cpu_.c = true;
}

void Game::UploadVram_CODE_138AC4(uint16_t vramAddress) {
    // CODE_138AC4 ($138AC4): one DMA into VRAM, source $0D-$0F, size $0B.
    // Entered under REP #$20 with 8-bit X.
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Reg::VRAMAddressLo, vramAddress);
    W16(Dma::Parameters(0), static_cast<uint16_t>(((Reg::WriteToVRAMPortLo & 0x0000FF) << 8) + 0x01));
    W16(Dma::SourceLo(0), R16(Ram::Global_ScratchRAM00 + 0x0D));
    W8(Dma::SourceBank(0), R8(Ram::Global_ScratchRAM00 + 0x0F));
    W16(Dma::SizeLo(0), R16(Ram::Global_ScratchRAM00 + 0x0B));
    W8(Reg::DMAEnable, 0x01);
}

void Game::UploadVram(uint32_t source, uint16_t size, uint16_t vramAddress) {
    // The callers' shared prologue: LDA #src / STA $0D / LDX #src>>16 /
    // STX $0F / LDA #size / STA $0B / LDA #vram / JSR CODE_138AC4. The
    // scratch writes are kept -- they are the routine's interface.
    W16(Ram::Global_ScratchRAM00 + 0x0D, static_cast<uint16_t>(source & 0xFFFF));
    W8(Ram::Global_ScratchRAM00 + 0x0F, static_cast<uint8_t>(source >> 16));
    W16(Ram::Global_ScratchRAM00 + 0x0B, size);
    UploadVram_CODE_138AC4(vramAddress);
}

void Game::FadeOut_CODE_11961C() {
    // CODE_11961C ($1195C0): darken by 2 a frame until black. $02B7 is the
    // "done" flag CODE_14D1B2 sets.
    W8(0x02B7, 0x00);
    do {
        WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
        // CODE_14D1B2 ($14D1B2): brightness - 2, clamped at 0. The force-
        // blank bit is dropped by the AND.
        int a = (R8(Ram::Global_ScreenDisplayRegisteMirror) & 0x0F) - 2;
        if (a < 0) {
            W8(0x02B7, static_cast<uint8_t>(R8(0x02B7) + 1));
            a = static_cast<int>(Hw::ScreenDisplayRegister_MinBrightness00);
        }
        W8(Ram::Global_ScreenDisplayRegisteMirror, static_cast<uint8_t>(a));
    } while (R8(0x02B7) == 0);
}

void Game::FadeIn_CODE_11962D() {
    // CODE_11962D ($1195D1): from black, brighten by 2 a frame to full.
    W8(0x02B7, 0x00);
    W8(Ram::Global_ScreenDisplayRegisteMirror, 0x00);
    do {
        WaitForVBlank_TitleWarpZoneAndGameOverScreen(FBlank::Keep);
        // CODE_14D1C2 ($14D1C2): brightness + 2, clamped at $0F.
        int a = R8(Ram::Global_ScreenDisplayRegisteMirror) + 2;
        if (a >= 0x10) {
            W8(0x02B7, static_cast<uint8_t>(R8(0x02B7) + 1));
            a = static_cast<int>(Hw::ScreenDisplayRegister_MaxBrightness0F);
        }
        W8(Ram::Global_ScreenDisplayRegisteMirror, static_cast<uint8_t>(a));
    } while (R8(0x02B7) == 0);
}

} // namespace Games::SMB2U
