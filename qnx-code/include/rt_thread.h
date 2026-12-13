/*
 * rt_thread.h - SCHED_FIFO thread creation helper.
 */

#ifndef QNX_SDV_RT_THREAD_H
#define QNX_SDV_RT_THREAD_H

#include <pthread.h>

int create_rt_thread(pthread_t *thread,
                     void *(*worker)(void *), void *arg,
                     int policy, int priority,
                     const char *name);

#endif /* QNX_SDV_RT_THREAD_H */
