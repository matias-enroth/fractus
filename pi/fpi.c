/* fpi.c: Fractus's renderer on the Next's Raspberry Pi.
 *
 * Fractus types /root/fractus/fpi on the Pi's console (ttyAMA0, 115200);
 * this puts the line in raw mode, says "FPI!" and serves requests until
 * it has heard nothing useful for IDLE_S seconds, or gets a 'Q' frame.
 * Then the console goes back as it was.
 *
 * Next -> Pi:
 *   "#FPI?\r"          hello (a comment, should the shell get it): "FPI!"
 *   A5 5A cmd len payload[len] sum8(payload)
 *     'V' len 48: draw a view (below), 'Q': quit
 *   A5 5A 'D' p s1 s2 x 192   the Z80 finished its pass p (after 'W'):
 *                      Fletcher sums of each of its rows as on screen
 *   C1                 64 more bytes may be sent (credit, while sending)
 *   AB                 stop
 * View payload (little-endian): type (0 Mandelbrot, 1 Julia), flags,
 *   maxit (16 bit), re, im, d, jre, jim as signed 4.60 (64 bit), then
 *   sym, flip, axis, hlog as the Z80 draws. Flags: 1 the Z80 draws its
 *   own picture (a correction will do), 2 guessing, 4 the 32-bit engine,
 *   8 the Z80's picture is complete already, 16 coarse periodicity,
 *   32 the reply at FAST: both sides switch after the view (fpi 60 ms
 *   later, the Next 2 frames), and back after it.
 *   Pixel (x, y) is re + (x - 128) d, im + (96 - y) d.
 * Pi -> Next, for 'V': either A5 5A 'W' p (wait: send 'D' after your
 *   pass p, then the correction comes), or at once A5 5A 'S', then
 *   records, at most 256 bytes ahead of the credit the Next has given:
 *   'R' row rep packbits...      a row; also fills the rep - 1 rows below
 *   'C' row rep src mode v0      a copy of row src (mode 0), or of it
 *                                mirrored (mode 1: x <- src[256 - x],
 *                                x = 0 <- v0); also fills rep - 1 below
 *   'P' row 1 n (x m-1 bytes[m]) x n   patches to the row on screen
 *   'K'                          nothing: the Pi is still working
 *   'E' sum8 ms16 how bad        end: sum of all record bytes before
 *                                'E', the Pi's time in ms, 0 (the whole
 *                                picture) or the pass corrected, rows
 *                                whose checksum didn't match
 *   The whole picture comes every 8th row first (rep 8), then the 4th,
 *   2nd and odd ones; a correction row by row.
 *   Before the header, 0 bytes (skipped) say the Pi is still working.
 * PackBits: c < 128: c + 1 literal bytes; c >= 128: c - 125 copies.
 * Colours as Fractus: 0 inside, (n - 1) mod 255 + 1 for an escape at the
 * n-th test (n = 1 when z0 itself is out).
 *
 * The exact picture is in doubles, or for deep views (d < 2^-24, all
 * the views the Pi alone draws) by perturbation around the centre (its
 * orbit in double-double), with
 * rebasing (Zhuoran) instead of glitch fixing. The Z80's picture is
 * simulated bit for bit (its engines, guessing, symmetry), so the Pi
 * knows what is on the Next's screen after each pass and how long the Z80
 * takes, and sends whatever is quicker: all of it now, or a correction
 * after a pass of the Z80's.
 */
#include <math.h>
#include <poll.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define W 256
#define H 192
#define IDLE_S 60
#define AHEAD 256
#define RATE 11000.0            /* bytes/s the Next takes at 115200 */
#define FAST B921600            /* flag 32: the reply at this (FAST_SH) */
#define FAST_RATE 40000.0       /* and the bytes/s the Next takes then */
static double rate = RATE;
#define PERT_D (1LL << 36)      /* d below this (4.60 units): perturbation
                                   (all the views the Pi alone draws) */
#define MAXIT 32768

static struct termios saved;
static int have_tty;
static uint8_t pic[H][W], done_row[H], sent[H];
static long credit;
static int aborted, in_stream;
static int hi;                  /* how much of "#FPI?" has come */
static double last_put;
static jmp_buf stop_jmp;
static FILE *flog;

/* The line's speed, both ways, once what was sent has gone. */
static void speed(speed_t b)
{
    struct termios t;
    if (tcgetattr(0, &t) != 0)
        return;
    cfsetispeed(&t, b);
    cfsetospeed(&t, b);
    tcsetattr(0, TCSADRAIN, &t);
}

static void restore(void)
{
    if (have_tty)
        tcsetattr(0, TCSADRAIN, &saved);
    have_tty = 0;
}

static void on_signal(int s)
{
    restore();
    _exit(128 + s);
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void put(const void *p, size_t n)
{
    const uint8_t *b = p;
    while (n) {
        ssize_t k = write(1, b, n);
        if (k <= 0)
            exit(1);
        b += k;
        n -= k;
    }
    last_put = now();
}

/* One byte from the Next, waiting up to ms (-1: none waiting -> -1). */
static int get(int ms)
{
    struct pollfd p = {0, POLLIN, 0};
    uint8_t c;
    if (poll(&p, 1, ms) <= 0)
        return -1;
    if (read(0, &c, 1) != 1)
        exit(0);
    return c;
}

/* Credit and stop bytes while sending. */
static void take(int ms)
{
    int c;
    while ((c = get(ms)) >= 0) {
        if (c == 0xC1)
            credit += 64;
        else if (c == 0xAB || c == '#') {   /* stop, or starting again */
            aborted = 1;
            hi = c == '#';
            return;
        }
        ms = 0;
    }
}

static uint8_t sum;
static int dry;                 /* only count: */
static long nbytes;

/* A record, as far as the credit goes at a time (a record can be longer
 * than the whole window); 3 s without credit and the Next is gone. */
static void record(const uint8_t *b, int n)
{
    nbytes += n;
    if (dry)
        return;
    for (int i = 0; i < n; i++)
        sum += b[i];
    double t0 = now();
    while (n > 0 && !aborted) {
        take(0);
        if (credit <= 0) {
            take(100);
            if (now() - t0 > 3.0)
                aborted = 1;
            continue;
        }
        int k = n < credit ? n : (int)credit;
        put(b, k);
        b += k;
        n -= k;
        credit -= k;
        t0 = now();
    }
}

static void start_stream(void)
{
    credit = AHEAD;
    sum = 0;
    nbytes = 3;
    if (!dry) {
        put("\xA5\x5A" "S", 3);
        credit -= 3;
        in_stream = 1;
    }
}

/* Called for each pixel worked out: hears the Next's stop, and after 0.5 s
 * without a byte sent keeps it listening (it gives up after 2 s): a 0
 * before the header (skipped there), a 'K' record in a stream. */
static void tick(void)
{
    static unsigned n;
    if (++n & 15)
        return;
    take(0);
    if (aborted)
        longjmp(stop_jmp, 1);
    if (now() - last_put < 0.5)
        return;
    if (!in_stream)
        put("", 1);
    else if (!dry)
        record((const uint8_t *)"K", 1);
}

/* --- the view ------------------------------------------------------------ */

static struct {
    int julia, flags, maxit, sym, flip, axis, hlog;
    int64_t re64, im64, d64;
    int32_t jre32, jim32;
    double re, im, d, jre, jim;
} v;

static int64_t i64(const uint8_t *p)
{
    uint64_t q = 0;
    for (int i = 7; i >= 0; i--)
        q = q << 8 | p[i];
    return (int64_t)q;
}

#define TWO60 1152921504606846976.0

/* --- double-double, for the perturbation's reference orbit --------------- */

typedef struct { double hi, lo; } dd;

static dd two_sum(double a, double b)
{
    double s = a + b, bb = s - a;
    return (dd){s, (a - (s - bb)) + (b - bb)};
}

static dd quick(double a, double b)
{
    double s = a + b;
    return (dd){s, b - (s - a)};
}

static void split(double a, double *h, double *l)
{
    double t = 134217729.0 * a;         /* 2^27 + 1 */
    *h = t - (t - a);
    *l = a - *h;
}

static dd two_prod(double a, double b)
{
    double p = a * b, ah, al, bh, bl;
    split(a, &ah, &al);
    split(b, &bh, &bl);
    return (dd){p, ((ah * bh - p) + ah * bl + al * bh) + al * bl};
}

static dd dd_add(dd a, dd b)
{
    dd s = two_sum(a.hi, b.hi), t = two_sum(a.lo, b.lo);
    s.lo += t.hi;
    s = quick(s.hi, s.lo);
    s.lo += t.lo;
    return quick(s.hi, s.lo);
}

static dd dd_mul(dd a, dd b)
{
    dd p = two_prod(a.hi, b.hi);
    p.lo += a.hi * b.lo + a.lo * b.hi;
    return quick(p.hi, p.lo);
}

static dd dd_neg(dd a)
{
    return (dd){-a.hi, -a.lo};
}

static dd dd_of(int64_t q)             /* 4.60 -> exact */
{
    double h = (double)q;
    double l = (double)(q - (int64_t)h);
    return (dd){h / TWO60, l / TWO60};
}

/* --- the exact picture ---------------------------------------------------- */

static int iter(double x, double y, double cx, double cy)
{
    if (!v.julia) {
        double q = (cx - 0.25) * (cx - 0.25) + cy * cy;
        if (q * (q + (cx - 0.25)) <= 0.25 * cy * cy)
            return 0;                       /* main cardioid */
        if ((cx + 1) * (cx + 1) + cy * cy <= 0.0625)
            return 0;                       /* period-2 bulb */
    }
    double sx = x, sy = y, cd = 0;
    int pk = 1, pw = 1, since = 0, cand = 0;
    for (int i = 0; i < v.maxit; i++) {
        double x2 = x * x, y2 = y * y;
        if (fabs(x) >= 2 || fabs(y) >= 2 || x2 + y2 >= 4)
            return i + 1;
        y = 2 * x * y + cy;
        x = x2 - y2 + cx;
        {
            double dist = fabs(x - sx) + fabs(y - sy);
            since++;
            if (cand && since == 2 * cand) {
                if (dist < 1e-12 && dist <= cd)
                    return 0;               /* periodic: inside */
                cand = 0;
            } else if (!cand && dist < 1e-12) {
                cand = since;
                cd = dist;
            }
        }
        if (--pk == 0) {
            sx = x;
            sy = y;
            since = cand = 0;
            if (pw < 0x40000000)
                pw *= 2;
            pk = pw;
        }
    }
    return 0;
}

/* Perturbation: reference orbits A (from the centre; for a Mandelbrot view
 * the orbit of 0, which also serves after rebasing) and B (Julia: the
 * orbit of 0), as doubles, with their lengths. */
static double ax_[MAXIT + 2], ay_[MAXIT + 2], bx_[MAXIT + 2], by_[MAXIT + 2];
static int alen, blen;

static int ref_orbit(dd x, dd y, dd cx, dd cy, double *ox, double *oy)
{
    int k;
    for (k = 0; k <= v.maxit; k++) {
        ox[k] = x.hi;
        oy[k] = y.hi;
        if (x.hi * x.hi + y.hi * y.hi > 16)
            break;
        dd x2 = dd_mul(x, x), y2 = dd_mul(y, y), xy = dd_mul(x, y);
        y = dd_add(dd_add(xy, xy), cy);
        x = dd_add(dd_add(x2, dd_neg(y2)), cx);
    }
    return k < v.maxit ? k : v.maxit;   /* the last valid index */
}

static void pert_setup(void)
{
    dd cr = dd_of(v.re64), ci = dd_of(v.im64), z = {0, 0};
    if (!v.julia) {
        alen = ref_orbit(z, z, cr, ci, ax_, ay_);
    } else {
        dd jr = {v.jre, 0}, ji = {v.jim, 0};
        alen = ref_orbit(cr, ci, jr, ji, ax_, ay_);
        blen = ref_orbit(z, z, jr, ji, bx_, by_);
    }
}

static int iter_pert(double dx, double dy)
{
    const double *rx = ax_, *ry = ay_;
    int len = alen, m = 0;
    double cdx = 0, cdy = 0;
    if (!v.julia) {                 /* z0 = c: the orbit of 0, one on */
        cdx = dx;
        cdy = dy;
        m = 1;
        if (len < 1) {              /* (the centre escapes at once) */
            m = 0;
        }
    }
    double tol = v.d > 2.5e-16 ? v.d : 2.5e-16;
    double srx = 1e300, sry = 1e300, sdx = 0, sdy = 0, cd = 0;
    int pk = 1, pw = 1, since = 0, cand = 0;
    for (int i = 0; i < v.maxit; i++) {
        double x = rx[m] + dx, y = ry[m] + dy;
        double x2 = x * x, y2 = y * y;
        if (fabs(x) >= 2 || fabs(y) >= 2 || x2 + y2 >= 4)
            return i + 1;
        {
            double dist = fabs((rx[m] - srx) + (dx - sdx))
                        + fabs((ry[m] - sry) + (dy - sdy));
            since++;
            if (cand && since == 2 * cand) {
                if (dist < tol && dist <= cd)
                    return 0;
                cand = 0;
            } else if (!cand && dist < tol) {
                cand = since;
                cd = dist;
            }
        }
        if (--pk == 0) {
            srx = rx[m];
            sry = ry[m];
            sdx = dx;
            sdy = dy;
            since = cand = 0;
            if (pw < 0x40000000)
                pw *= 2;
            pk = pw;
        }
        if (x2 + y2 < dx * dx + dy * dy || m >= len) {
            dx = x;                     /* rebase onto the orbit of 0 */
            dy = y;
            m = 0;
            if (v.julia) {
                rx = bx_;
                ry = by_;
                len = blen;
            }
        }
        double zx = rx[m], zy = ry[m];
        double nx = 2 * (zx * dx - zy * dy) + (dx * dx - dy * dy) + cdx;
        double ny = 2 * (zx * dy + zy * dx) + 2 * dx * dy + cdy;
        dx = nx;
        dy = ny;
        m++;
    }
    return 0;
}

static void calc_row(int r)
{
    if (v.d64 < PERT_D) {
        double dy = (96 - r) * v.d;
        for (int c = 0; c < W; c++) {
            tick();
            int n = iter_pert((c - 128) * v.d, dy);
            pic[r][c] = n ? (n - 1) % 255 + 1 : 0;
        }
    } else {
        double y = v.im + (96 - r) * v.d;
        for (int c = 0; c < W; c++) {
            double x = v.re + (c - 128) * v.d;
            tick();
            int n = v.julia ? iter(x, y, v.jre, v.jim) : iter(x, y, x, y);
            pic[r][c] = n ? (n - 1) % 255 + 1 : 0;
        }
    }
    done_row[r] = 1;
}

/* --- encoding ------------------------------------------------------------- */

static int packbits(const uint8_t *s, uint8_t *o)
{
    int i = 0, n = 0;
    while (i < W) {
        int run = 1;
        while (i + run < W && run < 130 && s[i + run] == s[i])
            run++;
        if (run >= 3) {
            o[n++] = run + 125;
            o[n++] = s[i];
            i += run;
            continue;
        }
        int j = i, lit = 0;     /* literal until a run of 3 starts */
        while (j < W && lit < 128) {
            if (j + 2 < W && s[j] == s[j + 1] && s[j] == s[j + 2])
                break;
            j++;
            lit++;
        }
        if (lit == 0) {         /* cannot happen (run < 3 here) */
            lit = 1;
            j = i + 1;
        }
        o[n++] = lit - 1;
        memcpy(o + n, s + i, lit);
        n += lit;
        i = j;
    }
    return n;
}

static int mirror_of(int r, int s)
{
    for (int c = 1; c < W; c++)
        if (pic[r][c] != pic[s][W - c])
            return 0;
    return 1;
}

/* Row r as the cheapest of a copy or mirror of a row the Next has right,
 * or PackBits. Returns the record length in buf. */
static int encode_row(int r, int rep, uint8_t *buf)
{
    int s;
    for (s = 0; s < H; s++)
        if (sent[s] && !memcmp(pic[s], pic[r], W)) {
            uint8_t b[] = {'C', r, rep, s, 0, 0};
            memcpy(buf, b, 6);
            return 6;
        }
    for (s = 0; s < H; s++)
        if (sent[s] && mirror_of(r, s)) {
            uint8_t b[] = {'C', r, rep, s, 1, pic[r][0]};
            memcpy(buf, b, 6);
            return 6;
        }
    buf[0] = 'R';
    buf[1] = r;
    buf[2] = rep;
    return 3 + packbits(pic[r], buf + 3);
}

static double t0;

static void end_record(int how, int bad)
{
    unsigned ms = (unsigned)((now() - t0) * 1000);
    uint8_t e[6] = {'E', sum, ms & 255, ms >> 8 & 255, how, bad};
    record(e, 6);
    in_stream = 0;
}

/* The whole picture, in passes. */
static void stream_full(void)
{
    static const int step[4] = {8, 4, 2, 1}, first[4] = {0, 4, 2, 1};
    uint8_t buf[8 + 2 * W];
    memset(sent, 0, sizeof sent);
    start_stream();
    for (int p = 0; p < 4 && !aborted; p++) {
        for (int r = first[p]; r < H && !aborted; r += p ? 2 * step[p] : 8) {
            if (sent[r])
                continue;
            if (!done_row[r])
                calc_row(r);
            int rep = 1;
            while (r + rep < H && !sent[r + rep] && rep < step[p])
                rep++;
            record(buf, encode_row(r, rep, buf));
            sent[r] = 1;
        }
    }
    if (!aborted)
        end_record(0, 0);
}

/* --- the Z80's picture, bit for bit (test.py, render.inc) ------------------ */

static int32_t XT[W], YT[H];            /* YT by logical row */
static uint8_t zs[H][W], zk[H][W];      /* the Z80's screen, known pixels */
static uint8_t snap[5][H][W], snapk[5][H][W];
static double tz[5], tacc;              /* the Z80's time to each pass */
static int per_on, npass, s_its;
static int e16cx, e16cy;

static int s16(int x)
{
    return (int16_t)(uint16_t)x;
}

static int sq16(int a)
{
    return (a * a + 2048) >> 12;
}

static int e16(int x, int y, int cx, int cy, int per)
{
    int n = v.maxit, sx = 0, sy = 0, pk = 1, pw = 1;
    x = s16(x);
    y = s16(y);
    if (per) {
        sx = x & 0xFFFF;
        sy = y & 0xFFFF;
    }
    for (;;) {
        int ax = abs(x), ay = abs(y);
        if (ax >= 0x2000 || ay >= 0x2000)
            break;
        int x2 = sq16(ax), y2 = sq16(ay);
        if ((x2 + y2) >> 8 >= 0x40)
            break;
        int nx = s16(x2 - y2 + cx);
        int al = ax & 255, ah = ax >> 8, bl = ay & 255, bh = ay >> 8;
        int mid = ah * bl + ((al * bl) >> 8) + al * bh;
        int p = (((ah * bh) << 5) & 0xFFFF) + (mid >> 3);
        if ((x < 0) != (y < 0))
            p = -p;
        y = s16(p + cy);
        x = nx;
        s_its++;
        if (per) {
            if ((x & 0xFFFF) == sx && (y & 0xFFFF) == sy)
                return 0;
            if (--pk == 0) {
                sx = x & 0xFFFF;
                sy = y & 0xFFFF;
                pw = pw < 0x8000 ? pw * 2 : 0x8000;
                if (pw > 0x8000)
                    pw = 0x8000;
                pk = pw;
            }
        }
        if (--n == 0)
            return 0;
    }
    return v.maxit - n + 1;
}

static uint32_t sq32(uint32_t a)
{
    uint64_t a0 = a & 255, a1 = a >> 8 & 255, a2 = a >> 16 & 255,
             a3 = a >> 24 & 255;
    uint64_t w16 = 2 * a0 * a2 + a1 * a1;
    uint64_t w24 = a0 * (2 * a3) + 2 * a1 * a2;
    uint64_t w32 = a1 * (2 * a3) + a2 * a2;
    uint64_t w40 = a2 * (2 * a3);
    uint64_t w48 = a3 * a3;
    uint64_t s = (w16 >> 8) + w24 + (w32 << 8) + (w40 << 16) + (w48 << 24);
    return (uint32_t)(s >> 4);
}

static int e32(int32_t x, int32_t y, int32_t cx, int32_t cy, int per,
               int coarse)
{
    int n = v.maxit, pk = 1, pw = 1;
    int32_t sx = x, sy = y;
    for (;;) {
        int neg = (x < 0) != (y < 0);
        int64_t ax = llabs((int64_t)x), ay = llabs((int64_t)y);
        if (ax >= 0x20000000 || ay >= 0x20000000)
            break;
        uint32_t x2 = sq32(ax), y2 = sq32(ay);
        if (((uint64_t)x2 + y2) >> 24 >= 0x40)
            break;
        uint32_t s2 = sq32(ax + ay);
        uint32_t p = s2 - x2 - y2;
        if (neg)
            p = -p;
        y = (int32_t)(p + (uint32_t)cy);
        x = (int32_t)(x2 - y2 + (uint32_t)cx);
        s_its++;
        if (per) {
            int same = coarse
                ? ((uint32_t)x >> 8) == ((uint32_t)sx >> 8) &&
                  ((uint32_t)y >> 8) == ((uint32_t)sy >> 8)
                : x == sx && y == sy;
            if (same)
                return 0;
            if (--pk == 0) {
                sx = x;
                sy = y;
                pw = pw >= 0x8000 ? 0x8000 : pw * 2;
                pk = pw;
            }
        }
        if (--n == 0)
            return 0;
    }
    return v.maxit - n + 1;
}

static int t16(int32_t e)              /* the 4.28 entry rounded to 4.12 */
{
    return s16((int)((e >> 16) + ((e >> 15) & 1)));
}

static int z_calc(int e, int d)
{
    int n;
    s_its = 0;
    tick();
    if (v.flags & 4) {
        int32_t x = XT[e], y = YT[d];
        n = v.julia ? e32(x, y, v.jre32, v.jim32, per_on, v.flags & 16)
                    : e32(x, y, x, y, per_on, v.flags & 16);
        tacc += 150e-6 + 135e-6 * s_its;
    } else {
        int x = t16(XT[e]), y = t16(YT[d]);
        n = v.julia ? e16(x, y, e16cx, e16cy, per_on)
                    : e16(x, y, x, y, per_on);
        tacc += 70e-6 + 26e-6 * s_its;
    }
    per_on = n == 0;
    return n ? (n - 1) % 255 + 1 : 0;
}

static void row_fill(int r, int x, int s, int col)
{
    for (int i = 0; i < s; i++) {
        zs[r][(x + i) & 255] = col;
        zk[r][(x + i) & 255] = 1;
    }
}

static void z_fill(int e, int d, int b, int col)
{
    for (int c = d; c < d + b; c++) {
        if (c >= v.hlog)
            break;
        int ph = v.flip ? 191 - c : c;
        row_fill(ph, e, b, col);
        if (v.sym == 1) {
            int m = 2 * v.axis - ph;
            if (m >= 0 && m < 192 && m != ph)
                row_fill(m, e, b, col);
        }
        if (v.sym == 2 && ph != 0) {
            int end = (-e) & 255, cnt = b;
            int st = (end - b + 1) & 255;
            if (e == 0)
                cnt--;
            if (cnt)
                row_fill(192 - ph, st, cnt, col);
        }
    }
}

static int z_get(int e, int d)
{
    return zs[v.flip ? 191 - d : d][e];
}

static void z_snap(int p)
{
    memcpy(snap[p], zs, sizeof zs);
    memcpy(snapk[p], zk, sizeof zk);
    tz[p] = tacc + 0.01 * p;            /* status lines between passes */
}

static void z_point(int e, int d, int s)
{
    z_fill(e, d, s, z_calc(e, d));
}

static void z_passn(int s)
{
    int bs = 2 * s;
    for (int by = 0; by <= v.hlog - 1; by += bs) {
        for (int bx = 0; bx < 256; bx += bs) {
            int c = z_get(bx, by), must = 0;
            if (bx + bs > 255 || by + bs > v.hlog - 1)
                must = 1;
            else if (z_get(bx + bs, by + bs) != c || z_get(bx, by + bs) != c
                     || z_get(bx + bs, by) != c)
                must = 1;
            if (!must)
                continue;
            z_point(bx + s, by, s);
            if (by + s <= v.hlog - 1) {
                z_point(bx, by + s, s);
                z_point(bx + s, by + s, s);
            }
        }
    }
}

/* The Z80's picture and its time to each pass; stops early (tz[1] past
 * SLOW, the later passes unknown) unless fix. A live correction can only
 * pay if the Z80 finishes within SLOW: about the longest full stream. */
#define SLOW 2.5
static void z_render(int fix)
{
    uint64_t t = (uint64_t)v.re64 - ((uint64_t)v.d64 << 7);
    for (int i = 0; i < W; i++, t += v.d64)
        XT[i] = (int32_t)(uint32_t)(t >> 32);
    t = (uint64_t)v.im64 + (uint64_t)v.d64 * 96;
    for (int r = 0; r < H; r++, t -= v.d64)
        YT[v.flip ? 191 - r : r] = (int32_t)(uint32_t)(t >> 32);
    e16cx = t16(v.jre32);
    e16cy = t16(v.jim32);
    memset(zk, 0, sizeof zk);
    memset(zs, 0, sizeof zs);
    per_on = 0;
    tacc = 0;
    for (int p = 0; p < 5; p++)
        tz[p] = 1e9;
    if (v.flags & 2) {
        npass = 4;
        for (int d = 0; d <= v.hlog - 1; d += 8) {
            for (int e = 0; e < 256; e += 8)
                z_fill(e, d, 8, z_calc(e, d));
            if (!fix && tacc > SLOW) {
                tz[1] = tacc;
                return;
            }
        }
        z_snap(1);
        z_passn(4);
        z_snap(2);
        z_passn(2);
        z_snap(3);
        z_passn(1);
    } else {
        npass = 1;
        for (int d = 0; d < v.hlog; d++) {
            for (int e = 0; e < 256; e++)
                z_fill(e, d, 1, z_calc(e, d));
            if (!fix && tacc > SLOW) {
                tz[1] = tacc;
                return;
            }
        }
    }
    if (v.sym == 2)
        for (int d = 97; d < 192; d++) {
            zs[d][0] = z_calc(0, d);
            zk[d][0] = 1;
        }
    z_snap(npass);
}

/* --- a correction of the Z80's picture after pass p ----------------------- */

static void fletcher(const uint8_t *row, uint8_t *s)
{
    unsigned a = 0, b = 0;
    for (int i = 0; i < W; i++) {
        a = (a + row[i]) & 255;
        b = (b + a) & 255;
    }
    s[0] = a;
    s[1] = b;
}

/* Patches to make row z into row e; the record length, or 9999. */
static int patch_row(int r, const uint8_t *z, uint8_t *buf)
{
    int n = 4, segs = 0, x = 0;
    buf[0] = 'P';
    buf[1] = r;
    buf[2] = 1;
    while (x < W) {
        if (z[x] == pic[r][x]) {
            x++;
            continue;
        }
        int end = x + 1;                /* join differences 2 or less apart */
        for (int k = x + 1; k < W && k - end <= 2; k++)
            if (z[k] != pic[r][k])
                end = k + 1;
        int len = end - x;
        if (len > 256 || n + 2 + len > 2 * W)
            return 9999;
        buf[n++] = x;
        buf[n++] = len - 1;
        memcpy(buf + n, pic[r] + x, len);
        n += len;
        segs++;
        x = end;
    }
    if (segs > 255)
        return 9999;
    buf[3] = segs;
    return n;
}

static int bad_rows;

/* sums: the Next's Fletcher sums per row (NULL: as simulated) */
static void stream_diff(int p, const uint8_t *sums)
{
    uint8_t buf[8 + 2 * W], s[2];
    memset(sent, 0, sizeof sent);
    start_stream();
    bad_rows = 0;
    for (int r = 0; r < H && !aborted; r++) {
        int known = !memchr(snapk[p][r], 0, W), ok = 0;
        if (known) {
            fletcher(snap[p][r], s);
            ok = !sums || (sums[2 * r] == s[0] && sums[2 * r + 1] == s[1]);
            if (!ok)
                bad_rows++;
        }
        if (ok && !memcmp(snap[p][r], pic[r], W)) {
            sent[r] = 1;
            continue;
        }
        int n = encode_row(r, 1, buf);
        if (ok) {
            uint8_t pb[8 + 2 * W];
            int m = patch_row(r, snap[p][r], pb);
            if (m < n) {
                memcpy(buf, pb, m);
                n = m;
            }
        }
        record(buf, n);
        sent[r] = 1;
    }
    if (!aborted)
        end_record(p, bad_rows);
}

/* --- serving a view ---------------------------------------------------------- */

static double el(void)
{
    return now() - t0;
}

static void say(const char *w, int p)
{
    uint8_t b[4] = {0xA5, 0x5A, w[0], p};
    put(b, 4);
}

/* After 'W': the Next's 'D' p and its sums; a stop, a hello or secs
 * without them: -1. */
static int wait_d(uint8_t *sums, double secs)
{
    double t = now();
    int st = 0;
    while (now() - t < secs) {
        int c = get(100);
        if (c < 0)
            continue;
        if (c == 0xAB || c == '#') {    /* stopped, or starting again */
            hi = c == '#';
            return -1;
        }
        if (st == 0)
            st = c == 0xA5;
        else if (st == 1)
            st = c == 0x5A ? 2 : c == 0xA5;
        else if (c != 'D')
            st = c == 0xA5;
        else {
            int p = get(500);
            for (int i = 0; i < 2 * H; i++) {
                int b = get(500);
                if (b < 0)
                    return -1;
                sums[i] = b;
            }
            return p;
        }
    }
    return -1;
}

static void serve(void)
{
    int best = 0;
    long full = 0, diff = 0;
    t0 = now();
    aborted = in_stream = 0;
    if (setjmp(stop_jmp)) {             /* stopped while working */
        dry = in_stream = 0;
        return;
    }
    memset(done_row, 0, sizeof done_row);
    if (v.d64 < PERT_D)
        pert_setup();
    if (v.flags & 1) {
        int fix = v.flags & 8;
        z_render(fix);
        if (fix || tz[npass] < SLOW) {   /* the Z80 is quick: compare */
            for (int r = 0; r < H; r++)
                if (!done_row[r])
                    calc_row(r);
            dry = 1;
            stream_full();
            full = nbytes;
            double cost = el() + full / rate;
            for (int p = fix ? npass : 1; p <= npass; p++) {
                stream_diff(p, NULL);
                double c = (fix ? 0 : tz[p]);
                if (c < el())
                    c = el();
                c += (4 + 2 * H + nbytes) / rate + 0.1;
                if (c < cost) {
                    cost = c;
                    best = p;
                    diff = nbytes;
                }
            }
            dry = 0;
        }
    }
    if (flog)
        fprintf(flog, "view d64=%lld flags=%d tz1=%.2f tzn=%.2f full=%ld"
                " diff=%ld best=%d t=%.3f\n", (long long)v.d64, v.flags,
                tz[1], tz[npass], full, diff, best, el());
    if (!best) {
        stream_full();
    } else {
        uint8_t sums[2 * H];
        say("W", best);
        int p = wait_d(sums, (v.flags & 8 ? 0 : tz[best]) + 5);
        if (p < 0)
            return;
        if (p < 1 || p > npass)         /* (can't be: every row is checked) */
            p = npass;
        stream_diff(p, sums);
        if (flog)
            fprintf(flog, "  diff after pass %d: %ld bytes, %d bad rows\n",
                    p, nbytes, bad_rows);
    }
    if (flog)
        fflush(flog);
}

int main(void)
{
    if (getenv("FPI_LOG"))
        flog = fopen(getenv("FPI_LOG"), "a");
    if (tcgetattr(0, &saved) == 0) {
        struct termios t = saved;
        cfmakeraw(&t);
        t.c_cc[VMIN] = 1;
        t.c_cc[VTIME] = 0;
        tcsetattr(0, TCSANOW, &t);
        have_tty = 1;
    }
    atexit(restore);
    signal(SIGTERM, on_signal);
    signal(SIGHUP, on_signal);
    signal(SIGINT, on_signal);
    put("FPI!", 4);
    double last = now();
    const char *hello = "#FPI?";
    while (now() - last < IDLE_S) {
        int c = get(1000);
        if (c < 0)
            continue;
        if (c == (uint8_t)hello[hi]) {
            if (!hello[++hi]) {
                put("FPI!", 4);
                last = now();
                hi = 0;
            }
            continue;
        }
        hi = c == '#';
        if (c != 0xA5 || get(200) != 0x5A)
            continue;
        int cmd = get(200), len = get(200);
        if (cmd < 0 || len < 0)
            continue;
        uint8_t pl[256], s = 0;
        int i;
        for (i = 0; i < len; i++) {
            int b = get(200);
            if (b < 0)
                break;
            pl[i] = b;
            s += b;
        }
        if (i < len || get(200) != s)
            continue;
        last = now();
        if (cmd == 'Q')
            break;
        if (cmd == 'V' && len == 48) {
            v.julia = pl[0] == 1;
            v.flags = pl[1];
            v.maxit = pl[2] | pl[3] << 8;
            if (v.maxit < 1 || v.maxit > MAXIT)
                v.maxit = 256;
            v.re64 = i64(pl + 4);
            v.im64 = i64(pl + 12);
            v.d64 = i64(pl + 20);
            if (v.d64 < 1)
                v.d64 = 1;
            v.jre32 = (int32_t)(i64(pl + 28) >> 32);
            v.jim32 = (int32_t)(i64(pl + 36) >> 32);
            v.re = v.re64 / TWO60;
            v.im = v.im64 / TWO60;
            v.d = v.d64 / TWO60;
            v.jre = v.jre32 / 268435456.0;
            v.jim = v.jim32 / 268435456.0;
            v.sym = pl[44];
            v.flip = pl[45];
            v.axis = pl[46];
            v.hlog = pl[47];
            if (v.hlog < 1 || v.hlog > H)
                v.hlog = H;
            int fast = (v.flags & 32) && have_tty;
            if (fast) {                 /* the Next follows 2 frames on */
                speed(FAST);
                usleep(60000);
            }
            rate = fast ? FAST_RATE : RATE;
            serve();
            if (fast)
                speed(B115200);
            last = now();
        }
    }
    return 0;
}
