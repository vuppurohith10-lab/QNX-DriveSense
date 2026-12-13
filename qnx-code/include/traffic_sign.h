/*
 * traffic_sign.h - Applies detected traffic signs to the vehicle state.
 */

#ifndef QNX_SDV_TRAFFIC_SIGN_H
#define QNX_SDV_TRAFFIC_SIGN_H

#include <stdbool.h>
#include <stdint.h>

#include "types.h"

/*
 * Confidence is refreshed on every detection.
 * The vehicle action runs only when trigger is true.
 */
void apply_traffic_sign(TrafficSign sign,
                        float confidence,
                        bool trigger);

/* Highest active sign first. The motor applies every active duty limit. */
TrafficSign active_sign(const VehicleData *d, uint64_t now);

unsigned int sign_seconds(const VehicleData *d,
                          TrafficSign sign,
                          uint64_t now);

#endif /* QNX_SDV_TRAFFIC_SIGN_H */
