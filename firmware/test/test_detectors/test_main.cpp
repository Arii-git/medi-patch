// Host-side tests for the on-patch detectors: tilt filter, fall detector and
// heart-rate (beat) detector. Run with: pio test -e native
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <unity.h>

#include "beat_detector.h"
#include "fall_detector.h"
#include "synth_ecg.h"
#include "tilt.h"

using namespace mp;

void setUp() {}
void tearDown() {}

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kImuHz = 25.0f;  // one IMU reading per 10-sample packet at 250 Hz
constexpr float kDt = 1.0f / kImuHz;

// Deterministic small noise in [-1, 1).
uint32_t g_rng = 12345;
float noise() {
  g_rng ^= g_rng << 13;
  g_rng ^= g_rng >> 17;
  g_rng ^= g_rng << 5;
  return static_cast<float>(g_rng & 0xFFFF) / 32768.0f - 1.0f;
}

// What a still accelerometer reads (mg) when leaned forward by `lean` degrees
// about X: +Y to the head, +Z out of the chest. Up in body coordinates is
// (0, cos, -sin): leaning forward turns the chest normal towards the floor.
void lean_accel(float lean_deg, float* a) {
  const float r = lean_deg * kPi / 180.0f;
  a[0] = 0.0f;
  a[1] = 1000.0f * cosf(r);
  a[2] = -1000.0f * sinf(r);
}

struct Imu {
  float a[3];
  float g[3];
};

}  // namespace

// ---------------------------------------------------------------- tilt

void test_tilt_unknown_before_first_sample() {
  TiltFilter f;
  TEST_ASSERT_FALSE(f.valid());
  TEST_ASSERT_EQUAL(127, f.tilt_byte());
}

void test_tilt_converges_to_static_angles() {
  const float angles[] = {0.0f, 30.0f, 60.0f, 90.0f};
  for (float target : angles) {
    TiltFilter f;
    float a[3];
    lean_accel(0.0f, a);
    f.update(a[0], a[1], a[2], 0, 0, 0, kDt);  // start upright
    lean_accel(target, a);
    for (int i = 0; i < static_cast<int>(10 * kImuHz); ++i) {
      f.update(a[0] + 5 * noise(), a[1] + 5 * noise(), a[2] + 5 * noise(), 0.3f * noise(),
               0.3f * noise(), 0.3f * noise(), kDt);
    }
    TEST_ASSERT_FLOAT_WITHIN(2.0f, target, f.tilt_deg());
    TEST_ASSERT_INT_WITHIN(2, static_cast<int>(target), f.tilt_byte());
  }
}

void test_tilt_lying_on_side_and_back() {
  // On the back: up = +Z. On the left side: up = -X (left side down). Both 90.
  const float ups[2][3] = {{0, 0, 1000}, {-1000, 0, 0}};
  for (const auto& u : ups) {
    TiltFilter f;
    for (int i = 0; i < 100; ++i) f.update(u[0], u[1], u[2], 0, 0, 0, kDt);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 90.0f, f.tilt_deg());
  }
}

void test_tilt_follows_gyro_when_accel_is_unusable() {
  // Lean forward 0 -> 45 degrees in 1 s (gx = +45 deg/s) while the accelerometer
  // is swamped by motion (|a| = 1.6 g): only the gyro path can follow. This
  // also pins the sign convention (forward lean = positive gx).
  TiltFilter f;
  float a[3];
  lean_accel(0.0f, a);
  for (int i = 0; i < 50; ++i) f.update(a[0], a[1], a[2], 0, 0, 0, kDt);
  for (int i = 0; i < static_cast<int>(kImuHz); ++i) {
    f.update(0.0f, 1600.0f, 0.0f, 45.0f, 0, 0, kDt);
  }
  TEST_ASSERT_FLOAT_WITHIN(3.0f, 45.0f, f.tilt_deg());
  TEST_ASSERT_TRUE(f.up(2) < -0.6f);  // chest normal now points down-forward
  // A backward rotation of the same size brings it back.
  for (int i = 0; i < static_cast<int>(kImuHz); ++i) {
    f.update(0.0f, 1600.0f, 0.0f, -45.0f, 0, 0, kDt);
  }
  TEST_ASSERT_FLOAT_WITHIN(3.0f, 0.0f, f.tilt_deg());
}

void test_tilt_steady_while_walking() {
  // 20 degree forward lean, 2 Hz steps: +/-350 mg vertical and +/-150 mg
  // fore-aft bounce, +/-25 deg/s sway on X and Z (zero mean).
  TiltFilter f;
  float a[3];
  lean_accel(20.0f, a);
  for (int i = 0; i < 100; ++i) f.update(a[0], a[1], a[2], 0, 0, 0, kDt);
  float worst = 0.0f;
  for (int i = 0; i < static_cast<int>(30 * kImuHz); ++i) {
    const float t = i * kDt;
    const float step = sinf(2 * kPi * 2.0f * t);
    const float sway = cosf(2 * kPi * 2.0f * t);
    f.update(a[0] + 20 * noise(), a[1] + 350 * step, a[2] + 150 * sway, 25 * sway, 3 * noise(),
             25 * step * 0.5f, kDt);
    if (t > 5.0f) {
      const float err = fabsf(f.tilt_deg() - 20.0f);
      if (err > worst) worst = err;
    }
  }
  TEST_ASSERT_TRUE_MESSAGE(worst < 6.0f, "tilt wandered more than 6 degrees while walking");
}

void test_tilt_learns_gyro_offset() {
  // A 3 deg/s offset on X: without correction the angle would sit about
  // offset x 2 s = 6 degrees off. After a minute still it must be close.
  TiltFilter f;
  float a[3];
  lean_accel(30.0f, a);
  for (int i = 0; i < static_cast<int>(60 * kImuHz); ++i) {
    f.update(a[0] + 3 * noise(), a[1] + 3 * noise(), a[2] + 3 * noise(), 3.0f + 0.2f * noise(),
             0.2f * noise(), 0.2f * noise(), kDt);
  }
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 3.0f, f.gyro_bias(0));
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 30.0f, f.tilt_deg());
}

// ---------------------------------------------------------------- fall

namespace {

struct FallRun {
  FallDetector det;
  uint32_t t = 0;
  int events = 0;
  void step(const Imu& s) {
    if (det.update(t, s.a[0], s.a[1], s.a[2], s.g[0], s.g[1], s.g[2])) ++events;
    t += static_cast<uint32_t>(1000.0f / kImuHz);
  }
  void still(const float* up_mg, float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * kImuHz); ++i) {
      Imu s{{up_mg[0] + 8 * noise(), up_mg[1] + 8 * noise(), up_mg[2] + 8 * noise()},
            {2 * noise(), 2 * noise(), 2 * noise()}};
      step(s);
    }
  }
  void walk(float seconds, bool heel_spikes) {
    for (int i = 0; i < static_cast<int>(seconds * kImuHz); ++i) {
      const float tt = i * kDt;
      const float st = sinf(2 * kPi * 1.8f * tt);
      Imu s{{30 * noise(), 1000 + 450 * st, 150 * cosf(2 * kPi * 1.8f * tt)},
            {40 * st, 10 * noise(), 25 * cosf(2 * kPi * 0.9f * tt)}};
      if (heel_spikes && i % static_cast<int>(5 * kImuHz) == 0) s.a[1] = 2700.0f;
      step(s);
    }
  }
  void impact(float g, const float* dir) {
    Imu s{{dir[0] * g, dir[1] * g, dir[2] * g}, {150, 60, 20}};
    step(s);
  }
};

const float kUpright[3] = {0, 1000, 0};
const float kOnBack[3] = {0, 0, 1000};
const float kOnFront[3] = {0, 0, -1000};
const float kSitting[3] = {0, 966, -259};  // 15 degree lean

}  // namespace

void test_fall_detected_impact_still_lying() {
  FallRun r;
  r.walk(4.0f, false);
  // Tumble: a few samples of rotation, the impact, then lying on the back.
  for (int i = 0; i < 5; ++i) {
    Imu s{{200, 600, 400}, {180, 40, 30}};
    r.step(s);
  }
  const float dir[3] = {0.2f, 0.4f, 0.9f};
  r.impact(3500.0f, dir);
  for (int i = 0; i < 5; ++i) {  // a short bounce before settling
    Imu s{{100, 300, 1400}, {60, 20, 10}};
    r.step(s);
  }
  TEST_ASSERT_EQUAL(0, r.events);
  r.still(kOnBack, 2.5f);
  TEST_ASSERT_EQUAL(1, r.events);
  TEST_ASSERT_TRUE(r.det.latched(r.t));
  // Stays latched while lying, no second event without a new impact.
  r.still(kOnBack, 10.0f);
  TEST_ASSERT_EQUAL(1, r.events);
  TEST_ASSERT_TRUE(r.det.latched(r.t));
  r.det.ack();
  TEST_ASSERT_FALSE(r.det.latched(r.t));
}

void test_fall_face_down_detected() {
  FallRun r;
  r.walk(2.0f, false);
  const float dir[3] = {0.0f, 0.3f, -0.95f};
  r.impact(4000.0f, dir);
  r.still(kOnFront, 3.0f);
  TEST_ASSERT_EQUAL(1, r.events);
}

void test_fall_latch_expires_after_60s() {
  FallRun r;
  const float dir[3] = {0.0f, 0.0f, 1.0f};
  r.impact(3000.0f, dir);
  r.still(kOnBack, 2.5f);
  TEST_ASSERT_EQUAL(1, r.events);
  const uint32_t t_fall = r.t;
  TEST_ASSERT_TRUE(r.det.latched(t_fall + 59000));
  TEST_ASSERT_FALSE(r.det.latched(t_fall + 61000));
  r.walk(62.0f, false);  // updates also clear it
  TEST_ASSERT_FALSE(r.det.latched(r.t));
}

void test_no_fall_while_walking() {
  FallRun r;
  r.walk(120.0f, true);  // includes a 2.7 g heel strike every 5 s
  TEST_ASSERT_EQUAL(0, r.events);
  TEST_ASSERT_FALSE(r.det.latched(r.t));
}

void test_no_fall_sitting_down_hard() {
  FallRun r;
  r.walk(3.0f, false);
  const float dir[3] = {0.0f, 1.0f, -0.1f};
  r.impact(2800.0f, dir);
  r.still(kSitting, 10.0f);
  TEST_ASSERT_EQUAL(0, r.events);
}

void test_no_fall_lying_down_gently() {
  FallRun r;
  r.still(kUpright, 2.0f);
  // Lie back over 3 s: no impact at all.
  for (int i = 0; i < static_cast<int>(3 * kImuHz); ++i) {
    const float ang = (90.0f * i) / (3 * kImuHz) * kPi / 180.0f;
    Imu s{{0, 1000 * cosf(ang), 1000 * sinf(ang)}, {-30, 0, 0}};
    r.step(s);
  }
  r.still(kOnBack, 10.0f);
  TEST_ASSERT_EQUAL(0, r.events);
}

void test_no_fall_when_still_starts_too_late() {
  // Impact, then 4 s of moving about before lying still: not this rule's fall.
  FallRun r;
  const float dir[3] = {0.0f, 0.5f, 0.8f};
  r.impact(3000.0f, dir);
  r.walk(4.0f, false);
  r.still(kOnBack, 5.0f);
  TEST_ASSERT_EQUAL(0, r.events);
}

// ---------------------------------------------------------------- heart rate

namespace {

// Runs synth ECG at `bpm` for `seconds`, sampling hr_bpm() once a second from
// `from_s`. Returns the mean of those readings; worst relative error via out.
float run_hr(uint16_t fs, float bpm, int seconds, int from_s, float* worst_rel, uint32_t seed) {
  SynthEcg ecg(fs, bpm, seed);
  BeatDetector det(fs);
  float sum = 0.0f;
  int n = 0;
  *worst_rel = 0.0f;
  for (int s = 0; s < seconds; ++s) {
    for (int i = 0; i < fs; ++i) det.push(ecg.next_counts());
    if (s + 1 >= from_s) {
      const float hr = det.hr_bpm();
      sum += hr;
      ++n;
      const float rel = fabsf(hr - bpm) / bpm;
      if (rel > *worst_rel) *worst_rel = rel;
    }
  }
  return n ? sum / n : 0.0f;
}

void check_hr(uint16_t fs, float bpm) {
  float worst = 0.0f;
  const float mean = run_hr(fs, bpm, 40, 8, &worst, 7);
  char msg[96];
  snprintf(msg, sizeof msg, "fs=%u bpm=%.0f mean=%.2f worst=%.3f", fs, bpm, mean, worst);
  TEST_ASSERT_FLOAT_WITHIN_MESSAGE(3.0f, bpm, mean, msg);
  // Each reading only reflects 4 beats of the synth's +/-4 % RR variation, but
  // a missed or doubled beat would be far outside 10 %.
  TEST_ASSERT_TRUE_MESSAGE(worst < 0.10f, msg);
}

}  // namespace

void test_hr_60_bpm() { check_hr(250, 60.0f); }
void test_hr_72_bpm() { check_hr(250, 72.0f); }
void test_hr_120_bpm() { check_hr(250, 120.0f); }
void test_hr_72_bpm_at_500_hz() { check_hr(500, 72.0f); }
void test_hr_72_bpm_at_125_hz() { check_hr(125, 72.0f); }

void test_hr_beat_count_matches() {
  SynthEcg ecg(250, 72.0f, 3);
  BeatDetector det(250);
  for (int i = 0; i < 250 * 62; ++i) det.push(ecg.next_counts());
  // 60 s after the 2 s learning phase at 72 bpm: about 72 beats.
  TEST_ASSERT_INT_WITHIN(3, 72, static_cast<int>(det.beats()));
}

void test_hr_zero_during_learning_and_after_flat() {
  SynthEcg ecg(250, 72.0f, 11);
  BeatDetector det(250);
  for (int i = 0; i < 250; ++i) det.push(ecg.next_counts());
  TEST_ASSERT_EQUAL(0, det.hr_bpm());  // still learning
  for (int i = 0; i < 250 * 15; ++i) det.push(ecg.next_counts());
  TEST_ASSERT_TRUE(det.hr_bpm() > 0);
  // Electrode off: the front end sits at a constant level.
  for (int i = 0; i < 250 * 4; ++i) det.push(13200);
  for (int i = 0; i < static_cast<int>(250 * 1.5f); ++i) det.push(13200);
  TEST_ASSERT_EQUAL(0, det.hr_bpm());  // 5.5 s with no beat
  // And it recovers when the signal returns.
  for (int i = 0; i < 250 * 15; ++i) det.push(ecg.next_counts());
  TEST_ASSERT_INT_WITHIN(8, 72, det.hr_bpm());
}

void test_hr_reset_on_rate_change() {
  SynthEcg ecg(250, 90.0f, 5);
  BeatDetector det(250);
  for (int i = 0; i < 250 * 10; ++i) det.push(ecg.next_counts());
  TEST_ASSERT_TRUE(det.hr_bpm() > 0);
  det.reset(500);
  TEST_ASSERT_EQUAL(0, det.hr_bpm());
  ecg.set_fs(500);
  for (int i = 0; i < 500 * 15; ++i) det.push(ecg.next_counts());
  TEST_ASSERT_INT_WITHIN(8, 90, det.hr_bpm());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_tilt_unknown_before_first_sample);
  RUN_TEST(test_tilt_converges_to_static_angles);
  RUN_TEST(test_tilt_lying_on_side_and_back);
  RUN_TEST(test_tilt_follows_gyro_when_accel_is_unusable);
  RUN_TEST(test_tilt_steady_while_walking);
  RUN_TEST(test_tilt_learns_gyro_offset);
  RUN_TEST(test_fall_detected_impact_still_lying);
  RUN_TEST(test_fall_face_down_detected);
  RUN_TEST(test_fall_latch_expires_after_60s);
  RUN_TEST(test_no_fall_while_walking);
  RUN_TEST(test_no_fall_sitting_down_hard);
  RUN_TEST(test_no_fall_lying_down_gently);
  RUN_TEST(test_no_fall_when_still_starts_too_late);
  RUN_TEST(test_hr_60_bpm);
  RUN_TEST(test_hr_72_bpm);
  RUN_TEST(test_hr_120_bpm);
  RUN_TEST(test_hr_72_bpm_at_500_hz);
  RUN_TEST(test_hr_72_bpm_at_125_hz);
  RUN_TEST(test_hr_beat_count_matches);
  RUN_TEST(test_hr_zero_during_learning_and_after_flat);
  RUN_TEST(test_hr_reset_on_rate_change);
  return UNITY_END();
}
