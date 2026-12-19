// color_sensor.cpp
// RGB reflectance sensing with ambient light rejection on two phototransistors

#include <Arduino.h>

#include "bot_config.h"
#include "color_sensor.h"
#include "pins.h"

static constexpr int SAMPLE_INTERVAL_US = 100;
static constexpr int NUM_SAMPLES = 16;
static constexpr int SETTLE_US = 500;

struct SensorPair {
    int left;
    int right;
};

static void turnAllLedsOff() {
    digitalWrite(RED_LED_PIN, LOW);
    digitalWrite(GREEN_LED_PIN, LOW);
    digitalWrite(BLUE_LED_PIN, LOW);
}

void colorInit() {
    pinMode(RED_LED_PIN, OUTPUT);
    pinMode(GREEN_LED_PIN, OUTPUT);
    pinMode(BLUE_LED_PIN, OUTPUT);
    turnAllLedsOff();

    analogReadResolution(12);
    analogSetPinAttenuation(LEFT_COLOR_SENSOR_PIN, ADC_11db);
    analogSetPinAttenuation(RIGHT_COLOR_SENSOR_PIN, ADC_11db);
}

static SensorPair readAverage() {
    long left = 0;
    long right = 0;
    for (int i = 0; i < NUM_SAMPLES; i++) {
        left += analogRead(LEFT_COLOR_SENSOR_PIN);
        right += analogRead(RIGHT_COLOR_SENSOR_PIN);
        delayMicroseconds(SAMPLE_INTERVAL_US);
    }
    return {int(left / NUM_SAMPLES), int(right / NUM_SAMPLES)};
}

static SensorPair readReflection(int ledPin) {
    turnAllLedsOff();
    delayMicroseconds(SETTLE_US);
    SensorPair ambient = readAverage();

    digitalWrite(ledPin, HIGH);
    delayMicroseconds(SETTLE_US);
    SensorPair illuminated = readAverage();
    digitalWrite(ledPin, LOW);

    return {max(0, illuminated.left - ambient.left), max(0, illuminated.right - ambient.right)};
}

ColorReadings readColors() {
    SensorPair red = readReflection(RED_LED_PIN);
    SensorPair green = readReflection(GREEN_LED_PIN);
    SensorPair blue = readReflection(BLUE_LED_PIN);

    return {{red.left, green.left, blue.left}, {red.right, green.right, blue.right}};
}

DetectedColor classifyColor(const ColorReading &reading) {
    // Yellow first since it also reads high red
    if (reading.red >= YELLOW_R_MIN && reading.green >= YELLOW_G_MIN)
        return DetectedColor::Yellow;

    if (reading.green >= BLUE_G_MIN && reading.blue >= BLUE_B_MIN && reading.red <= BLUE_R_MAX)
        return DetectedColor::Blue;

    if (reading.red >= RED_R_MIN && reading.green <= RED_G_MAX && reading.blue <= RED_B_MAX)
        return DetectedColor::Red;

    return DetectedColor::Dark;
}

static float normalize(int value, float dark, float full) {
    return constrain((value - dark) / (full - dark), 0.0f, 1.0f);
}

float targetStrength(const ColorReading &reading, DetectedColor target) {
    if (classifyColor(reading) != target)
        return 0.0f;

    switch (target) {
    case DetectedColor::Red:
        return normalize(reading.red, DARK_R, RED_R_FULL);
    case DetectedColor::Yellow:
        return normalize(reading.red, DARK_R, YELLOW_R_FULL);
    case DetectedColor::Blue:
        return normalize(reading.green, DARK_G, BLUE_G_FULL);
    default:
        return 0.0f;
    }
}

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
