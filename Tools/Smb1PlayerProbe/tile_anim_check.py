"""An independent model of SMB1_LevelTileAnimations ($05E685, M4a).

The routine is a pure function of the frame counter, so it can be checked
straight off an ordinary player trace rather than needing a probe mode of
its own:

    build\\windows-debug\\Debug\\Smb1PlayerProbe.exe \\
        --ram 9,285,286,287,288,289,28A,28B,28D > anim.txt
    py -3.13 Tools\\Smb1PlayerProbe\\tile_anim_check.py anim.txt

Row 0 seeds the model with whatever the level loader left in the upload
request; every row after it is predicted. Note the one-frame shift: the
main loop increments $0009 after this routine runs, so the frame the
routine saw is the one the *previous* trace row reported.
"""
import sys
ANIM = 0x06C000   # SMB1_UncompressedGFX_AnimatedTiles
L3   = 0x0CF800   # SMB1_UncompressedGFX_Layer3
rows = [l.split() for l in open(sys.argv[1]) if l[:1].isdigit()]
hdr  = open(sys.argv[1]).readlines()[1].split()
col  = {n: i for i, n in enumerate(hdr[1:])}
r0 = rows[0]
ptr  = int(r0[col["0285"]],16) | int(r0[col["0286"]],16)<<8 | int(r0[col["0287"]],16)<<16
size = int(r0[col["0288"]],16) | int(r0[col["0289"]],16)<<8
vram = int(r0[col["028A"]],16) | int(r0[col["028B"]],16)<<8
rows = rows[1:]  # row 0 seeds the model
bad = 0
prev = r0
for r in rows:
    # the main loop increments $0009 after this routine runs, so the
    # frame it saw is the one the previous trace row reported.
    fc = int(prev[col["0009"]], 16)
    prev = r
    if fc & 7 == 0:
        frame = (fc & 0x38) >> 3
        ptr = (ANIM & 0xFF0000) | ((ANIM + frame * 0x800) & 0xFFFF)
        vram, size, pend = 0x1C00, 0x0600, 1
    else:
        phase = (fc + 4) & 0xFF
        ptr = (ptr & 0xFFFF00) | phase
        if phase & 7:
            pend = 0
        else:
            ptr = (L3 & 0xFF0000) | ((L3 + 0x300 + ((phase & 0x38) << 3)) & 0xFFFF)
            vram, size, pend = 0x5160, 0x0040, 1
    got = (int(r[col["0285"]],16) | int(r[col["0286"]],16)<<8 | int(r[col["0287"]],16)<<16,
           int(r[col["0288"]],16) | int(r[col["0289"]],16)<<8,
           int(r[col["028A"]],16) | int(r[col["028B"]],16)<<8,
           int(r[col["028D"]],16))
    if got != (ptr, size, vram, pend):
        bad += 1
        if bad <= 5:
            print("frame %s fc=%02X model=%06X/%04X/%04X/%d port=%06X/%04X/%04X/%d"
                  % (r[0], fc, ptr, size, vram, pend, *got))
print("%d rows, %d mismatches" % (len(rows), bad))
