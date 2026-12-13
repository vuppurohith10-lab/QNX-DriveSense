# Revision 8: motor path restored to the working single-file logic

Why the car did not move in rev 7 (each is fixed):
1. AI heartbeat gate: `calculate_safe_duty()` returned 0 unless a per-frame FIFO heartbeat
   arrived, and `--file` mode was "motor inhibited". Removed. `latest.txt` now drives signs
   (`ml_thread` file mode = single-file `read_last_detection` logic); default start mode is `--file`.
2. Duty cap 40% -> 50% (`SDV_MAX_MOTOR_DUTY`), as in the working file.
3. PWM was forced LOW for the whole sonar ping + IPC round trip (~25-45 ms of every ~110 ms),
   cutting effective duty to ~25% (stalls the motors). Now off by default
   (`SDV_PWM_QUIET_DURING_RANGE 0`).
4. Clear path (>400 cm or echo longer than 30 ms) was a sensor fault -> motor stopped. Now the
   echo timeout is 45 ms and distance is clamped to 400 cm = CLEAR, as in the working file.
5. Echo poll gap 250 us -> 500 us, idle wait 3 ms -> 30 ms (working-file values) to avoid false TIMING faults.
6. PWM busy-spin for the full HIGH time replaced by sleep + 1 ms spin; forward direction
   (IN1/IN3 high, IN2/IN4 low) re-asserted every cycle; motor thread requests I/O privilege like the working file.

Host tests updated (`make check` passes). Not run on hardware: rebuild with qcc on the SDK host.
