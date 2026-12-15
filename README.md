# QNX DriveSense – Intelligent Vehicle Safety

### Perceive. Decide. Communicate. Protect.

**QNX Global Hackathon Project | QNX Neutrino RTOS 8.0**

QNX DriveSense is an intelligent vehicle-safety prototype built around QNX Neutrino RTOS 8.0. It brings together AI-based traffic-sign recognition, environmental sensing, real-time vehicle decision-making, and Vehicle-to-Vehicle (V2V) communication.

The project explores how a Software-Defined Vehicle (SDV) can interpret road information, respond to potential hazards, and share important driving information with nearby non-SDV vehicles.

Rather than treating traffic-sign recognition as an isolated AI task, DriveSense connects perception with vehicle response and communication through an embedded system running on a physical Raspberry Pi platform.

---

## Project Overview

Road safety depends on more than recognising objects or signs. A vehicle must interpret the available information, respond appropriately, and communicate important warnings when necessary.

QNX DriveSense demonstrates this approach through two integrated capabilities:

1. **AI-Based Traffic-Sign Recognition:** Identifies road signs using a camera and a trained machine-learning model, providing recognition results to the vehicle decision-making workflow.
2. **Cooperative Vehicle Communication:** Demonstrates information exchange between an SDV and a non-SDV vehicle, helping communicate important road conditions and driving restrictions.

The prototype is developed using QNX Neutrino RTOS 8.0 and demonstrated on Raspberry Pi 4B hardware.

## Key Features

### 1. AI-Based Traffic-Sign Recognition

The system recognises five traffic-sign categories:

| Traffic Sign | Demonstrated Vehicle Response |
|---|---|
| Speed Limit 30 | Applies a configured speed restriction. |
| Speed Bump | Reduces speed for the demonstration scenario and subsequently restores it. |
| Pedestrian Crossing | Combines the recognised sign with ultrasonic sensor input to determine the configured response. |
| STOP | Triggers the stopping response. |
| NO ENTRY | Triggers the stopping response. |

The recognition model is developed using a traffic-sign dataset and integrated into the embedded prototype.

### 2. Sensor-Based Environmental Awareness

An ultrasonic sensor provides distance information about nearby obstacles.

The sensor input is considered alongside the traffic-sign recognition result in the pedestrian-crossing demonstration. This illustrates how visual information and physical sensor data can contribute to a vehicle's decision-making process.

### 3. SDV–Non-SDV Communication

DriveSense demonstrates cooperative communication between the SDV and a non-SDV setup using HC-05 Bluetooth modules.

Relevant information, including recognised road signs and speed restrictions, can be shared with the receiving setup. An ESP32-based TFT display presents the received information to the user.

### 4. Cooperative Driving Scenarios

The prototype demonstrates multiple driving situations:

- Normal SDV–Non-SDV driving
- Junction interaction
- Sudden obstacle scenario
- Obstacle detection
- Lane intrusion
- Occluded driving scenario

These demonstrations explore how vehicles can exchange information and respond to different road situations.

---

## System Architecture

The overall workflow is organised around perception, decision-making, and communication.

```text
             CAMERA INPUT
                  |
                  v
       TRAFFIC-SIGN RECOGNITION
                  |
                  v
       RECOGNITION RESULT
                  |
                  v
       QNX VEHICLE APPLICATION
                  |
         +--------+--------+
         |                 |
         v                 v
   SENSOR INPUT       DECISION LOGIC
   (Ultrasonic)             |
         |                 |
         +--------+--------+
                  |
                  v
          VEHICLE RESPONSE
                  |
                  v
        HC-05 BLUETOOTH LINK
                  |
                  v
          NON-SDV RECEIVER
                  |
                  v
          ESP32 TFT DISPLAY
```

*The diagram represents the high-level prototype workflow.*

## Hardware Components

| Component | Purpose |
|---|---|
| Raspberry Pi 4B | Hardware platform running the QNX application. |
| Camera | Captures road-sign images for recognition. |
| Ultrasonic sensor | Provides obstacle-distance information. |
| HC-05 Bluetooth modules | Support SDV–Non-SDV communication. |
| ESP32 | Receives and processes information for the display interface. |
| TFT display | Presents received traffic-sign and communication information. |
| Motor-control hardware | Demonstrates configured vehicle movement and stopping responses. |

## Software and Development Environment

| Technology | Role |
|---|---|
| QNX Neutrino RTOS 8.0 | Operating system used for the vehicle application. |
| QNX Software Development Platform (SDP) 8.0 | QNX application development and build environment. |
| QNX Momentics IDE 8.0 | Application development, configuration, and debugging environment. |
| C | Embedded application development and vehicle decision-making logic. |
| Machine Learning / Computer Vision | Traffic-sign recognition. |
| ESP32 Arduino framework | Bluetooth reception and TFT display interface. |
| Git and GitHub | Source-code management and project collaboration. |

---

## Repository Structure

```text
QNX-DriveSense/
│
├── qnx-code/
│   └── QNX application and related source files
│
├── qnx-traffic-sign-model/
│   └── Traffic-sign recognition model and related files
│
├── Non_Sdv.c
│   └── ESP32-based non-SDV Bluetooth receiver
│       and TFT display implementation
│
└── README.md
```

The repository is organised into the QNX application, traffic-sign model, and non-SDV display implementation.

## Build and Run
Running the QNX Application
Open a terminal on the QNX Raspberry Pi 4B target and execute the following commands:

cd /data/home/qnxuser/qnxsdv_v2v

export SDV_UART_DEVICE=/dev/ser1
export SDV_SONAR_DEBUG=1

sh sdv_start.sh --file
Command Description:

cd /data/home/qnxuser/qnxsdv_v2v – Navigates to the QNX application directory.

export SDV_UART_DEVICE=/dev/ser1 – Configures the UART communication device.

export SDV_SONAR_DEBUG=1 – Enables ultrasonic sensor debug mode.

sh sdv_start.sh --file – Launches the SDV application using the startup script with the file-mode argument.

Running the Traffic-Sign Recognition Model
From the repository root, navigate to the machine learning code directory and execute the Python application:

cd ml-code


python3 main.py


Ensure that Python 3, the required dependencies, model files, and camera configuration are available before running the application.


### Target Platform

- **Operating System:** QNX Neutrino RTOS 8.0
- **Target Hardware:** Raspberry Pi 4B
- **Development Environment:** QNX Momentics IDE 8.0
- **Build Platform:** QNX SDP 8.0

### General Build and Deployment Workflow

1. Install and configure QNX SDP 8.0.
2. Open the QNX application project in QNX Momentics IDE.
3. Configure the appropriate target build settings and toolchain.
4. Build the application and check the build output.
5. Connect the development laptop to the Raspberry Pi target through Ethernet.
6. Establish the target connection and deploy the generated application.
7. Initialise the connected camera, sensor, motor-control, and communication interfaces.
8. Execute the application on the QNX target.
9. Verify traffic-sign recognition, vehicle responses, and SDV–Non-SDV communication.

**Note:** Refer to the source files and project configuration for the exact build commands, deployment settings, and hardware configuration.

---

## Demonstration

The project demonstration covers:

- QNX 8.0 execution on Raspberry Pi 4B.
- Camera-based recognition of five traffic-sign categories.
- Vehicle responses based on recognised signs.
- Ultrasonic sensor-based obstacle input.
- Bluetooth-based SDV–Non-SDV information exchange.
- Live traffic-sign information on the ESP32 TFT display.
- Cooperative driving scenarios.

The prototype is intended for controlled demonstrations and is not a production-certified autonomous driving system.

## Future Scope

QNX DriveSense provides a foundation for further exploration of intelligent and cooperative vehicle systems.

Potential improvements include:

- Expanding traffic-sign recognition to additional road conditions.
- Improving sensor fusion and environmental awareness.
- Extending V2V communication and cooperative decision-making.
- Exploring more advanced real-time vehicle-control strategies.
- Integrating additional automotive sensors and embedded platforms.

## Project Team

Developed as part of the **QNX Global Hackathon**.

The project brings together embedded systems, real-time operating systems, machine learning, hardware integration, and cooperative vehicle communication.

## Acknowledgement

We would like to acknowledge QNX for providing the platform and opportunity to explore real-time embedded technologies through the QNX Global Hackathon.

---

**QNX DriveSense**

*Perceive. Decide. Communicate. Protect.*
