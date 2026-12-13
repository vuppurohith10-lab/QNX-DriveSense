/*
 * spi.c - QNX io-spi driver wrapper.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "device_request.h"
#include <hw/io-spi.h>

#include "config.h"
#include "spi.h"

static int spi_fd = -1;

int spi_init(void)
{
    const char *path = getenv("SDV_SPI_DEVICE");
    if (!path || !*path)
        path = SDV_SPI_DEVICE;
    spi_fd = open(path, O_RDWR);

    if (spi_fd < 0)
        return -1;

    spi_cfg_t cfg;

    memset(&cfg, 0, sizeof(cfg));

    cfg.mode =
        SPI_MODE_WORD_WIDTH_8 |
        SPI_MODE_CPHA_0 |
        SPI_MODE_CPOL_0 |
        SPI_MODE_BODER_MSB;

    cfg.clock_rate = SDV_SPI_SPEED;

    int rc = device_request(
        spi_fd,
        DCMD_SPI_SET_CONFIG,
        &cfg,
        sizeof(cfg)
    );

    if (rc != EOK)
    {
        close(spi_fd);

        spi_fd = -1;

        return -1;
    }

    return 0;
}

void spi_close(void)
{
    if (spi_fd >= 0)
        close(spi_fd);

    spi_fd = -1;
}

int spi_write(
    const uint8_t *data,
    size_t length)
{
    struct
    {
        uint32_t nbytes;

        uint8_t data[SDV_SPI_CHUNK];

    } transfer;

    while (length > 0)
    {
        size_t count =
            length > SDV_SPI_CHUNK ?
            SDV_SPI_CHUNK : length;

        transfer.nbytes = (uint32_t)count;

        memcpy(transfer.data, data, count);

        int rc = device_request(
            spi_fd,
            DCMD_SPI_DATA_XCHNG,
            &transfer,
            sizeof(uint32_t) + count
        );

        if (rc != EOK)
            return -1;

        data += count;

        length -= count;
    }

    return 0;
}
