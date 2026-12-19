// bot_config.h
// Per-bot route, collision and color calibration, set BOT_ID before flashing

#pragma once

#include "color_sensor.h"

#define BOT_ID 1
#define JOINT_DEMO // Comment out for a solo run

#if BOT_ID == 1

constexpr DetectedColor PRIMARY = DetectedColor::Red;

// Not square to the wall after turning back, so some turns differ from 90
constexpr int TURNAROUND_DEG = 180;
constexpr int TURN_BEFORE_PRIMARY_DEG = -90;
constexpr int TURN_AFTER_PRIMARY_DEG = -65;
constexpr int TURN_YELLOW_DEG = -80;
constexpr int TURN_HOME_DEG = -90;

#ifdef JOINT_DEMO
constexpr int COLLISION_TH_CROSS_OUTBOUND = 100;
#else
constexpr int COLLISION_TH_CROSS_OUTBOUND = 120;
#endif
constexpr int COLLISION_TH_FOLLOW_PRIMARY = 130;
constexpr int COLLISION_TH_FOLLOW_YELLOW = 220;
constexpr int COLLISION_TH_CROSS_HOME = 270;

constexpr int YELLOW_R_MIN = 2300;
constexpr int YELLOW_G_MIN = 2300;
constexpr int BLUE_G_MIN = 2000;
constexpr int BLUE_B_MIN = 1650;
constexpr int BLUE_R_MAX = 1500;
constexpr int RED_R_MIN = 1250;
constexpr int RED_G_MAX = 1800;
constexpr int RED_B_MAX = 1600;

constexpr float DARK_R = 780.0f;
constexpr float DARK_G = 1200.0f;
constexpr float RED_R_FULL = 1760.0f;
constexpr float YELLOW_R_FULL = 3000.0f;
constexpr float BLUE_G_FULL = 2780.0f;

#elif BOT_ID == 2

constexpr DetectedColor PRIMARY = DetectedColor::Blue;

constexpr int TURNAROUND_DEG = -170;
constexpr int TURN_BEFORE_PRIMARY_DEG = 90;
constexpr int TURN_AFTER_PRIMARY_DEG = 85;
constexpr int TURN_YELLOW_DEG = 90;
constexpr int TURN_HOME_DEG = 90;

constexpr int COLLISION_TH_CROSS_OUTBOUND = 150;
constexpr int COLLISION_TH_FOLLOW_PRIMARY = 100;
constexpr int COLLISION_TH_FOLLOW_YELLOW = 150;
constexpr int COLLISION_TH_CROSS_HOME = 145;

constexpr int YELLOW_R_MIN = 300;
constexpr int YELLOW_G_MIN = 500;
constexpr int BLUE_G_MIN = 500;
constexpr int BLUE_B_MIN = 425;
constexpr int BLUE_R_MAX = 250;
constexpr int RED_R_MIN = 145;
constexpr int RED_G_MAX = 1150;
constexpr int RED_B_MAX = 320;

// Strength calibrated on the right sensor
constexpr float DARK_R = 105.0f;
constexpr float DARK_G = 157.0f;
constexpr float RED_R_FULL = 389.0f;
constexpr float YELLOW_R_FULL = 804.0f;
constexpr float BLUE_G_FULL = 648.0f;

#else
#error "BOT_ID must be 1 or 2"
#endif
