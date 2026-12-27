; video.inc: display set-up, Layer 2 access, tilemap text.
;
; Layers: sprites (the zoom box) over the tilemap (text) over Layer 2 (the
; picture), NR 0x15 = S U L. The ULA is off (NR 0x68 bit 7), so where the
; tilemap is transparent (pixel 0) Layer 2 shows, and outside Layer 2 the
; fallback colour (NR 0x4A, black). The tilemap is 80x32 and covers the
; border too: rows 4-27 / columns 8-71 lie over the picture; the text lines
; live in rows 1-3 and 28-30 (60 Hz modes cut rows 0 and 31).

TA_NORM equ 0x00                ; tile attributes: palette offset << 4
TA_HI   equ 0x10                ; yellow
TA_DIM  equ 0x20                ; grey
TA_WARN equ 0x30                ; white on red
TA_KEY  equ 0x40                ; cyan


; A = physical row 0-191 -> HL = the row's start in the window, with the
; row's page in slot 3. Keeps BC, DE.
l2_row:
        push af
        rlca
        rlca
        rlca
        and 7                   ; row / 32
        add a,L2PAGE
        ld hl,l2_map
        cp (hl)
        jr z,.same
        ld (hl),a
        nextreg 0x53,a
.same:  pop af
        and 31
        add a,high L2WIN
        ld h,a
        ld l,0
        ret

l2_map: db 0xFF                 ; page in slot 3 now

; Copy Layer 2 (pages 16-21) to the backup (22-27), or back. Uses slot 6
; for the other side, then puts the square table back.
l2_backup:
        ld de,L2PAGE*256+BKPAGE ; D = from, E = to
        jr l2_copy
l2_restore:
        ld de,BKPAGE*256+L2PAGE
l2_copy:
        ld b,6
.pg:    di                      ; the interrupt reads squares from slot 6
        push bc
        ld a,d
        nextreg 0x53,a
        ld a,e
        nextreg 0x56,a
        push de
        ld hl,L2WIN
        ld de,0xC000
        ld bc,0x2000
        ldir
        pop de
        inc d
        inc e
        nextreg 0x56,SQPAGE
        ei
        pop bc
        djnz .pg
        ld a,0xFF
        ld (l2_map),a
        ret

; --- palettes -----------------------------------------------------------

; Load Layer 2's first palette: 0 black, 1-255 from palette pal_cur turned
; by pal_rot (entry i shows colour (i - 1 + rot) mod 255).
pal_load:
        nextreg 0x43,0x10       ; Layer 2 first palette, auto-increment
        nextreg 0x40,0
        nextreg 0x44,0
        nextreg 0x44,0
        ; fall through
pal_rotate:                     ; entries 1-255 again (index 1 onwards)
        nextreg 0x43,0x10
        nextreg 0x40,1
        ld a,(pal_cur)
        add a,a                 ; 512 bytes a palette
        ld h,a
        ld l,0
        ld de,palettes
        add hl,de
        push hl                 ; HL = palette start
        ld a,(pal_rot)
        ld e,a
        ld d,0
        add hl,de
        add hl,de               ; first entry shown
        ld a,255
        sub e
        ld b,a                  ; entries rot..254
        call .send
        pop hl
        ld a,(pal_rot)
        or a
        ret z
        ld b,a                  ; then 0..rot-1
.send:  ld a,(hl)
        nextreg 0x44,a
        inc hl
        ld a,(hl)
        nextreg 0x44,a
        inc hl
        djnz .send
        ret

pal_cur: db 0                   ; which palette (0 - NPAL-1)
pal_rot: db 0                   ; rotation now (0-254)


; B = row, C = column -> HL = the cell's address. Keeps BC, DE.
tm_addr:
        push de
        ld e,b
        ld d,80
        mul d,e                 ; row * 80
        ld a,c
        add de,a
        ex de,hl
        add hl,hl
        ld de,TMAP
        add hl,de
        pop de
        ret

; B = row, C = column, E = attribute, HL = text (0 ends). Prints it;
; HL ends after the 0, BC at the next column. 1-15 in the text set the
; attribute to (code-1) << 4.
tm_print:
        push hl
        call tm_addr
        ex de,hl                ; DE = cell, L = attribute
        ld a,l
        pop hl
        ld (tm_attr),a
.l:     ld a,(hl)
        inc hl
        or a
        ret z
        cp 16
        jr nc,.ch
        dec a
        swapnib
        ld (tm_attr),a
        jr .l
.ch:    ld (de),a
        inc de
        ld a,(tm_attr)
        ld (de),a
        inc de
        inc c
        jr .l

tm_attr: db 0

; B = row, C = column, D = count, E = attribute: fill with spaces (opaque)
tm_spaces:
        call tm_addr
.l:     ld (hl),' '
        inc hl
        ld (hl),e
        inc hl
        dec d
        jr nz,.l
        ret

; B = row, C = column, D = count: make transparent
tm_clear:
        call tm_addr
.l:     ld (hl),0
        inc hl
        ld (hl),0
        inc hl
        dec d
        jr nz,.l
        ret

; Print A as a character at the text cursor (tc_row, tc_col) with tm_attr.
tc_char:
        push bc
        push de
        push hl
        ld e,a
        ld bc,(tc_col)          ; C = col, B = row
        call tm_addr
        ld (hl),e
        inc hl
        ld a,(tm_attr)
        ld (hl),a
        ld hl,tc_col
        inc (hl)
        pop hl
        pop de
        pop bc
        ret

tc_col: db 0
tc_row: db 0

; HL = text at the cursor with tm_attr (0 ends)
tc_str: ld a,(hl)
        inc hl
        or a
        ret z
        call tc_char
        jr tc_str

; HL unsigned in decimal at the cursor, no padding
tc_dec: push bc
        push de
        ld b,0                  ; digits printed so far
        ld de,10000
        call .dig
        ld de,1000
        call .dig
        ld de,100
        call .dig
        ld de,10
        call .dig
        ld a,l
        add a,'0'
        call tc_char
        pop de
        pop bc
        ret
.dig:   ld a,'0'-1
        or a
.l:     inc a
        sbc hl,de
        jr nc,.l
        add hl,de
        cp '0'
        jr nz,.pr
        inc b
        dec b
        ret z                   ; leading zero
.pr:    inc b
        jp tc_char

