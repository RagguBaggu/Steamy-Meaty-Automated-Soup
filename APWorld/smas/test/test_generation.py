"""The world generates, beatable, under each access mode and location set.

WorldTestBase runs Archipelago's generic checks for each class: every item
placed, every location reachable, the goal reachable. The rest checks what
the port depends on (docs/AP1_PLAN.md §3, §10 in the port's repository).
"""

from ..catalog import GAMES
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

    def test_slot_data(self) -> None:
        data = self.world.fill_slot_data()
        self.assertEqual(data["format"], 1)
        self.assertEqual(data["access"], "worlds")
        self.assertEqual(set(data["games"]), {"0", "1", "2", "3"})
        self.assertNotIn("level_map", data["games"]["0"])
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


class TestOneGame(SMASTestBase):
    options = {"games": ["SMB2"], "goal": "chosen_games", "goal_games": ["SMB2"]}

    def test_only_smb2(self) -> None:
        names = {loc.name for loc in self.multiworld.get_locations(self.player)}
        self.assertTrue(all(n.startswith("SMB2 ") for n in names), sorted(names)[:5])
        self.assertIn("SMB2 1-1 Mushroom 1", names)
