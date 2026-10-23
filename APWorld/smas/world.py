"""The world: regions, locations, items, rules and slot_data.

Shape (docs/AP1_PLAN.md §5 in the port's repository):

  Menu -> one hub per game in the run -> one region per world of it.

A world's region is entered with its unlock when access is by worlds (or
both). A level's locations sit in the region of the *slot* its content plays
in -- the level shuffle, which this world makes and sends as each game's
level_map, is what moves them, into another game's slot with "levels from
other games" (AP2) -- behind the slot's own unlock when access is by levels
(or both). The port gates exactly the same slots (Randomizer::SlotAccess),
and checks the level maps with ValidLevelMap / ValidSharedLevelMaps.

The logic is conservative, so a seed is never unbeatable:
  - SMB3's map opens its paths as levels are cleared, and the catalogue's
    order is not the paths' (world 2 lists 2-2 before 2-1), so with level
    unlocks anything in an SMB3 world -- a panel, a Toad house, a Hammer Bro,
    a world room's pickup -- needs every level unlock of that world;
  - a location behind bricks needs its game's first Progressive Power-Up (a
    big player breaks them): logic_big.py, SMB1's, The Lost Levels' and
    SMB3's, from a model of each area (APWorld/tools/bigreach.py); SMB2 needs
    no power-up anywhere. SMB3's other needs -- flight, a tail, fire for a
    frozen coin, the P-Wing, two Starmen, and the few never reachable -- are
    listed in logic_smb3.py, by location; the blocks in The Lost Levels' water
    areas, which no head hit bumps, are no locations (logic_big.NEVER); a few
    SMB3 blocks a small player reaches with a green Koopa's shell need the
    power-up only when that shell or the character to use it is not sure
    (logic_big.SHELL_KICK / SHELL_GRAB, _shell_sure);
  - SMB3's maps are modelled (smb3_map.json, checked step by step against the
    port's map engine): each cell a region, each step an entrance -- a
    boulder needs the Hammer, a lock its fortress's clear, and leaving a level
    or fortress panel its own clear, an event with the slot's unlock and its
    content's clear needs (6-5 and 7-Fortress 1 flight, 7-7 two Starmen).
    Hammer Bros and each world's rooms are world-wide: every clear of it;
  - every other level clear needs nothing but access: beatable small.
"""

from __future__ import annotations

from collections.abc import Mapping
from typing import Any, Callable

from collections import Counter

from BaseClasses import CollectionState, Item, ItemClassification, Location, LocationProgressType, Region
from Options import OptionError
from worlds.AutoWorld import World

from .catalog import GAME_KEYS, GAME_NAMES, GAMES, SMB3_MAP, CatalogLocation, Game, Level
from .logic_big import BIG, NEVER, SHELL_GRAB, SHELL_KICK
from .logic_smb3 import CLEARS as SMB3_CLEARS, LEVELS as SMB3_LEVELS, NEEDS as SMB3_NEEDS
from .options import SMASOptions

# SMB3's logic needs (logic_smb3.py) as items: flight and a tail are the
# Raccoon unlock, the third Progressive Power-Up; fire the Fire Flower, the
# second.
SMB3_RACCOON = {"SMB3 Progressive Power-Up": 3}
SMB3_NEED_ITEMS = {
    "flight": SMB3_RACCOON,
    "tail": SMB3_RACCOON,
    "fire": {"SMB3 Progressive Power-Up": 2},
    "pwing": {"SMB3 P-Wing": 1},
    "star2": {"SMB3 Progressive Starman": 2},
}
# Each location's needs, by ID (one may be on two lists).
SMB3_NEED_OF: dict[int, list[str]] = {}
for _need, _ids in SMB3_NEEDS.items():
    for _ident in _ids:
        SMB3_NEED_OF.setdefault(_ident, []).append(_need)
# A big player (logic_big.BIG): each game's first Progressive Power-Up. It is
# the content's game's, wherever the level plays: its caps reach a detour.
BIG_ITEM = {"SMB1": "SMB1 Progressive Power-Up", "SMBLL": "Lost Levels Progressive Power-Up",
            "SMB3": "SMB3 Progressive Power-Up"}

# SMB3's coin ship (docs/AP1_PLAN.md, "Coin ships"): a plain Hammer Bro ($03) turns into it after a clear
# with the coins (11, 22 ... 99) matching the score's second-to-last digit. Only worlds 1, 3, 5 and 6 start
# one (CODE_29A700's tables), and the coins and score are only lined up in an SMB3 level, which a slot may
# not play when levels come from other games. Every world's ship is one area: its pickups are "World 1".
COIN_SHIP_WORLDS = (0, 2, 4, 5)


def is_coin_ship(loc: CatalogLocation) -> bool:
    return loc.in_world >= 0 and " Coin Ship " in loc.name


GAME_NAME = "Super Mario All-Stars"


def foreign_content(game_index: int, level_index: int) -> int:
    """A level-map entry naming another game's level: the port's Catalog.h ForeignContent."""
    return 0x8000 | (game_index << 12) | level_index

# The option names of the games, and back.
OPTION_TO_KEY = {"SMB1": "SMB1", "Lost Levels": "SMBLL", "SMB2": "SMB2U", "SMB3": "SMB3"}

# Each game's location options (options.py) and the kinds each turns on.
# The game's All Locations switch turns all of them on, and Everything every
# game's.
KIND_OPTIONS = {
    "SMB1": {"smb1_level_clears": {"level_clear"}, "smb1_coins": {"coin"}, "smb1_blocks": {"block"}},
    "SMBLL": {"lost_levels_level_clears": {"level_clear"}, "lost_levels_coins": {"coin"},
              "lost_levels_blocks": {"block"}},
    "SMB2U": {"smb2_level_clears": {"level_clear"}, "smb2_grass": {"grass"}, "smb2_mushrooms": {"mushroom"}},
    "SMB3": {"smb3_level_clears": {"level_clear"}, "smb3_coins": {"coin"}, "smb3_blocks": {"block"},
             "smb3_toad_houses": {"toad_house_chest", "white_toad_house"}, "smb3_hammer_bros": {"map_sprite"}},
}
ALL_LOCATIONS_OPTION = {"SMB1": "smb1_all_locations", "SMBLL": "lost_levels_all_locations",
                        "SMB2U": "smb2_all_locations", "SMB3": "smb3_all_locations"}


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


# World 8's panels that are map sprites (the ships and tanks): they stand on the path, and only beating
# them moves them off it. The hands do not: they grab him or let him by.
SMB3_DRAWBRIDGE_ITEM = "SMB3 Water Land Drawbridge Controller"
SMB3_SPRITE_LEVELS = {"World 8 Tank 1", "World 8 Navy", "World 8 Air Force", "World 8 Tank 2"}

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
    level_maps: dict[str, list[int]]   # slot -> content, the port's encoding (foreign_content for another game's)
    host_of: dict[int, tuple[str, int]]  # a level's clear ID -> the game and slot its content plays in
    item_by_id: dict[int, str]

    def generate_early(self) -> None:
        self.run = [k for k in GAME_KEYS if any(OPTION_TO_KEY[o] == k for o in self.options.games.value)]
        if not self.run:
            raise OptionError(f"{self.player_name}: Super Mario All-Stars needs at least one game in the run.")
        self.item_by_id = {v: k for k, v in self.item_name_to_id.items()}
        if self.options.level_shuffle.value == 3:
            self.level_maps = self._shuffle_across_games()
        else:
            self.level_maps = {key: self._shuffle_levels(GAMES[key]) for key in self.run}
        self.host_of = {}
        for key in self.run:
            for slot, entry in enumerate(self.level_maps[key]):
                content_key, index = self.content(key, entry)
                self.host_of[GAMES[content_key].levels[index].clear] = (key, slot)

    def content(self, key: str, entry: int) -> tuple[str, int]:
        """A level-map entry of `key`'s: the game and level index it plays."""
        if entry & 0x8000:
            index = (entry >> 12) & 0x07
            return next(k for k in GAME_KEYS if GAMES[k].index == index), entry & 0x0FFF
        return key, entry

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

    def _shuffle_across_games(self) -> dict[str, list[int]]:
        """Levels from other games (the port's GenerateRun pool): every level of the run's games that it plays
        is dealt to one of their slots, once, by kind -- so a boss level only to a boss slot, and SMB3's
        fortresses only among themselves (no other game has the kind)."""
        maps = {key: [lv.index for lv in GAMES[key].levels] for key in self.run}
        pools: dict[str, list[tuple[str, int]]] = {}
        for key in self.run:
            game = GAMES[key]
            for lv in game.levels:
                if self.played(game, lv):
                    pools.setdefault(lv.kind, []).append((key, lv.index))
        for kind in sorted(pools):
            slots = pools[kind]
            contents = list(slots)
            self.random.shuffle(contents)
            for (key, slot), (content_key, index) in zip(slots, contents):
                maps[key][slot] = index if content_key == key else foreign_content(GAMES[content_key].index, index)
        return maps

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

    def _location_kinds(self, key: str) -> set[str]:
        every = self.options.everything or getattr(self.options, ALL_LOCATIONS_OPTION[key])
        kinds: set[str] = set()
        for option, option_kinds in KIND_OPTIONS[key].items():
            if every or getattr(self.options, option):
                kinds |= option_kinds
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
        """A game of the run, then one of its filler items (the catalogue's count-0 items), weighted: a 1-up 2,
        a coin 3, ten coins 2, and its box items 3 between them (the user, 2026-10-01) -- in every game, used from
        its own pause menu (docs/PAUSE_CAROUSEL_PLAN.md) as well as SMB3's map box."""
        key = self.random.choice(self.run)
        names, weights = [], []
        filler = [item for item in GAMES[key].items if item.count == 0]
        boxes = sum(1 for item in filler if item.kind == "inventory_item")
        for item in filler:
            if item.kind == "one_up":
                weight = 2.0
            elif item.kind == "coins":
                weight = 3.0 if item.arg == 1 else 2.0
            elif item.kind == "inventory_item":
                weight = 3.0 / boxes
            else:
                continue
            names.append(item.name)
            weights.append(weight)
        return self.random.choices(names, weights)[0]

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
                if item.kind == "map_key" and not self.options.smb3_drawbridges:
                    continue    # the Controller: only with its option
                if item.kind == "character" and (not self.options.character_items or
                                                 (item.arg == 0 and len(self.run) == 1)):
                    continue    # a game's own Mario is free at home: his item is for the run's other games
                pool += [item.name] * item.count
        for name in start:
            pool.remove(name)
        unfilled = len(self.multiworld.get_unfilled_locations(self.player))
        if len(pool) > unfilled:
            raise OptionError(
                f"{self.player_name}: {len(pool)} items for {unfilled} locations -- turn more locations on "
                f"(Everything, a game's All Locations, or more kinds per game).")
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
        self.cells: dict[int, Region] = {}
        self.world_regions: dict[str, dict[int, Region]] = {}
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
            self.world_regions[key] = worlds
        if "SMB3" in self.run:
            self._create_smb3_map(self.world_regions["SMB3"])
        for key in self.run:
            self._create_game_locations(key)

    def _slot_rule(self, key: str, slot: int) -> list[str]:
        """What the slot's own unlocks need (levels or both): its unlock."""
        if self.options.access.value == 0:
            return []
        return [self._level_item(key, slot)]

    def _world_rule(self, key: str, world: int) -> list[str]:
        """What is not a level slot in a world: every slot of it (levels or both) -- and in SMB3, where the
        map is modelled, every clear of it (the Hammer Bros and the world's rooms, world-wide)."""
        game = GAMES[key]
        if key == "SMB3":
            return [self._cleared(lv) for lv in game.levels if lv.world == world and self.played(game, lv)]
        if self.options.access.value == 0:
            return []
        return [self._level_item(key, lv.index) for lv in game.levels if lv.world == world]

    # --- SMB3's map (smb3_map.json) ---------------------------------------------------------

    @staticmethod
    def _cleared(lv: Level) -> str:
        return f"SMB3 {lv.name} Cleared"

    def _create_smb3_map(self, worlds: dict[int, Region]) -> None:
        """Each map cell a region, reached from its world's region at the start; each step an entrance."""
        player = self.player
        game = GAMES["SMB3"]
        # What clears each panel: a slot's event, or (a panel that is no slot: world 8's tanks, ships and
        # hands, Bowser's castle) its own. A slot the run never plays has none, and does not block.
        slots = {lv.panel for lv in game.levels}
        cleared_at: dict[int, str] = {lv.panel: self._cleared(lv) for lv in game.levels if self.played(game, lv)}
        panels = [loc for loc in game.locations if loc.kind == "level_clear" and loc.place not in slots
                  and (loc.place >> 12) in worlds and loc.place in SMB3_MAP[loc.place >> 12].nodes]
        for loc in panels:
            cleared_at[loc.place] = f"SMB3 {loc.name} Cleared"
        # World 8's tanks and ships are map sprites standing on their panel: passed only once beaten.
        sprite_levels = {loc.place for loc in panels if loc.name in SMB3_SPRITE_LEVELS}
        for w, region in worlds.items():
            mw = SMB3_MAP[w]
            for cell in mw.nodes:
                r = Region(f"SMB3 World {w + 1} map {cell & 0xFFF:03X}", player, self.multiworld)
                self.multiworld.regions.append(r)
                self.cells[cell] = r
            region.connect(self.cells[mw.start], f"SMB3 World {w + 1} start")
            for e in mw.edges:
                needs: list[str] = []
                blocked = False
                if (mw.nodes[e.frm].blocks or e.frm in sprite_levels) and e.frm in cleared_at:
                    needs.append(cleared_at[e.frm])
                if e.needs == "hammer":
                    needs.append("SMB3 Hammer")
                elif e.needs.startswith("bridge") and self.options.smb3_drawbridges:
                    needs.append(SMB3_DRAWBRIDGE_ITEM)   # (vanilla: entering and leaving a level flips them)
                elif e.needs.startswith("lock "):
                    # A lock no Boom Boom opens stays shut (retail's own dead-end $9D fences).
                    owner = mw.locks.get(int(e.needs[5:], 16), -1)
                    if owner in cleared_at:
                        needs.append(cleared_at[owner])
                    else:
                        blocked = True
                rule = (lambda state: False) if blocked else (self._has_all(needs) if needs else None)
                self.cells[e.frm].connect(self.cells[e.to], f"SMB3 {e.frm:04X} to {e.to:04X} ({e.needs or 'walk'})", rule)
        # Each slot's clear, an event on its panel: its unlock, and its content's clear needs.
        levels = game.levels
        for slot, content in enumerate(self.level_maps["SMB3"]):
            lv = levels[slot]
            if not self.played(game, lv) or lv.world not in worlds:
                continue
            region = self.cells.get(lv.panel, worlds[lv.world])
            counts = Counter(self._slot_rule("SMB3", slot))
            content_key, index = self.content("SMB3", content)
            if content_key == "SMB3":   # (another game's level needs nothing of SMB3's)
                clear_loc = next(loc for loc in game.locations if loc.id == levels[index].clear)
                for need in self._smb3_needs(clear_loc, levels[index].clear):
                    for item, count in SMB3_NEED_ITEMS[need].items():
                        counts[item] = max(counts[item], count)
            event = SMASLocation(player, f"SMB3 {lv.name} Cleared (map)", None, region)
            if counts:
                event.access_rule = lambda state, c=dict(counts): all(state.has(n, player, k) for n, k in c.items())
            event.place_locked_item(SMASItem(self._cleared(lv), ItemClassification.progression, None, player))
            region.locations.append(event)
        for loc in panels:
            counts = Counter()
            for need in self._smb3_needs(loc, loc.id):
                for item, count in SMB3_NEED_ITEMS[need].items():
                    counts[item] = max(counts[item], count)
            event = SMASLocation(player, f"SMB3 {loc.name} Cleared (map)", None, self.cells[loc.place])
            if counts:
                event.access_rule = lambda state, c=dict(counts): all(state.has(n, player, k) for n, k in c.items())
            event.place_locked_item(SMASItem(cleared_at[loc.place], ItemClassification.progression, None, player))
            self.cells[loc.place].locations.append(event)

    def _create_game_locations(self, key: str) -> None:
        game = GAMES[key]
        worlds = self.world_regions[key]
        kinds = self._location_kinds(key)
        host_of = self.host_of
        panel_level = {lv.panel: lv for lv in game.levels if lv.panel}

        def on_map(loc: CatalogLocation) -> bool:
            """An SMB3 panel that is not a level slot (a Toad house, Bowser's castle): its own map cell."""
            return key == "SMB3" and loc.kind in ("toad_house_chest", "level_clear") and loc.place in self.cells

        def place(loc: CatalogLocation) -> tuple[Region, list[str], int, str] | None:
            """The region a location goes in, what its slot needs, its level's clear (0: none) and the game
            whose slot it plays in; None when the run never plays it."""
            clear = loc.id if loc.kind == "level_clear" else loc.in_level
            if loc.kind in ("white_toad_house", "toad_house_chest") and loc.place in panel_level:
                clear = panel_level[loc.place].clear   # a white house, 1-3's secret house: its level's
            if clear and clear in host_of:
                host, slot = host_of[clear]
                lv = GAMES[host].levels[slot]
                host_worlds = self.world_regions[host]
                if not self.played(GAMES[host], lv) or lv.world not in host_worlds:
                    return None
                region = host_worlds[lv.world]
                if host == "SMB3":
                    region = self.cells.get(lv.panel, region)   # the slot's panel on the map
                return region, self._slot_rule(host, slot), clear, host
            # Not a level slot: an SMB3 panel that stays put, a Toad house, a Hammer Bro, a world room.
            if loc.kind == "map_sprite":
                world = loc.place >> 8
            elif is_coin_ship(loc) and key == "SMB3":
                world = coin_world if coin_world is not None else loc.in_world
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
            # A Hammer Bro, a world room: the world's region. A panel of SMB3's that is no slot: its cell.
            region = self.cells[loc.place] if on_map(loc) else worlds[world]
            return region, [] if on_map(loc) else self._world_rule(key, world), clear or 0, key

        excluded = self._smb3_excluded() if key == "SMB3" else set()
        coin_world = self._coin_ship_world() if key == "SMB3" else None

        def needs_of(loc: CatalogLocation, unlocks: list[str], clear: int, host: str) -> Counter | None:
            """What a location needs, as items; None when it cannot be reached where it plays: SMB3's P-Wing
            is used from the map, so an SMB3 level played in another game's slot (a detour, started straight
            in the level) can never have it; and 1-3's secret house (a toad_house_chest keyed on its level's
            panel) is reached by an area change not yet checked inside a detour (docs/AP2_PLAN.md)."""
            counts = Counter(unlocks)
            if key == "SMB3" and host != "SMB3" and loc.kind == "toad_house_chest":
                return None
            if key == "SMB3":
                needs = self._smb3_needs(loc, clear)
                if "pwing" in needs and host != "SMB3":
                    return None
                for need in needs:
                    for item, count in SMB3_NEED_ITEMS[need].items():
                        counts[item] = max(counts[item], count)
            shell = loc.id in SHELL_KICK.get(key, {}) or loc.id in SHELL_GRAB.get(key, {})
            if loc.id in BIG.get(key, {}) or (shell and not self._shell_sure(host, key)):
                counts[BIG_ITEM[key]] = max(counts[BIG_ITEM[key]], 1)
            return counts

        player = self.player
        for loc in game.locations:
            if loc.kind not in kinds or "impossible" in SMB3_NEED_OF.get(loc.id, ()) or loc.id in NEVER.get(key, {}):
                continue
            where = place(loc)
            if where is None:
                continue
            region, unlocks, clear, host = where
            counts = needs_of(loc, unlocks, clear, host)
            if counts is None:
                continue
            location = SMASLocation(self.player, location_name(game, loc), loc.id, region)
            if counts:
                location.access_rule = lambda state, c=dict(counts): all(state.has(n, player, k) for n, k in c.items())
            # 6-3's beanstalk brick and the Tanooki suit behind it need a carried shell or a tail -- SMB3's own
            # characters' both -- so where he may be another game's, nothing important goes there (the user,
            # 2026-10-11).
            beanstalk = key == "SMB3" and loc.id in SMB3_NEEDS.get("tail_if_enemy_shuffle", {})
            # The coin ship with no world to summon it in: nothing important on it (the user, 2026-10-22).
            no_ship = key == "SMB3" and is_coin_ship(loc) and coin_world is None
            if loc.id in excluded or no_ship or (beanstalk and not self._own_character_sure(host, key)):
                location.progress_type = LocationProgressType.EXCLUDED
            region.locations.append(location)

        # The goal: this game's final boss, wherever its content plays (SMB3's
        # Bowser's castle is not a slot: it stays on world 8's map).
        final = next(loc for loc in game.locations if loc.id == self._final_clear(key))
        region, unlocks, clear, host = place(final)
        event = SMASLocation(self.player, f"{GAME_NAMES[key]} Final Boss", None, region)
        counts = needs_of(final, unlocks, clear, host)
        if counts:
            event.access_rule = lambda state, c=dict(counts): all(state.has(n, player, k) for n, k in c.items())
        event.place_locked_item(SMASItem(f"{GAME_NAMES[key]} Beaten", ItemClassification.progression, None,
                                         self.player))
        region.locations.append(event)

    # --- SMB3's logic (logic_smb3.py) ------------------------------------------------------

    def _smb3_needs(self, loc: CatalogLocation, clear: int) -> list[str]:
        """What an SMB3 location needs of its own: its listed need, its level's (every location of 7-7), and a
        clear's."""
        needs: list[str] = []
        for need in SMB3_NEED_OF.get(loc.id, ()):
            if need in SMB3_NEED_ITEMS:
                needs.append(need)
            elif need == "tail_if_enemy_shuffle" and self.options.enemy_shuffle:
                needs.append("tail")   # no shell may be left to throw at it
            elif need == "tower_pwing":
                needs.append("pwing")
            elif need == "tower_descent":
                needs.append("tail")
        levels = GAMES["SMB3"].levels
        for lv in levels:
            if lv.clear == clear:
                needs += SMB3_LEVELS.get(lv.name, [])
                if loc.kind == "level_clear":
                    needs += SMB3_CLEARS.get(lv.name, [])
        return needs

    def _shell_sure(self, host: str, key: str) -> bool:
        """Whether a small player surely has a green Koopa's shell to send into a block (logic_big's SHELL_KICK
        and SHELL_GRAB; the user's review, 2026-10-11). The Koopa is sure with no enemy shuffle. The character
        must be one who uses it -- kicked: SMB1's, The Lost Levels' or SMB3's; carried: SMB3's only -- and
        _own_character_sure says when he is."""
        return not self.options.enemy_shuffle and self._own_character_sure(host, key)

    def _own_character_sure(self, host: str, key: str) -> bool:
        """Whether a level of game `key`, playing in `host`'s slot, is surely played by its own game's Mario or
        Luigi: with no random character, where the level plays in its own game (the picker always offers its
        own Mario), or with no Character Items (a detour plays as the level's own game's character). A detour
        with them plays as whoever its host's intro picked, maybe SMB2's."""
        if self.options.random_character:
            return False
        return host == key or not self.options.character_items

    def _coin_ship_world(self) -> int | None:
        """The world whose clears summon SMB3's coin ship: the first of the worlds with a plain Hammer Bro that
        has a slot playing an SMB3 level, where the coins and score can be lined up. None: no such world -- the
        ship's locations then hold nothing important (the user, 2026-10-22)."""
        game = GAMES["SMB3"]
        worlds = self.world_regions["SMB3"]
        for world in COIN_SHIP_WORLDS:
            if world not in worlds:
                continue
            for slot, entry in enumerate(self.level_maps["SMB3"]):
                lv = game.levels[slot]
                if lv.world == world and self.played(game, lv) and self.content("SMB3", entry)[0] == "SMB3":
                    return world
        return None

    def _smb3_excluded(self) -> set[int]:
        """5-Tower's blocks the options leave to filler."""
        out: set[int] = set()
        if self.options.smb3_tower_pwing_blocks.value == 0:
            out |= set(SMB3_NEEDS.get("tower_pwing", {}))
        if self.options.smb3_tower_descent_block.value == 0:
            out |= set(SMB3_NEEDS.get("tower_descent", {}))
        return out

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
        shuffle = ("off", "within_world", "any_world", "other_games")[self.options.level_shuffle.value]
        games: dict[str, Any] = {}
        for key in self.run:
            game = GAMES[key]
            options: dict[str, Any] = {
                "level_shuffle": shuffle,
                "enemy_shuffle": ("off", "own_game", "all_games")[self.options.enemy_shuffle.value],
                "random_character": bool(self.options.random_character),
            }
            if key == "SMBLL":
                options["lost_levels_worlds"] = ("1-8", "1-9_then_a-d", "1-d_together")[
                    self.options.lost_levels_worlds.value]
            if shuffle != "off":
                options["level_map"] = self.level_maps[key]
            if key == "SMB3" and self.options.smb3_drawbridges:
                options["logic_enhancements"] = 0x02    # the drawbridges wait for the Controller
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
            "character_items": bool(self.options.character_items),
        }
