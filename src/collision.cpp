// collision.cpp
// IR reflectance collision detection with ambient light rejection

#include <Arduino.h>

#include "collision.h"
#include "pins.h"

static constexpr int NUM_SAMPLES = 10;
static constexpr int SENSOR_SETTLE_US = 300;

static int readAverageSensor() {
    long sum = 0;
    for (int i = 0; i < NUM_SAMPLES; i++) {
        sum += analogRead(COLLISION_SENSOR_PIN);
    }
    return sum / NUM_SAMPLES;
}

static int readWithLed(bool ledOn) {
    digitalWrite(IR_LED_PIN, ledOn ? HIGH : LOW);
    delayMicroseconds(SENSOR_SETTLE_US);
    return readAverageSensor();
}

void collisionInit() {
    pinMode(IR_LED_PIN, OUTPUT);
    digitalWrite(IR_LED_PIN, LOW);

    analogReadResolution(12);
    analogSetPinAttenuation(COLLISION_SENSOR_PIN, ADC_11db);
}

CollisionReading readCollision(int threshold) {
    int background = readWithLed(false);
    int illuminated = readWithLed(true);
    digitalWrite(IR_LED_PIN, LOW);

    int reflected = illuminated - background;
    return {background, illuminated, reflected, reflected > threshold};
}
