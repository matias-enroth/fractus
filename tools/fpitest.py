#!/usr/bin/env python3
"""fpitest.py: run fpi on a pty as the Next would and check its pictures.

  fpitest.py FPI_BINARY

For a few views: hello, a 'V' frame, the stream read with credit (64 bytes
a credit byte, as Fractus does), decoded, and compared pixel by pixel with
the same maths done here. Prints bytes, records and fpi's time per view.
"""
import math
import os
import pty
import select
import struct
import subprocess
import decimal
import random
import sys
import time

ONE28 = 1 << 28
W, H = 256, 192


def fx28(v):
    return round(v * ONE28)


def frame(cmd, payload):
    return bytes([0xA5, 0x5A, ord(cmd), len(payload)]) + payload + \
        bytes([sum(payload) & 255])


def view_payload(julia, maxit, re, im, w, jre=0.0, jim=0.0, flags=0):
    d = round(w / 256 * ONE28)
    vals = [fx28(re), fx28(im), d, fx28(jre), fx28(jim)]
    p = bytes([1 if julia else 0, flags]) + struct.pack("<H", maxit)
    for q in vals:
        p += struct.pack("<q", q << 32)
    return p + bytes([0, 0, 0, 192]), vals


def deep_payload(julia, maxit, re, im, w, jre="0", jim="0"):
    """re, im, w as decimal strings: 4.60 exactly as the Next would."""
    D = decimal.Decimal
    one = D(2) ** 60
    q = [int((D(re) * one).to_integral_value()),
         int((D(im) * one).to_integral_value()),
         int((D(w) / 256 * one).to_integral_value()),
         int((D(jre) * D(2) ** 28).to_integral_value()) << 32,
         int((D(jim) * D(2) ** 28).to_integral_value()) << 32]
    p = bytes([1 if julia else 0, 0]) + struct.pack("<H", maxit)
    for v in q:
        p += struct.pack("<q", v)
    return p + bytes([0, 0, 0, 192]), q


def deep_ref(julia, maxit, q, pts):
    """Colours at pixels pts, iterated in Decimal (50 digits)."""
    D = decimal.Decimal
    decimal.getcontext().prec = 50
    one = D(2) ** 60
    re, im, d, jr, ji = (D(v) / one for v in q)
    out = {}
    for r, c in pts:
        x = re + (c - 128) * d
        y = im + (96 - r) * d
        cx, cy = (jr, ji) if julia else (x, y)
        n = 0
        for i in range(maxit):
            x2, y2 = x * x, y * y
            if abs(x) >= 2 or abs(y) >= 2 or x2 + y2 >= 4:
                n = i + 1
                break
            y = 2 * x * y + cy
            x = x2 - y2 + cx
        out[(r, c)] = colour(n)
    return out


def ref_picture(julia, maxit, vals):
    re, im, d, jre, jim = (q / ONE28 for q in vals)
    pic = []
    for r in range(H):
        y = im + (96 - r) * d
        row = bytearray(W)
        for c in range(W):
            x = re + (c - 128) * d
            cx, cy = (jre, jim) if julia else (x, y)
            row[c] = colour(iterate(x, y, cx, cy, maxit, julia))
        pic.append(bytes(row))
    return pic


def colour(n):
    return (n - 1) % 255 + 1 if n else 0


def iterate(x, y, cx, cy, maxit, julia):
    if not julia:
        q = (cx - 0.25) ** 2 + cy * cy
        if q * (q + (cx - 0.25)) <= 0.25 * cy * cy:
            return 0
        if (cx + 1) * (cx + 1) + cy * cy <= 0.0625:
            return 0
    sx, sy, pk, pw = x, y, 1, 1
    for i in range(maxit):
        x2, y2 = x * x, y * y
        if abs(x) >= 2 or abs(y) >= 2 or x2 + y2 >= 4:
            return i + 1
        y = 2 * x * y + cy
        x = x2 - y2 + cx
        if abs(x - sx) + abs(y - sy) < 1e-12:
            return 0
        pk -= 1
        if pk == 0:
            sx, sy = x, y
            if pw < 0x40000000:
                pw *= 2
            pk = pw
    return 0


class Link:
    def __init__(self, fd):
        self.fd, self.buf, self.got = fd, b"", 0

    def send(self, b):
        os.write(self.fd, b)

    def byte(self, timeout=5.0):
        while not self.buf:
            r, _, _ = select.select([self.fd], [], [], timeout)
            if not r:
                raise TimeoutError("no byte from fpi")
            self.buf = os.read(self.fd, 4096)
        c, self.buf = self.buf[0], self.buf[1:]
        self.got += 1
        if self.got % 64 == 0:
            self.send(b"\xC1")
        return c

    def until(self, pat, timeout=5.0):
        seen = b""
        while not seen.endswith(pat):
            seen += bytes([self.byte(timeout)])
        return seen


def fletcher(row):
    a = b = 0
    for v in row:
        a = (a + v) & 255
        b = (b + a) & 255
    return bytes([a, b])


def decode(link, screen=None, timeout=5.0):
    """The Pi's answer; screen: what the Next shows (for 'W')."""
    pic = [bytearray(r) for r in screen] if screen else \
        [bytearray(W) for _ in range(H)]
    seen = b""
    while True:
        seen += bytes([link.byte(timeout)])
        if seen.endswith(b"\xA5\x5AW"):
            p = link.byte()
            link.send(b"\xA5\x5AD" + bytes([p]) +
                      b"".join(fletcher(r) for r in pic))
            seen = b""
        if seen.endswith(b"\xA5\x5AS"):
            break
    s, nrec, nbytes0 = 0, 0, link.got
    while True:
        t = link.byte(timeout)
        if t == ord("E"):
            want, ms = link.byte(), link.byte() | link.byte() << 8
            how, badr = link.byte(), link.byte()
            return pic, (s & 255) == want, nrec, link.got - nbytes0, ms
        if t == ord("K"):               # the Pi still working
            s += t
            continue
        nrec += 1
        rec = [t]
        r, rep = link.byte(), link.byte()
        rec += [r, rep]
        row = bytearray()
        if t == ord("R"):
            while len(row) < W:
                c = link.byte()
                rec.append(c)
                if c < 128:
                    lit = [link.byte() for _ in range(c + 1)]
                    rec += lit
                    row += bytes(lit)
                else:
                    v = link.byte()
                    rec.append(v)
                    row += bytes([v]) * (c - 125)
        elif t == ord("P"):
            n = link.byte()
            rec.append(n)
            row = bytearray(pic[r])
            for _ in range(n):
                x, m = link.byte(), link.byte() + 1
                b = [link.byte() for _ in range(m)]
                rec += [x, m - 1] + b
                row[x:x + m] = bytes(b)
        elif t == ord("C"):
            src, mode, v0 = link.byte(), link.byte(), link.byte()
            rec += [src, mode, v0]
            if mode == 0:
                row = bytearray(pic[src])
            else:
                row = bytearray([v0] + [pic[src][W - c] for c in range(1, W)])
        else:
            raise ValueError(f"record type {t:#x}")
        s += sum(rec)
        for k in range(rep):
            pic[r + k] = bytearray(row)


DEEP = [
    ("spiral 1e-9", False, 2048, "-0.743643887037158704752191506114774",
     "0.131825904205311970493132056385139", "1e-9"),
    ("spiral 1e-13", False, 4096, "-0.743643887037158704752191506114774",
     "0.131825904205311970493132056385139", "1e-13"),
    ("julia 1e-11", True, 2048, "0.33939644016466186", "0.1", "1e-11",
     "-0.123", "0.745"),
]

VIEWS = [
    ("home", False, 256, -0.75, 0.0, 3.2),
    ("seahorse", False, 512, -0.7453, 0.1127, 0.012),
    ("rabbit", True, 256, 0.0, 0.0, 3.2, -0.123, 0.745),
    ("elephant", False, 512, 0.2836, 0.0110, 0.024),
]


def main():
    pid, fd = pty.fork()
    if pid == 0:
        os.execv(sys.argv[1], [sys.argv[1]])
    link = Link(fd)
    link.until(b"FPI!")
    link.send(b"#FPI?\r")
    link.until(b"FPI!")
    bad = 0
    for name, julia, maxit, re, im, w, *jc in VIEWS:
        p, vals = view_payload(julia, maxit, re, im, w, *jc)
        t0 = time.time()
        link.got = 0
        link.send(frame("V", p))
        pic, ok, nrec, nb, ms = decode(link)
        dt = time.time() - t0
        ref = ref_picture(julia, maxit, vals)
        diff = sum(a != b for r in range(H) for a, b in zip(pic[r], ref[r]))
        print(f"{name}: {nb} bytes, {nrec} records, sum {'ok' if ok else 'BAD'}"
              f", fpi {ms} ms, {dt:.2f} s here, {diff} pixels differ")
        bad += diff + (not ok)
    # a correction of a complete "Z80 picture" (here all 0: every row's
    # checksum is wrong, so every row comes whole)
    for name, julia, maxit, re, im, w, *jc in VIEWS[:2]:
        p, vals = view_payload(julia, maxit, re, im, w, *jc, flags=1 | 2 | 8)
        link.got = 0
        link.send(frame("V", p))
        pic, ok, nrec, nb, ms = decode(link, [bytes(W)] * H)
        ref = ref_picture(julia, maxit, vals)
        diff = sum(a != b for r in range(H) for a, b in zip(pic[r], ref[r]))
        print(f"{name} as a correction: {nb} bytes, {nrec} records, "
              f"sum {'ok' if ok else 'BAD'}, {diff} pixels differ")
        bad += diff + (not ok)
    # deep: perturbation, against Decimal at sampled pixels
    rnd = random.Random(7)
    for name, julia, maxit, re, im, w, *jc in DEEP:
        p, q = deep_payload(julia, maxit, re, im, w, *jc)
        t0 = time.time()
        link.got = 0
        link.send(frame("V", p))
        pic, ok, nrec, nb, ms = decode(link, timeout=120)
        dt = time.time() - t0
        pts = [(rnd.randrange(H), rnd.randrange(W)) for _ in range(150)]
        ref = deep_ref(julia, maxit, q, pts)
        diff = sum(pic[r][c] != ref[(r, c)] for r, c in pts)
        for r, c in pts:
            if pic[r][c] != ref[(r, c)]:
                print(f"  ({r},{c}): fpi {pic[r][c]}, Decimal {ref[(r, c)]}")
        ncol = len(set(b for row in pic for b in row))
        print(f"{name}: {ncol} colours, {nb} bytes, "
              f"sum {'ok' if ok else 'BAD'}, fpi {ms} ms,"
              f" {dt:.2f} s here, {diff} of {len(pts)} sampled pixels differ")
        bad += (diff > 3) + (not ok)
    link.send(frame("Q", b""))
    os.waitpid(pid, 0)
    sys.exit(1 if bad else 0)


main()
