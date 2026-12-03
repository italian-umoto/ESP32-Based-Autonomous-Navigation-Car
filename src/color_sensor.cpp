#include "color_sensor.h"
#include "pins.h"
#include <Arduino.h>
#include <math.h>

constexpr int NUM_SAMPLES = 16; // ADC reads averaged per measurement
constexpr int SETTLE_US = 500;  // wait after switching an LED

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

// Each sensor's reading over the plain dark floor (raw R, G, B). The two
// sensors differ a lot here (the left one's blue reads ~570 on bare floor,
// the right one's ~160), so colors are judged on how far each channel rises
// above that sensor's own floor. Measured from telemetry 2026-12-03.
struct Baseline {
  int r, g, b;
};
static constexpr Baseline LEFT_FLOOR = {155, 278, 569};
static constexpr Baseline RIGHT_FLOOR = {100, 152, 160};

// red/green/blue = rise above the floor (>= 0); raw* = unmodified readings
static ColorReading makeReading(int red, int green, int blue,
                                const Baseline &floor) {
  const float r = max(0, red - floor.r);
  const float g = max(0, green - floor.g);
  const float b = max(0, blue - floor.b);
  return {r, g, b, red, green, blue, r + g + b};
}

ColorReadings readColors() {

  const SensorPair red = readReflection(RED_LED_PIN);
  const SensorPair green = readReflection(GREEN_LED_PIN);
  const SensorPair blue = readReflection(BLUE_LED_PIN);

  resetLED();

  return {makeReading(red.left, green.left, blue.left, LEFT_FLOOR),
          makeReading(red.right, green.right, blue.right, RIGHT_FLOOR)};
}

// Typical rise above the floor, same on both sensors:
//   red    ~ (270,  50,  20)
//   yellow ~ (740, 740,  30)
//   blue   ~ ( 65, 520, 440)
// Sensor half on the yellow edge reads like (140..350, 60..180, ~0): lots of
// red but green still ~40-50% of red, so red also needs green to stay small
// relative to red. Real red tape is ~15-35%.
static constexpr float YELLOW_MIN = 400;     // red and green rise
static constexpr float BLUE_MIN_G = 300;     // green rise
static constexpr float BLUE_MIN_B = 250;     // blue rise
static constexpr float RED_MIN = 120;        // red rise
static constexpr float RED_MAX_G_RATIO = 0.38f; // green rise / red rise
static constexpr float RED_MAX_B = 150;      // blue rise

DetectedColor classifyColor(const ColorReading &reading) {
  const float r = reading.red;
  const float g = reading.green;
  const float b = reading.blue;

  if (r >= YELLOW_MIN && g >= YELLOW_MIN)
    return DetectedColor::Yellow;

  if (g >= BLUE_MIN_G && b >= BLUE_MIN_B)
    return DetectedColor::Blue;

  if (r >= RED_MIN && g <= RED_MAX_G_RATIO * r && b <= RED_MAX_B)
    return DetectedColor::Red;

  return DetectedColor::Dark;
}

float targetStrength(const ColorReading &reading, DetectedColor target) {

  if (target == DetectedColor::Dark || classifyColor(reading) != target) {
    return 0.0f;
  }

  float strength = 0.0f;

  // how much of the full-tape rise this sensor sees (0..1)
  switch (target) {
  case DetectedColor::Red:
    strength = reading.red / 270.0f;
    break;

  case DetectedColor::Blue:
    strength = reading.green / 520.0f;
    break;

  case DetectedColor::Yellow:
    strength = fminf(reading.red, reading.green) / 740.0f;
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
