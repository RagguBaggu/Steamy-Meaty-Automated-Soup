// Soup::PPU BG guest tags smoke test (docs/EDITOR_PLAN.md, E9 step 1).
//
// Drives the PPU through its registers, as OffsetPerTileSmoke does: BG1's
// map holds tile 1 everywhere, a solid colour 1. A guest bank whose tile 1
// is solid colour 5 is set up, and each case tags some tilemap words with
// it and checks the picture: the tagged words' pixels take the bank's art
// (and, with them, its BG colours), every other pixel stays as it was, and
// clearing the tags, or tagging with a bank that is not there, gives the
// untagged picture back exactly. Exits nonzero on any failure.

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

    static constexpr uint16_t kBG1Map = 0x0000; // words
    static constexpr uint16_t kBG1Chr = 0x1000;

    Rig() {
        ppu.AttachToBus(bus);
        hdma.AttachToBus(bus);
        irq.AttachToBus(bus);
        W(0x2100, 0x0F);                 // screen on, full brightness
        W(0x2105, 0x01);                 // mode 1
        W(0x2107, (kBG1Map >> 10) << 2); // BG1 map, 32x32
        W(0x210B, kBG1Chr >> 12);        // BG1 characters
        W(0x212C, 0x01);                 // main screen: BG1 only
        W(0x2115, 0x80);                 // VRAM: increment after the high byte
        SolidTile(1, 1);
        for (int i = 0; i < 32 * 32; ++i) VramWord(static_cast<uint16_t>(kBG1Map + i), 0x0001); // tile 1, palette 0
        // CGRAM: colour i of palette p -> a distinct BGR555.
        W(0x2121, 0x00);
        for (int p = 0; p < 8; ++p) {
            for (int i = 0; i < 16; ++i) {
                const uint16_t c = static_cast<uint16_t>((i * 2) | ((p * 4) << 5) | ((i + p) << 10));
                W(0x2122, c & 0xFF);
                W(0x2122, c >> 8);
            }
        }
    }

    void W(uint16_t reg, int v) { bus.Write8(reg, static_cast<uint8_t>(v)); }
    void VramAddr(uint16_t word) {
        W(0x2116, word & 0xFF);
        W(0x2117, word >> 8);
    }
    void VramWord(uint16_t word, uint16_t value) {
        VramAddr(word);
        W(0x2118, value & 0xFF);
        W(0x2119, value >> 8);
    }
    // Tile `n` solid colour index `index`, in VRAM (4bpp: plane k = bit k).
    void SolidTile(int n, int index) {
        VramAddr(static_cast<uint16_t>(kBG1Chr + n * 16));
        for (int half = 0; half < 2; ++half) {
            for (int row = 0; row < 8; ++row) {
                W(0x2118, (index >> (half * 2)) & 1 ? 0xFF : 0x00);
                W(0x2119, (index >> (half * 2 + 1)) & 1 ? 0xFF : 0x00);
            }
        }
    }
    std::vector<uint32_t> Render() {
        ppu.RenderFrame(fb.data(), bus, hdma, irq);
        return fb;
    }
};

// A bank image: VRAM as it is, with tile 1 made solid colour `index`.
std::vector<uint8_t> BankImage(const Soup::PPU& ppu, int index) {
    std::vector<uint8_t> vram(ppu.DebugVRAM(), ppu.DebugVRAM() + 0x10000);
    const size_t at = (Rig::kBG1Chr + 16u) * 2u;
    for (int half = 0; half < 2; ++half) {
        for (int row = 0; row < 8; ++row) {
            vram[at + static_cast<size_t>(half) * 16 + static_cast<size_t>(row) * 2] = (index >> (half * 2)) & 1 ? 0xFF : 0x00;
            vram[at + static_cast<size_t>(half) * 16 + static_cast<size_t>(row) * 2 + 1] = (index >> (half * 2 + 1)) & 1 ? 0xFF : 0x00;
        }
    }
    return vram;
}

} // namespace

int main() {
    std::printf("Soup::PPU BG guest tags\n");
    Rig r;
    const std::vector<uint32_t> base = r.Render();
    const uint32_t colour1 = base[0];

    // Bank 64: tile 1 is colour 5. A word with tile 1 (map tile (3, 2): screen
    // pixels x 24-31; BG's line gap puts map row 2's rows at screen 15-22)
    // tagged with it.
    const std::vector<uint8_t> image = BankImage(r.ppu, 5);
    r.ppu.SetGuestBank(64, image.data(), nullptr);
    r.ppu.SetBgGuestTags({{static_cast<uint16_t>(Rig::kBG1Map + 2 * 32 + 3), 64}});
    const std::vector<uint32_t> tagged = r.Render();
    // The colour 5 the bank's art shows, as an untagged tile 5 would draw it.
    r.SolidTile(2, 5);
    r.VramWord(Rig::kBG1Map, 0x0002);
    const uint32_t colour5 = r.Render()[0];
    r.VramWord(Rig::kBG1Map, 0x0001);
    int inside = 0, insideRight = 0, outsideSame = 0, outside = 0;
    for (int y = 0; y < 224; ++y) {
        for (int x = 0; x < 256; ++x) {
            const size_t i = static_cast<size_t>(y) * 256 + static_cast<size_t>(x);
            const bool in = x >= 24 && x < 32 && y >= 15 && y < 23;
            if (in) {
                ++inside;
                insideRight += tagged[i] == colour5;
            } else {
                ++outside;
                outsideSame += tagged[i] == base[i];
            }
        }
    }
    char what[160];
    std::snprintf(what, sizeof what, "a tagged word draws the bank's art (%d of %d pixels colour 5), nothing else changes (%d of %d)", insideRight,
                  inside, outsideSame, outside);
    Check(colour1 != colour5 && inside == 64 && insideRight == 64 && outsideSame == outside, what);
    Check(r.ppu.DebugBgGuestTagAtScreen(0, 26, 18) == 64 && r.ppu.DebugBgGuestTagAtScreen(0, 40, 18) == 0,
          "DebugBgGuestTagAtScreen names the tagged word's bank, and 0 elsewhere");

    // The bank's own BG colours: the same pixels in its colour 5.
    std::vector<uint8_t> colours(256, 0);
    colours[5 * 2] = 0x1F; // pure red
    r.ppu.SetGuestBankBgColors(64, colours.data());
    const std::vector<uint32_t> recoloured = r.Render();
    const size_t at = static_cast<size_t>(18) * 256 + 26;
    Check(recoloured[at] != tagged[at] && (recoloured[at] & 0x00FFFFFFu) == 0x0000FFu,
          "a bank with BG colours draws its words in them");
    Check(recoloured[static_cast<size_t>(18) * 256 + 40] == base[static_cast<size_t>(18) * 256 + 40],
          "and untagged words keep CGRAM's");

    // Cleared, and a tag naming a bank that is not set up: the plain picture.
    r.ppu.ClearBgGuestTags();
    Check(r.Render() == base && r.ppu.BgGuestTaggedWords() == 0, "cleared, the picture is the untagged one exactly");
    r.ppu.SetBgGuestTags({{static_cast<uint16_t>(Rig::kBG1Map + 2 * 32 + 3), 65}});
    Check(r.Render() == base, "a tag naming an empty bank draws VRAM's art");
    r.ppu.SetBgGuestTags({{static_cast<uint16_t>(Rig::kBG1Map + 2 * 32 + 3), 128}});
    Check(r.ppu.BgGuestTaggedWords() == 0, "a bank past kGuestBankCount (127) is refused");
    r.ppu.SetGuestBank(127, image.data(), nullptr);
    Check(r.ppu.DebugGuestBankVram(127) != nullptr, "bank 127 can be set up");
    r.ppu.ClearBgGuestTags();
    // Two tags replace each other as a set: only the second's word is tagged.
    r.ppu.SetBgGuestTags({{static_cast<uint16_t>(Rig::kBG1Map + 5), 64}});
    r.ppu.SetBgGuestTags({{static_cast<uint16_t>(Rig::kBG1Map + 6), 64}});
    Check(r.ppu.BgGuestTagAt(Rig::kBG1Map + 5) == 0 && r.ppu.BgGuestTagAt(Rig::kBG1Map + 6) == 64 && r.ppu.BgGuestTaggedWords() == 1,
          "tags are latched as a set");

    std::printf("\nBG GUEST SMOKE: %s (%d failure%s)\n", gFailures ? "FAIL" : "PASS", gFailures, gFailures == 1 ? "" : "s");
    return gFailures ? 1 : 0;
}
