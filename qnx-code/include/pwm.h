#ifndef QNX_SDV_PWM_H
#define QNX_SDV_PWM_H

int pwm_init(void);
void pwm_submit(unsigned duty);
void pwm_finish(void);
void pwm_stop(void);
void pwm_release(void);
/* Called by ultrasonic worker around the entire TRIG/ECHO measurement.
 * Acquires state_lock to prevent racing a PWM rising edge. */
void pwm_range_begin(void);
void pwm_range_end(void);
#endif
