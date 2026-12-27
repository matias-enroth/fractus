# Fractus and the Pi

With the Pi on (A, on by default), every picture comes from the Pi: it
works the picture out in doubles and sends it over the UART a pass at a
time, while the Z80 keeps the box, orbit, colours and keys. Without a Pi,
or if it doesn't answer, Fractus draws on the Z80 and turns the Pi off
until A. If a stream breaks, the picture starts again, once more from the
Pi, then from the Z80 with the Pi off.

The Pi also knows the Z80's picture: it simulates the Z80's engines,
guessing and symmetry bit for bit. When the Z80's picture is already on
the screen (A pressed over a finished picture), the Pi sends only the
rows that differ, if that is quicker than the whole picture. Past about 200,000× the Pi alone draws ("PI ONLY"),
by perturbation, down to pixels of 2^-52 (about 5×10^13×).

## Speed

On a Pi Zero (Rev 1.3), at 921,600 baud:

| picture | Z80 | from the Pi | bytes |
|---|---|---|---|
| the whole Mandelbrot set | 5.8 s | 0.3 s | 6,011 |
| Douady rabbit | 5.3 s | 0.3 s | 6,157 |
| Seahorse Valley, 512 iterations | 712 s | 1.6 s | 25,899 |
| Deep Seahorse, 2,048 iterations | — | 7 s | 41,062 |
| Deeper with the Pi, 3×10^12×, 4,096 iterations | — | 38 s | 39,536 |

TIME counts
from the view sent; starting fpi for the first picture, or finding no Pi
(about 3 s), comes before it. At 921,600 baud the Pi Zero's own work is
the limit for most pictures.

## The hardware

- The Pi's UART reaches the Next only with NR 0xA0 bits 5:4 set; loading
  a .nex clears them, so Fractus sets them.
- The Pi is on UART1, which a debug stub on joystick port 2 also uses:
  with NR 0x0B's io mode on, UART1 hears the joystick pin, with NR 0x0B =
  0 the Pi. While Fractus talks to the Pi it stops the Copper (so a stub
  can't break in), and afterwards it puts back the 921,600 prescaler, NR
  0x0B, NR 0x62 and the select, and empties the FIFOs. Without a stub the
  same code works.
- AlpineNext's console on the UART is a shell with echo. Its root is an
  overlay: the SD card's ext4 read-only at `/media/root-ro`, changes in a
  tmpfs that a reboot forgets.

## The protocol (src/pi.inc, pi/fpi.c)

1. Fractus opens the UART at 115,200 (the shell's rate) and sends `#FPI?`
   CR; fpi answers `FPI!`. After 0.3 s of silence it types Ctrl-C, Ctrl-U
   and `/root/fractus/fpi` CR at the shell and waits 3 s for `FPI!`.
2. The view: `A5 5A 'V' 48`, then type, flags, iterations (16 bit), and
   re, im, pixel size as signed 4.60 (the view as Fractus keeps it), Julia
   re, im (4.28 with zeros below), then sym, flip, axis row and rows drawn
   as the Z80 has them, then a sum8. Flags: 1 the Z80 draws too, 2
   guessing, 4 the 32-bit engine, 8 the Z80's picture is finished, 16
   coarse periodicity, 32 the reply at 921,600: fpi switches 60 ms after
   the view, Fractus 2 frames after it, both back to 115,200 after the
   picture. A broken stream sets Fractus back to 115,200 until the next A.
3. The picture: `A5 5A 'S'`, then records, rows in passes 8/4/2/1 so it
   sharpens as guessing does (`rep` fills the rows below until their pass):
   - `'R' row rep` + the row in PackBits;
   - `'C' row rep src mode v0`: a copy (0) or mirror (1, x ← src[256−x],
     x=0 ← v0) of a row already sent, for symmetry;
   - `'P' row 1 n` + n patches (x, length−1, pixels) to the row on screen;
   - `'K'`: nothing, the Pi is still working;
   - `'E' sum8 ms16 how bad`: the end, the sum of the record bytes, the
     Pi's ms, 0 for a whole picture or the Z80's pass corrected, and the
     rows resent whole.

   Or `A5 5A 'W' p`: the Z80 draws on, and after its pass p sends
   `A5 5A 'D' p` and a Fletcher sum (2 bytes) of each of its 192 rows.
   The Pi then sends `'S'` and a correction: nothing for rows already
   right, else the cheapest of a copy, patches or the whole row. A row
   whose sum isn't what the Pi simulated comes whole.
4. Flow: the Pi keeps at most 256 bytes ahead; Fractus sends `$C1` for
   each 64 received and `$AB` to stop (a key that starts a new picture, or
   a broken stream). While it works, the Pi sends a 0 before the header or
   a `'K'` record every 0.5 s, so the Next, which gives up after 2-3 s of
   silence, waits as long as it takes. fpi gives up after 3 s without
   credit, exits after 60 s idle or on a `'Q'` frame (BREAK and `$8002`
   send one), and puts the tty back.

Colours are as the Z80 engines count: n = the escape test that fired (1
if z0 is already out), 0 inside, colour (n−1) mod 255 + 1. fpi has the
cardioid and bulb test and Brent periodicity checking.

Which reply: fpi estimates the Z80's time from the simulation and the
link's from the bytes, and sends whichever reply arrives first: for a
live Z80 picture a correction only when the Z80 would finish first, for a
finished one a correction when its bytes and turnaround beat the whole
picture. At 921,600 baud the whole set comes whole; Seahorse Valley and
the rabbit come as corrections.

Deep views (pixels below 2^-24, all that the Pi alone draws): the
centre's orbit in double-double from the exact 64-bit coordinates, each
pixel as a double offset from it, and rebasing to the start of the orbit
(Zhuoran) instead of glitch fixing; for a Julia set, from the centre's
orbit to the orbit of 0. The periodicity tolerance there is the pixel
size, and a return counts only if it holds one lag later.

## Installing

`install/fpinst.asm` builds FPINST.NEX and, with `UNINST` defined,
FPUNINST.NEX. They run from the Browser, set up the Pi UART at 115,200,
stop a running fpi, and find the shell (logging in as root at a `login:`
prompt). The installer sends `pi/fpi.c` as gzip and base64 into
`/tmp/fpinst`, a line at a time, each line after the Pi has echoed the one
before. A script on the Pi checks its md5, compiles it with `gcc -O2`, and
copies `fpi` and `fpi.c` to `/root/fractus`, both on the SD card's layer
(`/media/root-ro`, remounted read-write for the copy only) and in the
running overlay, then checks in `/proc/mounts` that the card is read-only
again. The uninstaller removes `/root/fractus` the same way. On a Pi Zero
an install takes about 40 s, 30 s of it compiling.

## Tools (tools/)

| file | |
|---|---|
| fpitest.py | runs a host build of fpi on a pty, decodes its replies and compares them with Python doubles; deep views with Decimal at 150 sampled pixels, where up to 3 may differ (pixels whose escape doubles can't decide) |
| fakepi.py | a stand-in Pi for JNext (`--nextpi --nextpi-qemu`): fpi itself, or a shell for the installer |
| pitool.asm, pitool.py | a bridge under a debug stub: send a buffer to the Pi's shell, keep what comes back |

JNext with the stand-in: a `--nextpi-dir` with `release` (1_93D),
`nextpi.img`, `boot/kernel.img`, `boot/bcm2708-rpi-zero.dtb` (empty files
do), and a `--nextpi-qemu` script that runs `fakepi.py PIPE FPI` on the
`-chardev pipe,id=pi,path=PIPE` it is given.
