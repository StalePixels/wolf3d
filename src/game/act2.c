/* act2: the enemies (WL_ACT2.C): spawning from plane 1 and their think and
 * action routines, in code bank BANK_GAME.
 */
#include <stdint.h>

#include "../wolf.h"
#include "game.h"

#define SPDPATROL       2       /* 512 global units / 256 */
#define SPDDOG          6       /* 1500 / 256 */

/* WL_ACT2.C starthitpoints[difficulty]: guard, officer, SS, dog, boss. */
static const int16_t start_hp[4][5] = {
    { 25, 50, 100, 1, 850 },
    { 25, 50, 100, 1, 950 },
    { 25, 50, 100, 1, 1050 },
    { 25, 50, 100, 1, 1200 },
};

void new_state(actor_t *ob, uint8_t state)
{
    const state_t *st = &actor_states[state];

    ob->state = state;
    ob->ticcount = st->tictime;
    ob->shape = st->shape;
    ob->rotate = st->rotate;
}

/* SpawnNewObj: the start of every spawn. */
static void spawn_new(actor_t *ob, uint8_t state)
{
    new_state(ob, state);
    if (actor_states[state].tictime)
        ob->ticcount = wl_rnd() % actor_states[state].tictime;
    ob->dir = DI_NODIR;
    ACTORAT[MAPXY(ob->tilex, ob->tiley)] = (uint8_t)(ob - actors) + 2;
}

/* en_guard 0, en_officer 1, en_ss 2, en_dog 3: their stand and path
   states and object classes. The officer is not in episode 1. */
/* WORKAROUND(z88dk bank-array-integer-range): the plain form is the array
   under its own name; zsdcc takes the high byte of a bank array address as
   (_a)/256, which z80asm warns about. Each array is reached through a
   pointer of that name. */
static const uint8_t stand_state_a[4] = { S_GRDSTAND, 0, S_SSSTAND, 0 };
static const uint8_t path_state_a[4] = { S_GRDPATH1, 0, S_SSPATH1, S_DOGPATH1 };
static const uint8_t ob_class_a[4] = { OB_GUARD, 0, OB_SS, OB_DOG };
static const uint8_t *stand_state = stand_state_a;
static const uint8_t *path_state = path_state_a;
static const uint8_t *ob_class = ob_class_a;

/* SpawnStand and SpawnPatrol. */
static void spawn_enemy(actor_t *ob, uint8_t which, uint8_t patrol, uint8_t dir)
{
    uint8_t ambush = ob->flags & FL_AMBUSH;

    ob->flags = 0;
    if (patrol) {
        spawn_new(ob, path_state[which]);
        ob->speed = which == 3 ? SPDDOG : SPDPATROL;
        ob->distance = 256;
        ob->active = 1;
        ACTORAT[MAPXY(ob->tilex, ob->tiley)] = 0;      /* not the first spot */
        switch (dir) {
        case 0:
            ++ob->tilex;
            break;
        case 1:
            --ob->tiley;
            break;
        case 2:
            --ob->tilex;
            break;
        default:
            ++ob->tiley;
            break;
        }
        ACTORAT[MAPXY(ob->tilex, ob->tiley)] = (uint8_t)(ob - actors) + 2;
    } else {
        spawn_new(ob, stand_state[which]);
        ob->speed = SPDPATROL;
        ob->flags = ambush;
    }
    ob->obclass = ob_class[which];
    ob->hitpoints = start_hp[gs_difficulty][which];
    ob->dir = dir * 2;
    ob->flags |= FL_SHOOTABLE;
    ++gs_killtotal;
}

/* ScanInfoPlane for the actor codes that load_level kept in temp1. Codes
   36 and 72 above the base are for medium and hard (gd_medium, gd_hard). */
void spawn_actors(void)
{
    uint8_t n, t;
    actor_t *ob;

    gs_killtotal = 0;
    for (n = 0, ob = actors; n < actor_count; ++n, ++ob) {
        if (!(ob->flags & FL_SPAWN))
            continue;
        t = ob->temp1;
        ob->temp1 = 0;
        if (t == 214) {                         /* Hans Grosse */
            spawn_new(ob, S_BOSSSTAND);
            ob->speed = SPDPATROL;
            ob->obclass = OB_BOSS;
            ob->hitpoints = start_hp[gs_difficulty][4];
            ob->dir = DI_SOUTH;
            ob->flags = FL_SHOOTABLE | FL_AMBUSH;
            ++gs_killtotal;
            continue;
        }
        if (t >= 180 && t < 216) {
            if (gs_difficulty < 3) {
                ob->obclass = OB_NOTHING;
                continue;
            }
            t -= 72;
        } else if (t >= 144 && t < 180) {
            if (gs_difficulty < 2) {
                ob->obclass = OB_NOTHING;
                continue;
            }
            t -= 36;
        }
        if (t == 124) {                         /* dead guard */
            spawn_new(ob, S_GRDDIE4);
            ob->flags = 0;
            ob->obclass = OB_INERT;
            continue;
        }
        if (t < 108 || t >= 144) {
            ob->obclass = OB_NOTHING;           /* not in episode 1 */
            continue;
        }
        if (t < 112)
            spawn_enemy(ob, 0, 0, t - 108);     /* guard standing */
        else if (t < 116)
            spawn_enemy(ob, 0, 1, t - 112);     /* guard on patrol */
        else if (t >= 126 && t < 130)
            spawn_enemy(ob, 2, 0, t - 126);     /* SS standing */
        else if (t >= 130 && t < 134)
            spawn_enemy(ob, 2, 1, t - 130);     /* SS on patrol */
        else if (t >= 138 && t < 142)
            spawn_enemy(ob, 3, 1, t - 138);     /* dog on patrol */
        else
            ob->obclass = OB_NOTHING;           /* officers, standing dogs */
    }
}
