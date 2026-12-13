/*
 * timeutil.h - Monotonic time and delay helpers.
 */

#ifndef QNX_SDV_TIMEUTIL_H
#define QNX_SDV_TIMEUTIL_H

#include <stdint.h>

uint64_t now_us(void);

void delay_us(unsigned int us);
void delay_ms(unsigned int ms);

/* Sleep until the next fixed-rate period boundary. */
void wait_period(uint64_t *next, unsigned int period);

unsigned int remaining_seconds(uint64_t until, uint64_t now);

#endif /* QNX_SDV_TIMEUTIL_H */
