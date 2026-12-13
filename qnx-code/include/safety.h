/*
 * safety.h - Distance validation and the central motor duty limiter.
 */

#ifndef QNX_SDV_SAFETY_H
#define QNX_SDV_SAFETY_H

#include <stdbool.h>
#include <stdint.h>

#include "types.h"

bool distance_is_valid(const VehicleData *d, uint64_t now);

/* Smaller of the raw and filtered distance, in cm. */
float safety_distance(const VehicleData *d);

/*
 * Independent safety limit (percent duty). Used by the control,
 * motor and ultrasonic threads. Returns 0 when the vehicle must stop.
 */
int calculate_safe_duty(const VehicleData *d, uint64_t now);

#endif /* QNX_SDV_SAFETY_H */
