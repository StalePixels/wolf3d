; cast.asm: the hot parts of the ray cast (render.c cast_one), in the render
; bank. The Z80N MUL D,E multiplies D by E into DE.

SECTION BANK_19

PUBLIC _cw_sdx, _cw_sdy, _cw_ddx, _cw_ddy, _cw_stx, _cw_sty, _cw_p, _cw_side
PUBLIC _cast_walk, _mul_frac, _mul_s14

_cw_sdx:    defw 0
_cw_sdy:    defw 0
_cw_ddx:    defw 0
_cw_ddy:    defw 0
_cw_stx:    defw 0
_cw_sty:    defw 0
_cw_p:      defw 0
_cw_side:   defb 0

; uint8_t cast_walk(void) __preserves_regs(iyl,iyh)
; The grid walk of a ray. From tile pointer cw_p, side distances cw_sdx and
; cw_sdy and deltas cw_ddx and cw_ddy (8.8 tiles), it steps to the next x
; line (cw_p + cw_stx, side 0) or y line (cw_p + cw_sty, side 1), whichever
; is nearer, until the tile there is not 0. Returns the tile in L, and
; leaves cw_p, cw_sdx, cw_sdy and cw_side at that tile. Keeps IX and IY.
;
; In C, with the same variables:
;   for (;;) {
;       if (cw_sdx < cw_sdy) { cw_sdx += cw_ddx; cw_p += cw_stx; cw_side = 0; }
;       else                 { cw_sdy += cw_ddy; cw_p += cw_sty; cw_side = 1; }
;       if (*cw_p) return *cw_p;
;   }
_cast_walk:
    ld hl,(_cw_ddx)
    ld (walk_ddx+1),hl
    ld hl,(_cw_ddy)
    ld (walk_ddy+1),hl
    ld hl,(_cw_stx)
    ld (walk_stx+1),hl
    ld a,(_cw_sty)              ; +1 or -1: INC HL or DEC HL
    rla
    ld a,0x23
    jr nc,walk_inc
    ld a,0x2B
walk_inc:
    ld (walk_sty),a
    ld hl,(_cw_p)
    ld de,(_cw_sdx)
    ld bc,(_cw_sdy)
walk_loop:
    ld a,e
    sub c
    ld a,d
    sbc a,b
    jr nc,walk_y
    ex de,hl                    ; HL = sdx, DE = p
    push bc
walk_ddx:
    ld bc,0
    add hl,bc
    ex de,hl
walk_stx:
    ld bc,0
    add hl,bc
    pop bc
    ld a,(hl)
    or a
    jr z,walk_loop
    ld (_cw_p),hl
    ld l,a
    xor a
    jr walk_end
walk_y:
    push hl
    ld h,b
    ld l,c                      ; HL = sdy
walk_ddy:
    ld bc,0
    add hl,bc
    ld b,h
    ld c,l
    pop hl
walk_sty:
    inc hl                      ; or DEC HL, written above
    ld a,(hl)
    or a
    jr z,walk_loop
    ld (_cw_p),hl
    ld l,a
    ld a,1
walk_end:
    ld (_cw_side),a
    ld (_cw_sdx),de
    ld (_cw_sdy),bc
    ret

; uint16_t mul_frac(uint16_t f, uint16_t d) __preserves_regs(iyl,iyh) __z88dk_callee
; (f * d) >> 8 for f = 0-256. Keeps IX and IY.
;
; In C:
;   return (uint16_t)(((uint32_t)f * d) >> 8);
_mul_frac:
    pop hl                      ; return address
    pop bc                      ; f
    pop de                      ; d
    push hl
    ld a,b
    or a
    jr nz,frac_256              ; f = 256: the result is d
    ld h,d                      ; HL will be f * d.h
    ld b,e                      ; B = d.l
    ld d,c
    ld e,h
    mul d,e                     ; DE = f * d.h
    ex de,hl
    ld d,c
    ld e,b
    mul d,e                     ; DE = f * d.l
    ld e,d
    ld d,0
    add hl,de                   ; f * d.h + (f * d.l) >> 8
    ret
frac_256:
    ex de,hl
    ret

; int16_t mul_s14(uint16_t a, int16_t b) __preserves_regs(iyl,iyh) __z88dk_callee
; (a * b) / 16384, rounded towards 0, for a result that fits in 16 bits.
; Keeps IX and IY.
;
; In C:
;   return (int16_t)(((int32_t)a * b) / 16384);
_mul_s14:
    pop hl
    pop bc                      ; a
    pop de                      ; b
    push hl
    ld a,d
    ld (s14_sign),a
    bit 7,d
    jr z,s14_pos
    xor a                       ; b = -b
    sub e
    ld e,a
    sbc a,a
    sub d
    ld d,a
s14_pos:
    ld (s14_b),de
    ld d,c
    mul d,e                     ; a.l * b.l
    ld a,d
    ld (s14_t0),a               ; its high byte
    ld a,(s14_b+1)
    ld e,a
    ld d,c
    mul d,e                     ; a.l * b.h
    ex de,hl
    ld a,(s14_b)
    ld e,a
    ld d,b
    mul d,e                     ; a.h * b.l
    add hl,de
    ld c,0
    rl c                        ; C = carry into bit 16
    ld a,(s14_t0)
    add a,l
    ld l,a
    jr nc,s14_mid
    inc h
    jr nz,s14_mid
    inc c
s14_mid:                        ; C:HL = (a * b) >> 8, before a.h * b.h
    ld a,(s14_b+1)
    ld e,a
    ld d,b
    mul d,e                     ; a.h * b.h, at bit 16
    ld a,h
    add a,e
    ld h,a
    ld a,c
    adc a,d                     ; A:H:L = (a * b) >> 8
    add hl,hl
    rla
    add hl,hl
    rla                         ; A:H = (a * b) >> 14
    ld l,h
    ld h,a
    ld a,(s14_sign)
    rla
    ret nc
    xor a                       ; negate
    sub l
    ld l,a
    sbc a,a
    sub h
    ld h,a
    ret

s14_sign:   defb 0
s14_t0:     defb 0
s14_b:      defw 0

; void cast_rays(void) __preserves_regs(iyl,iyh)
; Casts the RAYS rays of a frame (render.c cast, cast_one) for every ray
; whose walk ends on a plain wall, and writes its height, texture and
; texture column to ray_want[i] and its perpendicular distance to
; ray_dist[i]. A walk that ends on a door or a moving push wall (tile bit
; 7) sets ca_special[i] to 1 instead, and render.c casts that ray in C.
; Ray i is the high words of ca_rx and ca_ry (1.14) after i steps of
; ca_stx and ca_sty (16.16). The tables are at their wolf.h addresses:
; TBL_RECIP 0x4000, TBL_HNEAR 0x4A00, TBL_HMID 0x4C00, TBL_HFAR 0x5000.
; Keeps IX and IY.
;
; In C, the loop of render.c cast with cast_one for a plain wall:
;   for (i = 0; i < RAYS; ++i, ca_rx += ca_stx, ca_ry += ca_sty) {
;       rdx = ca_rx >> 16; rdy = ca_ry >> 16;
;       (the set-up of cast_one, then t = cast_walk();)
;       if (t & 0x80) { ca_special[i] = 1; continue; }
;       ca_special[i] = 0;
;       (the wall part of cast_one)
;   }

PUBLIC _cast_rays, _ca_rx, _ca_ry, _ca_stx, _ca_sty, _ca_special
EXTERN _player_x, _player_y, _ray_want, _ray_dist

DOORWALL equ 98

_ca_rx:     defs 4
_ca_ry:     defs 4
_ca_stx:    defs 4
_ca_sty:    defs 4
_ca_special: defs 160
ca_i:       defb 0
ca_t:       defb 0
ca_tc:      defb 0
ca_prev:    defb 0
ca_rdx:     defw 0
ca_rdy:     defw 0
ca_perp:    defw 0
ca_want:    defw 0
ca_dist:    defw 0

; HL = |HL|
ca_abs:
    bit 7,h
    ret z
    xor a
    sub l
    ld l,a
    sbc a,a
    sub h
    ld h,a
    ret

; DE = the delta distance for the ray component in HL (TBL_RECIP).
ca_recip:
    call ca_abs
    srl h
    rr l
    srl h
    rr l
    srl h
    rr l
    res 0,l
    ld de,0x4000
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ret

; HL = (A * DE) >> 8, A = 1-255.
ca_frac:
    ld b,a
    ld c,e
    ld e,a
    mul d,e                     ; A * DE.h
    ex de,hl
    ld d,b
    ld e,c
    mul d,e                     ; A * DE.l
    ld a,d
    add a,l
    ld l,a
    ret nc
    inc h
    ret

_cast_rays:
    ld hl,(_ray_want)
    ld (ca_want),hl
    ld hl,(_ray_dist)
    ld (ca_dist),hl
    xor a
    ld (ca_i),a
ray_loop:
    ld hl,(_ca_rx+2)
    ld (ca_rdx),hl
    ld hl,(_ca_ry+2)
    ld (ca_rdy),hl

    ; x: step, delta and side distance
    ld hl,(ca_rdx)
    call ca_recip
    ld (_cw_ddx),de
    ld a,(_player_x)
    ld hl,(ca_rdx)
    bit 7,h
    ld hl,-64
    jr nz,rx_neg
    ld hl,64
    neg                         ; 256 - fraction; 0 means 256
    jr nz,rx_neg
    ld (_cw_stx),hl
    ld (_cw_sdx),de
    jr rx_done
rx_neg:
    ld (_cw_stx),hl
    or a
    jr nz,rx_mul
    ld hl,0                     ; fraction 0 going -x: distance 0
    ld (_cw_sdx),hl
    jr rx_done
rx_mul:
    call ca_frac
    ld (_cw_sdx),hl
rx_done:

    ; y
    ld hl,(ca_rdy)
    call ca_recip
    ld (_cw_ddy),de
    ld a,(_player_y)
    ld hl,(ca_rdy)
    bit 7,h
    ld hl,-1
    jr nz,ry_neg
    ld hl,1
    neg
    jr nz,ry_neg
    ld (_cw_sty),hl
    ld (_cw_sdy),de
    jr ry_done
ry_neg:
    ld (_cw_sty),hl
    or a
    jr nz,ry_mul
    ld hl,0
    ld (_cw_sdy),hl
    jr ry_done
ry_mul:
    call ca_frac
    ld (_cw_sdy),hl
ry_done:

    ; the player's tile, x * 64 + y
    ld a,(_player_x+1)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld a,(_player_y+1)
    or l
    ld l,a
    ld (_cw_p),hl

    call _cast_walk
    ld a,l
    ld (ca_t),a
    ld hl,_ca_special
    ld a,(ca_i)
    add a,l
    ld l,a
    adc a,h
    sub l
    ld h,a
    ld a,(ca_t)
    and 0x80
    rlca
    ld (hl),a                   ; 1 for a door or a push wall
    jp nz,ray_next

    ld a,(_cw_side)
    or a
    jr nz,side1
    ; side 0: an x line
    ld hl,(_cw_sdx)
    ld de,(_cw_ddx)
    or a
    sbc hl,de
    ld (ca_perp),hl
    ld de,(ca_rdy)
    push de
    push hl
    call _mul_s14
    ld de,(_player_y)
    add hl,de
    ld a,l
    srl a
    srl a
    ld hl,(ca_rdx)
    bit 7,h
    jr z,s0_keep
    cpl
    and 63                      ; 63 - tc
s0_keep:
    ld (ca_tc),a
    ld hl,(_cw_p)
    ld de,(_cw_stx)
    jr wall_prev
side1:
    ld hl,(_cw_sdy)
    ld de,(_cw_ddy)
    or a
    sbc hl,de
    ld (ca_perp),hl
    ld de,(ca_rdx)
    push de
    push hl
    call _mul_s14
    ld de,(_player_x)
    add hl,de
    ld a,l
    srl a
    srl a
    ld hl,(ca_rdy)
    bit 7,h
    jr nz,s1_keep
    ld e,a
    ld a,h
    or l
    ld a,e
    jr z,s1_keep                ; rdy 0: no flip
    cpl
    and 63
s1_keep:
    ld (ca_tc),a
    ld hl,(_cw_p)
    ld de,(_cw_sty)
wall_prev:
    or a
    sbc hl,de
    ld a,(hl)
    ld (ca_prev),a

    ; the texture: the door frame next to a door, else the wall's side
    ld a,(ca_t)
    bit 6,a
    jr z,tex_wall
    ld a,(ca_prev)
    bit 7,a
    jr z,tex_wall
    ld a,(_cw_side)
    ld b,a
    ld a,DOORWALL+3
    sub b
    jr tex_done
tex_wall:
    ld a,(ca_t)
    and 0x3F
    dec a
    add a,a
    ld b,a
    ld a,(_cw_side)
    xor 1
    add a,b
tex_done:
    ld c,a                      ; C = texture

    ; the height for the distance (render.c height_of)
    ld hl,(ca_perp)
    ld a,h
    or a
    jr nz,h_mid
    add hl,hl
    ld de,0x4A00
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    jr h_store
h_mid:
    ld de,0x1100
    or a
    sbc hl,de
    jr nc,h_far
    add hl,de
    dec h                       ; perp - 256
    srl h
    rr l
    srl h
    rr l
    ld de,0x4C00
    add hl,de
    ld e,(hl)
    ld d,0
    jr h_store
h_far:
    add hl,de
    add hl,hl
    add hl,hl
    ld l,h                      ; perp >> 6
    ld h,0x50
    ld e,(hl)
    ld d,0
h_store:
    ld hl,(ca_want)
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld (hl),c
    inc hl
    ld a,(ca_tc)
    ld (hl),a
    ld hl,(ca_dist)
    ld de,(ca_perp)
    ld (hl),e
    inc hl
    ld (hl),d

ray_next:
    ld hl,(ca_want)
    ld de,4
    add hl,de
    ld (ca_want),hl
    ld hl,(ca_dist)
    inc hl
    inc hl
    ld (ca_dist),hl
    ld hl,(_ca_rx)
    ld de,(_ca_stx)
    add hl,de
    ld (_ca_rx),hl
    ld hl,(_ca_rx+2)
    ld de,(_ca_stx+2)
    adc hl,de
    ld (_ca_rx+2),hl
    ld hl,(_ca_ry)
    ld de,(_ca_sty)
    add hl,de
    ld (_ca_ry),hl
    ld hl,(_ca_ry+2)
    ld de,(_ca_sty+2)
    adc hl,de
    ld (_ca_ry+2),hl
    ld a,(ca_i)
    inc a
    ld (ca_i),a
    cp 160
    jp nz,ray_loop
    ret
