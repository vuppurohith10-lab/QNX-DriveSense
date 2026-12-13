#!/bin/sh
# QNX 8 / BCM2711 Pi 4B only. Configure missing default buses.
set -eu
base=$(CDPATH= cd "$(dirname "$0")" && pwd)
bin=${SDV_BINARY:-"$base/build/gcc_ntoaarch64le/qnxsdv_v2v"}
case "${1:-}" in
    --motor-test-wheels-raised)
        echo "BENCH ONLY: secure chassis, raise wheels, keep emergency power cutoff ready." >&2
        exec "$bin" --motor-test-wheels-raised ;;
    --setup-only) mode=--setup-only ;;
    --fifo) mode=--setup-run; export SDV_FIFO=${SDV_FIFO:-default} ;;
    --file|'') mode=--setup-run; unset SDV_FIFO ;;
    *) echo "Usage: $0 [--setup-only|--fifo|--file|--motor-test-wheels-raised]" >&2; exit 2 ;;
esac
if [ "$mode" = --setup-run ]; then
    if [ -n "${SDV_FIFO:-}" ]; then
        echo "FIFO mode: signs come from the per-frame FIFO." >&2
    else
        echo "File mode: latest.txt drives signs; motor runs on ultrasonic safety." >&2
    fi
fi
exec "$bin" "$mode" "$base/sdv_buses.sh"
