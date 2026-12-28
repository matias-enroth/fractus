; pi.inc: the Pi draws the exact picture (pi/fpi.c on the Pi, protocol there).
;
; Each picture: the view goes to the Pi, and the Z80 starts its own as
; always. When the Pi's rows come, the Z80 stops and writes them in, every
; 8th row first (filled down), then the rest. If the Pi doesn't answer,
; the Z80's picture goes on and the Pi is off (A turns it on again). If
; the stream breaks, the picture starts again, once more with the Pi, then
; without it.
;
; The Pi's UART is UART1, which the stub also uses (joystick port 2, NR
; 0x0B io mode, 921600). While a picture comes from the Pi: Copper stopped
; (the stub's PC break), NR 0x0B = 0 (UART1 hears the Pi), 115200; then
; all of it back. Without the stub the same steps do no harm.

PI_TX   equ 0x133B              ; read: status; write: send
PI_RX   equ 0x143B              ; read: byte; write: prescaler
PI_SEL  equ 0x153B
PI_FRM  equ 0x163B

pi_on:   db 1                   ; use the Pi
pi_live: db 0                   ; a picture is on its way from it
pi_pic:  db 0                   ; the picture on screen is the Pi's
pi_s0b:  db 0
pi_s62:  db 0
pi_cnt:  db 0                   ; bytes since the last credit
pi_sum:  db 0
pi_t:    db 0
pi_row:  db 0
pi_rep:  db 0
pi_fast: db 1                   ; the picture at FAST_BAUD (off after a failure)
pi_try:  db 0                   ; a broken stream since the last good one
pi_only: db 0                   ; this view is beyond the Z80: the Pi alone
pi_fix:  db 0                   ; the Z80's picture is complete: the Pi
                                ; corrects it (A on a finished picture)
pi_skip: db 0                   ; the Z80 draws nothing this time
pi_wait: db 0                   ; the Pi waits for the end of this pass
pi_sp:   dw 0
CMD_REDO equ 11                 ; do_cmd: draw the view again

; UART prescalers per video timing (NR 0x11): 115200 for the Pi, and the
; stub's 921600 to put back (as the stub works it out)
pi_b115: dw 243,248,256,260,269,278,286,234
pi_b921: db 30,31,31,32,33,34,35,29
FAST_SH equ 0                   ; the Pi's fast rate: 921600 >> FAST_SH

s_hello: db "#FPI?",13,0
s_run:   db 3,21,"/root/fractus/fpi",13,0
s_fpi:   db "FPI!",0
s_quit:  db 0xAB,0xA5,0x5A,"Q",1,0xFF,0xFF,0 ; stop, quit (len 1: no 0s)

rdnr:   ld e,a                  ; A = Next register -> its value (DE
.l:     ld bc,0x243B            ; gone). Read twice, each after its own
        out (c),e               ; select, until the two agree: the stub's
        inc b                   ; Copper NMI (DI can't stop it) selects
        in d,(c)                ; registers of its own, and one wrong read
        dec b                   ; of NR 0x62 here left its PC break off
        out (c),e               ; for good
        inc b
        in a,(c)
        cp d
        jr nz,.l
        ret

pi_timing:
        ld a,0x11
        call rdnr
        and 7
        ret

; HL = prescaler: UART1 selected, its speed set
pi_setb:
        ld bc,PI_SEL
        ld a,0x50
        out (c),a
        ld b,HIGH PI_RX
        ld a,l
        and 0x7F
        out (c),a
        ld a,l
        rla
        ld a,h
        rla
        or 0x80
        out (c),a
        ret

pi_open:
        ld a,0x0B
        call rdnr
        ld (pi_s0b),a
        ld a,0x62
        call rdnr
        ld (pi_s62),a
        ld a,0xA0
        call rdnr
        or 0x30                 ; Pi UART on GPIO 14/15, the Pi's way round
        nextreg 0xA0,a
        nextreg 0x62,0
        nextreg 0x0B,0
        call pi_timing
        add a,a
        ld hl,pi_b115
        add hl,a
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        call pi_setb
pi_flush:
        ld bc,PI_FRM
        ld a,0x98               ; empty the FIFOs, 8N1
        out (c),a
        ld a,0x18
        out (c),a
        ret

pi_close:
        xor a
        ld (pi_live),a
        ld (pi_wait),a
        call pi_b9
        call pi_setb
        ld a,(pi_s0b)
        nextreg 0x0B,a
        call pi_flush
        ld bc,PI_SEL
        ld a,0x40
        out (c),a
        ld a,(pi_s62)
        nextreg 0x62,a
        ret

; HL = the prescaler for 921600 at this video timing
pi_b9:  call pi_timing
        ld hl,pi_b921
        add hl,a
        ld l,(hl)
        ld h,0
        ret

pi_tx:  push bc                 ; send A
        push af
        ld bc,PI_TX
.w:     in a,(c)
        bit 1,a
        jr nz,.w
        pop af
        out (c),a
        pop bc
        ret

pi_txs: push bc                 ; send A, adding it to the sum
        ld c,a
        ld a,(pi_sum)
        add a,c
        ld (pi_sum),a
        ld a,c
        pop bc
        jr pi_tx

pi_puts:
        ld a,(hl)
        or a
        ret z
        call pi_tx
        inc hl
        jr pi_puts

pi_rx:  ld bc,PI_TX             ; C: A = a byte; NC: none
        in a,(c)
        rra
        ret nc
        inc b
        in a,(c)
        scf
        ret

; Wait B frames at most for "FPI!". Z: heard.
pi_magic:
        ld a,(frames)
        add a,b
        ld (pi_t),a
        ld hl,s_fpi
.l:     ld a,(pi_t)
        ld b,a
        ld a,(frames)
        cp b
        jr z,.no
        call pi_rx
        jr nc,.l
        cp (hl)
        jr nz,.re
        inc hl
        ld a,(hl)
        or a
        ret z
        jr .l
.re:    ld hl,s_fpi
        cp (hl)
        jr nz,.l
        inc hl
        jr .l
.no:    or 1
        ret

pi_tx0: ld b,4                  ; four zero bytes
.z:     xor a
        call pi_txs
        djnz .z
        ret

pi_tx64:                        ; (HL) 4.28 as 4.60, HL += 4
        call pi_tx0
        ld b,4
.v:     ld a,(hl)
        call pi_txs
        inc hl
        djnz .v
        ret

; At the start of a picture: hello, start fpi if it isn't running. The
; UART stays open for pi_view.
pi_hello:
        xor a
        ld (pi_pic),a
        ld (pi_only),a
        ld a,(pi_on)
        or a
        ret z
        call pi_open
        ld hl,s_hello
        call pi_puts
        ld b,15
        call pi_magic
        ret z
        ld hl,s_run
        call pi_puts
        ld b,150
        call pi_magic
        ret z
        jp pi_fail

; The view (tables made, engine chosen) to the Pi; is it beyond the Z80?
pi_view:
        ld a,(pi_on)
        or a
        ret z
        ld hl,(view+V_D+1)      ; d below D_PIONLY units of 4.28
        ld a,(view+V_D+3)
        or h
        or l
        jr nz,.z80
        ld a,(view+V_D)
        cp D_PIONLY
        jr nc,.z80
        ld a,1
        ld (pi_only),a
.z80:   ld hl,0xA5 + 0x5A * 256
        ld a,l
        call pi_tx
        ld a,h
        call pi_tx
        ld a,'V'
        call pi_tx
        ld a,48
        call pi_tx
        xor a
        ld (pi_sum),a
        ld a,(view+V_TYPE)
        call pi_txs
        ld c,0                  ; flags
        ld a,(pi_only)
        or a
        jr nz,.f1
        set 0,c                 ; the Z80 draws: a correction will do
.f1:    ld a,(guess_on)
        or a
        jr z,.f2
        set 1,c
.f2:    ld a,(use32)
        or a
        jr z,.f3
        set 2,c
.f3:    ld a,(pi_fix)
        or a
        jr z,.f4
        set 3,c                 ; and it is complete already
.f4:    ld a,(per_coarse)
        or a
        jr z,.f5
        set 4,c
.f5:    ld a,(pi_fast)
        or a
        jr z,.f6
        set 5,c                 ; the reply at 921600 >> FAST_SH
.f6:    ld a,c
        call pi_txs
        ld a,(view+V_MAXIT)
        call pi_txs
        ld a,(view+V_MAXIT+1)
        call pi_txs
        ld hl,view+V_REL        ; re, im, d
        ld b,24
.v:     ld a,(hl)
        call pi_txs
        inc hl
        djnz .v
        ld hl,view+V_JRE        ; jre, jim
        call pi_tx64
        call pi_tx64
        ld hl,sym               ; sym, flip, axis, hlog: as the Z80 draws
        ld b,4
.s:     ld a,(hl)
        call pi_txs
        inc hl
        djnz .s
        ld a,(pi_sum)
        call pi_tx
        ld a,(pi_fast)          ; fast: once the frame is out (2 frames;
        or a                    ; fpi waits 60 ms before it answers)
        jr z,.slow
        ld a,(frames)
        ld b,a
.fw:    ld a,(frames)
        sub b
        cp 2
        jr c,.fw
        call pi_b9
        ld b,FAST_SH
        inc b
        jr .sh
.sl:    add hl,hl
.sh:    djnz .sl
        call pi_setb
.slow:  ld a,1
        ld (pi_live),a
        ld (STAT+S_PIST),a
        xor a
        ld (pi_cnt),a
        ld (pi_wait),a
        ld h,a
        ld l,a
        ld (STAT+S_PIB),hl
        ld a,(frames)
        ld (pi_t),a
        ret

; After each pass of the Z80's: if the Pi waits for this pass, the
; checksums of its rows go to it and the correction comes back. NZ: the
; picture is done, or stopped.
pi_pass:
        ld a,(pi_wait)
        or a
        ret z
        ld b,a
        ld a,(pass_no)
        cp b
        jr nc,.sync
        xor a
        ret
.sync:  xor a
        ld (pi_wait),a
        ld a,0xA5
        call pi_tx
        ld a,0x5A
        call pi_tx
        ld a,'D'
        call pi_tx
        ld a,(pass_no)
        call pi_tx
        ld d,0                  ; each row: s1 = sum, s2 = sum of s1s
.r:     ld a,d
        call l2_row
        ld bc,0
.l:     ld a,(hl)
        add a,c
        ld c,a
        add a,b
        ld b,a
        inc l
        jr nz,.l
        ld a,c
        call pi_tx
        ld a,b
        call pi_tx
        inc d
        ld a,d
        cp 192
        jr nz,.r
        jp pi_stream

; From poll while pi_live. Z: go on drawing; NZ: stop (the Pi's picture
; is done, cmd 0, or a command came).
pi_poll:
        ld a,(pi_wait)          ; waiting for a pass: nothing comes
        or a
        jr nz,.go
        ld bc,PI_TX
        in a,(c)
        rra
        jp c,pi_stream
        ld a,(pi_t)
        ld b,a
        ld a,(frames)
        sub b
        cp 150                  ; 3 s and not a word: off
        jr c,.go
        ld a,(pi_skip)          ; (and if the Z80 isn't drawing, again)
        or a
        jr nz,pi_redo
        jr pi_fail
.go:    xor a
        ret

; The stream broke: the Pi's rows may be on screen, so the picture starts
; again, with the Pi once more, then without it. NZ.
pi_bad: ld sp,(pi_sp)
pi_redo:
        call pi_fail
        xor a                   ; and at 115200 from now on
        ld (pi_fast),a
        ld hl,pi_try
        ld a,(hl)
        ld (hl),1
        or a
        jr nz,.off
        inc a
        ld (pi_on),a
.off:   di
        ld a,CMD_REDO
        call post
        ei
        or 1
        ret

; The Pi is silent: off, the Z80's picture goes on. Z.
pi_fail:
        ld a,0xAB               ; in case it is still sending
        call pi_tx
        call pi_close
        xor a
        ld (pi_on),a
        ld a,4
        ld (STAT+S_PIST),a
        ld hl,uiflags
        set UF_STATUS,(hl)
        xor a
        ret

; Leaving Fractus: fpi gives the Pi's console back at once.
pi_quit:
        ld a,(pi_on)
        or a
        ret z
        ld a,(STAT+S_PIST)
        or a
        ret z                   ; never talked to it
        ld a,(pi_live)
        or a
        call z,pi_open          ; (open already while it sends)
        ld hl,s_quit
        call pi_puts
        ld hl,0                 ; let the bytes go out first
.w:     dec hl
        ld a,h
        or l
        jr nz,.w
        jp pi_close

; A command while the Pi sends: tell it to stop, let the line go quiet.
pi_abort:
        ld sp,(pi_sp)
pi_end2:
        ld a,0xAB
        call pi_tx
        ld a,(frames)
        ld (pi_row),a           ; 1 s at most
.d:     ld a,(frames)
        ld (pi_t),a
.d1:    ld a,(pi_row)
        ld b,a
        ld a,(frames)
        sub b
        cp 50
        jr nc,.dx
        call pi_rx
        jr c,.d
        ld a,(pi_t)
        ld b,a
        ld a,(frames)
        sub b
        cp 10
        jr c,.d1
.dx:
        call pi_close
        ld a,3
        ld (STAT+S_PIST),a
        ld a,(cmd)
        or a
        ret

; Before a command is carried out: no picture from the Pi any more.
pi_end: ld a,(pi_live)
        or a
        ret z
        jr pi_end2

; The next byte from the Pi, with credit every 64 bytes. Keeps BC, DE,
; HL. Gives up (pi_bad) after 2 s; a command stops it (pi_abort).
pi_get: push bc
        ld a,(frames)
        ld (pi_t),a
.w:     ld bc,PI_TX
        in a,(c)
        rra
        jr c,.got
        ld a,(cmd)
        or a
        jr nz,pi_abort
        ld a,(uiflags)
        or a
        jr z,.t
        push de
        push hl
        call ui_inline
        pop hl
        pop de
.t:     ld a,(pi_t)
        ld b,a
        ld a,(frames)
        sub b
        cp 100
        jr c,.w
        jp pi_bad
.got:   inc b
        in a,(c)
        ld b,a
        ld a,(pi_sum)
        add a,b
        ld (pi_sum),a
        push hl
        ld hl,(STAT+S_PIB)
        inc hl
        ld (STAT+S_PIB),hl
        pop hl
        ld a,(pi_cnt)
        inc a
        and 63
        ld (pi_cnt),a
        ld a,0xC1               ; 64 more
        call z,pi_tx
        ld a,b
        pop bc
        ret

; The Pi's picture: records into Layer 2 through JWBUF (a row).
pi_stream:
        ld (pi_sp),sp
        ld d,0                  ; 256 bytes before the header at most
.s0:    call pi_get
        or a                    ; (0: the Pi still working, not counted)
        jr z,.s0
.s1:    dec d
        jp z,pi_bad
        cp 0xA5
        jr nz,.s0
        call pi_get
        cp 0x5A
        jr nz,.s1
        call pi_get
        cp 'W'
        jr z,.w
        cp 'S'
        jr nz,.s1
        xor a
        ld (pi_sum),a
        ld (pi_cnt),a
        inc a                   ; the Z80 stops: "FROM THE PI", not its
        ld (pi_skip),a          ; pass (the Pi gives credit, so no hurry)
        call status_draw
.rec:   call pi_get
        cp 'E'
        jp z,.end
        cp 'K'                  ; the Pi still working
        jr z,.rec
        ld e,a
        call pi_get
        ld (pi_row),a
        call pi_get
        ld (pi_rep),a
        ld a,e
        cp 'R'
        jr z,.r
        cp 'P'
        jr z,.pt
        cp 'C'
        jp nz,pi_bad
        call pi_get             ; a copy of row src
        ld d,a
        call pi_get
        ld e,a                  ; mode
        call pi_get
        ld (JWBUF),a            ; x = 0 for mode 1
        ld a,d
        call l2_row
        ld a,e
        or a
        jr nz,.mir
        ld de,JWBUF
        ld bc,256
        ldir
        jr .put
.mir:   ld l,255                ; x <- src[256 - x]
        ld de,JWBUF+1
        ld b,255
.m:     ld a,(hl)
        ld (de),a
        dec l
        inc de
        djnz .m
        jr .put
.w:     call pi_get             ; the Pi waits for the end of a pass
        ld hl,npass             ; (1 to npass; else npass)
        dec a
        cp (hl)
        jr c,.w1
        ld a,(hl)
        dec a
.w1:    inc a
        ld (pi_wait),a
        xor a
        ret
.pt:    ld a,(pi_row)           ; patches to the row as it is
        call l2_row
        ld de,JWBUF
        ld bc,256
        ldir
        call pi_get
        ld c,a                  ; segments: x, n - 1, n bytes
.sg:    call pi_get
        ld hl,JWBUF
        add hl,a
        call pi_get
        ld b,a
        inc b
.pb:    call pi_get
        ld (hl),a
        inc hl
        djnz .pb
        dec c
        jr nz,.sg
        jr .put
.r:     ld de,JWBUF             ; PackBits
.p:     call pi_get
        cp 128
        jr nc,.run
        inc a
        ld b,a
.lit:   call pi_get
        ld (de),a
        inc de
        djnz .lit
        jr .pe
.run:   sub 125
        ld b,a
        call pi_get
.rl:    ld (de),a
        inc de
        djnz .rl
.pe:    ld hl,JWBUF+256
        or a
        sbc hl,de
        jr z,.put
        jr nc,.p
        jp pi_bad
.put:   ld a,(pi_rep)
        ld b,a
        ld a,(pi_row)
        ld c,a
.pl:    ld a,c
        cp 192
        jp nc,pi_bad
        push bc
        call l2_row
        ex de,hl
        ld hl,JWBUF
        ld bc,256
        ldir
        pop bc
        inc c
        djnz .pl
        jp .rec
.end:   ld a,(pi_sum)
        sub 'E'
        ld e,a                  ; the sum before 'E'
        call pi_get
        cp e
        jp nz,pi_bad
        call pi_get
        ld (STAT+S_PIMS),a
        call pi_get
        ld (STAT+S_PIMS+1),a
        call pi_get             ; how: 0 all of it, n after pass n
        ld (STAT+S_PIHOW),a
        call pi_get             ; rows whose checksum didn't match
        ld (STAT+S_PIBAD),a
        call pi_close
        ld a,2
        ld (STAT+S_PIST),a
        ld a,1
        ld (pi_pic),a
        xor a
        ld (pi_try),a
        call render_fin
        ld a,1                  ; NZ with cmd 0: the picture is done
        or a
        ret
