#!/usr/bin/env python3
"""Generate SMB3's C++ address and constant headers from the disassembly.

    py -3.13 Tools/Smb3Index/gen_defs.py

Writes Source/Games/SMB3/Generated/Defs.h. Why generate rather than
transcribe: SMBLL's M1 lost two of its five real bugs to hand-copied
addresses ($701FF2 for $701FF3's neighbour, `$701FF7` for `$700007`), and
SMB3's RAM map is 1,339 lines with named structs. Forked from
Tools/Smb2uIndex/gen_defs.py. Whether SMB3 also keeps its RAM in Bus WRAM,
as SMB2U does, is docs/SMB3_PORT_PLAN.md section 4's open question; these
constants are needed either way. Values go through asarmath -- textual defines,
left-to-right arithmetic -- exactly as the assembler computes them.

Namespaces (all inside Games::SMB3):
  Ram::    !RAM_SMB3_<Name>        -> Ram::<Name>          (WRAM address)
  Smas::   !RAM_SMAS_* / !SRAM_SMAS_* the shell RAM/SRAM SMB3 reaches into
  Def::    !Define_SMB3_<Name>     -> Def::<Name>          (IDs, constants)
  Reg::    !REGISTER_<Name>         -> Reg::<Name>          (hardware registers)
  Hw::     every other define in SNES.asm (register bit values)
  Joy::    !Joypad_<Name>           -> Joy::<Name>          (controller bits)
  Struct accessors, one constexpr function per field:
           SMB3_OAMBuffer[$05].Tile -> OAMBuffer::Tile(5)
           DMA[$01].SourceBank       -> Dma::SourceBank(1)

Never edit the output by hand; re-run this script.
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "SmbllAlign"))
sys.path.insert(0, HERE)
import asmlib  # noqa: E402
import asarmath  # noqa: E402

REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(REPO, "Source", "Games", "SMB3", "Generated", "Defs.h")

FILES = {
    "ram": ("SMB3", "RAM_Map_SMB3.asm"),
    "misc": ("SMB3", "Misc_Defines_SMB3.asm"),
    "smas_ram": ("SMAS", "RAM_Map_SMAS.asm"),
    "smas_sram": ("SMAS", "SRAM_Map_SMAS.asm"),
    "snes": (None, os.path.join("Global", "HardwareRegisters", "SNES.asm")),
    "joy": (None, os.path.join("Global", "Controllers", "StandardJoypad.asm")),
}

_DEF = re.compile(r"^\s*!([A-Za-z0-9_]+)\s*#?=\s*(.+?)\s*$")
_STRUCT = re.compile(r"^\s*struct\s+([A-Za-z0-9_]+)\s+(.+?)\s*$")
_FIELD = re.compile(r"^\s*\.([A-Za-z0-9_]+)\s*:\s*skip\s+(.+?)\s*$")
_END = re.compile(r"^\s*endstruct(?:\s+align\s+(.+?))?\s*$")

CPP_KEYWORDS = {"default", "switch", "case", "register", "delete", "new", "class",
                "struct", "union", "int", "char", "long", "short", "float",
                "double", "signed", "unsigned", "const", "static", "auto"}


def path_of(key, disasm):
    game, rel = FILES[key]
    return os.path.join(disasm, game, rel) if game else os.path.join(disasm, rel)


def ident(name):
    return name + "_" if name in CPP_KEYWORDS else name


def main():
    disasm = asmlib.find_disasm()
    files = list(asmlib.DEFINE_FILES) + [("SMB3", "RAM_Map_SMB3.asm"),
                                         ("SMB3", "Misc_Defines_SMB3.asm")]
    adefs = asarmath.Defines(disasm, files)

    groups = {"Ram": [], "Smas": [], "Def": [], "Reg": [], "Hw": [], "Joy": []}
    skipped = []
    seen = set()
    structs = []

    for key in ("ram", "misc", "smas_ram", "smas_sram", "snes", "joy"):
        path = path_of(key, disasm)
        cur = None
        for no, raw in enumerate(asmlib._read(path), 1):
            line = raw.split(";")[0]
            m = _STRUCT.match(line)
            if m:
                base = adefs.value(m.group(2))
                cur = {"name": m.group(1), "base": base, "fields": [], "src": (key, no)}
                continue
            if cur is not None:
                m = _FIELD.match(line)
                if m:
                    cur["fields"].append((m.group(1), adefs.value(m.group(2))))
                    continue
                m = _END.match(line)
                if m:
                    size = sum(s or 0 for _, s in cur["fields"])
                    align = adefs.value(m.group(1)) if m.group(1) else None
                    stride = size if not align else ((size + align - 1) // align) * align
                    cur["stride"] = stride
                    structs.append(cur)
                    cur = None
                    continue
            m = _DEF.match(line)
            if not m:
                continue
            name, rhs = m.groups()
            if name in seen:
                continue
            seen.add(name)
            v = adefs.value("!" + name)
            if v is None:
                skipped.append((key, no, name, rhs))
                continue
            if name.startswith("RAM_SMB3_"):
                groups["Ram"].append((name[len("RAM_SMB3_"):], v, key, no))
            elif name.startswith(("RAM_SMAS_", "SRAM_SMAS_")):
                groups["Smas"].append((name, v, key, no))
            elif name.startswith("Define_SMB3_"):
                groups["Def"].append((name[len("Define_SMB3_"):], v, key, no))
            elif key == "snes" and name.startswith("REGISTER_"):
                groups["Reg"].append((name[len("REGISTER_"):], v, key, no))
            elif key == "snes":
                groups["Hw"].append((name, v, key, no))
            elif key == "joy" and name.startswith("Joypad_"):
                groups["Joy"].append((name[len("Joypad_"):], v, key, no))
            elif key == "misc":
                groups["Def"].append((name, v, key, no))
            # Anything else (a SMAS define that is not an address) is not
            # SMB3's business.

    out = []
    w = out.append
    w("// GENERATED by Tools/Smb3Index/gen_defs.py -- DO NOT EDIT.")
    w("// Every value is the disassembly's own define, evaluated the way asar")
    w("// evaluates it (textual defines, left-to-right arithmetic; see")
    w("// Tools/Smb3Index/asarmath.py). Re-run the script after any change to")
    w("// RAM_Map_SMB3.asm, Misc_Defines_SMB3.asm or the SMAS/Global maps.")
    w("#pragma once")
    w("")
    w("#include <cstdint>")
    w("")
    w("namespace Games::SMB3 {")
    titles = {
        "Ram": "WRAM addresses (RAM_Map_SMB3.asm, !RAM_SMB3_*). $0000-$1FFF is\n// low WRAM ($7E0000-$7E1FFF); anything else is a full 24-bit address.",
        "Smas": "The SMAS shell's RAM and SRAM that SMB3 reads or writes.",
        "Def": "Misc_Defines_SMB3.asm: IDs and constants (!Define_SMB3_* with the prefix\n// dropped, plus the file's other defines under their own names).",
        "Reg": "Hardware registers (Global/HardwareRegisters/SNES.asm, !REGISTER_*).",
        "Hw": "Register bit values and other hardware constants from SNES.asm.",
        "Joy": "Controller bits (Global/Controllers/StandardJoypad.asm, !Joypad_*), as\n// the 16-bit value: `!Joypad_Start>>8` is `Joy::Start >> 8`.",
    }
    for ns in ("Ram", "Smas", "Def", "Reg", "Hw", "Joy"):
        w("")
        w("// " + titles[ns])
        w("namespace %s {" % ns)
        for name, v, key, no in groups[ns]:
            w("inline constexpr uint32_t %s = 0x%06X; // %s:%d" % (
                ident(name), v & 0xFFFFFF, FILES[key][1].split(os.sep)[-1], no))
        w("} // namespace %s" % ns)

    w("")
    w("// asar structs: `NAME[$i].Field` is Base + i*Stride + offset(Field).")
    names = {"DMA": "Dma", "HDMA": "Hdma"}
    for s in structs:
        cname = names.get(s["name"], s["name"].replace("SMB3_", ""))
        if s["base"] is None:
            skipped.append((s["src"][0], s["src"][1], s["name"], "struct base"))
            continue
        w("namespace %s {" % cname)
        w("inline constexpr uint32_t Base = 0x%06X;" % s["base"])
        w("inline constexpr uint32_t Stride = 0x%X;" % s["stride"])
        off = 0
        for fname, size in s["fields"]:
            w("constexpr uint32_t %s(uint32_t i) { return Base + i * Stride + 0x%X; }" % (ident(fname), off))
            off += size or 0
        w("} // namespace %s" % cname)
    w("")
    w("} // namespace Games::SMB3")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(out) + "\n")
    print("wrote %s" % os.path.relpath(OUT, REPO))
    for ns in groups:
        print("  %-5s %d" % (ns, len(groups[ns])))
    print("  structs %d" % len(structs))
    print("skipped (not a number): %d" % len(skipped))
    for s in skipped[:12]:
        print("   ", s)


if __name__ == "__main__":
    main()
