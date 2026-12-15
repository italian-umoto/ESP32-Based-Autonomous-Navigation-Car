#pragma once
#include "bot_config.h"
#include "color_sensor.h"
#include <stdint.h>

class FSM {
public:
  enum class State {
    Idle,
    CrossOutbound,
    TurnBack,
    FindPrimaryLane,
    AdvancePrimaryLane,
    AlignWithPrimaryLane,
    FollowPrimaryLane,
    BackupFromWall,
    TurnTowardYellow,
    FindYellowLane,
    AdvanceYellowLane,
    AlignWithYellowLane,
    FollowYellowLane,
    TurnTowardHome,
    CrossHome,
    Complete
  };

  void begin();
  void tick();

  void readSensors();
  void startRoute();

private:
  void handleCommand();
  void handleManual();
  void runRoute();
  void serviceSignals();

  // used to handle movement between steps
  void transitionTo(State next);
  void updateLed();

  // implementation of "state logic"
  void driveUntilWall(State next);
  void turnThen(int degrees, State next);
  void searchForLane(DetectedColor color, State next, bool stopAtWall);
  void advanceThen(State next);
  void backupThen(State next);
  void followLaneUntilWall(DetectedColor color, State next);

  // helpers
  void showState();
  void signalState(int cmd);

  // mode and state
  bool solo = false;
  State state = State::CrossOutbound;
  uint32_t manualCommand = 0;
  uint32_t manualValue = 0;

  // this tick's sensor readings
  bool wall = false;
  ColorReadings readings{};
  DetectedColor leftColor = DetectedColor::Dark;
  DetectedColor rightColor = DetectedColor::Dark;

  // recorded when the current state started
  uint32_t stateEntryMs = 0;
  int entryLeft = 0;   // left encoder count
  int entryRight = 0;  // right encoder count
  int laneMatches = 0; // consecutive ticks the target lane color was seen

  bool entrySignalSent = false;
  bool gotPrimaryFound = false;
  bool gotFinished = false;
  bool ledWhite = false;

  int32_t outgoing = -1;
  uint32_t lastSignalMs = 0;
};
