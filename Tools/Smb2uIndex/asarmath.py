"""asar's arithmetic, as the disassembly actually uses it.

Two properties, both proven against the cartridge:

1. **No operator precedence: strictly left to right.** asar only applies
   precedence under `math pri on`, and nothing in the disassembly turns it
   on. `LDA.w #(!REGISTER_WriteToVRAMPortLo&$0000FF<<8)+$01` assembles to
   `A9 01 18` in SMAS (USA) -- `(($2118 & $FF) << 8) + 1` = $1801. Python's
   (and C++'s) precedence gives `$2118 & ($FF << 8)` + 1 = $2101.

2. **Defines are text.** `!X = $10<<1` makes `!X` expand to the characters
   `$10<<1`, and the *whole* expression is then evaluated left to right, so
   `$01+!X` is `($01+$10)<<1` = $22, not `$01 + $20`. Only `#=` defines are
   evaluated at the point of definition.

`asmlib` (Tools/SmbllAlign) evaluates with Python precedence and
pre-evaluates defines; that is harmless for its normalisation job but wrong
for sizing and for reading constants, so this module is used instead.

**This matters for porting, not just for tools.** A hand translation of any
of these constants into C++ must be written with explicit parentheses in
asar's left-to-right order.
"""

import os
import re

import asmlib

_DEF = re.compile(r"^\s*(![A-Za-z0-9_]+)\s*(#?=)\s*(.+?)\s*$")
_NAME = re.compile(r"![A-Za-z0-9_]+")
_TOK = re.compile(r"\s*(\$[0-9A-Fa-f]+|%[01]+|\d+|<<|>>|[()+\-*/&|^~])")


class Defines:
    """Raw define texts, expanded textually on use."""

    def __init__(self, disasm, files):
        self.raw = {"!TRUE": "$01", "!FALSE": "$00"}
        self.evaluated = {}   # `#=` defines, and anything forced by a caller
        for game, rel in files:
            path = os.path.join(disasm, game, rel) if game else os.path.join(disasm, rel)
            if not os.path.isfile(path):
                continue
            for line in asmlib._read(path):
                m = _DEF.match(line.split(";")[0])
                if not m or m.group(1) in self.raw:
                    continue
                name, op, rhs = m.groups()
                if op == "#=":
                    self.evaluated[name] = None   # resolved lazily below
                self.raw[name] = rhs.strip()

    def expand(self, text, depth=0):
        if depth > 32:
            raise ValueError("define recursion: %s" % text)

        def sub(m):
            n = m.group(0)
            if n in self.evaluated and self.evaluated[n] is not None:
                return "$%X" % self.evaluated[n]
            if n not in self.raw:
                raise KeyError(n)
            if n in self.evaluated:          # `#=`: evaluate once, as asar does
                v = evaluate(self.expand(self.raw[n], depth + 1))
                self.evaluated[n] = v
                return "$%X" % v
            return self.raw[n]

        out = _NAME.sub(sub, text)
        return self.expand(out, depth + 1) if _NAME.search(out) else out

    def value(self, text):
        """The value of an expression, or None if it names something unknown."""
        try:
            return evaluate(self.expand(text))
        except (KeyError, ValueError, ZeroDivisionError):
            return None

    def force(self, name, value):
        self.evaluated[name] = value
        self.raw[name] = "$%X" % value


def evaluate(expr):
    """Left-to-right evaluation with parentheses and unary -/~."""
    toks = []
    pos = 0
    s = expr.strip()
    while pos < len(s):
        m = _TOK.match(s, pos)
        if not m:
            raise ValueError("bad token in %r at %d" % (expr, pos))
        toks.append(m.group(1))
        pos = m.end()
    val, i = _expr(toks, 0)
    if i != len(toks):
        raise ValueError("trailing tokens in %r" % expr)
    return val


def _atom(toks, i):
    if i >= len(toks):
        raise ValueError("unexpected end")
    t = toks[i]
    if t == "(":
        v, i = _expr(toks, i + 1)
        if i >= len(toks) or toks[i] != ")":
            raise ValueError("unbalanced")
        return v, i + 1
    if t == "-":
        v, i = _atom(toks, i + 1)
        return -v, i
    if t == "~":
        v, i = _atom(toks, i + 1)
        return ~v, i
    if t.startswith("$"):
        return int(t[1:], 16), i + 1
    if t.startswith("%"):
        return int(t[1:], 2), i + 1
    if t.isdigit():
        return int(t), i + 1
    raise ValueError("unexpected %r" % t)


def _expr(toks, i):
    v, i = _atom(toks, i)
    while i < len(toks) and toks[i] != ")":
        op = toks[i]
        r, i = _atom(toks, i + 1)
        if op == "+":
            v = v + r
        elif op == "-":
            v = v - r
        elif op == "*":
            v = v * r
        elif op == "/":
            v = v // r
        elif op == "&":
            v = v & r
        elif op == "|":
            v = v | r
        elif op == "^":
            v = v ^ r
        elif op == "<<":
            v = v << r
        elif op == ">>":
            v = v >> r
        else:
            raise ValueError("operator %r" % op)
    return v, i
