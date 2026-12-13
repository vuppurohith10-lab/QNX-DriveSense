# Revision 7: software PWM + HC-SR04 integration

- GPIO18 software PWM ceiling is **40%**, not 35%; speed limits: normal 40%, slow 30%, pedestrian 35%, speed limit 30%, speed bump 20%.
- Based on the provided direct-register example, but **not a literal copy**: existing native QNX IPC, HC-05 CRC, display, file preview, and trusted per-frame heartbeat remain unchanged.
- HC-SR04 ranging now acquires an exclusive quiet interval: PWM enables are forced LOW and cannot restart until TRIG/ECHO have been measured or timed out **and the IPC controller has applied the range result**. This reduces random ECHO failures from the high-priority PWM busy loop. It also reduces average motor duty slightly during measurements.
- Measurement logic waits for an idle LOW, checks a >=10us trigger pulse, records rise and fall edges, rejects missed sampling deadlines and negative/too-large pulses, and subtracts the measured polling uncertainty from distance conservatively.
- No valid echo => no motor. Two valid samples required to resume motion. Ultrasonic thread increased to priority 28, below motor 30 and above controller 25.
- Tests include software PWM gate and overflow, sensor good/failed/no-rise/no-fall/stuck-high/short-range/preemption/trigger cases, existing policy/IPC/Bluetooth/file preview regressions.

## Operational note

`sh sdv_start.sh --file` deliberately inhibits automatic motor movement. The ML `latest.txt` file is not a heartbeat. `--fifo` requires a real per-frame producer; do not bypass to drive unattended. For **wheels-raised only** diagnostics: `sh sdv_start.sh --motor-test-wheels-raised` requests 40% for at most 2 seconds, with the motor supply cutoff ready.

Hardware/QNX 8 SDK compilation and timing measurements are still required. Software PWM alone is not a fail-safe controller if the OS/process locks with GPIO18 HIGH. Use an external motor-disable watchdog before autonomous motion.
