#!/usr/bin/env python3
"""make_loc.py: write loc.inc, the famous places the L key steps through.

Each entry is a view as view.inc keeps it (re, im, d in 4.60, type, Julia
re, im in 4.28, maxit, padded to 36 bytes) and a name of up to 20
characters. Coordinates may be decimal strings, for places past 2^-28.
The Mandelbrot places come first (NLOCM of them), then the Julia places:
L steps through the ones of the set on screen.
"""
import sys
from decimal import Decimal as D, getcontext

getcontext().prec = 50
ONE = 1 << 28
M, J = 0, 1

# name, type, centre re, im, width shown (256 pixels), Julia c, maxit
LOCS = [
    ("SEAHORSE VALLEY", M, -0.7453, 0.1127, 0.012, (0, 0), 512),
    ("ELEPHANT VALLEY", M, 0.2836, 0.0110, 0.024, (0, 0), 512),
    ("MINI MANDELBROT", M, -1.75488, 0.0, 0.036, (0, 0), 512),
    ("DOUBLE SPIRAL", M, -0.743643887, 0.131825904, 0.00045, (0, 0), 1024),
    ("TRIPLE SPIRAL", M, -0.0877, 0.6560, 0.0085, (0, 0), 512),
    ("DEEP SEAHORSE", M, -0.7436438870, 0.1318259042, 0.00001, (0, 0), 2048),
    ("DEEPER WITH THE PI", M, "-0.743643887037158704752191506114774",
     "0.131825904205311970493132056385139", "1E-12", (0, 0), 4096),
    ("DOUADY RABBIT", J, 0.0, 0.0, 3.2, (-0.123, 0.745), 256),
    ("DENDRITE", J, 0.0, 0.0, 3.2, (0.0, 1.0), 256),
    ("SAN MARCO", J, 0.0, 0.0, 3.6, (-0.75, 0.0), 256),
    ("SIEGEL DISK", J, 0.0, 0.0, 3.2, (-0.390541, -0.586788), 512),
    ("DUST", J, 0.0, 0.0, 3.6, (0.285, 0.535), 256),
]

def fx(v):
    return round(v * ONE) & 0xFFFFFFFF


def fx60(v, div=1):
    """4.60; a float rounded to 4.28, a string exact."""
    if not isinstance(v, str):
        return (round(v / div * ONE) & 0xFFFFFFFF) << 32
    return int((D(v) / div * (1 << 60)).to_integral_value()) \
        & 0xFFFFFFFFFFFFFFFF


def le(v, n):
    return [v >> 8 * i & 255 for i in range(n)]

def main():
    types = [t for _, t, *_ in LOCS]
    nm = types.count(M)
    assert types == sorted(types), "Mandelbrot places first"
    out = ["; loc.inc: written by make_loc.py, do not edit.",
           "NLOC equ %d" % len(LOCS), "NLOCM equ %d" % nm, "locations:"]
    for name, t, re, im, w, (jr, ji), it in LOCS:
        b = le(fx60(re), 8) + le(fx60(im), 8) + le(fx60(w, 256), 8)
        b += [t] + le(fx(jr), 4) + le(fx(ji), 4) + le(it, 2) + [0]
        assert len(b) == 36
        out.append("; %s" % name)
        out.append("        db " + ",".join("0x%02X" % x for x in b))
        out.append('        db "%-20s"' % name)
    open(sys.argv[1] if len(sys.argv) > 1 else "loc.inc", "w").write(
        "\n".join(out) + "\n")

main()
