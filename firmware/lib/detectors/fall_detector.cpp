#include "fall_detector.h"

#include <math.h>

namespace mp {

void FallDetector::reset() {
  phase_ = Phase::Idle;
  still_ = false;
  latched_ = false;
}

bool FallDetector::latched(uint32_t now_ms) const {
  return latched_ && (now_ms - latch_ms_) < cfg_.latch_ms;
}

bool FallDetector::update(uint32_t t, float ax, float ay, float az, float gx, float gy, float gz) {
  if (latched_ && (t - latch_ms_) >= cfg_.latch_ms) latched_ = false;

  const float amag = sqrtf(ax * ax + ay * ay + az * az);
  const float gmag = sqrtf(gx * gx + gy * gy + gz * gz);

  if (amag > cfg_.impact_mg) {
    // A new (or repeated) impact restarts the search for stillness.
    phase_ = Phase::Impact;
    impact_ms_ = t;
    still_ = false;
    return false;
  }
  if (phase_ != Phase::Impact) return false;

  const bool still_now =
      amag >= cfg_.still_min_mg && amag <= cfg_.still_max_mg && gmag < cfg_.still_gyro_dps;
  if (!still_now) {
    still_ = false;
    if (t - impact_ms_ > cfg_.still_start_window_ms) phase_ = Phase::Idle;  // got up / walked on
    return false;
  }
  if (!still_) {
    if (t - impact_ms_ > cfg_.still_start_window_ms) {
      phase_ = Phase::Idle;  // became still too late to be part of this impact
      return false;
    }
    still_ = true;
    still_ms_ = t;
    sum_[0] = sum_[1] = sum_[2] = 0.0f;
  }
  sum_[0] += ax;
  sum_[1] += ay;
  sum_[2] += az;
  if (t - still_ms_ < cfg_.still_hold_ms) return false;

  // Still long enough: decide on the mean posture over the still window.
  phase_ = Phase::Idle;
  still_ = false;
  const float n = sqrtf(sum_[0] * sum_[0] + sum_[1] * sum_[1] + sum_[2] * sum_[2]);
  if (n < 1e-3f) return false;
  float c = sum_[1] / n;
  if (c > 1.0f) c = 1.0f;
  if (c < -1.0f) c = -1.0f;
  const float tilt = acosf(c) * 57.2957795131f;
  if (tilt <= cfg_.lying_tilt_deg) return false;  // sat down hard, still upright
  latched_ = true;
  latch_ms_ = t;
  return true;
}

}  // namespace mp
