/*
 * control.c - Vehicle decision controller (mode, state, action, LEDs).
 */

#include <stdio.h>
#include <string.h>

#include "config.h"
#include "sdv_log.h"
#include "control.h"
#include "gpio.h"
#include "motor.h"
#include "safety.h"
#include "shared.h"
#include "timeutil.h"
#include "traffic_sign.h"

void describe_vehicle(VehicleData *d, bool ready, uint64_t now)
{
    int duty =
        calculate_safe_duty(d, now);

    if (!ready)
        duty = 0;

    const char *mode = "NORMAL";
    const char *state = "CLEAR";
    const char *action = "NORMAL DRIVE";

    unsigned int timer = 0;

    bool valid =
        distance_is_valid(d, now);

    float distance =
        safety_distance(d);

    const TrafficSign sign = active_sign(d, now);

    /* Highest safety restriction */

    if (!ready)
    {
        state = "INITIALIZING";
        action = "INITIALIZING";
    }
    else if (!valid)
    {
        state = "SENSOR_FAIL";
        action = "SENSOR FAIL";
    }
    else if (distance <= SDV_STOP_DISTANCE)
    {
        state = "OBSTACLE";
        action = "OBSTACLE STOP";
    }
    else if (!d->no_entry_latched && now < d->release_hold_until)
    {
        state = "RELEASE_WAIT";
        action = "NO ENTRY RELEASE WAIT";
        timer = (unsigned)((d->release_hold_until - now + 999999) / 1000000);
    }
    else
    {
        if (distance <= SDV_SLOW_DISTANCE)
        {
            state = "TRAFFIC";
            action = "ULTRA SLOW ZONE";
        }

        switch (sign)
        {
        case SIGN_NO_ENTRY:
            state = "NO_ENTRY";
            action = "NO ENTRY STOP";
            break;
        case SIGN_STOP:
            state = "STOP_SIGN";
            action = "STOP SIGN AHEAD";
            break;
        case SIGN_PEDESTRIAN:
            state = "PEDESTRIAN";
            action = "PEDESTRIAN AHEAD";
            break;
        case SIGN_SPEED_BUMP:
            state = "SPEED_BUMP";
            action = "SPEED BUMP AHEAD";
            break;
        case SIGN_SPEED_LIMIT:
            state = "SPEED_LIMIT";
            action = "SPEED LIMIT ACTIVE";
            break;
        default:
            break;
        }

        timer = sign_seconds(d, sign, now);
    }

    if (duty == 0)
        mode = "STOP";
    else if (duty < SDV_NORMAL_DUTY)
        mode = "SLOW";

    d->target_duty = duty;

    d->timer = timer;

    snprintf(d->mode, sizeof(d->mode), "%s", mode);

    snprintf(d->state, sizeof(d->state), "%s", state);

    snprintf(d->action, sizeof(d->action), "%s", action);

}

/* Producer holds state_lock. The monitor drains without doing I/O under it. */
static const char *notices[32];
static unsigned first, count, dropped;

static void queue_notice(const char *message)
{
    if (count == 32) { dropped++; return; }
    notices[(first + count++) % 32] = message;
}

void print_control_notices(void)
{
    const char *copy[32];
    pthread_mutex_lock(&state_lock);
    unsigned n = count, lost = dropped;
    for (unsigned i = 0; i < n; i++) copy[i] = notices[(first + i) % 32];
    first = (first + n) % 32;
    count = dropped = 0;
    pthread_mutex_unlock(&state_lock);
    for (unsigned i = 0; i < n; i++) sdv_log_notice(copy[i]);
    if (lost) fprintf(stderr, "Control notices dropped: %u\n", lost);
}

void control_vehicle(void)
{
    pthread_mutex_lock(&state_lock);
    uint64_t now = now_us();
    static int previous_online = -1; /* Single control-thread writer. */
    bool online = vehicle.frame_time && now >= vehicle.frame_time &&
                  now - vehicle.frame_time <= SDV_AI_TIMEOUT_US;
    bool feed_changed = previous_online != (int)online;
    previous_online = online;
    const char *release = NULL;
    if (atomic_exchange(&release_requested, 0))
    {
        if (!vehicle.no_entry_latched) release = "NO_ENTRY release: no active latch";
        else if (!system_ready) release = "NO_ENTRY release: controller initializing";
        else if (!online) release = "NO_ENTRY release: AI offline";
        else if (!distance_is_valid(&vehicle, now)) release = "NO_ENTRY release: range unavailable";
        else if (safety_distance(&vehicle) <= SDV_STOP_DISTANCE) release = "NO_ENTRY release: obstacle present";
        else if (now < vehicle.no_entry_seen ||
                 now - vehicle.no_entry_seen <= SDV_SIGN_ENCOUNTER_GAP_US)
            release = "NO_ENTRY release: NO_ENTRY seen recently";
        else
        {
            vehicle.release_hold_until = now + 3000000ULL;
            vehicle.no_entry_latched = false;
            release = "NO_ENTRY release: accepted, holding for three seconds";
        }
    }

    VehicleData decision = vehicle;
    describe_vehicle(&decision, system_ready, now);
    int duty = decision.target_duty;
    bool changed = vehicle.target_duty != duty ||
        strcmp(vehicle.state, decision.state) || strcmp(vehicle.action, decision.action);
    vehicle.target_duty = decision.target_duty;
    vehicle.timer = decision.timer;
    memcpy(vehicle.state, decision.state, sizeof(vehicle.state));
    memcpy(vehicle.mode, decision.mode, sizeof(vehicle.mode));
    memcpy(vehicle.action, decision.action, sizeof(vehicle.action));

    /* LED indication */

    if (duty == 0)
    {
        gpio_write(SDV_LED_RED, 1);
        gpio_write(SDV_LED_GREEN, 0);
        gpio_write(SDV_LED_BLUE, 0);

        motor_stop();
        vehicle.actual_duty = 0;
    }
    else if (duty < SDV_NORMAL_DUTY)
    {
        gpio_write(SDV_LED_RED, 0);
        gpio_write(SDV_LED_GREEN, 0);
        gpio_write(SDV_LED_BLUE, 1);
    }
    else
    {
        gpio_write(SDV_LED_RED, 0);
        gpio_write(SDV_LED_GREEN, 1);
        gpio_write(SDV_LED_BLUE, 0);
    }

    (void)changed; /* STATUS is periodic; event producer signals the queue. */

    if (release) queue_notice(release);
    if (feed_changed) queue_notice(online ? "AI feed online" : "AI feed offline");
    pthread_mutex_unlock(&state_lock);
}

