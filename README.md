# ESP32 Autonomous Navigation Car

Our project consists of two ESP32 robots use encoder-controlled motors, reflected-light color sensors, and IR wall detection to navigate a track. Each crosses to a wall, turns toward its primary lane (bot 1: red; bot 2: blue), follows yellow, and returns home. WebSocket messages coordinate the robots in joint-track mode.

## Setup

1. Set `BOT_ID` to `1` or `2` in [include/bot_config.h](include/bot_config.h), choose solo or joint mode below, then flash each robot separately.
2. Set `SECRET_SSID` and `SECRET_PASS` in `include/websocket_secrets.h`. Set the server address in [src/websocket.cpp](src/websocket.cpp).
3. Connect over USB and run from root:

   ```sh
   pio run
   pio run -t upload
   pio device monitor -b 115200
   ```

## Switch between solo and joint mode

Mode is selected at compile time in [include/bot_config.h](include/bot_config.h):

- **Joint (default):** keep `#define JOINT_DEMO` enabled on both robots. Flash one with `BOT_ID 1` and the other with `BOT_ID 2`.
- **Solo:** comment out the line as `// #define JOINT_DEMO`. Keep `BOT_ID 1` for the red route or `BOT_ID 2` for the blue route. The robot runs without waiting for its partner, but still needs Wi-Fi to finish startup.

## Run and control

The route starts automatically after Wi-Fi connects. Position each robot at its start, facing across the track toward the opposite wall, before powering it. In joint mode, bot 2 waits for bot 1 to find its primary lane; later, both coordinate access to yellow. Serial output reports state changes and wall readings.

Start the Python controller:

```sh
python3 -m pip install websockets
python3 scripts/webserver_client.py ws://YOUR_SERVER:80/ws
```
Enter commands at the client prompt:

| Input | Action |
| --- | --- |
| `0,0` | Stop and enter manual mode; send before manual driving |
| `1,800` / `2,800` | Forward / backward at 800 encoder counts/s |
| `3,800` / `4,800` | Pivot clockwise / counterclockwise |
| `5,200` / `6,200` | Right / left arc with 200 mm radius |
| `7,0` | Restart the route |

For example, the client converts `7,0` into `MAGICSMOKE67 set: STATE=7,0`.

## Team Members
This project was developed by:
* Joon Heo - CAD, PCB design, and battery charge tracking system
* Jiacheng Huang - role
* Aj Romeo - role
* Larry Qiu - role
* Justin Zhang - role

## Acknowledgments
We would like to thank Professor Al-Zogbi, Professor Carlson, and the EE31 TAs for providing the guidance and resources that helped us complete this project.
