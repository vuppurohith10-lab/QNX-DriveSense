"""Bench-only UART test. Stop controller, verify dedicated UART, disconnect motor."""
import os
import termios
import time
import binascii
import argparse

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--device", default="/dev/ser1")
    args = ap.parse_args()
    fd = os.open(args.device, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        cfg = termios.tcgetattr(fd)
        cfg[0] = cfg[1] = cfg[3] = 0
        cfg[2] = termios.CS8 | termios.CLOCAL | termios.CREAD
        cfg[4] = cfg[5] = termios.B9600
        cfg[6][termios.VMIN] = cfg[6][termios.VTIME] = 0
        termios.tcsetattr(fd, termios.TCSANOW, cfg)
        payload = b"ID:A1206;TYPE:STATUS;SIGN:NO_ENTRY;CONF:0.85;DIST:-1.0;VALID:0;MODE:STOP;STATE:BENCH_TEST;DUTY:0;LIMIT:0;TIMER:0;MPU:0;SRC:TEST;ACTIVE:NONE"
        frame = payload + (";CRC=%04X\n" % binascii.crc_hqx(payload, 0xffff)).encode()
        while True:
            offset = 0
            deadline = time.monotonic() + 1
            while offset < len(frame):
                if time.monotonic() > deadline:
                    raise TimeoutError("UART write timeout")
                try:
                    offset += os.write(fd, frame[offset:])
                except BlockingIOError:
                    time.sleep(.01)
            print("LOCAL TX:", frame.decode().strip(), flush=True)
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    finally:
        os.close(fd)

if __name__ == "__main__":
    main()
