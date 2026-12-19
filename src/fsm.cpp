// fsm.cpp
// Route state machine, manual drive commands and joint-demo signaling

#include <Arduino.h>
#include <esp_random.h>
#include <esp_timer.h>

#include "battery.h"
#include "bot_config.h"
#include "collision.h"
#include "drive.h"
#include "fsm.h"
#include "lane_following.h"
#include "motors.h"
#include "pins.h"
#include "websocket.h"

static constexpr float FORWARD_CPS = 1700;
static constexpr int CONFIRM_READS = 2;
static constexpr int ALIGN_ADVANCE_COUNTS = 850; // About 3 inches

static constexpr int SKIP_COLLISION_CHECK = -1;
static constexpr int TELEMETRY_ONLY_THRESHOLD = 10000;

static constexpr uint32_t TELEMETRY_PERIOD_MS = 500;
static constexpr uint32_t RESEND_MS = 100;
static constexpr uint32_t BLINK_PERIOD_MS = 400;
static constexpr uint32_t BLINK_ON_MS = 80;

static constexpr int CMD_STOP = 0;
static constexpr int CMD_FORWARD = 1;    // altValue = speed (cps)
static constexpr int CMD_BACKWARD = 2;   // altValue = speed (cps)
static constexpr int CMD_PIVOT_CW = 3;   // altValue = speed (cps)
static constexpr int CMD_PIVOT_CCW = 4;  // altValue = speed (cps)
static constexpr int CMD_TURN_RIGHT = 5; // altValue = radius (mm)
static constexpr int CMD_TURN_LEFT = 6;  // altValue = radius (mm)
static constexpr int CMD_START_ROUTE = 7;
static constexpr int CMD_PRIMARY_FOUND = 8;
static constexpr int CMD_JOINT_START = 9;
static constexpr int CMD_ACK = 10;
static constexpr int CMD_FINISHED = 11;

static constexpr uint8_t BRIGHT = 64;

struct Rgb {
    uint8_t r, g, b;
};

static constexpr Rgb MANUAL_COLOR = {BRIGHT / 4, BRIGHT / 4, BRIGHT / 4};
static constexpr Rgb ROUTE_COLORS[] = {
    {BRIGHT, 0, 0},      {0, BRIGHT, 0},      {0, 0, BRIGHT},
    {BRIGHT, BRIGHT, 0}, {BRIGHT, 0, BRIGHT}, {0, BRIGHT, BRIGHT},
};
static constexpr int NUM_ROUTE_COLORS = sizeof(ROUTE_COLORS) / sizeof(ROUTE_COLORS[0]);

static const char *const STATE_NAMES[] = {
    "Idle",
    "CrossOutbound",
    "TurnBack",
    "FindPrimaryLane",
    "AdvancePrimaryLane",
    "AlignWithPrimaryLane",
    "FollowPrimaryLane",
    "TurnTowardYellow",
    "FindYellowLane",
    "AdvanceYellowLane",
    "AlignWithYellowLane",
    "FollowYellowLane",
    "TurnTowardHome",
    "CrossHome",
    "Complete",
};
static_assert(sizeof(STATE_NAMES) / sizeof(STATE_NAMES[0]) ==
                  static_cast<int>(FSM::State::Complete) + 1,
              "STATE_NAMES out of sync with FSM::State");

static int collisionThreshold(FSM::State state) {
    switch (state) {
    case FSM::State::CrossOutbound:
        return COLLISION_TH_CROSS_OUTBOUND;
    case FSM::State::FollowPrimaryLane:
        return COLLISION_TH_FOLLOW_PRIMARY;
    case FSM::State::FollowYellowLane:
        return COLLISION_TH_FOLLOW_YELLOW;
    case FSM::State::CrossHome:
        return COLLISION_TH_CROSS_HOME;
    case FSM::State::Idle:
        return TELEMETRY_ONLY_THRESHOLD;
    default:
        return SKIP_COLLISION_CHECK;
    }
}

void FSM::begin() { showState(); }

void FSM::tick() {
    serviceSignals();
    handleCommand();
    readSensors();
    if (solo)
        runRoute();
    else
        handleManual();
    updateLed();
}

void FSM::startRoute() {
    solo = true;
    manualCommand = manualValue = 0;
    transitionTo(State::CrossOutbound);
}

void FSM::handleCommand() {
    Command cmd{};
    if (!getCommand(cmd))
        return;

    switch (cmd.value) {
    case CMD_STOP:
        solo = false;
        manualCommand = manualValue = 0;
        gotPrimaryFound = gotFinished = false;
        pendingSignal = NO_SIGNAL;
        transitionTo(State::Idle);
        break;
    case CMD_START_ROUTE:
        startRoute();
        break;
    case CMD_PRIMARY_FOUND:
        gotPrimaryFound = true;
        signal(CMD_ACK);
        break;
    case CMD_FINISHED:
        gotFinished = true;
        signal(CMD_ACK);
        break;
    case CMD_JOINT_START:
        signal(CMD_ACK);
        break;
    case CMD_ACK:
        pendingSignal = NO_SIGNAL;
        break;
    default:
        if (!solo && cmd.value < CMD_START_ROUTE) {
            manualCommand = cmd.value;
            manualValue = cmd.altValue;
        }
        break;
    }
}

void FSM::readSensors() {
    int threshold = collisionThreshold(state);
    bool checkCollision = threshold != SKIP_COLLISION_CHECK;
#if defined(JOINT_DEMO) && BOT_ID == 2
    checkCollision = checkCollision && gotPrimaryFound;
#endif
    CollisionReading collision = checkCollision ? readCollision(threshold) : CollisionReading{};
    wall = collision.imminentCollision;

    checkBatteryLevel();

    readings = readColors();
    leftColor = classifyColor(readings.left);
    rightColor = classifyColor(readings.right);

    publishTelemetryIfDue(collision.reflected);
}

void FSM::publishTelemetryIfDue(int reflected) {
#ifdef JOINT_DEMO
    (void)reflected;
#else
    static const uint32_t bootId = esp_random();
    static uint32_t lastTelemetryMs = 0;
    static uint32_t sequence = 0;

    uint32_t now = millis();
    if (now - lastTelemetryMs < TELEMETRY_PERIOD_MS)
        return;
    lastTelemetryMs = now;

    char msg[192];
    snprintf(
        msg, sizeof msg,
        "%s color: boot=%08lx seq=%lu t_ms=%llu L=%d,%d,%d (%s) R=%d,%d,%d (%s), Collision: %d",
        CLIENT_ID, (unsigned long)bootId, (unsigned long)sequence++,
        (unsigned long long)(esp_timer_get_time() / 1000), readings.left.rawRed,
        readings.left.rawGreen, readings.left.rawBlue, colorToString(leftColor),
        readings.right.rawRed, readings.right.rawGreen, readings.right.rawBlue,
        colorToString(rightColor), reflected);
    publishTelemetry(msg);
#endif
}

void FSM::handleManual() {
    if (wall)
        manualCommand = manualValue = 0;

    switch (manualCommand) {
    case CMD_FORWARD:
        driveForward(manualValue);
        break;
    case CMD_BACKWARD:
        driveBackward(manualValue);
        break;
    case CMD_PIVOT_CW:
        drivePivotCw(manualValue);
        break;
    case CMD_PIVOT_CCW:
        drivePivotCcw(manualValue);
        break;
    case CMD_TURN_RIGHT:
        driveTurnRight(manualValue);
        break;
    case CMD_TURN_LEFT:
        driveTurnLeft(manualValue);
        break;
    default:
        driveStop();
        break;
    }
}

void FSM::runRoute() {
    switch (state) {
    case State::Idle:
        driveStop();
        break;
    case State::CrossOutbound:
#if defined(JOINT_DEMO) && BOT_ID == 2
        if (!gotPrimaryFound) {
            driveStop();
            break;
        }
#endif
#ifdef JOINT_DEMO
        signalState(CMD_JOINT_START);
#endif
        driveUntilWall(State::TurnBack);
        break;
    case State::TurnBack:
        turnThen(TURNAROUND_DEG, State::FindPrimaryLane);
        break;
    case State::FindPrimaryLane:
        searchForLane(PRIMARY, State::AdvancePrimaryLane, false);
        break;
    case State::AdvancePrimaryLane:
        advanceThen(State::AlignWithPrimaryLane);
        break;
    case State::AlignWithPrimaryLane:
        turnThen(TURN_BEFORE_PRIMARY_DEG, State::FollowPrimaryLane);
        break;
    case State::FollowPrimaryLane:
#ifdef JOINT_DEMO
        signalState(CMD_PRIMARY_FOUND);
#endif
        followLaneUntilWall(PRIMARY, State::TurnTowardYellow);
        break;
    case State::TurnTowardYellow:
        turnThen(TURN_AFTER_PRIMARY_DEG, State::FindYellowLane);
        break;
    case State::FindYellowLane:
        searchForLane(DetectedColor::Yellow, State::AdvanceYellowLane, true);
        break;
    case State::AdvanceYellowLane:
        advanceThen(State::AlignWithYellowLane);
        break;
    case State::AlignWithYellowLane:
        turnThen(TURN_YELLOW_DEG, State::FollowYellowLane);
        break;
    case State::FollowYellowLane:
#if defined(JOINT_DEMO) && BOT_ID == 1
        if (!gotPrimaryFound) {
            driveStop();
            break;
        }
#elif defined(JOINT_DEMO) && BOT_ID == 2
        if (!gotFinished) {
            driveStop();
            break;
        }
#endif
        followLaneUntilWall(DetectedColor::Yellow, State::TurnTowardHome);
        break;
    case State::TurnTowardHome:
        turnThen(TURN_HOME_DEG, State::CrossHome);
        break;
    case State::CrossHome:
        driveUntilWall(State::Complete);
        break;
    case State::Complete:
#ifdef JOINT_DEMO
        signalState(CMD_FINISHED);
#endif
        driveStop();
        break;
    }
}

void FSM::transitionTo(State next) {
    driveStop();
    state = next;
    entryLeftCount = leftEncoderCount();
    entryRightCount = rightEncoderCount();
    consecutiveLaneReads = 0;
    entrySignalSent = false;
    resetLaneFollowing();

    Serial.printf("State -> %s\n", STATE_NAMES[static_cast<int>(next)]);
    showState();
}

void FSM::driveUntilWall(State next) {
    if (wall)
        transitionTo(next);
    else
        driveForward(FORWARD_CPS);
}

void FSM::turnThen(int degrees, State next) {
    if (driveTurn(degrees, entryLeftCount, entryRightCount))
        transitionTo(next);
}

void FSM::searchForLane(DetectedColor color, State next, bool stopAtWall) {
    bool seen = leftColor == color || rightColor == color;
    consecutiveLaneReads = seen ? consecutiveLaneReads + 1 : 0;

    if (stopAtWall && wall)
        driveStop();
    else if (consecutiveLaneReads >= CONFIRM_READS)
        transitionTo(next);
    else
        driveForward(FORWARD_CPS);
}

void FSM::advanceThen(State next) {
    if (countsSinceEntry() < ALIGN_ADVANCE_COUNTS)
        driveForward(FORWARD_CPS);
    else
        transitionTo(next);
}

void FSM::followLaneUntilWall(DetectedColor color, State next) {
    if (wall)
        transitionTo(next);
    else
        performLaneFollowing(color, readings);
}

int FSM::countsSinceEntry() const {
    return (abs(leftEncoderCount() - entryLeftCount) + abs(rightEncoderCount() - entryRightCount)) /
           2;
}

void FSM::showState() {
    const Rgb c = solo ? ROUTE_COLORS[static_cast<int>(state) % NUM_ROUTE_COLORS] : MANUAL_COLOR;
    rgbLedWrite(STATE_INDICATOR_LED, c.r, c.g, c.b);
}

void FSM::updateLed() {
    bool white = pendingSignal != NO_SIGNAL && (millis() % BLINK_PERIOD_MS) < BLINK_ON_MS;
    if (white == ledWhite)
        return;
    ledWhite = white;
    if (white)
        rgbLedWrite(STATE_INDICATOR_LED, BRIGHT, BRIGHT, BRIGHT);
    else
        showState();
}

void FSM::signalState(int cmd) {
    if (entrySignalSent)
        return;
    entrySignalSent = true;
    pendingSignal = cmd;
    lastSignalMs = millis() - RESEND_MS;
}

void FSM::serviceSignals() {
    if (pendingSignal == NO_SIGNAL || millis() - lastSignalMs < RESEND_MS)
        return;
    signal(pendingSignal);
    lastSignalMs = millis();
}
