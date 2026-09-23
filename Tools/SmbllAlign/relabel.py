"""Copy an SMB1 port file to SMBLL, relabelling SMB1 routine labels in
comments to their SMBLL counterparts.

Routine starts come from Tools/SmbllAlign/report.json. An inner label (one
that is not a routine start) is mapped by its offset from the start of the
routine that contains it, but only when that routine classes identical and
the computed address is itself a label in SMBLL's listing. Anything that
cannot be resolved is left as "(SMB1 CODE_xxxxxx)" so it is visible.
"""
import json
import re
import sys

SMB1_ASM = 'D:/SMAS PC Port Project (Steamy Meaty Automated Soup)/SMB1/Routine_Macros_SMB1.asm'
SMBLL_ASM = 'D:/SMAS PC Port Project (Steamy Meaty Automated Soup)/SMBLL/Routine_Macros_SMBLL.asm'
REPORT = 'D:/SMAS-PC-Port/Tools/SmbllAlign/report.json'


def labels(path):
    out = {}
    first = {}
    lines = open(path, encoding='utf-8', errors='replace').read().splitlines()
    for i, line in enumerate(lines):
        m = re.match(r'^(CODE_|DATA_)([0-9A-F]{6}):', line)
        if m:
            name = m.group(1) + m.group(2)
            out[name] = int(m.group(2), 16)
            body = []
            for nxt in lines[i + 1:i + 8]:
                t = nxt.split(';')[0].strip()
                if t and not t.endswith(':') and not t.startswith('if') and not t.startswith('else') and not t.startswith('endif'):
                    parts = t.split(None, 1)
                    operand = parts[1] if len(parts) > 1 else ''
                    body.append(parts[0].split('.')[0] + (' ' + operand if operand.startswith('#$') else ''))
                if len(body) == 3:
                    break
            first[name] = tuple(body)
    return out, first


smb1_labels, smb1_first = labels(SMB1_ASM)
smbll_labels, smbll_first = labels(SMBLL_ASM)
smbll_by_addr = {v: k for k, v in smbll_labels.items()}
report = json.load(open(REPORT))

direct = {}
starts = []  # (smb1_addr, smbll_addr, identical, length_guess)
for e in report:
    s1 = e['smb1']
    if s1 is None or e.get('smb1_addr') is None:
        continue
    if s1.endswith('_Main'):
        direct[s1[:-5]] = e['smbll']
    direct[s1] = e['smbll']
    starts.append((e['smb1_addr'], e['addr'], e['class'] == 'identical'))
starts.sort()


def map_label(name):
    if name in direct:
        return direct[name]
    if name not in smb1_labels:
        return None
    addr = smb1_labels[name]
    best = None
    for s1, sl, ident in starts:
        if s1 <= addr:
            best = (s1, sl, ident)
        else:
            break
    if best is None or addr - best[0] > 0x300:
        return None
    guess = best[1] + (addr - best[0])
    if best[2] and guess in smbll_by_addr:
        return smbll_by_addr[guess]
    want = smb1_first.get(name)
    cands = [(abs(a - guess), n) for n, a in smbll_labels.items()
             if abs(a - guess) <= 0x30 and n[:4] == name[:4] and smbll_first.get(n) == want]
    if cands:
        return min(cands)[1]
    return None


unresolved = set()


def relabel(text):
    def rep(m):
        name = m.group(0)
        new = map_label(name)
        if new is None:
            unresolved.add(name)
            return '(SMB1 %s)' % name
        return new
    text = re.sub(r'\b(?:CODE|DATA)_0[3-5][0-9A-F]{4}\b', rep, text)
    text = re.sub(r'\bSMB1_\w+?(?=\b)', lambda m: direct.get(m.group(0), m.group(0)), text)
    return text


src, dst = sys.argv[1], sys.argv[2]
s = open(src, encoding='utf-8').read()
s = s.replace('Games/SMB1/', 'Games/SMBLL/').replace('namespace Games::SMB1', 'namespace Games::SMBLL')
s = s.replace('SMB1/Routine_Macros_SMB1.asm', 'SMBLL/Routine_Macros_SMBLL.asm')
s = relabel(s)
open(dst, 'w', encoding='utf-8', newline='').write(s)
print('unresolved:', ' '.join(sorted(unresolved)))
