// EnhancementsCheck: a headless check of the Enhancements menu's Quality of
// Life options, each case run with the option off (the cartridge's
// behaviour) and on, on a fresh machine with staged SRAM or RAM:
//
//  - Enhanced Save (Games/SMAS/EnhancedSave.h): game select offers SMB1's and
//    SMB2U's files a level, up to the furthest saved; SMB1's pause-menu save
//    records it; an SMB3 file keeps its cleared levels (not its toad houses)
//    and its power-up, and a cleared level can be entered again;
//  - Forgiving Damage: fire Mario walking into 1-1's first Goomba ends up
//    super, in SMB1 and The Lost Levels;
//  - Keep Extra Hearts: SMB2U's health upgrades outlive a cleared level and
//    go with a death, and at four hearts a subspace mushroom is a green 1-up.
//
// Run from the repo root after importing the ROM (it reads Assets/, never
// Save/). Exits 1 on any failure.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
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
#include "Games/SMAS/EnhancedSave.h"
#include "Games/SMAS/SaveData.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB3/EnhancedSaveMap.h"
#include "Games/SMB3/Generated/Defs.h"

namespace {

namespace Ex = Games::SMAS::EnhancedSave;
using Soup::Input;

int g_failures = 0;
// --shots <dir>: write each game-select window, once opened and moved, as a
// PPM there (for looking at the "WORLD n-m" digits).
std::string g_shotDir;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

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

// A save chunk's checksum: the two bytes after the data that make it sum to 0.
void Rechecksum(Soup::Bus& bus, uint32_t chunk, uint32_t dataSize) {
    uint16_t sum = 0;
    for (uint32_t i = 0; i < dataSize; ++i) sum = static_cast<uint16_t>(sum + bus.Read8(chunk + i));
    bus.Write16(chunk + dataSize, static_cast<uint16_t>(0x0000 - sum));
}

constexpr uint32_t kFile0 = 0x700010;           // SRAM_SMAS_Global_SaveFileBaseOffset, file 0
constexpr uint32_t kSmb1Chunk = kFile0 + 0x00;  // Boot::kSaveChunkOffsets
constexpr uint32_t kSmb2Chunk = kFile0 + 0x11;
constexpr uint32_t kSmb3Chunk = kFile0 + 0x1A;

// The whole machine, with the app's per-frame option hand-off.
struct Rig {
    Soup::Bus bus;
    Soup::PPU ppu;
    Soup::APU apu;
    Input input;
    Soup::IRQ irq;
    Soup::HDMA hdma;
    Soup::DMA dma{hdma};
    Assets::AssetStore assets{"Assets"};
    std::unique_ptr<Games::SMAS::Cartridge> cart;
    bool enhanced = false;   // every Enhanced Save option
    bool forgiving = false;  // Forgiving Damage, SMB1 and SMBLL
    bool keepHearts = false; // Keep Extra Hearts
    int levelFrames = 0;     // SMB2U/SMB3 level frames seen (Game::SetDebugFrameHook)

    bool Boot() {
        ppu.AttachToBus(bus);
        apu.AttachToBus(bus);
        irq.AttachToBus(bus);
        input.AttachToBus(bus);
        hdma.AttachToBus(bus);
        dma.AttachToBus(bus);
        bus.AllocateSRAM(0x2000);
        std::string error;
        if (!assets.LoadAll(error)) {
            std::fprintf(stderr, "assets: %s (import the ROM first)\n", error.c_str());
            return false;
        }
        assets.MapOntoBus(bus);
        auto provider = std::make_unique<Soup::Audio::SpcSongProvider>();
        const std::vector<uint8_t>* engine = assets.Find("SMAS_SPCEngine");
        if (!engine || !provider->LoadEngine(engine->data(), engine->size(), 0x0500)) return false;
        apu.SetSongProvider(std::move(provider));
        Games::SMAS::Cartridge::ShellAssets sa;
        sa.audio.randomChatterSamples = *assets.Find("SMAS_RandomChatterSamples");
        sa.audio.mainSamples = *assets.Find("SMAS_MainSamples");
        sa.audio.smb1MusicBank = *assets.Find("SMB1_MusicBank");
        sa.audio.smb2uMusicBank = *assets.Find("SMB2U_MusicBank");
        sa.audio.smb3LevelMusicBank = *assets.Find("SMB3_MusicBank_Level");
        sa.audio.smb3OverworldMusicBank = *assets.Find("SMB3_MusicBank_Overworld");
        sa.hasAudio = true;
        sa.hasTitleScreen = LoadTitle(assets, sa.titleScreen);
        sa.hasPremadeSaveFileData =
            assets.CopyExact("SMAS_PremadeSaveFileData", sa.premadeSaveFileData.data(), sa.premadeSaveFileData.size());
        if (!sa.hasTitleScreen || !sa.hasPremadeSaveFileData) return false;
        cart = std::make_unique<Games::SMAS::Cartridge>(bus, ppu, apu, input, irq, sa);
        cart->PowerOn(); // VerifySaveDataIsValid fills every chunk from the premade file
        return true;
    }

    // What UI::ApplyGameOptions does before every frame.
    void ApplyOptions() {
        Games::SMAS::Boot::Options shell;
        shell.enhancedSaveSmb1 = enhanced;
        shell.enhancedSaveSmb2 = enhanced;
        cart->Shell().SetOptions(shell);
        Games::SMB1::Game::Options smb1;
        smb1.enhancedSave = enhanced;
        smb1.forgivingDamage = forgiving;
        cart->Smb1().SetOptions(smb1);
        Games::SMBLL::Game::Options smbll;
        smbll.forgivingDamage = forgiving;
        cart->Smbll().SetOptions(smbll);
        Games::SMB2U::Game::Options smb2;
        smb2.keepExtraHearts = keepHearts;
        cart->Smb2u().SetOptions(smb2);
        cart->Smb2u().SetDebugFrameHook([this](bool after) {
            if (after) ++levelFrames;
        });
        Games::SMB3::Game::Options smb3;
        smb3.enhancedSave = enhanced;
        cart->Smb3().SetOptions(smb3);
    }

    void Frame(uint16_t pad) {
        input.DebugSetState(0, pad);
        input.DebugSetState(1, 0);
        ApplyOptions();
        cart->RunFrame();
    }
    void Shot(const std::string& name) {
        if (g_shotDir.empty()) return;
        std::vector<uint32_t> fb(256 * 224);
        ppu.RenderFrame(fb.data(), bus, hdma, irq);
        std::filesystem::create_directories(g_shotDir);
        std::FILE* out = std::fopen((std::filesystem::path(g_shotDir) / (name + ".ppm")).string().c_str(), "wb");
        if (!out) return;
        std::fprintf(out, "P6\n256 224\n255\n");
        for (uint32_t px : fb) {
            const unsigned char rgb[3] = {static_cast<unsigned char>(px & 0xFF), static_cast<unsigned char>((px >> 8) & 0xFF),
                                          static_cast<unsigned char>((px >> 16) & 0xFF)};
            std::fwrite(rgb, 1, 3, out);
        }
        std::fclose(out);
    }
    // `pad` held for `hold` frames, then released for the rest of `frames`.
    void Tap(uint16_t pad, int frames, int hold = 3) {
        for (int f = 0; f < frames; ++f) Frame(f < hold ? pad : 0);
    }
    // Start pressed every 40 frames while `waiting()` holds (a title screen
    // taking its time), up to `limit` frames. False if it never stopped.
    template <typename Pred>
    bool PressStartWhile(Pred waiting, int limit) {
        for (int f = 0; f < limit; ++f) {
            if (!waiting()) return true;
            Frame((f % 40) < 3 ? Input::kStart : 0);
        }
        return !waiting();
    }
};

std::unique_ptr<Rig> NewRig(bool enhanced) {
    auto rig = std::make_unique<Rig>();
    if (!rig->Boot()) return nullptr;
    rig->enhanced = enhanced;
    rig->bus.Write8(0x70000E, 0x00); // SRAM_SMAS_Global_CurrentSaveFile: file 1
    return rig;
}

// --- game select --------------------------------------------------------------

// Opens `subgame`'s window on file 1 from a fresh game select, presses
// Left `lefts` times, confirms, and returns the world/level the shell put in
// the $7FFB00 save buffer once the game is launched ($FFFF if it never was).
uint16_t PickFromGameSelect(Rig& r, uint8_t subgame, int lefts, const std::string& shot = "") {
    r.bus.Write8(0x70000F, subgame); // SRAM_SMAS_Global_LastPlayedGame: the cursor starts on it
    r.ApplyOptions();
    r.cart->Shell().DebugForceGamemodeInit(1);
    for (int f = 0; f < 90; ++f) r.Frame(0);   // the screen fades in
    r.Tap(Input::kStart, 60);                  // open the file window
    for (int i = 0; i < lefts; ++i) r.Tap(Input::kLeft, 12);
    if (!shot.empty()) r.Shot(shot);
    r.Tap(Input::kStart, 5);                   // confirm the file
    for (int f = 0; f < 400; ++f) {
        r.Frame(0);
        if (r.bus.Read8(0x7FFF00) != 0) {
            return static_cast<uint16_t>((r.bus.Read8(0x7FFB00) << 8) | r.bus.Read8(0x7FFB01));
        }
    }
    return 0xFFFF;
}

void CheckGameSelect() {
    std::printf("\n-- game select: SMB1 (world 4 saved, Enhanced Save block 4-3) and SMB2U (3-2 saved) --\n");
    for (int pass = 0; pass < 2; ++pass) {
        const bool enhanced = pass == 1;
        const char* mode = enhanced ? "on" : "off";
        for (int lefts = 0; lefts < 2; ++lefts) {
            // SMB1: the vanilla chunk says world 4 (and, one-player, level 0);
            // the Enhanced Save block says 4-3 was reached.
            auto r = NewRig(enhanced);
            if (!r) { Check(false, "boot"); return; }
            const uint8_t smb1[7] = {0x03, 0x00, 0x00, 0x02, 0x04, 0x00, 0x00};
            for (uint32_t i = 0; i < 7; ++i) r->bus.Write8(kSmb1Chunk + i, smb1[i]);
            Rechecksum(r->bus, kSmb1Chunk, 7);
            r->bus.Write8(Ex::Block(0) + Ex::kSmb1Valid, 0x01);
            r->bus.Write8(Ex::Block(0) + Ex::kSmb1World, 0x03);
            r->bus.Write8(Ex::Block(0) + Ex::kSmb1Level, 0x02);
            const uint16_t got = PickFromGameSelect(*r, 0, lefts, std::string("smb1_") + mode + "_left" + std::to_string(lefts));
            // Off: world only (Left from world 4 goes to world 3, level 0).
            // On: 4-3, and Left steps to 4-2.
            const uint16_t want = enhanced ? (lefts == 0 ? 0x0302 : 0x0301) : (lefts == 0 ? 0x0300 : 0x0200);
            char what[160];
            std::snprintf(what, sizeof what, "SMB1, option %s, %d x Left: starts at %X-%X (want %X-%X)", mode, lefts,
                          (got >> 8) + 1, (got & 0xFF) + 1, (want >> 8) + 1, (want & 0xFF) + 1);
            Check(got == want, what);
        }
        for (int lefts = 0; lefts < 2; ++lefts) {
            auto r = NewRig(enhanced);
            if (!r) { Check(false, "boot"); return; }
            // SMB2U: world 3, level 2 (0-based 2, 1), 3 lives, no contributions.
            const uint8_t smb2[7] = {0x02, 0x01, 0x03, 0x00, 0x00, 0x00, 0x00};
            for (uint32_t i = 0; i < 7; ++i) r->bus.Write8(kSmb2Chunk + i, smb2[i]);
            Rechecksum(r->bus, kSmb2Chunk, 7);
            const uint16_t got = PickFromGameSelect(*r, 2, lefts, std::string("smb2_") + mode + "_left" + std::to_string(lefts));
            const uint16_t want = enhanced ? (lefts == 0 ? 0x0201 : 0x0200) : (lefts == 0 ? 0x0200 : 0x0100);
            char what[160];
            std::snprintf(what, sizeof what, "SMB2U, option %s, %d x Left: starts at %X-%X (want %X-%X)", mode, lefts,
                          (got >> 8) + 1, (got & 0xFF) + 1, (want >> 8) + 1, (want & 0xFF) + 1);
            Check(got == want, what);
        }
    }
}

// --- SMB1: a save records the furthest level -----------------------------------

void CheckSmb1Recording() {
    std::printf("\n-- SMB1: SAVE from the pause menu in 4-2 --\n");
    for (int pass = 0; pass < 2; ++pass) {
        const bool enhanced = pass == 1;
        auto r = NewRig(enhanced);
        if (!r) { Check(false, "boot"); return; }
        r->cart->DebugLaunchFromGameSelect(0x02, 0x03, 0x01); // 4-2
        // SMB1's title: Start until the game mode leaves it (0).
        r->PressStartWhile([&] { return r->bus.Read8(0x7E0770) == 0x00; }, 1200);
        int inLevel = -1;
        for (int f = 0; f < 900 && inLevel < 0; ++f) {
            r->Frame(0);
            if (r->bus.Read8(0x7E0770) == 0x01 && r->bus.Read8(0x7E0772) == 0x03 && r->bus.Read8(0x7E000F) == 0x08) {
                inLevel = f;
            }
        }
        r->Tap(0, 30);
        r->Tap(Input::kStart, 90); // pause: the iris opens
        r->Tap(Input::kDown, 20);  // SAVE
        r->Tap(Input::kStart, 90);
        const uint32_t b = Ex::Block(0);
        const bool recorded = r->bus.Read8(b + Ex::kSmb1Valid) == 0x01 && r->bus.Read8(b + Ex::kSmb1World) == 0x03 &&
                              r->bus.Read8(b + Ex::kSmb1Level) == 0x01;
        bool blockZero = true;
        for (uint32_t i = 0; i < Ex::kBlockSize; ++i) blockZero = blockZero && r->bus.Read8(b + i) == 0;
        Check(inLevel >= 0 && r->bus.Read8(kSmb1Chunk) == 0x03, std::string("option ") + (enhanced ? "on" : "off") +
              ": launched into 4-2 and the vanilla save says world 4");
        if (enhanced) {
            Check(recorded, "option on: the Enhanced Save block records 4-2");
        } else {
            Check(blockZero, "option off: the Enhanced Save block is untouched (all zero)");
        }
    }
}

// --- SMB3: the reload and re-entering a cleared level ---------------------------

struct Cell {
    uint8_t screen = 0, row = 0, column = 0;
    uint32_t Byte() const { return static_cast<uint32_t>((screen << 4) | column); }
    uint8_t Bit() const { return static_cast<uint8_t>(0x80 >> row); }
};

void CheckSmb3() {
    std::printf("\n-- SMB3: a world-1 file with 1-1 and a toad house cleared, a fire flower in Enhanced Save --\n");
    // 1-1's panel is where Smb3Probe --check walks Mario: screen 0, X $40,
    // Y $20 (row 0). A toad house: the first $50/$E0 in world 1's layout.
    const Cell level11{0, 0, 4};
    Cell toad;
    bool haveToad = false;
    {
        auto probe = NewRig(false);
        if (!probe) { Check(false, "boot"); return; }
        auto read8 = [&](uint32_t a) { return probe->bus.Read8(a); };
        namespace Map = Games::SMB3::EnhancedSaveMap;
        const uint8_t t11 = Map::OriginalTile(read8, 0, 0, 0, 4);
        char what[96];
        std::snprintf(what, sizeof what, "world 1's layout has a level panel at 1-1's cell (tile $%02X)", t11);
        Check(!Map::IsBonusPanel(t11) && !Map::IsClearedPanel(t11), what);
        for (uint8_t s = 0; s < 4 && !haveToad; ++s)
            for (uint8_t row = 0; row < 8 && !haveToad; ++row)
                for (uint8_t col = 0; col < 16 && !haveToad; ++col)
                    if (Map::IsBonusPanel(Map::OriginalTile(read8, 0, s, row, col))) {
                        toad = {s, row, col};
                        haveToad = true;
                    }
        Check(haveToad, "world 1's layout has a toad house or spade panel");
    }

    for (int pass = 0; pass < 3; ++pass) {
        // 0: option off. 1: option on. 2: on for the reload, off at the panel.
        const bool enhanced = pass != 0;
        auto r = NewRig(enhanced);
        if (!r) { Check(false, "boot"); return; }
        // The premade chunk with world 1 saved, 1-1 and the toad house cleared.
        r->bus.Write8(kSmb3Chunk + 0x00, 0x00);
        r->bus.Write8(kSmb3Chunk + 0x3C + level11.Byte(), level11.Bit());
        r->bus.Write8(kSmb3Chunk + 0x3C + toad.Byte(),
                      static_cast<uint8_t>(r->bus.Read8(kSmb3Chunk + 0x3C + toad.Byte()) | toad.Bit()));
        Rechecksum(r->bus, kSmb3Chunk, 0x104);
        r->bus.Write8(Ex::Block(0) + Ex::kSmb3Valid, 0x01);
        r->bus.Write8(Ex::Block(0) + Ex::kSmb3PowerUp + 0, 0x02); // Mario: fire

        r->cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
        // The title: Start skips the intro and takes the 1P game, until the
        // save buffer has been unpacked ($0103, CODE_20824E).
        r->PressStartWhile([&] { return r->bus.Read8(0x7E0103) == 0x00; }, 2400);
        int control = -1;
        for (int f = 0; f < 600 && control < 0; ++f) {
            r->Frame(0);
            if (r->bus.Read8(0x7E0000 + Games::SMB3::Ram::Overworld_CurrentProcess) == 0x0D) control = f;
        }
        const uint8_t levelBits = r->bus.Read8(0x7E1D00 + level11.Byte());
        const uint8_t toadBits = r->bus.Read8(0x7E1D00 + toad.Byte());
        const uint8_t powerUp = r->bus.Read8(0x7E0747);
        const char* mode = pass == 0 ? "off" : "on";
        Check(control >= 0, std::string("option ") + mode + ": world 1's map, Mario under control");
        Check(((levelBits & level11.Bit()) != 0) == enhanced,
              std::string("option ") + mode + (enhanced ? ": 1-1 stays cleared" : ": 1-1 comes back uncleared (DATA_218000)"));
        Check((toadBits & toad.Bit()) == 0, std::string("option ") + mode + ": the toad house comes back");
        Check(powerUp == (enhanced ? 0x02 : 0x00),
              std::string("option ") + mode + (enhanced ? ": the fire flower is restored" : ": the power-up comes back small"));
        if (pass == 0) continue;

        // Walk onto 1-1's (now M) panel and press A.
        const uint16_t walk[] = {Input::kRight, Input::kRight, Input::kUp, Input::kUp};
        for (uint16_t pad : walk) r->Tap(pad, 20, 4);
        const uint8_t tile = r->bus.Read8(0x7E0000 + Games::SMB3::Ram::Global_CurrentlyProcessedMap16TileLo);
        Check(r->bus.Read8(0x7E0000 + Games::SMB3::Ram::Overworld_Mario_XPosLo) == 0x40 &&
                  Games::SMB3::EnhancedSaveMap::IsClearedPanel(tile),
              "Mario walks onto 1-1's cleared (M) panel");
        if (pass == 2) r->enhanced = false;
        r->bus.Write8(0x7E00B9, 0x00);
        bool entered = false;
        for (int f = 0; f < 300 && !entered; ++f) {
            r->Frame(f < 4 ? Input::kA : 0);
            entered = r->bus.Read8(0x7E00B9) != 0;
        }
        Check(entered == (pass == 1), pass == 1 ? "option on: A on the cleared panel enters 1-1 again"
                                                : "option off at the panel: A on the cleared panel does nothing");
    }
}

// SMB3 from game select on file 1, starting on `world` (0-based), until the
// map is under control. False if it never was.
bool LaunchSmb3(Rig& r, uint8_t world) {
    r.ApplyOptions();
    r.cart->DebugLaunchFromGameSelect(0x08, world, 0x00);
    if (!r.PressStartWhile([&] { return r.bus.Read8(0x7E0103) == 0x00; }, 2400)) return false;
    for (int f = 0; f < 900; ++f) {
        r.Frame(0);
        if (r.bus.Read8(0x7E0000 + Games::SMB3::Ram::Overworld_CurrentProcess) == 0x0D) return true;
    }
    return false;
}

// Enhanced Save keeps every world's clears (Overworld.cpp), not only the
// current world's: a file that has reached world 3 plays world 1 again,
// clears 1-1 for real and saves; world 1 picked again shows it cleared, and
// still does after world 3 is played and saved. Then, in one session, 1-2
// is cleared without a save and the throne room moves the game on to world
// 2, whose save keeps world 1's 1-2 as well. With the option off, world 1
// comes back fresh every time, as on the cartridge.
void CheckSmb3EveryWorld() {
    std::printf("\n-- SMB3: Enhanced Save keeps every world's clears --\n");
    namespace Map = Games::SMB3::EnhancedSaveMap;
    namespace Ram = Games::SMB3::Ram;
    const Cell level11{0, 0, 4}, level12{0, 0, 8};
    {
        auto probe = NewRig(false);
        if (!probe) { Check(false, "boot"); return; }
        auto read8 = [&](uint32_t a) { return probe->bus.Read8(a); };
        size_t total = 0;
        bool has11 = false, has12 = false, hasToad = false;
        for (uint8_t w = 0; w < 8; ++w) {
            std::vector<Map::Cell> cells;
            Map::ClearableCells(read8, w, cells);
            total += cells.size();
            for (const Map::Cell& c : cells) {
                if (w == 0 && c.byte == level11.Byte() && c.bit == level11.Bit()) has11 = true;
                if (w == 0 && c.byte == level12.Byte() && c.bit == level12.Bit()) has12 = true;
                const int t = Map::ClearedPassTile(read8, w, c);
                hasToad = hasToad || (t >= 0 && Map::IsBonusPanel(static_cast<uint8_t>(t)));
            }
        }
        char what[180];
        std::snprintf(what, sizeof what,
                      "every world's clearable cells: %zu, within the %u bits a player has; 1-1 and 1-2 among them, no toad house",
                      total, Ex::kSmb3WorldClearsPlayerSize * 8);
        Check(total <= Ex::kSmb3WorldClearsPlayerSize * 8 && has11 && has12 && !hasToad, what);
    }
    for (const bool enhanced : {false, true}) {
        const std::string mode = enhanced ? "option on: " : "option off: ";
        auto r = NewRig(enhanced);
        if (!r) { Check(false, "boot"); return; }
        r->bus.Write8(kSmb3Chunk + 0x00, 0x02); // world 3 reached, nothing cleared
        Rechecksum(r->bus, kSmb3Chunk, 0x104);
        auto bit = [&](const Cell& c) { return (r->bus.Read8(0x7E1D00 + c.Byte()) & c.Bit()) != 0; };
        auto world = [&] { return r->bus.Read8(0x7E0000 + Ram::Global_CurrentWorld); };
        auto onMap = [&] { return r->bus.Read8(0x7E0000 + Ram::Overworld_CurrentProcess) == 0x0D; };

        // World 1 again: 1-1 entered from its panel and won (as a level's
        // end leaves it: $0713 clear, the loop's $14), then saved.
        bool ok = LaunchSmb3(*r, 0) && world() == 0 && r->bus.Read8(Ram::Global_FurthestReachedWorld) == 0x02;
        Check(ok, mode + "a world-3 file plays world 1");
        for (uint16_t pad : {Input::kRight, Input::kRight, Input::kUp, Input::kUp}) r->Tap(pad, 20, 4);
        bool inLevel = false;
        for (int f = 0; f < 600 && !inLevel; ++f) {
            r->Frame(f < 4 ? Input::kA : 0);
            inLevel = !onMap() && r->bus.Read8(0x7E0014) == 0x00 && f > 60;
        }
        for (int f = 0; f < 120; ++f) r->Frame(0);
        r->bus.Write8(0x7E0713, 0x00);
        r->bus.Write8(0x7E0014, 0x01);
        bool back = false;
        for (int f = 0; f < 1500 && !back; ++f) {
            r->Frame(0);
            back = onMap();
        }
        Check(inLevel && back && bit(level11), mode + "1-1 won: back on the map, its bit set");
        r->cart->Smb3().DebugCallRoutine(0x00922D); // SMB3_SaveGame_Main, as the pause menu's SAVE
        Check((r->bus.Read8(Ex::Block(0) + Ex::kSmb3WorldsValid) == 0x01) == enhanced,
              mode + (enhanced ? "the save writes every world's clears" : "the save writes no world clears"));

        ok = LaunchSmb3(*r, 0) && world() == 0;
        Check(ok && bit(level11) == enhanced, mode + (enhanced ? "world 1 picked again: 1-1 still cleared"
                                                               : "world 1 picked again: 1-1 back uncleared"));
        r->Shot(enhanced ? "smb3_world1_again_on" : "smb3_world1_again_off");
        ok = LaunchSmb3(*r, 2) && world() == 2;
        r->cart->Smb3().DebugCallRoutine(0x00922D);
        ok = ok && LaunchSmb3(*r, 0) && world() == 0;
        Check(ok && bit(level11) == enhanced, mode + "after world 3 is played and saved, world 1's 1-1 " +
                                                  (enhanced ? "is still cleared" : "is uncleared"));
        if (!enhanced) continue;

        // One session: 1-2 cleared (its bit, as CODE_29BC69 sets it) and not
        // saved; 1-1's panel entered with a boss's wand in hand ($073D), so
        // the level load goes to the throne room and on to world 2.
        r->bus.Write8(0x7E1D00 + level12.Byte(), static_cast<uint8_t>(r->bus.Read8(0x7E1D00 + level12.Byte()) | level12.Bit()));
        for (uint16_t pad : {Input::kRight, Input::kRight, Input::kUp, Input::kUp}) r->Tap(pad, 20, 4);
        r->bus.Write8(0x7E073D, 0x01);
        bool world2 = false;
        for (int f = 0; f < 6000 && !world2; ++f) {
            r->Frame(f < 4 || (f % 30) < 2 ? Input::kA : 0);
            world2 = world() == 1 && onMap();
        }
        Check(world2 && !bit(level11) && !bit(level12), "the throne room moves on to world 2, whose map has nothing cleared");
        r->Shot("smb3_world2_after_throne");
        r->cart->Smb3().DebugCallRoutine(0x00922D);
        ok = LaunchSmb3(*r, 0) && world() == 0;
        Check(ok && bit(level11) && bit(level12), "world 1 picked again: 1-1 and the unsaved 1-2 both cleared");
        r->Shot("smb3_world1_both");
    }
}

// --- the EX files ------------------------------------------------------------

void CheckSaveFiles() {
    std::printf("\n-- Save/: file1ex.sav beside file1.sav, only once there is something in it --\n");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "smas_enhanced_save_check";
    const std::filesystem::path normal = dir / "normal"; // Normal mode's folder
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    Games::SMAS::SaveData save(dir);
    Soup::Bus bus;
    bus.AllocateSRAM(0x2000);
    bus.Write8(0x700010, 0x03); // something in file 1's vanilla stripe
    save.SaveFrom(bus);
    Check(std::filesystem::exists(normal / "file1.sav") && !std::filesystem::exists(normal / "file1ex.sav"),
          "with the Enhanced Save block empty, no file1ex.sav is written");
    bus.Write8(Ex::Block(0) + Ex::kSmb1Valid, 0x01);
    bus.Write8(Ex::Block(0) + Ex::kSmb1World, 0x05);
    bus.Write8(Ex::Block(2) + Ex::kSmb3PowerUp, 0x04);
    save.SaveFrom(bus);
    Check(std::filesystem::exists(normal / "file1ex.sav") && std::filesystem::file_size(normal / "file1ex.sav") == Ex::kBlockSize &&
              std::filesystem::exists(normal / "file3ex.sav") && !std::filesystem::exists(normal / "file2ex.sav"),
          "file1ex.sav and file3ex.sav appear, 256 bytes each; file2ex.sav does not");
    Check(std::filesystem::file_size(normal / "file1.sav") == 0x120, "file1.sav keeps its vanilla size ($120)");
    Soup::Bus reloaded;
    save.LoadInto(reloaded);
    Check(reloaded.Read8(0x700010) == 0x03 && reloaded.Read8(Ex::Block(0) + Ex::kSmb1World) == 0x05 &&
              reloaded.Read8(Ex::Block(2) + Ex::kSmb3PowerUp) == 0x04,
          "LoadInto puts the vanilla stripe and both Enhanced Save blocks back");
    // An erase leaves the block zero: the existing file is rewritten, not left stale.
    bus.Write8(Ex::Block(0) + Ex::kSmb1Valid, 0x00);
    bus.Write8(Ex::Block(0) + Ex::kSmb1World, 0x00);
    save.SaveFrom(bus);
    std::ifstream in(normal / "file1ex.sav", std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Check(bytes.size() == Ex::kBlockSize && std::all_of(bytes.begin(), bytes.end(), [](char c) { return c == 0; }),
          "a block cleared later is written back as zeros, not left stale");
    in.close();
    std::filesystem::remove_all(dir, ec);
}

// --- Forgiving Damage ------------------------------------------------------------

void CheckForgivingDamage(uint8_t gameX2, const char* name) {
    std::printf("\n-- Forgiving Damage (%s): fire Mario walks into a Goomba in 1-1 --\n", name);
    for (int pass = 0; pass < 2; ++pass) {
        const bool on = pass == 1;
        auto r = NewRig(false);
        if (!r) { Check(false, "boot"); return; }
        r->forgiving = on;
        r->cart->DebugLaunchFromGameSelect(gameX2, 0x00, 0x00);
        r->PressStartWhile([&] { return r->bus.Read8(0x7E0770) == 0x00; }, 1200);
        bool inLevel = false;
        for (int f = 0; f < 900 && !inLevel; ++f) {
            r->Frame(0);
            inLevel = r->bus.Read8(0x7E0770) == 0x01 && r->bus.Read8(0x7E0772) == 0x03 && r->bus.Read8(0x7E000F) == 0x08;
        }
        if (gameX2 == 0x02) {
            r->cart->Smb1().DebugSetPowerUp(0x02);
        } else {
            r->cart->Smbll().DebugSetPowerUp(0x02);
            // The Lost Levels' 1-1 puts no enemy in a straight walk's way, so
            // stage a Goomba in slot 0, $50 pixels ahead, walking left, a
            // little above the ground so it drops onto it (the slot tables:
            // Games/SMBLL/Constants.h).
            const uint16_t marioX = static_cast<uint16_t>((r->bus.Read8(0x7E0078) << 8) | r->bus.Read8(0x7E0219));
            const uint16_t goombaX = static_cast<uint16_t>(marioX + 0x50);
            r->bus.Write8(0x7E0010, 0x01);                             // SpriteSlotExistsFlag
            r->bus.Write8(0x7E001C, 0x06);                             // SpriteID: Goomba
            r->bus.Write8(0x7E0029, 0x00);                             // status: normal
            r->bus.Write8(0x7E0079, static_cast<uint8_t>(goombaX >> 8)); // XPosHi
            r->bus.Write8(0x7E021A, static_cast<uint8_t>(goombaX));      // XPosLo
            r->bus.Write8(0x7E00BC, 0x01);                             // YPosHi
            r->bus.Write8(0x7E0238, 0xA0);                             // YPosLo
            r->bus.Write8(0x7E005E, 0xF8);                             // XSpeed: walking left
        }
        // Right until the first hit takes the flower (or 600 frames pass).
        bool hit = false;
        int after = 0;
        for (int f = 0; f < 600 && after < 90; ++f) {
            r->Frame(Input::kRight);
            hit = hit || r->bus.Read8(0x7E0756) != 0x02;
            if (hit) ++after;
        }
        const uint8_t powerUp = r->bus.Read8(0x7E0756);
        const uint8_t size = r->bus.Read8(0x7E0754); // 0 big, 1 small
        if (!(inLevel && hit)) {
            std::printf("  (in level %d, hit %d: $0770 %02X $0772 %02X $000F %02X, X $%02X%02X, power-up %02X)\n", inLevel, hit,
                        r->bus.Read8(0x7E0770), r->bus.Read8(0x7E0772), r->bus.Read8(0x7E000F), r->bus.Read8(0x7E0078),
                        r->bus.Read8(0x7E0219), powerUp);
        }
        Check(inLevel && hit, std::string("option ") + (on ? "on" : "off") + ": in 1-1 with the fire flower, and hit");
        if (on) {
            Check(powerUp == 0x01 && size == 0x00, "option on: the flower goes, Mario stays super");
        } else {
            Check(powerUp == 0x00 && size == 0x01, "option off: Mario shrinks straight to small");
        }
    }
}

// --- Keep Extra Hearts ------------------------------------------------------------

void CheckKeepExtraHearts() {
    std::printf("\n-- Keep Extra Hearts (SMB2U): out of 1-1 with one mushroom's upgrade --\n");
    constexpr uint32_t kUpgrades = 0x7E04C4; // Player_NumberOfHealthUpgrades
    constexpr uint32_t kHP = 0x7E04C3;       // Player_CurrentHP
    for (int pass = 0; pass < 4; ++pass) {
        // 0/1: the level cleared, option off/on. 2/3: a death, off/on.
        const bool on = (pass & 1) != 0;
        const bool death = pass >= 2;
        auto r = NewRig(false);
        if (!r) { Check(false, "boot"); return; }
        r->keepHearts = on;
        r->cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        // Title, story and character select: Start and A until a level frame.
        for (int f = 0; f < 3000 && r->levelFrames < 30; ++f) {
            r->Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        }
        const bool inLevel = r->levelFrames >= 30;
        r->bus.Write8(kUpgrades, 0x01);
        r->bus.Write8(kHP, 0x2F);
        r->bus.Write8(0x7E04ED, death ? 0x01 : 0x03); // Level_ExitLevelAction
        r->ApplyOptions();
        r->cart->Smb2u().DebugLeaveLevel([](unsigned n) -> uint16_t { return (n % 24) == 1 ? 0x0080 : 0x0000; });
        const uint8_t upgrades = r->bus.Read8(kUpgrades);
        const uint8_t hp = r->bus.Read8(kHP);
        char what[160];
        const bool kept = on && !death;
        const char* outcome = kept ? "the extra heart stays and the meter is full"
                              : (death && !on) ? "the heart stays for the retry, as in the cartridge"
                                               : "back to two hearts";
        std::snprintf(what, sizeof what, "%s, option %s: %s (upgrades %u, HP $%02X)", death ? "a death" : "1-1 cleared",
                      on ? "on" : "off", outcome, upgrades, hp);
        Check(inLevel && (kept ? (upgrades == 0x01 && hp == 0x2F) : (death && !on ? upgrades == 0x01 : upgrades == 0x00)),
              what);
    }
}

// SMB2U into 1-1's first level frames, as the heart checks do.
std::unique_ptr<Rig> Smb2InLevel(bool keepHearts) {
    auto r = NewRig(false);
    if (!r) return nullptr;
    r->keepHearts = keepHearts;
    r->cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
    for (int f = 0; f < 3000 && r->levelFrames < 60; ++f) {
        r->Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    }
    return r->levelFrames >= 60 ? std::move(r) : nullptr;
}

void CheckGreenMushroom() {
    std::printf("\n-- Keep Extra Hearts (SMB2U): a subspace mushroom found at four hearts --\n");
    namespace Ram = Games::SMB2U::Ram;
    for (int pass = 0; pass < 2; ++pass) {
        const bool on = pass == 1;
        auto r = Smb2InLevel(on);
        if (!r) { Check(false, "SMB2U reached 1-1"); return; }
        Soup::Bus& bus = r->bus;
        auto w8 = [&](uint32_t a, uint8_t v) { bus.Write8(0x7E0000 + a, v); };
        auto r8 = [&](uint32_t a) { return bus.Read8(0x7E0000 + a); };
        // Four hearts, not full, and some lives to count.
        w8(0x04C4, 0x02);
        w8(0x04C3, 0x1F);
        w8(0x04EE, 0x03);
        // Slot 0 becomes a mushroom beside the player, as
        // SMB2U_SpawnSubspaceMushroom sets one up (its property bytes from
        // the per-ID ROM tables).
        const uint8_t id = 0x3F;
        w8(Ram::NorSpr_XPosHi, r8(0x0014));
        w8(Ram::NorSpr_XPosLo, static_cast<uint8_t>(r8(0x0028) + 0x20));
        w8(Ram::NorSpr_YPosHi, r8(0x001E));
        w8(Ram::NorSpr_YPosLo, r8(0x0032));
        w8(Ram::NorSpr_SpriteID, id);
        w8(Ram::NorSpr_CurrentStatus, 0x01);
        for (uint32_t base : {0x86u, 0xB1u, Ram::NorSpr_IsBeingCarriedFlag, 0x9Fu, 0x5Bu, 0x0438u, 0x0453u}) w8(base, 0x00);
        w8(Ram::NorSpr_SpriteListIndex, 0xFF);
        w8(0x0065, static_cast<uint8_t>(bus.Read8(0x11CC45 + id) & 0x7F));
        w8(0x046E, bus.Read8(0x11CC8C + id));
        w8(0x0489, bus.Read8(0x11CD1A + id));
        w8(0x0492, bus.Read8(0x11CCD3 + id));
        r->Tap(0, 4);
        // The mushroom's 16x16 tile is $28 in the second name table (T=1).
        int palette = -1;
        const uint8_t* oam = r->ppu.DebugOAM();
        for (int i = 0; i < 128 && palette < 0; ++i) {
            if (oam[i * 4 + 2] == 0x28 && (oam[i * 4 + 3] & 0x01) != 0) palette = (oam[i * 4 + 3] >> 1) & 7;
        }
        char what[128];
        std::snprintf(what, sizeof what, "option %s: the mushroom draws in OBJ palette %d (want %d, %s)", on ? "on" : "off",
                      palette, on ? 4 : 1, on ? "green" : "red");
        Check(palette == (on ? 4 : 1), what);
        r->Shot(on ? "smb2_mushroom_on" : "smb2_mushroom_off");

        // Lifted: the player carrying slot 0 -- the collection the next frame runs.
        w8(Ram::Player_CarryingSomethingFlag, 0x01);
        w8(Ram::Player_CarriedSpriteIndex, 0x00);
        w8(Ram::NorSpr_IsBeingCarriedFlag, 0x01);
        r->Tap(0, 6);
        const uint8_t upgrades = r8(0x04C4);
        const uint8_t hp = r8(0x04C3);
        const uint8_t lives = r8(0x04EE);
        std::snprintf(what, sizeof what, "option %s: collected -> upgrades %u, HP $%02X, lives %u", on ? "on" : "off", upgrades,
                      hp, lives);
        if (on) {
            Check(upgrades == 0x02 && hp == 0x3F && lives == 0x04, std::string(what) + " (want 2, $3F, 4: a refill and a life)");
        } else {
            // The cartridge adds an upgrade whatever the count (it never
            // meets four hearts); only that it pays no life matters here.
            Check(upgrades == 0x03 && lives == 0x03, std::string(what) + " (want an upgrade, no life)");
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    std::string only; // --only smb3worlds: one test, for development
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--shots") == 0) g_shotDir = argv[i + 1];
        if (std::strcmp(argv[i], "--only") == 0) only = argv[i + 1];
    }
    if (only == "smb3worlds") {
        CheckSmb3EveryWorld();
        std::printf("\nENHANCEMENTS CHECK: %s (%d failure%s)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures,
                    g_failures == 1 ? "" : "s");
        return g_failures == 0 ? 0 : 1;
    }
    CheckSaveFiles();
    CheckGameSelect();
    CheckSmb1Recording();
    CheckSmb3();
    CheckSmb3EveryWorld();
    CheckForgivingDamage(0x02, "SMB1");
    CheckForgivingDamage(0x04, "Lost Levels");
    CheckKeepExtraHearts();
    CheckGreenMushroom();
    std::printf("\nENHANCEMENTS CHECK: %s (%d failure%s)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures == 0 ? 0 : 1;
}
