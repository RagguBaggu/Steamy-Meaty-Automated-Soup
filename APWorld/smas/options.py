"""The YAML's options (docs/AP1_PLAN.md §5, §10 in the port's repository)."""

from dataclasses import dataclass

from Options import Choice, DeathLink, OptionGroup, OptionSet, PerGameCommonOptions, Range, Toggle


class Games(OptionSet):
    """The games in the run. Each brings its levels, its checks and its items."""
    display_name = "Games"
    valid_keys = {"SMB1", "Lost Levels", "SMB2", "SMB3"}
    default = frozenset({"SMB1", "Lost Levels", "SMB2", "SMB3"})


class Access(Choice):
    """What a level needs to be played.
    Worlds: its world's unlock (one item per world).
    Levels: its own unlock (one item per level).
    Both: its world's and its own."""
    display_name = "Access"
    option_worlds = 0
    option_levels = 1
    option_both = 2
    default = 0


class LevelShuffle(Choice):
    """Shuffle each game's levels: within their worlds, or from any world -- or levels from other games: the
    games in the run share one pool, so a slot in one game may play another game's level, as that game's own
    character. Castles, fortresses and airships only trade with their own kind (a castle or an airship ends a
    world in any game; SMB3's fortresses only trade among themselves)."""
    display_name = "Level Shuffle"
    option_off = 0
    option_within_world = 1
    option_any_world = 2
    option_other_games = 3
    default = 0


class EnemyShuffle(Toggle):
    """Shuffle each game's enemies among their own game's, by kind (walkers, fliers, swimmers...)."""
    display_name = "Enemy Shuffle"


class RandomCharacter(Toggle):
    """Each level is played by a random one of its own game's characters."""
    display_name = "Random Character"


class LostLevelsWorlds(Choice):
    """Which of The Lost Levels' worlds the run plays: 1-8; 1-9 then A-D; or all thirteen together."""
    display_name = "Lost Levels Worlds"
    option_one_to_eight = 0
    option_nine_then_a_to_d = 1
    option_all_together = 2
    default = 0


class Everything(Toggle):
    """Every location of every game in the run is a check -- every coin, block and patch of grass too. Overrides
    the per-game location options below."""
    display_name = "Everything"


class Smb1Locations(OptionSet):
    """SMB1's checks. Level clears, coins, item blocks."""
    display_name = "SMB1 Locations"
    valid_keys = {"Level Clears", "Coins", "Blocks"}
    default = frozenset({"Level Clears"})


class LostLevelsLocations(OptionSet):
    """The Lost Levels' checks. Level clears, coins, item blocks."""
    display_name = "Lost Levels Locations"
    valid_keys = {"Level Clears", "Coins", "Blocks"}
    default = frozenset({"Level Clears"})


class Smb2Locations(OptionSet):
    """SMB2's checks. Level clears, pluckable grass, subspace Mushrooms."""
    display_name = "SMB2 Locations"
    valid_keys = {"Level Clears", "Grass", "Mushrooms"}
    default = frozenset({"Level Clears", "Mushrooms"})


class Smb3Locations(OptionSet):
    """SMB3's checks. Level clears, coins, item blocks, Toad houses (their chests, the white houses and 1-3's
    secret house), Hammer Bros."""
    display_name = "SMB3 Locations"
    valid_keys = {"Level Clears", "Coins", "Blocks", "Toad Houses", "Hammer Bros"}
    default = frozenset({"Level Clears", "Toad Houses", "Hammer Bros"})


class Smb3TowerPWingBlocks(Choice):
    """World 5's tower: the three 1-up blocks hanging over nothing, which all but need the P-Wing. Junk only
    keeps anything important off them; normal lets anything go there (logic: the P-Wing)."""
    display_name = "SMB3 5-Tower P-Wing Blocks"
    option_junk_only = 0
    option_normal = 1
    default = 0


class Smb3TowerDescentBlock(Choice):
    """World 5's way back down: the 1-up block only a tail strike reaches, after which the climb back up is a
    long one. Junk only keeps anything important off it; normal lets anything go there (logic: the Raccoon)."""
    display_name = "SMB3 5-Tower Descent Block"
    option_junk_only = 0
    option_normal = 1
    default = 0


class Smb3Drawbridges(Choice):
    """World 3's drawbridges. Vanilla: they rise and fall each time a level is entered and left, as in the
    game (logic: always passable). Controller: they stay raised until the Water Land Drawbridge Controller
    arrives, then stay down for good (logic: the Controller)."""
    display_name = "SMB3 Drawbridges"
    option_vanilla = 0
    option_controller = 1
    default = 0


class Goal(Choice):
    """What finishes the run: beat every game in it (its final boss), any number of them (Goal Count), or the
    chosen ones (Goal Games)."""
    display_name = "Goal"
    option_all_games = 0
    option_any_count = 1
    option_chosen_games = 2
    default = 0


class GoalCount(Range):
    """With Goal: any count -- how many games' final bosses."""
    display_name = "Goal Count"
    range_start = 1
    range_end = 4
    default = 2


class GoalGames(OptionSet):
    """With Goal: chosen games -- whose final bosses. Games not in the run are ignored."""
    display_name = "Goal Games"
    valid_keys = {"SMB1", "Lost Levels", "SMB2", "SMB3"}
    default = frozenset({"SMB3"})


@dataclass
class SMASOptions(PerGameCommonOptions):
    games: Games
    access: Access
    level_shuffle: LevelShuffle
    enemy_shuffle: EnemyShuffle
    random_character: RandomCharacter
    lost_levels_worlds: LostLevelsWorlds
    everything: Everything
    smb1_locations: Smb1Locations
    lost_levels_locations: LostLevelsLocations
    smb2_locations: Smb2Locations
    smb3_locations: Smb3Locations
    smb3_tower_pwing_blocks: Smb3TowerPWingBlocks
    smb3_tower_descent_block: Smb3TowerDescentBlock
    smb3_drawbridges: Smb3Drawbridges
    goal: Goal
    goal_count: GoalCount
    goal_games: GoalGames
    death_link: DeathLink


option_groups = [
    OptionGroup("Games and Progression", [Games, Access, Goal, GoalCount, GoalGames]),
    OptionGroup("Shuffles", [LevelShuffle, EnemyShuffle, RandomCharacter, LostLevelsWorlds, Smb3Drawbridges]),
    OptionGroup("Locations", [Everything, Smb1Locations, LostLevelsLocations, Smb2Locations, Smb3Locations,
                              Smb3TowerPWingBlocks, Smb3TowerDescentBlock]),
]
