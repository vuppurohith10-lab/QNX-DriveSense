/*
 * ultrasonic.h - HC-SR04 distance measurement thread.
 */

#ifndef QNX_SDV_ULTRASONIC_H
#define QNX_SDV_ULTRASONIC_H

#include <stdint.h>

/* Safe for CLI diagnostics; never used to authorize motor motion. */
const char *ultrasonic_error_name(uint8_t code);
void *ultrasonic_thread(void *arg);

#endif /* QNX_SDV_ULTRASONIC_H */
