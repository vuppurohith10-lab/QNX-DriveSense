/*
 * bluetooth.c - HC-05 V2V link: sign events and periodic status.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "bluetooth.h"
#include "ml_preview.h"
#include "config.h"
#include "control.h"
#include "safety.h"
#include "shared.h"
#include "sign_parser.h"
#include "timeutil.h"
#include "traffic_sign.h"

/* Bluetooth event queue entry */

/* One pending notice per sign. Renewals replace the pending deadline. */

typedef struct
{
    char sign[40];
    float confidence;
    uint64_t id;
    uint64_t expires_at;

} SignEvent;

static SignEvent pending[SIGN_COUNT];
static unsigned int event_count;
static uint64_t next_event_id;
static uint64_t session_start;
static BluetoothQueueStats queue_stats;
static uint64_t last_sent[SIGN_COUNT];

void queue_sign_event(const char *label, float confidence, uint64_t expires_at)
{
    TrafficSign sign = identify_sign(label);
    if (sign == SIGN_NONE)
        return;

    SignEvent *event = &pending[sign];
    bool renewal = sign == SIGN_PEDESTRIAN || sign == SIGN_SPEED_LIMIT;
    if (renewal && (event->id || (last_sent[sign] && now_us() - last_sent[sign] < SDV_BT_RENEWAL_US)))
    {
        queue_stats.merged++;
        if (event->id)
        {
            event->id = ++next_event_id; /* An in-flight copy cannot retire this revision. */
            event->expires_at = expires_at;
            event->confidence = confidence;
        }
        return;
    }
    if (!event->id)
        event_count++;
    snprintf(event->sign, sizeof(event->sign), "%s", label);
    event->confidence = confidence;
    event->expires_at = expires_at;
    event->id = ++next_event_id;
    pthread_cond_signal(&bt_cond);
}

/* Caller holds state_lock. An urgent stop never waits behind a queued warning. */
static TrafficSign select_pending(uint64_t now)
{
    static const TrafficSign order[] = {
        SIGN_NO_ENTRY, SIGN_STOP, SIGN_PEDESTRIAN, SIGN_SPEED_BUMP, SIGN_SPEED_LIMIT
    };
    for (size_t i = 0; i < sizeof(order) / sizeof(order[0]); i++)
    {
        SignEvent *event = &pending[order[i]];
        if (!event->id)
            continue;
        if (!event->expires_at || now < event->expires_at)
            return order[i];
        event->id = 0;
        event_count--;
        queue_stats.expired++;
    }
    return SIGN_NONE;
}

BluetoothQueueStats bluetooth_queue_stats(void)
{
    pthread_mutex_lock(&state_lock);
    BluetoothQueueStats stats = queue_stats;
    pthread_mutex_unlock(&state_lock);
    return stats;
}

static int uart_fd = -1;
static bool uart_needs_separator;

/* ==================================================
 * HC-05 UART
 * ================================================== */

static int uart_init(void)
{
    const char *path = getenv("SDV_UART_DEVICE");
    if (!path || !*path)
        path = SDV_UART_DEVICE;
    uart_fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);

    if (uart_fd < 0) {
        fprintf(stderr, "HC-05 open %s: %s\n", path, strerror(errno));
        return -1;
    }

    struct termios tty;

    if (tcgetattr(uart_fd, &tty) != 0)
        goto fail;

    tty.c_iflag = 0;
    tty.c_oflag = 0;
    tty.c_lflag = 0;

    tty.c_cflag = CS8 | CLOCAL | CREAD;

    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 0;

    if (cfsetispeed(&tty, SDV_HC05_BAUD == 9600 ? B9600 : (speed_t)SDV_HC05_BAUD) != 0 || cfsetospeed(&tty, SDV_HC05_BAUD == 9600 ? B9600 : (speed_t)SDV_HC05_BAUD) != 0)
        goto fail;

    if (tcsetattr(
            uart_fd,
            TCSANOW,
            &tty) != 0)
    {
        goto fail;
    }

    worker_online(W_BT);
    printf("HC-05 local UART %s open: %d baud 8N1, header TX GPIO%d / RX GPIO%d (verify BSP mapping)\n", path, SDV_HC05_BAUD, SDV_HC05_TX_GPIO, SDV_HC05_RX_GPIO);
    pthread_mutex_lock(&state_lock);
    vehicle.uart_open = true;
    pthread_mutex_unlock(&state_lock);

    return 0;

fail:
    fprintf(stderr, "HC-05 configure %s: %s\n", path, strerror(errno));
    close(uart_fd);

    uart_fd = -1;

    return -1;
}

/* Bounded, nonblocking RX drain. Incoming bytes never change motor state. */
static int uart_receive(void)
{
    unsigned char buf[128];
    for (unsigned i = 0; i < 4; ++i) {
        ssize_t n = read(uart_fd, buf, sizeof(buf));
        if (n > 0) {
            pthread_mutex_lock(&state_lock);
            queue_stats.rx_bytes += (uint64_t)n;
            pthread_mutex_unlock(&state_lock);
            if (getenv("SDV_BT_DEBUG")) {
                fprintf(stderr, "HC-05 RX (%zd bytes):", n);
                for (ssize_t j = 0; j < n; ++j) fprintf(stderr, " %02X", (unsigned)buf[j]);
                fputc('\n', stderr);
            }
        } else if (n == 0 || errno == EAGAIN || errno == EWOULDBLOCK) return 0;
        else if (errno != EINTR) return -1;
    }
    return 0;
}

static int uart_send(const char *message)
{
    uint64_t deadline = now_us() + 300000ULL;
    while (uart_needs_separator && running && now_us() < deadline)
    {
        if (write(uart_fd, "\n", 1) == 1)
            uart_needs_separator = false;
        else if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
            delay_ms(5);
        else
            return -1;
    }
    if (uart_needs_separator) return -1;

    size_t length = strlen(message);

    size_t sent = 0;



    while (running && sent < length && now_us() < deadline)
    {
        ssize_t n = write(uart_fd, message + sent, length - sent);

        if (n > 0)
        {
            sent += (size_t)n;
        }
        else if (n < 0 &&
                 errno != EAGAIN &&
                 errno != EWOULDBLOCK &&
                 errno != EINTR)
        {
            break;
        }
        else
        {
            delay_ms(5);
        }
    }

    uart_needs_separator = sent != 0 && sent != length;
    return sent == length ? 0 : -1;
}

/* ==================================================
 * MESSAGE TRANSMISSION
 * ================================================== */

/* CRC-16/CCITT-FALSE over the bytes preceding the CRC field. */
static int send_frame(char *message, size_t capacity, int length)
{
    if (length < 0 || (size_t)length + 11 > capacity)
        { errno = EMSGSIZE; return -2; }

    uint16_t crc = 0xffff;
    for (int i = 0; i < length; i++)
    {
        crc ^= (uint16_t)(unsigned char)message[i] << 8;
        for (int bit = 0; bit < 8; bit++)
            crc = (uint16_t)((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
    }
    snprintf(message + length, capacity - (size_t)length, ";CRC=%04X\n", (unsigned)crc);
    for (unsigned attempt = 0; attempt < 2 && running; ++attempt) {
        if (uart_send(message) == 0) {
            pthread_mutex_lock(&state_lock);
            ++queue_stats.tx_ok;
            pthread_mutex_unlock(&state_lock);
            return 0;
        }
        pthread_mutex_lock(&state_lock);
        ++queue_stats.tx_errors;
        pthread_mutex_unlock(&state_lock);
        uart_needs_separator = true;
        delay_ms(20);
    }
    return -1;
}

static int send_sign_event(
    const SignEvent *event)
{
    char message[256];

    const char *action = "ALERT";

    int limit = SDV_NORMAL_DUTY;

    unsigned int duration = remaining_seconds(event->expires_at, now_us());

    TrafficSign sign =
        identify_sign(event->sign);

    switch (sign)
    {
    case SIGN_NO_ENTRY:

        action = "STOP";
        limit = 0;

        break;

    case SIGN_PEDESTRIAN:

        action = "SLOW";
        limit = SDV_PEDESTRIAN_DUTY;

        break;

    case SIGN_SPEED_BUMP:

        action = "GRADUAL_SLOW";
        limit = SDV_SPEED_BUMP_MIN_DUTY;

        break;

    case SIGN_STOP:

        action = "STOP_CHECK_ULTRA";
        limit = 0;

        break;

    case SIGN_SPEED_LIMIT:

        action = "LIMIT";
        limit = SDV_SPEED_LIMIT_DUTY;

        break;

    default:

        break;
    }

    int length = snprintf(
        message,
        sizeof(message),

        "ID:%s;TYPE:EVENT;"
        "SESSION:%llu-%ld;SEQ:%llu;SIGN:%s;"
        "CONF:%.2f;ACTION:%s;"
        "LIMIT:%d;TIMER:%u",

        SDV_VEHICLE_ID,

        (unsigned long long)session_start, (long)getpid(),
        (unsigned long long)event->id,

        event->sign,

        event->confidence,

        action,

        limit,

        duration
    );

    return send_frame(message, sizeof(message), length);
}

static int send_vehicle_status_from(const char *preview_path)
{
    pthread_mutex_lock(&state_lock);
    VehicleData d = vehicle;
    bool ready = system_ready;
    uint64_t now = now_us();
    pthread_mutex_unlock(&state_lock);

    d.mpu_valid = d.mpu_valid && now - d.mpu_time <= 250000ULL;
    describe_vehicle(&d, ready, now);
    TrafficSign sign = SIGN_NONE;
    float confidence = 0;
    bool file_ok = ml_preview_read(preview_path, &sign, &confidence);
    const char *source = file_ok ? "FILE" : "STALE";
    if (!file_ok) { sign = SIGN_NONE; confidence = 0; }
    const bool valid = distance_is_valid(&d, now);
    const int safe_limit = d.target_duty;
    const char *state = d.state;
    const char *mode = d.mode;

    char message[256];

    int length = snprintf(
        message,
        sizeof(message),

        "ID:%s;TYPE:STATUS;"
        "SIGN:%s;CONF:%.2f;"
        "DIST:%.1f;VALID:%d;"
        "MODE:%s;STATE:%s;"
        "DUTY:%d;LIMIT:%d;"
        "TIMER:%u;MPU:%d;SRC:%s;ACTIVE:%s",

        SDV_VEHICLE_ID,

        sign_name(sign),

        confidence,

        valid ? safety_distance(&d) : -1.0f,

        valid,

        mode,

        state,

        d.actual_duty,

        safe_limit,

        d.timer,

        d.mpu_valid, source, sign_name(active_sign(&d, now))
    );

    int rc = send_frame(message, sizeof(message), length);
    if (rc == 0 && getenv("SDV_BT_DEBUG"))
        fprintf(stderr, "HC-05 local TX: %s", message);
    return rc;
}

/* ==================================================
 * BLUETOOTH THREAD
 * ================================================== */

static bool read_session_id(uint64_t *id)
{
    int fd = open("/dev/urandom", O_RDONLY | O_NONBLOCK);
    if (fd < 0) return false;
    unsigned char *bytes = (unsigned char *)id;
    size_t used = 0;
    while (used < sizeof(*id))
    {
        ssize_t count = read(fd, bytes + used, sizeof(*id) - used);
        if (count > 0) used += (size_t)count;
        else if (count < 0 && errno == EINTR) continue;
        else break;
    }
    close(fd);
    return used == sizeof(*id);
}

void *bluetooth_thread(void *arg)
{
    (void)arg;

    uint64_t last_status = 0;
    if (running && !read_session_id(&session_start))
    {
        fputs("V2V EVENT waiting for /dev/urandom; STATUS continues\n", stderr);
        /* STATUS has no session ID; defer EVENT until random service is ready. */
    }

    while (running)
    {
        if (uart_fd < 0)
        {
            if (uart_init() != 0)
            {
                delay_ms(1000);

                continue;
            }
        }

        if (uart_receive() < 0) {
            fprintf(stderr, "HC-05 RX failed: %s\n", strerror(errno));
            goto reconnect;
        }
        SignEvent event;

        pthread_mutex_lock(&state_lock);
        TrafficSign selected = select_pending(now_us());
        if (selected != SIGN_NONE)
            event = pending[selected];
        pthread_mutex_unlock(&state_lock);

        if (selected != SIGN_NONE && (session_start || read_session_id(&session_start)))
        {
            bool expired = event.expires_at && event.expires_at <= now_us();
            int result = expired ? 0 : send_sign_event(&event);
            if (result == -1) goto reconnect;
            if (result == -2) fprintf(stderr, "HC-05 oversized EVENT dropped\n");
            pthread_mutex_lock(&state_lock);
            if (!expired && result == 0 && (selected == SIGN_PEDESTRIAN || selected == SIGN_SPEED_LIMIT))
                last_sent[selected] = now_us();
            if (pending[selected].id == event.id)
            {
                pending[selected].id = 0;
                event_count--;
                if (expired) queue_stats.expired++;
            }
            pthread_mutex_unlock(&state_lock);
        }

        uint64_t now = now_us();

        if (now - last_status >= SDV_BT_PERIOD_US)
        {
            int result = send_vehicle_status_from(SDV_ML_PREVIEW_FILE);
            if (result == -1) goto reconnect;
            if (result == -2) fprintf(stderr, "HC-05 oversized STATUS dropped\n");

            last_status = now_us();
        }

        /*
         * Sleep until a new event or next
         * periodic status update.
         */

        pthread_mutex_lock(&state_lock);

        if (running && (event_count == 0 || !session_start))
        {
            uint64_t wake = last_status + SDV_BT_PERIOD_US;
            uint64_t rx_wake = now_us() + 50000ULL;
            if (wake > rx_wake) wake = rx_wake;

            struct timespec ts;

            ts.tv_sec = wake / 1000000ULL;

            ts.tv_nsec =
                (wake % 1000000ULL) * 1000ULL;

            pthread_cond_timedwait(&bt_cond, &state_lock, &ts);
        }

        pthread_mutex_unlock(&state_lock);

        continue;

reconnect:
        pthread_mutex_lock(&state_lock);
        vehicle.uart_open = false;
        pthread_mutex_unlock(&state_lock);

        fputs("HC-05 UART transport failed; reopening\n", stderr);
        close(uart_fd);

        uart_fd = -1;

        delay_ms(500);
    }

    if (uart_fd >= 0)
    {
        close(uart_fd);

        uart_fd = -1;
    }

    return NULL;
}
