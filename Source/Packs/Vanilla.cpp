#include "Packs/Vanilla.h"

#include <set>
#include <utility>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"
#include "Games/SMBLL/Constants.h"
#include "Packs/SmbArea.h"

namespace Packs {

namespace {

// The seven level-data tables, per game (Constants.h), and the level-ID
// table's length (SMB1 36 bytes, SMBLL DATA_0EC4A6's 70).
struct Tables {
    uint32_t levelIdRelative, levelIds, spriteRelative, spriteLo, spriteHi, objectRelative, objectLo, objectHi;
    int worlds;
    int levelIdCount;
};

Tables TablesFor(Game game) {
    if (game == Game::Smb1) {
        namespace C = Games::SMB1;
        return {C::kROM_LevelData_LevelIDRelativePtrs, C::kROM_LevelData_LevelIDsAndTileset,
                C::kROM_LevelData_SpriteDataRelativePtrs, C::kROM_LevelData_SpriteDataPtrs_Lo,
                C::kROM_LevelData_SpriteDataPtrs_Hi, C::kROM_LevelData_ObjectDataRelativePtrs,
                C::kROM_LevelData_ObjectDataPtrs_Lo, C::kROM_LevelData_ObjectDataPtrs_Hi, 8,
                static_cast<int>(C::kROM_LevelData_SpriteDataRelativePtrs - C::kROM_LevelData_LevelIDsAndTileset)};
    }
    // SMBLL's level-ID table is 58 bytes (13 worlds of 4 or 5 indices; world
    // D's run starts at 54). The 12 bytes between it and DATA_0EC4EC are
    // another table's, so the gap is not its length.
    namespace C = Games::SMBLL;
    return {C::kROM_LevelData_LevelIDRelativePtrs, C::kROM_LevelData_LevelIDsAndTileset,
            C::kROM_LevelData_SpriteDataRelativePtrs, C::kROM_LevelData_SpriteDataPtrs_Lo,
            C::kROM_LevelData_SpriteDataPtrs_Hi, C::kROM_LevelData_ObjectDataRelativePtrs,
            C::kROM_LevelData_ObjectDataPtrs_Lo, C::kROM_LevelData_ObjectDataPtrs_Hi, 13, 58};
}

// The longest a stream is read before it is taken as unterminated.
constexpr size_t kMaxStream = 0x2000;

std::vector<uint8_t> ReadObjects(const Soup::Bus& bus, uint32_t at) {
    // The two header bytes, then objects until one starts $FD: two bytes, or
    // three for a row-$F one (the SMAS alternate objects, CODE_048E15 /
    // CODE_0E88C0), as the decoder steps them (CODE_03A5CC).
    std::vector<uint8_t> out{bus.Read8(at), bus.Read8(at + 1)};
    for (uint32_t k = 2; k < kMaxStream;) {
        const uint8_t first = bus.Read8(at + k);
        out.push_back(first);
        if (first == 0xFD) return out;
        const uint32_t size = (first & 0x0F) == 0x0F ? 3 : 2;
        for (uint32_t i = 1; i < size; ++i) out.push_back(bus.Read8(at + k + i));
        k += size;
    }
    return {};
}

std::vector<uint8_t> ReadSprites(const Soup::Bus& bus, uint32_t at) {
    // Two-byte entries, three for a $xE sublevel change, until one starts $FF.
    std::vector<uint8_t> out;
    for (uint32_t k = 0; k < kMaxStream;) {
        const uint8_t first = bus.Read8(at + k);
        out.push_back(first);
        if (first == 0xFF) return out;
        const uint32_t size = (first & 0x0F) == 0x0E ? 3 : 2;
        for (uint32_t i = 1; i < size; ++i) out.push_back(bus.Read8(at + k + i));
        k += size;
    }
    return {};
}

} // namespace

int SmbWorlds(Game game) { return TablesFor(game).worlds; }

int SmbLevelIndices(const Soup::Bus& bus, Game game, uint8_t world) {
    const Tables t = TablesFor(game);
    if (world >= t.worlds) return 0;
    const int from = bus.Read8(t.levelIdRelative + world);
    const int to = world + 1 < t.worlds ? bus.Read8(t.levelIdRelative + world + 1) : t.levelIdCount;
    return to - from;
}

uint8_t SmbLevelIdStart(const Soup::Bus& bus, Game game, uint8_t world) {
    return bus.Read8(TablesFor(game).levelIdRelative + world);
}

std::optional<uint8_t> SmbLevelIndexOfShown(const Soup::Bus& bus, Game game, uint8_t world, uint8_t shown) {
    constexpr uint8_t kIntroArea = 0x29; // the pipe intro before x-2 (as Library.cpp's DisplayLevel counts)
    int level = 0;
    for (int i = 0; i < SmbLevelIndices(bus, game, world); ++i) {
        if (SmbEntryArea(bus, game, world, static_cast<uint8_t>(i)) == kIntroArea) continue;
        if (level++ == shown) return static_cast<uint8_t>(i);
    }
    return std::nullopt;
}

uint8_t SmbEntryArea(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex) {
    const Tables t = TablesFor(game);
    const uint8_t y = static_cast<uint8_t>(bus.Read8(t.levelIdRelative + world) + levelIndex);
    return bus.Read8(t.levelIds + y);
}

namespace {

// Area `areaByte`'s object stream and sprite list, as LoadLevelHeader finds
// them in `world`.
std::pair<uint32_t, uint32_t> SmbAreaAddresses(const Soup::Bus& bus, Game game, uint8_t areaByte, uint8_t world) {
    const Tables t = TablesFor(game);
    const uint8_t type = static_cast<uint8_t>((areaByte & 0x60) >> 5);
    uint8_t index = static_cast<uint8_t>(areaByte & 0x1F);
    if (game == Game::Smbll && world >= 0x09 && type == 0x01) {
        // LoadWorldAToDOverworldLevelHack: worlds A-D's ground areas.
        index = index == 0x1F ? 0x09 : index == 0x1E ? 0x1B : static_cast<uint8_t>(index + 0x1D);
    }
    const uint32_t bank = t.spriteLo & 0xFF0000;
    uint8_t y = static_cast<uint8_t>(bus.Read8(t.spriteRelative + type) + index);
    const uint32_t sprites = bank | bus.Read8(t.spriteLo + y) | (bus.Read8(t.spriteHi + y) << 8);
    y = static_cast<uint8_t>(bus.Read8(t.objectRelative + type) + index);
    const uint32_t objects = bank | bus.Read8(t.objectLo + y) | (bus.Read8(t.objectHi + y) << 8);
    return {objects, sprites};
}

} // namespace

uint32_t SmbObjectStreamAddress(const Soup::Bus& bus, Game game, uint8_t areaByte, uint8_t world) {
    return SmbAreaAddresses(bus, game, areaByte, world).first;
}

std::optional<SmbArea> SmbVanillaArea(const Soup::Bus& bus, Game game, uint8_t areaByte, uint8_t world) {
    const auto [objects, sprites] = SmbAreaAddresses(bus, game, areaByte, world);
    SmbArea area;
    area.areaByte = areaByte;
    area.objects = ReadObjects(bus, objects);
    area.sprites = ReadSprites(bus, sprites);
    if (area.objects.empty() || area.sprites.empty()) return std::nullopt;
    return area;
}

std::optional<Level> SmbVanillaLevel(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex,
                                     const std::string& name) {
    Level level;
    level.name = name;
    level.game = game;
    std::vector<uint8_t> todo{SmbEntryArea(bus, game, world, levelIndex)};
    std::set<uint8_t> seen;
    while (!todo.empty()) {
        const uint8_t areaByte = todo.back();
        todo.pop_back();
        if (!seen.insert(areaByte).second) continue;
        std::optional<SmbArea> area = SmbVanillaArea(bus, game, areaByte, world);
        if (!area) return std::nullopt;
        // Every area its $xE entries name. CODE_03C5D3 applies only the ones
        // naming the current world (SMBLL's world 9 takes them all), but an
        // area the level never reaches is only unused, so all are kept, each
        // byte as written (a byte with bit 7 set is the same area, and the
        // pack runtime keys by bits 0-6, so a copy of both is not used).
        for (size_t k = 0; k + 2 < area->sprites.size();) {
            const uint8_t first = area->sprites[k];
            if (first == 0xFF) break;
            if ((first & 0x0F) == 0x0E) {
                todo.push_back(area->sprites[k + 1]);
                k += 3;
            } else {
                k += 2;
            }
        }
        level.smbAreas.push_back(std::move(*area));
    }
    return level;
}

std::optional<Level> SmbVanillaLevelReached(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex,
                                            const std::string& name) {
    Level level;
    level.name = name;
    level.game = game;
    for (const uint8_t areaByte : SmbAreasReached(bus, game, world, levelIndex)) {
        std::optional<SmbArea> area = SmbVanillaArea(bus, game, areaByte, world);
        if (!area) return std::nullopt;
        level.smbAreas.push_back(std::move(*area));
    }
    if (level.smbAreas.empty()) return std::nullopt;
    return level;
}

std::vector<uint8_t> SmbAreasReached(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex) {
    std::vector<uint8_t> reached;
    std::vector<uint8_t> todo{SmbEntryArea(bus, game, world, levelIndex)};
    std::set<uint8_t> seen;
    while (!todo.empty()) {
        const uint8_t areaByte = static_cast<uint8_t>(todo.front() & 0x7F);
        todo.erase(todo.begin());
        if (!seen.insert(areaByte).second) continue;
        const std::optional<SmbArea> area = SmbVanillaArea(bus, game, areaByte, world);
        if (!area) continue;
        reached.push_back(areaByte);
        for (size_t k = 0; k + 2 < area->sprites.size();) {
            const uint8_t first = area->sprites[k];
            if (first == 0xFF) break;
            if ((first & 0x0F) != 0x0E) {
                k += 2;
                continue;
            }
            const uint8_t named = static_cast<uint8_t>(area->sprites[k + 2] >> 5);
            const bool applies = game == Game::Smbll && world == 8 ? true
                                 : game == Game::Smbll && world >= 9 ? named + 9 == world
                                                                     : named == world;
            if (applies) todo.push_back(area->sprites[k + 1]);
            k += 3;
        }
    }
    return reached;
}

size_t Smb3SpriteListLength(const Soup::Bus& bus, uint32_t address) {
    for (size_t k = 1; k < 0x400; k += 3) {
        if (bus.Read8(address + static_cast<uint32_t>(k)) == 0xFF) return k + 1;
    }
    return 0;
}

std::optional<Map> Smb3VanillaMap(const Soup::Bus& bus, uint8_t world, const std::string& name) {
    if (world > 8) return std::nullopt;
    auto rom16 = [&](uint32_t a) { return static_cast<uint16_t>(bus.Read8(a) | (bus.Read8(a + 1) << 8)); };
    auto bank21 = [&](uint32_t pointers, uint32_t index) { return 0x210000u | rom16(pointers + index * 2u); };
    auto cellAt = [](uint8_t screen, uint8_t column, uint8_t y) {
        return MapCell{screen, column, static_cast<uint8_t>(y >> 4)};
    };
    const bool warpZone = world == 8;

    Map map;
    map.name = name;
    map.style.preset = world;
    map.style.levelsWorld = warpZone ? 0 : world;
    map.style.features = PresetFeatures(world);
    map.style.darkScreens = PresetDarkScreens(world);

    // The layout (SMB3_OverworldLayoutDataAndPointers_Ptrs, bank $2A).
    const uint32_t layout = 0x2A0000u | rom16(0x2AE256 + world * 2u);
    int screens = 0;
    while (screens < Map::kMaxScreens && bus.Read8(layout + static_cast<uint32_t>(screens) * Map::kScreenBytes) != 0xFF) {
        ++screens;
    }
    if (screens == 0 || bus.Read8(layout + static_cast<uint32_t>(screens) * Map::kScreenBytes) != 0xFF) return std::nullopt;
    map.screens = static_cast<uint8_t>(screens);
    for (uint32_t i = 0; i < static_cast<uint32_t>(screens) * Map::kScreenBytes; ++i) map.layout.push_back(bus.Read8(layout + i));
    map.bottomTile = bus.Read8(0x21D7AD + world);

    // The panels (CODE_29BF84's tables), in table order.
    const uint32_t yTable = bank21(0x21D87D, world), xTable = bank21(0x21D88F, world);
    const uint32_t count = xTable - yTable;
    if (count == 0 || count > 0x100) return std::nullopt;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t y = bus.Read8(yTable + i), x = bus.Read8(xTable + i);
        MapPanel panel;
        panel.cell = {static_cast<uint8_t>(x >> 4), static_cast<uint8_t>(x & 0x0F), static_cast<uint8_t>(y >> 4)};
        panel.content.kind = PanelContent::Kind::Vanilla;
        panel.content.vanilla = static_cast<uint16_t>((world << 12) | ((y >> 4) << 8) | x);
        map.panels.push_back(panel);
    }

    map.music = bus.Read8(0x21CA0B + world);
    map.returnMusic = bus.Read8(0x218B03 + world);
    map.cameraCap = bus.Read8(0x218D04 + world);
    if (warpZone) {
        map.hasStart = false;
        return map;
    }

    // The map sprites (SMB3_OverworldSprite*DataPtrs: Y, X high, X low, ID,
    // Hammer Bro prize).
    for (uint32_t slot = 0; slot < Map::kSpriteSlots; ++slot) {
        MapSprite& sprite = map.sprites[slot];
        sprite.y = bus.Read8(bank21(0x21E3AD, world) + slot);
        sprite.x = static_cast<uint16_t>((bus.Read8(bank21(0x21E3BD, world) + slot) << 8) | bus.Read8(bank21(0x21E3CD, world) + slot));
        sprite.id = bus.Read8(bank21(0x21E3DD, world) + slot);
        sprite.prize = bus.Read8(bank21(0x21E3ED, world) + slot);
    }
    // The start: X $20 (screen 0, column 2) in code, Y per world.
    map.start = cellAt(0, 2, bus.Read8(0x21C96D + world));

    // The locks: the world's four event indices (DATA_218C49, OverworldEventIndexes);
    // index 0 is none. A record's X is column << 4 | screen.
    const uint8_t first = bus.Read8(0x218C49 + world);
    for (uint8_t number = 1; number <= 4; ++number) {
        const uint8_t record = bus.Read8(0x218C29 + first + number - 1u);
        if (record == 0) continue;
        const uint8_t x = bus.Read8(0x218C07 + record);
        MapLock lock{number, cellAt(static_cast<uint8_t>(x & 0x0F), static_cast<uint8_t>(x >> 4), bus.Read8(0x218BF6 + record)),
                     bus.Read8(0x218C18 + record), {}};
        for (uint32_t i = 0; i < 4; ++i) lock.picture[i] = rom16(0x218B6E + record * 8u + i * 2u);
        map.locks.push_back(lock);
    }
    // The fleeing airship's three landing sets (DATA_21E575; their X bytes are
    // column << 4 | screen).
    for (uint32_t k = 0; k < 3; ++k) {
        const uint32_t set = bus.Read8(0x21E575 + world) + k;
        const uint32_t ys = bank21(0x21E65D, set), xs = bank21(0x21E68D, set);
        for (uint32_t i = 0; i < 6; ++i) {
            const uint8_t x = bus.Read8(xs + i);
            map.airshipSpots[k][i] = cellAt(static_cast<uint8_t>(x & 0x0F), static_cast<uint8_t>(x >> 4), bus.Read8(ys + i));
        }
    }
    // The clears a reload keeps (DATA_218000: $40 bytes a world, a byte a
    // screen's column, DATA_21D788's bit for each of rows 2-9).
    for (uint32_t b = 0; b < 0x40; ++b) {
        const uint8_t mask = bus.Read8(0x218000 + world * 0x40u + b);
        for (uint32_t r = 0; r < 8; ++r) {
            if (mask & bus.Read8(0x21D788 + r)) {
                map.keptClears.push_back({static_cast<uint8_t>((b >> 4) & 3), static_cast<uint8_t>(b & 0x0F), static_cast<uint8_t>(r + 2)});
            }
        }
    }
    return map;
}

std::optional<Level> SmbTemplateLevel(const Soup::Bus& bus, Game game, const std::string& name) {
    std::optional<Level> level = SmbVanillaLevelReached(bus, game, 0, 0, name); // 1-1: index 0 in world 1
    if (!level || level->smbAreas.empty()) return std::nullopt;
    level->smbAreas.resize(1);
    SmbArea& area = level->smbAreas[0];
    std::string why;
    std::optional<SmbAreaData> data = DecodeSmbArea(area, why);
    if (!data) return std::nullopt;
    std::erase_if(data->objects, [](const SmbObject& o) {
        if (o.Row() == 0x0E || o.IsPageSkip()) return false;      // scenery and terrain; a skip
        if (o.Row() == 0x0D) return false;                         // the fixed objects: the flagpole
        if (o.Row() == 0x0F) return o.AlternateIndex() != 0x20;    // the castle (word 16) stays
        return true;
    });
    data->sprites.clear();
    data->Repage();
    area.objects = data->ObjectBytes();
    area.sprites = data->SpriteBytes();
    return level;
}

std::vector<int> CampaignPeachWithoutCastle(const Soup::Bus& bus, const Pack& pack, const Campaign& campaign) {
    std::vector<int> out;
    if (campaign.game != Game::Smb1 && campaign.game != Game::Smbll) return out;
    auto hasPeach = [&](const Level& level) {
        for (const SmbArea& area : level.smbAreas) {
            std::string why;
            const std::optional<SmbAreaData> d = DecodeSmbArea(area, why);
            if (!d) continue;
            for (const SmbSprite& s : d->sprites) {
                if (!s.IsAreaChange() && !s.IsPageJump() && s.Id() == 0x35) return true;
            }
        }
        return false;
    };
    for (size_t w = 0; w < campaign.worlds.size(); ++w) {
        const CampaignWorld& world = campaign.worlds[w];
        const bool peach = world.countsAs == 7 || (campaign.game == Game::Smbll && world.countsAs == 12);
        if (!peach || world.levels.empty()) continue;
        const CampaignLevel& last = world.levels.back();
        bool ok = false;
        if (last.kind == CampaignLevel::Kind::Pack) {
            const Level* level = pack.Find(last.name);
            ok = level && hasPeach(*level);
        } else {
            const std::optional<Level> level = SmbVanillaLevelReached(bus, campaign.game, last.world, last.level, "last");
            ok = level && hasPeach(*level);
        }
        if (!ok) out.push_back(static_cast<int>(w));
    }
    return out;
}

} // namespace Packs
