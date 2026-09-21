#pragma once

#include <filesystem>

namespace Soup {
class Bus;
}

namespace Games::SMAS {

// SMAS's cartridge SRAM ($700000-$701FFF, 8KB -- see SRAM_Map_SMAS.asm in
// the disassembly) is one flat battery-backed image holding all 4 of the
// game's save files (SMB1/Lost Levels/SMB2U/SMB3 progress for each) plus a
// handful of cartridge-wide fields (which file is current, the shared
// SMB1/Lost Levels high score, ...). Real hardware just flashes that whole
// blob to the cart's SRAM chip. This port instead follows the Ship of
// Harkinian convention: a Save/ folder (resolved against the working
// directory, which must be the repo root -- see CLAUDE.md) holding one
// file per SNES save slot (file1.sav-file4.sav) plus a global.sav for the
// cartridge-wide fields, so a player can find, back up, or delete a single
// save the way they would on a modern game.
//
// This port targets SMAS alone, not SMASW -- SMW's own SRAM region
// ($1000 onward in the real cart) is never written by this build, so
// those bytes (along with the rest of the 8KB not claimed by a save file
// or global.sav -- mostly padding) are left zeroed on load, matching
// factory-fresh SRAM, and stay available as free space for this port's
// planned randomizer/Archipelago support.
class SaveData {
public:
    explicit SaveData(std::filesystem::path saveDirectory);

    // Reads file1.sav-file4.sav and global.sav from `saveDirectory` (a
    // missing or short file leaves the rest of its region zeroed) and
    // writes the reassembled 8KB image into `bus`'s SRAM.
    void LoadInto(Soup::Bus& bus) const;

    // Reads `bus`'s current SRAM image and splits it into
    // file1.sav-file4.sav and global.sav under `saveDirectory`, creating
    // the directory if needed.
    void SaveFrom(const Soup::Bus& bus) const;

private:
    std::filesystem::path saveDirectory_;
};

} // namespace Games::SMAS
