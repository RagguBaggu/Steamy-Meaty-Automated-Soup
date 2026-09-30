// slot_data as the port reads it (Randomizer/ArchipelagoRun.h has the
// format). Parsing only: what the run means is Randomizer::RecordsFromArchipelago's.

#pragma once

#include <string>

#include "Randomizer/ArchipelagoRun.h"

namespace Archipelago {

// `json`: the Connected packet's slot_data as JSON text (Client::SlotData).
// False, with `error`, when it is not an object of a known shape: an option
// value the port does not know, a missing seed, a level map that is not a
// list of level numbers.
bool ParseSlotData(const std::string& json, Randomizer::ArchipelagoRun& out, std::string& error);

} // namespace Archipelago
