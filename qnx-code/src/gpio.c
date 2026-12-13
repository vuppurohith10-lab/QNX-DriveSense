/*
 * gpio.c - Direct BCM2711 GPIO register driver (memory-mapped).
 */

#include <stdio.h>
#include <stdint.h>
#include <stdatomic.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <hw/inout.h>

#include "config.h"
#include "gpio.h"
#include "pwm.h"
#include "shared.h"

#define GPSET0 (0x1C / 4)
#define GPCLR0 (0x28 / 4)
#define GPLEV0 (0x34 / 4)

static volatile uint32_t *gpio = NULL;

/* Published only for the lifetime of a valid mapping. */
_Static_assert(ATOMIC_POINTER_LOCK_FREE == 2, "Fault path requires lock-free pointer access");
static _Atomic(volatile uint32_t *) emergency_regs;
static atomic_int emergency_latched = 0;

#define MOTOR_MASK ((1U << SDV_ENAB) | (1U << SDV_IN1) | (1U << SDV_IN2) | (1U << SDV_IN3) | (1U << SDV_IN4))


void gpio_emergency_off(void)
{
    atomic_store(&emergency_latched, 1);
    volatile uint32_t *regs = atomic_load_explicit(&emergency_regs, memory_order_acquire);
    if (regs) {
        /* Permanently inhibit software PWM after emergency shutdown. */
        regs[GPCLR0] = MOTOR_MASK;
        uint32_t fsel = regs[1];
        regs[1] = (fsel & ~(7u << 24)) | (1u << 24);
        (void)regs[1];
    }
}

void gpio_motor_enable(int high)
{
    if (!gpio) return;
    if (high && running && !atomic_load(&emergency_latched)) {
        gpio[GPSET0] = 1u << SDV_ENAB;
        if (!running || atomic_load(&emergency_latched))
            gpio[GPCLR0] = 1u << SDV_ENAB;
    } else {
        gpio[GPCLR0] = 1u << SDV_ENAB;
    }
}

/* L298N forward on both motors: IN1/IN3 high, IN2/IN4 low (as in the
 * working single-file driver). Re-asserted each PWM cycle. */
void gpio_motor_forward(void)
{
    if (!gpio || atomic_load(&emergency_latched)) return;
    gpio[GPCLR0] = (1u << SDV_IN2) | (1u << SDV_IN4);
    gpio[GPSET0] = (1u << SDV_IN1) | (1u << SDV_IN3);
}

void gpio_mode(int pin, int output)
{
    unsigned int reg = pin / 10;

    unsigned int shift = (pin % 10) * 3;

    uint32_t value = gpio[reg];

    value &= ~(7U << shift);

    if (output)
        value |= 1U << shift;

    gpio[reg] = value;
}

void gpio_write(int pin, int value)
{
    if (value)
        gpio_set_mask(1U << pin);
    else
        gpio[GPCLR0] = 1U << pin;
}

int gpio_read(int pin)
{
    return (gpio[GPLEV0] >> pin) & 1U;
}

void gpio_set_mask(uint32_t mask)
{
    /* Motor latches are set only during single-threaded initialization. */
    gpio[GPSET0] = mask & ~MOTOR_MASK;
}

void gpio_clear_mask(uint32_t mask)
{
    gpio[GPCLR0] = mask;
}

int gpio_init(void)
{
    if (ThreadCtl(_NTO_TCTL_IO_LEVEL, (void *)_NTO_IO_LEVEL_1) == -1) {
        perror("gpio I/O privilege failure");
        return -1;
    }

    gpio = mmap_device_memory(
        NULL,
        SDV_GPIO_SIZE,
        PROT_READ | PROT_WRITE | PROT_NOCACHE,
        0,
        SDV_GPIO_BASE
    );

    if (gpio == MAP_FAILED)
    {
        gpio = NULL;

        perror("GPIO mmap");

        return -1;
    }

    atomic_store_explicit(&emergency_regs, gpio, memory_order_release);

    /* Preload LOW before selecting GPIO output mode. */
    gpio_write(SDV_ENAB, 0);
    gpio_mode(SDV_ENAB, 1);
    gpio_write(SDV_ENAB, 0);

    int outputs[] =
    {
        SDV_ENAB,
        SDV_IN1, SDV_IN2, SDV_IN3, SDV_IN4,

        SDV_TRIG,

        SDV_LED_GREEN,
        SDV_LED_RED,
        SDV_LED_BLUE,

        SDV_TFT_DC,
        SDV_TFT_RST
    };

    for (unsigned int i = 0;
         i < sizeof(outputs) / sizeof(outputs[0]);
         i++)
    {
        gpio_write(outputs[i], 0);

        gpio_mode(outputs[i], 1);
    }

    gpio_mode(SDV_ECHO_PIN, 0);
    gpio_write(SDV_LED_RED, 1);

    gpio_write(SDV_TFT_DC, 1);
    gpio_write(SDV_TFT_RST, 1);

    if (pwm_init() != 0) {
        perror("Software PWM initialization");
        gpio_release();
        return -1;
    }
    /* Fixed forward direction. Workers never raise these GPIO latches. */
    gpio[GPSET0] = (1u << SDV_IN1) | (1u << SDV_IN3);
    gpio_mode(SDV_ENAB, 1);
    printf("SOFTWARE PWM: GPIO18, nominal 100 Hz\n");
    printf("GPIO INITIALIZED\n");

    return 0;
}

void gpio_release(void)
{
    if (gpio)
    {
        gpio_emergency_off();
        atomic_store_explicit(&emergency_regs, NULL, memory_order_release);
        pwm_release();
        munmap_device_memory(
            (void *)gpio,
            SDV_GPIO_SIZE
        );

        gpio = NULL;
    }
}
