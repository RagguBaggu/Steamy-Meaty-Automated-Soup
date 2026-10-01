#include "Packs/Pack.h"

#include <fstream>
#include <iterator>

#include <nlohmann/json.hpp>

#include "Packs/ChunkIO.h"

namespace Packs {

namespace {

constexpr uint32_t kTagLevel = Tag('L', 'E', 'V', 'L');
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

void WriteLevel(Writer& w, const Level& level) {
    w.U8(static_cast<uint8_t>(level.game));
    w.String(level.name);
    if (level.game == Game::Smb3) {
        w.U8(level.smb3Tileset);
        w.U32(static_cast<uint32_t>(level.smb3Areas.size()));
        for (const Smb3Area& a : level.smb3Areas) {
            w.Bytes(a.level);
            w.Bytes(a.sprites);
            w.I16(a.alternate);
            w.U32(a.identity);
        }
    } else {
        w.U32(static_cast<uint32_t>(level.smbAreas.size()));
        for (const SmbArea& a : level.smbAreas) {
            w.U8(a.areaByte);
            w.Bytes(a.objects);
            w.Bytes(a.sprites);
        }
    }
}

bool ReadLevel(Reader& r, Level& level) {
    const uint8_t game = r.U8();
    if (game > 3) return false;
    level.game = static_cast<Game>(game);
    level.name = r.String();
    if (level.game == Game::Smb3) {
        level.smb3Tileset = r.U8();
        const uint32_t n = r.U32();
        for (uint32_t i = 0; i < n && r.Ok(); ++i) {
            Smb3Area a;
            a.level = r.Bytes();
            a.sprites = r.Bytes();
            a.alternate = r.I16();
            a.identity = r.U32();
            level.smb3Areas.push_back(std::move(a));
        }
    } else {
        const uint32_t n = r.U32();
        for (uint32_t i = 0; i < n && r.Ok(); ++i) {
            SmbArea a;
            a.areaByte = r.U8();
            a.objects = r.Bytes();
            a.sprites = r.Bytes();
            level.smbAreas.push_back(std::move(a));
        }
    }
    return r.Ok();
}

} // namespace

const char* GameName(Game game) {
    switch (game) {
        case Game::Smb1: return "Super Mario Bros.";
        case Game::Smbll: return "The Lost Levels";
        case Game::Smb2u: return "Super Mario Bros. 2";
        case Game::Smb3: return "Super Mario Bros. 3";
    }
    return "?";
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
    j["levels"] = nlohmann::ordered_json::array();
    for (const Level& level : pack.levels) {
        j["levels"].push_back({{"name", level.name}, {"game", kGameKeys[static_cast<uint8_t>(level.game)]}});
    }
    j["slots"] = nlohmann::ordered_json::array();
    for (const Slot& s : pack.slots) {
        j["slots"].push_back(
            {{"game", kGameKeys[static_cast<uint8_t>(s.game)]}, {"slot", s.slot}, {"level", s.level}});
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
    if (r.U32() > kFormatVersion) {
        error = "the pack needs a newer port";
        return std::nullopt;
    }
    uint32_t tag = 0;
    Reader body(nullptr, 0);
    while (r.NextChunk(tag, body)) {
        if (tag != kTagLevel) continue; // a newer chunk kind: kept out, not an error
        Level level;
        if (!ReadLevel(body, level)) {
            error = std::string(kContentName) + " is damaged (a level ends early)";
            return std::nullopt;
        }
        pack.levels.push_back(std::move(level));
    }
    if (!r.Ok()) {
        error = std::string(kContentName) + " is damaged";
        return std::nullopt;
    }
    for (const Slot& s : pack.slots) {
        if (pack.Find(s.level) == nullptr) {
            error = "a slot names level \"" + s.level + "\", which the pack does not have";
            return std::nullopt;
        }
    }
    return pack;
}

} // namespace Packs
