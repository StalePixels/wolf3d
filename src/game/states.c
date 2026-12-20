/* states: the actor states of WL_ACT2.C for the guard, the dog, the SS and
 * the boss, in code bank BANK_GAME. Each is the rotate flag, the sprite,
 * the tics, the think and action routines (act2.c) and the next state.
 */
#include <stdint.h>

#include "../wolf.h"
#include "game.h"

const state_t actor_states[S_COUNT] = {
    { 1, 50, 0, t_stand, 0, S_GRDSTAND }, /* S_GRDSTAND */
    { 1, 58, 20, t_path, 0, S_GRDPATH1S }, /* S_GRDPATH1 */
    { 1, 58, 5, 0, 0, S_GRDPATH2 }, /* S_GRDPATH1S */
    { 1, 66, 15, t_path, 0, S_GRDPATH3 }, /* S_GRDPATH2 */
    { 1, 74, 20, t_path, 0, S_GRDPATH3S }, /* S_GRDPATH3 */
    { 1, 74, 5, 0, 0, S_GRDPATH4 }, /* S_GRDPATH3S */
    { 1, 82, 15, t_path, 0, S_GRDPATH1 }, /* S_GRDPATH4 */
    { 2, 90, 10, 0, 0, S_GRDCHASE1 }, /* S_GRDPAIN */
    { 2, 94, 10, 0, 0, S_GRDCHASE1 }, /* S_GRDPAIN1 */
    { 0, 96, 20, 0, 0, S_GRDSHOOT2 }, /* S_GRDSHOOT1 */
    { 0, 97, 20, 0, t_shoot, S_GRDSHOOT3 }, /* S_GRDSHOOT2 */
    { 0, 98, 20, 0, 0, S_GRDCHASE1 }, /* S_GRDSHOOT3 */
    { 1, 58, 10, t_chase, 0, S_GRDCHASE1S }, /* S_GRDCHASE1 */
    { 1, 58, 3, 0, 0, S_GRDCHASE2 }, /* S_GRDCHASE1S */
    { 1, 66, 8, t_chase, 0, S_GRDCHASE3 }, /* S_GRDCHASE2 */
    { 1, 74, 10, t_chase, 0, S_GRDCHASE3S }, /* S_GRDCHASE3 */
    { 1, 74, 3, 0, 0, S_GRDCHASE4 }, /* S_GRDCHASE3S */
    { 1, 82, 8, t_chase, 0, S_GRDCHASE1 }, /* S_GRDCHASE4 */
    { 0, 91, 15, 0, a_deathscream, S_GRDDIE2 }, /* S_GRDDIE1 */
    { 0, 92, 15, 0, 0, S_GRDDIE3 }, /* S_GRDDIE2 */
    { 0, 93, 15, 0, 0, S_GRDDIE4 }, /* S_GRDDIE3 */
    { 0, 95, 0, 0, 0, S_GRDDIE4 }, /* S_GRDDIE4 */
    { 1, 99, 20, t_path, 0, S_DOGPATH1S }, /* S_DOGPATH1 */
    { 1, 99, 5, 0, 0, S_DOGPATH2 }, /* S_DOGPATH1S */
    { 1, 107, 15, t_path, 0, S_DOGPATH3 }, /* S_DOGPATH2 */
    { 1, 115, 20, t_path, 0, S_DOGPATH3S }, /* S_DOGPATH3 */
    { 1, 115, 5, 0, 0, S_DOGPATH4 }, /* S_DOGPATH3S */
    { 1, 123, 15, t_path, 0, S_DOGPATH1 }, /* S_DOGPATH4 */
    { 0, 135, 10, 0, 0, S_DOGJUMP2 }, /* S_DOGJUMP1 */
    { 0, 136, 10, 0, t_bite, S_DOGJUMP3 }, /* S_DOGJUMP2 */
    { 0, 137, 10, 0, 0, S_DOGJUMP4 }, /* S_DOGJUMP3 */
    { 0, 135, 10, 0, 0, S_DOGJUMP5 }, /* S_DOGJUMP4 */
    { 0, 99, 10, 0, 0, S_DOGCHASE1 }, /* S_DOGJUMP5 */
    { 1, 99, 10, t_dogchase, 0, S_DOGCHASE1S }, /* S_DOGCHASE1 */
    { 1, 99, 3, 0, 0, S_DOGCHASE2 }, /* S_DOGCHASE1S */
    { 1, 107, 8, t_dogchase, 0, S_DOGCHASE3 }, /* S_DOGCHASE2 */
    { 1, 115, 10, t_dogchase, 0, S_DOGCHASE3S }, /* S_DOGCHASE3 */
    { 1, 115, 3, 0, 0, S_DOGCHASE4 }, /* S_DOGCHASE3S */
    { 1, 123, 8, t_dogchase, 0, S_DOGCHASE1 }, /* S_DOGCHASE4 */
    { 0, 131, 15, 0, a_deathscream, S_DOGDIE2 }, /* S_DOGDIE1 */
    { 0, 132, 15, 0, 0, S_DOGDIE3 }, /* S_DOGDIE2 */
    { 0, 133, 15, 0, 0, S_DOGDEAD }, /* S_DOGDIE3 */
    { 0, 134, 15, 0, 0, S_DOGDEAD }, /* S_DOGDEAD */
    { 1, 138, 0, t_stand, 0, S_SSSTAND }, /* S_SSSTAND */
    { 1, 146, 20, t_path, 0, S_SSPATH1S }, /* S_SSPATH1 */
    { 1, 146, 5, 0, 0, S_SSPATH2 }, /* S_SSPATH1S */
    { 1, 154, 15, t_path, 0, S_SSPATH3 }, /* S_SSPATH2 */
    { 1, 162, 20, t_path, 0, S_SSPATH3S }, /* S_SSPATH3 */
    { 1, 162, 5, 0, 0, S_SSPATH4 }, /* S_SSPATH3S */
    { 1, 170, 15, t_path, 0, S_SSPATH1 }, /* S_SSPATH4 */
    { 2, 178, 10, 0, 0, S_SSCHASE1 }, /* S_SSPAIN */
    { 2, 182, 10, 0, 0, S_SSCHASE1 }, /* S_SSPAIN1 */
    { 0, 184, 20, 0, 0, S_SSSHOOT2 }, /* S_SSSHOOT1 */
    { 0, 185, 20, 0, t_shoot, S_SSSHOOT3 }, /* S_SSSHOOT2 */
    { 0, 186, 10, 0, 0, S_SSSHOOT4 }, /* S_SSSHOOT3 */
    { 0, 185, 10, 0, t_shoot, S_SSSHOOT5 }, /* S_SSSHOOT4 */
    { 0, 186, 10, 0, 0, S_SSSHOOT6 }, /* S_SSSHOOT5 */
    { 0, 185, 10, 0, t_shoot, S_SSSHOOT7 }, /* S_SSSHOOT6 */
    { 0, 186, 10, 0, 0, S_SSSHOOT8 }, /* S_SSSHOOT7 */
    { 0, 185, 10, 0, t_shoot, S_SSSHOOT9 }, /* S_SSSHOOT8 */
    { 0, 186, 10, 0, 0, S_SSCHASE1 }, /* S_SSSHOOT9 */
    { 1, 146, 10, t_chase, 0, S_SSCHASE1S }, /* S_SSCHASE1 */
    { 1, 146, 3, 0, 0, S_SSCHASE2 }, /* S_SSCHASE1S */
    { 1, 154, 8, t_chase, 0, S_SSCHASE3 }, /* S_SSCHASE2 */
    { 1, 162, 10, t_chase, 0, S_SSCHASE3S }, /* S_SSCHASE3 */
    { 1, 162, 3, 0, 0, S_SSCHASE4 }, /* S_SSCHASE3S */
    { 1, 170, 8, t_chase, 0, S_SSCHASE1 }, /* S_SSCHASE4 */
    { 0, 179, 15, 0, a_deathscream, S_SSDIE2 }, /* S_SSDIE1 */
    { 0, 180, 15, 0, 0, S_SSDIE3 }, /* S_SSDIE2 */
    { 0, 181, 15, 0, 0, S_SSDIE4 }, /* S_SSDIE3 */
    { 0, 183, 0, 0, 0, S_SSDIE4 }, /* S_SSDIE4 */
    { 0, 296, 0, t_stand, 0, S_BOSSSTAND }, /* S_BOSSSTAND */
    { 0, 296, 10, t_chase, 0, S_BOSSCHASE1S }, /* S_BOSSCHASE1 */
    { 0, 296, 3, 0, 0, S_BOSSCHASE2 }, /* S_BOSSCHASE1S */
    { 0, 297, 8, t_chase, 0, S_BOSSCHASE3 }, /* S_BOSSCHASE2 */
    { 0, 298, 10, t_chase, 0, S_BOSSCHASE3S }, /* S_BOSSCHASE3 */
    { 0, 298, 3, 0, 0, S_BOSSCHASE4 }, /* S_BOSSCHASE3S */
    { 0, 299, 8, t_chase, 0, S_BOSSCHASE1 }, /* S_BOSSCHASE4 */
    { 0, 304, 15, 0, a_deathscream, S_BOSSDIE2 }, /* S_BOSSDIE1 */
    { 0, 305, 15, 0, 0, S_BOSSDIE3 }, /* S_BOSSDIE2 */
    { 0, 306, 15, 0, 0, S_BOSSDIE4 }, /* S_BOSSDIE3 */
    { 0, 303, 0, 0, 0, S_BOSSDIE4 }, /* S_BOSSDIE4 */
    { 0, 300, 30, 0, 0, S_BOSSSHOOT2 }, /* S_BOSSSHOOT1 */
    { 0, 301, 10, 0, t_shoot, S_BOSSSHOOT3 }, /* S_BOSSSHOOT2 */
    { 0, 302, 10, 0, t_shoot, S_BOSSSHOOT4 }, /* S_BOSSSHOOT3 */
    { 0, 301, 10, 0, t_shoot, S_BOSSSHOOT5 }, /* S_BOSSSHOOT4 */
    { 0, 302, 10, 0, t_shoot, S_BOSSSHOOT6 }, /* S_BOSSSHOOT5 */
    { 0, 301, 10, 0, t_shoot, S_BOSSSHOOT7 }, /* S_BOSSSHOOT6 */
    { 0, 302, 10, 0, t_shoot, S_BOSSSHOOT8 }, /* S_BOSSSHOOT7 */
    { 0, 300, 10, 0, 0, S_BOSSCHASE1 }, /* S_BOSSSHOOT8 */
};
