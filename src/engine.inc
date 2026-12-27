; engine.inc: the fast iteration engine, 16-bit fixed point (4.12).
;
; z = z^2 + c with x, y, cx, cy as signed 4.12. Like Fractint's integer
; engines it never uses floating point:
;   x^2 and y^2 come from a table of squares (8192 entries for 0 <= a < 2.0,
;     16 KB in slots 6-7), so a square costs one lookup;
;   2xy is |x|*|y| from four 8x8 hardware multiplies (MUL D,E), keeping the
;     bits that matter, with the sign put back;
;   the bailout is |x| >= 2 or |y| >= 2 (both a compare of one byte), then
;     x^2 + y^2 >= 4;
;   periodicity checking (Brent's method: compare z with a saved z, saving
;     it again at doubling intervals) catches points inside the set early.
;     As in Fractint it is only switched on after a pixel that was inside,
;     since outside points pay for it without gaining anything.

maxit:  dw 256                  ; iteration limit (1-32767)
per_on: db 0                    ; 1: periodicity checking for this pixel
itdone: dw 0                    ; iterations the last e16/e32 call did
pk:     dw 0                    ; periodicity: iterations to the next save
pwin:   dw 0                    ; periodicity: the interval now


; HL = cx, DE = cy (4.12): the constant for the following e16 calls.
e16_setc:
        ld (e16.cx+1),hl
        ld (e16.cy+1),de
        ret

; HL = x, DE = y: the start of the orbit. Iterates at most (maxit) times.
; Out: HL = 0 if it never escaped, else the number of iterations done + 1.
; Uses all registers, IX, IY and AF'.
e16:    ld a,(maxit)
        ld iyl,a
        ld b,a
        ld a,(maxit+1)
        inc b
        dec b
        jr z,.lo0
        inc a                   ; a partial lap first: one more high count
.lo0:   ld iyh,a
        ld a,(per_on)
        or a
        ld a,0xC3               ; jp: no checking
        jr z,.setp
        ld a,l
        ld (.sxl+1),a
        ld a,h
        ld (.sxh+1),a
        ld a,e
        ld (.syl+1),a
        ld a,d
        ld (.syh+1),a
        ld bc,1
        ld (pk),bc
        ld (pwin),bc
        ld a,0x01               ; ld bc,nn: fall into the check
.setp:  ld (.per),a

.loop:  ld a,h
        xor d
        ex af,af'               ; F' sign = sign of x*y
        bit 7,h
        jr z,.ax
        xor a                   ; HL = -HL
        sub l
        ld l,a
        sbc a,a
        sub h
        ld h,a
.ax:    ld a,h
        cp 0x20
        jp nc,.esc              ; |x| >= 2
        bit 7,d
        jr z,.ay
        xor a
        sub e
        ld e,a
        sbc a,a
        sub d
        ld d,a
.ay:    ld a,d
        cp 0x20
        jp nc,.esc              ; |y| >= 2
        ld b,h
        ld c,l                  ; BC = |x|
        ex de,hl                ; HL = |y|
        push hl
        add hl,hl
        ld a,h
        or high SQTAB
        ld h,a
        ld a,(hl)
        inc l
        ld h,(hl)
        ld l,a                  ; HL = y^2
        ex de,hl                ; DE = y^2
        ld h,b
        ld l,c
        add hl,hl
        ld a,h
        or high SQTAB
        ld h,a
        ld a,(hl)
        inc l
        ld h,(hl)
        ld l,a                  ; HL = x^2
        ld a,l
        add a,e
        ld a,h
        adc a,d                 ; high byte of x^2 + y^2 (no carry: each < 4)
        cp 0x40
        jp nc,.esc1             ; x^2 + y^2 >= 4
        or a
        sbc hl,de
.cx:    ld de,0
        add hl,de               ; HL = x^2 - y^2 + cx = new x
        ex (sp),hl              ; HL = |y|, new x on the stack
        ; 2|x||y| >> 12 = |x||y| >> 11, with al=C ah=B bl=L bh=H:
        ; mid = ah*bl + al*bh + (al*bl >> 8); result = (ah*bh << 5) + (mid >> 3)
        ld d,c
        ld e,l
        mul d,e                 ; al*bl
        ld a,d
        ld d,b
        ld e,l
        mul d,e                 ; ah*bl
        add de,a
        ld ixh,d
        ld ixl,e
        ld d,c
        ld e,h
        mul d,e                 ; al*bh
        add ix,de               ; IX = mid
        ld d,b
        ld e,h
        mul d,e                 ; ah*bh
        ld b,5
        bsla de,b
        ex de,hl                ; HL = ah*bh << 5
        ld a,ixh
        ld d,a
        ld a,ixl
        ld e,a
        ld b,3
        bsrl de,b
        add hl,de               ; HL = 2|x||y|
        ex af,af'
        jp p,.pos
        xor a
        sub l
        ld l,a
        sbc a,a
        sub h
        ld h,a
.pos:
.cy:    ld de,0
        add hl,de
        ex de,hl                ; DE = new y
        pop hl                  ; HL = new x
.per:   jp .count               ; patched to ld bc,nn to check periodicity
        ld a,l
.sxl:   cp 0
        jr nz,.pnext
        ld a,h
.sxh:   cp 0
        jr nz,.pnext
        ld a,e
.syl:   cp 0
        jr nz,.pnext
        ld a,d
.syh:   cp 0
        jr z,.inside            ; z came back: a cycle, inside the set
.pnext: ld bc,(pk)
        dec bc
        ld a,b
        or c
        jr nz,.pk1
        ld a,l                  ; save z, double the interval
        ld (.sxl+1),a
        ld a,h
        ld (.sxh+1),a
        ld a,e
        ld (.syl+1),a
        ld a,d
        ld (.syh+1),a
        ld bc,(pwin)
        sla c
        rl b
        jr nc,.pw
        ld bc,0x8000
.pw:    ld (pwin),bc
.pk1:   ld (pk),bc
.count: dec iyl
        jp nz,.loop
        dec iyh
        jp nz,.loop
.inside:
        call .done
        ld hl,0
        ret
.esc1:  pop hl
.esc:   call .done
        inc hl                  ; done + 1
        ret
.done:  push iy                 ; iterations left: IY, less a lap if IYL > 0
        pop hl
        ld a,l
        or a
        jr z,.e1
        dec h
.e1:    ex de,hl
        ld hl,(maxit)
        or a
        sbc hl,de
        ld (itdone),hl
        ret

; --- engine test ------------------------------------------------------------
; Poke vectors at TESTBUF ($6000): +0 count (byte), then from +2 12 bytes each:
; x0, y0, cx, cy, maxit (16 bit each), periodicity flag (byte), 0. Run
; $8004. Each vector's maxit is replaced by e16's answer; STAT+S_TEST
; becomes $A5 when all are done. test.py writes and checks the vectors.

test_entry:
        di
        ld sp,STACK
        call init_check
        nextreg 0x07,3
        nextreg 0x56,SQPAGE
        nextreg 0x57,SQPAGE+1
        xor a
        ld (STAT+S_TEST),a
        call make_sqtab
        ld ix,TESTBUF+2
        ld a,(TESTBUF)
        ld b,a
.v:     push bc
        ld l,(ix+4)
        ld h,(ix+5)
        ld e,(ix+6)
        ld d,(ix+7)
        call e16_setc
        ld l,(ix+8)
        ld h,(ix+9)
        ld (maxit),hl
        ld a,(ix+10)
        ld (per_on),a
        ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+2)
        ld d,(ix+3)
        push ix
        call e16
        pop ix
        ld (ix+8),l
        ld (ix+9),h
        ld de,12
        add ix,de
        pop bc
        djnz .v
        ld a,0xA5
        ld (STAT+S_TEST),a
        jr $
