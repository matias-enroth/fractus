; jwin.inc: the Julia window. J shows, in the top right corner of a
; Mandelbrot picture, the Julia set of the point under the box centre (or
; the screen centre): 32x24 pixels, z from -1.6 to 1.6 across, at most
; JW_IT iterations, shown twice the size by four sprites (124-127, patterns
; 40-43). It is worked out in the main loop while no picture is being
; drawn, again whenever the box has moved, and given up as soon as the box
; moves on or a command comes. Inside the set the Julia set is connected,
; outside it falls apart into dust: move the box across the edge and watch.

JW_IT   equ 40
JW_STEP equ 410                 ; 0.1 in 4.12
JW_X0   equ -16*JW_STEP + JW_STEP/2
JW_Y0   equ 12*JW_STEP - JW_STEP/2
JW_SPR  equ 124
JW_PAT  equ 40
JW_X    equ 188                 ; window position (Layer 2 pixels)
JW_Y    equ 4

jw_on:  db 0
jw_dirty: db 0                  ; set by the interrupt: work it out again
jw_shown: db 0                  ; the sprites are visible
jw_buf  equ JWBUF              ; 32 x 24 bytes (fractus.asm)
jw_save: dw 0

; From the main loop when idle. Returns at once if nothing to do.
jw_tick:
        ld a,(jw_dirty)
        or a
        ret z
        xor a
        ld (jw_dirty),a
        ld a,(jw_on)
        or a
        jp z,jw_hide
        ld a,(view+V_TYPE)
        or a
        jp nz,jw_hide           ; only over a Mandelbrot picture
        ; c = the point under the box centre
        ld a,(box_on)
        or a
        ld a,128
        ld e,96
        jr z,.cc
        ld a,(bcy)
        ld e,a
        ld a,(bcx)
.cc:    push de
        call xt16
        pop de
        push hl
        ld a,e
        call yt_phys
        ex de,hl                ; DE = cy
        pop hl                  ; HL = cx
        call e16_setc
        ld hl,(maxit)
        ld (jw_save),hl
        ld hl,JW_IT
        ld (maxit),hl
        xor a
        ld (per_on),a
        ld ix,jw_buf
        ld hl,JW_Y0
        ld (.y),hl
        ld c,24
.row:   ld hl,JW_X0
        ld (.x),hl
        ld b,32
.px:    push bc
        push ix
        ld hl,(.x)
        ld de,(.y)
        call e16
        pop ix
        ld a,h
        or l
        ld a,0
        jr nz,.o
        inc a
.o:     ld (per_on),a
        call jw_colour
        ld (ix+0),a
        inc ix
        ld hl,(.x)
        ld de,JW_STEP
        add hl,de
        ld (.x),hl
        pop bc
        ld a,(jw_dirty)         ; the box moved on, or a command: give up
        ld d,a
        ld a,(cmd)
        or d
        jr nz,.quit
        djnz .px
        ld hl,(.y)
        ld de,-JW_STEP
        add hl,de
        ld (.y),hl
        dec c
        jr nz,.row
        ld hl,(jw_save)
        ld (maxit),hl
        jp jw_show
.quit:  ld hl,(jw_save)
        ld (maxit),hl
        ret
.x:     dw 0
.y:     dw 0

; HL = e16's answer -> A = the RRRGGGBB colour of its palette entry (E3,
; the sprites' transparent colour, becomes E2)
jw_colour:
        ld a,h
        or l
        ret z                   ; inside: black (A = 0)
        ld a,h
        or a
        jr nz,.big
        ld a,l
        jr .c
.big:   dec hl
        ld a,h
        add a,l
        adc a,0
        cp 255
        jr nz,.b1
        xor a
.b1:    inc a
.c:     dec a                   ; entry 1-255 -> palette offset 0-254,
        ld hl,pal_rot           ; turned as Layer 2's palette is now:
        add a,(hl)              ; (offset + rot) mod 255
        adc a,0
        cp 255
        jr nz,.r
        xor a
.r:     ld l,a
        ld h,0
        add hl,hl
        ld a,(pal_cur)
        add a,a
        add a,h
        ld h,a
        ld de,palettes
        add hl,de
        ld a,(hl)
        cp 0xE3
        ret nz
        dec a
        ret

; The buffer into patterns 40-43 and sprites 124-127 visible. The
; interrupt also uses port $303B, so with interrupts off.
jw_show:
        di
        ld a,JW_PAT
        ld bc,0x303B
        out (c),a
        ld e,0                  ; sprite 0-3: (e & 1) across, (e >> 1) down
.pat:   ld a,e
        and 1
        swapnib                 ; 16 columns per sprite
        ld l,a
        ld a,e
        and 2
        rlca
        rlca
        rlca                    ; 16 rows per sprite: 2 -> 16
        ld h,a                  ; H = first row, L = first column
        ld d,16                 ; rows
.r:     ld a,h
        cp 24
        jr nc,.blank
        push hl
        push de
        ld e,h
        ld d,32
        mul d,e
        ld a,l
        add de,a
        ld hl,jw_buf
        add hl,de
        ld b,16
.c:     ld a,(hl)
        out (0x5B),a
        inc hl
        djnz .c
        pop de
        pop hl
        jr .nr
.blank: ld b,16
        ld a,0xE3
.bl:    out (0x5B),a
        djnz .bl
.nr:    inc h
        dec d
        jr nz,.r
        inc e
        ld a,e
        cp 4
        jr nz,.pat
        ld a,JW_SPR
        ld bc,0x303B
        out (c),a
        ld hl,jw_attrs
        ld b,4*5
.a:     ld a,(hl)
        out (0x57),a
        inc hl
        djnz .a
        ld a,1
        ld (jw_shown),a
        ei
        ret

jw_attrs:                       ; X, Y, X msb, visible + attr 4 + pattern,
                                ; 8-bit anchor scaled 2x both ways
        db (JW_X+32) & 255, JW_Y+32, (JW_X+32) >> 8, 0xC0+JW_PAT, 0x0A
        db (JW_X+64) & 255, JW_Y+32, (JW_X+64) >> 8, 0xC0+JW_PAT+1, 0x0A
        db (JW_X+32) & 255, JW_Y+64, (JW_X+32) >> 8, 0xC0+JW_PAT+2, 0x0A
        db (JW_X+64) & 255, JW_Y+64, (JW_X+64) >> 8, 0xC0+JW_PAT+3, 0x0A

jw_hide:
        ld a,(jw_shown)
        or a
        ret z
        xor a
        ld (jw_shown),a
        di
        ld a,JW_SPR
        ld bc,0x303B
        out (c),a
        ld b,4
.h:     xor a
        out (0x57),a
        out (0x57),a
        out (0x57),a
        out (0x57),a
        djnz .h
        ei
        ret
