#include "Editor/CampaignEditor.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include <imgui.h>

#include "Packs/Vanilla.h"

namespace Editor {

namespace {

constexpr size_t kUndoDepth = 200;

std::string LevelLabel(Packs::Game game, const Packs::CampaignLevel& level) {
    return level.kind == Packs::CampaignLevel::Kind::Pack ? level.name
                                                          : Packs::CartridgeLevelName(game, level.world, level.level);
}

// A cartridge world's name: 1-8, 9, A-D.
std::string WorldName(Packs::Game game, int world) {
    return Packs::CartridgeLevelName(game, static_cast<uint8_t>(world), 0).substr(0, 1);
}

} // namespace

void CampaignEditor::Edit(Packs::Pack* pack, Packs::Game game) {
    if (pack && (pack != historyPack_ || game != historyGame_)) {
        undo_.clear();
        redo_.clear();
        historyPack_ = pack;
        historyGame_ = game;
    }
    pack_ = pack;
    game_ = game;
    level_ = -1;
    const Packs::Campaign* c = Campaign();
    world_ = c ? std::clamp(world_, 0, std::max(0, static_cast<int>(c->worlds.size()) - 1)) : 0;
}

void CampaignEditor::Forget() {
    pack_ = nullptr;
    historyPack_ = nullptr;
    undo_.clear();
    redo_.clear();
    world_ = 0;
    level_ = -1;
}

const Packs::Campaign* CampaignEditor::Campaign() const {
    return pack_ ? pack_->FindCampaign(game_) : nullptr;
}

Packs::Campaign* CampaignEditor::Current() {
    if (!pack_) return nullptr;
    for (Packs::Campaign& c : pack_->campaigns) {
        if (c.game == game_) return &c;
    }
    return nullptr;
}

Packs::CampaignWorld* CampaignEditor::World() {
    Packs::Campaign* c = Current();
    if (!c || world_ < 0 || world_ >= static_cast<int>(c->worlds.size())) return nullptr;
    return &c->worlds[static_cast<size_t>(world_)];
}

void CampaignEditor::Change() {
    const Packs::Campaign* c = Campaign();
    undo_.push_back(c ? std::optional<Packs::Campaign>(*c) : std::nullopt);
    if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
}

void CampaignEditor::Edited() {
    if (host_.edited) host_.edited();
}

bool CampaignEditor::Create(bool fromCartridge) {
    if (!pack_ || Campaign()) return false;
    Change();
    Packs::Campaign c = Packs::CartridgeCampaign(game_);
    if (!fromCartridge) {
        c.worlds.resize(1);
        c.worlds[0].levels.clear();
    }
    pack_->campaigns.push_back(std::move(c));
    world_ = 0;
    level_ = -1;
    Edited();
    return true;
}

bool CampaignEditor::Remove() {
    if (!pack_ || !Campaign()) return false;
    Change();
    std::erase_if(pack_->campaigns, [&](const Packs::Campaign& c) { return c.game == game_; });
    Edited();
    return true;
}

bool CampaignEditor::SetMode(Packs::CampaignMode mode) {
    Packs::Campaign* c = Current();
    if (!c || c->mode == mode) return false;
    Change();
    c->mode = mode;
    Edited();
    return true;
}

bool CampaignEditor::AddWorld() {
    Packs::Campaign* c = Current();
    if (!c) return false;
    Change();
    const int at = c->worlds.empty() ? 0 : std::clamp(world_ + 1, 0, static_cast<int>(c->worlds.size()));
    Packs::CampaignWorld world;
    // It counts as the world before it, or the last the game has.
    world.countsAs = at > 0 ? c->worlds[static_cast<size_t>(at - 1)].countsAs
                            : static_cast<uint8_t>(c->mode == Packs::CampaignMode::Add ? Packs::CampaignWorlds(game_) - 1 : 0);
    world.hard = at > 0 && c->worlds[static_cast<size_t>(at - 1)].hard;
    c->worlds.insert(c->worlds.begin() + at, std::move(world));
    world_ = at;
    level_ = -1;
    Edited();
    return true;
}

bool CampaignEditor::RemoveWorld() {
    Packs::Campaign* c = Current();
    if (!c || !World()) return false;
    Change();
    c->worlds.erase(c->worlds.begin() + world_);
    world_ = std::clamp(world_, 0, std::max(0, static_cast<int>(c->worlds.size()) - 1));
    level_ = -1;
    Edited();
    return true;
}

bool CampaignEditor::MoveWorld(int by) {
    Packs::Campaign* c = Current();
    const int to = world_ + by;
    if (!c || !World() || to < 0 || to >= static_cast<int>(c->worlds.size())) return false;
    Change();
    std::swap(c->worlds[static_cast<size_t>(world_)], c->worlds[static_cast<size_t>(to)]);
    world_ = to;
    Edited();
    return true;
}

bool CampaignEditor::SetWorld(const std::string& label, int countsAs, bool hard) {
    Packs::CampaignWorld* world = World();
    if (!world || (!label.empty() && !Packs::CampaignLabelTile(label)) || countsAs < 0 ||
        countsAs >= Packs::CampaignWorlds(game_)) {
        return false;
    }
    if (world->label == label && world->countsAs == countsAs && world->hard == hard) return false;
    Change();
    world = World();
    world->label = label;
    world->countsAs = static_cast<uint8_t>(countsAs);
    world->hard = hard;
    Edited();
    return true;
}

bool CampaignEditor::AddLevel(const Packs::CampaignLevel& level) {
    if (!World()) return false;
    if (level.kind == Packs::CampaignLevel::Kind::Pack) {
        const Packs::Level* found = pack_->Find(level.name);
        if (!found || found->game != game_) return false;
    } else if (level.world >= Packs::CampaignWorlds(game_) || level.level >= Packs::CampaignWorldLevels(game_, level.world)) {
        return false;
    }
    Change();
    World()->levels.push_back(level);
    level_ = static_cast<int>(World()->levels.size()) - 1;
    Edited();
    return true;
}

bool CampaignEditor::RemoveLevel(int level) {
    Packs::CampaignWorld* world = World();
    if (!world || level < 0 || level >= static_cast<int>(world->levels.size())) return false;
    Change();
    world = World();
    world->levels.erase(world->levels.begin() + level);
    level_ = -1;
    Edited();
    return true;
}

bool CampaignEditor::MoveLevel(int level, int by) {
    Packs::CampaignWorld* world = World();
    const int to = level + by;
    if (!world || level < 0 || level >= static_cast<int>(world->levels.size()) || to < 0 ||
        to >= static_cast<int>(world->levels.size())) {
        return false;
    }
    Change();
    world = World();
    std::swap(world->levels[static_cast<size_t>(level)], world->levels[static_cast<size_t>(to)]);
    level_ = to;
    Edited();
    return true;
}

void CampaignEditor::Undo() {
    if (!pack_ || undo_.empty()) return;
    const Packs::Campaign* now = Campaign();
    redo_.push_back(now ? std::optional<Packs::Campaign>(*now) : std::nullopt);
    std::erase_if(pack_->campaigns, [&](const Packs::Campaign& c) { return c.game == game_; });
    if (undo_.back()) pack_->campaigns.push_back(*undo_.back());
    undo_.pop_back();
    level_ = -1;
    Edited();
}

void CampaignEditor::Redo() {
    if (!pack_ || redo_.empty()) return;
    const Packs::Campaign* now = Campaign();
    undo_.push_back(now ? std::optional<Packs::Campaign>(*now) : std::nullopt);
    std::erase_if(pack_->campaigns, [&](const Packs::Campaign& c) { return c.game == game_; });
    if (redo_.back()) pack_->campaigns.push_back(*redo_.back());
    redo_.pop_back();
    level_ = -1;
    Edited();
}

void CampaignEditor::HandleKeys() {
    if (ImGui::GetIO().WantTextInput) return;
    const bool ctrl = ImGui::GetIO().KeyCtrl;
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Z)) Undo();
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Y)) Redo();
}

void CampaignEditor::DrawOverview() {
    if (!pack_) return;
    const Packs::Campaign* c = Campaign();
    if (!c) {
        ImGui::TextUnformatted("The pack has no campaign for this game: its levels play only in the slots they take.");
        ImGui::Spacing();
        if (ImGui::Button("Start from the cartridge's worlds")) Create(true);
        ImGui::SameLine();
        if (ImGui::Button("Start with one empty world")) Create(false);
        return;
    }
    // The worlds a Peach ending would find no castle for.
    if (host_.rom && (!checked_ || !(*checked_ == *c))) {
        checked_ = *c;
        peachless_ = Packs::CampaignPeachWithoutCastle(*host_.rom, *pack_, *c);
    }
    for (const int w : peachless_) {
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f),
                           "World %d counts as %s, but its last level has no Peach (sprite $35): her ending walks to her in a castle\n"
                           "room like 8-4's last one, so it would find no one. End the world with such a castle.",
                           w + 1, c->game == Packs::Game::Smbll && c->worlds[static_cast<size_t>(w)].countsAs == 12 ? "D" : "8");
    }
    ImGui::TextDisabled(c->mode == Packs::CampaignMode::Add
                            ? "Add: the cartridge's game, then these worlds after its last."
                            : "Replace: these worlds are the game; a new game starts in the first.");
    ImGui::Separator();
    ImGui::BeginChild("worlds", ImVec2(0, 0));
    for (size_t w = 0; w < c->worlds.size(); ++w) {
        const Packs::CampaignWorld& world = c->worlds[w];
        ImGui::PushID(static_cast<int>(w));
        char head[96];
        if (game_ == Packs::Game::Smb2u) {
            std::snprintf(head, sizeof head, "World %s", Packs::CampaignShownLabel(*c, w).c_str()); // (SMB2: no counts-as, no hard)
        } else {
            std::snprintf(head, sizeof head, "World %s  (counts as %s%s)", Packs::CampaignShownLabel(*c, w).c_str(),
                          WorldName(game_, world.countsAs).c_str(), world.hard ? ", hard" : "");
        }
        if (ImGui::Selectable(head, world_ == static_cast<int>(w) && level_ < 0, 0, ImVec2(230.0f, 0.0f))) {
            PickWorld(static_cast<int>(w));
        }
        for (size_t k = 0; k < world.levels.size(); ++k) {
            ImGui::SameLine();
            ImGui::PushID(static_cast<int>(k));
            const Packs::CampaignLevel& level = world.levels[k];
            const std::string text = std::to_string(k + 1) + ": " + LevelLabel(game_, level);
            const bool own = level.kind == Packs::CampaignLevel::Kind::Pack;
            if (own) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.85f, 0.35f, 1.0f));
            const float width = ImGui::CalcTextSize(text.c_str()).x + 12.0f;
            if (ImGui::Selectable(text.c_str(), world_ == static_cast<int>(w) && level_ == static_cast<int>(k), 0,
                                  ImVec2(width, 0.0f))) {
                world_ = static_cast<int>(w);
                level_ = static_cast<int>(k);
            }
            if (own) ImGui::PopStyleColor();
            ImGui::PopID();
        }
        if (world.levels.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("(no levels: skipped)");
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void CampaignEditor::DrawInspector() {
    if (!pack_) return;
    ImGui::Text("%s: the pack's campaign", Packs::GameName(game_));
    ImGui::SameLine();
    ImGui::BeginDisabled(undo_.empty());
    if (ImGui::SmallButton("Undo")) Undo();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(redo_.empty());
    if (ImGui::SmallButton("Redo")) Redo();
    ImGui::EndDisabled();
    const Packs::Campaign* c = Campaign();
    if (!c) {
        ImGui::TextDisabled("None yet.");
        return;
    }
    int mode = c->mode == Packs::CampaignMode::Add ? 1 : 0;
    bool changed = ImGui::RadioButton("Replace the game", &mode, 0);
    ImGui::SameLine();
    changed = ImGui::RadioButton(game_ == Packs::Game::Smbll   ? "Add after D-4"
                                 : game_ == Packs::Game::Smb2u ? "Add after 7-2"
                                                               : "Add after 8-4",
                                 &mode, 1) ||
              changed;
    if (changed) SetMode(mode == 1 ? Packs::CampaignMode::Add : Packs::CampaignMode::Replace);

    ImGui::SeparatorText("Worlds");
    if (ImGui::SmallButton("Add a world")) AddWorld();
    ImGui::SameLine();
    ImGui::BeginDisabled(!World());
    if (ImGui::SmallButton("Remove it")) RemoveWorld();
    ImGui::SameLine();
    if (ImGui::SmallButton("Earlier")) MoveWorld(-1);
    ImGui::SameLine();
    if (ImGui::SmallButton("Later")) MoveWorld(1);
    ImGui::EndDisabled();
    if (ImGui::SmallButton("Remove the campaign")) Remove();
    c = Campaign();
    const Packs::CampaignWorld* world = c ? World() : nullptr;
    if (!world) return;

    ImGui::SeparatorText(("World " + Packs::CampaignShownLabel(*c, static_cast<size_t>(world_))).c_str());
    // A new game picked at this world in game select (the file's world byte
    // goes to 8 / D, so a Replace campaign's later worlds start from there).
    if (host_.play) {
        const int most = game_ == Packs::Game::Smbll ? 13 : game_ == Packs::Game::Smb2u ? 7 : 8;
        ImGui::BeginDisabled(c->mode == Packs::CampaignMode::Add ? world_ != 0 : world_ >= most);
        if (ImGui::SmallButton("Play the campaign from here")) host_.play(game_, c->mode == Packs::CampaignMode::Add ? -1 : world_);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip(c->mode == Packs::CampaignMode::Add
                                  ? "An Add campaign starts after the cartridge's last world: play from its first,\n"
                                    "which comes after the cartridge's last castle."
                                  : "As a new game picked at this world in game select. Esc stops.");
        }
    }
    if (game_ == Packs::Game::Smb2u) {
        // SMB2 shows a world's place (1-9: the preview's digits), and a pack
        // level brings its own world (Pack::Level::smb2World); a cartridge
        // level plays as itself. Nothing else to set.
        ImGui::TextDisabled("SMB2 shows each world's place, and its levels\nbring their own worlds.");
    } else {
        char label[2] = {world->label.empty() ? '\0' : world->label[0], '\0'};
        ImGui::SetNextItemWidth(40.0f);
        if (ImGui::InputText("Label", label, sizeof label, ImGuiInputTextFlags_CharsUppercase)) {
            const std::string text = label;
            if (text.empty() || Packs::CampaignLabelTile(text)) SetWorld(text, world->countsAs, world->hard);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("1-9 or A-Z; empty: its place");
        world = World();
        if (ImGui::BeginCombo("Counts as", ("world " + WorldName(game_, world->countsAs)).c_str())) {
            for (int w = 0; w < Packs::CampaignWorlds(game_); ++w) {
                if (ImGui::Selectable(("world " + WorldName(game_, w)).c_str(), w == world->countsAs)) {
                    SetWorld(world->label, w, game_ == Packs::Game::Smbll ? w >= 9 || world->hard : world->hard);
                    world = World();
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("What the game does by the world: Bowser's fire and hammers, the fake Bowsers,\n"
                              "the castle loops, the hidden 1-up, Toad or Peach at its end.");
        }
        bool hard = world->hard;
        if (ImGui::Checkbox(game_ == Packs::Game::Smbll ? "Hard mode" : "Second quest", &hard)) SetWorld(world->label, world->countsAs, hard);
    }

    ImGui::SeparatorText("Its levels, in order");
    world = World();
    for (size_t k = 0; k < world->levels.size(); ++k) {
        ImGui::PushID(static_cast<int>(k));
        if (ImGui::SmallButton("^")) MoveLevel(static_cast<int>(k), -1);
        ImGui::SameLine();
        if (ImGui::SmallButton("v")) MoveLevel(static_cast<int>(k), 1);
        ImGui::SameLine();
        if (ImGui::SmallButton("x")) {
            RemoveLevel(static_cast<int>(k));
            ImGui::PopID();
            break;
        }
        ImGui::SameLine();
        world = World();
        const Packs::CampaignLevel& level = world->levels[k];
        if (ImGui::Selectable((std::to_string(k + 1) + ": " + LevelLabel(game_, level) +
                               (level.kind == Packs::CampaignLevel::Kind::Pack ? "  (the pack's)" : ""))
                                  .c_str(),
                              level_ == static_cast<int>(k))) {
            level_ = static_cast<int>(k);
        }
        ImGui::PopID();
    }
    if (ImGui::BeginCombo("Add a level", "pick one")) {
        for (const Packs::Level& level : pack_->levels) {
            if (level.game != game_) continue;
            if (ImGui::Selectable((level.name + "  (the pack's)").c_str())) {
                AddLevel({Packs::CampaignLevel::Kind::Pack, 0, 0, level.name});
            }
        }
        for (int w = 0; w < Packs::CampaignWorlds(game_); ++w) {
            for (uint8_t k = 0; k < Packs::CampaignWorldLevels(game_, w); ++k) {
                const std::string name = Packs::CartridgeLevelName(game_, static_cast<uint8_t>(w), k);
                if (ImGui::Selectable(name.c_str())) {
                    AddLevel({Packs::CampaignLevel::Kind::Cartridge, static_cast<uint8_t>(w), k, ""});
                }
            }
        }
        ImGui::EndCombo();
    }
}

} // namespace Editor
