"""The port's catalogue (data/catalog.json): every level slot, location and item.

A copy of the port's Source/Randomizer/Catalog.json, packed into the
.apworld by build_apworld.py; the port's RandomizerCheck fails when the two
differ. Location and item IDs are the port's own (Randomizer/Checks.h,
Randomizer/Items.h), so nothing maps between them.
"""

from __future__ import annotations

import json
import pkgutil
from dataclasses import dataclass, field

# The four games, in the port's order. The key is what options and names use.
GAME_KEYS = ("SMB1", "SMBLL", "SMB2U", "SMB3")
GAME_NAMES = {
    "SMB1": "SMB1",
    "SMBLL": "Lost Levels",
    "SMB2U": "SMB2",
    "SMB3": "SMB3",
}


@dataclass
class Level:
    index: int     # the slot: Randomizer::Levels(game)'s index
    world: int     # 0-based
    level: int     # 0-based
    kind: str      # "normal", "mid_boss", "world_boss"
    clear: int     # its level-clear location's ID
    name: str      # "1-1", "World 1 Fortress"
    panel: int = 0  # SMB3's map position


@dataclass
class CatalogLocation:
    id: int
    kind: str       # level_clear, coin, block, grass, mushroom, toad_house_chest, map_sprite, white_toad_house
    name: str       # the catalogue's own ("1-1 Coin (16,7)"); the world prefixes the game
    place: int = 0
    sub: int = 0
    in_level: int = 0   # a pickup's level: that level's clear ID
    in_world: int = -1  # an SMB3 pickup in a world room (1-based in the catalogue; 0-based here)
    bonus: bool = False


@dataclass
class CatalogItem:
    id: int
    kind: str       # world_unlock, level_unlock, progressive_power_up, suit, progressive_starman, ...
    arg: int
    count: int      # how many the pool holds (0: filler, as many as needed)
    classification: str
    name: str


@dataclass
class Game:
    index: int
    key: str
    name: str
    levels: list[Level] = field(default_factory=list)
    locations: list[CatalogLocation] = field(default_factory=list)
    items: list[CatalogItem] = field(default_factory=list)


def _load() -> dict[str, Game]:
    data = json.loads(pkgutil.get_data(__name__, "data/catalog.json").decode("utf-8"))
    games: dict[str, Game] = {}
    for g in data["games"]:
        game = Game(g["game"], g["key"], g["name"])
        for lv in g["levels"]:
            game.levels.append(Level(lv["index"], lv["world"], lv["level"], lv["kind"], lv["clear"], lv["name"],
                                     int(lv["panel"], 16) if "panel" in lv else 0))
        for loc in g["locations"]:
            game.locations.append(CatalogLocation(
                loc["id"], loc["kind"], loc["name"],
                int(loc["place"], 16) if "place" in loc else 0, loc.get("sub", 0), loc.get("in_level", 0),
                loc["in_world"] - 1 if "in_world" in loc else -1, loc.get("bonus", False)))
        for it in g["items"]:
            game.items.append(CatalogItem(it["id"], it["kind"], it["arg"], it["count"], it["class"], it["name"]))
        games[game.key] = game
    return games


GAMES: dict[str, Game] = _load()
