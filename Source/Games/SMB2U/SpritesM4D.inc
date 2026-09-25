// SMB2U M4 sprites, group D: the late bosses, the rocket and the veggie
// generator (included inside SpriteEngine in Sprites.cpp).
//
// dispatch: init      $12D2FD (IDs $2A/$2B) -> FryGuy_InitRt()
// dispatch: status    $12D30A (ID $2A)      -> FryGuy_Status01()
// dispatch: status    $12D3C4 (ID $2B)      -> MiniFryguy_Status01()
// dispatch: draw      $12D209 (ID $2A)      -> CODE_12D209()
// dispatch: init      $12C270 (ID $21)      -> Clawgrip_InitRt()
// dispatch: status    $12C286 (ID $21)      -> Clawgrip_Status01()
// dispatch: draw      $12C331 (ID $21)      -> Clawgrip_GFXRt()
// dispatch: status    $12C469 (ID $22)      -> ClawgripRock_Status01()
// dispatch: draw      $12C4A2 (ID $22)      -> ClawgripRock_GFXRt()
// dispatch: init      $12D800 (ID $2D)      -> HawkmouthBoss_InitRt()
// dispatch: status    $12D809 (ID $2D)      -> HawkmouthBoss_Status01()
// dispatch: draw      $12D8FE (ID $2D)      -> HawkmouthBoss_GFXRt()
// dispatch: init      $12DB43 (ID $2C)      -> Wart_InitRt()
// dispatch: status    $12DB51 (ID $2C)      -> Wart_Status01()
// dispatch: draw      $12DC2A (ID $2C)      -> CODE_12DC2A()
// dispatch: status    $12DC1C (ID $11)      -> WartBubble_Status01()
// dispatch: status    $12CFC3 (ID $38)      -> RocketShip_Status01()
// dispatch: draw      $12D1A8 (ID $38)      -> CODE_12D1A8()
// dispatch: generator $12DAF6 (GenSpr $4A)  -> VeggieGenerator()

    static constexpr uint32_t kDATA_119AF1 = 0x119AF1; // Fryguy's left half's X sway
    static constexpr uint32_t kDATA_119AF2 = 0x119AF2; // ...his right half's
    static constexpr uint32_t kDATA_119AF4 = 0x119AF4; // a Mini Fryguy's X speed, by which of four
    static constexpr uint32_t kDATA_119AF8 = 0x119AF8; // ...its X from Fryguy's
    static constexpr uint32_t kDATA_119AFC = 0x119AFC; // ...its Y from Fryguy's
    static constexpr uint32_t kDATA_119B00 = 0x119B00; // Fryguy's X acceleration
    static constexpr uint32_t kDATA_119B02 = 0x119B02; // ...his X turning speed
    static constexpr uint32_t kDATA_119B04 = 0x119B04; // ...his Y acceleration
    static constexpr uint32_t kDATA_119B06 = 0x119B06; // ...his Y turning speed
    static constexpr uint32_t kDATA_119B08 = 0x119B08; // the Mini Fryguys' jump rate by how many are left
    static constexpr uint32_t kDATA_119B0C = 0x119B0C; // ...their jump speed
    static constexpr uint32_t kDATA_12D1FD = 0x12D1FD; // Fryguy's left half's tile set per frame
    static constexpr uint32_t kDATA_12D201 = 0x12D201; // ...his right half's
    static constexpr uint32_t kDATA_12D205 = 0x12D205; // ...his face
    static constexpr uint32_t kDATA_119A84 = 0x119A84; // Clawgrip's rock's Y speed
    static constexpr uint32_t kDATA_119A8C = 0x119A8C; // Clawgrip's hop when throwing
    static constexpr uint32_t kDATA_119A93 = 0x119A93; // the held rock's X by the throw's stage
    static constexpr uint32_t kDATA_119A96 = 0x119A96; // ...its Y
    static constexpr uint32_t kDATA_119A9A = 0x119A9A; // ...its wind-up bob
    static constexpr uint32_t kDATA_119B14 = 0x119B14; // the Hawkmouth boss's X speed cap
    static constexpr uint32_t kDATA_119B16 = 0x119B16; // ...its Y turning speed
    static constexpr uint32_t kDATA_119B17 = 0x119B17; // ...its head's X by facing
    static constexpr uint32_t kDATA_119B1A = 0x119B1A; // the veggie generator's X
    static constexpr uint32_t kDATA_119B1E = 0x119B1E; // ...its Y
    static constexpr uint32_t kDATA_119B22 = 0x119B22; // ...its X speed
    static constexpr uint32_t kDATA_119B2A = 0x119B2A; // Wart's bubbles' Y speed
    static constexpr uint32_t kDATA_14BAE0 = 0x14BAE0; // Wart's hurt palette row $D0
    static constexpr uint32_t kDATA_15EBA5 = 0x15EBA5; // the sprites' palette row, by ID
    static constexpr uint32_t kDATA_12CF9B = 0x12CF9B; // the rocket's exhaust tiles per frame
    static constexpr uint32_t kDATA_12CFB7 = 0x12CFB7; // ...the frame by speed band and step

    // The Hawkmouth boss swallowing the player unwinds the whole sprite
    // frame (PLA x4: past NorSprStatus01_Normal and the slot loop, to
    // CODE_129B00's RTL). Checked where those two return.
    bool unwindSpriteFrame_ = false;

    // =====================================================================
    // Fryguy ($2A) and the Mini Fryguys ($2B)
    // =====================================================================

    // SMB2U_NorSpr2A_FryGuy_InitRt ($12D2FD): four hits.
    void FryGuy_InitRt() {
        CODE_129F9D();
        W8(Ram::NorSpr2A_Fryguy_CurrentHP + x, 0x04);
        W8(Ram::NorSpr2A_Fryguy_YMovementDirection + x, 0x00);
    }

    // SMB2U_NorSpr2A_FryGuy_Status01 ($12D30A): floats in a figure-eight,
    // dropping a fireball every 32 frames; on his last hit he splits into
    // four Mini Fryguys.
    void FryGuy_Status01() {
        W8(0x6F + x, 0x02);
        Inc(0x9F + x);
        y = static_cast<uint8_t>(R8(Ram::NorSpr2A_Fryguy_CurrentHP + x) - 1);
        if (y == 0) {
            a = 0x03;
            W8(Ram::Global_ScratchRAM09, a);
            W8(Ram::NorSpr2A_Fryguy_RemainingMiniFryguys, a);
            SubOffScreen_EraseSprite();
            do { // CODE_12D320
                if (FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) {
                    y = R8(Ram::Global_ScratchRAM00);
                    W8(0x04F0 + y, R8(Ram::NorSpr_YPosHi + x));
                    W8(Ram::NorSpr_YSpeed + y, 0xF0);
                    W8(Ram::NorSpr_SpriteID + y, static_cast<uint8_t>(Def::SpriteID_NorSpr2B_MiniFryGuy));
                    W8(0x0453 + y, 0x30);
                    const uint8_t fryY = R8(Ram::NorSpr_YPosLo + x); // PHA
                    x = R8(Ram::Global_ScratchRAM09);
                    W8(Ram::NorSpr_XSpeed + y, R8(kDATA_119AF4 + x));
                    a = R8(Ram::Level_SpriteTileXDispLo);
                    Adc(R8(kDATA_119AF8 + x));
                    W8(Ram::NorSpr_XPosLo + y, a);
                    a = fryY; // PLA
                    Adc(R8(kDATA_119AFC + x));
                    W8(Ram::NorSpr_YPosLo + y, a);
                    W8(Ram::NorSpr_XPosHi + y, 0x00);
                    x = y;
                    CODE_1299A4(); // CODE_129F81: the same instructions
                    x = R8(Ram::NorSpr_CurrentSlotID);
                }
            } while (!Neg(Dec(Ram::Global_ScratchRAM09))); // CODE_12D362
        }
        // CODE_12D366: a fireball every 32 frames (the slot unchecked).
        if ((R8(Ram::Global_FrameCounter) & 0x1F) == 0) {
            FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03));
            x = R8(Ram::Global_ScratchRAM00);
            W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr20_Fireball));
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Podoboo));
            a = R8(Ram::NorSpr_XPosLo + x);
            Sbc(0x08);
            W8(Ram::NorSpr_XPosLo + x, a);
            a = R8(Ram::NorSpr_YPosLo + x);
            Adc(0x18);
            W8(Ram::NorSpr_YPosLo + x, a);
            CODE_129FD1();
            x = R8(Ram::NorSpr_CurrentSlotID);
        }
        // CODE_12D38B: the figure-eight, stepped on even frames.
        if ((R8(Ram::Global_FrameCounter) & 0x01) == 0) {
            y = static_cast<uint8_t>(R8(Ram::NorSpr2A_Fryguy_YMovementDirection + x) & 0x01);
            a = R8(Ram::NorSpr_YSpeed + x);
            c = false;
            Adc(R8(kDATA_119B04 + y));
            W8(Ram::NorSpr_YSpeed + x, a);
            if (Cmp(a, R8(kDATA_119B06 + y)) == 0) Inc(Ram::NorSpr2A_Fryguy_YMovementDirection + x);
            y = static_cast<uint8_t>(R8(Ram::NorSpr2A_Fryguy_XMovementDirection + x) & 0x01); // CODE_12D3A5
            a = R8(Ram::NorSpr_XSpeed + x);
            c = false;
            Adc(R8(kDATA_119B00 + y));
            W8(Ram::NorSpr_XSpeed + x, a);
            if (Cmp(a, R8(kDATA_119B02 + y)) == 0) Inc(Ram::NorSpr2A_Fryguy_XMovementDirection + x);
        }
        CODE_12D209(); // CODE_12D3BB
        UpdateNormalSpritePosition_Y();
        UpdateNormalSpritePosition_X();
    }

    // SMB2U_NorSpr2B_MiniFryguy_Status01 ($12D3C4): hops about, jumping
    // at random (more often, and faster, as fewer are left); stomped, it
    // burns out (status 9).
    void MiniFryguy_Status01() {
        if (R8(0x5B + x) & 0x10) {
            CODE_12E352();
            W8(Ram::NorSpr_PropertyBits046E + x, 0x00);
            W8(0x9F + x, 0x00);
            W8(Ram::NorSpr_CurrentStatus + x, static_cast<uint8_t>(Def::NorSprStatus09_DrawDeadMiniFryguy));
            W8(Ram::NorSprStatus09_DrawDeadMiniFryguy_DespawnTimer + x, 0x1F);
            return;
        }
        W8(0x6F + x, 0x02); // CODE_12D3DB
        W8(Ram::NorSpr_DisableHorizontalMovement + x, R8(Ram::Global_FrameCounter));
        if (Inc(0x9F + x) & 0x10) Dec(0x6F + x);
        HandleNormalSpriteLevelCollision(); // CODE_12D3EE
        GenericSpriteGraphicsRt();
        const uint8_t sides = R8(0x5B + x); // PHA
        if (sides & 0x04) {
            CODE_12B65F();
            W8(Ram::NorSpr_XSpeed + x, 0x00);
        }
        if (sides & 0x03) { // CODE_12D402: PLA
            CODE_12C24E();
            CODE_12B641();
        }
        a = x; // CODE_12D40D
        Asl(); Asl(); Asl();
        Adc(R8(Ram::Global_FrameCounter));
        y = R8(Ram::NorSpr2A_Fryguy_RemainingMiniFryguys);
        a &= R8(kDATA_119B08 + y);
        a |= R8(Ram::NorSpr_YSpeed + x);
        if (a == 0) {
            a = static_cast<uint8_t>((R8(0x0587) & 0x1F) | R8(kDATA_119B0C + y));
            W8(Ram::NorSpr_YSpeed + x, a);
            CODE_129FD4();
            if (Cmp(R8(Ram::NorSpr2A_Fryguy_RemainingMiniFryguys), 0x02), !c) AslM(Ram::NorSpr_XSpeed + x);
        }
        // CODE_12D433: frozen while the player is hurt.
        if (Cmp(R8(Ram::Player_CurrentState), Def::PlayerState08_HasBeenHurt) == 0) return;
        UpdateNormalSpritePosition_X();
        CODE_12A0B9();
    }

    // CODE_12D209: Fryguy drawn in three pieces -- his two flame halves,
    // swaying (DATA_119AF1/DATA_119AF2), and his face at OAM $20 ($0E
    // lower, 8 left) -- with a hurt frame set while he flashes.
    void CODE_12D209() {
        W8(0x071E, R8(Ram::NorSpr_PropertyBits046E + x));
        W8(Ram::Level_XOffscreenSpriteFlags, 0x00);
        W8(0x071A, 0x10);
        if (R8(Ram::NorSpr_FlashingTimer + x) != 0) {
            Inc(0x9F + x);
            W8(0x071A, 0x08);
        }
        a = static_cast<uint8_t>(R8(0x9F + x) & 0x08); // CODE_12D222
        Lsr(); Lsr(); Lsr();
        W8(Ram::Global_ScratchRAM07, a);
        y = R8(Ram::Global_ScratchRAM07);
        a = R8(Ram::Level_SpriteTileXDispLo);
        W8(0x0720, a);
        const uint8_t dispX = a; // PHA
        c = false;
        Adc(R8(kDATA_119AF1 + y));
        W8(Ram::Level_SpriteTileXDispLo, a);
        const uint8_t frame = R8(0x9F + x); // PHA
        a = static_cast<uint8_t>(frame & 0x18);
        Lsr(); Lsr(); Lsr();
        W8(0x0718, a);
        a = static_cast<uint8_t>(frame & 0x0C); // PLA
        Lsr(); Lsr();
        W8(0x0719, a);
        W8(Ram::NorSpr_PropertyBits046E + x, static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E + x) & 0x7F));
        y = 0x00;
        if (R8(0x9F + x) & R8(0x071A)) y = 0x40;
        W8(0x0249, y); // CODE_12D261
        a = R8(0x0718);
        y = R8(Ram::NorSpr_FlashingTimer + x);
        if (y != 0) a = R8(0x0719);
        a = R8(kDATA_12D1FD + a); // CODE_12D26F
        GenericSpriteGraphicsRt_Entry2();
        CODE_14E483();
        W8(Ram::Level_OAMBufferIndexLo, R8(0x02F8));
        W8(Ram::Level_OAMBufferIndexHi, R8(0x02F9));
        a = dispX; // PLA
        c = false;
        y = R8(Ram::Global_ScratchRAM07);
        Adc(R8(kDATA_119AF2 + y));
        W8(Ram::Level_SpriteTileXDispLo, a);
        a = R8(0x0718);
        y = R8(Ram::NorSpr_FlashingTimer + x);
        if (y != 0) a = R8(0x0719);
        a = R8(kDATA_12D201 + a); // CODE_12D29E
        GenericSpriteGraphicsRt_Entry2();
        // His face.
        W8(0x0721, R8(0x9F + x));
        const uint8_t props = R8(Ram::NorSpr_PropertyBits0065 + x); // PHA
        W8(Ram::NorSpr_PropertyBits0065 + x, static_cast<uint8_t>(props & 0xBF));
        W8(0x9F + x, 0x00);
        a = R8(0x0720);
        c = false;
        Adc(0xF8);
        W8(Ram::Level_SpriteTileXDispLo, a);
        a = R8(Ram::Level_SpriteTileYDispLo);
        c = false;
        Adc(0x0E);
        W8(Ram::Level_SpriteTileYDispLo, a);
        a = 0x20;
        W8(0x02F8, a);
        W8(Ram::Level_OAMBufferIndexLo, a);
        W8(0x02F9, 0x00);
        W8(Ram::Level_OAMBufferIndexHi, 0x00);
        y = R8(Ram::NorSpr_FlashingTimer + x);
        if (y != 0) {
            a = 0xF0;
        } else {
            W8(0x0249, 0x00); // CODE_12D2DF
            a = R8(kDATA_12D205 + R8(0x0718));
        }
        GenericSpriteGraphicsRt_Entry2(); // CODE_12D2EB
        W8(Ram::NorSpr_PropertyBits0065 + x, props); // PLA
        W8(0x9F + x, R8(0x0721));
        W8(Ram::NorSpr_PropertyBits046E + x, R8(0x071E));
    }

    // =====================================================================
    // Clawgrip ($21) and his rock ($22)
    // =====================================================================

    // SMB2U_NorSpr21_Clawgrip_InitRt ($12C270): Birdo's init, five hits
    // (HP 4), standing, 4 pixels right.
    void Clawgrip_InitRt() {
        Birdo_InitRt();
        W8(Ram::NorSpr21_Clawgrip_CurrentHP + x, 0x04);
        W8(Ram::NorSpr_XSpeed + x, 0x00);
        a = R8(Ram::NorSpr_XPosLo + x);
        c = false;
        Adc(0x04);
        W8(Ram::NorSpr_XPosLo + x, a);
        CODE_1299A4(); // JMP CODE_129F81: the same instructions
    }

    // SMB2U_NorSpr21_Clawgrip_Status01 ($12C286): shuffles left and right;
    // now and then (every 64 frames, 3 in 4) winds up a rock and throws it
    // at count $20 -- even from the screen's far left, off screen (a retail
    // glitch the ROM keeps).
    void Clawgrip_Status01() {
        if ((R8(Ram::NorSpr_FlashingTimer + x) | R8(0x0438 + x)) != 0) {
            GenericSpriteGraphicsRt();
            return;
        }
        if (CODE_12BB1C()) return; // CODE_12C291
        a = R8(Ram::NorSpr_YPosLo + x);
        if (Cmp(a, 0x70), c) CODE_12B65F();
        a = R8(Ram::NorSpr21_Clawgrip_RockThrowTimer + x); // CODE_12C29D
        if (a == 0) {
            bool wind = false;
            if ((R8(Ram::NorSpr21_Clawgrip_MovementTimer + x) & 0x3F) == 0 && (R8(0x0587) & 0x03) != 0) {
                y = static_cast<uint8_t>(R8(Ram::Global_CameraXPosLo) - 1);
                wind = (Cmp(y, 0x80), c);
            }
            if (wind) {
                W8(Ram::NorSpr21_Clawgrip_RockThrowTimer + x, 0x7F);
                y = 0x00;
            } else {
                Inc(Ram::NorSpr21_Clawgrip_MovementTimer + x); // CODE_12C2BE
                y = 0xF0;
                if (R8(Ram::NorSpr21_Clawgrip_MovementTimer + x) & 0x20) y = 0x10;
            }
            W8(Ram::NorSpr_XSpeed + x, y); // CODE_12C2CA
        } else if (Cmp(a, 0x20) == 0) { // CODE_12C2CF / CODE_12C2D3
            y = static_cast<uint8_t>(R8(0x0587) & 0x07);
            W8(Ram::NorSpr_YSpeed + x, R8(kDATA_119A8C + y));
            Dec(Ram::NorSpr_YPosLo + x);
            if (FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) {
                y = R8(Ram::Global_ScratchRAM00);
                a = R8(Ram::NorSpr_YPosLo + x);
                c = true;
                Sbc(0x00);
                W8(Ram::NorSpr_YPosLo + y, a);
                a = R8(Ram::NorSpr_YPosHi + x);
                Sbc(0x00);
                W8(Ram::NorSpr_YPosHi + y, a);
                a = R8(Ram::NorSpr_XPosLo + x);
                c = false;
                Adc(0x08);
                W8(Ram::NorSpr_XPosLo + y, a);
                a = R8(Ram::NorSpr_XPosHi + x);
                Adc(0x00);
                W8(Ram::NorSpr_XPosHi + y, a);
                x = R8(Ram::Global_ScratchRAM00);
                W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr22_ClawgripRock));
                W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_EnemyProjectileThrow));
                y = static_cast<uint8_t>(R8(0x0587) & 0x07);
                W8(Ram::NorSpr_YSpeed + x, R8(kDATA_119A84 + y));
                W8(Ram::NorSpr_XSpeed + x, 0xD0);
                CODE_1299A4(); // CODE_129F81: the same instructions
                x = R8(Ram::NorSpr_CurrentSlotID);
            }
        }
        UpdateNormalSpritePosition_X(); // CODE_12C328
        CODE_12A0B9();
        GenericSpriteGraphicsRt();
    }

    // Clawgrip's tile set for a half: hurt $D0; otherwise by the wind-up's
    // stage ($C8/$CC at the top of it), else walking (`walkA`/`walkB` by
    // frame bit 4).
    uint8_t ClawgripHalfTiles(uint8_t walkA, uint8_t walkB, uint8_t raised) {
        y = (R8(Ram::Global_FrameCounter) & 0x10) ? walkA : walkB;
        a = R8(Ram::NorSpr21_Clawgrip_RockThrowTimer + x);
        if (a != 0) {
            y = raised;
            if (Cmp(a, 0x60), !c) {
                y = 0xC0;
                if (Cmp(a, 0x40), !c) {
                    y = 0xC4;
                    if (Cmp(a, 0x20), !c) y = 0xC0;
                }
            }
        }
        return y;
    }

    // SMB2U_NorSpr21_Clawgrip_Status01's GFXRt ($12C331): his two halves
    // (the right one flips down while winding up), his flashing eye at OAM
    // $50 while hurt, and the rock he holds at OAM $40 (bobbing as he winds
    // up).
    void Clawgrip_GFXRt() {
        y = static_cast<uint8_t>(R8(Ram::NorSpr_CurrentStatus + x) - 1);
        a = static_cast<uint8_t>(y | R8(Ram::NorSpr_FlashingTimer + x));
        if (a != 0) {
            y = 0xD0;
            a = 0x00;
            W8(Ram::NorSpr21_Clawgrip_RockThrowTimer + x, a);
        } else {
            ClawgripHalfTiles(0xC0, 0xC4, 0xC8); // CODE_12C342
        }
        W8(0x6F + x, 0x02); // CODE_12C364
        a = y;
        GenericSpriteGraphicsRt_Entry2();
        ClawgripHalfTiles(0xC4, 0xC0, 0xCC);
        if (R8(Ram::NorSpr_FlashingTimer + x) != 0) y = 0xD0; // CODE_12C38E
        a = R8(Ram::Level_SpriteTileXDispLo); // CODE_12C395
        c = false;
        Adc(0x10);
        W8(Ram::Level_SpriteTileXDispLo, a);
        AslM(Ram::Level_XOffscreenSpriteFlags);
        AslM(Ram::Level_XOffscreenSpriteFlags);
        if (Cmp(R8(Ram::NorSpr21_Clawgrip_RockThrowTimer + x), 0x60), !c) LsrM(0x6F + x);
        const uint8_t tiles = y; // CODE_12C3AA: TYA / PHA
        CODE_14E483();
        W8(Ram::Level_OAMBufferIndexLo, R8(0x02F8));
        W8(Ram::Level_OAMBufferIndexHi, R8(0x02F9));
        a = tiles; // PLA
        GenericSpriteGraphicsRt_Entry2();
        if (R8(Ram::NorSpr_FlashingTimer + x) != 0) {
            const uint8_t facing = R8(0x6F + x); // PHA
            a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x08);
            Lsr(); Lsr(); Lsr();
            W8(0x6F + x, a);
            W8(Ram::Level_OAMBufferIndexLo, 0x50);
            W8(Ram::Level_OAMBufferIndexHi, 0x00);
            LsrM(Ram::Level_XOffscreenSpriteFlags);
            a = R8(Ram::Level_SpriteTileXDispLo);
            c = true;
            Sbc(0x08);
            W8(Ram::Level_SpriteTileXDispLo, a);
            y = 0xD4;
            a = y;
            GenericSpriteGraphicsRt_Entry2();
            W8(0x6F + x, facing); // PLA
        }
        // CODE_12C3ED: the held rock (the USA arm: BEQ).
        a = R8(Ram::NorSpr21_Clawgrip_RockThrowTimer + x);
        if (a == 0) {
            x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12C466
            return;
        }
        Lsr(); Lsr(); Lsr(); Lsr(); Lsr();
        if (a == 0) return; // CODE_12C465
        y = a;
        const uint8_t savedX = R8(Ram::NorSpr_XPosLo + x); // PHA
        a = savedX;
        c = false;
        Adc(R8(kDATA_119A93 + y));
        W8(Ram::NorSpr_XPosLo + x, a);
        c = true;
        Sbc(R8(Ram::Global_CameraXPosLo));
        W8(Ram::Level_SpriteTileXDispLo, a);
        a = R8(Ram::NorSpr_YPosLo + x);
        c = false;
        Adc(R8(kDATA_119A96 + y));
        W8(Ram::Level_SpriteTileYDispLo, a);
        a = R8(Ram::NorSpr21_Clawgrip_RockThrowTimer + x);
        if ((Cmp(a, 0x30), c) && (Cmp(a, 0x40), !c)) {
            Lsr();
            a &= 0x07;
            y = a;
            a = R8(Ram::Level_SpriteTileYDispLo);
            c = true;
            Sbc(R8(kDATA_119A9A + y));
            W8(Ram::Level_SpriteTileYDispLo, a);
        }
        CODE_12A700(); // CODE_12C42A
        y = 0x40;
        W8(Ram::Level_OAMBufferIndexLo, y);
        W8(Ram::Level_OAMBufferIndexHi, 0x00);
        const uint8_t props = R8(Ram::NorSpr_PropertyBits0065 + x); // PHA
        W8(Ram::NorSpr_PropertyBits0065 + x, 0x02);
        const uint8_t props046E = R8(Ram::NorSpr_PropertyBits046E + x); // PHA
        W8(Ram::NorSpr_PropertyBits046E + x, 0x10);
        a = 0xD8;
        GenericSpriteGraphicsRt_Entry2();
        const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        W8(OAMBuffer::Prop(0) + y16, static_cast<uint8_t>((R8(OAMBuffer::Prop(0) + y16) & 0xF1) | 0x06));
        W8(Ram::NorSpr_PropertyBits046E + x, props046E); // PLA
        W8(Ram::NorSpr_PropertyBits0065 + x, props);     // PLA
        a = savedX;                                      // PLA
        W8(Ram::NorSpr_XPosLo + x, a);
    }

    // SMB2U_NorSpr22_ClawgripRock_Status01 ($12C469): flies, bounces off
    // walls, and off the floor at half speed (aligned to its cell).
    void ClawgripRock_Status01() {
        W8(Ram::NorSpr_FlashingTimer + x, 0x00);
        if (CODE_12BB1C()) return;
        if (EndSpriteProcessingIfBeingCarried()) return;
        UpdateNormalSpritePosition_X();
        CODE_12A0B9();
        HandleNormalSpriteLevelCollision();
        if (R8(0x5B + x) & 0x03) {
            CODE_12C24E();
            CODE_12B641();
        }
        if (R8(0x5B + x) & 0x04) { // CODE_12C489
            W8(Ram::NorSpr_YPosLo + x, static_cast<uint8_t>(R8(Ram::NorSpr_YPosLo + x) & 0xF0));
            a = R8(Ram::NorSpr_YSpeed + x);
            Lsr();
            a ^= 0xFF;
            c = false;
            Adc(0x01);
            W8(Ram::NorSpr_YSpeed + x, a);
        }
        GenericSpriteGraphicsRt(); // CODE_12C49F
    }

    // SMB2U_NorSpr22_ClawgripRock_Status01's GFXRt ($12C4A2): the rock
    // rolls (faster the faster it flies), then drawn with palette 3.
    void ClawgripRock_GFXRt() {
        if ((R8(Ram::NorSpr_IsBeingCarriedFlag + x) | R8(0x0438 + x)) == 0) {
            W8(Ram::Global_ScratchRAM00, R8(Ram::Global_FrameCounter));
            a = R8(Ram::NorSpr_XSpeed + x);
            if (Neg(a)) {
                a ^= 0xFF;
                c = false;
                Adc(0x01);
            }
            if (Cmp(a, 0x20), !c) { // CODE_12C4B7
                LsrM(Ram::Global_ScratchRAM00);
                if (Cmp(a, 0x08), !c) LsrM(Ram::Global_ScratchRAM00);
            }
            a = R8(Ram::Global_ScratchRAM00); // CODE_12C4C3
            c = false;
            Adc(0x04);
            a &= 0x08;
            Lsr(); Lsr(); Lsr();
            y = R8(Ram::NorSpr_XSpeed + x);
            if (Neg(y)) a ^= 0x01;
            W8(0x6F + x, a); // CODE_12C4D3
            a = static_cast<uint8_t>(((R8(Ram::Global_ScratchRAM00) & 0x08) << 4) | 0x02);
            W8(Ram::NorSpr_PropertyBits0065 + x, a);
        }
        CODE_12BDCF(); // CODE_12C4E1
        const uint16_t y16 = R16(Ram::Level_OAMBufferIndexLo);
        W8(OAMBuffer::Prop(0) + y16, static_cast<uint8_t>((R8(OAMBuffer::Prop(0) + y16) & 0xF1) | 0x06));
    }

    // =====================================================================
    // The Hawkmouth boss ($2D)
    // =====================================================================

    // SMB2U_NorSpr2D_HawkmouthBoss_InitRt ($12D800): the Hawkmouth's init,
    // three hits.
    void HawkmouthBoss_InitRt() {
        Hawkmouth_InitRt(); // CODE_12AC7E
        W8(Ram::NorSpr2D_HawkmouthBoss_CurrentHP + x, 0x03);
    }

    // SMB2U_NorSpr2D_HawkmouthBoss_Status01 ($12D809): once the level's
    // crystal opens the stage's Hawkmouth, the boss wakes (flashing, behind
    // Layer 1); three hits open its mouth, which then gapes and closes --
    // swallowing a player standing in it at full gape (the level's exit).
    void HawkmouthBoss_Status01() {
        HawkmouthBoss_GFXRt();
        W8(Ram::NorSpr_PropertyBits046E + x, 0x06);
        W8(0x1238, 0x02);
        a = R8(Ram::NorSprXX_Hawkmouth_OpenMouthSize);
        if (a == 0) return; // CODE_12D875
        if (Cmp(a, 0x01) == 0) {
            W8(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x, a);
            W8(Ram::NorSpr2D_HawkmouthBoss_AppearBehindLayer1Timer + x, 0x90);
            a = 0x40;
            W8(Ram::NorSpr2D_HawkmouthBoss_NoMovementTimer + x, a);
            W8(Ram::NorSpr_FlashingTimer + x, a);
            W8(Ram::NorSprXX_Hawkmouth_OpenMouthSize, a);
        }
        a = R8(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x); // CODE_12D831
        if (Cmp(a, 0x02), !c) {
            CODE_12D8B1();
            return;
        }
        bool closing = R8(Ram::NorSpr2D_HawkmouthBoss_CloseMouthFlag + x) != 0;
        if (!closing) {
            a = Inc(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x);
            if (Cmp(a, 0x31) != 0) {
                CODE_12D876();
                return;
            }
            if (R8(Ram::NorSpr2D_HawkmouthBoss_WaitBeforeClosingMouth + x) == 0) {
                Inc(Ram::NorSpr2D_HawkmouthBoss_CloseMouthFlag + x);
                CODE_12D8AB();
            }
        }
        Dec(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x); // CODE_12D850
        y = static_cast<uint8_t>(R8(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x) - 1);
        if (y != 0) {
            CODE_12D876();
            return;
        }
        Dec(Ram::NorSpr2D_HawkmouthBoss_CloseMouthFlag + x);
        if (Cmp(R8(Ram::Player_CurrentState), Def::PlayerState06_InHawkmouth) != 0) {
            CODE_12D876();
            return;
        }
        // Shut with the player inside: out through the boss room's exit.
        W8(Ram::Player_EntranceTypeToUse, 0x01);
        game_.ClearSpriteSlots_CODE_14E35A();
        W8(Ram::Player_XPosHi, 0x09);
        Inc(Ram::Player_TeleportFlag);
        unwindSpriteFrame_ = true; // PLA x4
    }
    // CODE_12D876: at full gape ($30), the player standing in its mouth
    // (not carrying anything) is swallowed.
    void CODE_12D876() {
        if (Cmp(R8(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x), 0x30) != 0) return; // CODE_12D8B0
        if ((R8(0x5B + x) & 0x40) == 0) return;
        a = R8(Ram::Player_CarryingSomethingFlag);
        if (a != 0) return;
        W8(0x5A, a);
        Inc(Ram::NorSpr2D_HawkmouthBoss_CloseMouthFlag + x);
        Inc(Ram::NorSprXX_Hawkmouth_CloseMouthFlag);
        Dec(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x);
        W8(Ram::Player_XPosLo, R8(Ram::NorSpr_XPosLo + x));
        W8(Ram::Player_XPosHi, R8(Ram::NorSpr_XPosHi + x));
        a = R8(Ram::NorSpr_YPosLo + x);
        Adc(0x10);
        W8(Ram::Player_YPosLo, a);
        W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState06_InHawkmouth));
        W8(Ram::Player_PickupAnimationTimer, 0x60);
        W8(Ram::Player_YSpeed, 0xFC); // the USA arm
        CODE_12D8AB();
    }
    // CODE_12D8AB: its mouth's closing sound.
    void CODE_12D8AB() {
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0060_HawkmouthClose);
        W8(Ram::Global_SoundCh1, a);
    }
    // CODE_12D8B1: closed, it bobs toward the player; out of hits, its
    // mouth opens (with the sound) for $FF frames.
    void CODE_12D8B1() {
        W8(Ram::NorSpr_PropertyBits046E + x, 0x03);
        W8(0x1238, 0x00);
        if (R8(Ram::NorSpr2D_HawkmouthBoss_CurrentHP + x) == 0) {
            W8(Ram::NorSpr2D_HawkmouthBoss_CurrentHP + x, 0x03);
            W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_HawkmouthOpen));
            Inc(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x);
            W8(Ram::NorSpr2D_HawkmouthBoss_WaitBeforeClosingMouth + x, 0xFF);
        }
        a = R8(Ram::Global_FrameCounter); // CODE_12D8D2
        Lsr();
        if (c) {
            y = static_cast<uint8_t>(R8(Ram::NorSpr2D_HawkmouthBoss_YMovementDirection + x) & 0x01);
            a = R8(Ram::NorSpr_YSpeed + x);
            c = false;
            Adc(R8(kDATA_119826 + y));
            W8(Ram::NorSpr_YSpeed + x, a);
            if (Cmp(a, R8(kDATA_119B16 + y)) == 0) Inc(Ram::NorSpr2D_HawkmouthBoss_YMovementDirection + x);
            CheckPlayerPositionRelativeToSprite(); // CODE_12D8EB
            a = R8(Ram::NorSpr_XSpeed + x);
            if (Cmp(a, R8(kDATA_119B14 + y)) != 0) {
                c = false;
                Adc(R8(kDATA_119822 + y));
                W8(Ram::NorSpr_XSpeed + x, a);
            }
        }
        CODE_12B49D(); // CODE_12D8FB
    }

    // SMB2U_NorSpr2D_HawkmouthBoss_Status01's GFXRt ($12D8FE): the
    // Hawkmouth's own drawing (CODE_12AD47), then while its mouth is open
    // the jaw and throat columns hanging from OAM $60/$68 (the USA arm: no
    // on-screen checks), behind Layer 1 while it wakes.
    void HawkmouthBoss_GFXRt() {
        a = R8(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x);
        CODE_12AD47();
        a = R8(Ram::NorSprXX_Hawkmouth_OpenMouthSize);
        if (a == 0 || Cmp(a, 0x01) == 0) {
            x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12DAF1
            return;
        }
        W8(Ram::Level_OAMBufferIndexLo, R8(0x02F8)); // CODE_12D912
        W8(Ram::Level_OAMBufferIndexHi, R8(0x02F9));
        W8(Ram::Global_ScratchRAM07, R8(Ram::NorSpr2D_HawkmouthBoss_AppearBehindLayer1Timer + x));
        CODE_14E483();
        x = R8(Ram::Global_ScratchRAM02);
        const uint16_t dispX = static_cast<uint16_t>((R8(Ram::Level_SpriteTileXDispHi) << 8) | R8(Ram::Level_SpriteTileXDispLo));
        W16(0x0712, dispX);
        uint16_t offset = static_cast<uint16_t>(R16(kDATA_119B17 + x) & 0x00FF);
        if (offset >= 0x0080) offset |= 0xFF00;
        const uint32_t sum = static_cast<uint32_t>(offset) + dispX; // CODE_12D942
        W16(0x0714, static_cast<uint16_t>(sum));
        a = static_cast<uint8_t>(sum);
        c = sum > 0xFFFF;
        // PHA / PHP / DEX / (PLA / EOR #$01 / PHA: the saved carry flipped
        // unless X was 1) / PLP / PLA.
        --x;
        if (x != 0) c = !c;
        uint16_t y16 = R16(0x02F8);
        W8(OAMBuffer::XDisp(0) + y16, a);
        W8(OAMBuffer::XDisp(1) + y16, a);
        W8(0x0712, a);
        uint16_t x16 = 0x0060;
        a = R8(OAMBuffer::YDisp(0) + x16); // the USA arm
        W8(OAMBuffer::YDisp(0) + y16, a);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::YDisp(1) + y16, a);
        W8(0x0716, R8(OAMBuffer::Prop(0) + x16)); // CODE_12D973
        if (R8(Ram::Global_ScratchRAM07) != 0) {
            W8(0x0716, static_cast<uint8_t>((R8(0x0716) & 0xCF) | 0x10));
        }
        a = static_cast<uint8_t>(R8(0x0716) | 0x01); // CODE_12D987
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        W8(OAMBuffer::Tile(0) + y16, 0xAE);
        W8(OAMBuffer::Tile(1) + y16, 0xBE);
        y16 = static_cast<uint16_t>(y16 >> 2);
        a = R8(0x0715) != 0 ? 0x01 : 0x00; // CODE_12D9AB
        W8(OAMTileSizeBuffer::Slot(0) + y16, a);
        W8(OAMTileSizeBuffer::Slot(1) + y16, a);
        // The second pair ($AF/$BF), $10 lower.
        CODE_14E483();
        x16 = 0x0060;
        y16 = R16(0x02F8);
        a = R8(0x0712);
        W8(OAMBuffer::XDisp(0) + y16, a);
        W8(OAMBuffer::XDisp(1) + y16, a);
        a = R8(OAMBuffer::YDisp(0) + x16);
        c = false;
        Adc(0x10);
        W8(OAMBuffer::YDisp(0) + y16, a);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::YDisp(1) + y16, a);
        a = static_cast<uint8_t>(R8(0x0716) | 0x01);
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        W8(OAMBuffer::Tile(0) + y16, 0xAF);
        W8(OAMBuffer::Tile(1) + y16, 0xBF);
        y16 = static_cast<uint16_t>(y16 >> 2);
        a = R8(0x0715) != 0 ? 0x01 : 0x00; // CODE_12D9F9
        W8(OAMTileSizeBuffer::Slot(0) + y16, a);
        W8(OAMTileSizeBuffer::Slot(1) + y16, a);
        // The single tile below ($BF), hidden until the mouth is open.
        CODE_14E483();
        x16 = 0x0060;
        y16 = R16(0x02F8);
        W8(OAMBuffer::XDisp(0) + y16, R8(0x0712));
        a = R8(OAMBuffer::YDisp(0) + x16);
        c = false;
        Adc(0x20);
        W8(OAMBuffer::YDisp(0) + y16, a);
        W8(OAMBuffer::Tile(0) + y16, 0xBF); // CODE_12DA1A
        a = static_cast<uint8_t>(R8(0x0716) | 0x01);
        W8(OAMBuffer::Prop(0) + y16, a);
        x = R8(Ram::NorSpr_CurrentSlotID);
        if (Cmp(R8(Ram::NorSpr2D_HawkmouthBoss_OpenMouthSize + x), 0x02), !c) {
            W8(OAMBuffer::YDisp(0) + y16, 0xF0);
        }
        y16 = static_cast<uint16_t>(y16 >> 2); // CODE_12DA3D
        a = R8(0x0715) != 0 ? 0x01 : 0x00; // CODE_12DA4C
        W8(OAMTileSizeBuffer::Slot(0) + y16, a);
        // The throat, from OAM $68.
        CODE_14E483();
        x16 = 0x0060;
        y16 = R16(0x02F8);
        a = R8(0x0712);
        W8(OAMBuffer::XDisp(0) + y16, a);
        W8(OAMBuffer::XDisp(1) + y16, a);
        W8(0x0716, R8(OAMBuffer::Prop(0) + x16));
        if (R8(Ram::Global_ScratchRAM07) != 0) {
            W8(0x0716, static_cast<uint8_t>((R8(OAMBuffer::Prop(0) + x16) & 0xCF) | 0x10));
        }
        a = static_cast<uint8_t>(R8(0x0716) | 0x01); // CODE_12DA78
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        W8(0x0716, a);
        x16 = 0x0068;
        a = R8(OAMBuffer::YDisp(0) + x16);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::YDisp(0) + y16, a);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::YDisp(1) + y16, a);
        W8(OAMBuffer::Tile(0) + y16, 0xAF); // CODE_12DA98
        W8(OAMBuffer::Tile(1) + y16, 0xBF);
        y16 = static_cast<uint16_t>(y16 >> 2);
        a = R8(0x0715) != 0 ? 0x01 : 0x00; // CODE_12DAB1
        W8(OAMTileSizeBuffer::Slot(0) + y16, a);
        W8(OAMTileSizeBuffer::Slot(1) + y16, a);
        CODE_14E483();
        x16 = 0x0068;
        y16 = R16(0x02F8);
        W8(OAMBuffer::XDisp(0) + y16, R8(0x0712));
        a = R8(OAMBuffer::YDisp(0) + x16);
        c = false;
        Adc(0x18);
        W8(OAMBuffer::YDisp(0) + y16, a);
        W8(OAMBuffer::Tile(0) + y16, 0x8F); // CODE_12DAD2
        a = static_cast<uint8_t>(R8(0x0716) | 0x01);
        W8(OAMBuffer::Prop(0) + y16, a);
        y16 = static_cast<uint16_t>(y16 >> 2);
        a = R8(0x0715) != 0 ? 0x01 : 0x00; // CODE_12DAEE
        W8(OAMTileSizeBuffer::Slot(0) + y16, a);
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12DAF1
        y = static_cast<uint8_t>(y16);
    }

    // =====================================================================
    // The veggie generator ($4A: Wart's room)
    // =====================================================================

    // SMB2U_GenSpr4A_VeggieGenerator ($12DAF6): every 256 frames, unless
    // the player is carrying something, a vegetable (large, sometimes with
    // a size) pops up from one of four spots in the machine.
    void VeggieGenerator() {
        if (R8(Ram::Player_CarryingSomethingFlag) != 0) return;
        if ((R8(Ram::Global_FrameCounter) & 0xFF) != 0) return;
        Inc(Ram::GenSpr4A_VeggieGenerator_VeggieSpawnPosDataIndex);
        if (!FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot))) return;
        x = R8(Ram::Global_ScratchRAM00);
        y = static_cast<uint8_t>(R8(Ram::GenSpr4A_VeggieGenerator_VeggieSpawnPosDataIndex) & 0x07);
        W8(Ram::NorSpr_XSpeed + x, R8(kDATA_119B22 + y));
        y = static_cast<uint8_t>(y & 0x03);
        W8(Ram::NorSpr_XPosHi + x, 0x02);
        W8(Ram::NorSpr_XPosLo + x, R8(kDATA_119B1A + y));
        W8(Ram::NorSpr_YPosLo + x, R8(kDATA_119B1E + y));
        W8(Ram::NorSpr_YPosHi + x, 0x00);
        a = static_cast<uint8_t>(R8(0x0587) & 0x03);
        if (Cmp(a, 0x02), c) {
            Asl();
            W8(0xB1 + x, a);
        }
        y = static_cast<uint8_t>(Def::SpriteID_NorSpr33_LargeVeggie); // CODE_12DB37
        W8(Ram::NorSpr_SpriteID + x, y);
        CODE_1299A4(); // CODE_129F81: the same instructions
        W8(Ram::NorSpr_YSpeed + x, 0xD0);
    }

    // =====================================================================
    // Wart ($2C) and his bubbles ($11)
    // =====================================================================

    // SMB2U_NorSpr2C_Wart_InitRt ($12DB43): six hits.
    void Wart_InitRt() {
        CODE_129F9D();
        W8(Ram::NorSpr2C_Wart_CurrentHP + x, 0x06);
        W8(Ram::NorSpr2C_Wart_InitialXPosHi + x, R8(Ram::NorSpr_XPosHi + x));
    }

    // SMB2U_NorSpr2C_Wart_Status01 ($12DB51): paces, and every 256 frames
    // spews a volley of bubbles (one every 16); beaten, he flashes, then
    // falls off the screen in a rain of smoke.
    void Wart_Status01() {
        if (R8(Ram::NorSpr2C_Wart_IsFallingOffscreenFlag + x) != 0) {
            Wart_IsDead();
            return;
        }
        if (R8(Ram::NorSpr2C_Wart_CurrentHP + x) == 0) {
            a = 0x80;
            W8(Ram::NorSpr2C_Wart_HurtTimer + x, a);
            W8(Ram::NorSpr2C_Wart_IsFallingOffscreenFlag + x, a);
            GenericSpriteGraphicsRt(); // CODE_12DBC5
            return;
        }
        Inc(Ram::NorSpr2C_Wart_MovementTimer + x); // CODE_12DB62
        if ((R8(Ram::Global_FrameCounter) & 0xFF) == 0) {
            W8(Ram::NorSpr2C_Wart_SpitBubblesTimer + x, 0x5F);
            Inc(Ram::NorSpr2C_Wart_BubbleYSpeedIndex + x);
        }
        W8(Ram::NorSpr_XSpeed + x, 0x00); // CODE_12DB71
        if (R8(Ram::NorSpr2C_Wart_MovementTimer + x) & 0x40) {
            Inc(Ram::NorSpr2C_Wart_AnimationFrameCounter + x);
            a = 0xF8;
            y = R8(Ram::NorSpr2C_Wart_MovementTimer + x);
            if (Neg(y)) a = 0x08;
            W8(Ram::NorSpr_XSpeed + x, a); // CODE_12DB86
        }
        UpdateNormalSpritePosition_X(); // CODE_12DB88
        if (R8(Ram::NorSpr_FlashingTimer + x) == 0) {
            a = R8(Ram::NorSpr2C_Wart_SpitBubblesTimer + x);
            if (a != 0 && (a & 0x0F) == 0 &&
                FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03))) {
                W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_WartRoar));
                y = static_cast<uint8_t>(R8(Ram::NorSpr2C_Wart_BubbleYSpeedIndex + x) & 0x03);
                a = R8(Ram::NorSpr2C_Wart_SpitBubblesTimer + x);
                x = R8(Ram::Global_ScratchRAM00);
                Lsr();
                a ^= 0xFF;
                W8(Ram::NorSpr_XSpeed + x, a);
                W8(Ram::NorSpr_YSpeed + x, R8(kDATA_119B2A + y));
                W8(Ram::NorSpr_SpriteID + x, static_cast<uint8_t>(Def::SpriteID_NorSpr11_WartBubble));
                a = R8(Ram::NorSpr_YPosLo + x);
                Adc(0x08);
                W8(Ram::NorSpr_YPosLo + x, a);
                CODE_1299A4(); // CODE_129F81: the same instructions
                x = R8(Ram::NorSpr_CurrentSlotID);
            }
        }
        GenericSpriteGraphicsRt(); // CODE_12DBC5
    }
    // SMB2U_NorSpr2C_Wart_Status01's IsDead: flashing (his hurt palette on
    // the last frame), then drifting right and falling with a puff of smoke
    // every 32 frames, dead below Y $D0. (After a puff, X is the puff's
    // slot, as in the ROM.)
    void Wart_IsDead() {
        a = R8(Ram::NorSpr2C_Wart_HurtTimer + x);
        if (a != 0) {
            W8(Ram::NorSpr_FlashingTimer + x, a);
            if (Cmp(a, 0x01) == 0) BufferWartHurtFlashPaletteData();
            Inc(Ram::NorSpr2C_Wart_AnimationFrameCounter + x); // CODE_12DBD7
            Inc(Ram::NorSpr2C_Wart_AnimationFrameCounter + x);
            W8(Ram::NorSpr_YSpeed + x, 0xF0);
            GenericSpriteGraphicsRt(); // CODE_12DC19
            return;
        }
        W8(Ram::NorSpr_XSpeed + x, 0x04); // CODE_12DBE3
        UpdateNormalSpritePosition_X();
        UpdateNormalSpritePosition_Y();
        a = R8(Ram::Global_FrameCounter);
        Lsr();
        if (!c) {
            a = Inc(Ram::NorSpr_YSpeed + x);
            if (!Neg(a) && (R8(Ram::Global_FrameCounter) & 0x1F) == 0) {
                FindFreeNormalSpriteSlot(static_cast<uint8_t>(Def::MaxNormalSpriteSlot - 0x03));
                x = R8(Ram::Global_ScratchRAM00);
                a = R8(Ram::NorSpr_YPosLo + x);
                Adc(0x08);
                W8(Ram::NorSpr_YPosLo + x, a);
                CODE_12B1FF();
                W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_LemmyWendyLandInLava));
            }
        }
        a = R8(Ram::NorSpr_YPosLo + x); // CODE_12DC0F
        if (Cmp(a, 0xD0), c) W8(Ram::NorSpr_CurrentStatus + x, static_cast<uint8_t>(Def::NorSprStatus02_Dead));
        GenericSpriteGraphicsRt(); // CODE_12DC19
    }

    // SMB2U_BufferWartHurtFlashPaletteData ($13DCC2): sprite palette row
    // $D0 from DATA_14BAE0, and the whole palette re-sent (CODE_13DEDC).
    void BufferWartHurtFlashPaletteData() {
        for (uint32_t i = 0; i < 0x20; i += 2) W16(PaletteMirror::LowByte(0xD0) + i, R16(kDATA_14BAE0 + i));
        a = 0x01;
        W8(Ram::Global_UpdateEntirePaletteFlag, a);
    }

    // SMB2U_NorSpr11_WartBubble_Status01 ($12DC1C): flies in its arc.
    void WartBubble_Status01() {
        Inc(0x9F + x);
        UpdateNormalSpritePosition_X();
        UpdateNormalSpritePosition_Y();
        Inc(Ram::NorSpr_YSpeed + x);
        GenericSpriteGraphicsRt();
    }

    // CODE_12DC2A: Wart drawn in three pieces (head $9C/$A0/$AC, body
    // $A4/$A8, feet $B0/$B4/$B8), each at an OAM index rotating every frame
    // ($1268 table), and his open mouth's two tiles above when on screen.
    void CODE_12DC2A() {
        const uint16_t index = R16(Ram::Level_OAMBufferIndexLo);
        W16(0x126C, index);
        W16(0x1274, index);
        a = static_cast<uint8_t>((R8(Ram::Global_FrameCounter) & 0x03) << 1);
        W8(Ram::Global_ScratchRAM07, a);
        y = a;
        W16(Ram::Level_OAMBufferIndexLo, R16(0x1268 + y));
        if (R8(Ram::Level_YOffscreenSpriteFlag) != 0) return; // CODE_12DC29 (the USA arm)
        y = R8(Ram::NorSpr2C_Wart_CurrentHP + x);
        if (y == 0) W8(Ram::NorSpr_PropertyBits0065 + x, 0x4E);
        const uint8_t flags = R8(Ram::Level_XOffscreenSpriteFlags); // CODE_12DC56: PHA / PHA
        // The head.
        y = 0xAC;
        bool useY = true;
        if (R8(Ram::NorSpr2C_Wart_IsFallingOffscreenFlag + x) == 0) {
            a = R8(Ram::NorSpr_FlashingTimer + x);
            if (a == 0) {
                useY = false; // CODE_12DC72
            } else if (!((Cmp(a, 0x30), c)) && (a & 0x08) == 0) {
                y = 0x9C;
            }
        }
        if (useY) {
            a = y; // CODE_12DC6F
        } else {
            a = 0x9C; // CODE_12DC72
            y = R8(Ram::NorSpr2C_Wart_HurtTimer + x);
            if (y != 0) a = 0xA0;
        }
        GenericSpriteGraphicsRt_Entry2(); // CODE_12DC7A
        W8(Ram::Level_SpriteTileYDispLo, R8(Ram::Global_ScratchRAM00)); // the USA arm
        // The body.
        y = R8(Ram::Global_ScratchRAM07);
        W16(Ram::Level_OAMBufferIndexLo, R16(0x126A + y));
        y = 0xA4;
        bool hurt;
        if (R8(Ram::NorSpr2C_Wart_IsFallingOffscreenFlag + x) != 0) {
            hurt = true;
        } else {
            a = R8(Ram::NorSpr_FlashingTimer + x);
            if (a == 0) {
                hurt = R8(Ram::NorSpr2C_Wart_HurtTimer + x) != 0; // CODE_12DCA3
            } else {
                hurt = (Cmp(a, 0x30), c) || (a & 0x08) != 0;
            }
        }
        if (hurt) y = 0xA8; // CODE_12DCA7
        W8(Ram::Level_XOffscreenSpriteFlags, flags); // CODE_12DCA9: PLA
        a = y;
        GenericSpriteGraphicsRt_Entry2();
        W8(Ram::Level_SpriteTileYDispLo, R8(Ram::Global_ScratchRAM00)); // the USA arm
        // The feet.
        y = R8(Ram::Global_ScratchRAM07);
        W16(Ram::Level_OAMBufferIndexLo, R16(0x126C + y));
        y = 0xB8;
        if (R8(Ram::NorSpr_XSpeed + x) != 0) {
            y = 0xB0;
            if (R8(Ram::NorSpr2C_Wart_AnimationFrameCounter + x) & 0x10) y = 0xB4;
        }
        W8(Ram::Level_XOffscreenSpriteFlags, flags); // CODE_12DCD2: PLA
        a = y;
        GenericSpriteGraphicsRt_Entry2();
        if (R8(Ram::Level_XOffscreenSpriteFlags) != 0) {
            x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12DD70
            return;
        }
        // CODE_12DCE0: his mouth, $20 right of his left edge.
        const uint16_t step = R8(Ram::Global_ScratchRAM07);
        const uint16_t x16 = R16(0x126C + step); // the USA arm
        uint16_t y16 = R16(0x126E + step);
        a = R8(Ram::Level_SpriteTileXDispLo);
        c = false;
        Adc(0x20);
        if (c) {
            x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12DD70
            return;
        }
        W8(OAMBuffer::XDisp(0) + y16, a);
        W8(OAMBuffer::XDisp(1) + y16, a);
        W8(0x0712, a);
        a = R8(Ram::Global_ScratchRAM00); // the USA arm
        Sbc(0x2F);
        W8(OAMBuffer::YDisp(0) + y16, a);
        Adc(0x0F);
        W8(OAMBuffer::YDisp(1) + y16, a);
        Adc(0x10);
        W8(0x0713, a);
        a = R8(OAMBuffer::Prop(0) + x16);
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        W8(0x0714, a);
        W8(OAMBuffer::Tile(0) + y16, 0xC4);
        W8(OAMBuffer::Tile(1) + y16, 0xCA);
        y16 = static_cast<uint16_t>(y16 >> 2);
        a = static_cast<uint8_t>(((R8(Ram::Level_XOffscreenSpriteFlags) & 0x04) >> 2) | 0x02);
        W8(OAMTileSizeBuffer::Slot(0) + y16, a);
        W8(OAMTileSizeBuffer::Slot(1) + y16, a);
        W8(0x0715, a);
        CODE_14E483();
        y16 = R16(0x02F8);
        W8(OAMBuffer::XDisp(0) + y16, R8(0x0712));
        W8(OAMBuffer::YDisp(0) + y16, R8(0x0713)); // the USA arm
        W8(OAMBuffer::Tile(0) + y16, 0xE0);
        W8(OAMBuffer::Prop(0) + y16, R8(0x0714));
        y16 = static_cast<uint16_t>(y16 >> 2);
        a = R8(0x0715);
        W8(OAMTileSizeBuffer::Slot(0) + y16, a);
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12DD70
        y = static_cast<uint8_t>(y16);
    }

    // =====================================================================
    // The rocket ($38)
    // =====================================================================

    // SMB2U_NorSpr38_RocketShip_Status01 ($12CFC3): pulled up and carried,
    // it takes off -- rumbling, then climbing -- and off the top of the
    // screen carries the player to the next area; landing, it lets the
    // player out and explodes.
    void RocketShip_Status01() {
        if (R8(Ram::NorSpr38_RocketShip_CanLaunchFlag + x) == 0) {
            CODE_12D191();
            return;
        }
        y = 0x03; // CODE_12CFCA
        a = R8(Ram::NorSpr_YSpeed + x);
        if (a == 0 || (Cmp(a, 0xFD), c)) {
            y = 0x3F; // CODE_12CFD4: shaking on the pad
            Inc(Ram::Level_SpriteTileXDispLo);
            if ((R8(Ram::Global_FrameCounter) & 0x02) == 0) {
                Dec(Ram::Level_SpriteTileXDispLo);
                Dec(Ram::Level_SpriteTileXDispLo);
            }
        }
        a = static_cast<uint8_t>(y & R8(Ram::Global_FrameCounter)); // CODE_12CFE5
        if (a == 0) {
            a = Dec(Ram::NorSpr_YSpeed + x);
            if (Cmp(a, 0xFA) == 0) {
                W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_RocketTakeoff));
            }
        }
        UpdateNormalSpritePosition_Y(); // CODE_12CFF7
        if (R8(Ram::NorSpr38_RocketShip_CanEjectCharacter + x) == 0) {
            y = R8(Ram::NorSpr_YPosHi + x);
            if (Neg(y) && (Cmp(R8(Ram::NorSpr_YPosLo + x), 0xD0), !c)) {
                // Off the top: to the next area, the rocket carried along.
                game_.ClearSpriteSlots_CODE_14E35A();
                W8(Ram::NorSpr_SpriteToCarryThroughScreenTransition, static_cast<uint8_t>(Def::SpriteID_NorSpr38_RocketShip));
                Inc(Ram::Player_TeleportFlag);
                Inc(0x02B8);
                W8(Ram::Player_EntranceTypeToUse, 0x05);
                W8(Ram::Player_CurrentState, static_cast<uint8_t>(Def::PlayerState00_Normal));
                return;
            }
        } else {
            a = R8(Ram::NorSpr_YPosLo + x); // CODE_12D023: landing
            if (Cmp(a, 0x30), !c) {
                y = R8(Ram::Player_HideAndFreezePlayerFlag);
                if (y != 0) {
                    // CODE_12D035: the player steps out.
                    a = 0x00;
                    W8(Ram::Player_HideAndFreezePlayerFlag, a);
                    W8(Ram::Player_CarryingSomethingFlag, a);
                    W8(0x3C, a);
                    a = R8(Ram::NorSpr_YPosLo + x);
                    Adc(0x20);
                    W8(0x32, a);
                    W8(Ram::Player_OnScreenPosYLo, a);
                } else if (Cmp(a, 0x18), !c) {
                    CODE_12B126(); // the USA arm
                    return;
                }
            }
        }
        CODE_12D1A8(); // CODE_12D047
        // The exhaust: three columns at OAM $68-$6E, by the climb's speed
        // band ($0714: 0 slow ... 2 fast, two rows).
        W8(0x0712, R8(Ram::NorSpr_YPosLo + x));
        W8(0x0713, R8(Ram::NorSpr_YPosHi + x));
        y = 0x00;
        a = R8(Ram::NorSpr_YSpeed + x);
        if (Cmp(a, 0xFE), !c) {
            ++y;
            if (Cmp(a, 0xFD) != 0) ++y;
        }
        W8(0x0714, y); // CODE_12D062
        a = R8(Ram::Level_SpriteTileXDispLo);
        c = false;
        Adc(0xFD);
        W8(OAMBuffer::XDisp(0x68), a);
        W8(OAMBuffer::XDisp(0x6C), a);
        c = false;
        Adc(0x07);
        W8(OAMBuffer::XDisp(0x69), a);
        W8(OAMBuffer::XDisp(0x6D), a);
        W8(OAMBuffer::XDisp(0x6B), a);
        c = false;
        Adc(0x07);
        W8(OAMBuffer::XDisp(0x6A), a);
        W8(OAMBuffer::XDisp(0x6E), a);
        a = 0x1E;
        c = false;
        Adc(R8(0x0712));
        W8(OAMBuffer::YDisp(0x68), a);
        W8(OAMBuffer::YDisp(0x69), a);
        W8(OAMBuffer::YDisp(0x6A), a);
        if (Cmp(y, 0x02) == 0) {
            c = false;
            Adc(0x07);
            W8(OAMBuffer::YDisp(0x6C), a);
            W8(OAMBuffer::YDisp(0x6D), a);
            W8(OAMBuffer::YDisp(0x6E), a);
            c = false;
            Adc(0x07);
            W8(OAMBuffer::YDisp(0x6B), a);
        }
        // CODE_12D0AB: hidden off the screen vertically.
        const uint16_t exhaustY = static_cast<uint16_t>(R16(0x0712) + 0x0020);
        if (exhaustY >= 0x00EA && exhaustY < 0xFFD0) {
            for (uint32_t i = 0x68; i <= 0x6E; ++i) W8(OAMBuffer::YDisp(i), 0xF0);
        }
        a = 0x22; // CODE_12D0D7
        for (uint32_t i = 0x68; i <= 0x6B; ++i) W8(OAMBuffer::Prop(i), a);
        a |= 0x40;
        for (uint32_t i = 0x6C; i <= 0x6E; ++i) W8(OAMBuffer::Prop(i), a);
        for (uint32_t i = 0x68; i <= 0x6E; ++i) W8(OAMTileSizeBuffer::Slot(i), 0x00);
        x = 0x06;
        if (Cmp(y, 0x02) != 0) x = 0x0C;
        a = static_cast<uint8_t>(x & R8(Ram::Global_FrameCounter)); // CODE_12D111
        Lsr();
        if (Cmp(y, 0x02) != 0) Lsr();
        W8(Ram::Global_ScratchRAM00, a); // CODE_12D11A
        a = static_cast<uint8_t>(y << 2);
        c = false;
        Adc(R8(Ram::Global_ScratchRAM00));
        x = a;
        a = static_cast<uint8_t>(R8(kDATA_12CFB7 + x) << 2);
        x = a;
        static constexpr uint8_t kColumns[4][2] = {{0x68, 0x6E}, {0x69, 0x6D}, {0x6A, 0x6C}, {0x6B, 0x6B}};
        for (unsigned k = 0; k < 4; ++k) {
            a = R8(kDATA_12CF9B + k + x);
            if (Cmp(a, 0xFF) == 0) {
                a = 0xF0;
                W8(OAMBuffer::YDisp(kColumns[k][0]), a);
                if (k != 3) W8(OAMBuffer::YDisp(kColumns[k][1]), a);
            }
            W8(OAMBuffer::Tile(kColumns[k][0]), a);
            if (k != 3) W8(OAMBuffer::Tile(kColumns[k][1]), a);
        }
        if (Cmp(y, 0x02) != 0) {
            a = 0xF0;
            for (uint32_t i = 0x6B; i <= 0x6E; ++i) W8(OAMBuffer::YDisp(i), a);
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12D18E
    }
    // CODE_12D191: on the pad; picked up, it arms (rumbling, the player
    // hidden inside).
    void CODE_12D191() {
        a = R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if (Cmp(a, 0x01) == 0) {
            W8(Ram::NorSpr38_RocketShip_CanLaunchFlag + x, a);
            W8(Ram::Player_HideAndFreezePlayerFlag, a);
            W8(Ram::Global_SoundCh3, static_cast<uint8_t>(Def::Define_SMAS_Sound0063_Rumble));
            W8(Ram::NorSpr_YSpeed + x, 0xFE);
        }
        ProcessCarriedSprite(); // CODE_12D1A5
        CODE_12D1A8();
    }

    // CODE_12D1A8: the rocket's body, two 2-column halves at OAM $40 and
    // $50 (the USA arm: only on the screen vertically), in its ID's palette
    // row (DATA_15EBA5).
    void CODE_12D1A8() {
        if (R8(Ram::Level_YOffscreenSpriteFlag) != 0) {
            x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12D18E
            return;
        }
        W8(Ram::Global_ScratchRAM00, R8(Ram::Level_SpriteTileYDispLo));
        a = R8(Ram::Level_SpriteTileXDispLo);
        c = true;
        Sbc(0x08);
        W8(Ram::Global_ScratchRAM01, a);
        a = 0x02;
        W8(Ram::Global_ScratchRAM02, a);
        W8(Ram::Global_ScratchRAM05, a);
        W8(Ram::Global_ScratchRAM0C, a);
        {
            const uint8_t savedX = x; // PHX
            x = R8(Ram::NorSpr_SpriteID + x);
            a = static_cast<uint8_t>(R8(kDATA_15EBA5 + x) & 0x0F);
            W8(0x0213, a);
            x = savedX;
        }
        W8(Ram::Global_ScratchRAM03, static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0x20));
        W8(0x02F8, 0x40);
        W8(0x02F9, 0x00);
        x = 0x94;
        CODE_12BED6();
        a = R8(Ram::Global_ScratchRAM01);
        c = false;
        Adc(0x10);
        W8(Ram::Global_ScratchRAM01, a);
        Dec(Ram::Global_ScratchRAM02);
        W8(Ram::Global_ScratchRAM00, R8(Ram::Level_SpriteTileYDispLo));
        W8(0x02F8, 0x50);
        W8(0x02F9, 0x00);
        x = 0x94;
        CODE_12BED6();
    }
