/* sprites: static objects and actors in the view (WL_DRAW.C DrawScaleds,
 * TransformActor, CalcRotate; WL_SCALE.C ScaleShape), in code bank
 * BANK_RENDER.
 *
 * sprites_collect runs with the level pages mapped, after the cast: it
 * moves each static and actor into view space, keeps those in front of the
 * player and on the screen, sorts them far to near, and makes sure each one
 * is in the sprite cache. sprites_draw then draws them over the walls,
 * column pair by column pair, where they are nearer than the wall of that
 * ray (ray_dist), with the transparent texel skipped.
 *
 * A sprite is 64x64 texels and stands on the floor like a wall of the same
 * distance, so its height and width are the wall height there. The sprite
 * cache holds sprites unpacked from VSWAP's post format (t_compshape) into
 * 64x64 column by column, PAL_TRANSPARENT where nothing is drawn: two to a
 * page from SPRC_PAGE, the least recently used given up first.
 *
 * Each column pair has a signature of the sprites that show in it
 * (spr_sig); render.c draws a pair again only when its wall or its
 * signature changed, and sprites_draw draws only those pairs.
 */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "dma/dma.h"
#include "sound/sound.h"
#include "../wolf.h"
#include "../sin.h"
#include "render.h"

#define MAXVIS          48
#define MINZ            64      /* nearer than this (8.8) is not drawn */
#define NUMSPRITES      436
#define K_PROJ          219     /* (VIEW_W / 2) / 0.73: render.c */

typedef struct {
    uint16_t tz;                /* depth, 8.8 tiles */
    int16_t sx;                 /* screen x of the centre */
    uint16_t h;                 /* height and width in pixels */
    uint16_t shape;
    uint8_t slot;
} vis_t;

/* WORKAROUND(z88dk bank-array-integer-range): the plain form is the array
   under its own name; zsdcc takes the high byte of a bank array address as
   (_a)/256, which z80asm warns about. Each array is reached through a
   pointer of that name. */
static vis_t vis_a[MAXVIS];
static uint8_t slot_of_a[NUMSPRITES];
static uint16_t slot_owner_a[SPRC_SLOTS];
static uint8_t slot_stamp_a[SPRC_SLOTS];
vis_t *vis = vis_a;
static uint8_t *slot_of = slot_of_a;
uint16_t *slot_owner = slot_owner_a;
static uint8_t *slot_stamp = slot_stamp_a;
uint8_t vis_n;
static uint8_t stamp;

static int16_t fx, fy, rx, ry;  /* forward and right, 1.14 */

void sprites_reset(void)
{
    memset(slot_of, 0xFF, sizeof slot_of_a);
    memset(slot_owner, 0xFF, sizeof slot_owner_a);
}

static int16_t smul14(int16_t a, int16_t b)
{
    return a < 0 ? -mul_s14((uint16_t)-a, b) : mul_s14((uint16_t)a, b);
}

static uint16_t height_at(uint16_t z)
{
    if (z < 256)
        return TBL_HNEAR[z];
    if (z < 4352)
        return TBL_HMID[(z - 256) >> 2];
    return TBL_HFAR[z >> 6];
}

/* Unpacks VSWAP sprite shape into cache slot s. The chunk is in MMU0-1,
   the slot's page in MMU2 for the time of it. */
static void unpack(uint16_t shape, uint8_t s)
{
    uint16_t pos, left, right, x, end;
    const uint8_t *shp;
    const uint16_t *dofs, *cmd;
    uint8_t *dst, *col, y0, y1;
    int16_t so;

    pos = wl_chunk512[wl_spr_start + shape];
    ZXN_NEXTREGA(0x50, VSWAP_PAGE + (pos >> 4));
    ZXN_NEXTREGA(0x51, VSWAP_PAGE + (pos >> 4) + 1);
    ZXN_NEXTREGA(0x52, SPRC_PAGE + (s >> 1));
    dst = wl_tbl + ((uint16_t)(s & 1) << 12);
    sp_snd_pause();                     /* the fill uses the zxnDMA */
    sp_dma_fill(dst, 4096, PAL_TRANSPARENT);
    sp_snd_resume();
    if (pos) {
        shp = wl_lvl + ((pos & 15) << 9);
        left = shp[0] | (shp[1] << 8);
        right = shp[2] | (shp[3] << 8);
        dofs = (const uint16_t *)(shp + 4);
        for (x = left; x <= right && x < 64; ++x) {
            cmd = (const uint16_t *)(shp + dofs[x - left]);
            col = dst + (x << 6);
            while ((end = cmd[0]) != 0) {
                so = (int16_t)cmd[1];
                y0 = (uint8_t)(cmd[2] >> 1);
                y1 = (uint8_t)(end >> 1);
                if (y1 > y0 && y1 <= 64)
                    memcpy(col + y0, shp + so + y0, y1 - y0);
                cmd += 3;
            }
        }
    }
    ZXN_NEXTREGA(0x52, 10);
    lvl_map();
}

/* The cache slot of shape, unpacked if it is not there. */
static uint8_t cache_get(uint16_t shape)
{
    uint8_t s = slot_of[shape], i, best, age, oldest;

    if (s != 0xFF) {
        slot_stamp[s] = stamp;
        return s;
    }
    best = 0;
    oldest = 0;
    for (i = 0; i < SPRC_SLOTS; ++i) {
        if (slot_owner[i] == 0xFFFF) {
            best = i;
            break;
        }
        age = stamp - slot_stamp[i];
        if (age > oldest) {
            oldest = age;
            best = i;
        }
    }
    if (slot_owner[best] != 0xFFFF)
        slot_of[slot_owner[best]] = 0xFF;
    slot_owner[best] = shape;
    slot_of[shape] = best;
    slot_stamp[best] = stamp;
    unpack(shape, best);
    return best;
}

/* An object at ox, oy (8.8) with VSWAP sprite shape; for an actor, dir and
   rotate turn the shape to the view (CalcRotate). */
static int16_t add_sx;
static uint16_t add_tz;

static uint8_t add(uint16_t ox, uint16_t oy, uint16_t shape, uint8_t rotate, uint8_t dir)
{
    int16_t dx, dy, tx, sx;
    uint16_t tz, h, a;
    uint8_t i;
    vis_t *v;

    if (vis_n == MAXVIS)
        return 0;
    dx = (int16_t)(ox - player_x);
    dy = (int16_t)(oy - player_y);
    tz = (uint16_t)(smul14(dx, fx) + smul14(dy, fy));
    if ((int16_t)tz < MINZ)
        return 0;
    tx = smul14(dx, rx) + smul14(dy, ry);
    h = height_at(tz);
    sx = VIEW_W / 2 + (int16_t)(((int32_t)tx * K_PROJ) / (int16_t)tz);
    if (sx + (int16_t)(h >> 1) <= 0 || sx - (int16_t)(h >> 1) >= VIEW_W)
        return 0;
    add_sx = sx;
    add_tz = tz;
    if (rotate) {
        a = player_ang + (uint16_t)(((int16_t)(VIEW_W / 2 - sx) * 91) >> 8);
        a = (a - ANG_180 - (uint16_t)dir * 128 + 64) & ANG_MASK;
        shape += rotate == 2 ? (a >> 9) * 4 : a >> 7;
    }
    /* Keep the list far to near. */
    i = vis_n++;
    while (i && vis[i - 1].tz < tz) {
        vis[i] = vis[i - 1];
        --i;
    }
    v = &vis[i];
    v->tz = tz;
    v->sx = sx;
    v->h = h;
    v->shape = shape;
    return 1;
}

/* The first and the end pair of a sprite's columns, as sprites_draw
   draws them. */
static int16_t span_x, span_end;

static void span(const vis_t *v)
{
    int16_t left = v->sx - (int16_t)(v->h >> 1);

    span_x = left < 0 ? 0 : (left & ~1);
    span_end = left + (int16_t)v->h;
    if (span_end > VIEW_W)
        span_end = VIEW_W;
}

/* Adds the sprite to the signature of each pair where it shows. */
static void sign(const vis_t *v)
{
    uint16_t sig = v->shape * 7 + v->tz + (uint16_t)v->sx * 3 + v->h;
    int16_t x;

    span(v);
    for (x = span_x; x < span_end; x += 2)
        if (ray_dist[x >> 1] > v->tz)
            spr_sig[x >> 1] = spr_sig[x >> 1] * 5 + sig + 1;
}

void sprites_collect(void)
{
    uint16_t n;
    const static_t *so;
    actor_t *ob;
    uint8_t ptx, pty;
    int8_t fx8, fy8;

    fx = sin_a(player_ang + ANG_90);
    fy = -sin_a(player_ang);
    rx = sin_a(player_ang);
    ry = fx;
    vis_n = 0;
    ++stamp;

    /* Quick tests before the transform: the object's area joined to the
       player's (AREABYPLAYER), and not behind the player (the dot product
       of the tile offset with the view direction, in whole tiles). */
    ptx = player_x >> 8;
    pty = player_y >> 8;
    fx8 = fx >> 8;
    fy8 = fy >> 8;
    for (n = 0, so = STATICS; n < MAXSTATS; ++n, ++so) {
        if (so->shape == 0xFF)
            continue;
        if (!AREABYPLAYER[AREAMAP[MAPXY(so->tilex, so->tiley)] & 0x3F])
            continue;
        if ((int16_t)((int8_t)(so->tilex - ptx)) * fx8 + (int16_t)((int8_t)(so->tiley - pty)) * fy8 < -64)
            continue;
        add(((uint16_t)so->tilex << 8) | 0x80, ((uint16_t)so->tiley << 8) | 0x80,
            so->shape, 0, 0);
    }
    for (n = 0, ob = actors; n < actor_count; ++n, ++ob) {
        if (ob->obclass == OB_NOTHING)
            continue;
        ob->flags &= ~FL_VISABLE;
        if (!AREABYPLAYER[ob->areanumber & 0x3F])
            continue;
        if (!add(ob->x, ob->y, ob->shape, ob->rotate, ob->dir))
            continue;
        /* In view when its centre column is in front of the wall there. */
        if (add_sx >= 0 && add_sx < VIEW_W && ray_dist[add_sx >> 1] > add_tz) {
            ob->flags |= FL_VISABLE;
            ob->viewx = add_sx;
            ob->transx = add_tz;
        }
    }
    memset(spr_sig, 0, RAYS * 2);
    for (n = 0; n < vis_n; ++n) {
        vis[n].slot = cache_get(vis[n].shape);
        sign(&vis[n]);
    }
}

void sprites_draw(void)
{
    uint8_t n, vh, top, tcol, pg;
    int16_t left, x;
    uint16_t h, step, tz, xs, ofs, skip;
    const vis_t *v;

    for (n = 0, v = vis; n < vis_n; ++n, ++v) {
        h = v->h;
        tz = v->tz;
        pg = SPRC_PAGE + (v->slot >> 1);
        ZXN_NEXTREGA(0x50, pg);
        ofs = (uint16_t)(v->slot & 1) << 12;
        step = h < TBL_STEP_N * 2 ? TBL_STEP[h >> 1] : TBL_STEP[TBL_STEP_N - 1];
        vh = h > VIEW_H ? VIEW_H : (uint8_t)h;
        top = (VIEW_H - vh) >> 1;
        skip = (h - vh) >> 1;
        left = v->sx - (int16_t)(h >> 1);
        span(v);
        for (x = span_x; x < span_end; x += 2) {
            if (!redraw[x >> 1] || ray_dist[x >> 1] <= tz)
                continue;
            xs = x > left ? (uint16_t)(x - left) : 0;
            tcol = (uint8_t)(((uint32_t)xs * step) >> 8);
            if (tcol > 63)
                tcol = 63;
            cl_step = step;
            cl_frac = ((uint16_t)(tcol & 3) << 14) + skip * step;
            cl_srchi = (uint8_t)((ofs >> 8) + (tcol >> 2));
            IO_LAYER_2_CONFIG = 0x10 | (uint8_t)(x >> 6);
            cl_dst = (((uint16_t)x & 63) << 8) | (VIEW_TOP + top);
            cl_count = vh;
            cl_spr2();
        }
    }
}
