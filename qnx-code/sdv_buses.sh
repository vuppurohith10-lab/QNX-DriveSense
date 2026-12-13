#!/bin/sh
# QNX 8 / BCM2711 Pi 4B only. Configure missing default buses.
set -eu
base=$(CDPATH= cd "$(dirname "$0")" && pwd)
uart=${SDV_UART_DEVICE:-/dev/ser1}
spi=${SDV_SPI_DEVICE:-/dev/io-spi/spi0/dev0}
i2c=${SDV_I2C_DEVICE:-/dev/i2c1}
for pin in 17 18 22 24 27; do gpio-bcm2711 set "$pin" ip pd; done
wait_node() {
    count=0
    while [ ! -e "$1" ]; do
        count=$((count + 1))
        [ "$count" -le 10 ] || { echo "Device did not appear: $1" >&2; return 1; }
        sleep 1
    done
}
if [ ! -e "$i2c" ] && [ "$i2c" = /dev/i2c1 ]; then
    gpio-bcm2711 set 2 a0 && gpio-bcm2711 set 3 a0 || echo "Optional I2C pinmux failed" >&2
    i2c-bcm2711 -p0xfe804000 --b100000 --u1 &
fi
wait_node "$i2c" || echo "Optional IMU unavailable" >&2
if [ ! -e "$spi" ] && [ "$spi" = /dev/io-spi/spi0/dev0 ]; then
    conf=/etc/system/config/spi/spi.conf
    if [ ! -f "$conf" ]; then
        conf="$base/spi-rpi4.conf"
    fi
    for pin in 7 8 9 10 11; do gpio-bcm2711 set "$pin" a0 || echo "Optional SPI pinmux failed" >&2; done
    spi-bcm2711 -c "$conf" &
fi
wait_node "$spi" || echo "Optional TFT unavailable" >&2
# Header UART: ALT0 = PL011 UART0; ALT5 = mini UART1.
# Never change an active console or guess which driver owns /dev/ser1.
wait_node "$uart" || echo "Optional HC-05 unavailable" >&2
case "${SDV_HC05_PINMUX:-keep}" in
    keep) ;;
    a0|a5)
        gpio-bcm2711 set 14 "$SDV_HC05_PINMUX" && gpio-bcm2711 set 15 "$SDV_HC05_PINMUX" || echo "Optional UART pinmux failed" >&2
        ;;
    *) echo "SDV_HC05_PINMUX must be keep, a0 or a5" >&2; exit 2 ;;
esac
printf 'HC-05: %s, GPIO14 TX pin 8 / GPIO15 RX pin 10, mux=%s\n' "$uart" "${SDV_HC05_PINMUX:-keep}"
gpio-bcm2711 set 6 ip pd
