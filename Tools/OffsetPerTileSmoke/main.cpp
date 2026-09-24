// Soup::PPU offset-per-tile smoke test (SMB2U plan, P0.4).
//
// Drives the PPU only through its registers on the bus, the way a game
// does. BG1's map shows a distinct colour in every map column (and, for
// the V cases, every map row), so a screen column's colour names the map
// column/row it is showing. A baseline render with an all-zero offset table
// records those colours; each case then writes offset entries into BG3's
// map and checks every screen column against the column the rules in
// PPU::ApplyOffsetPerTile predict. Exits nonzero on any failure.

#include <cstdint>
#include <cstdio>
#include <vector>

#include "Core/Bus.h"
#include "Core/HDMA.h"
#include "Core/IRQ.h"
#include "Core/PPU.h"

namespace {

int gFailures = 0;

void Check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) {
        ++gFailures;
    }
}

struct Rig {
    Soup::Bus bus;
    Soup::PPU ppu;
    Soup::HDMA hdma;
    Soup::IRQ irq;
    std::vector<uint32_t> fb = std::vector<uint32_t>(256 * 224);

    static constexpr uint16_t kBG1Map = 0x0000;  // words
    static constexpr uint16_t kBG3Map = 0x0800;
    static constexpr uint16_t kBG1Chr = 0x1000;

    Rig() {
        ppu.AttachToBus(bus);
        hdma.AttachToBus(bus);
        irq.AttachToBus(bus);
        W(0x2100, 0x0F);                     // screen on, full brightness
        W(0x2107, (kBG1Map >> 10) << 2);     // BG1 map, 32x32
        W(0x2109, (kBG3Map >> 10) << 2);     // BG3 map (the offset table), 32x32
        W(0x210B, kBG1Chr >> 12);            // BG1 characters
        W(0x212C, 0x01);                     // main screen: BG1 only
        W(0x2115, 0x80);                     // VRAM: increment after the high byte
        // Tiles 1-15, each solid colour index N (4bpp: plane k = bit k).
        for (int n = 1; n <= 15; ++n) {
            VramAddr(static_cast<uint16_t>(kBG1Chr + n * 16));
            for (int half = 0; half < 2; ++half) {
                for (int row = 0; row < 8; ++row) {
                    int p0 = half * 2, p1 = half * 2 + 1;
                    W(0x2118, (n >> p0) & 1 ? 0xFF : 0x00);
                    W(0x2119, (n >> p1) & 1 ? 0xFF : 0x00);
                }
            }
        }
        // CGRAM: palettes 0-5, colour i of palette p -> a distinct BGR555.
        W(0x2121, 0x00);
        for (int p = 0; p < 8; ++p) {
            for (int i = 0; i < 16; ++i) {
                uint16_t c = static_cast<uint16_t>((i * 2) | ((p * 4) << 5) | ((i + p) << 10));
                W(0x2122, c & 0xFF);
                W(0x2122, c >> 8);
            }
        }
    }

    void W(uint16_t reg, int v) { bus.Write8(reg, static_cast<uint8_t>(v)); }
    void VramAddr(uint16_t word) { W(0x2116, word & 0xFF); W(0x2117, word >> 8); }
    void VramWord(uint16_t word, uint16_t value) {
        VramAddr(word);
        W(0x2118, value & 0xFF);
        W(0x2119, value >> 8);
    }
    // A map entry naming "column-or-row k" uniquely: tile 1-15, palette 0-2.
    static uint16_t Marker(int k) {
        return static_cast<uint16_t>(((k % 15) + 1) | ((k / 15) << 10));
    }
    void FillBG1ByColumn() {
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c)
                VramWord(static_cast<uint16_t>(kBG1Map + r * 32 + c), eightBpp ? Marker8(c) : Marker(c));
    }
    // Mode 4's BG1 is 8bpp and has no palette groups: tiles 1-32, tile N
    // solid colour N, so a map column is named by its tile alone.
    bool eightBpp = false;
    static uint16_t Marker8(int k) { return static_cast<uint16_t>(k + 1); }
    void UseEightBppTiles() {
        eightBpp = true;
        for (int n = 1; n <= 32; ++n) {
            VramAddr(static_cast<uint16_t>(kBG1Chr + n * 32));
            for (int pair = 0; pair < 4; ++pair) {
                for (int row = 0; row < 8; ++row) {
                    W(0x2118, (n >> (pair * 2)) & 1 ? 0xFF : 0x00);
                    W(0x2119, (n >> (pair * 2 + 1)) & 1 ? 0xFF : 0x00);
                }
            }
        }
    }
    void FillBG1ByRow() {
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) VramWord(static_cast<uint16_t>(kBG1Map + r * 32 + c), Marker(r));
    }
    void ClearTable() {
        for (int i = 0; i < 32 * 32; ++i) VramWord(static_cast<uint16_t>(kBG3Map + i), 0);
    }
    void TableEntry(int row, int col, uint16_t value) {
        VramWord(static_cast<uint16_t>(kBG3Map + row * 32 + col), value);
    }
    void Scroll(uint16_t reg, int value) { W(reg, value & 0xFF); W(reg, (value >> 8) & 0xFF); }
    void Render() { ppu.RenderFrame(fb.data(), bus, hdma, irq); }
    uint32_t At(int x, int y) const { return fb[y * 256 + x]; }
};

constexpr int kY = 100;

// Colour of each map column (or row) k, from a render with no offsets.
std::vector<uint32_t> Baseline(Rig& rig, bool byRow) {
    rig.ClearTable();
    rig.Scroll(0x210D, 0);
    rig.Scroll(0x210E, 0);
    std::vector<uint32_t> colour(32);
    if (!byRow) {
        rig.FillBG1ByColumn();
        rig.Render();
        for (int k = 0; k < 32; ++k) colour[k] = rig.At(8 * k + 4, kY);
    } else {
        rig.FillBG1ByRow();
        // Screen row y shows map row (y + 1) / 8 with VOFS = 0 (the BG
        // line gap), so sample each row's middle.
        rig.Render();
        for (int k = 0; k < 28; ++k) colour[k] = rig.At(20, 8 * k + 3);
        // Rows 28-31 are off screen at VOFS 0; scroll to read them.
        rig.Scroll(0x210E, 64);
        rig.Render();
        for (int k = 28; k < 32; ++k) colour[k] = rig.At(20, 8 * (k - 8) + 3);
        rig.Scroll(0x210E, 0);
    }
    return colour;
}

// Which map column (by colour) screen x shows; -1 if none matches.
int ColumnShown(const Rig& rig, const std::vector<uint32_t>& colour, int x, int y) {
    for (int k = 0; k < 32; ++k)
        if (rig.At(x, y) == colour[k]) return k;
    return -1;
}

void ModeTwoHorizontal() {
    std::puts("Mode 2, H offsets");
    Rig rig;
    rig.W(0x2105, 0x02);
    std::vector<uint32_t> col = Baseline(rig, false);
    bool distinct = true;
    for (int a = 0; a < 32; ++a)
        for (int b = a + 1; b < 32; ++b) distinct &= col[a] != col[b];
    Check(distinct, "the baseline gives all 32 map columns distinct colours");

    // Entry for table column 4 -> screen column 5 (the leftmost is exempt,
    // so table column c drives screen column c + 1). H offset 80 with the
    // BG1 bit: column 5 shows map column 5 + 10.
    rig.TableEntry(0, 4, 0x2000 | 80);
    rig.Render();
    bool others = true;
    for (int s = 0; s < 32; ++s)
        if (s != 5) others &= ColumnShown(rig, col, 8 * s + 4, kY) == s;
    Check(ColumnShown(rig, col, 8 * 5 + 4, kY) == 15, "an H entry moves exactly its column (5 -> map 15)");
    Check(others, "every other column is untouched");

    // Table column 0 drives screen column 1; screen column 0 is exempt.
    rig.ClearTable();
    rig.TableEntry(0, 0, 0x2000 | 80);
    rig.Render();
    Check(ColumnShown(rig, col, 4, kY) == 0 && ColumnShown(rig, col, 12, kY) == 11,
          "table column 0 drives screen column 1; the leftmost column is never offset");

    // The BG2 bit alone does nothing to BG1.
    rig.ClearTable();
    rig.TableEntry(0, 4, 0x4000 | 80);
    rig.Render();
    Check(ColumnShown(rig, col, 8 * 5 + 4, kY) == 5, "an entry enabled only for BG2 leaves BG1 alone");

    // Fine scroll is kept: BG1HOFS = 3. Screen x in [5, 12] is the column
    // with offsetX 8 (table column 0); its map x = x + 3 + 80.
    rig.ClearTable();
    rig.Scroll(0x210D, 3);
    rig.TableEntry(0, 0, 0x2000 | 80);
    rig.Render();
    Check(ColumnShown(rig, col, 5, kY) == (5 + 3 + 80) / 8 && ColumnShown(rig, col, 12, kY) == (12 + 3 + 80) / 8,
          "an H entry replaces the coarse scroll and keeps BG1HOFS's fine 3 bits");
    Check(ColumnShown(rig, col, 4, kY) == (4 + 3) / 8,
          "with fine scroll 3, x = 0-4 is the exempt partial column");
    rig.Scroll(0x210D, 0);

    // BG3's own H scroll picks the table column (coarse only).
    rig.ClearTable();
    rig.TableEntry(0, 6, 0x2000 | 80);
    rig.Scroll(0x2111, 16 + 5); // table x = (offsetX - 8) + 16; the fine 5 is ignored
    rig.Render();
    Check(ColumnShown(rig, col, 8 * 5 + 4, kY) == 15, "BG3HOFS's coarse bits shift which table column is read");
    rig.Scroll(0x2111, 0);
}

void ModeTwoVertical() {
    std::puts("Mode 2, V offsets");
    Rig rig;
    rig.W(0x2105, 0x02);
    std::vector<uint32_t> row = Baseline(rig, true);
    // V entries live one table row (8 px) below the H entries. Screen row y
    // in column 5 then shows map row (y + 1 + 64) / 8.
    rig.TableEntry(1, 4, 0x2000 | 64);
    rig.Render();
    const int y = 40;
    Check(ColumnShown(rig, row, 8 * 5 + 4, y) == (y + 1 + 64) / 8,
          "a V entry replaces column 5's vertical scroll");
    Check(ColumnShown(rig, row, 8 * 6 + 4, y) == (y + 1) / 8, "and only column 5's");
    // BG3VOFS moves the table: with VOFS 8 the H row is table row 1.
    rig.Scroll(0x2112, 8);
    rig.Render();
    Check(ColumnShown(rig, row, 8 * 5 + 4, y) == (y + 1) / 8,
          "BG3VOFS = 8 reads row 1 as the H row, so the V entry there is ignored");
    rig.Scroll(0x2112, 0);
}

void ModeFour() {
    std::puts("Mode 4: one entry, bit 15 selects H or V");
    Rig rig;
    rig.W(0x2105, 0x04);
    rig.UseEightBppTiles();
    std::vector<uint32_t> col = Baseline(rig, false);
    bool distinct = true;
    for (int a = 0; a < 32; ++a)
        for (int b = a + 1; b < 32; ++b) distinct &= col[a] != col[b];
    Check(distinct, "the 8bpp baseline gives all 32 map columns distinct colours");
    rig.TableEntry(0, 4, 0x2000 | 80);
    rig.Render();
    Check(ColumnShown(rig, col, 8 * 5 + 4, kY) == 15, "bit 15 clear: an H offset");
    rig.TableEntry(1, 4, 0x2000 | 80); // a mode-2 V row: must be ignored in mode 4
    rig.TableEntry(0, 4, 0xA000 | 0);  // bit 15 set: a V offset of 0
    rig.Render();
    Check(ColumnShown(rig, col, 8 * 5 + 4, kY) == 5,
          "bit 15 set: a V offset (0 here), no H change, and no second-row lookup");
}

void OtherModesIgnoreTheTable() {
    std::puts("Mode 1: BG3 is a picture, not a table");
    Rig rig;
    rig.W(0x2105, 0x01);
    std::vector<uint32_t> col = Baseline(rig, false);
    rig.TableEntry(0, 4, 0x2000 | 80);
    rig.Render();
    Check(ColumnShown(rig, col, 8 * 5 + 4, kY) == 5, "no offset-per-tile outside modes 2/4/6");
}

// Not offset-per-tile, but the same kind of register-level PPU check, so it
// lives here: MPYL/MPYM/MPYH ($2134-$2136), the M7A x M7B multiplier.
void Multiplier() {
    std::puts("Multiplier ($2134-$2136)");
    Rig rig;
    auto product = [&] {
        return static_cast<uint32_t>(rig.bus.Read8(0x2134) | (rig.bus.Read8(0x2135) << 8) |
                                     (rig.bus.Read8(0x2136) << 16));
    };
    rig.W(0x211B, 0x34); rig.W(0x211B, 0x12); // M7A = $1234
    rig.W(0x211C, 0x10);                      // M7B's last byte = $10
    Check(product() == 0x012340, "$1234 x $10 = $012340");
    rig.W(0x211C, 0xFF);                      // -1
    Check(product() == 0xFFEDCC, "the 8-bit operand is signed: $1234 x -1 = $FFEDCC");
    rig.W(0x211B, 0x01); rig.W(0x211B, 0x00); // M7A = 1 (the SMAS RAM-fill idiom)
    rig.W(0x211C, 0xAB);
    Check(rig.bus.Read8(0x2134) == 0xAB, "M7A = 1 makes $2134 read back M7B's byte (the fill trick)");
    rig.W(0x211B, 0x00); rig.W(0x211B, 0x80); // M7A = -32768
    rig.W(0x211C, 0x80);                      // -128
    Check(product() == 0x400000, "-32768 x -128 = $400000 (24 bits, positive)");
}

} // namespace

int main() {
    Multiplier();
    ModeTwoHorizontal();
    ModeTwoVertical();
    ModeFour();
    OtherModesIgnoreTheTable();
    std::printf("%s (%d failure%s)\n", gFailures ? "FAIL" : "PASS", gFailures, gFailures == 1 ? "" : "s");
    return gFailures ? 1 : 0;
}
