/* render.h: the render bank's shared names, and the column routines of
 * col.asm (main memory), whose arguments are in the cl_ variables there.
 */
#ifndef RENDER_H
#define RENDER_H

#include <stdint.h>
#include "../wolf.h"

extern col_t *ray_want;
extern col_t (*ray_have)[RAYS];
extern uint16_t *ray_dist;
extern uint16_t *spr_sig;        /* this frame: the sprites in each pair */
extern uint8_t *redraw;          /* this frame: pairs drawn again */

extern uint16_t cl_dst;         /* Layer 2 address in the 0x0000 window: column, row */
extern uint16_t cl_frac;        /* 8.8; the high byte is the low byte of the texel address */
extern uint16_t cl_step;        /* 8.8 texels a pixel */
extern uint8_t cl_srchi;        /* high byte of the texel address */
extern uint8_t cl_count;        /* pixels, 1-160 */

/* Draws cl_count pixels of a scaled texture column down two screen columns
   from cl_dst. */
void cl_col2(void) __preserves_regs(iyl,iyh);
/* Writes the transparent colour to cl_count pixels down two screen columns
   from cl_dst. */
void cl_fill2(void) __preserves_regs(iyl,iyh);

/* Draws cl_count pixels of a scaled sprite column down two screen columns
   from cl_dst, leaving the pixels whose texel is PAL_TRANSPARENT. */
void cl_spr2(void) __preserves_regs(iyl,iyh);

/* sprites.c */
void sprites_reset(void);
void sprites_collect(void);
void sprites_draw(void);

/* cast.asm: the grid walk and the multiplies of the cast. */
extern uint16_t cw_sdx, cw_sdy;     /* 8.8 distance to the next x line, y line */
extern uint16_t cw_ddx, cw_ddy;     /* 8.8 distance between x lines, y lines */
extern int16_t cw_stx, cw_sty;      /* tile pointer step: +-64 in x, +-1 in y */
extern uint8_t *cw_p;               /* tile pointer */
extern uint8_t cw_side;             /* 0: the last step crossed an x line */
uint8_t cast_walk(void) __preserves_regs(iyl,iyh);
extern int32_t ca_rx, ca_ry, ca_stx, ca_sty;
extern uint8_t ca_special[RAYS];
void cast_rays(void) __preserves_regs(iyl,iyh);
uint16_t mul_frac(uint16_t f, uint16_t d) __preserves_regs(iyl,iyh) __z88dk_callee;
int16_t mul_s14(uint16_t a, int16_t b) __preserves_regs(iyl,iyh) __z88dk_callee;

#endif
