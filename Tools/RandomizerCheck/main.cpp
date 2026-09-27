// RandomizerCheck: a headless check of the save modes and the randomizer's
// records (docs/RANDOMIZER_PLAN.md, milestones R0 and R1):
//
//  - the seed code, the settings encoding and the generator's stream,
//    against values from an independent Python model (so a compiler or a
//    standard library cannot change what a seed means unnoticed);
//  - the record store's file format, including chunks it does not know;
//  - Games::SMAS::SaveData's modes: Normal's files come back byte for byte
//    after a trip through the other two, a mode's missing files load as NEW,
//    looking at a mode writes nothing, and records and top scores stay in
//    their own mode;
//  - game select: L/R do nothing unless the switcher is on, then step the
//    mode; a Randomizer-mode NEW file waits for a record, starts once it has
//    one and goes back on a refusal; the erase menu reports what it erased.
//
// Run from the repo root after importing the ROM (it reads Assets/, never
// Save/). --shots <dir> writes game select in each mode, overlay included,
// as PPMs. Exits 1 on any failure.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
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
#include "Games/SMAS/SaveData.h"
#include "Games/SMAS/SaveModeOverlay.h"
#include "Randomizer/Generator.h"
#include "Randomizer/Record.h"
#include "Randomizer/Rng.h"
#include "Randomizer/Settings.h"

namespace {

using Games::SMAS::SaveData;
using Games::SMAS::SaveMode;
using Soup::Input;
namespace fs = std::filesystem;

int g_failures = 0;
std::string g_shotDir;

void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

std::vector<uint8_t> ReadAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void WriteAll(const fs::path& path, const std::vector<uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

fs::path FreshDir(const char* name) {
    const fs::path dir = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

// --- the seed, pure -------------------------------------------------------------

void CheckSeeds() {
    std::printf("\n-- seeds: golden values from Tools/RandomizerCheck's Python model --\n");
    Randomizer::Rng rng(0x0123456789ABCDEFull);
    const uint64_t a = rng.Next(), b = rng.Next(), c = rng.Next();
    Check(a == 0xa2c2a42038d4ec3dull && b == 0x05fc25d0738e7b0full && c == 0x625e7bff938e701eull,
          "xoshiro256** seeded through SplitMix64 gives the model's first three outputs");
    Check(Randomizer::StreamSeed(1, 2, 1, {0x05, 0x01}, 0xDEADBEEFCAFEF00Dull) == 0x78a4c7edf7cec3fcull,
          "StreamSeed(generator 1, SMB2U, settings v1 05 01, seed) matches the model");

    Randomizer::SeedCode code;
    code.settings = {0x05, 0x01};
    code.seed = 0xDEADBEEFCAFEF00Dull;
    const std::string text = Randomizer::FormatSeedCode(code);
    Check(text == "SMAS-0410-A08D-Y3ZC-NVXY-NQFB-G", "the seed code is the model's: " + text);

    auto same = [&](const std::optional<Randomizer::SeedCode>& p) {
        return p && p->settingsVersion == code.settingsVersion && p->settings == code.settings && p->seed == code.seed;
    };
    Check(same(Randomizer::ParseSeedCode(text)), "the code parses back to its settings and seed");
    Check(same(Randomizer::ParseSeedCode("smas 0410a08dy3zcnvxynqfbg")), "lower case, spaces and no dashes parse too");
    Check(same(Randomizer::ParseSeedCode("SMAS-O41O-A08D-Y3ZC-NVXY-NQFB-G")), "O is read as 0");
    Check(same(Randomizer::ParseSeedCode("0410-A08D-Y3ZC-NVXY-NQFB-G")), "the SMAS prefix is optional");
    Check(!Randomizer::ParseSeedCode("SMAS-0410-A08D-Y3ZC-NVXY-NQFC-G"), "one mistyped digit fails the check byte");
    Check(!Randomizer::ParseSeedCode("SMAS-0410"), "a truncated code is refused");

    // Every valid version-1 setting survives the encoding.
    int good = 0, total = 0;
    for (int levels = 0; levels < 4; ++levels)
        for (int themes = 0; themes < 2; ++themes)
            for (int enemies = 0; enemies < 3; ++enemies)
                for (int water = 0; water < 2; ++water)
                    for (int character = 0; character < 2; ++character)
                        for (int logic = 0; logic < 2; ++logic) {
                            Randomizer::GameSettings s;
                            s.levels = static_cast<Randomizer::LevelShuffle>(levels);
                            s.matchThemes = themes != 0;
                            s.enemies = static_cast<Randomizer::EnemyShuffle>(enemies);
                            s.waterEnemiesAnywhere = water != 0;
                            s.randomCharacter = character != 0;
                            s.logicEnhancements = static_cast<uint8_t>(logic);
                            Randomizer::GameSettings back;
                            ++total;
                            if (Randomizer::DecodeSettings(1, Randomizer::EncodeSettings(s), back) && back == s) ++good;
                        }
    Check(good == total, "all " + std::to_string(total) + " setting combinations encode and decode unchanged");

    const Randomizer::Record r1 = Randomizer::Generate(0, 1, {0x05, 0x01}, 42);
    const Randomizer::Record r2 = Randomizer::Generate(0, 1, {0x05, 0x01}, 42);
    Check(r1 == r2 && r1.Hash() == r2.Hash(), "the same game, settings and seed generate the same record");
    Check(Randomizer::StreamSeed(1, 0, 1, {0x05, 0x01}, 42) != Randomizer::StreamSeed(1, 3, 1, {0x05, 0x01}, 42),
          "each game draws its own stream from one seed code");
    Check(r1.Code() == Randomizer::FormatSeedCode({1, {0x05, 0x01}, 42}), "a record's code is its seed code");
}

// --- the store's format -----------------------------------------------------------

void CheckStore() {
    std::printf("\n-- the record store: EX-file chunks --\n");
    Randomizer::Store store;
    Randomizer::Record r = Randomizer::Generate(3, 1, {0x02, 0x00}, 0x1234);
    r.levelMap = {3, 1, 2};
    r.profiles = {9, 8, 7};
    store.Put(2, r);
    store.Put(2, Randomizer::Generate(1, 1, {0x00, 0x01}, 7));
    Check(store.PresenceMask() == ((1u << (2 * 4 + 3)) | (1u << (2 * 4 + 1))), "the presence mask is file * 4 + game");
    std::vector<uint8_t> tail = store.SaveFileTail(2);
    // A chunk from a newer port: kept byte for byte.
    const std::vector<uint8_t> foreign = {'A', 'P', 'S', 'T', 3, 0, 0, 0, 0xAA, 0xBB, 0xCC};
    tail.insert(tail.end(), foreign.begin(), foreign.end());

    Randomizer::Store loaded;
    loaded.LoadFileTail(2, tail);
    Check(loaded.Find(2, 3) && *loaded.Find(2, 3) == r && loaded.Find(2, 1), "both records load back unchanged");
    const std::vector<uint8_t> again = loaded.SaveFileTail(2);
    Check(again == tail, "saving again reproduces the file, the unknown chunk included");
    Check(store.SaveFileTail(0).empty(), "a file with no records has no tail");

    Randomizer::Store truncated;
    std::vector<uint8_t> cut(tail.begin(), tail.end() - 20);
    truncated.LoadFileTail(2, cut);
    // Records are written in game order, so the cut lands in game 3's.
    Check(truncated.Find(2, 1) != nullptr && truncated.Find(2, 3) == nullptr,
          "a truncated tail keeps the record before the cut and drops the cut one");
}

// --- SaveData's modes ---------------------------------------------------------------

struct Blank {
    std::array<uint8_t, 0x120> stripe{};
    bool ok = false;
};

Blank LoadBlank() {
    Blank blank;
    Assets::AssetStore assets("Assets");
    std::string error;
    std::array<uint8_t, 288> premade{};
    if (!assets.LoadAll(error) || !assets.CopyExact("SMAS_PremadeSaveFileData", premade.data(), premade.size())) {
        std::fprintf(stderr, "assets: %s (import the ROM first)\n", error.c_str());
        return blank;
    }
    blank.stripe = Games::SMAS::Boot::BlankFileStripe(premade);
    blank.ok = true;
    return blank;
}

void CheckSaveModes(const Blank& blank) {
    std::printf("\n-- SaveData: three modes, Normal untouched --\n");
    const fs::path dir = FreshDir("smas_randomizer_check");

    // A Normal set with something in every byte: random stripes, a valid
    // global header with a top score, one EX file.
    Randomizer::Rng rng(99);
    std::vector<std::vector<uint8_t>> normalFiles;
    const char* names[] = {"file1.sav", "file2.sav", "file3.sav", "file4.sav", "global.sav", "file2ex.sav"};
    const size_t sizes[] = {0x120, 0x120, 0x120, 0x120, 0x10 + 0x12 + 0x20, 0x100};
    for (int i = 0; i < 6; ++i) {
        std::vector<uint8_t> bytes(sizes[i]);
        for (uint8_t& b : bytes) b = static_cast<uint8_t>(rng.Next());
        WriteAll(dir / names[i], bytes);
        normalFiles.push_back(bytes);
    }

    SaveData save(dir);
    save.SetBlankFileStripe(blank.stripe);
    Soup::Bus bus;
    save.LoadInto(bus);
    const std::vector<uint8_t> normalImage(bus.SRAMData(), bus.SRAMData() + 0x2000);
    save.SaveFrom(bus);
    bool same = true;
    for (int i = 0; i < 6; ++i) same = same && ReadAll(dir / names[i]) == normalFiles[static_cast<size_t>(i)];
    Check(same, "Normal: LoadInto then SaveFrom rewrites every file byte for byte");

    // Into Randomizer mode: nothing there yet.
    save.SwitchMode(bus, SaveMode::Randomizer);
    const uint8_t* img = bus.SRAMData();
    bool allBlank = true;
    for (int f = 0; f < 4; ++f) allBlank = allBlank && std::equal(blank.stripe.begin(), blank.stripe.end(), img + 0x10 + f * 0x120);
    Check(allBlank, "Randomizer: every missing file loads as NEW (the premade stripe), not as zeros");
    Check(img[0x1FE0] == 0 && img[0x000E] == 0 && img[0x0495] == 0, "Randomizer: its own top score and header bytes start at zero");
    Check(img[0x0006] == normalImage[0x0006] && img[0x0002] == normalImage[0x0002],
          "the shared header (validity word, controller type) stays as it was");
    Check(!fs::exists(dir / "file1rand.sav"), "no file is written just for switching");

    // Play a little: file 2 saved, a top score, a record in file 3.
    bus.Write8(0x700010 + 0x120 + 0x00, 0x04);
    bus.Write8(0x701FE0, 0x07);
    bus.Write8(0x70000E, 0x01);
    const Randomizer::Record record = Randomizer::Generate(3, 1, {0x00, 0x00}, 555);
    save.Records().Put(2, record);
    Check(save.RecordsDirty(), "a new record marks the save dirty");
    save.SaveFrom(bus);
    Check(!save.RecordsDirty(), "saving clears it");
    Check(fs::exists(dir / "file2rand.sav") && !fs::exists(dir / "file1rand.sav"),
          "Randomizer: file2rand.sav is written once it differs from NEW; file1rand.sav still is not");
    Check(fs::exists(dir / "globalrand.sav") && fs::file_size(dir / "globalrand.sav") == 0x24,
          "globalrand.sav holds the mode's $24 header bytes");
    Check(fs::exists(dir / "file3exrand.sav") && fs::file_size(dir / "file3exrand.sav") > 0x100,
          "file3exrand.sav carries the record after the 256-byte EX block");
    Check(ReadAll(dir / "global.sav") == normalFiles[4], "global.sav still holds Normal's bytes, not Randomizer's");

    // Look at Archipelago and come back through it to Normal.
    save.SwitchMode(bus, SaveMode::Archipelago);
    Check(save.Records().PresenceMask() == 0, "Archipelago has none of Randomizer's records");
    save.SwitchMode(bus, SaveMode::Normal);
    bool apFiles = false;
    for (const auto& entry : fs::directory_iterator(dir)) {
        apFiles = apFiles || entry.path().filename().string().find("ap.sav") != std::string::npos;
    }
    Check(!apFiles, "looking at Archipelago mode wrote no *ap.sav file");
    Check(std::equal(normalImage.begin(), normalImage.end(), bus.SRAMData()), "back in Normal, SRAM is exactly Normal's image");
    save.SaveFrom(bus);
    same = true;
    for (int i = 0; i < 6; ++i) same = same && ReadAll(dir / names[i]) == normalFiles[static_cast<size_t>(i)];
    Check(same, "and Normal's files are still byte for byte what they were");

    // A fresh start in Randomizer mode finds everything where it was left.
    SaveData again(dir);
    again.SetBlankFileStripe(blank.stripe);
    again.SetMode(SaveMode::Randomizer);
    Soup::Bus bus2;
    again.LoadInto(bus2);
    Check(bus2.Read8(0x700010 + 0x120) == 0x04 && bus2.Read8(0x701FE0) == 0x07 && bus2.Read8(0x70000E) == 0x01,
          "reloaded in Randomizer mode: the saved file, the top score and the current file come back");
    Check(again.Records().Find(2, 3) && *again.Records().Find(2, 3) == record, "and so does the record");
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// --- game select -------------------------------------------------------------------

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
        if (!s.CopyExact(f.name, f.data, f.size)) return false;
    }
    return true;
}

// The whole machine, with the app's per-frame hand-off: what
// UI::ApplyGameOptions and UI::ServiceShellRequests do around each frame.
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
    std::unique_ptr<SaveData> save;
    bool switcher = true;

    bool Boot(const fs::path& saveDir) {
        ppu.AttachToBus(bus);
        apu.AttachToBus(bus);
        irq.AttachToBus(bus);
        input.AttachToBus(bus);
        hdma.AttachToBus(bus);
        dma.AttachToBus(bus);
        std::string error;
        if (!assets.LoadAll(error)) return false;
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
        save = std::make_unique<SaveData>(saveDir);
        save->SetBlankFileStripe(Games::SMAS::Boot::BlankFileStripe(sa.premadeSaveFileData));
        save->LoadInto(bus); // an empty directory: VerifySaveDataIsValid makes every file NEW
        cart = std::make_unique<Games::SMAS::Cartridge>(bus, ppu, apu, input, irq, sa);
        cart->PowerOn();
        return true;
    }

    void Frame(uint16_t pad) {
        input.DebugSetState(0, pad);
        input.DebugSetState(1, 0);
        Games::SMAS::Boot::Options shell;
        shell.saveModeSwitcher = switcher;
        shell.saveMode = static_cast<uint8_t>(save->Mode());
        shell.randomizerRecordMask = save->Records().PresenceMask();
        cart->Shell().SetOptions(shell);
        cart->RunFrame();
        if (const int step = cart->Shell().TakeSaveModeStep(); step != 0) {
            save->SwitchMode(bus, Games::SMAS::StepSaveMode(save->Mode(), step));
            cart->Shell().OnSaveModeSwitched();
        }
        if (const auto erased = cart->Shell().TakeErasedChunk()) {
            lastErased = *erased;
            save->Records().Erase(*erased >> 2, *erased & 3);
        }
    }
    void Tap(uint16_t pad, int frames, int hold = 3) {
        for (int f = 0; f < frames; ++f) Frame(f < hold ? pad : 0);
    }
    void Shot(const std::string& name) {
        if (g_shotDir.empty()) return;
        std::vector<uint32_t> fb(256 * 224);
        ppu.RenderFrame(fb.data(), bus, hdma, irq);
        if (cart->Shell().GameSelectOverlayVisible()) {
            Games::SMAS::DrawSaveModeOverlay(fb.data(), *assets.Find("SMB1_GFX_FG_SMB1_GlobalTiles"), save->Mode(),
                                             cart->Shell().SaveModeSwitchAvailable());
        }
        fs::create_directories(g_shotDir);
        std::FILE* out = std::fopen((fs::path(g_shotDir) / (name + ".ppm")).string().c_str(), "wb");
        if (!out) return;
        std::fprintf(out, "P6\n256 224\n255\n");
        for (uint32_t px : fb) {
            const unsigned char rgb[3] = {static_cast<unsigned char>(px & 0xFF), static_cast<unsigned char>((px >> 8) & 0xFF),
                                          static_cast<unsigned char>((px >> 16) & 0xFF)};
            std::fwrite(rgb, 1, 3, out);
        }
        std::fclose(out);
    }
    // Game select, faded in and settled on `subgame`'s cartridge.
    void ToGameSelect(uint8_t subgame) {
        bus.Write8(0x70000F, subgame); // SRAM_SMAS_Global_LastPlayedGame: the carousel starts there
        bus.Write8(0x70000E, 0x00);    // file A
        cart->Shell().DebugForceGamemodeInit(1);
        for (int f = 0; f < 120; ++f) Frame(0);
    }
    int lastErased = -1;
};

void CheckGameSelect() {
    std::printf("\n-- game select: the switcher, the record request, the erase report --\n");
    const fs::path dir = FreshDir("smas_randomizer_check_rig");
    {
        Rig r;
        if (!r.Boot(dir)) {
            Check(false, "boot the cartridge (import the ROM first)");
            return;
        }
        r.switcher = false;
        r.ToGameSelect(0);
        Check(!r.cart->Shell().GameSelectOverlayVisible(), "switcher off: no overlay");
        r.Tap(Input::kR, 20);
        Check(r.save->Mode() == SaveMode::Normal && r.cart->Shell().GameMode() == 2,
              "switcher off: R on game select does nothing, as on the cartridge");
    }

    Rig r;
    r.Boot(dir);
    r.ToGameSelect(0);
    Check(r.cart->Shell().GameSelectOverlayVisible() && r.cart->Shell().SaveModeSwitchAvailable(),
          "switcher on: game select shows the overlay and the hints");
    r.Shot("mode0_normal");
    r.Tap(Input::kR, 20);
    Check(r.save->Mode() == SaveMode::Randomizer, "R: Normal -> Randomizer");
    r.Shot("mode1_randomizer");
    r.Tap(Input::kR, 20);
    Check(r.save->Mode() == SaveMode::Archipelago, "R: Randomizer -> Archipelago");
    r.Shot("mode2_archipelago");
    r.Tap(Input::kL, 20);
    Check(r.save->Mode() == SaveMode::Randomizer, "L: Archipelago -> Randomizer");

    // A NEW SMB1 file in Randomizer mode: Start waits for a record.
    r.Tap(Input::kStart, 60); // open SMB1's file window
    Check(!r.cart->Shell().SaveModeSwitchAvailable() && r.cart->Shell().GameSelectOverlayVisible(),
          "with a file window open the hints go, the mode label stays");
    r.Shot("mode1_window_open");
    r.Tap(Input::kR, 20);
    Check(r.save->Mode() == SaveMode::Randomizer, "R does nothing while a window is open");
    r.Tap(Input::kStart, 10);
    const auto pending = r.cart->Shell().PendingRecordRequest();
    Check(pending && *pending == 0, "Start on file A's NEW SMB1 file asks for a record (chunk 0)");
    for (int f = 0; f < 60; ++f) r.Frame(f % 20 < 3 ? Input::kStart : 0);
    Check(r.cart->Shell().GameMode() == 2 && r.bus.Read8(0x7FFF00) == 0, "game select holds still while it waits");
    r.cart->Shell().AnswerRecordRequest(false);
    r.Tap(0, 5);
    Check(!r.cart->Shell().PendingRecordRequest() && r.cart->Shell().GameMode() == 2,
          "a refusal goes back to the file window");

    r.Tap(Input::kStart, 10);
    Check(r.cart->Shell().PendingRecordRequest().has_value(), "Start asks again");
    r.save->Records().Put(0, Randomizer::Generate(0, 1, {0, 0}, 1));
    r.cart->Shell().AnswerRecordRequest(true);
    bool launched = false;
    for (int f = 0; f < 400 && !launched; ++f) {
        r.Frame(0);
        launched = r.bus.Read8(0x7FFF00) == 0x02;
    }
    Check(launched, "with its record made, the file starts: SMB1 runs");

    // A file that already has its record starts straight away.
    Rig r2;
    r2.Boot(dir);
    r2.save->SwitchMode(r2.bus, SaveMode::Randomizer);
    r2.save->Records().Put(1, Randomizer::Generate(3, 1, {0, 0}, 2));
    r2.bus.Write8(0x70000E, 0x01);
    r2.bus.Write8(0x70000F, 3);
    r2.cart->Shell().DebugForceGamemodeInit(1);
    for (int f = 0; f < 120; ++f) r2.Frame(0);
    r2.Tap(Input::kStart, 60);
    r2.Tap(Input::kStart, 10);
    Check(!r2.cart->Shell().PendingRecordRequest(), "file B's SMB3 already has a record: Start does not ask");

    // Erase: stage a started SMB3 file B, then A, YES, Start.
    Rig r3;
    r3.Boot(dir);
    r3.save->SwitchMode(r3.bus, SaveMode::Randomizer);
    r3.save->Records().Put(1, Randomizer::Generate(3, 1, {0, 0}, 3));
    const uint32_t chunk = 0x700010 + 0x120 + 0x1A; // file B, SMB3
    r3.bus.Write8(chunk, 0x02);                     // world 3
    uint16_t sum = 0;
    for (uint32_t i = 0; i < 0x104; ++i) sum = static_cast<uint16_t>(sum + r3.bus.Read8(chunk + i));
    r3.bus.Write16(chunk + 0x104, static_cast<uint16_t>(0 - sum));
    r3.bus.Write8(0x70000E, 0x01);
    r3.bus.Write8(0x70000F, 3);
    r3.cart->Shell().DebugForceGamemodeInit(1);
    for (int f = 0; f < 120; ++f) r3.Frame(0);
    r3.Tap(Input::kStart, 60); // window
    r3.Tap(Input::kA, 40);     // erase menu
    r3.Tap(Input::kDown, 10);  // YES
    r3.Tap(Input::kStart, 40);
    Check(r3.lastErased == (1 * 4 + 3), "the erase menu reports file B's SMB3 as erased");
    Check(!r3.save->Records().Find(1, 3), "and the app drops that record");
    std::error_code ec;
    fs::remove_all(dir, ec);
}

} // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--shots" && i + 1 < argc) g_shotDir = argv[++i];
    }
    CheckSeeds();
    CheckStore();
    const Blank blank = LoadBlank();
    if (!blank.ok) {
        Check(false, "load SMAS_PremadeSaveFileData (import the ROM first)");
    } else {
        CheckSaveModes(blank);
        CheckGameSelect();
    }
    std::printf("\nRANDOMIZER CHECK: %s (%d failure%s)\n", g_failures ? "FAIL" : "PASS", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
