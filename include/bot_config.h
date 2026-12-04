#pragma once
#include "color_sensor.h"

#define BOT_ID 1

#if BOT_ID == 2
constexpr DetectedColor PRIMARY = DetectedColor::Blue;
#elif BOT_ID == 1
constexpr DetectedColor PRIMARY = DetectedColor::Red;
#else
#error "BOT_ID must be 1 or 2"
#endif
