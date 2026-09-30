#include "Randomizer/ArchipelagoRecords.h"

#include "Randomizer/Catalog.h"
#include "Randomizer/Generator.h"

namespace Randomizer {

namespace {

constexpr const char* kGameNames[kGameCount] = {"SMB1", "The Lost Levels", "SMB2", "SMB3"};

} // namespace

GameSettings ArchipelagoSettings(const ArchipelagoGame& game) {
    GameSettings s;
    s.levels = static_cast<LevelShuffle>(game.levelShuffle);
    s.matchThemes = game.matchThemes;
    s.enemies = static_cast<EnemyShuffle>(game.enemyShuffle);
    s.waterEnemiesAnywhere = game.waterEnemiesAnywhere;
    s.randomCharacter = game.randomCharacter;
    s.anyCast = false; // §10.0: characters stay in their own games
    s.lostLevelsWorlds = static_cast<LostLevelsWorlds>(game.lostLevelsWorlds);
    s.playAs = 0;      // likewise: no "always play as" in Archipelago mode
    s.logicEnhancements = game.logicEnhancements;
    return s;
}

bool ValidLevelMap(uint8_t game, const GameSettings& settings, const std::vector<uint16_t>& map, std::string& why) {
    if (map.empty()) {
        return true;
    }
    const auto levels = Levels(game);
    if (settings.levels != LevelShuffle::WithinWorld && settings.levels != LevelShuffle::AnyWorld) {
        why = "a level map for a game whose level shuffle is off";
        return false;
    }
    if (map.size() != levels.size()) {
        why = "the level map has " + std::to_string(map.size()) + " entries, the game " + std::to_string(levels.size());
        return false;
    }
    std::vector<bool> seen(levels.size(), false);
    for (size_t slot = 0; slot < map.size(); ++slot) {
        const uint16_t content = map[slot];
        if (content >= levels.size() || seen[content]) {
            why = "level " + std::to_string(content) + " is out of range or dealt twice";
            return false;
        }
        seen[content] = true;
        const LevelEntry& s = levels[slot];
        const LevelEntry& c = levels[content];
        const int group = ShuffleGroup(game, settings, s);
        if (group < 0 && content != slot) {
            why = "slot " + std::to_string(slot) + " is in a world the run never plays, and was moved";
            return false;
        }
        if (s.kind != c.kind || ShuffleGroup(game, settings, c) != group) {
            why = "slot " + std::to_string(slot) + " was dealt level " + std::to_string(content) + " of another kind or pool";
            return false;
        }
        if (settings.levels == LevelShuffle::WithinWorld && s.world != c.world) {
            why = "slot " + std::to_string(slot) + " was dealt a level of another world";
            return false;
        }
    }
    return true;
}

std::vector<Record> RecordsFromArchipelago(const ArchipelagoRun& run, std::string& error) {
    if (run.format != 1) {
        error = "slot_data format " + std::to_string(run.format) + " is not one this version reads (1)";
        return {};
    }
    uint8_t games = 0;
    GameSettings settings[kGameCount];
    for (uint8_t g = 0; g < kGameCount; ++g) {
        const ArchipelagoGame& game = run.games[g];
        if (!game.present) continue;
        settings[g] = ArchipelagoSettings(game);
        if (settings[g].levels == LevelShuffle::OtherGames || settings[g].enemies == EnemyShuffle::AllGames ||
            !SettingsAvailable(g, settings[g])) {
            error = std::string("this version cannot do those options for ") + kGameNames[g];
            return {};
        }
        std::string why;
        if (game.hasLevelMap && !ValidLevelMap(g, settings[g], game.levelMap, why)) {
            error = std::string(kGameNames[g]) + "'s level map: " + why;
            return {};
        }
        games = static_cast<uint8_t>(games | (1u << g));
    }
    if (games == 0) {
        error = "slot_data names no games";
        return {};
    }
    std::vector<Record> records = GenerateRun(EncodeRunSettings(games, settings), run.seed);
    for (Record& r : records) {
        const ArchipelagoGame& game = run.games[r.game];
        if (game.hasLevelMap) {
            // The characters were dealt per slot from the slot's content's own
            // game, which a same-game map never changes, so they stand.
            r.levelMap = game.levelMap;
        }
    }
    return records;
}

} // namespace Randomizer
