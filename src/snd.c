/* snd: Wolf's digitized sound effects (ID_SD.C SD_PlayDigitized, WL_MAIN.C
 * wolfdigimap), played from the VSWAP image in RAM by the framework's
 * sample player (sound/sound.h).
 *
 * VSWAP's last chunk lists each digitized sound: its first sound page and
 * its length. The pages of a sound follow each other in the file, so a
 * sound is one run of bytes of the image: 8-bit unsigned samples at 7042
 * Hz. They go to the Specdrum DAC port (0xFFDF, DACs A and D) at the
 * prescaler nearest to 7042 Hz, 124.
 *
 * One sound plays at a time; a new one replaces it. Other users of the
 * zxnDMA (the status bar, the sprite cache) call sp_snd_pause first and
 * sp_snd_resume after.
 *
 * Links in main memory: main.c calls it.
 */
#include <stdint.h>
#include <arch/zxn.h>

#include "sound/sound.h"
#include "wolf.h"

#define NUMDIGI         46
#define DIGI_RATE       7042

/* WL_MAIN.C wolfdigimap, for the sounds of AUDIOWL1.H that episode 1 has
   digitized: soundnames value, digitized sound number. */
static const uint8_t digimap[] = {
    SND_HALT, 0, SND_DOGBARK, 1, SND_CLOSEDOOR, 2, SND_OPENDOOR, 3,
    SND_ATKMACHINEGUN, 4, SND_ATKPISTOL, 5, SND_ATKGATLING, 6, SND_SCHUTZAD, 7,
    SND_GUTENTAG, 8, SND_MUTTI, 9, SND_BOSSFIRE, 10, SND_SSFIRE, 11,
    SND_DEATHSCREAM1, 12, SND_DEATHSCREAM2, 13, SND_DEATHSCREAM3, 13,
    SND_TAKEDAMAGE, 14, SND_PUSHWALL, 15, SND_DOGDEATH, 16, SND_LEBEN, 20,
    SND_NAZIFIRE, 21, SND_SLURPIE, 22,
};

static uint32_t digi_start[NUMDIGI];    /* physical address */
static uint16_t digi_len[NUMDIGI];

/* Reads the sound list from the VSWAP image (chunk wl_snd_start + its
   pages, the last chunk). MMU0 is used for the read and left to the
   caller. */
void snd_init(void)
{
    const uint16_t *info;
    uint16_t pos = wl_chunk512[662], page;
    uint8_t i;

    ZXN_WRITE_MMU0(VSWAP_PAGE + (pos >> 4));
    ZXN_WRITE_MMU1(VSWAP_PAGE + (pos >> 4) + 1);
    info = (const uint16_t *)(wl_lvl + ((pos & 15) << 9));
    for (i = 0; i < NUMDIGI; ++i) {
        page = info[i * 2];
        digi_len[i] = info[i * 2 + 1];
        pos = wl_chunk512[wl_snd_start + page];
        digi_start[i] = 0x40000UL + (uint32_t)VSWAP_PAGE * 0x2000UL + (uint32_t)pos * 512;
        if (!pos)
            digi_len[i] = 0;
    }
    sp_snd_init(0xFF00 | __IO_DAC_SPECDRUM, SP_SND_PRESCALER(DIGI_RATE));
}

/* Plays the sound of soundnames value snd, when episode 1 has it
   digitized. */
void snd_play(uint8_t snd)
{
    uint8_t i, d = 0xFF;

    for (i = 0; i < sizeof digimap; i += 2)
        if (digimap[i] == snd) {
            d = digimap[i + 1];
            break;
        }
    if (d == 0xFF || !digi_len[d])
        return;
    sp_snd_play(digi_start[d], digi_len[d]);
}
