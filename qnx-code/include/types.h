/*
 * types.h - Shared data types: traffic signs, vehicle state, event queue.
 */

#ifndef QNX_SDV_TYPES_H
#define QNX_SDV_TYPES_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    SIGN_NONE = 0,
    SIGN_NO_ENTRY,
    SIGN_PEDESTRIAN,
    SIGN_SPEED_BUMP,
    SIGN_STOP,
    SIGN_SPEED_LIMIT,
    SIGN_COUNT

} TrafficSign;

/* Vehicle state shared between all threads. Guard with state_lock. */

typedef struct
{
    float distance;
    float raw_distance;

    unsigned int echo_faults;
    uint64_t echo_attempts, echo_timing_faults, echo_trigger_faults;
    uint64_t echo_stuck_high, echo_no_rise, echo_no_fall, echo_range_faults;
    uint64_t echo_good_samples, echo_slow_polls;
    uint32_t echo_width_us, echo_max_gap_us;
    uint32_t echo_rise_us;          /* TRIG fall -> ECHO rise, last successful rise */
    uint32_t echo_miss_streak;      /* consecutive failed pings */
    uint8_t echo_last_error; /* EchoError enum value, last completed attempt */
    bool distance_valid;
    uint64_t distance_time;
    uint64_t range_reject_before;

    float ax, ay, az;
    float gx, gy, gz;

    bool uart_open;
    bool mpu_valid;
    uint64_t mpu_time;

    TrafficSign detected_sign;

    char sign[40];
    float confidence;
    float sign_confidence[SIGN_COUNT];

    uint64_t sign_time;
    uint64_t frame_time;

    /* Independent traffic sign restrictions */

    bool no_entry_latched;
    uint64_t no_entry_seen;
    uint64_t release_hold_until;


    uint64_t pedestrian_until;
    uint64_t speed_limit_until;

    uint64_t bump_start;
    uint64_t bump_until;
    int bump_start_duty;

    uint64_t stop_until;

    /* Motor state */

    int target_duty;
    int actual_duty;

    char mode[16];
    char state[24];
    char action[48];

    unsigned int timer;

} VehicleData;

#endif /* QNX_SDV_TYPES_H */
