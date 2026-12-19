// drive.h
// Differential drive commands in encoder counts per second (cps)

#pragma once

constexpr float DRIVE_TRACK_WIDTH_MM = 220.0f;
constexpr float DRIVE_MAX_WHEEL_CPS = 1700.0f;

void driveWheels(float leftCps, float rightCps);

// Sign of speed is ignored
void driveStop();
void driveForward(float speed);
void driveBackward(float speed);
void drivePivotCw(float speed);
void drivePivotCcw(float speed);

// Radius under 1 mm pivots in place
void driveTurnRight(float radiusMm);
void driveTurnLeft(float radiusMm);

// Positive degrees turn clockwise, call every tick until it returns true
bool driveTurn(int degrees, int startLeftCount, int startRightCount);
