#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Randomizer/Record.h"
#include "Randomizer/Settings.h"

// The app's half of the save modes and the randomizer's records
// (docs/RANDOMIZER_PLAN.md §2-§3). The shell (Games::SMAS::Boot) only asks:
// L/R on game select, a Randomizer-mode start with no record, an erase.
// This file answers -- it switches Games::SMAS::SaveData, makes records,
// and draws the mode text and the new-file prompt.
namespace UI {

struct UIContext;

// The active save mode (Games::SMAS::SaveMode's value), so the app boots
// back into the mode it was left in.
inline constexpr const char* kCVarSaveMode = "gSaveMode";
// The Archipelago slot whose save set Archipelago mode uses
// (Games::SMAS::SaveData::SetArchipelagoSlot); "" for the unnamed set.
inline constexpr const char* kCVarArchipelagoSlot = "gArchipelago.SlotName";

// Switches Archipelago mode's save set to `slot`'s and remembers it. Only
// while the SMAS shell is running (title or game select), never under a
// game; false if refused.
bool SwitchArchipelagoSlot(UIContext& ctx, const std::string& slot);
// Whether that is allowed now: the shell, not a game, is running.
bool CanSwitchArchipelagoSlot(UIContext& ctx);

// After every game frame: takes the frame's checks into the running file,
// carries out the shell's save-mode step, drops an erased file's record, and
// reads the pad for the new-file prompt (A or Start: a random seed; B: back).
void ServiceShellRequests(UIContext& ctx);

// Every host frame, inside the ImGui frame: the "new randomized game"
// prompt while the shell is waiting for a record.
void DrawRandomizerPrompt(UIContext& ctx);

// After the PPU renders a frame, before it is shown: on game select, the
// save mode's name and the L/R hints, drawn in SMB1's own font straight
// into the 256x224 picture. Nothing in VRAM, CGRAM or OAM changes.
void DrawFrameOverlay(UIContext& ctx, uint32_t* framebuffer);

// The games a NEW randomized file's run plays (bit n: game n; plan §4.1
// "Games in the run"), for runs started from the Randomizer menu.
inline constexpr const char* kCVarRunGames = "gRandomizer.RunGames";
uint8_t RunGamesForNewFile();
// Randomizer mode's locked starts (Boot::Options::randomizerBlockedMask):
// file * 4 + game for each game a file's run leaves out -- or, on a file
// with no run yet, that the menu's run would leave out.
uint16_t RandomizerBlockedMask(UIContext& ctx);

// The Randomizer menu's settings for a new file of `game` (0 SMB1, 1 The
// Lost Levels, 2 SMB2U, 3 SMB3), with the logic-relevant Enhancements
// snapshotted in (plan §2.4).
Randomizer::GameSettings SettingsForNewFile(int game);

// The running file's record for `game`, or nullptr: outside Randomizer
// mode, during an attract demo, or when the file has none.
const Randomizer::Record* ActiveRecord(UIContext& ctx, int game);

// The level table the running file's record gives `game` (Record::levelMap),
// or empty: outside Randomizer mode, during an attract demo, or when the
// file has no record. UI::ApplyGameOptions hands it to the game.
std::vector<uint16_t> ActiveLevelMap(UIContext& ctx, int game);

// The check catalogue (Randomizer/Checks.h): whether the running file keeps
// `game`'s checks -- Archipelago mode, or Randomizer mode on a file with a
// record for it; never during an attract demo.
bool ChecksActive(UIContext& ctx, int game);
// Debug, until the Archipelago client scouts locations: every unchecked
// location with no class of its own shows one picked from its ID, so the
// tints can be seen (Randomizer::ItemClass).
inline constexpr const char* kCVarArchipelagoPreviewClasses = "gArchipelago.PreviewItemClasses";
// What each of the running file's locations shows until it is checked
// (Randomizer::ItemClass, from the file's scouted classes): empty outside
// Archipelago mode, so the games tint nothing.
Randomizer::ItemClassLookup ItemClasses(UIContext& ctx);

// Archipelago mode, outside an attract demo: what turns on the play changes
// that make more checks (SMB3's every-chest Toad houses).
bool ArchipelagoActive(UIContext& ctx);
// Archipelago mode's files always use Enhanced Save, for every game that
// has it; the Enhancements page shows it ticked and locked.
bool EnhancedSaveForced(UIContext& ctx);
// A randomized run (Randomizer mode with a record for `game`, or
// Archipelago mode; never an attract demo): SMB3's cleared level panels can
// always be entered again.
bool RandomizedRun(UIContext& ctx, int game);

// The Randomizer menu's CVar for one of `game`'s settings, e.g.
// "gRandomizer.SMB1.LevelShuffle".
const char* RandomizerCVar(int game, const char* setting);

} // namespace UI
