#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "Packs/Pack.h"

// The SMB1 / The Lost Levels campaign editor (docs/EDITOR_PLAN.md, E5 step
// 3): a pack's worlds for one game (Packs::Campaign). The overview is the
// worlds as rows of their levels, in play order; a click picks a world and a
// level. The inspector beside it has the campaign's mode, the picked world's
// label, the world it counts as and hard mode, its levels (moved, removed,
// added from the pack's levels and the cartridge's), and the worlds' own
// order. Undo and redo cover every change. The pack itself (opening,
// saving) is the caller's.
namespace Soup {
class Bus;
}

namespace Editor {

class CampaignEditor {
public:
    struct Host {
        std::function<void()> edited; // after every change: the pack is now unsaved
        // Play the campaign from world `world` (0-based), as a new game picked
        // there in game select starts it. Unset: no button.
        std::function<void(Packs::Game game, int world)> play;
        // The cartridge's bytes (its levels read for the checks below); null:
        // no checks.
        const Soup::Bus* rom = nullptr;
    };
    explicit CampaignEditor(Host host) : host_(std::move(host)) {}

    // The pack being edited and the game whose campaign it shows (the pack
    // must outlive the editor's use of it); Edit(nullptr, ...) shows none.
    void Edit(Packs::Pack* pack, Packs::Game game);
    // Edit(nullptr, ...) and the undo history gone (another pack opened).
    void Forget();
    bool Editing() const { return pack_ != nullptr; }
    const Packs::Campaign* Campaign() const;

    void DrawOverview();
    void DrawInspector();
    void HandleKeys(); // Ctrl+Z / Ctrl+Y

    // For a script or a check: the edits a person makes with the mouse.
    bool Create(bool fromCartridge); // a new campaign: the cartridge's worlds, or one empty world
    bool Remove();                   // the campaign gone
    bool SetMode(Packs::CampaignMode mode);
    bool AddWorld();                 // after the picked one, picked
    bool RemoveWorld();
    bool MoveWorld(int by);
    void PickWorld(int world) { world_ = world, level_ = -1; }
    int PickedWorld() const { return world_; }
    bool SetWorld(const std::string& label, int countsAs, bool hard);
    bool AddLevel(const Packs::CampaignLevel& level); // at the picked world's end
    bool RemoveLevel(int level);
    bool MoveLevel(int level, int by);
    void Undo();
    void Redo();

private:
    Packs::Campaign* Current();
    Packs::CampaignWorld* World();
    void Change(); // before an edit: the undo point
    void Edited();

    Host host_;
    Packs::Pack* pack_ = nullptr;
    Packs::Game game_ = Packs::Game::Smb1;
    int world_ = 0, level_ = -1;
    // The worlds whose Peach ending has no castle for her
    // (Packs::CampaignPeachWithoutCastle), for the campaign as it was.
    std::optional<Packs::Campaign> checked_;
    std::vector<int> peachless_;
    // Each game's campaign as it was (nothing: none), before each change.
    std::vector<std::optional<Packs::Campaign>> undo_, redo_;
    // The pack and game that history is for (Edit(nullptr) between keeps it).
    const Packs::Pack* historyPack_ = nullptr;
    Packs::Game historyGame_ = Packs::Game::Smb1;
};

} // namespace Editor
