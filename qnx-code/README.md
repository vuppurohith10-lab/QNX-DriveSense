# 🚗 QNX Smart SDV – AI-Powered Software-Defined Vehicle with V2V Communication

### Global E-Hack Project | QNX RTOS 8.0 | Raspberry Pi 4

## 📌 Project Overview

**QNX Smart SDV** is an AI-assisted Software-Defined Vehicle prototype developed using **QNX Neutrino RTOS 8.0** and Raspberry Pi 4.

The project integrates AI traffic sign detection, real-time motor control, ultrasonic obstacle detection, Bluetooth-based Vehicle-to-Vehicle (V2V) communication, and an onboard TFT dashboard.

The objective is to demonstrate how real-time operating systems, embedded hardware, and artificial intelligence can work together to develop intelligent transportation systems.

## 🎯 Key Features

- **QNX RTOS 8.0:** Real-time multithreaded vehicle controller written in C.
- **AI Traffic Sign Detection:** Supports STOP, NO ENTRY, SPEED LIMIT, PEDESTRIAN CROSSING and SPEED BUMP.
- **Ultrasonic Obstacle Detection:** HC-SR04 distance sensing with 60/40 smoothing.
- **Software PWM Motor Control:** GPIO-based control of a dual-channel L298N motor driver, with a maximum commanded duty cycle of 40%.
- **V2V Communication:** HC-05 Bluetooth module sends vehicle telemetry and traffic sign alerts to an external receiver.
- **TFT Dashboard:** ST7735 SPI display for live vehicle status.
- **MPU6050 Integration:** Accelerometer and gyroscope monitoring.
- **Safety Controls:** Motor inhibition on invalid sensor measurements, obstacles, critical traffic signs or missing trusted AI heartbeat.

## 🛠️ Hardware Components

| Component | Purpose |
|---|---|
| Raspberry Pi 4B | Main QNX controller |
| QNX Neutrino RTOS 8.0 | Real-time operating system |
| L298N Motor Driver | DC motor control |
| HC-SR04 Ultrasonic Sensor | Obstacle detection |
| HC-05 Bluetooth Module | V2V communication |
| ESP32 | External V2V receiver |
| ST7735 TFT Display | Vehicle dashboard |
| MPU6050 | Motion sensing |
| DC Motors | Vehicle movement |

## 🧠 System Architecture

**AI Detection → QNX Controller → Vehicle Dashboard and V2V Communication**

**Ultrasonic Sensor → QNX Safety Controller → Software PWM → Motor Driver → DC Motors**

The QNX application uses dedicated real-time threads for sensor measurement, motor control, AI data processing, display updates and Bluetooth communication.

## 🚦 Vehicle Control Logic

| Condition | Motor PWM |
|---|---|
| Clear road (greater than 25 cm) | 40% |
| Obstacle between 10 and 25 cm | 30% |
| Obstacle at or below 10 cm | STOP |
| Pedestrian crossing | Maximum 35% |
| Speed limit detected | Maximum 30% |
| Speed bump detected | Gradually reduces toward 20% |
| STOP sign | STOP |
| NO ENTRY sign | STOP |
| Ultrasonic sensor failure | STOP |
| Trusted AI heartbeat missing | STOP |

Motor movement requires valid safety inputs and a fresh trusted AI heartbeat.

## 📏 Ultrasonic Distance Measurement

The HC-SR04 measures obstacle distance using the ECHO pulse duration.

**Distance formula:**

Distance (cm) = ECHO duration (µs) × 0.01715

**60/40 filtering formula:**

Filtered Distance = (0.60 × Current Distance) + (0.40 × Previous Filtered Distance)

This smooths valid readings while allowing the controller to use the raw distance for immediate obstacle protection.

The sensor is sampled approximately every 70 milliseconds. Invalid readings trigger an automatic retry and inhibit motor movement.

## 🤖 AI Traffic Sign Detection

The project supports five traffic signs:

1. STOP
2. NO ENTRY
3. SPEED LIMIT
4. PEDESTRIAN CROSSING
5. SPEED BUMP

An external AI detection program writes results to `latest.txt`. QNX reads the file and updates the terminal, TFT display and Bluetooth telemetry.

For autonomous motor authorization, the controller also supports a separate trusted per-frame FIFO interface.

## 📡 Vehicle-to-Vehicle Communication

The HC-05 module communicates with an external Bluetooth receiver through UART.

**Communication settings:**

- Device: `/dev/ser1`
- Baud rate: 9600
- Data format: 8N1
- Protocol: Serial STATUS and EVENT messages with CRC validation

The system can transmit traffic sign alerts, obstacle distance, operating mode and motor duty information.

## 💻 Software Technologies

- QNX Neutrino RTOS 8.0
- QNX Momentics IDE
- Embedded C
- POSIX threads
- QNX native IPC
- Python-based external AI detection
- GPIO software PWM
- SPI and I2C communication
- UART Bluetooth communication

## 🚀 How to Run

### 1. Build on the Linux Development Laptop

Load the QNX SDK environment:

`source ~/qnx800/qnxsdp-env.sh`

Open the project:

`cd ~/ide-8.0.3-workspace/qnxsdv_v2v`

Compile:

`make -j16 all`

### 2. Transfer to Raspberry Pi

Transfer the complete project with SCP, including the compiled AArch64 executable and matching startup scripts.

### 3. Run the QNX Controller

On Raspberry Pi:

`cd /data/home/qnxuser/qnxsdv_v2v`

`export SDV_UART_DEVICE=/dev/ser1`

`sh sdv_start.sh --file`

This mode runs file-based AI monitoring, sensors, display and Bluetooth telemetry. It does not authorize autonomous motor movement.

### 4. Test Ultrasonic Sensor

`sh sdv_start.sh --sonar-test`

This runs isolated sensor measurements for troubleshooting without starting the remaining application workers.

### 5. Test Motors

`sh sdv_start.sh --motor-test-wheels-raised`

This is a limited bench-test mode. Secure the chassis with the wheels raised and keep a physical motor-power cutoff accessible.

### 6. Trusted FIFO Mode

`sh sdv_start.sh --fifo`

This requires a separately integrated AI producer that publishes a fresh record for every completed inference frame.

## 🧪 Testing and Validation

The Revision 11 project includes five host-side test suites covering:

- AI preview parsing
- Vehicle safety policy
- IPC and Bluetooth protocol
- Ultrasonic measurement and recovery
- Software PWM logic

All five host test suites passed during project preparation.

Full QNX target testing, physical ultrasonic accuracy, motor performance and end-to-end Bluetooth reception still require repeatable hardware verification.

## 🌍 Project Applications

- Intelligent transportation research
- Software-Defined Vehicle prototyping
- Embedded AI integration
- Vehicle-to-Vehicle communication research
- Real-time operating system demonstrations
- Obstacle-aware robotics

## 🔮 Future Scope

- Camera-based lane detection
- Advanced vehicle-to-vehicle safety messaging
- Hardware-assisted ultrasonic pulse capture
- Improved real-time scheduling
- Independent motor watchdog protection
- Advanced sensor fusion
- Autonomous navigation research

## 🏆 Global E-Hack Submission

This project demonstrates the integration of **QNX RTOS, embedded AI, real-time sensors, software-controlled motors and Bluetooth V2V communication** on a Raspberry Pi 4 platform.

It highlights the potential of real-time embedded systems in developing safer, more intelligent and connected mobility technologies.

**Project:** QNX Smart SDV – AI-Powered Vehicle with V2V Communication

**Platform:** Raspberry Pi 4B

**Operating System:** QNX Neutrino RTOS 8.0

**Programming Languages:** C and Python

**Category:** Embedded Systems | AI | Automotive | IoT

---

**Note:** This is an educational and hackathon prototype, not a certified road-ready autonomous vehicle. Hardware testing and independent safety mechanisms are required before powered autonomous operation.
