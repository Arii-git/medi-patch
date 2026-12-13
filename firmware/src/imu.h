// Medi Patch - MPU-6050 over raw I2C register reads (no library).
#pragma once
#include <Arduino.h>

namespace imu {

struct Sample {
  int16_t accel_mg[3];
  int16_t gyro_dps10[3];
};

bool begin();                 // +/-8 g, +/-500 dps, DLPF ~44 Hz
bool read(Sample& out);       // false on I2C error

}  // namespace imu
