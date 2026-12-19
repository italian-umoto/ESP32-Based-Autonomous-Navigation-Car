<p align="center">
  <img src="assets/magic-smoke-logo.png" alt="Team Magic Smoke logo" width="380">
</p>

<h1 align="center">ESP32 Autonomous Navigation Car</h1>

<p align="center">
  <strong>Team Magic Smoke · EE31 Junior Design Project</strong><br>
  Autonomous Navigation, Embedded Control, Custom Hardware, and Cooperative Robotics.
</p>

<p align="center">
  <a href="assets/robot.jpg"><img src="assets/robot.jpg" alt="Assembled Magic Smoke autonomous robot with its custom chassis, PCB, ESP32, motors, and optical sensors" width="520"></a>
</p>

## Overview

Team Magic Smoke designed and built two ESP32-based robots that autonomously navigate a color-coded track. Each robot uses encoder-controlled motors, reflected-light color sensing, and infrared wall detection to identify its position and follow a prescribed route.

The robots approach a wall, turn toward their assigned primary-colored lane (red for Bot 1 and blue for Bot 2), follow the shared yellow lane, and return to their starting area. In joint mode, the robots exchange messages over a Wi-Fi WebSocket connection to coordinate their movements and access to the shared lane.

## Key Features

- **Autonomous navigation:** Color detection and infrared wall sensing guide each robot along its assigned route.
- **Closed-loop motor control:** Magnetic encoders provide wheel-motion feedback for speed and maneuver control.
- **Cooperative operation:** WebSocket communication coordinates the two robots in joint mode; solo mode supports independent operation.
- **Custom electronics:** A dedicated PCB integrates motor control, sensor connections, power regulation, and battery monitoring.
- **Modular mechanical design:** A 3D-printed chassis, removable ESP32, and labeled screw terminals make assembly and maintenance easier.
- **Battery monitoring:** A filtered battery-voltage measurement drives a dedicated low-battery warning LED.

## Table of Contents
- Hardware
  - Custom PCB
  - Circuit Schematic
  - Wiring Diagram
  - Mechanical Assembly
- Software and Setup
  - Prerequisites
  - Configuring the Firmware
  - Operating Modes
  - Build, Upload, and Monitor
- Autonomous Operation
  - Manual Control
  - Calibration and Troubleshooting
- Battery Monitoring and Network Security
- Team Members
- Acknowledgements

## Hardware

| Subsystem | Components / implementation |
| --- | --- |
| Microcontroller | ESP32-S3-DevKitC |
| Motor driver | L293D dual H-bridge |
| Drive system | Two Pololu 120:1 mini plastic gearmotors, magnetic encoders, and 60 × 8 mm wheels |
| Color sensing | RGB illumination and two visible-light phototransistors (TEPT5600) |
| Wall detection | Infrared LED and IR phototransistor |
| Power supply | Six AA cells, 5 V linear regulator, and battery-voltage sensing circuit |
| Chassis | Custom 3D-printed PETG body and two ball casters |

The team's prototype cost estimate was **$191.11 per robot**, including an estimated $100 for PCB fabrication. This is a project estimate rather than a current purchasing quote.

### Custom PCB

The main board brings the power circuitry, ESP32 connections, H-bridge, and sensor interfaces together in a single modular design. The ESP32 is socketed for easy replacement, and the connectors are labeled by subsystem.

| Front copper layout | Back copper layout |
| :---: | :---: |
| [<img src="assets/pcb-front.png" alt="Front copper and silkscreen layout of the custom PCB" width="360">](assets/pcb-front.png) | [<img src="assets/pcb-back.png" alt="Back copper layout of the custom PCB with Team Magic Smoke artwork" width="360">](assets/pcb-back.png) |

### Circuit Schematic

<p align="center">
  <a href="assets/schematic.png"><img src="assets/schematic.png" alt="Electrical schematic showing the ESP32, L293D motor driver, power management, color sensor, IR distance sensor, and battery monitoring" width="850"></a>
</p>

The schematic includes the ESP32 pin connections, motor control, battery-voltage divider, power regulation, and optical sensing circuitry. Click the figure for a full-resolution view.

### Wiring Diagram

<p align="center">
  <a href="assets/wiring-diagram.png"><img src="assets/wiring-diagram.png" alt="Wiring diagram connecting the color sensor perfboard, left motor, right motor, and battery pack to the main PCB" width="800"></a>
</p>

Use the wiring diagram to connect the battery, motors and encoders, and color-sensor module to their labeled PCB terminals. Refer to the circuit schematic for the infrared wall sensor and detailed electrical connections.

### Mechanical Assembly

1. Mount the drive motors, wheels, and ball casters to the chassis.
2. Install the downward-facing color-sensor module and the main PCB.
3. Seat the ESP32 in its headers and connect the sensor and motor wiring according to the diagrams.
4. Secure the battery pack and verify all connections before applying power.

| Top view | Underside |
| :---: | :---: |
| [<img src="assets/robot-top.jpg" alt="Top view showing the ESP32 and main PCB on the pink chassis" width="280">](assets/robot-top.jpg) | [<img src="assets/robot-bottom.jpg" alt="Underside showing the battery holder, wheels, ball casters, and color-sensor perfboard" width="280">](assets/robot-bottom.jpg) |

## Software and Setup

### Prerequisites

- PlatformIO (CLI or VS Code extension)
- A USB cable for programming the ESP32
- Access to the configured Wi-Fi network and a compatible WebSocket server
- Python 3 and the `websockets` package (for the optional manual controller)

Clone the repository and enter the project directory:

```bash
git clone https://github.com/italian-umoto/ESP32-Based-Autonomous-Navigation-Car.git
cd ESP32-Based-Autonomous-Navigation-Car
```

### Configure the Firmware

1. Set `BOT_ID` to `1` or `2` in `include/bot_config.h`.
2. Select joint or solo mode using `JOINT_DEMO` in the same configuration file.
3. Set `SECRET_SSID` and `SECRET_PASS` in `include/websocket_secrets.h`, using the repository's example credentials header as a starting point.
4. Configure the WebSocket server address in `src/websocket.cpp`.

Keep your actual Wi-Fi credentials out of Git. Flash each robot separately with its corresponding `BOT_ID`.

### Build, Upload, and Monitor

Connect the ESP32 to your computer over USB and run the following from the repository root:

```bash
pio run
pio run -t upload
pio device monitor -b 115200
```

### Operating Modes

| Mode | Configuration | Behavior |
| --- | --- | --- |
| Joint (default) | Enable `#define JOINT_DEMO` on both robots. Set one to `BOT_ID 1` and the other to `BOT_ID 2`. | Both robots coordinate via the WebSocket server. |
| Solo | Comment out `JOINT_DEMO`, then select either bot ID. | One robot independently follows its assigned route. Wi-Fi is still required at startup. |

## Autonomous Operation

Position the robots at their respective starting locations, facing across the track toward the opposite wall, before switching them on. The autonomous route begins after Wi-Fi connects.

1. Each robot approaches and detects the opposing wall.
2. The robot turns to find its assigned primary lane: red for Bot 1 or blue for Bot 2.
3. The robot follows the yellow portion of the route.
4. The robot completes the course and returns to its starting area.

In joint mode, Bot 2 waits for Bot 1 to find its primary lane, and both robots coordinate access to yellow through the WebSocket server. Serial output reports state transitions and wall-sensor readings.

<p align="center">
  <a href="assets/dual-robots.jpg"><img src="assets/dual-robots.jpg" alt="Pink and blue Magic Smoke robot prototypes during development, with the underside of the pink robot visible" width="440"></a><br>
  <em>The two Magic Smoke robot prototypes.</em>
</p>

### Manual Control

The repository includes a Python WebSocket client for sending commands to the robots. Install its dependency and connect it to your server:

```bash
python3 -m pip install websockets
python3 scripts/webserver_client.py ws://YOUR_SERVER:80/ws
```

Enter commands at the client prompt as comma-separated integer pairs:

| Command | Action |
| --- | --- |
| `0,0` | Stop and enter manual mode; send before manual driving. |
| `1,800` / `2,800` | Drive forward / backward at 800 encoder counts per second. |
| `3,800` / `4,800` | Pivot clockwise / counterclockwise. |
| `5,200` / `6,200` | Turn in a right / left arc with a 200 mm radius. |
| `7,0` | Restart the autonomous route. |

### Calibration and Troubleshooting

Before a test run, tune the color-detection thresholds, IR wall-detection threshold, and driving parameters for the track and lighting conditions.

- **Robot does not start:** Check battery power, Wi-Fi credentials, server address, and network availability.
- **Robot waits in joint mode:** Verify both robots are connected to the WebSocket server and have different bot IDs. A repeatedly flashing white RGB LED can indicate that an acknowledgment from the partner is still pending.
- **Unstable optical readings:** Reduce ambient light interference with a sensor enclosure and recalibrate the thresholds for the test environment.
- **Low-battery warning:** Replace the depleted cells or recharge them if they are rechargeable.

## Battery Monitoring and Network Security

The battery-monitoring circuit uses a resistor divider to scale the battery voltage into the ESP32 ADC range. The firmware smooths voltage readings to reduce false warnings from short motor-related voltage dips and turns on a dedicated LED when the filtered voltage falls below its configured threshold.

The robots act as WebSocket clients rather than hosting their own servers. Incoming commands are checked for the intended robot ID, message source, and expected command format. The current implementation uses an unencrypted connection and fixed client IDs, so it is intended for a controlled network. A future deployment should use TLS (`wss://`), authenticated per-robot credentials, and server-side authorization.

## Team Members
This project was developed by:
* Joon Heo - CAD, PCB design, and battery charge tracking system
* Jiacheng Huang - Hardware, Color Sensing, Collision Avoidance, Track Navigation
* Aj Romeo - role
* Larry Qiu - role
* Justin Zhang - role

## Acknowledgments
We would like to thank Professor Al-Zogbi, Professor Carlson, and the EE31 TAs for providing the guidance and resources that helped us complete this project.
