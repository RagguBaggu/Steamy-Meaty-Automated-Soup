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
#include <tuple>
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
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB3/EnhancedSaveMap.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Randomizer/Catalog.h"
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
    code.settingsVersion = 1;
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

// --- the level shuffle's generator ------------------------------------------------

std::vector<uint8_t> Settings(Randomizer::LevelShuffle levels,
                              Randomizer::LostLevelsWorlds worlds = Randomizer::LostLevelsWorlds::OneToEight) {
    Randomizer::GameSettings s;
    s.levels = levels;
    s.lostLevelsWorlds = worlds;
    return Randomizer::EncodeSettings(s);
}

Randomizer::Record Gen(uint8_t game, Randomizer::LevelShuffle levels, uint64_t seed,
                       Randomizer::LostLevelsWorlds worlds = Randomizer::LostLevelsWorlds::OneToEight) {
    return Randomizer::Generate(game, Randomizer::kSettingsVersion, Settings(levels, worlds), seed);
}

bool IsPermutation(const std::vector<uint16_t>& map, size_t n) {
    if (map.size() != n) return false;
    std::vector<bool> seen(n, false);
    for (uint16_t c : map) {
        if (c >= n || seen[c]) return false;
        seen[c] = true;
    }
    return true;
}

void CheckLevelGenerator() {
    std::printf("\n-- the level shuffle's generator (SMB1) --\n");
    using Randomizer::LevelShuffle;
    const auto levels = Randomizer::Levels(0);
    // Golden tables from the Python model of generator v3 (settings v2), seed 12345.
    const std::vector<uint16_t> within = {2,  1,  0,  3,  5,  4,  6,  7,  9,  10, 8,  11, 13, 12, 14, 15,
                                          18, 16, 17, 19, 20, 21, 22, 23, 26, 24, 25, 27, 29, 30, 28, 31};
    const std::vector<uint16_t> any = {2,  12, 24, 27, 1,  25, 13, 31, 9,  29, 4,  15, 18, 8,  10, 19,
                                       28, 0,  16, 11, 17, 21, 30, 23, 5,  6,  14, 7,  26, 22, 20, 3};
    Check(Gen(0, LevelShuffle::WithinWorld, 12345).levelMap == within,
          "levels within their worlds, seed 12345: the Python model's table");
    Check(Gen(0, LevelShuffle::AnyWorld, 12345).levelMap == any,
          "levels from any world, seed 12345: the Python model's table");

    int withinOk = 0, anyOk = 0, crossed = 0, bossesMoved = 0;
    for (uint64_t seed = 1; seed <= 200; ++seed) {
        const auto w = Gen(0, LevelShuffle::WithinWorld, seed).levelMap;
        bool ok = IsPermutation(w, levels.size());
        for (size_t i = 0; ok && i < w.size(); ++i) {
            ok = levels[w[i]].world == levels[i].world && levels[w[i]].kind == levels[i].kind;
        }
        withinOk += ok;
        const auto a = Gen(0, LevelShuffle::AnyWorld, seed).levelMap;
        ok = IsPermutation(a, levels.size());
        for (size_t i = 0; ok && i < a.size(); ++i) {
            ok = levels[a[i]].kind == levels[i].kind;
            crossed += levels[a[i]].world != levels[i].world;
            bossesMoved += levels[i].Boss() && a[i] != i;
        }
        anyOk += ok;
    }
    Check(withinOk == 200, "200 seeds within worlds: permutations, every level stays in its world, castles stay castles");
    Check(anyOk == 200, "200 seeds from any world: permutations, castles only trade with castles");
    Check(crossed > 0 && bossesMoved > 0, "and from any world, levels and castles do change worlds");
    Check(Gen(0, LevelShuffle::Off, 1).levelMap.empty() && Gen(0, LevelShuffle::OtherGames, 1).levelMap.empty(),
          "off, and other games (not built): no table");
    Randomizer::GameSettings enemies;
    enemies.enemies = Randomizer::EnemyShuffle::OwnGame;
    Randomizer::GameSettings anyWorld;
    anyWorld.levels = LevelShuffle::AnyWorld;
    Check(!Randomizer::SettingsAvailable(0, enemies) && Randomizer::SettingsAvailable(0, anyWorld),
          "SettingsAvailable: SMB1's level shuffle yes, the enemy shuffle not yet");

    // The Lost Levels: 52 slots, pooled by the worlds-played setting.
    std::printf("\n-- the level shuffle's generator (The Lost Levels) --\n");
    using Randomizer::LostLevelsWorlds;
    const auto ll = Randomizer::Levels(1);
    const std::vector<uint16_t> llAny = {18, 6,  34, 19, 0,  26, 14, 23, 24, 32, 20, 27, 16, 35, 9,  31, 10, 17,
                                         22, 15, 28, 21, 29, 11, 4,  2,  25, 7,  33, 5,  1,  3,  30, 8,  12, 13,
                                         41, 45, 38, 51, 37, 48, 46, 43, 42, 40, 49, 39, 50, 36, 44, 47};
    Check(Gen(1, LevelShuffle::AnyWorld, 12345, LostLevelsWorlds::NineThenAToD).levelMap == llAny,
          "any world, 1-9 then A-D, seed 12345: the Python model's table");
    int eightOk = 0, twoPoolsOk = 0, nineMixed = 0, allMixed = 0;
    for (uint64_t seed = 1; seed <= 200; ++seed) {
        const auto e = Gen(1, LevelShuffle::AnyWorld, seed, LostLevelsWorlds::OneToEight).levelMap;
        bool ok = IsPermutation(e, ll.size());
        for (size_t i = 0; ok && i < e.size(); ++i) {
            ok = ll[i].world >= 8 ? e[i] == i : (ll[e[i]].world < 8 && ll[e[i]].kind == ll[i].kind);
        }
        eightOk += ok;
        const auto t = Gen(1, LevelShuffle::AnyWorld, seed, LostLevelsWorlds::NineThenAToD).levelMap;
        ok = IsPermutation(t, ll.size());
        for (size_t i = 0; ok && i < t.size(); ++i) {
            ok = (ll[t[i]].world <= 8) == (ll[i].world <= 8) && ll[t[i]].kind == ll[i].kind;
            nineMixed += ll[i].world < 8 && ll[t[i]].world == 8;
        }
        twoPoolsOk += ok;
        const auto a = Gen(1, LevelShuffle::AnyWorld, seed, LostLevelsWorlds::AllTogether).levelMap;
        for (size_t i = 0; i < a.size(); ++i) allMixed += ll[i].world < 8 && ll[a[i]].world >= 9;
    }
    Check(eightOk == 200, "worlds 1-8: 200 seeds shuffle only 1-8 (castles with castles); 9-D stay");
    Check(twoPoolsOk == 200 && nineMixed > 0,
          "1-9 then A-D: 1-9 and A-D shuffle apart, and world 9's levels reach worlds 1-8");
    Check(allMixed > 0, "1-D together: A-D levels reach worlds 1-8");
    std::printf("\n-- the level shuffle's generator (SMB2U) --\n");
    const auto s2 = Randomizer::Levels(2);
    Check(Gen(2, LevelShuffle::AnyWorld, 12345).levelMap ==
              std::vector<uint16_t>{7, 1, 14, 18, 15, 19, 0, 9, 17, 10, 12, 2, 6, 16, 5, 3, 13, 11, 4, 8},
          "any world, seed 12345: the Python model's table");
    Check(Gen(2, LevelShuffle::WithinWorld, 12345).levelMap ==
              std::vector<uint16_t>{1, 0, 2, 4, 3, 5, 7, 6, 8, 9, 10, 11, 12, 13, 14, 16, 15, 17, 18, 19},
          "within worlds, seed 12345: the Python model's table");
    int smb2Ok = 0;
    for (uint64_t seed = 1; seed <= 200; ++seed) {
        const auto a = Gen(2, LevelShuffle::AnyWorld, seed).levelMap;
        bool ok = IsPermutation(a, s2.size());
        for (size_t i = 0; ok && i < a.size(); ++i) ok = s2[a[i]].kind == s2[i].kind;
        smb2Ok += ok;
    }
    Check(smb2Ok == 200 && s2.size() == 20 && s2[2].Boss() && s2[19].Boss() && !s2[18].Boss(),
          "200 seeds: permutations, x-3 and 7-2 only trade with each other (7-1 is an ordinary level)");
    Check(Gen(0, LevelShuffle::AnyWorld, 12345).levelMap == any,
          "SMB1's table did not move when SMB2U joined (each game's stream keeps its own version)");

    std::printf("\n-- the level shuffle's generator (SMB3) --\n");
    using Randomizer::LevelKind;
    const auto s3 = Randomizer::Levels(3);
    int normal = 0, mid = 0, worldBoss = 0;
    for (const auto& e : s3) {
        normal += e.kind == LevelKind::Normal;
        mid += e.kind == LevelKind::MidBoss;
        worldBoss += e.kind == LevelKind::WorldBoss;
    }
    Check(s3.size() == 81 && normal == 60 && mid == 14 && worldBoss == 7,
          "81 panels: 60 levels, 14 fortresses, 7 airships");
    Check(Gen(3, LevelShuffle::AnyWorld, 12345).levelMap ==
              std::vector<uint16_t>{25, 69, 13, 72, 31, 5,  40, 59, 50, 67, 56, 41, 7,  29, 62, 71, 1,  2,  36, 39, 61,
                                    70, 66, 74, 58, 45, 26, 22, 14, 49, 30, 20, 57, 33, 3,  60, 15, 10, 19, 54, 16, 52,
                                    21, 17, 55, 53, 46, 77, 63, 18, 34, 12, 64, 51, 32, 75, 38, 9,  80, 47, 8,  11, 76,
                                    6,  79, 35, 27, 42, 0,  23, 65, 43, 48, 37, 68, 4,  28, 24, 78, 44, 73},
          "any world, seed 12345: the Python model's table");
    int smb3Ok = 0;
    for (uint64_t seed = 1; seed <= 200; ++seed) {
        const auto a = Gen(3, LevelShuffle::AnyWorld, seed).levelMap;
        const auto w = Gen(3, LevelShuffle::WithinWorld, seed).levelMap;
        bool ok = IsPermutation(a, s3.size()) && IsPermutation(w, s3.size());
        for (size_t i = 0; ok && i < a.size(); ++i) {
            ok = s3[a[i]].kind == s3[i].kind && s3[w[i]].kind == s3[i].kind && s3[w[i]].world == s3[i].world;
        }
        smb3Ok += ok;
    }
    Check(smb3Ok == 200, "200 seeds: levels, fortresses and airships each only trade among themselves");

    Check(Gen(1, LevelShuffle::AnyWorld, 7, LostLevelsWorlds::NineThenAToD).levelMap[35] < 36 &&
              !ll[8 * 4 + 2].Boss(),
          "9-3 is not a boss: it shuffles with the ordinary levels");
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
        // What UI::ActiveLevelMap hands SMB1: the running file's record, never
        // during an attract demo.
        Games::SMB1::Game::Options smb1;
        smb1.enhancedSave = true;
        if (save->Mode() == SaveMode::Randomizer && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 0)) {
                smb1.levelMap = rec->levelMap;
            }
        }
        cart->Smb1().SetOptions(smb1);
        Games::SMBLL::Game::Options smbll;
        if (save->Mode() == SaveMode::Randomizer && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 1)) {
                smbll.levelMap = rec->levelMap;
                if (const auto st = rec->DecodedSettings(); st && rec->settingsVersion >= 2) {
                    smbll.worldsPlayed = static_cast<int8_t>(st->lostLevelsWorlds);
                }
            }
        }
        cart->Smbll().SetOptions(smbll);
        Games::SMB2U::Game::Options smb2;
        if (save->Mode() == SaveMode::Randomizer && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 2)) {
                smb2.levelMap = rec->levelMap;
            }
        }
        cart->Smb2u().SetOptions(smb2);
        Games::SMB3::Game::Options smb3;
        if (save->Mode() == SaveMode::Randomizer && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 3)) {
                smb3.levelMap = rec->levelMap;
            }
        }
        cart->Smb3().SetOptions(smb3);
        cart->Smb2u().SetDebugFrameHook([this](bool after) {
            if (after) ++smb2LevelFrames;
        });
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
    int smb2LevelFrames = 0;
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

// --- SMB1 at runtime ----------------------------------------------------------------

uint8_t Wram(Rig& r, uint16_t address) { return r.bus.Read8(0x7E0000u + address); }

// Frames until SMB1 is in a level with the player in control ($0770 = 1,
// $0772 = 3, $000F = 8), up to `limit`; false if never.
bool WaitInLevel(Rig& r, int limit) {
    for (int f = 0; f < limit; ++f) {
        if (Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03 && Wram(r, 0x000F) == 0x08) return true;
        r.Frame(0);
    }
    return false;
}

// The status bar's "WORLD w-l" digits: BG3's stripe at VRAM $5872 (blank,
// world+1, '-', level+1), as the tile numbers the font gives digits.
std::pair<int, int> ShownWorldLevel(Rig& r) {
    const uint8_t* vram = r.ppu.DebugVRAM();
    return {vram[0x5873 * 2], vram[0x5875 * 2]};
}

void CheckSmb1LevelShuffle() {
    std::printf("\n-- SMB1: a shuffled run (slot 1-1 plays 3-2, 1-2 plays 2-2, 1-3 plays 7-3) --\n");
    const fs::path dir = FreshDir("smas_randomizer_check_smb1");
    Rig r;
    if (!r.Boot(dir)) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    Randomizer::Record rec = Gen(0, Randomizer::LevelShuffle::AnyWorld, 1);
    for (uint16_t i = 0; i < 32; ++i) rec.levelMap[i] = i;
    rec.levelMap[0] = 9;   // 1-1 plays 3-2 (area $35)
    rec.levelMap[1] = 5;   // 1-2 plays 2-2 (intro $29, then water $01)
    rec.levelMap[2] = 26;  // 1-3 plays 7-3 (area $27)
    rec.levelMap[9] = 0;
    rec.levelMap[5] = 1;
    rec.levelMap[26] = 2;
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    const bool in = WaitInLevel(r, 1200);
    Check(in && Wram(r, 0x0750) == 0x35 && Wram(r, 0x075F) == 0x02 && Wram(r, 0x075C) == 0x01,
          "slot 1-1 loads 3-2: area $35, the counters say world 3 level 2 while it plays");
    auto [w, l] = ShownWorldLevel(r);
    Check(w == 0x01 && l == 0x01, "the status bar still says WORLD 1-1 (the slot): tiles " + std::to_string(w) + "-" + std::to_string(l));

    // A pit: the level restarts as itself.
    const uint8_t lives = Wram(r, 0x075A);
    r.cart->Smb1().DebugPokeRam(0x00BB, 0x02); // below the screen
    for (int f = 0; f < 400 && Wram(r, 0x075A) == lives; ++f) r.Frame(0);
    const bool back = WaitInLevel(r, 1200);
    Check(back && Wram(r, 0x075A) == static_cast<uint8_t>(lives - 1) && Wram(r, 0x0750) == 0x35 && Wram(r, 0x075F) == 0x02,
          "a death costs a life and restarts 3-2, not 1-1");

    // Pause, SAVE: the file records the slot, and play goes on in 3-2.
    r.Tap(0, 30);
    r.Tap(Input::kStart, 90);
    r.Tap(Input::kDown, 20);
    r.Tap(Input::kStart, 90);
    const uint32_t exBlock = 0x700800;
    Check(r.bus.Read8(0x700010) == 0x00 && r.bus.Read8(exBlock + 0x11) == 0x00 && r.bus.Read8(exBlock + 0x12) == 0x00,
          "SAVE records world 1 (the vanilla byte) and 1-1 (Enhanced Save), not 3-2");
    Check(Wram(r, 0x075F) == 0x02 && Wram(r, 0x075C) == 0x01, "and the counters are 3-2's again afterwards");

    // The flagpole: stage the end of the walk into the castle.
    WaitInLevel(r, 600);
    r.cart->Smb1().DebugPokeRam(0x000F, 0x05);
    r.cart->Smb1().DebugPokeRam(0x0746, 0x05);
    for (int f = 0; f < 5; ++f) r.Frame(0);
    Check(Wram(r, 0x0750) == 0x29 && Wram(r, 0x075F) == 0x01 && Wram(r, 0x0760) == 0x01,
          "the flagpole moves the run to slot 1-2, which starts 2-2 at its intro (area $29, world 2's area 1)");
    const bool next = WaitInLevel(r, 2000);
    std::tie(w, l) = ShownWorldLevel(r);
    Check(next && w == 0x01 && l == 0x02, "the intro's status bar says WORLD 1-2: tiles " + std::to_string(w) + "-" + std::to_string(l));
    std::error_code ec;
    fs::remove_all(dir, ec);
}

void CheckSmbllLevelShuffle() {
    std::printf("\n-- The Lost Levels: slot 1-1 plays A-1 (hard mode), 1-2 plays 9-2 --\n");
    const fs::path dir = FreshDir("smas_randomizer_check_smbll");
    Rig r;
    if (!r.Boot(dir)) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    Randomizer::Record rec = Gen(1, Randomizer::LevelShuffle::AnyWorld, 1, Randomizer::LostLevelsWorlds::AllTogether);
    for (uint16_t i = 0; i < 52; ++i) rec.levelMap[i] = i;
    rec.levelMap[0] = 36;  // 1-1 plays A-1 (area $20, as 1-1's, but in hard mode)
    rec.levelMap[36] = 0;
    rec.levelMap[1] = 33;  // 1-2 plays 9-2 (water, area $06)
    rec.levelMap[33] = 1;
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x04, 0x00, 0x00);
    for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    const bool in = WaitInLevel(r, 1500);
    Check(in && Wram(r, 0x0750) == 0x20 && Wram(r, 0x075F) == 0x09 && Wram(r, 0x07FB) == 0x01 && Wram(r, 0x076A) == 0x01,
          "slot 1-1 loads A-1: area $20 with world A's counters and hard mode on");
    auto [w, l] = ShownWorldLevel(r);
    Check(w == 0x01 && l == 0x01, "the status bar says WORLD 1-1: tiles " + std::to_string(w) + "-" + std::to_string(l));

    r.Tap(0, 30);
    r.Tap(Input::kStart, 90);
    r.Tap(Input::kDown, 20);
    r.Tap(Input::kStart, 90);
    Check(r.bus.Read8(0x700010 + 0x09) == 0x00, "SAVE records world 1, not A");
    Check(Wram(r, 0x075F) == 0x09 && Wram(r, 0x07FB) == 0x01, "and A-1 carries on in hard mode");

    WaitInLevel(r, 600);
    r.cart->Smbll().DebugPokeRam(0x000F, 0x05);
    r.cart->Smbll().DebugPokeRam(0x0746, 0x05);
    for (int f = 0; f < 5; ++f) r.Frame(0);
    Check(Wram(r, 0x0750) == 0x06 && Wram(r, 0x075F) == 0x08 && Wram(r, 0x07FB) == 0x00,
          "the flagpole moves on to slot 1-2, which plays 9-2 with hard mode off again");
    const bool next = WaitInLevel(r, 2000);
    std::tie(w, l) = ShownWorldLevel(r);
    Check(next && w == 0x01 && l == 0x02, "whose status bar says WORLD 1-2: tiles " + std::to_string(w) + "-" + std::to_string(l));
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// SMB2U from game select into its first level frames, as EnhancementsCheck's
// heart checks do: Start and A through the title, story and character select.
std::unique_ptr<Rig> Smb2uRig(const fs::path& dir, const Randomizer::Record& rec, uint8_t level) {
    auto r = std::make_unique<Rig>();
    if (!r->Boot(dir)) return nullptr;
    r->save->SwitchMode(r->bus, SaveMode::Randomizer);
    r->save->Records().Put(0, rec);
    r->bus.Write8(0x70000E, 0x00);
    r->cart->DebugLaunchFromGameSelect(0x06, static_cast<uint8_t>(level / 3), static_cast<uint8_t>(level % 3));
    for (int f = 0; f < 3000 && r->smb2LevelFrames < 30; ++f) {
        r->Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    }
    return r->smb2LevelFrames >= 30 ? std::move(r) : nullptr;
}

void CheckSmb2uLevelShuffle() {
    namespace Ram = Games::SMB2U::Ram;
    std::printf("\n-- SMB2U: slot 1-1 plays 3-2, slot 1-2 plays 7-1 --\n");
    const fs::path dir = FreshDir("smas_randomizer_check_smb2u");
    Randomizer::Record rec = Gen(2, Randomizer::LevelShuffle::AnyWorld, 1);
    for (uint16_t i = 0; i < 20; ++i) rec.levelMap[i] = i;
    rec.levelMap[0] = 7;
    rec.levelMap[7] = 0;
    rec.levelMap[1] = 18;
    rec.levelMap[18] = 1;
    auto w8 = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };

    auto r = Smb2uRig(dir, rec, 0);
    Check(r != nullptr, "SMB2U reaches its first level");
    if (!r) return;
    Check(w8(*r, Ram::Level_CurrentLevel) == 7 && w8(*r, Ram::Level_CurrentWorld) == 2 && w8(*r, 0x0629) == 1 &&
              w8(*r, Ram::Player_CheckpointLevel) == 7,
          "slot 1-1 plays 3-2: level, world, level-in-world and checkpoint all 3-2's");

    // Pause, SAVE & CONTINUE: the file records the slot.
    r->cart->Smb2u().DebugPause([](unsigned n) -> uint16_t {
        if (n == 40) return Input::kDown;
        if (n == 46) return Input::kStart;
        return 0;
    });
    Check(r->bus.Read8(0x700010 + 0x11) == 0x00 && r->bus.Read8(0x700010 + 0x12) == 0x00,
          "SAVE & CONTINUE records 1-1, not 3-2");
    Check(w8(*r, Ram::Player_CheckpointLevel) == 7, "and the checkpoint is 3-2's again");

    // A death: the checkpoint brings 3-2 back. Character select and the
    // preview are redrawn while the counters hold 3-2's; at every VBlank of
    // the way back, note the world number the stripe buffer holds for them
    // (the digit tiles are $81-$87).
    std::vector<uint8_t> worldDigits;
    r->cart->Smb2u().DebugSetWaitHook([&](unsigned) {
        const uint8_t digit = r->bus.Read8(0x7E0000u | (Ram::LevelPreview_WorldNumberStripeImage + 0x14));
        if (digit >= 0x81 && digit <= 0x87 &&
            (worldDigits.empty() || worldDigits.back() != digit)) {
            worldDigits.push_back(digit);
        }
    });
    r->bus.Write8(0x7E0000u | Ram::Level_ExitLevelAction, 0x01);
    r->cart->Smb2u().DebugLeaveLevel([](unsigned n) -> uint16_t { return (n % 24) == 1 ? Input::kA : 0; });
    r->cart->Smb2u().DebugSetWaitHook(nullptr);
    Check(w8(*r, Ram::Level_CurrentLevel) == 7 && w8(*r, Ram::Level_CurrentWorld) == 2, "a death restarts 3-2");
    std::string seen;
    for (uint8_t d : worldDigits) seen += " " + std::to_string(d - 0x80);
    Check(!worldDigits.empty() && std::all_of(worldDigits.begin(), worldDigits.end(), [](uint8_t d) { return d == 0x81; }),
          "and the screens on the way back name world 1 (the slot), never 3: world digits seen:" + seen);

    // A clear: on to slot 1-2 (slot coordinates until its preview).
    r->bus.Write8(0x7E0000u | Ram::Level_ExitLevelAction, 0x03);
    r->cart->Smb2u().DebugLeaveLevel([](unsigned n) -> uint16_t { return (n % 24) == 1 ? Input::kA : 0; });
    Check(w8(*r, Ram::Level_CurrentLevel) == 1 && w8(*r, Ram::Level_CurrentWorld) == 0 &&
              w8(*r, Ram::Level_CurrentSublevelOfLevel) == 0,
          "clearing it moves the run to slot 1-2, not to 3-3");

    // Slot 1-2, started directly: 7-1.
    auto r2 = Smb2uRig(dir, rec, 1);
    Check(r2 && w8(*r2, Ram::Level_CurrentLevel) == 18 && w8(*r2, Ram::Level_CurrentWorld) == 6,
          "slot 1-2 plays 7-1 in world 7's graphics");

    // A game over in slot 1-1 (3-2): the continue restarts world 1, not 3.
    auto r3 = Smb2uRig(dir, rec, 0);
    if (r3) {
        r3->bus.Write8(0x7E0000u | Ram::Level_ExitLevelAction, 0x02);
        r3->cart->Smb2u().DebugLeaveLevel(
            [](unsigned n) -> uint16_t { return (n % 24) == 1 ? static_cast<uint16_t>(Input::kStart) : 0; });
        Check(w8(*r3, Ram::Level_CurrentLevel) == 0 && w8(*r3, Ram::Level_CurrentWorld) == 0,
              "a game over continues from world 1 (the slot's), not world 3");
    } else {
        Check(false, "SMB2U reaches its first level (game over run)");
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
}

void CheckSmb3LevelShuffle() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: world 1's 1-1 panel plays 3-1 --\n");
    const fs::path dir = FreshDir("smas_randomizer_check_smb3");
    const auto levels = Randomizer::Levels(3);
    auto indexOf = [&](uint16_t id) {
        for (size_t i = 0; i < levels.size(); ++i) {
            if (levels[i].id == id) return static_cast<uint16_t>(i);
        }
        return static_cast<uint16_t>(0xFFFF);
    };
    const uint16_t oneOne = indexOf(0x0204);   // world 1, row 2, column 4
    const uint16_t threeOne = indexOf(0x2804); // world 3, row 8, column 4
    Check(oneOne != 0xFFFF && threeOne != 0xFFFF, "the catalogue has 1-1 and 3-1 by their map positions");
    Randomizer::Record rec = Gen(3, Randomizer::LevelShuffle::AnyWorld, 1);
    for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
    rec.levelMap[oneOne] = threeOne;
    rec.levelMap[threeOne] = oneOne;

    Rig r;
    if (!r.Boot(dir)) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    // The title: Start until the save buffer is unpacked ($0103), then the map.
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    bool onMap = false;
    for (int f = 0; f < 600 && !onMap; ++f) {
        r.Frame(0);
        onMap = w8(Ram::Overworld_CurrentProcess) == 0x0D;
    }
    Check(onMap, "world 1's map, Mario under control");
    for (uint16_t pad : {Input::kRight, Input::kRight, Input::kUp, Input::kUp}) r.Tap(pad, 20, 4);
    Check(w8(Ram::Overworld_Mario_XPosLo) == 0x40 && w8(Ram::Overworld_Mario_YPosLo) == 0x20, "Mario walks onto 1-1's panel");
    for (int f = 0; f < 400; ++f) r.Frame(f < 4 ? Input::kA : 0);
    const uint32_t previous = w8(Ram::Level_PreviousLevelDataLo) | (w8(Ram::Level_PreviousLevelDataLo + 1) << 8) |
                              (static_cast<uint32_t>(w8(Ram::Level_PreviousLevelDataLo + 2)) << 16);
    char what[160];
    std::snprintf(what, sizeof what, "1-1's panel plays 3-1: level $%06X (3-1 is $259789), tileset %u (water, 6), world %u",
                  previous, w8(Ram::Global_TilesetFromHeader), w8(Ram::Global_CurrentWorld) + 1);
    Check(previous == 0x259789 && w8(Ram::Global_TilesetFromHeader) == 0x06 && w8(Ram::Global_CurrentWorld) == 0x02, what);

    std::error_code ec0;
    fs::remove_all(dir, ec0);

    // A second run, 1-1's panel dealt 3-2, which is then cleared (the level
    // loop's $14, with $0713 clear: not a death). The map gets world 1 back
    // and marks the slot's panel, 1-1's, as cleared.
    const uint16_t threeTwo = indexOf(0x2404);
    rec.levelMap[threeOne] = threeOne;
    rec.levelMap[oneOne] = threeTwo;
    rec.levelMap[threeTwo] = oneOne;
    Rig r2;
    if (!r2.Boot(FreshDir("smas_randomizer_check_smb3b"))) {
        Check(false, "boot");
        return;
    }
    r2.save->SwitchMode(r2.bus, SaveMode::Randomizer);
    r2.save->Records().Put(0, rec);
    r2.bus.Write8(0x70000E, 0x00);
    r2.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
    auto v8 = [&](uint32_t a) { return r2.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    for (int f = 0; f < 2400 && v8(0x0103) == 0; ++f) r2.Frame((f % 40) < 3 ? Input::kStart : 0);
    for (int f = 0; f < 600 && v8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) r2.Frame(0);
    for (uint16_t pad : {Input::kRight, Input::kRight, Input::kUp, Input::kUp}) r2.Tap(pad, 20, 4);
    for (int f = 0; f < 400; ++f) r2.Frame(f < 4 ? Input::kA : 0);
    const bool inThreeTwo = v8(Ram::Global_CurrentWorld) == 0x02 && v8(Ram::Global_TilesetFromHeader) == 0x04;
    // 1-1's bit in the cleared-level bitmap ($7E1D00: screen << 4 | column,
    // bit $80 >> row), clear on the way in.
    const bool clearBefore = (v8(0x1D04) & 0x80) != 0;
    r2.bus.Write8(0x7E0713, 0x00);
    r2.bus.Write8(0x7E0014, 0x01);
    bool back = false;
    for (int f = 0; f < 1500 && !back; ++f) {
        r2.Frame(0);
        back = v8(Ram::Overworld_CurrentProcess) == 0x0D;
    }
    for (int f = 0; f < 120; ++f) r2.Frame(0);
    const uint8_t tile = v8(Ram::Global_CurrentlyProcessedMap16TileLo);
    std::snprintf(what, sizeof what,
                  "1-1's panel dealt 3-2 (%s) and cleared: %s, world %u current (want 1), 1-1's panel now tile $%02X",
                  inThreeTwo ? "entered" : "NOT entered", back ? "back on the map" : "NOT back on the map",
                  v8(Ram::Global_CurrentWorld) + 1, tile);
    Check(inThreeTwo && back && v8(Ram::Global_CurrentWorld) == 0x00 &&
              Games::SMB3::EnhancedSaveMap::IsClearedPanel(tile),
          what);
    Check(!clearBefore && (v8(0x1D04) & 0x80) != 0, "and 1-1's cleared bit went from clear to set");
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
    CheckLevelGenerator();
    const Blank blank = LoadBlank();
    if (!blank.ok) {
        Check(false, "load SMAS_PremadeSaveFileData (import the ROM first)");
    } else {
        CheckSaveModes(blank);
        CheckGameSelect();
        CheckSmb1LevelShuffle();
        CheckSmbllLevelShuffle();
        CheckSmb2uLevelShuffle();
        CheckSmb3LevelShuffle();
    }
    std::printf("\nRANDOMIZER CHECK: %s (%d failure%s)\n", g_failures ? "FAIL" : "PASS", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
