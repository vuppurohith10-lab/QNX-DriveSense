/*
 * display.c - ST7735 TFT dashboard: static layout, live fields,
 * cached updates and automatic display repair.
 */

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>

#include "config.h"
#include "ml_preview.h"
#include "control.h"
#include "display.h"
#include "gfx.h"
#include "safety.h"
#include "shared.h"
#include "sign_parser.h"
#include "spi.h"
#include "st7735.h"
#include "timeutil.h"
#include "traffic_sign.h"

/* ==================================================
 * DISPLAY CACHE
 * ================================================== */

#define CACHE_FIELDS 12

typedef struct
{
    char text[64];

    uint16_t color;

    int scale;

    bool valid;

} DisplayCache;

static DisplayCache cache[CACHE_FIELDS];

static int update_field(
    int id,
    int x, int y,
    int w, int h,
    const char *text,
    uint16_t color,
    int scale,
    bool center)
{
    DisplayCache *c = &cache[id];

    if (c->valid &&
        c->color == color &&
        c->scale == scale &&
        strcmp(c->text, text) == 0)
    {
        return 0;
    }

    if (buffered_text(
            x,y,w,h,
            text,
            color,SDV_BLACK,
            scale,center))
    {
        c->valid = false;

        return -1;
    }

    snprintf(c->text, sizeof(c->text), "%s", text);

    c->color = color;

    c->scale = scale;

    c->valid = true;

    return 0;
}

/* ==================================================
 * STATIC DASHBOARD
 * ================================================== */

#define STATIC_ITEMS 6

static int draw_static_item(int item)
{
    switch (item)
    {
    case 0:

        return buffered_text(0,0,128,14, "QNX SMART SDV", SDV_WHITE,SDV_BLUE, 2,true);

    case 1:

        return buffered_text(3,16,122,8, "AI TRAFFIC SIGN", SDV_CYAN,SDV_BLACK, 1,false);

    case 2:

        return fill_rect(2,47,124,1,SDV_GRAY);

    case 3:

        return buffered_text(3,49,122,8, "OBSTACLE DISTANCE", SDV_CYAN,SDV_BLACK, 1,false);

    case 4:

        return fill_rect(2,75,124,1,SDV_GRAY);

    default:

        return fill_rect(2,120,124,1,SDV_GRAY);
    }
}

static int draw_dashboard_static(void)
{
    memset(cache, 0, sizeof(cache));

    if (fill_rect(0,0,128,160,SDV_BLACK))
        return -1;

    for (int i = 0; i < STATIC_ITEMS; i++)
    {
        if (draw_static_item(i))
            return -1;
    }

    return 0;
}

/* ==================================================
 * LIVE DASHBOARD
 * ================================================== */

static int update_dashboard(void)
{
    pthread_mutex_lock(&state_lock);
    VehicleData d = vehicle;
    bool ready = system_ready;
    pthread_mutex_unlock(&state_lock);

    uint64_t now = now_us();

    describe_vehicle(&d, ready, now);
    d.mpu_valid = d.mpu_valid && now - d.mpu_time <= 250000ULL;

    static uint64_t next_dist = 0;
    static uint64_t next_mpu = 0;

    char text[64];

    const TrafficSign active = active_sign(&d, now);
    char sign[40];


    static uint64_t next_preview;
    static TrafficSign preview_sign;
    static float preview_conf;
    static bool preview_ok;
    if (now >= next_preview) {
        preview_ok = ml_preview_read(SDV_ML_PREVIEW_FILE, &preview_sign, &preview_conf);
        next_preview = now + 250000ULL;
    }
    bool preview = preview_ok;
    TrafficSign detected = preview ? preview_sign : SIGN_NONE;
    float shown_conf = preview ? preview_conf : 0;
    snprintf(sign, sizeof(sign), "%s", sign_name(detected));

    if (!preview)
        strcpy(sign, "FILE STALE");
    else if (detected == SIGN_NONE)
    {
        strcpy(sign, "NO SIGN");
    }
    else if (strcmp(sign, "SPEED_LIMIT") == 0)
    {
        strcpy(sign, "SPEED LIMIT");
    }

    for (int i = 0; sign[i]; i++)
    {
        if (sign[i] == '_')
            sign[i] = ' ';
    }

    uint16_t sign_color =
        !preview || detected == SIGN_NO_ENTRY ||
        detected == SIGN_STOP ?
        SDV_RED : (detected == SIGN_NONE ? SDV_GREEN : SDV_YELLOW);

    /* Traffic sign */

    if (update_field(
            0,2,25,124,12,
            sign,
            sign_color,
            strlen(sign) <= 10 ? 2 : 1,
            true))
    {
        return -1;
    }

    /* Confidence and timer */

    snprintf(
        text,
        sizeof(text),
        "FILE:%d%% ACT:%uS",
        (int)(shown_conf * 100 + 0.5f),
        sign_seconds(&d, active, now)
    );

    if (update_field(
            1,2,38,124,8,
            text,SDV_WHITE,1,true))
    {
        return -1;
    }

    /* Ultrasonic distance */

    bool valid = distance_is_valid(&d, now);

    float distance = safety_distance(&d);

    uint16_t distance_color = SDV_GREEN;

    if (!valid)
    {
        strcpy(text, "NO ECHO");

        distance_color = SDV_RED;
    }
    else
    {
        snprintf(text, sizeof(text), "%.1f CM", distance);

        if (distance <= SDV_STOP_DISTANCE)
            distance_color = SDV_RED;

        else if (distance <= SDV_SLOW_DISTANCE)
            distance_color = SDV_YELLOW;
    }

    if (now >= next_dist ||
        !cache[2].valid ||
        !valid ||
        distance <= SDV_STOP_DISTANCE)
    {
        if (update_field(
                2,2,58,124,15,
                text,distance_color,2,true))
        {
            return -1;
        }

        next_dist = now + SDV_DIST_REFRESH_US;
    }

    /* MPU status */

    snprintf(text, sizeof(text), "MPU6050: %s", d.mpu_valid ? "ONLINE" : "OFFLINE");

    if (update_field(
            3,3,77,122,9,
            text,
            d.mpu_valid ? SDV_CYAN : SDV_RED,
            1,false))
    {
        return -1;
    }

    if (now >= next_mpu ||
        !cache[4].valid ||
        !cache[5].valid ||
        !cache[6].valid)
    {
        if (d.mpu_valid)
        {
            snprintf(text, sizeof(text), "AX:%+.2f AY:%+.2f", d.ax,d.ay);
        }
        else
        {
            strcpy(text, "AX:-- AY:--");
        }

        if (update_field(
                4,3,88,122,9,
                text,SDV_WHITE,1,false))
        {
            return -1;
        }

        if (d.mpu_valid)
        {
            snprintf(text, sizeof(text), "AZ:%+.2f GX:%+.1f", d.az,d.gx);
        }
        else
        {
            strcpy(text, "AZ:-- GX:--");
        }

        if (update_field(
                5,3,98,122,9,
                text,SDV_WHITE,1,false))
        {
            return -1;
        }

        if (d.mpu_valid)
        {
            snprintf(text, sizeof(text), "GY:%+.1f GZ:%+.1f", d.gy,d.gz);
        }
        else
        {
            strcpy(text, "GY:-- GZ:--");
        }

        if (update_field(
                6,3,108,122,9,
                text,SDV_WHITE,1,false))
        {
            return -1;
        }

        next_mpu = now + SDV_MPU_REFRESH_US;
    }

    /* Vehicle mode */

    uint16_t mode_color = SDV_GREEN;

    const char *mode = d.mode;

    const char *action = d.action;

    if (!valid)
    {
        mode = "STOP";

        action = "SENSOR FAIL";
    }
    else if (distance <= SDV_STOP_DISTANCE)
    {
        mode = "STOP";

        action = "OBSTACLE STOP";
    }
    else if (d.no_entry_latched)
    {
        mode = "STOP";

        action = "NO ENTRY STOP";
    }

    if (strcmp(mode, "STOP") == 0)
        mode_color = SDV_RED;

    else if (strcmp(mode, "SLOW") == 0)
        mode_color = SDV_YELLOW;

    snprintf(text, sizeof(text), "MODE:%s", mode);

    if (update_field(
            7,3,122,122,9,
            text,mode_color,1,false))
    {
        return -1;
    }

    /* Motor PWM */

    snprintf(
        text,
        sizeof(text),
        "PWM:%d%% LIMIT:%d%%",
        d.actual_duty,
        calculate_safe_duty(&d, now)
    );

    if (update_field(
            8,3,132,122,9,
            text,SDV_YELLOW,1,false))
    {
        return -1;
    }

    /* Traffic sign action */

    if (update_field(
            9,2,142,124,9,
            action,
            mode_color,
            1,true))
    {
        return -1;
    }

    /* V2V indicator */

    if (update_field(
            10,2,152,124,8,
            d.uart_open ? "UART: OPEN" : "UART: OFFLINE",
            d.uart_open ? SDV_CYAN : SDV_RED,1,true))
    {
        return -1;
    }

    return 0;
}

/* ==================================================
 * DISPLAY THREAD
 * ================================================== */

void *display_thread(void *arg)
{
    (void)arg;

    while (running)
    {
        if (spi_init() != 0)
        {
            delay_ms(1000);

            continue;
        }

        if (st7735_init() == 0 &&
            draw_dashboard_static() == 0)
        {
            worker_online(W_TFT);
            printf("ST7735 DISPLAY ONLINE\n");

            uint64_t next = now_us();

            uint64_t next_repair = next + 1000000ULL;
            unsigned int item = 0;
            while (running)
            {
                if (now_us() >= next_repair)
                {
                    if (item < STATIC_ITEMS)
                    {
                        if (draw_static_item((int)item)) break;
                    }
                    else
                        cache[item - STATIC_ITEMS].valid = false;
                    item = (item + 1) % (STATIC_ITEMS + CACHE_FIELDS);
                    next_repair = now_us() + 1000000ULL;
                }
                if (update_dashboard())
                    break;

                wait_period(&next, SDV_DISPLAY_PERIOD_US);
            }
        }

        spi_close();

        if (running)
            delay_ms(1000);
    }

    return NULL;
}
