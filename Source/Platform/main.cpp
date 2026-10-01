// The platform layer: the SDL3 window and GL context, the fixed-timestep
// game clock with lockstep audio, SRAM persistence, and the ImGui overlay.
// The overlay itself lives in Source/UI (the Escape menu, its pages and the
// dev windows); this file owns the objects it acts on and hands them over
// in one UI::UIContext.

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <optional>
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
#include "Core/SpcSongProvider.h"
#include "Games/SMAS/Boot.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"
#include "Packs/Library.h"
#include "Packs/Pack.h"
#include "Packs/PlaySpec.h"
#include "Packs/Runtime.h"
#include "Platform/SyntheticPattern.h"
#include "UI/Archipelago.h"
#include "UI/CVar.h"
#include "UI/FrameCapture.h"
#include "UI/GameOptions.h"
#include "UI/GameTools.h"
#include "UI/InputBindings.h"
#include "UI/ItemToasts.h"
#include "UI/PackReload.h"
#include "UI/Menu.h"
#include "UI/SaveModes.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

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

// SOUP_BG2_WATCH=1: report any BG2 column that is visible on screen while
// still holding $0000 -- never written, not even cleared. Such a column
// draws tile 0 in palette 0, which is real (wrong) graphics rather than the
// transparent blank $1024, and that is the shape of the reported "hills
// split apart" defect. Neither the port nor the ROM clears BG2's second
// page (CODE_0480EF covers $0800-$0BFF only), so page 1 depends entirely on
// the column producer having written every column before the camera
// reaches it.
//
// This lives in the app rather than the probe because the defect has only
// ever been observed in continuous play, which no scripted run has been
// able to reproduce.
void RunBg2Watch(Games::SMAS::Cartridge* cart, const Soup::PPU& ppu) {
    // Gated to SMB1 actually running a level: BG2 means something different
    // on the shell's title screen and menus, where this otherwise fires
    // constantly at hofs=0000 and drowns out the real thing.
    if (!cart || cart->ActiveGameX2() != 0x02) {
        return;
    }
    const Games::SMB1::Game& smb1 = cart->Smb1();
    // Use the named accessors, not raw addresses. $0770 is the GAME MODE
    // (1 = in a level) and $0772 the CURRENT STATE (3 = gameplay running);
    // comparing $0772 against 1 -- the game mode's value -- is what made
    // this gate fail for a whole playthrough while looking plausible. This
    // is the same pair Smb1PlayerProbe arms on.
    const uint8_t pstate = smb1.DebugPeekRam(0x000F);
    if (!(smb1.GameMode() == 0x01 && smb1.CurrentState() == 0x03 && (pstate == 0x08 || pstate == 0x05))) {
        return;
    }
    const Soup::PPU::DebugBGConfig cfg = ppu.DebugBG();
    const uint8_t* vram = ppu.DebugVRAM();
    const uint32_t base = ((cfg.sc[1] >> 2) & 0x3F) * 0x400u;
    const int firstCol = (cfg.hofs[1] >> 3) & 63;
    // 32 whole columns, plus the 33rd ONLY when the scroll is not a
    // multiple of 8 and a sliver of it is actually on screen. Always
    // checking 33 reports the column just past the right edge, which
    // contributes no pixels -- that alone produced ~2800 spurious "c32"
    // hits at level start, where BG2's page 1 is legitimately still
    // unwritten because CODE_0480EF never clears it.
    const int columnsOnScreen = (cfg.hofs[1] & 7) != 0 ? 33 : 32;
    std::string unwritten;
    for (int step = 0; step < columnsOnScreen; ++step) {
        const int col = (firstCol + step) & 63;
        bool allZero = true;
        for (int row = 0; row < 32 && allZero; ++row) {
            const uint32_t word = base + (col >= 32 ? 0x400u : 0u) + row * 32u + (col & 31);
            if (vram[word * 2] || vram[word * 2 + 1]) allZero = false;
        }
        if (allZero) {
            unwritten += " c" + std::to_string(col);
        }
    }
    if (!unwritten.empty()) {
        std::printf("BG2WATCH hofs=%04X unwritten-but-visible:%s\n", cfg.hofs[1], unwritten.c_str());
        std::fflush(stdout);
    }
    // Positive control. Without it, "no hits" is ambiguous between "no
    // defect" and "the gate never passed" -- and the gate HAS silently
    // failed once already, by reading SMB1 state off the bus when it lived
    // in C++ members.
    static int bg2Alive = 0;
    if ((bg2Alive++ % 120) == 0) {
        std::printf("BG2WATCH alive frame=%d hofs=%04X\n", bg2Alive - 1, cfg.hofs[1]);
        std::fflush(stdout);
    }
}

// Where the 256x224 picture goes in a viewport of `size`, per the Video
// settings (Settings > Video). Square pixels shows the frame as the PPU
// made it (8:7); 4:3 widens each pixel by 8/7 as a television did; stretch
// fills the window. Integer scaling rounds the height's scale down to a
// whole multiple when the picture fits at 1x or more.
void PictureRect(const ImVec2& origin, const ImVec2& size, ImVec2& topLeft, ImVec2& bottomRight) {
    const int aspect = UI::CVarGetInt("gVideo.Aspect", 0);
    const float pixelAspect = aspect == 1 ? 8.0f / 7.0f : 1.0f;
    float drawW = size.x;
    float drawH = size.y;
    if (aspect != 2) {
        const float frameW = Soup::PPU::kScreenWidth * pixelAspect;
        const float frameH = static_cast<float>(Soup::PPU::kScreenHeight);
        const float fitScale = std::min(size.x / frameW, size.y / frameH);
        const float scale = (UI::CVarGetBool("gVideo.IntegerScale", true) && fitScale >= 1.0f)
            ? std::floor(fitScale) : fitScale;
        drawW = frameW * scale;
        drawH = frameH * scale;
    }
    topLeft = ImVec2(origin.x + (size.x - drawW) * 0.5f, origin.y + (size.y - drawH) * 0.5f);
    bottomRight = ImVec2(topLeft.x + drawW, topLeft.y + drawH);
}

} // namespace

int main(int argc, char** argv) {
    // `--rom <path>`: import assets from that ROM before starting, when
    // any are missing (the same thing the in-app panel does; for
    // unattended/first-run scripting).
    const char* romPathArg = nullptr;
    // `--pack <dir>`: a content pack (Source/Packs/, docs/EDITOR_PLAN.md §5)
    // installed onto the bus, its levels played in the slots it names.
    // `--play <game:world-level>`: start straight in that level, over and
    // over (Cartridge::StartTestLevel; Packs/PlaySpec.h has the forms) --
    // the editor's "Open in the port". A test session never writes SRAM to
    // Save/: the test start puts its level in the save buffer.
    const char* packDirArg = nullptr;
    const char* playArg = nullptr;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--rom") == 0) {
            romPathArg = argv[i + 1];
        } else if (std::strcmp(argv[i], "--pack") == 0) {
            packDirArg = argv[i + 1];
        } else if (std::strcmp(argv[i], "--play") == 0) {
            playArg = argv[i + 1];
        }
    }
    // `--play level:<name>` names one of the pack's levels (the pack-level
    // content ID), resolved once the pack is installed (StartPlayRequest);
    // until then playRequest is a placeholder, which still makes this a
    // test session.
    const bool playByName = playArg && std::strncmp(playArg, "level:", 6) == 0;
    std::optional<Games::ForeignRequest> playRequest;
    if (playByName) {
        playRequest = Games::ForeignRequest{};
    } else if (playArg) {
        std::string playError;
        playRequest = Packs::ParsePlaySpec(playArg, playError);
        if (!playRequest) {
            SDL_Log("--play %s: %s", playArg, playError.c_str());
        }
    }

    // Settings persist in settings.ini beside Save/ (UI/CVar.h). Loaded
    // before the window so the Video settings apply from the first frame.
    UI::CVarLoad("settings.ini");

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
        "Steamy Meaty Automated Soup v" SMASPORT_VERSION,
        1280, 720,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return 1;
    }
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    SDL_GLContext glContext = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, glContext);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // ImGuiConfigFlags_NavEnableKeyboard is switched on only while the menu
    // is open (the game is paused then). With the menu closed, arrow keys
    // and Enter are the emulated game's own D-pad/Start (see Soup::Input),
    // and keyboard nav would also move focus between and activate dev
    // window widgets -- which once fought with navigating the real SMAS
    // game-select screen.

    ImGui_ImplSDL3_InitForOpenGL(window, glContext);
    ImGui_ImplOpenGL3_Init("#version 330");
    // Runs every UI_REGISTER (the menu's pages and the dev windows), loads
    // the font and applies the style.
    UI::Menu& menu = UI::Menu::Get();
    menu.Init();

    Soup::Bus bus;
    Soup::Input input;
    input.AttachToBus(bus);
    // Settings > Controls' bindings (UI/InputBindings.h), from settings.ini.
    UI::LoadInputBindings(input);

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
    // file is missing, through the "Import ROM" window below (or `--rom
    // <path>`). Until every manifest entry is present the game doesn't
    // start; the window just shows that panel. Once loaded, the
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
    // The pack in use: --pack's folder, else the one the Packs tab picked
    // (gPacks.Active, a folder under Packs/), else none. Custom mode's save
    // set is its own (Save/packs/<id>/); with no pack that loads there is no
    // Custom mode, so a session left in it starts in Normal.
    constexpr const char* kPacksRoot = "Packs";
    std::string packSource = packDirArg ? packDirArg : UI::CVarGetString("gPacks.Active", "");
    auto PackDir = [&](const std::string& source) {
        return packDirArg ? std::filesystem::path(packDirArg) : std::filesystem::path(kPacksRoot) / source;
    };
    // The save mode the app was left in (UI/SaveModes.h), and a NEW file's
    // stripe so a mode's missing files load as NEW, not as started ones.
    saveData.SetMode(static_cast<Games::SMAS::SaveMode>(
        std::clamp(UI::CVarGetInt(UI::kCVarSaveMode, 0), 0, Games::SMAS::kSaveModeCount - 1)));
    if (havePremadeSaveFileData) {
        saveData.SetBlankFileStripe(Games::SMAS::Boot::BlankFileStripe(premadeSaveFileData));
    }
    saveData.SetArchipelagoSlot(UI::CVarGetString(UI::kCVarArchipelagoSlot, "")); // Archipelago mode's save set
    if (!packSource.empty()) {
        std::string packError;
        if (const std::optional<Packs::Pack> pack = Packs::Load(PackDir(packSource), packError)) {
            saveData.SetCustomSet(Packs::SaveSetName(*pack, PackDir(packSource)));
        }
    }
    if (saveData.Mode() == Games::SMAS::SaveMode::Custom && saveData.CustomSet().empty()) {
        saveData.SetMode(Games::SMAS::SaveMode::Normal);
    }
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
        if (playRequest) {
            return false; // a test session (--play): Save/ is left as it was
        }
        if (std::equal(sramMirror.begin(), sramMirror.end(), bus.SRAMData()) && !saveData.RecordsDirty()) {
            return false;
        }
        saveData.SaveFrom(bus);
        std::copy(bus.SRAMData(), bus.SRAMData() + bus.SRAMSize(), sramMirror.begin());
        return true;
    };

    // Games::SMAS::Cartridge owns the shell AND the subgame modules and
    // dispatches each frame to whichever one $7FFF00 says is running.
    // "Restart" (Dev Tools, the menu's Reset button) destroys and rebuilds
    // it from scratch, plus re-clears VRAM/CGRAM/OAM, rather than trying
    // to hand-reset dozens of transient fields -- a whole-cartridge power
    // cycle, with no stale state leaking between passes. SRAM (saveData,
    // above) is untouched, as a real power cycle wouldn't erase cart SRAM.
    // WRAM is zeroed, as the app's first start finds it: the shell's
    // power-on never clears $7FFF00, so a restart while a game (or an
    // attract demo) ran used to leave the new cartridge dispatching that
    // game's module, none of its set-up done -- a garbled screen.
    std::optional<Games::SMAS::Cartridge> cart;
    auto ResetBoot = [&](std::optional<uint8_t> jumpToMode) {
        cart.reset(); // (its destructor puts back SRAM a test level changed)
        std::fill(bus.Wram(), bus.Wram() + Soup::Bus::kWRAMSize, uint8_t{0});
        Platform::ClearVRAMAndCGRAM(bus);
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

    // Everything the UI sees and can ask for (UI/UIContext.h).
    UI::UIContext ui;
    ui.bus = &bus;
    ui.ppu = &ppu;
    ui.apu = &apu;
    ui.input = &input;
    ui.window = window;
    ui.cart = &cart;
    ui.saveData = &saveData;
    ui.findAsset = [&](const char* name) { return assets.Find(name); };

    // The synthetic PPU test pattern (Platform/SyntheticPattern.h) replaces
    // the cartridge's picture while it is on: the cartridge stays built but
    // stops running, and its raster IRQ is switched off so the pattern is
    // the PPU's only input.
    auto ShowSyntheticPattern = [&]() {
        ui.syntheticPatternActive = true;
        bus.Write8(0x4200, 0x00); // NMITIMEN: no V-IRQ from the cartridge's last setup
        Platform::ClearVRAMAndCGRAM(bus);
        Platform::SetupSyntheticPattern(bus);
    };
    auto RestartCartridge = [&](std::optional<uint8_t> jumpToMode) {
        ui.syntheticPatternActive = false;
        ui.emulation = {};
        ResetBoot(jumpToMode);
    };
    ui.restartAtTitle = [&] { RestartCartridge(std::nullopt); };
    ui.restartAtGameSelect = [&] { RestartCartridge(uint8_t{1}); };
    ui.showSyntheticPattern = ShowSyntheticPattern;

    // The pack in use (above): laid out and mapped once the assets are on
    // the bus (the runtime reads the cartridge's level-ID tables) and before
    // the cartridge is built (a guest machine copies the ROM when it is made).
    ui.packSource = packSource;
    std::string installedSaveSet; // the installed pack's Custom save set
    // Live reload (docs/EDITOR_PLAN.md §4): the installed pack, and its two
    // files' times as they were when it was read. WatchPack compares them
    // once a second.
    struct PackFileTimes {
        std::filesystem::file_time_type json{}, content{};
        bool operator==(const PackFileTimes&) const = default;
    };
    auto ReadPackFileTimes = [](const std::filesystem::path& dir) {
        PackFileTimes t;
        std::error_code ec;
        t.json = std::filesystem::last_write_time(dir / "pack.json", ec);
        t.content = std::filesystem::last_write_time(dir / "content.bin", ec);
        return t;
    };
    std::filesystem::path installedDir;
    std::optional<Packs::Pack> installedPack;
    PackFileTimes installedTimes, failedTimes;
    auto InstallPack = [&]() {
        Packs::ClearExpansion(bus); // whatever pack was there before
        ui.pack = nullptr;
        ++ui.packGeneration;
        ui.packReloadPending = false;
        installedSaveSet.clear();
        installedDir.clear();
        installedPack.reset();
        if (ui.packSource.empty()) return;
        const std::filesystem::path dir = PackDir(ui.packSource);
        installedDir = dir;
        installedTimes = ReadPackFileTimes(dir); // before reading: a write meanwhile shows as a change
        std::string packError;
        const std::optional<Packs::Pack> pack = Packs::Load(dir, packError);
        if (pack) ui.pack = Packs::Installed::Install(*pack, bus, packError);
        if (ui.pack) {
            installedPack = pack;
            installedSaveSet = Packs::SaveSetName(*pack, dir);
            SDL_Log("Pack \"%s\" installed: %zu levels, %zu bytes", pack->name.c_str(), pack->levels.size(),
                    ui.pack->Placed().BytesUsed());
        } else {
            SDL_Log("Pack %s: %s", dir.string().c_str(), packError.c_str());
            ui.packNotice = "The pack in " + dir.string() + " could not be used: " + packError;
        }
    };
    // Custom mode follows the installed pack: its save set is the pack's,
    // and with no pack it gives way to Normal. `enter`: the player chose a
    // pack, so play it -- switch to Custom mode.
    auto SyncCustomSaves = [&](bool enter) {
        using Games::SMAS::SaveMode;
        if (installedSaveSet.empty()) {
            if (saveData.Mode() == SaveMode::Custom) {
                saveData.SwitchMode(bus, SaveMode::Normal);
                UI::CVarSetInt(UI::kCVarSaveMode, static_cast<int32_t>(SaveMode::Normal));
            }
            saveData.SwitchCustomSet(bus, "");
            return;
        }
        saveData.SwitchCustomSet(bus, installedSaveSet);
        if (enter && saveData.Mode() != SaveMode::Custom) {
            saveData.SwitchMode(bus, SaveMode::Custom);
            UI::CVarSetInt(UI::kCVarSaveMode, static_cast<int32_t>(SaveMode::Custom));
        }
    };
    ui.setActivePack = [&](const std::string& folder) {
        cart.reset(); // first: a test level's SRAM goes back before any save set is written
        packDirArg = nullptr; // the tab's choice replaces --pack's
        ui.packSource = folder;
        UI::CVarSetString("gPacks.Active", folder);
        InstallPack();
        SyncCustomSaves(true);
        RestartCartridge(std::nullopt); // a pack must be in place before anything copies the ROM
    };
    // A pack's folder dropped on the window: copied into Packs/ and used.
    auto DropPack = [&](const char* path) {
        std::string dropError;
        const std::optional<std::string> folder = Packs::ImportIntoLibrary(path, kPacksRoot, dropError);
        if (!folder) {
            ui.packNotice = std::string("Not added: ") + dropError;
            SDL_Log("Dropped %s: %s", path, dropError.c_str());
            return;
        }
        ui.setActivePack(*folder);
        ui.packNotice = ui.pack ? "Added and now in use: " + *folder : ui.packNotice;
    };
    // Live reload, the three cases (docs/EDITOR_PLAN.md §4):
    //  - testing: the level under test starts again with the changed pack;
    //  - a Custom-mode game playing the pack's levels: the player is asked
    //    (ui.packReloadPending), as a reload means starting at the title;
    //  - otherwise nothing reads the pack yet (the shell, the attract demos,
    //    another mode's games), so it is reinstalled where it is.
    auto PackLevelsPlaying = [&]() {
        return cart && saveData.Mode() == Games::SMAS::SaveMode::Custom && bus.Read8(0x7FFF00) != 0 &&
               bus.Read8(0x701FF2) == 0; // RAM_SMAS_Global_CurrentGameX2, SRAM_SMAS_Global_RunningDemoFlag
    };
    ui.reloadPack = [&]() {
        cart.reset(); // first: a test level's SRAM goes back before any save set is written
        InstallPack();
        if (!playRequest) SyncCustomSaves(false); // (its id may have changed)
        RestartCartridge(std::nullopt);
    };
    // A pack level's index in the new pack, found by the name it had in the
    // old one (the editor may have added or moved levels); -1: gone.
    auto PackLevelNamed = [&](const std::string& name) {
        if (!installedPack) return -1;
        for (size_t i = 0; i < installedPack->levels.size(); ++i) {
            if (installedPack->levels[i].name == name) return static_cast<int>(i);
        }
        return -1;
    };
    auto ReloadPack = [&]() {
        if (cart && cart->Testing()) {
            auto tested = cart->TestedLevel();
            std::string testedName;
            if (tested && tested->second.packLevel >= 0 && installedPack &&
                static_cast<size_t>(tested->second.packLevel) < installedPack->levels.size()) {
                testedName = installedPack->levels[static_cast<size_t>(tested->second.packLevel)].name;
            }
            ui.reloadPack();
            if (tested && !testedName.empty()) {
                const int index = PackLevelNamed(testedName);
                if (index < 0) {
                    SDL_Log("The pack changed on disk, and no longer has the level \"%s\"", testedName.c_str());
                    return;
                }
                tested->second.packLevel = static_cast<int16_t>(index);
            }
            if (ui.pack && tested) {
                cart->StartTestLevel(tested->first, tested->second);
                UI::ApplyGameOptions(ui); // the new pack's options on the test's module before the level loads
            }
            SDL_Log("The pack changed on disk: the test level started again with it");
            return;
        }
        if (PackLevelsPlaying()) {
            ui.packReloadPending = true;
            return;
        }
        InstallPack();
        if (!playRequest) SyncCustomSaves(false);
        SDL_Log("The pack changed on disk: reinstalled");
    };
    auto WatchPack = [&]() {
        if (ui.packReloadPending && !PackLevelsPlaying()) {
            ReloadPack(); // the player left the pack's levels: in place now
            return;
        }
        if (installedDir.empty()) return;
        const PackFileTimes now = ReadPackFileTimes(installedDir);
        if (now == installedTimes || now == failedTimes) return;
        std::string error;
        const std::optional<Packs::Pack> changed = Packs::Load(installedDir, error);
        if (!changed) {
            // Half written, perhaps: tried again once the files move on.
            failedTimes = now;
            ui.packNotice = "The pack changed on disk, and can't be used as it is now: " + error;
            return;
        }
        installedTimes = now;
        if (installedPack && *changed == *installedPack) return; // saved again, nothing new
        ui.packNotice.clear();
        ReloadPack();
    };

    // --play: straight into the level, as soon as the cartridge is built.
    // The pack's options have to be on the test's module before the level
    // loads, so they are applied here once (after the start, so they are a
    // test's) as well as every frame.
    auto StartPlayRequest = [&]() {
        if (!playRequest || !cart) return;
        Games::ForeignRequest request = *playRequest;
        if (playByName) {
            const std::optional<Games::ForeignRequest> named =
                installedPack ? Packs::RequestForLevel(bus, *installedPack, PackLevelNamed(playArg + 6)) : std::nullopt;
            if (!named) {
                SDL_Log("--play %s: the pack in use has no level of that name", playArg);
                return;
            }
            request = *named;
        }
        cart->StartTestLevel(request.gameX2, request.start);
        UI::ApplyGameOptions(ui); // the test's options (the pack's, no randomized file's) before the level loads
        SDL_Log("Testing %s", playArg);
    };

    bool quitPromptOpen = false;
    ui.requestQuit = [&] { quitPromptOpen = true; };

    RomFileDialogResult romDialog;
    ui.browseForRom = [&] {
        static const SDL_DialogFileFilter kFilters[] = {{"SNES ROM", "sfc;smc"}, {"All files", "*"}};
        SDL_ShowOpenFileDialog(OnRomFileChosen, &romDialog, window, kFilters, 2, nullptr, false);
    };
    ui.importRom = [&] {
        Assets::ImportReport report = Assets::ImportRomFile(ui.romPath, assets.Root());
        ui.assets.importLog.clear();
        for (const std::string& message : report.messages) {
            ui.assets.importLog += message + "\n";
        }
        if (report.ok) {
            assetsReady = LoadAssetsIntoGame();
            if (assetsReady) {
                saveData.SetBlankFileStripe(Games::SMAS::Boot::BlankFileStripe(premadeSaveFileData));
                InstallPack();
                if (!playRequest) SyncCustomSaves(false);
                RestartCartridge(std::nullopt);
                StartPlayRequest();
            }
        }
    };

    if (assetsReady) {
        InstallPack();
        if (!playRequest) SyncCustomSaves(false); // (a test session writes no saves)
        RestartCartridge(std::nullopt);
        StartPlayRequest();
    }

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

    std::array<uint32_t, Soup::PPU::kScreenWidth * Soup::PPU::kScreenHeight> framebuffer{};
    ui.framebuffer = framebuffer.data();
    GLuint ppuTexture;
    glGenTextures(1, &ppuTexture);
    glBindTexture(GL_TEXTURE_2D, ppuTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // Small textures for the UI (the received-item notices' sprites).
    ui.makeTexture = [](const uint32_t* rgba, int w, int h) -> uint64_t {
        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        return texture;
    };

    // Settings > Video and > Audio, applied when they change (and once at
    // startup: the "applied" values start out impossible).
    int appliedVSync = -1;
    int appliedFullscreen = -1;
    int appliedLinearFilter = -1;
    int swapInterval = 0; // 0 = vsync not in effect, so the loop must sleep itself
    auto ApplyDisplaySettings = [&]() {
        const int vsync = UI::CVarGetBool("gVideo.VSync", true) ? 1 : 0;
        if (vsync != appliedVSync) {
            SDL_GL_SetSwapInterval(vsync);
            swapInterval = 0;
            SDL_GL_GetSwapInterval(&swapInterval);
            appliedVSync = vsync;
        }
        const int fullscreen = UI::CVarGetBool("gVideo.Fullscreen", false) ? 1 : 0;
        if (fullscreen != appliedFullscreen) {
            SDL_SetWindowFullscreen(window, fullscreen != 0);
            appliedFullscreen = fullscreen;
        }
        const int linear = UI::CVarGetBool("gVideo.LinearFilter", false) ? 1 : 0;
        if (linear != appliedLinearFilter) {
            glBindTexture(GL_TEXTURE_2D, ppuTexture);
            const GLint filter = linear ? GL_LINEAR : GL_NEAREST;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
            appliedLinearFilter = linear;
        }
        if (audioStream) {
            const float volume = UI::CVarGetBool("gAudio.Mute", false)
                ? 0.0f : std::clamp(UI::CVarGetInt("gAudio.Volume", 100), 0, 100) / 100.0f;
            SDL_SetAudioStreamGain(audioStream, volume);
        }
    };
    ApplyDisplaySettings();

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
    // Measured game-frame rate for the Performance window, over 1-second windows.
    uint32_t gameFramesThisWindow = 0;
    Uint64 gameRateWindowStartTick = lastHostTick;
    double measuredGameHz = 0.0;
    Uint64 saveCheckTick = lastHostTick;

    // One game frame: input, the cartridge (bracketed by the Dev Tools'
    // hooks -- NoClip, cheats, RAM freezes; all inert unless switched on),
    // then that frame's audio.
    // While the menu is open the game keeps running (unless gUI.MenuFreezesGame
    // says otherwise) but its pads read as released, since the keyboard and
    // gamepad are driving the menu. If a level is being played, the game is
    // handed one press of its own Start so its own pause menu comes up; the
    // press repeats (after a release) until the player stops being in normal
    // play, which covers a game that ignores Start for a moment (SMB1's
    // unpause debounce, a fade). Closing the menu leaves the game paused:
    // the player's Start carries on, as on the console.
    int menuPauseCooldown = 0;
    auto RunOneGameFrame = [&]() {
        if (menu.IsOpen()) {
            uint16_t pad1 = 0;
            if (menuPauseCooldown > 0) {
                --menuPauseCooldown;
            } else if (UI::PlayerActiveNow(ui)) {
                pad1 = Soup::Input::kStart;
                menuPauseCooldown = 16;
            }
            input.DebugSetState(0, pad1);
            input.DebugSetState(1, 0);
        } else if (io.WantTextInput) {
            // A dev window's text box has the keyboard: typing must not
            // steer the game, so the pads read as released until it lets go.
            input.DebugSetState(0, 0);
            input.DebugSetState(1, 0);
        } else {
            menuPauseCooldown = 0;
            input.Poll();
        }
        if (cart && !ui.syntheticPatternActive) {
            UI::BeforeGameFrame(ui);
            cart->RunFrame();
            for (const auto& test : cart->TakeTestResults()) { // --play: each end of the test level
                static const char* const kResults[] = {"none", "cleared", "cleared (boss)", "died", "quit"};
                SDL_Log("Test level %s: %s after %.1f s", playArg ? playArg : "?",
                        kResults[static_cast<int>(test.result)], static_cast<double>(test.frames) / kSnesFrameHz);
            }
            UI::AfterGameFrame(ui);
            UI::ServiceShellRequests(ui);
        }
        PumpGameFrameAudio();
        ++ui.stats.totalGameFrames;
        ++gameFramesThisWindow;
    };

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            // The window's close button and any other quit request ask
            // first; the prompt stops the game clock while it is up.
            if (event.type == SDL_EVENT_QUIT) {
                quitPromptOpen = true;
            }
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                event.window.windowID == SDL_GetWindowID(window)) {
                quitPromptOpen = true;
            }
            // A content pack's folder dropped on the window (the Packs tab
            // says what happened).
            if (event.type == SDL_EVENT_DROP_FILE && event.drop.data != nullptr && assetsReady) {
                DropPack(event.drop.data);
            }
            // The port's own keys are read straight off the SDL events,
            // since ImGui's keyboard nav is off while the game runs.
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const SDL_Keycode key = event.key.key;
                if (quitPromptOpen) {
                    // Y or Enter quits, N or Escape goes back.
                    if (key == SDLK_Y || key == SDLK_RETURN || key == SDLK_KP_ENTER) {
                        running = false;
                    } else if (key == SDLK_N || key == SDLK_ESCAPE) {
                        quitPromptOpen = false;
                    }
                } else if (UI::InputCaptureActive()) {
                    // Settings > Controls is listening for a binding: every
                    // key is its (Escape cancels it there).
                } else if (key == SDLK_ESCAPE) {
                    // Escape opens and closes the menu -- unless a text box
                    // is being edited, where it cancels the edit instead.
                    if (!(menu.IsOpen() && io.WantTextInput)) {
                        menu.Toggle();
                    }
                } else if (key == SDLK_F1) {
                    menu.SetDevWindowsHidden(!menu.DevWindowsHidden());
                } else if (key == SDLK_F11) {
                    UI::CVarSetBool("gVideo.Fullscreen", !UI::CVarGetBool("gVideo.Fullscreen", false));
                } else if (key == SDLK_F12 && cart) {
                    UI::CaptureFrame(ui, UI::CVarGetBool("gDevTools.LegacySmb1Capture", true));
                }
            }
        }
        {
            std::lock_guard<std::mutex> lock(romDialog.mutex);
            if (romDialog.ready) {
                std::snprintf(ui.romPath, sizeof(ui.romPath), "%s", romDialog.path.c_str());
                romDialog.ready = false;
            }
        }
        ApplyDisplaySettings();

        // The menu gets keyboard (and gamepad) navigation while it is up --
        // except while Controls listens for a binding, when a press must
        // bind rather than move the focus or click a button.
        if (menu.IsOpen() && !UI::InputCaptureActive()) {
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
        } else {
            io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
        }

        Uint64 nowTick = SDL_GetPerformanceCounter();
        double hostDeltaSec = static_cast<double>(nowTick - lastHostTick) / static_cast<double>(perfFrequency);
        lastHostTick = nowTick;
        // The game stands still behind the quit prompt, behind the menu when
        // gUI.MenuFreezesGame is on, and while the Dev Tools hold it paused
        // (stepping a frame at a time).
        const bool menuFreezes = menu.IsOpen() && UI::CVarGetBool("gUI.MenuFreezesGame", false);
        const bool clockRuns = !quitPromptOpen && !menuFreezes && !ui.emulation.paused;
        int gameFramesThisHostFrame = 0;
        if (clockRuns) {
            gameClockAccumulatorSec += std::min(hostDeltaSec, 0.25);
            while (gameClockAccumulatorSec >= gameFramePeriodSec && gameFramesThisHostFrame < kMaxGameFramesPerHostFrame) {
                RunOneGameFrame();
                gameClockAccumulatorSec -= gameFramePeriodSec;
                ++gameFramesThisHostFrame;
            }
            if (gameFramesThisHostFrame == kMaxGameFramesPerHostFrame) {
                gameClockAccumulatorSec = 0.0; // hopelessly behind: drop the backlog instead of fast-forwarding
            }
        } else {
            gameClockAccumulatorSec = 0.0;
            if (ui.emulation.paused && ui.emulation.stepFrames > 0 && !quitPromptOpen) {
                RunOneGameFrame();
                --ui.emulation.stepFrames;
                gameFramesThisHostFrame = 1;
            }
        }
        if (nowTick - gameRateWindowStartTick >= perfFrequency) {
            measuredGameHz = gameFramesThisWindow * static_cast<double>(perfFrequency)
                / static_cast<double>(nowTick - gameRateWindowStartTick);
            gameFramesThisWindow = 0;
            gameRateWindowStartTick = nowTick;
        }

        ui.stats.hostFps = io.Framerate;
        ui.stats.vsync = swapInterval != 0;
        ui.stats.measuredGameHz = measuredGameHz;
        ui.stats.targetGameHz = kSnesFrameHz;
        ui.stats.gameFramesThisHostFrame = gameFramesThisHostFrame;
        ui.stats.audioDeviceOpen = audioStream != nullptr;
        ui.stats.audioQueuedFrames = audioQueuedFramesEma;
        ui.stats.audioTargetQueuedFrames = kAudioTargetQueuedFrames;
        ui.stats.audioPlaybackRatio = audioPlaybackRatio;
        ui.stats.haveSpcEngine = haveSpcEngine;
        ui.stats.haveAudioSampleData = haveAudioSampleData;
        ui.assets.ready = assetsReady;
        ui.assets.missing = assetsMissingCount;
        ui.assets.total = Assets::Manifest().size();
        ui.assets.error = assetsError;

        // The synthetic pattern's registers are poked every frame while it
        // is on screen, and never otherwise (BUG, found 2026-09-17: this
        // once ran unconditionally, overwriting InitializeCurrentGamemode's
        // real BGMODE=3 with BGMODE=1 every frame -- the actual cause of a
        // "garbled title screen", not a decode bug).
        if (ui.syntheticPatternActive) {
            Platform::ApplySyntheticToggles(bus, ui.synthetic);
        }

        // The PPU is a per-pixel software compositor, so only re-render
        // when the emulated state could have changed: after a game frame,
        // or in synthetic mode where the toggles poke registers directly.
        if (gameFramesThisHostFrame > 0 || ui.syntheticPatternActive) {
            static const bool bg2Watch = std::getenv("SOUP_BG2_WATCH") != nullptr;
            if (bg2Watch && gameFramesThisHostFrame > 0) {
                RunBg2Watch(cart ? &*cart : nullptr, ppu);
            }
            ppu.RenderFrame(framebuffer.data(), bus, hdma, irq);
            UI::DrawFrameOverlay(ui, framebuffer.data()); // game select's save-mode text
            glBindTexture(GL_TEXTURE_2D, ppuTexture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, Soup::PPU::kScreenWidth, Soup::PPU::kScreenHeight,
                0, GL_RGBA, GL_UNSIGNED_BYTE, framebuffer.data());
        }

        menu.UpdateStyle();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        // The video output is the window's own backdrop, drawn into the
        // main viewport's background draw list -- ImGui renders that
        // before every window, so the menu and dev windows overlay the
        // game rather than the game living inside a panel of its own.
        {
            const ImGuiViewport* vp = ImGui::GetMainViewport();
            ImVec2 topLeft, bottomRight;
            PictureRect(vp->Pos, vp->Size, topLeft, bottomRight);
            ImGui::GetBackgroundDrawList()->AddImage(static_cast<ImTextureID>(ppuTexture), topLeft, bottomRight);
            ui.pictureMinX = topLeft.x;
            ui.pictureMinY = topLeft.y;
            ui.pictureMaxX = bottomRight.x;
            ui.pictureMaxY = bottomRight.y;
        }
        if (UI::CVarGetBool("gUI.ShowFps", false)) {
            char text[64];
            std::snprintf(text, sizeof(text), "%.0f FPS  game %.2f Hz", io.Framerate, measuredGameHz);
            const ImVec2 pos = ImGui::GetMainViewport()->Pos;
            ImDrawList* dl = ImGui::GetForegroundDrawList();
            dl->AddRectFilled(ImVec2(pos.x + 4, pos.y + 4),
                              ImVec2(pos.x + 12 + ImGui::CalcTextSize(text).x, pos.y + 8 + ImGui::GetFontSize()),
                              IM_COL32(0, 0, 0, 160), 3.0f);
            dl->AddText(ImVec2(pos.x + 8, pos.y + 6), IM_COL32(255, 255, 255, 230), text);
        }

        // First boot (or a missing asset): the import window, pinned in the
        // middle, until the game can start. The menu can still open over it.
        if (!assetsReady && !menu.IsOpen()) {
            const ImGuiViewport* vp = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(ImVec2(std::min(720.0f, vp->Size.x - 32.0f), 0.0f), ImGuiCond_Always);
            ImGui::Begin("Import ROM", nullptr,
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
            ImGui::TextWrapped(
                "This port ships none of Nintendo's data. Point it at your own Super Mario "
                "All-Stars (USA) ROM once and it extracts everything it needs into Assets/ -- "
                "the ROM itself is neither copied nor modified. It runs again automatically if "
                "any asset file goes missing.");
            ImGui::Text("%zu of %zu asset files missing.", assetsMissingCount, Assets::Manifest().size());
            UI::DrawRomImportForm(ui);
            ImGui::End();
        }

        menu.Draw(ui);
        menu.DrawDevWindows(ui);
        UI::DrawRandomizerPrompt(ui);
        UI::ServiceArchipelago(ui); // the Archipelago connection's work, menu open or not
        UI::DrawItemToasts(ui);     // its received items, over the game picture (F1 keeps them)
        UI::DrawPackReloadNotice(ui); // the pack changed on disk mid-game (live reload)

        // The quit prompt, above everything; F1 does not hide it.
        if (quitPromptOpen && !ImGui::IsPopupOpen("Quit?")) {
            ImGui::OpenPopup("Quit?");
        }
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal("Quit?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
            ImGui::TextUnformatted("Quit Steamy Meaty Automated Soup?");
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
        // Persist SRAM and the settings at most once a second, and only
        // when they actually changed -- 8KB of std::equal per second is
        // free, and SMAS writes SRAM rarely (a save, a file erase, a
        // game-select commit), so in practice this is a handful of writes
        // a session. `nowTick` is the one this loop already sampled above.
        if (nowTick - saveCheckTick >= perfFrequency) {
            saveCheckTick = nowTick;
            if (!(cart && cart->Testing())) flushSaveIfDirty(); // (testing: Save/ is left as it was)
            UI::CVarSaveIfDirty();
            if (assetsReady) WatchPack();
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
        // little margin for timer granularity) instead of spinning. With
        // the clock stopped (menu, prompt, pause) there is no next game
        // frame, so just sleep a display frame's worth.
        if (swapInterval == 0 && gameFramesThisHostFrame == 0) {
            double remainingSec = clockRuns ? gameFramePeriodSec - gameClockAccumulatorSec : gameFramePeriodSec;
            if (remainingSec > 0.002) {
                SDL_DelayNS(static_cast<Uint64>((remainingSec - 0.001) * 1e9));
            }
        }
    }

    // A clean exit gets the last word, so the second since the previous
    // check is not lost.
    if (!(cart && cart->Testing()) && flushSaveIfDirty()) {
        SDL_Log("SRAM written to Save/ on exit.");
    }
    UI::CVarSaveIfDirty();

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
