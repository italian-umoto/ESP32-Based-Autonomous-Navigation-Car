/**
 * main.cpp
 * Entry point: initializes all modules, then runs the route state machine
 */

#include <Arduino.h>

#include "battery.h"
#include "collision.h"
#include "color_sensor.h"
#include "fsm.h"
#include "motors.h"
#include "websocket.h"

static FSM fsm;

void setup() {
    delay(2500); // Give the USB serial monitor time to attach

    Serial.begin(115200);

    batteryInit();
    motorsInit();
    colorInit();
    collisionInit();
    websocketInit(); // Blocks until Wi-Fi connects

    delay(500); // Let sensors settle before the first FSM tick
    fsm.begin();
    fsm.startRoute();
}

void loop() { fsm.tick(); }
