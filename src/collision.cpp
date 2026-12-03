#include "collision.h"
#include "pins.h"
#include <Arduino.h>

// --- Sampling -------------------------------------------------------------
// The IR LED is pulsed PAIRS times and each "on" reading is compared with the
// "off" readings taken just before and just after it. Room lighting flickers
// at 100/120 Hz, so a single off-block followed by a single on-block picks up
// whatever the light did in between; interleaving cancels that drift.
static const int PAIRS = 6;
static const int READS_PER_LEVEL = 4; // ADC reads averaged per on/off level
static const int SETTLE_US = 300;     // phototransistor settling after a switch

// illuminated reading at/above this means the phototransistor or ADC is
// saturated (usually bright ambient light): the LED can't add anything, so
// walls become invisible
static const int SATURATED_ADC = 4000;

// --- Detection ------------------------------------------------------------
// Wall = reflected above a fixed threshold. Was 800, which tripped late; away
// from walls readings stayed <= ~570 in the 2026-12-03 logs.
static const int WALL_THRESHOLD = 650;
static const int CONFIRM_READS = 1; // consecutive reads over the threshold

// Debug only (logged as cbase): the resting reflected level. It varies a lot
// with where the bot is and which way it faces (~15 to ~400 on 2026-12-03),
// so a "rise above resting level" trigger looked attractive, but replaying the
// logs it fired in open floor and didn't stop any earlier than 650. Kept in
// telemetry so it can be revisited with the cbg/cil data.
static const int WALL_RISE = 250;
static const float BASELINE_DOWN_TAU_S = 0.3f;
static const float BASELINE_UP_TAU_S = 3.0f;

static float baseline = -1; // < 0: take the next reading as the baseline
static uint32_t lastMs = 0;
static int overCount = 0;

static int readLevel() {
    long sum = 0;
    for (int i = 0; i < READS_PER_LEVEL; i++)
        sum += analogRead(COLLISION_SENSOR_PIN);
    return sum / READS_PER_LEVEL;
}

void setupCollisionDetection() {
    pinMode(IR_LED_PIN, OUTPUT);
    digitalWrite(IR_LED_PIN, LOW);

    analogReadResolution(12);
    analogSetPinAttenuation(COLLISION_SENSOR_PIN, ADC_11db);
}

void collisionResetBaseline() {
    baseline = -1;
    overCount = 0;
}

CollisionReading readCollisionDetection() {
    long sumOn = 0, sumOff = 0, sumDiff = 0;

    digitalWrite(IR_LED_PIN, LOW);
    delayMicroseconds(SETTLE_US);
    int prevOff = readLevel();
    sumOff += prevOff;

    for (int i = 0; i < PAIRS; i++) {
        digitalWrite(IR_LED_PIN, HIGH);
        delayMicroseconds(SETTLE_US);
        const int on = readLevel();

        digitalWrite(IR_LED_PIN, LOW);
        delayMicroseconds(SETTLE_US);
        const int off = readLevel();

        sumOn += on;
        sumOff += off;
        sumDiff += on - (prevOff + off) / 2; // off before and after this pulse
        prevOff = off;
    }

    CollisionReading c{};
    c.background = sumOff / (PAIRS + 1);
    c.illuminated = sumOn / PAIRS;
    c.reflected = sumDiff / PAIRS;
    c.saturated = c.illuminated >= SATURATED_ADC;

    const uint32_t now = millis();
    if (baseline < 0) {
        baseline = c.reflected;
        lastMs = now;
    }
    const float dt = (now - lastMs) / 1000.0f;
    lastMs = now;

    const bool over = c.reflected > WALL_THRESHOLD;
    overCount = over ? overCount + 1 : 0;

    // only learn the resting level from readings that don't look like a wall
    if (c.reflected - baseline <= WALL_RISE && !over) {
        const float tau =
            c.reflected < baseline ? BASELINE_DOWN_TAU_S : BASELINE_UP_TAU_S;
        baseline += fminf(1.0f, dt / tau) * (c.reflected - baseline);
    }

    c.baseline = (int)baseline;
    c.imminent_collision = overCount >= CONFIRM_READS;
    return c;
}
