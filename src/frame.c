/* frame: see frame.h. */
#include <stdint.h>

#include "irq/irq.h"
#include "frame.h"
#include "wolf.h"

volatile uint16_t frame_count;

/* The 32-byte IM2 vector table goes in here, 32-byte aligned. */
static uint8_t vector_space[64];

static void frame_tick(void)
{
    ++frame_count;
    mus_frame();
}

void frame_init(void)
{
    sp_irq_im2_on((void *)(((uint16_t)vector_space + 31) & 0xFFE0), frame_tick);
}
