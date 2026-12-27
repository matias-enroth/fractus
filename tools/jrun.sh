#!/bin/bash
# jrun.sh [CMD...]: try Fractus in JNext as it runs on the Next under the
# stub. Boots the card image CARD (with the dezogif_ng UART ROM) headless,
# presses NMI, then over the joystick-UART pty: attach, loadbin
# build/fractus.bin 0x8000, then each CMD in turn: a `next` client command
# ("run 0x8000", "read 0xBA80 32", "loadbin F ADDR") or "sleep SECS".
# SHOTS="F ..." takes a screenshot F frames after $8000 starts, as
# $OUT/F.png (OUT defaults to $TMPDIR/fractus). KEYS="F:KEY ..." presses
# KEY (a JNext key name: a letter, enter, space, left, caps+0)
# for 4 frames at frame F after the start. JARGS adds jnext options. The
# card image is never written. JNEXT, CARD, NEXTCLI (a dezogif client
# taking --tty PTY) and JNEXT_HOME say where things are.
set -e
cd "$(dirname "$0")"
J=${JNEXT:-$PWD/../../dl/jnext/x/usr/bin/jnext}
CARD=${CARD:-$PWD/../../jtest/ub.img}
CLI=${NEXTCLI:-$PWD/../../../tools/next/next}
export HOME=${JNEXT_HOME:-$PWD/../../../tools/jnext-home}
for f in "$J" "$CARD" "$CLI"; do
  [ -e "$f" ] || { echo "jrun.sh: $f not found (set JNEXT, CARD, NEXTCLI)"; exit 1; }
done
T=${TMPDIR:-/tmp}
OUT=${OUT:-$T/fractus}
mkdir -p "$OUT"
log=$OUT/jnext.log
w=$T/fractus.jsw; rm -f "$w"
s=$OUT/run.jds
# SPACE once during NextZXOS's start-up, before the NMI (frame 1200)
# hands the machine to the stub.
{ echo 'on frame 720 do press "space" for 5 end'
  echo 'var T0 = 0'
  echo 'on execute 0x8000 do set T0 = FRAME end'
  echo 'on execute 0x800A do set T0 = FRAME end'
  for k in $KEYS; do
    f=${k%%:*}; key=${k#*:}
    echo "on frame when T0 > 0 and FRAME == T0 + $f do"
    echo "  press \"$key\" for 4 end"
  done
  for f in $SHOTS; do
    echo "on frame when T0 > 0 and FRAME == T0 + $f do"
    echo "  screenshot \"$OUT/$f.png\" end"
  done; } > "$s"
$J --headless --speed 100 --sdcard "$CARD" --sdcard-writes "$w" \
   --script "$s" --joy-uart-pty --delayed-nmi-frames ${NMI:-1200} nmi \
   --log-level info --delayed-automatic-exit 900 $JARGS > "$log" 2>&1 &
jp=$!
trap 'kill $jp 2>/dev/null; wait $jp 2>/dev/null || true' EXIT
pty=
for i in $(seq 60); do
  pty=$(grep -o '/dev/pts/[0-9]*' "$log" | head -1) && [ -n "$pty" ] && break
  sleep 0.5
done
[ -n "$pty" ] || { echo "no pty in log"; tail -20 "$log"; exit 1; }
for i in $(seq 120); do
  grep -q -i 'delayed nmi' "$log" && break
  sleep 0.5
done
sleep ${SETTLE:-3}
n() { echo "== $*"; $CLI --tty "$pty" "$@" || echo "(exit $?)"; }
n attach
n loadbin ../build/fractus.bin 0x8000
for c in "$@"; do
  case $c in
    sleep\ *) sleep ${c#sleep } ;;
    *) n $c ;;
  esac
done
grep -E 'SCRIPT|screenshot|\] \[(warn|warning|error)\]' "$log" \
  | grep -v -i 'attach client' | tail -20 || true
