/*
 * main.c - QNX-based SDV with AI traffic sign detection and V2V.
 *
 * Raspberry Pi 4B / QNX Neutrino 8.0
 * Native QNX RTOS: direct GPIO register PWM and ultrasonic I/O.
 *
 * Distance policy: stop <= 10 cm; slow > 10 to 25 cm; clear > 25 cm.
 *
 * Hardware:
 *   L298N Motor Driver
 *   HC-SR04 Ultrasonic Sensor
 *   MPU6050 Accelerometer + Gyroscope
 *   ST7735 SPI TFT Display
 *   HC-05 Bluetooth Module
 *   Red, Green and Blue LEDs
 *
 * AI signs:
 *   NO_ENTRY, PEDESTRIAN_CROSSING, SPEED_BUMP, STOP, SPEED_LIMIT
 */

#include <signal.h>
#include <sys/neutrino.h>
#include <fcntl.h>
#include <errno.h>
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#include <unistd.h>
#include <stdio.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "ai_detection.h"
#include "ml_preview.h"
#include "sign_parser.h"
#include "bluetooth.h"
#include "config.h"
#include "control.h"
#include "control_ipc.h"
#include "sdv_log.h"
#include "display.h"
#include "gpio.h"
#include "motor.h"
#include "mpu6050.h"
#include "rt_thread.h"
#include "shared.h"
#include "safety.h"
#include "timeutil.h"
#include "ultrasonic.h"

#define THREAD_COUNT 7

typedef void *(*Worker)(void *);
typedef struct
{
    Worker worker;
    _Alignas(16) unsigned char stack[65536];
} FaultContext;

static FaultContext contexts[THREAD_COUNT + 1];

static int install_stack(FaultContext *context)
{
    stack_t stack = {.ss_sp = context->stack, .ss_size = sizeof(context->stack)};
    return sigaltstack(&stack, NULL);
}

static void *start_worker(void *arg)
{
    FaultContext *context = arg;
    if (install_stack(context) < 0)
    {
        gpio_emergency_off();
        running = 0;
        perror("worker sigaltstack");
        return (void *)1;
    }
    return context->worker(NULL);
}

static void signal_handler(int sig)
{
    (void)sig;

    running = 0;
}

static void fatal_handler(int sig)
{
    running = 0;
    gpio_emergency_off();
    /* SA_RESETHAND restores the default. Deliver the signal to this thread. */
    if (raise(sig) != 0)
        _Exit(128 + sig);
}

static void request_release(int sig)
{
    (void)sig;
    atomic_store(&release_requested, 1);
}

static int setup_fault_handlers(void)
{
    const int faults[] = {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE};
    struct sigaction fatal = {0};
    fatal.sa_handler = fatal_handler;
    fatal.sa_flags = SA_RESETHAND | SA_NODEFER | SA_ONSTACK;
    sigemptyset(&fatal.sa_mask);
    for (size_t i = 0; i < sizeof(faults) / sizeof(faults[0]); i++)
        if (sigaction(faults[i], &fatal, NULL) < 0)
            return -1;
    return atexit(gpio_emergency_off);
}

static void print_banner(void)
{
    printf("\n");
    printf("====================================\n");
    printf(" QNX SMART SOFTWARE DEFINED VEHICLE\n");
    printf(" RASPBERRY PI 4B / QNX 8.0\n");
    printf(" L298N MOTOR CONTROL\n");
    printf(" AI TRAFFIC SIGN DETECTION\n");
    printf(" HC-05 V2V COMMUNICATION\n");
    printf("====================================\n");
}

static void print_status(void)
{
    VehicleData d = get_vehicle();

    const BluetoothQueueStats stats = bluetooth_queue_stats();
    TrafficSign file_sign = SIGN_NONE;
    float file_conf = 0;
    bool file_ok = ml_preview_read(SDV_ML_PREVIEW_FILE, &file_sign, &file_conf);

    printf(
        "FILE_SIGN:%s | FILE_CONF:%.2f | FIFO_SIGN:%s | "
        "UART:%s TX_OK:%" PRIu64 " TX_ERR:%" PRIu64 " RX_BYTES:%" PRIu64 " | "
        "RAW:%.1f CM | "
        "DIST:%.1f CM | "
        "VALID:%d | "
        "MODE:%s | "
        "STATE:%s | "
        "PWM_CMD:%d%% | "
        "DRIVE_GATE:%s | "
        "LIMIT:%d%% | "
        "TIMER:%uS | "
        "ACTION:%s | "
        "MPU_VALID:%d AX:%.2f AY:%.2f AZ:%.2f | "
        "GX:%.1f GY:%.1f GZ:%.1f | "
        "ECHO_FAULTS:%u | ECHO_ATTEMPTS:%" PRIu64 " | ECHO_TIMING:%" PRIu64 " | ECHO_TRIGGER:%" PRIu64 " | "
        "ECHO_STUCK:%" PRIu64 " | ECHO_NO_RISE:%" PRIu64 " | ECHO_NO_FALL:%" PRIu64 " | ECHO_RANGE:%" PRIu64 " | "
        "ECHO_OK:%" PRIu64 " | ECHO_SLOW_POLL:%" PRIu64 " | ECHO_LAST:%s | ECHO_WIDTH:%uus | ECHO_MAX_GAP:%uus | ECHO_RISE:%uus | MISS_STREAK:%u | "
        "RENEWALS_MERGED:%u | QUEUE_EXPIRED:%u\n",

        file_ok ? sign_name(file_sign) : "FILE_STALE",
        file_ok ? file_conf : 0.0, d.sign,
        d.uart_open ? "OPEN" : "OFFLINE", stats.tx_ok, stats.tx_errors, stats.rx_bytes,

        d.raw_distance,

        d.distance,

        distance_is_valid(&d, now_us()),

        d.mode,

        d.state,

        d.actual_duty,
        !system_ready ? "NOT_READY" :
        calculate_safe_duty(&d, now_us()) == 0 ? "SAFETY_STOP" : "PERMITTED",

        d.target_duty,

        d.timer,

        d.action,

        d.mpu_valid, d.ax,d.ay,d.az,

        d.gx,d.gy,d.gz,

        d.echo_faults, d.echo_attempts, d.echo_timing_faults, d.echo_trigger_faults,
        d.echo_stuck_high, d.echo_no_rise, d.echo_no_fall, d.echo_range_faults,
        d.echo_good_samples, d.echo_slow_polls, ultrasonic_error_name(d.echo_last_error),
        (unsigned)d.echo_width_us, (unsigned)d.echo_max_gap_us,
        (unsigned)d.echo_rise_us, (unsigned)d.echo_miss_streak,
        stats.merged, stats.expired
    );

    fflush(stdout);
}

int main(int argc, char **argv)
{
    pthread_t threads[THREAD_COUNT];

    void *(*workers[THREAD_COUNT])(void *) =
    {
        motor_thread,
        ultrasonic_thread,
        control_thread,
        ml_thread,
        mpu_thread,
        bluetooth_thread,
        display_thread
    };

    const char *names[THREAD_COUNT] =
    {
        "L298N MOTOR",
        "ULTRASONIC",
        "VEHICLE CONTROL",
        "AI DETECTION",
        "MPU6050",
        "HC-05 V2V",
        "ST7735 DISPLAY"
    };

    const int policies[THREAD_COUNT] = { SCHED_FIFO, SCHED_FIFO, SCHED_FIFO,
                                         SCHED_FIFO, SCHED_FIFO, SCHED_FIFO, SCHED_FIFO };
    int priorities[THREAD_COUNT] =
    {
        SDV_PRIORITY_MOTOR,
        SDV_PRIORITY_SENSOR,
        SDV_PRIORITY_CONTROL,
        SDV_PRIORITY_ML,
        SDV_PRIORITY_MPU,
        SDV_PRIORITY_BLUETOOTH,
        SDV_PRIORITY_DISPLAY
    };

    int created = 0;

    struct sigaction action = {0};
    action.sa_handler = signal_handler;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGQUIT, &action, NULL) == -1)
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    /* Keep this descriptor open for the life of the process. */
    int lock_fd = open(SDV_LOCK_FILE_PATH, O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    struct flock owner = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
    if (lock_fd < 0 || fcntl(lock_fd, F_SETLK, &owner) < 0)
    {
        perror("Cannot take exclusive ownership of vehicle GPIO");
        return EXIT_FAILURE;
    }

    const bool bench = argc == 2 && !strcmp(argv[1], "--motor-test-wheels-raised");
    if (argc != 1 && !bench)
    {
        /* Keep the same GPIO ownership lock across bus setup and operation. */
        if (argc != 3 || (strcmp(argv[1], "--setup-only") && strcmp(argv[1], "--setup-run")))
            return EXIT_FAILURE;
        char *args[] = {"sh", argv[2], NULL};
        pid_t child;
        int status;
        int err = posix_spawn(&child, "/bin/sh", NULL, NULL, args, environ);
        if (err) { fprintf(stderr, "Bus setup: %s\n", strerror(err)); return EXIT_FAILURE; }
        pid_t done;
        do { done = waitpid(child, &status, 0); } while (done < 0 && errno == EINTR);
        if (done < 0 || !WIFEXITED(status) || WEXITSTATUS(status) || !running)
            return EXIT_FAILURE;
        if (!strcmp(argv[1], "--setup-only"))
            return EXIT_SUCCESS;
    }
    if (install_stack(&contexts[THREAD_COUNT]) < 0 || setup_fault_handlers() != 0)
    {
        fputs("Cannot install motor emergency cleanup\n", stderr);
        return EXIT_FAILURE;
    }
    /* A disabled demo release consumes SIGUSR1 without terminating the controller. */
    const char *allow_release = getenv("SDV_ALLOW_NO_ENTRY_RELEASE");
    action.sa_handler = allow_release && strcmp(allow_release, "1") == 0 ?
                        request_release : SIG_IGN;
    if (sigaction(SIGUSR1, &action, NULL) < 0)
    {
        perror("sigaction SIGUSR1");
        return EXIT_FAILURE;
    }
    struct _clockperiod tick;
    if (ClockPeriod(CLOCK_REALTIME, NULL, &tick, 0) == 0)
        printf("QNX system timer period: %lu ns\n", (unsigned long)tick.nsec);
    else
        perror("ClockPeriod");

    print_banner();

    int rc = init_shared_state();

    if (rc != 0)
    {
        fprintf(
            stderr,
            "Shared state initialization: %s\n",
            strerror(rc)
        );

        return EXIT_FAILURE;
    }

    if (gpio_init() != 0)
    {
        destroy_shared_state();

        return EXIT_FAILURE;
    }

    motor_stop();
    if (bench) {
        int result = motor_bench_test();
        gpio_release();
        destroy_shared_state();
        return result ? EXIT_FAILURE : EXIT_SUCCESS;
    }

    gpio_write(SDV_LED_RED, 1);
    gpio_write(SDV_LED_GREEN, 0);
    gpio_write(SDV_LED_BLUE, 0);

    if (control_ipc_open() < 0) {
        perror("control IPC");
        gpio_release();
        destroy_shared_state();
        return EXIT_FAILURE;
    }
    sdv_log_init();

    /* Create all real-time threads */

    for (int i = 0; i < THREAD_COUNT; i++)
    {
        if (!running)
            break;

        contexts[i].worker = workers[i];
        rc = create_rt_thread(
            &threads[i],
            start_worker, &contexts[i],
            policies[i], priorities[i],
            names[i]
        );

        if (rc != 0)
        {
            running = 0;

            break;
        }

        created++;
    }

    /*
     * Do not allow motor operation until
     * all threads have been created.
     */

    /* Acknowledgements follow the first successful initialization of each worker. */
    unsigned last = ~0u;
    while (created == THREAD_COUNT && running && (atomic_load(&online_workers) & (W_MOTOR|W_SENSOR|W_CONTROL|W_AI)) != (W_MOTOR|W_SENSOR|W_CONTROL|W_AI)) {
        unsigned bits = atomic_load(&online_workers);
        if (bits != last) {
            fputs("Waiting for", stderr);
            for (int i = 0; i < THREAD_COUNT; i++)
                if (!(bits & (1u << i))) fprintf(stderr, " [%s]", names[i]);
            fputc('\n', stderr);
            last = bits;
        }
        delay_ms(20);
    }
    if (created == THREAD_COUNT && running)
    {
        pthread_mutex_lock(&state_lock);

        system_ready = true;

        pthread_mutex_unlock(&state_lock);

        printf("\n");
        printf("REQUIRED WORKERS INITIALIZED (optional devices may retry)\n");
        printf("VEHICLE CONTROLLER RUNNING\n");
        printf("\n");
    }

    /* Optional 4Hz diagnostics; normal terminal remains at 1Hz. */
    const char *sonar_debug = getenv("SDV_SONAR_DEBUG");
    const unsigned status_ms = sonar_debug && strcmp(sonar_debug, "1") == 0 ? 250 : 1000;

    /* Terminal monitoring */

    while (running)
    {
        print_control_notices();
        print_status();

        delay_ms(status_ms);
    }

    /* Safe shutdown */

    running = 0;

    pthread_mutex_lock(&state_lock);

    system_ready = false;

    motor_stop();

    pthread_cond_broadcast(&bt_cond);

    pthread_mutex_unlock(&state_lock);

    gpio_emergency_off();
    struct timespec deadline;
    if (clock_gettime(CLOCK_MONOTONIC, &deadline) < 0) _Exit(EXIT_FAILURE);
    deadline.tv_sec += 2;

    bool worker_failed = false;
    for (int i = 0; i < created; i++)
    {
        void *result = NULL;
        if (pthread_timedjoin_monotonic(threads[i], &result, &deadline) != 0)
        {
            gpio_emergency_off();
            _Exit(EXIT_FAILURE);
        }
        if (result != NULL)
            worker_failed = true;
    }

    motor_stop();

    gpio_write(SDV_LED_RED, 0);
    gpio_write(SDV_LED_GREEN, 0);
    gpio_write(SDV_LED_BLUE, 0);

    gpio_release();

    destroy_shared_state();

    control_ipc_close();
    puts(worker_failed ? "Stopped after worker error" : "Motor disabled");
    close(lock_fd);

    return created == THREAD_COUNT && !worker_failed ?
           EXIT_SUCCESS :
           EXIT_FAILURE;
}
