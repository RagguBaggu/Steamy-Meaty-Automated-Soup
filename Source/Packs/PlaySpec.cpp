#include "Packs/PlaySpec.h"

#include <cctype>
#include <cstdlib>

#include "Randomizer/Catalog.h"

namespace Packs {

namespace {

std::optional<uint8_t> GameFromName(std::string name) {
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (name == "smb1" || name == "1") return 0;
    if (name == "smbll" || name == "2") return 1;
    if (name == "smb2" || name == "smb2u" || name == "3") return 2;
    if (name == "smb3" || name == "4") return 3;
    return std::nullopt;
}

// A world as written: 1-9, or A-D for The Lost Levels' 10-13. 0-based out.
std::optional<uint8_t> WorldFromText(const std::string& text) {
    if (text.size() == 1 && std::isalpha(static_cast<unsigned char>(text[0]))) {
        const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
        if (c >= 'A' && c <= 'D') return static_cast<uint8_t>(9 + (c - 'A'));
        return std::nullopt;
    }
    char* end = nullptr;
    const long w = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0' || w < 1 || w > 13) return std::nullopt;
    return static_cast<uint8_t>(w - 1);
}

} // namespace

std::optional<Games::ForeignRequest> ParsePlaySpec(const std::string& spec, std::string& error) {
    const size_t colon = spec.find(':');
    if (colon == std::string::npos) {
        error = "expected GAME:WORLD-LEVEL (e.g. smb1:1-2) or smb3:#PANEL";
        return std::nullopt;
    }
    const std::optional<uint8_t> game = GameFromName(spec.substr(0, colon));
    if (!game) {
        error = "unknown game \"" + spec.substr(0, colon) + "\" (smb1, smbll, smb2, smb3)";
        return std::nullopt;
    }
    const std::string where = spec.substr(colon + 1);
    const auto levels = Randomizer::Levels(*game);
    int found = -1;
    if (!where.empty() && where[0] == '#') {
        char* end = nullptr;
        const unsigned long panel = std::strtoul(where.c_str() + 1, &end, 16);
        for (size_t i = 0; i < levels.size() && found < 0; ++i) {
            if (*game == 3 && levels[i].id == panel) found = static_cast<int>(i);
        }
        if (*end != '\0' || found < 0) {
            error = "no SMB3 map panel " + where + " in the catalogue";
            return std::nullopt;
        }
    } else {
        const size_t dash = where.find('-');
        const std::optional<uint8_t> world = dash == std::string::npos ? std::nullopt
                                                                        : WorldFromText(where.substr(0, dash));
        char* end = nullptr;
        const long level = dash == std::string::npos ? 0 : std::strtol(where.c_str() + dash + 1, &end, 10);
        if (!world || level < 1 || *end != '\0') {
            error = "expected WORLD-LEVEL, e.g. 1-2 (The Lost Levels: 9-1, A-1 ... D-4)";
            return std::nullopt;
        }
        for (size_t i = 0; i < levels.size() && found < 0; ++i) {
            if (levels[i].world == *world && levels[i].level == level - 1) found = static_cast<int>(i);
        }
        if (found < 0) {
            error = "the catalogue has no level " + where + " in that game";
            return std::nullopt;
        }
    }
    const Randomizer::LevelEntry& entry = levels[static_cast<size_t>(found)];
    Games::ForeignRequest request;
    request.gameX2 = static_cast<uint8_t>((*game + 1) * 2);
    request.slot = static_cast<uint16_t>(found);
    request.start.world = entry.world;
    request.start.level = entry.level;
    request.start.id = entry.id;
    request.start.lives = 5;
    // An SMB3 airship (worlds 1-7; world 8's last level is Bowser's castle) is
    // boarded through its map sprite: its map position is the king's castle,
    // whose panel is the throne room.
    if (*game == 3 && entry.kind == Randomizer::LevelKind::WorldBoss && entry.world < 7) request.start.mapSprite = 0x02;
    return request;
}

} // namespace Packs
