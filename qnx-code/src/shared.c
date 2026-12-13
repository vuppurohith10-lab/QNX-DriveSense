/*
 * shared.c - Global run flag, shared vehicle state, lock and event queue.
 */

#include "shared.h"
#include "timeutil.h"

_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "Signal handler needs lock-free atomics");
atomic_int running = 1;
atomic_int release_requested = 0;

pthread_mutex_t state_lock;
pthread_cond_t bt_cond;

atomic_uint online_workers;
bool system_ready = false;

VehicleData vehicle =
{
    .distance = 0,
    .raw_distance = 0,

    .distance_valid = false,

    .mpu_valid = false,

    .detected_sign = SIGN_NONE,
    .sign = "NONE",

    .confidence = 0,

    .no_entry_latched = false,

    .target_duty = 0,
    .actual_duty = 0,

    .mode = "STOP",
    .state = "INITIALIZING",
    .action = "INITIALIZING",

    .timer = 0
};

int init_shared_state(void)
{
    pthread_mutexattr_t attr;

    int rc = pthread_mutexattr_init(&attr);

    if (rc != 0)
        return rc;

    rc = pthread_mutexattr_setprotocol(
        &attr,
        PTHREAD_PRIO_INHERIT
    );

    if (rc == 0)
    {
        rc = pthread_mutex_init(
            &state_lock,
            &attr
        );
    }

    pthread_mutexattr_destroy(&attr);

    if (rc != 0)
        return rc;

    pthread_condattr_t ca;

    rc = pthread_condattr_init(&ca);

    if (rc != 0)
    {
        pthread_mutex_destroy(&state_lock);
        return rc;
    }

    rc = pthread_condattr_setclock(
        &ca,
        CLOCK_MONOTONIC
    );

    if (rc == 0)
        rc = pthread_cond_init(&bt_cond, &ca);

    pthread_condattr_destroy(&ca);

    if (rc != 0)
        pthread_mutex_destroy(&state_lock);

    return rc;
}

void destroy_shared_state(void)
{
    pthread_cond_destroy(&bt_cond);

    pthread_mutex_destroy(&state_lock);
}

VehicleData get_vehicle(void)
{
    VehicleData data;

    pthread_mutex_lock(&state_lock);

    data = vehicle;

    pthread_mutex_unlock(&state_lock);

    data.mpu_valid = data.mpu_valid && now_us() - data.mpu_time <= 250000ULL;
    return data;
}
