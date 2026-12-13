#include <stdio.h>
#include <sys/neutrino.h>
#include "config.h"
#include "motor.h"
#include "pwm.h"
#include "safety.h"
#include "shared.h"
#include "timeutil.h"

void motor_stop(void) { pwm_stop(); }

void disable_motor_locked(void)
{
    pwm_stop();
    vehicle.actual_duty = vehicle.target_duty = 0;
}

void *motor_thread(void *arg)
{
    (void)arg;
    /* Same I/O privilege request as the working single-file driver;
     * GPIO is memory-mapped so a refusal is reported, not fatal. */
    if (ThreadCtl(_NTO_TCTL_IO_LEVEL, (void *)_NTO_IO_LEVEL_1) == -1)
        perror("motor ThreadCtl");
    worker_online(W_MOTOR);
    printf("L298N SOFTWARE PWM: GPIO18, 100 Hz nominal, %d%% maximum\n", SDV_MAX_MOTOR_DUTY);
    uint64_t next = now_us();
    while (running) {
        pthread_mutex_lock(&state_lock);
        int duty = running && system_ready ? calculate_safe_duty(&vehicle, now_us()) : 0;
        pwm_submit((unsigned)duty);
        vehicle.actual_duty = duty;
        pthread_mutex_unlock(&state_lock);
        pwm_finish();
        wait_period(&next, SDV_PWM_PERIOD_US);
    }
    pthread_mutex_lock(&state_lock);
    disable_motor_locked();
    pthread_mutex_unlock(&state_lock);
    return NULL;
}

/* Explicit stationary bench test only; no autonomous workers are started. */
int motor_bench_test(void)
{
    const unsigned duty = SDV_MAX_MOTOR_DUTY;
    const uint64_t start = now_us();
    uint64_t next = start;
    unsigned submissions = 0;
    printf("BENCH ONLY: %u%% PWM for at most 2 seconds; Ctrl-C stops\n", duty);
    fflush(stdout);
    while (running && now_us() - start < 2000000ULL) {
        pwm_submit(duty);
        ++submissions;
        pwm_finish();
        wait_period(&next, SDV_PWM_PERIOD_US);
    }
    motor_stop();
    printf("BENCH STOP: %u PWM requests (not measured output)\n", submissions);
    fflush(stdout);
    return submissions == 0;
}
