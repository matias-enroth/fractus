; main.inc: the main loop, commands, the text lines and the help.

help_on: db 0
mstat:  ds 23                   ; the kept Mandelbrot picture's STAT+4..+23, use32, pi_pic, pi_only
loc_m:  db 0                    ; the next famous place: Mandelbrot,
loc_j:  db NLOCM                ; Julia
loc_box: db 0                   ; 1: SPACE back shows the box on c
D_LOCM  equ 0x80000             ; 0.5 wide: the Mandelbrot view around a
                                ; Julia place's c
loc_name: dw 0                  ; name of the famous place shown, or 0
hz60:   db 0                    ; 1: 60 Hz video (frames are 1/60 s)

main:   ld a,0x05               ; NR 0x05 bit 2: 60 Hz
        ld bc,0x243B
        out (c),a
        inc b
        in a,(c)
        and 4
        jr z,.hz
        ld a,1
.hz:    ld (hz60),a
.go:    call render
        jr nz,.cmd
.idle:  ld a,(uiflags)
        or a
        call nz,ui_inline
        call jw_tick
        ld a,(cmd)
        or a
        jr z,.idle
.cmd:   call pi_end
        di
        ld a,(cmd)
        ld b,a
        xor a
        ld (cmd),a
        ei
        or b
        jr z,.idle              ; no command: the Pi finished the picture
        ld a,3
        ld (STAT+S_STATE),a
        ld a,b
        call do_cmd
        jr z,.idle              ; Z: the picture is complete already
        jr .go

; A = command. Z if the picture on screen is right as it is.
do_cmd: cp CMD_LOC
        jp z,.loc
        cp CMD_ITUP
        jr nc,.keep
        ld hl,0                 ; moving away: the place has no name now
        ld (loc_name),hl
.keep:  cp CMD_ZIN
        jr nz,.c2
        call zoom_in
        jp .boxoff
.c2:    cp CMD_ZOUT
        jr nz,.c3
        call zoom_out
        jp .boxoff
.c3:    cp CMD_JULIA
        jp nz,.c4
        ld a,(view+V_TYPE)
        or a
        jr nz,.tom
        ld (loc_box),a          ; (A = 0) a box of its own
        ld a,(render_done)      ; keep the finished Mandelbrot picture
        ld (mview_ok),a
        or a
        call nz,l2_backup
        ld hl,STAT+S_FRAMES     ; and its numbers
        ld de,mstat
        ld bc,20
        ldir
        ld a,(use32)
        ld (de),a
        inc de
        ld a,(pi_pic)
        ld (de),a
        inc de
        ld a,(pi_only)
        ld (de),a
        ld hl,view
        ld de,mview
        ld bc,VSIZE
        ldir
        call centre_to_julia
        ld a,T_JULIA
        ld (view+V_TYPE),a
        call view_reset
        jp .boxoff
.tom:   ld hl,mview             ; back to the Mandelbrot view
        ld de,view
        ld bc,VSIZE
        ldir
        call box_hide
        ld hl,loc_box           ; from a famous place: the box on its c,
        ld a,(hl)               ; the view's centre
        ld (hl),0
        or a
        jr z,.tb
        di
        ld hl,128+96*256
        ld (bcx),hl
        ld hl,32+24*256
        ld (bw),hl
        ld a,1
        ld (box_on),a
        ld (box_dirty),a
        ei
.tb:
        ld a,(mview_ok)
        or a
        jp z,.new
        call l2_restore         ; instant: its picture was kept
        call view_tables
        ld hl,mstat
        ld de,STAT+S_FRAMES
        ld bc,20
        ldir
        ld a,(hl)
        ld (use32),a
        inc hl
        ld a,(hl)
        ld (pi_pic),a
        inc hl
        ld a,(hl)
        ld (pi_only),a
        ld a,1
        ld (render_done),a
        ld a,2
        ld (STAT+S_STATE),a
        call status_draw
        xor a
        ret
.c4:    cp CMD_BACK
        jr nz,.c5
        call hist_pop
        jp nz,.boxoff
        jp .same                ; nothing to go back to
.c5:    cp CMD_HOME
        jr nz,.c6
        call hist_push
        call view_reset
        jp .boxoff
.c6:    cp CMD_ITUP
        jr nz,.c7
        ld hl,(view+V_MAXIT)
        ld a,h
        cp 0x20
        jp nc,.same             ; 8192 is the most
        add hl,hl
        ld (view+V_MAXIT),hl
        jp .new
.c7:    cp CMD_ITDN
        jr nz,.c8
        ld hl,(view+V_MAXIT)
        ld de,16
        or a
        sbc hl,de
        add hl,de
        jp c,.same
        jp z,.same              ; 16 is the least
        srl h
        rr l
        ld (view+V_MAXIT),hl
        jp .new
.c8:    cp CMD_GUESS
        jr nz,.c9
        ld a,(guess_on)
        xor 1
        ld (guess_on),a
        jp .new
.c9:    cp CMD_PI
        jp nz,.new              ; (CMD_REDO: the same view again)
        xor a
        ld (pi_try),a
        ld a,(pi_on)
        xor 1
        ld (pi_on),a
        jp z,.new
        ld (pi_fast),a          ; (A = 1) the fast link again
        ld a,(pi_pic)           ; on, and a finished picture of the Z80's
        xor 1                   ; on screen: the Pi only corrects it
        ld hl,render_done
        and (hl)
        ld (pi_fix),a
        jp .new
.loc:   call hist_push          ; the places of the set on screen
        ld hl,loc_m
        ld bc,NLOCM*256         ; B = past the last, C = the first
        ld a,(view+V_TYPE)
        or a
        jr z,.l0
        inc hl
        ld bc,NLOC*256+NLOCM
.l0:    ld a,(hl)
        ld e,a
        inc a
        cp b
        jr c,.l1
        ld a,c
.l1:    ld (hl),a
        ld d,VSIZE+20           ; (loc.inc: views and names)
        mul d,e
        ld hl,locations
        add hl,de
        xor a
        ld (loc_box),a
        ld a,(view+V_TYPE)
        or a
        jr z,.l2
        push hl                 ; a Julia place: SPACE leads to the
        call view_home          ; Mandelbrot set around its c, with the box
        pop hl                  ; on c
        push hl
        ld de,V_JRE
        add hl,de
        ld de,view+V_RE
        call cp32
        ld de,view+V_IM
        call cp32
        ld hl,D_LOCM & 0xFFFF
        ld (view+V_D),hl
        ld hl,D_LOCM >> 16
        ld (view+V_D+2),hl
        ld hl,view
        ld de,mview
        ld bc,VSIZE
        ldir
        xor a
        ld (mview_ok),a
        inc a
        ld (loc_box),a
        pop hl
.l2:    ld de,view
        ld bc,VSIZE
        ldir
        ld (loc_name),hl
        jp .boxoff
.boxoff:
        call box_hide
.new:   or 1                    ; NZ: draw again
        ret
.same:  ld a,(render_done)      ; nothing changed: a finished picture
        or a                    ; stays (Z), an unfinished one is drawn
        jr nz,.fine
        or 1
        ret
.fine:  ld a,2
        ld (STAT+S_STATE),a
        xor a
        ret

box_hide:
        di
        xor a
        ld (box_on),a
        inc a
        ld (box_dirty),a
        ei
        ret

; Things the interrupt asked for that don't need a new picture.
ui_inline:
        di
        ld a,(uiflags)
        ld b,a
        xor a
        ld (uiflags),a
        ei
        bit UF_HELP,b
        jr z,.s
        push bc
        call help_toggle
        pop bc
.s:     bit UF_STATUS,b
        jp nz,status_draw
        bit UF_WHERE,b          ; the box moved: only row 2
        ret z
        jp status_draw.r2

; --- the text lines -------------------------------------------------------------
; Rows 1-2 above the picture, 29-30 below it, columns 2-77.

status_draw:
        ld a,TA_NORM
        ld (tm_attr),a
        ld bc,0x0102            ; row 1, column 2
        ld de,76*256+TA_NORM
        call tm_spaces
        ld bc,0x0202
        ld de,76*256+TA_NORM
        call tm_spaces
        ld bc,0x1D02
        ld de,76*256+TA_NORM
        call tm_spaces
        ld bc,0x1E02
        ld de,76*256+TA_NORM
        call tm_spaces
        ; row 1: name, type, Julia constant
        ld bc,0x0103
        ld e,TA_HI
        ld hl,s_title
        call tm_print
        ld a,(view+V_TYPE)
        or a
        ld hl,s_mand
        jr z,.t1
        ld hl,s_julia
.t1:    ld de,(loc_name)        ; a famous place: its name instead
        ld a,d
        or e
        jr z,.t1b
        ex de,hl
.t1b:   ld a,c
        add a,2
        ld c,a
        ld e,TA_NORM
        call tc_at_bc
        ld a,TA_NORM
        ld (tm_attr),a
        ld b,20
.tn:    ld a,(hl)
        or a
        jr z,.tn2
        call tc_char
        inc hl
        djnz .tn
.tn2:   ld a,(view+V_TYPE)
        or a
        jr z,.t2
        ld bc,0x0120            ; row 1, column 32: the Julia constant
        call tc_at_bc
        ld hl,s_c
        call tc_str
        ld hl,view+V_JRE
        ld b,6
        call tc_fix32
        ld hl,view+V_JIM
        ld b,6
        call tc_fix32
        ld a,'I'
        call tc_char
.t2:    ld bc,0x0136            ; palette name at the right
        call tc_at_bc
        ld a,TA_DIM
        ld (tm_attr),a
        ld hl,s_pal
        call tc_str
        ld a,(pal_cur)
        add a,a
        add a,a
        add a,a
        ld hl,pal_names
        add hl,a
        ld b,8
.pn:    ld a,(hl)
        call tc_char
        inc hl
        djnz .pn
        ld a,(cyc_on)
        or a
        jr z,.r29
        ld a,TA_HI
        ld (tm_attr),a
        ld a,(cyc_dir)          ; SYM+C's direction sticks: show it
        rla
        ld hl,s_cyc
        jr nc,.cf
        ld hl,s_rcyc
.cf:    call tc_str
        ; row 29: how
.r29:   ld a,TA_NORM
        ld (tm_attr),a
        ld bc,0x1D03
        call tc_at_bc
        ld hl,s_iter
        call tc_str
        ld hl,(view+V_MAXIT)
        call tc_dec
        ld hl,s_guess
        call tc_str
        ld a,(guess_on)
        or a
        ld hl,s_on
        jr nz,.g1
        ld hl,s_off
.g1:    call tc_str
        ld a,(sym)
        or a
        jr z,.g2
        ld hl,s_sym
        call tc_str
.g2:    ld a,(STAT+S_STATE)
        cp 1
        jr nz,.done
        ld a,(pi_skip)
        or a
        jr z,.pass
        ld a,TA_HI
        ld (tm_attr),a
        ld hl,s_pib
        call tc_str
        jr .keys
.pass:
        ld a,TA_HI
        ld (tm_attr),a
        ld hl,s_pass
        call tc_str
        ld a,(pass_no)
        add a,'0'
        call tc_char
        ld a,'/'
        call tc_char
        ld a,(npass)
        add a,'0'
        call tc_char
        jr .keys
.done:  cp 2
        jr nz,.keys
        ld hl,s_time
        call tc_str
        call tc_time
        ld a,(pi_pic)
        or a
        jr z,.zc
        ld hl,s_pib
        call tc_str
        ld hl,(STAT+S_PIB)
        call tc_dec
        ld hl,s_bytes
        call tc_str
        jr .keys
.zc:    ld hl,s_calc
        call tc_str
        ld hl,(STAT+S_PIX)
        call tc_dec
        ld hl,s_px
        call tc_str
        call tc_pct
        ld a,'%'
        call tc_char
        ld a,')'
        call tc_char
        ; row 30: keys
.keys:  ld bc,0x1E03
        ld e,TA_KEY
        ld hl,s_keys
        call tm_print
        ; row 2: where. The screen centre, or with the box the point under
        ; its cross, in yellow (also drawn alone when the box moves: the
        ; same width, so no blanking first)
.r2:    ld hl,bcx
        call box_offsets.at
        ld a,(box_on)
        call pt_at
        ld a,(box_on)
        or a
        ld a,TA_NORM
        jr z,.r2n
        ld a,TA_HI
.r2n:   ld (tm_attr),a
        ld bc,0x0203
        call tc_at_bc
        ld hl,s_re
        call tc_str
        call fix_digits
        ld hl,pi_on             ; the Z80 alone: 10 digits are all it has
        dec (hl)
        inc (hl)
        jr nz,.d
        cp 10
        jr c,.d
        ld a,10
.d:     ld (.nd),a
        ld b,a
        ld hl,pt_re
        call tc_fix
        ld hl,s_im
        call tc_str
        ld a,(.nd)
        ld b,a
        ld hl,pt_im
        call tc_fix
        ld a,TA_NORM
        ld (tm_attr),a
        ld hl,s_mag
        call tc_str
        call tc_mag
        ld a,TA_DIM             ; which engine
        ld (tm_attr),a
        ld hl,s_pionly
        ld a,(pi_only)
        or a
        jr nz,.po
        ld a,(use32)
        or a
        ld hl,s_e16
        jr z,.en
        ld hl,s_e32
.en:    call tc_str
        ld a,(pi_on)
        or a
        jr z,.npi
        ld hl,s_pion            ; (doubles: no limit to warn of)
.po:    jp tc_str
.npi:   ld hl,(view+V_D+2)      ; past the 32-bit engine's precision?
        ld a,h
        or l
        ret nz
        ld hl,(view+V_D)
        ld a,h
        or a
        ret nz
        ld a,l
        cp 16
        ret nc
        ld a,TA_WARN
        ld (tm_attr),a
        ld hl,s_prec
        jp tc_str
.nd:    db 0

tc_at_bc:
        ld (tc_col),bc
        ret

; Time of the last picture: frames as seconds with two decimals
tc_time:
        ld hl,(STAT+S_FRAMES)   ; centiseconds = frames * 2 (50 Hz)
        ld de,m_a               ; or frames * 5 / 3 (60 Hz), 32 bit
        call set64
        ld hl,(STAT+S_FRHI)
        ld (m_a+2),hl
        ld bc,2
        ld a,(hz60)
        or a
        jr z,.m
        ld bc,5
.m:     call mul64x16
        ld hl,m_r
        ld de,dv_n
        call cp64
        ld a,(hz60)
        or a
        jr z,.d
        ld hl,3
        call .div
.d:     ld hl,100
        call .div               ; dv_n = seconds, dv_r = hundredths
        ld a,(dv_r)
        push af
        call tc_num
        ld a,'.'
        call tc_char
        pop af
        ld l,a
        ld h,0
        ld c,10
        call div16_8
        push af
        ld a,l
        add a,'0'
        call tc_char
        pop af
        add a,'0'
        call tc_char
        ld a,'S'
        jp tc_char
.div    equ div_hl

; HL / C -> HL, remainder A
div16_8:
        xor a
        ld b,16
.l:     add hl,hl
        rla
        jr c,.s                 ; (never for C < 128)
        cp c
        jr c,.n
.s:     sub c
        inc l
.n:     djnz .l
        ret

; Pixels calculated as a percentage of the screen (256 x 192)
tc_pct: ld hl,(STAT+S_PIX)      ; pix * 100 / 49152 = pix * 25 / 12288
        ld de,m_a
        call set64
        ld bc,25
        call mul64x16
        ld hl,m_r
        ld de,dv_n
        call cp64
        ld hl,12288
        call div_hl
        ld hl,(dv_q)
        jp tc_dec

s_title: db "FRACTUS",0
s_mand:  db "MANDELBROT SET",0
s_julia: db "JULIA SET",0
s_c:     db "C=",0
s_pal:   db "PAL ",0
s_cyc:   db " CYCLING",0
s_rcyc:  db " R-CYCLING",0
s_re:    db "RE ",0
s_im:    db "   IM ",0
s_mag:   db "   ZOOM X",0
s_prec:  db " PRECISION LIMIT",0
s_e16:   db "   16-BIT",0
s_e32:   db "   32-BIT",0
s_pionly: db "   PI ONLY",0
s_iter:  db "ITER ",0
s_guess: db "   GUESS ",0
s_on:    db "ON",0
s_off:   db "OFF",0
s_sym:   db "  SYM",0
s_pass:  db "   PASS ",0
s_time:  db "   TIME ",0
s_calc:  db "   CALC ",0
s_pib:   db "   FROM THE PI ",0
s_bytes: db " BYTES",0
s_pion:  db " + PI",0
s_px:    db " PX (",0
s_keys:  db "ARROWS Z X BOX  ENTER ZOOM  SPACE JULIA  0 BACK  "
         db "C CYCLE  P PALETTE  H HELP",0

; --- help -------------------------------------------------------------------------

help_toggle:
        ld a,(help_on)
        xor 1
        ld (help_on),a
        push af                 ; sprites (box, orbit, Julia window)
        xor 0x09                ; off over the help: NR 0x15 = 0x08,
        nextreg 0x15,a          ; back on (0x09) with it gone
        pop af
        jr z,.off
        ld b,5                  ; rows 5-26, columns 12-67: a panel
.r:     push bc
        ld c,12
        ld de,56*256+TA_NORM
        call tm_spaces
        pop bc
        inc b
        ld a,b
        cp 27
        jr nz,.r
        ld hl,help_text
        ld b,6
.l:     ld a,(hl)
        or a
        ret z
        ld c,14
        ld e,TA_NORM
        push bc
        call tm_print
        pop bc
        inc b
        jr .l
.off:   ld b,5
.c:     push bc
        ld c,12
        ld d,56
        call tm_clear
        pop bc
        inc b
        ld a,b
        cp 27
        jr nz,.c
        ret

help_text:
        db 2,"FRACTUS",1,"  SOLID GUESSING SINCE 1988",0
        db 0+1,0
        db 5,"ARROWS",1,"    MOVE THE ZOOM BOX (HOLD: FASTER)",0
        db 5,"Z X",1,"       SMALLER / BIGGER BOX",0
        db 5,"ENTER",1,"     ZOOM INTO THE BOX",0
        db 5,"SYM+ENTER",1," ZOOM OUT: THE SCREEN GOES IN THE BOX",0
        db 5,"0",1,"         BACK TO THE VIEW BEFORE",0
        db 5,"R",1,"         THE WHOLE SET AGAIN",0
        db 5,"SPACE",1,"     MANDELBROT <-> JULIA SET OF THE",0
        db 1,"          POINT UNDER THE BOX CENTRE",0
        db 5,"M N",1,"       MORE / FEWER ITERATIONS",0
        db 5,"G",1,"         SOLID GUESSING ON / OFF",0
        db 5,"A",1,"         THE PI ACCELERATOR ON / OFF",0
        db 5,"C",1,"         COLOUR CYCLING (SYM+C: REVERSE)",0
        db 5,"P",1,"         NEXT PALETTE",0
        db 5,"O",1,"         ORBIT OF THE POINT UNDER THE BOX",0
        db 5,"J",1,"         JULIA WINDOW: ITS JULIA SET, LIVE",0
        db 5,"L",1,"         FAMOUS PLACES OF THE SET SHOWN",0
        db 5,"H",1,"         THIS HELP ON / OFF   ",5,"BREAK",1," QUIT",0
        db 3,"BOX, ORBIT, COLOURS WORK WHILE IT DRAWS",0
        db 0
