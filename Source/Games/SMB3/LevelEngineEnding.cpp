// The level engine's routines for the ending (M8; see LevelEngine.h and
// Ending.cpp): CODE_2A84B0, which turns the Layer 2 background buffer
// ($7F0000, SMB3_BufferBGTilemap's) into the world roll call's Layer 2
// tilemap at $7F2000 -- $1A columns of 16 tiles through the background's
// Map16 table (DATA_2AB546), or all $00FF when the header has no background
// -- and CODE_2A8518, its column builder. The VBlank's CODE_20D06C sends
// $7F2000 to VRAM $0800 once the roll call's uploads reach it.
//
// Line numbers are Routine_Macros_SMB3.asm's; addresses are SMAS (USA)'s
// from Tools/Smb3Index/labels.json. Bank $2A sits at its labels' names.
//
// Retail quirk, kept: CODE_2A8518 keeps its column parity in $C2, which is
// also the VBlank's "roll call tilemap upload" request. The last column
// leaves $C2 = 1, so the VBlank after a roll-call screen's CODE_2A84B0 runs
// CODE_20D117 once more (one more row of the curtain's $085C tiles).

#include "Games/SMB3/LevelEngine.h"

#include "Core/Bus.h"
#include "Games/SMB3/Generated/Defs.h"

namespace Games::SMB3 {

namespace {

// Bank $2A.
constexpr uint32_t kDATA_2AB546 = 0x2AB546;  // each background's Map16 table (dl), from background 1
// The roll call's Layer 2 tilemap, as the VBlank's CODE_20D06C sends it.
constexpr uint32_t kRollcallLayer2Tilemap = 0x7F2000;
constexpr uint16_t kEmptyLayer2Tile = 0x00FF;  // the tilemap word a background-less screen gets

} // namespace

// CODE_2A84B0 ($2A84B0; line 91534): `JSL` from the roll call (its setup,
// and SMB3_WorldRollCallState09_LoadLayer2BGAndWait's last step).
void LevelEngine::CODE_2A84B0() {
    Lda(Ram::Level_Layer2BGFromHeader);
    if (Z()) goto CODE_2A84EA;
    Stz(0x0249);
    LdaImm(0xB0);
    Sta(0x024B);
    LdaImm(0x1A);
    Sta(0x0612);
    Stz(0xD8);
    Stz(0xD9);
CODE_2A84C6:
    CODE_2A8518();
    IncM(0x0249);
    Lda(0x0249);
    And(0x01);
    if (!Z()) goto CODE_2A84E3;
    Lda(0x024B);
    Clc();
    Adc(0x10);
    Sta(0x024B);
    And(0xF0);
    if (!Z()) goto CODE_2A84E3;
    IncM(0x024B);
CODE_2A84E3:
    DecM(0x0612);
    if (!Z()) goto CODE_2A84C6;
    goto CODE_2A8513;

CODE_2A84EA:
    // No background: every word of $7F2000-$7F26FF is $00FF. X is 8-bit:
    // $00, then $FE down to $02.
    Rep(0x20);
    LdxImm(0x00);
    LdaImm(kEmptyLayer2Tile);
CODE_2A84F1:
    Sta(kRollcallLayer2Tilemap + x);
    Sta(kRollcallLayer2Tilemap + 0x0100 + x);
    Sta(kRollcallLayer2Tilemap + 0x0200 + x);
    Sta(kRollcallLayer2Tilemap + 0x0300 + x);
    Sta(kRollcallLayer2Tilemap + 0x0400 + x);
    Sta(kRollcallLayer2Tilemap + 0x0500 + x);
    Sta(kRollcallLayer2Tilemap + 0x0600 + x);
    Dex();
    Dex();
    if (!Z()) goto CODE_2A84F1;
    Sep(0x20);
CODE_2A8513:
    Stz(0xD8);
    Stz(0xD9);
}

// CODE_2A8518 ($2A8518; line 91583): one column of 16 Map16 tiles from the
// background buffer's row ($024B & $F0, the buffer's second page when $024B
// is odd), as two tilemap words each (the left or right half by $0249's
// parity, $C2), into $7F2000 + $D8; $D8 advances 4 per tile.
void LevelEngine::CODE_2A8518() {
    Phb();
    Phk(0x2A);
    Plb();
    Lda(0x0249);
    And(0x01);
    Sta(0xC2);
    Lda(Ram::Level_Layer2BGFromHeader);
    Asl();
    Clc();
    AdcM(Ram::Level_Layer2BGFromHeader);
    Tay();
    Lda(kDATA_2AB546 - 0x01 + y);
    Sta(0x08);
    Rep(0x20);
    Lda(kDATA_2AB546 - 0x03 + y);
    Sta(0x06);
    Sep(0x20);
    LdaImm(0x7F);  // #$7F0000>>16
    Sta(0x0F);
    Rep(0x20);
    Stz(0x0D);
    LdaImm(0x0010);
    Sta(0x00);
    Lda(0x024B);
    And(0x00F0);
    Sta(0x09);
    Rep(0x10);
    Lda(0x024B);
    And(0x0001);
    if (Z()) goto CODE_2A8560;
    Lda(0x0D);
    Clc();
    Adc(0x0100);
    Sta(0x0D);
CODE_2A8560:
    Ldx(0xD8);
    Ldy(0x09);
    LdaLongY(0x0D);
    And(0x00FF);
    Asl();
    Asl();
    Asl();
    Tay();
    Lda(0xC2);
    And(0x00FF);
    if (Z()) goto CODE_2A8576;
    Iny();
    Iny();
CODE_2A8576:
    LdaLongY(0x06);
    Sta(kRollcallLayer2Tilemap + x);
    Iny();
    Iny();
    Iny();
    Iny();
    LdaLongY(0x06);
    Sta(kRollcallLayer2Tilemap + 0x0002 + x);
    IncM(0x09);
    IncM(0xD8);
    IncM(0xD8);
    IncM(0xD8);
    IncM(0xD8);
    DecM(0x00);
    if (!Z()) goto CODE_2A8560;
    Sep(0x30);
    Plb();
}

} // namespace Games::SMB3
