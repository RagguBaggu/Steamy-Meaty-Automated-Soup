"""Where the disassembly's extracted files sit in the cartridge, and how big they are.

The listing `incbin`s about forty graphics files that are not in the
checkout: `SMAS/AsarScripts/ExtractAssets.bat` cuts them out of the user's
own ROM, driven by `SMAS/AsarScripts/AssetPointersAndFiles.asm`. That file
is a table of `dl start,end,Label,LabelEnd` rows (per ROM revision, under
its own `if !ROMVer&(...)` arms) plus `Label: db "filename"` rows. So it
answers exactly what the sizer needs when a file is missing -- the size --
and adds something better: the address the file starts at, which is an
independent witness the sizer can be checked against.

Its revision bits are its own (`!ROM_SMAS_U = $0001` here, `$0400` in the
listing); this module reads them from the file rather than assuming.
"""

import os
import re

_DEF = re.compile(r"^!([A-Za-z0-9_]+)\s*=\s*\$([0-9A-Fa-f]+)\s*$")
_COND = re.compile(r"^!ROMVer\s*&\s*\(([^)]*)\)\s*(!=|==)\s*\$0*([0-9A-Fa-f]*)\s*$")
_ROW = re.compile(r"^dl\s+\$([0-9A-Fa-f]{6})\s*,\s*\$([0-9A-Fa-f]{6})\s*,\s*([A-Za-z0-9_]+)\s*,")
_LABEL = re.compile(r"^([A-Za-z0-9_]+):\s*$")
_NAME = re.compile(r'^db\s+"([^"]+)"')


class AssetTable:
    def __init__(self, disasm, prefix, revision="ROM_SMAS_U"):
        path = os.path.join(disasm, "SMAS", "AsarScripts", "AssetPointersAndFiles.asm")
        self.path = path
        self.ranges = {}      # label -> (start, end)
        self.files = {}       # label -> filename
        self.by_name = {}     # basename -> (start, size), or None if ambiguous
        if not os.path.isfile(path):
            return
        with open(path, encoding="utf-8", errors="replace") as fh:
            lines = [l.split(";")[0].strip() for l in fh]

        bits = {}
        for l in lines:
            m = _DEF.match(l)
            if m:
                bits[m.group(1)] = int(m.group(2), 16)
        ver = bits[revision]

        def test(expr):
            m = _COND.match(expr)
            if not m:
                raise ValueError("unreadable condition in %s: %s" % (path, expr))
            mask = 0
            for name in m.group(1).split("|"):
                mask |= bits[name.strip().lstrip("!")]
            hit = (ver & mask) != 0
            return hit if m.group(2) == "!=" else not hit

        stack = []   # [taking, taken]
        pending = None
        for l in lines:
            if not l:
                continue
            head = l.split()[0].lower()
            if head == "if":
                live = all(f[0] for f in stack)
                t = live and test(l[2:].strip())
                stack.append([t, t])
                continue
            if head == "elseif":
                f = stack[-1]
                live = all(g[0] for g in stack[:-1])
                t = (not f[1]) and live and test(l[6:].strip())
                f[0], f[1] = t, f[1] or t
                continue
            if head == "else":
                f = stack[-1]
                f[0] = (not f[1]) and all(g[0] for g in stack[:-1])
                f[1] = True
                continue
            if head == "endif":
                stack.pop()
                continue
            if not all(f[0] for f in stack):
                continue
            m = _ROW.match(l)
            if m:
                self.ranges[m.group(3)] = (int(m.group(1), 16), int(m.group(2), 16))
                continue
            m = _LABEL.match(l)
            if m:
                pending = m.group(1)
                continue
            m = _NAME.match(l)
            if m and pending:
                self.files[pending] = m.group(1)
                pending = None

        for label, (start, end) in self.ranges.items():
            if not label.startswith(prefix) or label not in self.files:
                continue
            name = os.path.basename(self.files[label])
            entry = (start, end - start)
            if name in self.by_name and self.by_name[name] != entry:
                self.by_name[name] = None   # two different answers: use neither
            else:
                self.by_name[name] = entry

    def lookup(self, rel):
        """(start, size) for an incbin path, or None."""
        return self.by_name.get(os.path.basename(rel))
