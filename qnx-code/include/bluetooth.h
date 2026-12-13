/*
 * bluetooth.h - HC-05 V2V link: sign events and periodic status.
 */

#ifndef QNX_SDV_BLUETOOTH_H
#define QNX_SDV_BLUETOOTH_H

#include <stdint.h>

typedef struct
{
    unsigned int merged;
    unsigned int expired;
    uint64_t tx_ok, tx_errors, rx_bytes;
} BluetoothQueueStats;

BluetoothQueueStats bluetooth_queue_stats(void);

/* Caller holds state_lock. */
void queue_sign_event(const char *sign, float confidence, uint64_t expires_at);

void *bluetooth_thread(void *arg);

#endif /* QNX_SDV_BLUETOOTH_H */
