#!/usr/bin/env python3
"""Check the SMB3 port against the cartridge's own code.

    Tools/Smb3Probe/Smb3Probe --oracle-dump D     (writes D)
    py -3.13 Tools/Smb3Probe/oracle_check.py D

Two checks, over what `Smb3Probe --oracle-dump` writes:

1. The decompressor (SMB3_GraphicsDecompressionRoutines_Main, $20A1BE):
   each decomp_XXXXXX.bin (the port's output for the compressed data at
   $XXXXXX) against an independent Python model of the format, and against
   the cartridge's own $20A1BE run on the 65816 oracle.
2. The VBlank ($20F000) and IRQ ($20F304) routines: from each vb_*/ state,
   the cartridge's routine runs on the oracle and must leave WRAM, VRAM,
   CGRAM and OAM exactly as the port did, **and** make exactly the same CPU
   register writes in the same order. rt_*/ states (`--oracle-title`) do the
   same for single routines, entered as main code (DB = $21) (the port's are Game's
   DebugTraceRegisterWrites log; DMA transfers' own data writes are left
   out on both sides).

The oracle is Tools/Smb2uIndex/cpu65816.py, the SMB2U port's 65816
interpreter, imported read-only; it is never part of the port. The entry
state is the shell's NMI/IRQ wrappers' (D = $0000, DB = $00, 8-bit A/X/Y),
and the VBlank wrapper's save/restore of $00-$01 is emulated around it. The
oracle's own stack sits at $01xx, so $01C0-$01FF is not compared.
"""
import glob
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "Tools", "Smb2uIndex"))
import cpu65816  # noqa: E402

ROM = open(glob.glob(os.path.join(REPO, "rom", "*.sfc"))[0], "rb").read()


# --- the decompressor ----------------------------------------------------------------

def lorom(addr):
    return ((addr >> 16) & 0x7F) * 0x8000 + (addr & 0x7FFF)


def decompress_model(addr):
    """The format, from the listing (line 110181), written independently of
    the C++: $FF ends; top bits 111 are a long command (three bits of
    command, a 10-bit length - 1); otherwise three bits of command and a
    5-bit length - 1. 000 literal, 001 repeat a byte, 010 alternate two
    bytes, 011 an increasing run, 1xx copy from a big-endian offset into the
    output. The source steps through LoRom (past $xxFFFF to the next bank's
    $8000)."""
    pos = [addr]

    def byte():
        v = ROM[lorom(pos[0])]
        lo, bank = (pos[0] & 0xFFFF) + 1, pos[0] >> 16
        if lo == 0x10000:
            lo, bank = 0x8000, bank + 1
        pos[0] = (bank << 16) | lo
        return v

    out = bytearray()
    while True:
        cmd = byte()
        if cmd == 0xFF:
            return bytes(out), pos[0]
        if cmd >> 5 == 7:
            op, length = (cmd >> 2) & 7, (((cmd & 3) << 8) | byte()) + 1
        else:
            op, length = cmd >> 5, (cmd & 0x1F) + 1
        if op == 0:
            out += bytes(byte() for _ in range(length))
        elif op == 1:
            out += bytes([byte()]) * length
        elif op == 2:
            a, b = byte(), byte()
            out += bytes(a if i % 2 == 0 else b for i in range(length))
        elif op == 3:
            v = byte()
            out += bytes((v + i) & 0xFF for i in range(length))
        else:
            offset = (byte() << 8) | byte()
            for i in range(length):
                out.append(out[offset + i])


def check_decompressor(root):
    ok = True
    for path in sorted(glob.glob(os.path.join(root, "decomp_*.bin"))):
        src = int(os.path.basename(path)[7:13], 16)
        port = open(path, "rb").read()
        model, end = decompress_model(src)
        m = cpu65816.Machine(ROM)
        m.p |= cpu65816.FLAG_M | cpu65816.FLAG_X
        m.a, m.x, m.y, m.db = src & 0xFF, (src >> 8) & 0xFF, src >> 16, 0x21
        m.run(0x20A1BE)
        cart = bytes(m.wram[0x1A500:0x1A500 + len(port)])
        cart_end = (m.wram[0x0A] << 16) | (m.wram[0x09] << 8) | m.wram[0x08]
        tail_clean = not any(m.wram[0x1A500 + len(port):0x1A500 + len(port) + 16])
        good = model == port and cart == port and tail_clean and cart_end == end
        ok &= good
        print("decompress $%06X: %5d bytes, source ends $%06X  model %s, cartridge %s" % (
            src, len(port), end, "same" if model == port else "DIFFERS",
            "same" if cart == port and tail_clean and cart_end == end else "DIFFERS"))
    return ok


# --- the VBlank and IRQ ----------------------------------------------------------------

class Oracle(cpu65816.Machine):
    """The interpreter, plus what the SMB3 routines read that it does not
    model: the APU ports' echo and the joypads (as the port saw them), $4212
    in HBlank (so every `BIT $4212 / BVC -` falls through, as the port's
    WaitForHBlank does outside a frame), $4211/$4210 flagged, and OAM rebuilt
    from $2102-$2104. CPU register writes are logged apart from DMA's."""

    def __init__(self, io, *a, **k):
        super().__init__(*a, **k)
        self.apu, self.joy = io[0:4], io[4:12]
        self.cpu_writes = []
        self.in_dma = False
        self.oam = None
        self.oam_addr = 0

    def io_read(self, r):
        if 0x2140 <= r <= 0x2143:
            return self.apu[r - 0x2140]
        if 0x4218 <= r <= 0x421F:
            return self.joy[r - 0x4218]
        if r == 0x4212:
            return 0x40
        if r in (0x4210, 0x4211):
            return 0x80
        return super().io_read(r)

    def io_write(self, r, v):
        if not self.in_dma:
            self.cpu_writes.append((r, v))
        if r == 0x2102:
            self.oam_addr = (self.oam_addr & 0x200) | (v << 1)
        elif r == 0x2103:
            self.oam_addr = ((v & 1) << 9) | (self.oam_addr & 0x1FE)
        elif r == 0x2104:
            self.oam[self.oam_addr % 0x220] = v
            self.oam_addr = (self.oam_addr + 1) & 0x3FF
        super().io_write(r, v)

    def _run_dma(self, ch):
        self.in_dma = True
        try:
            super()._run_dma(ch)
        finally:
            self.in_dma = False


def load(d, name):
    return open(os.path.join(d, name), "rb").read()


def compare(name, cart, port, skip=lambda i: False):
    bad = [i for i in range(min(len(cart), len(port))) if cart[i] != port[i] and not skip(i)]
    if bad:
        print("    %s: %d bytes differ; first: %s" % (name, len(bad), ", ".join(
            "$%05X cartridge %02X port %02X" % (i, cart[i], port[i]) for i in bad[:6])))
    return not bad


def check_states(root):
    ok = True
    for d in sorted(glob.glob(os.path.join(root, "vb_*")) + glob.glob(os.path.join(root, "rt_*"))):
        kind_line = load(d, "kind.txt").decode().split()
        kind = kind_line[0]
        io = load(d, "io.bin")
        m = Oracle(io, ROM, wram=load(d, "pre_wram.bin"), sram=io[12 + 128:12 + 128 + 0x2000])
        m.load_ppu(load(d, "pre_vram.bin"), load(d, "pre_cgram.bin"))
        m.oam = bytearray(load(d, "pre_oam.bin"))
        for ch in range(8):
            m.dma[ch][:] = io[12 + ch * 16:12 + ch * 16 + 16]
        m.p |= cpu65816.FLAG_M | cpu65816.FLAG_X
        m.d = m.db = 0
        saved = bytes(m.wram[0:2])
        try:
            if kind == "vblank":
                m.run(0x20F000)
                m.wram[0:2] = saved
            elif kind == "irq":
                m.run(0x20F304)
            else:
                # "routine ADDR rts|rtl [HOOK ...]": main code, so DB = $21
                # (SMB3_MainDataBank). Each hook is one of the port's stubs,
                # run as an immediate RTS on the cartridge side too.
                m.db = 0x21
                # Y enters as the old $03: SMB3_ExecutePtr saves the caller's Y
                # there, and the port does not carry register values between
                # routines, so it leaves $03 alone. This makes STY $03 a no-op.
                m.y = m.wram[0x03]
                entry, ret = int(kind_line[1], 16), kind_line[2]
                hooks = {int(h, 16): (lambda mm: mm.return_rts()) for h in kind_line[3:]}
                if ret == "rtl":
                    m.run(entry, hooks=hooks)
                else:
                    m.run_jsr(entry, hooks=hooks)
        except cpu65816.Stop as e:
            print("%-34s STOP %s" % (os.path.basename(d), e))
            ok = False
            continue
        # $03 in routine states: SMB3_ExecutePtr saves the caller's Y there,
        # and the port does not carry register values between routines (see
        # Game::ExecutePtrAbsoluteScratch). Nothing reads $03 before
        # rewriting it; it is the one byte excused.
        masked = (lambda i: 0x01C0 <= i <= 0x01FF or i == 0x03) if kind == "routine" else                  (lambda i: 0x01C0 <= i <= 0x01FF)
        good = compare("WRAM", m.wram, load(d, "post_wram.bin"), masked)
        good &= compare("VRAM", m.vram, load(d, "post_vram.bin"))
        good &= compare("CGRAM", m.cgram, load(d, "post_cgram.bin"))
        good &= compare("OAM", m.oam, load(d, "post_oam.bin"))
        port = [tuple(int(x, 16) for x in line.split()) for line in load(d, "trace.txt").decode().splitlines()]
        if port != m.cpu_writes:
            good = False
            i = next((k for k in range(min(len(port), len(m.cpu_writes))) if port[k] != m.cpu_writes[k]),
                     min(len(port), len(m.cpu_writes)))
            print("    register writes: cartridge %d, port %d; first difference at #%d: cartridge %s, port %s" % (
                len(m.cpu_writes), len(port), i,
                "$%04X=%02X" % m.cpu_writes[i] if i < len(m.cpu_writes) else "-",
                "$%04X=%02X" % port[i] if i < len(port) else "-"))
        unknown = sorted(r for r in m.unknown_reads if not 0x4300 <= r <= 0x437F)
        print("%-34s %-7s %4d register writes  %s%s" % (
            os.path.basename(d), kind, len(m.cpu_writes), "IDENTICAL" if good else "DIFFER",
            ("  (unmodelled reads: %s)" % ", ".join("$%04X" % r for r in unknown)) if unknown else ""))
        ok &= good
    return ok


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    root = sys.argv[1]
    ok = check_decompressor(root)
    ok &= check_states(root)
    print("ORACLE: PASS" if ok else "ORACLE: FAIL")
    sys.exit(0 if ok else 1)


main()
