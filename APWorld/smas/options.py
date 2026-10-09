"""The YAML's options (docs/AP1_PLAN.md §5, §10 in the port's repository)."""

from dataclasses import dataclass

from Options import (Choice, DeathLink, DefaultOnToggle, OptionGroup, OptionSet, PerGameCommonOptions, Range,
                     Toggle)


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


class EnemyShuffle(Choice):
    """Shuffle the enemies, by kind (walkers, fliers, swimmers...): each game's among its own game's, or among
    every game's -- a Goomba's place in SMB2 can hold an SMB3 Koopa, running its own game's code. Progression
    enemies (SMB2's Trouters and other rides) and bosses are never shuffled."""
    display_name = "Enemy Shuffle"
    option_off = 0
    option_own_game = 1
    option_all_games = 2
    alias_false = 0
    alias_true = 1
    default = 0


class RandomCharacter(Toggle):
    """With Character Items: each level starts as a random one of the characters you have received (L and R still
    change it at the level's intro). Without them: each level is played by a random one of its own game's
    characters."""
    display_name = "Random Character"


class CharacterItems(DefaultOnToggle):
    """The characters are items. Each game's own Mario plays its levels from the start; every other character --
    any game's: SMB1's Luigi, SMB2's Peach, SMB3's Mario in an SMB1 level -- once received. Pick who plays at a
    level's intro (the level preview, SMB2's character select, SMB3's map) with L and R. Never needed to finish
    anything: the logic only ever asks for each game's Mario."""
    display_name = "Character Items"


class LostLevelsWorlds(Choice):
    """Which of The Lost Levels' worlds the run plays: 1-8; 1-9 then A-D; or all thirteen together."""
    display_name = "Lost Levels Worlds"
    option_one_to_eight = 0
    option_nine_then_a_to_d = 1
    option_all_together = 2
    default = 0


class Everything(Toggle):
    """Every location of every game in the run is a check -- every coin, block and patch of grass too. Overrides
    each game's All Locations switch and its own location options."""
    display_name = "Everything"


# Each game's locations: an All Locations switch, which overrides that game's
# own options, then one option per kind of check.

class Smb1AllLocations(Toggle):
    """Every SMB1 location is a check: level clears, coins and item blocks. Overrides SMB1's options below."""
    display_name = "SMB1 All Locations"


class Smb1LevelClears(DefaultOnToggle):
    """Clearing each SMB1 level is a check."""
    display_name = "SMB1 Level Clears"


class Smb1Coins(Toggle):
    """Every SMB1 coin is a check."""
    display_name = "SMB1 Coins"


class Smb1Blocks(Toggle):
    """Every SMB1 block that gives an item is a check."""
    display_name = "SMB1 Blocks"


class LostLevelsAllLocations(Toggle):
    """Every Lost Levels location is a check: level clears, coins and item blocks. Overrides The Lost Levels'
    options below."""
    display_name = "Lost Levels All Locations"


class LostLevelsLevelClears(DefaultOnToggle):
    """Clearing each Lost Levels level is a check."""
    display_name = "Lost Levels Level Clears"


class LostLevelsCoins(Toggle):
    """Every Lost Levels coin is a check."""
    display_name = "Lost Levels Coins"


class LostLevelsBlocks(Toggle):
    """Every Lost Levels block that gives an item is a check."""
    display_name = "Lost Levels Blocks"


class Smb2AllLocations(Toggle):
    """Every SMB2 location is a check: level clears, pluckable grass and subspace Mushrooms. Overrides SMB2's
    options below."""
    display_name = "SMB2 All Locations"


class Smb2LevelClears(DefaultOnToggle):
    """Clearing each SMB2 level is a check."""
    display_name = "SMB2 Level Clears"


class Smb2Grass(Toggle):
    """Every patch of pluckable SMB2 grass is a check (not subspace's copies)."""
    display_name = "SMB2 Grass"


class Smb2Mushrooms(DefaultOnToggle):
    """Each subspace Mushroom (the ones that raise the life meter) is a check."""
    display_name = "SMB2 Mushrooms"


class Smb3AllLocations(Toggle):
    """Every SMB3 location is a check: level clears, coins, item blocks, Toad houses and Hammer Bros. Overrides
    SMB3's options below."""
    display_name = "SMB3 All Locations"


class Smb3LevelClears(DefaultOnToggle):
    """Clearing each SMB3 level is a check."""
    display_name = "SMB3 Level Clears"


class Smb3Coins(Toggle):
    """Every SMB3 coin is a check."""
    display_name = "SMB3 Coins"


class Smb3Blocks(Toggle):
    """Every SMB3 block that gives an item is a check, the giant ? blocks included."""
    display_name = "SMB3 Blocks"


class Smb3ToadHouses(DefaultOnToggle):
    """The Toad houses are checks: their chests, the white houses and 1-3's secret house."""
    display_name = "SMB3 Toad Houses"


class Smb3HammerBros(DefaultOnToggle):
    """Beating each Hammer Bro on the map is a check."""
    display_name = "SMB3 Hammer Bros"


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
    character_items: CharacterItems
    lost_levels_worlds: LostLevelsWorlds
    everything: Everything
    smb1_all_locations: Smb1AllLocations
    smb1_level_clears: Smb1LevelClears
    smb1_coins: Smb1Coins
    smb1_blocks: Smb1Blocks
    lost_levels_all_locations: LostLevelsAllLocations
    lost_levels_level_clears: LostLevelsLevelClears
    lost_levels_coins: LostLevelsCoins
    lost_levels_blocks: LostLevelsBlocks
    smb2_all_locations: Smb2AllLocations
    smb2_level_clears: Smb2LevelClears
    smb2_grass: Smb2Grass
    smb2_mushrooms: Smb2Mushrooms
    smb3_all_locations: Smb3AllLocations
    smb3_level_clears: Smb3LevelClears
    smb3_coins: Smb3Coins
    smb3_blocks: Smb3Blocks
    smb3_toad_houses: Smb3ToadHouses
    smb3_hammer_bros: Smb3HammerBros
    smb3_tower_pwing_blocks: Smb3TowerPWingBlocks
    smb3_tower_descent_block: Smb3TowerDescentBlock
    smb3_drawbridges: Smb3Drawbridges
    goal: Goal
    goal_count: GoalCount
    goal_games: GoalGames
    death_link: DeathLink


option_groups = [
    OptionGroup("Games and Progression", [Games, Access, Goal, GoalCount, GoalGames]),
    OptionGroup("Shuffles", [LevelShuffle, EnemyShuffle, RandomCharacter, CharacterItems, LostLevelsWorlds, Smb3Drawbridges]),
    OptionGroup("Locations", [Everything]),
    OptionGroup("SMB1 Locations", [Smb1AllLocations, Smb1LevelClears, Smb1Coins, Smb1Blocks]),
    OptionGroup("Lost Levels Locations", [LostLevelsAllLocations, LostLevelsLevelClears, LostLevelsCoins,
                                          LostLevelsBlocks]),
    OptionGroup("SMB2 Locations", [Smb2AllLocations, Smb2LevelClears, Smb2Grass, Smb2Mushrooms]),
    OptionGroup("SMB3 Locations", [Smb3AllLocations, Smb3LevelClears, Smb3Coins, Smb3Blocks, Smb3ToadHouses,
                                   Smb3HammerBros, Smb3TowerPWingBlocks, Smb3TowerDescentBlock]),
]
