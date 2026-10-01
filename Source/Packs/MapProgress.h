#pragma once

#include <array>
#include <filesystem>
#include <optional>

#include "Games/Common/LevelSource.h"

// Where each save file left a pack's SMB3 maps (docs/EDITOR_PLAN.md §3 item
// 6): the map being played and every map's cleared panels, which can be any
// number of maps, so they live beside the pack's Custom save set
// (Games::SMAS::SaveData::CustomSetDirectory) as smb3maps.bin rather than in
// SRAM. SMB3 marks a file that has them in its Enhanced Save block
// (EnhancedSave::kSmb3PackMapValid), which the shell clears with the file, so
// an erased file's maps are not picked up again.
namespace Packs {

using MapProgressFiles = std::array<std::optional<Games::Smb3MapProgress>, 4>;

MapProgressFiles LoadMapProgress(const std::filesystem::path& saveSetDir);
bool SaveMapProgress(const std::filesystem::path& saveSetDir, const MapProgressFiles& files);

} // namespace Packs
