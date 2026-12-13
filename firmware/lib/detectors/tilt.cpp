#include "tilt.h"

#include <math.h>

namespace mp {
namespace {
constexpr float kDegToRad = 0.01745329252f;
constexpr float kRadToDeg = 57.2957795131f;
// Accelerometer readings far from 1 g are mostly motion, not gravity: during
// those the gyro alone carries the estimate.
constexpr float kAccelMinMg = 700.0f;
constexpr float kAccelMaxMg = 1300.0f;
// Gyro offset learning: only while steady, slow (time constant 10 s).
constexpr float kBiasAccelTolMg = 80.0f;
constexpr float kBiasMaxTurnDps = 3.0f;    // smoothed accel direction turning slower than this
constexpr float kBiasMaxRateDps = 10.0f;   // larger readings are real motion (or a turn about Y)
constexpr float kBiasTauS = 10.0f;
constexpr float kAccelLpTauS = 0.5f;

bool normalise(float* v) {
  const float n = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (n < 1e-6f) return false;
  v[0] /= n;
  v[1] /= n;
  v[2] /= n;
  return true;
}
}  // namespace

TiltFilter::TiltFilter(float alpha, float ref_rate_hz) {
  // alpha = tau / (tau + dt)  =>  tau = alpha * dt / (1 - alpha)
  if (alpha <= 0.0f || alpha >= 1.0f) alpha = 0.98f;
  if (ref_rate_hz <= 0.0f) ref_rate_hz = 25.0f;
  tau_s_ = alpha * (1.0f / ref_rate_hz) / (1.0f - alpha);
}

void TiltFilter::reset() {
  u_[0] = 0.0f;
  u_[1] = 1.0f;
  u_[2] = 0.0f;
  bias_[0] = bias_[1] = bias_[2] = 0.0f;
  alp_[0] = 0.0f;
  alp_[1] = 1.0f;
  alp_[2] = 0.0f;
  valid_ = false;
}

void TiltFilter::update(float ax, float ay, float az, float gx, float gy, float gz, float dt) {
  float a[3] = {ax, ay, az};
  const float amag = sqrtf(ax * ax + ay * ay + az * az);
  if (!valid_) {
    // First sample: take the accelerometer as is.
    if (!normalise(a)) return;
    u_[0] = a[0];
    u_[1] = a[1];
    u_[2] = a[2];
    alp_[0] = a[0];
    alp_[1] = a[1];
    alp_[2] = a[2];
    valid_ = true;
    return;
  }
  if (dt < 0.0f) dt = 0.0f;
  if (dt > 0.5f) dt = 0.5f;  // a long gap (I2C error): do not over-rotate

  // How fast the smoothed accel direction is turning (deg/s).
  float turn_dps = 1e9f;
  float an[3] = {ax, ay, az};
  if (dt > 0.0f && normalise(an)) {
    const float k = dt / (kAccelLpTauS + dt);
    float lp[3] = {alp_[0] + k * (an[0] - alp_[0]), alp_[1] + k * (an[1] - alp_[1]),
                   alp_[2] + k * (an[2] - alp_[2])};
    normalise(lp);
    float c = lp[0] * alp_[0] + lp[1] * alp_[1] + lp[2] * alp_[2];
    if (c > 1.0f) c = 1.0f;
    turn_dps = acosf(c) * kRadToDeg / dt;
    alp_[0] = lp[0];
    alp_[1] = lp[1];
    alp_[2] = lp[2];
  }

  const float rate[3] = {gx - bias_[0], gy - bias_[1], gz - bias_[2]};
  const float gmag = sqrtf(gx * gx + gy * gy + gz * gz);
  if (fabsf(amag - 1000.0f) < kBiasAccelTolMg && turn_dps < kBiasMaxTurnDps &&
      gmag < kBiasMaxRateDps) {
    const float k = dt / (kBiasTauS + dt);
    bias_[0] += k * rate[0];
    bias_[1] += k * rate[1];
    bias_[2] += k * rate[2];
  }

  // A world-fixed vector seen from a frame rotating at w changes as
  // du/dt = -w x u = u x w.
  const float wx = rate[0] * kDegToRad, wy = rate[1] * kDegToRad, wz = rate[2] * kDegToRad;
  float g[3] = {
      u_[0] + (u_[1] * wz - u_[2] * wy) * dt,
      u_[1] + (u_[2] * wx - u_[0] * wz) * dt,
      u_[2] + (u_[0] * wy - u_[1] * wx) * dt,
  };
  normalise(g);

  if (amag >= kAccelMinMg && amag <= kAccelMaxMg && normalise(a)) {
    const float alpha = tau_s_ / (tau_s_ + dt);
    for (int k = 0; k < 3; ++k) g[k] = alpha * g[k] + (1.0f - alpha) * a[k];
    normalise(g);
  }
  u_[0] = g[0];
  u_[1] = g[1];
  u_[2] = g[2];
}

float TiltFilter::tilt_deg() const {
  float c = u_[1];
  if (c > 1.0f) c = 1.0f;
  if (c < -1.0f) c = -1.0f;
  return acosf(c) * kRadToDeg;
}

int8_t TiltFilter::tilt_byte() const {
  if (!valid_) return 127;
  const float t = tilt_deg() + 0.5f;
  if (t >= 126.0f) return 126;  // 127 is reserved for "unknown"
  return static_cast<int8_t>(t);
}

}  // namespace mp
