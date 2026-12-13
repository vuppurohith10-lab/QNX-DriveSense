/*
 * traffic_sign.c - Applies detected traffic signs to the vehicle state.
 */

#include <stdio.h>

#include "bluetooth.h"
#include "config.h"
#include "gpio.h"
#include "motor.h"
#include "safety.h"
#include "shared.h"
#include "sign_parser.h"
#include "timeutil.h"
#include "traffic_sign.h"

void apply_traffic_sign(
    TrafficSign sign,
    float confidence,
    bool trigger)
{
    if (sign <= SIGN_NONE || sign >= SIGN_COUNT)
        return;

    pthread_mutex_lock(&state_lock);

    uint64_t now = now_us();

    bool new_action = false;
    uint64_t expires_at = 0;

    /* Record the latest detection for terminal monitoring */

    vehicle.detected_sign = sign;

    snprintf(vehicle.sign, sizeof(vehicle.sign), "%s", sign_name(sign));

    vehicle.confidence = confidence;
    vehicle.sign_confidence[sign] = confidence;
    vehicle.sign_time = now;

    if (trigger)
    {
        switch (sign)
        {
        case SIGN_NO_ENTRY:

            new_action = !vehicle.no_entry_latched;

            vehicle.no_entry_seen = now;
            vehicle.no_entry_latched = true;
            disable_motor_locked();
            gpio_write(SDV_LED_RED, 1);
            gpio_write(SDV_LED_GREEN, 0);
            gpio_write(SDV_LED_BLUE, 0);

            break;

        case SIGN_PEDESTRIAN:

            new_action = now >= vehicle.pedestrian_until;

            vehicle.pedestrian_until =
                now + SDV_PEDESTRIAN_TIME_US;
            expires_at = vehicle.pedestrian_until;

            break;

        case SIGN_SPEED_BUMP:

            if (now >= vehicle.bump_until)
            {
                vehicle.bump_start = now;

                vehicle.bump_until =
                    now + SDV_SPEED_BUMP_TIME_US;
                expires_at = vehicle.bump_until;

                /* Never start below the bump minimum,
                 * or a stationary car stays stopped. */

                vehicle.bump_start_duty =
                    vehicle.actual_duty > SDV_SPEED_BUMP_MIN_DUTY ?
                    vehicle.actual_duty : SDV_SPEED_BUMP_MIN_DUTY;

                new_action = true;
            }

            break;

        case SIGN_STOP:

            if (now >= vehicle.stop_until)
            {
                vehicle.stop_until = now + SDV_STOP_HOLD_TIME_US;
                expires_at = vehicle.stop_until;
                disable_motor_locked();
                new_action = true;
            }

            break;

        case SIGN_SPEED_LIMIT:

            new_action = now >= vehicle.speed_limit_until;
            vehicle.speed_limit_until = now + SDV_SPEED_LIMIT_TIME_US;
            expires_at = vehicle.speed_limit_until;

            break;

        default:

            break;
        }
    }

    const int limit = calculate_safe_duty(&vehicle, now);
    if (vehicle.actual_duty > limit)
    {
        motor_stop();
        vehicle.actual_duty = 0;
    }

    if (new_action || (trigger && (sign == SIGN_PEDESTRIAN || sign == SIGN_SPEED_LIMIT)))
        queue_sign_event(sign_name(sign), confidence, expires_at);

    pthread_mutex_unlock(&state_lock);

    if (new_action)
    {
        printf("AI EVENT: %s | CONF: %.2f\n", sign_name(sign), confidence);

        fflush(stdout);
    }
}

TrafficSign active_sign(const VehicleData *d, uint64_t now)
{
    if (d->no_entry_latched)
        return SIGN_NO_ENTRY;
    if (now < d->stop_until)
        return SIGN_STOP;
    if (now < d->pedestrian_until)
        return SIGN_PEDESTRIAN;
    if (now < d->bump_until)
        return SIGN_SPEED_BUMP;
    if (now < d->speed_limit_until)
        return SIGN_SPEED_LIMIT;
    return SIGN_NONE;
}

unsigned int sign_seconds(
    const VehicleData *d,
    TrafficSign sign,
    uint64_t now)
{
    switch (sign)
    {
    case SIGN_STOP:
        return remaining_seconds(d->stop_until, now);
    case SIGN_PEDESTRIAN:
        return remaining_seconds(d->pedestrian_until, now);
    case SIGN_SPEED_BUMP:
        return remaining_seconds(d->bump_until, now);
    case SIGN_SPEED_LIMIT:
        return remaining_seconds(d->speed_limit_until, now);
    default:
        return 0;
    }
}
