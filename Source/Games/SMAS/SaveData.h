#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Randomizer/Record.h"

namespace Soup {
class Bus;
}

namespace Games::SMAS {

// The save sets game select switches between with L and R
// (docs/RANDOMIZER_PLAN.md §2). Each has its own files; SRAM holds exactly
// one mode's at a time. Normal is the cartridge's own and keeps today's
// file names and bytes. Custom is the content pack in use's
// (docs/EDITOR_PLAN.md §9): the only set a pack's levels play in, so Normal
// stays the original games.
enum class SaveMode : uint8_t { Normal = 0, Randomizer = 1, Archipelago = 2, Custom = 3 };
inline constexpr int kSaveModeCount = 4;

// The modes whose files carry randomizer records.
inline bool ModeHasRecords(SaveMode mode) { return mode == SaveMode::Randomizer || mode == SaveMode::Archipelago; }

// "NORMAL", "RANDOMIZER", "ARCHIPELAGO", "CUSTOM": the game-select label's text.
const char* SaveModeName(SaveMode mode);
// The next mode round the cycle (step +1, R) or the previous one (-1, L).
// Custom is in the cycle only with a pack in use (`withCustom`).
SaveMode StepSaveMode(SaveMode mode, int step, bool withCustom);

// SMAS's cartridge SRAM ($700000-$701FFF, 8KB -- see SRAM_Map_SMAS.asm in
// the disassembly) is one flat battery-backed image holding all 4 of the
// game's save files (SMB1/Lost Levels/SMB2U/SMB3 progress for each) plus a
// handful of cartridge-wide fields (which file is current, the shared
// SMB1/Lost Levels high score, ...). Real hardware just flashes that whole
// blob to the cart's SRAM chip. This port instead follows the Ship of
// Harkinian convention: a Save/ folder (in the working directory -- the
// repo root in a development build, the executable's folder in a release,
// Platform/DataRoot.h) holding one file per SNES save slot
// (normal/file1.sav-file4.sav) plus a global.sav for the cartridge-wide
// fields, so a player can find, back up, or delete a single save the way
// they would on a modern game.
//
// This port targets SMAS alone, not SMASW -- SMW's own SRAM region
// ($1000 onward in the real cart) is never written by this build, so
// those bytes (along with the rest of the 8KB not claimed by a save file
// or global.sav -- mostly padding) are left zeroed on load, matching
// factory-fresh SRAM, and stay available as free space for this port's
// planned randomizer/Archipelago support.
//
// One exception: Enhanced Save's per-file blocks (Games/SMAS/EnhancedSave.h,
// $0800-$0BFF) round-trip too, each through its own file1ex.sav-file4ex.sav
// beside the vanilla file, written only once there is something in it.
//
// Save modes (docs/RANDOMIZER_PLAN.md §2): each mode keeps its files in
// its own folder under Save/ (ModeDirectory), with global.sav alone at the
// top:
//
//   Save/global.sav
//   Save/normal/      fileN.sav, fileNex.sav
//   Save/randomizer/  fileNrand.sav, fileNexrand.sav, globalrand.sav
//   Save/ap/<slot>/   fileNap.sav, fileNexap.sav, globalap.sav
//   Save/packs/<id>/  fileNcustom.sav, fileNexcustom.sav, globalcustom.sav
//
// The names keep their mode's suffix, so a file moved by hand still says
// whose it is. Before 2026-10-02 the Normal, Randomizer and slotless
// Archipelago files sat directly in Save/; LoadInto moves any it finds
// there into their folders (MigrateFlatLayout). Their EX files also carry the mode's randomizer records
// after the 256-byte block (Randomizer/Record.h). A mode owns the file
// stripes, the EX blocks and four ranges of the cartridge-wide header
// (kModeOwnedRanges in SaveData.cpp: the current file and game, the
// hard-mode table, the top scores and SMB1's hard-mode carry-over);
// everything else in global.sav is shared. global.sav always holds
// Normal's copy of the mode-owned ranges, whatever mode is active.
//
// Archipelago mode keeps a save set per player slot: with a slot name set,
// its files live in Save/ap/<slot>/ (ArchipelagoSlotDirectory), so one
// player with several of this game's slots in a room never loads the wrong
// slot's progress. With none, they are directly in Save/ap/.
//
// Custom mode keeps a save set per pack the same way, in Save/packs/<id>/
// (CustomSetDirectory): fileNcustom.sav, fileNexcustom.sav,
// globalcustom.sav. It has no records.
class SaveData {
public:
    explicit SaveData(std::filesystem::path saveDirectory);

    // The mode LoadInto loads. Set it before LoadInto; afterwards use
    // SwitchMode.
    void SetMode(SaveMode mode) { mode_ = mode; }
    SaveMode Mode() const { return mode_; }

    // A NEW file's stripe (Boot::BlankFileStripe). With it set, a mode's
    // missing file loads as NEW; without it, as zeros -- which the
    // checksum passes and game select reads as a started world-1 file.
    void SetBlankFileStripe(const std::array<uint8_t, 0x120>& stripe) { blankStripe_ = stripe; }

    // The save directory given to the constructor ("Save").
    const std::filesystem::path& Directory() const { return saveDirectory_; }

    // Reads global.sav and the active mode's files from `saveDirectory` (a
    // missing or short file leaves the rest of its region zeroed, or NEW,
    // above) and writes the reassembled 8KB image into `bus`'s SRAM.
    void LoadInto(Soup::Bus& bus);

    // Reads `bus`'s current SRAM image and splits it into the active mode's
    // files and global.sav under `saveDirectory`, creating the directory if
    // needed. In the Randomizer and Archipelago modes a file is only
    // written once it exists or holds more than a NEW file, so looking at a
    // mode leaves nothing on disk.
    void SaveFrom(const Soup::Bus& bus);
    // The same from an 8KB SRAM image other than the bus's: during a detour,
    // the host's (Cartridge::PersistentSram).
    void SaveFrom(const uint8_t* image);

    // Saves the active mode, then loads `mode`'s files into SRAM in its
    // place (the stripes, the EX blocks, the mode-owned header ranges and
    // the records). The shared header is untouched. The shell must then
    // re-read its tables (Boot::OnSaveModeSwitched).
    void SwitchMode(Soup::Bus& bus, SaveMode mode);

    // The Archipelago slot whose save set Archipelago mode uses ("" for
    // none). Set it before LoadInto; afterwards use SwitchArchipelagoSlot,
    // which in Archipelago mode saves the old slot's files and loads the
    // new slot's (the shell must then re-read its tables, as after
    // SwitchMode). In the other modes it only takes effect when Archipelago
    // mode is next switched to.
    void SetArchipelagoSlot(std::string slot) { apSlot_ = std::move(slot); }
    const std::string& ArchipelagoSlot() const { return apSlot_; }
    void SwitchArchipelagoSlot(Soup::Bus& bus, const std::string& slot);
    // The folder a slot's files live in, under the save directory: the
    // name with anything but letters, digits, '-' and '_' made '_', then
    // a hash of the name as given, so names that tidy to the same text
    // stay apart ("ap/Mario_Fan-1c2b3a4d").
    static std::filesystem::path ArchipelagoSlotDirectory(const std::string& slot);

    // The pack whose save set Custom mode uses (its id, Packs::SaveSetName;
    // "" for none). As the Archipelago slot: set it before LoadInto,
    // afterwards SwitchCustomSet (in Custom mode, the old pack's files
    // saved and the new one's loaded; the shell must then re-read its
    // tables).
    void SetCustomSet(std::string id) { customSet_ = std::move(id); }
    const std::string& CustomSet() const { return customSet_; }
    void SwitchCustomSet(Soup::Bus& bus, const std::string& id);
    // "packs/<id tidied>-<hash>", as ArchipelagoSlotDirectory.
    static std::filesystem::path CustomSetDirectory(const std::string& id);

    // The active mode's randomizer records. Always empty in Normal mode.
    Randomizer::Store& Records() { return records_; }
    const Randomizer::Store& Records() const { return records_; }
    // A record changed since the last save; SRAM's own changes are the
    // caller's to notice (main.cpp compares a mirror).
    bool RecordsDirty() const { return records_.Dirty(); }

private:
    // The active mode's stripes, EX blocks, owned ranges and records into
    // `image`.
    void LoadModeFiles(uint8_t* image);
    // Where the active mode's files are: its folder under the save
    // directory (normal/, randomizer/, ap/<slot>/, packs/<id>/).
    std::filesystem::path ModeDirectory() const;
    // Moves the files the flat layout kept directly in the save directory
    // into their modes' folders. A file whose new place is taken is left
    // where it is.
    void MigrateFlatLayout() const;

    std::filesystem::path saveDirectory_;
    std::string apSlot_;
    std::string customSet_;
    SaveMode mode_ = SaveMode::Normal;
    std::optional<std::array<uint8_t, 0x120>> blankStripe_;
    // Normal's mode-owned header bytes while another mode is active.
    std::vector<uint8_t> normalOwned_;
    Randomizer::Store records_;
};

} // namespace Games::SMAS
