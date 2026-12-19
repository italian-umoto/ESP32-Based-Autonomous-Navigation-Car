// lane_following.cpp
// PD lane following from the left and right color sensor strengths

#include <Arduino.h>
#include <cmath>

#include "drive.h"
#include "lane_following.h"

static constexpr float BASE_CPS = 1300;
static constexpr float TURN_SLOWDOWN = 0.3f;
static constexpr float KP = 300;
static constexpr float KD = 100;
static constexpr float D_SMOOTHING = 0.2f; // 1 is no smoothing
static constexpr float LOST_STRENGTH = 0.1f;
static constexpr float LOST_ERROR = 0.6f;
static constexpr float SIDE_MEMORY_ERROR = 0.2f;
static constexpr float MAX_ACCEL_CPS2 = 5000.0f;
static constexpr float FIRST_TICK_DT_S = 0.02f;

static float leftCps = 0;
static float rightCps = 0;
static bool hasPreviousTick = false;
static float prevError = 0;
static uint32_t prevMs = 0;
static float smoothedRate = 0;
static int lastSeenSide = 0;
static bool wasLost = false;

void resetLaneFollowing() {
    leftCps = rightCps = 0;
    hasPreviousTick = false;
    prevError = 0;
    smoothedRate = 0;
    lastSeenSide = 0;
    wasLost = false;
}

// Positive error means the lane is to the left
static float steeringError(float left, float right, bool lost) {
    float error = left - right;
    if (error > SIDE_MEMORY_ERROR)
        lastSeenSide = 1;
    else if (error < -SIDE_MEMORY_ERROR)
        lastSeenSide = -1;

    return lost ? lastSeenSide * LOST_ERROR : error;
}

void performLaneFollowing(DetectedColor target, const ColorReadings &readings) {
    float left = targetStrength(readings.left, target);
    float right = targetStrength(readings.right, target);
    bool lost = left < LOST_STRENGTH && right < LOST_STRENGTH;
    float error = steeringError(left, right, lost);

    uint32_t now = millis();
    float dt = hasPreviousTick ? (now - prevMs) / 1000.0f : FIRST_TICK_DT_S;

    // Losing or finding the lane jumps the error, so restart the derivative
    if (!hasPreviousTick || lost != wasLost) {
        hasPreviousTick = true;
        smoothedRate = 0;
    } else if (dt > 0) {
        smoothedRate += D_SMOOTHING * ((error - prevError) / dt - smoothedRate);
    }
    prevError = error;
    prevMs = now;
    wasLost = lost;

    float forward = BASE_CPS * (1.0f - TURN_SLOWDOWN * fabsf(error));
    float correction = constrain(KP * error + KD * smoothedRate, -forward, forward);

    float maxStep = MAX_ACCEL_CPS2 * dt;
    leftCps += constrain(forward + correction - leftCps, -maxStep, maxStep);
    rightCps += constrain(forward - correction - rightCps, -maxStep, maxStep);
    driveWheels(leftCps, rightCps);
}
