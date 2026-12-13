"""QNX Pi detector output. Use one persistent writer per detector process."""
import os
import stat
import time

DEFAULT_FIFO = "/data/home/qnxuser/ml-code/sdv_events.fifo"
_env = os.environ.get("SDV_FIFO")
FIFO = DEFAULT_FIFO if not _env or _env == "default" else _env

def open_feed():
    fd = os.open(FIFO, os.O_WRONLY)
    if not stat.S_ISFIFO(os.fstat(fd).st_mode):
        os.close(fd)
        raise ValueError("Expected the controller FIFO")
    return fd

def frame_time_us():
    return time.clock_gettime_ns(time.CLOCK_MONOTONIC) // 1000

def publish(fd, captured_us, detection=None):
    payload = detection if detection is not None else "NONE"
    if not payload or any(c in payload for c in "\r\n\0"):
        raise ValueError("Expected one detection line")
    data = f"{captured_us} {payload}\n".encode("ascii")
    if len(data) > 511:
        raise ValueError("Detection record too long")
    if os.write(fd, data) != len(data):
        raise OSError("Incomplete FIFO write")
