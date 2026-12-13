# Revision 10 — continuous HC-SR04 measurement and recovery

**Based on the uploaded `qnxsdv_v2v_revision8_motor_fix.zip`.** This is a
sensor-focused update; no replacement of AI, TFT, Bluetooth or motor direction.

## What was actually changed

1. ECHO transition polling uses 30 ms rise and fall timeouts (rather than
   failing immediately when the scheduler delays the worker by >500 us).
2. Each GPIO ECHO read is bracketed by monotonic timestamps. For a HIGH read,
   the earliest timestamp is used; for the *first* HIGH read, the latest
   timestamp is used. `last_high - first_high` is a conservative lower bound
   on pulse width even when the thread is preempted between reading and
   timestamping the GPIO. A delayed falling edge cannot produce a falsely
   long distance. Missing or short echoes remain invalid and stop the motor.
3. The ultrasonic worker is SCHED_FIFO priority 31 (motor priority 30).
   GPIO18 ENA is forced LOW across the TRIG/ECHO measurement and until the
   control IPC receiver applies the range reading. Motor torque can decrease,
   particularly if the sensor doesn't return echoes; this prioritizes safety.
4. Repeated failures retry automatically after a >=70 ms settling gap;
   there is no permanent "sensor offline" latch. Each invalid reading still
   drops `VALID` and disables ENA. Two good readings are required to recover.
5. 60% latest + 40% previous valid reading is retained. Motor safety uses
   `min(raw_distance, filtered_distance)`, so an immediate near obstacle
   is not hidden by the filter.
6. CLI keeps the last numerical range for troubleshooting on a fault,
   but prints `VALID:0`; the stale values can never authorize motor movement.
   Diagnostic counters added: `ECHO_OK`, `ECHO_SLOW_POLL`, `ECHO_LAST`,
   `ECHO_WIDTH` and `ECHO_MAX_GAP`. With `SDV_SONAR_DEBUG=1`, the CLI
   prints roughly four times per second instead of once per second.

## Settings intentionally left unchanged

- Uploaded revision 8 motor-fix base: **50% PWM ceiling**, not 40%.
- Obstacle thresholds: STOP <=10 cm; SLOW (10, 25] cm; CLEAR >25 cm.
- `--file` starts the controller in file-based mode, with no trusted
  per-frame ML heartbeat. This is a limitation of the uploaded base and is
  **not** safe to treat as an autonomous vehicle authorization signal.

## Tests

`make check` passes on a Linux host: preview, safety policy, IO/BT,
HC-SR04 sampling/recovery, software PWM. Ultrasonic tests cover no rise,
stuck high, no fall, trigger errors, too-short echoes, preemption during an
ECHO pulse, preemption between HIGH GPIO read and its timestamp, 60/40
filtering, sudden 8 cm obstacles, continued sampling and recovery. Shell
syntax, C source syntax (using the host QNX stub), and Makefile dry run pass.
**QNX aarch64 cross-compilation and real Pi hardware have not been tested.**

## Important target tests — wheels disconnected from motor power

1. Build with `qcc` in a Bash session after `source ~/qnx800/qnxsdp-env.sh`.
2. Transfer the entire matching project, not only the binary when scripts
   or configurations changed. Ensure older QNX controller instance stopped.
3. Run as appropriate user/root on Pi:

   ```sh
   cd /data/home/qnxuser/qnxsdv_v2v
   export SDV_UART_DEVICE=/dev/ser1
   export SDV_SONAR_DEBUG=1
   sh sdv_start.sh --file
   ```

4. Move a reasonably flat hard target between 8, 15, 25 and 50 cm.
   Confirm `ECHO_ATTEMPTS` and `ECHO_OK` increase; `VALID:1` after two
   consecutive good readings; raw and filtered values track distance.
5. On disconnecting ECHO, confirm `ECHO_NO_RISE` increments and `VALID:0`
   immediately. Reconnect and confirm recovery after two good samples.
6. Check `ECHO_SLOW_POLL` and `ECHO_MAX_GAP` under load. A high rate means
   there are still scheduling delays in the GPIO polling path.
7. Confirm physical GPIO and sensor electrical compatibility. Echo is often
   5V and **must** be level-shifted to Pi GPIO's 3.3V range. Use a stable 5V
   sensor supply, common ground and shield the sensor from motor switching
   noise. TRIG=GPIO5 (pin29), ECHO=GPIO6 (pin31).

## Physical limitation

A purely software-polled ECHO pulse can still be missed under preemption,
and no code change can guarantee error-free readings with faulty wiring,
intermittent power, or an out-of-range/nonreflective obstacle. Hardware
edge capture and/or an external motor watchdog would be necessary for higher
assurance. This patch does not claim fault-free vehicle operation.
