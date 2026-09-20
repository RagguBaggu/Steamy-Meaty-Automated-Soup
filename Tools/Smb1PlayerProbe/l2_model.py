#!/usr/bin/env python3
"""An independent model of SMB1's Layer 2 interpreter (CODE_058000).

Rather than transcribing the interpreter's ~50 object handlers into Python
by hand -- which would risk repeating whatever misreading produced the bug
being hunted -- this runs a small 65816 interpreter over the cartridge's
OWN bytes. The only thing transcribed is the CPU, and a wrong opcode fails
loudly (NotImplementedError) instead of quietly producing plausible cells.

It executes from $058000 with the handful of game variables the routine
reads seeded, and stops when the terminator writes $FFFF into the cell map.
The result is the 13-screen cell map at $7ED000 that the port's
GenerateLayer2Map should have produced.

    py -3.13 l2_model.py <rom.sfc> --area 01 --level-type 0
    py -3.13 l2_model.py <rom.sfc> --area 01 --level-type 0 --compare cap.wram
    py -3.13 l2_model.py <rom.sfc> --sweep <dir-of-raw-dumps>

`--compare` takes a .wram dump from `Smb1PlayerProbe --raw-dump` or the
app's "Capture frame" (both are $7E0000-based, so the cell map is at offset
$D000) and diffs it against the model, printing every differing cell.

Read the area ($00DB) and level type ($005C) out of a capture's
`capture.smb1ram`, NOT capture.wram -- those two are member-backed in the
port and the bus dump returns garbage for them.
"""

import io
import sys

CELLS = 0x7ED000
CELL_BYTES = 0x0D00


class Memory:
    def __init__(self, rom):
        self.rom = rom
        self.ram = bytearray(0x20000)   # $7E0000-$7FFFFF
        self.stop = False

    @staticmethod
    def _lorom(bank, addr):
        return (bank & 0x7F) * 0x8000 + (addr & 0x7FFF)

    def read(self, addr):
        addr &= 0xFFFFFF
        bank, off = addr >> 16, addr & 0xFFFF
        if bank in (0x7E, 0x7F):
            return self.ram[((bank - 0x7E) << 16) | off]
        if off < 0x2000:                # WRAM mirror in the low banks
            return self.ram[off]
        return self.rom[self._lorom(bank, off)]

    def write(self, addr, value):
        addr &= 0xFFFFFF
        bank, off = addr >> 16, addr & 0xFFFF
        if bank in (0x7E, 0x7F):
            self.ram[((bank - 0x7E) << 16) | off] = value & 0xFF
        elif off < 0x2000:
            self.ram[off] = value & 0xFF
        # Anything else (registers, ROM) is a no-op for this routine.


class CPU:
    """Enough 65816 to run one bank-$05 routine."""

    def __init__(self, mem, pc_bank, pc):
        self.m = mem
        self.a = 0
        self.x = 0
        self.y = 0
        self.s = 0x01FF
        self.dp = 0
        self.db = 0
        self.pb = pc_bank
        self.pc = pc
        self.p = 0x34                  # m=1, x=1 (8-bit A/X/Y), i set
        self.steps = 0

    # --- flags ---
    @property
    def m8(self):
        return bool(self.p & 0x20)

    @property
    def x8(self):
        return bool(self.p & 0x10)

    def set_zn(self, value, eight):
        mask = 0xFF if eight else 0xFFFF
        value &= mask
        self.p = (self.p & ~0x82) | (0x02 if value == 0 else 0)
        if value & (0x80 if eight else 0x8000):
            self.p |= 0x80

    # --- fetch ---
    def fetch8(self):
        v = self.m.read((self.pb << 16) | self.pc)
        self.pc = (self.pc + 1) & 0xFFFF
        return v

    def fetch16(self):
        lo = self.fetch8()
        return lo | (self.fetch8() << 8)

    def fetch24(self):
        lo = self.fetch16()
        return lo | (self.fetch8() << 16)

    # --- memory helpers ---
    def rd(self, addr, eight):
        v = self.m.read(addr)
        if not eight:
            v |= self.m.read(addr + 1) << 8
        return v

    def wr(self, addr, value, eight):
        self.m.write(addr, value & 0xFF)
        if not eight:
            self.m.write(addr + 1, (value >> 8) & 0xFF)

    # --- stack ---
    def push8(self, v):
        self.m.write(self.s, v & 0xFF)
        self.s = (self.s - 1) & 0xFFFF

    def pull8(self):
        self.s = (self.s + 1) & 0xFFFF
        return self.m.read(self.s)

    def push16(self, v):
        self.push8((v >> 8) & 0xFF)
        self.push8(v & 0xFF)

    def pull16(self):
        lo = self.pull8()
        return lo | (self.pull8() << 8)

    # --- addressing ---
    def a_dp(self):
        return (self.dp + self.fetch8()) & 0xFFFF

    def a_dpx(self):
        return (self.dp + self.fetch8() + self.x) & 0xFFFF

    def a_dpy(self):
        return (self.dp + self.fetch8() + self.y) & 0xFFFF

    def a_abs(self):
        return (self.db << 16) | self.fetch16()

    def a_absx(self):
        return ((self.db << 16) + self.fetch16() + self.x) & 0xFFFFFF

    def a_absy(self):
        return ((self.db << 16) + self.fetch16() + self.y) & 0xFFFFFF

    def a_long(self):
        return self.fetch24()

    def a_longx(self):
        return (self.fetch24() + self.x) & 0xFFFFFF

    def a_indy_long(self):          # [dp],y
        base = (self.dp + self.fetch8()) & 0xFFFF
        ptr = self.m.read(base) | (self.m.read(base + 1) << 8) | (self.m.read(base + 2) << 16)
        return (ptr + self.y) & 0xFFFFFF

    def a_indy(self):               # (dp),y
        base = (self.dp + self.fetch8()) & 0xFFFF
        ptr = self.m.read(base) | (self.m.read(base + 1) << 8)
        return ((self.db << 16) + ptr + self.y) & 0xFFFFFF

    def a_indx(self):               # (dp,x)
        base = (self.dp + self.fetch8() + self.x) & 0xFFFF
        ptr = self.m.read(base) | (self.m.read(base + 1) << 8)
        return (self.db << 16) | ptr

    def imm(self, eight):
        return self.fetch8() if eight else self.fetch16()

    # --- arithmetic ---
    def do_cmp(self, reg, value, eight):
        mask = 0xFF if eight else 0xFFFF
        diff = (reg & mask) - (value & mask)
        self.p = (self.p & ~0x01) | (1 if diff >= 0 else 0)
        self.set_zn(diff & mask, eight)

    def do_adc(self, value, eight):
        mask = 0xFF if eight else 0xFFFF
        total = (self.a & mask) + (value & mask) + (self.p & 1)
        self.p = (self.p & ~0x01) | (1 if total > mask else 0)
        result = total & mask
        self.set_zn(result, eight)
        self.a = result if eight is False else (self.a & 0xFF00) | result

    def do_sbc(self, value, eight):
        mask = 0xFF if eight else 0xFFFF
        total = (self.a & mask) - (value & mask) - (1 - (self.p & 1))
        self.p = (self.p & ~0x01) | (1 if total >= 0 else 0)
        result = total & mask
        self.set_zn(result, eight)
        self.a = result if eight is False else (self.a & 0xFF00) | result

    def set_a(self, value, eight):
        if eight:
            self.a = (self.a & 0xFF00) | (value & 0xFF)
        else:
            self.a = value & 0xFFFF
        self.set_zn(value, eight)

    def get_a(self, eight):
        return self.a & 0xFF if eight else self.a & 0xFFFF

    def run(self, max_steps=20_000_000):
        while not self.m.stop:
            self.steps += 1
            if self.steps > max_steps:
                raise RuntimeError("ran away at %02X:%04X" % (self.pb, self.pc))
            if not self.step():
                return

    def step(self):
        op = self.fetch8()
        m8, x8 = self.m8, self.x8

        # --- loads / stores -------------------------------------------------
        if op == 0xA9: self.set_a(self.imm(m8), m8); return True
        if op == 0xA5: self.set_a(self.rd(self.a_dp(), m8), m8); return True
        if op == 0xB5: self.set_a(self.rd(self.a_dpx(), m8), m8); return True
        if op == 0xAD: self.set_a(self.rd(self.a_abs(), m8), m8); return True
        if op == 0xBD: self.set_a(self.rd(self.a_absx(), m8), m8); return True
        if op == 0xB9: self.set_a(self.rd(self.a_absy(), m8), m8); return True
        if op == 0xAF: self.set_a(self.rd(self.a_long(), m8), m8); return True
        if op == 0xBF: self.set_a(self.rd(self.a_longx(), m8), m8); return True
        if op == 0xB7: self.set_a(self.rd(self.a_indy_long(), m8), m8); return True
        if op == 0xB1: self.set_a(self.rd(self.a_indy(), m8), m8); return True
        if op == 0xA1: self.set_a(self.rd(self.a_indx(), m8), m8); return True

        if op == 0x85: self.wr(self.a_dp(), self.get_a(m8), m8); return True
        if op == 0x95: self.wr(self.a_dpx(), self.get_a(m8), m8); return True
        if op == 0x8D: self.wr(self.a_abs(), self.get_a(m8), m8); return True
        if op == 0x9D: self.wr(self.a_absx(), self.get_a(m8), m8); return True
        if op == 0x99: self.wr(self.a_absy(), self.get_a(m8), m8); return True
        if op == 0x8F: self.wr(self.a_long(), self.get_a(m8), m8); return True
        if op == 0x9F: self.wr(self.a_longx(), self.get_a(m8), m8); return True
        if op == 0x97: self.wr(self.a_indy_long(), self.get_a(m8), m8); return True
        if op == 0x91: self.wr(self.a_indy(), self.get_a(m8), m8); return True

        if op == 0xA2: self.x = self.imm(x8); self.set_zn(self.x, x8); return True
        if op == 0xA6: self.x = self.rd(self.a_dp(), x8); self.set_zn(self.x, x8); return True
        if op == 0xAE: self.x = self.rd(self.a_abs(), x8); self.set_zn(self.x, x8); return True
        if op == 0xBE: self.x = self.rd(self.a_absy(), x8); self.set_zn(self.x, x8); return True
        if op == 0xA0: self.y = self.imm(x8); self.set_zn(self.y, x8); return True
        if op == 0xA4: self.y = self.rd(self.a_dp(), x8); self.set_zn(self.y, x8); return True
        if op == 0xAC: self.y = self.rd(self.a_abs(), x8); self.set_zn(self.y, x8); return True
        if op == 0xBC: self.y = self.rd(self.a_absx(), x8); self.set_zn(self.y, x8); return True

        if op == 0x86: self.wr(self.a_dp(), self.x, x8); return True
        if op == 0x8E: self.wr(self.a_abs(), self.x, x8); return True
        if op == 0x96: self.wr(self.a_dpy(), self.x, x8); return True
        if op == 0x84: self.wr(self.a_dp(), self.y, x8); return True
        if op == 0x8C: self.wr(self.a_abs(), self.y, x8); return True
        if op == 0x94: self.wr(self.a_dpx(), self.y, x8); return True
        if op == 0x64: self.wr(self.a_dp(), 0, m8); return True
        if op == 0x74: self.wr(self.a_dpx(), 0, m8); return True
        if op == 0x9C: self.wr(self.a_abs(), 0, m8); return True
        if op == 0x9E: self.wr(self.a_absx(), 0, m8); return True

        # --- transfers ------------------------------------------------------
        if op == 0xAA: self.x = self.get_a(x8); self.set_zn(self.x, x8); return True
        if op == 0xA8: self.y = self.get_a(x8); self.set_zn(self.y, x8); return True
        if op == 0x8A: self.set_a(self.x, m8); return True
        if op == 0x98: self.set_a(self.y, m8); return True
        if op == 0x9B: self.y = self.x; self.set_zn(self.y, x8); return True
        if op == 0xBB: self.x = self.y; self.set_zn(self.x, x8); return True
        if op == 0x1B: self.s = self.a & 0xFFFF; return True
        if op == 0x3B: self.a = self.s; self.set_zn(self.a, False); return True
        if op == 0x5B: self.dp = self.a & 0xFFFF; self.set_zn(self.dp, False); return True
        if op == 0x7B: self.a = self.dp; self.set_zn(self.a, False); return True
        if op == 0xBA: self.x = self.s & (0xFF if x8 else 0xFFFF); self.set_zn(self.x, x8); return True
        if op == 0xEB:  # XBA
            self.a = ((self.a << 8) | (self.a >> 8)) & 0xFFFF
            self.set_zn(self.a & 0xFF, True)
            return True

        # --- stack ----------------------------------------------------------
        if op == 0x48:
            if m8: self.push8(self.a & 0xFF)
            else: self.push16(self.a & 0xFFFF)
            return True
        if op == 0x68:
            self.set_a(self.pull8() if m8 else self.pull16(), m8); return True
        if op == 0xDA:
            if x8: self.push8(self.x)
            else: self.push16(self.x)
            return True
        if op == 0xFA:
            self.x = self.pull8() if x8 else self.pull16(); self.set_zn(self.x, x8); return True
        if op == 0x5A:
            if x8: self.push8(self.y)
            else: self.push16(self.y)
            return True
        if op == 0x7A:
            self.y = self.pull8() if x8 else self.pull16(); self.set_zn(self.y, x8); return True
        if op == 0x8B: self.push8(self.db); return True
        if op == 0xAB: self.db = self.pull8(); self.set_zn(self.db, True); return True
        if op == 0x4B: self.push8(self.pb); return True
        if op == 0x0B: self.push16(self.dp); return True
        if op == 0x2B: self.dp = self.pull16(); return True
        if op == 0x08: self.push8(self.p); return True
        if op == 0x28: self.p = self.pull8(); return True
        if op == 0xF4: self.push16(self.fetch16()); return True
        if op == 0x62:                      # PER
            rel = self.fetch16()
            self.push16((self.pc + rel) & 0xFFFF); return True

        # --- flags ----------------------------------------------------------
        if op == 0x18: self.p &= ~0x01; return True
        if op == 0x38: self.p |= 0x01; return True
        if op == 0x58: self.p &= ~0x04; return True
        if op == 0x78: self.p |= 0x04; return True
        if op == 0xB8: self.p &= ~0x40; return True
        if op == 0xD8: self.p &= ~0x08; return True
        if op == 0xF8: self.p |= 0x08; return True
        if op == 0xC2: self.p &= ~self.fetch8(); return True   # REP
        if op == 0xE2: self.p |= self.fetch8(); return True    # SEP

        # --- arithmetic / logic ---------------------------------------------
        for opcode, mode in ((0x69, "imm"), (0x65, "dp"), (0x75, "dpx"), (0x6D, "abs"),
                             (0x7D, "absx"), (0x79, "absy"), (0x6F, "long"), (0x7F, "longx"),
                             (0x71, "indy"), (0x77, "indyl")):
            if op == opcode:
                self.do_adc(self._operand(mode, m8), m8); return True
        for opcode, mode in ((0xE9, "imm"), (0xE5, "dp"), (0xF5, "dpx"), (0xED, "abs"),
                             (0xFD, "absx"), (0xF9, "absy"), (0xEF, "long"), (0xFF, "longx"),
                             (0xF1, "indy"), (0xF7, "indyl")):
            if op == opcode:
                self.do_sbc(self._operand(mode, m8), m8); return True
        for opcode, mode in ((0x29, "imm"), (0x25, "dp"), (0x35, "dpx"), (0x2D, "abs"),
                             (0x3D, "absx"), (0x39, "absy"), (0x2F, "long"), (0x3F, "longx"),
                             (0x31, "indy"), (0x37, "indyl")):
            if op == opcode:
                self.set_a(self.get_a(m8) & self._operand(mode, m8), m8); return True
        for opcode, mode in ((0x09, "imm"), (0x05, "dp"), (0x15, "dpx"), (0x0D, "abs"),
                             (0x1D, "absx"), (0x19, "absy"), (0x0F, "long"), (0x1F, "longx"),
                             (0x11, "indy"), (0x17, "indyl")):
            if op == opcode:
                self.set_a(self.get_a(m8) | self._operand(mode, m8), m8); return True
        for opcode, mode in ((0x49, "imm"), (0x45, "dp"), (0x55, "dpx"), (0x4D, "abs"),
                             (0x5D, "absx"), (0x59, "absy"), (0x4F, "long"), (0x5F, "longx"),
                             (0x51, "indy"), (0x57, "indyl")):
            if op == opcode:
                self.set_a(self.get_a(m8) ^ self._operand(mode, m8), m8); return True
        for opcode, mode in ((0xC9, "imm"), (0xC5, "dp"), (0xD5, "dpx"), (0xCD, "abs"),
                             (0xDD, "absx"), (0xD9, "absy"), (0xCF, "long"), (0xDF, "longx"),
                             (0xD1, "indy"), (0xD7, "indyl")):
            if op == opcode:
                self.do_cmp(self.get_a(m8), self._operand(mode, m8), m8); return True
        for opcode, mode in ((0xE0, "imm"), (0xE4, "dp"), (0xEC, "abs")):
            if op == opcode:
                self.do_cmp(self.x, self._operand(mode, x8), x8); return True
        for opcode, mode in ((0xC0, "imm"), (0xC4, "dp"), (0xCC, "abs")):
            if op == opcode:
                self.do_cmp(self.y, self._operand(mode, x8), x8); return True
        for opcode, mode in ((0x89, "imm"), (0x24, "dp"), (0x2C, "abs"), (0x34, "dpx"), (0x3C, "absx")):
            if op == opcode:
                value = self._operand(mode, m8)
                result = self.get_a(m8) & value
                self.p = (self.p & ~0x02) | (0x02 if result == 0 else 0)
                if mode != "imm":
                    top = 0x80 if m8 else 0x8000
                    self.p = (self.p & ~0xC0) | (0x80 if value & top else 0) | (0x40 if value & (top >> 1) else 0)
                return True

        # --- inc / dec ------------------------------------------------------
        if op == 0x1A: self.set_a(self.get_a(m8) + 1, m8); return True
        if op == 0x3A: self.set_a(self.get_a(m8) - 1, m8); return True
        if op == 0xE8: self.x = (self.x + 1) & (0xFF if x8 else 0xFFFF); self.set_zn(self.x, x8); return True
        if op == 0xCA: self.x = (self.x - 1) & (0xFF if x8 else 0xFFFF); self.set_zn(self.x, x8); return True
        if op == 0xC8: self.y = (self.y + 1) & (0xFF if x8 else 0xFFFF); self.set_zn(self.y, x8); return True
        if op == 0x88: self.y = (self.y - 1) & (0xFF if x8 else 0xFFFF); self.set_zn(self.y, x8); return True
        for opcode, addr_of in ((0xE6, self.a_dp), (0xF6, self.a_dpx), (0xEE, self.a_abs), (0xFE, self.a_absx)):
            if op == opcode:
                addr = addr_of(); v = (self.rd(addr, m8) + 1); self.wr(addr, v, m8); self.set_zn(v, m8); return True
        for opcode, addr_of in ((0xC6, self.a_dp), (0xD6, self.a_dpx), (0xCE, self.a_abs), (0xDE, self.a_absx)):
            if op == opcode:
                addr = addr_of(); v = (self.rd(addr, m8) - 1); self.wr(addr, v, m8); self.set_zn(v, m8); return True

        # --- shifts ---------------------------------------------------------
        if op in (0x0A, 0x4A, 0x2A, 0x6A):
            self._shift_a(op, m8); return True
        for opcode, addr_of in ((0x06, self.a_dp), (0x16, self.a_dpx), (0x0E, self.a_abs), (0x1E, self.a_absx),
                                (0x46, self.a_dp), (0x56, self.a_dpx), (0x4E, self.a_abs), (0x5E, self.a_absx),
                                (0x26, self.a_dp), (0x36, self.a_dpx), (0x2E, self.a_abs), (0x3E, self.a_absx),
                                (0x66, self.a_dp), (0x76, self.a_dpx), (0x6E, self.a_abs), (0x7E, self.a_absx)):
            if op == opcode:
                self._shift_mem(op, addr_of(), m8); return True

        # --- branches / jumps -----------------------------------------------
        branches = {0x10: (0x80, False), 0x30: (0x80, True), 0x50: (0x40, False), 0x70: (0x40, True),
                    0x90: (0x01, False), 0xB0: (0x01, True), 0xD0: (0x02, False), 0xF0: (0x02, True)}
        if op in branches:
            flag, want = branches[op]
            rel = self.fetch8()
            if rel & 0x80:
                rel -= 0x100
            if bool(self.p & flag) == want:
                self.pc = (self.pc + rel) & 0xFFFF
            return True
        if op == 0x80:
            rel = self.fetch8()
            if rel & 0x80:
                rel -= 0x100
            self.pc = (self.pc + rel) & 0xFFFF
            return True
        if op == 0x82:
            rel = self.fetch16()
            if rel & 0x8000:
                rel -= 0x10000
            self.pc = (self.pc + rel) & 0xFFFF
            return True
        if op == 0x4C: self.pc = self.fetch16(); return True
        if op == 0x5C:
            target = self.fetch24(); self.pc = target & 0xFFFF; self.pb = target >> 16; return True
        if op == 0x6C:
            ptr = self.fetch16()
            self.pc = self.m.read(ptr) | (self.m.read(ptr + 1) << 8); return True
        if op == 0x7C:
            ptr = ((self.pb << 16) | self.fetch16()) + self.x
            self.pc = self.m.read(ptr) | (self.m.read(ptr + 1) << 8); return True
        if op == 0xDC:
            ptr = self.fetch16()
            self.pc = self.m.read(ptr) | (self.m.read(ptr + 1) << 8)
            self.pb = self.m.read(ptr + 2); return True
        if op == 0x20:
            target = self.fetch16(); self.push16((self.pc - 1) & 0xFFFF); self.pc = target; return True
        if op == 0x22:
            target = self.fetch24()
            self.push8(self.pb); self.push16((self.pc - 1) & 0xFFFF)
            self.pc = target & 0xFFFF; self.pb = target >> 16; return True
        if op == 0xFC:
            target = ((self.pb << 16) | self.fetch16()) + self.x
            self.push16((self.pc - 1) & 0xFFFF)
            self.pc = self.m.read(target) | (self.m.read(target + 1) << 8); return True
        if op == 0x60:
            if self.s >= 0x01FF:
                return False                       # RTS past the entry: done
            self.pc = (self.pull16() + 1) & 0xFFFF; return True
        if op == 0x6B:
            if self.s >= 0x01FF:
                return False
            self.pc = (self.pull16() + 1) & 0xFFFF; self.pb = self.pull8(); return True
        if op == 0xEA: return True                 # NOP

        raise NotImplementedError("opcode %02X at %02X:%04X" % (op, self.pb, (self.pc - 1) & 0xFFFF))

    def _operand(self, mode, eight):
        if mode == "imm": return self.imm(eight)
        table = {"dp": self.a_dp, "dpx": self.a_dpx, "abs": self.a_abs, "absx": self.a_absx,
                 "absy": self.a_absy, "long": self.a_long, "longx": self.a_longx,
                 "indy": self.a_indy, "indyl": self.a_indy_long}
        return self.rd(table[mode](), eight)

    def _shift_a(self, op, eight):
        v = self.get_a(eight)
        top = 0x80 if eight else 0x8000
        carry = self.p & 1
        if op == 0x0A:
            self.p = (self.p & ~1) | (1 if v & top else 0); v <<= 1
        elif op == 0x4A:
            self.p = (self.p & ~1) | (v & 1); v >>= 1
        elif op == 0x2A:
            new = 1 if v & top else 0; v = (v << 1) | carry; self.p = (self.p & ~1) | new
        else:
            new = v & 1; v = (v >> 1) | (carry * top); self.p = (self.p & ~1) | new
        self.set_a(v, eight)

    def _shift_mem(self, op, addr, eight):
        v = self.rd(addr, eight)
        top = 0x80 if eight else 0x8000
        carry = self.p & 1
        if op in (0x06, 0x16, 0x0E, 0x1E):
            self.p = (self.p & ~1) | (1 if v & top else 0); v <<= 1
        elif op in (0x46, 0x56, 0x4E, 0x5E):
            self.p = (self.p & ~1) | (v & 1); v >>= 1
        elif op in (0x26, 0x36, 0x2E, 0x3E):
            new = 1 if v & top else 0; v = (v << 1) | carry; self.p = (self.p & ~1) | new
        else:
            new = v & 1; v = (v >> 1) | (carry * top); self.p = (self.p & ~1) | new
        mask = 0xFF if eight else 0xFFFF
        self.wr(addr, v & mask, eight)
        self.set_zn(v & mask, eight)


class StoppingMemory(Memory):
    """Stops the run when the interpreter's terminator writes $FFFF."""

    def __init__(self, rom):
        super().__init__(rom)
        self._pending = None

    def write(self, addr, value):
        super().write(addr, value)
        a = addr & 0xFFFFFF
        if CELLS <= a < CELLS + CELL_BYTES + 0x100:
            if value == 0xFF and self._pending == a - 1:
                self.stop = True
            self._pending = a if value == 0xFF else None


def build(rom_bytes, area, level_type):
    mem = StoppingMemory(rom_bytes)
    # The game state CODE_058000 and its handlers read.
    mem.write(0x7E00DB, area)        # area index
    mem.write(0x7E0E65, 0x00)        # area override (0 = use $DB)
    mem.write(0x7E005C, level_type)  # CurrentLevelType ($005C), read by CODE_058E85
    mem.write(0x7E0EC0, 0x00)
    cpu = CPU(mem, 0x05, 0x8000)
    cpu.dp = 0
    cpu.db = 0x7E
    cpu.p = 0x34
    cpu.run()
    return bytes(mem.ram[0xD000:0xD000 + CELL_BYTES])


def sweep(rom, directory):
    """Diff every `Smb1PlayerProbe --raw-dump` set in `directory`.

    Each set is <prefix>.smb1ram (for the area at $00DB and the level type
    at $005C) plus <prefix>.wram (for the cell map at offset $D000). Dump
    them with, for every world/level:

        Smb1PlayerProbe --world W --level L --gfx vram --at 40                         --raw-dump <dir>/wWlL
    """
    import glob
    import os

    built = {}
    failures = 0
    names = sorted(glob.glob(os.path.join(directory, "*.smb1ram")))
    if not names:
        print("no .smb1ram dumps in %s" % directory)
        return 2
    for name in names:
        prefix = name[: -len(".smb1ram")]
        state = io.open(name, "rb").read()
        area, level_type = state[0x00DB], state[0x005C]
        port = io.open(prefix + ".wram", "rb").read()[0xD000:0xD000 + CELL_BYTES]
        key = (area, level_type)
        if key not in built:
            built[key] = build(rom, area, level_type)
        diff = sum(1 for i in range(CELL_BYTES) if built[key][i] != port[i])
        if diff:
            failures += 1
        print("%-28s area %02X type %d  %s"
              % (os.path.basename(prefix), area, level_type,
                 "OK" if diff == 0 else "%d CELLS DIFFER" % diff))
    print("\n%d dumps, %d distinct (area, level type) combinations, %d differing"
          % (len(names), len(built), failures))
    return 1 if failures else 0


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__)
        return 2
    rom = io.open(args[0], "rb").read()
    if "--sweep" in args:
        return sweep(rom, args[args.index("--sweep") + 1])
    area = int(args[args.index("--area") + 1], 16) if "--area" in args else 1
    level_type = int(args[args.index("--level-type") + 1], 0) if "--level-type" in args else 0
    cells = build(rom, area, level_type)

    if "--compare" in args:
        dump = io.open(args[args.index("--compare") + 1], "rb").read()
        theirs = dump[0xD000:0xD000 + CELL_BYTES]
        bad = [i for i in range(CELL_BYTES) if cells[i] != theirs[i]]
        print("area %02X level-type %d: %d of %d cells differ"
              % (area, level_type, len(bad), CELL_BYTES))
        for i in bad[:40]:
            print("  screen %2d row %2d col %2d   model %02X   port %02X"
                  % (i >> 8, (i & 0xFF) >> 4, i & 0x0F, cells[i], theirs[i]))
        if len(bad) > 40:
            print("  ... %d more" % (len(bad) - 40))
        return 1 if bad else 0

    for screen in range(3):
        print("screen %d:" % screen)
        for row in range(16):
            base = screen * 0x100 + row * 16
            print("  " + " ".join("%02X" % cells[base + c] for c in range(16)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
