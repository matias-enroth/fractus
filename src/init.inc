; init.inc: what runs once at the start (video set-up, the font tiles,
; sprite patterns, the square table) and the font. Assembled at XT32: the
; coordinate tables overwrite it at the first picture, when it has run.
; The engine tests ($8004/$8007) use make_sqtab from here too, before any
; table is made. init_check (fractus.asm) looks for the "IN" here.

        db "IN"
video_init:
        nextreg 0x68,0x80       ; ULA off
        nextreg 0x15,0x09       ; S U L, sprites on, not over the border
        nextreg 0x14,0xE3       ; global transparency (no picture colour is E3)
        nextreg 0x4A,0x00       ; fallback colour: black
        nextreg 0x4B,0xE3       ; sprite transparency index
        nextreg 0x4C,0x00       ; tilemap transparency: pixel 0
        nextreg 0x12,L2PAGE/2   ; Layer 2 in pages 16-21
        nextreg 0x70,0x00       ; 256x192
        nextreg 0x16,0          ; no scrolls
        nextreg 0x17,0
        nextreg 0x71,0
        nextreg 0x2F,0
        nextreg 0x30,0
        nextreg 0x31,0
        nextreg 0x1C,0x0F       ; clip windows to defaults
        nextreg 0x18,0
        nextreg 0x18,255
        nextreg 0x18,0
        nextreg 0x18,191
        nextreg 0x19,0
        nextreg 0x19,255
        nextreg 0x19,0
        nextreg 0x19,191
        nextreg 0x1B,0
        nextreg 0x1B,159
        nextreg 0x1B,0
        nextreg 0x1B,255
        nextreg 0x22,0          ; ULA interrupt only, no line interrupt
        nextreg 0x43,0x20       ; sprite first palette: identity (RRRGGGBB)
        nextreg 0x40,0
        xor a
.sp:    nextreg 0x41,a
        inc a
        jr nz,.sp
        nextreg 0x56,SQPAGE     ; square table in slots 6-7
        nextreg 0x57,SQPAGE+1
        xor a
        out (0xFE),a
        call l2_clear
        xor a
        ld (pal_cur),a
        call pal_load
        call tpal_load
        nextreg 0x53,11         ; tiles 96-127 lie in $6000-$63FF (slot 3)
        call tiles_make
        call tmap_clear
        nextreg 0x6E,high TMAP & 0x3F
        nextreg 0x6F,high TDEF & 0x3F
        nextreg 0x6C,0
        nextreg 0x6B,0xC0       ; on, 80x32, attributes in the map
        nextreg 0x69,0x80       ; Layer 2 on
        call spr_init
        ret

; --- Layer 2 ----------------------------------------------------------

l2_clear:                       ; all six pages to 0 (the inside colour)
        ld a,L2PAGE
.pg:    nextreg 0x53,a
        push af
        ld hl,L2WIN
        ld de,L2WIN+1
        ld bc,0x1FFF
        ld (hl),0
        ldir
        pop af
        inc a
        cp L2PAGE+6
        jr nz,.pg
        ld a,0xFF
        ld (l2_map),a           ; nothing known mapped
        ret

; The tilemap's first palette: groups of 16, entry 1 = paper, 2 = ink.
tpal_load:
        nextreg 0x43,0x30
        nextreg 0x40,0
        ld hl,tpal
        ld c,5
.grp:   xor a
        nextreg 0x44,a          ; entry 0 (transparent anyway)
        nextreg 0x44,a
        ld b,2
.pi:    ld a,(hl)
        nextreg 0x44,a
        inc hl
        ld a,(hl)
        nextreg 0x44,a
        inc hl
        djnz .pi
        ld b,13                 ; entries 3-15 unused
.z:     xor a
        nextreg 0x44,a
        nextreg 0x44,a
        djnz .z
        dec c
        jr nz,.grp
        ret

tpal:   db 0x01,1, 0xDB,1       ; normal: white-ish on dark blue
        db 0x01,1, 0xFC,0       ; highlight: yellow on dark blue
        db 0x01,1, 0x92,0       ; dim: grey on dark blue
        db 0xA0,0, 0xFF,1       ; warning: white on red
        db 0x01,1, 0x1F,1       ; key: cyan on dark blue

; --- tilemap text ---------------------------------------------------------

; Tiles 32-127 are the font with paper 1 and ink 2; tile 0 is all 0
; (transparent); 1-31 are unused.
tiles_make:
        ld hl,TDEF
        ld de,TDEF+1
        ld bc,32*32-1
        ld (hl),0
        ldir                    ; tiles 0-31 transparent
        ld ix,font
        ld de,TDEF+32*32
        ld bc,96*8              ; 768 rows
.row:   push bc
        ld a,(ix+0)
        inc ix
        ld b,4
.pair:  ld c,0x11               ; both pixels paper
        rlca
        jr nc,.p1
        ld c,0x21
.p1:    rlca
        jr nc,.p2
        inc c                   ; low nibble 1 -> 2
.p2:    push af
        ld a,c
        ld (de),a
        inc de
        pop af
        djnz .pair
        pop bc
        dec bc
        ld a,b
        or c
        jr nz,.row
        ret

tmap_clear:                     ; whole map transparent
        ld hl,TMAP
        ld de,TMAP+1
        ld bc,80*32*2-1
        ld (hl),0
        ldir
        ret

; --- sprites -------------------------------------------------------------

; Patterns 0-15: a dashed horizontal line 1-16 pixels long on the top row;
; 16-31: dashed vertical lines in the left column; 32: a 5x5 cross with its
; centre at (2,2); 33: an orbit dot, centre (2,2). Dashes: 2 white, 2 black.
spr_init:
        xor a
        ld bc,0x303B
        out (c),a               ; pattern 0, attribute slot 0
        ld e,0                  ; pattern number
.pat:   ld d,0                  ; byte index 0-255 (row*16 + col)
.byte:  ld a,e
        cp 16
        jr nc,.vert
        ; horizontal, length e+1: row 0, col < len
        ld a,d
        cp 16
        jr nc,.tr
        cp e
        jr z,.dash
        jr c,.dash
        jr .tr
.vert:  cp 32
        jr nc,.special
        sub 16                  ; length - 1
        ld c,a
        ld a,d
        and 15
        jr nz,.tr               ; not column 0
        ld a,d
        swapnib
        and 15                  ; row
        cp c
        jr z,.dashv
        jr c,.dashv
        jr .tr
.special:
        cp 32
        jr nz,.dot
        ld a,d                  ; cross: row 2 cols 0-4, col 2 rows 0-4
        swapnib
        and 15
        ld c,a                  ; row
        ld a,d
        and 15                  ; col
        cp 2
        jr nz,.cr1
        ld a,c
        cp 5
        jr c,.white
        jr .tr
.cr1:   cp 5
        jr nc,.tr
        ld a,c
        cp 2
        jr z,.white
        jr .tr
.dot:   ld a,d                  ; orbit dot: a white plus in a black
        swapnib                 ; diamond, centre (2,2)
        and 15
        call .dist
        ld c,a
        ld a,d
        and 15
        call .dist
        add a,c                 ; |row - 2| + |col - 2|
        cp 2
        jr c,.white
        jr z,.black
.tr:    ld a,0xE3
        jr .out
.dash:  ld a,d                  ; column in bits 0-3
        jr .dpick
.dashv: ld a,d
        swapnib                 ; row
.dpick: and 2
        ld a,0xFF
        jr z,.out
        xor a
        jr .out
.white: ld a,0xFF
        jr .out
.black: xor a
        jr .out
.dist:  sub 2                   ; A = |A - 2|, 9 if A > 4
        jr nc,.d1
        neg
.d1:    cp 3
        ret c
        ld a,9
        ret
.out:   out (0x5B),a
        inc d
        jp nz,.byte
        inc e
        ld a,e
        cp 34
        jp nz,.pat
        ; all 128 sprites invisible
        xor a
        ld bc,0x303B
        out (c),a
        ld b,128
.hide:  xor a
        out (0x57),a
        out (0x57),a
        out (0x57),a
        out (0x57),a            ; byte 3 = 0: invisible, 4-byte form
        djnz .hide
        ret

; A table of squares: SQTAB + 2a = round(a*a / 4096), a = 0-8191.
make_sqtab:
        ld ix,SQTAB
        ld hl,2048              ; t = a*a + 2048 in DE:HL
        ld de,0
        ld bc,1                 ; 2a + 1
.l:     ld a,h                  ; value = t >> 12
        swapnib
        and 0x0F
        ld (ix+0),a
        ld a,e
        swapnib
        and 0xF0
        or (ix+0)
        ld (ix+0),a
        ld a,e
        swapnib
        and 0x0F
        ld (ix+1),a
        ld a,d
        swapnib
        and 0xF0
        or (ix+1)
        ld (ix+1),a
        inc ix
        inc ix
        add hl,bc
        jr nc,.nc
        inc de
.nc:    inc bc
        inc bc
        ld a,ixh
        or ixl
        jr nz,.l                ; until IX wraps past $FFFF
        ret

        include "font.inc"
