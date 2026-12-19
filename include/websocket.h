// websocket.h
// Wi-Fi and websocket link to the course server, commands in and telemetry out
//
// Commands arrive as "<CLIENT_ID> set: STATE=<value>,<altValue>"
// Example: "MAGICSMOKE67 set: STATE=1,800"
//
//   0   Stop, cancels the route and returns to manual mode
//   1   Forward, altValue = speed (cps)
//   2   Backward, altValue = speed (cps)
//   3   Pivot clockwise, altValue = speed (cps)
//   4   Pivot counterclockwise, altValue = speed (cps)
//   5   Right turn, altValue = radius (mm)
//   6   Left turn, altValue = radius (mm)
//   7   Start or restart the route, altValue unused
//   8   Joint demo, partner found the primary lane
//   9   Joint demo, partner started
//   10  Joint demo, acknowledge
//   11  Joint demo, partner finished
//
// 1-6 are ignored while the route is running, any other value is ignored

#pragma once

#include <stdint.h>

struct Command {
    uint32_t value = 0;
    uint32_t altValue = 0;
};

extern const char *CLIENT_ID;

void websocketInit();

// True and fills outCmd if a new command arrived since the last call
bool getCommand(Command &outCmd);
void publishTelemetry(const char *msg);
void signal(int cmd);
