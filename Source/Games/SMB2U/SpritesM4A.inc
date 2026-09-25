// SMB2U M4 sprites, group A: world 1's remaining enemies (included inside
// SpriteEngine in Sprites.cpp).
//
// dispatch: init   $129FE3 (ID $0F)      -> YellowBeezo_InitRt()
// dispatch: init   $12A00F (ID $17)      -> Phanto_InitRt()
// dispatch: status $12B373 (ID $17)      -> Phanto_Status01()
// dispatch: init   $12A9D3 (IDs $2E-$31) -> Spark_InitRt()
// dispatch: status $12A9E3 (IDs $2E-$31) -> Spark_Status01()
// dispatch: init   $12CCBA (IDs $18/$19) -> Cobrat_InitRt()
// dispatch: status $12CCC5 (ID $19)      -> GroundCobrat_Status01()
// dispatch: status $12CD44 (ID $18)      -> VaseCobrat_Status01()
// dispatch: status $12AACE (ID $20)      -> Fireball_Status01()
// dispatch: init   $12A01C (ID $09)      -> BobOmb_InitRt()
// dispatch: status $12B4A3 (ID $09)      -> BobOmb_Status01()
// dispatch: status $12C613 (ID $12)      -> Pidgit_Status01()
// dispatch: draw   $12C68E (ID $12)      -> CODE_12C68E()
// dispatch: status $12C4F6 (ID $41)      -> MagicCarpet_Status01()
// dispatch: draw   $12C6E5 (ID $41)      -> CODE_12C6E5()

    static constexpr uint32_t kDATA_119794 = 0x119794; // the Beezo's X from the camera's edge, by direction
    static constexpr uint32_t kDATA_119796 = 0x119796; // ...its dive speed by the player's screen row
    static constexpr uint32_t kDATA_119822 = 0x119822; // Phanto's X acceleration by direction
    static constexpr uint32_t kDATA_119824 = 0x119824; // ...the X speed where it turns
    static constexpr uint32_t kDATA_119826 = 0x119826; // ...its Y acceleration toward the player
    static constexpr uint32_t kDATA_119829 = 0x119829; // ...its Y speed cap
    static constexpr uint32_t kDATA_1197E8 = 0x1197E8; // a Spark's X speed by ID
    static constexpr uint32_t kDATA_1197EA = 0x1197EA; // ...its Y speed by ID
    static constexpr uint32_t kDATA_1197EE = 0x1197EE; // ...the wall bits of its axis
    static constexpr uint32_t kDATA_1197F0 = 0x1197F0; // ...the other axis's speed offset
    static constexpr uint32_t kDATA_119AA2 = 0x119AA2; // the magic carpet's target speed by d-pad bits
    static constexpr uint32_t kDATA_119AA6 = 0x119AA6; // ...its facing per animation frame
    static constexpr uint32_t kDATA_119AB2 = 0x119AB2; // Pidgit's idle Y acceleration
    static constexpr uint32_t kDATA_119AB4 = 0x119AB4; // ...its idle Y turning speed
    static constexpr uint32_t kDATA_119AB6 = 0x119AB6; // ...its idle X acceleration
    static constexpr uint32_t kDATA_119AB8 = 0x119AB8; // ...its idle X turning speed
    static constexpr uint32_t kDATA_119ABA = 0x119ABA; // ...its swoop's X speed
    static constexpr uint32_t kDATA_15D1FB = 0x15D1FB; // the magic carpet's left tile pair per frame
    static constexpr uint32_t kDATA_15D1FD = 0x15D1FD; // ...its right tile pair

    // =====================================================================
    // The Yellow Beezo ($0F)
    // =====================================================================

    // SMB2U_NorSpr0F_YellowBeezo_InitRt ($129FE3): enters at the camera's
    // edge it flies in from, diving at the player's screen row.
    void YellowBeezo_InitRt() {
        CODE_129F9D();
        y = R8(0x6E);
        a = R8(Ram::Global_CameraXPosLo);
        Adc(R8(kDATA_119794 - 1 + y));
        W8(Ram::NorSpr_XPosLo + x, a);
        a = R8(Ram::Global_CameraXPosHi);
        Adc(0x00);
        W8(Ram::NorSpr_XPosHi + x, a);
        CODE_129FFE();
    }
    // CODE_129FFE: the dive speed toward the player's row on the screen (row
    // 0 when the player is above the level).
    void CODE_129FFE() {
        a = R8(Ram::Player_YPosHi);
        if (Neg(a)) {
            y = 0x00;
        } else {
            a = R8(Ram::Player_YPosLo); // CODE_12A006
            c = true;
            Sbc(R8(Ram::Global_CameraYPosLo));
            Lsr(); Lsr(); Lsr(); Lsr();
            y = a;
        }
        a = R8(kDATA_119796 + y); // CODE_12A010
        W8(Ram::NorSpr_YSpeed + x, a);
    }

    // =====================================================================
    // Phanto ($17)
    // =====================================================================

    // SMB2U_NorSpr17_Phanto_InitRt ($12A00F): drifting, and asleep until
    // the key is picked up ($A0).
    void Phanto_InitRt() {
        CODE_129F9D();
        W8(Ram::NorSpr_XSpeed + x, 0x0C);
        W8(Ram::NorSpr17_Phanto_ActivationCountdown, 0xA0);
    }

    // SMB2U_NorSpr17_Phanto_Status01 ($12B373): once the key is carried it
    // counts down (flash at $80, rumble at $40), then chases the player --
    // swaying in X, homing in Y, and on a horizontal level riding the
    // player's X speed. Set down, the key stops it waking further.
    void Phanto_Status01() {
        if (R8(Ram::NorSpr17_Phanto_RumbleFrameCounter + x) != 0) Dec(Ram::NorSpr17_Phanto_RumbleFrameCounter + x);
        GenericSpriteGraphicsRt(); // CODE_12B381
        y = 0x01;
        a = R8(Ram::Player_CarryingSomethingFlag);
        if (a != 0) {
            x = R8(Ram::Player_CarriedSpriteIndex);
            a = R8(Ram::NorSpr_SpriteID + x);
            x = R8(Ram::NorSpr_CurrentSlotID);
            if ((Cmp(a, Def::SpriteID_NorSpr3D_Key), c) && (Cmp(a, Def::SpriteID_NorSpr3E_Potion), !c)) {
                a = R8(Ram::NorSpr17_Phanto_ActivationCountdown);
                if (Cmp(a, 0xA0) == 0) Dec(Ram::NorSpr17_Phanto_ActivationCountdown);
                --y; // CODE_12B3A3
            }
        }
        // CODE_12B3A4: below the player (by the pages plus one), home up.
        a = R8(Ram::NorSpr_YPosHi + x);
        c = false;
        Adc(0x01);
        W8(Ram::Global_ScratchRAM05, a);
        a = R8(Ram::Player_YPosLo);
        Cmp(a, R8(Ram::NorSpr_YPosLo + x));
        x = static_cast<uint8_t>(R8(Ram::Player_YPosHi) + 1);
        a = x;
        x = R8(Ram::NorSpr_CurrentSlotID);
        Sbc(R8(Ram::Global_ScratchRAM05));
        if (Neg(a)) ++y;
        a = R8(Ram::NorSpr_YSpeed + x); // CODE_12B3BA
        if (Cmp(a, R8(kDATA_119829 + y)) != 0) {
            c = false;
            Adc(R8(kDATA_119826 + y));
            W8(Ram::NorSpr_YSpeed + x, a);
        }
        // CODE_12B3C7: the X sway, stepped every time the counter wraps.
        a = R8(Ram::NorSpr17_Phanto_ChangeXSpeedCounter + x);
        c = false;
        Adc(0xA0);
        W8(Ram::NorSpr17_Phanto_ChangeXSpeedCounter + x, a);
        if (c) {
            a = static_cast<uint8_t>(R8(Ram::NorSpr17_Phanto_XMovementDirection + x) & 0x01);
            y = a;
            a = R8(Ram::NorSpr_XSpeed + x);
            c = false;
            Adc(R8(kDATA_119822 + y));
            W8(Ram::NorSpr_XSpeed + x, a);
            if (Cmp(a, R8(kDATA_119824 + y)) == 0) Inc(Ram::NorSpr17_Phanto_XMovementDirection + x);
        }
        // CODE_12B3E8
        if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
            W8(Ram::NorSpr_XSpeedOffset + x, R8(Ram::Player_XSpeed));
        }
        // CODE_12B3F1: waking up holds it still.
        y = R8(Ram::NorSpr17_Phanto_ActivationCountdown);
        if (y != 0) {
            if (Cmp(y, 0xA0) != 0) {
                if (Cmp(y, 0x80) == 0) W8(Ram::NorSpr_FlashingTimer + x, 0x40);
                if (Cmp(y, 0x40) == 0) { // CODE_12B403
                    W8(Ram::NorSpr17_Phanto_RumbleFrameCounter + x, 0x40);
                    W8(Ram::Global_SoundCh1, static_cast<uint8_t>(Def::Define_SMAS_Sound0060_PhantoRumble));
                }
                Dec(Ram::NorSpr17_Phanto_ActivationCountdown); // CODE_12B411
            }
            a = 0x00; // CODE_12B414
            W8(Ram::NorSpr_XSpeedOffset + x, a);
            W8(Ram::NorSpr_XSpeed + x, a);
            W8(Ram::NorSpr_YSpeed + x, a);
        }
        CODE_12B49D(); // CODE_12B41D
    }

    // =====================================================================
    // The Sparks ($2E-$31)
    // =====================================================================

    // SMB2U_NorSprXX_Spark_InitRt ($12A9D3): its speeds by its ID
    // (direction and pace).
    void Spark_InitRt() {
        CODE_129F9D();
        y = R8(Ram::NorSpr_SpriteID + x);
        a = R8(kDATA_1197E8 - Def::SpriteID_NorSpr2E_SlowCounterclockwiseSpark + y);
        W8(Ram::NorSpr_XSpeed + x, a);
        a = R8(kDATA_1197EA - Def::SpriteID_NorSpr2E_SlowCounterclockwiseSpark + y);
        W8(Ram::NorSpr_YSpeed + x, a);
    }

    // SMB2U_NorSprXX_Spark_Status01 ($12A9E3): crawls along one axis; on
    // each whole cell it checks the walls -- a wall ahead turns it onto the
    // other axis, and losing the wall it hugs wraps it around the corner.
    void Spark_Status01() {
        if (CODE_12BB1C()) return;
        CODE_12AA49();
        y = 0x0A;
        if (R8(Ram::Global_FrameCounter) & 0x04) y = 0x06;
        W8(0x0248, y); // CODE_12A9F9
        GenericSpriteGraphicsRt();
        a = static_cast<uint8_t>((R8(Ram::NorSpr_XPosLo + x) | R8(Ram::NorSpr_YPosLo + x)) & 0x0F);
        if (a == 0) {
            HandleNormalSpriteLevelCollision_Entry2();
            y = R8(Ram::NorSprXX_Spark_MovementAxis + x);
            a = static_cast<uint8_t>(R8(0x5B + x) & R8(kDATA_1197EE + y));
            if (a == 0) {
                a = static_cast<uint8_t>(y ^ 0x01); // CODE_12AA35
                W8(Ram::NorSprXX_Spark_MovementAxis + x, a);
                CODE_12AA24();
            } else {
                a = static_cast<uint8_t>((R8(kDATA_1197EE + y) ^ 0x0F) & R8(0x5B + x));
                if (a != 0) {
                    a = static_cast<uint8_t>(y ^ 0x01);
                    W8(Ram::NorSprXX_Spark_MovementAxis + x, a);
                    y = a;
                    CODE_12AA24(); // falls in, and its RTS ends the frame
                    return;
                }
            }
        }
        // CODE_12AA3E
        if (R8(Ram::NorSprXX_Spark_MovementAxis + x) == 0) {
            UpdateNormalSpritePosition_X();
        } else {
            UpdateNormalSpritePosition_Y(); // CODE_12AA46
        }
    }
    // CODE_12AA24: negate the speed of axis Y's partner (XSpeed or YSpeed).
    void CODE_12AA24() {
        a = x;
        c = false;
        Adc(R8(kDATA_1197F0 + y));
        y = a;
        a = static_cast<uint8_t>(R8(Ram::NorSpr_XSpeed + y) ^ 0xFF);
        Adc(0x01);
        W8(Ram::NorSpr_XSpeed + y, a);
    }
    // CODE_12AA49 ($12AA43): the animation counter, twice as fast.
    void CODE_12AA49() {
        Inc(0x9F + x);
        Inc(0x9F + x);
    }

    // =====================================================================
    // The Cobrats ($18 in a vase, $19 in the ground)
    // =====================================================================

    // SMB2U_NorSprXX_Cobrat_InitRt ($12CCBA): remember where it sits
    // (8 pixels up).
    void Cobrat_InitRt() {
        CODE_129F9D();
        a = R8(Ram::NorSpr_YPosLo + x);
        c = true;
        Sbc(0x08);
        W8(Ram::NorSprXX_Cobrat_InitialYPos + x, a);
    }

    // CODE_129FD4 ($129FCD) / CODE_129FD7: face the player and walk at the
    // default speed (doubled by property $046E bit 6).
    void CODE_129FD4() {
        CheckPlayerPositionRelativeToSprite();
        CODE_129FD7();
    }
    void CODE_129FD7() {
        ++y;
        a = y;
        W8(Ram::NorSpr_FacingDirection + x, a);
        a = R8(kDATA_1197B0 + y);
        W8(Ram::NorSpr_XSpeed + x, a);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits046E + x) & 0x40);
        if (a != 0) AslM(Ram::NorSpr_XSpeed + x);
    }

    // SMB2U_NorSprXX_Cobrat_Status01 ($12CCC5): the ground Cobrat bobs in
    // the sand until the player is within $40 pixels, then leaps out and
    // walks, turning toward the player every 64 frames and spitting a
    // bullet every 256.
    void GroundCobrat_Status01() {
        if (CODE_12BB1C()) return;
        if (CODE_12BA55()) return;
        if (EndSpriteProcessingIfBeingCarried()) return;
        HandleNormalSpriteLevelCollision();
        a = R8(Ram::NorSpr19_GroundDwellingCobrat_OutOfTheGroundFlag + x);
        if (a == 0) {
            W8(Ram::NorSpr_XSpeed + x, a);
            CheckPlayerPositionRelativeToSprite();
            a = R8(Ram::Global_ScratchRAM0F);
            Adc(0x40);
            if (Cmp(a, 0x80), c) {
                // CODE_12CCEC: bob in place.
                Inc(Ram::NorSpr19_GroundDwellingCobrat_WaitBobbingTimer + x);
                y = 0xFC;
                if (R8(Ram::NorSpr19_GroundDwellingCobrat_WaitBobbingTimer + x) & 0x20) y = 0x04;
                W8(Ram::NorSpr_YSpeed + x, y); // CODE_12CCFA
                UpdateNormalSpritePosition_Y();
                W8(Ram::NorSpr_PropertyBits0065 + x, 0x61);
                GenericSpriteGraphicsRt();
                return;
            }
            Inc(Ram::NorSpr19_GroundDwellingCobrat_OutOfTheGroundFlag + x);
            W8(Ram::NorSpr_YSpeed + x, 0xC0);
        }
        // CODE_12CD06: the leap tops out $18 above where it sat.
        a = R8(Ram::NorSpr_YSpeed + x);
        if (!Neg(a)) {
            a = R8(Ram::NorSprXX_Cobrat_InitialYPos + x);
            c = true;
            Sbc(0x18);
            if (Cmp(a, R8(Ram::NorSpr_YPosLo + x)), !c) {
                W8(Ram::NorSpr_YPosLo + x, a);
                W8(Ram::NorSpr_YSpeed + x, 0x00);
            }
        }
        // CODE_12CD19
        CODE_12A0B1();
        a = Inc(0x9F + x);
        const uint8_t counter = a; // PHA
        if ((a & 0x3F) == 0) CODE_129FD4();
        a = counter; // CODE_12CD28: PLA
        if (a == 0) W8(Ram::NorSprXX_Cobrat_WaitBeforeSpittingBullet + x, 0x18);
        // CODE_12CD30
        if (R8(0x5B + x) & 0x03) CODE_12C24E();
        a = 0x41; // CODE_12CD39
        if (Neg(R8(Ram::NorSpr_YSpeed + x))) a = 0x61;
        CODE_12CDD2(); // CODE_12CD41
    }

    // SMB2U_NorSprXX_Cobrat_Status01's VaseDwellingCobratEntry ($12CD44):
    // the vase Cobrat faces the player and bobs in its vase, then jumps out
    // ($D0) and spits a bullet at the top; landing on the player's head from
    // below... lands it dead. Back at its height it waits $A0 frames.
    void VaseCobrat_Status01() {
        if (Cmp(R8(Ram::NorSpr_IsBeingCarriedFlag + x), 0x05) == 0) {
            W8(Ram::NorSpr_PropertyBits0065 + x, static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0xDF));
        }
        if (CODE_12BB1C()) return; // CODE_12CD50
        if (CODE_12BA55()) return;
        if (EndSpriteProcessingIfBeingCarried()) return;
        HandleNormalSpriteLevelCollision();
        if (R8(0x5B + x) & 0x08) {
            W8(Ram::NorSpr_YPosLo + x, R8(Ram::NorSprXX_Cobrat_InitialYPos + x));
            return;
        }
        CheckPlayerPositionRelativeToSprite(); // CODE_12CD67
        ++y;
        W8(Ram::NorSpr_FacingDirection + x, y);
        if (R8(Ram::NorSpr18_VaseDwellingCobrat_CurrentState + x) == 0) {
            if (R8(Ram::NorSpr18_VaseDwellingCobrat_WaitBeforeJumpingTimer + x) == 0) {
                W8(Ram::NorSpr_YSpeed + x, 0xD0);
                Inc(Ram::NorSpr18_VaseDwellingCobrat_CurrentState + x);
                CODE_12A0B9(); // CODE_12CDCD
            } else {
                y = 0xFC; // CODE_12CD7E
                if (R8(Ram::Global_FrameCounter) & 0x20) y = 0x04;
                W8(Ram::NorSpr_YSpeed + x, y); // CODE_12CD88
                UpdateNormalSpritePosition_Y();
            }
            a = 0x61; // CODE_12CDD0
            CODE_12CDD2();
            return;
        }
        Inc(0x9F + x); // CODE_12CD90
        a = R8(Ram::NorSpr_YSpeed + x);
        if (!Neg(a)) {
            if (a == 0) W8(Ram::NorSprXX_Cobrat_WaitBeforeSpittingBullet + x, 0x10);
            a = R8(Ram::NorSpr_YSpeed + x); // CODE_12CD9D
            if (!Neg(a) && (R8(0x5B + x) & 0x04) != 0) {
                a = R8(Ram::Global_ScratchRAM0E);
                c = true;
                Sbc(0x6A);
                if (Cmp(a, 0x06), c) {
                    W8(Ram::NorSpr_CurrentStatus + x, static_cast<uint8_t>(Def::NorSprStatus02_Dead));
                    W8(Ram::NorSpr_YSpeed + x, 0xE0);
                    W8(0x0601, 0x40);
                }
            }
            // CODE_12CDBD: back down into the vase.
            a = R8(Ram::NorSprXX_Cobrat_InitialYPos + x);
            if (Cmp(a, R8(Ram::NorSpr_YPosLo + x)), !c) {
                W8(Ram::NorSpr_YPosLo + x, a);
                W8(Ram::NorSpr18_VaseDwellingCobrat_CurrentState + x, 0x00);
                W8(Ram::NorSpr18_VaseDwellingCobrat_WaitBeforeJumpingTimer + x, 0xA0);
            }
        }
        CODE_12A0B9(); // CODE_12CDCD
        a = 0x61; // CODE_12CDD0
        CODE_12CDD2();
    }
    // CODE_12CDD2: the Cobrat's properties (A), and while it is about to
    // spit, the open-mouth tile set ($60) -- the bullet itself on count 5.
    void CODE_12CDD2() {
        W8(Ram::NorSpr_PropertyBits0065 + x, a);
        a = R8(Ram::NorSprXX_Cobrat_WaitBeforeSpittingBullet + x);
        if (a == 0) {
            GenericSpriteGraphicsRt(); // CODE_12CDE5
            return;
        }
        if (Cmp(a, 0x05) == 0) SpawnBulletProjectile_LowPriority();
        a = 0x60; // CODE_12CDE0
        GenericSpriteGraphicsRt_Entry2();
    }

    // =====================================================================
    // The fireball ($20)
    // =====================================================================

    // SMB2U_NorSpr20_Fireball_Status01 ($12AACE): three frames, four
    // frames each; falls unless its gravity is off, and then bursts on a
    // wall.
    void Fireball_Status01() {
        HandleNormalSpriteLevelCollision();
        if (CODE_12BB1C()) return;
        if (R8(Ram::NorSpr20_Fireball_AnimationFrameCounter + x) == 0) {
            W8(Ram::NorSpr20_Fireball_AnimationFrameCounter + x, 0x04);
            Inc(Ram::NorSpr20_Fireball_AnimationFrame + x);
        }
        a = R8(Ram::NorSpr20_Fireball_AnimationFrame + x); // CODE_12AAE7
        if (Cmp(a, 0x03), c) W8(Ram::NorSpr20_Fireball_AnimationFrame + x, 0x00);
        // CODE_12AAF3
        W8(Ram::NorSpr_PropertyBits0065 + x, static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) & 0xEF));
        a = R8(Ram::NorSpr20_Fireball_AnimationFrame + x);
        Asl();
        W8(0x0712, a);
        y = R8(Ram::NorSpr_SpriteID + x);
        a = R8(kDATA_11993B + y);
        c = false;
        Adc(R8(0x0712));
        GenericSpriteGraphicsRt_Entry2();
        if (R8(Ram::NorSpr20_Fireball_DisableGravity + x) == 0) {
            CODE_12A0B1();
            return;
        }
        if (R8(0x5B + x) & 0x03) CODE_12B1FF(); // CODE_12AB13
        CODE_12B49D(); // CODE_12AB1C
    }

    // =====================================================================
    // The Bob-omb ($09)
    // =====================================================================

    // SMB2U_NorSpr09_BobOmb_InitRt ($12A01C): the fuse at $FF.
    void BobOmb_InitRt() {
        CODE_129F9D();
        W8(Ram::NorSpr09_BobOmb_WaitBeforeExplosionTimer + x, 0xFF);
    }

    // SMB2U_NorSpr09_BobOmb_Status01 ($12B4A3): a walker until its fuse
    // passes $3A; then it stops on the ground, flashes from $30 (every
    // other count) and explodes at 0 -- out of the player's hands.
    void BobOmb_Status01() {
        y = R8(Ram::NorSpr09_BobOmb_WaitBeforeExplosionTimer + x);
        if (Cmp(y, 0x3A), !c) {
            if (R8(0x5B + x) & 0x04) W8(Ram::NorSpr_XSpeed + x, 0x00);
            Dec(0x9F + x); // CODE_12B4B7
            a = y;
            if (a == 0) {
                if (R8(Ram::NorSpr_IsBeingCarriedFlag + x) != 0) {
                    W8(Ram::Player_CarryingSomethingFlag, y);
                    W8(Ram::NorSpr_IsBeingCarriedFlag + x, y);
                }
                CODE_12B126(); // CODE_12B4C4
                return;
            }
            if (Cmp(a, 0x30), !c) { // CODE_12B4C7
                Lsr();
                if (c) {
                    W8(Ram::NorSpr_FlashingTimer + x, R8(Ram::Global_FrameCounter));
                    W8(0x9F + x, 0x01);
                }
            }
        }
        Walker_CODE_12B4D7(); // CODE_12B4D7
    }

    // CODE_12B126 ($12B120): a bomb explodes -- the USA arm, with no
    // on-screen check.
    void CODE_12B126() {
        a = static_cast<uint8_t>(Def::NorSprStatus04_Explosion);
        W8(Ram::NorSpr_CurrentStatus + x, a);
        a = 0x20;
        W8(Ram::NorSprStatus04_Explosion_DespawnTimer + x, a);
        a = static_cast<uint8_t>(Def::Define_SMAS_Sound0063_CannonShoot);
        W8(Ram::Global_SoundCh3, a);
        a = 0x01;
        Lsr();
        W8(Ram::NorSpr_HasBeenTossedTimer + x, a);
    }

    // =====================================================================
    // Pidgit ($12) and the magic carpet ($41)
    // =====================================================================

    // SMB2U_NorSpr12_Pidgit_Status01 ($12C613): bobs above its carpet,
    // swooping at the player now and then (back up to Y $30); thrown, it
    // falls without the carpet.
    void Pidgit_Status01() {
        if (CODE_12BB1C()) return;
        Inc(0x9F + x);
        if (R8(Ram::NorSpr_HasBeenTossedTimer + x) != 0) {
            W8(Ram::NorSpr_PropertyBits0065 + x, static_cast<uint8_t>(R8(Ram::NorSpr_PropertyBits0065 + x) | 0x80));
            CODE_12C68E();
            CODE_12A0B1();
            return;
        }
        if (EndSpriteProcessingIfBeingCarried()) return; // CODE_12C629
        if (R8(Ram::NorSpr12_Pidgit_SwoopAttackFlag + x) != 0) {
            a = Dec(Ram::NorSpr_YSpeed + x);
            if (Neg(a)) {
                a = R8(Ram::NorSpr_YPosLo + x);
                if (Cmp(a, 0x30), !c) {
                    a = 0x00;
                    W8(Ram::NorSpr12_Pidgit_SwoopAttackFlag + x, a);
                    W8(Ram::NorSpr_XSpeed + x, a);
                    W8(Ram::NorSpr_YSpeed + x, a);
                    Dec(Ram::NorSpr12_Pidgit_WaitBeforeNextSwoopAttack + x);
                }
            }
        } else if (R8(Ram::NorSpr12_Pidgit_WaitBeforeNextSwoopAttack + x) == 0) { // CODE_12C647
            W8(Ram::NorSpr_YSpeed + x, 0x30);
            CheckPlayerPositionRelativeToSprite();
            a = R8(kDATA_119ABA + y);
            W8(Ram::NorSpr_XSpeed + x, a);
            Inc(Ram::NorSpr12_Pidgit_SwoopAttackFlag + x);
            CODE_12C68E();
            return;
        } else {
            // CODE_12C65C: the idle figure-eight.
            a = static_cast<uint8_t>(R8(Ram::NorSpr12_Pidgit_IdleYMovementDirection + x) & 0x01);
            y = a;
            a = R8(Ram::NorSpr_YSpeed + x);
            c = false;
            Adc(R8(kDATA_119AB2 + y));
            W8(Ram::NorSpr_YSpeed + x, a);
            if (Cmp(a, R8(kDATA_119AB4 + y)) == 0) Inc(Ram::NorSpr12_Pidgit_IdleYMovementDirection + x);
            a = static_cast<uint8_t>(R8(Ram::NorSpr12_Pidgit_IdleXMovementDirection + x) & 0x01); // CODE_12C672
            y = a;
            a = R8(Ram::NorSpr_XSpeed + x);
            c = false;
            Adc(R8(kDATA_119AB6 + y));
            W8(Ram::NorSpr_XSpeed + x, a);
            if (Cmp(a, R8(kDATA_119AB8 + y)) == 0) Inc(Ram::NorSpr12_Pidgit_IdleXMovementDirection + x);
        }
        UpdateNormalSpritePosition_Y(); // CODE_12C688
        UpdateNormalSpritePosition_X();
        CODE_12C68E();
    }

    // CODE_12C68E: Pidgit drawn, then (still flying, not thrown or held)
    // its carpet under it -- 8 pixels left and $0C down, properties $45
    // while it is drawn, $0D after.
    void CODE_12C68E() {
        CODE_12BDCF();
        a = R8(Ram::NorSpr_CurrentStatus + x);
        c = true;
        Sbc(static_cast<uint8_t>(Def::NorSprStatus01_Normal));
        a |= R8(Ram::NorSpr_HasBeenTossedTimer + x);
        a |= R8(Ram::NorSpr_IsBeingCarriedFlag + x);
        if (a != 0) return; // CODE_12C6E2
        CODE_14E483();
        W8(Ram::NorSpr_PropertyBits0065 + x, 0x45);
        const uint8_t savedLo = R8(Ram::NorSpr_XPosLo + x); // PHA
        a = savedLo;
        c = true;
        Sbc(0x08);
        W8(Ram::NorSpr_XPosLo + x, a);
        const uint8_t savedHi = R8(Ram::NorSpr_XPosHi + x); // PHA
        a = savedHi;
        Sbc(0x00);
        W8(Ram::NorSpr_XPosHi + x, a);
        CODE_12A700();
        W8(Ram::NorSpr_XPosHi + x, savedHi); // PLA
        W8(Ram::NorSpr_XPosLo + x, savedLo);
        a = R8(Ram::Level_SpriteTileYDispLo);
        c = false;
        Adc(0x0C);
        W8(Ram::Level_SpriteTileYDispLo, a);
        // REP #$20 / SBC #$0007 with the ADC's carry (no SEC).
        const uint16_t dispX = static_cast<uint16_t>((R8(Ram::Level_SpriteTileXDispHi) << 8) | R8(Ram::Level_SpriteTileXDispLo));
        const int moved = static_cast<int>(dispX) - 0x0007 - (c ? 0 : 1);
        c = moved >= 0;
        W8(Ram::Level_SpriteTileXDispLo, static_cast<uint8_t>(moved));
        W8(Ram::Level_SpriteTileXDispHi, static_cast<uint8_t>(moved >> 8));
        a = static_cast<uint8_t>(moved >> 8);
        b = static_cast<uint8_t>(moved);
        CODE_12C6E5();
        W8(Ram::NorSpr_PropertyBits0065 + x, 0x0D);
    }

    // SMB2U_NorSpr41_MagicCarpet_Status01 ($12C4F6): lasts DespawnTimer x4
    // frames (flickering in its last $20); stood on, it carries the player,
    // steered by the d-pad in both axes (not into walls, not above the top
    // of the screen); jumping off lets go.
    void MagicCarpet_Status01() {
        HandleNormalSpriteLevelCollision();
        a = static_cast<uint8_t>(R8(Ram::Global_FrameCounter) & 0x03);
        if (a == 0) {
            if (Dec(Ram::NorSpr41_MagicCarpet_DespawnTimer + x) == 0) {
                W8(Ram::Player_RidingMagicCarpetFlag, a);
                SubOffScreen_EraseSprite();
                return;
            }
        }
        // CODE_12C509
        if (R8(Ram::Player_RidingMagicCarpetFlag) != 0 && Neg(R8(Ram::Player_YSpeed))) {
            a = 0x00;
            W8(Ram::NorSpr_YSpeed + x, a);
            W8(Ram::Player_RidingMagicCarpetFlag, a);
            CODE_12C5C9();
            return;
        }
        a = static_cast<uint8_t>(R8(0x5B + x) & 0x20); // CODE_12C51C
        W8(Ram::Player_RidingMagicCarpetFlag, a);
        if (a != 0) {
            // CODE_12C528: the player rides it, facing its way.
            if (R8(Ram::NorSpr_XSpeed + x) != 0) {
                W8(Ram::Player_FacingDirection, static_cast<uint8_t>(R8(0x6F + x) & 0x01));
            }
            a = R8(Ram::NorSpr_YPosLo + x); // CODE_12C532
            c = true;
            Sbc(0x1A);
            W8(Ram::Player_YPosLo, a);
            a = R8(Ram::NorSpr_YPosHi + x);
            Sbc(0x00);
            W8(Ram::Player_YPosHi, a);
            a = R8(Ram::Player_XPosLo);
            c = true;
            Sbc(0x08);
            W8(Ram::NorSpr_XPosLo + x, a);
            a = R8(Ram::Player_XPosHi);
            Sbc(0x00);
            W8(Ram::NorSpr_XPosHi + x, a);
            // Left/right: toward DATA_119AA2's speed, or stopped by a wall.
            y = 0x01;
            if (!Neg(R8(Ram::NorSpr_XSpeed + x))) y = 0xFF;
            W8(Ram::NorSpr41_MagicCarpet_AccelerationTBL, y); // CODE_12C554
            a = static_cast<uint8_t>(R8(Ram::Global_ControllerHold1) & ((Joy::DPadL | Joy::DPadR) >> 8));
            y = a;
            a &= R8(0x5A);
            if (a != 0) {
                W8(Ram::NorSpr_XSpeed + x, 0x00); // CODE_12C572
            } else {
                a = R8(kDATA_119AA2 + y);
                if (Cmp(a, R8(Ram::NorSpr_XSpeed + x)) != 0) {
                    a = R8(Ram::NorSpr_XSpeed + x);
                    c = false;
                    Adc(R8(Ram::NorSpr41_MagicCarpet_AccelerationTBL + y));
                    W8(Ram::NorSpr_XSpeed + x, a);
                }
            }
            // CODE_12C576: up/down the same way; up is refused near the top.
            y = 0x01;
            if (!Neg(R8(Ram::NorSpr_YSpeed + x))) y = 0xFF;
            W8(Ram::NorSpr41_MagicCarpet_AccelerationTBL, y); // CODE_12C57E
            a = 0x20;
            Cmp(a, R8(Ram::Level_SpriteTileYDispLo));
            a = 0x00;
            Rol();
            Asl(); Asl(); Asl();
            a &= R8(Ram::Global_ControllerHold1);
            bool stop = a != 0;
            if (!stop) {
                a = R8(0x5B + x);
                Lsr(); Lsr();
                a &= 0x03;
                W8(Ram::Global_ScratchRAM00, a);
                a = R8(Ram::Global_ControllerHold1);
                Lsr(); Lsr();
                a &= static_cast<uint8_t>(((Joy::DPadU | Joy::DPadD) >> 8) >> 2);
                y = a;
                a &= R8(Ram::Global_ScratchRAM00);
                stop = a != 0;
            }
            if (stop) {
                a = 0x00; // CODE_12C5A3
                W8(Ram::NorSpr_YSpeed + x, a);
            } else {
                a = R8(kDATA_119AA2 + y); // CODE_12C5A7
                if (Cmp(a, R8(Ram::NorSpr_YSpeed + x)) != 0) {
                    a = R8(Ram::NorSpr_YSpeed + x);
                    c = false;
                    Adc(R8(Ram::NorSpr41_MagicCarpet_AccelerationTBL + y));
                    W8(Ram::NorSpr_YSpeed + x, a); // CODE_12C5B4
                }
            }
        }
        // CODE_12C5B6
        UpdateNormalSpritePosition_X();
        UpdateNormalSpritePosition_Y();
        a = R8(Ram::NorSpr41_MagicCarpet_DespawnTimer + x);
        if (!((Cmp(a, 0x20), c)) && (R8(Ram::Global_FrameCounter) & 0x02) == 0) return;
        CODE_12C5C9();
    }
    // CODE_12C5C9: drawn from the current OAM index.
    void CODE_12C5C9() {
        W8(0x02F8, R8(Ram::Level_OAMBufferIndexLo));
        W8(0x02F9, R8(Ram::Level_OAMBufferIndexHi));
        CODE_12C6E5();
    }

    // CODE_12C6E5 ($12C6E5): the carpet's two OAM pairs (bank $15's
    // CODE_15D21F), then their X bit 8: on a horizontal level from the four
    // tiles' 16-bit X ($04-$0B), on a vertical one by moving any tile past
    // X $F8 into a fresh OAM entry (CODE_12C7B8).
    void CODE_12C6E5() {
        if (CODE_15D21F()) return; // BCS CODE_12C6E2
        uint16_t y16 = static_cast<uint16_t>(R16(0x070D) >> 2); // TYA / LSR / LSR (Y = $070D)
        W8(OAMTileSizeBuffer::Slot(0) + y16, 0x00);
        W8(OAMTileSizeBuffer::Slot(1) + y16, 0x00);
        W16(0x0712, y16);
        y16 = R16(0x070B);
        W8(Ram::Global_ScratchRAM0E, R8(Ram::Level_SpriteTileXDispLo));
        W8(Ram::Global_ScratchRAM0F, R8(Ram::Level_SpriteTileXDispHi));
        y16 = static_cast<uint16_t>(y16 >> 2);
        x = R8(Ram::NorSpr_CurrentSlotID);
        W16(0x0716, static_cast<uint16_t>(R8(Ram::Level_XOffscreenSpriteFlags)));
        a = static_cast<uint8_t>(R8(Ram::NorSpr_DisableHorizontalMovement + x) & 0x02);
        Lsr();
        if (R16(0x0716) != 0) a = 0x00;
        W8(0x0714, a); // CODE_12C72E
        W8(0x0715, 0x00);
        const uint16_t left = static_cast<uint16_t>(R16(Ram::Global_ScratchRAM0E) + R16(0x0714) + (c ? 1 : 0));
        W16(Ram::Global_ScratchRAM04, left);
        W16(Ram::Global_ScratchRAM06, static_cast<uint16_t>(left + 0x0008));
        W16(Ram::Global_ScratchRAM08, static_cast<uint16_t>(left + 0x0010));
        W16(Ram::Global_ScratchRAM0A, static_cast<uint16_t>(left + 0x0018));
        W8(OAMTileSizeBuffer::Slot(0) + y16, 0x00);
        W8(OAMTileSizeBuffer::Slot(1) + y16, 0x00);
        if (R8(Ram::Level_IsHorizontalLevelFlag) != 0) {
            if (R8(Ram::Global_ScratchRAM05) != 0) W8(OAMTileSizeBuffer::Slot(0) + y16, 0x01);
            if (R8(Ram::Global_ScratchRAM07) != 0) W8(OAMTileSizeBuffer::Slot(1) + y16, 0x01); // CODE_12C76C
            y16 = R16(0x0712); // CODE_12C774
            if (R8(Ram::Global_ScratchRAM09) != 0) W8(OAMTileSizeBuffer::Slot(0) + y16, 0x01);
            if (R8(Ram::Global_ScratchRAM0B) != 0) W8(OAMTileSizeBuffer::Slot(1) + y16, 0x01); // CODE_12C77F
        } else {
            CODE_12C7B8(R16(0x070B)); // CODE_12C789
            CODE_12C7B8(R16(0x070D));
            CODE_12C7B8(static_cast<uint16_t>(R16(0x070B) + 0x0004));
            CODE_12C7B8(static_cast<uint16_t>(R16(0x070D) + 0x0004));
        }
        x = R8(Ram::NorSpr_CurrentSlotID); // CODE_12C7B3
        y = static_cast<uint8_t>(y16);
    }
    // CODE_12C7B8: an OAM entry at X $F8 or more is copied into a fresh
    // entry ($02F8, CODE_14E483), the original marked X bit 8 (the left
    // side of the screen) and the copy not.
    void CODE_12C7B8(uint16_t x16) {
        a = R8(OAMBuffer::XDisp(0) + x16);
        if (Cmp(a, 0xF8), !c) return;
        CODE_14E483();
        const uint16_t y16 = R16(0x02F8);
        W8(OAMBuffer::XDisp(0) + y16, R8(OAMBuffer::XDisp(0) + x16));
        W8(OAMBuffer::YDisp(0) + y16, R8(OAMBuffer::YDisp(0) + x16));
        W8(OAMBuffer::Tile(0) + y16, R8(OAMBuffer::Tile(0) + x16));
        W8(OAMBuffer::Prop(0) + y16, R8(OAMBuffer::Prop(0) + x16));
        W8(OAMTileSizeBuffer::Slot(0) + (x16 >> 2), 0x01);
        W8(OAMTileSizeBuffer::Slot(0) + (y16 >> 2), 0x00);
        a = 0x00;
    }

    // CODE_15D21F ($15D21F): the carpet's four tiles as two OAM pairs --
    // unless it is well off screen (true: nothing drawn) -- animated every
    // 4 frames (DATA_15D1FB/DATA_15D1FD; frames 4-7 flipped), its facing
    // ($6F) from DATA_119AA6. Leaves Y = $070D, the second pair.
    bool CODE_15D21F() {
        if (R8(Ram::Level_IsHorizontalLevelFlag) == 0) W8(Ram::Level_SpriteTileXDispHi, 0x00);
        const uint16_t dispX = static_cast<uint16_t>((R8(Ram::Level_SpriteTileXDispHi) << 8) | R8(Ram::Level_SpriteTileXDispLo));
        a = static_cast<uint8_t>(dispX);
        b = static_cast<uint8_t>(dispX >> 8);
        // The USA arm: drawn from X -$80 to $17F.
        if (dispX >= 0x0180 && dispX < 0xFF80) {
            c = true; // CODE_15D21B
            return true;
        }
        W16(0x070B, R16(0x02F8)); // CODE_15D239 (16-bit STA)
        a = static_cast<uint8_t>((R8(Ram::Global_FrameCounter) >> 2) & 0x07);
        y = R8(Ram::NorSpr_XSpeed + x); // (the USA arm's LDY/BMI, a no-op)
        x = a;
        Asl(); Asl();
        W8(Ram::Global_ScratchRAM0E, a);
        W8(Ram::Global_ScratchRAM0F, 0x00);
        a = R8(kDATA_119AA6 + x);
        x = R8(Ram::NorSpr_CurrentSlotID);
        W8(0x6F + x, a);
        a = static_cast<uint8_t>(R8(Ram::NorSpr_DisableHorizontalMovement + x) & 0x02);
        Lsr();
        x = R8(Ram::Level_XOffscreenSpriteFlags);
        if (x != 0) a = 0x00;
        Adc(R8(Ram::Level_SpriteTileXDispLo)); // CODE_15D265
        W8(0x0713, a);
        a = R8(Ram::Level_SpriteTileYDispLo);
        x = R8(Ram::Level_YOffscreenSpriteFlag);
        if (x != 0) a = 0xF0;
        uint16_t y16 = R16(0x070B); // CODE_15D274
        W8(OAMBuffer::YDisp(0) + y16, a);
        W8(OAMBuffer::YDisp(1) + y16, a);
        W8(0x0712, a);
        a = R8(0x0713);
        W8(OAMBuffer::XDisp(0) + y16, a);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::XDisp(1) + y16, a);
        W8(0x0713, a);
        const uint16_t frame = R16(Ram::Global_ScratchRAM0E);
        W8(OAMBuffer::Tile(0) + y16, R8(kDATA_15D1FB + frame));
        W8(OAMBuffer::Tile(1) + y16, R8(kDATA_15D1FB + 1 + frame));
        a = frame >= 0x0010 ? 0x40 : 0x00;
        a |= 0x2D; // CODE_15D2AC
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        W8(0x0714, a);
        CODE_14E483();
        y16 = R16(0x02F8);
        W16(0x070D, y16);
        a = R8(0x0712);
        W8(OAMBuffer::YDisp(0) + y16, a);
        W8(OAMBuffer::YDisp(1) + y16, a);
        a = R8(0x0713);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::XDisp(0) + y16, a);
        c = false;
        Adc(0x08);
        W8(OAMBuffer::XDisp(1) + y16, a);
        W8(OAMBuffer::Tile(0) + y16, R8(kDATA_15D1FD + frame));
        W8(OAMBuffer::Tile(1) + y16, R8(kDATA_15D1FD + 1 + frame));
        a = R8(0x0714);
        W8(OAMBuffer::Prop(0) + y16, a);
        W8(OAMBuffer::Prop(1) + y16, a);
        x = static_cast<uint8_t>(frame);
        y = static_cast<uint8_t>(y16);
        c = false;
        return false;
    }
