#pragma once

// Bank $12's sprite-slot helpers (lines 9769-10100) that more than one of
// SMB2U's register-level units calls: the layer streamers (the potion
// door's sprite), the player (pulled items, doors, the star) and, from M3
// Unit 4, the sprite engine. A unit's translation class derives from this
// instead of RegisterMachine directly.

#include <cstdint>
#include <initializer_list>

#include "Games/SMB2U/Generated/Defs.h"
#include "Games/SMB2U/RegisterMachine.h"

namespace Games::SMB2U {

class SpriteSlots : protected RegisterMachine {
protected:
    SpriteSlots(Soup::Bus& bus, const char* unit, Regs* shared = nullptr) : RegisterMachine(bus, unit, shared) {}

    // CODE_1299DB / CODE_1299E8: $E7 = $E6 + $E5, [$01] = screen $E9 of
    // the level buffer (no sublevel offset inside a vase).
    void CODE_1299DB() {
        x = R8(0xE9);
        CODE_1299E8();
        a = R8(0xE6);
        c = false;
        Adc(R8(0xE5));
        W8(0xE7, a);
    }
    void CODE_1299E8() {
        W8(0x02F5, y);
        a = R8(Ram::Player_InsideGenericVaseOrSubspaceFlag);
        if (a != 0) {
            a = 0x00;
        } else {
            y = R8(Ram::Level_CurrentSublevelOfLevel); // CODE_1299F4
            a = R8(Db(0x11AB11) + y);
        }
        // CODE_1299FA
        c = false;
        Adc(R8(Db(0x11AAFB) + x));
        W8(0x02, a);
        a = R8(Db(0x11AAF0) + x);
        W8(0x01, a);
        a = R8(Db(0x11AB06) + x);
        W8(0x03, a);
        y = R8(0x02F5);
    }

    // CODE_1298DD / CODE_1298D9: the door sprite the player came out of (a
    // potion door), or an unlocked door's (locked flag 1): any door sprite
    // already there becomes a smoke puff, then a new one takes a free slot
    // -- or the last slot, forced (lines 9769-9827).
    void CODE_1298D9() { CODE_1298DF(0x01); }
    void CODE_1298DD() { CODE_1298DF(0x00); }
    void CODE_1298DF(uint8_t locked) {
        a = locked;
        const uint8_t pushed = a; // PHA
        for (y = Def::MaxNormalSpriteSlot; !Neg(y); --y) { // CODE_1298E2
            if (R8(Ram::NorSpr_CurrentStatus + y) == 0) continue;
            if (R8(Ram::NorSpr_SpriteID + y) != Def::SpriteID_NorSpr3C_Door) continue;
            W8(Ram::NorSpr_CurrentStatus + y, static_cast<uint8_t>(Def::NorSprStatus05_SmokePuff));
            W8(Ram::NorSprStatus05_SmokePuff_DespawnTimer + y, 0x20);
        }
        if (!CODE_129AA5()) { // BPL on its N: no free slot
            y = Def::MaxNormalSpriteSlot;
            CODE_129AB4();
        }
        // CODE_129905
        a = 0x00;
        W8(Ram::Level_OrangeDoorAnimationFrameCounter, a);
        W8(Ram::NorSpr3C_Door_DespawnTimer, a);
        x = R8(0x00);
        a = pushed; // PLA
        W8(Ram::NorSpr3C_Door_IsLockedFlag + x, a);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr3C_Door);
        W8(Ram::NorSpr_SpriteID + x, a);
        a = R8(Ram::Player_XPosLo);
        Adc(0x08); // carry from CODE_129AB4's last ADC
        a &= 0xF0;
        W8(Ram::NorSpr_XPosLo + x, a);
        a = R8(Ram::Player_XPosHi);
        Adc(0x00);
        W8(Ram::NorSpr_XPosHi + x, a);
        y = R8(Ram::Player_EntranceTypeToUse) == 0x01 ? 0x00 : 0x01;
        a = y; // CODE_129930
        c = false;
        Adc(R8(Ram::Player_YPosLo));
        W8(Ram::NorSpr_YPosLo + x, a);
        a = R8(Ram::Player_YPosHi);
        Adc(0x00);
        W8(Ram::NorSpr_YPosHi + x, a);
        a = 0x41;
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // CODE_129AA5 / CODE_129AA9: the first free normal sprite slot from the
    // top (or from slot 5, leaving three free), set up by CODE_129AB4.
    // Returns false (N set) if there is none -- or if the current slot ID
    // has bit 7 set, since the N tested is LDX NorSpr_CurrentSlotID's.
    bool CODE_129AA5() { return CODE_129AAB(static_cast<uint8_t>(Def::MaxNormalSpriteSlot)); }
    bool CODE_129AA9() { return CODE_129AAB(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03)); }
    bool CODE_129AAB(uint8_t first) {
        for (y = first; !Neg(y); --y) {
            if (R8(Ram::NorSpr_CurrentStatus + y) == 0) {
                CODE_129AB4();
                return !Neg(x); // LDX NorSpr_CurrentSlotID's N
            }
        }
        return false;
    }

    // CODE_129AB4: slot Y becomes a normal red Shy Guy placed at slot X's
    // position + 5, then CODE_129970's reset. $00 = the slot.
    void CODE_129AB4() {
        a = static_cast<uint8_t>(Def::NorSprStatus01_Normal);
        W8(Ram::NorSpr_CurrentStatus + y, a);
        Lsr();
        W8(Ram::NorSpr_IsABossFlag + y, a);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr01_RedShyGuy);
        W8(Ram::NorSpr_SpriteID + y, a);
        a = R8(Ram::NorSpr_XPosLo + x);
        Adc(0x05);
        W8(Ram::NorSpr_XPosLo + y, a);
        a = R8(Ram::NorSpr_XPosHi + x);
        Adc(0x00);
        W8(Ram::NorSpr_XPosHi + y, a);
        W8(Ram::NorSpr_YPosLo + y, R8(Ram::NorSpr_YPosLo + x));
        a = R8(Ram::NorSpr_YPosHi + x);
        W8(Ram::NorSpr_YPosHi + y, a);
        W8(0x00, y);
        a = y;
        x = a;
        CODE_129970();
        CODE_1299D5();
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // CODE_129970 / CODE_129978 / CODE_1299A4: clear slot X's state and
    // load its property bytes for its sprite ID.
    void CODE_129970() {
        a = 0x00;
        W8(Ram::NorSpr_DecrementingTable7E0086 + x, a);
        W8(Ram::NorSpr_Table7E0079 + x, a);
        CODE_129978();
    }
    void CODE_129978() {
        a = 0x00;
        for (uint32_t base : {Ram::NorSpr_Table7E00B1, Ram::NorSpr_HasBeenTossedTimer,
                              Ram::NorSpr_IsBeingCarriedFlag, Ram::NorSpr_Table7E009F,
                              Ram::NorSpr_DisableHorizontalMovement, uint32_t{0x5B},
                              Ram::NorSpr_DecrementingTable7E0438, Ram::NorSpr_DecrementingTable7E0453,
                              Ram::NorSpr_XSpeedOffset, Ram::NorSpr_YSpeedOffset, Ram::NorSpr_FlashingTimer,
                              Ram::NorSpr_Table7E0477, Ram::NorSpr_Table7E0480, Ram::NorSpr_Table7E0465,
                              Ram::NorSpr_YSpeed, Ram::NorSpr_XSpeed}) {
            W8(base + x, 0x00);
        }
        CODE_1299A4();
    }
    void CODE_1299A4() {
        y = R8(Ram::NorSpr_SpriteID + x);
        a = static_cast<uint8_t>(R8(Db(0x11CC45) + y) & 0x7F);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a = R8(Db(0x11CC8C) + y);
        W8(Ram::NorSpr_PropertyBits046E + x, a);
        a = R8(Db(0x11CD1A) + y);
        W8(Ram::NorSpr_PropertyBits0489 + x, a);
        a = R8(Db(0x11CCD3) + y);
        W8(Ram::NorSpr_PropertyBits0492 + x, a);
    }
    // CODE_1299C0: slot X becomes a smoke puff; X back to the current slot.
    void CODE_1299C0() {
        a = static_cast<uint8_t>((R8(Ram::NorSpr_PropertyBits0065 + x) & 0xFC) | 0x01);
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a = static_cast<uint8_t>(Def::NorSprStatus05_SmokePuff);
        W8(Ram::NorSpr_CurrentStatus + x, a);
        W8(0x9F + x, a);
        W8(Ram::NorSprStatus05_SmokePuff_DespawnTimer + x, 0x1F);
        x = R8(Ram::NorSpr_CurrentSlotID);
    }
    void CODE_1299D5() {
        a = 0xFF;
        W8(Ram::NorSpr_SpriteListIndex + x, a);
    }

    // =====================================================================
    // Shared with the sprites (M3 Unit 5): the tile probe and the screen
    // conversion it uses, first translated for the player.
    // =====================================================================

    // CODE_128B56 (= CODE_13FA8F): Y:A (page, pixel) to the 240-pixel
    // screen and row.
    void CODE_128B56() {
        W8(0x0F, a);
        a = y;
        if (Neg(a)) return;
        Asl(); Asl(); Asl(); Asl();
        c = false;
        Adc(R8(0x0F));
        if (!c && (Cmp(a, 0xF0), !c)) return;
        c = false; // CODE_128B68
        Adc(0x10);
        ++y;
    }

    // CODE_128B6D (= CODE_13F9EE): $01/$E6 to screen/row, $E9 = the
    // buffer screen, carry set if outside the level (DATA_119BB6).
    void CODE_128B6D() {
        y = R8(0x01);
        a = R8(0xE6);
        CODE_128B56();
        W8(0x01, y);
        W8(0xE6, a);
        y = R8(Ram::Level_IsHorizontalLevelFlag);
        a = R8(0x0001 + y);
        W8(0xE9, a);
        a = R8(0x02);
        if (Cmp(a, R8(0x119BB6 + 0x01 + y)), c) return;
        a = R8(0x01);
        Cmp(a, R8(0x119BB6 + y));
    }

    // =====================================================================
    // The tile probe (bank $13, lines 28745-29020)
    // =====================================================================

    // CODE_13F900: the tile under slot X's probe point Y (DATA_11CB0E/
    // DATA_11CB56 offsets): $00 = the tile ($00 outside the level; a
    // flagged cell's tile through DATA_14CCBD), $01-$06/$E5-$E7/$E9 the
    // cell. Preserves X; $0D-$0F survive through $070F-$0711.
    void CODE_13F900() {
        const uint8_t savedX = x; // TXA / PHA
        W8(0x00, 0x00);
        W8(0x01, 0x00);
        a = R8(0x11CB0E + y);
        if (Neg(a)) Dec(0x00);
        // CODE_13F90F
        c = false;
        Adc(R8(Ram::Player_XPosLo + x));
        a &= 0xF0;
        W8(0x05, a);
        {
            const bool saved = c; // PHP
            Lsr(); Lsr(); Lsr(); Lsr();
            W8(0xE5, a);
            c = saved; // PLP
        }
        a = R8(Ram::Player_XPosHi + x);
        Adc(R8(0x00));
        W8(0x02, a);
        W8(0x03, a);
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a == 0) {
            W8(0x02, a);
            W8(0x03, a);
        }
        // CODE_13F92E
        a = R8(0x11CB56 + y);
        if (Neg(a)) Dec(0x01);
        // CODE_13F935
        c = false;
        Adc(R8(Ram::Player_YPosLo + x));
        a &= 0xF0;
        W8(0x06, a);
        W8(0xE6, a);
        a = R8(Ram::Player_YPosHi + x);
        Adc(R8(0x01));
        W8(0x01, a);
        W8(0x04, a);
        CODE_128B6D(); // CODE_13F9EE: the same instructions
        if (c) {
            a = 0x00;
        } else {
            // CODE_13F94F
            x = R8(0x0D);
            W8(0x070F, x);
            x = R8(0x0E);
            W8(0x0710, x);
            x = R8(0x0F);
            W8(0x0711, x);
            x = R8(0x03);
            const uint8_t pushed = x; // PHX
            CODE_1299DB(); // CODE_13FA5C: the same instructions
            W16(0x0D, static_cast<uint16_t>(R16(0x01) + 0x7000));
            W8(0x0F, R8(0x03));
            y = R8(0xE7);
            a = LdaLong(0x0D);
            if (a != 0) {
                a = Ld01();
                x = a;
                a = R8(0x14CCBD /* DATA_14CCBD */ + x);
            } else {
                a = Ld01(); // CODE_13F983
            }
            // CODE_13F985
            x = pushed; // PLX
            W8(0x03, x);
            x = R8(0x070F);
            W8(0x0D, x);
            x = R8(0x0710);
            W8(0x0E, x);
            x = R8(0x0711);
            W8(0x0F, x);
        }
        // CODE_13F997
        W8(0x00, a);
        a = savedX; // PLA / TAX
        x = a;
    }

    // CODE_13F99C: carry set if tile A is solid for solidity class Y -- the
    // threshold DATA_11CDA8 by the tile's page (bits 7-6) and the class.
    void CODE_13F99C() {
        const uint8_t tile = a; // PHA
        a &= 0xC0;
        Asl();
        Rol();
        Rol();
        Adc(R8(0x119B9C + y));
        y = a;
        a = tile; // PLA
        Cmp(a, R8(0x11CDA8 + y));
    }
};

} // namespace Games::SMB2U
