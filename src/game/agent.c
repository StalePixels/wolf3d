/* agent: the player's controls and movement (WL_PLAY.C PollControls,
 * WL_AGENT.C ControlMovement, Thrust, ClipMove, TryMove and Cmd_Use), in
 * code bank BANK_GAME.
 *
 * Units: positions are 8.8 tiles, Wolf's global units / 256. Wolf's speeds
 * are per 70 Hz tic: a walk is 35 * 150 global units a tic (BASEMOVE *
 * MOVESCALE), 20 here, and a turn is 35 / 20 degrees a tic (ANGLESCALE), 5
 * of the 1024 steps here. Running doubles both.
 *
 * Keys: Q forward, A back, O and P turn, Z and X strafe, CAPS SHIFT runs,
 * SPACE opens doors and pushes walls, M fires. A Kempston or MD pad on
 * joystick 1: up and down move, left and right turn, fire 1 fires, fire 2
 * opens.
 */
#include <stdint.h>
#include <input.h>
#include <arch/zxn.h>

#include "input/input.h"
#include "../wolf.h"
#include "../sin.h"
#include "game.h"

#define WALK            20      /* 8.8 tiles a tic */
#define BACKWALK        14      /* BACKMOVESCALE 100 */
#define TURN            5
#define PLAYERSIZE      88      /* MINDIST 0x5800 / 256 */
#define MAXMOVE         175     /* Thrust: MINDIST * 2 - 1 */

/* Controls of this tic, from the keys and the pad. */
uint16_t ctl_buttons;
static uint8_t use_held;
static uint8_t fire_held;
static uint8_t weapon_key;          /* 1-4 while a weapon key is down */
uint8_t player_running;

/* Each control is read with z88dk's in_key_pressed, so move, turn and fire
   work together. */
static void poll_controls(void)
{
    uint16_t b = 0;
    uint8_t joy, mode;

    if (in_key_pressed(IN_KEY_SCANCODE_q))
        b |= CTL_FORWARD;
    if (in_key_pressed(IN_KEY_SCANCODE_a))
        b |= CTL_BACK;
    if (in_key_pressed(IN_KEY_SCANCODE_o))
        b |= CTL_LEFT;
    if (in_key_pressed(IN_KEY_SCANCODE_p))
        b |= CTL_RIGHT;
    if (in_key_pressed(IN_KEY_SCANCODE_z))
        b |= CTL_STRAFE_L;
    if (in_key_pressed(IN_KEY_SCANCODE_x))
        b |= CTL_STRAFE_R;
    if (in_key_pressed(IN_KEY_SCANCODE_CAPS))
        b |= CTL_RUN;
    if (in_key_pressed(IN_KEY_SCANCODE_SPACE))
        b |= CTL_USE;
    if (in_key_pressed(IN_KEY_SCANCODE_m))
        b |= CTL_FIRE;
    if (in_key_pressed(IN_KEY_SCANCODE_1))
        weapon_key = 1;
    else if (in_key_pressed(IN_KEY_SCANCODE_2))
        weapon_key = 2;
    else if (in_key_pressed(IN_KEY_SCANCODE_3))
        weapon_key = 3;
    else if (in_key_pressed(IN_KEY_SCANCODE_4))
        weapon_key = 4;
    else
        weapon_key = 0;

    mode = SP_JOY_MODE_1(ZXN_READ_REG(0x05));
    if (mode == SP_JOY_KEMPSTON1 || mode == SP_JOY_MD1) {
        joy = sp_joy1_read();
        if (joy & SP_JOY_UP)
            b |= CTL_FORWARD;
        if (joy & SP_JOY_DOWN)
            b |= CTL_BACK;
        if (joy & SP_JOY_LEFT)
            b |= CTL_LEFT;
        if (joy & SP_JOY_RIGHT)
            b |= CTL_RIGHT;
        if (joy & SP_JOY_FIRE1)
            b |= CTL_FIRE;
        if (joy & SP_JOY_FIRE2)
            b |= CTL_USE;
    }
    ctl_buttons = b;
}

/* Is the player's box clear of walls and solid things? (TryMove) */
static uint8_t try_move(uint16_t x, uint16_t y)
{
    uint8_t xl, yl, xh, yh, tx, ty, a;

    xl = (uint8_t)((x - PLAYERSIZE) >> 8);
    yl = (uint8_t)((y - PLAYERSIZE) >> 8);
    xh = (uint8_t)((x + PLAYERSIZE) >> 8);
    yh = (uint8_t)((y + PLAYERSIZE) >> 8);
    for (ty = yl; ty <= yh; ++ty)
        for (tx = xl; tx <= xh; ++tx)
            if (ACTORAT[MAPXY(tx, ty)] == 1)
                return 0;

    /* Shootable actors within a tile of the player's centre. */
    if (yl > 0)
        --yl;
    if (yh < 63)
        ++yh;
    if (xl > 0)
        --xl;
    if (xh < 63)
        ++xh;
    for (ty = yl; ty <= yh; ++ty)
        for (tx = xl; tx <= xh; ++tx) {
            a = ACTORAT[MAPXY(tx, ty)];
            if (a >= 2 && actor_blocks(a - 2, x, y))
                return 0;
        }
    return 1;
}

/* ClipMove: the whole move, else each axis on its own. */
static void clip_move(int16_t xmove, int16_t ymove)
{
    uint16_t bx = player_x, by = player_y;

    if (try_move(bx + xmove, by + ymove)) {
        player_x = bx + xmove;
        player_y = by + ymove;
        return;
    }
    if (try_move(bx + xmove, by)) {
        player_x = bx + xmove;
        return;
    }
    if (try_move(bx, by + ymove))
        player_y = by + ymove;
}

/* Thrust: speed in 8.8 tiles along angle a. */
static void thrust(uint16_t a, uint16_t speed)
{
    int16_t xm, ym;

    if (speed > MAXMOVE)
        speed = MAXMOVE;
    xm = (int16_t)(((int32_t)speed * sin_a(a + ANG_90)) >> 14);
    ym = -(int16_t)(((int32_t)speed * sin_a(a)) >> 14);
    clip_move(xm, ym);
}

/* Cmd_Use: the tile in front of the player, by the quarter it faces. */
static void cmd_use(void)
{
    uint8_t cx, cy, dir, t, elev;
    uint16_t a = player_ang;

    cx = player_x >> 8;
    cy = player_y >> 8;
    if (a < 128 || a >= 896) {
        ++cx;
        dir = DI_EAST;
        elev = 1;
    } else if (a < 384) {
        --cy;
        dir = DI_NORTH;
        elev = 0;
    } else if (a < 640) {
        --cx;
        dir = DI_WEST;
        elev = 1;
    } else {
        ++cy;
        dir = DI_SOUTH;
        elev = 0;
    }
    t = TILEMAP[MAPXY(cx, cy)];
    if (pushable_at(cx, cy)) {
        push_wall(cx, cy, dir);
        return;
    }
    if (use_held)
        return;
    use_held = 1;
    if (t == ELEVATORTILE && elev) {
        TILEMAP[MAPXY(cx, cy)] = t + 1;         /* flip the switch */
        wl_playstate = alt_elevator_at(player_x >> 8, player_y >> 8) ? EX_SECRET : EX_COMPLETED;
    } else if (t & 0x80) {
        operate_door(t & 0x7F);
    }
}

void control_movement(uint8_t tics)
{
    uint16_t b;
    uint8_t run;
    uint16_t speed;

    poll_controls();
    b = ctl_buttons;
    run = (b & CTL_RUN) ? 2 : 1;

    if (b & CTL_LEFT)
        player_ang = (player_ang + (uint16_t)TURN * run * tics) & ANG_MASK;
    if (b & CTL_RIGHT)
        player_ang = (player_ang - (uint16_t)TURN * run * tics) & ANG_MASK;

    player_running = (b & CTL_RUN) && (b & (CTL_FORWARD | CTL_BACK | CTL_STRAFE_L | CTL_STRAFE_R));
    if (b & CTL_FORWARD) {
        speed = (uint16_t)WALK * run * tics;
        thrust(player_ang, speed);
    } else if (b & CTL_BACK) {
        speed = (uint16_t)BACKWALK * run * tics;
        thrust(player_ang + ANG_180, speed);
    }
    if (b & CTL_STRAFE_L)
        thrust(player_ang + ANG_90, (uint16_t)WALK * run * tics);
    else if (b & CTL_STRAFE_R)
        thrust(player_ang - ANG_90, (uint16_t)WALK * run * tics);

    if (b & CTL_USE)
        cmd_use();
    else
        use_held = 0;
}

/* ---- The player's state (WL_AGENT.C) ---- */

/* WL_AGENT.C attackinfo[weapon][frame]: tics, attack (1 gun, 2 knife, 3
   machine gun repeat, 4 chain gun repeat, -1 end) and weapon frame. */
static const int8_t attackinfo_a[4][4][3] = {
    { { 6, 0, 1 }, { 6, 2, 2 }, { 6, 0, 3 }, { 6, -1, 4 } },
    { { 6, 0, 1 }, { 6, 1, 2 }, { 6, 0, 3 }, { 6, -1, 4 } },
    { { 6, 0, 1 }, { 6, 1, 2 }, { 6, 3, 3 }, { 6, -1, 4 } },
    { { 6, 0, 1 }, { 6, 1, 2 }, { 6, 4, 3 }, { 6, -1, 4 } },
};
/* WORKAROUND(z88dk bank-array-integer-range): the plain form is the array
   attackinfo; zsdcc takes the high byte of a bank array address as (_a)/256,
   which z80asm warns about. */
static const int8_t (*attackinfo)[4][3] = attackinfo_a;

static uint8_t attacking;
static uint8_t attackframe;
static int8_t attackcount;

void play_sound_at(uint8_t snd, uint16_t x, uint16_t y)
{
    (void)x;
    (void)y;
    wl_snd_req = snd;
}

void give_points(uint16_t points)
{
    gs_score += points;
    while (gs_score >= gs_nextextra) {
        gs_nextextra += 40000UL;
        if (gs_lives < 9)
            ++gs_lives;
        gs_hud_dirty |= HUD_LIVES;
    }
    gs_hud_dirty |= HUD_SCORE;
}

static void heal(uint8_t points)
{
    gs_health += points;
    if (gs_health > 100)
        gs_health = 100;
    gs_hud_dirty |= HUD_HEALTH | HUD_FACE;
}

static void give_ammo(uint8_t n)
{
    if (!gs_ammo && !attacking && gs_weapon == WP_KNIFE) {
        gs_weapon = gs_chosenweapon;
        gs_hud_dirty |= HUD_WEAPON;
    }
    gs_ammo += n;
    if (gs_ammo > 99)
        gs_ammo = 99;
    gs_hud_dirty |= HUD_AMMO;
}

static void give_weapon(uint8_t w)
{
    give_ammo(6);
    if (gs_bestweapon < w) {
        gs_bestweapon = gs_weapon = gs_chosenweapon = w;
        gs_hud_dirty |= HUD_WEAPON;
    }
}

/* TakeDamage */
void take_damage(uint8_t points)
{
    if (gs_difficulty == 0)
        points >>= 2;
    gs_health -= points;
    if (gs_health <= 0) {
        gs_health = 0;
        wl_playstate = EX_DIED;
    }
    gs_hud_dirty |= HUD_HEALTH | HUD_FACE;
}

/* The nearest shootable actor in view within shootdelta of the centre,
   with a clear line (GunAttack, KnifeAttack). */
#define SHOOTDELTA      32

static actor_t *closest_target(uint8_t need_line)
{
    actor_t *ob, *best = 0;
    uint16_t bestz = 0xFFFF;
    uint8_t n;
    int16_t d;

    for (n = 0, ob = actors; n < actor_count; ++n, ++ob) {
        if ((ob->flags & (FL_SHOOTABLE | FL_VISABLE)) != (FL_SHOOTABLE | FL_VISABLE))
            continue;
        d = ob->viewx - VIEW_W / 2;
        if (d <= -SHOOTDELTA || d >= SHOOTDELTA)
            continue;
        if (ob->transx < bestz && (!need_line || check_line(ob))) {
            bestz = ob->transx;
            best = ob;
        }
    }
    return best;
}

static void gun_attack(void)
{
    actor_t *ob;
    uint8_t dx, dy, dist, damage;

    play_sound_at(gs_weapon == WP_PISTOL ? SND_ATKPISTOL :
                  gs_weapon == WP_MACHINEGUN ? SND_ATKMACHINEGUN : SND_ATKGATLING,
                  player_x, player_y);
    madenoise = 1;
    ob = closest_target(1);
    if (!ob)
        return;
    dx = (player_x >> 8) > ob->tilex ? (player_x >> 8) - ob->tilex : ob->tilex - (player_x >> 8);
    dy = (player_y >> 8) > ob->tiley ? (player_y >> 8) - ob->tiley : ob->tiley - (player_y >> 8);
    dist = dx > dy ? dx : dy;
    if (dist < 2) {
        damage = (wl_rnd() >> 2);
    } else if (dist < 4) {
        damage = wl_rnd() / 6;
    } else {
        if (wl_rnd() / 12 < dist)
            return;                     /* missed */
        damage = wl_rnd() / 6;
    }
    damage_actor(ob, damage);
}

static void knife_attack(void)
{
    actor_t *ob;

    play_sound_at(SND_ATKKNIFE, player_x, player_y);
    ob = closest_target(0);
    if (!ob || ob->transx > 384)
        return;
    damage_actor(ob, wl_rnd() >> 4);
}

/* Cmd_Fire, CheckWeaponChange and T_Attack. */
void player_attack(uint8_t tics)
{
    const int8_t *cur;

    if (!attacking) {
        if (weapon_key && gs_ammo && weapon_key - 1 <= gs_bestweapon) {
            gs_weapon = gs_chosenweapon = weapon_key - 1;
            gs_hud_dirty |= HUD_WEAPON;
        }
        if ((ctl_buttons & CTL_FIRE) && !fire_held) {
            fire_held = 1;
            attacking = 1;
            attackframe = 0;
            attackcount = attackinfo[gs_weapon][0][0];
            gs_weaponframe = attackinfo[gs_weapon][0][2];
        }
        if (!(ctl_buttons & CTL_FIRE))
            fire_held = 0;
        return;
    }
    if (!(ctl_buttons & CTL_FIRE))
        fire_held = 0;
    attackcount -= tics;
    while (attackcount <= 0) {
        cur = attackinfo[gs_weapon][attackframe];
        switch (cur[1]) {
        case -1:
            attacking = 0;
            if (!gs_ammo) {
                gs_weapon = WP_KNIFE;
                gs_hud_dirty |= HUD_WEAPON;
            } else if (gs_weapon != gs_chosenweapon) {
                gs_weapon = gs_chosenweapon;
                gs_hud_dirty |= HUD_WEAPON;
            }
            attackframe = gs_weaponframe = 0;
            return;
        case 4:
            if (!gs_ammo)
                break;
            if (ctl_buttons & CTL_FIRE)
                attackframe -= 2;
            /* fall through */
        case 1:
            if (!gs_ammo) {
                ++attackframe;
                break;
            }
            gun_attack();
            --gs_ammo;
            gs_hud_dirty |= HUD_AMMO;
            break;
        case 2:
            knife_attack();
            break;
        case 3:
            if (gs_ammo && (ctl_buttons & CTL_FIRE))
                attackframe -= 2;
            break;
        }
        attackcount += cur[0];
        ++attackframe;
        gs_weaponframe = attackinfo[gs_weapon][attackframe][2];
    }
}

/* GetBonus, for each bonus in the player's tile. */
#define BO_GIBS         2
#define BO_ALPO         3
#define BO_FIRSTAID     4
#define BO_KEY1         5
#define BO_KEY4         8
#define BO_CROSS        9
#define BO_CHALICE      10
#define BO_BIBLE        11
#define BO_CROWN        12
#define BO_CLIP         13
#define BO_CLIP2        14
#define BO_MACHINEGUN   15
#define BO_CHAINGUN     16
#define BO_FOOD         17
#define BO_FULLHEAL     18

static uint8_t get_bonus(static_t *so)
{
    switch (so->item) {
    case BO_FIRSTAID:
        if (gs_health == 100)
            return 0;
        play_sound_at(SND_HEALTH2, player_x, player_y);
        heal(25);
        break;
    case BO_KEY1:
    case BO_KEY1 + 1:
    case BO_KEY1 + 2:
    case BO_KEY4:
        gs_keys |= 1 << (so->item - BO_KEY1);
        gs_hud_dirty |= HUD_KEYS;
        play_sound_at(SND_GETKEY, player_x, player_y);
        break;
    case BO_CROSS:
        play_sound_at(SND_BONUS1, player_x, player_y);
        give_points(100);
        ++gs_treasurecount;
        break;
    case BO_CHALICE:
        play_sound_at(SND_BONUS2, player_x, player_y);
        give_points(500);
        ++gs_treasurecount;
        break;
    case BO_BIBLE:
        play_sound_at(SND_BONUS3, player_x, player_y);
        give_points(1000);
        ++gs_treasurecount;
        break;
    case BO_CROWN:
        play_sound_at(SND_BONUS4, player_x, player_y);
        give_points(5000);
        ++gs_treasurecount;
        break;
    case BO_CLIP:
    case BO_CLIP2:
        if (gs_ammo == 99)
            return 0;
        play_sound_at(SND_GETAMMO, player_x, player_y);
        give_ammo(so->item == BO_CLIP ? 8 : 4);
        break;
    case BO_MACHINEGUN:
        play_sound_at(SND_GETMACHINE, player_x, player_y);
        give_weapon(WP_MACHINEGUN);
        break;
    case BO_CHAINGUN:
        play_sound_at(SND_GETGATLING, player_x, player_y);
        give_weapon(WP_CHAINGUN);
        break;
    case BO_FULLHEAL:
        play_sound_at(SND_BONUS1UP, player_x, player_y);
        heal(99);
        give_ammo(25);
        if (gs_lives < 9)
            ++gs_lives;
        gs_hud_dirty |= HUD_LIVES;
        ++gs_treasurecount;
        break;
    case BO_FOOD:
        if (gs_health == 100)
            return 0;
        play_sound_at(SND_HEALTH1, player_x, player_y);
        heal(10);
        break;
    case BO_ALPO:
        if (gs_health == 100)
            return 0;
        play_sound_at(SND_HEALTH1, player_x, player_y);
        heal(4);
        break;
    case BO_GIBS:
        if (gs_health > 10)
            return 0;
        play_sound_at(SND_SLURPIE, player_x, player_y);
        heal(1);
        break;
    default:
        return 0;
    }
    return 1;
}

static uint16_t bonus_tile = 0xFFFF;

void check_bonus(void)
{
    uint8_t px = player_x >> 8, py = player_y >> 8;
    static_t *so = STATICS;
    uint16_t n;

    /* Only when the player is in a new tile, or after a pick-up was
       refused (bonus_tile is cleared then). */
    if (MAPXY(px, py) == bonus_tile)
        return;
    bonus_tile = MAPXY(px, py);

    for (n = 0; n < MAXSTATS; ++n, ++so)
        if (so->shape != 0xFF && (so->flags & FL_BONUS) && so->tilex == px && so->tiley == py)
            if (get_bonus(so))
                so->shape = 0xFF;
            else
                bonus_tile = 0xFFFF;
}

/* NewGame and the start of each life. */
void new_game(void)
{
    gs_score = 0;
    gs_nextextra = 40000UL;
    gs_lives = 3;
    level_player();
}

void level_player(void)
{
    gs_health = 100;
    gs_ammo = 8;
    gs_weapon = gs_bestweapon = gs_chosenweapon = WP_PISTOL;
    gs_keys = 0;
    attacking = 0;
    gs_weaponframe = 0;
    gs_hud_dirty = HUD_ALL;
}
