/* act1: doors and push walls (WL_ACT1.C), in code bank BANK_GAME.
 *
 * A door's position goes from 0 (closed) to 255 (open), 4 a tic: Wolf's
 * 0-0xFFFF at tics << 10. An open door closes after OPENTICS, unless
 * something stands in it. A door is solid in actorat while it is not fully
 * open.
 *
 * A push wall moves two tiles, one tile in 128 tics, while the destination
 * tile is free (PushWall, MovePWalls). The moving tile has bits 0xC0 in the
 * tilemap; the renderer draws it pwall_pos / 64 of a tile along pwall_dir.
 */
#include <stdint.h>

#include "../wolf.h"
#include "game.h"

#define OPENTICS        300
#define MINDIST         88

void open_door(uint8_t d)
{
    if (doors[d].action == DR_OPEN)
        doors[d].ticcount = 0;          /* reset the timer */
    else
        doors[d].action = DR_OPENING;
}

static void close_door(uint8_t d)
{
    door_t *dr = &doors[d];
    uint8_t tx = dr->tilex, ty = dr->tiley;
    uint8_t px = player_x >> 8, py = player_y >> 8;

    /* Not on anything solid. */
    if (ACTORAT[MAPXY(tx, ty)])
        return;
    if (px == tx && py == ty)
        return;
    if (dr->vertical) {
        if (py == ty && (((player_x + MINDIST) >> 8) == tx || ((player_x - MINDIST) >> 8) == tx))
            return;
    } else {
        if (px == tx && (((player_y + MINDIST) >> 8) == ty || ((player_y - MINDIST) >> 8) == ty))
            return;
    }
    dr->action = DR_CLOSING;
    ACTORAT[MAPXY(tx, ty)] = 1;
    play_sound_at(SND_CLOSEDOOR, ((uint16_t)tx << 8) | 0x80, ((uint16_t)ty << 8) | 0x80);
}

/* The key bit that a door lock needs: locks 1-4, none for 0 and 5. */
static const uint8_t lock_key[6] = { 0, 1, 2, 4, 8, 0 };

void operate_door(uint8_t d)
{
    uint8_t need = lock_key[doors[d].lock];

    if (need && !(gs_keys & need))
        return;                         /* locked */
    switch (doors[d].action) {
    case DR_CLOSED:
    case DR_CLOSING:
        open_door(d);
        break;
    default:
        close_door(d);
        break;
    }
}

void move_doors(uint8_t tics)
{
    uint8_t d;
    uint16_t p;
    door_t *dr;

    for (d = 0, dr = doors; d < door_count; ++d, ++dr) {
        switch (dr->action) {
        case DR_OPEN:
            dr->ticcount += tics;
            if (dr->ticcount >= OPENTICS)
                close_door(d);
            break;
        case DR_OPENING:
            if (dr->pos == 0) {
                door_connect(d, 1);
                play_sound_at(SND_OPENDOOR, ((uint16_t)dr->tilex << 8) | 0x80, ((uint16_t)dr->tiley << 8) | 0x80);
            }
            p = dr->pos + (uint16_t)tics * 4;
            if (p >= 255) {
                p = 255;
                dr->action = DR_OPEN;
                dr->ticcount = 0;
                ACTORAT[MAPXY(dr->tilex, dr->tiley)] = 0;
            }
            dr->pos = (uint8_t)p;
            break;
        case DR_CLOSING:
            /* Something walked in: open again (DoorClosing). */
            if ((ACTORAT[MAPXY(dr->tilex, dr->tiley)] >= 2) ||
                ((player_x >> 8) == dr->tilex && (player_y >> 8) == dr->tiley)) {
                open_door(d);
                break;
            }
            if (dr->pos <= tics * 4) {
                dr->pos = 0;
                dr->action = DR_CLOSED;
                door_connect(d, 0);
            } else {
                dr->pos -= tics * 4;
            }
            break;
        }
    }
}

uint8_t pushable_at(uint8_t x, uint8_t y)
{
    return (PUSHMAP[(uint16_t)x * 8 + (y >> 3)] >> (y & 7)) & 1;
}

/* ALTELEVATORTILE (107) is the floor code of area 0 (Cmd_Use). */
uint8_t alt_elevator_at(uint8_t x, uint8_t y)
{
    return AREAMAP[MAPXY(x, y)] == 0;
}

static void pushmap_clear(uint8_t x, uint8_t y)
{
    PUSHMAP[(uint16_t)x * 8 + (y >> 3)] &= ~(1 << (y & 7));
}

/* The tile one step from x, y in dir. */
static uint16_t step_tile(uint8_t x, uint8_t y, uint8_t dir)
{
    switch (dir) {
    case DI_EAST:
        ++x;
        break;
    case DI_NORTH:
        --y;
        break;
    case DI_WEST:
        --x;
        break;
    default:
        ++y;
        break;
    }
    return MAPXY(x, y);
}

void push_wall(uint8_t x, uint8_t y, uint8_t dir)
{
    uint8_t old;
    uint16_t next;

    if (pwall_state)
        return;
    old = TILEMAP[MAPXY(x, y)];
    if (!old)
        return;
    next = step_tile(x, y, dir);
    if (ACTORAT[next]) {
        play_sound_at(SND_NOWAY, player_x, player_y);
        return;
    }
    ACTORAT[next] = 1;
    TILEMAP[next] = old;
    ++gs_secretcount;
    pwall_x = x;
    pwall_y = y;
    pwall_dir = dir;
    pwall_state = 1;
    pwall_pos = 0;
    TILEMAP[MAPXY(x, y)] |= 0xC0;
    pushmap_clear(x, y);
    play_sound_at(SND_PUSHWALL, player_x, player_y);
}

void move_pwalls(uint8_t tics)
{
    uint8_t oldblock, oldtile;
    uint16_t here, next;

    if (!pwall_state)
        return;
    oldblock = (uint8_t)(pwall_state >> 7);
    pwall_state += tics;
    if ((uint8_t)(pwall_state >> 7) != oldblock) {
        /* The block has crossed into the next tile. */
        here = MAPXY(pwall_x, pwall_y);
        oldtile = TILEMAP[here] & 63;
        TILEMAP[here] = 0;
        ACTORAT[here] = 0;
        AREAMAP[here] = AREAMAP[MAPXY(player_x >> 8, player_y >> 8)];
        if (pwall_state > 256) {
            pwall_state = 0;            /* pushed two tiles */
            pwall_pos = 0;
            return;
        }
        next = step_tile(pwall_x, pwall_y, pwall_dir);
        pwall_x = (uint8_t)(next >> 6);
        pwall_y = (uint8_t)next & 63;
        next = step_tile(pwall_x, pwall_y, pwall_dir);
        if (ACTORAT[next]) {
            TILEMAP[MAPXY(pwall_x, pwall_y)] = oldtile;
            pwall_state = 0;
            pwall_pos = 0;
            return;
        }
        ACTORAT[next] = 1;
        TILEMAP[next] = oldtile;
        TILEMAP[MAPXY(pwall_x, pwall_y)] = oldtile | 0xC0;
    }
    pwall_pos = (uint8_t)(pwall_state >> 1) & 63;
}
