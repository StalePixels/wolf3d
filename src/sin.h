/* sin.h: sine of an angle from TBL_SIN (wolf.h), for code in any bank:
 * each file that includes it gets its own copy.
 */
#ifndef SIN_H
#define SIN_H

#include <stdint.h>
#include "wolf.h"

/* 1.14 sine of a, 1024 steps a turn. */
static int16_t sin_a(uint16_t a)
{
    uint8_t i = (uint8_t)a;

    switch ((a >> 8) & 3) {
    case 0:
        return TBL_SIN[i];
    case 1:
        return TBL_SIN[256 - i];
    case 2:
        return -TBL_SIN[i];
    default:
        return -TBL_SIN[256 - i];
    }
}

#endif
