// battery.cpp
// Battery voltage monitoring and low-battery LED

#include <Arduino.h>

#include "battery.h"
#include "pins.h"

static constexpr double R_SHUNT = 2.2e6;
static constexpr double R_DIV = 4.7e6;
static constexpr double DIVIDER_RATIO = (R_SHUNT + R_DIV) / R_SHUNT;
static constexpr double CALIBRATION_OFFSET_V = 1.6;
static constexpr double THRESHOLD_VOLTAGE = 9.0;
static constexpr int FILTER_SAMPLES = 10;

static double filteredVoltage;

static double readBatteryVoltage() {
    return analogRead(BAT_VOLTAGE_PIN) * DIVIDER_RATIO / 1000.0 - CALIBRATION_OFFSET_V;
}

void batteryInit() {
    pinMode(BAT_VOLTAGE_PIN, INPUT);
    pinMode(BAT_STATUS_LED_PIN, OUTPUT);
    filteredVoltage = readBatteryVoltage();
}

BatteryLevel checkBatteryLevel() {
    double voltage = readBatteryVoltage();
    filteredVoltage = (filteredVoltage * (FILTER_SAMPLES - 1) + voltage) / FILTER_SAMPLES;

    bool isLow = filteredVoltage < THRESHOLD_VOLTAGE;
    digitalWrite(BAT_STATUS_LED_PIN, isLow ? HIGH : LOW);
    return isLow ? BatteryLevel::REPLACE : BatteryLevel::GOOD;
}
