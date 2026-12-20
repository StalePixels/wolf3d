/* state.c: the variables that main memory and the code banks share. They
 * link in main memory, at 0x6000 (zpragma.inc), so every bank reaches them.
 */
#include <stdint.h>

#include "file/file.h"
#include "wolf.h"

volatile uint8_t wl_status;
uint8_t wl_err_file;
uint8_t wl_errno;
uint16_t wl_chunk512[663];
uint16_t wl_spr_start, wl_snd_start;
uint8_t wl_mapon;
uint16_t wl_rlew_tag;
uint32_t wl_map_offs[10];
uint8_t wl_ceiling;
uint8_t wl_floor;

uint16_t player_x, player_y;
uint16_t player_ang;

door_t doors[MAXDOORS];
uint8_t door_count;

uint16_t pwall_state;
uint8_t pwall_x, pwall_y, pwall_dir, pwall_pos;

uint8_t gs_keys;
uint16_t gs_secretcount, gs_secrettotal;
uint8_t wl_playstate;
uint8_t wl_tics;

actor_t actors[MAXACTORS];
uint8_t actor_count;
uint16_t gs_killcount, gs_killtotal;
uint16_t gs_treasurecount, gs_treasuretotal;
uint8_t gs_difficulty = 2;
int16_t gs_health;
uint8_t gs_ammo, gs_lives;
uint32_t gs_score, gs_nextextra;
uint8_t gs_weapon, gs_bestweapon, gs_chosenweapon;
uint8_t gs_weaponframe;
uint8_t gs_hud_dirty;
uint8_t gs_face;
uint8_t wl_snd_req = 0xFF;

uint8_t wl_shadow;

/* The file maps: every file shares the one map page (file.md, "Fast reads
   of any file"). The pages array and the maps stay here, below 0xC000. */
const uint8_t fmap_pages[1] = { FMAP_PAGE };
sp_file_map_t fmap_vswap;
sp_file_map_t fmap_maps;
sp_file_map_t fmap_vga;
sp_file_map_t fmap_audio;
