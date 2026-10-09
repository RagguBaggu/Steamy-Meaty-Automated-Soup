#include "Randomizer/Items.h"

#include <algorithm>
#include <unordered_map>

#include "Randomizer/Catalog.h"
#include "Randomizer/Characters.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Settings.h"

namespace Randomizer {

namespace {

constexpr const char* kPrefix[kGameCount] = {"SMB1", "Lost Levels", "SMB2", "SMB3"};

std::string WorldLabel(uint8_t game, uint8_t world) {
    if (game == 1 && world >= 9) return std::string(1, static_cast<char>('A' + (world - 9)));
    return std::to_string(world + 1);
}

std::vector<Item> Build(uint8_t game) {
    std::vector<Item> out;
    const std::string p = kPrefix[game];
    for (uint8_t w = 0; w < WorldCount(game); ++w) {
        out.push_back({MakeItem(game, ItemKind::WorldUnlock, w), p + " World " + WorldLabel(game, w), 1,
                       ItemClassification::Progression});
    }
    const auto levels = Levels(game);
    for (size_t i = 0; i < levels.size(); ++i) {
        const LevelEntry& e = levels[i];
        const uint32_t clear = game == 3 ? Smb3LevelClearLocation(e.id) : LevelClearLocation(game, e.world, e.level);
        out.push_back({MakeItem(game, ItemKind::LevelUnlock, static_cast<uint16_t>(i)), p + " " + LocationName(clear), 1,
                       ItemClassification::Progression});
    }
    if (PowerUpTiers(game) != 0) {
        out.push_back({MakeItem(game, ItemKind::ProgressivePowerUp), p + " Progressive Power-Up", PowerUpTiers(game),
                       ItemClassification::Progression});
    }
    if (game == 3) {
        out.push_back({MakeItem(3, ItemKind::Suit, static_cast<uint16_t>(Smb3Suit::Frog)), "SMB3 Frog Suit", 1,
                       ItemClassification::Useful});
        out.push_back({MakeItem(3, ItemKind::Suit, static_cast<uint16_t>(Smb3Suit::Tanooki)), "SMB3 Tanooki Suit", 1,
                       ItemClassification::Useful});
        out.push_back({MakeItem(3, ItemKind::Suit, static_cast<uint16_t>(Smb3Suit::Hammer)), "SMB3 Hammer Suit", 1,
                       ItemClassification::Useful});
        // One reusable copy each (kSmb3Reusable). The P-Wing and the Hammer are
        // lasting keys (5-6's coins, 5-Tower's 1-ups; the map's boulders); the
        // Warp Whistle is a convenience, never in logic.
        out.push_back({MakeItem(3, ItemKind::InventoryItem, kSmb3InventoryPWing), "SMB3 P-Wing", 1,
                       ItemClassification::Progression});
        out.push_back({MakeItem(3, ItemKind::InventoryItem, kSmb3InventoryHammer), "SMB3 Hammer", 1,
                       ItemClassification::Progression});
        out.push_back({MakeItem(3, ItemKind::InventoryItem, kSmb3InventoryWarpWhistle), "SMB3 Warp Whistle", 1,
                       ItemClassification::Useful});
        // Only in a run with the drawbridge option (the APWorld leaves it out
        // otherwise): a key to world 3's bridges.
        out.push_back({MakeItem(3, ItemKind::MapKey, static_cast<uint16_t>(Smb3MapKey::Drawbridges)),
                       "SMB3 Water Land Drawbridge Controller", 1, ItemClassification::Progression});
    }
    // SMB3's is progression: 7-7 is a Starman run, with its second tier (the normal time).
    out.push_back({MakeItem(game, ItemKind::ProgressiveStarman), p + " Progressive Starman", kStarmanTiers,
                   game == 3 ? ItemClassification::Progression : ItemClassification::Useful});
    if (game == 2) {
        out.push_back({MakeItem(2, ItemKind::ExtraHeart), "SMB2 Extra Heart", kExtraHearts, ItemClassification::Useful});
    }
    // The characters (AP2 2c, the user's call of 2026-10-08): each one
    // received may be picked to play any level; a game's own Mario plays its
    // own levels without his. Never needed by the logic: useful.
    for (Character c : CharactersOf(game)) {
        out.push_back({MakeItem(game, ItemKind::Character, CharacterIndex(c)), CharacterName(c), 1, ItemClassification::Useful});
    }
    // Filler: as many as the pool needs (count 0). A 1-up, a coin or ten (each
    // game counting them its own way), and SMB3's box items.
    out.push_back({MakeItem(game, ItemKind::OneUp), p + " 1-Up", 0, ItemClassification::Filler});
    for (uint16_t n : kCoinItems) {
        out.push_back({MakeItem(game, ItemKind::Coins, n), p + (n == 1 ? std::string(" Coin") : " " + std::to_string(n) + " Coins"),
                       0, ItemClassification::Filler});
    }
    if (game < 3) {
        // The counted item box's slots for this game (docs/ITEM_BOX_PLAN.md):
        // one each into the file's inventory, used from SMB3's box (the
        // APWorld deals them only with SMB3 in the run).
        out.push_back({MakeItem(game, ItemKind::InventoryItem, 0x01), p + (game == 2 ? " Mushroom" : " Super Mushroom"), 0,
                       ItemClassification::Filler});
        if (game != 2) {
            out.push_back({MakeItem(game, ItemKind::InventoryItem, 0x02), p + " Fire Flower", 0, ItemClassification::Filler});
        }
        out.push_back({MakeItem(game, ItemKind::InventoryItem, 0x09), p + " Starman", 0, ItemClassification::Filler});
    }
    if (game == 3) {
        static const char* const kBoxNames[] = {"", "Super Mushroom", "Fire Flower", "Super Leaf", "", "", "", "Jugem's Cloud",
                                                "", "Starman", "Anchor", "", "", "Music Box"};
        for (uint16_t id : kSmb3BoxFiller) {
            out.push_back({MakeItem(3, ItemKind::InventoryItem, id), p + " " + kBoxNames[id], 0, ItemClassification::Filler});
        }
    }
    return out;
}

const std::unordered_map<uint32_t, std::string>& Index() {
    static const std::unordered_map<uint32_t, std::string> index = [] {
        std::unordered_map<uint32_t, std::string> m;
        for (uint8_t g = 0; g < kGameCount; ++g) {
            for (const Item& i : Items(g)) m.emplace(i.id, i.name);
        }
        return m;
    }();
    return index;
}

} // namespace

uint8_t WorldCount(uint8_t game) {
    switch (game) {
        case 0: return 8;
        case 1: return 13;
        case 2: return 7;
        case 3: return 8;
        default: return 0;
    }
}

uint8_t PowerUpTiers(uint8_t game) {
    switch (game) {
        case 0:
        case 1: return 2;
        case 3: return 3;
        default: return 0;
    }
}

const std::vector<Item>& Items(uint8_t game) {
    static const std::array<std::vector<Item>, kGameCount> all = {Build(0), Build(1), Build(2), Build(3)};
    static const std::vector<Item> none;
    return game < kGameCount ? all[game] : none;
}

bool IsItem(uint32_t id) { return Index().count(id) != 0; }

std::string ItemName(uint32_t id) {
    const auto it = Index().find(id);
    return it == Index().end() ? std::string() : it->second;
}

Unlocks UnlocksFrom(const std::vector<uint32_t>& items) {
    Unlocks u;
    for (uint8_t g = 0; g < kGameCount; ++g) {
        u.worlds[g].assign(WorldCount(g), false);
        u.levels[g].assign(Levels(g).size(), false);
    }
    for (uint32_t id : items) {
        if (!IsItem(id)) continue; // a newer APWorld's item: kept in the file, ignored here
        const uint8_t g = ItemGame(id);
        const uint16_t arg = ItemArg(id);
        switch (ItemKindOf(id)) {
            case ItemKind::WorldUnlock:
                if (arg < u.worlds[g].size()) u.worlds[g][arg] = true;
                break;
            case ItemKind::LevelUnlock:
                if (arg < u.levels[g].size()) u.levels[g][arg] = true;
                break;
            case ItemKind::ProgressivePowerUp:
                u.powerUp[g] = static_cast<uint8_t>(std::min<int>(u.powerUp[g] + 1, PowerUpTiers(g)));
                break;
            case ItemKind::Suit:
                if (arg < 3) u.suits = static_cast<uint8_t>(u.suits | (1u << arg));
                break;
            case ItemKind::ProgressiveStarman:
                u.starman[g] = static_cast<uint8_t>(std::min<int>(u.starman[g] + 1, kStarmanTiers));
                break;
            case ItemKind::ExtraHeart:
                u.extraHearts = static_cast<uint8_t>(std::min<int>(u.extraHearts + 1, kExtraHearts));
                break;
            case ItemKind::InventoryItem:
                if (g == 3) u.inventory.push_back(arg); // (another game's: the file's inventory alone)
                break;
            case ItemKind::OneUp:
                ++u.oneUps[g];
                break;
            case ItemKind::MapKey:
                if (arg < 8) u.smb3MapKeys = static_cast<uint8_t>(u.smb3MapKeys | (1u << arg));
                break;
            case ItemKind::Coins:
                break; // given once, in the game (its ApplyArchipelagoItem)
            case ItemKind::Character:
                u.characters = static_cast<uint16_t>(u.characters | (1u << static_cast<int>(CharacterAt(g, static_cast<uint8_t>(arg)))));
                break;
        }
    }
    return u;
}

std::vector<uint8_t> PickableCharacters(const Unlocks& u, uint8_t game) {
    const auto own = static_cast<uint8_t>(CharacterAt(game, 0));
    std::vector<uint8_t> out{own};
    for (int c = 0; c < kCharacterCount; ++c) {
        if (c != own && (u.characters & (1u << c)) != 0) out.push_back(static_cast<uint8_t>(c));
    }
    return out;
}

int8_t CharacterPicker::Allowed(const File& f, uint8_t game, int8_t pick) const {
    const std::vector<uint8_t> allowed = PickableCharacters(f.unlocks, game);
    if (pick >= 0 && std::find(allowed.begin(), allowed.end(), static_cast<uint8_t>(pick)) != allowed.end()) return pick;
    return static_cast<int8_t>(allowed.front());
}

int8_t CharacterPicker::First(const File& f, uint8_t game) {
    const std::vector<uint8_t> allowed = PickableCharacters(f.unlocks, game);
    if (f.characterItems == 2) return static_cast<int8_t>(allowed[rng_.Below(static_cast<uint32_t>(allowed.size()))]);
    return Allowed(f, game, f.playingAs);
}

void CharacterPicker::WantSmb2() {
    const auto c = static_cast<Character>(pick_);
    smb2Wanted_ = pick_ >= 0 && CharacterGame(c) == 2 ? static_cast<int8_t>(CharacterIndex(c)) : int8_t{-1};
}

std::optional<int8_t> CharacterPicker::Frame(const File& f, std::optional<uint8_t> intro, int step, int8_t smb2Cursor,
                                             uint64_t frame) {
    if (!intro) {
        intro_ = false;
        smb2Cursor_ = smb2Wanted_ = -1;
        return std::nullopt;
    }
    const uint8_t game = *intro;
    if (!intro_ || introGame_ != game) {
        pick_ = First(f, game);
        WantSmb2();
    }
    intro_ = true;
    introGame_ = game;
    introFrame_ = frame;
    introSeen_ = true;
    bool changed = false;
    // SMB2's select: its own d-pad's move picks the character under its cursor.
    if (game == 2 && smb2Cursor >= 0) {
        if (smb2Cursor_ >= 0 && smb2Cursor != smb2Cursor_ && smb2Cursor != smb2Wanted_) {
            pick_ = static_cast<int8_t>(CharacterAt(2, static_cast<uint8_t>(smb2Cursor)));
            smb2Wanted_ = -1;
            changed = true;
        }
        smb2Cursor_ = smb2Cursor;
    }
    // L and R: the previous or next of the allowed.
    if (step != 0) {
        const std::vector<uint8_t> allowed = PickableCharacters(f.unlocks, game);
        const auto at = std::find(allowed.begin(), allowed.end(), static_cast<uint8_t>(Allowed(f, game, pick_)));
        const size_t n = allowed.size(), i = static_cast<size_t>(at - allowed.begin());
        pick_ = static_cast<int8_t>(allowed[step > 0 ? (i + 1) % n : (i + n - 1) % n]);
        if (game == 2) WantSmb2();
        changed = true;
    }
    if (!changed || f.characterItems == 2) return std::nullopt; // a random pick is the level's alone
    // Kept as "playing as": this game's own Mario is each level's own Mario.
    const int8_t keep = pick_ == static_cast<int8_t>(CharacterAt(game, 0)) ? int8_t{-1} : pick_;
    if (keep == f.playingAs) return std::nullopt;
    return keep;
}

uint8_t CharacterPicker::Picked(const File& f, uint8_t game) {
    if (pick_ < 0) pick_ = First(f, game); // no intro yet (a file's first level)
    return static_cast<uint8_t>(Allowed(f, game, pick_));
}

uint8_t CharacterPicker::ForDetour(const File& f, uint8_t game, uint64_t frame) {
    if (f.characterItems == 2 && (!introSeen_ || frame - introFrame_ > kIntroJustShown)) pick_ = First(f, game); // its own roll
    return Picked(f, game);
}

uint8_t CharacterPicker::Smb2Selectable(const File& f) {
    uint8_t mask = 0;
    for (uint8_t c : PickableCharacters(f.unlocks, 2)) {
        const auto ch = static_cast<Character>(c);
        if (CharacterGame(ch) == 2) mask = static_cast<uint8_t>(mask | (1u << CharacterIndex(ch)));
    }
    return mask;
}

uint16_t StarmanTime(uint8_t tier, uint16_t normal) {
    if (tier == 0) return 0;
    const uint32_t t = static_cast<uint32_t>(normal) * std::min<uint8_t>(tier, kStarmanTiers) / 2;
    return static_cast<uint16_t>(std::max<uint32_t>(t, 1));
}

std::vector<bool> SlotAccess(const Unlocks& u, uint8_t game, AccessMode mode) {
    std::vector<bool> out;
    if (game >= kGameCount) return out;
    const auto levels = Levels(game);
    out.resize(levels.size(), false);
    for (size_t i = 0; i < levels.size(); ++i) {
        const bool world = levels[i].world < u.worlds[game].size() && u.worlds[game][levels[i].world];
        const bool level = i < u.levels[game].size() && u.levels[game][i];
        out[i] = mode == AccessMode::Worlds ? world : mode == AccessMode::Levels ? level : world && level;
    }
    return out;
}

std::vector<bool> WorldAccess(const Unlocks& u, uint8_t game, AccessMode mode) {
    std::vector<bool> out(WorldCount(game), false);
    const auto levels = Levels(game);
    const std::vector<bool> slots = SlotAccess(u, game, mode);
    for (size_t i = 0; i < slots.size(); ++i) {
        if (slots[i] && levels[i].world < out.size()) out[levels[i].world] = true;
    }
    return out;
}

GameItemOptions ItemOptionsFor(const Unlocks& u, uint8_t game) {
    GameItemOptions o;
    if (game >= kGameCount) return o;
    const uint8_t star = u.starman[game];
    switch (game) {
        case 0:
        case 1:
            o.powerUpCap = static_cast<int8_t>(u.powerUp[game]);
            o.starTime = static_cast<int16_t>(StarmanTime(star, 0x23));
            break;
        case 2:
            o.healthUpgrades = static_cast<int8_t>(u.extraHearts);
            o.starTime = static_cast<int16_t>(StarmanTime(star, 0x3F));
            break;
        case 3:
            o.powerUpCap = static_cast<int8_t>(u.powerUp[3]);
            o.suits = u.suits;
            o.starTime = static_cast<int16_t>(star >= 3 ? 0xE0 : StarmanTime(star, 0xE0));
            o.starSlow = star >= 3;
            for (uint16_t item : kSmb3Reusable) {
                if (std::find(u.inventory.begin(), u.inventory.end(), item) != u.inventory.end()) {
                    o.restock = static_cast<uint16_t>(o.restock | (1u << item));
                }
            }
            o.drawbridgesLowered = (u.smb3MapKeys >> static_cast<int>(Smb3MapKey::Drawbridges) & 1) != 0;
            break;
    }
    return o;
}

} // namespace Randomizer
