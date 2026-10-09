#include "Games/SMB3/Game.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

// The palette loader: CODE_29C82B (CODE_29C794 is its JSL wrapper), which
// fills the palette mirror at $1300 for the map, a level's tileset, the
// spade game or Battle Mode, sets the backdrop as the fixed colour and
// asks the VBlank for a full CGRAM upload. M2 reaches it from the map
// (tileset 0); M3's levels take the other arms.
//
// Every MVN here copies from bank $3C (SMB3_Palettes_Main) into the mirror
// in bank $00, so the pointer tables in bank $29 hold 16-bit addresses.
// Immediates are the ROM's (Tools/Smb3Index/explain.py), not the listing's
// label differences.

namespace Games::SMB3 {

namespace {

constexpr uint32_t kPalettesBank = 0x3C0000;
constexpr uint32_t kDATA_29C799 = 0x29C799;  // per tileset: a row-3 palette, or $1000-$3000 for the special arms
constexpr uint32_t kDATA_29C7BF = 0x29C7BF;  // the map's rows 4-7, per world (index 9: world 5's sky)
constexpr uint32_t kDATA_29C7D3 = 0x29C7D3;  // tileset $0A's row $0C, per world
constexpr uint32_t kDATA_29C7E3 = 0x29C7E3;  // the player's palette, per power-up
constexpr uint32_t kDATA_29C7FF = 0x29C7FF;  // colours 8-15, per $02BE
constexpr uint32_t kDATA_29C81D = 0x29C81D;  // DATA_29C7E3's first index per player (0, 7)
constexpr uint32_t kDATA_29C81F = 0x29C81F;  // the spade arms' backdrop colour's offset
constexpr uint32_t kDATA_29C825 = 0x29C825;  // the spade arms' row $0D
constexpr uint32_t kDATA_29C963 = 0x29C963;  // per tileset: four row-6/7 palettes, by $073B
constexpr uint32_t kDATA_29C9EB = 0x29C9EB;  // rows 1-2, by the header's Layer 2 palette
constexpr uint32_t kDATA_29CA1D = 0x29CA1D;  // rows $0D/$0E's DATA_29CA84 indices, by graphics setting
constexpr uint32_t kDATA_29CA7D = 0x29CA7D;  // row $0E's index per world when $073D is set
constexpr uint32_t kDATA_29CA84 = 0x29CA84;  // the sprite rows
constexpr uint32_t kBackgroundColorTable = 0x3C9C60;  // SMB3_BackgroundColorTable

constexpr uint16_t kUnknownPaletteData01_Row00 = 0xA100;
constexpr uint16_t kGlobalSpritePalette_Row08To0C = 0x8800;
constexpr uint16_t kSpadeLevelPalette_Row01To07 = 0xA120;
constexpr uint16_t kDATA_3C8A60 = 0x8A60;
constexpr uint16_t kRegularLuigiPalette = 0x88E0;
constexpr uint16_t kRegularMarioPalette = 0x88A0;
constexpr uint16_t kDATA_3C94C0 = 0x94C0;
constexpr uint16_t kDATA_3CA500 = 0xA500;
constexpr uint16_t kDATA_3C8A20 = 0x8A20;
constexpr uint16_t kDATA_3CA3A0 = 0xA3A0;
constexpr uint16_t kTitleScreenPalette_Row0DTo0E = 0x8C00;  // SMB3TitleScreenPalette_Row0DTo0E
constexpr uint16_t kDATA_3CA920 = 0xA920;
constexpr uint16_t kDATA_3C96E0 = 0x96E0;
constexpr uint16_t kDATA_3C9780 = 0x9780;

} // namespace

void Game::LoadPalettes_CODE_29C82B() {
    // CODE_29C82B ($29C82B; line 85068).
    paletteSource_.fill(0); // not in the cartridge (DebugPaletteSources)
    auto mvn = [this](uint16_t source, uint32_t destination, uint32_t count) {
        BlockMove(kPalettesBank | source, destination, count);
    };
    W8(Ram::Global_FixedColorData1Mirror, 0x20);
    W8(Ram::Global_FixedColorData2Mirror, 0x40);
    W8(Ram::Global_FixedColorData3Mirror, 0x80);
    mvn(kUnknownPaletteData01_Row00, PaletteMirror::LowByte(0x00), 0x20);
    mvn(kGlobalSpritePalette_Row08To0C, PaletteMirror::LowByte(0x80), 0xA0);
    const uint16_t x = static_cast<uint16_t>(R8(Ram::Global_TilesetFromHeader) << 1);
    uint16_t colour = 0;
    bool fromBackdrop = true; // CODE_29C90B: the backdrop is colour $40
    switch (R16(kDATA_29C799 + x) & 0xF000) {
        case 0x0000:
            break;
        case 0x1000:
            OverworldPalettes_CODE_29CC14();
            break;
        case 0x3000:
            BattlePalettes_CODE_29CCB6();
            break;
        case 0x2000: {
            // CODE_29C8A9: "something related to the spade levels".
            mvn(kSpadeLevelPalette_Row01To07, PaletteMirror::LowByte(0x10), 0xE0);
            mvn(kDATA_3C8A60, PaletteMirror::LowByte(0xE0), 0x20);
            if (R8(Ram::Global_TilesetFromHeader) == 0x0F && (R8(Ram::Level_Player_CurrentCharacter) & 0x01)) {
                mvn(kRegularLuigiPalette, PaletteMirror::LowByte(0x70), 0x20);
            }
            // CODE_29C8E5.
            const uint16_t i = static_cast<uint16_t>((R16(kDATA_29C799 + x) & 0x000F) << 1);
            mvn(R16(kDATA_29C825 + i), PaletteMirror::LowByte(0xD0), 0x20);
            colour = R16(PaletteMirror::LowByte(0x10) + R16(kDATA_29C81F + i));
            fromBackdrop = false;
            break;
        }
        default:
            if (x == 0x0004 && R8(Ram::Level_GraphicsAndPaletteSettingFromHeader) == 0x16) {
                TilesetPalettes_CODE_29CB7E(); // CODE_29C89A
                break;
            }
            // CODE_29C886.
            TilesetPalettes_CODE_29CAA0(x);
            World8Palette_CODE_29CBC0();
            colour = R16(kBackgroundColorTable + ((R8(Ram::Level_BackgroundColorSettingFromHeader) & 0x07) << 1));
            fromBackdrop = false;
            break;
    }
    if (fromBackdrop) {
        colour = R16(PaletteMirror::LowByte(0x40));
    }
    // CODE_29C90E: the backdrop becomes the fixed colour, and colour 0 is
    // left black.
    W16(0x02B9, colour);
    W16(PaletteMirror::LowByte(0x00), colour);
    W16(0xD8, static_cast<uint16_t>((colour & 0x001F) | 0x0020));
    W16(0xDA, static_cast<uint16_t>(((R16(0x02B9) >> 5) & 0x001F) | 0x0040));
    const uint16_t swapped = static_cast<uint16_t>((R16(0x02B9) >> 8) | (R16(0x02B9) << 8));
    W16(0xDC, static_cast<uint16_t>(((swapped >> 2) & 0x001F) | 0x0080));
    W8(PaletteMirror::LowByte(0x00), 0x00);
    W8(PaletteMirror::HighByte(0x00), 0x00);
    W8(Ram::Global_FixedColorData1Mirror, R8(0xD8));
    W8(Ram::Global_FixedColorData2Mirror, R8(0xDA));
    W8(Ram::Global_FixedColorData3Mirror, R8(0xDC));
    if (R8(Ram::Level_Layer2BGFromHeader) == 0x03) {
        W8(Ram::Global_FixedColorData3Mirror, 0x83);
    }
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

void Game::TilesetPalettes_CODE_29CAA0(uint16_t x) {
    // CODE_29CAA0 ($29CAA0): a level's rows 1-7 and its two sprite rows.
    BlockMove(kPalettesBank | R16(kDATA_29C799 + x), PaletteMirror::LowByte(0x30), 0x60);
    if (const uint8_t a = R8(0x02BE); a != 0) {
        const uint16_t i = static_cast<uint16_t>(((a - 1) & 0xFFFF) << 1);
        BlockMove(kPalettesBank | R16(kDATA_29C7FF + i), PaletteMirror::LowByte(0x08), 0x10);
    }
    // CODE_29CACB.
    const uint16_t t = static_cast<uint16_t>(R8(Ram::Global_TilesetFromHeader) << 1);
    W16(Ram::Global_ScratchRAM00, R16(kDATA_29C963 + t));
    W16(Ram::Global_ScratchRAM02, static_cast<uint16_t>(kDATA_29C963 >> 16));
    const uint16_t y = static_cast<uint16_t>((R8(0x073B) & 0x03) << 1);
    uint16_t source = R16((R24(Ram::Global_ScratchRAM00) + y) & 0xFFFFFF);
    if (R8(Ram::Level_Layer2BGFromHeader) == 0x0B) {
        source = kDATA_3C94C0;
    }
    BlockMove(kPalettesBank | source, PaletteMirror::LowByte(0x60), 0x40);
    BlockMove(kPalettesBank | R16(kDATA_29C9EB + (R8(Ram::Level_Layer2BGPaletteFromHeader) << 1)),
              PaletteMirror::LowByte(0x10), 0x40);
    const uint16_t g = static_cast<uint16_t>(R8(Ram::Level_GraphicsAndPaletteSettingFromHeader) << 1);
    W16(0xD8, static_cast<uint16_t>(R8(kDATA_29CA1D + g) << 1));
    W16(0xDA, static_cast<uint16_t>(R8(kDATA_29CA1D + g + 1) << 1));
    TilesetPalettes_CODE_29CB36();
}

void Game::TilesetPalettes_CODE_29CB36() {
    // CODE_29CB36: with $073D set (for this player), row $0E comes from the
    // world instead. Then rows $0D/$0E, then the player's (CODE_29CC7C).
    if (R8(0x073D + R8(Ram::Level_Player_CurrentCharacter)) != 0) {
        W16(0xDA, static_cast<uint16_t>(R8(kDATA_29CA7D + R8(Ram::Global_CurrentWorld)) << 1));
    }
    // CODE_29CB56.
    BlockMove(kPalettesBank | R16(kDATA_29CA84 + R16(0xD8)), PaletteMirror::LowByte(0xD0), 0x20);
    BlockMove(kPalettesBank | R16(kDATA_29CA84 + R16(0xDA)), PaletteMirror::LowByte(0xE0), 0x20);
    PlayerPalette_CODE_29CC7C();
}

void Game::TilesetPalettes_CODE_29CB7E() {
    // CODE_29CB7E ($29CB7E): tileset 2 with graphics setting $16.
    BlockMove(kPalettesBank | kDATA_3CA500, PaletteMirror::LowByte(0x10), 0xE0);
    const uint16_t g = static_cast<uint16_t>(R8(Ram::Level_GraphicsAndPaletteSettingFromHeader) << 1);
    W16(0xD8, static_cast<uint16_t>(R8(kDATA_29CA1D + g) << 1));
    W16(0xDA, static_cast<uint16_t>(R8(kDATA_29CA1D + g + 1) << 1));
    const uint8_t world = R8(Ram::Global_CurrentWorld);
    if (world == 0x03 || world == 0x04) {
        W16(0xDA, 0x0016);
    }
    TilesetPalettes_CODE_29CB36();
}

void Game::World8Palette_CODE_29CBC0() {
    // CODE_29CBC0 ($29CBC0): row $0C for world 8's tileset 2 levels on its
    // map screen 3, or for tileset $0A per world.
    uint16_t source = 0;
    if (R8(Ram::Global_CurrentWorld) == 0x07) {
        if (R8(0x7E3977 + R8(Ram::Level_Player_CurrentCharacter)) != 0x03 ||
            R8(Ram::Global_TilesetFromHeader) != 0x02) {
            return;
        }
        source = kDATA_3C8A20;
    } else {
        // CODE_29CBEE.
        if (R8(Ram::Global_TilesetFromHeader) != 0x0A) {
            return;
        }
        source = R16(kDATA_29C7D3 + (R8(Ram::Global_CurrentWorld) << 1));
        if (source == 0) {
            return;
        }
    }
    BlockMove(kPalettesBank | source, PaletteMirror::LowByte(0xC0), 0x20);
}

void Game::OverworldPalettes_CODE_29CC14() {
    // CODE_29CC14 ($29CC14): the map. World 5's sky (its second screen, or
    // far enough right on the first) uses index 9. SMAS (USA) takes the
    // `(!ROM_SMAS_U|!ROM_SMAS_J1)` arm: CMP #$00E0, not #$00E1.
    BlockMove(kPalettesBank | kDATA_3CA3A0, PaletteMirror::LowByte(0x10), 0x60);
    uint16_t index = R8(Ram::Global_CurrentWorld);
    if (MapStyle(kFeatureSkyLook, index == 0x04)) { // (a pack map's style; its preset's palette is the slot's)
        const uint8_t player = R8(Ram::Level_Player_CurrentCharacter);
        if (R8(0x7E3977 + player) != 0 || R8(0x0047 + player) >= 0xE0) {
            index = 0x0009;
        }
    }
    // CODE_29CC5F.
    BlockMove(kPalettesBank | R16(kDATA_29C7BF + (index << 1)), PaletteMirror::LowByte(0x40), 0x80);
    BlockMove(kPalettesBank | kTitleScreenPalette_Row0DTo0E, PaletteMirror::LowByte(0xD0), 0x40);
    PlayerPalette_CODE_29CC7C();
}

void Game::PlayerPalette_CODE_29CC7C() {
    // CODE_29CC7C ($29CC7C): row $0F from the player and their power-up,
    // copied on to $7FC500. The copy runs X = $20 down to 0 -- 17 words,
    // one past the row, into $1500 (the cartridge's own count).
    const uint8_t player = static_cast<uint8_t>(R8(Ram::Level_Player_CurrentCharacter) & 0x01);
    W16(0xD8, static_cast<uint16_t>(R8(0x0747 + player) << 1));
    // (Not in the cartridge: the palette is the looks' -- LookCharacter --
    // the power-up player 1's.)
    const uint16_t x = static_cast<uint16_t>((R8(kDATA_29C81D + LookCharacter()) << 1) + R16(0xD8));
    BlockMove(kPalettesBank | R16(kDATA_29C7E3 + x), PaletteMirror::LowByte(0xF0), 0x20);
    for (int i = 0x20; i >= 0; i -= 2) {
        const uint32_t ii = static_cast<uint32_t>(i);
        W16(Ram::Level_Player_CurrentPaletteDataTable + ii, R16(PaletteMirror::LowByte(0xF0) + ii));
    }
}

void Game::BattlePalettes_CODE_29CCB6() {
    // CODE_29CCB6 ($29CCB6): tileset $12 (Battle Mode's).
    BlockMove(kPalettesBank | kDATA_3CA920, PaletteMirror::LowByte(0x20), 0x20);
    BlockMove(kPalettesBank | kDATA_3C96E0, PaletteMirror::LowByte(0x30), 0x60);
    BlockMove(kPalettesBank | kDATA_3C9780, PaletteMirror::LowByte(0x60), 0x40);
    BlockMove(kPalettesBank | kTitleScreenPalette_Row0DTo0E, PaletteMirror::LowByte(0xD0), 0x40);
    BlockMove(kPalettesBank | kRegularMarioPalette, PaletteMirror::LowByte(0xF0), 0x20);
    W8(PaletteMirror::LowByte(0x40), 0x00);
    W8(PaletteMirror::HighByte(0x40), 0x00);
}

} // namespace Games::SMB3
