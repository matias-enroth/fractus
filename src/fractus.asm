; fractus.asm: Fractus, a fractal explorer for the ZX Spectrum Next in the
; spirit of Fractint: fixed-point maths, solid guessing, symmetry,
; periodicity checking, colour cycling, and the Mandelbrot/Julia switch.
;
; Runs under the dezogif_ng stub for development (loadbin at $8000, run
; $8000), with no ROM or OS calls. Interrupts are IM 2 with our own table.
;
; Memory (64K view):
;   $0000-$3FFF  ROM / the stub (left alone)
;   $4000-$53FF  tilemap, 80x32 (tile, attribute)       bank 5, page 10
;   $5400-$63FF  tile definitions, 128 x 32 bytes        pages 10-11
;   $5420-$571F  JWBUF: Julia window pixels, in tiles 1-31 (never used)
;                (written while slot 3 still holds page 11)
;   $6000-$7FFF  slot 3: window onto one Layer 2 page while drawing
;   $8000-$B37F  code and data
;   $B380-$B77F  XT32: column real parts, 256 x 32 bit
;   $B780-$BA7F  YT32: row imaginary parts, 192 x 32 bit (the 16-bit
;                engine rounds these to 4.12 as it goes: xt16, yt16)
;   $BA80-$BAFF  STAT: status block for tests (docs/dev.md); the bench
;                view is loaded at STAT+64 ($BAC0)
;   $BB00-$BD3F  HIST: zoom history, 16 views of 36 bytes
;   $BD40-$BDFF  stack
;   $BE00-$BF00  IM 2 table (257 x $BF), $BFBF: jp isr
;   $C000-$FFFF  slots 6-7: square table, pages SQPAGE, SQPAGE+1
; Layer 2 is pages 16-21 (NR 0x12 = 8); a copy of the Mandelbrot picture
; is kept in pages 22-27 for the instant switch back from a Julia set.
;
; Numbers: view coordinates are 64-bit two's complement with 60 fraction
; bits (4.60, range +-8); the Z80's engines use the top 32 (4.28), the
; fast one the top 16 (4.12). The rest is for the Pi's deep zooms.

        DEVICE ZXSPECTRUMNEXT
        ORG 0x8000

TMAP    equ 0x4000
TDEF    equ 0x5400
L2WIN   equ 0x6000
XT32    equ 0xB380
YT32    equ 0xB780
STAT    equ 0xBA80
BENCHIN equ STAT+64             ; bench view (bench.py), kept by stat_init
TESTBUF equ 0x6000              ; engine test vectors (test.py), page 11
HIST    equ 0xBB00
JWBUF   equ 0x5420
STACK   equ 0xBE00
IMTAB   equ 0xBE00
ISRJP   equ 0xBFBF
SQTAB   equ 0xC000
SQPAGE  equ 28
L2PAGE  equ 16
BKPAGE  equ 22


; status block (offsets from STAT)
S_MAGIC equ 0                   ; "FR"
S_VER   equ 2
S_STATE equ 3                   ; 0 starting, 1 drawing, 2 done, 3 aborted
S_FRAMES equ 4                  ; frames the last picture took (16 bit)
S_PIX   equ 6                   ; pixels calculated (16 bit)
S_ITER  equ 8                   ; iterations (32 bit)
S_RENDERS equ 12                ; pictures finished (8 bit)
S_FRHI  equ 14                  ; frames, high 16 bits
S_TEST  equ 16                  ; engine test: see test_entry
S_PIB   equ 18                  ; bytes from the Pi for this picture (16 bit)
S_PIST  equ 20                  ; Pi: 1 on its way, 2 done, 3 stopped, 4 failed
S_PIMS  equ 22                  ; the Pi's own time for it, ms (16 bit)
S_PIHOW equ 24                  ; 0: the whole picture from the Pi; n: a
                                ; correction of the Z80's after its pass n
S_PIBAD equ 25                  ; rows the Pi had to resend whole (checksum)

        jr start                ; $8000: run
        jr cleanup              ; $8002: put the machine back
        jp test_entry           ; $8004: 16-bit engine test
        jp test32_entry         ; $8007: 32-bit engine test
        jp bench_entry          ; $800A: draw the view at BENCHIN

start:  di
        ld sp,STACK
        call init_check
        nextreg 0x07,3          ; 28 MHz
        call stat_init
        call video_init
        call make_sqtab
        call ui_init
        call view_home
        ei
        jp main

; Benchmark: as start, but the view is the 24 bytes at BENCHIN ($BAC0,
; view.inc), +24 = 1 forces the 32-bit engine, +25 = 0 turns guessing off.
bench_entry:
        di
        ld sp,STACK
        call init_check
        nextreg 0x07,3
        call stat_init
        call video_init
        call make_sqtab
        call ui_init
        call view_home          ; SPACE from a Julia view: the whole set
        ld hl,view
        ld de,mview
        ld bc,VSIZE
        ldir
        ld hl,BENCHIN           ; 4.28, as bench.py writes it
        call view_load
        ld a,(BENCHIN+24)
        ld (force32),a
        ld a,(BENCHIN+25)
        ld (guess_on),a
        xor a                   ; the Z80's own time
        ld (pi_on),a
        ei
        jp main

cleanup:
        di
        call pi_quit
        nextreg 0x53,11         ; slot 3 back to bank 5's top half
        nextreg 0x56,0          ; slots 6-7 as a 128K machine has them
        nextreg 0x57,1
        nextreg 0x69,0          ; Layer 2 off
        nextreg 0x6B,0          ; tilemap off
        nextreg 0x15,0          ; sprites off
        nextreg 0x68,0          ; ULA on
        im 1
        jr $

; The start-up code is overwritten by the tables at the first picture:
; each entry point runs once per load. Again: red border, stopped here.
init_check:
        ld hl,(XT32)
        ld de,'I'+'N'*256
        or a
        sbc hl,de
        ret z
        ld a,2
        out (0xFE),a
        jr $

stat_init:
        ld hl,STAT              ; the first 64 bytes: BENCHIN stays
        ld de,STAT+1
        ld bc,63
        ld (hl),0
        ldir
        ld hl,'F'+'R'*256
        ld (STAT+S_MAGIC),hl
        ld a,1
        ld (STAT+S_VER),a
        ret

        include "video.inc"
        include "engine.inc"
        include "engine32.inc"
        include "render.inc"
        include "pi.inc"
        include "view.inc"
        include "ui.inc"
        include "jwin.inc"
        include "main.inc"
        include "pal.inc"
        include "loc.inc"

code_end:
        ASSERT code_end <= XT32, "code runs into the tables"

; Run once at the start, then overwritten by the coordinate tables.
        ORG XT32
        include "init.inc"
init_end:
        ASSERT init_end <= STAT, "start-up code runs into STAT"
        SAVEBIN "fractus.bin", 0x8000, init_end - 0x8000

; The card version: bank 2 ($8000-$BFFF) only; starts at start with the
; stack at STACK. Needs core 3.0 or later.
        SAVENEX OPEN "fractus.nex", start, STACK
        SAVENEX CORE 3,0,0
        SAVENEX CFG 0
        SAVENEX BANK 2
        SAVENEX CLOSE
