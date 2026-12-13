/*
 * timeutil.c - Monotonic time and delay helpers.
 */

#include <errno.h>
#include <time.h>
#include <stdlib.h>
#include "gpio.h"

#include "shared.h"
#include "timeutil.h"

uint64_t now_us(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0) {
        gpio_emergency_off();
        _Exit(EXIT_FAILURE);
    }

    return (uint64_t)ts.tv_sec * 1000000ULL +
           (uint64_t)ts.tv_nsec / 1000ULL;
}

void delay_us(unsigned int us)
{
    if (us == 0)
        return;

    struct timespec ts;

    do {
        unsigned chunk = us > 20000U ? 20000U : us;
        ts.tv_sec = 0;
        ts.tv_nsec = (long)chunk * 1000L;
        while (nanosleep(&ts, &ts) == -1 && errno == EINTR && running) {}
        us -= chunk;
    } while (us && running);
}

void delay_ms(unsigned int ms)
{
    delay_us(ms * 1000U);
}

void wait_period(
    uint64_t *next,
    unsigned int period)
{
    if (!period) return;
    *next += period;
    const uint64_t now = now_us();
    if (*next <= now)
        *next += ((now - *next) / period + 1) * period;
    struct timespec deadline = {
        .tv_sec = (time_t)(*next / 1000000ULL),
        .tv_nsec = (long)((*next % 1000000ULL) * 1000ULL)
    };
    while (running && clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL) == EINTR)
        continue;
}

unsigned int remaining_seconds(
    uint64_t until,
    uint64_t now)
{
    if (until <= now)
        return 0;

    return (unsigned int)(
        (until - now + 999999ULL) / 1000000ULL
    );
}
