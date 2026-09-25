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
import hashlib
import multiprocessing
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "Tools", "Smb2uIndex"))
import cpu65816  # noqa: E402

ROM = open(glob.glob(os.path.join(REPO, "rom", "*.sfc"))[0], "rb").read()
# The cartridge-side cache's key: the ROM, the interpreter, and this
# version (bump it when run_cartridge's setup of a state changes).
CACHE_VERSION = b"2"
ROM_KEY = hashlib.sha1(ROM).digest() + hashlib.sha1(open(cpu65816.__file__, "rb").read()).digest() + CACHE_VERSION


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
        self.mul_a = 0xFF
        self.dividend = 0xFFFF
        self.math = [0, 0, 0, 0]

    def io_read(self, r):
        if 0x2140 <= r <= 0x2143:
            return self.apu[r - 0x2140]
        if 0x4218 <= r <= 0x421F:
            return self.joy[r - 0x4218]
        if r == 0x4212:
            return 0x40
        if r in (0x4210, 0x4211):
            return 0x80
        # The CPU's math unit, which the interpreter leaves out: $4214/$4215
        # RDDIV, $4216/$4217 RDMPY (see io_write).
        if 0x4214 <= r <= 0x4217:
            return self.math[r - 0x4214]
        return super().io_read(r)

    def io_write(self, r, v):
        if not self.in_dma:
            self.cpu_writes.append((r, v))
        # $4202/$4203: an unsigned 8x8 multiply into $4216/$4217 ($4214/
        # $4215 take the multiplier, as libSoup and the hardware do); $4204-$4206: a 16/8 divide.
        if r == 0x4202:
            self.mul_a = v
        elif r == 0x4203:
            product = self.mul_a * v
            self.math = [v, 0, product & 0xFF, product >> 8]  # RDDIV takes the multiplier
        elif r == 0x4204:
            self.dividend = (self.dividend & 0xFF00) | v
        elif r == 0x4205:
            self.dividend = (self.dividend & 0x00FF) | (v << 8)
        elif r == 0x4206:
            q, rem = (self.dividend // v, self.dividend % v) if v else (0xFFFF, self.dividend)
            self.math = [q & 0xFF, q >> 8, rem & 0xFF, rem >> 8]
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


def run_cartridge(d):
    """The cartridge's side of state `d`: WRAM, VRAM, CGRAM, OAM and the
    ordered register writes after its routine, or the oracle's stop. Cached
    in `d` (cart_*) under a hash of everything the run reads, so a rerun
    after a port-side change re-runs only the comparison."""
    key = hashlib.sha1()
    for name in ("kind.txt", "io.bin", "pre_wram.bin", "pre_vram.bin", "pre_cgram.bin", "pre_oam.bin"):
        key.update(load(d, name))
    if os.path.exists(os.path.join(d, "vmain.txt")):
        key.update(load(d, "vmain.txt"))
    key.update(ROM_KEY)
    key = key.hexdigest()
    cache = os.path.join(d, "cart_key.txt")
    if os.path.exists(cache) and open(cache).read() == key:
        if os.path.exists(os.path.join(d, "cart_stop.txt")):
            return None, open(os.path.join(d, "cart_stop.txt")).read()
        writes = [tuple(int(v, 16) for v in line.split()) for line in load(d, "cart_writes.txt").decode().splitlines()]
        return (load(d, "cart_wram.bin"), load(d, "cart_vram.bin"), load(d, "cart_cgram.bin"),
                load(d, "cart_oam.bin"), writes, load(d, "cart_unknown.txt").decode().split(),
                load(d, "cart_sram.bin") if os.path.exists(os.path.join(d, "cart_sram.bin")) else None), None
    kind_line = load(d, "kind.txt").decode().split()
    kind = kind_line[0]
    io = load(d, "io.bin")
    m = Oracle(io, ROM, wram=load(d, "pre_wram.bin"), sram=io[12 + 128:12 + 128 + 0x2000])
    m.load_ppu(load(d, "pre_vram.bin"), load(d, "pre_cgram.bin"))
    m.oam = bytearray(load(d, "pre_oam.bin"))
    # VMAIN ($2115) is write-only, so a state carries it apart: vmain.txt
    # (hex), which the generators write and the probe's replay restores.
    if os.path.exists(os.path.join(d, "vmain.txt")):
        m.vmain = int(load(d, "vmain.txt").decode().split()[0], 16)
    for ch in range(8):
        m.dma[ch][:] = io[12 + ch * 16:12 + ch * 16 + 16]
    m.p |= cpu65816.FLAG_M | cpu65816.FLAG_X
    m.d = m.db = 0
    saved = bytes(m.wram[0:2])
    stop = None
    try:
        if kind == "vblank":
            m.run(0x20F000)
            m.wram[0:2] = saved
        elif kind == "irq":
            m.run(0x20F304)
        else:
            # "routine ADDR rts|rtl [HOOK ...]": main code, so DB = $21
            # (SMB3_MainDataBank). Each hook is one of the port's stubs,
            # run as an immediate return on the cartridge side too.
            m.db = 0x21
            # Y enters as the old $03: SMB3_ExecutePtr saves the caller's Y
            # there, and Game's routines do not carry register values
            # between routines, so they leave $03 alone.
            m.y = m.wram[0x03]
            entry, ret = int(kind_line[1], 16), kind_line[2]
            # "A=xx" / "X=xx" / "Y=xx": the entry registers (8-bit), for the
            # routines that take them (Y otherwise enters as $03, X as 0).
            # "L:xxxxxx": a hook that returns with RTL (a JSL'd stub); a
            # bare address returns with RTS. "exact": compare $03 too.
            hooks = {}
            for tok in kind_line[3:]:
                if tok.startswith("A="):
                    m.a = int(tok[2:], 16)
                elif tok.startswith("X="):
                    m.x = int(tok[2:], 16)
                elif tok.startswith("Y="):
                    m.y = int(tok[2:], 16)
                elif tok.startswith("L:"):
                    hooks[int(tok[2:], 16)] = lambda mm: mm.return_rtl()
                elif tok != "exact":
                    hooks[int(tok, 16)] = lambda mm: mm.return_rts()
            if ret == "rtl":
                m.run(entry, max_steps=100_000_000, hooks=hooks)
            else:
                m.run_jsr(entry, max_steps=100_000_000, hooks=hooks)
    except (cpu65816.Stop, ValueError, KeyError, IndexError) as e:
        stop = str(e)
    for name in ("cart_stop.txt", "cart_wram.bin"):
        if os.path.exists(os.path.join(d, name)):
            os.remove(os.path.join(d, name))
    if stop is not None:
        open(os.path.join(d, "cart_stop.txt"), "w").write(stop)
        open(cache, "w").write(key)
        return None, stop
    unknown = ["$%04X" % r for r in sorted(m.unknown_reads) if not 0x4300 <= r <= 0x437F]
    for name, data in (("cart_wram.bin", m.wram), ("cart_vram.bin", m.vram), ("cart_cgram.bin", m.cgram),
                       ("cart_oam.bin", m.oam), ("cart_sram.bin", m.sram)):
        open(os.path.join(d, name), "wb").write(bytes(data))
    open(os.path.join(d, "cart_writes.txt"), "w").write("".join("%04X %02X\n" % w for w in m.cpu_writes))
    open(os.path.join(d, "cart_unknown.txt"), "w").write(" ".join(unknown))
    # The VMAIN the routine left, so a generator can carry it into the next
    # state (the register is write-only, so the dumps cannot).
    open(os.path.join(d, "cart_vmain.txt"), "w").write("%02X\n" % m.vmain)
    open(cache, "w").write(key)
    return (bytes(m.wram), bytes(m.vram), bytes(m.cgram), bytes(m.oam), list(m.cpu_writes), unknown,
            bytes(m.sram)), None


def check_one(d):
    """One state: (name, verdict, report lines). The verdict is "IDENTICAL",
    "DIFFER", "STOP" or "SKIP" (the port run reached an untranslated
    routine, named in untranslated.txt)."""
    name = os.path.basename(d)
    kind_line = load(d, "kind.txt").decode().split()
    kind = kind_line[0]
    out = []
    ut = os.path.join(d, "untranslated.txt")
    if os.path.exists(ut) and open(ut).read().strip():
        if PRIME:
            run_cartridge(d)
        return name, "SKIP", ["%-34s SKIP  (the port reached %s)" % (name, open(ut).read().strip())]
    cart, stop = run_cartridge(d)
    if stop is not None:
        return name, "STOP", ["%-34s STOP %s" % (name, stop)]
    wram, vram, cgram, oam, writes, unknown, sram = cart
    # $03 in routine states: SMB3_ExecutePtr saves the caller's Y there, and
    # Game's own routines do not carry register values between routines (see
    # Game::ExecutePtrAbsoluteScratch), so $03 is excused -- except in
    # "exact" states (the register-level units), which write it.
    exact = "exact" in kind_line
    if kind == "routine" and not exact:
        masked = lambda i: 0x01C0 <= i <= 0x01FF or i == 0x03
    else:
        masked = lambda i: 0x01C0 <= i <= 0x01FF
    good = True
    for label, c, p, skip in (("WRAM", wram, load(d, "post_wram.bin"), masked),
                              ("VRAM", vram, load(d, "post_vram.bin"), lambda i: False),
                              ("CGRAM", cgram, load(d, "post_cgram.bin"), lambda i: False),
                              ("OAM", oam, load(d, "post_oam.bin"), lambda i: False),
                              # SRAM, where both sides have it (caches and
                              # port dumps from before 2026-09-25 do not).
                              ("SRAM", sram or b"", load(d, "post_sram.bin")
                               if sram is not None and os.path.exists(os.path.join(d, "post_sram.bin")) else b"",
                               lambda i: False)):
        bad = [i for i in range(min(len(c), len(p))) if c[i] != p[i] and not skip(i)]
        if bad:
            good = False
            out.append("    %s: %d bytes differ; first: %s" % (label, len(bad), ", ".join(
                "$%05X cartridge %02X port %02X" % (i, c[i], p[i]) for i in bad[:6])))
    port = [tuple(int(v, 16) for v in line.split()) for line in load(d, "trace.txt").decode().splitlines()]
    if port != writes:
        good = False
        i = next((k for k in range(min(len(port), len(writes))) if port[k] != writes[k]), min(len(port), len(writes)))
        out.append("    register writes: cartridge %d, port %d; first difference at #%d: cartridge %s, port %s" % (
            len(writes), len(port), i, "$%04X=%02X" % writes[i] if i < len(writes) else "-",
            "$%04X=%02X" % port[i] if i < len(port) else "-"))
    out.insert(0, "%-34s %-7s %4d register writes  %s%s" % (
        name, kind, len(writes), "IDENTICAL" if good else "DIFFER",
        ("  (unmodelled reads: %s)" % ", ".join(unknown)) if unknown else ""))
    return name, "IDENTICAL" if good else "DIFFER", out


def check_states(root):
    dirs = sorted(glob.glob(os.path.join(root, "vb_*")) + glob.glob(os.path.join(root, "rt_*")))
    if len(dirs) > 8:
        with multiprocessing.Pool() as pool:
            results = pool.map(check_one, dirs, chunksize=1)
    else:
        results = [check_one(d) for d in dirs]
    counts = {}
    for name, verdict, lines in results:
        counts[verdict] = counts.get(verdict, 0) + 1
        for line in lines:
            print(line)
    print("states: " + ", ".join("%d %s" % (n, v) for v, n in sorted(counts.items())))
    return not (counts.get("DIFFER") or counts.get("STOP"))


# --prime: run (and cache) the cartridge's side of every state, skipped
# ones included, so a later check only compares.
PRIME = "--prime" in sys.argv


def main():
    args = [a for a in sys.argv[1:] if a != "--prime"]
    if len(args) != 1:
        sys.exit(__doc__)
    root = args[0]
    ok = check_decompressor(root)
    ok &= check_states(root)
    print("ORACLE: PASS" if ok else "ORACLE: FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
