// The app's Archipelago client (Archipelago/Client.h) and its per-frame
// service. One client for the whole app; the Network tab's Archipelago page
// drives it.

#pragma once

#include <cstdint>

#include "Archipelago/Client.h"

namespace UI {

struct UIContext;

inline constexpr const char* kCVarArchipelagoServer = "gArchipelago.Server";

// The client, made on first use: the CA bundle beside the executable (or the
// repo's ThirdParty/cacert/ when run from the tree), this installation's
// client UUID under Save/ap/.
Archipelago::Client& ApClient();

// Once a frame, inside the ImGui frame, menu open or not: the connection's
// work (Client::Poll); the room's seed for game select
// (SetArchipelagoRoomSeed); the slot's run from slot_data
// (Randomizer::RecordsFromArchipelago); the running file's checks to the
// server and the scouted item classes for its colours; the goal
// (StatusUpdate) and DeathLink both ways (a life lost out, a received death
// carried out at the running game's clean point); and game select's
// stopped starts -- a new file tied to this multiworld with its records and
// started, or a notice: connect first, a game outside the run, or a file of
// another multiworld (Back, or delete it and start it over for this one).
void ServiceArchipelago(UIContext& ctx);

// Whether the running file is the connected multiworld's, so items and checks
// flow for it (AP1.2 on): connected, in Archipelago mode, and the file tied
// to this room's seed.
bool ArchipelagoFileSyncs(UIContext& ctx);

// The connected slot's goal (docs/AP1_PLAN.md §10.5) as this multiworld's
// files stand: the games it counts and how many it needs (bit g: game g),
// which of the run's games are beaten, and whether the server has been told
// (StatusUpdate, once per connection when it is met). `known`: connected,
// with a run this build can play.
struct ArchipelagoGoal {
    bool known = false;
    uint8_t inRun = 0, counts = 0, need = 0, beaten = 0;
    bool met = false, sent = false;
};
ArchipelagoGoal ArchipelagoGoalNow(UIContext& ctx);

// DeathLink for this connection (§7): the slot's own setting (slot_data's
// death_link) until the player turns it on or off here, for as long as the
// slot stays the same.
bool ArchipelagoDeathLinkOn();
void SetArchipelagoDeathLink(bool on);

} // namespace UI
