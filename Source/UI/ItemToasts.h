// Archipelago's received items, announced (the user, 2026-09-30): a timed
// notice in a rounded box in the bottom right of the game picture -- the
// item's own sprite, its name in its class colour, and who sent it. Up to
// three at once, newest at the bottom; a flood (a file joining a multiworld
// with many items waiting) collapses into "and N more".

#pragma once

#include <cstdint>
#include <string>

namespace UI {

struct UIContext;

struct ItemToast {
    uint32_t item = 0;  // the catalogue's item ID (Randomizer/Items.h)
    std::string from;   // "from <player>", "found by you", "a starting item"
    unsigned flags = 0; // Archipelago's: progression 1, useful 2, trap 4
};

void PushItemToast(ItemToast toast);
// Three sample notices (the Archipelago page's preview button, and the
// SOUP_TOAST_PREVIEW environment variable at startup).
void PushSampleItemToasts();

// Into the background draw list, after the game picture and before every
// window: the menu covers it, F1 does not hide it.
void DrawItemToasts(UIContext& ctx);

// AP2 2c: while a level's intro shows and the running file's characters are
// items, a banner at the top of the game picture -- the pick's own sprite,
// his name, and L / R (UI/SaveModes.h, ServiceCharacterPicker).
void DrawCharacterPicker(UIContext& ctx);

} // namespace UI
