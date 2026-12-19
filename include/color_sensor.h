// color_sensor.h
// RGB reflectance sensing with ambient light rejection on two phototransistors

#pragma once

struct ColorReading {
    int red;
    int green;
    int blue;
};

struct ColorReadings {
    ColorReading left;
    ColorReading right;
};

enum class DetectedColor { Dark, Red, Yellow, Blue };

void colorInit();
ColorReadings readColors();
DetectedColor classifyColor(const ColorReading &reading);

// 0 to 1, how strongly the sensor sees the target lane color
float targetStrength(const ColorReading &reading, DetectedColor target);

const char *colorToString(DetectedColor color);
