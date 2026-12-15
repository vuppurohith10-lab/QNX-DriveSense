# QNX DriveSense – Intelligent Vehicle Safety

**Perceive. Decide. Communicate. Protect.**

QNX DriveSense is a prototype software-defined vehicle (SDV) on QNX 8.0 and Raspberry Pi 4B. It reads traffic signs with a camera, stops for obstacles, and broadcasts its status over Bluetooth so a conventional (non-SDV) vehicle can show the sign it cannot detect itself.

Category: Automotive & Mobility

## What it does

| Input | Vehicle response (motor PWM duty; normal drive is 50%) |
|---|---|
| Obstacle at 10 cm or closer | Stop |
| Obstacle from 10 to 25 cm | Slow to 30% |
| No valid ultrasonic reading | Stop (fail-safe) |
| Speed Limit sign | Cap at 30% for 15 s |
| Speed Bump sign | Ramp down to 20% over 7 s, then restore |
| Pedestrian Crossing sign | Cap at 35% for 15 s; obstacle rules still apply |
| STOP sign | Stop for 3 s |
| NO ENTRY sign | Stop and stay stopped (latched) |

The prototype has no wheel-speed sensor, so speeds are duty cycles, not km/h.

## Architecture

## Architecture


flowchart TD
    subgraph PER["Perception Layer"]
        direction TB
        CAM["Camera"] --> AI["YOLO26s · Python"]
        AI --> FILE["latest.txt"]
        US["HC-SR04"] --> SENSOR["Ultrasonic Thread"]
        IMU["MPU6050"] --> MON["IMU Thread"]
    end

    subgraph SDV["QNX 8.0 · Raspberry Pi 4B"]
        direction TB
        CTRL["Real-Time Controller<br/>Safety Rules · 10 ms Tick"]
        PWM["Motor PWM"]
        DRIVER["L298N Motor Driver"]
        DISP["ST7735 TFT · LEDs"]
        BT["HC-05 Bluetooth"]

        CTRL --> PWM --> DRIVER
        CTRL --> DISP
        CTRL --> BT
    end

    FILE --> CTRL
    SENSOR -->|MsgSend / MsgReply| CTRL
    MON --> DISP
    DRIVER --> MOTOR["DC Motors"]

    subgraph NON["Non-SDV Vehicle"]
        ESP["ESP32 Receiver"]
        TFT["TFT Display<br/>Sign and Link Status"]
        ESP --> TFT
    end

    BT -->|V2V · CRC-16 · 9600 baud| ESP

    classDef perception fill:#dbeafe,stroke:#2563eb,color:#1e3a8a
    classDef control fill:#ccfbf1,stroke:#0d9488,color:#134e4a
    classDef receiver fill:#f3e8ff,stroke:#9333ea,color:#581c87
    classDef actuator fill:#f1f5f9,stroke:#64748b,color:#334155

    class CAM,AI,FILE,US,SENSOR,IMU,MON perception
    class CTRL,PWM,DRIVER,DISP,BT control
    class ESP,TFT receiver
    class MOTOR actuator
```

The architecture separates perception, real-time safety
control, actuation and wireless V2V communication.
QNX 8.0 manages deterministic control using synchronous
IPC, priority-based scheduling and timer-driven execution.


## How it uses QNX 8.0

| QNX feature | Where |
|---|---|
| Synchronous message passing (`MsgSend`, `MsgReceive`, `MsgReply`): the sensor thread waits until control has applied each range sample | `qnx-code/src/control_ipc.c` |
| Timer pulses driving a 10 ms control tick, and `TimerTimeout` bounding each send | `qnx-code/src/control_ipc.c` |
| Seven `SCHED_FIFO` threads with explicit priorities | `qnx-code/src/main.c`, `rt_thread.c`, `include/config.h` |
| Priority-inheritance mutex and monotonic-clock condition variable | `qnx-code/src/shared.c` |
| Memory-mapped GPIO (`mmap_device_memory`) and software PWM | `qnx-code/src/gpio.c`, `pwm.c` |
| I2C and SPI drivers accessed with device control requests | `qnx-code/src/mpu6050.c`, `spi.c` |
| System logger (`slog2`) | `qnx-code/src/sdv_log.c` |
| Camera Library (`libcamapi`) with pulse-based frame events | `qnx-traffic-sign-model/qnx_camera_helper.py` |
| Fault signal handlers that force the motor off | `qnx-code/src/main.c`, `gpio.c` |

Thread priorities: ultrasonic 31, motor 30, control 25, AI input 18, IMU 15, Bluetooth 10, display 8.

## V2V link

The SDV sends a status message every 500 ms, plus an event when a sign is detected, over an HC-05 module at 9600 baud. Messages carry a CRC-16. The ESP32 receiver (`Non_Sdv.c`) shows the detected sign and the link state on its TFT.

## Demonstration scenarios

Normal driving, junction, sudden obstacle, lane intrusion and occluded view are staged physically. The controller has no scenario-specific code: it responds through the obstacle and sign rules above.

## Hardware

Raspberry Pi 4B, camera, HC-SR04 ultrasonic sensor, L298N motor driver, MPU6050 IMU, ST7735 TFT, status LEDs and an HC-05 module on the SDV; an ESP32 with TFT on the non-SDV vehicle.

Pin assignments are in `qnx-code/include/config.h` (SDV) and at the top of `Non_Sdv.c` (ESP32).

## Build and run

Target: Raspberry Pi 4B, QNX 8.0. Toolchain: QNX SDP 8.0, `qcc` (`gcc_ntoaarch64le`).

### 1. Build on the development machine

```sh
source ~/qnx800/qnxsdp-env.sh
cd qnx-code
make
make check    # host tests
cd ..
```

### 2. Copy to the Pi

```sh
ssh qnxuser@<pi-ip> "mkdir -p /data/home/qnxuser/qnxsdv_v2v /data/home/qnxuser/ml-code"
scp -r qnx-code/* qnxuser@<pi-ip>:/data/home/qnxuser/qnxsdv_v2v/
scp -r qnx-traffic-sign-model/* qnxuser@<pi-ip>:/data/home/qnxuser/ml-code/
```

### 3. Start the controller (terminal 1, on the Pi)

```sh
cd /data/home/qnxuser/qnxsdv_v2v
export SDV_UART_DEVICE=/dev/ser1
sh sdv_start.sh --file
```

Optional: `export SDV_SONAR_DEBUG=1` prints ultrasonic diagnostics four times a second.

### 4. Start sign detection (terminal 2, on the Pi)

Needs Python 3, NumPy, OpenCV and `tflite_runtime`.

```sh
cd /data/home/qnxuser/ml-code
python3 main.py
```

The default camera is unit 4 (USB). Use `--camera-unit 3` for a CSI camera.

### 5. Non-SDV receiver

Open `Non_Sdv.c` as an Arduino sketch, install the Adafruit GFX and Adafruit ST7735 libraries, set your HC-05 address in `hc05Address`, and flash an ESP32.

## Repository structure

```text
qnx-code/                QNX C controller, tests and start scripts
qnx-traffic-sign-model/  YOLO26s model, detector and QNX camera helper
Non_Sdv.c                ESP32 receiver for the non-SDV vehicle
```

## Project history

An earlier version of this project (March to May 2026) ran in Python on a Raspberry Pi using `RPi.GPIO`, with a YOLOv8 model, four sign classes and an OLED display.

The current version adds the QNX 8.0 controller in C, a five-class YOLO26s model running on QNX, the fail-safe obstacle logic, the Bluetooth V2V link and the ESP32 receiver.

## Known limitations

- The V2V link is one-way: the SDV sends and the non-SDV vehicle only displays.
- In the default file mode a NO ENTRY stop is cleared only by restarting the controller.
- The IMU is shown for monitoring and does not affect driving decisions.
- This is a bench prototype, not a certified safety system.

## Team

Vuppu Rohith and Akhil Gollapudi.

## Credits and license

- [Ultralytics YOLO](https://www.ultralytics.com/license) for the detection model.
- QNX Camera Library; the camera helper's header notes it was written for a MediaPipe codelab.
- Adafruit GFX and ST7735 libraries on the ESP32.

Licensed under AGPL-3.0. See [LICENSE](LICENSE).
