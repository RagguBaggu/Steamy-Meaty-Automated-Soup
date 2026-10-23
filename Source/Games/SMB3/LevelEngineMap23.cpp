// The level engine's routines, $2380AB-$238EFC (M6, the map; see LevelEngine.h):
// CODE_2380AB, the map engine's frame -- the map music, the auto-move
// timer, the pause (Start) and the item inventory (X/Y), the map scroll
// between screens, and the processes (DATA_238276: the "WORLD n" box, the
// kick back to the last level, a cleared level's tile reveals and the
// Hammer Bros' move, the normal walk, the hand); the player on the map
// (CODE_238C27: his two OAM tiles, the other player's token, the map
// sprites); the scroll's column copies (CODE_238891); and the tile lookups
// the walk uses.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. This region sits at its labels' names,
// except the process table DATA_238275, which is at $238276.
//
// CODE_238226 branches to CODE_23823E inside CODE_23822B, a label the
// generator did not split off, so both routines carry that tail (the
// `Tail23823E` lambda in each, the same code).

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/EnhancedSaveMap.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $21.
constexpr uint32_t kDATA_218200 = 0x218200;  // the Map16 page pointers per screen
constexpr uint32_t kDATA_218AFF = 0x218AFF;  // the map scroll's X step, low (per $25)
constexpr uint32_t kDATA_218B01 = 0x218B01;  // and high
constexpr uint32_t kWorldMapMusic = 0x218B03;  // the map music per world
constexpr uint32_t kWorld5CloudSpriteOAMData = 0x218B0C;
constexpr uint32_t kDATA_218B14 = 0x218B14;  // the "WORLD n" box's player OAM entry
constexpr uint32_t kDATA_218B18 = 0x218B18;  // and its tile per power-up (+7 for Luigi)
constexpr uint32_t kOverworldEventTileStripeImageHeaderByte1 = 0x218B2A;
constexpr uint32_t kOverworldEventTileStripeImageHeaderByte2 = 0x218B3B;
constexpr uint32_t kOverworldEventTileClearFlags = 0x218B4C;
constexpr uint32_t kOverworldEventTileStripeImageTileData = 0x218B6E;
constexpr uint32_t kOverworldEventTileYPos = 0x218BF6;
constexpr uint32_t kOverworldEventTileXPos = 0x218C07;
constexpr uint32_t kOverworldEventMap16TileIDs = 0x218C18;
constexpr uint32_t kOverworldEventIndexes = 0x218C29;
constexpr uint32_t kDATA_218C49 = 0x218C49;  // the first event index per world
constexpr uint32_t kDATA_218C5A = 0x218C5A;  // CODE_2388A6's column step
constexpr uint32_t kDATA_218C97 = 0x218C97;  // CODE_238956's column step
constexpr uint32_t kDATA_218C9B = 0x218C9B;  // the walk's Y step per direction
constexpr uint32_t kDATA_218CA4 = 0x218CA4;  // X step, low
constexpr uint32_t kDATA_218CAD = 0x218CAD;  // X step, high
constexpr uint32_t kDATA_218CD9 = 0x218CD9;  // the enterable tiles
constexpr uint32_t kMaxOverworldScreenXPos = 0x218D04;
constexpr uint32_t kDATA_218D0C = 0x218D0C;  // the map player's tiles, Mario
constexpr uint32_t kDATA_218D30 = 0x218D30;  // and Luigi
constexpr uint32_t kDATA_218D54 = 0x218D54;  // and their properties
constexpr uint32_t kDATA_218D78 = 0x218D78;  // the M/L token's tile per player
constexpr uint32_t kDATA_218D7A = 0x218D7A;  // and its property
constexpr uint32_t kDATA_218D80 = 0x218D80;  // the $5A animation's tiles
constexpr uint32_t kDATA_218D84 = 0x218D84;  // and properties
constexpr uint32_t kWorld9PipeNumbersOAMData = 0x218D98;
constexpr uint32_t kDATA_218DB4 = 0x218DB4;  // the four d-pad directions
constexpr uint32_t kDATA_218DB8 = 0x218DB8;  // the direction that walks back
constexpr uint32_t kDATA_218DBC = 0x218DBC;  // the passable tiles' lists, per direction
constexpr uint32_t kDATA_218DE8 = 0x218DE8;  // the drawbridge tile per direction
constexpr uint32_t kDATA_218DEC = 0x218DEC;  // and the state it needs
constexpr uint32_t kDATA_218DF0 = 0x218DF0;  // the canoe check's Y offset per direction
constexpr uint32_t kDATA_218DF4 = 0x218DF4;  // X offset, low
constexpr uint32_t kDATA_218DF8 = 0x218DF8;  // X offset, high
constexpr uint32_t kDATA_218DFC = 0x218DFC;  // CODE_238EFC's Y offset per direction
constexpr uint32_t kDATA_218E00 = 0x218E00;  // X offset, high
constexpr uint32_t kDATA_218E04 = 0x218E04;  // X offset, low
constexpr uint32_t kCODE_21CE5A = 0x21CE5A;  // the Map16 tile data pointer per tileset (low 16)
constexpr uint32_t kCODE_21CE80 = 0x21CE80;  // and bank
// Bank $23.
constexpr uint32_t kDATA_238276 = 0x238276;  // DATA_238275: the processes
constexpr uint32_t kDATA_2382CC = 0x2382CC;
constexpr uint32_t kDATA_2387E0 = 0x2387E0;  // the reveal's flash colours
constexpr uint32_t kDATA_238898 = 0x238898;
constexpr uint32_t kDATA_238EF9 = 0x238EF9;  // CODE_238EFC's remapped tiles
// Bank $29.
constexpr uint32_t kDATA_29C7E3 = 0x29C7E3;  // the player palettes' source addresses
constexpr uint32_t kDATA_29C81D = 0x29C81D;  // their index per player

constexpr uint32_t Xd(uint32_t i) { return OAMBuffer::XDisp(i); }
constexpr uint32_t Yd(uint32_t i) { return OAMBuffer::YDisp(i); }
constexpr uint32_t Tl(uint32_t i) { return OAMBuffer::Tile(i); }
constexpr uint32_t Pr(uint32_t i) { return OAMBuffer::Prop(i); }
constexpr uint32_t Sz(uint32_t i) { return OAMTileSizeBuffer::Slot(i); }

} // namespace

// CODE_2380AB ($2380AB; line 27559): the map engine's frame.
void LevelEngine::CODE_2380AB() {
    SMB3_DrawWorld5CloudSprite_Main();
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x0D);
    if (!Z()) goto CODE_23810B;
    Ldx(Ram::Global_CurrentWorld);
    Ldy(kWorldMapMusic + x);
    Cpx(0x04);
    StyleZ(kFeatureCloudMusic);
    if (!Z()) goto CODE_2380C9;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    if (Z()) goto CODE_2380C9;
    LdyImm(Def::OverworldMusic_CloudBonusRoom);
CODE_2380C9:
    Lda(Ram::Overworld_ActiveMusicBoxFlag);
    if (Z()) goto CODE_2380D0;
    LdyImm(Def::OverworldMusic_MusicBox);
CODE_2380D0:
    Lda(0x1206);
    if (!N()) goto CODE_2380E0;
    Cmp(Def::LevelMusic_LowerVolumeCommand);
    if (Z()) goto CODE_2380E0;
    Cmp(Def::LevelMusic_RestoreVolumeCommand);
    if (Z()) goto CODE_2380E0;
    Sty(Ram::Global_MusicCh1);
CODE_2380E0:
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_MovementTimer + x);
    if (!Z()) goto CODE_238102;
    Lda(Ram::Overworld_AutoMoveWhenDirectionHeldTimer + x);
    Cmp(0x18);
    if (Z()) goto CODE_2380F8;
    Lda(Ram::Overworld_AutoMoveWhenDirectionHeldTimer + x);
    Ina();
    Sta(Ram::Overworld_AutoMoveWhenDirectionHeldTimer + x);
CODE_2380F8:
    Lda(Ram::Global_ControllerHold1);
    if (!Z()) goto CODE_238102;
    LdaImm(0xFF);
    Sta(Ram::Overworld_AutoMoveWhenDirectionHeldTimer + x);
CODE_238102:
    Lda(Ram::Overworld_CurrentWarpWhistleState);
    if (Z()) goto CODE_23810B;
    CODE_29A833();
    return;
CODE_23810B:
    Lda(Ram::Overworld_ScrollMapTimer);
    if (Z()) goto CODE_238113;
    CODE_2381ED();
    return;
CODE_238113:
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_MovementTimer + x);
    if (Z()) goto CODE_23811D;
    CODE_238226();
    return;
CODE_23811D:
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x0D);
    if (Z()) goto CODE_238127;
    CODE_238226();
    return;
CODE_238127:
    Lda(0x0349);
    if (Z()) goto CODE_238132;
    DecM(0x0349);
    CODE_23818F();
    return;
CODE_238132:
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x08);
    StyleZ(kFeatureWarpZone);
    if (Z()) { CODE_23818F(); return; }
    Lda(Ram::Level_PauseMenuStatus);
    Cmp(0x01);
    if (Z()) { CODE_23818F(); return; }
    Cmp(0x03);
    if (Z()) { CODE_23818F(); return; }
    Lda(Ram::Global_ControllerPress1);
    And(Joy::Start >> 8);
    if (Z()) { CODE_23818F(); return; }
    Lda(Ram::Level_PauseMenuStatus);
    if (!Z()) goto CODE_238177;
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) goto CODE_238175;
    LdaImm(0x04);
    Sta(0x0291);
    CODE_2AF9A9();
    LdaImm(0x03);
    Sta(Ram::Global_BG1And2WindowMaskSettingsMirror);
CODE_238162:
    CODE_2AFA63();
    CODE_20804D();
    Lda(0x1050);
    if (!N()) goto CODE_238162;
    Stz(0x1050);
    Stz(Ram::Global_HDMAEnableMirror);
CODE_238175:
CODE_238177:
    CODE_29EBB7();
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) { CODE_23818F(); return; }
    LdaImm(0x13);
    Sta(Ram::Global_MainScreenLayersMirror);
    LdaImm(0x23);
    Sta(Ram::Global_BG1And2WindowMaskSettingsMirror);
    LdaImm(0x33);  // not in the Japanese builds
    Sta(Ram::Global_ObjectAndColorWindowSettingsMirror);
    CODE_23818F();
}

// CODE_23818F ($23818F; line 27671): the pause menu's frame, or (unpaused)
// X/Y opening and closing the item inventory.
void LevelEngine::CODE_23818F() {
    Lda(Ram::Level_PauseMenuStatus);
    if (Z()) goto CODE_2381D1;
    CODE_29EBF7();
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) goto CODE_2381CF;
    Lda(Ram::Level_PauseMenuStatus);
    if (!Z()) goto CODE_2381CF;
    LdaImm(0x05);
    Sta(0x0291);
    CODE_2AF9A9();
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) goto CODE_2381BF;
    LdaImm(0x23);
    Sta(Ram::Global_BG1And2WindowMaskSettingsMirror);
    LdaImm(0x03);
    Sta(Ram::Global_BG3And4WindowMaskSettingsMirror);
    LdaImm(0x30);
    Sta(Ram::Global_ObjectAndColorWindowSettingsMirror);
CODE_2381BF:
    CODE_2AFA63();
    CODE_20804D();
    Lda(0x1050);
    if (!N()) goto CODE_2381BF;
    Stz(0x1050);
CODE_2381CF:
    CODE_238226();
    return;
CODE_2381D1:
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerPress2P1 + y);
    OraM(Ram::Global_ControllerPress1);
    And(Joy::X | (Joy::Y >> 8));
    if (Z()) { CODE_238226(); return; }
    LdaImm(Def::Define_SMAS_Sound0063_OverworldSwitchBlockEjection);
    Sta(Ram::Global_SoundCh3);
    Lda(Ram::Global_OpenReserveBoxFlag);
    Eor(0x01);
    Sta(Ram::Global_OpenReserveBoxFlag);
    CODE_238C1B();
}

// CODE_2381ED ($2381ED; line 27712): the map scrolling to the next screen
// ($0710 frames, two per frame), then the column copies (CODE_238891).
void LevelEngine::CODE_2381ED() {
    Lda(0x0417);
    if (Z()) goto CODE_2381F9;
    CODE_238891();
    CODE_238C1B();
    return;
CODE_2381F9:
    Ldy(0x25);
    Lda(0x0210);
    Clc();
    AdcM(kDATA_218AFF + y);
    Sta(0x0210);
    Sta(0xB7);
    Lda(0x0211);
    AdcM(kDATA_218B01 + y);
    Sta(0x0211);
    Sta(0x12);
    CODE_2097BA();
    CODE_209D1F();
    CODE_238DD7();
    DecM(Ram::Overworld_ScrollMapTimer);
    DecM(Ram::Overworld_ScrollMapTimer);
    if (Z()) { CODE_23822B(); return; }
    CODE_238226();
}

// CODE_238226 ($238226; line 27735): with a column copy pending, into
// CODE_23822B; otherwise CODE_23822B's tail (CODE_23823E).
void LevelEngine::CODE_238226() {
    // CODE_23823E (line 27745), CODE_23822B's tail: the map sprites back at
    // their initial places when slot 0 is at Y 0, then the process.
    auto Tail23823E = [&]() {
        Lda(Ram::Overworld_OWSpr_YPosLo);
        if (!Z()) goto CODE_238269;
        LdyImm(0x0D);
    CODE_238245:
        Lda(Ram::Overworld_OWSpr_InitialYPosLo + y);
        Sta(Ram::Overworld_OWSpr_YPosLo + y);
        Lda(Ram::Overworld_OWSpr_InitialXPosHi + y);
        Sta(Ram::Overworld_OWSpr_XPosHi + y);
        Lda(Ram::Overworld_OWSpr_InitialXPosLo + y);
        Sta(Ram::Overworld_OWSpr_XPosLo + y);
        Lda(Ram::Overworld_OWSpr_SpriteID + y);
        Cmp(Def::SpriteID_OWSpr10_Canoe);
        if (C()) goto CODE_238266;
        Lda(Ram::Global_RandomByte02 + y);
        And(0x03);
        Sta(0x052D + y);
    CODE_238266:
        Dey();
        if (!N()) goto CODE_238245;
    CODE_238269:
        Lda(Ram::Level_PauseMenuStatus);
        if (Z()) goto CODE_23826F;
        return;
    CODE_23826F:
        Lda(Ram::Overworld_CurrentProcess);
        switch (const uint8_t i = ExecutePtrLong(kDATA_238276); i) {
            case 0x00: CODE_2382C5(); return;
            case 0x01: CODE_238631(); return;
            case 0x02: CODE_29AC7A(); return;
            case 0x03: CODE_29ADFC(); return;
            case 0x04: CODE_29AE52(); return;
            case 0x05: CODE_29AEAA(); return;
            case 0x06: CODE_23863B(); return;
            case 0x07: CODE_29AF05(); return;
            case 0x08: CODE_238652(); return;
            case 0x09: CODE_29B17F(); return;
            case 0x0A: CODE_23863B(); return;
            case 0x0B: CODE_2387E4(); return;
            case 0x0C: CODE_23882E(); return;
            case 0x0D: CODE_238A4E(); return;
            case 0x0E: CODE_29A9AE(); return;
            default: DispatchOverrun("DATA_238275", i);
        }
    };

    Lda(0x0417);
    if (Z()) { Tail23823E(); return; }
    CODE_23822B();
}

// CODE_23822B ($23822B; line 27738): the column copy, then (when it is
// done) $0728 = 1; otherwise the process.
void LevelEngine::CODE_23822B() {
    // CODE_23823E (line 27745): the same tail as CODE_238226's.
    auto Tail23823E = [&]() {
        Lda(Ram::Overworld_OWSpr_YPosLo);
        if (!Z()) goto CODE_238269;
        LdyImm(0x0D);
    CODE_238245:
        Lda(Ram::Overworld_OWSpr_InitialYPosLo + y);
        Sta(Ram::Overworld_OWSpr_YPosLo + y);
        Lda(Ram::Overworld_OWSpr_InitialXPosHi + y);
        Sta(Ram::Overworld_OWSpr_XPosHi + y);
        Lda(Ram::Overworld_OWSpr_InitialXPosLo + y);
        Sta(Ram::Overworld_OWSpr_XPosLo + y);
        Lda(Ram::Overworld_OWSpr_SpriteID + y);
        Cmp(Def::SpriteID_OWSpr10_Canoe);
        if (C()) goto CODE_238266;
        Lda(Ram::Global_RandomByte02 + y);
        And(0x03);
        Sta(0x052D + y);
    CODE_238266:
        Dey();
        if (!N()) goto CODE_238245;
    CODE_238269:
        Lda(Ram::Level_PauseMenuStatus);
        if (Z()) goto CODE_23826F;
        return;
    CODE_23826F:
        Lda(Ram::Overworld_CurrentProcess);
        switch (const uint8_t i = ExecutePtrLong(kDATA_238276); i) {
            case 0x00: CODE_2382C5(); return;
            case 0x01: CODE_238631(); return;
            case 0x02: CODE_29AC7A(); return;
            case 0x03: CODE_29ADFC(); return;
            case 0x04: CODE_29AE52(); return;
            case 0x05: CODE_29AEAA(); return;
            case 0x06: CODE_23863B(); return;
            case 0x07: CODE_29AF05(); return;
            case 0x08: CODE_238652(); return;
            case 0x09: CODE_29B17F(); return;
            case 0x0A: CODE_23863B(); return;
            case 0x0B: CODE_2387E4(); return;
            case 0x0C: CODE_23882E(); return;
            case 0x0D: CODE_238A4E(); return;
            case 0x0E: CODE_29A9AE(); return;
            default: DispatchOverrun("DATA_238275", i);
        }
    };

    CODE_238891();
    CODE_238C1B();
    Lda(0x0417);
    if (!Z()) { Tail23823E(); return; }
    LdaImm(0x01);
    Sta(0x0728);
}

// SMB3_DrawWorld5CloudSprite_Main ($2382A3; line 105610): world 5's cloud
// (OAM $14-$15) while the player is on its sky half.
void LevelEngine::SMB3_DrawWorld5CloudSprite_Main() {
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x04);
    StyleZ(kFeatureSkyLook);
    if (!Z()) return;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    if (Z()) return;
    LdyImm(0x07);
    do {
        Lda(kWorld5CloudSpriteOAMData + y);
        Sta(Xd(0x14) + y);
        Dey();
    } while (!N());
    LdaImm(0x02);
    Sta(Sz(0x14));
    Sta(Sz(0x15));
}

// CODE_2382C5 ($2382C5; line 27799): process 0, the "WORLD n" box, by $0728.
void LevelEngine::CODE_2382C5() {
    Lda(0x0728);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_2382CC); i) {
        case 0x00: CODE_2382D2(); return;
        case 0x01: CODE_238338(); return;
        case 0x02: CODE_2383D1(); return;
        default: DispatchOverrun("DATA_2382CC", i);
    }
}

// CODE_2382D2 ($2382D2; line 27808): the box's $80-frame hold.
void LevelEngine::CODE_2382D2() {
    CODE_238306();
    Lda(0x0711);
    if (!Z()) goto CODE_2382E3;
    LdaImm(0x80);  // $68 in the PAL builds
    Sta(0x0711);
    CODE_2AF800();
CODE_2382E3:
    DecM(0x0711);
    if (!Z()) goto CODE_2382EE;
    IncM(0x0285);
    IncM(0x0728);
CODE_2382EE:
    CODE_2AF867();
}

// CODE_238306 ($238306; line 27848): the box's player (OAM $21).
void LevelEngine::CODE_238306() {
    LdyImm(0x03);
    do {
        Lda(kDATA_218B14 + y);
        Sta(Xd(0x21) + y);
        Dey();
    } while (!N());
    Ldx(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_238329;
    LdyImm(0x03);
    Lda(Xd(0x21) + y);
    Ora(0x01);
    Sta(Xd(0x21) + y);
    Lda(0x0747 + x);
    Clc();
    Adc(0x07);
    Tay();
    goto CODE_23832C;
CODE_238329:
    Ldy(0x0747 + x);
CODE_23832C:
    Lda(kDATA_218B18 + y);
    Sta(Tl(0x21));
    LdaImm(0x02);
    Sta(Sz(0x21));
}

// CODE_238338 ($238338; line 27878).
void LevelEngine::CODE_238338() {
    CODE_2AF867();
}

// CODE_2383D1 ($2383D1; line 27967): the box closing; then process 1.
void LevelEngine::CODE_2383D1() {
    CODE_29B9D1();
    Lda(0x0059);
    if (!Z()) return;
    IncM(Ram::Overworld_CurrentProcess);
    Stz(0x0728);
    CODE_238C27();
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) return;
    LdaImm(0x03);
    Sta(0x0291);
    CODE_2AF9A9();
}

// CODE_238631 ($238631; line 28287): process 1 -> the normal walk.
void LevelEngine::CODE_238631() {
    LdaImm(0x0D);
    Sta(Ram::Overworld_CurrentProcess);
    CODE_238C1B();
}

// CODE_23863B ($23863B; line 28295): processes 6 and $0A, a $0E-frame wait.
void LevelEngine::CODE_23863B() {
    Lda(0x0711);
    if (!Z()) goto CODE_238645;
    LdaImm(0x0E);
    Sta(0x0711);
CODE_238645:
    DecM(0x0711);
    if (!Z()) goto CODE_23864D;
    IncM(Ram::Overworld_CurrentProcess);
CODE_23864D:
    CODE_238C1B();
}

// CODE_238652 ($238652; line 28310): process 8, a cleared level's tile
// reveals ($0746 of them): the flash, the stripe, the cleared bit and the
// Map16 tile.
void LevelEngine::CODE_238652() {
    Lda(0x20);
    if (Z()) goto CODE_238659;
    CODE_238758();
    return;
CODE_238659:
    Lda(0x0746);
    if (!Z()) goto CODE_238661;
    CODE_238785();
    return;
CODE_238661:
    Lda(0x0711);
    if (!Z()) goto CODE_23866B;
    LdaImm(0x20);
    Sta(0x0711);
CODE_23866B:
    CODE_23878D();
    Lda(0x0711);
    if (Z()) goto CODE_238679;
    CODE_238C1B();
    return;
CODE_238679:
    DecM(0x0746);
    LdaImm(Def::Define_SMAS_Sound0063_OverworldTileReveal);
    Sta(Ram::Global_SoundCh3);
    Ldy(Ram::Global_CurrentWorld);
    Lda(kDATA_218C49 + y);
    Clc();
    AdcM(0x0746);
    Tay();
    Lda(kOverworldEventIndexes + y);
    Sta(0x0746);
    LdaImm(0x01);
    Sta(0x20);
    Ldy(Ram::Global_StripeImageUploadIndexLo);
    Ldx(0x0746);
    Lda(kOverworldEventTileStripeImageHeaderByte1 + x);
    Sta(0x0A);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    Lda(kOverworldEventTileStripeImageHeaderByte2 + x);
    Sta(0x0B);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    LdaImm(0x00);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    LdaImm(0x03);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    Lda(0x0746);
    Asl();
    Asl();
    Asl();
    Tax();
    Rep(0x20);
    Lda(kOverworldEventTileStripeImageTileData + x);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    Iny();
    Lda(kOverworldEventTileStripeImageTileData + 0x02 + x);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    Iny();
    Lda(0x0A);
    Clc();
    Adc(0x2000);
    Sta(0x0A);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    Iny();
    LdaImm(0x0300);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    Iny();
    Lda(kOverworldEventTileStripeImageTileData + 0x04 + x);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    Iny();
    Lda(kOverworldEventTileStripeImageTileData + 0x06 + x);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Iny();
    Iny();
    Sep(0x20);
    LdaImm(0xFF);
    Sta(StripeImageUploadTable::LowByte(0) + y);
    Sty(Ram::Global_StripeImageUploadIndexLo);
    Lda(0x0746);
    Asl();
    Tay();
    Lda(kOverworldEventTileClearFlags + y);
    Sta(0x0A);
    Iny();
    Lda(kOverworldEventTileClearFlags + y);
    Sta(0x0B);
    Ldy(0x0A);
    wideHalf_ = 0; // (a wide pack map's bitmap: ClearsAt)
    Lda(ClearsAt(y));
    AndM(0x0B);
    if (!Z()) { CODE_238780(); return; }
    Lda(ClearsAt(y));
    OraM(0x0B);
    Sta(ClearsAt(y));
    Lda(ClearsOtherAt(y));
    OraM(0x0B);
    Sta(ClearsOtherAt(y));
    Ldx(0x0746);
    Lda(kOverworldEventTileXPos + x);
    And(0x0F);
    Asl();
    Tay();
    Lda(kDATA_218200 + y);
    Clc();
    Adc(0xF0);
    Sta(0x0D);
    Lda(kDATA_218200 + 0x01 + y);
    Adc(0x00);
    Sta(0x0E);
    LdaImm(0x7E);
    Sta(0x0F);
    Lda(kOverworldEventTileXPos + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(kOverworldEventTileYPos + x);
    Tay();
    Lda(kOverworldEventMap16TileIDs + x);
    StaLongY(0x0D);
    CODE_238758();
}

// CODE_238758 ($238758; line 28439): the reveal's poof, every fourth frame
// one step, five steps.
void LevelEngine::CODE_238758() {
    Lda(Ram::Global_FrameCounter);
    And(0x03);
    if (!Z()) goto CODE_238766;
    IncM(0x20);
    Lda(0x20);
    Cmp(0x05);
    if (Z()) { CODE_238780(); return; }
CODE_238766:
    Ldy(0x0746);
    Lda(kOverworldEventTileYPos + y);
    Sta(0x00);
    Lda(kOverworldEventTileXPos + y);
    And(0xF0);
    Sta(0x01);
    Ldy(0x20);
    CODE_29B11F();
    CODE_238C1B();
}

// CODE_238780 ($238780; line 28459): the reveals done.
void LevelEngine::CODE_238780() {
    Stz(0x0746);
    Stz(0x20);
    CODE_238785();
}

// CODE_238785 ($238785; line 28462): the next process.
void LevelEngine::CODE_238785() {
    IncM(Ram::Overworld_CurrentProcess);
    CODE_238C1B();
}

// CODE_23878D ($23878D; line 28467): the reveal's screen flash (colour 0
// black/white every four frames, on the colour-math layers).
void LevelEngine::CODE_23878D() {
    Lda(0x0711);
    And(0x1F);
    if (!Z()) goto CODE_2387B2;
    LdaImm(0x12);
    Sta(Ram::Global_MainScreenLayersMirror);
    LdaImm(0x01);
    Sta(Ram::Global_SubScreenLayersMirror);
    LdaImm(0x02);
    Sta(Ram::Global_ColorMathInitialSettingsMirror);
    LdaImm(0x20);
    Sta(Ram::Global_ColorMathSelectAndEnableMirror);
    Lda(Ram::Overworld_EnableDarknessFlag);
    if (Z()) goto CODE_2387B2;
    LdaImm(0x01);
    Sta(Ram::Global_SubScreenWindowMaskMirror);
CODE_2387B2:
    Lda(0x0711);
    And(0x04);
    Lsr();
    Tax();
    Rep(0x20);
    Lda(kDATA_2387E0 + x);
    Sta(PaletteMirror::LowByte(0x00));
    Sep(0x20);
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
    DecM(0x0711);
    if (!Z()) return;
    LdaImm(0x17);
    Sta(Ram::Global_MainScreenLayersMirror);
    Stz(Ram::Global_SubScreenLayersMirror);
    Stz(Ram::Global_ColorMathInitialSettingsMirror);
    Stz(Ram::Global_ColorMathSelectAndEnableMirror);
    Stz(Ram::Global_SubScreenWindowMaskMirror);
}

// CODE_2387E4 ($2387E4; line 28510): process $0B, waiting for the map
// sprites to finish moving, then their new resting places.
void LevelEngine::CODE_2387E4() {
    Lda(0x7E396D);
    if (Z()) goto CODE_2387F4;
    LdaImm(0x0C);
    Sta(Ram::Overworld_CurrentProcess);
    CODE_238C1B();
    return;
CODE_2387F4:
    CODE_238C1B();
    LdyImm(0x0D);
CODE_2387FA:
    Lda(0x053C + y);
    if (!Z()) return;
    Dey();
    if (!N()) goto CODE_2387FA;
    LdaImm(0x08);
    Sta(0x053C);
    IncM(Ram::Overworld_CurrentProcess);
    LdyImm(0x0D);
CODE_23880C:
    Lda(Ram::Overworld_OWSpr_YPosLo + y);
    Clc();
    Adc(0x08);
    And(0xF0);
    Sta(Ram::Overworld_OWSpr_InitialYPosLo + y);
    Lda(Ram::Overworld_OWSpr_XPosLo + y);
    Clc();
    Adc(0x08);
    And(0xF0);
    Sta(Ram::Overworld_OWSpr_InitialXPosLo + y);
    Lda(Ram::Overworld_OWSpr_XPosHi + y);
    Adc(0x00);
    Sta(Ram::Overworld_OWSpr_InitialXPosHi + y);
    Dey();
    if (!N()) goto CODE_23880C;
}

// CODE_23882E ($23882E; line 28551): process $0C, the hand-over to the
// next player (or back to the walk).
void LevelEngine::CODE_23882E() {
    Lda(0x0711);
    if (!Z()) goto CODE_238838;
    LdaImm(0x08);
    Sta(0x0711);
CODE_238838:
    DecM(0x0711);
    if (!Z()) goto CODE_23887F;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Stz(Ram::Global_ControllerHold1P1);
    Stz(Ram::Global_ControllerPress1P1);
    Stz(Ram::Global_ControllerHold1P2);
    Stz(Ram::Global_ControllerPress1P2);
    LdaImm(0xFF);
    Sta(Ram::Overworld_AutoMoveWhenDirectionHeldTimer + x);
    Lda(0x7E396D);
    if (!Z()) goto CODE_238879;
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x02);
    StyleZ(kFeatureDrawbridges);
    if (!Z()) goto CODE_238863;
    Lda(Ram::Overworld_DrawbridgeState);
    Eor(0x01);
    Sta(Ram::Overworld_DrawbridgeState);
CODE_238863:
    Lda(0x072B);
    Cmp(0x01);
    if (Z()) goto CODE_238879;
    Ldx(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x01);
    Sta(0x073F + x);
    LdaImm(0x0F);
    Sta(Ram::Overworld_CurrentProcess);
    goto CODE_23887F;
CODE_238879:
    IncM(Ram::Overworld_CurrentProcess);
    Stz(0x0728);
CODE_23887F:
    CODE_238C1B();
}

// CODE_238891 ($238891; line 28604): the scroll's column copy, by $0417.
void LevelEngine::CODE_238891() {
    Lda(0x0417);
    switch (const uint8_t i = ExecutePtrAbsolute(kDATA_238898); i) {
        case 0x00: CODE_2388A6(); return;
        case 0x01: CODE_2388A6(); return;
        case 0x02: CODE_238922(); return;
        case 0x03: CODE_238922(); return;
        case 0x04: CODE_238951(); return;
        case 0x05: CODE_238956(); return;
        case 0x06: CODE_2389FE(); return;
        default: DispatchOverrun("DATA_238898", i);
    }
}

// CODE_2388A6 ($2388A6; line 28619): a column's palette bits (the Map16
// tiles' top two bits, four to a byte) into $1EC0.
void LevelEngine::CODE_2388A6() {
    Ldx(0x20);
    Lda(0x24);
    Clc();
    AdcM(kDATA_218C5A + x);
    Pha();
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_218200 + y);
    Clc();
    Adc(0xF0);
    Sta(0x2E);
    Lda(kDATA_218200 + 0x01 + y);
    Adc(0x00);
    Sta(0x2F);
    Pla();
    And(0x0F);
    Sta(0x04);
    LdxImm(0x00);
    Lda(0x20);
    And(0x01);
    if (Z()) goto CODE_2388D3;
    LdxImm(0x06);
CODE_2388D3:
    Ldy(0x04);
    LdaLongY(0x2E);
    And(0xC0);
    Sta(0x00);
    Iny();
    LdaLongY(0x2E);
    And(0xC0);
    Sta(0x01);
    Tya();
    Clc();
    Adc(0x0F);
    Tay();
    LdaLongY(0x2E);
    And(0xC0);
    Sta(0x02);
    Iny();
    LdaLongY(0x2E);
    And(0xC0);
    Sta(0x03);
    Lda(0x00);
    Lsr();
    Lsr();
    OraM(0x01);
    Lsr();
    Lsr();
    OraM(0x02);
    Lsr();
    Lsr();
    OraM(0x03);
    Sta(0x1EC0 + x);
    Inx();
    Lda(0x04);
    Clc();
    Adc(0x20);
    Sta(0x04);
    And(0xF0);
    Cmp(0xC0);
    if (!Z()) goto CODE_2388D3;
    IncM(0x20);
    Lda(0x20);
    And(0x01);
    if (!Z()) goto CODE_23891F;
    LdaImm(0x00);
    Sta(0x20);
CODE_23891F:
    CODE_23894C();
}

// CODE_238922 ($238922; line 28695): $0417 = 2/3, the wait steps.
void LevelEngine::CODE_238922() {
    Lda(0x0417);
    Cmp(0x02);
    if (!Z()) goto CODE_23893D;
    LdyImm(0x12);
    IncM(0x20);
    Lda(0x20);
    Cmp(0x04);
    if (!Z()) goto CODE_23893A;
    LdaImm(0x00);
    Sta(0x20);
    IncM(0x0417);
CODE_23893A:
    CODE_23894C();
    return;
CODE_23893D:
    IncM(0x20);
    Lda(0x20);
    And(0x01);
    if (!Z()) { CODE_23894C(); return; }
    LdaImm(0x00);
    Sta(0x0417);
    Sta(0x20);
    CODE_23894C();
}

// CODE_23894C ($23894C; line 28718).
void LevelEngine::CODE_23894C() {
    CODE_238DD7();
}

// CODE_238951 ($238951; line 28724): $0417 = 4, the column copy's start.
void LevelEngine::CODE_238951() {
    Stz(0x20);
    IncM(0x0417);
    CODE_238956();
}

// CODE_238956 ($238956; line 28727): a column of Map16 tiles' 8x8 tile
// words into $03C2 (the VBlank's column upload), $0380/$0381 its place.
void LevelEngine::CODE_238956() {
    Ldy(0x20);
    Lda(0x24);
    Clc();
    AdcM(kDATA_218C97 + y);
    Sta(0x24);
    And(0xF0);
    Lsr();
    Lsr();
    Lsr();
    Tay();
    Lda(kDATA_218200 + y);
    Sta(0x2E);
    Lda(kDATA_218200 + 0x01 + y);
    Sta(0x2F);
    IncM(0x2F);
    LdaImm(0x7E);
    Sta(0x30);
    Lda(0x24);
    And(0x0F);
    Sta(0x00);
    LdxImm(0x00);
CODE_23897E:
    Lda(Ram::Global_TilesetFromHeader);
    Asl();
    Tay();
    Lda(kCODE_21CE5A + y);
    Sta(0x0D);
    Lda(kCODE_21CE5A + 0x01 + y);
    Sta(0x0E);
    Ldy(Ram::Global_TilesetFromHeader);
    Lda(kCODE_21CE80 + y);
    Sta(0x0F);
    Ldy(0x00);
    LdaLongY(0x2E);
    Rep(0x30);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Tay();
    Txa();
    And(0x00FF);
    Tax();
    Lda(0x20);
    And(0x0001);
    if (!Z()) goto CODE_2389B2;
    Iny();
    Iny();
    Iny();
    Iny();
CODE_2389B2:
    LdaLongY(0x0D);
    Sta(0x03C2 + x);
    Iny();
    Iny();
    LdaLongY(0x0D);
    Sta(0x03C4 + x);
    Inx();
    Inx();
    Inx();
    Inx();
    Sep(0x30);
    Lda(0x00);
    Clc();
    Adc(0x10);
    Sta(0x00);
    And(0xF0);
    Cmp(0xB0);
    if (!Z()) goto CODE_23897E;
    Lda(0x24);
    And(0x0F);
    Asl();
    Tay();
    Lda(0x20);
    And(0x01);
    if (!Z()) goto CODE_2389DE;
    Iny();
CODE_2389DE:
    Sty(0x0381);
    LdxImm(0x00);
    Lda(0x24);
    And(0x10);
    if (Z()) goto CODE_2389EB;
    LdxImm(0x04);
CODE_2389EB:
    Stx(0x0380);
    IncM(0x20);
    Lda(0x20);
    Cmp(0x04);
    if (!Z()) goto CODE_2389FB;
    Stz(0x20);
    IncM(0x0417);
CODE_2389FB:
    CODE_23894C();
}

// CODE_2389FE ($2389FE; line 28825): $0417 = 6, the copy's end.
void LevelEngine::CODE_2389FE() {
    IncM(0x20);
    Lda(0x20);
    And(0x01);
    if (!Z()) goto CODE_238A0B;
    Stz(0x0417);
    Stz(0x20);
CODE_238A0B:
    CODE_23894C();
}

// CODE_238A4E ($238A4E; line 28872): process $0D, the normal walk: the
// d-pad's step (CODE_238E15), the power-up pose's palette, and A/B entering
// the tile under the player (or the two-player battle).
void LevelEngine::CODE_238A4E() {
    LdaImm(0x00);
    Sta(0x7E396D);
    Sta(Ram::Overworld_DontDestroyEnteredSpriteFlag);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_MovementTimer + x);
    if (Z()) goto CODE_238A62;
    CODE_238BD5();
    return;
CODE_238A62:
    Lda(Ram::Overworld_ScrollMapTimer);
    if (Z()) goto CODE_238A6A;
    CODE_238B9D();
    return;
CODE_238A6A:
    Lda(Ram::Global_ControllerPress1);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8) | (Joy::DPadU >> 8) | (Joy::DPadD >> 8));
    if (Z()) goto CODE_238A75;
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
CODE_238A75:
    SMB3_GetOverworldTilePlayerIsOn_Main();
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tay();
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    if (!C()) goto CODE_238A9F;
    Lda(Ram::Global_ControllerHold1);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8) | (Joy::DPadU >> 8) | (Joy::DPadD >> 8));
    if (Z()) goto CODE_238A9F;
    LdyImm(0x03);
CODE_238A8F:
    CmpM(kDATA_218DB4 + y);
    if (Z()) goto CODE_238A97;
    Dey();
    if (!Z()) goto CODE_238A8F;
CODE_238A97:
    Lda(0x1DD5);
    CmpM(kDATA_218DB8 + y);
    if (!Z()) goto CODE_238AA2;
CODE_238A9F:
    CODE_238B1A();
    return;
CODE_238AA2:
    Lda(0x1DD5);
    Pha();
    CODE_238E15();
    Pla();
    Sta(0x1DD5);
    // (The PAL builds skip the rest in SMAS's debug mode.)
    Lda(Ram::Global_SoundCh3);
    if (Z()) goto CODE_238B17;
    Lda(Ram::Overworld_PlayerPowerUpPose);
    Cmp(0x07);
    if (Z()) goto CODE_238ACB;
    Ldx(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x00);
    Sta(Ram::Overworld_Mario_MovementTimer + x);
    Sta(Ram::Global_SoundCh3);
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
    CODE_238B27();
    return;
CODE_238ACB:
    Lda(0x03);
    And(0x0F);
    Sta(0x1DD5);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x0747 + x);
    Sta(Ram::Overworld_PlayerPowerUpPose);
    Rep(0x30);
    Lda(Ram::Overworld_PlayerPowerUpPose);
    And(0x00FF);
    Asl();
    Sta(0xD8);
    Lda(kDATA_29C81D + x);
    And(0x00FF);
    Asl();
    Clc();
    AdcM(0xD8);
    Tax();
    Lda(kDATA_29C7E3 + x);
    Phb();
    Tax();
    LdyImm(PaletteMirror::LowByte(0xF0));
    LdaImm(0x001F);
    Mvn(0x00, 0x3C);  // MVN SMB3_PaletteMirror>>16, RegularMarioPalette>>16
    Plb();
    LdxImm(0x001E);
CODE_238B05:
    Lda(PaletteMirror::LowByte(0xF0) + x);
    Sta(Ram::Level_Player_CurrentPaletteDataTable + x);
    Dex();
    Dex();
    if (!N()) goto CODE_238B05;
    Sep(0x30);
    LdaImm(0x01);
    Sta(Ram::Global_UpdateEntirePaletteFlag);
CODE_238B17:
    CODE_238B1D();
}

// CODE_238B1A ($238B1A; line 28980): the step, then CODE_238B1D.
void LevelEngine::CODE_238B1A() {
    CODE_238E15();
    CODE_238B1D();
}

// CODE_238B1D ($238B1D; line 28982): a step started -> move.
void LevelEngine::CODE_238B1D() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_MovementTimer + x);
    if (Z()) { CODE_238B27(); return; }
    CODE_238BD5();
}

// CODE_238B27 ($238B27; line 28988): A or B pressed.
void LevelEngine::CODE_238B27() {
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    Cmp(0xBC);
    if (!Z()) goto CODE_238B3C;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerPress2P1 + x);
    if (N()) goto CODE_238B4D;  // A
    Lda(Ram::Global_ControllerPress1P1 + x);
    And(Joy::B >> 8);
    if (!Z()) goto CODE_238B4D;
    goto CODE_238B4A;
CODE_238B3C:
    Lda(Ram::Global_ControllerPress2P1);
    OraM(Ram::Global_ControllerPress2P2);
    if (N()) goto CODE_238B4D;  // A
    Lda(Ram::Global_ControllerPress1P1);
    OraM(Ram::Global_ControllerPress1P2);
    And(Joy::B >> 8);
    if (!Z()) goto CODE_238B4D;
CODE_238B4A:
    CODE_238BD0();
    return;
CODE_238B4D:
    // Two players standing on the same spot -> the battle mode.
    Lda(0x072B);
    Cmp(0x02);
    if (!Z()) { CODE_238BA7(); return; }
    Ldx(Ram::Level_Player_CurrentCharacter);
    Txa();
    Eor(0x01);
    Tay();
    Lda(Ram::Level_Player_MariosLives + y);
    Cmp(0xFF);
    if (Z()) { CODE_238BA7(); return; }
    Lda(Ram::Overworld_Mario_XPosHi + x);
    CmpM(Ram::Overworld_Mario_XPosHi + y);
    if (!Z()) { CODE_238BA7(); return; }
    Lda(Ram::Overworld_Mario_YPosLo + x);
    CmpM(0x0043 + y);  // the listing's Level_Player_XPosHi: the other player's map Y
    if (!Z()) { CODE_238BA7(); return; }
    Lda(Ram::Overworld_Mario_XPosLo + x);
    CmpM(Ram::Overworld_Mario_XPosLo + y);
    if (!Z()) { CODE_238BA7(); return; }
    Lda(Smas::SRAM_SMAS_Global_Controller1PluggedInFlag);
    if (!Z()) { CODE_238BA2(); return; }
    Lda(Smas::SRAM_SMAS_Global_Controller2PluggedInFlag);
    Cmp(0x02);
    if (!Z()) { CODE_238BA2(); return; }
    LdaImm(0x12);
    Sta(Ram::Overworld_Load2PlayerBattleFlag);
    CODE_238B89();
}

// CODE_238B89 ($238B89; line 29038): process $10, into the level.
void LevelEngine::CODE_238B89() {
    LdaImm(0x10);
    Sta(Ram::Overworld_CurrentProcess);
    CODE_238B8E();
}

// CODE_238B8E ($238B8E; line 29041).
void LevelEngine::CODE_238B8E() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    LdaImm(0x00);
    Sta(0x073F + x);
    Sta(0x0728);
    Sta(0x7E396D);
    CODE_238B9D();
}

// CODE_238B9D ($238B9D; line 29047).
void LevelEngine::CODE_238B9D() {
    CODE_238C1B();
}

// CODE_238BA2 ($238BA2; line 29051): the battle needs a second controller.
void LevelEngine::CODE_238BA2() {
    LdaImm(Def::Define_SMAS_Sound0063_Wrong);
    Sta(Ram::Global_SoundCh3);
    CODE_238BA7();
}

// CODE_238BA7 ($238BA7; line 29054): A/B on an enterable tile.
void LevelEngine::CODE_238BA7() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_ControllerPress2P1 + x);
    if (N()) goto CODE_238BB4;
    Lda(Ram::Global_ControllerPress1);
    And(Joy::A | (Joy::B >> 8));
    if (Z()) { CODE_238BD0(); return; }
CODE_238BB4:
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    LdyImm(0x0A);
CODE_238BB8:
    CmpM(kDATA_218CD9 + y);
    if (Z()) { CODE_238B89(); return; }
    Dey();
    if (!N()) goto CODE_238BB8;
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    And(0xC0);
    Clc();
    Rol();
    Rol();
    Rol();
    Tay();
    Lda(Ram::Global_CurrentlyProcessedMap16TileLo);
    CmpM(Ram::Global_Map16WallTileAttributeTable + y);
    if (C()) { CODE_238B89(); return; }
    // Not in the cartridge (Game::Options::enhancedSave): an M/L panel that
    // was a level before it was cleared can be entered again. The tile the
    // world's ROM layout has at the player's cell tells a level from a toad
    // house or spade panel, which stay closed as in the cartridge, and
    // CODE_29BF84 finds the level from the position alone, as for any
    // panel. CODE_238B89 sets its own registers, so these reads (which
    // leave A/X/Y and the flags alone) are all it needs.
    // A cleared fortress is rubble, not a panel: it can be entered again too
    // when the layout has a fortress there and the rubble is what its clear
    // leaves (EnhancedSaveMap::ClearedForm) -- not the rubble of a rock.
    if (enhancedSaveReentry) {
        namespace Map = EnhancedSaveMap;
        auto read8 = [this](uint32_t address) { return R8(address); };
        const uint8_t tile = R8(Ram::Global_CurrentlyProcessedMap16TileLo);
        const uint8_t who = R8(Ram::Level_Player_CurrentCharacter);
        const uint8_t yPos = R8(Ram::Overworld_Mario_YPosLo + who);
        // (The layout's nine rows are Y $20-$A0: 1-5's panel is on the last.)
        if (yPos >= 0x20 && yPos <= 0xA0) {
            const uint8_t original = Map::OriginalTile(read8, R8(Ram::Global_CurrentWorld),
                                                       R8(Ram::Overworld_Mario_XPosHi + who),
                                                       static_cast<uint8_t>((yPos - 0x20) >> 4),
                                                       static_cast<uint8_t>(R8(Ram::Overworld_Mario_XPosLo + who) >> 4));
            const bool level = Map::IsClearedPanel(tile) && original != tile && !Map::IsClearedPanel(original) &&
                               !Map::IsBonusPanel(original);
            const bool fortress = Map::IsFortressTile(original) && tile != original && tile == Map::ClearedForm(read8, original);
            if (level || fortress) {
                CODE_238B89();
                return;
            }
        }
    }
    CODE_238BD0();
}

// CODE_238BD0 ($238BD0; line 29079).
void LevelEngine::CODE_238BD0() {
    CODE_238C1B();
}

// CODE_238BD5 ($238BD5; line 29083): a step in progress (X = the player):
// two pixels a frame (one in the canoe); at a tile, a random stop on the
// $E6 tile (the hand).
void LevelEngine::CODE_238BD5() {
    DecM(Ram::Overworld_Mario_MovementTimer + x);
    DecM(Ram::Overworld_Mario_MovementTimer + x);
    Lda(Ram::Overworld_Mario_MovementDirection + x);
    Ldy(Ram::Overworld_Player_InCanoeFlag);
    if (Z()) goto CODE_238BE5;
    Clc();
    Adc(0x1B);  // past the 9-byte tables: the canoe's steps lie beyond them
    IncM(Ram::Overworld_Mario_MovementTimer + x);
CODE_238BE5:
    Tay();
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Clc();
    AdcM(kDATA_218C9B + y);
    Sta(Ram::Overworld_Mario_YPosLo + x);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Clc();
    AdcM(kDATA_218CA4 + y);
    Sta(Ram::Overworld_Mario_XPosLo + x);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    AdcM(kDATA_218CAD + y);
    Sta(Ram::Overworld_Mario_XPosHi + x);
    Lda(Ram::Overworld_Mario_MovementTimer + x);
    And(0x1F);
    if (!Z()) { CODE_238C1B(); return; }
    SMB3_GetOverworldTilePlayerIsOn_Main();
    Cmp(0xE6);
    if (!Z()) { CODE_238C1B(); return; }
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Global_RandomByte02 + x);
    And(0x01);
    if (!Z()) { CODE_238C1B(); return; }
    IncM(Ram::Overworld_CurrentProcess);
    CODE_238B8E();
}

// CODE_238C1B ($238C1B; line 29120): the map player's drawing.
void LevelEngine::CODE_238C1B() {
    Ldy(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_UnusedRAM2 + y);
    Sta(0x02);
    CODE_238C27();
}

// CODE_238C27 ($238C27; line 29127): the player's two OAM tiles ($21/$22),
// the star, the scroll trigger at the screen's edges, the other player's
// M/L token ($25), the map sprites, and world 9's pipe numbers.
void LevelEngine::CODE_238C27() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Cmp(0xF0);
    if (Z()) goto CODE_238C39;
    Sta(Yd(0x22));
    Sec();
    Sbc(0x10);
    Sta(Yd(0x21));
CODE_238C39:
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Sta(Xd(0x21));
    Sta(Xd(0x22));
    Lda(Ram::Overworld_PlayerPowerUpPose);
    Asl();
    Tax();
    Lda(Ram::Global_FrameCounter);
    And(0x08);
    if (Z()) goto CODE_238C55;
    Txa();
    Clc();
    Adc(0x12);
    Tax();
CODE_238C55:
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_238C6A;
    Lda(kDATA_218D54 + x);
    Ora(0x01);
    Sta(Pr(0x21));
    Lda(kDATA_218D30 + x);
    Sta(Tl(0x21));
    goto CODE_238C76;
CODE_238C6A:
    Lda(kDATA_218D54 + x);
    Sta(Pr(0x21));
    Lda(kDATA_218D0C + x);
    Sta(Tl(0x21));
CODE_238C76:
    Lda(Ram::Level_Player_CurrentCharacter);
    if (Z()) goto CODE_238C8B;
    Lda(kDATA_218D30 + 0x01 + x);
    Sta(Tl(0x22));
    Lda(kDATA_218D54 + 0x01 + x);
    Ora(0x01);
    Sta(Pr(0x22));
    goto CODE_238C97;
CODE_238C8B:
    Lda(kDATA_218D0C + 0x01 + x);
    Sta(Tl(0x22));
    Lda(kDATA_218D54 + 0x01 + x);
    Sta(Pr(0x22));
CODE_238C97:
    Lda(Ram::Overworld_UsedReserveStarFlag);
    if (Z()) goto CODE_238CAD;
    DecM(0x02C6);
    if (!N()) goto CODE_238CA9;
    LdaImm(0x03);
    Sta(0x02C6);
    IncM(0x02C7);
CODE_238CA9:
    CODE_29CDB2();
CODE_238CAD:
    LdaImm(0x02);
    Sta(Sz(0x21));
    Sta(Sz(0x22));
    Lda(Tl(0x21));
    Cmp(0x26);
    if (!Z()) goto CODE_238CC1;
    LdaImm(0xF0);
    Sta(Yd(0x21));
CODE_238CC1:
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x005A + x);
    if (!Z()) goto CODE_238CEE;
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x06);
    if (!C()) goto CODE_238D02;
    Cmp(0x0D);
    if (!C()) goto CODE_238CD8;
    Cmp(0x0F);
    if (!Z()) goto CODE_238D02;
CODE_238CD8:
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(kDATA_218D78 + x);
    Sta(Tl(0x22));
    Lda(kDATA_218D7A + x);
    Sta(Pr(0x22));
    LdaImm(0xF0);
    Sta(Yd(0x21));
    goto CODE_238D02;
CODE_238CEE:
    DecM(0x64);
    Lda(0x64);
    And(0x06);
    Lsr();
    Tay();
    Lda(kDATA_218D80 + y);
    Sta(Tl(0x22));
    Lda(kDATA_218D84 + y);
    Sta(Pr(0x22));
CODE_238D02:
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x02);
    if (Z()) goto CODE_238D15;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(0x073F + x);
    if (!Z()) goto CODE_238D53;
    Lda(Ram::Overworld_CurrentWarpWhistleState);
    if (!Z()) goto CODE_238D53;
CODE_238D15:
    Lda(Ram::Overworld_ScrollMapTimer);
    if (!Z()) goto CODE_238D53;
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x07);
    StyleZ(kFeatureNoEdgeScroll);
    if (Z()) goto CODE_238D53;
    Cmp(0x04);
    StyleZ(kFeatureNoEdgeScroll);
    if (Z()) goto CODE_238D53;
    Lda(Xd(0x21));
    Cmp(0xD0);
    if (!C()) goto CODE_238D3A;
    Ldy(Ram::Global_CurrentWorld);
    Lda(0x23);
    CmpM(kMaxOverworldScreenXPos + y);
    if (Z()) goto CODE_238D53;
    LdxImm(0x00);
    goto CODE_238D47;
CODE_238D3A:
    Lda(0x24);
    if (Z()) goto CODE_238D53;
    Lda(Xd(0x21));
    Cmp(0x21);
    if (C()) goto CODE_238D53;
    LdxImm(0x01);
CODE_238D47:
    Stx(0x25);
    LdaImm(0x80);
    Sta(Ram::Overworld_ScrollMapTimer);
    LdaImm(0x04);
    Sta(0x0417);
CODE_238D53:
    Lda(0x072B);
    Cmp(0x01);
    if (Z()) goto CODE_238D9E;
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x08);
    StyleZ(kFeatureWarpZone);
    if (Z()) goto CODE_238D9E;
    Lda(Ram::Level_Player_CurrentCharacter);  // the other player's M/L token
    Eor(0x01);
    Tax();
    Lda(Ram::Level_Player_MariosLives + x);
    if (N()) goto CODE_238D9E;
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Sec();
    SbcM(0x0210);
    if (Z()) goto CODE_238D9E;
    Lda(Ram::Overworld_Mario_XPosHi + x);
    Sbc(0x00);
    CmpM(0x12);
    if (!Z()) goto CODE_238D9E;
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Sta(Yd(0x25));
    Lda(kDATA_218D78 + x);
    Sta(Tl(0x25));
    Lda(kDATA_218D7A + x);
    Sta(Pr(0x25));
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Sec();
    SbcM(0x0210);
    Sec();
    Sbc(0x04);
    Sta(Xd(0x25));
    LdaImm(0x02);
    Sta(Sz(0x25));
CODE_238D9E:
    Lda(Ram::Overworld_CurrentProcess);
    Cmp(0x01);
    if (!C()) goto CODE_238DA9;
    SMB3_ProcessOverworldSprites_Main();
CODE_238DA9:
    Lda(Ram::Global_CurrentWorld);
    Cmp(0x08);
    StyleZ(kFeatureWarpZone);
    if (!Z()) return;
    DrawWorldNumbersAbovePipes();
}

// DrawWorldNumbersAbovePipes ($238DB4; line 29319): world 9's pipe
// numbers, OAM $26-$2C.
void LevelEngine::DrawWorldNumbersAbovePipes() {
    LdyImm(0x1B);
    do {
        Lda(kWorld9PipeNumbersOAMData + y);
        Sta(Xd(0x26) + y);
        Dey();
    } while (!N());
    LdaImm(0x00);
    Sta(Sz(0x26));
    Sta(Sz(0x27));
    Sta(Sz(0x28));
    Sta(Sz(0x29));
    Sta(Sz(0x2A));
    Sta(Sz(0x2B));
    Sta(Sz(0x2C));
}

// CODE_238DD7 ($238DD7; line 29339): RTL.
void LevelEngine::CODE_238DD7() {}

// SMB3_GetOverworldTilePlayerIsOn_Main ($238DD8; line 29345): the Map16
// tile under the player into $B3 (and A); $2E-$30 point at its screen.
void LevelEngine::SMB3_GetOverworldTilePlayerIsOn_Main() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    Asl();
    Tay();
    LdaImm(0x7E);
    Sta(0x30);
    Lda(kDATA_218200 + y);
    Sta(0x2E);
    Lda(kDATA_218200 + 0x01 + y);
    Ina();
    Sta(0x2F);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    Sta(0x00);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Sec();
    Sbc(0x10);
    And(0xF0);
    OraM(0x00);
    Tay();
    LdaLongY(0x2E);
    Sta(Ram::Global_CurrentlyProcessedMap16TileLo);
}

// CODE_238E15 ($238E15; line 29391): the d-pad held on the map: the tile a
// step would reach, checked against the direction's passable list, the
// canoe and the drawbridge; a step starts with $49 = $20 (or $10).
void LevelEngine::CODE_238E15() {
    Lda(Ram::Global_ControllerHold1);
    Sta(0x03);
    Lda(Ram::Overworld_Player_InCanoeFlag);
    if (!Z()) goto CODE_238E2C;
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_AutoMoveWhenDirectionHeldTimer + x);
    if (Z()) goto CODE_238E2C;
    Cmp(0x18);
    if (Z()) goto CODE_238E2C;
    return;
CODE_238E2C:
    LdyImm(0x03);
    Lda(0x03);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8) | (Joy::DPadU >> 8) | (Joy::DPadD >> 8));
CODE_238E32:
    CmpM(kDATA_218DB4 + y);
    if (Z()) goto CODE_238E3B;
    Dey();
    if (!N()) goto CODE_238E32;
    return;
CODE_238E3B:
    LdyImm(0x00);
CODE_238E3D:
    Lsr();
    if (C()) goto CODE_238E43;
    Iny();
    if (!Z()) goto CODE_238E3D;
CODE_238E43:
    Tya();
    Sta(0x04);
    Asl();
    Tax();
    Lda(kDATA_218DBC + x);
    Sta(0x00);
    Lda(kDATA_218DBC + 0x01 + x);
    Sta(0x01);
    LdaImm(0x21);  // DATA_218DBC>>16
    Sta(0x02);
    CODE_238EFC();
    LdyImm(0x08);
CODE_238E5C:
    CmpM(Long(0x00) + y);  // CMP [$00],y
    if (Z()) goto CODE_238ED1;
    Dey();
    if (!N()) goto CODE_238E5C;
    Ldy(Ram::Overworld_Player_InCanoeFlag);
    if (Z()) goto CODE_238E7C;
    Cmp(0x4B);
    if (!Z()) goto CODE_238E73;
    LdaImm(0x00);
    Sta(Ram::Overworld_Player_InCanoeFlag);
    goto CODE_238ECD;  // `BEQ`: always
CODE_238E73:
    Cmp(0x82);
    if (!C()) goto CODE_238EAB;
    Cmp(0xAA);
    if (!C()) goto CODE_238ECD;
    return;
CODE_238E7C:
    Ldy(Ram::Global_CurrentlyProcessedMap16TileLo);
    Cpy(0x4B);
    if (!Z()) goto CODE_238EAB;
    Ldy(0x04);
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Clc();
    AdcM(kDATA_218DF0 + y);
    Sta(0x00);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Clc();
    AdcM(kDATA_218DF4 + y);
    Sta(0x01);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    AdcM(kDATA_218DF8 + y);
    Sta(0x04);
    LdxImm(0x0D);
CODE_238EA1:
    Ldy(Ram::Overworld_OWSpr_SpriteID + x);
    Cpy(Def::SpriteID_OWSpr10_Canoe);
    if (Z()) goto CODE_238EB8;
    Dex();
    if (!Z()) goto CODE_238EA1;  // slot 0 is never checked
CODE_238EAB:
    Lda(Ram::Global_ControllerPress1);
    And((Joy::DPadL >> 8) | (Joy::DPadR >> 8) | (Joy::DPadU >> 8) | (Joy::DPadD >> 8));
    if (Z()) return;
    LdaImm(Def::Define_SMAS_Sound0060_HitHead);
    Sta(Ram::Global_SoundCh1);
    return;
CODE_238EB8:
    Ldy(Ram::Overworld_OWSpr_YPosLo + x);
    CpyM(0x00);
    if (!Z()) goto CODE_238EAB;
    Ldy(Ram::Overworld_OWSpr_XPosLo + x);
    CpyM(0x01);
    if (!Z()) goto CODE_238EAB;
    Ldy(Ram::Overworld_OWSpr_XPosHi + x);
    CpyM(0x04);
    if (!Z()) goto CODE_238EAB;
CODE_238ECD:
    LdaImm(0x10);
    goto CODE_238EE2;
CODE_238ED1:
    Ldy(0x04);
    CmpM(kDATA_218DE8 + y);
    if (!Z()) goto CODE_238EE0;
    if (drawbridges_ == 1) return; // not in the cartridge: held raised
    if (drawbridges_ == 2) goto CODE_238EE0; // or lowered
    Lda(Ram::Overworld_DrawbridgeState);
    CmpM(kDATA_218DEC + y);
    if (!Z()) return;
CODE_238EE0:
    LdaImm(0x20);
CODE_238EE2:
    Ldx(Ram::Level_Player_CurrentCharacter);
    Sta(Ram::Overworld_Mario_MovementTimer + x);
    Lda(0x03);
    And(0x0F);
    Sta(Ram::Overworld_Mario_MovementDirection + x);
    Sta(0x1DD5);
    LdxImm(Def::Define_SMAS_Sound0063_StepOnLevelTile);
    Stx(Ram::Global_SoundCh3);
    Stz(Ram::Global_SoundCh1);
}

// CODE_238EFC ($238EFC; line 29527): the Map16 tile a step in direction Y
// would reach (A); a tile with its $7E4000 flag set reads as
// DATA_238EF9[tile] instead -- an over-read far past the three-byte table
// for any tile past 2, kept.
void LevelEngine::CODE_238EFC() {
    Ldx(Ram::Level_Player_CurrentCharacter);
    Lda(Ram::Overworld_Mario_YPosLo + x);
    Clc();
    AdcM(kDATA_218DFC + y);
    And(0xF0);
    Sta(0x0E);
    Lda(Ram::Overworld_Mario_XPosLo + x);
    Clc();
    AdcM(kDATA_218E04 + y);
    Sta(0x0F);
    Lda(Ram::Overworld_Mario_XPosHi + x);
    AdcM(kDATA_218E00 + y);
    Asl();
    Tax();
    Lda(kDATA_218200 + x);
    Sta(0x2E);
    Sta(0xD8);
    Lda(kDATA_218200 + 0x01 + x);
    Ina();
    Sta(0x2F);
    Clc();
    Adc(0x20);  // ($7E4000-$7E2000)>>8
    Sta(0xD9);
    LdaImm(0x7E);
    Sta(0x30);
    Sta(0xDA);
    Lda(0x0F);
    Lsr();
    Lsr();
    Lsr();
    Lsr();
    OraM(0x0E);
    Tay();
    Phx();
    LdaLongY(0x2E);
    Tax();
    Pha();
    LdaLongY(0xD8);
    if (Z()) goto CODE_238F48;
    Pla();
    Lda(kDATA_238EF9 + x);
    Pha();
CODE_238F48:
    Pla();
    Plx();
}

} // namespace Games::SMB3
