#include "Randomizer/ApIcon.h"

namespace Randomizer {

namespace {

// The Archipelago logo at 24x24: six circles in a ring, each cut by the one
// in front of it with a gap. Rasterised from the logo's geometry (circles of
// radius 162.5 in an 800x830 frame, 32-unit gaps, drawn front to back:
// orange, blue, pink, yellow, green, red) at 6x6 samples a pixel, then
// evened by hand at the blue and pink circles' feet. The digits name the
// circles (1 is the front one, 6 the back): every one is drawn in the same
// colour (colour 1) inside a black outline (colour 2) -- each clear pixel
// beside a circle, and each circle pixel beside a circle in front of it --
// so the gaps between them become black lines.
constexpr const char* kIcon[kApIconSize] = {
    "........................",
    ".........666666.........",
    "........66666666........",
    "........66666666........",
    "....444..666666..555....",
    "..4444444.6666.5555555..",
    "..4444444.6666.5555555..",
    ".444444444.66.555555555.",
    ".444444444.66.555555555.",
    ".444444444.66.555555555.",
    ".44.....44....55.....55.",
    "...22222........33333...",
    "..2222222......3333333..",
    ".222222222....333333333.",
    ".22222222..11..33333333.",
    ".2222222.111111.3333333.",
    ".222222.11111111.333333.",
    "..22222.11111111.33333..",
    "...2222.11111111.3333...",
    "....22..11111111..33....",
    "........11111111........",
    "........11111111........",
    ".........111111.........",
    "........................",
};

uint16_t Bgr555(uint32_t rgb) {
    auto c = [](uint32_t v) { return (v * 31 + 127) / 255; };
    return static_cast<uint16_t>(c((rgb >> 16) & 0xFF) | (c((rgb >> 8) & 0xFF) << 5) | (c(rgb & 0xFF) << 10));
}

// The icon's colour index at (x, y): 0 clear, 1 fill, 2 outline.
int IconIndex(int x, int y) {
    auto circle = [](int cx, int cy) {
        if (cx < 0 || cy < 0 || cx >= kApIconSize || cy >= kApIconSize) return 0;
        const char ch = kIcon[cy][cx];
        return ch >= '1' && ch <= '6' ? ch - '0' : 0;
    };
    const int c = circle(x, y);
    static constexpr int kDx[4] = {1, -1, 0, 0}, kDy[4] = {0, 0, 1, -1};
    for (int n = 0; n < 4; ++n) {
        const int d = circle(x + kDx[n], y + kDy[n]);
        if (d != 0 && (c == 0 || d < c)) return 2;
    }
    return c != 0 ? 1 : 0;
}

} // namespace

void WriteApIconTiles(uint8_t* vram, uint16_t nameBaseWords, uint8_t tile) {
    for (int cy = 0; cy < kApIconCells; ++cy) {
        for (int cx = 0; cx < kApIconCells; ++cx) {
            const uint8_t t = static_cast<uint8_t>(((tile + cy * 16) & 0xF0) | ((tile + cx) & 0x0F));
            const uint32_t base = (static_cast<uint32_t>(nameBaseWords) + t * 16u) * 2u;
            for (int row = 0; row < 8; ++row) {
                uint8_t planes[4] = {};
                for (int col = 0; col < 8; ++col) {
                    const int index = IconIndex(cx * 8 + col, cy * 8 + row);
                    for (int p = 0; p < 4; ++p) {
                        if (index & (1 << p)) planes[p] = static_cast<uint8_t>(planes[p] | (0x80 >> col));
                    }
                }
                vram[(base + row * 2) & 0xFFFF] = planes[0];
                vram[(base + row * 2 + 1) & 0xFFFF] = planes[1];
                vram[(base + 16 + row * 2) & 0xFFFF] = planes[2];
                vram[(base + 16 + row * 2 + 1) & 0xFFFF] = planes[3];
            }
        }
    }
}

void WriteApIconColors(uint8_t* objColors, int palette, ItemClass itemClass) {
    // Every circle is the class's colour (an unknown class a neutral grey),
    // outlined in black.
    const uint16_t fill = Bgr555(itemClass == ItemClass::None ? 0xC8C8C8 : ItemClassColor(itemClass));
    const uint16_t colors[2] = {fill, 0x0000};
    for (int i = 0; i < 2; ++i) {
        const int at = ((palette & 7) * 16 + 1 + i) * 2;
        objColors[at] = static_cast<uint8_t>(colors[i]);
        objColors[at + 1] = static_cast<uint8_t>(colors[i] >> 8);
    }
}

} // namespace Randomizer
