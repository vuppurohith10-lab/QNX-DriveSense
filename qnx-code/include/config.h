/*
 * config.h - Compile-time configuration for the QNX SDV.
 *
 * Pin numbers are BCM GPIO numbers. All timing values are in
 * microseconds unless the name says otherwise.
 */

#ifndef QNX_SDV_CONFIG_H
#define QNX_SDV_CONFIG_H

/* ==================================================
 * GPIO / PERIPHERAL CONFIGURATION
 * ================================================== */

#define SDV_GPIO_BASE 0xFE200000ULL
#define SDV_GPIO_SIZE 4096

/* L298N motor driver */

#define SDV_IN1   17
#define SDV_ENAB  18
#define SDV_IN2   27
#define SDV_IN3   22
#define SDV_IN4   24

/* HC-SR04 ultrasonic sensor */

#define SDV_TRIG     5
#define SDV_ECHO_PIN 6

/* Status LEDs */

#define SDV_LED_GREEN 16
#define SDV_LED_RED   20
#define SDV_LED_BLUE  23

/* ST7735 address-window offsets depend on the panel variant. */
#define SDV_TFT_COL_OFFSET 0
#define SDV_TFT_ROW_OFFSET 0

#define SDV_TFT_DC  12
#define SDV_TFT_RST 13

#define SDV_TFT_WIDTH  128
#define SDV_TFT_HEIGHT 160

#define SDV_SPI_DEVICE "/dev/io-spi/spi0/dev0"
#define SDV_SPI_SPEED  4000000
#define SDV_SPI_CHUNK  4096

/* MPU6050 */

#define SDV_I2C_DEVICE "/dev/i2c1"
#define SDV_MPU_ADDR   0x68

/* HC-05 Bluetooth */

#define SDV_UART_DEVICE "/dev/ser1"
#define SDV_HC05_TX_GPIO 14 /* Pi physical pin 8 -> HC-05 RXD */
#define SDV_HC05_RX_GPIO 15 /* Pi physical pin 10 <- HC-05 TXD */
#define SDV_HC05_BAUD 9600
#define SDV_VEHICLE_ID  "A1206"

/* AI detection file */

#define SDV_ML_FILE     "/data/home/qnxuser/ml-code/sdv_events.fifo"
#define SDV_ML_PREVIEW_FILE "/data/home/qnxuser/ml-code/latest.txt"
#define SDV_ML_PREVIEW_TIMEOUT_S 5
#define SDV_AI_TIMEOUT_US 2000000ULL
#define SDV_LOCK_FILE_PATH "/data/home/qnxuser/.qnxsdv_v2v.lock"
#define SDV_ML_CONF_MIN 0.50f

/* ==================================================
 * VEHICLE CONFIGURATION
 * ================================================== */

/* Hard ceiling on PWM duty (percent). No logic may exceed this. */

#define SDV_MAX_MOTOR_DUTY       50

#define SDV_NORMAL_DUTY          SDV_MAX_MOTOR_DUTY
#define SDV_SLOW_DUTY            30
#define SDV_PEDESTRIAN_DUTY      35
#define SDV_SPEED_LIMIT_DUTY     30
#define SDV_SPEED_BUMP_MIN_DUTY  20

#define SDV_STOP_DISTANCE 10.0f
#define SDV_SLOW_DISTANCE 25.0f

/* Traffic sign durations */

#define SDV_PEDESTRIAN_TIME_US     15000000ULL
#define SDV_SPEED_LIMIT_TIME_US    15000000ULL
#define SDV_SPEED_BUMP_TIME_US      7000000ULL
#define SDV_STOP_HOLD_TIME_US       3000000ULL
#define SDV_SIGN_ENCOUNTER_GAP_US   2000000ULL
#define SDV_BT_RENEWAL_US          1000000ULL

/* Sensor and control timing */

#define SDV_SENSOR_PERIOD_US      70000
#define SDV_SENSOR_STALE_US      300000ULL
#define SDV_ECHO_RISE_TIMEOUT_US  30000ULL
#define SDV_ECHO_FALL_TIMEOUT_US  30000ULL /* valid 2-400 cm echoes finish well before 30 ms */
/* Report, rather than automatically reject, long polling gaps. The output
 * uses the last observed HIGH (a safe lower bound on pulse width). */
#define SDV_ECHO_MAX_POLL_GAP_US    500ULL
#define SDV_ECHO_IDLE_TIMEOUT_US   30000ULL
#define SDV_ECHO_TRIGGER_MAX_US      250ULL
/* An HC-SR04 occasionally returns no echo (soft/angled target, motor noise).
 * Up to this many CONSECUTIVE misses keep the last good reading valid, but only
 * while it is younger than SDV_SENSOR_STALE_US, so the motor still fails closed
 * after ~300 ms without a good ping. Set to 0 for the strict rev10 behaviour
 * (every miss drops VALID and stops the motor). */
#define SDV_ECHO_MISS_TOLERANCE        2

#define SDV_CONTROL_PERIOD_US  10000
#define SDV_PWM_PERIOD_US      10000
#define SDV_ML_PERIOD_US       50000
#define SDV_MPU_PERIOD_US      20000
#define SDV_DISPLAY_PERIOD_US  20000
#define SDV_BT_PERIOD_US      500000

/* Display stability */

#define SDV_TFT_STRIP_ROWS      8
#define SDV_TFT_RETRIES         3

#define SDV_DIST_REFRESH_US     40000ULL
#define SDV_MPU_REFRESH_US      250000ULL

/* The high-priority ultrasonic worker must measure short echoes without
 * software-PWM interference. ENA is LOW during each ping and its IPC reply.
 * Reduced average motor torque is expected; never trade sensor integrity
 * for apparently higher duty on a moving vehicle. */
#define SDV_PWM_QUIET_DURING_RANGE 1

#define SDV_PRIORITY_MOTOR      30
#define SDV_PRIORITY_SENSOR     31
#define SDV_PRIORITY_CONTROL    25
#define SDV_PRIORITY_ML         18
#define SDV_PRIORITY_MPU        15
#define SDV_PRIORITY_BLUETOOTH  10
#define SDV_PRIORITY_DISPLAY     8

/* ==================================================
 * RGB565 COLOURS
 * ================================================== */

#define SDV_BLACK   0x0000
#define SDV_WHITE   0xFFFF
#define SDV_RED     0xF800
#define SDV_GREEN   0x07E0
#define SDV_BLUE    0x001F
#define SDV_YELLOW  0xFFE0
#define SDV_CYAN    0x07FF
#define SDV_ORANGE  0xFD20
#define SDV_GRAY    0x8410

#endif /* QNX_SDV_CONFIG_H */
