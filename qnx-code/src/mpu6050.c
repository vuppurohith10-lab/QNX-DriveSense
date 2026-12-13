/*
 * mpu6050.c - MPU6050 accelerometer / gyroscope over I2C.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "device_request.h"
#include <hw/i2c.h>

#include "config.h"
#include "mpu6050.h"
#include "shared.h"
#include "timeutil.h"

static int i2c_fd = -1;

static int mpu_write(
    uint8_t reg,
    uint8_t value)
{
    struct
    {
        i2c_send_t hdr;
        uint8_t data[2];

    } msg;

    memset(&msg, 0, sizeof(msg));

    msg.hdr.slave.addr = SDV_MPU_ADDR;
    msg.hdr.slave.fmt = I2C_ADDRFMT_7BIT;

    msg.hdr.len = 2;
    msg.hdr.stop = 1;

    msg.data[0] = reg;
    msg.data[1] = value;

    return device_request(
        i2c_fd,
        DCMD_I2C_SEND,
        &msg,
        sizeof(msg)
    ) == EOK ? 0 : -1;
}

static int mpu_read(
    uint8_t reg,
    uint8_t *data,
    unsigned int length)
{
    struct
    {
        i2c_sendrecv_t hdr;
        uint8_t data[32];

    } msg;

    if (length == 0 ||
        length > sizeof(msg.data))
    {
        return -1;
    }

    memset(&msg, 0, sizeof(msg));

    msg.hdr.slave.addr = SDV_MPU_ADDR;
    msg.hdr.slave.fmt = I2C_ADDRFMT_7BIT;

    msg.hdr.send_len = 1;
    msg.hdr.recv_len = length;
    msg.hdr.stop = 1;

    msg.data[0] = reg;

    int rc = device_request(
        i2c_fd,
        DCMD_I2C_SENDRECV,
        &msg,
        sizeof(i2c_sendrecv_t) + length
    );

    if (rc != EOK)
        return -1;

    memcpy(data, msg.data, length);

    return 0;
}

static int mpu_init(void)
{
    const char *path = getenv("SDV_I2C_DEVICE");
    if (!path || !*path)
        path = SDV_I2C_DEVICE;
    i2c_fd = open(path, O_RDWR);

    if (i2c_fd < 0)
        return -1;

    uint8_t who = 0;

    if (mpu_read(0x75, &who, 1) != 0 ||
        (who != 0x68 &&
         who != 0x70 &&
         who != 0x72))
    {
        goto fail;
    }

    if (mpu_write(0x6B, 0x01))
        goto fail;
    delay_ms(100);

    if (mpu_write(0x19, 0x07) ||
        mpu_write(0x1A, 0x03) ||
        mpu_write(0x1B, 0x00) ||
        mpu_write(0x1C, 0x00))
    {
        goto fail;
    }

    worker_online(W_IMU);
    printf("MPU6050 ONLINE\n");

    return 0;

fail:

    close(i2c_fd);

    i2c_fd = -1;

    return -1;
}

static int16_t raw16(const uint8_t *p)
{
    return (int16_t)(
        ((uint16_t)p[0] << 8) | p[1]
    );
}

void *mpu_thread(void *arg)
{
    (void)arg;

    uint64_t next = now_us();

    while (running)
    {
        if (i2c_fd < 0)
        {
            if (mpu_init() != 0)
            {
                delay_ms(1000);
                continue;
            }

            next = now_us();
        }

        uint8_t data[14];

        uint64_t captured = now_us();
        int rc = mpu_read(
            0x3B,
            data,
            14
        );

        pthread_mutex_lock(&state_lock);

        if (rc == 0)
        {
            vehicle.ax =
                raw16(data) / 16384.0f;

            vehicle.ay =
                raw16(data + 2) / 16384.0f;

            vehicle.az =
                raw16(data + 4) / 16384.0f;

            vehicle.gx =
                raw16(data + 8) / 131.0f;

            vehicle.gy =
                raw16(data + 10) / 131.0f;

            vehicle.gz =
                raw16(data + 12) / 131.0f;

            vehicle.mpu_time = captured;
            vehicle.mpu_valid = true;
        }
        else
        {
            vehicle.mpu_valid = false;
        }

        pthread_mutex_unlock(&state_lock);

        if (rc != 0)
        {
            close(i2c_fd);

            i2c_fd = -1;
        }

        wait_period(&next, SDV_MPU_PERIOD_US);
    }

    if (i2c_fd >= 0)
    {
        close(i2c_fd);

        i2c_fd = -1;
    }

    return NULL;
}
