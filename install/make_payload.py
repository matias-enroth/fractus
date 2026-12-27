#!/usr/bin/env python3
"""make_payload.py: write payload.inc for fpinst.asm (both programs).

The Pi gets fpi.c as gzip + base64 in a here-document (f.b64), then
inst.sh (below), which checks fpi.c's md5, compiles it and installs it
where Fractus starts it: /root/fractus. On AlpineNext the root is an
overlay; the copy also goes to the SD card's own layer, remounted
read-write only for the copy and checked read-only again afterwards.
inst.sh ends by printing FPI0- and a letter (the echo of the typed
script shows FPI$((0))- instead, so only the result matches):
K installed, S fpi.c damaged, C compile failed, W copy failed, R the
card still read-write. un.sh, for FPUNINST, removes /root/fractus the
same way: K removed, N nothing was installed, W or R as above. T, R and
M are only for the test stand-in.
"""
import base64
import gzip
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "..", "pi", "fpi.c"), "rb").read()
md5 = hashlib.md5(src).hexdigest()

SCRIPT = r"""cd ${T:-/tmp}/fpinst || exit
r() { echo "FPI$((0))-$1"; exit; }
base64 -d f.b64 | gunzip > fpi.c
md5sum fpi.c | grep -q MD5 || r S
gcc -O2 -o fpi fpi.c -lm || r C
L=$R/media/root-ro; D=root/fractus
if grep -q " $L " ${M:-/proc/mounts}; then
 mount -o remount,rw $L || r W
 mkdir -p $L/$D && cp fpi fpi.c $L/$D/; e=$?
 sync; echo 2 2>/dev/null >/proc/sys/vm/drop_caches; sync
 mount -o remount,ro $L; sync
 grep " $L " ${M:-/proc/mounts} | grep -q " ro," || r R
 [ $e = 0 ] || r W
fi
mkdir -p $R/$D && cp fpi fpi.c $R/$D/ || r W
cmp -s fpi $R/$D/fpi || r W
r K""".replace("MD5", md5).split("\n")

USCRIPT = r"""cd ${T:-/tmp}/fpinst || exit
r() { echo "FPI$((0))-$1"; exit; }
L=$R/media/root-ro; D=root/fractus; n=N
[ -e $L/$D ] || [ -e $R/$D ] && n=K
if grep -q " $L " ${M:-/proc/mounts} && [ -e $L/$D ]; then
 mount -o remount,rw $L || r W
 rm -rf $L/$D; e=$?
 sync; echo 2 2>/dev/null >/proc/sys/vm/drop_caches; sync
 mount -o remount,ro $L; sync
 grep " $L " ${M:-/proc/mounts} | grep -q " ro," || r R
 [ $e = 0 ] || r W
fi
rm -rf $R/$D; [ -e $R/$D ] && r W
r $n""".split("\n")

b64 = base64.encodebytes(gzip.compress(src, 9, mtime=0)).decode().split()
for line in SCRIPT + USCRIPT:
    assert len(line) < 70, line


def db(lines):
    out = []
    for s in lines:
        out.append("        db " + ",".join(str(ord(c)) for c in s) + ",0")
    return out + ["        db 0"]


out = ["; payload.inc: written by make_payload.py from pi/fpi.c, do not edit.",
       "; fpi.c md5 " + md5,
       "NB64 equ %d" % len(b64), "b64_lines:"] + db(b64) + \
      ["script:"] + db(SCRIPT) + ["uscript:"] + db(USCRIPT)
open(sys.argv[1] if len(sys.argv) > 1 else "payload.inc", "w").write(
    "\n".join(out) + "\n")
print("payload: fpi.c md5 %s, %d base64 lines" % (md5, len(b64)))
