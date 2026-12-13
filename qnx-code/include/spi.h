/*
 * spi.h - QNX io-spi driver wrapper.
 */

#ifndef QNX_SDV_SPI_H
#define QNX_SDV_SPI_H

#include <stddef.h>
#include <stdint.h>

int spi_init(void);
void spi_close(void);

int spi_write(const uint8_t *data, size_t length);

#endif /* QNX_SDV_SPI_H */
