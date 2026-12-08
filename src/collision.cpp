#include "collision.h"
#include "pins.h"
#include <Arduino.h>

static const int NUM_SAMPLES = 10;

static int readAverageCollison() {
  long sum = 0;

  for (int i = 0; i < NUM_SAMPLES; i++) {
    sum += analogRead(COLLISION_SENSOR_PIN);
  }

  return sum / NUM_SAMPLES;
}

void setupCollisionDetection() {
  pinMode(IR_LED_PIN, OUTPUT);
  digitalWrite(IR_LED_PIN, LOW);

  analogReadResolution(12);
  analogSetPinAttenuation(COLLISION_SENSOR_PIN, ADC_11db);
}

CollisionReading readCollisionDetection(int threshold) {
  digitalWrite(IR_LED_PIN, LOW);
  delayMicroseconds(300);
  int background = readAverageCollison();

  digitalWrite(IR_LED_PIN, HIGH);
  delayMicroseconds(300);
  int illuminated = readAverageCollison();

  digitalWrite(IR_LED_PIN, LOW);

  int reflected = illuminated - background;
  bool collision = reflected > threshold;

  Serial.printf("Background: %d | Illuminated: %d | Reflected: %d | Threshold: %d | Collision: %s\n",
                background, illuminated, reflected, threshold,
                collision ? "YES" : "NO");

  return {background, illuminated, reflected, collision};
}
