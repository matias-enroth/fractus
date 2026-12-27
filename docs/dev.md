# Fractus for developers

## Building

    ./build.sh

writes everything into `build/`: `fractus.nex`, `FPINST.NEX` and
`FPUNINST.NEX`, and for development `fractus.bin`, the listings and
`pitool.bin`. It needs sjasmplus (built with 1.24.1; `SJASMPLUS=/full/path` if
it isn't on the PATH) and Python 3. `tools/make_pal.py` writes the four
palettes, `tools/make_loc.py` the famous places (full 64-bit views),
`install/make_payload.py` the Pi program packed for the installer. The
payload is gzipped by Python's zlib, so FPINST.NEX is byte-identical only
with the same zlib (these were built with zlib-ng 2.3.3); any build
installs the same fpi.c.

## Files

| file | |
|---|---|
| src/fractus.asm | memory map, entry points, includes |
| src/engine.inc, engine32.inc | the 16-bit and 32-bit engines |
| src/render.inc | guessing passes, symmetry, plotting |
| src/view.inc | the view in 4.60, 64-bit maths, zoom, history, number printing |
| src/ui.inc | interrupt: keys, box sprites, colour cycling, orbits, the tune |
| src/jwin.inc | the Julia window |
| src/main.inc | main loop, commands, text lines, help |
| src/pi.inc | the Pi: UART, start, view, receiving the picture |
| src/video.inc | Layer 2, tilemap text |
| src/init.inc | start-up only (palettes, sprite patterns, squares, font), overwritten by the tables |
| src/font.inc | the 8×8 font |
| pi/fpi.c | the Pi program |
| install/fpinst.asm | the installer, and with `UNINST` defined the uninstaller |
| tools/ | generators, models, tests, the emulator harness, the stand-in Pi |
| docs/pi.md | the Pi and its protocol |

## Memory

Layer 2 256×192 in pages 16-21, drawn through slot 3 ($6000). Tilemap
80×32 at $4000, tile definitions at $5400. Code from $8000; the coordinate
tables, status block, history and stack from $B380; the IM2 table at
$BE00; the 16-bit engine's table of squares in pages 28-29 at $C000. The
Mandelbrot picture is kept in pages 22-27 while a Julia set is shown. The
start-up code sits where the coordinate tables go and is overwritten by
the first picture, so each entry point runs once per load.

The code ends at `$B312`, 110 bytes before the tables.

## Entry points

| address | |
|---|---|
| $8000 | start |
| $8002 | clean up: slots and layers back, the Pi's console let go, stop |
| $8004 | 16-bit engine test: vectors at $6000 |
| $8007 | 32-bit engine test: vectors at $6000 |
| $800A | benchmark: a view at $BAC0, the Pi off |

Status block at `$BA80`: "FR", version, state (1 drawing, 2 done, 3
stopped), frames the last picture took (+4, high word at +14), pixels
calculated (+6), iterations (+8, 32 bit), pictures finished (+12), bytes
from the Pi (+18), the Pi's state (+20: 1 sending, 2 done, 3 stopped, 4
failed), the Pi's ms (+22), how (+24: 0 the whole picture from the Pi, n
a correction after the Z80's pass n), rows the Pi resent whole (+25).

## Tests

- `tools/test.py vectors F` / `check DUMP`: 157 points through the 16-bit
  engine, compared with a bit-exact Python model. `vectors32` / `check32`:
  73 points through the 32-bit engine. A dump is the text of a 4 KB memory
  read from $6000 after the run, in lines of `AAAA hh hh …` (a 4-digit hex
  address, then the bytes). In JNext:

      tools/test.py vectors /tmp/v16.bin
      tools/jrun.sh "loadbin /tmp/v16.bin 0x6000" "run 0x8004 -t 20" \
                    "read 0x6000 4096" > /tmp/d16.txt
      tools/test.py check /tmp/d16.txt

- `tools/bench.py view F RE IM WIDTH MAXIT FORCE32 GUESS [JRE JIM]` writes
  a view for `$800A`; `bench.py report DUMP` reads a dump of `$BA80`.
- `tools/fpitest.py FPI` runs a host build of fpi
  (`gcc -O2 -o build/fpi pi/fpi.c -lm`) on a pty and compares its pictures
  with a Python double-precision calculation. `FPI_LOG=file` makes fpi log
  its choices (whole picture or correction) to the file.
- `tools/fakepi.py` stands in for the Pi in JNext: the fpi protocol, or a
  shell for the installer.

Speeds in JNext with 28 MHz timing (`--experimental-core-30303`), guessing
off: the 16-bit engine 35,900 iterations/s, the 32-bit one 7,400.

## Running under a debugger

Fractus runs under the dezogif_ng debug stub on UART1 (joystick port 2)
and in the JNext emulator. `tools/jrun.sh` boots JNext with a card image
holding the stub, loads `build/fractus.bin` at $8000 and runs client
commands such as `run 0x8000` and `read 0xBA80 32`; `SHOTS` and `KEYS`
take screenshots and press keys. It needs JNext (1.5.19), a NextZXOS card
image with dezogif_ng as the Multiface ROM, and a command-line dezogif
client that takes `--tty PTY` and the commands `attach`, `loadbin FILE
ADDR`, `run [ADDR] [-t SECS]` and `read ADDR LEN`, printing reads as
above; the client isn't part of this repository. `JNEXT`, `CARD`,
`NEXTCLI` and `JNEXT_HOME` say where they are.
`tools/pitool.asm` and `pitool.py` send text to the Pi's shell from under
the stub and keep the reply.

The Pi shares UART1 with the stub, so while Fractus talks to the Pi it
stops the stub's Copper break and switches the UART, then puts both back.
A debugger can't break in during a transfer.
