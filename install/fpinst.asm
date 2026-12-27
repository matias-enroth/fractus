; fpinst.asm: puts fpi, Fractus's renderer for the Pi, onto the Next's
; Raspberry Pi. Run FPINST.NEX from the Browser. It talks to the Pi's
; console over the Pi UART at 115200: stops a running fpi, finds the shell
; (logging in as root if asked), types fpi.c across as base64 in a
; here-document, one line at a time, each after the Pi's echo of the one
; before, then a short script (make_payload.py) that checks fpi.c's md5,
; compiles it with gcc and installs it in /root/fractus, with the SD card
; read-write only for the copy. Running it again installs it again.
;
; Built with UNINST defined it is FPUNINST.NEX: the same first step, then
; a script that removes /root/fractus the same way (or says that nothing
; was installed). Running it again is harmless too.
;
; Memory: code from $8000 (bank 2), the payload on into bank 0, stack
; below $FD00, IM 2 table $FE00-$FF00, $FDFD: jp isr.

        DEVICE ZXSPECTRUMNEXT

PI_TX   equ 0x133B              ; read: status; write: send
PI_RX   equ 0x143B              ; read: byte; write: prescaler
PI_SEL  equ 0x153B
PI_FRM  equ 0x163B
STACK   equ 0xFD00

        org 0x8000
start:  di
        ld sp,STACK
        nextreg 0x07,3          ; 28 MHz
        nextreg 0x69,0          ; Layer 2 off, ULA bank 5
        nextreg 0x6B,0          ; no tilemap
        nextreg 0x68,0          ; ULA on
        nextreg 0x15,0          ; no sprites
        ld hl,0xFE00            ; IM 2: every vector to $FDFD
        ld a,0xFD
        ld (hl),a
        ld de,0xFE01
        ld bc,256
        ldir
        ld a,0xC3
        ld (0xFDFD),a
        ld hl,isr
        ld (0xFDFE),hl
        ld a,0xFE
        ld i,a
        im 2
        ei
        xor a
        out (0xFE),a            ; black border
        ld hl,0x4000            ; clear the screen, white on black
        ld de,0x4001
        ld bc,0x1800
        ld (hl),l
        ldir
        ld (hl),7
        ld bc,0x2FF
        ldir

        ld hl,s_title
        call print
        call uart_open

; 1. The shell: stop a running fpi, then ask for gcc.
        ld hl,s_step1
        call print
        ld a,3
        ld (tries),a
.wake:  ld hl,s_quit            ; fpi: stop, quit (it puts the console back)
        call send
        ld b,25
        call drain
        ld hl,s_clr             ; the shell: Ctrl-C, Ctrl-U, an empty line
        call send
        ld b,50
        call drain
        ld hl,s_probe
        call send_line
        jr c,.again             ; no echo: nobody there (yet)
        ld de,250
        call wait_mark
        cp '0'
        jr z,.shell
        cp '1'
    IFDEF UNINST
        jr z,.shell             ; (gcc doesn't matter here)
    ELSE
        ld hl,e_gcc
        jp z,fail
    ENDIF
        cp 'L'                  ; a login prompt: root
        jr nz,.again
        ld hl,s_root
        call send_line
        ld b,100
        call drain
.again: ld hl,tries
        dec (hl)
        jr nz,.wake
        ld hl,e_none
        jp fail
.shell: call ok

; 2. fpi.c, then the script (only the script, to uninstall).
        ld hl,s_step2
        call print
        ld hl,s_mkdir
        call send_line
        ld de,250
        call wait_mark
        cp 'D'
        ld hl,e_tmp
        jp nz,fail
        ld b,5
        call drain
    IFNDEF UNINST
        ld hl,s_cat1
        call send_line
        jp c,lost
        ld hl,(curs)            ; the line count goes here
        ld (cpos),hl
        ld hl,b64_lines
        ld de,0
.b64:   ld a,(hl)
        or a
        jr z,.b64e
        push de
        call send_line          ; HL: past the line
        pop de
        jp c,lost
        inc de
        push hl
        push de
        ld hl,(cpos)
        ld (curs),hl
        ex de,hl
        call print_num
        ld hl,s_of
        call print
        ld hl,NB64
        call print_num
        pop de
        pop hl
        jr .b64
.b64e:  ld hl,s_eof
        call send_line
        jp c,lost
    ENDIF
        ld hl,s_cat2
        call send_line
        jp c,lost
    IFDEF UNINST
        ld hl,uscript
    ELSE
        ld hl,script
    ENDIF
.scr:   ld a,(hl)
        or a
        jr z,.scre
        call send_line
        jp c,lost
        jr .scr
.scre:  ld hl,s_eof
        call send_line
        jp c,lost
        call ok

; 3. Check, compile, install (or remove): up to 5 minutes.
        ld hl,s_step3
        call print
        ld b,5
        call drain
        ld hl,(curs)
        ld (cpos),hl
        ld a,1
        ld (show_s),a
        ld hl,s_run
        call send_line
        ld de,15000
        call wait_mark
        push af
        xor a
        ld (show_s),a
        pop af
    IFDEF UNINST
        cp 'N'                  ; nothing was installed
        jr nz,.n
        call ok
        ld a,0x44
        ld hl,s_none
        jr fin
.n:
    ELSE
        ld hl,e_sum
        cp 'S'
        jr z,fail
        ld hl,e_cc
        cp 'C'
        jr z,fail
    ENDIF
        ld hl,e_copy
        cp 'W'
        jr z,fail
        ld hl,e_rw
        cp 'R'
        jr z,fail
        ld hl,e_lost
        cp 'K'
        jr nz,fail
        call ok
        ld a,0x44               ; bright green
        ld hl,s_done
        jr fin

lost:   ld hl,e_lost
fail:   push hl
        ld a,0x42               ; bright red
        ld (attr),a
        ld hl,s_fail
        call print
        pop hl
        ld a,0x42
fin:    ld (attr),a
        call print
        call uart_close
        ld a,7
        ld (attr),a
        ld hl,s_key
        call print
.k:     xor a                   ; wait for no key, then a key
        in a,(0xFE)
        cpl
        and 0x1F
        jr nz,.k
.k2:    xor a
        in a,(0xFE)
        cpl
        and 0x1F
        jr z,.k2
        nextreg 0x02,1          ; soft reset: back to NextZXOS

ok:     ld a,0x44
        ld (attr),a
        ld hl,s_ok
        call print
        ld a,7
        ld (attr),a
        ret

; --- the UART --------------------------------------------------------------

uart_open:
        ld a,0x0B
        call rdnr
        ld (s0b),a
        ld a,0x62
        call rdnr
        ld (s62),a
        ld a,0xA0               ; Pi UART on GPIO 14/15
        call rdnr
        or 0x30
        nextreg 0xA0,a
        nextreg 0x0B,0          ; UART 1 on the Pi, not a joystick port
        nextreg 0x62,0          ; no Copper (a debugger's break-in)
        ld a,0x11               ; 115200 at this video timing
        call rdnr
        and 7
        add a,a
        ld hl,b115
        add hl,a
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        jr setb

; UART 1 as it was for a debugger on a joystick port: 921600, NR 0x0B,
; the Copper.
uart_close:
        ld a,0x11
        call rdnr
        and 7
        ld hl,b921
        add hl,a
        ld l,(hl)
        ld h,0
        call setb
        ld a,(s0b)
        nextreg 0x0B,a
        ld a,(s62)
        nextreg 0x62,a
        ret

; HL = prescaler: UART 1 selected, its speed set, the FIFOs emptied.
setb:   ld bc,PI_SEL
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
        ld bc,PI_FRM            ; empty the FIFOs, 8N1
        ld a,0x98
        out (c),a
        ld a,0x18
        out (c),a
        ret

rdnr:   ld bc,0x243B
        out (c),a
        inc b
        in a,(c)
        ret

; A byte from the Pi: NC and A, or C if none waiting. Changes BC.
rx:     ld bc,PI_TX
        in a,(c)
        rra
        ccf
        ret c
        inc b
        in a,(c)
        or a
        ret

tx:     push bc                 ; send A
        push af
        ld bc,PI_TX
.w:     in a,(c)
        bit 1,a
        jr nz,.w
        pop af
        out (c),a
        pop bc
        ret

; Send the string at HL (0 ends it); HL past it.
send:   ld a,(hl)
        inc hl
        or a
        ret z
        call tx
        jr send

; Send the line at HL and CR, then wait up to 3 s for the Pi's echo to
; reach a LF, so nothing goes faster than the Pi takes it (what was
; waiting before is thrown away, so an old LF can't count). HL past the
; line; C if no echo came.
send_line:
.f:     call rx
        jr nc,.f
        call send
        ld a,13
        call tx
        ld a,(frames)
        ld e,a
.l:     call rx
        jr c,.n
        cp 10
        ret z                   ; (NC)
.n:     ld a,(frames)
        sub e
        cp 150
        jr c,.l
        scf
        ret

; Throw away what comes for B frames.
drain:  ld d,b
        ld a,(frames)
        ld e,a
.l:     call rx
        ld a,(frames)
        sub e
        cp d
        jr c,.l
        ret

; Wait up to DE frames for "FPI0-" and the letter after it (A), or a
; login prompt ("ogin:", A = 'L'); A = 0 if neither came.
wait_mark:
        ld hl,(frames)
        add hl,de
        ld (t_end),hl
        ld hl,(frames)
        ld (t_sec),hl
        xor a
        ld (st_m),a
        ld (st_l),a
        ld h,a
        ld l,a
        ld (secs),hl
.l:     call rx
        jr c,.n
        ld c,a
        ld hl,st_m
        ld de,m_mark
        call match
        jr z,.next
        ld hl,st_l
        ld de,m_login
        call match
        ld a,'L'
        ret z
.n:     ld a,(show_s)           ; the seconds so far
        or a
        jr z,.t
        ld hl,(frames)
        ld de,(t_sec)
        or a
        sbc hl,de
        ld de,50
        sbc hl,de
        jr c,.t
        ld hl,(t_sec)
        add hl,de
        ld (t_sec),hl
        ld hl,(secs)
        inc hl
        ld (secs),hl
        ld hl,(cpos)
        ld (curs),hl
        ld hl,(secs)
        call print_num
        ld hl,s_secs
        call print
.t:     call .late
        jr nz,.l
        xor a
        ret
.next:  call rx                 ; the letter
        ret nc
        call .late
        jr nz,.next
        xor a
        ret
.late:  ld hl,(frames)          ; NZ: not yet t_end
        ld de,(t_end)
        or a
        sbc hl,de
        ld a,h
        and 0x80
        ret

; C against the pattern at DE, (HL) how much of it has matched. Z: all
; of it. (A pattern's first letter must not come again in it.)
match:  push de
        ld a,(hl)
        add de,a
        ld a,(de)
        pop de
        cp c
        jr nz,.no
        inc (hl)
        push de
        ld a,(hl)
        add de,a
        ld a,(de)
        pop de
        or a
        ret nz
        ld (hl),a               ; all of it: from the start again, Z
        ret
.no:    ld a,(de)               ; does C start it again?
        cp c
        ld a,0
        jr nz,.s
        inc a
.s:     ld (hl),a
        or 1                    ; NZ
        ret
m_mark:  db "FPI0-",0
m_login: db "ogin:",0

; --- the screen -------------------------------------------------------------

; Print HL (0 ends it, 13 a new line) at curs in attr.
print:  ld a,(hl)
        inc hl
        or a
        ret z
        cp 13
        jr z,.cr
        push hl
        call char
        pop hl
        jr print
.cr:    ld a,(curs+1)
        inc a
        ld (curs+1),a
        xor a
        ld (curs),a
        jr print

; A at curs (col, row), curs on.
char:   sub 32
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,font
        add hl,de
        ex de,hl                ; DE: the glyph
        ld hl,(curs)            ; L col, H row
        ld a,h
        and 0x18
        or 0x40
        ld b,a
        ld a,h
        and 7
        rrca
        rrca
        rrca
        or l
        ld c,a                  ; BC: its top pixel row
        push bc
        ld l,8
.r:     ld a,(de)
        ld (bc),a
        inc de
        inc b
        dec l
        jr nz,.r
        pop bc                  ; its attribute
        ld a,b
        rrca
        rrca
        rrca
        and 3
        or 0x58
        ld b,a
        ld a,(attr)
        ld (bc),a
        ld hl,curs
        inc (hl)
        ld a,(hl)
        cp 32
        ret c
        ld (hl),0
        inc hl
        inc (hl)
        ret

; HL in decimal at curs.
print_num:
        ld b,0                  ; the digits on the stack
.d:     push bc
        ld a,10
        call div8
        pop bc
        push af
        inc b
        ld a,h
        or l
        jr nz,.d
.p:     pop af
        add a,'0'
        push bc
        call char
        pop bc
        djnz .p
        ret

; HL = HL / A, A = the remainder.
div8:   ld c,a
        xor a
        ld b,16
.l:     add hl,hl
        rla
        cp c
        jr c,.s
        sub c
        inc l
.s:     djnz .l
        ret

isr:    push af
        push hl
        ld hl,(frames)
        inc hl
        ld (frames),hl
        pop hl
        pop af
        ei
        reti

frames: dw 0
t_end:  dw 0
t_sec:  dw 0
secs:   dw 0
show_s: db 0
st_m:   db 0
st_l:   db 0
tries:  db 0
curs:   dw 0                    ; col, row
cpos:   dw 0
attr:   db 7

b115:   dw 243,248,256,260,269,278,286,234
b921:   db 30,31,31,32,33,34,35,29
s0b:    db 0
s62:    db 0

    IFDEF UNINST
s_title: db "FPUNINST: TAKES FPI OFF",13
         db "THE NEXT'S PI (FRACTUS'S",13
         db "RENDERER, /ROOT/FRACTUS)",13,13,0
s_step2: db 13,"2 SENDING THE SCRIPT",0
s_step3: db 13,"3 REMOVING ",0
s_done:  db 13,13,"FPI IS REMOVED FROM THE PI.",13
         db "FRACTUS DRAWS ON ITS OWN.",0
s_none:  db 13,13,"FPI WASN'T INSTALLED:",13,"NOTHING TO REMOVE.",0
e_copy:  db "COULDN'T REMOVE",13,"/ROOT/FRACTUS.",0
s_cat2:  db "cat > un.sh <<'EOF'",0
s_run:   db "sh un.sh",0
    ELSE
s_title: db "FPINST: FPI FOR THE NEXT'S PI",13
         db "(FRACTUS'S RENDERER, INTO",13
         db " /ROOT/FRACTUS ON THE PI)",13,13,0
s_step2: db 13,"2 SENDING FPI.C",13,"  LINE ",0
s_step3: db 13,"3 CHECKING, COMPILING,",13,"  INSTALLING ",0
s_done:  db 13,13,"FPI IS INSTALLED.",13,"FRACTUS USES THE PI NOW",13
         db "(A IN FRACTUS: ON / OFF).",0
e_gcc:   db "THE PI HAS NO GCC.",0
e_sum:   db "FPI.C ARRIVED DAMAGED.",13,"RUN FPINST AGAIN.",0
e_cc:    db "FPI.C DIDN'T COMPILE.",0
e_copy:  db "COULDN'T COPY FPI TO",13,"/ROOT/FRACTUS.",0
s_cat1:  db "cat > f.b64 <<'EOF'",0
s_cat2:  db "cat > inst.sh <<'EOF'",0
s_run:   db "sh inst.sh",0
    ENDIF
s_step1: db "1 THE PI'S SHELL",0
s_of:    db " OF ",0
s_secs:  db " S",0
s_ok:    db " OK",0
s_fail:  db 13,13,"FAILED: ",13,0
s_key:   db 13,13,"PRESS A KEY.",0
e_none:  db "NO ANSWER FROM THE PI.",13,"IS IT THERE, AND STARTED?",0
e_tmp:   db "CAN'T WRITE IN /TMP",13,"ON THE PI.",0
e_lost:  db "THE PI STOPPED ANSWERING.",13,"RUN IT AGAIN.",0
e_rw:    db "THE PI'S SD CARD STAYED",13,"WRITABLE: TURN THE NEXT",13
         db "OFF AND ON SOON.",0

s_quit:  db 0xAB,0xA5,0x5A,"Q",1,0xFF,0xFF,0 ; fpi: stop, quit (no 0s)
s_clr:   db 3,21,13,0
s_probe: db "command -v gcc >/dev/null; echo FPI$((0))-$?",0
s_root:  db "root",0
s_mkdir: db "mkdir -p ${T:-/tmp}/fpinst && cd ${T:-/tmp}/fpinst"
         db " && echo FPI$((0))-D",0
s_eof:   db "EOF",0

        include "../src/font.inc"
        include "payload.inc"
prog_end:
        ASSERT prog_end <= STACK - 256, "the payload runs into the stack"

    IFDEF UNINST
        SAVEBIN "fpuninst.bin", 0x8000, prog_end - 0x8000 ; (development)
        SAVENEX OPEN "FPUNINST.NEX", start, STACK
    ELSE
        SAVEBIN "fpinst.bin", 0x8000, prog_end - 0x8000 ; (development)
        SAVENEX OPEN "FPINST.NEX", start, STACK
    ENDIF
        SAVENEX CORE 3,0,0
        SAVENEX CFG 0
        SAVENEX BANK 2,0
        SAVENEX CLOSE
