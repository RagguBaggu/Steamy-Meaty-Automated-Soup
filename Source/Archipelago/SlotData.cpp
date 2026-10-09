#include "Archipelago/SlotData.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <exception>
#include <initializer_list>
#include <stdexcept>

namespace Archipelago {

namespace {

using json = nlohmann::json;

// `key`'s string value as its index in `names`; `fallback` when absent.
bool Choice(const json& o, const char* key, std::initializer_list<const char*> names, uint8_t fallback, uint8_t& out,
            std::string& error) {
    const auto it = o.find(key);
    if (it == o.end()) {
        out = fallback;
        return true;
    }
    if (it->is_string()) {
        uint8_t i = 0;
        for (const char* name : names) {
            if (*it == name) {
                out = i;
                return true;
            }
            ++i;
        }
    }
    error = std::string("\"") + key + "\" is " + it->dump() + ", which this version does not know";
    return false;
}

bool Flag(const json& o, const char* key, bool& out, std::string& error) {
    const auto it = o.find(key);
    if (it == o.end()) {
        out = false;
        return true;
    }
    if (!it->is_boolean()) {
        error = std::string("\"") + key + "\" is not true or false";
        return false;
    }
    out = it->get<bool>();
    return true;
}

} // namespace

bool ParseSlotData(const std::string& text, Randomizer::ArchipelagoRun& out, std::string& error) {
    out = {};
    const json data = json::parse(text, nullptr, false);
    if (!data.is_object()) {
        error = "slot_data is not a JSON object";
        return false;
    }
    out.format = data.value("format", 0);
    if (out.format != 1) {
        error = "slot_data format " + std::to_string(out.format) + " is not one this version reads (1)";
        return false;
    }
    const auto seed = data.find("seed");
    if (seed == data.end() || !seed->is_string()) {
        error = "slot_data has no seed";
        return false;
    }
    try {
        size_t used = 0;
        const std::string& s = seed->get_ref<const std::string&>();
        out.seed = std::stoull(s, &used, 10);
        if (used != s.size()) throw std::invalid_argument("trailing");
    } catch (const std::exception&) {
        error = "slot_data's seed is not a decimal number";
        return false;
    }
    if (!Choice(data, "access", {"worlds", "levels", "both"}, 0, out.access, error) ||
        !Choice(data, "goal", {"all_games", "any_count", "chosen_games"}, 0, out.goal, error) ||
        !Flag(data, "death_link", out.deathLink, error) || !Flag(data, "character_items", out.characterItems, error)) {
        return false;
    }
    const auto goalCount = data.find("goal_count");
    if (goalCount != data.end()) {
        if (!goalCount->is_number_unsigned() || goalCount->get<uint64_t>() > 4) {
            error = "\"goal_count\" is not a number of games";
            return false;
        }
        out.goalCount = static_cast<uint8_t>(goalCount->get<uint64_t>());
    }
    const auto goalGames = data.find("goal_games");
    if (goalGames != data.end()) {
        if (!goalGames->is_array()) {
            error = "\"goal_games\" is not a list";
            return false;
        }
        for (const json& name : *goalGames) {
            int game = -1;
            for (int g = 0; g < 4; ++g) {
                static constexpr const char* kNames[4] = {"SMB1", "Lost Levels", "SMB2", "SMB3"};
                if (name.is_string() && name == kNames[g]) game = g;
            }
            if (game < 0) {
                error = "\"goal_games\" names " + name.dump() + ", which this version does not know";
                return false;
            }
            out.goalGames = static_cast<uint8_t>(out.goalGames | (1u << game));
        }
    }
    const auto games = data.find("games");
    if (games == data.end() || !games->is_object()) {
        error = "slot_data has no games";
        return false;
    }
    for (int g = 0; g < 4; ++g) {
        const auto it = games->find(std::to_string(g));
        if (it == games->end()) continue;
        if (!it->is_object()) {
            error = "game " + std::to_string(g) + "'s options are not an object";
            return false;
        }
        const json& o = *it;
        Randomizer::ArchipelagoGame& game = out.games[static_cast<size_t>(g)];
        game.present = true;
        if (!Choice(o, "level_shuffle", {"off", "within_world", "any_world", "other_games"}, 0, game.levelShuffle, error) ||
            !Flag(o, "match_themes", game.matchThemes, error) ||
            !Choice(o, "enemy_shuffle", {"off", "own_game", "all_games"}, 0, game.enemyShuffle, error) ||
            !Flag(o, "water_enemies_anywhere", game.waterEnemiesAnywhere, error) ||
            !Flag(o, "random_character", game.randomCharacter, error) ||
            !Choice(o, "lost_levels_worlds", {"1-8", "1-9_then_a-d", "1-d_together"}, 0, game.lostLevelsWorlds, error)) {
            error = "game " + std::to_string(g) + ": " + error;
            return false;
        }
        const auto enhancements = o.find("logic_enhancements");
        if (enhancements != o.end()) {
            if (!enhancements->is_number_unsigned() || enhancements->get<uint64_t>() > 0xFF) {
                error = "game " + std::to_string(g) + ": \"logic_enhancements\" is not a byte";
                return false;
            }
            game.logicEnhancements = static_cast<uint8_t>(enhancements->get<uint64_t>());
        }
        const auto map = o.find("level_map");
        if (map != o.end()) {
            if (!map->is_array()) {
                error = "game " + std::to_string(g) + ": \"level_map\" is not a list";
                return false;
            }
            for (const json& v : *map) {
                if (!v.is_number_unsigned() || v.get<uint64_t>() > 0xFFFF) {
                    error = "game " + std::to_string(g) + ": \"level_map\" holds " + v.dump();
                    return false;
                }
                game.levelMap.push_back(static_cast<uint16_t>(v.get<uint64_t>()));
            }
            game.hasLevelMap = true;
        }
    }
    return true;
}

} // namespace Archipelago
