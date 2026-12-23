// Minimal MPU6050 accelerometer driver: only the registers this project needs.
#pragma once
#include <stdint.h>

// One accelerometer reading in milli-g (1000 mg = 1 g, the pull of gravity).
struct AccelMg {
  int32_t x;
  int32_t y;
  int32_t z;
};

// Checks the sensor answers and configures it. Call Wire.begin() first.
bool mpu6050Begin();

// Reads all three axes. Returns false (and leaves "out" alone) on an I2C error.
bool mpu6050Read(AccelMg &out);
