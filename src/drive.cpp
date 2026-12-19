// drive.cpp
// Differential drive commands in encoder counts per second (cps)

#include <cmath>
#include <cstdlib>

#include "drive.h"
#include "motors.h"

static constexpr float LEFT_WHEEL_DIR = -1;
static constexpr float RIGHT_WHEEL_DIR = 1;
static constexpr float ARC_TURN_CPS = 200;
static constexpr float TURN_IN_PLACE_CPS = 1000;
static constexpr int COUNTS_PER_90_DEG = 1300;
static constexpr float MIN_ARC_RADIUS_MM = 1.0f;

void driveWheels(float leftCps, float rightCps) {
    // Scale both together so the turn ratio is kept
    float peak = fmaxf(fabsf(leftCps), fabsf(rightCps));
    if (peak > DRIVE_MAX_WHEEL_CPS) {
        float scale = DRIVE_MAX_WHEEL_CPS / peak;
        leftCps *= scale;
        rightCps *= scale;
    }
    motorsCommand(leftCps * LEFT_WHEEL_DIR, rightCps * RIGHT_WHEEL_DIR);
}

void driveStop() { motorsStop(); }

void driveForward(float speed) { driveWheels(fabsf(speed), fabsf(speed)); }

void driveBackward(float speed) { driveWheels(-fabsf(speed), -fabsf(speed)); }

void drivePivotCw(float speed) { driveWheels(fabsf(speed), -fabsf(speed)); }

void drivePivotCcw(float speed) { driveWheels(-fabsf(speed), fabsf(speed)); }

// https://introtoroboticsv2.readthedocs.io/en/latest/course/driving/differential_steering.html
static void driveArc(float speed, float radiusMm, bool turnRight) {
    speed = fabsf(speed);
    radiusMm = fabsf(radiusMm);

    if (radiusMm < MIN_ARC_RADIUS_MM) {
        if (turnRight)
            drivePivotCw(speed);
        else
            drivePivotCcw(speed);
        return;
    }

    float halfTrack = DRIVE_TRACK_WIDTH_MM / 2.0f;
    float outerCps = speed * (radiusMm + halfTrack) / radiusMm;
    float innerCps = speed * (radiusMm - halfTrack) / radiusMm;

    if (turnRight)
        driveWheels(outerCps, innerCps);
    else
        driveWheels(innerCps, outerCps);
}

void driveTurnRight(float radiusMm) { driveArc(ARC_TURN_CPS, radiusMm, true); }

void driveTurnLeft(float radiusMm) { driveArc(ARC_TURN_CPS, radiusMm, false); }

bool driveTurn(int degrees, int startLeftCount, int startRightCount) {
    int target = COUNTS_PER_90_DEG * abs(degrees) / 90;
    int left = abs(leftEncoderCount() - startLeftCount);
    int right = abs(rightEncoderCount() - startRightCount);

    if (left >= target && right >= target) {
        driveStop();
        return true;
    }

    float direction = degrees > 0 ? 1.0f : -1.0f;
    float leftCps = left >= target ? 0 : direction * TURN_IN_PLACE_CPS;
    float rightCps = right >= target ? 0 : -direction * TURN_IN_PLACE_CPS;
    driveWheels(leftCps, rightCps);
    return false;
}
