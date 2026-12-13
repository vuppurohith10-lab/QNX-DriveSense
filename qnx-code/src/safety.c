/*
 * safety.c - Distance validation and the central motor duty limiter.
 */

#include "config.h"
#include "safety.h"

bool distance_is_valid(
    const VehicleData *d,
    uint64_t now)
{
    return d->distance_valid &&
           d->raw_distance > 0.0f && d->raw_distance <= 400.0f &&
           d->distance > 0.0f && d->distance <= 400.0f &&
           d->distance_time != 0 &&
           now >= d->distance_time &&
           now - d->distance_time <= SDV_SENSOR_STALE_US;
}

float safety_distance(
    const VehicleData *d)
{
    return d->raw_distance < d->distance ?
           d->raw_distance : d->distance;
}

/*
 * Motor duty limiter.
 * Every duty value passes through this function, so no
 * sign action or acceleration logic can exceed SDV_MAX_MOTOR_DUTY.
 */

static int clamp_motor_duty(int duty)
{
    if (duty < 0)
        return 0;

    if (duty > SDV_MAX_MOTOR_DUTY)
        return SDV_MAX_MOTOR_DUTY;

    return duty;
}

int calculate_safe_duty(
    const VehicleData *d,
    uint64_t now)
{
    int duty = SDV_NORMAL_DUTY;

    if (!distance_is_valid(d, now))
        return 0;

    float distance = safety_distance(d);

    if (distance <= SDV_STOP_DISTANCE)
        return 0;

    if (d->no_entry_latched || now < d->release_hold_until)
        return 0;

    if (now < d->stop_until)
        return 0;

    /* Ultrasonic slow zone */

    if (distance <= SDV_SLOW_DISTANCE &&
        duty > SDV_SLOW_DUTY)
    {
        duty = SDV_SLOW_DUTY;
    }

    /* Pedestrian restriction */

    if (now < d->pedestrian_until &&
        duty > SDV_PEDESTRIAN_DUTY)
    {
        duty = SDV_PEDESTRIAN_DUTY;
    }

    /* Speed limit lock */

    if (now < d->speed_limit_until &&
        duty > SDV_SPEED_LIMIT_DUTY)
    {
        duty = SDV_SPEED_LIMIT_DUTY;
    }

    /* Gradual speed bump reduction */

    if (d->bump_start != 0 &&
        now < d->bump_until)
    {
        uint64_t elapsed =
            now >= d->bump_start ?
            now - d->bump_start : 0;

        int start_duty = d->bump_start_duty;

        int end_duty =
            start_duty < SDV_SPEED_BUMP_MIN_DUTY ?
            start_duty : SDV_SPEED_BUMP_MIN_DUTY;

        int difference = start_duty - end_duty;

        int bump_duty =
            start_duty -
            (int)(
                ((uint64_t)difference * elapsed + SDV_SPEED_BUMP_TIME_US - 1) /
                SDV_SPEED_BUMP_TIME_US
            );

        if (bump_duty < end_duty)
            bump_duty = end_duty;

        if (duty > bump_duty)
            duty = bump_duty;
    }

    return clamp_motor_duty(duty);
}
