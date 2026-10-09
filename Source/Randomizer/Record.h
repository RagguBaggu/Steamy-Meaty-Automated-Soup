#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <map>

#include "Randomizer/Characters.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Settings.h"

// A randomized game's save record, one per (save file, game), and the store
// that holds a save mode's sixteen of them (docs/RANDOMIZER_PLAN.md §3).
//
// Records are port state, never SRAM or WRAM: Games::SMAS::SaveData writes
// them into the Randomizer and Archipelago modes' EX files, after the
// 256-byte Enhanced Save block, as tagged chunks:
//
//   'RHDR' u32 length, u16 format version
//   'RREC' u32 length, one Record (below)             x0-4
//   'CHKD' u32 length, u8 layout, u32 count, count x u32 location IDs: the
//          file's checked locations (Randomizer/Checks.h), sorted
//   'SCOU' u32 length, u8 layout, u32 count, count x (u32 location ID, u8
//          ItemClass): what the file's Archipelago locations hold, as
//          shown (Randomizer/Checks.h), sorted by ID
//   'APST' u32 length, u8 layout, then u16-counted strings server, slot and
//          seed, u32 itemIndex and (layout 2) u8 access: the multiworld an
//          Archipelago-mode file belongs to (ArchipelagoLink)
//   'APIT' u32 length, u8 layout, u32 count, count x (u32 item ID, u8
//          applied): the items the server sent the file, in its order
//          (Randomizer/Items.h), each with whether a game has taken it
//   'INVT' u32 length, u8 layout, u16 count, count x (u16 kind, u16
//          count): the counted item box's inventory (Randomizer/Inventory.h),
//          sorted by kind, kinds with none left out -- the one chunk Normal
//          mode's EX files carry too
//   anything else: kept byte for byte and written back, so a file written by
//   a newer port survives an older one.
//
// A record is authoritative for its file: it holds the tables the generator
// produced, not just the seed, so a later port version whose generator
// shuffles differently never reshuffles a run in progress. Game code reads
// the record, never the Randomizer menu, so changing the menu later only
// affects files generated after the change.
namespace Randomizer {

struct Record {
    uint8_t game = 0;             // 0 SMB1, 1 SMBLL, 2 SMB2U, 3 SMB3
    uint16_t generatorVersion = 0;
    uint8_t settingsVersion = 0;
    std::vector<uint8_t> settings; // EncodeSettings's blob, as generated
    uint64_t seed = 0;

    // The generated tables. Empty means identity: nothing moved. Their
    // meaning is each game's catalogue (R2/R3/R4); version 1 generators
    // leave them empty.
    std::vector<uint16_t> levelMap;
    std::vector<uint16_t> enemyMap;
    std::vector<uint8_t> characterMap;
    // The Mario randomizer's character for each slot (a Character; plan §6),
    // one of its content's own game's. Empty: the settings' character
    // (GameSettings::playAs, or each game's Mario).
    //
    // `characterMap` is made with the record; `profiles` is not: it is the
    // power-up each of this game's characters carries between levels (plan
    // §6, "character profiles"), which play changes. Layout 1: a layout byte,
    // then one power-up byte per character in CharactersOf's order, in the
    // game's own numbering (SMB1/SMBLL $0756: 0 small, 1 big, 2 fire; SMB3
    // $0747's). Missing bytes are 0, small. After them, in the file's first
    // record only, one byte per Character (kCharacterCount): the power-up of
    // a character whose own game has no record in the file -- "always play
    // as" him in a run without his game (R6.4). Still layout 1: a reader
    // that knows only the first part never reaches the rest.
    std::vector<uint8_t> profiles;
    // SMB3, in a multi-game seed: what its Toad house chests hold for the
    // counted item box (docs/ITEM_BOX_PLAN.md) -- three a house, in
    // Smb3ToadHouses()'s order -- a Randomizer::InventoryKind of another
    // game's, or 0 for the chest's own item. Empty: every chest its own.
    std::vector<uint16_t> chestMap;

    // The seed code that reproduces this record on the same generator.
    std::string Code() const;
    // A short fingerprint of the generated tables, for two players to
    // compare: equal hashes mean equal games.
    std::string Hash() const;
    // The settings, decoded; nullopt if this build cannot read them.
    std::optional<GameSettings> DecodedSettings() const;

    bool operator==(const Record&) const = default;
};

// Who plays slot `slot` of `record`'s game, whose content (the level it
// holds, maybe another game's) is `contentGame`'s: the Mario randomizer's
// pick (characterMap), else the settings' character as `contentGame`'s
// version of him (GameSettings::playAs), else `contentGame`'s Mario.
Character SlotCharacter(const Record& record, size_t slot, uint8_t contentGame);
// Who plays each of `record`'s game's own slots (Randomizer::CharacterIndex),
// for the game's options; empty unless the Mario randomizer or "always play
// as" asks (then the game's own choice -- SMB2's select, The Lost Levels'
// title menu -- stands).
std::vector<uint8_t> SlotCharacters(const Record& record);
// "Always play as" (R6.4): in `hostGame`'s levels, the chosen character
// himself when he is another game's -- a guest player (Games/Guest/Player.h)
// -- else none (his own game plays him natively, SlotCharacter).
std::optional<Character> GuestPlayer(const Record& record, uint8_t hostGame);
// The Mario randomizer from every game's cast (GameSettings::anyCast, R6.4):
// slot `slot`'s pick when he is not `contentGame`'s -- the level's guest
// player, SlotCharacter his stand-in -- else none.
std::optional<Character> SlotGuest(const Record& record, size_t slot, uint8_t contentGame);
// Each of `record`'s game's own slots' guest (a Character, or -1), for the
// game's options; empty when there are none.
std::vector<int8_t> SlotGuests(const Record& record);

// The multiworld an Archipelago-mode file belongs to (docs/AP1_PLAN.md §4):
// set, with the run's records from slot_data, when the file is first started
// while the slot is connected, and from then on only that room's seed may
// sync with it. The checks it has made are the file's
// own ('CHKD'), and the ones the server has not confirmed are resent from
// there on connecting, so they need no list of their own.
struct ArchipelagoLink {
    std::string server; // as last connected (a re-hosted room moves port)
    std::string slot;
    std::string seed;   // the room's seed_name: what identifies the multiworld
    uint32_t itemIndex = 0; // ReceivedItems kept so far ('APIT's count): the next index wanted
    uint8_t access = 0;     // Randomizer::AccessMode, from slot_data (0 worlds, 1 levels, 2 both)
    // AP2 2c: the run's character items (0 none: each game's cast, as dealt;
    // 1 the characters are items, picked at a level's intro; 2 and the pick
    // is a random received one), and the file's "playing as" -- a
    // Randomizer::Character, or -1 for each level's own Mario.
    uint8_t characterItems = 0;
    int8_t playingAs = -1;

    bool operator==(const ArchipelagoLink&) const = default;
};

class Store {
public:
    static constexpr int kFileCount = 4;
    static constexpr uint16_t kFormatVersion = 1;

    const Record* Find(int file, int game) const;
    // A new record starts a new run: Put drops that game's checks too, as
    // Erase does (with or without a record).
    void Put(int file, const Record& record);
    void Erase(int file, int game);
    void Clear();

    // The file's checked locations (Randomizer/Checks.h), sorted. A check
    // belongs to the file, not to a record: Archipelago-mode files check
    // locations with no record at all.
    const std::vector<uint32_t>& Checked(int file) const;
    bool IsChecked(int file, uint32_t location) const;
    // True if it was new (and so the store is now dirty).
    bool MarkChecked(int file, uint32_t location);
    // Drops every check of `game` from the file (and its item classes).
    void ClearChecks(int file, int game);

    // What each location holds, as shown until it is checked (ItemClass;
    // the Archipelago client sets them when it scouts). None erases.
    ItemClass LocationClass(int file, uint32_t location) const;
    void SetLocationClass(int file, uint32_t location, ItemClass itemClass);
    const std::map<uint32_t, ItemClass>& LocationClasses(int file) const;

    // Bit file * 4 + game set for every record present -- the shell's chunk
    // index, which is what Games::SMAS::Boot::Options takes.
    uint16_t PresenceMask() const;

    // Character `c`'s power-up (Record::profiles) in his game's record on
    // `file` -- or, when the file has none for his game, in its first
    // record's guest part -- 0, small, when it has none. Setting it is a
    // change to the file (the store is dirty); false when the file has no
    // record at all.
    uint8_t PowerUp(int file, Character c) const;
    bool SetPowerUp(int file, Character c, uint8_t powerUp);

    // The games of the file's multi-game seed (bit n: game n): records
    // generated together as one run of two or more games (settings version
    // 3). 0 if it has none. Its other games may each have a single-game seed
    // (a run of one, or a record from before runs).
    uint8_t MultiGames(int file) const;

    // The file's Archipelago multiworld ('APST'), if it has been tied to one.
    const std::optional<ArchipelagoLink>& Archipelago(int file) const;
    void SetArchipelago(int file, const ArchipelagoLink& link);
    // The items the server sent the file ('APIT'), in the server's order:
    // index n is ReceivedItems index n. AddArchipelagoItem appends one (and
    // moves the link's itemIndex on). The unlocks are counted from the whole
    // list; what an item does once -- a 1-up, a tier granted, an SMB3
    // inventory item -- its game does at a clean point, which marks it
    // applied. Games apply out of each other's order: SMB2's 1-up can wait
    // for SMB2 while SMB3 takes a P-wing received after it.
    const std::vector<uint32_t>& ArchipelagoItems(int file) const;
    void AddArchipelagoItem(int file, uint32_t item);
    bool ArchipelagoItemApplied(int file, size_t index) const;
    void SetArchipelagoItemApplied(int file, size_t index);
    // The counted item box's inventory (Randomizer/Inventory.h, the
    // enhancement): how many of each kind the file holds. A count of 0
    // removes the kind; AddInventory clamps at 0 and 9999.
    const std::map<uint16_t, uint16_t>& Inventory(int file) const;
    uint16_t InventoryCount(int file, uint16_t kind) const;
    void SetInventoryCount(int file, uint16_t kind, uint16_t count);
    void AddInventory(int file, uint16_t kind, int delta);
    // Everything the store keeps for `file` -- records, checks, item classes,
    // its multiworld, its inventory and any chunk it does not know -- gone,
    // as for a file started over.
    void ClearFile(int file);

    bool Dirty() const { return dirty_; }
    void ClearDirty() { dirty_ = false; }

    // One file's chunks, as stored after its EX block. Load replaces that
    // file's records; an unreadable chunk is kept as unknown, not dropped.
    void LoadFileTail(int file, const std::vector<uint8_t>& tail);
    std::vector<uint8_t> SaveFileTail(int file) const;

private:
    struct Unknown {
        uint32_t tag;
        std::vector<uint8_t> bytes;
    };
    std::array<std::array<std::optional<Record>, kGameCount>, kFileCount> records_{};
    std::array<std::vector<Unknown>, kFileCount> unknown_{};
    std::array<std::vector<uint32_t>, kFileCount> checked_{};
    std::array<std::map<uint32_t, ItemClass>, kFileCount> classes_{};
    std::array<std::optional<ArchipelagoLink>, kFileCount> archipelago_{};
    std::array<std::vector<uint32_t>, kFileCount> apItems_{};
    std::array<std::vector<bool>, kFileCount> apItemsApplied_{};
    std::array<std::map<uint16_t, uint16_t>, kFileCount> inventory_{};
    bool dirty_ = false;
};

// Archipelago mode: which chunks (bit file * 4 + game, as
// Games::SMAS::Boot::Options) cannot simply start, so the app is asked first
// (UI/SaveModes.h). A chunk starts by itself only when its file belongs to a
// multiworld, that multiworld is the connected room's (`roomSeed`) or none is
// connected (offline play), and the file has a record for the game (the game
// is in the run). Everything else asks: a file of another multiworld, a file
// not yet tied to one (connecting ties it and writes its records), a game
// outside the run.
uint16_t ArchipelagoStartsToAsk(const Store& store, const std::string& roomSeed);

} // namespace Randomizer
