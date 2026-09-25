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
// --snapshot F   when the game reaches CODE_118921's stub (the level loader's
//                start), write WRAM then SRAM to F for oracle_level.py.
// --decode-check P  at the loader's start, write WRAM+SRAM to P_before.bin,
//                run the port's level decoder (Game::DebugDecodeLevel), write
//                P_after.bin (oracle_level.py P_before.bin --compare P_after.bin).
// --decode-sweep D  the same for every level and sublevel: from the loader's
//                start state (written as D/base.bin), set the level, world and
//                sublevel and write D/LLL_S_after.bin for each
//                (Tools/Smb2uIndex/decode_sweep.py compares them all).
// --load-sweep D  the same with the level loader's graphics half too
//                (Game::DebugLoadLevel; M2 Unit 2): the dumps carry VRAM and
//                CGRAM after WRAM and SRAM, and each case starts from the
//                base's VRAM/CGRAM (Tools/Smb2uIndex/decode_sweep.py --load).
// --layer2-sweep D  M2 Unit 3a: CODE_12FD9A (the Layer 2 background
//                decoder, every sublevel of the level) once per level, from
//                the same base (decode_sweep.py --layer2).
// --stream-sweep D  M2 Unit 3b: the Layer 2 decode, the loader's graphics
//                half and (horizontal levels) its column-streaming loop,
//                every level and sublevel (decode_sweep.py --stream).
// --entry-sweep D  M2 Unit 4: CODE_118921 and the loader CODE_1181A8 up to
//                the main loop, every level and sublevel, VBlank waits
//                released at once (decode_sweep.py --entry). --decode-poke
//                applies; --decode-poke-late does not. Also dumps
//                NNN_S_vafter.bin: three VBlanks later (vblank_check.py).
// --save-dir DIR  load SRAM from DIR instead of the app's Save/.
// --exit-check N:ACTION:COINS[:PAD]  with --frame-check D: after level frame N,
//                ExitLevelAction and the coin count set, then the port's
//                CODE_118B8D up to the jump back into the level start, with
//                instant VBlanks and pad script PAD (oracle_level.exit_pad;
//                0, A on every 24th wait, by default); D/exit_before.bin and
//                exit_after.bin (Tools/Smb2uIndex/exit_check.py D).
// --ending-check N:W1,W2,...  with --frame-check D: after level frame N, 7-2
//                cleared (ExitLevelAction 3), then the port's CODE_118B8D --
//                the ending -- with instant VBlanks and pad script 0; the
//                state at VBlank waits W1, W2, ... as D/ending_wNNNN.bin (the
//                last one stops it), D/ending_before.bin first
//                (Tools/Smb2uIndex/ending_check.py D W1,W2,...).
// --ending-pad S  the pad script --ending-check runs (default 0; 6 and 7
//                reach the ending's pause menu).
// --exit-into    with --ending-check: keep the level (no 7-2 poke) and run on
//                past the level exit into the next level's load and play, so
//                the waits cover a whole level change (ending_check.py
//                compares them the same way).
// --pause-check N:PAD  with --frame-check D: after level frame N, the
//                port's pause menu (CODE_11848F) up to its jump back into a
//                main loop, instant VBlanks and pad script PAD
//                (oracle_level.exit_pad, 3-5); D/pause_before.bin and
//                pause_after.bin (Tools/Smb2uIndex/exit_check.py D PAD --pause).
// --subspace-check N[:FLAG[:LEVEL]]  with --frame-check D: after level
//                frame N, the flag set (2, subspace, by default; 1 is a vase,
//                with Player_VaseWarpType 1 and the level set to LEVEL, whose
//                vase gets built), then the port's CODE_1185F8 load and
//                CODE_1186E8 return with instant VBlanks; D/sub_before.bin,
//                sub_after.bin, leave_before.bin, leave_after.bin
//                (Tools/Smb2uIndex/subspace_check.py D).
// --level-poke N:ADDR:VAL  write WRAM (hex) just before level frame N (with
//                --frame-check, before its "before" dump), to stage sprite
//                contacts or a level exit.
// --frame-check D  M3: dump the state just before and after every level
//                frame routine (CODE_14DF1F/CODE_14DFCB) as
//                D/frame_NNNNN_before.bin / _after.bin, with no sound engine
//                (Tools/Smb2uIndex/frame_check.py).
// --sweep-case L:S  with any sweep: just level L, sublevel S (decimal).
// --decode-poke A:V  with --decode-sweep, also write byte V to WRAM address A
//                (hex) before each case -- the state the sweep's base leaves
//                at its title-screen values (vase flag, $0768, $0771, ...).
//                Pass the same pokes to decode_sweep.py.
// --decode-poke-late A:V  the same, but written after the terrain pass,
//                just before CODE_12FAD5 (e.g. the vase flag, which is never
//                set when CODE_12F4F1 runs). decode_sweep.py --poke-late.
// --mode2-sweep  run the port's table builder for every screen (0/2/4) and
//                frame 0-32 and print each result (mode2_model.py --sweep).
//
// Prints the P0 gate's facts: $7FFF00, whether init and the VBlank path
// run, the fiber's yields and stack high-water mark, NMI state, the stubs
// reached, and whether VRAM $4800 matches the table the game built.

#include <algorithm>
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
#include "Core/SilentSongProvider.h"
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

// --hold F-G:BUTTONS: buttons held from SMB2U frame F up to (not incl.) G.
struct Hold {
    int from, to;
    uint16_t buttons;
};

// Button letters: S=Start, E=Select, X, Y, A, B, L/R/U/D = the d-pad.
uint16_t ParseButtons(const std::string& letters) {
    uint16_t b = 0;
    for (char c : letters) {
        if (c == 'S') b |= Soup::Input::kStart;
        else if (c == 'E') b |= Soup::Input::kSelect;
        else if (c == 'X') b |= Soup::Input::kX;
        else if (c == 'Y') b |= Soup::Input::kY;
        else if (c == 'A') b |= Soup::Input::kA;
        else if (c == 'B') b |= Soup::Input::kB;
        else if (c == 'L') b |= Soup::Input::kLeft;
        else if (c == 'R') b |= Soup::Input::kRight;
        else if (c == 'U') b |= Soup::Input::kUp;
        else if (c == 'D') b |= Soup::Input::kDown;
    }
    return b;
}

// The pad scripts of oracle_level.exit_pad, by VBlank wait n: 0 is A on
// every 24th wait; 1 is Down at wait 40 and Start at 60 (game over: save and
// continue); 2 is Start at 60 (continue); 3 is Start at 30 (the pause menu:
// continue); 4 is Down at 20 and Start at 30 (save and continue); 5 is L+R
// held with Select at 30 (the pause menu's suicide code).
uint16_t ExitPad(unsigned n, int script) {
    switch (script) {
    case 1: return n == 40 ? 0x0400 : n == 60 ? 0x1000 : 0x0000;
    case 2: return n == 60 ? 0x1000 : 0x0000;
    case 3: return n == 30 ? 0x1000 : 0x0000;
    case 4: return n == 20 ? 0x0400 : n == 30 ? 0x1000 : 0x0000;
    case 5: return n == 30 ? 0x2030 : 0x0030;
    // The ending's pause menu, after THE END (part 3 PUSH START at ~10500):
    // 6 opens it, Down, Start (save and quit); 7 opens it, Start (row 0,
    // reset). Before that, script 0's A.
    case 6: return n == 10600 ? 0x1000 : n == 10620 ? 0x0400 : n == 10640 ? 0x1000 : (n % 24) == 1 ? 0x0080 : 0x0000;
    case 7: return n == 10600 ? 0x1000 : n == 10620 ? 0x2000 : n == 10625 ? 0x2000 : n == 10640 ? 0x1000
                 : (n % 24) == 1 ? 0x0080 : 0x0000;
    default: return (n % 24) == 1 ? 0x0080 : 0x0000;
    }
}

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
    std::vector<Hold> holds;
    std::string snapshotPath;
    std::string decodeCheckPrefix;
    std::string decodeSweepDir;
    bool loadSweep = false;
    bool layer2Sweep = false;
    bool streamSweep = false;
    bool entrySweep = false;
    std::string frameCheckDir;
    int frameCheckCount = 0;
    struct LevelPoke {
        int frame;
        uint32_t addr;
        uint8_t value;
    };
    std::vector<LevelPoke> levelPokes;
    int subspaceAt = -1, subspaceFlag = 2, subspaceLevel = -1;
    int exitAt = -1, exitAction = 3, exitCoins = 0, exitPad = 0;
    int pauseAt = -1, pausePad = 3;
    int endingAt = -1;
    std::vector<unsigned> endingWaits;
    int endingPad = 0;
    bool exitInto = false;
    std::string saveDir = "Save";
    int sweepOnlyLevel = -1, sweepOnlySublevel = -1;
    std::vector<std::pair<uint32_t, uint8_t>> decodePokes;
    std::vector<std::pair<uint32_t, uint8_t>> decodeLatePokes;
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
        else if (a == "--hold" && i + 1 < argc) {
            // F-G:BUTTONS -- hold the buttons (letters as --press, plus U/D,
            // several at once) from SMB2U frame F up to G.
            std::string v = argv[++i];
            size_t dash = v.find('-'), colon = v.find(':');
            if (dash == std::string::npos || colon == std::string::npos) { std::fprintf(stderr, "--hold F-G:BUTTONS\n"); return 2; }
            holds.push_back(Hold{std::atoi(v.substr(0, dash).c_str()), std::atoi(v.substr(dash + 1, colon - dash - 1).c_str()),
                                 ParseButtons(v.substr(colon + 1))});
        }
        else if (a == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (a == "--snapshot" && i + 1 < argc) snapshotPath = argv[++i];
        else if (a == "--decode-check" && i + 1 < argc) decodeCheckPrefix = argv[++i];
        else if (a == "--decode-sweep" && i + 1 < argc) decodeSweepDir = argv[++i];
        else if (a == "--load-sweep" && i + 1 < argc) { decodeSweepDir = argv[++i]; loadSweep = true; }
        else if (a == "--layer2-sweep" && i + 1 < argc) { decodeSweepDir = argv[++i]; layer2Sweep = true; }
        else if (a == "--stream-sweep" && i + 1 < argc) { decodeSweepDir = argv[++i]; streamSweep = true; }
        else if (a == "--entry-sweep" && i + 1 < argc) { decodeSweepDir = argv[++i]; entrySweep = true; }
        else if (a == "--frame-check" && i + 1 < argc) frameCheckDir = argv[++i];
        else if (a == "--subspace-check" && i + 1 < argc) {
            // N[:FLAG[:LEVEL]] (decimal)
            std::sscanf(argv[++i], "%d:%d:%d", &subspaceAt, &subspaceFlag, &subspaceLevel);
        }
        else if (a == "--ending-check" && i + 1 < argc) {
            // N:W1,W2,... (decimal): the ending's state at those VBlank waits
            const std::string v = argv[++i];
            const size_t colon = v.find(':');
            endingAt = std::atoi(v.substr(0, colon).c_str());
            for (size_t p = colon + 1; p < v.size();) {
                const size_t comma = v.find(',', p);
                endingWaits.push_back(static_cast<unsigned>(std::atoi(v.substr(p, comma - p).c_str())));
                if (comma == std::string::npos) break;
                p = comma + 1;
            }
        }
        else if (a == "--ending-pad" && i + 1 < argc) endingPad = std::atoi(argv[++i]);
        else if (a == "--exit-into") exitInto = true;
        else if (a == "--pause-check" && i + 1 < argc) {
            std::sscanf(argv[++i], "%d:%d", &pauseAt, &pausePad); // N:PAD (decimal)
        }
        else if (a == "--exit-check" && i + 1 < argc) {
            // N:ACTION:COINS[:PAD] (decimal)
            const std::string v = argv[++i];
            std::sscanf(v.c_str(), "%d:%d:%d:%d", &exitAt, &exitAction, &exitCoins, &exitPad);
        }
        else if (a == "--save-dir" && i + 1 < argc) saveDir = argv[++i];
        else if (a == "--level-poke" && i + 1 < argc) {
            // N:ADDR:VAL (hex ADDR/VAL): write WRAM before level frame N's
            // "before" dump (--frame-check only), to stage a contact.
            const std::string v = argv[++i];
            const size_t c1 = v.find(':'), c2 = v.find(':', c1 == std::string::npos ? 0 : c1 + 1);
            if (c1 == std::string::npos || c2 == std::string::npos) { std::fprintf(stderr, "--level-poke N:ADDR:VAL\n"); return 2; }
            levelPokes.push_back(LevelPoke{std::atoi(v.substr(0, c1).c_str()),
                                           static_cast<uint32_t>(std::strtoul(v.substr(c1 + 1, c2 - c1 - 1).c_str(), nullptr, 16)),
                                           static_cast<uint8_t>(std::strtoul(v.substr(c2 + 1).c_str(), nullptr, 16))});
        }
        else if (a == "--sweep-case" && i + 1 < argc) {
            // L:S -- run just that level and sublevel (decimal)
            std::string v = argv[++i];
            size_t colon = v.find(':');
            sweepOnlyLevel = std::atoi(v.substr(0, colon).c_str());
            sweepOnlySublevel = colon == std::string::npos ? -1 : std::atoi(v.substr(colon + 1).c_str());
        }
        else if ((a == "--decode-poke" || a == "--decode-poke-late") && i + 1 < argc) {
            std::string v = argv[++i];
            size_t colon = v.find(':');
            if (colon == std::string::npos) { std::fprintf(stderr, "--decode-poke ADDR:VAL (hex)\n"); return 2; }
            (a == "--decode-poke" ? decodePokes : decodeLatePokes).emplace_back(static_cast<uint32_t>(std::strtoul(v.substr(0, colon).c_str(), nullptr, 16)),
                                     static_cast<uint8_t>(std::strtoul(v.substr(colon + 1).c_str(), nullptr, 16)));
        }
        else {
            std::fprintf(stderr, "unknown argument %s\n", argv[i]);
            return 2;
        }
    }
    // Every state dump is taken where the game reaches CODE_118921; since M2
    // Unit 4 the game runs on into the level, so hold it there.
    if (!decodeSweepDir.empty() || !snapshotPath.empty() || !decodeCheckPrefix.empty()) {
#ifdef _WIN32
        _putenv("SOUP_SMB2U_HOLD_BEFORE_LEVEL=1");
#else
        setenv("SOUP_SMB2U_HOLD_BEFORE_LEVEL", "1", 1);
#endif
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
    Games::SMAS::SaveData(saveDir).LoadInto(bus);
    // --shell's taps assume game select opens on SMB1, but game select
    // remembers the last game played (SRAM_SMAS_Global_LastPlayedGame), which
    // playing the app changes: pin it.
    if (viaShell) bus.Write8(0x70000F, 0x00);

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
        // Beside it: VRAM, CGRAM, OAM and the BG/colour-math registers the
        // compositor used, to name the layer and tile behind a bad pixel.
        if (FILE* v = std::fopen((shotDir + "/smb2u_" + std::to_string(f) + ".ppu").c_str(), "wb")) {
            std::fwrite(ppu.DebugVRAM(), 1, 0x10000, v);
            std::fwrite(ppu.DebugCGRAM(), 1, 512, v);
            std::fwrite(ppu.DebugOAM(), 1, 544, v);
            const Soup::PPU::DebugBGConfig c = ppu.DebugBG();
            std::fwrite(&c, 1, sizeof c, v);
            std::fclose(v);
            std::printf("  mode %02X TM %02X TS %02X SC %02X %02X %02X %02X NBA %02X %02X HOFS %03X %03X %03X"
                        " VOFS %03X %03X %03X CGWSEL %02X CGADSUB %02X W %02X %02X %02X\n",
                        c.bgMode, c.mainScreen, c.subScreen, c.sc[0], c.sc[1], c.sc[2], c.sc[3], c.nba[0], c.nba[1],
                        c.hofs[0], c.hofs[1], c.hofs[2], c.vofs[0], c.vofs[1], c.vofs[2], c.cgwsel, c.cgadsub,
                        c.w2123, c.w2124, c.w2125);
        }
    };
    auto dumpWram = [&](const std::string& path) {
        FILE* out = std::fopen(path.c_str(), "wb");
        if (!out) { std::fprintf(stderr, "cannot write %s\n", path.c_str()); return false; }
        for (uint32_t addr = 0x7E0000; addr <= 0x7FFFFF; ++addr) std::fputc(bus.Read8(addr), out);
        for (uint32_t addr = 0x700000; addr <= 0x701FFF; ++addr) std::fputc(bus.Read8(addr), out);
        // VRAM (64 KB) and CGRAM (512 bytes) after them; the WRAM-only
        // tools read the first $22000 bytes and ignore the rest.
        std::fwrite(ppu.DebugVRAM(), 1, 0x10000, out);
        std::fwrite(ppu.DebugCGRAM(), 1, 0x200, out);
        // Then the DMA channel registers ($4300-$437F): the loader's
        // CODE_14F9A0 fills VRAM by DMA without setting channel 1's
        // source bank, so it inherits whatever the last DMA left.
        for (uint32_t addr = 0x4300; addr < 0x4380; ++addr) std::fputc(bus.Read8(addr), out);
        // Then what the four APU ports read back ($2140-$2143): the
        // level frame branches on $2142.
        for (uint32_t addr = 0x2140; addr <= 0x2143; ++addr) std::fputc(bus.Read8(addr), out);
        // Then the level frame's shared registers: A, X, Y, the carry, B.
        {
            const Games::SMB2U::Regs& r = cart.Smb2u().DebugRegs();
            const unsigned char regs[5] = {r.a, r.x, r.y, static_cast<unsigned char>(r.c ? 1 : 0), r.b};
            std::fwrite(regs, 1, 5, out);
        }
        std::fclose(out);
        return true;
    };
    if (!frameCheckDir.empty() || !levelPokes.empty()) {
        // M3's frame check: the state around every level frame routine
        // call. The APU ports then echo the CPU's last write (no engine),
        // as the oracle's register model does. Without --frame-check the
        // hook only counts level frames for --level-poke.
        if (!frameCheckDir.empty()) apu.SetSongProvider(std::make_unique<Soup::Audio::SilentSongProvider>());
        cart.Smb2u().SetDebugFrameHook([&](bool after) {
            char name[64];
            std::snprintf(name, sizeof name, "/frame_%05d_%s.bin", frameCheckCount, after ? "after" : "before");
            for (const LevelPoke& p : levelPokes) {
                if (!after && p.frame == frameCheckCount) bus.Write8(0x7E0000 | p.addr, p.value);
            }
            if (after) ++frameCheckCount;
            if (!frameCheckDir.empty()) dumpWram(frameCheckDir + name);
        });
    }
    for (int f = 0; f < frames; ++f) {
        uint16_t pad = 0;
        for (const Tap& t : presses) {
            if (f >= t.frame && f < t.frame + kTapFrames) pad = t.buttons;
        }
        for (const Hold& h : holds) {
            if (f >= h.from && f < h.to) pad = static_cast<uint16_t>(pad | h.buttons);
        }
        input.DebugSetState(0, pad);
        step();
        if (endingAt >= 0 && frameCheckCount > endingAt) {
            // M5's gate: 7-2 cleared, into the ending.
            if (!exitInto) bus.Write8(0x7E0533, 0x13); // Level_CurrentLevel: LevelID_7_2
            bus.Write8(0x7E04ED, 0x03); // Level_ExitLevelAction: cleared
            if (!dumpWram(frameCheckDir + "/ending_before.bin")) return 1;
            struct EndingStop {};
            const unsigned last = endingWaits.empty() ? 0 : *std::max_element(endingWaits.begin(), endingWaits.end());
            cart.Smb2u().DebugSetWaitHook([&](unsigned n) {
                if (std::find(endingWaits.begin(), endingWaits.end(), n) == endingWaits.end()) return;
                char name[64];
                std::snprintf(name, sizeof name, "/ending_w%04u.bin", n);
                dumpWram(frameCheckDir + name);
                if (n == last) throw EndingStop{};
            });
            try {
                cart.Smb2u().DebugLeaveLevel([endingPad](unsigned n) -> uint16_t { return ExitPad(n, endingPad); }, exitInto);
                std::printf("ending check: the ending returned before wait %u\n", last);
            } catch (const EndingStop&) {
                std::printf("ending check dumped %zu waits after level frame %d\n", endingWaits.size(), endingAt);
            }
            cart.Smb2u().DebugSetWaitHook(nullptr);
            return 0;
        }
        if (pauseAt >= 0 && frameCheckCount > pauseAt) {
            // M4 Unit 3's gate: Start pressed in the level.
            if (!dumpWram(frameCheckDir + "/pause_before.bin")) return 1;
            cart.Smb2u().DebugPause([pausePad](unsigned n) -> uint16_t { return ExitPad(n, pausePad); });
            if (!dumpWram(frameCheckDir + "/pause_after.bin")) return 1;
            std::printf("pause check dumped after level frame %d\n", pauseAt);
            return 0;
        }
        if (exitAt >= 0 && frameCheckCount > exitAt) {
            // M4 Unit 1's gate: the level left with ExitLevelAction set.
            bus.Write8(0x7E04ED, static_cast<uint8_t>(exitAction)); // Level_ExitLevelAction
            bus.Write8(0x7E062B, static_cast<uint8_t>(exitCoins));  // Player_CurrentCoinCount
            if (!dumpWram(frameCheckDir + "/exit_before.bin")) return 1;
            cart.Smb2u().DebugLeaveLevel([exitPad](unsigned n) -> uint16_t { return ExitPad(n, exitPad); });
            if (!dumpWram(frameCheckDir + "/exit_after.bin")) return 1;
            std::printf("exit check dumped after level frame %d\n", exitAt);
            return 0;
        }
        if (subspaceAt >= 0 && frameCheckCount > subspaceAt) {
            // Unit 6's gate: into subspace (or a vase) and straight back out.
            bus.Write8(0x7E0628, static_cast<uint8_t>(subspaceFlag)); // Player_InsideGenericVaseOrSubspaceFlag
            if (subspaceFlag == 1) bus.Write8(0x7E04EF, 0x01);           // Player_VaseWarpType
            if (subspaceLevel >= 0) bus.Write8(0x7E0533, static_cast<uint8_t>(subspaceLevel)); // Level_CurrentLevel
            if (!dumpWram(frameCheckDir + "/sub_before.bin")) return 1;
            cart.Smb2u().DebugSubspaceEnter();
            if (!dumpWram(frameCheckDir + "/sub_after.bin")) return 1;
            bus.Write8(0x7E0628, 0x00);
            if (!dumpWram(frameCheckDir + "/leave_before.bin")) return 1;
            cart.Smb2u().DebugSubspaceLeave();
            if (!dumpWram(frameCheckDir + "/leave_after.bin")) return 1;
            std::printf("subspace check dumped after level frame %d\n", subspaceAt);
            return 0;
        }
        for (int s : shots) {
            if (s == f) writePpm(f);
        }
        if (!decodeCheckPrefix.empty()) {
            // M2 Unit 1's gate: at the loader's start, write the state, run
            // the PORT's level decoder (the three steps oracle_level.py runs
            // in the cartridge's code), write the state again. Then:
            //   oracle_level.py PREFIX_before.bin --compare PREFIX_after.bin
            bool atStub = false;
            for (const std::string& s : g.StubsHit()) {
                atStub = atStub || s.rfind("CODE_118921", 0) == 0;
            }
            if (atStub) {
                if (!dumpWram(decodeCheckPrefix + "_before.bin")) return 1;
                cart.Smb2u().DebugDecodeLevel();
                if (!dumpWram(decodeCheckPrefix + "_after.bin")) return 1;
                std::printf("decode-check: %s_before.bin / _after.bin at SMB2U frame %d\n",
                            decodeCheckPrefix.c_str(), f);
                decodeCheckPrefix.clear();
            }
        }
        if (!decodeSweepDir.empty()) {
            bool atStub = false;
            for (const std::string& s : g.StubsHit()) {
                atStub = atStub || s.rfind("CODE_118921", 0) == 0;
            }
            if (atStub) {
                if (!dumpWram(decodeSweepDir + "/base.bin")) return 1;
                std::vector<uint8_t> base;
                for (uint32_t addr = 0x7E0000; addr <= 0x7FFFFF; ++addr) base.push_back(bus.Read8(addr));
                for (uint32_t addr = 0x700000; addr <= 0x701FFF; ++addr) base.push_back(bus.Read8(addr));
                const std::vector<uint8_t> baseVram(ppu.DebugVRAM(), ppu.DebugVRAM() + 0x10000);
                const std::vector<uint8_t> baseCgram(ppu.DebugCGRAM(), ppu.DebugCGRAM() + 0x200);
                std::vector<uint8_t> baseDma;
                for (uint32_t addr = 0x4300; addr < 0x4380; ++addr) baseDma.push_back(bus.Read8(addr));
                // Put VRAM and CGRAM back the way the game would: through
                // the ports ($2115-$2119, $2121/$2122).
                auto restorePpu = [&] {
                    bus.Write8(0x2115, 0x80);
                    bus.Write8(0x2116, 0x00);
                    bus.Write8(0x2117, 0x00);
                    for (uint32_t i = 0; i < 0x10000; i += 2) {
                        bus.Write8(0x2118, baseVram[i]);
                        bus.Write8(0x2119, baseVram[i + 1]);
                    }
                    bus.Write8(0x2121, 0x00);
                    for (uint32_t i = 0; i < 0x200; ++i) bus.Write8(0x2122, baseCgram[i]);
                    for (uint32_t i = 0; i < 0x80; ++i) bus.Write8(0x4300 + i, baseDma[i]);
                };
                int cases = 0;
                // 20 levels: three a world, world 7 has two. DATA_11CF30 is
                // each level's highest sublevel.
                for (uint8_t level = 0; level < 20; ++level) {
                    const uint8_t world = level < 18 ? level / 3 : 6;
                    const uint8_t lastSublevel = layer2Sweep ? 0 : bus.Read8(0x11CF30 + level);
                    for (uint8_t sub = 0; sub <= lastSublevel; ++sub) {
                        if (sweepOnlyLevel >= 0 && (level != sweepOnlyLevel ||
                                                    (sweepOnlySublevel >= 0 && sub != sweepOnlySublevel))) {
                            continue;
                        }
                        size_t k = 0;
                        for (uint32_t addr = 0x7E0000; addr <= 0x7FFFFF; ++addr) bus.Write8(addr, base[k++]);
                        for (uint32_t addr = 0x700000; addr <= 0x701FFF; ++addr) bus.Write8(addr, base[k++]);
                        bus.Write8(Games::SMB2U::Ram::Level_CurrentLevel, level);
                        bus.Write8(Games::SMB2U::Ram::Level_CurrentWorld, world);
                        bus.Write8(Games::SMB2U::Ram::Level_CurrentSublevelOfLevel, sub);
                        for (const auto& [addr, value] : decodePokes) bus.Write8(addr, value);
                        if (entrySweep) {
                            restorePpu();
                            input.DebugSetState(0, 0);
                            cart.Smb2u().DebugEnterLevel();
                        } else if (streamSweep) {
                            restorePpu();
                            cart.Smb2u().DebugStreamLevel(decodeLatePokes);
                        } else if (layer2Sweep) {
                            cart.Smb2u().DebugDecodeLayer2();
                        } else if (loadSweep) {
                            restorePpu();
                            cart.Smb2u().DebugLoadLevel(decodeLatePokes);
                        } else {
                            cart.Smb2u().DebugDecodeLevel(decodeLatePokes);
                        }
                        char name[64];
                        std::snprintf(name, sizeof name, "/%03u_%u_after.bin", level, sub);
                        if (!dumpWram(decodeSweepDir + name)) return 1;
                        if (entrySweep) {
                            // Then three VBlanks from there, for vblank_check.py.
                            // CODE_119640 branches on the APU ports' echo, which
                            // the real engine makes and the oracle cannot: with
                            // no engine the ports echo the CPU's last write, as
                            // the oracle's register model does, from 0 on both.
                            apu.SetSongProvider(std::make_unique<Soup::Audio::SilentSongProvider>());
                            for (uint32_t port = 0x2140; port <= 0x2143; ++port) bus.Write8(port, 0x00);
                            for (int v = 0; v < 3; ++v) cart.Smb2u().DebugVBlank();
                            std::snprintf(name, sizeof name, "/%03u_%u_vafter.bin", level, sub);
                            if (!dumpWram(decodeSweepDir + name)) return 1;
                        }
                        ++cases;
                    }
                }
                std::printf("decode-sweep: %d cases in %s\n", cases, decodeSweepDir.c_str());
                return 0;
            }
        }
        if (!snapshotPath.empty()) {
            // The state the level loader starts from: the first frame the
            // game sits in CODE_118921's stub. WRAM ($7E0000-$7FFFFF) then
            // SRAM ($700000-$701FFF), raw -- Tools/Smb2uIndex/oracle_level.py
            // runs the cartridge's own loader from exactly this.
            bool atStub = false;
            for (const std::string& s : g.StubsHit()) {
                atStub = atStub || s.rfind("CODE_118921", 0) == 0;
            }
            if (atStub) {
                FILE* out = std::fopen(snapshotPath.c_str(), "wb");
                if (!out) { std::fprintf(stderr, "cannot write %s\n", snapshotPath.c_str()); return 1; }
                for (uint32_t addr = 0x7E0000; addr <= 0x7FFFFF; ++addr) std::fputc(bus.Read8(addr), out);
                for (uint32_t addr = 0x700000; addr <= 0x701FFF; ++addr) std::fputc(bus.Read8(addr), out);
                std::fclose(out);
                std::printf("snapshot: %s at SMB2U frame %d\n", snapshotPath.c_str(), f);
                snapshotPath.clear();
            }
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
