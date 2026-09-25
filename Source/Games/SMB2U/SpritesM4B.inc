// SMB2U M4 sprites, group B: the world 1-2 bosses, Pokey, the Pansers and
// two generators (included inside SpriteEngine in Sprites.cpp).
//
// dispatch: init      $12C7F8 (ID $1D)      -> Mouser_InitRt()
// dispatch: status    $12C808 (ID $1D)      -> Mouser_Status01()
// dispatch: draw      $12C885 (ID $1D)      -> Mouser_GFXRt()
// dispatch: init      $12CA80 (ID $1F)      -> Tryclyde_InitRt()
// dispatch: status    $12CA91 (ID $1F)      -> Tryclyde_Status01()
// dispatch: draw      $12CAB7 (ID $1F)      -> Tryclyde_CODE_12CAB7()
// dispatch: init      $12CDE8 (ID $1A)      -> Pokey_InitRt()
// dispatch: status    $12CDF0 (ID $1A)      -> Pokey_Status01()
// dispatch: draw      $12CED0 (ID $1A)      -> Pokey_GFXRt()
// dispatch: status    $12AB21 (IDs $23/$25) -> Panser_Status01()
// dispatch: status    $12AB19 (ID $24)      -> BluePanser_Status01()
// dispatch: generator $12AA48 (GenSpr $47)  -> AlbatossGenerator()
// dispatch: generator $12AA79 (GenSpr $48)  -> YellowBeezoGenerator()

    static constexpr uint32_t kDATA_119ABE = 0x119ABE; // Tryclyde's heads' sway, by timer step
    static constexpr uint32_t kDATA_119ACE = 0x119ACE; // his fireball's Y speed by the player's column
    static constexpr uint32_t kDATA_119ADA = 0x119ADA; // ...its X speed
    static constexpr uint32_t kDATA_119AE6 = 0x119AE6; // Pokey's segment properties by segments left
    static constexpr uint32_t kDATA_119AEA = 0x119AEA; // Pokey's head sway by frame
    static constexpr uint32_t kDATA_119AEB = 0x119AEB; // ...its first body segment's
    static constexpr uint32_t kDATA_119AEC = 0x119AEC; // ...its second's
    static constexpr uint32_t kDATA_119AED = 0x119AED; // ...its third's
    static constexpr uint32_t kDATA_1197F2 = 0x1197F2; // a generated Albatoss's X from the camera
    static constexpr uint32_t kDATA_1197F4 = 0x1197F4; // ...its screen
    static constexpr uint32_t kDATA_1197F6 = 0x1197F6; // a generated Beezo's X from the camera
    static constexpr uint32_t kDATA_1197F8 = 0x1197F8; // a Panser's fireball X speed by side

    // =====================================================================
    // Mouser ($1D)
    // =====================================================================

    // SMB2U_NorSpr1D_Mouser_InitRt ($12C7F8): Birdo's init, then 2 hits in
    // world 1 and 4 later.
    void Mouser_InitRt() {
        Birdo_InitRt();
        a = 0x02;
        y = R8(Ram::Level_CurrentWorld);
        if (y != 0) a = 0x04;
        W8(Ram::NorSpr1D_Mouser_CurrentHP + x, a); // CODE_12C804
    }

    // SMB2U_NorSpr1D_Mouser_Status01 ($12C808): paces on its ledge in $20-
    // frame bursts, hops every 256 frames, and every 64 winds up and
    // throws a lit bomb (on the $10th frame of the wind-up).
    void Mouser_Status01() {
        if (CODE_12BB1C()) return;
        if (R8(Ram::NorSpr_FlashingTimer + x) != 0) {
            GenericSpriteGraphicsRt();
            return;
        }
        HandleNormalSpriteLevelCollision(); // CODE_12C813
        W8(Ram::NorSpr_FacingDirection + x, 0x02);
        GenericSpriteGraphicsRt();
        if ((R8(0x5B + x) & 0x04) == 0) {
            CODE_12A0B9(); // CODE_12C882
            return;
        }
        CODE_12B65F();
        if ((R8(Ram::Global_FrameCounter) & 0xFF) == 0) {
            W8(Ram::NorSpr_YSpeed + x, 0xD8);
            CODE_12A0B9(); // CODE_12C882
            return;
        }
        if ((R8(Ram::Global_FrameCounter) & 0x3F) == 0) { // CODE_12C832
            W8(Ram::NorSpr1D_Mouser_WaitBeforeThrowingBombTimer + x, 0x20);
        }
        y = R8(Ram::NorSpr1D_Mouser_WaitBeforeThrowingBombTimer + x); // CODE_12C83C
        if (y == 0) {
            Inc(Ram::NorSpr1D_Mouser_MovementTimer + x);
            a = static_cast<uint8_t>(R8(Ram::NorSpr1D_Mouser_MovementTimer + x) & 0x20);
            if (a == 0) return; // CODE_12C881
            Inc(0x9F + x);
            Inc(0x9F + x);
            y = 0x18;
            a = static_cast<uint8_t>(R8(Ram::NorSpr1D_Mouser_MovementTimer + x) & 0x40);
            if (a == 0) y = 0xE8;
            W8(Ram::NorSpr_XSpeed + x, y); // CODE_12C856
            UpdateNormalSpritePosition_X();
            return;
        }
        if (Cmp(y, 0x10) != 0) return; // CODE_12C85B
        if (!FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot))) return;
        x = R8(Ram::Global_ScratchRAM00);
        W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr37_PurpleBomb));
        a = R8(Ram::NorSpr_YPosLo + x);
        Adc(0x03);
        W8(Ram::NorSpr_YPosLo + x, a);
        W8(Ram::NorSpr_YSpeed + x, 0xE0);
        CODE_1299A4(); // CODE_129F81: the same instructions
        W8(0x86 + x, 0xFF);
        W8(Ram::NorSpr_XSpeed + x, 0xE0);
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // SMB2U_NorSpr1D_Mouser_Status01's GFXRt ($12C885): hurt or dying, the
    // flashing tile set ($2C); winding up, the arm-raised set ($20) and --
    // from $10 on -- the bomb held up at OAM $5C, $0B to the right.
    void Mouser_GFXRt() {
        a = R8(Ram::NorSpr_CurrentStatus + x);
        bool special = true;
        if (Cmp(a, Def::NorSprStatus01_Normal) == 0) {
            if (R8(Ram::NorSpr_FlashingTimer + x) == 0) {
                special = false;
            } else {
                Inc(0x9F + x);
                W8(Ram::NorSpr_PropertyBits0065 + x, 0x4A);
            }
        }
        if (special) {
            W8(Ram::NorSpr_PropertyBits046E + x, 0xB3); // CODE_12C896
            a = 0x2C;
            GenericSpriteGraphicsRt_Entry2(); // CODE_12C8A8
        } else {
            y = static_cast<uint8_t>(R8(Ram::NorSpr1D_Mouser_WaitBeforeThrowingBombTimer + x) - 1); // CODE_12C89F
            if (Cmp(y, 0x10), !c) {
                a = 0x20;
                GenericSpriteGraphicsRt_Entry2(); // CODE_12C8A8
            } else {
                CODE_12BDCF(); // CODE_12C8AD
                a = R8(Ram::NorSpr1D_Mouser_WaitBeforeThrowingBombTimer + x);
                if (Cmp(a, 0x10), c) {
                    W8(Ram::NorSpr_PropertyBits0065 + x, 0x01);
                    W8(Ram::NorSpr_PropertyBits046E + x, 0x10);
                    const uint16_t bombX = static_cast<uint16_t>(
                        ((R8(Ram::Level_SpriteTileXDispHi) << 8) | R8(Ram::Level_SpriteTileXDispLo)) + 0x000B);
                    W8(Ram::Level_SpriteTileXDispLo, static_cast<uint8_t>(bombX));
                    a = static_cast<uint8_t>(bombX >> 8);
                    b = static_cast<uint8_t>(bombX);
                    W8(Ram::Level_SpriteTileXDispHi, a);
                    a = static_cast<uint8_t>((a & 0x01) << 3);
                    W8(Ram::Level_XOffscreenSpriteFlags, a);
                    y = 0x5C;
                    W8(Ram::Level_OAMBufferIndexLo, y);
                    W8(Ram::Level_OAMBufferIndexHi, 0x00);
                    const uint8_t id = R8(Ram::NorSpr_SpriteID + x); // PHA
                    W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr37_PurpleBomb));
                    a = 0x38;
                    GenericSpriteGraphicsRt_Entry2();
                    a = id; // PLA
                    W8(Ram::NorSpr_SpriteID + x, a);
                }
            }
        }
        W8(Ram::NorSpr_PropertyBits0065 + x, 0x43); // CODE_12C8F3
        W8(Ram::NorSpr_PropertyBits046E + x, 0x33);
    }

    // =====================================================================
    // Tryclyde ($1F)
    // =====================================================================

    // SMB2U_NorSpr1F_Tryclyde_InitRt ($12CA80): two hits, the top head's
    // timer at $40, and Birdo's init tail (CODE_12AF56).
    void Tryclyde_InitRt() {
        CODE_129F9D();
        W8(Ram::NorSpr1F_Tryclyde_TopHeadShootAndMovementTimer + x, 0x40);
        W8(Ram::NorSpr1F_Tryclyde_CurrentHP + x, 0x02);
        a = R8(Ram::NorSpr_XPosHi + x); // CODE_12AF56
        W8(Ram::NorSpr_Table7E04F0 + x, a);
    }

    // SMB2U_NorSpr1F_Tryclyde_Status01 ($12CA91): shuffles left and right
    // by the top head's timer (bits 7-6), the bottom head's running $D0 a
    // frame slower, then draws.
    void Tryclyde_Status01() {
        if (CODE_12BB1C()) return;
        y = 0x00;
        a = R8(Ram::NorSpr1F_Tryclyde_TopHeadShootAndMovementTimer + x);
        Asl();
        if (c) {
            y = 0x02;
            Asl();
            if (c) y = 0xFE;
        }
        W8(Ram::NorSpr_XSpeed + x, y); // CODE_12CAA3
        UpdateNormalSpritePosition_X();
        Inc(Ram::NorSpr1F_Tryclyde_TopHeadShootAndMovementTimer + x);
        a = R8(Ram::NorSpr1F_Tryclyde_BottomHeadShootTimer2 + x);
        c = false;
        Adc(0xD0);
        W8(Ram::NorSpr1F_Tryclyde_BottomHeadShootTimer2 + x, a);
        if (c) Inc(Ram::NorSpr1F_Tryclyde_BottomHeadShootTimer1 + x);
        Tryclyde_CODE_12CAB7();
    }

    // CODE_12CAB7: Tryclyde drawn (also his draw-table entry) -- the body
    // at OAM $60 (flashing: $48), the neck ($4C/$4F; skipped low on the
    // screen), each head swaying at its own timer with its mouth open
    // around its shot ($52/$54/$56), the bottom head's jaw at OAM $1C0 --
    // then each head's fireball when its timer is at $40 (CODE_12CBF4).
    void Tryclyde_CODE_12CAB7() {
        if (R8(Ram::Level_YOffscreenSpriteFlag) != 0) return; // the USA arm: CODE_12CA90
        W8(Ram::NorSpr_PropertyBits0065 + x, 0x49);
        y = 0x44;
        a = R8(Ram::NorSpr_CurrentStatus + x);
        c = true;
        Sbc(static_cast<uint8_t>(Def::NorSprStatus01_Normal));
        a |= R8(Ram::NorSpr_FlashingTimer + x);
        W8(Ram::Global_ScratchRAM07, a);
        if (a != 0) y = 0x48;
        a = y; // CODE_12CACF
        y = 0x60;
        W8(Ram::Level_OAMBufferIndexLo, y);
        W8(Ram::Level_OAMBufferIndexHi, 0x00);
        GenericSpriteGraphicsRt_Entry2();
        // The USA arm: the neck only when he is above Y $D0 on his page.
        const uint16_t low = static_cast<uint16_t>(
            ((R8(Ram::NorSpr_YPosHi + x) << 8) | R8(Ram::NorSpr_YPosLo + x)) + 0x0020);
        a = static_cast<uint8_t>(low);
        b = static_cast<uint8_t>(low >> 8);
        c = low >= 0x00F0;
        if (!c) {
            W8(Ram::NorSpr_PropertyBits0065 + x, 0x09);
            W8(Ram::NorSpr_PropertyBits046E + x, 0x33);
            CODE_12CC87();
            x = 0x4C;
            if ((R8(Ram::Global_FrameCounter) & 0x20) == 0 && (0x04 & R8(Ram::Global_FrameCounter)) != 0) x = 0x4F;
            W8(Ram::Global_ScratchRAM0C, 0x20); // CODE_12CB09
            W8(0x02F8, 0xE0);
            W8(0x02F9, 0x01);
            CODE_12C041();
        }
        // CODE_12CB1A: the top head.
        x = R8(Ram::NorSpr_CurrentSlotID);
        W8(Ram::NorSpr_PropertyBits046E + x, 0x13);
        a = R8(Ram::NorSpr_YPosLo + x);
        c = false;
        Adc(0xFF);
        W8(Ram::Global_ScratchRAM00, a);
        a = static_cast<uint8_t>(R8(Ram::NorSpr1F_Tryclyde_TopHeadShootAndMovementTimer + x) & 0x78);
        Lsr(); Lsr(); Lsr();
        y = a;
        a = R8(kDATA_119ABE + y);
        Adc(R8(Ram::Level_SpriteTileXDispLo));
        Adc(0xF0);
        W8(Ram::Global_ScratchRAM01, a);
        CODE_12CC4C();
        Tryclyde_Head(0x50);
        // The bottom head.
        x = R8(Ram::NorSpr_CurrentSlotID);
        a = R8(Ram::NorSpr_YPosLo + x);
        c = false;
        Adc(0x10);
        W8(Ram::Global_ScratchRAM00, a);
        a = static_cast<uint8_t>(R8(Ram::NorSpr1F_Tryclyde_BottomHeadShootTimer1 + x) & 0x78);
        Lsr(); Lsr(); Lsr();
        y = a;
        a = R8(kDATA_119ABE + y);
        Adc(R8(Ram::Level_SpriteTileXDispLo));
        Adc(0xF0);
        W8(Ram::Global_ScratchRAM01, a);
        CODE_12CC4C();
        Tryclyde_Head(0x68);
        x = R8(Ram::NorSpr_CurrentSlotID);
        W8(Ram::NorSpr_PropertyBits046E + x, 0x13);
        // The bottom head's jaw (the USA arm: no on-screen check).
        a = R8(Ram::Global_ScratchRAM01);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::XDisp(0x70), a);
        a = R8(Ram::NorSpr_YPosLo + x);
        c = false;
        Adc(0x10);
        W8(OAMBuffer::YDisp(0x70), a);
        W8(OAMBuffer::Tile(0x70), 0xC1);
        a = R8(OAMBuffer::Prop(0x18));
        W8(OAMBuffer::Prop(0x70), a);
        W8(OAMBuffer::Prop(0x08), a);
        a = static_cast<uint8_t>(((R8(Ram::Level_XOffscreenSpriteFlags) & 0x04) >> 2) | 0x02);
        W8(OAMTileSizeBuffer::Slot(0x70), a);
        // CODE_12CBC7: the top head's back at OAM $08.
        a = R8(Ram::NorSpr_YPosLo + x);
        c = false;
        Adc(0xFF);
        W8(OAMBuffer::YDisp(0x08), a);
        W8(OAMBuffer::Tile(0x08), R8(OAMBuffer::Tile(0x18)));
        W8(OAMBuffer::XDisp(0x08), R8(Ram::Level_SpriteTileXDispLo));
        a = 0x02;
        y = R8(Ram::Level_SpriteTileXDispHi);
        if (y != 0) a |= 0x01;
        W8(OAMTileSizeBuffer::Slot(0x08), a); // CODE_12CBE4
        // CODE_12CBE7: each head's shot.
        W8(Ram::Global_ScratchRAM05, 0x00);
        a = R8(Ram::NorSpr1F_Tryclyde_TopHeadShootAndMovementTimer + x);
        CODE_12CBF4();
        Inc(Ram::Global_ScratchRAM05);
        a = R8(Ram::NorSpr1F_Tryclyde_BottomHeadShootTimer1 + x);
        CODE_12CBF4();
    }
    // A head (after CODE_12CC4C, Y its sway step): mouth open ($52) while
    // flashing, $54 around its shot, else $56; at OAM `oam`.
    void Tryclyde_Head(uint8_t oam) {
        x = 0x52;
        a = R8(Ram::Global_ScratchRAM07);
        if (a == 0) {
            x = 0x54;
            y = static_cast<uint8_t>(y - 4);
            if (Cmp(y, 0x07), !c) x = 0x56;
        }
        y = oam; // CODE_12CB50 / CODE_12CB8C
        W8(0x02F8, y);
        W8(0x02F9, 0x00);
        CODE_12C041();
    }

    // CODE_12CBF4: a head spits a fireball (no gravity, $B1 set) when its
    // timer & $67 is $40 and he is not flashing -- 24 pixels left, the
    // bottom head's $10 lower, aimed by the player's column (DATA_119ACE/
    // DATA_119ADA).
    void CODE_12CBF4() {
        a &= 0x67;
        if (Cmp(a, 0x40) != 0) return; // CODE_12CC4B
        if (R8(Ram::NorSpr_FlashingTimer + x) != 0) return;
        if (!FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) return;
        W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_FireSpit));
        y = R8(Ram::Global_ScratchRAM00);
        a = static_cast<uint8_t>(Def::SpriteID_NorSpr20_Fireball);
        W8(Ram::NorSpr_SpriteID + y, a);
        W8(Ram::NorSpr20_Fireball_DisableGravity + y, a);
        W8(0x00B1 + y, a);
        a = R8(Ram::NorSpr_XPosLo + x);
        Sbc(0x18);
        W8(Ram::NorSpr_XPosLo + y, a);
        if (R8(Ram::Global_ScratchRAM05) != 0) {
            a = R8(Ram::NorSpr_YPosLo + x);
            c = false;
            Adc(0x10);
            W8(Ram::NorSpr_YPosLo + y, a);
        }
        a = R8(Ram::Player_XPosLo); // CODE_12CC29
        Lsr(); Lsr(); Lsr(); Lsr();
        a &= 0x0F;
        if (Cmp(a, 0x0B), c) a = 0x0B;
        x = a; // CODE_12CC37
        W8(Ram::NorSpr_YSpeed + y, R8(kDATA_119ACE + x));
        W8(Ram::NorSpr_XSpeed + y, R8(kDATA_119ADA + x));
        CODE_12CC44();
    }
    // CODE_12CC44: slot Y's property bytes (CODE_129F81); X back.
    void CODE_12CC44() {
        a = y;
        x = a;
        CODE_1299A4(); // CODE_129F81: the same instructions
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // CODE_12CC4C: a head's 16-bit X -- the sway (DATA_119ABE,y, negative)
    // plus the screen X, minus $10, with the carry chained in -- into $08,
    // and the off-screen bits for its two halves.
    void CODE_12CC4C() {
        W8(Ram::Global_ScratchRAM08, R8(Ram::Level_SpriteTileXDispLo));
        W8(Ram::Global_ScratchRAM09, R8(Ram::Level_SpriteTileXDispHi));
        W8(Ram::Level_XOffscreenSpriteFlags, 0x00);
        const uint16_t sway = static_cast<uint16_t>((R16(kDATA_119ABE + y) & 0x00FF) | 0xFF00);
        uint32_t sum = static_cast<uint32_t>(sway) + R16(Ram::Global_ScratchRAM08) + (c ? 1 : 0);
        c = sum > 0xFFFF;
        sum = (sum & 0xFFFF) + 0xFFF0 + (c ? 1 : 0);
        c = sum > 0xFFFF;
        const uint16_t headX = static_cast<uint16_t>(sum);
        W16(Ram::Global_ScratchRAM08, headX);
        if (headX & 0xFF00) W8(Ram::Level_XOffscreenSpriteFlags, static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) | 0x08));
        const uint16_t right = static_cast<uint16_t>(headX + 0x0008); // CODE_12CC74
        c = static_cast<uint32_t>(headX) + 0x0008 > 0xFFFF;
        if (right & 0xFF00) W8(Ram::Level_XOffscreenSpriteFlags, static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) | 0x04));
        a = (right & 0xFF00) ? 0x04 : 0x00; // the TSB's #$0004, or the AND's 0
        b = 0x00;
    }

    // CODE_12CC87: the neck's X -- 8 left of the body -- and the off-screen
    // bits for the body and the neck; $01 = the neck's X.
    void CODE_12CC87() {
        W8(Ram::Global_ScratchRAM08, R8(Ram::Level_SpriteTileXDispLo));
        W8(Ram::Global_ScratchRAM09, R8(Ram::Level_SpriteTileXDispHi));
        W8(Ram::Level_XOffscreenSpriteFlags, 0x00);
        if (R16(Ram::Global_ScratchRAM08) & 0xFF00) {
            W8(Ram::Level_XOffscreenSpriteFlags, static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) | 0x04));
        }
        const uint16_t body = R16(Ram::Global_ScratchRAM08); // CODE_12CCA1
        const uint16_t neck = static_cast<uint16_t>(body - 0x0008);
        c = body >= 0x0008;
        W16(Ram::Global_ScratchRAM08, neck);
        if (neck & 0xFF00) {
            W8(Ram::Level_XOffscreenSpriteFlags, static_cast<uint8_t>(R8(Ram::Level_XOffscreenSpriteFlags) | 0x08));
        }
        a = R8(Ram::Global_ScratchRAM08); // CODE_12CCB3
        W8(Ram::Global_ScratchRAM01, a);
    }

    // =====================================================================
    // Pokey ($1A)
    // =====================================================================

    // SMB2U_NorSpr1A_Pokey_InitRt ($12CDE8): a head and three segments.
    void Pokey_InitRt() {
        CODE_129F9D();
        W8(Ram::NorSpr1A_Pokey_NumberOfBodySegments + x, 0x03);
    }

    // SMB2U_NorSpr1A_Pokey_Status01 ($12CDF0): walks, turning to the player
    // every 64 frames. Hit (or picked up by the head), it splits: the head
    // (or segment) leaves, and a new Pokey one segment shorter takes its
    // place below it, drawn at once.
    void Pokey_Status01() {
        if (R8(Ram::NorSpr1A_Pokey_NumberOfBodySegments + x) == 0) {
            if (CODE_12BB1C()) return;
            if (EndSpriteProcessingIfBeingCarried()) return;
            if (CODE_12BA55()) return;
        }
        if (R8(0x5B + x) & 0x10) { // CODE_12CDFD
            CODE_12CE11();
            Inc(Ram::NorSpr_HasBeenTossedTimer + x);
            return;
        }
        if (R8(Ram::NorSpr_IsBeingCarriedFlag + x) != 0) CODE_12CE11(); // CODE_12CE0A
        else CODE_12CEBA();
    }
    // CODE_12CE11: the split.
    void CODE_12CE11() {
        a = R8(Ram::NorSpr1A_Pokey_NumberOfBodySegments + x);
        if (a == 0) {
            CODE_12CEBA(); // CODE_12CE0E
            return;
        }
        W8(0x0477 + x, a);
        W8(Ram::NorSpr1A_Pokey_NumberOfBodySegments + x, 0x00);
        W8(Ram::NorSpr_PropertyBits0489 + x, 0x02);
        W8(Ram::Global_ScratchRAM06, R8(Ram::NorSpr_SpriteListIndex + x));
        W8(Ram::NorSpr_SpriteListIndex + x, 0xFF);
        if (!FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot))) {
            CODE_12CEBA(); // CODE_12CE0E
            return;
        }
        y = R8(Ram::Global_ScratchRAM00);
        W8(Ram::NorSpr_SpriteID + y, static_cast<uint8_t>(Def::SpriteID_NorSpr1A_Pokey));
        CODE_12CC44();
        y = R8(Ram::Global_ScratchRAM00);
        W8(Ram::NorSpr_SpriteListIndex + y, R8(Ram::Global_ScratchRAM06));
        a = R8(0x0477 + x);
        c = true;
        Sbc(0x01);
        W8(Ram::NorSpr1A_Pokey_NumberOfBodySegments + y, a);
        y = a;
        a = R8(kDATA_119AE6 + y);
        y = R8(Ram::Global_ScratchRAM00);
        W8(Ram::NorSpr_PropertyBits0489 + y, a);
        W8(Ram::NorSpr_XPosLo + y, R8(Ram::NorSpr_XPosLo + x));
        W8(Ram::NorSpr_XPosHi + y, R8(Ram::NorSpr_XPosHi + x));
        a = R8(Ram::NorSpr_YPosLo + x);
        c = false;
        Adc(0x10);
        W8(Ram::NorSpr_YPosLo + y, a);
        a = R8(Ram::NorSpr_YPosHi + x);
        Adc(0x00);
        W8(Ram::NorSpr_YPosHi + y, a);
        // The new Pokey drawn now, from a fresh OAM index, $10 lower.
        W8(0x071E, R8(Ram::Level_OAMBufferIndexLo));
        W8(0x071F, R8(Ram::Level_OAMBufferIndexHi));
        {
            const uint8_t savedX = x, savedY = y; // PHX / PHY
            CODE_14E483();
            y = savedY;
            x = savedX;
        }
        W8(Ram::Level_OAMBufferIndexLo, R8(0x02F8));
        W8(Ram::Level_OAMBufferIndexHi, R8(0x02F9));
        W8(0x0720, R8(Ram::NorSpr_CurrentSlotID));
        W8(Ram::NorSpr_CurrentSlotID, y);
        a = R8(Ram::Level_SpriteTileYDispLo);
        W8(0x0721, a);
        c = false;
        Adc(0x10);
        W8(Ram::Level_SpriteTileYDispLo, a);
        x = y;
        Pokey_GFXRt();
        W8(Ram::Level_SpriteTileYDispLo, R8(0x0721));
        x = R8(0x0720);
        W8(Ram::NorSpr_CurrentSlotID, x);
        W8(Ram::Level_OAMBufferIndexLo, R8(0x071E));
        W8(Ram::Level_OAMBufferIndexHi, R8(0x071F));
        CODE_12CEBA();
    }
    // CODE_12CEBA: walk (not under the stopwatch), then drawn.
    void CODE_12CEBA() {
        if (R8(Ram::NorSpr_StopWatchTimer) == 0) {
            Inc(Ram::NorSpr1A_Pokey_TurnAroundDecisionTimer + x);
            if ((R8(Ram::NorSpr1A_Pokey_TurnAroundDecisionTimer + x) & 0x3F) == 0) CODE_129FD4();
            UpdateNormalSpritePosition_X(); // CODE_12CECA
        }
        GenericSpriteGraphicsRt(); // CODE_12CECD
    }

    // SMB2U_NorSpr1A_Pokey_Status01's GFXRt ($12CED0): the head and each
    // segment below it, each swaying by its own table (still when off
    // screen); a segment off the screen vertically is skipped (the USA
    // arm).
    void Pokey_GFXRt() {
        y = 0x00;
        if (R8(Ram::Level_XOffscreenSpriteFlags) == 0) {
            a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x18);
            Lsr(); Lsr(); Lsr();
            y = a;
        }
        W8(Ram::Global_ScratchRAM07, y); // CODE_12CEDE
        W8(0x0712, 0x00);
        W8(0x0713, 0x00);
        W8(0x0715, R8(Ram::Level_SpriteTileXDispHi));
        W8(0x0714, R8(Ram::Level_SpriteTileXDispLo));
        a = R8(kDATA_119AEA + y);
        CODE_12CF55();
        CODE_12BDCF();
        a = R8(Ram::NorSpr1A_Pokey_NumberOfBodySegments + x);
        W8(Ram::Global_ScratchRAM09, a);
        if (a == 0) {
            x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12CF52
            return;
        }
        static constexpr uint32_t kSway[] = {kDATA_119AEB, kDATA_119AEC, kDATA_119AED};
        for (unsigned segment = 0; segment < 3; ++segment) {
            if (segment == 1) CODE_14E483();
            W8(0x0712, static_cast<uint8_t>(0x10 * (segment + 1)));
            W8(0x0713, 0x00);
            x = R8(Ram::Global_ScratchRAM07);
            a = R8(kSway[segment] + x);
            CODE_12CF55();
            if (a == 0) { // the USA arm's BNE: on the screen vertically
                x = 0x6C;
                CODE_12C041();
            }
            if (segment == 2) break; // CODE_12CF52
            if (Dec(Ram::Global_ScratchRAM09) == 0) break; // CODE_12CF18 / CODE_12CF37
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12CF52
    }
    // CODE_12CF55: one row's screen X (A, a signed sway, plus $0714) into
    // $01 and the sprite's X displacement, the off-screen bit when past the
    // edge; returns (the USA arm) A = the high byte of the row's screen Y
    // (Y + $0712 - the camera): 0 on the screen.
    void CODE_12CF55() {
        W8(Ram::Level_XOffscreenSpriteFlags, 0x00);
        uint16_t sway = a;
        if (Cmp(a, 0x80), c) sway |= 0xFF00;
        const uint16_t rowX = static_cast<uint16_t>(sway + R16(0x0714)); // CODE_12CF64
        W8(Ram::Global_ScratchRAM01, static_cast<uint8_t>(rowX));
        W8(Ram::Level_SpriteTileXDispLo, static_cast<uint8_t>(rowX));
        W8(Ram::Level_SpriteTileXDispHi, static_cast<uint8_t>(rowX >> 8));
        if (rowX >> 8) W8(Ram::Level_XOffscreenSpriteFlags, 0x08);
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12CF79
        W8(0x0716, R8(Ram::Global_CameraYPosLo));
        W8(0x0717, R8(Ram::Global_CameraYPosHi));
        const uint16_t rowY = static_cast<uint16_t>(
            ((R8(Ram::NorSpr_YPosHi + x) << 8) | R8(Ram::NorSpr_YPosLo + x)) + R16(0x0712));
        const uint16_t screenY = static_cast<uint16_t>(rowY - R16(0x0716));
        c = rowY >= R16(0x0716);
        a = static_cast<uint8_t>(screenY >> 8); // XBA / AND #$00FF
        b = 0x00;
    }

    // =====================================================================
    // The Pansers ($23 red, $24 blue, $25 green)
    // =====================================================================

    // SMB2U_NorSprXX_Panser_Status01's BluePanserEntry ($12AB19): the blue
    // one turns to face the player once per cycle, then the red's routine.
    void BluePanser_Status01() {
        a = R8(Ram::NorSprXX_Panser_WaitBeforeShootingFireball + x);
        Asl();
        if (a == 0) CODE_129FD4();
        Panser_Status01();
    }

    // SMB2U_NorSprXX_Panser_Status01 ($12AB21): walks (the red one stands
    // still), and every $30 frames opens its mouth and spits a fireball
    // up at a random height, toward the player (the green one straight up).
    void Panser_Status01() {
        HandleNormalSpriteLevelCollision();
        const uint8_t sides = R8(0x5B + x); // PHA
        a = sides;
        if (a & 0x04) CODE_12B65F();
        a = static_cast<uint8_t>(sides & 0x03); // CODE_12AB34: PLA
        if (a != 0) CODE_12C24E();
        CODE_12A0B1(); // CODE_12AB3C
        W8(Ram::NorSpr_PropertyBits046E + x, 0x83);
        W8(0x6F + x, 0x02);
        if (CODE_12BB1C()) return;
        Inc(Ram::NorSprXX_Panser_WaitBeforeShootingFireball + x);
        if ((R8(Ram::NorSprXX_Panser_WaitBeforeShootingFireball + x) & 0x2F) == 0) {
            W8(Ram::NorSprXX_Panser_OpenMouthTimer + x, 0x10);
        }
        y = R8(Ram::NorSprXX_Panser_OpenMouthTimer + x); // CODE_12AB57
        if (y == 0) {
            GenericSpriteGraphicsRt(); // CODE_12ABAD
            return;
        }
        if (Cmp(y, 0x06) == 0 && FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) {
            const uint8_t id = R8(Ram::NorSpr_SpriteID + x); // PHA
            x = R8(Ram::Global_ScratchRAM00);
            a = static_cast<uint8_t>((R8(0x0587) & 0x0F) | 0xBC);
            W8(Ram::NorSpr_YSpeed + x, a);
            CheckPlayerPositionRelativeToSprite();
            a = id; // PLA
            Cmp(a, Def::SpriteID_NorSpr25_GreenPanser);
            a = R8(kDATA_1197F8 + y);
            if (c) a = 0x00;
            W8(Ram::NorSpr_XSpeed + x, a); // CODE_12AB7F
            a = R8(Ram::NorSpr_XPosLo + x);
            Sbc(0x05);
            W8(Ram::NorSpr_XPosLo + x, a);
            a = R8(Ram::NorSpr_XPosHi + x);
            Sbc(0x00);
            W8(Ram::NorSpr_XPosHi + x, a);
            W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr20_Fireball));
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Podoboo));
            CODE_1299A4(); // CODE_129F81: the same instructions
            x = R8(Ram::NorSpr_CurrentSlotID);
        }
        // CODE_12AB9B: the open mouth ($AE, the second name table).
        W8(Ram::NorSpr_PropertyBits0065 + x, static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) | 0x10));
        a = 0xAE;
        GenericSpriteGraphicsRt_Entry2();
        W8(Ram::NorSpr_PropertyBits0065 + x, static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0xEF));
    }

    // =====================================================================
    // Generators ($47 Albatosses, $48 Yellow Beezos)
    // =====================================================================

    // SMB2U_CheckIfGeneratorShouldSpawnNewSprite ($12AAAD): every ~85
    // frames (the counter +3 wrapping), unless the stopwatch runs, a free
    // slot (from 5) for the new sprite -- X = it, Y = the side (0 right on
    // frames with bit 6 set, else 1), A = the camera's X. False (the PLA/PLA
    // return out of the generator) otherwise.
    bool CheckIfGeneratorShouldSpawnNewSprite() {
        if (R8(Ram::NorSpr_StopWatchTimer) != 0) return false;
        a = R8(Ram::Level_SpawnNextGeneratedSpriteCounter);
        c = false;
        Adc(0x03);
        W8(Ram::Level_SpawnNextGeneratedSpriteCounter, a);
        if (!c) return false;
        if (!FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) return false;
        y = 0x00;
        if ((R8(Ram::Global_FrameCounter) & 0x40) == 0) ++y;
        x = R8(Ram::Global_ScratchRAM00); // CODE_12AACB
        a = R8(Ram::Global_CameraXPosLo);
        return true;
    }

    // SMB2U_GenSpr47_AlbatossGenerator ($12AA48): an Albatoss carrying a
    // Bob-omb from either side, $20-$3F below the camera, at double speed.
    void AlbatossGenerator() {
        if (!CheckIfGeneratorShouldSpawnNewSprite()) return;
        Adc(R8(kDATA_1197F2 + y));
        W8(Ram::NorSpr_XPosLo + x, a);
        a = R8(Ram::Global_CameraXPosHi);
        Adc(R8(kDATA_1197F4 + y));
        W8(Ram::NorSpr_XPosHi + x, a);
        W8(Ram::Global_ScratchRAM01, y);
        W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr0A_AlbatossCarryingBobomb));
        CODE_1299A4(); // CODE_129F81: the same instructions
        a = static_cast<uint8_t>(R8(0x0587) & 0x1F);
        Adc(0x20);
        W8(Ram::NorSpr_YPosLo + x, a);
        a = R8(Ram::Global_CameraYPosHi);
        Adc(0x00);
        W8(Ram::NorSpr_YPosHi + x, a);
        y = R8(Ram::Global_ScratchRAM01);
        CODE_129FD7();
        AslM(Ram::NorSpr_XSpeed + x);
    }

    // SMB2U_GenSpr48_YellowBeezoGenerator ($12AA79): a Yellow Beezo from
    // either side at the top of the camera, diving at the player's row.
    void YellowBeezoGenerator() {
        if (!CheckIfGeneratorShouldSpawnNewSprite()) return;
        c = false;
        Adc(R8(kDATA_1197F6 + y));
        W8(Ram::NorSpr_XPosLo + x, a);
        a = R8(Ram::Level_IsHorizontalLevelFlag);
        if (a != 0) {
            a = R8(Ram::Global_CameraXPosHi);
            Adc(0x00);
        }
        W8(Ram::NorSpr_XPosHi + x, a); // CODE_12AA91
        W8(Ram::NorSpr_YPosLo + x, R8(Ram::Global_CameraYPosLo));
        W8(Ram::NorSpr_YPosHi + x, R8(Ram::Global_CameraYPosHi));
        W8(Ram::Global_ScratchRAM01, y);
        W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr0F_YellowBeezo));
        CODE_1299A4(); // CODE_129F81: the same instructions
        y = R8(Ram::Global_ScratchRAM01);
        CODE_129FD7();
        CODE_129FFE();
    }
