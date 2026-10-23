"""The world generates, beatable, under each access mode and location set.

WorldTestBase runs Archipelago's generic checks for each class: every item
placed, every location reachable, the goal reachable. The rest checks what
the port depends on (docs/AP1_PLAN.md §3, §10 in the port's repository).
"""

from ..catalog import GAME_NAMES, GAMES
from . import SMASTestBase


class TestDefaults(SMASTestBase):
    """All four games, world unlocks, the default locations."""

    def test_every_catalogue_entry_has_its_own_name(self) -> None:
        locations = sum(len(game.locations) for game in GAMES.values())
        items = sum(len(game.items) for game in GAMES.values())
        self.assertEqual(len(self.world.location_name_to_id), locations)
        self.assertEqual(len(self.world.item_name_to_id), items)
        self.assertEqual(len(set(self.world.location_name_to_id.values())), locations)

    def test_start_is_world_one(self) -> None:
        start = {item.name for item in self.multiworld.precollected_items[self.player]}
        self.assertEqual(start, {"SMB1 World 1", "Lost Levels World 1", "SMB2 World 1", "SMB3 World 1"})

    def test_world_two_needs_its_item(self) -> None:
        self.assertFalse(self.can_reach_location("SMB1 2-1 Clear"))
        self.collect_by_name("SMB1 World 2")
        self.assertTrue(self.can_reach_location("SMB1 2-1 Clear"))

    def test_lost_levels_plays_one_to_eight(self) -> None:
        names = {loc.name for loc in self.multiworld.get_locations(self.player)}
        self.assertIn("Lost Levels 8-4 Clear", names)
        self.assertNotIn("Lost Levels 9-1 Clear", names)
        self.assertNotIn("Lost Levels A-1 Clear", names)

    def test_default_locations(self) -> None:
        """The per-kind options' defaults are the old per-game lists' defaults."""
        self.assertEqual(self.world._location_kinds("SMB1"), {"level_clear"})
        self.assertEqual(self.world._location_kinds("SMBLL"), {"level_clear"})
        self.assertEqual(self.world._location_kinds("SMB2U"), {"level_clear", "mushroom"})
        self.assertEqual(self.world._location_kinds("SMB3"),
                         {"level_clear", "toad_house_chest", "white_toad_house", "map_sprite"})

    def test_slot_data(self) -> None:
        data = self.world.fill_slot_data()
        self.assertEqual(data["format"], 1)
        self.assertEqual(data["access"], "worlds")
        self.assertEqual(set(data["games"]), {"0", "1", "2", "3"})
        self.assertNotIn("level_map", data["games"]["0"])
        self.assertEqual(data["games"]["0"]["enemy_shuffle"], "off")
        int(data["seed"])  # a decimal string


class TestFinalBosses(SMASTestBase):
    """Each game's goal event sits on its final boss's clear -- the port's Randomizer::FinalBossLocation names the
    same levels (RandomizerCheck --only apworld)."""

    def _final(self) -> dict[str, str]:
        out = {}
        for key, game in GAMES.items():
            loc_id = self.world._final_clear(key)
            out[key] = next(loc.name for loc in game.locations if loc.id == loc_id)
        return out

    def test_final_bosses(self) -> None:
        self.assertEqual(self._final(), {"SMB1": "8-4", "SMBLL": "8-4", "SMB2U": "7-2", "SMB3": "Bowser's Castle"})


class TestFinalBossesPastWorld8(SMASTestBase):
    options = {"lost_levels_worlds": "nine_then_a_to_d"}

    def test_lost_levels_ends_at_d4(self) -> None:
        loc_id = self.world._final_clear("SMBLL")
        self.assertEqual(next(loc.name for loc in GAMES["SMBLL"].locations if loc.id == loc_id), "D-4")


class TestLevelsAccess(SMASTestBase):
    options = {"access": "levels"}

    def test_a_level_needs_its_own_item(self) -> None:
        self.assertTrue(self.can_reach_location("SMB1 1-4 Clear"))  # world 1's are the start
        self.assertFalse(self.can_reach_location("SMB1 2-1 Clear"))
        self.collect_by_name("SMB1 2-1")
        self.assertTrue(self.can_reach_location("SMB1 2-1 Clear"))

    def test_smb3_panels_need_their_whole_world(self) -> None:
        # The map's paths open as panels are cleared: 2-2 needs 2-1 first (and, conservatively, every world 2
        # panel's unlock).
        self.collect_by_name("SMB3 2-2")
        self.assertFalse(self.can_reach_location("SMB3 2-2 Clear"))
        world2 = [lv for lv in GAMES["SMB3"].levels if lv.world == 1]
        for lv in world2:
            self.collect_by_name(f"SMB3 {lv.name}")
        self.assertTrue(self.can_reach_location("SMB3 2-2 Clear"))


class TestShuffledEverything(SMASTestBase):
    options = {"access": "both", "level_shuffle": "any_world", "everything": True, "enemy_shuffle": True,
               "random_character": True, "lost_levels_worlds": "all_together"}

    def test_level_maps_are_shuffles_within_kinds(self) -> None:
        data = self.world.fill_slot_data()
        for key, game in GAMES.items():
            level_map = data["games"][str(game.index)]["level_map"]
            self.assertEqual(sorted(level_map), list(range(len(game.levels))), key)
            for slot, content in enumerate(level_map):
                self.assertEqual(game.levels[slot].kind, game.levels[content].kind, key)


class TestEnemiesFromAllGames(SMASTestBase):
    options = {"enemy_shuffle": "all_games", "everything": True, "access": "worlds"}

    def test_slot_data_and_the_shell_rule(self) -> None:
        data = self.world.fill_slot_data()
        for game in data["games"].values():
            self.assertEqual(game["enemy_shuffle"], "all_games")
        # Every enemy shuffle takes the shell 6-3's beanstalk brick could be hit with.
        from ..logic_smb3 import NEEDS
        ident = next(iter(NEEDS["tail_if_enemy_shuffle"]))
        loc = next(l for l in GAMES["SMB3"].locations if l.id == ident)
        self.assertEqual(self.world._smb3_needs(loc, loc.in_level), ["tail"])


class TestEnemyShuffleTrueIsOwnGame(SMASTestBase):
    options = {"enemy_shuffle": True}

    def test_an_old_yaml_true_is_own_game(self) -> None:
        self.assertEqual(self.world.fill_slot_data()["games"]["0"]["enemy_shuffle"], "own_game")


CHARACTERS = {"SMB1 Mario", "SMB1 Luigi", "Lost Levels Mario", "Lost Levels Luigi", "SMB2 Mario", "SMB2 Luigi",
              "SMB2 Toad", "SMB2 Peach", "SMB3 Mario", "SMB3 Luigi"}


class TestCharacterItems(SMASTestBase):
    def test_every_character_is_a_useful_item(self) -> None:
        pool = [i for i in self.multiworld.itempool if i.player == self.player and i.name in CHARACTERS]
        self.assertEqual({i.name for i in pool}, CHARACTERS)
        self.assertEqual(len(pool), len(CHARACTERS))
        self.assertFalse(any(i.advancement for i in pool))     # never needed: the logic asks for each game's Mario
        self.assertTrue(self.world.fill_slot_data()["character_items"])


class TestCharacterItemsOneGame(SMASTestBase):
    options = {"games": ["SMB1"]}

    def test_a_games_own_mario_is_free_at_home(self) -> None:
        names = {i.name for i in self.multiworld.itempool if i.player == self.player and i.name in CHARACTERS}
        self.assertEqual(names, {"SMB1 Luigi"})


class TestCharacterItemsOff(SMASTestBase):
    options = {"character_items": False}

    def test_no_character_items(self) -> None:
        names = {i.name for i in self.multiworld.itempool if i.player == self.player}
        self.assertFalse(names & CHARACTERS)
        self.assertFalse(self.world.fill_slot_data()["character_items"])


class TestLevelsFromOtherGames(SMASTestBase):
    """AP2: the run's games share one pool (the port's GenerateRun / ValidSharedLevelMaps)."""
    options = {"access": "both", "level_shuffle": "other_games", "everything": True,
               "lost_levels_worlds": "all_together", "smb3_tower_pwing_blocks": "normal"}

    def contents(self) -> dict[tuple[str, int], tuple[str, int]]:
        """(game, slot) -> (game, level) for every slot of the run."""
        out = {}
        for key in self.world.run:
            for slot, entry in enumerate(self.world.level_maps[key]):
                out[(key, slot)] = self.world.content(key, entry)
        return out

    def test_one_pool_by_kind_each_level_once(self) -> None:
        contents = self.contents()
        self.assertEqual(sorted(contents.values()), sorted(contents.keys()))   # every level dealt once
        moved = 0
        for (key, slot), (content_key, index) in contents.items():
            self.assertEqual(GAMES[key].levels[slot].kind, GAMES[content_key].levels[index].kind)
            moved += content_key != key
        self.assertGreater(moved, 100)   # most levels end up in another game's slot

    def test_slot_data_encodes_other_games_levels(self) -> None:
        data = self.world.fill_slot_data()
        for key in self.world.run:
            game = GAMES[key]
            options = data["games"][str(game.index)]
            self.assertEqual(options["level_shuffle"], "other_games")
            for slot, entry in enumerate(options["level_map"]):
                content_key, index = self.world.content(key, entry)
                self.assertEqual(entry & 0x8000 != 0, content_key != key)
                if content_key != key:
                    self.assertEqual(entry, 0x8000 | (GAMES[content_key].index << 12) | index)

    def test_a_level_is_located_in_the_slot_it_plays_in(self) -> None:
        # Some SMB1 level played in another game's slot past world 1 (whose unlocks are starting items): its
        # clear sits in that game's world region, behind that slot's own unlock.
        contents = self.contents()
        (host, slot), (_, index) = next(((h, s), c) for (h, s), c in contents.items()
                                        if c[0] == "SMB1" and h != "SMB1" and GAMES[h].levels[s].world > 0)
        lv = GAMES["SMB1"].levels[index]
        location = self.multiworld.get_location(f"SMB1 {lv.name} Clear", self.player)
        host_level = GAMES[host].levels[slot]
        region = location.parent_region.name
        if host == "SMB3":
            self.assertIn("SMB3 World", region)
            self.assertIn("map", region)
        else:
            self.assertEqual(region, f"{GAME_NAMES[host]} World {host_level.world + 1}")
        state = self.multiworld.state.copy()
        self.assertFalse(location.access_rule(state))
        state.prog_items[self.player][f"{GAME_NAMES[host]} {host_level.name}"] = 1
        self.assertTrue(location.access_rule(state))

    def hosts(self) -> dict[int, str]:
        """A level's clear ID -> the game whose slot plays it."""
        return {GAMES[ck].levels[ci].clear: h for (h, _), (ck, ci) in self.contents().items()}

    def seeds_both_ways(self, clear: int, check) -> None:
        """Runs `check` on seeds until the level `clear` has played both in an SMB3 slot and in another
        game's (the test base's own seed is random, so one seed alone may never move it)."""
        seen = set()
        for seed in range(1, 60):
            self.world_setup(seed)
            home = self.hosts()[clear] == "SMB3"
            check(home)
            seen.add(home)
            if seen == {True, False}:
                return
        self.fail(f"no seed of 1-59 played the level both at home and away: {seen}")

    def test_smb3_pwing_spots_only_where_smb3_hosts_them(self) -> None:
        from ..logic_smb3 import NEEDS
        game = GAMES["SMB3"]
        in_levels = [l for l in game.locations if l.id in NEEDS["pwing"] and l.in_level]   # 5-6's coins
        self.assertTrue(in_levels)
        clear = in_levels[0].in_level

        def check(home: bool) -> None:
            names = {loc.name for loc in self.multiworld.get_locations(self.player)}
            for loc in in_levels:
                if loc.in_level == clear:
                    self.assertEqual(f"SMB3 {loc.name}" in names, home, loc.name)

        self.seeds_both_ways(clear, check)

    def test_the_secret_house_only_where_smb3_hosts_1_3(self) -> None:
        # 1-3's secret house: its chests go with 1-3, and only where SMB3 plays it (docs/AP2_PLAN.md).
        game = GAMES["SMB3"]
        panels = {lv.panel: lv for lv in game.levels}
        secret = [loc for loc in game.locations if loc.kind == "toad_house_chest" and loc.place in panels]
        self.assertTrue(secret)
        clear = panels[secret[0].place].clear

        def check(home: bool) -> None:
            names = {loc.name for loc in self.multiworld.get_locations(self.player)}
            for loc in secret:
                self.assertEqual(f"SMB3 {loc.name}" in names, home, loc.name)

        self.seeds_both_ways(clear, check)


class TestFillerMix(SMASTestBase):
    """The user's SMB3-only seed (2026-10-01) was nearly all 1-Ups: filler is now a mix -- 1-ups, a coin, ten
    coins and SMB3's box items, any kind of them."""
    options = {"games": ["SMB3"], "access": "both", "goal": "chosen_games", "goal_games": ["SMB3"],
               "smb3_coins": True}

    def test_filler_is_a_mix(self) -> None:
        from collections import Counter
        filler = Counter(item.name for item in self.multiworld.itempool
                         if item.player == self.player and item.classification == 0)
        total = sum(filler.values())
        self.assertGreater(total, 500)
        self.assertLess(filler["SMB3 1-Up"], total * 0.35)
        for name in ("SMB3 Coin", "SMB3 10 Coins", "SMB3 Super Mushroom", "SMB3 Fire Flower", "SMB3 Super Leaf",
                     "SMB3 Starman", "SMB3 Jugem's Cloud", "SMB3 Anchor", "SMB3 Music Box"):
            self.assertGreater(filler[name], 0, name)


class TestBoxItemsWithSmb3(SMASTestBase):
    """Every game's box items (the counted item box) are filler with SMB3 in the run."""
    options = {"everything": True}

    def test_other_games_box_items_dealt(self) -> None:
        names = {item.name for item in self.multiworld.itempool if item.player == self.player}
        self.assertIn("SMB1 Fire Flower", names)
        self.assertIn("Lost Levels Starman", names)
        self.assertIn("SMB2 Mushroom", names)


class TestBoxItemsWithoutSmb3(SMASTestBase):
    """And without it: each game's own pause menu uses them (docs/PAUSE_CAROUSEL_PLAN.md)."""
    options = {"games": ["SMB1", "Lost Levels"], "everything": True, "goal": "chosen_games", "goal_games": ["SMB1"]}

    def test_box_items_without_smb3(self) -> None:
        names = {item.name for item in self.multiworld.itempool if item.player == self.player}
        for name in ("SMB1 Super Mushroom", "SMB1 Fire Flower", "SMB1 Starman", "Lost Levels Fire Flower"):
            self.assertIn(name, names)
        self.assertFalse(any(name.startswith(("SMB2 ", "SMB3 ")) for name in names), "only the run's games")


class TestOneGame(SMASTestBase):
    options = {"games": ["SMB2"], "goal": "chosen_games", "goal_games": ["SMB2"]}

    def test_only_smb2(self) -> None:
        names = {loc.name for loc in self.multiworld.get_locations(self.player)}
        self.assertTrue(all(n.startswith("SMB2 ") for n in names), sorted(names)[:5])
        self.assertIn("SMB2 1-1 Mushroom 1", names)


class TestLocationOptions(SMASTestBase):
    """Each kind of check is its own option: here SMB1's coins without its clears, SMB2's grass without its
    Mushrooms. The Lost Levels' All Locations is on, but the game is not in the run, so it has no locations."""
    options = {"games": ["SMB1", "SMB2"], "goal": "chosen_games", "goal_games": ["SMB2"],
               "smb1_level_clears": False, "smb1_coins": True, "smb2_grass": True, "smb2_mushrooms": False,
               "lost_levels_all_locations": True}

    def test_each_kind_is_its_own_option(self) -> None:
        self.assertEqual(self.world._location_kinds("SMB1"), {"coin"})
        self.assertEqual(self.world._location_kinds("SMB2U"), {"level_clear", "grass"})
        names = {loc.name for loc in self.multiworld.get_locations(self.player)}
        self.assertNotIn("SMB1 1-1 Clear", names)
        self.assertIn("SMB2 1-1 Clear", names)
        self.assertNotIn("SMB2 1-1 Mushroom 1", names)
        self.assertFalse(any(name.startswith("Lost Levels ") for name in names))


class TestAllLocationsSwitch(SMASTestBase):
    """A game's All Locations switch overrides its own options, even ones turned off."""
    options = {"games": ["SMB1"], "goal": "chosen_games", "goal_games": ["SMB1"],
               "smb1_all_locations": True, "smb1_level_clears": False}

    def test_all_locations_overrides(self) -> None:
        self.assertEqual(self.world._location_kinds("SMB1"), {"level_clear", "coin", "block"})


class TestEverythingOverrides(SMASTestBase):
    """Everything overrides every game's options, its All Locations switch left off."""
    options = {"games": ["SMB2"], "goal": "chosen_games", "goal_games": ["SMB2"], "everything": True,
               "smb2_level_clears": False, "smb2_mushrooms": False}

    def test_everything_overrides(self) -> None:
        self.assertEqual(self.world._location_kinds("SMB2U"), {"level_clear", "grass", "mushroom"})


class TestCoinShip(SMASTestBase):
    """SMB3's coin ship (docs/AP1_PLAN.md, "Coin ships"): its coins are summoned in the first of worlds 1, 3, 5
    and 6 with a slot playing an SMB3 level; with none, they hold nothing important."""
    options = {"games": ["SMB3"], "goal": "chosen_games", "goal_games": ["SMB3"], "smb3_coins": True}

    def ship_locations(self):
        return [loc for loc in self.multiworld.get_locations(self.player) if " Coin Ship " in loc.name]

    def test_world_one_summons_it(self) -> None:
        from BaseClasses import LocationProgressType
        self.assertEqual(self.world._coin_ship_world(), 0)
        ship = self.ship_locations()
        self.assertTrue(ship)
        for loc in ship:
            self.assertIs(loc.parent_region, self.world.world_regions["SMB3"][0], loc.name)
            self.assertNotEqual(loc.progress_type, LocationProgressType.EXCLUDED, loc.name)

    def test_the_first_world_with_an_smb3_level(self) -> None:
        from ..world import foreign_content
        game = GAMES["SMB3"]
        maps = self.world.level_maps["SMB3"]
        saved = list(maps)
        try:
            other = foreign_content(GAMES["SMB1"].index, 0)
            for slot, lv in enumerate(game.levels):
                if lv.world == 0:
                    maps[slot] = other
            self.assertEqual(self.world._coin_ship_world(), 2, "world 1 without an SMB3 level: world 3")
            for slot, lv in enumerate(game.levels):
                if lv.world in (2, 4, 5):
                    maps[slot] = other
            self.assertIsNone(self.world._coin_ship_world(), "none of worlds 1, 3, 5 and 6 has one")
        finally:
            maps[:] = saved


class TestCoinShipOtherGames(SMASTestBase):
    """Levels from other games: the coin ship's coins are in the world that summons it, or excluded."""
    options = {"games": ["SMB1", "SMB3"], "level_shuffle": "other_games", "goal": "chosen_games",
               "goal_games": ["SMB3"], "smb3_coins": True}

    def test_ship_follows_its_world(self) -> None:
        from BaseClasses import LocationProgressType
        world = self.world._coin_ship_world()
        ship = [loc for loc in self.multiworld.get_locations(self.player) if " Coin Ship " in loc.name]
        self.assertTrue(ship)
        for loc in ship:
            if world is None:
                self.assertEqual(loc.progress_type, LocationProgressType.EXCLUDED, loc.name)
            else:
                self.assertIs(loc.parent_region, self.world.world_regions["SMB3"][world], loc.name)
