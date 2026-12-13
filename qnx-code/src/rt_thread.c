/*
 * rt_thread.c - SCHED_FIFO thread creation helper.
 */

#include <stdio.h>
#include <string.h>
#include <sched.h>

#include "rt_thread.h"
#include "config.h"

int create_rt_thread(
    pthread_t *thread,
    void *(*worker)(void *), void *arg,
    int policy, int priority,
    const char *name)
{
    pthread_attr_t attr;

    struct sched_param param;

    int rc = pthread_attr_init(&attr);

    if (rc != 0)
        return rc;

    rc = pthread_attr_setschedpolicy(
        &attr,
        policy
    );

    if (rc != 0)
        goto finish;

    rc = pthread_attr_setinheritsched(
        &attr,
        PTHREAD_EXPLICIT_SCHED
    );

    if (rc != 0)
        goto finish;

    memset(&param, 0, sizeof(param));

    param.sched_priority = priority;

    rc = pthread_attr_setschedparam(
        &attr,
        &param
    );

    if (rc != 0)
        goto finish;

    rc = pthread_create(
        thread,
        &attr,
        worker,
        arg
    );

finish:

    pthread_attr_destroy(&attr);

    if (rc == 0)
    {
        printf(
            "%s: %s PRIORITY %d\n",
            name, policy == SCHED_RR ? "SCHED_RR" : "SCHED_FIFO",
            priority
        );
    }
    else
    {
        fprintf(
            stderr,
            "%s FAILED: %s\n",
            name,
            strerror(rc)
        );
    }

    return rc;
}
