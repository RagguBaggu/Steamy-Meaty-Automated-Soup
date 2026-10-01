#include "Packs/Vanilla.h"

#include <set>

#include "Core/Bus.h"
#include "Games/SMB1/Constants.h"
#include "Games/SMBLL/Constants.h"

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
    // The two header bytes, then two-byte objects until one starts $FD.
    std::vector<uint8_t> out{bus.Read8(at), bus.Read8(at + 1)};
    for (uint32_t k = 2; k < kMaxStream; k += 2) {
        const uint8_t first = bus.Read8(at + k);
        out.push_back(first);
        if (first == 0xFD) return out;
        out.push_back(bus.Read8(at + k + 1));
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

uint8_t SmbEntryArea(const Soup::Bus& bus, Game game, uint8_t world, uint8_t levelIndex) {
    const Tables t = TablesFor(game);
    const uint8_t y = static_cast<uint8_t>(bus.Read8(t.levelIdRelative + world) + levelIndex);
    return bus.Read8(t.levelIds + y);
}

std::optional<SmbArea> SmbVanillaArea(const Soup::Bus& bus, Game game, uint8_t areaByte, uint8_t world) {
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
        // area the level never reaches is only unused, so all are kept. The
        // byte is kept whole: the game keys the area by all eight bits.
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

size_t Smb3SpriteListLength(const Soup::Bus& bus, uint32_t address) {
    for (size_t k = 1; k < 0x400; k += 3) {
        if (bus.Read8(address + static_cast<uint32_t>(k)) == 0xFF) return k + 1;
    }
    return 0;
}

} // namespace Packs
