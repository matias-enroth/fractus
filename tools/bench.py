#!/usr/bin/env python3
"""bench.py: view files for the benchmark entry ($800A), and the report.

  bench.py view FILE RE IM WIDTH MAXIT FORCE32 GUESS [JRE JIM]
  bench.py report DUMP     (the output of `next read 0xBA80 16`)
"""
import struct
import sys

ONE = 1 << 28

def fx(v):
    return round(v * ONE) & 0xFFFFFFFF

if sys.argv[1] == "view":
    f, re, im, w, it, f32, g = sys.argv[2:9]
    jr, ji = (float(x) for x in sys.argv[9:11]) if len(sys.argv) > 9 \
        else (0.0, 0.0)
    t = 1 if len(sys.argv) > 9 else 0
    b = struct.pack("<IIIBIIH", fx(float(re)), fx(float(im)),
                    round(float(w) / 256 * ONE), t, fx(jr), fx(ji), int(it))
    b += bytes([0, int(f32), int(g)])
    open(f, "wb").write(b)
else:
    mem = {}
    for line in open(sys.argv[2]):
        p = line.split()
        if len(p) > 1 and p[0] == "BA80":
            mem = bytes(int(h, 16) for h in p[1:17])
    st, fr, px, it = mem[3], *struct.unpack_from("<HHI", mem, 4)
    fr += struct.unpack_from("<H", mem, 14)[0] << 16
    print(f"state {st}  frames {fr} ({fr / 50:.2f} s)  pixels {px}  "
          f"iterations {it}  ({it / max(fr, 1) * 50:.0f} per second, "
          f"{28e6 * fr / 50 / max(it, 1):.0f} T each incl. overheads)")
