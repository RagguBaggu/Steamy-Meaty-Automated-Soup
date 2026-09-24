"""A 65816 interpreter for use as a test oracle -- never part of the port.

The port translates SMB2U by hand and never emulates a CPU. This module
exists so a translated routine can be checked against the cartridge's own
machine code: load the user's dump, give the CPU a RAM snapshot taken from
the port just before the routine, run the real bytes to the routine's
return, and compare memory. It runs pure logic (decoders, table builders);
hardware is modelled only as far as such routines touch it: WRAM, SRAM,
the ROM, the WRAM port ($2180-$2183), the PPU multiplier ($211B/$211C ->
$2134-$2136), and general-purpose DMA ($43xx/$420B) between WRAM and those
B-bus registers. Every other register write is recorded, every other
register read returns 0 and is recorded, so a routine that leans on
hardware this does not model shows up in `unknown_reads` instead of
silently diverging.

Native mode only (SMB2U never leaves it after reset); decimal mode is
implemented for ADC/SBC; interrupts are not.
"""


class Stop(Exception):
    pass


FLAG_C, FLAG_Z, FLAG_I, FLAG_D, FLAG_X, FLAG_M, FLAG_V, FLAG_N = 1, 2, 4, 8, 16, 32, 64, 128


class Machine:
    def __init__(self, rom, wram=None, sram=None):
        self.rom = rom
        self.wram = bytearray(wram) if wram is not None else bytearray(0x20000)
        self.sram = bytearray(sram) if sram is not None else bytearray(0x2000)
        self.regs = {}           # written I/O register values
        self.reg_writes = []     # (address, value) in order, for the caller
        self.unknown_reads = set()
        self.rom_reads = set()   # cartridge addresses read as data (not fetched)
        self._fetching = False
        self.wram_port = 0
        self.m7a = 0
        self.m7b_last = 0
        self.m7_latch = 0
        self.dma = [bytearray(16) for _ in range(8)]
        # A minimal PPU memory model: VRAM through $2115-$2119 (no address
        # remapping -- a nonzero VMAIN bit 2-3 stops the run), CGRAM through
        # $2121/$2122. Seed them with load_ppu() to start from a port state.
        self.vram = bytearray(0x10000)
        self.cgram = bytearray(0x200)
        self.vmain = 0
        self.vaddr = 0
        self.cgaddr = 0
        self.cglatch = None
        # VRAM bytes a DMA copied out of the stack page ($0100-$01FF): the
        # interpreter's stack holds its own JSR/PHA bytes there, which no
        # port that calls natively can reproduce, so compares skip these.
        self.vram_from_stack = set()
        self._dma_from_stack = False
        # CPU
        self.a = 0
        self.x = 0
        self.y = 0
        self.s = 0x1FF
        self.d = 0
        self.db = 0
        self.pb = 0
        self.pc = 0
        self.p = FLAG_M | FLAG_X | FLAG_I
        self.steps = 0

    # --- bus ------------------------------------------------------------

    def _decode(self, addr):
        addr &= 0xFFFFFF
        bank, off = addr >> 16, addr & 0xFFFF
        if bank in (0x7E, 0x7F):
            return ("wram", ((bank - 0x7E) << 16) | off)
        b = bank & 0x7F
        if b < 0x40:
            if off < 0x2000:
                return ("wram", off)
            if off < 0x8000:
                return ("io", off)
            return ("rom", b * 0x8000 + (off - 0x8000))
        if 0x70 <= b <= 0x7D and off < 0x8000:
            return ("sram", off % len(self.sram))
        if off >= 0x8000:
            return ("rom", b * 0x8000 + (off - 0x8000))
        return ("rom", b * 0x8000 + off)  # LoROM mirrors; only reached by stray reads

    def read(self, addr):
        kind, i = self._decode(addr)
        if kind == "wram":
            return self.wram[i]
        if kind == "rom":
            if not self._fetching:
                self.rom_reads.add(addr & 0xFFFFFF)
            return self.rom[i] if i < len(self.rom) else 0xFF
        if kind == "sram":
            return self.sram[i]
        return self.io_read(i)

    def write(self, addr, v):
        v &= 0xFF
        kind, i = self._decode(addr)
        if kind == "wram":
            self.wram[i] = v
        elif kind == "sram":
            self.sram[i] = v
        elif kind == "io":
            self.io_write(i, v)

    def io_read(self, r):
        if r in (0x2134, 0x2135, 0x2136):
            m7b = self.m7b_last - 0x100 if self.m7b_last & 0x80 else self.m7b_last
            m7a = self.m7a - 0x10000 if self.m7a & 0x8000 else self.m7a
            return ((m7a * m7b) >> (8 * (r - 0x2134))) & 0xFF
        if r == 0x2180:
            v = self.wram[self.wram_port & 0x1FFFF]
            self.wram_port = (self.wram_port + 1) & 0x1FFFF
            return v
        if 0x4300 <= r <= 0x437F:
            return self.dma[(r >> 4) & 7][r & 0xF]
        self.unknown_reads.add(r)
        return self.regs.get(r, 0)

    def io_write(self, r, v):
        self.regs[r] = v
        self.reg_writes.append((r, v))
        if r == 0x211B:
            self.m7a = (v << 8) | self.m7_latch
            self.m7_latch = v
        elif r == 0x211C:
            self.m7b_last = v
            self.m7_latch = v
        elif r == 0x2180:
            self.wram[self.wram_port & 0x1FFFF] = v
            self.wram_port = (self.wram_port + 1) & 0x1FFFF
        elif r == 0x2181:
            self.wram_port = (self.wram_port & 0x1FF00) | v
        elif r == 0x2182:
            self.wram_port = (self.wram_port & 0x100FF) | (v << 8)
        elif r == 0x2183:
            self.wram_port = (self.wram_port & 0x0FFFF) | ((v & 1) << 16)
        elif r == 0x2115:
            if v & 0x0C:
                raise Stop("VMAIN address remapping ($%02X) is not modelled" % v)
            self.vmain = v
        elif r == 0x2116:
            self.vaddr = (self.vaddr & 0xFF00) | v
        elif r == 0x2117:
            self.vaddr = (self.vaddr & 0x00FF) | (v << 8)
        elif r in (0x2118, 0x2119):
            i = ((self.vaddr & 0x7FFF) << 1) | (r - 0x2118)
            self.vram[i] = v
            if self._dma_from_stack:
                self.vram_from_stack.add(i)
            if bool(self.vmain & 0x80) == (r == 0x2119):
                self.vaddr = (self.vaddr + (1, 32, 128, 128)[self.vmain & 3]) & 0xFFFF
        elif r == 0x2121:
            self.cgaddr = v
            self.cglatch = None
        elif r == 0x2122:
            if self.cglatch is None:
                self.cglatch = v
            else:
                self.cgram[self.cgaddr * 2] = self.cglatch
                self.cgram[self.cgaddr * 2 + 1] = v & 0x7F
                self.cgaddr = (self.cgaddr + 1) & 0xFF
                self.cglatch = None
        elif 0x4300 <= r <= 0x437F:
            self.dma[(r >> 4) & 7][r & 0xF] = v
        elif r == 0x420B:
            for ch in range(8):
                if v & (1 << ch):
                    self._run_dma(ch)

    def _run_dma(self, ch):
        c = self.dma[ch]
        params, dest = c[0], c[1]
        a_addr = c[2] | (c[3] << 8)
        bank = c[4]
        size = c[5] | (c[6] << 8)
        if size == 0:
            size = 0x10000
        b_to_a = bool(params & 0x80)
        step = {0: 1, 2: -1}.get((params >> 3) & 3, 0)
        mode = params & 7
        pattern = {0: [0], 1: [0, 1], 2: [0, 0], 3: [0, 0, 1, 1], 4: [0, 1, 2, 3],
                   5: [0, 1, 0, 1], 6: [0, 0], 7: [0, 0, 1, 1]}[mode]
        for n in range(size):
            b = 0x2100 | ((dest + pattern[n % len(pattern)]) & 0xFF)
            a = (bank << 16) | (a_addr & 0xFFFF)
            if b_to_a:
                self.write(a, self.io_read(b))
            else:
                kind, i = self._decode(a)
                self._dma_from_stack = kind == "wram" and 0x0100 <= i <= 0x01FF
                self.io_write(b, self.read(a))
                self._dma_from_stack = False
            a_addr = (a_addr + step) & 0xFFFF
        c[2], c[3] = a_addr & 0xFF, a_addr >> 8
        c[5] = c[6] = 0

    def load_ppu(self, vram, cgram):
        self.vram[:] = vram
        self.cgram[:] = cgram

    # --- helpers ----------------------------------------------------------

    def m8(self):
        return bool(self.p & FLAG_M)

    def x8(self):
        return bool(self.p & FLAG_X)

    def fetch(self):
        self._fetching = True
        v = self.read((self.pb << 16) | self.pc)
        self._fetching = False
        self.pc = (self.pc + 1) & 0xFFFF
        return v

    def fetch16(self):
        lo = self.fetch()
        return lo | (self.fetch() << 8)

    def fetch24(self):
        lo = self.fetch16()
        return lo | (self.fetch() << 16)

    def push8(self, v):
        self.write(self.s, v)
        self.s = (self.s - 1) & 0xFFFF

    def pull8(self):
        self.s = (self.s + 1) & 0xFFFF
        return self.read(self.s)

    def push16(self, v):
        self.push8(v >> 8)
        self.push8(v)

    def pull16(self):
        lo = self.pull8()
        return lo | (self.pull8() << 8)

    def rd(self, addr, wide):
        lo = self.read(addr)
        if not wide:
            return lo
        return lo | (self.read((addr + 1) & 0xFFFFFF) << 8)

    def wr(self, addr, v, wide):
        self.write(addr, v & 0xFF)
        if wide:
            self.write((addr + 1) & 0xFFFFFF, (v >> 8) & 0xFF)

    def set_nz(self, v, wide):
        mask, top = (0xFFFF, 0x8000) if wide else (0xFF, 0x80)
        v &= mask
        self.p = (self.p & ~(FLAG_N | FLAG_Z)) | (FLAG_N if v & top else 0) | (FLAG_Z if v == 0 else 0)

    def setf(self, flag, on):
        self.p = (self.p | flag) if on else (self.p & ~flag)

    def get_a(self):
        return self.a & 0xFF if self.m8() else self.a

    def set_a(self, v):
        if self.m8():
            self.a = (self.a & 0xFF00) | (v & 0xFF)
        else:
            self.a = v & 0xFFFF

    def set_index(self, name, v):
        setattr(self, name, v & (0xFF if self.x8() else 0xFFFF))

    # --- addressing: each returns a 24-bit effective address -----------------

    def dp(self, off):
        return (self.d + off) & 0xFFFF

    def ea(self, mode):
        if mode == "dp":
            return self.dp(self.fetch())
        if mode == "dpx":
            return self.dp(self.fetch() + self.x)
        if mode == "dpy":
            return self.dp(self.fetch() + self.y)
        if mode == "abs":
            return (self.db << 16) | self.fetch16()
        if mode == "absx":
            return ((self.db << 16) + self.fetch16() + self.x) & 0xFFFFFF
        if mode == "absy":
            return ((self.db << 16) + self.fetch16() + self.y) & 0xFFFFFF
        if mode == "long":
            return self.fetch24()
        if mode == "longx":
            return (self.fetch24() + self.x) & 0xFFFFFF
        if mode == "ind":  # (dp)
            p = self.dp(self.fetch())
            return (self.db << 16) | self.rd(p, True)
        if mode == "indx":  # (dp,x)
            p = self.dp(self.fetch() + self.x)
            return (self.db << 16) | self.rd(p, True)
        if mode == "indy":  # (dp),y
            p = self.dp(self.fetch())
            return ((self.db << 16) + self.rd(p, True) + self.y) & 0xFFFFFF
        if mode == "indl":  # [dp]
            p = self.dp(self.fetch())
            return self.rd(p, True) | (self.read((p + 2) & 0xFFFF) << 16)
        if mode == "indly":  # [dp],y
            p = self.dp(self.fetch())
            base = self.rd(p, True) | (self.read((p + 2) & 0xFFFF) << 16)
            return (base + self.y) & 0xFFFFFF
        if mode == "sr":
            return (self.s + self.fetch()) & 0xFFFF
        if mode == "sry":
            p = (self.s + self.fetch()) & 0xFFFF
            return ((self.db << 16) + self.rd(p, True) + self.y) & 0xFFFFFF
        raise ValueError(mode)

    # --- the instruction set -------------------------------------------------

    def adc(self, v):
        wide = not self.m8()
        a = self.get_a()
        c = self.p & FLAG_C
        if self.p & FLAG_D:
            digits = 4 if wide else 2
            res, carry = 0, c
            for i in range(digits):
                s = ((a >> (4 * i)) & 0xF) + ((v >> (4 * i)) & 0xF) + carry
                carry = 1 if s > 9 else 0
                if carry:
                    s += 6
                res |= (s & 0xF) << (4 * i)
            r = res
            top = 0x8000 if wide else 0x80
            self.setf(FLAG_V, (~(a ^ v) & (a ^ r) & top) != 0)
            self.setf(FLAG_C, carry != 0)
        else:
            mask, top = (0xFFFF, 0x8000) if wide else (0xFF, 0x80)
            r = a + v + c
            self.setf(FLAG_V, (~(a ^ v) & (a ^ r) & top) != 0)
            self.setf(FLAG_C, r > mask)
            r &= mask
        self.set_nz(r, wide)
        self.set_a(r)

    def sbc(self, v):
        wide = not self.m8()
        mask = 0xFFFF if wide else 0xFF
        if self.p & FLAG_D:
            a = self.get_a()
            c = self.p & FLAG_C
            digits = 4 if wide else 2
            res, borrow = 0, 1 - c
            for i in range(digits):
                s = ((a >> (4 * i)) & 0xF) - ((v >> (4 * i)) & 0xF) - borrow
                borrow = 1 if s < 0 else 0
                if borrow:
                    s -= 6
                res |= (s & 0xF) << (4 * i)
            top = 0x8000 if wide else 0x80
            self.setf(FLAG_V, ((a ^ v) & (a ^ res) & top) != 0)
            self.setf(FLAG_C, borrow == 0)
            self.set_nz(res, wide)
            self.set_a(res)
        else:
            self.adc(v ^ mask)

    def cmp(self, reg, v, wide):
        mask = 0xFFFF if wide else 0xFF
        r = (reg - v) & 0x1FFFF
        self.setf(FLAG_C, reg >= v)
        self.set_nz(r & mask, wide)

    def branch(self, cond):
        off = self.fetch()
        if cond:
            self.pc = (self.pc + (off - 0x100 if off & 0x80 else off)) & 0xFFFF

    def step(self):
        op = self.fetch()
        self.steps += 1
        m16 = not self.m8()
        x16 = not self.x8()

        # ALU group: ORA AND EOR ADC STA LDA CMP SBC
        alu = {0x00: "ora", 0x20: "and", 0x40: "eor", 0x60: "adc",
               0x80: "sta", 0xA0: "lda", 0xC0: "cmp", 0xE0: "sbc"}
        modes = {0x01: "indx", 0x03: "sr", 0x05: "dp", 0x07: "indl", 0x09: "imm",
                 0x0D: "abs", 0x0F: "long", 0x11: "indy", 0x12: "ind", 0x13: "sry",
                 0x15: "dpx", 0x17: "indly", 0x19: "absy", 0x1D: "absx", 0x1F: "longx"}
        hi, lo = op & 0xE0, op & 0x1F
        if lo in modes and not (op == 0x89):
            name, mode = alu[hi], modes[lo]
            if name == "sta":
                if mode == "imm":
                    raise ValueError("STA #imm")
                self.wr(self.ea(mode), self.get_a(), m16)
                return
            if mode == "imm":
                v = self.fetch16() if m16 else self.fetch()
            else:
                v = self.rd(self.ea(mode), m16)
            a = self.get_a()
            if name == "ora":
                r = a | v
                self.set_nz(r, m16)
                self.set_a(r)
            elif name == "and":
                r = a & v
                self.set_nz(r, m16)
                self.set_a(r)
            elif name == "eor":
                r = a ^ v
                self.set_nz(r, m16)
                self.set_a(r)
            elif name == "adc":
                self.adc(v)
            elif name == "sbc":
                self.sbc(v)
            elif name == "lda":
                self.set_nz(v, m16)
                self.set_a(v)
            elif name == "cmp":
                self.cmp(a, v, m16)
            return

        h = getattr(self, "op_%02X" % op, None)
        if h is None:
            raise ValueError("opcode $%02X at $%02X%04X not implemented" % (op, self.pb, (self.pc - 1) & 0xFFFF))
        h(m16, x16)

    def run(self, entry, max_steps=5_000_000, hooks=None):
        """JSL to `entry` and run until its RTL returns to the sentinel.

        `hooks` maps 24-bit addresses to Python callables run *instead of*
        the code there (the callable must leave the machine as that code's
        return would -- `self.return_rtl()` / `self.return_rts()`). Used to
        stand in for things the oracle cannot run, like a wait for VBlank.
        """
        self.pb, self.pc = entry >> 16, entry & 0xFFFF
        self.push8(0xFF)          # sentinel bank $FF
        self.push16(0xFFFE)       # RTL returns to $FF:FFFF
        return self._run_until(lambda: self.pb == 0xFF and self.pc == 0xFFFF, max_steps, hooks)

    def run_until(self, entry, stop, max_steps=20_000_000, hooks=None):
        """Jump to `entry` (mid-routine is fine) and run until the PC
        reaches the 24-bit address `stop` -- for a loop inside a routine
        whose callers are not being run."""
        self.pb, self.pc = entry >> 16, entry & 0xFFFF
        return self._run_until(lambda: ((self.pb << 16) | self.pc) == stop, max_steps, hooks)

    def run_jsr(self, entry, max_steps=5_000_000, hooks=None):
        """JSR to `entry` (a routine ending in RTS) from its own bank and run
        until it returns to the sentinel $xx:FFFF in that bank."""
        self.pb, self.pc = entry >> 16, entry & 0xFFFF
        bank = self.pb
        self.push16(0xFFFE)       # RTS returns to $bank:FFFF
        return self._run_until(lambda: self.pb == bank and self.pc == 0xFFFF, max_steps, hooks)

    def _run_until(self, done, max_steps, hooks):
        hooks = hooks or {}
        limit = self.steps + max_steps
        while not done():
            h = hooks.get((self.pb << 16) | self.pc)
            if h is not None:
                h(self)
                continue
            self.step()
            if self.steps > limit:
                raise Stop("did not return within %d steps (PC $%02X%04X)" % (max_steps, self.pb, self.pc))
        return self.steps

    def return_rtl(self):
        self.pc = (self.pull16() + 1) & 0xFFFF
        self.pb = self.pull8()

    def return_rts(self):
        self.pc = (self.pull16() + 1) & 0xFFFF


# The rest of the opcode set, attached as methods. Modes for the RMW and
# index-register families are listed explicitly.

def _install():
    M = Machine

    def rmw(fn):
        def make(mode):
            def h(self, m16, x16):
                if mode == "acc":
                    v = self.get_a()
                    r = fn(self, v, m16)
                    self.set_a(r)
                else:
                    ad = self.ea(mode)
                    v = self.rd(ad, m16)
                    r = fn(self, v, m16)
                    self.wr(ad, r, m16)
            return h
        return make

    def asl(self, v, w):
        top = 0x8000 if w else 0x80
        self.setf(FLAG_C, v & top)
        r = (v << 1) & (0xFFFF if w else 0xFF)
        self.set_nz(r, w)
        return r

    def lsr(self, v, w):
        self.setf(FLAG_C, v & 1)
        r = v >> 1
        self.set_nz(r, w)
        return r

    def rol(self, v, w):
        top = 0x8000 if w else 0x80
        c = self.p & FLAG_C
        self.setf(FLAG_C, v & top)
        r = ((v << 1) | c) & (0xFFFF if w else 0xFF)
        self.set_nz(r, w)
        return r

    def ror(self, v, w):
        top = 0x8000 if w else 0x80
        c = self.p & FLAG_C
        self.setf(FLAG_C, v & 1)
        r = (v >> 1) | (top if c else 0)
        self.set_nz(r, w)
        return r

    def inc(self, v, w):
        r = (v + 1) & (0xFFFF if w else 0xFF)
        self.set_nz(r, w)
        return r

    def dec(self, v, w):
        r = (v - 1) & (0xFFFF if w else 0xFF)
        self.set_nz(r, w)
        return r

    def tsb(self, v, w):
        a = self.get_a()
        self.setf(FLAG_Z, (a & v) == 0)
        return v | a

    def trb(self, v, w):
        a = self.get_a()
        self.setf(FLAG_Z, (a & v) == 0)
        return v & ~a & (0xFFFF if w else 0xFF)

    table = {
        asl: {0x0A: "acc", 0x06: "dp", 0x16: "dpx", 0x0E: "abs", 0x1E: "absx"},
        lsr: {0x4A: "acc", 0x46: "dp", 0x56: "dpx", 0x4E: "abs", 0x5E: "absx"},
        rol: {0x2A: "acc", 0x26: "dp", 0x36: "dpx", 0x2E: "abs", 0x3E: "absx"},
        ror: {0x6A: "acc", 0x66: "dp", 0x76: "dpx", 0x6E: "abs", 0x7E: "absx"},
        inc: {0x1A: "acc", 0xE6: "dp", 0xF6: "dpx", 0xEE: "abs", 0xFE: "absx"},
        dec: {0x3A: "acc", 0xC6: "dp", 0xD6: "dpx", 0xCE: "abs", 0xDE: "absx"},
        tsb: {0x04: "dp", 0x0C: "abs"},
        trb: {0x14: "dp", 0x1C: "abs"},
    }
    for fn, ops in table.items():
        for op, mode in ops.items():
            setattr(M, "op_%02X" % op, rmw(fn)(mode))

    # BIT
    def bit(mode):
        def h(self, m16, x16):
            if mode == "imm":
                v = self.fetch16() if m16 else self.fetch()
                self.setf(FLAG_Z, (self.get_a() & v) == 0)
                return
            v = self.rd(self.ea(mode), m16)
            top = 0x8000 if m16 else 0x80
            self.setf(FLAG_Z, (self.get_a() & v) == 0)
            self.setf(FLAG_N, v & top)
            self.setf(FLAG_V, v & (top >> 1))
        return h
    for op, mode in {0x89: "imm", 0x24: "dp", 0x34: "dpx", 0x2C: "abs", 0x3C: "absx"}.items():
        setattr(M, "op_%02X" % op, bit(mode))

    # index loads/stores/compares
    def ld(reg, mode):
        def h(self, m16, x16):
            v = (self.fetch16() if x16 else self.fetch()) if mode == "imm" else self.rd(self.ea(mode), x16)
            self.set_nz(v, x16)
            setattr(self, reg, v)
        return h

    def st(reg, mode):
        def h(self, m16, x16):
            self.wr(self.ea(mode), getattr(self, reg), x16)
        return h

    def cp(reg, mode):
        def h(self, m16, x16):
            v = (self.fetch16() if x16 else self.fetch()) if mode == "imm" else self.rd(self.ea(mode), x16)
            self.cmp(getattr(self, reg), v, x16)
        return h

    for op, mode in {0xA2: "imm", 0xA6: "dp", 0xB6: "dpy", 0xAE: "abs", 0xBE: "absy"}.items():
        setattr(M, "op_%02X" % op, ld("x", mode))
    for op, mode in {0xA0: "imm", 0xA4: "dp", 0xB4: "dpx", 0xAC: "abs", 0xBC: "absx"}.items():
        setattr(M, "op_%02X" % op, ld("y", mode))
    for op, mode in {0x86: "dp", 0x96: "dpy", 0x8E: "abs"}.items():
        setattr(M, "op_%02X" % op, st("x", mode))
    for op, mode in {0x84: "dp", 0x94: "dpx", 0x8C: "abs"}.items():
        setattr(M, "op_%02X" % op, st("y", mode))
    for op, mode in {0xE0: "imm", 0xE4: "dp", 0xEC: "abs"}.items():
        setattr(M, "op_%02X" % op, cp("x", mode))
    for op, mode in {0xC0: "imm", 0xC4: "dp", 0xCC: "abs"}.items():
        setattr(M, "op_%02X" % op, cp("y", mode))

    def stz(mode):
        def h(self, m16, x16):
            self.wr(self.ea(mode), 0, m16)
        return h
    for op, mode in {0x64: "dp", 0x74: "dpx", 0x9C: "abs", 0x9E: "absx"}.items():
        setattr(M, "op_%02X" % op, stz(mode))

    # branches
    conds = {0x10: lambda s: not s.p & FLAG_N, 0x30: lambda s: s.p & FLAG_N,
             0x50: lambda s: not s.p & FLAG_V, 0x70: lambda s: s.p & FLAG_V,
             0x90: lambda s: not s.p & FLAG_C, 0xB0: lambda s: s.p & FLAG_C,
             0xD0: lambda s: not s.p & FLAG_Z, 0xF0: lambda s: s.p & FLAG_Z,
             0x80: lambda s: True}
    for op, c in conds.items():
        setattr(M, "op_%02X" % op, (lambda c: lambda self, m, x: self.branch(c(self)))(c))

    def brl(self, m, x):
        off = self.fetch16()
        self.pc = (self.pc + (off - 0x10000 if off & 0x8000 else off)) & 0xFFFF
    M.op_82 = brl

    # jumps and calls
    def jmp_abs(self, m, x):
        self.pc = self.fetch16()
    def jmp_long(self, m, x):
        t = self.fetch24()
        self.pb, self.pc = t >> 16, t & 0xFFFF
    def jmp_ind(self, m, x):
        p = self.fetch16()
        self.pc = self.rd(p, True)
    def jmp_indx(self, m, x):
        p = (self.fetch16() + self.x) & 0xFFFF
        self.pc = self.rd((self.pb << 16) | p, True)
    def jml_ind(self, m, x):
        p = self.fetch16()
        t = self.rd(p, True) | (self.read((p + 2) & 0xFFFF) << 16)
        self.pb, self.pc = t >> 16, t & 0xFFFF
    def jsr(self, m, x):
        t = self.fetch16()
        self.push16((self.pc - 1) & 0xFFFF)
        self.pc = t
    def jsr_indx(self, m, x):
        p = (self.fetch16() + self.x) & 0xFFFF
        self.push16((self.pc - 1) & 0xFFFF)
        self.pc = self.rd((self.pb << 16) | p, True)
    def jsl(self, m, x):
        t = self.fetch24()
        self.push8(self.pb)
        self.push16((self.pc - 1) & 0xFFFF)
        self.pb, self.pc = t >> 16, t & 0xFFFF
    def rts(self, m, x):
        self.pc = (self.pull16() + 1) & 0xFFFF
    def rtl(self, m, x):
        self.pc = (self.pull16() + 1) & 0xFFFF
        self.pb = self.pull8()
    def rti(self, m, x):
        raise Stop("RTI")
    M.op_4C, M.op_5C, M.op_6C, M.op_7C, M.op_DC = jmp_abs, jmp_long, jmp_ind, jmp_indx, jml_ind
    M.op_20, M.op_FC, M.op_22, M.op_60, M.op_6B, M.op_40 = jsr, jsr_indx, jsl, rts, rtl, rti

    # flags / modes
    def rep(self, m, x):
        self.p &= ~self.fetch()
        self._fix_index()
    def sep(self, m, x):
        self.p |= self.fetch()
        self._fix_index()
    def fix(self):
        if self.x8():
            self.x &= 0xFF
            self.y &= 0xFF
    M._fix_index = fix
    M.op_C2, M.op_E2 = rep, sep
    for op, flag, on in ((0x18, FLAG_C, 0), (0x38, FLAG_C, 1), (0x58, FLAG_I, 0), (0x78, FLAG_I, 1),
                         (0xB8, FLAG_V, 0), (0xD8, FLAG_D, 0), (0xF8, FLAG_D, 1)):
        setattr(M, "op_%02X" % op, (lambda f, o: lambda self, m, x: self.setf(f, o))(flag, on))
    M.op_FB = lambda self, m, x: None  # XCE: native mode is assumed throughout
    M.op_EA = lambda self, m, x: None  # NOP
    M.op_42 = lambda self, m, x: self.fetch()  # WDM
    def stop(self, m, x):
        raise Stop("STP/WAI at $%02X%04X" % (self.pb, (self.pc - 1) & 0xFFFF))
    M.op_DB = M.op_CB = stop

    # stack
    def pha(self, m, x):
        (self.push16 if m else self.push8)(self.get_a())
    def pla(self, m, x):
        v = self.pull16() if m else self.pull8()
        self.set_nz(v, m)
        self.set_a(v)
    def phx(self, m, x):
        (self.push16 if x else self.push8)(self.x)
    def plx(self, m, x):
        v = self.pull16() if x else self.pull8()
        self.set_nz(v, x)
        self.x = v
    def phy(self, m, x):
        (self.push16 if x else self.push8)(self.y)
    def ply(self, m, x):
        v = self.pull16() if x else self.pull8()
        self.set_nz(v, x)
        self.y = v
    def php(self, m, x):
        self.push8(self.p)
    def plp(self, m, x):
        self.p = self.pull8()
        self._fix_index()
    def phb(self, m, x):
        self.push8(self.db)
    def plb(self, m, x):
        self.db = self.pull8()
        self.set_nz(self.db, False)
    def phk(self, m, x):
        self.push8(self.pb)
    def phd(self, m, x):
        self.push16(self.d)
    def pld(self, m, x):
        self.d = self.pull16()
        self.set_nz(self.d, True)
    def pea(self, m, x):
        self.push16(self.fetch16())
    def pei(self, m, x):
        self.push16(self.rd(self.dp(self.fetch()), True))
    def per(self, m, x):
        off = self.fetch16()
        self.push16((self.pc + off) & 0xFFFF)
    M.op_48, M.op_68, M.op_DA, M.op_FA, M.op_5A, M.op_7A = pha, pla, phx, plx, phy, ply
    M.op_08, M.op_28, M.op_8B, M.op_AB, M.op_4B, M.op_0B, M.op_2B = php, plp, phb, plb, phk, phd, pld
    M.op_F4, M.op_D4, M.op_62 = pea, pei, per

    # transfers
    def t(src, dst, width):
        def h(self, m, x):
            v = getattr(self, src)
            w = {"m": m, "x": x, "16": True}[width]
            if dst == "a":
                if w:
                    self.a = v & 0xFFFF
                else:
                    self.a = (self.a & 0xFF00) | (v & 0xFF)
                self.set_nz(v, w)
            else:
                v &= 0xFFFF if w else 0xFF
                setattr(self, dst, v)
                self.set_nz(v, w)
        return h
    M.op_AA = t("a", "x", "x")
    M.op_A8 = t("a", "y", "x")
    M.op_8A = t("x", "a", "m")
    M.op_98 = t("y", "a", "m")
    M.op_9B = t("x", "y", "x")
    M.op_BB = t("y", "x", "x")
    def tsx(self, m, x):
        self.x = self.s & (0xFFFF if x else 0xFF)
        self.set_nz(self.x, x)
    def txs(self, m, x):
        self.s = self.x
    def tcs(self, m, x):
        self.s = self.a
    def tsc(self, m, x):
        self.a = self.s
        self.set_nz(self.a, True)
    def tcd(self, m, x):
        self.d = self.a
        self.set_nz(self.d, True)
    def tdc(self, m, x):
        self.a = self.d
        self.set_nz(self.a, True)
    def xba(self, m, x):
        self.a = ((self.a & 0xFF) << 8) | (self.a >> 8)
        self.set_nz(self.a & 0xFF, False)
    M.op_BA, M.op_9A, M.op_1B, M.op_3B, M.op_5B, M.op_7B, M.op_EB = tsx, txs, tcs, tsc, tcd, tdc, xba

    def inx(self, m, x):
        self.x = (self.x + 1) & (0xFFFF if x else 0xFF)
        self.set_nz(self.x, x)
    def dex(self, m, x):
        self.x = (self.x - 1) & (0xFFFF if x else 0xFF)
        self.set_nz(self.x, x)
    def iny(self, m, x):
        self.y = (self.y + 1) & (0xFFFF if x else 0xFF)
        self.set_nz(self.y, x)
    def dey(self, m, x):
        self.y = (self.y - 1) & (0xFFFF if x else 0xFF)
        self.set_nz(self.y, x)
    M.op_E8, M.op_CA, M.op_C8, M.op_88 = inx, dex, iny, dey

    def mvn(self, m, x):
        dst, src = self.fetch(), self.fetch()
        while True:
            self.write((dst << 16) | self.y, self.read((src << 16) | self.x))
            self.x = (self.x + 1) & 0xFFFF
            self.y = (self.y + 1) & 0xFFFF
            self.a = (self.a - 1) & 0xFFFF
            if self.a == 0xFFFF:
                break
        self.db = dst
    def mvp(self, m, x):
        dst, src = self.fetch(), self.fetch()
        while True:
            self.write((dst << 16) | self.y, self.read((src << 16) | self.x))
            self.x = (self.x - 1) & 0xFFFF
            self.y = (self.y - 1) & 0xFFFF
            self.a = (self.a - 1) & 0xFFFF
            if self.a == 0xFFFF:
                break
        self.db = dst
    M.op_54, M.op_44 = mvn, mvp


_install()


def load_rom(path):
    data = open(path, "rb").read()
    if len(data) % 1024 == 512:
        data = data[512:]
    return data
