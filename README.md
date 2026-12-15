# QNX DriveSense – Intelligent Vehicle Safety

**Perceive. Decide. Communicate. Protect.**

QNX DriveSense is a prototype software-defined vehicle (SDV) on QNX 8.0 and Raspberry Pi 4B. It reads traffic signs with a camera, stops for obstacles, and broadcasts its status over Bluetooth so a conventional (non-SDV) vehicle can show the sign it cannot detect itself.

**Category:** Automotive & Mobility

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

```mermaid
flowchart TB
    subgraph SDV["Software-Defined Vehicle — Raspberry Pi 4B / QNX 8.0"]
        direction TB

        subgraph PER["01 · Perception"]
            direction TB
            CAM["Camera"] --> AI["YOLO26s · Python"]
            AI --> FILE["latest.txt"]
            US["HC-SR04"] --> SENSOR["Ultrasonic Thread"]
            IMU["MPU6050"] --> MON["IMU Thread"]
        end

        subgraph RT["02 · Real-Time Control"]
            direction TB
            INPUT["AI Input Thread"]
            CTRL["Safety Controller<br/>10 ms Control Tick"]
            INPUT --> CTRL
        end

        subgraph OUT["03 · Actuation and Communication"]
            direction TB
            PWM["Motor PWM"]
            DRIVER["L298N Motor Driver"]
            MOTOR["DC Motors"]
            DISP["ST7735 TFT + LEDs"]
            BT["HC-05 Bluetooth"]

            PWM --> DRIVER --> MOTOR
        end

        FILE --> INPUT
        SENSOR -->|"QNX Synchronous IPC"| CTRL
        CTRL --> PWM
        CTRL --> DISP
        CTRL --> BT
        MON -->|"Monitoring Only"| DISP
    end

    subgraph NON["Non-SDV Vehicle"]
        direction TB
        ESP["ESP32 Receiver"]
        TFT["TFT Display<br/>Traffic Sign and Link Status"]
        ESP --> TFT
    end

    BT -->|"Wireless V2V · CRC-16 · 9600 baud"| ESP

    classDef perception fill:#dbeafe,stroke:#2563eb,color:#1e3a8a,stroke-width:1.5px
    classDef control fill:#ccfbf1,stroke:#0d9488,color:#134e4a,stroke-width:2px
    classDef actuator fill:#ffedd5,stroke:#ea580c,color:#7c2d12,stroke-width:1.5px
    classDef communication fill:#f3e8ff,stroke:#9333ea,color:#581c87,stroke-width:1.5px

    class CAM,AI,FILE,US,SENSOR,IMU,MON perception
    class INPUT,CTRL control
    class PWM,DRIVER,MOTOR,DISP actuator
    class BT,ESP,TFT communication
```

The architecture separates perception, real-time safety control, actuation and wireless V2V communication.

- **Perception:** Camera-based traffic sign recognition, ultrasonic obstacle detection and IMU monitoring.
- **Real-time control:** QNX synchronous IPC, priority-based scheduling and timer-driven execution.
- **Actuation:** Motor PWM control, local TFT display and status LEDs.
- **V2V communication:** Wireless transmission of vehicle status and detected traffic signs to the non-SDV vehicle.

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

### Real-time thread priorities

| Thread | Scheduling policy | Priority |
|---|---|---:|
| Ultrasonic | `SCHED_FIFO` | 31 |
| Motor | `SCHED_FIFO` | 30 |
| Control | `SCHED_FIFO` | 25 |
| AI Input | `SCHED_FIFO` | 18 |
| IMU | `SCHED_FIFO` | 15 |
| Bluetooth | `SCHED_FIFO` | 10 |
| Display | `SCHED_FIFO` | 8 |

## V2V link

The SDV sends a status message every 500 ms, plus an event when a sign is detected, over an HC-05 module at 9600 baud.

Messages carry a CRC-16. The ESP32 receiver (`Non_Sdv.c`) shows the detected sign and the link state on its TFT.

The communication link allows a conventional vehicle without its own traffic sign recognition system to display traffic sign information received from the SDV.

## Demonstration scenarios

- Normal driving
- Junction
- Sudden obstacle
- Lane intrusion
- Occluded view

These scenarios are staged physically. The controller has no scenario-specific code: it responds through the obstacle and sign rules described above.

## Hardware

### Software-defined vehicle (SDV)

| Component | Purpose |
|---|---|
| Raspberry Pi 4B | QNX 8.0 computing platform |
| Camera | Traffic sign recognition |
| HC-SR04 | Ultrasonic obstacle detection |
| L298N | Motor driver |
| MPU6050 | IMU monitoring |
| ST7735 TFT | Local vehicle status display |
| Status LEDs | Visual status indicators |
| HC-05 | Bluetooth V2V communication |

### Conventional vehicle (Non-SDV)

| Component | Purpose |
|---|---|
| ESP32 | Bluetooth receiver and display controller |
| TFT display | Received traffic sign and link status |

Pin assignments are in `qnx-code/include/config.h` (SDV) and at the top of `Non_Sdv.c` (ESP32).

## Build and run

**Target:** Raspberry Pi 4B, QNX 8.0

**Toolchain:** QNX SDP 8.0, `qcc` (`gcc_ntoaarch64le`)

### 1. Build on the development machine

```sh
source ~/qnx800/qnxsdp-env.sh

cd qnx-code
make
make check    # Host tests
cd ..
```

### 2. Copy to the Pi

Replace `<pi-ip>` with the IP address of your Raspberry Pi.

```sh
ssh qnxuser@<pi-ip> "mkdir -p /data/home/qnxuser/qnxsdv_v2v /data/home/qnxuser/ml-code"

scp -r qnx-code/* qnxuser@<pi-ip>:/data/home/qnxuser/qnxsdv_v2v/

scp -r qnx-traffic-sign-model/* qnxuser@<pi-ip>:/data/home/qnxuser/ml-code/
```

### 3. Start the controller

Terminal 1, on the Raspberry Pi:

```sh
cd /data/home/qnxuser/qnxsdv_v2v

export SDV_UART_DEVICE=/dev/ser1

sh sdv_start.sh --file
```

Optional: enable ultrasonic diagnostics, which print four times a second.

```sh
export SDV_SONAR_DEBUG=1
```

### 4. Start sign detection

Terminal 2, on the Raspberry Pi.

Dependencies: Python 3, NumPy, OpenCV and `tflite_runtime`.

```sh
cd /data/home/qnxuser/ml-code

python3 main.py
```

The default camera is unit 4 (USB). For a CSI camera, use:

```sh
python3 main.py --camera-unit 3
```

### 5. Non-SDV receiver

1. Open `Non_Sdv.c` as an Arduino sketch.
2. Install the Adafruit GFX and Adafruit ST7735 libraries.
3. Set your HC-05 Bluetooth address in `hc05Address`.
4. Select the ESP32 board and flash the sketch.

## Repository structure

```text
QNX-DriveSense/
├── qnx-code/                # QNX C controller, tests and start scripts
├── qnx-traffic-sign-model/  # YOLO26s model, detector and QNX camera helper
├── Non_Sdv.c                # ESP32 receiver for the non-SDV vehicle
└── README.md                # Project documentation
```

## Project history

An earlier version of this project (March to May 2026) ran in Python on a Raspberry Pi using `RPi.GPIO`, with a YOLOv8 model, four sign classes and an OLED display.

The current version adds:

- A QNX 8.0 real-time controller written in C.
- A five-class YOLO26s traffic sign detection model running on QNX.
- Fail-safe ultrasonic obstacle detection.
- Priority-based thread scheduling and synchronous IPC.
- Bluetooth V2V communication.
- An ESP32-based non-SDV receiver.

## Known limitations

- The V2V link is one-way: the SDV sends and the non-SDV vehicle only displays.
- In the default file mode, a NO ENTRY stop is cleared only by restarting the controller.
- The IMU is used for monitoring and does not affect driving decisions.
- Motor speed is represented by PWM duty cycle rather than measured vehicle speed.
- This is a bench prototype, not a certified automotive safety system.

## Team

- Vuppu Rohith
- Akhil Gollapudi

## Credits and license

- [Ultralytics YOLO](https://www.ultralytics.com/license) for the detection model.
- QNX Camera Library; the camera helper's header notes it was written for a MediaPipe codelab.
- Adafruit GFX and ST7735 libraries on the ESP32.

Licensed under AGPL-3.0. See [LICENSE](LICENSE).

---

**QNX DriveSense — Perceive. Decide. Communicate. Protect.**
