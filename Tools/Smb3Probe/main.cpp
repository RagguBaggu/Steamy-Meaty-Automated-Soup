// Smb3Probe: the headless check for the SMB3 port (docs/SMB3_PORT_PLAN.md).
//
// SMB3's own instrument, as Smb2uProbe is SMB2U's: Tools/Smb1PlayerProbe is
// SMB1/SMBLL's and another session's working file.
//
//   Smb3Probe [--shell] [--skip-title] [--frames N] [--render] [--shot N]
//             [--shot-dir D] [--ram A:LEN] [--poke A:V@F] [--press F:BTN] [-v]
//   Smb3Probe --check
//   Smb3Probe --demo3
//   Smb3Probe --oracle-dump D [--rom FILE]
//   Smb3Probe --oracle-title D [--rom FILE]
//
// Default run: start SMB3 -- through the shell's own menus with --shell (so
// GameMode07/08 and the music-bank upload run), else with
// Cartridge::DebugLaunchSMB3 -- run N frames (default 300), and print the
// P0 facts: $7FFF00, frames, VBlanks, fiber yields and stack high water,
// IRQs, and every stub reached.
//   --skip-title   start the fiber past SMB3_ProcessTitleScreen (the debug
//                  entry; not with --shell).
//   --render       run the PPU each frame. The raster IRQ runs only while
//                  rendering, so anything with a status bar needs it.
//   --shot N       write the frame N frames after SMB3 starts to
//                  <shot-dir>/smb3_N.ppm (repeatable; implies --render).
//   --ram A:LEN    after the run, print LEN bytes from 24-bit address A (hex;
//                  $0000-$1FFF is low WRAM). Repeatable.
//   --poke A:V@F   write byte V to address A (hex) just before SMB3 frame F.
//   --press F:BTN  hold buttons from SMB3 frame F for 4 frames; BTN is any
//                  of S(tart) E(select) A B X Y L R U D < > (d-pad left and
//                  right) -- e.g. 120:S or 300:>B.
//   -v             print $7FFF00, the VBlank path and the frame counter each frame.
//
// --check        the P0/M1 gate as assertions (exit code 1 on a failure):
//                the shell handoff, the music-bank upload, init's WRAM, the
//                fiber's health, the title's graphics and curtain in VRAM,
//                the scene ending in the menu, GetRand against an LFSR
//                model, the status bar's two blanked lines and the
//                airship's five re-armed splits.
// --demo3        the SMAS attract cycle reaching demo 3 (SMB3): SMB3's own
//                title runs and leaves by itself; Start leaves at once.
// --oracle-dump D  write the states oracle_check.py runs the cartridge's own
//                code from: nine decompressions, and 40 staged VBlank/IRQ
//                states with the port's result and its ordered register
//                writes. Maps the whole cartridge from --rom (default
//                rom/Super Mario All-Stars (USA).sfc) so both sides read the
//                same bytes everywhere.
// --oracle-title D  the same for the title screen's routines (M1): a real
//                title run, sampled at the states each routine sees (the
//                curtain, the scene, the fade, menu presses), each sample
//                dumped, run through Game::DebugCallRoutine and put back.
//
// Run from the repo root (Assets/ resolves relative to it).

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "Assets/AssetStore.h"
#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/DMA.h"
#include "Core/HDMA.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Core/SpcSongProvider.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMB3/Generated/Defs.h"

namespace {

namespace Ram = Games::SMB3::Ram;
constexpr uint32_t OAMBuffer_XDisp(uint32_t i) { return Games::SMB3::OAMBuffer::XDisp(i); }

constexpr uint8_t kGameX2SMB3 = 0x08;
constexpr int kTapFrames = 4;

struct Tap {
    int frame;
    uint16_t buttons;
};

// The shell's menus into SMB3: Start on the title, three Rights on game
// select, Start to open the file window, Start to launch.
const std::vector<Tap> kShellTaps = {
    {400, Soup::Input::kStart}, {700, Soup::Input::kRight}, {800, Soup::Input::kRight},
    {900, Soup::Input::kRight}, {1000, Soup::Input::kStart}, {1150, Soup::Input::kStart},
};

// Logs every stream handed to the SPC, so --check can see the music-bank
// upload the shell makes before launching SMB3.
struct SpyProvider : Soup::Audio::SpcSongProvider {
    std::vector<std::vector<uint8_t>> uploads;
    void UploadApuData(const uint8_t* stream, size_t size) override {
        uploads.emplace_back(stream, stream + size);
        Soup::Audio::SpcSongProvider::UploadApuData(stream, size);
    }
};

bool LoadTitle(const Assets::AssetStore& s, Games::SMAS::Boot::TitleScreenAssets& o) {
    struct F {
        const char* name;
        uint8_t* data;
        size_t size;
    };
    const F files[] = {
        {"SMAS_TitleScreenGFX_Section1", o.titleScreenGfxSection1.data(), o.titleScreenGfxSection1.size()},
        {"SMAS_TitleScreenGFX_Section2", o.titleScreenGfxSection2.data(), o.titleScreenGfxSection2.size()},
        {"SMAS_SplashScreenGFX", o.splashScreenGfx.data(), o.splashScreenGfx.size()},
        {"SMAS_TriangleTransitionalEffectGFX", o.triangleTransitionalEffectGfx.data(), o.triangleTransitionalEffectGfx.size()},
        {"SMAS_TriangleTransitionalEffectTilemap", o.triangleTransitionalEffectTilemap.data(),
         o.triangleTransitionalEffectTilemap.size()},
        {"SMAS_TitleScreenTilemap", o.titleScreenTilemap.data(), o.titleScreenTilemap.size()},
        {"SMAS_BoxArtGFX_Section1", o.boxArtGfxSection1.data(), o.boxArtGfxSection1.size()},
        {"SMAS_BoxArtGFX_Section2", o.boxArtGfxSection2.data(), o.boxArtGfxSection2.size()},
        {"SMAS_GameSelectScreenTilemap", o.gameSelectScreenTilemap.data(), o.gameSelectScreenTilemap.size()},
        {"SMAS_GameSelectScreenPalette", o.gameSelectScreenPalette.data(), o.gameSelectScreenPalette.size()},
        {"SMAS_TitleScreenPalette_Dark", o.titleScreenPaletteDark.data(), o.titleScreenPaletteDark.size()},
        {"SMAS_TitleScreenPalette_Light", o.titleScreenPaletteLight.data(), o.titleScreenPaletteLight.size()},
        {"SMAS_TitleScreenTextGFX", o.titleScreenTextGfx.data(), o.titleScreenTextGfx.size()},
        {"SMAS_FileSelectGFX", o.fileSelectGfx.data(), o.fileSelectGfx.size()},
    };
    for (const F& f : files) {
        if (!s.CopyExact(f.name, f.data, f.size)) {
            std::fprintf(stderr, "missing asset %s\n", f.name);
            return false;
        }
    }
    return true;
}

// The whole machine, heap-allocated (a Bus plus a PPU is large).
struct Rig {
    Soup::Bus bus;
    Soup::PPU ppu;
    Soup::APU apu;
    Soup::Input input;
    Soup::IRQ irq;
    Soup::HDMA hdma;
    Soup::DMA dma{hdma};
    Assets::AssetStore assets{"Assets"};
    SpyProvider* spy = nullptr;
    std::unique_ptr<Games::SMAS::Cartridge> cart;
    std::vector<uint32_t> fb = std::vector<uint32_t>(256 * 224);

    bool Boot() {
        ppu.AttachToBus(bus);
        apu.AttachToBus(bus);
        irq.AttachToBus(bus);
        input.AttachToBus(bus);
        hdma.AttachToBus(bus);
        dma.AttachToBus(bus);
        bus.AllocateSRAM(0x2000); // fresh SRAM every run: Save/ is never read
        std::string error;
        if (!assets.LoadAll(error)) {
            std::fprintf(stderr, "assets: %s (import the ROM first)\n", error.c_str());
            return false;
        }
        assets.MapOntoBus(bus);
        Games::SMAS::Cartridge::ShellAssets sa;
        auto provider = std::make_unique<SpyProvider>();
        spy = provider.get();
        const std::vector<uint8_t>* engine = assets.Find("SMAS_SPCEngine");
        if (!engine || !provider->LoadEngine(engine->data(), engine->size(), 0x0500)) {
            std::fprintf(stderr, "no SPC engine image\n");
            return false;
        }
        apu.SetSongProvider(std::move(provider));
        sa.audio.randomChatterSamples = *assets.Find("SMAS_RandomChatterSamples");
        sa.audio.mainSamples = *assets.Find("SMAS_MainSamples");
        sa.audio.smb1MusicBank = *assets.Find("SMB1_MusicBank");
        sa.audio.smb2uMusicBank = *assets.Find("SMB2U_MusicBank");
        sa.audio.smb3LevelMusicBank = *assets.Find("SMB3_MusicBank_Level");
        sa.audio.smb3OverworldMusicBank = *assets.Find("SMB3_MusicBank_Overworld");
        sa.hasAudio = true;
        sa.hasTitleScreen = LoadTitle(assets, sa.titleScreen);
        sa.hasPremadeSaveFileData = assets.CopyExact("SMAS_PremadeSaveFileData", sa.premadeSaveFileData.data(),
                                                     sa.premadeSaveFileData.size());
        if (!sa.hasTitleScreen || !sa.hasPremadeSaveFileData) {
            return false;
        }
        cart = std::make_unique<Games::SMAS::Cartridge>(bus, ppu, apu, input, irq, sa);
        cart->PowerOn();
        return true;
    }

    void Frame(uint16_t pad, bool render) {
        input.DebugSetState(0, pad);
        cart->RunFrame();
        if (render) {
            ppu.RenderFrame(fb.data(), bus, hdma, irq);
        }
    }

    // Drive the shell's menus until $7FFF00 says SMB3. Returns the frame it
    // happened on, or -1.
    int RunShellIntoSmb3(bool render) {
        for (int f = 0; f < 1600; ++f) {
            uint16_t pad = 0;
            for (const Tap& t : kShellTaps) {
                if (f >= t.frame && f < t.frame + kTapFrames) pad |= t.buttons;
            }
            Frame(pad, render);
            if (bus.Read8(0x7FFF00) == kGameX2SMB3) return f;
        }
        return -1;
    }

    void WritePpm(const std::string& path) const {
        std::FILE* out = std::fopen(path.c_str(), "wb");
        if (!out) return;
        std::fprintf(out, "P6\n256 224\n255\n");
        for (uint32_t px : fb) {
            const unsigned char rgb[3] = {static_cast<unsigned char>(px & 0xFF), static_cast<unsigned char>((px >> 8) & 0xFF),
                                          static_cast<unsigned char>((px >> 16) & 0xFF)};
            std::fwrite(rgb, 1, 3, out);
        }
        std::fclose(out);
    }
};

int g_failures = 0;
void Check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

uint16_t ParseButtons(const std::string& s) {
    uint16_t b = 0;
    for (char c : s) {
        switch (c) {
            case 'S': b |= Soup::Input::kStart; break;
            case 'E': b |= Soup::Input::kSelect; break;
            case 'A': b |= Soup::Input::kA; break;
            case 'B': b |= Soup::Input::kB; break;
            case 'X': b |= Soup::Input::kX; break;
            case 'Y': b |= Soup::Input::kY; break;
            case 'L': b |= Soup::Input::kL; break;
            case 'R': b |= Soup::Input::kR; break;
            case 'U': b |= Soup::Input::kUp; break;
            case 'D': b |= Soup::Input::kDown; break;
            case '<': b |= Soup::Input::kLeft; break;
            case '>': b |= Soup::Input::kRight; break;
            default: std::fprintf(stderr, "unknown button '%c'\n", c); std::exit(2);
        }
    }
    return b;
}

void PrintFacts(Rig& r) {
    Games::SMB3::Game& g = r.cart->Smb3();
    std::printf("$7FFF00 = %02X\n", r.bus.Read8(0x7FFF00));
    std::printf("frames %llu, VBlanks %llu, fiber yields %llu, stack high water %zu bytes, IRQs %llu, NMI %s\n",
                g.FrameCount(), g.VBlankCount(), g.FiberYields(), g.FiberStackHighWater(), g.IrqCount(),
                g.NmiEnabled() ? "on" : "off");
    std::printf("VBlank path $%02X, raster effect $%02X, frame counter $%02X\n", r.bus.Read8(Ram::Global_CurrentVBlankRoutinePath),
                r.bus.Read8(Ram::Global_CurrentRasterEffect), r.bus.Read8(Ram::Global_FrameCounter));
    for (const std::string& s : g.StubsHit()) std::printf("stub: %s\n", s.c_str());
}

// --- --check -------------------------------------------------------------------------

int RunCheck() {
    auto r = std::make_unique<Rig>();
    if (!r->Boot()) return 1;
    const int launched = r->RunShellIntoSmb3(true);
    std::printf("SMB3 launched at shell frame %d\n", launched);
    Check(launched >= 0, "game select -> SMB3 sets $7FFF00 = 8");
    bool uploaded = false;
    for (const auto& u : r->spy->uploads) uploaded = uploaded || u == *r->assets.Find("SMB3_MusicBank_Level");
    Check(uploaded, "GameMode07 hands the SPC SMB3's level music bank ($0C8000)");

    Games::SMB3::Game& g = r->cart->Smb3();
    // The curtain's tilemap, before the logo's stripe images draw over it.
    for (int i = 0; i < 10; ++i) r->Frame(0, true);
    const uint8_t* early = r->ppu.DebugVRAM();
    Check(early[0] == 0xF0 && early[1] == 0x01 && early[2] == 0xF1 && early[3] == 0x01 && early[4] == 0xF1 &&
              early[5] == 0x41 && early[6] == 0xF0 && early[7] == 0x41,
          "SMB3_UploadCurtainTilemap: $01F0 $01F1 $41F1 $41F0 at VRAM $0000");
    for (int i = 10; i < 400; ++i) r->Frame(0, true);
    PrintFacts(*r);
    Check(r->bus.Read8(0x7FFF00) == kGameX2SMB3, "still in SMB3 after 400 frames");
    Check(g.NmiEnabled() && g.VBlankCount() == g.FrameCount(), "NMI on, a VBlank every frame");
    Check(g.FiberYields() >= 399, "the fiber yields once per frame");
    Check(g.StubsHit().empty(), "no stub reached (the title screen is M1's, and complete)");

    auto& bus = r->bus;
    Check(bus.Read8(0x7E3968) == 0x1F && bus.Read8(0x7E3969) == 0x40, "CODE_208051: $7E3968/9 = $1F/$40");
    Check(bus.Read8(Ram::Global_LoadOverworldMusicBank) == 0x01, "CODE_208051: LoadOverworldMusicBank = 1");
    Check(bus.Read8(Ram::Global_CurrentVBlankRoutinePath) == 0x20 && bus.Read8(Ram::Global_CurrentRasterEffect) == 0x20,
          "VBlank path and raster effect $20");
    Check(bus.Read8(0x1206) == 0x15 && bus.Read8(Ram::Global_MusicCh1) == 0x00,
          "the title music ($15) went out through port 2 and MusicCh1 was cleared");
    Check(bus.Read8(Ram::Global_OAMSizeAndDataAreaDesignationMirror) == 0x03 &&
              bus.Read8(Ram::Global_BGModeAndTileSizeSettingMirror) == 0x09,
          "SMASSMB3Reset: OBSEL/BGMODE mirrors $03/$09");
    Check(bus.Read8(Ram::Global_MainScreenLayersMirror) == 0x11 && bus.Read8(Ram::Global_ColorMathSelectAndEnableMirror) == 0x20,
          "the title head's colour-math mirrors");
    Check(bus.Read8(0x1C) == 0x01 && bus.Read8(Ram::Global_WaitForVBlankFlag) == 0xFF,
          "a wait armed ($1C) and released by the VBlank's DEC ($FF)");
    // The title's own VRAM: its first graphics DMA (VRAM $2000, from
    // $37C000) and the curtain's first four tilemap words.
    const uint8_t* vram = r->ppu.DebugVRAM();
    bool gfx = true;
    for (uint32_t i = 0; i < 0x2000; ++i) gfx = gfx && vram[0x4000 + i] == bus.Read8(0x37C000 + i);
    Check(gfx, "SMB3_LoadTitleScreenGraphics: VRAM $2000-$2FFF = the cartridge's $37C000");
    // On to the menu (state 3) by the script alone.
    int menuAt = -1;
    for (int i = 0; i < 2500 && menuAt < 0; ++i) {
        r->Frame(0, false);
        if (bus.Read8(Ram::TitleScreen_CurrentState) == 0x03) menuAt = i;
    }
    r->Frame(0, false);
    std::printf("the menu after %d more frames\n", menuAt);
    Check(menuAt >= 0 && bus.Read8(OAMBuffer_XDisp(0x7C)) == 0x48 && bus.Read8(OAMBuffer_XDisp(0x7C) + 2) == 0x4F,
          "the scene ends in the menu, cursor drawn (OAM $7C: X $48, tile $4F)");

    // GetRand from the title's own seed ($88 in byte 1), against a model.
    uint8_t rng[10] = {0x88};
    for (int i = 0; i < 10; ++i) bus.Write8(Ram::Global_RandomByte01 + i, rng[i]);
    bool rngOk = true;
    for (int step = 0; step < 50; ++step) {
        unsigned carry = ((rng[0] & 2) ^ (rng[1] & 2)) ? 1u : 0u;
        for (uint8_t& b : rng) {
            const unsigned out = b & 1u;
            b = static_cast<uint8_t>((carry << 7) | (b >> 1));
            carry = out;
        }
        r->Frame(0, false);
        for (int i = 0; i < 10; ++i) rngOk = rngOk && rng[i] == bus.Read8(Ram::Global_RandomByte01 + i);
    }
    Check(rngOk, "GetRand matches the LFSR model for 50 VBlanks");

    // A level's status bar: path $C0 arms VTIME $C0, raster effect $00 takes
    // the default arm. A red backdrop and nothing else on screen, so the
    // force-blanked lines show.
    bus.Write8(Ram::Global_CurrentVBlankRoutinePath, 0xC0);
    bus.Write8(Ram::Global_CurrentRasterEffect, 0x00);
    bus.Write8(Ram::Global_PaletteMirror, 0x1F);
    bus.Write8(Ram::Global_PaletteMirror + 1, 0x00);
    bus.Write8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
    bus.Write8(Ram::Global_ScreenDisplayRegisterMirror, 0x0F);
    bus.Write8(Ram::Global_SpecialLayerBGModeAndTileSizeSettingMirror, 0x01);
    bus.Write8(Ram::Global_MainScreenLayersMirror, 0x00);
    const unsigned long long irqs = g.IrqCount();
    r->Frame(0, true);
    r->Frame(0, true);
    int black = 0, first = -1;
    for (int y = 0; y < 224; ++y) {
        if ((r->fb[static_cast<size_t>(y) * 256 + 128] & 0x00FFFFFF) == 0) {
            ++black;
            if (first < 0) first = y;
        }
    }
    std::printf("status bar: %llu IRQs over 2 frames, %d black lines from %d\n", g.IrqCount() - irqs, black, first);
    Check(g.IrqCount() - irqs == 2 && black == 2 && first == 193,
          "the status bar split: one IRQ a frame, force blank on lines 193-194 only");
    bus.Write8(Ram::Global_CurrentVBlankRoutinePath, 0x95);
    bus.Write8(Ram::Global_CurrentRasterEffect, 0x95);
    const unsigned long long irqs2 = g.IrqCount();
    r->Frame(0, true);
    Check(g.IrqCount() - irqs2 == 5 && bus.Read8(0x037C) == 0,
          "the airship: four re-armed parallax splits and the status bar in one frame, $037C back to 0");
    std::printf("%s (%d failures)\n", g_failures ? "CHECK: FAIL" : "CHECK: PASS", g_failures);
    return g_failures ? 1 : 0;
}

// --- --demo3 -------------------------------------------------------------------------

// The shell idles into demo 3; returns the frame SMB3 started on, or -1.
// `pressStartAt` (SMB3 frames, or -1) presses Start during the demo.
int RunDemo3Once(Rig& r, int pressStartAt, int& lengthOut, int& stateSeen) {
    auto& bus = r.bus;
    int started = -1;
    lengthOut = -1;
    stateSeen = 0;
    for (int f = 0; f < 30000; ++f) {
        if (f == 30) bus.Write8(0x701FF0, 0x03); // SRAM_SMAS_TitleScreen_CurrentGameDemo
        uint16_t pad = 0;
        if (started >= 0 && pressStartAt >= 0 && f - started >= pressStartAt && f - started < pressStartAt + kTapFrames) {
            pad = Soup::Input::kStart;
        }
        r.Frame(pad, false);
        const uint8_t game = bus.Read8(0x7FFF00);
        if (started < 0 && game == kGameX2SMB3) {
            started = f;
        } else if (started >= 0 && game == kGameX2SMB3) {
            const uint8_t s = bus.Read8(Ram::TitleScreen_CurrentState);
            if (s > stateSeen && s < 8) stateSeen = s;
        } else if (started >= 0 && game == 0x00) {
            lengthOut = f - started;
            return started;
        }
    }
    return started;
}

int RunDemo3() {
    {
        auto r = std::make_unique<Rig>();
        if (!r->Boot()) return 1;
        int length = 0, state = 0;
        const int started = RunDemo3Once(*r, -1, length, state);
        std::printf("demo 3 started at shell frame %d and ran %d frames (furthest title state %d)\n", started, length,
                    state);
        Check(started >= 0, "the title's idle timeout launches demo 3 (SMB3)");
        Check(length > 0, "SMB3's attract demo returns to the shell by itself");
        Check(state == 3, "... after reaching the menu (state 3), whose idle timeout ends it");
    }
    {
        auto r = std::make_unique<Rig>();
        if (!r->Boot()) return 1;
        int length = 0, state = 0;
        RunDemo3Once(*r, 200, length, state);
        std::printf("with Start at SMB3 frame 200: left after %d frames\n", length);
        Check(length >= 200 && length < 210, "Start during the demo leaves at once");
    }
    std::printf("%s (%d failures)\n", g_failures ? "CHECK: FAIL" : "CHECK: PASS", g_failures);
    return g_failures ? 1 : 0;
}

// --- --oracle-dump -------------------------------------------------------------------

struct Scenario {
    const char* name;
    bool irq;
    std::vector<std::pair<uint32_t, uint8_t>> pokes;
};

using Pokes = std::vector<std::pair<uint32_t, uint8_t>>;

Pokes Join(Pokes a, const Pokes& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

// Each scenario's pokes land on top of the previous scenario's result, so
// the list reads as a walk through states rather than 40 separate setups.
std::vector<Scenario> OracleScenarios() {
    // A stripe list at $1602: a four-byte row, a one-tile run down a column
    // (header bits 7 and 6), then the end marker.
    const Pokes stripes = {
        {0x1602, 0x10}, {0x1603, 0x20}, {0x1604, 0x00}, {0x1605, 0x03}, {0x1606, 0x11}, {0x1607, 0x22},
        {0x1608, 0x33}, {0x1609, 0x44}, {0x160A, 0x10}, {0x160B, 0x40}, {0x160C, 0xC0}, {0x160D, 0x09},
        {0x160E, 0x5A}, {0x160F, 0x21}, {0x1610, 0xFF}, {0x0036, 0x02}, {0x0037, 0x16}, {0x0038, 0x00},
        {0x0028, 0x00},
    };
    return {
        {"title_20", false, Join({{0x0100, 0x20}, {0x0154, 0x00}, {0x1500, 0x01}, {0x1302, 0x34}, {0x13FF, 0x12}}, stripes)},
        {"title_20_waitflag", false, {{0x0100, 0x20}, {0x0154, 0x01}}},
        {"default_c0", false,
         {{0x0100, 0xC0}, {0x0154, 0x00}, {0x0380, 0x20}, {0x0381, 0x40}, {0x0382, 0x77}, {0x03C2, 0x66},
          {0x02BB, 0x01}, {0x0210, 0xF5}, {0x0211, 0x02}, {0x7FA000, 0x99}, {0x036C, 0x21}, {0x036D, 0xE8},
          {0x036E, 0x01}, {0x0372, 0x02}, {0x0238, 0x31}, {0x0239, 0x33}, {0x023A, 0x7E}, {0x0220, 0x00},
          {0x0221, 0xD8}, {0x0236, 0x40}, {0x0237, 0x80}, {0x1EBF, 0x03}, {0x0567, 0x00}, {0x0245, 0x02},
          {0x0243, 0x04}, {0x02B1, 0x17}, {0x02BF, 0x01}, {0x02C1, 0x34}, {0x02C2, 0x09}, {0x02C0, 0x03},
          {0x0350, 0x00}, {0x0A21, 0x03}, {0x0A40, 0x02}, {0x0A9F, 0x01}}},
        {"default_c0_pswitch", false,
         {{0x0100, 0xC0}, {0x0154, 0x01}, {0x1EBF, 0x14}, {0x0567, 0x10}, {0x02BF, 0x0D}, {0x02C2, 0x02},
          {0x0350, 0x12}, {0x0216, 0x33}, {0x0217, 0x01}}},
        {"default_c0_drawbridge", false,
         {{0x0100, 0xC0}, {0x0154, 0x01}, {0x1EBF, 0x00}, {0x0727, 0x02}, {0x02D7, 0x00}, {0x07BC, 0x02},
          {0x0350, 0x12}, {0x02BF, 0x00}, {0x02CC, 0x12}, {0x02CD, 0x01}, {0x02CE, 0x55}, {0x02CF, 0x00}}},
        {"default_c0_bg3fill", false,
         {{0x0100, 0xC0}, {0x0154, 0x01}, {0x02D1, 0x80}, {0x02BF, 0x02}, {0x0210, 0x34}, {0x0211, 0x12}, {0x0216, 0x80}}},
        {"default_c0_queue023e_setting11", false,
         {{0x0100, 0xC0}, {0x0154, 0x01}, {0x023E, 0x00}, {0x023F, 0x30}, {0x0240, 0x00}, {0x0241, 0x90},
          {0x0242, 0x32}, {0x02CA, 0x40}, {0x02CB, 0x00}, {0x1EBF, 0x11}, {0x02D2, 0x01}, {0x02BF, 0x07}}},
        {"path_80", false,
         Join({{0x0100, 0x80}, {0x0154, 0x00}, {0x0380, 0x02}, {0x0381, 0x80}, {0x0383, 0x5E}, {0x7F2000, 0x21},
               {0x7F2001, 0x00}, {0x7F2002, 0xAB}, {0x02BF, 0x08}, {0x0210, 0x88}, {0x0211, 0x03}},
              stripes)},
        {"path_a0", false,
         {{0x0100, 0xA0}, {0x0154, 0x00}, {0x7F2000, 0x4F}, {0x7F2001, 0xFE}, {0x7F2003, 0xCD}, {0x02BF, 0x09},
          {0x0218, 0xF5}, {0x0219, 0x00}}},
        {"path_95", false,
         {{0x0100, 0x95}, {0x0154, 0x00}, {0x02BF, 0x0B}, {0x009C, 0x00}, {0x037A, 0x00}, {0x0351, 0x9A},
          {0x0352, 0xF0}, {0x0353, 0x05}, {0x0354, 0x00}, {0x0216, 0x10}, {0x0217, 0x01}}},
        {"path_00", false,
         {{0x0100, 0x00}, {0x0154, 0x00}, {0x02BF, 0x03}, {0x009C, 0x00}, {0x037A, 0x00}, {0x0351, 0x21},
          {0x1CF2, 0xFE}, {0x0216, 0x05}}},
        {"path_00_layer3_07", false, {{0x0100, 0x00}, {0x02BF, 0x07}, {0x0350, 0x00}, {0x0216, 0x70}, {0x0217, 0x00}}},
        {"path_00_layer3_0e", false, {{0x0100, 0x00}, {0x02BF, 0x0E}, {0x0350, 0x00}, {0x0210, 0x40}, {0x0211, 0x01}}},
        {"path_00_layer3_0a", false, {{0x0100, 0x00}, {0x02BF, 0x0A}, {0x0350, 0x00}}},
        {"path_00_layer3_05", false, {{0x0100, 0x00}, {0x02BF, 0x05}, {0x0350, 0x00}}},
        {"path_00_layer3_06", false, {{0x0100, 0x00}, {0x02BF, 0x06}, {0x0350, 0x00}}},
        {"path_00_layer3_08", false, {{0x0100, 0x00}, {0x02BF, 0x08}, {0x0350, 0x00}}},
        {"path_00_layer3_0b_moving", false, {{0x0100, 0x00}, {0x02BF, 0x0B}, {0x0350, 0x00}, {0x009C, 0x01}}},
        {"path_80_layer3_01_1c", false, {{0x0100, 0x80}, {0x0154, 0x01}, {0x02BF, 0x01}, {0x02C1, 0x1C}, {0x0216, 0x60}, {0x0217, 0x0A}}},
        {"path_80_layer3_01_1c_low", false, {{0x0100, 0x80}, {0x0154, 0x01}, {0x02BF, 0x01}, {0x02C1, 0x1C}, {0x0216, 0x4F}, {0x0217, 0x09}}},
        {"path_80_layer3_01", false, {{0x0100, 0x80}, {0x0154, 0x01}, {0x02BF, 0x01}, {0x02C1, 0x00}}},
        {"sliding_7e3955", false, {{0x0100, 0xC0}, {0x7E3955, 0x01}}},
        {"override_0427", false, {{0x7E3955, 0x00}, {0x0427, 0x86}, {0x0154, 0x00}}},
        // Battle Mode, with the sprite-tile block run first so its last
        // source address ($0236) is what `SEP #$10` leaves in X for the
        // results tilemap's `STX $420B`: low byte $00, so no DMA at all.
        // (A value that fires another channel would DMA from registers
        // Soup cannot read back, so the oracle could not be seeded.)
        {"battle_leftover_x", false,
         {{0x0427, 0x00}, {0x0100, 0x80}, {0x0154, 0x01}, {0x072B, 0x03}, {0x0238, 0x31}, {0x0239, 0x33},
          {0x0236, 0x00}, {0x0237, 0x80}, {0x7F3004, 0x00}, {0x7F3005, 0x00}, {0x7F3008, 0x00}, {0x7F3009, 0x58},
          {0x7F3800, 0x12}, {0x7F300A, 0x00}, {0x7F300B, 0x5C}, {0x7F4000, 0x34}}},
        {"battle_mode2", false,
         {{0x0100, 0x80}, {0x0154, 0x01}, {0x072B, 0x03}, {0x0238, 0x00}, {0x7F3004, 0x00}, {0x7F3005, 0x48},
          {0x7F3006, 0x80}, {0x7F3007, 0x00}, {0x7F5000, 0x56}}},
        {"irq_default", true, {{0x072B, 0x00}, {0x0101, 0x00}, {0x020E, 0x01}, {0x020F, 0x17}, {0x0016, 0x0F}}},
        {"irq_40_first_world8", true, {{0x0101, 0x40}, {0x037C, 0x00}, {0x0727, 0x07}, {0x7E3977, 0x00}, {0x0208, 0x17}, {0x0209, 0x02}}},
        {"irq_40_first", true, {{0x0101, 0x40}, {0x037C, 0x00}, {0x0727, 0x02}}},
        {"irq_40_second", true, {{0x0101, 0x40}, {0x037C, 0x01}}},
        {"irq_60_row1", true, {{0x0101, 0x60}, {0x037C, 0x01}, {0x1001, 0x77}, {0x1004, 0x03}}},
        {"irq_60_last", true, {{0x0101, 0x60}, {0x037C, 0x03}}},
        {"irq_a0_first", true, {{0x0101, 0xA0}, {0x037C, 0x00}}},
        {"irq_a0_second", true, {{0x0101, 0xA0}, {0x037C, 0x01}}},
        {"irq_55_first", true, {{0x0101, 0x55}, {0x037C, 0x00}, {0x0210, 0x35}, {0x0211, 0x03}}},
        {"irq_75_first", true, {{0x0101, 0x75}, {0x037C, 0x00}}},
        {"irq_75_second", true, {{0x0101, 0x75}, {0x037C, 0x01}}},
        {"irq_95_row2", true, {{0x0101, 0x95}, {0x037C, 0x04}, {0x035B, 0x9C}, {0x035C, 0x07}}},
        {"irq_95_last", true, {{0x0101, 0x95}, {0x037C, 0x08}}},
        {"irq_80", true, {{0x0101, 0x80}}},
        {"irq_20", true, {{0x0101, 0x20}}},
    };
}

void WriteFile(const std::string& path, const uint8_t* p, size_t n) {
    std::ofstream o(path, std::ios::binary);
    o.write(reinterpret_cast<const char*>(p), static_cast<std::streamsize>(n));
}

void DumpState(Rig& r, const std::string& dir, const char* prefix) {
    std::vector<uint8_t> wram(0x20000);
    for (uint32_t a = 0; a < 0x20000; ++a) wram[a] = r.bus.Read8(0x7E0000 + a);
    WriteFile(dir + "/" + prefix + "wram.bin", wram.data(), wram.size());
    WriteFile(dir + "/" + prefix + "vram.bin", r.ppu.DebugVRAM(), 0x10000);
    WriteFile(dir + "/" + prefix + "cgram.bin", r.ppu.DebugCGRAM(), 0x200);
    WriteFile(dir + "/" + prefix + "oam.bin", r.ppu.DebugOAM(), 0x220);
}

int RunOracleDump(const std::string& dir, const std::string& romPath) {
    std::ifstream romFile(romPath, std::ios::binary);
    std::vector<uint8_t> rom((std::istreambuf_iterator<char>(romFile)), std::istreambuf_iterator<char>());
    if (rom.size() < 0x200000) {
        std::fprintf(stderr, "cannot read the ROM at %s\n", romPath.c_str());
        return 1;
    }
    auto r = std::make_unique<Rig>();
    if (!r->Boot()) return 1;
    if (r->RunShellIntoSmb3(false) < 0) {
        std::fprintf(stderr, "SMB3 never launched\n");
        return 1;
    }
    for (int i = 0; i < 60; ++i) r->Frame(0, false);
    // The whole cartridge, so both sides DMA and decompress real bytes.
    r->bus.MapROMRegion(0x008000, rom.data(), rom.size());
    Games::SMB3::Game& g = r->cart->Smb3();
    std::string mk = "mkdir \"" + dir + "\" 2>nul";

    // The decompressor, on every compressed source in the game: the eight
    // tilemaps in bank $3C and Battle Mode's Layer 2.
    const uint32_t sources[] = {0x3CEA00, 0x3CED00, 0x3CEF00, 0x3CE100, 0x3CD800,
                                0x3CE600, 0x25FE00, 0x3CC600, 0x3CD000};
    for (char& c : mk) if (c == '/') c = '\\';
    std::system(mk.c_str());
    for (uint32_t src : sources) {
        const uint32_t n = g.DebugDecompress(src);
        std::vector<uint8_t> out(n);
        for (uint32_t i = 0; i < n; ++i) out[i] = r->bus.Read8(Ram::Global_DecompressionBuffer + i);
        char name[64];
        std::snprintf(name, sizeof name, "/decomp_%06X.bin", src);
        WriteFile(dir + name, out.data(), out.size());
    }

    int index = 0;
    std::vector<Games::SMB3::Game::RegisterWrite> trace;
    for (const Scenario& s : OracleScenarios()) {
        for (auto [a, v] : s.pokes) r->bus.Write8(a, v);
        const std::string sub = dir + "/vb_" + s.name;
        std::string mkSub = "mkdir \"" + sub + "\" 2>nul";
        for (char& c : mkSub) if (c == '/') c = '\\';
        std::system(mkSub.c_str());
        // Distinct pads per scenario, so the joypad poll has something to read.
        r->input.DebugSetState(0, static_cast<uint16_t>(0x8000 | (index * 0x0101)));
        r->input.DebugSetState(1, static_cast<uint16_t>(0x0040 | (index << 9)));
        DumpState(*r, sub, "pre_");
        // What the oracle cannot know: the APU ports' echo, the joypad
        // registers, the DMA registers (only $43x5/$43x6 read back in Soup)
        // and SRAM.
        std::vector<uint8_t> io;
        for (uint32_t a = 0x2140; a <= 0x2143; ++a) io.push_back(r->bus.Read8(a));
        for (uint32_t a = 0x4218; a <= 0x421F; ++a) io.push_back(r->bus.Read8(a));
        for (uint32_t a = 0x4300; a <= 0x437F; ++a) io.push_back(r->bus.Read8(a));
        io.insert(io.end(), r->bus.SRAMData(), r->bus.SRAMData() + r->bus.SRAMSize());
        WriteFile(sub + "/io.bin", io.data(), io.size());
        trace.clear();
        g.DebugTraceRegisterWrites(&trace);
        if (s.irq) {
            g.HandleIRQ(r->bus);
        } else {
            g.DebugRunVBlank();
        }
        g.DebugTraceRegisterWrites(nullptr);
        DumpState(*r, sub, "post_");
        std::ofstream t(sub + "/trace.txt");
        for (const auto& w : trace) {
            char line[16];
            std::snprintf(line, sizeof line, "%04X %02X\n", w.address, w.value);
            t << line;
        }
        std::ofstream(sub + "/kind.txt") << (s.irq ? "irq" : "vblank") << "\n";
        ++index;
    }
    std::printf("wrote %zu decompressions and %d VBlank/IRQ states to %s\n", std::size(sources), index, dir.c_str());
    std::printf("now: py -3.13 Tools/Smb3Probe/oracle_check.py %s\n", dir.c_str());
    return 0;
}

// --- --oracle-title -----------------------------------------------------------------

// A routine to compare, and when to sample it: `when` is checked at every
// frame boundary of a real title run; each hit (up to `count`) dumps the
// state, runs the port's translation, dumps again, and puts WRAM back so the
// run carries on as if nothing happened. `pokes` stage a state on top (a
// synthetic one, e.g. state 4, which a real run reaches only through a
// wait). `hooks` are addresses the oracle must treat as an immediate RTS --
// the port's stubs (M1 Unit 2's sprite routines).
struct Sampler {
    const char* name;
    uint32_t address;
    bool rtl;
    int count;
    bool (*when)(Rig&, int frame);
    Pokes pokes;
    std::vector<uint32_t> hooks;
    int taken = 0;
};

uint8_t TitleState(Rig& r) { return r.bus.Read8(Ram::TitleScreen_CurrentState); }
uint8_t Sequencer(Rig& r) { return r.bus.Read8(0x00BC); }

std::vector<Sampler> TitleSamplers() {
    const std::vector<uint32_t> spriteStubs = {}; // none left since M1 Unit 2
    return {
        {"load_graphics", 0x20A4DA, false, 1, [](Rig&, int f) { return f == 3; }, {}, {}},
        {"backdrop_rows", 0x20B2EE, false, 1, [](Rig&, int f) { return f == 3; }, {}, {}},
        {"curtain_tilemap", 0x20B328, false, 1, [](Rig&, int f) { return f == 3; }, {}, {}},
        {"initial_palettes", 0x20B039, false, 1, [](Rig&, int f) { return f == 3; }, {}, {}},
        {"sprite_palettes", 0x29CDE5, true, 1, [](Rig&, int f) { return f == 3; }, {}, {}},
        {"palette_rows", 0x22E65F, true, 1, [](Rig&, int f) { return f == 3; }, {}, {}},
        {"title_palettes", 0x29CF62, true, 1, [](Rig&, int f) { return f == 90; }, {}, {}},
        {"state0_curtain", 0x20B3A5, false, 8,
         [](Rig& r, int f) { return TitleState(r) == 0 && f % 9 == 0; }, {}, spriteStubs},
        {"state1_scene", 0x20B3A5, false, 16,
         [](Rig& r, int f) { return TitleState(r) == 1 && f % 23 == 0; }, {}, spriteStubs},
        {"state2_menu_init", 0x20B3A5, false, 1, [](Rig& r, int) { return TitleState(r) == 2; }, {}, spriteStubs},
        {"state3_menu", 0x20B3A5, false, 24,
         [](Rig& r, int f) {
             return TitleState(r) == 3 &&
                    (r.bus.Read8(Ram::Global_ControllerPress1P1) != 0 || f % 31 == 0);
         },
         {}, spriteStubs},
        {"state4_start_game", 0x20B3A5, false, 3,
         [](Rig& r, int f) { return TitleState(r) == 3 && f % 50 == 7; },
         {{Ram::TitleScreen_CurrentState, 0x04}}, spriteStubs},
        {"sequencer", 0x20B649, false, 30,
         [](Rig& r, int f) { return TitleState(r) == 1 && Sequencer(r) >= 2 && (Sequencer(r) != 7 || f % 6 == 0); },
         {}, {}},
        {"fade", 0x29D09A, true, 16, [](Rig& r, int f) { return Sequencer(r) == 7 && f % 4 == 1; }, {}, {}},
        {"fade_logo", 0x29D1BB, true, 16, [](Rig& r, int f) { return Sequencer(r) == 7 && f % 4 == 3; }, {}, {}},
        {"fixed_colour", 0x20B70E, false, 4, [](Rig& r, int f) { return Sequencer(r) == 7 && f % 8 == 5; }, {}, {}},
        {"flash_3", 0x20B49D, false, 12,
         [](Rig& r, int f) { return r.bus.Read8(Ram::TitleScreen_Enable3PaletteAnimationFlag) != 0 && f % 3 == 0; },
         {}, {}},
        {"mario_script", 0x20B5F3, false, 12,
         [](Rig& r, int) { return TitleState(r) == 1 && r.bus.Read8(Ram::TitleScreen_Mario_ScriptTimer) == 0; }, {}, {}},
        {"luigi_script", 0x20B628, false, 12,
         [](Rig& r, int) { return TitleState(r) == 1 && r.bus.Read8(Ram::TitleScreen_Luigi_ScriptTimer) == 0; }, {}, {}},
        {"copyright", 0x20B25E, false, 2, [](Rig& r, int f) { return TitleState(r) == 3 && f % 40 == 0; }, {}, {}},
        {"scene_sprites_curtain", 0x20BB4D, false, 6,
         [](Rig& r, int f) { return TitleState(r) == 0 && r.bus.Read8(0x9E) != 0 && f % 5 == 0; }, {}, {}},
        {"scene_sprites", 0x20BB4D, false, 60, [](Rig& r, int f) { return TitleState(r) == 1 && f % 11 == 0; }, {}, {}},
        {"menu_sprites", 0x20C520, false, 20, [](Rig& r, int f) { return TitleState(r) == 3 && f % 13 == 0; }, {}, {}},
    };
}

int RunOracleTitle(const std::string& dir, const std::string& romPath) {
    std::ifstream romFile(romPath, std::ios::binary);
    std::vector<uint8_t> rom((std::istreambuf_iterator<char>(romFile)), std::istreambuf_iterator<char>());
    if (rom.size() < 0x200000) {
        std::fprintf(stderr, "cannot read the ROM at %s\n", romPath.c_str());
        return 1;
    }
    auto r = std::make_unique<Rig>();
    if (!r->Boot()) return 1;
    if (r->RunShellIntoSmb3(false) < 0) {
        std::fprintf(stderr, "SMB3 never launched\n");
        return 1;
    }
    r->bus.MapROMRegion(0x008000, rom.data(), rom.size());
    Games::SMB3::Game& g = r->cart->Smb3();
    std::string mk = "mkdir \"" + dir + "\" 2>nul";
    for (char& c : mk) if (c == '/') c = '\\';
    std::system(mk.c_str());

    std::vector<Sampler> samplers = TitleSamplers();
    std::vector<Games::SMB3::Game::RegisterWrite> trace;
    int menuFrame = -1;
    int written = 0;
    for (int f = 0; f < 2600; ++f) {
        // Once on the menu, move the cursor about: Down, Down, Up, Select,
        // Select, Up held, Down held -- never Start, whose confirm waits.
        uint16_t pad = 0;
        if (menuFrame < 0 && TitleState(*r) == 3) menuFrame = f;
        if (menuFrame >= 0) {
            static const struct { int at; uint16_t b; int len; } kMenu[] = {
                {20, Soup::Input::kDown, 2}, {40, Soup::Input::kDown, 2}, {60, Soup::Input::kUp, 2},
                {80, Soup::Input::kSelect, 2}, {100, Soup::Input::kSelect, 2}, {120, Soup::Input::kUp, 30},
                {170, Soup::Input::kDown, 30}, {230, Soup::Input::kSelect, 2},
            };
            for (const auto& m : kMenu) {
                if (f - menuFrame >= m.at && f - menuFrame < m.at + m.len) pad |= m.b;
            }
        }
        for (Sampler& s : samplers) {
            if (s.taken >= s.count || !s.when(*r, f)) continue;
            ++s.taken;
            std::vector<uint8_t> wram(0x20000);
            for (uint32_t a = 0; a < 0x20000; ++a) wram[a] = r->bus.Read8(0x7E0000 + a);
            for (auto [a, v] : s.pokes) r->bus.Write8(a, v);
            char sub[512];
            std::snprintf(sub, sizeof sub, "%s/rt_%s_%02d", dir.c_str(), s.name, s.taken);
            std::string mkSub = std::string("mkdir \"") + sub + "\" 2>nul";
            for (char& c : mkSub) if (c == '/') c = '\\';
            std::system(mkSub.c_str());
            DumpState(*r, sub, "pre_");
            std::vector<uint8_t> io;
            for (uint32_t a = 0x2140; a <= 0x2143; ++a) io.push_back(r->bus.Read8(a));
            for (uint32_t a = 0x4218; a <= 0x421F; ++a) io.push_back(r->bus.Read8(a));
            for (uint32_t a = 0x4300; a <= 0x437F; ++a) io.push_back(r->bus.Read8(a));
            io.insert(io.end(), r->bus.SRAMData(), r->bus.SRAMData() + r->bus.SRAMSize());
            WriteFile(std::string(sub) + "/io.bin", io.data(), io.size());
            trace.clear();
            g.DebugTraceRegisterWrites(&trace);
            if (!g.DebugCallRoutine(s.address)) {
                std::fprintf(stderr, "the port has no DebugCallRoutine entry for $%06X\n", s.address);
                return 1;
            }
            g.DebugTraceRegisterWrites(nullptr);
            DumpState(*r, sub, "post_");
            std::ofstream t(std::string(sub) + "/trace.txt");
            for (const auto& w : trace) {
                char line[16];
                std::snprintf(line, sizeof line, "%04X %02X\n", w.address, w.value);
                t << line;
            }
            std::ofstream k(std::string(sub) + "/kind.txt");
            char kind[256];
            std::snprintf(kind, sizeof kind, "routine %06X %s", s.address, s.rtl ? "rtl" : "rts");
            k << kind;
            for (uint32_t h : s.hooks) {
                char hk[16];
                std::snprintf(hk, sizeof hk, " %06X", h);
                k << hk;
            }
            k << "\n";
            // Put WRAM back, so the sample leaves the run as it found it.
            for (uint32_t a = 0; a < 0x20000; ++a) r->bus.Write8(0x7E0000 + a, wram[a]);
            ++written;
        }
        r->Frame(pad, false);
    }
    for (const Sampler& s : samplers) {
        if (s.taken == 0) std::printf("sampler %s never fired\n", s.name);
    }
    std::printf("wrote %d routine states to %s\n", written, dir.c_str());
    std::printf("now: py -3.13 Tools/Smb3Probe/oracle_check.py %s\n", dir.c_str());
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    bool viaShell = false, skipTitle = false, render = false, verbose = false;
    int frames = 300;
    std::vector<int> shots;
    std::string shotDir = ".";
    std::vector<std::pair<uint32_t, uint32_t>> ramDumps;
    struct Poke {
        uint32_t address;
        uint8_t value;
        int frame;
    };
    std::vector<Poke> pokes;
    std::vector<Tap> presses;
    std::string oracleDir, romPath = "rom/Super Mario All-Stars (USA).sfc";
    enum class Mode { Run, Check, Demo3, Oracle, OracleTitle } mode = Mode::Run;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--shell") viaShell = true;
        else if (a == "--skip-title") skipTitle = true;
        else if (a == "--render") render = true;
        else if (a == "-v") verbose = true;
        else if (a == "--frames" && more) frames = std::atoi(argv[++i]);
        else if (a == "--shot" && more) { shots.push_back(std::atoi(argv[++i])); render = true; }
        else if (a == "--shot-dir" && more) shotDir = argv[++i];
        else if (a == "--ram" && more) {
            const std::string v = argv[++i];
            const size_t colon = v.find(':');
            ramDumps.emplace_back(std::strtoul(v.substr(0, colon).c_str(), nullptr, 16),
                                  colon == std::string::npos ? 16u : std::strtoul(v.substr(colon + 1).c_str(), nullptr, 16));
        } else if (a == "--poke" && more) {
            const std::string v = argv[++i];
            const size_t colon = v.find(':'), at = v.find('@');
            if (colon == std::string::npos || at == std::string::npos) { std::fprintf(stderr, "--poke A:V@F\n"); return 2; }
            pokes.push_back({static_cast<uint32_t>(std::strtoul(v.substr(0, colon).c_str(), nullptr, 16)),
                             static_cast<uint8_t>(std::strtoul(v.substr(colon + 1, at - colon - 1).c_str(), nullptr, 16)),
                             std::atoi(v.substr(at + 1).c_str())});
        } else if (a == "--press" && more) {
            const std::string v = argv[++i];
            const size_t colon = v.find(':');
            if (colon == std::string::npos) { std::fprintf(stderr, "--press F:BTN\n"); return 2; }
            presses.push_back({std::atoi(v.substr(0, colon).c_str()), ParseButtons(v.substr(colon + 1))});
        } else if (a == "--check") mode = Mode::Check;
        else if (a == "--demo3") mode = Mode::Demo3;
        else if (a == "--oracle-dump" && more) { mode = Mode::Oracle; oracleDir = argv[++i]; }
        else if (a == "--oracle-title" && more) { mode = Mode::OracleTitle; oracleDir = argv[++i]; }
        else if (a == "--rom" && more) romPath = argv[++i];
        else {
            std::fprintf(stderr, "unknown argument %s (see the comment at the top of Tools/Smb3Probe/main.cpp)\n", a.c_str());
            return 2;
        }
    }
    if (mode == Mode::Check) return RunCheck();
    if (mode == Mode::Demo3) return RunDemo3();
    if (mode == Mode::Oracle) return RunOracleDump(oracleDir, romPath);
    if (mode == Mode::OracleTitle) return RunOracleTitle(oracleDir, romPath);

    auto r = std::make_unique<Rig>();
    if (!r->Boot()) return 1;
    if (viaShell) {
        const int f = r->RunShellIntoSmb3(render);
        std::printf("the shell launched SMB3 at frame %d\n", f);
        if (f < 0) return 1;
    } else {
        r->cart->DebugLaunchSMB3(0, 0, skipTitle);
    }
    for (int f = 0; f < frames; ++f) {
        for (const Poke& p : pokes) {
            if (p.frame == f) r->bus.Write8(p.address, p.value);
        }
        uint16_t pad = 0;
        for (const Tap& t : presses) {
            if (f >= t.frame && f < t.frame + kTapFrames) pad |= t.buttons;
        }
        r->Frame(pad, render);
        for (int s : shots) {
            if (s == f) {
                const std::string path = shotDir + "/smb3_" + std::to_string(f) + ".ppm";
                r->WritePpm(path);
                std::printf("shot: %s\n", path.c_str());
            }
        }
        if (verbose) {
            std::printf("%5d  $7FFF00 %02X  path $%02X  raster $%02X  frame $%02X\n", f, r->bus.Read8(0x7FFF00),
                        r->bus.Read8(Ram::Global_CurrentVBlankRoutinePath), r->bus.Read8(Ram::Global_CurrentRasterEffect),
                        r->bus.Read8(Ram::Global_FrameCounter));
        }
    }
    PrintFacts(*r);
    for (auto [address, length] : ramDumps) {
        for (uint32_t i = 0; i < length; i += 16) {
            std::printf("%06X:", address + i);
            for (uint32_t k = i; k < i + 16 && k < length; ++k) std::printf(" %02X", r->bus.Read8(address + k));
            std::printf("\n");
        }
    }
    return 0;
}
