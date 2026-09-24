// Smb2uProbe: the headless check for the SMB2U port (docs/SMB2U_PORT_PLAN.md).
//
// Separate from Tools/Smb1PlayerProbe on purpose: that one is SMB1/SMBLL's
// shared instrument and another session's working file.
//
//   Smb2uProbe [--shell] [--frames N] [--render] [--dump-mode2]
//
// --shell        boot the cartridge and drive the SMAS shell's own menus
//                into SMB2 (title -> game select -> SMB2 -> file) so the
//                real GameMode07/08 handoff runs; without it the probe uses
//                Cartridge::DebugLaunchSMB2U.
// --frames N     frames to run after SMB2U starts (default 300).
// --render       also run the PPU each frame (needed for the raster IRQ).
// --shot N       save the frame rendered N frames after SMB2U starts as
//                <shot-dir>/smb2u_N.ppm (repeatable; implies --render).
// --shot-dir D   where --shot writes (default: the current directory).
// --dump-mode2   print the Mode 2 offset table as WRAM holds it and as it
//                landed in VRAM $4800 (for Tools/Smb2uIndex/mode2_model.py).
// --mode2-sweep  run the port's table builder for every screen (0/2/4) and
//                frame 0-32 and print each result (mode2_model.py --sweep).
//
// Prints the P0 gate's facts: $7FFF00, whether init and the VBlank path
// run, the fiber's yields and stack high-water mark, NMI state, the stubs
// reached, and whether VRAM $4800 matches the table the game built.

#include <cstdio>
#include <cstdlib>
#include <cstring>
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
#include "Games/SMAS/SaveData.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace {

// The shell's menus, as button taps: {frame, buttons}. Each tap is held
// for kTapFrames. Found by watching GameMode and $7FFF00 with --shell -v.
struct Tap {
    int frame;
    uint16_t buttons;
};

constexpr int kTapFrames = 4;

} // namespace

int main(int argc, char** argv) {
    bool viaShell = false;
    bool render = false;
    bool dumpMode2 = false;
    bool mode2Sweep = false;
    std::vector<int> shots;
    std::string shotDir = ".";
    bool verbose = false;
    bool demo = false;
    std::vector<Tap> presses;
    int frames = 300;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--shell") viaShell = true;
        else if (a == "--render") render = true;
        else if (a == "--dump-mode2") dumpMode2 = true;
        else if (a == "--mode2-sweep") mode2Sweep = true;
        else if (a == "--shot" && i + 1 < argc) { shots.push_back(std::atoi(argv[++i])); render = true; }
        else if (a == "--shot-dir" && i + 1 < argc) shotDir = argv[++i];
        else if (a == "-v") verbose = true;
        else if (a == "--demo") demo = true;
        else if (a == "--press" && i + 1 < argc) {
            // F:B -- tap button B (S=Start, X, Y, A, B, L/R=d-pad, E=Select) for 4 frames at
            // SMB2U frame F.
            std::string v = argv[++i];
            size_t colon = v.find(':');
            if (colon == std::string::npos) { std::fprintf(stderr, "--press F:BUTTON\n"); return 2; }
            uint16_t b = 0;
            char c = v[colon + 1];
            if (c == 'S') b = Soup::Input::kStart;
            else if (c == 'X') b = Soup::Input::kX;
            else if (c == 'Y') b = Soup::Input::kY;
            else if (c == 'A') b = Soup::Input::kA;
            else if (c == 'B') b = Soup::Input::kB;
            else if (c == 'L') b = Soup::Input::kLeft;
            else if (c == 'R') b = Soup::Input::kRight;
            else if (c == 'E') b = Soup::Input::kSelect; // sElect
            presses.push_back(Tap{std::atoi(v.substr(0, colon).c_str()), b});
        }
        else if (a == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
        else {
            std::fprintf(stderr, "unknown argument %s\n", argv[i]);
            return 2;
        }
    }

    Soup::Bus bus;
    Soup::PPU ppu;
    Soup::APU apu;
    Soup::Input input;
    Soup::IRQ irq;
    ppu.AttachToBus(bus);
    apu.AttachToBus(bus);
    irq.AttachToBus(bus);
    input.AttachToBus(bus);
    Soup::HDMA hdma;
    hdma.AttachToBus(bus);
    Soup::DMA dma(hdma);
    dma.AttachToBus(bus);

    Assets::AssetStore assets("Assets");
    std::string err;
    if (!assets.LoadAll(err)) {
        std::fprintf(stderr, "asset load failed: %s (run ExtractAssets)\n", err.c_str());
        return 1;
    }
    assets.MapOntoBus(bus);
    Games::SMAS::SaveData("Save").LoadInto(bus);

    // The real sound engine, so GameMode07's music-bank upload runs through
    // the byte-acknowledged handshake exactly as in the app.
    Games::SMAS::Cartridge::ShellAssets shellAssets;
    if (const std::vector<uint8_t>* engine = assets.Find("SMAS_SPCEngine")) {
        auto spc = std::make_unique<Soup::Audio::SpcSongProvider>();
        if (spc->LoadEngine(engine->data(), engine->size(), 0x0500)) {
            apu.SetSongProvider(std::move(spc));
            shellAssets.audio.randomChatterSamples = *assets.Find("SMAS_RandomChatterSamples");
            shellAssets.audio.mainSamples = *assets.Find("SMAS_MainSamples");
            shellAssets.audio.smb1MusicBank = *assets.Find("SMB1_MusicBank");
            shellAssets.audio.smb2uMusicBank = *assets.Find("SMB2U_MusicBank");
            shellAssets.hasAudio = true;
        }
    }

    Games::SMAS::Cartridge cart(bus, ppu, apu, input, irq, shellAssets);
    cart.PowerOn();
    std::vector<uint32_t> fb(256 * 224);

    auto step = [&] {
        cart.RunFrame();
        if (render) {
            ppu.RenderFrame(fb.data(), bus, hdma, irq);
        }
    };

    int shellFrames = 0;
    if (demo) {
        // The SMAS title idles into an attract demo by itself; point its
        // demo counter (SRAM_SMAS_TitleScreen_CurrentGameDemo, $701FF0) at
        // demo 2 -- SMB2 -- and wait. For SMB2 the demo *is* SMB2U's own
        // title and story; its timeout must hand control back to the shell.
        bus.Write8(0x701FF0, 0x02);
        const int limit = 6000;
        int launched = -1;
        for (shellFrames = 0; shellFrames < limit; ++shellFrames) {
            input.DebugSetState(0, 0);
            step();
            const uint8_t game = bus.Read8(0x7FFF00);
            if (launched < 0 && game == 6) {
                launched = shellFrames;
                std::printf("demo: the shell launched SMB2U at frame %d (RunningDemoFlag %02X)\n",
                            shellFrames, bus.Read8(0x701FF2));
            } else if (launched < 0 && game != 0) {
                std::printf("FAIL: the demo launched $7FFF00=%02X, not SMB2U\n", game);
                return 1;
            } else if (launched >= 0 && game == 0) {
                std::printf("demo: SMB2U handed back to the shell after %d frames (shell GameMode %02X)\n",
                            shellFrames - launched, cart.Shell().GameMode());
                return 0;
            }
        }
        std::printf("FAIL: %s after %d frames\n",
                    launched < 0 ? "no demo launched" : "SMB2U never handed the demo back", limit);
        return 1;
    }
    if (viaShell) {
        // Title -> Start; game select: Right to the third box (SMB2), Start
        // opens its file window, Start again picks the file and launches.
        const Tap taps[] = {
            {400, Soup::Input::kStart},
            {700, Soup::Input::kRight},
            {800, Soup::Input::kRight}, // the cursor ignores a second press while it moves
            {900, Soup::Input::kStart},
            {1050, Soup::Input::kStart},
        };
        const int limit = 2400;
        uint8_t lastMode = 0xFF, lastGame = 0xFF;
        for (shellFrames = 0; shellFrames < limit; ++shellFrames) {
            uint16_t pad = 0;
            for (const Tap& t : taps) {
                if (shellFrames >= t.frame && shellFrames < t.frame + kTapFrames) {
                    pad = t.buttons;
                }
            }
            input.DebugSetState(0, pad);
            step();
            const uint8_t game = bus.Read8(0x7FFF00);
            const uint8_t mode = game == 0 ? cart.Shell().GameMode() : 0xFE;
            if (verbose && (mode != lastMode || game != lastGame)) {
                std::printf("  shell frame %4d: GameMode %02X  $7FFF00 %02X\n", shellFrames, mode, game);
            }
            lastMode = mode;
            lastGame = game;
            if (game == 6) {
                break;
            }
            if (game != 0) {
                std::printf("FAIL: the shell launched game $7FFF00=%02X, not SMB2U (6)\n", game);
                return 1;
            }
        }
        if (bus.Read8(0x7FFF00) != 6) {
            std::printf("FAIL: the shell never launched SMB2U in %d frames\n", limit);
            return 1;
        }
        input.DebugSetState(0, 0);
    } else {
        cart.DebugLaunchSMB2U(0, 0, false);
    }

    const Games::SMB2U::Game& g = cart.Smb2u();
    auto writePpm = [&](int f) {
        // The PPU's framebuffer is RGBA8888 as packed by PPU::DecodeColor
        // (R in the low byte).
        std::string path = shotDir + "/smb2u_" + std::to_string(f) + ".ppm";
        FILE* out = std::fopen(path.c_str(), "wb");
        if (!out) { std::fprintf(stderr, "cannot write %s\n", path.c_str()); return; }
        std::fprintf(out, "P6\n256 224\n255\n");
        for (uint32_t px : fb) {
            const unsigned char rgb[3] = {static_cast<unsigned char>(px & 0xFF),
                                          static_cast<unsigned char>((px >> 8) & 0xFF),
                                          static_cast<unsigned char>((px >> 16) & 0xFF)};
            std::fwrite(rgb, 1, 3, out);
        }
        std::fclose(out);
        std::printf("shot: %s\n", path.c_str());
    };
    for (int f = 0; f < frames; ++f) {
        uint16_t pad = 0;
        for (const Tap& t : presses) {
            if (f >= t.frame && f < t.frame + kTapFrames) pad = t.buttons;
        }
        input.DebugSetState(0, pad);
        step();
        for (int s : shots) {
            if (s == f) writePpm(f);
        }
        if (bus.Read8(0x7FFF00) != 6) {
            // Expected when a --press asked for it (X/Y leave for the shell);
            // otherwise a failure.
            std::printf("%s: left SMB2U after %d frames ($7FFF00=%02X, shell GameMode %02X)\n",
                        presses.empty() ? "FAIL" : "exit", f, bus.Read8(0x7FFF00), cart.Shell().GameMode());
            return presses.empty() ? 1 : 0;
        }
    }
    std::printf("character:         GFX set %02X, lives %02X, world %02X level %02X\n",
                bus.Read8(Games::SMB2U::Ram::Player_CharacterGFXSet),
                bus.Read8(Games::SMB2U::Ram::Player_CurrentLifeCount),
                bus.Read8(Games::SMB2U::Ram::Level_CurrentWorld),
                bus.Read8(Games::SMB2U::Ram::Level_CurrentLevel));
    std::printf("story:             index %02X, done %02X, state timer %02X\n",
                bus.Read8(Games::SMB2U::Ram::TitleScreen_StoryTextDisplayIndex),
                bus.Read8(Games::SMB2U::Ram::TitleScreen_DoneDisplayingTextFlag),
                bus.Read8(Games::SMB2U::Ram::TitleScreen_CurrentStateTimer));

    namespace Ram = Games::SMB2U::Ram;
    const uint32_t table = Ram::TitleScreen_Mode2LayerScrollingDataTable;
    const uint8_t* vram = ppu.DebugVRAM();
    const uint32_t vramByte = 0x4800u * 2; // word address $4800
    int mismatches = 0;
    for (int i = 0; i < 0x80; ++i) {
        if (vram[vramByte + i] != bus.Read8(table + i)) {
            ++mismatches;
        }
    }

    std::printf("launch:            %s (%d shell frames)\n", viaShell ? "through the shell's menus" : "DebugLaunchSMB2U", shellFrames);
    std::printf("$7FFF00:           %02X\n", bus.Read8(0x7FFF00));
    std::printf("frames run:        %llu, VBlanks run: %llu, NMI enabled: %s\n",
                g.FrameCount(), g.VBlankCount(), g.NmiEnabled() ? "yes" : "no");
    std::printf("fiber:             %llu yields, stack high-water %zu bytes\n",
                g.FiberYields(), g.FiberStackHighWater());
    std::printf("BG mode mirror:    %02X, VRAM-DMA addr %04X size %04X, frame index %02X\n",
                bus.Read8(Ram::Global_BGModeAndTileSizeSetting),
                bus.Read8(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo) |
                    (bus.Read8(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo + 1) << 8),
                bus.Read8(Ram::TitleScreen_Mode2ScreenScrollDataSizeLo) |
                    (bus.Read8(Ram::TitleScreen_Mode2ScreenScrollDataSizeLo + 1) << 8),
                bus.Read8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo));
    std::printf("VRAM $4800 vs WRAM table: %s (%d of 128 bytes differ)\n",
                mismatches ? "DIFFERENT" : "identical", mismatches);
    std::printf("stubs reached:\n");
    for (const std::string& s : g.StubsHit()) {
        std::printf("  %s\n", s.c_str());
    }
    if (mode2Sweep) {
        // Every screen x frame the routine can be given, through the port's
        // own routine; mode2_model.py --sweep diffs each line.
        for (int screen = 0; screen <= 4; screen += 2) {
            for (int frame = 0; frame <= 32; ++frame) {
                cart.Smb2u().DebugRunMode2Update(static_cast<uint8_t>(screen), static_cast<uint16_t>(frame));
                std::printf("mode2 screen %d frame %d:", screen, frame);
                for (int i = -2; i < 0x80; ++i) std::printf(" %02X", bus.Read8(table + i));
                std::printf("\n");
            }
        }
    }
    if (dumpMode2) {
        std::printf("mode2 wram %06X (from table-2):", table - 2);
        for (int i = -2; i < 0x80; ++i) std::printf(" %02X", bus.Read8(table + i));
        std::printf("\nmode2 vram:");
        for (int i = 0; i < 0x80; ++i) std::printf(" %02X", vram[vramByte + i]);
        std::printf("\n");
    }
    return 0;
}
