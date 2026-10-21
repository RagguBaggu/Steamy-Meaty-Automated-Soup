#pragma once

// The randomizer's level popup: with the levels shuffled, what a level slot
// plays -- the level and its game -- shown over the game picture. On SMB3's
// map it hovers above the panel the player stands on (Game::MapPanelUnderPlayer);
// at game select, over SMB1's, The Lost Levels' and SMB2's open file window,
// for the world and level selected. Off with kCVarLevelPeek.

namespace UI {

struct UIContext;

inline constexpr const char* kCVarLevelPeek = "gRandomizer.LevelPeek";

void DrawLevelPeek(UIContext& ctx);

} // namespace UI
