/* game: the game's frame (WL_PLAY.C PlayLoop) and the areas that doors
 * connect (WL_ACT1.C ConnectAreas, RecursiveConnect), in code bank
 * BANK_GAME.
 */
#include <stdint.h>
#include <string.h>

#include "../wolf.h"
#include "game.h"

/* Marks every area that open doors join to area a. */
static void recursive_connect(uint8_t a)
{
    uint8_t i;

    for (i = 0; i < NUMAREAS; ++i)
        if (AREACONNECT[a * NUMAREAS + i] && !AREABYPLAYER[i]) {
            AREABYPLAYER[i] = 1;
            recursive_connect(i);
        }
}

static uint8_t player_area;

static void connect_player(void)
{
    uint8_t a = AREAMAP[MAPXY(player_x >> 8, player_y >> 8)];

    player_area = a;
    memset(AREABYPLAYER, 0, NUMAREAS);
    if (a >= NUMAREAS)
        return;
    AREABYPLAYER[a] = 1;
    recursive_connect(a);
}

/* A door opens (open = 1) or closes: the areas on its two sides. */
void door_connect(uint8_t d, uint8_t open)
{
    uint8_t a1, a2, x = doors[d].tilex, y = doors[d].tiley;

    if (doors[d].vertical) {
        a1 = AREAMAP[MAPXY(x + 1, y)];
        a2 = AREAMAP[MAPXY(x - 1, y)];
    } else {
        a1 = AREAMAP[MAPXY(x, y + 1)];
        a2 = AREAMAP[MAPXY(x, y - 1)];
    }
    if (a1 >= NUMAREAS || a2 >= NUMAREAS)
        return;
    if (open) {
        ++AREACONNECT[a1 * NUMAREAS + a2];
        ++AREACONNECT[a2 * NUMAREAS + a1];
    } else {
        --AREACONNECT[a1 * NUMAREAS + a2];
        --AREACONNECT[a2 * NUMAREAS + a1];
    }
    connect_player();
}

/* TryMove: a shootable actor within a tile of x, y blocks the player. */
uint8_t actor_blocks(uint8_t n, uint16_t x, uint16_t y)
{
    const actor_t *ob = &actors[n];
    int16_t d;

    if (!(ob->flags & FL_SHOOTABLE))
        return 0;
    d = (int16_t)(x - ob->x);
    if (d < -256 || d > 256)
        return 0;
    d = (int16_t)(y - ob->y);
    return d >= -256 && d <= 256;
}

static uint16_t face_count;

/* madenoise lasts one frame (WL_PLAY.C PlayLoop clears it after the
   actors run): the actors of this frame hear the shot of this frame. */
static uint8_t noise_frames;

static void madenoise_tick(void)
{
    if (madenoise && ++noise_frames > 1) {
        madenoise = 0;
        noise_frames = 0;
    }
}

void *game_new(void)
{
    new_game();
    return 0;
}

/* Died: one life less; the level again with a pistol, or a new game. */
void *game_died(void)
{
    if (gs_lives > 1) {
        --gs_lives;
        level_player();
        return 0;
    }
    new_game();
    wl_mapon = 0;
    return 0;
}

void *game_level_start(void)
{
    memset(AREACONNECT, 0, NUMAREAS * NUMAREAS);
    pwall_state = 0;
    pwall_pos = 0;
    wl_playstate = EX_STILLPLAYING;
    gs_keys = 0;
    gs_killcount = 0;
    gs_treasurecount = 0;
    gs_secretcount = 0;
    gs_hud_dirty = HUD_ALL;
    madenoise = 0;
    connect_player();
    spawn_actors();
    return 0;
}

static uint16_t player_tile;

void *game_tick(void)
{
    uint8_t tics = wl_tics;
    uint16_t t;

    /* UpdateFace: a new look now and then. */
    face_count += tics;
    if (face_count > 70 + (wl_rnd() >> 1)) {
        face_count = 0;
        gs_face = wl_rnd() >> 6;
        if (gs_face == 3)
            gs_face = 1;
        gs_hud_dirty |= HUD_FACE;
    }
    control_movement(tics);
    player_attack(tics);
    check_bonus();
    madenoise_tick();
    do_actors();
    move_doors(tics);
    move_pwalls(tics);
    if (AREAMAP[MAPXY(player_x >> 8, player_y >> 8)] != player_area)
        connect_player();
    /* EXITTILE (99) of plane 1: the end of the boss level (WL_AGENT.C
       Thrust, VictoryTile), looked up when the player is on a new tile. */
    t = MAPXY(player_x >> 8, player_y >> 8);
    if (t != player_tile) {
        player_tile = t;
        if (plane1_at(player_x >> 8, player_y >> 8) == 99)
            wl_playstate = EX_COMPLETED;
    }
    return 0;
}
