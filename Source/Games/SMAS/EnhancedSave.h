#pragma once

#include <cstdint>

// "Enhanced Save" (the app's Enhancements > Quality of Life option): the
// extra progress the port keeps for a save file beyond what the cartridge
// saves. It lives in SRAM the cartridge never uses -- one 256-byte block
// per file at $700800-$700BFF, clear of the shell's tables (to $04A1) and
// of SMW's $1000 region, which the randomizer is to use -- and
// Games::SMAS::SaveData splits each block out to Save/fileNex.sav, so the
// vanilla file1-4.sav keep their exact size and bytes.
//
// Only code gated on an Enhanced Save option reads or writes these bytes,
// so with the option off nothing here is touched and SRAM stays as the
// cartridge leaves it. A block's game section is cleared when the shell
// erases that game's file, and ignored while the vanilla file is empty.
namespace Games::SMAS::EnhancedSave {

inline constexpr uint32_t kBase = 0x700800;
inline constexpr uint32_t kBlockSize = 0x100;
inline constexpr int kFileCount = 4;

// The block for save file `file` (0-3), as a bus address.
inline constexpr uint32_t Block(uint8_t file) {
    return kBase + static_cast<uint32_t>(file & 0x03) * kBlockSize;
}

// Per-game sections within a block. Each starts with a flag byte that is
// $01 once that game has written the section.
inline constexpr uint32_t kSmb1Section = 0x10;
inline constexpr uint32_t kSmb1Valid = kSmb1Section + 0; // $01 once SMB1 saved with the option on
inline constexpr uint32_t kSmb1World = kSmb1Section + 1; // furthest world reached, 0-based
inline constexpr uint32_t kSmb1Level = kSmb1Section + 2; // furthest level in it, 0-based (the display level)
inline constexpr uint32_t kSmb1SectionSize = 0x10;
// A content pack's campaign (docs/EDITOR_PLAN.md, E5 step 4), whatever the
// Enhanced Save option, as for SMB3's pack maps below: where the file is in
// it, for SMB1 here and The Lost Levels in its own section. Valid is $01
// once the game saved with a campaign; In is $01 once the file has reached
// the campaign's worlds (an Add campaign's start in the cartridge's own:
// $00); World and Level are its place in them, 0-based.
inline constexpr uint32_t kCampaignValid = 4;
inline constexpr uint32_t kCampaignIn = 5;
inline constexpr uint32_t kCampaignWorld = 6;
inline constexpr uint32_t kCampaignLevel = 7;
// And game select's pick of a place in it (the editors' leftover: worlds
// past what the file's own bytes can hold): PickValid $01 when the shell
// set it for the start it launched, PickWorld the campaign world (0-based;
// $FF: a cartridge world of an Add campaign, which the file's own bytes
// carry), PickLevel the level. The game takes it and clears PickValid.
inline constexpr uint32_t kCampaignPickValid = 8;
inline constexpr uint32_t kCampaignPickWorld = 9;
inline constexpr uint32_t kCampaignPickLevel = 10;
inline constexpr uint32_t kSmbllSection = 0x20;
inline constexpr uint32_t kSmbllSectionSize = 0x10;
// SMB2's: so far only a pack's campaign, at the same offsets (E8 step 5).
inline constexpr uint32_t kSmb2Section = 0x30;
inline constexpr uint32_t kSmb2SectionSize = 0x10;

inline constexpr uint32_t kSmb3Section = 0x40;       // to the end of the block
inline constexpr uint32_t kSmb3Valid = kSmb3Section + 0;   // $01 once SMB3 saved with the option on
inline constexpr uint32_t kSmb3PowerUp = kSmb3Section + 1; // +0 Mario's, +1 Luigi's ($0747/$0748)
// Every world's clears, not only the current world's (SMB3 keeps one world's
// in $1D00): $01 once written. Then, per player (Mario's $30 bytes, then
// Luigi's), a bit for each of every world's clearable cells
// (Games::SMB3::EnhancedSaveMap::ClearableCells), world 1's first, from bit
// 7 of the first byte. The eight worlds have 279 cells; a player has 384 bits.
inline constexpr uint32_t kSmb3WorldsValid = kSmb3Section + 3;
inline constexpr uint32_t kSmb3WorldClears = kSmb3Section + 4;
inline constexpr uint32_t kSmb3WorldClearsPlayerSize = 0x30;
inline constexpr uint32_t kSmb3SectionSize = 0xC0;
static_assert(kSmb3WorldClears + 2 * kSmb3WorldClearsPlayerSize <= kSmb3Section + kSmb3SectionSize);
// A content pack's SMB3 maps (docs/EDITOR_PLAN.md §3), whatever the Enhanced
// Save option: $01 once SMB3 saved on a pack map, then the map's index (a
// word). The maps' clears are the pack's own file's (Packs/MapProgress.h);
// this marks that they belong to this file, and goes when the file does.
inline constexpr uint32_t kSmb3PackMapValid = kSmb3WorldClears + 2 * kSmb3WorldClearsPlayerSize;
inline constexpr uint32_t kSmb3PackMap = kSmb3PackMapValid + 1;
static_assert(kSmb3PackMap + 2 <= kSmb3Section + kSmb3SectionSize);

} // namespace Games::SMAS::EnhancedSave
