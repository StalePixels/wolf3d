/* game.h: the game bank's own declarations. */
#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include "../wolf.h"

/* Control bits (agent.c). */
#define CTL_FORWARD     0x01
#define CTL_BACK        0x02
#define CTL_LEFT        0x04
#define CTL_RIGHT       0x08
#define CTL_STRAFE_L    0x10
#define CTL_STRAFE_R    0x20
#define CTL_USE         0x40
#define CTL_FIRE        0x80
#define CTL_RUN         0x100

extern uint16_t ctl_buttons;

void control_movement(uint8_t tics);

/* act1.c: doors and push walls (WL_ACT1.C). */
void open_door(uint8_t door);
void operate_door(uint8_t door);
void move_doors(uint8_t tics);
uint8_t pushable_at(uint8_t x, uint8_t y);
void push_wall(uint8_t x, uint8_t y, uint8_t dir);
void move_pwalls(uint8_t tics);
uint8_t alt_elevator_at(uint8_t x, uint8_t y);

/* rnd.c */
uint8_t wl_rnd(void);

/* game.c */
void door_connect(uint8_t d, uint8_t open);

/* actors: does actor n block the player at x, y? */
uint8_t actor_blocks(uint8_t n, uint16_t x, uint16_t y);

/* states.c: the actor state table (WL_DEF.H statetype). */
typedef struct {
    uint8_t rotate;
    uint16_t shape;
    uint8_t tictime;
    void (*think)(actor_t *ob);
    void (*action)(actor_t *ob);
    uint8_t next;
} state_t;

/* Actor states (states.c). */
enum {
    S_GRDSTAND,
    S_GRDPATH1,
    S_GRDPATH1S,
    S_GRDPATH2,
    S_GRDPATH3,
    S_GRDPATH3S,
    S_GRDPATH4,
    S_GRDPAIN,
    S_GRDPAIN1,
    S_GRDSHOOT1,
    S_GRDSHOOT2,
    S_GRDSHOOT3,
    S_GRDCHASE1,
    S_GRDCHASE1S,
    S_GRDCHASE2,
    S_GRDCHASE3,
    S_GRDCHASE3S,
    S_GRDCHASE4,
    S_GRDDIE1,
    S_GRDDIE2,
    S_GRDDIE3,
    S_GRDDIE4,
    S_DOGPATH1,
    S_DOGPATH1S,
    S_DOGPATH2,
    S_DOGPATH3,
    S_DOGPATH3S,
    S_DOGPATH4,
    S_DOGJUMP1,
    S_DOGJUMP2,
    S_DOGJUMP3,
    S_DOGJUMP4,
    S_DOGJUMP5,
    S_DOGCHASE1,
    S_DOGCHASE1S,
    S_DOGCHASE2,
    S_DOGCHASE3,
    S_DOGCHASE3S,
    S_DOGCHASE4,
    S_DOGDIE1,
    S_DOGDIE2,
    S_DOGDIE3,
    S_DOGDEAD,
    S_SSSTAND,
    S_SSPATH1,
    S_SSPATH1S,
    S_SSPATH2,
    S_SSPATH3,
    S_SSPATH3S,
    S_SSPATH4,
    S_SSPAIN,
    S_SSPAIN1,
    S_SSSHOOT1,
    S_SSSHOOT2,
    S_SSSHOOT3,
    S_SSSHOOT4,
    S_SSSHOOT5,
    S_SSSHOOT6,
    S_SSSHOOT7,
    S_SSSHOOT8,
    S_SSSHOOT9,
    S_SSCHASE1,
    S_SSCHASE1S,
    S_SSCHASE2,
    S_SSCHASE3,
    S_SSCHASE3S,
    S_SSCHASE4,
    S_SSDIE1,
    S_SSDIE2,
    S_SSDIE3,
    S_SSDIE4,
    S_BOSSSTAND,
    S_BOSSCHASE1,
    S_BOSSCHASE1S,
    S_BOSSCHASE2,
    S_BOSSCHASE3,
    S_BOSSCHASE3S,
    S_BOSSCHASE4,
    S_BOSSDIE1,
    S_BOSSDIE2,
    S_BOSSDIE3,
    S_BOSSDIE4,
    S_BOSSSHOOT1,
    S_BOSSSHOOT2,
    S_BOSSSHOOT3,
    S_BOSSSHOOT4,
    S_BOSSSHOOT5,
    S_BOSSSHOOT6,
    S_BOSSSHOOT7,
    S_BOSSSHOOT8,
    S_COUNT
};

extern const state_t actor_states[S_COUNT];

/* ai.c */
extern uint8_t madenoise;
uint8_t check_line(const actor_t *ob);
uint16_t plane1_at(uint8_t x, uint8_t y);
void damage_actor(actor_t *ob, uint8_t damage);
void do_actors(void);

/* agent.c */
extern uint8_t player_running;
void take_damage(uint8_t points);
void give_points(uint16_t points);
void play_sound_at(uint8_t snd, uint16_t x, uint16_t y);
void player_attack(uint8_t tics);
void check_bonus(void);
void new_game(void);
void level_player(void);

/* act2.c: spawning and the think and action routines. */
void spawn_actors(void);
void new_state(actor_t *ob, uint8_t state);
void t_stand(actor_t *ob);
void t_path(actor_t *ob);
void t_chase(actor_t *ob);
void t_dogchase(actor_t *ob);
void t_shoot(actor_t *ob);
void t_bite(actor_t *ob);
void a_deathscream(actor_t *ob);

#endif
