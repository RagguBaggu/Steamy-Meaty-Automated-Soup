// SMB2U M4 sprites, group C: worlds 3-4's enemies (included inside
// SpriteEngine in Sprites.cpp).
//
// dispatch: status $12C97A (ID $08)      -> Ostro_Status01()
// dispatch: draw   $12C8FD (ID $08)      -> CODE_12C8FD()   (Y = the sprite ID)
// dispatch: draw   $12C1A1 (ID $04)      -> CODE_12C1A7()
// dispatch: init   $12B27D (ID $0B)      -> RightFlyingAlbatoss_InitRt()
// dispatch: init   $12B276 (ID $0C)      -> LeftFlyingAlbatoss_InitRt()
// dispatch: status $12B29D (IDs $0A-$0C) -> Albatoss_Status01()
// dispatch: draw   $12BCE9 (IDs $0A-$0C) -> CODE_12BCEF()
// dispatch: status $12D796 (ID $29)      -> Flurry_Status01()
// dispatch: init   $12A9CB (IDs $15/$16) -> EnemySpawningVase_InitRt()
// dispatch: status $12AC25 (IDs $15/$16) -> EnemySpawningVase_Status01()
// dispatch: status $12D440 (ID $26)      -> Autobomb_Status01()
// dispatch: draw   $12D50D (ID $26)      -> CODE_12D50D()
// dispatch: status $12B2E6 (ID $27)      -> AutobombFireball_Status01()
// dispatch: init   $12D595 (ID $28)      -> WaterSpout_InitRt()
// dispatch: status $12D59D (ID $28)      -> WaterSpout_Status01()
// dispatch: draw   $12D5D6 (ID $28)      -> CODE_12D5D6()

    static constexpr uint32_t kDATA_119ABC = 0x119ABC; // Ostro's rider's X offset by facing
    static constexpr uint32_t kDATA_11981F = 0x11981F; // a flying Albatoss's X from the camera
    static constexpr uint32_t kDATA_139102 = 0x139102; // the Albatoss's wing tiles per frame
    static constexpr uint32_t kDATA_119986 = 0x119986; // Porcupo's spikes' Y wobble
    static constexpr uint32_t kDATA_11997E = 0x11997E; // ...their X wobble
    static constexpr uint32_t kDATA_119B0F = 0x119B0F; // Flurry's top speed by side
    static constexpr uint32_t kDATA_119B11 = 0x119B11; // ...its acceleration

    // =====================================================================
    // Ostro ($08)
    // =====================================================================

    // CODE_12BDD8: drawn with the tile set of sprite ID Y.
    void CODE_12BDD8() {
        a = R8(kDATA_11993B + y);
        GenericSpriteGraphicsRt_Entry2();
    }

    // CODE_129FD1: the property bytes, then face and walk toward the
    // player (CODE_129FD4).
    void CODE_129FD1() {
        CODE_1299A4(); // CODE_129F81: the same instructions
        CODE_129FD4();
    }

    // CODE_12C8FD: Ostro drawn with the tile set of ID Y, then (the USA arm:
    // on the screen vertically) its Shy Guy rider two pixels up, shifted
    // by its facing, with properties forced to palette 1.
    void CODE_12C8FD() {
        CODE_12BDD8();
        a = static_cast<uint8_t>(R8(Ram::Level_YOffscreenSpriteFlag) | R8(Ram::NorSpr08_Ostro_NoShyGuyRiderFlag + x));
        if (a != 0) return; // CODE_12C935
        a = R8(Ram::NorSpr_YPosLo + x);
        c = true;
        Sbc(0x02);
        W8(Ram::Global_ScratchRAM00, a);
        CODE_12C936();
        CODE_14E483();
        const uint8_t saved = R8(0x0213); // PHA
        a = static_cast<uint8_t>((saved & 0xF1) | 0x02);
        W8(0x0213, a);
        if (Cmp(a, 0xA3) == 0) {
            a = R8(Ram::Global_ScratchRAM00); // the USA arm
            c = false;
            Adc(0x10);
            W8(Ram::Global_ScratchRAM00, a);
        }
        x = 0x78; // CODE_12C92A
        CODE_12C041();
        a = saved; // PLA
        W8(0x0213, a);
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // CODE_12C936: the rider's screen X -- the sprite's X plus the signed
    // DATA_119ABC offset for its facing, less the camera's -- into $01 and
    // the X displacement, the off-screen bit set past the edge.
    void CODE_12C936() {
        y = R8(Ram::NorSpr_FacingDirection + x);
        W8(Ram::Level_XOffscreenSpriteFlags, 0x00);
        W8(0x0712, R8(Ram::NorSpr_XPosLo + x));
        W8(0x0713, R8(Ram::NorSpr_XPosHi + x));
        W8(0x0714, R8(Ram::Global_CameraXPosLo));
        W8(0x0715, R8(Ram::Global_CameraXPosHi));
        uint16_t offset = static_cast<uint16_t>(R16(kDATA_119ABC - 1 + y) & 0x00FF);
        if (offset >= 0x0080) offset |= 0xFF00;
        const uint16_t sum = static_cast<uint16_t>(offset + R16(0x0712)); // CODE_12C960
        const uint16_t rider = static_cast<uint16_t>(sum - R16(0x0714));
        c = sum >= R16(0x0714);
        a = static_cast<uint8_t>(rider);
        W8(Ram::Level_SpriteTileXDispLo, a);
        W8(Ram::Global_ScratchRAM01, a);
        a = static_cast<uint8_t>(rider >> 8);
        b = static_cast<uint8_t>(rider);
        W8(Ram::Level_SpriteTileXDispHi, a);
        if (a != 0) {
            a = 0x08;
            W8(Ram::Level_XOffscreenSpriteFlags, a);
        }
    }

    // SMB2U_NorSpr08_Ostro_Status01 ($12C97A): runs back and forth, hopping
    // on each landing. Its rider stomped off, it runs on alone ($B1 set);
    // picked up by its rider... the rider becomes a Shy Guy in the player's
    // hands and a new riderless Ostro takes its place.
    void Ostro_Status01() {
        if (R8(Ram::NorSpr08_Ostro_NoShyGuyRiderFlag + x) != 0) {
            CODE_12CA20();
            return;
        }
        if (R8(Ram::NorSpr_IsBeingCarriedFlag + x) != 0) { // CODE_12C981
            W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr01_RedShyGuy));
            CODE_1299A4(); // CODE_129F81: the same instructions
            W8(0x0716, R8(Ram::Level_SpriteTileXDispLo));
            W8(0x0717, R8(Ram::Level_SpriteTileXDispHi));
            const uint8_t flags = R8(Ram::Level_XOffscreenSpriteFlags); // PHA
            CODE_12C936();
            y = R8(Ram::NorSpr_SpriteID + x);
            CODE_12BDD8();
            W8(Ram::Level_XOffscreenSpriteFlags, flags); // PLA
            W8(Ram::Level_SpriteTileXDispHi, R8(0x0717));
            W8(Ram::Level_SpriteTileXDispLo, R8(0x0716));
            if (!FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot))) return; // CODE_12CA02
            y = R8(Ram::Global_ScratchRAM00);
            a = static_cast<uint8_t>(Def::SpriteID_NorSpr08_Ostro);
            W8(Ram::NorSpr_SpriteID + y, a);
            W8(Ram::NorSpr08_Ostro_NoShyGuyRiderFlag + y, a);
            W8(0x009F + y, R8(Ram::NorSpr08_Ostro_AnimationFrame + x));
            W8(Ram::NorSpr_XPosLo + y, R8(Ram::NorSpr_XPosLo + x));
            W8(Ram::NorSpr_XPosHi + y, R8(Ram::NorSpr_XPosHi + x));
            W8(Ram::NorSpr_FacingDirection + y, R8(Ram::NorSpr_FacingDirection + x));
            W8(Ram::NorSpr_SpriteListIndex + y, R8(Ram::NorSpr_SpriteListIndex + x));
            W8(Ram::NorSpr_SpriteListIndex + x, 0xFF);
            W8(Ram::NorSpr_XSpeed + y, R8(Ram::NorSpr_XSpeed + x));
            x = y;
            CODE_1299A4(); // CODE_129F81: the same instructions
            {
                const uint8_t savedX = x; // PHX
                CODE_14E483();
                x = savedX;
            }
            y = R8(Ram::NorSpr_SpriteID + x);
            CODE_12C8FD();
            W8(0x02F8, R8(Ram::Level_OAMBufferIndexLo));
            W8(0x02F9, R8(Ram::Level_OAMBufferIndexHi));
            x = R8(Ram::NorSpr_CurrentSlotID);
            return;
        }
        // CODE_12CA03: stomped, the rider jumps off (as a new Shy Guy).
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x10);
        if (a != 0) {
            Inc(Ram::NorSpr08_Ostro_NoShyGuyRiderFlag + x);
            W8(Ram::NorSpr08_Ostro_AnimationFrame + x, a);
            if (FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) {
                y = R8(Ram::Global_ScratchRAM00);
                W8(Ram::NorSpr_XSpeed + y, R8(Ram::NorSpr_XSpeed + x));
                W8(0x0453 + y, 0x20);
                CODE_12CA31();
                return;
            }
        }
        CODE_12CA20();
    }
    // CODE_12CA20: carried under the stopwatch it keeps its frame; the
    // shared checks, then the walk.
    void CODE_12CA20() {
        if (R8(Ram::NorSpr_IsBeingCarriedFlag + x) != 0 && R8(Ram::NorSpr_StopWatchTimer) != 0) {
            Dec(Ram::NorSpr08_Ostro_AnimationFrame + x);
        }
        if (EndSpriteProcessingIfBeingCarried()) return; // CODE_12CA2B
        if (CODE_12BB1C()) return;
        CODE_12CA31();
    }
    // CODE_12CA31
    void CODE_12CA31() {
        if (R8(Ram::NorSpr_StopWatchTimer) != 0) {
            if (R8(Ram::NorSpr_HasBeenTossedTimer + x) == 0) {
                GenericSpriteGraphicsRt(); // CODE_12CA7D
                return;
            }
        } else {
            HandleNormalSpriteLevelCollision(); // CODE_12CA3D
        }
        // CODE_12CA40
        if (R8(0x5B + x) & R8(Ram::NorSpr_FacingDirection + x)) CODE_12C24E();
        if (R8(0x5B + x) & 0x04) { // CODE_12CA49: landed: hop again
            if (R8(Ram::NorSpr_HasBeenTossedTimer + x) != 0) {
                W8(Ram::NorSpr_HasBeenTossedTimer + x, 0x00);
                CODE_129FD1();
            }
            // CODE_12CA5C
            W8(Ram::NorSpr08_Ostro_AnimationFrame + x, static_cast<uint8_t>(R8(Ram::NorSpr08_Ostro_AnimationFrame + x) ^ 0x08));
            CODE_12B65F();
            W8(Ram::NorSpr_YSpeed + x, 0xF0);
        }
        Inc(Ram::NorSpr08_Ostro_TurnAroundDecisionTimer + x); // CODE_12CA69
        if (R8(Ram::NorSpr08_Ostro_NoShyGuyRiderFlag + x) == 0 &&
            (R8(Ram::NorSpr08_Ostro_TurnAroundDecisionTimer + x) & 0x3F) == 0) {
            CODE_129FD4();
        }
        CODE_12A0B1(); // CODE_12CA7A
        GenericSpriteGraphicsRt(); // CODE_12CA7D
    }

    // =====================================================================
    // Porcupo ($04)
    // =====================================================================

    // CODE_12C1A7 ($12C1A1): Porcupo drawn, then (the USA arm: on the
    // screen) its spiky back wobbled by its walk frame and facing.
    void CODE_12C1A7() {
        CODE_12BDCF();
        if (R8(Ram::Level_XOffscreenSpriteFlags) & 0x0C) return; // CODE_12C1DF
        a = static_cast<uint8_t>(R8(0x9F + x) & 0x0C);
        Lsr(); Lsr();
        W8(Ram::Global_ScratchRAM00, a);
        // REP #$30: $6F,x (and the next byte) * 4 + $00-$01, with the carry
        // of the second ASL.
        c = (R16(0x6F + x) & 0x4000) != 0; // the second ASL's carry
        const uint16_t v = static_cast<uint16_t>(R16(0x6F + x) << 2);
        const uint32_t sum = static_cast<uint32_t>(v) + R16(Ram::Global_ScratchRAM00) + (c ? 1 : 0);
        c = sum > 0xFFFF;
        const uint16_t index = static_cast<uint16_t>(sum & 0x00FF);
        const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        a = R8(OAMBuffer::YDisp(0) + y16);
        Adc(R8(kDATA_119986 + index));
        W8(OAMBuffer::YDisp(0) + y16, a);
        a = R8(OAMBuffer::XDisp(0) + y16);
        Adc(R8(kDATA_11997E + index));
        W8(OAMBuffer::XDisp(0) + y16, a);
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12C1DD
        y = static_cast<uint8_t>(y16);
    }

    // =====================================================================
    // The Albatosses ($0A carrying a Bob-omb, $0B right, $0C left)
    // =====================================================================

    // SMB2U_NorSpr0B_RightFlyingAlbatoss_InitRt ($12B27D) / ..._0C_Left
    // ($12B276): empty-handed, at the camera's edge, flying across.
    void RightFlyingAlbatoss_InitRt() {
        CODE_129F9D();
        a = 0x10;
        CODE_12B288();
    }
    void LeftFlyingAlbatoss_InitRt() {
        CODE_129F9D();
        a = 0xF0;
        CODE_12B288();
    }
    void CODE_12B288() {
        W8(Ram::NorSpr_XSpeed + x, a);
        Inc(Ram::NorSprXX_Albatoss_IsNotCarryingBobOmb + x);
        a = R8(Ram::NorSpr_SpriteID + x);
        c = true;
        Sbc(static_cast<uint8_t>(Def::SpriteID_NorSpr0B_RightFlyingAlbatoss));
        y = a;
        a = R8(Ram::Global_CameraXPosLo);
        Adc(R8(kDATA_11981F + y));
        W8(Ram::NorSpr_XPosLo + x, a);
        a = R8(Ram::Global_CameraXPosHi);
        Adc(R8(kDATA_11981F + 1 + y));
        W8(Ram::NorSpr_XPosHi + x, a);
    }

    // SMB2U_NorSprXX_Albatoss_Status01 ($12B29D): flaps (7 frames, one
    // every 8); carrying a Bob-omb, it drops it once within $30 pixels of
    // the player (or when hit), then flies on.
    void Albatoss_Status01() {
        if ((R8(Ram::Global_FrameCounter) & 0x07) == 0) Inc(0x9F + x);
        a = R8(0x9F + x); // CODE_12B2AB
        if (Cmp(a, 0x07), c) W8(0x9F + x, 0x00);
        CODE_12BCEF(); // CODE_12B2B3
        if (R8(Ram::NorSprXX_Albatoss_IsNotCarryingBobOmb + x) != 0) {
            if (CODE_12BB1C()) return; // CODE_12B2E6
            UpdateNormalSpritePosition_X(); // CODE_12B2E9
            return;
        }
        bool drop = (R8(0x5B + x) & 0x10) != 0;
        if (!drop) {
            CheckPlayerPositionRelativeToSprite();
            a = R8(Ram::Global_ScratchRAM0F);
            Adc(0x30);
            drop = (Cmp(a, 0x60), !c);
        }
        if (drop && FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) { // CODE_12B2CB
            x = R8(Ram::Global_ScratchRAM00);
            W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr09_BobOmb));
            a = R8(Ram::NorSpr_YPosLo + x);
            Adc(0x10);
            W8(Ram::NorSpr_YPosLo + x, a);
            BobOmb_InitRt();
            x = R8(Ram::NorSpr_CurrentSlotID);
            Inc(Ram::NorSprXX_Albatoss_IsNotCarryingBobOmb + x);
        }
        UpdateNormalSpritePosition_X(); // CODE_12B2E3 -> CODE_12B2E9
    }

    // CODE_12BCEF ($12BCE9): the Albatoss's wings (CODE_139110), then --
    // carrying, and on the screen vertically (the USA arm) -- its Bob-omb
    // hanging $10 below and 8 right, as the tile set's last row (CODE_12BEFD).
    void CODE_12BCEF() {
        const uint8_t flags = R8(Ram::Level_XOffscreenSpriteFlags); // PHA
        CODE_139110();
        a = flags; // PLA
        Asl();
        W8(Ram::Level_XOffscreenSpriteFlags, a);
        a = static_cast<uint8_t>(R8(0xB1 + x) | R8(Ram::Level_YOffscreenSpriteFlag));
        if (a != 0) return; // CODE_12BD54
        a = R8(Ram::Level_SpriteTileYDispLo);
        c = false;
        Adc(0x10);
        W8(Ram::Global_ScratchRAM00, a);
        a = R8(Ram::Level_SpriteTileXDispLo);
        c = false;
        Adc(0x08);
        W8(Ram::Global_ScratchRAM01, a);
        W8(Ram::Global_ScratchRAM02, R8(0x6F + x));
        a = 0x03;
        W8(Ram::Global_ScratchRAM03, a);
        W8(Ram::Global_ScratchRAM05, a);
        W8(0x0213, static_cast<uint8_t>((R8(0x0213) & 0x71) | 0x01));
        CODE_14E483();
        W8(Ram::Global_ScratchRAM0B, 0x00);
        x = 0x14;
        CODE_12BEFD();
    }

    // CODE_139110 ($139110): the Albatoss's two 16-pixel wing tiles at the
    // OAM index (the USA arm: only from X -$80 to $17F, and on the screen
    // vertically), frame $9F, flipped by its facing.
    void CODE_139110() {
        W8(0x0712, R8(Ram::Level_SpriteTileXDispLo));
        W8(0x0713, R8(Ram::Level_SpriteTileXDispHi));
        const uint16_t dispX = R16(0x0712);
        const bool inRange = (dispX & 0x8000) ? dispX >= 0xFF80 : dispX < 0x0180;
        c = (dispX & 0x8000) ? dispX >= 0xFF80 : dispX >= 0x0180;
        a = static_cast<uint8_t>(dispX);
        b = static_cast<uint8_t>(dispX >> 8);
        if (!inRange) return; // CODE_139137
        if (R8(Ram::Level_YOffscreenSpriteFlag) != 0) return; // CODE_139131
        W8(Ram::Global_ScratchRAM01, R8(Ram::Level_SpriteTileYDispLo)); // CODE_13913A
        a = R8(0x6F + x);
        Lsr();
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0x80);
        if (c) a |= 0x40;
        W8(Ram::Global_ScratchRAM02, a); // CODE_13914C
        uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        const uint16_t x16 = static_cast<uint16_t>((R16(0x9F + x) & 0x00FF) << 1);
        const uint16_t right = static_cast<uint16_t>(R16(0x0712) + 0x0010);
        W8(0x0714, static_cast<uint8_t>(right >> 8));
        a = R8(0x0712);
        W8(OAMBuffer::XDisp(0) + y16, a);
        c = false;
        Adc(0x10);
        W8(OAMBuffer::XDisp(1) + y16, a);
        a = R8(Ram::Global_ScratchRAM01);
        W8(OAMBuffer::YDisp(0) + y16, a);
        W8(OAMBuffer::YDisp(1) + y16, a);
        W8(OAMBuffer::Tile(0) + y16, R8(kDATA_139102 + x16));
        W8(OAMBuffer::Tile(1) + y16, R8(kDATA_139102 + 1 + x16));
        a = static_cast<uint8_t>(R8(Ram::Global_ScratchRAM02) | 0x23);
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        if (a & 0x40) {
            const uint8_t t = R8(OAMBuffer::Tile(0) + y16);
            W8(OAMBuffer::Tile(0) + y16, R8(OAMBuffer::Tile(1) + y16));
            W8(OAMBuffer::Tile(1) + y16, t);
            a = t;
        }
        y16 = static_cast<uint16_t>(y16 >> 2); // CODE_1391A5
        a = R8(0x0713);
        if (Neg(a)) a = static_cast<uint8_t>(-a);
        a = static_cast<uint8_t>((a & 0x01) | 0x02); // CODE_1391B5
        W8(OAMTileSizeBuffer::Slot(0) + y16, a);
        a = R8(0x0714);
        if (Neg(a)) a = static_cast<uint8_t>(-a);
        a = static_cast<uint8_t>((a & 0x01) | 0x02); // CODE_1391C4
        W8(OAMTileSizeBuffer::Slot(1) + y16, a);
        x = R8(Ram::NorSpr_CurrentSlotID);
        y = static_cast<uint8_t>(y16);
    }

    // =====================================================================
    // Flurry ($29)
    // =====================================================================

    // SMB2U_NorSpr29_Flurry_Status01 ($12D796): a walker off the ice; on
    // ice (tile $26 under it) it slides toward the player, accelerating on
    // every other frame. Thrown, it bounces once if falling fast.
    void Flurry_Status01() {
        Inc(0x9F + x);
        if (CODE_12BB1C()) return;
        if (EndSpriteProcessingIfBeingCarried()) return;
        HandleNormalSpriteLevelCollision();
        if (R8(0x5B + x) & 0x03) CODE_12C24E();
        if (R8(0x5B + x) & 0x04) { // CODE_12D7AA
            const uint8_t speed = R8(Ram::NorSpr_YSpeed + x); // PHA
            CODE_12B65F();
            a = speed; // PLA
            y = R8(Ram::NorSpr_HasBeenTossedTimer + x);
            if (y != 0) {
                if (!Neg(static_cast<uint8_t>(a - 0x18))) {
                    CODE_12B641();
                    W8(Ram::NorSpr_YSpeed + x, 0xF0);
                    CODE_12D7F7();
                    return;
                }
                W8(Ram::NorSpr_HasBeenTossedTimer + x, 0x00); // CODE_12D7C9
                CODE_1299A4(); // CODE_129F81: the same instructions
            }
        }
        // CODE_12D7D1
        a = R8(Ram::Global_ScratchRAM0E);
        if (Cmp(a, 0x26) != 0) {
            Dec(0x9F + x);
            CODE_12B4DA();
            return;
        }
        CheckPlayerPositionRelativeToSprite(); // CODE_12D7DC
        ++y;
        W8(Ram::NorSpr_FacingDirection + x, y);
        if ((R8(Ram::Global_FrameCounter) & 0x01) == 0) {
            a = R8(Ram::NorSpr_XSpeed + x);
            if (Cmp(a, R8(kDATA_119B0F + y)) != 0) {
                c = false;
                Adc(R8(kDATA_119B11 + y));
                W8(Ram::NorSpr_XSpeed + x, a);
                Inc(0x9F + x);
            }
        }
        CODE_12D7F7();
    }
    void CODE_12D7F7() {
        CODE_12A0B1();
        Inc(0x04A4 + x);
        GenericSpriteGraphicsRt();
    }

    // =====================================================================
    // The enemy-spawning vases ($15 Shy Guys, $16 Bob-ombs)
    // =====================================================================

    // SMB2U_NorSprXX_EnemySpawningVase_InitRt ($12A9CB): the first one out
    // in $30 frames.
    void EnemySpawningVase_InitRt() {
        CODE_129F9D();
        W8(0x9F + x, 0x50);
    }

    // SMB2U_NorSprXX_EnemySpawningVase_Status01 ($12AC25): invisible; gone
    // when its tile no longer blocks sideways; every $80 frames it pops out
    // a Shy Guy (or a Bob-omb at double speed) jumping up out of its top.
    void EnemySpawningVase_Status01() {
        HandleNormalSpriteLevelCollision();
        a &= 0x03;
        if (a == 0) {
            SubOffScreen_EraseSprite();
            return;
        }
        Inc(0x9F + x); // CODE_12AC35
        a = R8(0x9F + x);
        Asl();
        if (a != 0) return; // CODE_12AC7D
        if (!FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) return;
        y = R8(Ram::Global_ScratchRAM00);
        a = R8(Ram::NorSpr_XPosLo + y);
        c = true;
        Sbc(0x06);
        W8(Ram::NorSpr_XPosLo + y, a);
        a = R8(Ram::NorSpr_YPosLo + y);
        Sbc(0x04);
        W8(Ram::NorSpr_YPosLo + y, a);
        a = R8(Ram::NorSpr_YPosHi + y);
        Sbc(0x00);
        W8(Ram::NorSpr_YPosHi + y, a);
        W8(0x0480 + y, 0x1A);
        W8(Ram::NorSpr_YSpeed + y, 0xF8);
        a = R8(Ram::NorSpr_SpriteID + x);
        if (Cmp(a, Def::SpriteID_NorSpr16_VaseBobOmbSpawner) != 0) return;
        W8(Ram::NorSpr_SpriteID + y, static_cast<uint8_t>(Def::SpriteID_NorSpr09_BobOmb));
        a = R8(Ram::NorSpr_XSpeed + y);
        Asl();
        W8(Ram::NorSpr_XSpeed + y, a);
        W8(Ram::NorSpr09_BobOmb_WaitBeforeExplosionTimer + y, 0xFF);
    }

    // =====================================================================
    // Autobomb ($26) and its fireball ($27)
    // =====================================================================

    // SMB2U_NorSpr1C_Birdo_Status01's CODE_12B013: slot X becomes sprite A,
    // 3 pixels lower and out of the spitter's mouth (DATA_11980E by its
    // facing), with its property bytes -- then the spitter drawn (JMP
    // CODE_12B02A), which is what leaves the Autobomb's $00 changed.
    void CODE_12B013() {
        W8(Ram::NorSpr_SpriteID + x, a);
        a = R8(Ram::NorSpr_YPosLo + x);
        c = false;
        Adc(0x03);
        W8(Ram::NorSpr_YPosLo + x, a);
        y = R8(Ram::NorSpr_FacingDirection + x);
        a = R8(Ram::NorSpr_XPosLo + x);
        Adc(R8(kDATA_11980E + y));
        W8(Ram::NorSpr_XPosLo + x, a);
        CODE_1299A4(); // CODE_129F81: the same instructions
        x = R8(Ram::NorSpr_CurrentSlotID);
        GenericSpriteGraphicsRt(); // CODE_12B02A: JMP
    }

    // SMB2U_NorSpr26_Autobomb_Status01 ($12D440): rolls toward the player
    // (turning every 128 frames) with a Shy Guy at the wheel who fires every
    // 128; stomped or grabbed, the driver becomes a Shy Guy (in the player's
    // hands) and a driverless Autobomb takes over, drawn at once.
    void Autobomb_Status01() {
        if (R8(Ram::NorSpr26_Autobomb_NoShyGuyRiderFlag + x) == 0 &&
            ((R8(0x5B + x) & 0x10) | R8(Ram::NorSpr_IsBeingCarriedFlag + x)) != 0) {
            W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr01_RedShyGuy));
            CODE_1299A4(); // CODE_129F81: the same instructions
            W8(Ram::Global_ScratchRAM06, R8(Ram::NorSpr_SpriteListIndex + x));
            W8(Ram::NorSpr_SpriteListIndex + x, 0xFF);
            if (FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) {
                y = R8(Ram::Global_ScratchRAM00);
                W8(Ram::NorSpr_SpriteListIndex + y, R8(Ram::Global_ScratchRAM06));
                W8(Ram::NorSpr_XPosLo + y, R8(Ram::NorSpr_XPosLo + x));
                W8(Ram::NorSpr_XPosHi + y, R8(Ram::NorSpr_XPosHi + x));
                x = R8(Ram::Global_ScratchRAM00);
                W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr26_Autobomb));
                CODE_129FD1();
                Inc(Ram::NorSpr26_Autobomb_NoShyGuyRiderFlag + x);
                CODE_1299A4(); // CODE_129F81: the same instructions
                W8(Ram::NorSpr_PropertyBits0489 + x, 0x04);
                const uint8_t indexLo = R8(Ram::Level_OAMBufferIndexLo); // PHA
                const uint8_t indexHi = R8(Ram::Level_OAMBufferIndexHi); // PHA
                {
                    const uint8_t savedX = x; // PHX
                    CODE_14E483();
                    x = savedX;
                }
                W8(Ram::Level_OAMBufferIndexLo, R8(0x02F8));
                W8(Ram::Level_OAMBufferIndexHi, R8(0x02F9));
                CODE_12D50D();
                W8(Ram::Level_OAMBufferIndexHi, indexHi); // PLA
                W8(Ram::Level_OAMBufferIndexLo, indexLo);
                x = R8(Ram::NorSpr_CurrentSlotID);
                a = R8(Ram::Level_SpriteTileYDispLo);
                c = false;
                Adc(0xE5);
                W8(Ram::Level_SpriteTileYDispLo, a);
            }
        }
        // CODE_12D4B6
        if (CODE_12BB1C()) return;
        HandleNormalSpriteLevelCollision();
        const uint8_t sides = R8(0x5B + x); // PHA
        if (sides & 0x04) CODE_12B65F();
        if (sides & 0x03) { // CODE_12D4C6
            CODE_12C24E();
            UpdateNormalSpritePosition_X();
        }
        Inc(Ram::NorSpr26_Autobomb_ShootFireballTimer + x); // CODE_12D4D1
        if (R8(Ram::NorSpr26_Autobomb_NoShyGuyRiderFlag + x) == 0) {
            a = x;
            Asl(); Asl(); Asl(); Asl();
            Adc(R8(Ram::Global_FrameCounter));
            a &= 0x7F;
            if (a == 0) CODE_129FD4();
            if ((R8(Ram::NorSpr26_Autobomb_ShootFireballTimer + x) & 0x7F) == 0) { // CODE_12D4E5
                CODE_129FD4();
                if (SpawnBulletProjectile_LowPriority()) {
                    W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_FireSpit));
                    x = R8(Ram::Global_ScratchRAM00);
                    a = static_cast<uint8_t>(Def::SpriteID_NorSpr27_AutombombFireball);
                    CODE_12B013();
                    x = R8(Ram::Global_ScratchRAM00);
                    Dec(Ram::NorSpr_YPosLo + x);
                    Dec(Ram::NorSpr_YPosLo + x);
                    x = R8(Ram::NorSpr_CurrentSlotID);
                }
            }
        }
        CODE_12A0B1(); // CODE_12D507
        GenericSpriteGraphicsRt();
    }

    // CODE_12D50D: the Autobomb drawn -- dying, one frame ($72); else its
    // driver (flashing palette 2, $78) $0B up in a fresh OAM pair, then the
    // cannon body ($74) at the next OAM entry, properties $50 (or $52
    // without a driver).
    void CODE_12D50D() {
        a = R8(Ram::NorSpr_CurrentStatus + x);
        if (Cmp(a, Def::NorSprStatus01_Normal) != 0) {
            a = 0xC1;
            W8(Ram::NorSpr_PropertyBits0065 + x, a);
            W8(Ram::NorSpr26_Autobomb_ShootFireballTimer + x, a);
            a = 0x72;
            GenericSpriteGraphicsRt_Entry2();
            return;
        }
        if (R8(Ram::NorSpr26_Autobomb_NoShyGuyRiderFlag + x) == 0) { // CODE_12D51E
            const uint8_t indexLo = R8(Ram::Level_OAMBufferIndexLo); // PHA
            const uint8_t indexHi = R8(Ram::Level_OAMBufferIndexHi); // PHA
            a = R8(Ram::Level_SpriteTileYDispLo);
            c = false;
            Adc(0xF5);
            W8(Ram::Level_SpriteTileYDispLo, a);
            {
                const uint8_t savedX = x; // PHX
                CODE_14E483();
                x = savedX;
            }
            W8(Ram::Level_OAMBufferIndexLo, R8(0x02F8));
            W8(Ram::Level_OAMBufferIndexHi, R8(0x02F9));
            W8(Ram::NorSpr_FlashingTimer + x, 0x02);
            {
                const uint8_t savedX = x; // PHX
                a = 0x78;
                GenericSpriteGraphicsRt_Entry2();
                x = savedX;
            }
            W8(Ram::NorSpr_FlashingTimer + x, 0x00);
            W8(Ram::Level_OAMBufferIndexHi, indexHi); // PLA
            W8(Ram::Level_OAMBufferIndexLo, indexLo);
        }
        // CODE_12D55C
        W8(Ram::Level_SpriteTileYDispLo, R8(Ram::NorSpr_YPosLo + x));
        {
            const uint8_t savedX = x; // PHX
            CODE_12BDCF();
            x = savedX;
        }
        W8(0x6F + x, 0x02);
        W16(Ram::Level_OAMBufferIndexLo, static_cast<uint16_t>(R16(Ram::Level_OAMBufferIndexLo) + 0x0004));
        W8(Ram::Level_SpriteTileYDispLo, R8(Ram::Global_ScratchRAM00));
        W8(Ram::NorSpr_PropertyBits046E + x, 0xD0);
        {
            const uint8_t savedX = x; // PHX
            a = 0x74;
            GenericSpriteGraphicsRt_Entry2();
            x = savedX;
        }
        a = 0x50;
        y = R8(Ram::NorSpr26_Autobomb_NoShyGuyRiderFlag + x);
        if (y != 0) a = 0x52;
        W8(Ram::NorSpr_PropertyBits046E + x, a); // CODE_12D591
    }

    // SMB2U_NorSpr27_AutobombFireball_Status01 ($12B2E6): a bullet's
    // routine, with its palette's top bit flickering with frame bit 2.
    void AutobombFireball_Status01() {
        CODE_12B2FC();
        AslM(Ram::NorSpr_PropertyBits0065 + x);
        a = R8(Ram::Global_FrameCounter);
        Lsr(); Lsr(); Lsr();
        RorM(Ram::NorSpr_PropertyBits0065 + x);
    }

    // =====================================================================
    // The water spout ($28)
    // =====================================================================

    // SMB2U_NorSpr28_WaterSpout_InitRt ($12D595): remember where it rises
    // from.
    void WaterSpout_InitRt() {
        CODE_129F9D();
        W8(Ram::NorSpr28_WaterSpout_InitialYPos + x, R8(Ram::NorSpr_YPosLo + x));
    }

    // SMB2U_NorSpr28_WaterSpout_Status01 ($12D59D): a 256-frame cycle --
    // hidden below the screen for $40, then shot up ($D0) with the whale's
    // sound, bobbing from $80 to $DC, then subsiding.
    void WaterSpout_Status01() {
        Inc(0x9F + x);
        Inc(0x9F + x);
        Inc(Ram::NorSpr28_WaterSpout_BehaviorTimer + x);
        a = R8(Ram::NorSpr28_WaterSpout_BehaviorTimer + x);
        if (Cmp(a, 0x40), !c) {
            W8(Ram::NorSpr_YPosLo + x, 0xE0);
            return; // CODE_12D5AD
        }
        if (a == 0x40) { // CODE_12D5AE
            W8(Ram::NorSpr_YSpeed + x, 0xD0);
            W8(Ram::NorSpr_YPosLo + x, R8(Ram::NorSpr28_WaterSpout_InitialYPos + x));
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_WhaleSpout));
        }
        a = R8(Ram::NorSpr28_WaterSpout_BehaviorTimer + x); // CODE_12D5BD
        if ((Cmp(a, 0x80), c) && (Cmp(a, 0xDC), !c)) {
            y = 0x03;
            if (a & 0x10) y = 0xFB;
            W8(Ram::NorSpr_YSpeed + x, y); // CODE_12D5CF
        }
        Inc(Ram::NorSpr_YSpeed + x); // CODE_12D5D1
        UpdateNormalSpritePosition_Y();
        CODE_12D5D6();
    }

    // CODE_12D5D6: the spout drawn -- its crest (the tile set $90, or while
    // subsiding the $9E/$9F spray tiles as two OAM pairs), then four pairs
    // of column below it, each row's tiles by how far into the cycle it is
    // (CODE_12D6D6).
    void CODE_12D5D6() {
        W8(Ram::Global_ScratchRAM07, R8(Ram::NorSpr28_WaterSpout_BehaviorTimer + x));
        W8(Ram::NorSpr_PropertyBits0065 + x, 0x29);
        y = R8(Ram::NorSpr28_WaterSpout_BehaviorTimer + x);
        uint16_t x16;
        if (Cmp(y, 0xDC), c) {
            a = 0x9E;
            if (Cmp(y, 0xF4), c) a = 0x9F;
            W8(Ram::Global_ScratchRAM04, a); // CODE_12D5EC
            CODE_14E483(); // the USA arm
            CODE_12D73A();
            x16 = R16(0x02F8); // CODE_12D5F5
        } else {
            W8(Ram::Global_ScratchRAM04, 0x00); // CODE_12D5FC
            a = 0x90;
            GenericSpriteGraphicsRt_Entry2();
            x16 = R16(Ram::Level_OAMBufferIndexLo);
            W8(OAMBuffer::Prop(0) + x16, static_cast<uint8_t>((R8(OAMBuffer::Prop(0) + x16) & 0xCF) | 0x20));
        }
        a = R8(OAMBuffer::Prop(0) + x16); // CODE_12D612
        W8(Ram::Global_ScratchRAM05, a);
        x = R8(Ram::NorSpr_CurrentSlotID);
        if (R8(Ram::Level_YOffscreenSpriteFlag) != 0) return; // CODE_12D5AD
        W8(Ram::Level_XOffscreenSpriteFlags, 0x00);
        a = R8(Ram::Level_SpriteTileXDispLo);
        c = false;
        Adc(0x04);
        a = R8(Ram::Level_SpriteTileXDispHi);
        Adc(0x00);
        if (a != 0) W8(Ram::Level_XOffscreenSpriteFlags, 0x04);
        CODE_14E483(); // CODE_12D632 (the USA arm)
        W8(Ram::Global_ScratchRAM02, 0xE0);
        W8(Ram::Global_ScratchRAM03, 0xE4);
        x = R8(Ram::NorSpr_CurrentSlotID);
        // Rows 1-4: Y + $0F, $17, ...; the carry chained through PHP/PLP.
        W8(0x0712, R8(Ram::NorSpr_YPosLo + x));
        W8(0x0713, R8(Ram::NorSpr_YPosHi + x));
        uint32_t sum = static_cast<uint32_t>(R16(0x0712)) + 0x000F;
        c = sum > 0xFFFF;
        W16(0x0712, static_cast<uint16_t>(sum));
        sum = (sum & 0xFFFF) + 0x0008 + (c ? 1 : 0);
        c = sum > 0xFFFF;
        W16(0x0714, static_cast<uint16_t>(sum));
        static constexpr uint8_t kRowTiles[3][2] = {{0xE8, 0xEC}, {0xF0, 0xF4}, {0xF8, 0xFC}};
        for (unsigned row = 0; row < 4; ++row) {
            const bool carry = c; // PHP
            CODE_12D6D6();
            if (row == 3) break;
            CODE_14E483();
            W8(Ram::Global_ScratchRAM02, kRowTiles[row][0]);
            W8(Ram::Global_ScratchRAM03, kRowTiles[row][1]);
            x = R8(Ram::NorSpr_CurrentSlotID);
            c = carry; // PLP
            sum = static_cast<uint32_t>(R16(0x0714)) + 0x0008 + (c ? 1 : 0);
            c = sum > 0xFFFF;
            W16(0x0712, static_cast<uint16_t>(sum));
            sum = (sum & 0xFFFF) + 0x0008 + (c ? 1 : 0);
            c = sum > 0xFFFF;
            W16(0x0714, static_cast<uint16_t>(sum));
        }
        x = R8(Ram::NorSpr_CurrentSlotID);
    }

    // CODE_12D6D6: one row pair of the column (the USA arm: skipped from
    // screen Y $F0 on): each half's tile $8E until the cycle ($07) reaches
    // its threshold ($02/$03), then the crest tile $04.
    void CODE_12D6D6() {
        if (R16(0x0712) >= 0x00F0) {
            c = true;
            return; // CODE_12D6D5
        }
        a = 0x8E;
        x = R8(Ram::Global_ScratchRAM07);
        if (Cmp(x, R8(Ram::Global_ScratchRAM02)), c) a = R8(Ram::Global_ScratchRAM04);
        const uint8_t left = a; // CODE_12D6EC: PHA
        a = 0x8E;
        if (Cmp(x, R8(Ram::Global_ScratchRAM03)), c) a = R8(Ram::Global_ScratchRAM04);
        const uint8_t right = a; // CODE_12D6F5: PHA
        uint16_t y16 = R16(0x02F8);
        W8(OAMBuffer::Tile(1) + y16, right);
        W8(OAMBuffer::Tile(0) + y16, left);
        a = R8(Ram::Global_ScratchRAM05);
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        a = R8(Ram::Level_SpriteTileXDispLo);
        c = false;
        Adc(0x04);
        W8(OAMBuffer::XDisp(0) + y16, a);
        W8(OAMBuffer::XDisp(1) + y16, a);
        W8(OAMBuffer::YDisp(0) + y16, R8(0x0712)); // the USA arm
        W8(OAMBuffer::YDisp(1) + y16, R8(0x0714));
        y16 = static_cast<uint16_t>(y16 >> 2); // CODE_12D723
        a = static_cast<uint8_t>((R8(Ram::Level_XOffscreenSpriteFlags) & 0x04) >> 2);
        W8(OAMTileSizeBuffer::Slot(0) + y16, a);
        W8(OAMTileSizeBuffer::Slot(1) + y16, a);
        y = static_cast<uint8_t>(y16);
    }

    // CODE_12D73A: the crest's spray as two OAM pairs (the second at a
    // fresh index).
    void CODE_12D73A() {
        CODE_12D741();
        CODE_14E483(); // the USA arm
        CODE_12D741();
    }
    // CODE_12D741: one pair of the spray tile ($04), flipped every 4 frames.
    void CODE_12D741() {
        uint16_t y16 = R16(0x02F8);
        a = R8(Ram::Level_SpriteTileXDispLo);
        W8(OAMBuffer::XDisp(0) + y16, a);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::XDisp(1) + y16, a);
        a = R8(Ram::Level_SpriteTileYDispLo);
        W8(OAMBuffer::YDisp(0) + y16, a);
        W8(OAMBuffer::YDisp(1) + y16, a);
        a = R8(Ram::Global_ScratchRAM04);
        W8(OAMBuffer::Tile(0) + y16, a);
        W8(OAMBuffer::Tile(1) + y16, a);
        a = (R8(Ram::Global_FrameCounter) & 0x04) ? 0x40 : 0x00; // CODE_12D76F
        a |= 0x03;
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        y16 = static_cast<uint16_t>(y16 >> 2);
        W8(OAMTileSizeBuffer::Slot(0) + y16, static_cast<uint8_t>((R8(Ram::Level_XOffscreenSpriteFlags) & 0x08) >> 3));
        a = static_cast<uint8_t>((R8(Ram::Level_XOffscreenSpriteFlags) & 0x04) >> 2);
        W8(OAMTileSizeBuffer::Slot(1) + y16, a);
        y = static_cast<uint8_t>(y16);
    }
