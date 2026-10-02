#include "Randomizer/Generator.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Inventory.h"

#include <algorithm>

#include "Randomizer/Catalog.h"
#include "Randomizer/Characters.h"
#include "Randomizer/Rng.h"

namespace Randomizer {

uint64_t StreamSeed(uint16_t generatorVersion, uint8_t game, uint8_t settingsVersion,
                    const std::vector<uint8_t>& settings, uint64_t seed) {
    const uint8_t head[4] = {static_cast<uint8_t>(generatorVersion), static_cast<uint8_t>(generatorVersion >> 8), game,
                             settingsVersion};
    uint64_t h = HashBytes(head, sizeof(head));
    h = HashBytes(settings.data(), settings.size(), h);
    return HashU64(seed, h);
}

uint16_t GameStreamVersion(uint8_t game) {
    switch (game) {
        case 0: return 3; // SMB1's stream moved to 3 with The Lost Levels', before this existed
        case 1: return 3;
        case 2: return 4;
        case 3: return 5;
        default: return 1;
    }
}

Record Generate(uint8_t game, uint8_t settingsVersion, const std::vector<uint8_t>& settings, uint64_t seed) {
    if (settingsVersion == kRunSettingsVersion) {
        for (Record& r : GenerateRun(settings, seed)) {
            if (r.game == game) return r;
        }
        Record none;
        none.game = game;
        none.generatorVersion = kGeneratorVersion;
        none.settingsVersion = settingsVersion;
        none.settings = settings;
        none.seed = seed;
        return none;
    }
    Record r;
    r.game = game;
    r.generatorVersion = kGeneratorVersion;
    r.settingsVersion = settingsVersion;
    r.settings = settings;
    r.seed = seed;

    // Every shuffle draws from this, in a fixed order: levels, then (R3)
    // enemies, then (R4) characters.
    Rng rng(StreamSeed(GameStreamVersion(game), game, settingsVersion, settings, seed));
    GameSettings s;
    if (DecodeSettings(settingsVersion, settings, s)) {
        r.levelMap = ShuffleLevels(game, s, rng);
        // The enemy shuffle (R3): a seed of its own, drawn after the levels,
        // so a record with enemies off is exactly what it was before this
        // existed. Each sprite-list entry's enemy is picked from it at spawn
        // (Catalog.h, PickEnemy).
        if (s.enemies != EnemyShuffle::Off && EnemyShuffleAvailable(game)) {
            const uint64_t enemySeed = rng.Next();
            uint16_t flags = s.waterEnemiesAnywhere ? kEnemyFlagWaterAnywhere : 0x0000;
            if (s.enemies == EnemyShuffle::AllGames) {
                // R5: and which games' enemies can be guests, as of this build.
                flags = static_cast<uint16_t>(flags | kEnemyFlagAllGames |
                                              (GuestEnemyGames() << kEnemyFlagGuestShift));
            }
            r.enemyMap = {static_cast<uint16_t>(enemySeed), static_cast<uint16_t>(enemySeed >> 16),
                          static_cast<uint16_t>(enemySeed >> 32), static_cast<uint16_t>(enemySeed >> 48), flags,
                          kEnemyPoolVersion};
        }
    }
    return r;
}

std::vector<uint16_t> ShuffleLevels(uint8_t game, const GameSettings& settings, Rng& rng) {
    const LevelShuffle mode = settings.levels;
    const std::span<const LevelEntry> levels = Levels(game);
    if (levels.empty() || (mode != LevelShuffle::WithinWorld && mode != LevelShuffle::AnyWorld)) {
        return {};
    }
    std::vector<uint16_t> map(levels.size());
    for (size_t i = 0; i < map.size(); ++i) {
        map[i] = static_cast<uint16_t>(i);
    }
    // One pool at a time: its slots, in catalogue order, get its contents in
    // shuffled order. Each kind (Catalog.h) is a pool of its own; a pool of
    // one or none draws nothing, so a game without mid-bosses shuffles as it
    // did before they existed.
    auto shufflePool = [&](auto&& inPool) {
        std::vector<uint16_t> slots;
        for (size_t i = 0; i < levels.size(); ++i) {
            if (inPool(levels[i])) {
                slots.push_back(static_cast<uint16_t>(i));
            }
        }
        std::vector<uint16_t> contents = slots;
        rng.Shuffle(contents);
        for (size_t k = 0; k < slots.size(); ++k) {
            map[slots[k]] = contents[k];
        }
    };
    if (mode == LevelShuffle::WithinWorld) {
        uint8_t worlds = 0;
        for (const LevelEntry& e : levels) {
            worlds = static_cast<uint8_t>(std::max<int>(worlds, e.world + 1));
        }
        for (uint8_t w = 0; w < worlds; ++w) {
            // A world the run never plays (group -1) stays as it is.
            for (LevelKind kind : {LevelKind::Normal, LevelKind::MidBoss, LevelKind::WorldBoss}) {
                shufflePool([&, w, kind](const LevelEntry& e) {
                    return e.world == w && ShuffleGroup(game, settings, e) >= 0 && e.kind == kind;
                });
            }
        }
    } else {
        // Group by group, in order; bosses and the rest apart within each.
        int groups = 0;
        for (const LevelEntry& e : levels) {
            groups = std::max(groups, ShuffleGroup(game, settings, e) + 1);
        }
        for (int g = 0; g < groups; ++g) {
            for (LevelKind kind : {LevelKind::Normal, LevelKind::MidBoss, LevelKind::WorldBoss}) {
                shufflePool([&, kind](const LevelEntry& e) { return ShuffleGroup(game, settings, e) == g && e.kind == kind; });
            }
        }
    }
    return map;
}

namespace {

// The Mario randomizer (R4 unit 6): each record's slots get a character of
// their content's own game -- its own, or another game's for a level from
// another game -- from a stream of their own, drawn last, so a run without
// it is exactly what it was before characters existed.
void DealCharacters(std::vector<Record>& run, const std::vector<uint8_t>& runSettings, uint64_t seed) {
    Rng rng(StreamSeed(kGeneratorVersion, 0xF1, kRunSettingsVersion, runSettings, seed));
    for (Record& r : run) {
        GameSettings s;
        if (!DecodeSettingsForGame(kRunSettingsVersion, runSettings, r.game, s) || !s.randomCharacter) continue;
        const size_t count = Levels(r.game).size();
        r.characterMap.resize(count);
        for (size_t i = 0; i < count; ++i) {
            const uint16_t entry = i < r.levelMap.size() ? r.levelMap[i] : static_cast<uint16_t>(i);
            const uint8_t content = IsForeignContent(entry) ? ForeignContentGame(entry) : r.game;
            if (s.anyCast) {
                // Every game's cast (R6.4): another game's pick is a guest player.
                r.characterMap[i] = static_cast<uint8_t>(rng.Below(kCharacterCount));
                continue;
            }
            const std::span<const Character> cast = CharactersOf(content);
            r.characterMap[i] = static_cast<uint8_t>(cast[static_cast<size_t>(rng.Below(static_cast<uint32_t>(cast.size())))]);
        }
    }
}

} // namespace

namespace {

// SMB3's Toad house chests in a multi-game seed (version 12): each chest of
// each house, by the settings' share, holds one of the run's other games' box
// items (Inventory.h) -- drawn from a stream of its own, last, so a run
// without them is exactly what it was.
void DealChests(std::vector<Record>& run, const std::vector<uint8_t>& runSettings, uint64_t seed) {
    GameSettings smb3;
    if (!DecodeSettingsForGame(kRunSettingsVersion, runSettings, 3, smb3) || ChestShare(smb3) == 0) return;
    const uint8_t games = RunGames(kRunSettingsVersion, runSettings);
    std::vector<uint16_t> kinds;
    for (uint16_t kind : InventoryKinds()) {
        const uint8_t g = InventoryKindGame(kind);
        if (g != 3 && (games & (1u << g))) kinds.push_back(kind);
    }
    auto it = std::find_if(run.begin(), run.end(), [](const Record& r) { return r.game == 3; });
    if (kinds.empty() || it == run.end()) return;
    static constexpr int kQuarters[4] = {0, 1, 2, 4};
    const int share = kQuarters[ChestShare(smb3)];
    Rng rng(StreamSeed(kGeneratorVersion, 0xF2, kRunSettingsVersion, runSettings, seed));
    it->chestMap.assign(Smb3ToadHouses().size() * 3, 0);
    for (uint16_t& chest : it->chestMap) {
        const bool taken = static_cast<int>(rng.Below(4)) < share;
        const uint16_t kind = kinds[rng.Below(static_cast<uint32_t>(kinds.size()))];
        if (taken) chest = kind;
    }
}

} // namespace

void DealRunCharacters(std::vector<Record>& run, const std::vector<uint8_t>& runSettings, uint64_t seed) {
    for (Record& r : run) r.characterMap.clear();
    DealCharacters(run, runSettings, seed);
}

std::vector<Record> GenerateRun(const std::vector<uint8_t>& runSettings, uint64_t seed) {
    std::vector<Record> run;
    const uint8_t games = RunGames(kRunSettingsVersion, runSettings);
    GameSettings settings[kGameCount];
    for (uint8_t g = 0; g < kGameCount; ++g) {
        if (!(games & (1u << g)) || !DecodeSettingsForGame(kRunSettingsVersion, runSettings, g, settings[g])) continue;
        // The game's own shuffles, from its version 2 settings alone.
        Record r = Generate(g, 2, EncodeSettings(settings[g]), seed);
        r.settingsVersion = kRunSettingsVersion;
        r.settings = runSettings;
        run.push_back(std::move(r));
    }
    // Levels from other games: one pool over every game that chose it.
    struct Slot {
        size_t record;
        uint8_t game;
        uint16_t index;
    };
    std::vector<Slot> slots;
    bool themes = true;
    for (size_t k = 0; k < run.size(); ++k) {
        const uint8_t g = run[k].game;
        if (settings[g].levels != LevelShuffle::OtherGames) continue;
        themes = themes && settings[g].matchThemes;
        const auto levels = Levels(g);
        run[k].levelMap.resize(levels.size());
        for (uint16_t i = 0; i < levels.size(); ++i) {
            run[k].levelMap[i] = i;
            if (ShuffleGroup(g, settings[g], levels[i]) >= 0) slots.push_back({k, g, i});
        }
    }
    if (slots.empty()) {
        DealCharacters(run, runSettings, seed);
        DealChests(run, runSettings, seed);
        return run;
    }
    Rng rng(StreamSeed(kGeneratorVersion, 0xF0, kRunSettingsVersion, runSettings, seed));
    auto entryOf = [](const Slot& s) { return Levels(s.game)[s.index]; };
    auto poolKey = [&](const Slot& s) {
        const LevelEntry e = entryOf(s);
        return static_cast<int>(e.kind) * 64 + (themes ? static_cast<int>(e.theme) : 0);
    };
    std::vector<int> keys;
    for (const Slot& s : slots) {
        if (std::find(keys.begin(), keys.end(), poolKey(s)) == keys.end()) keys.push_back(poolKey(s));
    }
    std::sort(keys.begin(), keys.end());
    for (int key : keys) {
        std::vector<Slot> pool;
        for (const Slot& s : slots) {
            if (poolKey(s) == key) pool.push_back(s);
        }
        std::vector<Slot> contents = pool;
        rng.Shuffle(contents);
        for (size_t k = 0; k < pool.size(); ++k) {
            const Slot& slot = pool[k];
            const Slot& content = contents[k];
            run[slot.record].levelMap[slot.index] =
                content.game == slot.game ? content.index : ForeignContent(content.game, content.index);
        }
    }
    DealCharacters(run, runSettings, seed);
    DealChests(run, runSettings, seed);
    return run;
}

} // namespace Randomizer
