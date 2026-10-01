#include "Games/Common/PlayerCheats.h"

namespace Games {

bool PlayerInNormalPlay(uint8_t gameX2, const uint8_t* wram, bool levelFrameRan) {
    switch (gameX2) {
        case 2:
        case 4:
            // $0770 GameMode 1 (in a level), $0772 state 3 (gameplay running),
            // $0776 the pause menu down, $000F player state 8 (normal play).
            return wram[0x0770] == 0x01 && wram[0x0772] == 0x03 && wram[0x0776] == 0 && wram[0x000F] == 0x08;
        case 6:
            // $04C3 Player_CurrentHP: CODE_129A52 kills at none.
            return levelFrameRan && wram[0x04C3] != 0;
        case 8:
            // $BF Level_Player_DeathState clear.
            return levelFrameRan && wram[0x00BF] == 0;
        default:
            return false;
    }
}

void KeepInvulnerable(uint8_t gameX2, uint8_t* wram) {
    uint32_t timer = 0;
    switch (gameX2) {
        case 2:
        case 4: timer = 0x07AE; break; // kTimerHurt, the post-hit timer HurtPlayerFromSprite checks
        case 6: timer = 0x0085; break; // Player_HurtTimer: CODE_129A52 does nothing while it runs
        case 8: timer = 0x0552; break; // Level_Player_HurtTimer
        default: return;
    }
    if (wram[timer] < 0x02) wram[timer] = 0x02;
}

} // namespace Games
