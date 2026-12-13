"""Synthetic display test only. Disconnect motor power before use."""
import os
import time
from sdv_feed import open_feed, frame_time_us, publish

if __name__ == "__main__":
    print("Synthetic test: disconnect motor power and stop real detector.")
    fd = open_feed()
    try:
        while True:
            for sign in ("STOP", "PEDESTRIAN_CROSSING", "SPEED_LIMIT", "SPEED_BUMP", None):
                print(sign or "NONE", flush=True)
                for _ in range(8):
                    publish(fd, frame_time_us(), f"{sign} | Conf:0.96" if sign else None)
                    time.sleep(0.25)
    except KeyboardInterrupt:
        pass
    finally:
        os.close(fd)
