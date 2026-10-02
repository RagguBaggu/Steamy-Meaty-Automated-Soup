#include "Randomizer/Seeds.h"

#include "Randomizer/Catalog.h"

namespace Randomizer {

SlotPlan PlanSeed(const Store& store, int file, uint8_t games, bool multi, uint8_t played) {
    SlotPlan plan;
    const uint8_t existing = store.MultiGames(file);
    if (multi && existing != 0) {
        plan.multiExists = true;
        return plan;
    }
    for (int g = 0; g < kGameCount; ++g) {
        if (!(games & (1u << g))) continue;
        if (store.Find(file, g) || (played & (1u << g))) plan.overwrites = static_cast<uint8_t>(plan.overwrites | (1u << g));
        // A game of the slot's multi-game seed takes the whole seed with it.
        if (existing & (1u << g)) plan.alsoErases = static_cast<uint8_t>(plan.alsoErases | (existing & ~games));
    }
    return plan;
}

uint8_t ErasedWith(const Store& store, int file, int game) {
    const uint8_t multi = store.MultiGames(file);
    return (multi & (1u << game)) ? multi : static_cast<uint8_t>(1u << game);
}

std::vector<uint8_t> SeedSettings(uint8_t games, bool multi, const GameSettings& options, uint8_t brickBounce,
                                  uint8_t chestShare, bool countedBox) {
    GameSettings settings[kGameCount];
    for (int g = 0; g < kGameCount; ++g) {
        GameSettings s = options;
        const uint8_t game = static_cast<uint8_t>(g);
        if (!LevelShuffleAvailable(game, s.levels) || (s.levels == LevelShuffle::OtherGames && !multi)) {
            s.levels = LevelShuffle::Off;
        }
        if (s.levels != LevelShuffle::OtherGames) s.matchThemes = false;
        GameSettings probe;
        probe.enemies = s.enemies;
        if (!SettingsAvailable(game, probe)) s.enemies = EnemyShuffle::Off;
        if (s.enemies == EnemyShuffle::Off || g == 2) s.waterEnemiesAnywhere = false;
        if (g != 1) s.lostLevelsWorlds = LostLevelsWorlds::OneToEight;
        s.logicEnhancements = (brickBounce & (1u << g)) && g <= 1 ? 0x01 : 0x00;
        if (g == 3 && multi && (games & 0x08) && (games & 0x07)) {
            s.logicEnhancements = static_cast<uint8_t>(s.logicEnhancements | ((chestShare & 0x03) << kChestShareShift));
        } else if (g == 3 && (games & 0x08) && countedBox) {
            s.logicEnhancements = static_cast<uint8_t>(s.logicEnhancements | kCountedBoxBit);
        }
        settings[g] = s;
    }
    return EncodeRunSettings(games, settings);
}

} // namespace Randomizer
