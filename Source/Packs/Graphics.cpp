#include "Packs/Graphics.h"

#include <array>
#include <cstdio>
#include <string_view>

#include "Assets/AssetManifest.h"
#include "Core/Bus.h"

namespace Packs {

namespace {

bool Has(std::string_view name, std::string_view part) {
    return name.find(part) != std::string_view::npos;
}

void AddEntry(std::vector<GfxRegion>& out, std::string_view name, GfxKind kind) {
    if (const Assets::Entry* e = Assets::FindEntry(name)) out.push_back({e->name, e->snesStart, e->size, kind});
}

// SMB1 (smbll false) or The Lost Levels' regions.
std::vector<GfxRegion> SmbRegions(bool smbll) {
    std::vector<GfxRegion> out;
    for (const Assets::Entry& e : Assets::Manifest()) {
        const std::string_view name = e.name;
        const bool smb1Gfx = name.rfind("SMB1_GFX_", 0) == 0, smbllGfx = name.rfind("SMBLL_GFX_", 0) == 0;
        if (!smb1Gfx && !smbllGfx) continue;
        // Not the ending's. (The player's and the sprites' are since the remap
        // view's sprite sheet: DMAed raw from ROM like the backgrounds.)
        if (Has(name, "_Ending")) continue;
        // The other game's own blobs (SMB1_GFX_FG_SMBLL_GlobalTiles is The
        // Lost Levels'); the shared ones are either's.
        if (smbll ? Has(name, "_SMB1_") : (smbllGfx || Has(name, "_SMBLL_"))) continue;
        out.push_back({e.name, e.snesStart, e.size, Has(name, "Layer3") ? GfxKind::Tiles2bpp : GfxKind::Tiles4bpp});
    }
    const char* game = smbll ? "SMBLL_" : "SMB1_";
    AddEntry(out, std::string(game) + "PaletteColorPool", GfxKind::Palette);
    AddEntry(out, std::string(game) + (smbll ? "BackAreaColors" : "BackAreaFlashColors"), GfxKind::Palette);
    AddEntry(out, std::string(game) + "PaletteCycleTables", GfxKind::Palette);
    AddEntry(out, std::string(game) + "PaletteCycleTablesB", GfxKind::Palette);
    AddEntry(out, std::string(game) + "Map16Tables", GfxKind::Map16);
    return out;
}

std::vector<GfxRegion> Smb3Regions() {
    std::vector<GfxRegion> out;
    for (const Assets::Entry& e : Assets::Manifest()) {
        const std::string_view name = e.name;
        if (name.rfind("SMB3_GFX_", 0) != 0) continue;
        out.push_back({e.name, e.snesStart, e.size, Has(name, "Layer3") ? GfxKind::Tiles2bpp : GfxKind::Tiles4bpp});
    }
    AddEntry(out, "SMB3_Palettes", GfxKind::Palette);
    // Tilesets 1-14's Map16 tables (DATA_21CE5A / DATA_21CE80), each up to
    // the next label: an 8-byte table, then the tileset's initialiser.
    constexpr std::array<std::pair<uint32_t, uint32_t>, 8> kMap16{{
        {0x248000, 0x248918}, // tileset 1
        {0x24A480, 0x24ADB0}, // 3 and $0E
        {0x24DE00, 0x24E660}, // 4 and $0C
        {0x258000, 0x258860}, // 6, 7 and 8
        {0x25A800, 0x25B030}, // 5, $0B and $0D
        {0x25CC00, 0x25D510}, // 9
        {0x268000, 0x268828}, // 2
        {0x26A800, 0x26B020}, // $0A
    }};
    for (const auto& [from, to] : kMap16) {
        char name[32];
        std::snprintf(name, sizeof name, "Map16 DATA_%06X", static_cast<unsigned>(from));
        out.push_back({name, from, to - from, GfxKind::Map16});
    }
    return out;
}

// SMB2 (E9 step 6): its graphics banks (raw, DMAed as they are: banks $16
// and $17 sprites, $18 backgrounds, $19-$1D both) and Layer 3's 2bpp tiles,
// its palettes (BufferLevelPalette's sets: the BG and sprite sets of each
// world interleaved from $14801C, the per-level and boss-room rows $D0 and
// the fixed colours, the area rows, and bank $11's rows $90-$CF) and its
// Map16 tables (DATA_11AD64's four classes, and DATA_15A4C8's flagged
// tiles up to its second table, which tile * 8 can reach).
std::vector<GfxRegion> Smb2Regions() {
    std::vector<GfxRegion> out;
    for (const Assets::Entry& e : Assets::Manifest()) {
        const std::string_view name = e.name;
        if (name.rfind("SMB2U_GFX_", 0) != 0 || Has(name, "Player")) continue;
        out.push_back({e.name, e.snesStart, e.size, Has(name, "Layer3") ? GfxKind::Tiles2bpp : GfxKind::Tiles4bpp});
    }
    out.push_back({"Palettes DATA_14801C", 0x14801C, 0x14B9DC - 0x14801C, GfxKind::Palette});
    out.push_back({"Area rows DATA_14BF00", 0x14BF00, 0xA0, GfxKind::Palette});
    out.push_back({"Rows $90-$CF DATA_11BB1C", 0x11BB1C, 0x80, GfxKind::Palette});
    out.push_back({"Map16 DATA_11AD6C", 0x11AD6C, 0x11B564 - 0x11AD6C, GfxKind::Map16});
    out.push_back({"Map16 DATA_15A4CE", 0x15A4CE, 0x15A7AE - 0x15A4CE, GfxKind::Map16});
    return out;
}

} // namespace

const std::vector<GfxRegion>& GfxRegions(Game game) {
    static const std::vector<GfxRegion> smb1 = SmbRegions(false), smbll = SmbRegions(true), smb3 = Smb3Regions(), smb2 = Smb2Regions(), none;
    switch (game) {
        case Game::Smb1: return smb1;
        case Game::Smbll: return smbll;
        case Game::Smb3: return smb3;
        case Game::Smb2u: return smb2;
        default: return none;
    }
}

const std::vector<PaletteCycle>& PaletteCycles(Game game) {
    // SMB1's addresses (bank $05's -$51 region); The Lost Levels' are the
    // same tables in bank $0F (its own -$51 region), two runs as SMB1's.
    auto make = [](uint32_t first, uint32_t second) {
        return std::vector<PaletteCycle>{
            {"Coin, colours $13-$15 (a step each 8 frames)", first + 0x00, 3, 3, 4},
            {"Coin, colours $16-$18", first + 0x18, 3, 3, 4},
            {"? block, colours $19-$1B (each 4 frames)", first + 0x30, 3, 3, 4},
            {"Coin, colours $05-$07", first + 0x48, 3, 3, 4},
            {"Cave, colours $73-$78 (8 steps)", first + 0x60, 8, 6, 8},
            {"Bonus room, colours $73 $74 $7D $7E $7F (a row each, 8 steps)", second + 0x00, 5, 8, 8},
            {"Storm sky, colours $71-$74 (8 steps)", second + 0x50, 8, 4, 4},
            {"Storm flash, colours $7E $7F (8 steps)", second + 0x90, 8, 2, 2},
        };
    };
    static const std::vector<PaletteCycle> smb1 = make(0x05E2DF, 0x05E4D7), smbll = make(0x0FEC55, 0x0FEE52), none;
    return game == Game::Smb1 ? smb1 : game == Game::Smbll ? smbll : none;
}

const GfxRegion* GfxRegionOf(Game game, uint32_t address, size_t size) {
    // In ROM-file order, as the manifest measures a blob (one may cross a bank).
    const size_t from = Soup::Bus::ROMIndex(address);
    for (const GfxRegion& r : GfxRegions(game)) {
        const size_t start = Soup::Bus::ROMIndex(r.address);
        if (from >= start && from + size <= start + r.size) return &r;
    }
    return nullptr;
}

} // namespace Packs
