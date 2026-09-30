"""The world: regions, locations, items, rules and slot_data.

Shape (docs/AP1_PLAN.md §5 in the port's repository):

  Menu -> one hub per game in the run -> one region per world of it.

A world's region is entered with its unlock when access is by worlds (or
both). A level's locations sit in the region of the *slot* its content plays
in -- the level shuffle, which this world makes and sends as each game's
level_map, is what moves them -- behind the slot's own unlock when access is
by levels (or both). The port gates exactly the same slots
(Randomizer::SlotAccess), and checks the level map with ValidLevelMap.

The logic is conservative, so a seed is never unbeatable:
  - SMB3's map opens its paths as levels are cleared, and the catalogue's
    order is not the paths' (world 2 lists 2-2 before 2-1), so with level
    unlocks anything in an SMB3 world -- a panel, a Toad house, a Hammer Bro,
    a world room's pickup -- needs every level unlock of that world;
  - a coin or block needs SMB1's or The Lost Levels' big Mario (bricks) and
    SMB3's raccoon (the sky's coins);
  - level clears need nothing but access: every level is beatable small.
"""

from __future__ import annotations

from collections.abc import Mapping
from typing import Any, Callable

from BaseClasses import CollectionState, Item, ItemClassification, Location, Region
from Options import OptionError
from worlds.AutoWorld import World

from .catalog import GAME_KEYS, GAME_NAMES, GAMES, CatalogLocation, Game, Level
from .options import SMASOptions

GAME_NAME = "Super Mario All-Stars"

# The option names of the games, and back.
OPTION_TO_KEY = {"SMB1": "SMB1", "Lost Levels": "SMBLL", "SMB2": "SMB2U", "SMB3": "SMB3"}

# The location kinds each game's option turns on.
KIND_OPTIONS = {
    "Level Clears": {"level_clear"},
    "Coins": {"coin"},
    "Blocks": {"block"},
    "Grass": {"grass"},
    "Mushrooms": {"mushroom"},
    "Toad Houses": {"toad_house_chest", "white_toad_house"},
    "Hammer Bros": {"map_sprite"},
}


def location_name(game: Game, loc: CatalogLocation) -> str:
    name = f"{GAME_NAMES[game.key]} {loc.name}"
    return name + " Clear" if loc.kind == "level_clear" else name


def _unique(pairs: list[tuple[str, int]], what: str) -> dict[str, int]:
    """A name table; a name twice would silently lose a location or an item, so it stops the world loading."""
    out: dict[str, int] = {}
    for name, ident in pairs:
        if name in out:
            raise ValueError(f"two {what} are named {name!r} ({out[name]:#x}, {ident:#x})")
        out[name] = ident
    return out


def _all_location_names() -> dict[str, int]:
    return _unique([(location_name(GAMES[key], loc), loc.id) for key in GAME_KEYS for loc in GAMES[key].locations],
                   "locations")


def _all_item_names() -> dict[str, int]:
    return _unique([(item.name, item.id) for key in GAME_KEYS for item in GAMES[key].items], "items")


# Every catalogue item by name, for create_item.
ITEMS_BY_NAME = {item.name: item for key in GAME_KEYS for item in GAMES[key].items}


CLASSIFICATIONS = {
    "progression": ItemClassification.progression,
    "useful": ItemClassification.useful,
    "filler": ItemClassification.filler,
}


class SMASItem(Item):
    game = GAME_NAME


class SMASLocation(Location):
    game = GAME_NAME


class SMASWorld(World):
    """Super Mario All-Stars: Super Mario Bros., The Lost Levels, Super Mario Bros. 2 and Super Mario Bros. 3,
    played in the SMAS PC Port, which connects to the room itself."""

    game = GAME_NAME
    options_dataclass = SMASOptions
    options: SMASOptions
    location_name_to_id = _all_location_names()
    item_name_to_id = _all_item_names()
    item_name_groups = {GAME_NAMES[k] + " Worlds": {i.name for i in GAMES[k].items if i.kind == "world_unlock"}
                        for k in GAME_KEYS}

    # --- set up in generate_early -------------------------------------------------
    run: list[str]                  # the games in the run (catalogue keys), in the port's order
    level_maps: dict[str, list[int]]
    item_by_id: dict[int, str]

    def generate_early(self) -> None:
        self.run = [k for k in GAME_KEYS if any(OPTION_TO_KEY[o] == k for o in self.options.games.value)]
        if not self.run:
            raise OptionError(f"{self.player_name}: Super Mario All-Stars needs at least one game in the run.")
        self.item_by_id = {v: k for k, v in self.item_name_to_id.items()}
        self.level_maps = {key: self._shuffle_levels(GAMES[key]) for key in self.run}

    # --- the level shuffle (the port's ValidLevelMap rules) -------------------------

    def _group(self, game: Game, level: Level) -> int:
        """The pool a level shuffles in from any world; -1: a world the run never plays."""
        if game.key != "SMBLL":
            return 0
        worlds = self.options.lost_levels_worlds.value
        if worlds == 0:
            return 0 if level.world < 8 else -1
        if worlds == 1:
            return 0 if level.world < 9 else 1
        return 0

    def played(self, game: Game, level: Level) -> bool:
        return self._group(game, level) >= 0

    def _shuffle_levels(self, game: Game) -> list[int]:
        identity = [lv.index for lv in game.levels]
        mode = self.options.level_shuffle.value
        if mode == 0:
            return identity
        pools: dict[tuple, list[int]] = {}
        for lv in game.levels:
            group = self._group(game, lv)
            if group < 0:
                continue
            key = (group, lv.kind, lv.world if mode == 1 else -1)
            pools.setdefault(key, []).append(lv.index)
        out = list(identity)
        for slots in pools.values():
            contents = list(slots)
            self.random.shuffle(contents)
            for slot, content in zip(slots, contents):
                out[slot] = content
        return out

    # --- where a location is -----------------------------------------------------------

    def _slot_of_content(self, key: str) -> dict[int, int]:
        """A level's clear ID -> the slot index its content plays in."""
        game = GAMES[key]
        levels = game.levels
        return {levels[content].clear: slot for slot, content in enumerate(self.level_maps[key])}

    def _location_kinds(self, key: str) -> set[str]:
        if self.options.everything:
            return {"level_clear", "coin", "block", "grass", "mushroom", "toad_house_chest", "white_toad_house",
                    "map_sprite"}
        chosen = {
            "SMB1": self.options.smb1_locations.value,
            "SMBLL": self.options.lost_levels_locations.value,
            "SMB2U": self.options.smb2_locations.value,
            "SMB3": self.options.smb3_locations.value,
        }[key]
        kinds: set[str] = set()
        for option in chosen:
            kinds |= KIND_OPTIONS[option]
        return kinds

    # --- items -----------------------------------------------------------------------------

    def _unlock_name(self, key: str, kind: str, arg: int) -> str:
        for item in GAMES[key].items:
            if item.kind == kind and item.arg == arg:
                return item.name
        raise KeyError((key, kind, arg))

    def _world_item(self, key: str, world: int) -> str:
        return self._unlock_name(key, "world_unlock", world)

    def _level_item(self, key: str, slot: int) -> str:
        return self._unlock_name(key, "level_unlock", slot)

    def _worlds_played(self, key: str) -> list[int]:
        game = GAMES[key]
        return sorted({lv.world for lv in game.levels if self.played(game, lv)})

    def create_item(self, name: str) -> SMASItem:
        item = ITEMS_BY_NAME[name]
        return SMASItem(name, CLASSIFICATIONS[item.classification], item.id, self.player)

    def get_filler_item_name(self) -> str:
        key = self.random.choice(self.run)
        return f"{GAME_NAMES[key]} 1-Up"

    def _start_items(self) -> list[str]:
        """World 1 of every game in the run (docs/AP1_PLAN.md §10.4)."""
        access = self.options.access.value
        out: list[str] = []
        for key in self.run:
            game = GAMES[key]
            if access in (0, 2):
                out.append(self._world_item(key, 0))
            if access in (1, 2):
                out += [self._level_item(key, lv.index) for lv in game.levels if lv.world == 0]
        return out

    def create_items(self) -> None:
        access = self.options.access.value
        start = self._start_items()
        for name in start:
            self.push_precollected(self.create_item(name))
        pool: list[str] = []
        for key in self.run:
            game = GAMES[key]
            if access in (0, 2):
                pool += [self._world_item(key, w) for w in self._worlds_played(key)]
            if access in (1, 2):
                pool += [self._level_item(key, lv.index) for lv in game.levels if self.played(game, lv)]
            for item in game.items:
                if item.kind in ("world_unlock", "level_unlock", "one_up"):
                    continue
                pool += [item.name] * item.count
        for name in start:
            pool.remove(name)
        unfilled = len(self.multiworld.get_unfilled_locations(self.player))
        if len(pool) > unfilled:
            raise OptionError(
                f"{self.player_name}: {len(pool)} items for {unfilled} locations -- turn more locations on "
                f"(Everything, or more kinds per game).")
        pool += [self.get_filler_item_name() for _ in range(unfilled - len(pool))]
        self.multiworld.itempool += [self.create_item(name) for name in pool]

    # --- regions, locations and rules --------------------------------------------------

    def _has_all(self, names: list[str]) -> Callable[[CollectionState], bool]:
        player = self.player
        return lambda state: all(state.has(n, player) for n in names)

    def create_regions(self) -> None:
        access = self.options.access.value
        menu = Region("Menu", self.player, self.multiworld)
        self.multiworld.regions.append(menu)
        for key in self.run:
            game = GAMES[key]
            label = GAME_NAMES[key]
            hub = Region(label, self.player, self.multiworld)
            self.multiworld.regions.append(hub)
            menu.connect(hub, f"Play {label}")
            worlds: dict[int, Region] = {}
            for w in self._worlds_played(key):
                region = Region(f"{label} World {w + 1}", self.player, self.multiworld)
                self.multiworld.regions.append(region)
                rule = self._has_all([self._world_item(key, w)]) if access in (0, 2) else None
                hub.connect(region, f"{label} to World {w + 1}", rule)
                worlds[w] = region
            self._create_game_locations(key, worlds)

    def _slot_rule(self, key: str, slot: int) -> list[str]:
        """What the slot's own unlocks need (levels or both): its unlock -- and in SMB3, whose map paths open
        as panels are cleared, every level unlock of its world (_world_rule)."""
        if self.options.access.value == 0:
            return []
        if key == "SMB3":
            return self._world_rule(key, GAMES[key].levels[slot].world)
        return [self._level_item(key, slot)]

    def _world_rule(self, key: str, world: int) -> list[str]:
        """What is not a level slot in a world: every slot of it (levels or both)."""
        if self.options.access.value == 0:
            return []
        game = GAMES[key]
        return [self._level_item(key, lv.index) for lv in game.levels if lv.world == world]

    def _create_game_locations(self, key: str, worlds: dict[int, Region]) -> None:
        game = GAMES[key]
        kinds = self._location_kinds(key)
        slot_of = self._slot_of_content(key)
        panel_level = {lv.panel: lv for lv in game.levels if lv.panel}
        power = {"SMB1": 1, "SMBLL": 1, "SMB3": 3}.get(key, 0)
        power_item = f"{GAME_NAMES[key]} Progressive Power-Up"

        def place(loc: CatalogLocation) -> tuple[int, list[str]] | None:
            """The world region a location goes in, and what it needs; None when the run never plays it."""
            clear = loc.id if loc.kind == "level_clear" else loc.in_level
            if loc.kind in ("white_toad_house", "toad_house_chest") and loc.place in panel_level:
                clear = panel_level[loc.place].clear   # a white house, 1-3's secret house: its level's
            if clear and clear in slot_of:
                slot = slot_of[clear]
                lv = game.levels[slot]
                if not self.played(game, lv) or lv.world not in worlds:
                    return None
                return lv.world, self._slot_rule(key, slot)
            # Not a level slot: an SMB3 panel that stays put, a Toad house, a Hammer Bro, a world room.
            if loc.kind == "map_sprite":
                world = loc.place >> 8
            elif loc.in_world >= 0:
                world = loc.in_world
            elif loc.kind in ("level_clear", "toad_house_chest", "white_toad_house"):
                world = loc.place >> 12
            elif clear:
                world = next((c.place >> 12 for c in game.locations if c.id == clear), -1)
            else:
                world = -1
            if world not in worlds:
                return None
            return world, self._world_rule(key, world)

        for loc in game.locations:
            if loc.kind not in kinds:
                continue
            where = place(loc)
            if where is None:
                continue
            world, needs = where
            if loc.kind in ("coin", "block") and power:
                needs = needs + [power_item] * power
            location = SMASLocation(self.player, location_name(game, loc), loc.id, worlds[world])
            if needs:
                counts: dict[str, int] = {}
                for n in needs:
                    counts[n] = counts.get(n, 0) + 1
                player = self.player
                location.access_rule = lambda state, c=counts: all(state.has(n, player, k) for n, k in c.items())
            worlds[world].locations.append(location)

        # The goal: this game's final boss, wherever its content plays (SMB3's
        # Bowser's castle is not a slot: it stays on world 8's map).
        final = next(loc for loc in game.locations if loc.id == self._final_clear(key))
        world, needs = place(final)
        region = worlds[world]
        event = SMASLocation(self.player, f"{GAME_NAMES[key]} Final Boss", None, region)
        if needs:
            event.access_rule = self._has_all(needs)
        event.place_locked_item(SMASItem(f"{GAME_NAMES[key]} Beaten", ItemClassification.progression, None,
                                         self.player))
        region.locations.append(event)

    def _final_clear(self, key: str) -> int:
        """The final boss's level-clear location."""
        game = GAMES[key]
        if key == "SMB3":
            return next(loc.id for loc in game.locations if loc.kind == "level_clear" and loc.name == "Bowser's Castle")
        if key == "SMBLL" and self.options.lost_levels_worlds.value == 0:
            return next(lv.clear for lv in game.levels if lv.world == 7 and lv.level == 3)   # 8-4
        # SMB1's 8-4, The Lost Levels' D-4, SMB2's 7-2: the last world's boss.
        return [lv for lv in game.levels if lv.kind == "world_boss"][-1].clear

    def set_rules(self) -> None:
        player = self.player
        beaten = [f"{GAME_NAMES[k]} Beaten" for k in self.run]
        goal = self.options.goal.value
        if goal == 0:
            self.multiworld.completion_condition[player] = lambda state: all(state.has(b, player) for b in beaten)
        elif goal == 1:
            need = min(self.options.goal_count.value, len(beaten))
            self.multiworld.completion_condition[player] = (
                lambda state: sum(state.has(b, player) for b in beaten) >= need)
        else:
            chosen = [f"{GAME_NAMES[OPTION_TO_KEY[o]]} Beaten" for o in self.options.goal_games.value
                      if OPTION_TO_KEY[o] in self.run] or beaten
            self.multiworld.completion_condition[player] = lambda state: all(state.has(b, player) for b in chosen)

    # --- slot_data (the port's Randomizer/ArchipelagoRun.h, format 1) -------------------

    def fill_slot_data(self) -> Mapping[str, Any]:
        shuffle = ("off", "within_world", "any_world")[self.options.level_shuffle.value]
        games: dict[str, Any] = {}
        for key in self.run:
            game = GAMES[key]
            options: dict[str, Any] = {
                "level_shuffle": shuffle,
                "enemy_shuffle": "own_game" if self.options.enemy_shuffle else "off",
                "random_character": bool(self.options.random_character),
            }
            if key == "SMBLL":
                options["lost_levels_worlds"] = ("1-8", "1-9_then_a-d", "1-d_together")[
                    self.options.lost_levels_worlds.value]
            if shuffle != "off":
                options["level_map"] = self.level_maps[key]
            games[str(game.index)] = options
        goal_games = sorted(o for o in self.options.goal_games.value if OPTION_TO_KEY[o] in self.run)
        return {
            "format": 1,
            "seed": str(self.random.getrandbits(64)),
            "access": ("worlds", "levels", "both")[self.options.access.value],
            "games": games,
            "goal": ("all_games", "any_count", "chosen_games")[self.options.goal.value],
            "goal_count": self.options.goal_count.value,
            "goal_games": goal_games,
            "death_link": bool(self.options.death_link),
        }
