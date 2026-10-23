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
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "Archipelago/SlotData.h"
#include "Assets/AssetStore.h"
#include "Core/APU.h"
#include "Core/Bus.h"
#include "Core/DMA.h"
#include "Core/HDMA.h"
#include "Core/IRQ.h"
#include "Core/Input.h"
#include "Core/PPU.h"
#include "Core/SpcSongProvider.h"
#include "Games/Guest/Guest.h"
#include "Games/SMAS/EnhancedSave.h"
#include "Games/SMAS/ArchipelagoItems.h"
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/PauseCarousel.h"
#include "Games/Common/PlayerCheats.h"
#include "Games/SMAS/SaveData.h"
#include "Games/SMAS/SaveModeOverlay.h"
#include "Games/SMB1/Constants.h"
#include "Games/SMBLL/Constants.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB3/EnhancedSaveMap.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Games/SMB3/LevelEngine.h"
#include "Games/SMB3/SpriteHomes.h"
#include "Randomizer/ApIcon.h"
#include "Randomizer/ArchipelagoRecords.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Characters.h"
#include "Randomizer/CatalogJson.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Generator.h"
#include "Randomizer/Inventory.h"
#include "Randomizer/ItemSprites.h"
#include "Randomizer/Items.h"
#include "Randomizer/PauseCarousel.h"
#include "Randomizer/Record.h"
#include "Randomizer/Rng.h"
#include "Randomizer/Seeds.h"
#include "Randomizer/Settings.h"

namespace {

using Games::SMAS::SaveData;
using Games::SMAS::SaveMode;
using Soup::Input;
namespace fs = std::filesystem;

int g_failures = 0;
std::string g_only; // --only <name>: one test, for development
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

    // Checked locations: per file, kept in their own chunk.
    const uint32_t smb1OneOne = Randomizer::LevelClearLocation(0, 0, 0);
    const uint32_t chest = Randomizer::Smb3ChestLocation(0x040C, 2);
    Check(store.MarkChecked(2, chest) && store.MarkChecked(2, smb1OneOne) && !store.MarkChecked(2, chest),
          "a check marks once");
    Check(store.Checked(2) == std::vector<uint32_t>{smb1OneOne, chest} && store.Checked(1).empty(),
          "a file's checks are sorted and its own");
    Randomizer::Store back;
    back.LoadFileTail(2, store.SaveFileTail(2));
    Check(back.Checked(2) == store.Checked(2) && back.Find(2, 3) && *back.Find(2, 3) == r, "they load back with the records");
    Randomizer::Store onlyChecks;
    onlyChecks.MarkChecked(0, smb1OneOne);
    Randomizer::Store back2;
    back2.LoadFileTail(0, onlyChecks.SaveFileTail(0));
    Check(back2.IsChecked(0, smb1OneOne), "a file with checks and no record (Archipelago mode) keeps them");
    back.Put(2, Randomizer::Generate(3, 1, {0x02, 0x00}, 99));
    Check(back.Checked(2) == std::vector<uint32_t>{smb1OneOne}, "a new SMB3 record drops SMB3's checks, not SMB1's");
    back.Erase(2, 0);
    Check(back.Checked(2).empty(), "and erasing SMB1's file drops its checks, record or not");

    // Item classes (what a location shows until checked): per file, in the
    // 'SCOU' chunk, dropped with the game's checks.
    Randomizer::Store classes;
    classes.SetLocationClass(1, smb1OneOne, Randomizer::ItemClass::Useful);
    classes.SetLocationClass(1, chest, Randomizer::ItemClass::Progression);
    classes.SetLocationClass(1, Randomizer::LevelClearLocation(1, 0, 0), Randomizer::ItemClass::Filler);
    classes.SetLocationClass(1, Randomizer::LevelClearLocation(1, 0, 0), Randomizer::ItemClass::None);
    Randomizer::Store classesBack;
    classesBack.LoadFileTail(1, classes.SaveFileTail(1));
    Check(classesBack.LocationClasses(1) == classes.LocationClasses(1) && classesBack.LocationClasses(1).size() == 2 &&
              classesBack.LocationClass(1, chest) == Randomizer::ItemClass::Progression &&
              classesBack.LocationClass(0, chest) == Randomizer::ItemClass::None,
          "item classes load back per file (None erases)");
    classesBack.Erase(1, 3);
    Check(classesBack.LocationClass(1, chest) == Randomizer::ItemClass::None &&
              classesBack.LocationClass(1, smb1OneOne) == Randomizer::ItemClass::Useful,
          "erasing SMB3's file drops SMB3's item classes, not SMB1's");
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
    Check(Randomizer::SettingsAvailable(0, enemies) && Randomizer::SettingsAvailable(0, anyWorld),
          "SettingsAvailable: SMB1's level shuffle and enemy shuffle both");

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

// --- the enemy shuffle --------------------------------------------------------------

void CheckEnemyShuffle() {
    std::printf("\n-- the enemy shuffle: the generator and PickEnemy (SMB1, The Lost Levels) --\n");
    using Randomizer::EnemyClass;
    Randomizer::GameSettings off;
    off.levels = Randomizer::LevelShuffle::AnyWorld;
    Randomizer::GameSettings on = off;
    on.enemies = Randomizer::EnemyShuffle::OwnGame;
    const auto recOff = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(off), 7);
    const auto recOn = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(on), 7);
    Check(recOff.enemyMap.empty() && recOn.enemyMap.size() == Randomizer::kEnemyMapSize &&
              recOn.enemyMap[5] == Randomizer::kEnemyPoolVersion && (recOn.enemyMap[4] & 1) == 0,
          "enemies off: no enemy map; on: a seed, the flags and the pool version");
    Check(recOff.levelMap == Gen(0, Randomizer::LevelShuffle::AnyWorld, 7).levelMap,
          "with enemies off, the level table is what version 5 made");
    Check(Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(on), 7).enemyMap.size() ==
                  Randomizer::kEnemyMapSize &&
              Randomizer::SettingsAvailable(3, on) && Randomizer::SettingsAvailable(1, on),
          "every game's own enemies can be shuffled (SMB3's since generator v8)");

    // PickEnemy over many entries, as a record made with the first pools
    // (version 1: land and water) picks -- such a record keeps them.
    std::vector<uint16_t> v1 = recOn.enemyMap;
    v1[5] = 1;
    bool classesKept = true, deterministic = true, keptUnchanged = true;
    std::vector<int> landSeen(64, 0), waterSeen(64, 0);
    for (uint32_t key = 0; key < 4000; ++key) {
        const uint8_t goomba = Randomizer::PickEnemy(0, v1, 0x06, key);
        const uint8_t cheep = Randomizer::PickEnemy(0, v1, 0x0A, key);
        classesKept = classesKept && Randomizer::EnemyClassOf(0, goomba) == EnemyClass::Land &&
                      Randomizer::EnemyClassOf(0, cheep) == EnemyClass::Water;
        deterministic = deterministic && goomba == Randomizer::PickEnemy(0, v1, 0x06, key);
        keptUnchanged = keptUnchanged && Randomizer::PickEnemy(0, v1, 0x2D, key) == 0x2D &&
                        Randomizer::PickEnemy(0, v1, 0x11, key) == 0x11 &&
                        Randomizer::PickEnemy(0, v1, 0x0D, key) == 0x0D;
        ++landSeen[goomba];
        ++waterSeen[cheep];
    }
    int landKinds = 0, waterKinds = 0;
    for (int id = 0; id < 64; ++id) {
        landKinds += landSeen[id] > 0;
        waterKinds += waterSeen[id] > 0;
    }
    Check(classesKept && deterministic,
          "pool version 1: a land enemy becomes a land enemy, a water one a water one, the same every time");
    Check(landKinds == 11 && waterKinds == 3,
          "pool version 1: over 4000 entries every one of SMB1's 11 land and 3 water enemies turns up");
    Check(keptUnchanged, "Bowser, Lakitu and the Piranha Plant stay themselves");
    Check(Randomizer::EnemyClassOf(1, 0x04) == EnemyClass::Kept && Randomizer::EnemyClassOf(0, 0x04) == EnemyClass::Land,
          "$04: SMB1's standing Koopa shuffles; The Lost Levels' upside-down Piranha does not");

    Randomizer::GameSettings wet = on;
    wet.waterEnemiesAnywhere = true;
    const auto recWet = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(wet), 7);
    std::vector<uint16_t> wetV1 = recWet.enemyMap;
    wetV1[5] = 1;
    int crossed = 0;
    for (uint32_t key = 0; key < 1000; ++key) {
        crossed += Randomizer::EnemyClassOf(0, Randomizer::PickEnemy(0, wetV1, 0x06, key)) == EnemyClass::Water;
    }
    Check((recWet.enemyMap[4] & 1) != 0 && crossed > 0,
          "pool version 1, water enemies anywhere: a Goomba's entry can roll a Cheep-Cheep");

    // Pool version 2, what new records use: each enemy keeps to its kind.
    using Randomizer::EnemyKind;
    Check(recOn.enemyMap[5] == 2, "new records use pool version 2 (the enemies' kinds)");
    bool subset = true;
    for (uint8_t g = 0; g < Randomizer::kGameCount; ++g) {
        for (int id = 0; id < 0x100; ++id) {
            if (Randomizer::EnemyKindOf(g, static_cast<uint8_t>(id)) != EnemyKind::Kept) {
                subset = subset && Randomizer::EnemyClassOf(g, static_cast<uint8_t>(id)) != EnemyClass::Kept;
            }
        }
    }
    Check(subset, "every enemy version 2 shuffles, version 1 did too");
    {
        // SMB1's own: a Goomba's entry gets a ground enemy, a Paratroopa's a
        // flier, a Cheep-Cheep's a swimmer, and the Hammer Bro, SMB1's only
        // tall enemy, stays; with water enemies anywhere only ground and
        // swimming enemies trade.
        bool kinds = true, bro = true, dryWet = false, fliersApart = true;
        std::set<uint8_t> grounds;
        for (uint32_t key = 0; key < 4000; ++key) {
            const uint8_t goomba = Randomizer::PickEnemy(0, recOn.enemyMap, 0x06, key);
            grounds.insert(goomba);
            kinds = kinds && Randomizer::EnemyKindOf(0, goomba) == EnemyKind::Ground &&
                    Randomizer::EnemyKindOf(0, Randomizer::PickEnemy(0, recOn.enemyMap, 0x0F, key)) == EnemyKind::Flier &&
                    Randomizer::EnemyKindOf(0, Randomizer::PickEnemy(0, recOn.enemyMap, 0x0A, key)) == EnemyKind::Swimmer;
            bro = bro && Randomizer::PickEnemy(0, recOn.enemyMap, 0x05, key) == 0x05;
            const EnemyKind wetGoomba = Randomizer::EnemyKindOf(0, Randomizer::PickEnemy(0, recWet.enemyMap, 0x06, key));
            dryWet = dryWet || wetGoomba == EnemyKind::Swimmer;
            fliersApart = fliersApart && Randomizer::EnemyKindOf(0, Randomizer::PickEnemy(0, recWet.enemyMap, 0x0F, key)) ==
                                             EnemyKind::Flier;
        }
        Check(kinds && grounds.size() == 7, "SMB1: a Goomba's entry gets one of its 7 ground enemies, a Paratroopa's a "
                                            "flier, a Cheep-Cheep's a swimmer (" + std::to_string(grounds.size()) +
                                                " ground enemies seen)");
        Check(bro, "SMB1's Hammer Bro, its only tall enemy, stays a Hammer Bro");
        Check(dryWet && fliersApart, "water enemies anywhere: a Goomba's entry can roll a swimmer; a flier's stays a flier");
    }
    {
        // Every game's enemies, from SMB3's lists: each pick is its entry's
        // kind, whichever game it comes from, and every game turns up.
        Randomizer::GameSettings all = on;
        all.enemies = Randomizer::EnemyShuffle::AllGames;
        const auto rec3 = Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 7);
        bool kindKept = true;
        uint8_t games = 0;
        for (int id = 0; id < 0x100; ++id) {
            const EnemyKind kind = Randomizer::EnemyKindOf(3, static_cast<uint8_t>(id));
            if (kind == EnemyKind::Kept) continue;
            for (uint32_t key = 0; key < 200; ++key) {
                const auto pick = Randomizer::PickEnemyAcross(3, rec3.enemyMap, static_cast<uint8_t>(id), key);
                kindKept = kindKept && Randomizer::EnemyKindOf(pick.game, pick.id) == kind;
                games = static_cast<uint8_t>(games | (1u << pick.game));
            }
        }
        Check(kindKept && games == 0x0F,
              "enemies from all games, in SMB3's lists: every pick is its entry's kind, from all four games");
    }

    // SMB2U's progression sprites -- the Trouters above all, which some
    // waterfalls can only be crossed on -- are never shuffled and never
    // shuffled in, with any enemy option.
    const auto progression = Randomizer::ProgressionEnemies(2);
    bool trouterListed = false, kept = true, neverPicked = true;
    for (uint8_t id : progression) trouterListed = trouterListed || id == 0x13;
    for (int mode = 0; mode < 3; ++mode) {
        Randomizer::GameSettings st;
        st.enemies = mode == 0 ? Randomizer::EnemyShuffle::OwnGame : Randomizer::EnemyShuffle::AllGames;
        st.waterEnemiesAnywhere = mode == 2;
        const auto rec2 = Randomizer::Generate(2, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(st), 11);
        for (uint32_t key = 0; key < 3000; ++key) {
            for (uint8_t id : progression) {
                const auto pick = Randomizer::PickEnemyAcross(2, rec2.enemyMap, id, key);
                kept = kept && pick.game == 2 && pick.id == id;
            }
            // A Shy Guy's entry never becomes one of them.
            const auto pick = Randomizer::PickEnemyAcross(2, rec2.enemyMap, 0x01, key);
            for (uint8_t id : progression) neverPicked = neverPicked && !(pick.game == 2 && pick.id == id);
        }
    }
    Check(trouterListed && kept, "SMB2U: Trouters, Albatosses, Pidgit, Autobomb, Birdo and her eggs, the log and the carpet "
                                 "stay themselves with every enemy option");
    Check(neverPicked, "and none of them is ever another entry's pick");
}

// R4 unit 6: the characters -- the setting, the seed's per-slot picks, who
// plays a slot, and the power-up profiles.
void CheckCharacters() {
    using Randomizer::Character;
    std::printf("\n-- R4 unit 6: characters (settings, the Mario randomizer's map, profiles) --\n");
    Randomizer::GameSettings as;
    as.playAs = 1 + static_cast<uint8_t>(Character::Smb3Luigi);
    as.lostLevelsWorlds = Randomizer::LostLevelsWorlds::NineThenAToD;
    Randomizer::GameSettings back;
    const auto blob = Randomizer::EncodeSettings(as);
    Check(Randomizer::DecodeSettings(2, blob, back) && back == as, "\"always play as\" survives its encoding");
    Randomizer::GameSettings plain;
    Check(Randomizer::EncodeSettings(plain)[2] == 0, "without it, the settings bytes are what they were");
    std::vector<uint8_t> bad = blob;
    bad[2] = static_cast<uint8_t>((bad[2] & 0x03) | (11 << 2));
    Check(!Randomizer::DecodeSettings(2, bad, back), "a character number past the roster is refused");

    Check(Randomizer::CharacterFor(0, Randomizer::Persona::Peach) == Character::Smb1Mario &&
              Randomizer::CharacterFor(2, Randomizer::Persona::Peach) == Character::Smb2Peach &&
              Randomizer::CharacterFor(1, Randomizer::Persona::Luigi) == Character::SmbllLuigi &&
              Randomizer::CharactersOf(2).size() == 4 && Randomizer::CharactersOf(3).size() == 2,
          "each game's characters, and Toad and Peach as Mario where there is no Toad or Peach");

    // The Mario randomizer's map: every slot a character of its content's
    // own game, the same for the same seed; off, no map and the same tables.
    Randomizer::GameSettings mixed[Randomizer::kGameCount];
    for (auto& g : mixed) g.levels = Randomizer::LevelShuffle::OtherGames;
    const auto offRun = Randomizer::GenerateRun(Randomizer::EncodeRunSettings(0x0F, mixed), 9);
    for (auto& g : mixed) g.randomCharacter = true;
    const auto onRun = Randomizer::GenerateRun(Randomizer::EncodeRunSettings(0x0F, mixed), 9);
    const auto again = Randomizer::GenerateRun(Randomizer::EncodeRunSettings(0x0F, mixed), 9);
    bool sized = onRun.size() == 4, ownGame = true, offEmpty = true;
    int foreign = 0, luigis = 0;
    std::set<uint8_t> cast;
    for (size_t k = 0; k < onRun.size() && sized; ++k) {
        const Randomizer::Record& r = onRun[k];
        sized = r.characterMap.size() == Randomizer::Levels(r.game).size();
        offEmpty = offEmpty && offRun[k].characterMap.empty();
        for (size_t i = 0; i < r.characterMap.size() && sized; ++i) {
            const uint16_t entry = r.levelMap.empty() ? static_cast<uint16_t>(i) : r.levelMap[i];
            const uint8_t content = Randomizer::IsForeignContent(entry) ? Randomizer::ForeignContentGame(entry) : r.game;
            const Character c = static_cast<Character>(r.characterMap[i]);
            ownGame = ownGame && Randomizer::CharacterGame(c) == content &&
                      Randomizer::SlotCharacter(r, i, content) == c;
            foreign += Randomizer::IsForeignContent(entry);
            luigis += Randomizer::CharacterPersona(c) == Randomizer::Persona::Luigi;
            cast.insert(r.characterMap[i]);
        }
    }
    Check(sized && ownGame && offEmpty && foreign > 0,
          "the Mario randomizer gives every slot a character of its level's own game (" + std::to_string(foreign) +
              " levels from other games among them); off, no map");
    Check(cast.size() == Randomizer::kCharacterCount && luigis > 0, "all " + std::to_string(cast.size()) +
                                                                           " characters turn up across a four-game run");
    bool same = again.size() == onRun.size();
    for (size_t k = 0; k < onRun.size() && same; ++k) same = again[k].characterMap == onRun[k].characterMap;
    Check(same, "the same seed deals the same characters");

    // Without the randomizer: the settings' character, as each game's own.
    Randomizer::GameSettings luigi[Randomizer::kGameCount];
    for (auto& g : luigi) g.playAs = 1 + static_cast<uint8_t>(Character::Smb3Luigi);
    const auto luigiRun = Randomizer::GenerateRun(Randomizer::EncodeRunSettings(0x0F, luigi), 9);
    Randomizer::GameSettings peach[Randomizer::kGameCount];
    for (auto& g : peach) g.playAs = 1 + static_cast<uint8_t>(Character::Smb2Peach);
    const auto peachRun = Randomizer::GenerateRun(Randomizer::EncodeRunSettings(0x0F, peach), 9);
    Check(luigiRun.size() == 4 && Randomizer::SlotCharacter(luigiRun[0], 0, 0) == Character::Smb1Luigi &&
              Randomizer::SlotCharacter(luigiRun[0], 0, 2) == Character::Smb2Luigi &&
              Randomizer::SlotCharacter(luigiRun[3], 0, 3) == Character::Smb3Luigi &&
              Randomizer::SlotCharacter(peachRun[0], 0, 0) == Character::Smb1Mario &&
              Randomizer::SlotCharacter(peachRun[2], 3, 2) == Character::Smb2Peach &&
              Randomizer::SlotCharacter(offRun[1], 0, 1) == Character::SmbllMario,
          "always SMB3 Luigi plays each game's Luigi; always Peach, SMB2's Peach and Mario elsewhere; else Mario");

    // Profiles: a character's power-up, in his game's record, kept with it.
    Randomizer::Store store;
    for (const auto& r : offRun) store.Put(0, r);
    store.ClearDirty();
    const bool set = store.SetPowerUp(0, Character::Smb1Luigi, 2) && store.SetPowerUp(0, Character::Smb3Mario, 4);
    const bool dirty = store.Dirty();
    Randomizer::Store loaded;
    loaded.LoadFileTail(0, store.SaveFileTail(0));
    Check(set && dirty && loaded.PowerUp(0, Character::Smb1Luigi) == 2 && loaded.PowerUp(0, Character::Smb3Mario) == 4 &&
              loaded.PowerUp(0, Character::Smb1Mario) == 0 && !store.SetPowerUp(1, Character::Smb1Mario, 1),
          "profiles: SMB1 Luigi's fire and SMB3 Mario's power-up are kept with their games' records; others small; "
          "a file with no record has none");
}

// The pixels of this frame's tagged, on-screen OAM entries that their guest
// banks draw differently from VRAM (PPU::DebugGuestPixelsDiffer): whether
// GuGFX changes the picture, without rendering the frame twice (SMB3's
// raster IRQ runs inside RenderFrame, so a second render is not the same).
int GuestPixelsDiffer(const Soup::PPU& ppu) {
    int differ = 0;
    const uint8_t* oam = ppu.DebugOAM();
    for (int e = 0; e < 128; ++e) {
        if (ppu.ObjGuestTags()[static_cast<size_t>(e)] != 0 && oam[e * 4 + 1] < 224) {
            differ += ppu.DebugGuestPixelsDiffer(e);
        }
    }
    return differ;
}

// Both pictures of this frame, with the guest banks and from VRAM, for a
// look (--shots only). Each render runs the game's raster IRQ again, so for
// SMB3 only the first picture is this frame as the app shows it.
void GuestShots(Soup::PPU& ppu, Soup::Bus& bus, Soup::HDMA& hdma, Soup::IRQ& irq, const std::string& name) {
    if (g_shotDir.empty()) return;
    const std::array<uint8_t, 128> tags = ppu.ObjGuestTags();
    fs::create_directories(g_shotDir);
    for (int which = 0; which < 2; ++which) {
        std::vector<uint32_t> fb(256 * 224);
        if (which == 1) ppu.ClearObjGuestTags();
        ppu.RenderFrame(fb.data(), bus, hdma, irq);
        const fs::path path = fs::path(g_shotDir) / (name + (which == 0 ? ".ppm" : "_vram.ppm"));
        if (std::FILE* out = std::fopen(path.string().c_str(), "wb")) {
            std::fprintf(out, "P6\n256 224\n255\n");
            for (uint32_t px : fb) {
                const unsigned char rgb[3] = {static_cast<unsigned char>(px), static_cast<unsigned char>(px >> 8),
                                              static_cast<unsigned char>(px >> 16)};
                std::fwrite(rgb, 1, 3, out);
            }
            std::fclose(out);
        }
    }
    ppu.SetObjGuestTags(tags);
}

// --- GuGFX in the PPU ----------------------------------------------------------------

void CheckGuGfxPpu() {
    std::printf("\n-- GuGFX: a sprite drawn from a guest bank (Soup::PPU) --\n");
    Soup::Bus bus;
    Soup::PPU ppu;
    Soup::IRQ irq;
    Soup::HDMA hdma;
    ppu.AttachToBus(bus);
    irq.AttachToBus(bus);
    hdma.AttachToBus(bus);
    bus.Write8(0x2100, 0x0F); // full brightness
    bus.Write8(0x2101, 0x00); // OBJ 8x8/16x16, name base $0000
    bus.Write8(0x212C, 0x10); // OBJ on the main screen
    // Tile 1 (VRAM word $0010): every pixel colour 1.
    bus.Write8(0x2115, 0x80);
    bus.Write8(0x2116, 0x10);
    bus.Write8(0x2117, 0x00);
    for (int row = 0; row < 8; ++row) {
        bus.Write8(0x2118, 0xFF); // plane 0
        bus.Write8(0x2119, 0x00); // plane 1
    }
    for (int row = 0; row < 8; ++row) {
        bus.Write8(0x2118, 0x00); // planes 2-3
        bus.Write8(0x2119, 0x00);
    }
    // OBJ colour 1 of palette 0 (CGRAM $81): red. Colour 2 ($82): blue.
    bus.Write8(0x2121, 0x81);
    bus.Write8(0x2122, 0x1F);
    bus.Write8(0x2122, 0x00);
    bus.Write8(0x2122, 0x00);
    bus.Write8(0x2122, 0x7C);
    // OAM entry 0 at (40, 40), tile 1, palette 0; every other entry off screen.
    bus.Write8(0x2102, 0x00);
    bus.Write8(0x2103, 0x00);
    for (int i = 0; i < 128; ++i) {
        bus.Write8(0x2104, i == 0 ? 40 : 0x00);
        bus.Write8(0x2104, i == 0 ? 40 : 0xF0);
        bus.Write8(0x2104, i == 0 ? 0x01 : 0x00);
        bus.Write8(0x2104, 0x00);
    }
    for (int i = 0; i < 32; ++i) bus.Write8(0x2104, 0x00);

    std::vector<uint32_t> before(256 * 224), plain(256 * 224), guest(256 * 224), noBank(256 * 224), noColors(256 * 224);
    auto render = [&](std::vector<uint32_t>& fb) { ppu.RenderFrame(fb.data(), bus, hdma, irq); };
    render(before);
    // A guest bank whose tile 1 is colour 2 everywhere, with its own colours:
    // colour 2 of palette 0 green.
    std::vector<uint8_t> vram(ppu.DebugVRAM(), ppu.DebugVRAM() + 0x10000);
    for (int row = 0; row < 8; ++row) {
        vram[0x20 + row * 2] = 0x00;
        vram[0x20 + row * 2 + 1] = 0xFF;
    }
    std::vector<uint8_t> colors(ppu.DebugCGRAM() + 0x100, ppu.DebugCGRAM() + 0x200);
    colors[4] = 0xE0;
    colors[5] = 0x03;
    ppu.SetGuestBank(3, vram.data(), colors.data());
    render(plain);
    std::array<uint8_t, 128> tags{};
    tags[0] = 3;
    ppu.SetObjGuestTags(tags);
    render(guest);
    ppu.SetGuestBank(4, vram.data(), nullptr);
    tags[0] = 4;
    ppu.SetObjGuestTags(tags);
    render(noColors);
    tags[0] = 9; // a bank never set up
    ppu.SetObjGuestTags(tags);
    render(noBank);
    ppu.ClearObjGuestTags();

    const uint32_t at = 44 * 256 + 44; // inside the sprite (it shows a line lower than its Y)
    auto rgb = [](uint32_t px) { return px & 0x00FFFFFFu; };
    Check(before == plain, "a guest bank set up but no sprite tagged: the frame is unchanged");
    Check(rgb(before[at]) == 0x0000F8 || rgb(before[at]) == 0x0000FF,
          "untagged, the sprite draws VRAM's tile in CGRAM's red");
    Check((rgb(guest[at]) & 0x00FF00) != 0 && (rgb(guest[at]) & 0x0000FF) == 0,
          "tagged, it draws the bank's tile in the bank's own green");
    Check((rgb(noColors[at]) & 0xFF0000) != 0 && (rgb(noColors[at]) & 0x00FF00) == 0,
          "a bank without colours: the bank's tile (colour 2) in CGRAM's blue");
    Check(noBank == before, "a tag naming a bank that was never set up draws from VRAM");

    // A guest object over OAM entry 0: behind it by default, in front of it
    // at its rank (GuestObj::before, a guest player standing in for a game's
    // own), behind it again at a later entry's.
    Soup::PPU::GuestObj o;
    o.x = 40;
    o.y = 40;
    o.tile = 0x01;
    o.attr = 0x00;
    o.bank = 3;
    o.obsel = 0x00;
    std::vector<uint32_t> behind(256 * 224), front(256 * 224), later(256 * 224);
    ppu.SetGuestObjs({o});
    render(behind);
    o.before = 0;
    ppu.SetGuestObjs({o});
    render(front);
    o.before = 1;
    ppu.SetGuestObjs({o});
    render(later);
    ppu.ClearGuestObjs();
    Check(rgb(behind[at]) == rgb(before[at]) && (rgb(front[at]) & 0x00FF00) != 0 && rgb(later[at]) == rgb(before[at]),
          "a guest object is behind OAM by default, in front of entry 0 at its rank, behind it at entry 1's");

    // OBJ tints (AP1.2b: a check that is a sprite): entry 0's colour 1 in
    // tint 1's green; a mask without colour 1, or a tint on another entry,
    // changes nothing; cleared, the frame is as before.
    ppu.SetBgTintColor(1, 0x00FF00);
    std::vector<uint32_t> tinted(256 * 224), otherColour(256 * 224), otherEntry(256 * 224), cleared(256 * 224);
    std::array<Soup::PPU::ObjTint, 128> tints{};
    tints[0] = {1, 0x0002};
    ppu.SetObjTints(tints);
    render(tinted);
    tints[0] = {1, 0x0004};
    ppu.SetObjTints(tints);
    render(otherColour);
    tints[0] = {};
    tints[1] = {1, 0xFFFF};
    ppu.SetObjTints(tints);
    render(otherEntry);
    ppu.ClearObjTints();
    render(cleared);
    Check((rgb(tinted[at]) >> 8 & 0xFF) > (rgb(tinted[at]) & 0xFF) && otherColour == before && otherEntry == before &&
              cleared == before,
          "OBJ tints: entry 0's colour 1 turns green; a mask without it, another entry's tint, or none changes nothing");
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

void CheckArchipelagoSlots(const Blank& blank) {
    std::printf("\n-- SaveData: an Archipelago save set per slot name --\n");
    const fs::path dir = FreshDir("smas_randomizer_check_apslots");
    SaveData save(dir);
    save.SetBlankFileStripe(blank.stripe);
    save.SetMode(SaveMode::Archipelago);
    save.SetArchipelagoSlot("Mario Fan");
    Soup::Bus bus;
    save.LoadInto(bus);
    // Slot "Mario Fan": file 1 saved, a check and a top score.
    bus.Write8(0x700010, 0x03);
    bus.Write8(0x701FE0, 0x05);
    save.Records().MarkChecked(0, Randomizer::LevelClearLocation(0, 0, 0));
    save.SaveFrom(bus);
    const fs::path fan = dir / SaveData::ArchipelagoSlotDirectory("Mario Fan");
    Check(fs::exists(fan / "file1ap.sav") && fs::exists(fan / "globalap.sav") && fs::exists(fan / "file1exap.sav") &&
              !fs::exists(dir / "ap" / "file1ap.sav"),
          "slot \"Mario Fan\" saves into its own folder, " + SaveData::ArchipelagoSlotDirectory("Mario Fan").generic_string() +
              ", not Save/ap/");
    // Another slot: a fresh set.
    save.SwitchArchipelagoSlot(bus, "Luigi Fan");
    Check(std::equal(blank.stripe.begin(), blank.stripe.end(), bus.SRAMData() + 0x10) && bus.Read8(0x701FE0) == 0 &&
              save.Records().Checked(0).empty(),
          "switching to slot \"Luigi Fan\" loads a fresh set: file 1 NEW, no top score, no checks");
    bus.Write8(0x700010, 0x06);
    save.SaveFrom(bus);
    // And back.
    save.SwitchArchipelagoSlot(bus, "Mario Fan");
    Check(bus.Read8(0x700010) == 0x03 && bus.Read8(0x701FE0) == 0x05 &&
              save.Records().IsChecked(0, Randomizer::LevelClearLocation(0, 0, 0)),
          "switching back brings \"Mario Fan\"'s file, top score and checks back");
    Check(SaveData::ArchipelagoSlotDirectory("a/b") != SaveData::ArchipelagoSlotDirectory("a_b"),
          "names that tidy to the same folder text still get their own folders");
    // Without a slot the set is Save/ap/'s; outside Archipelago mode a slot
    // change only waits for the next switch.
    save.SwitchArchipelagoSlot(bus, "");
    save.SaveFrom(bus);
    Check(!fs::exists(dir / "ap" / "file1ap.sav") && bus.Read8(0x700010) != 0x03, "no slot: the unnamed set in Save/ap/, still NEW");
    save.SwitchMode(bus, SaveMode::Normal);
    save.SwitchArchipelagoSlot(bus, "Luigi Fan");
    save.SwitchMode(bus, SaveMode::Archipelago);
    Check(bus.Read8(0x700010) == 0x06, "a slot set in Normal mode is the one Archipelago mode then loads");
    std::error_code ec;
    fs::remove_all(dir, ec);
}

void CheckSaveModes(const Blank& blank) {
    std::printf("\n-- SaveData: three modes, Normal untouched --\n");
    const fs::path dir = FreshDir("smas_randomizer_check");

    // A Normal set with something in every byte: random stripes, a valid
    // global header with a top score, one EX file.
    Randomizer::Rng rng(99);
    std::vector<std::vector<uint8_t>> normalFiles;
    const char* names[] = {"normal/file1.sav", "normal/file2.sav", "normal/file3.sav",
                           "normal/file4.sav", "global.sav",       "normal/file2ex.sav"};
    const size_t sizes[] = {0x120, 0x120, 0x120, 0x120, 0x10 + 0x12 + 0x20, 0x100};
    fs::create_directories(dir / "normal");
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
    Check(!fs::exists(dir / "randomizer" / "file1rand.sav"), "no file is written just for switching");

    // Play a little: file 2 saved, a top score, a record in file 3.
    bus.Write8(0x700010 + 0x120 + 0x00, 0x04);
    bus.Write8(0x701FE0, 0x07);
    bus.Write8(0x70000E, 0x01);
    const Randomizer::Record record = Randomizer::Generate(3, 1, {0x00, 0x00}, 555);
    save.Records().Put(2, record);
    Check(save.RecordsDirty(), "a new record marks the save dirty");
    save.SaveFrom(bus);
    Check(!save.RecordsDirty(), "saving clears it");
    const fs::path rand = dir / "randomizer";
    Check(fs::exists(rand / "file2rand.sav") && !fs::exists(rand / "file1rand.sav"),
          "Randomizer: randomizer/file2rand.sav is written once it differs from NEW; file1rand.sav still is not");
    Check(fs::exists(rand / "globalrand.sav") && fs::file_size(rand / "globalrand.sav") == 0x24,
          "globalrand.sav holds the mode's $24 header bytes");
    Check(fs::exists(rand / "file3exrand.sav") && fs::file_size(rand / "file3exrand.sav") > 0x100,
          "file3exrand.sav carries the record after the 256-byte EX block");
    Check(ReadAll(dir / "global.sav") == normalFiles[4], "global.sav still holds Normal's bytes, not Randomizer's");

    // Look at Archipelago and come back through it to Normal.
    save.SwitchMode(bus, SaveMode::Archipelago);
    Check(save.Records().PresenceMask() == 0, "Archipelago has none of Randomizer's records");
    save.SwitchMode(bus, SaveMode::Normal);
    bool apFiles = false;
    for (const auto& entry : fs::recursive_directory_iterator(dir)) {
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

// Saves from before 2026-10-02 sat directly in Save/; the first load moves
// each into its mode's folder, and never over a file already there.
void CheckFlatSaveMigration(const Blank& blank) {
    std::printf("\n-- SaveData: the flat layout moves into the mode folders --\n");
    const fs::path dir = FreshDir("smas_randomizer_check_flat");
    struct Legacy {
        const char* name;
        const char* folder; // "" for files that stay at the top
        uint8_t fill;
    };
    const Legacy legacy[] = {
        {"file1.sav", "normal", 0x11},          {"file3ex.sav", "normal", 0x12},
        {"file2rand.sav", "randomizer", 0x21},  {"file2exrand.sav", "randomizer", 0x22},
        {"globalrand.sav", "randomizer", 0x23}, {"file1ap.sav", "ap", 0x31},
        {"globalap.sav", "ap", 0x32},           {"global.sav", "", 0x41},
    };
    for (const Legacy& f : legacy) WriteAll(dir / f.name, std::vector<uint8_t>(f.name[0] == 'g' ? 0x24 : 0x120, f.fill));
    // file4.sav is already in its folder: the flat copy must not replace it.
    fs::create_directories(dir / "normal");
    WriteAll(dir / "normal" / "file4.sav", std::vector<uint8_t>(0x120, 0x51));
    WriteAll(dir / "file4.sav", std::vector<uint8_t>(0x120, 0x52));

    SaveData save(dir);
    save.SetBlankFileStripe(blank.stripe);
    Soup::Bus bus;
    save.LoadInto(bus);
    bool moved = true;
    for (const Legacy& f : legacy) {
        const fs::path to = *f.folder ? dir / f.folder / f.name : dir / f.name;
        const std::vector<uint8_t> bytes = ReadAll(to);
        moved = moved && !bytes.empty() && bytes[0] == f.fill && (!*f.folder || !fs::exists(dir / f.name));
    }
    Check(moved, "every flat Normal, Randomizer and Archipelago file is in its folder, global.sav stays at the top");
    Check(ReadAll(dir / "normal" / "file4.sav")[0] == 0x51 && ReadAll(dir / "file4.sav")[0] == 0x52,
          "a flat file whose place is taken is left where it was");
    Check(bus.Read8(0x700010) == 0x11, "Normal loads file 1 from normal/file1.sav");
    save.SwitchMode(bus, SaveMode::Randomizer);
    Check(bus.Read8(0x700010 + 0x120) == 0x21, "Randomizer loads file 2 from randomizer/file2rand.sav");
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

    // Each of `game`'s characters' profile power-up, for its options.
    std::array<uint8_t, 4> PowerUps(uint8_t game) {
        std::array<uint8_t, 4> out{};
        for (Randomizer::Character c : Randomizer::CharactersOf(game)) {
            out[Randomizer::CharacterIndex(c)] = save->Records().PowerUp(bus.Read8(0x70000E) & 3, c);
        }
        return out;
    }
    // The running file's "always play as" character, as UI::ActivePlayAs.
    int8_t PlayAs() {
        if (save->Mode() == SaveMode::Normal || bus.Read8(0x701FF2) != 0) return -1;
        for (int g = 0; g < Randomizer::kGameCount; ++g) {
            const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, g);
            const auto st = rec ? rec->DecodedSettings() : std::nullopt;
            if (st && st->playAs != 0) return static_cast<int8_t>(st->playAs - 1);
        }
        return -1;
    }
    // Every character's profile power-up, for a slot's guest (R6.4).
    std::array<uint8_t, 10> GuestPowerUps() {
        std::array<uint8_t, 10> out{};
        for (int c = 0; c < Randomizer::kCharacterCount; ++c) {
            out[static_cast<size_t>(c)] = save->Records().PowerUp(bus.Read8(0x70000E) & 3, static_cast<Randomizer::Character>(c));
        }
        return out;
    }
    std::vector<Games::SMAS::Cartridge::DetourPlayer> profileReports; // every report kept, in order
    // "Always play as" (R6.4), as UI::ActiveGuestPlayer: any of the running
    // file's records names the character; in `game`'s levels he is its guest
    // when he is another game's, with his profile's power-up. A test's own
    // guest (`forced` >= 0) wins.
    void GuestFromRecords(uint8_t game, int8_t forced, uint8_t forcedPowerUp, int8_t& guest, uint8_t& powerUp) {
        guest = forced;
        powerUp = forcedPowerUp;
        if (forced >= 0 || save->Mode() == SaveMode::Normal || bus.Read8(0x701FF2) != 0) return;
        const int file = bus.Read8(0x70000E) & 3;
        for (int g = 0; g < Randomizer::kGameCount; ++g) {
            const Randomizer::Record* rec = save->Records().Find(file, g);
            if (!rec || !rec->DecodedSettings() || rec->DecodedSettings()->playAs == 0) continue;
            if (const auto c = Randomizer::GuestPlayer(*rec, game)) {
                guest = static_cast<int8_t>(*c);
                powerUp = save->Records().PowerUp(file, *c);
            }
            return;
        }
    }

    // As UI::ActiveUnlocks and ApplyGameOptions: in Archipelago mode, the
    // running file's received items as each game's caps.
    Randomizer::GameItemOptions Items(uint8_t game) {
        if (save->Mode() != SaveMode::Archipelago || bus.Read8(0x701FF2) != 0) return {};
        return Randomizer::ItemOptionsFor(
            Randomizer::UnlocksFrom(save->Records().ArchipelagoItems(bus.Read8(0x70000E) & 3)), game);
    }
    // And the access (UI::ActiveAccessMode): per slot, and SMB3's worlds.
    std::vector<bool> Access(uint8_t game, bool worlds = false) {
        if (save->Mode() != SaveMode::Archipelago || bus.Read8(0x701FF2) != 0) return {};
        const int file = bus.Read8(0x70000E) & 3;
        const auto& link = save->Records().Archipelago(file);
        if (!link) return {}; // a file not tied to a multiworld: nothing gated
        const auto mode = static_cast<Randomizer::AccessMode>(link->access);
        const Randomizer::Unlocks u = Randomizer::UnlocksFrom(save->Records().ArchipelagoItems(file));
        return worlds ? Randomizer::WorldAccess(u, game, mode) : Randomizer::SlotAccess(u, game, mode);
    }

    void Frame(uint16_t pad) {
        input.DebugSetState(0, pad);
        input.DebugSetState(1, 0);
        Games::SMAS::Boot::Options shell;
        shell.saveModeSwitcher = switcher;
        shell.saveMode = static_cast<uint8_t>(save->Mode());
        shell.randomizerRecordMask = save->Records().PresenceMask();
        // As UI::ApplyGameOptions: the Archipelago starts the app has to answer.
        shell.archipelagoAskMask = Randomizer::ArchipelagoStartsToAsk(save->Records(), apRoomSeed);
        if (save->Mode() == SaveMode::Archipelago) Games::SMAS::ArchipelagoAccessFor(save->Records(), shell);
        // As UI::ApplyGameOptions: Archipelago mode's files always use Enhanced
        // Save, so game select offers SMB1's and SMB2's levels.
        shell.enhancedSaveSmb1 = shell.enhancedSaveSmb2 = save->Mode() == SaveMode::Archipelago;
        shell.campaigns = campaigns; // (a pack's campaigns, as UI::ApplyGameOptions in Custom mode)
        cart->Shell().SetOptions(shell);
        // What UI::ActiveLevelMap hands SMB1: the running file's record, never
        // during an attract demo.
        Games::SMB1::Game::Options smb1;
        auto pendingStar = [&](uint8_t g) { // as UI::PendingStar
            return bus.Read8(0x701FF2) == 0 &&
                   save->Records().InventoryCount(bus.Read8(0x70000E) & 3, Randomizer::InventoryPendingKind(g, Randomizer::kInventoryStarman)) > 0;
        };
        smb1.pendingStar = pendingStar(0);
        smb1.enhancedSave = true;
        if (save->Mode() != SaveMode::Normal && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 0)) {
                smb1.levelMap = rec->levelMap;
                smb1.enemyMap = rec->enemyMap;
                // And its characters, as UI::ActiveCharacters (R4 unit 6).
                smb1.characterProfiles = true;
                smb1.slotCharacters = Randomizer::SlotCharacters(*rec);
                smb1.powerUps = PowerUps(0);
                smb1.slotGuests = Randomizer::SlotGuests(*rec);
                smb1.guestPowerUps = GuestPowerUps();
            }
        }
        if (!smb1Slots.empty()) {
            smb1.characterProfiles = true;
            smb1.slotCharacters = smb1Slots;
        }
        smb1.reportChecks = reportChecks;
        smb1.itemClasses = itemClasses;
        GuestFromRecords(0, smb1GuestPlayer, smb1GuestPowerUp, smb1.guestPlayer, smb1.guestPlayerPowerUp);
        smb1.playAs = PlayAs();
        smb1.powerUpCap = Items(0).powerUpCap;
        smb1.starTime = Items(0).starTime;
        smb1.slotAccess = Access(0);
        smb1.campaign = campaigns[0];
        cart->Smb1().SetOptions(smb1);
        Games::SMBLL::Game::Options smbll;
        smbll.pendingStar = pendingStar(1);
        if (save->Mode() != SaveMode::Normal && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 1)) {
                smbll.levelMap = rec->levelMap;
                smbll.enemyMap = rec->enemyMap;
                smbll.characterProfiles = true;
                smbll.slotCharacters = Randomizer::SlotCharacters(*rec);
                smbll.powerUps = PowerUps(1);
                smbll.slotGuests = Randomizer::SlotGuests(*rec);
                smbll.guestPowerUps = GuestPowerUps();
                if (const auto st = rec->DecodedSettings(); st && rec->settingsVersion >= 2) {
                    smbll.worldsPlayed = static_cast<int8_t>(st->lostLevelsWorlds);
                }
            }
        }
        smbll.reportChecks = reportChecks;
        smbll.itemClasses = itemClasses;
        GuestFromRecords(1, smbllGuestPlayer, smbllGuestPowerUp, smbll.guestPlayer, smbll.guestPlayerPowerUp);
        smbll.playAs = PlayAs();
        smbll.powerUpCap = Items(1).powerUpCap;
        smbll.starTime = Items(1).starTime;
        smbll.slotAccess = Access(1);
        cart->Smbll().SetOptions(smbll);
        Games::SMB2U::Game::Options smb2;
        smb2.bonusWager = bonusWager || save->Mode() == SaveMode::Archipelago; // as UI::ApplyGameOptions
        if (save->Mode() != SaveMode::Normal && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 2)) {
                smb2.levelMap = rec->levelMap;
                smb2.enemyMap = rec->enemyMap;
                smb2.slotCharacters = Randomizer::SlotCharacters(*rec);
                smb2.slotGuests = Randomizer::SlotGuests(*rec);
                smb2.guestPowerUps = GuestPowerUps();
            }
        }
        smb2.reportChecks = reportChecks;
        smb2.itemClasses = itemClasses;
        if (smb2Character >= 0) smb2.slotCharacters.assign(20, static_cast<uint8_t>(smb2Character));
        smb2.selectable = smb2Selectable;
        smb2.selectWanted = smb2SelectWanted;
        GuestFromRecords(2, smb2GuestPlayer, smb2GuestPowerUp, smb2.guestPlayer, smb2.guestPlayerPowerUp);
        smb2.pendingStar = pendingStar(2);
        smb2.pendingMushrooms = bus.Read8(0x701FF2) != 0 ? 0 : static_cast<uint8_t>(std::min<int>(255,
            save->Records().InventoryCount(bus.Read8(0x70000E) & 3, Randomizer::InventoryPendingKind(2, Randomizer::kInventoryMushroom))));
        smb2.healthUpgrades = Items(2).healthUpgrades;
        smb2.starTime = Items(2).starTime;
        smb2.slotAccess = Access(2);
        cart->Smb2u().SetOptions(smb2);
        Games::SMB3::Game::Options smb3;
        if (save->Mode() != SaveMode::Normal && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 3)) {
                smb3.levelMap = rec->levelMap;
                smb3.enemyMap = rec->enemyMap;
                smb3.chestMap = rec->chestMap; // multi-game chests (the counted item box)
                smb3.characterProfiles = true;
                smb3.slotCharacters = Randomizer::SlotCharacters(*rec);
                smb3.powerUps = PowerUps(3);
                smb3.slotGuests = Randomizer::SlotGuests(*rec);
                smb3.guestPowerUps = GuestPowerUps();
            }
        }
        smb3.reportChecks = reportChecks;
        smb3.itemClasses = itemClasses;
        smb3.toadHouseAllChests = toadHouseAllChests;
        smb3.toadHouseApItems = toadHouseApItems;
        // As UI::ApplyGameOptions: the white houses the file has earned.
        if (toadHouseApItems && save->Mode() == SaveMode::Archipelago && bus.Read8(0x701FF2) == 0) {
            for (uint16_t trigger : Randomizer::Smb3WhiteHouseTriggers()) {
                if (save->Records().IsChecked(bus.Read8(0x70000E) & 3, Randomizer::Smb3WhiteHouseLocation(trigger))) {
                    smb3.whiteHousesEarned.push_back(trigger);
                }
            }
        }
        smb3.levelReentry = levelReentry;
        GuestFromRecords(3, smb3GuestPlayer, smb3GuestPowerUp, smb3.guestPlayer, smb3.guestPlayerPowerUp);
        smb3.playAs = PlayAs();
        smb3.powerUpCap = Items(3).powerUpCap;
        smb3.suits = Items(3).suits;
        smb3.starTime = Items(3).starTime;
        smb3.starSlow = Items(3).starSlow;
        smb3.restock = Items(3).restock;
        smb3.drawbridges = smb3Drawbridges;
        // As UI::ApplyGameOptions: the coin ship again while a coin ship
        // location of the seed (scouted) is unchecked.
        if (save->Mode() == SaveMode::Archipelago && bus.Read8(0x701FF2) == 0) {
            const int file = bus.Read8(0x70000E) & 3;
            for (uint32_t id : Randomizer::Smb3CoinShipLocations()) {
                if (!save->Records().IsChecked(file, id) && save->Records().LocationClass(file, id) != Randomizer::ItemClass::None) {
                    smb3.coinShipAgain = true;
                    break;
                }
            }
        }
        // As UI::ApplyGameOptions: the counted item box and the file's inventory.
        smb3.countedBox = countedBox;
        if (save->Mode() == SaveMode::Archipelago) {
            smb3.countedBox = true;
        } else if (save->Mode() == SaveMode::Randomizer && bus.Read8(0x701FF2) == 0) {
            const int file = bus.Read8(0x70000E) & 3;
            if (const Randomizer::Record* rec = save->Records().Find(file, 3)) {
                Randomizer::GameSettings s;
                smb3.countedBox = (save->Records().MultiGames(file) & 0x07) != 0 ||
                                  (Randomizer::DecodeSettingsForGame(rec->settingsVersion, rec->settings, 3, s) &&
                                   Randomizer::CountedBox(s));
            }
        }
        if (bus.Read8(0x701FF2) == 0) smb3.inventory = save->Records().Inventory(bus.Read8(0x70000E) & 3);
        for (uint8_t g = 0; g < 4; ++g) {
            smb3.boxGuestPowerUpCap[g] = Items(g).powerUpCap;
            smb3.boxGuestStar[g] = Items(g).starTime != 0;
        }
        smb3.slotAccess = Access(3);
        smb3.worldAccess = Access(3, true);
        cart->Smb3().SetOptions(smb3);
        cart->Smb2u().SetDebugFrameHook([this](bool after) {
            if (after) ++smb2LevelFrames;
        });
        cart->Smb3().SetDebugFrameHook([this](bool after) {
            if (after) ++smb3LevelFrames;
        });
        cart->RunFrame();
        TakeChecks();
        // As UI::ServiceShellRequests: the counted box's changes into the file.
        for (const auto& [kind, delta] : cart->TakeInventoryChanges()) {
            if (bus.Read8(0x701FF2) == 0) save->Records().AddInventory(bus.Read8(0x70000E) & 3, kind, delta);
        }
        for (uint16_t kind : cart->TakeInventoryUses()) {
            if (bus.Read8(0x701FF2) == 0) Randomizer::ApplyInventoryUse(save->Records(), bus.Read8(0x70000E) & 3, kind);
        }
        for (uint16_t kind : cart->TakeStartEffectsUsed()) {
            if (bus.Read8(0x701FF2) == 0) save->Records().AddInventory(bus.Read8(0x70000E) & 3, kind, -1);
        }
        // As UI::ServiceDeathLink: the lives lost, taken every frame, and a
        // received death waiting for the running game's clean point.
        deaths += cart->TakeDeaths();
        if (deathLinkPending && cart->KillForDeathLink()) deathLinkPending = false;
        // As UI::ServiceShellRequests: Archipelago's items that act once.
        if (save->Mode() == SaveMode::Archipelago && bus.Read8(0x701FF2) == 0) {
            Games::SMAS::ApplyArchipelagoItems(*cart, save->Records(), bus.Read8(0x70000E) & 3);
        }
        // The characters' power-ups into the profiles, as UI::ServiceShellRequests.
        for (const auto& report : cart->TakeProfileReports()) {
            profileReports.push_back(report);
            save->Records().SetPowerUp(bus.Read8(0x70000E) & 3, Randomizer::CharacterAt(report.game, report.player.character),
                                       report.player.powerUp);
        }
        if (const int step = cart->Shell().TakeSaveModeStep(); step != 0) {
            save->SwitchMode(bus, Games::SMAS::StepSaveMode(save->Mode(), step, false));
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
            // As UI::DrawFrameOverlay: "MULTI" on the open window's rows of a
            // multi-game seed.
            uint8_t multiRows = 0;
            if (const std::optional<int> game = cart->Shell().FileWindowGame()) {
                for (int file = 0; file < 4; ++file) {
                    if (save->Records().MultiGames(file) & (1u << *game)) multiRows = static_cast<uint8_t>(multiRows | (1u << file));
                }
            }
            Games::SMAS::DrawSaveModeOverlay(fb.data(), *assets.Find("SMB1_GFX_FG_SMB1_GlobalTiles"), save->Mode(),
                                             cart->Shell().SaveModeSwitchAvailable(), multiRows);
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
    // The check catalogue, as UI::ServiceShellRequests takes it: every
    // game's checks this frame, and the catalogue's into file A's store.
    void TakeChecks() {
        for (uint32_t id : cart->TakeChecks()) {
            checks.push_back(id);
            if (Randomizer::IsLocation(id)) save->Records().MarkChecked(bus.Read8(0x70000E) & 3, id);
        }
    }
    bool reportChecks = false;
    std::string apRoomSeed; // the connected Archipelago room's seed (UI::ArchipelagoRoomSeed), "" offline
    int8_t smb1GuestPlayer = -1; // R6: a guest player in SMB1's levels
    uint8_t smb1GuestPowerUp = 0;
    int8_t smbllGuestPlayer = -1; // and in The Lost Levels'
    uint8_t smbllGuestPowerUp = 0;
    int8_t smb3GuestPlayer = -1; // and in SMB3's
    uint8_t smb3GuestPowerUp = 0;
    int8_t smb2Character = -1; // SMB2's character select forced (a Randomizer::CharacterIndex)
    // AP2 2c, as UI::ActiveSmb2Select and UI::ActiveCharacters hand them over.
    uint8_t smb2Selectable = 0;
    int8_t smb2SelectWanted = -1;
    std::vector<uint8_t> smb1Slots; // non-empty: SMB1's slot characters (and its profiles on)
    int8_t smb2GuestPlayer = -1; // R6.3: a guest player in SMB2's levels
    uint8_t smb2GuestPowerUp = 0;
    bool toadHouseAllChests = false;
    bool toadHouseApItems = false;
    bool levelReentry = false;
    bool bonusWager = false;     // SMB2's Bonus Chance wagers (Archipelago mode: always)
    uint8_t smb3Drawbridges = 0; // Games::SMB3::Game::Options::drawbridges
    bool countedBox = false;     // the counted item box's toggle (Archipelago mode: always), as UI::CountedBoxOn
    std::array<Games::SmbCampaignPtr, 3> campaigns{}; // a pack's SMB1 / The Lost Levels / SMB2 campaigns (game select and the games)
    Randomizer::ItemClassLookup itemClasses;
    std::vector<uint32_t> checks;
    int lastErased = -1;
    int smb2LevelFrames = 0;
    int smb3LevelFrames = 0;
    int deaths = 0;                // DeathLink: lives lost, as Cartridge::TakeDeaths reports them
    bool deathLinkPending = false; // a received death not yet carried out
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

// AP1.1 (docs/AP1_PLAN.md §4): an Archipelago-mode file belongs to the
// multiworld it was first started in ('APST'), with that run's records. Game
// select starts it by itself only for its own room (or offline) and a game
// in its run; a file of another multiworld is stopped, and can be started
// over for this room: every game's save back to NEW, the store's file
// cleared, tied to the new seed with the new run's records.
void CheckArchipelagoMultiworld() {
    std::printf("\n-- AP1.1: a file's multiworld, and what game select starts by itself --\n");
    using Randomizer::ArchipelagoLink;
    const uint32_t location = Randomizer::Locations(3).front().id;
    {
        Randomizer::Store store;
        const ArchipelagoLink link{"archipelago.gg:38281", "RagguBaggu", "SEED1", 7};
        store.SetArchipelago(1, link);
        store.MarkChecked(1, location);
        Randomizer::Store back;
        back.LoadFileTail(1, store.SaveFileTail(1));
        Check(back.Archipelago(1) == link && back.IsChecked(1, location) && !back.Archipelago(0),
              "'APST' round-trips: server, slot, seed and item index, beside the file's checks");

        // File B: SEED1's, with SMB1 and SMB3 in its run (bits 4 and 7).
        store.Put(1, Randomizer::Generate(0, 1, {0, 0}, 1));
        store.Put(1, Randomizer::Generate(3, 1, {0, 0}, 1));
        const uint16_t playable = (1u << 4) | (1u << 7);
        Check(Randomizer::ArchipelagoStartsToAsk(store, "SEED1") == (0xFFFF & ~playable),
              "its own room: only file B's SMB1 and SMB3 start by themselves (untied files and games outside the run ask)");
        Check(Randomizer::ArchipelagoStartsToAsk(store, "SEED2") == 0xFFFF, "another room: file B asks too");
        Check(Randomizer::ArchipelagoStartsToAsk(store, "") == (0xFFFF & ~playable),
              "offline: file B still plays its run's games");
        store.ClearFile(1);
        Check(!store.Archipelago(1) && store.Checked(1).empty() && !store.Find(1, 0) && store.SaveFileTail(1).empty(),
              "ClearFile: no multiworld, records or checks, and no tail");
    }

    const fs::path dir = FreshDir("smas_randomizer_check_apfiles");
    // File A's SMB3, world 3, SEED1's with SMB3 in its run; game select on
    // SMB3's cartridge.
    auto stage = [&](Rig& r, const std::string& roomSeed) {
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        const uint32_t chunk = 0x700010 + 0x1A; // file A, SMB3
        r.bus.Write8(chunk, 0x02);              // world 3
        uint16_t sum = 0;
        for (uint32_t i = 0; i < 0x104; ++i) sum = static_cast<uint16_t>(sum + r.bus.Read8(chunk + i));
        r.bus.Write16(chunk + 0x104, static_cast<uint16_t>(0 - sum));
        r.save->Records().Put(0, Randomizer::Generate(3, 1, {0, 0}, 1));
        r.save->Records().SetArchipelago(0, {"localhost:38281", "RagguBaggu", "SEED1", 12});
        for (uint16_t w = 0; w < 8; ++w) { // SMB3's worlds open (AP1.4's access), as a run's start would give
            r.save->Records().AddArchipelagoItem(0, Randomizer::MakeItem(3, Randomizer::ItemKind::WorldUnlock, w));
        }
        r.save->Records().MarkChecked(0, location);
        r.apRoomSeed = roomSeed;
        r.bus.Write8(0x70000E, 0x00);
        r.bus.Write8(0x70000F, 3);
        r.cart->Shell().DebugForceGamemodeInit(1);
        for (int f = 0; f < 120; ++f) r.Frame(0);
        r.Tap(Input::kStart, 60); // SMB3's file window
    };
    auto launches = [](Rig& r) {
        for (int f = 0; f < 400; ++f) {
            r.Frame(0);
            if (r.bus.Read8(0x7FFF00) == 0x08) return true;
        }
        return false;
    };
    for (const char* seed : {"SEED1", ""}) {
        Rig r;
        if (!r.Boot(dir)) {
            Check(false, "boot the cartridge (import the ROM first)");
            return;
        }
        stage(r, seed);
        r.Tap(Input::kStart, 10);
        Check(!r.cart->Shell().PendingRecordRequest() && launches(r),
              std::string(*seed ? "its own room connected" : "no room connected") + ": file A starts straight away");
    }

    Rig r;
    r.Boot(dir);
    stage(r, "SEED2");
    Check(r.cart->Shell().DebugSelectedWorld(3) == 3, "file A's SMB3 shows world 3");
    r.Tap(Input::kStart, 10);
    const auto pending = r.cart->Shell().PendingRecordRequest();
    Check(pending && *pending == 3, "another room connected (SEED2): Start on file A stops and asks (chunk 3)");
    for (int f = 0; f < 60; ++f) r.Frame(f % 20 < 3 ? Input::kStart : 0);
    Check(r.cart->Shell().GameMode() == 2 && r.bus.Read8(0x7FFF00) == 0, "game select holds still while it asks");
    r.cart->Shell().AnswerRecordRequest(false);
    r.Tap(0, 5);
    Check(!r.cart->Shell().PendingRecordRequest() && r.save->Records().Archipelago(0)->seed == "SEED1" &&
              r.save->Records().IsChecked(0, location) && (r.bus.Read8(0x700010 + 0x1A) & 0x80) == 0,
          "Back: the file window again, and nothing changed (SEED1, its check, world 3)");

    // Start over, as UI::StartArchipelagoFileOver, then the start goes ahead.
    r.Tap(Input::kStart, 10);
    Check(r.cart->Shell().PendingRecordRequest().has_value(), "Start asks again");
    r.save->Records().ClearFile(0);
    for (int g = 0; g < 4; ++g) r.cart->Shell().EraseChunk(g);
    r.save->Records().SetArchipelago(0, {"localhost:38281", "RagguBaggu", "SEED2", 0});
    r.save->Records().Put(0, Randomizer::Generate(3, 1, {0, 0}, 2));
    r.save->Records().AddArchipelagoItem(0, Randomizer::MakeItem(3, Randomizer::ItemKind::WorldUnlock, 0)); // SEED2's start
    r.Frame(0);
    r.cart->Shell().RefreshSaveTables();
    Check((r.bus.Read8(0x700010 + 0x1A) & 0x80) != 0 && r.cart->Shell().DebugSelectedWorld(3) == 1,
          "started over: file A's SMB3 is NEW again, shown at world 1 (a seeded NEW file)");
    Check(r.save->Records().Archipelago(0)->seed == "SEED2" && r.save->Records().Checked(0).empty() &&
              Randomizer::ArchipelagoStartsToAsk(r.save->Records(), "SEED2") == (0xFFFF & ~(1u << 3)),
          "and the file is SEED2's, with its record and no checks");
    r.cart->Shell().AnswerRecordRequest(true);
    Check(launches(r) && r.bus.Read8(0x700008) == 0, "then it starts, as a NEW file: SMB3 from world 1");
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// AP2 (docs/AP2_PLAN.md): levels from other games from slot_data -- the
// APWorld's shared pool as the records' maps (ForeignContent entries), the
// characters dealt over it from each slot's content's game, and a map the
// pool could not have made refused.
void CheckArchipelagoOtherGames() {
    std::printf("\n-- AP2: levels from other games in slot_data --\n");
    using namespace Randomizer;
    auto records = [](const std::string& json, std::string& error) {
        ArchipelagoRun run;
        if (!Archipelago::ParseSlotData(json, run, error)) return std::vector<Record>{};
        return RecordsFromArchipelago(run, error);
    };
    auto first = [](uint8_t game, LevelKind kind, size_t skip = 0) {
        const auto levels = Levels(game);
        for (size_t i = 0; i < levels.size(); ++i) {
            if (levels[i].kind == kind && skip-- == 0) return static_cast<uint16_t>(i);
        }
        return static_cast<uint16_t>(0xFFFF);
    };
    auto identity = [](uint8_t game) {
        std::vector<uint16_t> map(Levels(game).size());
        for (size_t i = 0; i < map.size(); ++i) map[i] = static_cast<uint16_t>(i);
        return map;
    };
    auto json = [](const std::vector<uint16_t>& smb1, const std::vector<uint16_t>& smb3, bool smb3Map = true) {
        auto list = [](const std::vector<uint16_t>& map) {
            std::string text;
            for (uint16_t v : map) text += (text.empty() ? "" : ",") + std::to_string(v);
            return text;
        };
        return std::string(R"({"format": 1, "seed": "77", "games": {)") +
               R"("0": {"level_shuffle": "other_games", "random_character": true, "level_map": [)" + list(smb1) + "]}," +
               R"("3": {"level_shuffle": "other_games", "random_character": true)" +
               (smb3Map ? R"(, "level_map": [)" + list(smb3) + "]" : std::string()) + "}}}";
    };
    // SMB1's first normal level traded with SMB3's, and SMB1's first castle with SMB3's first airship.
    const uint16_t smb1Normal = first(0, LevelKind::Normal), smb3Normal = first(3, LevelKind::Normal);
    const uint16_t smb1Boss = first(0, LevelKind::WorldBoss), smb3Boss = first(3, LevelKind::WorldBoss);
    std::vector<uint16_t> smb1 = identity(0), smb3 = identity(3);
    smb1[smb1Normal] = ForeignContent(3, smb3Normal);
    smb3[smb3Normal] = ForeignContent(0, smb1Normal);
    smb1[smb1Boss] = ForeignContent(3, smb3Boss);
    smb3[smb3Boss] = ForeignContent(0, smb1Boss);
    std::string error;
    const std::vector<Record> run = records(json(smb1, smb3), error);
    bool maps = run.size() == 2, cast = run.size() == 2;
    for (const Record& r : run) {
        maps = maps && r.levelMap == (r.game == 0 ? smb1 : smb3);
        for (size_t i = 0; cast && i < r.characterMap.size(); ++i) {
            const uint16_t e = r.levelMap[i];
            const uint8_t content = IsForeignContent(e) ? ForeignContentGame(e) : r.game;
            cast = CharacterGame(static_cast<Character>(r.characterMap[i])) == content;
        }
        cast = cast && r.characterMap.size() == Levels(r.game).size();
    }
    Check(error.empty() && maps, "a shared pool's maps from slot_data are the records' (" + error + ")");
    Check(cast, "each slot's character is of its content's game: SMB1's slot playing SMB3's level, an SMB3 character");

    struct Bad {
        std::vector<uint16_t> smb1, smb3;
        bool smb3Map;
        const char* what;
    };
    std::vector<uint16_t> kind1 = identity(0), kind3 = identity(3);
    kind1[smb1Normal] = ForeignContent(3, smb3Boss); // an airship in a normal level's slot
    kind3[smb3Boss] = ForeignContent(0, smb1Normal);
    std::vector<uint16_t> twice1 = smb1;
    twice1[smb1Boss] = ForeignContent(3, smb3Normal); // SMB3's level dealt twice
    std::vector<uint16_t> self1 = identity(0);
    self1[smb1Normal] = ForeignContent(0, smb1Normal); // its own game as "another"
    std::vector<uint16_t> absent1 = identity(0);
    absent1[smb1Normal] = ForeignContent(2, 0); // SMB2, not in the run
    const Bad bad[] = {
        {kind1, kind3, true, "an airship dealt to a normal level's slot"},
        {twice1, smb3, true, "another game's level dealt twice"},
        {smb1, smb3, false, "one game of the pool without its map"},
        {self1, identity(3), true, "a game's own level written as another game's"},
        {absent1, identity(3), true, "a level of a game outside the pool"},
    };
    for (const Bad& b : bad) {
        error.clear();
        const bool refused = records(json(b.smb1, b.smb3, b.smb3Map), error).empty() && !error.empty();
        Check(refused, std::string("refused: ") + b.what + " (" + error + ")");
    }
}

// AP1.2 (docs/AP1_PLAN.md §3, Randomizer/ArchipelagoRun.h): slot_data as the
// file's records -- the same tables a Randomizer-mode seed with the same
// settings makes, never a cross-game character, and the APWorld's own level
// map only when the shuffle could have made it.
void CheckArchipelagoSlotData() {
    std::printf("\n-- AP1.2: slot_data into records --\n");
    auto records = [](const std::string& json, std::string& error) {
        Randomizer::ArchipelagoRun run;
        if (!Archipelago::ParseSlotData(json, run, error)) return std::vector<Randomizer::Record>{};
        return Randomizer::RecordsFromArchipelago(run, error);
    };
    std::string error;

    // The same settings as a Randomizer-mode run of SMB1 and SMB3.
    const std::string sample = R"({"format": 1, "seed": "18446744073709551557",
        "games": {"0": {"level_shuffle": "any_world", "enemy_shuffle": "own_game", "random_character": true},
                  "3": {"level_shuffle": "within_world"}},
        "unknown_later_key": [1, 2]})";
    const std::vector<Randomizer::Record> fromSlot = records(sample, error);
    Randomizer::GameSettings each[Randomizer::kGameCount];
    each[0].levels = Randomizer::LevelShuffle::AnyWorld;
    each[0].enemies = Randomizer::EnemyShuffle::OwnGame;
    each[0].randomCharacter = true;
    each[3].levels = Randomizer::LevelShuffle::WithinWorld;
    const std::vector<Randomizer::Record> fromSeed =
        Randomizer::GenerateRun(Randomizer::EncodeRunSettings(0x09, each), 18446744073709551557ull);
    Check(error.empty() && fromSlot.size() == 2 && fromSlot == fromSeed && !fromSlot[0].levelMap.empty() &&
              !fromSlot[0].characterMap.empty(),
          "slot_data plays exactly the Randomizer-mode run with the same settings and seed (" + error + ")");

    // Cross-game characters, however they are asked for, never reach a record.
    const std::vector<Randomizer::Record> cross = records(R"({"format": 1, "seed": "7",
        "games": {"0": {"random_character": true, "any_cast": true, "play_as": 9, "anyCast": true, "playAs": 9},
                  "2": {"random_character": true, "any_cast": true}}})",
                                                          error);
    bool ownOnly = cross.size() == 2;
    for (const Randomizer::Record& r : cross) {
        const auto s = r.DecodedSettings();
        ownOnly = ownOnly && s && !s->anyCast && s->playAs == 0 && r.characterMap.size() == Randomizer::Levels(r.game).size();
        for (uint8_t c : r.characterMap) {
            ownOnly = ownOnly && Randomizer::CharacterGame(static_cast<Randomizer::Character>(c)) == r.game;
        }
    }
    Check(ownOnly, "every cast and \"always play as\" in slot_data are dropped: each slot plays its own game's character");

    // Enemies from other games (AP2): the Randomizer-mode run with the same
    // settings, its enemy map flagged for guests.
    const std::vector<Randomizer::Record> guests = records(R"({"format": 1, "seed": "11",
        "games": {"0": {"enemy_shuffle": "all_games"}, "3": {"enemy_shuffle": "all_games"}}})", error);
    Randomizer::GameSettings allGames[Randomizer::kGameCount];
    allGames[0].enemies = allGames[3].enemies = Randomizer::EnemyShuffle::AllGames;
    const std::vector<Randomizer::Record> guestSeed = Randomizer::GenerateRun(Randomizer::EncodeRunSettings(0x09, allGames), 11);
    bool flagged = guests.size() == 2;
    for (const Randomizer::Record& r : guests) {
        flagged = flagged && r.enemyMap.size() > 4 && (r.enemyMap[4] & Randomizer::kEnemyFlagAllGames) != 0;
    }
    Check(error.empty() && flagged && guests == guestSeed,
          "enemies from all games in slot_data: the same run as Randomizer mode, guests in its enemy maps (" + error + ")");

    // The APWorld's level map: taken when the shuffle could have made it.
    const std::vector<uint16_t> other = Randomizer::GenerateRun(Randomizer::EncodeRunSettings(0x09, each), 99)[0].levelMap;
    auto withMap = [](const std::vector<uint16_t>& map, const char* shuffle) {
        std::string list;
        for (uint16_t v : map) list += (list.empty() ? "" : ",") + std::to_string(v);
        return std::string(R"({"format": 1, "seed": "5", "games": {"0": {"level_shuffle": ")") + shuffle +
               R"(", "level_map": [)" + list + "]}}}";
    };
    const std::vector<Randomizer::Record> mapped = records(withMap(other, "any_world"), error);
    Check(mapped.size() == 1 && mapped[0].levelMap == other, "a valid level map from slot_data is the record's");
    const auto levels = Randomizer::Levels(0);
    size_t castle = 0, normal = 0;
    for (size_t i = 0; i < levels.size(); ++i) {
        if (levels[i].kind == Randomizer::LevelKind::WorldBoss) {
            castle = i;
        } else {
            normal = i;
        }
    }
    std::vector<uint16_t> identity(levels.size());
    for (size_t i = 0; i < identity.size(); ++i) identity[i] = static_cast<uint16_t>(i);
    std::vector<uint16_t> kinds = identity;
    std::swap(kinds[castle], kinds[normal]);
    std::vector<uint16_t> twice = identity;
    twice[1] = twice[0];
    std::vector<uint16_t> worlds = identity;
    std::swap(worlds[0], worlds[4]); // 1-1 and 2-1: both normal levels, different worlds
    const std::vector<uint16_t> shortMap(identity.begin(), identity.end() - 1);
    struct Bad {
        std::string json;
        const char* what;
    };
    const Bad bad[] = {
        {withMap(kinds, "any_world"), "a castle dealt to a normal level's slot"},
        {withMap(twice, "any_world"), "a level dealt twice"},
        {withMap(worlds, "within_world"), "\"within world\" with a level from another world"},
        {withMap(shortMap, "any_world"), "a map one level short"},
        {withMap(identity, "off"), "a map with the level shuffle off"},
        {R"({"format": 2, "seed": "1", "games": {"0": {}}})", "an unknown format"},
        {R"({"format": 1, "games": {"0": {}}})", "no seed"},
        {R"({"format": 1, "seed": "1", "games": {}})", "no games"},
        {R"({"format": 1, "seed": "1", "games": {"3": {"level_shuffle": "any_world", "match_themes": true}}})",
         "match themes, which only means something for levels from other games"},
    };
    for (const Bad& b : bad) {
        error.clear();
        const bool refused = records(b.json, error).empty() && !error.empty();
        Check(refused, std::string("refused: ") + b.what + " (" + error + ")");
    }
    error.clear();
    Check(!records(withMap(worlds, "any_world"), error).empty(), "the same cross-world swap is fine for \"any world\"");
}

// AP1.5 (docs/AP1_PLAN.md §8): the APWorld's side. APWorld/make_fixtures.py
// runs a real Archipelago Generate.py over APWorld/fixtures/players/ (four
// SMAS players on different options, beside another game) and keeps each SMAS
// slot's slot_data; every one must become records here, one per game it names,
// playing exactly the level map the APWorld's logic was filled against. And
// the APWorld's catalogue is the port's own.
void CheckApWorldFixtures() {
    std::printf("\n-- AP1.5: the APWorld's slot_data and catalogue --\n");
    auto slurp = [](const fs::path& path) {
        std::string text;
        if (std::ifstream in{path, std::ios::binary}) {
            text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        std::erase(text, '\r');
        return text;
    };
    const std::string ours = slurp("Source/Randomizer/Catalog.json");
    Check(!ours.empty() && slurp("APWorld/smas/data/catalog.json") == ours,
          "APWorld/smas/data/catalog.json is Source/Randomizer/Catalog.json (else: py -3.13 APWorld/build_apworld.py)");
    // Archipelago names every location; two of one name in a game would be one.
    std::string clash;
    for (uint8_t g = 0; g < Randomizer::kGameCount; ++g) {
        std::set<std::string> names;
        for (const Randomizer::Location& l : Randomizer::Locations(g)) {
            if (!names.insert(l.name).second && clash.empty()) clash = l.name;
        }
    }
    Check(clash.empty(), "every location in a game has its own name (" + clash + ")");

    std::vector<fs::path> fixtures;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("APWorld/fixtures/slot_data", ec)) {
        if (e.path().extension() == ".json") fixtures.push_back(e.path());
    }
    std::sort(fixtures.begin(), fixtures.end());
    Check(fixtures.size() >= 4, "APWorld/fixtures/slot_data holds the generated slots (" +
                                    std::to_string(fixtures.size()) + ")");
    bool anyMap = false, anyOff = false;
    for (const fs::path& path : fixtures) {
        const std::string name = path.stem().string();
        Randomizer::ArchipelagoRun run;
        std::string error;
        std::vector<Randomizer::Record> records;
        if (Archipelago::ParseSlotData(slurp(path), run, error)) {
            records = Randomizer::RecordsFromArchipelago(run, error);
        }
        size_t named = 0;
        bool played = error.empty();
        for (uint8_t g = 0; g < Randomizer::kGameCount; ++g) {
            const Randomizer::ArchipelagoGame& game = run.games[g];
            if (!game.present) continue;
            ++named;
            const auto r = std::find_if(records.begin(), records.end(),
                                        [&](const Randomizer::Record& rec) { return rec.game == g; });
            if (r == records.end()) {
                played = false;
                continue;
            }
            const size_t levels = Randomizer::Levels(g).size();
            if (game.hasLevelMap) {
                anyMap = true;
                played = played && r->levelMap == game.levelMap;
            } else {
                anyOff = true;
                // The APWorld's logic reads no map as every level in its own slot.
                for (size_t i = 0; i < r->levelMap.size(); ++i) played = played && r->levelMap[i] == i;
            }
            // The characters: dealt for the random character -- unless they are
            // items (AP2 2c), when nothing is (the picker plays every level).
            played = played && (run.characterItems ? r->characterMap.empty()
                                                   : (!game.randomCharacter || r->characterMap.size() == levels));
        }
        Check(played && named > 0 && records.size() == named,
              name + ": its slot_data is " + std::to_string(named) + " games' records, on the APWorld's level map (" +
                  error + ")");
    }
    Check(anyMap && anyOff, "the fixtures cover a shuffled game and an unshuffled one");
}

// AP1.6 (docs/AP1_PLAN.md §10.5): the goal, as the APWorld's completion
// condition reads it -- each game's final boss, and all, any N or the chosen.
void CheckArchipelagoGoal() {
    std::printf("\n-- AP1.6: the goal --\n");
    using Randomizer::FinalBossLocation;
    using Randomizer::LocationName;
    Check(LocationName(FinalBossLocation(0, 0)) == "8-4" && LocationName(FinalBossLocation(1, 0)) == "8-4" &&
              Randomizer::LocationGame(FinalBossLocation(1, 0)) == 1 && LocationName(FinalBossLocation(1, 1)) == "D-4" &&
              LocationName(FinalBossLocation(1, 2)) == "D-4" && LocationName(FinalBossLocation(2, 0)) == "7-2" &&
              LocationName(FinalBossLocation(3, 0)) == "Bowser's Castle",
          "the final bosses are SMB1 8-4, The Lost Levels 8-4 (worlds 1-8) or D-4, SMB2 7-2 and SMB3 Bowser's Castle "
          "(the APWorld's test_final_bosses names the same)");
    std::string error;
    Randomizer::ArchipelagoRun run;
    const bool parsed = Archipelago::ParseSlotData(
        R"({"format": 1, "seed": "1", "games": {"0": {}, "1": {"lost_levels_worlds": "1-9_then_a-d"}, "2": {}},
            "goal": "any_count", "goal_count": 2, "goal_games": ["SMB2"], "death_link": true})",
        run, error);
    Check(parsed && run.goal == 1 && run.goalCount == 2 && run.goalGames == 0x04 && run.deathLink,
          "slot_data's goal, goal_count, goal_games and death_link parse (" + error + ")");
    const uint32_t smb1 = FinalBossLocation(0, 0), ll84 = FinalBossLocation(1, 0), llD4 = FinalBossLocation(1, 1),
                   smb2 = FinalBossLocation(2, 0), smb3 = FinalBossLocation(3, 0);
    Check(!Randomizer::GoalMet(run, {smb1}) && !Randomizer::GoalMet(run, {smb1, ll84}) && Randomizer::GoalMet(run, {smb1, llD4}) &&
              Randomizer::GoalMet(run, {smb2, llD4}) && !Randomizer::GoalMet(run, {smb1, smb3}),
          "any 2 of the run's three: one is not enough; The Lost Levels' 8-4 is no final boss when it plays 1-9 then A-D; "
          "SMB3, outside the run, never counts");
    run.goal = 2;
    Check(Randomizer::GoalMet(run, {smb2}) && !Randomizer::GoalMet(run, {smb1, llD4}), "chosen: SMB2 alone is the goal");
    run.goalGames = 0x08; // SMB3, not in the run: then all of the run's games
    Check(!Randomizer::GoalMet(run, {smb1, smb2}) && Randomizer::GoalMet(run, {smb1, llD4, smb2}),
          "chosen games none of which are in the run: all of the run's games (the APWorld's fallback)");
    run.goal = 0;
    Check(!Randomizer::GoalMet(run, {smb1, smb2}) && Randomizer::GoalMet(run, {smb1, llD4, smb2, 0x12345}),
          "all: every game of the run");
    // The APWorld's own slot_data parses to the same goal fields.
    Randomizer::ArchipelagoRun third;
    std::string text;
    if (std::ifstream in{"APWorld/fixtures/slot_data/Third.json", std::ios::binary}) {
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    Check(Archipelago::ParseSlotData(text, third, error) && third.goal == 2 && third.goalGames == 0x04 && third.deathLink,
          "the APWorld's fixture \"Third\": chosen games, SMB2, DeathLink on");
    // And its drawbridge option, into SMB3's record's settings (bit 1), where
    // UI::ApplyGameOptions reads it.
    bool bridges = false;
    for (const Randomizer::Record& rec : Randomizer::RecordsFromArchipelago(third, error)) {
        Randomizer::GameSettings s;
        if (rec.game == 3 && Randomizer::DecodeSettingsForGame(rec.settingsVersion, rec.settings, 3, s)) {
            bridges = (s.logicEnhancements & 0x02) != 0;
        }
    }
    Check(third.games[3].logicEnhancements == 0x02 && bridges,
          "the APWorld's fixture \"Third\": the drawbridges wait for the Controller (SMB3's settings, bit 1)");
}

// AP1.3 (docs/AP1_PLAN.md §6, §10.7-12): the item catalogue, the received
// items in the file ('APIT'), and the unlocks counted from them.
void CheckArchipelagoItems() {
    std::printf("\n-- AP1.3: the item catalogue and the file's received items --\n");
    using namespace Randomizer;
    std::set<uint32_t> ids;
    bool unique = true, named = true;
    size_t worlds = 0, levels = 0;
    for (uint8_t g = 0; g < kGameCount; ++g) {
        for (const Item& i : Items(g)) {
            unique = ids.insert(i.id).second && unique;
            named = named && !i.name.empty() && ItemGame(i.id) == g && IsItem(i.id) && ItemName(i.id) == i.name;
            worlds += ItemKindOf(i.id) == ItemKind::WorldUnlock;
            levels += ItemKindOf(i.id) == ItemKind::LevelUnlock;
        }
    }
    Check(unique && named, "every item has one ID and a name: " + std::to_string(ids.size()) + " items");
    Check(worlds == 36 && levels == Levels(0).size() + Levels(1).size() + Levels(2).size() + Levels(3).size(),
          "a world unlock per world (" + std::to_string(worlds) + ", want 36) and a level unlock per level (" +
              std::to_string(levels) + ")");
    Check(IsItem(MakeItem(3, ItemKind::Suit, 0)) && IsItem(MakeItem(3, ItemKind::Suit, 1)) &&
              IsItem(MakeItem(3, ItemKind::Suit, 2)) && !IsItem(MakeItem(0, ItemKind::Suit, 0)) &&
              IsItem(MakeItem(2, ItemKind::ExtraHeart)) && !IsItem(MakeItem(2, ItemKind::ProgressivePowerUp)),
          "SMB3's three suits are items of their own; SMB2 has extra hearts and no progressive power-up");

    // Unlocks: progressive items count up to their tiers, whatever the order.
    const std::vector<uint32_t> got = {
        MakeItem(0, ItemKind::ProgressivePowerUp), MakeItem(3, ItemKind::Suit, 2), MakeItem(0, ItemKind::ProgressivePowerUp),
        MakeItem(0, ItemKind::ProgressivePowerUp), MakeItem(3, ItemKind::ProgressiveStarman), MakeItem(2, ItemKind::ExtraHeart),
        MakeItem(1, ItemKind::WorldUnlock, 12), MakeItem(3, ItemKind::LevelUnlock, 5), MakeItem(0, ItemKind::OneUp),
        MakeItem(0, ItemKind::OneUp), MakeItem(3, ItemKind::InventoryItem, kSmb3InventoryPWing), 0x0FFFFFFFu};
    const Unlocks u = UnlocksFrom(got);
    Check(u.powerUp[0] == 2 && u.powerUp[3] == 0 && u.suits == 0x04 && u.starman[3] == 1 && u.starman[0] == 0 &&
              u.extraHearts == 1 && u.worlds[1][12] && !u.worlds[1][0] && u.levels[3][5] && u.oneUps[0] == 2 &&
              u.inventory == std::vector<uint16_t>{kSmb3InventoryPWing},
          "unlocks from received items: SMB1 fire (a third tier ignored), the hammer suit, SMB3 Starman 1, one heart, "
          "world D, SMB3 level 6, two 1-ups, a P-wing; an unknown item ignored");
    Check(StarmanTime(0, 0x23) == 0 && StarmanTime(1, 0x23) == 0x11 && StarmanTime(2, 0x23) == 0x23 &&
              StarmanTime(3, 0x23) == 0x34,
          "the Starman's tiers: none, half, normal, one and a half its time");

    // 'APIT': the list and the applied count survive the file.
    Store store;
    store.SetArchipelago(2, {"localhost", "P", "SEED", 0});
    for (uint32_t id : got) store.AddArchipelagoItem(2, id);
    store.SetArchipelagoItemApplied(2, 8);
    store.SetArchipelagoItemApplied(2, 3);
    Store back;
    back.LoadFileTail(2, store.SaveFileTail(2));
    bool flags = true;
    for (size_t i = 0; i < got.size(); ++i) flags = flags && back.ArchipelagoItemApplied(2, i) == (i == 3 || i == 8);
    Check(back.ArchipelagoItems(2) == got && flags && back.Archipelago(2)->itemIndex == got.size(),
          "'APIT' round-trips the received items in order, each with whether it was applied (items 4 and 9, out of "
          "order); the link's index follows");
    back.ClearFile(2);
    Check(back.ArchipelagoItems(2).empty() && !back.ArchipelagoItemApplied(2, 3), "ClearFile drops them");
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

// The editors' leftover 5 (docs/EDITOR_PLAN.md): a pack campaign's places in
// game select. An SMB1 Replace campaign of twelve worlds (each the
// cartridge's 1-1; worlds 1-9 shown 1-9, world 10 shown A, 11 and 12 a
// letter the shell's font has no glyph for), file A saved at world 12:
// game select shows place 12 as "12-1" (two digits), Left reaches world 11's
// last level ("11-1"), Left again world 10, drawn as its own "A"; Start
// there starts the campaign in world 10 (Enhanced Save's pick).
void CheckCampaignSelect() {
    std::printf("\n-- game select: a pack campaign's places past world 8 --\n");
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_campaign_select"))) {
        Check(false, "boot");
        return;
    }
    auto campaign = std::make_shared<Games::SmbCampaign>();
    for (int w = 0; w < 12; ++w) {
        Games::SmbCampaignWorld world;
        world.shown = static_cast<uint8_t>(w < 10 ? w : 26 + w); // 1-9, A; then past D (no shell glyph)
        world.countsAs = static_cast<uint8_t>(w % 8);
        world.levels = {Games::SmbCampaignLevel{-1, 0, 0}};
        campaign->worlds.push_back(world);
    }
    r.campaigns[0] = campaign;
    // File A: SMB1 started (its own world byte 8-1, the cap), and its
    // campaign place world 12, level 1.
    const uint32_t chunk = 0x700010; // file A, SMB1
    r.bus.Write8(chunk, 0x07);
    uint16_t sum = 0;
    for (uint32_t i = 0; i < 7; ++i) sum = static_cast<uint16_t>(sum + r.bus.Read8(chunk + i));
    r.bus.Write16(chunk + 7, static_cast<uint16_t>(0 - sum));
    namespace Ex = Games::SMAS::EnhancedSave;
    const uint32_t section = Ex::Block(0) + Ex::kSmb1Section;
    r.bus.Write8(section + Ex::kCampaignValid, 0x01);
    r.bus.Write8(section + Ex::kCampaignIn, 0x01);
    r.bus.Write8(section + Ex::kCampaignWorld, 11);
    r.bus.Write8(section + Ex::kCampaignLevel, 0);
    r.ToGameSelect(0);
    r.cart->Shell().RefreshSaveTables();
    r.Tap(Input::kStart, 60); // SMB1's file window
    auto tiles = [&] { // the file's four columns, top halves: tens, units, dash, level
        const uint8_t* vram = r.ppu.DebugVRAM();
        std::array<int, 4> t{};
        for (int c = 0; c < 4; ++c) t[static_cast<size_t>(c)] = (vram[(0x7970 + c) * 2] | (vram[(0x7970 + c) * 2 + 1] << 8)) & 0x3FF;
        return t;
    };
    const int w0 = r.cart->Shell().DebugSelectedWorld(0), l0 = r.cart->Shell().DebugSelectedLevel(0);
    const std::array<int, 4> t0 = tiles();
    r.Shot("campaign_select");
    r.Tap(Input::kLeft, 12);
    const int w1 = r.cart->Shell().DebugSelectedWorld(0);
    const std::array<int, 4> t1 = tiles();
    r.Tap(Input::kLeft, 12);
    const int w2 = r.cart->Shell().DebugSelectedWorld(0);
    const std::array<int, 4> t2 = tiles();
    char what[300];
    std::snprintf(what, sizeof what,
                  "game select shows place %d-%d as tiles %03X %03X %03X %03X (want 12-1: 342 343 2FF 342); Left: %d as %03X %03X (11: 342 "
                  "342); Left: %d as %03X %03X (10, its own A: 2FF 34B)",
                  w0, l0, t0[0], t0[1], t0[2], t0[3], w1, t1[0], t1[1], w2, t2[0], t2[1]);
    Check(w0 == 12 && l0 == 1 && t0 == std::array<int, 4>{0x342, 0x343, 0x2FF, 0x342} && w1 == 11 && t1[0] == 0x342 && t1[1] == 0x342 &&
              w2 == 10 && t2[0] == 0x2FF && t2[1] == 0x34B,
          what);
    // Start: the campaign begins in world 10 (index 9).
    r.Tap(Input::kStart, 10);
    for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    const bool in = WaitInLevel(r, 1500);
    const auto place = r.cart->Smb1().DebugCampaignPlace();
    Check(in && place.in && place.world == 9 && place.level == 0 && r.bus.Read8(section + Ex::kCampaignPickValid) == 0x00,
          "Start there: the campaign plays world 10 (" + std::string(in ? "in a level" : "NOT in a level") + ", place in " +
              std::to_string(place.in) + ", world " + std::to_string(place.world + 1) + "), the pick taken");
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
    r.reportChecks = true;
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
    Check(r.checks == std::vector<uint32_t>{Randomizer::LevelClearLocation(0, 2, 1)} &&
              r.save->Records().IsChecked(0, Randomizer::LevelClearLocation(0, 2, 1)),
          "the check is 3-2's clear (the content, not slot 1-1), once, in file A's store; the death checked nothing");
    const bool next = WaitInLevel(r, 2000);
    std::tie(w, l) = ShownWorldLevel(r);
    Check(next && w == 0x01 && l == 0x02, "the intro's status bar says WORLD 1-2: tiles " + std::to_string(w) + "-" + std::to_string(l));
    std::error_code ec;
    fs::remove_all(dir, ec);
}

void CheckSmb1EnemyShuffle() {
    std::printf("\n-- SMB1: 1-1's first Goomba, with the enemy shuffle on --\n");
    Randomizer::GameSettings on;
    on.enemies = Randomizer::EnemyShuffle::OwnGame;
    const Randomizer::Record rec =
        Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(on), 1);
    const fs::path dir = FreshDir("smas_randomizer_check_smb1_enemies");
    Rig r;
    if (!r.Boot(dir)) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    WaitInLevel(r, 1200);
    const uint32_t list = Wram(r, 0x00FD) | (Wram(r, 0x00FE) << 8) | (static_cast<uint32_t>(Wram(r, 0x00FF)) << 16);
    // Walk right until slot 0 holds the first spawn, noting the list index
    // ($0739) the entry was read at: the key is the list and the entry's
    // second byte.
    bool spawned = false;
    uint8_t index = 0;
    for (int f = 0; f < 900 && !spawned; ++f) {
        index = Wram(r, 0x0739);
        r.Frame(Input::kRight);
        spawned = Wram(r, 0x0010) != 0;
    }
    const uint8_t original = r.bus.Read8(list + index + 1) & 0x3F;
    const uint8_t expected = Randomizer::PickEnemy(0, rec.enemyMap, original, (list << 8) | ((index + 1) & 0xFF));
    char what[160];
    std::snprintf(what, sizeof what,
                  "the first entry (list $%06X + %u, originally $%02X) spawns as $%02X, its roll (want $%02X)", list,
                  index, original, Wram(r, 0x001C), expected);
    Check(spawned && original == 0x06 && Wram(r, 0x001C) == expected, what);
    std::error_code ec;
    fs::remove_all(dir, ec);
}

void CheckSmb2uEnemies() {
    namespace Ram = Games::SMB2U::Ram;
    std::printf("\n-- SMB2U: an enemy from another world in 4-1, drawn with GuGFX --\n");
    // Over a few seeds, walking right through 4-1: world 4's enemy graphics
    // are its own (worlds 1, 3 and 5 share theirs, as do 2 and 6), so most of
    // the pool -- the grey and red Snifits, Ostro, the Bob-omb, the Ninjis,
    // the yellow Beezo, Pokey, the Pansers -- cannot draw from its VRAM. A
    // shuffled-in
    // enemy from another world, when drawn, has its OAM entries carry its
    // home world's bank; and at least once such a sprite must
    // change the picture against the same OAM drawn from VRAM. Many guests
    // look the same either way -- the red Beezo shares the yellow Beezo's
    // tiles, and its colour is in the fixed palette rows -- but an enemy
    // whose tiles are in its world's own sets (Pokey, Flurry, Porcupo...)
    // cannot draw from world 1's.
    namespace Ram = Games::SMB2U::Ram;
    Randomizer::GameSettings on;
    on.enemies = Randomizer::EnemyShuffle::OwnGame;
    int guestFrames = 0, untaggedGuestFrames = 0, differingFrames = 0;
    std::set<uint8_t> differingIdSet;
    int mostChanged = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        const auto rec = Randomizer::Generate(2, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(on), seed);
        const fs::path dir = FreshDir("smas_randomizer_check_smb2u_enemies");
        Rig r;
        if (!r.Boot(dir)) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, rec);
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x03, 0x00); // 4-1
        for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) {
            r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        }
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        for (int f = 0; f < 1200 && r.smb2LevelFrames >= 30; ++f) {
            r.Frame((f % 90) < 60 ? Input::kRight : 0);
            const std::array<uint8_t, 128> tags = r.ppu.ObjGuestTags();
            int tagged = 0;
            for (uint8_t t : tags) tagged += t != 0;
            // A foreign enemy (not in world 1's graphics) alive on screen.
            bool foreignAlive = false;
            uint8_t foreignId = 0;
            for (uint8_t slot = 0; slot < 9; ++slot) {
                const uint8_t id = w8(Ram::NorSpr_SpriteID + slot);
                const bool foreign = id == 0x05 || id == 0x06 || id == 0x08 || id == 0x09 || id == 0x0D ||
                                     id == 0x0E || id == 0x0F || id == 0x1A || id == 0x23 || id == 0x24 || id == 0x25;
                if (foreign && w8(Ram::NorSpr_CurrentStatus + slot) == 0x01) {
                    foreignAlive = true;
                    foreignId = id;
                }
            }
            if (!foreignAlive) continue;
            ++guestFrames;
            if (tagged == 0) {
                ++untaggedGuestFrames;
                continue;
            }
            if (const int changed = GuestPixelsDiffer(r.ppu); changed > 0) {
                ++differingFrames;
                differingIdSet.insert(foreignId);
                if (changed > mostChanged) {
                    // The frame the guest banks change most, both ways, for a look.
                    mostChanged = changed;
                    GuestShots(r.ppu, r.bus, r.hdma, r.irq, "smb2u_guest");
                }
            }
        }
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    char what[220];
    std::snprintf(what, sizeof what,
                  "%d frames with an enemy from another world alive; on %d its OAM entries carried a guest bank "
                  "(the rest: it was off screen, so not drawn)",
                  guestFrames, guestFrames - untaggedGuestFrames);
    Check(guestFrames > 0 && guestFrames - untaggedGuestFrames > 0, what);
    std::string differingIds;
    for (uint8_t id : differingIdSet) {
        char text[8];
        std::snprintf(text, sizeof text, " $%02X", id);
        differingIds += text;
    }
    std::snprintf(what, sizeof what,
                  "on %d frames a guest bank changed the picture (world-specific tiles drawn right; enemies:%s)",
                  differingFrames, differingIds.c_str());
    Check(differingFrames > 0, what);

    // And with the enemy shuffle off, nothing is ever tagged.
    const fs::path dir = FreshDir("smas_randomizer_check_smb2u_plain");
    Rig r;
    r.Boot(dir);
    r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
    for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) {
        r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    }
    bool anyTag = false;
    for (int f = 0; f < 600; ++f) {
        r.Frame(Input::kRight);
        for (uint8_t t : r.ppu.ObjGuestTags()) anyTag = anyTag || t != 0;
    }
    Check(r.smb2LevelFrames >= 30 && !anyTag, "Normal mode: 600 frames of 1-1, no OAM entry ever tagged");
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// Guests drawn over a walk: frames with any, the most on screen at once,
// and any from a bank that is not a guest game's. `hold` runs before each
// frame (keeping the player invulnerable), the shot is the busiest frame.
struct GuestWalk {
    int frames = 0, most = 0, wrongBank = 0;
};
template <class Hold>
GuestWalk WalkWithGuests(Rig& r, int frames, uint16_t pad, int screenHeight, const std::string& shot, Hold hold) {
    GuestWalk w;
    for (int f = 0; f < frames; ++f) {
        hold();
        r.Frame(static_cast<uint16_t>(pad | ((f % 50) < 12 ? Input::kA : 0)));
        const auto& objs = r.ppu.GuestObjs();
        if (objs.empty()) continue;
        ++w.frames;
        int onScreen = 0;
        for (const auto& o : objs) {
            w.wrongBank += o.bank < 12;
            onScreen += o.y < screenHeight && o.x > -16 && o.x < 256;
        }
        if (onScreen > w.most) {
            w.most = onScreen;
            r.Shot(shot);
        }
    }
    return w;
}

void CheckSmb1Guests() {
    std::printf("\n-- SMB1: 1-1 with enemies from all games (The Lost Levels' as guests) --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    const fs::path dir = FreshDir("smas_randomizer_check_smb1_guests");
    Rig r;
    if (!r.Boot(dir)) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    WaitInLevel(r, 1200);
    const GuestWalk w = WalkWithGuests(r, 1500, Input::kRight, 224, "smb1_guests",
                                       [&] { r.bus.Write8(0x7E07AE, 0x08); }); // the hurt timer
    char what[200];
    std::snprintf(what, sizeof what, "walking 1-1: guests drawn on %d frames, at most %d sprites on screen, from guest banks",
                  w.frames, w.most);
    Check(w.frames > 0 && w.most > 0 && w.wrongBank == 0, what);
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// SMB1 in 1-1 with an all-games record, the player in control.
bool EnterSmb1OneOne(Rig& r, const Randomizer::Record& rec, const fs::path& dir) {
    if (!r.Boot(dir)) return false;
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    return WaitInLevel(r, 1200);
}

// A tester's report (2026-10-19): SMB3's Bloopers could not swim up in SMB1's
// and The Lost Levels' water levels. CODE_28E654 moves one up only while
// $06B7 (in water) is set, from a water tile under it; the guest's level was
// air. SMB1's 2-2 with an SMB3 Blooper under Mario: having sunk, it pulses up
// at him.
void CheckGuestBlooperSwims() {
    std::printf("\n-- SMB3's Blooper as a guest in SMB1's water --\n");
    // (No enemy shuffle: the Blooper is the only guest on screen.)
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, {}, 5);
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_guest_blooper"))) return;
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x01, 0x01); // 2-2
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    const bool inLevel = WaitInLevel(r, 1200);
    for (int f = 0; f < 60; ++f) {
        r.bus.Write8(0x7E07AE, 0x08);
        r.Frame(0);
    }
    const bool water = inLevel && Wram(r, 0x005C) == 0x00; // Level_CurrentLevelType: water
    const int marioX = (Wram(r, 0x0078) << 8) | Wram(r, 0x0219);
    const bool spawned = water && r.cart->Smb1().DebugSpawnGuest(3, 0x62, marioX + 0x50, 0x80);
    int deepest = -1, rise = 0, frames = 0;
    for (int f = 0; f < 300 && spawned; ++f) {
        r.bus.Write8(0x7E07AE, 0x08); // (unhittable)
        r.Frame(0);
        int top = 9999;
        for (const auto& o : r.ppu.GuestObjs()) top = std::min<int>(top, o.y);
        if (top == 9999) continue;
        ++frames;
        // (It sinks first: SMB3's Blooper pulses up from where it has sunk to.)
        deepest = std::max(deepest, top);
        rise = std::max(rise, deepest - top);
    }
    char what[200];
    std::snprintf(what, sizeof what, "SMB1's 2-2 (underwater: %s): an SMB3 Blooper spawned under Mario swims up at him (up %d px from its lowest, line %d; %d frames)",
                  water ? "yes" : "no", rise, deepest, frames);
    Check(spawned && frames > 100 && rise >= 24, what);
}

void CheckSmb3GuestsInSmb1() {
    std::printf("\n-- SMB3's enemies as guests in SMB1's 1-1 --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    Check(((rec.enemyMap[4] >> Randomizer::kEnemyFlagGuestShift) & 0x08) != 0, "an all-games record now names SMB3 too");
    // SMB1's ground top is screen Y $D0 on 1-1's first screen: the cell an
    // enemy stands in is $C0.
    constexpr int kCellY = 0xC0;
    auto marioX = [](Rig& r) { return (Wram(r, 0x0078) << 8) | Wram(r, 0x0219); };
    {
        Rig r;
        bool died = false, drawn = false;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb3_in_smb1_hurt"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            Check(r.cart->Smb1().DebugSpawnGuest(3, 0x72, marioX(r) + 72, kCellY), "an SMB3 Goomba spawned beside Mario");
            for (int f = 0; f < 300 && !died; ++f) {
                r.Frame(0);
                drawn = drawn || !r.ppu.GuestObjs().empty();
                if (f == 20) r.Shot("smb3_goomba_in_smb1");
                died = Wram(r, 0x000F) != 0x08;
            }
        }
        Check(drawn && died, "it is drawn, walks into small Mario, and SMB1 hurts him");
    }
    {
        Rig r;
        bool bounced = false, hurt = false, wasFalling = false;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb3_in_smb1_stomp"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const int x = marioX(r) + 72;
            r.cart->Smb1().DebugSpawnGuest(3, 0x72, x, kCellY);
            r.Frame(0);
            r.bus.Write8(0x7E0078, static_cast<uint8_t>(x >> 8));
            r.bus.Write8(0x7E0219, static_cast<uint8_t>(x));
            r.bus.Write8(0x7E0237, 0x60);
            r.bus.Write8(0x7E00A0, 0x04);
            for (int f = 0; f < 120 && !bounced && !hurt; ++f) {
                r.Frame(0);
                const int8_t ySpeed = static_cast<int8_t>(Wram(r, 0x00A0));
                wasFalling = wasFalling || ySpeed > 0;
                bounced = wasFalling && ySpeed <= -3;
                hurt = Wram(r, 0x000F) != 0x08;
            }
        }
        Check(bounced && !hurt, "Mario dropped onto it bounces, unhurt (SMB3's own stomp test, CODE_27A322)");
    }
    {
        Rig r;
        int frames = 0;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb3_in_smb1_koopa"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            r.cart->Smb1().DebugSpawnGuest(3, 0x6D, marioX(r) + 120, kCellY); // a red Koopa
            for (int f = 0; f < 90; ++f) {
                r.bus.Write8(0x7E07AE, 0x08);
                r.Frame(0);
                frames += !r.ppu.GuestObjs().empty();
            }
            r.Shot("smb3_koopa_in_smb1");
        }
        Check(frames > 60, "an SMB3 red Koopa walks 1-1 (drawn on most frames)");
    }
    // The four Bros stay on SMB1's floor: from SMB3's lowest ground a Bro
    // only jumps up (CODE_22B2B8), and SMB1's floor is that ground in the
    // guest's band (they jumped down through it, off the stage).
    for (const uint8_t id : {0x81, 0x82, 0x86, 0x87}) {
        Rig r;
        int drawn = 0, gone = -1;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb3_bro_in_smb1"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            r.cart->Smb1().DebugSpawnGuest(3, id, marioX(r) + 110, kCellY);
            for (int f = 0; f < 1800 && gone < 0; ++f) {
                r.bus.Write8(0x7E07AE, 0x08); // (Mario cannot be hurt)
                r.Frame(0);
                drawn += !r.ppu.GuestObjs().empty();
                if (r.cart->DebugGuestDirector().Empty()) gone = f;
            }
        }
        char what[160];
        std::snprintf(what, sizeof what, "SMB3's Bro $%02X on 1-1's floor for 1800 frames (drawn on %d, gone at %d)", id, drawn, gone);
        Check(gone < 0 && drawn > 1700, what);
    }
}

void CheckSmb2uGuestsInSmb1() {
    std::printf("\n-- SMB2U's enemies as guests in SMB1's 1-1 (ridden, not carried) --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    Check(((rec.enemyMap[4] >> Randomizer::kEnemyFlagGuestShift) & 0x04) != 0, "an all-games record now names SMB2U too");
    constexpr int kCellY = 0xC0; // the cell an enemy stands in on 1-1's ground
    auto marioX = [](Rig& r) { return (Wram(r, 0x0078) << 8) | Wram(r, 0x0219); };
    {
        Rig r;
        bool died = false, drawn = false;
        int standsAt = 0;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb2u_in_smb1_hurt"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            Check(r.cart->Smb1().DebugSpawnGuest(2, 0x01, marioX(r) + 72, kCellY), "an SMB2 Shy Guy spawned beside Mario");
            for (int f = 0; f < 400 && !died; ++f) {
                r.Frame(0);
                drawn = drawn || !r.ppu.GuestObjs().empty();
                if (f == 30) r.Shot("smb2u_shyguy_in_smb1");
                if (f == 30) {
                    for (const auto& o : r.ppu.GuestObjs()) standsAt = std::max<int>(standsAt, o.y + (o.large ? 16 : 8));
                }
                died = Wram(r, 0x000F) != 0x08;
            }
        }
        Check(drawn && died, "it is drawn, walks into small Mario, and SMB1 hurts him");
        Check(standsAt == 208, "standing on 1-1's ground, its feet are drawn on line " + std::to_string(standsAt) + " (the ground's 208)");
    }
    {
        Rig r;
        int rodeFrames = 0, groundY = 0;
        bool hurt = false;
        int startX = 0, endX = 0;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb2u_in_smb1_ride"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            groundY = Wram(r, 0x0237); // standing on 1-1's ground
            const int x = marioX(r) + 72;
            r.cart->Smb1().DebugSpawnGuest(2, 0x01, x, kCellY);
            r.Frame(0);
            r.bus.Write8(0x7E0078, static_cast<uint8_t>(x >> 8));
            r.bus.Write8(0x7E0219, static_cast<uint8_t>(x));
            r.bus.Write8(0x7E0237, 0x80);
            r.bus.Write8(0x7E00A0, 0x04);
            for (int f = 0; f < 150; ++f) {
                r.Frame(0);
                hurt = hurt || Wram(r, 0x000F) != 0x08;
                const int y = Wram(r, 0x0237);
                if (f == 60) {
                    startX = marioX(r);
                    r.Shot("smb2u_ride_in_smb1");
                }
                if (f >= 60 && y <= groundY - 8 && Wram(r, 0x00BB) == 1) ++rodeFrames;
            }
            endX = marioX(r);
        }
        char what[200];
        std::snprintf(what, sizeof what,
                      "Mario dropped onto it stands on it: %d of 90 frames above the ground, carried %d px, unhurt (%s)",
                      rodeFrames, endX - startX, hurt ? "HURT" : "yes");
        Check(rodeFrames > 80 && endX != startX && !hurt, what);
    }
}

// A tester's report (2026-10-19): SMB1's and The Lost Levels' Mario did not
// stand on SMB3's Para-Beetles (the Parabuzzy, $9F) but died to them. Dropped
// onto one flying over 1-1, he rides it, unhurt.
void CheckGuestParabuzzyRide() {
    std::printf("\n-- SMB3's Para-Beetle as a guest in SMB1's 1-1: ridden --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    auto marioX = [](Rig& r) { return (Wram(r, 0x0078) << 8) | Wram(r, 0x0219); };
    Rig r;
    int rodeFrames = 0, groundY = 0, startX = 0, endX = 0;
    bool hurt = false, spawned = false;
    if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_parabuzzy_ride"))) {
        for (int f = 0; f < 20; ++f) r.Frame(0);
        groundY = Wram(r, 0x0237); // standing on 1-1's ground
        const int x = marioX(r) + 72;
        spawned = r.cart->Smb1().DebugSpawnGuest(3, 0x9F, x, 0x90); // flying over the ground
        for (int f = 0; f < 4; ++f) r.Frame(0);
        // Over it, falling.
        int beetleX = x;
        if (!r.ppu.GuestObjs().empty()) beetleX = ((Wram(r, 0x071A) << 8) | Wram(r, 0x071C)) + r.ppu.GuestObjs()[0].x;
        r.bus.Write8(0x7E0078, static_cast<uint8_t>(beetleX >> 8));
        r.bus.Write8(0x7E0219, static_cast<uint8_t>(beetleX));
        r.bus.Write8(0x7E0237, 0x50);
        r.bus.Write8(0x7E00A0, 0x02);
        for (int f = 0; f < 150; ++f) {
            r.Frame(0);
            hurt = hurt || Wram(r, 0x000F) != 0x08;
            const int y = Wram(r, 0x0237);
            if (f == 60) {
                startX = marioX(r);
                r.Shot("parabuzzy_ride_in_smb1");
            }
            if (f >= 60 && y <= groundY - 24 && Wram(r, 0x00BB) == 1) ++rodeFrames;
        }
        endX = marioX(r);
    }
    char what[220];
    std::snprintf(what, sizeof what,
                  "Mario dropped onto it (spawned: %s) stands on it: %d of 90 frames well above the ground, carried %d px, unhurt (%s)",
                  spawned ? "yes" : "no", rodeFrames, endX - startX, hurt ? "HURT" : "yes");
    Check(spawned && rodeFrames > 80 && endX != startX && !hurt, what);
}

void CheckGuestAttacks() {
    std::printf("\n-- The host's attacks against each guest game's enemies (in SMB1's 1-1) --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    struct Case {
        uint8_t game, id;
        const char* name;
    };
    const Case cases[] = {{1, 0x06, "a Lost Levels Goomba"}, {2, 0x01, "an SMB2 Shy Guy"}, {3, 0x72, "an SMB3 Goomba"}};
    for (const Case& c : cases) {
        Rig r;
        bool used = false;
        int points = 0;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_guest_attack"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const int camX = (Wram(r, 0x071A) << 8) | Wram(r, 0x071C);
            r.cart->Smb1().DebugSpawnGuest(c.game, c.id, camX + 160, 0xC0);
            for (int f = 0; f < 10; ++f) {
                r.bus.Write8(0x7E07AE, 0x08);
                r.Frame(0);
            }
            // A fireball over the guest's first drawn sprite, stepped once.
            const auto objs = r.ppu.GuestObjs();
            if (!objs.empty()) {
                Games::Guest::HostView view;
                view.cameraX = camX;
                view.player.x = camX + 8;
                view.player.y = 0x60;
                view.player.invulnerable = true;
                Games::Guest::Attack a;
                a.x = camX + objs[0].x;
                a.y = objs[0].y;
                a.width = 16;
                a.height = 16;
                a.id = 7;
                view.attacks.push_back(a);
                Games::Guest::Events events;
                r.cart->DebugGuestDirector().Step(view, events);
                used = std::find(events.attacksUsed.begin(), events.attacksUsed.end(), 7) != events.attacksUsed.end();
                points = events.points;
            }
        }
        char what[160];
        std::snprintf(what, sizeof what, "a fireball on %s kills it (%s, %d points)", c.name, used ? "used up" : "NOT used",
                      points);
        Check(used, what);
    }
}

void CheckGuestBuzzy() {
    std::printf("\n-- A Lost Levels Buzzy Beetle as a guest: fireproof, but not hammer- or shell-proof --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    using Kind = Games::Guest::Attack::Kind;
    struct Case {
        Kind kind;
        const char* name;
        bool dies;
    };
    const Case cases[] = {{Kind::Fireball, "a fireball", false}, {Kind::Hammer, "an SMB3 hammer", true},
                          {Kind::Shell, "a kicked shell", true}};
    for (const Case& c : cases) {
        Rig r;
        bool gone = false, hit = false;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_guest_buzzy"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const int camX = (Wram(r, 0x071A) << 8) | Wram(r, 0x071C);
            r.cart->Smb1().DebugSpawnGuest(1, 0x02, camX + 160, 0xC0); // The Lost Levels' Buzzy Beetle
            for (int f = 0; f < 10; ++f) {
                r.bus.Write8(0x7E07AE, 0x08);
                r.Frame(0);
            }
            const auto objs = r.ppu.GuestObjs();
            // The attack over the Buzzy, then 90 frames of the level going
            // on: a Buzzy knocked over falls away (its slot despawns).
            for (int f = 0; f < 91 && !objs.empty() && !gone; ++f) {
                Games::Guest::HostView view;
                view.cameraX = camX;
                view.player.x = camX + 8;
                view.player.y = 0x40;
                view.player.invulnerable = true;
                view.tileAt = [](int, int y) { return y >= 0xD0 ? Games::Guest::Tile::Solid : Games::Guest::Tile::Empty; };
                if (f == 0) {
                    Games::Guest::Attack a;
                    a.kind = c.kind;
                    a.x = camX + objs[0].x;
                    a.y = objs[0].y;
                    a.width = 16;
                    a.height = 16;
                    a.id = 7;
                    view.attacks.push_back(a);
                }
                Games::Guest::Events events;
                r.cart->DebugGuestDirector().Step(view, events);
                hit = hit || !events.attacksUsed.empty();
                gone = !events.despawned.empty();
            }
        }
        char what[160];
        std::snprintf(what, sizeof what, "%s on it: %s", c.name, gone ? "knocked over" : (hit ? "bounces off" : "missed"));
        Check(hit && gone == c.dies, what);
    }
}

void CheckGuestShellHitsHost() {
    std::printf("\n-- A guest's kicked shell against the host's own enemies (SMB1's 1-1) --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    Rig r;
    bool kicked = false, hit = false;
    if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_guest_shell"))) {
        for (int f = 0; f < 20; ++f) r.Frame(0);
        const int x = ((Wram(r, 0x0078) << 8) | Wram(r, 0x0219)) + 48;
        r.cart->Smb1().DebugSpawnGuest(1, 0x00, x, 0xC0); // a Lost Levels green Koopa
        r.Frame(0);
        // Dropped onto it: a shell.
        r.bus.Write8(0x7E0078, static_cast<uint8_t>(x >> 8));
        r.bus.Write8(0x7E0219, static_cast<uint8_t>(x));
        r.bus.Write8(0x7E0237, 0x80);
        r.bus.Write8(0x7E00A0, 0x04);
        // Back on the ground, then just left of the shell: a walk into it
        // kicks it. Each frame the Director is also stepped with a stand-in
        // host enemy across the screen, where a kicked shell must hit it.
        for (int f = 0; f < 120 && !(Wram(r, 0x0028) == 0 && Wram(r, 0x0237) >= 0xA0); ++f) r.Frame(0);
        r.bus.Write8(0x7E0219, static_cast<uint8_t>(x - 40));
        const int camX = (Wram(r, 0x071A) << 8) | Wram(r, 0x071C);
        for (int f = 0; f < 60 && !hit; ++f) {
            r.Frame(Input::kRight);
            Games::Guest::HostView view;
            view.cameraX = camX;
            view.player.x = camX + 8;
            view.player.y = 0x40;
            view.player.invulnerable = true;
            Games::Guest::HostEnemy e;
            e.x = camX;
            e.y = 0x80;
            e.width = 256;
            e.height = 0x60;
            e.id = 42;
            view.enemies.push_back(e);
            view.tileAt = [](int, int y) { return y >= 0xD0 ? Games::Guest::Tile::Solid : Games::Guest::Tile::Empty; };
            Games::Guest::Events events;
            r.cart->DebugGuestDirector().Step(view, events);
            kicked = kicked || events.kick;
            hit = std::find(events.enemiesHit.begin(), events.enemiesHit.end(), 42) != events.enemiesHit.end();
        }
    }
    Check(hit, "the kicked Koopa shell knocks over the host enemy in its path (Events::enemiesHit)");
}

void CheckSmb2uGuests() {
    std::printf("\n-- SMB2U: 1-1 with enemies from all games (SMB1's and The Lost Levels' as guests) --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(2, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    const fs::path dir = FreshDir("smas_randomizer_check_smb2u_guests");
    Rig r;
    if (!r.Boot(dir)) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x06, 0x03, 0x00); // 4-1: horizontal, and full of enemies
    for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) {
        r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    }
    const GuestWalk w = WalkWithGuests(r, 1500, Input::kRight, 224, "smb2u_guests",
                                       [&] { r.bus.Write8(0x7E0085, 0x20); }); // Player_HurtTimer
    char what[200];
    std::snprintf(what, sizeof what, "walking 4-1: guests drawn on %d frames, at most %d sprites on screen, from guest banks",
                  w.frames, w.most);
    Check(r.smb2LevelFrames >= 30 && w.frames > 0 && w.most > 0 && w.wrongBank == 0, what);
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
    r.reportChecks = true;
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
    Check(r.checks == std::vector<uint32_t>{Randomizer::LevelClearLocation(1, 9, 0)} &&
              Randomizer::LocationName(r.checks[0]) == "A-1",
          "the check is A-1's clear (world 9 in the catalogue, named A-1)");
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
    r->reportChecks = true;
    r->Frame(0); // Frame is what hands the game its options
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
    r->TakeChecks(); // DebugLeaveLevel runs outside Frame
    Check(r->checks == std::vector<uint32_t>{Randomizer::LevelClearLocation(2, 2, 1)},
          "the death checked nothing; the clear checked 3-2 (the content), once");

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

// SMB3's world 1 map, Mario walked onto 1-1's panel and A pressed: the
// level is loading.
bool EnterSmb3OneOne(Rig& r) {
    namespace Ram = Games::SMB3::Ram;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    bool onMap = false;
    for (int f = 0; f < 600 && !onMap; ++f) {
        r.Frame(0);
        onMap = w8(Ram::Overworld_CurrentProcess) == 0x0D;
    }
    if (!onMap) return false;
    for (uint16_t pad : {Input::kRight, Input::kRight, Input::kUp, Input::kUp}) r.Tap(pad, 20, 4);
    // A, then until the level loop runs (not long: 1-1's enemies walk in).
    const int before = r.smb3LevelFrames;
    for (int f = 0; f < 600 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
    return r.smb3LevelFrames >= before + 2;
}

void CheckSmb3Enemies() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: 1-1's enemies shuffled, the guests drawn with GuGFX --\n");
    Randomizer::GameSettings on;
    on.enemies = Randomizer::EnemyShuffle::OwnGame;
    bool listOk = true, rowsOk = true, anyChanged = false, drawn = false;
    int taggedFrames = 0, rowsMoved = 0;
    for (uint64_t seed = 1; seed <= 20 && !drawn; ++seed) {
        const auto rec = Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(on), seed);
        const fs::path dir = FreshDir("smas_randomizer_check_smb3_enemies");
        Rig r;
        if (!r.Boot(dir)) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, rec);
        if (!EnterSmb3OneOne(r)) {
            Check(false, "world 1's map");
            return;
        }
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        // The buffered list is the ROM's with each entry its pick.
        const uint32_t list = w8(Ram::Level_SpriteDataPtrLo) | (w8(Ram::Level_SpriteDataPtrLo + 1) << 8) |
                              (static_cast<uint32_t>(w8(Ram::Level_SpriteDataPtrLo + 2)) << 16);
        for (uint32_t y = 1; r.bus.Read8(list + y) != 0xFF && y < 0x300; y += 3) {
            const uint8_t rom = r.bus.Read8(list + y);
            const uint8_t want = Randomizer::PickEnemy(3, rec.enemyMap, rom, (list << 8) | y);
            listOk = listOk && w8(Ram::Level_SpriteListData + y) == want;
            anyChanged = anyChanged || want != rom;
            // A 32-pixel-tall pick (DATA_21B0FB set 2) in a 16-pixel enemy's
            // entry spawns a row higher, and the other way round a row lower.
            auto tall = [&](uint8_t e) { return (r.bus.Read8(0x21B0FB + e) >> 4) == 0x2 ? 1 : 0; };
            const uint8_t romRow = r.bus.Read8(list + y + 2);
            const int rows = tall(want) - tall(rom);
            const uint8_t wantRow = rows == 0 ? romRow : static_cast<uint8_t>(romRow - rows);
            rowsOk = rowsOk && w8(Ram::Level_SpriteListData + y + 2) == wantRow;
            rowsMoved += rows != 0;
        }
        // Walk right, hopping: a guest's OAM entries are tagged, and the
        // picture differs from the same OAM drawn from VRAM. The frame where
        // it differs most is the screenshot.
        int best = 0, bestTagged = 0;
        for (int f = 0; f < 900; ++f) {
            r.Frame(static_cast<uint16_t>(Input::kRight | ((f % 50) < 12 ? Input::kA : 0)));
            const std::array<uint8_t, 128> tags = r.ppu.ObjGuestTags();
            int tagged = 0;
            for (uint8_t t : tags) tagged += t != 0;
            if (tagged == 0) continue;
            ++taggedFrames;
            const int differ = GuestPixelsDiffer(r.ppu);
            if (differ > best) {
                best = differ;
                bestTagged = tagged;
                GuestShots(r.ppu, r.bus, r.hdma, r.irq, "smb3_guest");
            }
        }
        if (best > 0) {
            drawn = true;
            char what[200];
            std::snprintf(what, sizeof what,
                          "seed %llu: %d frames with guests' OAM entries tagged; at most %d on-screen pixels drawn "
                          "differently from VRAM's tiles and colours (%d entries tagged then)",
                          static_cast<unsigned long long>(seed), taggedFrames, best, bestTagged);
            Check(true, what);
        }
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    Check(listOk && anyChanged, "1-1's buffered sprite list holds each entry's pick, and some entries changed");
    // (Pool version 2 keeps tall and 16-pixel enemies apart, so a new
    // record moves no row: CheckSmb3TallPick has a version 1 record's.)
    Check(rowsOk, "and each entry's row is its enemy's (" + std::to_string(rowsMoved) + " moved)");
    Check(drawn, "within 20 seeds, a guest in 1-1 draws differently from its bank than from VRAM");

    // Normal mode: nothing tagged.
    const fs::path dir = FreshDir("smas_randomizer_check_smb3_plain");
    Rig r;
    r.Boot(dir);
    bool anyTag = false;
    if (EnterSmb3OneOne(r)) {
        for (int f = 0; f < 600; ++f) {
            r.Frame(static_cast<uint16_t>(Input::kRight | ((f % 50) < 12 ? Input::kA : 0)));
            for (uint8_t t : r.ppu.ObjGuestTags()) anyTag = anyTag || t != 0;
        }
    }
    Check(!anyTag, "Normal mode: 600 frames of 1-1, no OAM entry ever tagged");
    // World 8's filler panels pair 7-7's level with a list no level plays: a
    // Buzzy Beetle there is not at home in 7-7's setting ($01), whose sprite
    // regions lack its tiles. Its one home is setting $03's.
    const auto homes = Games::SMB3::SpriteHomes::Scan([&](uint32_t a) { return r.bus.Read8(a); });
    char buzzy[120];
    std::snprintf(buzzy, sizeof buzzy, "the Buzzy Beetle's homes are setting $03 alone (%016llX), not world 8's filler panels'",
                  static_cast<unsigned long long>(homes[0x70]));
    Check(homes[0x70] == uint64_t{1} << 0x03, buzzy);
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// A Bro or giant dealt a 16-pixel enemy's entry in 1-1 must stand on the
// floor: its feet (Y + 32) on a solid cell's top, not a tile into it, which is
// where it landed while the list kept the short enemy's row.
void CheckSmb3TallPick() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: a Bro dealt a Goomba's place stands on the floor --\n");
    // The pool's Bob-omb is a level's wind-up one ($55), not the lit one the
    // cannons fire ($50), whose fuse is burning from its first frame.
    Check(Randomizer::EnemyClassOf(3, 0x55) == Randomizer::EnemyClass::Land &&
              Randomizer::EnemyClassOf(3, 0x50) == Randomizer::EnemyClass::Kept,
          "the land pool's Bob-omb is $55, the wind-up one; $50, the cannons' lit one, stays out");
    Randomizer::GameSettings on;
    on.enemies = Randomizer::EnemyShuffle::OwnGame;
    auto tallId = [](Rig& r, uint8_t e) { return (r.bus.Read8(0x21B0FB + e) >> 4) == 0x2; };
    // 1-1's list, from a first run, then a seed that deals a tall enemy to one
    // of its Goombas ($72).
    uint32_t list = 0;
    {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb3_tall")) || !EnterSmb3OneOne(r)) {
            Check(false, "SMB3 1-1");
            return;
        }
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        list = w8(Ram::Level_SpriteDataPtrLo) | (w8(Ram::Level_SpriteDataPtrLo + 1) << 8) |
               (static_cast<uint32_t>(w8(Ram::Level_SpriteDataPtrLo + 2)) << 16);
        // The graphics scan reads worlds 1-8 only: the warp zone's panel
        // tables are not level pointers, and one of its entries once passed
        // for a level with graphics setting 13, giving the lit Bob-omb, the
        // Sledge and Fire Bros and others a false home there.
        const auto homes = Games::SMB3::SpriteHomes::Scan([&](uint32_t a) { return r.bus.Read8(a); });
        char what[160];
        std::snprintf(what, sizeof what, "the lit Bob-omb's only home is world 8's tanks (setting 21): homes $%llX",
                      static_cast<unsigned long long>(homes[0x50]));
        Check(homes[0x50] == (uint64_t{1} << 21), what);
        std::string homeless;
        for (int id = 0; id < 0x100; ++id) {
            if (Randomizer::EnemyKindOf(3, static_cast<uint8_t>(id)) != Randomizer::EnemyKind::Kept && homes[id] == 0) {
                homeless += " $" + std::to_string(id);
            }
        }
        Check(homeless.empty(), "every SMB3 enemy pool version 2 shuffles has a home level (its graphics)" +
                                    (homeless.empty() ? std::string() : ": not" + homeless));
    }
    Rig probe;
    probe.Boot(FreshDir("smas_randomizer_check_smb3_tall"));
    uint64_t seed = 0;
    uint8_t pick = 0;
    // The first Goomba in the list (the list is in X order): the one Mario
    // reaches first.
    uint32_t goomba = 0;
    for (uint32_t y = 1; probe.bus.Read8(list + y) != 0xFF && y < 0x300 && goomba == 0; y += 3) {
        if (probe.bus.Read8(list + y) == 0x72) goomba = y;
    }
    // A record made with pool version 1 (land and water), where a Goomba's
    // entry can get a Bro: version 2 keeps them apart.
    auto recordV1 = [&](uint64_t s) {
        auto rec = Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(on), s);
        rec.enemyMap[5] = 1;
        return rec;
    };
    for (uint64_t s = 1; s <= 400 && seed == 0 && goomba != 0; ++s) {
        const auto rec = recordV1(s);
        const uint8_t p = Randomizer::PickEnemy(3, rec.enemyMap, 0x72, (list << 8) | goomba);
        if (tallId(probe, p)) {
            seed = s;
            pick = p;
        }
    }
    if (seed == 0) {
        Check(false, "a seed dealing a tall enemy to one of 1-1's Goombas");
        return;
    }
    Rig r;
    r.Boot(FreshDir("smas_randomizer_check_smb3_tall"));
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, recordV1(seed));
    if (!EnterSmb3OneOne(r)) {
        Check(false, "SMB3 1-1 with the seed");
        return;
    }
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    int resting = 0, sunk = 0, spawned = -1;
    for (int f = 0; f < 1500 && resting < 30; ++f) {
        // Right until it is out (starred, so nothing on the way kills him),
        // then still, unstarred so he does not kill it.
        r.bus.Write8(0x7E0000u | Ram::Level_Player_StarPowerTimer, spawned < 0 ? 0xFF : 0x00);
        r.Frame(spawned < 0 ? Input::kRight : 0);
        for (uint32_t slot = 0; slot < 5; ++slot) {
            if (w8(Ram::Level_NorSpr_SpriteID + slot) != pick || w8(Ram::Level_NorSpr_CurrentStatus + slot) != 0x02) continue;
            if (spawned < 0) spawned = f;
            if (f < spawned + 10 || w8(Ram::Level_NorSpr_YSpeed + slot) != 0) continue;
            const int x = w8(Ram::Level_NorSpr_XPosLo + slot) | (w8(Ram::Level_NorSpr_XPosHi + slot) << 8);
            const int y = w8(Ram::Level_NorSpr_YPosLo + slot) | (w8(Ram::Level_NorSpr_YPosHi + slot) << 8);
            const Games::Guest::HostView v = r.cart->Smb3().DebugGuestHostView();
            const bool floor = v.tileAt(x + 8, y + 32) != Games::Guest::Tile::Empty;
            const bool inFloor = v.tileAt(x + 8, y + 31) != Games::Guest::Tile::Empty;
            ++resting;
            sunk += !floor || inFloor;
        }
    }
    char what[200];
    std::snprintf(what, sizeof what,
                  "seed %llu deals $%02X to 1-1's first Goomba (out on frame %d): on %d resting frames its feet are on "
                  "the floor's top, %d frames not",
                  static_cast<unsigned long long>(seed), pick, spawned, resting, sunk);
    Check(resting >= 10 && sunk == 0, what);
}

void CheckSmb3Guests() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: 1-1 with enemies from all games (SMB1 and The Lost Levels as guests) --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 3);
    Check(rec.enemyMap.size() == Randomizer::kEnemyMapSize && (rec.enemyMap[4] & Randomizer::kEnemyFlagAllGames) != 0 &&
              ((rec.enemyMap[4] >> Randomizer::kEnemyFlagGuestShift) & 0x03) == 0x03,
          "an all-games record names SMB1 and The Lost Levels as guest games");
    const fs::path dir = FreshDir("smas_randomizer_check_smb3_guests");
    Rig r;
    if (!r.Boot(dir)) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    if (!EnterSmb3OneOne(r)) {
        Check(false, "1-1");
        return;
    }
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    // Which of 1-1's entries went to a guest, from the ROM list.
    const uint32_t list = w8(Ram::Level_SpriteDataPtrLo) | (w8(Ram::Level_SpriteDataPtrLo + 1) << 8) |
                          (static_cast<uint32_t>(w8(Ram::Level_SpriteDataPtrLo + 2)) << 16);
    int guestEntries = 0;
    for (uint32_t y = 1; r.bus.Read8(list + y) != 0xFF && y < 0x300; y += 3) {
        const auto pick = Randomizer::PickEnemyAcross(3, rec.enemyMap, r.bus.Read8(list + y), (list << 8) | y);
        guestEntries += pick.game != 3;
    }
    char what[200];
    std::snprintf(what, sizeof what, "1-1's list gives %d of its entries to guests", guestEntries);
    Check(guestEntries > 0, what);
    int guestFrames = 0, most = 0, wrongBank = 0;
    for (int f = 0; f < 900; ++f) {
        // Blinking the whole way (the hurt timer), so the walk reaches every
        // guest: they leave an invulnerable player alone.
        r.bus.Write8(0x7E0000u | Ram::Level_Player_HurtTimer, 0x20);
        r.Frame(static_cast<uint16_t>(Input::kRight | ((f % 50) < 12 ? Input::kA : 0)));
        const auto& objs = r.ppu.GuestObjs();
        if (objs.empty()) continue;
        if (guestFrames == 30) r.Shot("smb3_guests_first");
        ++guestFrames;
        for (const auto& o : objs) wrongBank += o.bank < 12; // a guest game's bank (Guest::BankFor on)
        int onScreen = 0;
        for (const auto& o : objs) onScreen += o.y < 192 && o.x > -16 && o.x < 256;
        if (onScreen > most) {
            most = onScreen;
            r.Shot("smb3_guests");
        }
    }
    std::snprintf(what, sizeof what,
                  "walking 1-1: guests drawn on %d frames, at most %d of their sprites on screen at once, all "
                  "from guest games' banks",
                  guestFrames, most);
    Check(guestFrames > 0 && most > 0 && wrongBank == 0, what);
    std::error_code ec;
    fs::remove_all(dir, ec);

    // The guest's own contact rules, in SMB3's terms. An SMB1 Goomba
    // spawned on 1-1's ground (tile row 400) to the right of a standing,
    // small Mario walks into him: SMB1 calls that a hurt, SMB3 a death.
    {
        Rig h;
        h.Boot(FreshDir("smas_randomizer_check_smb3_guest_hurt"));
        h.save->SwitchMode(h.bus, SaveMode::Randomizer);
        h.save->Records().Put(0, rec);
        auto v8 = [&](uint32_t a) { return h.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        bool died = false;
        if (EnterSmb3OneOne(h)) {
            for (int f = 0; f < 30; ++f) h.Frame(0);
            const int mx = v8(Ram::Level_Player_XPosLo) | (v8(Ram::Level_Player_XPosHi) << 8);
            Check(h.cart->Smb3().DebugSpawnGuest(0, 0x06, mx + 64, 400), "an SMB1 Goomba spawned beside Mario");
            for (int f = 0; f < 300 && !died; ++f) {
                h.Frame(0);
                died = v8(Ram::Level_Player_DeathState) != 0;
            }
        }
        Check(died, "it walks into small Mario, and SMB3 kills him (CODE_27A4C7)");
    }
    // Mario dropped onto one: SMB1 calls that a stomp -- SMB3's stomp
    // bounce, and SMB1's 100 points.
    {
        Rig h;
        h.Boot(FreshDir("smas_randomizer_check_smb3_guest_stomp"));
        h.save->SwitchMode(h.bus, SaveMode::Randomizer);
        h.save->Records().Put(0, rec);
        auto v8 = [&](uint32_t a) { return h.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        bool bounced = false, died = false, wasFalling = false;
        int pointsSeen = 0;
        if (EnterSmb3OneOne(h)) {
            for (int f = 0; f < 30; ++f) h.Frame(0);
            const int mx = v8(Ram::Level_Player_XPosLo) | (v8(Ram::Level_Player_XPosHi) << 8);
            h.cart->Smb3().DebugSpawnGuest(0, 0x06, mx + 64, 400);
            h.Frame(0);
            // Mario above it, falling.
            const int x = mx + 64, y = 330;
            h.bus.Write8(0x7E0000u | Ram::Level_Player_XPosLo, static_cast<uint8_t>(x));
            h.bus.Write8(0x7E0000u | Ram::Level_Player_XPosHi, static_cast<uint8_t>(x >> 8));
            h.bus.Write8(0x7E0000u | Ram::Level_Player_YPosLo, static_cast<uint8_t>(y));
            h.bus.Write8(0x7E0000u | Ram::Level_Player_YPosHi, static_cast<uint8_t>(y >> 8));
            h.bus.Write8(0x7E0000u | Ram::Level_Player_YSpeed, 0x20);
            h.bus.Write8(0x7E00A6, 0x01);
            for (int f = 0; f < 120 && !bounced && !died; ++f) {
                h.Frame(0);
                const int8_t ySpeed = static_cast<int8_t>(v8(Ram::Level_Player_YSpeed));
                wasFalling = wasFalling || ySpeed > 0;
                bounced = wasFalling && ySpeed <= -0x30;
                died = v8(Ram::Level_Player_DeathState) != 0;
            }
            for (int f = 0; f < 60; ++f) h.Frame(0);
            // The score, in tens (PointsToGive is paid into it at once).
            pointsSeen = (v8(Ram::Level_Player_CurrentScoreHi) << 16) | (v8(Ram::Level_Player_CurrentScoreMid) << 8) |
                         v8(Ram::Level_Player_CurrentScoreLo);
        }
        char text[160];
        std::snprintf(text, sizeof text, "Mario falls onto it: he bounces (%s), is not hurt (%s), and SMB1's 100 points go to SMB3's score (%d x 10)",
                      bounced ? "yes" : "no", died ? "he died" : "no", pointsSeen);
        Check(bounced && !died && pointsSeen >= 10, text);
    }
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
    r2.reportChecks = true;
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
    Check(r2.checks == std::vector<uint32_t>{Randomizer::Smb3LevelClearLocation(0x2404)},
          "the check is 3-2's panel ($2404), not 1-1's: " + std::to_string(r2.checks.size()) + " reported");
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// SMB3's world 1 map, Mario put on the panel at (row, column) and A
// pressed, until the level loop runs.
bool EnterSmb3Panel(Rig& r, uint8_t row, uint8_t column) {
    namespace Ram = Games::SMB3::Ram;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    bool onMap = false;
    for (int f = 0; f < 600 && !onMap; ++f) {
        r.Frame(0);
        onMap = w8(Ram::Overworld_CurrentProcess) == 0x0D;
    }
    if (!onMap) return false;
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>(column << 4));
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, static_cast<uint8_t>(column >> 4));
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(row << 4));
    r.Frame(0);
    const int before = r.smb3LevelFrames;
    for (int f = 0; f < 600 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
    return r.smb3LevelFrames >= before + 2;
}

// The randomizer's level popup (UI/LevelPeek.cpp, the user's request
// 2026-10-20): on SMB3's map, the panel the player stands on names its slot,
// the content the file's level map puts there and where his figure is drawn;
// nothing inside a level.
void CheckLevelPeek() {
    std::printf("\n-- the level popup: SMB3's map panel under the player --\n");
    namespace Ram = Games::SMB3::Ram;
    Randomizer::GameSettings s;
    s.levels = Randomizer::LevelShuffle::AnyWorld;
    const Randomizer::Record rec = Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(s), 7);
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_level_peek"))) return;
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    bool onMap = false;
    for (int f = 0; f < 600 && !onMap; ++f) {
        r.Frame(0);
        onMap = w8(Ram::Overworld_CurrentProcess) == 0x0D;
    }
    // On 1-1's panel (row 2, column 4), standing.
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x40);
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
    for (int f = 0; f < 10; ++f) r.Frame(0);
    const auto peek = r.cart->Smb3().MapPanelUnderPlayer();
    const auto levels = Randomizer::Levels(3);
    int oneOne = -1;
    for (size_t i = 0; i < levels.size() && oneOne < 0; ++i) {
        if (levels[i].id == 0x0204) oneOne = static_cast<int>(i);
    }
    const int camera = w8(0x0210) | (w8(0x12) << 8);
    char what[260];
    std::snprintf(what, sizeof what,
                  "on the map (%s), standing on 1-1's panel: its slot %d (1-1's: %d), content %04X (the file's: %04X), "
                  "his figure at screen (%d, %d) (X $40 less the camera %d, Y $20)",
                  onMap ? "yes" : "no", peek ? peek->slot : -1, oneOne, peek ? peek->content : 0,
                  oneOne >= 0 && static_cast<size_t>(oneOne) < rec.levelMap.size() ? rec.levelMap[static_cast<size_t>(oneOne)] : 0,
                  peek ? peek->screenX : -1, peek ? peek->screenY : -1, camera);
    Check(onMap && peek && oneOne >= 0 && peek->slot == oneOne && peek->content == rec.levelMap[static_cast<size_t>(oneOne)] &&
              peek->screenX == 0x40 - camera && peek->screenY == 0x20,
          what);
    // Into the level: no popup.
    const int before = r.smb3LevelFrames;
    for (int f = 0; f < 600 && r.smb3LevelFrames < before + 30; ++f) r.Frame(f < 4 ? Input::kA : 0);
    Check(r.smb3LevelFrames >= before + 30 && !r.cart->Smb3().MapPanelUnderPlayer(), "inside the level: nothing to show");
}

void CheckCatalogue() {
    std::printf("\n-- the check catalogue (AP0) --\n");
    std::set<uint32_t> ids;
    bool named = true, unique = true;
    size_t counts[4] = {};
    size_t mushrooms = 0;
    for (uint8_t g = 0; g < 4; ++g) {
        for (const Randomizer::Location& l : Randomizer::Locations(g)) {
            unique = ids.insert(l.id).second && unique;
            named = named && !l.name.empty() && Randomizer::LocationGame(l.id) == g && Randomizer::IsLocation(l.id);
            const Randomizer::CheckKind kind = Randomizer::LocationKind(l.id);
            if (kind == Randomizer::CheckKind::Mushroom) {
                ++mushrooms; // scanned with the pickups (AP1.2b)
            } else if (!Randomizer::IsPickupKind(kind)) {
                ++counts[g]; // pickups: CheckPickupCatalogue
            }
        }
    }
    Check(mushrooms == 38, "SMB2U's subspace mushrooms: " + std::to_string(mushrooms) +
                               " (want 38: two a level, but one in 2-1 and in 6-2)");
    char what[200];
    std::snprintf(what, sizeof what,
                  "SMB1 %zu, The Lost Levels %zu, SMB2U %zu, SMB3 %zu locations besides the pickups (want 32, 52, 20, "
                  "91 + 66 + 15 + 1 + 7)",
                  counts[0], counts[1], counts[2], counts[3]);
    Check(counts[0] == 32 && counts[1] == 52 && counts[2] == 20 && counts[3] == 91 + 66 + 15 + 1 + 7, what);
    Check(unique && named, "every ID is unique, names its game and has a name");
    bool shuffleCovered = true;
    for (uint8_t g = 0; g < 4; ++g) {
        for (const Randomizer::LevelEntry& e : Randomizer::Levels(g)) {
            const uint32_t id = g == 3 ? Randomizer::Smb3LevelClearLocation(e.id) : Randomizer::LevelClearLocation(g, e.world, e.level);
            shuffleCovered = shuffleCovered && Randomizer::IsLocation(id);
        }
    }
    Check(shuffleCovered, "every level the shuffle can move is a level-clear location");
    Check(Randomizer::LocationName(Randomizer::LevelClearLocation(1, 12, 3)) == "D-4" &&
              Randomizer::LocationName(Randomizer::Smb3ChestLocation(0x6912, 2)) == "World 7 Toad House 3, right chest",
          "names: " + Randomizer::LocationName(Randomizer::LevelClearLocation(1, 12, 3)) + ", " +
              Randomizer::LocationName(Randomizer::Smb3ChestLocation(0x6912, 2)));

    // SMB3's panels against the cartridge's own tables (CODE_29BF84's).
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_catalogue"))) {
        Check(false, "boot");
        return;
    }
    auto r16 = [&](uint32_t a) { return r.bus.Read8(a) | (r.bus.Read8(a + 1) << 8); };
    std::map<uint16_t, uint8_t> tileset;
    std::vector<uint16_t> houses;
    for (uint32_t w = 0; w < 8; ++w) {
        const uint32_t yTable = 0x210000u | r16(0x21D87D + 2 * w), xTable = 0x210000u | r16(0x21D88F + 2 * w);
        for (uint32_t i = 0; i < xTable - yTable; ++i) {
            const uint8_t y = r.bus.Read8(yTable + i);
            const uint16_t panel = static_cast<uint16_t>((w << 12) | ((y >> 4) << 8) | r.bus.Read8(xTable + i));
            tileset[panel] = y & 0x0F;
            if ((y & 0x0F) == 0x07) houses.push_back(panel);
        }
    }
    Check(houses == Randomizer::Smb3ToadHouses(), "the Toad houses are exactly the tables' tileset-7 panels, in order (" +
                                                      std::to_string(houses.size()) + ")");
    bool levelsReal = true;
    for (const Randomizer::Location& l : Randomizer::Locations(3)) {
        if (Randomizer::LocationKind(l.id) != Randomizer::CheckKind::LevelClear) continue;
        const auto it = tileset.find(Randomizer::LocationPlace(l.id));
        levelsReal = levelsReal && it != tileset.end() && it->second != 0x07 && it->second != 0x0F;
    }
    Check(levelsReal, "every SMB3 level-clear panel is in the tables, and is neither a Toad house nor a spade game");

    // The Bros against the map-sprite tables CODE_29A700 loads: every Hammer,
    // Boomerang, Sledge and Fire Bro of worlds 1-8, and nothing else.
    std::set<uint32_t> bros;
    for (uint32_t w = 0; w < 8; ++w) {
        const uint32_t ids = 0x210000u | r16(0x21E3DD + 2 * w);
        for (uint8_t slot = 0; slot < 9; ++slot) {
            const uint8_t id = r.bus.Read8(ids + slot);
            if (id >= 0x03 && id <= 0x06) bros.insert(Randomizer::Smb3BattleLocation(static_cast<uint8_t>(w), slot));
        }
    }
    std::set<uint32_t> listed;
    for (const Randomizer::Location& l : Randomizer::Locations(3)) {
        if (Randomizer::LocationKind(l.id) == Randomizer::CheckKind::MapSprite) listed.insert(l.id);
    }
    Check(bros == listed, "the Bros are exactly the map-sprite tables' Hammer/Boomerang/Sledge/Fire Bros (" +
                              std::to_string(bros.size()) + ")");

    // The white Toad houses' trigger levels and the secret house's: every
    // panel level's sprite list (three bytes an entry from its second), for
    // the $D4 controller with bit 0 of its parameter clear, and sprite $07.
    std::set<uint32_t> special, listedSpecial;
    std::set<uint32_t> listsSeen;
    for (uint32_t w = 0; w < 8; ++w) {
        const uint32_t yTable = 0x210000u | r16(0x21D87D + 2 * w), xTable = 0x210000u | r16(0x21D88F + 2 * w);
        const uint32_t sTable = 0x210000u | r16(0x21D8A1 + 2 * w);
        for (uint32_t i = 0; i < xTable - yTable; ++i) {
            const uint8_t y = r.bus.Read8(yTable + i);
            const uint16_t panel = static_cast<uint16_t>((w << 12) | ((y >> 4) << 8) | r.bus.Read8(xTable + i));
            const uint32_t list = r.bus.Read8(sTable + 3 * i) | (r.bus.Read8(sTable + 3 * i + 1) << 8) |
                                  (static_cast<uint32_t>(r.bus.Read8(sTable + 3 * i + 2)) << 16);
            if ((y & 0x0F) == 0x07 || (y & 0x0F) == 0x0F || (list >> 16) == 0 || !listsSeen.insert(list).second) continue;
            for (uint32_t e = 1; r.bus.Read8(list + e) != 0xFF && e < 0x300; e += 3) {
                const uint8_t id = r.bus.Read8(list + e);
                if (id == 0xD4 && (r.bus.Read8(list + e + 2) & 0x01) == 0) special.insert(Randomizer::Smb3WhiteHouseLocation(panel));
                if (id == 0x07) special.insert(Randomizer::Smb3ChestLocation(panel, 1));
            }
        }
    }
    for (const Randomizer::Location& l : Randomizer::Locations(3)) {
        if (Randomizer::LocationKind(l.id) == Randomizer::CheckKind::WhiteToadHouse ||
            (Randomizer::LocationKind(l.id) == Randomizer::CheckKind::ToadHouseChest &&
             std::find(Randomizer::Smb3ToadHouses().begin(), Randomizer::Smb3ToadHouses().end(), Randomizer::LocationPlace(l.id)) ==
                 Randomizer::Smb3ToadHouses().end())) {
            listedSpecial.insert(l.id);
        }
    }
    Check(special == listedSpecial, "the white Toad houses and the secret one are exactly the levels whose sprite lists "
                                  "earn or hold one (" + std::to_string(special.size()) + ")");

    // The JSON the APWorld reads is these tables (Tools/CatalogExport).
    std::string committed;
    if (std::ifstream in{"Source/Randomizer/Catalog.json", std::ios::binary}) {
        committed.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    std::erase(committed, '\r');
    Check(!committed.empty() && committed == Randomizer::CatalogJson(),
          "Source/Randomizer/Catalog.json is current (else: CatalogExport Source/Randomizer/Catalog.json)");
}

// SMB3 from game select to `world`'s map (0-based), Mario under control.
bool Smb3ToMap(Rig& r, uint8_t world) {
    namespace Ram = Games::SMB3::Ram;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x08, world, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    for (int f = 0; f < 600; ++f) {
        r.Frame(0);
        if (w8(Ram::Overworld_CurrentProcess) == 0x0D && w8(Ram::Global_CurrentWorld) == world) return true;
    }
    return false;
}

// Mario put where map sprite `slot` stands: CODE_29B8F3 enters it.
bool Smb3EnterMapSprite(Rig& r, uint8_t slot) {
    namespace Ram = Games::SMB3::Ram;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, w8(Ram::Overworld_OWSpr_InitialYPosLo + slot));
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, w8(Ram::Overworld_OWSpr_InitialXPosHi + slot));
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, w8(Ram::Overworld_OWSpr_InitialXPosLo + slot));
    const int before = r.smb3LevelFrames;
    for (int f = 0; f < 900 && r.smb3LevelFrames < before + 2; ++f) r.Frame(0);
    return r.smb3LevelFrames >= before + 2;
}

// Stage a level's end as the level-shuffle test does: $0713 clear (a win)
// or set (a death), the loop's $14, and back to the map.
void Smb3StageExit(Rig& r, bool won) {
    namespace Ram = Games::SMB3::Ram;
    r.bus.Write8(0x7E0713, won ? 0x00 : 0x01);
    r.bus.Write8(0x7E0014, 0x01);
    for (int f = 0; f < 1500; ++f) {
        r.Frame(0);
        if (r.bus.Read8(0x7E0000u | Ram::Overworld_CurrentProcess) == 0x0D) break;
    }
}

void CheckSmb3MapSprites() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: a Hammer Bro's battle, and a level entered through its map sprite --\n");
    auto names = [](const std::vector<uint32_t>& ids) {
        std::string text;
        for (uint32_t id : ids) text += " [" + Randomizer::LocationName(id) + "]";
        return text;
    };
    {
        // World 1's Hammer Bro (slot 2): the battle is his, not the tile's.
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb3_bro"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.reportChecks = true;
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        const bool map = Smb3ToMap(r, 0);
        const bool in = map && w8(Ram::Overworld_OWSpr_SpriteID + 2) == 0x03 && Smb3EnterMapSprite(r, 2);
        const bool battle = in && w8(Ram::Overworld_OWSprIDBeingEntered) == 0x03;
        Smb3StageExit(r, true);
        Check(battle && r.checks == std::vector<uint32_t>{Randomizer::Smb3BattleLocation(0, 2)},
              std::string("world 1's Hammer Bro, entered from the map and beaten, is its own check:") + names(r.checks) +
                  (battle ? "" : " (NOT entered)"));
    }
    {
        // A death in the battle: nothing.
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb3_bro2"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.reportChecks = true;
        const bool in = Smb3ToMap(r, 0) && Smb3EnterMapSprite(r, 2);
        Smb3StageExit(r, false);
        Check(in && r.checks.empty(), "losing to him checks nothing: " + std::to_string(r.checks.size()) + " reported");
    }
    {
        // World 7's first Muncher stands on Muncher level 1's panel ($650D)
        // and plays its level. Dealt 7-1 by the shuffle, it plays 7-1, and the
        // check is 7-1's.
        const auto levels = Randomizer::Levels(3);
        auto indexOf = [&](uint16_t id) {
            for (size_t i = 0; i < levels.size(); ++i) {
                if (levels[i].id == id) return static_cast<uint16_t>(i);
            }
            return static_cast<uint16_t>(0xFFFF);
        };
        const uint16_t muncher = indexOf(0x650D), sevenOne = indexOf(0x6502);
        Randomizer::Record rec = Gen(3, Randomizer::LevelShuffle::AnyWorld, 1);
        for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
        rec.levelMap[muncher] = sevenOne;
        rec.levelMap[sevenOne] = muncher;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb3_muncher"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, rec);
        r.reportChecks = true;
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        const bool map = Smb3ToMap(r, 6);
        const bool isMuncher = map && w8(Ram::Overworld_OWSpr_SpriteID + 2) == 0x07;
        const bool in = isMuncher && Smb3EnterMapSprite(r, 2);
        const uint32_t level = w8(Ram::Level_PreviousLevelDataLo) | (w8(Ram::Level_PreviousLevelDataLo + 1) << 8) |
                               (static_cast<uint32_t>(w8(Ram::Level_PreviousLevelDataLo + 2)) << 16);
        char what[200];
        std::snprintf(what, sizeof what, "world 7's Muncher (map sprite $07%s) dealt 7-1 plays 7-1: level $%06X (want $248F75)",
                      isMuncher ? "" : ", NOT FOUND", level);
        Check(in && level == 0x248F75, what);
        Smb3StageExit(r, true);
        Check(r.checks == std::vector<uint32_t>{Randomizer::Smb3LevelClearLocation(0x6502)},
              "and clearing it checks 7-1:" + names(r.checks));
    }
}






// One walk of a guest Goomba over SMB3 1-2's terrain, with Mario walked to
// x `marioX` (the camera follows him, starred on the way past 1-2's own
// enemies), then kept behind the scenery so the Goomba leaves him alone,
// with 1-2's own sprites cleared every frame. Every frame from the 20th: its drawn feet against
// the ground's top at its centre (a slope's floor, else the first solid or
// platform cell), and each change of direction.
struct SlopeWalk {
    bool ok = false;
    int worst = 0, frames = 0, flips = 0, minX = 99999, maxX = -99999, minFeet = 9999, lastFeet = 0;
};

SlopeWalk WalkGuestOverSlopes(uint8_t guestGame, uint8_t guestId, int marioX, int spawnX, int spawnCellY, int frames, const char* shot) {
    namespace Ram = Games::SMB3::Ram;
    SlopeWalk w;
    Rig h;
    h.Boot(FreshDir("smas_randomizer_check_guest_slope"));
    h.save->SwitchMode(h.bus, SaveMode::Randomizer);
    h.save->Records().Put(0, Randomizer::Generate(3, Randomizer::kSettingsVersion, {}, 5));
    if (!EnterSmb3Panel(h, 0x2, 0x08)) return w;
    for (int f = 0; f < 30; ++f) h.Frame(0);
    auto put = [&](uint32_t a, uint8_t value) { h.bus.Write8(0x7E0000u | a, value); };
    auto px = [&] {
        return h.bus.Read8(0x7E0000u | Ram::Level_Player_XPosLo) | (h.bus.Read8(0x7E0000u | Ram::Level_Player_XPosHi) << 8);
    };
    // (Starred throughout, so 1-2's own enemies never kill him.)
    for (int f = 0; f < 300 && px() < marioX; ++f) {
        put(Ram::Level_Player_StarPowerTimer, 0xFF);
        h.Frame(Input::kRight);
    }
    for (int f = 0; f < 60; ++f) {
        put(Ram::Level_Player_BehindLayer1Flag, 0x01);
        for (uint32_t slot = 0; slot < 8; ++slot) put(Ram::Level_NorSpr_CurrentStatus + slot, 0x00); // 1-2's own enemies
        h.Frame(0);
    }
    Games::Guest::HostView v = h.cart->Smb3().DebugGuestHostView();
    auto ground = [&](int x) {
        for (int y = 240; y < 432; ++y) {
            const int slope = v.slopeAt ? v.slopeAt(x, y) : -1;
            if (slope >= 0) {
                if (y >= slope) return slope;
                continue;
            }
            const auto t = v.tileAt(x, y);
            if (t == Games::Guest::Tile::Solid || t == Games::Guest::Tile::Top) return y;
        }
        return -1;
    };
    if (!h.cart->Smb3().DebugSpawnGuest(guestGame, guestId, spawnX, spawnCellY)) return w;
    int lastX = -1, dir = 0;
    bool shotTaken = false;
    for (int f = 0; f < frames; ++f) {
        put(Ram::Level_Player_BehindLayer1Flag, 0x01);
        for (uint32_t slot = 0; slot < 8; ++slot) put(Ram::Level_NorSpr_CurrentStatus + slot, 0x00); // 1-2's own enemies
        h.Frame(0);
        const auto& objs = h.ppu.GuestObjs();
        if (objs.empty()) break; // gone off the screen
        // Its feet: the middle of the tiles along the drawing's bottom edge
        // (Ostro's head and neck reach ahead of them, and flip with it).
        int left = 9999, bottom = -9999;
        for (const auto& o : objs) {
            left = std::min<int>(left, o.x < -128 ? o.x + 512 : o.x); // a tile past the right edge wraps
            bottom = std::max<int>(bottom, o.y + (o.large ? 16 : 8));
        }
        int feetLeft = 9999, feetRight = -9999;
        for (const auto& o : objs) {
            const int size = o.large ? 16 : 8, ox = o.x < -128 ? o.x + 512 : o.x;
            if (o.y + size != bottom) continue;
            feetLeft = std::min(feetLeft, ox);
            feetRight = std::max(feetRight, ox + size);
        }
        v = h.cart->Smb3().DebugGuestHostView();
        const int x = (feetLeft + feetRight) / 2 + v.cameraX, feet = bottom + v.cameraY;
        if (f < 20) continue; // it lands first
        if (left > 240) break; // at the screen's right edge
        ++w.frames;
        w.worst = std::max(w.worst, std::abs(feet - ground(x)));
        w.minFeet = std::min(w.minFeet, feet);
        w.lastFeet = feet;
        w.minX = std::min(w.minX, x);
        w.maxX = std::max(w.maxX, x);
        if (lastX >= 0 && x != lastX) {
            const int d = x > lastX ? 1 : -1;
            if (dir != 0 && d != dir) ++w.flips;
            dir = d;
        }
        lastX = x;
        if (!shotTaken && f == 60) {
            h.Shot(shot);
            shotTaken = true;
        }
    }
    w.ok = true;
    return w;
}

// A tester's report (2026-10-19): big SMB3 Mario walked through SMB2's
// enemies with his lower tile and was hurt only by his upper one. Stands him
// still on 1-2's start, small or big, and walks an SMB2 Shy Guy into him.
struct GuestTouch {
    bool ok = false;
    int hurtFrame = -1;   // the first frame he was hurt
    int touchFrame = -1;  // the first frame the guest's drawing overlapped his box
    int overlapFrames = 0;
};
GuestTouch TouchGuestOnFlat(uint8_t powerUp, uint8_t guestGame, uint8_t guestId, bool log) {
    namespace Ram = Games::SMB3::Ram;
    GuestTouch t;
    Rig h;
    h.Boot(FreshDir("smas_randomizer_check_guest_touch"));
    h.save->SwitchMode(h.bus, SaveMode::Randomizer);
    h.save->Records().Put(0, Randomizer::Generate(3, Randomizer::kSettingsVersion, {}, 5));
    if (!EnterSmb3Panel(h, 0x2, 0x08)) return t;
    auto put = [&](uint32_t a, uint8_t value) { h.bus.Write8(0x7E0000u | a, value); };
    auto get = [&](uint32_t a) { return h.bus.Read8(0x7E0000u | a); };
    for (int f = 0; f < 90; ++f) {
        for (uint32_t slot = 0; slot < 8; ++slot) put(Ram::Level_NorSpr_CurrentStatus + slot, 0x00); // 1-2's own
        put(Ram::Level_Player_CurrentPowerUp, powerUp);
        h.Frame(0);
    }
    Games::Guest::HostView v = h.cart->Smb3().DebugGuestHostView();
    const int feet = v.player.y + v.player.height;
    if (!h.cart->Smb3().DebugSpawnGuest(guestGame, guestId, v.player.x + 72, feet - 16)) return t;
    t.ok = true;
    for (int f = 0; f < 240 && t.hurtFrame < 0; ++f) {
        for (uint32_t slot = 0; slot < 8; ++slot) put(Ram::Level_NorSpr_CurrentStatus + slot, 0x00);
        h.Frame(0);
        v = h.cart->Smb3().DebugGuestHostView();
        const auto& p = v.player;
        int left = 9999, right = -9999, top = 9999, bottom = -9999;
        for (const auto& o : h.ppu.GuestObjs()) {
            const int size = o.large ? 16 : 8, ox = (o.x < -128 ? o.x + 512 : o.x) + v.cameraX, oy = o.y + v.cameraY;
            left = std::min(left, ox), right = std::max(right, ox + size);
            top = std::min(top, oy), bottom = std::max(bottom, oy + size);
        }
        const bool overlap = left < p.x + p.width && right > p.x && top < p.y + p.height && bottom > p.y;
        if (overlap) {
            ++t.overlapFrames;
            if (t.touchFrame < 0) t.touchFrame = f;
        }
        const bool hurt = get(Ram::Level_Player_HurtTimer) != 0 || get(Ram::Level_Player_CurrentPowerUp) != powerUp ||
                          get(Ram::Level_Player_DeathState) != 0;
        if (log && (overlap || hurt)) {
            std::printf("  [touch p%u] f%d mario box x %d-%d y %d-%d, guest drawn x %d-%d y %d-%d%s\n", powerUp, f, p.x,
                        p.x + p.width, p.y, p.y + p.height, left, right, top, bottom, hurt ? "  HURT" : "");
        }
        if (hurt) t.hurtFrame = f;
    }
    return t;
}

// Tester's reports (2026-10-19): in SMB3's and SMB2's levels, kicked shells
// passed through guests of another game, and SMB2's POW left them alone.
// One guest on 1-2's flat start, Mario held back and unhittable; then a shell
// rolled at it (or nothing, the control). Knocked over, a guest falls away:
// its sprites leave the screen.
enum class ShellSource { None, Smb3Own, Smb1Koopa, SmbllKoopa };
struct ShellScene {
    bool ok = false;
    bool knocked = false; // a guest killed (the Director's count), the target, not the shell
    int frames = 0;
};
ShellScene Smb3ShellScene(ShellSource source, uint8_t guestGame, uint8_t guestId, bool log) {
    namespace Ram = Games::SMB3::Ram;
    ShellScene s;
    Rig h;
    h.Boot(FreshDir("smas_randomizer_check_guest_shells"));
    h.save->SwitchMode(h.bus, SaveMode::Randomizer);
    h.save->Records().Put(0, Randomizer::Generate(3, Randomizer::kSettingsVersion, {}, 5));
    if (!EnterSmb3Panel(h, 0x2, 0x08)) return s;
    auto put = [&](uint32_t a, uint8_t value) { h.bus.Write8(0x7E0000u | a, value); };
    auto hold = [&] {
        for (uint32_t slot = 0; slot < 8; ++slot) {
            if (source == ShellSource::Smb3Own && slot == 0) continue; // (the shell)
            put(Ram::Level_NorSpr_CurrentStatus + slot, 0x00); // 1-2's own
        }
        put(Ram::Level_Player_HurtTimer, 0x10);
    };
    for (int f = 0; f < 90; ++f) {
        hold();
        h.Frame(0);
    }
    Games::Guest::HostView v = h.cart->Smb3().DebugGuestHostView();
    const int feet = v.player.y + v.player.height + 2, guestX = v.player.x + 120;
    if (!h.cart->Smb3().DebugSpawnGuest(guestGame, guestId, guestX, feet - 16)) return s;
    for (int f = 0; f < 30; ++f) {
        hold();
        h.Frame(0);
    }
    if (source == ShellSource::Smb1Koopa || source == ShellSource::SmbllKoopa) {
        // A guest's green Koopa just ahead: dropped onto, it is a shell, and a
        // walk into it from the left kicks it right, at the guest.
        const int koopaX = v.player.x + 40;
        if (!h.cart->Smb3().DebugSpawnGuest(source == ShellSource::Smb1Koopa ? 0 : 1, 0x00, koopaX, feet - 16)) return s;
        auto clearOwn = [&] {
            for (uint32_t slot = 0; slot < 8; ++slot) put(Ram::Level_NorSpr_CurrentStatus + slot, 0x00);
        };
        for (int f = 0; f < 4; ++f) {
            clearOwn();
            put(Ram::Level_Player_HurtTimer, 0x10);
            h.Frame(0);
        }
        const int marioX = koopaX - 4, marioY = feet - 0x20 - 0x30;
        put(Ram::Level_Player_XPosLo, static_cast<uint8_t>(marioX));
        put(Ram::Level_Player_XPosHi, static_cast<uint8_t>(marioX >> 8));
        put(Ram::Level_Player_YPosLo, static_cast<uint8_t>(marioY));
        put(Ram::Level_Player_YPosHi, static_cast<uint8_t>(marioY >> 8));
        put(Ram::Level_Player_YSpeed, 0x30);
        put(Ram::Level_Player_HurtTimer, 0x00);
        for (int f = 0; f < 40; ++f) {
            clearOwn();
            h.Frame(0);
        }
        const int backX = koopaX - 0x18;
        put(Ram::Level_Player_XPosLo, static_cast<uint8_t>(backX));
        put(Ram::Level_Player_XPosHi, static_cast<uint8_t>(backX >> 8));
        for (int f = 0; f < 20; ++f) {
            clearOwn();
            h.Frame(Input::kRight);
        }
    }
    if (source == ShellSource::Smb3Own) {
        // A green Koopa's shell, kicked (status 5), rolling right at it.
        const int x = v.player.x + 40, y = feet - 16;
        put(Ram::Level_NorSpr_SpriteID, 0x6C);
        put(Ram::Level_NorSpr_XPosLo, static_cast<uint8_t>(x));
        put(Ram::Level_NorSpr_XPosHi, static_cast<uint8_t>(x >> 8));
        put(Ram::Level_NorSpr_YPosLo, static_cast<uint8_t>(y));
        put(Ram::Level_NorSpr_YPosHi, static_cast<uint8_t>(y >> 8));
        put(Ram::Level_NorSpr_XSpeed, 0x30);
        put(Ram::Level_NorSpr_CurrentStatus, 0x05);
    }
    s.ok = !h.ppu.GuestObjs().empty();
    const int killedBefore = h.cart->DebugGuestDirector().DebugKilled();
    for (int f = 0; f < 150 && s.ok && !s.knocked; ++f) {
        hold();
        h.Frame(0);
        ++s.frames;
        v = h.cart->Smb3().DebugGuestHostView();
        int top = 9999, minX = 9999;
        for (const auto& o : h.ppu.GuestObjs()) {
            top = std::min<int>(top, o.y);
            minX = std::min<int>(minX, o.x);
        }
        if (log && (f % 10 == 0)) {
            std::printf("  [shells] f%d guests %zu top %d x %d, shell st %02X x %d, $07B3 %02X\n", f, h.ppu.GuestObjs().size(), top,
                        minX, h.bus.Read8(0x7E0000u | Ram::Level_NorSpr_CurrentStatus),
                        h.bus.Read8(0x7E0000u | Ram::Level_NorSpr_XPosLo) | (h.bus.Read8(0x7E0000u | Ram::Level_NorSpr_XPosHi) << 8),
                        h.bus.Read8(0x7E0000u | 0x07B3));
        }
        s.knocked = h.cart->DebugGuestDirector().DebugKilled() > killedBefore;
    }
    return s;
}

// SMB2's 4-1, flattened, the player held unhittable, two guests on the
// ground ahead (an SMB1 Goomba and an SMB3 Goomba); a POW's shake (as its
// landing sets Level_ShakeLayer1Timer) or none. Returns the guests killed.
void FlattenSmb2(Rig& r, int feetRow, bool clearSprites); // (below)
int Smb2PowScene(bool pow) {
    namespace Ram = Games::SMB2U::Ram;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_guest_pow"))) return -1;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x06, 0x03, 0x00); // 4-1
    for (int f = 0; f < 3000 && r.smb2LevelFrames < 2; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    auto peek = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | a); };
    for (int f = 0; f < 400 && peek(0x0099) != 0; ++f) r.Frame(0); // he falls onto the ground
    const int feet = (peek(Ram::Player_YPosLo) | (peek(Ram::Player_YPosHi) << 8)) + 0x20;
    const int feetRow = ((peek(Ram::Player_YPosLo) + 0x20) >> 4) & 0x0F;
    auto hold = [&] {
        FlattenSmb2(r, feetRow, true);
        r.bus.Write8(0x7E0000u | Ram::Player_HurtTimer, 0x20);
    };
    for (int f = 0; f < 30; ++f) {
        hold();
        r.Frame(0);
    }
    const int x = peek(Ram::Player_XPosLo) | (peek(Ram::Player_XPosHi) << 8);
    if (!r.cart->Smb2u().DebugSpawnGuest(0, 0x06, x + 0x60, feet - 0x10) ||
        !r.cart->Smb2u().DebugSpawnGuest(3, 0x72, x + 0x90, feet - 0x10)) {
        return -1;
    }
    for (int f = 0; f < 30; ++f) {
        hold();
        r.Frame(0);
    }
    if (r.ppu.GuestObjs().empty()) return -1;
    const int before = r.cart->DebugGuestDirector().DebugKilled();
    if (pow) r.bus.Write8(0x7E0000u | Ram::Level_ShakeLayer1Timer, 0x20);
    // (A killed SMB3 sprite hops and falls out of the band before it is gone:
    // some 260 frames, since it dies as SMB3's kicked shell kills.)
    for (int f = 0; f < 400; ++f) {
        hold();
        r.Frame(0);
    }
    return r.cart->DebugGuestDirector().DebugKilled() - before;
}

// A tester's report (2026-10-19): SMB3's Mario could not grab SMB1's or SMB2's
// enemies in SMB3's levels. SMB3's side grab: Y held, he walks into a still
// shell (stomped from a guest Koopa) or an SMB2 Shy Guy and holds it, walks
// with it, and lets go: a shell is kicked (into an SMB2 Shy Guy further on), the
// Shy Guy thrown.
struct GrabScene {
    bool ok = false;
    int heldFrames = 0;     // frames he showed the carry pose with it at his hands
    bool lifted = false;    // it left with him (its sprites' X followed his)
    bool goneAhead = false; // let go: it moved off ahead of him
    bool killed = false;    // a guest knocked over after the let-go (the kicked shell's target)
};
GrabScene Smb3GrabScene(uint8_t game, uint8_t id, bool shell, bool holdY, bool log) {
    namespace Ram = Games::SMB3::Ram;
    GrabScene g;
    Rig h;
    h.Boot(FreshDir("smas_randomizer_check_guest_grab"));
    h.save->SwitchMode(h.bus, SaveMode::Randomizer);
    h.save->Records().Put(0, Randomizer::Generate(3, Randomizer::kSettingsVersion, {}, 5));
    if (!EnterSmb3Panel(h, 0x2, 0x04)) return g; // 1-1: flat ground from the start
    auto put = [&](uint32_t a, uint8_t value) { h.bus.Write8(0x7E0000u | a, value); };
    auto get = [&](uint32_t a) { return h.bus.Read8(0x7E0000u | a); };
    auto clearOwn = [&] {
        for (uint32_t slot = 0; slot < 8; ++slot) put(Ram::Level_NorSpr_CurrentStatus + slot, 0x00);
    };
    auto marioX = [&] { return get(Ram::Level_Player_XPosLo) | (get(Ram::Level_Player_XPosHi) << 8); };
    for (int f = 0; f < 90; ++f) {
        clearOwn();
        put(Ram::Level_Player_HurtTimer, 0x10);
        h.Frame(0);
    }
    Games::Guest::HostView v = h.cart->Smb3().DebugGuestHostView();
    const int feet = v.player.y + v.player.height + 2;
    const int thingX = v.player.x + 40;
    if (!h.cart->Smb3().DebugSpawnGuest(game, id, thingX, feet - 16)) return g;
    if (shell && !h.cart->Smb3().DebugSpawnGuest(2, 0x01, v.player.x + 170, feet - 16)) return g; // the kick's target
    for (int f = 0; f < 4; ++f) {
        clearOwn();
        put(Ram::Level_Player_HurtTimer, 0x10);
        h.Frame(0);
    }
    if (shell) {
        // Dropped onto the Koopa: a shell.
        const int marioY = feet - 0x20 - 0x30;
        put(Ram::Level_Player_XPosLo, static_cast<uint8_t>(thingX - 4));
        put(Ram::Level_Player_XPosHi, static_cast<uint8_t>((thingX - 4) >> 8));
        put(Ram::Level_Player_YPosLo, static_cast<uint8_t>(marioY));
        put(Ram::Level_Player_YPosHi, static_cast<uint8_t>(marioY >> 8));
        put(Ram::Level_Player_YSpeed, 0x30);
        put(Ram::Level_Player_HurtTimer, 0x00);
        for (int f = 0; f < 40; ++f) {
            clearOwn();
            h.Frame(0);
        }
    }
    // Back to its left, then into it -- Y held or not.
    const int backX = thingX - 0x1C;
    put(Ram::Level_Player_XPosLo, static_cast<uint8_t>(backX));
    put(Ram::Level_Player_XPosHi, static_cast<uint8_t>(backX >> 8));
    put(Ram::Level_Player_HurtTimer, 0x00);
    const uint16_t y = holdY ? Input::kY : 0;
    for (int f = 0; f < 16; ++f) {
        clearOwn();
        h.Frame(static_cast<uint16_t>(Input::kRight | y));
    }
    g.ok = !h.ppu.GuestObjs().empty();
    // Walking on with it (a held shell knocks over what it meets, as SMB3's
    // does: the kills count from here).
    const int killedBefore = h.cart->DebugGuestDirector().DebugKilled();
    const int startX = marioX();
    int thingStart = 9999;
    for (const auto& o : h.ppu.GuestObjs()) thingStart = std::min<int>(thingStart, o.x);
    for (int f = 0; f < 40; ++f) {
        clearOwn();
        h.Frame(static_cast<uint16_t>(Input::kRight | y));
        v = h.cart->Smb3().DebugGuestHostView();
        bool atHands = false;
        for (const auto& o : h.ppu.GuestObjs()) {
            const int ox = o.x + v.cameraX;
            atHands = atHands || std::abs(ox - v.player.carryX) <= 12;
        }
        if (get(Ram::Level_Player_CarryingSomethingFlag) != 0 && atHands) ++g.heldFrames;
        if (log && f % 8 == 0) {
            std::printf("  [grab] f%d mario %d carry %d,%d flag %u objs %zu first x %d\n", f, marioX(), v.player.carryX, v.player.carryY,
                        get(Ram::Level_Player_CarryingSomethingFlag), h.ppu.GuestObjs().size(),
                        h.ppu.GuestObjs().empty() ? -1 : h.ppu.GuestObjs()[0].x + v.cameraX);
        }
    }
    int thingNow = 9999;
    for (const auto& o : h.ppu.GuestObjs()) thingNow = std::min<int>(thingNow, o.x);
    g.lifted = marioX() - startX > 16 && thingNow - thingStart > 16;
    // Let go (not blinking: a hurt player drops what he holds): it leaves
    // ahead of him -- the thing he held, near his hands' height, and not the
    // shell's target further on.
    const int letGoX = marioX();
    const int handsY = v.player.carryY - v.cameraY;
    int heldX = 9999;
    for (const auto& o : h.ppu.GuestObjs()) {
        if (std::abs(o.x + v.cameraX - v.player.carryX) <= 16) heldX = std::min(heldX, o.x + v.cameraX);
    }
    for (int f = 0; f < 150; ++f) {
        clearOwn();
        h.Frame(0);
        v = h.cart->Smb3().DebugGuestHostView();
        for (const auto& o : h.ppu.GuestObjs()) {
            const int ox = o.x + v.cameraX;
            g.goneAhead = g.goneAhead || (heldX != 9999 && ox > heldX + 0x30 && ox > letGoX + 0x30 && std::abs(o.y - handsY) <= 0x30 &&
                                          f < 40);
        }
        if (log && f % 6 == 0) {
            std::printf("  [let go] f%d mario %d want %d objs %zu:", f, marioX(), v.player.wantsCarry ? 1 : 0, h.ppu.GuestObjs().size());
            for (const auto& o : h.ppu.GuestObjs()) std::printf(" %d,%d", o.x + v.cameraX, o.y);
            std::printf("\n");
        }
    }
    g.killed = h.cart->DebugGuestDirector().DebugKilled() > killedBefore;
    return g;
}

void CheckGuestGrabs() {
    std::printf("\n-- SMB3's grab: other games' enemies in SMB3 Mario's hands --\n");
    const bool log = std::getenv("SOUP_GUEST_GRAB") != nullptr;
    struct Case {
        uint8_t game, id;
        bool shell;
        const char* name;
    };
    const Case cases[] = {{0, 0x00, true, "an SMB1 green Koopa's shell"},
                          {1, 0x00, true, "a Lost Levels green Koopa's shell"},
                          {2, 0x01, false, "an SMB2 Shy Guy"}};
    for (const Case& c : cases) {
        const GrabScene held = Smb3GrabScene(c.game, c.id, c.shell, true, log);
        char what[260];
        std::snprintf(what, sizeof what,
                      "SMB3's 1-1: Y held, he walks into %s and holds it (%d of 40 frames at his hands, carried along: %s), "
                      "and lets go of it: off ahead of him (%s)%s",
                      c.name, held.heldFrames, held.lifted ? "yes" : "no", held.goneAhead ? "yes" : "no",
                      c.shell ? (held.killed ? ", the Shy Guy ahead knocked over" : ", the Shy Guy ahead NOT hit") : "");
        Check(held.ok && held.heldFrames >= 36 && held.lifted && held.goneAhead && (!c.shell || held.killed), what);
    }
    const GrabScene none = Smb3GrabScene(2, 0x01, false, false, log);
    char what[200];
    std::snprintf(what, sizeof what, "SMB3's 1-1: without Y, walking into an SMB2 Shy Guy picks nothing up (%d frames held)", none.heldFrames);
    Check(none.heldFrames == 0, what);
}

void CheckGuestShells() {
    std::printf("\n-- Kicked shells and POWs against guests of another game --\n");
    const bool log = std::getenv("SOUP_GUEST_SHELLS") != nullptr;
    struct Target {
        uint8_t game, id;
        const char* name;
    };
    const Target targets[] = {{0, 0x06, "an SMB1 Goomba"}, {2, 0x01, "an SMB2 Shy Guy"}};
    for (const Target& t : targets) {
        const ShellScene none = Smb3ShellScene(ShellSource::None, t.game, t.id, log);
        const ShellScene own = Smb3ShellScene(ShellSource::Smb3Own, t.game, t.id, log);
        char what[240];
        std::snprintf(what, sizeof what, "SMB3's 1-2: %s as a guest stays up with no shell (%s), and SMB3's own kicked shell knocks it over (%s, %d frames)",
                      t.name, none.ok && !none.knocked ? "yes" : "no", own.knocked ? "yes" : "no", own.frames);
        Check(none.ok && !none.knocked && own.ok && own.knocked, what);
        for (const ShellSource source : {ShellSource::Smb1Koopa, ShellSource::SmbllKoopa}) {
            const ShellScene guest = Smb3ShellScene(source, t.game, t.id, log);
            std::snprintf(what, sizeof what, "SMB3's 1-2: %s as a guest, %s green Koopa's shell kicked at it knocks it over (%s, %d frames)",
                          t.name, source == ShellSource::Smb1Koopa ? "an SMB1" : "a Lost Levels", guest.knocked ? "yes" : "no", guest.frames);
            Check(guest.ok && guest.knocked, what);
        }
    }
    const int calm = Smb2PowScene(false), shaken = Smb2PowScene(true);
    char what[200];
    std::snprintf(what, sizeof what, "SMB2's 4-1: an SMB1 and an SMB3 Goomba as guests on the ground -- none killed without a POW (%d), both by its shake (%d)",
                  calm, shaken);
    Check(calm == 0 && shaken == 2, what);
}

void CheckGuestTouchBySize() {
    std::printf("\n-- SMB3 as host: a guest enemy walking into Mario hurts him, small or big --\n");
    const bool log = std::getenv("SOUP_GUEST_TOUCH") != nullptr;
    struct Walker {
        uint8_t game, id;
        const char* name;
    };
    const Walker walkers[] = {{2, 0x01, "an SMB2 Shy Guy"}, {0, 0x06, "an SMB1 Goomba"}, {1, 0x06, "a Lost Levels Goomba"}};
    for (const Walker& w : walkers) {
        for (const uint8_t powerUp : {uint8_t{0}, uint8_t{1}}) {
            const GuestTouch t = TouchGuestOnFlat(powerUp, w.game, w.id, log);
            char what[220];
            std::snprintf(what, sizeof what,
                          "%s Mario, %s walking into him on flat ground: hurt on frame %d (touching from %d, "
                          "%d frames overlapping)",
                          powerUp ? "big" : "small", w.name, t.hurtFrame, t.touchFrame, t.overlapFrames);
            Check(t.ok && t.touchFrame >= 0 && t.hurtFrame >= 0 && t.hurtFrame <= t.touchFrame + 4, what); // (a box narrower than its picture)
        }
    }
}

void CheckSmbGuestOnSlopes() {
    std::printf("\n-- SMB3 as host: SMB1, Lost Levels and SMB2 enemies on 1-2's slopes --\n");
    struct Walker {
        uint8_t game, id;
        const char *who, *name;
        int slack; // how far its drawn feet may be from the ground
    };
    // Ostro (with its Shy Guy) is two tiles tall: its feet are 32 pixels
    // down, not 16, which once left it half (16 px) in the ground and walking
    // through pipes. Its drawing is not flush with its feet: on flat ground,
    // where SMB2U's own collision places it, the drawn feet are 4 px up.
    const Walker walkers[] = {{0, 0x06, "SMB1 Goomba", "smb1", 1},
                              {1, 0x06, "Lost Levels Goomba", "smbll", 1},
                              {2, 0x01, "SMB2 Shy Guy", "smb2", 1},
                              {2, 0x08, "SMB2 Ostro", "smb2_ostro", 5}};
    for (const Walker& walker : walkers) {
        const uint8_t guestGame = walker.game, id = walker.id;
        const char* who = walker.who;
        char what[300];
        // The second hill's 45-degree side (x 416-511, 320 down to 399), with
        // Mario stopped on the near side by the pipe on its top (the camera
        // at 196): up to the pipe, a turn, and back down to the screen's edge.
        const std::string name = walker.name;
        const SlopeWalk up = WalkGuestOverSlopes(guestGame, id, 0x1C0, 440, 320, 600, (name + "_on_slope").c_str());
        std::snprintf(what, sizeof what,
                      "%s on the 45-degree side: up from feet 344 to %d (the pipe turns it back), %d turn, down to %d "
                      "at x %d; its drawn feet within %d px of the ground on all %d frames",
                      who, up.minFeet, up.flips, up.lastFeet, up.maxX, up.worst, up.frames);
        Check(up.ok && up.minFeet <= 332 && up.flips == 1 && up.maxX >= 440 && up.lastFeet >= 344 &&
                  up.worst <= walker.slack,
              what);
        // The first hill's 22.5-degree side (x 128-191, 368 down to 399),
        // from the flat top between them, with the camera at the start.
        const SlopeWalk down = WalkGuestOverSlopes(guestGame, id, 0x10, 232, 352, 400, (name + "_down_slope").c_str());
        std::snprintf(what, sizeof what,
                      "%s down the 22.5-degree side: from x 232 to %d, its feet from 368 to %d, "
                      "%d turns, within %d px of the ground on all %d frames",
                      who, down.minX, down.lastFeet, down.flips, down.worst, down.frames);
        Check(down.ok && down.minX <= 100 && std::abs(down.lastFeet - 400) <= walker.slack - 1 && down.flips == 0 &&
                  down.worst <= walker.slack,
              what);
    }
    // A tester's report (2026-10-19): SMB2's Pokey, which SMB2 gives no
    // gravity, stood in the air where SMB3's list put it. Spawned 48 px over
    // the flat top, it falls onto it, then walks down the 22.5-degree side on
    // the ground. (Not the 45-degree side: four tiles tall, it would touch
    // the starred Mario parked there.)
    {
        const SlopeWalk pokey = WalkGuestOverSlopes(2, 0x1A, 0x10, 232, 352 - 0x30, 400, "smb2_pokey_falls_down_slope");
        char what[240];
        std::snprintf(what, sizeof what,
                      "SMB2 Pokey dropped 48 px over the flat top falls onto it and walks down the 22.5-degree side: from x 232 "
                      "to %d, its feet to %d, within %d px of the ground on all %d frames",
                      pokey.minX, pokey.lastFeet, pokey.worst, pokey.frames);
        Check(pokey.ok && pokey.minX <= 100 && std::abs(pokey.lastFeet - 400) <= 1 && pokey.worst <= 2, what);
    }
    // A red Koopa ($03) turns at a ledge -- SMB1's grid shows a slope as
    // open, so in guest mode a host slope under its feet is not one.
    for (uint8_t guestGame : {uint8_t{0}, uint8_t{1}}) {
        const SlopeWalk koopa = WalkGuestOverSlopes(guestGame, 0x03, 0x10, 232, 352, 400,
                                                    guestGame == 0 ? "smb1_red_koopa_down_slope" : "smbll_red_koopa_down_slope");
        char what[240];
        std::snprintf(what, sizeof what,
                      "%s red Koopa down the 22.5-degree side, not turning at its top: from x 232 to %d, feet to %d, "
                      "%d turns, within %d px of the ground on all %d frames",
                      guestGame == 0 ? "SMB1" : "Lost Levels", koopa.minX, koopa.lastFeet, koopa.flips, koopa.worst,
                      koopa.frames);
        Check(koopa.ok && koopa.minX <= 100 && koopa.lastFeet == 400 && koopa.flips == 0 && koopa.worst <= 1, what);
    }
}




// Into the one-chest house (SMB3_LevelData_SpecialToadHouse) and open its
// chest: walk off the ledge once Toad's message lets Mario go, stand on the
// middle chest, Y. True if the chest's item came out.
bool OpenSpecialHouseChest(Rig& r) {
    namespace Ram = Games::SMB3::Ram;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    for (int f = 0; f < 900 && w8(Ram::Level_Player_XPosLo) < 0x40; ++f) r.Frame(Input::kRight);
    for (int f = 0; f < 60; ++f) r.Frame(0);
    r.bus.Write8(0x7E0000u | Ram::Level_Player_XPosLo, 0x78);
    for (int f = 0; f < 10; ++f) r.Frame(0);
    r.Tap(Input::kY, 4, 2);
    return w8(Ram::Level_NorSpr_CurrentStatus) != 0 &&
           w8(Ram::Level_NorSpr_SpriteID) == Games::SMB3::Def::SpriteID_NorSpr035_ToadHouseChestItem;
}

void CheckSmb3SpecialHouses() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: a white Toad house earned by 1-4's coins, and 1-3's secret house --\n");
    auto names = [](const std::vector<uint32_t>& ids) {
        std::string text;
        for (uint32_t id : ids) text += " [" + Randomizer::LocationName(id) + "]";
        return text;
    };
    {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb3_white"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.reportChecks = true;
        r.toadHouseAllChests = true;
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        // 1-4, cleared with its 44 coins: the $D4 controller's goal met.
        const bool in = EnterSmb3Panel(r, 0x4, 0x0A);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        const bool controller = w8(0x7E3964) == 0x01 && w8(0x7E3965) == 0x2C;
        r.bus.Write8(0x7E3966, 0x2C);
        Smb3StageExit(r, true);
        int house = -1;
        for (int f = 0; f < 300 && house < 0; ++f) {
            r.Frame(0);
            for (uint8_t slot = 0; slot < 9 && house < 0; ++slot) {
                if (w8(Ram::Overworld_OWSpr_SpriteID + slot) == 0x0A) house = slot;
            }
        }
        const bool entered = house >= 0 && Smb3EnterMapSprite(r, static_cast<uint8_t>(house)) &&
                             w8(Ram::Global_TilesetFromHeader) == 0x07;
        const bool opened = entered && OpenSpecialHouseChest(r);
        for (int f = 0; f < 600 && w8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) r.Frame(0);
        char what[240];
        std::snprintf(what, sizeof what, "1-4 %s (its controller %s), the white house %s on the map, %s, chest %s:",
                      in ? "entered" : "NOT entered", controller ? "armed for 44 coins" : "NOT armed",
                      house >= 0 ? "raised" : "NOT raised", entered ? "entered" : "NOT entered", opened ? "opened" : "NOT opened");
        Check(opened && r.checks == std::vector<uint32_t>{Randomizer::Smb3LevelClearLocation(0x040A),
                                                          Randomizer::Smb3WhiteHouseLocation(0x040A)},
              what + names(r.checks));
    }
    // AP1.2b: the white house's check is its condition, met as the level
    // clears -- before, and without, the house -- and never short of coins.
    for (const uint8_t coins : {uint8_t{0x2C}, uint8_t{0x2B}}) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb3_white_clear"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.reportChecks = true;
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        const bool in = EnterSmb3Panel(r, 0x4, 0x0A);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        r.bus.Write8(0x7E3966, coins);
        Smb3StageExit(r, true);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        const bool earned = std::find(r.checks.begin(), r.checks.end(), Randomizer::Smb3WhiteHouseLocation(0x040A)) != r.checks.end();
        bool house = false;
        for (uint8_t slot = 0; slot < 9; ++slot) house = house || w8(Ram::Overworld_OWSpr_SpriteID + slot) == 0x0A;
        if (coins == 0x2C) {
            Check(in && earned, std::string("1-4 cleared with its 44 coins: the white house's check at the clear, the house ") +
                                    (house ? "not entered yet" : "not even raised yet") + ":" + names(r.checks));
        } else {
            Check(in && !earned && r.checks == std::vector<uint32_t>{Randomizer::Smb3LevelClearLocation(0x040A)},
                  "1-4 cleared with 43 coins: no white house check" + names(r.checks));
        }
    }
    // An earned house (its check on the file: 1-4 played somewhere else --
    // another game's slot, another panel) is raised on world 1's map on
    // 1-4's panel without 1-4 being played, and only in Archipelago mode.
    for (const bool ap : {true, false}) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb3_white_flag"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, ap ? SaveMode::Archipelago : SaveMode::Randomizer);
        r.reportChecks = true;
        r.toadHouseAllChests = ap;
        r.toadHouseApItems = ap;
        r.save->Records().MarkChecked(0, Randomizer::Smb3WhiteHouseLocation(0x040A));
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        const bool map = Smb3ToMap(r, 0);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        int house = -1;
        for (uint8_t slot = 0; slot < 9 && house < 0; ++slot) {
            if (w8(Ram::Overworld_OWSpr_SpriteID + slot) == 0x0A) house = slot;
        }
        const bool onPanel = house >= 0 && w8(Ram::Overworld_OWSpr_InitialYPosLo + house) == 0x40 &&
                             w8(Ram::Overworld_OWSpr_InitialXPosHi + house) == 0x00 &&
                             w8(Ram::Overworld_OWSpr_InitialXPosLo + house) == 0xA0 && w8(0x7E3970) == 0x01;
        if (ap) {
            Check(map && onPanel, std::string("Archipelago: 1-4's white house, earned elsewhere, is ") +
                                      (house < 0 ? "NOT raised" : onPanel ? "raised on 1-4's panel" : "raised in the wrong place") +
                                      " as world 1's map loads");
        } else {
            Check(map && house < 0, "Randomizer mode (the chests give their items): no house raised from the file");
        }
    }
    {
        // 1-3's secret house: 1-3's panel entered, with the room sprite $07's
        // warp leads to (SMB3_LevelData_SpecialToadHouse, chest item 1) loaded
        // in its place, so the check context is 1-3's, as in the warp.
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb3_secret"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.reportChecks = true;
        r.toadHouseAllChests = true;
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        bool house = Smb3ToMap(r, 0);
        r.cart->Smb3().DebugForceLevel(0x25968D, 0x000100, 0x07);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0xA0);
        r.Frame(0);
        const int before = r.smb3LevelFrames;
        for (int f = 0; f < 600 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
        house = house && r.smb3LevelFrames >= before + 2 && w8(Ram::Global_TilesetFromHeader) == 0x07;
        const bool opened = house && OpenSpecialHouseChest(r);
        for (int f = 0; f < 600 && w8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) r.Frame(0);
        const bool reported = std::find(r.checks.begin(), r.checks.end(), Randomizer::Smb3ChestLocation(0x020A, 1)) != r.checks.end();
        Check(opened && reported, std::string("1-3's secret house: ") + (house ? "entered from 1-3's panel" : "NOT entered") +
                                      ", its chest " + (opened ? "opened" : "NOT opened") + ":" + names(r.checks));
    }
}


// SMB3 1-1 entered from the map and cleared (staged), then A on its panel
// again: whether the level loads a second time.
bool Smb3ReenterOneOne(bool reentry, uint16_t panel = 0x0204, const std::vector<uint16_t>& levelMap = {}) {
    namespace Ram = Games::SMB3::Ram;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb3_reentry"))) return false;
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    if (!levelMap.empty()) {
        Randomizer::Record rec;
        rec.game = 3;
        rec.levelMap = levelMap;
        r.save->Records().Put(0, rec);
    }
    r.levelReentry = reentry;
    if (!EnterSmb3Panel(r, static_cast<uint8_t>(panel >> 8), static_cast<uint8_t>(panel & 0xFF))) return false;
    for (int f = 0; f < 30; ++f) r.Frame(0);
    Smb3StageExit(r, true);
    for (int f = 0; f < 120; ++f) r.Frame(0);
    const int before = r.smb3LevelFrames;
    for (int f = 0; f < 400 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
    return r.smb3LevelFrames >= before + 2;
}

uint16_t LevelIndexById(uint8_t game, uint16_t id);

void CheckSmb3Reentry() {
    std::printf("\n-- SMB3: a randomized run's cleared levels can be played again --\n");
    Check(!Smb3ReenterOneOne(false), "the cartridge: A on cleared 1-1's panel does nothing");
    Check(Smb3ReenterOneOne(true), "Options::levelReentry: A on it plays 1-1 again");
    // A tester's report (2026-10-03): 6-9's level in 1-5's slot, cleared,
    // could not be entered again. 1-5's panel is on the map's last row (Y $A0).
    const auto levels = Randomizer::Levels(3);
    std::vector<uint16_t> map(levels.size());
    for (uint16_t i = 0; i < map.size(); ++i) map[i] = i;
    std::swap(map[LevelIndexById(3, 0x0A04)], map[LevelIndexById(3, 0x5420)]);
    Check(Smb3ReenterOneOne(true, 0x0A04, map), "6-9 in 1-5's slot, on the map's last row: cleared, A plays it again");
    // The user's request (2026-10-22): a cleared fortress is rubble ($60;
    // $E3 on the sky's page), not a panel, and could not be entered again.
    Check(!Smb3ReenterOneOne(false, 0x0606), "the cartridge: A on World 1's cleared fortress (rubble) does nothing");
    Check(Smb3ReenterOneOne(true, 0x0606), "Options::levelReentry: A on World 1's cleared fortress plays it again");
    // And played again to its clear: back on the map, on its rubble.
    {
        namespace Ram = Games::SMB3::Ram;
        Rig r;
        bool first = false, second = false, back = false;
        uint8_t tile = 0, fortressTileset = 0;
        if (r.Boot(FreshDir("smas_randomizer_check_smb3_fortress_again"))) {
            r.save->SwitchMode(r.bus, SaveMode::Randomizer);
            r.levelReentry = true;
            auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
            first = EnterSmb3Panel(r, 0x06, 0x06);
            fortressTileset = w8(Ram::Global_TilesetFromHeader);
            for (int f = 0; f < 30; ++f) r.Frame(0);
            Smb3StageExit(r, true);
            for (int f = 0; f < 600 && w8(Ram::Overworld_CurrentProcess) != 0x0D; ++f) r.Frame(0);
            for (int f = 0; f < 120; ++f) r.Frame(0);
            const int before = r.smb3LevelFrames;
            for (int f = 0; f < 400 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
            second = r.smb3LevelFrames >= before + 2 && w8(Ram::Global_TilesetFromHeader) == fortressTileset;
            for (int f = 0; f < 30; ++f) r.Frame(0);
            Smb3StageExit(r, true);
            for (int f = 0; f < 600 && !back; ++f) {
                r.Frame(0);
                back = w8(Ram::Overworld_CurrentProcess) == 0x0D;
            }
            for (int f = 0; f < 120; ++f) r.Frame(0);
            tile = w8(Ram::Global_CurrentlyProcessedMap16TileLo);
        }
        char what[200];
        std::snprintf(what, sizeof what,
                      "World 1's fortress cleared, entered again (%s, tileset $%02X) and cleared again: back on the map (%s), on its rubble (tile $%02X)",
                      second ? "yes" : "no", fortressTileset, back ? "yes" : "no", tile);
        Check(first && second && back && tile == 0x60, what);
    }
}


// AP2 2c: the characters as Archipelago items -- the catalogue, the
// picker's rules (Randomizer::CharacterPicker, which UI/SaveModes.cpp runs),
// slot_data and the file's link, and the games' side: each game's intro, SMB2's
// select with its locks and the picker's cursor, and SMB1's preview playing
// the pick.
void CheckCharacterItems() {
    using Randomizer::Character;
    using Randomizer::CharacterPicker;
    std::printf("\n-- AP2 2c: the characters as items --\n");
    char what[300];
    // The catalogue: one item per character, in its own game, useful.
    int found = 0;
    bool useful = true;
    for (uint8_t g = 0; g < Randomizer::kGameCount; ++g) {
        for (const Randomizer::Item& it : Randomizer::Items(g)) {
            if (Randomizer::ItemKindOf(it.id) != Randomizer::ItemKind::Character) continue;
            ++found;
            const Character c = Randomizer::CharacterAt(g, static_cast<uint8_t>(Randomizer::ItemArg(it.id)));
            useful = useful && it.classification == Randomizer::ItemClassification::Useful && it.count == 1 &&
                     it.name == Randomizer::CharacterName(c) && Randomizer::CharacterGame(c) == g;
        }
    }
    std::snprintf(what, sizeof what, "every character is an item of his own game, useful, by his name (%d of 10)", found);
    Check(found == Randomizer::kCharacterCount && useful, what);
    auto item = [](Character c) {
        return Randomizer::MakeItem(Randomizer::CharacterGame(c), Randomizer::ItemKind::Character, Randomizer::CharacterIndex(c));
    };
    CharacterPicker::File f;
    f.characterItems = 1;
    f.unlocks = Randomizer::UnlocksFrom({item(Character::Smb1Luigi), item(Character::Smb3Mario), item(Character::Smb2Peach)});
    Check(f.unlocks.characters == ((1u << static_cast<int>(Character::Smb1Luigi)) | (1u << static_cast<int>(Character::Smb3Mario)) |
                                   (1u << static_cast<int>(Character::Smb2Peach))),
          "the unlocks hold the characters received");
    const std::vector<uint8_t> inSmb1 = Randomizer::PickableCharacters(f.unlocks, 0);
    Check(inSmb1 == std::vector<uint8_t>{static_cast<uint8_t>(Character::Smb1Mario), static_cast<uint8_t>(Character::Smb1Luigi),
                                         static_cast<uint8_t>(Character::Smb2Peach), static_cast<uint8_t>(Character::Smb3Mario)},
          "SMB1's levels: its own Mario first, then the received in the roster's order");

    // The rules.
    {
        CharacterPicker picker(1);
        Check(picker.Picked(f, 0) == static_cast<uint8_t>(Character::Smb1Mario) &&
                  picker.Picked(f, 3) == static_cast<uint8_t>(Character::Smb3Mario),
              "no intro yet, \"playing as\" each level's own Mario: SMB1's Mario in SMB1, and (not received) SMB3's own Mario in SMB3");
        CharacterPicker p2(1);
        CharacterPicker::File kept = f; // the file's "playing as", kept as the UI keeps it
        auto frame = [&](int step, uint64_t n) {
            const std::optional<int8_t> k = p2.Frame(kept, uint8_t{0}, step, -1, n);
            if (k) kept.playingAs = *k;
            return k;
        };
        std::optional<int8_t> keep = frame(0, 10);
        Check(!keep && p2.Picked(f, 0) == static_cast<uint8_t>(Character::Smb1Mario), "SMB1's preview opens on its own Mario");
        keep = frame(1, 11);
        Check(keep && *keep == static_cast<int8_t>(Character::Smb1Luigi) && p2.Picked(f, 0) == static_cast<uint8_t>(Character::Smb1Luigi),
              "R: SMB1's Luigi, kept as \"playing as\"");
        keep = frame(1, 12);
        keep = frame(1, 13);
        Check(keep && *keep == static_cast<int8_t>(Character::Smb3Mario), "R, R: past SMB2's Peach to SMB3's Mario");
        keep = frame(1, 14);
        Check(keep && *keep == -1 && p2.Picked(f, 0) == static_cast<uint8_t>(Character::Smb1Mario),
              "R again: round to SMB1's own Mario, kept as each level's own");
        keep = frame(-1, 15);
        Check(keep && *keep == static_cast<int8_t>(Character::Smb3Mario), "L: back to SMB3's Mario");
        p2.Frame(f, std::nullopt, 0, -1, 16);
        Check(p2.Picked(f, 2) == static_cast<uint8_t>(Character::Smb3Mario) && !p2.IntroGame(),
              "the intro over, the pick holds: SMB3's Mario plays an SMB2 level that follows (a detour)");
        CharacterPicker::File none = f;
        none.unlocks = Randomizer::Unlocks{};
        none.playingAs = static_cast<int8_t>(Character::Smb3Mario);
        CharacterPicker p3(1);
        p3.Frame(none, uint8_t{0}, 0, -1, 1);
        Check(p3.Picked(none, 0) == static_cast<uint8_t>(Character::Smb1Mario),
              "a \"playing as\" not received plays as the level's own Mario");
    }
    {
        CharacterPicker::File r = f;
        r.characterItems = 2;
        CharacterPicker picker(7);
        std::set<uint8_t> seen;
        bool kept = false;
        for (uint64_t i = 0; i < 200; ++i) {
            kept = kept || picker.Frame(r, uint8_t{0}, 0, -1, i * 2).has_value();
            seen.insert(picker.Picked(r, 0));
            picker.Frame(r, std::nullopt, 0, -1, i * 2 + 1);
        }
        kept = kept || picker.Frame(r, uint8_t{0}, 1, -1, 1000).has_value();
        std::snprintf(what, sizeof what, "random: each intro rolls among the allowed (%zu of 4 seen in 200), and an L/R choice is not kept", seen.size());
        Check(seen.size() == 4 && !kept, what);
        CharacterPicker d(9);
        std::set<uint8_t> detours;
        for (uint64_t i = 0; i < 100; ++i) detours.insert(d.ForDetour(r, 2, 10000 + i * 1000));
        d.Frame(r, uint8_t{3}, 0, -1, 500000);
        const uint8_t fromMap = d.Picked(r, 1);
        d.Frame(r, std::nullopt, 0, -1, 500001);
        bool held = true;
        for (int i = 0; i < 20; ++i) held = held && d.ForDetour(r, 1, 500100) == fromMap;
        std::snprintf(what, sizeof what, "random: a detour long after any intro rolls its own (%zu seen); one just after SMB3's map plays the map's pick",
                      detours.size());
        Check(detours.size() > 1 && held, what);
    }
    {
        CharacterPicker picker(1);
        Check(CharacterPicker::Smb2Selectable(f) == ((1u << 0) | (1u << 3)), "SMB2's select: Mario, and Peach received; Luigi and Toad locked");
        picker.Frame(f, uint8_t{2}, 0, 0, 1);
        picker.Frame(f, uint8_t{2}, 0, 3, 2);
        Check(picker.Picked(f, 2) == static_cast<uint8_t>(Character::Smb2Peach), "SMB2's own d-pad onto Peach picks her");
        picker.Frame(f, uint8_t{2}, 1, 3, 3);
        Check(picker.Picked(f, 2) == static_cast<uint8_t>(Character::Smb3Mario) && picker.Smb2Wanted() == -1,
              "R from Peach: SMB3's Mario, and the select's cursor left where it is");
        picker.Frame(f, uint8_t{2}, -1, 3, 4);
        picker.Frame(f, uint8_t{2}, -1, 3, 5);
        Check(picker.Picked(f, 2) == static_cast<uint8_t>(Character::Smb1Luigi), "L, L: SMB1's Luigi");
        picker.Frame(f, uint8_t{2}, -1, 3, 6);
        Check(picker.Picked(f, 2) == static_cast<uint8_t>(Character::Smb2Mario) && picker.Smb2Wanted() == 0,
              "L: SMB2's Mario, and the picker wants the select's cursor on him");
    }

    // slot_data's flag, the records and the file's link.
    {
        Randomizer::ArchipelagoRun run;
        std::string error;
        const bool parsed = Archipelago::ParseSlotData(
            R"({"format": 1, "seed": "3", "character_items": true, "games": {"0": {"random_character": true}}})", run, error);
        const std::vector<Randomizer::Record> recs = parsed ? Randomizer::RecordsFromArchipelago(run, error) : std::vector<Randomizer::Record>{};
        const auto st = recs.empty() ? std::nullopt : recs[0].DecodedSettings();
        Check(parsed && run.characterItems && st && !st->randomCharacter && recs[0].characterMap.empty(),
              "slot_data's character_items: read, and nothing dealt (the picker plays every level)");
        Randomizer::Store store;
        Randomizer::ArchipelagoLink link{"localhost:38281", "Me", "seed1", 5, 2};
        link.characterItems = 2;
        link.playingAs = static_cast<int8_t>(Character::Smb3Luigi);
        store.SetArchipelago(1, link);
        Randomizer::Store back;
        back.LoadFileTail(1, store.SaveFileTail(1));
        Check(back.Archipelago(1) && *back.Archipelago(1) == link, "the file's link keeps the character items and \"playing as\" (APST layout 3)");
    }

    // The games: each one's intro, as the Cartridge reports it.
    {
        Rig r;
        if (r.Boot(FreshDir("smas_randomizer_check_intro_smb1"))) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            int intros = 0;
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) { // Start until the game starts, then hands off
                r.Frame((f % 40) < 3 ? Input::kStart : 0);
                if (r.cart->TakeLevelIntro() == uint8_t{0}) ++intros;
            }
            for (int f = 0; f < 300; ++f) {
                r.Frame(0);
                if (r.cart->TakeLevelIntro() == uint8_t{0}) ++intros;
            }
            std::snprintf(what, sizeof what, "SMB1: its level preview is an intro (%d frames)", intros);
            Check(intros > 60, what);
        }
    }
    {
        Rig r;
        if (r.Boot(FreshDir("smas_randomizer_check_intro_smb3")) && Smb3ToMap(r, 0)) {
            int intros = 0;
            for (int f = 0; f < 60; ++f) {
                r.Frame(0);
                if (r.cart->TakeLevelIntro() == uint8_t{3}) ++intros;
            }
            std::snprintf(what, sizeof what, "SMB3: its map is an intro (%d of 60 frames)", intros);
            Check(intros > 50, what);
        }
    }
    // SMB2's select: locked characters passed over, and the picker's cursor.
    {
        namespace Ram = Games::SMB2U::Ram;
        Rig r;
        r.smb2Selectable = (1u << 0) | (1u << 3); // Mario and Peach
        if (r.Boot(FreshDir("smas_randomizer_check_intro_smb2"))) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
            int intros = 0;
            for (int f = 0; f < 3000 && intros == 0; ++f) { // into the select, then hands off
                r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
                if (r.cart->TakeLevelIntro() == uint8_t{2}) ++intros;
            }
            for (int f = 0; f < 40; ++f) {
                r.Frame(0);
                if (r.cart->TakeLevelIntro() == uint8_t{2}) ++intros;
            }
            auto cursor = [&] { return Games::SMB2U::Game::CharacterGfxSet(r.bus.Read8(0x7E0000u | Ram::Player_CharacterGFXSet) & 3); };
            std::set<uint8_t> visited;
            for (int i = 0; i < 12; ++i) {
                r.Frame(Input::kRight);
                r.Frame(0);
                r.Frame(0);
                visited.insert(cursor());
            }
            for (int i = 0; i < 12; ++i) {
                r.Frame(Input::kLeft);
                r.Frame(0);
                r.Frame(0);
                visited.insert(cursor());
            }
            std::snprintf(what, sizeof what, "SMB2: its select is an intro (%d frames), and its d-pad stops on Mario and Peach alone (%zu seen)",
                          intros, visited.size());
            Check(intros >= 30 && visited == std::set<uint8_t>{0, 3}, what);
            r.smb2SelectWanted = 0;
            for (int f = 0; f < 4; ++f) r.Frame(0);
            const uint8_t mario = cursor();
            r.smb2SelectWanted = 3;
            for (int f = 0; f < 4; ++f) r.Frame(0);
            std::snprintf(what, sizeof what, "SMB2: the picker moves the select's cursor (Mario %u, then Peach %u)", mario, cursor());
            Check(mario == 0 && cursor() == 3, what);
        }
    }
    // SMB1's preview plays the pick: his Luigi chosen there is the level's.
    {
        Rig r;
        r.smb1Slots.assign(Randomizer::Levels(0).size(), 0);
        if (r.Boot(FreshDir("smas_randomizer_check_intro_luigi"))) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            bool preview = false;
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            for (int f = 0; f < 600 && Wram(r, 0x073C) != 0x07; ++f) {
                r.Frame(0);
                preview = preview || r.cart->TakeLevelIntro() == uint8_t{0};
            }
            for (int f = 0; f < 20; ++f) r.Frame(0); // into the preview's wait
            const uint8_t before = Wram(r, 0x0753);
            r.smb1Slots.assign(Randomizer::Levels(0).size(), 1); // the picker's R: SMB1's Luigi
            for (int f = 0; f < 4; ++f) r.Frame(0);
            std::snprintf(what, sizeof what, "SMB1: Luigi picked during the preview is the level's ($0753 %u -> %u, $0EC2 %u)", before,
                          Wram(r, 0x0753), Wram(r, 0x0EC2));
            Check(preview && before == 0 && Wram(r, 0x0753) == 1 && Wram(r, 0x0EC2) == 1, what);
        }
    }
}

// --- the check catalogue's pickups: the scanner ------------------------------
//
// Every reachable area of each game, loaded by the game's own loader, and
// every coin, block and grass patch in it (Randomizer/Checks.h, Pickup).
// --scan-pickups writes the result as Source/Randomizer/Generated/Pickups.inc;
// the full run re-scans and fails when the file is stale.

// SMB1 and The Lost Levels: the level table's areas, and the areas their
// sprite lists' $xE entries lead to; each scrolled through with the column
// pipeline, its two-screen ring read at every step.
struct SmbScanGame {
    uint8_t game;
    uint8_t gameX2; // Cartridge's launch code
    int worlds;
    int firstHardWorld; // -1: none
    uint32_t levelRelPtrs, levelIds, worldLevelIndex, spriteRel, spriteLo, spriteHi;
    std::vector<uint8_t> coins, blocks;
    std::vector<uint8_t> bricks; // the plain bricks, per level type (DATA_03AB5E / its SMBLL twin)
};

// One scanned area, for ScanSmbAreas' caller (the schematics): its area
// byte, the level that reaches it, whether it is a water area, where the
// player stood when it loaded (column, buffer row; negative above the
// level), its metatiles (column << 4 | buffer row, row 0 at Y $20) and its
// pickups.
struct SmbScannedArea {
    uint8_t area = 0, world = 0, display = 0;
    bool hard = false, bonus = false, water = false;
    int startColumn = 0, startRow = 0;
    const std::map<uint32_t, uint8_t>* tiles = nullptr;
    std::vector<Randomizer::Pickup> pickups;
};
using SmbAreaVisitor = std::function<void(const SmbScanGame&, const SmbScannedArea&)>;

template <typename GameT>
std::vector<Randomizer::Pickup> ScanSmbAreas(Rig& r, GameT& game, const SmbScanGame& g, const SmbAreaVisitor& visit = {}) {
    struct Visit {
        uint8_t area, world, level, display, catalogue;
        bool hard, bonus;
    };
    std::vector<Visit> queue;
    std::set<uint32_t> queued; // area << 1 | hard
    auto read8 = [&](uint32_t a) { return r.bus.Read8(a); };
    auto enqueue = [&](const Visit& v) {
        // Bit 7 of an area byte is not part of the area (LoadLevelHeader
        // reads bits 0-6), so $C2 and $42 are one room.
        if (queued.insert((static_cast<uint32_t>(v.area & 0x7F) << 1) | (v.hard ? 1u : 0u)).second) queue.push_back(v);
    };
    for (int w = 0; w < g.worlds; ++w) {
        const uint8_t base = read8(g.levelRelPtrs + static_cast<uint32_t>(w));
        const uint8_t last = read8(g.worldLevelIndex + static_cast<uint32_t>(w * 4 + 3));
        for (uint8_t j = 0; j <= last; ++j) {
            uint8_t display = 0;
            while (display < 3 && read8(g.worldLevelIndex + static_cast<uint32_t>(w * 4 + display)) < j) ++display;
            const bool main = read8(g.worldLevelIndex + static_cast<uint32_t>(w * 4 + display)) == j;
            const bool hard = g.firstHardWorld >= 0 && w >= g.firstHardWorld;
            enqueue({read8(g.levelIds + base + j), static_cast<uint8_t>(w), j, display,
                     static_cast<uint8_t>(w * 4 + display), hard, !main});
        }
    }
    std::map<uint32_t, Randomizer::Pickup> found; // by ID: the first area to hold it names it
    for (size_t q = 0; q < queue.size(); ++q) {
        const Visit v = queue[q];
        game.DebugEnterArea(v.area, v.world, v.level, v.display, v.hard);
        bool in = false;
        for (int f = 0; f < 900 && !in; ++f) {
            r.Frame(0);
            in = game.GameMode() == 0x01 && game.CurrentState() == 0x03;
        }
        if (!in) {
            std::printf("  scan: game %u area $%02X did not load\n", g.game, v.area);
            continue;
        }
        const int startX = (game.DebugPeekRam(0x0078) << 8) | game.DebugPeekRam(0x0219);
        const int startY = game.DebugPeekRam(0x00BB) == 0x01 ? game.DebugPeekRam(0x0237) : -0x20;
        const bool water = game.DebugPeekRam(0x005C) == 0x00; // CurrentLevelType 0
        if (std::getenv("SCAN_PROGRESS")) {
            std::printf("  scan: game %u area $%02X (world %u, level %u%s)\n", g.game, v.area, v.world + 1u,
                        v.display + 1u, v.bonus ? ", bonus" : "");
            std::fflush(stdout);
        }
        // Scroll it through, reading the ring each step; a column's tiles
        // are the ones it was built with.
        std::map<uint32_t, uint8_t> tiles; // column << 4 | row
        for (int step = 0; step < 40 * 16; ++step) {
            const int next = game.DebugPipelineColumn();
            const uint8_t slotNext = game.DebugPipelineRingSlot();
            for (int back = 1; back <= 32; ++back) {
                const int column = next - back;
                if (column < 0) break;
                const uint8_t slot = static_cast<uint8_t>((slotNext - back) & 0x1F);
                const uint16_t offset = static_cast<uint16_t>((slot < 16 ? slot : 0xD0 + (slot - 16)));
                for (uint8_t row = 0; row < 13; ++row) {
                    const uint32_t key = (static_cast<uint32_t>(column) << 4) | row;
                    if (!tiles.count(key)) tiles[key] = game.DebugPeekRam(static_cast<uint16_t>(0x0500 + offset + row * 16));
                }
            }
            game.DebugScrollOneMetatile();
            game.DebugRunVBlank(); // the stripes and layer queues drained, as between frames
        }
        SmbScannedArea scanned{static_cast<uint8_t>(v.area & 0x7F), v.world, v.display, v.hard, v.bonus, water,
                               (startX + 8) >> 4, (startY + 0x18 - 0x20) >> 4, &tiles, {}}; // (his Y: a 32-pixel box's top)
        for (const auto& [key, tile] : tiles) {
            const bool coin = std::find(g.coins.begin(), g.coins.end(), tile) != g.coins.end();
            const bool block = std::find(g.blocks.begin(), g.blocks.end(), tile) != g.blocks.end();
            if (!coin && !block) continue;
            Randomizer::Pickup p{g.game, coin ? Randomizer::CheckKind::Coin : Randomizer::CheckKind::Block,
                                 static_cast<uint8_t>(v.area & 0x7F),
                                 static_cast<uint16_t>(key), v.hard, tile, v.catalogue, v.bonus};
            found.emplace(p.Id(), p);
            scanned.pickups.push_back(p);
        }
        if (visit) visit(g, scanned);
        // The areas its sprite list's $xE entries lead to, in this world.
        const uint8_t type = static_cast<uint8_t>((v.area & 0x60) >> 5);
        const uint8_t index = static_cast<uint8_t>(read8(g.spriteRel + type) + (v.area & 0x1F));
        const uint32_t list = read8(g.spriteLo + index) | (read8(g.spriteHi + index) << 8) | (g.spriteLo & 0xFF0000);
        for (uint32_t y = 0; y < 0x400 && read8(list + y) != 0xFF;) {
            const uint8_t first = read8(list + y);
            if ((first & 0x0F) != 0x0E) {
                y += 2;
                continue;
            }
            const uint8_t target = read8(list + y + 1);
            uint8_t world = static_cast<uint8_t>(read8(list + y + 2) >> 5);
            bool applies;
            if (g.game == 1) {
                applies = v.world == 8 || static_cast<uint8_t>(world + (v.hard ? 9 : 0)) == v.world;
            } else {
                applies = world == v.world;
            }
            if (applies) enqueue({target, v.world, v.level, v.display, v.catalogue, v.hard, true});
            y += 3;
        }
    }
    std::vector<Randomizer::Pickup> out;
    for (const auto& [id, p] : found) out.push_back(p);
    std::printf("  scan: %s, %zu areas, %zu pickups\n", g.game == 0 ? "SMB1" : "The Lost Levels", queue.size(), out.size());
    return out;
}

std::vector<Randomizer::Pickup> ScanSmb1Pickups(const SmbAreaVisitor& visit = {}) {
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_scan_smb1"))) return {};
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    WaitInLevel(r, 1200);
    namespace S = Games::SMB1;
    const SmbScanGame g{0, 0x02, 8, -1, S::kROM_LevelData_LevelIDRelativePtrs, S::kROM_LevelData_LevelIDsAndTileset,
                        S::kROM_WorldLevelIndexTable, S::kROM_LevelData_SpriteDataRelativePtrs,
                        S::kROM_LevelData_SpriteDataPtrs_Lo, S::kROM_LevelData_SpriteDataPtrs_Hi,
                        {0xE9, 0xEA},
                        {0xE8, 0xE7, 0x62, 0x63, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x60, 0x61},
                        {0x26, 0x51, 0x52, 0x8C}};
    return ScanSmbAreas(r, r.cart->Smb1(), g, visit);
}

std::vector<Randomizer::Pickup> ScanSmbllPickups(const SmbAreaVisitor& visit = {}) {
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_scan_smbll"))) return {};
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x04, 0x00, 0x00);
    for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    WaitInLevel(r, 1500);
    namespace S = Games::SMBLL;
    const SmbScanGame g{1, 0x04, 13, 9, S::kROM_LevelData_LevelIDRelativePtrs, S::kROM_LevelData_LevelIDsAndTileset,
                        S::kROM_WorldLevelIndexTable, S::kROM_LevelData_SpriteDataRelativePtrs,
                        S::kROM_LevelData_SpriteDataPtrs_Lo, S::kROM_LevelData_SpriteDataPtrs_Hi,
                        {0xEA, 0xEB},
                        {0xE8, 0xE9, 0xE7, 0x5C, 0x5D, 0x5E, 0x5F, 0x50, 0x51, 0x52, 0x53,
                         0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x60, 0x61},
                        {0x2B, 0x49, 0x4A, 0x86}};
    return ScanSmbAreas(r, r.cart->Smbll(), g, visit);
}


// SMB3: every level panel's area and the areas its header's sublevel
// pointer leads to, each world's generic bonus room, end-of-level pipe room,
// coin ship and fleeing airship. Each is loaded whole by the level loader
// (entered through 1-1's panel with Game::DebugForceLevel), its tile memory
// read cell by cell, and left by a staged clear (Options::levelReentry lets
// 1-1's panel be entered again).
struct Smb3ScanResult {
    std::vector<Randomizer::Pickup> pickups;
    std::vector<uint32_t> areas; // the committed order, new ones appended
};

// One loaded area, for ScanSmb3Pickups' caller (the schematics): its index
// in Smb3Areas.inc, level-data pointer, tileset, place (a level-clear index,
// or $E0+ for a world's rooms), whether it is a sublevel, and its pickups.
struct Smb3ScannedArea {
    uint8_t index = 0;
    uint32_t level = 0;
    uint8_t tileset = 0, place = 0;
    bool bonus = false;
    std::vector<Randomizer::Pickup> pickups;
};
using Smb3AreaVisitor = std::function<void(Rig&, Games::SMB3::Game&, const Smb3ScannedArea&)>;

// A tile's reward when a head hits it, for the tileset loaded: CODE_23D567's
// bumpable ranges into DATA_21EBC3 (0 nothing, 6 a plain brick, $0B a brick
// with a coin on top -- the two CODE_23D6D2 breaks when big), or -1 for a
// tile no head hit bumps.
int Smb3BlockReward(Soup::Bus& bus, uint8_t tile) {
    for (uint32_t y = 0; y < 8; ++y) {
        const uint8_t base = bus.Read8(0x21EC13 + y), count = bus.Read8(0x21EC03 + y), off = bus.Read8(0x21EC0B + y);
        if (static_cast<uint8_t>(tile - base) < count) return bus.Read8(0x21EBC3 + static_cast<uint8_t>(tile - base + off));
    }
    return -1;
}
bool Smb3Brick(int reward) { return reward == 0x06 || reward == 0x0B; }
// The ice tileset's frozen tiles (CODE_27B777, for $0560's group $0B, which
// DATA_21E945 gives tileset $0C): a fireball thaws $55 into kind $11 and $56
// into kind $10, and DATA_2184E6 makes those tiles $40, a coin, and $66, a
// Muncher. So $55 is the frozen coin (a block until then) and $56 a frozen
// Muncher; the scan takes $55 as a coin only in that tileset.
constexpr uint8_t kSmb3FrozenCoinTile = 0x55, kSmb3FrozenMuncherTile = 0x56;
bool Smb3FrozenCoin(const Randomizer::Pickup& p) {
    return p.kind == Randomizer::CheckKind::Coin && p.tile == kSmb3FrozenCoinTile;
}

Smb3ScanResult ScanSmb3Pickups(const Smb3AreaVisitor& visit = {}) {
    Smb3ScanResult result;
    result.areas = Randomizer::Smb3AreaPointers();
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_scan_smb3"))) return result;
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.levelReentry = true;
    if (!Smb3ToMap(r, 0)) {
        std::printf("  scan: SMB3's map not reached\n");
        return result;
    }
    auto r8 = [&](uint32_t a) { return r.bus.Read8(a); };
    auto r16 = [&](uint32_t a) { return static_cast<uint32_t>(r8(a) | (r8(a + 1) << 8)); };
    auto r24 = [&](uint32_t a) { return r16(a) | (static_cast<uint32_t>(r8(a + 2)) << 16); };
    auto valid = [](uint32_t p) { return p >= 0x208000 && p < 0x400000 && (p & 0x8000); };

    // The places, by the catalogue's level-clear panels.
    std::map<uint16_t, uint8_t> placeOf;
    {
        uint8_t index = 0;
        for (const Randomizer::Location& l : Randomizer::Locations(3)) {
            if (Randomizer::LocationKind(l.id) != Randomizer::CheckKind::LevelClear) continue;
            placeOf[Randomizer::LocationPlace(l.id)] = index++;
        }
    }
    struct Area {
        uint32_t level, sprites;
        uint8_t tileset, place;
        bool bonus;
    };
    std::vector<Area> todo;
    const uint32_t oneOneSprites = [&] {
        const uint32_t y0 = 0x210000 | r16(0x21D87D), x0 = 0x210000 | r16(0x21D88F), sp = 0x210000 | r16(0x21D8A1);
        for (uint32_t i = 0; i < x0 - y0; ++i) {
            if ((r8(y0 + i) >> 4) == 0x2 && r8(x0 + i) == 0x04) return r24(sp + 3 * i);
        }
        return 0u;
    }();
    for (uint8_t w = 0; w < 8; ++w) {
        const uint32_t y0 = 0x210000 | r16(0x21D87D + 2 * w), x0 = 0x210000 | r16(0x21D88F + 2 * w);
        const uint32_t sp = 0x210000 | r16(0x21D8A1 + 2 * w), lv = 0x210000 | r16(0x21D8B3 + 2 * w);
        for (uint32_t i = 0; i < x0 - y0; ++i) {
            const uint8_t yb = r8(y0 + i), t = yb & 0x0F;
            const uint16_t panel = static_cast<uint16_t>((w << 12) | ((yb >> 4) << 8) | r8(x0 + i));
            const auto named = placeOf.find(panel);
            if (named == placeOf.end() || t == 0 || t == 0x0F || (w == 2 && i == 41)) continue;
            const uint32_t level = r24(lv + 3 * i);
            if (valid(level)) todo.push_back({level, r24(sp + 3 * i), t, named->second, false});
        }
    }
    for (uint8_t w = 0; w < 8; ++w) {
        // A room's sprite list: its table's two bytes in the bank of the
        // level it is entered from (LevelEngineExit.cpp); 1-1's bank here.
        auto room = [&](uint32_t levels, uint32_t tilesets, uint32_t sprites, uint8_t place) {
            const uint32_t level = r24(levels + 3u * w);
            const uint8_t t = tilesets != 0 ? r8(tilesets + w) : 0x0A;
            const uint32_t list = sprites != 0 ? (oneOneSprites & 0xFF0000u) | r16(sprites + 3u * w) : oneOneSprites;
            if (valid(level) && t != 0 && t <= 0x0E) todo.push_back({level, list, t, place, false});
        };
        room(0x21EF56, 0x21EF86, 0x21EF6E, static_cast<uint8_t>(0xE0 + w)); // generic bonus room
        room(0x21EF9E, 0x21EFCE, 0x21EFB6, static_cast<uint8_t>(0xE8 + w)); // end-of-level pipe room
        room(0x21D835, 0, 0, static_cast<uint8_t>(0xF0 + w));        // coin ship
        room(0x21D7DD, 0, 0, static_cast<uint8_t>(0xF8 + w));        // fleeing airship
    }

    // The tile classes: a coin ($40, and the ice tileset's frozen coin $55,
    // which a fireball melts into one in the same cell), or a block that
    // gives something (Smb3BlockReward: not 0, nothing; not a brick).
    auto blockReward = [&](uint8_t tile) { return Smb3BlockReward(r.bus, tile); };

    std::set<uint32_t> seen;
    std::map<uint32_t, Randomizer::Pickup> found;
    int scanned = 0;
    for (size_t k = 0; k < todo.size(); ++k) {
        const Area a = todo[k];
        if (!seen.insert(a.level).second) continue;
        // Its sublevel (header bytes 0-2, sprites 3-5, tileset in byte 8).
        const uint32_t sub = r24(a.level);
        const uint8_t subT = r8(a.level + 8) & 0x0F;
        if (valid(sub) && subT != 0 && subT <= 0x0E) todo.push_back({sub, r24(a.level + 3), subT, a.place, true});
        if (a.tileset == 0x07) continue; // the Toad-house rooms: chests, not pickups

        r.cart->Smb3().DebugForceLevel(a.level, a.sprites, a.tileset);
        r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_YPosLo, 0x20);
        r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_XPosHi, 0x00);
        r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_XPosLo, 0x40);
        r.Frame(0);
        const int before = r.smb3LevelFrames;
        for (int f = 0; f < 900 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
        Games::SMB3::Game& g = r.cart->Smb3();
        if (r.smb3LevelFrames < before + 2 || g.DebugAreaData() != a.level) {
            std::printf("  scan: SMB3 area $%06X did not load\n", a.level);
            Smb3StageExit(r, true);
            continue;
        }
        ++scanned;
        uint8_t index = 0;
        const auto at = std::find(result.areas.begin(), result.areas.end(), a.level);
        if (at == result.areas.end()) {
            result.areas.push_back(a.level);
            index = static_cast<uint8_t>(result.areas.size() - 1);
        } else {
            index = static_cast<uint8_t>(at - result.areas.begin());
        }
        const bool vertical = g.DebugVerticalLevel();
        const int width = vertical ? 0x100 : 0xF00, height = vertical ? 0x1000 : 0x1B0;
        Smb3ScannedArea scanned{index, a.level, a.tileset, a.place, a.bonus, {}};
        for (int y = 0; y < height; y += 16) {
            for (int x = 0; x < width; x += 16) {
                const uint8_t tile = g.DebugLevelTile(x, y);
                const bool coin = tile == 0x40 || (a.tileset == 0x0C && tile == kSmb3FrozenCoinTile);
                int reward = coin ? -1 : blockReward(tile);
                const bool block = reward > 0 && !Smb3Brick(reward);
                if (!coin && !block) continue;
                Randomizer::Pickup p{3, coin ? Randomizer::CheckKind::Coin : Randomizer::CheckKind::Block, index,
                                     g.DebugLevelTilePosition(x, y), false, tile, a.place, a.bonus};
                found.emplace(p.Id(), p);
                scanned.pickups.push_back(p);
            }
        }
        // The giant ?-blocks ($94-$9A): sprites, from the area's list (a
        // header byte, then ID / column / row entries until $FF).
        if (valid(a.sprites)) {
            for (uint32_t e = a.sprites + 1; r8(e) != 0xFF && e < a.sprites + 1 + 3 * 96; e += 3) {
                const uint8_t id = r8(e);
                if (id < 0x94 || id > 0x9A) continue;
                const int x = r8(e + 1) * 16, y = r8(e + 2) * 16;
                Randomizer::Pickup p{3, Randomizer::CheckKind::Block, index, g.DebugLevelTilePosition(x, y), true, id,
                                     a.place, a.bonus};
                found.emplace(p.Id(), p);
                scanned.pickups.push_back(p);
            }
        }
        if (visit) visit(r, g, scanned);
        Smb3StageExit(r, true);
    }
    for (const auto& [id, p] : found) result.pickups.push_back(p);
    std::printf("  scan: SMB3, %d areas, %zu pickups\n", scanned, result.pickups.size());
    return result;
}

// A shuffled fortress opens its slot's own lock (Game::RandoLeaveLevel): World
// 3 Fortress 1's slot playing Fortress 2, whose Boom Boom carries lock number
// 2, opens Fortress 1's lock (0x2809) and leaves Fortress 2's (0x2516) shut.
uint16_t LevelIndexById(uint8_t game, uint16_t id);

void CheckSmb3FortressLock() {
    std::printf("\n-- SMB3: a shuffled fortress opens its slot's own lock --\n");
    namespace Ram = Games::SMB3::Ram;
    const int f1 = LevelIndexById(3, 0x2608), f2 = LevelIndexById(3, 0x2416);
    const auto levels = Randomizer::Levels(3);
    const bool named = f1 < static_cast<int>(levels.size()) && f2 < static_cast<int>(levels.size()) &&
                       levels[static_cast<size_t>(f1)].id == 0x2608 && levels[static_cast<size_t>(f2)].id == 0x2416;
    Randomizer::Record rec;
    rec.game = 3;
    rec.levelMap.resize(Randomizer::Levels(3).size());
    for (size_t i = 0; i < rec.levelMap.size(); ++i) rec.levelMap[i] = static_cast<uint16_t>(i);
    rec.levelMap[static_cast<size_t>(f1)] = static_cast<uint16_t>(f2);
    rec.levelMap[static_cast<size_t>(f2)] = static_cast<uint16_t>(f1);
    auto heap = std::make_unique<Rig>();
    Rig& r = *heap;
    if (!named || !r.Boot(FreshDir("smas_randomizer_check_smb3_lock"))) {
        Check(false, "boot, and World 3's two fortresses in the catalogue");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    auto tile = [&](int cell) {
        const int row = (cell >> 8) & 0x0F, col = cell & 0xFF;
        return r.bus.Read8(0x7E2000u + static_cast<uint32_t>((col >> 4) * 0x1B0 + 0xF0 + row * 16 + (col & 15)));
    };
    bool in = false;
    uint8_t lock1 = 0, lock2 = 0, before1 = 0, before2 = 0;
    if (Smb3ToMap(r, 2)) {
        before1 = tile(0x2809);
        before2 = tile(0x2516);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x60);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x80);
        r.Frame(0);
        const int levelFrames = r.smb3LevelFrames;
        for (int f = 0; f < 900 && r.smb3LevelFrames < levelFrames + 30; ++f) r.Frame(f < 4 ? Input::kA : 0);
        in = r.smb3LevelFrames >= levelFrames + 30;
        r.bus.Write8(0x7E0746, 0x02); // the content's Boom Boom defeated: lock number 2
        Smb3StageExit(r, true);
        for (int f = 0; f < 240; ++f) r.Frame(0); // process 8: the lock opens
        lock1 = tile(0x2809);
        lock2 = tile(0x2516);
    }
    char text[160];
    std::snprintf(text, sizeof text, " (Fortress 1's lock $%02X -> $%02X, Fortress 2's $%02X -> $%02X)", before1, lock1, before2, lock2);
    Check(in && lock1 != before1 && lock2 == before2,
          std::string("World 3 Fortress 1's slot playing Fortress 2: its own lock opens, Fortress 2's stays shut") + text);
}

// --- SMB3's world maps as graphs (the APWorld's map logic) ----------------------
//
// Each world's map as its engine walks it (CODE_238E15): Mario steps two
// tiles when the tile between is on the direction's list ($218DC4 right and
// left, $218DD6 up and down); a tile at or past its page's threshold ($1E9A:
// a level or fortress not cleared) lets him leave only the way he came. The
// graph's nodes are the cells he stops on, from the world's start; an edge
// is a step, with what it needs: a boulder ($51/$52: the Hammer), a lock
// ($54/$56/$E4/$9D: the fortress that opens it), a drawbridge ($B2 across,
// $B1 up and down: world 3's). Map pipes ($BC) join the two ends their table
// ($21BC38...) names. The map's cells are read from WRAM once it is loaded
// ($7E2000 + screen * $1B0 + $F0 + Y + column), rows as the catalogue counts
// them (Y / 16).
struct Smb3MapEdge {
    int from = 0, to = 0; // cell ids: world << 12 | row << 8 | column
    char dir = 'R';
    std::string needs;    // "", "hammer", "lock 0x0504", "bridge across", "bridge updown", "pipe"
};
struct Smb3MapGraph {
    int world = 0, start = 0, screens = 1;
    std::map<int, uint8_t> tiles;   // every cell's tile
    std::map<int, bool> blocks;     // a stopping cell that lets him leave only the way he came
    std::vector<int> nodes;         // stopping cells reached from the start
    std::vector<Smb3MapEdge> edges;
    std::map<int, int> locks;       // a panel with a Boom Boom -> the lock cell his defeat opens
};

constexpr int kSmb3MapScreens[8] = {1, 2, 3, 2, 2, 3, 2, 4}; // the layout pointers' screens per world

Smb3MapGraph ExtractSmb3Map(Rig& r, int world) {
    Smb3MapGraph g;
    g.world = world;
    g.screens = kSmb3MapScreens[world];
    auto rom = [&](uint32_t a) { return r.bus.Read8(a); };
    const int columns = g.screens * 16;
    auto id = [&](int row, int col) { return (world << 12) | (row << 8) | col; };
    // The tile a step reads (CODE_238EFC): a cell whose byte in the $7E4000
    // plane is set reads as $238EF9[tile] (world 8's first screen).
    auto tileAt = [&](int row, int col) -> int {
        if (row < 2 || row > 10 || col < 0 || col >= columns) return -1;
        const uint32_t at = static_cast<uint32_t>((col >> 4) * 0x1B0 + 0xF0 + row * 16 + (col & 15));
        const uint8_t tile = r.bus.Read8(0x7E2000u + at);
        return r.bus.Read8(0x7E4000u + at) != 0 ? rom(0x238EF9 + tile) : tile;
    };
    for (int row = 2; row <= 10; ++row) {
        for (int col = 0; col < columns; ++col) g.tiles[id(row, col)] = static_cast<uint8_t>(tileAt(row, col));
    }
    // Each direction's list of nine, through its pointer ($218DBC: right,
    // left, down, up; right's and left's are the same, and down's and up's).
    auto list = [&](uint32_t dir) {
        std::set<uint8_t> out;
        const uint32_t at = 0x210000u | rom(0x218DBC + 2 * dir) | (rom(0x218DBD + 2 * dir) << 8);
        for (uint32_t i = 0; i < 9; ++i) out.insert(rom(at + i));
        return out;
    };
    const std::set<uint8_t> across = list(0), updown = list(2);
    // The cleared pass's replacements ($21D790 -> $21D798): a lock or a
    // boulder's cell becomes this path tile once opened.
    std::map<uint8_t, uint8_t> opened;
    for (uint32_t i = 0; i < 8; ++i) opened[rom(0x21D790 + i)] = rom(0x21D798 + i);
    auto blocking = [&](int tile) { return tile >= 0 && tile >= r.bus.Read8(0x7E1E9Au + static_cast<uint32_t>(tile >> 6)); };
    g.start = id(rom(0x21C96D + static_cast<uint32_t>(world)) >> 4, 2);

    std::vector<int> todo{g.start};
    std::set<int> seen{g.start};
    auto visit = [&](int to) {
        if (seen.insert(to).second) todo.push_back(to);
    };
    struct Dir { char name; int dr, dc; bool horizontal; };
    const Dir dirs[4] = {{'R', 0, 1, true}, {'L', 0, -1, true}, {'D', 1, 0, false}, {'U', -1, 0, false}};
    while (!todo.empty()) {
        const int cell = todo.back();
        todo.pop_back();
        g.nodes.push_back(cell);
        const int row = (cell >> 8) & 0x0F, col = cell & 0xFF;
        g.blocks[cell] = blocking(tileAt(row, col));
        for (const Dir& d : dirs) {
            const int mid = tileAt(row + d.dr, col + d.dc);
            if (mid < 0 || tileAt(row + 2 * d.dr, col + 2 * d.dc) < 0) continue;
            const std::set<uint8_t>& list = d.horizontal ? across : updown;
            std::string needs;
            if (list.count(static_cast<uint8_t>(mid))) {
                if (mid == 0xB2 || mid == 0xB1) needs = mid == 0xB2 ? "bridge across" : "bridge updown";
            } else if (const auto o = opened.find(static_cast<uint8_t>(mid)); o != opened.end() && list.count(o->second)) {
                char text[24];
                std::snprintf(text, sizeof text, "lock 0x%04X", id(row + d.dr, col + d.dc));
                needs = (mid == 0x51 || mid == 0x52) ? std::string("hammer") : std::string(text);
            } else {
                continue;
            }
            const int to = id(row + 2 * d.dr, col + 2 * d.dc);
            g.edges.push_back({cell, to, d.name, needs});
            visit(to);
        }
        // A dock ($4B): the canoe crosses water ($82-$A9) a tile a step to any
        // dock on the same water (world 3's islands). It waits where it was
        // left, and starts at the mainland's dock.
        if (tileAt(row, col) == 0x4B) {
            auto water = [&](int rr, int cc) {
                const int t = tileAt(rr, cc);
                return t >= 0x82 && t <= 0xA9;
            };
            std::set<int> sea;
            std::vector<std::pair<int, int>> front;
            for (const Dir& d : dirs) {
                if (water(row + d.dr, col + d.dc) && sea.insert(id(row + d.dr, col + d.dc)).second) {
                    front.push_back({row + d.dr, col + d.dc});
                }
            }
            while (!front.empty()) {
                const auto [rr, cc] = front.back();
                front.pop_back();
                for (const Dir& d : dirs) {
                    const int nr = rr + d.dr, nc = cc + d.dc;
                    if (tileAt(nr, nc) == 0x4B && id(nr, nc) != cell) {
                        const int dock = id(nr, nc);
                        bool known = false;
                        for (const Smb3MapEdge& e : g.edges) known = known || (e.from == cell && e.to == dock);
                        if (!known) {
                            g.edges.push_back({cell, dock, 'C', "canoe"});
                            visit(dock);
                        }
                    } else if (water(nr, nc) && sea.insert(id(nr, nc)).second) {
                        front.push_back({nr, nc});
                    }
                }
            }
        }
        // A map pipe: its table entry's other end (both ends pipes in this world).
        if (tileAt(row, col) == 0xBC || tileAt(row, col) == 0x5F) {
            for (uint32_t e = 0; e < 24; ++e) {
                const uint8_t hi = rom(0x21BC38 + e), cols = rom(0x21BC50 + e), rows = rom(0x21BC68 + e);
                const int a = id(rows >> 4, ((hi >> 4) << 4) | (cols >> 4)), b = id(rows & 0x0F, ((hi & 0x0F) << 4) | (cols & 0x0F));
                const int other = a == cell ? b : b == cell ? a : -1;
                if (other < 0) continue;
                const int ot = tileAt((other >> 8) & 0x0F, other & 0xFF);
                if (ot != 0xBC && ot != 0x5F) continue;
                g.edges.push_back({cell, other, 'P', "pipe"});
                visit(other);
            }
        }
    }
    std::sort(g.nodes.begin(), g.nodes.end());
    // The locks: each of the world's panels whose sprite list holds a Boom
    // Boom ($4B/$4C) opens event $218C29[$218C49[world] + lock - 1], his lock
    // number the row >> 4 he spawns on (CODE_238652), at the event's cell
    // ($218BF6 Y, $218C07 column << 4 | screen).
    {
        const uint32_t w2 = static_cast<uint32_t>(world) * 2u;
        auto r16 = [&](uint32_t a) { return static_cast<uint32_t>(rom(a) | (rom(a + 1) << 8)); };
        const uint32_t yTable = 0x210000u | r16(0x21D87D + w2), xTable = 0x210000u | r16(0x21D88F + w2);
        const uint32_t spriteTable = 0x210000u | r16(0x21D8A1 + w2), levelTable = 0x210000u | r16(0x21D8B3 + w2);
        auto r24 = [&](uint32_t a) { return r16(a) | (static_cast<uint32_t>(rom(a + 2)) << 16); };
        auto boomBoom = [&](uint32_t list) -> uint8_t {
            for (uint32_t e = list + 1; e < list + 1 + 3 * 96 && rom(e) != 0xFF; e += 3) {
                if (rom(e) == 0x4B || rom(e) == 0x4C) return static_cast<uint8_t>(rom(e + 2) >> 4);
            }
            return 0;
        };
        for (uint32_t i = 0; i < xTable - yTable; ++i) {
            // Boom Boom in the panel's own area, or its second (the level
            // header's: level bytes 0-2, sprites 3-5), past a door or pipe.
            uint8_t lock = boomBoom(r24(spriteTable + 3 * i));
            if (lock == 0) lock = boomBoom(r24(r24(levelTable + 3 * i) + 3));
            if (lock == 0) continue;
            const uint8_t event = rom(0x218C29 + rom(0x218C49 + static_cast<uint32_t>(world)) + lock - 1u);
            const uint8_t ey = rom(0x218BF6 + event), ex = rom(0x218C07 + event);
            const int panel = id(rom(yTable + i) >> 4, rom(xTable + i));
            g.locks[panel] = id(ey >> 4, ((ex & 0x0F) << 4) | (ex >> 4));
        }
    }
    return g;
}

// The graph as the APWorld reads it (returned), and with a `dir`, a grid of
// the map for review in it.
std::string Smb3MapGraphs(const std::string& dir) {
    if (!dir.empty()) fs::create_directories(dir);
    std::map<int, std::string> names; // cell -> the catalogue's panel name
    for (const Randomizer::Location& l : Randomizer::Locations(3)) {
        if (Randomizer::LocationKind(l.id) == Randomizer::CheckKind::LevelClear) names[Randomizer::LocationPlace(l.id)] = l.name;
    }
    for (uint16_t house : Randomizer::Smb3ToadHouses()) names.emplace(house, "Toad House");
    std::string json = "{\"format\": 1, \"worlds\": [\n";
    for (int world = 0; world < 8; ++world) {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        if (!r.Boot(FreshDir("smas_randomizer_smb3_map")) || !Smb3ToMap(r, static_cast<uint8_t>(world))) {
            std::printf("  map: world %d did not load\n", world + 1);
            continue;
        }
        const Smb3MapGraph g = ExtractSmb3Map(r, world);
        // The grid: two hex digits a cell; a stopping cell reached is marked.
        std::string text = "SMB3 world " + std::to_string(world + 1) + " map (rows 2-10, columns 0-" +
                           std::to_string(g.screens * 16 - 1) + "); * = a cell Mario can stop on, ! = one that "
                           "lets him leave only the way he came\n";
        for (int row = 2; row <= 10; ++row) {
            char label[8];
            std::snprintf(label, sizeof label, "%2d  ", row);
            text += label;
            for (int col = 0; col < g.screens * 16; ++col) {
                const int cell = (world << 12) | (row << 8) | col;
                char c[8];
                const bool node = std::binary_search(g.nodes.begin(), g.nodes.end(), cell);
                std::snprintf(c, sizeof c, "%02X%c", g.tiles.at(cell), node ? (g.blocks.at(cell) ? '!' : '*') : ' ');
                text += c;
            }
            text += "\n";
        }
        text += "\nlocks (a Boom Boom's panel -> the cell it opens):\n";
        for (const auto& [panel, cell] : g.locks) {
            char line[64];
            std::snprintf(line, sizeof line, "  0x%04X -> 0x%04X\n", panel, cell);
            text += line;
        }
        text += "\nedges needing something:\n";
        for (const Smb3MapEdge& e : g.edges) {
            if (e.needs.empty()) continue;
            char line[96];
            std::snprintf(line, sizeof line, "  0x%04X -%c-> 0x%04X  %s\n", e.from, e.dir, e.to, e.needs.c_str());
            text += line;
        }
        if (!dir.empty()) {
            std::ofstream{fs::path(dir) / ("world" + std::to_string(world + 1) + ".txt"), std::ios::binary} << text;
        }

        char head[64];
        std::snprintf(head, sizeof head, "  {\"world\": %d, \"start\": %d, \"nodes\": [", world, g.start);
        json += head;
        for (size_t i = 0; i < g.nodes.size(); ++i) {
            const int cell = g.nodes[i];
            const auto n = names.find(cell & 0xFFFF);
            char node[160];
            std::snprintf(node, sizeof node, "%s{\"id\": %d, \"blocks\": %s%s%s%s}", i ? ", " : "", cell,
                          g.blocks.at(cell) ? "true" : "false", n != names.end() ? ", \"name\": \"" : "",
                          n != names.end() ? n->second.c_str() : "", n != names.end() ? "\"" : "");
            json += node;
        }
        json += "],\n   \"locks\": [";
        {
            bool firstLock = true;
            for (const auto& [panel, cell] : g.locks) {
                char lock[64];
                std::snprintf(lock, sizeof lock, "%s{\"panel\": %d, \"cell\": %d}", firstLock ? "" : ", ", panel, cell);
                json += lock;
                firstLock = false;
            }
        }
        json += "],\n   \"edges\": [";
        for (size_t i = 0; i < g.edges.size(); ++i) {
            const Smb3MapEdge& e = g.edges[i];
            char edge[128];
            std::snprintf(edge, sizeof edge, "%s{\"from\": %d, \"to\": %d, \"needs\": \"%s\"}", i ? ", " : "", e.from, e.to,
                          e.needs.c_str());
            json += edge;
        }
        json += world < 7 ? "]},\n" : "]}\n";
        if (!dir.empty()) {
            std::printf("  map: world %d, %zu stopping cells, %zu steps\n", world + 1, g.nodes.size(), g.edges.size());
        }
    }
    json += "]}\n";
    return json;
}

inline constexpr const char* kSmb3MapPath = "Source/Randomizer/Smb3Map.json";

// The committed graph is the one the map engine gives now, and the APWorld's
// copy is it.
void CheckSmb3MapCurrent() {
    std::printf("\n-- SMB3's map graph --\n");
    auto slurp = [](const fs::path& path) {
        std::string text;
        if (std::ifstream in{path, std::ios::binary}) {
            text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        std::erase(text, '\r');
        return text;
    };
    const std::string ours = slurp(kSmb3MapPath);
    Check(!ours.empty() && Smb3MapGraphs("") == ours,
          "Source/Randomizer/Smb3Map.json is current (else: RandomizerCheck --smb3-map build/smb3-map)");
    Check(!ours.empty() && slurp("APWorld/smas/data/smb3_map.json") == ours,
          "APWorld/smas/data/smb3_map.json is Source/Randomizer/Smb3Map.json (else: py -3.13 APWorld/build_apworld.py)");
}

// One step on the map, driven through the map engine itself: Mario put on
// `cell` as if his last step had been `last` ($1DD5: right 1, left 2, down 4,
// up 8), the map sprites parked off the map, then `pad` pressed. The cell he
// stops on; `left` is set if the step took him off the map (world 8's hands
// grab one step in two), and the cell is where he was then.
int Smb3DriveStep(Rig& r, int cell, uint8_t last, uint16_t pad, bool& left) {
    left = false;
    namespace Ram = Games::SMB3::Ram;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto put = [&](uint32_t a, uint8_t v) { r.bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
    auto park = [&] {
        for (uint32_t s2 = 0; s2 < 15; ++s2) {
            put(Ram::Overworld_OWSpr_SpriteID + s2, 0x00); // no sprite: nothing to meet
            put(Ram::Overworld_OWSpr_YPosLo + s2, 0xF0);
            put(Ram::Overworld_OWSpr_XPosHi + s2, 0x0F);
        }
    };
    const int row = (cell >> 8) & 0x0F, col = cell & 0xFF;
    park();
    put(Ram::Overworld_Mario_YPosLo, static_cast<uint8_t>(row << 4));
    put(Ram::Overworld_Mario_XPosHi, static_cast<uint8_t>(col >> 4));
    put(Ram::Overworld_Mario_XPosLo, static_cast<uint8_t>((col & 0x0F) << 4));
    put(0x1DD5, last);
    r.cart->Smb3().DebugRunLevelEngine(0x238DD8, 0x00); // the tile he stands on ($B3)
    r.Frame(0);
    auto where = [&] {
        return (cell & 0xF000) | (w8(Ram::Overworld_Mario_YPosLo) >> 4) << 8 | (w8(Ram::Overworld_Mario_XPosHi) << 4) |
               (w8(Ram::Overworld_Mario_XPosLo) >> 4);
    };
    // A press; a step toward the view's edge scrolls the map first ($0710)
    // and wants the press again, as a player would give it.
    for (int attempt = 0; attempt < 2; ++attempt) {
        bool scrolled = false;
        for (int f = 0; f < 120; ++f) {
            park();
            r.Frame(f < 3 ? pad : 0);
            if (w8(Ram::Overworld_CurrentProcess) >= 0x0F) {
                left = true;
                return where();
            }
            scrolled = scrolled || w8(0x0710) != 0;
            if (f > 3 && w8(0x49) == 0 && w8(0x0710) == 0 && w8(0x0417) == 0 && w8(Ram::Overworld_CurrentProcess) == 0x0D) break;
        }
        if (where() != cell || !scrolled) break;
        put(0x1DD5, last);
    }
    return where();
}

// The map graphs (--smb3-map) against the map engine: from every cell Mario
// can stop on, in every direction, both as if he had just come from that way
// (so he may go back) and as if carrying on, the engine stops him where the
// graph says -- a step to the edge's cell when its need is met as the map
// stands (a lock still shut, a boulder whole, the bridges as they are), and
// not at all past a level or fortress not cleared unless going back.
void CheckSmb3MapGraphs(int only) {
    std::printf("\n-- SMB3: the world maps' graphs against the map engine --\n");
    struct Dir { uint8_t bit, back; uint16_t pad; char name; };
    const Dir dirs[4] = {{1, 2, Input::kRight, 'R'}, {2, 1, Input::kLeft, 'L'}, {4, 8, Input::kDown, 'D'}, {8, 4, Input::kUp, 'U'}};
    for (int world = 0; world < 8; ++world) {
        if (only >= 0 && world != only) continue;
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        if (!r.Boot(FreshDir("smas_randomizer_smb3_map_check")) || !Smb3ToMap(r, static_cast<uint8_t>(world))) {
            Check(false, "world " + std::to_string(world + 1) + ": its map loads");
            continue;
        }
        const Smb3MapGraph g = ExtractSmb3Map(r, world);
        int trials = 0, wrong = 0, battles = 0;
        std::string first;
        // Three states of the map: as loaded; every lock and boulder open
        // (its tile the cleared pass's path, $21D790 -> $21D798); and that
        // with the drawbridges the other way.
        std::map<uint8_t, uint8_t> opened;
        for (uint32_t i = 0; i < 8; ++i) opened[r.bus.Read8(0x21D790 + i)] = r.bus.Read8(0x21D798 + i);
        const uint8_t loadedBridge = r.bus.Read8(0x7E07BC);
        // A state onto the map as loaded (again, after a step that left it).
        auto apply = [&](int state) {
            if (state >= 1) {
                for (const Smb3MapEdge& e : g.edges) {
                    if (e.needs != "hammer" && e.needs.rfind("lock", 0) != 0) continue;
                    const int mid = (e.from + e.to) / 2; // the cell between (same world, row or column)
                    const int row = (mid >> 8) & 0x0F, col = mid & 0xFF;
                    const uint32_t a = 0x7E2000u + static_cast<uint32_t>((col >> 4) * 0x1B0 + 0xF0 + row * 16 + (col & 15));
                    const auto o = opened.find(r.bus.Read8(a));
                    if (o != opened.end()) r.bus.Write8(a, o->second);
                }
            }
            r.bus.Write8(0x7E07BC, static_cast<uint8_t>(state == 2 ? loadedBridge ^ 1 : loadedBridge));
        };
        for (int state = 0; state < 3; ++state) {
            apply(state);
            const uint8_t bridge = r.bus.Read8(0x7E07BC);
            const bool locksOpen = state >= 1;
            for (int cell : g.nodes) {
                for (const Dir& d : dirs) {
                    int to = cell;
                    for (const Smb3MapEdge& e : g.edges) {
                        if (e.from != cell || e.dir != d.name) continue;
                        const bool met = e.needs.empty() || (e.needs == "bridge across" && bridge == 0) ||
                                         (e.needs == "bridge updown" && bridge == 1) ||
                                         (locksOpen && (e.needs == "hammer" || e.needs.rfind("lock", 0) == 0));
                        if (met) to = e.to;
                    }
                    for (const bool goingBack : {true, false}) {
                        const int want = !goingBack && g.blocks.at(cell) ? cell : to;
                        bool left = false;
                        const int got = Smb3DriveStep(r, cell, goingBack ? d.back : d.bit, d.pad, left);
                        ++trials;
                        if (left) {
                            ++battles; // (counted: a grab, never a mismatch by itself)
                            if (!Smb3ToMap(r, static_cast<uint8_t>(world))) break;
                            apply(state);
                        }
                        if (got != want && std::getenv("SOUP_MAP_DEBUG")) {
                            auto tileOf = [&](int c) {
                                const int rr = (c >> 8) & 0x0F, cc = c & 0xFF;
                                return r.bus.Read8(0x7E2000u + static_cast<uint32_t>((cc >> 4) * 0x1B0 + 0xF0 + rr * 16 + (cc & 15)));
                            };
                            const int dc = d.name == 'R' ? 1 : d.name == 'L' ? -1 : 0, dr = d.name == 'D' ? 1 : d.name == 'U' ? -1 : 0;
                            const int midCell = (cell & 0xF000) | ((((cell >> 8) & 0x0F) + dr) << 8) | ((cell & 0xFF) + dc);
                            std::printf("  [map] w%d s%d 0x%04X %c %s: engine 0x%04X graph 0x%04X; here %02X, between %02X, blocks %d\n",
                                        world + 1, state, cell, d.name, goingBack ? "back" : "on", got, want, tileOf(cell),
                                        tileOf(midCell), g.blocks.at(cell) ? 1 : 0);
                        }
                        if (got != want) {
                            ++wrong;
                            if (first.empty()) {
                                char text[160];
                                std::snprintf(text, sizeof text,
                                              "; first (state %d): from 0x%04X %c (%s) the engine stops at 0x%04X, the graph 0x%04X",
                                              state, cell, d.name, goingBack ? "back" : "on", got, want);
                                first = text;
                            }
                        }
                    }
                }
            }
        }
        Check(wrong == 0, "world " + std::to_string(world + 1) + ": " + std::to_string(trials) +
                              " driven steps as the graph says (" + std::to_string(wrong) + " not; " +
                              std::to_string(battles) + " ended in a hand's grab, the map reloaded)" + first);
    }
}

// The drawbridge option (Game::Options::drawbridges, the Water Land Drawbridge
// Controller): on world 3's map, every bridge step of the graph driven through
// the map engine in both of $07BC's states -- held raised, none is taken; held
// lowered, every one is; the cartridge's own, only the state's. And the
// bridges' graphics at VRAM $2320: the cartridge's frame, or each half from
// the frame that shows it the held way.
void CheckSmb3Drawbridges() {
    std::printf("\n-- SMB3: the Water Land Drawbridge Controller --\n");
    auto heap = std::make_unique<Rig>();
    Rig& r = *heap;
    if (!r.Boot(FreshDir("smas_randomizer_check_drawbridges")) || !Smb3ToMap(r, 2)) {
        Check(false, "world 3's map loads");
        return;
    }
    const Smb3MapGraph g = ExtractSmb3Map(r, 2);
    struct Step { int from, to; uint8_t last; uint16_t pad; bool across; };
    std::vector<Step> steps;
    for (const Smb3MapEdge& e : g.edges) {
        if (e.needs.rfind("bridge", 0) != 0) continue;
        const uint8_t bit = e.dir == 'R' ? 1 : e.dir == 'L' ? 2 : e.dir == 'D' ? 4 : 8;
        const uint8_t back = e.dir == 'R' ? 2 : e.dir == 'L' ? 1 : e.dir == 'D' ? 8 : 4;
        const uint16_t pad = e.dir == 'R' ? Input::kRight : e.dir == 'L' ? Input::kLeft : e.dir == 'D' ? Input::kDown : Input::kUp;
        (void)bit;
        steps.push_back({e.from, e.to, back, pad, e.needs == "bridge across"}); // as if come from that way: never blocked
    }
    auto rom = [&](uint32_t a) { return r.bus.Read8(a); };
    for (uint8_t mode = 0; mode < 3; ++mode) {
        r.smb3Drawbridges = mode;
        int wrong = 0, taken = 0, total = 0;
        std::string first;
        for (uint8_t state = 0; state < 2; ++state) {
            for (const Step& s : steps) {
                r.bus.Write8(0x7E07BC, state);
                bool left = false;
                const int got = Smb3DriveStep(r, s.from, s.last, s.pad, left);
                if (left && !Smb3ToMap(r, 2)) break;
                const bool open = mode == 2 || (mode == 0 && state == (s.across ? 0 : 1));
                const int want = open ? s.to : s.from;
                ++total;
                taken += got == s.to;
                if (got != want) {
                    ++wrong;
                    if (first.empty()) {
                        char text[128];
                        std::snprintf(text, sizeof text, "; first: $07BC %d, 0x%04X -> 0x%04X stopped at 0x%04X", state, s.from, s.to, got);
                        first = text;
                    }
                }
            }
        }
        static const char* kMode[] = {"the cartridge's", "held raised", "held lowered"};
        Check(total > 0 && wrong == 0, std::string(kMode[mode]) + ": " + std::to_string(total) + " bridge steps driven, " +
                                           std::to_string(taken) + " taken, as the option says (" + std::to_string(wrong) +
                                           " not)" + first);
        // The graphics, a frame later on the map.
        for (uint8_t state = 0; state < 2; ++state) {
            r.bus.Write8(0x7E07BC, state);
            r.Frame(0);
            r.Frame(0);
            const uint8_t halves[2] = {static_cast<uint8_t>(mode == 0 ? r.bus.Read8(0x7E07BC) : mode == 2 ? 1 : 0),
                                       static_cast<uint8_t>(mode == 0 ? r.bus.Read8(0x7E07BC) : mode == 2 ? 0 : 1)};
            bool same = true;
            for (uint32_t i = 0; i < 0x100; ++i) {
                const uint8_t frame = halves[i / 0x80];
                const uint32_t src = 0x370000u | (static_cast<uint32_t>(rom(0x21CA3E + frame)) << 8) | 0x40u;
                same = same && r.ppu.DebugVRAM()[0x4640 + i] == rom(src + i);
            }
            Check(same, std::string(kMode[mode]) + ", $07BC " + std::to_string(state) +
                            ": the bridges' tiles at VRAM $2320 are the frame halves that show it");
            GuestShots(r.ppu, r.bus, r.hdma, r.irq, "drawbridges_" + std::to_string(mode) + "_" + std::to_string(state));
        }
    }
    // What the notice shows: the lowered bridge across, in the map's colours.
    std::array<uint32_t, Randomizer::kItemSpriteSize * Randomizer::kItemSpriteSize> rgba{};
    Check(Randomizer::ItemSprite(r.bus, Randomizer::MakeItem(3, Randomizer::ItemKind::MapKey, 0), rgba),
          "the Water Land Drawbridge Controller has a notice sprite");
}

// SMB3's areas as text schematics, for placing the APWorld's logic
// (docs/AP1_PLAN.md): one file per area, `<dir>/<level>_<index>.txt`, each
// cell a character -- '#' solid, 'B' a brick (solid; broken by a big
// player's head, a tail or a shell: Smb3Brick), '=' a floor only (stood on
// from above), '/' a slope, '.' empty, 'o' a coin, 'f' a frozen coin (solid
// until a fireball melts it: Smb3FrozenCoin; kind "ice"), 'm' a frozen Muncher
// (solid; a fireball thaws it into a Muncher) and '?' a block that is a
// location -- then every location in it with its cell, kind and ID. The
// columns are 16-pixel cells; rows count down from the top. The header names
// the cell the player is in once the area has loaded, where
// APWorld/tools/bigreach.py starts.
void WriteSmb3Schematics(const std::string& dir) {
    fs::create_directories(dir);
    // A level's name by its place (the level-clear index), rooms by world.
    std::vector<std::string> names;
    for (const Randomizer::Location& l : Randomizer::Locations(3)) {
        if (Randomizer::LocationKind(l.id) == Randomizer::CheckKind::LevelClear) names.push_back(l.name);
    }
    int written = 0;
    ScanSmb3Pickups([&](Rig& r, Games::SMB3::Game& g, const Smb3ScannedArea& a) {
        namespace Ram = Games::SMB3::Ram;
        auto r8 = [&](uint32_t address) { return r.bus.Read8(0x7E0000u | address); };
        const bool vertical = g.DebugVerticalLevel();
        const int columns = vertical ? 16 : 240, rows = vertical ? 256 : 27;
        std::map<std::pair<int, int>, const Randomizer::Pickup*> at;
        for (const Randomizer::Pickup& p : a.pickups) {
            for (int y = 0; y < rows; ++y) {
                for (int x = 0; x < columns; ++x) {
                    if (g.DebugLevelTilePosition(x * 16, y * 16) == p.position) at[{x, y}] = &p;
                }
            }
        }
        std::vector<std::string> grid(static_cast<size_t>(rows), std::string(static_cast<size_t>(columns), '.'));
        int lastColumn = 0, lastRow = 0;
        for (int y = 0; y < rows; ++y) {
            for (int x = 0; x < columns; ++x) {
                const uint8_t tile = g.DebugLevelTile(x * 16, y * 16);
                const uint8_t page = static_cast<uint8_t>(tile >> 6);
                char c = '.';
                if (at.count({x, y})) {
                    c = at[{x, y}]->kind != Randomizer::CheckKind::Coin ? '?' : Smb3FrozenCoin(*at[{x, y}]) ? 'f' : 'o';
                } else if (Smb3Brick(Smb3BlockReward(r.bus, tile))) {
                    c = 'B';
                } else if (a.tileset == 0x0C && tile == kSmb3FrozenMuncherTile) {
                    c = 'm'; // solid; a fireball thaws it into a Muncher
                } else if (tile >= r8(Ram::Global_Map16WallTileAttributeTable + page)) {
                    c = '#';
                } else if (tile >= r8(Ram::Global_Map16FloorTileAttributeTable + page)) {
                    c = g.DebugSlopeAt(x * 16 + 8, y * 16) >= 0 ? '/' : '=';
                }
                grid[static_cast<size_t>(y)][static_cast<size_t>(x)] = c;
                if (c != '.') {
                    lastColumn = std::max(lastColumn, x);
                    lastRow = std::max(lastRow, y);
                }
            }
        }
        std::string name = a.place < names.size() ? names[a.place]
                           : a.place >= 0xE0     ? std::string(a.place < 0xE8   ? "bonus room"
                                                               : a.place < 0xF0 ? "pipe room"
                                                               : a.place < 0xF8 ? "coin ship"
                                                                                : "fleeing airship") +
                                                   " w" + std::to_string((a.place & 7) + 1)
                                                 : "?";
        // The player's cell at his feet (his Y is the top of a 32-pixel box,
        // small or big).
        const int px = (r8(Ram::Level_Player_XPosHi) << 8) | r8(Ram::Level_Player_XPosLo);
        const int py = (r8(Ram::Level_Player_YPosHi) << 8) | r8(Ram::Level_Player_YPosLo);
        char head[200];
        std::snprintf(head, sizeof head, "SMB3 %s -- area %u ($%06X), tileset %u, %s%s, start %d,%d\n", name.c_str(),
                      a.index, a.level, a.tileset, vertical ? "vertical" : "horizontal", a.bonus ? ", a sublevel" : "",
                      (px + 8) >> 4, (py + 24) >> 4);
        std::string text = head;
        // A ruler every screen (16 columns): the screen's number.
        std::string ruler;
        for (int x = 0; x <= lastColumn; ++x) ruler += x % 16 == 0 ? static_cast<char>('0' + (x / 16) % 10) : ' ';
        text += "     " + ruler + "\n";
        for (int y = 0; y <= (vertical ? lastRow : rows - 1); ++y) {
            char label[8];
            std::snprintf(label, sizeof label, "%3d  ", y);
            text += label + grid[static_cast<size_t>(y)].substr(0, static_cast<size_t>(lastColumn + 1)) + "\n";
        }
        text += "\nlocations (column, row):\n";
        for (const auto& [cell, p] : at) {
            char line[160];
            std::snprintf(line, sizeof line, "  %3d,%3d  %-5s  %u  %s\n", cell.first, cell.second,
                          p->kind != Randomizer::CheckKind::Coin ? "block" : Smb3FrozenCoin(*p) ? "ice" : "coin", p->Id(),
                          Randomizer::LocationName(p->Id()).c_str());
            text += line;
        }
        std::string file = name + "_" + std::to_string(a.index) + ".txt";
        for (char& c : file) {
            if (c == ' ' || c == '/' || c == '\'') c = '_';
        }
        std::ofstream{fs::path(dir) / file, std::ios::binary} << text;
        ++written;
    });
    std::printf("  schematics: %d areas into %s\n", written, dir.c_str());
}

// SMB1's (game 0) or The Lost Levels' (game 1) areas as the same schematics:
// one file per area, `<dir>/<world>-<level>_<area>.txt`, each cell its
// metatile as the player's collision takes it (Game::PlayerTileKind) -- '#'
// solid, 'B' a brick (solid; a big player's head breaks it, BumpBlock; in a
// water area nothing is bumped, so it is '#'), 'b' any other tile BumpBlock
// breaks the same way (ground and the like, almost never hit from below),
// 'h' an invisible block
// (passed through, bumped from below), 'v' a vine, '.' passed through --
// and the locations, 'o' a coin, '?' a block and 'H' an invisible one. The
// rows are the $0500 buffer's 13 (row 0 at Y $20: above it is open, below
// the last a pit). The header says whether the area is swum and the cell the
// player is in once it has loaded (a row above the level is negative).
void WriteSmbSchematics(uint8_t game, const std::string& dir) {
    fs::create_directories(dir);
    int written = 0;
    std::map<uint8_t, int> bricks; // what the 'B's were, by tile
    const char* gameName = game == 0 ? "SMB1" : "Lost Levels";
    const auto visit = [&](const SmbScanGame& g, const SmbScannedArea& a) {
        int columns = 1;
        for (const auto& [key, tile] : *a.tiles) {
            if (tile != 0x00) columns = std::max(columns, static_cast<int>(key >> 4) + 1);
        }
        std::map<std::pair<int, int>, const Randomizer::Pickup*> at;
        for (const Randomizer::Pickup& p : a.pickups) at[{p.position >> 4, p.position & 0x0F}] = &p;
        std::vector<std::string> grid(13, std::string(static_cast<size_t>(columns), '.'));
        for (const auto& [key, tile] : *a.tiles) {
            const int x = static_cast<int>(key >> 4), y = static_cast<int>(key & 0x0F);
            if (x >= columns || y >= 13) continue;
            const Games::Guest::Tile kind = game == 0 ? Games::SMB1::Game::PlayerTileKind(tile, a.water)
                                                     : Games::SMBLL::Game::PlayerTileKind(tile, a.water);
            char c = '.';
            if (at.count({x, y})) {
                c = at[{x, y}]->kind == Randomizer::CheckKind::Coin ? 'o' : kind == Games::Guest::Tile::Hidden ? 'H' : '?';
            } else if (kind == Games::Guest::Tile::Solid || (kind == Games::Guest::Tile::Block && a.water)) {
                c = '#';
            } else if (kind == Games::Guest::Tile::Block) {
                const bool brick = std::find(g.bricks.begin(), g.bricks.end(), tile) != g.bricks.end();
                c = brick ? 'B' : 'b';
                ++bricks[tile];
            } else if (kind == Games::Guest::Tile::Hidden) {
                c = 'h';
            } else if (kind == Games::Guest::Tile::Climb) {
                c = 'v';
            }
            grid[static_cast<size_t>(y)][static_cast<size_t>(x)] = c;
        }
        const uint8_t world = static_cast<uint8_t>(a.world + 1);
        const std::string level = std::string(1, world <= 9 ? static_cast<char>('0' + world) : static_cast<char>('A' + world - 10)) +
                                  "-" + std::to_string(a.display + 1);
        char head[200];
        std::snprintf(head, sizeof head, "%s %s -- area $%02X%s%s, %s, start %d,%d\n", gameName, level.c_str(), a.area,
                      a.bonus ? ", a sublevel" : "", a.hard ? ", hard" : "", a.water ? "water" : "land",
                      a.startColumn, a.startRow);
        std::string text = head;
        std::string ruler;
        for (int x = 0; x < columns; ++x) ruler += x % 16 == 0 ? static_cast<char>('0' + (x / 16) % 10) : ' ';
        text += "     " + ruler + "\n";
        for (int y = 0; y < 13; ++y) {
            char label[8];
            std::snprintf(label, sizeof label, "%3d  ", y);
            text += label + grid[static_cast<size_t>(y)] + "\n";
        }
        text += "\nlocations (column, row):\n";
        for (const auto& [cell, p] : at) {
            char line[160];
            std::snprintf(line, sizeof line, "  %3d,%3d  %-5s  %u  %s\n", cell.first, cell.second,
                          p->kind == Randomizer::CheckKind::Coin ? "coin" : "block", p->Id(),
                          Randomizer::LocationName(p->Id()).c_str());
            text += line;
        }
        char file[32];
        std::snprintf(file, sizeof file, "%s_%02X.txt", level.c_str(), a.area);
        std::ofstream{fs::path(dir) / file, std::ios::binary} << text;
        ++written;
    };
    if (game == 0) {
        ScanSmb1Pickups(visit);
    } else {
        ScanSmbllPickups(visit);
    }
    for (const auto& [tile, count] : bricks) std::printf("  bricks: tile $%02X, %d cells\n", tile, count);
    std::printf("  schematics: %d areas into %s\n", written, dir.c_str());
}

std::string Smb3AreasInc(const std::vector<uint32_t>& areas) {
    std::string text =
        "// Generated by Tools/RandomizerCheck --scan-pickups: SMB3's pickup areas (their level-data\n"
        "// pointers), in the order first found; new ones are only ever appended. Do not edit by hand.\n";
    for (uint32_t a : areas) {
        char line[24];
        std::snprintf(line, sizeof line, "0x%06X,\n", a);
        text += line;
    }
    return text;
}

// SMB2U: every sublevel of every level, decoded whole by the game's own
// level decoder (Game::DebugDecodeLevel, the three steps the loader runs),
// from one WRAM snapshot taken in 1-1. Each sublevel has its own region of
// the level buffer at $7E2000 (DATA_11AB11: $0B00 apart, ten $F0-byte
// screens, DATA_11AAF0/DATA_11AAFB), its flag layer $7000 above; a grass
// cell is a tile $43-$4C as CODE_1287F5 sees it (a flagged cell's tile
// through DATA_14CCBD, but $2A/$2B).
constexpr uint8_t kSmb2uFirstGrass = 0x43, kSmb2uLastGrass = 0x4C;

uint32_t Smb2uCellAddress(Rig& r, uint8_t sublevel, uint8_t screen, uint8_t cell) {
    const uint8_t lo = r.bus.Read8(0x11AAF0 + screen);
    const uint8_t hi = static_cast<uint8_t>(r.bus.Read8(0x11AB11 + sublevel) + r.bus.Read8(0x11AAFB + screen));
    return 0x7E0000u | static_cast<uint32_t>(((hi << 8) | lo) + cell);
}

std::vector<Randomizer::Pickup> ScanSmb2uPickups() {
    namespace Ram = Games::SMB2U::Ram;
    std::vector<Randomizer::Pickup> out;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_scan_smb2u"))) return out;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
    for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) {
        r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    }
    if (r.smb2LevelFrames < 30) {
        std::printf("  scan: SMB2U's 1-1 not reached\n");
        return out;
    }
    std::vector<uint8_t> base;
    for (uint32_t a = 0x7E0000; a <= 0x7FFFFF; ++a) base.push_back(r.bus.Read8(a));
    int areas = 0;
    for (uint8_t level = 0; level < 20; ++level) {
        const uint8_t lastSublevel = r.bus.Read8(0x11CF30 + level);
        for (uint8_t sub = 0; sub <= lastSublevel; ++sub) {
            size_t k = 0;
            for (uint32_t a = 0x7E0000; a <= 0x7FFFFF; ++a) r.bus.Write8(a, base[k++]);
            r.bus.Write8(0x7E0000u | Ram::Level_CurrentLevel, level);
            r.bus.Write8(0x7E0000u | Ram::Level_CurrentWorld, static_cast<uint8_t>(level < 18 ? level / 3 : 6));
            r.bus.Write8(0x7E0000u | Ram::Level_CurrentSublevelOfLevel, sub);
            r.cart->Smb2u().DebugDecodeLevel();
            ++areas;
            for (uint8_t screen = 0; screen < 10; ++screen) {
                for (int cell = 0; cell < 0xF0; ++cell) {
                    const uint32_t address = Smb2uCellAddress(r, sub, screen, static_cast<uint8_t>(cell));
                    uint8_t tile = r.bus.Read8(address);
                    // A subspace mushroom's tile, $41 or $42 (CODE_12F427 spawns
                    // mushroom 0 or 1 there): once per level and mushroom.
                    if (tile == 0x41 || tile == 0x42) {
                        const Randomizer::Pickup mushroom{2, Randomizer::CheckKind::Mushroom, static_cast<uint8_t>(level * 10 + sub),
                                                          static_cast<uint16_t>(screen << 8 | cell), false, tile, level, sub != 0};
                        if (std::none_of(out.begin(), out.end(), [&](const Randomizer::Pickup& q) { return q.Id() == mushroom.Id(); })) {
                            out.push_back(mushroom);
                        }
                        continue;
                    }
                    if (r.bus.Read8(address + 0x7000) != 0 && tile != 0x2A && tile != 0x2B) tile = r.bus.Read8(0x14CCBD + tile);
                    if (tile < kSmb2uFirstGrass || tile > kSmb2uLastGrass) continue;
                    out.push_back({2, Randomizer::CheckKind::Grass, static_cast<uint8_t>(level * 10 + sub),
                                   static_cast<uint16_t>(screen << 8 | cell), false, tile, level, sub != 0});
                }
            }
        }
    }
    const size_t mushrooms = static_cast<size_t>(std::count_if(
        out.begin(), out.end(), [](const Randomizer::Pickup& q) { return q.kind == Randomizer::CheckKind::Mushroom; }));
    std::printf("  scan: SMB2U, %d sublevels, %zu grass, %zu mushrooms\n", areas, out.size() - mushrooms, mushrooms);
    return out;
}

// SMB2U at runtime: 1-2 (whose first area is horizontal), the player
// dropped onto the scanned patch of grass nearest it and pulling it -- the
// report is the scan's ID, and the cell is empty afterwards.
void CheckSmb2uPickupReports() {
    namespace Ram = Games::SMB2U::Ram;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb2u_pickups"))) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.reportChecks = true;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x01);
    for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) {
        r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    }
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto put = [&](uint32_t a, uint8_t v) { r.bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
    for (int f = 0; f < 300 && w8(Ram::Player_InAirFlag) != 0; ++f) r.Frame(0);
    const uint8_t sublevel = w8(Ram::Level_CurrentSublevelOfLevel);
    const uint8_t area = static_cast<uint8_t>(w8(Ram::Level_CurrentLevel) * 10 + sublevel);
    const int playerX = w8(Ram::Player_XPosHi) * 256 + w8(Ram::Player_XPosLo);
    const Randomizer::Pickup* grass = nullptr;
    int best = 1 << 30;
    for (const auto& pk : Randomizer::Pickups(2)) {
        const int x = (pk.position >> 8) * 256 + (pk.position & 0x0F) * 16;
        if (pk.area == area && std::abs(x - playerX) < best) {
            best = std::abs(x - playerX);
            grass = &pk;
        }
    }
    bool pulled = false, emptied = false;
    if (grass != nullptr && w8(Ram::Level_IsHorizontalLevelFlag) != 0) {
        const uint8_t screen = static_cast<uint8_t>(grass->position >> 8), cell = static_cast<uint8_t>(grass->position);
        const int x = screen * 256 + (cell & 0x0F) * 16, y = (cell >> 4) * 16 - 32;
        r.checks.clear();
        put(Ram::Player_XPosLo, static_cast<uint8_t>(x));
        put(Ram::Player_XPosHi, static_cast<uint8_t>(x >> 8));
        put(Ram::Player_YPosLo, static_cast<uint8_t>(y));
        put(Ram::Player_YPosHi, 0x00);
        put(Ram::Player_XSpeed, 0x00);
        r.Frame(0);
        for (int f = 0; f < 90 && w8(Ram::Player_InAirFlag) != 0; ++f) r.Frame(0);
        for (int f = 0; f < 10 && !pulled; ++f) {
            r.Frame(f == 0 ? Input::kY : 0);
            pulled = std::find(r.checks.begin(), r.checks.end(), grass->Id()) != r.checks.end();
        }
        const uint8_t tile = r.bus.Read8(Smb2uCellAddress(r, sublevel, screen, cell));
        emptied = tile < kSmb2uFirstGrass || tile > kSmb2uLastGrass;
    }
    std::string got;
    for (uint32_t id : r.checks) got += " [" + Randomizer::LocationName(id) + "]";
    Check(grass != nullptr && pulled && emptied && r.checks.size() == 1,
          "SMB2U: pulling a patch of grass the scan lists reports it, once: " +
              (grass ? Randomizer::LocationName(grass->Id()) : std::string("(none found)")) +
              (pulled ? "" : " -- got" + got));
}

// AP1.2b: an SMB2U subspace mushroom is a check (CheckKind::Mushroom). A
// mushroom is staged in the player's hands in 1-1, as
// SMB2U_SpawnSubspaceMushroom makes one (slot 0, $79 = which) and then
// picked up, and collecting it reports that mushroom of the level -- the
// scan's ID -- once.
void CheckSmb2uMushroomReports() {
    namespace Ram = Games::SMB2U::Ram;
    for (uint8_t which = 0; which < 2; ++which) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb2u_mushroom"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.reportChecks = true;
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) {
            r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        }
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        auto put = [&](uint32_t a, uint8_t v) { r.bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
        for (int f = 0; f < 300 && w8(Ram::Player_InAirFlag) != 0; ++f) r.Frame(0);
        const uint32_t expected = Randomizer::Smb2MushroomLocation(0, which);
        r.checks.clear();
        // SMB2U_SpawnSubspaceMushroom's writes, on the player.
        constexpr uint8_t kMushroom = 0x3F;
        put(Ram::NorSpr_SpriteID, kMushroom);
        put(Ram::NorSpr_CurrentStatus, 0x01);
        put(Ram::NorSpr_XPosLo, w8(Ram::Player_XPosLo));
        put(Ram::NorSpr_XPosHi, w8(Ram::Player_XPosHi));
        put(Ram::NorSpr_YPosLo, w8(Ram::Player_YPosLo));
        put(Ram::NorSpr_YPosHi, w8(Ram::Player_YPosHi));
        put(0x79, which);
        for (uint32_t base : {uint32_t{0x86}, uint32_t{0xB1}, uint32_t{Ram::NorSpr_IsBeingCarriedFlag}, uint32_t{0x9F},
                              uint32_t{Ram::NorSpr_DisableHorizontalMovement}, uint32_t{0x5B}, uint32_t{0x0438},
                              uint32_t{0x0453}, uint32_t{Ram::NorSpr_FlashingTimer}, uint32_t{Ram::NorSpr_YSpeed},
                              uint32_t{Ram::NorSpr_XSpeed}}) {
            put(base, 0x00);
        }
        put(Ram::NorSpr_PropertyBits0065, static_cast<uint8_t>(r.bus.Read8(0x11CC45 + kMushroom) & 0x7F));
        put(Ram::NorSpr_PropertyBits046E, r.bus.Read8(0x11CC8C + kMushroom));
        put(Ram::NorSpr_PropertyBits0489, r.bus.Read8(0x11CD1A + kMushroom));
        put(Ram::NorSpr_PropertyBits0492, r.bus.Read8(0x11CCD3 + kMushroom));
        put(Ram::NorSpr_SpriteListIndex, 0xFF);
        for (int f = 0; f < 4; ++f) r.Frame(0);
        r.Shot("smb2_mushroom" + std::to_string(which) + "_plain");
        // Lying there with Archipelago's colours on (a useful item): its cap
        // takes the useful tint, and only the cap's colours.
        // (As UI::ItemClasses: None once the file has the location checked.)
        r.itemClasses = [expected, &r](uint32_t id) {
            return id == expected && !r.save->Records().IsChecked(0, id) ? Randomizer::ItemClass::Useful
                                                                         : Randomizer::ItemClass::None;
        };
        for (int f = 0; f < 4; ++f) r.Frame(0);
        r.Shot("smb2_mushroom" + std::to_string(which) + "_tinted");
        int tinted = 0, wrong = 0;
        for (const Soup::PPU::ObjTint& t : r.ppu.ObjTints()) {
            if (t.tint == 0) continue;
            ++tinted;
            if (t.tint != static_cast<uint8_t>(Randomizer::ItemClass::Useful) || t.colors == 0 || t.colors == 0xFFFE) ++wrong;
        }
        const uint32_t useful = Randomizer::ItemClassColor(Randomizer::ItemClass::Useful);
        Check(tinted >= 1 && tinted <= 4 && wrong == 0 &&
                  r.ppu.BgTintColor(static_cast<int>(Randomizer::ItemClass::Useful)) == useful,
              "SMB2U: an uncollected mushroom " + std::to_string(which + 1) + " shows its item's class on its cap (" +
                  std::to_string(tinted) + " OAM entries tinted, only its red colours, in the useful colour)");
        // Picked up: CODE_12B06A collects a mushroom that is being carried
        // (lifted, the player not ducking).
        put(Ram::NorSpr_IsBeingCarriedFlag, 0x01);
        put(Ram::Player_CarryingSomethingFlag, 0x01);
        const uint8_t before = w8(Ram::NorSpr3F_Mushroom_CollectedMushroom1 + which);
        bool reported = false;
        for (int f = 0; f < 30 && !reported; ++f) {
            r.Frame(0);
            reported = std::find(r.checks.begin(), r.checks.end(), expected) != r.checks.end();
        }
        for (int f = 0; f < 30; ++f) r.Frame(0);
        std::string got;
        for (uint32_t id : r.checks) got += " [" + Randomizer::LocationName(id) + "]";
        bool anyTint = false;
        for (const Soup::PPU::ObjTint& t : r.ppu.ObjTints()) anyTint = anyTint || t.tint != 0;
        Check(!anyTint, "SMB2U: collected, nothing is tinted any more");
        Check(reported && r.checks.size() == 1 && w8(Ram::NorSpr3F_Mushroom_CollectedMushroom1 + which) == before + 1 &&
                  Randomizer::IsLocation(expected),
              "SMB2U: collecting 1-1's mushroom " + std::to_string(which + 1) + " reports it, once: " +
                  Randomizer::LocationName(expected) + (reported ? "" : " -- got" + got));
    }
}

// Archipelago's item-class colours (Randomizer/CheckTints.h). The games place
// a tint through their own tilemap layouts (the Map16 ring's columns, Layer
// 1's position, BG1 mod 512); this checks the result the other way round,
// from the screen: every screen pixel whose BG1 entry is tinted (through the
// PPU's scroll registers) must lie in a check cell of the running area
// (through the camera), in that check's class, and every check cell on
// screen whose tile is still there must be tinted.
Randomizer::ItemClass TestItemClass(uint32_t id) {
    switch (Randomizer::LocationKind(id)) {
        case Randomizer::CheckKind::Coin: return Randomizer::ItemClass::Progression;
        case Randomizer::CheckKind::Block: return Randomizer::ItemClass::Useful;
        case Randomizer::CheckKind::Grass: return Randomizer::ItemClass::Filler;
        case Randomizer::CheckKind::ToadHouseChest:
            return static_cast<Randomizer::ItemClass>(1 + Randomizer::LocationSub(id) % 3);
        default: return Randomizer::ItemClass::None;
    }
}

struct TintCell {
    int x, y;     // level pixel, top-left of the 16x16 cell
    uint32_t id;
    bool present; // the cell still holds the check's tile
};

struct TintMeasure {
    int stray = 0, wrongClass = 0, tinted = 0, missed = 0;
    std::string Text() const {
        char t[160];
        std::snprintf(t, sizeof t, "%d cells tinted, %d on screen untinted, %d stray pixels, %d in the wrong class",
                      tinted, missed, stray, wrongClass);
        return t;
    }
    bool Ok() const { return tinted > 0 && missed == 0 && stray == 0 && wrongClass == 0; }
    void Add(const TintMeasure& m) {
        stray += m.stray;
        wrongClass += m.wrongClass;
        tinted += m.tinted;
        missed += m.missed;
    }
};

// Screen pixel (x, y) shows BG row y + 1 under the scroll, so its level pixel
// is (x + cameraX, y + 1 + cameraY).
TintMeasure MeasureTints(const Soup::PPU& ppu, const std::vector<TintCell>& cells, int cameraX, int cameraY, int maxY) {
    TintMeasure m;
    std::map<std::pair<int, int>, const TintCell*> at;
    for (const TintCell& c : cells) at[{c.x >> 4, c.y >> 4}] = &c;
    for (int y = 0; y < maxY; ++y) {
        for (int x = 0; x < 256; ++x) {
            const uint8_t t = ppu.DebugBgTintAtScreen(0, x, y);
            if (t == 0) continue;
            const auto it = at.find({(x + cameraX) >> 4, (y + 1 + cameraY) >> 4});
            if (it == at.end()) {
                ++m.stray;
            } else if (t != static_cast<uint8_t>(TestItemClass(it->second->id))) {
                ++m.wrongClass;
            }
        }
    }
    for (const TintCell& c : cells) {
        const int sx = c.x + 8 - cameraX, sy = c.y + 8 - 1 - cameraY;
        if (!c.present || sx < 0 || sx >= 256 || sy < 0 || sy >= maxY) continue;
        (ppu.DebugBgTintAtScreen(0, sx, sy) == static_cast<uint8_t>(TestItemClass(c.id)) ? m.tinted : m.missed)++;
    }
    return m;
}

template <typename GameT>
TintMeasure MeasureSmbTints(Rig& r, uint8_t gameIndex, GameT& game) {
    const int left = r.bus.Read8(0x7E071A) * 256 + r.bus.Read8(0x7E071C);
    std::vector<TintCell> cells;
    for (const auto& pk : Randomizer::PickupsInArea(gameIndex, game.DebugPickupArea(), game.DebugPickupVariant())) {
        const int column = pk.position >> 4, row = pk.position & 0x0F;
        const uint8_t tile = r.bus.Read8(0x7E0500 + ((column >> 4) & 1) * 0xD0 + (column & 0x0F) + row * 0x10);
        cells.push_back({column * 16, 0x20 + row * 16, pk.Id(), tile == pk.tile});
    }
    return MeasureTints(r.ppu, cells, left, 0, 224);
}

void CheckItemClassTints() {
    std::printf("\n-- Archipelago's item-class colours on the checks (Randomizer/CheckTints.h) --\n");
    // SMB1 and The Lost Levels: 1-1, walked into.
    for (uint8_t gameIndex = 0; gameIndex < 2; ++gameIndex) {
        const char* who = gameIndex == 0 ? "SMB1" : "The Lost Levels";
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_tints"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.itemClasses = TestItemClass;
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(gameIndex == 0 ? 0x02 : 0x04, 0x00, 0x00);
        for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        WaitInLevel(r, 1500);
        TintMeasure total;
        for (int f = 0; f < 300; ++f) {
            r.Frame(Input::kRight);
            if (f % 10 == 9) {
                total.Add(gameIndex == 0 ? MeasureSmbTints(r, 0, r.cart->Smb1()) : MeasureSmbTints(r, 1, r.cart->Smbll()));
            }
        }
        r.Shot(gameIndex == 0 ? "tints_smb1" : "tints_smbll");
        Check(total.Ok(), std::string(who) + ": walking into 1-1, " + total.Text());
    }

    // SMB2U: 1-3's first area (horizontal), run through to its patches, and
    // 1-1's (vertical), the player walking off the pillar and falling to its
    // patch. (The camera only ever scrolls with the player, so no teleport.)
    for (uint8_t level = 2; level != 0xFF; level = level == 2 ? 0 : 0xFF) {
        namespace Ram = Games::SMB2U::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_tints"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.itemClasses = TestItemClass;
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, level);
        for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) {
            r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        }
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        TintMeasure total;
        int mostTinted = 0;
        for (int f = 0; f < 600; ++f) {
            const uint16_t pad = level == 2 ? static_cast<uint16_t>(Input::kRight | Input::kY | ((f % 60) < 12 ? Input::kA : 0))
                                            : (f < 24 ? Input::kRight : 0);
            r.Frame(pad);
            if (f % 4 != 3) continue;
            const uint8_t sub = w8(Ram::Level_CurrentSublevelOfLevel);
            const bool horizontal = w8(Ram::Level_IsHorizontalLevelFlag) != 0;
            const int cameraX = w8(Ram::Global_CameraXPosHi) * 256 + w8(Ram::Global_CameraXPosLo);
            const int cameraY = horizontal ? 0 : w8(Ram::Global_CameraYPosHi) * 256 + w8(Ram::Global_CameraYPosLo);
            std::vector<TintCell> cells;
            for (const auto& pk : Randomizer::PickupsInArea(2, static_cast<uint8_t>(w8(Ram::Level_CurrentLevel) * 10 + sub), false)) {
                const uint8_t screen = static_cast<uint8_t>(pk.position >> 8), cell = static_cast<uint8_t>(pk.position);
                const int x = horizontal ? screen * 256 + (cell & 0x0F) * 16 : (cell & 0x0F) * 16;
                const int y = horizontal ? (cell >> 4) * 16 : screen * 240 + (cell >> 4) * 16;
                const uint8_t t = r.bus.Read8(Smb2uCellAddress(r, sub, screen, cell));
                cells.push_back({x, y, pk.Id(), t == pk.tile});
            }
            const TintMeasure m = MeasureTints(r.ppu, cells, cameraX, cameraY, 224);
            if (std::getenv("SOUP_TINT_DEBUG")) {
                std::printf("  [tint] f%d cam %d,%d player %d,%d cells %zu tinted %d missed %d words %d\n", f, cameraX, cameraY,
                            w8(Ram::Player_XPosHi) * 256 + w8(Ram::Player_XPosLo), w8(Ram::Player_YPosHi) * 256 + w8(Ram::Player_YPosLo),
                            cells.size(), m.tinted, m.missed, r.ppu.BgTintedWords());
            }
            total.Add(m);
            if (m.tinted > mostTinted) {
                mostTinted = m.tinted;
                r.Shot(level == 2 ? "tints_smb2u_13" : "tints_smb2u_11");
            }
        }
        Check(total.Ok(), std::string("SMB2U: ") + (level == 2 ? "1-3's first area" : "1-1's first area (vertical)") + ", " +
                              total.Text());
    }

    // SMB3: 1-1, walked into, and world 1's Toad house with its three chests
    // (the playfield only: the status bar's rows are another scroll).
    for (int house = 0; house < 2; ++house) {
        namespace Ram = Games::SMB3::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_tints"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.reportChecks = true;
        r.toadHouseAllChests = true;
        r.itemClasses = TestItemClass;
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        const bool in = house ? EnterSmb3Panel(r, 0x4, 0x0C) : EnterSmb3Panel(r, 0x2, 0x04);
        TintMeasure total;
        for (int f = 0; f < 300 && in; ++f) {
            r.Frame(house == 0 && f > 120 ? Input::kRight : 0);
            if (f < 120 || f % 10 != 9) continue;
            const int cameraX = w8(0x0211) * 256 + w8(0x0210), cameraY = w8(0x0217) * 256 + w8(0x0216);
            std::vector<TintCell> cells;
            auto& g = r.cart->Smb3();
            const bool vertical = w8(Ram::Level_IsVerticalLevelFlag) != 0;
            if (const int area = Randomizer::Smb3AreaIndex(g.DebugAreaData()); area >= 0) {
                for (const auto& pk : Randomizer::PickupsInArea(3, static_cast<uint8_t>(area), false)) {
                    const int k = pk.position;
                    const int x = vertical ? (k & 0x0F) * 16 : (k / 0x1B0) * 256 + ((k % 0x1B0) & 0x0F) * 16;
                    const int y = vertical ? (k >> 4) * 16 : ((k % 0x1B0) >> 4) * 16;
                    cells.push_back({x, y, pk.Id(), g.DebugLevelTile(x, y) == pk.tile});
                }
            }
            if (house) {
                constexpr int kLidX[3] = {0x40, 0x70, 0xA0};
                for (int chest = 0; chest < 3; ++chest) {
                    const uint32_t id = Randomizer::Smb3ChestLocation(0x040C, static_cast<uint8_t>(chest));
                    const bool closed = g.DebugLevelTile(kLidX[chest], 0x180) == 0x81;
                    for (int dy = 0; dy < 32; dy += 16) {
                        for (int dx = 0; dx < 32; dx += 16) cells.push_back({kLidX[chest] + dx, 0x180 + dy, id, closed});
                    }
                }
            }
            total.Add(MeasureTints(r.ppu, cells, cameraX, cameraY, 192));
        }
        r.Shot(house ? "tints_smb3_house" : "tints_smb3_11");
        Check(in && total.Ok(), std::string("SMB3: ") + (house ? "world 1's Toad house, its three chests" : "1-1, walked into") +
                                    ", " + total.Text());
        // Only the 192 rows above the status bar show the level: a pickup
        // 192-239 rows below the camera is under the bar, and a tint on its
        // cell's words would colour the bar's own words, the level's map
        // wrapping onto them. 1-1's camera rests at the bottom, where those
        // rows are past the level, so it is moved up for one tint pass at a
        // time (and put back): no pickup in that band may be tinted, and
        // the ones above it still are.
        if (house == 0 && in) {
            auto put = [&](uint32_t a, uint8_t v) { r.bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
            auto& g = r.cart->Smb3();
            const uint8_t lo = static_cast<uint8_t>(w8(0x0216)), hi = static_cast<uint8_t>(w8(0x0217));
            const int cameraX = w8(0x0211) * 256 + w8(0x0210);
            int band = 0, bandTinted = 0, above = 0, aboveTinted = 0;
            const int area = Randomizer::Smb3AreaIndex(g.DebugAreaData());
            for (int cameraY = 0x20; cameraY <= 0xF0 && area >= 0; cameraY += 0x10) {
                put(0x0216, static_cast<uint8_t>(cameraY));
                put(0x0217, static_cast<uint8_t>(cameraY >> 8));
                g.UpdateCheckTints();
                for (const auto& pk : Randomizer::PickupsInArea(3, static_cast<uint8_t>(area), false)) {
                    const int k = pk.position;
                    const int x = (k / 0x1B0) * 256 + ((k % 0x1B0) & 0x0F) * 16, y = ((k % 0x1B0) >> 4) * 16;
                    if (x - cameraX < 0 || x - cameraX >= 240 || g.DebugLevelTile(x, y) != pk.tile) continue;
                    const bool tinted = r.ppu.BgTintAt(r.ppu.BgTilemapWordAddress(0, (x & 0x1FF) >> 3, (y & 0x1FF) >> 3)) != 0;
                    if (y - cameraY >= 192 && y - cameraY < 240) {
                        ++band;
                        bandTinted += tinted;
                    } else if (y - cameraY >= 0 && y - cameraY < 176) {
                        ++above;
                        aboveTinted += tinted;
                    }
                }
            }
            put(0x0216, lo);
            put(0x0217, hi);
            g.UpdateCheckTints();
            char what[200];
            std::snprintf(what, sizeof what,
                          "SMB3: 1-1 with the camera moved up, %d of %d pickups under the status bar's rows tinted (none may be), %d of %d "
                          "above them",
                          bandTinted, band, aboveTinted, above);
            Check(band > 0 && bandTinted == 0 && above > 0 && aboveTinted == above, what);
        }
    }

    // SMB3's giant ?-blocks are sprites: one put in a free slot on 1-1's
    // screen is tinted -- OBJ tints on the entries its slot drew -- in the
    // class of the check its hit would name; with no class, not at all.
    for (const bool classed : {true, false}) {
        namespace Ram = Games::SMB3::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_tints"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.reportChecks = true;
        r.itemClasses = classed ? Randomizer::ItemClassLookup(TestItemClass)
                                : Randomizer::ItemClassLookup([](uint32_t) { return Randomizer::ItemClass::None; });
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        auto put = [&](uint32_t a, uint8_t v) { r.bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
        const bool in = EnterSmb3Panel(r, 0x2, 0x04);
        for (int f = 0; f < 150 && in; ++f) r.Frame(0); // past the iris
        int slot = -1;
        for (int s2 = 4; s2 >= 0 && slot < 0; --s2) {
            if (w8(Ram::Level_NorSpr_CurrentStatus + s2) == 0) slot = s2;
        }
        auto& g = r.cart->Smb3();
        const int px = w8(Ram::Level_Player_XPosLo) | (w8(Ram::Level_Player_XPosHi) << 8);
        const int py = w8(Ram::Level_Player_YPosLo) | (w8(Ram::Level_Player_YPosHi) << 8);
        const int x = (px + 48) & ~0x0F, y = (py - 48) & ~0x0F;
        Randomizer::ItemClass want = Randomizer::ItemClass::None;
        int tinted = 0, wrong = 0;
        if (in && slot >= 0) {
            put(Ram::Level_NorSpr_SpriteID + slot, 0x98);
            put(Ram::Level_NorSpr_CurrentStatus + slot, 0x01);
            put(Ram::Level_NorSpr_XPosLo + slot, static_cast<uint8_t>(x));
            put(Ram::Level_NorSpr_XPosHi + slot, static_cast<uint8_t>(x >> 8));
            put(Ram::Level_NorSpr_YPosLo + slot, static_cast<uint8_t>(y));
            put(Ram::Level_NorSpr_YPosHi + slot, static_cast<uint8_t>(y >> 8));
            for (int f = 0; f < 6; ++f) r.Frame(0);
            if (classed) r.Shot("tints_smb3_giant");
            const int area = Randomizer::Smb3AreaIndex(g.DebugAreaData());
            if (area >= 0) {
                want = TestItemClass(Randomizer::PickupLocation(3, Randomizer::CheckKind::Block, static_cast<uint8_t>(area),
                                                                g.DebugLevelTilePosition(x, y), true));
            }
            for (const Soup::PPU::ObjTint& t : r.ppu.ObjTints()) {
                if (t.tint == 0) continue;
                ++tinted;
                if (t.tint != static_cast<uint8_t>(want)) ++wrong;
            }
        }
        if (classed) {
            Check(in && slot >= 0 && want != Randomizer::ItemClass::None && tinted >= 4 && wrong == 0,
                  "SMB3: a giant ? block on screen takes its check's colour: " + std::to_string(tinted) +
                      " OBJ entries tinted, " + std::to_string(wrong) + " in another class (block still there: " +
                      (w8(Ram::Level_NorSpr_SpriteID + (slot < 0 ? 0 : slot)) == 0x98 ? "yes" : "no") + ")");
        } else {
            Check(in && slot >= 0 && tinted == 0, "SMB3: with no class for it, a giant ? block is not tinted (" +
                                                      std::to_string(tinted) + ")");
        }
    }

    // The faithful path: no lookup, no tints.
    {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_tints"))) {
            Check(false, "boot");
            return;
        }
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
        for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        WaitInLevel(r, 1500);
        int words = 0;
        for (int f = 0; f < 110; ++f) {
            r.Frame(Input::kRight);
            words += r.ppu.BgTintedWords();
        }
        Check(words == 0, "Normal mode: 110 frames of 1-1, no BG word ever tinted");
    }
}

struct PickupScan {
    std::vector<Randomizer::Pickup> pickups;
    std::vector<uint32_t> smb3Areas;
};

PickupScan ScanAllPickups() {
    PickupScan scan;
    scan.pickups = ScanSmb1Pickups();
    const auto smbll = ScanSmbllPickups();
    scan.pickups.insert(scan.pickups.end(), smbll.begin(), smbll.end());
    const auto smb2u = ScanSmb2uPickups();
    scan.pickups.insert(scan.pickups.end(), smb2u.begin(), smb2u.end());
    const Smb3ScanResult smb3 = ScanSmb3Pickups();
    scan.pickups.insert(scan.pickups.end(), smb3.pickups.begin(), smb3.pickups.end());
    scan.smb3Areas = smb3.areas;
    return scan;
}

std::string PickupsInc(const std::vector<Randomizer::Pickup>& pickups) {
    std::string text =
        "// Generated by Tools/RandomizerCheck --scan-pickups: the coins, blocks, grass and SMB2\n"
        "// mushrooms every reachable area holds, from each game's own level loader. Do not edit\n"
        "// by hand.\n"
        "// {game, kind, area, position, variant, tile, level, bonus}\n";
    for (const Randomizer::Pickup& p : pickups) {
        const char* kind = p.kind == Randomizer::CheckKind::Coin       ? "Coin"
                           : p.kind == Randomizer::CheckKind::Grass    ? "Grass"
                           : p.kind == Randomizer::CheckKind::Mushroom ? "Mushroom"
                                                                       : "Block";
        char line[160];
        std::snprintf(line, sizeof line, "{%u, CheckKind::%s, 0x%02X, 0x%04X, %s, 0x%02X, %u, %s},\n", p.game, kind, p.area,
                      p.position, p.variant ? "true" : "false", p.tile, p.level, p.bonus ? "true" : "false");
        text += line;
    }
    return text;
}


// SMB1 and The Lost Levels at runtime: the pickups the scan lists are the
// ones a real bump and a real coin report. Mario is put under a ? block and
// jumps; then an area with coins is entered and Mario is put on one.
template <typename GameT>
void CheckSmbPickupReports(uint8_t gameIndex, uint8_t gameX2, GameT& (Games::SMAS::Cartridge::*module)()) {
    const char* who = gameIndex == 0 ? "SMB1" : "The Lost Levels";
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_pickups"))) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.reportChecks = true;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(gameX2, 0x00, 0x00);
    for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    WaitInLevel(r, 1500);
    GameT& game = ((*r.cart).*module)();
    const auto pickups = Randomizer::Pickups(gameIndex);
    auto mario = [&](int x, int y) {
        r.bus.Write8(0x7E0078, static_cast<uint8_t>(x >> 8));
        r.bus.Write8(0x7E0219, static_cast<uint8_t>(x));
        r.bus.Write8(0x7E00BB, 0x01);
        r.bus.Write8(0x7E0237, static_cast<uint8_t>(y));
    };
    // 1-1's first ? block: run most of the way, let him stop, put him
    // under it (his speed would otherwise carry him past), a standing jump.
    const uint8_t oneOne = static_cast<uint8_t>(r.bus.Read8(gameIndex == 0 ? Games::SMB1::kROM_LevelData_LevelIDsAndTileset
                                                                         : Games::SMBLL::kROM_LevelData_LevelIDsAndTileset) & 0x7F);
    const Randomizer::Pickup* block = nullptr;
    for (const auto& pk : pickups) {
        if (pk.area == oneOne && pk.kind == Randomizer::CheckKind::Block && !pk.variant &&
            (block == nullptr || pk.position < block->position)) {
            block = &pk;
        }
    }
    bool bumped = false;
    if (block != nullptr) {
        const int target = (block->position >> 4) * 16;
        auto x = [&] { return (Wram(r, 0x0078) << 8) | Wram(r, 0x0219); };
        for (int f = 0; f < 600 && x() < target - 48; ++f) r.Frame(Input::kRight);
        for (int f = 0; f < 90; ++f) r.Frame(0); // he slides to a stop; the camera has followed
        mario(target, Wram(r, 0x0237));
        for (int f = 0; f < 10; ++f) r.Frame(0);
        for (int f = 0; f < 60 && !bumped; ++f) {
            r.Frame(f < 25 ? Input::kA : 0);
            bumped = std::find(r.checks.begin(), r.checks.end(), block->Id()) != r.checks.end();
        }
    }
    if (!bumped) {
        std::printf("  reported instead:");
        for (uint32_t id : r.checks) {
            std::printf(" [%08X %s]", id, Randomizer::LocationName(id).c_str());
        }
        std::printf(" mario x %d y %d\n", (Wram(r, 0x0078) << 8) | Wram(r, 0x0219), Wram(r, 0x0237));
    }
    Check(block != nullptr && bumped, std::string(who) + ": jumping into 1-1's first ? block reports the scan's " +
                                          (block ? Randomizer::LocationName(block->Id()) : std::string("(none found)")));
    // A coin: the first coin of the first area the scan found any in.
    const Randomizer::Pickup* coin = nullptr;
    for (const auto& pk : pickups) {
        // One on the area's first screen, where Mario can be put.
        if (pk.kind == Randomizer::CheckKind::Coin && !pk.variant && (pk.position >> 4) >= 3 && (pk.position >> 4) <= 12) {
            coin = &pk;
            break;
        }
    }
    bool collected = false;
    if (coin != nullptr) {
        const auto levels = Randomizer::Levels(gameIndex);
        const auto& lv = levels[coin->level];
        game.DebugEnterArea(coin->area, lv.world, 0x00, lv.level, false);
        for (int f = 0; f < 900 && !(game.GameMode() == 0x01 && game.CurrentState() == 0x03); ++f) r.Frame(0);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        r.checks.clear();
        // Mario's box over the coin's cell (row 0 is Y $20; small Mario's
        // body is the 16 lines from Y + $10).
        const int column = coin->position >> 4, row = coin->position & 0x0F;
        for (int f = 0; f < 20 && !collected; ++f) {
            mario(column * 16, 0x20 + row * 16 - 0x10);
            r.Frame(0);
            collected = std::find(r.checks.begin(), r.checks.end(), coin->Id()) != r.checks.end();
        }
    }
    Check(coin != nullptr && collected, std::string(who) + ": Mario on a coin the scan lists reports it: " +
                                            (coin ? Randomizer::LocationName(coin->Id()) : std::string("(none found)")));
    std::error_code ec;
    fs::remove_all(FreshDir("smas_randomizer_check_pickups"), ec);
}


// SMB3 at runtime: a jump into 1-1's first ? blocks, and Mario put on a
// scanned coin in the first screen of its area, report the scan's IDs.
void CheckSmb3PickupReports() {
    namespace Ram = Games::SMB3::Ram;
    auto names = [](const std::vector<uint32_t>& ids) {
        std::string text;
        for (uint32_t id : ids) text += " [" + Randomizer::LocationName(id) + "]";
        return text;
    };
    const auto pickups = Randomizer::Pickups(3);
    const int oneOne = Randomizer::Smb3AreaIndex(0x249F2E);
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb3_pickups"))) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.reportChecks = true;
    r.levelReentry = true;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto put = [&](uint32_t a, uint8_t v) { r.bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
    // 1-1's ? blocks at columns 11-12 (row 22): under them, a jump.
    bool bumped = false;
    std::vector<uint32_t> blockIds;
    for (const auto& pk : pickups) {
        if (static_cast<int>(pk.area) == oneOne && pk.kind == Randomizer::CheckKind::Block) blockIds.push_back(pk.Id());
    }
    if (EnterSmb3Panel(r, 0x2, 0x04)) {
        for (int f = 0; f < 300; ++f) r.Frame(0); // past the iris: no tile collision before it opens
        r.checks.clear();
        put(Ram::Level_Player_XPosLo, 0xB4); // under the pair ($63 at X $B0 and $C0, Y $160)
        put(Ram::Level_Player_XPosHi, 0x00);
        for (int f = 0; f < 20; ++f) r.Frame(0);
        for (int f = 0; f < 60 && !bumped; ++f) {
            r.Frame(f < 20 ? Input::kA : 0);
            for (uint32_t id : r.checks) bumped = bumped || std::find(blockIds.begin(), blockIds.end(), id) != blockIds.end();
        }
    }
    Check(oneOne >= 0 && bumped, "SMB3: jumping into 1-1's first ? blocks reports one the scan lists:" + names(r.checks));

    // A coin on the first screen of a panel's own area (whose tileset and
    // sprite list the panel tables give).
    auto r16 = [&](uint32_t a) { return static_cast<uint32_t>(r.bus.Read8(a) | (r.bus.Read8(a + 1) << 8)); };
    auto r24 = [&](uint32_t a) { return r16(a) | (static_cast<uint32_t>(r.bus.Read8(a + 2)) << 16); };
    auto panelOf = [&](uint32_t level, uint32_t& sprites, uint8_t& tileset) {
        for (uint32_t w = 0; w < 8; ++w) {
            const uint32_t y0 = 0x210000 | r16(0x21D87D + 2 * w), x0 = 0x210000 | r16(0x21D88F + 2 * w);
            const uint32_t sp = 0x210000 | r16(0x21D8A1 + 2 * w), lv = 0x210000 | r16(0x21D8B3 + 2 * w);
            for (uint32_t i = 0; i < x0 - y0; ++i) {
                if (r24(lv + 3 * i) != level) continue;
                sprites = r24(sp + 3 * i);
                tileset = r.bus.Read8(y0 + i) & 0x0F;
                return true;
            }
        }
        return false;
    };
    const Randomizer::Pickup* coin = nullptr;
    uint32_t coinLevel = 0, coinSprites = 0;
    uint8_t coinTileset = 0;
    for (const auto& pk : pickups) {
        if (pk.kind != Randomizer::CheckKind::Coin || pk.bonus) continue;
        const uint32_t level = Randomizer::Smb3AreaPointers()[pk.area];
        if (!panelOf(level, coinSprites, coinTileset) || coinTileset == 0x0A) continue;
        const uint16_t address = static_cast<uint16_t>(pk.position + 0x2000);
        if (address >= 0x21B0) continue; // the first screen of a horizontal area
        const int column = address & 0x0F, row = (address - 0x2000) >> 4;
        if (column < 3 || row < 4 || row > 24) continue;
        coin = &pk;
        coinLevel = level;
        break;
    }
    bool collected = false;
    if (coin != nullptr) {
        Smb3StageExit(r, true);
        const uint16_t address = static_cast<uint16_t>(coin->position + 0x2000);
        const int x = (address & 0x0F) * 16, y = ((address - 0x2000) >> 4) * 16;
        r.cart->Smb3().DebugForceLevel(coinLevel, coinSprites, coinTileset);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x40);
        r.Frame(0);
        const int before = r.smb3LevelFrames;
        for (int f = 0; f < 900 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        r.checks.clear();
        for (int f = 0; f < 20 && !collected; ++f) {
            put(Ram::Level_Player_XPosLo, static_cast<uint8_t>(x));
            put(Ram::Level_Player_XPosHi, static_cast<uint8_t>(x >> 8));
            put(Ram::Level_Player_YPosLo, static_cast<uint8_t>(y - 16));
            put(Ram::Level_Player_YPosHi, static_cast<uint8_t>((y - 16) >> 8));
            r.Frame(0);
            collected = std::find(r.checks.begin(), r.checks.end(), coin->Id()) != r.checks.end();
        }
        (void)w8;
    }
    Check(coin != nullptr && collected, "SMB3: Mario on a coin the scan lists reports it: " +
                                            (coin ? Randomizer::LocationName(coin->Id()) : std::string("(none found)")) +
                                            (collected ? "" : " -- got" + names(r.checks)));

    // A frozen coin (Smb3FrozenCoin): Fire Mario standing just left of one,
    // facing it, throws a fireball; it thaws into a coin ($40) and touching
    // that reports the scan's ID. (The scan once took the frozen Muncher,
    // $56, for the coin: no fireball ever made one of those a coin.)
    const Randomizer::Pickup* ice = nullptr;
    bool thawed = false, iceCollected = false;
    for (const auto& pk : pickups) {
        uint32_t sprites = 0;
        uint8_t tileset = 0;
        const uint32_t level = Randomizer::Smb3AreaPointers()[pk.area];
        if (!Smb3FrozenCoin(pk) || pk.bonus || !panelOf(level, sprites, tileset)) continue;
        if (ice == nullptr) {
            Smb3StageExit(r, true);
            r.cart->Smb3().DebugForceLevel(level, sprites, tileset);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x40);
            r.Frame(0);
            const int before = r.smb3LevelFrames;
            for (int f = 0; f < 900 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
            for (int f = 0; f < 30; ++f) r.Frame(0);
        }
        // One with open air on its left over something to stand on (the
        // level's tile memory, as the schematics read it).
        Games::SMB3::Game& g = r.cart->Smb3();
        const int k = pk.position, x = (k / 0x1B0) * 256 + ((k % 0x1B0) & 0x0F) * 16, y = ((k % 0x1B0) >> 4) * 16;
        const uint8_t left = g.DebugLevelTile(x - 16, y), under = g.DebugLevelTile(x - 16, y + 16);
        if (left >= w8(Ram::Global_Map16FloorTileAttributeTable + (left >> 6)) ||
            under < w8(Ram::Global_Map16FloorTileAttributeTable + (under >> 6))) {
            ice = &pk; // (tried, so the level is loaded; look on)
            continue;
        }
        ice = &pk;
        put(Ram::Level_Player_CurrentPowerUp, 0x02); // fire
        r.checks.clear();
        // The camera ($0210/$0211) put over him too: SMB3 scrolls by his
        // movement, and a fireball off the screen is gone at once.
        const int camera = std::max(0, x - 16 - 0x70);
        for (int f = 0; f < 250 && !thawed; ++f) {
            put(0x0210, static_cast<uint8_t>(camera));
            put(0x0211, static_cast<uint8_t>(camera >> 8));
            put(Ram::Level_Player_XPosLo, static_cast<uint8_t>(x - 16));
            put(Ram::Level_Player_XPosHi, static_cast<uint8_t>((x - 16) >> 8));
            put(Ram::Level_Player_YPosLo, static_cast<uint8_t>(y - 16));
            put(Ram::Level_Player_YPosHi, static_cast<uint8_t>((y - 16) >> 8));
            put(Ram::Level_Player_FacingDirection, 0x40); // right
            r.Frame(f >= 10 && (f % 16) < 2 ? Input::kY : 0);
            thawed = g.DebugLevelTile(x, y) == 0x40;
        }
        for (int f = 0; f < 20 && thawed && !iceCollected; ++f) {
            put(Ram::Level_Player_XPosLo, static_cast<uint8_t>(x));
            put(Ram::Level_Player_XPosHi, static_cast<uint8_t>(x >> 8));
            put(Ram::Level_Player_YPosLo, static_cast<uint8_t>(y - 16));
            put(Ram::Level_Player_YPosHi, static_cast<uint8_t>((y - 16) >> 8));
            r.Frame(0);
            iceCollected = std::find(r.checks.begin(), r.checks.end(), pk.Id()) != r.checks.end();
        }
        break;
    }
    Check(ice != nullptr && thawed && iceCollected,
          "SMB3: Fire Mario's fireball thaws a frozen coin the scan lists, and touching it reports it: " +
              (ice ? Randomizer::LocationName(ice->Id()) : std::string("(none found)")) +
              (thawed ? "" : " -- NOT thawed") + (iceCollected ? "" : " -- got" + names(r.checks)));

    // A giant ?-block: a sprite, which the scan reads from its area's sprite
    // list. World 6's bonus rooms hold 6-3's Tanooki suit block; the rooms'
    // sprite list is their table's two bytes in 1-1's bank (LevelEngineExit).
    const Randomizer::Pickup* giant = nullptr;
    int world = -1;
    for (const auto& pk : pickups) {
        if (pk.kind != Randomizer::CheckKind::Block || !pk.variant || pk.tile != 0x98 || giant != nullptr) continue;
        for (uint32_t w = 0; w < 8; ++w) {
            if (r24(0x21EF56 + 3 * w) == Randomizer::Smb3AreaPointers()[pk.area]) {
                giant = &pk; // (the first in a world's bonus rooms)
                world = static_cast<int>(w);
            }
        }
    }
    bool hit = false;
    std::string where;
    uint32_t oneOneSprites = 0;
    uint8_t oneOneTileset = 0;
    if (giant != nullptr && panelOf(0x249F2E, oneOneSprites, oneOneTileset)) {
        const uint32_t level = Randomizer::Smb3AreaPointers()[giant->area];
        if (world >= 0) {
            Smb3StageExit(r, true);
            const uint32_t sprites = (oneOneSprites & 0xFF0000u) | r16(0x21EF6E + 3u * static_cast<uint32_t>(world));
            r.cart->Smb3().DebugForceLevel(level, sprites, r.bus.Read8(0x21EF86 + static_cast<uint32_t>(world)));
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x40);
            r.Frame(0);
            const int before = r.smb3LevelFrames;
            for (int f = 0; f < 900 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
            for (int f = 0; f < 30; ++f) r.Frame(0);
            // Its cell: a horizontal area's tile memory is $1B0 bytes a screen.
            const int offset = giant->position, screen = offset / 0x1B0, rem = offset % 0x1B0;
            const int x = (screen * 16 + (rem & 0x0F)) * 16, y = (rem >> 4) * 16;
            where = " at (" + std::to_string(x) + ", " + std::to_string(y) + ")";
            // The camera carried there (sprites spawn as it reaches their
            // column), the player a little under the block.
            const int from = w8(Ram::Level_Player_XPosLo) | (w8(Ram::Level_Player_XPosHi) << 8);
            auto place = [&](int px, int py) {
                put(Ram::Level_Player_XPosLo, static_cast<uint8_t>(px));
                put(Ram::Level_Player_XPosHi, static_cast<uint8_t>(px >> 8));
                put(Ram::Level_Player_YPosLo, static_cast<uint8_t>(py));
                put(Ram::Level_Player_YPosHi, static_cast<uint8_t>(py >> 8));
            };
            for (int px = from; px != x + 8; px += px < x + 8 ? std::min(4, x + 8 - px) : std::max(-4, x + 8 - px)) {
                place(px, y + 40);
                r.Frame(0);
            }
            // The block in sprite slot 0 as its list entry spawns it (Status01
            // lifts it a pixel), then its hit from below (CODE_29992B) run
            // directly: a forced load leaves the room in its entry, the
            // player frozen and the spawner still. What is checked is the
            // port's own part -- the hit names the block the scan listed.
            put(Ram::Level_NorSpr_SpriteID + 0, 0x98);
            put(Ram::Level_NorSpr_CurrentStatus + 0, 0x02);
            put(Ram::Level_NorSpr_XPosLo + 0, static_cast<uint8_t>(x));
            put(Ram::Level_NorSpr_XPosHi + 0, static_cast<uint8_t>(x >> 8));
            put(Ram::Level_NorSpr_YPosLo + 0, static_cast<uint8_t>(y - 1));
            put(Ram::Level_NorSpr_YPosHi + 0, static_cast<uint8_t>((y - 1) >> 8));
            put(Ram::NorSprXXX_GiantQuestionMarkBlock_AnimationFrame + 0, 0x00);
            r.checks.clear();
            r.cart->Smb3().DebugRunLevelEngine(0x29992B, 0x00);
            r.Frame(0);
            hit = std::find(r.checks.begin(), r.checks.end(), giant->Id()) != r.checks.end();
            // Once used (its frame set), a second hit reports nothing.
            r.checks.clear();
            put(Ram::NorSprXXX_GiantQuestionMarkBlock_AnimationFrame + 0, 0x01);
            r.cart->Smb3().DebugRunLevelEngine(0x29992B, 0x00);
            r.Frame(0);
            hit = hit && std::find(r.checks.begin(), r.checks.end(), giant->Id()) == r.checks.end();
        }
    }
    Check(giant != nullptr && hit, "SMB3: hitting a giant ? block from below reports it: " +
                                       (giant ? Randomizer::LocationName(giant->Id()) + where : std::string("(none scanned)")) +
                                       (hit ? "" : " -- got" + names(r.checks)));
}

constexpr const char* kPickupsIncPath = "Source/Randomizer/Generated/Pickups.inc";
constexpr const char* kSmb3AreasIncPath = "Source/Randomizer/Generated/Smb3Areas.inc";

std::string ReadText(const char* path) {
    std::string text;
    if (std::ifstream in{path, std::ios::binary}) {
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    std::erase(text, '\r');
    return text;
}

void CheckPickupCatalogue() {
    std::printf("\n-- the check catalogue's pickups: a fresh scan against Generated/ --\n");
    const PickupScan scan = ScanAllPickups();
    Check(ReadText(kPickupsIncPath) == PickupsInc(scan.pickups) && ReadText(kSmb3AreasIncPath) == Smb3AreasInc(scan.smb3Areas),
          "Source/Randomizer/Generated/Pickups.inc and Smb3Areas.inc are current (else: RandomizerCheck --scan-pickups, "
          "then CatalogExport Source/Randomizer/Catalog.json)");
}

// One visit to world 1's first Toad house ($040C). `allChests`: the
// Archipelago-mode house. Returns the checks it reported; `exited` says
// whether the house let the player go, and `items` how many reserve slots
// it filled.
struct ToadVisit {
    bool entered = false, exited = false, stayedBetween = true, boxClosed = true, refusedWhileOut = true;
    bool refusedReopen = true;
    int items = 0;
    std::vector<uint32_t> checks;
    // With apItems: whether the item box ever opened, and per chest opened
    // how many frames OAM 0-3 were drawn from the icon's bank in the colour
    // of that chest's class (TestItemClass) and in any other.
    bool boxEverOpened = false;
    std::vector<int> iconFrames, wrongColorFrames;
};

// The icon's one colour (colour 1: the class's) as
// Randomizer::WriteApIconColors writes it, in BGR555.
uint16_t ApIconClassColor(Randomizer::ItemClass c) {
    std::vector<uint8_t> colors(0x100);
    Randomizer::WriteApIconColors(colors.data(), 7, c);
    return static_cast<uint16_t>(colors[(7 * 16 + 1) * 2] | (colors[(7 * 16 + 1) * 2 + 1] << 8));
}

ToadVisit VisitToadHouse(bool allChests, const std::vector<int>& order, const std::string& shot, bool apItems = false) {
    namespace Ram = Games::SMB3::Ram;
    ToadVisit v;
    Rig r;
    const fs::path dir = FreshDir("smas_randomizer_check_smb3_toad");
    if (!r.Boot(dir)) return v;
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.reportChecks = true;
    r.toadHouseAllChests = allChests;
    r.toadHouseApItems = apItems;
    if (apItems) r.itemClasses = TestItemClass;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    v.entered = EnterSmb3Panel(r, 0x4, 0x0C) && w8(Ram::Global_TilesetFromHeader) == 0x07;
    if (!v.entered) return v;
    constexpr uint8_t kChestX[3] = {0x48, 0x78, 0xA8};
    auto itemOut = [&] {
        return w8(Ram::Level_NorSpr_CurrentStatus) != 0 &&
               w8(Ram::Level_NorSpr_SpriteID) == Games::SMB3::Def::SpriteID_NorSpr035_ToadHouseChestItem;
    };
    // Off the entrance ledge, onto the chests' lids.
    // (Toad's message holds him still until it has typed out.)
    for (int f = 0; f < 900 && w8(Ram::Level_Player_XPosLo) < 0x40; ++f) r.Frame(Input::kRight);
    for (int f = 0; f < 60; ++f) r.Frame(0);
    for (size_t i = 0; i < order.size() && !v.exited; ++i) {
        // Onto the chest, then Y.
        r.bus.Write8(0x7E0000u | Ram::Level_Player_XPosLo, kChestX[order[i]]);
        for (int f = 0; f < 10; ++f) r.Frame(0);
        r.Tap(Input::kY, 4, 2);
        if (!itemOut()) break;
        // A second chest while the item is out: nothing.
        if (allChests && i + 1 < order.size()) {
            r.bus.Write8(0x7E0000u | Ram::Level_Player_XPosLo, kChestX[order[i + 1]]);
            const size_t before = r.checks.size();
            r.Tap(Input::kY, 4, 2);
            v.refusedWhileOut = v.refusedWhileOut && r.checks.size() == before;
        }
        // The item's wait: the house either lets go or closes the box.
        const int levelFrames = r.smb3LevelFrames;
        bool done = false;
        const uint16_t wantColor =
            ApIconClassColor(TestItemClass(Randomizer::Smb3ChestLocation(0x040C, static_cast<uint8_t>(order[i]))));
        v.iconFrames.push_back(0);
        v.wrongColorFrames.push_back(0);
        for (int f = 0; f < 900 && !done; ++f) {
            r.Frame(0);
            v.boxEverOpened = v.boxEverOpened || w8(Ram::Global_OpenReserveBoxFlag) != 0 || w8(Ram::Global_ReserveBoxState) != 0;
            const auto tags = r.ppu.ObjGuestTags();
            if (std::all_of(tags.begin(), tags.begin() + 9, [](uint8_t t) { return t == 63; })) {
                const uint8_t* colors = r.ppu.DebugGuestBankObjColors(63);
                const uint16_t color = colors ? static_cast<uint16_t>(colors[(7 * 16 + 1) * 2] | (colors[(7 * 16 + 1) * 2 + 1] << 8)) : 0;
                (color == wantColor && r.ppu.DebugGuestPixelsDiffer(0) > 0 ? v.iconFrames.back() : v.wrongColorFrames.back())++;
                if (v.iconFrames.back() == 40) r.Shot(shot + "_icon" + std::to_string(i));
            }
            v.exited = w8(0x0014) != 0 || w8(Ram::Global_TilesetFromHeader) != 0x07;
            done = v.exited || (!itemOut() && w8(Ram::Global_ReserveBoxState) == 0 && w8(Ram::Global_OpenReserveBoxFlag) == 0);
        }
        if (!v.exited) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            v.boxClosed = v.boxClosed && w8(Ram::Global_ReserveBoxState) == 0 && w8(Ram::Global_OpenReserveBoxFlag) == 0;
            v.stayedBetween = v.stayedBetween && r.smb3LevelFrames > levelFrames + 100 && w8(0x0014) == 0;
            if (i == 0) r.Shot(shot);
            // The chest just opened, again: nothing.
            r.bus.Write8(0x7E0000u | Ram::Level_Player_XPosLo, kChestX[order[i]]);
            for (int f = 0; f < 10; ++f) r.Frame(0);
            const size_t before = r.checks.size();
            r.Tap(Input::kY, 20, 2);
            v.refusedReopen = v.refusedReopen && !itemOut() && r.checks.size() == before;
        }
    }
    for (uint32_t s = 0; s < 27; ++s) v.items += w8(Games::SMB3::IndividualPlayerData::ReserveSlots(0) + s) != 0;
    v.checks = r.checks;
    std::error_code ec;
    fs::remove_all(dir, ec);
    return v;
}

// SMB3's Toad house text box once Toad has typed his message: five rows of
// 14 at VRAM $50E9 (+$20 a row), decoded from the text's own encoding.
std::string Smb3ToadHouseText(Rig& r) {
    std::string text;
    for (int row = 0; row < 5; ++row) {
        for (int col = 0; col < 14; ++col) {
            const uint8_t c = r.ppu.DebugVRAM()[(0x50E9 + row * 0x20 + col) * 2];
            text += c >= 0xA0 && c <= 0xB9   ? static_cast<char>('a' + (c - 0xA0))
                    : c >= 0xBA && c <= 0xD3 ? static_cast<char>('A' + (c - 0xBA))
                    : c == 0xD4              ? '!'
                    : c == 0xD7              ? '.'
                    : c == 0xFE              ? ' '
                                             : '?';
        }
        text += row < 4 ? "/" : "";
    }
    return text;
}

void CheckSmb3ToadHouseMessage() {
    std::printf("\n-- SMB3: Toad's message when every chest is a check --\n");
    for (int allChests = 0; allChests < 2; ++allChests) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_toad_message"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, allChests ? SaveMode::Archipelago : SaveMode::Normal);
        r.reportChecks = allChests != 0;
        r.toadHouseAllChests = allChests != 0;
        const bool in = EnterSmb3Panel(r, 0x4, 0x0C);
        for (int f = 0; f < 600 && in; ++f) r.Frame(0);
        const std::string text = Smb3ToadHouseText(r);
        const std::string want = allChests ? "Open all three/boxes! Their  /contents will /help you on   /your way.     "
                                           : "Pick a box.   /Its contents  /will help you /on your way.  /              ";
        r.Shot(allChests ? "toad_message_ap" : "toad_message_normal");
        Check(in && text == want, std::string(allChests ? "every chest a check" : "the cartridge's") + ": \"" + text + "\"");
    }
}

// --- Levels from other games (R4): the detour -------------------------------

// One frame's machine as a hash: WRAM, VRAM, CGRAM, OAM, and one frame of
// the sound engine's audio (rendered here, as the app renders each frame's).
// `parts` gets each part's own hash (WRAM, VRAM, CGRAM, OAM, audio), to
// name the one that differs. `withAudio` false leaves the engine alone.
uint64_t MachineHash(Rig& r, std::array<uint64_t, 5>* parts = nullptr, bool withAudio = true) {
    uint64_t h = 1469598103934665603ull;
    int part = 0;
    auto mix = [&](const uint8_t* p, size_t n) {
        uint64_t ph = 1469598103934665603ull;
        for (size_t i = 0; i < n; ++i) ph = (ph ^ p[i]) * 1099511628211ull;
        if (parts) (*parts)[static_cast<size_t>(part)] = ph;
        ++part;
        h = (h ^ ph) * 1099511628211ull;
    };
    std::vector<uint8_t> wram(0x20000);
    for (uint32_t a = 0; a < 0x20000; ++a) wram[a] = r.bus.Read8(0x7E0000 + a);
    mix(wram.data(), wram.size());
    mix(r.ppu.DebugVRAM(), 0x10000);
    mix(r.ppu.DebugCGRAM(), 0x200);
    mix(r.ppu.DebugOAM(), 544);
    if (withAudio) {
        std::vector<int16_t> audio(532 * 2);
        r.apu.SongProvider().RenderAudio(audio.data(), 532, 32000);
        mix(reinterpret_cast<const uint8_t*>(audio.data()), audio.size() * 2);
    }
    return h;
}

// Two runs of a host level, one of which leaves for another game for 600
// frames partway: from the detour's end on, both must be the same machine on
// every frame -- WRAM, VRAM, CGRAM, OAM and the audio -- and the detour must
// really have run the guest in between. SMB3 hosting SMB1 (a fiber host), and
// SMB1 hosting SMB3 (a guest whose raster IRQ runs on a fiber).
void CheckDetourPair(bool smb3Host) {
    const char* who = smb3Host ? "SMB3 1-1 hosting SMB1" : "SMB1 1-1 hosting SMB3";
    auto script = [](int f) -> uint16_t {
        return static_cast<uint16_t>(Input::kRight | ((f % 50) < 14 ? Input::kB : 0) | ((f % 90) < 30 ? Input::kY : 0));
    };
    std::vector<uint64_t> control, detour;
    std::vector<std::array<uint64_t, 5>> controlParts, detourParts;
    bool guestPlayed = false, stateMoved = false;
    for (int run = 0; run < 2; ++run) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_detour"))) {
            Check(false, "boot");
            return;
        }
        if (smb3Host) {
            if (!EnterSmb3Panel(r, 0x2, 0x04)) {
                Check(false, "SMB3's 1-1 entered");
                return;
            }
        } else {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            WaitInLevel(r, 1200);
        }
        for (int f = 0; f < 60; ++f) r.Frame(0);
        if (run == 1) {
            const uint8_t guest = smb3Host ? 0x02 : 0x08;
            const uint64_t before = MachineHash(r, nullptr, false);
            r.cart->BeginDetour(guest, Games::ForeignStart{0, 0, 4, 0x0204});
            bool allGuest = true;
            // (SMB3's title curtain alone takes a thousand frames.)
            const int frames = smb3Host ? 600 : 2400;
            for (int f = 0; f < frames && !(guestPlayed && !smb3Host); ++f) {
                r.Frame(f < frames - 200 ? ((f % 40) < 3 ? Input::kStart : 0) : Input::kRight);
                allGuest = allGuest && r.cart->ActiveGameX2() == guest;
                if (smb3Host) {
                    guestPlayed = guestPlayed || (r.bus.Read8(0x7E0770) == 0x01 && r.bus.Read8(0x7E0772) == 0x03);
                } else {
                    guestPlayed = guestPlayed || r.smb3LevelFrames > 30;
                }
            }
            if (std::getenv("SOUP_DETOUR_DEBUG")) {
                std::printf("  [detour] gameX2 %u, SMB3 process %02X, $0103 %02X, fiber stubs %zu\n", r.cart->ActiveGameX2(),
                            r.bus.Read8(0x7E0000u | Games::SMB3::Ram::Overworld_CurrentProcess), r.bus.Read8(0x7E0103),
                            r.cart->Smb3().StubsHit().size());
                for (const auto& st : r.cart->Smb3().StubsHit()) std::printf("  [detour] stub %s\n", st.c_str());
                std::printf("  [detour] SMB3 nmi %d vblanks %llu frames %llu yields %llu\n", r.cart->Smb3().NmiEnabled() ? 1 : 0,
                            r.cart->Smb3().VBlankCount(), r.cart->Smb3().FrameCount(), r.cart->Smb3().FiberYields());
                r.Shot(smb3Host ? "detour_guest_smb1" : "detour_guest_smb3");
            }
            guestPlayed = guestPlayed && allGuest;
            stateMoved = MachineHash(r, nullptr, false) != before;
            r.cart->EndDetour();
        }
        std::vector<uint64_t>& hashes = run == 0 ? control : detour;
        for (int f = 0; f < 300; ++f) {
            r.Frame(script(f));
            std::array<uint64_t, 5> parts{};
            hashes.push_back(MachineHash(r, &parts));
            (run == 0 ? controlParts : detourParts).push_back(parts);
        }
    }
    int first = -1;
    for (size_t i = 0; i < control.size() && first < 0; ++i) {
        if (control[i] != detour[i]) first = static_cast<int>(i);
    }
    std::string which;
    if (first >= 0) {
        static const char* const kParts[5] = {"WRAM", "VRAM", "CGRAM", "OAM", "audio"};
        for (int k = 0; k < 5; ++k) {
            if (controlParts[static_cast<size_t>(first)][static_cast<size_t>(k)] !=
                detourParts[static_cast<size_t>(first)][static_cast<size_t>(k)]) {
                which += std::string(" ") + kParts[k];
            }
        }
    }
    Check(guestPlayed && stateMoved, std::string(who) + ": the detour ran the guest (" +
                                         (smb3Host ? "into an SMB1 level" : "into SMB3 1-1") + ")");
    Check(first < 0, first < 0 ? std::string(who) + ": after it, the host is the same machine as a run that never left, on all 300 frames"
                               : std::string(who) + ": after it, the host differs from a run that never left from frame " +
                                     std::to_string(first) + " (" + which + " )");
}

// R4 units 2-3, SMB1 as the guest: from SMB3 1-1 (the host), a detour into
// SMB1 1-1 must reach the level without the title ever showing, and each of
// SMB1's ways out -- staged by the RAM it reads -- must end the detour with
// its result and hand the machine back to SMB3.
struct Smb1GuestRun {
    bool entered = false, direct = true, host = false;
    int framesToLevel = -1;
    int size = -1, status = -1; // $0754 and $0756 as the level starts
    Games::ForeignResult result = Games::ForeignResult::None;
};

Smb1GuestRun RunSmb1Guest(uint8_t guestX2, const std::function<void(Rig&)>& stage, const std::function<uint16_t(int)>& pad) {
    Smb1GuestRun g;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb1_guest")) || !EnterSmb3Panel(r, 0x2, 0x04)) return g;
    for (int f = 0; f < 60; ++f) r.Frame(0);
    r.cart->BeginDetour(guestX2, Games::ForeignStart{0, 0, 4});
    for (int f = 0; f < 600 && g.framesToLevel < 0; ++f) {
        r.Frame(0);
        // The title's set-up and loader run (dark): they are what clears the
        // screen for the preview. Its menu never does, and it is never shown.
        const uint8_t inidisp = r.ppu.DebugLayerRegisters()[12];
        const bool lit = (inidisp & 0x80) == 0 && (inidisp & 0x0F) != 0;
        if (Wram(r, 0x0770) == 0x00 && (Wram(r, 0x0772) >= 0x03 || lit)) g.direct = false;
        if (Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03) g.framesToLevel = f + 1;
    }
    g.entered = g.framesToLevel > 0 && r.cart->InDetour();
    if (!g.entered) return g;
    g.size = Wram(r, 0x0754);
    g.status = Wram(r, 0x0756);
    for (int f = 0; f < 30; ++f) r.Frame(0);
    stage(r);
    for (int f = 0; f < 900 && r.cart->InDetour(); ++f) r.Frame(pad(f));
    g.result = r.cart->TakeDetourResult();
    g.host = !r.cart->InDetour() && r.cart->ActiveGameX2() == 0x08;
    if (g.host) {
        for (int f = 0; f < 30; ++f) r.Frame(Input::kRight);
    }
    return g;
}

void CheckSmbGuest(uint8_t guestX2) {
    const std::string who = guestX2 == 0x02 ? "SMB1" : "The Lost Levels";
    std::printf("\n-- R4: %s as a guest -- straight into its level, and each way out a result --\n", who.c_str());
    using Games::ForeignResult;
    auto none = [](int) -> uint16_t { return 0; };
    struct Case {
        const char* what;
        std::function<void(Rig&)> stage;
        std::function<uint16_t(int)> pad;
        ForeignResult want;
    };
    const Case cases[] = {
        {"a fall into a pit", [](Rig& r) { r.bus.Write8(0x7E00BB, 0x02); }, none, ForeignResult::Died},
        {"the flagpole walk's end", [](Rig& r) { r.bus.Write8(0x7E000F, 0x05); r.bus.Write8(0x7E0746, 0x05); }, none,
         ForeignResult::Cleared},
        {"a castle's bridge fallen", [](Rig& r) { r.bus.Write8(0x7E0770, 0x02); r.bus.Write8(0x7E0772, 0x01); }, none,
         ForeignResult::ClearedBoss},
        {"the X/Y quit", [](Rig& r) { r.bus.Write8(0x7E0ED6, 0x80); },
         [](int f) -> uint16_t { return (f % 20) < 2 ? Input::kY : 0; }, ForeignResult::Quit},
    };
    static const char* const kNames[] = {"none", "cleared", "cleared-boss", "died", "quit"};
    bool first = true;
    for (const Case& c : cases) {
        const Smb1GuestRun g = RunSmb1Guest(guestX2, c.stage, c.pad);
        if (first) {
            // (The level's own preview screen, "WORLD 1-1", is most of it.)
            Check(g.entered && g.direct && g.framesToLevel < 300,
                  "the guest reaches " + who + " 1-1 in " + std::to_string(g.framesToLevel) + " frames, through its preview, " +
                      (g.direct ? "the title never shown, its menu never running" : "BUT the title showed"));
            // A new game's player is small in both bytes: a big body with a
            // small status made every power-up flip the size the wrong way.
            Check(g.size == 1 && g.status == 0, who + " starts small: size $0754 = " + std::to_string(g.size) +
                                                    " (want 1), status $0756 = " + std::to_string(g.status) + " (want 0)");
            first = false;
        }
        Check(g.entered && g.result == c.want && g.host,
              who + ": " + c.what + " ends the detour as " + kNames[static_cast<int>(g.result)] + " (want " +
                  kNames[static_cast<int>(c.want)] + "), SMB3 running again: " + (g.host ? "yes" : "no"));
    }
}

// R4 units 2-3, SMB2U as the guest: from SMB3 1-1 a detour into an SMB2U
// level must reach it through its preview (no title, no character select),
// and each exit the level loop reads -- the exit action it acts on, staged
// -- must end the detour with its result and give SMB3 its machine back.
struct Smb2uGuestRun {
    bool entered = false, host = false;
    int framesToLevel = -1;
    int hostCells = -1; // VRAM words $0000-$1FFF still holding the host's marker
    int previewBrightness = -1; // $FE during the level preview's hold
    int previewBg2Cells = -1;   // BG2 map words that are not the blank $00BF then
    Games::ForeignResult result = Games::ForeignResult::None;
};


Smb2uGuestRun RunSmb2uGuest(uint8_t world, uint8_t level, uint8_t exitAction, const std::string& shot) {
    namespace Ram = Games::SMB2U::Ram;
    Smb2uGuestRun g;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb2u_guest")) || !EnterSmb3Panel(r, 0x2, 0x04)) return g;
    for (int f = 0; f < 60; ++f) r.Frame(0);
    // Mark the host's BG1/BG2 tilemap area (SMB2U's maps are at $0000 and
    // $1000), so a cell the guest's level never writes shows up.
    constexpr uint16_t kMarker = 0x1234;
    r.bus.Write8(0x2115, 0x80);
    r.bus.Write8(0x2116, 0x00);
    r.bus.Write8(0x2117, 0x00);
    for (int i = 0; i < 0x2000; ++i) {
        r.bus.Write8(0x2118, kMarker & 0xFF);
        r.bus.Write8(0x2119, kMarker >> 8);
    }
    const int before = r.smb2LevelFrames;
    r.cart->BeginDetour(0x06, Games::ForeignStart{world, level, 4});
    for (int f = 0; f < 1200 && g.framesToLevel < 0; ++f) {
        r.Frame(0);
        if (g.previewBrightness < 0 && r.bus.Read8(0x7E0000u | Ram::LevelPreview_WaitBeforeFadeOut) == 0x7C) {
            // Four frames into the preview's hold: what the player sees.
            g.previewBrightness = r.bus.Read8(0x7E0000u | Ram::Global_ScreenDisplayRegisteMirror);
            const uint8_t* vram = r.ppu.DebugVRAM();
            g.previewBg2Cells = 0;
            for (int i = 0x2000; i < 0x4000; i += 2) {
                if ((vram[i] | (vram[i + 1] << 8)) != 0x00BF) ++g.previewBg2Cells;
            }
            if (!shot.empty()) r.Shot(shot + "_preview");
        }
        if (r.smb2LevelFrames >= before + 30) g.framesToLevel = f + 1;
    }
    g.entered = g.framesToLevel > 0 && r.cart->InDetour() &&
                r.bus.Read8(0x7E0000u | Ram::Level_CurrentLevel) == static_cast<uint8_t>(world * 3 + level);
    {
        const uint8_t* vram = r.ppu.DebugVRAM();
        g.hostCells = 0;
        for (int i = 0; i < 0x4000; i += 2) {
            if ((vram[i] | (vram[i + 1] << 8)) == kMarker) ++g.hostCells;
        }
    }
    if (!shot.empty()) r.Shot(shot);
    if (!g.entered) return g;
    r.bus.Write8(0x7E0000u | Ram::Level_ExitLevelAction, exitAction);
    for (int f = 0; f < 300 && r.cart->InDetour(); ++f) r.Frame(0);
    g.result = r.cart->TakeDetourResult();
    g.host = !r.cart->InDetour() && r.cart->ActiveGameX2() == 0x08;
    return g;
}

void CheckSmb2uGuest() {
    std::printf("\n-- R4: SMB2U as a guest -- straight into its level, and each way out a result --\n");
    using Games::ForeignResult;
    static const char* const kNames[] = {"none", "cleared", "cleared-boss", "died", "quit"};
    struct Case {
        const char* what;
        uint8_t world, level, action;
        ForeignResult want;
    };
    const Case cases[] = {
        {"1-1, a death (exit action 1)", 0, 0, 0x01, ForeignResult::Died},
        {"1-1, cleared (exit action 3)", 0, 0, 0x03, ForeignResult::Cleared},
        {"1-1, a warp jar (exit action 4)", 0, 0, 0x04, ForeignResult::Cleared},
        {"1-3, cleared: the world's boss", 0, 2, 0x03, ForeignResult::ClearedBoss},
        {"7-2, cleared: Wart, before the ending", 6, 1, 0x03, ForeignResult::ClearedBoss},
    };
    bool first = true;
    for (const Case& c : cases) {
        const Smb2uGuestRun g = RunSmb2uGuest(c.world, c.level, c.action, first ? "smb2u_guest_level" : "");
        if (first) {
            Check(g.entered && g.framesToLevel < 900, "the guest reaches SMB2U 1-1 in " + std::to_string(g.framesToLevel) +
                                                          " frames, through its preview, with no title or character select");
            Check(g.hostCells == 0, "no tilemap word of the host's is left in VRAM $0000-$1FFF (" +
                                        std::to_string(g.hostCells) + " left)");
            // SMB2U's own preview: lit, and nothing on BG2 (its map all $00BF).
            // The select screen's stripe templates were once missing, and the
            // progress squares' stripe wrote a seam down BG2.
            Check(g.previewBrightness == 0x0F && g.previewBg2Cells == 0,
                  "the level preview shows, lit ($FE = " + std::to_string(g.previewBrightness) +
                      ", want 15), with BG2 blank as SMB2U's own (" + std::to_string(g.previewBg2Cells) + " cells not)");
            first = false;
        }
        Check(g.entered && g.result == c.want && g.host,
              std::string("SMB2U: ") + c.what + " ends the detour as " + kNames[static_cast<int>(g.result)] + " (want " +
                  kNames[static_cast<int>(c.want)] + "), SMB3 running again: " + (g.host ? "yes" : "no"));
    }
}

// R4 units 2-3, SMB3 as the guest: from SMB1 1-1 (the host) a detour into an
// SMB3 panel's level must reach that level -- its level data -- with no title
// and the map never shown, and the level's end ($14 set, $0713 the death
// flag), staged, must end the detour with its result and give SMB1 back.
struct Smb3GuestRun {
    bool entered = false, host = false, mapShown = false;
    int framesToLevel = -1;
    uint32_t levelData = 0;
    int lives = -1;
    Games::ForeignResult result = Games::ForeignResult::None;
};

Smb3GuestRun RunSmb3Guest(uint16_t panel, uint8_t died, const std::string& shot) {
    namespace Ram = Games::SMB3::Ram;
    Smb3GuestRun g;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb3_guest"))) return g;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    WaitInLevel(r, 1200);
    for (int f = 0; f < 60; ++f) r.Frame(0);
    const int before = r.smb3LevelFrames;
    r.cart->BeginDetour(0x08, Games::ForeignStart{static_cast<uint8_t>(panel >> 12), 0, 4, panel});
    for (int f = 0; f < 1200 && g.framesToLevel < 0; ++f) {
        r.Frame(0);
        // The map played: its engine's process leaves 0 once it runs. (SMB3's
        // own "MARIO START!" card may show while its music uploads.)
        g.mapShown = g.mapShown || r.bus.Read8(0x7E0000u | Ram::Overworld_CurrentProcess) != 0x00;
        if (r.smb3LevelFrames >= before + 30) g.framesToLevel = f + 1;
    }
    g.levelData = r.cart->Smb3().DebugAreaData(); // the level data the loader started from
    g.lives = r.bus.Read8(0x7E0000u | Ram::Level_Player_MariosLives);
    g.entered = g.framesToLevel > 0 && r.cart->InDetour();
    if (!shot.empty()) r.Shot(shot);
    if (!g.entered) return g;
    r.bus.Write8(0x7E0713, died);
    r.bus.Write8(0x7E0014, 0x01);
    for (int f = 0; f < 300 && r.cart->InDetour(); ++f) r.Frame(0);
    g.result = r.cart->TakeDetourResult();
    g.host = !r.cart->InDetour() && r.cart->ActiveGameX2() == 0x02;
    return g;
}

void CheckSmb3Guest() {
    std::printf("\n-- R4: SMB3 as a guest -- straight into a panel's level, and each way out a result --\n");
    using Games::ForeignResult;
    static const char* const kNames[] = {"none", "cleared", "cleared-boss", "died", "quit"};
    struct Case {
        const char* what;
        uint16_t panel;
        uint8_t died;
        ForeignResult want;
    };
    const Case cases[] = {
        {"1-1, cleared", 0x0204, 0x00, ForeignResult::Cleared},
        {"1-1, a death", 0x0204, 0x01, ForeignResult::Died},
        {"World 1's airship, cleared: the world's boss", 0x080C, 0x00, ForeignResult::ClearedBoss},
    };
    bool first = true;
    for (const Case& c : cases) {
        const Smb3GuestRun g = RunSmb3Guest(c.panel, c.died, first ? "smb3_guest_level" : "");
        if (first) {
            char data[16];
            std::snprintf(data, sizeof data, "$%06X", g.levelData);
            Check(g.entered && !g.mapShown && g.levelData == 0x249F2E && g.lives == 4,
                  "the guest reaches SMB3 1-1 (level data " + std::string(data) + ") in " + std::to_string(g.framesToLevel) +
                      " frames, " + (g.mapShown ? "BUT the map engine ran" : "the map engine never running") +
                      ", with its lives: " + std::to_string(g.lives));
            first = false;
        }
        Check(g.entered && g.result == c.want && g.host,
              std::string("SMB3: ") + c.what + " ends the detour as " + kNames[static_cast<int>(g.result)] + " (want " +
                  kNames[static_cast<int>(c.want)] + "), SMB1 running again: " + (g.host ? "yes" : "no"));
    }
}

// AP1.2b: SMB3's 1-4 played as a guest from SMB1 (a detour: levels from other
// games) and cleared with its 44 coins earns its white house there -- the
// check comes back with the level's clear, through Cartridge::TakeChecks,
// although the guest's module is dropped on the frame the level ends.
void CheckSmb3WhiteHouseInDetour() {
    std::printf("\n-- AP1.2b: a white house earned in a detour --\n");
    namespace Ram = Games::SMB3::Ram;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb3_white_detour"))) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.reportChecks = true;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    WaitInLevel(r, 1200);
    for (int f = 0; f < 60; ++f) r.Frame(0);
    constexpr uint16_t kPanel = 0x040A; // 1-4
    const int before = r.smb3LevelFrames;
    r.cart->BeginDetour(0x08, Games::ForeignStart{static_cast<uint8_t>(kPanel >> 12), 0, 4, kPanel});
    for (int f = 0; f < 1200 && r.smb3LevelFrames < before + 30; ++f) r.Frame(0);
    const bool entered = r.smb3LevelFrames >= before + 30 && r.cart->InDetour();
    const bool armed = r.bus.Read8(0x7E3964) == 0x01 && r.bus.Read8(0x7E3965) == 0x2C;
    r.checks.clear();
    r.bus.Write8(0x7E3966, 0x2C);
    r.bus.Write8(0x7E0713, 0x00);
    r.bus.Write8(0x7E0014, 0x01);
    for (int f = 0; f < 300 && r.cart->InDetour(); ++f) r.Frame(0);
    const bool back = !r.cart->InDetour() && r.cart->ActiveGameX2() == 0x02;
    const bool clear = std::find(r.checks.begin(), r.checks.end(), Randomizer::Smb3LevelClearLocation(kPanel)) != r.checks.end();
    const bool house = std::find(r.checks.begin(), r.checks.end(), Randomizer::Smb3WhiteHouseLocation(kPanel)) != r.checks.end();
    std::string got;
    for (uint32_t id : r.checks) got += " [" + Randomizer::LocationName(id) + "]";
    Check(entered && armed && back && clear && house,
          std::string("SMB3 1-4 as SMB1's guest") + (armed ? "" : " (its controller NOT armed)") +
              ", cleared with 44 coins: its clear and its white house come back to the file" +
              (back ? "" : " (SMB1 NOT running again)") + ":" + got);
}

// The counted item box (docs/ITEM_BOX_PLAN.md), SMB3's view of the file's
// inventory, in Normal mode with the toggle: the cartridge's own box counted
// when it turns on, an item a chest puts in counted, items from elsewhere
// shown, and a use -- the box opened with X on the map, the cursor moved, A
// -- taking one away while the slot stays; the inventory into the file's
// chunk and back.
void CheckCountedBox() {
    std::printf("\n-- The counted item box --\n");
    namespace Ram = Games::SMB3::Ram;
    auto heap = std::make_unique<Rig>();
    Rig& r = *heap;
    if (!r.Boot(FreshDir("smas_randomizer_check_counted_box")) || !Smb3ToMap(r, 0)) {
        Check(false, "SMB3's map");
        return;
    }
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    const uint32_t box = Games::SMB3::IndividualPlayerData::ReserveSlots(0);
    auto slots = [&](uint32_t player) {
        std::string s;
        for (uint32_t i = 0; i < 0x1C; ++i) {
            const uint8_t v = w8(box + player * 0x23 + i);
            if (v == 0) break;
            s += (s.empty() ? "" : " ") + std::to_string(v);
        }
        return s;
    };
    Randomizer::Store& store = r.save->Records();
    const int file = r.bus.Read8(0x70000E) & 3;
    auto count = [&](uint8_t item) { return store.InventoryCount(file, Randomizer::InventoryKind(3, item)); };
    // The cartridge's own box: two Mushrooms and a Leaf. Then the toggle.
    for (uint32_t p = 0; p < 2; ++p) {
        const uint8_t old[] = {0x01, 0x01, 0x03};
        for (uint32_t i = 0; i < 3; ++i) r.bus.Write8(0x7E0000u | (box + p * 0x23 + i), old[i]);
    }
    for (int f = 0; f < 5; ++f) r.Frame(0);
    r.countedBox = true;
    for (int f = 0; f < 5; ++f) r.Frame(0);
    Check(count(0x01) == 2 && count(0x03) == 1 && slots(0) == "1 3" && slots(1) == "1 3",
          "turned on: the box's two Mushrooms and a Leaf counted (" + std::to_string(count(0x01)) + ", " +
              std::to_string(count(0x03)) + "), one slot each in both boxes (" + slots(0) + " / " + slots(1) + ")");
    // A chest's Fire Flower (into the first free slot, as CODE_27A8D9 does),
    // and three more from elsewhere (the file's inventory).
    r.bus.Write8(0x7E0000u | (box + 2), 0x02);
    for (int f = 0; f < 5; ++f) r.Frame(0);
    store.AddInventory(file, Randomizer::InventoryKind(3, 0x02), 3);
    for (int f = 0; f < 5; ++f) r.Frame(0);
    Check(count(0x02) == 4 && slots(0) == "1 2 3" && slots(1) == "1 2 3",
          "a chest's Fire Flower counted, three more from the file: 4 (" + std::to_string(count(0x02)) +
              "), one slot (" + slots(0) + ")");
    // Use it: X opens the box, Right to the Flower, A.
    const uint8_t before = w8(0x0747);
    r.Tap(Input::kX, 4, 2);
    for (int f = 0; f < 120 && !(w8(Ram::Global_OpenReserveBoxFlag) != 0 && w8(Ram::Global_ReserveBoxState) == 0x04); ++f) r.Frame(0);
    const bool opened = w8(Ram::Global_OpenReserveBoxFlag) != 0 && w8(Ram::Global_ReserveBoxState) == 0x04;
    for (int f = 0; f < 3; ++f) r.Frame(0);
    std::string numbers;
    for (const auto& o : r.ppu.OverlayObjs()) numbers += std::to_string(o.tile) + "@" + std::to_string(o.x) + " ";
    Check(numbers == "2@76 4@100 1@124 ",
          "open: the counts under the icons, in the status bar's digits (" + numbers + ")");
    r.Shot("counted_box_open");
    r.Tap(Input::kRight, 2, 4);
    const uint8_t cursor = w8(Ram::Overworld_ReserveBoxSlotIndex);
    r.Tap(Input::kA, 2, 2);
    for (int f = 0; f < 240 && !(w8(Ram::Global_OpenReserveBoxFlag) == 0 && w8(Ram::Global_ReserveBoxState) == 0x00 && w8(0x0423) == 0); ++f) {
        r.Frame(0);
    }
    for (int f = 0; f < 10; ++f) r.Frame(0);
    Check(r.ppu.OverlayObjs().empty(), "closed: no counts shown");
    Check(opened && cursor == 1 && count(0x02) == 3 && slots(0) == "1 2 3" && w8(0x0747) == 0x02,
          std::string("used from the box (") + (opened ? "opened" : "NOT opened") + ", cursor on slot " +
              std::to_string(cursor) + "): Fire Mario ($0747 " + std::to_string(before) + " -> " +
              std::to_string(w8(0x0747)) + "), 3 left (" + std::to_string(count(0x02)) + ") and the slot stays (" +
              slots(0) + ")");
    // The inventory into the file's chunk and back.
    const std::vector<uint8_t> tail = store.SaveFileTail(file);
    Randomizer::Store back;
    back.LoadFileTail(file, tail);
    Check(back.Inventory(file) == store.Inventory(file) && back.InventoryCount(file, Randomizer::InventoryKind(3, 0x02)) == 3,
          "the inventory saved and read back ('INVT', " + std::to_string(tail.size()) + " bytes of tail)");
    // Off again: the counts go back as single items in the order
    // (CheckCountedBoxOff), and the box is the cartridge's -- nothing counts.
    r.countedBox = false;
    for (int f = 0; f < 5; ++f) r.Frame(0);
    const std::string unpacked = slots(0);
    r.bus.Write8(0x7E0000u | (box + 6), 0x09);
    for (int f = 0; f < 5; ++f) r.Frame(0);
    Check(unpacked == "3 2 2 2 1 1" && count(0x01) + count(0x02) + count(0x03) == 0 && count(0x09) == 0 &&
              slots(0) == "3 2 2 2 1 1 9",
          "turned off: the counts back as single items (" + unpacked + "), the box the cartridge's again (" + slots(0) +
              "), and a Star put in is not counted");
}

// The counted item box's other games' slots (docs/ITEM_BOX_PLAN.md, unit 4):
// in a Randomizer-mode file with SMB1's and SMB3's records, SMB1 Fire Flowers
// and an SMB2 Starman shown in SMB3's box as placeholder ids, drawn in their
// own games' sprites (the cursor's own copy hidden over them) with their
// counts, and used: the Flower makes both of SMB1's characters fiery in the
// file's profiles, the Starman waits for SMB2's next level.
void CheckCountedBoxGuests() {
    std::printf("\n-- The counted item box: other games' slots --\n");
    namespace Ram = Games::SMB3::Ram;
    using Randomizer::InventoryKind;
    auto heap = std::make_unique<Rig>();
    Rig& r = *heap;
    if (!r.Boot(FreshDir("smas_randomizer_check_counted_guests"))) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    Randomizer::Store& store = r.save->Records();
    store.Put(0, Randomizer::Generate(0, 1, {0, 0}, 5));
    store.Put(0, Randomizer::Generate(3, 1, {0, Randomizer::kCountedBoxBit}, 6)); // made with the box on
    if (!Smb3ToMap(r, 0)) {
        Check(false, "SMB3's map");
        return;
    }
    const int file = r.bus.Read8(0x70000E) & 3;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    const uint32_t box = Games::SMB3::IndividualPlayerData::ReserveSlots(0);
    auto slots = [&]() {
        std::string s;
        for (uint32_t i = 0; i < 0x1C && w8(box + i) != 0; ++i) s += (s.empty() ? "" : " ") + std::to_string(w8(box + i));
        return s;
    };
    const uint16_t flower = InventoryKind(0, Randomizer::kInventoryFireFlower);
    const uint16_t star2 = InventoryKind(2, Randomizer::kInventoryStarman);
    store.AddInventory(file, flower, 2);
    store.AddInventory(file, star2, 1);
    for (int f = 0; f < 5; ++f) r.Frame(0);
    Check(slots() == "15 21", "SMB1's Fire Flower and SMB2's Starman in the box as placeholders $0F and $15 (" + slots() + ")");
    r.Tap(Input::kX, 4, 2);
    for (int f = 0; f < 120 && !(w8(Ram::Global_OpenReserveBoxFlag) != 0 && w8(Ram::Global_ReserveBoxState) == 0x04); ++f) r.Frame(0);
    for (int f = 0; f < 3; ++f) r.Frame(0);
    std::string drawn;
    for (const auto& o : r.ppu.OverlayObjs()) {
        drawn += (o.large ? "icon" : "digit") + std::to_string(o.tile) + "@" + std::to_string(o.x) + " ";
    }
    // Each with its game's badge (tile $40 + game: SMB1 "1", SMB2 "2"); the
    // cursor's item (the Flower) in its colours, the Star outlined (bank 60's
    // $20 + 2 * 7), as SMB3 draws its own.
    Check(drawn == "digit64@81 icon2@72 digit2@76 digit66@105 icon46@96 digit1@100 " &&
              r.ppu.DebugGuestBankVram(61) != nullptr && r.ppu.DebugGuestBankVram(60) != nullptr,
          "open: their own games' sprites in their slots, with their games' badges and counts, only the cursor's in "
          "colour (" + drawn + ")");
    {
        r.Tap(Input::kRight, 2, 4);
        std::string moved;
        for (const auto& o : r.ppu.OverlayObjs()) {
            if (o.large) moved += std::to_string(o.tile) + "/" + std::to_string(o.bank) + " ";
        }
        r.Tap(Input::kLeft, 2, 4);
        Check(moved == "34/60 14/61 " && w8(Ram::Overworld_ReserveBoxSlotIndex) == 0,
              "the cursor on the Star: the Star in colour, the Flower outlined (" + moved + "), and back");
    }
    Check(w8(Games::SMB3::OAMBuffer::YDisp(0)) == 0xF0, "the cursor's own copy hidden over another game's item");
    {
        // The icons' bank holds their tiles and colours (guest id 1: SMB1's Flower, tile 2, palette 1).
        const uint8_t* v = r.ppu.DebugGuestBankVram(61);
        const uint8_t* c = r.ppu.DebugGuestBankObjColors(61);
        int tilesSet = 0, colorsSet = 0;
        for (int b = 0; v && b < 32 * 4; ++b) tilesSet += v[2 * 32 + b] != 0;
        for (int b = 2; c && b < 32; ++b) colorsSet += c[1 * 32 + b] != 0;
        Check(tilesSet > 0 && colorsSet > 0, "the icons' bank holds SMB1's Flower (" + std::to_string(tilesSet) +
                                                 " tile bytes, " + std::to_string(colorsSet) + " colour bytes)");
    }
    r.Shot("counted_box_guests");
    const uint8_t before = store.PowerUp(file, Randomizer::Character::Smb1Mario);
    r.Tap(Input::kA, 2, 2);
    for (int f = 0; f < 240 && !(w8(Ram::Global_OpenReserveBoxFlag) == 0 && w8(Ram::Global_ReserveBoxState) == 0x00); ++f) r.Frame(0);
    for (int f = 0; f < 10; ++f) r.Frame(0);
    Check(store.PowerUp(file, Randomizer::Character::Smb1Mario) == 2 && store.PowerUp(file, Randomizer::Character::Smb1Luigi) == 2 &&
              store.InventoryCount(file, flower) == 1 && slots() == "15 21",
          "the Flower used: SMB1 Mario and Luigi fiery in the file (" + std::to_string(before) + " -> " +
              std::to_string(store.PowerUp(file, Randomizer::Character::Smb1Mario)) + "), 1 left, the slot kept (" + slots() + ")");
    // The Starman: right to it, A.
    r.Tap(Input::kX, 4, 2);
    for (int f = 0; f < 120 && !(w8(Ram::Global_OpenReserveBoxFlag) != 0 && w8(Ram::Global_ReserveBoxState) == 0x04); ++f) r.Frame(0);
    r.Tap(Input::kRight, 2, 4);
    r.Tap(Input::kA, 2, 2);
    for (int f = 0; f < 240 && !(w8(Ram::Global_OpenReserveBoxFlag) == 0 && w8(Ram::Global_ReserveBoxState) == 0x00); ++f) r.Frame(0);
    for (int f = 0; f < 10; ++f) r.Frame(0);
    Check(store.InventoryCount(file, star2) == 0 && store.InventoryCount(file, Randomizer::InventoryPendingKind(2, 0x09)) == 1 &&
              slots() == "15",
          "SMB2's Starman used: none left, waiting for SMB2's next level, its slot gone (" + slots() + ")");
}

// The counted item box's start effects (docs/ITEM_BOX_PLAN.md, unit 4): a
// Starman used from SMB1's or SMB2's slot waits in the file
// (Randomizer::InventoryPendingKind) and that game's next level starts with
// star power, using it up; with none waiting, no star.
void CheckPendingStars() {
    std::printf("\n-- The counted item box: a Starman waiting for a game's next level --\n");
    for (const bool pending : {true, false}) {
        {
            Rig r;
            if (!r.Boot(FreshDir("smas_randomizer_check_pending_star1"))) return;
            const int file = r.bus.Read8(0x70000E) & 3;
            const uint16_t kind = Randomizer::InventoryPendingKind(0, Randomizer::kInventoryStarman);
            if (pending) r.save->Records().AddInventory(file, kind, 1);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            WaitInLevel(r, 1500);
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const uint8_t star = Wram(r, 0x07AF);
            const uint16_t left = r.save->Records().InventoryCount(file, kind);
            Check(pending ? star != 0 && left == 0 : star == 0,
                  std::string(pending ? "SMB1 with a Starman waiting: 1-1 starts with star power ($07AF "
                                      : "SMB1 with none waiting: no star ($07AF ") +
                      std::to_string(star) + "), " + std::to_string(left) + " left");
        }
        {
            namespace Ram = Games::SMB2U::Ram;
            Rig r;
            if (!r.Boot(FreshDir("smas_randomizer_check_pending_star2"))) return;
            const int file = r.bus.Read8(0x70000E) & 3;
            const uint16_t kind = Randomizer::InventoryPendingKind(2, Randomizer::kInventoryStarman);
            if (pending) r.save->Records().AddInventory(file, kind, 1);
            r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
            for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
            const uint8_t star = r.bus.Read8(0x7E0000u | Ram::Player_StarPowerTimer);
            const uint16_t left = r.save->Records().InventoryCount(file, kind);
            Check(pending ? star != 0 && left == 0 : star == 0,
                  std::string(pending ? "SMB2 with a Starman waiting: 1-1 starts with star power ("
                                      : "SMB2 with none waiting: no star (") +
                      std::to_string(star) + "), " + std::to_string(left) + " left");
        }
    }
    {
        // SMB2's Mushrooms: three waiting, 1-1 starts with SMB2's two extra
        // containers, all filled, and the third waits for the next level.
        namespace Ram = Games::SMB2U::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_pending_mushroom"))) return;
        const int file = r.bus.Read8(0x70000E) & 3;
        const uint16_t kind = Randomizer::InventoryPendingKind(2, Randomizer::kInventoryMushroom);
        r.save->Records().AddInventory(file, kind, 3);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        const uint8_t upgrades = r.bus.Read8(0x7E0000u | Ram::Player_NumberOfHealthUpgrades);
        const uint8_t hp = r.bus.Read8(0x7E0000u | Ram::Player_CurrentHP);
        const uint16_t left = r.save->Records().InventoryCount(file, kind);
        Check(upgrades == 2 && hp == 0x3F && left == 1,
              "SMB2 with three Mushrooms waiting: 1-1 starts with two extra hearts, filled (upgrades " +
                  std::to_string(upgrades) + ", HP $" + std::to_string(hp) + "), one left for the next level (" +
                  std::to_string(left) + ")");
    }
}

// The counted box is fixed by the seed (the user, 2026-10-01: switching it
// mid-run makes too many problems): the toggle as it stood goes into the
// seed (Randomizer::kCountedBoxBit, shown in its description and carried by
// its seed code), and a seeded Randomizer file's SMB3 keeps it whichever way
// the toggle is turned later. A multi-game seed with SMB3 always has it,
// without the bit (its deal is unchanged).
void CheckSeedFixesCountedBox() {
    std::printf("\n-- The counted item box: fixed by the seed --\n");
    using namespace Randomizer;
    GameSettings opts;
    auto smb3Box = [](const std::vector<uint8_t>& blob) {
        GameSettings s;
        return DecodeSettingsForGame(kRunSettingsVersion, blob, 3, s) && CountedBox(s);
    };
    const std::vector<uint8_t> on = SeedSettings(0x08, false, opts, 0, 0, true);
    const std::vector<uint8_t> off = SeedSettings(0x08, false, opts, 0, 0, false);
    const std::vector<uint8_t> multi = SeedSettings(0x09, true, opts, 0, 3, true);
    GameSettings described;
    DecodeSettingsForGame(kRunSettingsVersion, on, 3, described);
    Check(smb3Box(on) && !smb3Box(off) && !smb3Box(multi) && multi == SeedSettings(0x09, true, opts, 0, 3, false) &&
              DescribeSettings(described, 3).find("Counted item box") != std::string::npos &&
              !smb3Box(SeedSettings(0x01, false, opts, 0, 0, true)),
          "the toggle goes into an SMB3 seed (and its description), not into a multi-game seed's, nor another game's");
    // In play: the toggle's rig field stands for the CVar.
    namespace Ram = Games::SMB3::Ram;
    auto boxOn = [&](bool seededOn, bool toggle) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_seed_box"))) return -1;
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        for (const Record& rec : GenerateRun(SeedSettings(0x08, false, opts, 0, 0, seededOn), 3)) r.save->Records().Put(0, rec);
        r.countedBox = toggle;
        if (!Smb3ToMap(r, 0)) return -1;
        // Three Fire Flowers in the file's inventory: the counted box shows one
        // slot (with its count), the cartridge's box gets them as three items.
        const int file = r.bus.Read8(0x70000E) & 3;
        r.save->Records().AddInventory(file, InventoryKind(3, 0x02), 3);
        for (int f = 0; f < 5; ++f) r.Frame(0);
        const uint32_t box = Games::SMB3::IndividualPlayerData::ReserveSlots(0);
        auto slot = [&](uint32_t s) { return r.bus.Read8(0x7E0000u | ((box + s) & 0xFFFF)); };
        return slot(0) == 0x02 && slot(1) == 0x00 ? 1 : slot(0) == 0x02 && slot(1) == 0x02 && slot(2) == 0x02 ? 0 : -1;
    };
    const int a = boxOn(true, false), b = boxOn(false, true), c = boxOn(true, true), d = boxOn(false, false);
    Check(a == 1 && b == 0 && c == 1 && d == 0,
          "a seed made with the box keeps it with the toggle off (" + std::to_string(a) + "), one made without stays without "
          "it with the toggle on (" + std::to_string(b) + "); " + std::to_string(c) + "/" + std::to_string(d) + " as made");
}

// The counted box turned off (the user, 2026-10-01): the file's counts go
// back into the cartridge's 28 slots, in the user's order -- Whistle, Hammer,
// P-Wing, Anchor, Jugem's Cloud, (Music Box), the suits, Starman, Leaf, Fire
// Flower, Mushroom -- and what does not fit, and other games' items, are
// gone from the inventory; a waiting start stays.
void CheckCountedBoxOff() {
    std::printf("\n-- The counted item box: turned off --\n");
    using Randomizer::InventoryKind;
    auto heap = std::make_unique<Rig>();
    Rig& r = *heap;
    if (!r.Boot(FreshDir("smas_randomizer_check_box_off"))) {
        Check(false, "boot");
        return;
    }
    r.countedBox = true;
    if (!Smb3ToMap(r, 0)) {
        Check(false, "SMB3's map");
        return;
    }
    const int file = r.bus.Read8(0x70000E) & 3;
    Randomizer::Store& store = r.save->Records();
    const uint16_t pending = Randomizer::InventoryPendingKind(0, Randomizer::kInventoryStarman);
    store.AddInventory(file, InventoryKind(3, 0x01), 20); // Mushrooms: last, and culled past the 28th slot
    store.AddInventory(file, InventoryKind(3, 0x0C), 2);  // Warp Whistles: first
    store.AddInventory(file, InventoryKind(3, 0x09), 1);  // a Starman
    store.AddInventory(file, InventoryKind(3, 0x04), 1);  // a Frog Suit
    store.AddInventory(file, InventoryKind(3, 0x06), 1);  // a Hammer Suit: before the Frog
    store.AddInventory(file, InventoryKind(3, 0x02), 5);  // Fire Flowers
    store.AddInventory(file, InventoryKind(0, Randomizer::kInventoryFireFlower), 1); // another game's: culled
    store.AddInventory(file, pending, 1);
    for (int f = 0; f < 5; ++f) r.Frame(0);
    const uint32_t box = Games::SMB3::IndividualPlayerData::ReserveSlots(0);
    auto slots = [&](uint32_t player) {
        std::string s;
        for (uint32_t i = 0; i < 0x1C; ++i) s += (s.empty() ? "" : " ") + std::to_string(r.bus.Read8(0x7E0000u | ((box + player + i) & 0xFFFF)));
        return s;
    };
    const std::string counted = slots(0);
    r.countedBox = false; // the toggle, after the prompt's Yes
    for (int f = 0; f < 5; ++f) r.Frame(0);
    // 2 whistles, hammer suit, frog suit, star, 5 flowers = 10; 18 of the 20 mushrooms.
    std::string want = "12 12 6 4 9 2 2 2 2 2";
    for (int i = 0; i < 18; ++i) want += " 1";
    int left = 0;
    for (uint16_t kind : Randomizer::InventoryKinds()) left += store.InventoryCount(file, kind);
    Check(slots(0) == want && slots(0x23) == want && left == 0 && store.InventoryCount(file, pending) == 1,
          "off: the counts back as 28 single items in the order (" + slots(0) + "), both players', the rest culled ("
          + std::to_string(left) + " left), the waiting Starman kept (" + std::to_string(store.InventoryCount(file, pending)) +
          "); counted it was " + counted);
}

// Multi-game chests (docs/ITEM_BOX_PLAN.md, unit 5b): a multi-game
// Randomizer seed's "other games' items in Toad houses" share deals SMB3's
// chests the run's other games' box items (Record::chestMap, generator
// version 12), kept with the record and reproduced by its seed code; and in
// play, a chest that holds one gives it -- drawn rising out of the chest in
// its own game's sprite -- into SMB3's (counted) box and the file's inventory.
void CheckMultiGameChests() {
    std::printf("\n-- The counted item box: other games' items in SMB3's Toad house chests --\n");
    using namespace Randomizer;
    GameSettings opts;
    auto smb3Of = [](const std::vector<Record>& run) -> Record {
        for (const Record& r : run) {
            if (r.game == 3) return r;
        }
        return Record{};
    };
    int counts[4] = {};
    bool onlySmb1 = true;
    for (uint8_t share = 0; share < 4; ++share) {
        const Record smb3 = smb3Of(GenerateRun(SeedSettings(0x09, true, opts, 0, share), 42));
        for (uint16_t kind : smb3.chestMap) {
            counts[share] += kind != 0;
            onlySmb1 = onlySmb1 && (kind == 0 || InventoryKindGame(kind) == 0);
        }
        if (share == 3) Check(smb3.chestMap.size() == Smb3ToadHouses().size() * 3, "a chest each, three a house (" +
                                                                                    std::to_string(smb3.chestMap.size()) + ")");
    }
    Check(counts[0] == 0 && counts[1] > 5 && counts[1] < 30 && counts[2] > 20 && counts[2] < 46 && counts[3] == 66 && onlySmb1,
          "none, some, half and all: " + std::to_string(counts[0]) + ", " + std::to_string(counts[1]) + ", " +
              std::to_string(counts[2]) + " and " + std::to_string(counts[3]) + " of 66 chests, only SMB1's items in an SMB1+SMB3 run");
    const Record single = smb3Of(GenerateRun(SeedSettings(0x08, false, opts, 0, 3), 42));
    const Record withSmb2 = smb3Of(GenerateRun(SeedSettings(0x0C, true, opts, 0, 3), 42));
    bool smb2Only = !withSmb2.chestMap.empty();
    for (uint16_t kind : withSmb2.chestMap) smb2Only = smb2Only && InventoryKindGame(kind) == 2;
    Check(single.chestMap.empty() && smb2Only, "an SMB3-only seed has none; an SMB2+SMB3 run deals only SMB2's");
    // Kept with the record, and its seed code reproduces it.
    const Record dealt = smb3Of(GenerateRun(SeedSettings(0x09, true, opts, 0, 2), 7));
    Store store;
    store.Put(0, dealt);
    Store back;
    back.LoadFileTail(0, store.SaveFileTail(0));
    const Record again = smb3Of(GenerateRun(dealt.settings, dealt.seed));
    Check(back.Find(0, 3) && back.Find(0, 3)->chestMap == dealt.chestMap && again.chestMap == dealt.chestMap,
          "the chests are kept with the record (layout 2) and its seed code deals them again");

    // In play: every chest holding SMB1's items, world 1's first house, the middle chest.
    namespace Ram = Games::SMB3::Ram;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_multi_chests"))) return;
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    const std::vector<Record> run = GenerateRun(SeedSettings(0x09, true, opts, 0, 3), 11);
    for (const Record& rec : run) r.save->Records().Put(0, rec);
    const uint16_t kind = smb3Of(run).chestMap[1]; // 0x040C is the first house; chest 1, the middle
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    const bool entered = EnterSmb3Panel(r, 0x4, 0x0C) && w8(Ram::Global_TilesetFromHeader) == 0x07;
    for (int f = 0; f < 900 && w8(Ram::Level_Player_XPosLo) < 0x40; ++f) r.Frame(Input::kRight);
    for (int f = 0; f < 60; ++f) r.Frame(0);
    r.bus.Write8(0x7E0000u | Ram::Level_Player_XPosLo, 0x78);
    for (int f = 0; f < 10; ++f) r.Frame(0);
    r.Tap(Input::kY, 4, 2);
    const uint8_t given = w8(Ram::NorSpr035_ToadHouseChestItem_ItemToGive);
    int drawn = 0, hidden = 0;
    bool shot = false;
    for (int f = 0; f < 900 && w8(Ram::Global_TilesetFromHeader) == 0x07; ++f) {
        r.Frame(0);
        for (const auto& o : r.ppu.OverlayObjs()) drawn += o.large && o.bank == 61 && o.y < 0xC0 ? 1 : 0;
        hidden += w8(Games::SMB3::OAMBuffer::YDisp(0)) == 0xF0 ? 1 : 0;
        if (!shot && drawn == 10) {
            r.Shot("multi_chest_rising");
            shot = true;
        }
    }
    for (int f = 0; f < 120; ++f) r.Frame(0); // back on the map, the box read back
    const uint16_t count = r.save->Records().InventoryCount(0, kind);
    Check(entered && kind != 0 && given >= 0x0E && drawn > 10 && count == 1,
          std::string("the middle chest gives ") + InventoryKindName(kind) + " (placeholder " + std::to_string(given) +
              "), drawn rising in its own sprite (" + std::to_string(drawn) + " frames), and back on the map it is the "
              "file's (" + std::to_string(count) + ")");
}

// AP1.3 (docs/AP1_PLAN.md §10.7, §10.9-12): the power-up items are caps. In
// Archipelago mode each game gives from a power-up found in a level at most
// what the file's received items hold; the Starman nothing until its first
// tier, then half its time; SMB2's hearts are the items'. Normal mode's
// games stay the cartridge's.
template <typename GameT>
void CheckSmbPowerUpCaps(uint8_t gameIndex, uint8_t gameX2, GameT& (Games::SMAS::Cartridge::*module)()) {
    const char* who = gameIndex == 0 ? "SMB1" : "The Lost Levels";
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_caps_smb"))) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(gameX2, 0x00, 0x00);
    for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    WaitInLevel(r, 1500);
    GameT& game = ((*r.cart).*module)();
    auto collect = [&](uint8_t type) {
        game.DebugCollectPowerup(9, type);
        for (int f = 0; f < 90; ++f) r.Frame(0);
    };
    collect(0x00);
    const uint8_t none = Wram(r, 0x0756);
    r.save->Records().AddArchipelagoItem(0, Randomizer::MakeItem(gameIndex, Randomizer::ItemKind::ProgressivePowerUp));
    r.Frame(0);
    collect(0x00);
    const uint8_t one = Wram(r, 0x0756);
    collect(0x01);
    const uint8_t capped = Wram(r, 0x0756);
    Check(none == 0 && one == 1 && capped == 1,
          std::string(who) + ": no power-up item, a mushroom leaves him small (" + std::to_string(none) +
              "); one, it makes him big (" + std::to_string(one) + "); a flower then stays big (" +
              std::to_string(capped) + ")");
    game.DebugCollectPowerup(9, 0x02);
    const uint8_t noStar = Wram(r, 0x07AF);
    r.save->Records().AddArchipelagoItem(0, Randomizer::MakeItem(gameIndex, Randomizer::ItemKind::ProgressiveStarman));
    r.Frame(0);
    game.DebugCollectPowerup(9, 0x02);
    const uint8_t halfStar = Wram(r, 0x07AF);
    Check(noStar == 0 && halfStar == 0x11, std::string(who) + ": the Starman gives nothing before its item ($07AF " +
                                               std::to_string(noStar) + "), half its time ($11) after the first (" +
                                               std::to_string(halfStar) + ")");
}

void CheckArchipelagoCaps() {
    std::printf("\n-- AP1.3: the power-up items are caps --\n");
    CheckSmbPowerUpCaps(0, 0x02, &Games::SMAS::Cartridge::Smb1);
    CheckSmbPowerUpCaps(1, 0x04, &Games::SMAS::Cartridge::Smbll);
    {
        // Normal mode: SMB1's own rules (a mushroom grows him).
        Rig r;
        r.Boot(FreshDir("smas_randomizer_check_caps_normal"));
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
        for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        WaitInLevel(r, 1500);
        r.cart->Smb1().DebugCollectPowerup(9, 0x00);
        for (int f = 0; f < 90; ++f) r.Frame(0);
        Check(Wram(r, 0x0756) == 1, "Normal mode: SMB1's mushroom grows him, as on the cartridge");
    }

    // SMB2: the mushroom only refills the meter; the hearts are the items'.
    for (const uint8_t hearts : {uint8_t{0}, uint8_t{2}}) {
        namespace Ram = Games::SMB2U::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_caps_smb2"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        for (uint8_t h = 0; h < hearts; ++h) r.save->Records().AddArchipelagoItem(0, Randomizer::MakeItem(2, Randomizer::ItemKind::ExtraHeart));
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        auto put = [&](uint32_t a, uint8_t v) { r.bus.Write8(0x7E0000u | (a & 0xFFFF), v); };
        for (int f = 0; f < 300 && w8(Ram::Player_InAirFlag) != 0; ++f) r.Frame(0);
        put(Ram::NorSpr_SpriteID, 0x3F);
        put(Ram::NorSpr_CurrentStatus, 0x01);
        put(Ram::NorSpr_XPosLo, w8(Ram::Player_XPosLo));
        put(Ram::NorSpr_XPosHi, w8(Ram::Player_XPosHi));
        put(Ram::NorSpr_YPosLo, w8(Ram::Player_YPosLo));
        put(Ram::NorSpr_YPosHi, w8(Ram::Player_YPosHi));
        put(0x79, 0x00);
        put(Ram::NorSpr_IsBeingCarriedFlag, 0x01);
        put(Ram::Player_CarryingSomethingFlag, 0x01);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        const uint8_t upgrades = w8(Ram::Player_NumberOfHealthUpgrades);
        Check(w8(Ram::NorSpr3F_Mushroom_CollectedMushroom1) == 1 && upgrades == hearts &&
                  w8(Ram::Player_CurrentHP) == r.bus.Read8(0x11CBEE + hearts),
              "SMB2 with " + std::to_string(hearts) + " extra-heart items: a mushroom is collected and refills the meter, "
              "the hearts stay the items' (" + std::to_string(upgrades) + ")");
    }

    // SMB3: every in-level change passes CODE_23C261 ($0578 = the new
    // power-up + 1): above the cap, or a suit not held, it is kept out.
    {
        namespace Ram = Games::SMB3::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_caps_smb3"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        const bool in = EnterSmb3Panel(r, 0x2, 0x04); // 1-1
        for (int f = 0; f < 30; ++f) r.Frame(0);
        auto bb = [&]() { return r.bus.Read8(0x7E0000u | Ram::Level_Player_CurrentPowerUp); };
        auto change = [&](uint8_t power) {
            r.bus.Write8(0x7E0578, static_cast<uint8_t>(power + 1));
            for (int f = 0; f < 40; ++f) r.Frame(0);
            return bb();
        };
        const uint8_t small = change(1);
        r.save->Records().AddArchipelagoItem(0, Randomizer::MakeItem(3, Randomizer::ItemKind::ProgressivePowerUp));
        const uint8_t big = change(1);
        const uint8_t noFire = change(2);
        const uint8_t noFrog = change(4);
        r.save->Records().AddArchipelagoItem(0, Randomizer::MakeItem(3, Randomizer::ItemKind::Suit, 0));
        const uint8_t frog = change(4);
        Check(in && small == 0 && big == 1 && noFire == 1 && noFrog == 1 && frog == 4,
              "SMB3: no item, a mushroom's change is kept out (" + std::to_string(small) + "); one, big (" +
                  std::to_string(big) + "); fire past the cap kept out (" + std::to_string(noFire) +
                  "); the frog suit only once held (" + std::to_string(noFrog) + ", then " + std::to_string(frog) + ")");
        Games::SMB3::LevelEngine::PowerUpRules rules;
        rules.cap = 1;
        rules.suits = 0x00;
        Check(rules.Adjust(2, 1) == -1 && rules.Adjust(1, 3) == 1 && rules.Adjust(2, 3) == 1 && rules.Adjust(0, 2) == 0 &&
                  rules.Adjust(4, 1) == -1 && rules.Adjust(1, 0) == 1,
              "SMB3's rule: an upgrade past the cap is kept out, a hurt past it lands on it, small is always allowed");
    }
    const Randomizer::Unlocks three = Randomizer::UnlocksFrom(
        {Randomizer::MakeItem(3, Randomizer::ItemKind::ProgressiveStarman), Randomizer::MakeItem(3, Randomizer::ItemKind::ProgressiveStarman),
         Randomizer::MakeItem(3, Randomizer::ItemKind::ProgressiveStarman)});
    const Randomizer::GameItemOptions smb3 = Randomizer::ItemOptionsFor(three, 3);
    Check(smb3.starTime == 0xE0 && smb3.starSlow && Randomizer::ItemOptionsFor(Randomizer::Unlocks{}, 3).starTime == 0,
          "SMB3's 1.5x Starman is $E0 counted down two frames in three ($0553 is eight bits)");
}

// AP1.3 (docs/AP1_PLAN.md §6): the items that act once
// (Games::SMAS::ApplyArchipelagoItems) land in every game, running and not.
void CheckArchipelagoItemsLand() {
    std::printf("\n-- AP1.3: items that act once land, in the game running and not --\n");
    using Randomizer::ItemKind;
    using Randomizer::MakeItem;
    auto allApplied = [](Rig& r) {
        for (size_t i = 0; i < r.save->Records().ArchipelagoItems(0).size(); ++i) {
            if (!r.save->Records().ArchipelagoItemApplied(0, i)) return false;
        }
        return true;
    };
    {
        // SMB1 running: two power-up tiers are only unlocks -- he stays small
        // (the user, 2026-09-30: nothing grows mid-play) -- and a 1-up adds a
        // life at a clean point; SMB3's tier leaves its characters' profiles
        // as they were, while its P-wing waits for SMB3.
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_items_land"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.save->Records().Put(0, Randomizer::Generate(3, 1, {0, 0}, 1));
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
        for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        WaitInLevel(r, 1500);
        const uint8_t lives = Wram(r, 0x075A);
        const uint8_t coins = Wram(r, 0x075E);
        Randomizer::Store& store = r.save->Records();
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::InventoryItem, Randomizer::kSmb3InventoryPWing));
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::OneUp));
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(1, ItemKind::WorldUnlock, 3));
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::Coins, 1));
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::Coins, 10));
        for (int f = 0; f < 240; ++f) r.Frame(0);
        Check(Wram(r, 0x075E) == (coins + 11) % 100 && store.ArchipelagoItemApplied(0, 6) && store.ArchipelagoItemApplied(0, 7),
              "SMB1 running: a coin and ten coins counted as picked up ($075E " + std::to_string(coins) + " -> " +
                  std::to_string(Wram(r, 0x075E)) + ")");
        Check(Wram(r, 0x0756) == 0 && Wram(r, 0x075A) == lives + 1 && store.ArchipelagoItemApplied(0, 0) &&
                  store.ArchipelagoItemApplied(0, 2) && store.ArchipelagoItemApplied(0, 3) &&
                  Randomizer::ItemOptionsFor(Randomizer::UnlocksFrom(store.ArchipelagoItems(0)), 0).powerUpCap == 2,
              "SMB1 running: two power-up tiers raise the cap to fire but leave him small ($0756 " +
                  std::to_string(Wram(r, 0x0756)) + "), a 1-up adds a life (" + std::to_string(lives) + " -> " +
                  std::to_string(Wram(r, 0x075A)) + ")");
        Check(store.PowerUp(0, Randomizer::Character::Smb3Mario) == 0 && store.PowerUp(0, Randomizer::Character::Smb3Luigi) == 0 &&
                  store.ArchipelagoItemApplied(0, 4) && store.ArchipelagoItemApplied(0, 1) && store.ArchipelagoItemApplied(0, 5),
              "SMB3 not running: its tier is only counted (SMB3 Mario's and Luigi's profiles stay small); its P-wing "
              "is the file's at once (the counted box, always on in Archipelago mode); a world unlock is only counted");
    }
    {
        // SMB3's map: two tiers (only unlocks: both players stay small), a
        // P-wing and a suit into the box, a 1-up.
        namespace Ram = Games::SMB3::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_items_land_smb3"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        const bool map = Smb3ToMap(r, 0);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        const uint8_t lives = r.bus.Read8(0x7E0000u | Ram::Level_Player_MariosLives);
        Randomizer::Store& store = r.save->Records();
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::InventoryItem, Randomizer::kSmb3InventoryPWing));
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::Suit, static_cast<uint16_t>(Randomizer::Smb3Suit::Tanooki)));
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::OneUp));
        const uint8_t coins = r.bus.Read8(0x7E0000u | Games::SMB3::IndividualPlayerData::CoinCount(0));
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::Coins, 10));
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::InventoryItem, 0x02)); // filler: a Fire Flower
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::InventoryItem, 0x02)); // and SMB1's, for its slot in the box
        for (int f = 0; f < 30; ++f) r.Frame(0);
        {
            bool shown = false;
            for (uint32_t s2 = 0; s2 < 0x1C; ++s2) shown = shown || r.bus.Read8(0x7E0000u | (Games::SMB3::IndividualPlayerData::ReserveSlots(0) + s2)) == 0x0F;
            Check(store.InventoryCount(0, Randomizer::InventoryKind(0, 0x02)) == 1 && shown,
                  "SMB1's Fire Flower from Archipelago: in the file's inventory, its slot in SMB3's box ($0F)");
        }
        bool flower = true;
        for (uint8_t who = 0; who < 2; ++who) {
            const uint32_t box = Games::SMB3::IndividualPlayerData::ReserveSlots(who);
            int n = 0;
            for (uint32_t s2 = 0; s2 < 0x1C; ++s2) n += r.bus.Read8(0x7E0000u | (box + s2)) == 0x02 ? 1 : 0;
            flower = flower && n == 1;
        }
        const uint8_t coinsAfter = r.bus.Read8(0x7E0000u | Games::SMB3::IndividualPlayerData::CoinCount(0));
        Check(coinsAfter == coins + 10 && flower,
              "SMB3's map: ten coins paid into the count (" + std::to_string(coins) + " -> " + std::to_string(coinsAfter) +
                  "); a filler Fire Flower, with no tier for it, one in each box (" + (flower ? "yes" : "no") + ")");
        bool pWing = true, tanooki = true;
        for (uint8_t who = 0; who < 2; ++who) { // both players' boxes (§10.12)
            const uint32_t box = Games::SMB3::IndividualPlayerData::ReserveSlots(who);
            bool w = false, t = false;
            for (uint32_t s2 = 0; s2 < 0x1C; ++s2) {
                w = w || r.bus.Read8(0x7E0000u | (box + s2)) == 0x08;
                t = t || r.bus.Read8(0x7E0000u | (box + s2)) == 0x05;
            }
            pWing = pWing && w;
            tanooki = tanooki && t;
        }
        Check(map && r.bus.Read8(0x7E0747) == 0 && r.bus.Read8(0x7E0748) == 0 && pWing && tanooki &&
                  r.bus.Read8(0x7E0000u | Ram::Level_Player_MariosLives) == lives + 1 && allApplied(r),
              "SMB3's map: two tiers leave both players small ($0747 " + std::to_string(r.bus.Read8(0x7E0747)) + ", $0748 " +
                  std::to_string(r.bus.Read8(0x7E0748)) + "), the P-wing and the tanooki suit go in both boxes (" +
                  (pWing ? "yes" : "no") + ", " + (tanooki ? "yes" : "no") + "), a 1-up; all applied");
    }
    {
        // SMB2: a 1-up in a level.
        namespace Ram = Games::SMB2U::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_items_land_smb2"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        const uint8_t lives = r.bus.Read8(0x7E0000u | Ram::Player_CurrentLifeCount);
        const uint8_t coins = r.bus.Read8(0x7E0000u | Ram::Player_CurrentCoinCount);
        r.save->Records().AddArchipelagoItem(0, MakeItem(2, ItemKind::OneUp));
        r.save->Records().AddArchipelagoItem(0, MakeItem(2, ItemKind::Coins, 1));
        for (int f = 0; f < 10; ++f) r.Frame(0);
        Check(r.bus.Read8(0x7E0000u | Ram::Player_CurrentCoinCount) == coins + 1,
              "SMB2 in a level: a coin for the Bonus Chance (" + std::to_string(coins) + " -> " +
                  std::to_string(r.bus.Read8(0x7E0000u | Ram::Player_CurrentCoinCount)) + ")");
        Check(r.bus.Read8(0x7E0000u | Ram::Player_CurrentLifeCount) == lives + 1 && allApplied(r),
              "SMB2 in a level: a 1-up adds a life (" + std::to_string(lives) + " -> " +
                  std::to_string(r.bus.Read8(0x7E0000u | Ram::Player_CurrentLifeCount)) + ")");
    }
}

// AP1.3 (docs/AP1_PLAN.md §10.9, Games/SMB3/BoxOffer.h): a power-up in
// SMB3's box past the tier held is offered for that tier -- the controllers
// quiet while the offer waits -- then used up for it, or kept.
void CheckSmb3BoxOffer() {
    std::printf("\n-- AP1.3: SMB3's box offers a power-up past the unlocks for the tier held --\n");
    namespace Ram = Games::SMB3::Ram;
    using Randomizer::ItemKind;
    for (const bool use : {true, false}) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_box_offer"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        Randomizer::Store& store = r.save->Records();
        store.AddArchipelagoItem(0, Randomizer::MakeItem(3, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, Randomizer::MakeItem(3, ItemKind::ProgressivePowerUp));
        store.SetArchipelagoItemApplied(0, 0); // fire held, Mario still small
        store.SetArchipelagoItemApplied(0, 1);
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
        for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        bool onMap = false;
        for (int f = 0; f < 900 && !onMap; ++f) {
            r.Frame(0);
            onMap = w8(Ram::Overworld_CurrentProcess) == 0x0D;
        }
        const uint32_t slot0 = 0x7E0000u | Games::SMB3::IndividualPlayerData::ReserveSlots(0);
        r.bus.Write8(slot0, 0x03); // a Super Leaf
        for (int f = 0; f < 30; ++f) r.Frame(0);
        r.Tap(Input::kX, 60);
        r.Tap(Input::kA, 60);
        const Games::SMB3::BoxOffer offer = r.cart->Smb3().PendingBoxOffer();
        const uint8_t cursor = w8(Ram::Overworld_ReserveBoxSlotIndex);
        r.Tap(Input::kRight, 30);
        r.Tap(Input::kA, 30);
        const bool quiet = r.cart->Smb3().PendingBoxOffer().pending && w8(Ram::Overworld_ReserveBoxSlotIndex) == cursor &&
                           r.bus.Read8(slot0) == 0x03 && r.bus.Read8(0x7E0747) == 0x00;
        r.cart->Smb3().AnswerBoxOffer(use);
        for (int f = 0; f < 120; ++f) r.Frame(0);
        if (use) {
            Check(onMap && offer.pending && offer.item == 0x03 && offer.tier == 2 && quiet && r.bus.Read8(0x7E0747) == 0x02 &&
                      r.bus.Read8(slot0) != 0x03 && !r.cart->Smb3().PendingBoxOffer().pending,
                  "a Super Leaf with fire held: offered for fire (item " + std::to_string(offer.item) + ", tier " +
                      std::to_string(offer.tier) + "), the controllers quiet while it waits (" + (quiet ? "yes" : "no") +
                      "); used, Mario is fire ($0747 " + std::to_string(r.bus.Read8(0x7E0747)) + ") and the leaf is gone");
        } else {
            Check(onMap && offer.pending && quiet && r.bus.Read8(0x7E0747) == 0x00 && r.bus.Read8(slot0) == 0x03 &&
                      !r.cart->Smb3().PendingBoxOffer().pending,
                  "kept: the leaf stays in the box and Mario stays small");
        }
    }
}

// AP1.4 (docs/AP1_PLAN.md §10.1): the world and level unlocks. A file tied to
// its multiworld plays only the slots its items open -- game select offers
// only those, a locked next level or warp goes back to the SMAS title, and
// SMB3's map refuses a locked panel.
void CheckArchipelagoAccess() {
    std::printf("\n-- AP1.4: the world and level unlocks --\n");
    using Randomizer::ItemKind;
    using Randomizer::MakeItem;
    using Randomizer::AccessMode;
    {
        // The three modes, from SMB1's World 3 and its level 1-2.
        const Randomizer::Unlocks u =
            Randomizer::UnlocksFrom({MakeItem(0, ItemKind::WorldUnlock, 2), MakeItem(0, ItemKind::LevelUnlock, 1),
                                     MakeItem(0, ItemKind::LevelUnlock, 8)});
        const auto worlds = Randomizer::SlotAccess(u, 0, AccessMode::Worlds);
        const auto levels = Randomizer::SlotAccess(u, 0, AccessMode::Levels);
        const auto both = Randomizer::SlotAccess(u, 0, AccessMode::Both);
        Check(worlds[8] && worlds[11] && !worlds[1] && levels[1] && levels[8] && !levels[9] && both[8] && !both[1] &&
                  !both[9] && Randomizer::WorldAccess(u, 0, AccessMode::Levels)[0],
              "worlds: every level of World 3; levels: 1-2 and 3-1 alone; both: only 3-1 (its world and its own)");
    }
    // A tied file: SMB1 in the run, offline, the given items.
    auto tied = [](Rig& r, std::initializer_list<uint32_t> items, uint8_t access, uint8_t game) {
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.save->Records().Put(0, Randomizer::Generate(game, 1, {0, 0}, 1));
        r.save->Records().SetArchipelago(0, {"localhost", "P", "SEED", 0, access});
        for (uint32_t id : items) r.save->Records().AddArchipelagoItem(0, id);
    };
    {
        // Game select: worlds 1 and 3 open -- 1-1 shown, Right runs 1-1 .. 1-4
        // then 3-1, past world 2.
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_access_select"))) {
            Check(false, "boot");
            return;
        }
        tied(r, {MakeItem(0, ItemKind::WorldUnlock, 0), MakeItem(0, ItemKind::WorldUnlock, 2)}, 0, 0);
        r.ToGameSelect(0);
        r.cart->Shell().RefreshSaveTables();
        r.Tap(Input::kStart, 60); // SMB1's file window
        const int w0 = r.cart->Shell().DebugSelectedWorld(0), l0 = r.cart->Shell().DebugSelectedLevel(0);
        for (int i = 0; i < 4; ++i) r.Tap(Input::kRight, 12);
        const int w1 = r.cart->Shell().DebugSelectedWorld(0), l1 = r.cart->Shell().DebugSelectedLevel(0);
        r.Tap(Input::kLeft, 12);
        const int w2 = r.cart->Shell().DebugSelectedWorld(0), l2 = r.cart->Shell().DebugSelectedLevel(0);
        Check(w0 == 1 && l0 == 1 && w1 == 3 && l1 == 1 && w2 == 1 && l2 == 4,
              "game select, worlds 1 and 3 open: 1-1 shown (" + std::to_string(w0) + "-" + std::to_string(l0) +
                  "), four Rights reach 3-1 past world 2 (" + std::to_string(w1) + "-" + std::to_string(l1) +
                  "), Left back to 1-4 (" + std::to_string(w2) + "-" + std::to_string(l2) + ")");
    }
    // A level about to load in a locked slot goes back to the title: SMB1's
    // 2-1 and SMB2's 2-1 with only World 1, then with World 2 too.
    struct Launch {
        uint8_t game, gameX2;
        const char* name;
    };
    for (const Launch& g : {Launch{0, 0x02, "SMB1"}, Launch{1, 0x04, "The Lost Levels"}, Launch{2, 0x06, "SMB2"}}) {
        for (const bool open : {false, true}) {
            Rig r;
            if (!r.Boot(FreshDir("smas_randomizer_check_access_launch"))) return;
            if (open) {
                tied(r, {MakeItem(g.game, ItemKind::WorldUnlock, 0), MakeItem(g.game, ItemKind::WorldUnlock, 1)}, 0, g.game);
            } else {
                tied(r, {MakeItem(g.game, ItemKind::WorldUnlock, 0)}, 0, g.game);
            }
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(g.gameX2, 0x01, 0x00);
            bool left = false;
            for (int f = 0; f < 1500 && !left; ++f) {
                r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
                left = r.cart->ActiveGameX2() == 0x00;
            }
            bool select = false;
            for (int f = 0; f < 300 && left && !select; ++f) {
                r.Frame(0);
                select = r.cart->Shell().GameMode() == 2;
            }
            if (select) {
                for (int f = 0; f < 90; ++f) r.Frame(0);
                r.Shot(std::string("access_back_to_select_") + std::to_string(g.game));
            }
            if (open) {
                Check(!left, std::string(g.name) + ": World 2 open, its 2-1 plays");
            } else {
                Check(left && select, std::string(g.name) + ": World 2 locked, its 2-1 goes back to game select instead" +
                                          (left && !select ? " (NOT game select)" : ""));
                // Saved there first (a tester's report, 2026-10-03: SMB1's
                // game select showed 1-1 after 1-4, the run's place lost).
                const int w = r.cart->Shell().DebugSelectedWorld(g.game), l = r.cart->Shell().DebugSelectedLevel(g.game);
                Check(select && w == 2 && l == 1, std::string(g.name) + ": the file was saved on 2-1, and game select shows it (" +
                                                      std::to_string(w) + "-" + std::to_string(l) + ")");
                // As the tester did: the file's window, then Left back into World
                // 1 (to play 1-3 again), and Right back to 2-1.
                r.Tap(Input::kStart, 60);
                const bool window = r.cart->Shell().FileWindowGame() == std::optional<int>(g.game);
                // The level digit as drawn (a tester's report, 2026-10-20: SMB1's
                // and SMB2's stayed 1 as the selection moved): file A's word
                // at the game's digit (Boot's kLevelDigitAddr), tile level + $341.
                auto drawnLevel = [&] {
                    static constexpr uint16_t kLevelDigitAddr[3] = {0x7973, 0x7D62, 0x7D72};
                    const uint32_t at = static_cast<uint32_t>(kLevelDigitAddr[g.game]) * 2;
                    const uint8_t* vram = r.ppu.DebugVRAM();
                    return static_cast<int>(vram[at] | (vram[at + 1] << 8)) - 0x0341;
                };
                r.Tap(Input::kLeft, 12);
                r.Tap(Input::kLeft, 12);
                const int lw = r.cart->Shell().DebugSelectedWorld(g.game), ll = r.cart->Shell().DebugSelectedLevel(g.game);
                const int lDrawn = drawnLevel();
                r.Tap(Input::kRight, 12);
                r.Tap(Input::kRight, 12);
                const int rw = r.cart->Shell().DebugSelectedWorld(g.game), rl = r.cart->Shell().DebugSelectedLevel(g.game);
                const int rDrawn = drawnLevel();
                const int last = g.game == 2 ? 3 : 4; // World 1's levels
                Check(window && lw == 1 && ll == last - 1 && rw == 2 && rl == 1 && lDrawn == ll && rDrawn == rl,
                      std::string(g.name) + ": in its window, two Lefts reach 1-" + std::to_string(last - 1) + " (" +
                          std::to_string(lw) + "-" + std::to_string(ll) + ", drawn level " + std::to_string(lDrawn) +
                          "), two Rights 2-1 again (" + std::to_string(rw) + "-" + std::to_string(rl) + ", drawn level " +
                          std::to_string(rDrawn) + ")");
            }
        }
    }
    {
        // SMB3, "levels": only 1-1 open -- 1-1's panel enters, 1-2's buzzes
        // and the map comes back.
        const auto levels = Randomizer::Levels(3);
        for (const size_t which : {size_t{0}, size_t{1}}) {
            Rig r;
            if (!r.Boot(FreshDir("smas_randomizer_check_access_smb3"))) return;
            tied(r, {MakeItem(3, ItemKind::LevelUnlock, 0)}, 1, 3);
            const uint16_t panel = levels[which].id;
            // (The cleared bits, as the map keeps them: a refusal clears nothing.)
            auto clearedBits = [&] {
                std::vector<uint8_t> bits(0x100);
                for (uint32_t i = 0; i < bits.size(); ++i) bits[i] = r.bus.Read8(0x7E0000u | (Games::SMB3::Ram::Overworld_LevelsClearedBits + i));
                return bits;
            };
            const std::vector<uint8_t> bitsBefore = clearedBits();
            const bool entered = EnterSmb3Panel(r, static_cast<uint8_t>((panel >> 8) & 0x0F), static_cast<uint8_t>(panel & 0xFF));
            bool mapBack = false, clearShown = false;
            for (int f = 0; f < 400 && !mapBack && !entered; ++f) {
                r.Frame(0);
                const uint8_t process = r.bus.Read8(0x7E0000u | Games::SMB3::Ram::Overworld_CurrentProcess);
                clearShown = clearShown || process == 0x07 || process == 0x08; // a beaten level's panel flip
                mapBack = process == 0x0D;
            }
            for (int f = 0; f < 120 && mapBack; ++f) r.Frame(0);
            const bool nothingCleared = !clearShown && clearedBits() == bitsBefore;
            if (which == 0) {
                Check(entered, "SMB3, level unlocks: 1-1 open, its panel enters");
            } else {
                const bool onPanel = r.bus.Read8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_YPosLo) == ((panel >> 8) & 0x0F) << 4 &&
                                     r.bus.Read8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_XPosLo) == static_cast<uint8_t>(panel << 4);
                Check(!entered && mapBack && onPanel && r.cart->ActiveGameX2() == 0x08 && nothingCleared,
                      "SMB3, level unlocks: 1-2 locked, its panel is refused and the map comes back, the player on it, nothing "
                      "cleared (a tester's report, 2026-10-19: the panel flipped as beaten; " +
                          std::string(nothingCleared ? "none" : clearShown ? "the flip shown" : "a bit set") + ") (entered " +
                          std::to_string(entered) + ", map " + std::to_string(mapBack) + ", process " +
                          std::to_string(r.bus.Read8(0x7E0000u | Games::SMB3::Ram::Overworld_CurrentProcess)) + ", panel " +
                          std::to_string(panel) + ")");
            }
        }
    }
    {
        // SMB3, world unlocks, only World 1 (a tester's report, 2026-10-03):
        // past World 1's throne room, World 2 is locked. The file is saved on
        // World 2 and game select comes back showing it -- not World 1, whose
        // airship would have to be beaten again.
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_access_throne"))) return;
        tied(r, {MakeItem(3, ItemKind::WorldUnlock, 0)}, 0, 3);
        const bool entered = EnterSmb3Panel(r, 0x2, 0x04); // 1-1
        const uint32_t file = 0x700010 + r.bus.Read16(0x700004);
        const uint8_t worldBefore = r.bus.Read8(file);
        // Won, with the airship's wand ($073D): the throne room, Peach's letter.
        r.bus.Write8(0x7E073D, 0x01);
        r.bus.Write8(0x7E0713, 0x00);
        r.bus.Write8(0x7E0014, 0x01);
        bool left = false;
        for (int f = 0; f < 8000 && !left; ++f) {
            r.Frame((f % 60) < 3 ? Input::kA : 0);
            left = r.cart->ActiveGameX2() == 0x00;
        }
        bool select = false;
        for (int f = 0; f < 600 && left && !select; ++f) {
            r.Frame(0);
            select = r.cart->Shell().GameMode() == 2;
        }
        for (int f = 0; f < 120 && select; ++f) r.Frame(0);
        const uint8_t worldAfter = r.bus.Read8(file);
        const int shown = r.cart->Shell().DebugSelectedWorld(3);
        Check(entered && left && select && worldBefore != 0x01 && worldAfter == 0x01 && shown == 2, // ($FF: a new file)
              "SMB3, only World 1 open: past its throne room the file is saved on World 2 (" + std::to_string(worldBefore) +
                  " -> " + std::to_string(worldAfter) + "), and game select comes back showing World " +
                  std::to_string(shown) + " (left " + std::to_string(left) + ", select " + std::to_string(select) + ")");
    }
}

// R4 unit 4, SMB1 as the host: a record whose slot 1-1 holds another game's
// level. Launching SMB1 must ask for it by itself (the detour starts), and
// the guest's result, staged in the guest, must move SMB1's run on as its
// own end of that kind would -- cleared: slot 1-2 plays; cleared-boss: world
// 2; died: a life gone and the slot (the other game's level) again.
uint16_t LevelIndexById(uint8_t game, uint16_t id) {
    const auto levels = Randomizer::Levels(game);
    for (size_t i = 0; i < levels.size(); ++i) {
        if (levels[i].id == id) return static_cast<uint16_t>(i);
    }
    return 0xFFFF;
}

struct Smb1HostRun {
    bool asked = false, back = false, again = false;
    int deaths = 0; // DeathLink's count over the run (Rig::deaths)
    uint8_t world = 0xFF, display = 0xFF, livesBefore = 0, livesAfter = 0;
};

Smb1HostRun RunSmb1Host(uint8_t hostX2, uint16_t slot0, uint8_t died) {
    Smb1HostRun h;
    Randomizer::Record rec;
    rec.game = static_cast<uint8_t>(hostX2 / 2 - 1);
    const uint16_t slots = hostX2 == 0x02 ? 32 : 52;
    rec.levelMap.resize(slots);
    for (uint16_t i = 0; i < slots; ++i) rec.levelMap[i] = i;
    rec.levelMap[0] = slot0;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb1_host"))) return h;
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(hostX2, 0x00, 0x00);
    for (int f = 0; f < 1500 && !r.cart->InDetour(); ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    h.asked = r.cart->InDetour() && r.cart->ActiveGameX2() == 0x08;
    if (!h.asked) return h;
    h.livesBefore = r.bus.Read8(0x7E075A); // (the guest's RAM now: read the host's after)
    const int before = r.smb3LevelFrames;
    for (int f = 0; f < 1200 && r.smb3LevelFrames < before + 30; ++f) r.Frame(0);
    r.bus.Write8(0x7E0713, died);
    r.bus.Write8(0x7E0014, 0x01);
    for (int f = 0; f < 300 && r.cart->InDetour(); ++f) r.Frame(0);
    h.back = !r.cart->InDetour() && r.cart->ActiveGameX2() == hostX2;
    if (!h.back) return h;
    h.livesBefore = r.bus.Read8(0x7E075A);
    // SMB1's next level running (0770 = 1, 0772 = 3), or the detour again.
    h.livesAfter = h.livesBefore;
    for (int f = 0; f < 900; ++f) {
        r.Frame(0);
        if (r.cart->InDetour()) {
            h.again = true; // (the RAM is the guest's from here)
            break;
        }
        h.livesAfter = r.bus.Read8(0x7E075A);
        if (r.bus.Read8(0x7E0770) == 0x01 && r.bus.Read8(0x7E0772) == 0x03) break;
    }
    if (!h.again) {
        h.world = r.bus.Read8(0x7E075F);
        h.display = r.bus.Read8(0x7E075C);
    }
    h.deaths = r.deaths;
    return h;
}

void CheckSmbHost(uint8_t hostX2) {
    const std::string who = hostX2 == 0x02 ? "SMB1" : "The Lost Levels";
    std::printf("\n-- R4: %s as the host -- a slot holding another game's level --\n", who.c_str());
    const uint16_t oneOne = Randomizer::ForeignContent(3, LevelIndexById(3, 0x0204));
    const uint16_t airship = Randomizer::ForeignContent(3, LevelIndexById(3, 0x080C));
    const Smb1HostRun cleared = RunSmb1Host(hostX2, oneOne, 0x00);
    Check(cleared.asked, who + "'s slot 1-1 holding SMB3 1-1: it asks for it, and the detour runs SMB3");
    Check(cleared.back && cleared.world == 0 && cleared.display == 1,
          who + ": SMB3 cleared, on to slot 1-2 (world " + std::to_string(cleared.world + 1) + ", level " +
              std::to_string(cleared.display + 1) + ")");
    const Smb1HostRun boss = RunSmb1Host(hostX2, airship, 0x00);
    Check(boss.back && boss.world == 1 && boss.display == 0,
          who + ": SMB3's airship cleared (a boss), on to world 2 (world " + std::to_string(boss.world + 1) + ", level " +
              std::to_string(boss.display + 1) + ")");
    const Smb1HostRun died = RunSmb1Host(hostX2, oneOne, 0x01);
    Check(died.back && died.again && died.livesAfter + 1 == died.livesBefore,
          who + ": a death in SMB3 takes a life (" + std::to_string(died.livesBefore) + " -> " + std::to_string(died.livesAfter) +
              ") and plays the slot -- SMB3's level -- again");
}

// R4 unit 4, SMB2U as the host: its slot 1-1 holds SMB3 1-1. SMB2U must ask
// for it after its own preview, and the result must leave through its own
// CODE_118B8D -- cleared: on to slot 1-2, which plays; died: a life gone
// and the slot (SMB3's level) again.
struct Smb2uHostRun {
    bool asked = false, back = false, again = false, nextLevel = false;
    int deaths = 0; // DeathLink's count over the run (Rig::deaths)
    uint8_t livesBefore = 0, livesAfter = 0;
};

Smb2uHostRun RunSmb2uHost(uint8_t died) {
    namespace Ram = Games::SMB2U::Ram;
    Smb2uHostRun h;
    Randomizer::Record rec;
    rec.game = 2;
    rec.levelMap.resize(20);
    for (uint16_t i = 0; i < 20; ++i) rec.levelMap[i] = i;
    rec.levelMap[0] = Randomizer::ForeignContent(3, LevelIndexById(3, 0x0204));
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb2u_host"))) return h;
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
    auto pad = [](int f) -> uint16_t { return (f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0; };
    for (int f = 0; f < 4000 && !r.cart->InDetour(); ++f) r.Frame(pad(f));
    h.asked = r.cart->InDetour() && r.cart->ActiveGameX2() == 0x08;
    if (!h.asked) return h;
    const int before = r.smb3LevelFrames;
    for (int f = 0; f < 1200 && r.smb3LevelFrames < before + 30; ++f) r.Frame(0);
    r.bus.Write8(0x7E0713, died);
    r.bus.Write8(0x7E0014, 0x01);
    for (int f = 0; f < 300 && r.cart->InDetour(); ++f) r.Frame(0);
    h.back = !r.cart->InDetour() && r.cart->ActiveGameX2() == 0x06;
    if (!h.back) return h;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    h.livesBefore = w8(Ram::Player_CurrentLifeCount);
    h.livesAfter = h.livesBefore;
    const int levelFrames = r.smb2LevelFrames;
    for (int f = 0; f < 6000; ++f) {
        r.Frame(pad(f));
        if (r.cart->InDetour()) {
            h.again = true;
            break;
        }
        h.livesAfter = w8(Ram::Player_CurrentLifeCount);
        if (r.smb2LevelFrames > levelFrames + 30) {
            h.nextLevel = w8(Ram::Level_CurrentLevel) == 0x01;
            break;
        }
    }
    h.deaths = r.deaths;
    return h;
}

void CheckSmb2uHost() {
    std::printf("\n-- R4: SMB2U as the host -- a slot holding another game's level --\n");
    const Smb2uHostRun cleared = RunSmb2uHost(0x00);
    Check(cleared.asked, "SMB2U's slot 1-1 holding SMB3 1-1: after its preview it asks for it, and the detour runs SMB3");
    Check(cleared.back && cleared.nextLevel, "SMB3 cleared: SMB2U leaves as from a clear and plays slot 1-2");
    const Smb2uHostRun died = RunSmb2uHost(0x01);
    Check(died.back && died.again && died.livesAfter + 1 == died.livesBefore,
          "a death in SMB3: SMB2U takes a life (" + std::to_string(died.livesBefore) + " -> " + std::to_string(died.livesAfter) +
              ") and plays the slot -- SMB3's level -- again");
}

// R4 unit 4, SMB3 as the host: its 1-1 panel holds SMB1 1-1. Entering the
// panel from the map must ask for it, and the result must come back to the
// map as SMB3's own level's would -- cleared: the map again, no life lost;
// died: the map again, a life lost.
struct Smb3HostRun {
    bool asked = false, back = false, onMap = false;
    int deaths = 0; // DeathLink's count over the run (Rig::deaths)
    int inidispAsked = -1, inidispBack = -1; // $2100 in the detour's first frame, and on the host's return
    uint8_t livesBefore = 0, livesAfter = 0;
};

Smb3HostRun RunSmb3Host(bool died) {
    namespace Ram = Games::SMB3::Ram;
    Smb3HostRun h;
    const auto levels = Randomizer::Levels(3);
    Randomizer::Record rec;
    rec.game = 3;
    rec.levelMap.resize(levels.size());
    for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
    rec.levelMap[LevelIndexById(3, 0x0204)] = Randomizer::ForeignContent(0, 0);
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb3_host"))) return h;
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    bool onMap = false;
    for (int f = 0; f < 600 && !onMap; ++f) {
        r.Frame(0);
        onMap = w8(Ram::Overworld_CurrentProcess) == 0x0D;
    }
    if (!onMap) return h;
    h.livesBefore = w8(Ram::Level_Player_MariosLives);
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x40);
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
    r.Frame(0);
    for (int f = 0; f < 900 && !r.cart->InDetour(); ++f) r.Frame(f < 4 ? Input::kA : 0);
    h.asked = r.cart->InDetour() && r.cart->ActiveGameX2() == 0x02;
    if (!h.asked) return h;
    h.inidispAsked = r.ppu.DebugINIDISP();
    for (int f = 0; f < 600 && !(Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03); ++f) r.Frame(0);
    if (died) {
        r.bus.Write8(0x7E00BB, 0x02);
    } else {
        r.bus.Write8(0x7E000F, 0x05);
        r.bus.Write8(0x7E0746, 0x05);
    }
    for (int f = 0; f < 600 && r.cart->InDetour(); ++f) r.Frame(0);
    h.back = !r.cart->InDetour() && r.cart->ActiveGameX2() == 0x08;
    if (!h.back) return h;
    h.inidispBack = r.ppu.DebugINIDISP();
    for (int f = 0; f < 900 && !h.onMap; ++f) {
        r.Frame(0);
        h.onMap = w8(Ram::Overworld_CurrentProcess) == 0x0D && !r.cart->InDetour();
    }
    h.livesAfter = w8(Ram::Level_Player_MariosLives);
    h.deaths = r.deaths;
    if (std::getenv("SOUP_DETOUR_DEBUG")) {
        std::printf("  [smb3 host] back %d onMap %d process %02X lives %u stubs %zu detour %d\n", h.back ? 1 : 0, h.onMap ? 1 : 0,
                    w8(Ram::Overworld_CurrentProcess), w8(Ram::Level_Player_MariosLives), r.cart->Smb3().StubsHit().size(),
                    r.cart->InDetour() ? 1 : 0);
        for (const auto& st : r.cart->Smb3().StubsHit()) std::printf("  [smb3 host] stub %s\n", st.c_str());
        r.Shot(died ? "smb3_host_died" : "smb3_host_cleared");
    }
    return h;
}

void CheckSmb3Host() {
    std::printf("\n-- R4: SMB3 as the host -- a map panel holding another game's level --\n");
    const Smb3HostRun cleared = RunSmb3Host(false);
    Check(cleared.asked, "SMB3's 1-1 panel holding SMB1 1-1: entering it asks for it, and the detour runs SMB1");
    Check(cleared.back && cleared.onMap && cleared.livesAfter == cleared.livesBefore,
          "SMB1 cleared: SMB3's map again, no life lost (" + std::to_string(cleared.livesBefore) + " -> " +
              std::to_string(cleared.livesAfter) + ")");
    char blank[96];
    std::snprintf(blank, sizeof blank, "(INIDISP $%02X going, $%02X back)", cleared.inidispAsked & 0xFF,
                  cleared.inidispBack & 0xFF);
    Check(cleared.inidispAsked >= 0 && (cleared.inidispAsked & 0x80) && cleared.inidispBack >= 0 &&
              (cleared.inidispBack & 0x80),
          std::string("the screen is blank leaving for SMB1 and coming back: no \"MARIO START!\" on the way back ") + blank);
    const Smb3HostRun died = RunSmb3Host(true);
    Check(died.back && died.onMap && died.livesAfter + 1 == died.livesBefore,
          "a death in SMB1: SMB3's map again, a life lost (" + std::to_string(died.livesBefore) + " -> " +
              std::to_string(died.livesAfter) + ")");
}

// A tester's report (2026-10-02): in an SMB3 run, SAVE & QUIT from the pause
// menu of an SMB2 level its map had opened kept nothing of SMB3's -- the save
// was SMB2's own file, undone with the detour's machine, and SMB3 went back to
// the title unsaved. The run's game now saves as the other game's level
// begins (Foreign.h), and what belongs on disk during a detour is the host's
// save memory (Cartridge::PersistentSram), never the guest's.
void CheckSaveInsideDetour() {
    std::printf("\n-- R4: saving inside another game's level saves the run, not that game --\n");
    namespace Ram = Games::SMB3::Ram;
    namespace Smb2Ram = Games::SMB2U::Ram;
    const auto levels = Randomizer::Levels(3);
    Randomizer::Record rec;
    rec.game = 3;
    rec.levelMap.resize(levels.size());
    for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
    rec.levelMap[LevelIndexById(3, 0x0204)] = Randomizer::ForeignContent(2, 0); // SMB3 1-1's panel: SMB2 1-1
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_detour_save"))) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    bool onMap = false;
    for (int f = 0; f < 600 && !onMap; ++f) {
        r.Frame(0);
        onMap = w8(Ram::Overworld_CurrentProcess) == 0x0D;
    }
    if (!onMap) {
        Check(false, "SMB3's map reached");
        return;
    }
    // Progress no save has written yet: Mario's lives (SMB3_SaveGame_Main
    // keeps them at the file's +2).
    constexpr uint8_t kLives = 0x07;
    r.bus.Write8(0x7E0000u | Ram::Level_Player_MariosLives, kLives);
    const uint32_t file = 0x10 + r.bus.Read16(0x700004); // the SMB3 save, as an SRAM offset
    const bool unsavedBefore = r.bus.Read8(0x700000 + file + 2) != kLives;
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x40);
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
    r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
    r.Frame(0);
    for (int f = 0; f < 900 && !r.cart->InDetour(); ++f) r.Frame(f < 4 ? Input::kA : 0);
    const bool asked = r.cart->InDetour() && r.cart->ActiveGameX2() == 0x06;
    Check(asked && unsavedBefore, "SMB3's 1-1 panel holding SMB2 1-1 opens it, with SMB3's lives not yet saved");
    if (!asked) return;
    const std::vector<uint8_t> hostSram(r.cart->PersistentSram(), r.cart->PersistentSram() + r.bus.SRAMSize());
    Check(hostSram[file + 2] == kLives, "entering it saved SMB3: its file has the new lives count");

    // SMB2's level, then its pause menu's SAVE & QUIT (row 2).
    const int before = r.smb2LevelFrames;
    // (Past the entrance's fall from the door in the sky, which cannot pause.)
    for (int f = 0; f < 1500 && r.smb2LevelFrames < before + 300; ++f) r.Frame(0);
    auto tap = [&](uint16_t pad, int wait) {
        r.Frame(pad);
        for (int f = 0; f < wait; ++f) r.Frame(0);
    };
    tap(Input::kStart, 60);
    for (int i = 0; i < 4 && r.bus.Read8(0x7E0000u | Smb2Ram::Global_BlinkingCursorPos) != 0x02; ++i) tap(Input::kDown, 8);
    const bool onSaveQuit = r.bus.Read8(0x7E0000u | Smb2Ram::Global_BlinkingCursorPos) == 0x02;
    if (std::getenv("SOUP_DETOUR_DEBUG")) {
        std::printf("  [detour save] level frames %d -> %d, cursor %02X, in detour %d, game %u\n", before, r.smb2LevelFrames,
                    r.bus.Read8(0x7E0000u | Smb2Ram::Global_BlinkingCursorPos), r.cart->InDetour() ? 1 : 0,
                    r.cart->ActiveGameX2());
        r.Shot("detour_save_menu");
    }
    r.Frame(Input::kStart);
    bool guestWrote = false, keptHost = true;
    for (int f = 0; f < 600 && r.cart->InDetour(); ++f) {
        guestWrote = guestWrote || !std::equal(hostSram.begin(), hostSram.end(), r.bus.SRAMData());
        keptHost = keptHost && (!r.cart->InDetour() ||
                                std::equal(hostSram.begin(), hostSram.end(), r.cart->PersistentSram()));
        r.Frame(0);
    }
    Check(onSaveQuit && guestWrote, "SMB2's SAVE & QUIT ran its save, writing SMB2's file to the detour's SRAM");
    Check(keptHost, "while the detour ran, the SRAM to keep on disk stayed SMB3's, not SMB2's write");
    for (int f = 0; f < 300 && r.cart->ActiveGameX2() != 0; ++f) r.Frame(0);
    Check(!r.cart->InDetour() && r.cart->ActiveGameX2() == 0 &&
              std::equal(hostSram.begin(), hostSram.end(), r.bus.SRAMData()),
          "the quit reaches the SMAS title with SRAM exactly SMB3's entry save: its lives kept, no SMB2 write");
}

// A tester's report (2026-10-03): SMB2 6-2's boss room, reached from the
// outside area, kept the night sky's stars in its top background rows -- the
// split's one-shot IRQ landing after the load in the port, mid-load on the
// console (Game::FinishSplitOneShot). The room now looks the same whichever
// area the player comes from, as on the console.
void CheckSmb2AreaBackground() {
    std::printf("\n-- SMB2: an area's background never keeps the area before's --\n");
    namespace Ram = Games::SMB2U::Ram;
    std::vector<uint32_t> pictures[2];
    for (int pass = 0; pass < 2; ++pass) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb2_bg2"))) {
            Check(false, "boot");
            return;
        }
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x05, 0x00); // world 6; 6-1 becomes 6-2 below
        for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) {
            if (r.smb2LevelFrames == 0 && w8(Ram::Level_CurrentLevel) == 15) r.bus.Write8(0x7E0000u | Ram::Level_CurrentLevel, 16);
            r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        }
        for (int f = 0; f < 60; ++f) r.Frame(0);
        // A door: the player on screen `e`, whose entrance leads to sublevel `sub`.
        auto teleportTo = [&](uint8_t sub) {
            for (int e = 0; e < 11; ++e) {
                if (w8(0x051F + 2 * e) != w8(Ram::Level_CurrentLevel) || (w8(0x0520 + 2 * e) >> 4) != sub) continue;
                r.bus.Write8(0x7E0000u | Ram::Player_XPosHi, static_cast<uint8_t>(e));
                r.bus.Write8(0x7E0537, static_cast<uint8_t>(e));
                r.bus.Write8(0x7E0000u | Ram::Player_TeleportFlag, 0x01);
                for (int f = 0; f < 240; ++f) r.Frame(0);
                return w8(Ram::Level_CurrentSublevelOfLevel) == sub;
            }
            return false;
        };
        const bool started = w8(Ram::Level_CurrentLevel) == 16 && w8(Ram::Level_CurrentSublevelOfLevel) == 0;
        const bool there = started && (pass == 0 || teleportTo(1)) && teleportTo(2);
        if (!there) {
            Check(false, std::string("6-2's boss room reached ") + (pass == 0 ? "from the cave" : "through the outside area"));
            return;
        }
        // What the player sees. (Two of BG2's words still hold the outside's
        // stars, both behind the room's foreground: the room's own Layer 2
        // never writes them, from either side.)
        std::vector<uint32_t> fb(256 * 224);
        r.ppu.RenderFrame(fb.data(), r.bus, r.hdma, r.irq);
        pictures[pass] = fb;
        r.Shot(pass == 0 ? "smb2_62_boss_from_cave" : "smb2_62_boss_from_outside");
    }
    int differ = 0;
    for (size_t i = 0; i < pictures[0].size(); ++i) differ += pictures[0][i] != pictures[1][i];
    Check(differ == 0, "6-2's boss room looks the same from the cave and through the outside area (" + std::to_string(differ) +
                           " pixels differ)");
}

// SMB2's Bonus Chance wagers (Options::bonusWager, 2026-10-03): Archipelago's
// coins (up to 99) otherwise mean 99 spins. Off, a spin costs one coin and
// pays as the cartridge; on, Up raises the bet before the first reel stops,
// the bet comes off the coins, and the lives won are multiplied by it.
void CheckSmb2BonusWager() {
    std::printf("\n-- SMB2: the Bonus Chance's wagers --\n");
    namespace Ram = Games::SMB2U::Ram;
    for (const bool on : {false, true}) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb2_wager"))) {
            Check(false, "boot");
            return;
        }
        r.bonusWager = on;
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) {
            r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        }
        if (r.smb2LevelFrames < 30) {
            Check(false, "SMB2's 1-1 reached");
            return;
        }
        r.bus.Write8(0x7E0000u | Ram::Player_CurrentCoinCount, 90);
        r.bus.Write8(0x7E0000u | Ram::Player_CurrentLifeCount, 3);
        r.bus.Write8(0x7E0000u | Ram::Level_ExitLevelAction, 0x03);
        bool spinning = false;
        for (int f = 0; f < 1500 && !spinning; ++f) {
            r.Frame(0);
            spinning = w8(Ram::SlotMachine_LeftReelState) == 0x02 && w8(Ram::SlotMachine_RightReelState) == 0x02;
        }
        const uint8_t coinsAtSpin = w8(Ram::Player_CurrentCoinCount);
        // Up: one press, then held past the repeat.
        r.Tap(Input::kUp, 6, 1);
        for (int f = 0; f < 32; ++f) r.Frame(Input::kUp);
        for (int f = 0; f < 6; ++f) r.Frame(0);
        const uint8_t coinsBet = w8(Ram::Player_CurrentCoinCount);
        const int bet = 1 + coinsAtSpin - coinsBet;
        if (on) r.Shot("smb2_wager");
        // Spins at that bet until one wins (the reels' stops vary with the
        // frame the button lands on): each pays the cartridge's payout from
        // the reels (CODE_118F1A), times the bet.
        bool paysRight = true, won = false, betKept = true;
        std::string seen;
        for (int spin = 0; spin < 12 && !won; ++spin) {
            if (spin > 0) {
                spinning = false;
                for (int f = 0; f < 900 && !spinning; ++f) {
                    r.Frame(0);
                    spinning = w8(Ram::SlotMachine_LeftReelState) == 0x02 && w8(Ram::SlotMachine_RightReelState) == 0x02;
                }
                if (!spinning) break;
                betKept = betKept && r.cart->Smb2u().DebugWager() == bet;
            }
            const uint8_t lives = w8(Ram::Player_CurrentLifeCount);
            for (int i = 0; i < 3; ++i) r.Tap(Input::kA, 22 + 3 * spin, 2);
            bool stopped = false;
            for (int f = 0; f < 400 && !stopped; ++f) {
                r.Frame(0);
                stopped = (w8(Ram::SlotMachine_LeftReelState) | w8(Ram::SlotMachine_MiddleReelState) |
                           w8(Ram::SlotMachine_RightReelState)) == 0;
            }
            for (int f = 0; f < 4; ++f) r.Frame(0);
            const uint8_t a = w8(Ram::SlotMachine_LeftReelContents), b = w8(Ram::SlotMachine_MiddleReelContents),
                          c = w8(Ram::SlotMachine_RightReelContents);
            int base = 0;
            bool cherries = false;
            if (a == 0) {
                ++base;
                if (b == 0) {
                    ++base;
                    if (c == 0) {
                        ++base;
                        cherries = true;
                    }
                }
            }
            if (!cherries && a == b && a == c) base = a == 0x04 ? 0x0A : base + 2;
            const int livesAfter = w8(Ram::Player_CurrentLifeCount);
            paysRight = paysRight && stopped && livesAfter == std::min(99, lives + std::min(99, base * bet));
            seen += " " + std::to_string(base) + "x" + std::to_string(bet) + ":" + std::to_string(lives) + "->" +
                    std::to_string(livesAfter);
            won = base > 0;
        }
        if (on) {
            Check(bet > 2 && coinsBet == coinsAtSpin - (bet - 1),
                  "on: Up moves coins onto the bet before the first reel stops (bet " + std::to_string(bet) + ", coins " +
                      std::to_string(coinsAtSpin) + " -> " + std::to_string(coinsBet) + ")");
            Check(won && paysRight && betKept,
                  "and each spin's lives are the reels' payout times the bet, the bet kept from spin to spin (" + seen + ")");
        } else {
            Check(bet == 1 && won && paysRight,
                  "off: Up does nothing, a spin costs one coin and pays as the cartridge (" + seen + ")");
        }
    }
}

// The SMB3 logic (2026-09-30): the reusable box items -- the P-Wing, the
// Hammer, the Warp Whistle -- once received, are back in each player's box
// whenever it has none (Game::RestockBoxItems): after a level, and on the
// map itself (a Hammer used on one boulder is there for the next).
void CheckPWingRestock() {
    std::printf("\n-- AP: SMB3's reusable box items restock --\n");
    const uint16_t items[] = {Randomizer::kSmb3InventoryPWing, Randomizer::kSmb3InventoryHammer,
                              Randomizer::kSmb3InventoryWarpWhistle};
    for (const bool received : {true, false}) {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        if (!r.Boot(FreshDir("smas_randomizer_check_pwing"))) {
            Check(false, "boot");
            return;
        }
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        if (received) {
            for (uint16_t id : items) {
                r.save->Records().AddArchipelagoItem(0, Randomizer::MakeItem(3, Randomizer::ItemKind::InventoryItem, id));
            }
        }
        // How many of the items both boxes hold, copies counted (one each per
        // player is right: the user once got two Hammers), and optionally
        // take them out.
        auto boxes = [&](bool clear) {
            int copies = 0;
            for (uint16_t id : items) {
                for (uint8_t who = 0; who < 2; ++who) {
                    const uint32_t box = 0x7E0000u | Games::SMB3::IndividualPlayerData::ReserveSlots(who);
                    for (uint32_t s2 = 0; s2 < 0x1C; ++s2) {
                        if (r.bus.Read8(box + s2) != id) continue;
                        ++copies;
                        if (clear) r.bus.Write8(box + s2, 0x00);
                    }
                }
            }
            return copies;
        };
        const bool entered = EnterSmb3Panel(r, 0x2, 0x04); // the map first (the items land), then 1-1
        const int before = boxes(true);                      // used, from both boxes
        Smb3StageExit(r, true);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        const int afterLevel = boxes(true);                  // back after the level; used again, on the map
        for (int f = 0; f < 10; ++f) r.Frame(0);
        const int onMap = boxes(false);
        if (received) {
            Check(entered && before == 6 && afterLevel == 6 && onMap == 6,
                  "received: one P-Wing, Hammer and Warp Whistle each in both boxes (" + std::to_string(before) +
                      " copies, want 6), back after a level (" + std::to_string(afterLevel) + ") and, used on the map, back at "
                      "once (" + std::to_string(onMap) + ")");
        } else {
            Check(entered && before == 0 && afterLevel == 0 && onMap == 0,
                  "not received: none appears (" + std::to_string(onMap) + ")");
        }
    }
}

// Archipelago's received-item notices (UI/ItemToasts.h): every kind of item
// has its own game's sprite, decoded from the imported ROM on the bus
// (Randomizer/ItemSprites.h) -- visible pixels, and a transparent ground.
// With --shots, a sheet of them all (item_sprites.ppm, 4x).
void CheckItemSprites() {
    std::printf("\n-- AP: the received items' sprites --\n");
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_item_sprites"))) {
        Check(false, "boot");
        return;
    }
    std::vector<uint32_t> keys;
    std::vector<std::array<uint32_t, 256>> sprites;
    std::vector<std::string> missing, blank;
    for (uint8_t g = 0; g < Randomizer::kGameCount; ++g) {
        for (const Randomizer::Item& info : Randomizer::Items(g)) {
            const uint32_t key = Randomizer::ItemSpriteKey(info.id);
            if (std::find(keys.begin(), keys.end(), key) != keys.end()) continue;
            std::array<uint32_t, 256> rgba{};
            if (!Randomizer::ItemSprite(r.bus, info.id, rgba)) {
                missing.push_back(info.name);
                continue;
            }
            int opaque = 0;
            for (uint32_t px : rgba) opaque += (px >> 24) != 0 ? 1 : 0;
            // (A map key's icon is a map tile, opaque edge to edge: SMB3's
            // lowered drawbridge.)
            const bool tile = Randomizer::ItemKindOf(info.id) == Randomizer::ItemKind::MapKey;
            if (opaque < 24 || (opaque == 256 && !tile)) blank.push_back(info.name + " (" + std::to_string(opaque) + ")");
            keys.push_back(key);
            sprites.push_back(rgba);
        }
    }
    auto list = [](const std::vector<std::string>& names) {
        std::string text;
        for (const std::string& n : names) text += (text.empty() ? "" : ", ") + n;
        return text;
    };
    Check(missing.empty(), "every kind of item has a sprite (" + std::to_string(sprites.size()) + " sprites)" +
                               (missing.empty() ? "" : "; none for: " + list(missing)));
    Check(blank.empty(), "each has visible pixels on a transparent ground (a map tile: visible pixels)" + (blank.empty() ? "" : ": not " + list(blank)));
    if (!g_shotDir.empty() && !sprites.empty()) {
        // A sheet, eight to a row, each 4x on a mid grey.
        constexpr int kScale = 4, kCell = 16 * kScale + 8, kPerRow = 8;
        const int rows = static_cast<int>((sprites.size() + kPerRow - 1) / kPerRow);
        const int w = kPerRow * kCell, h = rows * kCell;
        std::vector<uint8_t> image(static_cast<size_t>(w) * h * 3, 0x60);
        for (size_t i = 0; i < sprites.size(); ++i) {
            const int ox = static_cast<int>(i % kPerRow) * kCell + 4, oy = static_cast<int>(i / kPerRow) * kCell + 4;
            for (int y = 0; y < 16 * kScale; ++y) {
                for (int x = 0; x < 16 * kScale; ++x) {
                    const uint32_t px = sprites[i][static_cast<size_t>((y / kScale) * 16 + x / kScale)];
                    if ((px >> 24) == 0) continue;
                    uint8_t* d = &image[(static_cast<size_t>(oy + y) * w + ox + x) * 3];
                    d[0] = static_cast<uint8_t>(px);
                    d[1] = static_cast<uint8_t>(px >> 8);
                    d[2] = static_cast<uint8_t>(px >> 16);
                }
            }
        }
        fs::create_directories(g_shotDir);
        if (std::FILE* out = std::fopen((fs::path(g_shotDir) / "item_sprites.ppm").string().c_str(), "wb")) {
            std::fprintf(out, "P6\n%d %d\n255\n", w, h);
            std::fwrite(image.data(), 1, image.size(), out);
            std::fclose(out);
        }
    }
}

// AP1.6 (docs/AP1_PLAN.md §7): DeathLink in every game. A received death
// (Rig::deathLinkPending, as UI::ServiceDeathLink) kills the player at a
// clean point and costs him a life, and that life is not reported back out;
// a life he loses by himself is reported once. In a detour the host takes
// the life and counts it, the guest's level none.
void CheckDeathLink() {
    std::printf("\n-- AP1.6: DeathLink -- a received death kills, an own death is sent, once --\n");
    namespace R2 = Games::SMB2U::Ram;
    namespace R3 = Games::SMB3::Ram;
    struct GameCase {
        const char* name;
        uint32_t lives; // the life count's address
        std::function<bool(Rig&)> enter;
        std::function<void(Rig&)> die; // a death of its own
    };
    auto smbEnter = [](uint8_t gameX2) {
        return [gameX2](Rig& r) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(gameX2, 0x00, 0x00);
            for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            return WaitInLevel(r, 1500);
        };
    };
    const GameCase games[] = {
        {"SMB1", 0x7E075A, smbEnter(0x02), [](Rig& r) { r.bus.Write8(0x7E00BB, 0x02); }}, // into a pit
        {"The Lost Levels", 0x7E075A, smbEnter(0x04), [](Rig& r) { r.bus.Write8(0x7E00BB, 0x02); }},
        {"SMB2", 0x7E0000u | R2::Player_CurrentLifeCount,
         [](Rig& r) {
             r.bus.Write8(0x70000E, 0x00);
             r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
             for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f)
                 r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
             return r.smb2LevelFrames >= 30;
         },
         [](Rig& r) { // the death state, as a pit's CODE_14E39F leaves it
             r.bus.Write8(0x7E0000u | R2::Player_PickupAnimationTimer, 0x00);
             r.bus.Write8(0x7E0000u | R2::Player_CurrentState, 0x07);
         }},
        {"SMB3", 0x7E0000u | R3::Level_Player_MariosLives, [](Rig& r) { return EnterSmb3Panel(r, 0x2, 0x04); },
         [](Rig& r) { // the death animation's end (CODE_20EE03): the level is over, as a death
             r.bus.Write8(0x7E0713, 0x01);
             r.bus.Write8(0x7E0014, 0x01);
         }},
    };
    for (const GameCase& g : games) {
        for (const bool received : {true, false}) {
            auto heap = std::make_unique<Rig>();
            Rig& r = *heap;
            if (!r.Boot(FreshDir("smas_randomizer_check_deathlink")) || !g.enter(r)) {
                Check(false, std::string(g.name) + ": into a level");
                continue;
            }
            for (int f = 0; f < 60; ++f) r.Frame(0);
            const uint8_t before = r.bus.Read8(g.lives);
            r.deaths = 0;
            if (received) {
                r.deathLinkPending = true;
            } else {
                g.die(r);
            }
            int f = 0;
            for (; f < 1800 && r.bus.Read8(g.lives) == before; ++f) r.Frame(0);
            for (int settle = 0; settle < 120; ++settle) r.Frame(0);
            const uint8_t after = r.bus.Read8(g.lives);
            if (received) {
                Check(!r.deathLinkPending && after + 1 == before && r.deaths == 0,
                      std::string(g.name) + ": a received death kills him (lives " + std::to_string(before) + " -> " +
                          std::to_string(after) + " after " + std::to_string(f) + " frames) and is not sent back out (" +
                          std::to_string(r.deaths) + " reported)");
            } else {
                Check(after + 1 == before && r.deaths == 1,
                      std::string(g.name) + ": a death of his own is sent once (" + std::to_string(r.deaths) + " reported, lives " +
                          std::to_string(before) + " -> " + std::to_string(after) + ")");
            }
        }
    }

    // Detours: the host takes the life and counts it; the guest's level none.
    const uint16_t smb3OneOne = Randomizer::ForeignContent(3, LevelIndexById(3, 0x0204));
    const Smb1HostRun smb1Host = RunSmb1Host(0x02, smb3OneOne, 0x01);
    Check(smb1Host.back && smb1Host.livesAfter + 1 == smb1Host.livesBefore && smb1Host.deaths == 1,
          "a death in SMB3's level played for SMB1: SMB1 takes the life and it is sent once (" + std::to_string(smb1Host.deaths) +
              ")");
    const Smb2uHostRun smb2Host = RunSmb2uHost(0x01);
    Check(smb2Host.back && smb2Host.livesAfter + 1 == smb2Host.livesBefore && smb2Host.deaths == 1,
          "a death in SMB3's level played for SMB2: sent once (" + std::to_string(smb2Host.deaths) + ")");
    const Smb3HostRun smb3Host = RunSmb3Host(true);
    Check(smb3Host.back && smb3Host.livesAfter + 1 == smb3Host.livesBefore && smb3Host.deaths == 1,
          "a death in SMB1's level played for SMB3: sent once (" + std::to_string(smb3Host.deaths) + ")");

    // A received death in a detour kills the guest's player; the host takes
    // the life, and it is not sent back out.
    {
        Randomizer::Record rec;
        rec.game = 0;
        rec.levelMap.resize(32);
        for (uint16_t i = 0; i < 32; ++i) rec.levelMap[i] = i;
        rec.levelMap[0] = smb3OneOne;
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        bool asked = false, back = false;
        uint8_t before = 0, after = 0;
        if (r.Boot(FreshDir("smas_randomizer_check_deathlink_detour"))) {
            r.save->SwitchMode(r.bus, SaveMode::Randomizer);
            r.save->Records().Put(0, rec);
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            for (int f = 0; f < 1500 && !r.cart->InDetour(); ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            asked = r.cart->InDetour() && r.cart->ActiveGameX2() == 0x08;
            const int levelFrames = r.smb3LevelFrames;
            for (int f = 0; asked && f < 1200 && r.smb3LevelFrames < levelFrames + 60; ++f) r.Frame(0);
            r.deaths = 0;
            r.deathLinkPending = true;
            for (int f = 0; asked && f < 1800 && r.cart->InDetour(); ++f) r.Frame(0);
            back = asked && !r.cart->InDetour() && r.cart->ActiveGameX2() == 0x02;
            before = r.bus.Read8(0x7E075A);
            after = before;
            for (int f = 0; back && f < 900; ++f) {
                r.Frame(0);
                if (r.cart->InDetour()) break; // the slot again: SMB3's RAM from here
                after = r.bus.Read8(0x7E075A);
            }
        }
        Check(asked && back && after + 1 == before &&
                  !r.deathLinkPending && r.deaths == 0,
              "a received death in SMB3's level played for SMB1 kills the guest's player; SMB1 takes the life (" +
                  std::to_string(before) + " -> " + std::to_string(after) + ") and nothing is sent back (" +
                  std::to_string(r.deaths) + ")");
    }
}

// --- R4 unit 5: runs, and levels from other games in the generator ----------------

// Every game's settings for a run test: `levels` for each, Match themes as
// given, The Lost Levels on `worlds`.
std::vector<uint8_t> RunBlob(uint8_t games, Randomizer::LevelShuffle levels, bool themes,
                             Randomizer::LostLevelsWorlds worlds = Randomizer::LostLevelsWorlds::AllTogether) {
    Randomizer::GameSettings settings[Randomizer::kGameCount];
    for (auto& g : settings) {
        g.levels = levels;
        g.matchThemes = themes;
    }
    settings[1].lostLevelsWorlds = worlds;
    return Randomizer::EncodeRunSettings(games, settings);
}

void CheckRunGenerator() {
    std::printf("\n-- R4: runs, and levels from other games dealt across them --\n");
    using Randomizer::LevelShuffle;
    struct Seen {
        std::map<std::pair<uint8_t, uint16_t>, int> uses;
        int foreign = 0, kindMismatch = 0, themeMismatch = 0;
    };
    // Every slot's content, across the run's records.
    auto survey = [](const std::vector<Randomizer::Record>& run) {
        Seen seen;
        for (const Randomizer::Record& r : run) {
            const auto levels = Randomizer::Levels(r.game);
            for (size_t i = 0; i < r.levelMap.size() && i < levels.size(); ++i) {
                const uint16_t e = r.levelMap[i];
                const uint8_t game = Randomizer::IsForeignContent(e) ? Randomizer::ForeignContentGame(e) : r.game;
                const uint16_t index = Randomizer::IsForeignContent(e) ? Randomizer::ForeignContentIndex(e) : e;
                ++seen.uses[{game, index}];
                seen.foreign += Randomizer::IsForeignContent(e) ? 1 : 0;
                const auto& content = Randomizer::Levels(game)[index];
                seen.kindMismatch += content.kind != levels[i].kind;
                seen.themeMismatch += content.theme != levels[i].theme;
            }
        }
        return seen;
    };
    size_t allLevels = 0;
    for (uint8_t g = 0; g < 4; ++g) allLevels += Randomizer::Levels(g).size();

    const std::vector<uint8_t> all = RunBlob(0x0F, LevelShuffle::OtherGames, false);
    const auto run = Randomizer::GenerateRun(all, 0x5EED);
    const Seen seen = survey(run);
    bool once = seen.uses.size() == allLevels;
    for (const auto& [key, n] : seen.uses) once = once && n == 1;
    Check(run.size() == 4 && once, "all four games, levels from other games: each of the " + std::to_string(allLevels) +
                                       " levels is dealt exactly once across the run");
    Check(seen.foreign > 100 && seen.kindMismatch == 0,
          std::to_string(seen.foreign) + " slots hold another game's level, and every slot keeps its kind (bosses with bosses)");
    const Seen themed = survey(Randomizer::GenerateRun(RunBlob(0x0F, LevelShuffle::OtherGames, true), 0x5EED));
    Check(themed.themeMismatch == 0 && themed.kindMismatch == 0 && themed.foreign > 0,
          "with Match themes on everywhere, every slot also gets a level of its own theme");
    bool same = true;
    for (const Randomizer::Record& r : run) {
        same = same && Randomizer::Generate(r.game, Randomizer::kRunSettingsVersion, all, 0x5EED) == r &&
               r.DecodedSettings() && r.DecodedSettings()->levels == LevelShuffle::OtherGames;
    }
    Check(same && Randomizer::GenerateRun(all, 0x5EED) == run,
          "the same seed makes the same run, and Generate(game, 3) is that run's record for the game");

    // The Lost Levels left out; then in, playing worlds 1-8 only.
    const auto noLl = Randomizer::GenerateRun(RunBlob(0x0D, LevelShuffle::OtherGames, false), 7);
    const Seen noLlSeen = survey(noLl);
    bool llAbsent = noLl.size() == 3;
    for (const auto& [key, n] : noLlSeen.uses) llAbsent = llAbsent && key.first != 1;
    Check(llAbsent, "a run without The Lost Levels: no record for it, and none of its levels in any table");
    const auto ll18 = Randomizer::GenerateRun(RunBlob(0x0F, LevelShuffle::OtherGames, false, Randomizer::LostLevelsWorlds::OneToEight), 7);
    const Seen ll18Seen = survey(ll18);
    bool unplayedStay = true;
    for (const Randomizer::Record& r : ll18) {
        if (r.game != 1) continue;
        const auto levels = Randomizer::Levels(1);
        for (size_t i = 0; i < levels.size(); ++i) {
            if (levels[i].world >= 8) unplayedStay = unplayedStay && r.levelMap[i] == i;
        }
    }
    for (const Randomizer::Record& r : ll18) {
        for (uint16_t e : r.levelMap) {
            if (Randomizer::IsForeignContent(e) && Randomizer::ForeignContentGame(e) == 1)
                unplayedStay = unplayedStay && Randomizer::Levels(1)[Randomizer::ForeignContentIndex(e)].world < 8;
        }
    }
    Check(unplayedStay, "The Lost Levels on worlds 1-8: worlds 9-D are neither dealt out nor dealt to");

    // Mixed: SMB1 alone on levels from other games (a pool of its own), SMB3
    // on levels from any world (its own shuffle, as a version 2 record's).
    Randomizer::GameSettings mixed[Randomizer::kGameCount];
    mixed[0].levels = LevelShuffle::OtherGames;
    mixed[3].levels = LevelShuffle::AnyWorld;
    const std::vector<uint8_t> mixedBlob = Randomizer::EncodeRunSettings(0x0F, mixed);
    const auto mixedRun = Randomizer::GenerateRun(mixedBlob, 99);
    bool smb1Own = true, smb3AsBefore = false;
    for (const Randomizer::Record& r : mixedRun) {
        if (r.game == 0) {
            for (uint16_t e : r.levelMap) smb1Own = smb1Own && !Randomizer::IsForeignContent(e);
        }
        if (r.game == 3) {
            smb3AsBefore = r.levelMap == Randomizer::Generate(3, 2, Randomizer::EncodeSettings(mixed[3]), 99).levelMap;
        }
    }
    Check(smb1Own && smb3AsBefore,
          "one game alone on levels from other games keeps its own levels; another game's own shuffle is as before");

    // A run's seed code carries every game's settings.
    Randomizer::SeedCode code;
    code.settingsVersion = Randomizer::kRunSettingsVersion;
    code.settings = all;
    code.seed = 0x5EED;
    const auto parsed = Randomizer::ParseSeedCode(Randomizer::FormatSeedCode(code));
    Check(parsed && parsed->settingsVersion == 3 && parsed->settings == all && parsed->seed == 0x5EED &&
              Randomizer::RunGames(3, parsed->settings) == 0x0F,
          "a run's seed code round-trips: " + Randomizer::FormatSeedCode(code));
}

// A run in play: find a seed whose SMB1 slot 1-1 holds another game's level;
// starting SMB1 on that run's record plays it (the detour, into that game).
void CheckRunInPlay() {
    std::printf("\n-- R4: a generated run in play --\n");
    const std::vector<uint8_t> all = RunBlob(0x0F, Randomizer::LevelShuffle::OtherGames, false);
    Randomizer::Record smb1;
    uint64_t seed = 1;
    for (; seed < 200; ++seed) {
        smb1 = Randomizer::Generate(0, Randomizer::kRunSettingsVersion, all, seed);
        if (!smb1.levelMap.empty() && Randomizer::IsForeignContent(smb1.levelMap[0])) break;
    }
    const uint8_t guestGame = Randomizer::ForeignContentGame(smb1.levelMap[0]);
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_run_play"))) {
        Check(false, "boot");
        return;
    }
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    for (const Randomizer::Record& rec : Randomizer::GenerateRun(all, seed)) r.save->Records().Put(0, rec);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1500 && !r.cart->InDetour(); ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    Check(r.cart->InDetour() && r.cart->ActiveGameX2() == (guestGame + 1) * 2,
          "seed " + std::to_string(seed) + ": SMB1's slot 1-1 holds " + Randomizer::LocationName(Randomizer::LevelClearLocation(0, 0, 0)) +
              "'s replacement from game " + std::to_string(guestGame) + ", and starting SMB1 plays it there");

}

// --- The seed panel: slots, single- and multi-game seeds (plan §9) ------------

// A file's `game` chunk marked as played at world `world` (0-based), with its
// checksum, as a game's own save would leave it.
void MarkPlayed(Rig& r, int file, int game, uint8_t world) {
    static constexpr uint16_t kOffsets[4] = {0x0000, 0x0009, 0x0011, 0x001A};
    static constexpr uint16_t kSizes[4] = {0x0009, 0x0008, 0x0009, 0x0106};
    const uint32_t chunk = 0x700010 + static_cast<uint32_t>(file) * 0x120 + kOffsets[game];
    r.bus.Write8(chunk, world);
    uint16_t sum = 0;
    for (uint32_t i = 0; i + 2u < kSizes[game]; ++i) sum = static_cast<uint16_t>(sum + r.bus.Read8(chunk + i));
    const uint16_t checksum = static_cast<uint16_t>(0 - sum);
    r.bus.Write8(chunk + kSizes[game] - 2u, static_cast<uint8_t>(checksum));
    r.bus.Write8(chunk + kSizes[game] - 1u, static_cast<uint8_t>(checksum >> 8));
}

void CheckSeedSlots() {
    std::printf("\n-- the seed panel: file slots, single- and multi-game seeds --\n");
    Randomizer::GameSettings on;
    on.levels = Randomizer::LevelShuffle::OtherGames;
    on.enemies = Randomizer::EnemyShuffle::OwnGame;
    on.waterEnemiesAnywhere = true;
    on.lostLevelsWorlds = Randomizer::LostLevelsWorlds::AllTogether;

    // The settings one set of options makes for each game.
    {
        const auto single = Randomizer::SeedSettings(0x02, false, on, 0x03);
        const auto multi = Randomizer::SeedSettings(0x0F, true, on, 0x01);
        Randomizer::GameSettings ll, smb1, smb2, smb3;
        const bool decoded = Randomizer::DecodeSettingsForGame(3, single, 1, ll) &&
                             Randomizer::DecodeSettingsForGame(3, multi, 0, smb1) &&
                             Randomizer::DecodeSettingsForGame(3, multi, 2, smb2) &&
                             Randomizer::DecodeSettingsForGame(3, multi, 3, smb3);
        Check(decoded && Randomizer::RunGames(3, single) == 0x02 && Randomizer::RunGames(3, multi) == 0x0F,
              "a single-game seed is a run of one game, a multi-game seed a run of its games");
        Check(ll.levels == Randomizer::LevelShuffle::Off && smb1.levels == Randomizer::LevelShuffle::OtherGames &&
                  smb3.levels == Randomizer::LevelShuffle::OtherGames,
              "levels from other games only in a multi-game seed");
        Check(ll.lostLevelsWorlds == Randomizer::LostLevelsWorlds::AllTogether &&
                  smb1.lostLevelsWorlds == Randomizer::LostLevelsWorlds::OneToEight && !smb2.waterEnemiesAnywhere &&
                  smb3.waterEnemiesAnywhere && ll.logicEnhancements == 0x01 && smb1.logicEnhancements == 0x01 &&
                  smb3.logicEnhancements == 0,
              "The Lost Levels' worlds only for it, no water switch for SMB2, NES brick bounce only where it is on");
    }

    // The slot rules, on a store: file A has a multi-game seed of SMB1, SMB2U
    // and SMB3, and a single-game seed for The Lost Levels.
    Randomizer::Store store;
    for (const auto& rec : Randomizer::GenerateRun(Randomizer::SeedSettings(0x0D, true, on, 0), 5)) store.Put(0, rec);
    for (const auto& rec : Randomizer::GenerateRun(Randomizer::SeedSettings(0x02, false, on, 0), 6)) store.Put(0, rec);
    Check(store.MultiGames(0) == 0x0D && store.MultiGames(1) == 0, "file A's multi-game seed is SMB1, SMB2U and SMB3's");
    const auto another = Randomizer::PlanSeed(store, 0, 0x03, true, 0);
    Check(another.multiExists, "a second multi-game seed on file A is refused");
    const auto lostLevels = Randomizer::PlanSeed(store, 0, 0x02, false, 0);
    Check(!lostLevels.multiExists && lostLevels.overwrites == 0x02 && lostLevels.alsoErases == 0,
          "a single-game seed over The Lost Levels' own overwrites that one alone");
    const auto intoMulti = Randomizer::PlanSeed(store, 0, 0x01, false, 0);
    Check(intoMulti.overwrites == 0x01 && intoMulti.alsoErases == 0x0C,
          "a single-game seed for SMB1 takes the multi-game seed's SMB2U and SMB3 with it");
    const auto fresh = Randomizer::PlanSeed(store, 1, 0x0F, true, 0x04);
    Check(!fresh.multiExists && fresh.overwrites == 0x04 && fresh.alsoErases == 0,
          "a multi-game seed on file B, whose SMB2U file has been played: that file is overwritten");
    Check(Randomizer::ErasedWith(store, 0, 2) == 0x0D && Randomizer::ErasedWith(store, 0, 1) == 0x02 &&
              Randomizer::ErasedWith(store, 1, 3) == 0x08,
          "erasing a multi-game seed's game erases all of its games; a single-game seed's, that one");
    Randomizer::Store legacy;
    for (int game = 1; game < 4; ++game) {
        legacy.Put(0, Randomizer::Generate(static_cast<uint8_t>(game), 2, Randomizer::EncodeSettings(on), 3));
    }
    Check(legacy.MultiGames(0) == 0, "seeds from before runs are single-game seeds");

    // Game select: a seeded file shows at its first level and starts; one
    // without a seed asks; nothing is locked.
    // (On the heap: a Rig is a whole machine, and four overflow the stack.)
    auto gHeap = std::make_unique<Rig>();
    Rig& g = *gHeap;
    g.Boot(FreshDir("smas_randomizer_check_slots"));
    g.save->SwitchMode(g.bus, SaveMode::Randomizer);
    for (int game = 0; game < 4; ++game) {
        if (const Randomizer::Record* rec = store.Find(0, game)) g.save->Records().Put(0, *rec);
    }
    g.ToGameSelect(1);
    const auto& shell = g.cart->Shell();
    Check(shell.DebugSelectedWorld(0) == 1 && shell.DebugSelectedWorld(1) == 1 && shell.DebugSelectedLevel(1) == 1 &&
              shell.DebugSelectedWorld(3) == 1 && shell.DebugSelectedWorld(4) == 0xFF,
          "game select shows file A's seeded games at world 1 (The Lost Levels 1-1), file B's SMB1 NEW");
    g.Tap(Input::kStart, 60); // The Lost Levels' file window
    Check(shell.FileWindowGame() == 1, "the open file window is The Lost Levels'");
    std::vector<uint32_t> fb(256 * 224, 0);
    const std::vector<uint8_t>& font = *g.assets.Find("SMB1_GFX_FG_SMB1_GlobalTiles");
    Games::SMAS::DrawSaveModeOverlay(fb.data(), font, SaveMode::Randomizer, false, 0x01);
    int marked = 0, elsewhere = 0;
    for (int y = 0; y < 224; ++y) {
        for (int x = 0; x < 256; ++x) {
            if (fb[static_cast<size_t>(y * 256 + x)] == 0) continue;
            const bool rowA = x >= 164 && x < 204 && y >= 93 && y < 101;
            (rowA ? marked : elsewhere) += y < 216; // (the mode label is on the bottom line)
        }
    }
    Check(marked > 40 && elsewhere == 0, "\"MULTI\" is drawn at the right of file A's row, and nowhere else");
    g.Shot("seed_slots_window");
    g.Tap(Input::kStart, 10);
    for (int f = 0; f < 200 && g.bus.Read8(0x7FFF00) == 0; ++f) g.Frame(0);
    Check(!shell.PendingRecordRequest() && g.bus.Read8(0x7FFF00) == 0x04,
          "Start on it plays The Lost Levels, a single-game seed beside the multi-game one: nothing is locked");

    {
        // SMB1's window, for the eye: file A at world 1 with "MULTI".
        auto mHeap = std::make_unique<Rig>();
        Rig& m = *mHeap;
        m.Boot(FreshDir("smas_randomizer_check_slots_m"));
        m.save->SwitchMode(m.bus, SaveMode::Randomizer);
        for (int game = 0; game < 4; ++game) {
            if (const Randomizer::Record* rec = store.Find(0, game)) m.save->Records().Put(0, *rec);
        }
        m.ToGameSelect(0);
        m.Tap(Input::kStart, 60);
        m.Shot("seed_slots_multi");
    }

    auto bHeap = std::make_unique<Rig>();
    Rig& b = *bHeap;
    b.Boot(FreshDir("smas_randomizer_check_slots_b"));
    b.save->SwitchMode(b.bus, SaveMode::Randomizer);
    b.ToGameSelect(0);
    b.bus.Write8(0x70000E, 0x01);
    b.cart->Shell().DebugForceGamemodeInit(1);
    for (int f = 0; f < 120; ++f) b.Frame(0);
    b.Tap(Input::kStart, 60);
    b.Tap(Input::kStart, 10);
    const auto asked = b.cart->Shell().PendingRecordRequest();
    Check(asked && *asked == 4, "Start on file B's NEW SMB1 file, with no seed, waits (the app's no-seed notice)");

    // Erasing: the shell's EraseChunk puts a played file back to NEW.
    auto eHeap = std::make_unique<Rig>();
    Rig& e = *eHeap;
    e.Boot(FreshDir("smas_randomizer_check_slots_e"));
    e.save->SwitchMode(e.bus, SaveMode::Randomizer);
    MarkPlayed(e, 0, 2, 0x03);
    e.ToGameSelect(2);
    const bool played = e.cart->Shell().DebugSelectedWorld(2) == 4;
    e.cart->Shell().EraseChunk(2);
    e.cart->Shell().RefreshSaveTables();
    Check(played && (e.bus.Read8(0x700010 + 0x11) & 0x80) != 0 && e.cart->Shell().DebugSelectedWorld(2) == 0xFF,
          "EraseChunk: file A's played SMB2U file (world 4) is NEW again, and game select says so");
}

// R4 unit 6b: a detour starts as the slot's character with his power-up, and
// hands them back as it ends (small after a death).
struct PlayerRun {
    bool entered = false;
    std::vector<int> ram; // the game's own bytes, as each case reads them
    std::optional<Games::SMAS::Cartridge::DetourPlayer> back;
    Games::ForeignResult result = Games::ForeignResult::None;
};

void CheckDetourPlayers() {
    std::printf("\n-- R4 unit 6: a detour's character and power-up, there and back --\n");
    using Games::ForeignResult;
    auto smbRun = [](uint8_t guestX2, Games::ForeignPlayer player, bool die, const std::string& shot) {
        PlayerRun g;
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        if (!r.Boot(FreshDir("smas_randomizer_check_players")) || !EnterSmb3Panel(r, 0x2, 0x04)) return g;
        for (int f = 0; f < 60; ++f) r.Frame(0);
        Games::ForeignStart start{0, 0, 4};
        start.player = player;
        r.cart->BeginDetour(guestX2, start);
        for (int f = 0; f < 600 && !g.entered; ++f) {
            r.Frame(0);
            g.entered = Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03;
        }
        if (!g.entered) return g;
        for (int f = 0; f < 40; ++f) r.Frame(0);
        g.ram = {Wram(r, 0x0753), Wram(r, 0x0EC2), Wram(r, 0x0756), Wram(r, 0x0754)};
        if (!shot.empty()) r.Shot(shot);
        if (die) {
            r.bus.Write8(0x7E00BB, 0x02); // into the pit
        } else {
            r.bus.Write8(0x7E000F, 0x05); // the flagpole walk's end
            r.bus.Write8(0x7E0746, 0x05);
        }
        for (int f = 0; f < 600 && r.cart->InDetour(); ++f) r.Frame(0);
        g.result = r.cart->TakeDetourResult();
        g.back = r.cart->TakeDetourPlayer();
        return g;
    };
    auto backIs = [](const PlayerRun& g, uint8_t game, uint8_t character, uint8_t powerUp) {
        return g.back && g.back->game == game && g.back->player.character == character && g.back->player.powerUp == powerUp;
    };

    const PlayerRun luigi = smbRun(0x02, {1, 2}, false, "player_smb1_luigi_fire");
    Check(luigi.entered && luigi.ram == std::vector<int>{1, 1, 2, 0},
          "SMB1 as fiery Luigi: $0753 and $0EC2 Luigi's, $0756 fire, $0754 big");
    Check(luigi.result == ForeignResult::Cleared && backIs(luigi, 0, 1, 2), "cleared: SMB1 Luigi comes back with his fire");
    const PlayerRun dead = smbRun(0x02, {1, 1}, true, "");
    Check(dead.result == ForeignResult::Died && backIs(dead, 0, 1, 0), "a death: SMB1 Luigi comes back small");
    const PlayerRun ll = smbRun(0x04, {1, 1}, false, "player_smbll_luigi_big");
    Check(ll.entered && ll.ram == std::vector<int>{1, 1, 1, 0} && backIs(ll, 1, 1, 1),
          "The Lost Levels as big Luigi (his own jump), cleared: he comes back big");

    // SMB2U as Peach: $8F in its own numbering (1).
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        bool entered = false;
        uint8_t set = 0xFF;
        if (r.Boot(FreshDir("smas_randomizer_check_players_2u")) && EnterSmb3Panel(r, 0x2, 0x04)) {
            for (int f = 0; f < 60; ++f) r.Frame(0);
            Games::ForeignStart start{0, 0, 4};
            start.player = {3, 0};
            const int before = r.smb2LevelFrames;
            r.cart->BeginDetour(0x06, start);
            for (int f = 0; f < 1200 && !entered; ++f) {
                r.Frame(0);
                entered = r.smb2LevelFrames >= before + 30;
            }
            set = r.bus.Read8(0x7E0000u | Games::SMB2U::Ram::Player_CharacterGFXSet);
            r.Shot("player_smb2_peach");
            r.bus.Write8(0x7E0000u | Games::SMB2U::Ram::Level_ExitLevelAction, 0x03);
            for (int f = 0; f < 300 && r.cart->InDetour(); ++f) r.Frame(0);
        }
        const auto back = r.cart ? r.cart->TakeDetourPlayer() : std::nullopt;
        Check(entered && set == 0x01 && back && back->game == 2 && back->player.character == 3,
              "SMB2 as Peach: character set 1 (SMB2's own numbering), and Peach comes back");
    }

    // SMB3 as Luigi with the leaf, from SMB1's 1-1.
    auto smb3Run = [](Games::ForeignPlayer player, uint8_t died, const std::string& shot) {
        PlayerRun g;
        namespace Ram = Games::SMB3::Ram;
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        if (!r.Boot(FreshDir("smas_randomizer_check_players_3"))) return g;
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
        for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        WaitInLevel(r, 1200);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        const int before = r.smb3LevelFrames;
        Games::ForeignStart start{0, 0, 4, 0x0204};
        start.player = player;
        r.cart->BeginDetour(0x08, start);
        for (int f = 0; f < 1200 && !g.entered; ++f) {
            r.Frame(0);
            g.entered = r.smb3LevelFrames >= before + 30;
        }
        if (!g.entered) return g;
        g.ram = {r.bus.Read8(0x7E0000u | Ram::Level_Player_CurrentCharacter), r.bus.Read8(0x7E0000u | Ram::Level_Player_CurrentPowerUp),
                 r.bus.Read8(0x7E0000u | Ram::Level_Player_LuigisLives)};
        if (!shot.empty()) r.Shot(shot);
        r.bus.Write8(0x7E0713, died);
        r.bus.Write8(0x7E0014, 0x01);
        for (int f = 0; f < 300 && r.cart->InDetour(); ++f) r.Frame(0);
        g.result = r.cart->TakeDetourResult();
        g.back = r.cart->TakeDetourPlayer();
        return g;
    };
    const PlayerRun leaf = smb3Run({1, 3}, 0x00, "player_smb3_luigi_leaf");
    Check(leaf.entered && leaf.ram == std::vector<int>{1, 3, 4} && leaf.result == ForeignResult::Cleared &&
              backIs(leaf, 3, 1, 3),
          "SMB3 as Luigi with the leaf ($0726 1, $BB 3, his own lives), cleared: the leaf comes back");
    const PlayerRun lost = smb3Run({1, 3}, 0x01, "");
    Check(lost.result == ForeignResult::Died && backIs(lost, 3, 1, 0), "a death in SMB3: Luigi comes back small");

    // A host's detour asks the app who plays: SMB3's 1-1 panel holding SMB1
    // 1-1, the source naming fiery Luigi for that slot.
    {
        const auto levels = Randomizer::Levels(3);
        Randomizer::Record rec;
        rec.game = 3;
        rec.levelMap.resize(levels.size());
        for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
        const size_t slot = LevelIndexById(3, 0x0204);
        rec.levelMap[slot] = Randomizer::ForeignContent(0, 0);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.Boot(FreshDir("smas_randomizer_check_players_host"));
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, rec);
        int askedHost = -1, askedSlot = -1, askedGuest = -1;
        r.cart->SetForeignPlayerSource([&](uint8_t host, uint16_t s, uint8_t guest) {
            askedHost = host;
            askedSlot = s;
            askedGuest = guest;
            return Games::ForeignPlayer{1, 2};
        });
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
        for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        bool onMap = false;
        for (int f = 0; f < 600 && !onMap; ++f) {
            r.Frame(0);
            onMap = w8(Games::SMB3::Ram::Overworld_CurrentProcess) == 0x0D;
        }
        r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_XPosLo, 0x40);
        r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_XPosHi, 0x00);
        r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_YPosLo, 0x20);
        r.Frame(0);
        for (int f = 0; f < 900 && !r.cart->InDetour(); ++f) r.Frame(f < 4 ? Input::kA : 0);
        bool entered = false;
        for (int f = 0; f < 600 && !entered; ++f) {
            r.Frame(0);
            entered = Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03;
        }
        Check(onMap && entered && askedHost == 3 && askedSlot == static_cast<int>(slot) && askedGuest == 0 &&
                  Wram(r, 0x0753) == 1 && Wram(r, 0x0756) == 2,
              "SMB3's panel holding SMB1 1-1 asks the app who plays its slot (SMB3, slot " + std::to_string(slot) +
                  ", SMB1), and SMB1 starts as the answer: fiery Luigi");
    }
}

// R4 unit 6c: a game's own levels played by the slot's character, with his
// profile's power-up, handed over between characters.
void CheckHostCharacters() {
    std::printf("\n-- R4 unit 6: a game's own levels as the slot's character, profiles handed over --\n");
    using Randomizer::Character;
    // Into the first level of `game` (0 SMB1, 1 SMBLL) on file A with `rec`.
    auto launch = [](Rig& r, uint8_t gameX2) {
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(gameX2, 0x00, 0x00);
        for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        return WaitInLevel(r, 1200);
    };
    auto recordFor = [](uint8_t game, const Randomizer::GameSettings& options, uint64_t seed) {
        return Randomizer::GenerateRun(Randomizer::SeedSettings(static_cast<uint8_t>(1u << game), false, options, 0), seed)[0];
    };

    // Always SMB1 Luigi, whose profile holds a fire flower.
    for (uint8_t game : {uint8_t{0}, uint8_t{1}}) {
        Randomizer::GameSettings as;
        // (Each game's own Luigi: another game's would be a guest player, R6.4.)
        as.playAs = 1 + static_cast<uint8_t>(game == 0 ? Character::Smb1Luigi : Character::SmbllLuigi);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.Boot(FreshDir("smas_randomizer_check_host_chars"));
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, recordFor(game, as, 3));
        r.save->Records().SetPowerUp(0, game == 0 ? Character::Smb1Luigi : Character::SmbllLuigi, 2);
        const bool in = launch(r, static_cast<uint8_t>(game == 0 ? 0x02 : 0x04));
        for (int f = 0; f < 30; ++f) r.Frame(0);
        r.Shot(game == 0 ? "host_smb1_luigi" : "host_smbll_luigi");
        Check(in && Wram(r, 0x0753) == 1 && Wram(r, 0x0EC2) == 1 && Wram(r, 0x0756) == 2 && Wram(r, 0x0754) == 0,
              std::string(game == 0 ? "SMB1" : "The Lost Levels") +
                  ", always Luigi: 1-1 starts as Luigi with his profile's fire flower");
    }

    // SMB2, always Peach: the select picks her at once.
    {
        Randomizer::GameSettings as;
        as.playAs = 1 + static_cast<uint8_t>(Character::Smb2Peach);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.Boot(FreshDir("smas_randomizer_check_host_peach"));
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, recordFor(2, as, 3));
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        // Start through the title only: the select must not wait for a press.
        int f = 0;
        for (; f < 3000 && r.smb2LevelFrames < 30; ++f) r.Frame(f < 900 && (f % 40) < 3 ? Input::kStart : 0);
        r.Shot("host_smb2_peach");
        Check(r.smb2LevelFrames >= 30 && r.bus.Read8(0x7E0000u | Games::SMB2U::Ram::Player_CharacterGFXSet) == 0x01,
              "SMB2, always Peach: the character select picks Peach by itself, and 1-1 is hers (" + std::to_string(f) +
                  " frames)");
    }

    // SMB3, always Luigi: Mario plays the map; 1-1 is Luigi's looks and his
    // leaf over player 1's data, and Mario has his own power-up back after.
    {
        namespace Ram = Games::SMB3::Ram;
        Randomizer::GameSettings as;
        as.playAs = 1 + static_cast<uint8_t>(Character::Smb3Luigi);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.Boot(FreshDir("smas_randomizer_check_host_smb3"));
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, recordFor(3, as, 3));
        r.save->Records().SetPowerUp(0, Character::Smb3Mario, 1);
        r.save->Records().SetPowerUp(0, Character::Smb3Luigi, 3);
        const bool in = EnterSmb3OneOne(r);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        const uint8_t character = r.bus.Read8(0x7E0000u | Ram::Level_Player_CurrentCharacter);
        const uint8_t powerUp = r.bus.Read8(0x7E0000u | Ram::Level_Player_CurrentPowerUp);
        const bool looks = r.cart->Smb3().DebugLookCharacter() == 1;
        r.Shot("host_smb3_luigi");
        r.bus.Write8(0x7E0713, 0x00);
        r.bus.Write8(0x7E0014, 0x01); // the level's end: cleared
        bool onMap = false;
        for (int f = 0; f < 900 && !onMap; ++f) {
            r.Frame(0);
            onMap = r.bus.Read8(0x7E0000u | Ram::Overworld_CurrentProcess) == 0x0D;
        }
        Check(in && character == 0 && powerUp == 3 && looks,
              "SMB3, always Luigi: 1-1 is Luigi's looks with his profile's leaf, player 1's data under it ($0726 " +
                  std::to_string(character) + ", $BB " + std::to_string(powerUp) + ")");
        Check(onMap && r.bus.Read8(0x7E0747) == 1 && r.save->Records().PowerUp(0, Character::Smb3Luigi) == 3 &&
                  r.save->Records().PowerUp(0, Character::Smb3Mario) == 1 && r.cart->Smb3().DebugLookCharacter() == 0,
              "back on the map: Mario's own power-up (big) in $0747, Luigi's leaf in his profile, the looks Mario's");
    }

    // The Mario randomizer in SMB1: slot 1-1 Mario's, 1-2 Luigi's. Mario (big)
    // clears 1-1; 1-2 starts as Luigi (fire), Mario's power-up handed to his
    // profile; leaving the game hands Luigi's over.
    Randomizer::GameSettings rnd;
    rnd.randomCharacter = true;
    uint64_t seed = 0;
    Randomizer::Record rec;
    for (uint64_t s = 1; s < 200 && seed == 0; ++s) {
        rec = recordFor(0, rnd, s);
        if (rec.characterMap.size() == 32 && rec.characterMap[0] == static_cast<uint8_t>(Character::Smb1Mario) &&
            rec.characterMap[1] == static_cast<uint8_t>(Character::Smb1Luigi)) {
            seed = s;
        }
    }
    auto heap = std::make_unique<Rig>();
    Rig& r = *heap;
    r.Boot(FreshDir("smas_randomizer_check_host_rnd"));
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.save->Records().SetPowerUp(0, Character::Smb1Mario, 1);
    r.save->Records().SetPowerUp(0, Character::Smb1Luigi, 2);
    const bool in = seed != 0 && launch(r, 0x02);
    const bool mario = in && Wram(r, 0x0753) == 0 && Wram(r, 0x0756) == 1;
    for (int f = 0; f < 30; ++f) r.Frame(0);
    r.bus.Write8(0x7E000F, 0x05); // the flagpole walk's end
    r.bus.Write8(0x7E0746, 0x05);
    bool luigi = false;
    for (int f = 0; f < 900 && !luigi; ++f) {
        r.Frame(0);
        luigi = Wram(r, 0x0753) == 1 && Wram(r, 0x0770) == 0x01;
    }
    WaitInLevel(r, 1200);
    const bool handed = !r.profileReports.empty() && r.profileReports.front().game == 0 &&
                        r.profileReports.front().player.character == 0 && r.profileReports.front().player.powerUp == 1;
    Check(mario && luigi && Wram(r, 0x0756) == 2 && handed,
          "the Mario randomizer, seed " + std::to_string(seed) +
              ": big Mario plays slot 1-1, then 1-2 starts as Luigi with his fire flower, Mario's power-up handed to his "
              "profile");
    r.bus.Write8(0x7E0756, 0x01); // Luigi takes a hit
    r.bus.Write8(0x7E0ED6, 0x80); // and quits (the X/Y quit)
    for (int f = 0; f < 200 && r.cart->ActiveGameX2() != 0; ++f) r.Frame((f % 20) < 2 ? Input::kY : 0);
    Check(r.cart->ActiveGameX2() == 0 && r.save->Records().PowerUp(0, Character::Smb1Luigi) == 1 &&
              r.save->Records().PowerUp(0, Character::Smb1Mario) == 1,
          "leaving SMB1 hands Luigi's power-up (big now) to his profile; Mario's stays big");
}

// --- R6: guest players ------------------------------------------------------

// The R6.0 scripts. Ground: walk, a walking jump, a run into P-speed, a
// running jump, a hop, then let go. Flight (the raccoon): run into P-speed,
// jump, and flap every eight frames -- up past the top of SMB1's screen.
uint16_t GuestPlayerScript(bool flight, int f) {
    uint16_t pad = 0;
    if (!flight) {
        if (f >= 5 && f < 200) pad |= Input::kRight;
        if (f >= 60 && f < 200) pad |= Input::kY;
        if ((f >= 20 && f < 40) || (f >= 120 && f < 140) || (f >= 160 && f < 164)) pad |= Input::kA;
    } else {
        if (f >= 5 && f < 230) pad |= Input::kRight | Input::kY;
        if (f >= 100 && f < 230 && (f % 8) < 4) pad |= Input::kA;
    }
    return pad;
}
constexpr int kGuestPlayerFrames = 240;

// One frame of the player: position from the start, speeds, in the air, pose.
struct PlayerSample {
    int dx = 0, dy = 0, xSpeed = 0, ySpeed = 0, inAir = 0, pose = 0;
    bool operator==(const PlayerSample&) const = default;
};

// SMB1 1-1 made flat ground: the Map16 buffer's rows above the ground
// cleared, and no enemies.
void FlattenSmb1(Rig& r) {
    for (uint32_t page = 0; page < 2; ++page) {
        for (uint32_t i = 0; i < 11 * 16; ++i) r.bus.Write8(0x7E0500 + page * 0xD0 + i, 0x00);
    }
    for (uint32_t slot = 0; slot < 9; ++slot) r.bus.Write8(0x7E0010 + slot, 0x00);
}

// The state a run carries in from before the script, which the script's
// trajectory depends on but which is only history: the X and Y speed
// fractions ($074E, $0760), the acceleration's carry phase ($055C) and the
// walk animation's counters. The native run takes the guest's.
constexpr uint16_t kPlayerHistory[] = {0x074E, 0x0760, 0x055C, 0x0574, 0x057F, 0x00BA};

// R6.3's matrix: a guest's run of GuestPlayerScript on a host's flattened
// ground (`flatten` before every frame; `lead` 1 on SMB3, which polls the pad
// in its VBlank) against his own game's native run of the same script.
struct FlatRun {
    int same = 0;
    size_t total = 0;
    std::string diff;
    bool Ok() const { return total > 0 && same == static_cast<int>(total); }
};
FlatRun GuestFlatRun(Rig& r, Games::Guest::PlayerEngine* g, Randomizer::Character who, uint8_t powerUp, const std::function<void()>& flatten,
                     int lead);
// Hurt, by his own game's rules: a power-up lost, or (SMB2's characters,
// whose hearts are not their power-up) blinking.
bool GuestHurtSince(Games::Guest::PlayerEngine* g, uint8_t powerUp) { return g->PowerUp() < powerUp || g->State().invulnerable; }

// SMB3's own run of a script on flat ground: 1-1 with every row above the
// player's feet emptied and the rest solid, as the guest's band has it (tile
// 0 and SMB3's first wall tile), and no sprites.
std::vector<PlayerSample> NativeSmb3Run(bool flight, uint8_t powerUp, uint8_t frameCounter, const std::vector<uint8_t>& history) {
    namespace Ram = Games::SMB3::Ram;
    std::vector<PlayerSample> out;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_guest_player_native")) || !EnterSmb3OneOne(r)) return out;
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    for (int f = 0; f < 60; ++f) r.Frame(0);
    r.bus.Write8(0x7E0000u | Ram::Level_Player_CurrentPowerUp, powerUp);
    r.bus.Write8(0x7E0747, powerUp);
    const int feetRow = (((w8(Ram::Level_Player_YPosHi) << 8) | w8(Ram::Level_Player_YPosLo)) + 0x20) >> 4;
    const uint8_t solid = w8(Ram::Global_Map16WallTileAttributeTable);
    auto flatten = [&] {
        for (uint32_t screen = 0; screen < 4; ++screen) {
            const uint32_t base = r.bus.Read8(0x218200 + screen * 2) | (r.bus.Read8(0x218201 + screen * 2) << 8);
            const uint32_t flags = r.bus.Read8(0x21821E + screen * 2) | (r.bus.Read8(0x21821F + screen * 2) << 8);
            for (int row = 0; row < 27; ++row) {
                const uint32_t rowBase = (row >= 16 ? 0x100u : 0u) + ((static_cast<uint32_t>(row) * 16) & 0xF0);
                for (uint32_t c = 0; c < 16; ++c) {
                    r.bus.Write8(0x7E0000u | ((base + rowBase + c) & 0xFFFF), row < feetRow ? 0x00 : solid);
                    r.bus.Write8(0x7E0000u | ((flags + rowBase + c) & 0xFFFF), 0x00);
                }
            }
        }
        for (uint32_t slot = 0; slot < 8; ++slot) r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + slot), 0x00);
    };
    for (int f = 0; f < 30; ++f) {
        flatten();
        r.Frame(0);
    }
    const int x0 = (w8(Ram::Level_Player_XPosHi) << 8) | w8(Ram::Level_Player_XPosLo);
    const int y0 = static_cast<int16_t>((w8(Ram::Level_Player_YPosHi) << 8) | w8(Ram::Level_Player_YPosLo));
    r.bus.Write8(0x7E0000u | Ram::Global_FrameCounter, frameCounter);
    for (size_t i = 0; i < history.size(); ++i) r.bus.Write8(0x7E0000u | kPlayerHistory[i], history[i]);
    // SMB3 polls the pad in its VBlank, after the main code: a frame's main
    // code acts on the pad handed to the frame before.
    for (int f = 0; f < kGuestPlayerFrames; ++f) {
        flatten();
        r.Frame(GuestPlayerScript(flight, f + 1));
        PlayerSample s;
        s.dx = ((w8(Ram::Level_Player_XPosHi) << 8) | w8(Ram::Level_Player_XPosLo)) - x0;
        s.dy = static_cast<int16_t>((w8(Ram::Level_Player_YPosHi) << 8) | w8(Ram::Level_Player_YPosLo)) - y0;
        s.xSpeed = static_cast<int8_t>(w8(Ram::Level_Player_XSpeed));
        s.ySpeed = static_cast<int8_t>(w8(Ram::Level_Player_YSpeed));
        s.inAir = w8(0xA6);
        s.pose = w8(Ram::Level_Player_CurrentPose);
        out.push_back(s);
    }
    return out;
}

// The guest player R6's contact and transition checks run with: SMB3 Mario,
// and at R6.3 the other characters too. What they look at that is his own
// game's (a pose, climbing, swimming) is read through these.
Randomizer::Character g_guestWho = Randomizer::Character::Smb3Mario;
bool GuestIsSmb3() { return Randomizer::CharacterGame(g_guestWho) == 3; }
bool GuestIsSmb2() { return Randomizer::CharacterGame(g_guestWho) == 2; }
Games::Guest::PlayerEngine* GuestOf(Rig& r) {
    return r.cart->DebugGuestDirector().PlayerFor(Randomizer::CharacterGame(g_guestWho), Randomizer::CharacterIndex(g_guestWho));
}
uint8_t GuestPose(Games::Guest::PlayerEngine* g) {
    if (GuestIsSmb2()) return g->DebugPeek(0x7E00C7); // Player_BasePose
    return g->DebugPeek(GuestIsSmb3() ? 0x7E0000u | Games::SMB3::Ram::Level_Player_CurrentPose : 0x7E06D5);
}
// His climbing pose: SMB3's CODE_23CECA table, or SMB1's DATA_03F62E frame 5.
uint8_t GuestClimbPose(Rig& r, Games::Guest::PlayerEngine* g) {
    if (GuestIsSmb2()) return 0x0A; // SMB2U's climbing pose
    return GuestIsSmb3() ? r.bus.Read8(0x21E9DE + g->PowerUp()) : (g->PowerUp() != 0 ? 0x40 : 0xA0); // (size 1, small, is the +8 half)
}
bool GuestClimbing(Games::Guest::PlayerEngine* g) {
    if (GuestIsSmb2()) return g->DebugPeek(0x7E0050) == 0x01; // SMB2U's state 1
    return GuestIsSmb3() ? g->DebugPeek(0x7E0000u | Games::SMB3::Ram::Level_Player_IsClimbingFlag) != 0
                         : g->DebugPeek(0x7E0028) == 0x03; // SMB1's vine physics
}
bool GuestSwimming(Games::Guest::PlayerEngine* g) {
    return GuestIsSmb3() ? g->DebugPeek(0x7E0000u | Games::SMB3::Ram::Level_Player_IsSwimmingFlag) != 0
                         : g->DebugPeek(0x7E0704) != 0 && g->DebugPeek(0x7E0028) != 0x00; // SMB1's underwater flag, off the ground
}

// SMB1 ($02) or The Lost Levels ($04) at a level, with SMB3 Mario as its
// guest player, in control.
bool EnterAsSmb3(Rig& r, uint8_t gameX2, Randomizer::Character who, uint8_t powerUp, const char* dir, uint8_t world = 0,
                 uint8_t level = 0) {
    (gameX2 == 0x04 ? r.smbllGuestPlayer : r.smb1GuestPlayer) = static_cast<int8_t>(who);
    (gameX2 == 0x04 ? r.smbllGuestPowerUp : r.smb1GuestPowerUp) = powerUp;
    if (!r.Boot(FreshDir(dir))) return false;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(gameX2, world, level);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    if (!WaitInLevel(r, 1200)) return false;
    r.Frame(0); // the level's first frame: off the preview and onto its start
    return true;
}
bool EnterAsSmb3Mario(Rig& r, uint8_t gameX2, uint8_t powerUp, const char* dir, uint8_t world = 0, uint8_t level = 0) {
    return EnterAsSmb3(r, gameX2, g_guestWho, powerUp, dir, world, level);
}

// SMB1 in 1-1 with SMB3 Mario as its guest player, in control.
bool EnterSmb1AsSmb3Mario(Rig& r, uint8_t powerUp, const char* dir) {
    r.smb1GuestPlayer = static_cast<int8_t>(g_guestWho);
    r.smb1GuestPowerUp = powerUp;
    if (!r.Boot(FreshDir(dir))) return false;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    if (!WaitInLevel(r, 1200)) return false;
    r.Frame(0); // the level's first frame: off the preview and onto its start
    return true;
}

void CheckGuestPlayer() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- R6.0: SMB3 Mario plays SMB1's 1-1 as himself --\n");
    struct Case {
        bool flight;
        uint8_t powerUp;
        const char* name;
    };
    for (const Case c : {Case{false, 0, "small"}, Case{false, 1, "big"}, Case{false, 3, "raccoon"}, Case{true, 3, "raccoon, flying"}}) {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, c.powerUp, "smas_randomizer_check_guest_player")) {
            Check(false, "SMB1 1-1 with a guest player");
            return;
        }
        auto* g = r.cart->DebugGuestDirector().PlayerFor(3);
        for (int f = 0; f < 30; ++f) {
            FlattenSmb1(r);
            r.Frame(0);
        }
        const auto start = g->State();
        std::vector<uint8_t> history;
        for (uint16_t a : kPlayerHistory) history.push_back(g->DebugPeek(0x7E0000u | a));
        const bool standing = start.y == 0xB0 && Wram(r, 0xBB) == 0x01 && Wram(r, 0x0237) == 0xB0 && start.onGround;
        std::vector<PlayerSample> guest;
        int drawn = 0, proxyMatches = 0, aboveFrames = 0, wrapped = 0;
        const int camera0 = (Wram(r, 0x071A) << 8) | Wram(r, 0x071C);
        for (int f = 0; f < kGuestPlayerFrames; ++f) {
            FlattenSmb1(r);
            r.Frame(GuestPlayerScript(c.flight, f));
            const auto s = g->State();
            guest.push_back({s.x - start.x, s.y - start.y, s.xSpeed, s.ySpeed, g->DebugPeek(0xA6),
                             g->DebugPeek(Ram::Level_Player_CurrentPose)});
            // Above SMB1's screen his proxy is above it too ($BB 0), never
            // wrapped round to the bottom; shown while any of him is on it.
            const bool above = s.y < 0;
            aboveFrames += above;
            wrapped += above && Wram(r, 0xBB) != 0x00;
            drawn += !r.ppu.GuestObjs().empty() || s.y < -32;
            proxyMatches += ((Wram(r, 0x78) << 8) | Wram(r, 0x219)) == s.x && (Wram(r, 0xBB) - 1) * 256 + Wram(r, 0x0237) == s.y;
            if (f == 30 && c.powerUp == 3 && !c.flight) r.Shot("guest_player_smb3_raccoon_in_smb1");
            if (f == 130 && c.powerUp == 1) r.Shot("guest_player_smb3_big_in_smb1_jump");
            if (c.flight && s.y > -24 && s.y < 0) r.Shot("guest_player_smb3_flying_in_smb1");
        }
        const int cameraMoved = ((Wram(r, 0x071A) << 8) | Wram(r, 0x071C)) - camera0;
        const std::vector<PlayerSample> native = NativeSmb3Run(c.flight, c.powerUp, start.frame, history);
        int same = 0, firstDiff = -1;
        for (size_t i = 0; i < guest.size() && i < native.size(); ++i) {
            if (guest[i] == native[i]) {
                ++same;
            } else if (firstDiff < 0) {
                firstDiff = static_cast<int>(i);
            }
        }
        int top = 0;
        for (const auto& p : guest) top = std::min(top, p.dy);
        char what[300];
        std::snprintf(what, sizeof what, "%s: he stands where SMB1's Mario stands ($B0), and is drawn (%d/%d frames)", c.name, drawn,
                      kGuestPlayerFrames);
        Check(standing && drawn == kGuestPlayerFrames, what);
        std::snprintf(what, sizeof what, "%s: SMB1's player follows him every frame (%d/%d), and SMB1's camera scrolls with him (%d px)", c.name,
                      proxyMatches, kGuestPlayerFrames, cameraMoved);
        Check(proxyMatches == kGuestPlayerFrames && cameraMoved > 0x100, what);
        std::snprintf(what, sizeof what,
                      "%s: his trajectory on SMB1's flat ground is SMB3's own, frame for frame (%d/%zu identical, %d px run, %d px high)",
                      c.name, same, native.size(), guest.empty() ? 0 : guest.back().dx, -top);
        Check(!native.empty() && same == static_cast<int>(native.size()) && top < -32, what);
        if (c.flight) {
            std::snprintf(what, sizeof what,
                          "flying: above SMB1's screen for %d frames, its proxy above it too, never wrapped to the bottom (%d frames wrapped)",
                          aboveFrames, wrapped);
            Check(aboveFrames > 10 && wrapped == 0, what);
        }
        if (firstDiff >= 0) {
            for (int i = std::max(0, firstDiff - 2); i < std::min<int>(firstDiff + 6, static_cast<int>(guest.size())); ++i) {
                const auto& x = guest[static_cast<size_t>(i)];
                const auto& y = native[static_cast<size_t>(i)];
                std::printf("      f%3d guest dx=%4d dy=%4d xs=%3d ys=%4d air=%d pose=%02X | native dx=%4d dy=%4d xs=%3d ys=%4d air=%d pose=%02X\n", i,
                            x.dx, x.dy, x.xSpeed, x.ySpeed, x.inAir, x.pose, y.dx, y.dy, y.xSpeed, y.ySpeed, y.inAir, y.pose);
            }
        }
    }
    // A pit: 1-1's first, walked into (no enemies and no pipes: nothing else
    // to die of).
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_player_pit")) {
            Check(false, "SMB1 1-1 with a guest player");
            return;
        }
        auto* g = r.cart->DebugGuestDirector().PlayerFor(3);
        const uint8_t lives = Wram(r, 0x075A);
        bool fell = false, restarted = false, hidden = false;
        int maxX = 0;
        for (int f = 0; f < 1500 && !restarted; ++f) {
            FlattenSmb1(r);
            r.Frame(Input::kRight | Input::kY);
            maxX = std::max(maxX, g->State().x);
            if (!fell && Wram(r, 0xBB) >= 2 && Wram(r, 0xBB) < 0x80) {
                fell = true;
                for (int k = 0; k < 3; ++k) r.Frame(0);
                hidden = r.ppu.GuestObjs().empty();
            }
            restarted = fell && Wram(r, 0x075A) != lives;
        }
        char what[300];
        std::snprintf(what, sizeof what, "walking on (to x %d), he falls into 1-1's pit: hidden, small again (%d), and SMB1 takes a life (%d -> %d)",
                      maxX, g->PowerUp(), lives, Wram(r, 0x075A));
        Check(fell && hidden && restarted && g->PowerUp() == 0, what);
        bool reported = false;
        for (const auto& rep : r.profileReports) reported = reported || (rep.game == 3 && rep.player.character == 0 && rep.player.powerUp == 0);
        Check(reported, "his profile hears of it: SMB3 Mario, small (TakeProfileReports)");
        // The restarted 1-1: he is back, standing at SMB1's start, as small Mario.
        bool back = false;
        for (int f = 0; f < 600 && !back; ++f) {
            r.Frame(0);
            back = Wram(r, 0x000F) == 0x08 && !r.ppu.GuestObjs().empty() && g->State().onGround && g->State().y == 0xB0;
        }
        Check(back, "the restarted level: he is back on SMB1's ground, drawn");
    }
    // The cartridge's own player without the option: nothing of this runs.
    {
        Rig r;
        bool ok = r.Boot(FreshDir("smas_randomizer_check_guest_player_off"));
        if (ok) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            ok = WaitInLevel(r, 1200);
            for (int f = 0; f < 120 && ok; ++f) {
                r.Frame(Input::kRight);
                ok = r.ppu.GuestObjs().empty();
            }
        }
        Check(ok, "without the option SMB1's own Mario plays, and no guest object is drawn");
    }
}

// R6.1: SMB3 Mario touching SMB1's level and enemies.
Games::Guest::PlayerHostView Smb1CameraView(Rig& r) {
    Games::Guest::PlayerHostView v;
    v.cameraX = (Wram(r, 0x071A) << 8) | Wram(r, 0x071C);
    return v;
}
int Smb1SlotX(Rig& r, int slot) { return (Wram(r, 0x0078 + 1 + slot) << 8) | Wram(r, 0x0219 + 1 + slot); }

// Walk him (holding Right, then letting go) until his X reaches `x`.
bool WalkGuestTo(Rig& r, Games::Guest::PlayerEngine* g, int x, bool clearEnemies) {
    for (int f = 0; f < 900; ++f) {
        if (clearEnemies) {
            for (uint32_t slot = 0; slot < 9; ++slot) r.bus.Write8(0x7E0010 + slot, 0x00);
        }
        const auto s = g->State();
        if (s.x >= x && s.xSpeed == 0 && s.onGround) return true;
        r.Frame(s.x < x ? Input::kRight : 0);
    }
    return false;
}

void CheckGuestPlayerContact() {
    std::printf("\n-- R6.1: SMB3 Mario touching SMB1's enemies, blocks and items --\n");
    char what[300];
    // A stomp: dropped onto 1-1's first Goomba.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 0, "smas_randomizer_check_guest_contact")) {
            Check(false, "SMB1 1-1 with a guest player");
            return;
        }
        auto* g = GuestOf(r);
        bool near = false;
        int slot = -1;
        for (int f = 0; f < 600 && !near; ++f) {
            r.Frame(g->State().x < 0xC0 ? Input::kRight : 0); // SMB1 spawns as its camera moves
            for (int k = 0; k < 6; ++k) {
                // Clear of 1-1's block rows ($100-$10F, $140-$18F) above it.
                if (Wram(r, 0x0010 + k) != 0 && Wram(r, 0x001C + k) == 0x06 && Smb1SlotX(r, k) <= 0x128) {
                    near = true;
                    slot = k;
                }
            }
        }
        bool stomped = false, bounced = false, hurt = false;
        if (near) {
            g->Place(Smb1SlotX(r, slot) - 0x06, 0x80, true, Smb1CameraView(r));
            for (int f = 0; f < 90 && !bounced; ++f) {
                r.Frame(0);
                stomped = stomped || Wram(r, 0x0029 + slot) == 0x04;
                bounced = stomped && g->State().ySpeed <= -0x30;
                hurt = hurt || Wram(r, 0x000F) != 0x08 || g->State().invulnerable;
            }
        }
        std::snprintf(what, sizeof what, "dropped onto SMB1's Goomba he squashes it (SMB1's own stomp) and bounces his own way (Y speed $C0), unhurt");
        Check(near && stomped && bounced && !hurt, what);
    }
    // Hurt while big: a power level down by SMB3's rules, blinking; hurt
    // while small: SMB1's death.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_contact_hurt")) return;
        auto* g = GuestOf(r);
        const uint8_t lives = Wram(r, 0x075A);
        bool shrank = false, blinked = false, stillPlaying = false;
        for (int f = 0; f < 900 && !shrank; ++f) {
            // Walk right until a Goomba is near, then wait for it.
            bool close = false;
            for (int k = 0; k < 6; ++k) {
                close = close || (Wram(r, 0x0010 + k) != 0 && Smb1SlotX(r, k) - g->State().x < 0x50);
            }
            r.Frame(close ? 0 : Input::kRight);
            shrank = g->PowerUp() == 0;
        }
        for (int f = 0; f < 30 && shrank; ++f) {
            r.Frame(0);
            blinked = blinked || g->State().invulnerable;
            stillPlaying = Wram(r, 0x000F) == 0x08;
        }
        std::snprintf(what, sizeof what, "big, SMB1's Goomba walks into him: small by SMB3's own damage (power-up %d), blinking, still playing", g->PowerUp());
        Check(shrank && blinked && stillPlaying, what);
        // Wait out the blinking, then stand in the same Goomba's way again.
        for (int f = 0; f < 300 && g->State().invulnerable; ++f) r.Frame(0);
        for (int k = 0; k < 6; ++k) {
            if (Wram(r, 0x0010 + k) != 0 && Wram(r, 0x001C + k) == 0x06 && Wram(r, 0x0029 + k) == 0x00) {
                g->Place(Smb1SlotX(r, k) - 0x30, 0xB0, true, Smb1CameraView(r));
                break;
            }
        }
        bool died = false, lifeLost = false;
        for (int f = 0; f < 1500 && !lifeLost; ++f) {
            r.Frame(0);
            died = died || Wram(r, 0x000F) == 0x0B;
            lifeLost = died && Wram(r, 0x075A) != lives;
        }
        std::snprintf(what, sizeof what, "small, the next one kills him: SMB1's death (state $0B) and a life lost (%d -> %d)", lives,
                      Wram(r, 0x075A));
        Check(died && lifeLost, what);
    }
    // A loose coin in his way: SMB1's own coin routine collects it.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 0, "smas_randomizer_check_guest_contact_coin")) return;
        auto* g = GuestOf(r);
        const uint8_t coins = Wram(r, 0x075E);
        // Column 5 of the first page, the row his small body is in ($C0).
        constexpr uint16_t kCell = 0x0500 + ((0xC0 - 0x20) & 0xF0) + 0x05;
        r.bus.Write8(0x7E0000u | kCell, 0xE9);
        for (int f = 0; f < 120 && g->State().x < 0x70; ++f) r.Frame(Input::kRight);
        std::snprintf(what, sizeof what, "walking through a coin in SMB1's level collects it SMB1's way (%d -> %d coins, the tile erased: %s)",
                      coins, Wram(r, 0x075E), Wram(r, kCell) == 0 ? "yes" : "no");
        Check(Wram(r, 0x075E) == coins + 1 && Wram(r, kCell) == 0, what);
    }
    // Blocks: 1-1's first ? block (a coin), then the one holding the
    // mushroom, which he collects and grows by.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 0, "smas_randomizer_check_guest_contact_blocks")) return;
        auto* g = GuestOf(r);
        const uint8_t coins = Wram(r, 0x075E);
        bool walked = WalkGuestTo(r, g, 0xE0, true);
        g->Place(0x100, 0xB0, true, Smb1CameraView(r)); // under the block
        r.Frame(0); // he lands (a Place is in the air)
        int bumps = 0;
        for (int f = 0; f < 60; ++f) {
            for (uint32_t slot = 0; slot < 9; ++slot) r.bus.Write8(0x7E0010 + slot, 0x00);
            r.Frame(f < 20 ? Input::kA : 0);
            bumps += static_cast<int>(g->State().bumped.size());
        }
        std::snprintf(what, sizeof what, "his head bumps SMB1's coin ? block: SMB1 bumps it and pays the coin (%d -> %d coins)", coins,
                      Wram(r, 0x075E));
        Check(walked && bumps > 0 && Wram(r, 0x075E) == coins + 1, what);
        r.Shot("guest_player_bumped_coin_block");
        walked = WalkGuestTo(r, g, 0x120, true);
        g->Place(0x150, 0xB0, true, Smb1CameraView(r)); // under 1-1's mushroom block
        r.Frame(0); // he lands (a Place is in the air)
        bool spawned = false, grew = false;
        for (int f = 0; f < 60; ++f) {
            for (uint32_t slot = 0; slot < 9; ++slot) r.bus.Write8(0x7E0010 + slot, 0x00);
            r.Frame(f < 20 ? Input::kA : 0);
            spawned = spawned || (Wram(r, 0x0019) != 0 && Wram(r, 0x0025) == 0x2E);
        }
        // The mushroom slides right and off the blocks: follow it.
        for (int f = 0; f < 600 && spawned && !grew; ++f) {
            for (uint32_t slot = 0; slot < 9; ++slot) r.bus.Write8(0x7E0010 + slot, 0x00);
            const int mx = Smb1SlotX(r, 9);
            r.Frame(mx > g->State().x ? Input::kRight : Input::kLeft);
            grew = g->PowerUp() == 1;
            if (grew) r.Shot("guest_player_grew_from_smb1_mushroom");
        }
        std::snprintf(what, sizeof what, "the mushroom ? block: SMB1's mushroom comes out, he walks into it and grows by SMB3's own collect (power-up %d)",
                      g->PowerUp());
        Check(walked && spawned && grew && Wram(r, 0x000F) == 0x08, what);
    }
}

// R6.1: his attacks against SMB1's enemies. `swipe`: the raccoon's tail
// (Y held for a frame every sixteen); else fire Mario throwing.
void CheckGuestPlayerAttack(uint8_t powerUp, const char* name, const char* shot) {
    Rig r;
    if (!EnterSmb1AsSmb3Mario(r, powerUp, "smas_randomizer_check_guest_attack")) {
        Check(false, "SMB1 1-1 with a guest player");
        return;
    }
    auto* g = GuestOf(r);
    int slot = -1;
    for (int f = 0; f < 600 && slot < 0; ++f) {
        r.Frame(g->State().x < 0xC0 ? Input::kRight : 0);
        for (int k = 0; k < 6; ++k) {
            if (Wram(r, 0x0010 + k) != 0 && Wram(r, 0x001C + k) == 0x06 && Smb1SlotX(r, k) - g->State().x < (powerUp == 3 ? 0x30 : 0x60)) {
                slot = k;
            }
        }
    }
    bool killed = false, hurt = false, attacked = false, shotTaken = false;
    int attackFrames = 0;
    bool smb1Fireball = false; // SMB1's own ($0033/$0034): never, for him
    auto scoreNow = [&] { uint64_t v = 0; for (uint16_t a = 0x07CE; a <= 0x07D3; ++a) v = v * 16 + Wram(r, a); return v; };
    const uint64_t score = scoreNow();
    for (int f = 0; f < 120 && slot >= 0 && !killed; ++f) {
        r.Frame((f % 16) == 0 ? Input::kY : 0);
        attacked = attacked || !g->State().attacks.empty();
        attackFrames += !g->State().attacks.empty();
        if (!shotTaken && attackFrames == 6) {
            r.Shot(shot);
            shotTaken = true;
        }
        killed = (Wram(r, 0x0029 + slot) & 0x20) != 0;
        hurt = hurt || g->PowerUp() != powerUp || Wram(r, 0x000F) != 0x08;
        smb1Fireball = smb1Fireball || Wram(r, 0x0033) != 0 || Wram(r, 0x0034) != 0;
    }
    for (int f = 0; f < 30; ++f) r.Frame(0);
    const uint64_t after = scoreNow();
    char what[300];
    std::snprintf(what, sizeof what, "%s: SMB3's own attack knocks SMB1's Goomba over (SMB1's fireball kill, with its points), and he is unhurt; SMB1 throws none of its own", name);
    Check(slot >= 0 && attacked && killed && !hurt && after != score && !smb1Fireball, what);
}

// R6.2: the guest through SMB1's transitions. An auto-runner: SMB1's
// enemies cleared, Right and Y held, A held for a jump whenever he is on the
// ground with a wall or a gap ahead (SMB1's Map16 buffer read as its player's
// floor and side probes read it) or has stopped moving.
uint8_t Smb1TileAt(Rig& r, int x, int y) {
    if (x < 0 || y < 0x20 || y >= 0xF0) return 0;
    const int page = x >> 8, camPage = Wram(r, 0x071A);
    if (page != camPage && page != camPage + 1) return 0;
    const int column = ((page & 1) << 8 | (x & 0xFF)) >> 4;
    return Wram(r, static_cast<uint16_t>(0x0500 + (column >= 0x10 ? 0xD0 : 0) + (column & 0x0F) + ((y & 0xF0) - 0x20)));
}
bool Smb1Solid(uint8_t tile) {
    static constexpr uint8_t kLandLimit[4] = {0x28, 0x77, 0x8E, 0xFE};
    return tile != 0 && tile != 0xE9 && tile != 0xEA && tile < kLandLimit[tile >> 6];
}
// The Lost Levels' solid tiles (its CODE_0DE656 land limits, its coins $EA/$EB).
bool SmbllSolid(uint8_t tile) {
    static constexpr uint8_t kLandLimit[4] = {0x2D, 0x78, 0x88, 0xFF};
    return tile != 0 && tile != 0xEA && tile != 0xEB && tile < kLandLimit[tile >> 6];
}
struct AutoRunner {
    int jump = 0, stuck = 0, lastX = -1;
    bool lostLevels = false; // The Lost Levels' tiles, not SMB1's
    bool rescue = false;     // lift him out of a pit onto the next ground ahead (the runner's jumps are crude)
    bool Solid(uint8_t tile) const { return lostLevels ? SmbllSolid(tile) : Smb1Solid(tile); }
    uint16_t Pad(Rig& r, Games::Guest::PlayerEngine* g) {
        if (rescue && Wram(r, 0x000F) == 0x08 && stuck > 40 && g->State().onGround) {
            // Over the wall he cannot jump -- below a castle's ceiling ($40), not onto its roof.
            g->Place(g->State().x + 0x18, std::max(0x40, g->State().y - 0x50), true, Smb1CameraView(r));
            stuck = 0;
        }
        if (rescue && Wram(r, 0x000F) == 0x08 && !g->State().onGround && g->State().y > 0xB4 && g->State().y < 0xE0) {
            for (int x = (g->State().x + 0x10) & ~0x0F; x < g->State().x + 0xA0; x += 0x10) {
                if (Solid(Smb1TileAt(r, x, 0xD4)) && Solid(Smb1TileAt(r, x + 0x10, 0xD4)) && !Solid(Smb1TileAt(r, x, 0xC4)) &&
                    !Solid(Smb1TileAt(r, x + 0x10, 0xC4)) && !Solid(Smb1TileAt(r, x, 0xB4))) {
                    g->Place(x + 0x04, 0xB0, true, Smb1CameraView(r));
                    break;
                }
            }
        }
        for (uint32_t slot = 0; slot < 9; ++slot) {
            const uint8_t id = Wram(r, static_cast<uint16_t>(0x001C + slot));
            // Enemies off (not the fireworks, $16: the flag's count waits on them).
            if ((id < 0x24 && id != 0x16) || id == 0x2D) r.bus.Write8(0x7E0010 + slot, 0x00);
        }
        const auto s = g->State();
        const int feet = s.y + 0x20;
        bool wall = false, gap = true;
        for (int dx = 0x14; dx <= 0x20; dx += 0x0C) {
            wall = wall || Solid(Smb1TileAt(r, s.x + dx, feet - 0x08)) || Solid(Smb1TileAt(r, s.x + dx, feet - 0x18));
        }
        // A gap: no floor just past his front foot (a one-tile pit counts).
        gap = !Solid(Smb1TileAt(r, s.x + 0x14, feet + 0x04)) || !Solid(Smb1TileAt(r, s.x + 0x1C, feet + 0x04));
        stuck = s.x == lastX ? stuck + 1 : 0;
        lastX = s.x;
        if (jump == 0 && s.onGround && (wall || gap || stuck > 8)) jump = 24;
        const uint16_t pad = static_cast<uint16_t>(Input::kRight | Input::kY | (jump > 0 ? Input::kA : 0));
        if (jump > 0) --jump;
        return pad;
    }
};

void CheckGuestPlayerTransitions() {
    std::printf("\n-- R6.2: SMB3 Mario through SMB1's transitions --\n");
    char what[300];
    // 1-1's bonus room: down its fourth pipe, and out by the side pipe.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_pipes")) {
            Check(false, "SMB1 1-1 with a guest player");
            return;
        }
        auto* g = GuestOf(r);
        AutoRunner run;
        run.rescue = GuestIsSmb2(); // (SMB2's jump needs a charge for 1-1's tall pipes)
        for (int f = 0; f < 1500 && g->State().x < 0x340; ++f) r.Frame(run.Pad(r, g));
        // On the pipe's top, over the seam of its two top tiles ($14/$15).
        g->Place(0x3A0 - 0x08, 0x70, true, Smb1CameraView(r));
        const uint8_t area = Wram(r, 0x0750);
        bool inPipe = false, newArea = false, behind = false;
        for (int f = 0; f < 400 && !newArea; ++f) {
            r.Frame(Input::kDown);
            if (Wram(r, 0x000F) == 0x03 && !inPipe) {
                inPipe = true;
                r.Frame(Input::kDown);
                for (const auto& o : r.ppu.GuestObjs()) behind = behind || (o.attr & 0x30) == 0;
            }
            newArea = inPipe && Wram(r, 0x0750) != area && Wram(r, 0x000F) == 0x08;
        }
        std::snprintf(what, sizeof what, "Down on 1-1's fourth pipe: SMB1 takes him in (state 3, drawn behind the pipe) and into the bonus room (area $%02X -> $%02X)",
                      area, Wram(r, 0x0750));
        Check(inPipe && behind && newArea, what);
        r.Shot("guest_player_bonus_room");
        // The bonus room's way out: its side pipe on the right.
        const uint8_t bonus = Wram(r, 0x0750);
        bool sidePipe = false, out = false;
        // Once he has landed in the room: on its floor, left of the pipe's
        // mouth ($20-$25 at x $D0), and walking right into it.
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        g->Place(0xB0, 0xB0, true, Smb1CameraView(r));
        for (int f = 0; f < 600 && !out; ++f) {
            r.Frame(Input::kRight);
            sidePipe = sidePipe || Wram(r, 0x000F) == 0x02;
            out = sidePipe && Wram(r, 0x0750) != bonus && Wram(r, 0x000F) == 0x08;
        }
        std::snprintf(what, sizeof what, "walking right into the bonus room's side pipe: SMB1 takes him in (state 2) and back out to 1-1 (area $%02X)",
                      Wram(r, 0x0750));
        Check(sidePipe && out, what);
    }
    // 1-1's flagpole and the walk into the castle, to 1-2.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_flagpole")) return;
        auto* g = GuestOf(r);
        AutoRunner run;
        run.rescue = !GuestIsSmb3(); // (SMB3's jumps clear 1-1 by themselves)
        bool grabbed = false, walked = false, next = false, climbPose = false;
        std::set<uint8_t> walkPoses;
        int maxX = 0;
        for (int f = 0; f < 4000 && !next; ++f) {
            r.Frame(run.Pad(r, g));
            maxX = std::max(maxX, g->State().x);
            const uint8_t pose = GuestPose(g);
            if (Wram(r, 0x000F) == 0x04) climbPose = climbPose || pose == GuestClimbPose(r, g);
            if (Wram(r, 0x000F) == 0x05) walkPoses.insert(pose);
            if (!grabbed && Wram(r, 0x000F) == 0x04) {
                grabbed = true;
                r.Shot("guest_player_flagpole");
            }
            walked = walked || (grabbed && Wram(r, 0x000F) == 0x05);
            next = walked && Wram(r, 0x075C) == 0x01; // the level: 1-2
        }
        std::snprintf(what, sizeof what, "running 1-1 (to x %d) he reaches the flagpole: SMB1 grabs it (state 4), walks him into the castle (5) and on to 1-2",
                      maxX);
        Check(grabbed && walked && next, what);
        std::snprintf(what, sizeof what, "his own poses in SMB1's states: SMB3's climb on the pole (%s), a walk cycle into the castle (%zu frames)",
                      climbPose ? "yes" : "no", walkPoses.size());
        Check(climbPose && walkPoses.size() >= 3, what);
    }
    // A vine: a block holding one, staged above him in 1-1, bumped; he climbs it.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_vine")) return;
        auto* g = GuestOf(r);
        // Column 4 of the first page, row $90: DATA_03BF8F's $59 (a vine).
        constexpr uint16_t kCell = 0x0500 + ((0x90 - 0x20) & 0xF0) + 0x04;
        r.bus.Write8(0x7E0000u | kCell, 0x59);
        g->Place(0x40, 0xB0, true, Smb1CameraView(r));
        for (int f = 0; f < 60 && !g->State().onGround; ++f) r.Frame(0); // he lands (a Place is in the air)
        for (int f = 0; f < 40; ++f) r.Frame(f < 20 ? Input::kA : 0);
        for (int f = 0; f < 120; ++f) r.Frame(0); // the vine grows
        g->Place(0x40, 0x90 - 0x20, true, Smb1CameraView(r)); // on the used block, in the vine
        // SMB1's player grabs a vine only with a side probe 6-9 pixels into
        // its column (GrabFlagpole): put him there.
        for (int x0 = 0x34; x0 <= 0x4C && !GuestIsSmb3() && !GuestClimbing(g); ++x0) {
            g->Place(x0, 0x90 - 0x20, true, Smb1CameraView(r));
            r.Frame(Input::kUp);
            r.Frame(Input::kUp);
        }
        bool climbing = false;
        int lowest = g->State().y;
        for (int f = 0; f < 200; ++f) {
            r.Frame(Input::kUp);
            climbing = climbing || GuestClimbing(g);
            lowest = std::min(lowest, g->State().y);
        }
        std::snprintf(what, sizeof what, "a vine SMB1 grows out of a bumped block: he climbs it by SMB3's rules (climbing: %s, up to y %d)",
                      climbing ? "yes" : "no", lowest);
        Check(climbing && lowest < 0x70, what);
        r.Shot("guest_player_vine");
    }
    // 1-4's axe.
    {
        Rig r;
        r.smb1GuestPlayer = static_cast<int8_t>(g_guestWho);
        r.smb1GuestPowerUp = 1;
        bool ok = r.Boot(FreshDir("smas_randomizer_check_guest_axe"));
        if (ok) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x03);
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            ok = WaitInLevel(r, 1200);
        }
        auto* g = GuestOf(r);
        AutoRunner run;
        run.rescue = !GuestIsSmb3(); // (SMB3's jumps clear 1-4 by themselves)
        bool axe = false, shown = false;
        int maxX = 0, bestAt = 0, carriedFrom = -1;
        for (int f = 0; f < 6000 && ok && !axe; ++f) {
            // The runner's jumps are crude: if it has not got further in 600
            // frames (a pit it keeps falling into), he is carried with the
            // camera to the level's end, then runs on.
            if (carriedFrom < 0 && f - bestAt > 600) {
                carriedFrom = maxX;
                int last = -1;
                for (int k = 0; k < 3000; ++k) {
                    const int cam = (Wram(r, 0x071A) << 8) | Wram(r, 0x071C);
                    if (k % 60 == 0) {
                        if (cam == last) break;
                        last = cam;
                    }
                    g->Place(cam + 0x78, 0x40, true, Smb1CameraView(r));
                    r.Frame(0);
                }
            }
            r.Frame(run.Pad(r, g));
            if (g->State().x > maxX) {
                maxX = g->State().x;
                bestAt = f;
            }
            axe = Wram(r, 0x0770) == 0x02;
        }
        for (int f = 0; f < 60 && axe; ++f) {
            r.Frame(0);
            shown = shown || !r.ppu.GuestObjs().empty();
        }
        std::snprintf(what, sizeof what, "running 1-4 (to x %d%s) he reaches the axe: SMB1's cutscene begins (game mode 2), and he is drawn in it", maxX,
                      carriedFrom >= 0 ? (", carried past a pit from x " + std::to_string(carriedFrom)).c_str() : "");
        Check(ok && axe && shown, what);
        r.Shot("guest_player_axe");
    }
}

// R6.2's host motions: SMB1's invisible blocks, springboards, platforms,
// water, his poses in SMB1's scripted states and the level preview.
void CheckGuestPlayerHostMotions() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- R6.2: SMB1's invisible blocks, springboard, platforms and water, his poses --\n");
    char what[300];
    // The level preview: he stands where SMB1's player would.
    {
        Rig r;
        r.smb1GuestPlayer = static_cast<int8_t>(g_guestWho);
        r.smb1GuestPowerUp = 1;
        bool previewed = false, parked = true;
        int previewFrames = 0;
        if (r.Boot(FreshDir("smas_randomizer_check_guest_preview"))) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            for (int f = 0; f < 1500 && !(Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03); ++f) {
                r.Frame((f % 40) < 3 && Wram(r, 0x0770) == 0x00 ? Input::kStart : 0);
                if (Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) != 0x03 && !r.ppu.GuestObjs().empty()) {
                    if (++previewFrames == 90) r.Shot("guest_player_preview");
                    previewed = true;
                    for (uint32_t y = 0xD0; y < 0xF0; y += 4) parked = parked && r.bus.Read8(0x7E0801 + y) == 0xF0;
                }
            }
        }
        Check(previewed && parked, "the \"WORLD 1-1\" preview shows him in SMB1's player's place, SMB1's player parked");
    }
    // An invisible block: walked through, and bumped from below.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_hidden")) {
            Check(false, "SMB1 1-1 with a guest player");
            return;
        }
        auto* g = GuestOf(r);
        constexpr uint16_t kBody = 0x0500 + ((0xC0 - 0x20) & 0xF0) + 0x08;   // his body's row, column 8
        constexpr uint16_t kAbove = 0x0500 + ((0x90 - 0x20) & 0xF0) + 0x05;  // above him, column 5
        r.bus.Write8(0x7E0000u | kBody, 0x62);
        for (int f = 0; f < 120 && g->State().x < 0xA0; ++f) r.Frame(Input::kRight);
        const bool through = g->State().x >= 0xA0;
        r.bus.Write8(0x7E0000u | kAbove, 0x62);
        g->Place(0x50, 0xB0, true, Smb1CameraView(r));
        r.Frame(0);
        const uint8_t coins = Wram(r, 0x075E);
        int top = 0xB0;
        for (int f = 0; f < 60; ++f) {
            r.Frame(f < 20 ? Input::kA : 0);
            top = std::min(top, g->State().y);
        }
        std::snprintf(what, sizeof what,
                      "SMB1's invisible block: he walks through one (%s) and bumps one from below -- SMB1 pays its coin (%d -> %d), and it stops him (top y %d)",
                      through ? "yes" : "no", coins, Wram(r, 0x075E), top);
        Check(through && Wram(r, 0x075E) == coins + 1 && Wram(r, kAbove) != 0x62 && top >= 0x80, what);
    }
    // A springboard: SMB1's own, launching him.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_spring")) return;
        auto* g = GuestOf(r);
        // The springboard object's two tiles (IsSpringboardTile's $6F over
        // $70) on the ground at column 8, and its sprite, the plate.
        r.bus.Write8(0x7E0000u | (0x0500 + ((0xB0 - 0x20) & 0xF0) + 0x08), 0x6F);
        r.bus.Write8(0x7E0000u | (0x0500 + ((0xC0 - 0x20) & 0xF0) + 0x08), 0x70);
        r.cart->Smb1().DebugSpawnSprite(0, 0x32, 0x80, 0xB0);
        r.Frame(0);
        g->Place(0x80, 0x40, true, Smb1CameraView(r));
        bool held = false, springing = false;
        int top = 0x60;
        for (int f = 0; f < 150; ++f) {
            // A pressed while the plate squashes: SMB1's tall bounce ($F4).
            springing = springing || Wram(r, 0x070E) >= 0x02;
            r.Frame(springing ? Input::kA : 0);
            held = held || Wram(r, 0x070E) != 0;
            if (held) top = std::min(top, g->State().y);
        }
        r.Shot("guest_player_springboard");
        // SMB3's timed note-block bounce ($90) with the jump held rises far
        // above the screen, as it does in SMB3 (it is how some levels reach
        // their coin heavens).
        std::snprintf(what, sizeof what, "dropped onto SMB1's springboard it holds him (%s) and launches him his own way, SMB3's timed note-block bounce (up to y %d)",
                      held ? "yes" : "no", top);
        Check(held && top < (GuestIsSmb3() ? 0 : 0x20), what);
    }
    // A platform: SMB1's horizontal girder, carrying him.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_platform")) return;
        auto* g = GuestOf(r);
        r.cart->Smb1().DebugSpawnSprite(0, 0x28, 0x80, 0x80);
        r.Frame(0);
        g->Place(0x84, 0x40, true, Smb1CameraView(r));
        int onFrames = 0, minX = 1 << 20, maxX = 0;
        for (int f = 0; f < 200; ++f) {
            r.Frame(0);
            const int platformTop = Wram(r, 0x0238);
            const auto s = g->State();
            if (s.onGround && s.y + 0x20 == platformTop) {
                ++onFrames;
                minX = std::min(minX, s.x);
                maxX = std::max(maxX, s.x);
            }
        }
        r.Shot("guest_player_platform");
        std::snprintf(what, sizeof what, "dropped onto SMB1's moving platform he rides it (%d frames on top, carried %d px)", onFrames, maxX - minX);
        Check(onFrames > 150 && maxX - minX > 8, what);
    }
    // Water: 2-2, swum by his own game's rules -- or, for SMB2's characters,
    // whose game has none, by the swim the host side gives them (R6.5).
    {
        Rig r;
        r.smb1GuestPlayer = static_cast<int8_t>(g_guestWho);
        r.smb1GuestPowerUp = 1;
        bool ok = r.Boot(FreshDir("smas_randomizer_check_guest_water"));
        if (ok) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x01, 0x01);
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            ok = WaitInLevel(r, 1200);
        }
        auto* g = GuestOf(r);
        bool swimming = false;
        int low = 0, high = 1 << 20;
        for (int f = 0; f < 60 && ok; ++f) r.Frame(0);
        low = g->State().y;
        for (int f = 0; f < 90 && ok; ++f) {
            r.Frame((f % 12) < 2 ? Input::kA : 0);
            swimming = swimming || GuestSwimming(g);
            high = std::min(high, g->State().y);
        }
        r.Shot("guest_player_water");
        std::snprintf(what, sizeof what, "2-2 underwater: he swims (%s), strokes lifting him (%d -> %d) but not out of the water's top",
                      GuestIsSmb2() ? "SMB2 has none: the host side's" : swimming ? "his own game's: yes" : "his own game's: NO", low, high);
        Check(ok && (swimming || GuestIsSmb2()) && high < low - 0x10 && high >= 0x00, what);
    }
}

// The three leftovers: his own game's freeze holding SMB1 still, carrying
// an SMB1 shell, and drawing at SMB1's player's rank.
void CheckGuestPlayerLeftovers() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- R6: his freeze, carrying SMB1's shells, his sprite rank --\n");
    char what[300];
    // Shrinking: SMB3 stops the world while he changes size; SMB1's Goomba
    // stands still for it.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_freeze")) {
            Check(false, "SMB1 1-1 with a guest player");
            return;
        }
        auto* g = GuestOf(r);
        int slot = -1;
        bool shrinking = false;
        for (int f = 0; f < 900 && !shrinking; ++f) {
            bool close = false;
            for (int k = 0; k < 6; ++k) {
                if (Wram(r, 0x0010 + k) != 0 && Wram(r, 0x001C + k) == 0x06 && Smb1SlotX(r, k) - g->State().x < 0x50) {
                    close = true;
                    slot = k;
                }
            }
            r.Frame(close ? 0 : Input::kRight);
            shrinking = g->State().freezesWorld;
        }
        int frozenFrames = 0, movedWhileFrozen = 0;
        int x = slot >= 0 ? Smb1SlotX(r, slot) : 0;
        for (int f = 0; f < 120 && shrinking; ++f) {
            r.Frame(0);
            const int now = Smb1SlotX(r, slot);
            if (g->State().freezesWorld) {
                ++frozenFrames;
                movedWhileFrozen += now != x;
            }
            x = now;
        }
        const bool movesAfter = [&] {
            const int x0 = Smb1SlotX(r, slot);
            for (int f = 0; f < 30; ++f) r.Frame(0);
            return Smb1SlotX(r, slot) != x0 || Wram(r, 0x0010 + slot) == 0;
        }();
        std::snprintf(what, sizeof what,
                      "shrinking by SMB3's rules freezes SMB1's Goomba too (%d frames frozen, %d of them moving), and it walks on after",
                      frozenFrames, movedWhileFrozen);
        Check(shrinking && frozenFrames > 10 && movedWhileFrozen == 0 && movesAfter, what);
    }
    // A shell: stomp a Koopa, pick the shell up with the run button, carry
    // it, let go to kick it. (SMB3's; SMB1's characters carry nothing.)
    if (GuestIsSmb3()) {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_carry")) return;
        auto* g = GuestOf(r);
        constexpr int kSlot = 5; // out of 1-1's own spawns' way
        r.cart->Smb1().DebugSpawnSprite(kSlot, 0x00, 0x90, 0xB0); // a green Koopa on the ground (its init adds 8)
        r.Frame(0);
        g->Place(0x88, 0x40, true, Smb1CameraView(r));
        bool shelled = false;
        for (int f = 0; f < 60 && !shelled; ++f) {
            r.Frame(0);
            shelled = (Wram(r, 0x0029 + kSlot) & 0x07) >= 0x02 && (Wram(r, 0x0029 + kSlot) & 0x80) == 0;
        }
        // Coming down on the still shell with the run button held: SMB1 would
        // kick it; he picks it up.
        for (int f = 0; f < 30; ++f) r.Frame(Input::kY);
        int carried = 0, followed = 0;
        bool pose = false;
        for (int f = 0; f < 90; ++f) {
            r.Frame(static_cast<uint16_t>(Input::kY | ((f / 20) % 2 ? Input::kRight : Input::kLeft)));
            if (g->DebugPeek(0x7E0000u | Ram::Level_Player_ShowCarryingAnimationFlag) != 0) {
                ++carried;
                pose = true;
                const auto c = g->CarryPosition();
                followed += Smb1SlotX(r, kSlot) == c.x;
            }
        }
        r.Shot("guest_player_carry");
        const int heldX = Smb1SlotX(r, kSlot);
        bool kicked = false;
        for (int f = 0; f < 30 && !kicked; ++f) {
            r.Frame(0);
            kicked = (Wram(r, 0x0029 + kSlot) & 0x80) != 0 && Wram(r, 0x005E + kSlot) != 0;
        }
        for (int f = 0; f < 20; ++f) r.Frame(0);
        std::snprintf(what, sizeof what,
                      "an SMB1 shell: picked up with the run button (carried %d frames, following his hands %d), carrying pose %s, kicked on letting go (%s, from x %d to %d)",
                      carried, followed, pose ? "yes" : "no", kicked ? "yes" : "no", heldX, Smb1SlotX(r, kSlot));
        Check(shelled && carried > 30 && followed > 30 && kicked && std::abs(Smb1SlotX(r, kSlot) - heldX) > 0x20, what);
    }
    // His rank: the objects he is drawn with sit at SMB1's player's OAM entry.
    {
        Rig r;
        if (!EnterSmb1AsSmb3Mario(r, 1, "smas_randomizer_check_guest_rank")) return;
        for (int f = 0; f < 10; ++f) r.Frame(0);
        const uint8_t entry = static_cast<uint8_t>(Wram(r, 0x0B45) >> 2);
        bool ranked = !r.ppu.GuestObjs().empty();
        for (const auto& o : r.ppu.GuestObjs()) ranked = ranked && (o.before == entry || o.bank == Games::Guest::kPlayerGaugeBank); // (his gauge: in front of all)
        std::snprintf(what, sizeof what, "he is drawn at SMB1's player's rank (OAM entry $%02X), not behind every sprite", entry);
        Check(ranked, what);
    }
}

// R6.3: The Lost Levels as the host (Guest/SmbPlayerHost.inc, shared with
// SMB1's), SMB3 Mario its guest.
void CheckGuestPlayerLostLevels() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- R6.3: %s plays The Lost Levels as himself --\n", Randomizer::CharacterName(g_guestWho));
    char what[300];
    // Flat ground: SMB3's own trajectory, frame for frame.
    for (uint8_t powerUp : {uint8_t{0}, uint8_t{1}}) {
        Rig r;
        if (!EnterAsSmb3Mario(r, 0x04, powerUp, "smas_randomizer_check_smbll_guest")) {
            Check(false, "The Lost Levels' 1-1 with a guest player");
            return;
        }
        auto* g = GuestOf(r);
        for (int f = 0; f < 30; ++f) {
            FlattenSmb1(r);
            r.Frame(0);
        }
        const auto start = g->State();
        int drawn = 0;
        const FlatRun run = GuestFlatRun(r, g, g_guestWho, powerUp, [&] {
            FlattenSmb1(r);
            drawn += !r.ppu.GuestObjs().empty();
        }, 0);
        std::snprintf(what, sizeof what,
                      "%s: he stands where its Mario stands ($B0), is drawn, and moves as his own game on its flat ground (%d/%zu frames identical)%s",
                      powerUp ? "big" : "small", run.same, run.total, run.diff.c_str());
        Check(start.y == 0xB0 && drawn == kGuestPlayerFrames && run.Ok(), what);
    }
    // A stomp on its Goomba.
    {
        Rig r;
        if (!EnterAsSmb3Mario(r, 0x04, 0, "smas_randomizer_check_smbll_guest_stomp")) return;
        auto* g = GuestOf(r);
        constexpr int kSlot = 5;
        r.cart->Smbll().DebugSpawnSprite(kSlot, 0x06, 0xA0, 0xB0);
        r.Frame(0);
        if (g->State().ridesEnemies) {
            // SMB2's characters stand on it instead.
            g->Place(0x9E, 0x88, true, Smb1CameraView(r)); // (a short drop: the Goomba walks on)
            int onTop = 0;
            for (int f = 0; f < 120; ++f) {
                r.Frame(0);
                const auto st = g->State();
                onTop += st.onGround && Wram(r, 0x0010 + kSlot) != 0 && (Wram(r, 0x0029 + kSlot) & 0x27) == 0 &&
                         std::abs(st.x - Smb1SlotX(r, kSlot)) < 0x10 && st.y < 0xB0;
            }
            std::snprintf(what, sizeof what, "dropped onto its Goomba he stands on it, SMB2's way (%d frames on top)", onTop);
            Check(onTop > 60, what);
        } else {
            g->Place(0x9A, 0x60, true, Smb1CameraView(r));
            bool stomped = false, bounced = false;
            for (int f = 0; f < 90 && !bounced; ++f) {
                r.Frame(0);
                stomped = stomped || (Wram(r, 0x0029 + kSlot) & 0x07) >= 0x02;
                bounced = stomped && g->State().ySpeed <= -0x30;
            }
            Check(stomped && bounced && Wram(r, 0x000F) == 0x08, "dropped onto its Goomba he squashes it, The Lost Levels' own stomp, and bounces his own way");
        }
    }
    // The wind: it blows him along, as it blows its own player.
    {
        Rig r;
        if (!EnterAsSmb3Mario(r, 0x04, 1, "smas_randomizer_check_smbll_guest_wind")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 20; ++f) r.Frame(0);
        const int x0 = g->State().x;
        for (int f = 0; f < 120; ++f) {
            r.bus.Write8(0x7E0F04, 0x01); // the wind on (CODE_0FF32A's $0F04)
            r.Frame(0);
        }
        std::snprintf(what, sizeof what, "its wind blows him along while he stands still (%d px in 120 frames)", g->State().x - x0);
        Check(g->State().x - x0 >= 20, what);
    }
    // The poison mushroom: it hurts him.
    {
        Rig r;
        if (!EnterAsSmb3Mario(r, 0x04, 1, "smas_randomizer_check_smbll_guest_poison")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 20; ++f) r.Frame(0);
        r.bus.Write8(0x7E020C, 0x04); // the power-up's type: poison
        r.cart->Smbll().DebugSpawnSprite(9, 0x2E, g->State().x + 0x30, 0xB0);
        bool hurt = false, placed = false;
        for (int f = 0; f < 240 && !hurt; ++f) {
            r.Frame(0);
            if (!placed && (Wram(r, 0x0029 + 9) & 0x80) != 0) { // out of the block and walking: stand in its way
                g->Place(Smb1SlotX(r, 9) + 0x28, 0xB0, false, Smb1CameraView(r));
                placed = true;
            }
            hurt = GuestHurtSince(g, 1);
        }
        Check(hurt && Wram(r, 0x000F) == 0x08, "its poison mushroom hurts him, by his own game's damage");
    }
    // A pit: The Lost Levels' death and restart, and he comes back small.
    {
        Rig r;
        if (!EnterAsSmb3Mario(r, 0x04, 1, "smas_randomizer_check_smbll_guest_pit")) return;
        auto* g = GuestOf(r);
        const uint8_t lives = Wram(r, 0x075A);
        AutoRunner run;
        run.lostLevels = true;
        run.rescue = !GuestIsSmb3();
        bool fell = false, back = false;
        // Up to 1-1's first wide gap (its floor ends at $34C), and dropped in.
        for (int f = 0; f < 600 && g->State().x < 0x300; ++f) r.Frame(run.Pad(r, g));
        g->Place(0x360, 0x90, true, Smb1CameraView(r));
        for (int f = 0; f < 1500 && !back; ++f) {
            r.Frame(0);
            fell = fell || Wram(r, 0x000F) != 0x08;
            back = fell && Wram(r, 0x000F) == 0x08 && Wram(r, 0x0770) == 0x01;
        }
        for (int f = 0; f < 10; ++f) r.Frame(0);
        std::snprintf(what, sizeof what, "into a pit: The Lost Levels' death, a life gone (%d -> %d), and back at the start, small (power-up %d) and drawn",
                      lives, Wram(r, 0x075A), g->PowerUp());
        Check(back && Wram(r, 0x075A) == lives - 1 && g->PowerUp() == 0 && !r.ppu.GuestObjs().empty(), what);
    }
    // The flagpole and on to 1-2.
    {
        Rig r;
        if (!EnterAsSmb3Mario(r, 0x04, 1, "smas_randomizer_check_smbll_guest_flag")) return;
        auto* g = GuestOf(r);
        AutoRunner run;
        run.lostLevels = true;
        run.rescue = true;
        bool grabbed = false, next = false;
        int maxX = 0;
        for (int f = 0; f < 5000 && !next; ++f) {
            r.Frame(run.Pad(r, g));
            maxX = std::max(maxX, g->State().x);
            grabbed = grabbed || Wram(r, 0x000F) == 0x04;
            next = grabbed && Wram(r, 0x075C) == 0x01;
        }
        std::snprintf(what, sizeof what, "running its 1-1 (to x %d) he reaches the flagpole, and The Lost Levels moves on to 1-2", maxX);
        Check(grabbed && next, what);
    }
}

// R6.3: SMB3 Luigi, the same engine with SMB3's character byte set to him.
void CheckGuestPlayerLuigi() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- R6.3: SMB3 Luigi plays SMB1's and The Lost Levels' levels as himself --\n");
    char what[300];
    // The ROM's player palettes (CODE_23C467's DATA_23C451 table, bank $3C):
    // entry 0 Mario's, 1 Luigi's (small and big alike).
    auto paletteEntry = [](Rig& r, uint32_t i) {
        return 0x3C0000u | r.bus.Read8(0x23C451 + i * 2) | (r.bus.Read8(0x23C452 + i * 2) << 8);
    };
    for (uint8_t gameX2 : {uint8_t{0x02}, uint8_t{0x04}}) {
        const char* host = gameX2 == 0x02 ? "SMB1" : "The Lost Levels";
        Rig r;
        if (!EnterAsSmb3(r, gameX2, Randomizer::Character::Smb3Luigi, 1, "smas_randomizer_check_guest_luigi")) {
            Check(false, std::string(host) + "'s 1-1 with SMB3 Luigi");
            return;
        }
        auto* g = r.cart->DebugGuestDirector().PlayerFor(3, 1);
        // His looks: SMB3's character byte, his palette row from the ROM's
        // Luigi entry (not Mario's), his power-up in Luigi's $0748.
        bool luigiRow = true, marioRow = true;
        for (uint32_t b = 0; b < 0x20; ++b) {
            const uint8_t row = g->DebugPeek(0x7E14E0 + b);
            luigiRow = luigiRow && row == r.bus.Read8(paletteEntry(r, 1) + b);
            marioRow = marioRow && row == r.bus.Read8(paletteEntry(r, 0) + b);
        }
        std::snprintf(what, sizeof what,
                      "%s: he is SMB3's Luigi (character byte %d), in Luigi's palette from the ROM (not Mario's), big in Luigi's $0748",
                      host, g->DebugPeek(0x7E0000u | Ram::Level_Player_CurrentCharacter));
        Check(g != r.cart->DebugGuestDirector().PlayerFor(3, 0) && g->DebugPeek(0x7E0000u | Ram::Level_Player_CurrentCharacter) == 0x01 && luigiRow && !marioRow &&
                  g->DebugPeek(0x7E0748) == 0x01 && g->PowerUp() == 0x01,
              what);
        for (int f = 0; f < 30; ++f) {
            FlattenSmb1(r);
            r.Frame(0);
        }
        // His movement: SMB3's own, on flat ground, frame for frame against
        // native SMB3 (Luigi's physics are Mario's in SMB3), reading his own
        // controller half (P2's).
        const auto start = g->State();
        std::vector<uint8_t> history;
        for (uint16_t a : kPlayerHistory) history.push_back(g->DebugPeek(0x7E0000u | a));
        std::vector<PlayerSample> guest;
        for (int f = 0; f < kGuestPlayerFrames; ++f) {
            FlattenSmb1(r);
            r.Frame(GuestPlayerScript(false, f));
            const auto st = g->State();
            guest.push_back({st.x - start.x, st.y - start.y, st.xSpeed, st.ySpeed, g->DebugPeek(0xA6),
                             g->DebugPeek(Ram::Level_Player_CurrentPose)});
        }
        const std::vector<PlayerSample> native = NativeSmb3Run(false, 1, start.frame, history);
        int same = 0;
        for (size_t i = 0; i < guest.size() && i < native.size(); ++i) same += guest[i] == native[i];
        std::snprintf(what, sizeof what, "%s: on its flat ground he moves as SMB3 (%d/%zu frames identical)", host, same, native.size());
        Check(same == static_cast<int>(native.size()) && !native.empty(), what);
        if (gameX2 == 0x02) {
            // His graphics are Luigi's own (CODE_22E000's page offset $09):
            // standing still, his pose rows come from elsewhere than a Mario
            // engine's standing in the same place.
            for (int f = 0; f < 60; ++f) {
                FlattenSmb1(r);
                r.Frame(0);
            }
            r.Shot("guest_player_luigi");
            std::vector<uint8_t> luigiSources;
            for (uint32_t a = 0x0220; a < 0x0238; ++a) luigiSources.push_back(g->DebugPeek(a));
            luigiSources.push_back(g->DebugPeek(0x0239));
            const uint8_t pose = g->DebugPeek(Ram::Level_Player_CurrentPose);
            // SMB3 Mario through the same frames in his own session.
            Rig rm;
            std::vector<uint8_t> marioSources;
            uint8_t marioPose = 0xFF;
            if (EnterAsSmb3Mario(rm, 0x02, 1, "smas_randomizer_check_guest_luigi_vs_mario")) {
                auto* m = rm.cart->DebugGuestDirector().PlayerFor(3, 0);
                for (int f = 0; f < 30 + kGuestPlayerFrames + 60; ++f) {
                    FlattenSmb1(rm);
                    rm.Frame(f >= 30 && f < 30 + kGuestPlayerFrames ? GuestPlayerScript(false, f - 30) : 0);
                }
                for (uint32_t a = 0x0220; a < 0x0238; ++a) marioSources.push_back(m->DebugPeek(a));
                marioSources.push_back(m->DebugPeek(0x0239));
                marioPose = m->DebugPeek(Ram::Level_Player_CurrentPose);
            }
            std::snprintf(what, sizeof what,
                          "his pose graphics are Luigi's own: in the same pose as SMB3 Mario after the same frames ($%02X, $%02X), they come from elsewhere",
                          pose, marioPose);
            Check(pose == marioPose && luigiSources != marioSources, what);
        }
        // Hurt while big: small by SMB3's damage, and his profile report is
        // Luigi's (SMB3, character 1).
        const size_t before = r.profileReports.size();
        g->Hurt();
        bool reported = false;
        for (int f = 0; f < 60 && !reported; ++f) {
            r.Frame(0);
            for (size_t i = before; i < r.profileReports.size(); ++i) {
                const auto& rep = r.profileReports[i];
                reported = reported || (rep.game == 3 && rep.player.character == 1 && rep.player.powerUp == 0);
            }
        }
        std::snprintf(what, sizeof what, "%s: hurt while big he is small, reported to SMB3 Luigi's profile (not Mario's)", host);
        Check(reported && g->PowerUp() == 0 && g->DebugPeek(0x7E0748) == 0x00, what);
    }
}

// R6.3: SMB1's and The Lost Levels' Mario and Luigi as guest players
// (Guest/SmbPlayerEngine.cpp), each in the other game's levels.
//
// A native run of the same script in the character's own game, on its own
// flat ground: its player's samples in the guest's terms.
struct SmbSample {
    int dx = 0, dy = 0, xSpeed = 0, ySpeed = 0, physics = 0, pose = 0;
    bool operator==(const SmbSample&) const = default;
};
SmbSample SmbSampleOf(const std::function<uint8_t(uint32_t)>& peek, int x0, int y0) {
    SmbSample s;
    s.dx = ((peek(0x7E0078) << 8) | peek(0x7E0219)) - x0;
    s.dy = ((peek(0x7E00BB) << 8) | peek(0x7E0237)) - y0;
    s.xSpeed = static_cast<int8_t>(peek(0x7E005D));
    s.ySpeed = static_cast<int8_t>(peek(0x7E00A0)) * 16 + (peek(0x7E043C) >> 4);
    s.physics = peek(0x7E0028);
    s.pose = peek(0x7E06D5);
    return s;
}
// The SMB1 player's state before the script that its trajectory carries:
// the speed fractions, the animation timer and the frame counter.
constexpr uint16_t kSmbHistory[] = {0x0705, 0x043C, 0x0009, 0x0789, 0x070D, 0x070C, 0x0747};

std::vector<SmbSample> NativeSmbRun(uint8_t gameX2, uint8_t character, uint8_t powerUp, const std::vector<uint8_t>& history) {
    std::vector<SmbSample> out;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb_guest_native"))) return out;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(gameX2, 0, 0);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    if (!WaitInLevel(r, 1200)) return out;
    r.Frame(0);
    if (gameX2 == 0x04) {
        r.cart->Smbll().DebugSetPowerUp(powerUp);
    } else {
        r.cart->Smb1().DebugSetPowerUp(powerUp);
    }
    for (int f = 0; f < 30; ++f) {
        r.bus.Write8(0x7E0753, character);
        r.bus.Write8(0x7E0EC2, character);
        FlattenSmb1(r);
        r.Frame(0);
    }
    for (size_t i = 0; i < history.size(); ++i) r.bus.Write8(0x7E0000u | kSmbHistory[i], history[i]);
    auto peek = [&](uint32_t a) { return r.bus.Read8(a); };
    const int x0 = (peek(0x7E0078) << 8) | peek(0x7E0219);
    const int y0 = (peek(0x7E00BB) << 8) | peek(0x7E0237);
    for (int f = 0; f < kGuestPlayerFrames; ++f) {
        FlattenSmb1(r);
        r.Frame(GuestPlayerScript(false, f));
        out.push_back(SmbSampleOf(peek, x0, y0));
    }
    return out;
}

void CheckGuestPlayerSmb() {
    std::printf("\n-- R6.3: SMB1's and The Lost Levels' Mario and Luigi as guest players --\n");
    char what[300];
    struct Pairing {
        Randomizer::Character who;
        uint8_t hostX2;     // the host's game ($02 SMB1, $04 The Lost Levels)
        uint8_t ownX2;      // his own
        const char* name;
    };
    const Pairing pairings[] = {
        {Randomizer::Character::Smb1Mario, 0x04, 0x02, "SMB1 Mario in The Lost Levels"},
        {Randomizer::Character::Smb1Luigi, 0x04, 0x02, "SMB1 Luigi in The Lost Levels"},
        {Randomizer::Character::SmbllMario, 0x02, 0x04, "The Lost Levels' Mario in SMB1"},
        {Randomizer::Character::SmbllLuigi, 0x02, 0x04, "The Lost Levels' Luigi in SMB1"},
    };
    for (const Pairing& p : pairings) {
        const uint8_t game = Randomizer::CharacterGame(p.who), character = Randomizer::CharacterIndex(p.who);
        for (uint8_t powerUp : {uint8_t{0}, uint8_t{1}}) {
            Rig r;
            if (!EnterAsSmb3(r, p.hostX2, p.who, powerUp, "smas_randomizer_check_smb_guest")) {
                Check(false, std::string(p.name) + ": the level with a guest player");
                return;
            }
            auto* g = r.cart->DebugGuestDirector().PlayerFor(game, character);
            if (g == nullptr) {
                Check(false, std::string(p.name) + ": no engine");
                continue;
            }
            for (int f = 0; f < 30; ++f) {
                FlattenSmb1(r);
                r.Frame(0);
            }
            auto peek = [&](uint32_t a) { return g->DebugPeek(a); };
            std::vector<uint8_t> history;
            for (uint16_t a : kSmbHistory) history.push_back(g->DebugPeek(0x7E0000u | a));
            const int x0 = (peek(0x7E0078) << 8) | peek(0x7E0219);
            const int y0 = (peek(0x7E00BB) << 8) | peek(0x7E0237);
            const int startY = g->State().y;
            std::vector<SmbSample> guest;
            int drawn = 0;
            for (int f = 0; f < kGuestPlayerFrames; ++f) {
                FlattenSmb1(r);
                r.Frame(GuestPlayerScript(false, f));
                guest.push_back(SmbSampleOf(peek, x0, y0));
                drawn += !r.ppu.GuestObjs().empty();
            }
            const std::vector<SmbSample> native = NativeSmbRun(p.ownX2, character, powerUp, history);
            int same = 0, first = -1;
            for (size_t i = 0; i < guest.size() && i < native.size(); ++i) {
                if (guest[i] == native[i]) {
                    ++same;
                } else if (first < 0) {
                    first = static_cast<int>(i);
                }
            }
            std::string diff;
            if (first >= 0) {
                const SmbSample& a = guest[static_cast<size_t>(first)];
                const SmbSample& b = native[static_cast<size_t>(first)];
                char d[200];
                std::snprintf(d, sizeof d, "; first differs at %d: guest dx%d dy%d xs%d ys%d ph%d pose%02X, native dx%d dy%d xs%d ys%d ph%d pose%02X",
                              first, a.dx, a.dy, a.xSpeed, a.ySpeed, a.physics, a.pose, b.dx, b.dy, b.xSpeed, b.ySpeed, b.physics, b.pose);
                diff = d;
            }
            int run = 0, high = 0;
            for (const SmbSample& x : guest) {
                run = std::max(run, x.dx);
                high = std::max(high, -x.dy);
            }
            std::snprintf(what, sizeof what,
                          "%s, %s: stands at $B0 (%d), drawn (%d/%d), his band reads back (%s), moves as his own game on flat ground (%d/%zu identical, %d px run, %d px high)%s",
                          p.name, powerUp ? "big" : "small", startY, drawn, kGuestPlayerFrames, g->DebugSelfCheck() ? "yes" : "no", same,
                          native.size(), run, high, diff.c_str());
            Check(startY == 0xB0 && drawn == kGuestPlayerFrames && g->DebugSelfCheck() && same == static_cast<int>(native.size()) &&
                      !native.empty(),
                  what);
            if (powerUp == 1) r.Shot(std::string("guest_player_smb_") + std::to_string(game) + "_" + std::to_string(character));
            // A control: The Lost Levels' Luigi jumps his own way, so his run
            // differs from its Mario's.
            if (p.who == Randomizer::Character::SmbllLuigi && powerUp == 0) {
                const std::vector<SmbSample> mario = NativeSmbRun(p.ownX2, 0, powerUp, history);
                int alike = 0;
                for (size_t i = 0; i < guest.size() && i < mario.size(); ++i) alike += guest[i] == mario[i];
                std::snprintf(what, sizeof what, "control: The Lost Levels' Luigi's run is not its Mario's (%d/%zu frames alike)", alike, mario.size());
                Check(!mario.empty() && alike < static_cast<int>(mario.size()), what);
            }
        }
    }
}

// R6.3: R6.1's and R6.2's checks again, with SMB1's and The Lost Levels'
// characters as the guest: The Lost Levels' Mario in SMB1's levels, SMB1's
// Mario in The Lost Levels'.
void CheckGuestPlayerSmbRuns() {
    g_guestWho = Randomizer::Character::SmbllMario;
    std::printf("\n== R6.3: the checks above again, as The Lost Levels' Mario in SMB1 ==\n");
    CheckGuestPlayerContact();
    CheckGuestPlayerAttack(2, "fire Mario throws a fireball", "guest_player_smbll_fireball");
    CheckGuestPlayerTransitions();
    CheckGuestPlayerHostMotions();
    CheckGuestPlayerLeftovers();
    g_guestWho = Randomizer::Character::Smb2Mario;
    std::printf("\n== R6.3: as SMB2's Mario in SMB1 ==\n");
    CheckGuestPlayerTransitions();
    CheckGuestPlayerHostMotions();
    g_guestWho = Randomizer::Character::Smb1Mario;
    std::printf("\n== R6.3: as SMB1's Mario in The Lost Levels ==\n");
    CheckGuestPlayerLostLevels();
    g_guestWho = Randomizer::Character::Smb3Mario;
}

// R6.3: SMB3 as the host (SMB3/GuestPlayerHost.cpp): SMB1's Mario in
// SMB3's 1-1.
// 1-1 flattened as NativeSmb3Run flattens it: every row above `feetRow`
// empty, the rest SMB3's first wall tile, no sprites.
void FlattenSmb3(Rig& r, int feetRow, uint8_t solid) {
    namespace Ram = Games::SMB3::Ram;
    for (uint32_t screen = 0; screen < 4; ++screen) {
        const uint32_t base = r.bus.Read8(0x218200 + screen * 2) | (r.bus.Read8(0x218201 + screen * 2) << 8);
        const uint32_t flags = r.bus.Read8(0x21821E + screen * 2) | (r.bus.Read8(0x21821F + screen * 2) << 8);
        for (int row = 0; row < 27; ++row) {
            const uint32_t rowBase = (row >= 16 ? 0x100u : 0u) + ((static_cast<uint32_t>(row) * 16) & 0xF0);
            for (uint32_t c = 0; c < 16; ++c) {
                r.bus.Write8(0x7E0000u | ((base + rowBase + c) & 0xFFFF), row < feetRow ? 0x00 : solid);
                r.bus.Write8(0x7E0000u | ((flags + rowBase + c) & 0xFFFF), 0x00);
            }
        }
    }
    for (uint32_t slot = 0; slot < 8; ++slot) r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + slot), 0x00);
}

bool EnterSmb3AsGuest(Rig& r, Randomizer::Character who, uint8_t powerUp, const char* dir) {
    r.smb3GuestPlayer = static_cast<int8_t>(who);
    r.smb3GuestPowerUp = powerUp;
    return r.Boot(FreshDir(dir)) && EnterSmb3OneOne(r);
}

void CheckGuestPlayerSmb3Host() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- %s%s%s--\n", "R6.3: SMB3 as the host: ", Randomizer::CharacterName(g_guestWho), " in SMB3's 1-1 ");
    char what[300];
    auto w8 = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto proxyX = [&](Rig& r) { return w8(r, Ram::Level_Player_XPosLo) | (w8(r, Ram::Level_Player_XPosHi) << 8); };
    auto proxyY = [&](Rig& r) { return static_cast<int>(static_cast<int16_t>(w8(r, Ram::Level_Player_YPosLo) | (w8(r, Ram::Level_Player_YPosHi) << 8))); };
    auto cameraX = [&](Rig& r) { return w8(r, 0x0210) | (w8(r, 0x12) << 8); };
    // Standing, walking, the camera, drawn.
    {
        Rig r;
        if (!EnterSmb3AsGuest(r, g_guestWho, 0, "smas_randomizer_check_smb3_host")) {
            Check(false, "SMB3's 1-1 with SMB1's Mario as a guest player");
            return;
        }
        auto* g = GuestOf(r);
        for (int f = 0; f < 90; ++f) r.Frame(0);
        const auto s0 = g->State();
        bool ranked = !r.ppu.GuestObjs().empty();
        for (const auto& o : r.ppu.GuestObjs()) ranked = ranked && o.before != 0xFF;
        std::snprintf(what, sizeof what, "he stands on SMB3's ground (y %d, feet %d, on the ground: %s), the proxy with him (%d, %d), drawn at SMB3's player's rank (%s)",
                      s0.y, s0.y + 0x20, s0.onGround ? "yes" : "no", proxyX(r), proxyY(r), ranked ? "yes" : "no");
        Check(g != nullptr && s0.onGround && s0.y + 0x20 == 0x1A0 && proxyX(r) == s0.x && proxyY(r) == s0.y && ranked, what);
        r.Shot("guest_player_smb3_host");
        const int cam0 = cameraX(r), x0 = s0.x;
        int followed = 0;
        for (int f = 0; f < 200; ++f) {
            // (1-1's enemies off: a small guest's jumps can meet its Goomba from the side)
            for (uint32_t k = 0; k < 5; ++k) r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + k), 0x00);
            r.Frame(static_cast<uint16_t>(Input::kRight | Input::kY | ((f % 50) < 20 ? Input::kA : 0)));
            followed += proxyX(r) == g->State().x;
        }
        std::snprintf(what, sizeof what, "running and jumping: he moves (%d px), the proxy follows him (%d/200), SMB3's camera scrolls with him (%d px)",
                      g->State().x - x0, followed, cameraX(r) - cam0);
        Check(g->State().x - x0 > 200 && followed == 200 && cameraX(r) - cam0 > 100, what);
        r.Shot("guest_player_smb3_host_run");
    }
    // On flattened ground: his run is SMB1's own.
    for (uint8_t powerUp : {uint8_t{0}, uint8_t{1}}) {
        Rig r;
        if (!EnterSmb3AsGuest(r, g_guestWho, powerUp, "smas_randomizer_check_smb3_host_flat")) return;
        auto* g = GuestOf(r);
        const int feetRow = (proxyY(r) + 0x20) >> 4;
        const uint8_t solid = w8(r, Ram::Global_Map16WallTileAttributeTable);
        for (int f = 0; f < 60; ++f) {
            FlattenSmb3(r, feetRow, solid);
            r.Frame(0);
        }
        // SMB3 polls the pad in its VBlank, after the main code: a frame's
        // main code acts on the pad handed to the frame before.
        const FlatRun run = GuestFlatRun(r, g, g_guestWho, powerUp, [&] { FlattenSmb3(r, feetRow, solid); }, 1);
        std::snprintf(what, sizeof what, "%s: on SMB3's flattened 1-1 his run is his own game's (%d/%zu frames identical)%s", powerUp ? "big" : "small",
                      run.same, run.total, run.diff.c_str());
        Check(run.Ok(), what);
    }
}

// R6.3: SMB3 as the host, contact: SMB3's coins, blocks, Goombas and
// power-ups against SMB1's Mario.
Games::Guest::PlayerHostView Smb3CameraView(Rig& r) {
    Games::Guest::PlayerHostView v;
    v.host = Games::Guest::kSmb3;
    v.cameraX = r.bus.Read8(0x7E0210) | (r.bus.Read8(0x7E0012) << 8);
    v.cameraY = r.bus.Read8(0x7E0543) | (r.bus.Read8(0x7E0542) << 8);
    return v;
}
// An SMB3 normal sprite of `id` in its normal state (2) on screen, or -1.
int Smb3SlotOf(Rig& r, uint8_t id) {
    namespace Ram = Games::SMB3::Ram;
    for (uint32_t k = 0; k < 5; ++k) {
        if (r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + k)) == 0x02 &&
            r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_SpriteID + k)) == id) {
            return static_cast<int>(k);
        }
    }
    return -1;
}
int Smb3SlotX(Rig& r, int k) {
    namespace Ram = Games::SMB3::Ram;
    return r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_XPosLo + k)) | (r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_XPosHi + k)) << 8);
}
int Smb3SlotY(Rig& r, int k) {
    namespace Ram = Games::SMB3::Ram;
    return r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_YPosLo + k)) | (r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_YPosHi + k)) << 8);
}

void CheckGuestPlayerSmb3Contact() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- %s%s%s--\n", "R6.3: SMB3 as the host: ", Randomizer::CharacterName(g_guestWho), " and SMB3's coins, blocks, enemies and items ");
    char what[300];
    const auto who = g_guestWho;
    auto tileAddr = [](Rig& r, int x, int y) { return 0x7E0000u | ((r.cart->Smb3().DebugLevelTilePosition(x, y) + 0x2000u) & 0xFFFF); };
    // A coin in his way: SMB3's own coin (CODE_23D4FC) takes it.
    {
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 0, "smas_randomizer_check_smb3_contact_coin")) {
            Check(false, "SMB3's 1-1 with SMB1's Mario");
            return;
        }
        auto* g = GuestOf(r);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        // Ahead of him, the first cell that reads as written: some of 1-1's
        // screen-0 cells are read through the tileset's remap (their flag
        // rows, CODE_209FA5), where a $40 is no coin to SMB3 either.
        const int cy = 0x190;
        int cx = (g->State().x + 0x30) & ~0x0F;
        while (cx < 0x200 && r.cart->Smb3().DebugLevelTile(cx, cy) != r.bus.Read8(tileAddr(r, cx, cy))) cx += 0x10;
        r.bus.Write8(tileAddr(r, cx, cy), 0x40);
        bool sound = false;
        for (int f = 0; f < 90 && g->State().x < cx + 0x10; ++f) {
            r.Frame(Input::kRight);
            sound = sound || r.bus.Read8(0x7E0000u | Ram::Global_SoundCh3) == 0x01;
        }
        std::snprintf(what, sizeof what, "walking through an SMB3 coin: SMB3's own coin takes it (the tile now $%02X)", r.bus.Read8(tileAddr(r, cx, cy)));
        Check(r.bus.Read8(tileAddr(r, cx, cy)) != 0x40 && g->State().x >= cx, what);
    }
    // 1-1's ? blocks: his head bumps them, and SMB3 bumps them its own way
    // (its bounce sprite, its coin).
    {
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 0, "smas_randomizer_check_smb3_contact_blocks")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        // The ? blocks over the start, within a small jump of the ground.
        std::vector<std::pair<int, int>> blocks;
        for (int x = 0x08; x < 0x100; x += 0x10) {
            for (int y = 0x148; y < 0x178; y += 0x10) {
                const uint8_t t = r.cart->Smb3().DebugLevelTile(x, y);
                if (t >= 0x60 && t < 0x70) blocks.push_back({x & ~0x0F, y & ~0x0F});
            }
        }
        int bumped = 0, bounced = 0;
        for (const auto& [bx, by] : blocks) {
            const uint8_t before = r.cart->Smb3().DebugLevelTile(bx + 8, by + 8);
            g->Place(bx, 0x180, true, Smb3CameraView(r));
            r.Frame(0);
            bool bounce = false;
            for (int f = 0; f < 40; ++f) {
                r.Frame(f < 14 ? Input::kA : 0);
                bounce = bounce || r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + 6)) != 0 ||
                         r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + 7)) != 0;
            }
            bumped += r.cart->Smb3().DebugLevelTile(bx + 8, by + 8) != before;
            bounced += bounce;
        }
        std::snprintf(what, sizeof what, "1-1's ? blocks: his head bumps them and SMB3 bumps them its way (%d of %zu changed, %d with SMB3's bounce sprite)", bumped,
                      blocks.size(), bounced);
        Check(!blocks.empty() && bumped == static_cast<int>(blocks.size()) && bounced == bumped, what);
    }
    // SMB3's items: its mushroom grows him (SMB1's own collect), and SMB3
    // keeps none of its own change ($0578) or its animation.
    {
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 0, "smas_randomizer_check_smb3_contact_items")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        // 1-1's power-up block (its upper row's $61): he stands on a staged
        // floor under it, bumps it, and follows what comes out.
        bool mushroom = false, smb3Kept = false;
        {
            // The camera over first (a Place far ahead would only meet SMB3's
            // screen edge), 1-1's Goombas out of the way.
            auto clearGoombas = [&] {
                for (uint32_t k = 0; k < 5; ++k)
                    if (r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_SpriteID + k)) == 0x72) r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + k), 0x00);
            };
            for (int f = 0; f < 400 && (r.bus.Read8(0x7E0210) | (r.bus.Read8(0x7E0012) << 8)) < 0x60; ++f) {
                clearGoombas();
                r.Frame(Input::kRight);
            }
            const uint8_t solid = r.bus.Read8(0x7E0000u | (Ram::Global_Map16WallTileAttributeTable + 2));
            for (int x : {0xE0, 0xF0}) r.bus.Write8(tileAddr(r, x, 0x160), solid);
            g->Place(0xF0, 0x140, true, Smb3CameraView(r));
            for (int f = 0; f < 20; ++f) r.Frame(0);
            for (int f = 0; f < 30; ++f) r.Frame(f < 14 ? Input::kA : 0);
            for (int f = 0; f < 500 && !mushroom; ++f) {
                int item = -1;
                for (uint32_t k = 0; k < 6 && item < 0; ++k) { // (a block's item goes in slot 5)
                    const uint8_t id = r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_SpriteID + k));
                    if (r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + k)) != 0 && (id == 0x0C || id == 0x0D)) item = static_cast<int>(k);
                }
                clearGoombas();
                const int dx = item >= 0 ? Smb3SlotX(r, item) - g->State().x : 0;
                r.Frame(dx > 2 ? Input::kRight : dx < -2 ? Input::kLeft : 0);
                mushroom = g->PowerUp() == 1;
                smb3Kept = smb3Kept || r.bus.Read8(0x7E0000u | Ram::Level_Player_SizeChangeAnimationTimer) != 0;
            }
            for (int f = 0; f < 30; ++f) r.Frame(0);
            r.Shot("guest_player_smb3_mushroom");
        }
        std::snprintf(what, sizeof what, "1-1's power-up block: SMB3's mushroom comes out, and grows him by SMB1's own collect (%s); SMB3 keeps none of its own change (%s)",
                      mushroom ? "yes" : "no", !smb3Kept && r.bus.Read8(0x7E0000u | Ram::Level_Player_CurrentPowerUp) == 1 ? "yes" : "no");
        Check(mushroom && !smb3Kept && r.bus.Read8(0x7E0000u | Ram::Level_Player_CurrentPowerUp) == 1, what);
    }
    // Fire Mario's fireball knocks 1-1's Goomba over. (SMB2's characters
    // have none.)
    if (!GuestIsSmb2()) {
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 2, "smas_randomizer_check_smb3_contact_fire")) return;
        auto* g = GuestOf(r);
        int k = -1;
        for (int f = 0; f < 600 && k < 0; ++f) {
            r.Frame(0);
            k = Smb3SlotOf(r, 0x72);
            if (k >= 0 && Smb3SlotX(r, k) - g->State().x > 0x70) k = -1;
        }
        bool thrown = false, knocked = false, hurt = false;
        for (int f = 0; f < 120 && k >= 0 && !knocked; ++f) {
            r.Frame((f % 16) == 0 ? Input::kY : 0);
            thrown = thrown || !g->State().attacks.empty();
            knocked = r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + k)) != 0x02;
            hurt = hurt || g->PowerUp() != 2;
        }
        std::snprintf(what, sizeof what, "fire Mario throws SMB1's fireball (%s): it knocks SMB3's Goomba over (%s), and he is unhurt",
                      thrown ? "yes" : "no", knocked ? "yes" : "no");
        Check(k >= 0 && thrown && knocked && !hurt, what);
    }
    // 1-1's Goomba: stomped from above (SMB3's stomp, his bounce); walking
    // into him when big (his own damage: small, blinking); when small, SMB3's
    // death.
    {
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 1, "smas_randomizer_check_smb3_contact_goomba")) return;
        auto* g = GuestOf(r);
        int k = -1;
        for (int f = 0; f < 600 && k < 0; ++f) {
            r.Frame(g->State().x < 0x60 ? Input::kRight : 0);
            k = Smb3SlotOf(r, 0x72);
        }
        bool stomped = false, bounced = false;
        int onTop = 0;
        if (k >= 0 && g->State().ridesEnemies) {
            // SMB2's characters stand on it and ride it.
            g->Place(Smb3SlotX(r, k) - 0x04, Smb3SlotY(r, k) - 0x30, true, Smb3CameraView(r));
            for (int f = 0; f < 120; ++f) {
                r.Frame(0);
                const auto st = g->State();
                onTop += r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + k)) == 0x02 && st.y + 0x20 == Smb3SlotY(r, k) &&
                         std::abs(st.x - Smb3SlotX(r, k)) < 0x10;
            }
            std::snprintf(what, sizeof what, "dropped onto SMB3's Goomba he stands on it, SMB2's way (%d frames on top)", onTop);
            Check(onTop > 60, what);
        } else {
            if (k >= 0) {
                // A little ahead of it: it walks left while he falls.
                g->Place(Smb3SlotX(r, k) - 0x0C, Smb3SlotY(r, k) - 0x30, true, Smb3CameraView(r));
                for (int f = 0; f < 60 && !bounced; ++f) {
                    r.Frame(0);
                    stomped = stomped || r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + k)) != 0x02;
                    bounced = stomped && g->State().ySpeed < 0;
                }
            }
            std::snprintf(what, sizeof what, "dropped onto SMB3's Goomba he squashes it (SMB3's stomp) and bounces his own way");
            Check(k >= 0 && stomped && bounced, what);
        }
    }
    {
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 1, "smas_randomizer_check_smb3_contact_hurt")) return;
        auto* g = GuestOf(r);
        int k = -1;
        bool shrank = false, blinked = false, playing = true;
        for (int f = 0; f < 900 && !shrank; ++f) {
            k = Smb3SlotOf(r, 0x72);
            r.Frame(k >= 0 && Smb3SlotX(r, k) - g->State().x < 0x60 ? 0 : Input::kRight);
            shrank = GuestHurtSince(g, 1);
        }
        for (int f = 0; f < 30 && shrank; ++f) {
            r.Frame(0);
            blinked = blinked || g->State().invulnerable;
            playing = playing && r.bus.Read8(0x7E0000u | Ram::Level_Player_DeathState) == 0;
        }
        std::snprintf(what, sizeof what, "big, SMB3's Goomba walks into him: hurt by his own game's damage, blinking (%s), still playing (%s)",
                      blinked ? "yes" : "no", playing ? "yes" : "no");
        Check(shrank && blinked && playing, what);
        for (int f = 0; f < 300 && g->State().invulnerable; ++f) r.Frame(0);
        bool died = false;
        for (int f = 0; f < 1500 && !died; ++f) { // (SMB2's characters take a hit per heart)
            k = Smb3SlotOf(r, 0x72);
            if (k >= 0 && std::abs(Smb3SlotX(r, k) - g->State().x) > 0x30 && f % 60 == 0) {
                g->Place(Smb3SlotX(r, k) - 0x30, 0x180, true, Smb3CameraView(r));
            }
            r.Frame(0);
            died = r.bus.Read8(0x7E0000u | Ram::Level_Player_DeathState) != 0;
        }
        std::snprintf(what, sizeof what, "small, the touches that follow kill him: SMB3's death (death state %d)", r.bus.Read8(0x7E0000u | Ram::Level_Player_DeathState));
        Check(died, what);
    }
}

// SMB3 with `content` (a Randomizer::Levels(3) index) playing in 1-1's
// slot and `who` as the guest player.
bool EnterSmb3ContentAsGuest(Rig& r, Randomizer::Character who, uint8_t powerUp, uint16_t content, const char* dir) {
    const auto levels = Randomizer::Levels(3);
    uint16_t oneOne = 0xFFFF;
    for (uint16_t i = 0; i < levels.size(); ++i) {
        if (levels[i].id == 0x0204) oneOne = i;
    }
    Randomizer::Record rec = Gen(3, Randomizer::LevelShuffle::AnyWorld, 1);
    for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
    rec.levelMap[oneOne] = content;
    rec.levelMap[content] = oneOne;
    r.smb3GuestPlayer = static_cast<int8_t>(who);
    r.smb3GuestPowerUp = powerUp;
    if (!r.Boot(FreshDir(dir))) return false;
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    return EnterSmb3OneOne(r);
}

// R6.3: SMB3 as the host, transitions: a pipe down, and the goal.
void CheckGuestPlayerSmb3Transitions() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- %s%s%s--\n", "R6.3: SMB3 as the host: ", Randomizer::CharacterName(g_guestWho), " through SMB3's pipes and goal ");
    char what[300];
    const auto who = g_guestWho;
    // An enterable pipe (CODE_23DB6B's tops, $AD-$B0): the first world-1
    // level with one plays in 1-1's slot. Standing on it with Down held,
    // SMB3 takes him in ($0414, its exit) and he plays on in the next area.
    {
        const auto levels = Randomizer::Levels(3);
        int found = -1, pipeX = 0, pipeY = 0;
        std::unique_ptr<Rig> rig;
        for (uint16_t i = 0; i < levels.size() && found < 0; ++i) {
            if ((levels[i].id >> 12) != 0x0 || levels[i].Boss()) continue; // world 1's levels
            rig = std::make_unique<Rig>();
            Rig& r = *rig;
            if (!EnterSmb3ContentAsGuest(r, who, 1, i, "smas_randomizer_check_smb3_pipe")) continue;
            for (int f = 0; f < 30; ++f) r.Frame(0);
            for (int x = 0; x < 0x800 && found < 0; x += 0x10) {
                for (int y = 0x100; y < 0x1B0 && found < 0; y += 0x10) {
                    const uint8_t t = r.cart->Smb3().DebugLevelTile(x + 8, y + 8);
                    if ((t == 0xAD || t == 0xAF) && r.cart->Smb3().DebugLevelTile(x + 0x18, y + 8) == t + 1) {
                        found = i;
                        pipeX = x;
                        pipeY = y;
                    }
                }
            }
        }
        std::printf("   the pipe: content %d at (%X,%X)\n", found, pipeX, pipeY);
        bool entered = false, playing = false;
        if (found >= 0) {
            Rig& r = *rig;
            auto* g = GuestOf(r);
            // The camera over it first (a Place far ahead only meets SMB3's
            // screen edge).
            // Carried there: put right of the screen's middle each frame, high
            // above the ground, SMB3's scroll follows him.
            for (int f = 0; f < 1200 && (r.bus.Read8(0x7E0210) | (r.bus.Read8(0x7E0012) << 8)) + 0x60 < pipeX; ++f) {
                const int cam = r.bus.Read8(0x7E0210) | (r.bus.Read8(0x7E0012) << 8);
                g->Place(cam + 0xA0, pipeY - 0x60, true, Smb3CameraView(r));
                r.Frame(0);
            }
            std::printf("   carried: camera %d, pipe %d\n", r.bus.Read8(0x7E0210) | (r.bus.Read8(0x7E0012) << 8), pipeX);
            g->Place(pipeX + 0x08, pipeY - 0x20, true, Smb3CameraView(r));
            for (int f = 0; f < 20; ++f) r.Frame(0);
            for (int f = 0; f < 300 && !entered; ++f) {
                r.Frame(Input::kDown);
                entered = r.bus.Read8(0x7E0414) != 0;
            }
            if (entered) r.Shot("guest_player_smb3_pipe");
            for (int f = 0; f < 600 && entered && !playing; ++f) {
                r.Frame(0);
                playing = r.bus.Read8(0x7E0414) == 0 && !r.ppu.GuestObjs().empty() &&
                          (r.bus.Read8(0x7E005E) | (r.bus.Read8(0x7E0043) << 8)) == g->State().x;
            }
        }
        std::snprintf(what, sizeof what, "Down on an SMB3 pipe (level %d): SMB3 takes him in (%s) and he plays on in the next area (%s)", found,
                      entered ? "yes" : "no", playing ? "yes" : "no");
        Check(found >= 0 && entered && playing, what);
    }    // 1-1's goal: carried to its end, he walks and jumps into the goal card;
    // SMB3 walks him off (its goal walk, his own walk cycle) and the level
    // is over, back on the map.
    {
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 1, "smas_randomizer_check_smb3_goal")) return;
        auto* g = GuestOf(r);
        int last = -1;
        for (int f = 0; f < 3000; ++f) {
            const int cam = r.bus.Read8(0x7E0210) | (r.bus.Read8(0x7E0012) << 8);
            if (f % 60 == 0) {
                if (cam == last) break; // the camera has stopped: the level's end
                last = cam;
            }
            g->Place(cam + 0x84, 0x100, true, Smb3CameraView(r)); // a little past the scroll point: the camera moves a few pixels a frame, and SMB3 spawns each column's sprites
            r.Frame(0);
        }
        // Back left of the card, big (the carry met the level's enemies), to
        // run and jump into it.
        int cardX = 1 << 20;
        for (uint32_t k = 0; k < 8; ++k) {
            if (r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_SpriteID + k)) == 0x41 && r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + k)) != 0) {
                cardX = Smb3SlotX(r, static_cast<int>(k));
                g->SetPowerUp(1);
                g->Place(cardX - 0x50, 0x180, true, Smb3CameraView(r));
            }
        }
        bool walked = false, over = false, shown = false;
        std::set<uint8_t> poses;
        for (int f = 0; f < 1500 && !over; ++f) {
            for (uint32_t k = 0; k < 5; ++k) {
                const uint8_t id = r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_SpriteID + k));
                if (id != 0x41 && id != 0x4A) r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + k), 0x00); // all but the goal
            }
            const bool jump = g->State().x >= cardX - 0x30 && g->State().x < cardX;
            r.Frame(static_cast<uint16_t>(Input::kRight | (jump ? Input::kA : 0)));
            if (r.bus.Read8(0x7E0000u | Ram::Level_Player_GoalWalkAnimationTimer) != 0) {
                walked = true;
                shown = shown || !r.ppu.GuestObjs().empty();
                poses.insert(GuestPose(g));
            }
            over = r.bus.Read8(0x7E0014) != 0;
        }
        std::snprintf(what, sizeof what, "1-1's goal: SMB3's goal walk takes him (%s, drawn %s, %zu poses) and the level is over (%s)", walked ? "yes" : "no",
                      shown ? "yes" : "no", poses.size(), over ? "yes" : "no");
        Check(walked && shown && poses.size() >= 2 && over, what);
    }
}

// R6.3: SMB2's four characters as guest players (SMB2U/GuestPlayer.cpp),
// in SMB1's levels.
struct Smb2Sample {
    int dx = 0, dy = 0, xSpeed = 0, ySpeed = 0, inAir = 0, pose = 0;
    bool operator==(const Smb2Sample&) const = default;
};
Smb2Sample Smb2SampleOf(const std::function<uint8_t(uint32_t)>& peek, int x0, int y0) {
    Smb2Sample s;
    s.dx = ((peek(0x7E0014) << 8) | peek(0x7E0028)) - x0;
    s.dy = static_cast<int16_t>((peek(0x7E001E) << 8) | peek(0x7E0032)) - y0;
    s.xSpeed = static_cast<int8_t>(peek(0x7E003C));
    s.ySpeed = static_cast<int8_t>(peek(0x7E0046));
    s.inAir = peek(0x7E0099);
    s.pose = peek(0x7E00C7);
    return s;
}
// The SMB2U player's state before the script that its run carries: the
// frame counter, the walk timers and cycle, the sub-pixels, the charge.
constexpr uint16_t kSmb2History[] = {0x0010, 0x0084, 0x009B, 0x078B, 0x078C, 0x0407, 0x0411, 0x04CB, 0x0624};

// An SMB2 horizontal level flattened under the player: every row above his feet empty
// ($40), the rest solid ($2C); no sprites.
void FlattenSmb2(Rig& r, int feetRow, bool clearSprites = true) {
    for (uint32_t page = 0; page < 11; ++page) {
        for (uint32_t row = 0; row < 15; ++row) {
            for (uint32_t c = 0; c < 16; ++c) {
                r.bus.Write8(0x7E2000 + page * 0xF0 + row * 16 + c, static_cast<int>(row) < feetRow ? 0x40 : 0x2C);
                r.bus.Write8(0x7E9000 + page * 0xF0 + row * 16 + c, 0x00);
            }
        }
    }
    if (!clearSprites) return;
    for (uint32_t slot = 0; slot < 9; ++slot) r.bus.Write8(0x7E0000u | (Games::SMB2U::Ram::NorSpr_CurrentStatus + slot), 0x00);
}

std::vector<Smb2Sample> NativeSmb2Run(uint8_t character, const std::vector<uint8_t>& history) {
    std::vector<Smb2Sample> out;
    Rig r;
    r.smb2Character = static_cast<int8_t>(character);
    if (!r.Boot(FreshDir("smas_randomizer_check_smb2_guest_native"))) return out;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x06, 0x03, 0x00); // 4-1: a horizontal level from its start (1-1 opens vertical)
    for (int f = 0; f < 3000 && r.smb2LevelFrames < 2; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    auto peek = [&](uint32_t a) { return r.bus.Read8(a); };
    for (int f = 0; f < 400 && peek(0x7E0099) != 0; ++f) r.Frame(0); // he falls onto 1-1's ground
    const int feetRow = ((peek(0x7E0032) + 0x20) >> 4) & 0x0F;
    for (int f = 0; f < 30; ++f) {
        FlattenSmb2(r, feetRow);
        r.Frame(0);
    }
    for (size_t i = 0; i < history.size(); ++i) r.bus.Write8(0x7E0000u | kSmb2History[i], history[i]);
    const int x0 = (peek(0x7E0014) << 8) | peek(0x7E0028);
    const int y0 = static_cast<int16_t>((peek(0x7E001E) << 8) | peek(0x7E0032));
    for (int f = 0; f < kGuestPlayerFrames; ++f) {
        FlattenSmb2(r, feetRow);
        r.Frame(GuestPlayerScript(false, f));
        out.push_back(Smb2SampleOf(peek, x0, y0));
    }
    return out;
}

FlatRun GuestFlatRun(Rig& r, Games::Guest::PlayerEngine* g, Randomizer::Character who, uint8_t powerUp, const std::function<void()>& flatten,
                     int lead) {
    using Row = std::array<int, 6>;
    const uint8_t game = Randomizer::CharacterGame(who), character = Randomizer::CharacterIndex(who);
    auto peek = [&](uint32_t a) { return g->DebugPeek(a); };
    const auto start = g->State();
    std::vector<uint8_t> history;
    int x0 = 0, y0 = 0;
    std::function<Row()> sample;
    if (game == 3) {
        for (uint16_t a : kPlayerHistory) history.push_back(peek(0x7E0000u | a));
        sample = [&] {
            const auto st = g->State();
            return Row{st.x - start.x, st.y - start.y, st.xSpeed, st.ySpeed, peek(0xA6), peek(Games::SMB3::Ram::Level_Player_CurrentPose)};
        };
    } else if (game == 2) {
        for (uint16_t a : kSmb2History) history.push_back(peek(0x7E0000u | a));
        x0 = (peek(0x7E0014) << 8) | peek(0x7E0028);
        y0 = static_cast<int16_t>((peek(0x7E001E) << 8) | peek(0x7E0032));
        sample = [&] {
            const Smb2Sample x = Smb2SampleOf(peek, x0, y0);
            return Row{x.dx, x.dy, x.xSpeed, x.ySpeed, x.inAir, x.pose};
        };
    } else {
        for (uint16_t a : kSmbHistory) history.push_back(peek(0x7E0000u | a));
        x0 = (peek(0x7E0078) << 8) | peek(0x7E0219);
        y0 = (peek(0x7E00BB) << 8) | peek(0x7E0237);
        sample = [&] {
            const SmbSample x = SmbSampleOf(peek, x0, y0);
            return Row{x.dx, x.dy, x.xSpeed, x.ySpeed, x.physics, x.pose};
        };
    }
    std::vector<Row> guest;
    for (int f = 0; f < kGuestPlayerFrames; ++f) {
        flatten();
        r.Frame(GuestPlayerScript(false, f + lead));
        guest.push_back(sample());
    }
    // The native runs, kept: many pairs share one.
    static std::map<std::vector<uint8_t>, std::vector<Row>> cache;
    std::vector<uint8_t> key = history;
    key.insert(key.begin(), {game, character, game == 2 ? uint8_t{0} : powerUp, game == 3 ? start.frame : uint8_t{0}});
    auto it = cache.find(key);
    if (it == cache.end()) {
        std::vector<Row> native;
        if (game == 3) {
            for (const auto& x : NativeSmb3Run(false, powerUp, start.frame, history)) native.push_back({x.dx, x.dy, x.xSpeed, x.ySpeed, x.inAir, x.pose});
        } else if (game == 2) {
            for (const auto& x : NativeSmb2Run(character, history)) native.push_back({x.dx, x.dy, x.xSpeed, x.ySpeed, x.inAir, x.pose});
        } else {
            for (const auto& x : NativeSmbRun(game == 0 ? 0x02 : 0x04, character, powerUp, history))
                native.push_back({x.dx, x.dy, x.xSpeed, x.ySpeed, x.physics, x.pose});
        }
        it = cache.emplace(key, std::move(native)).first;
    }
    const std::vector<Row>& native = it->second;
    FlatRun out;
    out.total = native.size();
    for (size_t i = 0; i < guest.size() && i < native.size(); ++i) {
        if (guest[i] == native[i]) {
            ++out.same;
        } else if (out.diff.empty()) {
            const Row& a = guest[i];
            const Row& b = native[i];
            char d[200];
            std::snprintf(d, sizeof d, "; first differs at %zu: guest %d %d %d %d %d %02X, native %d %d %d %d %d %02X", i, a[0], a[1], a[2], a[3], a[4], a[5],
                          b[0], b[1], b[2], b[3], b[4], b[5]);
            out.diff = d;
        }
    }
    return out;
}

void CheckGuestPlayerSmb2() {
    std::printf("\n-- R6.3: SMB2's Mario, Luigi, Toad and Peach as guest players, in SMB1's 1-1 --\n");
    char what[300];
    for (auto who : {Randomizer::Character::Smb2Mario, Randomizer::Character::Smb2Luigi, Randomizer::Character::Smb2Toad,
                     Randomizer::Character::Smb2Peach}) {
        const uint8_t character = Randomizer::CharacterIndex(who);
        Rig r;
        if (!EnterAsSmb3(r, 0x02, who, 0, "smas_randomizer_check_smb2_guest")) {
            Check(false, std::string(Randomizer::CharacterName(who)) + ": SMB1's 1-1 with a guest player");
            return;
        }
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, character);
        if (g == nullptr) {
            Check(false, std::string(Randomizer::CharacterName(who)) + ": no engine");
            continue;
        }
        for (int f = 0; f < 30; ++f) {
            FlattenSmb1(r);
            r.Frame(0);
        }
        const auto s0 = g->State();
        auto peek = [&](uint32_t a) { return g->DebugPeek(a); };
        std::vector<uint8_t> history;
        for (uint16_t a : kSmb2History) history.push_back(g->DebugPeek(0x7E0000u | a));
        const int x0 = (peek(0x7E0014) << 8) | peek(0x7E0028);
        const int y0 = static_cast<int16_t>((peek(0x7E001E) << 8) | peek(0x7E0032));
        std::vector<Smb2Sample> guest;
        int drawn = 0;
        for (int f = 0; f < kGuestPlayerFrames; ++f) {
            FlattenSmb1(r);
            r.Frame(GuestPlayerScript(false, f));
            guest.push_back(Smb2SampleOf(peek, x0, y0));
            drawn += r.ppu.GuestObjs().size() >= 2;
        }
        r.Shot(std::string("guest_player_smb2_") + std::to_string(character));
        const std::vector<Smb2Sample> native = NativeSmb2Run(character, history);
        int same = 0, first = -1, run = 0, high = 0;
        for (size_t i = 0; i < guest.size() && i < native.size(); ++i) {
            if (guest[i] == native[i]) ++same;
            else if (first < 0) first = static_cast<int>(i);
        }
        for (const auto& x : guest) {
            run = std::max(run, x.dx);
            high = std::max(high, -x.dy);
        }
        std::string diff;
        if (first >= 0) {
            const auto& a = guest[static_cast<size_t>(first)];
            const auto& b = native[static_cast<size_t>(first)];
            char d[200];
            std::snprintf(d, sizeof d, "; first differs at %d: guest dx%d dy%d xs%d ys%d air%d pose%02X, native dx%d dy%d xs%d ys%d air%d pose%02X", first,
                          a.dx, a.dy, a.xSpeed, a.ySpeed, a.inAir, a.pose, b.dx, b.dy, b.xSpeed, b.ySpeed, b.inAir, b.pose);
            diff = d;
        }
        std::snprintf(what, sizeof what, "%s: stands on SMB1's ground (y %d), drawn (%d/%d), moves as SMB2 on flat ground (%d/%zu identical, %d px run, %d px high)%s",
                      Randomizer::CharacterName(who), s0.y, drawn, kGuestPlayerFrames, same, native.size(), run, high, diff.c_str());
        Check(s0.y == 0xB0 && s0.onGround && drawn == kGuestPlayerFrames && same == static_cast<int>(native.size()) && !native.empty(), what);
    }
}

// R6.3: SMB2's Mario against SMB1's enemies, coins, blocks and items: SMB2's
// rules (he stands on enemies and lifts them) with SMB1's own reactions.
void CheckGuestPlayerSmb2Contact() {
    const auto who = GuestIsSmb2() ? g_guestWho : Randomizer::Character::Smb2Mario;
    std::printf("\n-- R6.3: %s touching SMB1's enemies, coins, blocks and items --\n", Randomizer::CharacterName(who));
    char what[300];
    constexpr uint32_t kHP = 0x7E04C3, kUpgrades = 0x7E04C4;
    // Standing on a Goomba, riding it; lifting it; throwing it into another.
    {
        Rig r;
        if (!EnterAsSmb3(r, 0x02, who, 0, "smas_randomizer_check_smb2_contact_ride")) {
            Check(false, "SMB1's 1-1 with SMB2's Mario");
            return;
        }
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, Randomizer::CharacterIndex(who));
        for (int f = 0; f < 20; ++f) r.Frame(0);
        constexpr int kSlot = 5;
        r.cart->Smb1().DebugSpawnSprite(kSlot, 0x06, 0xA0, 0xB0);
        r.Frame(0);
        g->Place(0x9E, 0x88, true, Smb1CameraView(r)); // (a short drop: the Goomba walks on)
        int onTop = 0, minX = 1 << 20, maxX = 0;
        for (int f = 0; f < 120; ++f) {
            r.Frame(0);
            const auto s = g->State();
            const int gx = Smb1SlotX(r, kSlot);
            if (s.onGround && Wram(r, 0x0010 + kSlot) != 0 && (Wram(r, 0x0029 + kSlot) & 0x27) == 0 && std::abs(s.x - gx) < 0x10 && s.y < 0xB0) {
                ++onTop;
                minX = std::min(minX, s.x);
                maxX = std::max(maxX, s.x);
            }
        }
        std::snprintf(what, sizeof what, "dropped onto SMB1's Goomba he stands on it, as SMB2's characters do (%d frames on top, carried %d px), and it lives",
                      onTop, maxX - minX);
        Check(onTop > 60 && maxX - minX >= 4, what);
        r.Shot("guest_player_smb2_ride");
        // Lift it (his grab button), hold it on his head.
        bool held = false;
        int followed = 0;
        for (int f = 0; f < 40; ++f) {
            r.Frame(f < 2 ? Input::kY : 0);
            held = held || g->State().wantsCarry;
            if (g->State().wantsCarry && std::abs(Smb1SlotX(r, kSlot) - g->State().x) <= 1) ++followed;
        }
        r.Shot("guest_player_smb2_lift");
        // A second Goomba ahead, then the throw.
        constexpr int kOther = 4;
        r.cart->Smb1().DebugSpawnSprite(kOther, 0x06, g->State().x + 0x50, 0xB0);
        bool thrown = false, knocked = false;
        for (int f = 0; f < 90 && !knocked; ++f) {
            r.Frame(f < 2 ? Input::kY : 0);
            thrown = thrown || (Wram(r, 0x0029 + kSlot) & 0x20) != 0;
            knocked = (Wram(r, 0x0029 + kOther) & 0x20) != 0 || Wram(r, 0x0010 + kOther) == 0;
        }
        std::snprintf(what, sizeof what, "his grab button lifts it (%s, held on his head %d frames); a throw sends it (%s) and it knocks over the next Goomba (%s)",
                      held ? "yes" : "no", followed, thrown ? "yes" : "no", knocked ? "yes" : "no");
        Check(held && followed > 20 && thrown && knocked, what);
    }
    // Hit from the side: a heart gone, blinking; the next, SMB1's death.
    {
        Rig r;
        if (!EnterAsSmb3(r, 0x02, who, 0, "smas_randomizer_check_smb2_contact_hurt")) return;
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, Randomizer::CharacterIndex(who));
        for (int f = 0; f < 20; ++f) r.Frame(0);
        const uint8_t lives = Wram(r, 0x075A);
        r.cart->Smb1().DebugSpawnSprite(5, 0x06, g->State().x + 0x30, 0xB0);
        bool hurt = false, blink = false;
        for (int f = 0; f < 200 && !hurt; ++f) {
            r.Frame(0);
            hurt = g->DebugPeek(kHP) == 0x0F;
        }
        for (int f = 0; f < 10 && hurt; ++f) {
            r.Frame(0);
            blink = blink || g->State().invulnerable;
        }
        std::snprintf(what, sizeof what, "SMB1's Goomba walks into him: a heart gone by SMB2's own damage (HP $%02X), blinking (%s), still playing (%s)",
                      g->DebugPeek(kHP), blink ? "yes" : "no", Wram(r, 0x000F) == 0x08 ? "yes" : "no");
        Check(hurt && blink && Wram(r, 0x000F) == 0x08, what);
        for (int f = 0; f < 400 && g->State().invulnerable; ++f) r.Frame(0);
        r.cart->Smb1().DebugSpawnSprite(4, 0x06, g->State().x + 0x30, 0xB0);
        bool died = false, lifeLost = false;
        for (int f = 0; f < 1200 && !lifeLost; ++f) {
            r.Frame(0);
            died = died || Wram(r, 0x000F) == 0x0B;
            lifeLost = died && Wram(r, 0x075A) == lives - 1;
        }
        std::snprintf(what, sizeof what, "with one heart the next kills him: SMB1's death and a life lost (%d -> %d)", lives, Wram(r, 0x075A));
        Check(died && lifeLost, what);
    }
    // A coin (his cherry), a ? block from below, the mushroom (a heart container).
    {
        Rig r;
        if (!EnterAsSmb3(r, 0x02, who, 0, "smas_randomizer_check_smb2_contact_coin")) return;
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, Randomizer::CharacterIndex(who));
        const uint8_t coins = Wram(r, 0x075E);
        constexpr uint16_t kCell = 0x0500 + ((0xC0 - 0x20) & 0xF0) + 0x05;
        r.bus.Write8(0x7E0000u | kCell, 0xE9);
        for (int f = 0; f < 120 && g->State().x < 0x70; ++f) r.Frame(Input::kRight);
        std::snprintf(what, sizeof what, "walking through an SMB1 coin (his cherry): SMB1 counts it (%d -> %d) and erases it (%s)", coins, Wram(r, 0x075E),
                      Wram(r, kCell) == 0 ? "yes" : "no");
        Check(Wram(r, 0x075E) == coins + 1 && Wram(r, kCell) == 0, what);
        const uint8_t coins2 = Wram(r, 0x075E);
        bool walked = WalkGuestTo(r, g, 0xE0, true);
        g->Place(0x100, 0xB0, true, Smb1CameraView(r));
        r.Frame(0);
        int bumps = 0;
        for (int f = 0; f < 60; ++f) {
            for (uint32_t slot = 0; slot < 9; ++slot) r.bus.Write8(0x7E0010 + slot, 0x00);
            r.Frame(f < 20 ? Input::kA : 0);
            bumps += static_cast<int>(g->State().bumped.size());
        }
        std::snprintf(what, sizeof what, "his head under SMB1's coin ? block: SMB1 bumps it and pays the coin (%d -> %d)", coins2, Wram(r, 0x075E));
        Check(walked && bumps > 0 && Wram(r, 0x075E) == coins2 + 1, what);
        walked = WalkGuestTo(r, g, 0x120, true);
        g->Place(0x150, 0xB0, true, Smb1CameraView(r));
        r.Frame(0);
        bool spawned = false, grew = false;
        for (int f = 0; f < 60; ++f) {
            for (uint32_t slot = 0; slot < 9; ++slot) r.bus.Write8(0x7E0010 + slot, 0x00);
            r.Frame(f < 20 ? Input::kA : 0);
            spawned = spawned || (Wram(r, 0x0019) != 0 && Wram(r, 0x0025) == 0x2E);
        }
        for (int f = 0; f < 600 && spawned && !grew; ++f) {
            for (uint32_t slot = 0; slot < 9; ++slot) r.bus.Write8(0x7E0010 + slot, 0x00);
            const int mx = Smb1SlotX(r, 9);
            r.Frame(mx > g->State().x ? Input::kRight : Input::kLeft);
            grew = g->DebugPeek(kUpgrades) == 1;
        }
        std::snprintf(what, sizeof what, "SMB1's mushroom is a heart container for him (upgrades %d, HP $%02X: three hearts, full)", g->DebugPeek(kUpgrades),
                      g->DebugPeek(kHP));
        Check(walked && spawned && grew && g->DebugPeek(kHP) == 0x2F, what);
    }
}

// R6.3: SMB2's Mario in SMB3's 1-1: his own movement, riding SMB3's
// Goomba, SMB3's touch costing a heart.
void CheckGuestPlayerSmb2InSmb3() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- R6.3: SMB2's Mario in SMB3's 1-1 --\n");
    char what[300];
    const auto who = Randomizer::Character::Smb2Mario;
    auto w8 = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    // On SMB3's flattened 1-1, his run is SMB2's own.
    {
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 0, "smas_randomizer_check_smb2_in_smb3")) {
            Check(false, "SMB3's 1-1 with SMB2's Mario");
            return;
        }
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, 0);
        const int feetRow = ((w8(r, Ram::Level_Player_YPosLo) | (w8(r, Ram::Level_Player_YPosHi) << 8)) + 0x20) >> 4;
        const uint8_t solid = w8(r, Ram::Global_Map16WallTileAttributeTable);
        for (int f = 0; f < 60; ++f) {
            FlattenSmb3(r, feetRow, solid);
            r.Frame(0);
        }
        auto peek = [&](uint32_t a) { return g->DebugPeek(a); };
        std::vector<uint8_t> history;
        for (uint16_t a : kSmb2History) history.push_back(g->DebugPeek(0x7E0000u | a));
        const int x0 = (peek(0x7E0014) << 8) | peek(0x7E0028);
        const int y0 = static_cast<int16_t>((peek(0x7E001E) << 8) | peek(0x7E0032));
        std::vector<Smb2Sample> guest;
        for (int f = 0; f < kGuestPlayerFrames; ++f) {
            FlattenSmb3(r, feetRow, solid);
            r.Frame(GuestPlayerScript(false, f + 1)); // SMB3 polls the pad in its VBlank
            guest.push_back(Smb2SampleOf(peek, x0, y0));
        }
        r.Shot("guest_player_smb2_in_smb3");
        const auto native = NativeSmb2Run(0, history);
        int same = 0;
        for (size_t i = 0; i < guest.size() && i < native.size(); ++i) same += guest[i] == native[i];
        std::snprintf(what, sizeof what, "on SMB3's flattened 1-1 his run is SMB2's own (%d/%zu frames identical)", same, native.size());
        Check(same == static_cast<int>(native.size()) && !native.empty(), what);
    }
    // SMB3's Goomba: he stands on it and rides it; then its touch from the
    // side costs him a heart.
    {
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 0, "smas_randomizer_check_smb2_in_smb3_ride")) return;
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, 0);
        int k = -1;
        for (int f = 0; f < 600 && k < 0; ++f) {
            r.Frame(g->State().x < 0x60 ? Input::kRight : 0);
            k = Smb3SlotOf(r, 0x72);
        }
        int onTop = 0, minX = 1 << 20, maxX = 0;
        if (k >= 0) {
            g->Place(Smb3SlotX(r, k) - 0x04, Smb3SlotY(r, k) - 0x30, true, Smb3CameraView(r));
            for (int f = 0; f < 120; ++f) {
                r.Frame(0);
                const auto s = g->State();
                if (w8(r, Ram::Level_NorSpr_CurrentStatus + static_cast<uint32_t>(k)) == 0x02 && s.y + 0x20 == Smb3SlotY(r, k) &&
                    std::abs(s.x - Smb3SlotX(r, k)) < 0x10) {
                    ++onTop;
                    minX = std::min(minX, s.x);
                    maxX = std::max(maxX, s.x);
                }
            }
        }
        std::snprintf(what, sizeof what, "dropped onto SMB3's Goomba he stands on it, SMB2's way (%d frames on top, carried %d px), and it lives", onTop,
                      maxX - minX);
        Check(k >= 0 && onTop > 60 && maxX - minX >= 4, what);
        r.Shot("guest_player_smb2_in_smb3_ride");
        // Off it, in its way.
        bool hurt = false;
        for (int f = 0; f < 400 && !hurt && k >= 0; ++f) {
            if (f == 0) g->Place(Smb3SlotX(r, k) - 0x40, 0x180, true, Smb3CameraView(r));
            r.Frame(0);
            hurt = g->DebugPeek(0x7E04C3) == 0x0F;
        }
        std::snprintf(what, sizeof what, "its touch from the side costs him a heart, by SMB2's own damage (HP $%02X), still playing (%s)", g->DebugPeek(0x7E04C3),
                      w8(r, Ram::Level_Player_DeathState) == 0 ? "yes" : "no");
        Check(hurt && w8(r, Ram::Level_Player_DeathState) == 0, what);
    }
}

// R6.3: SMB2 as the host (SMB2U/GuestPlayerHost.cpp): SMB1's Mario in
// SMB2's 4-1 (a horizontal level from its start).
bool EnterSmb2AsGuest(Rig& r, Randomizer::Character who, uint8_t powerUp, const char* dir, uint8_t world = 3, uint8_t level = 0) {
    r.smb2GuestPlayer = static_cast<int8_t>(who);
    r.smb2GuestPowerUp = powerUp;
    r.smb2Character = 0;
    if (!r.Boot(FreshDir(dir))) return false;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x06, world, level);
    for (int f = 0; f < 3000 && r.smb2LevelFrames < 2; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    return r.smb2LevelFrames >= 2;
}

void CheckGuestPlayerSmb2Host() {
    std::printf("\n-- %s%s%s--\n", "R6.3: SMB2 as the host: ", Randomizer::CharacterName(g_guestWho), " in SMB2's 4-1 ");
    char what[300];
    const auto who = g_guestWho;
    auto peekHost = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | a); };
    auto cameraX = [&](Rig& r) { return peekHost(r, 0x04C1) | (peekHost(r, 0x04BF) << 8); };
    {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 0, "smas_randomizer_check_smb2_host")) {
            Check(false, "SMB2's 4-1 with SMB1's Mario");
            return;
        }
        auto* g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        const auto s0 = g->State();
        const int px = peekHost(r, 0x0028) | (peekHost(r, 0x0014) << 8);
        bool ranked = !r.ppu.GuestObjs().empty();
        for (const auto& o : r.ppu.GuestObjs()) ranked = ranked && (o.before == 0x20 || o.bank == Games::Guest::kPlayerGaugeBank); // (his gauge: in front of all)
        std::snprintf(what, sizeof what, "he stands on SMB2's ground (on it: %s, y %d), the proxy with him (x %d / %d), drawn at SMB2's player's rank (%s)",
                      s0.onGround ? "yes" : "no", s0.y, px, s0.x, ranked ? "yes" : "no");
        Check(s0.onGround && px == s0.x && ranked, what);
        r.Shot("guest_player_in_smb2");
        const int cam0 = cameraX(r), x0 = s0.x;
        for (int f = 0; f < 200; ++f) r.Frame(static_cast<uint16_t>(Input::kRight | Input::kY | ((f % 50) < 20 ? Input::kA : 0)));
        std::snprintf(what, sizeof what, "running and jumping: he moves (%d px), SMB2's camera follows him (%d px)", g->State().x - x0, cameraX(r) - cam0);
        Check(g->State().x - x0 > 200 && cameraX(r) - cam0 > 100, what);
        r.Shot("guest_player_in_smb2_run");
    }
    // On SMB2's flattened 4-1, his run is SMB1's own.
    for (uint8_t powerUp : {uint8_t{0}, uint8_t{1}}) {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, powerUp, "smas_randomizer_check_smb2_host_flat")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
        for (int f = 0; f < 30; ++f) {
            FlattenSmb2(r, feetRow);
            r.Frame(0);
        }
        const FlatRun run = GuestFlatRun(r, g, g_guestWho, powerUp, [&] { FlattenSmb2(r, feetRow); }, 0);
        std::snprintf(what, sizeof what, "%s: on SMB2's flattened 4-1 his run is his own game's (%d/%zu frames identical)%s", powerUp ? "big" : "small",
                      run.same, run.total, run.diff.c_str());
        Check(run.Ok(), what);
    }
}

// R6.3: SMB2 as the host, contact: SMB1's Mario and SMB2's Shy Guy.
void CheckGuestPlayerSmb2HostContact() {
    namespace Ram = Games::SMB2U::Ram;
    std::printf("\n-- %s%s%s--\n", "R6.3: SMB2 as the host: ", Randomizer::CharacterName(g_guestWho), " and SMB2's Shy Guy ");
    char what[300];
    const auto who = g_guestWho;
    auto h8 = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | a); };
    auto slotX = [&](Rig& r, uint32_t k) { return h8(r, Ram::NorSpr_XPosLo + k) | (h8(r, Ram::NorSpr_XPosHi + k) << 8); };
    auto slotY = [&](Rig& r, uint32_t k) { return h8(r, Ram::NorSpr_YPosLo + k) | (h8(r, Ram::NorSpr_YPosHi + k) << 8); };
    auto settle = [&](Rig& r, Games::Guest::PlayerEngine* g) {
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        for (int f = 0; f < 20; ++f) r.Frame(0);
    };
    // 4-1's start has an ice bridge overhead: flattened, the ground alone.
    auto flat = [&](Rig& r, Games::Guest::PlayerEngine* g) { return ((g->State().y + 0x20) >> 4) & 0x0F; };
    // Standing on it: SMB2's own sprite puts him on its top, and he rides.
    {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 1, "smas_randomizer_check_smb2_host_ride")) {
            Check(false, "SMB2's 4-1 with SMB1's Mario");
            return;
        }
        auto* g = GuestOf(r);
        settle(r, g);
        const int feetRow = flat(r, g);
        const int feet = g->State().y + 0x20;
        r.cart->Smb2u().GuestSpawnSlot(0, 0x01, static_cast<uint16_t>(g->State().x + 0x30), static_cast<uint16_t>(feet - 0x10));
        FlattenSmb2(r, feetRow, false);
        r.Frame(0);
        g->Place(slotX(r, 0) - 6, feet - 0x38, true, Games::Guest::PlayerHostView{Games::Guest::kSmb2u, h8(r, 0x04C1) | (h8(r, 0x04BF) << 8), 0});
        int onTop = 0, minX = 1 << 20, maxX = 0;
        for (int f = 0; f < 120; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame(0);
            const auto s = g->State();
            if (h8(r, Ram::NorSpr_CurrentStatus) == 0x01 && s.onGround && std::abs(s.y + 0x20 - slotY(r, 0)) <= 6 && std::abs(s.x - slotX(r, 0)) < 0x10) {
                ++onTop;
                minX = std::min(minX, s.x);
                maxX = std::max(maxX, s.x);
            }
        }
        std::snprintf(what, sizeof what, "dropped onto SMB2's Shy Guy he stands on it and rides it, as every player does in SMB2 (%d frames on top, carried %d px)",
                      onTop, maxX - minX);
        Check(onTop > 60, what);
        r.Shot("guest_player_smb2_host_ride");
        // His hands are SMB2's (AP2 2b): Y lifts it, and Y again throws it.
        bool lifted = false;
        for (int f = 0; f < 40 && !lifted; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame(f == 0 ? Input::kY : 0);
            lifted = h8(r, Ram::Player_CarryingSomethingFlag) != 0 && h8(r, Ram::Player_CurrentState) == 0x00 &&
                     h8(r, Ram::Player_CarriedSpriteIndex) == 0x00;
        }
        bool thrown = false;
        for (int f = 0; f < 30 && lifted && !thrown; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame(f == 10 ? Input::kY : 0);
            thrown = h8(r, Ram::Player_CarryingSomethingFlag) == 0 && h8(r, Ram::NorSpr_HasBeenTossedTimer) != 0;
        }
        std::snprintf(what, sizeof what, "SMB2's hands: Y lifts the Shy Guy he stands on (%s), and Y again throws it (%s)",
                      lifted ? "yes" : "no", thrown ? "yes" : "no");
        Check(lifted && thrown, what);
    }
    // Its touch from the side: his own damage (big to small), still playing.
    {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 1, "smas_randomizer_check_smb2_host_hurt")) return;
        auto* g = GuestOf(r);
        settle(r, g);
        const int feet = g->State().y + 0x20;
        r.cart->Smb2u().GuestSpawnSlot(0, 0x01, static_cast<uint16_t>(g->State().x + 0x30), static_cast<uint16_t>(feet - 0x10));
        bool shrank = false, blink = false;
        for (int f = 0; f < 300 && !shrank; ++f) {
            r.Frame(0);
            shrank = g->PowerUp() == 0;
        }
        for (int f = 0; f < 10 && shrank; ++f) {
            r.Frame(0);
            blink = blink || g->State().invulnerable;
        }
        std::snprintf(what, sizeof what, "SMB2's Shy Guy walks into him: small by SMB1's own damage, blinking (%s), still playing (state %d)", blink ? "yes" : "no",
                      h8(r, Ram::Player_CurrentState));
        Check(shrank && blink && h8(r, Ram::Player_CurrentState) == 0x00, what);
    }
    // Fire Mario's fireball knocks it dead.
    {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 2, "smas_randomizer_check_smb2_host_fire")) return;
        auto* g = GuestOf(r);
        settle(r, g);
        const int feetRow = flat(r, g);
        const int feet = g->State().y + 0x20;
        r.cart->Smb2u().GuestSpawnSlot(0, 0x01, static_cast<uint16_t>(g->State().x + 0x50), static_cast<uint16_t>(feet - 0x10));
        bool dead = false;
        for (int f = 0; f < 90 && !dead; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame((f % 16) == 0 ? Input::kY : 0);
            dead = h8(r, Ram::NorSpr_CurrentStatus) == 0x02;
        }
        std::snprintf(what, sizeof what, "fire Mario's fireball knocks SMB2's Shy Guy dead (%s), and he is unhurt (%s)", dead ? "yes" : "no",
                      g->PowerUp() == 2 ? "yes" : "no");
        Check(dead && g->PowerUp() == 2, what);
    }
    // SMB2's items: a heart is one step of his own power-up (plan §8), a
    // star his star.
    for (const uint8_t item : {uint8_t{Games::SMB2U::Def::SpriteID_NorSpr00_RecoveryHeart}, uint8_t{Games::SMB2U::Def::SpriteID_NorSpr45_Star}}) {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 0, "smas_randomizer_check_smb2_host_item")) return;
        auto* g = GuestOf(r);
        settle(r, g);
        const int feetRow = flat(r, g);
        const int feet = g->State().y + 0x20;
        // (a heart rises: on him)
        const int ahead = item == Games::SMB2U::Def::SpriteID_NorSpr00_RecoveryHeart ? 0x04 : 0x30;
        r.cart->Smb2u().GuestSpawnSlot(0, item, static_cast<uint16_t>(g->State().x + ahead), static_cast<uint16_t>(feet - 0x18));
        bool got = false;
        for (int f = 0; f < 90 && !got; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame(Input::kRight);
            got = item == Games::SMB2U::Def::SpriteID_NorSpr45_Star ? g->State().star : g->PowerUp() == 1;
        }
        const bool gone = h8(r, Ram::NorSpr_CurrentStatus) == 0x00;
        if (item == Games::SMB2U::Def::SpriteID_NorSpr45_Star) {
            std::snprintf(what, sizeof what, "SMB2's star is his own star (%s), and it is gone (%s)", got ? "yes" : "no", gone ? "yes" : "no");
        } else {
            std::snprintf(what, sizeof what, "SMB2's heart is one step of his own power-up (small -> %d), and it is gone (%s)", g->PowerUp(),
                          gone ? "yes" : "no");
        }
        Check(got && gone, what);
    }
}

// AP2 2b: another game's character has SMB2's hands in SMB2's levels -- Y
// pulls a patch of grass (the check reported), and throws what he holds; Y on
// sand digs it; standing on a key, Y lifts it (and the locked door is
// SMB2's own: CODE_1287F5 with the key in hand).
void CheckGuestPlayerSmb2Hands() {
    namespace Ram = Games::SMB2U::Ram;
    std::printf("\n-- %s%s%s--\n", "AP2 2b: SMB2's hands for ", Randomizer::CharacterName(g_guestWho), " in SMB2's 4-1 ");
    char what[300];
    const auto who = g_guestWho;
    auto h8 = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | a); };
    // The level buffer's cell (horizontal: $F0 bytes a page, 16 a row).
    auto cell = [](int column, int row) { return 0x7E2000u + static_cast<uint32_t>((column >> 4) * 0xF0 + row * 16 + (column & 0x0F)); };
    auto enter = [&](Rig& r, const char* dir, int& feetRow) -> Games::Guest::PlayerEngine* {
        r.reportChecks = true;
        if (!EnterSmb2AsGuest(r, who, 1, dir)) return nullptr;
        auto* g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        for (int f = 0; f < 20; ++f) r.Frame(0);
        feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
        FlattenSmb2(r, feetRow);
        for (int f = 0; f < 4; ++f) r.Frame(0);
        return g;
    };
    // Grass in the cells he stands in: Y pulls it into his hands.
    {
        Rig r;
        int feetRow = 0;
        auto* g = enter(r, "smas_randomizer_check_smb2_hands_grass", feetRow);
        if (g == nullptr) {
            Check(false, "SMB2's 4-1 with another game's character");
            return;
        }
        const int column = (g->State().x + 8) >> 4;
        for (int c = column - 1; c <= column + 1; ++c) r.bus.Write8(cell(c, feetRow - 1), 0x45);
        r.Frame(0);
        r.checks.clear();
        bool pulling = false, holding = false;
        for (int f = 0; f < 40 && !holding; ++f) {
            r.Frame(f == 0 ? Input::kY : 0);
            pulling = pulling || h8(r, Ram::Player_CurrentState) == Games::SMB2U::Def::PlayerState02_PickupSomething;
            holding = h8(r, Ram::Player_CarryingSomethingFlag) != 0 && h8(r, Ram::Player_CurrentState) == 0x00;
        }
        bool grass = false;
        for (uint32_t id : r.checks) grass = grass || Randomizer::LocationKind(id) == Randomizer::CheckKind::Grass;
        const uint8_t slot = h8(r, Ram::Player_CarriedSpriteIndex);
        bool thrown = false;
        for (int f = 0; f < 30 && holding && !thrown; ++f) {
            r.Frame(f == 10 ? Input::kY : 0);
            thrown = h8(r, Ram::Player_CarryingSomethingFlag) == 0 && h8(r, Ram::NorSpr_HasBeenTossedTimer + slot) != 0;
        }
        std::snprintf(what, sizeof what, "%s: Y on grass pulls it (SMB2's pick-up: %s, in his hands: %s, the check: %s), Y again throws it (%s)",
                      Randomizer::CharacterName(who), pulling ? "yes" : "no", holding ? "yes" : "no", grass ? "yes" : "no", thrown ? "yes" : "no");
        Check(pulling && holding && grass && thrown, what);
        r.Shot("guest_player_smb2_hands_grass");
    }
    // Sand under his feet: Y digs it out. (CODE_1287CE digs only with his X
    // in a cell's first 12 pixels: he is put at a cell's left edge.)
    {
        Rig r;
        int feetRow = 0;
        auto* g = enter(r, "smas_randomizer_check_smb2_hands_sand", feetRow);
        if (g == nullptr) return;
        const int column = (g->State().x + 8) >> 4;
        g->Place(column * 16, g->State().y, true, Games::Guest::PlayerHostView{Games::Guest::kSmb2u, h8(r, 0x04C1) | (h8(r, 0x04BF) << 8), 0});
        for (int c = column - 1; c <= column + 1; ++c) r.bus.Write8(cell(c, feetRow), 0x9D);
        for (int f = 0; f < 4; ++f) r.Frame(0);
        bool dug = false;
        for (int f = 0; f < 40 && !dug; ++f) {
            r.Frame(f == 0 ? Input::kY : 0);
            for (int c = column - 1; c <= column + 1; ++c) dug = dug || r.bus.Read8(cell(c, feetRow)) == 0x40;
        }
        std::snprintf(what, sizeof what, "%s: Y on sand digs it out (%s)", Randomizer::CharacterName(who), dug ? "yes" : "no");
        Check(dug, what);
    }
    // A key: standing on it, Y lifts it.
    {
        Rig r;
        int feetRow = 0;
        auto* g = enter(r, "smas_randomizer_check_smb2_hands_key", feetRow);
        if (g == nullptr) return;
        const int feet = g->State().y + 0x20;
        r.cart->Smb2u().GuestSpawnSlot(0, Games::SMB2U::Def::SpriteID_NorSpr3D_Key, static_cast<uint16_t>(g->State().x + 0x20),
                                       static_cast<uint16_t>(feet - 0x10));
        r.Frame(0);
        const int kx = h8(r, Ram::NorSpr_XPosLo) | (h8(r, Ram::NorSpr_XPosHi) << 8);
        g->Place(kx, feet - 0x38, true, Games::Guest::PlayerHostView{Games::Guest::kSmb2u, h8(r, 0x04C1) | (h8(r, 0x04BF) << 8), 0});
        for (int f = 0; f < 40; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame(0);
        }
        bool key = false;
        for (int f = 0; f < 40 && !key; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame(f == 0 ? Input::kY : 0);
            key = h8(r, Ram::Player_CarryingSomethingFlag) != 0 &&
                  h8(r, Ram::NorSpr_SpriteID + h8(r, Ram::Player_CarriedSpriteIndex)) == Games::SMB2U::Def::SpriteID_NorSpr3D_Key;
        }
        std::snprintf(what, sizeof what, "%s: standing on a key, Y lifts it (%s)", Randomizer::CharacterName(who), key ? "yes" : "no");
        Check(key, what);
    }
}

// R6.5: an SMB3 host's water, a band of it over SMB3's flattened 1-1 (the
// plains' water tile, CODE_23C4BA's): he swims there by his own game's rules
// (SMB2's characters by the host side's), strokes lift him, and stroking out
// of the surface he hops clear of it, as SMB3's player does.
void CheckGuestPlayerSmb3Water() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- %s%s%s--\n", "R6.5: an SMB3 host's water: ", Randomizer::CharacterName(g_guestWho), " ");
    char what[300];
    auto w8 = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    Rig r;
    if (!EnterSmb3AsGuest(r, g_guestWho, 1, "smas_randomizer_check_smb3_water")) {
        Check(false, "SMB3's 1-1 with another game's character");
        return;
    }
    auto* g = GuestOf(r);
    for (int f = 0; f < 60; ++f) r.Frame(0);
    const int py = static_cast<int16_t>(w8(r, Ram::Level_Player_YPosLo) | (w8(r, Ram::Level_Player_YPosHi) << 8));
    const int feetRow = (py + 0x20) >> 4;
    const uint8_t solid = w8(r, Ram::Global_Map16WallTileAttributeTable);
    // The plains' water tile: page 3, above DATA_21AD84's threshold, below the floor.
    const uint8_t group = static_cast<uint8_t>(w8(r, 0x0560));
    uint8_t water = 0;
    for (int t = r.bus.Read8(0x21AD84 + group * 4u + 3) + 1; t < w8(r, Ram::Global_Map16FloorTileAttributeTable + 3) && water == 0; ++t) {
        if (t != 0xD7 && t != 0xE0 && t != 0xE1) water = static_cast<uint8_t>(t);
    }
    const int surfaceRow = feetRow - 6;
    auto stage = [&] {
        FlattenSmb3(r, feetRow, solid);
        for (uint32_t screen = 0; screen < 4; ++screen) {
            const uint32_t base = r.bus.Read8(0x218200 + screen * 2) | (r.bus.Read8(0x218201 + screen * 2) << 8);
            for (int row = surfaceRow; row < feetRow; ++row) {
                const uint32_t rowBase = (row >= 16 ? 0x100u : 0u) + ((static_cast<uint32_t>(row) * 16) & 0xF0);
                for (uint32_t c = 0; c < 16; ++c) r.bus.Write8(0x7E0000u | ((base + rowBase + c) & 0xFFFF), water);
            }
        }
    };
    for (int f = 0; f < 40; ++f) {
        stage();
        r.Frame(0);
    }
    // Strokes: the jump button every 12 frames.
    const int low = g->State().y;
    int high = low;
    bool swimming = false;
    for (int f = 0; f < 60; ++f) {
        stage();
        r.Frame((f % 12) < 2 ? Input::kA : 0);
        swimming = swimming || GuestSwimming(g);
        high = std::min(high, g->State().y);
    }
    const bool stroked = high < low - 0x10;
    // Out of the surface: stroking up with the button held at the top.
    int top = g->State().y;
    for (int f = 0; f < 180; ++f) {
        stage();
        r.Frame((f % 10) < 6 ? Input::kA : 0);
        top = std::min(top, g->State().y);
    }
    const int surfaceY = surfaceRow * 16;
    const bool hopped = top + 0x20 <= surfaceY - 0x10; // (a stroke alone never lifts his feet out)
    r.Shot("guest_player_smb3_water");
    std::snprintf(what, sizeof what,
                  "%s in an SMB3 host's water (tile $%02X): swims (%s), strokes lift him (%d -> %d), and he hops out of the surface "
                  "(feet %d px above it)",
                  Randomizer::CharacterName(g_guestWho), water,
                  GuestIsSmb2() ? "the host side's" : swimming ? "his own game's" : "NO", low, high, surfaceY - (top + 0x20));
    Check(water != 0 && (swimming || GuestIsSmb2()) && stroked && hopped, what);
}

// R6.5: SMB2's and SMB3's ice and conveyors under another game's character,
// on a flattened level whose floor row is staged: on ice he takes longer to
// stop for his speed (frames to a standstill per pixel a frame at the
// release), and a conveyor carries him a pixel a frame either way. SMB3's
// tile group is staged with the row: $0B for its ice, $01 (a fortress, belt
// tiles $34/$35) for its conveyors.
void CheckGuestPlayerSurfaces(bool smb3Host) {
    namespace Ram3 = Games::SMB3::Ram;
    const char* host = smb3Host ? "SMB3" : "SMB2";
    std::printf("\n-- R6.5: %s's ice and conveyors: %s --\n", host, Randomizer::CharacterName(g_guestWho));
    char what[300];
    Rig r;
    if (!(smb3Host ? EnterSmb3AsGuest(r, g_guestWho, 0, "smas_randomizer_check_surfaces3")
                   : EnterSmb2AsGuest(r, g_guestWho, 0, "smas_randomizer_check_surfaces2"))) {
        Check(false, smb3Host ? "SMB3's 1-1 with another game's character" : "SMB2's 4-1 with another game's character");
        return;
    }
    auto* g = GuestOf(r);
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
    for (int f = 0; f < 30; ++f) r.Frame(0);
    const int feetRow = (g->State().y + 0x20) >> 4;
    const uint8_t solid = smb3Host ? w8(Ram3::Global_Map16WallTileAttributeTable) : 0x2C;
    // SMB3: a tile its 1-1 thresholds stand on (a floor), from a list.
    auto floorTile = [&](std::initializer_list<int> tiles) {
        for (const int t : tiles) {
            if (t >= w8(Ram3::Global_Map16FloorTileAttributeTable + (t >> 6))) return static_cast<uint8_t>(t);
        }
        return uint8_t{0};
    };
    uint8_t group = 0x00;
    auto stage = [&](uint8_t floor) {
        if (smb3Host) {
            FlattenSmb3(r, feetRow, solid);
            for (uint32_t screen = 0; screen < 4; ++screen) {
                const uint32_t base = r.bus.Read8(0x218200 + screen * 2) | (r.bus.Read8(0x218201 + screen * 2) << 8);
                const uint32_t rowBase = (feetRow >= 16 ? 0x100u : 0u) + ((static_cast<uint32_t>(feetRow) * 16) & 0xF0);
                for (uint32_t c = 0; c < 16; ++c) r.bus.Write8(0x7E0000u | ((base + rowBase + c) & 0xFFFF), floor);
            }
            r.bus.Write8(0x7E0000u | Ram3::Global_TilesetFromHeader, static_cast<uint8_t>(group + 1)); // (CODE_23BFA7: $0560 from DATA_21E945, the tileset less one)
        } else {
            FlattenSmb2(r, feetRow & 0x0F);
            for (uint32_t page = 0; page < 11; ++page) {
                for (uint32_t c = 0; c < 16; ++c) r.bus.Write8(0x7E2000 + page * 0xF0 + static_cast<uint32_t>(feetRow & 0x0F) * 16 + c, floor);
            }
        }
    };
    // Run right for 60 frames, let go: frames to a standstill per pixel a
    // frame he was moving at.
    auto stopping = [&](uint8_t floor, double& speedOut) {
        for (int f = 0; f < 20; ++f) {
            stage(floor);
            r.Frame(0);
        }
        int x8 = 0;
        for (int f = 0; f < 60; ++f) {
            stage(floor);
            if (f == 52) x8 = g->State().x;
            r.Frame(static_cast<uint16_t>(Input::kRight | Input::kY));
        }
        const double speed = (g->State().x - x8) / 8.0;
        int still = 0, frames = 0;
        for (; frames < 400 && still < 6; ++frames) {
            stage(floor);
            const int x = g->State().x;
            r.Frame(0);
            still = g->State().x == x ? still + 1 : 0;
        }
        speedOut = speed;
        return speed > 0 ? (frames - still) / speed : 0.0;
    };
    auto carried = [&](uint8_t floor) {
        for (int f = 0; f < 20; ++f) {
            stage(floor);
            r.Frame(0);
        }
        const int x0 = g->State().x;
        for (int f = 0; f < 60; ++f) {
            stage(floor);
            r.Frame(0);
        }
        return g->State().x - x0;
    };
    // Ice.
    group = 0x0B;
    const uint8_t ice = smb3Host ? floorTile({0x22, 0x23, 0x24, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x4A, 0x4B, 0x4C, 0x55, 0x56}) : 0x26;
    double plainSpeed = 0, iceSpeed = 0;
    const double plain = stopping(solid, plainSpeed);
    const double slick = stopping(ice, iceSpeed);
    std::snprintf(what, sizeof what,
                  "on %s's ice (tile $%02X) he takes longer to stop: %.1f frames per px/frame (from %.2f px/frame) against %.1f on its ground (from %.2f)",
                  host, ice, slick, iceSpeed, plain, plainSpeed);
    Check(ice != 0 && plain > 0 && slick > plain * 1.4, what);
    // Conveyors.
    group = 0x01;
    const uint8_t right = smb3Host ? 0x35 : 0x61, left = smb3Host ? 0x34 : 0x60;
    const int still = carried(solid), toRight = carried(right), toLeft = carried(left);
    r.Shot(smb3Host ? "guest_player_smb3_conveyor" : "guest_player_smb2_conveyor");
    std::snprintf(what, sizeof what, "%s's conveyors carry him (60 frames: $%02X %+d px, $%02X %+d px, its ground %+d px)", host, right,
                  toRight, left, toLeft, still);
    Check(toRight >= 50 && toRight <= 70 && toLeft <= -50 && toLeft >= -70 && still == 0, what);
}

// R6.5: a guest player's own gauge. SMB2's characters bring their hearts
// (SMB2U_DrawHealthCounter run on their own machine: X 8, Y $28 down, $82
// full and $80 empty), here in SMB3's 1-1, and a hit empties one; SMB3's
// bring their P-meter (CODE_29E86A's arrows and P, at the bottom-left from
// the gauge bank), here in SMB2's flattened 4-1, filling as he runs; and
// SMB2 as the host hides its own hearts, which are not his.
void CheckGuestPlayerGauges() {
    using Randomizer::Character;
    namespace G = Games::Guest;
    std::printf("\n-- R6.5: guest players' gauges --\n");
    char what[300];
    const auto saved = g_guestWho;
    {
        g_guestWho = Character::Smb2Peach;
        Rig r;
        if (!EnterSmb3AsGuest(r, g_guestWho, 0, "smas_randomizer_check_gauge_hearts")) {
            Check(false, "SMB3's 1-1 with SMB2's Peach");
        } else {
            auto* g = GuestOf(r);
            for (int f = 0; f < 60; ++f) r.Frame(0);
            auto hearts = [&] {
                std::vector<uint16_t> tiles;
                for (const auto& o : r.ppu.GuestObjs()) {
                    if (o.bank == G::PlayerBankFor(G::kSmb2u) && o.before == 0x00 && o.x == 8 && o.large) tiles.push_back(o.tile);
                }
                return tiles;
            };
            const auto before = hearts();
            const uint8_t* vram = r.ppu.DebugGuestBankVram(G::PlayerBankFor(G::kSmb2u));
            int ink = 0;
            for (uint32_t b = 0; vram && b < 0x40; ++b) ink += vram[0xC000 + 0x82 * 0x20 + b] != 0;
            g->Hurt();
            for (int f = 0; f < 4; ++f) r.Frame(0);
            const auto after = hearts();
            r.Shot("guest_player_gauge_hearts");
            auto list = [](const std::vector<uint16_t>& v) {
                std::string t;
                for (uint16_t x : v) {
                    char b[8];
                    std::snprintf(b, sizeof b, "%s$%02X", t.empty() ? "" : " ", x);
                    t += b;
                }
                return t;
            };
            std::snprintf(what, sizeof what, "SMB2's Peach in SMB3's 1-1 shows her own hearts (%s), drawn from her bank (%d bytes of the full heart), and a hit empties one (%s)",
                          list(before).c_str(), ink, list(after).c_str());
            Check(before == std::vector<uint16_t>{0x82, 0x82} && ink > 8 && after == std::vector<uint16_t>{0x82, 0x80}, what);
            // SMB3's status bar is its proxy's: blank while she plays, there
            // without a guest. Lit pixels in its rows and in the play area.
            // (A frame first: a render's split leaves the display blanked until
            // the next frame's VBlank, as on the console.)
            auto lit = [](Rig& rig, int& bar, int& play) {
                rig.Frame(0);
                std::vector<uint32_t> fb(256 * 224);
                rig.ppu.RenderFrame(fb.data(), rig.bus, rig.hdma, rig.irq);
                auto count = [&](int top, int bottom) {
                    int n = 0;
                    for (int y = top; y < bottom; ++y) {
                        for (int x = 0; x < 256; ++x) n += (fb[static_cast<size_t>(y * 256 + x)] & 0xFFFFFF) != 0;
                    }
                    return n;
                };
                bar = count(200, 220);
                play = count(40, 180);
            };
            int barGuest = 0, playGuest = 0, barNative = -1, playNative = 0;
            lit(r, barGuest, playGuest);
            Rig native;
            if (native.Boot(FreshDir("smas_randomizer_check_gauge_native")) && EnterSmb3OneOne(native)) {
                for (int f = 0; f < 60; ++f) native.Frame(0);
                lit(native, barNative, playNative);
            }
            std::snprintf(what, sizeof what,
                          "SMB3's status bar is hidden while she plays (%d lit pixels in its rows; the play area %d), and shown without a guest (%d)",
                          barGuest, playGuest, barNative);
            Check(barGuest == 0 && playGuest > 5000 && barNative > 1000, what);
        }
    }
    {
        g_guestWho = Character::Smb3Mario;
        Rig r;
        if (!EnterSmb2AsGuest(r, g_guestWho, 0, "smas_randomizer_check_gauge_pmeter")) {
            Check(false, "SMB2's 4-1 with SMB3's Mario");
        } else {
            auto* g = GuestOf(r);
            for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
            const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
            for (int f = 0; f < 20; ++f) {
                FlattenSmb2(r, feetRow);
                r.Frame(0);
            }
            auto meter = [&](int& full, int& pLit, int& count) {
                full = pLit = count = 0;
                for (const auto& o : r.ppu.GuestObjs()) {
                    if (o.bank != G::kPlayerGaugeBank || o.before != 0x00) continue;
                    ++count;
                    full += o.tile == 0;
                    pLit += o.tile == 4;
                }
            };
            int full0 = 0, lit0 = 0, count0 = 0;
            meter(full0, lit0, count0);
            int fullMax = 0, litSeen = 0, count = 0;
            for (int f = 0; f < 200; ++f) {
                FlattenSmb2(r, feetRow);
                r.Frame(static_cast<uint16_t>(Input::kRight | Input::kY));
                int full = 0, lit = 0;
                meter(full, lit, count);
                fullMax = std::max(fullMax, full);
                litSeen += lit != 0;
            }
            r.Shot("guest_player_gauge_pmeter");
            bool hostHearts = false;
            for (uint32_t e = 0; e < 4; ++e) hostHearts = hostHearts || r.bus.Read8(0x7E0801 + e * 4) != 0xF0;
            std::snprintf(what, sizeof what,
                          "SMB3's Mario in SMB2's 4-1 shows his P-meter (%d tiles; standing: %d arrows lit), filling as he runs (%d arrows, the P lit on %d frames)",
                          count0, full0, fullMax, litSeen);
            Check(count0 == 8 && full0 == 0 && fullMax == 6 && litSeen > 10, what);
            std::snprintf(what, sizeof what, "and SMB2's own hearts, its proxy's, are hidden (%s)", hostHearts ? "NO" : "yes");
            Check(!hostHearts, what);
        }
    }
    g_guestWho = saved;
}

// The other guests in SMB2's 4-1: each stands, runs and scrolls it.
void CheckGuestPlayerSmb2HostOthers() {
    std::printf("\n-- R6.3: SMB2 as the host: the other games' characters in SMB2's 4-1 --\n");
    char what[300];
    auto peekHost = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | a); };
    auto cameraX = [&](Rig& r) { return peekHost(r, 0x04C1) | (peekHost(r, 0x04BF) << 8); };
    for (const auto who : {Randomizer::Character::Smb3Mario, Randomizer::Character::Smb3Luigi, Randomizer::Character::SmbllLuigi}) {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 1, "smas_randomizer_check_smb2_host_others")) {
            Check(false, "SMB2's 4-1 with another game's character");
            continue;
        }
        auto* g = r.cart->DebugGuestDirector().PlayerFor(Randomizer::CharacterGame(who), Randomizer::CharacterIndex(who));
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        const auto s0 = g->State();
        const int px = peekHost(r, 0x0028) | (peekHost(r, 0x0014) << 8);
        const bool drawn = !r.ppu.GuestObjs().empty();
        const int cam0 = cameraX(r), x0 = s0.x;
        for (int f = 0; f < 200; ++f) r.Frame(static_cast<uint16_t>(Input::kRight | Input::kY | ((f % 50) < 20 ? Input::kA : 0)));
        std::snprintf(what, sizeof what, "%s: stands on SMB2's ground (%s), the proxy with him (x %d / %d), drawn (%s), runs (%d px) and SMB2's camera follows (%d px)",
                      Randomizer::CharacterName(who), s0.onGround ? "yes" : "no", px, s0.x, drawn ? "yes" : "no", g->State().x - x0, cameraX(r) - cam0);
        Check(s0.onGround && px == s0.x && drawn && g->State().x - x0 > 200 && cameraX(r) - cam0 > 100, what);
    }
}

// SMB2U's transitions with a guest player: a vine grabbed with Up, a door
// entered with Up, a vase entered with Down, a pit.
void CheckGuestPlayerSmb2HostTransitions() {
    namespace Ram = Games::SMB2U::Ram;
    std::printf("\n-- %s%s%s--\n", "R6.3: SMB2 as the host: ", Randomizer::CharacterName(g_guestWho), " through SMB2's vines, doors, vases and pits ");
    char what[300];
    const auto who = g_guestWho;
    auto h8 = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | a); };
    auto proxyX = [&](Rig& r) { return h8(r, 0x0028) | (h8(r, 0x0014) << 8); };
    auto proxyY = [&](Rig& r) { return h8(r, 0x0032) | (h8(r, 0x001E) << 8); };
    // A tile of the flattened 4-1 (a horizontal level: a page is $F0 cells).
    auto put = [&](Rig& r, int x, int row, uint8_t tile) {
        r.bus.Write8(0x7E2000u + static_cast<uint32_t>((x >> 8) * 0xF0 + row * 16 + ((x >> 4) & 0x0F)), tile);
    };
    // Into 4-1 (or another level), settled on its ground: his feet row.
    auto enter = [&](Rig& r, const char* dir, uint8_t powerUp, Games::Guest::PlayerEngine*& g, uint8_t world = 3) {
        if (!EnterSmb2AsGuest(r, who, powerUp, dir, world)) return -1;
        g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        for (int f = 0; f < 20; ++f) r.Frame(0);
        return ((g->State().y + 0x20) >> 4) & 0x0F;
    };
    // A vine: Up grabs it by SMB2's own collision, and SMB2's climbing
    // carries him up it, drawn in his own climbing pose.
    {
        Rig r;
        Games::Guest::PlayerEngine* g = nullptr;
        const int feetRow = enter(r, "smas_randomizer_check_smb2_host_vine", 0, g);
        if (feetRow < 0) {
            Check(false, "SMB2's 4-1 with SMB1's Mario");
            return;
        }
        const int vineX = ((g->State().x + 0x30) & ~0x0F);
        bool grabbed = false;
        int y0 = 0, climbed = 0, posed = 0, frames = 0;
        for (int f = 0; f < 200; ++f) {
            if (!grabbed) {
                FlattenSmb2(r, feetRow);
                for (int row = 1; row < feetRow; ++row) put(r, vineX, row, 0x80);
            }
            r.Frame(static_cast<uint16_t>(Input::kUp | (grabbed ? 0 : Input::kRight)));
            if (!grabbed && h8(r, Ram::Player_CurrentState) == 0x01) {
                grabbed = true;
                y0 = g->State().y;
            }
            if (grabbed && h8(r, Ram::Player_CurrentState) == 0x01) {
                ++frames;
                climbed = y0 - g->State().y;
                posed += GuestPose(g) == GuestClimbPose(r, g) && g->State().x == proxyX(r) && g->State().y == proxyY(r);
            }
        }
        std::snprintf(what, sizeof what, "Up on SMB2's vine: grabbed (%s), SMB2 climbs him up it (%d px), in his own climbing pose where SMB2's player is (%d/%d frames)",
                      grabbed ? "yes" : "no", climbed, posed, frames);
        Check(grabbed && climbed > 32 && frames > 0 && posed == frames, what);
        r.Shot("guest_player_smb2_host_vine");
    }
    // A door: Up in front of it, and SMB2 takes him through; afterwards
    // his own step has him again.
    {
        Rig r;
        Games::Guest::PlayerEngine* g = nullptr;
        const int feetRow = enter(r, "smas_randomizer_check_smb2_host_door", 0, g);
        if (feetRow < 0) return;
        const int doorX = (g->State().x + 0x20) & ~0x0F;
        bool locked = false, back = false;
        const uint8_t sublevel0 = h8(r, Ram::Level_CurrentSublevelOfLevel);
        int movedAfter = 0;
        for (int f = 0; f < 600 && !back; ++f) {
            FlattenSmb2(r, feetRow, !locked); // (through the door too, a staged door having no room of its own; its sprite kept)
            if (!locked) {
                put(r, doorX, feetRow - 1, 0x51);
                put(r, doorX, feetRow - 2, 0x51);
            }
            const bool atDoor = !locked && std::abs(g->State().x - doorX) < 2;
            r.Frame(static_cast<uint16_t>(locked ? 0 : atDoor ? ((f % 2) ? Input::kUp : 0) : (g->State().x < doorX ? Input::kRight : Input::kLeft)));
            locked = locked || h8(r, Ram::Player_PlayerLocked) != 0;
            if (locked && h8(r, Ram::Player_PlayerLocked) == 0 && h8(r, Ram::Player_CurrentState) == 0 && g->State().onGround &&
                g->State().x == proxyX(r) && g->State().y == proxyY(r)) {
                const int x0 = g->State().x;
                for (int k = 0; k < 30; ++k) r.Frame(Input::kRight);
                movedAfter = g->State().x - x0;
                back = true;
            }
        }
        std::snprintf(what, sizeof what, "Up at SMB2's door: SMB2 takes him through (%s, sublevel %d -> %d), and he runs on the other side (%d px)",
                      locked ? "yes" : "no", sublevel0, h8(r, Ram::Level_CurrentSublevelOfLevel), movedAfter);
        Check(locked && back && movedAfter > 8, what);
        r.Shot("guest_player_smb2_host_door");
    }
    // A vase: Down on it (small SMB1 Mario cannot duck: to SMB2 he does),
    // and SMB2 sinks him into it and into the vase's room. In 2-1, one of
    // the six levels with vases: a vase staged in 4-1 never finishes
    // loading its room, for SMB2's own Mario too (not traced further).
    {
        Rig r;
        Games::Guest::PlayerEngine* g = nullptr;
        const int feetRow = enter(r, "smas_randomizer_check_smb2_host_vase", 0, g, 1);
        if (feetRow < 0) return;
        const int vaseX = (g->State().x + 0x20) & ~0x0F;
        bool sank = false, inside = false;
        for (int f = 0; f < 400 && !inside; ++f) {
            if (!sank) {
                FlattenSmb2(r, feetRow);
                put(r, vaseX, feetRow, 0x6E);
            }
            const bool atVase = !sank && std::abs(g->State().x - vaseX) < 2;
            r.Frame(static_cast<uint16_t>(sank ? 0 : atVase ? Input::kDown : (g->State().x < vaseX ? Input::kRight : Input::kLeft)));
            sank = sank || h8(r, Ram::Player_CurrentState) == 0x04;
            inside = h8(r, Ram::Player_InsideGenericVaseOrSubspaceFlag) == 0x01 && h8(r, Ram::Player_CurrentState) == 0x00 &&
                     h8(r, Ram::Player_PlayerLocked) == 0;
        }
        int onGround = 0;
        for (int f = 0; f < 120 && inside; ++f) {
            r.Frame(0);
            onGround += g->State().onGround;
        }
        std::snprintf(what, sizeof what, "Down on SMB2's vase: he sinks into it (%s) and stands in the vase's room (%s, on its floor %d/120 frames)",
                      sank ? "yes" : "no", inside ? "yes" : "no", onGround);
        Check(sank && inside && onGround > 60, what);
        r.Shot("guest_player_smb2_host_vase");
    }
    // Quicksand (2-1: worlds 2 and 6 have it): deep quicksand ($93) down to
    // the level's bottom, jumped into. He never drops through it as through
    // air -- SMB3's players sink in it by their own game's quicksand
    // (CODE_23DD2E; as in SMB3, walked into from the ground beside it they
    // stop at its edge), SMB1's stand on it -- and jumping takes him out.
    {
        Rig r;
        Games::Guest::PlayerEngine* g = nullptr;
        const int feetRow = enter(r, "smas_randomizer_check_smb2_host_quicksand", 0, g, 1);
        if (feetRow < 0) return;
        const int sandX = (g->State().x + 0x40) & ~0x0F, groundY = g->State().y;
        auto stage = [&] {
            FlattenSmb2(r, feetRow);
            for (int c = 0; c < 7; ++c)
                for (int row = feetRow; row < 15; ++row) put(r, sandX + c * 16, row, 0x93);
        };
        bool in = false;
        for (int f = 0; f < 200 && !in; ++f) {
            stage();
            const bool jump = g->State().x >= sandX - 0x28 && g->State().x < sandX + 0x10;
            r.Frame(static_cast<uint16_t>(Input::kRight | (jump ? Input::kB : 0)));
            // On it: at the ground's height or below (in SMB3's quicksand he
            // counts as in the air).
            in = g->State().y >= groundY && g->State().x >= sandX + 0x08 && g->State().x < sandX + 0x58;
        }
        const int y0 = g->State().y;
        int deepest = y0;
        for (int f = 0; f < 30; ++f) {
            stage();
            r.Frame(0);
            deepest = std::max(deepest, g->State().y);
        }
        const int sunk = deepest - y0, before = g->State().y;
        int highest = before;
        for (int f = 0; f < 60; ++f) {
            stage();
            r.Frame(f % 4 == 0 ? Input::kB : 0); // (SMB3's way out: a hop a press)
            highest = std::min(highest, g->State().y);
        }
        std::snprintf(what, sizeof what, "%s jumps onto SMB2's quicksand: over 30 frames he goes down %d pixels (not through it), and jumping lifts him %d",
                      Randomizer::CharacterName(who), sunk, before - highest);
        Check(in && sunk < 16 && before - highest >= 8, what);
        r.Shot("guest_player_smb2_host_quicksand");
    }
    // A pit: he falls into it, and it is SMB2's death, in his own dying pose.
    {
        Rig r;
        Games::Guest::PlayerEngine* g = nullptr;
        const int feetRow = enter(r, "smas_randomizer_check_smb2_host_pit", 1, g);
        if (feetRow < 0) return;
        const int pitX = (g->State().x + 0x30) & ~0x0F;
        bool dead = false;
        int dyingPosed = 0, deadFrames = 0;
        for (int f = 0; f < 300; ++f) {
            if (!dead) {
                FlattenSmb2(r, feetRow);
                for (int c = 0; c < 3; ++c)
                    for (int row = feetRow; row < 15; ++row) put(r, pitX + c * 16, row, 0x40);
            }
            r.Frame(static_cast<uint16_t>(dead ? 0 : Input::kRight));
            if (h8(r, Ram::Player_CurrentState) == 0x07) {
                dead = true;
                ++deadFrames;
                dyingPosed += g->State().x == proxyX(r);
            }
        }
        std::snprintf(what, sizeof what, "into a pit: SMB2's death (%s), he goes with it (%d/%d frames where SMB2's player is), small again (%s)",
                      dead ? "yes" : "no", dyingPosed, deadFrames, g->PowerUp() == 0 ? "yes" : "no");
        Check(dead && deadFrames > 0 && dyingPosed == deadFrames && g->PowerUp() == 0, what);
        r.Shot("guest_player_smb2_host_pit");
    }
}

// R6.3's done-when: every character in every other game's levels, through
// R6.0-R6.2's scripts for that host (--only guestmatrix; long, so not in the
// default run). SMB1's own characters are native there, and so on.
void CheckGuestPlayerMatrix() {
    using C = Randomizer::Character;
    const C saved = g_guestWho;
    for (C who : {C::Smb1Mario, C::Smb1Luigi, C::SmbllMario, C::SmbllLuigi, C::Smb2Mario, C::Smb2Luigi, C::Smb2Toad, C::Smb2Peach, C::Smb3Mario,
                  C::Smb3Luigi}) {
        g_guestWho = who;
        const uint8_t game = Randomizer::CharacterGame(who);
        const int failures = g_failures;
        std::printf("\n==== the matrix: %s ====\n", Randomizer::CharacterName(who));
        if (game != 0) { // in SMB1's levels
            if (GuestIsSmb2()) {
                CheckGuestPlayerSmb2Contact();
            } else {
                CheckGuestPlayerContact();
                CheckGuestPlayerAttack(2, "fire: his fireball", "guest_player_matrix_fireball");
            }
            CheckGuestPlayerTransitions();
            CheckGuestPlayerHostMotions();
        }
        if (game != 1) CheckGuestPlayerLostLevels();
        if (game != 3) {
            CheckGuestPlayerSmb3Host();
            CheckGuestPlayerSmb3Contact();
            CheckGuestPlayerSmb3Transitions();
            CheckGuestPlayerSmb3Water();
            CheckGuestPlayerSurfaces(true);
        }
        if (game != 2) {
            CheckGuestPlayerSmb2Host();
            CheckGuestPlayerSmb2HostContact();
            CheckGuestPlayerSmb2HostTransitions();
            CheckGuestPlayerSmb2Hands();
            CheckGuestPlayerSurfaces(false);
        }
        std::printf("==== %s: %d failure(s) ====\n", Randomizer::CharacterName(who), g_failures - failures);
    }
    CheckGuestPlayerGauges();
    g_guestWho = saved;
}

bool EnterSmb3DetourAsGuest(Rig& r, const char* dir, int who, uint8_t mapPowerUp, uint16_t smb1Level = 0);

// R6.4: "always play as" another game's character -- the setting accepted,
// his power-up kept in a file without his game, and in play a guest player
// in the other games' levels and himself in his own.
void CheckAlwaysPlayAs() {
    using Randomizer::Character;
    std::printf("\n-- R6.4: always play as another game's character --\n");
    char what[300];
    auto recordFor = [](uint8_t game, const Randomizer::GameSettings& options, uint64_t seed) {
        return Randomizer::GenerateRun(Randomizer::SeedSettings(static_cast<uint8_t>(1u << game), false, options, 0), seed)[0];
    };
    Randomizer::GameSettings as;
    as.playAs = 1 + static_cast<uint8_t>(Character::Smb3Mario);
    Check(Randomizer::SettingsAvailable(0, as) && Randomizer::SettingsAvailable(3, as),
          "the setting is accepted in every game (his own natively, the others' with him as a guest)");
    {
        const Randomizer::Record smb1 = recordFor(0, as, 5);
        Check(Randomizer::GuestPlayer(smb1, 0) == Character::Smb3Mario && !Randomizer::GuestPlayer(smb1, 3) &&
                  Randomizer::SlotCharacter(smb1, 0, 3) == Character::Smb3Mario,
              "GuestPlayer: SMB3 Mario is SMB1's guest, and in SMB3 he is SMB3's own player");
        // His power-up in a file whose run has no SMB3: the first record's guest part.
        Randomizer::Store store;
        store.Put(0, smb1);
        store.SetPowerUp(0, Character::Smb1Mario, 1);
        const bool stored = store.SetPowerUp(0, Character::Smb3Mario, 2);
        const std::vector<uint8_t>& profiles = store.Find(0, 0)->profiles;
        const size_t at = 1 + Randomizer::CharactersOf(0).size() + static_cast<size_t>(Character::Smb3Mario);
        std::snprintf(what, sizeof what,
                      "a file without SMB3 keeps SMB3 Mario's power-up in its SMB1 record's guest part (stored %s, %d at byte %zu), "
                      "SMB1 Mario's own untouched (%d)",
                      stored ? "yes" : "no", store.PowerUp(0, Character::Smb3Mario), at, store.PowerUp(0, Character::Smb1Mario));
        Check(stored && store.PowerUp(0, Character::Smb3Mario) == 2 && profiles.size() == at + 1 && profiles[at] == 2 &&
                  store.PowerUp(0, Character::Smb1Mario) == 1 && profiles[1] == 1,
              what);
        Randomizer::Store none;
        Check(!none.SetPowerUp(0, Character::Smb3Mario, 2) && none.PowerUp(0, Character::Smb3Mario) == 0,
              "a file with no record at all keeps nothing");
    }
    // In play: an SMB1 seed, always SMB3 Mario, his profile big.
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.Boot(FreshDir("smas_randomizer_check_play_as"));
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, recordFor(0, as, 5));
        r.save->Records().SetPowerUp(0, Character::Smb3Mario, 1);
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
        for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        const bool in = WaitInLevel(r, 1200);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        auto* g = r.cart->DebugGuestDirector().PlayerFor(3, 0);
        const bool drawn = !r.ppu.GuestObjs().empty();
        const int x0 = g ? g->State().x : 0;
        for (int f = 0; f < 60; ++f) r.Frame(Input::kRight);
        std::snprintf(what, sizeof what, "SMB1's 1-1: SMB3 Mario plays it as himself (drawn %s, big from his profile: %d, runs %d px)",
                      drawn ? "yes" : "no", g ? g->PowerUp() : -1, g ? g->State().x - x0 : 0);
        Check(in && g && drawn && g->PowerUp() == 1 && g->State().x - x0 > 30, what);
        r.Shot("play_as_smb3_mario_in_smb1");
        // His power-up changes (as a fire flower would): back into his profile.
        if (g) g->SetPowerUp(2);
        for (int f = 0; f < 10; ++f) r.Frame(0);
        std::snprintf(what, sizeof what, "his power-up, changed in SMB1, goes back to his profile (%d)", r.save->Records().PowerUp(0, Character::Smb3Mario));
        Check(r.save->Records().PowerUp(0, Character::Smb3Mario) == 2, what);
    }
    // A level from another game in his own game's run: his power-up goes
    // into it with him and comes back out (SMB3 Mario, fiery on SMB3's map,
    // in SMB1's 1-1 played from SMB3's 1-1 panel; big when he leaves it).
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        if (EnterSmb3DetourAsGuest(r, "smas_randomizer_check_play_as_detour", static_cast<int>(Character::Smb3Mario), 0x02)) {
            for (int f = 0; f < 900 && !(Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03); ++f) r.Frame(0);
            for (int f = 0; f < 30; ++f) r.Frame(0);
            auto* g = r.cart->DebugGuestDirector().PlayerFor(3, 0);
            const int into = g->PowerUp();
            g->SetPowerUp(1);
            for (int f = 0; f < 10; ++f) r.Frame(0);
            // The level's end, as the castle walk's (PlayerState05_LevelEndWalk).
            r.bus.Write8(0x7E000F, 0x05);
            r.bus.Write8(0x7E0746, 0x05);
            bool back = false;
            for (int f = 0; f < 900 && !back; ++f) {
                r.Frame(0);
                back = !r.cart->InDetour() && r.bus.Read8(0x7E0000u | Games::SMB3::Ram::Overworld_CurrentProcess) != 0;
            }
            for (int f = 0; f < 120; ++f) r.Frame(0);
            std::snprintf(what, sizeof what,
                          "from SMB3's map, fiery, into SMB1's 1-1: he starts it fiery (%d), and back on the map he is what he left it as, big "
                          "($0747 %d)",
                          into, r.bus.Read8(0x7E0747));
            Check(into == 2 && back && r.bus.Read8(0x7E0747) == 1, what);
        } else {
            Check(false, "the detour from SMB3's 1-1 panel");
        }
    }
    // The guests' graphics outlive a detour: SMB1's 1-1 from SMB3's map, an
    // SMB2 Bob-omb in it, a death back to the map. The machine snapshot's
    // restore puts SMB3's PPU back, but the Director's engines stay built and
    // never upload their banks again, so the banks must stay too (they were
    // wiped, and the next visit's guests were invisible).
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        auto banks = [&r] {
            int n = 0;
            for (int b = 12; b < Soup::PPU::kGuestBankCount; ++b) n += r.ppu.DebugGuestBankObjColors(b) != nullptr;
            return n;
        };
        if (EnterSmb3DetourAsGuest(r, "smas_randomizer_check_detour_banks", -1, 0)) {
            for (int f = 0; f < 900 && !(Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03); ++f) r.Frame(0);
            for (int f = 0; f < 30; ++f) r.Frame(0);
            const bool spawned = r.cart->Smb1().DebugSpawnGuest(2, 0x09, 0x90, 0xB0); // SMB2's Bob-omb
            for (int f = 0; f < 10; ++f) r.Frame(0);
            const int inLevel = banks();
            r.bus.Write8(0x7E00BB, 0x02); // into the pit
            bool back = false;
            for (int f = 0; f < 1500 && !back; ++f) {
                r.Frame(0);
                back = !r.cart->InDetour() && r.bus.Read8(0x7E0000u | Games::SMB3::Ram::Overworld_CurrentProcess) != 0;
            }
            std::snprintf(what, sizeof what,
                          "a detour's guest banks survive the restore after it (spawned %d, %d banks in the level, back on the map %d, %d banks there)",
                          spawned, inLevel, back, banks());
            Check(spawned && inLevel > 0 && back && banks() == inLevel, what);
        } else {
            Check(false, "the detour from SMB3's 1-1 panel");
        }
    }
    // His own game: SMB3 plays him natively, with no guest.
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.Boot(FreshDir("smas_randomizer_check_play_as_own"));
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, recordFor(3, as, 5));
        const bool in = EnterSmb3OneOne(r);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        Check(in && r.ppu.GuestObjs().empty(), "SMB3's 1-1, always SMB3 Mario: SMB3's own player, no guest drawn");
    }
}

// R6.4: the Mario randomizer from every game's cast -- the setting, the deal,
// and a level's guest in play.
void CheckEveryCast() {
    using Randomizer::Character;
    std::printf("\n-- R6.4: the Mario randomizer from every game's cast --\n");
    char what[300];
    Randomizer::GameSettings cast;
    cast.randomCharacter = true;
    cast.anyCast = true;
    Randomizer::GameSettings back;
    Check(Randomizer::DecodeSettings(2, Randomizer::EncodeSettings(cast), back) && back == cast,
          "every game's cast survives its encoding");
    std::vector<uint8_t> bad = Randomizer::EncodeSettings(cast);
    bad[0] = static_cast<uint8_t>(bad[0] & ~0x40); // without the random character
    Check(!Randomizer::DecodeSettings(2, bad, back), "every game's cast without the random character is refused");

    // The deal: an SMB1 run; without the option, the same seed deals as before.
    auto dealt = [](const Randomizer::GameSettings& o, uint64_t seed) {
        return Randomizer::GenerateRun(Randomizer::SeedSettings(0x01, false, o, 0), seed)[0];
    };
    Randomizer::GameSettings own;
    own.randomCharacter = true;
    const Randomizer::Record a = dealt(own, 11), b = dealt(own, 11), c = dealt(cast, 11);
    int other = 0, guests = 0, standIns = 0;
    std::set<uint8_t> games;
    const std::vector<int8_t> slotGuests = Randomizer::SlotGuests(c);
    for (size_t i = 0; i < c.characterMap.size(); ++i) {
        const auto pick = static_cast<Character>(c.characterMap[i]);
        games.insert(Randomizer::CharacterGame(pick));
        if (Randomizer::CharacterGame(pick) == 0) continue;
        ++other;
        guests += i < slotGuests.size() && slotGuests[i] == static_cast<int8_t>(pick);
        standIns += Randomizer::SlotCharacter(c, i, 0) == Randomizer::CharacterFor(0, Randomizer::CharacterPersona(pick));
    }
    std::snprintf(what, sizeof what,
                  "an SMB1 seed deals from all four games (%zu games, %d of %zu slots another game's), each such slot's guest (%d) "
                  "over his own persona's SMB1 stand-in (%d)",
                  games.size(), other, c.characterMap.size(), guests, standIns);
    Check(games.size() == 4 && other > 0 && guests == other && standIns == other && a.characterMap == b.characterMap, what);
    Check(Randomizer::SlotGuests(a).empty(), "the Mario randomizer within each game has no guests");

    // In play: a seed whose 1-1 is another game's character.
    uint64_t seed = 0;
    Randomizer::Record rec;
    for (uint64_t s = 1; s < 400 && seed == 0; ++s) {
        rec = dealt(cast, s);
        if (Randomizer::SlotGuest(rec, 0, 0) == Character::Smb3Mario && Randomizer::SlotGuest(rec, 1, 0) == std::nullopt) seed = s;
    }
    if (seed == 0) {
        Check(false, "a seed whose 1-1 is SMB3 Mario's and 1-2 SMB1's own");
        return;
    }
    auto heap = std::make_unique<Rig>();
    Rig& r = *heap;
    r.Boot(FreshDir("smas_randomizer_check_every_cast"));
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    r.save->Records().SetPowerUp(0, Character::Smb3Mario, 1);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    bool in = WaitInLevel(r, 1200);
    for (int f = 0; f < 60; ++f) r.Frame(0);
    auto* g = r.cart->DebugGuestDirector().PlayerFor(3, 0);
    const bool drawn = !r.ppu.GuestObjs().empty();
    std::snprintf(what, sizeof what, "seed %llu, 1-1: SMB3 Mario plays it as himself (drawn %s, big from his profile: %d)",
                  static_cast<unsigned long long>(seed), drawn ? "yes" : "no", g ? g->PowerUp() : -1);
    Check(in && drawn && g && g->PowerUp() == 1, what);
    r.Shot("every_cast_1_1");
    // On to 1-2, whose pick is SMB1's own: no guest there.
    r.bus.Write8(0x7E075C, 0x01); // (as the flagpole's walk would: the next level)
    r.bus.Write8(0x7E0760, 0x01);
    r.bus.Write8(0x7E0772, 0x00); // reload
    r.bus.Write8(0x7E0770, 0x01);
    in = false;
    for (int f = 0; f < 600 && !in; ++f) {
        r.Frame(0);
        in = Wram(r, 0x0772) == 0x03 && Wram(r, 0x075C) == 0x01;
    }
    for (int f = 0; f < 60; ++f) r.Frame(0);
    const auto own12 = static_cast<Character>(rec.characterMap[1]);
    std::snprintf(what, sizeof what, "1-2, %s's: SMB1's own player, no guest drawn (reached %s)", Randomizer::CharacterName(own12), in ? "yes" : "no");
    Check(in && r.ppu.GuestObjs().empty() && Wram(r, 0x0753) == (Randomizer::CharacterIndex(own12) == 1 ? 1 : 0), what);
    r.Shot("every_cast_1_2");
}

// R6.3: SMB2's characters lift and throw The Lost Levels' and SMB3's enemies
// (SMB1's are CheckGuestPlayerSmb2Contact's), never a boss.
void CheckGuestPlayerSmb2Lifts() {
    std::printf("\n-- R6.3: SMB2's characters lift and throw other games' enemies, never a boss --\n");
    char what[300];
    const auto who = Randomizer::Character::Smb2Mario;
    // The Lost Levels: stand on a Goomba, lift it, throw it into another.
    {
        Rig r;
        if (!EnterAsSmb3(r, 0x04, who, 0, "smas_randomizer_check_smb2_lift_smbll")) {
            Check(false, "The Lost Levels' 1-1 with SMB2's Mario");
            return;
        }
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, 0);
        for (int f = 0; f < 20; ++f) r.Frame(0);
        constexpr int kSlot = 5, kOther = 4;
        r.cart->Smbll().DebugSpawnSprite(kSlot, 0x06, 0xA0, 0xB0);
        r.Frame(0);
        g->Place(0x9E, 0x88, true, Smb1CameraView(r));
        int onTop = 0;
        for (int f = 0; f < 60; ++f) {
            r.Frame(0);
            onTop += g->State().onGround && std::abs(g->State().x - Smb1SlotX(r, kSlot)) < 0x10 && g->State().y < 0xB0;
        }
        bool held = false;
        int followed = 0;
        for (int f = 0; f < 40; ++f) {
            r.Frame(f < 2 ? Input::kY : 0);
            held = held || g->State().wantsCarry;
            followed += g->State().wantsCarry && std::abs(Smb1SlotX(r, kSlot) - g->State().x) <= 1;
        }
        r.cart->Smbll().DebugSpawnSprite(kOther, 0x06, g->State().x + 0x50, 0xB0);
        bool thrown = false, knocked = false;
        for (int f = 0; f < 90 && !knocked; ++f) {
            r.Frame(f < 2 ? Input::kY : 0);
            thrown = thrown || (Wram(r, 0x0029 + kSlot) & 0x20) != 0;
            knocked = (Wram(r, 0x0029 + kOther) & 0x20) != 0 || Wram(r, 0x0010 + kOther) == 0;
        }
        std::snprintf(what, sizeof what,
                      "The Lost Levels: he stands on its Goomba (%d frames), lifts it (%s, on his head %d frames), and his throw knocks "
                      "over the next Goomba (%s, the thrown one too: %s)",
                      onTop, held ? "yes" : "no", followed, knocked ? "yes" : "no", thrown ? "yes" : "no");
        Check(onTop > 30 && held && followed > 20 && knocked && thrown, what);
    }
    // SMB1's Bowser, the one boss: never ridden, never lifted; a thrown
    // Goomba is a hit on him (one of his hit points, as a fireball's).
    {
        Rig r;
        if (!EnterAsSmb3(r, 0x02, who, 1, "smas_randomizer_check_smb2_lift_bowser")) return;
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, 0);
        for (int f = 0; f < 20; ++f) r.Frame(0);
        constexpr int kBowser = 4, kGoomba = 5;
        r.cart->Smb1().DebugSpawnSprite(kBowser, 0x2D, 0xC0, 0xB0); // (on the ground: SMB1's Bowser has no gravity of his own)
        for (int f = 0; f < 10; ++f) r.Frame(0);
        const uint8_t hp0 = Wram(r, 0x0283);
        g->Place(Smb1SlotX(r, kBowser), 0x40, true, Smb1CameraView(r));
        int onTop = 0;
        bool carried = false;
        for (int f = 0; f < 60; ++f) {
            r.Frame((f % 8) < 2 ? Input::kY : 0);
            onTop += g->State().onGround && std::abs(g->State().y + 0x20 - Wram(r, 0x0238 + kBowser)) <= 4 &&
                     std::abs(g->State().x - Smb1SlotX(r, kBowser)) < 0x18;
            carried = carried || g->State().wantsCarry;
        }
        std::snprintf(what, sizeof what, "dropped onto SMB1's Bowser he does not stand on him (%d frames on top) and cannot lift him (%s)", onTop,
                      carried ? "lifted" : "no");
        Check(onTop == 0 && !carried, what);
        // A Goomba lifted and thrown at him.
        for (int f = 0; f < 200 && g->State().invulnerable; ++f) r.Frame(0);
        r.cart->Smb1().DebugSpawnSprite(kGoomba, 0x06, Smb1SlotX(r, kBowser) - 0x40, 0xB0);
        r.Frame(0);
        g->Place(Smb1SlotX(r, kGoomba) - 0x02, 0x88, true, Smb1CameraView(r));
        bool held = false;
        for (int f = 0; f < 60 && !held; ++f) {
            r.Frame(f > 30 && (f % 4) < 2 ? Input::kY : 0);
            held = g->State().wantsCarry;
        }
        bool hit = false;
        for (int f = 0; f < 30; ++f) r.Frame(0); // (SMB2's pickup takes its frames, and the throw is a new press)
        for (int f = 0; f < 90 && held && !hit; ++f) {
            r.Frame(f < 2 ? Input::kY : 0);
            hit = Wram(r, 0x0283) < hp0;
        }
        std::snprintf(what, sizeof what, "a Goomba he lifts (%s) and throws at Bowser is a hit on him (hit points %d -> %d)", held ? "yes" : "no", hp0,
                      Wram(r, 0x0283));
        Check(held && hit, what);
    }
    // SMB3: stand on 1-1's Goomba, lift it (its touch no longer his), carry
    // it to the next Goomba and throw it: both knocked over.
    {
        namespace Ram = Games::SMB3::Ram;
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 1, "smas_randomizer_check_smb2_lift_smb3")) return;
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, 0);
        auto status = [&](int k) { return r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + static_cast<uint32_t>(k))); };
        int k = -1;
        for (int f = 0; f < 600 && k < 0; ++f) {
            r.Frame(g->State().x < 0x60 ? Input::kRight : 0);
            k = Smb3SlotOf(r, 0x72);
        }
        bool held = false, hurt = false;
        int followed = 0;
        if (k >= 0) {
            g->Place(Smb3SlotX(r, k) - 0x04, Smb3SlotY(r, k) - 0x30, true, Smb3CameraView(r));
            for (int f = 0; f < 40; ++f) r.Frame(0);
            for (int f = 0; f < 60; ++f) {
                r.Frame(f < 2 ? Input::kY : 0);
                held = held || g->State().wantsCarry;
                const auto at = g->CarryPosition();
                followed += g->State().wantsCarry && std::abs(Smb3SlotX(r, k) - at.x) <= 1 && status(k) == 0x02;
                hurt = hurt || g->State().invulnerable;
            }
        }
        std::snprintf(what, sizeof what, "SMB3: he stands on 1-1's Goomba and lifts it (%s, in his hands %d frames), and it no longer hurts him (%s)",
                      held ? "yes" : "no", followed, hurt ? "hurt" : "unhurt");
        Check(k >= 0 && held && followed > 40 && !hurt, what);
        // The next Goomba, spawned ahead of him (an ID and status 1: SMB3's
        // own init takes it from there), and the throw.
        int target = -1;
        for (int j = 0; j < 5 && held && target < 0; ++j) {
            if (j == k || status(j) != 0x00) continue;
            target = j;
            const int tx = g->State().x + 0x50, ty = Smb3SlotY(r, k) > 0 ? g->State().y + 0x10 : 0;
            const auto J = static_cast<uint32_t>(j);
            r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_SpriteID + J), 0x72);
            r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_XPosLo + J), static_cast<uint8_t>(tx));
            r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_XPosHi + J), static_cast<uint8_t>(tx >> 8));
            r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_YPosLo + J), static_cast<uint8_t>(ty));
            r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_YPosHi + J), static_cast<uint8_t>(ty >> 8));
            r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + J), 0x01);
        }
        for (int f = 0; f < 30; ++f) r.Frame(0); // (it settles; the throw is a new press)
        bool knocked = false;
        for (int f = 0; f < 90 && target >= 0 && !knocked; ++f) {
            r.Frame(f < 2 ? Input::kY : 0);
            knocked = status(target) != 0x02 && status(k) != 0x02;
        }
        std::snprintf(what, sizeof what, "SMB3: thrown at the next Goomba (found: %s), both are knocked over (%s)", target >= 0 ? "yes" : "no",
                      knocked ? "yes" : "no");
        Check(target >= 0 && knocked, what);
        r.Shot("guest_player_smb2_throw_smb3");
    }
    // SMB3's bosses: a real Boom Boom (spawned with status 1, SMB3's own init
    // sets him up) is never stood on -- SMB3's own stomp -- nor lifted.
    {
        namespace Ram = Games::SMB3::Ram;
        Rig r;
        if (!EnterSmb3AsGuest(r, who, 1, "smas_randomizer_check_smb2_lift_boss")) return;
        auto* g = r.cart->DebugGuestDirector().PlayerFor(2, 0);
        auto status = [&](int j) { return r.bus.Read8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + static_cast<uint32_t>(j))); };
        for (int f = 0; f < 60; ++f) r.Frame(0);
        for (int j = 0; j < 5; ++j) r.bus.Write8(0x7E0000u | (Ram::Level_NorSpr_CurrentStatus + static_cast<uint32_t>(j)), 0x00);
        // Held on 1-1's floor (his own collision expects his arena: left
        // alone he falls through it), 32 pixels tall as the guest is.
        const int bx = g->State().x + 0x40, by = g->State().y;
        auto hold = [&] {
            r.bus.Write8(0x7E0000u | Ram::Level_NorSpr_YPosLo, static_cast<uint8_t>(by));
            r.bus.Write8(0x7E0000u | Ram::Level_NorSpr_YPosHi, static_cast<uint8_t>(by >> 8));
            r.bus.Write8(0x7E0000u | Ram::Level_NorSpr_YSpeed, 0x00);
        };
        r.bus.Write8(0x7E0000u | Ram::Level_NorSpr_SpriteID, 0x4B);
        r.bus.Write8(0x7E0000u | Ram::Level_NorSpr_XPosLo, static_cast<uint8_t>(bx));
        r.bus.Write8(0x7E0000u | Ram::Level_NorSpr_XPosHi, static_cast<uint8_t>(bx >> 8));
        r.bus.Write8(0x7E0000u | Ram::Level_NorSpr_YPosLo, static_cast<uint8_t>(by));
        r.bus.Write8(0x7E0000u | Ram::Level_NorSpr_YPosHi, static_cast<uint8_t>(by >> 8));
        r.bus.Write8(0x7E0000u | Ram::Level_NorSpr_CurrentStatus, 0x01);
        for (int f = 0; f < 30; ++f) {
            hold();
            r.Frame(0);
        }
        const bool alive = status(0) == 0x02;
        g->Place(Smb3SlotX(r, 0) - 0x04, by - 0x50, true, Smb3CameraView(r));
        int onTop = 0;
        bool carried = false, bounced = false, touched = false;
        int fallSpeed = 0;
        for (int f = 0; f < 60; ++f) {
            hold();
            r.Frame((f % 8) < 2 ? Input::kY : 0);
            const auto st = g->State();
            onTop += st.onGround && std::abs(st.y + 0x20 - Smb3SlotY(r, 0)) <= 4 && std::abs(st.x - Smb3SlotX(r, 0)) < 0x10;
            carried = carried || st.wantsCarry;
            bounced = bounced || (st.ySpeed < 0 && fallSpeed > 0); // a fall turned up: SMB3's stomp, his own bounce
            fallSpeed = st.ySpeed;
            touched = touched || bounced || st.invulnerable || r.bus.Read8(0x7E0000u | Ram::Level_Player_DeathState) != 0;
        }
        std::snprintf(what, sizeof what,
                      "SMB3's Boom Boom (spawned: %s): not stood on (%d frames on top) -- SMB3's own contact decides the touch (%s) -- and "
                      "never lifted (%s)",
                      alive ? "yes" : "no", onTop,
                      bounced ? "a stomp" : touched ? "it hurt him" : "no touch", carried ? "lifted" : "no");
        Check(alive && onTop == 0 && touched && !carried, what);
    }
}

// SMB3's 1-1 panel holding SMB1's 1-1, entered from the map: a detour.
// `who`: "always play as" that character (a Randomizer::Character), or -1.
// `mapPowerUp`: his SMB3 power-up on the map ($0747).
bool EnterSmb3DetourAsGuest(Rig& r, const char* dir, int who, uint8_t mapPowerUp, uint16_t smb1Level) {
    const auto levels = Randomizer::Levels(3);
    Randomizer::Record rec;
    rec.game = 3;
    rec.levelMap.resize(levels.size());
    for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
    rec.levelMap[LevelIndexById(3, 0x0204)] = Randomizer::ForeignContent(0, smb1Level);
    Randomizer::GameSettings as;
    as.playAs = static_cast<uint8_t>(who < 0 ? 0 : 1 + who);
    rec.settingsVersion = 2;
    rec.settings = Randomizer::EncodeSettings(as);
    r.Boot(FreshDir(dir));
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
    for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    bool onMap = false;
    for (int f = 0; f < 600 && !onMap; ++f) {
        r.Frame(0);
        onMap = w8(Games::SMB3::Ram::Overworld_CurrentProcess) == 0x0D;
    }
    r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_XPosLo, 0x40);
    r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_XPosHi, 0x00);
    r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_YPosLo, 0x20);
    r.bus.Write8(0x7E0747, mapPowerUp);
    r.Frame(0);
    for (int f = 0; f < 900 && !r.cart->InDetour(); ++f) r.Frame(f < 4 ? Input::kA : 0);
    return onMap && r.cart->InDetour();
}

// The screen as a frame buffer (as Shot renders it).
std::vector<uint32_t> RenderNow(Rig& r) {
    std::vector<uint32_t> fb(256 * 224);
    r.ppu.RenderFrame(fb.data(), r.bus, r.hdma, r.irq);
    return fb;
}

// SMB1's level preview, lit: the frame buffer, the first time the screen is
// lit with the preview up ($0770 1, $0772 below 3, and $0ED6's title bit
// clear -- natively the title is still lit as the level's first state
// begins), 20 frames on.
std::vector<uint32_t> Smb1PreviewFrame(Rig& r, int limit) {
    for (int f = 0; f < limit; ++f) {
        const uint8_t inidisp = r.ppu.DebugLayerRegisters()[12];
        if (Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) < 0x03 && (Wram(r, 0x0ED6) & 0x80) == 0 && (inidisp & 0x80) == 0 &&
            (inidisp & 0x0F) == 0x0F) {
            for (int k = 0; k < 20; ++k) r.Frame(0);
            return RenderNow(r);
        }
        r.Frame(0);
    }
    return {};
}

// Play-testing R6.4 (2026-09-29): what was reported, each as it was seen.
void CheckR64Playtest() {
    std::printf("\n-- R6.4 play-testing: detours, guests and the guest player --\n");
    char what[300];
    // SMB1's level preview reached from SMB3's map: the preview SMB1 shows
    // from its own title (it showed the sprite graphics' garbage).
    {
        auto refHeap = std::make_unique<Rig>(); // (heap: a function holding many Rigs overflowed the stack)
        Rig& ref = *refHeap;
        ref.Boot(FreshDir("smas_randomizer_check_preview_ref"));
        ref.bus.Write8(0x70000E, 0x00);
        ref.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
        for (int f = 0; f < 1200 && Wram(ref, 0x0770) == 0x00; ++f) ref.Frame((f % 40) < 3 ? Input::kStart : 0);
        const std::vector<uint32_t> want = Smb1PreviewFrame(ref, 600);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        const bool in = EnterSmb3DetourAsGuest(r, "smas_randomizer_check_preview_detour", -1, 0);
        const std::vector<uint32_t> got = in ? Smb1PreviewFrame(r, 600) : std::vector<uint32_t>{};
        int differ = -1;
        if (!want.empty() && got.size() == want.size()) {
            differ = 0;
            for (size_t i = 0; i < got.size(); ++i) {
                // (The status bar's spinning coin, at 88-95 x 23-30, turns
                // with the frame count, which the two starts do not share.)
                const int x = static_cast<int>(i % 256), y = static_cast<int>(i / 256);
                if (x >= 88 && x < 96 && y >= 23 && y < 31) continue;
                differ += got[i] != want[i];
            }
        }
        r.Shot("r64_detour_preview");
        std::snprintf(what, sizeof what, "SMB1's preview reached from SMB3's map is the one its own title shows (%d pixels differ)", differ);
        Check(in && differ == 0, what);
    }
    // The start of SMB1's level from SMB3's map, Y held throughout: the title
    // the loader draws is never lit (Level_State02_EnterLevel's fade-in lit
    // it under the level's first state), and Y never quits to the shell
    // (CODE_03823B: $0ED6's title bit, at full brightness).
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        int litTitle = -1;
        bool reached = false, stayed = true;
        if (EnterSmb3DetourAsGuest(r, "smas_randomizer_check_detour_title", static_cast<int>(Randomizer::Character::Smb3Mario), 0)) {
            litTitle = 0;
            for (int f = 0; f < 600 && !reached && stayed; ++f) {
                r.Frame(Input::kY);
                const uint8_t inidisp = r.ppu.DebugLayerRegisters()[12];
                litTitle += (Wram(r, 0x0ED6) & 0x80) != 0 && (inidisp & 0x80) == 0 && (inidisp & 0x0F) != 0;
                stayed = r.cart->InDetour();
                reached = Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03;
            }
        }
        std::snprintf(what, sizeof what, "Y held from SMB3's map into SMB1's 1-1: the title lit on %d frames, still in the detour (%d), in the level (%d)",
                      litTitle, stayed, reached);
        Check(litTitle == 0 && stayed && reached, what);
    }
    // SMB1's and The Lost Levels' Hammer Bros on a platform over a pit in
    // SMB3's 1-1 stay on it: the hop down only onto a floor (as guests their
    // Y is the host camera's, and they hopped down off the stage).
    for (uint8_t game = 0; game < 2; ++game) {
        auto heapH = std::make_unique<Rig>();
        Rig& h = *heapH;
        h.Boot(FreshDir("smas_randomizer_check_smb1_bro_in_smb3"));
        namespace Ram = Games::SMB3::Ram;
        auto v8 = [&](uint32_t a) { return h.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        int gone = -1, drawn = 0;
        bool in = EnterSmb3OneOne(h);
        if (in) {
            for (int f = 0; f < 30; ++f) h.Frame(0);
            const int mx = v8(Ram::Level_Player_XPosLo) | (v8(Ram::Level_Player_XPosHi) << 8);
            // A platform six rows over the ground (its top $60 higher, where a
            // Bro's Y is low enough to hop down), and a pit under it to the
            // level's bottom: SMB3's level buffer, by DATA_218200's rows.
            const int px = (mx + 80) & ~0x0F;
            auto cell = [&](int x, int row) {
                const uint32_t screen = static_cast<uint32_t>(x >> 8) & 0x0F;
                const uint32_t base = h.bus.Read8(0x218200 + screen * 2) | (h.bus.Read8(0x218200 + screen * 2 + 1) << 8);
                return 0x7E0000u | ((base + (row >= 16 ? 0x100u : 0u) + ((static_cast<uint32_t>(row) * 16) & 0xF0) + ((x >> 4) & 0x0F)) & 0xFFFF);
            };
            auto stage = [&] {
                for (int c = -2; c < 4; ++c) {
                    for (int row = 12; row < 27; ++row) h.bus.Write8(cell(px + c * 16, row), row == 19 && c >= 0 && c < 2 ? 0x2D : 0x00);
                }
            };
            stage();
            in = h.cart->Smb3().DebugSpawnGuest(game, 0x05, px, 400 - 0x70); // the cell over the platform (row 18)
            for (int f = 0; f < 1800 && gone < 0 && in; ++f) {
                h.bus.Write8(0x7E0000u | Ram::Level_Player_StarPowerTimer, 0x20); // (Mario cannot be hurt)
                stage();
                h.Frame(0);
                drawn += !h.ppu.GuestObjs().empty();
                if (h.cart->DebugGuestDirector().Empty()) gone = f;
            }
        }
        std::snprintf(what, sizeof what, "%s's Hammer Bro on a platform over a pit in SMB3's 1-1 for 1800 frames (drawn on %d, gone at %d)", game == 0 ? "SMB1" : "The Lost Levels",
                      drawn, gone);
        Check(in && gone < 0 && drawn > 1700, what);
    }
    // SMB3's world 1 fortress playing world 7's first fortress, and a save
    // made in it (the pause menu's save and quit): the file records world 1,
    // the slot's (it recorded world 7, the content's).
    {
        const auto levels = Randomizer::Levels(3);
        Randomizer::Record rec;
        rec.game = 3;
        rec.levelMap.resize(levels.size());
        for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
        rec.levelMap[LevelIndexById(3, 0x0606)] = LevelIndexById(3, 0x630F);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        int playing = -1, saved = -1;
        if (r.Boot(FreshDir("smas_randomizer_check_smb3_save_slot_world"))) {
            r.save->SwitchMode(r.bus, SaveMode::Randomizer);
            r.save->Records().Put(0, rec);
            if (EnterSmb3Panel(r, 0x6, 0x06)) {
                for (int f = 0; f < 120; ++f) r.Frame(0);
                playing = r.bus.Read8(0x7E0000u | Games::SMB3::Ram::Global_CurrentWorld);
                r.cart->Smb3().SaveGame_CODE_00922D();
                namespace Smas = Games::SMB3::Smas;
                saved = r.bus.Read8(Smas::SRAM_SMAS_Global_SaveFileBaseOffset + r.bus.Read16(Smas::SRAM_SMAS_Global_SaveFileIndexLo));
            }
        }
        std::snprintf(what, sizeof what, "a save in SMB3's world 1 fortress playing world 7's: in world %d's level, the file records world %d",
                      playing + 1, saved + 1);
        Check(playing == 6 && saved == 0, what);
    }
    // A game over in the detour: SMB3's game over is shown (it played its
    // music on a black screen: $7E3955 held every wait).
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        bool in = false;
        {
            // EnterSmb3DetourAsGuest, on the last life.
            const auto levels = Randomizer::Levels(3);
            Randomizer::Record rec;
            rec.game = 3;
            rec.levelMap.resize(levels.size());
            for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
            rec.levelMap[LevelIndexById(3, 0x0204)] = Randomizer::ForeignContent(0, 0);
            r.Boot(FreshDir("smas_randomizer_check_detour_game_over"));
            r.save->SwitchMode(r.bus, SaveMode::Randomizer);
            r.save->Records().Put(0, rec);
            auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
            for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            bool onMap = false;
            for (int f = 0; f < 600 && !onMap; ++f) {
                r.Frame(0);
                onMap = w8(Games::SMB3::Ram::Overworld_CurrentProcess) == 0x0D;
            }
            r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Level_Player_MariosLives, 0x00);
            r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_XPosLo, 0x40);
            r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_XPosHi, 0x00);
            r.bus.Write8(0x7E0000u | Games::SMB3::Ram::Overworld_Mario_YPosLo, 0x20);
            r.Frame(0);
            for (int f = 0; f < 900 && !r.cart->InDetour(); ++f) r.Frame(f < 4 ? Input::kA : 0);
            in = onMap && r.cart->InDetour();
        }
        bool back = false, lit = false;
        if (in) {
            for (int f = 0; f < 600 && !(Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03); ++f) r.Frame(0);
            r.bus.Write8(0x7E00BB, 0x02); // into the pit
            for (int f = 0, since = -1; f < 3000 && !lit; ++f) {
                r.Frame(0);
                if (since < 0 && !r.cart->InDetour()) since = f;
                back = since >= 0;
                const uint8_t inidisp = r.ppu.DebugLayerRegisters()[12];
                lit = back && (inidisp & 0x80) == 0 && (inidisp & 0x0F) != 0;
            }
            for (int f = 0; f < 60; ++f) r.Frame(0);
            r.Shot("r64_detour_game_over");
        }
        std::snprintf(what, sizeof what, "the last life lost in SMB1's level from SMB3's map: back in SMB3 (%d), its game over on a lit screen (%d)", back,
                      lit);
        Check(in && back && lit, what);
    }
    // SMB3 Mario running right through SMB1's 1-1: the camera moves by 2 and
    // 3 pixels, not 4 and 1 (it caught up in 4-pixel steps).
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        int least = 99, most = -1;
        if (EnterSmb3DetourAsGuest(r, "smas_randomizer_check_detour_camera", static_cast<int>(Randomizer::Character::Smb3Mario), 0)) {
            for (int f = 0; f < 600 && !(Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03); ++f) r.Frame(0);
            for (int f = 0; f < 180; ++f) {
                FlattenSmb1(r); // (flat ground, no enemies)
                r.Frame(Input::kRight | Input::kY);
            }
            int last = (Wram(r, 0x071A) << 8) | Wram(r, 0x071C);
            for (int f = 0; f < 60; ++f) {
                FlattenSmb1(r);
                r.Frame(Input::kRight | Input::kY);
                const int cam = (Wram(r, 0x071A) << 8) | Wram(r, 0x071C);
                least = std::min(least, cam - last);
                most = std::max(most, cam - last);
                last = cam;
            }
        }
        std::snprintf(what, sizeof what, "SMB3 Mario at a run in SMB1's 1-1: the camera steps %d to %d pixels a frame", least, most);
        Check(least > 0 && most - least <= 1, what);
    }
    // The screen's left edge in SMB1's 7-1 from SMB3's map, at the level's
    // start and after scrolling: nothing happens to him (past the host's
    // left edge his on-screen X wrapped to $F8+, and SMB3's right-edge death,
    // CODE_23C324, killed him).
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        bool in = false, died = false;
        int scrolled = 0, framesAtEdge = 0;
        if (EnterSmb3DetourAsGuest(r, "smas_randomizer_check_detour_left_edge", static_cast<int>(Randomizer::Character::Smb3Mario), 0, 24)) {
            for (int f = 0; f < 600 && !(Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03); ++f) r.Frame(0);
            in = Wram(r, 0x075F) == 6 && Wram(r, 0x075C) == 0;
            auto* g = r.cart->DebugGuestDirector().PlayerFor(3, 0);
            auto cam = [&] { return (Wram(r, 0x071A) << 8) | Wram(r, 0x071C); };
            auto watch = [&] {
                died = died || g->DebugPeek(Games::SMB3::Ram::Level_Player_DeathState) != 0 || Wram(r, 0x000F) != 0x08 || !g->State().onGround;
                framesAtEdge += g->State().x <= cam() + 1;
            };
            for (int f = 0; f < 90; ++f) {
                r.Frame(Input::kLeft);
                watch();
            }
            for (int f = 0; f < 200; ++f) {
                r.Frame(Input::kRight);
                watch();
            }
            scrolled = cam();
            for (int f = 0; f < 150; ++f) {
                r.Frame(Input::kLeft);
                watch();
            }
        }
        std::snprintf(what, sizeof what, "SMB3 Mario at the screen's left edge in SMB1's 7-1 (%d frames there, the camera at %d): unharmed (%s)", framesAtEdge,
                      scrolled, died ? "no" : "yes");
        Check(in && scrolled > 100 && framesAtEdge > 60 && !died, what);
    }
    // SMB1's pause menu hides every sprite, so it hides the guests too (SMB3
    // Mario was drawn over the menu, paused mid-jump).
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.smb1GuestPlayer = static_cast<int8_t>(Randomizer::Character::Smb3Mario);
        size_t before = 0, paused = 0, after = 0;
        if (r.Boot(FreshDir("smas_randomizer_check_guest_pause"))) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            WaitInLevel(r, 1200);
            for (int f = 0; f < 40; ++f) r.Frame(0);
            for (int f = 0; f < 60; ++f) r.Frame(Input::kRight);
            for (int f = 0; f < 22; ++f) r.Frame(Input::kB | Input::kRight);
            before = r.ppu.GuestObjs().size();
            r.Frame(Input::kStart);
            for (int f = 0; f < 60; ++f) {
                r.Frame(0);
                paused = std::max(paused, r.ppu.GuestObjs().size());
            }
            r.Shot("r64_guest_pause");
            for (int f = 0; f < 60 && Wram(r, 0x0776) != 0; ++f) r.Frame(f < 2 ? Input::kStart : 0);
            for (int f = 0; f < 10; ++f) r.Frame(0);
            after = r.ppu.GuestObjs().size();
        }
        std::snprintf(what, sizeof what, "SMB1's pause menu: SMB3 Mario drawn before it (%zu objects), not while it is up (%zu), and again after (%zu)",
                      before, paused, after);
        Check(before > 0 && paused == 0 && after > 0, what);
    }
    // An SMB1 Bullet Bill stomped by SMB3 Mario, small and big, dropped or
    // launched at it from many places: every stomp is his own bounce.
    {
        int stomps = 0, bounces = 0;
        for (int offset = 0x04; offset <= 0x24; offset += 2) {
            for (int rising = 0; rising < 6; ++rising) {
                auto heap = std::make_unique<Rig>();
            Rig& r = *heap;
                if (!EnterSmb1AsSmb3Mario(r, rising ? 1 : 0, "smas_randomizer_check_bill_stomp")) break;
                auto* g = GuestOf(r);
                for (int f = 0; f < 20; ++f) r.Frame(0);
                r.cart->Smb1().DebugSpawnSprite(3, 0x08, g->State().x + 0x30, 0x90);
                for (int f = 0; f < 3; ++f) r.Frame(0);
                // Falling onto it, or launched upward from just below its top.
                g->Place(Smb1SlotX(r, 3) - offset, rising ? 0x90 - 0x20 + (rising - 1) * 5 : 0x90 - 0x20, true, Smb1CameraView(r));
                if (rising) g->Bounce();
                bool stomped = false, bounced = false;
                for (int f = 0; f < 40 && !bounced; ++f) {
                    const int before = g->State().ySpeed;
                    r.Frame(0);
                    if (!stomped && Wram(r, 0x0029 + 3) == 0x20) {
                        stomped = true;
                        ++stomps;

                        bounced = g->State().ySpeed <= -0x30 && g->State().ySpeed < before;
                    }
                }
                bounces += bounced;
            }
        }
        std::snprintf(what, sizeof what, "SMB3 Mario on an SMB1 Bullet Bill: %d stomps, %d with his bounce", stomps, bounces);
        Check(stomps >= 10 && bounces == stomps, what);
    }
    // SMB3 Mario's fireball in SMB1: drawn from his bank, whose tiles hold it
    // (the bank had only his globals, and the fireball was invisible).
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.smb1GuestPlayer = static_cast<int8_t>(Randomizer::Character::Smb3Mario);
        r.smb1GuestPowerUp = 2;
        int fireTiles = 0, drawnTiles = 0;
        if (r.Boot(FreshDir("smas_randomizer_check_guest_fire"))) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            WaitInLevel(r, 1200);
            for (int f = 0; f < 40; ++f) r.Frame(0);
            for (int f = 0; f < 8; ++f) {
                r.Frame(f < 2 ? Input::kY : 0);
                for (const auto& o : r.ppu.GuestObjs()) {
                    if ((o.tile & 0xFF) < 0x64 || (o.tile & 0xFF) > 0x67) continue;
                    ++fireTiles;
                    const uint8_t* vram = r.ppu.DebugGuestBankVram(o.bank);
                    if (vram == nullptr) continue;
                    const uint32_t base = (o.obsel & 0x07) * 0x2000u;
                    const uint32_t words = (o.tile & 0x100) ? base + (((o.obsel >> 3) & 0x03) + 1) * 0x1000u : base;
                    const uint32_t at = ((words + (o.tile & 0xFFu) * 16u) * 2u) & 0xFFFFu;
                    bool any = false;
                    for (uint32_t b = 0; b < 32; ++b) any = any || vram[(at + b) & 0xFFFF] != 0;
                    drawnTiles += any;
                }
            }
        }
        std::snprintf(what, sizeof what, "fire SMB3 Mario's fireball in SMB1: %d of its %d tile draws have pixels in his bank", drawnTiles, fireTiles);
        Check(fireTiles > 0 && drawnTiles == fireTiles, what);
    }    // SMB3 Mario's fireball in SMB1's 1-1 (flat), thrown on the ground, then
    // a running jump: it bounces on to the screen's edge (SMB3 ended it once
    // it was $C0 under his own following camera -- when he jumped high).
    {
        namespace Ram = Games::SMB3::Ram;
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.smb1GuestPlayer = static_cast<int8_t>(Randomizer::Character::Smb3Mario);
        r.smb1GuestPowerUp = 2;
        int lived = -1, peak = 999, lastX = -1;
        if (r.Boot(FreshDir("smas_randomizer_check_guest_fire_jump"))) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            WaitInLevel(r, 1200);
            for (int f = 0; f < 40; ++f) r.Frame(0);
            auto* g = GuestOf(r);
            bool thrown = false;
            for (int f = 0; f < 300; ++f) {
                FlattenSmb1(r);
                // Thrown, then a running jump (Y held for the run), then he stops.
                r.Frame(static_cast<uint16_t>(f < 110 ? (Input::kY | Input::kRight | (f >= 45 && f < 80 ? Input::kB : 0)) : 0));
                peak = std::min(peak, g->State().y);
                bool live = false;
                for (int i = 0; i < 2; ++i) {
                    if (g->DebugPeek(Ram::Level_FireSpr_CurrentState + i) == 0) continue;
                    live = true;
                    lastX = (g->DebugPeek(Ram::Level_FireSpr_XPosLo + i) | (g->DebugPeek(Ram::Level_FireSpr_XPosHi + i) << 8)) -
                            ((Wram(r, 0x071A) << 8) | Wram(r, 0x071C));
                }
                thrown = thrown || live;
                if (thrown && !live && lived < 0) lived = f;
            }
        }
        std::snprintf(what, sizeof what, "SMB3 Mario's fireball in SMB1's 1-1 while he makes a running jump (to Y %d): it ends %d frames on, at screen X %d (the edge)",
                      peak, lived, lastX);
        Check(lived > 50 && lastX >= 0xE8, what);
    }
    // SMB3 Mario with a star in SMB1's 1-1: a jump is his somersault, which
    // ends when he lands (CODE_279091, in a sprite pass a guest does not run:
    // it spun on for good, into the next level).
    {
        namespace Ram = Games::SMB3::Ram;
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        r.smb1GuestPlayer = static_cast<int8_t>(Randomizer::Character::Smb3Mario);
        r.smb1GuestPowerUp = 1;
        bool spun = false, landed = false;
        int spinAfterLanding = 0;
        if (r.Boot(FreshDir("smas_randomizer_check_guest_star_spin"))) {
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            WaitInLevel(r, 1200);
            for (int f = 0; f < 40; ++f) r.Frame(0);
            auto* g = GuestOf(r);
            g->Give(Games::Guest::Item::Star);
            for (int f = 0; f < 120; ++f) {
                FlattenSmb1(r);
                r.Frame(static_cast<uint16_t>(Input::kRight | (f >= 10 && f < 30 ? Input::kB : 0)));
                const bool spinning = g->DebugPeek(Ram::Level_Player_SomersaultJumpFlag) != 0;
                spun = spun || spinning;
                if (spun && g->State().onGround) {
                    if (landed && spinning) ++spinAfterLanding;
                    landed = true;
                }
            }
        }
        std::snprintf(what, sizeof what, "star SMB3 Mario's jump in SMB1 is his somersault (%s), over once he lands (%d frames still spinning on the ground)",
                      spun ? "yes" : "no", spinAfterLanding);
        Check(spun && landed && spinAfterLanding == 0, what);
    }
    // A swimming Cheep-Cheep the shuffle put on land, stomped by SMB3 Mario:
    // knocked out as the flying one is (it became a Koopa: StompSprite files
    // IDs $09 on with the Parakoopas).
    {
        Randomizer::GameSettings all;
        all.enemies = Randomizer::EnemyShuffle::AllGames;
        const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
        int stomped = 0, koopas = 0, tries = 0;
        for (int offset = 0x08; offset <= 0x20; offset += 4) {
            auto heap = std::make_unique<Rig>();
            Rig& r = *heap;
            r.smb1GuestPlayer = static_cast<int8_t>(Randomizer::Character::Smb3Mario);
            if (!EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_land_cheep"))) break;
            ++tries;
            auto* g = GuestOf(r);
            for (int f = 0; f < 20; ++f) r.Frame(0);
            r.cart->Smb1().DebugSpawnSprite(3, 0x0A, g->State().x + 0x30, 0x90);
            for (int f = 0; f < 3; ++f) r.Frame(0);
            g->Place(Smb1SlotX(r, 3) - offset, 0x90 - 0x20, true, Smb1CameraView(r));
            bool out = false, koopa = false;
            for (int f = 0; f < 40; ++f) {
                r.Frame(0);
                out = out || (Wram(r, 0x0029 + 3) & 0x20) != 0;
                koopa = koopa || Wram(r, 0x001C + 3) != 0x0A;
            }
            stomped += out;
            koopas += koopa;
        }
        std::snprintf(what, sizeof what, "SMB3 Mario on a swimming Cheep-Cheep in SMB1's 1-1 (shuffled): %d of %d drops knock it out, %d turn it into something else",
                      stomped, tries, koopas);
        Check(tries > 0 && stomped > 0 && koopas == 0, what);
    }
    // A Starman used from SMB3's inventory, then SMB1's or SMB2's 1-1 from
    // its map panel: the level starts with star power, for SMB3 Mario as the
    // guest and for the level's own Mario, and SMB3's reserve-star flag is
    // used up (it stayed set, and the star never reached the other game's
    // level).
    struct StarCase {
        int who;
        uint8_t game; // the panel's content: SMB1's or SMB2's 1-1
    };
    for (const StarCase sc : {StarCase{static_cast<int>(Randomizer::Character::Smb3Mario), 0}, StarCase{-1, 0},
                              StarCase{static_cast<int>(Randomizer::Character::Smb3Mario), 2}, StarCase{-1, 2}}) {
        const int who = sc.who;
        namespace Ram = Games::SMB3::Ram;
        const auto levels = Randomizer::Levels(3);
        Randomizer::Record rec;
        rec.game = 3;
        rec.levelMap.resize(levels.size());
        for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
        rec.levelMap[LevelIndexById(3, 0x0204)] = Randomizer::ForeignContent(sc.game, 0);
        Randomizer::GameSettings as;
        as.playAs = static_cast<uint8_t>(who < 0 ? 0 : 1 + who);
        rec.settingsVersion = 2;
        rec.settings = Randomizer::EncodeSettings(as);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        bool used = false, in = false, star = false;
        int flagAfter = -1;
        if (r.Boot(FreshDir("smas_randomizer_check_reserve_star"))) {
            r.save->SwitchMode(r.bus, SaveMode::Randomizer);
            r.save->Records().Put(0, rec);
            auto w8 = [&](uint32_t address) { return r.bus.Read8(0x7E0000u | (address & 0xFFFF)); };
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x08, 0x00, 0x00);
            for (int f = 0; f < 2400 && w8(0x0103) == 0; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            bool onMap = false;
            for (int f = 0; f < 900 && !onMap; ++f) {
                r.Frame(0);
                onMap = w8(Ram::Overworld_CurrentProcess) == 0x0D;
            }
            r.bus.Write8(0x7E0000u | Games::SMB3::IndividualPlayerData::ReserveSlots(0), 0x09); // a Starman
            for (int f = 0; f < 30; ++f) r.Frame(0);
            r.Tap(Input::kX, 60);
            r.Tap(Input::kA, 120);
            for (int f = 0; f < 60; ++f) r.Frame(0);
            used = onMap && w8(Ram::Overworld_UsedReserveStarFlag) != 0;
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x40);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
            r.Frame(0);
            for (int f = 0; f < 900 && !r.cart->InDetour(); ++f) r.Frame(f < 4 ? Input::kA : 0);
            in = r.cart->InDetour();
            if (sc.game == 0) {
                for (int f = 0; f < 900 && in && !(Wram(r, 0x0770) == 0x01 && Wram(r, 0x0772) == 0x03); ++f) r.Frame(0);
            } else {
                const int before = r.smb2LevelFrames;
                for (int f = 0; f < 1500 && in && r.smb2LevelFrames < before + 2; ++f) r.Frame(0);
            }
            for (int f = 0; f < 10; ++f) r.Frame(0);
            if (who >= 0) {
                auto* g = r.cart->DebugGuestDirector().PlayerFor(3, 0);
                star = g != nullptr && g->State().star;
            } else if (sc.game == 0) {
                star = Wram(r, 0x07AF) != 0; // SMB1's star timer (kTimerStarPower)
            } else {
                star = r.bus.Read8(0x7E0000u | Games::SMB2U::Ram::Player_StarPowerTimer) != 0;
            }
            // Out of the level (SMB1's castle walk; SMB2's exit, cleared), back to SMB3's map.
            if (sc.game == 0) {
                r.bus.Write8(0x7E000F, 0x05);
                r.bus.Write8(0x7E0746, 0x05);
            } else {
                r.bus.Write8(0x7E0000u | Games::SMB2U::Ram::Level_ExitLevelAction, 0x03);
            }
            for (int f = 0; f < 1500 && r.cart->InDetour(); ++f) r.Frame(0);
            flagAfter = w8(Ram::Overworld_UsedReserveStarFlag);
        }
        std::snprintf(what, sizeof what, "a Starman from SMB3's inventory into %s's 1-1 (%s): used (%d), the level starts with star power (%d), SMB3's flag after it %d",
                      sc.game == 0 ? "SMB1" : "SMB2", who < 0 ? "its own Mario" : "SMB3 Mario as the guest", used, star, flagAfter);
        Check(used && in && star && flagAfter == 0, what);
    }
    // SMB2's Pokey in SMB1's 1-1: it has no gravity, so it starts standing on
    // the floor, its last segment's bottom SMB1's floor top ($D0) -- it stood
    // buried to the neck.
    {
        Randomizer::GameSettings all;
        all.enemies = Randomizer::EnemyShuffle::AllGames;
        const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        int top = -1, bottom = -1;
        size_t objs = 0;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_pokey"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const int mx = (Wram(r, 0x0078) << 8) | Wram(r, 0x0219);
            r.cart->Smb1().DebugSpawnGuest(2, 0x1A, mx + 100, 0xC0);
            for (int f = 0; f < 60; ++f) {
                r.bus.Write8(0x7E07AE, 0x08); // (Mario cannot be hurt)
                r.Frame(0);
            }
            objs = r.ppu.GuestObjs().size();
            top = 999;
            for (const auto& o : r.ppu.GuestObjs()) {
                top = std::min(top, static_cast<int>(o.y));
                bottom = std::max(bottom, o.y + (o.large ? 16 : 8));
            }
            r.Shot("r64_pokey");
        }
        std::snprintf(what, sizeof what, "SMB2's Pokey in SMB1's 1-1 stands on the floor: %zu objects from Y %d down to %d", objs, top, bottom);
        Check(objs == 4 && bottom == 0xD0 && top == 0x90, what);
    }
    // SMB2's Flurry as a guest draws from world 4's bank, the one world whose
    // enemy graphics hold it (from world 3's, the first home the scan gave
    // it, it was a black-and-white zigzag).
    {
        Randomizer::GameSettings all;
        all.enemies = Randomizer::EnemyShuffle::AllGames;
        const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        int bank = -1;
        size_t objs = 0;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_flurry"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const int mx = (Wram(r, 0x0078) << 8) | Wram(r, 0x0219);
            r.cart->Smb1().DebugSpawnGuest(2, 0x29, mx + 0x50, 0xC0);
            for (int f = 0; f < 30; ++f) {
                r.bus.Write8(0x7E07AE, 0x08);
                r.Frame(0);
            }
            objs = r.ppu.GuestObjs().size();
            for (const auto& o : r.ppu.GuestObjs()) bank = o.bank;
            r.Shot("r64_flurry");
        }
        std::snprintf(what, sizeof what, "SMB2's Flurry as a guest in SMB1: %zu objects from bank %d (world 4's, %d)", objs, bank,
                      Games::Guest::kSmb2uBankFirst + 3);
        Check(objs > 0 && bank == Games::Guest::kSmb2uBankFirst + 3, what);
    }
    // And it turns at a pipe: a wall two tiles high (under its head, which
    // passes over it) between it and Mario, whom it walks toward.
    {
        Randomizer::GameSettings all;
        all.enemies = Randomizer::EnemyShuffle::AllGames;
        const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        int wallRight = -1, leftmost = 999;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_pokey_pipe"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const int mx = (Wram(r, 0x0078) << 8) | Wram(r, 0x0219);
            const int column = ((mx + 0x40) >> 4) & 0x0F;
            wallRight = ((mx + 0x40) & ~0x0F) + 0x10;
            auto stage = [&] {
                for (int row : {9, 10}) r.bus.Write8(0x7E0500u + static_cast<uint32_t>(row * 16 + column), 0x54);
            };
            stage();
            r.cart->Smb1().DebugSpawnGuest(2, 0x1A, mx + 0x70, 0xC0);
            for (int f = 0; f < 300; ++f) {
                r.bus.Write8(0x7E07AE, 0x08); // (Mario cannot be hurt)
                stage();
                r.Frame(0);
                const int cam = (Wram(r, 0x071A) << 8) | Wram(r, 0x071C);
                for (const auto& o : r.ppu.GuestObjs()) leftmost = std::min(leftmost, o.x + cam);
            }
            r.Shot("r64_pokey_pipe");
        }
        std::snprintf(what, sizeof what, "SMB2's Pokey walking at a pipe-high wall in SMB1's 1-1 turns there (the wall's right edge %d, its leftmost pixel %d)",
                      wallRight, leftmost);
        Check(wallRight > 0 && leftmost >= wallRight - 2 && leftmost < wallRight + 0x20, what);
    }
}

// R6.2's sweep (a diagnostic, --only guestsweep): the auto-runner through
// each of SMB1's 32 levels as big SMB3 Mario, and the exit each reaches.
void SweepGuestPlayerExits() {
    std::printf("\n-- R6.2 sweep: SMB3 Mario auto-running SMB1's levels --\n");
    int flagpoles = 0, axes = 0, stuck = 0, deaths = 0, pipes = 0;
    for (uint8_t world = 0; world < 8; ++world) {
        for (uint8_t level = 0; level < 4; ++level) {
            Rig r;
            r.smb1GuestPlayer = static_cast<int8_t>(Randomizer::Character::Smb3Mario);
            r.smb1GuestPowerUp = 1;
            if (!r.Boot(FreshDir("smas_randomizer_check_guest_sweep"))) return;
            r.bus.Write8(0x70000E, 0x00);
            r.cart->DebugLaunchFromGameSelect(0x02, world, level);
            for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
            if (!WaitInLevel(r, 1200)) {
                std::printf("  %d-%d: never in control\n", world + 1, level + 1);
                continue;
            }
            auto* g = r.cart->DebugGuestDirector().PlayerFor(3);
            AutoRunner run;
            const uint8_t lives = Wram(r, 0x075A);
            const char* result = "stuck";
            int maxX = 0, sideStates = 0;
            for (int f = 0; f < 9000; ++f) {
                r.Frame(run.Pad(r, g));
                maxX = std::max(maxX, (Wram(r, 0x0078) << 8) | Wram(r, 0x0219));
                const uint8_t st = Wram(r, 0x000F);
                sideStates += st == 0x02 || st == 0x03;
                if (st == 0x04) { result = "flagpole"; ++flagpoles; break; }
                if (Wram(r, 0x0770) == 0x02) { result = "axe"; ++axes; break; }
                if (Wram(r, 0x075A) != lives) { result = "died"; ++deaths; break; }
            }
            if (std::string(result) == "stuck") ++stuck;
            pipes += sideStates > 0;
            std::printf("  %d-%d: %-8s (to x %d%s)\n", world + 1, level + 1, result, maxX, sideStates ? ", through a pipe" : "");
        }
    }
    std::printf("  flagpoles %d, axes %d, deaths %d, stuck %d; %d levels took a pipe\n", flagpoles, axes, deaths, stuck, pipes);
}

void CheckDetour() {
    std::printf("\n-- R4: a detour into another game, and back (Cartridge::BeginDetour) --\n");
    CheckDetourPair(true);
    CheckDetourPair(false);
    CheckSmbGuest(0x02);
    CheckSmbGuest(0x04);
    CheckSmb2uGuest();
    CheckSmb3Guest();
    CheckSmbHost(0x02);
    CheckSmbHost(0x04);
    CheckSmb2uHost();
    CheckSmb3Host();
    CheckSaveInsideDetour();
    CheckRunGenerator();
    CheckRunInPlay();
    CheckSeedSlots();
    CheckDetourPlayers();
    CheckHostCharacters();
    CheckAlwaysPlayAs();
    CheckEveryCast();
    CheckR64Playtest();
}

void CheckSmb3ToadHouse() {
    std::printf("\n-- SMB3: a Toad house's chests as checks, and all three opening (Archipelago mode) --\n");
    constexpr uint16_t kHouse = 0x040C;
    const auto name = [](const std::vector<uint32_t>& ids) {
        std::string text;
        for (uint32_t id : ids) text += " [" + Randomizer::LocationName(id) + "]";
        return text;
    };
    // The cartridge's house: the first chest is the visit.
    const ToadVisit one = VisitToadHouse(false, {1, 0}, "smb3_toad_vanilla");
    Check(one.entered && one.exited && one.items == 1 &&
              one.checks == std::vector<uint32_t>{Randomizer::Smb3ChestLocation(kHouse, 1)},
          "without the option: the middle chest's item, its check, and out:" + name(one.checks));
    // All three: the house stays until the last chest.
    const ToadVisit all = VisitToadHouse(true, {1, 0, 2}, "smb3_toad_box_closed");
    const std::vector<uint32_t> want = {Randomizer::Smb3ChestLocation(kHouse, 1), Randomizer::Smb3ChestLocation(kHouse, 0),
                                        Randomizer::Smb3ChestLocation(kHouse, 2)};
    Check(all.entered && all.checks == want, "with it: three checks, in the order opened:" + name(all.checks));
    Check(all.stayedBetween && all.boxClosed, "after each of the first two the box closes and the house stays");
    Check(all.refusedWhileOut, "a chest does not open while the last one's item is still out");
    Check(all.refusedReopen, "nor does an open chest open again");
    Check(all.exited && all.items == 3, "the third lets the player go, with three items in the box: " +
                                            std::to_string(all.items));
    Check(one.iconFrames == std::vector<int>{0} && all.iconFrames == std::vector<int>{0, 0, 0},
          "without Archipelago items, no chest item is drawn from the icon's bank");

    // Archipelago items: each chest's item is the Archipelago icon in its
    // class's colour (TestItemClass: chest n -> class 1 + n), and nothing
    // reaches the item box or the inventory.
    const ToadVisit ap = VisitToadHouse(true, {1, 0, 2}, "smb3_toad_ap", true);
    std::string frames;
    for (size_t i = 0; i < ap.iconFrames.size(); ++i) {
        frames += " " + std::to_string(ap.iconFrames[i]) + "/" + std::to_string(ap.wrongColorFrames[i]);
    }
    Check(ap.entered && ap.checks == want, "Archipelago items: the same three checks:" + name(ap.checks));
    Check(ap.iconFrames.size() == 3 && ap.iconFrames[0] > 30 && ap.iconFrames[1] > 30 && ap.iconFrames[2] > 30 &&
              ap.wrongColorFrames == std::vector<int>{0, 0, 0},
          "each chest shows the icon in its class's colour (frames right/wrong per chest:" + frames + ")");
    Check(!ap.boxEverOpened && ap.items == 0 && ap.exited && ap.stayedBetween,
          std::string("the item box never opens, the inventory stays empty (") + std::to_string(ap.items) +
              " items), and the house lets go after the third");
}

// SMB1's and The Lost Levels' shells as guests in SMB3: a kicked one that
// runs into a brick breaks it, as SMB3's own shells do (GuestShellHit). In
// 1-1: the guest is stomped into its shell, small Mario walks into it from
// the left, and it slides into a brick column a few cells on.
void CheckSmb3GuestShellBricks() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3 as host: SMB1 and Lost Levels shells break SMB3's bricks --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 3);
    struct Case {
        uint8_t game, id;
        const char* name;
    };
    for (const Case c : {Case{0, 0x00, "SMB1 green Koopa"}, Case{0, 0x02, "SMB1 Buzzy Beetle"},
                         Case{0, 0x03, "SMB1 red Koopa"}, Case{1, 0x00, "Lost Levels green Koopa"},
                         Case{1, 0x02, "Lost Levels Buzzy Beetle"}}) {
        Rig h;
        h.Boot(FreshDir("smas_randomizer_check_smb3_guest_shell"));
        h.save->SwitchMode(h.bus, SaveMode::Randomizer);
        h.save->Records().Put(0, rec);
        auto v8 = [&](uint32_t a) { return h.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        auto w8 = [&](uint32_t a, int v) { h.bus.Write8(0x7E0000u | (a & 0xFFFF), static_cast<uint8_t>(v)); };
        bool stomped = false, broken = false;
        int shellX = -1;
        if (EnterSmb3OneOne(h)) {
            for (int f = 0; f < 30; ++f) h.Frame(0);
            const int mx = v8(Ram::Level_Player_XPosLo) | (v8(Ram::Level_Player_XPosHi) << 8);
            // A tile CODE_23D567 breaks from the side (X = 4): in a range of
            // DATA_21EC13/DATA_21EC03 that probe's bit allows, whose reward
            // (DATA_21EBC3) is 6, a plain brick.
            uint8_t brick = 0;
            for (int t = 1; t < 256 && brick == 0; ++t) {
                for (int i = 6; i >= 0; --i) {
                    const auto u = static_cast<uint32_t>(i);
                    const uint8_t base = h.bus.Read8(0x21EC13 + u);
                    if (static_cast<uint8_t>(t - base) >= h.bus.Read8(0x21EC03 + u) ||
                        (h.bus.Read8(0x21EC23 + 4) & h.bus.Read8(0x21EC1B + u)) == 0) {
                        continue;
                    }
                    if (h.bus.Read8(0x21EBC3 + static_cast<uint8_t>(t - base + h.bus.Read8(0x21EC0B + u))) == 6) {
                        brick = static_cast<uint8_t>(t);
                    }
                    break;
                }
            }
            // The brick column, 128 pixels right of the guest, on the
            // ground row and the one above it (no tileset remap).
            const int brickX = (mx + 48 + 128) & ~0x0F;
            auto cell = [&](int x, int y, bool flags) {
                const uint32_t screen = static_cast<uint32_t>(x >> 8) & 0x0F;
                const uint32_t table = flags ? 0x21821E : 0x218200;
                uint32_t row = h.bus.Read8(table + screen * 2) | (h.bus.Read8(table + screen * 2 + 1) << 8);
                if ((y >> 8) != 0) row += 0x100;
                return 0x7E0000u | ((row + ((static_cast<uint32_t>(y) & 0xF0) | ((static_cast<uint32_t>(x) & 0xFF) >> 4))) & 0xFFFF);
            };
            for (int y : {384, 400}) {
                h.bus.Write8(cell(brickX, y, false), brick);
                h.bus.Write8(cell(brickX, y, true), 0x00);
            }
            Check(brick != 0 && h.cart->Smb3().DebugLevelTile(brickX + 8, 408) == brick,
                  std::string(c.name) + ": a brick column staged in 1-1's tiles");
            h.cart->Smb3().DebugSpawnGuest(c.game, c.id, mx + 48, 400);
            h.Frame(0);
            // Mario dropped onto it: its shell.
            const int x = mx + 48;
            w8(Ram::Level_Player_XPosLo, x);
            w8(Ram::Level_Player_XPosHi, x >> 8);
            w8(Ram::Level_Player_YPosLo, 330);
            w8(Ram::Level_Player_YPosHi, 330 >> 8);
            w8(Ram::Level_Player_YSpeed, 0x20);
            w8(0xA6, 0x01);
            bool wasFalling = false;
            for (int f = 0; f < 120 && !stomped; ++f) {
                h.Frame(0);
                const int8_t ySpeed = static_cast<int8_t>(v8(Ram::Level_Player_YSpeed));
                wasFalling = wasFalling || ySpeed > 0;
                stomped = wasFalling && ySpeed <= -0x30;
            }
            // Mario back on the ground two cells left of the shell, which
            // he walks into (blinking, so nothing hurts him).
            for (int f = 0; f < 8; ++f) h.Frame(0);
            const int cameraX = v8(0x0210) | (v8(0x12) << 8);
            for (const auto& o : h.ppu.GuestObjs()) {
                if (o.y < 192 && (shellX < 0 || cameraX + o.x < shellX)) shellX = cameraX + o.x;
            }
            if (shellX >= 0) {
                const int start = shellX - 32;
                w8(Ram::Level_Player_XPosLo, start);
                w8(Ram::Level_Player_XPosHi, start >> 8);
                w8(Ram::Level_Player_YPosLo, 384);
                w8(Ram::Level_Player_YPosHi, 384 >> 8);
                w8(Ram::Level_Player_YSpeed, 0x00);
                for (int f = 0; f < 240 && !broken; ++f) {
                    w8(Ram::Level_Player_HurtTimer, 0x20);
                    h.Frame(f < 30 ? Input::kRight : 0);
                    broken = h.cart->Smb3().DebugLevelTile(brickX + 8, 408) != brick;
                }
            }
        }
        Check(stomped && shellX >= 0 && broken,
              std::string(c.name) + ": stomped (" + (stomped ? "yes" : "no") + "), kicked, and its shell breaks the brick (" +
                  (broken ? "yes" : "no") + ")");
    }
}

// Entries a level needs (Randomizer::ShellEntries, KeptEntries): 2-3's two
// green Koopas at the end of its main area are only ever dealt a shell that
// breaks SMB3's bricks, and 5-6's Para-Beetles are never shuffled -- in both
// pool versions, with or without enemies from all games -- while the same
// enemies elsewhere still shuffle. Then 2-3 and 5-6 loaded, their buffered
// lists read back.
void CheckSmb3RequiredEnemies() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: 2-3's Koopas stay shells, 5-6's Para-Beetles stay --\n");
    constexpr uint32_t kList23 = 0x27F7A0, kList56 = 0x27F4F0;
    const fs::path boot = FreshDir("smas_randomizer_check_required");
    Rig b;
    if (!b.Boot(boot)) {
        Check(false, "boot");
        return;
    }
    auto rom = [&](uint32_t a) { return b.bus.Read8(a); };
    Check(rom(kList23 + 0x2B) == 0x6C && rom(kList23 + 0x2C) == 0x8B && rom(kList23 + 0x2E) == 0x6C &&
              rom(kList23 + 0x2F) == 0x8D && rom(kList23 + 0x31) == 0xFF,
          "2-3's main list ends with the two green Koopas, at columns $8B and $8D");
    std::vector<uint32_t> beetles;
    for (uint32_t y = 1; rom(kList56 + y) != 0xFF && y < 0x300; y += 3) {
        if (rom(kList56 + y) == 0x9F) beetles.push_back(y);
    }
    Check(beetles.size() == 16, "5-6's main list holds 16 Para-Beetles (" + std::to_string(beetles.size()) + ")");

    const auto smb3Shells = Randomizer::ShellEnemies(3), smbShells = Randomizer::ShellEnemies(0);
    auto isShell = [&](const Randomizer::EnemyPick& p) {
        const auto pool = p.game == 3 ? smb3Shells : (p.game <= 1 ? smbShells : std::span<const uint8_t>{});
        return std::find(pool.begin(), pool.end(), p.id) != pool.end();
    };
    int picks = 0, shells = 0, guestShells = 0, kept = 0, elsewhereMoved = 0, elsewhere = 0;
    for (uint64_t seed = 1; seed <= 64; ++seed) {
        for (auto shuffle : {Randomizer::EnemyShuffle::OwnGame, Randomizer::EnemyShuffle::AllGames}) {
            Randomizer::GameSettings s;
            s.enemies = shuffle;
            auto rec = Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(s), seed);
            for (uint16_t pool : {uint16_t{1}, uint16_t{2}}) {
                rec.enemyMap[5] = pool;
                for (uint32_t y : {0x2Bu, 0x2Eu}) {
                    const auto p = Randomizer::PickEnemyAcross(3, rec.enemyMap, 0x6C, (kList23 << 8) | y);
                    ++picks;
                    shells += isShell(p);
                    guestShells += isShell(p) && p.game != 3;
                    // PickEnemy (no guests) too.
                    const uint8_t own = Randomizer::PickEnemy(3, rec.enemyMap, 0x6C, (kList23 << 8) | y);
                    shells -= std::find(smb3Shells.begin(), smb3Shells.end(), own) == smb3Shells.end();
                }
                for (uint32_t y : beetles) {
                    const auto p = Randomizer::PickEnemyAcross(3, rec.enemyMap, 0x9F, (kList56 << 8) | y);
                    kept += p.game == 3 && p.id == 0x9F && Randomizer::PickEnemy(3, rec.enemyMap, 0x9F, (kList56 << 8) | y) == 0x9F;
                    // The same Para-Beetle in another list (5-6's own key
                    // with the list moved) still shuffles.
                    const auto q = Randomizer::PickEnemyAcross(3, rec.enemyMap, 0x9F, ((kList56 + 0x100) << 8) | y);
                    ++elsewhere;
                    elsewhereMoved += q.game != 3 || q.id != 0x9F;
                }
            }
        }
    }
    char what[200];
    std::snprintf(what, sizeof what, "2-3's two entries: %d of %d picks a brick-breaking shell (%d of them a guest's)", shells,
                  picks, guestShells);
    Check(shells == picks && guestShells > 0, what);
    std::snprintf(what, sizeof what, "5-6's Para-Beetles: %d of %zu kept; the same entries in another list moved %d of %d times",
                  kept, beetles.size() * 256, elsewhereMoved, elsewhere);
    Check(kept == static_cast<int>(beetles.size()) * 256 && elsewhereMoved > elsewhere / 2, what);

    // In play: each level loaded with an own-game record, its buffered list.
    Randomizer::GameSettings own;
    own.enemies = Randomizer::EnemyShuffle::OwnGame;
    const auto rec = Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(own), 5);
    struct Level {
        uint32_t level, sprites;
        uint8_t tileset;
        const char* name;
    };
    for (const Level l : {Level{0x25E920, kList23, 9, "2-3"}, Level{0x25BC18, kList56, 13, "5-6"}}) {
        Rig r;
        r.Boot(FreshDir("smas_randomizer_check_required_play"));
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, rec);
        bool in = false;
        if (Smb3ToMap(r, 0)) {
            r.cart->Smb3().DebugForceLevel(l.level, l.sprites, l.tileset);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
            r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x40);
            r.Frame(0);
            const int before = r.smb3LevelFrames;
            for (int f = 0; f < 900 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
            in = r.smb3LevelFrames >= before + 2;
        }
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        const uint32_t list = w8(Ram::Level_SpriteDataPtrLo) | (w8(Ram::Level_SpriteDataPtrLo + 1) << 8) |
                              (static_cast<uint32_t>(w8(Ram::Level_SpriteDataPtrLo + 2)) << 16);
        std::string got;
        bool ok = in && list == l.sprites;
        int moved = 0;
        for (uint32_t y = 1; ok && r.bus.Read8(list + y) != 0xFF && y < 0x300; y += 3) {
            const uint8_t was = r.bus.Read8(list + y), now = w8(Ram::Level_SpriteListData + y);
            moved += was != now;
            if (l.sprites == kList23 && (y == 0x2B || y == 0x2E)) {
                ok = ok && std::find(smb3Shells.begin(), smb3Shells.end(), now) != smb3Shells.end();
                char e[16];
                std::snprintf(e, sizeof e, " $%02X", now);
                got += e;
            }
            if (l.sprites == kList56 && was == 0x9F) ok = ok && now == 0x9F;
        }
        std::snprintf(what, sizeof what, "%s loaded (list $%06X): %s%s; %d other entries moved", l.name, list,
                      l.sprites == kList23 ? "its Koopas' entries hold" : "every Para-Beetle stays",
                      got.c_str(), moved);
        Check(ok, what);
        if (l.sprites == kList23) r.Shot("smb3_2_3_start");
    }
    std::error_code ec;
    fs::remove_all(boot, ec);
}

// 2-3 played with its end Koopas dealt SMB1's (enemies from all games): the
// brick mound over the exit pipe, between its staircase and its column. Mario,
// small the whole way (so every brick broken is a shell's), is carried over
// the level to the Koopas, drops onto one and walks into the shells.
void CheckSmb3GuestShellsIn23() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: 2-3's end with SMB1 Koopas, their shells dig to the pipe --\n");
    constexpr uint32_t kList23 = 0x27F7A0;
    constexpr uint8_t kBrick = 0x67; // 2-3's brick (tileset 9)
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    Randomizer::Record rec;
    bool found = false;
    for (uint64_t seed = 1; seed < 200 && !found; ++seed) {
        rec = Randomizer::Generate(3, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), seed);
        const auto p = Randomizer::PickEnemyAcross(3, rec.enemyMap, 0x6C, (kList23 << 8) | 0x2B);
        const auto q = Randomizer::PickEnemyAcross(3, rec.enemyMap, 0x6C, (kList23 << 8) | 0x2E);
        found = p.game == 0 && q.game == 0;
    }
    Check(found, "a seed deals both of 2-3's end Koopas to SMB1");
    Rig r;
    r.Boot(FreshDir("smas_randomizer_check_2_3"));
    r.save->SwitchMode(r.bus, SaveMode::Randomizer);
    r.save->Records().Put(0, rec);
    bool in = false;
    if (Smb3ToMap(r, 0)) {
        r.cart->Smb3().DebugForceLevel(0x25E920, kList23, 9);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_YPosLo, 0x20);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosHi, 0x00);
        r.bus.Write8(0x7E0000u | Ram::Overworld_Mario_XPosLo, 0x40);
        r.Frame(0);
        const int before = r.smb3LevelFrames;
        for (int f = 0; f < 900 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0);
        in = r.smb3LevelFrames >= before + 2;
    }
    auto v8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
    auto w8 = [&](uint32_t a, int v) { r.bus.Write8(0x7E0000u | (a & 0xFFFF), static_cast<uint8_t>(v)); };
    auto bricks = [&] {
        int n = 0;
        for (int row = 0x0C; row <= 0x19; ++row) {
            for (int col = 0x80; col <= 0x90; ++col) n += r.cart->Smb3().DebugLevelTile(col * 16 + 8, row * 16 + 8) == kBrick;
        }
        return n;
    };
    const int before = bricks();
    // Carried: X two pixels a frame at row $0E, over column $8A.
    for (int f = 0; in && f < 3000; ++f) {
        const int mx = v8(Ram::Level_Player_XPosLo) | (v8(Ram::Level_Player_XPosHi) << 8);
        if (mx >= 0x8A * 16) break;
        w8(Ram::Level_Player_HurtTimer, 0x20);
        w8(Ram::Level_Player_XPosLo, mx + 2);
        w8(Ram::Level_Player_XPosHi, (mx + 2) >> 8);
        w8(Ram::Level_Player_YPosLo, 0xE0);
        w8(Ram::Level_Player_YPosHi, 0x00);
        w8(Ram::Level_Player_YSpeed, 0x00);
        r.Frame(0);
    }
    // Dropped, a step right into the shells and one back, then left alone.
    bool small = true;
    for (int g = 0; in && g < 600; ++g) {
        w8(Ram::Level_Player_HurtTimer, 0x20);
        r.Frame(g >= 60 && g < 90 ? Input::kRight : (g >= 150 && g < 180 ? Input::kLeft : 0));
        small = small && v8(Ram::Level_Player_CurrentPowerUp) == 0;
    }
    r.Shot("smb3_2_3_guest_shells");
    char what[160];
    std::snprintf(what, sizeof what, "the SMB1 shells break %d of the mound's %d bricks (small Mario breaks none)",
                  before - bricks(), before);
    Check(in && small && before - bricks() >= 5, what);
}

} // namespace

// R6.5 play-testing (2026-10-11): SMB3's Mario in SMB2. Four reports, one
// rig each: drawn against SMB2's vertical camera while it moves with the
// player locked; his skid dust at his feet; Pidgit's magic carpet steered
// and ridden; no guest drawn over the pause menu, the death or the preview.
void CheckSmb2HostPlaytest() {
    namespace Ram = Games::SMB2U::Ram;
    std::printf("\n-- R6.5 play-testing: SMB3's Mario in SMB2 (the vertical camera, skid dust, the magic carpet, other screens) --\n");
    char what[300];
    auto h8 = [](Rig& r, uint32_t a) { return r.bus.Read8(0x7E0000u | a); };
    auto cameraY = [&](Rig& r) { return h8(r, Ram::Global_CameraYPosLo) | (h8(r, Ram::Global_CameraYPosHi) << 8); };
    auto bodyObjs = [](Rig& r) {
        std::vector<Soup::PPU::GuestObj> out;
        for (const auto& o : r.ppu.GuestObjs()) if (o.bank != Games::Guest::kPlayerGaugeBank) out.push_back(o);
        return out;
    };
    const auto saved = g_guestWho;
    const auto who = g_guestWho = Randomizer::Character::Smb3Mario;
    // 1-1 opens with a fall down a vertical area, which the camera follows
    // in moves of 4 pixels a frame with the player locked: his sprite keeps
    // its place against the proxy's on-screen position throughout.
    {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 0, "smas_randomizer_check_smb2_play_camera", 0, 0)) {
            Check(false, "SMB2's 1-1 with SMB3's Mario");
            g_guestWho = saved;
            return;
        }
        int ref = -9999, worst = 0, moving = 0;
        for (int f = 0; f < 140; ++f) {
            r.Frame(0);
            const auto objs = bodyObjs(r);
            if (objs.empty()) continue;
            int top = 0xFF;
            for (const auto& o : objs) top = std::min<int>(top, o.y);
            const int py = h8(r, Ram::Player_YPosLo) | (h8(r, Ram::Player_YPosHi) << 8);
            const int d = top - (py - cameraY(r));
            if (ref == -9999) ref = d;
            worst = std::max(worst, std::abs(d - ref));
            if (h8(r, 0xD8) != 0) ++moving;
        }
        std::snprintf(what, sizeof what, "SMB2's vertical camera: drawn where the proxy is through its moves (%d moving frames, worst drift %d px)", moving, worst);
        Check(moving > 30 && worst == 0, what);
    }
    // A skid on 4-1, flattened: his dust beside his feet, not where his own
    // camera would put it.
    {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 0, "smas_randomizer_check_smb2_play_skid")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
        for (int f = 0; f < 20; ++f) { FlattenSmb2(r, feetRow); r.Frame(0); }
        const size_t standing = bodyObjs(r).size();
        for (int f = 0; f < 80; ++f) { FlattenSmb2(r, feetRow); r.Frame(Input::kRight | Input::kY); }
        int dustFrames = 0, misplaced = 0;
        for (int f = 0; f < 24; ++f) {
            FlattenSmb2(r, feetRow);
            r.Frame(Input::kLeft);
            const auto objs = bodyObjs(r);
            if (objs.size() <= standing) continue;
            ++dustFrames;
            const int feet = g->State().y + 0x20 - cameraY(r);
            for (const auto& o : objs) if (o.y < feet - 0x28 || o.y > feet) ++misplaced;
        }
        std::snprintf(what, sizeof what, "his skid dust is drawn at his feet (%d frames with dust, %d sprites away from him)", dustFrames, misplaced);
        Check(dustFrames > 10 && misplaced == 0, what);
    }
    // Pidgit's carpet on 4-1: standing on it he steers it with the d-pad and
    // it carries him; a jump lets go.
    {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 0, "smas_randomizer_check_smb2_play_carpet")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
        for (int f = 0; f < 20; ++f) { FlattenSmb2(r, feetRow, false); r.Frame(0); }
        const int feet = g->State().y + 0x20;
        r.cart->Smb2u().GuestSpawnSlot(0, 0x41, static_cast<uint16_t>(g->State().x + 0x30), static_cast<uint16_t>(feet - 0x30));
        r.bus.Write8(0x7E0000u | Ram::NorSpr41_MagicCarpet_DespawnTimer, 0xFF); // (a Pidgit's lasts $A0 x 4 frames)
        FlattenSmb2(r, feetRow, false);
        r.Frame(0);
        auto cx = [&] { return h8(r, Ram::NorSpr_XPosLo) | (h8(r, Ram::NorSpr_XPosHi) << 8); };
        auto cy = [&] { return h8(r, Ram::NorSpr_YPosLo) | (h8(r, Ram::NorSpr_YPosHi) << 8); };
        g->Place(cx() + 8, cy() - 0x22, true, Games::Guest::PlayerHostView{Games::Guest::kSmb2u, h8(r, 0x04C1) | (h8(r, 0x04BF) << 8), cameraY(r)});
        for (int f = 0; f < 20; ++f) { FlattenSmb2(r, feetRow, false); r.Frame(0); }
        int riding = 0, offCarpet = 0;
        const int x0 = cx(), y0 = cy();
        auto ride = [&](uint16_t pad, int frames) {
            for (int f = 0; f < frames; ++f) {
                FlattenSmb2(r, feetRow, false);
                r.Frame(pad);
                if (h8(r, Ram::Player_RidingMagicCarpetFlag) == 0) continue;
                ++riding;
                if (std::abs(g->State().x - (cx() + 8)) > 1 || std::abs(g->State().y - (cy() - 0x1A)) > 2) ++offCarpet;
            }
        };
        ride(Input::kRight, 50);
        const int right = cx() - x0;
        ride(Input::kUp, 30);
        const int up = y0 - cy();
        bool letGo = false;
        for (int f = 0; f < 10 && !letGo; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame(Input::kB);
            letGo = h8(r, Ram::Player_RidingMagicCarpetFlag) == 0 && !g->State().onGround;
        }
        std::snprintf(what, sizeof what, "Pidgit's carpet: ridden (%d frames, %d off it), steered right %d px and up %d px, and a jump lets go (%s)", riding,
                      offCarpet, right, up, letGo ? "yes" : "no");
        Check(riding >= 75 && offCarpet == 0 && right > 30 && up > 20 && letGo, what);
        r.Shot("guest_player_smb2_carpet");
    }
    // The pause menu, then a death from it (L+R and Select) through the
    // preview and back into the level: on every frame without a level frame,
    // no guest sprite; on every level frame, his.
    {
        Rig r;
        if (!EnterSmb2AsGuest(r, who, 0, "smas_randomizer_check_smb2_play_screens")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        for (int f = 0; f < 30; ++f) r.Frame(0);
        int lastLevel = r.smb2LevelFrames, idle = 0, longestIdle = 0, leaks = 0, played = 0, missing = 0;
        auto frame = [&](uint16_t pad) {
            r.Frame(pad);
            idle = r.smb2LevelFrames == lastLevel ? idle + 1 : 0;
            lastLevel = r.smb2LevelFrames;
            longestIdle = std::max(longestIdle, idle);
            if (idle >= 2 && !r.ppu.GuestObjs().empty()) ++leaks; // (the frame after the last level frame still presents it)
            if (idle == 0) {
                ++played;
                if (r.ppu.GuestObjs().empty()) ++missing;
            }
        };
        frame(Input::kStart);
        for (int f = 0; f < 60; ++f) frame(0);
        const bool paused = idle >= 50;
        r.Shot("guest_player_smb2_pause");
        frame(Input::kL | Input::kR);
        frame(Input::kL | Input::kR | Input::kSelect);
        const int before = played;
        for (int f = 0; f < 900; ++f) frame(0);
        std::snprintf(what, sizeof what, "not drawn over the pause menu (%s), the death or the preview (%d frames drawn with no level frame; longest %d), "
                      "and drawn on every level frame (%d missing of %d; %d after the death)", paused ? "open" : "NOT OPEN", leaks, longestIdle, missing,
                      played, played - before);
        Check(paused && leaks == 0 && longestIdle > 60 && missing == 0 && played - before > 100, what);
    }
    // His attacks hit what a thrown vegetable hits, the way it hits it: a POW,
    // a log, a potion, a vegetable, a mushroom block, a key and Birdo's
    // crystal are passed through; a Shy Guy is knocked out and dies with
    // SMB2's kill sound (CODE_12BB1C); Birdo takes a hit point a hit, with
    // the stun sound and her flashing. For SMB3's fire Mario and SMB1's.
    for (const auto attacker : {Randomizer::Character::Smb3Mario, Randomizer::Character::Smb1Mario}) {
        g_guestWho = attacker;
        struct Target {
            uint8_t id;
            const char* name;
        };
        const Target untouched[] = {{0x3A, "POW"}, {0x3B, "falling log"}, {0x3E, "potion"}, {0x32, "vegetable"},
                                    {0x39, "mushroom block"}, {0x3D, "key"}, {0x44, "crystal"}};
        auto fire = [&](uint8_t id, int frames, auto&& each, int height = 0x10) {
            Rig r;
            if (!EnterSmb2AsGuest(r, attacker, 2, "smas_randomizer_check_smb2_play_fire")) return false;
            auto* g = GuestOf(r);
            for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
            const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
            for (int f = 0; f < 20; ++f) { FlattenSmb2(r, feetRow, false); r.Frame(0); }
            const int feet = g->State().y + 0x20;
            r.cart->Smb2u().GuestSpawnSlot(0, id, static_cast<uint16_t>(g->State().x + 0x40), static_cast<uint16_t>(feet - height));
            for (int f = 0; f < frames; ++f) {
                FlattenSmb2(r, feetRow, false);
                r.Frame((f % 12) == 0 ? Input::kY : 0);
                if (!each(r)) break;
            }
            return true;
        };
        int spared = 0;
        std::string hitNames;
        for (const Target& t : untouched) {
            bool hit = false;
            fire(t.id, 90, [&](Rig& r) {
                hit = hit || (h8(r, 0x005B) & 0x10) != 0 || h8(r, Ram::NorSpr_FlashingTimer) != 0 ||
                      (h8(r, Ram::NorSpr_SpriteID) == t.id && h8(r, Ram::NorSpr_CurrentStatus) == 0x02);
                return true;
            });
            if (hit) hitNames += std::string(" ") + t.name; else ++spared;
        }
        std::snprintf(what, sizeof what, "%s's fireballs pass through what a vegetable does not hit (%d of %zu spared;%s)",
                      Randomizer::CharacterName(attacker), spared, std::size(untouched), hitNames.empty() ? " none hit" : hitNames.c_str());
        Check(spared == static_cast<int>(std::size(untouched)), what);
        bool knocked = false, dead = false, killSound = false;
        int burstFrames = 0, burstOff = 0, hitY = -1;
        const bool smb3Fire = attacker == Randomizer::Character::Smb3Mario;
        fire(0x01, 120, [&](Rig& r) {
            // SMB3's burst (CODE_27B95E's tiles, DATA_21C71D): drawn where
            // the fireball met the Shy Guy, not above it.
            if (smb3Fire) {
                const int cy = h8(r, Ram::Global_CameraYPosLo) | (h8(r, Ram::Global_CameraYPosHi) << 8);
                if (hitY < 0 && (h8(r, 0x005B) & 0x10) != 0) {
                    hitY = (h8(r, Ram::NorSpr_YPosLo) | (h8(r, Ram::NorSpr_YPosHi) << 8)) - cy;
                }
                bool burst = false;
                for (const auto& o : r.ppu.GuestObjs()) {
                    if (o.bank != Games::Guest::PlayerBankFor(Games::Guest::kSmb3)) continue;
                    for (uint32_t i = 0; i < 4; ++i) {
                        const uint8_t t = r.bus.Read8(0x21C71D + i);
                        if ((o.tile & 0xFF) != t && (o.tile & 0xFF) != static_cast<uint8_t>(t + 1)) continue;
                        burst = true;
                        if (hitY >= 0 && std::abs(static_cast<int>(o.y) - hitY) > 0x10) ++burstOff;
                    }
                }
                if (burst && hitY >= 0) ++burstFrames;
            }
            knocked = knocked || (h8(r, 0x005B) & 0x10) != 0;
            dead = dead || h8(r, Ram::NorSpr_CurrentStatus) == 0x02;
            killSound = killSound || h8(r, 0x1DE4) == Games::SMB2U::Def::Define_SMAS_Sound0060_SMB2UKillEnemy; // (port 0's last sound, the frame it went)
            return !(dead && killSound && (!smb3Fire || burstFrames > 6));
        });
        std::snprintf(what, sizeof what, "%s's fireball knocks a Shy Guy out (%s), and it dies as SMB2's do (%s), with the kill sound (%s)",
                      Randomizer::CharacterName(attacker), knocked ? "yes" : "no", dead ? "yes" : "no", killSound ? "yes" : "no");
        Check(knocked && dead && killSound, what);
        if (smb3Fire) {
            std::snprintf(what, sizeof what, "SMB3 Mario's fireball bursts where it hit the Shy Guy (%d frames of burst, %d sprites more than 16 px off)",
                          burstFrames, burstOff);
            Check(burstFrames > 3 && burstOff == 0, what);
        }
        int hp0 = -1, hpMin = 0xFF, flashing = 0;
        bool stun = false, firstHitKilled = false;
        fire(0x1C, 240, [&](Rig& r) {
            if (h8(r, Ram::NorSpr_SpriteID) != 0x1C) return true;
            const int hp = h8(r, 0x0465);
            if (hp0 < 0) hp0 = hp;
            if (hp < hpMin) hpMin = hp;
            if (h8(r, Ram::NorSpr_FlashingTimer) != 0) ++flashing;
            stun = stun || (h8(r, 0x1DE7) & 0x7F) == Games::SMB2U::Def::Define_SMAS_Sound0063_StunEnemy; // (port 3's, less $1DEF's repeat bit)
            if (hp == hp0 - 1 || flashing == 0) firstHitKilled = firstHitKilled || (h8(r, 0x005B) & 0x10) != 0;
            return true;
        }, 0x20); // (Birdo is 32 pixels tall)
        std::snprintf(what, sizeof what, "%s's fireballs hit Birdo as vegetables do: hit points %d down to %d, %d frames flashing, the stun sound (%s), "
                      "not killed by the first (%s)", Randomizer::CharacterName(attacker), hp0, hpMin, flashing, stun ? "yes" : "no",
                      firstHitKilled ? "KILLED" : "yes");
        Check(hp0 > 0 && hpMin < hp0 && flashing > 20 && stun && !firstHitKilled, what);
    }
    // What he pulls out of the ground: an SMB3 character holds it where SMB3
    // holds a carried sprite (in front of him, at his hands), in his own
    // carrying pose, and throws it with SMB3's kick; it rises there from the
    // ground and never over his head. SMB1's Mario, who carries nothing in
    // SMB1, keeps SMB2's place for it.
    {
        namespace S3 = Games::SMB3::Ram;
        auto cell = [](int column, int row) { return 0x7E2000u + static_cast<uint32_t>((column >> 4) * 0xF0 + row * 16 + (column & 0x0F)); };
        struct CarryCase {
            Randomizer::Character who;
            uint8_t powerUp;
        };
        for (const CarryCase c : {CarryCase{Randomizer::Character::Smb3Mario, 0}, CarryCase{Randomizer::Character::Smb3Mario, 1},
                                  CarryCase{Randomizer::Character::Smb1Mario, 0}}) {
            g_guestWho = c.who;
            const bool smb3 = c.who == Randomizer::Character::Smb3Mario;
            Rig r;
            if (!EnterSmb2AsGuest(r, c.who, c.powerUp, "smas_randomizer_check_smb2_play_carry")) return;
            auto* g = GuestOf(r);
            for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
            FlattenSmb2(r, feetRow);
            for (int f = 0; f < 4; ++f) r.Frame(0);
            const int column = (g->State().x + 8) >> 4;
            for (int k = column - 1; k <= column + 1; ++k) r.bus.Write8(cell(k, feetRow - 1), 0x45);
            r.Frame(0);
            auto slotPos = [&](uint8_t k) {
                return std::pair<int, int>{h8(r, Ram::NorSpr_XPosLo + k) | (h8(r, Ram::NorSpr_XPosHi + k) << 8),
                                           static_cast<int16_t>(h8(r, Ram::NorSpr_YPosLo + k) | (h8(r, Ram::NorSpr_YPosHi + k) << 8))};
            };
            bool holding = false;
            int overHead = 0;
            for (int f = 0; f < 40 && !holding; ++f) {
                r.Frame(f == 0 ? Input::kY : 0);
                holding = h8(r, Ram::Player_CarryingSomethingFlag) != 0 && h8(r, Ram::Player_CurrentState) == 0x00;
                if (smb3 && h8(r, Ram::Player_CarryingSomethingFlag) != 0) {
                    const uint8_t k = h8(r, Ram::Player_CarriedSpriteIndex);
                    if (slotPos(k).second < g->CarryPosition().y) ++overHead;
                }
            }
            const uint8_t k = h8(r, Ram::Player_CarriedSpriteIndex);
            int atHands = 0, frames = 0, pose = 0, sides = 0, smb2Place = 0;
            int lastSide = 0;
            for (int f = 0; f < 40 && holding; ++f) {
                r.Frame(f >= 20 && f < 24 ? Input::kLeft : 0); // (a turn, then standing)
                ++frames;
                const auto [sx, sy] = slotPos(k);
                const Games::Guest::Cell at = g->CarryPosition();
                if (sx == at.x && sy == at.y) ++atHands;
                if (sx == g->State().x) ++smb2Place;
                if (smb3 && g->DebugPeek(0x7E0000u | S3::Level_Player_ShowCarryingAnimationFlag) != 0) ++pose;
                const int side = sx > g->State().x ? 1 : sx < g->State().x ? -1 : 0;
                if (side != 0 && side != lastSide) ++sides;
                lastSide = side;
            }
            bool kicked = false;
            for (int f = 0; f < 6 && holding && !kicked; ++f) {
                r.Frame(f == 0 ? Input::kY : 0);
                kicked = smb3 && g->DebugPeek(0x7E0000u | S3::Level_Player_KickAnimationTimer) != 0;
            }
            if (smb3) {
                std::snprintf(what, sizeof what, "%s (%s) holds what he pulls at SMB3's carry spot (%d of %d frames), on both sides as he turns (%d), "
                              "in his carrying pose (%d), never over his head on the way up (%d frames), and throws it with his kick (%s)",
                              Randomizer::CharacterName(c.who), c.powerUp ? "big" : "small", atHands, frames, sides, pose, overHead,
                              kicked ? "yes" : "no");
                Check(holding && frames > 30 && atHands == frames && sides >= 2 && pose == frames && overHead == 0 && kicked, what);
                r.Shot(c.powerUp ? "guest_player_smb2_carry_big" : "guest_player_smb2_carry");
            } else {
                std::snprintf(what, sizeof what, "%s carries what he pulls where SMB2 puts it, over his head (%d of %d frames)",
                              Randomizer::CharacterName(c.who), smb2Place, frames);
                Check(holding && frames > 30 && smb2Place == frames, what);
            }
        }
    }
    // His star ending before the host's (a longer Starman, as Archipelago's
    // star setting gives SMB2): the host's level music comes back, as its own
    // countdown would bring it, instead of the star music playing on.
    {
        g_guestWho = Randomizer::Character::Smb3Mario;
        Rig r;
        if (!EnterSmb2AsGuest(r, Randomizer::Character::Smb3Mario, 2, "smas_randomizer_check_smb2_play_star")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
        for (int f = 0; f < 20; ++f) { FlattenSmb2(r, feetRow, false); r.Frame(0); }
        r.cart->Smb2u().GuestSpawnSlot(0, 0x45, static_cast<uint16_t>(g->State().x), static_cast<uint16_t>(g->State().y + 0x10)); // SMB2's Starman, on him
        bool starred = false;
        for (int f = 0; f < 30 && !starred; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame(0);
            starred = g->State().star && h8(r, Ram::Player_StarPowerTimer) != 0;
        }
        r.bus.Write8(0x7E0000u | Ram::Player_StarPowerTimer, 0x7F); // (SMB2's own star now outlasts his)
        bool ended = false, levelMusic = false;
        int after = 0;
        for (int f = 0; f < 1500 && after < 8; ++f) {
            FlattenSmb2(r, feetRow, false);
            r.Frame(0);
            if (!g->State().star) ended = true;
            if (ended) {
                ++after;
                levelMusic = levelMusic || (h8(r, 0x1DE6) == h8(r, 0x0546) && h8(r, 0x0546) != 0); // (port 2's last music, the frame it went)
            }
        }
        std::snprintf(what, sizeof what, "SMB2: his star (collected: %s) ends before SMB2's timer reaches its music point (ended: %s): the level's "
                      "music comes back (%s), SMB2's star is over (timer %u)", starred ? "yes" : "no", ended ? "yes" : "no", levelMusic ? "yes" : "no",
                      h8(r, Ram::Player_StarPowerTimer));
        Check(starred && ended && levelMusic && h8(r, Ram::Player_StarPowerTimer) == 0, what);
    }
    {
        namespace S3 = Games::SMB3::Ram;
        g_guestWho = Randomizer::Character::Smb1Mario;
        Rig r;
        if (!EnterSmb3AsGuest(r, Randomizer::Character::Smb1Mario, 1, "smas_randomizer_check_smb3_play_star")) return;
        auto* g = GuestOf(r);
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        for (int f = 0; f < 60; ++f) r.Frame(0);
        // SMB3's Starman as CODE_23BFA7 makes it, and his own star (the
        // pickup table's), with SMB3's timer far from its music point.
        r.bus.Write8(0x7E0000u | S3::Level_Player_StarPowerTimer, 0xF0);
        r.bus.Write8(0x7E0000u | S3::Global_MusicCh1, static_cast<uint8_t>(Games::SMB3::Def::LevelMusic_HaveStar));
        g->Give(Games::Guest::Item::Star);
        r.Frame(0);
        const bool starMusic = w8(0x1206) == Games::SMB3::Def::LevelMusic_HaveStar; // (port 2's last music)
        bool ended = false, levelMusic = false;
        int after = 0;
        for (int f = 0; f < 1500 && after < 4; ++f) {
            // SMB3's star held well above its music point while his lasts
            // (a longer Starman than his own).
            if (!ended) r.bus.Write8(0x7E0000u | S3::Level_Player_StarPowerTimer, 0xF0);
            r.Frame(0);
            if (!g->State().star) ended = true;
            if (ended) {
                ++after;
                levelMusic = levelMusic || (w8(0x1206) == w8(0x1062) && w8(0x1062) != 0);
            }
        }
        std::snprintf(what, sizeof what, "SMB3: SMB1 Mario's star (its music: %s) ends with SMB3's timer above its music point (ended: %s): the level's "
                      "music comes back (%s), SMB3's star is over (timer %u)", starMusic ? "yes" : "no", ended ? "yes" : "no", levelMusic ? "yes" : "no",
                      w8(S3::Level_Player_StarPowerTimer));
        Check(starMusic && ended && levelMusic && w8(S3::Level_Player_StarPowerTimer) == 0, what);
    }
    // A vine grabbed mid-somersault (big, with a star, a running jump): the
    // somersault ends with the grab, as landing ends it in SMB3, so he climbs
    // in his own climbing pose (with the somersault's frames he shifted from
    // side to side), and steps off the vine and falls without spinning.
    {
        namespace S3 = Games::SMB3::Ram;
        g_guestWho = Randomizer::Character::Smb3Mario;
        Rig r;
        if (!EnterSmb2AsGuest(r, Randomizer::Character::Smb3Mario, 1, "smas_randomizer_check_smb2_play_vine")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        for (int f = 0; f < 20; ++f) r.Frame(0);
        const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
        auto put = [&](int x, int row, uint8_t tile) {
            r.bus.Write8(0x7E2000u + static_cast<uint32_t>((x >> 8) * 0xF0 + row * 16 + ((x >> 4) & 0x0F)), tile);
        };
        const int vineX = (g->State().x + 0x40) & ~0x0F;
        g->Give(Games::Guest::Item::Star);
        auto spin = [&] { return g->DebugPeek(0x7E0000u | S3::Level_Player_SomersaultJumpFlag) != 0; };
        bool somersault = false, grabbed = false, letGo = false, fell = false;
        int frames = 0, spinning = 0, posed = 0, spunAfter = 0;
        for (int f = 0; f < 260; ++f) {
            if (!grabbed) {
                FlattenSmb2(r, feetRow);
                for (int row = 1; row < feetRow; ++row) put(vineX, row, 0x80);
            }
            // Up the vine with a running jump into it, then off it to the right.
            uint16_t pad = static_cast<uint16_t>(Input::kUp | Input::kRight | (f == 2 ? Input::kB : 0));
            if (grabbed) pad = f < 120 ? static_cast<uint16_t>(Input::kUp) : static_cast<uint16_t>(Input::kRight);
            r.Frame(pad);
            const bool climbing = h8(r, Ram::Player_CurrentState) == 0x01;
            if (!grabbed) {
                somersault = somersault || spin();
                grabbed = climbing;
            }
            if (grabbed && climbing) {
                ++frames;
                if (spin()) ++spinning;
                posed += GuestPose(g) == GuestClimbPose(r, g);
            } else if (grabbed) {
                letGo = true;
                fell = fell || !g->State().onGround;
                if (spin()) ++spunAfter;
            }
        }
        std::snprintf(what, sizeof what, "a vine grabbed mid-somersault (somersault: %s, grabbed: %s): climbed %d frames, %d of them spinning, %d in his "
                      "climbing pose; off it (%s, falling: %s), spinning %d frames", somersault ? "yes" : "no", grabbed ? "yes" : "no", frames, spinning,
                      posed, letGo ? "yes" : "no", fell ? "yes" : "no", spunAfter);
        Check(somersault && grabbed && frames > 30 && spinning == 0 && posed == frames && letGo && fell && spunAfter == 0, what);
    }
    // Fireballs thrown down 1-1's opening shaft, in flight while SMB2's camera
    // moves: each keeps its place in the level, frame to frame, through the
    // move and after it (his band moving with the camera takes them along).
    for (const auto shooter : {Randomizer::Character::Smb3Mario, Randomizer::Character::Smb1Mario}) {
        g_guestWho = shooter;
        Rig r;
        if (!EnterSmb2AsGuest(r, shooter, 2, "smas_randomizer_check_smb2_play_fireshaft", 0, 0)) return;
        auto* g = GuestOf(r);
        std::map<int, int> lastY;
        int carried = 0, jumps = 0, worst = 0;
        for (int f = 0; f < 200; ++f) {
            r.Frame((f % 6) == 0 ? Input::kY : 0);
            const bool moving = h8(r, 0xD8) != 0;
            std::map<int, int> now;
            for (const auto& a : g->State().attacks) {
                if (a.kind != Games::Guest::Attack::Kind::Fireball) continue;
                now[a.id] = a.y;
                if (auto it = lastY.find(a.id); it != lastY.end()) {
                    const int dy = std::abs(a.y - it->second);
                    worst = std::max(worst, dy);
                    if (dy > 12) ++jumps;
                    if (moving) ++carried;
                }
            }
            lastY = now;
        }
        std::snprintf(what, sizeof what, "%s's fireballs in flight through SMB2's vertical camera moves (%d fireball-frames moving) keep their place in "
                      "the level (largest step %d px, %d jumps)", Randomizer::CharacterName(shooter), carried, worst, jumps);
        Check(carried > 10 && jumps == 0, what);
    }
    // His power-up and power-down animations stop SMB2's world as they stop
    // SMB3's: a Shy Guy walking nearby holds still while he grows (a
    // mushroom) and while he shrinks (a hit), and walks on after.
    {
        g_guestWho = Randomizer::Character::Smb3Mario;
        Rig r;
        if (!EnterSmb2AsGuest(r, Randomizer::Character::Smb3Mario, 0, "smas_randomizer_check_smb2_play_freeze")) return;
        auto* g = GuestOf(r);
        for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
        const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
        for (int f = 0; f < 20; ++f) { FlattenSmb2(r, feetRow, false); r.Frame(0); }
        const int feet = g->State().y + 0x20;
        r.cart->Smb2u().GuestSpawnSlot(0, 0x01, static_cast<uint16_t>(g->State().x + 0x60), static_cast<uint16_t>(feet - 0x10));
        for (int f = 0; f < 10; ++f) { FlattenSmb2(r, feetRow, false); r.Frame(0); }
        auto slotX = [&] { return h8(r, Ram::NorSpr_XPosLo) | (h8(r, Ram::NorSpr_XPosHi) << 8); };
        struct Phase {
            const char* name;
            int frozenFrames = 0, movedWhileFrozen = 0, movedAfter = 0;
        };
        auto watch = [&](Phase& p) {
            int lastX = slotX();
            bool done = false;
            for (int f = 0; f < 120 && !done; ++f) {
                FlattenSmb2(r, feetRow, false);
                r.Frame(0);
                const int x = slotX();
                if (g->State().freezesWorld) {
                    ++p.frozenFrames;
                    if (x != lastX) ++p.movedWhileFrozen;
                } else if (p.frozenFrames > 0) {
                    for (int k = 0; k < 30; ++k) {
                        FlattenSmb2(r, feetRow, false);
                        r.Frame(0);
                    }
                    p.movedAfter = std::abs(slotX() - x);
                    done = true;
                }
                lastX = x;
            }
        };
        Phase grow{"grows"}, shrink{"shrinks"};
        g->Give(Games::Guest::Item::Mushroom);
        watch(grow);
        g->Hurt();
        watch(shrink);
        for (const Phase* p : {&grow, &shrink}) {
            std::snprintf(what, sizeof what, "while SMB3 Mario %s, SMB2's Shy Guy holds still (%d frozen frames, moved on %d), and walks on after (%d px)",
                          p->name, p->frozenFrames, p->movedWhileFrozen, p->movedAfter);
            Check(p->frozenFrames > 10 && p->movedWhileFrozen == 0 && p->movedAfter > 8, what);
        }
    }
    // A vertical area wraps around across: walking off one side, SMB2's own
    // Mario comes in at the other. 1-1's opening area, from where he lands,
    // walking left: SMB3 Mario wraps the same way, on the floor, drawn
    // there, and never outside 0-255.
    {
        auto walk = [&](int8_t guest, int& wraps, int& outside, int& minY, int& maxY, int& drawnOff) {
            Rig r;
            if (guest >= 0) {
                g_guestWho = static_cast<Randomizer::Character>(guest);
                if (!EnterSmb2AsGuest(r, g_guestWho, 0, "smas_randomizer_check_smb2_play_wrap", 0, 0)) return false;
            } else {
                r.smb2Character = 0;
                if (!r.Boot(FreshDir("smas_randomizer_check_smb2_play_wrap_native"))) return false;
                r.bus.Write8(0x70000E, 0x00);
                r.cart->DebugLaunchFromGameSelect(0x06, 0, 0);
                for (int f = 0; f < 3000 && r.smb2LevelFrames < 2; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
            }
            for (int f = 0; f < 160; ++f) r.Frame(0); // (down the shaft, onto its floor)
            int lastX = h8(r, Ram::Player_XPosLo) | (h8(r, Ram::Player_XPosHi) << 8);
            for (int f = 0; f < 400; ++f) {
                r.Frame(Input::kLeft); // (down the area's drops, as SMB2's own Mario goes)
                const int x = h8(r, Ram::Player_XPosLo) | (h8(r, Ram::Player_XPosHi) << 8);
                const int y = h8(r, Ram::Player_YPosLo) | (h8(r, Ram::Player_YPosHi) << 8);
                if (x > 0xFF) ++outside;
                if (x > lastX + 0x80) ++wraps;
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
                if (guest >= 0) {
                    auto* g = GuestOf(r);
                    if (g->State().x != x) ++outside;
                    // Drawn where he is (or at both edges while across one).
                    bool there = false;
                    for (const auto& o : r.ppu.GuestObjs()) {
                        if (o.bank != Games::Guest::PlayerBankFor(Games::Guest::kSmb3)) continue;
                        const int cameraX = h8(r, Ram::Global_CameraXPosLo) | (h8(r, Ram::Global_CameraXPosHi) << 8);
                        const int sx = x - cameraX;
                        there = there || std::abs(o.x - sx) <= 24 || std::abs(o.x - (sx - 256)) <= 24 || std::abs(o.x - (sx + 256)) <= 24;
                    }
                    if (!there) ++drawnOff;
                }
                lastX = x;
            }
            return true;
        };
        int nWraps = 0, nOutside = 0, nMinY = 1 << 20, nMaxY = 0, nOff = 0;
        int gWraps = 0, gOutside = 0, gMinY = 1 << 20, gMaxY = 0, gOff = 0;
        walk(-1, nWraps, nOutside, nMinY, nMaxY, nOff);
        walk(static_cast<int8_t>(Randomizer::Character::Smb3Mario), gWraps, gOutside, gMinY, gMaxY, gOff);
        std::snprintf(what, sizeof what, "1-1's vertical area wraps across: SMB2's Mario walking left wraps %d times; SMB3 Mario %d times, his X "
                      "outside 0-255 or off the proxy on %d frames, drawn away from it on %d, down the same floors (Y %d-%d; SMB2's %d-%d)",
                      nWraps, gWraps, gOutside, gOff, gMinY, gMaxY, nMinY, nMaxY);
        Check(nWraps > 0 && gWraps == nWraps && gOutside == 0 && gOff == 0 && gMinY == nMinY && std::abs(gMaxY - nMaxY) <= 0x08, what);
    }
    // A Tanooki statue holds nothing: Mouser's bomb dropping onto his head is
    // not carried off, and Y pressed again while the statue lasts pulls no
    // grass. (Controls: the same bomb on Tanooki Mario standing is carried
    // off; Raccoon Mario's same buttons pull the grass.)
    {
        namespace S3 = Games::SMB3::Ram;
        g_guestWho = Randomizer::Character::Smb3Mario;
        auto cell = [](int column, int row) { return 0x7E2000u + static_cast<uint32_t>((column >> 4) * 0xF0 + row * 16 + (column & 0x0F)); };
        // `statue`: Down+Y first (Tanooki); `what`: 0 a bomb dropped on him, 1 grass at his feet.
        auto trial = [&](uint8_t powerUp, bool statue, int what, bool& wasStatue) {
            Rig r;
            if (!EnterSmb2AsGuest(r, Randomizer::Character::Smb3Mario, powerUp, "smas_randomizer_check_smb2_play_statue")) return false;
            auto* g = GuestOf(r);
            for (int f = 0; f < 120 && !g->State().onGround; ++f) r.Frame(0);
            const int feetRow = ((g->State().y + 0x20) >> 4) & 0x0F;
            for (int f = 0; f < 20; ++f) { FlattenSmb2(r, feetRow, false); r.Frame(0); }
            const int column = (g->State().x + 8) >> 4;
            if (what == 1) {
                for (int k = column - 1; k <= column + 1; ++k) r.bus.Write8(cell(k, feetRow - 1), 0x45);
            }
            wasStatue = false;
            bool held = false;
            for (int f = 0; f < 90; ++f) {
                if (what == 0 && f == 20) {
                    // Mouser's bomb dropping straight onto his head, lit as
                    // Mouser lights it: SMB2 carries a type-1 sprite off that
                    // touches a player who is not falling from below
                    // (CODE_12E3F5, SpriteCollisionType01_HurtSpriteOnContact).
                    r.cart->Smb2u().GuestSpawnSlot(0, 0x37, static_cast<uint16_t>(g->State().x), static_cast<uint16_t>(g->State().y - 0x30));
                    r.bus.Write8(0x7E0086, 0xFF);
                    r.bus.Write8(0x7E0000u | Ram::NorSpr_XSpeed, 0x00);
                }                FlattenSmb2(r, feetRow, false);
                if (what == 1 && h8(r, Ram::Player_CurrentState) == 0x00 && h8(r, Ram::Player_CarryingSomethingFlag) == 0) {
                    for (int k = column - 1; k <= column + 1; ++k) r.bus.Write8(cell(k, feetRow - 1), 0x45); // (flattening wipes it)
                }
                // The bomb: Down+Y (the statue) and Down held, or nothing.
                // The grass: Down+Y, Down held, then -- Down let go -- Y alone
                // while the statue lasts.
                uint16_t pad = 0;
                if (what == 0) {
                    if (statue) pad = static_cast<uint16_t>(Input::kDown | (f == 2 ? Input::kY : 0));
                } else if (f == 2) {
                    pad = static_cast<uint16_t>(Input::kDown | Input::kY);
                } else if (f < 8) {
                    pad = Input::kDown;
                } else if (f == 12) {
                    pad = Input::kY;
                }
                r.Frame(pad);
                const bool isStatue = g->DebugPeek(0x7E0000u | S3::Level_Player_IsTanookiStatueTimer) != 0;
                wasStatue = wasStatue || (what == 0 ? isStatue : (f == 12 && isStatue));
                held = held || h8(r, Ram::Player_CarryingSomethingFlag) != 0 ||
                       h8(r, Ram::Player_CurrentState) == Games::SMB2U::Def::PlayerState02_PickupSomething;
            }
            return held;
        };
        bool s1 = false, s2 = false, s3 = false, s4 = false;
        const bool bombStatue = trial(5, true, 0, s1), bombFree = trial(5, false, 0, s2);
        const bool grassStatue = trial(5, true, 1, s3), grassRaccoon = trial(3, false, 1, s4);
        std::snprintf(what, sizeof what, "a Tanooki statue holds nothing: Mouser's bomb dropping on him carried off (statue %s: %s; standing: %s), grass under "
                      "his Y pulled (a statue at the press %s: %s; Raccoon, the same buttons: %s)", s1 ? "yes" : "no", bombStatue ? "YES" : "no", bombFree ? "yes" : "no",
                      s3 ? "yes" : "no", grassStatue ? "YES" : "no", grassRaccoon ? "yes" : "no");
        Check(s1 && !bombStatue && !s2 && bombFree && s3 && !grassStatue && !s4 && grassRaccoon, what);
    }
    g_guestWho = saved;
}

// Play-testing (2026-10-22): levels shuffled between games, SMB2's 1-2 slot
// holding SMB3's 4-6 -- its clear never reached Archipelago. In the detour
// SMB3 plays the level it is given, but its check went through SMB3's own
// level map: whatever SMB3's shuffle dealt 4-6's panel was reported. Here
// SMB2's slot 1-1 holds 4-6 and SMB3's own shuffle deals 1-1 into 4-6's slot.
void CheckDetourSmb3ClearCheck() {
    std::printf("\n-- play-testing: an SMB3 level played in another game's slot reports its own clear --\n");
    const auto levels3 = Randomizer::Levels(3);
    const uint16_t fourSix = static_cast<uint16_t>(LevelIndexById(3, 0x340C)), oneOne = static_cast<uint16_t>(LevelIndexById(3, 0x0204));
    Randomizer::Record smb2;
    smb2.game = 2;
    smb2.levelMap.resize(20);
    for (uint16_t i = 0; i < 20; ++i) smb2.levelMap[i] = i;
    smb2.levelMap[0] = Randomizer::ForeignContent(3, fourSix);
    Randomizer::Record smb3;
    smb3.game = 3;
    smb3.levelMap.resize(levels3.size());
    for (uint16_t i = 0; i < levels3.size(); ++i) smb3.levelMap[i] = i;
    smb3.levelMap[fourSix] = oneOne; // SMB3's own shuffle: 4-6's panel plays 1-1,
    smb3.levelMap[oneOne] = fourSix; // and 1-1's plays 4-6
    auto heap = std::make_unique<Rig>();
    Rig& r = *heap;
    bool asked = false, back = false;
    if (r.Boot(FreshDir("smas_randomizer_check_detour_smb3_clear"))) {
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, smb2);
        r.save->Records().Put(0, smb3);
        r.reportChecks = true;
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        auto pad = [](int f) -> uint16_t { return (f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0; };
        for (int f = 0; f < 4000 && !r.cart->InDetour(); ++f) r.Frame(pad(f));
        asked = r.cart->InDetour() && r.cart->ActiveGameX2() == 0x08;
        if (asked) {
            const int before = r.smb3LevelFrames;
            for (int f = 0; f < 1200 && r.smb3LevelFrames < before + 30; ++f) r.Frame(0);
            r.checks.clear();
            r.bus.Write8(0x7E0713, 0x00); // cleared
            r.bus.Write8(0x7E0014, 0x01);
            for (int f = 0; f < 300 && r.cart->InDetour(); ++f) r.Frame(0);
            back = !r.cart->InDetour();
        }
    }
    const uint32_t want = Randomizer::Smb3LevelClearLocation(0x340C), wrong = Randomizer::Smb3LevelClearLocation(0x0204);
    const bool got = std::find(r.checks.begin(), r.checks.end(), want) != r.checks.end();
    const bool other = std::find(r.checks.begin(), r.checks.end(), wrong) != r.checks.end();
    Check(asked && back && got && !other,
          std::string("SMB2's slot 1-1 holding SMB3's 4-6, SMB3's own 4-6 panel dealt 1-1: the detour's clear is 4-6's (") +
              (got ? "yes" : "no") + "), not 1-1's (" + (other ? "reported" : "no") + ")");
}

// The Dev Tools' power-up for a guest player (UI::GuestPlayerTools, over
// Cartridge::DebugGuestPlayer): in each host, the running level names its
// guest and who he is; setting his power-up through his own engine takes,
// and the host reports it to his profile. With the game's own player, none.
// Play-testing (2026-10-20): an SMB2 file playing as another game's
// character ("always play as"), its slot 1-1 holding SMB3's 1-1. In the
// detour he must stand where SMB3's player starts and be drawn there (The
// Lost Levels' Mario was put far off to the right, unseen, with the
// level's Hammer Bros throwing at him there).
void CheckDetourGuestStart() {
    std::printf("\n-- play-testing: a guest player in a detour, from SMB2 into SMB3 --\n");
    namespace Ram3 = Games::SMB3::Ram;
    using Randomizer::Character;
    char what[300];
    for (int run = 0; run < 4; ++run) {
        const Character who = run % 2 == 0 ? Character::SmbllMario : Character::Smb1Mario;
        const bool smb2First = run >= 2; // SMB2's own 1-1 played with him first, its slot 1-2 holding SMB3's

        Randomizer::Record rec;
        rec.game = 2;
        rec.levelMap.resize(20);
        for (uint16_t i = 0; i < 20; ++i) rec.levelMap[i] = i;
        rec.levelMap[smb2First ? 1 : 0] = Randomizer::ForeignContent(3, LevelIndexById(3, 0x0204));
        Randomizer::GameSettings as;
        as.playAs = static_cast<uint8_t>(1 + static_cast<int>(who));
        rec.settingsVersion = 2;
        rec.settings = Randomizer::EncodeSettings(as);
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        if (!r.Boot(FreshDir("smas_randomizer_check_detour_guest"))) continue;
        r.save->SwitchMode(r.bus, SaveMode::Randomizer);
        r.save->Records().Put(0, rec);
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        auto pad = [](int f) -> uint16_t { return (f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0; };
        if (smb2First) {
            const int before = r.smb2LevelFrames;
            for (int f = 0; f < 4000 && r.smb2LevelFrames < before + 2; ++f) r.Frame(pad(f));
            for (int f = 0; f < 400; ++f) r.Frame(Input::kRight | ((f % 30) < 15 ? Input::kA : 0));
            r.bus.Write8(0x7E0000u | Games::SMB2U::Ram::Level_ExitLevelAction, 0x03);
        }
        for (int f = 0; f < 4000 && !r.cart->InDetour(); ++f) r.Frame(pad(f));
        const bool asked = r.cart->InDetour() && r.cart->ActiveGameX2() == 0x08;
        int frames = 0, apart = 0, unseen = 0, worst = 0;
        int gx = 0, px = 0, cx = 0;
        if (asked) {
            const int before = r.smb3LevelFrames;
            for (int f = 0; f < 1200 && r.smb3LevelFrames < before + 10; ++f) r.Frame(0);
            for (int f = 0; f < 120; ++f) {
                r.Frame(f < 60 ? Input::kRight : 0);
                uint8_t game = 0, character = 0;
                Games::Guest::PlayerEngine* g = r.cart->DebugGuestPlayer(game, character);
                if (g == nullptr) continue;
                ++frames;
                const Games::Guest::PlayerState s = g->State();
                gx = s.x;
                px = Wram(r, Ram3::Level_Player_XPosLo) | (Wram(r, Ram3::Level_Player_XPosHi) << 8);
                cx = Wram(r, 0x0210) | (Wram(r, 0x12) << 8);
                worst = std::max(worst, std::abs(gx - px));
                apart += std::abs(gx - px) > 2;
                std::vector<Soup::PPU::GuestObj> objs;
                g->Draw(objs);
                bool seen = false;
                for (const auto& o : objs) seen = seen || (o.x > -16 && o.x < 256 && o.y < 0xE0);
                unseen += !seen && f >= 20;
            }
            r.Shot("detour_guest_" + std::to_string(run));
        }
        std::snprintf(what, sizeof what,
                      "%s from SMB2's slot %s into SMB3's 1-1: the guest on %d of 120 frames, %d off SMB3's player (worst %d px: him %d, "
                      "SMB3's %d, camera %d), %d not drawn on screen",
                      Randomizer::CharacterName(who), smb2First ? "1-2 (after 1-1)" : "1-1", frames, apart, worst, gx, px, cx, unseen);
        Check(asked && frames >= 110 && apart == 0 && unseen == 0, what);
    }
}

// Play-testing (2026-10-20): fiery Lost Levels Mario as a guest player throws
// one fireball a press, as in his own game, in every host; and SMB3's pause
// does not show him over its window.
void CheckGuestFireAndPause() {
    std::printf("\n-- play-testing: a guest's fireballs, and SMB3's pause --\n");
    using Randomizer::Character;
    char what[300];
    struct Host {
        const char* name;
        int game; // 0 SMB1, 2 SMB2, 3 SMB3
    };
    for (const Host h : {Host{"SMB1", 0}, Host{"SMB2", 2}, Host{"SMB3", 3}}) {
        for (uint16_t button : {Input::kY, Input::kX}) {
            auto heap = std::make_unique<Rig>();
            Rig& r = *heap;
            bool in = false;
            if (h.game == 0) in = EnterAsSmb3(r, 0x02, Character::SmbllMario, 2, "smas_randomizer_check_guest_fire");
            if (h.game == 2) in = EnterSmb2AsGuest(r, Character::SmbllMario, 2, "smas_randomizer_check_guest_fire", 0, 0);
            if (h.game == 3) in = EnterSmb3AsGuest(r, Character::SmbllMario, 2, "smas_randomizer_check_guest_fire");
            Games::Guest::PlayerEngine* g =
                in ? r.cart->DebugGuestDirector().PlayerFor(Randomizer::CharacterGame(Character::SmbllMario), 0) : nullptr;
            int most = 0, throws = 0;
            size_t last = 0;
            std::string trace;
            if (g != nullptr) {
                for (int f = 0; f < 40; ++f) r.Frame(0);
                for (int f = 0; f < 40; ++f) {
                    r.Frame(f < 6 ? button : 0); // a press of six frames
                    size_t n = g->State().attacks.size();
                    if (h.game == 3) { // and SMB3's own, from its player standing in for him (CODE_27B3A3's two slots)
                        for (uint32_t k = 0; k < 2; ++k) n += r.bus.Read8(0x7E0000u | (Games::SMB3::Ram::Level_FireSpr_CurrentState + k)) != 0;
                    }
                    most = std::max(most, static_cast<int>(n));
                    throws += n > last;
                    last = n;
                    if (f < 12) trace += " " + std::to_string(n);
                }
            }
            std::snprintf(what, sizeof what, "%s: fiery Lost Levels Mario, one press of %s: %d fireball(s) at once, %d throw(s) (in flight per frame:%s)",
                          h.name, button == Input::kY ? "Y" : "X", most, throws, trace.c_str());
            Check(g != nullptr && most == 1 && throws == 1, what);
        }
    }
    // SMB3's pause, Start pressed in 1-1.
    {
        auto heap = std::make_unique<Rig>();
        Rig& r = *heap;
        const bool in = EnterSmb3AsGuest(r, Character::SmbllMario, 0, "smas_randomizer_check_guest_pause");
        size_t before = 0, during = 0;
        if (in) {
            for (int f = 0; f < 60; ++f) r.Frame(0);
            before = r.ppu.GuestObjs().size();
            for (int f = 0; f < 40; ++f) r.Frame(f < 2 ? Input::kStart : 0);
            during = r.ppu.GuestObjs().size();
            r.Shot("guest_smb3_pause");
        }
        std::snprintf(what, sizeof what, "SMB3's pause with Lost Levels Mario as the guest: his sprites %zu before, %zu while paused", before, during);
        Check(in && before > 0 && during == 0, what);
    }
}

// Play-testing (2026-10-20): SMB3's enemies as guests in SMB1, hit by SMB1's
// fireball, are killed as SMB3's own fireball kills them -- a Koopa only ever
// turned over (the tail's knock-over) and got up again.
void CheckSmb3GuestsTakeFireballs() {
    std::printf("\n-- play-testing: SMB3's guests under SMB1's fireballs --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    constexpr int kCellY = 0xC0; // (1-1's first screen: the cell an enemy stands in)
    auto marioX = [](Rig& r) { return (Wram(r, 0x0078) << 8) | Wram(r, 0x0219); };
    char what[200];
    for (const uint8_t id : {uint8_t{0x6C}, uint8_t{0x6D}, uint8_t{0x72}}) { // green and red Koopa, Goomba
        Rig r;
        bool spawned = false;
        int killed = -1;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb3_guest_fire"))) {
            r.bus.Write8(0x7E0754, 0x00); // big,
            r.bus.Write8(0x7E0756, 0x02); // with fire
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const int before = r.cart->DebugGuestDirector().DebugKilled();
            spawned = r.cart->Smb1().DebugSpawnGuest(3, id, marioX(r) + 0x60, kCellY);
            for (int f = 0; f < 240 && killed < 0; ++f) {
                r.bus.Write8(0x7E07AE, 0x08); // (Mario cannot be hurt)
                r.Frame((f % 20) < 2 ? Input::kY : 0);
                if (r.cart->DebugGuestDirector().DebugKilled() > before) killed = f;
            }
        }
        std::snprintf(what, sizeof what, "SMB3's $%02X in SMB1's 1-1, under fire Mario's fireballs: killed (frame %d)", id, killed);
        Check(spawned && killed >= 0, what);
    }
}

// Play-testing (2026-10-20): SMB2's enemies as guests in SMB1. A fireball's
// kill has SMB2's kill sound (it was set dead silently), and a Bob-omb's
// blast hits the other games' guests and SMB1's own enemies (it hit nothing
// outside its own game).
void CheckSmb2GuestHitsInSmb1() {
    std::printf("\n-- play-testing: SMB2's guests in SMB1 -- a fireball's kill sound, a Bob-omb's blast --\n");
    Randomizer::GameSettings all;
    all.enemies = Randomizer::EnemyShuffle::AllGames;
    const auto rec = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(all), 5);
    constexpr int kCellY = 0xC0; // (1-1's first screen: the cell an enemy stands in)
    constexpr uint8_t kShyGuy = 0x01, kBobOmb = 0x09, kSmb3Goomba = 0x72;
    auto marioX = [](Rig& r) { return (Wram(r, 0x0078) << 8) | Wram(r, 0x0219); };
    char what[220];
    // A fireball at a Shy Guy.
    {
        Rig r;
        bool spawned = false, heard = false;
        int killed = -1;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb2_guest_fire"))) {
            r.bus.Write8(0x7E0754, 0x00); // big,
            r.bus.Write8(0x7E0756, 0x02); // with fire
            for (int f = 0; f < 20; ++f) r.Frame(0);
            const int before = r.cart->DebugGuestDirector().DebugKilled();
            spawned = r.cart->Smb1().DebugSpawnGuest(2, kShyGuy, marioX(r) + 0x60, kCellY);
            for (int f = 0; f < 240 && killed < 0; ++f) {
                r.bus.Write8(0x7E07AE, 0x08); // (Mario cannot be hurt)
                r.Frame((f % 20) < 2 ? Input::kY : 0);
                if (r.cart->DebugGuestDirector().DebugKilled() > before) killed = f;
            }
            for (uint8_t s : r.cart->Smb1().DebugGuestSounds()) heard = heard || s == Games::SMB2U::Def::Define_SMAS_Sound0060_SMB2UKillEnemy;
        }
        std::snprintf(what, sizeof what, "SMB2's Shy Guy in SMB1's 1-1, under fire Mario's fireballs: killed (frame %d), with SMB2's kill sound (%s)",
                      killed, heard ? "yes" : "no");
        Check(spawned && killed >= 0 && heard, what);
    }
    // A Bob-omb beside an SMB3 Goomba: the blast takes the Goomba (SMB3's
    // guests' count of kills).
    {
        Rig r;
        bool spawned = false;
        int killed = -1;
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb2_bomb_guest"))) {
            // Away from the level's left edge first: a guest knocked off past
            // X 0 wraps to $FFxx, and is counted as gone off screen.
            for (int f = 0; f < 120; ++f) {
                r.bus.Write8(0x7E07AE, 0x08); // (Mario cannot be hurt: SMB1's hurt timer)
                r.Frame(f < 90 ? Input::kRight : 0);
            }
            const int before = r.cart->DebugGuestDirector().DebugKilled(3);
            const int x = marioX(r) + 0x80;
            spawned = r.cart->Smb1().DebugSpawnGuest(2, kBobOmb, x, kCellY) && r.cart->Smb1().DebugSpawnGuest(3, kSmb3Goomba, x + 4, kCellY);
            // (400 frames: the bomb goes off near 300; by 550 an unhurt Goomba
            // has walked off the left of the screen, which counts too.)
            for (int f = 0; f < 400 && killed < 0; ++f) {
                r.bus.Write8(0x7E07AE, 0x08); // (Mario cannot be hurt)
                r.Frame(0);
                if (r.cart->DebugGuestDirector().DebugKilled(3) > before) killed = f;
            }
        }
        std::snprintf(what, sizeof what, "an SMB2 Bob-omb beside an SMB3 Goomba in SMB1's 1-1: its blast kills the Goomba (frame %d)", killed);
        Check(spawned && killed >= 0, what);
    }
    // A Bob-omb beside 1-1's own first Goomba (SMB1's slot k: $0010+k there,
    // $001C+k its ID, $0029+k its status, $20 = killed).
    {
        Rig r;
        int slot = -1, state = 0;
        // (No enemy shuffle: 1-1's own Goomba stays.)
        const auto plain = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(Randomizer::GameSettings{}), 5);
        if (EnterSmb1OneOne(r, plain, FreshDir("smas_randomizer_check_smb2_bomb_home"))) {
            for (int f = 0; f < 600 && slot < 0; ++f) {
                r.bus.Write8(0x7E07AE, 0x08);
                r.Frame(Input::kRight);
                for (int k = 0; k < 5 && slot < 0; ++k) {
                    if (Wram(r, 0x0010 + k) != 0 && Wram(r, 0x001C + k) == 0x06) slot = k; // a Goomba
                }
            }
            if (slot >= 0) {
                // Well on screen first (the Director holds a guest spawned
                // at the edge until its spot is nearer).
                for (int f = 0; f < 300 && Wram(r, 0x0010 + slot) != 0 && Smb1SlotX(r, slot) > marioX(r) + 0x70; ++f) {
                    r.bus.Write8(0x7E07AE, 0x08);
                    r.Frame(0);
                }
                r.cart->Smb1().DebugSpawnGuest(2, kBobOmb, Smb1SlotX(r, slot) + 4, kCellY);
                for (int f = 0; f < 900 && (state & 0x20) == 0; ++f) {
                    r.bus.Write8(0x7E07AE, 0x08);
                    r.Frame(0);
                    state = Wram(r, 0x0029 + slot);
                    if (Wram(r, 0x0010 + slot) == 0) break; // (gone another way)
                }
            }
        }
        std::snprintf(what, sizeof what, "an SMB2 Bob-omb beside 1-1's own Goomba (slot %d): its blast kills it (state $%02X)", slot, state & 0xFF);
        Check(slot >= 0 && (state & 0x20) != 0, what);
    }
}

// Play-testing (2026-10-22): SMB3's Mario grabs the Shy Guy off an SMB2
// Ostro in SMB3's 1-2. SMB2 turns the Ostro's slot into the Shy Guy and runs
// a new riderless Ostro on from its place (Ostro_Status01): that one stood
// still, drew from the wrong graphics, and vanished once the Shy Guy was
// gone -- the engine had never adopted it. Here: grabbed, held for 60
// frames, thrown; the Ostro must keep running, draw from one bank, and still
// be there 200 frames after the throw.
void CheckSmb2OstroRiderGrab() {
    std::printf("\n-- play-testing: SMB3's Mario lifts the Shy Guy off an SMB2 Ostro --\n");
    namespace Ram = Games::SMB3::Ram;
    char what[260];
    Rig h;
    h.Boot(FreshDir("smas_randomizer_check_ostro_grab"));
    h.save->SwitchMode(h.bus, SaveMode::Randomizer);
    h.save->Records().Put(0, Randomizer::Generate(3, Randomizer::kSettingsVersion, {}, 5));
    bool entered = EnterSmb3Panel(h, 0x2, 0x08); // 1-2: flat ground at the start
    auto put = [&](uint32_t a, uint8_t value) { h.bus.Write8(0x7E0000u | a, value); };
    auto get = [&](uint32_t a) { return h.bus.Read8(0x7E0000u | a); };
    auto clearOwn = [&] {
        for (uint32_t slot = 0; slot < 8; ++slot) put(Ram::Level_NorSpr_CurrentStatus + slot, 0x00);
    };
    bool spawned = false, held = false;
    int ostroMoved = 0, presentAfter = 0;
    std::set<int> banks;
    if (entered) {
        for (int f = 0; f < 90; ++f) {
            clearOwn();
            put(Ram::Level_Player_HurtTimer, 0x10);
            h.Frame(0);
        }
        Games::Guest::HostView v = h.cart->Smb3().DebugGuestHostView();
        const int feet = v.player.y + v.player.height + 2;
        const int ostroX = v.player.x + 40;
        spawned = h.cart->Smb3().DebugSpawnGuest(2, 0x08, ostroX, feet - 16);
        for (int f = 0; f < 4; ++f) {
            clearOwn();
            put(Ram::Level_Player_HurtTimer, 0x10);
            h.Frame(0);
        }
        // Into it from its left, Y held: a side grab.
        const int backX = ostroX - 0x1C;
        put(Ram::Level_Player_XPosLo, static_cast<uint8_t>(backX));
        put(Ram::Level_Player_XPosHi, static_cast<uint8_t>(backX >> 8));
        put(Ram::Level_Player_HurtTimer, 0x00);
        for (int f = 0; f < 24 && !held; ++f) {
            clearOwn();
            h.Frame(static_cast<uint16_t>(Input::kRight | Input::kY));
            held = get(Ram::Level_Player_CarryingSomethingFlag) != 0;
        }
        // Held, standing still: the Ostro is what is drawn away from his hands.
        int lastX = -9999;
        for (int f = 0; f < 60 && held; ++f) {
            clearOwn();
            put(Ram::Level_Player_HurtTimer, 0x10);
            h.Frame(Input::kY);
            v = h.cart->Smb3().DebugGuestHostView();
            int ostro = 9999;
            for (const auto& o : h.ppu.GuestObjs()) {
                banks.insert(o.bank);
                const int ox = o.x + v.cameraX;
                if (std::abs(ox - v.player.carryX) > 24) ostro = std::min(ostro, ox);
            }
            if (ostro != 9999 && lastX != -9999) ostroMoved += std::abs(ostro - lastX);
            if (ostro != 9999) lastX = ostro;
        }
        // Thrown; the Ostro runs on after the Shy Guy has gone.
        for (int f = 0; f < 200; ++f) {
            clearOwn();
            put(Ram::Level_Player_HurtTimer, 0x10);
            h.Frame(0);
            for (const auto& o : h.ppu.GuestObjs()) banks.insert(o.bank);
            presentAfter += !h.ppu.GuestObjs().empty();
        }
        h.Shot("ostro_after_grab");
    }
    std::snprintf(what, sizeof what,
                  "an SMB2 Ostro in SMB3's 1-2, its Shy Guy lifted (%s): the Ostro runs on (%d px over 60 frames), draws from %zu bank(s), "
                  "and is still drawn %d of 200 frames after the throw",
                  held ? "yes" : "no", ostroMoved, banks.size(), presentAfter);
    Check(entered && spawned && held && ostroMoved >= 16 && banks.size() == 1 && presentAfter >= 190, what);
}

// Play-testing (2026-10-22): an SMB2 Pokey in SMB3's levels drew parts of
// itself from another world's graphics (Pidgit's) as it fell or lost
// segments: an OAM entry took the bank of the nearest guest within $60, and
// a tall Pokey's lower segments, or its lost ones (sprites SMB2 spawns
// itself), took a nearer guest's bank or the engine's first -- world 1's,
// whose set holds Pidgit. Here a Shy Guy spawns first (world 1's bank, one
// 16x16 entry) and a Pokey (world 2's) drops in beside it while fire Mario
// shoots at it: no frame may draw more than the Shy Guy's one entry from
// world 1's bank.
void CheckSmb2PokeyBanks() {
    std::printf("\n-- play-testing: an SMB2 Pokey's graphics, falling and losing segments --\n");
    namespace Ram = Games::SMB3::Ram;
    char what[260];
    Rig h;
    h.Boot(FreshDir("smas_randomizer_check_pokey_banks"));
    h.save->SwitchMode(h.bus, SaveMode::Randomizer);
    h.save->Records().Put(0, Randomizer::Generate(3, Randomizer::kSettingsVersion, {}, 5));
    const bool entered = EnterSmb3Panel(h, 0x2, 0x08); // 1-2: flat ground at the start
    auto put = [&](uint32_t a, uint8_t value) { h.bus.Write8(0x7E0000u | a, value); };
    auto hold = [&] {
        for (uint32_t slot = 0; slot < 8; ++slot) put(Ram::Level_NorSpr_CurrentStatus + slot, 0x00); // 1-2's own
        put(Ram::Level_Player_HurtTimer, 0x10);
        put(Ram::Level_Player_CurrentPowerUp, 0x02); // fire
    };
    bool spawned = false;
    int shyBank = -1, pokeyBank = -1, pokeyFrames = 0, wrong = 0, worst = 0;
    if (entered) {
        for (int f = 0; f < 90; ++f) {
            hold();
            h.Frame(0);
        }
        Games::Guest::HostView v = h.cart->Smb3().DebugGuestHostView();
        const int feet = v.player.y + v.player.height + 2;
        const int shyX = v.player.x + 0xA0, pokeyX = v.player.x + 0x50;
        spawned = h.cart->Smb3().DebugSpawnGuest(2, 0x01, shyX, feet - 0x10) && // a Shy Guy: world 1's bank, the first
                  h.cart->Smb3().DebugSpawnGuest(2, 0x1A, pokeyX, feet - 0x30);  // a Pokey, dropping in
        for (int f = 0; f < 240; ++f) {
            hold();
            h.Frame((f % 24) < 2 ? Input::kY : 0); // facing right: fireballs at it
            v = h.cart->Smb3().DebugGuestHostView();
            if (f == 0) {
                for (const auto& o : h.ppu.GuestObjs()) {
                    const int ox = o.x + v.cameraX;
                    if (std::abs(ox - shyX) < 0x10) shyBank = o.bank;
                    if (std::abs(ox - pokeyX) < 0x10) pokeyBank = o.bank;
                }
            }
            int fromShy = 0;
            bool pokey = false;
            for (const auto& o : h.ppu.GuestObjs()) {
                fromShy += o.bank == shyBank;
                pokey = pokey || o.bank == pokeyBank;
                wrong += o.bank != shyBank && o.bank != pokeyBank;
            }
            pokeyFrames += pokey;
            worst = std::max(worst, fromShy);
            if (f == 60) h.Shot("pokey_banks");
        }
    }
    std::snprintf(what, sizeof what,
                  "an SMB2 Pokey (bank %d) dropped into SMB3's 1-2 beside a Shy Guy (bank %d), shot at: drawn on %d of 240 frames; "
                  "at most %d entries a frame from the Shy Guy's bank (its own one), %d from neither",
                  pokeyBank, shyBank, pokeyFrames, worst, wrong);
    Check(entered && spawned && shyBank >= 0 && pokeyBank >= 0 && shyBank != pokeyBank && pokeyFrames > 30 && worst <= 1 && wrong == 0,
          what);
}

// The SMB2 levels with a generic vase: a $6E vase top (CODE_12877B's warp
// type 1) anywhere in their decoded sublevels, decoded as the pickup scan
// decodes them (ScanSmb2uPickups).
std::set<uint8_t> Smb2uGenericVaseLevels() {
    namespace Ram = Games::SMB2U::Ram;
    std::set<uint8_t> out;
    Rig r;
    if (!r.Boot(FreshDir("smas_randomizer_check_smb2_vase_levels"))) return out;
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
    for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    if (r.smb2LevelFrames < 30) return out;
    std::vector<uint8_t> base;
    for (uint32_t a = 0x7E0000; a <= 0x7FFFFF; ++a) base.push_back(r.bus.Read8(a));
    for (uint8_t level = 0; level < 20; ++level) {
        const uint8_t lastSublevel = r.bus.Read8(0x11CF30 + level);
        for (uint8_t sub = 0; sub <= lastSublevel && out.count(level) == 0; ++sub) {
            size_t k = 0;
            for (uint32_t a = 0x7E0000; a <= 0x7FFFFF; ++a) r.bus.Write8(a, base[k++]);
            r.bus.Write8(0x7E0000u | Ram::Level_CurrentLevel, level);
            r.bus.Write8(0x7E0000u | Ram::Level_CurrentWorld, static_cast<uint8_t>(level < 18 ? level / 3 : 6));
            r.bus.Write8(0x7E0000u | Ram::Level_CurrentSublevelOfLevel, sub);
            r.cart->Smb2u().DebugDecodeLevel();
            for (uint8_t screen = 0; screen < 10 && out.count(level) == 0; ++screen) {
                for (int cell = 0; cell < 0xF0; ++cell) {
                    if (r.bus.Read8(Smb2uCellAddress(r, sub, screen, static_cast<uint8_t>(cell))) == 0x6E) {
                        out.insert(level);
                        break;
                    }
                }
            }
        }
    }
    return out;
}

// SMB2's level `level` (0-19) with its generic vase entered the game's own
// way: the player set onto a $6E vase top of the level's first area and
// Down held (CODE_12877B). False when that area has none (`noVase` set) or
// the room never loaded.
bool EnterSmb2Vase(Rig& r, const char* dir, uint8_t level, bool* noVase = nullptr) {
    namespace Ram = Games::SMB2U::Ram;
    if (noVase != nullptr) *noVase = false;
    if (!r.Boot(FreshDir(dir))) return false;
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x06, static_cast<uint8_t>(level < 18 ? level / 3 : 6), static_cast<uint8_t>(level < 18 ? level % 3 : level - 18));
    for (int f = 0; f < 3000 && r.smb2LevelFrames < 60; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
    if (r.smb2LevelFrames < 60) return false;
    auto put = [&](uint32_t a, uint8_t v) { r.bus.Write8(0x7E0000u | a, v); };
    auto get = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | a); };
    for (int f = 0; f < 300 && get(Ram::Player_InAirFlag) != 0; ++f) r.Frame(0);
    const uint8_t sub = get(Ram::Level_CurrentSublevelOfLevel);
    const bool horizontal = get(Ram::Level_IsHorizontalLevelFlag) != 0;
    int vaseX = -1, vaseY = -1;
    for (uint8_t screen = 0; screen < 10 && vaseX < 0; ++screen) {
        for (int cell = 0; cell < 0xF0; ++cell) {
            if (r.bus.Read8(Smb2uCellAddress(r, sub, screen, static_cast<uint8_t>(cell))) != 0x6E) continue;
            vaseX = horizontal ? screen * 256 + (cell & 0x0F) * 16 : (cell & 0x0F) * 16;
            vaseY = horizontal ? (cell >> 4) * 16 : screen * 240 + (cell >> 4) * 16;
            break;
        }
    }
    if (vaseX < 0) {
        if (noVase != nullptr) *noVase = true;
        return false;
    }
    const int y = vaseY - 0x20;
    put(Ram::Player_XPosLo, static_cast<uint8_t>(vaseX));
    put(Ram::Player_XPosHi, static_cast<uint8_t>(vaseX >> 8));
    put(Ram::Player_YPosLo, static_cast<uint8_t>(y));
    put(Ram::Player_YPosHi, static_cast<uint8_t>(y >> 8));
    put(Ram::Player_XSpeed, 0x00);
    r.Frame(0);
    for (int f = 0; f < 90 && get(Ram::Player_InAirFlag) != 0; ++f) r.Frame(0);
    for (int f = 0; f < 200 && get(Ram::Player_InsideGenericVaseOrSubspaceFlag) != 0x01; ++f) r.Frame(Input::kDown);
    for (int f = 0; f < 90; ++f) r.Frame(0);
    return get(Ram::Player_InsideGenericVaseOrSubspaceFlag) == 0x01 && get(Ram::Level_CurrentLevel) == level;
}

// A tester's report (2026-10-22): the 1-up grass in 1-2's first vase was not
// tinted and never sent. SMB2 builds a level's generic vase (sublevel entry
// 4) into the first sublevel's region at screen $0A and plays it as sublevel
// 4; the scan has its grass as sublevel 4's, screen 0. The pull was never
// recorded inside a vase, its screen would have been $0A, and the tints
// skipped vases. Every level's vase: the grass in the room is the
// catalogue's; then 1-2's 1-up grass, tinted and pulled.
void CheckSmb2VaseGrass() {
    namespace Ram = Games::SMB2U::Ram;
    std::printf("\n-- play-testing: the grass in SMB2's generic vases --\n");
    char what[260];
    int levels = 0, matched = 0, grass = 0;
    std::string differ, skipped;
    // (Only levels with one: staged in a level without, SMB2 loads its
    // sublevel entry 4 as a vase room, which is no room and can loop.)
    const std::set<uint8_t> vaseLevels = Smb2uGenericVaseLevels();
    for (uint8_t level : vaseLevels) {
        Rig r;
        bool elsewhere = false;
        if (!EnterSmb2Vase(r, "smas_randomizer_check_smb2_vases", level, &elsewhere)) {
            if (elsewhere) {
                skipped += " " + std::to_string(level);
            } else {
                differ += " " + std::to_string(level) + ":no-room";
            }
            continue;
        }
        ++levels;
        std::set<std::pair<uint8_t, uint8_t>> room, catalogue;
        for (int cell = 0; cell < 0xF0; ++cell) {
            const uint32_t address = Smb2uCellAddress(r, 0, 0x0A, static_cast<uint8_t>(cell));
            uint8_t tile = r.bus.Read8(address);
            if (r.bus.Read8(address + 0x7000) != 0 && tile != 0x2A && tile != 0x2B) tile = r.bus.Read8(0x14CCBD + tile);
            if (tile >= kSmb2uFirstGrass && tile <= kSmb2uLastGrass) room.insert({static_cast<uint8_t>(cell), tile});
        }
        for (const auto& pk : Randomizer::PickupsInArea(2, static_cast<uint8_t>(level * 10 + 4), false)) {
            if (pk.kind == Randomizer::CheckKind::Grass && (pk.position >> 8) == 0) {
                catalogue.insert({static_cast<uint8_t>(pk.position), pk.tile});
            }
        }
        grass += static_cast<int>(room.size());
        if (room == catalogue) {
            ++matched;
        } else {
            differ += " " + std::to_string(level) + ":" + std::to_string(room.size()) + "/" + std::to_string(catalogue.size());
        }
    }
    std::string which;
    for (uint8_t level : vaseLevels) which += " " + std::to_string(level);
    std::snprintf(what, sizeof what,
                  "SMB2's generic vases (levels%s): %d of %d rooms' grass is the catalogue's sublevel 4 (%d patches)%s%s", which.c_str(), matched,
                  levels, grass, differ.empty() ? "" : "; differ (level:room/catalogue):", differ.c_str());
    if (!skipped.empty()) std::printf("  (not in its first area, not entered:%s)\n", skipped.c_str());
    Check(levels > 0 && differ.empty() && matched == levels && vaseLevels.count(1) != 0, what);

    // 1-2's: its 1-up grass tinted, then pulled.
    Rig r;
    r.itemClasses = TestItemClass;
    r.reportChecks = true;
    const bool in = EnterSmb2Vase(r, "smas_randomizer_check_smb2_vase_12", 1);
    auto get = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | a); };
    auto put = [&](uint32_t a, uint8_t v) { r.bus.Write8(0x7E0000u | a, v); };
    const Randomizer::Pickup* oneUp = nullptr;
    for (const auto& pk : Randomizer::PickupsInArea(2, 14, false)) {
        if (pk.kind == Randomizer::CheckKind::Grass && pk.tile == 0x4A) oneUp = &pk;
    }
    TintMeasure tints;
    bool pulled = false;
    if (in && oneUp != nullptr) {
        const uint8_t cell = static_cast<uint8_t>(oneUp->position);
        const int cameraX = get(Ram::Global_CameraXPosLo) | (get(Ram::Global_CameraXPosHi) << 8);
        const int cameraY = get(Ram::Global_CameraYPosLo) | (get(Ram::Global_CameraYPosHi) << 8);
        std::vector<TintCell> cells;
        for (const auto& pk : Randomizer::PickupsInArea(2, 14, false)) {
            const uint8_t c = static_cast<uint8_t>(pk.position);
            const uint8_t t = r.bus.Read8(Smb2uCellAddress(r, 0, 0x0A, c));
            cells.push_back({0x0A * 256 + (c & 0x0F) * 16, (c >> 4) * 16, pk.Id(), t == pk.tile});
        }
        tints = MeasureTints(r.ppu, cells, cameraX, cameraY, 224);
        r.Shot("smb2_vase_tinted");
        // Onto it, and Y: pulled.
        const int x = 0x0A * 256 + (cell & 0x0F) * 16, y = (cell >> 4) * 16 - 32;
        r.checks.clear();
        put(Ram::Player_XPosLo, static_cast<uint8_t>(x));
        put(Ram::Player_XPosHi, static_cast<uint8_t>(x >> 8));
        put(Ram::Player_YPosLo, static_cast<uint8_t>(y));
        put(Ram::Player_YPosHi, 0x00);
        put(Ram::Player_XSpeed, 0x00);
        r.Frame(0);
        for (int f = 0; f < 90 && get(Ram::Player_InAirFlag) != 0; ++f) r.Frame(0);
        for (int f = 0; f < 10 && !pulled; ++f) {
            r.Frame(f == 0 ? Input::kY : 0);
            pulled = std::find(r.checks.begin(), r.checks.end(), oneUp->Id()) != r.checks.end();
        }
    }
    std::string got;
    for (uint32_t id : r.checks) got += " [" + Randomizer::LocationName(id) + "]";
    std::snprintf(what, sizeof what, "1-2's vase: its 1-up grass (%s) tinted (%s), and pulled, it is sent (%s)%s",
                  oneUp ? Randomizer::LocationName(oneUp->Id()).c_str() : "none", tints.Text().c_str(), pulled ? "yes" : "no",
                  pulled ? "" : (" -- got" + got).c_str());
    Check(in && oneUp != nullptr && tints.Ok() && pulled, what);
}

void CheckDevToolsGuestPowerUp() {
    using C = Randomizer::Character;
    std::printf("\n-- Dev Tools: a guest player's power-up, in every host --\n");
    char what[300];
    {
        Rig r;
        r.Boot(FreshDir("smas_randomizer_check_devtools_native"));
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
        for (int f = 0; f < 1200 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        WaitInLevel(r, 1200);
        uint8_t game = 0xFF, character = 0xFF;
        Check(r.cart->DebugGuestPlayer(game, character) == nullptr, "SMB1's own Mario: no guest player for the Dev Tools");
    }
    struct Case {
        const char* host;
        C who;
        uint8_t level; // his game's power-up number to set
    };
    const Case cases[] = {{"SMB1", C::Smb3Mario, 3}, {"The Lost Levels", C::Smb2Peach, 2}, {"SMB2", C::Smb3Mario, 2}, {"SMB3", C::Smb1Luigi, 1}};
    for (const Case& c : cases) {
        Rig r;
        const std::string dir = std::string("smas_randomizer_check_devtools_") + c.host[3];
        bool entered = false;
        if (std::string_view(c.host) == "SMB1") entered = EnterAsSmb3(r, 0x02, c.who, 0, dir.c_str());
        else if (std::string_view(c.host) == "The Lost Levels") entered = EnterAsSmb3(r, 0x04, c.who, 0, (dir + "ll").c_str());
        else if (std::string_view(c.host) == "SMB2") entered = EnterSmb2AsGuest(r, c.who, 0, dir.c_str());
        else entered = EnterSmb3AsGuest(r, c.who, 0, dir.c_str());
        for (int f = 0; f < 60; ++f) r.Frame(0);
        uint8_t game = 0xFF, character = 0xFF;
        Games::Guest::PlayerEngine* g = entered ? r.cart->DebugGuestPlayer(game, character) : nullptr;
        const bool named = g != nullptr && Randomizer::CharacterAt(game, character) == c.who;
        if (g) g->SetPowerUp(c.level);
        r.profileReports.clear();
        for (int f = 0; f < 10; ++f) r.Frame(0);
        bool reported = false;
        for (const auto& rep : r.profileReports) {
            reported = reported || (rep.game == game && rep.player.character == character && rep.player.powerUp == c.level);
        }
        const bool took = g != nullptr && g->PowerUp() == c.level && g->State().big;
        std::snprintf(what, sizeof what, "%s as the guest in %s: named for the Dev Tools (%s), the power-up set to %u takes (%s) and reaches the profile (%s)",
                      Randomizer::CharacterName(c.who), c.host, named ? "yes" : "no", c.level, took ? "yes" : "no", reported ? "yes" : "no");
        Check(entered && named && took && reported, what);
    }
}

// The pause item carousel (docs/PAUSE_CAROUSEL_PLAN.md): the app's half
// (UI::ServicePauseCarousel) over a rig -- each frame the game's, then the
// carousel's with that frame's new presses, on file 0.
struct CarouselDriver {
    Rig& r;
    Randomizer::PauseCarousel carousel;
    Games::SMAS::PauseCarouselView view;
    uint16_t last = 0;
    bool askSuits = true;
    uint16_t asked = 0; // the last use handed back to ask first (the app's prompt opens on that frame)
    bool invulnerable = false; // the Dev Tools' cheat each frame: no enemy takes a power-up between the steps

    void Frame(uint16_t pad) {
        r.Frame(pad);
        if (invulnerable) Games::KeepInvulnerable(r.cart->ActiveGameX2(), r.bus.Wram());
        view = Games::SMAS::ServicePauseCarousel(*r.cart, r.save->Records(), 0, carousel, static_cast<uint16_t>(pad & ~last), askSuits);
        if (view.ask != 0) asked = view.ask;
        last = pad;
    }
    void Press(uint16_t button) {
        Frame(button);
        Frame(0);
    }
    // Start, until the pause menu takes input.
    bool Pause() {
        for (int f = 0; f < 400 && !view.player; ++f) Frame((f % 30) < 2 ? Input::kStart : 0);
        for (int f = 0; f < 4; ++f) Frame(0);
        return view.player.has_value();
    }
    // Start, until the menu is shut; then until every use waiting is done.
    bool Unpause() {
        for (int f = 0; f < 400 && view.player; ++f) Frame((f % 30) < 2 ? Input::kStart : 0);
        for (int f = 0; f < 300 && !carousel.Pending().empty(); ++f) Frame(0);
        return !view.player && carousel.Pending().empty();
    }
    std::string Shown() const {
        std::string out;
        for (const auto& e : view.entries) {
            char b[64];
            std::snprintf(b, sizeof b, "%s%s x%d%s", out.empty() ? "" : ", ", Randomizer::InventoryKindName(e.kind).c_str(), e.count,
                          e.verdict == Randomizer::PauseVerdict::Use      ? ""
                          : e.verdict == Randomizer::PauseVerdict::Locked ? " (locked)"
                                                                          : " (no gain)");
            out += b;
        }
        return out.empty() ? "nothing" : out;
    }
    bool ShowsExactly(std::initializer_list<uint16_t> kinds) const {
        if (view.entries.size() != kinds.size()) return false;
        size_t i = 0;
        for (uint16_t k : kinds) {
            if (view.entries[i++].kind != k) return false;
        }
        return true;
    }
    // Moves the cursor onto `kind`.
    bool Choose(uint16_t kind) {
        for (size_t n = 0; n <= view.entries.size(); ++n) {
            if (view.cursor >= 0 && view.entries[static_cast<size_t>(view.cursor)].kind == kind) return true;
            Press(Input::kR);
        }
        return false;
    }
};

bool EnterSmb1Archipelago(Rig& r, const char* dir) {
    if (!r.Boot(FreshDir(dir))) return false;
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.bus.Write8(0x70000E, 0x00);
    r.cart->DebugLaunchFromGameSelect(0x02, 0x00, 0x00);
    for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
    return WaitInLevel(r, 1500);
}

void CheckPauseCarousel() {
    using Randomizer::InventoryKind;
    using Randomizer::ItemKind;
    using Randomizer::MakeItem;
    using Randomizer::PauseVerdict;
    using C = Randomizer::Character;
    std::printf("\n-- the pause item carousel (docs/PAUSE_CAROUSEL_PLAN.md) --\n");
    char what[400];
    const uint16_t s1Mushroom = InventoryKind(0, 0x01), s1Flower = InventoryKind(0, 0x02), s1Star = InventoryKind(0, 0x09);
    const uint16_t llMushroom = InventoryKind(1, 0x01);
    const uint16_t s2Mushroom = InventoryKind(2, 0x01), s2Star = InventoryKind(2, 0x09);
    const uint16_t s3Mushroom = InventoryKind(3, 0x01), s3Flower = InventoryKind(3, 0x02), s3Leaf = InventoryKind(3, 0x03),
                   s3Frog = InventoryKind(3, 0x04), s3Tanooki = InventoryKind(3, 0x05), s3PWing = InventoryKind(3, 0x08),
                   s3Cloud = InventoryKind(3, 0x07);

    // The rules alone.
    {
        auto judge = [](uint16_t kind, uint8_t game, uint8_t power, bool star, const Randomizer::GameItemOptions& caps) {
            Randomizer::PausePlayer p;
            p.game = game;
            p.powerUp = power;
            p.star = star;
            return Randomizer::JudgePauseUse(kind, p, caps);
        };
        Randomizer::GameItemOptions fire;
        fire.powerUpCap = 2;
        fire.starTime = 0x23;
        Randomizer::GameItemOptions big;
        big.powerUpCap = 1;
        big.starTime = 0;
        Randomizer::GameItemOptions all3;
        all3.powerUpCap = 3;
        all3.suits = 0x02; // tanooki only
        all3.starTime = 0xE0;
        const bool smb = judge(s1Mushroom, 0, 0, false, fire) == PauseVerdict::Use && judge(s1Flower, 0, 0, false, fire) == PauseVerdict::Use &&
                         judge(s1Mushroom, 0, 1, false, fire) == PauseVerdict::NoGain && judge(s1Flower, 0, 2, false, fire) == PauseVerdict::NoGain &&
                         judge(s1Flower, 0, 1, false, big) == PauseVerdict::Locked && judge(s1Star, 0, 0, false, big) == PauseVerdict::Locked &&
                         judge(s1Star, 0, 0, true, fire) == PauseVerdict::NoGain && judge(s1Star, 0, 2, false, fire) == PauseVerdict::Use;
        const bool smb3 = judge(s3Leaf, 3, 2, false, all3) == PauseVerdict::Use && judge(s3Flower, 3, 3, false, all3) == PauseVerdict::NoGain &&
                          judge(s3Leaf, 3, 4, false, all3) == PauseVerdict::Use && judge(s3Flower, 3, 5, false, all3) == PauseVerdict::Use &&
                          judge(s3Mushroom, 3, 6, false, all3) == PauseVerdict::NoGain && judge(s3Tanooki, 3, 3, false, all3) == PauseVerdict::Use &&
                          judge(s3Tanooki, 3, 5, false, all3) == PauseVerdict::NoGain && judge(s3Frog, 3, 0, false, all3) == PauseVerdict::Locked &&
                          judge(s3Tanooki, 3, 4, false, all3) == PauseVerdict::Use && judge(s3Leaf, 3, 0, false, fire) == PauseVerdict::Locked;
        const bool smb2 = judge(s2Mushroom, 2, 1, false, {}) == PauseVerdict::Use && judge(s2Mushroom, 2, 2, false, {}) == PauseVerdict::NoGain;
        bool kinds = Randomizer::PauseKinds(3).size() == 7;
        for (uint16_t k : Randomizer::PauseKinds(3)) kinds = kinds && k != s3PWing && k != s3Cloud && Randomizer::InventoryKindItem(k) <= 9;
        kinds = kinds && Randomizer::PauseKinds(0).size() == 3 && Randomizer::PauseKinds(1).size() == 3 && Randomizer::PauseKinds(2).size() == 2;
        Randomizer::PauseCarousel c;
        c.Queue(2, s1Mushroom);
        c.Queue(2, s1Flower);
        const Randomizer::PausePlayer after = c.Projected(Randomizer::PausePlayer{});
        Randomizer::PausePlayer raccoon, frog, smb1Small;
        raccoon.game = frog.game = 3;
        raccoon.powerUp = 3;
        frog.powerUp = 4;
        const bool warns = !Randomizer::PauseUseWarns(s3Frog, raccoon) && !Randomizer::PauseUseWarns(s3Leaf, raccoon) &&
                           !Randomizer::PauseUseWarns(s3Tanooki, Randomizer::PausePlayer{3}) &&
                           Randomizer::PauseUseWarns(s3Leaf, frog) && Randomizer::PauseUseWarns(s3Flower, frog) &&
                           Randomizer::PauseUseWarns(s3Tanooki, frog) && !Randomizer::PauseUseWarns(s1Flower, smb1Small);
        Check(smb && smb3 && smb2 && kinds && after.powerUp == 2 && warns,
              "the rules: a weaker item or the same refused, a missing unlock refused, a suit raises anyone but himself in it, "
              "a Flower or Leaf replaces a suit but a Mushroom does not, SMB3 shows its 7 power-ups and none of its map "
              "items, a second use is judged after the first; only taking a suit off asks first (a suit put on from small, fire or "
              "raccoon does not)");
    }

    // SMB1, its own Mario: SMB1's items only, a Mushroom then a Flower in one
    // pause, the Flower refused once fire, a Starman; the palette the game's
    // own pickups give.
    std::array<uint8_t, 32> carouselPalette{};
    {
        Rig r;
        const bool in = EnterSmb1Archipelago(r, "smas_randomizer_check_carousel_smb1");
        Randomizer::Store& store = r.save->Records();
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressiveStarman));
        store.SetInventoryCount(0, s1Mushroom, 2);
        store.SetInventoryCount(0, s1Flower, 2);
        store.SetInventoryCount(0, s1Star, 1);
        store.SetInventoryCount(0, llMushroom, 3); // The Lost Levels' and SMB3's: not SMB1's
        store.SetInventoryCount(0, s3Flower, 3);
        CarouselDriver d{r};
        for (int f = 0; f < 30; ++f) d.Frame(0);
        const bool closedNone = !d.view.player && d.view.entries.empty();
        const bool paused = in && d.Pause();
        r.Shot("carousel_smb1_paused");
        const std::string shown = d.Shown();
        const bool own = d.ShowsExactly({s1Mushroom, s1Flower, s1Star}) && d.view.player && !d.view.player->guest && d.view.player->game == 0;
        d.Press(Input::kA); // the Mushroom
        const bool mushroomNow = own && d.view.entries[0].count == 1 && d.view.entries[0].verdict == PauseVerdict::NoGain;
        d.Choose(s1Flower);
        d.Press(Input::kA); // and the Flower, judged on a big Mario
        const bool flowerNow = d.view.entries.size() == 3 && d.view.entries[1].count == 1 && d.view.entries[1].verdict == PauseVerdict::NoGain;
        const bool stillSmall = Wram(r, 0x0756) == 0 && store.InventoryCount(0, s1Mushroom) == 2; // nothing until the pause closes
        const bool unpaused = d.Unpause();
        for (int f = 0; f < 300; ++f) d.Frame(0);
        std::snprintf(what, sizeof what,
                      "SMB1's Mario: none while playing (%s), paused (%s), SMB1's items only [%s], a Mushroom then a Flower in one "
                      "pause, counted down only once used (%s/%s/%s), unpaused (%s): fire Mario ($0756 %u, $0754 %u), "
                      "Mushrooms %u Flowers %u left, The Lost Levels' and SMB3's untouched (%u, %u)",
                      closedNone ? "yes" : "no", paused ? "yes" : "no", shown.c_str(), mushroomNow ? "yes" : "no", flowerNow ? "yes" : "no",
                      stillSmall ? "yes" : "no", unpaused ? "yes" : "no", Wram(r, 0x0756), Wram(r, 0x0754), store.InventoryCount(0, s1Mushroom),
                      store.InventoryCount(0, s1Flower), store.InventoryCount(0, llMushroom), store.InventoryCount(0, s3Flower));
        Check(closedNone && paused && own && mushroomNow && flowerNow && stillSmall && unpaused && Wram(r, 0x0756) == 2 &&
                  Wram(r, 0x0754) == 0 && store.InventoryCount(0, s1Mushroom) == 1 && store.InventoryCount(0, s1Flower) == 1 &&
                  store.InventoryCount(0, llMushroom) == 3 && store.InventoryCount(0, s3Flower) == 3,
              what);
        std::copy_n(r.ppu.DebugCGRAM() + 0x1E0, 32, carouselPalette.begin());
        // Fire now: the Flower refused (nothing waits, the count kept); the Starman.
        d.Pause();
        d.Choose(s1Flower);
        d.Press(Input::kA);
        const bool refused = d.carousel.Pending().empty() && d.view.entries.size() == 3 && d.view.entries[1].count == 1;
        d.Choose(s1Star);
        d.Press(Input::kA);
        d.Unpause();
        std::snprintf(what, sizeof what, "SMB1, fire: a Flower refused, kept (%s); a Starman's star power ($07AF %02X), used up (%u)",
                      refused ? "yes" : "no", Wram(r, 0x07AF), store.InventoryCount(0, s1Star));
        Check(refused && Wram(r, 0x07AF) != 0 && store.InventoryCount(0, s1Star) == 0, what);
    }
    {
        // The same fire Mario by SMB1's own pickups: a Mushroom, then a Flower.
        Rig r;
        const bool in = EnterSmb1Archipelago(r, "smas_randomizer_check_carousel_smb1_ref");
        r.save->Records().AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressivePowerUp));
        r.save->Records().AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressivePowerUp));
        r.Frame(0); // (the caps reach SMB1's options)
        r.cart->Smb1().DebugCollectPowerup(9, 0x00);
        for (int f = 0; f < 120; ++f) r.Frame(0);
        r.cart->Smb1().DebugCollectPowerup(9, 0x01);
        for (int f = 0; f < 300; ++f) r.Frame(0); // (the flashing tail runs out at $C0, every other frame)
        const bool same = std::equal(carouselPalette.begin(), carouselPalette.end(), r.ppu.DebugCGRAM() + 0x1E0);
        if (!same) {
            std::printf("  carousel:");
            for (uint8_t b : carouselPalette) std::printf(" %02X", b);
            std::printf("\n  pickups: ");
            for (int b = 0; b < 32; ++b) std::printf(" %02X", r.ppu.DebugCGRAM()[0x1E0 + b]);
            std::printf("\n  ref state %02X timer %02X power %02X size %02X mirror %02X\n", Wram(r, 0x000F), Wram(r, 0x0747), Wram(r, 0x0756),
                        Wram(r, 0x0754), r.bus.Read8(0x7E11F4));
        }
        Check(in && Wram(r, 0x0756) == 2 && same, "SMB1: the carousel's fire Mario has the colours SMB1's own Flower gives (CGRAM $F0-$FF)");
    }
    {
        // A use waiting when the game ends costs nothing: END from the menu.
        Rig r;
        const bool in = EnterSmb1Archipelago(r, "smas_randomizer_check_carousel_quit");
        r.save->Records().AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressivePowerUp));
        r.save->Records().SetInventoryCount(0, s1Mushroom, 1);
        CarouselDriver d{r};
        const bool paused = in && d.Pause();
        d.Press(Input::kA);
        const bool waits = d.carousel.Pending().size() == 1;
        d.Press(Input::kDown);
        d.Press(Input::kDown);
        d.Press(Input::kStart); // END
        for (int f = 0; f < 600 && r.cart->ActiveGameX2() != 0; ++f) d.Frame(0);
        for (int f = 0; f < 5; ++f) d.Frame(0);
        Check(paused && waits && r.cart->ActiveGameX2() == 0 && d.carousel.Pending().empty() &&
                  r.save->Records().InventoryCount(0, s1Mushroom) == 1,
              "SMB1: a Mushroom chosen, then END: back in the shell, nothing waits, the Mushroom kept");
    }

    // The Lost Levels, its own Mario (its own copy of SMB1's code): its own
    // items, a Flower on small Mario through the grow, with fire's colours.
    {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_carousel_smbll"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        Randomizer::Store& store = r.save->Records();
        store.AddArchipelagoItem(0, MakeItem(1, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(1, ItemKind::ProgressivePowerUp));
        store.SetInventoryCount(0, InventoryKind(1, 0x02), 1);
        store.SetInventoryCount(0, s1Flower, 1);
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x04, 0x00, 0x00);
        for (int f = 0; f < 1500 && Wram(r, 0x0770) == 0x00; ++f) r.Frame((f % 40) < 3 ? Input::kStart : 0);
        const bool in = WaitInLevel(r, 1500);
        CarouselDriver d{r};
        const bool paused = in && d.Pause();
        r.Shot("carousel_smbll_paused");
        const std::string shown = d.Shown();
        const bool own = d.ShowsExactly({InventoryKind(1, 0x02)}) && d.view.player && d.view.player->game == 1;
        d.Press(Input::kA);
        const bool unpaused = d.Unpause();
        for (int f = 0; f < 300; ++f) d.Frame(0);
        const std::vector<uint8_t>* palettes = r.assets.Find("SMBLL_PlayerPalettes");
        const bool fireColours = palettes && palettes->size() >= 0x60 && std::equal(palettes->begin() + 0x40, palettes->begin() + 0x60, r.ppu.DebugCGRAM() + 0x1E0);
        std::snprintf(what, sizeof what, "The Lost Levels' Mario: paused (%s), [%s], a Flower on small Mario (%s): $0756 %u, $0754 %u, fire Mario's colours (%s), SMB1's Flower kept (%u)",
                      paused ? "yes" : "no", shown.c_str(), unpaused ? "yes" : "no", Wram(r, 0x0756), Wram(r, 0x0754), fireColours ? "yes" : "no",
                      store.InventoryCount(0, s1Flower));
        Check(paused && own && unpaused && Wram(r, 0x0756) == 2 && Wram(r, 0x0754) == 0 && fireColours && store.InventoryCount(0, s1Flower) == 1, what);
    }

    // SMB3's Mario as the guest in SMB1: SMB3's power-ups, by SMB3's code.
    {
        Rig r;
        const bool entered = EnterAsSmb3(r, 0x02, C::Smb3Mario, 0, "smas_randomizer_check_carousel_guest_smb1");
        Randomizer::Store& store = r.save->Records();
        for (int t = 0; t < 3; ++t) store.AddArchipelagoItem(0, MakeItem(3, ItemKind::ProgressivePowerUp));
        store.SetInventoryCount(0, s3Leaf, 1);
        store.SetInventoryCount(0, s3PWing, 1);
        store.SetInventoryCount(0, s1Flower, 2);
        CarouselDriver d{r};
        const bool paused = entered && d.Pause();
        const std::string shown = d.Shown();
        const bool his = d.view.player && d.view.player->guest && d.view.player->game == 3 && d.ShowsExactly({s3Leaf});
        d.Press(Input::kA);
        const bool unpaused = d.Unpause();
        for (int f = 0; f < 60; ++f) d.Frame(0);
        uint8_t game = 0, character = 0;
        Games::Guest::PlayerEngine* g = r.cart->DebugGuestPlayer(game, character);
        std::snprintf(what, sizeof what,
                      "SMB3's Mario in SMB1: paused (%s), his own game's items [%s], a Leaf (%s): raccoon (%u), used up (%u), SMB1's Flowers kept (%u)",
                      paused ? "yes" : "no", shown.c_str(), unpaused ? "yes" : "no", g ? g->PowerUp() : 0xFF, store.InventoryCount(0, s3Leaf),
                      store.InventoryCount(0, s1Flower));
        Check(paused && his && unpaused && g && g->PowerUp() == 3 && store.InventoryCount(0, s3Leaf) == 0 && store.InventoryCount(0, s1Flower) == 2, what);
    }

    // SMB2's Peach as the guest in SMB1: SMB2's Mushroom, a heart.
    {
        Rig r;
        const bool entered = EnterAsSmb3(r, 0x02, C::Smb2Peach, 0, "smas_randomizer_check_carousel_guest_smb2");
        r.save->Records().SetInventoryCount(0, s2Mushroom, 1);
        r.save->Records().SetInventoryCount(0, s1Mushroom, 1);
        CarouselDriver d{r};
        const bool paused = entered && d.Pause();
        const std::string shown = d.Shown();
        const bool hers = d.ShowsExactly({s2Mushroom}) && d.view.player && d.view.player->game == 2;
        d.Press(Input::kA);
        d.Unpause();
        uint8_t game = 0, character = 0;
        Games::Guest::PlayerEngine* g = r.cart->DebugGuestPlayer(game, character);
        std::snprintf(what, sizeof what, "SMB2's Peach in SMB1: [%s], a Mushroom gives her a heart (%u extra), SMB1's Mushroom kept (%u)", shown.c_str(),
                      g ? g->PowerUp() : 0xFF, r.save->Records().InventoryCount(0, s1Mushroom));
        Check(paused && hers && g && g->PowerUp() == 1 && r.save->Records().InventoryCount(0, s2Mushroom) == 0 &&
                  r.save->Records().InventoryCount(0, s1Mushroom) == 1,
              what);
    }

    // SMB2, its own character: the Mushroom at once -- a container, filled.
    {
        namespace Ram = Games::SMB2U::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_carousel_smb2"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.save->Records().AddArchipelagoItem(0, MakeItem(2, ItemKind::ProgressiveStarman));
        r.save->Records().SetInventoryCount(0, s2Mushroom, 1);
        r.save->Records().SetInventoryCount(0, s2Star, 1);
        r.save->Records().SetInventoryCount(0, s3Mushroom, 1);
        r.bus.Write8(0x70000E, 0x00);
        r.cart->DebugLaunchFromGameSelect(0x06, 0x00, 0x00);
        for (int f = 0; f < 3000 && r.smb2LevelFrames < 30; ++f) r.Frame((f % 40) < 3 ? ((f / 40) % 2 ? Input::kA : Input::kStart) : 0);
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        for (int f = 0; f < 300 && w8(Ram::Player_InAirFlag) != 0; ++f) r.Frame(0);
        CarouselDriver d{r};
        const uint8_t before = w8(Ram::Player_NumberOfHealthUpgrades);
        const bool paused = d.Pause();
        r.Shot("carousel_smb2_paused");
        const std::string shown = d.Shown();
        const bool own = d.ShowsExactly({s2Mushroom, s2Star});
        d.Press(Input::kA);
        d.Choose(s2Star);
        d.Press(Input::kA);
        const bool unpaused = d.Unpause();
        for (int f = 0; f < 10; ++f) d.Frame(0);
        const uint8_t upgrades = w8(Ram::Player_NumberOfHealthUpgrades);
        std::snprintf(what, sizeof what,
                      "SMB2's own: paused (%s), [%s], a Mushroom and a Starman (%s): %u -> %u extra hearts, HP %02X (full: %02X), star %02X",
                      paused ? "yes" : "no", shown.c_str(), unpaused ? "yes" : "no", before, upgrades, w8(Ram::Player_CurrentHP),
                      r.bus.Read8(0x11CBEE + upgrades), w8(Ram::Player_StarPowerTimer));
        Check(paused && own && unpaused && upgrades == before + 1 && w8(Ram::Player_CurrentHP) == r.bus.Read8(0x11CBEE + upgrades) &&
                  w8(Ram::Player_StarPowerTimer) != 0 && r.save->Records().InventoryCount(0, s2Mushroom) == 0 &&
                  r.save->Records().InventoryCount(0, s3Mushroom) == 1,
              what);
    }

    // A tester's report (2026-10-19): a power-up on small Mario did nothing
    // until the next level. It changes him in the level, by SMB3's own change,
    // in each of World 1's levels.
    for (const size_t level : {size_t{0}, size_t{1}, size_t{2}, size_t{3}, size_t{4}, size_t{6}, size_t{7}}) {
        for (const uint16_t kind : {s3Mushroom, s3Leaf}) {
            namespace Ram = Games::SMB3::Ram;
            Rig r;
            if (!r.Boot(FreshDir("smas_randomizer_check_carousel_smb3_small"))) return;
            r.save->SwitchMode(r.bus, SaveMode::Archipelago);
            Randomizer::Store& store = r.save->Records();
            for (int t = 0; t < 3; ++t) store.AddArchipelagoItem(0, MakeItem(3, ItemKind::ProgressivePowerUp));
            const uint16_t panel = Randomizer::Levels(3)[level].id;
            const bool in = EnterSmb3Panel(r, static_cast<uint8_t>((panel >> 8) & 0x0F), static_cast<uint8_t>(panel & 0xFF));
            store.SetInventoryCount(0, kind, 2);
            CarouselDriver d{r};
            d.invulnerable = true;
            for (int f = 0; f < 60; ++f) d.Frame(0);
            auto bb = [&]() { return r.bus.Read8(0x7E0000u | Ram::Level_Player_CurrentPowerUp); };
            const uint8_t before = bb(), want = kind == s3Mushroom ? 1 : 3;
            const bool paused = in && d.Pause();
            d.Choose(kind);
            d.Press(Input::kA);
            const bool unpaused = d.Unpause();
            int changedAt = -1;
            for (int f = 0; f < 120 && changedAt < 0; ++f) {
                d.Frame(0);
                if (bb() == want) changedAt = f;
            }
            std::snprintf(what, sizeof what,
                          "SMB3 level %d: a %s on small Mario ($BB %u; paused %s, unpaused %s) changes him in the level, %d frames "
                          "after the pause ($BB %u), one used (%u left)",
                          static_cast<int>(level), kind == s3Mushroom ? "Mushroom" : "Leaf", before, paused ? "yes" : "no",
                          unpaused ? "yes" : "no", changedAt, bb(), store.InventoryCount(0, kind));
            Check(paused && unpaused && before == 0 && changedAt >= 0 && store.InventoryCount(0, kind) == 1, what);
        }
    }
    // SMB3, its own Mario: its power-ups (not its map items, nor SMB1's),
    // the Leaf by SMB3's own change, then the Tanooki Suit, which asks.
    std::array<uint8_t, 256> smb3Palette{};
    {
        namespace Ram = Games::SMB3::Ram;
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_carousel_smb3"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        Randomizer::Store& store = r.save->Records();
        for (int t = 0; t < 3; ++t) store.AddArchipelagoItem(0, MakeItem(3, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::Suit, static_cast<uint16_t>(Randomizer::Smb3Suit::Tanooki)));
        const bool in = EnterSmb3Panel(r, 0x2, 0x04); // 1-1
        store.SetInventoryCount(0, s3Leaf, 1);
        store.SetInventoryCount(0, s3Tanooki, 2);
        store.SetInventoryCount(0, s3Frog, 1);
        store.SetInventoryCount(0, s3Flower, 1);
        store.SetInventoryCount(0, s3PWing, 1);
        store.SetInventoryCount(0, s3Cloud, 1);
        store.SetInventoryCount(0, s1Flower, 1);
        CarouselDriver d{r};
        d.invulnerable = true; // (1-1's Goombas reach him over the steps)
        for (int f = 0; f < 60; ++f) d.Frame(0);
        auto bb = [&]() { return r.bus.Read8(0x7E0000u | Ram::Level_Player_CurrentPowerUp); };
        const bool paused = in && d.Pause();
        r.Shot("carousel_smb3_paused");
        const std::string shown = d.Shown();
        const bool own = d.ShowsExactly({s3Flower, s3Leaf, s3Frog, s3Tanooki}) && d.view.entries[2].verdict == PauseVerdict::Locked;
        d.Choose(s3Leaf);
        d.Press(Input::kA); // the Leaf: no prompt
        const bool noAsk = d.view.ask == 0 && d.carousel.Pending().size() == 1;
        const bool unpaused = d.Unpause();
        for (int f = 0; f < 90; ++f) d.Frame(0);
        const uint8_t raccoon = bb();
        std::copy_n(r.ppu.DebugCGRAM() + 0x100, 256, smb3Palette.begin());
        std::snprintf(what, sizeof what,
                      "SMB3's own Mario: paused (%s), its power-ups only [%s], a Leaf, unasked (%s), unpaused (%s): $BB %u, used up (%u), "
                      "its map items and SMB1's Flower kept (%u %u %u)",
                      paused ? "yes" : "no", shown.c_str(), noAsk ? "yes" : "no", unpaused ? "yes" : "no", raccoon, store.InventoryCount(0, s3Leaf),
                      store.InventoryCount(0, s3PWing), store.InventoryCount(0, s3Cloud), store.InventoryCount(0, s1Flower));
        Check(paused && own && noAsk && unpaused && raccoon == 3 && store.InventoryCount(0, s3Leaf) == 0 && store.InventoryCount(0, s3PWing) == 1 &&
                  store.InventoryCount(0, s3Cloud) == 1 && store.InventoryCount(0, s1Flower) == 1,
              what);
        // The Tanooki Suit on raccoon Mario: nothing to lose, so no question.
        auto useSuit = [&](uint16_t kind) {
            d.Pause();
            d.Choose(kind);
            d.asked = 0;
            d.Press(Input::kA);
            const bool straight = d.asked == 0 && d.carousel.Pending().size() == 1;
            d.Unpause();
            for (int f = 0; f < 90; ++f) d.Frame(0);
            return straight;
        };
        const bool tanookiStraight = useSuit(s3Tanooki);
        std::snprintf(what, sizeof what, "SMB3: the Tanooki Suit on raccoon Mario does not ask (%s), makes him Tanooki ($BB %u), one used (%u left)",
                      tanookiStraight ? "yes" : "no", bb(), store.InventoryCount(0, s3Tanooki));
        Check(tanookiStraight && bb() == 5 && store.InventoryCount(0, s3Tanooki) == 1, what);
        // A Fire Flower over the Tanooki Suit: allowed, and it asks first.
        d.Pause();
        const bool flowerUsable = d.Choose(s3Flower) && d.view.entries[static_cast<size_t>(d.view.cursor)].verdict == PauseVerdict::Use;
        d.asked = 0;
        d.Press(Input::kA);
        const uint16_t askedFlower = d.asked;
        const bool flowerWaitsNot = d.carousel.Pending().empty();
        if (askedFlower != 0) Games::SMAS::UsePauseItem(*r.cart, d.carousel, askedFlower);
        d.Unpause();
        for (int f = 0; f < 90; ++f) d.Frame(0);
        std::snprintf(what, sizeof what, "SMB3: a Fire Flower over the Tanooki Suit is allowed (%s), asks first (%s, nothing waiting: %s), then makes him fire ($BB %u), used up (%u)",
                      flowerUsable ? "yes" : "no", askedFlower == s3Flower ? "yes" : "no", flowerWaitsNot ? "yes" : "no", bb(), store.InventoryCount(0, s3Flower));
        Check(flowerUsable && askedFlower == s3Flower && flowerWaitsNot && bb() == 2 && store.InventoryCount(0, s3Flower) == 0, what);
        // Fire to Tanooki again: no question either. Then, with the prompt
        // turned off, the Frog Suit over the Tanooki Suit is used at once.
        const bool fromFire = useSuit(s3Tanooki) && bb() == 5;
        store.AddArchipelagoItem(0, MakeItem(3, ItemKind::Suit, static_cast<uint16_t>(Randomizer::Smb3Suit::Frog)));
        d.askSuits = false;
        const bool straight = useSuit(s3Frog);
        Check(fromFire && straight && bb() == 4,
              "SMB3: fire Mario to Tanooki without a question (" + std::string(fromFire ? "yes" : "no") +
                  "); \"don't ask me again\": the Frog Suit over the Tanooki Suit used at once, $BB " + std::to_string(bb()));
    }
    {
        // The same raccoon Mario by SMB3's own change ($0578), for the colours.
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_carousel_smb3_ref"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        for (int t = 0; t < 3; ++t) r.save->Records().AddArchipelagoItem(0, MakeItem(3, ItemKind::ProgressivePowerUp));
        const bool in = EnterSmb3Panel(r, 0x2, 0x04);
        for (int f = 0; f < 60; ++f) r.Frame(0);
        r.bus.Write8(0x7E0578, 0x04);
        for (int f = 0; f < 120; ++f) r.Frame(0);
        int differ = 0;
        for (int b = 0; b < 256; ++b) differ += smb3Palette[static_cast<size_t>(b)] != r.ppu.DebugCGRAM()[0x100 + b];
        Check(in && differ == 0, "SMB3: the carousel's raccoon Mario has the OBJ colours SMB3's own change gives (" + std::to_string(differ) +
                                     " bytes differ)");
    }

    // SMB1's Mario as the guest in SMB3: SMB1's items, by SMB1's code.
    {
        Rig r;
        const bool entered = EnterSmb3AsGuest(r, C::Smb1Mario, 0, "smas_randomizer_check_carousel_guest_smb3");
        Randomizer::Store& store = r.save->Records();
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressivePowerUp));
        store.AddArchipelagoItem(0, MakeItem(0, ItemKind::ProgressivePowerUp));
        store.SetInventoryCount(0, s1Flower, 1);
        store.SetInventoryCount(0, s3Leaf, 1);
        CarouselDriver d{r};
        for (int f = 0; f < 30; ++f) d.Frame(0);
        const bool paused = entered && d.Pause();
        const std::string shown = d.Shown();
        const bool his = d.ShowsExactly({s1Flower}) && d.view.player && d.view.player->guest && d.view.player->game == 0;
        d.Press(Input::kA);
        const bool unpaused = d.Unpause();
        for (int f = 0; f < 30; ++f) d.Frame(0);
        uint8_t game = 0, character = 0;
        Games::Guest::PlayerEngine* g = r.cart->DebugGuestPlayer(game, character);
        std::snprintf(what, sizeof what, "SMB1's Mario in SMB3: paused (%s), [%s], a Flower (%s): fire (%u), SMB3's Leaf kept (%u)", paused ? "yes" : "no",
                      shown.c_str(), unpaused ? "yes" : "no", g ? g->PowerUp() : 0xFF, store.InventoryCount(0, s3Leaf));
        Check(paused && his && unpaused && g && g->PowerUp() == 2 && store.InventoryCount(0, s1Flower) == 0 && store.InventoryCount(0, s3Leaf) == 1,
              what);
    }
}

// Coin ships (docs/AP1_PLAN.md, "Coin ships"): in Archipelago mode the ship
// comes again while a coin ship location of the seed is unchecked -- the
// cartridge's $7E3971 lets it come once per file. Staged: 22 coins and a
// score of 20 (its second-to-last digit 2), then 1-1 cleared; the map turns
// World 1's Hammer Bro (slot 2) into the ship.
void CheckSmb3CoinShipAgain() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: the coin ship comes again while its checks remain --\n");
    const uint32_t shipCoin = Randomizer::Smb3CoinShipLocations().front();
    struct Case {
        const char* what;
        uint8_t used;      // $7E3971 before the clear
        int scouted;       // 0: no coin ship location in the seed, 1: one unchecked, 2: it checked
        bool beaten;       // World 1's Hammer Bro already beaten (the furthest world's map, from the file)
        bool expectShip;
    };
    const Case cases[] = {
        {"never used, no ship locations (the cartridge's own)", 0, 0, false, true},
        {"used before, no ship locations (the cartridge's once per file)", 1, 0, false, false},
        {"used before, a ship location unchecked (again)", 1, 1, false, true},
        {"used before, its ship location checked (once again)", 1, 2, false, false},
        {"the Bro beaten, no ship locations (the cartridge's: nothing to become it)", 0, 0, true, false},
        {"the Bro beaten, a ship location unchecked (on his starting square)", 1, 1, true, true},
    };
    for (const Case& c : cases) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_coin_ship"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        if (c.scouted > 0) r.save->Records().SetLocationClass(0, shipCoin, Randomizer::ItemClass::Filler);
        if (c.scouted == 2) r.save->Records().MarkChecked(0, shipCoin);
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        const bool in = EnterSmb3Panel(r, 0x2, 0x04); // 1-1
        const bool bro = w8(Ram::Overworld_OWSpr_SpriteID + 2) == 0x03;
        r.bus.Write8(0x7E3971, c.used);
        if (c.beaten) r.bus.Write8(0x7E0000u | (Ram::Overworld_OWSpr_SpriteID + 2), 0x00);
        r.bus.Write8(0x7E0000u | Games::SMB3::IndividualPlayerData::CoinCount(0), 22);
        r.bus.Write8(0x7E0000u | Ram::Level_Player_CurrentScoreHi, 0x00);
        r.bus.Write8(0x7E0000u | Ram::Level_Player_CurrentScoreMid, 0x00);
        r.bus.Write8(0x7E0000u | Ram::Level_Player_CurrentScoreLo, 0x02); // 20 points: the score is kept in tens
        for (int f = 0; f < 10; ++f) r.Frame(0);
        Smb3StageExit(r, true);
        for (int f = 0; f < 240; ++f) r.Frame(0);
        int shipSlot = -1;
        for (uint32_t s2 = 0; s2 < 0x0E; ++s2) {
            if (w8(Ram::Overworld_OWSpr_SpriteID + s2) == 0x0B) shipSlot = static_cast<int>(s2);
        }
        const bool ship = shipSlot >= 0;
        // The ship plays: Mario put on it enters the coin ship.
        const bool enters = ship && Smb3EnterMapSprite(r, static_cast<uint8_t>(shipSlot)) && w8(Ram::Overworld_OWSprIDBeingEntered) == 0x0B;
        char what[300];
        std::snprintf(what, sizeof what, "%s: in 1-1 (%s), World 1's Hammer Bro there (%s), coins %02X%02X score digit %02X, the ship %s",
                      c.what, in ? "yes" : "no", bro ? "yes" : "no", r.bus.Read8(0x7E1F48), r.bus.Read8(0x7E1F49), r.bus.Read8(0x7E1F51),
                      ship ? (enters ? "came, and Mario enters it" : "came, but Mario does not enter it") : "did not come");
        Check(in && bro && ship == c.expectShip && (!ship || enters), what);
    }
}

// A white house follows its level, not the map (docs/AP1_PLAN.md §10.2): 4-2
// on World 1's 1-6 panel, cleared with its 24 coins -- the first time, and
// again after a clear without them -- earns World 4's house with World 4
// never entered, and the house stands on World 1's map after the clear (a
// tester's report, 2026-10-22: the check was kept as it came, and the raise
// put the house under the player on 1-6's panel, where process 7 removed it).
// The checks go into the file each frame, as the app's do.
void CheckSmb3WhiteHouseShuffled() {
    namespace Ram = Games::SMB3::Ram;
    std::printf("\n-- SMB3: a white house earned by its level in another world's slot (4-2 on 1-6's panel) --\n");
    const auto levels = Randomizer::Levels(3);
    auto indexOf = [&](uint16_t id) {
        for (size_t i = 0; i < levels.size(); ++i) {
            if (levels[i].id == id) return static_cast<uint16_t>(i);
        }
        return static_cast<uint16_t>(0xFFFF);
    };
    const uint16_t oneSix = indexOf(0x0A08), fourTwo = indexOf(0x341C);
    Randomizer::Record rec = Gen(3, Randomizer::LevelShuffle::AnyWorld, 1);
    for (uint16_t i = 0; i < levels.size(); ++i) rec.levelMap[i] = i;
    rec.levelMap[oneSix] = fourTwo;
    rec.levelMap[fourTwo] = oneSix;
    const uint32_t house = Randomizer::Smb3WhiteHouseLocation(0x341C);
    for (const bool clearedBefore : {false, true}) {
        Rig r;
        if (!r.Boot(FreshDir("smas_randomizer_check_smb3_white_shuffled"))) return;
        r.save->SwitchMode(r.bus, SaveMode::Archipelago);
        r.save->Records().Put(0, rec);
        r.reportChecks = true;
        r.levelReentry = true; // (Archipelago: RandomizedRun)
        r.toadHouseAllChests = r.toadHouseApItems = true;
        auto w8 = [&](uint32_t a) { return r.bus.Read8(0x7E0000u | (a & 0xFFFF)); };
        auto keep = [&] { // as UI::ServiceShellRequests: the checks into the file
            for (uint32_t id : r.checks) r.save->Records().MarkChecked(0, id);
        };
        bool in = EnterSmb3Panel(r, 0x0A, 0x08); // 1-6's panel, playing 4-2
        if (clearedBefore) {
            for (int f = 0; f < 30; ++f) r.Frame(0);
            Smb3StageExit(r, true); // cleared once without the coins
            for (int f = 0; f < 200; ++f) r.Frame(0);
            keep();
            const int before = r.smb3LevelFrames;
            for (int f = 0; f < 400 && r.smb3LevelFrames < before + 2; ++f) r.Frame(f < 4 ? Input::kA : 0); // again
            in = in && r.smb3LevelFrames >= before + 2;
        }
        for (int f = 0; f < 30; ++f) r.Frame(0);
        const uint8_t armed = w8(0x7E3964), goal = w8(0x7E3965);
        r.bus.Write8(0x7E3966, 0x18); // all 24 of 4-2's coins
        r.checks.clear();
        Smb3StageExit(r, true);
        int slot = -1;
        for (int f = 0; f < 300; ++f) {
            r.Frame(0);
            keep();
            for (uint8_t s2 = 2; s2 < 9 && slot < 0; ++s2) {
                if (w8(Ram::Overworld_OWSpr_SpriteID + s2) == 0x0A) slot = s2;
            }
        }
        const bool earned = std::find(r.checks.begin(), r.checks.end(), house) != r.checks.end();
        char what[400];
        std::snprintf(what, sizeof what,
                      "%s: entered (%s), controller $7E3964 %02X goal %u, World 4's white house check %s, the house %s on World 1's map "
                      "(world %u, $7E3970 %02X)",
                      clearedBefore ? "1-6's panel cleared before, 4-2 played again with its 24 coins" : "4-2 on 1-6's panel, cleared with its 24 coins",
                      in ? "yes" : "no", armed, goal, earned ? "sent" : "NOT sent", slot >= 0 ? "raised" : "NOT raised",
                      w8(Ram::Global_CurrentWorld) + 1, w8(0x7E3970));
        Check(in && earned && slot >= 0, what);
    }
}

int main(int argc, char** argv) {
    if (std::getenv("SOUP_UNBUFFERED")) std::setvbuf(stdout, nullptr, _IONBF, 0); // (a crash's last line, debugging)
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--shots" && i + 1 < argc) g_shotDir = argv[++i];
        if (arg == "--only" && i + 1 < argc) g_only = argv[++i];
        if (arg == "--scan-pickups") g_only = "scan-pickups";
        if (arg == "--smb3-map" && i + 1 < argc) {
            g_only = "smb3-map";
            g_shotDir = argv[++i]; // (the graphs' directory)
        }
        if (arg == "--smb3-schematics" && i + 1 < argc) {
            g_only = "smb3-schematics";
            g_shotDir = argv[++i]; // (the schematics' directory)
        }
        if ((arg == "--smb1-schematics" || arg == "--smbll-schematics") && i + 1 < argc) {
            g_only = arg.substr(2);
            g_shotDir = argv[++i];
        }
    }
    CheckSeeds();
    CheckStore();
    CheckLevelGenerator();
    CheckEnemyShuffle();
    CheckCharacters();
    CheckGuGfxPpu();
    const Blank blank = LoadBlank();
    if (!blank.ok) {
        Check(false, "load SMAS_PremadeSaveFileData (import the ROM first)");
    } else if (g_only == "scan-pickups") {
        const PickupScan scan = ScanAllPickups();
        std::ofstream{kPickupsIncPath, std::ios::binary} << PickupsInc(scan.pickups);
        std::ofstream{kSmb3AreasIncPath, std::ios::binary} << Smb3AreasInc(scan.smb3Areas);
        std::printf("wrote %s\n", kPickupsIncPath);
    } else if (g_only == "smb3lock") {
        CheckSmb3FortressLock();
    } else if (g_only == "smb3mapcheck") {
        CheckSmb3MapGraphs(std::getenv("SOUP_MAP_WORLD") ? std::atoi(std::getenv("SOUP_MAP_WORLD")) - 1 : -1);
    } else if (g_only == "smb3-map") {
        std::ofstream{kSmb3MapPath, std::ios::binary} << Smb3MapGraphs(g_shotDir);
        std::printf("wrote %s\n", kSmb3MapPath);
    } else if (g_only == "smb3map") {
        CheckSmb3MapCurrent();
    } else if (g_only == "drawbridges") {
        CheckSmb3Drawbridges();
    } else if (g_only == "smb3-schematics") {
        WriteSmb3Schematics(g_shotDir);
    } else if (g_only == "smb1-schematics" || g_only == "smbll-schematics") {
        WriteSmbSchematics(g_only == "smb1-schematics" ? 0 : 1, g_shotDir);
    } else if (g_only == "pickups") {
        CheckSmbPickupReports(0, 0x02, &Games::SMAS::Cartridge::Smb1);
        CheckSmbPickupReports(1, 0x04, &Games::SMAS::Cartridge::Smbll);
        CheckSmb3PickupReports();
        CheckSmb2uPickupReports();
        CheckSmb2VaseGrass();
        CheckSmb2uMushroomReports();
        CheckItemClassTints();
        CheckPickupCatalogue();
    } else if (g_only == "detour") {
        CheckDetour();
    } else if (g_only == "smb2uguest") {
        CheckSmb2uGuest();
    } else if (g_only == "smb3enemies") {
        CheckSmb3Enemies();
        CheckSmb3TallPick();
        CheckSmbGuestOnSlopes();
        CheckGuestTouchBySize();
    } else if (g_only == "gameselect") {
        CheckGameSelect();
    } else if (g_only == "mushrooms") {
        CheckSmb2uMushroomReports();
    } else if (g_only == "whitedetour") {
        CheckSmb3WhiteHouseInDetour();
    } else if (g_only == "apfiles") {
        CheckArchipelagoMultiworld();
        CheckArchipelagoSlotData();
        CheckArchipelagoOtherGames();
        CheckApWorldFixtures();
        CheckCharacterItems();
        CheckArchipelagoGoal();
        CheckArchipelagoItems();
    } else if (g_only == "countedbox") {
        CheckCountedBox();
        CheckCountedBoxGuests();
        CheckPendingStars();
        CheckSeedFixesCountedBox();
        CheckCountedBoxOff();
        CheckMultiGameChests();
    } else if (g_only == "apothergames") {
        CheckArchipelagoOtherGames();
    } else if (g_only == "apworld") {
        CheckApWorldFixtures();
    } else if (g_only == "characteritems") {
        CheckCharacterItems();
        CheckArchipelagoGoal();
    } else if (g_only == "deathlink") {
        CheckDeathLink();
    } else if (g_only == "pwing") {
        CheckPWingRestock();
    } else if (g_only == "itemsprites") {
        CheckItemSprites();
    } else if (g_only == "apaccess") {
        CheckArchipelagoAccess();
    } else if (g_only == "apcaps") {
        CheckArchipelagoCaps();
        CheckArchipelagoItemsLand();
        CheckSmb3BoxOffer();
    } else if (g_only == "tall") {
        CheckSmb3TallPick();
    } else if (g_only == "smb2wager") {
        CheckSmb2BonusWager();
        CheckSmb2AreaBackground();
    } else if (g_only == "smb3host") {
        CheckSmb3Host();
        CheckSaveInsideDetour();
    } else if (g_only == "run") {
        CheckRunGenerator();
        CheckRunInPlay();
        CheckSeedSlots();
    } else if (g_only == "slots") {
        CheckSeedSlots();
    } else if (g_only == "guestsweep") {
        SweepGuestPlayerExits();
    } else if (g_only == "guesttouch") {
        CheckGuestTouchBySize();
    } else if (g_only == "guestshells") {
        CheckGuestShells();
    } else if (g_only == "guestswim") {
        CheckGuestBlooperSwims();
    } else if (g_only == "levelpeek") {
        CheckLevelPeek();
    } else if (g_only == "vasegrass") {
        CheckSmb2VaseGrass();
    } else if (g_only == "detourguest") {
        CheckDetourGuestStart();
        CheckDetourSmb3ClearCheck();
    } else if (g_only == "guestfire") {
        CheckGuestFireAndPause();
        CheckSmb3GuestsTakeFireballs();
        CheckSmb2GuestHitsInSmb1();
    } else if (g_only == "parabuzzy") {
        CheckGuestParabuzzyRide();
    } else if (g_only == "guestgrab") {
        CheckGuestGrabs();
        CheckSmb2OstroRiderGrab();
        CheckSmb2PokeyBanks();
    } else if (g_only == "guestplayer") {
        CheckGuestPlayer();
        CheckGuestPlayerContact();
        CheckGuestPlayerAttack(2, "fire Mario throws a fireball", "guest_player_fireball");
        CheckGuestPlayerAttack(3, "raccoon Mario swipes his tail", "guest_player_tail");
        CheckGuestPlayerTransitions();
        CheckGuestPlayerHostMotions();
        CheckGuestPlayerLeftovers();
        CheckGuestPlayerLostLevels();
        CheckGuestPlayerLuigi();
        CheckGuestPlayerSmb();
        CheckGuestPlayerSmbRuns();
        g_guestWho = Randomizer::Character::Smb1Mario;
        CheckGuestPlayerSmb3Host();
        CheckGuestPlayerSmb3Contact();
        CheckGuestPlayerSmb3Transitions();
        g_guestWho = Randomizer::Character::Smb3Mario;
        CheckGuestPlayerSmb2();
        CheckGuestPlayerSmb2Contact();
        CheckGuestPlayerSmb2InSmb3();
        CheckGuestPlayerSmb2Lifts();
        g_guestWho = Randomizer::Character::Smb1Mario;
        CheckGuestPlayerSmb2Host();
        CheckGuestPlayerSmb2HostContact();
        CheckGuestPlayerSmb2HostTransitions();
        g_guestWho = Randomizer::Character::Smb3Mario;
        CheckGuestPlayerSmb2HostOthers();
        CheckSmb2HostPlaytest();
        CheckDevToolsGuestPowerUp();
    } else if (g_only == "players") {
        CheckDetourPlayers();
        CheckHostCharacters();
        CheckAlwaysPlayAs();
        CheckEveryCast();
    } else if (g_only == "guestmatrix") {
        CheckGuestPlayerMatrix();
    } else if (g_only == "r64") {
        CheckR64Playtest();
        // SMB2's quicksand, with SMB3's Mario (his own game's quicksand).
        g_guestWho = Randomizer::Character::Smb3Mario;
        CheckGuestPlayerSmb2HostTransitions();
    } else if (g_only == "lifts") {
        CheckGuestPlayerSmb2Lifts();
    } else if (g_only == "smb2playtest") {
        CheckSmb2HostPlaytest();
    } else if (g_only == "whiteshuffled") {
        CheckSmb3WhiteHouseShuffled();
    } else if (g_only == "coinship") {
        CheckSmb3CoinShipAgain();
    } else if (g_only == "pausecarousel") {
        CheckPauseCarousel();
    } else if (g_only == "devtoolsguest") {
        CheckDevToolsGuestPowerUp();
    } else if (g_only == "smb2host") {
        g_guestWho = Randomizer::Character::Smb1Mario;
        CheckGuestPlayerSmb2Host();
        CheckGuestPlayerSmb2HostContact();
        CheckGuestPlayerSmb2HostTransitions();
        g_guestWho = Randomizer::Character::Smb3Mario;
        CheckGuestPlayerSmb2HostOthers();
        CheckSmb2HostPlaytest();
        CheckDevToolsGuestPowerUp();
    } else if (g_only == "guestsurfaces") {
        for (const auto who : {Randomizer::Character::Smb1Mario, Randomizer::Character::SmbllLuigi, Randomizer::Character::Smb2Peach,
                               Randomizer::Character::Smb3Mario}) {
            g_guestWho = who;
            if (Randomizer::CharacterGame(who) != 3) CheckGuestPlayerSurfaces(true);
            if (Randomizer::CharacterGame(who) != 2) CheckGuestPlayerSurfaces(false);
        }
    } else if (g_only == "guestgauges") {
        CheckGuestPlayerGauges();
    } else if (g_only == "guestwater") {
        for (const auto who : {Randomizer::Character::Smb1Mario, Randomizer::Character::SmbllLuigi, Randomizer::Character::Smb2Mario,
                               Randomizer::Character::Smb2Peach}) {
            g_guestWho = who;
            CheckGuestPlayerSmb3Water();
        }
        g_guestWho = Randomizer::Character::Smb2Mario; // (SMB1's 2-2, and its water's top)
        CheckGuestPlayerHostMotions();
    } else if (g_only == "smb2hands") {
        for (const auto who : {Randomizer::Character::Smb1Mario, Randomizer::Character::Smb1Luigi, Randomizer::Character::SmbllMario,
                               Randomizer::Character::SmbllLuigi, Randomizer::Character::Smb3Mario, Randomizer::Character::Smb3Luigi}) {
            g_guestWho = who;
            CheckGuestPlayerSmb2Hands();
        }
    } else if (g_only == "campaignselect") {
        CheckCampaignSelect();
    } else if (g_only == "tints") {
        CheckItemClassTints();
    } else if (g_only == "toad") {
        CheckSmb3ToadHouse();
        CheckSmb3ToadHouseMessage();
    } else if (g_only == "save") {
        CheckSaveModes(blank);
        CheckFlatSaveMigration(blank);
        CheckArchipelagoSlots(blank);
        CheckSmb3Reentry();
    } else if (g_only == "white") {
        CheckSmb3SpecialHouses();
        CheckSmb3WhiteHouseInDetour();
        CheckSmb3WhiteHouseShuffled();
    } else if (g_only == "slopes") {
        CheckSmbGuestOnSlopes();
    } else if (g_only == "shellbricks") {
        CheckSmb3GuestShellBricks();
        CheckSmb3RequiredEnemies();
        CheckSmb3GuestShellsIn23();
    } else if (g_only == "bros") {
        CheckCatalogue();
        CheckSmb3MapSprites();
    } else {
        CheckCatalogue();
        CheckSaveModes(blank);
        CheckFlatSaveMigration(blank);
        CheckArchipelagoSlots(blank);
        CheckGameSelect();
        CheckArchipelagoMultiworld();
        CheckArchipelagoSlotData();
        CheckArchipelagoOtherGames();
        CheckApWorldFixtures();
        CheckCharacterItems();
        CheckArchipelagoGoal();
        CheckArchipelagoItems();
        CheckArchipelagoCaps();
        CheckArchipelagoItemsLand();
        CheckSmb3BoxOffer();
        CheckArchipelagoAccess();
        CheckSmb2BonusWager();
        CheckSmb2AreaBackground();
        CheckDeathLink();
        CheckPWingRestock();
        CheckCountedBox();
        CheckCountedBoxGuests();
        CheckPendingStars();
        CheckSeedFixesCountedBox();
        CheckCountedBoxOff();
        CheckMultiGameChests();
        CheckPauseCarousel();
        CheckItemSprites();
        CheckSmb3MapCurrent();
        CheckSmb3MapGraphs(-1);
        CheckSmb3FortressLock();
        CheckSmb3Drawbridges();
        CheckSmb1LevelShuffle();
        CheckSmb1EnemyShuffle();
        CheckSmb1Guests();
        CheckSmb3GuestsInSmb1();
        CheckSmb2uGuestsInSmb1();
        CheckGuestAttacks();
        CheckGuestShellHitsHost();
        CheckGuestBuzzy();
        CheckSmbllLevelShuffle();
        CheckSmb2uLevelShuffle();
        CheckSmb2uEnemies();
        CheckSmb2uGuests();
        CheckSmb3LevelShuffle();
        CheckSmb3Enemies();
        CheckSmb3TallPick();
        CheckSmb3Guests();
        CheckSmb3GuestShellBricks();
        CheckSmb3RequiredEnemies();
        CheckSmb3GuestShellsIn23();
        CheckSmb3ToadHouse();
        CheckSmb3ToadHouseMessage();
        CheckSmb3MapSprites();
        CheckSmb3SpecialHouses();
        CheckSmb3WhiteHouseInDetour();
        CheckSmb3Reentry();
        CheckSmbGuestOnSlopes();
        CheckGuestTouchBySize();
        CheckGuestShells();
        CheckGuestParabuzzyRide();
        CheckGuestGrabs();
        CheckSmb2OstroRiderGrab();
        CheckSmb2PokeyBanks();
        CheckGuestBlooperSwims();
        CheckLevelPeek();
        CheckDetourGuestStart();
        CheckDetourSmb3ClearCheck();
        CheckGuestFireAndPause();
        CheckSmb3GuestsTakeFireballs();
        CheckSmb2GuestHitsInSmb1();
        CheckPickupCatalogue();
        CheckSmbPickupReports(0, 0x02, &Games::SMAS::Cartridge::Smb1);
        CheckSmbPickupReports(1, 0x04, &Games::SMAS::Cartridge::Smbll);
        CheckSmb3PickupReports();
        CheckSmb2uPickupReports();
        CheckSmb2VaseGrass();
        CheckSmb2uMushroomReports();
        CheckItemClassTints();
        CheckDetour();
        CheckGuestPlayer();
        CheckGuestPlayerContact();
        CheckGuestPlayerAttack(2, "fire Mario throws a fireball", "guest_player_fireball");
        CheckGuestPlayerAttack(3, "raccoon Mario swipes his tail", "guest_player_tail");
        CheckGuestPlayerTransitions();
        CheckGuestPlayerHostMotions();
        CheckGuestPlayerLeftovers();
        CheckGuestPlayerLostLevels();
        CheckGuestPlayerLuigi();
        CheckGuestPlayerSmb();
        CheckGuestPlayerSmbRuns();
        g_guestWho = Randomizer::Character::Smb1Mario;
        CheckGuestPlayerSmb3Host();
        CheckGuestPlayerSmb3Contact();
        CheckGuestPlayerSmb3Transitions();
        g_guestWho = Randomizer::Character::Smb3Mario;
        CheckGuestPlayerSmb2();
        CheckGuestPlayerSmb2Contact();
        CheckGuestPlayerSmb2InSmb3();
        CheckGuestPlayerSmb2Lifts();
        g_guestWho = Randomizer::Character::Smb1Mario;
        CheckGuestPlayerSmb2Host();
        CheckGuestPlayerSmb2HostContact();
        CheckGuestPlayerSmb2HostTransitions();
        g_guestWho = Randomizer::Character::Smb3Mario;
        CheckGuestPlayerSmb2HostOthers();
        CheckSmb2HostPlaytest();
        CheckDevToolsGuestPowerUp();
    }
    std::printf("\nRANDOMIZER CHECK: %s (%d failure%s)\n", g_failures ? "FAIL" : "PASS", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
