#pragma once
#include "color_sensor.h"

#define BOT_ID 2

// ======================= BOT 1 CONFIG =======================

#if BOT_ID == 1

constexpr DetectedColor PRIMARY = DetectedColor::Red;

static constexpr int TURNAROUND_DEG = 180;

// The bot is not perpendicular to the wall, so it needs to turn a little more
static constexpr int TURN_BEFORE_PARIMARY_DEG = -90;
static constexpr int TURN_AFTER_PRIMARY_DEG = -65;
static constexpr int TURN_YELLOW_DEG = -80;
static constexpr int TURN_HOME_DEG = -90;

static constexpr int TH_CROSSOUTBOUND = 1400;
static constexpr int TH_FOLLOW_PRIMARY_LANE = 1067;
static constexpr int TH_FOLLOW_YELLOW_LANE = 1400;
static constexpr int TH_CROSS_HOME = 1400;

#endif

// ======================= BOT 2 CONFIG =======================

#if BOT_ID == 2

constexpr DetectedColor PRIMARY = DetectedColor::Blue;

static constexpr int TURNAROUND_DEG = -180;

// The bot is not perpendicular to the wall, so it needs to turn a little more
static constexpr int TURN_BEFORE_PARIMARY_DEG = 90;
static constexpr int TURN_AFTER_PRIMARY_DEG = 85;
static constexpr int TURN_YELLOW_DEG = 90;
static constexpr int TURN_HOME_DEG = 90;

static constexpr int TH_CROSSOUTBOUND = 1400;
static constexpr int TH_FOLLOW_PRIMARY_LANE = 1067;
static constexpr int TH_FOLLOW_YELLOW_LANE = 1400;
static constexpr int TH_CROSS_HOME = 1400;

#endif