"""Super Mario All-Stars for Archipelago (SMAS PC Port's APWorld).

The port is the client: it connects to the room itself, from its own
Network > Archipelago page. This world only generates: the four games' levels,
their shuffle, and where every item goes. Every location and item comes from
the port's exported catalogue (data/catalog.json, Source/Randomizer/Catalog.json
in the port's repository), never a hand copy -- see docs/AP1_PLAN.md there.
"""

from .world import SMASWorld as SMASWorld
