"""An independent model of CODE_04EE26 (SMB1's per-world Toad scene).

Written straight from SMB1/Routine_Macros_SMB1.asm's $04EE26-$04FD28 and
from the ROM's own bytes, *not* from Source/Games/SMB1/CutsceneToad.cpp --
the point is to be a second transcription, so a disagreement with the port
means one of the two read the cartridge wrong.

Usage:

    py -3.13 Tools/Smb1PlayerProbe/toad_model.py --world N [--frames N]

prints the same trace layout as `Smb1PlayerProbe --toad --world N`, so the
two can just be diffed.
"""

import argparse
import sys

ROM_PATH = r"rom\Super Mario All-Stars (USA).sfc"

# --- addresses (RAM_Map_SMB1.asm) ---
FRAME_COUNTER = 0x0009
NORSPR_XPOSHI = 0x0079
NORSPR_YSPEED = 0x00A1
NORSPR_YPOSHI = 0x00BC
NORSPR_XPOSLO = 0x021A
NORSPR_YPOSLO = 0x0238
NORSPR_SUBYPOS = 0x041D
NORSPR_SUBYSPEED = 0x043D
PLAYER_SUBYPOS = 0x041C
CURRENT_SIZE = 0x0754
CURRENT_WORLD = 0x075F
RANDOM_BYTE1 = 0x07B7
SOUND_CH1 = 0x1600
SOUND_CH2 = 0x1601

SOUND_ECHO_SPIN_JUMP_KILL = 0x08
SOUND_FLY_WITH_CAPE = 0x09
SOUND_SWIM = 0x0E
SOUND_HURT_WHILE_FLYING = 0x0F
SOUND_YOSHI_SPIT = 0x20
SOUND_SMB2U_PICKUP_ITEM = 0x2B
SOUND_JUMP = 0x01


def snes_to_file(address):
    return (address >> 16) * 0x8000 + ((address & 0xFFFF) - 0x8000)


def load_tables():
    with open(ROM_PATH, "rb") as handle:
        rom = handle.read()

    def at(address, count):
        base = snes_to_file(address)
        return list(rom[base:base + count])

    def words(address, count):
        raw = at(address, count * 2)
        return [raw[i * 2] | (raw[i * 2 + 1] << 8) for i in range(count)]

    return {
        "DATA_04EE45": words(0x04EE45, 13),
        "DATA_04EE5F": at(0x04EE5F, 2),
        "DATA_04F37A": words(0x04F37A, 7),
        "DATA_04F388": at(0x04F388, 7),
        "DATA_04F38F": at(0x04F38F, 18),
        "DATA_04F582": at(0x04F582, 4),
        "DATA_04F5DA": at(0x04F5DA, 16),
        "DATA_04F5EA": at(0x04F5EA, 16),
        "DATA_04F9B5": at(0x04F9B5, 32),
        "DATA_04FA4B": at(0x04FA4B, 24),
        "DATA_04FA63": at(0x04FA63, 24),
        "DATA_04FAA7": words(0x04FAA7, 4),
        "DATA_04FBE4": words(0x04FBE4, 13),
    }


class Machine:
    """WRAM $0000-$1FFF, plus the handful of 65816 idioms this needs."""

    def __init__(self, tables):
        self.t = tables
        self.m = bytearray(0x2000)

    # ---- memory ----
    def r(self, a):
        return self.m[a]

    def w(self, a, v):
        self.m[a] = v & 0xFF

    def inc(self, a):
        self.m[a] = (self.m[a] + 1) & 0xFF

    def dec(self, a):
        self.m[a] = (self.m[a] - 1) & 0xFF

    # SMB1_OAMBuffer[$40+n].<field>,y  and  SMB1_OAMTileSizeBuffer[...]
    @staticmethod
    def oam(n, field, band=0):
        return 0x0800 + 0x100 + n * 4 + field + band

    @staticmethod
    def osz(n, band=0):
        return 0x0C00 + 0x100 + n * 4 + band

    # ---- CODE_03C193, entered from CODE_03C18F ----
    def update_y_speed(self, x, a_in, d00, d01, d02):
        m = self.m
        total = m[0x041C + x] + m[0x043C + x]
        m[0x041C + x] = total & 0xFF
        carry = 1 if total > 0xFF else 0
        y_speed = m[0x00A0 + x]
        sign = 0xFF if y_speed & 0x80 else 0x00
        total = y_speed + m[0x0237 + x] + carry
        m[0x0237 + x] = total & 0xFF
        carry = 1 if total > 0xFF else 0
        total = m[0x00BB + x] + sign + carry
        m[0x00BB + x] = total & 0xFF

        total = m[0x043C + x] + d00
        m[0x043C + x] = total & 0xFF
        carry = 1 if total > 0xFF else 0
        total = m[0x00A0 + x] + carry
        m[0x00A0 + x] = total & 0xFF
        if not ((m[0x00A0 + x] - d02) & 0x80):          # CMP $02 / BMI
            if m[0x043C + x] >= 0x80:                   # CMP #$80 / BCC
                m[0x00A0 + x] = d02
                m[0x043C + x] = 0x00
        if a_in == 0:                                   # PLA / BEQ
            return
        limit = ((d02 ^ 0xFF) + 1) & 0xFF
        total = m[0x043C + x] - d01
        m[0x043C + x] = total & 0xFF
        borrow = 0 if total < 0 else 1
        total = m[0x00A0 + x] - (1 - borrow)
        m[0x00A0 + x] = total & 0xFF
        if (m[0x00A0 + x] - limit) & 0x80:               # CMP $07 / BPL
            if m[0x043C + x] < 0x80:                     # CMP #$80 / BCS
                m[0x00A0 + x] = limit
                m[0x043C + x] = 0xFF

    # The gravity call every scene but world 6 makes.
    def fall(self):
        self.w(0x0000, 0x20)
        self.w(0x0002, 0x04)
        self.update_y_speed(1, 0x00, self.r(0x0000), self.r(0x0001), self.r(0x0002))

    # ================= CODE_04EE26 =================
    def run(self):
        world = self.r(CURRENT_WORLD)
        if self.r(0x0B9C) == 0:
            self.code_04FBA4()
        target = self.t["DATA_04EE45"][world]
        {
            0xEE61: self.code_04EE61,
            0xEEE4: self.code_04EEE4,
            0xEF85: self.code_04EF85,
            0xF15A: self.code_04F15A,
            0xF3A1: self.code_04F3A1,
            0xF5FA: self.code_04F5FA,
            0xF896: self.code_04F896,
        }[target]()

    # ---- CODE_04FBA4: one-time setup ----
    def code_04FBA4(self):
        self.w(SOUND_CH1, SOUND_HURT_WHILE_FLYING)
        a = ((self.r(CURRENT_SIZE) ^ 0x01) << 4) & 0xFF
        self.w(0x03CE, (a + 0xE0 + 0x08) & 0xFF)
        for address in range(0x0B9C, 0x0BBF):
            self.w(address, 0x00)
        self.inc(0x0B9C)
        self.dec(0x0BA6)
        target = self.t["DATA_04FBE4"][self.r(CURRENT_WORLD)]
        {
            0xFBFE: self.code_04FBFE,
            0xFC26: self.code_04FC26,
            0xFC4E: self.code_04FC4E,
            0xFC7C: self.code_04FC7C,
            0xFCAE: self.code_04FCAE,
            0xFCD4: self.code_04FCD4,
            0xFCEE: self.code_04FCEE,
        }[target]()

    def code_04FBFE(self):
        self.w(NORSPR_XPOSLO, self.r(NORSPR_XPOSLO) - 0x04)
        self.w(0x03AE, self.r(0x03AE) - 0x04)
        self.w(0x0F7D, 0x08)
        self.w(SOUND_CH2, SOUND_JUMP)
        self.w(NORSPR_YSPEED, 0xFE)
        self.w(NORSPR_SUBYSPEED, 0x00)
        self.w(NORSPR_SUBYPOS, 0x00)

    def code_04FC26(self):
        self.w(NORSPR_XPOSLO, self.r(NORSPR_XPOSLO) - 0x0C)
        self.w(0x03AE, self.r(0x03AE) - 0x0C)
        self.w(0x0F7D, 0x08)
        self.w(SOUND_CH2, SOUND_JUMP)
        self.w(NORSPR_YSPEED, 0xFE)
        self.w(NORSPR_SUBYSPEED, 0x00)
        self.w(NORSPR_SUBYPOS, 0x00)

    def code_04FC4E(self):
        self.w(NORSPR_XPOSLO, self.r(NORSPR_XPOSLO) - 0x04)
        self.w(0x03AE, self.r(0x03AE) - 0x04)
        self.w(0x0F7D, 0x08)
        self.w(0x021D, 0x00)
        self.w(SOUND_CH2, SOUND_JUMP)
        self.w(NORSPR_YSPEED, 0xFE)
        self.w(NORSPR_SUBYSPEED, 0x00)
        self.w(NORSPR_SUBYPOS, 0x00)
        self.w(0x0BA0, 0x00)

    def code_04FC7C(self):
        self.w(NORSPR_XPOSLO, self.r(NORSPR_XPOSLO) - 0x04)
        a = (self.r(0x03AE) - 0x04) & 0xFF
        self.w(0x03AE, a)
        for address in (0x0BB0, 0x0BB1, 0x0BB2, 0x0BB3):
            self.w(address, a)
        self.w(SOUND_CH2, SOUND_JUMP)
        self.w(NORSPR_YSPEED, 0xFE)
        self.w(NORSPR_SUBYSPEED, 0x00)
        self.w(NORSPR_SUBYPOS, 0x00)
        self.w(0x0E67, 0x00)

    def code_04FCAE(self):
        self.w(NORSPR_XPOSLO, self.r(NORSPR_XPOSLO) - 0x0C)
        self.w(NORSPR_YPOSLO, self.r(NORSPR_YPOSLO) - 0x0C)
        self.w(SOUND_CH2, SOUND_JUMP)
        self.w(0x0B9E, 0xFE)
        self.w(NORSPR_YSPEED, 0xFE)
        self.w(NORSPR_SUBYSPEED, 0x00)
        self.w(NORSPR_SUBYPOS, 0x00)

    def code_04FCD4(self):
        self.w(NORSPR_XPOSLO, self.r(NORSPR_XPOSLO) - 0x0C)
        self.w(SOUND_CH2, SOUND_JUMP)
        self.w(NORSPR_YSPEED, 0xFD)
        self.w(NORSPR_SUBYSPEED, 0x00)
        self.w(NORSPR_SUBYPOS, 0x00)

    def code_04FCEE(self):
        self.w(SOUND_CH1, 0x00)
        self.w(NORSPR_YSPEED, 0xFE)
        self.w(NORSPR_SUBYSPEED, 0x00)
        self.w(NORSPR_SUBYPOS, 0x00)

    # ---- CODE_04FD66 / CODE_04FD29 / CODE_04F9D5 / CODE_04F9FC ----
    def code_04FD66(self):
        if self.r(0x0BA4) != 0:
            return
        self.w(SOUND_CH2, SOUND_JUMP)
        self.w(0x0BA4, SOUND_JUMP)

    def code_04FD29(self):
        a = self.r(0x03CE)
        if a < 0xD0:
            return
        if (a & 0x08) == 0:
            return
        self.w(0x03CE, self.r(0x03CE) - 0x08)
        self.w(0x0BA6, 0x30)

    def code_04F9D5(self):
        a = self.r(0x0BA6)
        if a != 0:
            if a & 0x80:
                return
            self.dec(0x0BA6)
            return
        if self.r(0x0BA7) != 0:
            return
        self.inc(0x0BA7)
        self.w(0x03CE, 0xB8)
        if self.r(CURRENT_SIZE) != 0:
            return
        self.w(0x03CE, 0xC8)

    def code_04F9FC(self, a, y):
        x = (a * 3) & 0xFF
        value = self.r(0x0000)
        self.w(self.oam(0, 0, y), value)
        self.w(self.oam(2, 0, y), value)
        self.w(self.oam(1, 0, y), value + 0x08)
        value = self.r(0x0001)
        self.w(self.oam(0, 1, y), value)
        self.w(self.oam(1, 1, y), value)
        self.w(self.oam(2, 1, y), value + 0x08)
        for i in range(3):
            self.w(self.oam(i, 2, y), self.t["DATA_04FA4B"][x + i])
            self.w(self.oam(i, 3, y), self.t["DATA_04FA63"][x + i])
        self.w(self.osz(2, y), 0x02)

    # ---- CODE_04FA7B: the bag ----
    def code_04FA7B(self):
        self.dec(0x0F7D)
        if not (self.r(0x0F7D) & 0x80):
            pass
        else:
            self.inc(0x0F7F)
            self.w(0x0F7D, 0x07)
        a = self.r(0x0F7F)
        if a >= 0x03:
            a = 0x03
            self.w(0x0F7F, 0x03)
        target = self.t["DATA_04FAA7"][a]
        {
            0xFAAF: self.code_04FAAF,
            0xFB18: self.code_04FB18,
            0xFB5E: self.code_04FB5E,
            0xFB77: self.code_04FB77,
        }[target]()

    def code_04FAAF(self):
        self.w(self.oam(0x16, 0), 0x94)
        self.w(self.oam(0x16, 1), 0xBB)
        self.w(self.oam(0x16, 2), 0xC0)
        self.w(self.oam(0x16, 3), 0x2D)
        self.w(self.osz(0x16), 0x02)
        self.w(self.oam(0x18, 0), 0x88)
        self.w(self.oam(0x1C, 0), 0x88)
        self.w(self.oam(0x19, 0), 0x90)
        self.w(self.oam(0x1D, 0), 0x90)
        self.w(self.oam(0x1C, 1), 0xC0)
        self.w(self.oam(0x1D, 1), 0xC0)
        self.w(self.oam(0x1C, 2), 0x9C)
        self.w(self.oam(0x1D, 2), 0x9D)
        self.w(self.oam(0x18, 1), 0xB8)
        self.w(self.oam(0x19, 1), 0xB8)
        self.w(self.oam(0x18, 2), 0x8C)
        self.w(self.oam(0x19, 2), 0x8D)
        for n in (0x1C, 0x1D, 0x18, 0x19):
            self.w(self.oam(n, 3), 0x2D)
        for n in (0x1C, 0x1D, 0x18, 0x19):
            self.w(self.osz(n), 0x02)

    def code_04FB18(self):
        self.w(self.oam(0x16, 0), 0x9A)
        self.w(self.oam(0x16, 1), 0xBE)
        self.w(self.oam(0x16, 2), 0xC2)
        self.w(self.oam(0x16, 3), 0x2D)
        self.w(self.osz(0x16), 0x02)
        self.w(self.oam(0x1C, 0), 0x88)
        self.w(self.oam(0x1D, 0), 0x90)
        self.w(self.oam(0x1C, 1), 0xC0)
        self.w(self.oam(0x1D, 1), 0xC0)
        self.w(self.oam(0x1C, 2), 0x99)
        self.w(self.oam(0x1D, 2), 0x9A)
        self.w(self.oam(0x1C, 3), 0x2D)
        self.w(self.oam(0x1D, 3), 0x2D)
        self.w(self.osz(0x1C), 0x02)
        self.w(self.osz(0x1D), 0x02)

    def code_04FB5E(self):
        self.w(self.oam(0x16, 0), 0x9C)
        self.w(self.oam(0x16, 1), 0xC1)
        self.w(self.oam(0x16, 2), 0xC4)
        self.w(self.oam(0x16, 3), 0x2D)
        self.w(self.osz(0x16), 0x02)
        self.code_04FB77()

    def code_04FB77(self):
        self.w(self.oam(0x1C, 0), 0x88)
        self.w(self.oam(0x1D, 0), 0x90)
        self.w(self.oam(0x1C, 1), 0xC0)
        self.w(self.oam(0x1D, 1), 0xC0)
        self.w(self.oam(0x1C, 2), 0xC6)
        self.w(self.oam(0x1D, 2), 0xC7)
        self.w(self.oam(0x1C, 3), 0x2D)
        self.w(self.oam(0x1D, 3), 0x2D)
        self.w(self.osz(0x1C), 0x02)
        self.w(self.osz(0x1D), 0x02)

    # ================= world 1 =================
    def code_04EE61(self):
        self.code_04FA7B()
        if self.r(0x0F7F) == 0:
            self.code_04F9D5()
            return
        if self.r(0x0F7F) == 0x03 and self.r(0x0B9F) == 0:
            self.code_04FD66()
            self.fall()
            a = self.r(NORSPR_YPOSLO)
            if a < 0xB0:
                self.w(0x0B9D, 0x01)
                a = self.r(NORSPR_YPOSLO)
            if a >= 0xB8:
                self.w(NORSPR_YPOSLO, 0xB8)
                self.w(NORSPR_YSPEED, 0xFE)
                self.w(NORSPR_SUBYSPEED, 0x00)
                self.w(NORSPR_SUBYPOS, 0x00)
                self.w(0x0B9E, 0x00)
                self.w(0x0B9F, 0x18)
                self.w(0x0BA4, 0x00)
                self.code_04FD29()
        if self.r(0x0B9F) == 0:
            self.w(0x0B9E, 0x01)
        else:
            self.dec(0x0B9F)
        self.w(0x0000, self.r(0x03AE))
        self.w(0x0001, self.r(NORSPR_YPOSLO))
        y = self.t["DATA_04EE5F"][self.r(0x0B9D)]
        self.code_04F9FC(self.r(0x0B9E), y)
        self.code_04F9D5()

    # ================= world 2 =================
    def code_04EEE4(self):
        self.code_04FA7B()
        if self.r(0x0F7F) == 0:
            self.code_04F9D5()
            return
        draw = False
        if self.r(0x0F7F) != 0x03:
            draw = True
        else:
            if self.r(0x0B9F) != 0:
                self.dec(0x0B9F)
                draw = True
            elif self.r(0x0B9C) == 0x02:
                self.w(0x0B9E, 0x02)
                draw = True
        if not draw:
            self.code_04FD66()
            self.w(0x0B9E, 0x01)
            self.fall()
            a = self.r(NORSPR_YPOSLO)
            if a < 0xB0:
                self.w(0x0B9D, 0x01)
                a = self.r(NORSPR_YPOSLO)
            if a >= 0xB8:
                self.w(NORSPR_YPOSLO, 0xB8)
                self.w(NORSPR_YSPEED, 0x00)
                self.w(NORSPR_SUBYSPEED, 0x00)
                self.w(NORSPR_SUBYPOS, 0x00)
                self.w(0x0B9F, 0x28)
                self.w(0x0B9C, 0x02)
                self.w(0x0B9E, 0x00)
                self.dec(0x0B9F)
        self.w(0x0000, self.r(0x03AE))
        self.w(0x0001, self.r(NORSPR_YPOSLO))
        y = self.t["DATA_04EE5F"][self.r(0x0B9D)]
        self.code_04F9FC(self.r(0x0B9E), y)
        y = (y + 0x10) & 0xFF
        self.w(0x0000, self.r(0x03AE) + 0x10)
        a = self.r(0x0B9E)
        if a == 0x02:
            self.code_04FD29()
            a = 0x03
        self.code_04F9FC(a, y)
        self.code_04F9D5()

    # ================= world 3 =================
    def code_04EF85(self):
        self.code_04FA7B()
        if self.r(0x0F7F) == 0:
            self.code_04F9D5()
            return
        if self.r(0x0F7F) != 0x03:
            self.code_04F017()
            self.code_04F9D5()
            return
        a = self.r(0x0BA0)
        if a < 0x28:
            self.inc(0x0BA0)
            self.code_04F017()
            self.code_04F9D5()
            return
        if a < 0x50:
            y = 0xA0
            if a < 0x2C:
                self.code_04F124(y)
            elif a < 0x30:
                self.code_04F0ED(y)
            else:
                self.code_04F091(y)
            self.inc(0x0BA0)
            self.code_04F017()
            self.code_04F9D5()
            return
        if a < 0x58:
            self.code_04F031()
            self.code_04F9D5()
            return
        self.code_04FD66()
        self.fall()
        self.w(0x0B9E, 0x01)
        a = self.r(NORSPR_YPOSLO)
        if a < 0xB0:
            self.w(0x0B9D, 0x01)
        elif a >= 0xB8:
            self.w(NORSPR_YSPEED, 0x00)
            self.w(NORSPR_SUBYSPEED, 0x00)
            self.w(NORSPR_SUBYPOS, 0x00)
            self.w(NORSPR_YPOSLO, 0xB8)
            self.w(0x0B9E, 0x00)
            self.w(0x0B9F, 0x01)
            self.code_04FD29()
        if self.r(0x0B9F) == 0 and (self.r(FRAME_COUNTER) & 0x01) == 0:
            self.inc(0x021D)
        self.code_04F031()
        self.code_04F9D5()

    def code_04F017(self):
        self.w(0x0000, self.r(0x03AE))
        self.w(0x0001, self.r(NORSPR_YPOSLO))
        y = self.t["DATA_04EE5F"][self.r(0x0B9D)]
        self.code_04F9FC(self.r(0x0B9E), y)

    def code_04F031(self):
        self.w(0x0000, self.r(0x03AE))
        self.w(0x0001, self.r(NORSPR_YPOSLO))
        y = self.t["DATA_04EE5F"][self.r(0x0B9D)]
        self.code_04F9FC(self.r(0x0B9E), y)
        y = (y + 0x10) & 0xFF
        self.w(0x0000, self.r(0x03AE) - self.r(0x021D) - 0x07)
        a = (self.r(0x0B9F) - 1) & 0xFF
        if a != 0:
            a = (0x04 + self.r(0x0B9E)) & 0xFF
        self.code_04F9FC(a, y)
        y = (y + 0x10) & 0xFF
        self.w(0x0000, self.r(0x03AE) + self.r(0x021D) + 0x07)
        a = (self.r(0x0B9F) - 1) & 0xFF
        if a != 0:
            a = (0x06 + self.r(0x0B9E)) & 0xFF
        self.code_04F9FC(a, y)
        if not (self.r(0x0BA0) & 0x80):
            self.inc(0x0BA0)

    def code_04F091(self, y):
        a = (self.r(NORSPR_YPOSLO) + 1) & 0xFF
        self.w(self.oam(1, 1, y), a)
        self.w(self.oam(3, 1, y), a)
        a = (a + 0x07) & 0xFF
        self.w(self.oam(0, 1, y), a)
        self.w(self.oam(2, 1, y), a)
        a = (self.r(0x03AE) - 0x0D) & 0xFF
        self.w(self.oam(1, 0, y), a)
        self.w(self.oam(0, 0, y), a - 1)
        a = (self.r(0x03AE) + 0x0D) & 0xFF
        self.w(self.oam(3, 0, y), a)
        self.w(self.oam(2, 0, y), a + 1)
        self.w(self.oam(1, 2, y), 0xE0)
        self.w(self.oam(3, 2, y), 0xE0)
        self.w(self.oam(0, 2, y), 0xCE)
        self.w(self.oam(2, 2, y), 0xCE)
        self.w(self.oam(2, 3, y), 0x2D)
        self.w(self.oam(3, 3, y), 0x2D)
        self.w(self.oam(0, 3, y), 0x6D)
        self.w(self.oam(1, 3, y), 0x6D)
        for n in range(4):
            self.w(self.osz(n, y), 0x02)

    def code_04F0ED(self, y):
        self.w(self.oam(0, 0, y), self.r(0x03AE) - 0x09)
        self.w(self.oam(1, 0, y), self.r(0x03AE) + 0x09)
        a = (self.r(NORSPR_YPOSLO) + 1) & 0xFF
        self.w(self.oam(0, 1, y), a)
        self.w(self.oam(1, 1, y), a)
        self.w(self.oam(0, 2, y), 0xE0)
        self.w(self.oam(1, 2, y), 0xE0)
        self.w(self.oam(0, 3, y), 0x6D)
        self.w(self.oam(1, 3, y), 0x2D)
        self.w(self.osz(0, y), 0x02)
        self.w(self.osz(1, y), 0x02)

    def code_04F124(self, y):
        self.w(self.oam(0, 0, y), self.r(0x03AE) - 0x05)
        self.w(self.oam(1, 0, y), self.r(0x03AE) + 0x05)
        a = self.r(NORSPR_YPOSLO)
        self.w(self.oam(0, 1, y), a)
        self.w(self.oam(1, 1, y), a)
        self.w(self.oam(0, 2, y), 0xE0)
        self.w(self.oam(1, 2, y), 0xE0)
        self.w(self.oam(0, 3, y), 0x6D)
        self.w(self.oam(1, 3, y), 0x2D)
        self.w(self.osz(0, y), 0x02)
        self.w(self.osz(1, y), 0x02)

    # ================= world 4 =================
    def code_04F15A(self):
        self.code_04FA7B()
        if self.r(0x0F7F) == 0:
            self.code_04F9D5()
            return
        self.inc(0x0B9F)
        if self.r(0x0B9F) >= 0xC0:
            self.w(0x0B9F, 0xC0)
            self.w(0x0B9C, 0x02)
            for address in (0x0BB8, 0x0BB9, 0x0BBA, 0x0BBB):
                self.w(address, 0x01)
        self.w(0x0E67, 0x00)
        if self.r(0x0BB4) == 0:
            if self.r(0x0B9C) == 0x02:
                self.code_04F1D7()
            else:
                self.code_04F2AB()
            self.code_04F9D5()
            return
        if self.r(0x0BA1) != 0:
            self.dec(0x0BA1)
            a = 0x00
        else:
            self.code_04FD29()
            a = 0x02
        self.w(0x0B9E, a)
        y = 0x00
        for x in (3, 2, 1, 0):
            self.w(0x0000, self.r(0x0BB0 + x))
            self.w(0x0001, 0xB8)
            self.code_04F9FC(self.r(0x0B9E), y)
            y = (y + 0x10) & 0xFF
            self.w(0x0E67, y)
        self.code_04F9D5()

    def code_04F1D7(self):
        self.code_04FD66()
        self.fall()
        if self.r(NORSPR_YPOSLO) < 0xB0:
            self.w(0x0B9D, 0x01)
        y = self.t["DATA_04EE5F"][self.r(0x0B9D)]
        self.w(0x0000, self.r(0x03AE))
        a = self.r(NORSPR_YPOSLO)
        if a >= 0xB8:
            a = 0xB8
            self.w(0x0BB8, 0x00)
        self.w(0x0001, a)
        self.code_04F9FC(self.r(0x0BB8), y)

        self.w(0x0000, self.r(0x0BB1))
        a = (self.r(NORSPR_YPOSLO) - 0x0C) & 0xFF
        if a >= 0xB8:
            a = 0xB8
            self.w(0x0BB9, 0x00)
        else:
            if self.r(FRAME_COUNTER) & 0x01:
                self.inc(0x0BB1)
            a = (self.r(NORSPR_YPOSLO) - 0x0C) & 0xFF
        self.w(0x0001, a)
        y = (y + 0x10) & 0xFF
        self.code_04F9FC((self.r(0x0BB9) + 0x06) & 0xFF, y)

        self.w(0x0000, self.r(0x0BB2))
        a = (self.r(NORSPR_YPOSLO) - 0x18) & 0xFF
        if a >= 0xB8:
            a = 0xB8
            self.w(0x0BBA, 0x00)
        else:
            self.dec(0x0BB2)
        self.w(0x0001, a)
        y = (y + 0x10) & 0xFF
        self.code_04F9FC((self.r(0x0BBA) + 0x04) & 0xFF, y)

        self.w(0x0000, self.r(0x0BB3))
        a = (self.r(NORSPR_YPOSLO) - 0x24) & 0xFF
        if a >= 0xB8:
            self.w(0x0BBB, 0x00)
            self.inc(0x0BB4)
            self.w(0x0BA1, 0x28)
            a = (self.r(NORSPR_YPOSLO) - 0x24) & 0xFF   # NOT clamped to $B8
        else:
            self.inc(0x0BB3)
        self.w(0x0001, a)
        y = (y + 0x10) & 0xFF
        self.code_04F9FC((self.r(0x0BBB) + 0x06) & 0xFF, y)

    def code_04F2AB(self):
        y = 0xB0
        x = 0x00
        while True:
            self.w(self.oam(0, 0, y), self.r(0x03AE))
            self.w(self.oam(0, 1, y), self.t["DATA_04F38F"][x])
            self.w(self.oam(0, 2, y), self.t["DATA_04F38F"][x + 1])
            self.w(self.oam(0, 3, y), 0x2D)
            self.w(self.osz(0, y), 0x02)
            y = (y + 4) & 0xFF
            x += 2
            if x >= 0x12:
                break
        self.w(self.oam(0x30, 3), 0x6D)
        self.w(self.osz(0x30), 0x00)
        self.w(self.osz(0x2F), 0x00)
        self.w(self.oam(0x30, 0), self.r(self.oam(0x2F, 0)) + 0x08)
        x = 0
        while x != 6 and self.t["DATA_04F388"][x] < self.r(0x0B9F):
            x += 1
        target = self.t["DATA_04F37A"][x]
        groups = {
            0xF30A: ((0x2C, 0x2D, 0x2E, 0x32, 0x33, 0x34), False),
            0xF31D: ((0x2C, 0x2D, 0x2E, 0x33, 0x34), True),
            0xF332: ((0x2C, 0x2D, 0x32, 0x33, 0x34), False),
            0xF342: ((0x2C, 0x2D, 0x32, 0x34), True),
            0xF354: ((0x2C, 0x32, 0x33, 0x34), False),
            0xF361: ((0x2C, 0x32, 0x33), True),
            0xF370: ((0x32, 0x33, 0x34), False),
        }[target]
        for n in groups[0]:
            self.w(self.osz(n), 0x01)
        if groups[1]:
            self.w(SOUND_CH1, SOUND_FLY_WITH_CAPE)

    # ================= world 5 =================
    def code_04F3A1(self):
        self.code_04FA7B()
        if self.r(0x0F7F) == 0:
            self.code_04F9D5()
            return
        self.code_04FD66()
        self.fall()
        if self.r(NORSPR_YPOSLO) < 0xA0:
            self.w(0x0B9D, 0x01)
        if self.r(NORSPR_YPOSLO) >= 0xB0:
            self.w(NORSPR_YPOSLO, 0xB0)
            self.w(NORSPR_SUBYSPEED, 0x00)
            self.w(PLAYER_SUBYPOS, 0x00)
            self.inc(0x0B9E)
            a = self.r(0x0B9E)
            if not (a & 0x80):
                a = 0x00
                self.w(0x0B9E, 0x00)
            self.w(NORSPR_YSPEED, a)
        self.inc(0x0B9F)
        if self.r(0x0B9F) < 0x44:
            self.code_04F586()
            self.code_04F9D5()
            return
        if self.r(0x0B9F) == 0x44:
            self.w(SOUND_CH1, SOUND_ECHO_SPIN_JUMP_KILL)
        self.w(0x0B9F, 0x45)
        self.code_04F412()
        self.code_04FD29()
        self.code_04F9D5()

    def code_04F586(self):
        y = self.t["DATA_04EE5F"][self.r(0x0B9D)]
        a = (self.r(0x03AE) + self.r(0x0B9F)) & 0xFF
        self.w(self.oam(0, 0, y), a)
        self.w(self.oam(2, 0, y), a)
        a = (a + 0x10) & 0xFF
        self.w(self.oam(1, 0, y), a)
        self.w(self.oam(3, 0, y), a)
        a = self.r(NORSPR_YPOSLO)
        self.w(self.oam(0, 1, y), a)
        self.w(self.oam(1, 1, y), a)
        a = (a + 0x10) & 0xFF
        self.w(self.oam(2, 1, y), a)
        self.w(self.oam(3, 1, y), a)
        x = self.r(0x0B9F) & 0x0C
        for _ in range(4):
            self.w(self.oam(0, 2, y), self.t["DATA_04F5DA"][x])
            self.w(self.oam(0, 3, y), self.t["DATA_04F5EA"][x])
            self.w(self.osz(0, y), 0x02)
            y = (y + 4) & 0xFF
            x += 1

    def code_04F412(self):
        a = (self.r(0x03AE) + self.r(0x0B9F)) & 0xFF
        self.w(0x0000, a)
        self.w(self.oam(0x00, 0), a + 0x06)
        self.w(self.oam(0x01, 0), a + 0x06 + 0x10)
        base = self.r(0x0000)
        self.w(self.oam(0x04, 0), base)
        self.w(self.oam(0x06, 0), base)
        self.w(self.oam(0x05, 0), base + 0x08)
        self.w(self.oam(0x08, 0), base + 0x1C)
        self.w(self.oam(0x0A, 0), base + 0x1C)
        self.w(self.oam(0x09, 0), base + 0x1C + 0x08)
        self.w(self.oam(0x0C, 0), base + 0x06)
        self.w(self.oam(0x0E, 0), base + 0x06)
        self.w(self.oam(0x0D, 0), base + 0x06 + 0x08)
        self.w(self.oam(0x10, 0), base + 0x16)
        self.w(self.oam(0x12, 0), base + 0x16)
        self.w(self.oam(0x11, 0), base + 0x16 + 0x08)
        for n in (0x04, 0x05, 0x08, 0x09, 0x0C, 0x0D, 0x10, 0x11):
            self.w(self.oam(n, 1), 0xB8)
        for n in (0x00, 0x01, 0x06, 0x0A, 0x0E, 0x12):
            self.w(self.oam(n, 1), 0xC0)
        self.w(self.oam(0x04, 2), 0xBE)
        self.w(self.oam(0x09, 2), 0xBE)
        self.w(self.oam(0x05, 2), 0xBF)
        self.w(self.oam(0x08, 2), 0xBF)
        self.w(self.oam(0x06, 2), 0xEC)
        self.w(self.oam(0x0A, 2), 0xEC)
        self.w(self.oam(0x00, 2), 0xEA)
        self.w(self.oam(0x01, 2), 0xEA)
        for n in (0x0C, 0x0D, 0x10, 0x11):
            self.w(self.oam(n, 2), 0xB6)
        self.w(self.oam(0x0E, 2), 0xC9)
        self.w(self.oam(0x12, 2), 0xC9)
        for n in (0x00, 0x04, 0x05, 0x06, 0x0C, 0x0E, 0x10, 0x12):
            self.w(self.oam(n, 3), 0x2D)
        for n in (0x01, 0x08, 0x09, 0x0A, 0x0D, 0x11):
            self.w(self.oam(n, 3), 0x6D)
        for n in (0x00, 0x01, 0x06, 0x0A, 0x0E, 0x12):
            self.w(self.osz(n), 0x02)

        for x in (3, 2, 1, 0):
            a = self.r(0x0BB8 + x)
            if a == 0:
                continue
            if a >= 0x1E:
                self.w(0x0BB8 + x, 0x00)
            else:
                self.inc(0x0BB8 + x)
        if (self.r(FRAME_COUNTER) & 0x07) == 0:
            x = 3
            while self.r(0x0BB8 + x) != 0:
                x -= 1
                if x == 0:
                    break
            y = self.r(FRAME_COUNTER) & 0x03
            a = self.r(RANDOM_BYTE1 + 2 + y) ^ self.r(FRAME_COUNTER)
            self.w(0x0BB0 + x, (a & 0x1F) + 0xCC)
            a = self.r(RANDOM_BYTE1 + 3 + y) ^ self.r(FRAME_COUNTER)
            self.w(0x0BB4 + x, (a & 0x07) + 0xB0)
            self.inc(0x0BB8 + x)
        for x in (3, 2, 1, 0):
            tile = self.t["DATA_04F582"][self.r(0x0BB8 + x) >> 3]
            y = (x * 4) & 0xFF
            self.w(0x0800 + y + 0, self.r(0x0BB0 + x))
            self.w(0x0800 + y + 1, self.r(0x0BB4 + x))
            self.w(0x0800 + y + 2, tile)
            self.w(0x0800 + y + 3, 0x25)

    # ================= world 6 =================
    def code_04F5FA(self):
        self.code_04FA7B()
        if self.r(0x0F7F) == 0:
            self.code_04F9D5()
            return
        self.code_04FD66()
        self.w(0x0000, 0x20)
        self.w(0x0001, 0x04)
        # SMAS leaves $02 alone here -- the disassembly's own glitch note.
        self.update_y_speed(1, 0x00, self.r(0x0000), self.r(0x0001), self.r(0x0002))
        if self.r(NORSPR_YPOSLO) < 0xA0:
            self.w(0x0B9D, 0x01)
        if self.r(NORSPR_YPOSLO) < 0xB8:
            y = self.t["DATA_04EE5F"][self.r(0x0B9D)]
            self.code_04F6F9(y)
            self.code_04F9D5()
            return
        self.w(NORSPR_YPOSLO, 0xB8)
        self.w(NORSPR_YSPEED, 0x00)
        self.w(NORSPR_SUBYSPEED, 0x00)
        self.w(NORSPR_SUBYPOS, 0x00)
        if self.r(0x0BA4) == SOUND_JUMP:
            self.w(SOUND_CH1, SOUND_YOSHI_SPIT)
            self.w(0x0BA4, SOUND_YOSHI_SPIT)
        if self.r(0x0B9C) != 0x02:
            self.inc(0x0B9C)
            self.w(0x03AE, self.r(0x03AE) - 0x08)
            self.w(NORSPR_XPOSLO, self.r(NORSPR_XPOSLO) - 0x08)
            self.w(FRAME_COUNTER, 0x00)
        step = True
        if self.r(0x0BA0) == 0:
            self.inc(0x0B9F)
            if self.r(0x0B9F) < 0x40:
                step = False
            else:
                self.w(0x0B9F, 0x40)
        if step:
            self.inc(0x0BA0)
            if self.r(0x0BA0) >= 0x88:
                self.w(0x0BA0, 0x88)
        self.code_04F74C()
        self.code_04FD29()
        self.code_04F9D5()

    def code_04F6F9(self, y):
        a = self.r(0x03AE)
        self.w(self.oam(0, 0, y), a)
        self.w(self.oam(2, 0, y), a)
        a = (a + 0x10) & 0xFF
        self.w(self.oam(1, 0, y), a)
        self.w(self.oam(3, 0, y), a)
        a = self.r(NORSPR_YPOSLO)
        self.w(self.oam(2, 1, y), a)
        self.w(self.oam(3, 1, y), a)
        a = (a + 0x08) & 0xFF
        self.w(self.oam(0, 1, y), a)
        self.w(self.oam(1, 1, y), a)
        self.w(self.oam(2, 2, y), 0xCE)
        self.w(self.oam(3, 2, y), 0xCE)
        self.w(self.oam(0, 2, y), 0xDE)
        self.w(self.oam(1, 2, y), 0xDE)
        self.w(self.oam(0, 3, y), 0x2D)
        self.w(self.oam(2, 3, y), 0x2D)
        self.w(self.oam(1, 3, y), 0x6D)
        self.w(self.oam(3, 3, y), 0x6D)
        for n in range(4):
            self.w(self.osz(n, y), 0x02)

    def code_04F74C(self):
        a = (self.r(0x0B9F) - 0x28) & 0xFF
        if a & 0x80:
            a = 0x00
        self.w(0x0000, a >> 2)
        self.w(0x0001, (self.r(0x0BA0) & 0x08) >> 3)
        a = (self.r(0x03AE) + self.r(0x0BA0) + self.r(0x0001)) & 0xFF
        self.w(self.oam(0x00, 0), a)
        self.w(self.oam(0x04, 0), a)
        a = (a + 0x10 - self.r(0x0001)) & 0xFF
        self.w(self.oam(0x01, 0), a)
        self.w(self.oam(0x05, 0), a)
        a = (a + 0x10 - self.r(0x0001)) & 0xFF
        self.w(self.oam(0x02, 0), a)
        self.w(self.oam(0x06, 0), a)
        a = (self.r(NORSPR_YPOSLO) - self.r(0x0000) + self.r(0x0001)) & 0xFF
        self.w(self.oam(0x04, 1), a)
        self.w(self.oam(0x05, 1), a)
        self.w(self.oam(0x06, 1), a)
        a = (a + 0x08) & 0xFF
        self.w(self.oam(0x00, 1), a)
        self.w(self.oam(0x01, 1), a)
        self.w(self.oam(0x02, 1), a)
        self.w(self.oam(0x00, 2), 0xDE)
        self.w(self.oam(0x02, 2), 0xDE)
        self.w(self.oam(0x01, 2), 0xEC)
        self.w(self.oam(0x04, 2), 0xCE)
        self.w(self.oam(0x06, 2), 0xCE)
        self.w(self.oam(0x05, 2), 0xEA)
        for n in (0x00, 0x01, 0x04, 0x05):
            self.w(self.oam(n, 3), 0x2D)
        self.w(self.oam(0x02, 3), 0x6D)
        self.w(self.oam(0x06, 3), 0x6D)
        for n in (0x00, 0x01, 0x02, 0x04, 0x05, 0x06):
            self.w(self.osz(n), 0x02)
        a = (self.r(0x03AE) + self.r(0x0BA0) + 2) & 0xFF
        self.w(self.oam(0x08, 0), a)
        a = (a + 0x08) & 0xFF
        self.w(self.oam(0x09, 0), a)
        a = (a + 1) & 0xFF
        self.w(self.oam(0x0A, 0), a)
        a = (a + 0x08) & 0xFF
        self.w(self.oam(0x0B, 0), a)
        a = (a + 1) & 0xFF
        self.w(self.oam(0x0C, 0), a)
        a = (a + 0x08) & 0xFF
        self.w(self.oam(0x0D, 0), a)
        a = (a + 1) & 0xFF
        self.w(self.oam(0x0E, 0), a)
        a = (a + 0x08) & 0xFF
        self.w(self.oam(0x0F, 0), a)
        for n in range(0x08, 0x10):
            self.w(self.oam(n, 1), 0xC8)
        if (self.r(0x0BA0) & 0x0F) == 0x0F:
            self.w(SOUND_CH1, SOUND_SWIM)
        a = ((self.r(0x0BA0) & 0x08) << 1 | 0xCB) & 0xFF
        for n in (0x08, 0x0A, 0x0C, 0x0E):
            self.w(self.oam(n, 2), a)
        for n in (0x09, 0x0B, 0x0D, 0x0F):
            self.w(self.oam(n, 2), a + 1)
        for n in range(0x08, 0x10):
            self.w(self.oam(n, 3), 0x2D)
        y = 0x00
        while True:
            if self.r(self.oam(0, 0, y)) < 0x40:
                self.w(self.oam(0, 1, y), 0xF0)
            y = (y + 4) & 0xFF
            if y == 0:
                break

    # ================= world 7 =================
    def code_04F896(self):
        self.inc(0x0F7F)
        a = self.r(0x0F7F)
        if a >= 0xD0:
            self.code_04FD29()
            a = 0xD0
            self.w(0x0F7F, 0xD0)
        elif a >= 0x20:
            if (a & 0x0F) == 0:
                self.w(SOUND_CH1, SOUND_SWIM)
        a >>= 3
        if a >= 0x03:
            a = 0x03
        self.code_04F8DC(a)
        if a == 0x02 and self.r(0x0BA4) == 0:
            self.w(SOUND_CH1, SOUND_SMB2U_PICKUP_ITEM)
            self.w(0x0BA4, SOUND_SMB2U_PICKUP_ITEM)
        self.code_04F9D5()

    def code_04F8DC(self, a):
        x = (a << 3) & 0xFF
        y = 0x08
        self.w(self.oam(0, 0, y), 0x88)
        self.w(self.oam(2, 0, y), 0x88)
        self.w(self.oam(1, 0, y), 0x90)
        self.w(self.oam(0, 1, y), 0xB0)
        self.w(self.oam(1, 1, y), 0xB0)
        self.w(self.oam(2, 1, y), 0xC0)
        self.w(self.oam(0, 2, y), 0x80)
        self.w(self.oam(1, 2, y), 0x81)
        self.w(self.oam(2, 2, y), 0xA0)
        self.w(self.oam(0, 3, y), 0x2D)
        self.w(self.oam(1, 3, y), 0x2D)
        self.w(self.oam(2, 3, y), 0x2D)
        y = 0x00
        while y < 0x08:
            self.w(self.oam(0, 0, y), self.t["DATA_04F9B5"][x])
            y += 1
            x += 1
        for n in range(0x00, 0x05):
            self.w(self.osz(n), 0x02)
        a = (0x7E + self.r(0x0F7F)) & 0xFF
        self.w(self.oam(0x07, 0), a)
        self.w(self.oam(0x07, 1), 0xC0 if a >= 0x88 else 0xF0)
        self.w(0x0001, (self.r(FRAME_COUNTER) >> 2) & 0x02)
        self.w(self.oam(0x07, 2), (self.r(0x0001) + 0xE6) & 0xFF)
        self.w(self.oam(0x07, 3), 0x2D)
        self.w(self.osz(0x07), 0x02)
        y = 0x20
        self.w(0x0000, (0x78 + self.r(0x0F7F)) & 0xFF)
        for _ in range(6):
            a = self.r(0x0000)
            self.w(self.oam(0, 0, y), a)
            self.w(self.oam(1, 0, y), a)
            if a < 0x91:
                self.w(self.oam(0, 1, y), 0xF0)
                self.w(self.oam(1, 1, y), 0xF0)
            else:
                self.w(self.oam(0, 1, y), 0xC0)
                self.w(self.oam(1, 1, y), 0xC8)
            a = (0xBA + self.r(0x0001)) & 0xFF
            self.w(self.oam(0, 2, y), a)
            self.w(self.oam(1, 2, y), a + 1)
            self.w(self.oam(0, 3, y), 0x2D)
            self.w(self.oam(1, 3, y), 0x2D)
            y = (y + 8) & 0xFF
            self.w(0x0000, self.r(0x0000) - 0x0A)


TRACE_COLUMNS = [0x0B9C, 0x0B9D, 0x0B9E, 0x0B9F, 0x0BA0, 0x0BA1, 0x0BA4, 0x0BA6, 0x0BA7,
                 0x0BB0, 0x0BB1, 0x0BB2, 0x0BB3, 0x0BB4, 0x0BB5, 0x0BB6, 0x0BB7, 0x0BB8,
                 0x0BB9, 0x0BBA, 0x0BBB, 0x0F7D, 0x0F7F, 0x021D, 0x03AE, 0x03CE, 0x0E67,
                 0x0238, 0x00A1, 0x043D, 0x041D, 0x1600, 0x1601]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--world", type=int, default=1)   # 1-based, as the probe
    parser.add_argument("--frames", type=int, default=240)
    # Matches `--poke 754:00@0` on the port side: a small player starts
    # $10 lower, which is CODE_04FBA4's only branch on anything.
    parser.add_argument("--size", type=int, default=1)
    args = parser.parse_args()

    machine = Machine(load_tables())
    # The same staging as Game::DebugStageToadScene.
    machine.w(CURRENT_WORLD, args.world - 1)
    machine.w(CURRENT_SIZE, args.size)
    machine.w(0x0F7E, 0x01)
    machine.w(NORSPR_XPOSLO, 0x80)
    machine.w(NORSPR_XPOSHI, 0x00)
    machine.w(NORSPR_YPOSLO, 0xB8)   # CODE_03C6C0's $B8
    machine.w(NORSPR_YPOSHI, 0x01)
    machine.w(0x03AE, 0x80)
    for i in range(7):
        machine.w(RANDOM_BYTE1 + i, i + 1)

    print("TRACE BEGIN smb1_toad_probe world=%d len=%d model" % (args.world, args.frames))
    print("HDR    n  B9C B9D B9E B9F BA0 BA1 BA4 BA6 BA7 "
          "BB0 BB1 BB2 BB3 BB4 BB5 BB6 BB7 BB8 BB9 BBA BBB "
          "F7D F7F 021D 03AE 03CE 0E67 YLO YSP SYS SYP CH1 CH2 OAM...")
    for frame in range(args.frames):
        machine.w(FRAME_COUNTER, frame & 0xFF)
        machine.w(SOUND_CH1, 0x00)
        machine.w(SOUND_CH2, 0x00)
        # SMB1_VBlankRoutine's `LDA #DATA_0399C5>>16 / STA $02` (bank $03)
        # runs every frame and nothing rewrites $02 before world 6's clamp
        # reads it (CODE_04F605) -- the SMAS NMI wrapper restores $00/$01.
        machine.w(0x0002, 0x03)
        machine.run()
        row = ["%03d" % frame]
        row += ["%02X" % machine.r(a) for a in TRACE_COLUMNS]
        row += ["%02X" % machine.r(a) for a in range(0x0800, 0x0810)]
        row += ["%02X" % machine.r(a) for a in range(0x0900, 0x0A00)]
        row += ["%02X" % machine.r(a) for a in range(0x0D00, 0x0E00)]
        print(" ".join(row))
    print("TRACE COMPLETE")
    return 0


if __name__ == "__main__":
    sys.exit(main())
