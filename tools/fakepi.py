#!/usr/bin/env python3
"""fakepi.py: a stand-in for the Pi under JNext (development).

JNext's --nextpi starts "QEMU" with -chardev pipe,id=pi,path=P; with
--nextpi-qemu pointing at a script that runs this (fakepi.py P FPI), UART 1
reaches a console like AlpineNext's: it echoes, says "SUP> ", and runs FPI
when the line ends in /root/fractus/fpi.

FAKEPI_SHELL=1: other lines go to a real sh (here-documents work), for
the installer; its paths are set with T, R and M in the environment (see
install/make_payload.py), and mount (T/bin) only edits M. FAKEPI_LOGIN=1: the
console asks "login:" first and takes root. FAKEPI_FPI=1: it starts
with FPI running. FAKEPI_TRACE=FILE: the lines it gets, into FILE.
"""
import os
import subprocess
import sys
import threading

p, fpi = sys.argv[1], sys.argv[2]
fin = os.open(p + ".in", os.O_RDONLY)
fout = os.open(p + ".out", os.O_WRONLY)
sh = None
if os.environ.get("FAKEPI_SHELL"):
    sh = subprocess.Popen(["sh"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    fake = os.path.join(os.environ["T"], "bin")
    os.makedirs(fake, exist_ok=True)
    with open(os.path.join(fake, "mount"), "w") as f:
        f.write('#!/bin/sh\nsed -i "s| $3 ext4 r[ow],| $3 ext4 '
                '${2#remount,},|" "$M"\n')
    os.chmod(os.path.join(fake, "mount"), 0o755)
    sh.stdin.write(b"PATH=" + fake.encode() + b":$PATH\n")
    sh.stdin.flush()

    def relay():
        for b in iter(lambda: sh.stdout.read1(256), b""):
            os.write(fout, b.replace(b"\n", b"\r\n"))
    threading.Thread(target=relay, daemon=True).start()

login = bool(os.environ.get("FAKEPI_LOGIN"))
if os.environ.get("FAKEPI_FPI"):        # as if fpi were left running
    subprocess.run([fpi], stdin=fin, stdout=fout)
os.write(fout, b"\r\nlogin: " if login else b"\r\nSUP> ")
line = b""
while True:
    b = os.read(fin, 1)
    if not b:
        break
    if b == b"\x03":
        os.write(fout, b"^C\r\n\r\nSUP> ")
        line = b""
    elif b == b"\x15":
        line = b""
    elif b == b"\r":
        os.write(fout, b"\r\n")
        if os.environ.get("FAKEPI_TRACE"):
            with open(os.environ["FAKEPI_TRACE"], "ab") as f:
                f.write(line + b"\n")
        if login:
            login = line.strip() != b"root"
            os.write(fout, b"login: " if login else b"SUP> ")
            line = b""
            continue
        if line.endswith(b"/root/fractus/fpi"):
            subprocess.run([fpi], stdin=fin, stdout=fout)
        elif sh:
            sh.stdin.write(bytes(c for c in line if c < 128) + b"\n")
            sh.stdin.flush()
        elif line.strip() and not line.startswith(b"#"):
            os.write(fout, b"sh: " + line[:20] + b": not found\r\n")
        os.write(fout, b"SUP> \x1b[6n")
        line = b""
    else:
        os.write(fout, b)
        line += b
