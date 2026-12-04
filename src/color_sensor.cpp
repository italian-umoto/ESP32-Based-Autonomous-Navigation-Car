#include "color_sensor.h"
#include "pins.h"
#include "bot_config.h"
#include <Arduino.h>


static void resetLED() {
  digitalWrite(RED_LED_PIN, LOW);
  digitalWrite(GREEN_LED_PIN, LOW);
  digitalWrite(BLUE_LED_PIN, LOW);
}

void colorInit() {

  pinMode(RED_LED_PIN, OUTPUT);
  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(BLUE_LED_PIN, OUTPUT);
  pinMode(LEFT_COLOR_SENSOR_PIN, INPUT);
  pinMode(RIGHT_COLOR_SENSOR_PIN, INPUT);

  resetLED();

  analogReadResolution(12);
  analogSetPinAttenuation(LEFT_COLOR_SENSOR_PIN, ADC_11db);
  analogSetPinAttenuation(RIGHT_COLOR_SENSOR_PIN, ADC_11db);
}

struct SensorPair {
  int left, right;
};

static SensorPair readAverage() {

  long left = 0, right = 0;

  for (int i = 0; i < NUM_SAMPLES; ++i) {
    left += analogRead(LEFT_COLOR_SENSOR_PIN);
    right += analogRead(RIGHT_COLOR_SENSOR_PIN);
    delayMicroseconds(100);
  }

  return {int(left / NUM_SAMPLES), int(right / NUM_SAMPLES)};
}

// Measure and subtract ambient separately for each LED
static SensorPair readReflection(int ledPin) {

  resetLED();
  delayMicroseconds(SETTLE_US);

  const SensorPair ambient = readAverage();

  digitalWrite(ledPin, HIGH);
  delayMicroseconds(SETTLE_US);

  const SensorPair illuminated = readAverage();

  digitalWrite(ledPin, LOW);

  return {max(0, illuminated.left - ambient.left),
          max(0, illuminated.right - ambient.right)};
}

static ColorReading rawReading(int red, int green, int blue) {

  const float intensity = float(red + green + blue);

  return {float(red), float(green), float(blue), red, green, blue, intensity};
}

ColorReadings readColors() {

  const SensorPair red = readReflection(RED_LED_PIN);
  const SensorPair green = readReflection(GREEN_LED_PIN);
  const SensorPair blue = readReflection(BLUE_LED_PIN);

  resetLED();

  return {rawReading(red.left, green.left, blue.left),
          rawReading(red.right, green.right, blue.right)};
}

DetectedColor classifyColor(const ColorReading &reading) {
  const int r = reading.rawRed;
  const int g = reading.rawGreen;
  const int b = reading.rawBlue;

  // YELLOW: red and green both very high
  if (r >= YELLOW_R_MIN && g >= YELLOW_G_MIN) {
    return DetectedColor::Yellow;
  }

  // BLUE: green and blue high, red low
  if (g >= BLUE_G_MIN && b >= BLUE_B_MIN && r <= BLUE_R_MAX) {
    return DetectedColor::Blue;
  }

  // RED: red high, green and blue near dark level
  if (r >= RED_R_MIN && g <= RED_G_MAX && b <= RED_B_MAX) {
    return DetectedColor::Red;
  }

  return DetectedColor::Dark;
}



float targetStrength(const ColorReading &reading, DetectedColor target) {
  if (target == DetectedColor::Dark || classifyColor(reading) != target) {
    return 0.0f;
  }

  float strength = 0.0f;

  switch (target) {
  case DetectedColor::Red:
    strength = (reading.rawRed - DARK_R) / (RED_R_FULL - DARK_R);
    break;

  case DetectedColor::Yellow:
    strength = (reading.rawRed - DARK_R2) / (YELLOW_R_FULL - DARK_R2);
    break;

  case DetectedColor::Blue:
    strength = (reading.rawGreen - DARK_G) / (BLUE_G_FULL - DARK_G);
    break;

  default:
    return 0.0f;
  }

  return constrain(strength, 0.0f, 1.0f);
}

// -------------------------------------------------------------------
// Debug
// -------------------------------------------------------------------

const char *colorToString(DetectedColor color) {
  switch (color) {
  case DetectedColor::Dark:
    return "Dark";
  case DetectedColor::Red:
    return "Red";
  case DetectedColor::Yellow:
    return "Yellow";
  case DetectedColor::Blue:
    return "Blue";
  }

  return "Unknown";
}

void printReading(const ColorReading &reading, DetectedColor color) {
  Serial.printf("R:%d G:%d B:%d intensity:%5.3f color:%-6s\n", reading.rawRed,
                reading.rawGreen, reading.rawBlue, reading.intensity,
                colorToString(color));
}
