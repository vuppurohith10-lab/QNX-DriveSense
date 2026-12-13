# Consolidated review and verification
Default: latest.txt display/STATUS telemetry; no model edits or FIFO required.
Motor remains inhibited without a trusted per-frame heartbeat. Optional control
mode: export SDV_FIFO=/data/home/qnxuser/ml-code/sdv_events.fifo before launch.
A stale file cannot distinguish no sign from camera failure. Do not enable motor
power for telemetry testing.

| Review item | Disposition |
|---|---|
|1| Confirmed intentional file-only restriction; clarified startup and optional FIFO. No fabricated heartbeat or EVENT from untrusted file. |
|2| Confirmed; required worker mask only; optional device waits warn instead of aborting. Driver availability still target-dependent. |
|3| Confirmed; invalidate range, stop under lock, fence delayed samples, retry twice then fatal; ignore vanished reply client ESRCH. Target IPC timeout test pending. |
|4| Confirmed timing risk, not measured. Check spin return and trigger delay; retain strict 100us gap. Calibration, interrupt capture and core affinity need SDK/bench verification. |
|5| Confirmed documentation contradiction; retain fatal privilege failure until verified. |
|6| Confirmed; truncation returns -1 and event is not retired; regression added. |
|7| Confirmed; bounded single-line atomic output matches actual producer. Monotonic expiration after observing snapshot; initial/changed snapshots still require recent mtime. Wall clock step can temporarily reject new files. Multiline logs deliberately unsupported. |
|8| Confirmed; explicit percent required for >1, reject extra known sign after confidence. Arbitrary prose prefixes remain unsupported by design. |
|9| Confirmed; two good samples retained intentionally to avoid unsafe recovery; stale gaps also reset filter. |
|10| Confirmed; use supplied SPI config rather than write /etc; individual GPIO commands; missing UART warns; no guessing driver or console ownership. |
|11| Confirmed; two bounded send attempts with newline resync, then reconnect. Duplicate event possible, receiver dedup by session/seq. |
|12| Confirmed; low confidence same timestamp no longer erases accepted sign. |
|13| Confirmed; baud macro used; supported deployment is 9600 only, verify other rates separately. |
|14| Confirmed; remove useless control wakeup, periodic STATUS unchanged. |
|15| Confirmed; round confidence to nearest integer. |
|16| Confirmed; relative delay still sleeps on shutdown; absolute periodic waits remain interruptible. |
|17| Confirmed shared /tmp risk; use home lock with no-follow and 0600. Home must be trusted; privileged deployments should provision root-owned directory. |
|18| Confirmed; explicit default FIFO selector and polling period, baud macro used. |

## Build
Import as existing Makefile project, disable automatic generation, build directory
the directory containing Makefile, target all. Build command make -j16 all.
Output build/gcc_ntoaarch64le/qnxsdv_v2v. No generated .cproject supplied because
workspace configuration and SDK installation differ. Source SDK environment first.
## Target
HC-05 RXD -> Pi pin 8 BCM14 TX; TXD -> pin 10 BCM15 RX. Dedicated /dev/ser1
at 9600 8N1, no flow control. Preserve pinmux by default, only select a0 or a5
after driver mapping and console ownership confirmed. SDV_BT_DEBUG=1 prints
local UART writes, not over-air acknowledgement. STATUS continues even if
random service unavailable; EVENT waits for session entropy.
## Verification
Host make check: preview, policy, IO, echo. Strict warnings as errors.
Target Makefile dry run, shell syntax and selected portable source syntax.
No QNX SDK, no Pi/ESP32 hardware. Timing, target IPC recovery, UART mapping,
and actual TFT/Bluetooth reception cannot be certified. Keep motor disconnected.

## Follow-up review
Restored five-second preview (independent of two-second AI heartbeat),
corrected file-only colours and FILE STALE label, restored bounded RX drain
and 50 ms idle RX polling, drained queued events without a 500 ms wait
when session entropy is available, separated permanent encoding failures
from transport failures, bounded shutdown sleeps in 20 ms chunks, and added
explicit --file / --fifo launcher flags and SDV_LOCK_FILE override.
Regression coverage includes 3-second-old preview, stale rejection, CRC,
permanent encoding error, and socketpair RX draining.
The default motor inhibit remains intentional: the supplied ML does not
prove inference is alive when no sign is found. I/O privilege and ultrasonic
calibration/100 us tolerance still require QNX SDK and bench verification.

## Revision 3
Plain launcher now selects FIFO control, with --file retaining direct file-only
telemetry. No changes to main.py; default launch still inhibits motor without
trusted frames. Python default sentinel fixed; lock override removed, fixed
compile-time path requires pre-existing trusted directory. Removed dead ternary.
Added cumulative ultrasonic attempt/timing/trigger counters to status line.
QNX 8.0 official nanospin_calibrate documentation says the function is a no-op;
no calibration call needed. No affinity or threshold changes without bench
data. Privilege checks retained. See BENCH_CHECKLIST.md.

Revision 6: software GPIO PWM only; host checks passed; QNX cross-build and physical timing not verified. Hardware watchdog required.
