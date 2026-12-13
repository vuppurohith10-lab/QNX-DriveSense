/*
 * st7735.c - ST7735 TFT controller driver.
 */

#include "config.h"
#include "gpio.h"
#include "spi.h"
#include "st7735.h"
#include "timeutil.h"

int tft_command(uint8_t command)
{
    gpio_write(SDV_TFT_DC, 0);

    return spi_write(&command, 1);
}

int tft_data(
    const uint8_t *data,
    size_t length)
{
    gpio_write(SDV_TFT_DC, 1);

    return spi_write(data, length);
}

int tft_command_data(
    uint8_t command,
    const uint8_t *data,
    size_t length)
{
    if (tft_command(command) != 0)
        return -1;

    return tft_data(data, length);
}

int tft_set_window(
    int x0, int y0,
    int x1, int y1)
{
    x0 += SDV_TFT_COL_OFFSET;
    x1 += SDV_TFT_COL_OFFSET;
    y0 += SDV_TFT_ROW_OFFSET;
    y1 += SDV_TFT_ROW_OFFSET;
    uint8_t col[] =
    {
        (uint8_t)(x0 >> 8),
        (uint8_t)x0,
        (uint8_t)(x1 >> 8),
        (uint8_t)x1
    };

    uint8_t row[] =
    {
        (uint8_t)(y0 >> 8),
        (uint8_t)y0,
        (uint8_t)(y1 >> 8),
        (uint8_t)y1
    };

    if (tft_command_data(0x2A, col, 4))
        return -1;

    if (tft_command_data(0x2B, row, 4))
        return -1;

    return tft_command(0x2C);
}

int st7735_init(void)
{
    gpio_write(SDV_TFT_RST, 1);
    delay_ms(50);

    gpio_write(SDV_TFT_RST, 0);
    delay_ms(100);

    gpio_write(SDV_TFT_RST, 1);
    delay_ms(150);

    if (tft_command(0x01))
        return -1;

    delay_ms(150);

    if (tft_command(0x11))
        return -1;

    delay_ms(120);

    const uint8_t b1[] = {0x01,0x2C,0x2D};
    const uint8_t b4[] = {0x07};

    const uint8_t c0[] = {0xA2,0x02,0x84};
    const uint8_t c1[] = {0xC5};
    const uint8_t c2[] = {0x0A,0x00};
    const uint8_t c3[] = {0x8A,0x2A};
    const uint8_t c4[] = {0x8A,0xEE};
    const uint8_t c5[] = {0x0E};

    const uint8_t format[] = {0x05};
    const uint8_t madctl[] = {0xC8};

    const uint8_t gamma1[] =
    {
        0x02,0x1C,0x07,0x12,
        0x37,0x32,0x29,0x2D,
        0x29,0x25,0x2B,0x39,
        0x00,0x01,0x03,0x10
    };

    const uint8_t gamma2[] =
    {
        0x03,0x1D,0x07,0x06,
        0x2E,0x2C,0x29,0x2D,
        0x2E,0x2E,0x37,0x3F,
        0x00,0x00,0x02,0x10
    };

    if (tft_command_data(0xB1,b1,sizeof(b1)) ||
        tft_command_data(0xB4,b4,sizeof(b4)) ||
        tft_command_data(0xC0,c0,sizeof(c0)) ||
        tft_command_data(0xC1,c1,sizeof(c1)) ||
        tft_command_data(0xC2,c2,sizeof(c2)) ||
        tft_command_data(0xC3,c3,sizeof(c3)) ||
        tft_command_data(0xC4,c4,sizeof(c4)) ||
        tft_command_data(0xC5,c5,sizeof(c5)) ||
        tft_command_data(0x3A,format,1) ||
        tft_command_data(0x36,madctl,1) ||
        tft_command_data(0xE0,gamma1,16) ||
        tft_command_data(0xE1,gamma2,16))
    {
        return -1;
    }

    if (tft_command(0x20) ||
        tft_command(0x13))
    {
        return -1;
    }

    delay_ms(10);

    if (tft_command(0x29))
        return -1;

    delay_ms(100);

    return 0;
}
