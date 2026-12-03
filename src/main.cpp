#include "collision.h"
#include "battery.h"
#include "color_sensor.h"
#include "fsm.h"
#include "motors.h"
#include "pins.h"
#include "websocket.h"
#include <Arduino.h>

FSM fsm;

// Startup stage indicator on the onboard RGB LED. If boot hangs, the color
// left on the LED tells you which init step it got stuck in.
static constexpr uint8_t STAGE_BRIGHT = 32;
// Init steps finish in microseconds, so hold each color long enough to see.
// Set to 0 to boot without the pause.
static constexpr uint32_t STAGE_HOLD_MS = 300;

static void showStage(const char *name, uint8_t r, uint8_t g, uint8_t b) {
  rgbLedWrite(STATE_INDICATOR_LED, r, g, b);
  Serial.printf("[startup] %s\n", name);
  delay(STAGE_HOLD_MS);
}

void setup() {
  // white: powered on, waiting for USB serial
  rgbLedWrite(STATE_INDICATOR_LED, STAGE_BRIGHT, STAGE_BRIGHT, STAGE_BRIGHT);
  delay(2500);
  Serial.begin(115200);

  showStage("battery", STAGE_BRIGHT, 0, 0); // red
  batteryInit();

  showStage("motors", STAGE_BRIGHT, STAGE_BRIGHT / 2, 0); // orange
  setup_motors();

  showStage("color sensor", STAGE_BRIGHT, STAGE_BRIGHT, 0); // yellow
  colorInit();

  showStage("collision", 0, STAGE_BRIGHT, 0); // green
  setupCollisionDetection();

  showStage("websocket", 0, 0, STAGE_BRIGHT); // blue
  websocketInit();

  showStage("done", STAGE_BRIGHT, 0, STAGE_BRIGHT); // magenta
  delay(500);

  // hands the LED over to the FSM state colors (and sets up the button pin)
  fsm.begin();
}

void loop() { fsm.tick(); }
