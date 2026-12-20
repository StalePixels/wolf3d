/* render: the 3D view, in code bank BANK_RENDER.
 *
 * render_frame casts one ray for each pair of screen columns from the
 * player (cast), then draws each pair whose wall changed into the Layer 2
 * buffer in NextReg 0x13 (draw), as WL_DRAW.C ThreeDRefresh does with
 * AsmRefresh and ScalePost.
 *
 * The cast is a grid walk with a direction vector and a camera plane of
 * 0.73, Wolf's field of view (WL_MAIN.C CalcProjection: half a tile at the
 * focal length 0x5700 + MINDIST). The distance is the perpendicular one.
 * Fixed point: positions and distances are 8.8 tiles, directions 1.14.
 * Doors stand in the middle of their tile and slide by their position
 * (HitVertDoor, HitHorizDoor). A wall next to a door shows the door frame
 * (HitVertWall, HitHorizWall, tile bit 0x40).
 *
 * Walls are centred on the horizon (WL_SCALE.C ScalePost) and the floor and
 * ceiling are the copper's fallback colour behind transparent Layer 2, so a
 * column draws only its wall, and only when it changed: ray_have holds what
 * each buffer shows. When a wall replaces a taller one, the two spans the
 * old one leaves get the transparent colour.
 *
 * MMU0-1 hold the level pages while the rays are cast, and the two VSWAP
 * pages of a texture while it is drawn. Layer 2 writes go through the port
 * 0x123B mapping over 0x0000-0x3FFF, which does not change what reads see.
 */
#include <stdint.h>
#include <arch/zxn.h>

#include "../wolf.h"
#include "../sin.h"
#include "render.h"

/* WORKAROUND(z88dk bank-array-integer-range): the plain form is the array
   under its own name; zsdcc takes the high byte of a bank array address as
   (_a)/256, which z80asm warns about. Each array is reached through a
   pointer of that name. */
static col_t ray_want_a[RAYS];
static col_t ray_have_a[2][RAYS];
static uint16_t ray_dist_a[RAYS];   /* perpendicular distance, 8.8 */
static uint16_t spr_sig_a[RAYS];
static uint16_t have_sig_a[2][RAYS];
static uint8_t redraw_a[RAYS];
col_t *ray_want = ray_want_a;
col_t (*ray_have)[RAYS] = ray_have_a;
uint16_t *ray_dist = ray_dist_a;
uint16_t *spr_sig = spr_sig_a;
uint16_t (*have_sig)[RAYS] = have_sig_a;
uint8_t *redraw = redraw_a;

/* The view of the last cast, to skip the cast when nothing moved. */
uint16_t cast_x, cast_y, cast_ang;    
static uint8_t cast_valid;

/* WORKAROUND(z88dk bank-array-integer-range): ca_special (cast.asm) is
   reached through a pointer. */
static const uint8_t *special = ca_special;

/* Camera plane length 0.73 in 1.14. */
#define PLANE 11960

/* The 16K part of the buffer and the texture now mapped. */
static uint8_t cur_part;
static uint8_t cur_tex;

static uint16_t height_of(uint16_t perp)
{
    if (perp < 256)
        return TBL_HNEAR[perp];
    if (perp < 4352)
        return TBL_HMID[(perp - 256) >> 2];
    return TBL_HFAR[perp >> 6];
}

static uint8_t door_chunk(uint8_t lock, uint8_t vertical)
{
    uint8_t c = DOORWALL;

    if (lock == 5)
        c += 4;
    else if (lock)
        c += 6;
    return c + vertical;
}

static void cast_one(int16_t rdx, int16_t rdy, uint8_t i)
{
    uint16_t perp, w, cell, off;
    uint8_t side, t, tc, tex, prev, along_x;
    door_t *dr;

    cw_ddx = TBL_RECIP[(uint16_t)(rdx < 0 ? -rdx : rdx) >> 4];
    cw_ddy = TBL_RECIP[(uint16_t)(rdy < 0 ? -rdy : rdy) >> 4];
    cw_p = TILEMAP + MAPXY(player_x >> 8, player_y >> 8);
    if (rdx < 0) {
        cw_stx = -64;
        cw_sdx = mul_frac((uint8_t)player_x, cw_ddx);
    } else {
        cw_stx = 64;
        cw_sdx = mul_frac(256 - (uint8_t)player_x, cw_ddx);
    }
    if (rdy < 0) {
        cw_sty = -1;
        cw_sdy = mul_frac((uint8_t)player_y, cw_ddy);
    } else {
        cw_sty = 1;
        cw_sdy = mul_frac(256 - (uint8_t)player_y, cw_ddy);
    }

    /* The map has a wall all round, so the walk ends. */
    for (;;) {
        t = cast_walk();
        side = cw_side;
        if ((t & 0xC0) == 0xC0) {
            /* The moving push wall: its face is pwall_pos / 64 of a tile
               along pwall_dir (WL_DRAW.C HitHorizPWall, HitVertPWall). */
            cell = (uint16_t)(cw_p - TILEMAP);
            off = pwall_pos << 2;
            along_x = !(pwall_dir & 2);
            if (along_x == (side == 0)) {
                if (side == 0) {
                    perp = cw_sdx - cw_ddx + mul_frac(off, cw_ddx);
                    w = player_y + mul_s14(perp, rdy);
                    if ((uint8_t)(w >> 8) != (uint8_t)(cell & 63))
                        continue;
                } else {
                    perp = cw_sdy - cw_ddy + mul_frac(off, cw_ddy);
                    w = player_x + mul_s14(perp, rdx);
                    if ((uint8_t)(w >> 8) != (uint8_t)(cell >> 6))
                        continue;
                }
            } else {
                /* A side of the block: the part of the tile it fills. */
                if (side == 0) {
                    perp = cw_sdx - cw_ddx;
                    w = player_y + mul_s14(perp, rdy);
                } else {
                    perp = cw_sdy - cw_ddy;
                    w = player_x + mul_s14(perp, rdx);
                }
                if (pwall_dir == DI_EAST || pwall_dir == DI_SOUTH) {
                    if ((uint8_t)w < off)
                        continue;
                } else if ((uint8_t)w >= (uint8_t)(256 - off)) {
                    continue;
                }
            }
            tc = (uint8_t)w >> 2;
            if (side == 0 ? rdx < 0 : rdy > 0)
                tc = 63 - tc;
            tex = (uint8_t)(((t & 0x3F) - 1) * 2 + (side ^ 1));
            break;
        }
        if (t & 0x80) {
            dr = &doors[t & 0x7F];
            if (dr->vertical != (side == 0))
                continue;
            cell = (uint16_t)(cw_p - TILEMAP);
            if (side == 0) {
                perp = cw_sdx - (cw_ddx >> 1);
                w = player_y + mul_s14(perp, rdy);
                if ((uint8_t)(w >> 8) != (uint8_t)(cell & 63))
                    continue;
            } else {
                perp = cw_sdy - (cw_ddy >> 1);
                w = player_x + mul_s14(perp, rdx);
                if ((uint8_t)(w >> 8) != (uint8_t)(cell >> 6))
                    continue;
            }
            if ((uint8_t)w < dr->pos)
                continue;
            tc = (uint8_t)((uint8_t)w - dr->pos) >> 2;
            tex = door_chunk(dr->lock, dr->vertical);
            break;
        }
        /* A wall. */
        if (side == 0) {
            perp = cw_sdx - cw_ddx;
            w = player_y + mul_s14(perp, rdy);
            tc = (uint8_t)w >> 2;
            if (rdx < 0)
                tc = 63 - tc;
            prev = *(cw_p - cw_stx);
        } else {
            perp = cw_sdy - cw_ddy;
            w = player_x + mul_s14(perp, rdx);
            tc = (uint8_t)w >> 2;
            if (rdy > 0)
                tc = 63 - tc;
            prev = *(cw_p - cw_sty);
        }
        if ((t & 0x40) && (prev & 0x80))
            tex = DOORWALL + 3 - side;
        else
            tex = (uint8_t)(((t & 0x3F) - 1) * 2 + (side ^ 1));
        break;
    }

    ray_dist[i] = perp;
    ray_want[i].s.h = height_of(perp);
    ray_want[i].s.tex = tex;
    ray_want[i].s.tc = tc;
}

static void cast(void)
{
    int16_t dx, dy, plx, ply;
    int32_t rx, ry, stx, sty;
    uint8_t i;

    dx = sin_a(player_ang + ANG_90);
    dy = -sin_a(player_ang);
    plx = -(int16_t)(((int32_t)dy * PLANE) >> 14);
    ply = (int16_t)(((int32_t)dx * PLANE) >> 14);

    /* Ray i: dir - plane + plane * (2i + 1) / RAYS, with 16 more bits. */
    stx = ((int32_t)plx << 17) / RAYS;
    sty = ((int32_t)ply << 17) / RAYS;
    rx = ((int32_t)(dx - plx) << 16) + stx / 2;
    ry = ((int32_t)(dy - ply) << 16) + sty / 2;

    /* cast.asm casts the rays that end on a plain wall; the rest here. */
    ca_rx = rx;
    ca_ry = ry;
    ca_stx = stx;
    ca_sty = sty;
    cast_rays();
    for (i = 0; i < RAYS; ++i, rx += stx, ry += sty)
        if (special[i])
            cast_one((int16_t)(rx >> 16), (int16_t)(ry >> 16), i);
}

/* Maps the texture of VSWAP chunk tex at 0x0000: its two pages in MMU0-1.
   Returns the offset of the chunk in the window. */
static uint16_t tex_ofs;

static void map_tex(uint8_t tex)
{
    uint16_t pos;
    uint8_t pg;

    if (tex == cur_tex)
        return;
    cur_tex = tex;
    pos = wl_chunk512[tex];
    pg = (uint8_t)(VSWAP_PAGE + (pos >> 4));
    ZXN_NEXTREGA(0x50, pg);
    ZXN_NEXTREGA(0x51, pg + 1);
    tex_ofs = (pos & 15) << 9;
}

static void map_part(uint8_t part)
{
    if (part != cur_part) {
        cur_part = part;
        IO_LAYER_2_CONFIG = 0x10 | part;
    }
}

/* Fills rows top to top + n - 1 of the pair at x with the transparent
   colour. */
static void fill(uint16_t x, uint8_t top, uint8_t n)
{
    if (!n)
        return;
    map_part((uint8_t)(x >> 6));
    cl_dst = (((uint16_t)x & 63) << 8) | top;
    cl_count = n;
    cl_fill2();
}

static void draw(void)
{
    uint8_t i, vh, ovh, top, wall_new;
    uint16_t x, h, oh, step, skip, *hsig;
    col_t *have, *want;

    have = ray_have[wl_shadow];
    hsig = have_sig[wl_shadow];
    want = ray_want;
    cur_part = 0xFF;
    cur_tex = 0xFF;

    IO_LAYER_2_CONFIG = 0x0B;           /* write map, shown, shadow buffer */
    for (i = 0, x = 0; i < RAYS; ++i, x += 2, ++have, ++want) {
        /* A pair is drawn again when its wall changed, or the sprites in
           it did; the wall too when old sprite pixels must go. */
        wall_new = want->all != have->all;
        redraw[i] = wall_new || spr_sig[i] != hsig[i];
        if (!redraw[i])
            continue;
        if (!wall_new && !hsig[i])
            continue;                   /* sprites over the same bare wall */
        h = want->s.h;
        oh = hsig[i] ? VIEW_H : have->s.h;
        vh = h > VIEW_H ? VIEW_H : (uint8_t)h;
        ovh = oh > VIEW_H ? VIEW_H : (uint8_t)oh;
        top = (VIEW_H - vh) >> 1;

        /* The wall: 8.8 position from the top texel shown. */
        map_tex(want->s.tex);
        step = h < TBL_STEP_N * 2 ? TBL_STEP[h >> 1] : TBL_STEP[TBL_STEP_N - 1];
        skip = (h - vh) >> 1;
        cl_step = step;
        cl_frac = ((uint16_t)(want->s.tc & 3) << 14) + skip * step;
        cl_srchi = (uint8_t)((tex_ofs >> 8) + (want->s.tc >> 2));
        map_part((uint8_t)(x >> 6));
        cl_dst = (((uint16_t)x & 63) << 8) | (VIEW_TOP + top);
        cl_count = vh;
        cl_col2();

        /* What the old, taller wall leaves above and below. */
        if (ovh > vh) {
            fill(x, VIEW_TOP + ((VIEW_H - ovh) >> 1), (ovh - vh) >> 1);
            fill(x, VIEW_TOP + top + vh, (ovh - vh) >> 1);
        }
        have->all = want->all;
    }
    for (i = 0; i < RAYS; ++i)
        if (redraw[i])
            hsig[i] = spr_sig[i];
}

static uint8_t doors_moving(void)
{
    uint8_t d;

    for (d = 0; d < door_count; ++d)
        if (doors[d].action >= DR_OPENING)
            return 1;
    return 0;
}

/* Every column of both buffers is taken as a full-height unknown wall, so
   the next two frames draw all of it and clear what is around it. */
void *render_forget(void)
{
    uint8_t i;

    for (i = 0; i < RAYS; ++i) {
        ray_have[0][i].s.h = VIEW_H;
        ray_have[0][i].s.tex = 0xFF;
        ray_have[1][i].s.h = VIEW_H;
        ray_have[1][i].s.tex = 0xFF;
        have_sig[0][i] = 0;
        have_sig[1][i] = 0;
    }
    sprites_reset();
    cast_valid = 0;
    return 0;
}

void *render_frame(void)
{
    lvl_map();
    if (!cast_valid || player_x != cast_x || player_y != cast_y || player_ang != cast_ang ||
        pwall_state || doors_moving()) {
        cast();
        cast_x = player_x;
        cast_y = player_y;
        cast_ang = player_ang;
        cast_valid = 1;
    }
    sprites_collect();
    draw();
    sprites_draw();
    IO_LAYER_2_CONFIG = 0x10;           /* 16K offset 0 */
    IO_LAYER_2_CONFIG = 0x02;           /* shown, no mapping */
    lvl_map();
    return 0;
}
