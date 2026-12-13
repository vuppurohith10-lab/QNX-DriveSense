# Revision 11 — sonar continuity: tolerate missed pings, expose rise timing, bench probe

Based on revision 10. Only the ultrasonic path, its diagnostics and tests changed.
**Not tested on QNX or Pi hardware** (host `make check` only).

## What was wrong (from reading the code)

1. **One missed ping blanked the sensor.** Any failed ping set `VALID:0`, zeroed the
   filter and stopped the motor; recovery then needed two good pings in a row. An
   HC-SR04 misses pings routinely (soft or angled targets, supply noise), so the TFT
   showed `NO ECHO` most of the time even when the sensor worked.
2. **Timeouts beat edges.** `wait_for_level` and `measure_high` tested the timeout before
   the pin level, so a late poll that had actually seen the edge was discarded as a timeout.
3. **No data to tell wiring from software.** The CLI could not show whether ECHO ever rose.

## Changes

- Fixed a rev10 bug in the CLI: `ECHO_LAST` was printed with `%u` but passed a string, so it showed a garbage number instead of `NO_RISE`/`OK`/etc.
- `SDV_ECHO_MISS_TOLERANCE` (default 2, in `config.h`): up to 2 consecutive misses keep the
  last good reading valid, **only while it is younger than `SDV_SENSOR_STALE_US` (300 ms)**.
  A third miss or a stale reading still drops VALID and stops the motor. Set to 0 to get the
  strict rev10 behaviour back. This relaxes the rev10 rule "every invalid reading stops the
  motor" — a deliberate trade-off, decide whether you accept it for powered driving.
- Level is checked before the timeout in both polling loops.
- New CLI fields: `ECHO_RISE:<us>` (TRIG fall to ECHO rise, ~300-1000 us on a working
  sensor) and `MISS_STREAK`.
- `tools/sonar_probe.c`, `make sonar-probe`: stand-alone ping loop with no threads, IPC or
  motor code. Stop the controller first.
- `tests/echo.c` updated for the tolerance rule.

## What to run on the Pi

```sh
make sonar-probe
./build/gcc_ntoaarch64le/sonar_probe 5 6 50      # TRIG GPIO5 (pin 29), ECHO GPIO6 (pin 31)
```
- Probe OK, full app `NO_RISE`  -> integration/noise (shared 5 V rail, motor EMI).
- Probe `NO_RISE`, idle ECHO 0   -> wiring/power: TRIG/ECHO pins, 5 V, GND, divider.
- Probe `STUCK_HIGH`             -> ECHO shorted/pulled high or wrong pin.
- Probe `NO_FALL`                -> nothing in range (clean sensor reports ~38 ms).
If your earlier working sonar program used different GPIOs, pass those pins to the probe.
Then send me one `print_status` line from the full app (the `ECHO_*` fields).
