#!/usr/bin/env python3
"""test.py: check the engines against bit-exact models: e16 (4.12) and
e32 (4.28).

  test.py vectors FILE     e16: write the vector file to load at $6000
  test.py check DUMP       e16: compare a dump of $6000 with the model
  test.py vectors32 FILE   e32: the same for the 32-bit engine
  test.py check32 DUMP

A dump is the text of a memory read from $6000 after the run ($8004 for
e16, $8007 for e32), in lines of `AAAA hh hh ...`.

The vectors are a fixed pseudo-random set of Mandelbrot and Julia points,
with and without periodicity checking, plus edge cases.
"""
import random
import struct
import sys

def sq(a):
    return (a * a + 2048) >> 12

def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v

def e16(x, y, cx, cy, maxit, per):
    """The Z80 routine, step for step. Returns its HL."""
    x, y = s16(x), s16(y)
    n = maxit
    if per:
        sx, sy, pk, pwin = x & 0xFFFF, y & 0xFFFF, 1, 1
    while True:
        ax, ay = abs(x), abs(y)
        if ax >= 0x2000 or ay >= 0x2000:
            return maxit - n + 1
        x2, y2 = sq(ax), sq(ay)
        if (x2 + y2) >> 8 >= 0x40:
            return maxit - n + 1
        nx = s16(x2 - y2 + cx)
        al, ah, bl, bh = ax & 255, ax >> 8, ay & 255, ay >> 8
        mid = ah * bl + ((al * bl) >> 8) + al * bh
        p = (((ah * bh) << 5) & 0xFFFF) + (mid >> 3)
        if (x < 0) != (y < 0):
            p = -p
        ny = s16(p + cy)
        x, y = nx, ny
        if per:
            if (x & 0xFFFF, y & 0xFFFF) == (sx, sy):
                return 0
            pk -= 1
            if pk == 0:
                sx, sy = x & 0xFFFF, y & 0xFFFF
                pwin = min(pwin * 2, 0x8000) if pwin < 0x8000 else 0x8000
                pk = pwin
        n -= 1
        if n == 0:
            return 0

def s32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v & 0x80000000 else v

def sq32(a):
    a0, a1, a2, a3 = a & 255, a >> 8 & 255, a >> 16 & 255, a >> 24 & 255
    w16 = 2 * a0 * a2 + a1 * a1
    w24 = a0 * (2 * a3) + 2 * a1 * a2
    w32 = a1 * (2 * a3) + a2 * a2
    w40 = a2 * (2 * a3)
    w48 = a3 * a3
    s = (w16 >> 8) + w24 + (w32 << 8) + (w40 << 16) + (w48 << 24)
    return (s >> 4) & 0xFFFFFFFF

def e32(x, y, cx, cy, maxit, per):
    n = maxit
    if per:
        sx, sy, pk, pwin = x, y, 1, 1
    while True:
        neg = (x < 0) != (y < 0)
        ax, ay = abs(x), abs(y)
        if ax >= 0x20000000 or ay >= 0x20000000:
            return maxit - n + 1
        x2, y2 = sq32(ax), sq32(ay)
        if ((x2 + y2) >> 24) >= 0x40:
            return maxit - n + 1
        s2 = sq32(ax + ay)
        p = s2 - x2 - y2
        if neg:
            p = -p
        y = s32(p + cy)
        x = s32(x2 - y2 + cx)
        if per:
            if (x, y) == (sx, sy):
                return 0
            pk -= 1
            if pk == 0:
                sx, sy = x, y
                pwin = 0x8000 if pwin >= 0x8000 else pwin * 2
                pk = pwin
        n -= 1
        if n == 0:
            return 0

def vectors32():
    r = random.Random(99)
    v = []
    one = 1 << 28
    for i in range(70):
        maxit = r.choice([50, 256, 1000])
        per = r.choice([0, 1])
        if i % 3 == 0:          # near Seahorse Valley, tiny steps
            x = int(-0.743643887 * one) + r.randint(-3000, 3000)
            y = int(0.131825904 * one) + r.randint(-3000, 3000)
            cx, cy = x, y
        elif i % 3 == 1:
            x = r.randint(-2 * one, one // 2)
            y = r.randint(-one, one)
            cx, cy = x, y
        else:
            cx, cy = r.randint(-one, one // 2), r.randint(-one, one)
            x, y = r.randint(-2 * one, 2 * one), r.randint(-one, one)
        v.append((x, y, cx, cy, maxit, per))
    v += [(0, 0, 0, 0, 256, 1), (-one, 0, -one, 0, 300, 1),
          (one // 4, 0, one // 4, 0, 1000, 0)]
    return v

def vectors():
    r = random.Random(1234)
    v = []
    for i in range(150):
        maxit = r.choice([16, 100, 256, 300, 1000])
        per = r.choice([0, 1])
        if i % 3 == 2:                       # Julia
            cx, cy = r.randint(-4000, 2000), r.randint(-4000, 4000)
            x, y = r.randint(-7000, 7000), r.randint(-6000, 6000)
        else:                                # Mandelbrot: z0 = c
            x, y = r.randint(-9000, 3000), r.randint(-6000, 6000)
            cx, cy = x, y
        v.append((x, y, cx, cy, maxit, per))
    # edges: inside points, the cardioid's cusp, far outside
    v += [(0, 0, 0, 0, 256, 0), (0, 0, 0, 0, 256, 1),
          (-4096, 0, -4096, 0, 300, 1), (1024, 0, 1024, 0, 256, 0),
          (-3072, 0, -3072, 0, 1000, 1), (8191, 8191, 8191, 8191, 50, 0),
          (-32768, 0, 0, 0, 10, 0)]
    return v

def main():
    if sys.argv[1] == "vectors32":
        v = vectors32()
        b = bytes([len(v), 0])
        for x, y, cx, cy, m, p in v:
            b += struct.pack("<iiiiHBB4x", x, y, cx, cy, m, p, 0)
        open(sys.argv[2], "wb").write(b)
        print(len(v), "vectors,", len(b), "bytes")
        return
    if sys.argv[1] == "vectors":
        v = vectors()
        b = bytes([len(v), 0])
        for x, y, cx, cy, m, p in v:
            b += struct.pack("<hhhhHBB", x, y, cx, cy, m, p, 0)
        open(sys.argv[2], "wb").write(b)
        print(len(v), "vectors,", len(b), "bytes")
        return
    mem = {}
    for line in open(sys.argv[2]):
        parts = line.split()
        if len(parts) > 1 and len(parts[0]) == 4:
            try:
                a = int(parts[0], 16)
                hx = [int(h, 16) for h in parts[1:17] if len(h) == 2]
            except ValueError:
                continue
            for k, b in enumerate(hx):
                mem[a + k] = b
    data = bytes(mem.get(0x6000 + i, 0) for i in range(0x1000))
    deep = sys.argv[1] == "check32"
    v = vectors32() if deep else vectors()
    bad = 0
    for i, (x, y, cx, cy, m, p) in enumerate(v):
        if deep:
            got = struct.unpack_from("<H", data, 2 + 24 * i + 16)[0]
            want = e32(x, y, cx, cy, m, p)
        else:
            got = struct.unpack_from("<H", data, 2 + 12 * i + 8)[0]
            want = e16(x, y, cx, cy, m, p)
        if got != want:
            bad += 1
            if bad <= 10:
                print(f"#{i}: z0=({x},{y}) c=({cx},{cy}) maxit={m} per={p}"
                      f": got {got}, model {want}")
    print(f"{len(v) - bad}/{len(v)} match")
    sys.exit(1 if bad else 0)

main()
