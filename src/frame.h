/* frame: the frame interrupt.
 *
 * frame_init starts hardware IM2 with the frame interrupt (sp_irq_im2_on).
 * The handler adds 1 to frame_count and runs the music player (mus_frame).
 * It links in main memory: it runs while any bank is mapped.
 */
#ifndef FRAME_H
#define FRAME_H

#include <stdint.h>

extern volatile uint16_t frame_count;

/* Interrupts are enabled when it returns. */
void frame_init(void);

#endif
