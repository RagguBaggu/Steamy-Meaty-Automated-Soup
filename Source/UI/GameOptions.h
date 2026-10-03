#pragma once

namespace UI {

struct UIContext;

// The Enhancements menu's settings, handed to the running game as its
// Options struct (e.g. Games::SMB1::Game::Options) before every frame.
// Game code never reads a CVar; with every option off it runs the
// cartridge's own behaviour, byte for byte.
//
// Each option is a CVar gEnhancements.<game>.<Name> (see GameOptions.cpp
// for the list), so adding one is: a field in the game's Options with the
// faithful default, the check where the game behaves differently, a line
// here to fill it, and a checkbox on the Enhancements page.
void ApplyGameOptions(UIContext& ctx);

// CVar names, shared by ApplyGameOptions and the Enhancements page.
inline constexpr const char* kCVarSmb1NesBrickBounce = "gEnhancements.SMB1.NesBrickBounce";
inline constexpr const char* kCVarSmbllNesBrickBounce = "gEnhancements.SMBLL.NesBrickBounce";
inline constexpr const char* kCVarSmb1EnhancedSave = "gEnhancements.SMB1.EnhancedSave";
inline constexpr const char* kCVarSmb2EnhancedSave = "gEnhancements.SMB2U.EnhancedSave";
inline constexpr const char* kCVarSmb3EnhancedSave = "gEnhancements.SMB3.EnhancedSave";
inline constexpr const char* kCVarSmb1ForgivingDamage = "gEnhancements.SMB1.ForgivingDamage";
inline constexpr const char* kCVarSmbllForgivingDamage = "gEnhancements.SMBLL.ForgivingDamage";
inline constexpr const char* kCVarSmb2KeepExtraHearts = "gEnhancements.SMB2U.KeepExtraHearts";
inline constexpr const char* kCVarSmb2BonusWager = "gEnhancements.SMB2U.BonusWager";
inline constexpr const char* kCVarSmb3CountedBox = "gEnhancements.SMB3.CountedItemBox";

} // namespace UI
