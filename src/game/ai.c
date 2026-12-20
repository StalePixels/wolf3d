/* ai: how the enemies move, see and act (WL_STATE.C, WL_ACT2.C think and
 * action routines, WL_PLAY.C DoActor), in code bank BANK_GAME.
 *
 * Units: 8.8 tiles. TILEGLOBAL is 256, MINACTORDIST 256, MINSIGHT 384.
 * ob->distance counts down to the next tile centre; a negative value
 * -(door + 1) means the actor waits for that door to open.
 */
#include <stdint.h>
#include <arch/zxn.h>

#include "../wolf.h"
#include "game.h"

#define TILEGLOBAL      256
#define MINACTORDIST    256
#define MINSIGHT        384

uint8_t madenoise;

static int16_t iabs(int16_t v)
{
    return v < 0 ? -v : v;
}

static uint8_t opposite(uint8_t d)
{
    return d == DI_NODIR ? DI_NODIR : (d + 4) & 7;
}

/* WL_STATE.C diagonal[][]: one of east and west with one of north and south
   makes the direction between them. */
static uint8_t diagonal(uint8_t a, uint8_t b)
{
    if (a == DI_EAST && b == DI_NORTH) return DI_NORTHEAST;
    if (a == DI_NORTH && b == DI_EAST) return DI_NORTHEAST;
    if (a == DI_WEST && b == DI_NORTH) return DI_NORTHWEST;
    if (a == DI_NORTH && b == DI_WEST) return DI_NORTHWEST;
    if (a == DI_EAST && b == DI_SOUTH) return DI_SOUTHEAST;
    if (a == DI_SOUTH && b == DI_EAST) return DI_SOUTHEAST;
    if (a == DI_WEST && b == DI_SOUTH) return DI_SOUTHWEST;
    if (a == DI_SOUTH && b == DI_WEST) return DI_SOUTHWEST;
    return DI_NODIR;
}

static uint8_t ptile_x(void) { return player_x >> 8; }
static uint8_t ptile_y(void) { return player_y >> 8; }

/* CHECKDIAG: a tile an actor may cross diagonally. */
static uint8_t diag_ok(uint8_t x, uint8_t y)
{
    uint8_t a = ACTORAT[MAPXY(x, y)];

    if (!a)
        return 1;
    if (a == 1)
        return 0;
    return !(actors[a - 2].flags & FL_SHOOTABLE);
}

/* CHECKSIDE: a tile an actor may step into; a closed door is noted. */
static int8_t side_door;

static uint8_t side_ok(uint8_t x, uint8_t y)
{
    uint8_t a = ACTORAT[MAPXY(x, y)], t;

    if (!a)
        return 1;
    if (a == 1) {
        t = TILEMAP[MAPXY(x, y)];
        if ((t & 0xC0) != 0x80)
            return 0;
        side_door = t & 0x7F;
        return 1;
    }
    return !(actors[a - 2].flags & FL_SHOOTABLE);
}

static const int8_t dir_dx_a[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
static const int8_t dir_dy_a[8] = { 0, -1, -1, -1, 0, 1, 1, 1 };
/* WORKAROUND(z88dk bank-array-integer-range): the plain form is the arrays
   dir_dx and dir_dy; zsdcc takes the high byte of a bank array address as
   (_a)/256, which z80asm warns about. */
static const int8_t *dir_dx = dir_dx_a;
static const int8_t *dir_dy = dir_dy_a;

/* TryWalk: can ob step one tile in ob->dir? If so, it takes the tile. */
static uint8_t try_walk(actor_t *ob)
{
    uint8_t d = ob->dir, x = ob->tilex, y = ob->tiley, nx, ny;

    side_door = -1;
    if (d == DI_NODIR)
        return 0;
    nx = x + dir_dx[d];
    ny = y + dir_dy[d];
    if (d & 1) {
        if (!diag_ok(nx, ny) || !diag_ok(nx, y) || !diag_ok(x, ny))
            return 0;
    } else if (ob->obclass == OB_DOG) {
        if (!diag_ok(nx, ny))
            return 0;
    } else if (!side_ok(nx, ny)) {
        return 0;
    }
    ob->tilex = nx;
    ob->tiley = ny;
    if (side_door >= 0) {
        open_door((uint8_t)side_door);
        ob->distance = -side_door - 1;
        return 1;
    }
    ob->areanumber = AREAMAP[MAPXY(nx, ny)] & 0x7F;
    ob->distance = TILEGLOBAL;
    return 1;
}

static void swap2(uint8_t *a, uint8_t *b)
{
    uint8_t t = *a;
    *a = *b;
    *b = t;
}

/* SelectDodgeDir: towards the player, but sideways first. */
static void select_dodge_dir(actor_t *ob)
{
    int16_t dx, dy;
    uint8_t t[5], turnaround, i;

    if (ob->flags & FL_FIRSTATTACK) {
        turnaround = DI_NODIR;
        ob->flags &= ~FL_FIRSTATTACK;
    } else {
        turnaround = opposite(ob->dir);
    }
    dx = (int16_t)ptile_x() - ob->tilex;
    dy = (int16_t)ptile_y() - ob->tiley;
    if (dx > 0) { t[1] = DI_EAST; t[3] = DI_WEST; } else { t[1] = DI_WEST; t[3] = DI_EAST; }
    if (dy > 0) { t[2] = DI_SOUTH; t[4] = DI_NORTH; } else { t[2] = DI_NORTH; t[4] = DI_SOUTH; }
    if (iabs(dx) > iabs(dy)) {
        swap2(&t[1], &t[2]);
        swap2(&t[3], &t[4]);
    }
    if (wl_rnd() < 128) {
        swap2(&t[1], &t[2]);
        swap2(&t[3], &t[4]);
    }
    t[0] = diagonal(t[1], t[2]);
    for (i = 0; i < 5; ++i) {
        if (t[i] == DI_NODIR || t[i] == turnaround)
            continue;
        ob->dir = t[i];
        if (try_walk(ob))
            return;
    }
    if (turnaround != DI_NODIR) {
        ob->dir = turnaround;
        if (try_walk(ob))
            return;
    }
    ob->dir = DI_NODIR;
}

/* SelectChaseDir: straight at the player where it can. */
static void select_chase_dir(actor_t *ob)
{
    int16_t dx, dy;
    uint8_t d1, d2, olddir, turnaround, td;

    olddir = ob->dir;
    turnaround = opposite(olddir);
    dx = (int16_t)ptile_x() - ob->tilex;
    dy = (int16_t)ptile_y() - ob->tiley;
    d1 = dx > 0 ? DI_EAST : dx < 0 ? DI_WEST : DI_NODIR;
    d2 = dy > 0 ? DI_SOUTH : dy < 0 ? DI_NORTH : DI_NODIR;
    if (iabs(dy) > iabs(dx))
        swap2(&d1, &d2);
    if (d1 == turnaround)
        d1 = DI_NODIR;
    if (d2 == turnaround)
        d2 = DI_NODIR;
    if (d1 != DI_NODIR) {
        ob->dir = d1;
        if (try_walk(ob))
            return;
    }
    if (d2 != DI_NODIR) {
        ob->dir = d2;
        if (try_walk(ob))
            return;
    }
    if (olddir != DI_NODIR) {
        ob->dir = olddir;
        if (try_walk(ob))
            return;
    }
    if (wl_rnd() > 128) {
        for (td = DI_NORTH; td <= DI_WEST; td += 2)
            if (td != turnaround) {
                ob->dir = td;
                if (try_walk(ob))
                    return;
            }
    } else {
        for (td = DI_WEST; td >= DI_NORTH; td -= 2)
            if (td != turnaround) {
                ob->dir = td;
                if (try_walk(ob))
                    return;
            }
    }
    if (turnaround != DI_NODIR) {
        ob->dir = turnaround;
        if (try_walk(ob))
            return;
    }
    ob->dir = DI_NODIR;
}

/* A word of plane 1. Plane 1 stays in its page after the load; it is
   mapped at 0x4000 for the read. path_arrow: the arrow under an actor on
   patrol (ICONARROWS 90-97). */
uint16_t plane1_at(uint8_t x, uint8_t y)
{
    uint16_t w;

    ZXN_WRITE_MMU2(PLANE1_PAGE);
    w = ((const uint16_t *)wl_tbl)[(uint16_t)y * 64 + x];
    ZXN_NEXTREGA(0x52, 10);
    return w;
}

static uint8_t path_arrow(uint8_t x, uint8_t y)
{
    uint16_t w = plane1_at(x, y) - 90;

    return w < 8 ? (uint8_t)w : DI_NODIR;
}

/* SelectPathDir */
static void select_path_dir(actor_t *ob)
{
    uint8_t spot = path_arrow(ob->tilex, ob->tiley);

    if (spot != DI_NODIR)
        ob->dir = spot;
    ob->distance = TILEGLOBAL;
    if (!try_walk(ob))
        ob->dir = DI_NODIR;
}

/* MoveObj: move along ob->dir, but not into the player. */
static void move_obj(actor_t *ob, int16_t move)
{
    uint8_t d = ob->dir;
    int16_t dx, dy;

    if (d == DI_NODIR)
        return;
    ob->x += dir_dx[d] * move;
    ob->y += dir_dy[d] * move;
    if (AREABYPLAYER[ob->areanumber]) {
        dx = (int16_t)(ob->x - player_x);
        dy = (int16_t)(ob->y - player_y);
        if (dx >= -MINACTORDIST && dx <= MINACTORDIST &&
            dy >= -MINACTORDIST && dy <= MINACTORDIST) {
            ob->x -= dir_dx[d] * move;
            ob->y -= dir_dy[d] * move;
            return;
        }
    }
    ob->distance -= move;
}

/* CheckLine: no wall and no closed part of a door between ob and the
   player, along each axis that the two tiles differ in. */
uint8_t check_line(const actor_t *ob)
{
    int16_t x1 = ob->x, y1 = ob->y, x2 = player_x, y2 = player_y;
    uint8_t xt1 = x1 >> 8, yt1 = y1 >> 8, xt2 = ptile_x(), yt2 = ptile_y();
    int16_t partial, delta, deltafrac, step, frac, intercept;
    int32_t lt;
    int8_t s;
    uint8_t x, y, v;

    if (xt1 != xt2) {
        if (xt2 > xt1) {
            partial = 256 - (x1 & 0xFF);
            s = 1;
        } else {
            partial = x1 & 0xFF;
            s = -1;
        }
        deltafrac = iabs(x2 - x1);
        delta = y2 - y1;
        lt = ((int32_t)delta << 8) / deltafrac;
        step = lt > 0x7FFF ? 0x7FFF : lt < -0x7FFF ? -0x7FFF : (int16_t)lt;
        frac = y1 + (int16_t)(((int32_t)step * partial) >> 8);
        x = xt1 + s;
        xt2 += s;
        do {
            y = (uint16_t)frac >> 8;
            frac += step;
            v = TILEMAP[MAPXY(x, y)];
            x += s;
            if (!v)
                continue;
            if ((v & 0xC0) != 0x80)
                return 0;
            intercept = frac - step / 2;
            if ((uint8_t)intercept > doors[v & 0x7F].pos)
                return 0;
        } while (x != xt2);
    }
    if (yt1 != yt2) {
        if (yt2 > yt1) {
            partial = 256 - (y1 & 0xFF);
            s = 1;
        } else {
            partial = y1 & 0xFF;
            s = -1;
        }
        deltafrac = iabs(y2 - y1);
        delta = x2 - x1;
        lt = ((int32_t)delta << 8) / deltafrac;
        step = lt > 0x7FFF ? 0x7FFF : lt < -0x7FFF ? -0x7FFF : (int16_t)lt;
        frac = x1 + (int16_t)(((int32_t)step * partial) >> 8);
        y = yt1 + s;
        yt2 += s;
        do {
            x = (uint16_t)frac >> 8;
            frac += step;
            v = TILEMAP[MAPXY(x, y)];
            y += s;
            if (!v)
                continue;
            if ((v & 0xC0) != 0x80)
                return 0;
            intercept = frac - step / 2;
            if ((uint8_t)intercept > doors[v & 0x7F].pos)
                return 0;
        } while (y != yt2);
    }
    return 1;
}

/* CheckSight: in a connected area, facing the player, and a clear line. */
static uint8_t check_sight(const actor_t *ob)
{
    int16_t dx, dy;

    if (!AREABYPLAYER[ob->areanumber])
        return 0;
    dx = (int16_t)(player_x - ob->x);
    dy = (int16_t)(player_y - ob->y);
    if (dx > -MINSIGHT && dx < MINSIGHT && dy > -MINSIGHT && dy < MINSIGHT)
        return 1;
    switch (ob->dir) {
    case DI_NORTH:
        if (dy > 0)
            return 0;
        break;
    case DI_EAST:
        if (dx < 0)
            return 0;
        break;
    case DI_SOUTH:
        if (dy < 0)
            return 0;
        break;
    case DI_WEST:
        if (dx > 0)
            return 0;
        break;
    }
    return check_line(ob);
}

/* FirstSighting: the actor starts the chase. */
static void first_sighting(actor_t *ob)
{
    switch (ob->obclass) {
    case OB_GUARD:
        play_sound_at(SND_HALT, ob->x, ob->y);
        new_state(ob, S_GRDCHASE1);
        ob->speed *= 3;
        break;
    case OB_SS:
        play_sound_at(SND_SCHUTZAD, ob->x, ob->y);
        new_state(ob, S_SSCHASE1);
        ob->speed *= 4;
        break;
    case OB_DOG:
        play_sound_at(SND_DOGBARK, ob->x, ob->y);
        new_state(ob, S_DOGCHASE1);
        ob->speed *= 2;
        break;
    case OB_BOSS:
        play_sound_at(SND_GUTENTAG, ob->x, ob->y);
        new_state(ob, S_BOSSCHASE1);
        ob->speed = 2 * 3;
        break;
    }
    if (ob->distance < 0)
        ob->distance = 0;
    ob->flags |= FL_ATTACKMODE | FL_FIRSTATTACK;
}

/* SightPlayer: true when the actor has seen or heard the player, after a
   reaction time. */
static uint8_t sight_player(actor_t *ob)
{
    if (ob->temp2) {
        if (ob->temp2 > wl_tics) {
            ob->temp2 -= wl_tics;
            return 0;
        }
        ob->temp2 = 0;
    } else {
        if (!AREABYPLAYER[ob->areanumber])
            return 0;
        if (ob->flags & FL_AMBUSH) {
            if (!check_sight(ob))
                return 0;
            ob->flags &= ~FL_AMBUSH;
        } else if (!madenoise && !check_sight(ob)) {
            return 0;
        }
        switch (ob->obclass) {
        case OB_GUARD:
            ob->temp2 = 1 + (wl_rnd() >> 2);
            break;
        case OB_SS:
            ob->temp2 = 1 + wl_rnd() / 6;
            break;
        case OB_DOG:
            ob->temp2 = 1 + (wl_rnd() >> 3);
            break;
        default:
            ob->temp2 = 1;
            break;
        }
        return 0;
    }
    first_sighting(ob);
    return 1;
}

/* PlaceItemType: a bonus where an actor fell. */
static void place_item(uint8_t item, uint8_t shape, uint8_t x, uint8_t y)
{
    static_t *so = STATICS;
    uint16_t n;

    for (n = 0; n < MAXSTATS; ++n, ++so)
        if (so->shape == 0xFF) {
            so->tilex = x;
            so->tiley = y;
            so->shape = shape;
            so->flags = FL_BONUS;
            so->item = item;
            return;
        }
}

#define BO_CLIP2        14      /* WL_DEF.H stat_t */
#define BO_MACHINEGUN   15
#define BO_KEY1         5

/* KillActor */
static void kill_actor(actor_t *ob)
{
    uint8_t x = ob->x >> 8, y = ob->y >> 8;

    ob->tilex = x;
    ob->tiley = y;
    switch (ob->obclass) {
    case OB_GUARD:
        give_points(100);
        new_state(ob, S_GRDDIE1);
        place_item(BO_CLIP2, 26 + 2, x, y);
        break;
    case OB_SS:
        give_points(500);
        new_state(ob, S_SSDIE1);
        if (gs_bestweapon < WP_MACHINEGUN)
            place_item(BO_MACHINEGUN, 27 + 2, x, y);
        else
            place_item(BO_CLIP2, 26 + 2, x, y);
        break;
    case OB_DOG:
        give_points(200);
        new_state(ob, S_DOGDIE1);
        break;
    case OB_BOSS:
        give_points(5000);
        new_state(ob, S_BOSSDIE1);
        place_item(BO_KEY1, 20 + 2, x, y);
        break;
    }
    ++gs_killcount;
    ob->flags &= ~FL_SHOOTABLE;
    ACTORAT[MAPXY(x, y)] = 0;
    ob->flags |= FL_NONMARK;
}

/* DamageActor: damage counts double before the actor knows of the player. */
void damage_actor(actor_t *ob, uint8_t damage)
{
    madenoise = 1;
    if (!(ob->flags & FL_ATTACKMODE))
        damage <<= 1;
    ob->hitpoints -= damage;
    if (ob->hitpoints <= 0) {
        kill_actor(ob);
        return;
    }
    if (!(ob->flags & FL_ATTACKMODE))
        first_sighting(ob);
    switch (ob->obclass) {
    case OB_GUARD:
        new_state(ob, (ob->hitpoints & 1) ? S_GRDPAIN : S_GRDPAIN1);
        break;
    case OB_SS:
        new_state(ob, (ob->hitpoints & 1) ? S_SSPAIN : S_SSPAIN1);
        break;
    }
}

/* The walk of T_Path, T_Chase and T_DogChase: move speed * tics along
   ob->dir, choosing a new direction at each tile centre with pick. */
static void walk(actor_t *ob, void (*pick)(actor_t *))
{
    int16_t move = ob->speed * wl_tics;
    int8_t door;

    while (move) {
        if (ob->distance < 0) {
            door = -ob->distance - 1;
            open_door(door);
            if (doors[door].action != DR_OPEN)
                return;
            ob->distance = TILEGLOBAL;
        }
        if (move < ob->distance) {
            move_obj(ob, move);
            break;
        }
        ob->x = ((uint16_t)ob->tilex << 8) | 0x80;
        ob->y = ((uint16_t)ob->tiley << 8) | 0x80;
        move -= ob->distance;
        pick(ob);
        if (ob->dir == DI_NODIR)
            return;
    }
}

void t_stand(actor_t *ob)
{
    sight_player(ob);
}

void t_path(actor_t *ob)
{
    if (sight_player(ob))
        return;
    if (ob->dir == DI_NODIR) {
        select_path_dir(ob);
        if (ob->dir == DI_NODIR)
            return;
    }
    walk(ob, select_path_dir);
}

void t_chase(actor_t *ob)
{
    uint8_t dodge = 0, dist, dx, dy;
    uint16_t chance;

    if (check_line(ob)) {
        dx = (uint8_t)iabs((int16_t)ob->tilex - ptile_x());
        dy = (uint8_t)iabs((int16_t)ob->tiley - ptile_y());
        dist = dx > dy ? dx : dy;
        if (!dist || (dist == 1 && ob->distance < 64))
            chance = 300;
        else
            chance = ((uint16_t)wl_tics << 4) / dist;
        if (wl_rnd() < chance) {
            switch (ob->obclass) {
            case OB_GUARD:
                new_state(ob, S_GRDSHOOT1);
                break;
            case OB_SS:
                new_state(ob, S_SSSHOOT1);
                break;
            case OB_BOSS:
                new_state(ob, S_BOSSSHOOT1);
                break;
            }
            return;
        }
        dodge = 1;
    }
    if (ob->dir == DI_NODIR) {
        if (dodge)
            select_dodge_dir(ob);
        else
            select_chase_dir(ob);
        if (ob->dir == DI_NODIR)
            return;
    }
    walk(ob, dodge ? select_dodge_dir : select_chase_dir);
}

void t_dogchase(actor_t *ob)
{
    int16_t move, dx, dy;

    if (ob->dir == DI_NODIR) {
        select_dodge_dir(ob);
        if (ob->dir == DI_NODIR)
            return;
    }
    move = ob->speed * wl_tics;
    while (move) {
        dx = iabs((int16_t)(player_x - ob->x)) - move;
        if (dx <= MINACTORDIST) {
            dy = iabs((int16_t)(player_y - ob->y)) - move;
            if (dy <= MINACTORDIST) {
                new_state(ob, S_DOGJUMP1);
                return;
            }
        }
        if (move < ob->distance) {
            move_obj(ob, move);
            break;
        }
        ob->x = ((uint16_t)ob->tilex << 8) | 0x80;
        ob->y = ((uint16_t)ob->tiley << 8) | 0x80;
        move -= ob->distance;
        select_dodge_dir(ob);
        if (ob->dir == DI_NODIR)
            return;
    }
}

/* T_Shoot: the hit chance falls with distance, and when the player runs
   or the actor is not in view. */
void t_shoot(actor_t *ob)
{
    uint8_t dx, dy, dist, damage;
    int16_t hit;

    if (!AREABYPLAYER[ob->areanumber] || !check_line(ob))
        return;
    dx = (uint8_t)iabs((int16_t)ob->tilex - ptile_x());
    dy = (uint8_t)iabs((int16_t)ob->tiley - ptile_y());
    dist = dx > dy ? dx : dy;
    if (ob->obclass == OB_SS || ob->obclass == OB_BOSS)
        dist = dist * 2 / 3;
    hit = player_running ? 160 : 256;
    hit -= dist * ((ob->flags & FL_VISABLE) ? 16 : 8);
    if (wl_rnd() < hit) {
        if (dist < 2)
            damage = wl_rnd() >> 2;
        else if (dist < 4)
            damage = wl_rnd() >> 3;
        else
            damage = wl_rnd() >> 4;
        take_damage(damage);
    }
    play_sound_at(ob->obclass == OB_SS ? SND_SSFIRE :
                  ob->obclass == OB_BOSS ? SND_BOSSFIRE : SND_NAZIFIRE, ob->x, ob->y);
}

void t_bite(actor_t *ob)
{
    int16_t dx, dy;

    play_sound_at(SND_DOGATTACK, ob->x, ob->y);
    dx = iabs((int16_t)(player_x - ob->x)) - TILEGLOBAL;
    if (dx <= MINACTORDIST) {
        dy = iabs((int16_t)(player_y - ob->y)) - TILEGLOBAL;
        if (dy <= MINACTORDIST && wl_rnd() < 180)
            take_damage(wl_rnd() >> 4);
    }
}

void a_deathscream(actor_t *ob)
{
    play_sound_at(ob->obclass == OB_DOG ? SND_DOGDEATH :
                  ob->obclass == OB_SS ? SND_LEBEN :
                  ob->obclass == OB_BOSS ? SND_MUTTI : SND_DEATHSCREAM1 + (wl_rnd() & 1),
                  ob->x, ob->y);
}

/* DoActor */
static void think(actor_t *ob)
{
    void (*fn)(actor_t *) = actor_states[ob->state].think;

    if (fn)
        fn(ob);
}

static void mark(actor_t *ob)
{
    uint16_t m = MAPXY(ob->tilex, ob->tiley);

    if ((ob->flags & FL_NONMARK) && ACTORAT[m])
        return;
    ACTORAT[m] = (uint8_t)(ob - actors) + 2;
}

void do_actors(void)
{
    uint8_t n, nx;
    actor_t *ob;
    void (*act)(actor_t *);

    for (n = 0, ob = actors; n < actor_count; ++n, ++ob) {
        if (ob->obclass == OB_NOTHING)
            continue;
        if (!ob->active && !AREABYPLAYER[ob->areanumber])
            continue;
        if (!(ob->flags & FL_NONMARK))
            ACTORAT[MAPXY(ob->tilex, ob->tiley)] = 0;
        if (!ob->ticcount) {
            think(ob);
            mark(ob);
            continue;
        }
        ob->ticcount -= wl_tics;
        while (ob->ticcount <= 0) {
            act = actor_states[ob->state].action;
            if (act)
                act(ob);
            nx = actor_states[ob->state].next;
            ob->state = nx;
            ob->shape = actor_states[nx].shape;
            ob->rotate = actor_states[nx].rotate;
            if (!actor_states[nx].tictime) {
                ob->ticcount = 0;
                break;
            }
            ob->ticcount += actor_states[nx].tictime;
        }
        think(ob);
        mark(ob);
    }
}
