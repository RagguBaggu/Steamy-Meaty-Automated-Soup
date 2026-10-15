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
//   Smb3Probe --oracle-map D [--rom FILE]
//   Smb3Probe --oracle-levels D [--tileset T] [--level ADDR:T ...] [--load-phase] [--hook-bg] [--rom FILE]
//   Smb3Probe --oracle-bg D --from LEVELSWEEP [--rom FILE]
//   Smb3Probe --oracle-setup D [--from-levels LEVELSWEEP] [--from-bg BGSWEEP] [--rom FILE]
//   Smb3Probe --oracle-loop D --from LOADSWEEP [--rom FILE]
//   Smb3Probe --oracle-replay D [--rom FILE]
//   Smb3Probe --trace [SCRIPT] [--frames N] [--cols A,B,...] [--fc HH] [--shot N ...]
//   Smb3Probe --panel-ab N [--blank | --no-identity | --pack DIR | --vanilla-pack [--save-pack DIR] [--tamper]]
//   Smb3Probe --map-ab N [--tamper]
//   Smb3Probe --map-start [SHOT.ppm]
//   Smb3Probe --map-links
//   Smb3Probe --map-styles
//   Smb3Probe --map-games
//   Smb3Probe --map-warp [SHOT.ppm]
//   Smb3Probe --map-wide [SHOT.ppm]
//   Smb3Probe --map-pipes [SHOT.ppm]
//   Smb3Probe --map-campaign [DIR]     (DIR: the pack written there too, for the editor)
//   Smb3Probe --map-hub
//   Smb3Probe --map-sprites
//   Smb3Probe --map-e3
//   Smb3Probe --map-music MAP.spc LEVEL.spc
//   Smb3Probe --map-gameover [SHOT.ppm] [--cartridge-start]
//
// --panel-ab N   the level-source A/B (docs/EDITOR_PLAN.md §2): a faithful
//                rig and one whose levels come from somewhere else -- a copy
//                $40 banks up, or a content pack (--pack DIR, or
//                --vanilla-pack: SMB3's own levels recorded from the
//                cartridge's picks) -- side by side into every catalogue
//                level, compared byte for byte. --blank, --no-identity and
//                --tamper are its controls. See RunPanelAb.
//                --relocate-levels makes any other mode's rig a relocated
//                one.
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
//   --dump F:DIR   WRAM, VRAM, CGRAM and OAM after SMB3 frame F into DIR.
//   --hide M       mask layers out of rendered frames (hex: 1 BG1, 2 BG2,
//                  4 BG3, 8 BG4, 10 OBJ), to attribute a pixel to a layer.
//   --bgconfig F   print the PPU's BG configuration after SMB3 frame F.
//   --force-level L:S:T  the next level entered from the map is level data L
//                  (hex), sprites S (hex), tileset T -- Game::DebugForceLevel.
//   --regs F       print every I/O register write SMB3 makes in frame F
//                  (main code, VBlank and IRQ), in order.
//   --press F:BTN  hold buttons from SMB3 frame F for 4 frames; BTN is any
//                  of S(tart) E(select) A B X Y L R U D < > (d-pad left and
//                  right) -- e.g. 120:S or 300:>B.
//   --press2 F:BTN the same for pad 2 (M9's Battle Mode).
//   --audio        run the SPC700 in lockstep, a frame of samples per frame,
//                  so the sound engine's echo on $2140-$2143 moves.
//   --hold F-T:BTN / --hold2 F-T:BTN  pad 1 / pad 2 holds BTN from frame F
//                  up to T (exclusive).
//   -v             print $7FFF00, the VBlank path and the frame counter each frame.
//
// --check        the P0/M1 gate as assertions (exit code 1 on a failure):
//                the shell handoff, the music-bank upload, init's WRAM, the
//                fiber's health, the title's graphics and curtain in VRAM,
//                the scene ending in the menu, GetRand against an LFSR
//                model, the status bar's two blanked lines and the
//                airship's five re-armed splits; then (M2) Start, Start
//                into world 1's map: the overworld music bank, the wipe,
//                the map music, the graphics, the palette and the status
//                bar's world number.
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
// --oracle-map D   the same for the map load's routines (M2): the title is
//                driven into world 1's map, and each routine is called from
//                the map loop's state with a staged variation (another
//                world, tileset, cleared level, card or score).
// --oracle-levels D  the level loader (M3 Unit 1) on every level and
//                sublevel of tilesets 1-14 (or only tileset T), staged from
//                the map's state as the map's exit leaves it. A state whose
//                port run reached an untranslated routine names it in
//                untranslated.txt, and oracle_check.py skips it.
// --oracle-bg D --from LEVELSWEEP  the Layer 2 background buffer (M3 Unit
//                2), from each level's cached cartridge result in a level
//                sweep whose header names a background.
// --oracle-setup D  the level entry's register-level leaves (M3 Unit 3):
//                the iris, the level lookup on every map panel, the loading
//                letters, the spade host, and (from cached sweeps) each
//                level's Layer 3 setup and its background's first screen.
// --oracle-loop D --from LOADSWEEP  the level loop's leaves (M3 Unit 3):
//                tile animations, the column queue and the sprite list,
//                from each level's state after a --load-phase sweep.
// --trace [SCRIPT]  M4's physics trace (the port half of the M2f-shaped
//                compare): world 1's map, 1-1 entered as the map's exit
//                leaves it, then from the level engine's first frame (t = 0,
//                its first CODE_23BFA7) N frames (default 300) of scripted
//                pad, one row of player RAM per frame (HDR / rows / TRACE
//                COMPLETE, the shape smb3_player_probe.lua prints on the
//                cartridge). SCRIPT is a file of `FROM TO BUTTONS` lines
//                (t range, TO exclusive; buttons as --press); without one,
//                the built-in script walks, runs, jumps, skids and ducks.
//                --shot N renders t = N to <shot-dir>/smb3_trace_N.ppm.
//                --fc HH sets the frame counter at t = 0: the Mesen log's
//                t = 0 value plus one (its phase feeds the physics).
//                --sprite-cols adds the eight sprite slots' columns;
//                --suppress-sprites clears every slot after each frame
//                (M4's enemy-free gate). --seed-from LOG takes the frame
//                counter and the RNG from the Mesen log's SEED line instead
//                of --fc (the RNG feeds the sprites).
// --oracle-replay D  states another tool wrote (pre_* and kind.txt, e.g.
//                player_trajectory.py's frames along the cartridge's own
//                run): each is loaded into the rig (WRAM on the bus, VRAM,
//                CGRAM and OAM through their ports, SRAM from io.bin), the
//                port's routine runs through Game::DebugCallRoutine, and
//                post_*, trace.txt and untranslated.txt are written.
//
// Run from the repo root (Assets/ resolves relative to it).

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <iterator>
#include <memory>
#include <set>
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
#include "Games/SMAS/EnhancedSave.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Randomizer/Catalog.h"
#include "Packs/MapOverlay.h"
#include "Packs/MapTiles.h"
#include "Packs/Pack.h"
#include "Packs/Runtime.h"
#include "Packs/Smb3Area.h"
#include "Packs/Vanilla.h"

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

// --relocate-levels: the level-source A/B (docs/EDITOR_PLAN.md §2, E0). The
// halves of banks $20-$2F (the level data, the sprite lists and their
// tables) are copied $40 banks up, into the ROM image's free space; every
// level entered from the map is pointed there through Options::levelSource,
// and Options::levelIdentity maps it back for the address-keyed checks. The
// game must play the same. --panel-ab runs a faithful rig and a relocated
// one side by side and compares them byte for byte (RunPanelAb).
bool gRelocateLevels = false;
constexpr uint32_t kRelocateBanks = 0x400000;
bool InRelocatedBanks(uint32_t address) { return (address >> 16) >= 0x20 && (address >> 16) <= 0x2F; }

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
    // A level source and identity for this rig's SMB3 (a content pack's, or
    // RunPanelAb's recording of the cartridge's picks); unset: none.
    Games::Smb3LevelSource levelSource;
    Games::Smb3LevelIdentity levelIdentity;
    // A content pack's maps for this rig's SMB3, and the one a new game
    // starts on (RunMapAb); unset: the cartridge's worlds.
    Games::Smb3Maps maps;
    int mapStart = 0;
    bool mapsAdd = false;
    Games::Smb3AreaMusic areaMusic;
    std::optional<Games::Smb3MapProgress> mapProgress;
    std::function<void(const Games::Smb3MapProgress&)> mapProgressSaved;
    // Run by Boot once the assets are on the bus, before the cartridge.
    std::function<void(Rig&)> beforeCart;
    // --relocate-levels (above): this rig's levels come from the copy
    // $40 banks up; `relocateBlank` leaves the copy $FF (the A/B's positive
    // control); `relocated` counts the levels the source moved.
    bool relocate = gRelocateLevels;
    bool relocateBlank = false;
    bool relocateIdentity = true; // --no-identity: the identity control (RunPanelAb)
    int relocated = 0;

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
        if (relocate) { // (before a guest machine copies the ROM)
            std::vector<uint8_t> half(0x8000);
            for (uint32_t bank = 0x20; bank <= 0x2F; ++bank) {
                const uint32_t at = (bank << 16) | 0x8000;
                for (uint32_t k = 0; k < half.size(); ++k) half[k] = relocateBlank ? 0xFF : bus.Read8(at + k);
                bus.MapROMRegion(at + kRelocateBanks, half.data(), half.size());
            }
        }
        if (beforeCart) beforeCart(*this); // (a pack's install: before anything copies the ROM)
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

    // Layers masked out of the main and sub screens just before rendering
    // (--hide): bit 0-3 BG1-BG4, bit 4 OBJ.
    uint8_t hide = 0;
    // --audio: run the SPC700 a frame's worth of samples after each frame, as
    // the app does, so the sound engine's echo on $2140-$2143 moves (Battle
    // Mode's results screen waits for it). Off by default: every existing
    // trace was taken with the engine frozen.
    bool audio = false;
    double audioCarry = 0.0;
    std::vector<int16_t> audioBuffer;

    void Frame(uint16_t pad, bool render, uint16_t pad2 = 0) {
        input.DebugSetState(0, pad);
        input.DebugSetState(1, pad2);
        if (relocate) {
            // Every frame, as the app's UI::ApplyGameOptions does: a launch
            // makes a fresh module with the faithful defaults.
            Games::SMB3::Game::Options options;
            options.levelSource = [this](const Games::Smb3LevelQuery&, Games::Smb3LevelPointers& p) {
                if (InRelocatedBanks(p.level)) p.level += kRelocateBanks;
                if (InRelocatedBanks(p.sprites)) p.sprites += kRelocateBanks;
                ++relocated;
            };
            if (relocateIdentity) options.levelIdentity = [](uint32_t address) {
                return InRelocatedBanks(address - kRelocateBanks) ? address - kRelocateBanks : address;
            };
            cart->Smb3().SetOptions(options);
        } else if (levelSource || maps) {
            // A pack's (or a recording) source, handed over the same way.
            Games::SMB3::Game::Options options;
            options.levelSource = levelSource;
            options.levelIdentity = levelIdentity;
            options.areaMusic = areaMusic;
            options.maps = maps;
            options.mapStart = mapStart;
            options.mapsAdd = mapsAdd;
            options.mapProgress = mapProgress;
            options.mapProgressSaved = mapProgressSaved;
            cart->Smb3().SetOptions(options);
        }
        cart->RunFrame();
        if (audio) {
            audioCarry += 32000.0 / 60.0988;
            const int samples = static_cast<int>(audioCarry);
            audioCarry -= samples;
            audioBuffer.resize(static_cast<size_t>(samples) * 2);
            apu.SongProvider().RenderAudio(audioBuffer.data(), static_cast<size_t>(samples), 32000);
        }
        if (render) {
            if (hide != 0) {
                bus.Write8(0x212C, static_cast<uint8_t>(ppu.DebugMainScreen() & ~hide));
                bus.Write8(0x212D, static_cast<uint8_t>(ppu.DebugSubScreen() & ~hide));
            }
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

void CheckMap();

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
    // Rows 192-193, as a Mesen screenshot of a Toad house shows the
    // cartridge blanking them (2026-09-25).
    Check(g.IrqCount() - irqs == 2 && black == 2 && first == 192,
          "the status bar split: one IRQ a frame, force blank on lines 192-193 only");
    bus.Write8(Ram::Global_CurrentVBlankRoutinePath, 0x95);
    bus.Write8(Ram::Global_CurrentRasterEffect, 0x95);
    const unsigned long long irqs2 = g.IrqCount();
    r->Frame(0, true);
    Check(g.IrqCount() - irqs2 == 5 && bus.Read8(0x037C) == 0,
          "the airship: four re-armed parallax splits and the status bar in one frame, $037C back to 0");
    r.reset();
    CheckMap();
    std::printf("%s (%d failures)\n", g_failures ? "CHECK: FAIL" : "CHECK: PASS", g_failures);
    return g_failures ? 1 : 0;
}

void CheckMap() {
    // M2: Start past the curtain, Start on the menu, and world 1's map loads.
    // The load itself is checked routine by routine, and whole, against the
    // cartridge's own code (--oracle-map); this is the end-to-end run.
    auto r = std::make_unique<Rig>();
    if (!r->Boot() || r->RunShellIntoSmb3(false) < 0) {
        Check(false, "SMB3 launched for the map run");
        return;
    }
    Games::SMB3::Game& g = r->cart->Smb3();
    auto& bus = r->bus;
    int mapAt = -1;
    // The wipe is checked the frame the map finishes loading: after that the
    // map engine (M6) builds its own tables in there (the WORLD box's window
    // at $7F9200, ...).
    bool wiped = false;
    // The VBlank count is compared from the map on: the music-bank uploads
    // before it idle frames with the NMI off, as the console does.
    unsigned long long mapVBlanks = 0, mapFrames = 0;
    for (int f = 0; f < 900; ++f) {
        const bool start = (f >= 300 && f < 304) || (f >= 500 && f < 504);
        r->Frame(start ? Soup::Input::kStart : 0, f >= 880);
        if (mapAt < 0 && bus.Read8(0x0103) != 0) {
            mapAt = f;
            mapVBlanks = g.VBlankCount();
            mapFrames = g.FrameCount();
            // $7F2000 is the exception: CODE_209D7A's "no row queued" $FF, after.
            wiped = bus.Read8(0x7F2000) == 0xFF;
            for (uint32_t a = 0x7F0000; a < 0x7FC000; ++a) wiped = wiped && (a == 0x7F2000 || bus.Read8(a) == 0);
        }
    }
    std::printf("the map loaded at SMB3 frame %d\n", mapAt);
    Check(mapAt >= 0 && bus.Read8(Ram::Global_CurrentVBlankRoutinePath) == 0xC0 &&
              bus.Read8(Ram::Global_ScreenDisplayRegisterMirror) == 0x0F,
          "Start, Start: world 1's map, VBlank path $C0, the screen on");
    const std::vector<uint8_t>& bank = *r->assets.Find("SMB3_MusicBank_Overworld");
    bool uploaded = false;
    for (const auto& u : r->spy->uploads) {
        uploaded = uploaded || (u.size() >= bank.size() && std::equal(bank.begin(), bank.end(), u.begin()));
    }
    Check(uploaded && bus.Read8(Ram::Global_LoadOverworldMusicBank) == 0,
          "SMB3_UploadMusicBank_Overworld: the $07C000 bank went to the SPC through the handshake");
    Check(wiped, "... and $7F0000-$7FBFFF was zeroed through $2134 (bar CODE_209D7A's $FF at $7F2000)");
    Check(bus.Read8(0x1206) == bus.Read8(0x21CA0B), "world 1's map music (SMB3_InitialWorldMapMusic) went out on port 2");
    Check(g.StubsHit().empty(), "the map runs with no stub reached (the map engine is M6's, and in)");
    const uint8_t* vram = r->ppu.DebugVRAM();
    bool sprites = true;
    for (uint32_t i = 0; i < 0x1000; ++i) sprites = sprites && vram[0xB000 + i] == bus.Read8(0x388000 + i);
    for (uint32_t i = 0; i < 0x4000; ++i) sprites = sprites && vram[0xC000 + i] == bus.Read8(0x38C000 + i);
    Check(sprites, "the Layer 3 letters and the map sprites at VRAM $5800-$7FFF");
    const uint8_t* cgram = r->ppu.DebugCGRAM();
    bool palette = cgram[0] == 0 && cgram[1] == 0;
    for (uint32_t i = 0; i < 0x80; ++i) palette = palette && cgram[0x80 + i] == bus.Read8(0x3C9E00 + i);
    Check(palette, "CGRAM: colour 0 black, rows 4-7 world 1's map palette ($3C9E00)");
    // The status bar's "WORLD 1": SMB3_DrawWorldNumberOnStatusBar's stripe
    // header is $0F $26 (the address's high byte first), so tile $91 lands
    // at VRAM $0F26.
    Check(vram[0x0F26 * 2] == 0x91 && vram[0x0F26 * 2 + 1] == 0x22, "the status bar's world number: tile $2291 at VRAM $0F26");
    Check(g.VBlankCount() - mapVBlanks == g.FrameCount() - mapFrames, "a VBlank every frame on the map");

    // M6: into 1-1 the way a player gets there -- the map engine runs the
    // "WORLD 1" box (process 0) until it hands Mario control (process $0D),
    // then Right, Right, Up, Up walk him onto 1-1's panel (row 2, X $40) and
    // A enters it.
    int control = -1;
    for (int f = 0; f < 400 && control < 0; ++f) {
        r->Frame(0, false);
        if (bus.Read8(Ram::Overworld_CurrentProcess) == 0x0D) control = f;
    }
    const uint16_t walk[] = {Soup::Input::kRight, Soup::Input::kRight, Soup::Input::kUp, Soup::Input::kUp};
    for (uint16_t pad : walk) {
        for (int f = 0; f < 20; ++f) r->Frame(f < 4 ? pad : 0, false);
    }
    Check(control >= 0 && bus.Read8(Ram::Overworld_Mario_YPosLo) == 0x20 && bus.Read8(Ram::Overworld_Mario_XPosHi) == 0x00 &&
              bus.Read8(Ram::Overworld_Mario_XPosLo) == 0x40,
          "the map engine: the WORLD 1 box, then Mario walks Right, Right, Up, Up onto 1-1's panel");
    // The loop has started once the level engine has placed the player ($B9).
    bus.Write8(0xB9, 0x00);
    int levelAt = -1;
    for (int f = 0; f < 300; ++f) {
        r->Frame(f < 4 ? Soup::Input::kA : 0, f >= 298);
        if (levelAt < 0 && bus.Read8(0xB9) != 0) levelAt = f;
    }
    std::printf("the level loop started %d frames after A on the panel\n", levelAt);
    Check(bus.Read8(Ram::Global_TilesetFromHeader) == 0x01 && bus.Read8(Ram::Level_PreviousLevelDataLo) == 0x2E &&
              bus.Read8(Ram::Level_PreviousLevelDataHi) == 0x9F && bus.Read8(Ram::Level_PreviousLevelDataBank) == 0x24,
          "CODE_29BF84 picks 1-1 ($249F2E, tileset 1) from its panel");
    bool onlyLater = levelAt >= 0;
    for (const std::string& s : g.StubsHit()) {
        onlyLater = onlyLater && (s.find("(M4)") != std::string::npos || s.find("(M5)") != std::string::npos ||
                                  s.find("(M4/M5)") != std::string::npos || s.find("(M4-M6)") != std::string::npos ||
                                  s.find("(M6)") != std::string::npos);
    }
    Check(onlyLater, "the iris, the load and the level loop run with only M4/M5/M6 stubs reached");
    Check(bus.Read8(Ram::Global_ScreenDisplayRegisterMirror) == 0x0F && bus.Read8(Ram::Global_CurrentVBlankRoutinePath) == 0xC0 &&
              bus.Read8(Ram::Level_TimerHundreds) == 0x02,
          "1-1 on screen: brightness $0F, VBlank path $C0, the timer counting down from 300");
    // BG3 (Layer 3's clouds) is a 32x64 map: its second screen is $400
    // words on (libSoup put it $800 on, and drew Layer 3's tiles as a map).
    // Scanline 45 lies between the cloud band and the first blocks: plain
    // sky, one colour across (the wrong screen filled it with tiles).
    bool clean = true;
    for (int x = 1; x < 256; ++x) {
        clean = clean && (r->fb[45 * 256 + x] & 0x00FFFFFF) == (r->fb[45 * 256] & 0x00FFFFFF);
    }
    Check(clean, "Layer 3's cloud band draws from its 32x64 map's second screen (scanline 45 is plain sky)");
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
    WriteFile(dir + "/" + prefix + "sram.bin", r.bus.SRAMData(), r.bus.SRAMSize());
    // The APU ports as the CPU reads them (the sound engine's echo): M9's
    // end-to-end oracle feeds them to the cartridge side.
    uint8_t apu[4];
    for (uint32_t i = 0; i < 4; ++i) apu[i] = r.bus.Read8(0x2140 + i);
    WriteFile(dir + "/" + prefix + "apu.bin", apu, sizeof apu);
    // How many VBlanks SMB3 has run: a frame with the NMI off (the music
    // upload's handshake) adds none, which is how M9's end-to-end oracle
    // pairs the cartridge's VBlanks with the port's frames.
    const std::string vblanks = std::to_string(r.cart->Smb3().VBlankCount()) + "\n";
    WriteFile(dir + "/" + prefix + "vblanks.txt", reinterpret_cast<const uint8_t*>(vblanks.data()), vblanks.size());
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

// --- --oracle-map -------------------------------------------------------------------

// The map load (M2) runs inside one fiber resume, so its routines cannot be
// sampled at frame boundaries the way the title's are. Instead the title is
// driven into world 1's map, and each routine is called from the map loop's
// state with a staged variation on top (another world, tileset, cleared
// level, card or score): a routine's inputs are all in RAM, so any staged
// state is one the cartridge's code can be run from too. One sample per
// frame; WRAM is put back after each (VRAM and CGRAM keep the routine's
// writes, which the next sample's "before" dump includes).
struct MapSample {
    std::string name;
    uint32_t address;
    bool rtl;
    uint8_t a;
    Pokes pokes;
    std::vector<uint32_t> hooks;
};

std::vector<MapSample> MapSamples() {
    std::vector<MapSample> s;
    auto add = [&s](const char* name, int i, uint32_t address, bool rtl, uint8_t a, Pokes pokes) {
        char n[64];
        std::snprintf(n, sizeof n, "%s_%02d", name, i);
        s.push_back({n, address, rtl, a, std::move(pokes), {}});
    };
    const uint32_t world = Ram::Global_CurrentWorld, tileset = Ram::Global_TilesetFromHeader;
    const uint32_t player = Ram::Level_Player_CurrentCharacter, cleared = Ram::Overworld_LevelsClearedBits;
    for (int w = 0; w < 8; ++w) {
        add("init_overworld", w, 0x29A700, true, 0,
            {{world, static_cast<uint8_t>(w)}, {Ram::Global_TwoPlayerGameFlag, static_cast<uint8_t>(1 + (w & 1))},
             {Ram::Global_RandomByte02, static_cast<uint8_t>(w * 37)}});
    }
    for (int w = 0; w < 8; ++w) {
        // Every other world with some levels cleared, in both players' halves.
        Pokes p = {{world, static_cast<uint8_t>(w)}, {Ram::Global_TwoPlayerGameFlag, static_cast<uint8_t>(1 + (w & 1))}};
        if (w & 1) {
            for (uint32_t i = 0; i < 0x80; i += 3) p.push_back({cleared + i, static_cast<uint8_t>(0x91 * (i + 1))});
        }
        add("layout", w, 0x29BE21, true, 0, p);
    }
    for (int t = 0; t < 19; ++t) {
        add("floor_attributes", t, 0x209683, false, 0, {{tileset, static_cast<uint8_t>(t)}});
    }
    const uint8_t positions[][3] = {{0x00, 0x00, 0}, {0x5A, 0x01, 0}, {0xF3, 0x02, 0}, {0x40, 0x00, 1}, {0x00, 0x00, 1}, {0x08, 0x00, 1}};
    for (int i = 0; i < 6; ++i) {
        add("column_position", i, 0x2097F5, true, positions[i][1],
            {{0xB7, positions[i][0]}, {Ram::Level_IsVerticalLevelFlag, positions[i][2]}});
    }
    const uint8_t stripes[] = {0x02, 0x00, 0x0E, 0x0F, 0x2D, 0x31};
    for (int i = 0; i < 6; ++i) add("stripe_image", i, 0x209610, false, stripes[i], {});
    for (int i = 0; i < 6; ++i) {
        // Horizontal columns from several starts; then the vertical rows.
        const bool vertical = i >= 4;
        add("columns", i, 0x209CC0, false, 0,
            {{0x0210, static_cast<uint8_t>(i * 0x28)}, {0x23, static_cast<uint8_t>(0x10 + i * 0x13)}, {0x25, 0x00},
             {0x0612, static_cast<uint8_t>(0x08 + i * 4)}, {Ram::Level_IsVerticalLevelFlag, static_cast<uint8_t>(vertical)},
             {0x0376, static_cast<uint8_t>(i - 3)}});
    }
    add("world8_stripe", 0, 0x2095B9, false, 0, {{world, 0x07}, {Ram::Overworld_Mario_XPosHi, 0x01}});
    add("world8_stripe", 1, 0x2095B9, false, 0, {{world, 0x07}, {Ram::Overworld_Mario_XPosHi, 0x02}});
    for (int i = 0; i < 4; ++i) {
        const uint32_t cards = Games::SMB3::IndividualPlayerData::CardSlots(i & 1);
        add("cards", i, 0x20F58C, true, 0,
            {{player, static_cast<uint8_t>(i & 1)}, {cards, static_cast<uint8_t>(i)}, {cards + 1, static_cast<uint8_t>(3 - i)},
             {cards + 2, static_cast<uint8_t>((i * 2) & 3)}, {Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(i * 6)}});
    }
    for (int i = 0; i < 12; ++i) {
        const uint32_t coins = Games::SMB3::IndividualPlayerData::CoinCount(i & 1);
        add("status_bar", i, 0x29EAA5, true, 0,
            {{player, static_cast<uint8_t>(i & 1)},
             {Ram::Level_Player_MariosLives + (i & 1), static_cast<uint8_t>(i == 3 ? 0xFF : i * 11)},
             {coins, static_cast<uint8_t>(i * 9)}, {Ram::Global_CoinsToGive, static_cast<uint8_t>(i * 5)},
             {Ram::Global_PointsToGiveLo, static_cast<uint8_t>(i * 77)}, {Ram::Global_PointsToGiveMid, static_cast<uint8_t>(i * 29)},
             {Ram::Level_Player_CurrentScoreHi, static_cast<uint8_t>(i == 7 ? 0x0F : i)},
             {Ram::Global_FilledInPMeterSegments, static_cast<uint8_t>(i < 6 ? (1 << i) - 1 : 0x7F)},
             {Ram::Global_FullPMeterFrameCounter, static_cast<uint8_t>(i * 3)},
             {tileset, static_cast<uint8_t>(i % 4 == 1 ? 0x03 : 0x00)}, {Ram::Level_WaitBeforeDecrementingTimer, static_cast<uint8_t>(i & 1 ? 0 : 5)},
             {Ram::Level_TimerHundreds, static_cast<uint8_t>(i & 2 ? 1 : 3)}, {Ram::Level_TimerTens, 0}, {Ram::Level_TimerOnes, static_cast<uint8_t>(i & 1)},
             {Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(i % 3 == 0 ? 0 : 0x10)}, {0x7E3954, static_cast<uint8_t>(i & 1)}});
    }
    // The level timer's tick: the hurry-up at 100, each borrow, the floor at
    // 0, and the two flags that stop it.
    const uint8_t timers[][5] = {{1, 0, 1, 0, 0}, {1, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {2, 5, 0, 0, 0},
                                 {3, 0, 0, 0x81, 0}, {3, 0, 0, 0x80, 0}, {3, 0, 0, 0, 1}};
    for (int i = 0; i < 7; ++i) {
        add("timer", i, 0x29EAA5, true, 0,
            {{tileset, static_cast<uint8_t>(3 + (i & 1) * 8)}, {Ram::Level_WaitBeforeDecrementingTimer, 0x00},
             {Ram::Level_TimerHundreds, timers[i][0]}, {Ram::Level_TimerTens, timers[i][1]}, {Ram::Level_TimerOnes, timers[i][2]},
             {Ram::Level_FreezeTimeLimitFlag, timers[i][3]}, {Ram::Level_TemporarilyDisableTimeLimitFlag, timers[i][4]},
             {Ram::Global_SoundCh1, 0x00}});
    }
    for (int i = 0; i < 4; ++i) {
        add("player_letter", i, 0x29E766, true, 0, {{player, static_cast<uint8_t>(i & 1)}, {Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(i * 8)}});
        add("world_number", i, 0x29E730, true, 0, {{world, static_cast<uint8_t>(i * 2)}, {Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(i * 6)}});
        add("intro_box", i, 0x238036, true, 0, {{world, static_cast<uint8_t>(i * 2)}, {0x1F4A, static_cast<uint8_t>(i == 0 ? 0xAD : 0x90 + i)}, {0x1F4B, static_cast<uint8_t>(0x93 + i)}});
    }
    add("borders", 0, 0x2A8B4B, true, 0, {});
    for (int i = 0; i < 16; ++i) {
        add("tile_animations", i, 0x29BD35, true, 0,
            {{world, static_cast<uint8_t>(i & 7)}, {Ram::Overworld_TileAnimationTimer, static_cast<uint8_t>(i & 4 ? 0x00 : 0x05)},
             {Ram::Global_AnimatedFGTileAnimationFrameIndex, static_cast<uint8_t>(i < 12 ? i % 9 : 0xFF)},
             {Ram::Overworld_Mario_XPosHi, static_cast<uint8_t>(i == 15 ? 3 : 0)}, {0x0599, static_cast<uint8_t>(i & 3)}});
    }
    for (int t = 0; t < 19; ++t) {
        // Every tileset's arm, with the header bytes each arm reads varied.
        add("palettes", t, 0x29C82B, true, 0,
            {{tileset, static_cast<uint8_t>(t)}, {world, static_cast<uint8_t>(t % 8)}, {player, static_cast<uint8_t>(t & 1)},
             {0x0747 + (t & 1), static_cast<uint8_t>(t % 7)}, {0x02BE, static_cast<uint8_t>(t % 5)}, {0x073B, static_cast<uint8_t>(t)},
             {Ram::Level_Layer2BGFromHeader, static_cast<uint8_t>(t == 5 ? 0x0B : t == 6 ? 0x03 : 0)},
             {Ram::Level_Layer2BGPaletteFromHeader, static_cast<uint8_t>(t % 25)},
             {Ram::Level_GraphicsAndPaletteSettingFromHeader, static_cast<uint8_t>(t == 2 ? 0x16 : t * 2)},
             {Ram::Level_BackgroundColorSettingFromHeader, static_cast<uint8_t>(t)}, {0x073D + (t & 1), static_cast<uint8_t>(t % 3 == 0)},
             {0x7E3977 + (t & 1), static_cast<uint8_t>(t == 4 ? 1 : t == 8 ? 3 : 0)}, {0x0047 + (t & 1), static_cast<uint8_t>(t * 15)}});
    }
    // Tileset 2 with graphics setting $16 in worlds 4 and 5, and the map in
    // world 5 on both sides of the $E0 edge.
    add("palettes_b", 0, 0x29C82B, true, 0, {{tileset, 2}, {Ram::Level_GraphicsAndPaletteSettingFromHeader, 0x16}, {world, 3}});
    add("palettes_b", 1, 0x29C82B, true, 0, {{tileset, 2}, {Ram::Level_GraphicsAndPaletteSettingFromHeader, 0x16}, {world, 4}});
    add("palettes_b", 2, 0x29C82B, true, 0, {{tileset, 0}, {world, 4}, {player, 0}, {0x7E3977, 0}, {0x0047, 0xDF}});
    add("palettes_b", 3, 0x29C82B, true, 0, {{tileset, 0}, {world, 4}, {player, 0}, {0x7E3977, 0}, {0x0047, 0xE0}});
    add("palettes_b", 4, 0x29C82B, true, 0, {{tileset, 0x0A}, {world, 2}});
    add("palettes_b", 5, 0x29C82B, true, 0, {{tileset, 0x02}, {world, 7}, {player, 1}, {0x7E3978, 3}});
    // The whole load, from CODE_2080E5 (with the $7FFB00 unpack when $0103
    // is 0) and from CODE_208251, for every world, up to the frame loop: the
    // cartridge side returns at CODE_20843B or CODE_208452, whichever the
    // load reaches. $1503 = 0: the music upload is the SPC700's handshake.
    const std::vector<uint32_t> loopHooks = {0x20843B, 0x208452};
    for (int w = 0; w < 8; ++w) {
        Pokes p = {{world, static_cast<uint8_t>(w)}, {Ram::Global_LoadOverworldMusicBank, 0x00},
                   {0x0103, static_cast<uint8_t>(w & 1)}, {player, static_cast<uint8_t>(w >= 6)},
                   {Ram::Global_TwoPlayerGameFlag, static_cast<uint8_t>(1 + (w >= 6))},
                   {Ram::Global_InitialWorld, static_cast<uint8_t>(w & 2 ? w : 0)},
                   {Ram::Global_FurthestReachedWorld, static_cast<uint8_t>(w & 2 ? w : 1)},
                   {Ram::Overworld_Mario_XPosHi + (w >= 6), static_cast<uint8_t>(w == 7 ? 1 : 0)}};
        for (uint32_t i = 0; i < 0x80; i += 5) p.push_back({0x7FFB3C + i, static_cast<uint8_t>(0x37 * (i + w))});
        s.push_back({std::string("load_2080E5_") + static_cast<char>('0' + w), 0x2080E5, false, 0, p, loopHooks});
    }
    for (int w = 0; w < 8; ++w) {
        s.push_back({std::string("load_208251_") + static_cast<char>('0' + w), 0x208251, false, 0,
                     {{world, static_cast<uint8_t>(w)}, {Ram::Overworld_Mario_XPosHi, static_cast<uint8_t>(w == 7 ? 2 : w == 4)},
                      {Ram::Overworld_CurrentProcess, 0x00}, {Ram::Overworld_ActiveMusicBoxFlag, static_cast<uint8_t>(w == 3)}},
                     loopHooks});
    }
    return s;
}

int RunOracleMap(const std::string& dir, const std::string& romPath) {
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
    // Start past the curtain, Start on the menu (one player), then settle.
    int f = 0;
    for (; f < 700; ++f) {
        const bool start = (f >= 300 && f < 304) || (f >= 500 && f < 504);
        r->Frame(start ? Soup::Input::kStart : 0, false);
    }
    if (r->bus.Read8(Ram::Global_CurrentVBlankRoutinePath) != 0xC0 || r->bus.Read8(0x0103) == 0) {
        std::fprintf(stderr, "the map was not reached (VBlank path $%02X, $0103 = %02X)\n",
                     r->bus.Read8(Ram::Global_CurrentVBlankRoutinePath), r->bus.Read8(0x0103));
        return 1;
    }
    std::vector<Games::SMB3::Game::RegisterWrite> trace;
    int written = 0;
    for (const MapSample& s : MapSamples()) {
        std::vector<uint8_t> wram(0x20000);
        for (uint32_t a = 0; a < 0x20000; ++a) wram[a] = r->bus.Read8(0x7E0000 + a);
        for (auto [a, v] : s.pokes) r->bus.Write8(a, v);
        const std::string sub = dir + "/rt_" + s.name;
        std::string mkSub = "mkdir \"" + sub + "\" 2>nul";
        for (char& c : mkSub) if (c == '/') c = '\\';
        std::system(mkSub.c_str());
        DumpState(*r, sub, "pre_");
        std::vector<uint8_t> io;
        for (uint32_t a = 0x2140; a <= 0x2143; ++a) io.push_back(r->bus.Read8(a));
        for (uint32_t a = 0x4218; a <= 0x421F; ++a) io.push_back(r->bus.Read8(a));
        for (uint32_t a = 0x4300; a <= 0x437F; ++a) io.push_back(r->bus.Read8(a));
        io.insert(io.end(), r->bus.SRAMData(), r->bus.SRAMData() + r->bus.SRAMSize());
        WriteFile(sub + "/io.bin", io.data(), io.size());
        trace.clear();
        g.DebugTraceRegisterWrites(&trace);
        if (!g.DebugCallRoutine(s.address, s.a)) {
            std::fprintf(stderr, "the port has no DebugCallRoutine entry for $%06X\n", s.address);
            return 1;
        }
        g.DebugTraceRegisterWrites(nullptr);
        DumpState(*r, sub, "post_");
        std::ofstream t(sub + "/trace.txt");
        for (const auto& w : trace) {
            char line[16];
            std::snprintf(line, sizeof line, "%04X %02X\n", w.address, w.value);
            t << line;
        }
        char kind[64];
        std::snprintf(kind, sizeof kind, "routine %06X %s A=%02X", s.address, s.rtl ? "rtl" : "rts", s.a);
        std::ofstream k(sub + "/kind.txt");
        k << kind;
        for (uint32_t h : s.hooks) {
            char hk[16];
            std::snprintf(hk, sizeof hk, " %06X", h);
            k << hk;
        }
        k << "\n";
        for (uint32_t a = 0; a < 0x20000; ++a) r->bus.Write8(0x7E0000 + a, wram[a]);
        ++written;
        r->Frame(0, false);
        ++f;
    }
    std::printf("wrote %d routine states to %s\n", written, dir.c_str());
    std::printf("now: py -3.13 Tools/Smb3Probe/oracle_check.py %s\n", dir.c_str());
    return 0;
}

// --- --oracle-levels ------------------------------------------------------------------

// Every level and sublevel (M3 Unit 1's sweep): the map panels in each
// world's tables (CODE_29BF84's: [X-hi starts] [n Y/tileset bytes] [n X
// bytes] [n sprite pointers] [n level pointers]), then each header's first
// six bytes (the level a pipe or door leads to) with the tileset in its
// ninth byte's low nibble. Tilesets 1-14; the map, the minigames and
// Battle Mode are other milestones'.
struct LevelEntry {
    uint32_t level, sprites;
    uint8_t tileset, world;
};

std::vector<LevelEntry> AllLevels(Soup::Bus& bus) {
    auto r8 = [&bus](uint32_t a) { return bus.Read8(a); };
    auto r16 = [&](uint32_t a) { return static_cast<uint32_t>(r8(a) | (r8(a + 1) << 8)); };
    auto r24 = [&](uint32_t a) { return r16(a) | (static_cast<uint32_t>(r8(a + 2)) << 16); };
    auto valid = [](uint32_t p) { return p >= 0x208000 && p < 0x400000 && (p & 0x8000); };
    const uint32_t kY = 0x21D87D, kX = 0x21D88F, kSpr = 0x21D8A1, kLvl = 0x21D8B3;
    std::vector<LevelEntry> todo, out;
    for (uint8_t w = 0; w < 8; ++w) {
        const uint32_t y0 = 0x210000 | r16(kY + 2 * w), x0 = 0x210000 | r16(kX + 2 * w);
        const uint32_t sp = 0x210000 | r16(kSpr + 2 * w), lv = 0x210000 | r16(kLvl + 2 * w);
        for (uint32_t i = 0; i < x0 - y0; ++i) {
            const uint8_t t = r8(y0 + i) & 0x0F;
            const uint32_t level = r24(lv + 3 * i);
            // World 3's panel #41 (row 7, X $18) pairs 3-1's data ($2497EE,
            // a constructed-plain level) with tileset 3: the cartridge's own
            // loader runs off the end of tileset 3's tables on it, so the
            // game never loads it. A dead table entry, left out.
            if (w == 2 && i == 41) continue;
            if (t != 0 && t != 0x0F && valid(level)) todo.push_back({level, r24(sp + 3 * i), t, w});
        }
    }
    std::vector<std::pair<uint32_t, uint8_t>> seen;
    for (size_t k = 0; k < todo.size(); ++k) {
        const LevelEntry e = todo[k];
        if (std::find(seen.begin(), seen.end(), std::make_pair(e.level, e.tileset)) != seen.end()) continue;
        seen.emplace_back(e.level, e.tileset);
        out.push_back(e);
        const uint32_t sub = r24(e.level);
        const uint8_t subT = r8(e.level + 8) & 0x0F;
        if (valid(sub) && subT != 0 && subT <= 0x0E) todo.push_back({sub, r24(e.level + 3), subT, e.world});
    }
    return out;
}

int RunOracleLevels(const std::string& dir, const std::string& romPath, int onlyTileset,
                     const std::vector<LevelEntry>& explicitLevels, bool loadPhase, bool hookBg) {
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
    for (int f = 0; f < 700; ++f) {
        const bool start = (f >= 300 && f < 304) || (f >= 500 && f < 504);
        r->Frame(start ? Soup::Input::kStart : 0, false);
    }
    std::string mk = "mkdir \"" + dir + "\" 2>nul";
    for (char& c : mk) if (c == '/') c = '\\';
    std::system(mk.c_str());
    std::vector<uint8_t> base(0x20000);
    for (uint32_t a = 0; a < 0x20000; ++a) base[a] = r->bus.Read8(0x7E0000 + a);
    const std::vector<LevelEntry> levels = explicitLevels.empty() ? AllLevels(r->bus) : explicitLevels;
    g.DebugSkipBgBuffer(hookBg);
    std::vector<Games::SMB3::Game::RegisterWrite> trace;
    int written = 0, untranslated = 0;
    for (const LevelEntry& e : levels) {
        if (onlyTileset >= 0 && e.tileset != onlyTileset) continue;
        for (uint32_t a = 0; a < 0x20000; ++a) r->bus.Write8(0x7E0000 + a, base[a]);
        auto w = [&r](uint32_t a, uint8_t v) { r->bus.Write8(a, v); };
        // CODE_208691 and CODE_20873C's clears, as the map's exit does them.
        for (uint32_t a : {0x12u, 0x0210u, 0x0211u, 0x13u, 0x0216u, 0x0217u, 0x23u, 0x24u, 0x25u, 0x7E3966u, 0x7E3965u, 0x7E3964u})
            w(a, 0);
        for (uint32_t a = 0x0500; a <= 0x059D; ++a) w(a, 0);
        for (uint32_t a = 0; a < 0x80; ++a) w(Ram::Level_ItemMemoryBits + a, 0);
        for (uint32_t a = 1; a <= 0x80; ++a) w(Ram::Level_Player_XPosHi + a, 0);
        w(Ram::Level_ShakeLayer1YOffset, 0);
        w(Ram::Global_CurrentWorld, e.world);
        w(Ram::Global_TilesetFromHeader, e.tileset);
        w(Ram::Level_LevelDataPtrLo, static_cast<uint8_t>(e.level));
        w(Ram::Level_LevelDataPtrHi, static_cast<uint8_t>(e.level >> 8));
        w(Ram::Level_LevelDataPtrBank, static_cast<uint8_t>(e.level >> 16));
        w(Ram::Level_SpriteDataPtrLo, static_cast<uint8_t>(e.sprites));
        w(Ram::Level_SpriteDataPtrHi, static_cast<uint8_t>(e.sprites >> 8));
        w(Ram::Level_SpriteDataPtrBank, static_cast<uint8_t>(e.sprites >> 16));
        w(0x0414, 0);
        w(0x073D, 0);
        char sub[512];
        std::snprintf(sub, sizeof sub, "%s/rt_level_%06X_t%02d", dir.c_str(), e.level, e.tileset);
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
        // The loader alone ($209C00), or (--load-phase) the whole level load
        // from CODE_208753 up to the iris, which the cartridge side ends at
        // CODE_208A75 / CODE_208BD5 through hooks.
        g.DebugCallRoutine(loadPhase ? 0x208753 : 0x209C00, e.tileset);
        g.DebugTraceRegisterWrites(nullptr);
        DumpState(*r, sub, "post_");
        std::ofstream t(std::string(sub) + "/trace.txt");
        for (const auto& rw : trace) {
            char line[16];
            std::snprintf(line, sizeof line, "%04X %02X\n", rw.address, rw.value);
            t << line;
        }
        // --hook-bg: the Layer 2 background buffer as an immediate RTL on the
        // cartridge side (the states --oracle-bg starts from; the port's
        // buffer must then be skipped too, which --hook-bg also does).
        std::string kind = loadPhase ? "routine 208753 rts 208A75 208BD5" : "routine 209C00 rtl";
        char a[8];
        std::snprintf(a, sizeof a, " A=%02X", e.tileset);
        kind += a;
        if (hookBg) kind += " L:2A8DB6";
        kind += " exact\n";
        std::ofstream(std::string(sub) + "/kind.txt") << kind;
        std::ofstream u(std::string(sub) + "/untranslated.txt");
        if (const char* n = g.DebugLastUntranslated()) {
            u << n << "\n";
            ++untranslated;
        }
        ++written;
    }
    std::printf("wrote %d level states (%d reach an untranslated routine) to %s\n", written, untranslated, dir.c_str());
    std::printf("now: py -3.13 Tools/Smb3Probe/oracle_check.py %s\n", dir.c_str());
    return 0;
}

// --- --oracle-bg ----------------------------------------------------------------------

// M3 Unit 2's states: for each level of a level sweep (--oracle-levels) whose
// cartridge result is cached and whose header names a Layer 2 background,
// that result -- the WRAM the cartridge's own loader leaves, with the
// background buffer hooked out -- becomes the state SMB3_BufferBGTilemap_Main
// ($2A8DB6) runs from, on both sides.
int RunOracleBg(const std::string& dir, const std::string& romPath, const std::string& from) {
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
    // The level sweep's state names, from its directory listing.
    std::vector<std::string> names;
    {
        const std::string list = dir + "/levels.txt";
        std::string paths = "\"" + from + "\" > \"" + list + "\"";
        for (char& c : paths) if (c == '/') c = '\\';
        std::system(("dir /b " + paths).c_str());
        std::ifstream in(list);
        for (std::string n; std::getline(in, n);) {
            if (!n.empty() && n.back() == '\r') n.pop_back();
            if (n.rfind("rt_level_", 0) == 0) names.push_back(n);
        }
    }
    std::vector<Games::SMB3::Game::RegisterWrite> trace;
    int written = 0, untranslated = 0;
    for (const std::string& n : names) {
        std::ifstream cw(from + "/" + n + "/cart_wram.bin", std::ios::binary);
        std::vector<uint8_t> wram((std::istreambuf_iterator<char>(cw)), std::istreambuf_iterator<char>());
        if (wram.size() != 0x20000 || wram[Ram::Level_Layer2BGFromHeader] == 0) continue;
        for (uint32_t a = 0; a < 0x20000; ++a) r->bus.Write8(0x7E0000 + a, wram[a]);
        const std::string sub = dir + "/rt_bg_" + n.substr(9);
        std::string mkSub = "mkdir \"" + sub + "\" 2>nul";
        for (char& c : mkSub) if (c == '/') c = '\\';
        std::system(mkSub.c_str());
        DumpState(*r, sub, "pre_");
        std::vector<uint8_t> io;
        for (uint32_t a = 0x2140; a <= 0x2143; ++a) io.push_back(r->bus.Read8(a));
        for (uint32_t a = 0x4218; a <= 0x421F; ++a) io.push_back(r->bus.Read8(a));
        for (uint32_t a = 0x4300; a <= 0x437F; ++a) io.push_back(r->bus.Read8(a));
        io.insert(io.end(), r->bus.SRAMData(), r->bus.SRAMData() + r->bus.SRAMSize());
        WriteFile(sub + "/io.bin", io.data(), io.size());
        const uint8_t bg = wram[Ram::Level_Layer2BGFromHeader];
        trace.clear();
        g.DebugTraceRegisterWrites(&trace);
        g.DebugCallRoutine(0x2A8DB6, bg);
        g.DebugTraceRegisterWrites(nullptr);
        DumpState(*r, sub, "post_");
        std::ofstream t(sub + "/trace.txt");
        for (const auto& rw : trace) {
            char line[16];
            std::snprintf(line, sizeof line, "%04X %02X\n", rw.address, rw.value);
            t << line;
        }
        std::ofstream(sub + "/kind.txt") << "routine 2A8DB6 rtl A=" << std::hex << int(bg) << " exact\n";
        std::ofstream u(sub + "/untranslated.txt");
        if (const char* un = g.DebugLastUntranslated()) {
            u << un << "\n";
            ++untranslated;
        }
        ++written;
    }
    std::printf("wrote %d background states (%d reach an untranslated routine) to %s\n", written, untranslated, dir.c_str());
    std::printf("now: py -3.13 Tools/Smb3Probe/oracle_check.py %s\n", dir.c_str());
    return 0;
}

// --- --oracle-setup -------------------------------------------------------------------

// M3 Unit 3's register-level leaves (LevelSetup.h). Three sources of states:
//  - the map's own state (the title driven into world 1's map), with pokes:
//    the iris, CODE_29BF84 on every panel of every world, the loading
//    letters and the spade host;
//  - a level sweep's cached cartridge results (--from-levels): each level's
//    WRAM after the loader, running the Layer 3 setup its header selects;
//  - a BG sweep's (--from-bg): each level's WRAM after the background
//    buffer, running CODE_2AB48E.
int RunOracleSetup(const std::string& dir, const std::string& romPath, const std::string& fromLevels,
                   const std::string& fromBg) {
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
    for (int f = 0; f < 700; ++f) {
        const bool start = (f >= 300 && f < 304) || (f >= 500 && f < 504);
        r->Frame(start ? Soup::Input::kStart : 0, false);
    }
    std::string mk = "mkdir \"" + dir + "\" 2>nul";
    for (char& c : mk) if (c == '/') c = '\\';
    std::system(mk.c_str());
    std::vector<uint8_t> base(0x20000);
    for (uint32_t a = 0; a < 0x20000; ++a) base[a] = r->bus.Read8(0x7E0000 + a);
    auto setWram = [&r](const std::vector<uint8_t>& w) {
        for (uint32_t a = 0; a < 0x20000; ++a) r->bus.Write8(0x7E0000 + a, w[a]);
    };
    std::vector<Games::SMB3::Game::RegisterWrite> trace;
    int written = 0, untranslated = 0;
    auto emit = [&](const std::string& name, uint32_t address, uint8_t a) {
        const std::string sub = dir + "/rt_" + name;
        std::string mkSub = "mkdir \"" + sub + "\" 2>nul";
        for (char& c : mkSub) if (c == '/') c = '\\';
        std::system(mkSub.c_str());
        DumpState(*r, sub, "pre_");
        std::vector<uint8_t> io;
        for (uint32_t x = 0x2140; x <= 0x2143; ++x) io.push_back(r->bus.Read8(x));
        for (uint32_t x = 0x4218; x <= 0x421F; ++x) io.push_back(r->bus.Read8(x));
        for (uint32_t x = 0x4300; x <= 0x437F; ++x) io.push_back(r->bus.Read8(x));
        io.insert(io.end(), r->bus.SRAMData(), r->bus.SRAMData() + r->bus.SRAMSize());
        WriteFile(sub + "/io.bin", io.data(), io.size());
        trace.clear();
        g.DebugTraceRegisterWrites(&trace);
        g.DebugCallRoutine(address, a);
        g.DebugTraceRegisterWrites(nullptr);
        DumpState(*r, sub, "post_");
        std::ofstream t(sub + "/trace.txt");
        for (const auto& rw : trace) {
            char line[16];
            std::snprintf(line, sizeof line, "%04X %02X\n", rw.address, rw.value);
            t << line;
        }
        char kind[64];
        std::snprintf(kind, sizeof kind, "routine %06X rtl A=%02X exact\n", address, a);
        std::ofstream(sub + "/kind.txt") << kind;
        std::ofstream u(sub + "/untranslated.txt");
        if (const char* un = g.DebugLastUntranslated()) {
            u << un << "\n";
            ++untranslated;
        }
        ++written;
    };
    auto w8 = [&r](uint32_t a, uint8_t v) { r->bus.Write8(a, v); };
    char name[96];

    // The iris: its setup for each mode ($0291) and player, then steps of
    // its window table across radii, modes, centres and scrolls.
    for (int mode = 1; mode <= 4; ++mode) {
        for (int p = 0; p < 2; ++p) {
            setWram(base);
            w8(0x0291, static_cast<uint8_t>(mode));
            w8(Ram::Level_Player_CurrentCharacter, static_cast<uint8_t>(p));
            w8(Ram::Overworld_Mario_YPosLo + p, static_cast<uint8_t>(0x20 + 0x10 * mode));
            w8(Ram::Overworld_Mario_XPosLo + p, static_cast<uint8_t>(0xF0 - 0x20 * mode));
            w8(Ram::Overworld_Mario_XPosHi + p, static_cast<uint8_t>(mode & 1));
            std::snprintf(name, sizeof name, "iris_init_m%d_p%d", mode, p);
            emit(name, 0x2AF9A9, 0);
        }
    }
    const uint8_t radii[] = {0x00, 0x08, 0x30, 0x80, 0xE8, 0xF0, 0xF8};
    const uint8_t layer3[] = {0x00, 0x01, 0x03, 0x05, 0x09, 0x0F, 0x02};
    int k = 0;
    for (int mode = 1; mode <= 4; ++mode) {
        for (uint8_t radius : radii) {
            setWram(base);
            w8(0x0291, static_cast<uint8_t>(mode));
            w8(0x0281, radius);
            w8(0x0282, 0);
            w8(0x028B, static_cast<uint8_t>(k & 1));
            w8(0x0294, static_cast<uint8_t>(0x40 + 0x13 * k));
            w8(0x0295, static_cast<uint8_t>(0x80 + 0x29 * k));
            w8(0x0296, static_cast<uint8_t>((k >> 1) & 1));
            w8(0x0210, static_cast<uint8_t>((k % 3) * 0x40));
            w8(0x0211, static_cast<uint8_t>(k & 1));
            w8(Ram::Level_Layer3BGFromHeader, layer3[k % 7]);
            std::snprintf(name, sizeof name, "iris_step_%02d", k++);
            emit(name, 0x2AFA63, 0);
        }
    }

    // CODE_29BF84 on every panel of every world (the player placed on it),
    // then the $073D (a return to the level) and entered-sprite arms.
    {
        auto r8 = [&r](uint32_t a) { return r->bus.Read8(a); };
        auto r16 = [&](uint32_t a) { return static_cast<uint32_t>(r8(a) | (r8(a + 1) << 8)); };
        const uint32_t kY = 0x21D87D, kX = 0x21D88F;
        int n = 0;
        for (uint8_t w = 0; w < 9; ++w) {
            const uint32_t y0 = 0x210000 | r16(kY + 2 * w), x0 = 0x210000 | r16(kX + 2 * w);
            for (uint32_t i = 0; i < x0 - y0; ++i) {
                const uint8_t yt = r8(y0 + i), xl = r8(x0 + i);
                for (int variant = 0; variant < ((i % 7 == 0) ? 3 : 1); ++variant) {
                    setWram(base);
                    w8(Ram::Global_CurrentWorld, w);
                    w8(Ram::Level_Player_CurrentCharacter, 0);
                    w8(Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(yt & 0xF0));
                    w8(Ram::Overworld_Mario_XPosHi, static_cast<uint8_t>(xl >> 4));
                    w8(Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>((xl & 0x0F) << 4));
                    w8(0x073D, variant == 1 ? 1 : 0);
                    w8(Ram::Overworld_OWSprIDBeingEntered, variant == 2 ? static_cast<uint8_t>(1 + (i % 8)) : 0);
                    std::snprintf(name, sizeof name, "lookup_w%d_%03u_v%d", w + 1, i, variant);
                    emit(name, 0x29BF84, 0);
                    ++n;
                }
            }
        }
    }

    // The loading letters, and the spade game's host.
    for (int i = 0; i < 4; ++i) {
        setWram(base);
        w8(Ram::Level_Player_CurrentCharacter, static_cast<uint8_t>(i & 1));
        w8(Ram::Overworld_Load2PlayerBattleFlag, static_cast<uint8_t>(i & 2));
        w8(Ram::Global_CurrentlyProcessedMap16TileLo, i == 3 ? 0xBC : 0x00);
        std::snprintf(name, sizeof name, "loading_letters_%d", i);
        emit(name, 0x2A82EA, 0);
    }
    for (int i = 0; i < 5; ++i) {
        setWram(base);
        w8(Ram::Level_GraphicsAndPaletteSettingFromHeader, i < 4 ? 0x0F : 0x01);
        w8(0x1034, static_cast<uint8_t>(i & 3));
        std::snprintf(name, sizeof name, "spade_host_%d", i);
        emit(name, 0x239344, 0);
    }
    setWram(base);
    emit("2A841C", 0x2A841C, 0);

    // A sweep directory's state names.
    auto listDir = [&dir](const std::string& from) {
        std::vector<std::string> names;
        const std::string list = dir + "/list.txt";
        std::string paths = "\"" + from + "\" > \"" + list + "\"";
        for (char& c : paths) if (c == '/') c = '\\';
        std::system(("dir /b " + paths).c_str());
        std::ifstream in(list);
        for (std::string n; std::getline(in, n);) {
            if (!n.empty() && n.back() == '\r') n.pop_back();
            if (n.rfind("rt_", 0) == 0) names.push_back(n);
        }
        return names;
    };
    auto readWram = [](const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };

    // The Layer 3 setup each level's header selects (CODE_20887D's chain),
    // with the level's own pointer as the previous level (CODE_22E134 picks
    // a water line by it).
    if (!fromLevels.empty()) {
        for (const std::string& n : listDir(fromLevels)) {
            std::vector<uint8_t> w = readWram(fromLevels + "/" + n + "/cart_wram.bin");
            if (w.size() != 0x20000) continue;
            const uint8_t l3 = w[Ram::Level_Layer3BGFromHeader];
            uint32_t routine = 0;
            switch (l3) {
                case 0x01: case 0x07: routine = 0x22E134; break;
                case 0x06: routine = 0x22E499; break;
                case 0x05: routine = 0x22E483; break;
                case 0x02: routine = 0x22E2E4; break;
                case 0x0E: routine = 0x22E5AC; break;
                case 0x09: routine = 0x22E4D1; break;
                case 0x0F: routine = 0x22E64D; break;
                case 0x0A: routine = 0x22E3E5; break;
                case 0x0B: routine = 0x22E4F5; break;
                case 0x0D: routine = 0x22E518; break;
                case 0x08: routine = 0x22E4B1; break;
                case 0x03: case 0x04: routine = 0x22E338; break;
                default: break;
            }
            if (routine == 0) continue;
            const uint32_t level = std::strtoul(n.substr(9, 6).c_str(), nullptr, 16);
            w[Ram::Level_PreviousLevelDataLo] = static_cast<uint8_t>(level);
            w[Ram::Level_PreviousLevelDataHi] = static_cast<uint8_t>(level >> 8);
            w[Ram::Level_PreviousLevelDataBank] = static_cast<uint8_t>(level >> 16);
            setWram(w);
            std::snprintf(name, sizeof name, "layer3_%06X_%s", routine, n.substr(9).c_str());
            emit(name, routine, l3);
        }
    }
    // CODE_2AB48E after the background buffer, and on a few levels without one.
    if (!fromBg.empty()) {
        for (const std::string& n : listDir(fromBg)) {
            std::vector<uint8_t> w = readWram(fromBg + "/" + n + "/cart_wram.bin");
            if (w.size() != 0x20000) continue;
            setWram(w);
            std::snprintf(name, sizeof name, "bg_init_%s", n.substr(6).c_str());
            emit(name, 0x2AB48E, 0);
        }
    }
    std::printf("wrote %d setup states (%d reach an untranslated routine) to %s\n", written, untranslated, dir.c_str());
    std::printf("now: py -3.13 Tools/Smb3Probe/oracle_check.py %s\n", dir.c_str());
    return 0;
}

// --- --oracle-loop ---------------------------------------------------------------------

// M3 Unit 3's level-loop leaves, from each level's state after the load
// (a --load-phase sweep's cached cartridge results): the tile animations
// (both kinds) across their frames and sets, the column queue across
// scroll positions, and the sprite list's buffer.
int RunOracleLoop(const std::string& dir, const std::string& romPath, const std::string& from) {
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
    std::vector<std::string> names;
    {
        const std::string list = dir + "/list.txt";
        std::string paths = "\"" + from + "\" > \"" + list + "\"";
        for (char& c : paths) if (c == '/') c = '\\';
        std::system(("dir /b " + paths).c_str());
        std::ifstream in(list);
        for (std::string n; std::getline(in, n);) {
            if (!n.empty() && n.back() == '\r') n.pop_back();
            if (n.rfind("rt_level_", 0) == 0) names.push_back(n);
        }
    }
    std::vector<Games::SMB3::Game::RegisterWrite> trace;
    int written = 0, untranslated = 0;
    auto emit = [&](const std::string& name, uint32_t address, bool rtl) {
        const std::string sub = dir + "/rt_" + name;
        std::string mkSub = "mkdir \"" + sub + "\" 2>nul";
        for (char& c : mkSub) if (c == '/') c = '\\';
        std::system(mkSub.c_str());
        DumpState(*r, sub, "pre_");
        std::vector<uint8_t> io;
        for (uint32_t x = 0x2140; x <= 0x2143; ++x) io.push_back(r->bus.Read8(x));
        for (uint32_t x = 0x4218; x <= 0x421F; ++x) io.push_back(r->bus.Read8(x));
        for (uint32_t x = 0x4300; x <= 0x437F; ++x) io.push_back(r->bus.Read8(x));
        io.insert(io.end(), r->bus.SRAMData(), r->bus.SRAMData() + r->bus.SRAMSize());
        WriteFile(sub + "/io.bin", io.data(), io.size());
        trace.clear();
        g.DebugTraceRegisterWrites(&trace);
        g.DebugCallRoutine(address, 0);
        g.DebugTraceRegisterWrites(nullptr);
        DumpState(*r, sub, "post_");
        std::ofstream t(sub + "/trace.txt");
        for (const auto& rw : trace) {
            char line[16];
            std::snprintf(line, sizeof line, "%04X %02X\n", rw.address, rw.value);
            t << line;
        }
        char kind[64];
        std::snprintf(kind, sizeof kind, "routine %06X %s A=00\n", address, rtl ? "rtl" : "rts");
        std::ofstream(sub + "/kind.txt") << kind;
        std::ofstream u(sub + "/untranslated.txt");
        if (const char* un = g.DebugLastUntranslated()) {
            u << un << "\n";
            ++untranslated;
        }
        ++written;
    };
    int k = 0;
    char name[96];
    for (const std::string& n : names) {
        std::ifstream cw(from + "/" + n + "/cart_wram.bin", std::ios::binary);
        std::vector<uint8_t> w((std::istreambuf_iterator<char>(cw)), std::istreambuf_iterator<char>());
        if (w.size() != 0x20000) continue;
        auto load = [&r, &w]() {
            for (uint32_t a = 0; a < 0x20000; ++a) r->bus.Write8(0x7E0000 + a, w[a]);
        };
        const std::string id = n.substr(9);
        // Tile animations: frames 0-8 and $FF, over the sets $0245/$0246 name.
        load();
        r->bus.Write8(Ram::Global_AnimatedFGTileAnimationFrameIndex, static_cast<uint8_t>(k % 10 == 9 ? 0xFF : k % 10));
        r->bus.Write8(0x0245, static_cast<uint8_t>(k % 5));
        std::snprintf(name, sizeof name, "anim_%s", id.c_str());
        emit(name, 0x20A07B, false);
        load();
        r->bus.Write8(Ram::Global_AnimatedFGTileAnimationFrameIndex, static_cast<uint8_t>(k % 6));
        r->bus.Write8(0x0246, static_cast<uint8_t>(k % 3));
        std::snprintf(name, sizeof name, "tank_%s", id.c_str());
        emit(name, 0x20A0C6, false);
        // The column queue: a scroll 8-24 pixels on from the load's.
        load();
        const uint8_t s = static_cast<uint8_t>(r->bus.Read8(0x0210) + 8 + 8 * (k % 3));
        r->bus.Write8(0x0210, s);
        r->bus.Write8(0x0216, static_cast<uint8_t>(r->bus.Read8(0x0216) + 8 + 8 * (k % 3)));
        r->bus.Write8(0x0612, static_cast<uint8_t>(k & 1));
        std::snprintf(name, sizeof name, "columns_%s", id.c_str());
        emit(name, 0x209D5A, true);
        load();
        std::snprintf(name, sizeof name, "sprites_%s", id.c_str());
        emit(name, 0x29EB42, true);
        ++k;
    }
    std::printf("wrote %d loop states (%d reach an untranslated routine) to %s\n", written, untranslated, dir.c_str());
    std::printf("now: py -3.13 Tools/Smb3Probe/oracle_check.py %s\n", dir.c_str());
    return 0;
}

// --- --trace -----------------------------------------------------------------------

struct ScriptLine {
    int from, to;
    uint16_t buttons;
};

// The built-in physics script: walk, run, a short and a full jump, a skid,
// a duck, a running jump, and standing still (t is from the engine's first
// frame).
std::vector<ScriptLine> DefaultTraceScript() {
    return {{10, 60, Soup::Input::kRight},
            {60, 120, static_cast<uint16_t>(Soup::Input::kRight | Soup::Input::kY)},
            {80, 86, Soup::Input::kB},
            {100, 130, Soup::Input::kB},
            {130, 150, Soup::Input::kLeft},
            {150, 170, Soup::Input::kDown},
            {170, 230, static_cast<uint16_t>(Soup::Input::kRight | Soup::Input::kY)},
            {200, 222, Soup::Input::kB},
            {240, 250, Soup::Input::kLeft}};
}

// The default columns: position (screen, pixel, subpixel -- the player is
// slot 0 of the $074E/$0760 tables NorSpr_SubXPos/SubYPos index from 1),
// on-screen position, speed, power-up, pose, facing, death, the camera,
// the P-meter and the player flags the physics sets.
const char* kDefaultTraceCols =
    "0015,0017,0018,0043,005E,074E,0055,0070,0760,0079,0082,008B,009D,00A6,00BA,00BB,00BC,00BD,00BF,"
    "0210,0211,0216,0413,0545,054F,0556,056E,056F,0574,0575";

// --sprite-cols: the eight normal sprite slots, each as status ($0661),
// ID ($0671), X high/low ($44/$5F), Y high/low ($56/$71) and X/Y speed
// ($8C/$9E) -- the order smb3_player_probe.lua prints them in.
std::string SpriteTraceCols() {
    std::string cols;
    const uint32_t bases[] = {0x0661, 0x0671, 0x0044, 0x005F, 0x0056, 0x0071, 0x008C, 0x009E};
    for (int slot = 0; slot < 8; ++slot) {
        for (uint32_t base : bases) {
            char c[8];
            std::snprintf(c, sizeof c, ",%04X", base + static_cast<uint32_t>(slot));
            cols += c;
        }
    }
    return cols;
}

// --panel-ab N: the level-source A/B (docs/EDITOR_PLAN.md §2, E0). Two rigs
// side by side, fed the same pads: A faithful, B with its levels from
// somewhere else. Every level of the randomizer's catalogue
// (Randomizer::Levels(3), all eight worlds) is entered the way a player
// enters it -- game select into its world, Mario put on its panel, A -- and
// played N frames holding Right and B with a jump every 48, sprites live.
// After every frame of both, WRAM, VRAM, CGRAM and OAM are compared byte for
// byte; the first difference B's source cannot explain is reported with its
// address and both values, and that level stops (both rigs restart from
// power-on). A panel no position entry reaches (a map sprite's own level:
// the airships) is "not entered" on both sides. B is one of:
//
//  (default)        relocated: banks $20-$2F copied $40 up (gRelocateLevels).
//                   A byte may differ only in the four pointer banks ($2D,
//                   $33, $023C, $1EBD) or as a copy of one elsewhere -- a
//                   relocated bank ($20-$2F) on A's side and the same bank
//                   $40 up on B's.
//    --blank        the control: the copy left $FF, so B must fail on the
//                   levels it enters (exit 0 when it does).
//    --no-identity  the identity control: B without Options::levelIdentity,
//                   so exactly the levels SMB3 recognises by address
//                   (CODE_22E134's water) should differ.
//  --pack DIR       B plays a content pack (Packs/Runtime.h) laid out by the
//                   pack layout, so every byte of the four pointers may
//                   differ, and a byte elsewhere may differ when on each side
//                   it is one of that side's pointer bytes (a copy of one).
//  --vanilla-pack   the pack is SMB3's own levels, recorded from A's picks in
//                   a first pass (level bytes from the pick to the bank's end
//                   or 8 KB, the sprite list to its $FF, each answering as
//                   its original address); --save-pack DIR keeps it, and
//                   --tamper changes every level's screen count, the pack
//                   mode's control (B must fail).
struct PanelAbOptions {
    int frames = 60;
    bool blank = false;
    bool noIdentity = false;
    std::string packDir;
    bool vanillaPack = false;
    std::string savePack;
    bool tamper = false;
    bool PackMode() const { return vanillaPack || !packDir.empty(); }
};

// Enter catalogue panel `level` on the rigs `step` drives: game select into
// its world, Mario put on the panel, A. Returns "", or why not.
std::string EnterPanel(const Randomizer::LevelEntry& level, const std::function<bool(uint16_t)>& step,
                       const std::function<void(uint32_t, uint8_t)>& poke, const std::function<uint8_t(uint32_t)>& w8,
                       const std::function<void(uint8_t)>& launch, bool& ok) {
    namespace Ram = Games::SMB3::Ram;
    const uint8_t world = static_cast<uint8_t>(level.id >> 12);
    const uint8_t row = static_cast<uint8_t>((level.id >> 8) & 0x0F), column = static_cast<uint8_t>(level.id & 0xFF);
    poke(0x70000E, 0x00);
    launch(world);
    ok = true;
    for (int f = 0; f < 2400 && ok && w8(0x0103) == 0; ++f) ok = step((f % 40) < 3 ? Soup::Input::kStart : 0);
    for (int f = 0; f < 900 && ok && w8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) ok = step(0);
    if (!ok) return "";
    if (w8(Ram::Overworld_CurrentProcess) != 0x0D || w8(Ram::Global_CurrentWorld) != world) return "never reached its map";
    poke(0x7E0000u | Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>(column << 4));
    poke(0x7E0000u | Ram::Overworld_Mario_XPosHi, static_cast<uint8_t>(column >> 4));
    poke(0x7E0000u | Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(row << 4));
    ok = step(0);
    poke(0xB9, 0x00); // the level engine sets it on placing the player
    for (int f = 0; f < 600 && ok && w8(0xB9) == 0; ++f) ok = step(f < 4 ? Soup::Input::kA : 0);
    if (ok && w8(0xB9) == 0) return "not entered";
    return "";
}

// The first pass of --vanilla-pack: the cartridge's own pick for every
// catalogue panel, recorded on one faithful rig, as a pack.
std::optional<Packs::Pack> RecordVanillaSmb3Pack(bool tamper) {
    auto r = std::make_unique<Rig>();
    std::map<uint16_t, Games::Smb3LevelPointers> picks;
    r->levelSource = [&picks](const Games::Smb3LevelQuery& q, Games::Smb3LevelPointers& p) {
        if (q.mapSprite != 0x02 && (q.mapSprite < 0x09 || q.mapSprite > 0x0C)) picks[q.panel] = p;
    };
    if (!r->Boot()) return std::nullopt;
    for (const Randomizer::LevelEntry& level : Randomizer::Levels(3)) {
        bool ok = true;
        EnterPanel(
            level, [&](uint16_t pad) { r->Frame(pad, false); return true; },
            [&](uint32_t a, uint8_t v) { r->bus.Write8(a, v); },
            [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); },
            [&](uint8_t world) { r->cart->DebugLaunchFromGameSelect(0x08, world, 0x00); }, ok);
    }
    Packs::Pack pack;
    pack.id = "vanilla-smb3";
    pack.name = tamper ? "SMB3's own levels, tampered" : "SMB3's own levels";
    pack.author = "Smb3Probe --panel-ab --vanilla-pack";
    for (const auto& [panel, p] : picks) {
        Packs::Level level;
        char name[16];
        std::snprintf(name, sizeof name, "smb3 %04X", panel);
        level.name = name;
        level.game = Packs::Game::Smb3;
        level.smb3Tileset = p.tileset;
        Packs::Smb3Area area;
        const size_t length = Packs::Smb3LevelLength(r->bus, p.level, p.tileset); // to its $FF (Packs/Smb3Area.h)
        for (uint32_t k = p.level; k < p.level + length; ++k) area.level.push_back(r->bus.Read8(k));
        // (A Toad house's sprite pointer is its chest: no list, Pack.h's chest.)
        const size_t sprites = p.tileset == 0x07 ? 0 : Packs::Smb3SpriteListLength(r->bus, p.sprites);
        for (size_t k = 0; k < sprites; ++k) area.sprites.push_back(r->bus.Read8(p.sprites + static_cast<uint32_t>(k)));
        if (p.tileset == 0x07) area.chest = p.sprites;
        area.identity = p.level; // the address-keyed checks see the original
        if (tamper) area.level[6] ^= 0x01;
        level.smb3Areas.push_back(std::move(area));
        pack.levels.push_back(std::move(level));
        pack.slots.push_back({Packs::Game::Smb3, panel, name});
    }
    return pack;
}

int RunPanelAb(const PanelAbOptions& o) {
    namespace Ram = Games::SMB3::Ram;
    std::optional<Packs::Pack> pack;
    if (o.vanillaPack) {
        pack = RecordVanillaSmb3Pack(o.tamper);
        if (!pack) return 1;
        std::printf("recorded the cartridge's picks for %zu panels\n", pack->levels.size());
        std::string error;
        if (!o.savePack.empty() && !Packs::Save(*pack, o.savePack, error)) {
            std::fprintf(stderr, "--save-pack: %s\n", error.c_str());
            return 1;
        }
    } else if (!o.packDir.empty()) {
        std::string error;
        pack = Packs::Load(o.packDir, error);
        if (!pack) {
            std::fprintf(stderr, "--pack %s: %s\n", o.packDir.c_str(), error.c_str());
            return 1;
        }
    }
    std::unique_ptr<Rig> a, b;
    std::shared_ptr<const Packs::Installed> installed;
    int movedLoads = 0;
    std::string installError;
    // Both rigs from power-on: at the start, and after a level that differed
    // (so one failure does not carry into the next level's comparison).
    auto fresh = [&]() {
        if (b) movedLoads += pack ? (installed ? installed->Uses() : 0) : b->relocated;
        a = std::make_unique<Rig>();
        b = std::make_unique<Rig>();
        a->relocate = false;
        if (pack) {
            b->relocate = false;
            b->beforeCart = [&](Rig& r) {
                installed = Packs::Installed::Install(*pack, r.bus, installError);
                if (!installed) return;
                r.levelSource = installed->Smb3Source();
                r.levelIdentity = installed->Smb3Identity();
            };
        } else {
            b->relocate = true;
            b->relocateBlank = o.blank;
            b->relocateIdentity = !o.noIdentity;
        }
        const bool booted = a->Boot() && b->Boot();
        if (pack && !installed) std::fprintf(stderr, "the pack does not install: %s\n", installError.c_str());
        return booted && (!pack || installed);
    };
    if (!fresh()) return 1;
    const uint32_t pointerBanks[] = {Ram::Level_LevelDataPtrBank, Ram::Level_SpriteDataPtrBank,
                                     Ram::Level_PreviousSpriteDataBank, Ram::Level_PreviousLevelDataBank};
    const uint32_t pointerBytes[] = {Ram::Level_LevelDataPtrLo,         Ram::Level_LevelDataPtrLo + 1,
                                     Ram::Level_LevelDataPtrBank,       Ram::Level_SpriteDataPtrLo,
                                     Ram::Level_SpriteDataPtrLo + 1,    Ram::Level_SpriteDataPtrBank,
                                     Ram::Level_PreviousSpriteDataLo,   Ram::Level_PreviousSpriteDataLo + 1,
                                     Ram::Level_PreviousSpriteDataBank, Ram::Level_PreviousLevelDataLo,
                                     Ram::Level_PreviousLevelDataLo + 1, Ram::Level_PreviousLevelDataBank};
    auto isPointer = [&](uint32_t k) {
        if (pack) return std::find(std::begin(pointerBytes), std::end(pointerBytes), k) != std::end(pointerBytes);
        return std::find(std::begin(pointerBanks), std::end(pointerBanks), k) != std::end(pointerBanks);
    };
    auto holdsPointerByte = [&](Rig& r, uint8_t v) {
        for (uint32_t k : pointerBytes) {
            if (r.bus.Read8(0x7E0000u + k) == v) return true;
        }
        return false;
    };
    // Both rigs, one frame. False: a difference B's source cannot explain.
    std::set<std::string> copies; // where a pointer's copy was seen, this level
    std::string failure;
    auto step = [&](uint16_t pad) {
        a->Frame(pad, false);
        b->Frame(pad, false);
        auto compare = [&](const char* what, uint32_t size, auto&& byteA, auto&& byteB, bool wram) {
            for (uint32_t k = 0; k < size; ++k) {
                const uint8_t x = byteA(k), y = byteB(k);
                if (x == y) continue;
                if (wram && isPointer(k)) continue;
                char where[48];
                std::snprintf(where, sizeof where, "%s $%05X", what, static_cast<unsigned>(k));
                const bool copy = pack ? holdsPointerByte(*a, x) && holdsPointerByte(*b, y)
                                       : x >= 0x20 && x <= 0x2F && y == x + 0x40;
                if (copy) {
                    copies.insert(where);
                    continue;
                }
                char text[96];
                std::snprintf(text, sizeof text, "%s: $%02X faithful, $%02X B", where, x, y);
                failure = text;
                return false;
            }
            return true;
        };
        return compare("WRAM", 0x20000, [&](uint32_t k) { return a->bus.Read8(0x7E0000u + k); },
                       [&](uint32_t k) { return b->bus.Read8(0x7E0000u + k); }, true) &&
               compare("VRAM", 0x10000, [&](uint32_t k) { return a->ppu.DebugVRAM()[k]; },
                       [&](uint32_t k) { return b->ppu.DebugVRAM()[k]; }, false) &&
               compare("CGRAM", 512, [&](uint32_t k) { return a->ppu.DebugCGRAM()[k]; },
                       [&](uint32_t k) { return b->ppu.DebugCGRAM()[k]; }, false) &&
               compare("OAM", 544, [&](uint32_t k) { return a->ppu.DebugOAM()[k]; },
                       [&](uint32_t k) { return b->ppu.DebugOAM()[k]; }, false);
    };
    int entered = 0, identical = 0, failed = 0;
    for (const Randomizer::LevelEntry& level : Randomizer::Levels(3)) {
        const uint8_t world = static_cast<uint8_t>(level.id >> 12);
        copies.clear();
        failure.clear();
        bool ok = true;
        const std::string why = EnterPanel(
            level, step,
            [&](uint32_t address, uint8_t value) {
                a->bus.Write8(address, value);
                b->bus.Write8(address, value);
            },
            [&](uint32_t address) { return a->bus.Read8(0x7E0000u | (address & 0xFFFF)); },
            [&](uint8_t w) {
                a->cart->DebugLaunchFromGameSelect(0x08, w, 0x00);
                b->cart->DebugLaunchFromGameSelect(0x08, w, 0x00);
            },
            ok);
        for (int t = 0; t < o.frames && ok && why.empty(); ++t) {
            uint16_t pad = Soup::Input::kRight | Soup::Input::kB;
            if (t % 48 < 12) pad |= Soup::Input::kA;
            ok = step(pad);
        }
        if (!ok) {
            ++failed;
            ++entered;
            std::printf("PANEL %04X world %u: DIFFERS -- %s\n", level.id, world + 1, failure.c_str());
            if (!fresh()) return 1;
            continue;
        }
        if (!why.empty()) {
            std::printf("PANEL %04X world %u: %s\n", level.id, world + 1, why.c_str());
            continue;
        }
        ++entered;
        ++identical;
        std::string list;
        for (const std::string& c : copies) list += (list.empty() ? "" : ", ") + c;
        std::printf("PANEL %04X world %u: IDENTICAL%s%s\n", level.id, world + 1,
                    copies.empty() ? "" : " -- pointer copies at ", list.c_str());
    }
    movedLoads += pack ? (installed ? installed->Uses() : 0) : b->relocated;
    std::printf("PANEL-AB %d of %d entered levels identical (%zu in the catalogue), %d differ; "
                "B's source moved %d level loads\n",
                identical, entered, Randomizer::Levels(3).size(), failed, movedLoads);
    if (o.blank || o.tamper) {
        const bool proved = entered > 0 && failed == entered;
        std::printf("control: %s\n", proved ? "every entered level differs -- the game reads B's levels"
                                             : "FAILED -- a level played the same from a changed copy");
        return proved ? 0 : 1;
    }
    return (failed == 0 && entered > 0 && movedLoads > 0) ? 0 : 1;
}

// --map-ab N: the overlay A/B (docs/EDITOR_PLAN.md §11, E2 step 3). Two
// rigs side by side, fed the same pads: A faithful, B playing every world as
// a pack map -- the cartridge's own, read off it (Packs::Smb3VanillaMap) and
// laid into its slot at the back of each block's room (Packs::BuildMapOverlay),
// so every pointer the map engine follows leads somewhere else. Every
// catalogue level is entered as --panel-ab enters it (game select into its
// world, a new game on its map -- B's starts on that world's pack map --
// Mario on the panel, A) and played N frames. After every frame WRAM, VRAM,
// CGRAM and OAM are compared byte for byte. A byte may differ only in the
// scratch bytes $00-$0F, and only when on each side it is (or is one more
// than: the panel scan steps a pointer's high byte) a byte of that side's
// own map-table pointers. --tamper changes one tile of every map's layout,
// the control: B must differ on every world it enters.
int RunMapAb(int frames, bool tamper) {
    namespace Ram = Games::SMB3::Ram;
    auto overlays = std::make_shared<std::vector<Games::Smb3MapOverlay>>();
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        const Packs::PanelResolver vanilla = Packs::VanillaPanels(scratch.bus);
        for (uint8_t world = 0; world < 9; ++world) {
            std::optional<Packs::Map> map = Packs::Smb3VanillaMap(scratch.bus, world, "World " + std::to_string(world + 1));
            std::string error;
            if (map && tamper) map->layout[0x20] ^= 0x01;
            std::optional<Games::Smb3MapOverlay> overlay =
                map ? Packs::BuildMapOverlay(*map, scratch.bus, vanilla, Packs::MapPlacement::Back, error) : std::nullopt;
            if (!overlay) {
                std::fprintf(stderr, "world %u's map: %s\n", world + 1u, map ? error.c_str() : "does not read");
                return 1;
            }
            overlays->push_back(std::move(*overlay));
        }
    }
    std::unique_ptr<Rig> a, b;
    auto fresh = [&]() {
        a = std::make_unique<Rig>();
        b = std::make_unique<Rig>();
        a->relocate = b->relocate = false;
        b->maps = overlays;
        return a->Boot() && b->Boot();
    };
    if (!fresh()) return 1;
    // A side's map-table pointers for world `slot`: their bytes, and each high
    // byte plus one.
    auto pointerBytes = [](Rig& r, uint8_t slot) {
        std::set<uint8_t> out{0x21, 0x2A};
        std::vector<uint32_t> tables = {0x2AE256, 0x21D86B, 0x21D87D, 0x21D88F, 0x21D8A1, 0x21D8B3,
                                        0x21E3AD, 0x21E3BD, 0x21E3CD, 0x21E3DD, 0x21E3ED};
        for (uint32_t t : tables) {
            const uint8_t lo = r.bus.Read8(t + slot * 2u), hi = r.bus.Read8(t + slot * 2u + 1);
            out.insert({lo, hi, static_cast<uint8_t>(hi + 1)});
        }
        return out;
    };
    std::string failure;
    std::set<std::string> allowed;
    uint8_t slot = 0;
    int patchedFrames = 0;
    auto step = [&](uint16_t pad) {
        a->Frame(pad, false);
        b->Frame(pad, false);
        if (b->bus.RomPatched()) ++patchedFrames;
        const std::set<uint8_t> pa = pointerBytes(*a, slot), pb = pointerBytes(*b, slot);
        auto compare = [&](const char* what, uint32_t size, auto&& byteA, auto&& byteB, bool wram) {
            for (uint32_t k = 0; k < size; ++k) {
                const uint8_t x = byteA(k), y = byteB(k);
                if (x == y) continue;
                char where[48];
                std::snprintf(where, sizeof where, "%s $%05X", what, static_cast<unsigned>(k));
                if (wram && k < 0x10 && pa.count(x) && pb.count(y)) {
                    allowed.insert(where);
                    continue;
                }
                char text[96];
                std::snprintf(text, sizeof text, "%s: $%02X faithful, $%02X B", where, x, y);
                failure = text;
                return false;
            }
            return true;
        };
        return compare("WRAM", 0x20000, [&](uint32_t k) { return a->bus.Read8(0x7E0000u + k); },
                       [&](uint32_t k) { return b->bus.Read8(0x7E0000u + k); }, true) &&
               compare("VRAM", 0x10000, [&](uint32_t k) { return a->ppu.DebugVRAM()[k]; },
                       [&](uint32_t k) { return b->ppu.DebugVRAM()[k]; }, false) &&
               compare("CGRAM", 512, [&](uint32_t k) { return a->ppu.DebugCGRAM()[k]; },
                       [&](uint32_t k) { return b->ppu.DebugCGRAM()[k]; }, false) &&
               compare("OAM", 544, [&](uint32_t k) { return a->ppu.DebugOAM()[k]; },
                       [&](uint32_t k) { return b->ppu.DebugOAM()[k]; }, false);
    };
    int entered = 0, identical = 0, failed = 0;
    std::set<uint8_t> worldsFailed, worldsEntered;
    for (const Randomizer::LevelEntry& level : Randomizer::Levels(3)) {
        const uint8_t world = static_cast<uint8_t>(level.id >> 12);
        slot = world;
        failure.clear();
        allowed.clear();
        bool ok = true;
        const std::string why = EnterPanel(
            level, step,
            [&](uint32_t address, uint8_t value) {
                a->bus.Write8(address, value);
                b->bus.Write8(address, value);
            },
            [&](uint32_t address) { return a->bus.Read8(0x7E0000u | (address & 0xFFFF)); },
            [&](uint8_t w) {
                b->mapStart = w;
                a->cart->DebugLaunchFromGameSelect(0x08, w, 0x00);
                b->cart->DebugLaunchFromGameSelect(0x08, w, 0x00);
            },
            ok);
        for (int t = 0; t < frames && ok && why.empty(); ++t) {
            uint16_t pad = Soup::Input::kRight | Soup::Input::kB;
            if (t % 48 < 12) pad |= Soup::Input::kA;
            ok = step(pad);
        }
        worldsEntered.insert(world);
        if (!ok) {
            ++failed;
            ++entered;
            worldsFailed.insert(world);
            std::printf("PANEL %04X world %u: DIFFERS -- %s\n", level.id, world + 1, failure.c_str());
            if (!fresh()) return 1;
            continue;
        }
        if (!why.empty()) {
            std::printf("PANEL %04X world %u: %s\n", level.id, world + 1, why.c_str());
            continue;
        }
        ++entered;
        ++identical;
        std::string list;
        for (const std::string& c : allowed) list += (list.empty() ? "" : ", ") + c;
        std::printf("PANEL %04X world %u: IDENTICAL%s%s\n", level.id, world + 1,
                    allowed.empty() ? "" : " -- table pointers at ", list.c_str());
    }
    std::printf("MAP-AB %d of %d entered levels identical (%zu in the catalogue), %d differ; "
                "B played %d frames on a pack map\n",
                identical, entered, Randomizer::Levels(3).size(), failed, patchedFrames);
    if (tamper) {
        const bool proved = worldsFailed == worldsEntered && !worldsEntered.empty();
        std::printf("control: %s\n", proved ? "every world differs -- the game reads B's maps"
                                             : "FAILED -- a world played the same from a changed map");
        return proved ? 0 : 1;
    }
    return (failed == 0 && entered > 0 && patchedFrames > 0) ? 0 : 1;
}

// --map-start [SHOT]: a pack map's own start (Game::PlacePackMapStart).
// World 2's map with its start moved onto its first panel on screen 1: once
// the map engine idles, Mario stands there and the camera shows him (the
// cartridge's start is always screen 0). SHOT writes the screen.
int RunMapStart(const std::string& shot) {
    namespace Ram = Games::SMB3::Ram;
    auto r = std::make_unique<Rig>();
    r->relocate = false;
    Packs::MapCell start;
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        std::optional<Packs::Map> map = Packs::Smb3VanillaMap(scratch.bus, 1, "World 2");
        if (!map) return 1;
        for (const Packs::MapPanel& panel : map->panels) {
            if (panel.cell.screen == 1) {
                start = panel.cell;
                break;
            }
        }
        map->start = start;
        std::string error;
        std::optional<Games::Smb3MapOverlay> overlay =
            Packs::BuildMapOverlay(*map, scratch.bus, Packs::VanillaPanels(scratch.bus), Packs::MapPlacement::Back, error);
        if (!overlay) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        r->maps = std::make_shared<std::vector<Games::Smb3MapOverlay>>(1, *overlay);
    }
    if (!r->Boot()) return 1;
    r->bus.Write8(0x70000E, 0x00);
    r->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00); // world 1 from game select: the pack's map 0 is world 2's
    auto w8 = [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
    int f = 0;
    for (; f < 900 && w8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) r->Frame(0, false);
    for (int g = 0; g < 30; ++g) r->Frame(0, false);
    r->Frame(0, true);
    const uint8_t xHi = w8(Ram::Overworld_Mario_XPosHi), xLo = w8(Ram::Overworld_Mario_XPosLo), y = w8(Ram::Overworld_Mario_YPosLo);
    // The camera ($0211:$0210, BG1's scroll) shows him: he is within its 256 pixels.
    const uint8_t world = w8(Ram::Global_CurrentWorld);
    const int camera = w8(0x0211) * 256 + w8(0x0210), x = xHi * 256 + xLo;
    const bool ok = w8(Ram::Overworld_CurrentProcess) == 0x0D && world == 1 && xHi == start.screen &&
                    xLo == (start.column << 4) && y == (start.row << 4) && x >= camera && x + 16 <= camera + 256;
    std::printf("map start: wanted screen %u column %u row %u; Mario at X $%04X Y $%02X, world byte %u, camera X $%04X: %s\n",
                start.screen, start.column, start.row, x, y, world, camera, ok ? "PASS" : "FAIL");
    if (!shot.empty()) r->WritePpm(shot);
    return ok ? 0 : 1;
}

// --map-links: more maps than SMB3 has worlds (docs/EDITOR_PLAN.md, E2
// step 3). A pack of twelve maps, copies of worlds 1-8's in turn (map i loads
// into world i % 8's slot, shows the digit i % 10), where map i's first
// catalogue panel leads to map i + 1 and its second back to map i - 1
// (PanelContent::Kind::MapLink). Mario walks forward through all twelve and
// back to the first; on every map the world byte, the map being played and
// the layout's first row are its own, and a cleared panel set on map 2
// survives the trip and is back when map 2 is. Then SMB3 saves there, and a
// fresh machine with that SRAM and the saved progress (Options::mapProgress)
// resumes on map 2 with its cleared panel; with the file's Enhanced Save
// block cleared, as an erase leaves it, the same progress is ignored and the
// game starts on map 1.
int RunMapLinks() {
    namespace Ram = Games::SMB3::Ram;
    constexpr int kMaps = 12;
    Packs::Pack pack;
    pack.id = "smb3probe-map-links";
    pack.name = "Twelve maps";
    std::vector<std::pair<uint16_t, uint16_t>> links(kMaps); // per map: its forward and back panels (catalogue ids)
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        for (int i = 0; i < kMaps; ++i) {
            const uint8_t world = static_cast<uint8_t>(i % 8);
            std::optional<Packs::Map> map = Packs::Smb3VanillaMap(scratch.bus, world, "Map " + std::to_string(i + 1));
            if (!map) return 1;
            map->label = std::to_string(i % 10);
            std::vector<uint16_t> ids;
            for (const Randomizer::LevelEntry& level : Randomizer::Levels(3)) {
                // A level panel no map sprite stands on (entering a sprite --
                // world 7's Munchers -- plays its own level).
                bool covered = false;
                for (const Packs::MapSprite& sprite : map->sprites) {
                    covered = covered || (sprite.id != 0 && (sprite.x >> 4) == (level.id & 0xFF) && (sprite.y >> 4) == ((level.id >> 8) & 0x0F));
                }
                if (level.world == world && level.kind == Randomizer::LevelKind::Normal && !covered) ids.push_back(level.id);
            }
            links[static_cast<size_t>(i)] = {ids[0], ids[1]};
            for (Packs::MapPanel& panel : map->panels) {
                const uint16_t id = panel.content.vanilla;
                if (id != ids[0] && id != ids[1]) continue;
                panel.content.kind = Packs::PanelContent::Kind::MapLink;
                panel.content.level = "Map " + std::to_string((id == ids[0] ? (i + 1) % kMaps : (i + kMaps - 1) % kMaps) + 1);
            }
            pack.maps.push_back(std::move(*map));
        }
    }
    auto r = std::make_unique<Rig>();
    r->relocate = false;
    std::shared_ptr<const Packs::Installed> installed;
    std::string error;
    r->beforeCart = [&](Rig& rig) {
        installed = Packs::Installed::Install(pack, rig.bus, error);
        if (installed) rig.maps = installed->Smb3Maps();
    };
    if (!r->Boot() || !installed) {
        std::fprintf(stderr, "install: %s\n", error.c_str());
        return 1;
    }
    auto w8 = [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto poke = [&](uint32_t a, uint8_t v) { r->bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
    auto mapNow = [&]() {
        const std::optional<Games::Smb3MapProgress> p = r->cart->Smb3().PackMapProgress();
        return p ? p->map : -1;
    };
    r->bus.Write8(0x70000E, 0x00);
    r->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
    auto idle = [&]() {
        for (int f = 0; f < 1500; ++f) {
            if (w8(Ram::Overworld_CurrentProcess) == 0x0D) return true;
            r->Frame(0, false);
        }
        return false;
    };
    // Each map as it should be.
    int failures = 0;
    auto expect = [&](int i, const char* when) {
        const Packs::Map& map = pack.maps[static_cast<size_t>(i)];
        bool layout = true;
        for (uint32_t c = 0; c < 16; ++c) layout = layout && w8(0x2110 + c) == map.layout[c];
        const bool ok = mapNow() == i && w8(Ram::Global_CurrentWorld) == i % 8 && layout;
        std::printf("%s map %d (%s): playing map %d, world byte %u, layout %s -- %s\n", ok ? "PASS" : "FAIL", i + 1, when,
                    mapNow() + 1, w8(Ram::Global_CurrentWorld) + 1u, layout ? "its own" : "NOT its own", ok ? "ok" : "wrong");
        if (!ok) ++failures;
    };
    auto take = [&](uint16_t id) {
        // Mario onto the panel, A, and the next map up.
        const int before = mapNow();
        poke(Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>((id & 0xFF) << 4));
        poke(Ram::Overworld_Mario_XPosHi, static_cast<uint8_t>((id & 0xFF) >> 4));
        poke(Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(((id >> 8) & 0x0F) << 4));
        r->Frame(0, false);
        for (int f = 0; f < 600 && mapNow() == before; ++f) r->Frame(f < 4 ? Soup::Input::kA : 0, false);
        return idle();
    };
    if (!idle()) {
        std::printf("FAIL the first map never came up\n");
        return 1;
    }
    expect(0, "the start");
    // A cleared panel set on map 2 (row 2, column 10: bit $80 of $1D0A).
    constexpr uint32_t kClearByte = 0x1D0A;
    for (int i = 0; i < kMaps; ++i) {
        if (i == 1) poke(kClearByte, static_cast<uint8_t>(w8(kClearByte) | 0x80));
        if (!take(links[static_cast<size_t>(i)].first)) {
            std::printf("FAIL map %d's link forward never landed\n", i + 1);
            return 1;
        }
        const int next = (i + 1) % kMaps;
        expect(next, "forward");
        if (next == 2) {
            const bool fresh = (w8(kClearByte) & 0x80) == 0;
            std::printf("%s map 3 does not have map 2's cleared panel\n", fresh ? "PASS" : "FAIL");
            if (!fresh) ++failures;
        }
    }
    // Back from map 1 to map 12 and on down to map 2.
    for (int i = 0; i != 1;) {
        if (!take(links[static_cast<size_t>(i)].second)) {
            std::printf("FAIL map %d's link back never landed\n", i + 1);
            return 1;
        }
        i = (i + kMaps - 1) % kMaps;
        expect(i, "back");
    }
    const bool kept = (w8(kClearByte) & 0x80) != 0;
    std::printf("%s map 2's cleared panel is there again after the other maps\n", kept ? "PASS" : "FAIL");
    if (!kept) ++failures;

    // Saved, and resumed on a fresh machine.
    std::optional<Games::Smb3MapProgress> saved;
    r->mapProgressSaved = [&saved](const Games::Smb3MapProgress& progress) { saved = progress; };
    r->Frame(0, false); // (the options go in with a frame)
    r->cart->Smb3().DebugCallRoutine(0x00922D); // SMB3_SaveGame_Main, as the pause menu's SAVE
    const bool reported = saved && saved->map == 1 && saved->clears.size() == kMaps && (saved->clears[1][0x0A] & 0x80);
    std::printf("%s the save reports map 2 with its clears\n", reported ? "PASS" : "FAIL");
    if (!reported) ++failures;
    std::vector<uint8_t> sram(r->bus.SRAMData(), r->bus.SRAMData() + r->bus.SRAMSize());
    for (int erased = 0; erased < 2 && saved; ++erased) {
        auto again = std::make_unique<Rig>();
        again->relocate = false;
        again->beforeCart = [&](Rig& rig) {
            installed = Packs::Installed::Install(pack, rig.bus, error);
            if (installed) rig.maps = installed->Smb3Maps();
        };
        if (!again->Boot()) return 1;
        std::copy(sram.begin(), sram.end(), again->bus.SRAMData());
        if (erased) again->bus.Write8(Games::SMAS::EnhancedSave::Block(0) + Games::SMAS::EnhancedSave::kSmb3PackMapValid, 0x00);
        again->mapProgress = saved;
        again->bus.Write8(0x70000E, 0x00);
        again->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00);
        auto a8 = [&](uint32_t a) { return again->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        for (int f = 0; f < 2400 && a8(0x0103) == 0; ++f) again->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
        for (int f = 0; f < 1500 && a8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) again->Frame(0, false);
        const std::optional<Games::Smb3MapProgress> now = again->cart->Smb3().PackMapProgress();
        const int map = now ? now->map : -1;
        const bool clear = (a8(kClearByte) & 0x80) != 0;
        const bool ok = erased ? map == 0 && a8(Ram::Global_CurrentWorld) == 0 : map == 1 && clear && a8(Ram::Global_CurrentWorld) == 1;
        std::printf("%s %s: on map %d, world byte %u, map 2's panel %s\n", ok ? "PASS" : "FAIL",
                    erased ? "an erased file starts again on map 1" : "a fresh machine resumes on map 2 with its clears",
                    map + 1, a8(Ram::Global_CurrentWorld) + 1u, clear ? "cleared" : "not cleared");
        if (!ok) ++failures;
    }
    std::printf("\nMAP-LINKS: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// --map-styles: a pack map's style toggles (docs/EDITOR_PLAN.md, E2 step 4).
// World 2's map with its start on screen 1, loaded as it is and then with one
// thing changed at a time; each change must act where its world's behaviour
// acts, and the map loaded twice as it is must not differ at all (the
// control). That every preset with nothing changed plays as its world is
// --map-ab's.
int RunMapStyles() {
    namespace Ram = Games::SMB3::Ram;
    std::optional<Packs::Map> base;
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        base = Packs::Smb3VanillaMap(scratch.bus, 1, "World 2");
        if (!base) return 1;
        for (const Packs::MapPanel& panel : base->panels) {
            if (panel.cell.screen == 1) {
                base->start = panel.cell;
                break;
            }
        }
    }
    struct Seen {
        std::vector<uint8_t> vram, cgram;
        bool darkness = false, cloudMusic = false;
        bool scrolled = false; // the map's edge scroll ran (ScrollMapTimer) once the map was up
        int camera = 0;
    };
    auto play = [&](const Packs::Map& map) -> std::optional<Seen> {
        Packs::Pack pack;
        pack.id = "smb3probe-map-styles";
        pack.maps = {map};
        auto r = std::make_unique<Rig>();
        r->relocate = false;
        std::shared_ptr<const Packs::Installed> installed;
        std::string error;
        r->beforeCart = [&](Rig& rig) {
            installed = Packs::Installed::Install(pack, rig.bus, error);
            if (installed) rig.maps = installed->Smb3Maps();
        };
        if (!r->Boot() || !installed) {
            std::fprintf(stderr, "install: %s\n", error.c_str());
            return std::nullopt;
        }
        auto w8 = [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        Seen seen;
        r->bus.Write8(0x70000E, 0x00);
        r->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00);
        for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
        for (int f = 0; f < 1500 && w8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) r->Frame(0, false);
        for (int f = 0; f < 60; ++f) {
            r->Frame(0, false);
            seen.scrolled = seen.scrolled || w8(Ram::Overworld_ScrollMapTimer) != 0;
        }
        seen.camera = w8(0x0211) * 256 + w8(0x0210);
        // The last song SMB3 sent the sound engine ($1206, CODE_22E6BF).
        seen.cloudMusic = w8(0x1206) == static_cast<uint8_t>(Games::SMB3::Def::OverworldMusic_CloudBonusRoom);
        seen.darkness = w8(Ram::Overworld_EnableDarknessFlag) != 0;
        seen.vram.assign(r->ppu.DebugVRAM(), r->ppu.DebugVRAM() + 0x10000);
        seen.cgram.assign(r->ppu.DebugCGRAM(), r->ppu.DebugCGRAM() + 512);
        return seen;
    };
    // The map tiles' graphics (VRAM words $2000-$3FFF) and the map palette (CGRAM rows 4-7).
    auto tiles = [](const Seen& s) { return std::vector<uint8_t>(s.vram.begin() + 0x4000, s.vram.begin() + 0x8000); };
    auto mapPalette = [](const Seen& s) { return std::vector<uint8_t>(s.cgram.begin() + 0x80, s.cgram.begin() + 0x100); };
    const std::optional<Seen> plain = play(*base), again = play(*base);
    if (!plain || !again) return 1;
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    check(plain->vram == again->vram && plain->cgram == again->cgram && plain->darkness == again->darkness &&
              plain->cloudMusic == again->cloudMusic && !plain->darkness && !plain->cloudMusic,
          "the control: world 2's map loaded twice is the same, with no darkness and no cloud music");
    auto with = [&](uint32_t feature, uint8_t dark = 0) {
        Packs::Map map = *base;
        map.style.features |= feature;
        map.style.darkScreens = dark;
        return play(map);
    };
    if (const auto s = with(Packs::kFeatureSkyLook)) {
        check(tiles(*s) != tiles(*plain) && mapPalette(*s) != mapPalette(*plain),
              "the sky look: world 5's map graphics and, on screen 1, its sky palette");
    }
    if (const auto s = with(Packs::kFeatureCloudMusic)) check(s->cloudMusic, "the cloud music above screen 0");
    if (const auto s = with(0, 0x02)) check(s->darkness, "darkness on screen 1");
    if (const auto s = with(Packs::kFeatureDarkLandLook)) {
        check(s->vram != plain->vram, "Dark Land's look: its stripe on screen 1");
    }
    if (const auto s = with(Packs::kFeatureDrawbridges)) {
        check(tiles(*s) != tiles(*plain), "the drawbridges: their graphics");
    }
    // The start (screen 1, column 0) is in the edge-scroll zone: the plain
    // map's camera opens half a screen back, settled; with no edge scroll it
    // opens on screen 1, and the engine (StyleZ at CODE_238D15) leaves it.
    if (const auto s = with(Packs::kFeatureNoEdgeScroll)) {
        char what[160];
        std::snprintf(what, sizeof what, "no edge scroll: the camera stays on screen 1 ($%04X, plain $%04X), no scroll ran (%s)",
                      s->camera, plain->camera, s->scrolled ? "one did" : "none");
        check(s->camera == 0x0100 && !s->scrolled && plain->camera == 0x0080 && !plain->scrolled, what);
    }
    {
        Packs::Map map = *base;
        map.style.preset = 4;
        if (const auto s = play(map)) {
            check(mapPalette(*s) != mapPalette(*plain), "a preset alone (world 5's): its map palette");
        }
    }
    std::printf("\nMAP-STYLES: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// --map-still: a pack map's tiles the cartridge only shows still
// (Packs/MapTiles.h). World 1's map with World 8's last-screen tiles and the
// sky's clouds along its bottom row and one of the sky's ground tiles ($D3)
// in a corner: the classifier keeps the sixteen still and names $D3 as one
// the normal look cannot draw; played, VRAM keeps their characters at frame
// 0 through the animation's cycles -- and, with the mask taken away (the
// control), the animation garbles them. The cartridge's nine maps, copied,
// keep nothing still (so the overlay A/B is unchanged).
int RunMapStill() {
    namespace Ram = Games::SMB3::Ram;
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    const uint8_t placed[16] = {0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x61, 0x62, 0x63, 0x64, 0xCA, 0xCB, 0xCC, 0xCD, 0xE1};
    constexpr uint8_t kSkyGround = 0xD3;
    std::optional<Packs::Map> base;
    std::vector<int> watched;  // the placed tiles' characters the normal look's frames change
    std::vector<uint8_t> frame0; // and frame 0 of all 128
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        for (uint8_t w = 0; w < 9; ++w) {
            const std::optional<Packs::Map> copy = Packs::Smb3VanillaMap(scratch.bus, w, "copy");
            if (!copy) return 1;
            const Packs::MapTileReport r = Packs::ClassifyMapTiles(*copy, scratch.bus);
            const bool none = std::all_of(r.stillChars.begin(), r.stillChars.end(), [](uint8_t b) { return b == 0; });
            check(none && r.wrong.empty(), "world " + std::to_string(w + 1) + "'s map, copied: nothing kept still (" +
                                               std::to_string(r.still.size()) + " still, " + std::to_string(r.wrong.size()) +
                                               " the look cannot draw)");
        }
        base = Packs::Smb3VanillaMap(scratch.bus, 0, "World 1");
        if (!base) return 1;
        for (int i = 0; i < 16; ++i) base->layout[8 * 16 + static_cast<size_t>(i)] = placed[i];
        base->layout[0] = kSkyGround;
        const Packs::MapTileReport r = Packs::ClassifyMapTiles(*base, scratch.bus);
        size_t kept = 0;
        for (uint8_t m : placed) kept += std::count(r.still.begin(), r.still.end(), m);
        check(kept == 16 && r.wrong == std::vector<uint16_t>{kSkyGround},
              "the classifier keeps the 16 placed tiles still (" + std::to_string(kept) + ") and names $D3 alone as one the normal look "
              "cannot draw (" + std::to_string(r.wrong.size()) + " named)");
        const uint32_t source = Packs::MapFrameSource(scratch.bus, false, 0);
        for (uint32_t i = 0; i < 128u * 32u; ++i) frame0.push_back(scratch.bus.Read8(source + i));
        for (int c = 0; c < 128; ++c) {
            if (r.Still(c)) watched.push_back(c);
        }
    }
    // Played: frames whose VRAM has a watched character away from frame 0.
    auto play = [&](bool keep) -> int {
        Packs::Pack pack;
        pack.id = "smb3probe-map-still";
        pack.maps = {*base};
        auto r = std::make_unique<Rig>();
        r->relocate = false;
        std::shared_ptr<const Packs::Installed> installed;
        std::string error;
        r->beforeCart = [&](Rig& rig) {
            installed = Packs::Installed::Install(pack, rig.bus, error);
            if (!installed) return;
            auto maps = std::make_shared<std::vector<Games::Smb3MapOverlay>>(*installed->Smb3Maps());
            if (!keep) {
                for (Games::Smb3MapOverlay& m : *maps) m.stillChars = {};
            }
            rig.maps = maps;
        };
        if (!r->Boot() || !installed) {
            std::fprintf(stderr, "install: %s\n", error.c_str());
            return -1;
        }
        auto w8 = [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        r->bus.Write8(0x70000E, 0x00);
        r->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00);
        for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
        for (int f = 0; f < 1500 && w8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) r->Frame(0, false);
        if (w8(Ram::Overworld_CurrentProcess) != 0x0D) return -1;
        int off = 0;
        for (int f = 0; f < 600; ++f) {
            r->Frame(0, false);
            const uint8_t* vram = r->ppu.DebugVRAM();
            bool differ = false;
            for (int c : watched) {
                differ = differ || std::memcmp(vram + (0x2000u + static_cast<uint32_t>(c) * 16u) * 2u, frame0.data() + c * 32, 32) != 0;
            }
            off += differ;
        }
        return off;
    };
    const int kept = play(true), control = play(false);
    check(kept == 0, "played, the " + std::to_string(watched.size()) + " still characters stay at frame 0 over 600 map frames (" +
                         std::to_string(kept) + " frames away)");
    check(control > 0, "the control: without the mask the animation garbles them (" + std::to_string(control) + " of 600 frames away)");
    std::printf("\nMAP-STILL: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// --map-games: E2's done-when (docs/EDITOR_PLAN.md, step 6) -- a pack map
// whose panels open all four games, played start to finish. World 1's map,
// copied into a pack, with 1-1 left as SMB3's own, 1-2, 1-3 and 1-4 made
// panels into SMB1's, The Lost Levels' and SMB2's 1-1, and 1-5 a level of
// the pack's own (1-5's data, laid out in the pack's banks). Mario enters each in
// turn; each level is finished as RandomizerCheck's detour checks finish
// them (SMB3's exit staged, SMB1's and The Lost Levels' flagpole walk's
// end, SMB2's exit action 3), and each must have run in its own game, come
// back to SMB3's map and left its panel cleared.
int RunMapGames() {
    namespace Ram = Games::SMB3::Ram;
    struct Panel {
        uint16_t id;          // the catalogue's: row << 8 | column, world 1
        uint8_t gameX2;       // the game that must play it
        const char* name;
    };
    const Panel panels[] = {
        {0x0204, 0x08, "1-1: SMB3's own"},
        {0x0208, 0x02, "1-2: SMB1's 1-1"},
        {0x020A, 0x04, "1-3: The Lost Levels' 1-1"},
        {0x040A, 0x06, "1-4: SMB2's 1-1"},
        {0x0A04, 0x08, "1-5: a level of the pack's"},
    };
    constexpr uint16_t kPackLevelPanel = 0x0A04;
    Packs::Pack pack;
    pack.id = "smb3probe-map-games";
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        std::optional<Packs::Map> map = Packs::Smb3VanillaMap(scratch.bus, 0, "Every game");
        if (!map) return 1;
        // 1-5 as the pack's own level: its data from the cartridge's pick to
        // the bank's end (or 8 KB), its sprite list to its $FF, answering as
        // its original address (Smb3Area::identity).
        {
            Packs::PanelContent original;
            original.vanilla = kPackLevelPanel;
            uint8_t tileset = 0;
            uint32_t level = 0, sprites = 0;
            std::string why;
            if (!Packs::VanillaPanels(scratch.bus)(original, tileset, level, sprites, why)) return 1;
            Packs::Level copy;
            copy.name = "1-5, the pack's copy";
            copy.game = Packs::Game::Smb3;
            copy.smb3Tileset = tileset;
            Packs::Smb3Area area;
            const size_t length = Packs::Smb3LevelLength(scratch.bus, level, tileset); // to its $FF (Packs/Smb3Area.h)
            for (uint32_t a = level; a < level + length; ++a) area.level.push_back(scratch.bus.Read8(a));
            const size_t n = Packs::Smb3SpriteListLength(scratch.bus, sprites);
            for (uint32_t a = sprites; a < sprites + n; ++a) area.sprites.push_back(scratch.bus.Read8(a));
            area.identity = level;
            copy.smb3Areas.push_back(std::move(area));
            pack.levels.push_back(std::move(copy));
        }
        for (Packs::MapPanel& p : map->panels) {
            if (p.content.vanilla == kPackLevelPanel) {
                p.content.kind = Packs::PanelContent::Kind::PackLevel;
                p.content.level = "1-5, the pack's copy";
                continue;
            }
            for (const Panel& want : panels) {
                if (p.content.vanilla != want.id || want.gameX2 == 0x08) continue;
                p.content.kind = Packs::PanelContent::Kind::OtherGame;
                p.content.game = static_cast<Packs::Game>(want.gameX2 / 2 - 1);
                p.content.world = 0;
                p.content.levelIndex = 0;
            }
        }
        pack.maps.push_back(std::move(*map));
        // The campaign's next map: world 5's, its levels counting as world 2.
        std::optional<Packs::Map> next = Packs::Smb3VanillaMap(scratch.bus, 4, "The next one");
        if (!next) return 1;
        next->style.levelsWorld = 1;
        pack.maps.push_back(std::move(*next));
    }
    auto r = std::make_unique<Rig>();
    r->relocate = false;
    std::shared_ptr<const Packs::Installed> installed;
    std::string error;
    r->beforeCart = [&](Rig& rig) {
        installed = Packs::Installed::Install(pack, rig.bus, error);
        if (installed) rig.maps = installed->Smb3Maps();
    };
    if (!r->Boot() || !installed) {
        std::fprintf(stderr, "install: %s\n", error.c_str());
        return 1;
    }
    auto w8 = [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto poke = [&](uint32_t a, uint8_t v) { r->bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
    auto mapNow = [&]() {
        const std::optional<Games::Smb3MapProgress> p = r->cart->Smb3().PackMapProgress();
        return p ? p->map : -1;
    };
    r->bus.Write8(0x70000E, 0x00);
    r->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
    auto onMap = [&]() {
        return !r->cart->InDetour() && r->cart->ActiveGameX2() == 0x08 && w8(Ram::Overworld_CurrentProcess) == 0x0D;
    };
    for (int f = 0; f < 1500 && !onMap(); ++f) r->Frame(0, false);
    int failures = 0;
    for (const Panel& panel : panels) {
        const uint8_t row = static_cast<uint8_t>((panel.id >> 8) & 0x0F), column = static_cast<uint8_t>(panel.id);
        poke(Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>(column << 4));
        poke(Ram::Overworld_Mario_XPosHi, static_cast<uint8_t>(column >> 4));
        poke(Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(row << 4));
        r->Frame(0, false);
        // In: the map left, and then either SMB3's level or another game's.
        bool left = false;
        for (int f = 0; f < 600 && !left; ++f) {
            r->Frame(f < 4 ? Soup::Input::kA : 0, false);
            left = r->cart->InDetour() || w8(Ram::Overworld_CurrentProcess) != 0x0D;
        }
        // SMB3's own level is in play some 250 frames on (staged then, before
        // its first Goomba reaches a player standing still); another game's
        // once its level has had 300 frames past the trip's start.
        uint8_t played = 0;
        for (int f = 0; f < 600; ++f) {
            r->Frame(0, false);
            played = r->cart->ActiveGameX2();
            if (r->cart->InDetour() && played != 0x08) break;
            if (!r->cart->InDetour() && f >= 250) break;
        }
        if (r->cart->InDetour()) {
            for (int f = 0; f < 300; ++f) r->Frame(0, false);
        }
        // A pack level loads from the pack's banks ($40 on).
        const uint8_t bank = w8(0x1EBD); // the level pointer as entered, kept ($1EBB-$1EBD)
        const bool fromPack = panel.id != kPackLevelPanel || bank >= 0x40;
        if (panel.id == kPackLevelPanel) std::printf("  1-5's level data from bank $%02X\n", bank);
        // The level's end, staged.
        switch (played) {
            case 0x02:
            case 0x04:
                poke(0x000F, 0x05);
                poke(0x0746, 0x05);
                break;
            case 0x06: poke(0x04ED, 0x03); break;
            default:
                poke(0x0713, 0x00);
                poke(0x0014, 0x01);
                break;
        }
        bool back = false;
        for (int f = 0; f < 3000 && !back; ++f) {
            r->Frame(0, false);
            back = onMap();
        }
        // Its panel cleared: bit DATA_21D788[row - 2] of $1D00 + screen << 4 | column.
        const uint8_t bit = r->bus.Read8(0x21D788 + row - 2);
        const bool cleared = (w8(0x1D00 + column) & bit) != 0;
        const bool ok = played == panel.gameX2 && back && cleared && fromPack;
        std::printf("%s  %s: played in game $%02X (want $%02X), back on the map %s, its panel %s\n", ok ? "PASS" : "FAIL",
                    panel.name, played, panel.gameX2, back ? "yes" : "NO", cleared ? "cleared" : "NOT cleared");
        if (!ok) ++failures;
        for (int f = 0; f < 60; ++f) r->Frame(0, false);
    }
    // The world's end: the airship beaten (its wand, $073D) and the king's
    // castle entered -- the throne room, and then the campaign's next map.
    poke(0x073D, 0x01);
    poke(Ram::Overworld_Mario_XPosLo, 0xC0);
    poke(Ram::Overworld_Mario_XPosHi, 0x00);
    poke(Ram::Overworld_Mario_YPosLo, 0x80);
    r->Frame(0, false);
    int f = 0;
    for (; f < 6000 && mapNow() != 1; ++f) r->Frame((f % 30) < 2 ? Soup::Input::kA : 0, false);
    for (int g = 0; g < 1500 && !onMap(); ++g) r->Frame(0, false);
    const bool on = mapNow() == 1 && onMap() && w8(Ram::Global_CurrentWorld) == 1;
    std::printf("%s  the throne room leads on to the campaign's next map (map %d, world byte %u, after %d frames)\n",
                on ? "PASS" : "FAIL", mapNow() + 1, w8(Ram::Global_CurrentWorld) + 1u, f);
    if (!on) ++failures;
    std::printf("\nMAP-GAMES: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// --map-gameover: a game over walks the player back to a pack map's own
// start (LevelEngine::packMapStart). World 2's map with its start on its
// first panel on screen 1 (or, with --cartridge-start, left at the
// cartridge's: the control, which must end at screen 0, X $20): the last
// life lost in a level on the start's screen, CONTINUE on the game over's menu, and the
// walk; then Mario must stand on the start with the camera showing him.
int RunMapGameOver(const std::string& shot, bool cartridgeStart) {
    namespace Ram = Games::SMB3::Ram;
    Packs::Pack pack;
    pack.id = "smb3probe-map-gameover";
    Packs::MapCell start{0, 2, 0};
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        std::optional<Packs::Map> map = Packs::Smb3VanillaMap(scratch.bus, 1, "World 2");
        if (!map) return 1;
        start = map->start;
        if (!cartridgeStart) {
            for (const Packs::MapPanel& panel : map->panels) {
                if (panel.cell.screen == 1) {
                    start = panel.cell;
                    break;
                }
            }
            map->start = start;
        }
        pack.maps.push_back(std::move(*map));
    }
    auto r = std::make_unique<Rig>();
    r->relocate = false;
    std::shared_ptr<const Packs::Installed> installed;
    std::string error;
    r->beforeCart = [&](Rig& rig) {
        installed = Packs::Installed::Install(pack, rig.bus, error);
        if (installed) rig.maps = installed->Smb3Maps();
    };
    if (!r->Boot() || !installed) return 1;
    auto w8 = [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto poke = [&](uint32_t a, uint8_t v) { r->bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
    r->bus.Write8(0x70000E, 0x00);
    r->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
    for (int f = 0; f < 1500 && w8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) r->Frame(0, false);
    // The last life, lost in a level on the start's own screen, away from the
    // start: with the map's start, row 6, column 2 of screen 1; with the
    // cartridge's, row 4, column 12 of screen 0. (Moved within a screen
    // only: the map keeps copies of the player's screen.)
    poke(Ram::Level_Player_MariosLives, 0x00);
    if (!std::getenv("SOUP_MAP_GAMEOVER_NOPOKE")) {
        poke(Ram::Overworld_Mario_XPosLo, cartridgeStart ? 0xC0 : 0x20);
        poke(Ram::Overworld_Mario_XPosHi, start.screen);
        poke(Ram::Overworld_Mario_YPosLo, cartridgeStart ? 0x40 : 0x60);
    }
    r->Frame(0, false);
    for (int f = 0; f < 300; ++f) {
        const char* move = std::getenv("SOUP_MAP_GAMEOVER_MOVE");
        const uint16_t enter = !move ? Soup::Input::kA : move[0] == 'L' ? Soup::Input::kLeft : move[0] == 'U' ? Soup::Input::kUp
                             : move[0] == 'D' ? Soup::Input::kDown : Soup::Input::kRight;
        r->Frame(f < (std::getenv("SOUP_MAP_GAMEOVER_MOVE") ? 60 : 4) ? enter : 0, false);
        if (std::getenv("SOUP_MAP_GAMEOVER_TRACE") && f % 10 == 0 && f < 120) {
            std::printf("  entering t=%d process %02X X %02X%02X Y %02X copies %02X %02X %02X\n", f, w8(Ram::Overworld_CurrentProcess),
                        w8(Ram::Overworld_Mario_XPosHi), w8(Ram::Overworld_Mario_XPosLo), w8(Ram::Overworld_Mario_YPosLo),
                        w8(0x7E3977), w8(0x45), w8(0x47));
            if (std::getenv("SOUP_MAP_GAMEOVER_MOVE")) {
                std::printf("    scroll timer %02X  0417 %02X  25 %02X  23 %02X 24 %02X  0728 %02X  0210 %02X%02X  12 %02X\n",
                            w8(Ram::Overworld_ScrollMapTimer), w8(0x0417), w8(0x25), w8(0x23), w8(0x24), w8(0x0728),
                            w8(0x0211), w8(0x0210), w8(0x12));
            }
        }
    }
    poke(0x0713, 0x01);
    poke(0x0014, 0x01);
    // The game over, CONTINUE (its first choice, taken with Start), and the walk.
    int f = 0;
    bool walked = false;
    for (; f < 6000 && !walked; ++f) {
        r->Frame((f % 60) < 2 ? Soup::Input::kStart : 0, false); // (the menu takes Start)
        if (std::getenv("SOUP_MAP_GAMEOVER_TRACE") && f % 100 == 0) {
            std::printf("  t=%d process %02X state %02X lives %02X X %02X%02X Y %02X camera %02X%02X\n", f,
                        w8(Ram::Overworld_CurrentProcess), w8(0x0728), w8(Ram::Level_Player_MariosLives),
                        w8(Ram::Overworld_Mario_XPosHi), w8(Ram::Overworld_Mario_XPosLo), w8(Ram::Overworld_Mario_YPosLo),
                        w8(0x0211), w8(0x0210));
        }
        walked = f > 600 && w8(Ram::Overworld_CurrentProcess) == 0x0D && w8(0x0728) == 0 &&
                 w8(Ram::Overworld_Mario_XPosLo) == (start.column << 4) && w8(Ram::Overworld_Mario_XPosHi) == start.screen;
    }
    for (int g = 0; g < 60; ++g) r->Frame(0, false);
    r->Frame(0, true);
    const int camera = w8(0x0211) * 256 + w8(0x0210);
    const int x = w8(Ram::Overworld_Mario_XPosHi) * 256 + w8(Ram::Overworld_Mario_XPosLo);
    const bool ok = walked && w8(Ram::Overworld_Mario_YPosLo) == (start.row << 4) && x >= camera && x + 16 <= camera + 256;
    std::printf("map game over (%s start: screen %u, column %u, row %u): Mario at X $%04X Y $%02X after %d frames, camera X $%04X: %s\n",
                cartridgeStart ? "the cartridge's" : "the map's own", start.screen, start.column, start.row, x,
                w8(Ram::Overworld_Mario_YPosLo), f, camera, ok ? "PASS" : "FAIL");
    if (!shot.empty()) r->WritePpm(shot);
    return ok ? 0 : 1;
}

// --map-warp: a pack's warp zone (the warp-zone feature: world 9's slot).
// World 1's map, whose 1-1 panel leads to the pack's copy of the warp zone
// (given a start on its first pipe's square: the cartridge's is entered by
// the whistle, a link enters a map at its start); there the pipes' numbers
// are drawn (OAM $26-$2C, DrawWorldNumbersAbovePipes), and the cartridge's
// pipe to world 2 leads to the pack's first map in world 2's slot (its copy
// of world 2's map).
int RunMapWarp(const std::string& shot) {
    namespace Ram = Games::SMB3::Ram;
    Packs::Pack pack;
    pack.id = "smb3probe-map-warp";
    Packs::MapCell toWorld2;
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        std::optional<Packs::Map> first = Packs::Smb3VanillaMap(scratch.bus, 0, "World 1");
        std::optional<Packs::Map> warp = Packs::Smb3VanillaMap(scratch.bus, 8, "Warp");
        std::optional<Packs::Map> second = Packs::Smb3VanillaMap(scratch.bus, 1, "World 2");
        if (!first || !warp || !second) return 1;
        for (Packs::MapPanel& p : first->panels) {
            if (p.content.vanilla == 0x0204) {
                p.content.kind = Packs::PanelContent::Kind::MapLink;
                p.content.level = "Warp";
            }
        }
        const Packs::PanelResolver vanilla = Packs::VanillaPanels(scratch.bus);
        for (const Packs::MapPanel& p : warp->panels) {
            uint8_t world = 0;
            uint32_t ignored = 0;
            std::string why;
            if (vanilla(p.content, world, ignored, ignored, why) && world == 1) toWorld2 = p.cell;
        }
        warp->hasStart = true;
        warp->start = warp->panels[0].cell;
        pack.maps = {std::move(*first), std::move(*warp), std::move(*second)};
    }
    auto r = std::make_unique<Rig>();
    r->relocate = false;
    std::shared_ptr<const Packs::Installed> installed;
    std::string error;
    r->beforeCart = [&](Rig& rig) {
        installed = Packs::Installed::Install(pack, rig.bus, error);
        if (installed) rig.maps = installed->Smb3Maps();
    };
    if (!r->Boot() || !installed) {
        std::fprintf(stderr, "install: %s\n", error.c_str());
        return 1;
    }
    auto w8 = [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto poke = [&](uint32_t a, uint8_t v) { r->bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
    auto mapNow = [&]() {
        const std::optional<Games::Smb3MapProgress> p = r->cart->Smb3().PackMapProgress();
        return p ? p->map : -1;
    };
    auto idle = [&]() {
        for (int f = 0; f < 1500; ++f) {
            if (w8(Ram::Overworld_CurrentProcess) == 0x0D) return true;
            r->Frame(0, false);
        }
        return false;
    };
    auto take = [&](const Packs::MapCell& c) {
        const int before = mapNow();
        poke(Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>(c.column << 4));
        poke(Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(c.row << 4));
        r->Frame(0, false);
        for (int f = 0; f < 600 && mapNow() == before; ++f) r->Frame(f < 4 ? Soup::Input::kA : 0, false);
        return idle();
    };
    r->bus.Write8(0x70000E, 0x00);
    r->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
    idle();
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    take({0, 4, 2});
    for (int f = 0; f < 30; ++f) r->Frame(0, false);
    // The pipes' numbers: OAM entries $26-$2C, on screen (Y below $E0).
    int numbers = 0;
    for (uint32_t e = 0x26; e <= 0x2C; ++e) numbers += r->ppu.DebugOAM()[e * 4 + 1] < 0xE0 ? 1 : 0;
    r->Frame(0, true);
    if (!shot.empty()) r->WritePpm(shot);
    check(mapNow() == 1 && w8(Ram::Global_CurrentWorld) == 8 && numbers == 7,
          "World 1's link leads to the pack's warp zone (map " + std::to_string(mapNow() + 1) + ", world byte " +
              std::to_string(w8(Ram::Global_CurrentWorld) + 1) + "), its seven pipe numbers drawn (" + std::to_string(numbers) + ")");
    std::printf("  on the warp zone: Mario at X $%02X%02X Y $%02X\n", w8(Ram::Overworld_Mario_XPosHi), w8(Ram::Overworld_Mario_XPosLo),
                w8(Ram::Overworld_Mario_YPosLo));
    take(toWorld2);
    check(mapNow() == 2 && w8(Ram::Global_CurrentWorld) == 1,
          "and its pipe to world 2 leads to the pack's map in world 2's slot (map " + std::to_string(mapNow() + 1) + ")");
    std::printf("\nMAP-WARP: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// --map-wide: a map 15 screens wide (docs/EDITOR_PLAN.md, E3 step 1),
// whose clears live in spare WRAM (Smb3MapOverlay::kWideClears). World 1's
// screen fifteen times, its panels on screens 0 and 14, a lock (number 1)
// (on a lock tile) on screen 14, its kept clears (the fortress) there too, the start on
// screen 14. On screen 14: 1-1's copy cleared (its bit in the wide bitmap,
// $1D00 left alone, its tile turned), the fortress beaten with Boom Boom's
// lock number set (the lock opened: its tile and its bit); a save resumed
// on a fresh machine with both; and a game over keeping the fortress's
// clear and dropping 1-1's.
int RunMapWide(const std::string& shot) {
    namespace Ram = Games::SMB3::Ram;
    constexpr uint8_t kScreen = 14;
    const Packs::MapCell level{kScreen, 4, 2}, fortress{kScreen, 6, 6}, lockCell{kScreen, 8, 8};
    Packs::Pack pack;
    pack.id = "smb3probe-map-wide";
    uint8_t opened = 0;
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        std::optional<Packs::Map> w1 = Packs::Smb3VanillaMap(scratch.bus, 0, "Wide");
        if (!w1) return 1;
        Packs::Map map = *w1;
        map.screens = 15;
        map.layout.clear();
        for (int i = 0; i < 15; ++i) map.layout.insert(map.layout.end(), w1->layout.begin(), w1->layout.end());
        map.panels.clear();
        for (uint8_t screen : {uint8_t{0}, kScreen}) {
            for (Packs::MapPanel p : w1->panels) {
                p.cell.screen = screen;
                map.panels.push_back(p);
            }
        }
        map.keptClears.clear();
        for (Packs::MapCell c : w1->keptClears) {
            c.screen = kScreen;
            map.keptClears.push_back(c);
        }
        // The lock on a lock tile ($54), opening into the cartridge's own
        // replacement for it (DATA_21D790 -> DATA_21D798), as the map's
        // cleared pass redraws it on every load.
        map.layout[static_cast<size_t>(lockCell.screen) * Packs::Map::kScreenBytes + (lockCell.row - 2u) * 16u + lockCell.column] = 0x54;
        opened = scratch.bus.Read8(0x21D798 + 2);
        map.locks = {{1, lockCell, opened, {0x1CFE, 0x1CC0, 0x1CFE, 0x1CC0}}};
        map.start = {kScreen, 2, 10};
        map.cameraCap = 0xF0;
        for (auto& set : map.airshipSpots) {
            for (Packs::MapCell& c : set) c.screen = kScreen;
        }
        pack.maps.push_back(std::move(map));
    }
    auto boot = [&](std::unique_ptr<Rig>& r, const std::vector<uint8_t>* sram, const std::optional<Games::Smb3MapProgress>& progress) {
        r = std::make_unique<Rig>();
        r->relocate = false;
        std::shared_ptr<const Packs::Installed> installed;
        std::string error;
        r->beforeCart = [&](Rig& rig) {
            installed = Packs::Installed::Install(pack, rig.bus, error);
            if (installed) rig.maps = installed->Smb3Maps();
        };
        if (!r->Boot() || !installed) {
            std::fprintf(stderr, "install: %s\n", error.c_str());
            return false;
        }
        if (sram) std::copy(sram->begin(), sram->end(), r->bus.SRAMData());
        r->mapProgress = progress;
        r->bus.Write8(0x70000E, 0x00);
        r->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00);
        for (int f = 0; f < 2400 && r->bus.Read8(0x7E0103) == 0; ++f) r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
        for (int f = 0; f < 1500 && r->bus.Read8(0x7E0000u | Ram::Overworld_CurrentProcess) != 0x0D; ++f) r->Frame(0, false);
        return true;
    };
    std::unique_ptr<Rig> r;
    if (!boot(r, nullptr, std::nullopt)) return 1;
    auto w8 = [&](uint32_t a) { return r->bus.Read8(a < 0x10000 ? 0x7E0000u | a : a); };
    auto poke = [&](uint32_t a, uint8_t v) { r->bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
    auto rowBit = [&](uint8_t row) { return r->bus.Read8(0x21D788 + row - 2u); };
    auto wideBit = [&](const Packs::MapCell& c, int half = 0) {
        return (w8(Games::Smb3MapOverlay::kWideClears + half * 0x100u + (c.screen << 4 | c.column)) & rowBit(c.row)) != 0;
    };
    auto tileAt = [&](const Packs::MapCell& c) {
        const uint32_t base = r->bus.Read8(0x218200 + c.screen * 2u) | (r->bus.Read8(0x218201 + c.screen * 2u) << 8);
        return w8(0x7E0000u | ((base + 0xF0 + c.row * 16u + c.column) & 0xFFFF));
    };
    auto cartridgeBitmapClear = [&]() {
        for (uint32_t x = 0; x < 0x80; ++x) {
            if (w8(Ram::Overworld_LevelsClearedBits + x) != 0) return false;
        }
        return true;
    };
    auto onMap = [&]() { return !r->cart->InDetour() && w8(Ram::Overworld_CurrentProcess) == 0x0D; };
    // Into a panel on the start's screen, its level ended as staged.
    auto play = [&](const Packs::MapCell& c, bool won, uint8_t lock) {
        poke(Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>(c.column << 4));
        poke(Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(c.row << 4));
        r->Frame(0, false);
        // A until the map is left (the map engine may still be busy), then
        // 250 frames into the level.
        for (int f = 0; f < 600 && w8(Ram::Overworld_CurrentProcess) == 0x0D; ++f) r->Frame((f % 20) < 2 ? Soup::Input::kA : 0, false);
        for (int f = 0; f < 250; ++f) {
            r->Frame(0, false);
            if (std::getenv("SOUP_MAP_WIDE_TRACE") && f % 25 == 0) {
                std::printf("  t=%d process %02X tileset %02X level %02X%02X%02X  X %02X%02X Y %02X\n", f, w8(Ram::Overworld_CurrentProcess),
                            w8(0x070A), w8(0x1EBD), w8(0x1EBC), w8(0x1EBB), w8(Ram::Overworld_Mario_XPosHi),
                            w8(Ram::Overworld_Mario_XPosLo), w8(Ram::Overworld_Mario_YPosLo));
            }
        }
        if (lock) poke(0x0746, lock);
        poke(0x0713, won ? 0x00 : 0x01);
        poke(0x0014, 0x01);
        bool back = false;
        for (int f = 0; f < 3000 && !back; ++f) {
            r->Frame((f % 60) < 2 && !won ? Soup::Input::kStart : 0, false); // (a game over's CONTINUE)
            back = f > 60 && onMap();
        }
        for (int f = 0; f < 200; ++f) r->Frame(0, false); // (a lock's reveal runs on the map)
        return back;
    };
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    check(onMap() && w8(Ram::Overworld_Mario_XPosHi) == kScreen, "the map is up with Mario on screen 14");
    const uint8_t levelTile = tileAt(level), lockTile = tileAt(lockCell);
    check(play(level, true, 0) && wideBit(level) && cartridgeBitmapClear() && tileAt(level) != levelTile,
          "1-1's copy on screen 14 cleared: its bit in the wide bitmap, $1D00 untouched, its panel turned");
    const bool fortressBack = play(fortress, true, 1);
    char what[200];
    std::snprintf(what, sizeof what,
                  "the fortress on screen 14 beaten with lock 1 set: the lock there opened (back %d, fortress bit %d, lock bit %d, "
                  "lock tile $%02X, was $%02X)",
                  fortressBack, wideBit(fortress), wideBit(lockCell), tileAt(lockCell), lockTile);
    check(fortressBack && wideBit(fortress) && wideBit(lockCell) && tileAt(lockCell) == opened && lockTile == 0x54, what);
    // Saved, and resumed on a fresh machine.
    std::optional<Games::Smb3MapProgress> saved;
    r->mapProgressSaved = [&saved](const Games::Smb3MapProgress& p) { saved = p; };
    r->Frame(0, false);
    r->cart->Smb3().DebugCallRoutine(0x00922D);
    const std::vector<uint8_t> sram(r->bus.SRAMData(), r->bus.SRAMData() + r->bus.SRAMSize());
    check(saved && saved->clears.size() == 1 && saved->clears[0].size() == 0x200, "the save keeps the wide bitmap (0x200 bytes)");
    if (!boot(r, &sram, saved)) return 1;
    check(onMap() && wideBit(level) && wideBit(fortress) && wideBit(lockCell) && tileAt(lockCell) == opened &&
              tileAt(level) != levelTile,
          "a fresh machine resumes with them all: the bits, the turned panel, the opened lock");
    // A game over: the fortress's clear kept (world 1's mask, moved to screen
    // 14), 1-1's dropped.
    poke(Ram::Level_Player_MariosLives, 0x00);
    play({kScreen, 8, 2}, false, 0);
    for (int f = 0; f < 600; ++f) r->Frame(0, false);
    check(onMap() && wideBit(fortress) && !wideBit(level),
          std::string("a game over keeps the fortress's clear (") + (wideBit(fortress) ? "kept" : "LOST") + ") and drops 1-1's (" +
              (wideBit(level) ? "KEPT" : "dropped") + ")");
    r->Frame(0, true);
    if (!shot.empty()) r->WritePpm(shot);
    std::printf("\nMAP-WIDE: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// --map-pipes: a pack map's own pipe (PanelContent::Kind::Pipe; E3 step 2).
// World 1's screen fifteen times, a pipe on screen 0 (its square made the
// map pipe tile $BC) leading to row 6, column 8 of screen 12 -- past the 3
// bits the cartridge's pipe table gives the camera's screen. Mario goes in;
// the pipe level's end is staged once its controller runs, and he must come
// out on screen 12's square with the camera showing him.
int RunMapPipes(const std::string& shot) {
    namespace Ram = Games::SMB3::Ram;
    const Packs::MapCell pipe{0, 4, 2}, to{12, 8, 6};
    Packs::Pack pack;
    pack.id = "smb3probe-map-pipes";
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        std::optional<Packs::Map> w1 = Packs::Smb3VanillaMap(scratch.bus, 0, "Piped");
        if (!w1) return 1;
        Packs::Map map = *w1;
        map.screens = 15;
        map.layout.clear();
        for (int i = 0; i < 15; ++i) map.layout.insert(map.layout.end(), w1->layout.begin(), w1->layout.end());
        // Both ends map pipe tiles, as the cartridge's pairs are: the level's
        // end marks the square the player comes out on, as for any pipe.
        map.layout[(pipe.row - 2u) * 16u + pipe.column] = 0xBC;
        map.layout[static_cast<size_t>(to.screen) * Packs::Map::kScreenBytes + (to.row - 2u) * 16u + to.column] = 0xBC;
        map.cameraCap = 0xF0;
        for (Packs::MapPanel& p : map.panels) {
            if (p.cell == pipe) {
                p.content = {};
                p.content.kind = Packs::PanelContent::Kind::Pipe;
                p.content.to = to;
            }
        }
        pack.maps.push_back(std::move(map));
    }
    auto r = std::make_unique<Rig>();
    r->relocate = false;
    std::shared_ptr<const Packs::Installed> installed;
    std::string error;
    r->beforeCart = [&](Rig& rig) {
        installed = Packs::Installed::Install(pack, rig.bus, error);
        if (installed) rig.maps = installed->Smb3Maps();
    };
    if (!r->Boot() || !installed) {
        std::fprintf(stderr, "install: %s\n", error.c_str());
        return 1;
    }
    auto w8 = [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto poke = [&](uint32_t a, uint8_t v) { r->bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
    r->bus.Write8(0x70000E, 0x00);
    r->cart->DebugLaunchFromGameSelect(0x08, 0, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
    for (int f = 0; f < 1500 && w8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) r->Frame(0, false);
    poke(Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>(pipe.column << 4));
    poke(Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(pipe.row << 4));
    r->Frame(0, false);
    for (int f = 0; f < 600 && w8(Ram::Overworld_CurrentProcess) == 0x0D; ++f) r->Frame((f % 20) < 2 ? Soup::Input::kA : 0, false);
    // In the pipe level, its controller (sprite $25) writes the map exit
    // every frame; the level's end is then staged ($0014), as the other map
    // probes end theirs, and the map comes back where the exit says.
    for (int f = 0; f < 300; ++f) r->Frame(0, false);
    poke(0x0014, 0x01);
    bool back = false;
    int f = 0;
    for (; f < 3000 && !back; ++f) {
        r->Frame(0, false);
        back = f > 60 && w8(Ram::Overworld_CurrentProcess) == 0x0D;
    }
    for (int g = 0; g < 120; ++g) r->Frame(0, false);
    r->Frame(0, true);
    if (!shot.empty()) r->WritePpm(shot);
    const int camera = w8(0x0211) * 256 + w8(0x0210);
    const int x = w8(Ram::Overworld_Mario_XPosHi) * 256 + w8(Ram::Overworld_Mario_XPosLo);
    // A pipe is no level: both ends are still pipes once the map has loaded
    // again (the cleared pass leaves a pipe tile as it is).
    auto tileAt = [&](const Packs::MapCell& c) {
        const uint32_t base = r->bus.Read8(0x218200 + c.screen * 2u) | (r->bus.Read8(0x218201 + c.screen * 2u) << 8);
        return w8((base + 0xF0 + c.row * 16u + c.column) & 0xFFFF);
    };
    const bool none = tileAt(pipe) == 0xBC && tileAt(to) == 0xBC;
    std::printf("map pipe: both ends still pipes: %s\n", none ? "yes" : "NO");
    const bool ok = back && none && w8(Ram::Overworld_Mario_XPosHi) == to.screen && w8(Ram::Overworld_Mario_XPosLo) == (to.column << 4) &&
                    w8(Ram::Overworld_Mario_YPosLo) == (to.row << 4) && x >= camera && x + 16 <= camera + 256;
    std::printf("map pipe: back on the map %s after %d frames; Mario at X $%04X Y $%02X (want screen %u, column %u, row %u), "
                "camera X $%04X: %s\n",
                back ? "yes" : "NO", f, x, w8(Ram::Overworld_Mario_YPosLo), to.screen, to.column, to.row, camera, ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

// --map-campaign: a campaign with a node in it (E3 step 3). Three maps --
// "Start" (world 1's copy), "World 3" (a node: the cartridge's own world 3)
// and "Last" (world 1's copy again, its levels counting as world 4) -- run
// as five scenarios on fresh machines:
//  A. Start's 1-1 is a link to World 3 arriving on 3-1's square: World 3 is
//     the cartridge's (the ROM view unpatched) with Mario on that square;
//     then 3-1's end staged as Bowser's leads on to the next map, Last.
//  B. Start's 1-2 is a link to Last through a pipe level, arriving on its
//     1-3 square: the pipe level plays; a death there leaves the link
//     untaken, a clear takes it.
//  C. On Last, the throne room: past the campaign's end, the cartridge's
//     world 5 (the pack left); a save there, and a fresh machine resuming in
//     the cartridge's world 5 with Last's clears still kept.
//  D. Add mode: a new game is the cartridge's world 1; and from Start (as
//     the editor starts on a map) the link to World 3 leaves the pack for
//     the cartridge's own world 3, on 3-1's square.
int RunMapCampaign(const std::string& saveDir) {
    namespace Ram = Games::SMB3::Ram;
    Packs::Pack pack;
    pack.id = "smb3probe-map-campaign";
    Packs::MapCell arrive3, arriveLast;
    uint32_t pipeLevel = 0;
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        auto firstNormal = [](uint8_t world, int nth) {
            for (const Randomizer::LevelEntry& level : Randomizer::Levels(3)) {
                if (level.world == world && level.kind == Randomizer::LevelKind::Normal && nth-- == 0) return level.id;
            }
            return uint16_t{0};
        };
        auto cellOf = [](uint16_t id) {
            return Packs::MapCell{static_cast<uint8_t>((id & 0xFF) >> 4), static_cast<uint8_t>(id & 0x0F), static_cast<uint8_t>((id >> 8) & 0x0F)};
        };
        arrive3 = cellOf(firstNormal(2, 0));
        arriveLast = cellOf(firstNormal(0, 2));
        std::optional<Packs::Map> start = Packs::Smb3VanillaMap(scratch.bus, 0, "Start");
        std::optional<Packs::Map> world3 = Packs::Smb3VanillaMap(scratch.bus, 2, "World 3");
        std::optional<Packs::Map> last = Packs::Smb3VanillaMap(scratch.bus, 0, "Last");
        if (!start || !world3 || !last) return 1;
        for (Packs::MapPanel& p : start->panels) {
            if (p.content.vanilla == 0x0204) {
                p.content = {};
                p.content.kind = Packs::PanelContent::Kind::MapLink;
                p.content.level = "World 3";
                p.content.arrive = true;
                p.content.to = arrive3;
            } else if (p.content.vanilla == 0x0208) {
                p.content = {};
                p.content.kind = Packs::PanelContent::Kind::MapLink;
                p.content.level = "Last";
                p.content.arrive = true;
                p.content.to = arriveLast;
                p.content.viaPipe = true;
            }
        }
        world3->cartridgeWorld = 2;
        last->style.levelsWorld = 3;
        pack.maps.push_back(std::move(*start));
        pack.maps.push_back(std::move(*world3));
        pack.maps.push_back(std::move(*last));
        // The pipe level the runtime picks: the first map pipe's.
        for (uint8_t world = 0; world < 8 && pipeLevel == 0; ++world) {
            const std::optional<Packs::Map> m = Packs::Smb3VanillaMap(scratch.bus, world, "");
            for (const Packs::MapPanel& panel : m ? m->panels : std::vector<Packs::MapPanel>{}) {
                if (m->Tile(panel.cell) != 0xBC) continue;
                uint8_t tileset = 0;
                uint32_t sprites = 0;
                std::string why;
                Packs::VanillaPanels(scratch.bus)(panel.content, tileset, pipeLevel, sprites, why);
                break;
            }
        }
    }
    if (!saveDir.empty()) {
        std::string error;
        if (!Packs::Save(pack, saveDir, error)) std::fprintf(stderr, "save: %s\n", error.c_str());
    }
    int failures = 0;
    auto report = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    struct Machine {
        std::unique_ptr<Rig> r;
        std::shared_ptr<const Packs::Installed> installed;
        uint8_t W(uint32_t a) const { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); }
        void Poke(uint32_t a, uint8_t v) { r->bus.Write8(0x7E0000u | (a & 0xFFFF), v); }
        int MapNow() const {
            const std::optional<Games::Smb3MapProgress> p = r->cart->Smb3().PackMapProgress();
            return p ? p->map : -99;
        }
        bool OnMap() const { return r->cart->ActiveGameX2() == 0x08 && W(Games::SMB3::Ram::Overworld_CurrentProcess) == 0x0D; }
        bool Idle() {
            for (int f = 0; f < 3000 && !OnMap(); ++f) r->Frame(0, false);
            return OnMap();
        }
        void Stand(const Packs::MapCell& c) {
            Poke(Games::SMB3::Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>(c.column << 4));
            Poke(Games::SMB3::Ram::Overworld_Mario_XPosHi, c.screen);
            Poke(Games::SMB3::Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(c.row << 4));
            r->Frame(0, false);
        }
        void Enter() {
            // A until the map is left.
            for (int f = 0; f < 600 && OnMap(); ++f) r->Frame((f % 20) < 2 ? Soup::Input::kA : 0, false);
        }
        bool At(const Packs::MapCell& c) const {
            const int camera = W(0x0211) * 256 + W(0x0210);
            const int x = W(Games::SMB3::Ram::Overworld_Mario_XPosHi) * 256 + W(Games::SMB3::Ram::Overworld_Mario_XPosLo);
            return W(Games::SMB3::Ram::Overworld_Mario_XPosHi) == c.screen && W(Games::SMB3::Ram::Overworld_Mario_XPosLo) == (c.column << 4) &&
                   W(Games::SMB3::Ram::Overworld_Mario_YPosLo) == (c.row << 4) && x >= camera && x + 16 <= camera + 256;
        }
        // The level being played ends, staged ($0713: a death).
        void EndLevel(bool died, bool bowser = false) {
            for (int f = 0; f < 300; ++f) r->Frame(0, false);
            if (bowser) Poke(Games::SMB3::Ram::Level_TriggerEndingFlag, 0x01);
            Poke(0x0713, died ? 0x01 : 0x00);
            Poke(0x0014, 0x01);
        }
    };
    const Packs::Pack* packPtr = &pack;
    auto boot = [&](int mapStart, bool add, const std::vector<uint8_t>* sram = nullptr,
                    std::optional<Games::Smb3MapProgress> progress = std::nullopt) {
        Machine m;
        m.r = std::make_unique<Rig>();
        m.r->relocate = false;
        m.r->mapStart = mapStart;
        m.r->mapsAdd = add;
        m.r->mapProgress = progress;
        std::shared_ptr<const Packs::Installed>* slot = &m.installed;
        m.r->beforeCart = [packPtr, slot](Rig& rig) {
            std::string error;
            *slot = Packs::Installed::Install(*packPtr, rig.bus, error);
            if (*slot) rig.maps = (*slot)->Smb3Maps();
            else std::fprintf(stderr, "install: %s\n", error.c_str());
        };
        if (!m.r->Boot() || !m.installed) std::exit(1);
        if (sram) std::copy(sram->begin(), sram->end(), m.r->bus.SRAMData());
        m.r->bus.Write8(0x70000E, 0x00);
        m.r->cart->DebugLaunchFromGameSelect(0x08, sram ? 0x04 : 0x00, 0x00);
        for (int f = 0; f < 2400 && m.W(0x0103) == 0; ++f) m.r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
        m.Idle();
        return m;
    };
    char text[256];

    { // A.
        Machine m = boot(0, false);
        report(m.MapNow() == 0 && m.r->bus.RomPatched(), "A: a new game starts on Start, laid over the ROM");
        m.Stand({0, 4, 2});
        m.Enter();
        m.Idle();
        std::snprintf(text, sizeof text, "A: Start's 1-1 leads to the node World 3 (map %d, world byte %u, ROM view %s) on 3-1's square (%s)",
                      m.MapNow() + 1, m.W(Ram::Global_CurrentWorld) + 1u, m.r->bus.RomPatched() ? "PATCHED" : "the cartridge's",
                      m.At(arrive3) ? "there" : "NOT there");
        report(m.MapNow() == 1 && m.W(Ram::Global_CurrentWorld) == 2 && !m.r->bus.RomPatched() && m.At(arrive3), text);
        m.Enter();
        m.EndLevel(false, true);
        m.Idle();
        std::snprintf(text, sizeof text, "A: Bowser beaten on World 3 leads on to Last (map %d, world byte %u, ROM view %s)",
                      m.MapNow() + 1, m.W(Ram::Global_CurrentWorld) + 1u, m.r->bus.RomPatched() ? "patched" : "NOT patched");
        report(m.MapNow() == 2 && m.W(Ram::Global_CurrentWorld) == 3 && m.r->bus.RomPatched(), text);
    }
    { // B.
        Machine m = boot(0, false);
        const uint8_t lives = m.W(Ram::Level_Player_MariosLives);
        m.Stand({0, 8, 2});
        m.Enter();
        for (int f = 0; f < 300; ++f) m.r->Frame(0, false);
        const uint32_t level = m.W(0x1EBB) | (m.W(0x1EBC) << 8) | (m.W(0x1EBD) << 16);
        std::snprintf(text, sizeof text, "B: Start's 1-2 plays the pipe level first (level $%06X, want $%06X)", level, pipeLevel);
        report(!m.OnMap() && level == pipeLevel, text);
        m.EndLevel(true);
        m.Idle();
        std::snprintf(text, sizeof text, "B: a death there leaves the link untaken (map %d, lives %u -> %u)", m.MapNow() + 1, lives,
                      m.W(Ram::Level_Player_MariosLives));
        report(m.MapNow() == 0 && m.W(Ram::Level_Player_MariosLives) == lives - 1, text);
        for (int f = 0; f < 120; ++f) m.r->Frame(0, false);
        m.Stand({0, 8, 2});
        m.Enter();
        m.EndLevel(false);
        m.Idle();
        std::snprintf(text, sizeof text, "B: a clear takes it, to Last (map %d, world byte %u) on its 1-3 square (%s)", m.MapNow() + 1,
                      m.W(Ram::Global_CurrentWorld) + 1u, m.At(arriveLast) ? "there" : "NOT there");
        report(m.MapNow() == 2 && m.W(Ram::Global_CurrentWorld) == 3 && m.At(arriveLast), text);
    }
    { // C.
        Machine m = boot(2, false);
        constexpr uint32_t kClearByte = 0x1D0A; // row 2, column 10: bit $80
        m.Poke(kClearByte, static_cast<uint8_t>(m.W(kClearByte) | 0x80));
        m.Poke(0x073D, 0x01);
        m.Stand({0, 12, 8});
        int f = 0;
        for (; f < 6000 && !(m.MapNow() == -1 && m.OnMap()); ++f) m.r->Frame((f % 30) < 2 ? Soup::Input::kA : 0, false);
        std::snprintf(text, sizeof text, "C: the throne room past the campaign's end is the cartridge's world 5 (map %d, world byte %u, ROM view %s)",
                      m.MapNow() + 1, m.W(Ram::Global_CurrentWorld) + 1u, m.r->bus.RomPatched() ? "PATCHED" : "the cartridge's");
        report(m.MapNow() == -1 && m.W(Ram::Global_CurrentWorld) == 4 && !m.r->bus.RomPatched(), text);
        std::optional<Games::Smb3MapProgress> saved;
        m.r->mapProgressSaved = [&saved](const Games::Smb3MapProgress& progress) { saved = progress; };
        m.r->Frame(0, false);
        m.r->cart->Smb3().DebugCallRoutine(0x00922D); // SMB3_SaveGame_Main
        namespace Ex = Games::SMAS::EnhancedSave;
        const uint8_t valid = m.r->bus.Read8(Ex::Block(0) + Ex::kSmb3PackMapValid);
        const bool kept = saved && saved->clears.size() == 3 && (saved->clears[2][0x0A] & 0x80);
        std::snprintf(text, sizeof text, "C: the save there reports the cartridge's worlds (map %d, valid $%02X) with Last's clears (%s)",
                      saved ? saved->map + 1 : -98, valid, kept ? "kept" : "NOT kept");
        report(saved && saved->map == -1 && valid == 0x02 && kept, text);
        if (saved) {
            const std::vector<uint8_t> sram(m.r->bus.SRAMData(), m.r->bus.SRAMData() + m.r->bus.SRAMSize());
            Machine again = boot(0, false, &sram, saved);
            const std::optional<Games::Smb3MapProgress> now = again.r->cart->Smb3().PackMapProgress();
            std::snprintf(text, sizeof text, "C: a fresh machine resumes in the cartridge's world %u (map %d, ROM view %s), Last's clears %s",
                          again.W(Ram::Global_CurrentWorld) + 1u, again.MapNow() + 1, again.r->bus.RomPatched() ? "PATCHED" : "the cartridge's",
                          now && now->clears.size() == 3 && (now->clears[2][0x0A] & 0x80) ? "kept" : "NOT kept");
            report(again.OnMap() && again.MapNow() == -1 && again.W(Ram::Global_CurrentWorld) == 4 && !again.r->bus.RomPatched() && now &&
                       now->clears.size() == 3 && (now->clears[2][0x0A] & 0x80),
                   text);
        }
    }
    { // D.
        Machine m = boot(-1, true);
        std::snprintf(text, sizeof text, "D: Add mode's new game is the cartridge's world %u (map %d, ROM view %s)",
                      m.W(Ram::Global_CurrentWorld) + 1u, m.MapNow() + 1, m.r->bus.RomPatched() ? "PATCHED" : "the cartridge's");
        report(m.OnMap() && m.MapNow() == -1 && m.W(Ram::Global_CurrentWorld) == 0 && !m.r->bus.RomPatched(), text);
        Machine e = boot(0, true);
        e.Stand({0, 4, 2});
        e.Enter();
        e.Idle();
        std::snprintf(text, sizeof text, "D: in Add mode the link to World 3 leaves the pack (map %d, world byte %u, ROM view %s) on 3-1's square (%s)",
                      e.MapNow() + 1, e.W(Ram::Global_CurrentWorld) + 1u, e.r->bus.RomPatched() ? "PATCHED" : "the cartridge's",
                      e.At(arrive3) ? "there" : "NOT there");
        report(e.MapNow() == -1 && e.W(Ram::Global_CurrentWorld) == 2 && !e.r->bus.RomPatched() && e.At(arrive3), text);
    }
    std::printf("\nMAP-CAMPAIGN: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// A machine on a pack's maps, for the map probes (--map-hub, --map-sprites):
// booted onto SMB3's map with the pack installed, and the moves they share.
struct MapMachine {
    std::unique_ptr<Rig> r;
    std::shared_ptr<const Packs::Installed> installed;
    uint8_t W(uint32_t a) const { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); }
    void Poke(uint32_t a, uint8_t v) { r->bus.Write8(0x7E0000u | (a & 0xFFFF), v); }
    int MapNow() const {
        const std::optional<Games::Smb3MapProgress> p = r->cart->Smb3().PackMapProgress();
        return p ? p->map : -99;
    }
    bool OnMap() const { return r->cart->ActiveGameX2() == 0x08 && W(Games::SMB3::Ram::Overworld_CurrentProcess) == 0x0D; }
    bool Idle() {
        for (int f = 0; f < 3000 && !(OnMap() && W(Games::SMB3::Ram::Overworld_CurrentWarpWhistleState) == 0); ++f) r->Frame(0, false);
        return OnMap();
    }
    void Stand(const Packs::MapCell& c) {
        Poke(Games::SMB3::Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>(c.column << 4));
        Poke(Games::SMB3::Ram::Overworld_Mario_XPosHi, c.screen);
        Poke(Games::SMB3::Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(c.row << 4));
        r->Frame(0, false);
    }
    void Enter() {
        for (int f = 0; f < 600 && OnMap(); ++f) r->Frame((f % 20) < 2 ? Soup::Input::kA : 0, false);
    }
    bool At(const Packs::MapCell& c) const {
        return W(Games::SMB3::Ram::Overworld_Mario_XPosHi) == c.screen && W(Games::SMB3::Ram::Overworld_Mario_XPosLo) == (c.column << 4) &&
               W(Games::SMB3::Ram::Overworld_Mario_YPosLo) == (c.row << 4);
    }
    void Whistle() {
        // SMB3_WarpWhistleState00's work, as the item leaves it: the wind
        // from the left ($58 = 0) at DATA_21E58F's height, then state 1.
        Poke(0x58, 0x00);
        Poke(Games::SMB3::Ram::Level_NorSpr_YPosHi, r->bus.Read8(0x21E58F));
        Poke(Games::SMB3::Ram::Overworld_CurrentWarpWhistleState, 0x01);
        for (int f = 0; f < 3000 && !(W(Games::SMB3::Ram::Global_CurrentWorld) == 0x08 && Idle()); ++f) r->Frame(0, false);
    }
    static MapMachine Boot(const Packs::Pack& pack, int mapStart, bool addMode,
                           std::optional<Games::Smb3MapProgress> progress = std::nullopt,
                           const std::vector<uint8_t>* sram = nullptr, uint8_t world = 0) {
        MapMachine m;
        m.r = std::make_unique<Rig>();
        m.r->relocate = false;
        m.r->mapStart = mapStart;
        m.r->mapsAdd = addMode;
        m.r->mapProgress = progress;
        std::shared_ptr<const Packs::Installed>* slot = &m.installed;
        const Packs::Pack* packPtr = &pack;
        m.r->beforeCart = [packPtr, slot](Rig& rig) {
            std::string error;
            *slot = Packs::Installed::Install(*packPtr, rig.bus, error);
            if (*slot) rig.maps = (*slot)->Smb3Maps();
            else std::fprintf(stderr, "install: %s\n", error.c_str());
        };
        if (!m.r->Boot() || !m.installed) std::exit(1);
        if (sram) std::copy(sram->begin(), sram->end(), m.r->bus.SRAMData());
        m.r->bus.Write8(0x70000E, 0x00);
        m.r->cart->DebugLaunchFromGameSelect(0x08, world, 0x00); // (a resumed file: the world game select shows)
        for (int f = 0; f < 2400 && m.W(0x0103) == 0; ++f) m.r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
        m.Idle();
        return m;
    }
    std::vector<uint8_t> Sprites() const {
        std::vector<uint8_t> out;
        for (uint32_t x = 0; x < 0x38; ++x) out.push_back(W(Games::SMB3::Ram::Overworld_OWSpr_InitialYPosLo + x));
        return out;
    }
};

// --map-hub: the warp-zone hub (E3 step 4). The whistle is staged as its
// first state leaves it (state 1, the wind's side and height set), from a
// game's first map; three packs on fresh machines:
//  A. Add mode with a hub (World 9's copy, its pipe to world 4 a link to "Bonus",
//     arriving on Bonus's 1-3 square): a new game is the cartridge's world
//     1; the whistle brings the hub (laid over the ROM) with the player on
//     world 1's landing square; its link leads into Bonus; and, whistled
//     again from world 1, a cartridge pipe on it leads to the cartridge's
//     world 3.
//  B. Add mode with no hub: the whistle brings the cartridge's warp zone.
//  C. Replace mode with no hub, from the pack's first map: the cartridge's
//     warp zone, whose pipe to world 2 leads to the pack's map in world 2's
//     slot.
int RunMapHub() {
    namespace Ram = Games::SMB3::Ram;
    Packs::Pack add, bare, replace;
    Packs::MapCell landing1, linkPipe, world3Pipe, world2Pipe, arriveBonus;
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        landing1 = {0, static_cast<uint8_t>(scratch.bus.Read8(0x21E5A7) >> 4), static_cast<uint8_t>(scratch.bus.Read8(0x21E595) >> 4)};
        std::optional<Packs::Map> hub = Packs::Smb3VanillaMap(scratch.bus, 8, "Hub");
        std::optional<Packs::Map> bonus = Packs::Smb3VanillaMap(scratch.bus, 0, "Bonus");
        std::optional<Packs::Map> second = Packs::Smb3VanillaMap(scratch.bus, 1, "Second");
        if (!hub || !bonus || !second) return 1;
        const Packs::PanelResolver resolve = Packs::VanillaPanels(scratch.bus);
        auto pipeTo = [&](const Packs::Map& m, uint8_t world) {
            for (const Packs::MapPanel& panel : m.panels) {
                uint8_t to = 0xFF;
                uint32_t ignored = 0;
                std::string why;
                if (resolve(panel.content, to, ignored, ignored, why) && to == world) return panel.cell;
            }
            return Packs::MapCell{0xFF, 0, 0};
        };
        world3Pipe = pipeTo(*hub, 2);
        world2Pipe = pipeTo(*hub, 1);
        linkPipe = pipeTo(*hub, 3); // the pipe to world 4, made a link
        for (const Randomizer::LevelEntry& level : Randomizer::Levels(3)) {
            if (level.world == 0 && level.level == 2) {
                arriveBonus = {static_cast<uint8_t>((level.id & 0xFF) >> 4), static_cast<uint8_t>(level.id & 0x0F),
                               static_cast<uint8_t>((level.id >> 8) & 0x0F)};
            }
        }
        Packs::Map linked = *hub;
        for (Packs::MapPanel& panel : linked.panels) {
            if (panel.cell != linkPipe) continue;
            panel.content = {};
            panel.content.kind = Packs::PanelContent::Kind::MapLink;
            panel.content.level = "Bonus";
            panel.content.arrive = true;
            panel.content.to = arriveBonus;
        }
        second->style.levelsWorld = 1;
        // Bonus counts as world 3, so that Replace mode's rule (a cartridge
        // pipe to a world goes to the pack's map in its slot) would catch
        // the hub's pipe to world 3; Add mode's must not.
        Packs::Map bonus3 = *bonus;
        bonus3.style.levelsWorld = 2;
        add.id = "smb3probe-map-hub-add";
        add.mapMode = Packs::MapMode::Add;
        add.maps = {linked, bonus3};
        bare.id = "smb3probe-map-hub-bare";
        bare.mapMode = Packs::MapMode::Add;
        bare.maps = {*bonus};
        replace.id = "smb3probe-map-hub-replace";
        replace.maps = {*bonus, *second};
    }
    std::printf("whistle from world 1 lands on screen 0, column %u, row %u; hub pipes: link (%u,%u,%u), world 3 (%u,%u,%u), world 2 (%u,%u,%u)\n",
                landing1.column, landing1.row, linkPipe.screen, linkPipe.column, linkPipe.row, world3Pipe.screen, world3Pipe.column,
                world3Pipe.row, world2Pipe.screen, world2Pipe.column, world2Pipe.row);
    int failures = 0;
    auto report = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    char text[256];
    { // A.
        MapMachine m = MapMachine::Boot(add, -1, true);
        report(m.MapNow() == -1 && m.W(Ram::Global_CurrentWorld) == 0 && !m.r->bus.RomPatched(), "A: Add mode's new game is the cartridge's world 1");
        m.Whistle();
        std::snprintf(text, sizeof text, "A: the whistle brings the pack's hub (map %d, world byte %u, ROM view %s), on world 1's landing square (%s)",
                      m.MapNow() + 1, m.W(Ram::Global_CurrentWorld) + 1u, m.r->bus.RomPatched() ? "patched" : "NOT patched",
                      m.At(landing1) ? "there" : "NOT there");
        report(m.OnMap() && m.MapNow() == 0 && m.W(Ram::Global_CurrentWorld) == 8 && m.r->bus.RomPatched() && m.At(landing1), text);
        m.Stand(linkPipe);
        m.Enter();
        m.Idle();
        std::snprintf(text, sizeof text, "A: its link pipe leads into Bonus (map %d, world byte %u) on its 1-3 square (%s)", m.MapNow() + 1,
                      m.W(Ram::Global_CurrentWorld) + 1u, m.At(arriveBonus) ? "there" : "NOT there");
        report(m.MapNow() == 1 && m.W(Ram::Global_CurrentWorld) == 2 && m.r->bus.RomPatched() && m.At(arriveBonus), text);
    }
    { // A, again: a cartridge pipe on the hub.
        MapMachine m = MapMachine::Boot(add, -1, true);
        m.Whistle();
        m.Stand(world3Pipe);
        m.Enter();
        m.Idle();
        std::snprintf(text, sizeof text, "A: on the hub, the cartridge's pipe to world 3 is the cartridge's world 3 (map %d, world byte %u, ROM view %s)",
                      m.MapNow() + 1, m.W(Ram::Global_CurrentWorld) + 1u, m.r->bus.RomPatched() ? "PATCHED" : "the cartridge's");
        report(m.MapNow() == -1 && m.W(Ram::Global_CurrentWorld) == 2 && !m.r->bus.RomPatched(), text);
    }
    { // B.
        MapMachine m = MapMachine::Boot(bare, -1, true);
        m.Whistle();
        std::snprintf(text, sizeof text, "B: with no hub, the whistle brings the cartridge's warp zone (map %d, world byte %u, ROM view %s)",
                      m.MapNow() + 1, m.W(Ram::Global_CurrentWorld) + 1u, m.r->bus.RomPatched() ? "PATCHED" : "the cartridge's");
        report(m.OnMap() && m.MapNow() == -1 && m.W(Ram::Global_CurrentWorld) == 8 && !m.r->bus.RomPatched() && m.At(landing1), text);
    }
    { // C.
        MapMachine m = MapMachine::Boot(replace, 0, false);
        m.Whistle();
        std::snprintf(text, sizeof text, "C: Replace mode, no hub: the whistle from the pack's map brings the cartridge's warp zone (map %d, ROM view %s)",
                      m.MapNow() + 1, m.r->bus.RomPatched() ? "PATCHED" : "the cartridge's");
        report(m.OnMap() && m.MapNow() == -1 && m.W(Ram::Global_CurrentWorld) == 8 && !m.r->bus.RomPatched(), text);
        m.Stand(world2Pipe);
        m.Enter();
        m.Idle();
        std::snprintf(text, sizeof text, "C: its pipe to world 2 leads to the pack's map in world 2's slot (map %d, world byte %u, ROM view %s)",
                      m.MapNow() + 1, m.W(Ram::Global_CurrentWorld) + 1u, m.r->bus.RomPatched() ? "patched" : "NOT patched");
        report(m.MapNow() == 1 && m.W(Ram::Global_CurrentWorld) == 1 && m.r->bus.RomPatched(), text);
    }
    std::printf("\nMAP-HUB: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// --map-sprites: map sprites that remember (E3 step 5). Two maps, A (world
// 1's copy) and B (world 2's), each with a level panel made a link to the
// other. A's sprite bytes ($1EED-$1F24) are changed -- a sprite moved, one
// removed, as a beaten or wandering Hammer Bro leaves them -- and A is left:
//  - B, entered for the first time, has its own fresh sprites;
//  - A, come back to, has them as they were left;
//  - saved on B and resumed on a fresh machine, A still has them;
//  - left by the whistle (whose wind clears every sprite ID first) for the
//    cartridge's warp zone and its pipe into B, and come back to, the same.
int RunMapSprites() {
    namespace Ram = Games::SMB3::Ram;
    Packs::Pack pack;
    pack.id = "smb3probe-map-sprites";
    Packs::MapCell toB, toA, world2Pipe;
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        std::optional<Packs::Map> a = Packs::Smb3VanillaMap(scratch.bus, 0, "A");
        std::optional<Packs::Map> b = Packs::Smb3VanillaMap(scratch.bus, 1, "B");
        std::optional<Packs::Map> warp = Packs::Smb3VanillaMap(scratch.bus, 8, "");
        if (!a || !b || !warp) return 1;
        auto firstLevel = [](uint8_t world) {
            for (const Randomizer::LevelEntry& level : Randomizer::Levels(3)) {
                if (level.world == world && level.kind == Randomizer::LevelKind::Normal) {
                    return Packs::MapCell{static_cast<uint8_t>((level.id & 0xFF) >> 4), static_cast<uint8_t>(level.id & 0x0F),
                                          static_cast<uint8_t>((level.id >> 8) & 0x0F)};
                }
            }
            return Packs::MapCell{};
        };
        toB = firstLevel(0);
        toA = firstLevel(1);
        auto link = [](Packs::Map& m, const Packs::MapCell& cell, const char* to) {
            for (Packs::MapPanel& panel : m.panels) {
                if (panel.cell != cell) continue;
                panel.content = {};
                panel.content.kind = Packs::PanelContent::Kind::MapLink;
                panel.content.level = to;
            }
        };
        link(*a, toB, "B");
        link(*b, toA, "A");
        const Packs::PanelResolver resolve = Packs::VanillaPanels(scratch.bus);
        for (const Packs::MapPanel& panel : warp->panels) {
            uint8_t to = 0xFF;
            uint32_t ignored = 0;
            std::string why;
            if (resolve(panel.content, to, ignored, ignored, why) && to == 1) world2Pipe = panel.cell;
        }
        pack.maps = {*a, *b};
    }
    int failures = 0;
    auto report = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    auto take = [](MapMachine& m, const Packs::MapCell& cell) {
        m.Stand(cell);
        m.Enter();
        m.Idle();
    };
    auto differ = [](const std::vector<uint8_t>& x, const std::vector<uint8_t>& y) {
        int n = 0;
        for (size_t i = 0; i < x.size() && i < y.size(); ++i) n += x[i] != y[i] ? 1 : 0;
        return n;
    };
    // B's fresh sprites, from a machine started on it.
    const std::vector<uint8_t> freshB = MapMachine::Boot(pack, 1, false).Sprites();
    MapMachine m = MapMachine::Boot(pack, 0, false);
    const std::vector<uint8_t> freshA = m.Sprites();
    // The change: slot 3 moved to screen 1, column 7, row 4 (a sprite there
    // or not, its bytes are kept the same), slot 2's ID gone.
    std::vector<uint8_t> changed = freshA;
    changed[0x00 + 3] = 0x40;
    changed[0x0E + 3] = 0x70;
    changed[0x1C + 3] = 0x01;
    changed[0x2A + 2] = 0x00;
    for (uint32_t x = 0; x < 0x38; ++x) m.Poke(Ram::Overworld_OWSpr_InitialYPosLo + x, changed[x]);
    take(m, toB);
    char text[200];
    std::snprintf(text, sizeof text, "B entered first has its own fresh sprites (map %d, %d of 56 bytes differ from a start on B)",
                  m.MapNow() + 1, differ(m.Sprites(), freshB));
    report(m.MapNow() == 1 && m.Sprites() == freshB, text);
    take(m, toA);
    std::snprintf(text, sizeof text, "A come back to has its sprites as they were left (map %d, %d of 56 bytes differ)", m.MapNow() + 1,
                  differ(m.Sprites(), changed));
    report(m.MapNow() == 0 && m.Sprites() == changed && changed != freshA, text);
    take(m, toB);
    std::optional<Games::Smb3MapProgress> saved;
    m.r->mapProgressSaved = [&saved](const Games::Smb3MapProgress& progress) { saved = progress; };
    m.r->Frame(0, false);
    m.r->cart->Smb3().DebugCallRoutine(0x00922D); // SMB3_SaveGame_Main
    report(saved && saved->map == 1 && saved->sprites.size() == 2 && saved->sprites[0] == changed,
           "the save on B carries A's sprites as they were left");
    if (saved) {
        const std::vector<uint8_t> sram(m.r->bus.SRAMData(), m.r->bus.SRAMData() + m.r->bus.SRAMSize());
        MapMachine again = MapMachine::Boot(pack, 0, false, saved, &sram);
        const bool onB = again.MapNow() == 1;
        take(again, toA);
        std::snprintf(text, sizeof text, "a fresh machine resumed on B (%s), then A: its sprites as they were left (%d of 56 bytes differ)",
                      onB ? "yes" : "NO", differ(again.Sprites(), changed));
        report(onB && again.MapNow() == 0 && again.Sprites() == changed, text);
    }
    // The whistle from A (no hub: the cartridge's warp zone), its pipe into B, and back.
    take(m, toA);
    m.Whistle();
    const bool zone = m.W(Ram::Global_CurrentWorld) == 0x08 && m.MapNow() == -1;
    take(m, world2Pipe);
    take(m, toA);
    std::snprintf(text, sizeof text, "left by the whistle (%s), A come back to through B has its sprites as they were (%d of 56 bytes differ)",
                  zone ? "the cartridge's warp zone" : "NOT the warp zone", differ(m.Sprites(), changed));
    report(zone && m.MapNow() == 0 && m.Sprites() == changed, text);
    std::printf("\nMAP-SPRITES: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// --map-e3: E3's done-when (docs/EDITOR_PLAN.md). Twelve maps: Map 1-11
// copies of worlds 1-7 in turn, Maps 3, 6 and 9 fifteen screens wide (screen
// 0's panels on screens 0 and 14, their links and arrivals on screen 14), each
// with a link forward and one back, every link arriving on a square of its
// map; and Map 12, a node (the cartridge's world 4), Map 11's forward link.
// On each map the walk marks a panel cleared and moves a map sprite; then:
//  Replace mode: forward from Map 1 to Map 11, back to Map 1 -- every map as
//    it was left, its layout its own, the player on the link's square --
//    saved on Map 9 (wide) and resumed there on a fresh machine; then on to
//    the node, saved there and resumed with every map's progress.
//  Add mode, the same maps and a hub (World 9's copy, its pipe to world 4 a
//    link to Map 1): the cartridge's world 1, the whistle into the hub, the
//    walk to the node -- which is the cartridge's world 4 -- saved there and
//    resumed with every map's progress, and the whistle back to Map 1 as it
//    was left.
int RunMapE3() {
    namespace Ram = Games::SMB3::Ram;
    constexpr int kOwn = 11;
    auto wide = [](int i) { return i == 2 || i == 5 || i == 8; };
    Packs::Pack replace;
    replace.id = "smb3probe-map-e3";
    struct Spots {
        Packs::MapCell forward, back, arrive, mark;
    };
    std::vector<Spots> spots(kOwn + 1);
    Packs::Map hub;
    Packs::MapCell hubPipe;
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        auto cellOf = [](uint16_t id, uint8_t screen) {
            return Packs::MapCell{static_cast<uint8_t>(screen + ((id & 0xFF) >> 4)), static_cast<uint8_t>(id & 0x0F),
                                  static_cast<uint8_t>((id >> 8) & 0x0F)};
        };
        for (int i = 0; i <= kOwn; ++i) {
            const uint8_t world = static_cast<uint8_t>(i == kOwn ? 3 : i % 7);
            std::optional<Packs::Map> map = Packs::Smb3VanillaMap(scratch.bus, world, "Map " + std::to_string(i + 1));
            if (!map) return 1;
            std::vector<uint16_t> ids;
            for (const Randomizer::LevelEntry& level : Randomizer::Levels(3)) {
                bool covered = false;
                for (const Packs::MapSprite& sprite : map->sprites) {
                    covered = covered || (sprite.id != 0 && (sprite.x >> 4) == (level.id & 0xFF) && (sprite.y >> 4) == ((level.id >> 8) & 0x0F));
                }
                if (level.world == world && level.kind == Randomizer::LevelKind::Normal && !covered) ids.push_back(level.id);
            }
            if (ids.size() < 4 || (wide(i) && ((ids[0] | ids[1] | ids[2]) & 0xF0) != 0)) {
                std::fprintf(stderr, "world %u: too few level panels (screen 0's, for a wide map)\n", world + 1u);
                return 1;
            }
            const uint8_t far = wide(i) ? 14 : 0;
            spots[static_cast<size_t>(i)] = {cellOf(ids[0], far), cellOf(ids[1], far), cellOf(ids[2], far), cellOf(ids[3], 0)};
            if (i == kOwn) {
                map->cartridgeWorld = static_cast<int8_t>(world);
                replace.maps.push_back(std::move(*map));
                continue;
            }
            map->label = std::to_string((i + 1) % 10);
            if (wide(i)) {
                const std::vector<uint8_t> screen(map->layout.begin(), map->layout.begin() + Packs::Map::kScreenBytes);
                std::erase_if(map->panels, [](const Packs::MapPanel& p) { return p.cell.screen != 0; });
                for (Packs::MapSprite& sprite : map->sprites) {
                    if (sprite.x >= 0x100) sprite = {};
                }
                map->screens = 15;
                map->layout.clear();
                for (int k = 0; k < 15; ++k) map->layout.insert(map->layout.end(), screen.begin(), screen.end());
                map->cameraCap = 0xF0;
                const std::vector<Packs::MapPanel> first = map->panels;
                for (Packs::MapPanel panel : first) {
                    if (panel.cell.screen != 0) continue;
                    panel.cell.screen = 14;
                    map->panels.push_back(panel);
                }
            }
            for (Packs::MapPanel& panel : map->panels) {
                const bool forward = panel.cell == spots[static_cast<size_t>(i)].forward;
                const bool back = panel.cell == spots[static_cast<size_t>(i)].back && i > 0;
                if (!forward && !back) continue;
                panel.content = {};
                panel.content.kind = Packs::PanelContent::Kind::MapLink;
                panel.content.level = "Map " + std::to_string(forward ? i + 2 : i);
                panel.content.arrive = true;
            }
            replace.maps.push_back(std::move(*map));
        }
        // The arrivals, now every map's spots are known.
        for (int i = 0; i < kOwn; ++i) {
            for (Packs::MapPanel& panel : replace.maps[static_cast<size_t>(i)].panels) {
                if (panel.content.kind != Packs::PanelContent::Kind::MapLink) continue;
                const int to = panel.content.level == "Map " + std::to_string(i + 2) ? i + 1 : i - 1;
                panel.content.to = spots[static_cast<size_t>(to)].arrive;
            }
        }
        std::optional<Packs::Map> warp = Packs::Smb3VanillaMap(scratch.bus, 8, "Hub");
        if (!warp) return 1;
        hub = *warp;
        const Packs::PanelResolver resolve = Packs::VanillaPanels(scratch.bus);
        for (Packs::MapPanel& panel : hub.panels) {
            uint8_t to = 0xFF;
            uint32_t ignored = 0;
            std::string why;
            if (!resolve(panel.content, to, ignored, ignored, why) || to != 3 || hubPipe.row != 0) continue; // (the first: the pipe, not a landing dot)
            hubPipe = panel.cell;
            panel.content = {};
            panel.content.kind = Packs::PanelContent::Kind::MapLink;
            panel.content.level = "Map 1";
            panel.content.arrive = true;
            panel.content.to = spots[0].arrive;
        }
    }
    Packs::Pack add = replace;
    add.id = "smb3probe-map-e3-add";
    add.mapMode = Packs::MapMode::Add;
    add.maps.push_back(hub);
    {
        std::string error;
        for (const Packs::Pack* p : {&replace, &add}) {
            const std::filesystem::path dir = std::filesystem::temp_directory_path() / p->id;
            if (!Packs::Save(*p, dir, error) || !Packs::Load(dir, error)) {
                std::fprintf(stderr, "the pack does not save and load: %s\n", error.c_str());
                return 1;
            }
            std::filesystem::remove_all(dir);
        }
    }

    int failures = 0;
    auto report = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    // What each map should keep: its clears and sprites as the walk left them.
    std::vector<std::vector<uint8_t>> keptClears(kOwn), keptSprites(kOwn);
    auto progress = [](MapMachine& m) { return m.r->cart->Smb3().PackMapProgress(); };
    auto onMap = [&](MapMachine& m, int i, const Packs::MapCell& at, const char* how) {
        const Packs::Map& map = replace.maps[static_cast<size_t>(i)];
        bool layout = true;
        for (uint32_t c = 0; c < 16; ++c) layout = layout && m.W(0x2110 + c) == map.layout[c];
        const int camera = m.W(0x0211) * 256 + m.W(0x0210);
        const int x = m.W(Ram::Overworld_Mario_XPosHi) * 256 + m.W(Ram::Overworld_Mario_XPosLo);
        const bool seen = x >= camera && x + 16 <= camera + 256;
        const int now = m.MapNow();
        const bool node = i == kOwn;
        const bool ok = now == i && layout && m.At(at) && seen && m.r->bus.RomPatched() == !node;
        if (!ok) {
            std::printf("FAIL  %s: Map %d -- playing map %d, layout %s, player %s, camera X $%04X\n", how, i + 1, now + 1,
                        layout ? "its own" : "NOT its own", m.At(at) ? "on the square" : "NOT on the square", camera);
            ++failures;
        }
        return ok;
    };
    auto mark = [&](MapMachine& m, int i) {
        // A panel cleared (its bit, in the moved bitmap for a wide map) and
        // map sprite slot 4 moved.
        const Packs::MapCell& c = spots[static_cast<size_t>(i)].mark;
        const uint32_t base = wide(i) ? Games::Smb3MapOverlay::kWideClears : static_cast<uint32_t>(Ram::Overworld_LevelsClearedBits);
        const uint32_t at = base + static_cast<uint32_t>((c.screen << 4) | c.column);
        m.r->bus.Write8(0x7E0000u | (at & 0xFFFF), static_cast<uint8_t>(m.r->bus.Read8(0x7E0000u | (at & 0xFFFF)) |
                                                                       m.r->bus.Read8(0x21D788 + c.row - 2)));
        m.Poke(Ram::Overworld_OWSpr_InitialXPosLo + 4, static_cast<uint8_t>(0x30 + i));
        const std::optional<Games::Smb3MapProgress> p = progress(m);
        keptClears[static_cast<size_t>(i)] = p->clears[static_cast<size_t>(i)];
        keptSprites[static_cast<size_t>(i)] = p->sprites[static_cast<size_t>(i)];
    };
    auto take = [](MapMachine& m, const Packs::MapCell& cell) {
        m.Stand(cell);
        m.Enter();
        m.Idle();
    };
    auto everyMapKept = [&](MapMachine& m, const char* when) {
        const std::optional<Games::Smb3MapProgress> p = progress(m);
        int wrong = 0;
        for (int i = 0; i < kOwn; ++i) {
            const bool ok = p && p->clears.size() > static_cast<size_t>(i) && p->clears[static_cast<size_t>(i)] == keptClears[static_cast<size_t>(i)] &&
                            p->sprites[static_cast<size_t>(i)] == keptSprites[static_cast<size_t>(i)];
            wrong += ok ? 0 : 1;
        }
        char text[160];
        std::snprintf(text, sizeof text, "%s: every map's clears and sprites as the walk left them (%d of %d wrong)", when, wrong, kOwn);
        report(wrong == 0, text);
    };
    auto saveAndResume = [&](MapMachine& m, const Packs::Pack& pack, bool addMode, int startWorld) {
        std::optional<Games::Smb3MapProgress> saved;
        m.r->mapProgressSaved = [&saved](const Games::Smb3MapProgress& p) { saved = p; };
        m.r->Frame(0, false);
        m.r->cart->Smb3().DebugCallRoutine(0x00922D); // SMB3_SaveGame_Main
        m.r->mapProgressSaved = nullptr;
        const std::vector<uint8_t> sram(m.r->bus.SRAMData(), m.r->bus.SRAMData() + m.r->bus.SRAMSize());
        return MapMachine::Boot(pack, addMode ? -1 : 0, addMode, saved, &sram, static_cast<uint8_t>(startWorld));
    };
    char text[200];

    // Replace mode.
    {
        MapMachine m = MapMachine::Boot(replace, 0, false);
        report(m.MapNow() == 0 && m.r->bus.RomPatched(), "Replace: a new game starts on Map 1");
        mark(m, 0);
        int walked = 0;
        for (int i = 0; i + 1 < kOwn; ++i) {
            take(m, spots[static_cast<size_t>(i)].forward);
            if (!onMap(m, i + 1, spots[static_cast<size_t>(i + 1)].arrive, "forward")) break;
            mark(m, i + 1);
            ++walked;
        }
        std::snprintf(text, sizeof text, "Replace: forward from Map 1 to Map 11, each link on its square (%d of 10 steps)", walked);
        report(walked == 10, text);
        walked = 0;
        for (int i = kOwn - 1; i > 0; --i) {
            take(m, spots[static_cast<size_t>(i)].back);
            if (!onMap(m, i - 1, spots[static_cast<size_t>(i - 1)].arrive, "back")) break;
            const std::optional<Games::Smb3MapProgress> p = progress(m);
            if (p->clears[static_cast<size_t>(i - 1)] != keptClears[static_cast<size_t>(i - 1)] ||
                p->sprites[static_cast<size_t>(i - 1)] != keptSprites[static_cast<size_t>(i - 1)]) {
                std::printf("FAIL  back on Map %d: not as it was left\n", i);
                ++failures;
                break;
            }
            ++walked;
            if (i - 1 == 8) {
                // Saved on Map 9 (wide), resumed on a fresh machine.
                MapMachine again = saveAndResume(m, replace, false, 0);
                // (A resumed game starts on the map's start, as the cartridge's
                // worlds start on theirs.)
                const bool on = again.MapNow() == 8 && again.At(replace.maps[8].start) && again.r->bus.RomPatched();
                std::snprintf(text, sizeof text, "Replace: saved on Map 9 (15 screens), a fresh machine resumes there (map %d, player %s)",
                              again.MapNow() + 1, again.At(replace.maps[8].start) ? "on its start" : "NOT on its start");
                report(on, text);
                everyMapKept(again, "Replace: resumed on Map 9");
            }
        }
        std::snprintf(text, sizeof text, "Replace: back from Map 11 to Map 1, every map as it was left (%d of 10 steps)", walked);
        report(walked == 10, text);
        for (int i = 0; i + 1 < kOwn; ++i) take(m, spots[static_cast<size_t>(i)].forward);
        take(m, spots[kOwn - 1].forward);
        report(onMap(m, kOwn, spots[kOwn].arrive, "to the node"), "Replace: Map 11's link leads to the node, the cartridge's world 4, on its square");
        MapMachine again = saveAndResume(m, replace, false, 3);
        std::snprintf(text, sizeof text, "Replace: saved on the node, a fresh machine resumes there (map %d, world byte %u, ROM view %s)",
                      again.MapNow() + 1, again.W(Ram::Global_CurrentWorld) + 1u, again.r->bus.RomPatched() ? "PATCHED" : "the cartridge's");
        report(again.MapNow() == kOwn && again.W(Ram::Global_CurrentWorld) == 3 && !again.r->bus.RomPatched(), text);
        everyMapKept(again, "Replace: resumed on the node");
    }

    // Add mode.
    {
        for (auto& v : keptClears) v.clear();
        for (auto& v : keptSprites) v.clear();
        MapMachine m = MapMachine::Boot(add, -1, true);
        report(m.MapNow() == -1 && m.W(Ram::Global_CurrentWorld) == 0 && !m.r->bus.RomPatched(), "Add: a new game is the cartridge's world 1");
        m.Whistle();
        report(m.MapNow() == kOwn + 1 && m.r->bus.RomPatched(), "Add: the whistle brings the hub");
        take(m, hubPipe);
        report(onMap(m, 0, spots[0].arrive, "from the hub"), "Add: the hub's pipe leads to Map 1, on its square");
        mark(m, 0);
        int walked = 0;
        for (int i = 0; i + 1 < kOwn; ++i) {
            take(m, spots[static_cast<size_t>(i)].forward);
            if (!onMap(m, i + 1, spots[static_cast<size_t>(i + 1)].arrive, "forward")) break;
            mark(m, i + 1);
            ++walked;
        }
        std::snprintf(text, sizeof text, "Add: forward from Map 1 to Map 11 (%d of 10 steps)", walked);
        report(walked == 10, text);
        take(m, spots[kOwn - 1].forward);
        std::snprintf(text, sizeof text, "Add: the node is the cartridge's world 4 (map %d, world byte %u, ROM view %s), on its square (%s)",
                      m.MapNow() + 1, m.W(Ram::Global_CurrentWorld) + 1u, m.r->bus.RomPatched() ? "PATCHED" : "the cartridge's",
                      m.At(spots[kOwn].arrive) ? "there" : "NOT there");
        report(m.MapNow() == -1 && m.W(Ram::Global_CurrentWorld) == 3 && !m.r->bus.RomPatched() && m.At(spots[kOwn].arrive), text);
        MapMachine again = saveAndResume(m, add, true, 3);
        namespace Ex = Games::SMAS::EnhancedSave;
        std::snprintf(text, sizeof text, "Add: saved there ($%02X), a fresh machine resumes in the cartridge's world 4 (map %d, world byte %u)",
                      again.r->bus.Read8(Ex::Block(0) + Ex::kSmb3PackMapValid), again.MapNow() + 1, again.W(Ram::Global_CurrentWorld) + 1u);
        report(again.MapNow() == -1 && again.r->bus.Read8(Ex::Block(0) + Ex::kSmb3PackMapValid) == 0x02 && !again.r->bus.RomPatched(), text);
        everyMapKept(again, "Add: resumed in the cartridge's world");
        again.Whistle();
        take(again, hubPipe);
        const std::optional<Games::Smb3MapProgress> p = progress(again);
        const bool kept = p && p->clears[0] == keptClears[0] && p->sprites[0] == keptSprites[0];
        report(onMap(again, 0, spots[0].arrive, "whistled back") && kept, "Add: whistled back through the hub, Map 1 is as it was left");
    }
    std::printf("\nMAP-E3: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

// --map-music MAP.spc LEVEL.spc: a pack's music in SMB3 (E4 step 4b). World
// 1's map copied into a pack with MAP as its music, and 1-1 (the
// cartridge's, by its level data's address) given LEVEL; with the real
// engine and its audio rendered: MAP plays on the map, LEVEL in 1-1, and MAP
// again on the way back (the level's end staged). (Both songs are $02, the
// map's in the map bank and 1-1's in the level bank.) Then 1-2, a panel
// into SMB1's 1-1: the trip's game plays none of the map's music (a game
// switch clears it), and the map has it back after (the map's load sets it
// again). Then the same
// run with the same pack and no music: the game must end in the same state
// (all of WRAM), frame for frame the same length -- it cannot tell.
int RunMapMusic(const std::string& mapPath, const std::string& levelPath) {
    namespace Ram = Games::SMB3::Ram;
    auto load = [](const std::string& path, const char* name) {
        Packs::MusicFile f;
        f.name = name;
        std::FILE* in = std::fopen(path.c_str(), "rb");
        if (!in) {
            std::fprintf(stderr, "%s: cannot open\n", path.c_str());
            std::exit(1);
        }
        f.spc.resize(0x10200);
        f.spc.resize(std::fread(f.spc.data(), 1, f.spc.size(), in));
        std::fclose(in);
        return f;
    };
    const Packs::MusicFile mapFile = load(mapPath, "map.spc"), levelFile = load(levelPath, "level.spc");
    Packs::Pack withMusic, without;
    uint32_t level11 = 0;
    uint8_t mapSong = 0;
    {
        Rig scratch;
        if (!scratch.Boot()) return 1;
        std::optional<Packs::Map> w1 = Packs::Smb3VanillaMap(scratch.bus, 0, "Music");
        if (!w1) return 1;
        mapSong = w1->music;
        Packs::PanelContent oneOne;
        oneOne.vanilla = 0x0204;
        uint8_t tileset = 0;
        uint32_t sprites = 0;
        std::string why;
        Packs::VanillaPanels(scratch.bus)(oneOne, tileset, level11, sprites, why);
        for (Packs::MapPanel& p : w1->panels) {
            if (p.content.vanilla != 0x0208) continue;
            p.content.kind = Packs::PanelContent::Kind::OtherGame;
            p.content.game = Packs::Game::Smb1;
            p.content.world = 0;
            p.content.levelIndex = 0;
        }
        without.id = "smb3probe-map-music";
        without.maps = {*w1};
        withMusic = without;
        withMusic.musicFiles = {mapFile, levelFile};
        Packs::MusicChoice choice;
        choice.kind = Packs::MusicChoice::Kind::File;
        choice.file = mapFile.name;
        withMusic.maps[0].musicChoice = choice;
        choice.file = levelFile.name;
        withMusic.areaMusic = {{Packs::Game::Smb3, level11, choice}};
    }
    // Which file is playing: 1 the map's, 2 the level's, 0 none.
    auto which = [&](const std::shared_ptr<const std::vector<uint8_t>>& spc) {
        return !spc ? 0 : *spc == mapFile.spc ? 1 : *spc == levelFile.spc ? 2 : 3;
    };
    struct Result {
        uint8_t onMap = 0, inLevel = 0, back = 0, tripGame = 0, inTrip = 0, afterTrip = 0;
        int onMapFile = 0, inLevelFile = 0, backFile = 0, afterTripFile = 0;
        int frames = 0;
        std::vector<uint8_t> wram;
    };
    auto play = [&](const Packs::Pack& pack) {
        Result result;
        auto r = std::make_unique<Rig>();
        r->relocate = false;
        r->audio = true;
        std::shared_ptr<const Packs::Installed> installed;
        r->beforeCart = [&](Rig& rig) {
            std::string error;
            installed = Packs::Installed::Install(pack, rig.bus, error);
            if (installed) {
                rig.maps = installed->Smb3Maps();
                rig.areaMusic = installed->Smb3Music();
            }
        };
        if (!r->Boot() || !installed) std::exit(1);
        auto w8 = [&](uint32_t a) { return r->bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        auto poke = [&](uint32_t a, uint8_t v) { r->bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
        auto onMap = [&]() { return r->cart->ActiveGameX2() == 0x08 && w8(Ram::Overworld_CurrentProcess) == 0x0D; };
        auto frame = [&]() {
            r->Frame(0, false);
            ++result.frames;
        };
        r->bus.Write8(0x70000E, 0x00);
        r->cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
        for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) {
            r->Frame((f % 40) < 3 ? Soup::Input::kStart : 0, false);
            ++result.frames;
        }
        for (int f = 0; f < 3000 && !onMap(); ++f) frame();
        for (int f = 0; f < 120; ++f) frame(); // the map's song under way
        result.onMap = r->spy->ReplacingSong();
        result.onMapFile = which(r->spy->ReplacementSpc());
        poke(Ram::Overworld_Mario_XPosLo, 0x40);
        poke(Ram::Overworld_Mario_XPosHi, 0x00);
        poke(Ram::Overworld_Mario_YPosLo, 0x20);
        frame();
        for (int f = 0; f < 600 && onMap(); ++f) {
            r->Frame((f % 20) < 2 ? Soup::Input::kA : 0, false);
            ++result.frames;
        }
        for (int f = 0; f < 400; ++f) frame();
        result.inLevel = r->spy->ReplacingSong();
        result.inLevelFile = which(r->spy->ReplacementSpc());
        poke(0x0713, 0x00);
        poke(0x0014, 0x01);
        for (int f = 0; f < 3000 && !onMap(); ++f) frame();
        for (int f = 0; f < 120; ++f) frame();
        result.back = r->spy->ReplacingSong();
        result.backFile = which(r->spy->ReplacementSpc());
        // 1-2: the trip into SMB1, its level had a while, its end staged.
        poke(Ram::Overworld_Mario_XPosLo, 0x80);
        poke(Ram::Overworld_Mario_XPosHi, 0x00);
        poke(Ram::Overworld_Mario_YPosLo, 0x20);
        frame();
        for (int f = 0; f < 600 && !r->cart->InDetour(); ++f) {
            r->Frame((f % 20) < 2 ? Soup::Input::kA : 0, false);
            ++result.frames;
        }
        for (int f = 0; f < 400; ++f) frame();
        result.tripGame = r->cart->InDetour() ? r->cart->ActiveGameX2() : 0;
        result.inTrip = r->spy->ReplacingSong();
        poke(0x000F, 0x05);
        poke(0x0746, 0x05);
        for (int f = 0; f < 3000 && (r->cart->InDetour() || !onMap()); ++f) frame();
        for (int f = 0; f < 120; ++f) frame();
        result.afterTrip = r->spy->ReplacingSong();
        result.afterTripFile = which(r->spy->ReplacementSpc());
        result.wram.assign(r->bus.Wram(), r->bus.Wram() + 0x20000);
        return result;
    };
    const Result a = play(withMusic), b = play(without);
    int failures = 0;
    auto report = [&](bool ok, const std::string& what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };
    char text[256];
    static const char* const kWhich[] = {"nothing", "the map's file", "the level's file", "another"};
    std::snprintf(text, sizeof text, "on the map, its song ($%02X) is replaced by %s (replacing $%02X)", mapSong, kWhich[a.onMapFile], a.onMap);
    report(a.onMap == mapSong && mapSong != 0 && a.onMapFile == 1, text);
    std::snprintf(text, sizeof text, "in 1-1, its song by %s (replacing $%02X)", kWhich[a.inLevelFile], a.inLevel);
    report(a.inLevel != 0 && a.inLevelFile == 2, text);
    std::snprintf(text, sizeof text, "back on the map, by %s again (replacing $%02X)", kWhich[a.backFile], a.back);
    report(a.back == mapSong && a.backFile == 1, text);
    std::snprintf(text, sizeof text, "1-2's trip into SMB1 (game $%02X) plays none of it (replacing $%02X)", a.tripGame, a.inTrip);
    report(a.tripGame == 0x02 && a.inTrip == 0, text);
    std::snprintf(text, sizeof text, "and the map has it back after, by %s (replacing $%02X)", kWhich[a.afterTripFile], a.afterTrip);
    report(a.afterTrip == mapSong && a.afterTripFile == 1, text);
    std::snprintf(text, sizeof text, "without the music nothing is replaced ($%02X/$%02X/$%02X/$%02X/$%02X)", b.onMap, b.inLevel, b.back,
                  b.inTrip, b.afterTrip);
    report(b.onMap == 0 && b.inLevel == 0 && b.back == 0 && b.inTrip == 0 && b.afterTrip == 0 && b.tripGame == 0x02, text);
    int differ = 0;
    for (size_t i = 0; i < a.wram.size() && i < b.wram.size(); ++i) differ += a.wram[i] != b.wram[i] ? 1 : 0;
    std::snprintf(text, sizeof text, "the game cannot tell: the same length (%d and %d frames) and all of WRAM the same at the end (%d bytes differ)",
                  a.frames, b.frames, differ);
    report(a.frames == b.frames && differ == 0, text);
    std::printf("\nMAP-MUSIC: %s (%d failure%s)\n", failures ? "FAIL" : "PASS", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

int RunTrace(const std::string& scriptPath, int frames, const std::string& cols, const std::vector<int>& shots,
             const std::string& shotDir, int fcAtStart, bool suppressSprites, const std::string& seedFrom) {
    std::vector<ScriptLine> script;
    if (scriptPath.empty()) {
        script = DefaultTraceScript();
    } else {
        std::ifstream in(scriptPath);
        if (!in) {
            std::fprintf(stderr, "cannot read %s\n", scriptPath.c_str());
            return 2;
        }
        for (std::string line; std::getline(in, line);) {
            if (line.empty() || line[0] == '#') continue;
            int from = 0, to = 0;
            char buttons[32] = {};
            if (std::sscanf(line.c_str(), "%d %d %31s", &from, &to, buttons) == 3) {
                script.push_back({from, to, ParseButtons(buttons)});
            }
        }
    }
    std::vector<uint32_t> columns;
    for (size_t at = 0; at < cols.size();) {
        const size_t comma = cols.find(',', at);
        columns.push_back(std::strtoul(cols.substr(at, comma - at).c_str(), nullptr, 16));
        at = comma == std::string::npos ? cols.size() : comma + 1;
    }
    auto r = std::make_unique<Rig>();
    if (!r->Boot() || r->RunShellIntoSmb3(false) < 0) {
        std::fprintf(stderr, "SMB3 never launched\n");
        return 1;
    }
    Games::SMB3::Game& g = r->cart->Smb3();
    auto& bus = r->bus;
    // Start past the curtain, Start on the menu: world 1's map.
    int f = 0;
    for (; f < 900 && bus.Read8(0x0103) == 0; ++f) {
        const bool start = (f >= 300 && f < 304) || (f >= 500 && f < 504);
        r->Frame(start ? Soup::Input::kStart : 0, false);
    }
    // Into 1-1 the way a player gets there, as --check does: the map engine
    // (M6) hands Mario control (process $0D), Right, Right, Up, Up walk him
    // onto 1-1's panel, and A (below) enters it. (Until M6 the map engine
    // was a stub, and the map's exit was poked in: process $0F on the
    // panel. With the engine live, a poked $0F reaches its process table
    // before the loop's exit check sees it.)
    for (int i = 0; i < 400 && bus.Read8(Ram::Overworld_CurrentProcess) != 0x0D; ++i) r->Frame(0, false);
    const uint16_t walk[] = {Soup::Input::kRight, Soup::Input::kRight, Soup::Input::kUp, Soup::Input::kUp};
    for (uint16_t pad : walk) {
        for (int i = 0; i < 20; ++i) r->Frame(i < 4 ? pad : 0, false);
    }
    // t = 0 is the frame whose engine run placed the player ($B9 goes nonzero).
    bus.Write8(0xB9, 0x00);
    // --suppress-sprites: every normal sprite slot's status cleared after
    // each frame in a level, as smb3_player_probe.lua's SUPPRESS_SPRITES does
    // (M4's gate, before the port had sprites, ran this way).
    auto clearSprites = [&]() {
        if (!suppressSprites || bus.Read8(Ram::Global_TilesetFromHeader) == 0) return;
        for (uint32_t slot = 0; slot < 8; ++slot) bus.Write8(Ram::Level_NorSpr_CurrentStatus + slot, 0x00);
    };
    int waited = 0;
    for (; waited < 400 && bus.Read8(0xB9) == 0; ++waited) {
        r->Frame(waited < 4 ? Soup::Input::kA : 0, false);
        clearSprites();
    }
    if (bus.Read8(0xB9) == 0) {
        std::fprintf(stderr, "the level engine never placed the player\n");
        return 1;
    }
    // The frame counter's phase feeds the physics (acceleration steps on
    // some frames only), and its absolute value depends on how long the
    // title and map took, so --fc sets it: the cartridge's t = 0 value plus
    // one, because the port's main code sees the previous frame's count
    // (its VBlank increments after the main code; the console's NMI before).
    if (fcAtStart >= 0) bus.Write8(Ram::Global_FrameCounter, static_cast<uint8_t>(fcAtStart));
    // --seed-from LOG: the SEED line smb3_player_probe.lua logs at t = 0 --
    // the console's frame counter and its ten RNG bytes ($0782-$078B). Both
    // advance in the VBlank, which the port runs after its main code, so the
    // port starts one step ahead: the counter plus one, and one GetRand.
    if (!seedFrom.empty()) {
        std::ifstream in(seedFrom);
        bool seeded = false;
        for (std::string line; std::getline(in, line);) {
            const size_t at = line.find("SEED ");
            if (at == std::string::npos) continue;
            unsigned v[11] = {};
            if (std::sscanf(line.c_str() + at + 5, "%x %x %x %x %x %x %x %x %x %x %x", &v[0], &v[1], &v[2], &v[3],
                            &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10]) == 11) {
                bus.Write8(Ram::Global_FrameCounter, static_cast<uint8_t>(v[0] + 1));
                for (uint32_t i = 0; i < 10; ++i) bus.Write8(Ram::Global_RandomByte01 + i, static_cast<uint8_t>(v[1 + i]));
                g.DebugCallRoutine(0x22E103);  // SMB3_GetRand_Main
                seeded = true;
            }
            break;
        }
        if (!seeded) {
            std::fprintf(stderr, "no SEED line in %s\n", seedFrom.c_str());
            return 2;
        }
    }
    std::printf("HDR t");
    for (uint32_t c : columns) std::printf(" %04X", c);
    std::printf("\n");
    auto row = [&](int t) {
        std::printf("%03d", t);
        for (uint32_t c : columns) std::printf(" %02X", bus.Read8(c));
        std::printf("\n");
    };
    row(0);
    for (int t = 1; t < frames; ++t) {
        // Frame t's main code reads the pad the previous frame's VBlank
        // polled, so each pad goes in one frame early: row t's physics then
        // ran on the script's t, as on the console, whose NMI polls before
        // the main code. ($0017/$0018 in row t show the pad for t + 1.)
        uint16_t pad = 0;
        for (const ScriptLine& l : script) {
            if (t + 1 >= l.from && t + 1 < l.to) pad |= l.buttons;
        }
        const bool shot = std::find(shots.begin(), shots.end(), t) != shots.end();
        r->Frame(pad, shot);
        clearSprites();
        row(t);
        if (shot) {
            char path[512];
            // The state behind the shot too: <shot-dir>/smb3_trace_N/*.bin.
            char stateDir[512];
            std::snprintf(stateDir, sizeof stateDir, "%s/smb3_trace_%d", shotDir.c_str(), t);
            std::string mk = std::string("mkdir \"") + stateDir + "\" 2>nul";
            for (char& ch : mk) if (ch == '/') ch = '\\';
            std::system(mk.c_str());
            DumpState(*r, stateDir, "");
            std::snprintf(path, sizeof path, "%s/smb3_trace_%d.ppm", shotDir.c_str(), t);
            r->WritePpm(path);  // the framebuffer is 0x00BBGGRR
        }
    }
    std::printf("TRACE COMPLETE\n");
    for (const std::string& stub : g.StubsHit()) std::fprintf(stderr, "stub: %s\n", stub.c_str());
    return 0;
}

// --- --oracle-replay -------------------------------------------------------------------

std::vector<uint8_t> ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// Puts a dumped state into the rig: WRAM on the bus, and VRAM, CGRAM and
// OAM through their own ports (libSoup has no debug setters, and these are
// the hardware's way in), so the port's routine starts where the oracle's
// does. The PPU's port registers are left as the loading leaves them.
void LoadState(Rig& r, const std::string& dir, const char* prefix) {
    const std::vector<uint8_t> wram = ReadAll(dir + "/" + prefix + "wram.bin");
    for (uint32_t a = 0; a < wram.size() && a < 0x20000; ++a) r.bus.Write8(0x7E0000 + a, wram[a]);
    const std::vector<uint8_t> vram = ReadAll(dir + "/" + prefix + "vram.bin");
    r.bus.Write8(0x2115, 0x80);
    r.bus.Write8(0x2116, 0x00);
    r.bus.Write8(0x2117, 0x00);
    for (size_t i = 0; i + 1 < vram.size(); i += 2) {
        r.bus.Write8(0x2118, vram[i]);
        r.bus.Write8(0x2119, vram[i + 1]);
    }
    const std::vector<uint8_t> cgram = ReadAll(dir + "/" + prefix + "cgram.bin");
    r.bus.Write8(0x2121, 0x00);
    for (uint8_t v : cgram) r.bus.Write8(0x2122, v);
    const std::vector<uint8_t> oam = ReadAll(dir + "/" + prefix + "oam.bin");
    r.bus.Write8(0x2102, 0x00);
    r.bus.Write8(0x2103, 0x00);
    for (uint8_t v : oam) r.bus.Write8(0x2104, v);
    // VMAIN ($2115) is write-only: a state that carries it (vmain.txt, hex)
    // gets it back; the VRAM load above left it at $80.
    std::ifstream vmainFile(dir + "/vmain.txt");
    unsigned vmain = 0;
    if (vmainFile >> std::hex >> vmain) r.bus.Write8(0x2115, static_cast<uint8_t>(vmain));
}

int RunOracleReplay(const std::string& dir, const std::string& romPath) {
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
    std::vector<std::string> names;
    {
        const std::string list = dir + "/list.txt";
        std::string paths = "\"" + dir + "\" > \"" + list + "\"";
        for (char& c : paths) if (c == '/') c = '\\';
        std::system(("dir /b /ad " + paths).c_str());
        std::ifstream in(list);
        for (std::string n; std::getline(in, n);) {
            if (!n.empty() && n.back() == '\r') n.pop_back();
            if (n.rfind("rt_", 0) == 0) names.push_back(n);
        }
    }
    std::vector<Games::SMB3::Game::RegisterWrite> trace;
    int written = 0, untranslated = 0;
    for (const std::string& n : names) {
        const std::string sub = dir + "/" + n;
        std::ifstream kindFile(sub + "/kind.txt");
        std::string kind, addressText, ret;
        kindFile >> kind >> addressText >> ret;
        if (kind != "routine") continue;
        uint8_t a = 0;
        int ex = -1, ey = -1;
        for (std::string tok; kindFile >> tok;) {
            if (tok.rfind("A=", 0) == 0) a = static_cast<uint8_t>(std::strtoul(tok.c_str() + 2, nullptr, 16));
            if (tok.rfind("X=", 0) == 0) ex = static_cast<int>(std::strtoul(tok.c_str() + 2, nullptr, 16));
            if (tok.rfind("Y=", 0) == 0) ey = static_cast<int>(std::strtoul(tok.c_str() + 2, nullptr, 16));
        }
        const std::vector<uint8_t> io = ReadAll(sub + "/io.bin");
        if (io.size() >= 140 + r->bus.SRAMSize()) {
            std::copy(io.begin() + 140, io.begin() + 140 + r->bus.SRAMSize(), r->bus.SRAMData());
        }
        LoadState(*r, sub, "pre_");
        trace.clear();
        g.DebugTraceRegisterWrites(&trace);
        if (ex >= 0 || ey >= 0) {
            g.DebugSetEntryXY(static_cast<uint8_t>(ex < 0 ? 0 : ex), static_cast<uint8_t>(ey < 0 ? r->bus.Read8(0x03) : ey));
        }
        g.DebugCallRoutine(static_cast<uint32_t>(std::strtoul(addressText.c_str(), nullptr, 16)), a);
        g.DebugTraceRegisterWrites(nullptr);
        DumpState(*r, sub, "post_");
        std::ofstream t(sub + "/trace.txt");
        for (const auto& rw : trace) {
            char line[16];
            std::snprintf(line, sizeof line, "%04X %02X\n", rw.address, rw.value);
            t << line;
        }
        std::ofstream u(sub + "/untranslated.txt");
        if (const char* un = g.DebugLastUntranslated()) {
            u << un << "\n";
            ++untranslated;
        }
        ++written;
    }
    std::printf("replayed %d states (%d reach an untranslated routine) in %s\n", written, untranslated, dir.c_str());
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
    std::vector<std::pair<int, std::string>> stateDumps;
    std::vector<int> bgConfigs;
    std::vector<int> regFrames;
    uint32_t forceLevel = 0, forceSprites = 0;
    uint8_t forceTileset = 0;
    uint8_t hide = 0;
    bool audio = false;
    std::vector<Tap> presses;
    std::vector<Tap> presses2;  // --press2: pad 2
    std::string oracleDir, romPath = "rom/Super Mario All-Stars (USA).sfc";
    std::string traceScript, traceCols = kDefaultTraceCols;
    int traceFc = -1;
    bool suppressSprites = false;
    std::string traceSeed;
    bool framesGiven = false;
    PanelAbOptions panelAb; // --panel-ab and its options
    bool mapAbTamper = false;
    std::string mapStartShot;
    std::string musicLevelPath; // --map-music's second file
    bool mapCartridgeStart = false;
    enum class Mode { Run, PanelAb, MapAb, MapStart, MapLinks, MapStyles, MapStill, MapGames, MapGameOver, MapWarp, MapWide, MapPipes, MapCampaign, MapHub, MapSprites, MapE3, MapMusic, Check, Demo3, Oracle, OracleTitle, OracleMap, OracleLevels, OracleBg, OracleSetup, OracleLoop, OracleReplay, Trace } mode = Mode::Run;
    std::string fromLevels, fromBg;
    std::string bgFrom;
    int onlyTileset = -1;
    bool loadPhase = false, hookBg = false;
    std::vector<LevelEntry> explicitLevels;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--shell") viaShell = true;
        else if (a == "--skip-title") skipTitle = true;
        else if (a == "--render") render = true;
        else if (a == "--audio") audio = true;
        else if (a == "-v") verbose = true;
        else if (a == "--frames" && more) {
            frames = std::atoi(argv[++i]);
            framesGiven = true;
        }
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
        } else if (a == "--hide" && more) {
            hide = static_cast<uint8_t>(std::strtoul(argv[++i], nullptr, 16));
        } else if (a == "--force-level" && more) {
            // LEVEL:SPRITES:TILESET (hex:hex:decimal): Game::DebugForceLevel.
            const std::string v = argv[++i];
            const size_t c1 = v.find(':'), c2 = v.find(':', c1 + 1);
            forceLevel = std::strtoul(v.substr(0, c1).c_str(), nullptr, 16);
            forceSprites = std::strtoul(v.substr(c1 + 1, c2 - c1 - 1).c_str(), nullptr, 16);
            forceTileset = static_cast<uint8_t>(std::atoi(v.substr(c2 + 1).c_str()));
        } else if (a == "--regs" && more) {
            regFrames.push_back(std::atoi(argv[++i]));
        } else if (a == "--bgconfig" && more) {
            bgConfigs.push_back(std::atoi(argv[++i]));
        } else if (a == "--dump" && more) {
            // F:DIR -- WRAM, VRAM, CGRAM and OAM after SMB3 frame F into DIR.
            const std::string v = argv[++i];
            const size_t colon = v.find(':');
            stateDumps.emplace_back(std::atoi(v.substr(0, colon).c_str()), v.substr(colon + 1));
        } else if (a == "--press" && more) {
            const std::string v = argv[++i];
            const size_t colon = v.find(':');
            if (colon == std::string::npos) { std::fprintf(stderr, "--press F:BTN\n"); return 2; }
            presses.push_back({std::atoi(v.substr(0, colon).c_str()), ParseButtons(v.substr(colon + 1))});
        } else if ((a == "--press2" || a == "--hold" || a == "--hold2") && more) {
            // --press2 F:BTN is --press for pad 2; --hold/--hold2 F-T:BTN hold
            // pad 1/2's buttons from frame F up to T (exclusive).
            const std::string v = argv[++i];
            const size_t colon = v.find(':');
            if (colon == std::string::npos) { std::fprintf(stderr, "%s needs F:BTN\n", a.c_str()); return 2; }
            const uint16_t buttons = ParseButtons(v.substr(colon + 1));
            if (a == "--press2") {
                presses2.push_back({std::atoi(v.substr(0, colon).c_str()), buttons});
            } else {
                const std::string range = v.substr(0, colon);
                const size_t dash = range.find('-');
                const int from = std::atoi(range.substr(0, dash).c_str());
                const int to = dash == std::string::npos ? from + 1 : std::atoi(range.substr(dash + 1).c_str());
                for (int f = from; f < to; f += kTapFrames) {
                    (a == "--hold" ? presses : presses2).push_back({f, buttons});
                }
            }
        } else if (a == "--check") mode = Mode::Check;
        else if (a == "--demo3") mode = Mode::Demo3;
        else if (a == "--panel-ab" && more) { mode = Mode::PanelAb; frames = std::atoi(argv[++i]); }
        else if (a == "--map-ab" && more) { mode = Mode::MapAb; frames = std::atoi(argv[++i]); }
        else if (a == "--map-links") mode = Mode::MapLinks;
        else if (a == "--map-styles") mode = Mode::MapStyles;
        else if (a == "--map-still") mode = Mode::MapStill;
        else if (a == "--map-games") mode = Mode::MapGames;
        else if (a == "--map-hub") mode = Mode::MapHub;
        else if (a == "--map-sprites") mode = Mode::MapSprites;
        else if (a == "--map-e3") mode = Mode::MapE3;
        else if (a == "--map-music" && i + 2 < argc) {
            mode = Mode::MapMusic;
            mapStartShot = argv[++i];
            musicLevelPath = argv[++i];
        }
        else if (a == "--map-campaign") {
            mode = Mode::MapCampaign;
            if (more && argv[i + 1][0] != '-') mapStartShot = argv[++i];
        }
        else if (a == "--map-pipes") {
            mode = Mode::MapPipes;
            if (more && argv[i + 1][0] != '-') mapStartShot = argv[++i];
        }
        else if (a == "--map-wide") {
            mode = Mode::MapWide;
            if (more && argv[i + 1][0] != '-') mapStartShot = argv[++i];
        }
        else if (a == "--map-warp") {
            mode = Mode::MapWarp;
            if (more && argv[i + 1][0] != '-') mapStartShot = argv[++i];
        }
        else if (a == "--cartridge-start") mapCartridgeStart = true;
        else if (a == "--map-gameover") {
            mode = Mode::MapGameOver;
            if (more && argv[i + 1][0] != '-') mapStartShot = argv[++i];
        }
        else if (a == "--map-start") {
            mode = Mode::MapStart;
            if (more && argv[i + 1][0] != '-') mapStartShot = argv[++i];
        }
        else if (a == "--blank") panelAb.blank = true;
        else if (a == "--tamper" && mode == Mode::MapAb) mapAbTamper = true;
        else if (a == "--pack" && more) panelAb.packDir = argv[++i];
        else if (a == "--vanilla-pack") panelAb.vanillaPack = true;
        else if (a == "--save-pack" && more) panelAb.savePack = argv[++i];
        else if (a == "--tamper") panelAb.tamper = true;
        else if (a == "--no-identity") panelAb.noIdentity = true;
        else if (a == "--oracle-dump" && more) { mode = Mode::Oracle; oracleDir = argv[++i]; }
        else if (a == "--oracle-title" && more) { mode = Mode::OracleTitle; oracleDir = argv[++i]; }
        else if (a == "--oracle-map" && more) { mode = Mode::OracleMap; oracleDir = argv[++i]; }
        else if (a == "--oracle-levels" && more) { mode = Mode::OracleLevels; oracleDir = argv[++i]; }
        else if (a == "--oracle-bg" && more) { mode = Mode::OracleBg; oracleDir = argv[++i]; }
        else if (a == "--oracle-setup" && more) { mode = Mode::OracleSetup; oracleDir = argv[++i]; }
        else if (a == "--oracle-loop" && more) { mode = Mode::OracleLoop; oracleDir = argv[++i]; }
        else if (a == "--oracle-replay" && more) { mode = Mode::OracleReplay; oracleDir = argv[++i]; }
        else if (a == "--trace") {
            mode = Mode::Trace;
            if (more && argv[i + 1][0] != '-') traceScript = argv[++i];
        } else if (a == "--cols" && more) traceCols = argv[++i];
        else if (a == "--fc" && more) traceFc = static_cast<int>(std::strtoul(argv[++i], nullptr, 16));
        else if (a == "--suppress-sprites") suppressSprites = true;
        else if (a == "--relocate-levels") gRelocateLevels = true;
        else if (a == "--seed-from" && more) traceSeed = argv[++i];
        else if (a == "--sprite-cols") traceCols += SpriteTraceCols();
        else if (a == "--from-levels" && more) fromLevels = argv[++i];
        else if (a == "--from-bg" && more) fromBg = argv[++i];
        else if (a == "--from" && more) bgFrom = argv[++i];
        else if (a == "--tileset" && more) onlyTileset = std::atoi(argv[++i]);
        else if (a == "--load-phase") loadPhase = true;
        else if (a == "--hook-bg") hookBg = true;
        else if (a == "--level" && more) {
            // ADDR:TILESET (hex:decimal), world 1, no sprites: a level of one's own.
            const std::string v = argv[++i];
            const size_t colon = v.find(':');
            explicitLevels.push_back({static_cast<uint32_t>(std::strtoul(v.substr(0, colon).c_str(), nullptr, 16)), 0,
                                      static_cast<uint8_t>(std::atoi(v.substr(colon + 1).c_str())), 0});
        }
        else if (a == "--rom" && more) romPath = argv[++i];
        else {
            std::fprintf(stderr, "unknown argument %s (see the comment at the top of Tools/Smb3Probe/main.cpp)\n", a.c_str());
            return 2;
        }
    }
    if (mode == Mode::PanelAb) {
        panelAb.frames = frames;
        return RunPanelAb(panelAb);
    }
    if (mode == Mode::MapAb) return RunMapAb(frames, mapAbTamper);
    if (mode == Mode::MapStart) return RunMapStart(mapStartShot);
    if (mode == Mode::MapLinks) return RunMapLinks();
    if (mode == Mode::MapStyles) return RunMapStyles();
    if (mode == Mode::MapStill) return RunMapStill();
    if (mode == Mode::MapGames) return RunMapGames();
    if (mode == Mode::MapWarp) return RunMapWarp(mapStartShot);
    if (mode == Mode::MapWide) return RunMapWide(mapStartShot);
    if (mode == Mode::MapPipes) return RunMapPipes(mapStartShot);
    if (mode == Mode::MapCampaign) return RunMapCampaign(mapStartShot);
    if (mode == Mode::MapHub) return RunMapHub();
    if (mode == Mode::MapSprites) return RunMapSprites();
    if (mode == Mode::MapE3) return RunMapE3();
    if (mode == Mode::MapMusic) return RunMapMusic(mapStartShot, musicLevelPath);
    if (mode == Mode::MapGameOver) return RunMapGameOver(mapStartShot, mapCartridgeStart);
    if (mode == Mode::Check) return RunCheck();
    if (mode == Mode::Demo3) return RunDemo3();
    if (mode == Mode::Oracle) return RunOracleDump(oracleDir, romPath);
    if (mode == Mode::OracleTitle) return RunOracleTitle(oracleDir, romPath);
    if (mode == Mode::OracleMap) return RunOracleMap(oracleDir, romPath);
    if (mode == Mode::OracleLevels) return RunOracleLevels(oracleDir, romPath, onlyTileset, explicitLevels, loadPhase, hookBg);
    if (mode == Mode::OracleBg) return RunOracleBg(oracleDir, romPath, bgFrom);
    if (mode == Mode::OracleSetup) return RunOracleSetup(oracleDir, romPath, fromLevels, fromBg);
    if (mode == Mode::OracleLoop) return RunOracleLoop(oracleDir, romPath, bgFrom);
    if (mode == Mode::OracleReplay) return RunOracleReplay(oracleDir, romPath);
    if (mode == Mode::Trace) return RunTrace(traceScript, framesGiven ? frames : 300, traceCols, shots, shotDir, traceFc, suppressSprites, traceSeed);

    auto r = std::make_unique<Rig>();
    if (!r->Boot()) return 1;
    r->hide = hide;
    r->audio = audio;
    if (viaShell) {
        const int f = r->RunShellIntoSmb3(render);
        std::printf("the shell launched SMB3 at frame %d\n", f);
        if (f < 0) return 1;
    } else {
        r->cart->DebugLaunchSMB3(0, 0, skipTitle);
    }
    if (forceLevel != 0) r->cart->Smb3().DebugForceLevel(forceLevel, forceSprites, forceTileset);
    for (int f = 0; f < frames; ++f) {
        for (const Poke& p : pokes) {
            if (p.frame == f) r->bus.Write8(p.address, p.value);
        }
        uint16_t pad = 0, pad2 = 0;
        for (const Tap& t : presses) {
            if (f >= t.frame && f < t.frame + kTapFrames) pad |= t.buttons;
        }
        for (const Tap& t : presses2) {
            if (f >= t.frame && f < t.frame + kTapFrames) pad2 |= t.buttons;
        }
        std::vector<Games::SMB3::Game::RegisterWrite> regTrace;
        const bool traceThis = std::find(regFrames.begin(), regFrames.end(), f) != regFrames.end();
        if (traceThis) r->cart->Smb3().DebugTraceRegisterWrites(&regTrace);
        r->Frame(pad, render, pad2);
        if (traceThis) {
            r->cart->Smb3().DebugTraceRegisterWrites(nullptr);
            std::printf("register writes in frame %d:", f);
            for (const auto& w : regTrace) std::printf(" %04X=%02X", w.address, w.value);
            std::printf("\n");
        }
        for (int at : bgConfigs) {
            if (at == f) {
                const auto c = r->ppu.DebugBG();
                std::printf("BG at frame %d: mode %02X TM %02X TS %02X SC %02X %02X %02X %02X NBA %02X %02X "
                            "HOFS %03X %03X %03X VOFS %03X %03X %03X CGWSEL %02X CGADSUB %02X\n",
                            f, c.bgMode, c.mainScreen, c.subScreen, c.sc[0], c.sc[1], c.sc[2], c.sc[3], c.nba[0],
                            c.nba[1], c.hofs[0], c.hofs[1], c.hofs[2], c.vofs[0], c.vofs[1], c.vofs[2], c.cgwsel,
                            c.cgadsub);
            }
        }
        for (const auto& [at, path] : stateDumps) {
            if (at == f) {
                std::string mkd = "mkdir \"" + path + "\" 2>nul";
                for (char& c : mkd) if (c == '/') c = '\\';
                std::system(mkd.c_str());
                DumpState(*r, path, "");
                std::printf("dump: %s\n", path.c_str());
            }
        }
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
