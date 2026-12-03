#pragma once

struct CollisionReading {
    int background;  // ADC with the IR LED off (ambient)
    int illuminated; // ADC with the IR LED on
    int reflected;   // LED-on minus surrounding LED-off readings
    bool imminent_collision;
    int baseline;    // recent resting level of reflected (see collision.cpp)
    bool saturated;  // illuminated near ADC max: walls can't be seen
};

void setupCollisionDetection();
CollisionReading readCollisionDetection();

// Forget the resting level; the next reading becomes the new baseline.
// Call when the bot starts facing a new direction (every FSM state change).
void collisionResetBaseline();
