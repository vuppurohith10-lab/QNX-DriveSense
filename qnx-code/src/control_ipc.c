#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <time.h>
#include <sys/neutrino.h>

#include "config.h"
#include "control.h"
#include "control_ipc.h"
#include "gpio.h"
#include "shared.h"

static int channel = -1, connection = -1;
enum { CONTROL_TICK = _PULSE_CODE_MINAVAIL };

int control_ipc_open(void)
{
    channel = ChannelCreate(_NTO_CHF_PRIVATE | _NTO_CHF_FIXED_PRIORITY);
    if (channel < 0) return -1;
    connection = ConnectAttach(0, 0, channel, _NTO_SIDE_CHANNEL, 0);
    if (connection < 0) {
        int err = errno;
        control_ipc_close();
        errno = err;
        return -1;
    }
    return 0;
}

void control_ipc_close(void)
{
    if (connection >= 0) ConnectDetach(connection);
    if (channel >= 0) ChannelDestroy(channel);
    connection = channel = -1;
}

int send_range(const RangeSample *sample)
{
    uint64_t budget_ns = 50000000;
    if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                     NULL, &budget_ns, NULL) < 0) return -1;
    return MsgSend(connection, sample, sizeof(*sample), NULL, 0);
}

static int receive_control(void)
{
    union { struct _pulse pulse; RangeSample sample; } input;
    struct _msg_info info;
    rcvid_t rcvid = MsgReceive(channel, &input, sizeof(input), &info);
    if (rcvid < 0) return errno == EINTR ? 0 : -1;
    if (rcvid == 0) {
        if (input.pulse.code == CONTROL_TICK) control_vehicle();
        return 0;
    }
    if (info.srcmsglen != sizeof(input.sample) || info.msglen != sizeof(input.sample)) {
        MsgError(rcvid, EINVAL);
        return 0;
    }
    apply_range(&input.sample);
    control_vehicle();
    if (MsgReply(rcvid, 0, NULL, 0) < 0 && errno != ESRCH) return -1;
    return 0;
}

void *control_thread(void *unused)
{
    (void)unused;
    struct sigevent event;
    SIGEV_PULSE_INIT(&event, connection, SDV_PRIORITY_CONTROL, CONTROL_TICK, 0);
    timer_t timer;
    if (timer_create(CLOCK_MONOTONIC, &event, &timer) < 0) goto failed;
    struct timespec period = { .tv_nsec = SDV_CONTROL_PERIOD_US * 1000L };
    struct itimerspec schedule = { .it_interval = period, .it_value = period };
    if (timer_settime(timer, 0, &schedule, NULL) < 0) {
        timer_delete(timer);
        goto failed;
    }
    worker_online(W_CONTROL);
    while (running && receive_control() == 0) {}
    timer_delete(timer);
    if (!running) return NULL;
failed:
    gpio_emergency_off();
    running = 0;
    return (void *)1;
}
