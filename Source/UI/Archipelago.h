// The app's Archipelago client (Archipelago/Client.h) and its per-frame
// service. One client for the whole app; the Network tab's Archipelago page
// drives it.

#pragma once

#include "Archipelago/Client.h"

namespace UI {

struct UIContext;

inline constexpr const char* kCVarArchipelagoServer = "gArchipelago.Server";

// The client, made on first use: the CA bundle beside the executable (or the
// repo's ThirdParty/cacert/ when run from the tree), this installation's
// client UUID under Save/ap/.
Archipelago::Client& ApClient();

// Once a frame, menu open or not: the connection's work (Client::Poll).
void ServiceArchipelago(UIContext& ctx);

} // namespace UI
