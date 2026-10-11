"""The location logic beyond the unlocks: SMB3's (logic_smb3.py), and the bricks only a big player breaks
(logic_big.py)."""

from BaseClasses import LocationProgressType

from ..catalog import GAMES
from ..logic_big import BIG, NEVER, SHELL_GRAB, SHELL_KICK
from ..logic_smb3 import NEEDS
from . import SMASTestBase

POWER = "SMB3 Progressive Power-Up"
STAR = "SMB3 Progressive Starman"
GAME_PREFIX = {"SMB1": "SMB1", "SMBLL": "Lost Levels", "SMB3": "SMB3"}
BIG_ITEM = {"SMB1": "SMB1 Progressive Power-Up", "SMBLL": "Lost Levels Progressive Power-Up", "SMB3": POWER}


CONTROLLER = "SMB3 Water Land Drawbridge Controller"


def free_bridges(test: SMASTestBase) -> list:
    """World 3's drawbridge steps from a cell that does not block: nothing but the bridge in their rule."""
    from ..catalog import SMB3_MAP
    out = []
    for e in test.multiworld.get_entrances(test.player):
        if "(bridge" not in e.name:
            continue
        frm = int(e.name.split()[1], 16)
        if not SMB3_MAP[frm >> 12].nodes[frm].blocks:
            out.append(e)
    return out


def rule_with(test: SMASTestBase, location: str, item: str, count: int) -> bool:
    """A location's own rule with every progression item of the pool held, but `count` of `item`."""
    state = test.multiworld.state.copy()
    for it in test.multiworld.itempool:
        if it.player == test.player and it.advancement:
            state.prog_items[test.player][it.name] += 1
    state.prog_items[test.player][item] = count
    return test.multiworld.get_location(location, test.player).access_rule(state)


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
        for table in (BIG, NEVER, SHELL_KICK, SHELL_GRAB):
            for key, listed in table.items():
                ids = {loc.id for loc in GAMES[key].locations}
                for ident, name in listed.items():
                    self.assertIn(ident, ids, f"{key}: {name}")

    def test_bricks_are_found_in_each_game_and_frozen_coins_are_coins(self) -> None:
        for key in ("SMB1", "SMBLL", "SMB3"):
            self.assertTrue(BIG[key], key)
        self.assertTrue(NEVER["SMBLL"])
        self.assertTrue(NEEDS["fire"])
        tiles = {loc.id: loc for loc in GAMES["SMB3"].locations}
        for ident in NEEDS["fire"]:
            self.assertEqual(tiles[ident].kind, "coin")


class TestEverything(SMASTestBase):
    options = {"everything": True, "access": "worlds"}

    def test_only_bricks_need_a_power_up_in_smb1_lost_levels_smb2(self) -> None:
        for name in ("Lost Levels 1-1 Clear", "SMB2 1-1 Clear"):
            self.assertTrue(self.can_reach_location(name), name)
        smb1 = [loc for loc in self.multiworld.get_locations(self.player)
                if loc.name.startswith("SMB1 1-") and loc.address]
        behind = [loc for loc in smb1 if loc.address in BIG["SMB1"]]
        self.assertTrue(behind and len(behind) < len(smb1))
        self.assertTrue(all(loc.can_reach(self.multiworld.state) for loc in smb1 if loc not in behind))
        self.assertFalse(any(loc.can_reach(self.multiworld.state) for loc in behind))
        take(self, BIG_ITEM["SMB1"])
        self.assertTrue(all(loc.can_reach(self.multiworld.state) for loc in behind))

    def test_bricks_need_a_big_player(self) -> None:
        names = {loc.name for loc in self.multiworld.get_locations(self.player)}
        for key, listed in BIG.items():
            present = [f"{GAME_PREFIX[key]} {name}" for name in listed.values()
                       if f"{GAME_PREFIX[key]} {name}" in names]
            self.assertTrue(present, key)
            for name in present:
                self.assertFalse(rule_with(self, name, BIG_ITEM[key], 0), name)
                self.assertTrue(rule_with(self, name, BIG_ITEM[key], 1), name)

    def test_shell_blocks_need_nothing_with_enemies_and_characters_unshuffled(self) -> None:
        # (The user's review: a green Koopa's shell reaches them small. 4-2's star block and 5-1's wood block
        # were found reachable small, and are no longer big.)
        names = [f"SMB3 {name}" for table in (SHELL_KICK, SHELL_GRAB) for name in table["SMB3"].values()]
        names += ["SMB3 4-2 ? Block (star) (2010)", "SMB3 5-1 Wood Block (mushroom or flower) (382)"]
        for name in names:
            self.assertTrue(rule_with(self, name, POWER, 0), name)
        self.assertTrue(self.world._shell_sure("SMB3", "SMB3"))
        self.assertFalse(self.world._shell_sure("SMB1", "SMB3"))    # a detour, Character Items on: maybe SMB2's

    def test_frozen_coins_need_fire(self) -> None:
        for name in NEEDS["fire"].values():
            self.assertFalse(rule_with(self, f"SMB3 {name}", POWER, 1), name)
            self.assertTrue(rule_with(self, f"SMB3 {name}", POWER, 2), name)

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

    def test_7_7_needs_two_starmen_and_is_a_dead_end(self) -> None:
        self.collect_by_name("SMB3 World 7")
        take(self, POWER, 3)
        take(self, STAR, 1)
        self.assertFalse(self.can_reach_location("SMB3 7-7 Clear"))
        self.assertTrue(self.can_reach_location("SMB3 7-9 Clear"))      # nothing on the map lies past 7-7
        take(self, STAR, 2)
        self.assertTrue(self.can_reach_location("SMB3 7-7 Clear"))

    def test_6_5_needs_flight_and_so_does_what_lies_past_it(self) -> None:
        self.collect_by_name("SMB3 World 6")
        past = "SMB3 World 6 Toad House 2, right chest"
        self.assertTrue(self.can_reach_location("SMB3 6-1 Clear"))
        self.assertFalse(self.can_reach_location("SMB3 6-5 Clear"))
        self.assertFalse(self.can_reach_location(past))
        take(self, POWER, 3)
        self.assertTrue(self.can_reach_location("SMB3 6-5 Clear"))
        self.assertTrue(self.can_reach_location(past))

    def test_a_boulder_needs_the_hammer(self) -> None:
        # World 2's hidden corner: the Frog Suit's Toad house behind a boulder.
        self.collect_by_name("SMB3 World 2")
        take(self, POWER, 3)
        self.assertEqual(len(self.get_items_by_name("SMB3 Hammer")), 1)
        self.assertTrue(self.can_reach_location("SMB3 2-5 Clear"))
        self.assertFalse(self.can_reach_location("SMB3 World 2 Toad House 3, right chest"))
        take(self, "SMB3 Hammer")
        self.assertTrue(self.can_reach_location("SMB3 World 2 Toad House 3, right chest"))

    def test_drawbridges_are_free_and_the_controller_is_out_by_default(self) -> None:
        bridges = free_bridges(self)
        self.assertTrue(bridges)
        state = self.multiworld.state.copy()
        self.assertTrue(all(e.access_rule(state) for e in bridges))
        self.assertNotIn(CONTROLLER, {i.name for i in self.multiworld.itempool if i.player == self.player})
        self.assertNotIn("logic_enhancements", self.world.fill_slot_data()["games"]["3"])

    def test_a_lock_needs_its_fortress(self) -> None:
        # World 1's fortress opens the lock (0,5 on the map) down to 1-5, 1-6 and the airship; 1-4's panel,
        # where the step starts, must be cleared to be left that way too.
        entrance = self.multiworld.get_entrance("SMB3 0404 to 0604 (lock 0x0504)", self.player)
        state = self.multiworld.state.copy()
        self.assertFalse(entrance.access_rule(state))
        state.prog_items[self.player]["SMB3 1-4 Cleared"] = 1
        self.assertFalse(entrance.access_rule(state))
        state.prog_items[self.player]["SMB3 World 1 Fortress Cleared"] = 1
        self.assertTrue(entrance.access_rule(state))
        names = {i.name for i in self.multiworld.itempool if i.player == self.player}
        self.assertNotIn("SMB3 World 1 Fortress Cleared", names)      # an event, never in the pool

    def test_beanstalk_locations_are_not_excluded_with_smb3_playing_its_own_levels(self) -> None:
        for name in NEEDS["tail_if_enemy_shuffle"].values():
            location = self.multiworld.get_location(f"SMB3 {name}", self.player)
            self.assertEqual(location.progress_type, LocationProgressType.DEFAULT, name)

    def test_beanstalk_brick_needs_nothing_with_enemies_unshuffled(self) -> None:
        # (World 6 needs flight anyway, for 6-5: the brick's own rule is checked alone.)
        ident = next(iter(NEEDS["tail_if_enemy_shuffle"]))
        loc = next(l for l in GAMES["SMB3"].locations if l.id == ident)
        self.assertEqual(self.world._smb3_needs(loc, loc.in_level), [])


class TestLostLevelsWorldNine(SMASTestBase):
    options = {"everything": True, "access": "worlds", "lost_levels_worlds": "all_together"}

    def test_water_blocks_are_no_locations(self) -> None:
        names = {loc.name for loc in self.multiworld.get_locations(self.player)}
        self.assertIn("Lost Levels 9-1 Clear", names)     # world 9 is in the run: the test can fail
        for name in NEVER["SMBLL"].values():
            self.assertNotIn(f"Lost Levels {name}", names)


class TestEnemyShuffleAndNormalTower(SMASTestBase):
    options = {"everything": True, "access": "worlds", "enemy_shuffle": True, "smb3_tower_pwing_blocks": "normal",
               "smb3_tower_descent_block": "normal"}

    def test_beanstalk_brick_needs_a_tail(self) -> None:
        ident = next(iter(NEEDS["tail_if_enemy_shuffle"]))
        loc = next(l for l in GAMES["SMB3"].locations if l.id == ident)
        self.assertEqual(self.world._smb3_needs(loc, loc.in_level), ["tail"])

    def test_shell_blocks_need_a_big_player(self) -> None:
        for table in (SHELL_KICK, SHELL_GRAB):
            for name in table["SMB3"].values():
                self.assertFalse(rule_with(self, f"SMB3 {name}", POWER, 0), name)
                self.assertTrue(rule_with(self, f"SMB3 {name}", POWER, 1), name)

    def test_tower_blocks_normal_need_the_p_wing(self) -> None:
        name = f"SMB3 {next(iter(NEEDS['tower_pwing'].values()))}"
        location = self.multiworld.get_location(name, self.player)
        self.assertEqual(location.progress_type, LocationProgressType.DEFAULT)
        self.collect_by_name("SMB3 World 5")
        self.assertFalse(self.can_reach_location(name))
        self.collect_by_name("SMB3 P-Wing")
        self.assertTrue(self.can_reach_location(name))


class TestDrawbridgeController(SMASTestBase):
    options = {"everything": True, "access": "worlds", "smb3_drawbridges": "controller"}

    def test_the_bridges_need_the_controller(self) -> None:
        bridges = free_bridges(self)
        self.assertTrue(bridges)
        state = self.multiworld.state.copy()
        self.assertFalse(any(e.access_rule(state) for e in bridges))
        state.prog_items[self.player][CONTROLLER] = 1
        self.assertTrue(all(e.access_rule(state) for e in bridges))

    def test_one_controller_in_the_pool_and_the_port_told(self) -> None:
        names = [i.name for i in self.multiworld.itempool if i.player == self.player]
        self.assertEqual(names.count(CONTROLLER), 1)
        self.assertEqual(self.world.fill_slot_data()["games"]["3"]["logic_enhancements"], 0x02)


class TestRandomCharacterShells(SMASTestBase):
    options = {"everything": True, "access": "worlds", "random_character": True}

    def test_shell_blocks_need_a_big_player(self) -> None:
        for name in SHELL_GRAB["SMB3"].values():
            self.assertFalse(rule_with(self, f"SMB3 {name}", POWER, 0), name)

    def test_beanstalk_locations_hold_nothing_important(self) -> None:
        # (A random character may be another game's: no carried shell, no tail.)
        for name in NEEDS["tail_if_enemy_shuffle"].values():
            location = self.multiworld.get_location(f"SMB3 {name}", self.player)
            self.assertEqual(location.progress_type, LocationProgressType.EXCLUDED, name)
