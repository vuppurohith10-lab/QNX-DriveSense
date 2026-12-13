#include <assert.h>
#include <math.h>
#include <stdatomic.h>
#include <pthread.h>
#include <stdio.h>
#include "ultrasonic.c"

/* Monotonic microsecond fake GPIO clock; no QNX hardware required. */
static uint64_t sim = 100000, trigger_fall;
static int trig_high, iteration, pause_count, resume_count;
/* 0=normal; 1=no rise; 2=late fall observation; 3=stuck high;
 * 4=bad trigger; 5=no fall; 6=too short; 7=near obstacle;
 * 8=preempted AFTER a HIGH read, BEFORE its timestamp */
static int scenario = 0, preempted;
atomic_int running = 1;
atomic_uint online_workers;
VehicleData vehicle;
pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
uint64_t now_us(void) { return sim++; }
void gpio_write(int p, int v) {
    if (p != SDV_TRIG) return;
    if (v) trig_high = 1;
    else if (trig_high) { trigger_fall = sim; trig_high = 0; }
}
int gpio_read(int p) {
    (void)p;
    if (scenario == 3) return 1;
    if (scenario == 5) return trigger_fall && sim >= trigger_fall + 20;
    if (scenario == 2 && !preempted && trigger_fall && sim >= trigger_fall + 250) {
        sim += 1100; /* motor/kernel preempted while ECHO HIGH */
        preempted = 1;
    }
    const uint64_t duration = scenario == 6 ? 50 : scenario == 7 ? 470 : 1020;
    const int high = scenario != 1 && trigger_fall &&
           sim >= trigger_fall + 20 && sim < trigger_fall + 20 + duration;
    if (scenario == 8 && high && !preempted && sim > trigger_fall + 250) {
        preempted = 1;
        sim += 5000; /* HIGH was read before preemption, clock read after */
    }
    return high;
}
int nanospin_ns(unsigned long ns) {
    sim += ns / 1000;
    if (scenario == 4 && ns >= 12000) sim += 1000;
    return 0;
}
int ThreadCtl(int c,void *v) { (void)c;(void)v;return 0; }
int send_range(const RangeSample *s) {
    assert(pause_count == resume_count + 1);
    apply_range(s);
    return 0;
}
void gpio_emergency_off(void) {}
void pwm_range_begin(void) { ++pause_count; }
void pwm_range_end(void) { ++resume_count; }
void delay_ms(unsigned ms) { (void)ms; assert(0); }
void motor_stop(void) {}
void disable_motor_locked(void) {vehicle.actual_duty=0;}
static float prior_filtered;
void delay_us(unsigned us) {
    assert(us == SDV_SENSOR_PERIOD_US);
    switch (iteration) {
    case 0: /* first reading needs confirmation */
        assert(!vehicle.distance_valid && vehicle.raw_distance > 16.9f);
        break;
    case 1:
        assert(vehicle.distance_valid && vehicle.echo_good_samples == 2);
        assert(fabs(vehicle.raw_distance - 17.476) < .20);
        break;
    case 2: /* one missed ping: last fresh reading is held, not dropped */
        assert(vehicle.distance_valid && vehicle.echo_faults == 1);
        assert(vehicle.echo_miss_streak == 1);
        assert(vehicle.raw_distance > 16.9f);
        break;
    case 3: /* very late falling-edge observation: conservative small range */
        assert(vehicle.distance_valid && vehicle.echo_faults == 1);
        assert(vehicle.echo_miss_streak == 0);
        assert(vehicle.echo_slow_polls == 1);
        assert(vehicle.raw_distance > 2 && vehicle.raw_distance < 10);
        prior_filtered = vehicle.distance;
        break;
    case 4: /* 2nd good sample restores VALID: 60% new + 40% old */
        assert(vehicle.distance_valid && vehicle.echo_good_samples == 4);
        assert(fabs(vehicle.distance -
                    (0.40 * prior_filtered + 0.60 * vehicle.raw_distance)) < 0.01);
        break;
    case 5: case 6: /* misses 1 and 2 of a streak are still tolerated */
        assert(vehicle.distance_valid);
        assert(vehicle.echo_miss_streak == (unsigned)(iteration - 4));
        break;
    case 7: case 8: /* third consecutive miss exceeds tolerance: fail closed */
        assert(!vehicle.distance_valid);
        break;
    case 9:
        assert(!vehicle.distance_valid);
        break;
    case 10:
        assert(vehicle.distance_valid);
        break;
    case 11: /* raw close obstacle overrides lagging filter */
        assert(vehicle.distance_valid);
        assert(vehicle.raw_distance > 7.7f && vehicle.raw_distance < 8.4f);
        assert(vehicle.distance > vehicle.raw_distance);
        assert(calculate_safe_duty(&vehicle, now_us()) == 0);
        break;
    case 12: /* preempted after GPIO HIGH read: cannot infer far distance */
        assert(vehicle.distance_valid);
        assert(vehicle.echo_slow_polls == 2);
        assert(vehicle.raw_distance > 2 && vehicle.raw_distance < 10);
        assert(calculate_safe_duty(&vehicle, now_us()) == 0);
        break;
    }
    ++iteration;
    const int sequences[] = {0,0,1,2,0,3,4,5,6,0,0,7,8};
    if (iteration < (int)(sizeof(sequences)/sizeof(sequences[0])))
        scenario = sequences[iteration];
    else running = 0;
    trigger_fall = 0;
    preempted = 0;
    sim += us;
}
int main(void) {
    worker_online(W_CONTROL);
    ultrasonic_thread(NULL);
    assert(iteration == 13);
    assert(pause_count == iteration && resume_count == iteration);
    assert(vehicle.echo_attempts == 13);
    assert(vehicle.echo_good_samples == 8);
    assert(vehicle.echo_faults == 5);
    assert(vehicle.echo_no_rise == 1);
    assert(vehicle.echo_stuck_high == 1);
    assert(vehicle.echo_trigger_faults == 1);
    assert(vehicle.echo_no_fall == 1);
    assert(vehicle.echo_range_faults == 1);
    assert(vehicle.echo_timing_faults == 0);
    assert(vehicle.echo_slow_polls == 2);
    puts("Ultrasonic: continuous samples, recovery, delayed edge, faults, conservative stop PASS");
}
