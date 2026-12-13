/* Host integration test. Exercise the real FIFO reader and UART frame writer. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "ai_detection.h"
#include "motor.h"
#include "control.h"
#include "safety.h"
#include "gpio.h"
#include "../src/bluetooth.c"

void sdv_log_notice(const char *s) { (void)s; }
void gpio_emergency_off(void) {}
void motor_stop(void) {}
void gpio_write(int pin, int value) { (void)pin; (void)value; }
void disable_motor_locked(void) { vehicle.actual_duty = vehicle.target_duty = 0; }

static VehicleData wait_for_frame(uint64_t timestamp)
{
    for (int i = 0; i < 200; i++)
    {
        VehicleData sample = get_vehicle();
        if (sample.frame_time == timestamp) return sample;
        usleep(5000);
    }
    assert(0 && "FIFO frame deadline");
    return get_vehicle();
}

int main(void)
{
    assert(init_shared_state() == 0);
    int ends[2];
    assert(pipe(ends) == 0);
    uart_fd = ends[1];
    char frame[32] = "123456789", received[32] = {0};
    assert(send_frame(frame, 10, 9) == -2);
    assert(send_frame(frame, sizeof(frame), 9) == 0);
    assert(read(ends[0], received, sizeof(received)) == 19);
    assert(strcmp(received, "123456789;CRC=29B1\n") == 0);
    close(ends[0]); close(ends[1]); uart_fd = -1;

    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    uart_fd = pair[0];
    assert(fcntl(uart_fd, F_SETFL, O_NONBLOCK) == 0);
    assert(write(pair[1], "RX", 2) == 2);
    assert(uart_receive() == 0);
    assert(read(uart_fd, received, sizeof(received)) == -1 && errno == EAGAIN);
    close(pair[0]); close(pair[1]); uart_fd = -1;

    char tmp[] = "build/host-tests/sdv-test-XXXXXX", path[128];
    assert(mkdtemp(tmp));
    snprintf(path, sizeof(path), "%s/frames", tmp);
    assert(setenv("SDV_FIFO", path, 1) == 0);
    pthread_t reader;
    assert(pthread_create(&reader, NULL, ml_thread, NULL) == 0);
    int out = -1;
    for (int i = 0; i < 200 && out < 0; i++)
    {
        out = open(path, O_WRONLY | O_NONBLOCK);
        if (out < 0) usleep(5000);
    }
    assert(out >= 0);
    uint64_t t = now_us();
    char records[256];
    int n = snprintf(records, sizeof(records), "%llu NO_ENTRY | Conf:0.", (unsigned long long)t);
    assert(write(out, records, n) == n);
    usleep(30000);
    assert(!get_vehicle().no_entry_latched);
    t = now_us();
    n = snprintf(records, sizeof(records),
                 "99\n%llu SPEED_LIMIT | Conf:0.90\n%llu SPEED_LIMIT | Conf:0.95\n",
                 (unsigned long long)t, (unsigned long long)(t+1));
    usleep(1000);
    assert(write(out, records, n) == n);
    VehicleData latest = wait_for_frame(t+1);
    assert(latest.no_entry_latched && latest.speed_limit_until);
    pthread_mutex_lock(&state_lock);
    assert(event_count == 2 && queue_stats.merged == 1);
    assert(select_pending(now_us()) == SIGN_NO_ENTRY);
    assert(pending[SIGN_SPEED_LIMIT].expires_at == vehicle.speed_limit_until);
    pthread_mutex_unlock(&state_lock);

    uint64_t sent_id = pending[SIGN_SPEED_LIMIT].id;
    pthread_mutex_lock(&state_lock);
    queue_sign_event("SPEED_LIMIT", 0.99f, vehicle.speed_limit_until + 1);
    assert(pending[SIGN_SPEED_LIMIT].id != sent_id && event_count == 2);
    pthread_mutex_unlock(&state_lock);
    uint64_t later = now_us();
    n = snprintf(records, sizeof(records), "%llu STOP | Conf:1\n%llu NONE\n",
                 (unsigned long long)(t - 1), (unsigned long long)later);
    assert(write(out, records, n) == n);
    latest = wait_for_frame(later);
    assert(latest.stop_until == 0);
    assert(latest.detected_sign == SIGN_NONE && latest.confidence == 0);
    assert(latest.no_entry_latched);
    close(out);
    wait_for_frame(0);
    running = 0;
    assert(pthread_join(reader, NULL) == 0);
    running = 1; /* Exercise TX after the FIFO reader has exited. */
    t = now_us();
    vehicle = (VehicleData){.no_entry_latched = true, .distance_valid = true,
        .distance_time = t, .raw_distance = 50, .distance = 50};
    system_ready = true;
    atomic_store(&release_requested, 1);
    control_vehicle();
    assert(vehicle.no_entry_latched && !vehicle.release_hold_until);
    vehicle.frame_time = t;
    vehicle.no_entry_seen = t - SDV_SIGN_ENCOUNTER_GAP_US - 1;
    atomic_store(&release_requested, 1);
    control_vehicle();
    assert(!vehicle.no_entry_latched && vehicle.release_hold_until >= t + 3000000);
    assert(vehicle.target_duty == 0 && !strcmp(vehicle.state, "RELEASE_WAIT"));
    assert(pipe(ends) == 0);
    uart_fd = ends[1];
    char preview_path[128];
    snprintf(preview_path, sizeof(preview_path), "%s/latest.txt", tmp);
    FILE *preview = fopen(preview_path, "w");
    assert(preview);
    fputs("1970-01-01 00:19:30 | no_entry | Conf:0.85 | Action:stop_or_reroute | Speed:0\n", preview);
    assert(fclose(preview) == 0);
    assert(send_vehicle_status_from(preview_path) == 0);
    unlink(preview_path);
    char status[256] = {0};
    assert(read(ends[0], status, sizeof(status) - 1) > 0);
    assert(strstr(status, "SIGN:NO_ENTRY;CONF:0.85;") && strstr(status, "SRC:FILE;"));
    assert(bluetooth_queue_stats().tx_ok >= 2 && bluetooth_queue_stats().rx_bytes == 2);
    assert(strstr(status, "STATE:RELEASE_WAIT") && strstr(status, "TIMER:3;"));
    close(ends[0]); close(ends[1]); uart_fd = -1;
    t = vehicle.release_hold_until;
    vehicle.frame_time = vehicle.distance_time = t - 1;
    assert(calculate_safe_duty(&vehicle, t - 1) == 0);
    assert(calculate_safe_duty(&vehicle, t) == 50);
    vehicle.no_entry_latched = true;
    assert(calculate_safe_duty(&vehicle, t) == 0);
    unlink(path); rmdir(tmp);
    destroy_shared_state();
    puts("CRC, framing, renewal identity, record order, release countdown and disconnect: PASS");
}
