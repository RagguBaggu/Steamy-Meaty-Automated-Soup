#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Randomizer/Items.h"
#include "Randomizer/Record.h"
#include "Randomizer/Settings.h"

// The app's half of the save modes and the randomizer's records
// (docs/RANDOMIZER_PLAN.md §2-§3). The shell (Games::SMAS::Boot) only asks:
// L/R on game select, a Randomizer-mode start with no record, an erase.
// This file answers -- it switches Games::SMAS::SaveData, makes records (for
// the Randomizer menu's seed panel), and draws the mode text, the "MULTI"
// marks and the no-seed notice.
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
// carries out the shell's save-mode step, drops an erased file's record (a
// multi-game seed's other games with it), and reads the pad for the no-seed
// notice (A or Start: the Randomizer menu; B: back) and for Archipelago's
// start request (below).
void ServiceShellRequests(UIContext& ctx);

// The running save file (0-3, A-D) outside Normal mode and the attract demos.
std::optional<int> RunningSaveFile(UIContext& ctx);

// --- Archipelago mode's files and the connected room (docs/AP1_PLAN.md §4) ---

// The connected room's seed, "" when there is none; set once a frame by the
// Archipelago client (UI/Archipelago.cpp). Game select asks before starting
// what Randomizer::ArchipelagoStartsToAsk names for it: offline, every file
// tied to a multiworld plays its run's games.
void SetArchipelagoRoomSeed(const std::string& seed);
const std::string& ArchipelagoRoomSeed();

// An Archipelago-mode start game select stopped (ArchipelagoStartsToAsk),
// with the pad since it was stopped: B pressed (back), and how many game
// frames Y has been held (for a file of another multiworld: start it over at
// kArchipelagoStartOverHold).
struct ArchipelagoStartRequest {
    int file = 0;
    int game = 0;
    bool back = false;
    int startOverHeld = 0;
};
inline constexpr int kArchipelagoStartOverHold = 60;
std::optional<ArchipelagoStartRequest> PendingArchipelagoStart(UIContext& ctx);
// false: back to the file window. true: start it (once it is tied, or
// started over).
void AnswerArchipelagoStart(UIContext& ctx, bool proceed);
// Ties `file` to `link`'s multiworld with its run's records (from slot_data,
// Randomizer::RecordsFromArchipelago). For a file not tied to one yet, or
// tied to it without records. Only while the shell runs; false if refused.
bool TieArchipelagoFile(UIContext& ctx, int file, const Randomizer::ArchipelagoLink& link,
                        const std::vector<Randomizer::Record>& records);
// Deletes `file` in every game -- each game's save back to NEW, its Enhanced
// Save sections, its checks, item colours and multiworld -- and ties it to
// `link`'s multiworld instead, with `records`. Only while the shell runs;
// false if refused.
bool StartArchipelagoFileOver(UIContext& ctx, int file, const Randomizer::ArchipelagoLink& link,
                              const std::vector<Randomizer::Record>& records);

// Every host frame, inside the ImGui frame: the no-seed notice while the
// shell is waiting on a Randomizer-mode start with no seed.
void DrawRandomizerPrompt(UIContext& ctx);

// After the PPU renders a frame, before it is shown: on game select, the
// save mode's name and the L/R hints, and "MULTI" beside a file that belongs
// to a multi-game seed, drawn in SMB1's own font straight into the 256x224
// picture. Nothing in VRAM, CGRAM or OAM changes.
void DrawFrameOverlay(UIContext& ctx, uint32_t* framebuffer);

// --- The seed panel (Randomizer > Seeds, UI/Sections/Randomizer.cpp) --------

// A seed to make: one game or several, with one set of options for all of
// them (plan §9, "the seed panel"), on one file slot.
struct SeedRequest {
    bool multi = false;
    uint8_t games = 0;                // bit n: game n (0 SMB1, 1 The Lost Levels, 2 SMB2U, 3 SMB3)
    Randomizer::GameSettings options; // every game's; RequestSettings fits them to each
    int file = 0;                     // 0-3: A-D
    std::optional<uint64_t> seed;     // nullopt: a random one
    // A pasted seed code's exact settings (Randomizer::SeedCode): generated as
    // they are, so the code reproduces its seed. nullopt: `options`.
    std::optional<std::pair<uint8_t, std::vector<uint8_t>>> codeSettings;
    // A multi-game seed with SMB3 and another game: how many of SMB3's Toad
    // house chests hold another game's item (0 none, 1 some, 2 half, 3 all;
    // Randomizer::ChestShare, docs/ITEM_BOX_PLAN.md).
    uint8_t chestShare = 0;
    // SMB3's counted item box, fixed into the seed (kCVarSmb3CountedBox as it
    // stands; Randomizer::kCountedBoxBit).
    bool countedBox = false;
};

// What generating a request on its slot would do.
struct SlotCheck {
    bool allowed = false;      // Randomizer mode, and the shell (not a game) is running
    bool multiExists = false;  // refused: a multi-game seed on a slot that has one
    uint8_t overwrites = 0;    // the request's games whose file on the slot has a seed or progress
    uint8_t alsoErases = 0;    // other games that go with them (the rest of a multi-game seed)
    std::string reason;        // why not allowed, or what the overwrite loses
};
SlotCheck CheckSeedSlot(UIContext& ctx, const SeedRequest& request);
// The settings blob a request generates (settings version 3, a run of its
// games): `options` for each game, less what that game cannot do or what
// only means something for another (The Lost Levels' worlds, SMB2's water),
// with the logic-relevant Enhancements snapshotted in (plan §2.4).
std::vector<uint8_t> RequestSettings(const SeedRequest& request);
// Erases what CheckSeedSlot listed, then makes the records: game select shows
// each game's file on the slot at its first level. False (and `error`) if the
// check refuses it or a setting is not built.
bool GenerateSeed(UIContext& ctx, const SeedRequest& request, std::string& error);

// The no-seed notice's way into the panel: the file and game to preselect,
// taken once by the panel's next draw.
struct SeedPanelTarget {
    int file = 0;
    int game = 0;
};
std::optional<SeedPanelTarget> TakeSeedPanelTarget();

// The running file's record for `game`, or nullptr: in Normal mode, during
// an attract demo, or when the file has none. Randomizer mode's come from its
// seeds, Archipelago mode's from the slot's slot_data.
const Randomizer::Record* ActiveRecord(UIContext& ctx, int game);

// The running file's characters for `game` (R4 unit 6, plan §6), for its
// Options: whether it keeps his profile (a randomized file), who plays each
// slot (Randomizer::CharacterIndex; empty unless the Mario randomizer or
// "always play as" asks), and each of its characters' profile power-up.
struct CharacterOptions {
    bool profiles = false;
    std::vector<uint8_t> slots;
    std::array<uint8_t, 4> powerUps{};
    // The Mario randomizer from every game's cast (R6.4): each slot's guest
    // player (Randomizer::SlotGuests), and every character's profile power-up.
    std::vector<int8_t> slotGuests;
    std::array<uint8_t, 10> guestPowerUps{};
};
CharacterOptions ActiveCharacters(UIContext& ctx, int game);

// "Always play as" (R6.4): the running file's chosen character, when he is
// not `game`'s own -- a guest player in `game`'s levels -- with his profile's
// power-up. Any of the file's records says (one run, one choice), so a level
// from a game outside the run hosts him too. `character` < 0: none.
struct GuestPlayerOptions {
    int8_t character = -1;
    uint8_t powerUp = 0;
};
GuestPlayerOptions ActiveGuestPlayer(UIContext& ctx, int game);
// The running file's "always play as" character (a Randomizer::Character),
// whichever game's, or -1.
int8_t ActivePlayAs(UIContext& ctx);

// AP2 2c, the characters as Archipelago items (ArchipelagoLink::characterItems):
// each game's own Mario plays its levels freely, every other character once
// received, picked at a level's intro -- SMB1's and The Lost Levels' level
// preview, SMB2's character select, SMB3's map -- with L and R. The pick is
// the file's "playing as" (kept) or, with the random character, a random
// received one rolled at each intro; it holds for the level that follows, a
// detour into another game's level included.
//
// Once a game frame, after it: the running game's intro, L and R, the roll.
void ServiceCharacterPicker(UIContext& ctx);
// Who plays `game`'s levels now; nullopt unless the running file's
// characters are items.
std::optional<Randomizer::Character> PickedCharacter(UIContext& ctx, int game);
// A detour into `game`'s level (no intro of its own): the pick, rolled anew
// when it is random and no intro showed just before.
std::optional<Randomizer::Character> PickForDetour(UIContext& ctx, int game);
// While an intro shows: the pick, for the banner (UI/ItemToasts.cpp).
std::optional<Randomizer::Character> PickerShowing(UIContext& ctx);
// SMB2's select under the picker: which of its four may be chosen (bit
// CharacterIndex; 0: no picker) and where the cursor should go (or -1).
struct Smb2SelectControl {
    uint8_t selectable = 0;
    int8_t wanted = -1;
};
Smb2SelectControl ActiveSmb2Select(UIContext& ctx);

// The level table the running file's record gives `game` (Record::levelMap),
// or empty: outside Randomizer mode, during an attract demo, or when the
// file has no record. UI::ApplyGameOptions hands it to the game.
std::vector<uint16_t> ActiveLevelMap(UIContext& ctx, int game);

// The check catalogue (Randomizer/Checks.h): whether the running file keeps
// `game`'s checks -- Archipelago mode, or Randomizer mode on a file with a
// record for it; never during an attract demo.
bool ChecksActive(UIContext& ctx, int game);
// What each of the running file's locations shows until it is checked
// (Randomizer::ItemClass, from the file's scouted classes): empty outside
// Archipelago mode, so the games tint nothing.
Randomizer::ItemClassLookup ItemClasses(UIContext& ctx);

// Archipelago mode: the running file's unlocks (Randomizer::UnlocksFrom its
// received items); nullopt outside Archipelago mode or an attract demo.
std::optional<Randomizer::Unlocks> ActiveUnlocks(UIContext& ctx);
// And its multiworld's access mode (docs/AP1_PLAN.md §10.1); nullopt for a
// file not tied to a multiworld, which nothing gates.
std::optional<Randomizer::AccessMode> ActiveAccessMode(UIContext& ctx);

// Archipelago mode, outside an attract demo: what turns on the play changes
// that make more checks (SMB3's every-chest Toad houses).
bool ArchipelagoActive(UIContext& ctx);
// Archipelago mode's files always use Enhanced Save, for every game that
// has it; the Enhancements page shows it ticked and locked.
bool EnhancedSaveForced(UIContext& ctx);
// The counted item box (docs/ITEM_BOX_PLAN.md): the file whose inventory the
// running game shows -- in any mode, not in the attract demos nor a pack's
// test level -- and whether the box is on (the Enhancements toggle; always in
// Archipelago mode and in a multi-game Randomizer seed).
std::optional<int> InventoryFile(UIContext& ctx);
bool CountedBoxOn(UIContext& ctx);
// The running Randomizer file's SMB3 seed's counted box, which no toggle
// changes (Randomizer::CountedBox, or a multi-game seed with SMB3 and another
// game); none when no SMB3 seed is running.
std::optional<bool> SeedCountedBox(UIContext& ctx);
// The counted box's toggle (kCVarSmb3CountedBox): turning it on is a click,
// turning it off asks first (the user, 2026-10-01) -- each file's counts go
// back into SMB3's 28 slots in a fixed order and what does not fit is lost
// (SMB3 Game::UnpackCountedBox).
void CountedBoxCheckbox(const char* label, const char* tooltip);
// Whether the file holds a Starman waiting for `game`'s next level (used from
// that game's slot in the box: Randomizer::InventoryPendingKind).
bool PendingStar(UIContext& ctx, uint8_t game);
// How many SMB2 Mushrooms wait for its next level (the same, kept to 255).
uint8_t PendingMushrooms(UIContext& ctx);
// A randomized run (Randomizer mode with a record for `game`, or
// Archipelago mode; never an attract demo): SMB3's cleared level panels can
// always be entered again.
bool RandomizedRun(UIContext& ctx, int game);


} // namespace UI
