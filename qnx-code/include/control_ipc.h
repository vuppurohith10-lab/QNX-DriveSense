#ifndef QNX_SDV_CONTROL_IPC_H
#define QNX_SDV_CONTROL_IPC_H
#include <stdint.h>

/* Private channel: one producer, one receiver, one sample in flight. */
typedef struct {
    uint64_t observed_us;
    double raw_cm;
} RangeSample;

int control_ipc_open(void);
void control_ipc_close(void);
int send_range(const RangeSample *sample);
void apply_range(const RangeSample *sample);
#endif
