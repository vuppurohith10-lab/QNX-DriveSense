#include <assert.h>
#include <stdio.h>
#include "config.h"
#include "safety.h"
#include "sign_parser.h"

int main(void)
{
    const uint64_t now = 9000000;
    VehicleData car = {.distance_valid=true, .distance_time=now, .frame_time=now,
                       .distance=50, .raw_distance=50};
    assert(calculate_safe_duty(&car, now) == 50);
    car.raw_distance = 25;
    assert(calculate_safe_duty(&car, now) == 30);
    car.raw_distance = 10.1f;
    assert(calculate_safe_duty(&car, now) == 30);
    car.raw_distance = 10;
    assert(calculate_safe_duty(&car, now) == 0);
    car.raw_distance = 50;
    car.pedestrian_until = now + 1;
    assert(calculate_safe_duty(&car, now) == 35);
    car.speed_limit_until = now + 1;
    assert(calculate_safe_duty(&car, now) == 30);
    car.bump_start = now - SDV_SPEED_BUMP_TIME_US + 1;
    car.bump_until = now + 1;
    car.bump_start_duty = 50;
    assert(calculate_safe_duty(&car, now) == 20);
    car.stop_until = now + 1;
    assert(calculate_safe_duty(&car, now) == 0);
    car.stop_until = 0;
    car.no_entry_latched = true;
    assert(calculate_safe_duty(&car, now) == 0);
    car.no_entry_latched = false;
    car.pedestrian_until = car.speed_limit_until = car.bump_until = 0;
    car.frame_time = 0; /* no AI heartbeat must NOT inhibit driving */
    assert(calculate_safe_duty(&car, now) == 50);
    car.frame_time = now;
    car.distance_time = now - SDV_SENSOR_STALE_US - 1;
    assert(calculate_safe_duty(&car, now) == 0);

    TrafficSign sign;
    float confidence;
    assert(parse_detection("DETECTION: 00:00:01 | speed_limit | Conf:0.95 | Action:set_speed", &sign, &confidence));
    assert(sign == SIGN_SPEED_LIMIT);
    assert(!parse_detection("STOP | Conf:bad0.99", &sign, &confidence));
    assert(!parse_detection("STOP | Conf:0x1p0", &sign, &confidence));
    assert(!parse_detection("STOP | NO_ENTRY | Conf:0.95", &sign, &confidence));
    assert(parse_detection("STOP | Conf:0.20", &sign, &confidence));
    assert(sign == SIGN_STOP && confidence < SDV_ML_CONF_MIN);
    assert(!parse_detection("STOP | Conf:1.2", &sign, &confidence));
    assert(!parse_detection("STOP | Conf:0.9 | NO_ENTRY", &sign, &confidence));
    puts("Motor policy and sign parser checks passed");
}
