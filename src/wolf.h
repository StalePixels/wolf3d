/* wolf.h: the memory plan, the shared state and the calls between main
 * memory and the code banks.
 *
 * Physical 8K pages (the NEX owns all RAM, mem.md "RAM in a NEX"; the
 * pages above bank 47 need --nex-2mb on the link line):
 *   16-25    Layer 2 buffer 0 (16K banks 8-12)
 *   26-35    Layer 2 buffer 1 (16K banks 13-17)
 *   36-47    code banks 18-23 (banks.mk)
 *   48-52    the status bar pictures (hud.c)
 *   53-55    a song's IMF data while it is converted (load/song.c)
 *   70-79    the weapon frames as sprite patterns, 4K each (hud.c)
 *   80-95    the converted songs, as AY register changes (load/song.c)
 *   56-63    the title picture, expanded, at start-up (hud.c)
 *   64-69    the title picture, compressed, at start-up (hud.c)
 *   96-186   VSWAP.WL1, the whole file, byte for byte
 *   188-189  the level: LVL_PAGE0 at 0x0000, LVL_PAGE1 at 0x2000
 *   190      the file maps of every file (one map page, file.md)
 *   191-194  map loading: compressed plane, Carmack output, plane 0, plane 1;
 *            plane 1 stays for the patrol arrows
 *   195      the weapon sprite, unpacked (hud.c)
 *   196-223  the sprite cache: 56 sprites of 64x64, two to a page
 *
 * CPU addresses:
 *   0x0000-0x3FFF  MMU0-1: the level pages while the game runs and the
 *                  rays are cast; texture or sprite pages while columns are
 *                  drawn, with Layer 2 writes mapped over them through port
 *                  0x123B. The ROM (0xFF) only around file calls.
 *   0x4000-0x5AFF  tables made at start-up (TBL_*), where the ULA screen was
 *   0x6000-0x7FFF  variables (zpragma.inc: CRT_ORG_BSS)
 *   0x8000-0xBFE0  main memory code and the stack
 *   0xC000-0xFFFF  the code bank of the call (sp_far16)
 */
#ifndef WOLF_H
#define WOLF_H

#include <stdint.h>

#include "file/file.h"

/* Pages and banks. */
#define L2_BANK0        8
#define L2_BANK1        13
#define VSWAP_PAGE      96
#define VSWAP_PAGES     91
#define LVL_PAGE0       188
#define LVL_PAGE1       189
#define FMAP_PAGE       190
#define PLANE_ZIP_PAGE  191
#define PLANE_CAR_PAGE  192
#define PLANE0_PAGE     193
#define PLANE1_PAGE     194
#define WEAPON_PAGE     195
#define HUD_PAGE        48
#define SPRC_PAGE       196
#define SPRC_SLOTS      56
#define MUS_SRC_PAGE    53
#define MUS_SRC_PAGES   3
#define MUS_PAGE        80
#define MUS_PAGES       16
#define MUS_SONG_PAGES  4       /* one song's stream: 32K at most */
#define WL_RAM_PAGES    (SPRC_PAGE + SPRC_SLOTS / 2)    /* the pages the plan uses: 0-223 */

/* Code banks (banks.mk). */
#define BANK_LOAD       18
#define BANK_RENDER     19
#define BANK_GAME       20
#define BANK_HUD        21

/* The level pages at 0x0000 (tilemap and actorat use Wolf's [x][y] order:
   byte x * 64 + y). */
extern uint8_t wl_lvl[];        /* 0x0000, fixed.asm */
extern uint8_t wl_tbl[];        /* 0x4000, fixed.asm */
#define TILEMAP         (wl_lvl)
#define ACTORAT         (wl_lvl + 0x1000)
#define AREAMAP         (wl_lvl + 0x2000)       /* area number, or 0xFF */
#define PUSHMAP         (wl_lvl + 0x3000)       /* bit per tile: push wall */
#define AREACONNECT     (wl_lvl + 0x3200)       /* [NUMAREAS][NUMAREAS] */
#define AREABYPLAYER    (wl_lvl + 0x3780)       /* [NUMAREAS] */
#define STATICS         ((static_t *)(wl_lvl + 0x3800))  /* [MAXSTATS] */
#define MAPXY(x, y)     (((uint16_t)(x) << 6) | (uint8_t)(y))

/* Tables at 0x4000, made by the load bank at start-up. */
#define TBL_RECIP       ((uint16_t *)(wl_tbl + 0x0000))  /* 1280: 8.8 delta distance for |ray| >> 4 */
#define TBL_RECIP_N     1280
#define TBL_HNEAR       ((uint16_t *)(wl_tbl + 0x0A00))  /* 256: height for d < 1.0 */
#define TBL_HMID        ((uint8_t *)(wl_tbl + 0x0C00))  /* 1024: height for (d - 256) >> 2 */
#define TBL_HFAR        ((uint8_t *)(wl_tbl + 0x1000))  /* 256: height for d >> 6, d >= 4352 */
#define TBL_STEP        ((uint16_t *)(wl_tbl + 0x1100))  /* 384: 8.8 texels a pixel, for h / 2 */
#define TBL_STEP_N      384
#define TBL_SIN         ((int16_t *)(wl_tbl + 0x1400))  /* 257: sine 0-90 degrees, 1.14 */
#define TBL_END         0x1602  /* bytes from wl_tbl */

/* Tile and map values from WL_DEF.H. */
#define AREATILE        107
#define NUMAREAS        37
#define AMBUSHTILE      106
#define ELEVATORTILE    21
#define PUSHABLETILE    98
#define DOORWALL        98      /* VSWAP chunk: PMSpriteStart - 8 */

/* Screen. Layer 2 is 320x256; the view is 320x160 and the status bar
   320x40 under it, the two together centred. A ray is two columns wide. */
#define VIEW_TOP        28
#define VIEW_H          160
#define VIEW_W          320
#define RAYS            160
#define STATUS_TOP      (VIEW_TOP + VIEW_H)
#define PAL_TRANSPARENT 0xFF    /* palette index whose colour is 0xE3 */

/* Angles: 1024 steps a turn, 0 faces +x (east), 256 faces -y (north). */
#define ANG_90          256
#define ANG_180         512
#define ANG_MASK        1023

/* Directions (WL_DEF.H dirtype). */
#define DI_EAST         0
#define DI_NORTHEAST    1
#define DI_NORTH        2
#define DI_NORTHWEST    3
#define DI_WEST         4
#define DI_SOUTHWEST    5
#define DI_SOUTH        6
#define DI_SOUTHEAST    7
#define DI_NODIR        8

/* How a level ends (WL_DEF.H exit_t). */
#define EX_STILLPLAYING 0
#define EX_COMPLETED    1
#define EX_SECRET       2
#define EX_DIED         3

/* Doors (WL_ACT1.C). */
#define MAXDOORS        64
#define DR_OPEN         0
#define DR_CLOSED       1
#define DR_OPENING      2
#define DR_CLOSING      3
typedef struct {
    uint8_t tilex, tiley;
    uint8_t vertical;
    uint8_t lock;               /* 0 normal, 1-4 keys, 5 elevator */
    uint8_t action;
    uint8_t pos;                /* 0 closed to 255 open */
    uint16_t ticcount;
} door_t;

/* Static objects (WL_ACT1.C statobj_t), in level page 1. shape 0xFF: a
   free entry. */
#define MAXSTATS        400
#define FL_BONUS        0x02    /* WL_DEF.H */
typedef struct {
    uint8_t tilex, tiley;
    uint8_t shape;              /* VSWAP sprite number */
    uint8_t flags;
    uint8_t item;               /* bonus type (WL_DEF.H stat_t) */
} static_t;

/* Actors (WL_DEF.H objtype). Positions are 8.8 tiles. state is an index
   into the game bank's state table; shape and rotate are copied from the
   state for the renderer. obclass 0: a free entry. */
#define MAXACTORS       112
#define FL_SHOOTABLE    0x01
#define FL_ATTACKMODE   0x04
#define FL_FIRSTATTACK  0x08
#define FL_AMBUSH       0x10
#define FL_NONMARK      0x20
#define FL_VISABLE      0x40    /* drawn in the last frame */
#define FL_SPAWN        0x80    /* load_level: temp1 holds the plane 1 code */
#define OB_NOTHING      0
#define OB_INERT        2
#define OB_GUARD        3
#define OB_SS           5
#define OB_DOG          6
#define OB_BOSS         7
typedef struct {
    uint16_t x, y;
    uint8_t tilex, tiley;
    uint8_t areanumber;
    uint8_t obclass;
    uint8_t state;
    uint8_t flags;
    int16_t ticcount;
    uint8_t dir;                /* DI_* */
    uint8_t active;
    int16_t hitpoints;
    uint16_t speed;             /* 8.8 tiles a tic */
    int16_t distance;           /* 8.8 tiles to the next tile centre, or -(door + 1) */
    uint8_t temp1;
    uint8_t temp2;
    uint16_t shape;             /* VSWAP sprite number */
    uint8_t rotate;             /* 0, 1 (8 views) or 2 (pain: 2 views) */
    uint8_t pad;
    int16_t viewx;              /* screen x of the centre, set by the renderer */
    uint16_t transx;            /* depth, 8.8, set by the renderer */
} actor_t;

/* What a ray sees: wall height before clipping to the view, the VSWAP
   chunk of its texture and the texture column. h = 0: nothing drawn. */
typedef union {
    struct {
        uint16_t h;
        uint8_t tex;
        uint8_t tc;
    } s;
    uint32_t all;
} col_t;

/* state.c: everything that main memory and the banks share. */
extern volatile uint8_t wl_status;      /* WL_ST_* */
extern uint8_t wl_err_file;             /* WL_F_*: the file of an error */
extern uint8_t wl_errno;
extern uint16_t wl_chunk512[663];       /* VSWAP chunk offsets / 512 */
extern uint16_t wl_spr_start, wl_snd_start;
extern uint8_t wl_mapon;                /* 0-9 */
extern uint16_t wl_rlew_tag;
extern uint32_t wl_map_offs[10];
extern uint8_t wl_ceiling;              /* RRRGGGBB */
extern uint8_t wl_floor;

extern uint16_t player_x, player_y;     /* 8.8 tiles */
extern uint16_t player_ang;

extern door_t doors[MAXDOORS];
extern uint8_t door_count;

extern uint16_t pwall_state;            /* 0: no push wall moving */
extern uint8_t pwall_x, pwall_y, pwall_dir, pwall_pos;

extern uint8_t gs_keys;                 /* bit 0 gold, bit 1 silver */
extern uint16_t gs_secretcount, gs_secrettotal;
extern uint8_t wl_playstate;            /* EX_* */
extern uint8_t wl_tics;                 /* 70 Hz tics of this frame */

extern actor_t actors[MAXACTORS];
extern uint8_t actor_count;             /* entries used */
extern uint16_t gs_killcount, gs_killtotal;
extern uint16_t gs_treasurecount, gs_treasuretotal;
extern uint8_t gs_difficulty;           /* 0-3; 2 is "Bring 'em on!" */
extern int16_t gs_health;
extern uint8_t gs_ammo, gs_lives;
extern uint32_t gs_score, gs_nextextra;
extern uint8_t gs_weapon, gs_bestweapon, gs_chosenweapon;
extern uint8_t gs_weaponframe;          /* 0 ready, 1-4 firing */
extern uint8_t gs_hud_dirty;            /* HUD_* bits: what the status bar redraws */
extern uint8_t gs_face;                 /* face frame 0-2 */
extern uint8_t wl_snd_req;              /* SND_* to play, 0xFF none */

#define WP_KNIFE        0
#define WP_PISTOL       1
#define WP_MACHINEGUN   2
#define WP_CHAINGUN     3

#define HUD_ALL         0xFF
#define HUD_HEALTH      0x01
#define HUD_AMMO        0x02
#define HUD_SCORE       0x04
#define HUD_LIVES       0x08
#define HUD_KEYS        0x10
#define HUD_WEAPON      0x20
#define HUD_FACE        0x40
#define HUD_FLOOR       0x80

/* Sounds: AUDIOWL1.H soundnames. */
#define SND_HITWALL     0
#define SND_NOWAY       6
#define SND_PLAYERDEATH 9
#define SND_DOGDEATH    10
#define SND_ATKGATLING  11
#define SND_GETKEY      12
#define SND_TAKEDAMAGE  16
#define SND_OPENDOOR    18
#define SND_CLOSEDOOR   19
#define SND_DONOTHING   20
#define SND_HALT        21
#define SND_DEATHSCREAM2 22
#define SND_ATKKNIFE    23
#define SND_ATKPISTOL   24
#define SND_DEATHSCREAM3 25
#define SND_ATKMACHINEGUN 26
#define SND_DEATHSCREAM1 29
#define SND_GETMACHINE  30
#define SND_GETAMMO     31
#define SND_HEALTH1     33
#define SND_HEALTH2     34
#define SND_BONUS1      35
#define SND_BONUS2      36
#define SND_BONUS3      37
#define SND_GETGATLING  38
#define SND_LEVELDONE   40
#define SND_DOGBARK     41
#define SND_BONUS1UP    44
#define SND_BONUS4      45
#define SND_PUSHWALL    46
#define SND_SCHUTZAD    51
#define SND_GUTENTAG    55
#define SND_LEBEN       56
#define SND_MUTTI       57
#define SND_NAZIFIRE    58
#define SND_BOSSFIRE    59
#define SND_SSFIRE      60
#define SND_SLURPIE     61
#define SND_DOGATTACK   68

extern uint8_t wl_shadow;               /* buffer being drawn: 0 or 1 */

extern const uint8_t fmap_pages[1];
extern sp_file_map_t fmap_vswap;
extern sp_file_map_t fmap_maps;
extern sp_file_map_t fmap_vga;
extern sp_file_map_t fmap_audio;

/* The data files, for wl_err_file (main.c error_screen names them). */
#define WL_F_VSWAP      0
#define WL_F_MAPHEAD    1
#define WL_F_GAMEMAPS   2
#define WL_F_VGADICT    3
#define WL_F_VGAHEAD    4
#define WL_F_VGAGRAPH   5

#define WL_ST_OK        0
#define WL_ST_ERR_OPEN  0x81
#define WL_ST_ERR_MAP   0x82
#define WL_ST_ERR_READ  0x83
#define WL_ST_ERR_DEFRAG 0x84
#define WL_ST_ERR_LEVEL 0x85    /* a map of GAMEMAPS.WL1 is not 64x64 */
#define WL_ST_ERR_DATA  0x86    /* a file is shorter or other than the game expects */
#define WL_ST_ERR_RAM   0x87    /* the Next has fewer than WL_RAM_PAGES pages */

/* main.c: file calls need the ROM at 0x0000 and bank 5's lower page at
   0x4000 holds tables, not system variables, so they go through these. */
void sys_map(void);             /* ROM in MMU0-1 */
void lvl_map(void);             /* the level pages in MMU0-1 */

/* ui.c: the loading and error screen on the ULA (shadow screen, bank 7). */
#define UI_STEP_VSWAP     0
#define UI_STEP_MAPS      1
#define UI_STEP_TABLES    2
#define UI_STEP_VGA       3
#define UI_STEP_GRAPHICS  4
#define UI_STEP_TITLE     5
#define UI_STEP_MUSIC     6
void ui_init(void);             /* copies the ROM font; the ROM in MMU0 */
void ui_show(void);
void ui_hide(void);             /* Layer 2 back */
void ui_step(uint8_t step);
void ui_progress(uint16_t done, uint16_t total);
void ui_map_progress(uint32_t done, uint32_t total);
void ui_error(void);

/* snd.c: digitized sounds by the framework's sample player (sound/sound.h).
   A caller that programs the zxnDMA itself calls sp_snd_pause before and
   sp_snd_resume after. */
void snd_init(void);            /* after load_init; uses MMU0-1 */
void snd_play(uint8_t snd);     /* SND_* */

/* Music (AUDIOWL1.H musicnames of v1.4: WARMARCH_MUS is 2). */
#define LASTMUSIC       27
#define MUS_CORNER      0
#define MUS_WARMARCH    2
#define MUS_GETTHEM     3
#define MUS_NAZI_NOR    7       /* WL_MENU.H INTROSONG: the title */
#define MUS_POW         9
#define MUS_SEARCHN     11
#define MUS_SUSPENSE    12
#define MUS_NONE        0xFF    /* mus_cache: the song cannot play */

/* mus.c: the music player, called by the frame interrupt. */
extern uint8_t mus_ok;          /* 1: AUDIOHED.WL1 and AUDIOT.WL1 are there */
extern uint8_t mus_req;         /* the song for load_song */
extern uint8_t mus_cache[LASTMUSIC];    /* first page of each converted song, 0 none */
void mus_frame(void);
void mus_start(uint8_t song);   /* from its start, when it is converted */
void mus_stop(void);

/* load bank (load.c, song.c), called with sp_far16. */
void *load_init(void);          /* VSWAP, MAPHEAD, tables; wl_status on error */
void *load_level(void);         /* map wl_mapon into the level pages */
void *load_audio(void);         /* AUDIOHED.WL1, the map of AUDIOT.WL1; after hud_init */
void *load_song(void);          /* convert song mus_req; uses MMU0-1, puts them back */

/* game bank (game.c), called with sp_far16. */
void *game_new(void);           /* a new game: score, lives, weapons */
void *game_died(void);          /* after EX_DIED: a life less, or a new game */
void *game_level_start(void);   /* after load_level */
void *game_tick(void);          /* one frame of wl_tics */

/* hud bank (hud.c), called with sp_far16. */
void *hud_init(void);           /* the status bar pictures from VGAGRAPH.WL1 */
void *hud_frame(void);          /* the status bar parts in gs_hud_dirty, the weapon */
void *hud_title(void);          /* the title picture on the shown buffer */

/* render bank (render.c), called with sp_far16. */
void *render_init(void);
void *render_frame(void);
void *render_forget(void);      /* both buffers drawn again in full */

#endif
