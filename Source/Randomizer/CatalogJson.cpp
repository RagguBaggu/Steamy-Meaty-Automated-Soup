#include "Randomizer/CatalogJson.h"

#include <cstdio>
#include <iterator>

#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Items.h"
#include "Randomizer/Settings.h"

namespace Randomizer {

namespace {

const char* const kGameKeys[kGameCount] = {"SMB1", "SMBLL", "SMB2U", "SMB3"};
const char* const kGameNames[kGameCount] = {"Super Mario Bros.", "Super Mario Bros.: The Lost Levels",
                                            "Super Mario Bros. 2", "Super Mario Bros. 3"};

const char* ThemeName(Theme t) {
    switch (t) {
        case Theme::Overworld: return "overworld";
        case Theme::Underground: return "underground";
        case Theme::Underwater: return "underwater";
        case Theme::Athletic: return "athletic";
        case Theme::Castle: return "castle";
    }
    return "?";
}

const char* KindName(LevelKind k) {
    switch (k) {
        case LevelKind::Normal: return "normal";
        case LevelKind::MidBoss: return "mid_boss";
        case LevelKind::WorldBoss: return "world_boss";
    }
    return "?";
}

const char* CheckKindName(CheckKind k) {
    switch (k) {
        case CheckKind::LevelClear: return "level_clear";
        case CheckKind::ToadHouseChest: return "toad_house_chest";
        case CheckKind::MapSprite: return "map_sprite";
        case CheckKind::WhiteToadHouse: return "white_toad_house";
        case CheckKind::Coin: return "coin";
        case CheckKind::Block: return "block";
        case CheckKind::Grass: return "grass";
        case CheckKind::Mushroom: return "mushroom";
    }
    return "?";
}

// Names are the catalogue's own (ASCII, with apostrophes): only a quote or
// a backslash would need escaping, and both are escaped anyway.
std::string Quoted(const std::string& text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string Hex(uint32_t value, int digits) {
    char text[16];
    std::snprintf(text, sizeof text, "\"0x%0*X\"", digits, value);
    return text;
}

// A location's key fields: place and sub, or for a pickup the level it is
// in (its level-clear location; SMB3's world rooms give their world
// instead), whether it is outside that level's main area, and the tile.
std::string PlaceFields(uint32_t id) {
    const Pickup* p = FindPickup(id);
    if (p == nullptr) {
        return ", \"place\": " + Hex(LocationPlace(id), 4) + ", \"sub\": " + std::to_string(LocationSub(id));
    }
    const uint32_t clear = PickupLevelClear(*p);
    const std::string where = clear != 0 ? ", \"in_level\": " + std::to_string(clear)
                                         : ", \"in_world\": " + std::to_string((p->level & 0x07) + 1);
    return where + ", \"bonus\": " + (p->bonus ? "true" : "false") + ", \"tile\": " + Hex(p->tile, 2);
}

} // namespace

std::string CatalogJson() {
    std::string j = "{\n  \"format\": " + std::to_string(kCatalogJsonFormat) + ",\n  \"games\": [\n";
    for (uint8_t g = 0; g < kGameCount; ++g) {
        j += "    {\n      \"game\": " + std::to_string(g) + ",\n      \"key\": " + Quoted(kGameKeys[g]) +
             ",\n      \"name\": " + Quoted(kGameNames[g]) + ",\n";

        // The level catalogue: the shuffle's slots, in levelMap order.
        j += "      \"levels\": [";
        const auto levels = Levels(g);
        for (size_t i = 0; i < levels.size(); ++i) {
            const LevelEntry& e = levels[i];
            const uint32_t clear = g == 3 ? Smb3LevelClearLocation(e.id) : LevelClearLocation(g, e.world, e.level);
            j += std::string(i == 0 ? "\n" : ",\n") + "        {\"index\": " + std::to_string(i) +
                 ", \"world\": " + std::to_string(e.world) + ", \"level\": " + std::to_string(e.level) +
                 ", \"theme\": " + Quoted(ThemeName(e.theme)) + ", \"kind\": " + Quoted(KindName(e.kind)) +
                 (g == 3 ? ", \"panel\": " + Hex(e.id, 4) : std::string()) + ", \"clear\": " + std::to_string(clear) +
                 ", \"name\": " + Quoted(LocationName(clear)) + "}";
        }
        j += levels.empty() ? "],\n" : "\n      ],\n";

        // Every check location.
        j += "      \"locations\": [";
        const auto& locations = Locations(g);
        for (size_t i = 0; i < locations.size(); ++i) {
            const Location& l = locations[i];
            j += std::string(i == 0 ? "\n" : ",\n") + "        {\"id\": " + std::to_string(l.id) + ", \"hex\": " +
                 Hex(l.id, 8) + ", \"kind\": " + Quoted(CheckKindName(LocationKind(l.id))) +
                 PlaceFields(l.id) + ", \"name\": " + Quoted(l.name) + "}";
        }
        j += locations.empty() ? "],\n" : "\n      ],\n";

        // Every item the slot can receive (Randomizer/Items.h): count is how
        // many the pool holds (a progressive item's tiers; 0 for filler, as
        // many as needed), class Archipelago's classification.
        static const char* const kItemKinds[] = {"?", "world_unlock", "level_unlock", "progressive_power_up", "suit",
                                                 "progressive_starman", "extra_heart", "inventory_item", "one_up",
                                                 "map_key", "coins", "character"};
        static const char* const kClasses[] = {"filler", "progression", "useful"};
        j += "      \"items\": [";
        const auto& items = Items(g);
        for (size_t i = 0; i < items.size(); ++i) {
            const Item& it = items[i];
            const auto kind = static_cast<size_t>(ItemKindOf(it.id));
            j += std::string(i == 0 ? "\n" : ",\n") + "        {\"id\": " + std::to_string(it.id) + ", \"hex\": " +
                 Hex(it.id, 8) + ", \"kind\": " + Quoted(kind < std::size(kItemKinds) ? kItemKinds[kind] : "?") +
                 ", \"arg\": " + std::to_string(ItemArg(it.id)) + ", \"count\": " + std::to_string(it.count) +
                 ", \"class\": " + Quoted(kClasses[static_cast<size_t>(it.classification)]) + ", \"name\": " +
                 Quoted(it.name) + "}";
        }
        j += items.empty() ? "],\n" : "\n      ],\n";

        // The enemy shuffle's classes by sprite ID (pool version 1).
        std::string land, water;
        for (int id = 0; id < 0x100; ++id) {
            const EnemyClass c = EnemyClassOf(g, static_cast<uint8_t>(id));
            std::string& list = c == EnemyClass::Land ? land : water;
            if (c == EnemyClass::Kept) continue;
            list += (list.empty() ? "" : ", ") + Hex(static_cast<uint32_t>(id), 2);
        }
        std::string progression;
        for (uint8_t id : ProgressionEnemies(g)) {
            progression += (progression.empty() ? "" : ", ") + Hex(id, 2);
        }
        // And the kinds records have been made with since (pool version 2).
        std::string kinds;
        for (EnemyKind k : {EnemyKind::Ground, EnemyKind::Tall, EnemyKind::Flier, EnemyKind::Swimmer,
                            EnemyKind::Stationary}) {
            std::string list;
            for (int id = 0; id < 0x100; ++id) {
                if (EnemyKindOf(g, static_cast<uint8_t>(id)) != k) continue;
                list += (list.empty() ? "" : ", ") + Hex(static_cast<uint32_t>(id), 2);
            }
            kinds += std::string(kinds.empty() ? "" : ", ") + Quoted(EnemyKindName(k)) + ": [" + list + "]";
        }
        // The entries a level needs: dealt only a brick-breaking shell
        // (ShellEntries, from this game's shells or a guest game's), or kept
        // as themselves (KeptEntries).
        std::string shells, shellEntries, keptEntries;
        for (uint8_t id : ShellEnemies(g)) {
            shells += (shells.empty() ? "" : ", ") + Hex(id, 2);
        }
        for (const ShellEntry& e : ShellEntries()) {
            if (e.game != g) continue;
            shellEntries += std::string(shellEntries.empty() ? "" : ", ") + "{\"list\": " + Hex(e.list, 6) +
                            ", \"offset\": " + Hex(e.offset, 2) + ", \"id\": " + Hex(e.id, 2) + "}";
        }
        for (const KeptEntry& e : KeptEntries()) {
            if (e.game != g) continue;
            keptEntries += std::string(keptEntries.empty() ? "" : ", ") + "{\"list\": " + Hex(e.list, 6) +
                           ", \"id\": " + Hex(e.id, 2) + "}";
        }
        j += "      \"enemies\": {\"land\": [" + land + "], \"water\": [" + water + "], \"progression\": [" +
             progression + "], \"kinds\": {" + kinds + "}, \"shells\": [" + shells + "], \"shell_entries\": [" +
             shellEntries + "], \"kept_entries\": [" + keptEntries + "]}\n";
        j += std::string("    }") + (g + 1 < kGameCount ? ",\n" : "\n");
    }
    j += "  ]\n}\n";
    return j;
}

} // namespace Randomizer
