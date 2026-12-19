// motor_calibration.cpp
// Duty-to-speed calibration tables and the open-loop test that measured them

#include <Arduino.h>

#include "motor_calibration.h"
#include "motors.h"

struct CalibrationPoint {
    float duty;
    float cps;
};

// Measured with runMotorCalibration, cps is always positive
static constexpr CalibrationPoint LEFT_FORWARD[] = {
    {0, 0},       {250, 0},     {500, 0},     {750, 0},     {1000, 0},
    {1250, 740},  {1500, 1019}, {1750, 1247}, {2000, 1436}, {2250, 1583},
    {2500, 1725}, {2750, 1825}, {3000, 1924}, {3250, 2000}, {3500, 2118},
    {3750, 2164}, {4000, 2242}, {4250, 2285}, {4500, 2337}, {4750, 2428},
};

static constexpr CalibrationPoint LEFT_REVERSE[] = {
    {0, 0},       {250, 0},     {500, 0},     {750, 173},   {1000, 457},
    {1250, 761},  {1500, 1057}, {1750, 1289}, {2000, 1473}, {2250, 1632},
    {2500, 1769}, {2750, 1913}, {3000, 2000}, {3250, 2112}, {3500, 2165},
    {3750, 2243}, {4000, 2311}, {4250, 2403}, {4500, 2428}, {4750, 2436},
};

static constexpr CalibrationPoint RIGHT_FORWARD[] = {
    {0, 0},       {250, 0},     {500, 0},     {750, 0},     {1000, 0},
    {1250, 479},  {1500, 756},  {1750, 991},  {2000, 1207}, {2250, 1343},
    {2500, 1527}, {2750, 1664}, {3000, 1785}, {3250, 1892}, {3500, 2001},
    {3750, 2107}, {4000, 2201}, {4250, 2283}, {4500, 2347}, {4750, 2432},
};

static constexpr CalibrationPoint RIGHT_REVERSE[] = {
    {0, 0},       {250, 0},     {500, 0},     {750, 0},     {1000, 0},
    {1250, 509},  {1500, 793},  {1750, 1025}, {2000, 1235}, {2250, 1405},
    {2500, 1562}, {2750, 1700}, {3000, 1820}, {3250, 1956}, {3500, 2083},
    {3750, 2179}, {4000, 2281}, {4250, 2372}, {4500, 2466}, {4750, 2544},
};

template <size_t N> static float dutyForCps(const CalibrationPoint (&table)[N], float cps) {
    if (cps <= table[0].cps)
        return table[0].duty;

    for (size_t i = 1; i < N; i++) {
        if (table[i].cps >= cps) {
            float fraction = (cps - table[i - 1].cps) / (table[i].cps - table[i - 1].cps);
            return table[i - 1].duty + fraction * (table[i].duty - table[i - 1].duty);
        }
    }
    return table[N - 1].duty;
}

float feedforwardLeftDuty(float cps) {
    return cps > 0 ? dutyForCps(LEFT_FORWARD, cps) : -dutyForCps(LEFT_REVERSE, -cps);
}

float feedforwardRightDuty(float cps) {
    return cps > 0 ? dutyForCps(RIGHT_FORWARD, cps) : -dutyForCps(RIGHT_REVERSE, -cps);
}

static constexpr int TEST_STEPS = 20;
static constexpr int SETTLE_MS = 500;
static constexpr int MEASURE_MS = 1000;
static constexpr int DIRECTIONS[] = {1, -1};

static void measureAtDuty(int signedDuty) {
    leftSetSignedDuty(signedDuty);
    rightSetSignedDuty(signedDuty);
    delay(SETTLE_MS);

    int startLeft = leftEncoderCount();
    int startRight = rightEncoderCount();
    delay(MEASURE_MS);

    int leftCps = (leftEncoderCount() - startLeft) * 1000 / MEASURE_MS;
    int rightCps = (rightEncoderCount() - startRight) * 1000 / MEASURE_MS;
    Serial.printf("Duty = %d: left = %d, right = %d\n", abs(signedDuty), leftCps, rightCps);
}

void runMotorCalibration() {
    Serial.println("Duty -> counts per second");
    for (int direction : DIRECTIONS) {
        Serial.println(direction > 0 ? "Forward:" : "Reverse:");
        for (int duty = 0; duty < DUTY_TICK_MAX; duty += DUTY_TICK_MAX / TEST_STEPS)
            measureAtDuty(direction * duty);
    }
    leftSetSignedDuty(0);
    rightSetSignedDuty(0);
}
