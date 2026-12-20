/* mus: the music player, on the three AY chips of the TurboSound Next.
 *
 * The load bank converts a song of AUDIOT.WL1 into a stream of AY register
 * changes, one group of changes a frame, in pages from mus_cache[song] on
 * (load/song.c).
 * The frame interrupt (frame.c) calls mus_frame, which writes the changes
 * of the frame that has come. The stream:
 *
 *   0x00-0x0F r, v  write v to AY register r of the selected chip
 *   0x10-0x12       select AY chip 0-2 (port 0xFFFD 0xFF, 0xFE, 0xFD)
 *   0x7E            go on at the start of the next page
 *   0x7F            the end of the song: back to its start
 *   0x80-0xFF       the end of this frame's changes; the next group
 *                   comes b - 0x7F frames later
 *
 * mus_frame maps the stream's page in MMU7 and puts the old page back.
 *
 * Links in main memory: the frame interrupt calls it while any bank is
 * mapped.
 */
#include <stdint.h>
#include <arch/zxn.h>

#include "wolf.h"

#define MUS_IDLE        0
#define MUS_PLAY        1
#define MUS_QUIET       2       /* the volumes go to 0 at the next frame */

#define STREAM          ((const uint8_t *)0xE000)

uint8_t mus_ok;
uint8_t mus_req;
uint8_t mus_cache[LASTMUSIC];
volatile uint8_t mus_state;
uint8_t mus_first;
uint8_t mus_page;
const uint8_t *mus_ptr;
uint8_t mus_wait;

static void quiet(void)
{
    uint8_t chip, r;

    for (chip = 0; chip < 3; ++chip) {
        IO_FFFD = 0xFF - chip;
        for (r = 8; r < 11; ++r) {
            IO_FFFD = r;
            IO_BFFD = 0;
        }
    }
}

void mus_frame(void)
{
    const uint8_t *p;
    uint8_t b, old7;

    if (mus_state != MUS_PLAY) {
        if (mus_state == MUS_QUIET) {
            quiet();
            mus_state = MUS_IDLE;
        }
        return;
    }
    if (--mus_wait)
        return;
    old7 = ZXN_READ_REG(0x57);
    ZXN_WRITE_MMU7(mus_page);
    p = mus_ptr;
    for (;;) {
        b = *p++;
        if (b < 0x10) {
            IO_FFFD = b;
            IO_BFFD = *p++;
        } else if (b < 0x7E) {
            IO_FFFD = 0xFF - (b & 3);
        } else if (b == 0x7E) {
            ZXN_WRITE_MMU7(++mus_page);
            p = STREAM;
        } else if (b == 0x7F) {
            mus_page = mus_first;
            ZXN_WRITE_MMU7(mus_first);
            p = STREAM;
        } else {
            mus_wait = b - 0x7F;
            break;
        }
    }
    mus_ptr = p;
    ZXN_NEXTREGA(0x57, old7);
}

/* Plays song from its start, when it is converted. */
void mus_start(uint8_t song)
{
    uint8_t first = mus_cache[song];

    mus_stop();
    if (!first || first == MUS_NONE)
        return;
    mus_state = MUS_IDLE;
    mus_first = first;
    mus_page = first;
    mus_ptr = STREAM;
    mus_wait = 1;
    mus_state = MUS_PLAY;
}

/* Stops the song; the next frame interrupt sets the volumes to 0. */
void mus_stop(void)
{
    if (mus_state == MUS_PLAY)
        mus_state = MUS_QUIET;
}
