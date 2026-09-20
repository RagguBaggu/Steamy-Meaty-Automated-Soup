#!/usr/bin/env python3
"""Check that the port's probe and the Mesen Lua agree, script for script.

    py -3.13 Tools/Smb1PlayerProbe/check_sync.py [path-to-smb1_player_probe.lua]

The input script, its length, its reporting window and the dumped column
list are all duplicated between `Tools/Smb1PlayerProbe/main.cpp` and
`smb1_player_probe.lua`, because one runs the port and the other runs the
real cartridge. Nothing at runtime can catch a disagreement -- `compare.py`
only sees the two traces, and a script that differs by one frame produces a
plausible-looking diff that is really a harness bug. So this reads both
files and compares them directly.

Exit status is 0 when everything matches, 1 otherwise.
"""

import os
import re
import sys

DEFAULT_LUA = r"D:\SMAS Disassembly\tools\mesen\smb1_player_probe.lua"
HERE = os.path.dirname(os.path.abspath(__file__))
CPP = os.path.join(HERE, "main.cpp")

# The port's NamedScript name -> the C++ array it points at.
SETS = {
    "m2f": "kScript",
    "stomp": "kStompScript",
    "power": "kPowerScript",
    "damage": "kDamageScript",
    "shell": "kShellScript",
    "bowser": "kBowserScript",
}

# Each set's extra columns: the C++ array it names, and the Lua table.
# power/damage/shell share one list; bowser has its own so their console
# logs stay comparable.
EXTRA_COLUMNS = {
    "power": ("kInteractionColumns", "INTERACTION_COLS"),
    "damage": ("kInteractionColumns", "INTERACTION_COLS"),
    "shell": ("kInteractionColumns", "INTERACTION_COLS"),
    "bowser": ("kBowserColumns", "BOWSER_COLS"),
}

ENTRY = re.compile(r'\{\s*(\d+)\s*,\s*"([^"]*)"\s*\}')


def block(text, opener, closer):
    start = text.index(opener) + len(opener)
    return text[start:text.index(closer, start)]


def cpp_script(cpp, name):
    return [(int(f), b) for f, b in
            ENTRY.findall(block(cpp, "constexpr ScriptEntry %s[] = {\n" % name, "\n};"))]


def lua_script(lua, name):
    return [(int(f), b) for f, b in
            ENTRY.findall(block(lua, "SCRIPTS.%s = {\n" % name, "\n}"))]


def hexlist(text):
    """Column addresses, as values. The Lua writes some 24-bit (0x000283)
    and some 16-bit (0x0019); compare what they mean, not how they look."""
    return [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{4,6})", text)]


POKE = re.compile(r"\{0x([0-9A-Fa-f]+),\s*0x([0-9A-Fa-f]+),\s*(\d+)\}")


def pokes_in(text, opener):
    """-> [(address, value, frame)], or [] when this set stages nothing."""
    if opener not in text:
        return []
    start = text.index(opener) + len(opener)
    # The block's own closing brace is the one at the start of a line --
    # not the first "}", which belongs to the first entry.
    end = text.index("\n}", start)
    return [(int(a, 16), int(v, 16), int(f))
            for a, v, f in POKE.findall(text[start:end])]


def main():
    lua_path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_LUA
    if not os.path.exists(lua_path):
        print("cannot find the Lua probe at %s" % lua_path)
        print("pass its path as the first argument")
        return 1

    cpp = open(CPP, encoding="utf-8").read()
    lua = open(lua_path, encoding="utf-8").read()
    problems = []

    # `constexpr int kFoo = N;` so the table's length field may be a name.
    consts = {n: int(v) for n, v in
              re.findall(r"constexpr int (\w+) = (\d+);", cpp)}

    def number(token):
        return int(token) if token.lstrip("-").isdigit() else consts[token]

    # The NamedScript table carries length/window/columns/level per set.
    # Fields: name, array, count, length, from, to, extraCols, extraCount,
    # world, level, pokes, pokeCount.
    named = {}
    for row in re.finditer(
            r'\{"(\w+)",\s*\w+,\s*[^,]*,\s*([\w]+),\s*(\d+),\s*(\d+),\s*(\w+),\s*[^,]*,\s*'
            r'(-?\d+),\s*(-?\d+),', cpp.replace("\n", " ")):
        name, length, lo, hi, extra, world, level = row.groups()
        named[name] = (number(length), int(lo), int(hi), extra, int(world), int(level))

    for name, array in SETS.items():
        try:
            a, b = cpp_script(cpp, array), lua_script(lua, name)
        except ValueError:
            problems.append("%-7s script table missing from one side" % name)
            continue
        if a != b:
            problems.append("%-7s SCRIPT differs\n    cpp: %s\n    lua: %s" % (name, a, b))
        else:
            print("%-7s script  %2d entries  OK" % (name, len(a)))

        if name not in named:
            problems.append("%-7s missing from the port's kNamedScripts" % name)
            continue
        length, lo, hi = named[name][:3]

        m = re.search(r"SCRIPT_LENGTHS\.%s = (\d+)" % name, lua)
        if not m or int(m.group(1)) != length:
            problems.append("%-7s length cpp=%s lua=%s" % (name, length, m and m.group(1)))
        else:
            print("%-7s length  %d  OK" % (name, length))

        w = re.search(r"WINDOWS\.%s = \{(\d+), (\d+)\}" % name, lua)
        lua_window = (int(w.group(1)), int(w.group(2))) if w else (0, length - 1)
        if lua_window != (lo, hi):
            problems.append("%-7s window cpp=%s lua=%s" % (name, (lo, hi), lua_window))
        else:
            print("%-7s window  %d-%d  OK" % (name, lo, hi))

        need = re.search(r"REQUIRED_LEVEL\.%s = \{(\d+), (\d+)\}" % name, lua)
        lua_level = (int(need.group(1)), int(need.group(2))) if need else (-1, -1)
        if lua_level != named[name][4:6]:
            problems.append("%-7s required level cpp=%s lua=%s" % (name, named[name][4:6], lua_level))

        # Staged pokes, if the set has any.
        cpp_pokes = pokes_in(cpp, "constexpr ScriptPoke k%sPokes[] = {" % name.capitalize())
        lua_pokes = pokes_in(lua, "POKES.%s = {" % name)
        if cpp_pokes != lua_pokes:
            problems.append("%-7s POKES cpp=%s lua=%s" % (name, cpp_pokes, lua_pokes))
        elif cpp_pokes:
            print("%-7s pokes   %d  OK" % (name, len(cpp_pokes)))

    # Columns: base set, and the interaction set appended for power/damage/shell.
    cpp_base = hexlist(block(cpp, "constexpr uint16_t kColumns[] = {", "\n};"))
    lua_base = hexlist(block(lua, "local COLS = {", "\n}"))
    if cpp_base != lua_base:
        problems.append("base COLUMNS differ (cpp %d, lua %d)" % (len(cpp_base), len(lua_base)))
    else:
        print("columns base    %d  OK" % len(cpp_base))

    for name, (cpp_name, lua_name) in sorted(EXTRA_COLUMNS.items()):
        try:
            a = hexlist(block(cpp, "constexpr uint16_t %s[] = {" % cpp_name, "\n};"))
            b = hexlist(block(lua, "local %s = {" % lua_name, "\n}"))
        except ValueError:
            problems.append("%-7s extra column list missing from one side" % name)
            continue
        if a != b:
            problems.append("%-7s extra COLUMNS differ\n    cpp: %s\n    lua: %s" %
                            (name, ["%04X" % v for v in a], ["%04X" % v for v in b]))
        else:
            print("%-7s extra   %2d (%s)  OK" % (name, len(a), cpp_name))
        # The registry must route this set to that same list.
        if name in named and named[name][3] != cpp_name:
            problems.append("%-7s registry points at %s, expected %s"
                            % (name, named[name][3], cpp_name))
        # ...and so must the Lua's EXTRA_COLS.
        if not re.search(r"%s\s*=\s*%s\b" % (name, lua_name), lua):
            problems.append("%-7s not routed to %s in the Lua's EXTRA_COLS" % (name, lua_name))

    for name in SETS:
        if name not in EXTRA_COLUMNS and name in named and named[name][3] != "nullptr":
            problems.append("%-7s should have no extra columns but names %s"
                            % (name, named[name][3]))

    print()
    if problems:
        print("OUT OF SYNC:")
        for p in problems:
            print("  " + p)
        return 1
    print("IN SYNC -- every script, length, window, level and column matches.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
