#include "Randomizer/Settings.h"

#include <chrono>
#include <random>

#include "Randomizer/Characters.h"
#include "Randomizer/Rng.h"

namespace Randomizer {

namespace {

constexpr char kCrockford[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

int CrockfordValue(char c) {
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - 'a' + 'A');
    }
    if (c == 'O') return 0;
    if (c == 'I' || c == 'L') return 1;
    for (int i = 0; i < 32; ++i) {
        if (kCrockford[i] == c) {
            return i;
        }
    }
    return -1;
}

uint8_t CheckByte(const std::vector<uint8_t>& bytes) {
    return static_cast<uint8_t>(HashBytes(bytes.data(), bytes.size()) & 0xFF);
}

} // namespace

std::vector<uint8_t> EncodeSettings(const GameSettings& s) {
    uint8_t b0 = 0;
    b0 |= static_cast<uint8_t>(static_cast<uint8_t>(s.levels) & 0x03);
    b0 |= static_cast<uint8_t>(s.matchThemes ? 0x04 : 0);
    b0 |= static_cast<uint8_t>((static_cast<uint8_t>(s.enemies) & 0x03) << 3);
    b0 |= static_cast<uint8_t>(s.waterEnemiesAnywhere ? 0x20 : 0);
    b0 |= static_cast<uint8_t>(s.randomCharacter ? 0x40 : 0);
    return {b0, s.logicEnhancements,
            static_cast<uint8_t>((static_cast<uint8_t>(s.lostLevelsWorlds) & 0x03) | ((s.playAs & 0x0F) << 2) | (s.anyCast ? 0x40 : 0))};
}

bool DecodeSettings(uint8_t version, const std::vector<uint8_t>& blob, GameSettings& out) {
    if (version < 1 || version > 2 || blob.size() < (version == 1 ? 2u : 3u)) {
        return false;
    }
    const uint8_t b0 = blob[0];
    const uint8_t enemies = static_cast<uint8_t>((b0 >> 3) & 0x03);
    if (enemies > 2 || (b0 & 0x80) != 0) {
        return false;
    }
    GameSettings s;
    s.levels = static_cast<LevelShuffle>(b0 & 0x03);
    s.matchThemes = (b0 & 0x04) != 0;
    s.enemies = static_cast<EnemyShuffle>(enemies);
    s.waterEnemiesAnywhere = (b0 & 0x20) != 0;
    s.randomCharacter = (b0 & 0x40) != 0;
    s.logicEnhancements = blob[1];
    if (version >= 2) {
        const uint8_t worlds = blob[2] & 0x03;
        const uint8_t playAs = static_cast<uint8_t>((blob[2] >> 2) & 0x0F);
        const bool anyCast = (blob[2] & 0x40) != 0;
        if (worlds > 2 || playAs > kCharacterCount || (blob[2] & 0x80) != 0 || (anyCast && !s.randomCharacter)) {
            return false;
        }
        s.lostLevelsWorlds = static_cast<LostLevelsWorlds>(worlds);
        s.playAs = playAs;
        s.anyCast = anyCast;
    }
    out = s;
    return true;
}

std::vector<uint8_t> EncodeRunSettings(uint8_t games, const GameSettings (&settings)[kGameCount]) {
    std::vector<uint8_t> blob{static_cast<uint8_t>(games & 0x0F)};
    for (int g = 0; g < kGameCount; ++g) {
        if (games & (1u << g)) {
            const std::vector<uint8_t> part = EncodeSettings(settings[g]);
            blob.insert(blob.end(), part.begin(), part.end());
        }
    }
    return blob;
}

uint8_t RunGames(uint8_t version, const std::vector<uint8_t>& blob) {
    if (version != kRunSettingsVersion || blob.empty() || (blob[0] & 0xF0) != 0) {
        return 0;
    }
    const uint8_t games = blob[0];
    int count = 0;
    for (int g = 0; g < kGameCount; ++g) count += (games >> g) & 1;
    return blob.size() == 1u + 3u * static_cast<size_t>(count) ? games : 0;
}

bool DecodeSettingsForGame(uint8_t version, const std::vector<uint8_t>& blob, uint8_t game, GameSettings& out) {
    if (version != kRunSettingsVersion) {
        return DecodeSettings(version, blob, out);
    }
    const uint8_t games = RunGames(version, blob);
    if (game >= kGameCount || !(games & (1u << game))) {
        return false;
    }
    size_t at = 1;
    for (uint8_t g = 0; g < game; ++g) {
        if (games & (1u << g)) at += 3;
    }
    return DecodeSettings(2, std::vector<uint8_t>(blob.begin() + static_cast<std::ptrdiff_t>(at),
                                                  blob.begin() + static_cast<std::ptrdiff_t>(at + 3)),
                          out);
}

std::string DescribeSettings(const GameSettings& s, uint8_t game) {
    static const char* kLevels[] = {"off", "within worlds", "any world", "other games"};
    static const char* kEnemies[] = {"off", "this game", "all games"};
    std::string text = "Levels: ";
    text += kLevels[static_cast<int>(s.levels) & 3];
    if (s.levels != LevelShuffle::Off && s.matchThemes) {
        text += ", matched themes";
    }
    text += " | Enemies: ";
    text += kEnemies[static_cast<int>(s.enemies) % 3];
    if (s.enemies != EnemyShuffle::Off && s.waterEnemiesAnywhere) {
        text += ", water anywhere";
    }
    text += " | Character: ";
    text += s.randomCharacter ? (s.anyCast ? "random, every game's cast" : "random")
            : s.playAs != 0   ? std::string("always ") + CharacterName(static_cast<Character>(s.playAs - 1))
                              : "normal";
    if (game == 1) {
        static const char* kWorlds[] = {"worlds 1-8", "worlds 1-9 then A-D", "worlds 1-D together"};
        text += " | Worlds: ";
        text += kWorlds[static_cast<int>(s.lostLevelsWorlds) % 3];
    }
    if (s.logicEnhancements & 0x01) {
        text += " | NES brick bounce";
    }
    if (game == 3 && (s.logicEnhancements & 0x02)) {
        text += " | Drawbridge Controller";
    }
    if (game == 3 && ChestShare(s) != 0) {
        static const char* kShares[] = {"", "some", "half", "all"};
        text += std::string(" | Other games' items in ") + kShares[ChestShare(s)] + " chests";
    }
    if (game == 3 && CountedBox(s)) {
        text += " | Counted item box";
    }
    return text;
}

std::string FormatSeedCode(const SeedCode& code) {
    std::vector<uint8_t> bytes;
    bytes.push_back(code.settingsVersion);
    bytes.push_back(static_cast<uint8_t>(code.settings.size()));
    bytes.insert(bytes.end(), code.settings.begin(), code.settings.end());
    for (int i = 0; i < 8; ++i) {
        bytes.push_back(static_cast<uint8_t>(code.seed >> (8 * i)));
    }
    bytes.push_back(CheckByte(bytes));

    // Five bits at a time, most significant first.
    std::string digits;
    uint32_t acc = 0;
    int bits = 0;
    for (uint8_t b : bytes) {
        acc = (acc << 8) | b;
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            digits += kCrockford[(acc >> bits) & 0x1F];
        }
    }
    if (bits > 0) {
        digits += kCrockford[(acc << (5 - bits)) & 0x1F];
    }

    std::string text = "SMAS";
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i % 4 == 0) {
            text += '-';
        }
        text += digits[i];
    }
    return text;
}

std::optional<SeedCode> ParseSeedCode(std::string_view text) {
    std::string digits;
    for (char c : text) {
        if (c == '-' || c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            continue;
        }
        digits += c;
    }
    if (digits.size() >= 4) {
        std::string head = digits.substr(0, 4);
        for (char& c : head) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        if (head == "SMAS") {
            digits.erase(0, 4);
        }
    }

    std::vector<uint8_t> bytes;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : digits) {
        const int v = CrockfordValue(c);
        if (v < 0) {
            return std::nullopt;
        }
        acc = (acc << 5) | static_cast<uint32_t>(v);
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<uint8_t>(acc >> bits));
        }
    }
    // version, length, settings, 8 seed bytes, check byte
    if (bytes.size() < 11) {
        return std::nullopt;
    }
    const size_t settingsSize = bytes[1];
    const size_t total = 2 + settingsSize + 8 + 1;
    if (bytes.size() < total) {
        return std::nullopt;
    }
    bytes.resize(total); // drop the padding digit's partial byte, if any
    const std::vector<uint8_t> body(bytes.begin(), bytes.end() - 1);
    if (CheckByte(body) != bytes.back()) {
        return std::nullopt;
    }
    SeedCode code;
    code.settingsVersion = bytes[0];
    code.settings.assign(bytes.begin() + 2, bytes.begin() + 2 + static_cast<ptrdiff_t>(settingsSize));
    for (int i = 0; i < 8; ++i) {
        code.seed |= static_cast<uint64_t>(bytes[2 + settingsSize + static_cast<size_t>(i)]) << (8 * i);
    }
    return code;
}

std::string FormatSeed(uint64_t seed) {
    std::string digits;
    for (int i = 12; i >= 0; --i) {
        digits += kCrockford[(seed >> (5 * i)) & 0x1F];
    }
    std::string text;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && i % 4 == 0) text += '-';
        text += digits[i];
    }
    return text;
}

std::optional<uint64_t> ParseSeed(std::string_view text) {
    uint64_t seed = 0;
    int count = 0;
    for (char c : text) {
        if (c == '-' || c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            continue;
        }
        const int v = CrockfordValue(c);
        if (v < 0 || (count == 0 && v > 0x0F) || ++count > 13) {
            return std::nullopt;
        }
        seed = (seed << 5) | static_cast<uint64_t>(v);
    }
    return count == 13 ? std::optional<uint64_t>(seed) : std::nullopt;
}

uint64_t RandomSeed() {
    std::random_device device;
    uint64_t state = (static_cast<uint64_t>(device()) << 32) ^ device();
    state ^= static_cast<uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    return SplitMix64(state);
}

} // namespace Randomizer
