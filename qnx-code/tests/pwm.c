#include <assert.h>
#include <stdatomic.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include "../src/pwm.c"
atomic_int running = 1;
pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
static uint64_t ticks;
static int level, high_count, fwd;
uint64_t now_us(void) { return ++ticks; }
void gpio_motor_forward(void) { fwd++; }
void delay_us(unsigned us) { ticks += us; }
void gpio_motor_enable(int enabled) { level=enabled; if(enabled) high_count++; }
int main(void) {
    assert(pwm_init() == 0 && !level);
    pwm_range_begin();
    pwm_submit(SDV_MAX_MOTOR_DUTY);
    assert(!level && high_count == 0); /* sonar gate wins */
    pwm_range_end();
    pwm_submit(SDV_MAX_MOTOR_DUTY);
    assert(level && high_count == 1 && fwd == 1);
    pwm_finish();
    assert(!level);
    pwm_submit(SDV_MAX_MOTOR_DUTY + 1);
    assert(!level);
    pwm_submit(30);
    assert(level);
    pwm_range_begin(); /* can turn off a pulse already HIGH */
    assert(!level);
    pwm_finish();
    assert(!level);
    pwm_submit(30);
    assert(!level); /* still gated */
    pwm_range_end();
    pwm_submit(30);
    assert(level);
    pwm_stop();
    pwm_finish();
    assert(!level); /* never reassert HIGH */
    puts("Software PWM: sonar gate, stop race, direction and cap PASS");
}
