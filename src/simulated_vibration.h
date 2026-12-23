// SYNTHETIC vibration. This is not a measurement of anything.
// Wokwi's MPU6050 returns constant values, so this stands in for a machine.
#pragma once
#include <stdint.h>

#include "mpu6050.h"  // for AccelMg

// Adds vibration to a reading. "sampleIndex" counts 200 Hz sample slots, so it
// acts as the clock of the simulated machine.
void addSimulatedVibration(uint32_t sampleIndex, bool faulty, AccelMg &accel);
