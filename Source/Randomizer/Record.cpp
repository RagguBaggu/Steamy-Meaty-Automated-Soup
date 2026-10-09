#include "Randomizer/Record.h"

#include <algorithm>

#include "Randomizer/Catalog.h"
#include "Randomizer/Checks.h"
#include "Randomizer/Rng.h"

namespace Randomizer {

namespace {

constexpr uint32_t Tag(const char (&s)[5]) {
    return static_cast<uint32_t>(static_cast<uint8_t>(s[0])) |
           (static_cast<uint32_t>(static_cast<uint8_t>(s[1])) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(s[2])) << 16) |
           (static_cast<uint32_t>(static_cast<uint8_t>(s[3])) << 24);
}
constexpr uint32_t kTagHeader = Tag("RHDR");
constexpr uint32_t kTagRecord = Tag("RREC");
constexpr uint32_t kTagChecked = Tag("CHKD");
constexpr uint8_t kCheckedLayout = 1;
constexpr uint32_t kTagClasses = Tag("SCOU");
constexpr uint8_t kClassesLayout = 1;
constexpr uint32_t kTagArchipelago = Tag("APST");
constexpr uint8_t kArchipelagoLayout = 3; // 2: access (1 reads as worlds); 3: the character items and the pick
constexpr uint32_t kTagArchipelagoItems = Tag("APIT");
constexpr uint8_t kArchipelagoItemsLayout = 1;
constexpr uint32_t kTagInventory = Tag("INVT");
constexpr uint8_t kInventoryLayout = 1;
constexpr uint16_t kInventoryMax = 9999;

// Record payload layout, version 1 (little-endian throughout):
//   u8 layout version (1), u8 game, u16 generatorVersion, u8 settingsVersion,
//   u64 seed, then four u16-counted arrays -- settings (bytes), levelMap
//   (u16), enemyMap (u16), characterMap (bytes) -- and profiles (u16-counted
//   bytes).
constexpr uint8_t kRecordLayout = 1;
// Layout 2 (2026-10-01): layout 1 then chestMap (u16-counted u16). Written
// only for a record with chests, so every other record stays as it was.
constexpr uint8_t kRecordLayoutChests = 2;

class Writer {
public:
    void U8(uint8_t v) { out.push_back(v); }
    void U16(uint16_t v) {
        U8(static_cast<uint8_t>(v));
        U8(static_cast<uint8_t>(v >> 8));
    }
    void U32(uint32_t v) {
        U16(static_cast<uint16_t>(v));
        U16(static_cast<uint16_t>(v >> 16));
    }
    void U64(uint64_t v) {
        U32(static_cast<uint32_t>(v));
        U32(static_cast<uint32_t>(v >> 32));
    }
    void Bytes(const std::vector<uint8_t>& v) {
        U16(static_cast<uint16_t>(v.size()));
        out.insert(out.end(), v.begin(), v.end());
    }
    void Words(const std::vector<uint16_t>& v) {
        U16(static_cast<uint16_t>(v.size()));
        for (uint16_t w : v) {
            U16(w);
        }
    }
    void String(const std::string& v) { Bytes(std::vector<uint8_t>(v.begin(), v.end())); }
    void Chunk(uint32_t tag, const std::vector<uint8_t>& payload) {
        U32(tag);
        U32(static_cast<uint32_t>(payload.size()));
        out.insert(out.end(), payload.begin(), payload.end());
    }
    std::vector<uint8_t> out;
};

class Reader {
public:
    Reader(const uint8_t* data, size_t size) : data_(data), size_(size) {}
    bool Ok() const { return ok_; }
    bool AtEnd() const { return pos_ >= size_; }
    uint8_t U8() {
        if (pos_ + 1 > size_) {
            ok_ = false;
            return 0;
        }
        return data_[pos_++];
    }
    uint16_t U16() {
        const uint16_t lo = U8();
        return static_cast<uint16_t>(lo | (U8() << 8));
    }
    uint32_t U32() {
        const uint32_t lo = U16();
        return lo | (static_cast<uint32_t>(U16()) << 16);
    }
    uint64_t U64() {
        const uint64_t lo = U32();
        return lo | (static_cast<uint64_t>(U32()) << 32);
    }
    std::vector<uint8_t> Bytes() {
        const size_t n = U16();
        if (!ok_ || pos_ + n > size_) {
            ok_ = false;
            return {};
        }
        std::vector<uint8_t> v(data_ + pos_, data_ + pos_ + n);
        pos_ += n;
        return v;
    }
    std::vector<uint16_t> Words() {
        const size_t n = U16();
        std::vector<uint16_t> v;
        for (size_t i = 0; i < n && ok_; ++i) {
            v.push_back(U16());
        }
        return v;
    }
    std::string String() {
        const std::vector<uint8_t> v = Bytes();
        return std::string(v.begin(), v.end());
    }

private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
    bool ok_ = true;
};

std::vector<uint8_t> SerializeRecord(const Record& r) {
    Writer w;
    w.U8(r.chestMap.empty() ? kRecordLayout : kRecordLayoutChests);
    w.U8(r.game);
    w.U16(r.generatorVersion);
    w.U8(r.settingsVersion);
    w.U64(r.seed);
    w.Bytes(r.settings);
    w.Words(r.levelMap);
    w.Words(r.enemyMap);
    w.Bytes(r.characterMap);
    w.Bytes(r.profiles);
    if (!r.chestMap.empty()) w.Words(r.chestMap);
    return w.out;
}

std::optional<Record> ParseRecord(const std::vector<uint8_t>& payload) {
    Reader rd(payload.data(), payload.size());
    const uint8_t layout = rd.U8();
    if (layout != kRecordLayout && layout != kRecordLayoutChests) {
        return std::nullopt;
    }
    Record r;
    r.game = rd.U8();
    r.generatorVersion = rd.U16();
    r.settingsVersion = rd.U8();
    r.seed = rd.U64();
    r.settings = rd.Bytes();
    r.levelMap = rd.Words();
    r.enemyMap = rd.Words();
    r.characterMap = rd.Bytes();
    r.profiles = rd.Bytes();
    if (layout == kRecordLayoutChests) r.chestMap = rd.Words();
    if (!rd.Ok() || r.game >= kGameCount) {
        return std::nullopt;
    }
    return r;
}

} // namespace

std::string Record::Code() const {
    SeedCode code;
    code.settingsVersion = settingsVersion;
    code.settings = settings;
    code.seed = seed;
    return FormatSeedCode(code);
}

std::string Record::Hash() const {
    // The tables and what produced them, not the file's slot: two players on
    // the same seed code and generator see the same hash.
    Record copy = *this;
    copy.profiles.clear();
    const std::vector<uint8_t> bytes = SerializeRecord(copy);
    uint64_t h = HashBytes(bytes.data(), bytes.size());
    static constexpr char kDigits[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    std::string text;
    for (int i = 0; i < 8; ++i) {
        text += kDigits[h & 0x1F];
        h >>= 5;
    }
    return text;
}

std::optional<GameSettings> Record::DecodedSettings() const {
    GameSettings s;
    if (!DecodeSettingsForGame(settingsVersion, settings, game, s)) {
        return std::nullopt;
    }
    return s;
}

const Record* Store::Find(int file, int game) const {
    if (file < 0 || file >= kFileCount || game < 0 || game >= kGameCount) {
        return nullptr;
    }
    const std::optional<Record>& r = records_[static_cast<size_t>(file)][static_cast<size_t>(game)];
    return r ? &*r : nullptr;
}

void Store::Put(int file, const Record& record) {
    if (file < 0 || file >= kFileCount || record.game >= kGameCount) {
        return;
    }
    records_[static_cast<size_t>(file)][record.game] = record;
    ClearChecks(file, record.game);
    dirty_ = true;
}

void Store::Erase(int file, int game) {
    ClearChecks(file, game); // an Archipelago-mode file has checks and no record
    if (!Find(file, game)) {
        return;
    }
    records_[static_cast<size_t>(file)][static_cast<size_t>(game)].reset();
    dirty_ = true;
}

const std::vector<uint32_t>& Store::Checked(int file) const {
    static const std::vector<uint32_t> none;
    return file >= 0 && file < kFileCount ? checked_[static_cast<size_t>(file)] : none;
}

bool Store::IsChecked(int file, uint32_t location) const {
    const std::vector<uint32_t>& c = Checked(file);
    return std::binary_search(c.begin(), c.end(), location);
}

bool Store::MarkChecked(int file, uint32_t location) {
    if (file < 0 || file >= kFileCount) {
        return false;
    }
    std::vector<uint32_t>& c = checked_[static_cast<size_t>(file)];
    const auto at = std::lower_bound(c.begin(), c.end(), location);
    if (at != c.end() && *at == location) {
        return false;
    }
    c.insert(at, location);
    dirty_ = true;
    return true;
}

void Store::ClearChecks(int file, int game) {
    if (file < 0 || file >= kFileCount) {
        return;
    }
    std::vector<uint32_t>& c = checked_[static_cast<size_t>(file)];
    const size_t before = c.size();
    std::erase_if(c, [game](uint32_t id) { return static_cast<int>(LocationGame(id)) == game; });
    dirty_ = dirty_ || c.size() != before;
    std::map<uint32_t, ItemClass>& classes = classes_[static_cast<size_t>(file)];
    const size_t classesBefore = classes.size();
    std::erase_if(classes, [game](const auto& kv) { return static_cast<int>(LocationGame(kv.first)) == game; });
    dirty_ = dirty_ || classes.size() != classesBefore;
}

ItemClass Store::LocationClass(int file, uint32_t location) const {
    if (file < 0 || file >= kFileCount) {
        return ItemClass::None;
    }
    const std::map<uint32_t, ItemClass>& classes = classes_[static_cast<size_t>(file)];
    const auto it = classes.find(location);
    return it == classes.end() ? ItemClass::None : it->second;
}

void Store::SetLocationClass(int file, uint32_t location, ItemClass itemClass) {
    if (file < 0 || file >= kFileCount || static_cast<int>(itemClass) >= kItemClassCount) {
        return;
    }
    std::map<uint32_t, ItemClass>& classes = classes_[static_cast<size_t>(file)];
    if (itemClass == ItemClass::None) {
        if (classes.erase(location) != 0) dirty_ = true;
        return;
    }
    auto [it, inserted] = classes.try_emplace(location, itemClass);
    if (inserted || it->second != itemClass) {
        it->second = itemClass;
        dirty_ = true;
    }
}

const std::map<uint32_t, ItemClass>& Store::LocationClasses(int file) const {
    static const std::map<uint32_t, ItemClass> none;
    return file >= 0 && file < kFileCount ? classes_[static_cast<size_t>(file)] : none;
}

void Store::Clear() {
    for (auto& file : records_) {
        for (auto& r : file) {
            r.reset();
        }
    }
    for (auto& u : unknown_) {
        u.clear();
    }
    for (auto& c : checked_) {
        c.clear();
    }
    for (auto& c : classes_) {
        c.clear();
    }
    for (auto& a : archipelago_) {
        a.reset();
    }
    for (auto& i : apItems_) {
        i.clear();
    }
    for (auto& a : apItemsApplied_) {
        a.clear();
    }
    for (auto& v : inventory_) {
        v.clear();
    }
    dirty_ = false;
}

uint16_t Store::PresenceMask() const {
    uint16_t mask = 0;
    for (int f = 0; f < kFileCount; ++f) {
        for (int g = 0; g < kGameCount; ++g) {
            if (Find(f, g)) {
                mask = static_cast<uint16_t>(mask | (1u << (f * 4 + g)));
            }
        }
    }
    return mask;
}

Character SlotCharacter(const Record& record, size_t slot, uint8_t contentGame) {
    if (slot < record.characterMap.size() && record.characterMap[slot] < kCharacterCount) {
        const Character c = static_cast<Character>(record.characterMap[slot]);
        if (CharacterGame(c) == contentGame) return c;
        // Another game's pick (every game's cast, R6.4) is the slot's guest
        // player (SlotGuest): under him, this game's version of him.
        return CharacterFor(contentGame, CharacterPersona(c));
    }
    Persona persona = Persona::Mario;
    if (const std::optional<GameSettings> settings = record.DecodedSettings();
        settings && settings->playAs != 0 && settings->playAs <= kCharacterCount) {
        persona = CharacterPersona(static_cast<Character>(settings->playAs - 1));
    }
    return CharacterFor(contentGame, persona);
}

std::vector<uint8_t> SlotCharacters(const Record& record) {
    const std::optional<GameSettings> settings = record.DecodedSettings();
    if (!settings || (!settings->randomCharacter && settings->playAs == 0)) {
        return {};
    }
    std::vector<uint8_t> slots(Levels(record.game).size());
    for (size_t i = 0; i < slots.size(); ++i) {
        slots[i] = CharacterIndex(SlotCharacter(record, i, record.game));
    }
    return slots;
}

std::optional<Character> SlotGuest(const Record& record, size_t slot, uint8_t contentGame) {
    if (slot < record.characterMap.size() && record.characterMap[slot] < kCharacterCount) {
        const auto c = static_cast<Character>(record.characterMap[slot]);
        if (CharacterGame(c) != contentGame) return c;
    }
    return std::nullopt;
}

std::vector<int8_t> SlotGuests(const Record& record) {
    std::vector<int8_t> out;
    for (size_t i = 0; i < record.characterMap.size(); ++i) {
        const std::optional<Character> c = SlotGuest(record, i, record.game);
        out.push_back(c ? static_cast<int8_t>(*c) : int8_t{-1});
    }
    bool any = false;
    for (int8_t c : out) any = any || c >= 0;
    return any ? out : std::vector<int8_t>{};
}

std::optional<Character> GuestPlayer(const Record& record, uint8_t hostGame) {
    const std::optional<GameSettings> settings = record.DecodedSettings();
    if (!settings || settings->playAs == 0 || settings->playAs > kCharacterCount) {
        return std::nullopt;
    }
    const auto c = static_cast<Character>(settings->playAs - 1);
    if (CharacterGame(c) == hostGame) return std::nullopt;
    return c;
}

namespace {

// Where `c`'s power-up byte lives on a file (Record::profiles): his own
// game's record, else the file's first record's guest part.
template <typename R>
std::pair<R*, size_t> ProfileSlot(R* const (&records)[kGameCount], Character c) {
    if (R* own = records[CharacterGame(c)]) {
        return {own, 1u + CharacterIndex(c)};
    }
    for (R* first : records) {
        if (first) return {first, 1u + CharactersOf(first->game).size() + static_cast<size_t>(c)};
    }
    return {nullptr, 0};
}

} // namespace

uint8_t Store::PowerUp(int file, Character c) const {
    if (file < 0 || file >= kFileCount) return 0;
    const Record* records[kGameCount];
    for (int g = 0; g < kGameCount; ++g) records[g] = Find(file, g);
    const auto [r, at] = ProfileSlot(records, c);
    return r && r->profiles.size() > at ? r->profiles[at] : 0;
}

bool Store::SetPowerUp(int file, Character c, uint8_t powerUp) {
    if (file < 0 || file >= kFileCount) return false;
    Record* records[kGameCount];
    for (int g = 0; g < kGameCount; ++g) records[g] = records_[file][g] ? &*records_[file][g] : nullptr;
    const auto [r, at] = ProfileSlot(records, c);
    if (!r) return false;
    std::vector<uint8_t>& profiles = r->profiles;
    if (profiles.size() <= at) profiles.resize(std::max(at + 1, 1u + CharactersOf(r->game).size()), 0);
    profiles[0] = 1; // layout
    if (profiles[at] != powerUp) {
        profiles[at] = powerUp;
        dirty_ = true;
    }
    return true;
}

uint8_t Store::MultiGames(int file) const {
    for (int g = 0; g < kGameCount; ++g) {
        if (const Record* r = Find(file, g)) {
            const uint8_t games = Randomizer::RunGames(r->settingsVersion, r->settings);
            if ((games & (games - 1)) != 0) return games; // two or more
        }
    }
    return 0;
}

const std::optional<ArchipelagoLink>& Store::Archipelago(int file) const {
    static const std::optional<ArchipelagoLink> none;
    return file >= 0 && file < kFileCount ? archipelago_[static_cast<size_t>(file)] : none;
}

void Store::SetArchipelago(int file, const ArchipelagoLink& link) {
    if (file < 0 || file >= kFileCount) {
        return;
    }
    std::optional<ArchipelagoLink>& current = archipelago_[static_cast<size_t>(file)];
    if (current != link) {
        current = link;
        dirty_ = true;
    }
}

const std::vector<uint32_t>& Store::ArchipelagoItems(int file) const {
    static const std::vector<uint32_t> none;
    return file >= 0 && file < kFileCount ? apItems_[static_cast<size_t>(file)] : none;
}

void Store::AddArchipelagoItem(int file, uint32_t item) {
    if (file < 0 || file >= kFileCount) {
        return;
    }
    std::vector<uint32_t>& items = apItems_[static_cast<size_t>(file)];
    items.push_back(item);
    apItemsApplied_[static_cast<size_t>(file)].push_back(false);
    if (std::optional<ArchipelagoLink>& link = archipelago_[static_cast<size_t>(file)]) {
        link->itemIndex = static_cast<uint32_t>(items.size());
    }
    dirty_ = true;
}

bool Store::ArchipelagoItemApplied(int file, size_t index) const {
    if (file < 0 || file >= kFileCount) return false;
    const std::vector<bool>& applied = apItemsApplied_[static_cast<size_t>(file)];
    return index < applied.size() && applied[index];
}

void Store::SetArchipelagoItemApplied(int file, size_t index) {
    if (file < 0 || file >= kFileCount) return;
    std::vector<bool>& applied = apItemsApplied_[static_cast<size_t>(file)];
    if (index < applied.size() && !applied[index]) {
        applied[index] = true;
        dirty_ = true;
    }
}

const std::map<uint16_t, uint16_t>& Store::Inventory(int file) const {
    static const std::map<uint16_t, uint16_t> none;
    return file >= 0 && file < kFileCount ? inventory_[static_cast<size_t>(file)] : none;
}

uint16_t Store::InventoryCount(int file, uint16_t kind) const {
    const std::map<uint16_t, uint16_t>& inv = Inventory(file);
    const auto it = inv.find(kind);
    return it == inv.end() ? 0 : it->second;
}

void Store::SetInventoryCount(int file, uint16_t kind, uint16_t count) {
    if (file < 0 || file >= kFileCount) {
        return;
    }
    std::map<uint16_t, uint16_t>& inv = inventory_[static_cast<size_t>(file)];
    count = std::min(count, kInventoryMax);
    if (InventoryCount(file, kind) == count) {
        return;
    }
    if (count == 0) {
        inv.erase(kind);
    } else {
        inv[kind] = count;
    }
    dirty_ = true;
}

void Store::AddInventory(int file, uint16_t kind, int delta) {
    const int count = std::clamp<int>(InventoryCount(file, kind) + delta, 0, kInventoryMax);
    SetInventoryCount(file, kind, static_cast<uint16_t>(count));
}

void Store::ClearFile(int file) {
    if (file < 0 || file >= kFileCount) {
        return;
    }
    const size_t f = static_cast<size_t>(file);
    dirty_ = dirty_ || !inventory_[f].empty();
    inventory_[f].clear();
    for (auto& r : records_[f]) {
        dirty_ = dirty_ || r.has_value();
        r.reset();
    }
    dirty_ = dirty_ || !unknown_[f].empty() || !checked_[f].empty() || !classes_[f].empty() || archipelago_[f].has_value() ||
             !apItems_[f].empty();
    unknown_[f].clear();
    checked_[f].clear();
    classes_[f].clear();
    archipelago_[f].reset();
    apItems_[f].clear();
    apItemsApplied_[f].clear();
}

uint16_t ArchipelagoStartsToAsk(const Store& store, const std::string& roomSeed) {
    uint16_t mask = 0;
    for (int f = 0; f < Store::kFileCount; ++f) {
        const std::optional<ArchipelagoLink>& link = store.Archipelago(f);
        const bool ours = link && (roomSeed.empty() || link->seed == roomSeed);
        for (int g = 0; g < kGameCount; ++g) {
            if (!ours || !store.Find(f, g)) {
                mask = static_cast<uint16_t>(mask | (1u << (f * 4 + g)));
            }
        }
    }
    return mask;
}

void Store::LoadFileTail(int file, const std::vector<uint8_t>& tail) {
    if (file < 0 || file >= kFileCount) {
        return;
    }
    for (auto& r : records_[static_cast<size_t>(file)]) {
        r.reset();
    }
    std::vector<Unknown>& unknown = unknown_[static_cast<size_t>(file)];
    unknown.clear();
    std::vector<uint32_t>& checked = checked_[static_cast<size_t>(file)];
    checked.clear();
    std::map<uint32_t, ItemClass>& classes = classes_[static_cast<size_t>(file)];
    classes.clear();
    std::optional<ArchipelagoLink>& archipelago = archipelago_[static_cast<size_t>(file)];
    archipelago.reset();
    std::vector<uint32_t>& apItems = apItems_[static_cast<size_t>(file)];
    apItems.clear();
    std::vector<bool>& apApplied = apItemsApplied_[static_cast<size_t>(file)];
    apApplied.clear();
    std::map<uint16_t, uint16_t>& inventory = inventory_[static_cast<size_t>(file)];
    inventory.clear();

    Reader rd(tail.data(), tail.size());
    while (!rd.AtEnd()) {
        const uint32_t tag = rd.U32();
        const uint32_t length = rd.U32();
        if (!rd.Ok()) {
            break;
        }
        std::vector<uint8_t> payload;
        for (uint32_t i = 0; i < length && rd.Ok(); ++i) {
            payload.push_back(rd.U8());
        }
        if (!rd.Ok()) {
            break; // truncated: keep what came before it
        }
        if (tag == kTagHeader) {
            continue; // rewritten on save
        }
        if (tag == kTagRecord) {
            if (std::optional<Record> r = ParseRecord(payload)) {
                records_[static_cast<size_t>(file)][r->game] = std::move(*r);
                continue;
            }
        }
        if (tag == kTagChecked && !payload.empty() && payload[0] == kCheckedLayout) {
            Reader cr(payload.data() + 1, payload.size() - 1);
            const uint32_t count = cr.U32();
            std::vector<uint32_t> ids;
            for (uint32_t i = 0; i < count && cr.Ok(); ++i) {
                ids.push_back(cr.U32());
            }
            if (cr.Ok()) {
                std::sort(ids.begin(), ids.end());
                ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
                checked = std::move(ids);
                continue;
            }
        }
        if (tag == kTagClasses && !payload.empty() && payload[0] == kClassesLayout) {
            Reader cr(payload.data() + 1, payload.size() - 1);
            const uint32_t count = cr.U32();
            std::map<uint32_t, ItemClass> read;
            for (uint32_t i = 0; i < count && cr.Ok(); ++i) {
                const uint32_t id = cr.U32();
                const uint8_t c = cr.U8();
                if (c != 0 && c < kItemClassCount) read[id] = static_cast<ItemClass>(c);
            }
            if (cr.Ok()) {
                classes = std::move(read);
                continue;
            }
        }
        if (tag == kTagArchipelago && !payload.empty() && payload[0] >= 1 && payload[0] <= kArchipelagoLayout) {
            Reader ar(payload.data() + 1, payload.size() - 1);
            ArchipelagoLink link;
            link.server = ar.String();
            link.slot = ar.String();
            link.seed = ar.String();
            link.itemIndex = ar.U32();
            if (payload[0] >= 2) link.access = ar.U8();
            if (payload[0] >= 3) {
                link.characterItems = ar.U8();
                link.playingAs = static_cast<int8_t>(ar.U8());
            }
            if (ar.Ok()) {
                archipelago = std::move(link);
                continue;
            }
        }
        if (tag == kTagArchipelagoItems && !payload.empty() && payload[0] == kArchipelagoItemsLayout) {
            Reader ir(payload.data() + 1, payload.size() - 1);
            const uint32_t count = ir.U32();
            std::vector<uint32_t> read;
            std::vector<bool> readApplied;
            for (uint32_t i = 0; i < count && ir.Ok(); ++i) {
                read.push_back(ir.U32());
                readApplied.push_back(ir.U8() != 0);
            }
            if (ir.Ok()) {
                apItems = std::move(read);
                apApplied = std::move(readApplied);
                continue;
            }
        }
        if (tag == kTagInventory && !payload.empty() && payload[0] == kInventoryLayout) {
            Reader vr(payload.data() + 1, payload.size() - 1);
            const uint16_t count = vr.U16();
            std::map<uint16_t, uint16_t> read;
            for (uint16_t i = 0; i < count && vr.Ok(); ++i) {
                const uint16_t kind = vr.U16();
                const uint16_t n = vr.U16();
                if (n != 0) read[kind] = std::min(n, kInventoryMax);
            }
            if (vr.Ok()) {
                inventory = std::move(read);
                continue;
            }
        }
        unknown.push_back({tag, std::move(payload)});
    }
}

std::vector<uint8_t> Store::SaveFileTail(int file) const {
    if (file < 0 || file >= kFileCount) {
        return {};
    }
    bool any = !unknown_[static_cast<size_t>(file)].empty() || !checked_[static_cast<size_t>(file)].empty() ||
               !classes_[static_cast<size_t>(file)].empty() || archipelago_[static_cast<size_t>(file)].has_value() ||
               !apItems_[static_cast<size_t>(file)].empty() || !inventory_[static_cast<size_t>(file)].empty();
    for (const auto& r : records_[static_cast<size_t>(file)]) {
        any = any || r.has_value();
    }
    if (!any) {
        return {};
    }
    Writer w;
    Writer header;
    header.U16(kFormatVersion);
    w.Chunk(kTagHeader, header.out);
    for (const auto& r : records_[static_cast<size_t>(file)]) {
        if (r) {
            w.Chunk(kTagRecord, SerializeRecord(*r));
        }
    }
    if (const std::vector<uint32_t>& checked = checked_[static_cast<size_t>(file)]; !checked.empty()) {
        Writer c;
        c.U8(kCheckedLayout);
        c.U32(static_cast<uint32_t>(checked.size()));
        for (uint32_t id : checked) {
            c.U32(id);
        }
        w.Chunk(kTagChecked, c.out);
    }
    if (const std::map<uint32_t, ItemClass>& classes = classes_[static_cast<size_t>(file)]; !classes.empty()) {
        Writer c;
        c.U8(kClassesLayout);
        c.U32(static_cast<uint32_t>(classes.size()));
        for (const auto& [id, itemClass] : classes) {
            c.U32(id);
            c.U8(static_cast<uint8_t>(itemClass));
        }
        w.Chunk(kTagClasses, c.out);
    }
    if (const std::optional<ArchipelagoLink>& link = archipelago_[static_cast<size_t>(file)]) {
        Writer a;
        a.U8(kArchipelagoLayout);
        a.String(link->server);
        a.String(link->slot);
        a.String(link->seed);
        a.U32(link->itemIndex);
        a.U8(link->access);
        a.U8(link->characterItems);
        a.U8(static_cast<uint8_t>(link->playingAs));
        w.Chunk(kTagArchipelago, a.out);
    }
    if (const std::vector<uint32_t>& items = apItems_[static_cast<size_t>(file)]; !items.empty()) {
        Writer it;
        it.U8(kArchipelagoItemsLayout);
        it.U32(static_cast<uint32_t>(items.size()));
        const std::vector<bool>& applied = apItemsApplied_[static_cast<size_t>(file)];
        for (size_t i = 0; i < items.size(); ++i) {
            it.U32(items[i]);
            it.U8(i < applied.size() && applied[i] ? 1 : 0);
        }
        w.Chunk(kTagArchipelagoItems, it.out);
    }
    if (const std::map<uint16_t, uint16_t>& inventory = inventory_[static_cast<size_t>(file)]; !inventory.empty()) {
        Writer v;
        v.U8(kInventoryLayout);
        v.U16(static_cast<uint16_t>(inventory.size()));
        for (const auto& [kind, n] : inventory) {
            v.U16(kind);
            v.U16(n);
        }
        w.Chunk(kTagInventory, v.out);
    }
    for (const Unknown& u : unknown_[static_cast<size_t>(file)]) {
        w.Chunk(u.tag, u.bytes);
    }
    return w.out;
}

} // namespace Randomizer
