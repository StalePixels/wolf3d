/* wolf3d: Wolfenstein 3D for the ZX Spectrum Next.
 *
 * Start-up: 28 MHz, the frame interrupt (frame.c), Layer 2 in 320x256 mode
 * with two buffers, the ULA off, the copper for the ceiling and floor
 * colours. Then the load bank reads the game data (load_init), converts
 * the title music, and reads the level (load_level) and converts its
 * music, and the main loop draws a frame in the hidden buffer and shows
 * it.
 */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "layer2/layer2.h"
#include "copper/copper.h"
#include "irq/irq.h"
#include "mem/mem.h"
#include "sound/sound.h"
#include "input/input.h"
#include <input.h>
#include "frame.h"
#include "wolf.h"

/* The line where the buffers swap: below the status bar. */
#define FLIP_LINE 232

static uint16_t copper[8];

void sys_map(void)
{
    ZXN_WRITE_MMU0(0xFF);
    ZXN_WRITE_MMU1(0xFF);
}

void lvl_map(void)
{
    ZXN_WRITE_MMU0(LVL_PAGE0);
    ZXN_WRITE_MMU1(LVL_PAGE1);
}

/* The copper sets the fallback colour (NextReg 0x4A), which shows where
   Layer 2 is transparent: the ceiling on the top half of the view, the
   floor on the bottom half, black elsewhere. NextReg 0x64 is 32, so a
   copper line is a Layer 2 row. */
static void copper_set(void)
{
    copper[0] = SP_COPPER_WAIT(VIEW_TOP - 1, 40);
    copper[1] = SP_COPPER_MOVE(0x4A, wl_ceiling);
    copper[2] = SP_COPPER_WAIT(VIEW_TOP + VIEW_H / 2 - 1, 40);
    copper[3] = SP_COPPER_MOVE(0x4A, wl_floor);
    copper[4] = SP_COPPER_WAIT(VIEW_TOP + VIEW_H - 1, 40);
    copper[5] = SP_COPPER_MOVE(0x4A, 0);
    copper[6] = SP_COPPER_HALT;
    sp_copper_mode(SP_COPPER_STOP);
    sp_copper_load(0, copper, 7);
    sp_copper_mode(SP_COPPER_FRAME);
}

/* Wolf's game time is in 70 Hz tics; the frame interrupt counts 50 Hz
   frames (frame.c). At most MAXTICS (10) a frame, at least 1. */
static uint16_t last_frame;
static uint8_t tic_rest;

static void calc_tics(void)
{
    uint16_t now = frame_count;
    uint16_t d = now - last_frame;
    uint8_t t;

    last_frame = now;
    if (d > 7)
        d = 7;
    tic_rest += (uint8_t)d * 7;
    t = tic_rest / 5;
    tic_rest -= t * 5;
    wl_tics = t ? t : 1;
}

/* The level after wl_mapon (WL_GAME.C GameLoop): the secret level 10 after
   the alternative elevator, back to level 2 after level 10, and level 1
   again after the boss. */
static void next_level(void)
{
    if (wl_playstate == EX_DIED)
        sp_far16(game_died, SP_BANK16(BANK_GAME));
    else if (wl_playstate == EX_SECRET)
        wl_mapon = 9;
    else if (wl_mapon == 9)
        wl_mapon = 1;
    else if (wl_mapon == 8)
        wl_mapon = 0;
    else
        ++wl_mapon;
}

/* WL_PLAY.C songs[], episode 1: the music of each level. */
static const uint8_t level_song[10] = {
    MUS_GETTHEM, MUS_SEARCHN, MUS_POW, MUS_SUSPENSE,
    MUS_GETTHEM, MUS_SEARCHN, MUS_POW, MUS_SUSPENSE,
    MUS_WARMARCH,                       /* the boss level */
    MUS_CORNER,                         /* the secret level */
};

/* Converts song the first time it is wanted (load/song.c). During play
   the loading screen shows the conversion; at start-up it is already up. */
static void music_ready(uint8_t song, uint8_t screen)
{
    mus_stop();
    if (!mus_ok || mus_cache[song])
        return;
    if (screen) {
        sp_copper_mode(SP_COPPER_STOP);
        ui_show();
    }
    mus_req = song;
    sp_far16(load_song, SP_BANK16(BANK_LOAD));
    if (screen)
        ui_hide();
}

/* A load failed: the message on the loading screen (ui.c). */
static void error_screen(void)
{
    sp_copper_mode(SP_COPPER_STOP);
    sp_snd_stop();
    mus_stop();
    sys_map();
    ZXN_WRITE_MMU2(10);
    sp_l2_hide();
    ui_error();
}

/* The title picture until a key, or the fire button. */
static void title(void)
{
    uint8_t joy;

    sp_far16(hud_title, SP_BANK16(BANK_HUD));
    if (wl_status != WL_ST_OK)
        return;
    ui_hide();
    mus_start(MUS_NAZI_NOR);
    in_wait_nokey();
    for (;;) {
        joy = SP_JOY_MODE_1(ZXN_READ_REG(0x05));
        if (in_inkey() ||
            ((joy == SP_JOY_KEMPSTON1 || joy == SP_JOY_MD1) && (sp_joy1_read() & SP_JOY_FIRE1)))
            break;
    }
    sp_l2_320_clear(PAL_TRANSPARENT);
}

/* The game: each level, then each frame of it. */
static void play(void)
{
    wl_mapon = 0;
    sp_far16(game_new, SP_BANK16(BANK_GAME));
    for (;;) {
        mus_stop();                     /* silent while the level loads */
        sp_far16(load_level, SP_BANK16(BANK_LOAD));
        if (wl_status != WL_ST_OK)
            return;
        music_ready(level_song[wl_mapon], 1);
        sp_far16(game_level_start, SP_BANK16(BANK_GAME));
        copper_set();
        sp_far16(render_forget, SP_BANK16(BANK_RENDER));
        lvl_map();
        mus_start(level_song[wl_mapon]);
        last_frame = frame_count;
        while (wl_playstate == EX_STILLPLAYING) {
            calc_tics();
            sp_far16(game_tick, SP_BANK16(BANK_GAME));
            if (wl_snd_req != 0xFF) {
                snd_play(wl_snd_req);
                wl_snd_req = 0xFF;
            }
            sp_far16(render_frame, SP_BANK16(BANK_RENDER));
            sp_far16(hud_frame, SP_BANK16(BANK_HUD));
            sp_scanline_wait(FLIP_LINE);
            sp_l2_flip();
            wl_shadow ^= 1;
        }
        next_level();
    }
}

int main(void)
{
    uint8_t pages;

    wl_status = WL_ST_OK;

    /* The NEX loader starts the NEX on a Next with less RAM than its header
       asks for, so the RAM is checked before any page of the plan is used. */
    pages = sp_page_total();
    if (pages == 0xFF || pages < WL_RAM_PAGES) {
        wl_status = WL_ST_ERR_RAM;
        ui_init();
        ui_error();
        for (;;) {
        }
    }

    ZXN_WRITE_REG(REG_TURBO_MODE, 3);
    frame_init();

    ZXN_WRITE_REG(0x4A, 0);
    ZXN_WRITE_REG(0x64, 32);
    sp_l2_mode_set(SP_L2_MODE_320, 0);
    sp_l2_320_clip_set(0, 319, 0, 255);
    sp_l2_bank_set(L2_BANK1);
    sp_l2_320_clear(PAL_TRANSPARENT);
    sp_l2_bank_set(L2_BANK0);
    sp_l2_320_clear(PAL_TRANSPARENT);
    sp_l2_shadow_bank_set(L2_BANK1);
    sp_l2_show();
    ui_init();
    ui_show();                          /* the loading screen, Layer 2 off */

    sp_far16(load_init, SP_BANK16(BANK_LOAD));
    if (wl_status == WL_ST_OK) {
        sp_far16(hud_init, SP_BANK16(BANK_HUD));
        snd_init();
        sp_far16(load_audio, SP_BANK16(BANK_LOAD));
        music_ready(MUS_NAZI_NOR, 0);
        sys_map();
    }
    if (wl_status == WL_ST_OK)
        title();
    if (wl_status == WL_ST_OK)
        play();
    error_screen();
    for (;;) {
    }
}
