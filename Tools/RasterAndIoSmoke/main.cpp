// libSoup smoke test for the hardware SMB3 needs (SMB3 plan, P0.1): the
// raster IRQ, per-scanline PPU state, and the CPU-side I/O registers.
//
// Drives the PPU and IRQ only through their registers, the way a game
// does. BG1's map gives every 8-line band of the screen its own colour, so
// whether a line was drawn, blanked, dimmed or showed the backdrop can be
// read straight off its pixels. Each case installs an IRQ handler, renders
// one frame and checks every line against what the hardware does:
//
//   * a V-count IRQ fires at VTIME and its writes show from VTIME + 1;
//   * one at a vertical-blank line (225-261) fires once before the next
//     frame's first line -- after the NMI, as on hardware (SMB2U's one-shot
//     VTIME $FF that switches its sky split off);
//   * a handler that re-arms VTIME to a later line fires again there, and
//     one re-armed to a passed line does not;
//   * with SetHandlerMayWaitForHBlank(true), the handler's first
//     WaitForHBlank() releases before line VTIME (V-count line 0 is not
//     displayed) and each later one costs one scanline -- SMB3's status-bar
//     split (blank, switch, restore) at VTIME $C0 blanks exactly lines
//     192-193, as a Mesen screenshot of the cartridge shows;
//   * a VTIME match while such a handler is suspended fires after it ends;
//   * a handler still waiting at the bottom of the screen is finished by
//     FinishFrame, not carried into the next frame;
//   * INIDISP (force blank, brightness), TM and BGMODE written mid-frame
//     take effect from the next line.
//
// Then the registers with no beam involved, each against its documented
// behaviour: the WRAM port ($2180-$2183, including a DMA through it, which
// is how SMB3 uses it), the multiply/divide unit ($4202-$4206 /
// $4214-$4217) and the H/V counter latch ($2137/$213C/$213D/$213F).
//
// Exits nonzero on any failure.

#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>

#include "Core/Bus.h"
#include "Core/DMA.h"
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
    static constexpr uint16_t kBG3Map = 0x0800;
    static constexpr uint16_t kChr = 0x1000;

    Rig() {
        ppu.AttachToBus(bus);
        hdma.AttachToBus(bus);
        irq.AttachToBus(bus);
        W(0x2105, 0x01);                  // Mode 1
        W(0x2107, (kBG1Map >> 10) << 2);  // BG1 map, 32x32
        W(0x2109, (kBG3Map >> 10) << 2);  // BG3 map, 32x32
        W(0x210B, kChr >> 12);            // BG1 characters
        W(0x210C, kChr >> 12);            // BG3 characters (same data, read as 2bpp)
        W(0x2115, 0x80);
        // Tiles 1-15 (4bpp), each solid colour index N.
        for (int n = 1; n <= 15; ++n) {
            VramAddr(static_cast<uint16_t>(kChr + n * 16));
            for (int half = 0; half < 2; ++half) {
                for (int row = 0; row < 8; ++row) {
                    W(0x2118, (n >> (half * 2)) & 1 ? 0xFF : 0x00);
                    W(0x2119, (n >> (half * 2 + 1)) & 1 ? 0xFF : 0x00);
                }
            }
        }
        // CGRAM: colour 0 (the backdrop) black-ish but distinct, the rest
        // distinct and bright.
        W(0x2121, 0x00);
        for (int i = 0; i < 128; ++i) {
            uint16_t c = i == 0 ? 0x0421 : static_cast<uint16_t>(0x4000 | (i * 37 % 0x3E0) | (i & 0x1F));
            W(0x2122, c & 0xFF);
            W(0x2122, c >> 8);
        }
        // BG1: map row r -> tile 1 + r % 15, palette r / 15 (distinct per band).
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c)
                VramWord(static_cast<uint16_t>(kBG1Map + r * 32 + c),
                         static_cast<uint16_t>((1 + r % 15) | ((r / 15) << 10)));
        // BG3: every entry 2bpp tile 6 (= the low planes of 4bpp tile 3): colour 3.
        for (int i = 0; i < 32 * 32; ++i) VramWord(static_cast<uint16_t>(kBG3Map + i), 6);
    }

    void W(uint16_t reg, int v) { bus.Write8(reg, static_cast<uint8_t>(v)); }
    void VramAddr(uint16_t word) { W(0x2116, word & 0xFF); W(0x2117, word >> 8); }
    void VramWord(uint16_t word, uint16_t value) {
        VramAddr(word);
        W(0x2118, value & 0xFF);
        W(0x2119, value >> 8);
    }
    // A frame's starting state: screen on, BG1 only, V-IRQ at `vtime`.
    void Arm(int vtime, int tm = 0x01, int inidisp = 0x0F) {
        W(0x2100, inidisp);
        W(0x2105, 0x01);
        W(0x212C, tm);
        W(0x4209, vtime & 0xFF);
        W(0x420A, vtime >> 8);
        W(0x4200, 0x20); // V-count IRQ
    }
    void Render() { ppu.RenderFrame(fb.data(), bus, hdma, irq); }
    uint32_t At(int y) const { return fb[y * 256 + 8]; }
    bool Black(int y) const { return (At(y) & 0xFFFFFF) == 0; }
};

// Lines [first, last] all satisfy `pred`.
bool All(int first, int last, const std::function<bool(int)>& pred) {
    for (int y = first; y <= last; ++y)
        if (!pred(y)) return false;
    return true;
}

} // namespace

int main() {
    std::printf("libSoup raster IRQ / per-scanline PPU / CPU I/O smoke test\n");

    // Reference picture: no IRQ, BG1 everywhere.
    std::vector<uint32_t> ref(224);
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        r.Arm(0x1FF);
        r.W(0x4200, 0x00);
        r.Render();
        for (int y = 0; y < 224; ++y) ref[y] = r.At(y);
    }

    std::printf("V-count IRQ, plain handler\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        int fires = 0;
        r.irq.SetHandler([&](Soup::Bus& b) { ++fires; b.Write8(0x2100, 0x80); });
        r.Arm(100);
        r.Render();
        Check(fires == 1, "fires once");
        Check(All(0, 100, [&](int y) { return r.At(y) == ref[y]; }), "lines 0-100 untouched");
        Check(All(101, 223, [&](int y) { return r.Black(y); }), "force blank from line 101 (VTIME + 1)");
    }

    std::printf("VTIME 0 fires before line 1\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        r.irq.SetHandler([&](Soup::Bus& b) { b.Write8(0x2100, 0x80); });
        r.Arm(0);
        r.Render();
        Check(r.At(0) == ref[0] && All(1, 223, [&](int y) { return r.Black(y); }), "line 0 drawn, 1+ blank");
    }

    std::printf("VTIME in the vertical blank fires before the frame\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        int fires = 0;
        r.irq.SetHandler([&](Soup::Bus& b) { ++fires; b.Write8(0x2100, 0x80); });
        r.Arm(0xFF);
        r.Render();
        Check(fires == 1, "line 255 fires once");
        Check(All(0, 223, [&](int y) { return r.Black(y); }), "its write shows from line 0");
    }

    std::printf("Re-arming VTIME inside the handler\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        int fires = 0;
        r.irq.SetHandler([&](Soup::Bus& b) {
            ++fires;
            if (fires == 1) { b.Write8(0x2100, 0x08); b.Write8(0x4209, 150); }        // dim, again at 150
            else if (fires == 2) { b.Write8(0x2100, 0x0F); b.Write8(0x4209, 50); }    // bright, 50 has passed
        });
        r.Arm(100);
        r.Render();
        Check(fires == 2, "fires twice (the passed line 50 does not fire)");
        Check(All(0, 100, [&](int y) { return r.At(y) == ref[y]; }), "0-100 full brightness");
        Check(All(101, 150, [&](int y) { return r.At(y) != ref[y] && !r.Black(y); }), "101-150 dimmed");
        Check(All(151, 223, [&](int y) { return r.At(y) == ref[y]; }), "151+ full brightness again");
        fires = 0;
        r.Arm(100);
        r.Render();
        Check(fires == 2, "the next frame fires again from VTIME");
    }

    // SMB3's status-bar arm: wait, blank; wait, switch; wait, restore.
    auto statusBar = [](Soup::Bus& b) {
        Soup::IRQ::WaitForHBlank();
        b.Write8(0x2100, 0x80);
        Soup::IRQ::WaitForHBlank();
        b.Write8(0x212C, 0x04); // BG3 only
        Soup::IRQ::WaitForHBlank();
        b.Write8(0x2100, 0x0F);
    };

    std::printf("Scanline-spanning handler (fiber mode)\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        r.irq.SetHandlerMayWaitForHBlank(true);
        r.irq.SetHandler(statusBar);
        r.Arm(192); // SMB3's VTIME $C0
        r.Render();
        Check(All(0, 191, [&](int y) { return r.At(y) == ref[y]; }), "0-191 untouched");
        Check(r.Black(192) && r.Black(193), "exactly lines 192-193 blanked");
        const uint32_t bg3 = r.At(194);
        Check(!r.Black(194) && bg3 != ref[194], "194 shows the switched layers");
        Check(All(194, 223, [&](int y) { return r.At(y) == bg3; }), "194-223 all BG3 (TM changed mid-frame)");
        r.Arm(192);
        r.Render();
        Check(r.Black(192) && r.Black(193) && r.At(194) == bg3, "the same again on the next frame");
    }

    std::printf("The same handler without fiber mode (the collapsed model)\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        r.irq.SetHandler(statusBar);
        r.Arm(191);
        r.Render();
        Check(All(0, 191, [&](int y) { return r.At(y) == ref[y]; }), "0-191 untouched");
        Check(!r.Black(192) && !r.Black(193), "no blank lines: every wait is the fire boundary");
    }

    std::printf("A VTIME match while a handler is suspended\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        int fires = 0;
        r.irq.SetHandlerMayWaitForHBlank(true);
        r.irq.SetHandler([&](Soup::Bus& b) {
            ++fires;
            if (fires == 1) {
                // Fired at the boundary before line 101 (VTIME 101 in fiber
                // mode); VTIME 102 matches at the next one while we wait.
                b.Write8(0x4209, 102);
                Soup::IRQ::WaitForHBlank();
                Soup::IRQ::WaitForHBlank();
                Soup::IRQ::WaitForHBlank(); // done at the boundary before line 103
            } else {
                b.Write8(0x2100, 0x80);
            }
        });
        r.Arm(101);
        r.Render();
        Check(fires == 2, "the latched IRQ is taken after the first returns");
        Check(All(0, 102, [&](int y) { return !r.Black(y); }) && All(103, 223, [&](int y) { return r.Black(y); }),
              "its write shows from line 103");
    }

    std::printf("A handler still waiting at the bottom of the screen\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        int finished = 0;
        r.irq.SetHandlerMayWaitForHBlank(true);
        r.irq.SetHandler([&](Soup::Bus& b) {
            Soup::IRQ::WaitForHBlank();
            Soup::IRQ::WaitForHBlank(); // no line 224: FinishFrame supplies it
            Soup::IRQ::WaitForHBlank();
            b.Write8(0x2130, 0x00);
            ++finished;
        });
        r.Arm(222);
        r.Render();
        Check(finished == 1, "FinishFrame runs it to the end within the frame");
        r.Arm(222);
        r.Render();
        Check(finished == 2, "and it fires normally the next frame");
    }

    std::printf("BGMODE switched mid-frame\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        r.irq.SetHandler([&](Soup::Bus& b) { b.Write8(0x2105, 0x02); }); // Mode 2: BG3 is no layer
        r.Arm(100, 0x04); // BG3 only
        r.Render();
        const uint32_t bg3 = r.At(50);
        Check(!r.Black(50) && All(0, 100, [&](int y) { return r.At(y) == bg3; }), "0-100 BG3 in Mode 1");
        Check(All(101, 223, [&](int y) { return r.At(y) != bg3; }), "101+ backdrop once Mode 2 removes BG3");
    }

    std::printf("Turning fiber mode off\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        r.irq.SetHandlerMayWaitForHBlank(true);
        r.irq.SetHandler(statusBar);
        r.Arm(191);
        r.Render();
        r.irq.SetHandlerMayWaitForHBlank(false);
        r.Arm(191);
        r.Render();
        Check(!r.Black(192) && !r.Black(193), "handlers run plainly again");
    }

    std::printf("WRAM port ($2180-$2183)\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        auto addr = [&](uint32_t a) {
            r.W(0x2181, a & 0xFF);
            r.W(0x2182, (a >> 8) & 0xFF);
            r.W(0x2183, (a >> 16) & 1);
        };
        addr(0x01234);
        r.W(0x2180, 0x11);
        r.W(0x2180, 0x22);
        r.W(0x2180, 0x33);
        Check(r.bus.Read8(0x7E1234) == 0x11 && r.bus.Read8(0x7E1235) == 0x22 && r.bus.Read8(0x7E1236) == 0x33,
              "writes land in WRAM and the address increments");
        addr(0x01235);
        const uint8_t first = r.bus.Read8(0x2180);
        const uint8_t second = r.bus.Read8(0x2180);
        Check(first == 0x22 && second == 0x33, "reads increment too");
        addr(0x0FFFF);
        r.W(0x2180, 0xA1);
        r.W(0x2180, 0xA2);
        Check(r.bus.Read8(0x7EFFFF) == 0xA1 && r.bus.Read8(0x7F0000) == 0xA2, "bank $7E carries into $7F");
        addr(0x1FFFF);
        r.W(0x2180, 0xB1);
        r.W(0x2180, 0xB2);
        Check(r.bus.Read8(0x7FFFFF) == 0xB1 && r.bus.Read8(0x7E0000) == 0xB2, "the 17-bit address wraps");

        // DMA ROM -> WRAM through B-bus $80, mode 0 (SMB3_DMADataBlockToRAM).
        Soup::DMA dma(r.hdma);
        dma.AttachToBus(r.bus);
        std::vector<uint8_t> rom(64);
        for (size_t i = 0; i < rom.size(); ++i) rom[i] = static_cast<uint8_t>(0x40 + i);
        r.bus.MapROMRegion(0x208000, rom.data(), rom.size());
        addr(0x13000);
        r.W(0x4300, 0x00);
        r.W(0x4301, 0x80);
        r.W(0x4302, 0x00);
        r.W(0x4303, 0x80);
        r.W(0x4304, 0x20);
        r.W(0x4305, 64);
        r.W(0x4306, 0);
        r.W(0x420B, 0x01);
        bool ok = true;
        for (int i = 0; i < 64; ++i) ok = ok && r.bus.Read8(0x7F3000 + i) == 0x40 + i;
        Check(ok, "a DMA to $2180 copies ROM into WRAM");
    }

    std::printf("Multiply/divide ($4202-$4206, $4214-$4217)\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        auto rd16 = [&](uint16_t lo) {
            const int l = r.bus.Read8(lo);
            return l | (r.bus.Read8(static_cast<uint16_t>(lo + 1)) << 8);
        };
        r.W(0x4202, 200);
        r.W(0x4203, 150);
        Check(rd16(0x4216) == 30000 && rd16(0x4214) == 150, "200 * 150 = 30000; RDDIV takes the multiplier");
        r.W(0x4202, 0xFF);
        r.W(0x4203, 0xFF);
        Check(rd16(0x4216) == 0xFE01, "$FF * $FF is unsigned");
        r.W(0x4204, 50000 & 0xFF);
        r.W(0x4205, 50000 >> 8);
        r.W(0x4206, 7);
        Check(rd16(0x4214) == 7142 && rd16(0x4216) == 6, "50000 / 7 = 7142 r 6");
        r.W(0x4206, 0);
        Check(rd16(0x4214) == 0xFFFF && rd16(0x4216) == 50000, "divide by zero: $FFFF r dividend");
    }

    std::printf("H/V counter latch ($2137, $213C/$213D, $213F)\n");
    {
        auto rig = std::make_unique<Rig>(); // a Rig holds a whole Bus + PPU: heap, not stack
        Rig& r = *rig;
        r.bus.Read8(0x2137);
        const uint8_t h0 = r.bus.Read8(0x213C);
        const uint8_t h1 = r.bus.Read8(0x213C);
        Check(h0 == 0 && h1 == 0, "no source installed: both counters read 0");
        r.bus.Read8(0x213F);
        uint16_t tick = 0x1A5;
        r.ppu.SetHVCounterSource([&](uint16_t& h, uint16_t& v) { h = tick; v = 0x0C3; });
        r.bus.Read8(0x2137);
        tick = 0x010; // latched: a later change does not show until the next latch
        const uint8_t lo = r.bus.Read8(0x213C);
        const uint8_t hi = r.bus.Read8(0x213C);
        Check(lo == 0xA5 && hi == 0x01, "OPHCT: low byte, then bit 8");
        Check(r.bus.Read8(0x213C) == 0xA5, "the flip-flop alternates on its own");
        const uint8_t vlo = r.bus.Read8(0x213D);
        const uint8_t vhi = r.bus.Read8(0x213D);
        Check(vlo == 0xC3 && vhi == 0x00, "OPVCT has its own flip-flop");
        const uint8_t stat78a = r.bus.Read8(0x213F);
        const uint8_t stat78b = r.bus.Read8(0x213F);
        Check((stat78a & 0x40) != 0 && (stat78b & 0x40) == 0, "$213F reports the latch once");
        Check(r.bus.Read8(0x213C) == 0xA5, "$213F resets the flip-flops");
        // A latch does NOT reset the flip-flop -- only $213F does. SMB3's
        // Podoboo latches and reads $213C once each time and never reads
        // $213F, so consecutive flames see the low byte and bit 8 in turn.
        r.bus.Read8(0x2137);
        Check(r.bus.Read8(0x213C) == 0x00, "a new latch after one odd read returns bit 8 first");
        r.bus.Read8(0x2137);
        Check(r.bus.Read8(0x213C) == 0x10, "and the next one the new low byte");
    }

    std::printf("%s (%d failure%s)\n", gFailures ? "FAIL" : "PASS", gFailures, gFailures == 1 ? "" : "s");
    return gFailures ? 1 : 0;
}
