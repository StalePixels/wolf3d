; col.asm: the column loops of the renderer, in main memory. The arguments
; are the cl_ variables below (render.h). The texel of each pixel is at (cl_srchi, high
; byte of the 8.8 position); the position starts at cl_frac and goes up by
; cl_step at each pixel. cl_dst counts down its 256-byte Layer 2 column, and
; the column after it, 256 bytes on, gets the same pixel: a ray is two
; columns wide (wolf.h).

SECTION code_user

PUBLIC _cl_dst, _cl_frac, _cl_step, _cl_srchi, _cl_count
PUBLIC _cl_col2, _cl_fill2, _cl_spr2

VIEW_H equ 160
TRANSPARENT equ 0xFF

_cl_dst:    defw 0
_cl_frac:   defw 0
_cl_step:   defw 0
_cl_srchi:  defb 0
_cl_count:  defb 0

; void cl_col2(void) __preserves_regs(iyl,iyh)
; Jumps into VIEW_H copies of a 48 T-state step, with SP holding the step,
; so interrupts are off while it runs and on when it returns. Keeps IX and IY.
;
; In C, with the same arguments:
;   uint8_t *d = (uint8_t *)cl_dst;
;   uint16_t f = cl_frac;
;   for (n = cl_count; n; --n) {
;       uint8_t t = *(uint8_t *)((cl_srchi << 8) | (f >> 8));
;       d[0] = t; d[256] = t; ++d; f += cl_step;
;   }
_cl_col2:
    ld a,(_cl_count)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl                   ; 8 bytes a step
    ex de,hl
    ld hl,col_end
    or a
    sbc hl,de
    ld (col_jump+1),hl
    ld a,(_cl_srchi)
    ld b,a
    ld de,(_cl_dst)
    ld hl,(_cl_frac)
    di
    ld (col_sp+1),sp
    ld sp,(_cl_step)
col_jump:
    jp 0
    REPT VIEW_H
    ld c,h
    ld a,(bc)
    ld (de),a
    inc d
    ld (de),a
    dec d
    inc e
    add hl,sp
    ENDR
col_end:
col_sp:
    ld sp,0
    ei
    ret

; void cl_fill2(void) __preserves_regs(iyl,iyh)
; 18 T-states a pixel for the two columns. Keeps IX and IY.
;
; In C:
;   uint8_t *d = (uint8_t *)cl_dst;
;   for (n = cl_count; n; --n) { d[0] = TRANSPARENT; d[256] = TRANSPARENT; ++d; }
_cl_fill2:
    ld a,(_cl_count)
    ld l,a
    ld h,0
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de                   ; 5 bytes a step
    ex de,hl
    ld hl,fill_end
    or a
    sbc hl,de
    ld (fill_jump+1),hl
    ld hl,(_cl_dst)
    ld a,TRANSPARENT
fill_jump:
    jp 0
    REPT VIEW_H
    ld (hl),a
    inc h
    ld (hl),a
    dec h
    inc l
    ENDR
fill_end:
    ret

; void cl_spr2(void) __preserves_regs(iyl,iyh)
; cl_col2 for a sprite: a texel that is TRANSPARENT is not written. 40 or
; 56 T-states a pixel. Interrupts are off while it runs. Keeps IX and IY.
;
; In C:
;   uint8_t *d = (uint8_t *)cl_dst;
;   uint16_t f = cl_frac;
;   for (n = cl_count; n; --n) {
;       uint8_t t = *(uint8_t *)((cl_srchi << 8) | (f >> 8));
;       if (t != TRANSPARENT) { d[0] = t; d[256] = t; }
;       ++d; f += cl_step;
;   }
_cl_spr2:
    ld a,(_cl_count)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    ld d,h
    ld e,l
    add hl,hl
    add hl,de                   ; 12 bytes a step
    ex de,hl
    ld hl,spr_end
    or a
    sbc hl,de
    ld (spr_jump+1),hl
    ld a,(_cl_srchi)
    ld b,a
    ld de,(_cl_dst)
    ld hl,(_cl_frac)
    di
    ld (spr_sp+1),sp
    ld sp,(_cl_step)
spr_jump:
    jp 0
    REPT VIEW_H
    ld c,h
    ld a,(bc)
    inc a
    jr z,ASMPC+7
    dec a
    ld (de),a
    inc d
    ld (de),a
    dec d
    inc e
    add hl,sp
    ENDR
spr_end:
spr_sp:
    ld sp,0
    ei
    ret
