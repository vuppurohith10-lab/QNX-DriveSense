/*
 * sonar_probe.c - Stand-alone HC-SR04 bench probe for QNX 8 / Raspberry Pi 4.
 *
 * Purpose: separate WIRING / SENSOR problems from problems in the full vehicle
 * application. It uses no threads, no IPC, no PWM and no motor pins. Stop the
 * vehicle controller first (it owns GPIO5/GPIO6).
 *
 *   usage: sonar_probe [trig_gpio echo_gpio [pings]]     (default 5 6 50)
 *
 * Per ping it prints how long ECHO took to rise after TRIG fell (a working
 * sensor rises ~0.3-1 ms later), the pulse width and the distance.
 *
 * Reading the result:
 *   - rise never seen, ECHO idle LOW  -> sensor not triggered/powered, TRIG or
 *                                        ECHO on the wrong pin, no 5 V, no GND.
 *   - ECHO idle HIGH                  -> ECHO shorted/pulled high, wrong pin.
 *   - rise seen but no fall in 30 ms  -> nothing in range (sensor reports ~38 ms).
 *   - OK pings here but NO_RISE in the full app -> integration/noise problem
 *                                        (motor supply, shared 5 V rail), not wiring.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
#include <sched.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <hw/inout.h>

#define GPIO_BASE 0xFE200000ULL
#define GPSET0 (0x1C / 4)
#define GPCLR0 (0x28 / 4)
#define GPLEV0 (0x34 / 4)

static volatile uint32_t *gp;

static uint64_t now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

static void mode(int pin, int out)
{
    unsigned reg = pin / 10, sh = (pin % 10) * 3;
    uint32_t v = gp[reg] & ~(7u << sh);
    gp[reg] = v | (out ? (1u << sh) : 0);
}
static int rd(int pin) { return (gp[GPLEV0] >> pin) & 1u; }

int main(int argc, char **argv)
{
    int trig = argc > 2 ? atoi(argv[1]) : 5;
    int echo = argc > 2 ? atoi(argv[2]) : 6;
    int pings = argc > 3 ? atoi(argv[3]) : 50;
    if (trig < 0 || trig > 27 || echo < 0 || echo > 27 || trig == echo || pings < 1) {
        fprintf(stderr, "usage: %s [trig_gpio echo_gpio [pings]]\n", argv[0]);
        return 2;
    }
    if (ThreadCtl(_NTO_TCTL_IO_LEVEL, (void *)_NTO_IO_LEVEL_1) == -1) {
        perror("ThreadCtl(IO_LEVEL)");
        return 1;
    }
    gp = mmap_device_memory(NULL, 4096, PROT_READ | PROT_WRITE | PROT_NOCACHE, 0, GPIO_BASE);
    if (gp == MAP_FAILED) { perror("mmap GPIO"); return 1; }

    struct sched_param sp = { .sched_priority = 31 };
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != 0)
        fprintf(stderr, "warning: SCHED_FIFO 31 not granted, timing will be noisier\n");

    gp[GPCLR0] = 1u << trig;
    mode(trig, 1);
    mode(echo, 0);
    printf("TRIG=GPIO%d ECHO=GPIO%d  idle ECHO level=%d (must be 0)\n", trig, echo, rd(echo));

    unsigned ok = 0, no_rise = 0, no_fall = 0, stuck = 0, range = 0;
    uint32_t min_w = ~0u, max_w = 0;
    for (int i = 0; i < pings; i++) {
        const char *res = "OK";
        uint64_t t0 = now_us();
        while (rd(echo) && now_us() - t0 < 30000) {}
        if (rd(echo)) { res = "STUCK_HIGH"; ++stuck; goto report; }

        gp[GPCLR0] = 1u << trig;
        { uint64_t s = now_us(); while (now_us() - s < 3) {} }   /* >=2 us LOW   */
        gp[GPSET0] = 1u << trig;
        { uint64_t s = now_us(); while (now_us() - s < 12) {} }  /* ~10-13 us HIGH */
        gp[GPCLR0] = 1u << trig;
        uint64_t tfall = now_us();

        uint64_t rise = 0;
        while (now_us() - tfall < 30000)
            if (rd(echo)) { rise = now_us(); break; }
        if (!rise) { res = "NO_RISE"; ++no_rise; goto report; }

        uint64_t last_high = rise, fall = 0;
        for (;;) {
            uint64_t before = now_us();
            int v = rd(echo);
            if (!v) { fall = now_us(); break; }
            last_high = before;
            if (before - rise >= 30000) break;
        }
        if (!fall) { res = "NO_FALL(nothing in range?)"; ++no_fall; goto report; }
        {
            uint32_t w = (uint32_t)(last_high - rise);
            double cm = w * 0.01715;
            if (cm < 2.0 || cm > 400.0) { res = "RANGE"; ++range; }
            else { ++ok; if (w < min_w) min_w = w; if (w > max_w) max_w = w; }
            printf("%3d  %-10s rise=%4lluus width=%5uus  %7.1f cm\n", i, res,
                   (unsigned long long)(rise - tfall), w, cm);
            goto next;
        }
report:
        printf("%3d  %s\n", i, res);
next:
        fflush(stdout);
        struct timespec gap = { 0, 100 * 1000000L };
        nanosleep(&gap, NULL);
    }
    printf("\nsummary: ok=%u no_rise=%u no_fall=%u stuck_high=%u range=%u of %d\n",
           ok, no_rise, no_fall, stuck, range, pings);
    if (ok) printf("width spread on good pings: %u..%u us\n", min_w, max_w);
    gp[GPCLR0] = 1u << trig;
    return ok ? 0 : 1;
}
