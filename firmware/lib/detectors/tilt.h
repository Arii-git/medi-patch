// Medi Patch - body tilt from accel + gyro (complementary filter).
// Portable C++ with no Arduino dependency so it can be unit tested on the host.
//
// Body frame (after the IMU_MOUNT_ROT180 correction done in imu.cpp):
//   +Y towards the head, +Z out of the chest, +X the wearer's left.
// Upright, the accelerometer reads about +1000 mg on Y. A forward lean is a
// positive rotation about X (gyro gx > 0 while leaning forward).
//
// The filter keeps an estimate of the "up" direction in body coordinates. Each
// step it rotates that vector by the gyro reading (stays steady while walking,
// when the accelerometer also sees steps), then pulls it slightly towards the
// measured acceleration (removes gyro drift). Tilt is the angle between body +Y
// and up: 0 upright, 90 lying, up to 180 upside down.
// A small gyro offset (the MPU-6050 has a few deg/s) would otherwise bias the
// angle by offset x time constant, so the offset is learned while the patch is
// steady (|a| close to 1 g and the smoothed accel direction not turning) and
// subtracted.
#pragma once
#include <stdint.h>

namespace mp {

class TiltFilter {
 public:
  // alpha is the gyro weight at the reference rate (0.98 at 25 Hz, the IMU
  // rate at 250 Hz ECG). At other rates the same time constant (~2 s) is kept.
  explicit TiltFilter(float alpha = 0.98f, float ref_rate_hz = 25.0f);

  void reset();
  // accel in mg, gyro in deg/s, dt in seconds since the previous update.
  void update(float ax_mg, float ay_mg, float az_mg, float gx_dps, float gy_dps, float gz_dps,
              float dt_s);

  bool valid() const { return valid_; }
  float tilt_deg() const;
  // Byte 9 of the ECG packet: 0..126, 127 = unknown.
  int8_t tilt_byte() const;
  // Current "up" estimate (unit vector, body frame). For tests and debugging.
  float up(int axis) const { return u_[axis]; }
  float gyro_bias(int axis) const { return bias_[axis]; }

 private:
  float tau_s_;
  float u_[3] = {0.0f, 1.0f, 0.0f};
  float bias_[3] = {0.0f, 0.0f, 0.0f};  // deg/s
  float alp_[3] = {0.0f, 1.0f, 0.0f};   // low-passed accel direction
  bool valid_ = false;
};

}  // namespace mp
