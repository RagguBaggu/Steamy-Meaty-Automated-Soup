// Milestone 0: platform layer bootstrap. Proves SDL3 window/GL context
// creation, the main loop, and the ImGui overlay work before any libSoup
// or ported game code exists.

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string_view>
#include <string>
#include <vector>

#include "Assets/AssetManifest.h"
#include "Assets/AssetStore.h"
#include "Assets/RomImporter.h"
#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/DMA.h"
#include "Core/HDMA.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Core/SilentSongProvider.h"
#include "Games/SMAS/Boot.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"
#include "Core/SpcSongProvider.h"

namespace {

// Fills a Boot::TitleScreenAssets from the asset store's 14 title/game-
// select blobs (see Assets/AssetManifest.h). Every array is exactly its
// manifest entry's size, so a mismatch means a stale file.
bool LoadTitleScreenAssets(const Assets::AssetStore& store, Games::SMAS::Boot::TitleScreenAssets& out,
                            std::string& errorOut) {
    struct FileSpec {
        const char* name;
        uint8_t* dest;
        size_t size;
    };
    const FileSpec files[] = {
        {"SMAS_TitleScreenGFX_Section1", out.titleScreenGfxSection1.data(), out.titleScreenGfxSection1.size()},
        {"SMAS_TitleScreenGFX_Section2", out.titleScreenGfxSection2.data(), out.titleScreenGfxSection2.size()},
        {"SMAS_SplashScreenGFX", out.splashScreenGfx.data(), out.splashScreenGfx.size()},
        {"SMAS_TriangleTransitionalEffectGFX", out.triangleTransitionalEffectGfx.data(), out.triangleTransitionalEffectGfx.size()},
        {"SMAS_TriangleTransitionalEffectTilemap", out.triangleTransitionalEffectTilemap.data(), out.triangleTransitionalEffectTilemap.size()},
        {"SMAS_TitleScreenTilemap", out.titleScreenTilemap.data(), out.titleScreenTilemap.size()},
        {"SMAS_BoxArtGFX_Section1", out.boxArtGfxSection1.data(), out.boxArtGfxSection1.size()},
        {"SMAS_BoxArtGFX_Section2", out.boxArtGfxSection2.data(), out.boxArtGfxSection2.size()},
        {"SMAS_GameSelectScreenTilemap", out.gameSelectScreenTilemap.data(), out.gameSelectScreenTilemap.size()},
        {"SMAS_GameSelectScreenPalette", out.gameSelectScreenPalette.data(), out.gameSelectScreenPalette.size()},
        {"SMAS_TitleScreenPalette_Dark", out.titleScreenPaletteDark.data(), out.titleScreenPaletteDark.size()},
        {"SMAS_TitleScreenPalette_Light", out.titleScreenPaletteLight.data(), out.titleScreenPaletteLight.size()},
        {"SMAS_TitleScreenTextGFX", out.titleScreenTextGfx.data(), out.titleScreenTextGfx.size()},
        {"SMAS_FileSelectGFX", out.fileSelectGfx.data(), out.fileSelectGfx.size()},
    };
    for (const FileSpec& f : files) {
        if (!store.CopyExact(f.name, f.dest, f.size)) {
            errorOut = std::string("asset ") + f.name + " missing or not " + std::to_string(f.size) + " bytes";
            return false;
        }
    }
    return true;
}

// SDL_ShowOpenFileDialog's result, handed back on whatever thread SDL
// chooses, so the main loop polls it under a lock.
struct RomFileDialogResult {
    std::mutex mutex;
    std::string path;
    bool ready = false;
};

void OnRomFileChosen(void* userdata, const char* const* fileList, int) {
    auto* result = static_cast<RomFileDialogResult*>(userdata);
    if (!fileList || !fileList[0]) {
        return; // cancelled, or an error SDL already logged
    }
    std::lock_guard<std::mutex> lock(result->mutex);
    result->path = fileList[0];
    result->ready = true;
}

void WriteVRAMWord(Soup::Bus& bus, uint16_t address, uint16_t value) {
    bus.Write8(0x2116, static_cast<uint8_t>(address & 0xFF));
    bus.Write8(0x2117, static_cast<uint8_t>(address >> 8));
    bus.Write8(0x2118, static_cast<uint8_t>(value & 0xFF));
    bus.Write8(0x2119, static_cast<uint8_t>(value >> 8));
}

// Writes OAM sprite `index`'s 4 low-table bytes via the $2102-$2104 ports
// (word-addressed: each sprite is 2 words).
void WriteSprite(Soup::Bus& bus, int index, uint8_t x, uint8_t y, uint8_t tile, uint8_t attr) {
    uint16_t addr = static_cast<uint16_t>(index * 2);
    bus.Write8(0x2102, static_cast<uint8_t>(addr & 0xFF));
    bus.Write8(0x2103, static_cast<uint8_t>((addr >> 8) & 0x01));
    bus.Write8(0x2104, x);
    bus.Write8(0x2104, y);
    bus.Write8(0x2104, tile);
    bus.Write8(0x2104, attr);
}

// TEST-ONLY: SetupPPUTestPattern (and friends) assume BG1's tilemap word
// range ($0000+) starts zeroed, which is only true the very first time --
// once real SMAS graphics have been uploaded there (its character data
// also lands at word $0000), switching back to the synthetic pattern
// would otherwise show whatever was left over from that upload instead of
// a clean, deterministic pattern. Clearing all of VRAM/CGRAM (and hiding
// every real OAM sprite, since nothing else -- see oamBuffer_'s comment
// in Boot.h -- ever flushes OAM state on a mode switch either) before
// each display-mode switch keeps the three modes independent of each
// other and of switch order.
void ClearVRAMAndCGRAM(Soup::Bus& bus) {
    bus.Write8(0x2115, 0x80);
    bus.Write8(0x2116, 0x00);
    bus.Write8(0x2117, 0x00);
    for (int i = 0; i < 0x8000; ++i) { // 32768 words = full 64KB VRAM
        bus.Write8(0x2118, 0x00);
        bus.Write8(0x2119, 0x00);
    }
    bus.Write8(0x2121, 0x00);
    for (int i = 0; i < 256; ++i) {
        bus.Write8(0x2122, 0x00);
        bus.Write8(0x2122, 0x00);
    }
    for (int i = 0; i < 128; ++i) {
        WriteSprite(bus, i, 0, 0xF0, 0, 0); // Y=$F0: off the visible 224-line screen.
    }
}

// Mode 7 matrix/center/scroll registers ($211B-$2120, and $210D/$210E for
// M7HOFS/M7VOFS) share a write latch: low byte first, then high byte.
void WriteM7Reg(Soup::Bus& bus, uint16_t reg, int16_t value) {
    bus.Write8(reg, static_cast<uint8_t>(value & 0xFF));
    bus.Write8(reg, static_cast<uint8_t>((value >> 8) & 0xFF));
}

// Sets up a Mode 7 test independent of SetupPPUTestPattern's Mode 1 scene:
// an identity matrix (no rotation/scale) so screen (x,y) maps straight to
// map (x,y), with a single 8x8 cyan tile at the map origin -- makes the
// expected output trivial to check without doing rotation math by hand.
void SetupMode7TestPattern(Soup::Bus& bus) {
    // Mode 7's tilemap covers the ENTIRE word range $0000-$3FFF (128x128
    // map, one byte per position), which overlaps BG1-3's tilemaps/chardata
    // from SetupPPUTestPattern -- both setups run at once so the debug UI
    // can toggle between them. Word $0000 is BG1's tile(0,0), so writing
    // Mode 7's map/tile there corrupted the Mode 1 scene. $0C00-$0C7F is
    // unused by everything else, so put map position (row 24, col 0) and
    // its tile there instead; the visible tile lands at screen (0,192).
    WriteVRAMWord(bus, 0x0C00, 0x0031); // map(row24,col0) tile number = $31 (49)
    for (uint16_t i = 0; i < 64; ++i) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x0C40 + i), 0x0500); // tile 49: solid colorIndex 5
    }
    bus.Write8(0x2121, 0x05);
    bus.Write8(0x2122, 0xE0); bus.Write8(0x2122, 0x7F); // color $05: cyan ($7FE0)

    // EXTBG test tile: map(row24,col1), adjacent to the BG1 tile above, at
    // screen (8,192). Byte $B2 = bit7 set (BG2, under EXTBG) | tile $32(50).
    // Without EXTBG this byte is read as tile 178 (unwritten -> transparent);
    // with EXTBG it should show as a BG2 pixel instead.
    WriteVRAMWord(bus, 0x0C01, 0x00B2);
    for (uint16_t i = 0; i < 64; ++i) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x0C80 + i), 0x0600); // tile 50: solid colorIndex 6
    }
    bus.Write8(0x2121, 0x06);
    bus.Write8(0x2122, 0x1F); bus.Write8(0x2122, 0x7C); // color $06: magenta ($7C1F)

    WriteM7Reg(bus, 0x211B, 256); // M7A = 1.0
    WriteM7Reg(bus, 0x211C, 0);   // M7B = 0
    WriteM7Reg(bus, 0x211D, 0);   // M7C = 0
    WriteM7Reg(bus, 0x211E, 256); // M7D = 1.0
    WriteM7Reg(bus, 0x211F, 0);   // M7X = 0
    WriteM7Reg(bus, 0x2120, 0);   // M7Y = 0
}

// HDMA test: channel 0 rewrites BG1HOFS every scanline so scanline Y's
// horizontal scroll = Y, shearing BG1's vertical red/blue bars into a
// diagonal -- a classic real use of HDMA (see docs/ARCHITECTURE.md's PPU
// strategy) and an easy one to check by hand: without HDMA every scanline
// samples the same column, so (0,0) and (0,5) would match; with it, scanline
// 5's shifted sample should land in BG1's transparent gap instead.
void SetupHDMATestPattern(Soup::Bus& bus) {
    constexpr uint16_t kTableAddr = 0x1000; // WRAM (mirrored at bank $00 for HDMA's source read)
    bus.Write8(kTableAddr, 0x80 | 100); // repeat flag set, 100 lines
    for (int line = 0; line < 100; ++line) {
        uint16_t addr = static_cast<uint16_t>(kTableAddr + 1 + line * 2);
        bus.Write8(addr, static_cast<uint8_t>(line));      // low byte -> becomes the scroll latch
        bus.Write8(static_cast<uint16_t>(addr + 1), 0x00); // high byte -> combined stays == line
    }
    bus.Write8(static_cast<uint16_t>(kTableAddr + 1 + 100 * 2), 0x00); // terminator

    bus.Write8(0x4300, 0x02); // channel 0: mode 2 (1 register, write twice)
    bus.Write8(0x4301, 0x0D); // destination = $210D (BG1HOFS)
    bus.Write8(0x4302, static_cast<uint8_t>(kTableAddr & 0xFF));
    bus.Write8(0x4303, static_cast<uint8_t>(kTableAddr >> 8));
    bus.Write8(0x4304, 0x00); // source bank
}

// Pokes tiles/tilemaps/palettes for BG1-3 straight through the PPU's
// hardware ports, the same way ported game code will via DMA. Exercises
// VRAM/CGRAM writes, tile/tilemap decode, and the priority compositor
// (including the Mode 1 "BG3 priority" bit) before any real game asset
// pipeline exists.
void SetupPPUTestPattern(Soup::Bus& bus) {
    bus.Write8(0x2115, 0x80); // VMAIN: +1 word, increment after high-byte write

    // BG1 (4bpp, char base $1000, tilemap $0000): left 4 columns of every
    // tile are opaque (colorIndex 1, palette 0 -> red), right 4 transparent.
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x1000 + row), 0x00F0); // plane0=$F0,plane1=$00
    }
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x1008 + row), 0x0000); // planes2-3 unused
    }

    // BG2 (4bpp, char base $2000, tilemap $0400): fully opaque, palette
    // group 1 (colorIndex 1 -> cgram $11 -> blue).
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x2000 + row), 0x00FF);
    }
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x2008 + row), 0x0000);
    }
    WriteVRAMWord(bus, 0x0400, 0x0400); // tile 0, palette group 1, no flip/priority

    // BG3 (2bpp, char base $3000, tilemap $0800): fully opaque, palette
    // group 2 (colorIndex 1 -> cgram $09 -> yellow), tile priority bit SET
    // so toggling BGMODE's "BG3 priority" bit brings it to the very front.
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x3000 + row), 0x00FF);
    }
    // Every tilemap entry needs priority=1, not just one tile, or only that
    // single 8x8 tile would draw in front when the checkbox below is set.
    for (uint16_t entry = 0; entry < 0x0400; ++entry) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x0800 + entry), 0x2800); // tile 0, palette group 2, priority=1
    }

    bus.Write8(0x2121, 0x00);
    bus.Write8(0x2122, 0x00); bus.Write8(0x2122, 0x00); // color $00: black (backdrop)
    bus.Write8(0x2121, 0x01);
    bus.Write8(0x2122, 0x1F); bus.Write8(0x2122, 0x00); // color $01: red   ($001F)
    bus.Write8(0x2121, 0x11);
    bus.Write8(0x2122, 0x00); bus.Write8(0x2122, 0x7C); // color $11: blue  ($7C00)
    bus.Write8(0x2121, 0x09);
    bus.Write8(0x2122, 0xFF); bus.Write8(0x2122, 0x03); // color $09: yellow($03FF)
    bus.Write8(0x2121, 0x81); // OBJ palette group 0, color 1 -> cgram $81
    bus.Write8(0x2122, 0xFF); bus.Write8(0x2122, 0x7F); // color $81: white ($7FFF)

    bus.Write8(0x210B, 0x21); // BG12NBA: BG1 char $1000, BG2 char $2000
    bus.Write8(0x210C, 0x03); // BG34NBA: BG3 char $3000
    bus.Write8(0x2107, 0x00); // BG1SC: tilemap $0000, 32x32
    bus.Write8(0x2108, 0x04); // BG2SC: tilemap $0400, 32x32
    bus.Write8(0x2109, 0x08); // BG3SC: tilemap $0800, 32x32

    // One 8x8 sprite (OAM index 0) at (100, 50), solid white, priority 3
    // (frontmost tier) -- char base $4000, distinct from every BG's.
    for (int row = 0; row < 8; ++row) {
        WriteVRAMWord(bus, static_cast<uint16_t>(0x4000 + row), 0x00FF);
    }
    // OBSEL: OBJ char base = 2 * $2000 = $4000 (matches the corrected
    // 8K-word-per-step formula -- see PPU.cpp's DecodeSprite comment),
    // size pair 0 (8x8/16x16). $4000 happens to already hold BG3's own
    // solid-tile char data (identical bytes), so no separate sprite-only
    // region is needed here.
    bus.Write8(0x2101, 0x02);
    WriteSprite(bus, 0, 100, 50, 0, 0x30); // priority=3, palette=0, no flip

    // Scanline-limit test: 33 more 8x8 sprites (OAM 1-33), all on scanline
    // y=60-67, one more than the hardware's 32-sprites-per-scanline cap.
    // The 33rd (OAM index 33, at x=128) should be dropped -- real hardware
    // only draws the first 32 it encounters in OAM order per scanline --
    // and $213E's range-over bit should end up set for the frame.
    for (int i = 1; i <= 33; ++i) {
        WriteSprite(bus, i, static_cast<uint8_t>((i - 1) * 4), 60, 0, 0x30);
    }

    bus.Write8(0x212C, 0x17); // TM: enable BG1+BG2+BG3+OBJ on the main screen
    bus.Write8(0x2100, 0x0F); // INIDISP: full brightness, no force-blank
}

// Matches Snes_Spc's fixed native output rate (real APU hardware's actual
// rate) rather than a conventional PC default -- SDL's audio stream
// converts to whatever the physical device actually wants, so there's no
// reason to resample ourselves. SilentSongProvider doesn't care either way.
constexpr int kAudioSampleRateHz = Snes_Spc::sample_rate;

// NTSC SNES frame rate: the console's 21.477272 MHz master clock over one
// 262-line non-interlaced frame (1364 master cycles per line, less the one
// short line) = 60.0988 Hz. The game loop below runs Boot::RunFrame at
// exactly this rate regardless of the host's display refresh, and each
// game frame renders exactly its own share of audio: 32000 / 60.0988 =
// 532.457 stereo samples, carried as a fraction across frames.
constexpr double kSnesFrameHz = 60.0988;
constexpr double kAudioSamplesPerFrame = kAudioSampleRateHz / kSnesFrameHz;

// How much rendered audio to keep queued ahead of the device, in game
// frames: 4 frames ~= 66 ms of latency. The main loop nudges the SDL
// stream's playback ratio by up to +/-1% to hold the queue here, absorbing
// the tiny drift between the host's wall clock (which paces the game) and
// the audio device's own crystal without ever dropping or repeating
// samples -- a 1% pitch change is far below audibility, and real clock
// drift is an order of magnitude smaller than that anyway.
constexpr double kAudioTargetQueuedFrames = 4.0;

} // namespace

int main(int argc, char** argv) {
    // `--rom <path>`: import assets from that ROM before starting, when
    // any are missing (the same thing the in-app panel does; for
    // unattended/first-run scripting).
    const char* romPathArg = nullptr;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--rom") == 0) {
            romPathArg = argv[i + 1];
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    SDL_Window* window = SDL_CreateWindow(
        "SMAS PC Port v" SMASPORT_VERSION,
        1280, 720,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return 1;
    }
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    SDL_GLContext glContext = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, glContext);
    SDL_GL_SetSwapInterval(1); // vsync

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // Deliberately NOT setting ImGuiConfigFlags_NavEnableKeyboard: arrow
    // keys/Enter are the emulated game's own D-pad/Start (see Soup::Input),
    // and with nav enabled ImGui was also using them to move focus between
    // and activate panel widgets (buttons/checkboxes) -- fighting with
    // trying to navigate the real SMAS game-select screen. The debug
    // panels are mouse-only now; Soup::Input reads raw SDL keyboard state
    // directly and was never actually gated on ImGui focus either way.

    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForOpenGL(window, glContext);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Milestone 0 smoke test for libSoup: proves SDL3 input reaches
    // Soup::Input and is readable back out through Soup::Bus's $4218-$421B
    // auto-joypad-read registers before any ported game code exists.
    Soup::Bus bus;
    Soup::Input input;
    input.AttachToBus(bus);

    Soup::PPU ppu;
    ppu.AttachToBus(bus);
    Soup::HDMA hdma;
    hdma.AttachToBus(bus);
    Soup::DMA dma(hdma);
    dma.AttachToBus(bus);
    Soup::IRQ irq;
    irq.AttachToBus(bus);

    Soup::APU apu;
    apu.AttachToBus(bus);

    // The asset pipeline (Source/Assets): nothing Nintendo-owned ships with
    // this port. Every blob the ported code needs is listed in
    // Assets/AssetManifest.h and pulled out of the player's own SMAS (USA)
    // ROM into Assets/<Game>/*.bin -- here, at first boot or whenever a
    // file is missing, through the "Import ROM" panel in the loop below
    // (or `--rom <path>`). Until every manifest entry is present the game
    // doesn't start; the window just shows that panel. Once loaded, the
    // ROM-resident blobs are also mapped back into the bus's sparse ROM at
    // their original addresses (Core/Bus.h) for ported code and DMA.
    Assets::AssetStore assets("Assets");
    std::string assetsError;
    bool assetsReady = false;
    size_t assetsMissingCount = assets.MissingEntries().size();

    bool haveSpcEngine = false;
    Games::SMAS::Boot::AudioSampleData audioSampleData;
    bool haveAudioSampleData = false;
    Games::SMAS::Boot::TitleScreenAssets titleAssets;
    bool haveTitleAssets = false;
    std::array<uint8_t, 288> premadeSaveFileData{};
    bool havePremadeSaveFileData = false;

    auto LoadAssetsIntoGame = [&]() -> bool {
        assetsMissingCount = assets.MissingEntries().size();
        if (assetsMissingCount != 0) {
            assetsError = std::to_string(assetsMissingCount) + " asset file(s) missing";
            return false;
        }
        if (!assets.LoadAll(assetsError)) {
            return false;
        }
        assets.MapOntoBus(bus);

        // The power-on APU RAM image goes into a real Snes_Spc-backed
        // provider -- installed before Boot exists, since Boot::Init's
        // engine "upload" is a StopAll() power-cycle of the active
        // provider. $0500 = !ARAM_SMAS_EngineLoc, the entry point every
        // upload terminator in the ROM jumps to (the importer checks).
        const std::vector<uint8_t>* engine = assets.Find("SMAS_SPCEngine");
        auto spcProvider = std::make_unique<Soup::Audio::SpcSongProvider>();
        haveSpcEngine = engine && spcProvider->LoadEngine(engine->data(), engine->size(), 0x0500);
        if (haveSpcEngine) {
            apu.SetSongProvider(std::move(spcProvider));
        }
        // LoadAll succeeded, so every manifest name resolves from here on.
        audioSampleData.randomChatterSamples = *assets.Find("SMAS_RandomChatterSamples");
        audioSampleData.mainSamples = *assets.Find("SMAS_MainSamples");
        audioSampleData.smb1MusicBank = *assets.Find("SMB1_MusicBank");
        audioSampleData.smb2uMusicBank = *assets.Find("SMB2U_MusicBank");
        audioSampleData.smb3LevelMusicBank = *assets.Find("SMB3_MusicBank_Level");
        audioSampleData.smb3OverworldMusicBank = *assets.Find("SMB3_MusicBank_Overworld");
        haveAudioSampleData = true;
        // Both must be set before Boot::Init(): it uses the title assets
        // in InitializeCurrentGamemode(0) and the save template in
        // VerifySaveDataIsValid straight away.
        haveTitleAssets = LoadTitleScreenAssets(assets, titleAssets, assetsError);
        havePremadeSaveFileData = assets.CopyExact("SMAS_PremadeSaveFileData",
            premadeSaveFileData.data(), premadeSaveFileData.size());
        return haveTitleAssets && havePremadeSaveFileData;
    };

    if (romPathArg && assetsMissingCount != 0) {
        Assets::ImportReport report = Assets::ImportRomFile(romPathArg, assets.Root());
        for (const std::string& message : report.messages) {
            SDL_Log("Import ROM: %s", message.c_str());
        }
    }
    assetsReady = LoadAssetsIntoGame();
    if (!assetsReady) {
        SDL_Log("Assets not ready (%s) -- showing the Import ROM panel.", assetsError.c_str());
    }

    // Allocates and zero-fills 8KB of SRAM (Games::SMAS::SaveData::LoadInto),
    // then overlays Save/file1-4.sav + Save/global.sav if present. Lives
    // outside Boot (it's Bus-owned SRAM), so it survives every debug
    // restart below untouched -- exactly like a real console's cart SRAM
    // survives a power cycle.
    Games::SMAS::SaveData saveData("Save");
    saveData.LoadInto(bus);

    // ...and write it back out again when it changes. LoadInto alone was
    // the whole of the save wiring for a long time, so SRAM was read at
    // startup and never persisted: the game wrote a save, the player
    // closed the app, and every file came back NEW.
    //
    // A real cart holds SRAM on a battery and never needs telling. The
    // closest honest equivalent here is to mirror the 8KB image, compare
    // once a second, and split it out to Save/ whenever it differs --
    // which also means a crash or a kill costs at most a second of
    // progress rather than the session. The final flush below the loop
    // catches a clean exit.
    std::vector<uint8_t> sramMirror(bus.SRAMData(), bus.SRAMData() + bus.SRAMSize());
    auto flushSaveIfDirty = [&]() {
        if (std::equal(sramMirror.begin(), sramMirror.end(), bus.SRAMData())) {
            return false;
        }
        saveData.SaveFrom(bus);
        std::copy(bus.SRAMData(), bus.SRAMData() + bus.SRAMSize(), sramMirror.begin());
        return true;
    };

    // GameMode00-06 (splash/title/game-select/erase-menu) are now fully
    // translated at the state-machine level, so RunFrame() below runs the
    // *real* boot sequence live, at the fixed 60.0988 Hz game clock, for as long as the app
    // stays open -- not a one-shot register snapshot. The two buttons in
    // the panel below give the user a way to jump back to a guaranteed-
    // fresh title screen (or straight to game select) for repeat visual
    // passes without restarting the .exe: they destroy and reconstruct
    // Boot from scratch (plus re-clear VRAM/CGRAM/OAM) rather than trying
    // to hand-reset the dozens of transient GameMode01-06 fields
    // individually, so there's no risk of stale state leaking between
    // passes. SRAM (saveData, above) is untouched by this, same as a real
    // power cycle wouldn't erase cart SRAM.
    // Games::SMAS::Cartridge owns the shell AND the subgame modules and
    // dispatches each frame to whichever one $7FFF00 says is running, so
    // "restart" here means a whole-cartridge power cycle.
    std::optional<Games::SMAS::Cartridge> cart;
    auto ResetBoot = [&](std::optional<uint8_t> jumpToMode) {
        ClearVRAMAndCGRAM(bus);
        Games::SMAS::Cartridge::ShellAssets shellAssets;
        shellAssets.hasTitleScreen = haveTitleAssets;
        shellAssets.titleScreen = titleAssets;
        shellAssets.hasPremadeSaveFileData = havePremadeSaveFileData;
        shellAssets.premadeSaveFileData = premadeSaveFileData;
        shellAssets.hasAudio = haveAudioSampleData;
        shellAssets.audio = audioSampleData;
        cart.emplace(bus, ppu, apu, input, irq, shellAssets);
        cart->PowerOn();
        if (jumpToMode) {
            // Skips the splash/title wait -- everything from here on
            // (palette upload, brightness fade-in, tilemap/OAM flush) is
            // still driven for real by the next RunFrame(), same as if a
            // player had actually pressed Start.
            cart->Shell().DebugForceGamemodeInit(*jumpToMode);
        }
    };

    // What the PPU preview panel shows -- either the synthetic hand-built
    // pattern that exercises every PPU feature, or Boot's real live output
    // after a (re)start. Note Boot::RunFrame() runs at the fixed game clock
    // unconditionally below regardless of this selection -- switching back
    // to a Smas mode never needs to "resume" anything except by picking
    // one of the reset buttons again.
    enum class DisplayMode { SyntheticTestPattern, SmasTitleScreen, SmasGameSelectScreen };
    DisplayMode displayMode = DisplayMode::SmasTitleScreen;
    auto ApplyDisplayMode = [&](DisplayMode mode) {
        displayMode = mode;
        switch (mode) {
            case DisplayMode::SyntheticTestPattern:
                ClearVRAMAndCGRAM(bus);
                SetupPPUTestPattern(bus);
                SetupMode7TestPattern(bus);
                SetupHDMATestPattern(bus);
                break;
            case DisplayMode::SmasTitleScreen:
                ResetBoot(std::nullopt);
                break;
            case DisplayMode::SmasGameSelectScreen:
                ResetBoot(uint8_t{1});
                break;
        }
    };
    if (assetsReady) {
        ApplyDisplayMode(displayMode);
    }

    // Import-panel state (only used while !assetsReady).
    RomFileDialogResult romDialog;
    static char romPathBuffer[1024] = {};
    std::string importLog;

    SDL_AudioSpec audioSpec{};
    audioSpec.format = SDL_AUDIO_S16;
    audioSpec.channels = 2;
    audioSpec.freq = kAudioSampleRateHz;
    // No callback: the game loop pushes each game frame's audio into the
    // stream itself (see PumpGameFrameAudio below), so the emulated APU
    // advances in lockstep with the emulated CPU rather than on the audio
    // thread's own schedule.
    SDL_AudioStream* audioStream = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &audioSpec, nullptr, nullptr);
    if (!audioStream) {
        SDL_Log("SDL_OpenAudioDeviceStream failed: %s", SDL_GetError());
    } else {
        SDL_ResumeAudioStreamDevice(audioStream);
    }
    double audioSampleCarry = 0.0;   // fractional sample owed to the next frame
    double audioQueuedFramesEma = kAudioTargetQueuedFrames; // smoothed queue depth, in game frames
    float audioPlaybackRatio = 1.0f;
    std::vector<int16_t> audioFrameBuffer;
    auto PumpGameFrameAudio = [&]() {
        audioSampleCarry += kAudioSamplesPerFrame;
        int sampleCount = static_cast<int>(audioSampleCarry);
        audioSampleCarry -= sampleCount;
        audioFrameBuffer.resize(static_cast<size_t>(sampleCount) * 2);
        apu.SongProvider().RenderAudio(audioFrameBuffer.data(), static_cast<size_t>(sampleCount), kAudioSampleRateHz);
        if (!audioStream) {
            return;
        }
        SDL_PutAudioStreamData(audioStream, audioFrameBuffer.data(),
            sampleCount * static_cast<int>(2 * sizeof(int16_t)));
        // Queue-depth servo (see kAudioTargetQueuedFrames). The raw reading
        // jumps by a whole device chunk each time the device pulls, so it's
        // smoothed before feeding the ratio.
        double queuedFrames = SDL_GetAudioStreamQueued(audioStream) / (2.0 * sizeof(int16_t)) / kAudioSamplesPerFrame;
        audioQueuedFramesEma = audioQueuedFramesEma * 0.9 + queuedFrames * 0.1;
        double ratio = 1.0 + 0.02 * (audioQueuedFramesEma - kAudioTargetQueuedFrames) / kAudioTargetQueuedFrames;
        ratio = std::clamp(ratio, 0.99, 1.01);
        audioPlaybackRatio = static_cast<float>(ratio);
        SDL_SetAudioStreamFrequencyRatio(audioStream, audioPlaybackRatio);
    };

    bool bg3PriorityOnTop = false;
    bool mode7Enabled = false;
    bool hdmaEnabled = false;
    bool mosaicEnabled = false;
    bool windowEnabled = false;
    bool colorMathEnabled = false;
    bool extBGEnabled = false;

    std::array<uint32_t, Soup::PPU::kScreenWidth * Soup::PPU::kScreenHeight> framebuffer{};
    GLuint ppuTexture;
    glGenTextures(1, &ppuTexture);
    glBindTexture(GL_TEXTURE_2D, ppuTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // Fixed-timestep game clock. The host loop runs once per display frame
    // (vsync'd when the driver honors it), but the game advances strictly
    // by wall-clock time at kSnesFrameHz: zero, one, or occasionally two
    // RunFrame()s per host frame on a 60 Hz display, two or three on a
    // 144/165 Hz one -- previously it was one per host frame, i.e. the game
    // ran at whatever the monitor's refresh rate happened to be. Catch-up
    // is capped so a stall (window drag, debugger break) doesn't turn into
    // a burst of fast-forward afterwards.
    const Uint64 perfFrequency = SDL_GetPerformanceFrequency();
    const double gameFramePeriodSec = 1.0 / kSnesFrameHz;
    constexpr int kMaxGameFramesPerHostFrame = 4;
    Uint64 lastHostTick = SDL_GetPerformanceCounter();
    double gameClockAccumulatorSec = 0.0;
    int swapInterval = 0;
    SDL_GL_GetSwapInterval(&swapInterval); // 0 = vsync not in effect, so the loop must sleep itself
    // Measured game-frame rate for the panel, over 1-second windows.
    uint32_t gameFramesThisWindow = 0;
    Uint64 gameRateWindowStartTick = lastHostTick;
    double measuredGameHz = 0.0;
    Uint64 saveCheckTick = lastHostTick;
    // The game is the window's backdrop now, so the debug panels sit on
    // top of it -- which means there has to be a way to get them out of
    // the way. F1 does that. ImGui's keyboard nav is disabled (so arrows
    // and Enter reach the emulated joypad), so F1 is read straight off
    // the SDL event rather than through ImGui.
    bool showOverlay = true;
    // Escape, the window's close button and any other quit request ask
    // first (a stray Escape used to end the session on the spot). While the
    // prompt is up the game clock stops, so nothing happens behind it. Its
    // keys are read off the SDL events like F1's: Y or Enter quits, N or
    // Escape goes back to the game.
    bool quitPromptOpen = false;

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) {
                quitPromptOpen = true;
            }
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                event.window.windowID == SDL_GetWindowID(window)) {
                quitPromptOpen = true;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const SDL_Keycode key = event.key.key;
                if (quitPromptOpen) {
                    if (key == SDLK_Y || key == SDLK_RETURN || key == SDLK_KP_ENTER) {
                        running = false;
                    } else if (key == SDLK_N || key == SDLK_ESCAPE) {
                        quitPromptOpen = false;
                    }
                } else if (key == SDLK_ESCAPE) {
                    quitPromptOpen = true;
                }
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F1) {
                showOverlay = !showOverlay;
            }
        }

        Uint64 nowTick = SDL_GetPerformanceCounter();
        double hostDeltaSec = static_cast<double>(nowTick - lastHostTick) / static_cast<double>(perfFrequency);
        lastHostTick = nowTick;
        if (!quitPromptOpen) {
            gameClockAccumulatorSec += std::min(hostDeltaSec, 0.25);
        }
        int gameFramesThisHostFrame = 0;
        while (gameClockAccumulatorSec >= gameFramePeriodSec && gameFramesThisHostFrame < kMaxGameFramesPerHostFrame) {
            input.Poll();
            if (cart) {
                cart->RunFrame();
            }
            PumpGameFrameAudio();
            gameClockAccumulatorSec -= gameFramePeriodSec;
            ++gameFramesThisHostFrame;
            ++gameFramesThisWindow;
        }
        if (gameFramesThisHostFrame == kMaxGameFramesPerHostFrame) {
            gameClockAccumulatorSec = 0.0; // hopelessly behind: drop the backlog instead of fast-forwarding
        }
        if (nowTick - gameRateWindowStartTick >= perfFrequency) {
            measuredGameHz = gameFramesThisWindow * static_cast<double>(perfFrequency)
                / static_cast<double>(nowTick - gameRateWindowStartTick);
            gameFramesThisWindow = 0;
            gameRateWindowStartTick = nowTick;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        ImGui::Begin("SMAS PC Port - Platform Bootstrap");
        ImGui::Text("SDL3 + OpenGL3 + ImGui are alive.");
        ImGui::Text("Host frame time: %.3f ms (%.1f FPS, vsync %s)", 1000.0f / io.Framerate, io.Framerate,
            swapInterval != 0 ? "on" : "off");
        ImGui::Text("Game clock: %.3f Hz measured (target %.4f Hz, %d game frame(s) this host frame)",
            measuredGameHz, kSnesFrameHz, gameFramesThisHostFrame);

        ImGui::Separator();
        ImGui::Text("libSoup smoke test: Input -> Bus $4218-$421B");
        uint8_t p1Lo = bus.Read8(0x4218);
        uint8_t p1Hi = bus.Read8(0x4219);
        ImGui::Text("P1 raw: $%02X %02X", p1Hi, p1Lo);
        uint16_t p1 = static_cast<uint16_t>((p1Hi << 8) | p1Lo);
        ImGui::Text("Up=%d Down=%d Left=%d Right=%d Start=%d Select=%d A=%d B=%d X=%d Y=%d L=%d R=%d",
            (p1 & Soup::Input::kUp) != 0, (p1 & Soup::Input::kDown) != 0,
            (p1 & Soup::Input::kLeft) != 0, (p1 & Soup::Input::kRight) != 0,
            (p1 & Soup::Input::kStart) != 0, (p1 & Soup::Input::kSelect) != 0,
            (p1 & Soup::Input::kA) != 0, (p1 & Soup::Input::kB) != 0,
            (p1 & Soup::Input::kX) != 0, (p1 & Soup::Input::kY) != 0,
            (p1 & Soup::Input::kL) != 0, (p1 & Soup::Input::kR) != 0);
        ImGui::TextUnformatted("(Arrow keys, Enter=Start, RShift=Select, Z=B, X=A, A=Y, S=X, Q=L, W=R, or a connected gamepad)");
        ImGui::End();

        if (!assetsReady) {
            ImGui::SetNextWindowPos(ImVec2(40, 40), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(640, 0), ImGuiCond_FirstUseEver);
            ImGui::Begin("Import ROM");
            ImGui::TextWrapped(
                "This port ships none of Nintendo's data. Point it at your own Super Mario "
                "All-Stars (USA) ROM once and it extracts everything it needs into Assets/ -- "
                "the ROM itself is neither copied nor modified. It runs again automatically if "
                "any asset file goes missing.");
            ImGui::Text("%zu of %zu asset files missing.", assetsMissingCount, Assets::Manifest().size());
            if (!assetsError.empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s", assetsError.c_str());
            }
            {
                std::lock_guard<std::mutex> lock(romDialog.mutex);
                if (romDialog.ready) {
                    std::snprintf(romPathBuffer, sizeof(romPathBuffer), "%s", romDialog.path.c_str());
                    romDialog.ready = false;
                }
            }
            ImGui::InputText("ROM path", romPathBuffer, sizeof(romPathBuffer));
            ImGui::SameLine();
            if (ImGui::Button("Browse...")) {
                static const SDL_DialogFileFilter kFilters[] = {{"SNES ROM", "sfc;smc"}, {"All files", "*"}};
                SDL_ShowOpenFileDialog(OnRomFileChosen, &romDialog, window, kFilters, 2, nullptr, false);
            }
            if (ImGui::Button("Import") && romPathBuffer[0] != '\0') {
                Assets::ImportReport report = Assets::ImportRomFile(romPathBuffer, assets.Root());
                importLog.clear();
                for (const std::string& message : report.messages) {
                    importLog += message + "\n";
                }
                if (report.ok) {
                    assetsReady = LoadAssetsIntoGame();
                    if (assetsReady) {
                        ApplyDisplayMode(DisplayMode::SmasTitleScreen);
                    }
                }
            }
            if (!importLog.empty()) {
                ImGui::Separator();
                ImGui::TextWrapped("%s", importLog.c_str());
            }
            ImGui::End();
        }

        if (cart) {
            Games::SMAS::Boot& shell = cart->Shell();
            ImGui::Begin("Games::SMAS::Cartridge");
            uint8_t activeGameX2 = cart->ActiveGameX2();
            ImGui::Text("RAM_SMAS_Global_CurrentGameX2 ($7FFF00) = %u  -> %s", activeGameX2,
                activeGameX2 == 0 ? "SMAS shell" : activeGameX2 == 2 ? "SMB1" : "unported subgame");
            ImGui::Separator();
            ImGui::Text("Shell: frame counter %u, game mode %u", shell.FrameCounter(), shell.GameMode());
            ImGui::Text("Shell P1 held=$%04X pressed=$%04X  P2 held=$%04X pressed=$%04X",
                shell.HeldP1(), shell.PressedP1(), shell.HeldP2(), shell.PressedP2());
            const Games::SMB1::Game& smb1 = cart->Smb1();
            ImGui::Text("SMB1: frame counter $%02X, game mode %u, state %u, world %u, sublevel %u",
                smb1.FrameCounter(), smb1.GameMode(), smb1.CurrentState(), smb1.CurrentWorld(), smb1.CurrentLevel());
            ImGui::TextWrapped(
                "SMB1 (M1): launch (Start on game select) runs SMASSMB1Reset; its title screen, the "
                "level-preview screen and the level's first screen load for real (no player, "
                "enemies or scrolling yet -- M2). X or Y (S / A keys) at the SMB1 title returns to "
                "the SMAS title screen through the real SMAS_ResetToSMASTitleScreen path.");
            ImGui::End();

            // The SMB1 debug panel (plan M1f): loader/pipeline readout, jump
            // to a level through the real reset path, a free-scroll step,
            // and the RAM address map as Mesen's memory viewer would show it.
            ImGui::Begin("Games::SMB1");
            {
                Games::SMB1::Game& g = cart->Smb1();
                ImGui::Text("GameMode %u  state %u  loader sub-state $%02X  fade %u  INIDISP mirror $%02X",
                    g.GameMode(), g.CurrentState(), g.LoaderSubState(), g.FadeDirection(), g.ScreenDisplayMirror());
                ImGui::Text("Pipeline: screen $%02X col $%02X  buffer col $%02X  VRAM page $%02X col $%02X  "
                            "stream idx $%04X  groups left $%02X step $%02X",
                    g.DebugPeekRam(0x0725), g.DebugPeekRam(0x0726), g.DebugPeekRam(0x06A0), g.DebugPeekRam(0x0720),
                    g.DebugPeekRam(0x0721), g.DebugPeekRam(0x072C) | (g.DebugPeekRam(0x072D) << 8), g.DebugPeekRam(0x071E),
                    g.DebugPeekRam(0x071F));
                ImGui::Text("Object slots $1300: %02X %02X %02X %02X %02X   Layer1 X $%02X%02X  Layer2 X $%02X%02X  area $%02X class %u type %u",
                    g.DebugPeekRam(0x1300), g.DebugPeekRam(0x1301), g.DebugPeekRam(0x1302), g.DebugPeekRam(0x1303),
                    g.DebugPeekRam(0x1304), g.DebugPeekRam(0x071A), g.DebugPeekRam(0x073F), g.DebugPeekRam(0x0EFE),
                    g.DebugPeekRam(0x0EFD), g.DebugPeekRam(0x00DB), g.DebugPeekRam(0x00BA), g.DebugPeekRam(0x005C));
                ImGui::Separator();
                static int jumpWorld = 1;
                static int jumpLevel = 1;
                ImGui::SetNextItemWidth(80);
                ImGui::InputInt("World", &jumpWorld);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80);
                ImGui::InputInt("Level", &jumpLevel);
                jumpWorld = std::clamp(jumpWorld, 1, 8);
                jumpLevel = std::clamp(jumpLevel, 1, 4);
                ImGui::SameLine();
                if (ImGui::Button("Jump to level")) {
                    cart->DebugLaunchSMB1(static_cast<uint8_t>(jumpWorld - 1), static_cast<uint8_t>(jumpLevel - 1));
                }
                ImGui::SameLine();
                if (ImGui::Button("Scroll +16 px")) {
                    g.DebugScrollOneMetatile();
                }
                ImGui::SameLine();
                // Capture everything needed to reproduce THIS frame's
                // compositing offline: the tilemap is already proven
                // correct for the Layer 2 hills, so the remaining suspect
                // is colour math (BG2 is sub-screen only, CGADSUB = $20 =
                // backdrop only), and that can only be analysed with the
                // exact VRAM/CGRAM/register state of a frame where the
                // defect is on screen.
                if (ImGui::Button("Capture frame")) {
                    auto writeBin = [](const char* name, const void* data, size_t size) {
                        if (std::FILE* out = std::fopen(name, "wb")) {
                            std::fwrite(data, 1, size, out);
                            std::fclose(out);
                        }
                    };
                    writeBin("capture.vram", ppu.DebugVRAM(), 0x10000);
                    writeBin("capture.cgram", ppu.DebugCGRAM(), 512);
                    writeBin("capture.oam", ppu.DebugOAM(), 544);
                    {
                        std::vector<uint8_t> wram(0x20000);
                        for (size_t w = 0; w < wram.size(); ++w) {
                            wram[w] = bus.Read8(static_cast<uint32_t>(0x7E0000 + w));
                        }
                        writeBin("capture.wram", wram.data(), wram.size());
                        // capture.smb1ram is low WRAM through DebugPeekRam.
                        // Since the WRAM migration it equals the first $2000
                        // bytes of capture.wram (SMB1's RAM lives in bus WRAM);
                        // it predates that, when most of SMB1's state was in
                        // C++ members, and stays for the tools that read it.
                        {
                            std::vector<uint8_t> smb1(0x2000);
                            for (size_t r = 0; r < smb1.size(); ++r) {
                                smb1[r] = g.DebugPeekRam(static_cast<uint16_t>(r));
                            }
                            writeBin("capture.smb1ram", smb1.data(), smb1.size());
                        }
                    }
                    if (std::FILE* out = std::fopen("capture.ppm", "wb")) {
                        std::fprintf(out, "P6\n%d %d\n255\n", Soup::PPU::kScreenWidth,
                                     Soup::PPU::kScreenHeight);
                        for (uint32_t px : framebuffer) {
                            const unsigned char rgb[3] = {
                                static_cast<unsigned char>(px & 0xFF),
                                static_cast<unsigned char>((px >> 8) & 0xFF),
                                static_cast<unsigned char>((px >> 16) & 0xFF)};
                            std::fwrite(rgb, 1, 3, out);
                        }
                        std::fclose(out);
                    }
                    const Soup::PPU::DebugBGConfig cfg = ppu.DebugBG();
                    if (std::FILE* out = std::fopen("capture.regs", "w")) {
                        std::fprintf(out,
                                     "BGMODE %02X\nTM %02X\nTS %02X\nOBSEL %02X\n"
                                     "CGWSEL %02X\nCGADSUB %02X\n"
                                     "W12SEL %02X\nW34SEL %02X\nWOBJSEL %02X\n"
                                     "WIN1 %02X-%02X\nWIN2 %02X-%02X\n"
                                     "WBGLOG %02X\nWOBJLOG %02X\n",
                                     cfg.bgMode, cfg.mainScreen, cfg.subScreen, cfg.obsel,
                                     cfg.cgwsel, cfg.cgadsub, cfg.w2123, cfg.w2124, cfg.w2125,
                                     cfg.win1Left, cfg.win1Right, cfg.win2Left, cfg.win2Right,
                                     cfg.bgWindowLogic, cfg.objColorWindowLogic);
                        for (int b = 0; b < 4; ++b) {
                            std::fprintf(out, "BG%d SC %02X NBA %X HOFS %04X VOFS %04X\n", b + 1,
                                         cfg.sc[b], (cfg.nba[b / 2] >> ((b % 2) * 4)) & 0x0F,
                                         cfg.hofs[b], cfg.vofs[b]);
                        }
                        std::fclose(out);
                    }
                    std::printf("CAPTURE written (vram/cgram/oam/wram/regs/ppm)\n");
                    std::fflush(stdout);
                }
                static int bumpColumn = 4;
                static int bumpRow = 6;
                static int bumpTile = 0xE7;
                ImGui::SetNextItemWidth(80.0f);
                ImGui::InputInt("Bump col", &bumpColumn);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                ImGui::InputInt("row", &bumpRow);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                ImGui::InputInt("tile", &bumpTile, 1, 16, ImGuiInputTextFlags_CharsHexadecimal);
                bumpColumn = std::clamp(bumpColumn, 0, 31);
                bumpRow = std::clamp(bumpRow, 0, 12);
                bumpTile = std::clamp(bumpTile, 0, 255);
                ImGui::SameLine();
                if (ImGui::Button("Bump block")) {
                    g.DebugBumpBlock(static_cast<uint8_t>(bumpColumn), static_cast<uint8_t>(bumpRow),
                                     static_cast<uint8_t>(bumpTile));
                }
                ImGui::Separator();
                static char ramFilter[64] = "";
                ImGui::InputText("RAM filter", ramFilter, sizeof(ramFilter));
                if (ImGui::BeginTable("smb1ram", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                                      ImVec2(0, 300))) {
                    ImGui::TableSetupColumn("Name");
                    ImGui::TableSetupColumn("Addr");
                    ImGui::TableSetupColumn("Value");
                    ImGui::TableHeadersRow();
                    for (const Games::SMB1::Game::RamVar& var : g.RamMap()) {
                        if (ramFilter[0] != '\0' && std::string_view(var.name).find(ramFilter) == std::string_view::npos) {
                            continue;
                        }
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(var.name);
                        ImGui::TableNextColumn();
                        ImGui::Text("$%04X", var.address);
                        ImGui::TableNextColumn();
                        std::string bytes;
                        for (uint16_t i = 0; i < var.size && i < 16; ++i) {
                            char buf[4];
                            std::snprintf(buf, sizeof(buf), "%02X ",
                                          g.DebugPeekRam(static_cast<uint16_t>(var.address + i)));
                            bytes += buf;
                        }
                        if (var.size > 16) {
                            bytes += "...";
                        }
                        ImGui::TextUnformatted(bytes.c_str());
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::End();
        }

        ImGui::Begin("SMAS boot sequence (real extracted assets)");
        if (!assetsReady) {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Assets not loaded -- see the Import ROM panel.");
        } else {
            ImGui::TextUnformatted("Assets loaded from Assets/ (see Assets/AssetManifest.h).");
            if (ImGui::Button("Restart at Title Screen")) {
                ApplyDisplayMode(DisplayMode::SmasTitleScreen);
            }
            ImGui::SameLine();
            if (ImGui::Button("Restart, jump to Game Select")) {
                ApplyDisplayMode(DisplayMode::SmasGameSelectScreen);
            }
            ImGui::SameLine();
            if (ImGui::Button("Synthetic PPU test pattern")) {
                ApplyDisplayMode(DisplayMode::SyntheticTestPattern);
            }
            ImGui::TextWrapped(
                "The two \"Restart\" buttons above destroy and recreate Boot from scratch (plus "
                "re-clear VRAM/CGRAM/OAM) before running it -- the same as a real power cycle, "
                "and safe to press as many times as you like for repeat visual passes. Save data "
                "under Save/ is untouched either way. There's no time limit anywhere in this app: "
                "the window and the simulation stay up until you close it or press Escape, so "
                "there's no rush comparing against a reference.");
            ImGui::TextWrapped(
                "GameMode00-06 (splash -> title -> game select -> file-select/erase-file menu) "
                "are all translated at the state-machine level now, and RunFrame() below runs "
                "that real logic live, at the real game clock -- this isn't a static snapshot. From the "
                "title screen, press Start (Enter) once the idle chatter begins to trigger the "
                "real triangle-wipe transition into Game Select; from there, arrow keys move the "
                "cursor and adjust world/level, Enter confirms a file, and A (Z or X, either "
                "controller) while adjusting a file opens the erase-file menu. \"Restart, jump to "
                "Game Select\" skips straight there if you don't want to wait through the splash/"
                "title sequence first.");
            ImGui::TextWrapped(
                "None of this has been visually confirmed against real hardware yet outside the "
                "title screen itself -- that's what this pass is for. Known, deliberately-deferred "
                "issue already spotted on the title screen: colors are washed out with a blue "
                "hue, and the splash screen's background should be black, not light blue -- "
                "color/palette accuracy is being tracked separately and isn't being chased yet.");
        }
        ImGui::End();

        ImGui::Begin("libSoup APU");
        ImGui::Text("Audio device: %s", audioStream ? "open" : "FAILED TO OPEN (see console)");
        if (audioStream) {
            ImGui::Text("Queued ahead of device: %.1f game frames (target %.0f), playback ratio %.4f",
                audioQueuedFramesEma, kAudioTargetQueuedFrames, audioPlaybackRatio);
        }
        ImGui::Text("Provider: %s", haveSpcEngine
            ? "SpcSongProvider -- real Snes_Spc core running Assets/Audio/SMAS_SPCEngine.bin"
            : "SilentSongProvider (Assets/Audio/SMAS_SPCEngine.bin not found -- run Tools/ExtractAudio)");
        ImGui::Text("Runtime sample banks (chatter/instrument swap): %s",
            haveAudioSampleData ? "loaded" : "NOT loaded -- run Tools/ExtractAudio");
        ImGui::Text("Ports as the CPU reads them (engine echo): $2140=%02X $2141=%02X $2142=%02X $2143=%02X",
            bus.Read8(0x2140), bus.Read8(0x2141), bus.Read8(0x2142), bus.Read8(0x2143));

        ImGui::Separator();
        ImGui::TextUnformatted(
            "Manual port writes (ROUTINE_SMAS_PlaySoundEffectsAndMusic mapping: $2142=music, "
            "$2140/$2141/$2143=SFX). The real engine reacts to port CHANGES, so the same id "
            "twice in a row needs a 0 in between -- the game's own flush handles that; here, "
            "write 0 by hand.");
        static uint8_t testMusicId = 1;
        ImGui::InputScalar("music id ($2142)", ImGuiDataType_U8, &testMusicId);
        if (ImGui::Button("Write music port")) {
            bus.Write8(0x2142, testMusicId);
        }
        static uint8_t testSfxId = 1;
        ImGui::InputScalar("SFX id ($2140)", ImGuiDataType_U8, &testSfxId);
        ImGui::SameLine();
        if (ImGui::Button("Write SFX port")) {
            bus.Write8(0x2140, testSfxId);
        }
        ImGui::End();

        // These checkboxes only mean anything for the synthetic test
        // pattern -- gated behind displayMode so they don't stomp real
        // SMAS state every frame (BUG, found 2026-09-17: this block used
        // to run unconditionally, silently overwriting InitializeCurrentGamemode's
        // real BGMODE=3 with a hardcoded BGMODE=1 every single frame --
        // the actual cause of "garbled title screen", not a decode bug).
        if (displayMode == DisplayMode::SyntheticTestPattern) {
            bus.Write8(0x2105, mode7Enabled ? 0x07
                : static_cast<uint8_t>(0x01 | (bg3PriorityOnTop ? 0x08 : 0x00)));
            bus.Write8(0x420C, hdmaEnabled ? 0x01 : 0x00);

            // Mosaic: 8x8 blocks on BG1 collapse its 4px red/4px transparent
            // pattern to whichever color the block's left edge (a multiple of
            // 8) has -- always the opaque/red side -- so x=4 should turn red.
            bus.Write8(0x2106, mosaicEnabled ? 0x71 : 0x00); // size=7(->8px), BG1 enabled

            // Window: Window1 covers x=0..127, BG1 set to hide INSIDE it, so
            // the left half falls through to BG2 (blue) while the right half
            // is unaffected.
            bus.Write8(0x2126, 0x00);
            bus.Write8(0x2127, 127);
            bus.Write8(0x2123, windowEnabled ? 0x02 : 0x00); // BG1 Window1 = "Inside"

            // Color math: add fixed color (pure blue, max intensity) into
            // whichever layer wins each pixel, when that layer's bit is set in
            // $2131. BG1's red pixels should turn magenta.
            bus.Write8(0x2132, 0x9F); // set blue channel = $1F (bit7 selects blue)
            bus.Write8(0x2131, colorMathEnabled ? 0x01 : 0x00); // enable color math for BG1
            bus.Write8(0x2133, extBGEnabled ? 0x40 : 0x00); // SETINI: Mode 7 EXTBG
        }

        // The PPU is a per-pixel software compositor, so only re-render
        // when the emulated state could have changed: after a game frame,
        // or in synthetic mode where the checkboxes above poke registers
        // directly.
        if (gameFramesThisHostFrame > 0 || displayMode == DisplayMode::SyntheticTestPattern) {
            // SOUP_BG2_WATCH=1: report any BG2 column that is visible on
            // screen while still holding $0000 -- never written, not even
            // cleared. Such a column draws tile 0 in palette 0, which is
            // real (wrong) graphics rather than the transparent blank
            // $1024, and that is the shape of the reported "hills split
            // apart" defect. Neither the port nor the ROM clears BG2's
            // second page (CODE_0480EF covers $0800-$0BFF only), so page 1
            // depends entirely on the column producer having written every
            // column before the camera reaches it.
            //
            // This lives in the app rather than the probe because the
            // defect has only ever been observed in continuous play, which
            // no scripted run has been able to reproduce.
            static const bool bg2Watch = std::getenv("SOUP_BG2_WATCH") != nullptr;
            // Gated to SMB1 actually running a level: BG2 means something
            // different on the shell's title screen and menus, where this
            // otherwise fires constantly at hofs=0000 and drowns out the
            // real thing. $7FFF00 = CurrentGameX2 ($02 = SMB1), $0772 = the
            // game mode (1 = in a level), $000F = the player state.
            // (SMB1's RAM has lived in bus WRAM since the WRAM migration,
            // so DebugPeekRam and a bus read of $7E0000+ now agree. Before
            // it, most of this state was in C++ members and a bus read
            // silently never matched -- which made this watch never fire.)
            bool inSmb1Level = false;
            if (cart && cart->ActiveGameX2() == 0x02) {
                const Games::SMB1::Game& smb1watch = cart->Smb1();
                // Use the named accessors, not raw addresses. $0770 is the
                // GAME MODE (1 = in a level) and $0772 the CURRENT STATE
                // (3 = gameplay running); comparing $0772 against 1 -- the
                // game mode's value -- is what made this gate fail for a
                // whole playthrough while looking plausible. This is the
                // same pair Smb1PlayerProbe arms on.
                const uint8_t pstate = smb1watch.DebugPeekRam(0x000F);
                inSmb1Level = smb1watch.GameMode() == 0x01 &&
                              smb1watch.CurrentState() == 0x03 &&
                              (pstate == 0x08 || pstate == 0x05);
            }
            if (bg2Watch && gameFramesThisHostFrame > 0 && inSmb1Level) {
                const Soup::PPU::DebugBGConfig cfg = ppu.DebugBG();
                const uint8_t* vram = ppu.DebugVRAM();
                const uint32_t base = ((cfg.sc[1] >> 2) & 0x3F) * 0x400u;
                const int firstCol = (cfg.hofs[1] >> 3) & 63;
                // 32 whole columns, plus the 33rd ONLY when the scroll is
                // not a multiple of 8 and a sliver of it is actually on
                // screen. Always checking 33 reports the column just past
                // the right edge, which contributes no pixels -- that alone
                // produced ~2800 spurious "c32" hits at level start, where
                // BG2's page 1 is legitimately still unwritten because
                // CODE_0480EF never clears it.
                const int columnsOnScreen = (cfg.hofs[1] & 7) != 0 ? 33 : 32;
                std::string unwritten;
                for (int step = 0; step < columnsOnScreen; ++step) {
                    const int col = (firstCol + step) & 63;
                    bool allZero = true;
                    for (int row = 0; row < 32 && allZero; ++row) {
                        const uint32_t word =
                            base + (col >= 32 ? 0x400u : 0u) + row * 32u + (col & 31);
                        if (vram[word * 2] || vram[word * 2 + 1]) allZero = false;
                    }
                    if (allZero) {
                        unwritten += " c" + std::to_string(col);
                    }
                }
                if (!unwritten.empty()) {
                    std::printf("BG2WATCH hofs=%04X unwritten-but-visible:%s\n",
                                cfg.hofs[1], unwritten.c_str());
                    std::fflush(stdout);
                }
                // Positive control. Without it, "no hits" is ambiguous
                // between "no defect" and "the gate never passed" -- and
                // the gate HAS silently failed once already, by reading
                // SMB1 state off the bus when it lives in C++ members.
                static int bg2Alive = 0;
                if ((bg2Alive++ % 120) == 0) {
                    std::printf("BG2WATCH alive frame=%d hofs=%04X\n",
                                bg2Alive - 1, cfg.hofs[1]);
                    std::fflush(stdout);
                }
            }
            ppu.RenderFrame(framebuffer.data(), bus, hdma, irq);
            glBindTexture(GL_TEXTURE_2D, ppuTexture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, Soup::PPU::kScreenWidth, Soup::PPU::kScreenHeight,
                0, GL_RGBA, GL_UNSIGNED_BYTE, framebuffer.data());
        }

        // The video output is the window's own backdrop, drawn into the
        // main viewport's background draw list -- ImGui renders that
        // before every window, so the debug panels overlay the game
        // rather than the game living inside a panel of its own. It used
        // to be an ImGui::Image in a "Game View" window.
        //
        // 256x224 is scaled to the largest whole multiple that fits and
        // centred, so pixels stay square and crisp against the GL_NEAREST
        // filter set on the texture; a window too small for 1x falls back
        // to a fractional fit rather than clipping.
        {
            const ImGuiViewport* vp = ImGui::GetMainViewport();
            const float fitScale = std::min(vp->Size.x / Soup::PPU::kScreenWidth,
                                            vp->Size.y / Soup::PPU::kScreenHeight);
            const float scale = fitScale >= 1.0f ? std::floor(fitScale) : fitScale;
            const float drawW = Soup::PPU::kScreenWidth * scale;
            const float drawH = Soup::PPU::kScreenHeight * scale;
            const ImVec2 topLeft(vp->Pos.x + (vp->Size.x - drawW) * 0.5f,
                                 vp->Pos.y + (vp->Size.y - drawH) * 0.5f);
            ImGui::GetBackgroundDrawList()->AddImage(
                static_cast<ImTextureID>(ppuTexture), topLeft,
                ImVec2(topLeft.x + drawW, topLeft.y + drawH));
        }

        // Everything from here to ImGui::Render() is the overlay, so F1
        // can drop the lot and leave just the picture. Built inside a
        // plain `if` rather than skipped with a `continue`, so the frame
        // pacing and the SRAM flush at the bottom of the loop still run.
        if (showOverlay) {

        ImGui::Begin("Synthetic PPU test pattern debug");
        ImGui::TextUnformatted(
            "Only meaningful in \"Synthetic PPU test pattern\" mode (see the SMAS boot sequence "
            "panel) -- these checkboxes write straight to PPU registers unconditionally when that "
            "mode is active, and are no-ops otherwise.");
        ImGui::TextUnformatted("Red bars = BG1 (transparent gaps), blue = BG2, yellow = BG3, white sprite at (100,50).");
        ImGui::Checkbox("BGMODE bit3: BG3 priority tiles draw above BG1/BG2", &bg3PriorityOnTop);
        ImGui::Checkbox("Mode 7 (identity matrix, cyan tile at map origin)", &mode7Enabled);
        ImGui::Checkbox("HDMA: shear BG1 via per-scanline BG1HOFS = Y", &hdmaEnabled);
        ImGui::Checkbox("Mosaic: 8px blocks on BG1", &mosaicEnabled);
        ImGui::Checkbox("Window: hide BG1 for x<128", &windowEnabled);
        ImGui::Checkbox("Color math: add fixed blue into the winning layer", &colorMathEnabled);
        ImGui::Checkbox("Mode 7 EXTBG: enable BG2 tile at (8,192)", &extBGEnabled);
        for (int group = 0; group < 4; ++group) {
            int base = group * 4;
            ImGui::Text("row0 x=%2d..%2d: $%08X $%08X $%08X $%08X", base, base + 3,
                framebuffer[base], framebuffer[base + 1], framebuffer[base + 2], framebuffer[base + 3]);
        }
        // Sprite spans x=[100,108), y=[50,58); check a pixel inside vs. just outside.
        auto at = [&](int px, int py) { return framebuffer[py * Soup::PPU::kScreenWidth + px]; };
        ImGui::Text("sprite (100,50) inside=$%08X  left-edge(99,50)=$%08X  right-edge(108,50)=$%08X",
            at(100, 50), at(99, 50), at(108, 50));
        ImGui::Text("mode7 tile(3,195)=$%08X (expect cyan $FFFFFF00)  outside(20,20)=$%08X (expect backdrop $FF000000)",
            at(3, 195), at(20, 20));
        ImGui::Text("hdma (0,0)=$%08X  (0,5)=$%08X  -- with HDMA on, (0,5) should differ from (0,0) (shifted into BG1's gap)",
            at(0, 0), at(0, 5));
        ImGui::Text("mosaic (4,0)=$%08X -- expect red $FF0000FF once enabled (was blue $FFFF0000)", at(4, 0));
        ImGui::Text("window (0,0)=$%08X (expect blue once enabled)  (200,0)=$%08X (expect unaffected)",
            at(0, 0), at(200, 0));
        ImGui::Text("colormath (0,0)=$%08X (expect magenta $FFFF00FF once enabled)", at(0, 0));
        ImGui::Text("extbg (11,195)=$%08X (needs Mode 7 + EXTBG both on; expect magenta $FFFF00FF, else backdrop)",
            at(11, 195));
        ImGui::Text("scanline limit: accepted sprite1 (0,63)=$%08X (expect white)", at(0, 63));
        // x=134 falls in sprite33's x=[128,136) span but outside sprite32's
        // x=[124,132) -- sprites are spaced 4px apart but are 8px wide, so
        // adjacent ones overlap and x=128 itself is covered by BOTH.
        ImGui::Text("scanline limit: dropped sprite33 (134,63)=$%08X (expect BG1 red, NOT white)", at(134, 63));
        ImGui::Text("$213E status = $%02X (expect bit6/range-over set: $40-$7F range)", bus.Read8(0x213E));
        ImGui::End();

        } // if (showOverlay)

        // The quit prompt, outside the overlay so F1 does not hide it.
        if (quitPromptOpen && !ImGui::IsPopupOpen("Quit?")) {
            ImGui::OpenPopup("Quit?");
        }
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal("Quit?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
            ImGui::TextUnformatted("Quit the SMAS PC Port?");
            ImGui::TextDisabled("Y / Enter: quit     N / Esc: keep playing");
            if (ImGui::Button("Yes", ImVec2(96, 0))) {
                running = false;
            }
            ImGui::SameLine();
            if (ImGui::Button("No", ImVec2(96, 0))) {
                quitPromptOpen = false;
            }
            if (!quitPromptOpen) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        ImGui::Render();
        // Persist SRAM at most once a second, and only when it actually
        // changed -- 8KB of std::equal per second is free, and SMAS
        // writes SRAM rarely (a save, a file erase, a game-select
        // commit), so in practice this is a handful of writes a session.
        // `nowTick` is the one this loop already sampled at the top.
        if (nowTick - saveCheckTick >= perfFrequency) {
            saveCheckTick = nowTick;
            flushSaveIfDirty();
        }

        int drawableW, drawableH;
        SDL_GetWindowSizeInPixels(window, &drawableW, &drawableH);
        glViewport(0, 0, drawableW, drawableH);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f); // letterbox around the picture
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        SDL_GL_SwapWindow(window);

        // Without vsync the swap returns immediately, so pace the host loop
        // ourselves: sleep until the next game frame is due (leaving a
        // little margin for timer granularity) instead of spinning.
        if (swapInterval == 0 && gameFramesThisHostFrame == 0) {
            double remainingSec = gameFramePeriodSec - gameClockAccumulatorSec;
            if (remainingSec > 0.002) {
                SDL_DelayNS(static_cast<Uint64>((remainingSec - 0.001) * 1e9));
            }
        }
    }

    // A clean exit gets the last word, so the second since the previous
    // check is not lost.
    if (flushSaveIfDirty()) {
        SDL_Log("SRAM written to Save/ on exit.");
    }

    glDeleteTextures(1, &ppuTexture);

    if (audioStream) {
        SDL_DestroyAudioStream(audioStream); // also closes the device it opened
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    SDL_GL_DestroyContext(glContext);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
