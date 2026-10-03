// Enhancements: everything that changes how a game behaves. All of it is
// opt-in and per game, and the faithful path (and every Mesen compare)
// stays untouched while it is off, per CLAUDE.md's "Cross-game
// enhancements" gate. Quality of Life options reach the game through its
// own Options struct (UI/GameOptions.h); the cheats are RAM writes after
// each frame (UI/GameTools.cpp).

#include <imgui.h>

#include <string>

#include "UI/GameOptions.h"
#include "UI/GameTools.h"
#include "UI/Menu.h"
#include "UI/SaveModes.h"
#include "UI/UIContext.h"
#include "UI/Widgets.h"

namespace {

std::string CheatCVar(UI::GameID game, const char* cheat) {
    return std::string("gCheats.") + UI::GameFileTag(game) + "." + cheat;
}

void BrickBounceCheckbox(const char* cvar) {
    UI::CVarCheckbox("Bounce off bricks like the NES", cvar, false,
                     "When big Mario breaks a brick, he falls straight back down, as in the NES original. "
                     "SMAS keeps him rising slowly into the gap the brick leaves, where the blocks either "
                     "side catch him and stop him dead. The disassembly flags that as a retail glitch.");
}

void ForgivingDamageCheckbox(const char* cvar) {
    UI::CVarCheckbox("Forgiving Damage", cvar, false,
                     "A hit on fire Mario takes the fire flower and leaves him super, as in later Mario games, "
                     "instead of shrinking him straight to small. Super Mario still shrinks as usual.");
}

// A checkbox ticked and locked in Archipelago mode, whose files always use
// the option (UI/SaveModes.h): Enhanced Save, SMB2's Bonus Chance wagers.
void ArchipelagoForcedCheckbox(UI::UIContext& ctx, const char* label, const char* cvar, const char* tooltip) {
    if (!UI::EnhancedSaveForced(ctx)) {
        UI::CVarCheckbox(label, cvar, false, tooltip);
        return;
    }
    bool on = true;
    ImGui::BeginDisabled();
    ImGui::Checkbox(label, &on);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("(always on in Archipelago mode)");
}

void EnhancedSaveCheckbox(UI::UIContext& ctx, const char* cvar, const char* tooltip) {
    ArchipelagoForcedCheckbox(ctx, "Enhanced Save", cvar, tooltip);
}

void DrawSmb1QualityOfLife(UI::UIContext& ctx) {
    UI::SectionHeader("Physics");
    BrickBounceCheckbox(UI::kCVarSmb1NesBrickBounce);
    UI::SectionHeader("Damage");
    ForgivingDamageCheckbox(UI::kCVarSmb1ForgivingDamage);
    UI::SectionHeader("Saving");
    EnhancedSaveCheckbox(ctx, UI::kCVarSmb1EnhancedSave,
                     "Game select lets you start from any level you have reached, not just the start of a "
                     "world, the way The Lost Levels does. Each save records the furthest world and level in "
                     "a separate fileNex.sav beside the file, so the vanilla save stays as it is. Progress "
                     "counts from the first save made with this on.");
}

void DrawSmb2QualityOfLife(UI::UIContext& ctx) {
    UI::SectionHeader("Health");
    UI::CVarCheckbox("Keep Extra Hearts", UI::kCVarSmb2KeepExtraHearts, false,
                     "The extra hearts from subspace mushrooms stay with you from level to level, and each level "
                     "starts with the meter full. Only losing a life takes them away (and puts that level's "
                     "mushrooms back). Once you have all four hearts, subspace mushrooms turn green: each one "
                     "heals you and gives an extra life. Hearts are not saved to the file, so they start over "
                     "when you load it. (With it on, SMB2 Mushrooms from SMB3's counted item box matter less: "
                     "their extra hearts are for one level, and this already keeps the ones you find.)");
    UI::SectionHeader("Bonus Chance");
    ArchipelagoForcedCheckbox(ctx, "Bonus Chance Wagers", UI::kCVarSmb2BonusWager,
                              "Bet more than one coin on a spin of the Bonus Chance: before you stop the first "
                              "reel, Up adds a coin to the bet and Down takes one back (hold to go faster). The "
                              "lives a spin wins are multiplied by its bet, still up to 99, and the bet stays for "
                              "the next spin. Coins from Archipelago can pile up to 99, which would otherwise take "
                              "99 spins.");
    UI::SectionHeader("Saving");
    EnhancedSaveCheckbox(ctx, UI::kCVarSmb2EnhancedSave,
                     "Game select lets you start from any level you have reached, not just the start of a "
                     "world, the way The Lost Levels does. SMB2 already saves the furthest level; the SMAS "
                     "menu just never offered it.");
}

void DrawSmb3QualityOfLife(UI::UIContext& ctx) {
    UI::SectionHeader("Item Box");
    {
        const char* tooltip =
            "The map's item box keeps one slot for each kind of item you have, with a count, instead of 28 "
            "single items: use one and the slot stays while any are left. The counts are kept with the "
            "file. Turning it on counts what the box already holds. A Randomizer seed keeps the box as it was "
            "when the seed was made, and a multi-game seed always uses it. In a run with other games, their items "
            "get slots too: a Mushroom or Fire Flower powers up that game's characters, a Starman starts its "
            "next level with star power, and an SMB2 Mushroom adds a heart for SMB2's next level (up to two; "
            "SMB2's Keep Extra Hearts already keeps the hearts you find, so they matter less with it on).";
        const std::optional<bool> seeded = UI::SeedCountedBox(ctx);
        if (UI::EnhancedSaveForced(ctx) || seeded) {
            bool on = UI::EnhancedSaveForced(ctx) || *seeded;
            ImGui::BeginDisabled();
            ImGui::Checkbox("Counted Item Box", &on);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextDisabled(UI::EnhancedSaveForced(ctx) ? "(always on in Archipelago mode)" : "(fixed by this file's seed)");
        } else {
            UI::CountedBoxCheckbox("Counted Item Box", tooltip);
        }
    }
    UI::SectionHeader("Saving");
    EnhancedSaveCheckbox(ctx, UI::kCVarSmb3EnhancedSave,
                     "Reloading a file keeps the levels you cleared on its furthest world (they show as your M "
                     "or L panels), not only the fortresses and locks, and a cleared level can be entered "
                     "again. Toad houses and spade panels come back as they always have. Your power-up is "
                     "saved and restored too, in a separate fileNex.sav beside the file. A game over still "
                     "resets the world's levels, as the game intends.");
}

void DrawSmbllQualityOfLife(UI::UIContext&) {
    UI::SectionHeader("Physics");
    BrickBounceCheckbox(UI::kCVarSmbllNesBrickBounce);
    UI::SectionHeader("Damage");
    ForgivingDamageCheckbox(UI::kCVarSmbllForgivingDamage);
}

void DrawCheats(UI::UIContext&, UI::GameID game) {
    const UI::GameTools* tools = UI::ToolsFor(game);
    UI::SectionHeader("Cheats");
    UI::CVarCheckbox("Infinite lives", CheatCVar(game, "InfiniteLives").c_str(), false,
                     "Tops the life counter back up to 4 whenever it falls below.");
    UI::CVarCheckbox("Invincible", CheatCVar(game, "Invincible").c_str(), false,
                     "Keeps the game's own post-hit timer running, so enemies and hazards that hurt cannot. "
                     "The player flickers, as after any hit. Pits, crushing and running out of time still kill.");
    if (tools && tools->HasHealth()) {
        UI::CVarCheckbox("Always full health", CheatCVar(game, "FullHealth").c_str(), false,
                         "Refills the life meter to its current maximum whenever it drops.");
    }
    ImGui::Spacing();
    UI::Notice("Cheats are saved per game and act only while that game runs.");
}

void DrawRetailFixes(UI::UIContext&) {
    UI::Notice("Nothing here yet. The faithful port reproduces the cartridge's own glitches on purpose; toggles "
               "that fix individual retail bugs will live here, off by default, built the same way as the "
               "Quality of Life options.");
}

} // namespace

UI_REGISTER(RegisterEnhancementSections) {
    UI::RegisterSection("Enhancements", "Quality of Life", 0)
        .Keywords("qol brick bounce nes physics enhanced save level select power-up forgiving damage fire hearts health")
        .Game(UI::GameID::SMB1, DrawSmb1QualityOfLife)
        .Game(UI::GameID::LostLevels, DrawSmbllQualityOfLife)
        .Game(UI::GameID::SMB2, DrawSmb2QualityOfLife)
        .Game(UI::GameID::SMB3, DrawSmb3QualityOfLife);
    UI::RegisterSection("Enhancements", "Cheats", 10)
        .Keywords("lives invincible invincibility health god")
        .Games(DrawCheats);
    UI::RegisterSection("Enhancements", "Retail Fixes", 20).Keywords("glitch bug fix").Common(DrawRetailFixes);
}
