; ui.inc: the interrupt (50 or 60 a second): keyboard, zoom box, colour
; cycling. It never draws into Layer 2, so the box can move while the
; picture is still being calculated. Commands that need a new picture go
; to the main loop through cmd; smaller things through uiflags.

CMD_ZIN   equ 1
CMD_ZOUT  equ 2
CMD_JULIA equ 3
CMD_BACK  equ 4
CMD_HOME  equ 5
CMD_ITUP  equ 6
CMD_ITDN  equ 7
CMD_GUESS equ 8
CMD_LOC   equ 9
CMD_PI    equ 10

UF_STATUS equ 0                 ; uiflags bits: redraw the text lines
UF_HELP   equ 1                 ; show or hide the help
UF_WHERE  equ 2                 ; redraw row 2 (the box moved)

frames: dw 0,0                  ; 32 bit
cmd:    db 0
uiflags: db 0
keys:   ds 8                    ; rows $FE..$7F, 1 = down
kprev:  ds 8
knew:   ds 8                    ; went down this frame
hold:   db 0                    ; frames an arrow or Z/X has been held
cyc_on: db 0
cyc_dir: db 1
cyc_cnt: db 1
CYC_DIV equ 5
pal_dirty: db 0

box_on: db 0
bcx:    db 128                  ; box centre
bcy:    db 96
bw:     db 128                  ; width, a multiple of 4, 16-252
bh:     db 96                   ; height = 3/4 width
box_dirty: db 0
nspr:   db 0                    ; sprites used now
nspr_old: db 0

ui_init:
        ld hl,IMTAB
        ld de,IMTAB+1
        ld bc,256
        ld (hl),high ISRJP
        ldir
        ld a,0xC3
        ld (ISRJP),a
        ld hl,isr
        ld (ISRJP+1),hl
        ld a,high IMTAB
        ld i,a
        im 2
        ret

isr:    push af
        push bc
        push de
        push hl
        push ix
        ld hl,(frames)
        inc hl
        ld (frames),hl
        ld a,h
        or l
        jr nz,.f
        ld hl,(frames+2)
        inc hl
        ld (frames+2),hl
.f:
        call keys_read
        call ui_keys
        call cyc_tick
        call snd_tick
        ld a,(box_dirty)
        or a
        jr z,.nb
        call box_draw
        ld a,1                  ; the Julia window follows the box
        ld (jw_dirty),a
        ld hl,uiflags           ; and so does row 2
        set UF_WHERE,(hl)
.nb:    pop ix
        pop hl
        pop de
        pop bc
        pop af
        ei
        reti

keys_read:
        ld hl,keys
        ld de,kprev
        ld bc,8
        ldir
        ld hl,keys
        ld bc,0xFEFE
.r:     in a,(c)
        cpl
        and 0x1F
        ld (hl),a
        inc hl
        rlc b
        jr c,.r
        ld hl,keys
        ld de,kprev
        ld ix,knew
        ld b,8
.n:     ld a,(de)
        cpl
        and (hl)
        ld (ix+0),a
        inc hl
        inc de
        inc ix
        djnz .n
        ret

; KEY row, bit: test the key in keys (held) or knew (new): NZ if so
        MACRO HELD row, bit
        ld a,(keys+row)
        and 1 << bit
        ENDM
        MACRO NEW row, bit
        ld a,(knew+row)
        and 1 << bit
        ENDM

post:   ld b,a                  ; A = command, if none is waiting; the
        ld a,(cmd)              ; box is kept as it is now for it
        or a
        ret nz
        ld a,b
        ld (cmd),a
        ld a,(box_on)
        ld (s_box_on),a
        ld a,(bcx)
        ld (s_bcx),a
        ld a,(bcy)
        ld (s_bcy),a
        ld a,(bw)
        ld (s_bw),a
        ret

s_box_on: db 0                  ; the box when the command was posted
s_bcx:  db 0
s_bcy:  db 0
s_bw:   db 0

ui_keys:
        ; --- the box: arrows (5 6 7 8, with or without CAPS) and Z / X
        ld c,0                  ; C: bit 0 left, 1 right, 2 up, 3 down,
        HELD 3,4                ;    4 smaller, 5 bigger
        jr z,.k1
        set 0,c
.k1:    HELD 4,2
        jr z,.k2
        set 1,c
.k2:    HELD 4,3
        jr z,.k3
        set 2,c
.k3:    HELD 4,4
        jr z,.k4
        set 3,c
.k4:    HELD 0,1
        jr z,.k5
        set 4,c
.k5:    HELD 0,2
        jr z,.k6
        set 5,c
.k6:    ld a,c
        or a
        jr nz,.boxkeys
        xor a
        ld (hold),a
        jp .cmds
.boxkeys:
        ld a,(hold)
        inc a
        jr z,.h1
        ld (hold),a
.h1:    ld a,(box_on)
        or a
        jr nz,.on
        ld a,(hold)             ; a new press (not one held since the box
        dec a                   ; went away) shows the box, centred
        jp nz,.cmds
        inc a
        ld (box_on),a
        ld (box_dirty),a
        ld a,128
        ld (bcx),a
        ld a,96
        ld (bcy),a
        ld a,128
        ld (bw),a
        ld a,96
        ld (bh),a
        jp .cmds
.on:    ld a,(hold)             ; step: 1, then 2, 4, 8 the longer it is held
        ld b,1
        cp 12
        jr c,.st
        ld b,2
        cp 30
        jr c,.st
        ld b,4
        cp 60
        jr c,.st
        ld b,8
.st:    bit 0,c
        jr z,.m1
        ld a,(bcx)
        sub b
        jr nc,.m0
        xor a
.m0:    ld (bcx),a
.m1:    bit 1,c
        jr z,.m2
        ld a,(bcx)
        add a,b
        jr nc,.m1b
        ld a,255
.m1b:   ld (bcx),a
.m2:    bit 2,c
        jr z,.m3
        ld a,(bcy)
        sub b
        jr nc,.m2b
        xor a
.m2b:   ld (bcy),a
.m3:    bit 3,c
        jr z,.m4
        ld a,(bcy)
        add a,b
        ld (bcy),a
.m4:    ld a,(frames)           ; Z / X: 4 pixels every other frame
        and 1
        jr z,.clamp
        bit 4,c
        jr z,.m5
        ld a,(bw)
        sub 4
        cp 16
        jr nc,.m4b
        ld a,16
.m4b:   ld (bw),a
.m5:    bit 5,c
        jr z,.clamp
        ld a,(bw)
        add a,4
        jr c,.off
        cp 253
        jr nc,.off              ; grown past the screen: box away
        ld (bw),a
.clamp: ld a,(bw)               ; bh = bw * 3 / 4
        srl a
        srl a
        ld b,a
        add a,a
        add a,b
        ld (bh),a
        ld a,(bw)               ; bcx within [bw/2, 256 - bw/2]
        srl a
        ld b,a
        ld a,(bcx)
        cp b
        jr nc,.c1
        ld a,b
.c1:    ld d,a
        xor a
        sub b                   ; 256 - bw/2
        cp d
        jr nc,.c2
        ld d,a
.c2:    ld a,d
        ld (bcx),a
        ld a,(bh)               ; bcy within [bh/2, 192 - bh/2]
        srl a
        ld b,a
        ld a,(bcy)
        cp 192
        jr c,.c3
        ld a,191
.c3:    cp b
        jr nc,.c4
        ld a,b
.c4:    ld d,a
        ld a,(bh)
        inc a
        srl a                   ; (bh + 1) / 2
        ld b,a
        ld a,192
        sub b
        cp d
        jr nc,.c5
        ld d,a
.c5:    ld a,d
        ld (bcy),a
        ld a,1
        ld (box_dirty),a
        jr .cmds
.off:   xor a
        ld (box_on),a
        ld a,1
        ld (box_dirty),a

        ; --- commands, on the frame a key goes down
.cmds:  NEW 6,0                 ; ENTER: zoom (SYM+ENTER: out)
        jr z,.c_sp
        ld a,(box_on)
        or a
        jr z,.c_sp
        HELD 7,1
        ld a,CMD_ZIN
        jr z,.zin
        ld a,CMD_ZOUT
.zin:   call post
.c_sp:  NEW 7,0                 ; SPACE (not BREAK): Mandelbrot / Julia
        jr z,.c_0
        HELD 0,0
        jr z,.c_sp2
        ld a,(keys+3)           ; CAPS from an arrow key (CAPS+5-8)
        ld b,a                  ; is not BREAK
        ld a,(keys+4)
        or b
        jr nz,.c_sp2
        call pi_quit
        nextreg 0x02,1          ; BREAK: soft reset, back to the menu
.c_sp2:
        ld a,CMD_JULIA
        call post
.c_0:   NEW 4,0                 ; 0 or DELETE: back
        jr z,.c_r
        ld a,CMD_BACK
        call post
.c_r:   NEW 2,3                 ; R: the whole picture again
        jr z,.c_m
        ld a,CMD_HOME
        call post
.c_m:   NEW 7,2                 ; M: more iterations
        jr z,.c_n
        ld a,CMD_ITUP
        call post
.c_n:   NEW 7,3                 ; N: fewer
        jr z,.c_g
        ld a,CMD_ITDN
        call post
.c_g:   NEW 1,4                 ; G: guessing on/off
        jr z,.c_a
        ld a,CMD_GUESS
        call post
.c_a:   NEW 1,0                 ; A: the Pi on/off
        jr z,.c_h
        ld a,CMD_PI
        call post
.c_h:   NEW 6,3                 ; J: the Julia window on/off
        jr z,.c_l
        ld a,(jw_on)
        xor 1
        ld (jw_on),a
        ld a,1
        ld (jw_dirty),a
.c_l:   NEW 6,1                 ; L: the next famous place
        jr z,.c_h2
        ld a,CMD_LOC
        call post
.c_h2:  NEW 6,4                 ; H: help
        jr z,.c_c
        ld hl,uiflags
        set UF_HELP,(hl)
.c_c:   NEW 0,3                 ; C: colour cycling on/off (SYM+C: reverse)
        jr z,.c_o
        HELD 7,1
        jr z,.c_c1
        ld a,(cyc_dir)
        neg
        ld (cyc_dir),a
        ld a,1
        ld (cyc_on),a
        jr .c_c2
.c_c1:  ld a,(cyc_on)
        xor 1
        ld (cyc_on),a
.c_c2:  ld hl,uiflags
        set UF_STATUS,(hl)
        ld a,1                  ; the Julia window: the colours as they
        ld (jw_dirty),a         ; stand (it stays still while cycling)
.c_o:   NEW 5,1                 ; O: orbits on/off
        jr z,.c_p
        ld a,1
        ld (box_dirty),a
        ld a,(orbit_on)
        xor 1
        ld (orbit_on),a
        jr z,.c_p
        ld (box_on),a           ; the orbit starts at the box centre
.c_p:   NEW 5,0                 ; P: next palette
        ret z
        ld a,(pal_cur)
        inc a
        cp NPAL
        jr c,.p1
        xor a
.p1:    ld (pal_cur),a
        ld a,1
        ld (pal_dirty),a
        ld (jw_dirty),a         ; the Julia window has the colours baked in
        ld hl,uiflags
        set UF_STATUS,(hl)
        ret

cyc_tick:
        ld a,(cyc_on)
        or a
        jr z,.d
        ld hl,cyc_cnt           ; one step every CYC_DIV frames
        dec (hl)
        jr nz,.d
        ld (hl),CYC_DIV
        ld a,(cyc_dir)
        ld b,a
        ld a,(pal_rot)
        add a,b
        cp 255
        jr c,.ok
        ld a,0                  ; 255 -> 0 going up
        bit 7,b
        jr z,.ok
        ld a,254                ; -1 -> 254 going down
.ok:    ld (pal_rot),a
        ld a,1
        ld (pal_dirty),a
.d:     ld a,(pal_dirty)
        or a
        ret z
        xor a
        ld (pal_dirty),a
        jp pal_rotate

; --- the "done" tune -------------------------------------------------------------
; Fractint's buzzer0 (general.asm): 1047, 1109, 1175 Hz, 100 ms each, from
; the PC speaker. Here a square wave on AY 0 channel A, 5 frames a note:
; snd_t counts 16 down to 0, notes start at 15, 10 and 5, silence at 0.
; Tone period = 1.75 MHz / 16 / f.

snd_t:  db 0
snd_per: db 93,99,104           ; 1176, 1105, 1052 Hz (last note first)

snd_tick:
        ld a,(snd_t)
        or a
        ret z
        dec a
        ld (snd_t),a
        ld de,0x0800            ; silence: volume A = 0
        jr z,ay_out
        ld hl,snd_per-1
.l:     inc hl
        sub 5
        jr z,.n                 ; a note starts here
        jr nc,.l
        ret
.n:     ld bc,0xFFFD
        ld a,0xFF               ; Turbosound: AY 0, both sides
        out (c),a
        ld d,0
        ld e,(hl)
        call ay_out             ; R0: period, low byte
        ld de,0x0100
        call ay_out             ; R1: period, high byte
        ld de,0x073E
        call ay_out             ; R7: tone A only, no noise
        ld de,0x080F            ; R8: volume A = 15
ay_out: ld bc,0xFFFD            ; AY register D = E
        out (c),d
        ld b,0xBF
        out (c),e
        ret

; --- the zoom box as sprites --------------------------------------------------

box_draw:
        xor a
        ld (box_dirty),a
        ld (nspr),a
        ld bc,0x303B
        out (c),a               ; attribute slot 0
        ld a,(box_on)
        or a
        jr z,.hide
        ld a,(bw)
        srl a
        ld b,a
        ld a,(bcx)
        sub b
        ld (.bx),a
        ld a,(bh)
        srl a
        ld b,a
        ld a,(bcy)
        sub b
        ld (.by),a
        ld a,(.bx)              ; top
        ld l,a
        ld a,(.by)
        ld d,a
        ld a,(bw)
        ld b,a
        call hline
        ld a,(.bx)              ; bottom
        ld l,a
        ld a,(.by)
        ld b,a
        ld a,(bh)
        add a,b
        dec a
        ld d,a
        ld a,(bw)
        ld b,a
        call hline
        ld a,(.bx)              ; left
        ld l,a
        ld a,(.by)
        ld d,a
        ld a,(bh)
        ld b,a
        call vline
        ld a,(.bx)              ; right
        ld b,a
        ld a,(bw)
        add a,b
        dec a
        ld l,a
        ld a,(.by)
        ld d,a
        ld a,(bh)
        ld b,a
        call vline
        ld a,(bcx)              ; the centre cross
        sub 2
        ld l,a
        ld a,(bcy)
        sub 2
        ld d,a
        ld c,32
        call spr_put
        ld a,(orbit_on)
        or a
        call nz,orbit_draw
.hide:  ld a,(nspr_old)         ; sprites used last time but not now
        ld b,a
        ld a,(nspr)
        ld (nspr_old),a
        ld c,a
        ld a,b
        sub c
        ret c
        ret z
        ld b,a
.h:     xor a
        out (0x57),a
        out (0x57),a
        out (0x57),a
        out (0x57),a
        djnz .h
        ret
.bx:    db 0
.by:    db 0

hline:  ld a,b                  ; L = x, D = y, B = length
        cp 17
        jr c,.last
        ld c,15
        call spr_put
        ld a,l
        add a,16
        ld l,a
        ld a,b
        sub 16
        ld b,a
        jr hline
.last:  dec a
        ld c,a
        jp spr_put

vline:  ld a,b                  ; L = x, D = y, B = length
        cp 17
        jr c,.last
        ld c,31
        call spr_put
        ld a,d
        add a,16
        ld d,a
        ld a,b
        sub 16
        ld b,a
        jr vline
.last:  add a,15
        ld c,a
        jp spr_put

; L = x (0-255), D = y (0-191), C = pattern: the next sprite. Keeps B, D, L.
spr_put:
        ld a,l
        add a,32
        out (0x57),a            ; X, low 8 bits
        ld a,0
        rla
        ld e,a                  ; X bit 8
        ld a,d
        add a,32
        out (0x57),a            ; Y
        ld a,e
        out (0x57),a            ; no palette offset, mirror or rotation
        ld a,c
        or 0x80
        out (0x57),a            ; visible, 4-byte form, pattern
        push hl
        ld hl,nspr
        inc (hl)
        pop hl
        ret

; --- orbits ---------------------------------------------------------------------
; O shows the orbit of the point under the box centre: z0, z1, ... as dots,
; at most ORBMAX of them, until it escapes. In a Mandelbrot view the point is
; c (and z0 = c); in a Julia view it is z0. Worked out in 4.12 here in the
; interrupt, whenever the box moves; screen positions come from binary
; searches in the column and row tables, so no division is needed.

ORBMAX  equ 40
orbit_on: db 0
ox:     dw 0
oy:     dw 0
ocx:    dw 0
ocy:    dw 0
oax:    dw 0
oay:    dw 0
osg:    db 0

orbit_draw:
        ld a,(bcx)
        call xt16
        ld (ox),hl
        ld a,(bcy)
        call yt_phys            ; HL = im of physical row A
        ld (oy),hl
        ld a,(view+V_TYPE)
        or a
        jr nz,.j
        ld hl,(ox)
        ld (ocx),hl
        ld hl,(oy)
        ld (ocy),hl
        jr .go
.j:     call julia_c16
        ld (ocx),hl
        ld (ocy),de
.go:    ld b,ORBMAX
.l:     push bc
        ld hl,(ox)
        call find_px
        jr c,.off
        ld (.px),a
        ld hl,(oy)
        call find_py
        jr c,.off
        sub 2
        jr nc,.y0
        xor a
.y0:    ld d,a
        ld a,(.px)
        sub 2
        jr nc,.x0
        xor a
.x0:    ld l,a
        ld c,33
        call spr_put
.off:   call orb_step
        pop bc
        ret c                   ; escaped
        djnz .l
        ret
.px:    db 0

; A = physical row -> HL = its im (4.12) (logical row = 191 - A if flip)
yt_phys:
        ld e,a
        ld a,(flip)
        or a
        ld a,e
        jr z,.n
        ld a,191
        sub e
.n:     jp yt16

; HL = x (4.12) -> A = column, carry if off the screen. x ascends.
find_px:
        ld a,h
        xor 0x80
        ld h,a                  ; biased: unsigned compares work
        ld a,0
        call .ent
        or a
        sbc hl,de
        add hl,de
        ret c                   ; left of column 0
        ld a,255
        call .ent
        ex de,hl
        or a
        sbc hl,de
        add hl,de
        ex de,hl
        ret c                   ; right of column 255
        ld c,0
        ld b,128
.s:     ld a,c
        add a,b
        call .ent
        or a
        sbc hl,de
        add hl,de
        jr c,.no
        ld a,c
        add a,b
        ld c,a
.no:    srl b
        jr nz,.s
        ld a,c
        or a
        ret
.ent:   push hl                 ; A = column -> DE = its x (4.12), biased
        call xt16
        ld e,l
        ld a,h
        xor 0x80
        ld d,a
        pop hl
        ret

; HL = y (4.12) -> A = physical row, carry if off the screen. im falls as the
; row grows, so search q = 191 - row, where it rises.
find_py:
        ld a,h
        xor 0x80
        ld h,a
        ld a,0
        call .ent
        or a
        sbc hl,de
        add hl,de
        ret c                   ; below the bottom row
        ld a,191
        call .ent
        ex de,hl
        or a
        sbc hl,de
        add hl,de
        ex de,hl
        ret c                   ; above the top row
        ld c,0
        ld b,128
.s:     ld a,c
        add a,b
        cp 192
        jr nc,.no
        call .ent
        or a
        sbc hl,de
        add hl,de
        jr c,.no
        ld a,c
        add a,b
        ld c,a
.no:    srl b
        jr nz,.s
        ld a,191
        sub c
        or a
        ret
.ent:   push hl                 ; A = q -> DE = im of row 191 - q, biased
        ld e,a
        ld a,191
        sub e
        call yt_phys
        ex de,hl
        ld a,d
        xor 0x80
        ld d,a
        pop hl
        ret

; One step of z = z^2 + c on (ox, oy) with (ocx, ocy); carry if it escaped.
orb_step:
        ld a,(ox+1)
        ld b,a
        ld a,(oy+1)
        xor b
        ld (osg),a
        ld hl,(ox)
        call .abs
        ret c
        ld (oax),hl
        ld hl,(oy)
        call .abs
        ret c
        ld (oay),hl
        ld hl,(oax)
        call .sq
        push hl                 ; x^2
        ld hl,(oay)
        call .sq
        ex de,hl                ; DE = y^2
        pop hl
        push hl
        add hl,de
        ld a,h
        pop hl
        cp 0x40
        ccf
        ret c                   ; x^2 + y^2 >= 4
        or a
        sbc hl,de
        ld de,(ocx)
        add hl,de
        push hl                 ; new x
        ld bc,(oax)
        ld hl,(oay)
        call mul2xy
        ld a,(osg)
        bit 7,a
        jr z,.p
        xor a
        sub l
        ld l,a
        sbc a,a
        sub h
        ld h,a
.p:     ld de,(ocy)
        add hl,de
        ld (oy),hl
        pop hl
        ld (ox),hl
        or a
        ret
.abs:   bit 7,h                 ; HL = |HL|, carry if >= 2.0
        jr z,.a1
        xor a
        sub l
        ld l,a
        sbc a,a
        sub h
        ld h,a
.a1:    ld a,h
        cp 0x20
        ccf
        ret
.sq:    add hl,hl               ; HL = (SQTAB + 2 HL)
        ld a,h
        or high SQTAB
        ld h,a
        ld a,(hl)
        inc l
        ld h,(hl)
        ld l,a
        ret

; BC = |x|, HL = |y| (both < 2.0, 4.12) -> HL = 2|x||y| in 4.12, as e16.
mul2xy:
        ld d,c
        ld e,l
        mul d,e
        ld a,d
        ld d,b
        ld e,l
        mul d,e
        add de,a
        ld ixh,d
        ld ixl,e
        ld d,c
        ld e,h
        mul d,e
        add ix,de
        ld d,b
        ld e,h
        mul d,e
        ld b,5
        bsla de,b
        ex de,hl
        ld a,ixh
        ld d,a
        ld a,ixl
        ld e,a
        ld b,3
        bsrl de,b
        add hl,de
        ret
