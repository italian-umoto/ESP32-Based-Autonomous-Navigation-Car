#pragma once
#include "color_sensor.h"

#define BOT_ID 1

#if BOT_ID == 1
constexpr DetectedColor PRIMARY = DetectedColor::Blue;
constexpr int TURN_DEG = -80;
constexpr char *CLIENT_ID = "MAGICSMOKE67";
constexpr char *OTHER_CLIENT_ID = "MSMOKETEST01";
#elif BOT_ID == 2
constexpr DetectedColor PRIMARY = DetectedColor::Red;
constexpr int TURN_DEG = 80;
constexpr char *OTHER_CLIENT_ID = "MAGICSMOKE67";
constexpr char *CLIENT_ID = "MSMOKETEST01";
#else
#error "BOT_ID must be 1 or 2"
#endif
