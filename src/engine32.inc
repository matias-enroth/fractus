; engine32.inc: the deep engine, 32-bit fixed point (4.28).
;
; Takes over from e16 when a pixel gets smaller than 4 units of 4.12
; (zoom about x12), down to pixels of 16 units of 4.28 (about x200000),
; where the Pi alone draws, or PRECISION LIMIT without it. Same bailout and periodicity
; checking as e16. Squares only: 2xy = (|x| + |y|)^2 - x^2 - y^2, so one
; routine does all the multiplying, eight 8x8 MULs a square.

z32:                            ; all 4.28, little endian
zx:     ds 4
zy:     ds 4
cx32:   ds 4
cy32:   ds 4
ax32:   ds 4
ay32:   ds 4
x2:     ds 4
y2:     ds 4
sm32:   ds 4                    ; |x| + |y|
s2:     ds 4                    ; its square
sx32:   ds 4                    ; periodicity: the saved z
sy32:   ds 4
cnt32:  dw 0                    ; iterations left
sgn32:  db 0
per_coarse: db 0                ; 1: periodicity compares the top 24 bits
sq_dst: dw 0
sq_s:   ds 5                    ; s0-s4 (s3, s4 only for the last step)

; a = (HL), 4 bytes, 0 <= a < 4.0 -> (DE) = a*a >> 28
sq_from:
        ld (sq_dst),de
        ld b,(hl)
        inc hl
        ld a,(hl)
        ld ixh,a
        inc hl
        ld a,(hl)
        ld ixl,a
        inc hl
        ld a,(hl)
        ld iyh,a
        add a,a
        ld iyl,a
        ; fall through
; B = a0, IXH = a1, IXL = a2, IYH = a3, IYL = 2 a3 -> (sq_dst) = a*a >> 28.
; With the bytes' products wN at bit N of a*a:
;   S = (w16 >> 8) + w24 + w32 << 8 + w40 << 16 + w48 << 24, result S >> 4
;   w16 = 2 a0 a2 + a1 a1      w24 = a0 (2 a3) + 2 a1 a2
;   w32 = a1 (2 a3) + a2 a2    w40 = a2 (2 a3)     w48 = a3 a3
; (the products below bit 16 change the result by less than 1/8).
sq32:   ld d,b
        ld e,ixl
        mul d,e                 ; a0 a2
        ex de,hl
        ld c,0
        add hl,hl
        rl c                    ; C:HL = 2 a0 a2
        ld d,ixh
        ld e,d
        mul d,e                 ; a1 a1
        add hl,de
        jr nc,.a1
        inc c
.a1:    ld l,h                  ; >> 8
        ld h,c
        ld c,0
        ld d,b
        ld e,iyl
        mul d,e                 ; a0 (2 a3)
        add hl,de
        jr nc,.a2
        inc c
.a2:    ld d,ixh
        ld e,ixl
        mul d,e                 ; a1 a2, twice
        add hl,de
        jr nc,.a3
        inc c
.a3:    add hl,de
        jr nc,.a4
        inc c
.a4:    ld a,l
        ld (sq_s),a             ; s0
        ld l,h
        ld h,c
        ld c,0
        ld d,ixh
        ld e,iyl
        mul d,e                 ; a1 (2 a3)
        add hl,de
        jr nc,.a5
        inc c
.a5:    ld d,ixl
        ld e,d
        mul d,e                 ; a2 a2
        add hl,de
        jr nc,.a6
        inc c
.a6:    ld a,l
        ld (sq_s+1),a           ; s1
        ld l,h
        ld h,c
        ld c,0
        ld d,ixl
        ld e,iyl
        mul d,e                 ; a2 (2 a3)
        add hl,de
        jr nc,.a7
        inc c
.a7:    ld a,l
        ld (sq_s+2),a           ; s2
        ld l,h
        ld h,c
        ld d,iyh
        ld e,d
        mul d,e                 ; a3 a3
        add hl,de
        ld (sq_s+3),hl          ; s3, s4
        ld b,4                  ; result byte k = (s(k+1):s(k)) >> 4
        ld hl,(sq_dst)
        ld de,(sq_s)
        bsrl de,b
        ld (hl),e
        inc hl
        ld de,(sq_s+1)
        bsrl de,b
        ld (hl),e
        inc hl
        ld de,(sq_s+2)
        bsrl de,b
        ld (hl),e
        inc hl
        ld de,(sq_s+3)
        bsrl de,b
        ld (hl),e
        ret

; (HL) 32-bit signed -> (DE) = its absolute value. A = the top byte of it.
abs32:  inc hl
        inc hl
        inc hl
        bit 7,(hl)
        dec hl
        dec hl
        dec hl
        jr nz,.neg
        ldi
        ldi
        ldi
        ld a,(hl)
        ld (de),a
        ret
.neg:   xor a
        sub (hl)
        ld (de),a
        inc hl
        inc de
        ld a,0
        sbc a,(hl)
        ld (de),a
        inc hl
        inc de
        ld a,0
        sbc a,(hl)
        ld (de),a
        inc hl
        inc de
        ld a,0
        sbc a,(hl)
        ld (de),a
        ret

; DE:HL = -DE:HL
        MACRO NEG32
        xor a
        sub l
        ld l,a
        ld a,0
        sbc a,h
        ld h,a
        ld a,0
        sbc a,e
        ld e,a
        ld a,0
        sbc a,d
        ld d,a
        ENDM

; DE:HL (0 <= it < 4.0) -> sq32's registers, then square it into (HL') ...
; here: into the 4 bytes at addr.
        MACRO SQUARE addr
        ld b,l
        ld a,h
        ld ixh,a
        ld a,e
        ld ixl,a
        ld a,d
        ld iyh,a
        add a,a
        ld iyl,a
        ld hl,addr
        ld (sq_dst),hl
        call sq32
        ENDM

; Iterate from z = (zx, zy) with c = (cx32, cy32). Out as e16: HL = 0 if it
; never escaped, else iterations done + 1. The count runs in BC'.
e32:    ld hl,(maxit)
        push hl
        exx
        pop bc
        exx
        ld a,(per_on)
        or a
        jr z,.loop
        ld hl,zx                ; periodicity: save z, interval 1
        ld de,sx32
        ld bc,8
        ldir
        ld hl,1
        ld (pk),hl
        ld (pwin),hl
.loop:  ld a,(zx+3)
        ld b,a
        ld a,(zy+3)
        xor b
        ld (sgn32),a
        ld hl,(zx)              ; |x|
        ld de,(zx+2)
        bit 7,d
        jr z,.xp
        NEG32
.xp:    ld a,d
        cp 0x20
        jp nc,.esc              ; |x| >= 2
        ld (ax32),hl
        ld (ax32+2),de
        SQUARE x2
        ld hl,(zy)              ; |y|
        ld de,(zy+2)
        bit 7,d
        jr z,.yp
        NEG32
.yp:    ld a,d
        cp 0x20
        jp nc,.esc              ; |y| >= 2
        ld (ay32),hl
        ld (ay32+2),de
        SQUARE y2
        ld hl,(x2)              ; x^2 + y^2 >= 4?
        ld de,(y2)
        add hl,de
        ld hl,(x2+2)
        ld de,(y2+2)
        adc hl,de
        ld a,h
        cp 0x40
        jp nc,.esc
        ld hl,(ax32)            ; (|x| + |y|)^2
        ld de,(ay32)
        add hl,de
        push hl
        ld hl,(ax32+2)
        ld de,(ay32+2)
        adc hl,de
        ex de,hl
        pop hl
        SQUARE s2
        ; 2|x||y| = s2 - x2 - y2, signed, + cy -> zy
        ld hl,(s2)
        ld de,(x2)
        or a
        sbc hl,de
        ld b,h
        ld c,l
        ld hl,(s2+2)
        ld de,(x2+2)
        sbc hl,de
        ex de,hl                ; DE:BC = s2 - x2
        ld hl,(y2)
        ex de,hl                ; HL = hi, DE = y2 lo
        push hl
        ld h,b
        ld l,c
        or a
        sbc hl,de
        ld b,h
        ld c,l
        pop hl
        ld de,(y2+2)
        sbc hl,de               ; HL:BC = 2|x||y|
        ld a,(sgn32)
        bit 7,a
        jr z,.pos
        xor a                   ; negate HL:BC
        sub c
        ld c,a
        ld a,0
        sbc a,b
        ld b,a
        ld a,0
        sbc a,l
        ld l,a
        ld a,0
        sbc a,h
        ld h,a
.pos:   ex de,hl                ; DE:BC
        ld hl,(cy32)
        add hl,bc
        ld (zy),hl
        ld hl,(cy32+2)
        adc hl,de
        ld (zy+2),hl
        ; zx = x2 - y2 + cx
        ld hl,(x2)
        ld de,(y2)
        or a
        sbc hl,de
        ld b,h
        ld c,l
        ld hl,(x2+2)
        ld de,(y2+2)
        sbc hl,de
        ex de,hl                ; DE:BC
        ld hl,(cx32)
        add hl,bc
        ld (zx),hl
        ld hl,(cx32+2)
        adc hl,de
        ld (zx+2),hl
        ; periodicity
        ld a,(per_on)
        or a
        jp z,.count
        ld a,(per_coarse)       ; pixels of 2048 units or more: close
        or a                    ; enough is the top 24 bits, as Fractint's
        jr z,.fine              ; tolerance tied to the pixel size
        ld hl,(zx+1)
        ld de,(sx32+1)
        or a
        sbc hl,de
        jr nz,.pn
        ld a,(sx32+3)
        ld hl,zx+3
        cp (hl)
        jr nz,.pn
        ld hl,(zy+1)
        ld de,(sy32+1)
        or a
        sbc hl,de
        jr nz,.pn
        ld a,(sy32+3)
        ld hl,zy+3
        cp (hl)
        jr z,.inside
        jr .pn
.fine:  ld hl,(zx)
        ld de,(sx32)
        or a
        sbc hl,de
        jr nz,.pn
        ld hl,(zx+2)
        ld de,(sx32+2)
        sbc hl,de
        jr nz,.pn
        ld hl,(zy)
        ld de,(sy32)
        sbc hl,de
        jr nz,.pn
        ld hl,(zy+2)
        ld de,(sy32+2)
        sbc hl,de
        jr z,.inside
.pn:    ld hl,(pk)
        dec hl
        ld a,h
        or l
        jr nz,.pk
        ld hl,zx
        ld de,sx32
        ld bc,8
        ldir
        ld hl,(pwin)
        add hl,hl
        jr nc,.pw
        ld hl,0x8000
.pw:    ld (pwin),hl
.pk:    ld (pk),hl
.count: exx
        dec bc
        ld a,b
        or c
        exx
        jp nz,.loop
.inside:
        call .done
        ld hl,0
        ret
.esc:   call .done
        inc hl
        ret
.done:  exx
        push bc
        exx
        pop de
        ld hl,(maxit)
        or a
        sbc hl,de
        ld (itdone),hl
        ret

; --- engine test: as test_entry, 32-bit vectors -------------------------------
; At TESTBUF ($6000): count, 0, then 24 bytes each: x0, y0, cx, cy (32 bit each),
; maxit (16 bit), periodicity flag, 0, then 4 spare. maxit is replaced by
; the answer. STAT+S_TEST = $A6 when done. Run $8007.

test32_entry:
        di
        ld sp,STACK
        nextreg 0x07,3
        xor a
        ld (STAT+S_TEST),a
        ld hl,TESTBUF+2
        ld a,(TESTBUF)
        ld b,a
.v:     push bc
        push hl
        ld de,zx
        ld bc,16
        ldir                    ; zx, zy, cx32, cy32
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (maxit),de
        ld a,(hl)
        ld (per_on),a
        call e32
        ex de,hl
        pop hl
        push hl
        ld bc,16
        add hl,bc
        ld (hl),e
        inc hl
        ld (hl),d
        pop hl
        ld bc,24
        add hl,bc
        pop bc
        djnz .v
        ld a,0xA6
        ld (STAT+S_TEST),a
        jr $
