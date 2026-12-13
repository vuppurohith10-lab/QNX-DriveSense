/*
 * gfx.c - Buffered text and rectangle rendering with a 3x5 font.
 *
 * Text is rendered into pixel_buffer and sent to the display in small
 * independent strips so a single SPI failure only costs one retry.
 */

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

#include "config.h"
#include "gfx.h"
#include "shared.h"
#include "st7735.h"
#include "timeutil.h"

/* ==================================================
 * 3x5 DISPLAY FONT
 * ================================================== */

static const uint8_t font[36][5] =
{
    {7,5,5,5,7},
    {2,6,2,2,7},
    {7,1,7,4,7},
    {7,1,7,1,7},
    {5,5,7,1,1},
    {7,4,7,1,7},
    {7,4,7,5,7},
    {7,1,2,2,2},
    {7,5,7,5,7},
    {7,5,7,1,7},

    {2,5,7,5,5},
    {6,5,6,5,6},
    {3,4,4,4,3},
    {6,5,5,5,6},
    {7,4,6,4,7},
    {7,4,6,4,4},
    {3,4,5,5,3},
    {5,5,7,5,5},
    {7,2,2,2,7},
    {1,1,1,5,2},
    {5,5,6,5,5},
    {4,4,4,4,7},
    {5,7,7,5,5},
    {5,7,7,7,5},
    {2,5,5,5,2},
    {6,5,6,4,4},
    {7,5,5,7,1},
    {6,5,6,5,5},
    {3,4,2,1,6},
    {7,2,2,2,2},
    {5,5,5,5,7},
    {5,5,5,5,2},
    {5,5,7,7,5},
    {5,5,2,5,5},
    {5,5,2,2,2},
    {7,1,2,4,7}
};

static void get_glyph(
    char c,
    uint8_t glyph[5])
{
    c = (char)toupper((unsigned char)c);

    memset(glyph, 0, 5);

    if (c >= '0' && c <= '9')
        memcpy(glyph, font[c - '0'], 5);

    else if (c >= 'A' && c <= 'Z')
        memcpy(glyph, font[10 + c - 'A'], 5);

    else if (c == '.')
        glyph[4] = 2;

    else if (c == ':')
    {
        glyph[1] = 2;
        glyph[3] = 2;
    }
    else if (c == '-')
        glyph[2] = 7;

    else if (c == '+')
    {
        glyph[1] = 2;
        glyph[2] = 7;
        glyph[3] = 2;
    }
    else if (c == '%')
    {
        const uint8_t g[] = {5,1,2,4,5};

        memcpy(glyph, g, 5);
    }
    else if (c == '_')
        glyph[4] = 7;

    else if (c == '/')
    {
        const uint8_t g[] = {1,1,2,4,4};

        memcpy(glyph, g, 5);
    }
}

/* ==================================================
 * BUFFERED RENDERING
 * ================================================== */

static uint8_t pixel_buffer[
    SDV_TFT_WIDTH * SDV_TFT_HEIGHT * 2
];

int buffered_text(
    int x, int y,
    int w, int h,
    const char *text,
    uint16_t fg,
    uint16_t bg,
    int scale,
    bool center)
{
    if (x < 0 || y < 0 ||
        w <= 0 || h <= 0 ||
        x + w > SDV_TFT_WIDTH ||
        y + h > SDV_TFT_HEIGHT ||
        scale < 1)
    {
        return -1;
    }

    size_t bytes = (size_t)w * h * 2;

    uint8_t fg_hi = (uint8_t)(fg >> 8);
    uint8_t fg_lo = (uint8_t)fg;

    uint8_t bg_hi = (uint8_t)(bg >> 8);
    uint8_t bg_lo = (uint8_t)bg;

    if (bg_hi == bg_lo)
    {
        memset(pixel_buffer, bg_lo, bytes);
    }
    else
    {
        for (size_t i = 0; i < bytes; i += 2)
        {
            pixel_buffer[i] = bg_hi;

            pixel_buffer[i + 1] = bg_lo;
        }
    }

    int length = (int)strlen(text);

    int text_width =
        length > 0 ?
        (length * 4 - 1) * scale : 0;

    int start_x =
        center ? (w - text_width) / 2 : 0;

    int start_y = (h - 5 * scale) / 2;

    if (start_x < 0)
        start_x = 0;

    if (start_y < 0)
        start_y = 0;

    for (int i = 0; i < length; i++)
    {
        int char_x =
            start_x + i * 4 * scale;

        if (char_x >= w)
            break;

        uint8_t glyph[5];

        get_glyph(text[i], glyph);

        for (int row = 0; row < 5; row++)
        {
            for (int col = 0; col < 3; col++)
            {
                if (!(glyph[row] &
                      (1U << (2 - col))))
                {
                    continue;
                }

                for (int sy = 0; sy < scale; sy++)
                {
                    int py =
                        start_y + row * scale + sy;

                    if (py >= h)
                        continue;

                    for (int sx = 0; sx < scale; sx++)
                    {
                        int px =
                            char_x + col * scale + sx;

                        if (px >= w)
                            continue;

                        size_t index =
                            ((size_t)py * w + px) * 2;

                        pixel_buffer[index] = fg_hi;

                        pixel_buffer[index + 1] =
                            fg_lo;
                    }
                }
            }
        }
    }

    /* Transfer small independent strips */

    for (int row = 0;
         row < h;
         row += SDV_TFT_STRIP_ROWS)
    {
        if (!running)
            return -1;

        int rows = h - row;

        if (rows > SDV_TFT_STRIP_ROWS)
            rows = SDV_TFT_STRIP_ROWS;

        int retry;

        for (retry = 0;
             retry < SDV_TFT_RETRIES;
             retry++)
        {
            if (tft_set_window(
                    x,
                    y + row,
                    x + w - 1,
                    y + row + rows - 1) == 0 &&
                tft_data(
                    pixel_buffer +
                    (size_t)row * w * 2,
                    (size_t)rows * w * 2) == 0)
            {
                break;
            }

            delay_ms(2);
        }

        if (retry == SDV_TFT_RETRIES)
            return -1;
    }

    return 0;
}

int fill_rect(
    int x, int y,
    int w, int h,
    uint16_t color)
{
    return buffered_text(
        x,y,w,h,
        "",
        color,color,
        1,false
    );
}
