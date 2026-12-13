# Raspberry Pi bench checklist (motor supply disconnected)
- Confirm QNX SDP 8.0 AArch64 build, then verify actual binary and device nodes.
- Start sh sdv_start.sh --file with the existing ML. Confirm TFT and ESP32 STATUS,
  FILE STALE after five seconds, and motor duty zero.
- Verify UART /dev/ser1 maps to BCM14/15, not the console. Enable SDV_BT_DEBUG=1.
- Record printed ClockPeriod and ECHO_ATTEMPTS, ECHO_TIMING, ECHO_TRIGGER counters
  at idle and with simultaneous ML/TFT/UART load. Compute delta faults / delta
  attempts, not total echo faults; keep 100 us gap until measurement supports change.
- Scope TRIG and ECHO at known distances; confirm 3.3 V-compatible ECHO interface.
- QNX 8.0 nanospin_calibrate is a no-op per official C Library reference:
  https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/n/nanospin_calibrate.html
  Do not add obsolete calibration or widen timing bounds merely to suppress faults.
- Keep I/O privilege checks fatal; investigate BSP abilities and mapping in a
  separate isolated GPIO test if failure occurs. No motor connected.
- Stop ML and controller; restart controller with --fifo; in a second terminal
  run python3 test_display_feed.py (synthetic input, motor supply disconnected).
  Confirm trusted heartbeat, sign actions and loss-of-heartbeat inhibition.
  TFT and STATUS still use latest.txt, not the synthetic FIFO sign.
- Scope PWM output with motor disconnected; verify configured duty, stop and
  fail-low behavior. Measure real braking distance and independent watchdog
  before any powered testing.
- Verify single ownership: second process using same binary must fail.


### Revision 7 ultrasonic / motor interaction

- [ ] With wheels raised, test `--motor-test-wheels-raised` and scope GPIO18 ENA/ENB (40% maximum, nominal 100Hz).
- [ ] With normal threads running but **motor supply disconnected**, log ECHO_TIMING, ECHO_TRIGGER, ECHO_STUCK, ECHO_NO_RISE, ECHO_NO_FALL and ECHO_RANGE counters.
- [ ] Confirm ENA/ENB are LOW throughout TRIG/ECHO measurement (PWM quiet period).
- [ ] Test near 10cm, 10-25cm and >25cm; never accept invalid or stale readings as clear road.
- [ ] Verify software PWM and ultrasonic timing on physical QNX hardware before any ground-driving demonstration.
