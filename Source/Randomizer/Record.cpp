#include "Randomizer/Record.h"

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

// Record payload layout, version 1 (little-endian throughout):
//   u8 layout version (1), u8 game, u16 generatorVersion, u8 settingsVersion,
//   u64 seed, then four u16-counted arrays -- settings (bytes), levelMap
//   (u16), enemyMap (u16), characterMap (bytes) -- and profiles (u16-counted
//   bytes).
constexpr uint8_t kRecordLayout = 1;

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

private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
    bool ok_ = true;
};

std::vector<uint8_t> SerializeRecord(const Record& r) {
    Writer w;
    w.U8(kRecordLayout);
    w.U8(r.game);
    w.U16(r.generatorVersion);
    w.U8(r.settingsVersion);
    w.U64(r.seed);
    w.Bytes(r.settings);
    w.Words(r.levelMap);
    w.Words(r.enemyMap);
    w.Bytes(r.characterMap);
    w.Bytes(r.profiles);
    return w.out;
}

std::optional<Record> ParseRecord(const std::vector<uint8_t>& payload) {
    Reader rd(payload.data(), payload.size());
    if (rd.U8() != kRecordLayout) {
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
    if (!DecodeSettings(settingsVersion, settings, s)) {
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
    dirty_ = true;
}

void Store::Erase(int file, int game) {
    if (!Find(file, game)) {
        return;
    }
    records_[static_cast<size_t>(file)][static_cast<size_t>(game)].reset();
    dirty_ = true;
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

void Store::LoadFileTail(int file, const std::vector<uint8_t>& tail) {
    if (file < 0 || file >= kFileCount) {
        return;
    }
    for (auto& r : records_[static_cast<size_t>(file)]) {
        r.reset();
    }
    std::vector<Unknown>& unknown = unknown_[static_cast<size_t>(file)];
    unknown.clear();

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
        unknown.push_back({tag, std::move(payload)});
    }
}

std::vector<uint8_t> Store::SaveFileTail(int file) const {
    if (file < 0 || file >= kFileCount) {
        return {};
    }
    bool any = !unknown_[static_cast<size_t>(file)].empty();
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
    for (const Unknown& u : unknown_[static_cast<size_t>(file)]) {
        w.Chunk(u.tag, u.bytes);
    }
    return w.out;
}

} // namespace Randomizer
