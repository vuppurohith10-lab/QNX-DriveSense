/*
 * shared.h - Global run flag, shared vehicle state, lock and event queue.
 */

#ifndef QNX_SDV_SHARED_H
#define QNX_SDV_SHARED_H

#include <stdatomic.h>
#include <pthread.h>

#include "types.h"

extern atomic_int running;
extern atomic_int release_requested;

extern pthread_mutex_t state_lock;
extern pthread_cond_t bt_cond;

enum { W_MOTOR=1, W_SENSOR=2, W_CONTROL=4, W_AI=8, W_IMU=16, W_BT=32, W_TFT=64 };
extern atomic_uint online_workers;
static inline void worker_online(unsigned bit) { atomic_fetch_or(&online_workers, bit); }
extern bool system_ready;
extern VehicleData vehicle;

int init_shared_state(void);
void destroy_shared_state(void);

VehicleData get_vehicle(void);

#endif /* QNX_SDV_SHARED_H */
