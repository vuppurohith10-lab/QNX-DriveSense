/*
 * gpio.h - Direct BCM2711 GPIO register driver (memory-mapped).
 */

#ifndef QNX_SDV_GPIO_H
#define QNX_SDV_GPIO_H

#include <stdint.h>

int gpio_init(void);
void gpio_emergency_off(void);
void gpio_motor_enable(int high);
void gpio_motor_forward(void);
void gpio_release(void);

void gpio_mode(int pin, int output);
void gpio_write(int pin, int value);
int gpio_read(int pin);

/* Write several pins at once (bit mask of BCM pin numbers). */
void gpio_set_mask(uint32_t mask);
void gpio_clear_mask(uint32_t mask);

#endif /* QNX_SDV_GPIO_H */
