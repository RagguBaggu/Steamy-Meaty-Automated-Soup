#pragma once

#include <cstdint>

// Not in the cartridges: the player-side cheats the port's Dev Tools
// (UI/GameTools.cpp) and the editor's test toggles (Source/Editor) share,
// as each game's own RAM puts them. `gameX2` is RAM_SMAS_Global_CurrentGameX2
// ($7FFF00: 2 SMB1, 4 The Lost Levels, 6 SMB2, 8 SMB3); `wram` the bus's
// WRAM (Soup::Bus::Wram()).
namespace Games {

// The player under normal control -- in a level, not dying, not in a pipe or
// a pause menu: SMB1/SMBLL by their own state bytes; SMB2 and SMB3 when
// their level engine ran this frame (`levelFrameRan`, from the game's
// SetDebugFrameHook) and the player is alive.
bool PlayerInNormalPlay(uint8_t gameX2, const uint8_t* wram, bool levelFrameRan);

// One frame of invincibility: the game's own post-hit timer kept running,
// so nothing that hurts the player does. A pit or a crushing still kills, as
// after any hit. Call it only while PlayerInNormalPlay.
void KeepInvulnerable(uint8_t gameX2, uint8_t* wram);

} // namespace Games
