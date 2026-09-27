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
#include "Games/SMAS/Cartridge.h"
#include "Games/SMAS/SaveData.h"
#include "Games/SMAS/SaveModeOverlay.h"
#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB3/EnhancedSaveMap.h"
#include "Games/SMB3/Generated/Defs.h"
#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"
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

    // PickEnemy over many entries.
    bool classesKept = true, deterministic = true, keptUnchanged = true;
    std::vector<int> landSeen(64, 0), waterSeen(64, 0);
    for (uint32_t key = 0; key < 4000; ++key) {
        const uint8_t goomba = Randomizer::PickEnemy(0, recOn.enemyMap, 0x06, key);
        const uint8_t cheep = Randomizer::PickEnemy(0, recOn.enemyMap, 0x0A, key);
        classesKept = classesKept && Randomizer::EnemyClassOf(0, goomba) == EnemyClass::Land &&
                      Randomizer::EnemyClassOf(0, cheep) == EnemyClass::Water;
        deterministic = deterministic && goomba == Randomizer::PickEnemy(0, recOn.enemyMap, 0x06, key);
        keptUnchanged = keptUnchanged && Randomizer::PickEnemy(0, recOn.enemyMap, 0x2D, key) == 0x2D &&
                        Randomizer::PickEnemy(0, recOn.enemyMap, 0x11, key) == 0x11 &&
                        Randomizer::PickEnemy(0, recOn.enemyMap, 0x0D, key) == 0x0D;
        ++landSeen[goomba];
        ++waterSeen[cheep];
    }
    int landKinds = 0, waterKinds = 0;
    for (int id = 0; id < 64; ++id) {
        landKinds += landSeen[id] > 0;
        waterKinds += waterSeen[id] > 0;
    }
    Check(classesKept && deterministic, "a land enemy becomes a land enemy, a water one a water one, the same every time");
    Check(landKinds == 11 && waterKinds == 3, "over 4000 entries every one of SMB1's 11 land and 3 water enemies turns up");
    Check(keptUnchanged, "Bowser, Lakitu and the Piranha Plant stay themselves");
    Check(Randomizer::EnemyClassOf(1, 0x04) == EnemyClass::Kept && Randomizer::EnemyClassOf(0, 0x04) == EnemyClass::Land,
          "$04: SMB1's standing Koopa shuffles; The Lost Levels' upside-down Piranha does not");

    Randomizer::GameSettings wet = on;
    wet.waterEnemiesAnywhere = true;
    const auto recWet = Randomizer::Generate(0, Randomizer::kSettingsVersion, Randomizer::EncodeSettings(wet), 7);
    int crossed = 0;
    for (uint32_t key = 0; key < 1000; ++key) {
        crossed += Randomizer::EnemyClassOf(0, Randomizer::PickEnemy(0, recWet.enemyMap, 0x06, key)) == EnemyClass::Water;
    }
    Check((recWet.enemyMap[4] & 1) != 0 && crossed > 0, "water enemies anywhere: a Goomba's entry can roll a Cheep-Cheep");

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
                smb1.enemyMap = rec->enemyMap;
            }
        }
        smb1.reportChecks = reportChecks;
        cart->Smb1().SetOptions(smb1);
        Games::SMBLL::Game::Options smbll;
        if (save->Mode() == SaveMode::Randomizer && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 1)) {
                smbll.levelMap = rec->levelMap;
                smbll.enemyMap = rec->enemyMap;
                if (const auto st = rec->DecodedSettings(); st && rec->settingsVersion >= 2) {
                    smbll.worldsPlayed = static_cast<int8_t>(st->lostLevelsWorlds);
                }
            }
        }
        smbll.reportChecks = reportChecks;
        cart->Smbll().SetOptions(smbll);
        Games::SMB2U::Game::Options smb2;
        if (save->Mode() == SaveMode::Randomizer && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 2)) {
                smb2.levelMap = rec->levelMap;
                smb2.enemyMap = rec->enemyMap;
            }
        }
        smb2.reportChecks = reportChecks;
        cart->Smb2u().SetOptions(smb2);
        Games::SMB3::Game::Options smb3;
        if (save->Mode() == SaveMode::Randomizer && bus.Read8(0x701FF2) == 0) {
            if (const Randomizer::Record* rec = save->Records().Find(bus.Read8(0x70000E) & 3, 3)) {
                smb3.levelMap = rec->levelMap;
                smb3.enemyMap = rec->enemyMap;
            }
        }
        smb3.reportChecks = reportChecks;
        smb3.toadHouseAllChests = toadHouseAllChests;
        cart->Smb3().SetOptions(smb3);
        cart->Smb2u().SetDebugFrameHook([this](bool after) {
            if (after) ++smb2LevelFrames;
        });
        cart->Smb3().SetDebugFrameHook([this](bool after) {
            if (after) ++smb3LevelFrames;
        });
        cart->RunFrame();
        TakeChecks();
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
    // The check catalogue, as UI::ServiceShellRequests takes it: every
    // game's checks this frame, and the catalogue's into file A's store.
    void TakeChecks() {
        for (auto list : {cart->Smb1().TakeChecks(), cart->Smbll().TakeChecks(), cart->Smb2u().TakeChecks(),
                          cart->Smb3().TakeChecks()}) {
            for (uint32_t id : list) {
                checks.push_back(id);
                if (Randomizer::IsLocation(id)) save->Records().MarkChecked(bus.Read8(0x70000E) & 3, id);
            }
        }
    }
    bool reportChecks = false;
    bool toadHouseAllChests = false;
    std::vector<uint32_t> checks;
    int lastErased = -1;
    int smb2LevelFrames = 0;
    int smb3LevelFrames = 0;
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
        if (EnterSmb1OneOne(r, rec, FreshDir("smas_randomizer_check_smb2u_in_smb1_hurt"))) {
            for (int f = 0; f < 20; ++f) r.Frame(0);
            Check(r.cart->Smb1().DebugSpawnGuest(2, 0x01, marioX(r) + 72, kCellY), "an SMB2 Shy Guy spawned beside Mario");
            for (int f = 0; f < 400 && !died; ++f) {
                r.Frame(0);
                drawn = drawn || !r.ppu.GuestObjs().empty();
                if (f == 30) r.Shot("smb2u_shyguy_in_smb1");
                died = Wram(r, 0x000F) != 0x08;
            }
        }
        Check(drawn && died, "it is drawn, walks into small Mario, and SMB1 hurts him");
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
    bool listOk = true, anyChanged = false, drawn = false;
    int taggedFrames = 0;
    for (uint64_t seed = 1; seed <= 6 && !drawn; ++seed) {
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
    Check(drawn, "within six seeds, a guest in 1-1 draws differently from its bank than from VRAM");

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
    std::error_code ec;
    fs::remove_all(dir, ec);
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

void CheckCatalogue() {
    std::printf("\n-- the check catalogue (AP0) --\n");
    std::set<uint32_t> ids;
    bool named = true, unique = true;
    size_t counts[4] = {};
    for (uint8_t g = 0; g < 4; ++g) {
        for (const Randomizer::Location& l : Randomizer::Locations(g)) {
            unique = ids.insert(l.id).second && unique;
            named = named && !l.name.empty() && Randomizer::LocationGame(l.id) == g && Randomizer::IsLocation(l.id);
            ++counts[g];
        }
    }
    char what[200];
    std::snprintf(what, sizeof what,
                  "SMB1 %zu, The Lost Levels %zu, SMB2U %zu, SMB3 %zu locations (want 32, 52, 20, 91 + 66 + 15)",
                  counts[0], counts[1], counts[2], counts[3]);
    Check(counts[0] == 32 && counts[1] == 52 && counts[2] == 20 && counts[3] == 91 + 66 + 15, what);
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

// One visit to world 1's first Toad house ($040C). `allChests`: the
// Archipelago-mode house. Returns the checks it reported; `exited` says
// whether the house let the player go, and `items` how many reserve slots
// it filled.
struct ToadVisit {
    bool entered = false, exited = false, stayedBetween = true, boxClosed = true, refusedWhileOut = true;
    bool refusedReopen = true;
    int items = 0;
    std::vector<uint32_t> checks;
};

ToadVisit VisitToadHouse(bool allChests, const std::vector<int>& order, const std::string& shot) {
    namespace Ram = Games::SMB3::Ram;
    ToadVisit v;
    Rig r;
    const fs::path dir = FreshDir("smas_randomizer_check_smb3_toad");
    if (!r.Boot(dir)) return v;
    r.save->SwitchMode(r.bus, SaveMode::Archipelago);
    r.reportChecks = true;
    r.toadHouseAllChests = allChests;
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
        for (int f = 0; f < 900 && !done; ++f) {
            r.Frame(0);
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
}

} // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--shots" && i + 1 < argc) g_shotDir = argv[++i];
        if (arg == "--only" && i + 1 < argc) g_only = argv[++i];
    }
    CheckSeeds();
    CheckStore();
    CheckLevelGenerator();
    CheckEnemyShuffle();
    CheckGuGfxPpu();
    const Blank blank = LoadBlank();
    if (!blank.ok) {
        Check(false, "load SMAS_PremadeSaveFileData (import the ROM first)");
    } else if (g_only == "toad") {
        CheckSmb3ToadHouse();
    } else if (g_only == "bros") {
        CheckCatalogue();
        CheckSmb3MapSprites();
    } else {
        CheckCatalogue();
        CheckSaveModes(blank);
        CheckGameSelect();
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
        CheckSmb3Guests();
        CheckSmb3ToadHouse();
        CheckSmb3MapSprites();
    }
    std::printf("\nRANDOMIZER CHECK: %s (%d failure%s)\n", g_failures ? "FAIL" : "PASS", g_failures,
                g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
