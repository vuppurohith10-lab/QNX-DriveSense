/*
 * st7735.h - ST7735 TFT controller driver.
 */

#ifndef QNX_SDV_ST7735_H
#define QNX_SDV_ST7735_H

#include <stddef.h>
#include <stdint.h>

int tft_command(uint8_t command);

int tft_data(const uint8_t *data, size_t length);

int tft_command_data(uint8_t command,
                     const uint8_t *data,
                     size_t length);

int tft_set_window(int x0, int y0, int x1, int y1);

int st7735_init(void);

/* Re-sends pixel format, scan direction and display-on commands. */

#endif /* QNX_SDV_ST7735_H */
