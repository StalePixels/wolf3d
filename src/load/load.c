/* load: start-up and level loading, in code bank BANK_LOAD.
 *
 * load_init reads VSWAP.WL1 whole into pages VSWAP_PAGE on, with the fast
 * file reads (file.md, "Fast reads of any file"), keeps the chunk offsets,
 * reads MAPHEAD.WL1, maps GAMEMAPS.WL1, loads the palette and makes the
 * tables at 0x4000.
 *
 * load_level decompresses planes 0 and 1 of map wl_mapon (Carmack, then
 * RLEW: ID_CA.C CA_CacheMap) into pages PLANE0_PAGE and PLANE1_PAGE, and
 * sets up the level pages as WL_GAME.C SetupGameLevel does: walls,
 * doors, area numbers and the player start.
 *
 * This code runs at 0xC000. It maps MMU0 and MMU1 for its windows and
 * calls file functions only with the ROM there (sys_map).
 */
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <arch/zxn/esxdos.h>

#include "palette/palette.h"
#include "file/file.h"
#include "../wolf.h"

extern const uint8_t wl_gamepal[512];
extern const uint8_t wl_gamepal8[256];
extern const int16_t wl_sin257[257];

/* WL_DRAW.C vgaCeiling[], episode 1: the low byte is the palette index. */
static const uint8_t ceiling_index[10] = {
    0x1d, 0x1d, 0x1d, 0x1d, 0x1d, 0x1d, 0x1d, 0x1d, 0x1d, 0xbf
};
#define FLOOR_INDEX 0x19

/* WL_ACT1.C statinfo[]: the type of statics 0-47 (WL_DEF.H stat_t:
   0 dressing, 1 block, 2 and on bonus items). Their sprite is
   SPR_STAT_0 + n, VSWAP sprite n + 2. */
#define ST_BLOCK 1
static const uint8_t stat_type_a[48] = {
    0, 1, 1, 1, 0, 1, 3, 1,
    1, 0, 1, 1, 1, 1, 0, 0,
    1, 1, 1, 0, 5, 6, 1, 0,
    17, 4, 13, 15, 16, 9, 10, 11,
    12, 18, 2, 1, 1, 1, 2, 1,
    1, 0, 0, 0, 0, 1, 1, 0
};
/* WORKAROUND(z88dk bank-array-integer-range): the plain form is the array
   under its own name; zsdcc takes the high byte of a bank array address as
   (_a)/256, which z80asm warns about. Each array is reached through a
   pointer of that name. */
static const uint8_t *stat_type = stat_type_a;

#define NEARTAG 0xA7
#define FARTAG  0xA8

static uint8_t fail(uint8_t status)
{
    wl_status = status;
    return 1;
}

/* Opens a file of the game folder and loads its map from entry first. */
static uint8_t map_file(const char *name, sp_file_map_t *map, uint16_t first)
{
    uint8_t h, r;

    h = esx_f_open(name, ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    if (h == 0xFF) {
        wl_errno = errno;
        return fail(WL_ST_ERR_OPEN);
    }
    map->progress = ui_map_progress;
    r = sp_file_map_load(map, h, fmap_pages, 1, first);
    if (r == SP_FILE_MAP_FULL)
        return fail(WL_ST_ERR_DEFRAG);
    if (r) {
        wl_errno = r;
        return fail(WL_ST_ERR_MAP);
    }
    return 0;
}

static void make_tables(void)
{
    uint16_t i, d;
    uint32_t h;

    /* Delta distance (8.8 tiles) for a ray component of i * 16 + 8 (1.14),
       capped at 64 tiles so a sum of two stays in 16 bits. */
    for (i = 0; i < TBL_RECIP_N; ++i) {
        if (!(i & 127))
            ui_progress(i, TBL_RECIP_N + 1024);
        h = 0x400000UL / (i * 16 + 8);
        TBL_RECIP[i] = h > 0x3FFF ? 0x3FFF : (uint16_t)h;
    }
    /* Wall height for a perpendicular distance d (8.8): (160 / 0.73) / d
       rows, even. 160 / 0.73 * 256 = 56110. */
    for (d = 0; d < 256; ++d) {
        h = d < 64 ? 878 : 56110UL / d;
        TBL_HNEAR[d] = (uint16_t)h & 0xFFFE;
    }
    for (i = 0; i < 1024; ++i) {
        if (!(i & 127))
            ui_progress(TBL_RECIP_N + i, TBL_RECIP_N + 1024);
        d = 256 + i * 4 + 2;
        TBL_HMID[i] = (uint8_t)(56110UL / d) & 0xFE;
    }
    for (i = 0; i < 256; ++i) {
        d = i * 64 + 32;
        TBL_HFAR[i] = d < 4352 ? 12 : (uint8_t)(56110UL / d) & 0xFE;
    }
    /* Texture step: 64 texels over h rows, 8.8. */
    TBL_STEP[0] = 0x2000;
    for (i = 1; i < TBL_STEP_N; ++i)
        TBL_STEP[i] = (uint16_t)(0x4000UL / (i * 2));
    memcpy(TBL_SIN, wl_sin257, sizeof wl_sin257);
}

void *load_init(void)
{
    uint16_t i, n;
    uint32_t pos, size;
    uint8_t h, r;
    const uint8_t *hdr;
    uint8_t head[2 + 10 * 4];

    sys_map();

    /* VSWAP.WL1, whole. */
    ui_step(UI_STEP_VSWAP);
    wl_err_file = WL_F_VSWAP;
    if (map_file("VSWAP.WL1", &fmap_vswap, 0))
        return 0;
    size = fmap_vswap.size;
    for (pos = 0, i = 0; pos < size; pos += 8192, ++i) {
        ui_progress(i, VSWAP_PAGES);
        n = size - pos > 8192 ? 8192 : (uint16_t)(size - pos);
        r = sp_file_map_read_page(&fmap_vswap, pos, VSWAP_PAGE + i, 0, n);
        if (r) {
            wl_errno = r;
            fail(WL_ST_ERR_READ);
            return 0;
        }
    }

    /* MAPHEAD.WL1: the RLEW tag and the offsets of maps 0-9. */
    ui_step(UI_STEP_MAPS);
    wl_err_file = WL_F_MAPHEAD;
    h = esx_f_open("MAPHEAD.WL1", ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    if (h == 0xFF) {
        wl_errno = errno;
        fail(WL_ST_ERR_OPEN);
        return 0;
    }
    n = esx_f_read(h, head, sizeof head);
    wl_errno = errno;
    esx_f_close(h);
    if (n != sizeof head) {
        fail(n == 0xFFFF ? WL_ST_ERR_READ : WL_ST_ERR_DATA);
        return 0;
    }
    memcpy(&wl_rlew_tag, head, 2);
    memcpy(wl_map_offs, head + 2, sizeof wl_map_offs);

    /* GAMEMAPS.WL1 shares the map page, after VSWAP's entries. */
    wl_err_file = WL_F_GAMEMAPS;
    if (map_file("GAMEMAPS.WL1", &fmap_maps, fmap_vswap.first + fmap_vswap.n))
        return 0;

    /* The chunk offsets, from the image: header at the start of the file. */
    ZXN_WRITE_MMU0(VSWAP_PAGE);
    hdr = wl_lvl;
    memcpy(&wl_spr_start, hdr + 2, 2);
    memcpy(&wl_snd_start, hdr + 4, 2);
    for (i = 0; i < 663; ++i) {
        memcpy(&pos, hdr + 6 + i * 4, 4);
        wl_chunk512[i] = (uint16_t)(pos >> 9);
    }
    sys_map();

    sp_pal_9bit_load(RPC_SELECT_LAYER_2_PALETTE_0, 0, wl_gamepal, 0);
    sp_pal_9bit_load(RPC_SELECT_SPRITES_PALETTE_0, 0, wl_gamepal, 0);
    ui_step(UI_STEP_TABLES);
    make_tables();
    return 0;
}

/* Carmack expansion (ID_CA.C CAL_CarmackExpand) from 0x0000 to 0x2000:
   the compressed plane in MMU0, the output in MMU1. len is in bytes. */
static void carmack(uint16_t len)
{
    const uint8_t *in = wl_lvl + 2;
    uint16_t *out = (uint16_t *)(wl_lvl + 0x2000);
    uint16_t *base = out;
    uint16_t ch, *copy;
    uint8_t count;

    len >>= 1;
    while (len) {
        ch = in[0] | (in[1] << 8);
        in += 2;
        count = (uint8_t)ch;
        if ((ch >> 8) == NEARTAG || (ch >> 8) == FARTAG) {
            if (count == 0) {
                ch |= *in++;
                *out++ = ch;
                --len;
            } else {
                if ((ch >> 8) == NEARTAG) {
                    copy = out - *in++;
                } else {
                    copy = base + (in[0] | (in[1] << 8));
                    in += 2;
                }
                len -= count;
                while (count--)
                    *out++ = *copy++;
            }
        } else {
            *out++ = ch;
            --len;
        }
    }
}

/* RLEW expansion (ID_CA.C CA_RLEWexpand) of the Carmack output, after its
   first word, in MMU0 to 4096 words in MMU1. */
static void rlew(void)
{
    const uint16_t *in = (const uint16_t *)(wl_lvl + 2);
    uint16_t *out = (uint16_t *)(wl_lvl + 0x2000);
    uint16_t *end = out + 4096;
    uint16_t v, n;

    while (out < end) {
        v = *in++;
        if (v == wl_rlew_tag) {
            n = *in++;
            v = *in++;
            while (n--)
                *out++ = v;
        } else {
            *out++ = v;
        }
    }
}

/* Reads and expands one plane of the level into page dst. */
static uint8_t load_plane(uint32_t start, uint16_t len, uint8_t dst)
{
    uint8_t r;
    uint16_t exp;

    sys_map();
    r = sp_file_map_read_page(&fmap_maps, start, PLANE_ZIP_PAGE, 0, len);
    if (r) {
        wl_errno = r;
        return fail(WL_ST_ERR_READ);
    }
    ZXN_WRITE_MMU0(PLANE_ZIP_PAGE);
    ZXN_WRITE_MMU1(PLANE_CAR_PAGE);
    exp = *(const uint16_t *)wl_lvl;
    carmack(exp);
    ZXN_WRITE_MMU0(PLANE_CAR_PAGE);
    ZXN_WRITE_MMU1(dst);
    rlew();
    return 0;
}

/* The ambush tiles of the level, kept from the plane 0 pass to the actor
   spawn. */
static uint16_t ambush_a[64];
static uint16_t *ambush = ambush_a;     /* WORKAROUND(z88dk bank-array-integer-range): see stat_type */
static uint8_t ambush_n;

/* Plane 0 while load_level sets up walls and doors: at 0x2000 (MMU1),
   with level page 0 at 0x0000 (MMU0). */
#define PLANE ((uint16_t *)(wl_lvl + 0x2000))    /* [y * 64 + x] */
#define PLANE_LO ((const uint16_t *)wl_lvl)     /* a plane mapped at 0x0000 */

void *load_level(void)
{
    uint8_t head[38];
    uint32_t starts[3];
    uint16_t lens[3];
    uint8_t x, y, t, d, vert, st, r;
    uint16_t tile, i, ns;
    static_t *so;
    actor_t *ob;

    sys_map();
    wl_err_file = WL_F_GAMEMAPS;
    r = sp_file_map_read(&fmap_maps, wl_map_offs[wl_mapon], head, sizeof head);
    if (r) {
        wl_errno = r;
        fail(WL_ST_ERR_READ);
        return 0;
    }
    memcpy(starts, head, 12);
    memcpy(lens, head + 12, 6);
    if (*(uint16_t *)(head + 18) != 64 || *(uint16_t *)(head + 20) != 64 ||
        lens[0] > 8192 || lens[1] > 8192) {
        fail(WL_ST_ERR_LEVEL);
        return 0;
    }
    ambush_n = 0;
    if (load_plane(starts[0], lens[0], PLANE0_PAGE) ||
        load_plane(starts[1], lens[1], PLANE1_PAGE))
        return 0;

    /* Walls, area numbers: plane 0 in MMU1, level page 0 in MMU0. Level
       page 1 (the area map) is filled after, from the same plane. */
    ZXN_WRITE_MMU0(LVL_PAGE0);
    ZXN_WRITE_MMU1(PLANE0_PAGE);
    memset(TILEMAP, 0, 0x2000);
    for (y = 0; y < 64; ++y)
        for (x = 0; x < 64; ++x) {
            tile = PLANE[y * 64 + x];
            if (tile < AREATILE) {
                TILEMAP[MAPXY(x, y)] = (uint8_t)tile;
                ACTORAT[MAPXY(x, y)] = 1;
            }
        }

    /* Doors (WL_ACT1.C SpawnDoor). A door tile takes the area number of
       the tile before it, in plane 0 itself. */
    door_count = 0;
    for (y = 0; y < 64; ++y)
        for (x = 0; x < 64; ++x) {
            tile = PLANE[y * 64 + x];
            if (tile < 90 || tile > 101 || door_count == MAXDOORS)
                continue;
            vert = !(tile & 1);
            d = door_count++;
            doors[d].tilex = x;
            doors[d].tiley = y;
            doors[d].vertical = vert;
            doors[d].lock = (uint8_t)((tile - 90) >> 1);
            doors[d].action = DR_CLOSED;
            doors[d].pos = 0;
            doors[d].ticcount = 0;
            TILEMAP[MAPXY(x, y)] = d | 0x80;
            ACTORAT[MAPXY(x, y)] = 1;
            if (vert) {
                PLANE[y * 64 + x] = PLANE[y * 64 + x - 1];
                TILEMAP[MAPXY(x, y - 1)] |= 0x40;
                TILEMAP[MAPXY(x, y + 1)] |= 0x40;
            } else {
                PLANE[y * 64 + x] = PLANE[(y - 1) * 64 + x];
                TILEMAP[MAPXY(x - 1, y)] |= 0x40;
                TILEMAP[MAPXY(x + 1, y)] |= 0x40;
            }
        }

    /* Ambush markers (SetupGameLevel): the tile takes a neighbour's area. */
    for (y = 1; y < 63; ++y)
        for (x = 1; x < 63; ++x) {
            i = y * 64 + x;
            if (PLANE[i] != AMBUSHTILE)
                continue;
            TILEMAP[MAPXY(x, y)] = 0;
            ACTORAT[MAPXY(x, y)] = 0;
            if (ambush_n < sizeof ambush_a / sizeof ambush_a[0])
                ambush[ambush_n++] = MAPXY(x, y);
            tile = AMBUSHTILE;
            if (PLANE[i + 1] >= AREATILE)
                tile = PLANE[i + 1];
            if (PLANE[i - 64] >= AREATILE)
                tile = PLANE[i - 64];
            if (PLANE[i + 64] >= AREATILE)
                tile = PLANE[i + 64];
            if (PLANE[i - 1] >= AREATILE)
                tile = PLANE[i - 1];
            PLANE[i] = tile;
        }

    /* The area map, in level page 1 at 0x2000: map plane 0 at 0x0000. */
    ZXN_WRITE_MMU0(PLANE0_PAGE);
    ZXN_WRITE_MMU1(LVL_PAGE1);
    memset(AREAMAP, 0xFF, 0x1000);
    memset(PUSHMAP, 0, 0x1000);
    for (y = 0; y < 64; ++y)
        for (x = 0; x < 64; ++x) {
            tile = PLANE_LO[y * 64 + x];
            if (tile >= AREATILE && tile < AREATILE + NUMAREAS)
                AREAMAP[MAPXY(x, y)] = (uint8_t)(tile - AREATILE);
        }
    /* Ambush tiles keep a mark (bit 7) until the actors are spawned. */
    for (i = 0; i < ambush_n; ++i)
        AREAMAP[ambush[i]] |= 0x80;

    /* The player start (WL_GAME.C ScanInfoPlane, 19-22) and the push
       walls (PUSHABLETILE), from plane 1. */
    ZXN_WRITE_MMU0(PLANE1_PAGE);
    gs_secrettotal = 0;
    gs_treasuretotal = 0;
    so = STATICS;
    ns = 0;
    memset(STATICS, 0xFF, MAXSTATS * sizeof(static_t));
    memset(actors, 0, sizeof actors);
    ob = actors;
    actor_count = 0;
    for (y = 0; y < 64; ++y)
        for (x = 0; x < 64; ++x) {
            tile = PLANE_LO[y * 64 + x];
            /* Statics (SpawnStatic). Blocking ones go in actorat after
               the level page 0 is back, from the list. */
            if (tile >= 23 && tile < 23 + 48 && ns < MAXSTATS) {
                st = stat_type[tile - 23];
                so->tilex = x;
                so->tiley = y;
                so->shape = (uint8_t)(tile - 23 + 2);
                so->flags = st >= 2 ? FL_BONUS : 0;
                so->item = st;
                if ((st >= 9 && st <= 12) || st == 18)
                    ++gs_treasuretotal;
                ++so;
                ++ns;
            }
            /* Actors: game_level_start spawns them from temp1. */
            if (tile >= 108 && tile < 228 && actor_count < MAXACTORS) {
                ob->x = ((uint16_t)x << 8) | 0x80;
                ob->y = ((uint16_t)y << 8) | 0x80;
                ob->tilex = x;
                ob->tiley = y;
                ob->areanumber = AREAMAP[MAPXY(x, y)];
                ob->flags = FL_SPAWN;
                if (ob->areanumber & 0x80) {
                    ob->areanumber &= 0x7F;
                    ob->flags |= FL_AMBUSH;
                }
                ob->temp1 = (uint8_t)tile;
                ob->obclass = OB_INERT;
                ++ob;
                ++actor_count;
            }
            if (tile == PUSHABLETILE) {
                PUSHMAP[(uint16_t)x * 8 + (y >> 3)] |= 1 << (y & 7);
                ++gs_secrettotal;
            }
            if (tile >= 19 && tile <= 22) {
                player_x = ((uint16_t)x << 8) | 0x80;
                player_y = ((uint16_t)y << 8) | 0x80;
                t = (uint8_t)(tile - 19);         /* N, E, S, W */
                player_ang = (uint16_t)((ANG_90 - (uint16_t)t * ANG_90) & ANG_MASK);
            }
        }

    for (i = 0; i < ambush_n; ++i)
        AREAMAP[ambush[i]] &= 0x7F;

    /* Blocking statics are solid (level page 0 back at 0x0000). */
    ZXN_WRITE_MMU0(LVL_PAGE0);
    for (i = 0, so = STATICS; i < ns; ++i, ++so)
        if (so->item == ST_BLOCK)
            ACTORAT[MAPXY(so->tilex, so->tiley)] = 1;

    wl_ceiling = wl_gamepal8[ceiling_index[wl_mapon]];
    wl_floor = wl_gamepal8[FLOOR_INDEX];
    lvl_map();
    return 0;
}
