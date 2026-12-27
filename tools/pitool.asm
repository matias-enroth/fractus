; pitool.asm: talk to the Pi from under the dezogif_ng stub (development).
;
; The stub's own link is UART1 at 921600 through joystick port 2 (NR 0x0B
; io mode, bit 0 set). The Pi is UART1's other receive pin, so while this
; runs: the Copper (the stub's PC break) is stopped, NR 0x0B is 0 (UART1
; hears the Pi), UART1 runs at the Pi's speed. Then everything goes back,
; the FIFOs are emptied (so the stub sees none of the Pi's bytes) and it
; loops at `done` for `pause`.
;
; loadbin pitool.bin 0x6000 (code + parameters, written by pitool.py), the
; bytes to send at TXBUF, run 0x6000; afterwards read P_RXCNT/P_STATUS and
; the bytes received at RXBUF.

        DEVICE ZXSPECTRUMNEXT
        ORG 0x6000

TXBUF   equ 0x6400              ; up to 0x7FFF
RXBUF   equ 0xC000              ; up to 0xFFFF

        jr start
        ds 0x10-2
P_TXLEN:  dw 0                  ; +0x10 bytes to send
P_IDLE:   dw 1000               ; +0x12 stop after this many ms with nothing heard
P_MAX:    dw 20000              ; +0x14 and after this many ms in all
P_LINEMS: dw 0                  ; +0x16 pause after each LF sent (ms)
P_RXCNT:  dw 0                  ; +0x18 out: bytes received
P_STATUS: db 0                  ; +0x1A out: 1 done, +2 if the RX FIFO overflowed
P_NR0B:   db 0                  ; +0x1B saved
P_NR62:   db 0                  ; +0x1C saved
P_TIM:    db 0                  ; +0x1D NR 0x11 & 7
          ds 2
P_PRE:    ds 16                 ; +0x20 prescaler for the Pi, per video timing
P_PRE2:   ds 16                 ; +0x30 prescaler to put back (921600)

start:  di
        ld sp,0x6000
        nextreg 0x07,3
        xor a
        ld (P_STATUS),a
        ld hl,0
        ld (P_RXCNT),hl
        ld hl,RXBUF
        ld (rxptr),hl
        ld a,0x0B
        call rdreg
        ld (P_NR0B),a
        ld a,0x62
        call rdreg
        ld (P_NR62),a
        ld a,0x11
        call rdreg
        and 7
        ld (P_TIM),a
        nextreg 0x62,0          ; Copper stopped: no PC break meanwhile
        nextreg 0x0B,0          ; UART1 hears the Pi
        ld a,0xA0
        call rdreg
        or 0x30                 ; Pi UART on GPIO 14/15, Rx/Tx for the Pi
        nextreg 0xA0,a          ; (a .nex load clears it; left on)
        ld hl,P_PRE
        call setbaud
        call flush
        ld hl,(P_MAX)
        ld (maxms),hl

        ld hl,TXBUF
        ld de,(P_TXLEN)
.t:     ld a,d
        or e
        jr z,.idle
.tw:    call rxpoll
        ld bc,0x133B
        in a,(c)
        bit 1,a                 ; TX FIFO full?
        jr nz,.tw
        ld a,(hl)
        out (c),a
        inc hl
        dec de
        cp 10
        jr nz,.t
        push hl
        push de
        ld hl,(P_LINEMS)
.lw:    ld a,h
        or l
        jr z,.ld
        call ms
        dec hl
        jr .lw
.ld:    pop de
        pop hl
        jr .t

.idle:  ld hl,(P_IDLE)
        ld (idle),hl
.il:    call ms
        ld hl,(maxms)
        ld a,h
        or l
        jr z,.fin
        dec hl
        ld (maxms),hl
        ld hl,(idle)
        ld a,h
        or l
        jr z,.fin
        dec hl
        ld (idle),hl
        jr .il

.fin:   ld hl,P_PRE2
        call setbaud
        ld a,(P_NR0B)
        nextreg 0x0B,a
        call flush
        ld bc,0x153B
        ld a,0x40               ; UART1 selected, prescaler untouched
        out (c),a
        ld a,(P_NR62)
        nextreg 0x62,a
        ld hl,P_STATUS
        set 0,(hl)
done:   jr done

; About 1 ms of listening (28 MHz): any byte heard restarts the idle count.
ms:     push hl
        push de
        ld e,200
.m:     call rxpoll
        dec e
        jr nz,.m
        pop de
        pop hl
        ret

; Take everything waiting in the RX FIFO. Keeps HL, DE.
rxpoll: push hl
.r:     ld bc,0x133B
        in a,(c)
        bit 2,a
        jr z,.no
        ld hl,P_STATUS
        set 1,(hl)
.no:    rra
        jr nc,.x
        inc b                   ; 0x143B
        in a,(c)
        ld hl,(rxptr)
        bit 7,h                 ; keep in 0xC000-0xFFFF
        jr z,.r
        ld (hl),a
        inc hl
        ld (rxptr),hl
        ld hl,(P_RXCNT)
        inc hl
        ld (P_RXCNT),hl
        ld hl,(P_IDLE)
        ld (idle),hl
        jr .r
.x:     pop hl
        ret

; HL = prescaler table: select UART1 and set its speed
setbaud:
        ld a,(P_TIM)
        add a,a
        add hl,a
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld bc,0x153B
        ld a,0x50               ; UART1, prescaler bits 16:14 = 0
        out (c),a
        ld bc,0x143B
        ld a,e
        and 0x7F
        out (c),a
        ld a,e
        rla
        ld a,d
        rla                     ; prescaler bits 14:7
        or 0x80
        out (c),a
        ret

flush:  ld bc,0x163B
        ld a,0x98               ; reset, 8N1
        out (c),a
        ld a,0x18
        out (c),a
        ret

rdreg:  ld bc,0x243B
        out (c),a
        inc b
        in a,(c)
        ret

rxptr:  dw 0
idle:   dw 0
maxms:  dw 0

        ASSERT $ <= TXBUF
        SAVEBIN "pitool.bin",0x6000,$-0x6000
