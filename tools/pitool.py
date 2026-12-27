#!/usr/bin/env python3
"""pitool.py: parameters and payload for pitool.bin (development bridge).

  pitool.py make OUTDIR [options] (-c "shell line" ... | -f FILE)
      writes OUTDIR/pitool.bin (code + parameters) and OUTDIR/tx.bin
      options: --idle MS --max MS --linems MS --baud N --raw
      -c lines get CR line ends; Ctrl-C and Ctrl-U go first unless --raw.
  pitool.py text DUMP   the received bytes from `read 0xC000 N` output

Then on the Next: loadbin OUTDIR/pitool.bin 0x6000, loadbin OUTDIR/tx.bin
0x6400, run 0x6000, wait, pause, read 0x6018 3 (count, status), read
0xC000 count.
"""
import os
import struct
import sys

CLOCKS = [28000000, 28571429, 29464286, 30000000,
          31000000, 32000000, 33000000, 27000000]
HERE = os.path.dirname(os.path.abspath(__file__))


def table(baud):
    return b"".join(struct.pack("<H", round(c / baud)) for c in CLOCKS)


def main():
    a = sys.argv[1:]
    if a[0] == "text":
        data = bytearray()
        for line in open(a[1]):
            p = line.split()
            if len(p) > 1 and len(p[0]) == 4:
                try:
                    int(p[0], 16)
                    data += bytes(int(h, 16) for h in p[1:17] if len(h) == 2)
                except ValueError:
                    pass
        sys.stdout.write(data.decode("latin-1"))
        return
    out = a[1]
    idle, mx, linems, baud, raw = 1000, 20000, 0, 115200, False
    tx = b""
    i = 2
    while i < len(a):
        o = a[i]
        if o == "--idle":
            idle = int(a[i + 1]); i += 2
        elif o == "--max":
            mx = int(a[i + 1]); i += 2
        elif o == "--linems":
            linems = int(a[i + 1]); i += 2
        elif o == "--baud":
            baud = int(a[i + 1]); i += 2
        elif o == "--raw":
            raw = True; i += 1
        elif o == "-c":
            tx += a[i + 1].encode() + b"\r"; i += 2
        elif o == "-f":
            tx += open(a[i + 1], "rb").read(); i += 2
        else:
            sys.exit("unknown option " + o)
    if not raw:
        tx = b"\x03\x15" + tx
    assert len(tx) <= 0x8000 - 0x6400, "too much to send"
    code = bytearray(open(os.path.join(HERE, "..", "build", "pitool.bin"), "rb").read())
    struct.pack_into("<HHHH", code, 0x10, len(tx), idle, mx, linems)
    code[0x20:0x30] = table(baud)
    code[0x30:0x40] = bytes(b for c in CLOCKS
                            for b in struct.pack("<H", c // 921600))
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, "pitool.bin"), "wb").write(code)
    open(os.path.join(out, "tx.bin"), "wb").write(tx or b"\r")
    print(f"{len(tx)} bytes to send")


main()
