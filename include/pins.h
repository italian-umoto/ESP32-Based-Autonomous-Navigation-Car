// pins.h
// ESP32-S3 GPIO assignments for the main PCB

#pragma once

// Motors and encoders
constexpr int LEFT_M1 = 20;
constexpr int LEFT_M2 = 4;
constexpr int LEFT_A = 41;
constexpr int LEFT_B = 42;
constexpr int RIGHT_M1 = 39;
constexpr int RIGHT_M2 = 40;
constexpr int RIGHT_A = 2;
constexpr int RIGHT_B = 1;

// Color sensor
constexpr int LEFT_COLOR_SENSOR_PIN = 6;
constexpr int RIGHT_COLOR_SENSOR_PIN = 10;
constexpr int RED_LED_PIN = 16;
constexpr int GREEN_LED_PIN = 7;
constexpr int BLUE_LED_PIN = 15;

// Collision sensor
constexpr int IR_LED_PIN = 8;
constexpr int COLLISION_SENSOR_PIN = 9;

// Battery
constexpr int BAT_VOLTAGE_PIN = 3;
constexpr int BAT_STATUS_LED_PIN = 11;

// State
constexpr int STATE_INDICATOR_LED = 38;
constexpr int STATE_TRANSITION_PIN = 5;
