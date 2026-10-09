#include "Randomizer/ItemSprites.h"

#include "Core/Bus.h"
#include "Randomizer/Characters.h"
#include "Randomizer/Items.h"

namespace Randomizer {

namespace {

// A 16x16 sprite as four 8x8 4bpp tiles (top left, top right, bottom left,
// bottom right), each at its ROM address, and the 16 BGR555 colours of the
// palette row the game draws it with (colour 0 transparent).
struct TileRef {
    uint32_t address = 0;
    bool hflip = false;
};
struct SpriteRecipe {
    TileRef tiles[4];
    uint32_t palette = 0;
};

// The recipes, from each game's own drawing tables (the addresses are the
// cartridge's, where the imported blobs sit on the bus):
//
//  - SMB1 and The Lost Levels: SMB1_GFX_Sprite_GlobalTiles at $078000 (VRAM
//    $6000, tile T at +T*32); the power-up's kPowerupTiles/kPowerupProperty
//    (SpritesScenery.cpp): mushroom E9 EA / 78 79 with OBJ palette 6, the
//    1-up the same tiles with 5, the star 8D / E4 mirrored with 4. The rows
//    are BuildLevelPalette's slots $0E, $0D, $0C: SMB1's at $04B083, $04B063,
//    $04B043, The Lost Levels' at $0EAEE7, $0EAEC7, $0EAEA7.
//  - SMB2: its OBJ tiles $80-$BF at $16C000 and the second name table's
//    $00-$3F at $16D000 (LevelEntry.cpp), 16x16 as T, T+1, T+16, T+17; OBJ
//    palettes 1-4 at $11BB1C + $20 each (LevelGraphics.cpp). The life
//    meter's heart ($82, palette 1), the Starman ($2A in the second table,
//    palette 3: its yellow step), the 1-up mushroom ($AC, palette 4: green,
//    as GreenOneUpMushroom draws it) and the key ($8E, palette 1).
//  - SMB3: the map inventory's cursor sprite (CODE_29DF1D): tile $C0 +
//    (item & 7) * 2 + (item & 8) * 4 in the second name table, which on the
//    map is Sprite_Overworld's upper half at $38E000; palette $29DF0F[item]
//    of the OBJ rows at $3C8800 + $20 each. The in-level 1-up (sprite $0B):
//    tiles $50 over $51 from $30A000 (VRAM $6400), mirrored, palette 2.
//  - The characters (AP2 2c), each standing small:
//    - SMB1 and The Lost Levels: the page CODE_04D800 uploads to VRAM $6000
//      for the small player standing (pose $E0: $0A8000 + $E0 >> 3 << 8 =
//      $0A8E00, Luigi's $4000 on; read off a running 1-1), whose tiles 4-7
//      are his two rows (CODE_03FB7E's pairs, tiles 0-3 the empty rows
//      above); the palette CODE_049A88 copies to OBJ row 7, DATA_0499FD
//      (SMB1) or $0E9838 (The Lost Levels), Luigi's $20 on.
//    - SMB2: the head CODE_14E57C points CODE_138B2A at for each standing
//      character (read off the running game: bank $2F, Mario $8000, Luigi
//      $9400, Toad $BC00, Peach $A800; the top row's two tiles, the bottom
//      row $200 on), and DATA_11BA9C's palette, $20 per SMB2 number (0
//      Mario, 1 Peach, 2 Toad, 3 Luigi).
//    - SMB3: the map's small player (CODE_238C27: DATA_218D0C's bottom
//      tile, the top one hidden): Mario $2C in Sprite_Overworld's lower half
//      ($38C000), Luigi $4C (DATA_218D30) in its upper half (ORA #$01), OBJ
//      palette 7 (DATA_218D54's $2E), the player's own colours: Mario's
//      $3C88A0, Luigi's $3C88E0 (LevelGraphics.cpp's kRegularMarioPalette
//      and kRegularLuigiPalette).
constexpr uint32_t kSmb1Tiles = 0x078000;
constexpr uint32_t kSmb2Table0 = 0x16C000; // tiles $80-$BF
constexpr uint32_t kSmb2Table1 = 0x16D000; // second name table, $00-$3F
constexpr uint32_t kSmb2Palettes = 0x11BB1C; // OBJ palette 1; +$20 a palette
constexpr uint32_t kSmb3Inventory = 0x38E000; // the map's second name table
constexpr uint32_t kSmb3LevelTiles = 0x30A000; // VRAM $6400: tile $40 onward
constexpr uint32_t kSmb3Palettes = 0x3C8800;  // OBJ palette 0; +$20 a palette

// Four tiles T, T+1, T+16, T+17 at `base` (T counted from the base's first).
SpriteRecipe Square(uint32_t base, int t, uint32_t palette) {
    return {{{base + t * 32u}, {base + (t + 1) * 32u}, {base + (t + 16) * 32u}, {base + (t + 17) * 32u}}, palette};
}
// Left column's two tiles, the right column the same mirrored.
SpriteRecipe Mirrored(uint32_t top, uint32_t bottom, uint32_t palette) {
    return {{{top}, {top, true}, {bottom}, {bottom, true}}, palette};
}

enum class Icon : uint8_t {
    None,
    WorldUnlock,
    LevelUnlock,
    SmbMushroom,
    SmbStar,
    SmbOneUp,
    Smb2Heart,
    Smb2Star,
    Smb2OneUp,
    Smb3Inventory, // + the inventory item's number in the key
    Smb3OneUp,
    Smb3Drawbridge,
    SmbCoin,
    SmbFlower,    // SMB1's and The Lost Levels' Fire Flower (variant: which)
    Smb2Mushroom, // SMB2's red mushroom
    Character,    // AP2 2c: variant the Randomizer::Character
};

// The icon for `item`, and (for SMB1/The Lost Levels and SMB3's inventory)
// what picks its variant.
Icon IconOf(uint32_t item, uint32_t& variant) {
    variant = 0;
    const uint8_t game = ItemGame(item);
    // (Another game's box item, InventoryItem below, has a sprite whether or
    // not the catalogue deals it: the counted item box shows its slot.)
    const bool guestBoxItem = ItemKindOf(item) == ItemKind::InventoryItem && game < 3;
    if (!IsItem(item) && !guestBoxItem) return Icon::None;
    switch (ItemKindOf(item)) {
        case ItemKind::WorldUnlock: return Icon::WorldUnlock;
        case ItemKind::LevelUnlock: return Icon::LevelUnlock;
        case ItemKind::ProgressivePowerUp:
            if (game == 3) {
                variant = 1; // the Super Mushroom
                return Icon::Smb3Inventory;
            }
            variant = game;
            return Icon::SmbMushroom;
        case ItemKind::ProgressiveStarman:
            if (game == 2) return Icon::Smb2Star;
            if (game == 3) {
                variant = 9;
                return Icon::Smb3Inventory;
            }
            variant = game;
            return Icon::SmbStar;
        case ItemKind::OneUp:
            if (game == 2) return Icon::Smb2OneUp;
            if (game == 3) return Icon::Smb3OneUp;
            variant = game;
            return Icon::SmbOneUp;
        case ItemKind::ExtraHeart: return Icon::Smb2Heart;
        case ItemKind::Suit: variant = 4 + ItemArg(item); return Icon::Smb3Inventory; // frog 4, tanooki 5, hammer 6
        case ItemKind::InventoryItem:
            if (game != 3) {
                // Another game's box item (the counted item box): its own
                // power-up's sprite.
                variant = game == 1 ? 1 : 0;
                switch (ItemArg(item)) {
                    case 0x01: return game == 2 ? Icon::Smb2Mushroom : Icon::SmbMushroom;
                    case 0x02: return game == 2 ? Icon::None : Icon::SmbFlower;
                    case 0x09: return game == 2 ? Icon::Smb2Star : Icon::SmbStar;
                    default: return Icon::None;
                }
            }
            variant = ItemArg(item);
            return Icon::Smb3Inventory;
        case ItemKind::MapKey: return Icon::Smb3Drawbridge;
        case ItemKind::Coins:
            // SMB1's spinning coin (The Lost Levels' own colours); SMB2's and
            // SMB3's coin items show it too.
            variant = game == 1 ? 1 : 0;
            return Icon::SmbCoin;
        case ItemKind::Character:
            variant = static_cast<uint32_t>(CharacterAt(game, static_cast<uint8_t>(ItemArg(item))));
            return Icon::Character;
    }
    return Icon::None;
}

bool RecipeFor(const Soup::Bus& bus, uint32_t item, SpriteRecipe& out) {
    uint32_t variant = 0;
    const Icon icon = IconOf(item, variant);
    const bool lost = variant == 1; // SMB1/The Lost Levels: which game's rows
    switch (icon) {
        case Icon::None: return false;
        case Icon::WorldUnlock: { // SMB3's Warp Whistle (inventory item 12)
            const int t = 0xC0 + (12 & 7) * 2 + (12 & 8) * 4;
            out = Square(kSmb3Inventory, t, kSmb3Palettes + (bus.Read8(0x29DF0F + 12) & 0x07) * 0x20u);
            return true;
        }
        case Icon::LevelUnlock: // SMB2's key
            out = Square(kSmb2Table0, 0x8E - 0x80, kSmb2Palettes);
            return true;
        case Icon::SmbMushroom:
            out = {{{kSmb1Tiles + 0xE9 * 32u}, {kSmb1Tiles + 0xEA * 32u}, {kSmb1Tiles + 0x78 * 32u}, {kSmb1Tiles + 0x79 * 32u}},
                   lost ? 0x0EAEE7u : 0x04B083u};
            return true;
        case Icon::SmbOneUp:
            out = {{{kSmb1Tiles + 0xE9 * 32u}, {kSmb1Tiles + 0xEA * 32u}, {kSmb1Tiles + 0x78 * 32u}, {kSmb1Tiles + 0x79 * 32u}},
                   lost ? 0x0EAEC7u : 0x04B063u};
            return true;
        case Icon::SmbStar:
            out = Mirrored(kSmb1Tiles + 0x8D * 32u, kSmb1Tiles + 0xE4 * 32u, lost ? 0x0EAEA7u : 0x04B043u);
            return true;
        case Icon::Smb2Heart: out = Square(kSmb2Table0, 0x82 - 0x80, kSmb2Palettes); return true;
        case Icon::Smb2Star: out = Square(kSmb2Table1, 0x2A, kSmb2Palettes + 2 * 0x20u); return true;
        case Icon::Smb2OneUp: out = Square(kSmb2Table0, 0xAC - 0x80, kSmb2Palettes + 3 * 0x20u); return true;
        case Icon::Smb3Inventory: {
            const int t = 0xC0 + static_cast<int>(variant & 7) * 2 + static_cast<int>(variant & 8) * 4;
            out = Square(kSmb3Inventory, t, kSmb3Palettes + (bus.Read8(0x29DF0F + variant) & 0x07) * 0x20u);
            return true;
        }
        case Icon::Smb3OneUp:
            out = Mirrored(kSmb3LevelTiles + (0x50 - 0x40) * 32u, kSmb3LevelTiles + (0x51 - 0x40) * 32u, kSmb3Palettes + 2 * 0x20u);
            return true;
        case Icon::SmbFlower:
            // kPowerupTiles' flower (SpritesScenery.cpp): $D6 over $D9, each
            // mirrored, property $28 -- OBJ palette 4, the star's row.
            out = Mirrored(kSmb1Tiles + 0xD6 * 32u, kSmb1Tiles + 0xD9 * 32u, lost ? 0x0EAEA7u : 0x04B043u);
            return true;
        case Icon::Smb2Mushroom: out = Square(kSmb2Table0, 0xAC - 0x80, kSmb2Palettes); return true; // the 1-up's tile, red
        case Icon::SmbCoin:
            // SMB1's spinning coin at its widest (Blocks.cpp's
            // kSpinningCoinTiles[0], $28, 16x16), OBJ palette 4: the star's row.
            out = Square(kSmb1Tiles, 0x28, lost ? 0x0EAEA7u : 0x04B043u);
            return true;
        case Icon::Character: {
            const auto c = static_cast<Character>(variant);
            const bool luigi = CharacterPersona(c) == Persona::Luigi;
            switch (CharacterGame(c)) {
                case 0:
                case 1: {
                    const uint32_t page = 0x0A8E00u + (luigi ? 0x4000u : 0u);
                    const uint32_t palette = (CharacterGame(c) == 0 ? 0x0499FDu : 0x0E9838u) + (luigi ? 0x20u : 0u);
                    out = {{{page + 4 * 32u}, {page + 5 * 32u}, {page + 6 * 32u}, {page + 7 * 32u}}, palette};
                    return true;
                }
                case 2: {
                    static constexpr uint16_t kHead[4] = {0x8000, 0x9400, 0xBC00, 0xA800}; // Mario, Luigi, Toad, Peach
                    static constexpr uint8_t kSmb2Number[4] = {0, 3, 2, 1};
                    const uint8_t i = CharacterIndex(c);
                    const uint32_t top = 0x2F0000u | kHead[i], bottom = top + 0x200;
                    out = {{{top}, {top + 32}, {bottom}, {bottom + 32}}, 0x11BA9Cu + kSmb2Number[i] * 0x20u};
                    return true;
                }
                default: {
                    const uint32_t table = luigi ? 0x38E000u : 0x38C000u;
                    out = Square(table, luigi ? 0x4C : 0x2C, luigi ? 0x3C88E0u : 0x3C88A0u);
                    return true;
                }
            }
        }
        case Icon::Smb3Drawbridge: {
            // World 3's lowered bridge across (map tile $B2: BG tiles $36-$39,
            // left column then right, the second half of the drawbridge
            // upload's frame 0, $378000 + $21CA3E[0] << 8 + $40 + $80) in the
            // map's BG row 5 (world 3's rows 4-7, DATA_29C7BF[2], + $20).
            const uint32_t half = 0x370000u | (static_cast<uint32_t>(bus.Read8(0x21CA3E)) << 8) | 0xC0u;
            const uint32_t rows = 0x3C0000u | bus.Read8(0x29C7BF + 4) | (static_cast<uint32_t>(bus.Read8(0x29C7BF + 5)) << 8);
            out = {{{half}, {half + 64}, {half + 32}, {half + 96}}, rows + 0x20};
            return true;
        }
    }
    return false;
}

uint32_t Rgba(uint16_t bgr555) {
    auto c = [](uint32_t v) { return (v << 3) | (v >> 2); };
    return c(bgr555 & 0x1F) | (c((bgr555 >> 5) & 0x1F) << 8) | (c((bgr555 >> 10) & 0x1F) << 16) | 0xFF000000u;
}

} // namespace

uint32_t ItemSpriteKey(uint32_t item) {
    uint32_t variant = 0;
    const Icon icon = IconOf(item, variant);
    return (static_cast<uint32_t>(icon) << 8) | (variant & 0xFF);
}

bool ItemSpriteTiles(const Soup::Bus& bus, uint32_t item, std::array<std::array<uint8_t, 32>, 4>& tiles,
                     std::array<uint16_t, 16>& colors) {
    SpriteRecipe recipe;
    if (!RecipeFor(bus, item, recipe)) return false;
    bool any = false;
    for (int n = 0; n < 16; ++n) {
        colors[static_cast<size_t>(n)] =
            static_cast<uint16_t>(bus.Read8(recipe.palette + n * 2u) | (bus.Read8(recipe.palette + n * 2u + 1) << 8));
        any = any || (n != 0 && colors[static_cast<size_t>(n)] != 0);
    }
    for (int q = 0; q < 4; ++q) {
        const TileRef& tile = recipe.tiles[q];
        for (uint32_t b = 0; b < 32; ++b) {
            uint8_t v = bus.Read8(tile.address + b);
            if (tile.hflip) { // each plane byte's bits reversed
                v = static_cast<uint8_t>(((v * 0x0802u & 0x22110u) | (v * 0x8020u & 0x88440u)) * 0x10101u >> 16);
            }
            tiles[static_cast<size_t>(q)][b] = v;
        }
    }
    return any;
}

bool ItemSprite(const Soup::Bus& bus, uint32_t item, std::array<uint32_t, kItemSpriteSize * kItemSpriteSize>& rgba) {
    SpriteRecipe recipe;
    if (!RecipeFor(bus, item, recipe)) return false;
    uint32_t colours[16] = {};
    bool anyColour = false;
    for (int n = 1; n < 16; ++n) {
        const uint16_t word = static_cast<uint16_t>(bus.Read8(recipe.palette + n * 2u) | (bus.Read8(recipe.palette + n * 2u + 1) << 8));
        colours[n] = Rgba(word);
        anyColour = anyColour || word != 0;
    }
    bool anyPixel = false;
    rgba.fill(0);
    for (int q = 0; q < 4; ++q) {
        const TileRef& tile = recipe.tiles[q];
        const int x0 = (q & 1) * 8, y0 = (q >> 1) * 8;
        for (int y = 0; y < 8; ++y) {
            const uint8_t p0 = bus.Read8(tile.address + y * 2u), p1 = bus.Read8(tile.address + y * 2u + 1);
            const uint8_t p2 = bus.Read8(tile.address + 16 + y * 2u), p3 = bus.Read8(tile.address + 17 + y * 2u);
            for (int x = 0; x < 8; ++x) {
                const int bit = tile.hflip ? x : 7 - x;
                const int index = ((p0 >> bit) & 1) | (((p1 >> bit) & 1) << 1) | (((p2 >> bit) & 1) << 2) | (((p3 >> bit) & 1) << 3);
                if (index == 0) continue;
                rgba[static_cast<size_t>((y0 + y) * kItemSpriteSize + x0 + x)] = colours[index];
                anyPixel = true;
            }
        }
    }
    // The assets not on the bus yet reads as all zero: no sprite.
    return anyPixel && anyColour;
}

} // namespace Randomizer
