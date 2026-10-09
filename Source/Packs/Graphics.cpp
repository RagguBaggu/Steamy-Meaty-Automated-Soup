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
        // Not the player's, the sprites' or the ending's (E6 is backgrounds).
        if (Has(name, "_Player_") || Has(name, "_Sprite_") || Has(name, "_Ending")) continue;
        // The other game's own blobs (SMB1_GFX_FG_SMBLL_GlobalTiles is The
        // Lost Levels'); the shared ones are either's.
        if (smbll ? Has(name, "_SMB1_") : (smbllGfx || Has(name, "_SMBLL_"))) continue;
        out.push_back({e.name, e.snesStart, e.size, Has(name, "Layer3") ? GfxKind::Tiles2bpp : GfxKind::Tiles4bpp});
    }
    const char* game = smbll ? "SMBLL_" : "SMB1_";
    AddEntry(out, std::string(game) + "PaletteColorPool", GfxKind::Palette);
    AddEntry(out, std::string(game) + (smbll ? "BackAreaColors" : "BackAreaFlashColors"), GfxKind::Palette);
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

} // namespace

const std::vector<GfxRegion>& GfxRegions(Game game) {
    static const std::vector<GfxRegion> smb1 = SmbRegions(false), smbll = SmbRegions(true), smb3 = Smb3Regions(), none;
    switch (game) {
        case Game::Smb1: return smb1;
        case Game::Smbll: return smbll;
        case Game::Smb3: return smb3;
        default: return none;
    }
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
