#include "Randomizer/Generator.h"

#include <algorithm>

#include "Randomizer/Catalog.h"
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

} // namespace Randomizer
