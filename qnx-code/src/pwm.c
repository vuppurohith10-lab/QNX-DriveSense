/* Software PWM: GPIO18 only, no PWM peripheral or clock mapping.
 * Same scheme as the working single-file driver: set direction, raise ENA
 * under state_lock, sleep for the HIGH time, drop ENA, sleep the LOW time. */
#include <stdint.h>
#include <stdatomic.h>
#include "config.h"
#include "gpio.h"
#include "pwm.h"
#include "shared.h"
#include "timeutil.h"

/* Only the motor worker (or exclusive bench test) accesses this deadline. */
static uint64_t high_until;

#if SDV_PWM_QUIET_DURING_RANGE
static atomic_bool ranging = ATOMIC_VAR_INIT(false);
#define RANGING() atomic_load_explicit(&ranging, memory_order_acquire)
#else
#define RANGING() 0
#endif

int pwm_init(void) { gpio_motor_enable(0); return 0; }
void pwm_stop(void) { gpio_motor_enable(0); }
void pwm_release(void) { pwm_stop(); }

void pwm_range_begin(void)
{
#if SDV_PWM_QUIET_DURING_RANGE
    pthread_mutex_lock(&state_lock);
    atomic_store_explicit(&ranging, true, memory_order_release);
    pwm_stop();
    pthread_mutex_unlock(&state_lock);
#endif
}

void pwm_range_end(void)
{
#if SDV_PWM_QUIET_DURING_RANGE
    atomic_store_explicit(&ranging, false, memory_order_release);
#endif
}

/* Caller holds state_lock, so a sensor/sign stop cannot race the rising edge. */
void pwm_submit(unsigned duty)
{
    pwm_stop();
    high_until = 0;
    if (!running || RANGING() || !duty || duty > SDV_MAX_MOTOR_DUTY) return;
    gpio_motor_forward();
    high_until = now_us() + SDV_PWM_PERIOD_US * duty / 100u;
    gpio_motor_enable(1);
}

/* Called outside state_lock. Sleeps through most of the HIGH time (so the
 * ultrasonic thread is not starved) and spins only the last millisecond.
 * Never reasserts HIGH, including after an asynchronous stop. */
void pwm_finish(void)
{
    if (high_until) {
        uint64_t n = now_us();
        if (running && !RANGING() && n + 1500 < high_until)
            delay_us((unsigned)(high_until - n - 1000));
        while (running && !RANGING() && now_us() < high_until) {}
    }
    pwm_stop();
    high_until = 0;
}
