// Medi Patch - synthetic single-lead ECG for simulation and bench tests.
// Same sum-of-Gaussians PQRST shape as ecgShape() in dashboard/index.html,
// so simulated traces look identical in firmware and in the dashboard.
#pragma once
#include <stdint.h>

namespace mp {

class SynthEcg {
 public:
  explicit SynthEcg(float fs_hz = 250.0f, float bpm = 72.0f, uint32_t seed = 1);
  void set_fs(float fs_hz) { fs_ = fs_hz; }
  void set_bpm(float bpm);
  // Next sample of the AD8232 output in millivolts (1650 mV baseline,
  // front-end gain 1100, baseline wander, small 50 Hz pickup and noise).
  float next_mv();
  // Same sample expressed in 125 uV counts (what the ADS1115 would report).
  int16_t next_counts();
  static float shape(float phase);  // 0..1 over one beat, millivolts at the skin

 private:
  float noise();
  float fs_;
  float base_rr_;
  float rr_;
  float phase_ = 0.0f;
  double t_ = 0.0;
  uint32_t beat_ = 0;
  uint32_t rng_;
};

}  // namespace mp
