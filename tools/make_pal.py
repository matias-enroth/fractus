#!/usr/bin/env python3
"""make_pal.py: write pal.inc, Fractus's colour palettes.

Each palette is 255 entries for Layer 2 indices 1-255 (index 0, the inside
of the set, stays black). They are cyclic with a period that divides 255,
so colour cycling has no seam. Entries are the Next's 9-bit colours as two
bytes for NR 0x44: RRRGGGBB, then the low blue bit. A colour whose top 8
bits are E3 would be transparent (NR 0x14), so it is nudged.
"""
import colorsys
import sys

def cyc(points, period):
    """Linear interpolation round a closed list of (r,g,b) 0-1 points."""
    out = []
    n = len(points)
    for i in range(255):
        t = (i % period) / period * n
        k = int(t)
        f = t - k
        a, b = points[k % n], points[(k + 1) % n]
        out.append(tuple(a[j] + (b[j] - a[j]) * f for j in range(3)))
    return out

def hsv(period):
    return [colorsys.hsv_to_rgb((i % period) / period, 0.85, 1.0)
            for i in range(255)]

PALETTES = [
    ("FIRE&ICE", cyc([(0, 0, .15), (0, .3, .8), (.4, .9, 1), (1, 1, 1),
                      (1, .85, .2), (.9, .3, 0), (.35, 0, .1)], 85)),
    ("RAINBOW", hsv(51)),
    ("GOLD", cyc([(.1, .05, 0), (.6, .35, 0), (1, .8, .2), (1, 1, .8),
                  (.7, .5, .1), (.25, .1, 0)], 85)),
    ("GREY", cyc([(0, 0, 0), (1, 1, 1)], 51)),
]

def nine(rgb):
    r, g, b = (min(7, max(0, round(c * 7))) for c in rgb)
    if (r << 5 | g << 2 | b >> 1) == 0xE3:
        g = 1
    return (r << 5 | g << 2 | b >> 1), b & 1

def main():
    out = ["; pal.inc: written by make_pal.py, do not edit.",
           "NPAL equ %d" % len(PALETTES), "pal_names:"]
    for name, _ in PALETTES:
        out.append('        db "%-8s"' % name)
    out.append("palettes:")
    for name, p in PALETTES:
        out.append("; %s" % name)
        for i in range(0, 255, 8):
            row = []
            for rgb in p[i:i + 8]:
                hi, lo = nine(rgb)
                row.append("0x%02X,%d" % (hi, lo))
            out.append("        db " + ",".join(row))
        out.append("        db 0,0             ; pad to 512 bytes")
    open(sys.argv[1] if len(sys.argv) > 1 else "pal.inc", "w").write(
        "\n".join(out) + "\n")

main()
