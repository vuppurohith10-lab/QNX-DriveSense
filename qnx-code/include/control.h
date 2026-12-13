/*
 * control.h - Vehicle decision controller (mode, state, action, LEDs).
 */

#ifndef QNX_SDV_CONTROL_H
#define QNX_SDV_CONTROL_H

#include "types.h"

void describe_vehicle(VehicleData *d, bool ready, uint64_t now);
void control_vehicle(void);
void print_control_notices(void);

void *control_thread(void *arg);

#endif /* QNX_SDV_CONTROL_H */
