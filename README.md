# Fractus

**Solid guessing since 1988. A fractal explorer for the ZX Spectrum Next,
with Fractint's tricks in Z80 code. With the Next's Raspberry Pi
accelerator, it zooms on to 5×10^13×.**

The Mandelbrot set and its Julia sets, drawn by the Z80 with Fractint's
shortcuts in fixed-point maths: solid guessing, symmetry, periodicity
checking, colour cycling. With the Pi accelerator, the Pi works out each
picture in double precision and sends it over in a second or two, and goes
on where the Z80's precision ends.

<p align="center">
  <img src="docs/img/home.png" width="70%" alt="The whole Mandelbrot set on a real Next, with the status lines above and below">
  <br><sub>The whole set on a real Next: 5.8 s on the Z80, 17% of the pixels calculated.</sub>
</p>

| | |
|---|---|
| ![Seahorse Valley](docs/img/seahorse.png) | ![The Julia set of a point in Seahorse Valley](docs/img/julia.png) |
| Seahorse Valley at 266×: 12 minutes on the Z80, 1.6 s from the Pi. | SPACE: the Julia set of the point under the box. |
| ![The Douady rabbit Julia set](docs/img/rabbit.png) | ![Deep Seahorse at 335,544×, drawn by the Pi](docs/img/deep.png) |
| The Douady rabbit, one of the famous places: 0.3 s from the Pi. | Deep Seahorse at 335,544×, past the Z80's precision: 7 s from the Pi. |

## Quick start

Needs a ZX Spectrum Next with core 3.0 or later. The Pi accelerator is
optional; it needs [AlpineNext](https://www.specnext.com/latestdistro/),
the Pi's official Alpine Linux system (under "Other downloads"), which has
gcc. The programs are in [build/](build/).

1. Copy `fractus.nex` to the SD card and open it from the Browser. On a
   Next without a Pi, the first picture starts after about 3 s, while
   Fractus looks for the Pi.
2. For the Pi: copy `FPINST.NEX` too and run it once. It sends the Pi
   program, fpi, over the UART, compiles it on the Pi and installs it in
   `/root/fractus`, in under a minute. The Pi's SD card is writable only
   while the files are copied. Run it again after updating Fractus.
   `FPUNINST.NEX` removes fpi from the Pi.

To build: `./build.sh`, with sjasmplus and Python 3.

## What you get

- The Mandelbrot set and Julia sets, 256×192 in 255 colours, zoom box on
  sprites, 16 views of history.
- SPACE flips between the Mandelbrot set and the Julia set of the point
  under the box; the Julia window shows that Julia set small, live, as the
  box moves; O shows the point's orbit. While the box is out, the
  coordinates above the picture are those of its cross, in yellow.
- Famous places: valleys, spirals and a minibrot in the Mandelbrot set,
  the rabbit, dendrite, San Marco, Siegel disk and dust among the Julia
  sets. SPACE from a Julia place shows where its point lies.
- Four palettes, colour cycling, Fractint's three-note "done" tune.
- With the Pi: each picture from the Pi, coarse rows first; over a
  finished Z80 picture, only the rows that differ when that is quicker;
  past the Z80's limit, the Pi alone, by perturbation.

## Keys

| key | |
|---|---|
| arrows (or 5 6 7 8) | move the zoom box; held, it speeds up |
| Z / X | smaller / bigger box |
| ENTER | zoom into the box |
| SYM+ENTER | zoom out |
| 0 (DELETE) | back to the view before |
| R | the whole set again |
| SPACE | Mandelbrot ↔ the Julia set of the point under the box |
| J | the Julia window on/off |
| O | the orbit of the point under the box |
| L | the next famous place of the set on screen |
| M / N | more / fewer iterations (16-8192) |
| G | solid guessing on/off |
| A | the Pi on/off |
| C | colour cycling (SYM+C reverses; C keeps the direction) |
| P | next palette |
| H | help |
| BREAK | quit |

The box, the orbit, the colours, the Julia window and the help work while
a picture is being drawn; the keys that change the picture stop it and
start the new one.

## How it's fast

- **Fixed point.** Up to about 12× zoom a 16-bit engine runs (4.12: 4
  integer bits, 12 fraction bits), with x² and y² from a 16 KB table of
  squares and 2xy from four `MUL D,E`s. Deeper, a 32-bit engine (4.28):
  squares only, 2xy = (|x|+|y|)² − x² − y². The view itself is kept in 64
  bits.
- **Solid guessing** (Fractint's `g` mode): pass 1 calculates every 8th
  pixel and fills 8×8 blocks, so a rough picture shows at once. Each pass
  halves the blocks; a block whose four corners came out the same colour
  is left as it is.
- **Symmetry**: a Mandelbrot view across the real axis is calculated on
  one side and mirrored; a Julia set centred on 0 is calculated in its top
  half and turned half round.
- **Periodicity checking**: after a pixel inside the set, the next pixel's
  orbit is checked for repeating (Brent's method), and a repeat ends it.
- **The Pi** calculates in doubles, with perturbation for deep views, and
  streams the picture back at 921,600 baud. Over a finished Z80 picture it
  repeats the Z80's maths bit for bit and sends only the rows that differ,
  when that is quicker than the whole picture.

| picture | Z80 | Pi Zero |
|---|---|---|
| the whole set, 256 iterations | 5.8 s | 0.3 s |
| Douady rabbit | 5.3 s | 0.3 s |
| Seahorse Valley, 512 iterations | 712 s | 1.6 s |
| Deep Seahorse, 2,048 iterations | — | 7 s |

## Documentation

- [The Pi](docs/pi.md): how the Z80 and the Pi share the work, the
  protocol, deep zooms.
- [For developers](docs/dev.md): building, the memory map, entry points,
  the bit-exact Python models and tests.

## Credits

- **The Stone Soup Group** for [Fractint](https://www.fractint.org/), whose
  shortcuts, colour cycling and "done" tune Fractus borrows.
- **Viznut** for [unscii](http://viznut.fi/unscii/), the 8×8 font (public
  domain).
- **Tools:** [sjasmplus](https://github.com/z00m128/sjasmplus),
  [JNext](https://jnext.es/), [dezogif_ng](https://github.com/jorgegv/dezogif_ng),
  and [AlpineNext](https://www.specnext.com/latestdistro/) on the Pi.
- **K. I. Martin** for perturbation (SuperFractalThing) and **Zhuoran** for
  rebasing, which fpi's deep zooms use.

## AI disclosure

Written with Anthropic's Claude, mostly in Claude Code. The idea, the
hardware and the decisions are the author's; the design, code, tools and
docs are drafted with Claude. The author tests on the real Next; Claude
also runs tests on it through a debug stub over a serial cable.

## License

MIT, see [LICENSE](LICENSE).
