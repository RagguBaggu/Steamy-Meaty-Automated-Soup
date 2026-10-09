#include "Randomizer/ArchipelagoRecords.h"

#include <algorithm>
#include <bit>

#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"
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
        // AP2 2c: with the characters as items nothing is dealt -- the pick
        // at each level's intro plays it (UI/CharacterPicker.h).
        if (run.characterItems) settings[g].randomCharacter = false;
        if (!SettingsAvailable(g, settings[g])) {
            error = std::string("this version cannot do those options for ") + kGameNames[g];
            return {};
        }
        std::string why;
        if (game.hasLevelMap && settings[g].levels != LevelShuffle::OtherGames &&
            !ValidLevelMap(g, settings[g], game.levelMap, why)) {
            error = std::string(kGameNames[g]) + "'s level map: " + why;
            return {};
        }
        games = static_cast<uint8_t>(games | (1u << g));
    }
    if (games == 0) {
        error = "slot_data names no games";
        return {};
    }
    std::string why;
    if (!ValidSharedLevelMaps(run, settings, why)) {
        error = "the levels from other games: " + why;
        return {};
    }
    const std::vector<uint8_t> runSettings = EncodeRunSettings(games, settings);
    std::vector<Record> records = GenerateRun(runSettings, run.seed);
    for (Record& r : records) {
        const ArchipelagoGame& game = run.games[r.game];
        if (game.hasLevelMap) r.levelMap = game.levelMap;
    }
    // Each slot's character is of its content's game: dealt again over the
    // maps as they now stand (the same as GenerateRun's own for a same-game
    // map, which never changes a slot's content's game).
    DealRunCharacters(records, runSettings, run.seed);
    return records;
}

bool ValidSharedLevelMaps(const ArchipelagoRun& run, const GameSettings (&settings)[kGameCount], std::string& why) {
    // The games set to levels from other games share one pool (GenerateRun):
    // every level of theirs the run plays dealt to one of their slots, once,
    // a level only to a slot of its kind (and theme, when all match themes),
    // and a slot the run never plays left holding its own level.
    uint8_t shared = 0, mapped = 0;
    bool themes = true;
    for (uint8_t g = 0; g < kGameCount; ++g) {
        if (!run.games[g].present || settings[g].levels != LevelShuffle::OtherGames) continue;
        shared = static_cast<uint8_t>(shared | (1u << g));
        if (run.games[g].hasLevelMap) mapped = static_cast<uint8_t>(mapped | (1u << g));
        themes = themes && settings[g].matchThemes;
    }
    if (mapped == 0) return true; // the port deals the pool itself
    if (mapped != shared) {
        why = "some of the games sharing the pool have no level map";
        return false;
    }
    std::vector<bool> seen[kGameCount];
    for (uint8_t g = 0; g < kGameCount; ++g) seen[g].assign(Levels(g).size(), false);
    for (uint8_t g = 0; g < kGameCount; ++g) {
        if (!(shared & (1u << g))) continue;
        const auto levels = Levels(g);
        const std::vector<uint16_t>& map = run.games[g].levelMap;
        if (map.size() != levels.size()) {
            why = std::string(kGameNames[g]) + "'s map has " + std::to_string(map.size()) + " entries, the game " +
                  std::to_string(levels.size());
            return false;
        }
        for (size_t slot = 0; slot < map.size(); ++slot) {
            const uint16_t entry = map[slot];
            const uint8_t cg = IsForeignContent(entry) ? ForeignContentGame(entry) : g;
            const uint16_t ci = IsForeignContent(entry) ? ForeignContentIndex(entry) : entry;
            const std::string where = std::string(kGameNames[g]) + " slot " + std::to_string(slot);
            if (cg >= kGameCount || !(shared & (1u << cg)) || (IsForeignContent(entry) && cg == g) ||
                ci >= Levels(cg).size()) {
                why = where + " holds " + std::to_string(entry) + ", no level of the pool";
                return false;
            }
            if (seen[cg][ci]) {
                why = where + ": its level is dealt twice";
                return false;
            }
            seen[cg][ci] = true;
            const LevelEntry& s = levels[slot];
            const LevelEntry& c = Levels(cg)[ci];
            const bool slotPlayed = ShuffleGroup(g, settings[g], s) >= 0;
            if (!slotPlayed) {
                if (cg != g || ci != slot) {
                    why = where + " is in a world the run never plays, and was moved";
                    return false;
                }
                continue;
            }
            if (ShuffleGroup(cg, settings[cg], c) < 0 || s.kind != c.kind || (themes && s.theme != c.theme)) {
                why = where + " was dealt a level of another kind, or one the run never plays";
                return false;
            }
        }
    }
    return true;
}

uint32_t FinalBossLocation(uint8_t game, uint8_t lostLevelsWorlds) {
    if (game == 3) {
        return Smb3LevelClearLocation(0x773C); // Bowser's Castle (Checks.cpp's panel names)
    }
    if (game == 1 && lostLevelsWorlds == 0) {
        return LevelClearLocation(1, 7, 3); // 8-4: the run ends with world 8
    }
    // The last world's boss: SMB1's 8-4, The Lost Levels' D-4, SMB2's 7-2.
    uint32_t last = 0;
    for (const LevelEntry& e : Levels(game)) {
        if (e.Boss()) last = LevelClearLocation(game, e.world, e.level);
    }
    return last;
}

uint8_t GamesBeaten(const ArchipelagoRun& run, const std::vector<uint32_t>& checked) {
    uint8_t beaten = 0;
    for (uint8_t g = 0; g < kGameCount; ++g) {
        if (!run.games[g].present) continue;
        const uint32_t boss = FinalBossLocation(g, run.games[g].lostLevelsWorlds);
        if (std::find(checked.begin(), checked.end(), boss) != checked.end()) beaten = static_cast<uint8_t>(beaten | (1u << g));
    }
    return beaten;
}

GoalNeed GoalNeeds(const ArchipelagoRun& run) {
    uint8_t inRun = 0;
    for (uint8_t g = 0; g < kGameCount; ++g) {
        if (run.games[g].present) inRun = static_cast<uint8_t>(inRun | (1u << g));
    }
    const int games = std::popcount(inRun);
    switch (run.goal) {
        case 1: return {inRun, static_cast<uint8_t>(std::clamp<int>(run.goalCount, 1, games))};
        case 2: {
            // The chosen games in the run; none of them there means all (the APWorld's `or beaten`).
            const uint8_t chosen = static_cast<uint8_t>(run.goalGames & inRun);
            const uint8_t need = chosen != 0 ? chosen : inRun;
            return {need, static_cast<uint8_t>(std::popcount(need))};
        }
        default: return {inRun, static_cast<uint8_t>(games)};
    }
}

bool GoalMet(const ArchipelagoRun& run, const std::vector<uint32_t>& checked) {
    const GoalNeed need = GoalNeeds(run);
    return need.count > 0 && std::popcount(static_cast<uint8_t>(GamesBeaten(run, checked) & need.games)) >= need.count;
}

} // namespace Randomizer
