// Register numbers come from the InvenSense MPU-6000/6050 register map.
#include "mpu6050.h"

#include <Arduino.h>
#include <Wire.h>

static const uint8_t ADDRESS = 0x68;  // 7-bit I2C address with pin AD0 low

static const uint8_t REG_SMPLRT_DIV = 0x19;
static const uint8_t REG_CONFIG = 0x1A;
static const uint8_t REG_ACCEL_CONFIG = 0x1C;
static const uint8_t REG_ACCEL_XOUT_H = 0x3B;  // first of 6 data registers
static const uint8_t REG_PWR_MGMT_1 = 0x6B;
static const uint8_t REG_WHO_AM_I = 0x75;

static const int32_t LSB_PER_G = 8192;  // raw counts per g in the +-4 g range

// Every write is checked: a missing wire shows up as a missing acknowledge.
static bool writeRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(ADDRESS);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;  // 0 means the sensor acknowledged
}

// Reads "count" registers in a row, starting at "reg".
static bool readRegisters(uint8_t reg, uint8_t *buffer, uint8_t count) {
  Wire.beginTransmission(ADDRESS);
  Wire.write(reg);
  // false = repeated start: keep the bus and switch straight to reading.
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(ADDRESS, count) != count) return false;
  for (uint8_t i = 0; i < count; i++) buffer[i] = Wire.read();
  return true;
}

bool mpu6050Begin() {
  // Make sure the chip at this address really is an MPU6050.
  uint8_t id = 0;
  if (!readRegisters(REG_WHO_AM_I, &id, 1) || id != 0x68) return false;

  // The chip powers up asleep. 0x01 wakes it and uses the gyro's clock,
  // which is steadier than the internal oscillator.
  if (!writeRegister(REG_PWR_MGMT_1, 0x01)) return false;
  // Built-in low-pass filter, about 94 Hz bandwidth.
  if (!writeRegister(REG_CONFIG, 2)) return false;
  // Output rate = 1 kHz / (1 + 4) = 200 Hz.
  if (!writeRegister(REG_SMPLRT_DIV, 4)) return false;
  // +-4 g range: room for strong vibration on top of 1 g of gravity.
  if (!writeRegister(REG_ACCEL_CONFIG, 0x08)) return false;

  delay(100);  // give the sensor time to settle after waking
  return true;
}

bool mpu6050Read(AccelMg &out) {
  // One burst read, so all three axes belong to the same moment.
  uint8_t data[6];
  if (!readRegisters(REG_ACCEL_XOUT_H, data, 6)) return false;

  // Each axis is a signed 16-bit number, high byte first.
  int16_t rawX = (int16_t)((data[0] << 8) | data[1]);
  int16_t rawY = (int16_t)((data[2] << 8) | data[3]);
  int16_t rawZ = (int16_t)((data[4] << 8) | data[5]);

  // Multiply before dividing to keep precision. The result fits in 32 bits.
  out.x = (int32_t)rawX * 1000 / LSB_PER_G;
  out.y = (int32_t)rawY * 1000 / LSB_PER_G;
  out.z = (int32_t)rawZ * 1000 / LSB_PER_G;
  return true;
}
