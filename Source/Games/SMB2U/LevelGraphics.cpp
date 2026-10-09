// SMB2U's level graphics, palettes and header side effects (M2 Unit 2):
// the part of the level loader CODE_1181A8 around the decoder -- the
// foreground/background/boss/Layer 3 graphics uploads, the Layer 2
// background header's flags, the Layer 3 background (CODE_14F500), the
// level palette and the colour-math settings.
//
// Checked like Unit 1, against the cartridge's own code:
// Tools/Smb2uIndex/oracle_level.py's run_loader runs the loader's sequence
// in cpu65816 from a snapshot, Game::DebugLoadLevel runs this file's, and
// load_sweep.py compares WRAM and VRAM on every level and sublevel.
//
// Line numbers are Routine_Macros_SMB2U.asm's; `$xxxxxx` are SMAS (USA)
// addresses from Tools/Smb2uIndex/labels.json. The graphics' addresses
// (the listing's graphics are placeholder incbins) are the operands in the
// cartridge. Tables are read through the bus: bank $13's
// (SMB2U_Bank13*), bank $14's palettes (SMB2U_Bank14Palettes), and bank
// $15's Layer 3 layouts (SMB2U_Bank15PreCaveTables); the few inline tables
// are byte-checked by Tools/Smb2uIndex/check_tables.py.

#include "Games/SMB2U/Game.h"

#include <cstdio>
#include <cstdlib>

#include "Core/Bus.h"
#include "Games/SMB2U/Generated/Defs.h"

namespace Games::SMB2U {

namespace {

// Graphics sources, read from the cartridge's operands (see the file comment).
constexpr uint32_t kGFX_FG_IceRockBank = 0x1D;             // SMB2U_UncompressedGFX_FG_IceRock>>16
constexpr uint32_t kGFX_FG_BrickBuilding = 0x1D9000;
constexpr uint32_t kGFX_FG_GiantTree = 0x1D9800;              // a vase's foreground (CODE_138AAB)
constexpr uint32_t kGFX_FG_SkyFortressInterior = 0x1DB000;
constexpr uint32_t kGFX_FG_RockyGround = 0x1BC000;
constexpr uint32_t kGFX_FG_GlobalTiles2 = 0x18C800;
constexpr uint32_t kGFX_FG_VeggieMachine = 0x1DA000;
constexpr uint32_t kGFX_FG_PyramidInterior = 0x1DA800;
constexpr uint32_t kGFX_Sprite_Wart2 = 0x17F800;
constexpr uint32_t kGFX_Sprite_MouserBank = 0x17;          // SMB2U_UncompressedGFX_Sprite_Mouser>>16
constexpr uint32_t kGFX_Layer3 = 0x1E8000;

// Bank $13/$14/$15 tables, read through the bus.
constexpr uint32_t kDATA_13802A = 0x13802A; // boss sprite graphics, low words
constexpr uint32_t kDATA_13812A = 0x13812A; // per-sublevel graphics: source high bytes x3,
constexpr uint32_t kDATA_1381F2 = 0x1381F2;
constexpr uint32_t kDATA_1382BA = 0x1382BA;
constexpr uint32_t kDATA_138382 = 0x138382; // ...then the banks (read as words)
constexpr uint32_t kDATA_13844A = 0x13844A;
constexpr uint32_t kDATA_138512 = 0x138512;
constexpr uint32_t kDATA_138739 = 0x138739; // ice rock / giant tree, low words
constexpr uint32_t kDATA_138779 = 0x138779; // the seven boss rooms, as level-offset + sublevel
constexpr uint32_t kDATA_139E00 = 0x139E00; // Layer 2 header: per-level offset,
constexpr uint32_t kDATA_139E15 = 0x139E15; // its bank,
constexpr uint32_t kDATA_139E16 = 0x139E16; // and the pointers' low/high bytes
constexpr uint32_t kDATA_139EE8 = 0x139EE8;
constexpr uint32_t kDATA_148000 = 0x148000; // per-world palette pointers (BG lo, ..., hi)
constexpr uint32_t kDATA_148007 = 0x148007;
constexpr uint32_t kDATA_14800E = 0x14800E;
constexpr uint32_t kDATA_148015 = 0x148015;
constexpr uint32_t kDATA_14B65C = 0x14B65C; // per-level sprite palette row $D0
constexpr uint32_t kDATA_14B8DC = 0x14B8DC; // boss rooms' row $D0
constexpr uint32_t kDATA_14B9BC = 0x14B9BC;
constexpr uint32_t kDATA_14B9CC = 0x14B9CC;
constexpr uint32_t kDATA_14BF00 = 0x14BF00;
constexpr uint32_t kDATA_14BF20 = 0x14BF20;
constexpr uint32_t kDATA_14BF40 = 0x14BF40;
constexpr uint32_t kDATA_14BF60 = 0x14BF60;
constexpr uint32_t kDATA_14BF80 = 0x14BF80;
constexpr uint32_t kDATA_11BB1C = 0x11BB1C; // the fixed sprite rows $90-$CF
constexpr uint32_t kDATA_11D098 = 0x11D098; // each level's first sublevel index
constexpr uint32_t kDATA_11D0AD = 0x11D0AD;
constexpr uint32_t kDATA_11D17F = 0x11D17F;
constexpr uint32_t kDATA_11AB1B = 0x11AB1B; // Layer 3 Map16 table, per screen
constexpr uint32_t kDATA_11AB25 = 0x11AB25;
constexpr uint32_t kDATA_158900 = 0x158900; // Layer 3 layout per area
constexpr uint32_t kDATA_158928 = 0x158928; // ...its block list pointers
constexpr uint32_t kDATA_159371 = 0x159371; // ...its single-tile patches
constexpr uint32_t kDATA_159233 = 0x159233; // the Layer 3 Map16 tiles' pointer (a vase's rows)
constexpr uint32_t kDATA_13A61D = 0x13A61D; // each sublevel's Layer 2 background
constexpr uint32_t kDATA_13A6E5 = 0x13A6E5; // ...its Map16 tile pointers

// Inline tables (Tools/Smb2uIndex/check_tables.py).
// DATA_12FCEF/DATA_12FCF5: the six areas with the Layer 3 star background.
constexpr uint8_t kDATA_12FCEF[] = {0x03, 0x0D, 0x0D, 0x0D, 0x11, 0x11}; // $12FCEB
constexpr uint8_t kDATA_12FCF5[] = {0x00, 0x02, 0x03, 0x04, 0x03, 0x04}; // $12FCF1
// DATA_12FF4F/DATA_12FF51: 2-1's generic vase and 5-2's vase.
constexpr uint8_t kDATA_12FF4F[] = {0x03, 0x0D}; // $12FF4B
constexpr uint8_t kDATA_12FF51[] = {0x04, 0x04}; // $12FF4D
// DATA_13E449/DATA_13E450: the seven areas with their own sprite rows.
constexpr uint8_t kDATA_13E449[] = {0x04, 0x0F, 0x11, 0x11, 0x0F, 0x04, 0x05}; // $13E449
constexpr uint8_t kDATA_13E450[] = {0x01, 0x00, 0x03, 0x04, 0x06, 0x04, 0x04}; // $13E450
// DATA_14F536: Layer 3 screens to lay out -- 6 vertical, 4 horizontal.
constexpr uint8_t kDATA_14F536[] = {0x06, 0x04}; // $14F536

} // namespace

// ===========================================================================
// Graphics uploads
// ===========================================================================

void Game::UploadGiantTreeOrIceRockFGGraphicsHack() {
    // SMB2U_UploadGiantTreeOrIceRockFGGraphicsHack_Main ($13873D; line
    // 21413): VRAM $4000 gets the giant tree in 5-3, else the ice rock or
    // the tree by Player_VaseWarpType; $4400 the brick building.
    const uint8_t x = R8(Ram::Level_CurrentLevel) == Def::LevelID_5_3 ? 0x02
                                                                       : R8(Ram::Player_VaseWarpType);
    W16(Ram::Global_ScratchRAM0D, R16(kDATA_138739 + x));
    W8(Ram::Global_ScratchRAM0F, static_cast<uint8_t>(kGFX_FG_IceRockBank));
    W16(Ram::Global_ScratchRAM0B, 0x0800);
    UploadVram_CODE_138AC4(0x4000);
    UploadVram(kGFX_FG_BrickBuilding, 0x0800, 0x4400);
}

void Game::UploadLevelGraphics_CODE_1385DA() {
    // CODE_1385DA ($1385DA; line 21245): the sublevel's foreground and
    // background sets. $0770 set means "the sublevel is 6" (the subspace).
    W8(Ram::Global_ScratchRAM00, R8(0x0770) != 0 ? 0x06 : R8(Ram::Level_CurrentSublevelOfLevel));
    W8(Ram::Global_ScratchRAM01, 0x00);
    // REP #$30: the index is 16-bit (level offset + $00-$01).
    const uint16_t x = static_cast<uint16_t>(R8(kDATA_11D098 + R8(Ram::Level_CurrentLevel)) +
                                             R16(Ram::Global_ScratchRAM00));
    W16(0x02CB, static_cast<uint16_t>(R8(kDATA_13812A + x) << 8));
    W16(0x02CD, static_cast<uint16_t>(R8(kDATA_1381F2 + x) << 8));
    W16(0x02CF, static_cast<uint16_t>(R8(kDATA_1382BA + x) << 8));
    W16(0x02D1, R16(kDATA_138382 + x)); // word loads: the bank and the next byte
    W16(0x02D3, R16(kDATA_13844A + x));
    W16(0x02D5, R16(kDATA_138512 + x));
    // SEP #$10. VRAM $3000: the sky fortress interior in world 7, else the
    // rocky ground; $3400/$3800/$3C00: the three picked above.
    UploadVram(R8(Ram::Level_CurrentWorld) == 0x06 ? kGFX_FG_SkyFortressInterior : kGFX_FG_RockyGround,
               0x0800, 0x3000);
    const uint32_t picks[3][2] = {{0x02CB, 0x02D1}, {0x02CD, 0x02D3}, {0x02CF, 0x02D5}};
    const uint16_t vram[3] = {0x3400, 0x3800, 0x3C00};
    for (int i = 0; i < 3; ++i) {
        W16(Ram::Global_ScratchRAM0D, R16(picks[i][0]));
        W8(Ram::Global_ScratchRAM0F, R8(picks[i][1]));
        W16(Ram::Global_ScratchRAM0B, 0x0800);
        UploadVram_CODE_138AC4(vram[i]);
    }
    // VRAM $2C00: the brick building in the castles (6-3's only in Birdo's
    // room), world 6's global set elsewhere in 6-3, the vegetable machine
    // in 7-2.
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    if (level == Def::LevelID_1_3 || level == Def::LevelID_3_3 || level == Def::LevelID_4_3 ||
        level == Def::LevelID_6_3) {
        const bool brick = level != Def::LevelID_6_3 ||
                           R8(Ram::Level_CurrentSublevelOfLevel) == Def::SublevelID_6_3_BirdosRoom;
        UploadVram(brick ? kGFX_FG_BrickBuilding : kGFX_FG_GlobalTiles2, 0x0800, 0x2C00); // CODE_1386BC
    } else if (level == Def::LevelID_7_2) { // CODE_1386D2
        UploadVram(kGFX_FG_VeggieMachine, 0x0800, 0x2C00);
    }
    // CODE_1386ED: the pyramid interior over $3000 inside 2-1's and 2-3's
    // pyramids; $0773 records it.
    W8(0x0773, 0x00);
    const uint8_t sub = R8(Ram::Level_CurrentSublevelOfLevel);
    bool pyramid = false;
    if (level == Def::LevelID_2_1 &&
        (sub == Def::SublevelID_2_1_SandyPyramidInterior || sub == Def::SublevelID_2_1_BirdosRoom)) {
        pyramid = true;
    } else if (level == Def::LevelID_2_3 &&
               (sub == Def::SublevelID_2_3_PyramidShaft || sub == Def::SublevelID_2_3_PyramidHallway ||
                sub == Def::SublevelID_2_3_PhantoRoom)) {
        pyramid = true;
    }
    if (pyramid) { // CODE_13871D
        UploadVram(kGFX_FG_PyramidInterior, 0x0800, 0x3000);
        W8(0x0773, 0x01);
    }
}

void Game::UploadBossSpriteGraphics() {
    // SMB2U_UploadBossSpriteGraphics_Main ($138780; line 21456): in a boss
    // room, the boss's graphics at VRAM $7C00 (and Wart's second set at
    // $7800). CODE_138AE7 is a byte-for-byte duplicate of CODE_138AC4.
    W8(Ram::Global_ScratchRAM00, 0x06);
    const uint8_t area = static_cast<uint8_t>(R8(kDATA_11D098 + R8(Ram::Level_CurrentLevel)) +
                                              R8(Ram::Level_CurrentSublevelOfLevel));
    int x = 6;
    while (x >= 0 && area != R8(kDATA_138779 + static_cast<uint32_t>(x))) --x; // CODE_138791
    if (x < 0) return; // CODE_1387D7
    if (x == 6) UploadVram(kGFX_Sprite_Wart2, 0x0800, 0x7800);
    // CODE_1387BB
    W16(Ram::Global_ScratchRAM0D, R16(kDATA_13802A + static_cast<uint32_t>(x) * 2));
    W8(Ram::Global_ScratchRAM0F, static_cast<uint8_t>(kGFX_Sprite_MouserBank));
    W16(Ram::Global_ScratchRAM0B, 0x0800);
    UploadVram_CODE_138AC4(0x7C00);
}

void Game::UploadLayer3Graphics() {
    // SMB2U_UploadLayer3Graphics_Main ($1389A3; line 21740).
    UploadVram(kGFX_Layer3, 0x1000, 0x5800);
}

void Game::ClearMode2TableAreaAndHideOam_CODE_14F9A0(uint8_t x) {
    // CODE_14F9A0 ($14F9A0; line 34806): force blank, HDMA off, then
    // CODE_14F9B0 (and CODE_14F9F0 after it). `x` is the caller's X --
    // $80, what CODE_14F9F0's own loop leaves, in the loader.
    W8(Ram::Global_ScreenDisplayRegisteMirror, 0x80); // SetForceBlank|MinBrightness00
    W8(Reg::ScreenDisplayRegister, 0x80);
    W8(Reg::HDMAEnable, 0x00);
    ClearMode2TableAreaAndHideOam_CODE_14F9B0(x);
}

// ===========================================================================
// The Layer 2 background header (SMB2U_LoadLayer2BGHeader, $12FCF7)
// ===========================================================================

void Game::PointAtLayer2Header_CODE_12F5EF() {
    // CODE_12F5EF ($12F5EB; line 19423): [$05] = this sublevel's Layer 2
    // background header, from DATA_139E16/139EE8 (bank at DATA_139E15).
    const uint8_t x = static_cast<uint8_t>(R8(kDATA_139E00 + R8(Ram::Level_CurrentLevel)) +
                                           R8(Ram::Level_CurrentSublevelOfLevel));
    W8(Ram::Global_ScratchRAM05, R8(kDATA_139E16 + x));
    W8(Ram::Global_ScratchRAM06, R8(kDATA_139EE8 + x));
    W8(Ram::Global_ScratchRAM07, R8(kDATA_139E15));
}

void Game::LoadLayer2BGHeader() {
    // SMB2U_LoadLayer2BGHeader_Main ($12FCF7; line 20500): the header's
    // first byte is a set of flags.
    PointAtLayer2Header_CODE_12F5EF();
    const uint32_t header = R8(Ram::Global_ScratchRAM05) | (R8(Ram::Global_ScratchRAM06) << 8) |
                            (R8(Ram::Global_ScratchRAM07) << 16);
    const uint8_t flags = R8(header);
    W8(Ram::Level_DisableLayer2Scroll, flags & 0x01);
    W8(0x02C4, flags & 0x02);
    if (flags & 0x04) W8(Ram::Global_VCountTimerLo, 0x4F);
    W8(Ram::Level_IsAnInteriorAreaFlag, static_cast<uint8_t>((flags & 0x10) >> 4)); // CODE_12FD19
    // ROL x3 / AND #$03: bits 7-6 (the carry rotated in lands in bit 2).
    W8(0x074E, static_cast<uint8_t>(flags >> 6));
    W8(Ram::Level_UseCandleFlamePaletteAnimationFlag, flags & 0x08);
    W8(Ram::Level_UseGiantPhantoBGPaletteAnimationFlag, flags & 0x20);
    W8(0x00E9, 0x00);
    W8(0x00E6, 0x00);
    W8(Ram::Global_ScratchRAM04, 0x00);
    // The ice crystal background: 4-2's entrance and Birdo's room, and
    // 4-3's entrance and everything before Fryguy.
    W8(Ram::Level_UseIceCrystalBGPaletteAnimationFlag, 0x00);
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    const uint8_t sub = R8(Ram::Level_CurrentSublevelOfLevel);
    if ((level == Def::LevelID_4_2 && (sub == 0 || sub == Def::SublevelID_4_2_BirdosRoom)) ||
        (level == Def::LevelID_4_3 && (sub == 0 || sub >= Def::SublevelID_4_3_EntryToFryguysRoom))) {
        Inc8(Ram::Level_UseIceCrystalBGPaletteAnimationFlag); // CODE_12FD64
    }
    // CODE_12FD67: 3-1's waterfall cliff uses the second animated tile bank.
    W8(Ram::Level_AnimatedTileBankToUse, 0x00);
    if (level == Def::LevelID_3_1 && sub == Def::SublevelID_3_1_WaterfallCliff) {
        Inc8(Ram::Level_AnimatedTileBankToUse);
    }
    // CODE_12FD7B
    W8(Ram::Level_UseLayer3StarBGPaletteAnimationFlag, 0x00);
    for (int x = 5; x >= 0; --x) {
        if (level == kDATA_12FCEF[x] && sub == kDATA_12FCF5[x]) {
            Inc8(Ram::Level_UseLayer3StarBGPaletteAnimationFlag);
            return;
        }
    }
}

// ===========================================================================
// The Layer 3 background (CODE_14F500 and its helpers, bank $14)
// ===========================================================================

void Game::PointAtLayer3Map16_CODE_14F634(uint8_t x) {
    // CODE_14F634 ($14F634): [$01] = screen X's Layer 3 Map16 table, or
    // screen 4's when $0771 is set. (Also in LevelLoad.cpp's decoder.)
    if (R8(0x0771) != 0) x = 0x04;
    W8(Ram::Global_ScratchRAM01, R8(kDATA_11AB1B + x));
    W8(Ram::Global_ScratchRAM02, R8(kDATA_11AB25 + x));
    W8(Ram::Global_ScratchRAM03, static_cast<uint8_t>(Ram::Global_Layer3Map16Table >> 16));
}

void Game::ClearLayer3Map16Table_CODE_14F64A() {
    // CODE_14F64A ($14F64A; line 34462): $7FC000-$7FC95F <- $FF, through
    // the shell's DMA fill (as CODE_12F240 does the level buffer).
    W16(Ram::Global_ScratchRAM00, 0x0960);
    W16(Ram::Global_ScratchRAM02, 0xFFFF); // LDA #$00FF / XBA / ORA #$00FF
    InitializeSelectedRAM_Entry2(static_cast<uint16_t>(Ram::Global_Layer3Map16Table & 0xFFFF),
                                 static_cast<uint8_t>(Ram::Global_Layer3Map16Table >> 16));
}

void Game::InitializeSelectedRAM_Entry2(uint16_t dest, uint8_t bank) {
    // SMAS_InitializeSelectedRAM_Entry2 ($00868E's second entry): fill
    // bank:dest, $00 bytes long, with the byte at $02 -- a B-to-A DMA out
    // of the multiplier's MPYL with M7A = 1 and M7B = the fill byte.
    W16(Dma::SourceLo(0), dest);
    W8(Dma::SourceBank(0), bank);
    W16(Dma::Parameters(0), 0x3480); // B->A, B bus $2134
    W16(Dma::SizeLo(0), R16(Ram::Global_ScratchRAM00));
    W8(Reg::Mode7MatrixParameterA, 0x01);
    W8(Reg::Mode7MatrixParameterA, 0x00);
    W8(Reg::Mode7MatrixParameterB, R8(Ram::Global_ScratchRAM02));
    W8(Reg::DMAEnable, 0x01);
}

void Game::Layer3Background_CODE_14F500() {
    // CODE_14F500 ($14F500; line 34261). $074E is the header's bits 7-6.
    if (R8(0x074E) != 0x03) {
        // CODE_14F52C: JMP (DATA_14F534,x) -- the table has one entry,
        // CODE_14F538; indices 1 and 2 would jump through the two bytes
        // after it (DATA_14F536, $0406) into RAM. No level does.
        if (R8(0x074E) != 0x00) {
            std::fprintf(stderr, "SMB2U: $074E = %02X reaches CODE_14F52C's one-entry table\n", R8(0x074E));
            std::_Exit(3);
        }
        Layer3Layout_CODE_14F538();
        return;
    }
    // CODE_14F50C: 5-2's vase gets a random area's single-tile patches.
    if (R8(Ram::Level_CurrentLevel) == Def::LevelID_5_2 &&
        R8(Ram::Level_CurrentSublevelOfLevel) == Def::SublevelID_5_2_Vase) {
        PointAtLayer3Map16_CODE_14F634(0x00);
        W8(0x074E, static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x07) << 2));
        Layer3Patches_CODE_14F777();
    }
}

void Game::Layer3Layout_CODE_14F538(bool randomArea) {
    // CODE_14F538 ($14F538): lay out 6 (vertical) or 4 (horizontal)
    // screens of Layer 3 blocks, starting at area $20 ($21 for 7-1's
    // entrance), or at a random one of 8 areas in a vase or on a
    // horizontal level. `randomArea` is the CODE_14F555 entry (a vase's
    // interior, CODE_14F666).
    uint8_t area;
    if (randomArea || R8(Ram::Player_VaseWarpType) != 0 || R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
        area = static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x07) << 2); // CODE_14F555
    } else if (R8(Ram::Level_CurrentLevel) == Def::LevelID_7_1 &&
               R8(Ram::Level_CurrentSublevelOfLevel) == 0x00) {
        area = 0x21;
    } else {
        area = 0x20; // CODE_14F551
    }
    W8(0x074E, area); // CODE_14F55B
    W8(0x00E9, 0x00);
    for (;;) { // CODE_14F560
        PointAtLayer3Map16_CODE_14F634(R8(0x00E9));
        const uint8_t block = static_cast<uint8_t>(R8(kDATA_158900 + R8(0x074E)) << 1);
        W8(Ram::Global_ScratchRAM08, R8(kDATA_158928 + block));
        W8(Ram::Global_ScratchRAM09, R8(kDATA_158928 + static_cast<uint8_t>(block + 1)));
        W8(Ram::Global_ScratchRAM0A, 0x15); // DATA_15893C>>16
        const uint32_t list = R8(Ram::Global_ScratchRAM08) | (R8(Ram::Global_ScratchRAM09) << 8) | (0x15u << 16);
        W8(0x00E7, R8(list));
        const uint8_t size = R8(list + 1);
        W8(Ram::Global_ScratchRAM0E, static_cast<uint8_t>((size & 0xF0) >> 4));
        W8(Ram::Global_ScratchRAM0D, static_cast<uint8_t>((size & 0xF0) >> 4));
        W8(Ram::Global_ScratchRAM0F, size & 0x0F);
        Layer3Block_CODE_14F5CF(static_cast<uint8_t>(block + 1)); // X after the INX above
        if (R8(0x0771) != 0) return; // CODE_14F5CE
        if (R8(Ram::Player_VaseWarpType) != 0) {
            Layer3Patches_CODE_14F777(); // CODE_14F5CB
            return;
        }
        if (R8(Ram::Level_CurrentLevel) == Def::LevelID_6_3 &&
            (R8(Ram::Level_CurrentSublevelOfLevel) == Def::SublevelID_6_3_SkyPyramid || R8(0x00E9) == 0)) {
            Layer3Patches_CODE_14F782(); // CODE_14F5B7
        }
        // CODE_14F5BA
        Inc8(0x074E);
        const uint8_t screen = Inc8(0x00E9);
        if (screen == kDATA_14F536[R8(Ram::Level_IsHorizontalLevelFlag) & 0x01]) return;
    }
}

void Game::Layer3Block_CODE_14F5CF(uint8_t x) {
    // CODE_14F5CF ($14F5CF): copy a ($0D+1) x ($0F+1) block of Layer 3
    // Map16 tiles from [$08]+2 to [$01] at $E7, row by row downward then
    // one column right. Neither step (CODE_14F623 down, CODE_14F60E right)
    // repoints [$01] when it wraps to the next screen -- and CODE_14F60E
    // writes the next screen number into $0D, which is also the block's
    // width, so a wrapping block's later columns take it as their height.
    // `x` is the caller's X: CODE_14F623 replaces it on a wrap, and
    // CODE_14F60E parks it in $0B.
    W8(0x02E3, 0x02);
    W8(0x02E2, R8(0x00E7));
    W8(Ram::Global_ScratchRAM0C, R8(0x00E7));
    const uint32_t src = R8(Ram::Global_ScratchRAM08) | (R8(Ram::Global_ScratchRAM09) << 8) |
                         (R8(Ram::Global_ScratchRAM0A) << 16);
    for (;;) { // CODE_14F5DB
        const uint32_t dst = R8(Ram::Global_ScratchRAM01) | (R8(Ram::Global_ScratchRAM02) << 8) |
                             (R8(Ram::Global_ScratchRAM03) << 16);
        uint8_t y = R8(0x02E2);
        W8(dst + y, R8(src + R8(0x02E3)));
        Inc8(0x02E3);
        y = static_cast<uint8_t>(y + 0x10); // CODE_14F623
        if (y >= 0xF0) {
            x = static_cast<uint8_t>(R8(0x00E9) + 1);
            y &= 0x0F;
        }
        W8(0x02E2, y);
        if (!(Dec8(Ram::Global_ScratchRAM0E) & 0x80)) continue;
        if (Dec8(Ram::Global_ScratchRAM0F) & 0x80) return; // CODE_14F60D
        y = static_cast<uint8_t>(R8(Ram::Global_ScratchRAM0C) + 1); // CODE_14F60E
        if ((y & 0x0F) == 0) {
            y = static_cast<uint8_t>(y - 0x10);
            W8(Ram::Global_ScratchRAM0B, x);
            W8(Ram::Global_ScratchRAM0D, static_cast<uint8_t>(R8(0x00E9) + 1));
        }
        W8(Ram::Global_ScratchRAM0C, y);
        W8(0x02E2, y);
        W8(Ram::Global_ScratchRAM0E, R8(Ram::Global_ScratchRAM0D));
    }
}

void Game::Layer3Patches_CODE_14F777() {
    // CODE_14F777 ($14F777): only 2-1 and 5-2 take the area's patches.
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    if (level == Def::LevelID_2_1 || level == Def::LevelID_5_2) Layer3Patches_CODE_14F782();
}

void Game::Layer3Patches_CODE_14F782() {
    // CODE_14F782 ($14F782): the area's (offset, tile) pairs from
    // DATA_159371, $FF-terminated, into [$01].
    const uint8_t index = static_cast<uint8_t>(R8(kDATA_158900 + R8(0x074E)) << 1);
    W8(Ram::Global_ScratchRAM08, R8(kDATA_159371 + index));
    W8(Ram::Global_ScratchRAM09, R8(kDATA_159371 + static_cast<uint8_t>(index + 1)));
    W8(Ram::Global_ScratchRAM0A, 0x15); // DATA_15937B>>16
    const uint32_t list = R8(Ram::Global_ScratchRAM08) | (R8(Ram::Global_ScratchRAM09) << 8) | (0x15u << 16);
    const uint32_t dst = R8(Ram::Global_ScratchRAM01) | (R8(Ram::Global_ScratchRAM02) << 8) |
                         (R8(Ram::Global_ScratchRAM03) << 16);
    for (uint8_t x = 0;; x = static_cast<uint8_t>(x + 2)) { // CODE_14F79E
        const uint8_t offset = R8(list + x);
        if (offset == 0xFF) return;
        W8(dst + offset, R8(list + static_cast<uint8_t>(x + 1)));
    }
}

// ===========================================================================
// Palettes and colour math
// ===========================================================================

void Game::PointAtSublevelHeader_CODE_12F5D2() {
    // CODE_12F5D2 ($12F5CE): $D9/$DA = the current sublevel's header.
    const uint8_t y = static_cast<uint8_t>(R8(kDATA_11D098 + R8(Ram::Level_CurrentLevel)) +
                                           R8(Ram::Level_CurrentSublevelOfLevel));
    W8(0x00D9, R8(kDATA_11D0AD + y));
    W8(0x00DA, R8(kDATA_11D17F + y));
}

void Game::BufferLevelPalette() {
    // SMB2U_BufferLevelPalette_Main ($12F2EF; line 18980). The header's
    // first byte picks the background palette (bits 3-5, $100 bytes each
    // from the world's DATA_148000 set) and the sprite palette (bits 0-1,
    // $40 bytes from its DATA_148007 set).
    PointAtSublevelHeader_CODE_12F5D2();
    const uint8_t header = R8((static_cast<uint32_t>(LevelDataBank()) << 16) | R16(0x00D9)); // LDA ($D9),y with DB = $11, Y = 0 (a pack level's bank: LevelDataBank)
    // CODE_12F2B6: [$07] = the world's background palettes. It also
    // stores the caller's X and Y in $0D/$0E, which CODE_12F2CF below
    // overwrites before anything reads them.
    const uint8_t world = R8(Ram::Level_CurrentWorld);
    W8(Ram::Global_ScratchRAM07, R8(kDATA_148000 + world));
    W8(Ram::Global_ScratchRAM08, R8(kDATA_14800E + world));
    W8(Ram::Global_ScratchRAM09, 0x14); // DATA_148000>>16
    W8(Ram::Global_ScratchRAM0E, header);
    W8(Ram::Global_ScratchRAM0F, 0x00);
    // REP #$30
    const uint32_t bg = R8(Ram::Global_ScratchRAM07) | (R8(Ram::Global_ScratchRAM08) << 8) | (0x14u << 16);
    uint16_t y = static_cast<uint16_t>((header & 0x38) << 5);
    W16(0x04BC, (R8(Ram::Player_VaseWarpType) != 0) ? R16(bg + y) : 0x0000); // the backdrop colour
    paletteSource_.fill(0); // not in the cartridge (DebugPaletteSources)
    NotePaletteSource(0x00, bg + y, 0x100);
    for (uint16_t x = 0; x != 0x0100; x = static_cast<uint16_t>(x + 2), y = static_cast<uint16_t>(y + 2)) {
        W16(PaletteMirror::LowByte(0) + x, R16(bg + y)); // CODE_12F323
    }
    // SEP #$30
    if (header != 0x30) BufferFixedBgRows_CODE_13DD50();
    // CODE_12F33D / CODE_12F2CF: [$07] = the world's sprite palettes; the
    // X and Y it saves are the loop's leftovers, both $00 after SEP #$30.
    W8(Ram::Global_ScratchRAM0E, static_cast<uint8_t>(y));
    W8(Ram::Global_ScratchRAM0D, 0x00);
    W8(Ram::Global_ScratchRAM07, R8(kDATA_148007 + world));
    W8(Ram::Global_ScratchRAM08, R8(kDATA_148015 + world));
    W8(Ram::Global_ScratchRAM09, 0x14);
    const uint32_t spr = R8(Ram::Global_ScratchRAM07) | (R8(Ram::Global_ScratchRAM08) << 8) | (0x14u << 16);
    uint8_t ys = static_cast<uint8_t>((header & 0x03) << 6);
    NotePaletteSource(0xE0, spr + ys, 0x40);
    for (uint8_t x = 0; x != 0x40; x = static_cast<uint8_t>(x + 2), ys = static_cast<uint8_t>(ys + 2)) {
        W16(PaletteMirror::LowByte(0xE0) + x, R16(spr + ys)); // CODE_12F34F
    }
    BufferSpriteRowD0_CODE_13DC00();
    // The player's own row at $80, and the fixed rows $90-$CF.
    for (int i = 0x1E; i >= 0; i -= 2) { // CODE_12F366
        W16(PaletteMirror::LowByte(0x80) + static_cast<uint32_t>(i),
            R16(Ram::Player_CurrentCharactersPalette + static_cast<uint32_t>(i)));
    }
    NotePaletteSource(0x80, 0, 0x20);
    NotePaletteSource(0x90, kDATA_11BB1C, 0x80);
    for (int i = 0x7E; i >= 0; i -= 2) { // CODE_12F372
        W16(PaletteMirror::LowByte(0x90) + static_cast<uint32_t>(i), R16(kDATA_11BB1C + static_cast<uint32_t>(i)));
    }
    W16(PaletteMirror::LowByte(0x00), R16(0x04BC));
    W16(PaletteMirror::LowByte(0x10), R16(0x04BC));
    NotePaletteSource(0x00, 0, 2);
    NotePaletteSource(0x10, 0, 2);
    // SEP #$20
    BufferAreaSpriteRows_CODE_13E457();
    BufferVasePalette_CODE_12FF53();
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
}

void Game::BufferFixedBgRows_CODE_13DD50() {
    // CODE_13DD50 ($13DD50; line 26346): colours $00-$0F from DATA_14B9BC/
    // B9CC, except in 6-3's sublevels 3-4 and 7-2's sublevel 5.
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    const uint8_t sub = R8(Ram::Level_CurrentSublevelOfLevel);
    if (level == Def::LevelID_6_3 && (sub == 0x03 || sub == 0x04)) return; // CODE_13DD8D
    if (level == Def::LevelID_7_2 && sub == 0x05) return;
    NotePaletteSource(0x00, kDATA_14B9BC, 0x10);
    NotePaletteSource(0x08, kDATA_14B9CC, 0x10);
    for (uint32_t x = 0; x != 0x10; x += 2) { // CODE_13DD74
        W16(PaletteMirror::LowByte(0x00) + x, R16(kDATA_14B9BC + x));
        W16(PaletteMirror::LowByte(0x08) + x, R16(kDATA_14B9CC + x));
    }
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01); // SMB2U_BufferSlotMachineAndWarpZonePaletteData_CODE_13DEDC
}

void Game::BufferSpriteRowD0_CODE_13DC00() {
    // CODE_13DC00 ($13DC00; line 26262): sprite row $D0 per level
    // (DATA_14B65C), or per boss room (DATA_14B8DC).
    const uint32_t level = R8(Ram::Level_CurrentLevel);
    NotePaletteSource(0xD0, kDATA_14B65C + level * 0x20, 0x20);
    for (uint32_t y = 0; y != 0x20; y += 2) { // CODE_13DC11
        W16(PaletteMirror::LowByte(0xD0) + y, R16(kDATA_14B65C + level * 0x20 + y));
    }
    const uint8_t area = static_cast<uint8_t>(R8(kDATA_11D098 + level) + R8(Ram::Level_CurrentSublevelOfLevel));
    for (int x = 6; x >= 0; --x) { // CODE_13DC30
        if (area == R8(kDATA_138779 + static_cast<uint32_t>(x))) {
            NotePaletteSource(0xD0, kDATA_14B8DC + static_cast<uint32_t>(x) * 0x20, 0x20);
            for (uint32_t y = 0; y != 0x20; y += 2) { // CODE_13DC4A
                W16(PaletteMirror::LowByte(0xD0) + y, R16(kDATA_14B8DC + static_cast<uint32_t>(x) * 0x20 + y));
            }
            break;
        }
    }
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01); // ..._CODE_13DEDC
}

void Game::BufferAreaSpriteRows_CODE_13E457() {
    // CODE_13E457 ($13E457; line 26407): seven areas replace sprite rows
    // $10/$70 or $70 (DATA_14BF00-BF60); 6-1's generic vase does the
    // first kind too, entered from anywhere but the level entrance.
    auto rowsA = [this] { // CODE_13E49D
        NotePaletteSource(0x10, kDATA_14BF00, 0x20);
        NotePaletteSource(0x70, kDATA_14BF20, 0x20);
        for (uint32_t x = 0; x != 0x20; x += 2) {
            W16(PaletteMirror::LowByte(0x10) + x, R16(kDATA_14BF00 + x));
            W16(PaletteMirror::LowByte(0x70) + x, R16(kDATA_14BF20 + x));
        }
    };
    auto row70 = [this](uint32_t table) { // CODE_13E4B8 / CODE_13E4CC
        NotePaletteSource(0x70, table, 0x20);
        for (uint32_t x = 0; x != 0x20; x += 2) W16(PaletteMirror::LowByte(0x70) + x, R16(table + x));
    };
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    const uint8_t sub = R8(Ram::Level_CurrentSublevelOfLevel);
    for (int x = 6; x >= 0; --x) { // CODE_13E459
        if (level == kDATA_13E449[x] && sub == kDATA_13E450[x]) {
            switch (x) { // CODE_13E489: JMP (DATA_13E48F,x)
            case 2: case 3: row70(kDATA_14BF40); break;
            case 6: row70(kDATA_14BF60); break;
            default: rowsA(); break;
            }
            return;
        }
    }
    if (level == Def::LevelID_6_1 && sub == Def::SublevelID_6_1_GenericVase && R8(0x051B) == 0) rowsA();
}

void Game::BufferVasePalette_CODE_12FF53() {
    // CODE_12FF53 ($12FF4F; line 20860): 2-1's generic vase and 5-2's vase
    // take the whole background palette row $00 from DATA_14BF80, and its
    // first colour as the backdrop.
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    const uint8_t sub = R8(Ram::Level_CurrentSublevelOfLevel);
    for (int x = 1; x >= 0; --x) {
        if (level == kDATA_12FF4F[x] && sub == kDATA_12FF51[x]) {
            W16(0x04BC, R16(kDATA_14BF80));
            NotePaletteSource(0x00, kDATA_14BF80, 0x20);
            for (uint32_t i = 0; i != 0x20; i += 2) W16(PaletteMirror::LowByte(0x00) + i, R16(kDATA_14BF80 + i));
            return;
        }
    }
}

void Game::SetFixedColorAndColorMath_CODE_14D0F2() {
    // CODE_14D0F2 ($14D0F2; line 30326): the backdrop colour $04BC becomes
    // the fixed colour (and colour 0 goes black), then the layer and
    // colour-math settings: $02C4 (header flag 2) and indoor areas have
    // their own.
    const uint16_t backdrop = R16(0x04BC);
    W8(Ram::Global_FixedColorData1Mirror, static_cast<uint8_t>((backdrop & 0x1F) | 0x20));
    W8(Ram::Global_FixedColorData3Mirror, static_cast<uint8_t>((((backdrop >> 8) & 0x7C) >> 2) | 0x80));
    W8(Ram::Global_FixedColorData2Mirror, static_cast<uint8_t>(((backdrop >> 5) & 0x1F) | 0x40));
    W8(PaletteMirror::LowByte(0x00), 0x00);
    W8(PaletteMirror::HighByte(0x00), 0x00);
    NotePaletteSource(0x00, 0, 2);
    W8(Ram::Global_UpdateEntirePaletteFlag, 0x01);
    if (R8(0x02C4) != 0) { // CODE_14D15B
        W8(Ram::Global_MainScreenLayersMirror, 0x02);
        W8(Ram::Global_SubScreenLayersMirror, 0x15);
        W8(Ram::Global_ColorMathInitialSettingsMirror, 0x02);
        W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x62);
        W8(Ram::Global_FixedColorData1Mirror, 0x24);
        W8(Ram::Global_FixedColorData2Mirror, 0x44);
        W8(Ram::Global_FixedColorData3Mirror, 0x84);
        return;
    }
    if (R8(Ram::Level_IsAnInteriorAreaFlag) != 0) { // CODE_14D17F
        W8(Ram::Global_MainScreenLayersMirror, 0x15);
        W8(Ram::Global_SubScreenLayersMirror, 0x13);
        W8(Ram::Global_ColorMathInitialSettingsMirror, 0x02);
        W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x64);
        return;
    }
    // (The cartridge writes these four twice.)
    W8(Ram::Global_MainScreenLayersMirror, 0x11);
    W8(Ram::Global_SubScreenLayersMirror, 0x06);
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x02);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0x20);
}

// ===========================================================================
// The loader's graphics half, for the gate
// ===========================================================================

void Game::DebugLoadLevel(const std::vector<std::pair<uint32_t, uint8_t>>& beforeLoad) {
    // CODE_1181A8 from CODE_1181E0 to SMB2U_UploadLayer3Graphics, after
    // the terrain pass, exactly as oracle_level.run_loader runs it: the
    // sprite list (M3), the NMI enable, the VBlank wait and CODE_118890
    // are left out on both sides.
    W8(0x0768, static_cast<uint8_t>(R8(0x0768) + 1));
    const uint8_t savedBrightness = R8(0x00FE);
    for (uint8_t x : {0, 2, 4, 6}) {
        W8(0x00FE, static_cast<uint8_t>(x ^ 0x0F));
        ClearLevelBuffer_CODE_12F240();
    }
    W8(0x00FE, savedBrightness);
    DecodeAllSublevels_CODE_12F4F1();
    W8(0x0768, 0x00);

    W8(0x02B8, 0x00);
    W8(0x0776, 0x00);
    W8(Ram::Level_WaitBeforeRestoringPreviousMusicTimer, 0x00);
    W8(Ram::Player_BobombAndBrownDoorState, 0x00);
    W8(Ram::Player_DoorTypeBeingEntered, 0x00);
    W8(0x0100, 0x80);
    W8(0x0217, 0x80);
    for (const auto& [address, value] : beforeLoad) W8(address, value);
    UploadGiantTreeOrIceRockFGGraphicsHack();
    UploadLevelGraphics_CODE_1385DA();
    ClearLayer3Map16Table_CODE_14F64A();
    LoadCurrentSublevel_CODE_12FAD5();
    LoadLayer2BGHeader();
    HandleLevelDataHacks();
    Layer3Background_CODE_14F500();
    W8(Ram::Global_BGModeAndTileSizeSetting,
       R8(Ram::Level_IsAnInteriorAreaFlag) != 0
           ? static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode01Layer3Priority |
                                  Hw::BGModeAndTileSizeSetting_Mode01Enable)
           : static_cast<uint8_t>(Hw::BGModeAndTileSizeSetting_Mode01Enable));
    BufferLevelPalette();
    SetFixedColorAndColorMath_CODE_14D0F2();
    UploadBossSpriteGraphics();
    HideOam_CODE_14F9F0();
    ClearMode2TableAreaAndHideOam_CODE_14F9A0(0x80);
    UploadLayer3Graphics();
}

// ===========================================================================
// Vase interiors (M3 Unit 6's vase path)
// ===========================================================================

void Game::CopyVaseLevelData_CODE_14E425() {
    // CODE_14E425 ($14E425): the level's vase header and objects (sublevel
    // entry 4 of DATA_11D0AD/DATA_11D17F, bank $11) into $1A00, through the
    // closing $FF.
    uint8_t y = static_cast<uint8_t>(R8(kDATA_11D098 + R8(Ram::Level_CurrentLevel)) + 0x04);
    W8(Ram::Global_ScratchRAM05, R8(kDATA_11D0AD + y));
    W8(Ram::Global_ScratchRAM06, R8(kDATA_11D17F + y));
    W8(Ram::Global_ScratchRAM02, 0x1A);
    y = 0x00;
    W8(Ram::Global_ScratchRAM01, y);
    for (;; y = static_cast<uint8_t>(y + 1)) { // CODE_14E441
        // (DB = $11: ($05),y reads bank $11, ($01),y writes $11:1A00, low WRAM.)
        const uint8_t a = R8(((static_cast<uint32_t>(LevelDataBank()) << 16) | R16(Ram::Global_ScratchRAM05)) + y); // (a pack level's bank: LevelDataBank)
        W8(0x1A00 + y, a);
        if (a == 0xFF) return; // CODE_14E44C
    }
}

void Game::UploadVaseGraphics_CODE_138AAB() {
    // CODE_138AAB ($138AAB): the vase's foreground tiles to VRAM $4000.
    UploadVram(kGFX_FG_GiantTree, 0x0800, 0x4000);
}

void Game::VaseLayer2_CODE_139D53() {
    // CODE_139D53 ($139D53): the vase's Layer 2 (or 6-1's entrance vase's)
    // from its DATA_13A61D background, four rows of stripes over
    // $1000-$13FF, each uploaded as it is built.
    W8(0x0770, 0x00);
    W8(0xC4, 0x00);
    uint8_t page = 0x60;
    if (R8(Ram::Level_CurrentLevel) == Def::LevelID_6_1 && R8(0x051B) == 0) {
        Inc8(0x0770);
        page = 0x80;
    }
    W8(0xC5, page); // CODE_139D6D
    W8(0xC6, 0x7F);
    uint8_t x;
    if (R8(0x0770) == 0) {
        x = static_cast<uint8_t>(R8(kDATA_11D098 + R8(Ram::Level_CurrentLevel)) + R8(Ram::Level_CurrentSublevelOfLevel));
    } else {
        x = static_cast<uint8_t>(R8(kDATA_11D098 + 0x0F) + 0x06); // CODE_139D85
    }
    x = static_cast<uint8_t>(R8(kDATA_13A61D + x) << 1); // CODE_139D8E
    W8(Ram::Global_ScratchRAM00, R8(kDATA_13A6E5 + x));
    W8(Ram::Global_ScratchRAM01, R8(kDATA_13A6E5 + static_cast<uint8_t>(x + 1)));
    W8(Ram::Global_ScratchRAM02, 0x13); // DATA_13A701>>16
    W8(0x02D7, 0x00);
    W8(0x02D8, 0x00);
    W8(0x02DA, 0x00);
    W8(0x02D9, 0x10);
    do { // CODE_139DB4
        UpdateLayer2Tilemap(); // CODE_118B89
        VaseLayer2Row_CODE_1397F3();
    } while (R8(0x02D9) != 0x14);
    W8(0x7F0000, 0x00);
    W8(0x7F0001, 0x00);
    W8(0x7F0002, 0xFF);
    W8(Ram::Global_Layer2XPosLo, 0x00);
    W8(Ram::Global_Layer2XPosHi, 0x00);
    W8(Ram::Global_FixedColorData1Mirror, 0x20);
    W8(Ram::Global_FixedColorData2Mirror, 0x40);
    W8(Ram::Global_FixedColorData3Mirror, 0x80);
}

void Game::VaseLayer2Row_CODE_1397F3() {
    // CODE_1397F3 ($1397F3): one row of 16 blocks from [$C4] into the Layer 2
    // stripe at $7F0002 (VRAM $02D9/$02DA, 64 bytes, two tile rows): each
    // block's four words from [$00] + block*8, a blank $00BF block for $FF.
    W16(0x7F0002, R16(0x02D9));
    W16(0x7F0004, 0x8000);
    for (uint16_t x = 0; x != 0x0040; x = static_cast<uint16_t>(x + 4)) { // CODE_139806
        const uint32_t cell = (static_cast<uint32_t>(R8(0xC6)) << 16) | R16(0xC4);
        const uint8_t block = R8(cell);
        if (block != 0xFF) {
            const uint32_t words = (static_cast<uint32_t>(R8(Ram::Global_ScratchRAM02)) << 16) | R16(Ram::Global_ScratchRAM00);
            const uint16_t y = static_cast<uint16_t>(block << 3);
            W16(0x7F0006 + x, R16(words + y));
            W16(0x7F0008 + x, R16(words + y + 2));
            W16(0x7F0046 + x, R16(words + y + 4));
            W16(0x7F0048 + x, R16(words + y + 6));
        } else {
            for (uint32_t off : {0x06u, 0x08u, 0x46u, 0x48u}) W16(0x7F0000 + off + x, 0x00BF); // CODE_139834
        }
        W16(0xC4, static_cast<uint16_t>(R16(0xC4) + 1)); // CODE_139847
    }
    W16(0x7F0086, 0xFFFF);
    const uint16_t vram = static_cast<uint16_t>(((R8(0x02D9) << 8) | R8(0x02DA)) + 0x0040);
    W8(0x02D9, static_cast<uint8_t>(vram >> 8));
    W8(0x02DA, static_cast<uint8_t>(vram));
}

void Game::VaseLayer3_CODE_14F666() {
    // CODE_14F666 ($14F666): the vase's Layer 3 -- a random area's blocks
    // (2-1's vase: its patches only) -- four rows of stripes over
    // $5000-$53FF. Not in 2-3's vases, nor 6-1's but its entrance's.
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    if (level == Def::LevelID_2_3) return;
    if (level == Def::LevelID_6_1 && R8(0x0770) == 0) return;
    W8(0x0771, 0x01); // CODE_14F679
    // CODE_14F759: screen 4's last rows of the Layer 3 Map16 table cleared
    // ($7FC3C0-$7FC4AF), [$C4] left pointing there.
    W8(0xC4, 0xC0);
    W8(0xC5, 0xC3);
    W8(0xC6, 0x7F);
    for (int y = 0xEE; y >= 0; y -= 2) W16(0x7FC3C0 + y, 0x0000);
    if (level == Def::LevelID_2_1) {
        PointAtLayer3Map16_CODE_14F634(0x00);
        W8(0x074E, static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x07) << 2));
    } else {
        Layer3Layout_CODE_14F538(true); // JSR CODE_14F555, its random-area entry
    }
    Layer3Patches_CODE_14F777(); // CODE_14F699
    W8(0xC4, 0xC0);
    W8(0xC5, 0xC3);
    W8(0xC6, 0x7F);
    W8(Ram::Global_ScratchRAM00, R8(kDATA_159233));
    W8(Ram::Global_ScratchRAM01, R8(kDATA_159233 + 1));
    W8(Ram::Global_ScratchRAM02, 0x15); // DATA_159237>>16
    W8(0x02D7, 0x00);
    W8(0x02D8, 0x00);
    W8(0x02DA, 0x00);
    W8(0x02D9, 0x50);
    do { // CODE_14F6C9
        UpdateLayer3Tilemap();
        VaseLayer3Row_CODE_14F6F8();
    } while (R8(0x02D9) != 0x54);
    W8(Ram::Global_Layer3BGStripeImageUploadIndexLo, 0x00);
    W8(Ram::Global_Layer3BGStripeImageUploadIndexHi, 0x00);
    W8(Ram::Global_Layer3TilemapStripeImageUploadTable, 0xFF);
    W8(Ram::Global_Layer3XPosLo, 0x00);
    W8(Ram::Global_Layer3XPosHi, 0x00);
    W8(Ram::Global_Layer3YPosLo, 0x00);
    W8(Ram::Global_Layer3YPosHi, 0x01);
    W8(0x0771, 0x00);
}

void Game::VaseLayer3Row_CODE_14F6F8() {
    // CODE_14F6F8 ($14F6F8): CODE_1397F3's Layer 3 twin, into the Layer 3
    // stripe at $7F0802 (no blank block).
    const uint32_t table = Ram::Global_Layer3TilemapStripeImageUploadTable;
    W16(table, R16(0x02D9));
    W16(table + 0x02, 0x8000);
    for (uint16_t x = 0; x != 0x0040; x = static_cast<uint16_t>(x + 4)) { // CODE_14F70B
        const uint8_t block = R8((static_cast<uint32_t>(R8(0xC6)) << 16) | R16(0xC4));
        const uint32_t words = (static_cast<uint32_t>(R8(Ram::Global_ScratchRAM02)) << 16) | R16(Ram::Global_ScratchRAM00);
        const uint16_t y = static_cast<uint16_t>(block << 3);
        W16(table + 0x04 + x, R16(words + y));
        W16(table + 0x06 + x, R16(words + y + 2));
        W16(table + 0x44 + x, R16(words + y + 4));
        W16(table + 0x46 + x, R16(words + y + 6));
        W16(0xC4, static_cast<uint16_t>(R16(0xC4) + 1));
    }
    W16(table + 0x84, 0xFFFF);
    const uint16_t vram = static_cast<uint16_t>(((R8(0x02D9) << 8) | R8(0x02DA)) + 0x0040);
    W8(0x02D9, static_cast<uint8_t>(vram >> 8));
    W8(0x02DA, static_cast<uint8_t>(vram));
}

void Game::VaseWindowColours_CODE_14D8EC() {
    // CODE_14D8EC ($14D8EC): the vase window's colour math -- the backdrop
    // the old fixed colour, the new one dark ($0A, or $05 in 2-3's and
    // 6-1's sand vases) -- and all four layers on.
    W8(Ram::Global_ColorMathInitialSettingsMirror, 0x20);
    W8(Ram::Global_ColorMathSelectAndEnableMirror, 0xA6);
    W8(Ram::Global_BG1And2WindowMaskSettingsMirror, 0x00);
    W8(Ram::Global_BG3And4WindowMaskSettingsMirror, 0x00);
    W8(Ram::Global_ObjectAndColorWindowSettingsMirror, 0x30);
    const uint16_t blue = static_cast<uint16_t>((R8(Ram::Global_FixedColorData3Mirror) & 0x1F) << 10);
    const uint16_t green = static_cast<uint16_t>((R8(Ram::Global_FixedColorData2Mirror) & 0x1F) << 5);
    W16(Ram::Global_ScratchRAM00, static_cast<uint16_t>(blue | green));
    W16(PaletteMirror::LowByte(0), static_cast<uint16_t>((R8(Ram::Global_FixedColorData1Mirror) & 0x1F) | blue | green));
    uint8_t x = 0x0A;
    const uint8_t level = R8(Ram::Level_CurrentLevel);
    bool dark = level == Def::LevelID_2_3;
    if (!dark && level == Def::LevelID_6_1) {
        const uint8_t sub = R8(Ram::Level_CurrentSublevelOfLevel);
        dark = sub == Def::SublevelID_6_1_SandyVase || sub == Def::SublevelID_6_1_SandyVaseWithPhanto ||
               (sub == Def::SublevelID_6_1_GenericVase && R8(0x051B) != 0);
    }
    if (dark) x = 0x05; // CODE_14D948
    W8(Ram::Global_FixedColorData1Mirror, static_cast<uint8_t>(x | 0x20)); // CODE_14D94A
    W8(Ram::Global_FixedColorData2Mirror, static_cast<uint8_t>(x | 0x40));
    W8(Ram::Global_FixedColorData3Mirror, static_cast<uint8_t>(x | 0x80));
    W8(Ram::Global_MainScreenLayersMirror, 0x17);
    Inc8(Ram::Global_UpdateEntirePaletteFlag);
}

} // namespace Games::SMB2U
