/* On-target test of the real channel and timer. No GPIO or motor mappings. */
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include "control.h"
#include "control_ipc.h"
#include "shared.h"

atomic_int running = 1;
atomic_uint online_workers;
static atomic_uint decisions, samples;
void gpio_emergency_off(void) { assert(0 && "IPC failure"); }
void control_vehicle(void) { atomic_fetch_add(&decisions, 1); }
void apply_range(const RangeSample *sample)
{
    assert(sample->raw_cm == 20.5 && sample->observed_us == 42);
    atomic_fetch_add(&samples, 1);
}

int main(void)
{
    pthread_t server;
    struct timespec ms = { .tv_nsec = 1000000 };
    assert(control_ipc_open() == 0);
    assert(pthread_create(&server, NULL, control_thread, NULL) == 0);
    for (int i = 0; i < 1000 && !atomic_load(&decisions); ++i)
        nanosleep(&ms, NULL);
    assert(atomic_load(&decisions) && (atomic_load(&online_workers) & W_CONTROL));
    RangeSample sample = { .observed_us = 42, .raw_cm = 20.5 };
    assert(send_range(&sample) == 0);
    assert(atomic_load(&samples) == 1);
    running = 0;
    void *result;
    struct timespec deadline;
    assert(clock_gettime(CLOCK_MONOTONIC, &deadline) == 0);
    deadline.tv_sec++;
    assert(pthread_timedjoin_monotonic(server, &result, &deadline) == 0 && !result);
    control_ipc_close();
    puts("QNX timer pulse and send/receive/reply passed");
}
