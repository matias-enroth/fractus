; view.inc: where we are in the plane, and 64-bit helpers.
;
; A view is its centre (re, im), the size of a pixel (d), the type, the
; Julia constant and the iteration limit. re, im and d are 4.60 (64 bit):
; the high 32 bits at V_RE, V_IM, V_D are the 4.28 the Z80's engines use,
; the low 32 bits below them (V_REL, ...) are for deep zooms, where only
; the Pi can draw. The Julia constant is 4.28. The screen's pixel (px, py)
; is re + (px - 128) d, im + (96 - py) d.

V_REL   equ 0                   ; re, low 32 bits
V_RE    equ 4                   ; re, high 32 bits (4.28)
V_IML   equ 8
V_IM    equ 12
V_DL    equ 16
V_D     equ 20
V_TYPE  equ 24                  ; 0 Mandelbrot, 1 Julia
V_JRE   equ 25                  ; 4.28
V_JIM   equ 29
V_MAXIT equ 33
VSIZE   equ 36
NHIST   equ 16

; A view as BENCHIN has it: 24 bytes, all 4.28
; (re, im, d, type, jre, jim, maxit, 0).
T_JULIA equ 1

D_MAND  equ 0x00333333          ; 3.2 / 256: the whole set across
D_JULIA equ 0x0039999A          ; 3.6 / 256
D_MAX   equ 0x00800000          ; 8.0 / 256: the most zoomed out
D_E16   equ 0x00040000          ; below this the 4.12 engine is too coarse
D_PIMIN equ 256                 ; the smallest d in 4.60 units, with the Pi
                                ; (without it 1 unit of 4.28)
D_PIONLY equ 16                 ; d below 16 units of 4.28: the Pi alone

view:   ds VSIZE                ; the view now
mview:  ds VSIZE                ; the Mandelbrot view left by SPACE
mview_ok: db 0                  ; 1: the backup pages hold mview's picture
hist    equ HIST                ; VSIZE * NHIST bytes (fractus.asm)
hist_n: db 0

; derived by view_tables
sym:    db 0                    ; 1: mirror about the real axis
flip:   db 0                    ; 1: logical row ly is physical 191 - ly
axis:   db 0                    ; physical row of the real axis
hlog:   dw 192                  ; logical rows to calculate

; --- the home views -------------------------------------------------------

view_zero:
        ld hl,view
        ld b,VSIZE
        xor a
.z:     ld (hl),a
        inc hl
        djnz .z
        ret

view_home:                      ; the whole Mandelbrot set
        call view_zero
        ld hl,-0x0C000000 & 0xFFFF      ; re = -0.75
        ld (view+V_RE),hl
        ld hl,(-0x0C000000 >> 16) & 0xFFFF
        ld (view+V_RE+2),hl
        ld hl,D_MAND & 0xFFFF
        ld (view+V_D),hl
        ld hl,D_MAND >> 16
        ld (view+V_D+2),hl
        ld hl,256
        ld (view+V_MAXIT),hl
        ret

; HL = a 24-byte 4.28 view (BENCHIN) -> the view, low parts 0.
view_load:
        push hl
        call view_zero
        pop hl
        ld de,view+V_RE
        call cp32
        ld de,view+V_IM
        call cp32
        ld de,view+V_D
        call cp32
        ld de,view+V_TYPE       ; type, jre, jim, maxit
        ld bc,11
        ldir
        ret

; Same type and constant, back to the whole picture.
view_reset:
        ld a,(view+V_TYPE)
        or a
        jr nz,.j
        ld hl,(view+V_MAXIT)
        push hl
        call view_home
        pop hl
        ld (view+V_MAXIT),hl
        ret
.j:     ld hl,view              ; centre 0, low parts 0
        ld b,V_D
        xor a
.z:     ld (hl),a
        inc hl
        djnz .z
        ld hl,D_JULIA & 0xFFFF
        ld (view+V_D),hl
        ld hl,D_JULIA >> 16
        ld (view+V_D+2),hl
        ret

; --- history ----------------------------------------------------------------

hist_push:                      ; the view now onto the history
        ld a,(hist_n)
        cp NHIST
        jr c,.room
        ld hl,hist+VSIZE        ; full: drop the oldest
        ld de,hist
        ld bc,VSIZE*(NHIST-1)
        ldir
        ld a,NHIST-1
.room:  ld e,a
        inc a
        ld (hist_n),a
        ld d,VSIZE
        mul d,e
        ld hl,hist
        add hl,de
        ex de,hl
        ld hl,view
        ld bc,VSIZE
        ldir
        ret

hist_pop:                       ; NZ and the view back, or Z if empty
        ld a,(hist_n)
        or a
        ret z
        dec a
        ld (hist_n),a
        ld e,a
        ld d,VSIZE
        mul d,e
        ld hl,hist
        add hl,de
        ld de,view
        ld bc,VSIZE
        ldir
        or 1
        ret

; --- 64-bit helpers (little endian, in memory) -----------------------------

cp32:   ld bc,4                 ; (DE) = (HL), HL and DE move on
        ldir
        ret

cp64:   ld bc,8                 ; (DE) = (HL)
        ldir
        ret

set64:  ex de,hl                ; (DE) = HL, unsigned
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld b,6
.z:     ld (hl),0
        inc hl
        djnz .z
        ret

add64:  ld b,8                  ; (DE) += (HL)
        or a
.l:     ld a,(de)
        adc a,(hl)
        ld (de),a
        inc hl
        inc de
        djnz .l
        ret

sub64:  ld b,8                  ; (DE) -= (HL)
        or a
.l:     ld a,(de)
        sbc a,(hl)
        ld (de),a
        inc hl
        inc de
        djnz .l
        ret

neg64:  ld b,8                  ; (HL) = -(HL)
        or a
        ld c,0
.l:     ld a,c
        sbc a,(hl)
        ld (hl),a
        inc hl
        djnz .l
        ret

shl64:  ld b,8                  ; (HL) <<= 1
        or a
.l:     rl (hl)
        inc hl
        djnz .l
        ret

shr64:  ld de,7                 ; (HL) >>= 1, unsigned
        add hl,de
        ld b,8
        or a
.l:     rr (hl)
        dec hl
        djnz .l
        ret

; (m_r) = (m_a) * BC, low 64 bits, unsigned
mul64x16:
        push bc
        ld hl,0
        ld de,m_r
        call set64
        ld hl,m_a
        ld de,m_t
        call cp64
        pop bc
.l:     ld a,b
        or c
        ret z
        srl b
        rr c
        jr nc,.n
        push bc
        ld hl,m_t
        ld de,m_r
        call add64
        pop bc
.n:     push bc
        ld hl,m_t
        call shl64
        pop bc
        jr .l

; (m_r) = (m_a) * HL with HL signed
mul64xs16:
        bit 7,h
        jr z,.p
        xor a
        sub l
        ld c,a
        sbc a,a
        sub h
        ld b,a
        call mul64x16
        ld hl,m_r
        jp neg64
.p:     ld b,h
        ld c,l
        jp mul64x16

; (dv_n) = (dv_n) / (dv_d), (dv_r) = remainder; unsigned, restoring.
; dv_q is dv_n.
div64:  ld hl,0
        ld de,dv_r
        call set64
        ld b,64
.l:     push bc
        ld hl,dv_n              ; shift n left into r
        call shl64
        ld hl,dv_r
        ld b,8
.r:     rl (hl)
        inc hl
        djnz .r
        ld hl,dv_r              ; t = r - d: keep it if no borrow
        ld de,dv_t
        call cp64
        ld hl,dv_d
        ld de,dv_t
        call sub64
        jr c,.no
        ld hl,dv_t
        ld de,dv_r
        call cp64
        ld hl,dv_n
        set 0,(hl)              ; quotient bit (n becomes q)
.no:    pop bc
        djnz .l
        ret

; (dv_n) /= HL, remainder in (dv_r)
div_hl: ld de,dv_d
        call set64
        jr div64

m_a:    ds 8
m_t:    ds 8
m_r:    ds 8
dv_n:   ds 8
dv_q    equ dv_n
dv_d:   ds 8
dv_r:   ds 8
dv_t:   ds 8
t64:    ds 8
t64b:   ds 8
pt_re:  ds 8                    ; pt_at's point (tc_fix uses t64b)
pt_im:  ds 8

; --- keeping a view sane, and the derived tables ---------------------------

; d within [the least, D_MAX], the centre within +-4. The least d is
; D_PIMIN units of 4.60 with the Pi on, 1 unit of 4.28 without it, but
; only for a new zoom: view_clamp1 leaves a view deeper than the Z80 as
; it is (drawn by the Z80 at its own limit, view_tables).
view_clamp1:
        ld a,1
        jr vc_in
view_clamp:
        ld a,(pi_on)
vc_in:  ld (vc_in.pi+1),a
        ld hl,(view+V_D+2)
        ld de,D_MAX >> 16       ; high word above D_MAX's?
        or a
        sbc hl,de
        jr c,.small
        ld hl,D_MAX >> 16
        ld (view+V_D+2),hl
        ld hl,0
        ld (view+V_D),hl
        ld (view+V_DL),hl
        ld (view+V_DL+2),hl
        jr .dok
.small: ld hl,view+V_D          ; d >= 1 unit of 4.28?
        ld b,4
        xor a
.o:     or (hl)
        inc hl
        djnz .o
        jr nz,.dok
.pi:    ld a,0                  ; (pi_on, or 1)
        or a
        jr nz,.pip
        ld hl,1                 ; no Pi: 1 unit of 4.28
        ld (view+V_D),hl
        dec hl
        ld (view+V_DL),hl
        ld (view+V_DL+2),hl
        jr .dok
.pip:   ld hl,(view+V_DL+2)
        ld a,h
        or l
        jr nz,.dok
        ld hl,(view+V_DL)
        ld de,D_PIMIN
        or a
        sbc hl,de
        jr nc,.dok
        ld (view+V_DL),de
.dok:   ld ix,view+V_RE
        call .one
        ld ix,view+V_IM
.one:   ld a,(ix+3)             ; |v| >= 4.0: top byte beyond 0x40 / 0xC0
        bit 7,a
        jr nz,.neg
        cp 0x40
        ret c
        ld a,0xFF
        ld c,0x3F
        jr .set
.neg:   cp 0xC0
        ret nc
        xor a
        ld c,0xC0
.set:   ld b,7
        push ix
        pop hl
        ld de,-4
        add hl,de
.s:     ld (hl),a
        inc hl
        djnz .s
        ld (hl),c
        ret

; Build XT32/YT32 for the view now, and decide symmetry: for a
; Mandelbrot view that the real axis crosses, im is first moved (by less
; than half a pixel) so the axis lies exactly on a pixel row. The tables
; are the high 32 bits of the 64-bit coordinates.
view_tables:
        call view_clamp1
        ld a,(pi_on)            ; no Pi and d under 1 unit of 4.28: the
        or a                    ; tables at 1 unit, the view kept as it is
        jr nz,vt_go
        ld hl,view+V_D
        ld b,4
.z:     or (hl)
        inc hl
        djnz .z
        jr nz,vt_go
        ld hl,view
        ld de,JWBUF
        ld bc,24
        push bc
        push de
        push hl
        ldir
        ld hl,view+V_DL
        ld (hl),c               ; (BC = 0) d = 2^32 units of 4.60
        ld de,view+V_DL+1
        ld bc,7
        ldir
        ld a,1
        ld (view+V_D),a
        call vt_go
        pop de
        pop hl
        pop bc
        ldir
        ret
vt_go:
        xor a
        ld (sym),a
        ld (flip),a
        ld hl,192
        ld (hlog),hl
        ld a,(view+V_TYPE)
        or a
        jr z,.msym
        ld hl,view+V_REL        ; a Julia set centred on 0: half-turn
        ld b,16                 ; symmetry, rows 0-96 calculated
        xor a
.jz:    or (hl)
        inc hl
        djnz .jz
        jp nz,.nosym
        ld a,2
        ld (sym),a
        ld a,96
        ld (axis),a
        ld hl,97
        ld (hlog),hl
        jp .nosym
.msym:
        ; k = round(im / d), signed; symmetric if |k| <= 95
        ld hl,view+V_IML
        ld de,dv_n
        call cp64
        ld a,(dv_n+7)
        ld (.sgn),a
        bit 7,a
        jr z,.pos
        ld hl,dv_n
        call neg64
.pos:   ld hl,view+V_DL         ; n += d/2 to round
        ld de,t64
        call cp64
        ld hl,t64
        call shr64
        ld hl,t64
        ld de,dv_n
        call add64
        ld hl,view+V_DL
        ld de,dv_d
        call cp64
        call div64
        ld hl,dv_q+1
        ld b,7
        xor a
.qz:    or (hl)
        inc hl
        djnz .qz
        jr nz,.nosym
        ld a,(dv_q)
        cp 96
        jr nc,.nosym
        ; im = +-k*d exactly
        ld l,a
        ld h,0
        ld a,(.sgn)
        bit 7,a
        jr z,.kp
        xor a
        sub l
        ld l,a
        sbc a,a
        ld h,a
.kp:    push hl
        ld hl,view+V_DL
        ld de,m_a
        call cp64
        pop hl
        push hl
        call mul64xs16
        ld hl,m_r
        ld de,view+V_IML
        call cp64
        pop hl                  ; axis row = 96 + k
        ld a,l
        add a,96
        ld (axis),a
        ld b,a
        ld a,1
        ld (sym),a
        ld a,b
        cp 96
        jr nc,.nf
        ld a,1
        ld (flip),a
        ld a,191
        sub b
.nf:    inc a                   ; hlog = logical axis row + 1
        ld l,a
        ld h,0
        ld (hlog),hl
.nosym:
        ; XT32: re - 128 d, then + d each column
        ld hl,view+V_DL
        ld de,t64
        call cp64
        ld b,7
.x7:    push bc
        ld hl,t64
        call shl64
        pop bc
        djnz .x7
        ld hl,view+V_REL
        ld de,t64b
        call cp64
        ld hl,t64
        ld de,t64b
        call sub64
        ld de,XT32
        ld b,0
.xl:    push bc
        ld hl,t64b+4
        call cp32
        push de
        ld hl,view+V_DL
        ld de,t64b
        call add64
        pop de
        pop bc
        djnz .xl
        ; YT32: physical row 0 is im + 96 d, then - d each row
        ld hl,view+V_DL
        ld de,t64
        call cp64
        ld b,5
.y5:    push bc
        ld hl,t64
        call shl64
        pop bc
        djnz .y5                ; 32 d
        ld hl,t64
        ld de,t64b
        call cp64
        ld hl,t64b
        call shl64              ; 64 d
        ld hl,t64
        ld de,t64b
        call add64              ; 96 d
        ld hl,view+V_IML
        ld de,t64b
        call add64
        ld c,0                  ; physical row
.yl:    ld a,(flip)
        or a
        ld a,c
        jr z,.yn
        ld a,191
        sub c
.yn:    ld l,a                  ; logical row -> YT32 + 4 * it
        ld h,0
        add hl,hl
        add hl,hl
        ld de,YT32
        add hl,de
        ex de,hl
        push bc
        ld hl,t64b+4
        call cp32
        ld hl,view+V_DL
        ld de,t64b
        call sub64
        pop bc
        inc c
        ld a,c
        cp 192
        jr nz,.yl
        ret
.sgn:   db 0

; The 16-bit engine's coordinates: the 4.28 table entry rounded to 4.12.
; xt16: A = column, yt16: A = logical row -> HL. Changes A, DE.
xt16:   ld de,XT32+1
        jr t16
yt16:   ld de,YT32+1
t16:    ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,de
        ld a,(hl)
        rla                     ; byte 1's bit 7 rounds
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ex de,hl
        ret nc
        inc hl
        ret

; The 4.12 Julia constant from the view
julia_c16:
        ld a,(view+V_JRE+1)
        rla
        ld hl,(view+V_JRE+2)
        ld bc,0
        adc hl,bc
        ld a,(view+V_JIM+1)
        rla
        ld de,(view+V_JIM+2)
        ex de,hl
        adc hl,bc
        ex de,hl
        ret

; --- zooming -------------------------------------------------------------------

; HL = signed pixel offset: (t64) = HL * d
off_d:  push hl
        ld hl,view+V_DL
        ld de,m_a
        call cp64
        pop hl
        call mul64xs16
        ld hl,m_r
        ld de,t64
        jp cp64

; Zoom so the box (centre bcx, bcy, width bw) fills the screen.
zoom_in:
        call hist_push
        call box_offsets        ; HL = bcx - 128, DE = bcy - 96
        push de
        call off_d
        ld hl,t64
        ld de,view+V_REL
        call add64              ; re += (bcx - 128) d
        pop hl
        call off_d
        ld hl,t64
        ld de,view+V_IML
        call sub64              ; im -= (bcy - 96) d
        ld hl,view+V_DL         ; d = d * bw / 256
        ld de,m_a
        call cp64
        ld a,(s_bw)
        ld c,a
        ld b,0
        call mul64x16
        ld hl,m_r+1
        ld de,view+V_DL
        ld bc,7
        ldir
        xor a
        ld (de),a
        jp view_clamp           ; (no Pi: no deeper than the Z80 goes)

; Zoom out so the screen now fits in the box.
zoom_out:
        call hist_push
        ld hl,view+V_DL         ; d = d * 256 / bw
        ld de,dv_n+1
        ld bc,7
        ldir
        xor a
        ld (dv_n),a
        ld hl,(s_bw)
        ld h,0
        call div_hl
        ld hl,dv_q
        ld de,view+V_DL
        call cp64
        call view_clamp
        call box_offsets
        push de
        call off_d
        ld hl,t64
        ld de,view+V_REL
        call sub64              ; re -= (bcx - 128) d_new
        pop hl
        call off_d
        ld hl,t64
        ld de,view+V_IML
        jp add64                ; im += (bcy - 96) d_new

box_offsets:                    ; HL = bcx - 128, DE = bcy - 96 (signed),
        ld hl,s_bcx             ; the box as it was at the key press
.at:    ld a,(hl)               ; (or HL = bcx: the box now)
        inc hl
        ld b,(hl)
        sub 128
        ld l,a
        sbc a,a
        ld h,a
        ld a,b
        sub 96
        ld e,a
        sbc a,a
        ld d,a
        ret

; The point under the box centre (or the screen centre) into the view's
; Julia constant (V_JRE, V_JIM), 4.28.
centre_to_julia:
        call box_offsets
        ld a,(s_box_on)
        call pt_at
        ld hl,pt_re+4
        ld de,view+V_JRE
        call cp32
        ld hl,pt_im+4
        ld de,view+V_JIM
        jp cp32

; (pt_re, pt_im) = the point HL, DE pixels right of and below the screen
; centre (A = 0: the centre itself), 4.60
pt_at:  or a
        jr nz,.b
        ld h,a
        ld l,a
        ld d,a
        ld e,a
.b:     push de
        call off_d
        ld hl,view+V_REL
        ld de,pt_re
        call cp64
        ld hl,t64
        ld de,pt_re
        call add64
        pop hl
        call off_d
        ld hl,view+V_IML
        ld de,pt_im
        call cp64
        ld hl,t64
        ld de,pt_im
        jp sub64

; --- printing numbers ------------------------------------------------------------

; Digits after the point for the view's coordinates: enough to tell its
; pixels apart, 8 to 17.
fix_digits:
        ld hl,view+V_DL+7
        ld c,63
.by:    ld a,(hl)
        or a
        jr nz,.bi
        dec hl
        ld a,c
        sub 8
        ld c,a
        jr .by
.bi:    rla
        jr c,.m
        dec c
        jr .bi
.m:     ld a,60                 ; (60 - msb) * log10(2) + 2
        sub c
        ld e,a
        ld d,77
        mul d,e
        ld a,d
        add a,2
        cp 8
        jr nc,.lo
        ld a,8
.lo:    cp 18
        ret c
        ld a,17
        ret

; (HL) 4.28 signed at the text cursor: sign, digit, point, B digits
tc_fix32:
        push bc
        ld de,fx_v+4
        call cp32
        ld hl,0
        ld (fx_v),hl
        ld (fx_v+2),hl
        pop bc
        ld hl,fx_v
; (HL) 4.60 signed at the text cursor, rounded: sign, digit, point, B digits
tc_fix: push bc
        ld de,fx_v
        call cp64
        pop bc
        ld a,'+'
        ld hl,fx_v+7
        bit 7,(hl)
        jr z,.p
        push bc
        ld hl,fx_v
        call neg64
        pop bc
        ld a,'-'
.p:     call tc_char
        ld hl,fx_buf
        ld a,b
        inc a
        ld c,a                  ; the integer digit, B digits, one more
.d:     push hl
        push bc
        ld hl,fx_v+7
        ld a,(hl)
        rrca
        rrca
        rrca
        rrca
        and 0x0F
        ld (fx_dig),a
        ld a,(hl)
        and 0x0F
        ld (hl),a
        ld hl,fx_v              ; fraction * 10
        ld de,t64b
        call cp64
        ld hl,fx_v
        call shl64
        ld hl,fx_v
        call shl64
        ld hl,t64b
        ld de,fx_v
        call add64
        ld hl,fx_v
        call shl64
        pop bc
        pop hl
        ld a,(fx_dig)
        ld (hl),a
        inc hl
        dec c
        jr nz,.d
        ld a,(fx_v+7)           ; the next digit: round up from 5
        cp 0x50
        jr c,.pr
.up:    dec hl
        inc (hl)
        ld a,(hl)
        cp 10
        jr c,.pr
        ld (hl),0
        jr .up                  ; (never past the integer digit: < 8)
.pr:    ld hl,fx_buf
        ld a,(hl)
        call .ch
        ld a,'.'
        call tc_char
.f:     inc hl
        ld a,(hl)
        call .ch
        djnz .f
        ret
.ch:    push hl
        push bc
        add a,'0'
        call tc_char
        pop bc
        pop hl
        ret

fx_v:   ds 8
fx_dig: db 0
fx_buf: ds 19

; (dv_n) unsigned 64 in decimal at the text cursor; 7 digits or more as
; d.dEn.
tc_num: ld b,0
.l:     push bc
        ld hl,10
        call div_hl
        pop bc
        ld a,(dv_r)
        ld hl,fx_buf
        ld e,b
        ld d,0
        add hl,de
        ld (hl),a
        inc b
        push bc
        ld hl,dv_n
        ld b,8
        xor a
.z:     or (hl)
        inc hl
        djnz .z
        pop bc
        jr nz,.l
        ld a,b                  ; B digits, the last first in fx_buf
        cp 7
        jr nc,.e
.p:     ld hl,fx_buf-1
        ld e,b
        ld d,0
        add hl,de
        ld a,(hl)
        call tc_fix.ch
        djnz .p
        ret
.e:     dec b
        push bc
        ld hl,fx_buf
        ld e,b
        ld d,0
        add hl,de
        ld a,(hl)
        dec hl
        push hl
        call tc_fix.ch
        ld a,'.'
        call tc_char
        pop hl
        ld a,(hl)
        call tc_fix.ch
        ld a,'E'
        call tc_char
        pop bc
        ld l,b
        ld h,0
        jp tc_dec

; The magnification, home d / d, at the text cursor
tc_mag: ld hl,D_MAND & 0xFFFF
        ld de,D_MAND >> 16
        ld a,(view+V_TYPE)
        or a
        jr z,.m
        ld hl,D_JULIA & 0xFFFF
        ld de,D_JULIA >> 16
.m:     ld (dv_n+4),hl          ; home d as 4.60
        ld (dv_n+6),de
        ld hl,0
        ld (dv_n),hl
        ld (dv_n+2),hl
        ld hl,view+V_DL
        ld de,dv_d
        call cp64
        call div64
        ld hl,dv_q
        ld b,8
        xor a
.z:     or (hl)
        inc hl
        djnz .z
        jp nz,tc_num
        ld a,'<'                ; zoomed out past the whole picture
        call tc_char
        ld a,'1'
        jp tc_char
