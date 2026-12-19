// fsm.h
// Route state machine, manual drive commands and joint-demo signaling

#pragma once

#include <stdint.h>

#include "color_sensor.h"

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
    void startRoute();

  private:
    static constexpr int32_t NO_SIGNAL = -1;

    void handleCommand();
    void readSensors();
    void publishTelemetryIfDue(int reflected);
    void handleManual();
    void runRoute();
    void transitionTo(State next);

    void driveUntilWall(State next);
    void turnThen(int degrees, State next);
    void searchForLane(DetectedColor color, State next, bool stopAtWall);
    void advanceThen(State next);
    void followLaneUntilWall(DetectedColor color, State next);
    int countsSinceEntry() const;

    void showState();
    void updateLed();
    void signalState(int cmd);
    void serviceSignals();

    bool solo = false;
    State state = State::CrossOutbound;
    uint32_t manualCommand = 0;
    uint32_t manualValue = 0;

    bool wall = false;
    ColorReadings readings{};
    DetectedColor leftColor = DetectedColor::Dark;
    DetectedColor rightColor = DetectedColor::Dark;

    int entryLeftCount = 0;
    int entryRightCount = 0;
    int consecutiveLaneReads = 0;

    bool entrySignalSent = false;
    bool gotPrimaryFound = false;
    bool gotFinished = false;
    bool ledWhite = false;

    int32_t pendingSignal = NO_SIGNAL;
    uint32_t lastSignalMs = 0;
};
