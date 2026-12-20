/* hud: the status bar (WL_AGENT.C DrawFace, DrawHealth, LatchNumber, ...)
 * and the weapon in the player's hand (WL_DRAW.C DrawPlayerWeapon), in code
 * bank BANK_HUD.
 *
 * hud_init reads the pictures of the status bar from VGAGRAPH.WL1 once:
 * each chunk is Huffman coded with VGADICT.WL1 (ID_CA.C CAL_HuffExpand) and
 * holds a picture in four planes, pixel x in plane x & 3 (ID_VH.C). It keeps
 * each one in pages HUD_PAGE on, column by column, so that a column of a
 * picture is a column of 320x256 Layer 2. The chunk numbers are those of
 * the v1.4 shareware VGAGRAPH.WL1, 8 after GFXV_WL1.H's.
 *
 * hud_frame draws the parts of the status bar that gs_hud_dirty names into
 * both Layer 2 buffers with sp_cache_job (cache.md), and shows the weapon:
 * its VSWAP sprite, unpacked, cut into 16 sprite patterns of 16x16 and shown
 * by 16 hardware sprites at 2x scale over the view.
 *
 * Windows: MMU0-1 hold the compressed chunk and then the expanded one; MMU2
 * is the output window (page 10, with the tables, is put back after). The
 * file reads run with the ROM at 0x0000.
 */
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <arch/zxn/esxdos.h>

#include "cache/cache.h"
#include "sound/sound.h"
#include "file/file.h"
#include "sprite/sprite.h"
#include "../wolf.h"

/* Chunks of VGAGRAPH.WL1 v1.4 shareware. */
#define STARTPICS       3
#define STATUSBARPIC    98
#define KNIFEPIC        103
#define NOKEYPIC        107
#define GOLDKEYPIC      108
#define SILVERKEYPIC    109
#define N_BLANKPIC      110
#define N_0PIC          111
#define FACE1APIC       121
#define FACE8APIC       142
#define GOTGATLINGPIC   143
#define TITLEPIC        99
#define NUMCHUNKS       157
#define HUDPICS         (GOTGATLINGPIC - STATUSBARPIC + 1)

#define EXP_PAGE        PLANE0_PAGE     /* the expanded chunk: 2 pages */
#define ZIP_PAGE        PLANE_ZIP_PAGE  /* the compressed chunk: 2 pages */
#define ZIP_PAGE_HI     PLANE_CAR_PAGE  /* ZIP_PAGE + 1 */
#define EXP_PAGE_HI     PLANE1_PAGE     /* EXP_PAGE + 1 */
#define SPR_WEAPON      416             /* SPR_KNIFEREADY */

/* WORKAROUND(z88dk bank-array-integer-range): the plain form is each array
   under its own name; zsdcc takes the high byte of a bank array address as
   (_a)/256, which z80asm warns about. Each is reached through a pointer. */
static uint16_t huff_a[512];            /* VGADICT: 256 nodes of bit0, bit1 */
static uint8_t grstarts_a[NUMCHUNKS * 3 + 3];
static uint32_t pic_off_a[HUDPICS];     /* offset of each picture in the HUD pages */
static uint8_t pic_h_a[HUDPICS];
static uint16_t *huff = huff_a;
static uint8_t *grstarts = grstarts_a;
static uint32_t *pic_off = pic_off_a;
static uint8_t *pic_h = pic_h_a;

static uint16_t pic_width_a[HUDPICS];
static uint16_t *pic_width = pic_width_a;

static sp_cache_job_t job;
static void make_weapons(void);
static uint8_t win_page;                /* page in MMU2 now */
static uint32_t work_done, work_total;  /* bytes expanded of all in the step, for the bar */
static uint8_t win_base;                /* first page of the output */

/* The output window: byte off of the pages from win_base, at 0x4000. */
static uint8_t *out_at(uint32_t off)
{
    uint8_t pg = win_base + (uint8_t)(off >> 13);

    if (pg != win_page) {
        win_page = pg;
        ZXN_NEXTREGA(0x52, pg);
    }
    return wl_tbl + ((uint16_t)off & 0x1FFF);
}

static uint32_t chunk_start(uint8_t c)
{
    const uint8_t *p = grstarts + c * 3;

    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}

/* Reads chunk c and expands it into the pages from EXP_PAGE. Returns its
   expanded length, 0 when it failed: wl_errno has the code of a failed
   read, or 0 for a chunk of a size the game does not expect. */
static uint16_t read_chunk(uint8_t c)
{
    uint32_t start = chunk_start(c), len = chunk_start(c + 1) - start, n;
    const uint8_t *in;
    uint16_t node, v, i;
    uint8_t b, k;

    wl_errno = 0;
    if (len < 4 || len > 16384)
        return 0;
    sys_map();
    wl_errno = sp_file_map_read_page(&fmap_vga, start, ZIP_PAGE, 0, len > 8192 ? 8192 : (uint16_t)len);
    if (wl_errno)
        return 0;
    if (len > 8192)
        wl_errno = sp_file_map_read_page(&fmap_vga, start + 8192, ZIP_PAGE_HI, 0, (uint16_t)(len - 8192));
    if (wl_errno)
        return 0;
    ZXN_WRITE_MMU0(ZIP_PAGE);
    ZXN_WRITE_MMU1(ZIP_PAGE_HI);
    in = wl_lvl;
    memcpy(&n, in, 4);
    in += 4;
    if (n > 16384)
        return 0;

    /* CAL_HuffExpand: bits from bit 0 up, node 254 the head. */
    win_base = EXP_PAGE;
    win_page = 0xFF;
    node = 254;
    i = 0;
    while (i < (uint16_t)n) {
        b = *in++;
        for (k = 0; k < 8 && i < (uint16_t)n; ++k, b >>= 1) {
            v = huff[node * 2 + (b & 1)];
            if (v < 256) {
                *out_at(i++) = (uint8_t)v;
                node = 254;
                if (!(i & 511))
                    ui_progress((uint16_t)((work_done + i) >> 6), (uint16_t)(work_total >> 6));
            } else {
                node = v - 256;
            }
        }
    }
    work_done += n;
    return (uint16_t)n;
}

/* Picture p (chunk STATUSBARPIC + p), from the expanded chunk in MMU0-1,
   into the HUD pages at off, column by column. */
static void store_pic(uint8_t p, uint32_t off)
{
    uint16_t w = pic_width[p], x, plane_size, q;
    uint8_t h = pic_h[p], y;
    const uint8_t *src;
    uint8_t *dst;

    plane_size = (w >> 2) * h;
    ZXN_WRITE_MMU0(EXP_PAGE);
    ZXN_WRITE_MMU1(EXP_PAGE_HI);
    win_base = HUD_PAGE;
    win_page = 0xFF;
    for (x = 0; x < w; ++x) {
        src = wl_lvl + (x & 3) * plane_size + (x >> 2);
        q = w >> 2;
        for (y = 0; y < h; ++y) {
            dst = out_at(off++);
            *dst = *src;
            src += q;
        }
    }
}

/* Reads size bytes of a file. On a failure it sets wl_status and wl_errno:
   the open, the read (esx_f_read returns 0xFFFF), or a short file. */
static uint8_t read_file(const char *name, void *buf, uint16_t size)
{
    uint8_t h = esx_f_open(name, ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    uint16_t n;

    if (h == 0xFF) {
        wl_errno = errno;
        wl_status = WL_ST_ERR_OPEN;
        return 1;
    }
    n = esx_f_read(h, buf, size);
    wl_errno = errno;
    esx_f_close(h);
    if (n == size)
        return 0;
    wl_status = n == 0xFFFF ? WL_ST_ERR_READ : WL_ST_ERR_DATA;
    return 1;
}

void *hud_init(void)
{
    uint8_t h, p, r;
    uint16_t n, i;
    uint32_t off;
    const int16_t *pt;

    ui_step(UI_STEP_VGA);
    sys_map();
    wl_err_file = WL_F_VGADICT;
    if (read_file("VGADICT.WL1", huff, 1024))
        return 0;
    wl_err_file = WL_F_VGAHEAD;
    if (read_file("VGAHEAD.WL1", grstarts, NUMCHUNKS * 3))
        return 0;
    wl_err_file = WL_F_VGAGRAPH;
    h = esx_f_open("VGAGRAPH.WL1", ESX_MODE_R | ESX_MODE_OPEN_EXIST);
    if (h == 0xFF) {
        wl_errno = errno;
        wl_status = WL_ST_ERR_OPEN;
        return 0;
    }
    fmap_vga.progress = ui_map_progress;
    r = sp_file_map_load(&fmap_vga, h, fmap_pages, 1, fmap_maps.first + fmap_maps.n);
    if (r) {
        wl_errno = r;
        wl_status = r == SP_FILE_MAP_FULL ? WL_ST_ERR_DEFRAG : WL_ST_ERR_MAP;
        return 0;
    }

    /* STRUCTPIC: width and height of every picture. */
    ui_step(UI_STEP_GRAPHICS);
    work_done = 0;
    work_total = 1;
    n = read_chunk(0);
    if (!n) {
        wl_status = wl_errno ? WL_ST_ERR_READ : WL_ST_ERR_DATA;
        goto out;
    }
    ZXN_WRITE_MMU2(EXP_PAGE);
    pt = (const int16_t *)wl_tbl + (STATUSBARPIC - STARTPICS) * 2;
    for (p = 0; p < HUDPICS; ++p) {
        pic_width[p] = (uint16_t)pt[p * 2];
        pic_h[p] = (uint8_t)pt[p * 2 + 1];
    }
    ZXN_NEXTREGA(0x52, 10);

    /* The bar of this step: the bytes of the pictures to expand. */
    work_done = 0;
    work_total = 0;
    for (p = 0; p < HUDPICS; ++p)
        if (p == 0 || p >= KNIFEPIC - STATUSBARPIC)
            work_total += (uint32_t)pic_width[p] * pic_h[p];
    off = 0;
    for (p = 0; p < HUDPICS; ++p) {
        if (p > 0 && p < KNIFEPIC - STATUSBARPIC)
            continue;                   /* the full-screen pictures */
        pic_off[p] = off;
        if (!read_chunk(STATUSBARPIC + p)) {
            wl_status = wl_errno ? WL_ST_ERR_READ : WL_ST_ERR_DATA;
            goto out;
        }
        store_pic(p, off);
        off += (uint32_t)pic_width[p] * pic_h[p];
    }
out:
    ZXN_NEXTREGA(0x52, 10);
    lvl_map();

    if (wl_status == WL_ST_OK)
        make_weapons();
    sp_spr_transparency_set(PAL_TRANSPARENT);
    for (i = 0; i < 16; ++i)
        sp_spr_attr5_set(i, 96 + (i & 3) * 32, VIEW_TOP + VIEW_H - 128 + (i >> 2) * 32, i,
                         0, SP_SPR_XSCALE_2X | SP_SPR_YSCALE_2X);
    sp_spr_layers_set(RSLS_SPRITES_VISIBLE | RSLS_LAYER_PRIORITY_SLU);
    return 0;
}

/* Draws picture chunk c at x, y of the status bar in both buffers. */

static void draw_pic(uint8_t c, uint16_t x, uint8_t y)
{
    uint8_t p = c - STATUSBARPIC, h = pic_h[p], rows;
    uint16_t w = pic_width[p];

    rows = 255 / h;
    job.src = 0x40000UL + (uint32_t)HUD_PAGE * 0x2000UL + pic_off[p];
    job.len = h;
    job.src_stride = h;
    job.dst_stride = 256;
    job.rows = rows;
    job.count = w / rows;
    job.last = w % rows;
    job.src_step = (uint16_t)rows * h;
    job.dst_step = (uint16_t)rows * 256;
    job.flags = 0;
    job.dst = 0x40000UL + (uint32_t)L2_BANK0 * 0x4000UL + (uint32_t)x * 256 + STATUS_TOP + y;
    sp_cache_job(&job);
    job.dst += (uint32_t)(L2_BANK1 - L2_BANK0) * 0x4000UL;
    sp_cache_job(&job);
}

/* LatchNumber: width digits right-aligned at x (in 8-pixel units), blank
   in front. */
static void latch_number(uint8_t x, uint8_t width, uint32_t num)
{
    uint8_t d[8], n = 0;

    do {
        d[n++] = (uint8_t)(num % 10);
        num /= 10;
    } while (num && n < 8);
    while (width > n) {
        draw_pic(N_BLANKPIC, (uint16_t)x * 8, 16);
        ++x;
        --width;
    }
    while (width--) {
        draw_pic(N_0PIC + d[--n], (uint16_t)x * 8, 16);
        ++x;
    }
}

/* The title picture (TITLEPIC, 320x200), into the shown
   Layer 2 buffer at rows VIEW_TOP to VIEW_TOP + 199. The compressed chunk
   goes to pages TITLE_ZIP on and is read through MMU0 a page at a time;
   the expanded planes go to pages TITLE_EXP on through MMU2. Then one
   sp_cache_job a plane turns the planes into columns: plane p holds
   columns p, p + 4, ..., each column 200 bytes 80 apart. */
#define TITLE_ZIP       64
#define TITLE_EXP       56

void *hud_title(void)
{
    uint32_t start = chunk_start(TITLEPIC), len = chunk_start(TITLEPIC + 1) - start, pos;
    uint16_t node, v, i, n, inofs;
    uint8_t b, k, inpage, p;
    const uint8_t *in;

    ui_step(UI_STEP_TITLE);
    sys_map();
    for (pos = 0, p = 0; pos < len; pos += 8192, ++p) {
        ui_progress(p, 6 + 64);
        wl_errno = sp_file_map_read_page(&fmap_vga, start + pos, TITLE_ZIP + p, 0,
                                         len - pos > 8192 ? 8192 : (uint16_t)(len - pos));
        if (wl_errno) {
            wl_status = WL_ST_ERR_READ;
            goto out;
        }
    }
    inpage = TITLE_ZIP;
    ZXN_NEXTREGA(0x50, inpage);
    in = wl_lvl + 4;                    /* after the expanded length */
    inofs = 4;
    n = 64000;
    win_base = TITLE_EXP;
    win_page = 0xFF;
    node = 254;
    i = 0;
    while (i < n) {
        b = *in++;
        if (++inofs == 8192) {
            inofs = 0;
            ZXN_NEXTREGA(0x50, ++inpage);
            in = wl_lvl;
        }
        for (k = 0; k < 8 && i < n; ++k, b >>= 1) {
            v = huff[node * 2 + (b & 1)];
            if (v < 256) {
                *out_at(i++) = (uint8_t)v;
                node = 254;
                if (!(i & 1023))
                    ui_progress(6 + (i >> 10), 6 + 64);
            } else {
                node = v - 256;
            }
        }
    }
    ZXN_NEXTREGA(0x52, 10);
    sp_snd_pause();
    for (p = 0; p < 4; ++p) {
        job.src = 0x40000UL + (uint32_t)TITLE_EXP * 0x2000UL + (uint32_t)p * 16000;
        job.dst = 0x40000UL + (uint32_t)(ZXN_READ_REG(0x12) & 0x7F) * 0x4000UL +
                  (uint32_t)p * 256 + VIEW_TOP;
        job.len = 1;
        job.src_stride = 80;
        job.dst_stride = 1;
        job.rows = 200;
        job.count = 80;
        job.last = 0;
        job.src_step = 1;
        job.dst_step = 4 * 256;
        job.flags = 0;
        sp_cache_job(&job);
    }
    sp_snd_resume();
out:
    ZXN_NEXTREGA(0x52, 10);
    lvl_map();
    return 0;
}

static uint8_t shown_weapon = 0xFF;

/* The 16 weapon sprites stay off until their patterns are loaded, on the
   first frame of play: hud_init sets them up hidden, and empty patterns
   would show as a black square over the title. */
static void weapon_visible(void)
{
    uint8_t i;

    for (i = 0; i < 16; ++i)
        sp_spr_attr5_set(i, 96 + (i & 3) * 32, VIEW_TOP + VIEW_H - 128 + (i >> 2) * 32, i,
                         SP_SPR_VISIBLE, SP_SPR_XSCALE_2X | SP_SPR_YSCALE_2X);
}

/* The weapon frames: each of the 20 sprites (4 weapons, 5 frames) is
   unpacked from VSWAP into WEAPON_PAGE at 0x4000 once, at start-up, and
   cut into 16 patterns of 16x16, row by row, kept in pages WPN_PAGE on,
   4K a frame (made in MMU7, the half of this bank that holds no code).
   A change of frame in play then uploads those 4K. */
#define WPN_PAGE        70
#define WPN_FRAMES      20

static void make_weapon(uint8_t w)
{
    uint16_t pos, left, right, x, end;
    const uint8_t *shp;
    const uint16_t *dofs, *cmd;
    uint8_t *img, *out, y0, y1, r, c, yy, xx;
    int16_t so;

    pos = wl_chunk512[wl_spr_start + SPR_WEAPON + w];
    ZXN_WRITE_MMU0(VSWAP_PAGE + (pos >> 4));
    ZXN_WRITE_MMU1(VSWAP_PAGE + (pos >> 4) + 1);
    ZXN_WRITE_MMU2(WEAPON_PAGE);
    ZXN_WRITE_MMU7(WPN_PAGE + (w >> 1));
    img = wl_tbl;
    memset(img, PAL_TRANSPARENT, 4096);
    shp = wl_lvl + ((pos & 15) << 9);
    left = shp[0] | (shp[1] << 8);
    right = shp[2] | (shp[3] << 8);
    dofs = (const uint16_t *)(shp + 4);
    for (x = left; x <= right && x < 64; ++x) {
        cmd = (const uint16_t *)(shp + dofs[x - left]);
        while ((end = cmd[0]) != 0) {
            so = (int16_t)cmd[1];
            y0 = (uint8_t)(cmd[2] >> 1);
            y1 = (uint8_t)(end >> 1);
            if (y1 > y0 && y1 <= 64)
                memcpy(img + (x << 6) + y0, shp + so + y0, y1 - y0);
            cmd += 3;
        }
    }
    out = (uint8_t *)0xE000 + ((uint16_t)(w & 1) << 12);
    for (r = 0; r < 4; ++r)
        for (c = 0; c < 4; ++c)
            for (yy = 0; yy < 16; ++yy)
                for (xx = 0; xx < 16; ++xx)
                    *out++ = img[((uint16_t)(c * 16 + xx) << 6) + r * 16 + yy];
}

static void make_weapons(void)
{
    uint8_t w, old7 = ZXN_READ_REG(0x57);

    for (w = 0; w < WPN_FRAMES; ++w) {
        ui_progress(w, WPN_FRAMES);
        make_weapon(w);
    }
    ZXN_NEXTREGA(0x57, old7);
    ZXN_NEXTREGA(0x52, 10);
    lvl_map();
}

/* Uploads weapon frame w's 16 patterns, from its page mapped at 0x4000. */
static void show_weapon(uint8_t w)
{
    ZXN_NEXTREGA(0x52, WPN_PAGE + (w >> 1));
    sp_spr_8bpp_pattern_upload(0, 16, wl_tbl + ((uint16_t)(w & 1) << 12));
    ZXN_NEXTREGA(0x52, 10);
}

void *hud_frame(void)
{
    uint8_t d = gs_hud_dirty, w, f;

    gs_hud_dirty = 0;
    if (d)
        sp_snd_pause();                 /* the blits use the zxnDMA */
    if (d == HUD_ALL)
        draw_pic(STATUSBARPIC, 0, 0);
    if (d & HUD_FLOOR)
        latch_number(2, 2, wl_mapon + 1);
    if (d & HUD_SCORE)
        latch_number(6, 6, gs_score);
    if (d & HUD_LIVES)
        latch_number(14, 1, gs_lives);
    if (d & HUD_HEALTH)
        latch_number(21, 3, (uint32_t)gs_health);
    if (d & HUD_AMMO)
        latch_number(27, 2, gs_ammo);
    if (d & HUD_KEYS) {
        draw_pic((gs_keys & 1) ? GOLDKEYPIC : NOKEYPIC, 240, 4);
        draw_pic((gs_keys & 2) ? SILVERKEYPIC : NOKEYPIC, 240, 20);
    }
    if (d & HUD_WEAPON)
        draw_pic(KNIFEPIC + gs_weapon, 256, 8);
    if (d & HUD_FACE) {
        if (gs_health <= 0)
            f = FACE8APIC;
        else
            f = FACE1APIC + 3 * ((100 - gs_health) / 16) + gs_face;
        draw_pic(f, 136, 4);
    }
    sp_snd_resume();

    w = gs_weapon * 5 + gs_weaponframe;
    if (w != shown_weapon) {
        show_weapon(w);
        if (shown_weapon == 0xFF)
            weapon_visible();
        shown_weapon = w;
    }
    return 0;
}
