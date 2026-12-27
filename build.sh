#!/bin/bash
# build.sh: everything into build/: fractus.nex, FPINST.NEX and
# FPUNINST.NEX (the Pi program's installer and uninstaller), and for
# development fractus.bin, the listings and pitool.bin.
# SJASMPLUS names the assembler (default: sjasmplus on the PATH).
set -e
cd "$(dirname "$0")"
SJASMPLUS=${SJASMPLUS:-sjasmplus}
command -v "$SJASMPLUS" >/dev/null ||
  { echo "sjasmplus not found: put it on the PATH or set SJASMPLUS"; exit 1; }
asm() { "$SJASMPLUS" --zxnext --nologo --msg=war "$@"; }
mkdir -p build
cd build
python3 ../tools/make_pal.py pal.inc
python3 ../tools/make_loc.py loc.inc
asm --inc=. --lst=fractus.lst ../src/fractus.asm
python3 ../install/make_payload.py payload.inc
asm --inc=. --lst=fpinst.lst ../install/fpinst.asm
asm --inc=. -DUNINST --lst=fpuninst.lst ../install/fpinst.asm
asm --lst=pitool.lst ../tools/pitool.asm
for f in fractus.nex FPINST.NEX FPUNINST.NEX; do
  echo "build/$f $(wc -c < $f) bytes"
done
