#ifndef QNX_SDV_DEVICE_REQUEST_H
#define QNX_SDV_DEVICE_REQUEST_H
#include <errno.h>
#include <stdint.h>
#include <time.h>
#include <sys/neutrino.h>
#include <devctl.h>

/* Relative timeout for the immediately following resource-manager request. */
static inline int device_request(int fd, int cmd, void *data, size_t bytes)
{
    uint64_t timeout = 250000000;
    if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                     NULL, &timeout, NULL) < 0)
        return errno;
    return devctl(fd, cmd, data, bytes, NULL);
}
#endif
