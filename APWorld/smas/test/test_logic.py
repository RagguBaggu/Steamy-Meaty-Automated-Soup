"""SMB3's location logic (logic_smb3.py) and the other games' lack of any."""

from BaseClasses import LocationProgressType

from ..catalog import GAMES
from ..logic_smb3 import NEEDS
from . import SMASTestBase

POWER = "SMB3 Progressive Power-Up"
STAR = "SMB3 Progressive Starman"


def take(test: SMASTestBase, name: str, count: int = 1) -> None:
    """`count` copies of an item (collect_by_name takes every copy in the pool)."""
    items = test.get_items_by_name(name)
    test.assertGreaterEqual(len(items), count, name)
    test.collect(items[:count])


class TestLogicData(SMASTestBase):
    def test_every_listed_location_is_in_the_catalogue(self) -> None:
        ids = {loc.id for loc in GAMES["SMB3"].locations}
        for need, listed in NEEDS.items():
            for ident, name in listed.items():
                self.assertIn(ident, ids, f"{need}: {name}")


class TestEverything(SMASTestBase):
    options = {"everything": True, "access": "worlds"}

    def test_smb1_lost_levels_smb2_need_no_power_up(self) -> None:
        for name in ("SMB1 1-1 ? Block (mushroom or flower) (1105)", "Lost Levels 1-1 Clear", "SMB2 1-1 Clear"):
            if name in self.multiworld.regions.location_cache[self.player]:
                self.assertTrue(self.can_reach_location(name), name)
        smb1 = [loc for loc in self.multiworld.get_locations(self.player)
                if loc.name.startswith("SMB1 1-") and loc.address]
        self.assertTrue(smb1 and all(loc.can_reach(self.multiworld.state) for loc in smb1))

    def test_flight(self) -> None:
        name = "SMB3 1-1 Brick (1-up) (2298)"       # above 1-1's hills
        self.assertTrue(self.can_reach_location("SMB3 1-1 ? Block (coin) (363)"))
        self.assertFalse(self.can_reach_location(name))
        take(self, POWER, 2)
        self.assertFalse(self.can_reach_location(name))
        take(self, POWER, 3)
        self.assertTrue(self.can_reach_location(name))

    def test_impossible_blocks_are_no_locations(self) -> None:
        names = {loc.name for loc in self.multiworld.get_locations(self.player)}
        for ident, name in NEEDS["impossible"].items():
            self.assertNotIn(f"SMB3 {name}", names)
        self.assertIn("SMB3 2-3 Brick (coin) (3663)", names)      # the column's top block stays

    def test_tower_blocks_are_junk_only_by_default(self) -> None:
        for listed in (NEEDS["tower_pwing"], NEEDS["tower_descent"]):
            for name in listed.values():
                location = self.multiworld.get_location(f"SMB3 {name}", self.player)
                self.assertEqual(location.progress_type, LocationProgressType.EXCLUDED, name)

    def test_7_7_and_its_world_need_two_starmen(self) -> None:
        self.collect_by_name("SMB3 World 7")
        take(self, POWER, 3)
        take(self, STAR, 1)
        self.assertFalse(self.can_reach_location("SMB3 7-7 Clear"))
        self.assertFalse(self.can_reach_location("SMB3 7-1 Clear"))   # 7-7 may stand on the world's path
        take(self, STAR, 2)
        self.assertTrue(self.can_reach_location("SMB3 7-7 Clear"))
        self.assertTrue(self.can_reach_location("SMB3 7-1 Clear"))

    def test_6_5_needs_flight_and_so_does_world_6(self) -> None:
        self.collect_by_name("SMB3 World 6")
        self.assertFalse(self.can_reach_location("SMB3 6-5 Clear"))
        self.assertFalse(self.can_reach_location("SMB3 6-1 Clear"))
        take(self, POWER, 3)
        self.assertTrue(self.can_reach_location("SMB3 6-5 Clear"))

    def test_beanstalk_brick_needs_nothing_with_enemies_unshuffled(self) -> None:
        # (World 6 needs flight anyway, for 6-5: the brick's own rule is checked alone.)
        ident = next(iter(NEEDS["tail_if_enemy_shuffle"]))
        loc = next(l for l in GAMES["SMB3"].locations if l.id == ident)
        self.assertEqual(self.world._smb3_needs(loc, loc.in_level), [])


class TestEnemyShuffleAndNormalTower(SMASTestBase):
    options = {"everything": True, "access": "worlds", "enemy_shuffle": True, "smb3_tower_pwing_blocks": "normal",
               "smb3_tower_descent_block": "normal"}

    def test_beanstalk_brick_needs_a_tail(self) -> None:
        ident = next(iter(NEEDS["tail_if_enemy_shuffle"]))
        loc = next(l for l in GAMES["SMB3"].locations if l.id == ident)
        self.assertEqual(self.world._smb3_needs(loc, loc.in_level), ["tail"])

    def test_tower_blocks_normal_need_the_p_wing(self) -> None:
        name = f"SMB3 {next(iter(NEEDS['tower_pwing'].values()))}"
        location = self.multiworld.get_location(name, self.player)
        self.assertEqual(location.progress_type, LocationProgressType.DEFAULT)
        self.collect_by_name("SMB3 World 5")
        self.assertFalse(self.can_reach_location(name))
        self.collect_by_name("SMB3 P-Wing")
        self.assertTrue(self.can_reach_location(name))
