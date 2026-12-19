// motor_calibration.h
// Duty-to-speed calibration tables and the open-loop test that measured them

#pragma once

// Signed counts per second to signed duty ticks
float feedforwardLeftDuty(float cps);
float feedforwardRightDuty(float cps);

// Prints counts per second at each duty step, run before motorsCommand is ever called
void runMotorCalibration();
