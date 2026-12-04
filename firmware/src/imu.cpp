#include "imu.h"

#include <Wire.h>

#include "pins.h"

namespace imu {
namespace {

constexpr uint8_t REG_CONFIG = 0x1A;
constexpr uint8_t REG_GYRO_CONFIG = 0x1B;
constexpr uint8_t REG_ACCEL_CONFIG = 0x1C;
constexpr uint8_t REG_ACCEL_XOUT_H = 0x3B;
constexpr uint8_t REG_PWR_MGMT_1 = 0x6B;
constexpr uint8_t REG_WHO_AM_I = 0x75;

bool write_reg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(I2C_ADDR_MPU6050);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool read_regs(uint8_t reg, uint8_t* buf, size_t n) {
  Wire.beginTransmission(I2C_ADDR_MPU6050);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(static_cast<uint8_t>(I2C_ADDR_MPU6050), static_cast<uint8_t>(n)) != n) return false;
  for (size_t i = 0; i < n; ++i) buf[i] = Wire.read();
  return true;
}

}  // namespace

bool begin() {
  uint8_t who = 0;
  if (!read_regs(REG_WHO_AM_I, &who, 1)) return false;
  if (who != 0x68 && who != 0x70 && who != 0x72) return false;  // 6050 and common clones
  return write_reg(REG_PWR_MGMT_1, 0x01) &&    // wake, PLL with X gyro
         write_reg(REG_CONFIG, 0x03) &&        // DLPF ~44 Hz
         write_reg(REG_GYRO_CONFIG, 0x00) &&   // +/-250 dps, 131 LSB/dps
         write_reg(REG_ACCEL_CONFIG, 0x00);    // +/-2 g, 16384 LSB/g
}

bool read(Sample& out) {
  uint8_t b[14];
  if (!read_regs(REG_ACCEL_XOUT_H, b, sizeof b)) return false;
  for (int k = 0; k < 3; ++k) {
    const int16_t a = static_cast<int16_t>((b[2 * k] << 8) | b[2 * k + 1]);
    const int16_t g = static_cast<int16_t>((b[8 + 2 * k] << 8) | b[9 + 2 * k]);
    out.accel_mg[k] = static_cast<int16_t>((static_cast<int32_t>(a) * 1000) / 16384);
    out.gyro_dps10[k] = static_cast<int16_t>((static_cast<int32_t>(g) * 10) / 131);
  }
  return true;
}

}  // namespace imu
