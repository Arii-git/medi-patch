#include "synth_ecg.h"

#include <math.h>

namespace mp {
namespace {
constexpr float kTwoPi = 6.28318530718f;
constexpr float kBaselineMv = 1650.0f;
constexpr float kGain = 1100.0f;
constexpr float kLsbMv = 0.125f;

inline float gauss(float p, float c, float a, float w) {
  const float d = p - c;
  return a * expf(-(d * d) / (2.0f * w * w));
}
}  // namespace

SynthEcg::SynthEcg(float fs_hz, float bpm, uint32_t seed)
    : fs_(fs_hz), base_rr_(60.0f / bpm), rr_(60.0f / bpm), rng_(seed ? seed : 1) {}

void SynthEcg::set_bpm(float bpm) {
  if (bpm < 20.0f) bpm = 20.0f;
  base_rr_ = 60.0f / bpm;
}

float SynthEcg::shape(float p) {
  return gauss(p, 0.18f, 0.12f, 0.025f)     // P
       + gauss(p, 0.355f, -0.10f, 0.010f)   // Q
       + gauss(p, 0.38f, 1.15f, 0.011f)     // R
       + gauss(p, 0.405f, -0.28f, 0.012f)   // S
       + gauss(p, 0.64f, 0.32f, 0.045f);    // T
}

float SynthEcg::noise() {
  // xorshift32, uniform in [-0.5, 0.5)
  rng_ ^= rng_ << 13;
  rng_ ^= rng_ >> 17;
  rng_ ^= rng_ << 5;
  return static_cast<float>(rng_ & 0xFFFF) / 65536.0f - 0.5f;
}

float SynthEcg::next_mv() {
  phase_ += 1.0f / (fs_ * rr_);
  if (phase_ >= 1.0f) {
    phase_ -= 1.0f;
    ++beat_;
    // +/-4 % beat-to-beat variation plus a little jitter
    rr_ = base_rr_ * (1.0f + 0.04f * sinf(beat_ * 0.45f) + 0.03f * noise());
  }
  const float t = static_cast<float>(t_);
  float mv = shape(phase_) + 0.15f * sinf(kTwoPi * 0.25f * t)   // baseline wander
           + 0.05f * sinf(kTwoPi * 50.0f * t)                    // mains pickup
           + 0.04f * noise();
  t_ += 1.0 / fs_;
  return kBaselineMv + mv * kGain;
}

int16_t SynthEcg::next_counts() {
  float c = next_mv() / kLsbMv;
  if (c < 0.0f) c = 0.0f;
  if (c > 26400.0f) c = 26400.0f;
  return static_cast<int16_t>(lroundf(c));
}

}  // namespace mp
