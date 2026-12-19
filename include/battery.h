// battery.h
// Battery voltage monitoring with a moving-average filter

#pragma once

enum class BatteryLevel { GOOD, REPLACE };

void batteryInit();
BatteryLevel checkBatteryLevel();
