#include "Packs/SmbArea.h"

#include <algorithm>
#include <cstdio>

namespace Packs {

namespace {

std::string Hex2(unsigned v) {
    char s[8];
    std::snprintf(s, sizeof s, "$%02X", v & 0xFF);
    return s;
}

// Row 0-$B, type 0: a single block, picked by the size field (SMB1's
// handlers $16-$21 and the row-$D aliases at $C-$F; The Lost Levels'
// $18-$27, named by the tile each writes and the reward that tile folds to
// in DATA_0DBD33).
const char* const kSmb1Blocks[16] = {
    "? block (power-up)",  "? block (coin)",         "Invisible coin block", "Invisible 1-up block",
    "Brick (power-up)",    "Brick (vine)",           "Brick (star)",         "Brick (10 coins)",
    "Brick (1-up)",        "Sideways pipe (enterable)", "Firebar block",     "Springboard",
    "J-pipe",              "Flagpole",               "Axe",                  "Axe chain",
};
const char* const kSmbllBlocks[16] = {
    "? block (power-up)",       "? block (poison mushroom)", "? block (coin)",     "Invisible coin block",
    "Invisible 1-up block",     "Invisible poison mushroom block", "Invisible power-up block", "Brick (power-up)",
    "Brick (poison mushroom)",  "Brick (vine)",              "Brick (star)",       "Brick (10 coins)",
    "Brick (1-up)",             "Sideways pipe (enterable)", "Firebar block",      "Springboard",
};
// Row $C: handlers 8 + type.
const char* const kRowC[8] = {
    "Hole", "Pulley rope", "Bridge (row 7)", "Bridge (row 8)", "Bridge (row 10)", "Water or lava", "Row of coin ? blocks (row 3)",
    "Row of coin ? blocks (row 7)",
};
// Row $D, byte 1's bit 6 set: the fixed objects, base + (byte 1 & $3F)
// (SMB1 $22-$2E, The Lost Levels $28-$36: the same twelve, then wind).
const char* const kRowD[12] = {
    "J-pipe",       "Flagpole",           "Axe",                            "Axe chain",
    "Bowser's bridge", "Warp zone (scroll stop)", "Scroll stop",            "Scroll stop",
    "Flying Cheep-Cheep generator", "Cheep-Cheep or Bullet Bill generator", "Generators off", "Area loop",
};
// The SMAS alternate objects (row $F; CODE_048E15 / CODE_0E88C0) the
// research found doing something, by word index; the rest are no-ops.
const char* AlternateName(Game game, uint8_t index) {
    switch (index) {
        case 0: return "Full column";
        case 9: return "Erase";
        case 16: return "Castle";
        case 24: return "Staircase";
        case 32: return "J-pipe";
        default: break;
    }
    if (game == Game::Smbll) {
        switch (index) {
            case 11:
            case 12: return "Block";
            case 17:
            case 18:
            case 19: return "Tile";
            case 48:
            case 56: return "Pipe with a sprite";
            default: break;
        }
    }
    return nullptr;
}

const char* const kSprites[64] = {
    "Green Koopa",                "Red Koopa",
    "Buzzy Beetle",               "Red Koopa",
    "Green Koopa (stationary)",   "Hammer Bro",
    "Goomba",                     "Blooper",
    "Bullet Bill",                "Yellow Parakoopa (stationary)",
    "Green Cheep-Cheep (swimming)", "Red Cheep-Cheep (swimming)",
    "Podoboo",                    "Piranha Plant",
    "Green Parakoopa (bouncing)", "Red Parakoopa (vertical)",
    "Green Parakoopa (horizontal)", "Lakitu",
    "Spiny",                      "(unknown enemy)",
    "Flying Cheep-Cheep generator", "Bowser fire generator",
    "Fireworks generator",        "Bullet Bill generator",
    "Generators off",             "(unused)",
    "(unused)",                   "Firebar (slow, clockwise)",
    "Firebar (fast, clockwise)",  "Firebar (slow, anticlockwise)",
    "Firebar (fast, anticlockwise)", "Firebar (long, clockwise)",
    "Firebar (stationary)",       "Firebar (stationary)",
    "Firebar (stationary)",       "(unused)",
    "Pulley platforms",           "Platform (moving vertically)",
    "Platform (rising, wrapping)", "Platform (falling, wrapping)",
    "Platform (moving horizontally)", "Platform (falls when stood on)",
    "Platform (moves right when stood on)", "Lift (rising)",
    "Lift (falling)",             "Bowser",
    "Power-up",                   "Vine",
    "Flagpole",                   "Goal",
    "Springboard",                "Bullet Bill launcher",
    "Warp zone",                  "Peach and Toad",
    "(unused)",                   "Two Goombas (row 11)",
    "Three Goombas (row 11)",     "Two Goombas (row 7)",
    "Three Goombas (row 7)",      "Two Koopas (row 11)",
    "Three Koopas (row 11)",      "Two Koopas (row 7)",
    "Three Koopas (row 7)",       "(unused)",
};

} // namespace

void SmbObject::SetPageFlag(bool on) {
    uint8_t& last = b[Size() - 1];
    last = static_cast<uint8_t>(on ? (last | 0x80) : (last & 0x7F));
}

void SmbAreaData::Place() {
    uint16_t page = 0, offset = 0;
    for (SmbObject& o : objects) {
        bool moved = false;
        if (o.PageFlag()) {
            ++page;
            moved = true;
        }
        if (o.IsPageSkip() && !moved) page = o.SkipTo();
        o.page = page;
        o.offset = offset;
        offset = static_cast<uint16_t>(offset + o.Size());
    }
    // The sprite list's guard ($073B) is reset as an entry is stepped past
    // (CODE_03C5FF), except after a page jump: CODE_03C51F steps past the
    // jump itself and parses the next entry at once, so that entry's page
    // flag is swallowed -- and a jump straight after a jump is no jump.
    page = 0;
    offset = 0;
    bool guard = false;
    for (SmbSprite& s : sprites) {
        if (s.PageFlag() && !guard) {
            ++page;
            guard = true;
        }
        const bool jumps = s.IsPageJump() && !guard;
        if (jumps) page = s.JumpTo();
        s.page = page;
        s.offset = offset;
        offset = static_cast<uint16_t>(offset + s.Size());
        guard = jumps;
    }
}

void SmbAreaData::Repage() {
    // Objects: the skips dropped, the rest in column order, the page bits
    // written for the pages they are on.
    std::vector<SmbObject> placed;
    for (const SmbObject& o : objects) {
        if (!o.IsPageSkip()) placed.push_back(o);
    }
    std::stable_sort(placed.begin(), placed.end(), [](const SmbObject& a, const SmbObject& b) { return a.X() < b.X(); });
    objects.clear();
    uint16_t page = 0;
    for (SmbObject o : placed) {
        const uint16_t want = std::min<uint16_t>(o.page, 31);
        if (want > page + 1) {
            SmbObject skip;
            skip.b[0] = 0x0D;                             // column 0, row $D
            skip.b[1] = static_cast<uint8_t>(want & 0x1F); // bit 6 clear: a skip to that page
            objects.push_back(skip);
            page = want;
        }
        o.SetPageFlag(want == page + 1);
        page = want;
        objects.push_back(o);
    }
    // Sprites the same, with page jumps; the entry after a jump has its flag
    // swallowed, and is written without one.
    std::vector<SmbSprite> entries;
    for (const SmbSprite& s : sprites) {
        if (!s.IsPageJump()) entries.push_back(s);
    }
    std::stable_sort(entries.begin(), entries.end(), [](const SmbSprite& a, const SmbSprite& b) { return a.X() < b.X(); });
    sprites.clear();
    page = 0;
    for (SmbSprite s : entries) {
        const uint16_t want = std::min<uint16_t>(s.page, 31);
        if (want > page + 1) {
            SmbSprite jump;
            jump.b[0] = 0x0F; // column 0, row $F
            jump.b[1] = static_cast<uint8_t>(want & 0x3F);
            sprites.push_back(jump);
            page = want;
        }
        s.SetPageFlag(want == page + 1);
        page = want;
        sprites.push_back(s);
    }
    Place();
}

bool SmbAreaData::HasAreaLoop() const {
    for (const SmbObject& o : objects) {
        if (o.Row() == 0x0D && (o.b[1] & 0x40) && (o.b[1] & 0x3F) == 0x0B) return true;
    }
    return false;
}

std::vector<uint8_t> SmbAreaData::ObjectBytes() const {
    std::vector<uint8_t> out(header.bytes.begin(), header.bytes.end());
    for (const SmbObject& o : objects) out.insert(out.end(), o.b.begin(), o.b.begin() + o.Size());
    out.push_back(0xFD);
    return out;
}

std::vector<uint8_t> SmbAreaData::SpriteBytes() const {
    std::vector<uint8_t> out;
    for (const SmbSprite& s : sprites) out.insert(out.end(), s.b.begin(), s.b.begin() + s.Size());
    out.push_back(0xFF);
    return out;
}

std::vector<int> SmbStartScreens(const SmbAreaData& data) {
    std::vector<int> screens{0};
    for (const SmbObject& o : data.objects) {
        if (!o.IsPageSkip() && o.page != screens.back()) screens.push_back(o.page);
    }
    std::sort(screens.begin(), screens.end());
    screens.erase(std::unique(screens.begin(), screens.end()), screens.end());
    return screens;
}

int SmbStartScreenAtOrBefore(const std::vector<int>& screens, int screen) {
    int best = 0;
    for (const int s : screens) {
        if (s <= screen) best = std::max(best, s);
    }
    return best;
}

std::optional<SmbAreaData> DecodeSmbArea(const SmbArea& area, std::string& why) {
    SmbAreaData d;
    const std::vector<uint8_t>& o = area.objects;
    if (o.size() < 3) {
        why = "the object stream is shorter than its header and $FD";
        return std::nullopt;
    }
    d.header.bytes = {o[0], o[1]};
    size_t k = 2;
    for (;;) {
        if (k >= o.size()) {
            why = "the object stream has no $FD";
            return std::nullopt;
        }
        if (o[k] == 0xFD) break;
        SmbObject object;
        object.b[0] = o[k];
        if (k + object.Size() > o.size()) {
            why = "the object stream ends inside an object";
            return std::nullopt;
        }
        for (uint8_t i = 1; i < object.Size(); ++i) object.b[i] = o[k + i];
        d.objects.push_back(object);
        k += object.Size();
    }
    if (k + 1 != o.size()) {
        why = std::to_string(o.size() - k - 1) + " byte(s) after the object stream's $FD";
        return std::nullopt;
    }
    const std::vector<uint8_t>& s = area.sprites;
    k = 0;
    for (;;) {
        if (k >= s.size()) {
            why = "the sprite list has no $FF";
            return std::nullopt;
        }
        if (s[k] == 0xFF) break;
        SmbSprite sprite;
        sprite.b[0] = s[k];
        if (k + sprite.Size() > s.size()) {
            why = "the sprite list ends inside an entry";
            return std::nullopt;
        }
        for (uint8_t i = 1; i < sprite.Size(); ++i) sprite.b[i] = s[k + i];
        d.sprites.push_back(sprite);
        k += sprite.Size();
    }
    if (k + 1 != s.size()) {
        why = std::to_string(s.size() - k - 1) + " byte(s) after the sprite list's $FF";
        return std::nullopt;
    }
    d.Place();
    return d;
}

SmbObjectInfo DescribeSmbObject(Game game, const SmbObject& o) {
    using Extent = SmbObjectInfo::Extent;
    const bool lost = game == Game::Smbll;
    const uint8_t row = o.Row();
    if (row <= 0x0B) {
        const uint8_t t = o.Type(), s = o.Length();
        switch (t) {
            case 0: return {(lost ? kSmbllBlocks : kSmb1Blocks)[s]};
            case 1: return {"Platform (by area style)", Extent::Width, static_cast<uint8_t>(s + 1)};
            case 2: return {"Row of bricks", Extent::Width, static_cast<uint8_t>(s + 1)};
            case 3: return {"Row of stone blocks", Extent::Width, static_cast<uint8_t>(s + 1)};
            case 4: return {"Row of coins", Extent::Width, static_cast<uint8_t>(s + 1)};
            case 5: return {"Column of bricks", Extent::Height, static_cast<uint8_t>(s + 1)};
            case 6: return {"Column of stone blocks", Extent::Height, static_cast<uint8_t>(s + 1)};
            default:
                return {(s & 0x08) ? "Pipe (enterable)" : "Pipe", Extent::Height, static_cast<uint8_t>((s & 0x07) + 1)};
        }
    }
    if (row == 0x0C) return {kRowC[o.Type()], Extent::Width, static_cast<uint8_t>(o.Length() + 1)};
    if (row == 0x0D) {
        if (o.IsPageSkip()) return {"Page skip to " + std::to_string(o.SkipTo())};
        const uint8_t v = o.b[1] & 0x3F;
        if (v < 12) return {kRowD[v]};
        if (lost && v == 12) return {"Wind on"};
        if (lost && v == 13) return {"Wind off"};
        if (v == (lost ? 14 : 12)) return {"Scenery change"};
        return {"(nothing: " + Hex2(o.b[1]) + ")"};
    }
    if (row == 0x0E) {
        if (o.b[1] & 0x40) return {"Foreground scenery " + std::to_string(o.b[1] & 0x07)};
        return {"Terrain " + std::to_string(o.b[1] & 0x0F) + ", background scenery " + std::to_string((o.b[1] >> 4) & 0x03)};
    }
    const uint8_t index = o.AlternateIndex();
    if (index & 1) return {"(alternate object " + Hex2(index) + ": odd)"};
    const char* name = AlternateName(game, static_cast<uint8_t>(index >> 1));
    std::string label = name ? std::string(name) : "(alternate object " + Hex2(index) + ")";
    // (Its size field means something different to each.)
    return {label + " (row " + std::to_string(o.b[1] >> 4) + ", size " + std::to_string(o.b[1] & 0x0F) + ")"};
}

SmbDecodeForecast SmbForecastDecode(Game game, const SmbAreaData& area) {
    auto width = [&](const SmbObject& o) {
        if (o.Row() <= 0x0B) {
            const SmbObjectInfo info = DescribeSmbObject(game, o);
            if (o.Type() == 7) return 2;
            if (info.extent == SmbObjectInfo::Extent::Width) return static_cast<int>(info.length);
        } else if (o.Row() == 0x0C) {
            return o.Length() + 1;
        }
        return 1;
    };
    SmbDecodeForecast out;
    std::vector<size_t> stream; // the objects, skips aside, in stream order
    int last = 0;
    for (size_t i = 0; i < area.objects.size(); ++i) {
        if (area.objects[i].IsPageSkip()) continue;
        stream.push_back(i);
        last = std::max(last, area.objects[i].X() + width(area.objects[i]));
    }
    std::vector<int> slotsFreeAt; // the column each busy slot frees at
    size_t head = 0;
    for (int x = 0; x <= last + 16; ++x) {
        std::erase_if(slotsFreeAt, [x](int freeAt) { return freeAt <= x; });
        while (head < stream.size()) {
            const SmbObject& o = area.objects[stream[head]];
            if (o.page < x / 16) { // its page has passed: skipped
                out.dropped.push_back(static_cast<int>(stream[head]));
                ++head;
                continue;
            }
            if (o.X() != x) break; // not yet (or missed: it waits for its page to pass)
            if (static_cast<int>(slotsFreeAt.size()) >= kSmbObjectSlots) break; // no slot: it holds the stream back
            slotsFreeAt.push_back(x + width(o));
            ++head;
        }
        out.busy.push_back(static_cast<int>(slotsFreeAt.size()));
    }
    return out;
}

std::vector<SmbObjectKind> SmbObjectPalette(Game game) {
    const bool lost = game == Game::Smbll;
    std::vector<SmbObjectKind> out;
    auto add = [&](const char* group, uint8_t b0, uint8_t b1, uint8_t b2 = 0) {
        SmbObject o;
        o.b = {b0, b1, b2};
        out.push_back({group, DescribeSmbObject(game, o).name, o});
    };
    // Blocks: type 0, its size the kind (SMB1's 12, The Lost Levels' 16; SMB1's
    // $C-$F are only the row-$D objects again).
    for (uint8_t s = 0; s < (lost ? 16 : 12); ++s) add("Blocks", 0x08, s);
    add("Rows and columns", 0x08, 0x12); // (a size 3: three metatiles)
    add("Rows and columns", 0x08, 0x22);
    add("Rows and columns", 0x08, 0x32);
    add("Rows and columns", 0x08, 0x42);
    add("Rows and columns", 0x08, 0x52);
    add("Rows and columns", 0x08, 0x62);
    add("Pipes", 0x08, 0x72);
    add("Pipes", 0x08, 0x7A);
    for (uint8_t t = 0; t < 8; ++t) add("Holes, bridges and coin rows", 0x0C, static_cast<uint8_t>((t << 4) | 2));
    for (uint8_t v = 0; v < (lost ? 14 : 12); ++v) add("Fixed objects", 0x0D, static_cast<uint8_t>(0x40 | v));
    add("Scenery and terrain", 0x0E, 0x40); // foreground scenery 0
    add("Scenery and terrain", 0x0E, 0x01); // terrain 1, background scenery 0
    // The SMAS alternate objects that do something.
    for (uint8_t index = 0; index < (lost ? 64 : 48); ++index) {
        SmbObject probe;
        probe.b = {0x0F, 0x80, static_cast<uint8_t>(index * 2)};
        if (DescribeSmbObject(game, probe).name.rfind("(alternate", 0) == 0) continue; // a no-op
        add("SMAS alternate objects", 0x0F, 0x80, static_cast<uint8_t>(index * 2));
    }
    return out;
}

std::vector<SmbSpriteKind> SmbSpritePalette(Game game) {
    std::vector<SmbSpriteKind> out;
    for (uint8_t id = 0; id < 0x3F; ++id) {
        const std::string name = SmbSpriteName(game, id);
        if (name.front() == '(') continue; // unused
        const char* group = id < 0x14 || id == 0x2D ? "Enemies"
                            : id < 0x19 ? "Generators"
                            : id < 0x2D ? "Firebars and platforms"
                            : id < 0x37 ? "Things"
                                        : "Groups";
        SmbSprite s;
        s.b = {0x0B, id, 0};
        out.push_back({group, name, s});
    }
    SmbSprite change;
    change.b = {0x0E, 0x42, 0x00}; // to area $42, world 1, page 0
    out.push_back({"Commands", "Area change", change});
    return out;
}

void SmbPlace(SmbObject& o, int x, int row) {
    const uint8_t column = static_cast<uint8_t>(x & 0x0F);
    o.page = static_cast<uint16_t>(std::clamp(x >> 4, 0, 31));
    const uint8_t r = o.Row();
    if (r <= 0x0B) {
        o.b[0] = static_cast<uint8_t>((column << 4) | std::clamp(row, 0, 11));
    } else if (r == 0x0F) {
        o.b[0] = static_cast<uint8_t>((column << 4) | 0x0F);
        o.b[1] = static_cast<uint8_t>((std::clamp(row, 0, 15) << 4) | (o.b[1] & 0x0F));
    } else {
        o.b[0] = static_cast<uint8_t>((column << 4) | r);
    }
}

void SmbPlace(SmbSprite& s, int x, int row) {
    const uint8_t column = static_cast<uint8_t>(x & 0x0F);
    s.page = static_cast<uint16_t>(std::clamp(x >> 4, 0, 31));
    const uint8_t r = s.Row();
    s.b[0] = static_cast<uint8_t>((column << 4) | (s.IsAreaChange() || s.IsPageJump() ? r : std::clamp(row, 0, 13)));
}

void SmbSetLength(SmbObject& o, int length) {
    const uint8_t r = o.Row();
    if (r <= 0x0B) {
        const uint8_t t = o.Type();
        if (t == 0) return;
        if (t == 7) {
            o.b[1] = static_cast<uint8_t>((o.b[1] & 0xF8) | (std::clamp(length, 1, 8) - 1));
            return;
        }
    } else if (r != 0x0C) {
        return;
    }
    o.b[1] = static_cast<uint8_t>((o.b[1] & 0xF0) | (std::clamp(length, 1, 16) - 1));
}

std::string SmbSpriteName(Game game, uint8_t id) {
    if (game == Game::Smbll && id == 0x04) return "Red Piranha Plant (upside down)";
    return kSprites[id & 0x3F];
}

std::string DescribeSmbSprite(Game game, const SmbSprite& s) {
    if (s.IsPageJump()) return "Page jump to " + std::to_string(s.JumpTo());
    if (s.IsAreaChange()) {
        return "Area change to " + Hex2(s.AreaByte() & 0x7F) + " (world " + std::to_string(s.AreaWorld() + 1) + ", page " +
               std::to_string(s.AreaPage()) + ")";
    }
    std::string name = SmbSpriteName(game, s.Id());
    if (s.HardOnly()) name += game == Game::Smbll ? " (hard mode only)" : " (second quest only)";
    return name;
}

} // namespace Packs
