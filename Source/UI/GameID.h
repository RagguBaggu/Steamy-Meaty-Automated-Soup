#pragma once

#include <array>
#include <cstdint>

namespace UI {

// Which of the cartridge's programs is on the console. The cartridge
// itself says so through RAM_SMAS_Global_CurrentGameX2 ($7FFF00: 0 =
// shell, 2 = SMB1, 4 = SMBLL, 6 = SMB2U, 8 = SMB3); this is the UI's
// name for the same thing. `None` is the SMAS shell (title screen, game
// select) or no cartridge at all -- every game-specific tool is off.
enum class GameID : uint8_t { None, SMB1, LostLevels, SMB2, SMB3 };

// The four games in the order the menu's game tabs show them.
inline constexpr std::array<GameID, 4> kAllGames = {GameID::SMB1, GameID::LostLevels, GameID::SMB2,
                                                    GameID::SMB3};

inline GameID GameIDFromGameX2(uint8_t gameX2) {
    switch (gameX2) {
        case 0x02: return GameID::SMB1;
        case 0x04: return GameID::LostLevels;
        case 0x06: return GameID::SMB2;
        case 0x08: return GameID::SMB3;
        default: return GameID::None;
    }
}

// The label on a game tab.
inline const char* GameTabName(GameID id) {
    switch (id) {
        case GameID::SMB1: return "SMB 1";
        case GameID::LostLevels: return "Lost Levels";
        case GameID::SMB2: return "SMB 2";
        case GameID::SMB3: return "SMB 3";
        case GameID::None: break;
    }
    return "SMAS";
}

// A short name safe for file and directory names.
inline const char* GameFileTag(GameID id) {
    switch (id) {
        case GameID::SMB1: return "SMB1";
        case GameID::LostLevels: return "SMBLL";
        case GameID::SMB2: return "SMB2U";
        case GameID::SMB3: return "SMB3";
        case GameID::None: break;
    }
    return "SMAS";
}

} // namespace UI
