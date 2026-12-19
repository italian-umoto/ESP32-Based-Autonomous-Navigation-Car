// lane_following.h
// PD lane following from the left and right color sensor strengths

#pragma once

#include "color_sensor.h"

void performLaneFollowing(DetectedColor target, const ColorReadings &readings);
void resetLaneFollowing();
