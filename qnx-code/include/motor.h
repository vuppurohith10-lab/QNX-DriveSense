/*
 * motor.h - L298N motor control with software PWM on GPIO18.
 */

#ifndef QNX_SDV_MOTOR_H
#define QNX_SDV_MOTOR_H

void motor_stop(void);
int motor_bench_test(void);

/* Caller holds state_lock. A stop cannot race with the PWM rising edge. */
void disable_motor_locked(void);

void *motor_thread(void *arg);

#endif /* QNX_SDV_MOTOR_H */
