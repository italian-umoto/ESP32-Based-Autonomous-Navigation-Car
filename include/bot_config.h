#pragma once
#include "color_sensor.h"

#define JOINT_DEMO

#define BOT_ID 1

// ======================= BOT 1 CONFIG =======================

#if BOT_ID == 1

constexpr DetectedColor PRIMARY = DetectedColor::Red;

static constexpr int TURNAROUND_DEG = 180;

// The bot is not perpendicular to the wall, so it needs to turn a little more
static constexpr int TURN_BEFORE_PARIMARY_DEG = -90;
static constexpr int TURN_AFTER_PRIMARY_DEG = -65;
static constexpr int TURN_YELLOW_DEG = -80;
static constexpr int TURN_HOME_DEG = -90;

#ifdef JOINT_DEMO
static constexpr int TH_CROSSOUTBOUND = 100;
#else
static constexpr int TH_CROSSOUTBOUND = 120;
#endif
static constexpr int TH_FOLLOW_PRIMARY_LANE = 130;
static constexpr int TH_FOLLOW_YELLOW_LANE = 220;
static constexpr int TH_CROSS_HOME = 270;

// COLOR DETECTION CODE
constexpr int NUM_SAMPLES = 16; // ADC reads averaged per measurement
constexpr int SETTLE_US = 500;  // wait after switching an LED

constexpr int YELLOW_R_MIN = 2300; // red max 1860  | yellow min ~2800
constexpr int YELLOW_G_MIN = 2300; // dark/red max ~1380 | yellow min ~3120
constexpr int BLUE_G_MIN = 2000;   // non-blue max ~1380 | blue min ~2765
constexpr int BLUE_B_MIN = 1650;   // non-blue max ~1330 | blue min ~2030
constexpr int BLUE_R_MAX = 1500;   // blue max ~1070
constexpr int RED_R_MIN = 1250;    // dark max ~810 | red min ~1650
constexpr int RED_G_MAX = 1800;    // red max ~1380
constexpr int RED_B_MAX = 1600;    // red max ~1305

constexpr float DARK_R = 780.0f, RED_R_FULL = 1760.0f; // red: red channel
constexpr float DARK_R2 = 780.0f,
                YELLOW_R_FULL = 3000.0f;                 // yellow: red channel
constexpr float DARK_G = 1200.0f, BLUE_G_FULL = 2780.0f; // blue: green channel

#endif

// ======================= BOT 2 CONFIG =======================

#if BOT_ID == 2

constexpr DetectedColor PRIMARY = DetectedColor::Blue;

static constexpr int TURNAROUND_DEG = -170;

// The bot is not perpendicular to the wall, so it needs to turn a little more
static constexpr int TURN_BEFORE_PARIMARY_DEG = 90;
static constexpr int TURN_AFTER_PRIMARY_DEG = 85;
static constexpr int TURN_YELLOW_DEG = 90;
static constexpr int TURN_HOME_DEG = 90;

#ifdef JOINT_DEMO
static constexpr int TH_CROSSOUTBOUND = 150;
#else
static constexpr int TH_CROSSOUTBOUND = 150;
#endif
static constexpr int TH_FOLLOW_PRIMARY_LANE = 100;
static constexpr int TH_FOLLOW_YELLOW_LANE = 150;
static constexpr int TH_CROSS_HOME = 145;


// COLOR DETECTION CODE
constexpr int NUM_SAMPLES = 16;
constexpr int SETTLE_US = 500;

// YELLOW
constexpr int YELLOW_R_MIN = 300;
constexpr int YELLOW_G_MIN = 500;

// BLUE
constexpr int BLUE_G_MIN = 500;
constexpr int BLUE_B_MIN = 425;
constexpr int BLUE_R_MAX = 250;

// RED
constexpr int RED_R_MIN = 145;
constexpr int RED_G_MAX = 1150;
constexpr int RED_B_MAX = 320;

// COLOR STRENGTH CALIBRATION
// Temporarily calibrated to the right sensor

constexpr float DARK_R = 105.0f;
constexpr float RED_R_FULL = 389.0f;

constexpr float DARK_R2 = 105.0f;
constexpr float YELLOW_R_FULL = 804.0f;

constexpr float DARK_G = 157.0f;
constexpr float BLUE_G_FULL = 648.0f;


#endif
