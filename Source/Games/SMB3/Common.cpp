#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

// Helpers every SMB3 screen shares: the layer-position reset, the VRAM
// fills, the VRAM DMA helper and the graphics decompressor. Line numbers are
// Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s (Game.h, point 3).
//
// DMA is done the way the cartridge does it -- register writes, then $420B
// -- so Soup::DMA runs the transfer. A 16-bit store (`STA.w` under
// REP #$20) is W16, which writes the low byte first, exactly as the CPU
// does; that matters where a 16-bit store spills into the next register
// (`STZ.w $2115` also clears $2116, `STZ.w $4314` also clears $4315).

namespace Games::SMB3 {

namespace {

// CODE_20FAD7's tables (bank $21, DB = $21): the Layer 1 Y scroll values it
// recognises, and the VRAM address (high, low) to fill from for each.
constexpr uint32_t kDATA_21CF33 = 0x21CF33;
constexpr uint32_t kDATA_21CF38 = 0x21CF38;
constexpr uint32_t kDATA_21CF3D = 0x21CF3D;

} // namespace

void Game::ResetLayerPositions_CODE_20F9EC() {
    // CODE_20F9EC ($20F9EB): REP #$20, then six 16-bit STZs -- every layer's
    // X and Y position mirror, $0210-$021B.
    for (uint32_t address = 0x0210; address <= 0x021A; address += 2) {
        W16(address, 0x0000);
    }
}

void Game::ForceBlank_CODE_20FA03() {
    // CODE_20FA03 ($20FA02).
    W8(Ram::Global_ScreenDisplayRegisterMirror, 0x80);
    W8(Reg::ScreenDisplayRegister, 0x80);
}

void Game::ClearStripesAndVram_CODE_20FA0B() {
    // CODE_20FA0B ($20FA0A): an empty stripe table, then CODE_20FA18.
    W16(Ram::Global_StripeImageUploadIndexLo, 0x0000);
    W16(StripeImageUploadTable::LowByte(0), 0xFFFF);
    ClearVram_CODE_20FA18();
}

void Game::ClearVram_CODE_20FA18() {
    // CODE_20FA18 ($20FA17).
    ForceBlank_CODE_20FA03();
    FillVram_CODE_20FA1B();
}

void Game::FillVram_CODE_20FA1B() {
    // CODE_20FA1B ($20FA1A), REP #$20 with 8-bit X/Y (every caller runs
    // SEP #$30). Four fixed-source DMAs on channel 1 from bank $00:
    // the byte at $0000 into the low bytes of VRAM $0000-$1FFF and $0001
    // into their high bytes (callers put the fill tile at $00/$01), then
    // $01FF -- written to $02/$03 first -- over $5000-$57FF, the BG3
    // tilemap.
    W16(Reg::VRAMAddressIncrementValue, 0x0000); // STZ.w $2115 (and $2116)
    W16(Reg::VRAMAddressLo, 0x0000);
    W16(Dma::Parameters(1), 0x1808);  // fixed source -> $2118
    W16(Dma::SourceBank(1), 0x0000);  // (and $4315)
    W16(Dma::SourceLo(1), 0x0000);
    W16(Dma::SizeLo(1), 0x2000);
    W8(Reg::DMAEnable, 0x02);          // LDY #$02 / STY $420B
    W8(Reg::VRAMAddressIncrementValue, 0x80); // LDX #$80
    W16(Reg::VRAMAddressLo, 0x0000);
    W16(Dma::SizeLo(1), 0x2000);       // A is still $2000
    W16(Dma::Parameters(1), 0x1908);  // fixed source -> $2119
    W16(Dma::SourceLo(1), 0x0001);
    W8(Reg::DMAEnable, 0x02);
    W16(Reg::VRAMAddressIncrementValue, 0x0000);
    W16(Ram::Global_ScratchRAM02, 0x01FF);
    W16(Reg::VRAMAddressLo, 0x5000);
    W16(Dma::Parameters(1), 0x1808);
    W16(Dma::SourceLo(1), 0x0002);
    W16(Dma::SizeLo(1), 0x0800);
    W8(Reg::DMAEnable, 0x02);
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Dma::SizeLo(1), 0x0800);
    W16(Reg::VRAMAddressLo, 0x5000);
    W16(Dma::Parameters(1), 0x1908);
    W16(Dma::SourceLo(1), 0x0003);
    W8(Reg::DMAEnable, 0x02);
    // SEP #$20 / RTS
}

void Game::FillVramFrom0739_CODE_20FA98() {
    // CODE_20FA98 ($20FA97): as the first half of CODE_20FA1B, filling VRAM
    // $0000-$1FFF with the word at $0739.
    W8(Reg::VRAMAddressIncrementValue, 0x00);
    W16(Reg::VRAMAddressLo, 0x0000);
    W16(Dma::Parameters(1), 0x1808);
    W16(Dma::SourceBank(1), 0x0000);
    W16(Dma::SourceLo(1), 0x0739);
    W16(Dma::SizeLo(1), 0x2000);
    W8(Reg::DMAEnable, 0x02);
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Reg::VRAMAddressLo, 0x0000);
    W16(Dma::SizeLo(1), 0x2000);
    W16(Dma::Parameters(1), 0x1908);
    W16(Dma::SourceLo(1), 0x073A);
    W8(Reg::DMAEnable, 0x02);
}

void Game::FillLayer1Rows_CODE_20FAD7() {
    // CODE_20FAD7 ($20FAD6): find Layer 1's Y position ($0216) in
    // DATA_21CF33's five values; Y runs 4 down to 0, and a value not in
    // the table leaves Y = $FF, so the address loads read $FF bytes past
    // their tables -- kept.
    uint8_t y = 0x04;
    const uint8_t layer1Y = R8(0x0216);
    for (;;) {
        if (layer1Y == R8(kDATA_21CF33 + y)) {
            break;
        }
        --y;
        if (y & 0x80) {
            break;
        }
    }
    W8(Ram::Global_ScratchRAM01, R8(kDATA_21CF38 + y));
    W8(Ram::Global_ScratchRAM00, R8(kDATA_21CF3D + y));
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    FillLayer1Rows_CODE_20FAF8(0x0300);
}

void Game::FillLayer1Rows_CODE_20FAF8(uint16_t count) {
    // CODE_20FAF8 ($20FAF7): `count` words of $0739 from the VRAM address at
    // $00, one CPU write at a time. Each time the address crosses a $400
    // boundary it jumps to $0800 and is re-set.
    for (;;) {
        W16(Reg::VRAMAddressLo, R16(Ram::Global_ScratchRAM00));
        for (;;) {
            W16(Reg::WriteToVRAMPortLo, R16(0x0739));
            if (--count == 0) {
                return; // SEP #$30 / RTS
            }
            const uint16_t next = static_cast<uint16_t>(R16(Ram::Global_ScratchRAM00) + 1);
            W16(Ram::Global_ScratchRAM00, next);
            if ((next & 0x03FF) != 0) {
                continue;
            }
            W16(Ram::Global_ScratchRAM00, 0x0800);
            break;
        }
    }
}

void Game::ExecutePtrAbsoluteScratch(uint32_t table, uint8_t index) {
    // SMB3_ExecutePtr_Absolute ($20FB1F): `JSL` here with A = the index and
    // the table right after the JSL. The callers' jumps are C++ switches;
    // this leaves the scratch bytes the routine leaves: $00-$01 = the chosen
    // entry, $02 = the table's bank (the caller's return address's bank).
    // $03 is not written: the routine saves the caller's Y there, and the
    // port does not carry register values between routines.
    const uint16_t entry = R16(table + (static_cast<uint32_t>(index) << 1));
    W16(Ram::Global_ScratchRAM00, entry);
    W8(Ram::Global_ScratchRAM02, static_cast<uint8_t>(table >> 16));
}

void Game::DmaDataToVram(uint16_t vramAddress) {
    // SMB3_DMADataToVRAM_Main ($20B016) / SMB3_CopyOfDMADataToVRAM_Main
    // ($20AFF0), REP #$20 with 8-bit X: one channel-0 DMA of $0B bytes from
    // $0D-$0F to `vramAddress`.
    W8(Reg::VRAMAddressIncrementValue, 0x80);
    W16(Reg::VRAMAddressLo, vramAddress);
    W16(Dma::Parameters(0), 0x1801);
    W16(Dma::SourceLo(0), R16(Ram::Global_ScratchRAM0D));
    W8(Dma::SourceBank(0), R8(Ram::Global_ScratchRAM0F));
    W16(Dma::SizeLo(0), R16(Ram::Global_ScratchRAM0B));
    W8(Reg::DMAEnable, 0x01);
}

// --- SMB3_GraphicsDecompressionRoutines ($20A1BE) ------------------------------
//
// The NES game's compression, a command-byte LZ terminated by $FF. Each
// command's top three bits pick one of five operations, its low five a
// length - 1; top bits 111 mean a long command, whose next three bits are
// the operation and whose low two plus the next byte are a 10-bit length - 1:
//   000 copy the next `length` bytes
//   001 repeat the next byte
//   010 alternate the next two bytes
//   011 an increasing run from the next byte
//   1xx copy `length` bytes from earlier in the output, at the big-endian
//       offset in the next two bytes
// The source pointer lives at $08-$0A and wraps from $xxFFFF to the next
// bank's $8000 (LoROM); the destination is $00-$02 plus a 16-bit Y.

uint32_t Game::DebugDecompress(uint32_t source) {
    // As SMB3_GraphicsDecompressionRoutines_Main (8-bit A/X/Y = source low,
    // high, bank).
    Decompress(source, Ram::Global_DecompressionBuffer);
    return lastDecompressedSize_;
}

void Game::Decompress(uint32_t source, uint32_t destination) {
    // The four entry points: Main ($20A1BE, $7FA500), WorldRollcallEntry1
    // ($20A1D2, $7E6000), WorldRollcallEntry2 ($20A1E6, $7E8000) and the
    // unreferenced ADDR_20A1BF ($20A1FA, $7F0000). All of them `STZ $00`, so
    // a destination always starts on a page.
    W8(Ram::Global_ScratchRAM08, static_cast<uint8_t>(source));
    W8(Ram::Global_ScratchRAM09, static_cast<uint8_t>(source >> 8));
    W8(Ram::Global_ScratchRAM0A, static_cast<uint8_t>(source >> 16));
    W8(Ram::Global_ScratchRAM00, 0x00);
    W8(Ram::Global_ScratchRAM01, static_cast<uint8_t>(destination >> 8));
    W8(Ram::Global_ScratchRAM02, static_cast<uint8_t>(destination >> 16));
    Decompress_CODE_20A1CF();
}

uint8_t Game::DecompressReadByte_CODE_20A26A() {
    // CODE_20A26A ($20A2A5): `LDA [$08]`, then advance $08-$09 (16-bit X),
    // wrapping to $8000 of the next bank.
    const uint8_t value = R8(R24(Ram::Global_ScratchRAM08));
    uint16_t x = static_cast<uint16_t>(R16(Ram::Global_ScratchRAM08) + 1);
    if (x == 0) {
        x = 0x8000;
        W8(Ram::Global_ScratchRAM0A, static_cast<uint8_t>(R8(Ram::Global_ScratchRAM0A) + 1));
    }
    W16(Ram::Global_ScratchRAM08, x);
    return value;
}

uint16_t Game::DecompressReadWord_CODE_20A279() {
    // CODE_20A279 ($20A2B4): two bytes, the first into B (XBA) -- a
    // big-endian word.
    const uint8_t high = DecompressReadByte_CODE_20A26A();
    const uint8_t low = DecompressReadByte_CODE_20A26A();
    return static_cast<uint16_t>((high << 8) | low);
}

void Game::Decompress_CODE_20A1CF() {
    // CODE_20A1CF ($20A20A): REP #$10, Y = 0, one command per pass.
    const uint32_t base = R24(Ram::Global_ScratchRAM00);
    auto out = [this, base](uint16_t y) { return (base + y) & 0xFFFFFF; };
    uint16_t y = 0;
    for (;;) {
        const uint8_t command = DecompressReadByte_CODE_20A26A();
        if (command == 0xFF) {
            lastDecompressedSize_ = y;
            return; // SEP #$10 / RTS
        }
        W8(Ram::Global_ScratchRAM05, command);
        uint8_t operation;
        uint16_t length;
        if ((command & 0xE0) != 0xE0) {
            operation = static_cast<uint8_t>(command & 0xE0);
            length = static_cast<uint16_t>(command & 0x1F);
        } else {
            // CODE_20A1F0: the long form.
            operation = static_cast<uint8_t>((command << 3) & 0xE0);
            const uint8_t low = DecompressReadByte_CODE_20A26A();
            length = static_cast<uint16_t>(((command & 0x03) << 8) | low);
        }
        // CODE_20A202: INC / STA $03 (16-bit).
        length = static_cast<uint16_t>(length + 1);
        W16(Ram::Global_ScratchRAM03, length);

        if (operation == 0x00) {
            // CODE_20A220: a literal run, counting $03 down in memory.
            uint16_t x;
            do {
                W8(out(y), DecompressReadByte_CODE_20A26A());
                ++y;
                x = static_cast<uint16_t>(R16(Ram::Global_ScratchRAM03) - 1);
                W16(Ram::Global_ScratchRAM03, x);
            } while (x != 0);
        } else if (operation & 0x80) {
            // CODE_20A252: a copy from earlier output. `LDA [$00],y` with Y
            // swapped for the source index, so both ends are relative to $00.
            uint16_t x = DecompressReadWord_CODE_20A279();
            uint16_t remaining;
            do {
                W8(out(y), R8(out(x)));
                ++y;
                ++x;
                remaining = static_cast<uint16_t>(R16(Ram::Global_ScratchRAM03) - 1);
                W16(Ram::Global_ScratchRAM03, remaining);
            } while (remaining != 0);
        } else if (!(static_cast<uint8_t>(operation << 1) & 0x80)) {
            // CODE_20A22F ($20): one byte, repeated.
            const uint8_t value = DecompressReadByte_CODE_20A26A();
            for (uint16_t x = length; x != 0; --x) {
                W8(out(y), value);
                ++y;
            }
        } else if (!(static_cast<uint8_t>(operation << 2) & 0x80)) {
            // CODE_20A23C ($40): two bytes, alternating, first byte first.
            const uint16_t pair = DecompressReadWord_CODE_20A279();
            uint16_t x = length;
            for (;;) {
                W8(out(y), static_cast<uint8_t>(pair >> 8));
                ++y;
                if (--x == 0) {
                    break;
                }
                W8(out(y), static_cast<uint8_t>(pair));
                ++y;
                if (--x == 0) {
                    break;
                }
            }
        } else {
            // $60: an increasing run (`STA / INC`, 8-bit).
            uint8_t value = DecompressReadByte_CODE_20A26A();
            for (uint16_t x = length; x != 0; --x) {
                W8(out(y), value);
                ++value;
                ++y;
            }
        }
    }
}

} // namespace Games::SMB3
