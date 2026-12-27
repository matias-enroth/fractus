; render.inc: drawing a picture, with solid guessing and symmetry.
;
; Solid guessing, as Fractint's "g" mode: pass 1 calculates every 8th
; pixel of every 8th row and fills 8x8 blocks with it, so a rough picture
; appears at once. Each following pass halves the block size: a block whose
; four corners came out the same colour is taken as solid and left alone;
; otherwise the three new points inside it are calculated. Where the set is
; smooth most pixels are never calculated.
;
; Symmetry: a Mandelbrot view crossed by the real axis is calculated on one
; side only and every write is mirrored. Rows are "logical": logical row ly
; is physical row ly, or 191 - ly when the axis is in the top half (flip),
; so the calculated part always starts at logical row 0.

guess_on:   db 1
use32:      db 0                ; 1: this picture uses e32
force32:    db 0                ; 1: always e32 (benchmarks)
render_done: db 0               ; 1: the picture on screen is complete
pass_no:    db 0
npass:      db 4
t_start:    dw 0,0              ; frames at the start, 32 bit

g_s:    db 0                    ; this pass: new points' spacing
g_bs:   db 0                    ; block size (2 g_s)
g_bx:   db 0
g_by:   db 0
g_c:    db 0
f_col:  db 0
f_s:    db 0
f_x:    db 0
f_n:    db 0

; Draw the view. Z: finished; NZ: stopped by a command (cmd).
render: call jw_hide             ; it comes back when the picture is done
        xor a
        ld (render_done),a
        call pi_hello           ; first: without a Pi, the depth is limited
        ld hl,pi_fix            ; A over the Z80's finished picture, and
        ld a,(pi_on)            ; no Pi: that picture stays
        or a
        jr nz,.go
        or (hl)
        jr z,.go
        ld (hl),0
        ld (render_done),a
        inc a
        ld (STAT+S_STATE),a
        xor a
        ret
.go:
        call view_tables
        ld hl,(view+V_MAXIT)
        ld (maxit),hl
        xor a                   ; the 32-bit engine below 4 units of 4.12
        ld (use32),a
        ld hl,(view+V_D+2)
        ld a,h
        or a
        jr nz,.e
        ld a,l
        cp D_E16 >> 16
        jr nc,.e
        ld a,1
        ld (use32),a
.e:     xor a                   ; coarse periodicity for d >= 2048
        ld (per_coarse),a
        ld hl,(view+V_D+1)
        ld a,(view+V_D+3)
        or h
        jr nz,.co
        ld a,l
        cp 8
        jr c,.e1
.co:    ld a,1
        ld (per_coarse),a
.e1:    ld a,(force32)
        or a
        jr z,.e0
        ld (use32),a
.e0:     ld a,(view+V_TYPE)
        or a
        jr z,.m
        call julia_c16
        call e16_setc
        ld hl,view+V_JRE
        ld de,cx32
        ld bc,8
        ldir                    ; V_JRE, V_JIM -> cx32, cy32
.m:     xor a
        ld (per_on),a
        ld hl,0
        ld (STAT+S_PIX),hl
        ld (STAT+S_ITER),hl
        ld (STAT+S_ITER+2),hl
        ld a,1
        ld (STAT+S_STATE),a
        call pi_view            ; the view to the Pi too
        di
        ld hl,(frames)
        ld (t_start),hl
        ld hl,(frames+2)
        ld (t_start+2),hl
        ei
        ld a,(guess_on)
        or a
        ld a,1
        jr z,.np
        ld a,4
.np:    ld (npass),a
        xor a
        ld (pass_no),a
        ld hl,pi_fix            ; the Pi's picture alone, or a correction
        ld a,(pi_only)          ; of the complete one on screen: nothing
        or (hl)                 ; to draw here
        ld (hl),0
        ld hl,pi_live
        and (hl)
        ld (pi_skip),a
        jr z,.draw
        ld a,(npass)
        ld (pass_no),a
        call status_draw
        jr .fin
.draw:  call status_draw
        ld a,(guess_on)
        or a
        jr z,.plain
        call pass1
        ret nz
        call pi_pass
        ret nz
        ld a,4
        call passn
        ret nz
        call pi_pass
        ret nz
        ld a,2
        call passn
        ret nz
        call pi_pass
        ret nz
        ld a,1
        call passn
        ret nz
        jr .done
.plain: call pass_all
        ret nz
.done:  ld a,(sym)              ; half-turn symmetry leaves column 0 of
        cp 2                    ; rows 97-191 (its partner would be 256)
        jr nz,.fin
        ld d,97
.c0:    ld e,0
        call calc
        ld a,d
        call l2_row
        ld (hl),c
        call poll
        ret nz
        inc d
        ld a,d
        cp 192
        jr nz,.c0
.fin:   ld a,(pi_live)          ; the Pi's picture is on its way: wait
        or a
        jr z,render_fin
        call pi_pass
        ret nz
        call poll
        ret nz
        jr .fin

; The picture is complete: time, status, the tune. Z.
render_fin:
        di                      ; frames taken, 32 bit
        ld hl,(frames)
        ld de,(t_start)
        or a
        sbc hl,de
        ld (STAT+S_FRAMES),hl
        ld hl,(frames+2)
        ld de,(t_start+2)
        sbc hl,de
        ld (STAT+S_FRHI),hl
        ei
        ld a,2
        ld (STAT+S_STATE),a
        ld hl,STAT+S_RENDERS
        inc (hl)
        ld a,1
        ld (render_done),a
        ld (jw_dirty),a
        ld a,16                 ; Fractint's "done" tune
        ld (snd_t),a
        call status_draw
        xor a                   ; Z: done
        ret

next_pass:
        ld hl,pass_no
        inc (hl)
        jp status_draw

; Every pixel, row by row (guessing off).
pass_all:
        call next_pass
        ld d,0
.y:     ld e,0
.x:     call calc
        ld b,1
        call fill
        call poll
        ret nz
        inc e
        jr nz,.x
        inc d
        ld a,(hlog)
        cp d
        jr nz,.y
        xor a
        ret

; Pass 1: every 8th point as an 8x8 block.
pass1:  call next_pass
        ld d,0
.y:     ld e,0
.x:     call calc
        ld b,8
        call fill
        call poll
        ret nz
        ld a,e
        add a,8
        ld e,a
        jr nz,.x
        ld a,d
        add a,8
        ld d,a
        ld a,(hlog)
        dec a
        cp d
        jr nc,.y                ; while d <= hlog - 1
        xor a
        ret

; A pass with new points A apart (blocks of 2A).
passn:  ld (g_s),a
        add a,a
        ld (g_bs),a
        call next_pass
        xor a
        ld (g_by),a
.by:    xor a
        ld (g_bx),a
.bx:    ld a,(g_bx)
        ld e,a
        ld a,(g_by)
        ld d,a
        call get
        ld (g_c),a
        ld c,a
        ld a,(g_bs)
        add a,e
        jr c,.must              ; right corners off the screen
        ld e,a
        ld a,(g_bs)
        add a,d
        ld d,a
        ld a,(hlog)
        dec a
        cp d
        jr c,.must              ; bottom corners beyond the calculated rows
        call get                ; (bx+bs, by+bs)
        cp c
        jr nz,.must
        ld a,(g_bx)
        ld e,a
        call get                ; (bx, by+bs)
        cp c
        jr nz,.must
        ld a,(g_by)
        ld d,a
        ld a,(g_bs)
        add a,e
        ld e,a
        call get                ; (bx+bs, by)
        cp c
        jr z,.next              ; all four the same: solid, guessed
.must:  ld a,(g_bx)             ; (bx+s, by)
        ld hl,g_s
        add a,(hl)
        ld e,a
        ld a,(g_by)
        ld d,a
        call point
        ret nz
        ld a,(g_by)             ; the lower two only if their row exists
        ld hl,g_s
        add a,(hl)
        ld d,a
        ld a,(hlog)
        dec a
        cp d
        jr c,.next
        ld a,(g_bx)             ; (bx, by+s)
        ld e,a
        call point
        ret nz
        ld a,(g_bx)             ; (bx+s, by+s)
        ld hl,g_s
        add a,(hl)
        ld e,a
        call point
        ret nz
.next:  ld a,(g_bs)
        ld hl,g_bx
        add a,(hl)
        ld (hl),a
        jr nz,.bx               ; until bx wraps to 0
        ld a,(g_bs)
        ld hl,g_by
        add a,(hl)
        ld (hl),a
        ld d,a
        ld a,(hlog)
        dec a
        cp d
        jp nc,.by
        xor a
        ret

; Calculate (E, D) and fill its g_s block; NZ if a command stops us.
point:  call calc
        ld a,(g_s)
        ld b,a
        ld a,c
        call fill_c
        jp poll

; E = column, D = logical row -> A = colour (0 inside, 1-255), also in C.
; Keeps DE.
calc:   push de
        ld a,(use32)
        or a
        jr nz,.c32
        ld a,d
        push de
        call yt16               ; HL = y
        ex (sp),hl
        ld a,l
        call xt16               ; HL = x
        pop de                  ; DE = y
        ld a,(view+V_TYPE)
        or a
        call z,e16_setc         ; Mandelbrot: c is the pixel itself
        call e16
        jr .res
.c32:   ld l,e                  ; z = (XT32[x], YT32[y])
        ld h,0
        add hl,hl
        add hl,hl
        ld bc,XT32
        add hl,bc
        push de
        ld de,zx
        ldi
        ldi
        ldi
        ldi
        pop de
        ld l,d
        ld h,0
        add hl,hl
        add hl,hl
        ld bc,YT32
        add hl,bc
        ld de,zy
        ldi
        ldi
        ldi
        ldi
        ld a,(view+V_TYPE)
        or a
        jr nz,.j32
        ld hl,zx                ; Mandelbrot: c = z0
        ld de,cx32
        ld bc,8
        ldir
.j32:   call e32
.res:
        ld a,h
        or l
        ld a,0
        jr nz,.o
        inc a                   ; inside: check periodicity next time
.o:     ld (per_on),a
        ld bc,(STAT+S_PIX)
        inc bc
        ld (STAT+S_PIX),bc
        push hl
        ld hl,(STAT+S_ITER)     ; iterations, 32 bit
        ld bc,(itdone)
        add hl,bc
        ld (STAT+S_ITER),hl
        jr nc,.i1
        ld hl,(STAT+S_ITER+2)
        inc hl
        ld (STAT+S_ITER+2),hl
.i1:    pop hl
        ld a,h
        or a
        jr nz,.big
        ld a,l
        jr .c
.big:   dec hl                  ; (n - 1) mod 255 + 1
        ld a,h
        add a,l
        adc a,0
        cp 255
        jr nz,.b1
        xor a
.b1:    inc a
.c:     ld c,a
        pop de
        ret

; Fill the block at (E, D) logical, B pixels square, with colour A (fill)
; or C (fill_c); rows past hlog are left out; mirrored when sym. Keeps DE.
fill_c: ld a,c
fill:   push de
        ld (f_col),a
        ld a,b
        ld (f_s),a
        ld (f_n),a
        ld a,e
        ld (f_x),a
        ld c,d                  ; logical row
.row:   ld a,(hlog)
        ld b,a
        ld a,c
        cp b
        jr nc,.end
        ld a,(flip)
        or a
        ld a,c
        jr z,.ph
        ld a,191
        sub c
.ph:    ld b,a                  ; physical row
        push bc
        call row_fill
        pop bc
        ld a,(sym)
        dec a
        jr nz,.nm
        ld a,(axis)             ; mirror row = 2 axis - row
        ld l,a
        ld h,0
        add hl,hl
        ld e,b
        ld d,0
        or a
        sbc hl,de
        ld a,h
        or a
        jr nz,.nm               ; negative or past 255
        ld a,l
        cp 192
        jr nc,.nm
        cp b
        jr z,.nm                ; the axis itself
        push bc
        call row_fill
        pop bc
.nm:    ld a,(sym)
        cp 2
        jr nz,.nr
        ld a,b                  ; turned half round: row 192 - r,
        or a                    ; columns 256 - x ... 256 - (x + s - 1)
        jr z,.nr
        push bc
        ld a,192
        sub b
        ld (f_mr),a
        call row_fill_rot
        pop bc
.nr:    inc c
        ld hl,f_n
        dec (hl)
        jr nz,.row
.end:   pop de
        ret

row_fill:                       ; A = physical row: f_s pixels from f_x
        call l2_row
        ld a,(f_x)
        ld l,a
        ld a,(f_s)
        ld b,a
        ld a,(f_col)
.l:     ld (hl),a
        inc l
        djnz .l
        ret

row_fill_rot:                   ; the half-turned copy of a row_fill
        ld a,(f_x)              ; end = 256 - x, start = 257 - x - s
        neg                     ; (x = 0: end 256 is off the screen)
        ld e,a                  ; E = end (0 means 256)
        ld a,(f_s)
        ld d,a
        ld a,e
        sub d
        inc a                   ; start
        ld e,a
        ld a,(f_x)
        or a
        jr nz,.n
        dec d                   ; one fewer: drop column 256
        ret z
.n:     ld a,(f_mr)
        call l2_row
        ld l,e
        ld b,d
        ld a,(f_col)
.l:     ld (hl),a
        inc l
        djnz .l
        ret

f_mr:   db 0

; E = column, D = logical row -> A = the colour there. Keeps BC, DE, and
; HL is not kept.
get:    ld a,(flip)
        or a
        ld a,d
        jr z,.p
        ld a,191
        sub d
.p:     call l2_row
        ld l,e
        ld a,(hl)
        ret

; Between pixels: deal with what the interrupt asked for. NZ: a command
; that needs a new picture is waiting (cmd), so stop.
poll:   ld a,(pi_live)
        or a
        jr z,.np
        push bc
        push de
        push hl
        call pi_poll            ; NZ: the Pi's picture is in, or a command
        pop hl
        pop de
        pop bc
        ret nz
.np:    ld a,(uiflags)
        or a
        jr z,.c
        push bc
        push de
        call ui_inline
        pop de
        pop bc
.c:     ld a,(cmd)
        or a
        ret
