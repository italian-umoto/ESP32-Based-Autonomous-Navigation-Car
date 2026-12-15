#include "fsm.h"
#include "battery.h"
#include "bot_config.h"
#include "collision.h"
#include "drive.h"
#include "lane_following.h"
#include "motors.h"
#include "pins.h"
#include "websocket.h"
#include <Arduino.h>
#include <esp_random.h>
#include <esp_timer.h>

const char *CLIENT_ID_FSM = "MAGICSMOKE67";

static constexpr float FORWARD_CPS = 1700;
static constexpr float BACKUP_CPS = 800;
static constexpr int CONFIRM_READS = 2;
// Forward duration before alignment. Starting estimate for about 3 inches;
// tune on the bot at FORWARD_CPS.
static constexpr int ALIGN_ADVANCE_COUNTS = 850;
static constexpr int ALIGN_BACKUP_COUNTS = 500;

// websocket commands / manualCommand values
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

// for button and onboard LED
static constexpr uint32_t BUTTON_DEBOUNCE_MS = 10;
static constexpr uint8_t BRIGHT = 64;

struct Rgb {
  uint8_t r, g, b;
};

// colors for steps
static constexpr Rgb MANUAL_COLOR = {BRIGHT / 4, BRIGHT / 4, BRIGHT / 4};
static constexpr Rgb ROUTE_COLORS[] = {
    {BRIGHT, 0, 0},      {0, BRIGHT, 0},      {0, 0, BRIGHT},
    {BRIGHT, BRIGHT, 0}, {BRIGHT, 0, BRIGHT}, {0, BRIGHT, BRIGHT},
};
static constexpr int NUM_ROUTE_COLORS =
    sizeof(ROUTE_COLORS) / sizeof(ROUTE_COLORS[0]);

// for debug
static const char *stateName(FSM::State state) {
  switch (state) {
  case FSM::State::Idle:
    return "Idle";
  case FSM::State::CrossOutbound:
    return "CrossOutbound";
  case FSM::State::TurnBack:
    return "TurnBack";
  case FSM::State::FindPrimaryLane:
    return "FindPrimaryLane";
  case FSM::State::AdvancePrimaryLane:
    return "AdvancePrimaryLane";
  case FSM::State::AlignWithPrimaryLane:
    return "AlignWithPrimaryLane";
  case FSM::State::FollowPrimaryLane:
    return "FollowPrimaryLane";
  case FSM::State::BackupFromWall:
    return "BackupFromWall";
  case FSM::State::TurnTowardYellow:
    return "TurnTowardYellow";
  case FSM::State::FindYellowLane:
    return "FindYellowLane";
  case FSM::State::AdvanceYellowLane:
    return "AdvanceYellowLane";
  case FSM::State::AlignWithYellowLane:
    return "AlignWithYellowLane";
  case FSM::State::FollowYellowLane:
    return "FollowYellowLane";
  case FSM::State::TurnTowardHome:
    return "TurnTowardHome";
  case FSM::State::CrossHome:
    return "CrossHome";
  case FSM::State::Complete:
    return "Complete";
  }
  return "Unknown";
}

void FSM::begin() {
  pinMode(STATE_TRANSITION_PIN, INPUT_PULLUP);
  showState();
  state = State::CrossOutbound;
}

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

void FSM::handleCommand() {
  Command cmd{};
  if (getCommand(cmd)) {
    switch (cmd.value) {
    case CMD_STOP:
      solo = false;
      manualCommand = manualValue = 0;
      gotPrimaryFound = gotFinished = false;
      outgoing = -1;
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
      outgoing = -1; // stop re-sending
      break;
    default:
      if (!solo && cmd.value < CMD_START_ROUTE) {
        manualCommand = cmd.value;
        manualValue = cmd.altValue;
      }
      break;
    }
  }
}

static constexpr uint32_t TELEMETRY_PERIOD_MS = 500;

void FSM::readSensors() {

  CollisionReading collision{};
#if defined(JOINT_DEMO) && BOT_ID == 2
  if (gotPrimaryFound) {
#endif
    switch (state) {
    case State::CrossOutbound:
      collision = readCollisionDetection(TH_CROSSOUTBOUND);
      break;
    case State::FollowPrimaryLane:
      collision = readCollisionDetection(TH_FOLLOW_PRIMARY_LANE);
      break;
    case State::FollowYellowLane:
      collision = readCollisionDetection(TH_FOLLOW_YELLOW_LANE);
      break;
    case State::CrossHome:
      collision = readCollisionDetection(TH_CROSS_HOME);
      break;
    case State::Idle:
      collision = readCollisionDetection(10000);
    default:
      break;
    }
#if defined(JOINT_DEMO) && BOT_ID == 2
  }
#endif

  wall = collision.imminent_collision;

  BatteryLevel batlevel = checkBatteryLevel();

  readings = readColors();
  leftColor = classifyColor(readings.left);
  rightColor = classifyColor(readings.right);

  static uint32_t lastTelemetryMs = 0;
  static const uint32_t bootId = esp_random();
  static uint32_t sequence = 0;

  const uint32_t now = millis();

  if (now - lastTelemetryMs >= TELEMETRY_PERIOD_MS) {
    lastTelemetryMs = now;

    char msg[256];

    snprintf(msg, sizeof(msg),
             "%s color: boot=%08lx seq=%lu t_ms=%llu "
             "L=%d,%d,%d (%s) R=%d,%d,%d (%s), Collison: %d",
             CLIENT_ID_FSM, (unsigned long)bootId, (unsigned long)sequence++,
             (unsigned long long)(esp_timer_get_time() / 1000),

             // Left sensor raw readings and detected color
             readings.left.rawRed, readings.left.rawGreen,
             readings.left.rawBlue, colorToString(leftColor),

             // Right sensor raw readings and detected color
             readings.right.rawRed, readings.right.rawGreen,
             readings.right.rawBlue, colorToString(rightColor),

             collision.reflected

    );
#ifndef JOINT_DEMO
    publishTelemetry(msg);
#endif
  }
}

void FSM::handleManual() {
  // a wall cancels whatever manual command was running
  if (wall)
    manualCommand = manualValue = 0;
  switch (manualCommand) {
  case CMD_FORWARD:
    drive_forward(manualValue);
    break;
  case CMD_BACKWARD:
    drive_backward(manualValue);
    break;
  case CMD_PIVOT_CW:
    drive_pivot_cw(manualValue);
    break;
  case CMD_PIVOT_CCW:
    drive_pivot_ccw(manualValue);
    break;
  case CMD_TURN_RIGHT:
    drive_turn_right(manualValue);
    break;
  case CMD_TURN_LEFT:
    drive_turn_left(manualValue);
    break;
  default:
    drive_stop();
    break;
  }
}

// do the step
void FSM::runRoute() {
  switch (state) {
  case State::Idle:
    drive_stop();
    break;
  case State::Complete:
#ifdef JOINT_DEMO
    signalState(CMD_FINISHED);
#endif
    drive_stop();
    break;
  // ALL OF THESE ARE TAKING NEXT STATE AS A PARAM
  // go forward -> turn around -> find the primary lane
  case State::CrossOutbound: // 1
#if defined(JOINT_DEMO) && BOT_ID == 2
    if (!gotPrimaryFound) {
      drive_stop();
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
    turnThen(TURN_BEFORE_PARIMARY_DEG, State::FollowPrimaryLane);
    break;
  case State::FollowPrimaryLane: // 2
#if defined(JOINT_DEMO)
    signalState(CMD_PRIMARY_FOUND);
#endif
    followLaneUntilWall(PRIMARY, State::TurnTowardYellow);
    break;
  case State::BackupFromWall:
    backupThen(State::TurnTowardYellow);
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
  case State::FollowYellowLane: // 3
#if defined(JOINT_DEMO) && BOT_ID == 1
    if (!gotPrimaryFound) {
      drive_stop();
      break;
    }
#elif defined(JOINT_DEMO) && BOT_ID == 2
    if (!gotFinished) {
      drive_stop();
      break;
    }
#endif
    followLaneUntilWall(DetectedColor::Yellow, State::TurnTowardHome);
    break;
  case State::TurnTowardHome:
    turnThen(TURN_HOME_DEG, State::CrossHome);
    break;
  case State::CrossHome: // 4
    driveUntilWall(State::Complete);
    break;
  }
}

void FSM::startRoute() {
  solo = true;
  manualCommand = manualValue = 0;
  transitionTo(State::CrossOutbound);
}

void FSM::transitionTo(State next) {
  drive_stop();
  state = next;
  stateEntryMs = millis();
  entryLeft = left_encoder_count();
  entryRight = right_encoder_count();
  laneMatches = 0;
  entrySignalSent = false;
  resetLaneFollowing();

  Serial.printf("State -> %s\n", stateName(next));
  showState();
}

// -------------------------------------------------------------------
// STATE IMPLEMENTATIONS
// -------------------------------------------------------------------

void FSM::driveUntilWall(State next) {
  if (wall)
    transitionTo(next);
  else
    drive_forward(FORWARD_CPS);
}

void FSM::turnThen(int degrees, State next) {
  if (drive_turn(degrees, entryLeft, entryRight))
    transitionTo(next);
}

// why do we need a stop at wall param
void FSM::searchForLane(DetectedColor color, State next, bool stopAtWall) {
  const bool seen = (leftColor == color || rightColor == color);
  laneMatches = seen ? laneMatches + 1 : 0;

  if (stopAtWall && wall)
    drive_stop();
  else if (laneMatches >= CONFIRM_READS)
    transitionTo(next);
  else
    drive_forward(FORWARD_CPS);
}

// this is to put the robot over the line it just found
// Drive straight ALIGN_ADVANCE_COUNTS, then go to next
void FSM::advanceThen(State next) {
  const int traveled = (abs(left_encoder_count() - entryLeft) +
                        abs(right_encoder_count() - entryRight)) /
                       2;
  if (traveled < ALIGN_ADVANCE_COUNTS)
    drive_forward(FORWARD_CPS);
  else
    transitionTo(next);
}

void FSM::backupThen(State next) {
  const int traveled = (abs(left_encoder_count() - entryLeft) +
                        abs(right_encoder_count() - entryRight)) /
                       2;
  if (traveled < ALIGN_BACKUP_COUNTS)
    drive_backward(BACKUP_CPS);
  else
    transitionTo(next);
}

void FSM::followLaneUntilWall(DetectedColor color, State next) {
  if (wall)
    transitionTo(next);
  else
    performLaneFollowing(color, readings);
}

// -------------------------------------------------------------------
// helpers
// -------------------------------------------------------------------

void FSM::showState() {
  const Rgb c = solo ? ROUTE_COLORS[static_cast<int>(state) % NUM_ROUTE_COLORS]
                     : MANUAL_COLOR;
  rgbLedWrite(STATE_INDICATOR_LED, c.r, c.g, c.b);
}

static constexpr uint32_t RESEND_MS = 100;
static constexpr uint32_t BLINK_PERIOD_MS = 400;
static constexpr uint32_t BLINK_ON_MS = 80;

void FSM::updateLed() {
  const bool white =
      outgoing >= 0 && (millis() % BLINK_PERIOD_MS) < BLINK_ON_MS;
  if (white == ledWhite)
    return; // only write the LED when it changes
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
  outgoing = cmd;
  lastSignalMs = millis() - RESEND_MS;
}

void FSM::serviceSignals() {
  if (outgoing < 0)
    return;
  if (millis() - lastSignalMs >= RESEND_MS) {
    signal(outgoing);
    lastSignalMs = millis();
  }
}
