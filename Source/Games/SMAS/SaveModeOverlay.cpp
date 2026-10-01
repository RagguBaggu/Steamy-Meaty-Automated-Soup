#include "Games/SMAS/SaveModeOverlay.h"

#include <string>

namespace Games::SMAS {

namespace {

constexpr int kWidth = 256;
constexpr int kHeight = 224;

// SMB1_GFX_FG_SMB1_GlobalTiles begins with the status bar's font, numbered
// the way SMB1's text stripes number it: digits $00-$09, A-Z $0A-$23,
// '-' $28, '!' $2B, blank $24. Colour 1 is the letter, colour $E its
// outline. It has no '=', so that one glyph is drawn here in the same style.
constexpr const char* kEqualsGlyph[8] = {
    "........",
    ".EEEEEE.",
    "E111111E",
    ".EEEEEE.",
    ".EEEEEE.",
    "E111111E",
    ".EEEEEE.",
    "........",
};

int FontTile(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return 0x0A + (c - 'A');
    if (c == '-') return 0x28;
    if (c == '!') return 0x2B;
    return -1; // blank
}

// 0 transparent, 1 letter, 2 outline.
uint8_t GlyphPixel(const std::vector<uint8_t>& tiles, char c, int x, int y) {
    if (c == '=') {
        const char p = kEqualsGlyph[y][x];
        return p == '1' ? 1 : p == 'E' ? 2 : 0;
    }
    const int tile = FontTile(c);
    if (tile < 0 || static_cast<size_t>(tile + 1) * 32 > tiles.size()) {
        return 0;
    }
    const uint8_t* t = tiles.data() + tile * 32;
    const int bit = 7 - x;
    const int index = ((t[y * 2] >> bit) & 1) | (((t[y * 2 + 1] >> bit) & 1) << 1) |
                      (((t[16 + y * 2] >> bit) & 1) << 2) | (((t[16 + y * 2 + 1] >> bit) & 1) << 3);
    if (index == 0) return 0;
    return index == 0x0E ? 2 : 1;
}

constexpr uint32_t Rgba(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) | 0xFF000000u;
}
constexpr uint32_t kOutline = Rgba(0x00, 0x00, 0x00);
constexpr uint32_t kWhite = Rgba(0xF8, 0xF8, 0xF8);

uint32_t ModeColour(SaveMode mode) {
    switch (mode) {
        case SaveMode::Randomizer: return Rgba(0xF8, 0xD0, 0x38);  // gold
        case SaveMode::Archipelago: return Rgba(0x70, 0xD0, 0xF8); // sky blue
        case SaveMode::Custom: return Rgba(0x88, 0xE0, 0x58);      // green
        default: return kWhite;
    }
}

void DrawText(uint32_t* fb, const std::vector<uint8_t>& tiles, const std::string& text, int x0, int y0, uint32_t colour) {
    for (size_t i = 0; i < text.size(); ++i) {
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const int px = x0 + static_cast<int>(i) * 8 + x;
                const int py = y0 + y;
                if (px < 0 || px >= kWidth || py < 0 || py >= kHeight) {
                    continue;
                }
                const uint8_t p = GlyphPixel(tiles, text[i], x, y);
                if (p != 0) {
                    fb[py * kWidth + px] = p == 1 ? colour : kOutline;
                }
            }
        }
    }
}

} // namespace

void DrawSaveModeOverlay(uint32_t* framebuffer, const std::vector<uint8_t>& fontTiles, SaveMode mode, bool hints,
                         uint8_t multiRows, bool withCustom) {
    if (hints) {
        const std::string left = std::string("L=") + SaveModeName(StepSaveMode(mode, -1, withCustom));
        const std::string right = std::string("R=") + SaveModeName(StepSaveMode(mode, 1, withCustom));
        DrawText(framebuffer, fontTiles, left, 4, 3, kWhite);
        DrawText(framebuffer, fontTiles, right, kWidth - 4 - static_cast<int>(right.size()) * 8, 3, kWhite);
    }
    const std::string label = std::string(SaveModeName(mode)) + " MODE";
    DrawText(framebuffer, fontTiles, label, kWidth / 2 - static_cast<int>(label.size()) * 4, kHeight - 8, ModeColour(mode));
    // The open file window's rows: "FILE A" to "FILE D", 16 lines apart, the
    // first's text on lines 90-100 and its world ending by x 160, the window's
    // inside by x 207 -- the same in all four cartridges' windows.
    for (int file = 0; file < 4; ++file) {
        if (multiRows & (1u << file)) {
            DrawText(framebuffer, fontTiles, "MULTI", 164, 93 + 16 * file, ModeColour(mode));
        }
    }
}

} // namespace Games::SMAS
