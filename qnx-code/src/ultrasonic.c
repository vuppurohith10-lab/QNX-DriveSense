/*
 * ultrasonic.c - Continuous HC-SR04 sampling for QNX 8 on Raspberry Pi 4.
 *
 * Uses the working user's 30ms rise/fall transition polling approach. PWM is
 * forced LOW during the measurement and the sonar worker has higher RT priority
 * than PWM. Busy polling can still be interrupted by the kernel/other drivers;
 * a late falling edge must never be mistaken for a distant obstacle.
 *
 * Missing echoes cause an immediate fail-closed stop, not a made-up 999cm
 * distance. Sampling resumes automatically every ~70ms after the attempt.
 */

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <sys/neutrino.h>

#include "config.h"
#include "control_ipc.h"
#include "gpio.h"
#include "motor.h"
#include "pwm.h"
#include "safety.h"
#include "shared.h"
#include "timeutil.h"
#include "ultrasonic.h"

typedef enum {
    ECHO_OK = 0,
    ECHO_STUCK_HIGH,
    ECHO_NO_RISE,
    ECHO_NO_FALL,
    ECHO_TIMING,
    ECHO_RANGE,
    ECHO_TRIGGER
} EchoError;

static const char *const echo_names[] = {
    "OK", "STUCK_HIGH", "NO_RISE", "NO_FALL", "TIMING", "RANGE", "TRIGGER"
};

const char *ultrasonic_error_name(uint8_t code)
{
    return code < sizeof(echo_names) / sizeof(echo_names[0]) ?
           echo_names[code] : "UNKNOWN";
}

typedef struct {
    uint32_t high_width_us; /* conservative duration observed HIGH */
    uint32_t max_poll_gap_us;
    uint32_t rise_us;       /* TRIG fall -> first observed ECHO HIGH */
    uint64_t observed_us; /* completed ECHO falling-edge time */
} EchoMeasurement;

static void record_gap(uint64_t *previous, uint64_t now, uint64_t *maximum)
{
    if (now >= *previous && now - *previous > *maximum)
        *maximum = now - *previous;
    *previous = now;
}

/* Poll for a line level with a wall-clock timeout, not a fragile maximum gap.
 * A delayed rising-edge observation underestimates rather than exaggerates
 * distance; the falling transition is bounded separately below. */
static EchoError wait_for_level(int desired, uint64_t begin,
                                uint64_t timeout_us, EchoError timed_out,
                                uint64_t *seen_at, uint64_t *max_gap)
{
    uint64_t previous = begin;
    while (running) {
        /* BRACKET the GPIO read. When the CPU is preempted between a
         * successful HIGH read and its timestamp, AFTER is the conservative
         * time for the first observed HIGH. */
        const uint64_t before = now_us();
        const int value = gpio_read(SDV_ECHO_PIN);
        const uint64_t after = now_us();
        if (before < previous || after < before || after < begin)
            return ECHO_TIMING;
        record_gap(&previous, after, max_gap);
        /* Test the level BEFORE the timeout: a late poll that did see the
         * edge must not be thrown away as a timeout. */
        if (value == desired) { *seen_at = after; return ECHO_OK; }
        if (after - begin >= timeout_us) return timed_out;
    }
    return ECHO_TIMING;
}

/* A GPIO read at first_high proves the echo was HIGH at that instant.
 * Every further HIGH read advances last_high using its *earliest* time.
 * When LOW is seen, the true echo width is AT LEAST last_high-first_high,
 * even if QNX preempts the thread immediately after reading the GPIO.
 * Using the first LOW timestamp instead would overestimate distance.
 * If the thread was not scheduled long enough to observe two HIGH points,
 * reject rather than claim a clear road. */
static EchoError measure_high(uint64_t first_high, uint64_t *fall,
                              uint64_t *width, uint64_t *max_gap)
{
    uint64_t previous = first_high;
    uint64_t last_high = first_high;
    while (running) {
        const uint64_t before = now_us();
        const int value = gpio_read(SDV_ECHO_PIN);
        const uint64_t after = now_us();
        if (before < previous || after < before || after < first_high)
            return ECHO_TIMING;
        record_gap(&previous, after, max_gap);
        if (!value) {
            *fall = after;
            *width = last_high > first_high ? last_high - first_high : 0;
            return ECHO_OK;
        }
        if (after - first_high >= SDV_ECHO_FALL_TIMEOUT_US)
            return ECHO_NO_FALL;
        /* BEFORE the GPIO read <= actual HIGH observation time. Unlike
         * AFTER, it cannot turn a scheduling delay into a false long echo. */
        if (before > last_high) last_high = before;
    }
    return ECHO_TIMING;
}

/* Physically plausible 2..400cm return; using 343m/s gives 0.01715cm/us.
 * The filtered output uses 60% of the newest valid reading and 40% prior.
 * Safety uses min(raw, filtered) so a near obstacle is not hidden by lag. */
static double get_distance(EchoError *error, EchoMeasurement *measurement)
{
    uint64_t idle = 0, first_high = 0, fall = 0, width = 0, max_gap = 0;
    *measurement = (EchoMeasurement){0};
    gpio_write(SDV_TRIG, 0);
    const uint64_t idle_start = now_us();
    *error = wait_for_level(0, idle_start, SDV_ECHO_IDLE_TIMEOUT_US,
                             ECHO_STUCK_HIGH, &idle, &max_gap);
    if (*error != ECHO_OK) return 0;

    if (nanospin_ns(2000) != 0) {
        *error = ECHO_TRIGGER;
        return 0;
    }
    const uint64_t trigger_start = now_us();
    gpio_write(SDV_TRIG, 1);
    const int rc = nanospin_ns(12000);
    gpio_write(SDV_TRIG, 0); /* always return TRIG LOW */
    const uint64_t trigger_end = now_us();
    if (rc != 0 || trigger_end < trigger_start ||
        trigger_end - trigger_start < 10 ||
        trigger_end - trigger_start > SDV_ECHO_TRIGGER_MAX_US) {
        *error = ECHO_TRIGGER;
        return 0;
    }

    max_gap = 0; /* don't count the intentional TRIG busy spin */
    *error = wait_for_level(1, trigger_end, SDV_ECHO_RISE_TIMEOUT_US,
                             ECHO_NO_RISE, &first_high, &max_gap);
    if (*error != ECHO_OK) {
        measurement->max_poll_gap_us = max_gap > UINT32_MAX ? UINT32_MAX : (uint32_t)max_gap;
        return 0;
    }

    measurement->rise_us = first_high > trigger_end ?
                           (uint32_t)(first_high - trigger_end) : 0;
    *error = measure_high(first_high, &fall, &width, &max_gap);
    measurement->max_poll_gap_us = max_gap > UINT32_MAX ? UINT32_MAX : (uint32_t)max_gap;
    if (*error != ECHO_OK) return 0;

    const double cm = (double)width * 0.01715;
    if (cm < 2.0 || cm > 400.0) {
        *error = ECHO_RANGE;
        return 0;
    }
    measurement->observed_us = fall;
    measurement->high_width_us = (uint32_t)width;
    return cm;
}

/* Range samples must be committed in IPC arrival order. Never retain a
 * VALID flag for an untrusted sample. Keep last numeric values only for
 * troubleshooting (CLI VALID:0, TFT NO ECHO); they cannot authorize motion. */
void apply_range(const RangeSample *sample)
{
    static double filtered;
    static unsigned good;
    const uint64_t observed = sample->observed_us;
    const double raw = sample->raw_cm;
    pthread_mutex_lock(&state_lock);

    const uint64_t published = now_us();
    if (observed && observed > vehicle.range_reject_before &&
        published >= observed && published - observed <= SDV_SENSOR_STALE_US &&
        raw >= 2.0 && raw <= 400.0)
    {
        if (!vehicle.distance_time || published - vehicle.distance_time > SDV_SENSOR_STALE_US)
            good = 0;
        filtered = good ? 0.40 * filtered + 0.60 * raw : raw;
        if (good < 2) good++;
        vehicle.raw_distance = (float)raw;
        vehicle.distance = (float)filtered;
        vehicle.distance_time = observed;
        vehicle.distance_valid = good >= 2;
        vehicle.echo_miss_streak = 0;

        const int limit = calculate_safe_duty(&vehicle, published);
        if (!limit) disable_motor_locked();
        else if (vehicle.actual_duty > limit) {
            motor_stop();
            vehicle.actual_duty = 0;
        }
    }
    else
    {
        vehicle.echo_faults++;
        vehicle.echo_miss_streak++;
        /* A single missed ping is normal for an HC-SR04. Keep the previous
         * good reading while it is still fresh and the streak is short; the
         * staleness limit in distance_is_valid() remains the hard stop. */
        const bool hold = vehicle.distance_valid &&
                          vehicle.echo_miss_streak <= SDV_ECHO_MISS_TOLERANCE &&
                          vehicle.distance_time &&
                          published >= vehicle.distance_time &&
                          published - vehicle.distance_time <= SDV_SENSOR_STALE_US;
        if (!hold) {
            good = 0;
            filtered = 0;
            vehicle.distance_valid = false;
            vehicle.distance_time = 0;
            /* Preserve last numerical measurement for CLI, but mark INVALID.
             * safety.c denies motion regardless of the stored values. */
            disable_motor_locked();
        }
    }
    pthread_mutex_unlock(&state_lock);
}

void *ultrasonic_thread(void *arg)
{
    (void)arg;
    if (ThreadCtl(_NTO_TCTL_IO_LEVEL, (void *)_NTO_IO_LEVEL_1) == -1) {
        perror("ultrasonic I/O privilege failure");
        gpio_emergency_off();
        running = 0;
        return (void *)1;
    }
    while (running && !(atomic_load(&online_workers) & W_CONTROL)) delay_ms(1);
    worker_online(W_SENSOR);

    EchoError previous = ECHO_OK;
    unsigned ipc_failures = 0;
    while (running) {
        EchoError error = ECHO_TIMING;
        EchoMeasurement measurement = {0};
        pwm_range_begin();
        const double raw = get_distance(&error, &measurement);

        pthread_mutex_lock(&state_lock);
        ++vehicle.echo_attempts;
        vehicle.echo_last_error = (uint8_t)error;
        vehicle.echo_width_us = measurement.high_width_us;
        vehicle.echo_max_gap_us = measurement.max_poll_gap_us;
        if (measurement.rise_us) vehicle.echo_rise_us = measurement.rise_us;
        if (error == ECHO_OK) ++vehicle.echo_good_samples;
        if (measurement.max_poll_gap_us > SDV_ECHO_MAX_POLL_GAP_US)
            ++vehicle.echo_slow_polls;
        switch (error) {
        case ECHO_TIMING: ++vehicle.echo_timing_faults; break;
        case ECHO_TRIGGER: ++vehicle.echo_trigger_faults; break;
        case ECHO_STUCK_HIGH: ++vehicle.echo_stuck_high; break;
        case ECHO_NO_RISE: ++vehicle.echo_no_rise; break;
        case ECHO_NO_FALL: ++vehicle.echo_no_fall; break;
        case ECHO_RANGE: ++vehicle.echo_range_faults; break;
        case ECHO_OK: break;
        }
        pthread_mutex_unlock(&state_lock);

        RangeSample sample = { .observed_us = measurement.observed_us, .raw_cm = raw };
        if (send_range(&sample) < 0) {
            if (!running) { pwm_range_end(); break; }
            pthread_mutex_lock(&state_lock);
            vehicle.range_reject_before = now_us();
            vehicle.distance_valid = false;
            vehicle.distance_time = 0;
            disable_motor_locked();
            pthread_mutex_unlock(&state_lock);
            pwm_range_end();
            if (++ipc_failures >= 3) {
                gpio_emergency_off();
                running = 0;
                return (void *)1;
            }
            delay_us(SDV_SENSOR_PERIOD_US);
            continue;
        }
        /* The reply means the control worker applied this range before PWM
         * can raise ENA again. */
        pwm_range_end();
        ipc_failures = 0;
        if (error != previous) {
            fprintf(stderr, "Ultrasonic: %s\n", ultrasonic_error_name((uint8_t)error));
            previous = error;
        }
        delay_us(SDV_SENSOR_PERIOD_US); /* >60ms ping separation */
    }
    return NULL;
}
