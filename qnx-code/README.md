# QNX Smart SDV

Software-defined vehicle on a Raspberry Pi 4B running QNX Neutrino 8.0.
Direct GPIO register control, AI traffic sign handling and V2V over Bluetooth.

## Hardware

L298N motor driver, HC-SR04 ultrasonic sensor, MPU6050 (I2C),
ST7735 TFT (SPI), HC-05 Bluetooth (UART), red/green/blue LEDs.
Pins and device paths are in `include/config.h`.

## Layout

```
include/   public headers, one per module
src/       module implementations
Makefile   qcc build
```

| Module | Responsibility |
|---|---|
| `config.h` | Pins, timing, duty limits, thread priorities, colours |
| `types.h`, `shared.*` | Vehicle state, event queue, lock, run flag |
| `timeutil.*` | Monotonic clock, delays, fixed-rate loops |
| `gpio.*` | Memory-mapped BCM2711 GPIO |
| `safety.*` | Distance validity and the single duty limiter |
| `motor.*` | L298N control and GPIO software PWM |
| `ultrasonic.*` | HC-SR04 echo timing thread |
| `sign_parser.*` | Sign names and detection line parsing |
| `ai_detection.*` | Consumes ordered AI frames from a FIFO |
| `traffic_sign.*` | Applies sign effects to vehicle state |
| `control.*` | Mode, state, action and LED decisions |
| `mpu6050.*` | IMU over I2C |
| `bluetooth.*` | HC-05 events and status messages |
| `spi.*`, `st7735.*` | SPI transport and TFT controller |
| `gfx.*`, `display.*` | Text rendering and the dashboard thread |
| `rt_thread.*` | FIFO and round-robin worker creation |
| `main.c` | Startup, monitoring loop, shutdown |

## Behaviour

- Stop at 10 cm or less, 25% duty above 10 cm through 25 cm, clear beyond 25 cm.
- Every motor duty passes through `calculate_safe_duty()` and is capped at
  `SDV_MAX_MOTOR_DUTY` (50% in the uploaded motor-fix base; configurable).
- Signs: NO_ENTRY (latched stop), STOP (3 s hold), PEDESTRIAN_CROSSING (15 s,
  25%), SPEED_BUMP (7 s gradual slow-down to 15%), SPEED_LIMIT (15 s, 20%).
- A stale or failed ultrasonic reading stops the motor.

## Build

```sh
source ~/qnx800/qnxsdp-env.sh
make
```

Copy `build/gcc_ntoaarch64le/qnxsdv_v2v` to the Pi and run with the abilities granted by your BSP security policy. On Pi 4 AArch64, GPIO access uses the mapped peripheral registers. The GPIO and ultrasonic paths fail closed if the QNX 8 thread I/O level request fails. The application exits if it cannot map the GPIO block.

## Thread priorities

Motor 30, control 25, AI 18, MPU 15, Bluetooth 10 and display 8 use FIFO scheduling. Ultrasonic polling uses round-robin priority 22. A polling gap above 100 us invalidates the sample.

## Momentics integration

Import this directory as an existing Makefile project or configure your
existing AArch64 project to compile all C files from `src/` with
`include/` on its header search path. Exclude any older single-file
controller from that build. The standalone Makefile builds
`build/gcc_ntoaarch64le/qnxsdv_v2v`. Transfer the executable to the Pi and run it with the
target's required GPIO and scheduling permissions.

## Demo behavior and verification

- STOP triggers one three-second hold per encounter. A fresh STOP encounter
  needs more than two seconds between accepted STOP detections. Ultrasonic
  and NO_ENTRY restrictions still apply when the hold expires.
- UART renewal merges and expired notices are counted separately. The HC-05
  implementation transmits events and status. Use distinct vehicle IDs in
  `include/config.h` when demonstrating separate devices.
- Host GCC checks use declaration shims for target-specific APIs. Build with
  your QNX SDP and verify PWM and shutdown on a secured bench setup before
  driving. Software generates individual pulses. The design requires independent motor-disable hardware to
  guarantee disable after process failure.
- A no-echo reading stops the vehicle. Use a clear test target beyond 25 cm
  within sensor range when demonstrating recovery. Two valid measurements
  are required after a sensor fault.

## Detector integration for this revision

Create the ml-code directory if needed. For FIFO control mode, start the controller with --fifo so it
can create its FIFO. Place sdv_feed.py beside your Python detector on the
same Pi. Open the writer once and keep it open across frames. If the
controller restarts, reopen the writer after BrokenPipeError.

    from sdv_feed import open_feed, frame_time_us, publish
    fd = open_feed()
    # For each frame, record capture time before inference:
    timestamp = frame_time_us()
    # For each accepted sign in that frame:
    publish(fd, timestamp, "STOP | Conf:0.96")
    # Only for a completed frame containing no accepted signs:
    # publish(fd, timestamp)

Use real detector output in the call. Publish NONE only after successful
inference on a new frame. A writer disconnect or two seconds without a
fresh valid frame inhibits motor duty. Keep the original latest.txt writer
if other tools consume it. Use periodic STATUS as the current V2V decision
and SIGN events as notifications. Receiver-side link timeout and hardware
pulse-width enforcement must be implemented and tested on the target.


## Board setup for this build

The first permitted normal command is 40% duty. Startup, stale AI and invalid
ultrasonic distance all command zero. Set SDV_UART_DEVICE, SDV_SPI_DEVICE
or SDV_I2C_DEVICE before launch to use an already configured device node.
The HC-05 default is /dev/ser1 at 9600 baud for this deployment.
For another board, explicitly set SDV_UART_DEVICE. Verify console
ownership, pin multiplexing and resource managers on the actual BSP.
Check the target with `ls /dev/ser* /dev/i2c* /dev/io-spi/*/*`.
QNX UART setup: https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.interfacing/topic/rpi/rpi_GPIO_UART.html

Use a 3.3 V level shifter or divider on the 5 V HC-SR04 echo. GPIO software
cannot disable a pin held high by a dead process. Verify independent enable
gating and stopping distance on the physical vehicle. STOP commands coast
with enable low. NO_ENTRY latches by default. The optional operator release is described below.

## Final telemetry protocol

There is one pending notification per sign. Renewals update the pending
deadline. NO_ENTRY and STOP are selected before speed advisories. An
in-progress serial write finishes before the next notice is selected.
SESSION and SEQ identify an event within a sender run. Treat TIMER as an
approximate countdown and periodic STATUS as the current decision.

Each newline-terminated packet ends with `;CRC=HHHH`. The receiver should
verify CRC-16/CCITT-FALSE over all bytes before that field (initial 0xFFFF,
polynomial 0x1021, no reflection or final XOR), validate the required fields,
and discard incomplete frames. The TFT reports local UART availability.
Peer receipt requires a receiver acknowledgement protocol. Two physical
STOP signs with no break in detector observations require tracker or encounter
IDs to distinguish them. The controller's STOP encounter rule is time based.

Run the host policy regression from the project directory:
`cc -std=gnu11 -Iinclude tests/policy.c src/safety.c src/sign_parser.c -o /tmp/sdv-policy && /tmp/sdv-policy`.

## Review fixes and bench requirements

Run `make check` on the development host. Set SDV_FIFO to the same pathname
for the controller and Python producer if you override the default.
The producer must emit NONE after a successful frame with no detections.
A valid known sign with confidence below 0.50 refreshes the heartbeat only.
Malformed or old records never extend the heartbeat. The two-second freshness
limit includes inference time. Measure capture-to-publication time on the Pi.

Accepted detector syntax includes `STOP | Conf:0.93` and
`SIGN:STOP | CONFIDENCE=93%`. A colon or equals sign follows CONF or
CONFIDENCE. Use SIGN: or CLASS: without a space before its delimiter.
Pending speed and pedestrian renewals are merged; after transmission,
repeated notices are limited to one per second per sign. Status remains
authoritative. The Bluetooth EVENT worker needs the QNX random service for its session identifier. STATUS continues without it.

The controller caps motor commands at 40%. A stock
RPi4 BSP may use UART1 for the console. Check your image's device nodes
and configure only a dedicated port. The installed fatal-signal handler attempts to clear the motor GPIOs immediately. SIGKILL, hangs, faults during MMIO, and concurrent PWM writes require independent hardware protection. Verify an independent motor-enable watchdog and a 3.3 V
compatible ECHO connection before a powered driving test. Test wheel startup
at each configured duty and measure GPIO18 pulse width under load.

## Pi 4B startup and motor bench checks

Copy the matching binary, sdv_start.sh, sdv_buses.sh and spi-rpi4.conf to the target. Set SDV_BINARY
to the executable path if using a Momentics build. Run `sh sdv_start.sh --setup-only` first.
For the configured board, `sh sdv_start.sh` prepares the buses and starts
the controller. Existing device nodes and an existing SPI configuration
are preserved. A fresh SPI setup needs a writable configuration directory
or the supplied file installed in the image. Check errno and driver output
if a node fails to appear. The script targets the standard Pi 4B with
SPI0, I2C1 and a preconfigured header UART. Set SDV_UART_DEVICE only to a dedicated HC-05 port.

With power disconnected, connect standard HC-SR04 ECHO through 1 kΩ to the
GPIO6 junction, then 2 kΩ from that junction to common ground. At a nominal
5 V this gives approximately 3.33 V; verify the actual level and component
tolerances, or use a specified 3.3 V level shifter. Provide external
pull-downs for motor enable and direction inputs, and independently gate
both tied enables with a hardware watchdog. A pull-down only defines an
undriven input; it cannot override an actively driven HIGH.

Main and all seven workers register separate alternate signal stacks. On SIGSEGV, SIGBUS, SIGFPE, SIGILL or SIGABRT the handler clears the motor output latches and forces GPIO18 to a low GPIO output when mapped, then
re-raises the signal with its default disposition. An atexit hook also
requests motor-off. These are best-effort paths. Test the independent gate
with the wheels lifted and the motor supply under operator control.

To enable manual NO_ENTRY release for a supervised demo, start with
`SDV_ALLOW_NO_ENTRY_RELEASE=1 sh sdv_start.sh`. After removing the sign,
checking the path and keeping clear of the wheels, send
`kill -USR1 <controller-pid>`. Release requires valid AI and range data,
distance above the stop boundary and a gap since the last NO_ENTRY sighting.
An accepted request starts a three-second standstill. The motor checks all current restrictions on every subsequent PWM cycle. A fresh NO_ENTRY latches again. The monitor reports the release outcome and AI feed transitions.

Record the ClockPeriod startup line, scope GPIO18 at 15%, 20%, 25% and 40%
under full load, and record pulse widths and whether both lifted wheels
start from rest. Test NO_ENTRY, stale AI, echo loss and hardware-watchdog
cutoff. Repeat stopping-distance checks under load in a controlled area.
The reported kernel tick is distinct from the measured pulse duration.


The launcher takes the controller ownership lock before running sdv_buses.sh.
Use sdv_start.sh as the entry point. Bus setup sets the five motor pins to
inputs with pull-downs before starting drivers and allows ten seconds per
device path. Both setup modes require the matching application binary.

GPIO18 is a normal output. No PWM0 or clock MMIO is used. The motor
worker starts a pulse under the safety lock, releases the lock, then spins
until the HIGH deadline and clears GPIO18. The remaining period uses the
existing absolute sleep. Nominal 100 Hz, 40% maximum, 4 ms HIGH maximum
commanded (not guaranteed physical duration). Scheduling can stretch pulses
and affect ultrasonic timing. Software PWM has no autonomous hardware
underrun protection: an independent motor-enable watchdog/cutoff is required
before powered autonomous driving. Test with wheels raised and a physical
cutoff. File-only mode remains motor-inhibited.

The HC-SR04 uses a 2 us LOW and 10 us HIGH trigger, separate 30 ms echo
timeouts and a 60 ms delay after every measurement. The filter starts at
the first valid reading and weights subsequent new values by 0.6. Invalid measurements disable the
motor and two valid samples are needed for recovery. A close raw reading
can stop the motor before the filter settles.

QNX references for checking the installed Pi image:
- https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp_raspberrypi.bcm2711.rpi4_8.0/topic/i2c-bcm2711.html
- https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp_raspberrypi.bcm2711.rpi4_8.0/topic/spi-bcm2711.html
- https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.ddk/topic/spi/driver_SPI_interfacing.html
- https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/s/sigaltstack.html

Compare the SPI bus and device sections with the template shipped with
your BSP at prebuilt/etc/system/config/spi/spi-template.conf.

## QNX native IPC

The ultrasonic worker measures the echo with the bounded polling logic and
sends the raw centimetres and monotonic capture time to the control worker.
The latter filters the reading, checks freshness and motor limits, and
replies after applying the sample. A send/reply timeout of 50 ms triggers
emergency shutdown. The motor continues to enforce freshness independently.
The private channel uses fixed priority so that the sensor's priority 22
does not lower the control receiver from priority 25.

A monotonic timer delivers a pulse every 10 ms to the same channel. These
pulses keep AI expiry, sign timers and release handling active between
samples. They are software timer events. GPIO6 still uses polling.

The monitor sends AI online/offline and operator release notices to the
qnxsdv_v2v control buffer. Inspect it with `slog2info -b qnxsdv_v2v`.
The Makefile links libslog2. Add slog2 to the linker libraries if using a
separate Momentics build configuration.

Build the target smoke test with `make ipc-test` after loading the QNX SDP.
Copy build/gcc_ntoaarch64le/qnx_ipc_test to the QNX Pi and run it there.
It tests a real timer pulse and synchronous sample exchange without mapping
GPIO. The host echo test exercises the same sample consumer with a direct
test call.

No external client looks up the controller by name. Board IRQ integration
requires identifying the GPIO-bank vector and its owner on the target
BSP. HAM monitoring and restart policy belong to target deployment. An
automatic restart of this controller can clear the in-memory NO_ENTRY latch.

## Deployment and display verification

Build on the QNX SDK host with make clean && make. Transfer the project
to /data/home/qnxuser/qnxsdv_v2v. On the Pi as root, with motor power
disconnected, create /data/home/qnxuser/ml-code and run sh sdv_start.sh.
If the detector runs as qnxuser, after the FIFO is created, grant that
account access with chown qnxuser /data/home/qnxuser/ml-code/sdv_events.fifo
and chmod 600 /data/home/qnxuser/ml-code/sdv_events.fifo. Verify the path
is a FIFO before changing permissions. Existing FIFOs retain permissions.
With the controller restarted in explicit FIFO mode, run python3 test_display_feed.py in a second terminal as the detector user
with the real detector stopped. This sends synthetic signs and NONE frames.
The TFT shows the latest file sign, while ACT is the active restriction
countdown. UART STATUS retains the original active-restriction protocol.
Stop the test with Ctrl+C. Restart the controller before real testing if
NO_ENTRY was latched. Do not use synthetic frames with motor power enabled.
The actual detector must publish fresh monotonic capture timestamps via
sdv_feed.py; latest.txt alone is not supported.
Host tests do not certify target hardware or real-time performance.

### ML file preview
When FIFO detections are unavailable, the TFT may show a fresh `latest.txt` containing `STOP | Conf:0.95` (or another supported label), marked `FILE:`. This is a display-only preview, not a trusted capture timestamp or control heartbeat. Stale, malformed or unsupported files are ignored. The existing FIFO is still required for motor control, not Bluetooth telemetry. JSON is not consumed because the detector schema was not supplied. The preview uses filesystem modification time and a five-second window, not camera capture time.

## Direct latest.txt telemetry (this release)
Both launch modes read /data/home/qnxuser/ml-code/latest.txt for both TFT and Bluetooth STATUS SIGN/CONF. No changes to main.py or FIFO writer are needed. SRC:FILE identifies fresh file telemetry; SRC:STALE means no fresh accepted sign. ACTIVE reports the independent control restriction. Initial and changed file modification age must be within five seconds; remaining lifetime also expires monotonically; the date printed inside the line is not used. A detector that only writes stable detections cannot distinguish no sign from stopped inference, so stale files are not replayed and file data never authorizes motor movement. Motor remains fail-safe stopped without trusted per-frame FIFO input. The launcher defaults to FIFO control; use --file for file-only mode. Existing ESP32 CRC STATUS decoder accepts the additional fields. Physical UART reception is not verified.

## HC-05 header UART (pins 8 and 10)

GPIO14 / physical 8 (TX) connects to HC-05 RXD; GPIO15 / physical 10
(RX) connects to HC-05 TXD. Common ground pin 6. Pin 2 supplies 5 V only
for a compatible breakout; UART logic is 3.3 V. Default /dev/ser1, 9600 8N1.
The BSP must expose a dedicated header UART, not a console. The startup
script preserves existing pinmux by default. Only after verifying driver
ownership, set SDV_HC05_PINMUX=a0 for PL011 UART0 or a5 for mini UART1.
No driver is automatically started or console reassigned. Inspect
`pidin ar | grep devc` and `gpio-bcm2711` help for your BSP.
Set SDV_BT_DEBUG=1 to print each locally written STATUS frame; this is
not a Bluetooth delivery acknowledgement. Keep motor power disconnected
during bench testing. Existing latest.txt telemetry and motor policy are unchanged.

## Revision 2 startup and telemetry
Default launch and --fifo select the trusted FIFO (or SDV_FIFO override).
--file requires no FIFO and inhibits movement. FIFO control requires
a real per-frame producer including NONE frames. File preview timeout is
five seconds, independent of two-second motor heartbeat. FILE STALE is not
a diagnosis of ML process failure. RX is drained in bounded batches, and
SDV_BT_DEBUG=1 logs TX and RX (hex), not peer acknowledgement. Permanent
encoding errors are logged and dropped; transient transport retries remain.
The lock pathname is the fixed SDV_LOCK_FILE_PATH in config.h. The existing
/data/home/qnxuser directory must be provisioned and trusted; do not move
the lock or allow its removal while the controller runs.

## Revision 4: CLI and HC-05 troubleshooting
CLI FILE_SIGN and FILE_CONF now use latest.txt, independently of FIFO_SIGN.
UART OPEN means local device open, TX_OK counts complete frames accepted by
local driver, TX_ERR counts failed send attempts, RX_BYTES counts incoming
bytes. They are not peer acknowledgements. Default UART unchanged.
With motor supply disconnected and controller STOPPED, verify the dedicated
header UART mapping before running python3 test_hc05.py. This sends CRC-valid
synthetic stop-only STATUS packets every second. Never use the serial console
as a test device. Stop the test before restarting the controller.

### Revision 5 motor isolation test
With the chassis secured and wheels raised, emergency motor power cutoff ready,
stop the normal controller and run as root `sh sdv_start.sh --motor-test-wheels-raised`.
This exclusively owns GPIO, skips optional bus setup and autonomous workers,
requests 40% PWM for at most two seconds, then stops and releases GPIO.
It does not test obstacle or ML safety and must never be used on the ground.
PWM requests are not proof of electrical output. Check GPIO18 with a scope,
L298N ENA/ENB jumper configuration, common ground and motor supply.
Normal --file remains telemetry-only; --fifo requires genuine per-frame ML data.
CLI DRIVE_GATE distinguishes missing heartbeat, readiness and other safety stops.


## Revision 7: software PWM 40% with synchronized ultrasonic measurement

The motor PWM command is capped at **40% duty** (not physical ground speed).
Normal 40%, slow-zone 30%, pedestrian 35%, speed limit 30%, and speed bump
minimum 20%. Stop and NO ENTRY remain 0%. The 10cm STOP / 25cm SLOW
distance thresholds are unchanged.

The high-priority 100Hz GPIO18 software PWM pulses could mask the HC-SR04
ECHO edge. The ultrasonic worker now gates ENA/ENB LOW during a measurement
**and until the QNX IPC control channel has accepted the result**. A missing
ECHO, long scheduling gap, late trigger, stale sample or distance at/below 10cm
keeps the motor disabled. The measurement can temporarily reduce the actual
PWM duty; measure waveform with an oscilloscope before attaching wheels to the
ground. QNX scheduling does not guarantee exactly 100Hz.

The terminal has independent counters for ECHO_TIMING, ECHO_TRIGGER,
ECHO_STUCK, ECHO_NO_RISE, ECHO_NO_FALL and ECHO_RANGE. `--file` intentionally
**does not authorize motor movement**: the existing `latest.txt` writer does
not publish an all-frame liveness signal. Use `--motor-test-wheels-raised` to
test motor output in isolation for at most 2s.

### Revision 10 ultrasonic continuity fix

See [CHANGES_REV10.md](CHANGES_REV10.md) for detailed diagnostics and Pi tests.
60/40 filtering is retained; sensor measurements now receive scheduling
priority 31 and software PWM is disabled while waiting for ECHO, so failed
or heavily delayed reads never authorize an unsafe motor command. Continuous
sampling *attempts* resume automatically; no ultrasonic sensor can guarantee
a valid echo on every attempt. Set `SDV_SONAR_DEBUG=1` for approximately
250ms terminal status updates. In the **uploaded Revision 8 motor-fix base**,
`SDV_MAX_MOTOR_DUTY` is 50%, despite the older README reference to 40%.

### Revision 11 sonar continuity

See `CHANGES_REV11.md`: missed-ping tolerance (`SDV_ECHO_MISS_TOLERANCE`), `ECHO_RISE`/`MISS_STREAK` diagnostics and `make sonar-probe`. Host-tested only.
