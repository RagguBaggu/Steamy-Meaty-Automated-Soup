#include "Packs/Pack.h"

#include <fstream>
#include <iterator>

#include <nlohmann/json.hpp>

#include "Packs/ChunkIO.h"
#include "Packs/Graphics.h"
#include "Packs/Vanilla.h"

namespace Packs {

namespace {

constexpr uint32_t kTagLevel = Tag('L', 'E', 'V', 'L');
constexpr uint32_t kTagMap = Tag('M', 'A', 'P', ' ');
constexpr uint32_t kTagMusicFile = Tag('M', 'U', 'S', 'F');
constexpr uint32_t kTagAreaMusic = Tag('A', 'M', 'U', 'S');
constexpr uint32_t kTagCampaign = Tag('S', 'E', 'Q', ' ');
constexpr uint32_t kTagReskin = Tag('G', 'F', 'X', ' ');
constexpr uint32_t kTagAreaReskin = Tag('A', 'R', 'S', 'K');
constexpr const char* kJsonName = "pack.json";
constexpr const char* kContentName = "content.bin";

// content.bin's own header: a magic and the format version, so a stray file
// is refused before any of it is read as levels.
constexpr uint32_t kMagic = Tag('S', 'M', 'P', 'K');

const char* kGameKeys[] = {"smb1", "smbll", "smb2u", "smb3"};

std::optional<Game> GameFromKey(const std::string& key) {
    for (uint8_t g = 0; g < 4; ++g) {
        if (key == kGameKeys[g]) return static_cast<Game>(g);
    }
    return std::nullopt;
}

void WriteMusic(Writer& w, const MusicChoice& m) {
    w.U8(static_cast<uint8_t>(m.kind));
    w.String(m.bank);
    w.U8(m.song);
    w.String(m.file);
    w.String(m.hurryFile);
    w.U32(m.trimSamples);
    w.U16(m.volume);
}

MusicChoice ReadMusic(Reader& r) {
    MusicChoice m;
    const uint8_t kind = r.U8();
    m.kind = kind <= static_cast<uint8_t>(MusicChoice::Kind::File) ? static_cast<MusicChoice::Kind>(kind) : MusicChoice::Kind::Original;
    m.bank = r.String();
    m.song = r.U8();
    m.file = r.String();
    m.hurryFile = r.String();
    m.trimSamples = r.U32();
    m.volume = r.U16();
    return m;
}

void WriteLevel(Writer& w, const Level& level) {
    w.U8(static_cast<uint8_t>(level.game));
    w.String(level.name);
    if (level.game == Game::Smb2u) {
        w.U8(level.smb2World);
        w.I16(level.smb2Identity);
        for (const Smb2Row& r : level.smb2Rows) {
            w.U8(r.song);
            for (int k = 0; k < 3; ++k) w.U8(r.graphicsHi[static_cast<size_t>(k)]), w.U8(r.graphicsBank[static_cast<size_t>(k)]);
            w.U8(r.gradient), w.U8(r.terrain), w.U8(r.layer2Map16), w.U8(r.layer3Map16), w.U8(r.layer2Lo), w.U8(r.layer2Hi);
        }
        w.U32(static_cast<uint32_t>(level.smb2Areas.size()));
        for (const Smb2Sublevel& a : level.smb2Areas) {
            w.Bytes(a.level);
            w.Bytes(a.enemies);
            w.Bytes(a.enemyTail);
            WriteMusic(w, a.music);
            w.String(a.reskin);
        }
        return;
    }
    if (level.game == Game::Smb3) {
        w.U8(level.smb3Tileset);
        w.U32(static_cast<uint32_t>(level.smb3Areas.size()));
        for (const Smb3Area& a : level.smb3Areas) {
            w.Bytes(a.level);
            w.Bytes(a.sprites);
            w.I16(a.alternate);
            w.U32(a.identity);
            WriteMusic(w, a.music);
            w.U32(a.chest);
            w.String(a.reskin);
        }
    } else {
        w.U32(static_cast<uint32_t>(level.smbAreas.size()));
        for (const SmbArea& a : level.smbAreas) {
            w.U8(a.areaByte);
            w.Bytes(a.objects);
            w.Bytes(a.sprites);
            WriteMusic(w, a.music);
            w.String(a.reskin);
        }
    }
}

bool ReadLevel(Reader& r, Level& level, uint32_t version) {
    const uint8_t game = r.U8();
    if (game > 3) return false;
    level.game = static_cast<Game>(game);
    level.name = r.String();
    if (level.game == Game::Smb2u) {
        if (version < 9) return false; // (none were written before)
        level.smb2World = r.U8();
        level.smb2Identity = r.I16();
        for (Smb2Row& row : level.smb2Rows) {
            row.song = r.U8();
            for (int k = 0; k < 3; ++k) row.graphicsHi[static_cast<size_t>(k)] = r.U8(), row.graphicsBank[static_cast<size_t>(k)] = r.U8();
            row.gradient = r.U8(), row.terrain = r.U8(), row.layer2Map16 = r.U8(), row.layer3Map16 = r.U8(), row.layer2Lo = r.U8(), row.layer2Hi = r.U8();
        }
        const uint32_t n = r.U32();
        for (uint32_t i = 0; i < n && r.Ok(); ++i) {
            Smb2Sublevel a;
            a.level = r.Bytes();
            a.enemies = r.Bytes();
            a.enemyTail = r.Bytes();
            a.music = ReadMusic(r);
            if (version >= 12) a.reskin = r.String();
            level.smb2Areas.push_back(std::move(a));
        }
        return r.Ok();
    }
    if (level.game == Game::Smb3) {
        level.smb3Tileset = r.U8();
        const uint32_t n = r.U32();
        for (uint32_t i = 0; i < n && r.Ok(); ++i) {
            Smb3Area a;
            a.level = r.Bytes();
            a.sprites = r.Bytes();
            a.alternate = r.I16();
            a.identity = r.U32();
            if (version >= 5) a.music = ReadMusic(r);
            if (version >= 7) a.chest = r.U32();
            if (version >= 8) a.reskin = r.String();
            level.smb3Areas.push_back(std::move(a));
        }
    } else {
        const uint32_t n = r.U32();
        for (uint32_t i = 0; i < n && r.Ok(); ++i) {
            SmbArea a;
            a.areaByte = r.U8();
            a.objects = r.Bytes();
            a.sprites = r.Bytes();
            if (version >= 5) a.music = ReadMusic(r);
            if (version >= 8) a.reskin = r.String();
            level.smbAreas.push_back(std::move(a));
        }
    }
    return r.Ok();
}

void WriteCell(Writer& w, const MapCell& c) {
    w.U8(c.screen);
    w.U8(c.column);
    w.U8(c.row);
}

MapCell ReadCell(Reader& r) {
    MapCell c;
    c.screen = r.U8();
    c.column = r.U8();
    c.row = r.U8();
    return c;
}

void WriteMap(Writer& w, const Map& map) {
    w.String(map.name);
    w.String(map.label);
    w.U8(map.style.preset);
    w.U8(map.style.levelsWorld);
    w.U32(map.style.features);
    w.U8(map.style.darkScreens);
    w.U8(map.screens);
    w.Bytes(map.layout);
    w.U8(map.bottomTile);
    w.U32(static_cast<uint32_t>(map.panels.size()));
    for (const MapPanel& p : map.panels) {
        WriteCell(w, p.cell);
        w.U8(static_cast<uint8_t>(p.content.kind));
        w.U16(p.content.vanilla);
        w.String(p.content.level);
        w.U8(static_cast<uint8_t>(p.content.game));
        w.U8(p.content.world);
        w.U8(p.content.levelIndex);
        WriteCell(w, p.content.to);
        w.U8(static_cast<uint8_t>((p.content.arrive ? 1 : 0) | (p.content.viaPipe ? 2 : 0)));
    }
    for (const MapSprite& sprite : map.sprites) {
        w.U8(sprite.id);
        w.U16(sprite.x);
        w.U8(sprite.y);
        w.U8(sprite.prize);
    }
    w.U8(map.hasStart ? 1 : 0);
    WriteCell(w, map.start);
    w.U32(static_cast<uint32_t>(map.locks.size()));
    for (const MapLock& lock : map.locks) {
        w.U8(lock.number);
        WriteCell(w, lock.cell);
        w.U8(lock.tile);
        for (uint16_t word : lock.picture) w.U16(word);
    }
    for (const auto& set : map.airshipSpots) {
        for (const MapCell& c : set) WriteCell(w, c);
    }
    w.U8(map.music);
    w.U8(map.returnMusic);
    w.U8(map.cameraCap);
    w.U32(static_cast<uint32_t>(map.keptClears.size()));
    for (const MapCell& c : map.keptClears) WriteCell(w, c);
    w.U8(static_cast<uint8_t>(map.cartridgeWorld));
    WriteMusic(w, map.musicChoice);
}

bool ReadMap(Reader& r, Map& map, uint32_t version) {
    map.name = r.String();
    map.label = r.String();
    map.style.preset = r.U8();
    map.style.levelsWorld = r.U8();
    map.style.features = r.U32();
    map.style.darkScreens = r.U8();
    map.screens = r.U8();
    map.layout = r.Bytes();
    map.bottomTile = r.U8();
    const uint32_t panels = r.U32();
    for (uint32_t i = 0; i < panels && r.Ok(); ++i) {
        MapPanel p;
        p.cell = ReadCell(r);
        const uint8_t kind = r.U8();
        if (kind > static_cast<uint8_t>(PanelContent::Kind::Pipe)) return false;
        p.content.kind = static_cast<PanelContent::Kind>(kind);
        p.content.vanilla = r.U16();
        p.content.level = r.String();
        const uint8_t game = r.U8();
        if (game > 3) return false;
        p.content.game = static_cast<Game>(game);
        p.content.world = r.U8();
        p.content.levelIndex = r.U8();
        if (version >= 3) p.content.to = ReadCell(r);
        if (version >= 4) {
            const uint8_t flags = r.U8();
            p.content.arrive = (flags & 1) != 0;
            p.content.viaPipe = (flags & 2) != 0;
        }
        map.panels.push_back(std::move(p));
    }
    for (MapSprite& sprite : map.sprites) {
        sprite.id = r.U8();
        sprite.x = r.U16();
        sprite.y = r.U8();
        sprite.prize = r.U8();
    }
    map.hasStart = r.U8() != 0;
    map.start = ReadCell(r);
    const uint32_t locks = r.U32();
    for (uint32_t i = 0; i < locks && r.Ok(); ++i) {
        MapLock lock;
        lock.number = r.U8();
        lock.cell = ReadCell(r);
        lock.tile = r.U8();
        for (uint16_t& word : lock.picture) word = r.U16();
        map.locks.push_back(lock);
    }
    for (auto& set : map.airshipSpots) {
        for (MapCell& c : set) c = ReadCell(r);
    }
    map.music = r.U8();
    map.returnMusic = r.U8();
    map.cameraCap = r.U8();
    const uint32_t kept = r.U32();
    for (uint32_t i = 0; i < kept && r.Ok(); ++i) map.keptClears.push_back(ReadCell(r));
    if (version >= 4) map.cartridgeWorld = static_cast<int8_t>(r.U8());
    if (version >= 5) map.musicChoice = ReadMusic(r);
    if (map.cartridgeWorld < -1 || map.cartridgeWorld > 7) return false;
    // The shape the rest of the port relies on.
    return r.Ok() && map.screens >= 1 && map.screens <= Map::kMaxScreens &&
           map.layout.size() == static_cast<size_t>(map.screens) * Map::kScreenBytes;
}

void WriteCampaign(Writer& w, const Campaign& c) {
    w.U8(static_cast<uint8_t>(c.game));
    w.U8(static_cast<uint8_t>(c.mode));
    w.U32(static_cast<uint32_t>(c.worlds.size()));
    for (const CampaignWorld& world : c.worlds) {
        w.String(world.label);
        w.U8(world.countsAs);
        w.U8(world.hard ? 1 : 0);
        w.U32(static_cast<uint32_t>(world.levels.size()));
        for (const CampaignLevel& level : world.levels) {
            w.U8(static_cast<uint8_t>(level.kind));
            w.U8(level.world);
            w.U8(level.level);
            w.String(level.name);
        }
    }
}

bool ReadCampaign(Reader& r, Campaign& c) {
    const uint8_t game = r.U8(), mode = r.U8();
    if (game > 2 || mode > 1) return false; // SMB1, The Lost Levels, SMB2 (from format 10)
    c.game = static_cast<Game>(game);
    c.mode = static_cast<CampaignMode>(mode);
    const uint32_t worlds = r.U32();
    for (uint32_t i = 0; i < worlds && r.Ok(); ++i) {
        CampaignWorld world;
        world.label = r.String();
        world.countsAs = r.U8();
        world.hard = r.U8() != 0;
        const uint32_t levels = r.U32();
        for (uint32_t k = 0; k < levels && r.Ok(); ++k) {
            CampaignLevel level;
            const uint8_t kind = r.U8();
            if (kind > 1) return false;
            level.kind = static_cast<CampaignLevel::Kind>(kind);
            level.world = r.U8();
            level.level = r.U8();
            level.name = r.String();
            world.levels.push_back(std::move(level));
        }
        c.worlds.push_back(std::move(world));
    }
    return r.Ok();
}

} // namespace

std::string CartridgeLevelName(Game game, uint8_t world, uint8_t level) {
    const bool letter = game == Game::Smbll && world >= 9;
    return std::string(1, letter ? static_cast<char>('A' + world - 9) : static_cast<char>('1' + world)) + "-" +
           std::to_string(level + 1);
}

int CampaignWorlds(Game game) {
    return game == Game::Smb2u ? 7 : SmbWorlds(game);
}

int CampaignWorldLevels(Game game, int world) {
    if (game == Game::Smb2u) return world == 6 ? 2 : 3;
    return 4;
}

std::optional<uint8_t> CampaignLabelTile(const std::string& label) {
    if (label.size() != 1) return std::nullopt;
    const char c = label[0];
    if (c >= '1' && c <= '9') return static_cast<uint8_t>(c - '0');
    if (c >= 'A' && c <= 'Z') return static_cast<uint8_t>(10 + c - 'A');
    return std::nullopt;
}

std::string CampaignShownLabel(const Campaign& campaign, size_t index) {
    if (index < campaign.worlds.size() && !campaign.worlds[index].label.empty()) return campaign.worlds[index].label;
    const size_t place = index + 1 + (campaign.mode == CampaignMode::Add ? static_cast<size_t>(CampaignWorlds(campaign.game)) : 0);
    if (place <= 9) return std::string(1, static_cast<char>('0' + place));
    if (place <= 35) return std::string(1, static_cast<char>('A' + place - 10));
    return {};
}

Campaign CartridgeCampaign(Game game) {
    Campaign c;
    c.game = game;
    for (int w = 0; w < CampaignWorlds(game); ++w) {
        CampaignWorld world;
        world.countsAs = static_cast<uint8_t>(w);
        world.hard = game == Game::Smbll && w >= 9;
        for (uint8_t level = 0; level < CampaignWorldLevels(game, w); ++level) {
            world.levels.push_back({CampaignLevel::Kind::Cartridge, static_cast<uint8_t>(w), level, ""});
        }
        c.worlds.push_back(std::move(world));
    }
    return c;
}

const Campaign* Pack::FindCampaign(Game game) const {
    for (const Campaign& c : campaigns) {
        if (c.game == game) return &c;
    }
    return nullptr;
}

uint32_t PresetFeatures(uint8_t preset) {
    switch (preset) {
        case 2: return kFeatureDrawbridges | kFeatureCanoe;
        case 4: return kFeatureSkyLook | kFeatureCloudMusic | kFeatureNoEdgeScroll;
        case 7: return kFeatureDarkLandLook | kFeatureNoEdgeScroll | kFeatureNoNSpade;
        case 8: return kFeatureWarpZone;
        default: return 0;
    }
}

uint8_t PresetDarkScreens(uint8_t preset) {
    return preset == 7 ? 0x04 : 0x00; // world 8's screen 2
}

const char* GameName(Game game) {
    switch (game) {
        case Game::Smb1: return "Super Mario Bros.";
        case Game::Smbll: return "The Lost Levels";
        case Game::Smb2u: return "Super Mario Bros. 2";
        case Game::Smb3: return "Super Mario Bros. 3";
    }
    return "?";
}

const Reskin* Pack::FindReskin(const std::string& reskinName) const {
    for (const Reskin& r : reskins) {
        if (r.name == reskinName) return &r;
    }
    return nullptr;
}

const MusicFile* Pack::FindMusic(const std::string& musicName) const {
    for (const MusicFile& file : musicFiles) {
        if (file.name == musicName) return &file;
    }
    return nullptr;
}

const Map* Pack::FindMap(const std::string& mapName) const {
    for (const Map& map : maps) {
        if (map.name == mapName) return &map;
    }
    return nullptr;
}

const Level* Pack::Find(const std::string& levelName) const {
    for (const Level& level : levels) {
        if (level.name == levelName) return &level;
    }
    return nullptr;
}

bool Save(const Pack& pack, const std::filesystem::path& dir, std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        error = "cannot create " + dir.string() + ": " + ec.message();
        return false;
    }
    nlohmann::ordered_json j;
    j["format"] = kFormatVersion;
    j["id"] = pack.id;
    j["name"] = pack.name;
    j["author"] = pack.author;
    j["credits"] = pack.credits;
    if (!pack.maps.empty()) j["mapMode"] = pack.mapMode == MapMode::Add ? "add" : "replace";
    j["levels"] = nlohmann::ordered_json::array();
    for (const Level& level : pack.levels) {
        j["levels"].push_back({{"name", level.name}, {"game", kGameKeys[static_cast<uint8_t>(level.game)]}});
    }
    j["slots"] = nlohmann::ordered_json::array();
    for (const Slot& s : pack.slots) {
        j["slots"].push_back(
            {{"game", kGameKeys[static_cast<uint8_t>(s.game)]}, {"slot", s.slot}, {"level", s.level}});
    }
    // The maps in campaign order (their content is in content.bin).
    j["maps"] = nlohmann::ordered_json::array();
    for (const Map& map : pack.maps) {
        j["maps"].push_back({{"name", map.name}, {"label", map.label}, {"screens", map.screens}});
    }
    // The campaigns, as a person reads them (their content is in content.bin).
    j["campaigns"] = nlohmann::ordered_json::array();
    for (const Campaign& c : pack.campaigns) {
        nlohmann::ordered_json worlds = nlohmann::ordered_json::array();
        for (const CampaignWorld& world : c.worlds) {
            nlohmann::ordered_json levels = nlohmann::ordered_json::array();
            for (const CampaignLevel& level : world.levels) {
                levels.push_back(level.kind == CampaignLevel::Kind::Pack ? level.name
                                                                         : CartridgeLevelName(c.game, level.world, level.level));
            }
            worlds.push_back({{"label", world.label}, {"countsAs", world.countsAs + 1}, {"hard", world.hard}, {"levels", levels}});
        }
        j["campaigns"].push_back({{"game", kGameKeys[static_cast<uint8_t>(c.game)]},
                                  {"mode", c.mode == CampaignMode::Add ? "add" : "replace"},
                                  {"worlds", worlds}});
    }
    // The reskins, as a person reads them (their bytes are in content.bin).
    if (!pack.reskins.empty()) {
        j["reskins"] = nlohmann::ordered_json::array();
        for (const Reskin& reskin : pack.reskins) {
            size_t bytes = 0;
            for (const GfxRun& run : reskin.runs) bytes += run.bytes.size();
            j["reskins"].push_back({{"name", reskin.name}, {"game", kGameKeys[static_cast<uint8_t>(reskin.game)]}, {"bytes", bytes}});
        }
    }
    {
        std::ofstream out(dir / kJsonName, std::ios::binary);
        out << j.dump(2) << '\n';
        if (!out) {
            error = "cannot write " + (dir / kJsonName).string();
            return false;
        }
    }
    Writer w;
    w.U32(kMagic);
    w.U32(kFormatVersion);
    for (const Level& level : pack.levels) {
        Writer body;
        WriteLevel(body, level);
        w.Chunk(kTagLevel, body);
    }
    for (const Map& map : pack.maps) {
        Writer body;
        WriteMap(body, map);
        w.Chunk(kTagMap, body);
    }
    for (const MusicFile& file : pack.musicFiles) {
        Writer body;
        body.String(file.name);
        body.Bytes(file.spc);
        w.Chunk(kTagMusicFile, body);
    }
    if (!pack.areaMusic.empty()) {
        Writer body;
        body.U32(static_cast<uint32_t>(pack.areaMusic.size()));
        for (const Pack::AreaMusic& a : pack.areaMusic) {
            body.U8(static_cast<uint8_t>(a.game));
            body.U32(a.area);
            WriteMusic(body, a.music);
        }
        w.Chunk(kTagAreaMusic, body);
    }
    for (const Campaign& c : pack.campaigns) {
        Writer body;
        WriteCampaign(body, c);
        w.Chunk(kTagCampaign, body);
    }
    for (const Reskin& reskin : pack.reskins) {
        Writer body;
        body.String(reskin.name);
        body.U8(static_cast<uint8_t>(reskin.game));
        body.U32(static_cast<uint32_t>(reskin.runs.size()));
        for (const GfxRun& run : reskin.runs) {
            body.U32(run.address);
            body.Bytes(run.bytes);
        }
        body.U32(static_cast<uint32_t>(reskin.pages.size()));
        for (const GfxPage& page : reskin.pages) {
            body.Bytes(page.tiles);
            body.U32(static_cast<uint32_t>(page.colours.size()));
            for (const uint16_t c : page.colours) body.U16(c);
        }
        body.U32(static_cast<uint32_t>(reskin.banked.size()));
        for (const BankedMetatile& b : reskin.banked) {
            body.U32(b.metatile);
            for (const uint8_t p : b.page) body.U8(p);
        }
        body.U32(static_cast<uint32_t>(reskin.objPages.size()));
        for (const GfxPage& page : reskin.objPages) {
            body.Bytes(page.tiles);
            body.U32(static_cast<uint32_t>(page.colours.size()));
            for (const uint16_t c : page.colours) body.U16(c);
        }
        body.U32(static_cast<uint32_t>(reskin.sprites.size()));
        for (const SpriteSkin& sk : reskin.sprites) {
            body.U16(sk.id);
            body.U8(sk.page);
        }
        w.Chunk(kTagReskin, body);
    }
    if (!pack.areaReskins.empty()) {
        Writer body;
        body.U32(static_cast<uint32_t>(pack.areaReskins.size()));
        for (const Pack::AreaReskin& a : pack.areaReskins) {
            body.U8(static_cast<uint8_t>(a.game));
            body.U32(a.area);
            body.String(a.reskin);
        }
        w.Chunk(kTagAreaReskin, body);
    }
    std::ofstream out(dir / kContentName, std::ios::binary);
    out.write(reinterpret_cast<const char*>(w.Data().data()), static_cast<std::streamsize>(w.Data().size()));
    if (!out) {
        error = "cannot write " + (dir / kContentName).string();
        return false;
    }
    return true;
}

std::optional<Pack> Load(const std::filesystem::path& dir, std::string& error) {
    std::ifstream jin(dir / kJsonName, std::ios::binary);
    if (!jin) {
        error = "no " + std::string(kJsonName) + " in " + dir.string();
        return std::nullopt;
    }
    nlohmann::json j = nlohmann::json::parse(jin, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        error = std::string(kJsonName) + " is not valid JSON";
        return std::nullopt;
    }
    if (j.value("format", 0u) > kFormatVersion) {
        error = "the pack needs a newer port (format " + std::to_string(j.value("format", 0u)) + ")";
        return std::nullopt;
    }
    Pack pack;
    pack.id = j.value("id", "");
    pack.name = j.value("name", "");
    pack.author = j.value("author", "");
    pack.credits = j.value("credits", "");
    pack.mapMode = j.value("mapMode", "replace") == "add" ? MapMode::Add : MapMode::Replace;
    if (j.contains("slots") && j["slots"].is_array()) {
        for (const auto& s : j["slots"]) {
            const std::optional<Game> game = GameFromKey(s.value("game", ""));
            if (!game) {
                error = "a slot names an unknown game";
                return std::nullopt;
            }
            pack.slots.push_back({*game, s.value("slot", static_cast<uint16_t>(0)), s.value("level", "")});
        }
    }

    std::ifstream content(dir / kContentName, std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(content)), std::istreambuf_iterator<char>());
    Reader r(bytes);
    if (r.U32() != kMagic || !r.Ok()) {
        error = std::string(kContentName) + " is missing or not a pack's";
        return std::nullopt;
    }
    const uint32_t version = r.U32();
    if (version > kFormatVersion) {
        error = "the pack needs a newer port";
        return std::nullopt;
    }
    uint32_t tag = 0;
    Reader body(nullptr, 0);
    while (r.NextChunk(tag, body)) {
        if (tag == kTagMap) {
            Map map;
            if (!ReadMap(body, map, version)) {
                error = std::string(kContentName) + " is damaged (a map ends early)";
                return std::nullopt;
            }
            pack.maps.push_back(std::move(map));
            continue;
        }
        if (tag == kTagMusicFile) {
            MusicFile file;
            file.name = body.String();
            file.spc = body.Bytes();
            if (!body.Ok()) {
                error = std::string(kContentName) + " is damaged (a music file ends early)";
                return std::nullopt;
            }
            pack.musicFiles.push_back(std::move(file));
            continue;
        }
        if (tag == kTagAreaMusic) {
            const uint32_t n = body.U32();
            for (uint32_t i = 0; i < n && body.Ok(); ++i) {
                Pack::AreaMusic a;
                const uint8_t game = body.U8();
                a.game = static_cast<Game>(game > 3 ? 0 : game);
                a.area = body.U32();
                a.music = ReadMusic(body);
                pack.areaMusic.push_back(std::move(a));
            }
            if (!body.Ok()) {
                error = std::string(kContentName) + " is damaged (the area music ends early)";
                return std::nullopt;
            }
            continue;
        }
        if (tag == kTagCampaign) {
            Campaign c;
            if (!ReadCampaign(body, c)) {
                error = std::string(kContentName) + " is damaged (a campaign ends early)";
                return std::nullopt;
            }
            pack.campaigns.push_back(std::move(c));
            continue;
        }
        if (tag == kTagReskin) {
            Reskin reskin;
            reskin.name = body.String();
            const uint8_t game = body.U8();
            reskin.game = static_cast<Game>(game > 3 ? 0 : game);
            const uint32_t n = body.U32();
            for (uint32_t i = 0; i < n && body.Ok(); ++i) {
                GfxRun run;
                run.address = body.U32();
                run.bytes = body.Bytes();
                reskin.runs.push_back(std::move(run));
            }
            if (version >= 11) {
                const uint32_t pages = body.U32();
                for (uint32_t i = 0; i < pages && body.Ok() && i <= kGfxPagesMax; ++i) {
                    GfxPage page;
                    page.tiles = body.Bytes();
                    const uint32_t colours = body.U32();
                    for (uint32_t k = 0; k < colours && body.Ok() && k < 0x100; ++k) page.colours.push_back(body.U16());
                    reskin.pages.push_back(std::move(page));
                }
                const uint32_t banked = body.U32();
                for (uint32_t i = 0; i < banked && body.Ok() && i < 0x10000; ++i) {
                    BankedMetatile b;
                    b.metatile = body.U32();
                    for (uint8_t& p : b.page) p = body.U8();
                    reskin.banked.push_back(b);
                }
                const uint32_t objPages = body.U32();
                for (uint32_t i = 0; i < objPages && body.Ok() && i <= kGfxPagesMax; ++i) {
                    GfxPage page;
                    page.tiles = body.Bytes();
                    const uint32_t colours = body.U32();
                    for (uint32_t k = 0; k < colours && body.Ok() && k < 0x100; ++k) page.colours.push_back(body.U16());
                    reskin.objPages.push_back(std::move(page));
                }
                const uint32_t sprites = body.U32();
                for (uint32_t i = 0; i < sprites && body.Ok() && i < 0x10000; ++i) {
                    SpriteSkin sk;
                    sk.id = body.U16();
                    sk.page = body.U8();
                    reskin.sprites.push_back(sk);
                }
            }
            if (!body.Ok() || game > 3) {
                error = std::string(kContentName) + " is damaged (a reskin ends early)";
                return std::nullopt;
            }
            pack.reskins.push_back(std::move(reskin));
            continue;
        }
        if (tag == kTagAreaReskin) {
            const uint32_t n = body.U32();
            for (uint32_t i = 0; i < n && body.Ok(); ++i) {
                Pack::AreaReskin a;
                const uint8_t game = body.U8();
                a.game = static_cast<Game>(game > 3 ? 0 : game);
                a.area = body.U32();
                a.reskin = body.String();
                pack.areaReskins.push_back(std::move(a));
            }
            if (!body.Ok()) {
                error = std::string(kContentName) + " is damaged (the area reskins end early)";
                return std::nullopt;
            }
            continue;
        }
        if (tag != kTagLevel) continue; // a newer chunk kind: kept out, not an error
        Level level;
        if (!ReadLevel(body, level, version)) {
            error = std::string(kContentName) + " is damaged (a level ends early)";
            return std::nullopt;
        }
        pack.levels.push_back(std::move(level));
    }
    if (!r.Ok()) {
        error = std::string(kContentName) + " is damaged";
        return std::nullopt;
    }
    // Reskins: each patches only its game's regions (Packs/Graphics.h), and
    // every area naming one names one of its own game's.
    for (const Reskin& reskin : pack.reskins) {
        if (pack.FindReskin(reskin.name) != &reskin) {
            error = "two reskins are named \"" + reskin.name + "\"";
            return std::nullopt;
        }
        for (const GfxRun& run : reskin.runs) {
            if (run.bytes.empty() || GfxRegionOf(reskin.game, run.address, run.bytes.size()) == nullptr) {
                error = "reskin \"" + reskin.name + "\" changes bytes outside " + GameName(reskin.game) + "'s graphics, palettes and Map16";
                return std::nullopt;
            }
        }
        // E9: its pages, and the banked metatiles naming them.
        if (reskin.pages.size() + reskin.objPages.size() > kGfxPagesMax) {
            error = "reskin \"" + reskin.name + "\" has more than " + std::to_string(kGfxPagesMax) + " pages";
            return std::nullopt;
        }
        for (const GfxPage& page : reskin.pages) {
            if (page.tiles.size() % 32 != 0 || page.tiles.size() > kGfxPageTiles * 32 || page.colours.size() > 128) {
                error = "reskin \"" + reskin.name + "\" has a page past 1,024 tiles or 128 colours";
                return std::nullopt;
            }
        }
        const uint32_t keyLimit = reskin.game == Game::Smb3 ? 0x0F0200u : reskin.game == Game::Smb2u ? 0x200u : 0x100u;
        for (const BankedMetatile& b : reskin.banked) {
            bool bad = b.metatile >= keyLimit || (reskin.game == Game::Smb3 && (b.metatile & 0xFFFF) >= 0x200);
            for (const uint8_t p : b.page) bad = bad || p > reskin.pages.size();
            if (bad) {
                error = "reskin \"" + reskin.name + "\" banks a metatile its game does not have, or onto a page it does not have";
                return std::nullopt;
            }
        }
        for (const GfxPage& page : reskin.objPages) {
            if (page.tiles.size() % 32 != 0 || page.tiles.size() > kObjPageTiles * 32 || page.colours.size() > 128) {
                error = "reskin \"" + reskin.name + "\" has a sprite page past 512 tiles or 128 colours";
                return std::nullopt;
            }
        }
        for (const SpriteSkin& sk : reskin.sprites) {
            if (sk.id > 0xFF || sk.page == 0 || sk.page > reskin.objPages.size()) {
                error = "reskin \"" + reskin.name + "\" skins a sprite ID past $FF, or onto a sprite page it does not have";
                return std::nullopt;
            }
        }
    }
    auto reskinFor = [&](Game game, const std::string& name, const std::string& where) {
        if (name.empty()) return true;
        const Reskin* reskin = pack.FindReskin(name);
        if (reskin == nullptr || reskin->game != game) {
            error = where + " names reskin \"" + name + "\", which the pack does not have for " + GameName(game);
            return false;
        }
        return true;
    };
    for (const Level& level : pack.levels) {
        for (const SmbArea& a : level.smbAreas) {
            if (!reskinFor(level.game, a.reskin, "level \"" + level.name + "\"")) return std::nullopt;
        }
        for (const Smb3Area& a : level.smb3Areas) {
            if (!reskinFor(level.game, a.reskin, "level \"" + level.name + "\"")) return std::nullopt;
        }
        for (const Smb2Sublevel& a : level.smb2Areas) {
            if (!reskinFor(level.game, a.reskin, "level \"" + level.name + "\"")) return std::nullopt;
        }
    }
    for (const Pack::AreaReskin& a : pack.areaReskins) {
        if (!reskinFor(a.game, a.reskin, std::string("a cartridge area of ") + GameName(a.game))) return std::nullopt;
    }
    for (const Slot& s : pack.slots) {
        if (pack.Find(s.level) == nullptr) {
            error = "a slot names level \"" + s.level + "\", which the pack does not have";
            return std::nullopt;
        }
    }
    for (const Campaign& c : pack.campaigns) {
        const std::string game = GameName(c.game);
        if (pack.FindCampaign(c.game) != &c) {
            error = "two campaigns for " + game;
            return std::nullopt;
        }
        for (size_t w = 0; w < c.worlds.size(); ++w) {
            const CampaignWorld& world = c.worlds[w];
            const std::string where = game + "'s campaign, world " + std::to_string(w + 1);
            if (world.countsAs >= CampaignWorlds(c.game)) {
                error = where + " counts as a world the game does not have";
                return std::nullopt;
            }
            if (!world.label.empty() && !CampaignLabelTile(world.label)) {
                error = where + "'s label is not one of 1-9 or A-Z";
                return std::nullopt;
            }
            for (const CampaignLevel& level : world.levels) {
                if (level.kind == CampaignLevel::Kind::Pack) {
                    const Level* found = pack.Find(level.name);
                    if (found == nullptr || found->game != c.game) {
                        error = where + " names level \"" + level.name + "\", which the pack does not have for that game";
                        return std::nullopt;
                    }
                } else if (level.world >= CampaignWorlds(c.game) || level.level >= CampaignWorldLevels(c.game, level.world)) {
                    error = where + " names a cartridge level the game does not have";
                    return std::nullopt;
                }
            }
        }
    }
    for (size_t i = 0; i < pack.maps.size(); ++i) {
        const Map& map = pack.maps[i];
        if (pack.FindMap(map.name) != &map) {
            error = "two maps are named \"" + map.name + "\"";
            return std::nullopt;
        }
        for (const MapPanel& panel : map.panels) {
            if (panel.content.kind == PanelContent::Kind::Pipe && panel.content.to.screen >= map.screens) {
                error = "map \"" + map.name + "\" has a pipe leading off the map";
                return std::nullopt;
            }
            if (panel.content.kind == PanelContent::Kind::MapLink) {
                const Map* to = pack.FindMap(panel.content.level);
                if (to == nullptr) {
                    error = "map \"" + map.name + "\" has a panel leading to map \"" + panel.content.level +
                            "\", which the pack does not have";
                    return std::nullopt;
                }
                if (panel.content.arrive && panel.content.to.screen >= to->screens) {
                    error = "map \"" + map.name + "\" has a link arriving off map \"" + to->name + "\"";
                    return std::nullopt;
                }
            }
            const bool named = panel.content.kind == PanelContent::Kind::PackLevel ||
                               (panel.content.kind == PanelContent::Kind::OtherGame && !panel.content.level.empty());
            if (named && pack.Find(panel.content.level) == nullptr) {
                error = "map \"" + map.name + "\" has a panel for level \"" + panel.content.level +
                        "\", which the pack does not have";
                return std::nullopt;
            }
        }
    }
    return pack;
}

} // namespace Packs
