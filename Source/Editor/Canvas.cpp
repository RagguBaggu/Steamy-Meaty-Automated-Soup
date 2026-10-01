#include "Editor/Canvas.h"

#include <algorithm>
#include <array>
#include <map>

#include "Games/SMAS/Cartridge.h"
#include "Platform/Machine.h"

namespace Editor {

namespace {

constexpr int kRingSlots = 32;      // the $0500 metatile ring: two screens of columns
constexpr int kTileRows = LevelCanvas::kHeight / 8;
constexpr int kMaxScreens = 48;     // the longest area is well short of it
constexpr int kMarginColumns = 16;  // a screen past the stream's end, for its last objects

uint32_t Rgba(uint16_t bgr555) {
    const uint32_t r = (bgr555 & 0x1F) << 3, g = ((bgr555 >> 5) & 0x1F) << 3, b = ((bgr555 >> 10) & 0x1F) << 3;
    return (r | (r >> 5)) | ((g | (g >> 5)) << 8) | ((b | (b >> 5)) << 16) | 0xFF000000u;
}

template <typename GameT>
std::optional<LevelCanvas> Build(GameT& game, Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                                 const Games::ForeignStart& start, std::string& error) {
    cart.StartTestLevel(gameX2, start);
    bool in = false;
    for (int f = 0; f < 2000 && !in; ++f) {
        machine.input.DebugSetState(0, 0);
        machine.input.DebugSetState(1, 0);
        cart.RunFrame();
        in = cart.ActiveGameX2() == gameX2 && game.GameMode() == 0x01 && game.CurrentState() == 0x03;
    }
    if (!in) {
        error = "the level did not load";
        return std::nullopt;
    }

    // BG1's tilemap (64x32: two screens, the ring's two halves) and characters.
    const std::array<uint8_t, 14> regs = machine.ppu.DebugLayerRegisters();
    if ((regs[0] & 0x07) != 1) {
        error = "BG mode " + std::to_string(regs[0] & 0x07) + ", not the level's mode 1";
        return std::nullopt;
    }
    const uint32_t mapBase = ((regs[1] >> 2) & 0x3Fu) * 0x400u; // words
    const uint32_t chrBase = (regs[13] & 0x0Fu) * 0x1000u;      // words
    const uint8_t* vram = machine.ppu.DebugVRAM();
    auto word = [&](uint32_t address) {
        address &= 0x7FFF;
        return static_cast<uint16_t>(vram[address * 2] | (vram[address * 2 + 1] << 8));
    };

    // Build ahead, reading every column the ring holds that has not been read
    // yet: after a step's VBlank, BG1 holds what the step built.
    std::map<int, std::array<uint16_t, 2 * kTileRows>> columns; // metatile column -> its two tile columns
    int endColumn = -1;
    for (int step = 0; step < kMaxScreens * 16; ++step) {
        const int next = game.DebugPipelineColumn();
        const uint8_t slotNext = game.DebugPipelineRingSlot();
        for (int back = 1; back <= kRingSlots; ++back) {
            const int column = next - back;
            if (column < 0) break;
            if (columns.count(column)) continue;
            const int slot = (slotNext - back) & (kRingSlots - 1);
            std::array<uint16_t, 2 * kTileRows>& tiles = columns[column];
            for (int half = 0; half < 2; ++half) {
                const int tileColumn = slot * 2 + half; // 0-63
                for (int row = 0; row < kTileRows; ++row) {
                    tiles[static_cast<size_t>(half * kTileRows + row)] =
                        word(mapBase + (tileColumn >= 32 ? 0x400u : 0u) + static_cast<uint32_t>(row) * 32u +
                             static_cast<uint32_t>(tileColumn & 31));
                }
            }
        }
        // The object stream's end: the byte its parser reads next is $FD
        // (ReadLevelData at Level_LevelDataPtr $FA-$FC + Level_LevelDataIndex $072C).
        const uint8_t* wram = machine.bus.Wram();
        const uint32_t pointer = wram[0x00FA] | (wram[0x00FB] << 8) | (static_cast<uint32_t>(wram[0x00FC]) << 16);
        const uint16_t index = static_cast<uint16_t>(wram[0x072C] | (wram[0x072D] << 8));
        if (endColumn < 0 && machine.bus.Read8((pointer + index) & 0xFFFFFF) == 0xFD) endColumn = next;
        if (endColumn >= 0 && next > endColumn + kMarginColumns) break; // its margin built and read
        game.DebugScrollOneMetatile();
        game.DebugRunVBlank(); // the column stripes into VRAM, as between frames
    }
    if (columns.empty()) {
        error = "no columns were built";
        return std::nullopt;
    }
    int lastColumn = columns.rbegin()->first;
    if (endColumn >= 0) lastColumn = std::min(lastColumn, endColumn + kMarginColumns - 1);

    LevelCanvas canvas;
    canvas.screens = lastColumn / 16 + 1;
    const int width = canvas.Width();
    const uint8_t* cgram = machine.ppu.DebugCGRAM();
    auto color = [&](int index) { return Rgba(static_cast<uint16_t>(cgram[index * 2] | (cgram[index * 2 + 1] << 8))); };
    canvas.rgba.assign(static_cast<size_t>(width) * LevelCanvas::kHeight, color(0)); // the backdrop
    for (const auto& [column, tiles] : columns) {
        if (column > lastColumn) continue;
        for (int half = 0; half < 2; ++half) {
            for (int row = 0; row < kTileRows; ++row) {
                const uint16_t w = tiles[static_cast<size_t>(half * kTileRows + row)];
                const uint32_t tile = w & 0x03FFu;
                const int palette = (w >> 10) & 7;
                const bool hflip = (w & 0x4000) != 0, vflip = (w & 0x8000) != 0;
                const uint32_t chr = ((chrBase + tile * 16u) & 0x7FFFu) * 2u; // 4bpp: 16 words a character
                for (int y = 0; y < 8; ++y) {
                    const int ty = vflip ? 7 - y : y;
                    const uint8_t p0 = vram[(chr + ty * 2) & 0xFFFF], p1 = vram[(chr + ty * 2 + 1) & 0xFFFF];
                    const uint8_t p2 = vram[(chr + 16 + ty * 2) & 0xFFFF], p3 = vram[(chr + 16 + ty * 2 + 1) & 0xFFFF];
                    for (int x = 0; x < 8; ++x) {
                        const int bit = hflip ? x : 7 - x;
                        const int pixel = ((p0 >> bit) & 1) | (((p1 >> bit) & 1) << 1) | (((p2 >> bit) & 1) << 2) |
                                          (((p3 >> bit) & 1) << 3);
                        if (pixel == 0) continue; // transparent: the backdrop shows
                        const int px = column * 16 + half * 8 + x, py = row * 8 + y;
                        canvas.rgba[static_cast<size_t>(py) * static_cast<size_t>(width) + static_cast<size_t>(px)] =
                            color(palette * 16 + pixel);
                    }
                }
            }
        }
    }
    return canvas;
}

} // namespace

std::optional<LevelCanvas> BuildSmbCanvas(Games::SMAS::Cartridge& cart, Platform::Machine& machine, uint8_t gameX2,
                                          const Games::ForeignStart& start, std::string& error) {
    if (gameX2 == 2) return Build(cart.Smb1(), cart, machine, gameX2, start, error);
    if (gameX2 == 4) return Build(cart.Smbll(), cart, machine, gameX2, start, error);
    error = "only SMB1 and The Lost Levels have a canvas so far";
    return std::nullopt;
}

} // namespace Editor
