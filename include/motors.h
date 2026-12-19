// motors.h
// Motor PWM, encoders and closed-loop wheel speed control
// Positive is the direction positive duty spins that motor, drive.cpp maps it to the chassis

#pragma once

constexpr int MCPWM_TIMER_RESOLUTION_HZ = 10000000;
constexpr int PWM_FREQ_HZ = 2000; // H-bridge limit is 5 kHz
constexpr int DUTY_TICK_MAX = MCPWM_TIMER_RESOLUTION_HZ / PWM_FREQ_HZ;

// Starts braked, aborts if a peripheral fails to initialize
void motorsInit();

// Targets in encoder counts per second, applied on the next PID tick
void motorsCommand(float leftCps, float rightCps);
void motorsStop();

int leftEncoderCount();
int rightEncoderCount();

// Open-loop duty
void leftSetSignedDuty(int duty);
void rightSetSignedDuty(int duty);
