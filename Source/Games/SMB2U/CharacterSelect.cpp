// SMB2U's character select (M1b): CODE_118983, run on the way into every
// level from CODE_11817F, and its leaves.
//
// The curtain it opens and closes is Mode 2 offset-per-tile: CODE_1189CB
// counts SMB2U_UpdateMode2ScreenScrollingData's frame index 16 -> 0 to
// slide the columns open, CODE_118AB9 closes them again (screen index 2).
// That is Soup::PPU::ApplyOffsetPerTile's first real consumer.
//
// Line numbers are Routine_Macros_SMB2U.asm's; `$xxxxxx` are SMAS (USA)
// addresses from Tools/Smb2uIndex/labels.json (the bank-$11 code here is
// in the -$5C region, so its CODE_ names are $5C above the cartridge).
// `.w` data reads assume DB = $11, as the original does; the port uses the
// full address.

#include "Games/SMB2U/Game.h"

#include <initializer_list>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {

constexpr uint32_t kDATA_11BA3C = 0x11BA3C;          // per-character offset into the stats
constexpr uint32_t kCharacterStats = 0x11BA40;       // SMB2U_CharacterStats, $17 bytes each
constexpr uint32_t kDATA_11BCB6 = 0x11BCB6;
constexpr uint32_t kDATA_11BCE6 = 0x11BCE6;
constexpr uint32_t kDATA_11BB9C = 0x11BB9C;
constexpr uint32_t kDATA_11CB9E = 0x11CB9E;
constexpr uint32_t kDATA_11BBB4 = 0x11BBB4;
constexpr uint32_t kDATA_11CD61 = 0x11CD61;
constexpr uint32_t kDATA_11BBB8 = 0x11BBB8;
constexpr uint32_t kDATA_11CDD3 = 0x11CDD3;
constexpr uint32_t kDATA_11C9B4 = 0x11C9B4;          // each world's first level index
constexpr uint32_t kDATA_11C9F4 = 0x11C9F4;          // the arrow's two column addresses
constexpr uint32_t kDATA_11C9F8 = 0x11C9F8;
constexpr uint32_t kDATA_11C6AB = 0x11C6AB;          // a character, not highlighted

// SMB2U_HighlightedCharacterSelectCharacterStripeImage ($15EAE1).
constexpr uint32_t kHighlight_Standing = 0x15EAE1;
constexpr uint32_t kHighlight_RaiseHand = 0x15EB41;
constexpr uint32_t kHighlight_DataOffset = 0x15EBA1;

// SMB2U_CharacterSelectLifCounterStripeImage ($15EC33 .. _End $15EC57).
constexpr uint32_t kLifeCounterStripe = 0x15EC33;
constexpr uint32_t kLifeCounterStripeEnd = 0x15EC57;

// SMB2U_BufferLevelPreviewPaletteData's two tables, DATA_13DCDA (palette
// offsets) and DATA_13DCE8 (backdrop colours), 7 words each. Read through
// the bus (manifest SMB2U_PreviewPaletteTables maps them plus the code bytes
// after them), so an out-of-range world over-reads exactly as the CPU would
// rather than wrapping.
constexpr uint32_t kDATA_13DCDA = 0x13DCDA;
constexpr uint32_t kDATA_13DCE8 = 0x13DCE8;
constexpr uint32_t kLevelPreviewPalettes = 0x15F555; // SMB2U_LevelPreviewPalettes_Main

} // namespace

void Game::CharacterSelect_CODE_118983() {
    // CODE_118983 ($118927; line 1133).
    LoadCharacterData_CODE_12FA39();
    WorldAndLifeStripes_CODE_118812(R8(Ram::Level_CurrentWorld), R8(Ram::Level_CurrentLevel));
    BufferCharacterSelectLifeCounterText();
    // The life count as two digit tiles at +$20..+$23.
    uint8_t y = R8(Ram::Player_CurrentLifeCount);
    const uint8_t ones = Digits_CODE_1191B1(y, y);
    W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x22, ones);
    W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x23, 0x15);
    uint8_t x = 0xBD;
    uint8_t a;
    if (y == 0xBF) { // CPY #$BF / BEQ CODE_1189AF: no tens digit
        a = 0x09;
    } else {
        x = y;
        a = 0x15;
    }
    W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x20, x);
    W8(Ram::CharacterSelect_LifeCounterStripeImage + 0x21, a);
    WaitForVBlank_Global(FBlank::Keep);
    HighlightCurrentlySelectedPlayer();
    WaitForVBlank_Global(FBlank::Keep);
    Arrow_CODE_14D1D3();
    HideOam_CODE_14F9F0();

    // CODE_1189CB: open the curtain -- the Mode 2 frame index 16 -> 0.
    do {
        WaitForVBlank_Global(FBlank::Keep);
        UpdateMode2ScreenScrollingData();
        W8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo,
           static_cast<uint8_t>(R8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo) - 1));
    } while (!(R8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo) & 0x80));
    WaitForVBlank_Global(FBlank::Keep);
    W8(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo, 0x00);
    W8(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo + 1, 0x00); // ...VRAMAddressHi

    CharacterSelect_CODE_1189EC();
}

void Game::CharacterSelect_CODE_1189EC() {
    // CODE_1189EC ($118990): stream the preview graphics (16 chunks, one a
    // VBlank), the preview palette, the colour/layer settings -- where a
    // death's return to the character select (CODE_118B8D) comes in.
    W8(Ram::Global_UploadLevelPreviewGraphicsIndex, 0x10);
    W8(0x0217, static_cast<uint8_t>(R8(0x0217) + 1));
    BufferLevelPreviewPaletteData();
    ResetColorSettings_CODE_14D194();
    ResetBGLayerPositions();
    if (R8(0x0636) != 0xA5) {
        W8(0x0636, 0xA5);
    }
    // CODE_118A0C
    W8(Ram::Global_MusicCh1, static_cast<uint8_t>(Def::LevelMusic_CharacterSelect));
    W8(0x0404, R8(Ram::Player_CharacterGFXSet));
    W8(0x0405, R8(Ram::Level_CurrentWorld));

    // Not in the cartridge: a slot whose character the randomizer names (R4
    // unit 6, plan §6) is not chosen: he is picked at once, and the curtain
    // closes as soon as the preview's graphics are in.
    const std::optional<uint8_t> forced = RandoSlotCharacter();
    RandoSetSlotGuest(); // not in the cartridge: this level's guest player (R6.4)
    if (forced) {
        if (R8(Ram::Player_CharacterGFXSet) != *forced) {
            UnhighlightPlayer_CODE_118B07();
            W8(Ram::Player_CharacterGFXSet, *forced);
            Arrow_CODE_14D1D3();
            HighlightCurrentlySelectedPlayer();
        }
        while ((R16(Ram::Global_UploadLevelPreviewGraphicsIndex) & 0x00FF) != 0) {
            WaitForVBlank_Global(FBlank::Keep);
        }
    }

    for (; !forced;) { // CODE_118A1C
        WaitForVBlank_Global(FBlank::Keep);
        // Not in the cartridge (AP2 2c): the select is the level's intro, and
        // the character picker may move its cursor.
        levelIntro_ = true;
        SelectPickerCursor();
        const uint8_t press = R8(Ram::Global_ControllerPress1);
        if (press & ((Joy::DPadL >> 8) | (Joy::DPadR >> 8) | (Joy::Select >> 8))) {
            // CODE_118A29. Right and Select move one way, Left the other --
            // both checks run, so Right+Left in one frame cancels out.
            if (R8(Ram::Global_ControllerPress1) & ((Joy::DPadR >> 8) | (Joy::Select >> 8))) {
                UnhighlightPlayer_CODE_118B07();
                W8(Ram::Player_CharacterGFXSet, static_cast<uint8_t>(R8(Ram::Player_CharacterGFXSet) - 1));
                W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Coin));
            }
            if (R8(Ram::Global_ControllerPress1) & (Joy::DPadL >> 8)) { // CODE_118A39
                UnhighlightPlayer_CODE_118B07();
                W8(Ram::Player_CharacterGFXSet, static_cast<uint8_t>(R8(Ram::Player_CharacterGFXSet) + 1));
                W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Coin));
            }
            // CODE_118A49
            W8(Ram::Player_CharacterGFXSet, static_cast<uint8_t>(R8(Ram::Player_CharacterGFXSet) & 0x03));
            SelectSkipLocked((press & (Joy::DPadL >> 8)) != 0 ? 1 : -1); // not in the cartridge (AP2 2c)
            Arrow_CODE_14D1D3();
            HighlightCurrentlySelectedPlayer();
        }
        // CODE_118A57: `(!Joypad_Start>>8)|!Joypad_A|(!Joypad_B>>8)` against
        // the HIGH pad byte is $10|$80|$80 -- Start or B (A's low-byte bit
        // lands on B's position); A itself is the low-byte test after it.
        W8(0x0712, static_cast<uint8_t>(R8(Ram::Global_ControllerPress1) &
                                         ((Joy::Start >> 8) | Joy::A | (Joy::B >> 8))));
        if (static_cast<uint8_t>((R8(Ram::Global_ControllerPress2) & Joy::A) | R8(0x0712)) != 0) {
            break;
        }
    }

    // CODE_118A6A: chosen. The raised-hand picture for a moment, then the
    // standing one, then close the curtain. (A picked one skips to the curtain.)
    if (!forced) {
        W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_ChooseCharacter));
        W8(Ram::CharacterSelect_CurrentStateTimer, 0x40);
        WaitForVBlank_Global(FBlank::Keep);
        {
            uint8_t src = R8(kHighlight_DataOffset + R8(Ram::Player_CharacterGFXSet));
            for (uint8_t dst = 0; dst != 0x18; ++dst, ++src) { // CODE_118A81
                W8(StripeImageUploadTable::LowByte(0) + dst, R8(kHighlight_RaiseHand + src));
            }
            W8(StripeImageUploadTable::LowByte(0x0C), 0xFF);
        }
        do { // CODE_118A93
            WaitForVBlank_Global(FBlank::Keep);
            W8(Ram::CharacterSelect_CurrentStateTimer, static_cast<uint8_t>(R8(Ram::CharacterSelect_CurrentStateTimer) - 1));
        } while (!(R8(Ram::CharacterSelect_CurrentStateTimer) & 0x80));
        HighlightCurrentlySelectedPlayer();
        W8(Ram::CharacterSelect_CurrentStateTimer, 0x40);
        do { // CODE_118AA5
            WaitForVBlank_Global(FBlank::Keep);
            W8(Ram::CharacterSelect_CurrentStateTimer, static_cast<uint8_t>(R8(Ram::CharacterSelect_CurrentStateTimer) - 1));
        } while (!(R8(Ram::CharacterSelect_CurrentStateTimer) & 0x80));
    }
    InitializeMode2ScreenScrolling(0x02); // LDA #$02: the closing screen
    W8(Ram::Global_Layer1XPosHi, 0x01);
    do { // CODE_118AB9
        WaitForVBlank_Global(FBlank::Keep);
        UpdateMode2ScreenScrollingData();
        W8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo,
           static_cast<uint8_t>(R8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo) - 1));
    } while (!(R8(Ram::TitleScreen_Mode2ScreenScrollFrameIndexLo) & 0x80));
    WaitForVBlank_Global(FBlank::Keep);
    W8(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo, 0x00);
    W8(Ram::TitleScreen_Mode2ScreenScrollVRAMAddressLo + 1, 0x00);
    W8(Ram::Global_BGModeAndTileSizeSetting, static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode01Enable));
}

// Not in the cartridge (AP2 2c): with the characters as Archipelago items,
// a character not yet received is passed over -- the cursor goes on the way
// it was moving (Options::selectable).
void Game::SelectSkipLocked(int step) {
    if (options_.selectable == 0) return;
    for (int i = 0; i < 4; ++i) {
        const uint8_t at = R8(Ram::Player_CharacterGFXSet);
        if ((options_.selectable & (1u << CharacterGfxSet(at))) != 0) return;
        W8(Ram::Player_CharacterGFXSet, static_cast<uint8_t>((at + step) & 0x03));
    }
}

// And where the picker wants the cursor (L/R over every received character):
// moved there as a press would move it.
void Game::SelectPickerCursor() {
    if (options_.selectWanted < 0) return;
    const uint8_t want = CharacterGfxSet(static_cast<uint8_t>(options_.selectWanted));
    if (want == R8(Ram::Player_CharacterGFXSet) || (options_.selectable & (1u << options_.selectWanted)) == 0) return;
    UnhighlightPlayer_CODE_118B07();
    W8(Ram::Player_CharacterGFXSet, want);
    Arrow_CODE_14D1D3();
    HighlightCurrentlySelectedPlayer();
}

void Game::LoadCharacterData_CODE_12FA39() {
    // CODE_12FA39 ($12FA35; shift -4): the chosen character's $17 stats
    // bytes into RAM, then a batch of per-game templates. Direct page moves
    // to $1100 and then $1200 in the middle, so the `.b` stores there are
    // D + the operand's low byte (plan section 2.4) -- which here happens to
    // equal each label's own address, but is computed as the CPU would.
    uint8_t y = R8(kDATA_11BA3C + R8(Ram::Player_CharacterGFXSet));
    for (uint8_t x = 0; x < 0x17; ++x, ++y) { // CODE_12FA42
        W8(Ram::Player_GrabBigObjectDelayFrame6 + x, R8(kCharacterStats + y));
    }
    // PHD / REP #$20: X is 8-bit, so `LDX #$2F ... DEX DEX BPL` copies the
    // words at odd offsets $2F..$01 -- bytes $01-$30.
    for (int x = 0x2F; x >= 0; x -= 2) {
        W16(Ram::SlotMachine_PayoutStripeImageText + static_cast<uint32_t>(x),
            R16(kDATA_11BCB6 + static_cast<uint32_t>(x)));
    }
    uint16_t d = 0x1100; // TCD
    for (int x = 0x9C; x != 0xFE; x = (x - 2) & 0xFF) { // CODE_12FA68, CPX #$FE
        W16(DirectPage(d, Ram::LevelPreview_ProgressSquaresStripeImage, static_cast<uint16_t>(x)),
            R16(kDATA_11BCE6 + static_cast<uint32_t>(x)));
    }
    // SEP #$20
    for (int x = 0x17; x >= 0; --x) { // CODE_12FA78: STA.b $1150,x
        W8(DirectPage(d, 0x1150, static_cast<uint16_t>(x)), R8(kDATA_11BB9C + static_cast<uint32_t>(x)));
    }
    for (int x = 0x4F; x >= 0; --x) { // CODE_12FA83: STA.b $1100,x
        W8(DirectPage(d, 0x1100, static_cast<uint16_t>(x)), R8(kDATA_11CB9E + static_cast<uint32_t>(x)));
    }
    d = 0x1200;
    for (int x = 0x03; x >= 0; --x) { // CODE_12FA94
        W8(DirectPage(d, Ram::NorSpr41_MagicCarpet_AccelerationTBL, static_cast<uint16_t>(x)),
           R8(kDATA_11BBB4 + static_cast<uint32_t>(x)));
    }
    for (int x = 0x49; x >= 0; --x) { // CODE_12FA9F
        W8(DirectPage(d, Ram::NorSpr_SpriteCollisionTypeTable, static_cast<uint16_t>(x)),
           R8(kDATA_11CD61 + static_cast<uint32_t>(x)));
    }
    // REP #$20
    for (int x = 0x0C; x >= 0; x -= 2) { // CODE_12FAAC: STA.b $1268,x
        W16(DirectPage(d, 0x1268, static_cast<uint16_t>(x)), R16(kDATA_11BBB8 + static_cast<uint32_t>(x)));
    }
    // SEP #$20 / PLD
    for (int x = 0x6C; x >= 0; --x) { // CODE_12FABA
        W8(Ram::Level_SpawningLightDoorStripeImage + static_cast<uint32_t>(x), R8(kDATA_11CDD3 + static_cast<uint32_t>(x)));
    }
}

void Game::WorldAndLifeStripes_CODE_118812(uint8_t x, uint8_t y) {
    // CODE_118812 ($1187B6): the preview's world number, the life counter's
    // digits and the level-progress squares. X = world, Y = level on entry.
    (void)y; // Y is reloaded before use
    // Not in the cartridge: the numbers and squares name the randomizer's
    // slot; $0629 below stays the level played (Randomizer.cpp).
    if (rando_.inContent) {
        x = RandoWorldOfLevel(rando_.slot);
    }
    const uint32_t world = Ram::LevelPreview_WorldNumberStripeImage;
    const uint32_t life = Ram::CharacterSelect_LifeCounterStripeImage;
    const uint32_t squares = Ram::LevelPreview_ProgressSquaresStripeImage;
    W8(world + 0x14, static_cast<uint8_t>((x + 1) | 0x80));
    W8(world + 0x15, 0x0C);
    uint8_t lifeY = R8(Ram::Player_CurrentLifeCount);
    const uint8_t ones = Digits_CODE_1191DB(lifeY, lifeY);
    W8(life + 0x20, lifeY);
    W8(life + 0x22, ones);
    W8(life + 0x23, 0x0C);
    // TAX / CPY #$BF / BNE / LDX #$00 computes an X nothing uses; the store
    // below is A ($0C) either way.
    W8(life + 0x21, 0x0C);
    for (int yy = 0x0C; yy >= 0; yy -= 2) { // CODE_11883C
        W8(squares + 0x04 + static_cast<uint32_t>(yy), 0xBF);
        W8(squares + 0x05 + static_cast<uint32_t>(yy), 0x00);
    }
    const uint8_t w = R8(Ram::Level_CurrentWorld);
    const uint8_t levelInWorld = static_cast<uint8_t>(R8(Ram::Level_CurrentLevel) - R8(kDATA_11C9B4 + w));
    W8(0x0629, levelInWorld);
    uint8_t shownWorld = rando_.inContent ? x : w;
    uint8_t shownInWorld =
        rando_.inContent ? static_cast<uint8_t>(rando_.slot - R8(kDATA_11C9B4 + shownWorld)) : levelInWorld;
    uint8_t shownLevels = static_cast<uint8_t>(R8(kDATA_11C9B4 + shownWorld + 1) - R8(kDATA_11C9B4 + shownWorld));
    if (const std::optional<CampaignShown> shown = CampaignDisplay()) {
        // Not in the cartridge: a pack campaign's place, its world's number
        // and as many squares as its levels (Campaign.cpp).
        W8(world + 0x14, shown->tile);
        shownInWorld = shown->inWorld;
        shownLevels = shown->levels;
    }
    // (A campaign world of five to seven levels: its squares side by side,
    // the seven tiles the stripe has; four or fewer every other, as ever.)
    const uint8_t step = shownLevels > 4 ? 2 : 4;
    W8(world + 0x18, static_cast<uint8_t>(shownInWorld + 0x81));
    W8(world + 0x19, 0x0C);
    W8(Ram::Global_ScratchRAM00 + 0x03, shownLevels);
    uint8_t out = 0;
    for (uint8_t i = 0; i < R8(Ram::Global_ScratchRAM00 + 0x03); ++i, out = static_cast<uint8_t>(out + step)) {
        // CODE_118871: a filled square for the current level, empty ones
        // for the rest of the world's levels.
        W8(squares + 0x04 + out, i == shownInWorld ? 0xEC : 0xEB);
        W8(squares + 0x05 + out, 0x1C);
    }
    W8(Ram::Global_StripeImageToUpload, 0x08);
}

uint8_t Game::Digits_CODE_1191DB(uint8_t a, uint8_t& y) {
    // CODE_1191DB ($11917F): A = ones tile ($80 + digit), Y = tens tile, or
    // $BF (blank) when there are no tens.
    y = 0x80;
    while (a >= 0x0A) { // CMP / BCC; SBC with the carry CMP set
        a = static_cast<uint8_t>(a - 0x0A);
        ++y;
    }
    a = static_cast<uint8_t>(a | 0x80);
    if (y == 0x80) {
        y = 0xBF;
    }
    return a;
}

uint8_t Game::Digits_CODE_1191B1(uint8_t a, uint8_t& y) {
    // CODE_1191B1 ($119155): the same with the $C0 digit tiles.
    y = 0xC0;
    while (a >= 0x0A) {
        a = static_cast<uint8_t>(a - 0x0A);
        ++y;
    }
    a = static_cast<uint8_t>(a | 0xC0);
    if (y == 0xC0) {
        y = 0xBF;
    }
    return a;
}

void Game::BufferCharacterSelectLifeCounterText() {
    // SMB2U_BufferCharacterSelectLifeCounterText_Main ($138D67).
    for (int x = static_cast<int>(kLifeCounterStripeEnd - kLifeCounterStripe) - 1; x >= 0; --x) {
        W8(Ram::CharacterSelect_LifeCounterStripeImage + static_cast<uint32_t>(x),
           R8(kLifeCounterStripe + static_cast<uint32_t>(x)));
    }
}

void Game::CopyCharacterStripe(uint32_t table) {
    // The shared body of SMB2U_HighlightCurrentlySelectedPlayer ($118A84)
    // and CODE_118B07 ($118AAB): $18 bytes of the chosen character's stripe
    // from `table`, appended at the stripe table's upload index.
    W8(0x0712, 0x17);
    uint8_t y = R8(Ram::Global_StripeImageUploadIndexLo);
    uint8_t x = R8(kHighlight_DataOffset + R8(Ram::Player_CharacterGFXSet));
    do {
        W8(StripeImageUploadTable::LowByte(0) + y, R8(table + x));
        ++x;
        ++y;
        W8(0x0712, static_cast<uint8_t>(R8(0x0712) - 1));
    } while (!(R8(0x0712) & 0x80));
    W8(StripeImageUploadTable::LowByte(0) + y, 0xFF);
    W8(Ram::Global_StripeImageUploadIndexLo, y);
}

void Game::HighlightCurrentlySelectedPlayer() {
    CopyCharacterStripe(kHighlight_Standing);
}

void Game::UnhighlightPlayer_CODE_118B07() {
    CopyCharacterStripe(kDATA_11C6AB);
}

void Game::Arrow_CODE_14D1D3() {
    // CODE_14D1D3 ($14D1D3): the arrow over the chosen character -- two
    // blank stripes where it could be, then the arrow's two rows at the
    // character's column (DATA_11C9F4/F8), appended at the upload index.
    const uint32_t x = R8(Ram::Global_StripeImageUploadIndexLo);
    auto lo = [&](uint32_t k, uint8_t v) { W8(StripeImageUploadTable::LowByte(k) + x, v); };
    auto hi = [&](uint32_t k, uint8_t v) { W8(StripeImageUploadTable::HighByte(k) + x, v); };
    lo(0x00, 0x01); lo(0x03, 0x01);
    hi(0x00, 0xC9); hi(0x03, 0xE9);
    lo(0x01, 0x40); lo(0x04, 0x40);
    hi(0x01, 0x1C); hi(0x04, 0x1C);
    lo(0x02, 0xBD); lo(0x05, 0xBD);
    hi(0x02, 0x09); hi(0x05, 0x09);
    const uint8_t who = R8(Ram::Player_CharacterGFXSet);
    lo(0x06, 0x01); lo(0x0A, 0x01);
    hi(0x06, R8(kDATA_11C9F4 + who));
    hi(0x0A, R8(kDATA_11C9F8 + who));
    lo(0x07, 0x00); lo(0x0B, 0x00);
    hi(0x07, 0x03); hi(0x0B, 0x03);
    lo(0x08, 0x1C); lo(0x09, 0x5C); lo(0x0C, 0x4C); lo(0x0D, 0x6C);
    hi(0x08, 0x05); hi(0x09, 0x05); hi(0x0C, 0x05); hi(0x0D, 0x05);
    lo(0x0E, 0xFF);
    W8(Ram::Global_StripeImageUploadIndexLo, static_cast<uint8_t>(R8(Ram::Global_StripeImageUploadIndexLo) + 0x1C));
}

void Game::BufferLevelPreviewPaletteData() {
    // SMB2U_BufferLevelPreviewPaletteData_Main ($13DCF6): the world's three
    // preview palettes plus fixed colours, then the whole-palette upload
    // flag (BRL into CODE_13DEDC). All 16-bit.
    const uint16_t world = static_cast<uint16_t>(R16(Ram::Level_CurrentWorld) & 0x000F);
    const uint16_t x2 = static_cast<uint16_t>(world << 1); // ASL / TAX
    W16(PaletteMirror::LowByte(0x00), R16(kDATA_13DCE8 + x2));
    uint16_t x = R16(kDATA_13DCDA + x2);
    for (uint16_t y = 0; y != 0x20; y = static_cast<uint16_t>(y + 2), x = static_cast<uint16_t>(x + 2)) {
        W16(PaletteMirror::LowByte(0x10) + y, R16(kLevelPreviewPalettes + x));
        W16(PaletteMirror::LowByte(0x20) + y, R16(kLevelPreviewPalettes + 0x20 + x));
        W16(PaletteMirror::LowByte(0x70) + y, R16(kLevelPreviewPalettes + 0x40 + x));
    }
    W16(PaletteMirror::LowByte(0x3D), 0x7FFF);
    W16(PaletteMirror::LowByte(0x3E), 0x7FFF);
    W16(PaletteMirror::LowByte(0x3F), 0x7FFF);
    W16(PaletteMirror::LowByte(0x59), 0x2896);
    W16(PaletteMirror::LowByte(0x5A), 0x495F);
    W16(PaletteMirror::LowByte(0x5B), 0x6E9F);
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

void Game::ResetColorSettings_CODE_14D194() {
    // CODE_14D194 ($14D194).
    W8(Ram::Global_MainScreenLayersMirror, 0x13);
    W8(Ram::Global_SubScreenLayersMirror, 0x00);
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x00);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x00);
    W8(Ram::Global_FixedColorData1Mirror, 0x20);
    W8(Ram::Global_FixedColorData2Mirror, 0x40);
    W8(Ram::Global_FixedColorData3Mirror, 0x80);
}

void Game::ResetBGLayerPositions() {
    // SMB2U_ResetBGLayerPositions_Main ($14F92E).
    for (uint32_t a : {Ram::Global_Layer1YPosLo, Ram::Global_Layer1XPosLo, Ram::Global_Layer1YPosHi,
                       Ram::Global_Layer1XPosHi, Ram::Global_Layer2YPosLo, Ram::Global_Layer2XPosLo,
                       Ram::Global_Layer2YPosHi, Ram::Global_Layer2XPosHi, Ram::Global_Layer3XPosLo,
                       Ram::Global_Layer3XPosHi, Ram::Global_Layer3YPosLo, Ram::Global_Layer3YPosHi}) {
        W8(a, 0x00);
    }
}

void Game::ResetSublevelState_CODE_118896() {
    // CODE_118896 ($11883A): a new level starts at sublevel 0, standing.
    W8(Ram::Level_CurrentSublevelOfLevel, 0x00);
    W8(Ram::Player_CheckpointSublevel, 0x00);
    W8(0x0535, 0x00);
    W8(Ram::Player_CheckpointScreen, 0x00);
    W8(Ram::Player_EntranceTypeToUse, 0x00);
    W8(Ram::Player_CheckpointEntranceType, 0x00);
    W8(Ram::Player_CurrentState, 0x00);
    W8(Ram::Player_CheckpointPlayerState, 0x00);
    W8(Ram::Player_InsideGenericVaseOrSubspaceFlag, 0x00);
    W8(Ram::Player_VaseWarpType, 0x00);
    W8(Ram::NorSpr_StopWatchTimer, 0x00);
    W8(0x06C2, 0x00);
}

} // namespace Games::SMB2U
